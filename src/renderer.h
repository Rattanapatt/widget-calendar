#pragma once
// D3D11 + DXGI composition swap chain + DirectComposition, with D2D/DirectWrite content.
//
// Frame = BackgroundPass -> ContentPass -> Present.
//   BackgroundPass: solid rounded panel (D2D), or — when Liquid Glass is enabled and a wallpaper is
//                   loaded — a D3D11 full-screen pixel-shader pass (shaders/glass_ps.hlsl) that
//                   writes the back buffer directly.
//   ContentPass:    D2D text + dots on top. Must not depend on how the background was produced.

#include <windows.h>

#include <d2d1_1.h>
#include <d3d11.h>
#include <dcomp.h>
#include <dwrite.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include "calendar_model.h"
#include "layout.h"
#include "wallpaper.h"

#include <string>

// What to draw: only the grid for `mode` is used.
struct ViewModel {
    ViewMode mode = ViewMode::Year;
    cal::YearGrid year;
    cal::MonthGrid month;
};

class Renderer {
public:
    bool Initialize(HWND hwnd, UINT widthPx, UINT heightPx, float dpi);
    void Resize(UINT widthPx, UINT heightPx, float dpi);

    // Wallpaper for the glass pass; nullptr releases it. resolutionScale <= 1 trades detail for
    // memory (fine when the glass is blurred). Decoded again automatically after device loss.
    void SetWallpaper(const WallpaperSource* source, float resolutionScale);

    // widgetScreenPos: top-left of the widget in screen pixels (the glass samples what's under it).
    void Render(const ViewModel& view, const Layout& layout, const Theme& theme, const GlassParams& glass,
                POINT widgetScreenPos);

private:
    template <class T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    bool CreateDeviceIndependentResources();
    bool CreateDeviceResources();
    bool CreateGlassResources();
    bool CreateTargetBitmap();
    void DiscardDeviceResources();
    bool UploadWallpaper();

    void BackgroundPass(const Layout& layout, const Theme& theme, const GlassParams& glass, POINT widgetScreenPos);
    void SolidPanelPass(const Layout& layout, const Theme& theme);
    void GlassPass(const Layout& layout, const Theme& theme, const GlassParams& glass, POINT widgetScreenPos);
    void ContentPass(const ViewModel& view, const Layout& layout, const Theme& theme);
    HRESULT Present();

    void DrawYearView(const cal::YearGrid& grid, const Layout& layout, const Theme& theme);
    void DrawMonthView(const cal::MonthGrid& grid, const Layout& layout, const Theme& theme);
    void DrawHeader(const std::wstring& title, const RectF& titleRect, const RectF& prev, const RectF& next,
                    const Theme& theme);
    void DrawWeekdayLetter(int weekday, float centerX, float halfWidth, const Layout& layout);
    void DrawWeekStartToggle(int weekStart, const Layout& layout, const Theme& theme);
    void DrawDot(D2D1_POINT_2F center, cal::DayState state, float radius, const Theme& theme);
    void DrawToday(D2D1_POINT_2F center, float radius, float glowRadius, const Theme& theme);
    void DrawLegend(const Layout& layout, const Theme& theme);
    void CheckEndDraw(HRESULT hr);

    HWND hwnd_ = nullptr;
    UINT width_ = 1, height_ = 1;
    float dpi_ = 96.0f;
    bool deviceLost_ = false;

    // Device-independent
    ComPtr<ID2D1Factory1> d2dFactory_;
    ComPtr<IDWriteFactory> dwrite_;
    ComPtr<IDWriteTextFormat> yearFormat_, arrowFormat_, monoFormat_, legendFormat_;

    // Device-dependent
    ComPtr<ID3D11Device> d3dDevice_;
    ComPtr<ID3D11DeviceContext> d3dContext_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<IDCompositionDevice> dcompDevice_;
    ComPtr<IDCompositionTarget> dcompTarget_;
    ComPtr<IDCompositionVisual> dcompVisual_;
    ComPtr<ID2D1Device> d2dDevice_;
    ComPtr<ID2D1DeviceContext> dc_;
    ComPtr<ID2D1Bitmap1> targetBitmap_;              // D2D view of the back buffer
    ComPtr<ID3D11RenderTargetView> backBufferRTV_;   // D3D view of the same back buffer
    ComPtr<ID2D1SolidColorBrush> brush_;

    // Liquid Glass
    ComPtr<ID3D11VertexShader> glassVS_;
    ComPtr<ID3D11PixelShader> glassPS_;
    ComPtr<ID3D11Buffer> glassCB_;
    ComPtr<ID3D11SamplerState> linearClamp_;
    ComPtr<ID3D11ShaderResourceView> wallpaperSRV_;
    UINT wallpaperMips_ = 1;
    UINT wallpaperTexW_ = 0, wallpaperTexH_ = 0;
    UINT wallpaperSrcW_ = 0, wallpaperSrcH_ = 0;
    bool hasWallpaperSource_ = false;
    WallpaperSource wallpaperSource_;
    float wallpaperResolutionScale_ = 1.0f;
};
