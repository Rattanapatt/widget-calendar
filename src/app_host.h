#pragma once
// Hidden top-level window that owns the app's lifetime.
//
// Why it exists: the widget is a child of Explorer's desktop window, so it is destroyed whenever
// Explorer exits/restarts, and child windows don't receive broadcasts such as TaskbarCreated,
// WM_DISPLAYCHANGE, WM_TIMECHANGE or WM_POWERBROADCAST. The host receives those, (re)creates the
// widget, persists config, owns the tray icon + menu, and rolls "today" forward at midnight.

#include <windows.h>

#include <memory>

#include "app_window.h"
#include "calendar_model.h"
#include "config.h"
#include "tray.h"

class AppHost final : public WidgetEvents {
public:
    bool Create(HINSTANCE instance);

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateWidget(HWND desktopHost);
    void EnsurePinned();  // (re)attach if the desktop host changed or the widget is gone
    void OnRepinTimer();
    void ShowMenu(POINT screenPt);
    void OnCommand(UINT id);

    // Day rollover: one timer armed for the next local midnight; re-checked on time change,
    // resume, display-on and session unlock (timers don't tick during sleep).
    void CheckDay();
    void ScheduleMidnight();

    // WidgetEvents
    void OnWidgetDestroyed() override;
    void OnWidgetMoved(POINT screenTopLeft) override;
    void OnWidgetContextMenu(POINT screenPt) override;
    void OnWeekStartChanged(int weekStart) override;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT taskbarCreatedMsg_ = 0;
    HPOWERNOTIFY displayNotify_ = nullptr;
    std::unique_ptr<AppWindow> widget_;
    TrayIcon tray_;
    Config config_;
    cal::Date today_;
    ViewState view_;  // survives widget recreation (Explorer restarts)
    int repinAttempts_ = 0;
};
