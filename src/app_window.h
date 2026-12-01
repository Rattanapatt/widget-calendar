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

protected:
    ~WidgetEvents() = default;
};

struct WidgetOptions {
    bool hasPosition = false;
    POINT position{};      // top-left, physical screen pixels
    std::wstring monitor;  // device name; used to re-centre if position is off-screen
    bool locked = false;
    int year = 2026;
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

    int Year() const { return year_; }
    void SetYear(int year);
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
    HitTarget HitTestClient(POINT client) const;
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
    int year_ = 2026;
    int weekStart_ = 0;
    bool locked_ = false;

    bool dragging_ = false;
    POINT dragCursorStart_{};
    POINT dragWindowStart_{};
};
