#include "tray.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cwchar>
#include <vector>

namespace {

constexpr UINT kTrayId = 1;

}  // namespace

HICON CreateDotGridIcon(int size) {
    size = std::max(16, size);
    BITMAPV5HEADER bi{};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = size;
    bi.bV5Height = -size;  // top-down
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP color = CreateDIBSection(screen, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!color) return nullptr;

    // 3x3 dots: past (red) for the first four, today (amber), then ahead (green).
    constexpr uint32_t kColors[9] = {0xE5484D, 0xE5484D, 0xE5484D, 0xE5484D, 0xE0A526,
                                     0x2EB872, 0x2EB872, 0x2EB872, 0x2EB872};
    const float cell = static_cast<float>(size) / 3.0f;
    const float radius = cell * 0.36f;
    auto* px = static_cast<uint32_t*>(bits);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const float fx = static_cast<float>(x) + 0.5f, fy = static_cast<float>(y) + 0.5f;
            const int cx = std::min(2, static_cast<int>(fx / cell)), cy = std::min(2, static_cast<int>(fy / cell));
            const float dx = fx - (static_cast<float>(cx) + 0.5f) * cell;
            const float dy = fy - (static_cast<float>(cy) + 0.5f) * cell;
            const float coverage = std::clamp(radius + 0.5f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            const uint32_t rgb = kColors[cy * 3 + cx];
            const auto a = static_cast<uint32_t>(std::lround(coverage * 255.0f));
            const auto premul = [&](uint32_t c) { return (c * a + 127) / 255; };
            px[y * size + x] = (a << 24) | (premul((rgb >> 16) & 0xFF) << 16) | (premul((rgb >> 8) & 0xFF) << 8) |
                               premul(rgb & 0xFF);
        }
    }

    // Mask is ignored for 32-bit alpha icons but must exist; make it all-zero (opaque per alpha).
    const std::vector<uint8_t> maskBits(static_cast<size_t>((size + 15) / 16 * 2 * size), 0);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, maskBits.data());
    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return icon;
}

bool TrayIcon::Add(HWND owner, UINT callbackMessage, const wchar_t* tooltip) {
    owner_ = owner;
    callback_ = callbackMessage;
    wcsncpy_s(tip_, tooltip, _TRUNCATE);
    return Readd();
}

bool TrayIcon::Readd() {
    if (!owner_) return false;
    if (added_) Remove();

    if (icon_) DestroyIcon(icon_);
    icon_ = CreateDotGridIcon(GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(owner_)));

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = owner_;
    nid.uID = kTrayId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid.uCallbackMessage = callback_;
    nid.hIcon = icon_;
    wcsncpy_s(nid.szTip, tip_, _TRUNCATE);
    if (!Shell_NotifyIconW(NIM_ADD, &nid)) return false;
    nid.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &nid);
    added_ = true;
    return true;
}

void TrayIcon::Remove() {
    if (added_) {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = owner_;
        nid.uID = kTrayId;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        added_ = false;
    }
    if (icon_) {
        DestroyIcon(icon_);
        icon_ = nullptr;
    }
}
