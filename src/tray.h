#pragma once
// Notification-area icon. Messages arrive at the owner window as `callbackMessage`
// (NOTIFYICON_VERSION_4: LOWORD(lParam) = event, GET_X/Y_LPARAM(wParam) = anchor point).

#include <windows.h>

class TrayIcon {
public:
    ~TrayIcon() { Remove(); }

    bool Add(HWND owner, UINT callbackMessage, const wchar_t* tooltip);
    void Remove();
    bool Readd();  // after Explorer restarts (TaskbarCreated) or DPI changes

private:
    HWND owner_ = nullptr;
    UINT callback_ = 0;
    wchar_t tip_[128] = {};
    HICON icon_ = nullptr;
    bool added_ = false;
};

// Draws the app icon (a small red/amber/green dot grid) at the given pixel size.
HICON CreateDotGridIcon(int sizePx);
