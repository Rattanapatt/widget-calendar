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
    return l;
}

HitTarget hitTest(const Layout& layout, float x, float y) {
    if (layout.prevArrow.contains(x, y)) return HitTarget::PrevYear;
    if (layout.nextArrow.contains(x, y)) return HitTarget::NextYear;
    return HitTarget::None;
}
