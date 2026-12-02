#include "app_host.h"

#include <shellapi.h>
#include <windowsx.h>
#include <wtsapi32.h>

#include <algorithm>
#include <cstdint>

#include "autostart.h"
#include "desktop_pin.h"

namespace {

constexpr wchar_t kHostClass[] = L"AnnualCalendarHost";

constexpr UINT WM_APP_WIDGET_GONE = WM_APP + 1;
constexpr UINT WM_APP_TRAY = WM_APP + 2;

constexpr UINT_PTR kRepinTimer = 1;
constexpr UINT_PTR kMidnightTimer = 2;
constexpr UINT kRepinIntervalMs = 1500;
constexpr int kRepinFallbackAfter = 3;  // show an unpinned widget after this many failed attempts
constexpr int kRepinMaxAttempts = 60;   // keep trying to pin for ~90 s

// GUID_CONSOLE_DISPLAY_STATE: display off/on/dimmed (covers wake from Modern Standby).
constexpr GUID kConsoleDisplayState = {0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};

enum MenuId : UINT {
    IDM_LOCK = 100,
    IDM_AUTOSTART,
    IDM_GLASS,
    IDM_RESET_YEAR,
    IDM_EXIT,
};

cal::Date Today() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return {st.wYear, st.wMonth, st.wDay};
}

uint64_t ToU64(const FILETIME& ft) { return (uint64_t{ft.dwHighDateTime} << 32) | ft.dwLowDateTime; }

// Milliseconds until the next local midnight, DST-correct (local midnight converted to UTC).
UINT MsUntilNextLocalMidnight() {
    constexpr uint64_t kDay = 24ull * 60 * 60 * 10'000'000;  // 100 ns units
    SYSTEMTIME local{};
    GetLocalTime(&local);
    local.wHour = local.wMinute = local.wSecond = local.wMilliseconds = 0;

    FILETIME ft{};
    SystemTimeToFileTime(&local, &ft);  // pure calendar arithmetic, no time zone involved
    const uint64_t tomorrow = ToU64(ft) + kDay;
    ft.dwLowDateTime = static_cast<DWORD>(tomorrow);
    ft.dwHighDateTime = static_cast<DWORD>(tomorrow >> 32);
    SYSTEMTIME midnightLocal{}, midnightUtc{};
    FileTimeToSystemTime(&ft, &midnightLocal);

    FILETIME target{}, now{};
    if (!TzSpecificLocalTimeToSystemTime(nullptr, &midnightLocal, &midnightUtc) ||
        !SystemTimeToFileTime(&midnightUtc, &target))
        return 60 * 60 * 1000;  // shouldn't happen; check again in an hour
    GetSystemTimeAsFileTime(&now);

    const uint64_t t = ToU64(target), n = ToU64(now);
    const uint64_t ms = t > n ? (t - n) / 10'000 : 0;
    return static_cast<UINT>(std::clamp<uint64_t>(ms + 500, 1'000, 25ull * 60 * 60 * 1000));
}

}  // namespace

bool AppHost::Create(HINSTANCE instance) {
    instance_ = instance;
    config_ = LoadConfig();
    today_ = Today();
    view_ = {ViewMode::Year, today_.year, today_.month};

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &AppHost::WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClass;
    if (!RegisterClassExW(&wc)) return false;

    // A hidden *top-level* window (not message-only) so it receives broadcast messages.
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"Annual Calendar", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                            instance, this);
    if (!hwnd_) return false;

    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");
    // Allow TaskbarCreated through UIPI filtering in case we ever run elevated.
    ChangeWindowMessageFilterEx(hwnd_, taskbarCreatedMsg_, MSGFLT_ALLOW, nullptr);
    WTSRegisterSessionNotification(hwnd_, NOTIFY_FOR_THIS_SESSION);
    displayNotify_ = RegisterPowerSettingNotification(hwnd_, &kConsoleDisplayState, DEVICE_NOTIFY_WINDOW_HANDLE);

    tray_.Add(hwnd_, WM_APP_TRAY, L"Annual Calendar");  // may fail if Explorer isn't up; re-added on TaskbarCreated
    EnsurePinned();  // if the desktop isn't ready, the repin timer creates the widget later
    ScheduleMidnight();
    return true;
}

// ---------------------------------------------------------------------------------------------
// Widget lifetime

void AppHost::CreateWidget(HWND desktopHost) {
    if (widget_) view_ = widget_->GetViewState();
    widget_.reset();  // destroys the old window quietly

    WidgetOptions options;
    options.hasPosition = config_.hasPosition;
    options.position = {config_.x, config_.y};
    options.monitor = config_.monitor;
    options.locked = config_.locked;
    options.view = view_;
    options.weekStart = config_.weekStart;
    options.layout = config_.layout;
    options.theme = config_.theme;
    options.glass = config_.glass;

    auto widget = std::make_unique<AppWindow>(*this);
    if (widget->Create(instance_, desktopHost, options)) widget_ = std::move(widget);
}

void AppHost::EnsurePinned() {
    HWND desktop = FindDesktopHost();
    if (widget_ && widget_->IsAlive() && widget_->IsPinned() && widget_->Parent() == desktop) return;

    if (desktop) {
        KillTimer(hwnd_, kRepinTimer);
        repinAttempts_ = 0;
        CreateWidget(desktop);
        if (widget_ && widget_->IsPinned()) return;
    }
    // Desktop not ready (Explorer starting) or pinning failed: retry for a while.
    repinAttempts_ = 0;
    SetTimer(hwnd_, kRepinTimer, kRepinIntervalMs, nullptr);
}

void AppHost::OnRepinTimer() {
    ++repinAttempts_;
    if (HWND desktop = FindDesktopHost()) {
        KillTimer(hwnd_, kRepinTimer);
        CreateWidget(desktop);
        if (widget_ && widget_->IsPinned()) {
            repinAttempts_ = 0;
            return;
        }
    }
    if ((!widget_ || !widget_->IsAlive()) && repinAttempts_ >= kRepinFallbackAfter)
        CreateWidget(nullptr);  // unpinned, bottom-most fallback so the widget is still visible
    if (repinAttempts_ >= kRepinMaxAttempts) KillTimer(hwnd_, kRepinTimer);
}

void AppHost::OnWidgetDestroyed() {
    // Called from inside the widget's WM_DESTROY: don't delete it here.
    if (widget_) view_ = widget_->GetViewState();
    PostMessageW(hwnd_, WM_APP_WIDGET_GONE, 0, 0);
}

void AppHost::OnWidgetMoved(POINT p) {
    config_.hasPosition = true;
    config_.x = p.x;
    config_.y = p.y;
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi)) config_.monitor = mi.szDevice;
    SaveConfig(config_);
}

void AppHost::OnWidgetContextMenu(POINT pt) { ShowMenu(pt); }

void AppHost::OnWeekStartChanged(int weekStart) {
    config_.weekStart = weekStart;
    SaveConfig(config_);
}

// ---------------------------------------------------------------------------------------------
// Day rollover

void AppHost::CheckDay() {
    const cal::Date now = Today();
    if (widget_) {
        // Follows to the new year/month if it was showing the one "today" just left; redraws.
        if (now != today_) widget_->OnDayChanged(today_, now);
        widget_->RefreshWallpaper();  // slideshow / Spotlight may have changed it meanwhile
        widget_->Redraw();            // the widget reads today's date when it renders
    }
    today_ = now;
    ScheduleMidnight();
}

void AppHost::ScheduleMidnight() { SetTimer(hwnd_, kMidnightTimer, MsUntilNextLocalMidnight(), nullptr); }

// ---------------------------------------------------------------------------------------------
// Menu (shared by the tray icon and right-click on the widget)

void AppHost::ShowMenu(POINT pt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const auto check = [](bool on) { return static_cast<UINT>(MF_STRING | (on ? MF_CHECKED : MF_UNCHECKED)); };
    AppendMenuW(menu, check(config_.locked), IDM_LOCK, L"Lock position");
    AppendMenuW(menu, check(IsAutostartEnabled()), IDM_AUTOSTART, L"Start with Windows");
    AppendMenuW(menu, check(config_.glass.enabled), IDM_GLASS, L"Liquid Glass");
    const bool monthView = widget_ && widget_->GetViewState().mode == ViewMode::Month;
    AppendMenuW(menu, MF_STRING, IDM_RESET_YEAR, monthView ? L"Reset to current month" : L"Reset to current year");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_EXIT, L"Exit");

    SetForegroundWindow(hwnd_);  // required so the menu closes when clicking elsewhere
    const UINT cmd = static_cast<UINT>(TrackPopupMenuEx(
        menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (cmd) OnCommand(cmd);
}

void AppHost::OnCommand(UINT id) {
    switch (id) {
        case IDM_LOCK:
            config_.locked = !config_.locked;
            if (widget_) widget_->SetLocked(config_.locked);
            SaveConfig(config_);
            break;
        case IDM_AUTOSTART:
            SetAutostart(!IsAutostartEnabled());
            break;
        case IDM_GLASS:
            config_.glass.enabled = !config_.glass.enabled;
            if (widget_) widget_->SetGlass(config_.glass);
            SaveConfig(config_);
            break;
        case IDM_RESET_YEAR:
            if (widget_) widget_->ShowToday();
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd_);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------------------------
// Messages

LRESULT CALLBACK AppHost::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<AppHost*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<AppHost*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    return self ? self->HandleMessage(msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT AppHost::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (taskbarCreatedMsg_ && msg == taskbarCreatedMsg_) {  // Explorer (re)started
        tray_.Readd();
        EnsurePinned();
        return 0;
    }

    switch (msg) {
        case WM_APP_WIDGET_GONE:
            widget_.reset();
            repinAttempts_ = 0;
            SetTimer(hwnd_, kRepinTimer, kRepinIntervalMs, nullptr);
            return 0;

        case WM_APP_TRAY:
            switch (LOWORD(lParam)) {
                case WM_CONTEXTMENU:
                case NIN_SELECT:
                case NIN_KEYSELECT:
                    ShowMenu({GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)});
                    break;
                default:
                    break;
            }
            return 0;

        case WM_TIMER:
            if (wParam == kRepinTimer) OnRepinTimer();
            if (wParam == kMidnightTimer) CheckDay();
            return 0;

        case WM_TIMECHANGE:
            CheckDay();
            return 0;

        case WM_POWERBROADCAST:
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) {
                CheckDay();
            } else if (wParam == PBT_POWERSETTINGCHANGE) {
                const auto* setting = reinterpret_cast<const POWERBROADCAST_SETTING*>(lParam);
                if (setting && setting->PowerSetting == kConsoleDisplayState && setting->DataLength >= sizeof(DWORD) &&
                    *reinterpret_cast<const DWORD*>(setting->Data) == 1 /* on */)
                    CheckDay();
            }
            return TRUE;

        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_UNLOCK || wParam == WTS_CONSOLE_CONNECT) CheckDay();
            return 0;

        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:  // includes SPI_SETDESKWALLPAPER
            if (widget_) {
                widget_->RefreshDpi();
                widget_->RefreshWallpaper();
            }
            break;
        case WM_DPICHANGED:  // host is hidden; propagate, don't resize
            if (widget_) widget_->RefreshDpi();
            tray_.Readd();
            return 0;

        case WM_DESTROY:
            KillTimer(hwnd_, kRepinTimer);
            KillTimer(hwnd_, kMidnightTimer);
            if (displayNotify_) UnregisterPowerSettingNotification(displayNotify_);
            WTSUnRegisterSessionNotification(hwnd_);
            tray_.Remove();
            widget_.reset();
            PostQuitMessage(0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}
