#include "layout.h"

#include "calendar_model.h"

#include <algorithm>

Layout computeLayout(const LayoutParams& p) {
    Layout l;
    const float dot = std::max(2.0f, p.dotDiameter);
    const float pad = std::max(0.0f, p.padding);
    l.pitch = dot + std::max(0.0f, p.spacing);
    l.dotRadius = dot * 0.5f;
    l.todayRadius = l.dotRadius * 1.35f;
    l.glowRadius = l.todayRadius * 2.6f;
    l.cornerRadius = p.cornerRadius;

    constexpr float kMonthLabelWidth = 34.0f;
    constexpr float kHeaderHeight = 30.0f;
    constexpr float kHeaderGap = 10.0f;
    constexpr float kWeekdayRowHeight = 14.0f;
    constexpr float kWeekdayGap = 4.0f;
    constexpr float kLegendGap = 14.0f;
    constexpr float kLegendHeight = 16.0f;

    l.monthLabelLeft = pad;
    l.monthLabelRight = pad + kMonthLabelWidth - 6.0f;
    l.gridLeft = pad + kMonthLabelWidth;
    const float gridWidth = l.pitch * static_cast<float>(cal::kColumns);
    l.width = l.gridLeft + gridWidth + pad;

    // Header: year centred over the whole panel, arrows either side.
    const float headerTop = pad;
    const float headerBottom = headerTop + kHeaderHeight;
    const float cx = l.width * 0.5f;
    l.yearText = {cx - 36.0f, headerTop, cx + 36.0f, headerBottom};
    constexpr float kArrowWidth = 28.0f;
    constexpr float kArrowOffset = 52.0f;  // from centre to arrow centre
    l.prevArrow = {cx - kArrowOffset - kArrowWidth * 0.5f, headerTop, cx - kArrowOffset + kArrowWidth * 0.5f,
                   headerBottom};
    l.nextArrow = {cx + kArrowOffset - kArrowWidth * 0.5f, headerTop, cx + kArrowOffset + kArrowWidth * 0.5f,
                   headerBottom};

    l.weekdayRowTop = headerBottom + kHeaderGap;
    l.weekdayRowBottom = l.weekdayRowTop + kWeekdayRowHeight;
    l.gridTop = l.weekdayRowBottom + kWeekdayGap;
    const float gridBottom = l.gridTop + l.pitch * static_cast<float>(cal::kMonths);

    l.legendDotRadius = l.dotRadius;
    l.legendCenterY = gridBottom + kLegendGap + kLegendHeight * 0.5f;
    l.height = gridBottom + kLegendGap + kLegendHeight + pad;

    // --- Month view -----------------------------------------------------------------------------
    // Header: wider title (e.g. "September 2026") with the arrows pushed out accordingly.
    constexpr float kMonthTitleHalf = 72.0f;
    constexpr float kMonthArrowOffset = kMonthTitleHalf + kArrowWidth * 0.5f + 4.0f;
    l.monthTitle = {cx - kMonthTitleHalf, headerTop, cx + kMonthTitleHalf, headerBottom};
    l.monthPrevArrow = {cx - kMonthArrowOffset - kArrowWidth * 0.5f, headerTop,
                        cx - kMonthArrowOffset + kArrowWidth * 0.5f, headerBottom};
    l.monthNextArrow = {cx + kMonthArrowOffset - kArrowWidth * 0.5f, headerTop,
                        cx + kMonthArrowOffset + kArrowWidth * 0.5f, headerBottom};

    // S|M toggle at the right end of the header.
    constexpr float kSegmentW = 20.0f, kSegmentH = 18.0f, kSegmentGap = 2.0f;
    const float headerMid = (headerTop + headerBottom) * 0.5f;
    const float right = l.width - pad;
    l.weekStartMonday = {right - kSegmentW, headerMid - kSegmentH * 0.5f, right, headerMid + kSegmentH * 0.5f};
    l.weekStartSunday = {right - 2.0f * kSegmentW - kSegmentGap, headerMid - kSegmentH * 0.5f,
                         right - kSegmentW - kSegmentGap, headerMid + kSegmentH * 0.5f};

    // Grid: same vertical band as the year grid, room for 6 week rows. Columns may be wider than
    // rows are tall, but not so wide that the dots float apart.
    l.monthGridTop = l.gridTop;
    l.monthGridBottom = gridBottom;
    l.monthRowPitch = (gridBottom - l.gridTop) / static_cast<float>(cal::kMaxWeekRows);
    const float availableWidth = l.width - 2.0f * pad;
    l.monthColumnPitch =
        std::min(availableWidth / static_cast<float>(cal::kWeekColumns), l.monthRowPitch * 2.4f);
    l.monthGridLeft = (l.width - l.monthColumnPitch * static_cast<float>(cal::kWeekColumns)) * 0.5f;
    l.monthDotRadius = std::min(l.monthColumnPitch, l.monthRowPitch) * 0.34f;
    l.monthTodayRadius = l.monthDotRadius * 1.2f;
    l.monthGlowRadius = l.monthTodayRadius * 2.2f;
    return l;
}

Hit hitTest(const Layout& layout, ViewMode view, float x, float y) {
    if (view == ViewMode::Year) {
        if (layout.prevArrow.contains(x, y)) return {HitTarget::Prev};
        if (layout.nextArrow.contains(x, y)) return {HitTarget::Next};
        for (int m = 0; m < cal::kMonths; ++m)
            if (layout.monthLabelRect(m).contains(x, y)) return {HitTarget::MonthLabel, m + 1};
        return {};
    }
    if (layout.monthPrevArrow.contains(x, y)) return {HitTarget::Prev};
    if (layout.monthNextArrow.contains(x, y)) return {HitTarget::Next};
    if (layout.monthTitle.contains(x, y)) return {HitTarget::Title};
    if (layout.weekStartSunday.contains(x, y)) return {HitTarget::WeekStartSunday};
    if (layout.weekStartMonday.contains(x, y)) return {HitTarget::WeekStartMonday};
    return {};
}
