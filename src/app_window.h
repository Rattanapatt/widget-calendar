#pragma once
// The widget window. Pinned as a child of the desktop host (see desktop_pin.h) when possible,
// otherwise a bottom-most borderless top-level window. Owned and recreated by AppHost.

#include <windows.h>

#include <string>

#include "calendar_model.h"
#include "layout.h"
#include "renderer.h"

class WidgetEvents {
public:
    virtual void OnWidgetDestroyed() = 0;              // destroyed externally (e.g. Explorer exited)
    virtual void OnWidgetMoved(POINT screenTopLeft) = 0;  // user finished dragging
    virtual void OnWidgetContextMenu(POINT screenPt) = 0;
    virtual void OnWeekStartChanged(int weekStart) = 0;  // user clicked the S|M toggle

protected:
    ~WidgetEvents() = default;
};

// Which page the widget shows. Kept by AppHost so it survives the widget being recreated.
struct ViewState {
    ViewMode mode = ViewMode::Year;
    int year = 2026;
    int month = 1;  // 1..12; used in month view
};

struct WidgetOptions {
    bool hasPosition = false;
    POINT position{};      // top-left, physical screen pixels
    std::wstring monitor;  // device name; used to re-centre if position is off-screen
    bool locked = false;
    ViewState view;
    int weekStart = 0;
    LayoutParams layout;
    Theme theme;
    GlassParams glass;
};

class AppWindow {
public:
    explicit AppWindow(WidgetEvents& events) : events_(events) {}
    ~AppWindow();
    AppWindow(const AppWindow&) = delete;
    AppWindow& operator=(const AppWindow&) = delete;

    // desktopHost may be nullptr -> unpinned fallback.
    bool Create(HINSTANCE instance, HWND desktopHost, const WidgetOptions& options);

    bool IsAlive() const { return hwnd_ != nullptr; }
    bool IsPinned() const { return pinned_; }
    HWND Parent() const { return pinned_ && hwnd_ ? GetParent(hwnd_) : nullptr; }
    POINT ScreenTopLeft() const;

    const ViewState& GetViewState() const { return view_; }
    void ShowToday();  // current year (year view) or current month (month view)
    // Day rolled over: if we were showing the period that contained the old "today", follow it.
    void OnDayChanged(const cal::Date& before, const cal::Date& now);
    void SetLocked(bool locked) { locked_ = locked; }
    void RefreshDpi();        // re-evaluate monitor DPI (display/scale changes)
    void RefreshWallpaper();  // glass only: reload if the wallpaper/monitor under the widget changed
    void SetGlass(const GlassParams& glass);
    void Redraw();

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void Relayout();  // recompute layout for dpi_ and resize, keeping the top-left corner
    void Render();
    void MoveToScreen(POINT screenTopLeft);
    void EndDrag(bool commit);
    Hit HitTestClient(POINT client) const;
    bool HandleClick(const Hit& hit);  // false if nothing clickable was hit
    void Navigate(int delta);          // ‹ / ›: by year in year view, by month in month view
    void SetView(const ViewState& view);
    SIZE PixelSize() const;
    static cal::Date Today();

    WidgetEvents& events_;
    HWND hwnd_ = nullptr;
    bool pinned_ = false;
    bool quietDestroy_ = false;

    Renderer renderer_;
    LayoutParams params_;
    Layout layout_;
    Theme theme_;
    GlassParams glass_;
    UINT dpi_ = USER_DEFAULT_SCREEN_DPI;
    ViewState view_;
    int weekStart_ = 0;
    bool locked_ = false;

    bool dragging_ = false;
    POINT dragCursorStart_{};
    POINT dragWindowStart_{};
};
