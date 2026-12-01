# Project: Annual Calendar Desktop Widget (Windows, native C++)

## Goal
Build a lightweight Windows 11 desktop widget that shows the whole year as a dot grid
("year in dots"). It sits on the desktop layer (behind all windows, like a wallpaper
widget), not always-on-top.

## Visual spec (match this design)
- Dark, minimal look. Background near-black (#0D0D0D) inside a rounded-rect panel.
- Header: "‹  2026  ›", year centered, prev/next arrows clickable.
- Grid: 12 rows (Jan–Dec) × 37 columns. Column header repeats weekday initials
  S M T W T F S (week starts Sunday). Each month's day 1 is placed in the column
  matching its weekday, so all months align by weekday.
- Month labels (Jan, Feb, ...) on the left, small, muted grey, monospace-ish font.
- Each day = filled circle:
  - past days: red (#E5484D)
  - today: amber (#E0A526), slightly larger with a soft glow
  - future days: green (#2EB872)
  - empty slots (no date): very dim grey (#1F1F1F)
- Legend at bottom: ● past  ● today  ● ahead
- When viewing a year other than the current one: years before are all "past",
  years after are all "ahead".

## Tech stack
- C++20, MSVC, CMake (no Qt, no Electron, no .NET).
- Win32 API for the window.
- Rendering: Direct2D + DirectWrite, drawing into a D3D11 device via a DXGI swap chain
  created with CreateSwapChainForComposition, presented through DirectComposition
  (window uses WS_EX_NOREDIRECTIONBITMAP). Use premultiplied alpha so the panel can
  have rounded corners and real transparency.
  IMPORTANT: choose this pipeline now on purpose. A later phase will add a "Liquid
  Glass" HLSL pixel shader pass (refraction over the wallpaper image), so keep the
  renderer structured as: background pass → content pass (D2D) → present. Don't
  implement any glass effect yet, just leave a clean seam for it.
- WIC only if needed for images; no third-party dependencies unless clearly justified.

## Window / desktop behaviour
- Borderless, no taskbar button (WS_EX_TOOLWINDOW), not in Alt+Tab.
- Pinned to the desktop layer: attach to the WorkerW/Progman window
  (send 0x052C to Progman, find the right WorkerW, SetParent). It must survive Win+D
  and stay behind normal windows. Handle Explorer restarts (re-attach on
  TaskbarCreated message).
- Draggable by the panel when "unlocked"; position saved and restored.
- Per-Monitor DPI Awareness v2; re-layout on WM_DPICHANGED.
- No render loop: redraw only on events (resize, DPI change, year change, midnight).
  Use a timer that fires at the next local midnight to roll "today" forward, and
  handle WM_TIMECHANGE / resume from sleep.
- Idle CPU ~0%, small memory footprint.

## Tray icon menu
- Lock / Unlock position
- Start with Windows (toggle, HKCU\...\Run)
- Reset to current year
- Exit

## Config
- JSON or INI in %APPDATA%\AnnualCalendar\: position, monitor, dot size, spacing,
  colors, week start day, locked state. Create defaults on first run.

## Project structure (suggested, adjust if you have a better idea)
src/
  main.cpp            — entry, message loop
  app_window.*        — Win32 window, desktop pinning, input
  renderer.*          — D3D11/DXGI/DComp/D2D setup, draw passes
  calendar_model.*    — pure logic: grid layout, day states (unit-testable, no Win32)
  config.*            — load/save settings
  tray.*              — tray icon + menu
tests/                — tests for calendar_model (leap years, month offsets, today rules)

## How to work
1. First, read this spec and propose a short plan with phases. Wait for my OK.
2. Phase 1: calendar_model + tests (verify 2024 leap year, months starting on
   Sunday/Saturday, 37-column fit).
3. Phase 2: window + renderer drawing the static grid.
4. Phase 3: desktop pinning, drag, lock, DPI.
5. Phase 4: tray menu, config, autostart, midnight rollover.
After each phase: build with CMake (Release), fix all warnings at /W4, tell me what
to run to test it, and wait for my feedback.

Also create a CLAUDE.md that records the build commands, architecture, and the
planned Liquid Glass seam so future sessions keep the design consistent.