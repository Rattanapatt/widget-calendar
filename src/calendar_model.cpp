#include "calendar_model.h"

#include <chrono>

namespace cal {

namespace {

int normalizeWeekday(int wd) { return ((wd % 7) + 7) % 7; }

}  // namespace

bool isLeapYear(int year) {
    return std::chrono::year{year}.is_leap();
}

int daysInMonth(int year, int month) {
    using namespace std::chrono;
    const year_month_day_last ymdl{std::chrono::year{year} / std::chrono::month{static_cast<unsigned>(month)} / last};
    return static_cast<int>(static_cast<unsigned>(ymdl.day()));
}

int daysInYear(int year) { return isLeapYear(year) ? 366 : 365; }

int weekdayOf(const Date& date) {
    using namespace std::chrono;
    const year_month_day ymd{std::chrono::year{date.year}, std::chrono::month{static_cast<unsigned>(date.month)},
                             std::chrono::day{static_cast<unsigned>(date.day)}};
    return static_cast<int>(weekday{sys_days{ymd}}.c_encoding());
}

int monthStartColumn(int year, int month, int weekStart) {
    return normalizeWeekday(weekdayOf({year, month, 1}) - weekStart);
}

int weekdayOfColumn(int column, int weekStart) { return normalizeWeekday(column + weekStart); }

DayState stateOf(const Date& date, const Date& today) {
    if (date < today) return DayState::Past;
    if (date == today) return DayState::Today;
    return DayState::Ahead;
}

YearGrid buildYearGrid(int year, const Date& today, int weekStart) {
    YearGrid grid;
    grid.year = year;
    grid.weekStart = normalizeWeekday(weekStart);
    for (int m = 1; m <= kMonths; ++m) {
        const int offset = monthStartColumn(year, m, grid.weekStart);
        const int days = daysInMonth(year, m);
        auto& row = grid.cells[static_cast<size_t>(m - 1)];
        for (int d = 1; d <= days; ++d) {
            const int col = offset + d - 1;
            if (col >= kColumns) break;  // cannot happen (max is 6 + 31 = 37), guarded anyway
            row[static_cast<size_t>(col)] = Cell{d, stateOf({year, m, d}, today)};
        }
    }
    return grid;
}

MonthGrid buildMonthGrid(int year, int month, const Date& today, int weekStart) {
    MonthGrid grid;
    grid.year = year;
    grid.month = month;
    grid.weekStart = normalizeWeekday(weekStart);
    const int offset = monthStartColumn(year, month, grid.weekStart);
    const int days = daysInMonth(year, month);
    grid.rows = (offset + days + kWeekColumns - 1) / kWeekColumns;
    for (int d = 1; d <= days; ++d) {
        const int index = offset + d - 1;
        grid.cells[static_cast<size_t>(index / kWeekColumns)][static_cast<size_t>(index % kWeekColumns)] =
            Cell{d, stateOf({year, month, d}, today)};
    }
    return grid;
}

}  // namespace cal
