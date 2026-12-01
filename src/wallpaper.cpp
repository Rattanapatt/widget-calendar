#include "wallpaper.h"

#include <knownfolders.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace {

bool FileExists(const std::wstring& path) {
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY);
}

// Windows keeps a copy of the current wallpaper here (used when the original file is gone).
std::wstring TranscodedWallpaperPath() {
    PWSTR appData = nullptr;
    std::wstring path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appData)))
        path = std::wstring(appData) + L"\\Microsoft\\Windows\\Themes\\TranscodedWallpaper";
    CoTaskMemFree(appData);
    return path;
}

uint32_t RgbFromColorRef(COLORREF c) {
    return (uint32_t{GetRValue(c)} << 16) | (uint32_t{GetGValue(c)} << 8) | GetBValue(c);
}

WallpaperFit FitFromPosition(DESKTOP_WALLPAPER_POSITION pos) {
    switch (pos) {
        case DWPOS_CENTER: return WallpaperFit::Center;
        case DWPOS_TILE: return WallpaperFit::Tile;
        case DWPOS_STRETCH: return WallpaperFit::Stretch;
        case DWPOS_FIT: return WallpaperFit::Fit;
        case DWPOS_SPAN: return WallpaperFit::Span;
        case DWPOS_FILL:
        default: return WallpaperFit::Fill;
    }
}

std::wstring TakeCoString(PWSTR s) {
    std::wstring out = s ? s : L"";
    CoTaskMemFree(s);
    return out;
}

}  // namespace

bool QueryWallpaper(HMONITOR monitor, WallpaperSource& out) {
    MONITORINFO mi{sizeof(mi)};
    if (!GetMonitorInfoW(monitor, &mi)) return false;

    WallpaperSource src;
    src.canvas = mi.rcMonitor;

    ComPtr<IDesktopWallpaper> dw;
    if (SUCCEEDED(CoCreateInstance(__uuidof(DesktopWallpaper), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw)))) {
        DESKTOP_WALLPAPER_POSITION pos = DWPOS_FILL;
        if (SUCCEEDED(dw->GetPosition(&pos))) src.fit = FitFromPosition(pos);
        COLORREF bg = 0;
        if (SUCCEEDED(dw->GetBackgroundColor(&bg))) src.background = RgbFromColorRef(bg);

        // Find this monitor's id by matching rectangles.
        UINT count = 0;
        dw->GetMonitorDevicePathCount(&count);
        for (UINT i = 0; i < count; ++i) {
            PWSTR id = nullptr;
            if (FAILED(dw->GetMonitorDevicePathAt(i, &id))) continue;
            const std::wstring monitorId = TakeCoString(id);
            RECT r{};
            if (SUCCEEDED(dw->GetMonitorRECT(monitorId.c_str(), &r)) && EqualRect(&r, &mi.rcMonitor)) {
                PWSTR path = nullptr;
                if (SUCCEEDED(dw->GetWallpaper(monitorId.c_str(), &path))) src.path = TakeCoString(path);
                break;
            }
        }
    } else {
        wchar_t path[MAX_PATH] = {};
        SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0);
        src.path = path;
    }

    if (src.fit == WallpaperFit::Span) {
        src.canvas = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
                      GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
                      GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    }
    if (!src.path.empty() && !FileExists(src.path)) {
        const std::wstring transcoded = TranscodedWallpaperPath();
        src.path = FileExists(transcoded) ? transcoded : std::wstring{};
    }
    out = std::move(src);
    return true;
}

bool LoadWallpaperImage(const WallpaperSource& source, float resolutionScale, WallpaperImage& out) {
    out = {};
    if (source.path.empty()) {  // solid colour: a single opaque pixel, stretched
        out.width = out.height = out.sourceWidth = out.sourceHeight = 1;
        out.bgra = {static_cast<uint8_t>(source.background & 0xFF),
                    static_cast<uint8_t>((source.background >> 8) & 0xFF),
                    static_cast<uint8_t>((source.background >> 16) & 0xFF), 0xFF};
        return true;
    }

    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))))
        return false;
    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic->CreateDecoderFromFilename(source.path.c_str(), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnDemand, &decoder)))
        return false;
    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame))) return false;
    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0) return false;
    out.sourceWidth = w;
    out.sourceHeight = h;

    // Never keep more pixels than are shown on screen (times resolutionScale).
    const float canvasW = static_cast<float>(source.canvas.right - source.canvas.left);
    const float canvasH = static_cast<float>(source.canvas.bottom - source.canvas.top);
    const WallpaperRect rect =
        computeWallpaperRect(source.fit, static_cast<float>(w), static_cast<float>(h), canvasW, canvasH);
    const float scale = std::clamp(rect.width / static_cast<float>(w) * resolutionScale, 0.01f, 1.0f);
    out.width = std::max(1u, static_cast<UINT>(std::lround(static_cast<float>(w) * scale)));
    out.height = std::max(1u, static_cast<UINT>(std::lround(static_cast<float>(h) * scale)));

    ComPtr<IWICBitmapSource> current = frame;
    if (out.width != w || out.height != h) {
        ComPtr<IWICBitmapScaler> scaler;
        if (FAILED(wic->CreateBitmapScaler(&scaler)) ||
            FAILED(scaler->Initialize(current.Get(), out.width, out.height, WICBitmapInterpolationModeFant)))
            return false;
        current = scaler;
    }
    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic->CreateFormatConverter(&converter)) ||
        FAILED(converter->Initialize(current.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr,
                                     0.0, WICBitmapPaletteTypeCustom)))
        return false;

    const UINT stride = out.width * 4;
    out.bgra.resize(static_cast<size_t>(stride) * out.height);
    if (FAILED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(out.bgra.size()), out.bgra.data())))
        return false;
    for (size_t i = 3; i < out.bgra.size(); i += 4) out.bgra[i] = 0xFF;  // wallpapers are opaque
    return true;
}
