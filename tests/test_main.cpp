// Minimal self-contained test harness for calendar_model (no third-party deps).
#include "calendar_model.h"
#include "config_values.h"
#include "layout.h"
#include "wallpaper_fit.h"

#include <cstdio>
#include <functional>
#include <utility>
#include <vector>

namespace {

int g_failures = 0;
int g_checks = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        ++g_checks;                                                              \
        if (!(cond)) {                                                           \
            ++g_failures;                                                        \
            std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);         \
        }                                                                        \
    } while (0)

#define CHECK_EQ(a, b)                                                                     \
    do {                                                                                   \
        ++g_checks;                                                                        \
        const auto va_ = (a);                                                              \
        const auto vb_ = (b);                                                              \
        if (!(va_ == vb_)) {                                                               \
            ++g_failures;                                                                  \
            std::printf("  FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, \
                        #b, static_cast<long long>(va_), static_cast<long long>(vb_));     \
        }                                                                                  \
    } while (0)

struct TestCase {
    const char* name;
    std::function<void()> fn;
};

std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

struct Registrar {
    Registrar(const char* name, std::function<void()> fn) { registry().push_back({name, std::move(fn)}); }
};

#define TEST(name)                                       \
    void name();                                         \
    const Registrar name##_registrar{#name, &name};      \
    void name()

using cal::Date;
using cal::DayState;

int countDays(const cal::YearGrid& g) {
    int n = 0;
    for (const auto& row : g.cells)
        for (const auto& c : row)
            if (c.day != 0) ++n;
    return n;
}

int countState(const cal::YearGrid& g, DayState s) {
    int n = 0;
    for (const auto& row : g.cells)
        for (const auto& c : row)
            if (c.day != 0 && c.state == s) ++n;
    return n;
}

// ---------------------------------------------------------------------------

TEST(leap_years) {
    CHECK(cal::isLeapYear(2024));
    CHECK(!cal::isLeapYear(2026));
    CHECK(!cal::isLeapYear(1900));
    CHECK(cal::isLeapYear(2000));
    CHECK(!cal::isLeapYear(2100));
    CHECK_EQ(cal::daysInMonth(2024, 2), 29);
    CHECK_EQ(cal::daysInMonth(2026, 2), 28);
    CHECK_EQ(cal::daysInYear(2024), 366);
    CHECK_EQ(cal::daysInYear(2026), 365);
}

TEST(leap_year_grid_2024) {
    const auto g = cal::buildYearGrid(2024, {2024, 6, 15});
    CHECK_EQ(countDays(g), 366);
    // Feb 2024 starts on Thursday (col 4); Feb 29 must be present at col 4 + 28 = 32.
    CHECK_EQ(cal::monthStartColumn(2024, 2), 4);
    CHECK_EQ(g.cells[1][32].day, 29);
    CHECK_EQ(g.cells[1][33].day, 0);
}

TEST(days_in_month_table) {
    const int expected[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    for (int m = 1; m <= 12; ++m) CHECK_EQ(cal::daysInMonth(2026, m), expected[m - 1]);
}

TEST(known_weekdays) {
    CHECK_EQ(cal::weekdayOf({2026, 1, 1}), 4);   // Thursday
    CHECK_EQ(cal::weekdayOf({2024, 1, 1}), 1);   // Monday
    CHECK_EQ(cal::weekdayOf({2000, 1, 1}), 6);   // Saturday
    CHECK_EQ(cal::weekdayOf({1970, 1, 1}), 4);   // Thursday
    CHECK_EQ(cal::weekdayOf({2026, 12, 1}), 2);  // Tuesday
}

TEST(month_starting_on_sunday) {
    // September 2024 and December 2024 start on Sunday -> column 0.
    CHECK_EQ(cal::monthStartColumn(2024, 9), 0);
    CHECK_EQ(cal::monthStartColumn(2024, 12), 0);
    // February and March 2026 start on Sunday.
    CHECK_EQ(cal::monthStartColumn(2026, 2), 0);
    CHECK_EQ(cal::monthStartColumn(2026, 3), 0);
    const auto g = cal::buildYearGrid(2024, {2024, 1, 1});
    CHECK_EQ(g.cells[8][0].day, 1);
    CHECK_EQ(g.cells[8][29].day, 30);  // Sep has 30 days
    CHECK_EQ(g.cells[8][30].day, 0);
}

TEST(month_starting_on_saturday) {
    // June 2024 starts on Saturday -> column 6.
    CHECK_EQ(cal::monthStartColumn(2024, 6), 6);
    // August 2026 starts on Saturday, and it has 31 days: the 37-column worst case.
    CHECK_EQ(cal::monthStartColumn(2026, 8), 6);
    const auto g = cal::buildYearGrid(2026, {2026, 1, 1});
    for (int c = 0; c < 6; ++c) CHECK_EQ(g.cells[7][static_cast<size_t>(c)].day, 0);
    CHECK_EQ(g.cells[7][6].day, 1);
    CHECK_EQ(g.cells[7][36].day, 31);  // last column exactly used
}

TEST(thirty_seven_columns_always_fit) {
    int maxUsed = 0;
    for (int weekStart = 0; weekStart < 7; ++weekStart) {
        for (int y = 1900; y <= 2100; ++y) {
            for (int m = 1; m <= 12; ++m) {
                const int used = cal::monthStartColumn(y, m, weekStart) + cal::daysInMonth(y, m);
                CHECK(used <= cal::kColumns);
                if (used > maxUsed) maxUsed = used;
            }
            if (weekStart == 0) {
                const auto g = cal::buildYearGrid(y, {y, 1, 1}, weekStart);
                CHECK_EQ(countDays(g), cal::daysInYear(y));
            }
        }
    }
    CHECK_EQ(maxUsed, cal::kColumns);
}

TEST(weekday_alignment_across_months) {
    // Every non-empty cell's column must match its weekday.
    const auto g = cal::buildYearGrid(2026, {2026, 12, 1});
    for (int m = 0; m < 12; ++m)
        for (int c = 0; c < cal::kColumns; ++c) {
            const auto& cell = g.cells[static_cast<size_t>(m)][static_cast<size_t>(c)];
            if (cell.day != 0) CHECK_EQ(cal::weekdayOf({2026, m + 1, cell.day}), cal::weekdayOfColumn(c));
        }
}

TEST(today_rules_current_year) {
    const Date today{2026, 12, 1};
    const auto g = cal::buildYearGrid(2026, today);
    CHECK_EQ(countState(g, DayState::Today), 1);
    CHECK_EQ(countState(g, DayState::Past), 334);  // Jan 1 .. Nov 30
    CHECK_EQ(countState(g, DayState::Ahead), 30);  // Dec 2 .. Dec 31
    const int col = cal::monthStartColumn(2026, 12);
    CHECK(g.cells[11][static_cast<size_t>(col)].state == DayState::Today);
    CHECK(g.cells[10][static_cast<size_t>(cal::monthStartColumn(2026, 11) + 29)].state == DayState::Past);
}

TEST(today_rules_other_years) {
    const Date today{2026, 12, 1};
    const auto past = cal::buildYearGrid(2025, today);
    CHECK_EQ(countState(past, DayState::Past), 365);
    CHECK_EQ(countState(past, DayState::Today), 0);
    const auto ahead = cal::buildYearGrid(2027, today);
    CHECK_EQ(countState(ahead, DayState::Ahead), 365);
    CHECK_EQ(countState(ahead, DayState::Today), 0);
}

TEST(today_edges) {
    const auto first = cal::buildYearGrid(2026, {2026, 1, 1});
    CHECK_EQ(countState(first, DayState::Past), 0);
    CHECK_EQ(countState(first, DayState::Ahead), 364);
    const auto last = cal::buildYearGrid(2026, {2026, 12, 31});
    CHECK_EQ(countState(last, DayState::Past), 364);
    CHECK_EQ(countState(last, DayState::Ahead), 0);
    CHECK_EQ(countState(last, DayState::Today), 1);
}

TEST(empty_slots_are_empty) {
    const auto g = cal::buildYearGrid(2026, {2026, 6, 1});
    for (const auto& row : g.cells)
        for (const auto& c : row)
            if (c.day == 0) CHECK(c.state == DayState::Empty);
}

TEST(week_start_monday) {
    // Jan 2024 starts on Monday -> column 0 when the week starts Monday.
    CHECK_EQ(cal::monthStartColumn(2024, 1, 1), 0);
    CHECK_EQ(cal::monthStartColumn(2024, 9, 1), 6);  // Sunday -> last column
    CHECK_EQ(cal::weekdayOfColumn(0, 1), 1);
    CHECK_EQ(cal::weekdayOfColumn(6, 1), 0);
    const auto g = cal::buildYearGrid(2024, {2024, 1, 1}, 1);
    CHECK_EQ(g.weekStart, 1);
    CHECK_EQ(g.cells[8][6].day, 1);
}

TEST(layout_geometry) {
    const LayoutParams p;  // defaults
    const Layout l = computeLayout(p);
    const float pitch = p.dotDiameter + p.spacing;
    CHECK(l.pitch == pitch);
    // Last column's dot fits inside the panel with the right padding intact.
    CHECK(l.columnCenterX(cal::kColumns - 1) + l.dotRadius <= l.width - p.padding);
    CHECK(l.rowCenterY(cal::kMonths - 1) + l.dotRadius < l.legendCenterY);
    CHECK(l.legendCenterY < l.height);
    CHECK(l.prevArrow.right <= l.yearText.left);
    CHECK(l.nextArrow.left >= l.yearText.right);
}

TEST(layout_hit_test) {
    const Layout l = computeLayout({});
    const auto mid = [](const RectF& r) { return std::pair{(r.left + r.right) / 2, (r.top + r.bottom) / 2}; };
    auto [px, py] = mid(l.prevArrow);
    CHECK(hitTest(l, px, py) == HitTarget::PrevYear);
    auto [nx, ny] = mid(l.nextArrow);
    CHECK(hitTest(l, nx, ny) == HitTarget::NextYear);
    CHECK(hitTest(l, l.columnCenterX(10), l.rowCenterY(5)) == HitTarget::None);
}

TEST(config_colors) {
    uint32_t c = 0;
    CHECK(ParseColor(L"#E5484D", c));
    CHECK_EQ(c, 0xE5484Du);
    CHECK(ParseColor(L"  2eb872 ", c));
    CHECK_EQ(c, 0x2EB872u);
    CHECK(!ParseColor(L"#12345", c));
    CHECK(!ParseColor(L"#GG0000", c));
    CHECK(!ParseColor(L"", c));
    CHECK(FormatColor(0x0D0D0D) == L"#0D0D0D");
    CHECK(FormatColor(0xE0A526) == L"#E0A526");
}

TEST(config_weekdays) {
    int d = -1;
    CHECK(ParseWeekday(L"Sunday", d));
    CHECK_EQ(d, 0);
    CHECK(ParseWeekday(L"monday", d));
    CHECK_EQ(d, 1);
    CHECK(ParseWeekday(L"Sat", d));
    CHECK_EQ(d, 6);
    CHECK(ParseWeekday(L"3", d));
    CHECK_EQ(d, 3);
    CHECK(!ParseWeekday(L"7", d));
    CHECK(!ParseWeekday(L"Mo", d));
    CHECK(!ParseWeekday(L"Funday", d));
    CHECK(FormatWeekday(1) == L"Monday");
    CHECK(FormatWeekday(-1) == L"Saturday");
}

TEST(config_floats) {
    float f = 0;
    CHECK(ParseFloat(L"8", f));
    CHECK(f == 8.0f);
    CHECK(ParseFloat(L" 5.5 ", f));
    CHECK(f == 5.5f);
    CHECK(!ParseFloat(L"5px", f));
    CHECK(!ParseFloat(L"", f));
    CHECK(!ParseFloat(L"inf", f));
}

TEST(wallpaper_fit_modes) {
    // 4000x2000 image on a 1920x1080 monitor.
    const WallpaperRect fill = computeWallpaperRect(WallpaperFit::Fill, 4000, 2000, 1920, 1080);
    CHECK(fill.height == 1080.0f);  // scale = max(0.48, 0.54) = 0.54 -> 2160 x 1080
    CHECK(fill.width == 2160.0f);
    CHECK(fill.x == -120.0f);       // centred, cropped left/right
    CHECK(fill.y == 0.0f);

    const WallpaperRect fit = computeWallpaperRect(WallpaperFit::Fit, 4000, 2000, 1920, 1080);
    CHECK(fit.width == 1920.0f);  // scale = 0.48 -> 1920 x 960, letterboxed
    CHECK(fit.height == 960.0f);
    CHECK(fit.x == 0.0f);
    CHECK(fit.y == 60.0f);

    const WallpaperRect stretch = computeWallpaperRect(WallpaperFit::Stretch, 4000, 2000, 1920, 1080);
    CHECK(stretch.x == 0.0f && stretch.y == 0.0f && stretch.width == 1920.0f && stretch.height == 1080.0f);

    const WallpaperRect center = computeWallpaperRect(WallpaperFit::Center, 800, 600, 1920, 1080);
    CHECK(center.x == 560.0f && center.y == 240.0f && center.width == 800.0f && center.height == 600.0f);

    const WallpaperRect tile = computeWallpaperRect(WallpaperFit::Tile, 64, 64, 1920, 1080);
    CHECK(tile.x == 0.0f && tile.y == 0.0f && tile.width == 64.0f && tile.height == 64.0f);

    // Span: fill across the virtual screen (two 1920x1080 side by side).
    const WallpaperRect span = computeWallpaperRect(WallpaperFit::Span, 3840, 1080, 3840, 1080);
    CHECK(span.x == 0.0f && span.width == 3840.0f && span.height == 1080.0f);
}

}  // namespace

int main() {
    for (const auto& t : registry()) {
        const int before = g_failures;
        t.fn();
        std::printf("[%s] %s\n", g_failures == before ? " OK " : "FAIL", t.name);
    }
    std::printf("\n%zu tests, %d checks, %d failures\n", registry().size(), g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
