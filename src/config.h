#pragma once
// Settings persisted to %APPDATA%\AnnualCalendar\config.ini. Defaults are written on first run.
// The file is read at startup; edit it while the app is closed (or restart it) to apply changes.

#include <string>

#include "layout.h"

struct Config {
    // [Window] — top-left in physical screen pixels, and the monitor it was on.
    bool hasPosition = false;
    int x = 0;
    int y = 0;
    std::wstring monitor;  // e.g. \\.\DISPLAY1; used to re-centre if the saved position is off-screen
    bool locked = false;

    // [Appearance]
    LayoutParams layout;  // dotSize, spacing
    Theme theme;          // past/today/ahead/empty/background colours

    // [Calendar]
    int weekStart = 0;  // 0 = Sunday

    // [Glass] — Liquid Glass background (off by default; also toggled from the menu)
    GlassParams glass;
};

std::wstring ConfigPath();
Config LoadConfig();  // creates the file with defaults if missing
bool SaveConfig(const Config& config);
