#pragma once
// Locating the desktop layer to attach the widget to.

#include <windows.h>

#include <string>

// Sends 0x052C to Progman (spawns the WorkerW layering) and returns the window that hosts
// SHELLDLL_DefView (the desktop icons):
//   - Windows 11 24H2+: Progman itself (DefView and the wallpaper WorkerW are its children).
//   - Older builds:     the top-level WorkerW that DefView was moved into.
// The widget is made a child of this window, z-ordered ABOVE DefView so it receives mouse input
// (the wallpaper WorkerW sits behind the full-screen icon view, which would swallow all clicks).
// Returns nullptr if the desktop isn't available (e.g. Explorer not running yet).
HWND FindDesktopHost();

// Effective DPI of the monitor nearest to the given window / point.
UINT DpiForWindowMonitor(HWND hwnd);
UINT DpiForPoint(POINT pt);

// Monitor whose device name (e.g. \\.\DISPLAY1) matches, or nullptr.
HMONITOR FindMonitorByName(const std::wstring& deviceName);
