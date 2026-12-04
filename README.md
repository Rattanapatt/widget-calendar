# Widget-Calendar

A lightweight Windows 11 desktop widget that shows the whole year as a dot grid ("year in dots").
It sits on the desktop layer — behind your windows, like part of the wallpaper — and costs ~0% CPU
when idle.

- 12 rows (Jan–Dec) × 37 columns, aligned by weekday (week starts Sunday by default)
- **Red** = past days, **amber** = today (with a soft glow), **green** = days ahead
- `‹ 2026 ›` arrows to browse years (earlier years are all past, later ones all ahead)
- Optional **Liquid Glass** background: your wallpaper, frosted and refracted at the panel edges
- Native C++20 / Win32 / Direct3D 11 + Direct2D + DirectComposition — no frameworks, no dependencies

> **Status: work in progress — the code has not been fully reviewed yet.**
> It builds cleanly at `/W4 /WX`, the unit tests pass, and the features have been tried by hand,
> but a complete code review is still outstanding. Expect rough edges.

## Download

**[Download AnnualCalendar.exe](https://drive.google.com/file/d/1fD9a42TbUKZw5JGVUdbVYTqTm-U4JXgl/view?usp=sharing)** — Windows 10/11, 64-bit. No installer: just run it.

The exe isn't code-signed, so Windows may show "Windows protected your PC" the first time:
click **More info → Run anyway**. Keep the exe in a permanent folder before turning on
"Start with Windows" (it remembers the exe's location).

## Requirements

- Windows 10/11 (developed on Windows 11)
- Visual Studio 2022 or Build Tools 2022 with the **Desktop development with C++** workload
  (MSVC + Windows 10/11 SDK — the SDK provides `fxc.exe` for the shaders)
- CMake ≥ 3.25

## Script

```powershell
cmake --preset msvc                  # configure (Visual Studio 17 2022, x64) into build/
cmake --build --preset release       # build; warnings are errors
ctest --preset release               # run the unit tests
build\Release\calendar_tests.exe     # run the tests directly (prints each test)
build\Release\AnnualCalendar.exe     # start the widget
```

The running widget locks its `.exe`, so exit it (menu → **Exit**, or
`taskkill /im AnnualCalendar.exe /f`) before rebuilding.

## Using the widget

- **Drag** the panel to move it (when unlocked). The position is remembered.
- **Click** `‹` / `›` to change year.
- **Click a month name** (Jan, Feb, …) to open the month view: big dots, one row per week.
  There, `‹` / `›` change month, clicking the title (e.g. "March 2026") goes back to the year, and
  the **S|M** toggle sets whether weeks start on Sunday or Monday (for both views; saved).
- **Right-click the widget** or **click the tray icon** for the menu:
  - Lock position
  - Start with Windows
  - Liquid Glass
  - Reset to current year (or month, in the month view)
  - Exit

"Today" rolls over at local midnight, and is re-checked after sleep, unlock, or a clock change.
If Explorer restarts, the widget re-attaches itself to the desktop automatically.

## Settings

`%APPDATA%\AnnualCalendar\config.ini` is created with defaults on first run. Edit it while the widget
is closed (settings are read at startup); invalid values fall back to the defaults.

```ini
[Window]
x=1201              ; position in physical screen pixels (saved when you drag)
y=42
monitor=\\.\DISPLAY1
locked=0

[Appearance]
dotSize=8           ; DIPs, 3–40
spacing=5           ; DIPs, 0–40
colorPast=#E5484D
colorToday=#E0A526
colorAhead=#2EB872
colorEmpty=#1F1F1F
colorBackground=#0D0D0D

[Calendar]
weekStart=Sunday    ; Sunday…Saturday, or 0–6 (the S|M toggle in month view sets this too)

[Glass]
enabled=0           ; 1 = Liquid Glass background (also in the menu)
blur=14             ; 0 = clear … 64 = heavily frosted
tintOpacity=0.45    ; 0–1, colorBackground laid over the wallpaper for legibility
refraction=16       ; edge bending strength, 0 = flat
```

## Project layout

```
src/
  main.cpp              entry point, single instance, message loop
  app_host.*            hidden top-level window: lifetime, tray, menu, Explorer restarts, midnight
  app_window.*          the widget window: desktop pinning, drag, lock, DPI
  desktop_pin.*         finding the desktop window to attach to
  renderer.*            D3D11 / DXGI / DirectComposition / Direct2D; background → content → present
  shaders/*.hlsl        Liquid Glass pass (compiled to headers by fxc at build time)
  wallpaper.*           current wallpaper lookup (IDesktopWallpaper) + WIC decoding
  calendar_model.*      pure calendar logic (grid, leap years, day states)   ┐
  layout.*              pure geometry in DIPs, hit testing                   │ unit-tested,
  config_values.*       pure parsing of colours / weekdays / numbers         │ no Win32
  wallpaper_fit.*       pure wallpaper fit math (Fill/Fit/Stretch/…)         ┘
  config.*              INI load/save
  tray.*, autostart.*   tray icon; HKCU Run key
tests/test_main.cpp     unit tests (tiny built-in harness)
SPEC.md                 the original product spec
```

## Known limitations

- Video/animated wallpapers (Wallpaper Engine, Lively, …) aren't reproduced by Liquid Glass; it
  shows the static Windows wallpaper instead.
- A wallpaper slideshow change may only show up in the glass on the next refresh (drag, settings
  change, wake, unlock, or midnight).
- No embedded `.exe` icon yet (the tray icon is drawn in code).
- Config changes need a restart of the widget.

## License

[MIT](LICENSE) © 2026 pattr
