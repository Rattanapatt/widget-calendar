#pragma once
// Pure geometry for the widget, in DIPs (1/96 inch). No Win32 — the renderer scales by DPI.

#include <cstdint>

struct RectF {
    float left = 0, top = 0, right = 0, bottom = 0;

    constexpr float width() const { return right - left; }
    constexpr float height() const { return bottom - top; }
    constexpr bool contains(float x, float y) const { return x >= left && x < right && y >= top && y < bottom; }
};

// Colours as 0xRRGGBB (opaque). Converted to premultiplied D2D colours by the renderer.
struct Theme {
    uint32_t panel = 0x0D0D0D;
    uint32_t past = 0xE5484D;
    uint32_t today = 0xE0A526;
    uint32_t ahead = 0x2EB872;
    uint32_t empty = 0x1F1F1F;
    uint32_t text = 0xEDEDED;
    uint32_t mutedText = 0x6E6E6E;
};

// "Liquid Glass" background (optional). Lengths in DIPs.
struct GlassParams {
    bool enabled = false;
    float blur = 14.0f;         // frosted blur radius
    float tintOpacity = 0.45f;  // panel colour laid over the wallpaper (keeps the dots legible)
    float refraction = 16.0f;   // how far the rounded edge bends the wallpaper
};

struct LayoutParams {
    float dotDiameter = 8.0f;
    float spacing = 5.0f;  // gap between dots
    float padding = 22.0f;
    float cornerRadius = 18.0f;
};

enum class ViewMode { Year, Month };

// One layout covers both views; the panel size is the same so the widget doesn't jump on the
// desktop when switching.
struct Layout {
    float width = 0, height = 0;
    float cornerRadius = 0;

    // Year view header: ‹ 2026 ›
    RectF yearText;
    RectF prevArrow;  // also the click target
    RectF nextArrow;

    // Weekday initials row (both views)
    float weekdayRowTop = 0, weekdayRowBottom = 0;

    // Year view grid (12 x 37)
    float gridLeft = 0, gridTop = 0, pitch = 0;
    float dotRadius = 0, todayRadius = 0, glowRadius = 0;
    float monthLabelLeft = 0, monthLabelRight = 0;

    // Month view header: ‹ March 2026 ›  ............  [S|M]
    RectF monthTitle;  // click -> back to the year view
    RectF monthPrevArrow;
    RectF monthNextArrow;
    RectF weekStartSunday;  // S|M toggle segments
    RectF weekStartMonday;

    // Month view grid (7 x up to 6), within the same area as the year grid
    float monthGridLeft = 0, monthGridTop = 0, monthGridBottom = 0;
    float monthColumnPitch = 0, monthRowPitch = 0;
    float monthDotRadius = 0, monthTodayRadius = 0, monthGlowRadius = 0;

    // Legend (both views)
    float legendCenterY = 0;
    float legendDotRadius = 0;

    float columnCenterX(int col) const { return gridLeft + pitch * (static_cast<float>(col) + 0.5f); }
    float rowCenterY(int row) const { return gridTop + pitch * (static_cast<float>(row) + 0.5f); }

    // Year view: the label of month `monthIndex` (0 = Jan); clicking it opens that month.
    RectF monthLabelRect(int monthIndex) const {
        const float y = rowCenterY(monthIndex);
        return {monthLabelLeft, y - pitch * 0.5f, monthLabelRight, y + pitch * 0.5f};
    }

    float monthColumnX(int col) const {
        return monthGridLeft + monthColumnPitch * (static_cast<float>(col) + 0.5f);
    }
    // Rows are centred vertically, so 4-, 5- and 6-week months all sit in the middle.
    float monthRowY(int row, int rowsUsed) const {
        const float top = monthGridTop + (monthGridBottom - monthGridTop - monthRowPitch * static_cast<float>(rowsUsed)) * 0.5f;
        return top + monthRowPitch * (static_cast<float>(row) + 0.5f);
    }
};

Layout computeLayout(const LayoutParams& params);

enum class HitTarget { None, Prev, Next, MonthLabel, Title, WeekStartSunday, WeekStartMonday };

struct Hit {
    HitTarget target = HitTarget::None;
    int month = 0;  // 1..12 when target == MonthLabel
};

Hit hitTest(const Layout& layout, ViewMode view, float xDip, float yDip);
