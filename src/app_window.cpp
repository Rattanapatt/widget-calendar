#include "app_window.h"

#include <windowsx.h>

#include <cmath>

#include "desktop_pin.h"

namespace {

constexpr wchar_t kClassName[] = L"AnnualCalendarWidget";

}  // namespace

AppWindow::~AppWindow() {
    if (hwnd_) {
        quietDestroy_ = true;
        DestroyWindow(hwnd_);
    }
}

cal::Date AppWindow::Today() {
    SYSTEMTIME st{};
    GetLocalTime(&st);
    return {st.wYear, st.wMonth, st.wDay};
}

SIZE AppWindow::PixelSize() const {
    const float scale = static_cast<float>(dpi_) / USER_DEFAULT_SCREEN_DPI;
    return {static_cast<LONG>(std::ceil(layout_.width * scale)), static_cast<LONG>(std::ceil(layout_.height * scale))};
}

POINT AppWindow::ScreenTopLeft() const {
    RECT r{};
    if (hwnd_) GetWindowRect(hwnd_, &r);
    return {r.left, r.top};
}

bool AppWindow::Create(HINSTANCE instance, HWND desktopHost, const WidgetOptions& options) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &AppWindow::WndProc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (!RegisterClassExW(&wc)) return false;
        registered = true;
    }

    view_ = options.view;
    weekStart_ = options.weekStart;
    locked_ = options.locked;
    params_ = options.layout;
    theme_ = options.theme;
    glass_ = options.glass;
    layout_ = computeLayout(params_);

    // Decide where the widget goes (screen coords) and the DPI of that monitor.
    POINT pos = options.position;
    dpi_ = DpiForPoint(pos);
    SIZE size = PixelSize();
    bool usePos = options.hasPosition;
    if (usePos) {
        const RECT r{pos.x, pos.y, pos.x + size.cx, pos.y + size.cy};
        usePos = MonitorFromRect(&r, MONITOR_DEFAULTTONULL) != nullptr;  // still on a connected monitor?
    }
    if (!usePos) {
        // Centre on the saved monitor if it's still connected, else on the primary one.
        HMONITOR monitor = FindMonitorByName(options.monitor);
        if (!monitor) monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi{sizeof(mi)};
        GetMonitorInfoW(monitor, &mi);
        dpi_ = DpiForPoint({mi.rcWork.left, mi.rcWork.top});
        size = PixelSize();
        pos = {mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - size.cx) / 2,
               mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - size.cy) / 2};
    }

    constexpr DWORD exStyle = WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP;
    if (desktopHost) {
        hwnd_ = CreateWindowExW(exStyle, kClassName, L"Annual Calendar", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, size.cx,
                                size.cy, desktopHost, nullptr, instance, this);
        pinned_ = hwnd_ != nullptr;
    }
    if (!hwnd_) {
        hwnd_ = CreateWindowExW(exStyle, kClassName, L"Annual Calendar", WS_POPUP, 0, 0, size.cx, size.cy, nullptr,
                                nullptr, instance, this);
        pinned_ = false;
    }
    if (!hwnd_) return false;

    MoveToScreen(pos);
    // Pinned: top of the desktop host's children, i.e. above the icon view. Unpinned: bottom-most.
    SetWindowPos(hwnd_, pinned_ ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);

    if (!renderer_.Initialize(hwnd_, static_cast<UINT>(size.cx), static_cast<UINT>(size.cy),
                              static_cast<float>(dpi_)))
        return false;
    RefreshWallpaper();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd_);
    return true;
}

void AppWindow::MoveToScreen(POINT p) {
    if (pinned_) MapWindowPoints(HWND_DESKTOP, GetParent(hwnd_), &p, 1);  // child coords = parent client
    SetWindowPos(hwnd_, nullptr, p.x, p.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (glass_.enabled) Redraw();  // the glass shows what's under the widget, which just changed
}

void AppWindow::RefreshWallpaper() {
    if (!hwnd_) return;
    if (!glass_.enabled) {
        renderer_.SetWallpaper(nullptr, 1.0f);
        return;
    }
    WallpaperSource source;
    if (!QueryWallpaper(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), source)) return;
    // A blurred background doesn't need full resolution: halve it to save memory.
    const float blurPx = glass_.blur * static_cast<float>(dpi_) / USER_DEFAULT_SCREEN_DPI;
    renderer_.SetWallpaper(&source, blurPx >= 6.0f ? 0.5f : 1.0f);  // no-op if unchanged
    Redraw();
}

void AppWindow::SetGlass(const GlassParams& glass) {
    glass_ = glass;
    RefreshWallpaper();
    Redraw();
}

void AppWindow::Relayout() {
    layout_ = computeLayout(params_);
    const SIZE size = PixelSize();
    SetWindowPos(hwnd_, nullptr, 0, 0, size.cx, size.cy, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    renderer_.Resize(static_cast<UINT>(size.cx), static_cast<UINT>(size.cy), static_cast<float>(dpi_));
    Redraw();
}

void AppWindow::RefreshDpi() {
    if (!hwnd_) return;
    const UINT dpi = DpiForWindowMonitor(hwnd_);
    if (dpi != dpi_) {
        dpi_ = dpi;
        Relayout();
    } else {
        Redraw();
    }
}

void AppWindow::Redraw() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void AppWindow::Render() {
    ViewModel model;
    model.mode = view_.mode;
    if (view_.mode == ViewMode::Year)
        model.year = cal::buildYearGrid(view_.year, Today(), weekStart_);
    else
        model.month = cal::buildMonthGrid(view_.year, view_.month, Today(), weekStart_);
    renderer_.Render(model, layout_, theme_, glass_, ScreenTopLeft());
}

void AppWindow::SetView(const ViewState& view) {
    if (view.year < 1 || view.year > 9999 || view.month < 1 || view.month > 12) return;
    if (view.mode == view_.mode && view.year == view_.year && view.month == view_.month) return;
    view_ = view;
    Redraw();
}

void AppWindow::Navigate(int delta) {
    ViewState next = view_;
    if (next.mode == ViewMode::Year) {
        next.year += delta;
    } else {
        const int index = next.year * 12 + (next.month - 1) + delta;  // months since year 0
        next.year = index / 12;
        next.month = index % 12 + 1;
    }
    SetView(next);
}

void AppWindow::ShowToday() {
    const cal::Date today = Today();
    SetView({view_.mode, today.year, today.month});
}

void AppWindow::OnDayChanged(const cal::Date& before, const cal::Date& now) {
    const bool showingBefore = view_.mode == ViewMode::Year
                                   ? view_.year == before.year
                                   : view_.year == before.year && view_.month == before.month;
    if (showingBefore) SetView({view_.mode, now.year, now.month});
    Redraw();  // today's dot moved even if the page didn't
}

Hit AppWindow::HitTestClient(POINT client) const {
    const float toDip = USER_DEFAULT_SCREEN_DPI / static_cast<float>(dpi_);
    return hitTest(layout_, view_.mode, static_cast<float>(client.x) * toDip,
                   static_cast<float>(client.y) * toDip);
}

bool AppWindow::HandleClick(const Hit& hit) {
    switch (hit.target) {
        case HitTarget::Prev: Navigate(-1); return true;
        case HitTarget::Next: Navigate(+1); return true;
        case HitTarget::MonthLabel: SetView({ViewMode::Month, view_.year, hit.month}); return true;
        case HitTarget::Title: SetView({ViewMode::Year, view_.year, view_.month}); return true;
        case HitTarget::WeekStartSunday:
        case HitTarget::WeekStartMonday: {
            const int weekStart = hit.target == HitTarget::WeekStartSunday ? 0 : 1;
            if (weekStart != weekStart_) {
                weekStart_ = weekStart;
                events_.OnWeekStartChanged(weekStart);
                Redraw();
            }
            return true;
        }
        case HitTarget::None: break;
    }
    return false;
}

void AppWindow::EndDrag(bool commit) {
    if (!dragging_) return;
    dragging_ = false;
    if (GetCapture() == hwnd_) ReleaseCapture();
    if (!commit) return;
    RefreshDpi();        // dropped on a monitor with a different scale?
    RefreshWallpaper();  // ...or with a different wallpaper?
    events_.OnWidgetMoved(ScreenTopLeft());
}

LRESULT CALLBACK AppWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* self = static_cast<AppWindow*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<AppWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wParam, lParam);
    if (msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return self->HandleMessage(msg, wParam, lParam);
}

LRESULT AppWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd_, &ps);
            EndPaint(hwnd_, &ps);
            Render();
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;

        case WM_SIZE:
            renderer_.Resize(LOWORD(lParam), HIWORD(lParam), static_cast<float>(dpi_));
            return 0;

        // Never take activation/focus from whatever the user is doing.
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;

        // Unpinned fallback: stay at the bottom of the z-order.
        case WM_WINDOWPOSCHANGING:
            if (!pinned_) {
                auto* wp = reinterpret_cast<WINDOWPOS*>(lParam);
                wp->hwndInsertAfter = HWND_BOTTOM;
                wp->flags &= ~static_cast<UINT>(SWP_NOZORDER);
            }
            break;

        // Top-level (unpinned) gets WM_DPICHANGED; a child gets *_AFTERPARENT. Either way we use the
        // DPI of the monitor we're on, since a desktop child spans all monitors via its parent.
        case WM_DPICHANGED:
        case WM_DPICHANGED_AFTERPARENT:
            RefreshDpi();
            return 0;

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                POINT pt;
                GetCursorPos(&pt);
                ScreenToClient(hwnd_, &pt);
                if (HitTestClient(pt).target != HitTarget::None) {
                    SetCursor(LoadCursorW(nullptr, IDC_HAND));
                    return TRUE;
                }
                if (!locked_) {
                    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
                    return TRUE;
                }
            }
            break;

        case WM_LBUTTONDOWN: {
            const POINT client{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (HandleClick(HitTestClient(client))) return 0;
            if (!locked_) {
                dragging_ = true;
                GetCursorPos(&dragCursorStart_);
                dragWindowStart_ = ScreenTopLeft();
                SetCapture(hwnd_);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (dragging_) {
                POINT cur;
                GetCursorPos(&cur);
                MoveToScreen({dragWindowStart_.x + cur.x - dragCursorStart_.x,
                              dragWindowStart_.y + cur.y - dragCursorStart_.y});
            }
            return 0;
        case WM_LBUTTONUP:
            EndDrag(true);
            return 0;
        case WM_CAPTURECHANGED:
            if (dragging_ && reinterpret_cast<HWND>(lParam) != hwnd_) {
                dragging_ = false;
                RefreshDpi();
                RefreshWallpaper();
                events_.OnWidgetMoved(ScreenTopLeft());
            }
            return 0;

        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd_, &pt);
            events_.OnWidgetContextMenu(pt);
            return 0;
        }

        case WM_DESTROY:
            EndDrag(false);
            if (!quietDestroy_) events_.OnWidgetDestroyed();  // parent (Explorer) went away
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}
