#include "renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

// Compiled at build time by fxc (see CMakeLists.txt).
#include "glass_ps.h"
#include "glass_vs.h"

namespace {

// Must match cbuffer GlassConstants in shaders/glass_ps.hlsl (16-byte registers).
struct GlassConstants {
    float panelSize[2];
    float cornerRadius;
    float bezel;
    float widgetOrigin[2];
    float refraction;
    float blurLod;
    float imageOrigin[2];
    float imageSize[2];
    float tint[4];
    float background[4];
    float blurStepUV[2];
    float tile;
    float dpiScale;
};
static_assert(sizeof(GlassConstants) % 16 == 0);

void SetRgb(float out[4], uint32_t rgb, float a) {
    out[0] = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
    out[1] = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f;
    out[2] = static_cast<float>(rgb & 0xFF) / 255.0f;
    out[3] = a;
}

D2D1_COLOR_F Color(uint32_t rgb, float alpha = 1.0f) { return D2D1::ColorF(rgb, alpha); }

bool FontFamilyExists(IDWriteFactory* factory, const wchar_t* family) {
    Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
    if (FAILED(factory->GetSystemFontCollection(&fonts))) return false;
    UINT32 index = 0;
    BOOL exists = FALSE;
    return SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists;
}

const wchar_t* PickFont(IDWriteFactory* factory, std::initializer_list<const wchar_t*> candidates) {
    for (const wchar_t* name : candidates)
        if (FontFamilyExists(factory, name)) return name;
    return L"Segoe UI";
}

HRESULT MakeFormat(IDWriteFactory* factory, const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight,
                   DWRITE_TEXT_ALIGNMENT align, IDWriteTextFormat** out) {
    HRESULT hr = factory->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                           DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", out);
    if (FAILED(hr)) return hr;
    (*out)->SetTextAlignment(align);
    (*out)->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    (*out)->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    return S_OK;
}

constexpr std::array<const wchar_t*, 12> kMonthNames = {L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun",
                                                        L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec"};
constexpr wchar_t kWeekdayInitials[] = L"SMTWTFS";

}  // namespace

// ---------------------------------------------------------------------------------------------
// Setup

bool Renderer::Initialize(HWND hwnd, UINT widthPx, UINT heightPx, float dpi) {
    hwnd_ = hwnd;
    width_ = std::max(1u, widthPx);
    height_ = std::max(1u, heightPx);
    dpi_ = dpi;
    return CreateDeviceIndependentResources() && CreateDeviceResources();
}

bool Renderer::CreateDeviceIndependentResources() {
    D2D1_FACTORY_OPTIONS options{};
#ifdef _DEBUG
    options.debugLevel = D2D1_DEBUG_LEVEL_INFORMATION;
#endif
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options,
                                 reinterpret_cast<void**>(d2dFactory_.GetAddressOf()))))
        return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()))))
        return false;

    const wchar_t* ui = PickFont(dwrite_.Get(), {L"Segoe UI Variable Text", L"Segoe UI"});
    const wchar_t* mono = PickFont(dwrite_.Get(), {L"Cascadia Mono", L"Consolas"});

    return SUCCEEDED(MakeFormat(dwrite_.Get(), ui, 17.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                DWRITE_TEXT_ALIGNMENT_CENTER, &yearFormat_)) &&
           SUCCEEDED(MakeFormat(dwrite_.Get(), ui, 22.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_CENTER,
                                &arrowFormat_)) &&
           SUCCEEDED(MakeFormat(dwrite_.Get(), mono, 10.0f, DWRITE_FONT_WEIGHT_NORMAL,
                                DWRITE_TEXT_ALIGNMENT_CENTER, &monoFormat_)) &&
           SUCCEEDED(MakeFormat(dwrite_.Get(), ui, 11.0f, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_TEXT_ALIGNMENT_LEADING,
                                &legendFormat_));
}

bool Renderer::CreateDeviceResources() {
    constexpr UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    constexpr D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0,
                                            D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    HRESULT hr = E_FAIL;
    for (D3D_DRIVER_TYPE type : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
        hr = D3D11CreateDevice(nullptr, type, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
                               D3D11_SDK_VERSION, &d3dDevice_, nullptr, &d3dContext_);
        if (SUCCEEDED(hr)) break;
    }
    if (FAILED(hr)) return false;

    ComPtr<IDXGIDevice> dxgiDevice;
    if (FAILED(d3dDevice_.As(&dxgiDevice))) return false;

    ComPtr<IDXGIFactory2> dxgiFactory;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&dxgiFactory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = width_;
    desc.Height = height_;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    desc.Scaling = DXGI_SCALING_STRETCH;
    if (FAILED(dxgiFactory->CreateSwapChainForComposition(d3dDevice_.Get(), &desc, nullptr, &swapChain_)))
        return false;

    // DirectComposition: window -> target -> visual -> swap chain.
    if (FAILED(DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&dcompDevice_)))) return false;
    if (FAILED(dcompDevice_->CreateTargetForHwnd(hwnd_, TRUE, &dcompTarget_))) return false;
    if (FAILED(dcompDevice_->CreateVisual(&dcompVisual_))) return false;
    if (FAILED(dcompVisual_->SetContent(swapChain_.Get()))) return false;
    if (FAILED(dcompTarget_->SetRoot(dcompVisual_.Get()))) return false;
    if (FAILED(dcompDevice_->Commit())) return false;

    // Direct2D on the same DXGI device.
    if (FAILED(d2dFactory_->CreateDevice(dxgiDevice.Get(), &d2dDevice_))) return false;
    if (FAILED(d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc_))) return false;
    // Grayscale AA: ClearType needs an opaque target, ours has alpha.
    dc_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (FAILED(dc_->CreateSolidColorBrush(Color(0xFFFFFF), &brush_))) return false;

    deviceLost_ = false;
    if (!CreateTargetBitmap()) return false;
    if (CreateGlassResources() && hasWallpaperSource_) UploadWallpaper();  // glass is optional: ignore failure
    return true;
}

bool Renderer::CreateGlassResources() {
    if (FAILED(d3dDevice_->CreateVertexShader(g_GlassVS, sizeof(g_GlassVS), nullptr, &glassVS_)) ||
        FAILED(d3dDevice_->CreatePixelShader(g_GlassPS, sizeof(g_GlassPS), nullptr, &glassPS_)))
        return false;

    D3D11_BUFFER_DESC cb{};
    cb.ByteWidth = sizeof(GlassConstants);
    cb.Usage = D3D11_USAGE_DEFAULT;
    cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(d3dDevice_->CreateBuffer(&cb, nullptr, &glassCB_))) return false;

    D3D11_SAMPLER_DESC s{};
    s.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    s.AddressU = s.AddressV = s.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    s.MaxLOD = D3D11_FLOAT32_MAX;
    return SUCCEEDED(d3dDevice_->CreateSamplerState(&s, &linearClamp_));
}

void Renderer::SetWallpaper(const WallpaperSource* source, float resolutionScale) {
    if (!source) {
        hasWallpaperSource_ = false;
        wallpaperSRV_.Reset();  // free the texture while glass is off
        return;
    }
    if (hasWallpaperSource_ && wallpaperSRV_ && *source == wallpaperSource_ &&
        resolutionScale == wallpaperResolutionScale_)
        return;
    hasWallpaperSource_ = true;
    wallpaperSource_ = *source;
    wallpaperResolutionScale_ = resolutionScale;
    if (d3dDevice_) UploadWallpaper();
}

bool Renderer::UploadWallpaper() {
    wallpaperSRV_.Reset();
    WallpaperImage image;
    if (!LoadWallpaperImage(wallpaperSource_, wallpaperResolutionScale_, image)) return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = image.width;
    desc.Height = image.height;
    desc.MipLevels = 0;  // full chain, filled by GenerateMips (the blur reads from it)
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
    ComPtr<ID3D11Texture2D> texture;
    if (FAILED(d3dDevice_->CreateTexture2D(&desc, nullptr, &texture))) return false;
    d3dContext_->UpdateSubresource(texture.Get(), 0, nullptr, image.bgra.data(), image.width * 4, 0);
    if (FAILED(d3dDevice_->CreateShaderResourceView(texture.Get(), nullptr, &wallpaperSRV_))) return false;
    d3dContext_->GenerateMips(wallpaperSRV_.Get());

    texture->GetDesc(&desc);
    wallpaperMips_ = desc.MipLevels;
    wallpaperTexW_ = image.width;
    wallpaperTexH_ = image.height;
    wallpaperSrcW_ = image.sourceWidth;
    wallpaperSrcH_ = image.sourceHeight;
    return true;
}

bool Renderer::CreateTargetBitmap() {
    ComPtr<IDXGISurface> surface;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;
    const D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_, dpi_);
    if (FAILED(dc_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &targetBitmap_))) return false;
    dc_->SetTarget(targetBitmap_.Get());
    dc_->SetDpi(dpi_, dpi_);  // all drawing is in DIPs

    // D3D view of the same buffer for the glass pass. (D3D11 aliases buffer 0 to the current
    // back buffer of a flip-model swap chain, so this stays valid across Present.)
    ComPtr<ID3D11Texture2D> backBuffer;
    if (FAILED(swapChain_->GetBuffer(0, IID_PPV_ARGS(&backBuffer)))) return false;
    return SUCCEEDED(d3dDevice_->CreateRenderTargetView(backBuffer.Get(), nullptr, &backBufferRTV_));
}

void Renderer::DiscardDeviceResources() {
    if (dc_) dc_->SetTarget(nullptr);
    if (d3dContext_) d3dContext_->ClearState();
    wallpaperSRV_.Reset();
    linearClamp_.Reset();
    glassCB_.Reset();
    glassPS_.Reset();
    glassVS_.Reset();
    backBufferRTV_.Reset();
    brush_.Reset();
    targetBitmap_.Reset();
    dc_.Reset();
    d2dDevice_.Reset();
    dcompVisual_.Reset();
    dcompTarget_.Reset();
    dcompDevice_.Reset();
    swapChain_.Reset();
    d3dContext_.Reset();
    d3dDevice_.Reset();
}

void Renderer::Resize(UINT widthPx, UINT heightPx, float dpi) {
    widthPx = std::max(1u, widthPx);
    heightPx = std::max(1u, heightPx);
    if (widthPx == width_ && heightPx == height_ && dpi == dpi_) return;
    width_ = widthPx;
    height_ = heightPx;
    dpi_ = dpi;
    if (!swapChain_) return;  // recreated at the right size on next Render

    dc_->SetTarget(nullptr);
    targetBitmap_.Reset();
    backBufferRTV_.Reset();
    d3dContext_->ClearState();  // all back-buffer references must be gone before ResizeBuffers
    const HRESULT hr = swapChain_->ResizeBuffers(0, width_, height_, DXGI_FORMAT_UNKNOWN, 0);
    if (FAILED(hr) || !CreateTargetBitmap()) DiscardDeviceResources();
}

// ---------------------------------------------------------------------------------------------
// Frame

void Renderer::Render(const cal::YearGrid& grid, const Layout& layout, const Theme& theme, const GlassParams& glass,
                      POINT widgetScreenPos) {
    if (!dc_ && !CreateDeviceResources()) {
        DiscardDeviceResources();
        return;
    }

    BackgroundPass(layout, theme, glass, widgetScreenPos);
    ContentPass(grid, layout, theme);
    const HRESULT hr = Present();

    if (deviceLost_ || hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        DiscardDeviceResources();
        InvalidateRect(hwnd_, nullptr, FALSE);  // recreate and redraw on the next WM_PAINT
    }
}

void Renderer::CheckEndDraw(HRESULT hr) {
    if (hr == D2DERR_RECREATE_TARGET || FAILED(hr)) deviceLost_ = true;
}

// Everything "under" the content is produced here.
void Renderer::BackgroundPass(const Layout& layout, const Theme& theme, const GlassParams& glass,
                              POINT widgetScreenPos) {
    if (glass.enabled && wallpaperSRV_ && glassPS_ && backBufferRTV_)
        GlassPass(layout, theme, glass, widgetScreenPos);
    else
        SolidPanelPass(layout, theme);
}

void Renderer::GlassPass(const Layout& layout, const Theme& theme, const GlassParams& glass, POINT widgetScreenPos) {
    const float scale = dpi_ / 96.0f;
    const RECT& canvas = wallpaperSource_.canvas;
    const WallpaperRect image = computeWallpaperRect(
        wallpaperSource_.fit, static_cast<float>(wallpaperSrcW_), static_cast<float>(wallpaperSrcH_),
        static_cast<float>(canvas.right - canvas.left), static_cast<float>(canvas.bottom - canvas.top));

    GlassConstants k{};
    k.panelSize[0] = static_cast<float>(width_);
    k.panelSize[1] = static_cast<float>(height_);
    k.cornerRadius = layout.cornerRadius * scale;
    k.refraction = glass.refraction * scale;
    k.bezel = std::max(1.0f, std::max(k.refraction, 10.0f * scale));
    k.widgetOrigin[0] = static_cast<float>(widgetScreenPos.x - canvas.left);
    k.widgetOrigin[1] = static_cast<float>(widgetScreenPos.y - canvas.top);
    k.imageOrigin[0] = image.x;
    k.imageOrigin[1] = image.y;
    k.imageSize[0] = std::max(1.0f, image.width);
    k.imageSize[1] = std::max(1.0f, image.height);
    SetRgb(k.tint, theme.panel, std::clamp(glass.tintOpacity, 0.0f, 1.0f));
    SetRgb(k.background, wallpaperSource_.background, 1.0f);
    k.tile = wallpaperSource_.fit == WallpaperFit::Tile ? 1.0f : 0.0f;
    k.dpiScale = scale;

    // Blur: 5x5 taps spaced 2^lod texels apart reach ~2 * 2^lod texels = the requested radius.
    const float blurPx = glass.blur * scale;
    const float texelPx = k.imageSize[0] / static_cast<float>(std::max(1u, wallpaperTexW_));  // screen px per texel
    if (blurPx >= 0.5f && wallpaperTexW_ > 1) {
        const float step = blurPx / (2.0f * texelPx);  // tap spacing in level-0 texels
        // Read from the mip whose texels match the tap spacing, so taps don't skip detail (no aliasing).
        k.blurLod = std::clamp(std::log2(std::max(step, 1.0f)), 0.0f, static_cast<float>(wallpaperMips_ - 1));
        k.blurStepUV[0] = step / static_cast<float>(wallpaperTexW_);
        k.blurStepUV[1] = step / static_cast<float>(wallpaperTexH_);
    }

    ID3D11DeviceContext* ctx = d3dContext_.Get();
    ctx->UpdateSubresource(glassCB_.Get(), 0, nullptr, &k, 0, 0);

    // D2D shares this context's device: set every piece of state we rely on.
    ID3D11RenderTargetView* rtv = backBufferRTV_.Get();
    ctx->OMSetRenderTargets(1, &rtv, nullptr);
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
    ctx->RSSetViewports(1, &viewport);
    ctx->RSSetState(nullptr);
    ctx->OMSetBlendState(nullptr, nullptr, 0xFFFFFFFF);  // shader writes final premultiplied pixels
    ctx->OMSetDepthStencilState(nullptr, 0);
    ctx->IASetInputLayout(nullptr);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(glassVS_.Get(), nullptr, 0);
    ctx->PSSetShader(glassPS_.Get(), nullptr, 0);
    ID3D11Buffer* cbs[] = {glassCB_.Get()};
    ctx->PSSetConstantBuffers(0, 1, cbs);
    ID3D11ShaderResourceView* srvs[] = {wallpaperSRV_.Get()};
    ctx->PSSetShaderResources(0, 1, srvs);
    ID3D11SamplerState* samplers[] = {linearClamp_.Get()};
    ctx->PSSetSamplers(0, 1, samplers);

    ctx->Draw(3, 0);

    // Unbind so D2D can use the back buffer.
    ID3D11ShaderResourceView* nullSrv[] = {nullptr};
    ctx->PSSetShaderResources(0, 1, nullSrv);
    ctx->OMSetRenderTargets(0, nullptr, nullptr);
}

void Renderer::SolidPanelPass(const Layout& layout, const Theme& theme) {
    dc_->BeginDraw();
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());
    dc_->Clear(D2D1::ColorF(0, 0.0f));  // fully transparent outside the panel

    const D2D1_ROUNDED_RECT panel =
        D2D1::RoundedRect(D2D1::RectF(0, 0, layout.width, layout.height), layout.cornerRadius, layout.cornerRadius);
    brush_->SetColor(Color(theme.panel));
    dc_->FillRoundedRectangle(panel, brush_.Get());

    // Hairline edge so the panel reads on dark wallpapers too.
    const D2D1_ROUNDED_RECT edge = D2D1::RoundedRect(
        D2D1::RectF(0.5f, 0.5f, layout.width - 0.5f, layout.height - 0.5f), layout.cornerRadius - 0.5f,
        layout.cornerRadius - 0.5f);
    brush_->SetColor(Color(0xFFFFFF, 0.06f));
    dc_->DrawRoundedRectangle(edge, brush_.Get(), 1.0f);

    CheckEndDraw(dc_->EndDraw());
}

void Renderer::ContentPass(const cal::YearGrid& grid, const Layout& layout, const Theme& theme) {
    if (deviceLost_) return;
    dc_->BeginDraw();
    dc_->SetTransform(D2D1::Matrix3x2F::Identity());

    auto rect = [](const RectF& r) { return D2D1::RectF(r.left, r.top, r.right, r.bottom); };

    // Header: ‹  2026  ›
    const std::wstring year = std::to_wstring(grid.year);
    brush_->SetColor(Color(theme.text));
    dc_->DrawText(year.c_str(), static_cast<UINT32>(year.size()), yearFormat_.Get(), rect(layout.yearText),
                  brush_.Get());
    brush_->SetColor(Color(theme.mutedText, 1.0f));
    dc_->DrawText(L"‹", 1, arrowFormat_.Get(), rect(layout.prevArrow), brush_.Get());
    dc_->DrawText(L"›", 1, arrowFormat_.Get(), rect(layout.nextArrow), brush_.Get());

    // Weekday initials over every column.
    const float half = layout.pitch * 0.5f;
    for (int c = 0; c < cal::kColumns; ++c) {
        const float x = layout.columnCenterX(c);
        const wchar_t letter = kWeekdayInitials[cal::weekdayOfColumn(c, grid.weekStart)];
        dc_->DrawText(&letter, 1, monoFormat_.Get(),
                      D2D1::RectF(x - half, layout.weekdayRowTop, x + half, layout.weekdayRowBottom), brush_.Get());
    }

    // Month labels.
    monoFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    for (int m = 0; m < cal::kMonths; ++m) {
        const float y = layout.rowCenterY(m);
        const wchar_t* name = kMonthNames[static_cast<size_t>(m)];
        dc_->DrawText(name, 3, monoFormat_.Get(),
                      D2D1::RectF(layout.monthLabelLeft, y - half, layout.monthLabelRight, y + half), brush_.Get());
    }
    monoFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);

    // Dots. "Today" is drawn last so its glow sits above neighbouring dots.
    bool hasToday = false;
    D2D1_POINT_2F todayCenter{};
    for (int m = 0; m < cal::kMonths; ++m) {
        const auto& row = grid.cells[static_cast<size_t>(m)];
        for (int c = 0; c < cal::kColumns; ++c) {
            const cal::Cell& cell = row[static_cast<size_t>(c)];
            const D2D1_POINT_2F center{layout.columnCenterX(c), layout.rowCenterY(m)};
            uint32_t color = theme.empty;
            switch (cell.state) {
                case cal::DayState::Empty: color = theme.empty; break;
                case cal::DayState::Past: color = theme.past; break;
                case cal::DayState::Ahead: color = theme.ahead; break;
                case cal::DayState::Today:
                    hasToday = true;
                    todayCenter = center;
                    continue;
            }
            brush_->SetColor(Color(color));
            dc_->FillEllipse(D2D1::Ellipse(center, layout.dotRadius, layout.dotRadius), brush_.Get());
        }
    }

    if (hasToday) {
        const D2D1_GRADIENT_STOP stops[] = {
            {0.0f, Color(theme.today, 0.55f)},
            {0.45f, Color(theme.today, 0.18f)},
            {1.0f, Color(theme.today, 0.0f)},
        };
        ComPtr<ID2D1GradientStopCollection> stopCollection;
        ComPtr<ID2D1RadialGradientBrush> glow;
        if (SUCCEEDED(dc_->CreateGradientStopCollection(stops, 3, &stopCollection)) &&
            SUCCEEDED(dc_->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(todayCenter, D2D1::Point2F(), layout.glowRadius, layout.glowRadius),
                stopCollection.Get(), &glow))) {
            dc_->FillEllipse(D2D1::Ellipse(todayCenter, layout.glowRadius, layout.glowRadius), glow.Get());
        }
        brush_->SetColor(Color(theme.today));
        dc_->FillEllipse(D2D1::Ellipse(todayCenter, layout.todayRadius, layout.todayRadius), brush_.Get());
    }

    DrawLegend(layout, theme);

    CheckEndDraw(dc_->EndDraw());
}

void Renderer::DrawLegend(const Layout& layout, const Theme& theme) {
    struct Item {
        const wchar_t* label;
        uint32_t color;
    };
    const Item items[] = {{L"past", theme.past}, {L"today", theme.today}, {L"ahead", theme.ahead}};
    constexpr float kDotGap = 6.0f;
    constexpr float kItemGap = 18.0f;
    const float dotD = layout.legendDotRadius * 2.0f;

    ComPtr<IDWriteTextLayout> layouts[3];
    float widths[3] = {};
    float total = 0;
    for (int i = 0; i < 3; ++i) {
        const auto& it = items[i];
        if (FAILED(dwrite_->CreateTextLayout(it.label, static_cast<UINT32>(wcslen(it.label)), legendFormat_.Get(),
                                             1000.0f, 20.0f, &layouts[i])))
            return;
        DWRITE_TEXT_METRICS metrics{};
        layouts[i]->GetMetrics(&metrics);
        widths[i] = metrics.widthIncludingTrailingWhitespace;
        total += dotD + kDotGap + widths[i] + (i < 2 ? kItemGap : 0.0f);
    }

    float x = (layout.width - total) * 0.5f;
    const float cy = layout.legendCenterY;
    for (int i = 0; i < 3; ++i) {
        brush_->SetColor(Color(items[i].color));
        dc_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(x + layout.legendDotRadius, cy), layout.legendDotRadius,
                                       layout.legendDotRadius),
                         brush_.Get());
        x += dotD + kDotGap;
        brush_->SetColor(Color(theme.mutedText));
        dc_->DrawTextLayout(D2D1::Point2F(x, cy - 10.0f), layouts[i].Get(), brush_.Get());
        x += widths[i] + kItemGap;
    }
}

HRESULT Renderer::Present() {
    if (deviceLost_) return S_OK;
    return swapChain_->Present(1, 0);
}
