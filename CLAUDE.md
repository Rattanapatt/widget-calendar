# AnnualCalendar — desktop "year in dots" widget

Product spec: [SPEC.md](SPEC.md) (visual spec, behaviour, tray, config). This file records how the
code is built and organised so future sessions keep the design consistent.

## Build & test (MSVC via VS 2022 Build Tools, CMake ≥ 3.25)
```
cmake --preset msvc                  # configure (Visual Studio 17 2022, x64) into build/
cmake --build --preset release       # Release build; /W4 /WX — warnings are errors
ctest --preset release               # runs calendar_tests
build\Release\calendar_tests.exe     # run tests directly (prints per-test status)
build\Release\AnnualCalendar.exe     # the widget (single instance; right-click or tray → Exit)
taskkill /im AnnualCalendar.exe /f   # stop it (needed before rebuilding — the running exe is locked)
```
- Never build with the MinGW toolchain in C:\mingw64 (its cmake is fine, its gcc is not supported).
- Flags (CMakeLists `project_options`): C++20, `/W4 /WX /permissive- /utf-8`, static CRT (`/MT`),
  `UNICODE`, `WIN32_LEAN_AND_MEAN`, `NOMINMAX`, `_WIN32_WINNT=0x0A00`.
- No third-party dependencies. Tests use a tiny in-repo harness (`tests/test_main.cpp`, `TEST`/`CHECK`/`CHECK_EQ`).

## Architecture
| File | Role |
|---|---|
| `src/calendar_model.*` | Pure logic (no Win32): leap years, weekday math (`std::chrono`), 12×37 `YearGrid`, `DayState` (Empty/Past/Today/Ahead). `today` is always passed in — never read the clock here. |
| `src/layout.*` | Pure DIP geometry (`computeLayout`, `hitTest`) + `Theme` colours. Part of `calendar_core` lib, tested. |
| `src/renderer.*` | D3D11 → DXGI composition swap chain → DirectComposition; D2D/DirectWrite content. Draws in DIPs (`dc->SetDpi`). |
| `src/app_host.*` | Hidden **top-level** window owning app lifetime: creates/recreates the widget, handles broadcasts (TaskbarCreated, WM_DISPLAYCHANGE/SETTINGCHANGE; phase 4: WM_TIMECHANGE, power), persists config, owns the right-click menu (and the tray in phase 4). |
| `src/app_window.*` | The widget window: pinned child of the desktop host (or bottom-most top-level fallback), arrow clicks, manual drag (SetCapture), lock, DPI. Never activates (`MA_NOACTIVATE`). Reports to host via `WidgetEvents`. |
| `src/desktop_pin.*` | `FindDesktopHost()` (0x052C to Progman, then the window hosting `SHELLDLL_DefView`), monitor DPI helpers. |
| `src/config.*` | INI at `%APPDATA%\AnnualCalendar\config.ini`: `[Window] x y monitor locked`, `[Appearance] dotSize spacing colorPast colorToday colorAhead colorEmpty colorBackground` (`#RRGGBB`), `[Calendar] weekStart` (`Sunday`…`Saturday` or 0–6), `[Glass] enabled blur tintOpacity refraction`. Defaults written on first run; missing keys filled on every load; read only at startup. Legacy `[Widget]` section is migrated. |
| `src/config_values.*` | Pure parse/format for colours, weekdays, floats (in `calendar_core`, tested). |
| `src/wallpaper.*`, `src/wallpaper_fit.*`, `src/shaders/*.hlsl` | Liquid Glass: wallpaper lookup + WIC decode, fit math (pure, tested), HLSL passes. See below. |
| `src/tray.*` | `TrayIcon` (NOTIFYICON_VERSION_4, re-added on TaskbarCreated/DPI change) + `CreateDotGridIcon` (icon drawn in code; no .ico resource). |
| `src/autostart.*` | HKCU `...\CurrentVersion\Run\AnnualCalendar` = quoted exe path; "enabled" means it points at *this* exe. |
| `src/main.cpp`, `src/app.manifest` | Entry, single-instance mutex, message loop; manifest sets PerMonitorV2. |

### Day rollover (no render loop)
`AppHost` arms one `SetTimer` for the next **local** midnight (computed via
`TzSpecificLocalTimeToSystemTime`, so DST-correct) and calls `CheckDay()` on: that timer,
`WM_TIMECHANGE`, `PBT_APMRESUME*`, display-on (`GUID_CONSOLE_DISPLAY_STATE`, covers Modern Standby),
and `WTS_SESSION_UNLOCK`. `CheckDay` redraws, advances the viewed year on Jan 1 if it was showing the
old current year, and re-arms the timer. The only other timer is the short-lived re-pin retry.

### Desktop pinning (decided — keep)
- Widget is a `WS_CHILD` of the window hosting `SHELLDLL_DefView` (Progman on Win11 24H2+, a WorkerW on
  older builds), z-ordered **above** DefView. Not the wallpaper WorkerW: that sits behind the
  full-screen icon view, which would swallow all clicks (no drag, no year arrows).
- Child windows die with Explorer and don't get broadcasts → `AppHost` recreates the widget on
  `TaskbarCreated` / widget-destroyed, retrying every 1.5 s; after 3 failures shows an unpinned
  bottom-most fallback until pinning succeeds.
- Child windows don't get `WM_DPICHANGED`; the widget uses the **DPI of the monitor it's on**
  (`GetDpiForMonitor`), re-evaluated after drag and on display/scale changes. Positions are stored
  in physical screen pixels and mapped to parent-client coords with `MapWindowPoints`.
| `tests/` | calendar_model tests (leap years, Sunday/Saturday month starts, 37-column fit, today rules, week start). |

Grid rules: column = `(weekday(day1) - weekStart) mod 7 + day - 1`; max is 6 + 31 = 37 columns.
Viewing a year before today's year → all Past; after → all Ahead.

### Views (year / month)
- `ViewMode { Year, Month }` + `ViewState { mode, year, month }`. `AppHost` keeps the `ViewState`
  so it survives widget recreation; it is not persisted to config (app starts in the year view).
- Year view: click a month label → month view. Month view (`buildMonthGrid`: 7 × 4–6 rows,
  rows centred vertically): `‹ ›` step by month (wrapping years), click the title → year view,
  `[S|M]` toggle sets `weekStart` for **both** views and saves it (`OnWeekStartChanged`).
- Both views share one `Layout` and the **same panel size** (no jumping on the desktop).
  `hitTest(layout, view, x, y)` returns a `Hit { target, month }`.
- Day rollover: `AppWindow::OnDayChanged` follows to the new year/month only if the widget was
  showing the period that contained the old "today". The reset menu item reads "Reset to current
  year/month" depending on the view.

## Rendering pipeline (fixed on purpose — do not switch to GDI/layered windows)
Window: `WS_POPUP`, `WS_EX_TOOLWINDOW | WS_EX_NOREDIRECTIONBITMAP`. Swap chain:
`CreateSwapChainForComposition`, `DXGI_FORMAT_B8G8R8A8_UNORM`, `DXGI_ALPHA_MODE_PREMULTIPLIED`,
flip-sequential, presented through a DComp visual. All colours drawn premultiplied.

Frame = **BackgroundPass → ContentPass → Present**. No render loop: render only on events
(resize, DPI change, year change, midnight, time change / resume).

### Liquid Glass (implemented, optional — `[Glass] enabled`, or menu → "Liquid Glass")
- `BackgroundPass` owns everything beneath the D2D content: `SolidPanelPass` (D2D rounded rect +
  hairline) or `GlassPass` (D3D11). `ContentPass` is identical in both modes.
- The widget can't see what's behind it, so it **reproduces the wallpaper**: `wallpaper.*` asks
  `IDesktopWallpaper` for the path / fit mode / background colour of the monitor under the widget
  (falls back to `%APPDATA%\Microsoft\Windows\Themes\TranscodedWallpaper`), WIC decodes it
  (downscaled to its on-screen size, ×0.5 when blur ≥ 6 px), and it's uploaded as a BGRA texture with
  a full mip chain (`GenerateMips`). `wallpaper_fit.*` (pure, tested) maps Fill/Fit/Stretch/Center/
  Tile/Span onto the canvas (monitor rect; virtual screen for Span) so the region lines up exactly.
- `shaders/glass_ps.hlsl` (ps_4_0, full-screen triangle from `glass_vs.hlsl`): rounded-rect SDF mask
  (AA), 5×5 binomial blur read from the mip matching the tap spacing, convex-lens refraction in the
  bezel band (samples displaced inward along the SDF normal, slight per-channel dispersion), tint
  with `colorBackground` × `tintOpacity`, rim light from top-left. Writes premultiplied pixels to the
  back buffer through `backBufferRTV_`; D2D then draws on top. `GlassConstants` in renderer.cpp
  must match the HLSL cbuffer.
- Shaders are compiled at build time by `fxc` (found via the Windows Kits registry root) into
  `build/shaders/*.h` (`g_GlassVS`, `g_GlassPS`) — no runtime d3dcompiler dependency.
- Redraw triggers specific to glass: every move while dragging (background depends on position),
  drop (monitor may change → reload), `WM_SETTINGCHANGE`/`WM_DISPLAYCHANGE` (wallpaper changed), and
  `CheckDay` (slideshow/Spotlight). `RefreshWallpaper` is a no-op when nothing changed. With glass
  off, the wallpaper texture is released.
- Known limits: animated/video wallpapers and third-party wallpaper engines aren't reproduced
  (shows the static Windows wallpaper); slideshow changes may only be picked up on the next trigger.

## Review status
The user has **not finished reviewing the code** (noted 2026-12-01). Don't treat existing code as
approved: point out questionable spots when touching them, and keep changes easy to review.

## Workflow
Phases (per SPEC.md): 1 model+tests ✅ · 2 window+renderer ✅ · 3 ✅ pinning/drag/lock/DPI ·
4 tray/config/autostart/midnight ✅. Liquid Glass background ✅ (optional). After each phase: Release build with zero warnings, report how to
test, wait for user feedback.
