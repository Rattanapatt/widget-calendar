#include "desktop_pin.h"

#include <shellscalingapi.h>

#include <cwchar>
#include <iterator>

namespace {

bool HostsDefView(HWND hwnd) { return FindWindowExW(hwnd, nullptr, L"SHELLDLL_DefView", nullptr) != nullptr; }

BOOL CALLBACK FindDefViewWorker(HWND hwnd, LPARAM lParam) {
    wchar_t cls[32];
    if (GetClassNameW(hwnd, cls, static_cast<int>(std::size(cls))) && wcscmp(cls, L"WorkerW") == 0 &&
        HostsDefView(hwnd)) {
        *reinterpret_cast<HWND*>(lParam) = hwnd;
        return FALSE;
    }
    return TRUE;
}

UINT DpiForMonitor(HMONITOR monitor) {
    UINT x = USER_DEFAULT_SCREEN_DPI, y = USER_DEFAULT_SCREEN_DPI;
    if (!monitor || FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &x, &y))) return USER_DEFAULT_SCREEN_DPI;
    return x;
}

}  // namespace

HWND FindDesktopHost() {
    HWND progman = FindWindowW(L"Progman", nullptr);
    if (!progman) return nullptr;

    // Ask Progman to create the WorkerW layer behind the icons (no-op if it already exists).
    DWORD_PTR result = 0;
    SendMessageTimeoutW(progman, 0x052C, 0xD, 0x1, SMTO_NORMAL, 1000, &result);

    if (HostsDefView(progman)) return progman;  // 24H2+ layout, or before the split

    HWND worker = nullptr;
    EnumWindows(&FindDefViewWorker, reinterpret_cast<LPARAM>(&worker));
    return worker;
}

UINT DpiForWindowMonitor(HWND hwnd) { return DpiForMonitor(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST)); }

UINT DpiForPoint(POINT pt) { return DpiForMonitor(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST)); }

HMONITOR FindMonitorByName(const std::wstring& deviceName) {
    if (deviceName.empty()) return nullptr;
    struct Search {
        const std::wstring* name;
        HMONITOR found;
    } search{&deviceName, nullptr};
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM lParam) -> BOOL {
            auto* s = reinterpret_cast<Search*>(lParam);
            MONITORINFOEXW mi{};
            mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(monitor, &mi) && _wcsicmp(mi.szDevice, s->name->c_str()) == 0) {
                s->found = monitor;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}
