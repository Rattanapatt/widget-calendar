#pragma once
// Pure calendar logic for the "year in dots" grid. No Win32 dependencies so it can be unit tested.

#include <array>

namespace cal {

inline constexpr int kMonths = 12;
inline constexpr int kColumns = 37;  // 31 days + up to 6 leading empty slots

struct Date {
    int year = 1970;
    int month = 1;  // 1..12
    int day = 1;    // 1..31

    friend constexpr bool operator==(const Date&, const Date&) = default;
    friend constexpr auto operator<=>(const Date&, const Date&) = default;
};

enum class DayState { Empty, Past, Today, Ahead };

struct Cell {
    int day = 0;  // 0 = empty slot (no date)
    DayState state = DayState::Empty;
};

struct YearGrid {
    int year = 0;
    int weekStart = 0;  // 0 = Sunday ... 6 = Saturday
    std::array<std::array<Cell, kColumns>, kMonths> cells{};
};

// Month view: 7 weekday columns x up to 6 week rows.
inline constexpr int kWeekColumns = 7;
inline constexpr int kMaxWeekRows = 6;

struct MonthGrid {
    int year = 0;
    int month = 1;      // 1..12
    int weekStart = 0;  // 0 = Sunday ... 6 = Saturday
    int rows = 0;       // week rows actually used (4..6)
    std::array<std::array<Cell, kWeekColumns>, kMaxWeekRows> cells{};
};

bool isLeapYear(int year);
int daysInMonth(int year, int month);
int daysInYear(int year);

// Weekday of a date, 0 = Sunday ... 6 = Saturday.
int weekdayOf(const Date& date);

// Column (0-based) of day 1 of the month, given which weekday starts the week.
int monthStartColumn(int year, int month, int weekStart = 0);

// Weekday (0 = Sunday) shown in a header column, given the week start.
int weekdayOfColumn(int column, int weekStart = 0);

// State of a specific date relative to "today".
DayState stateOf(const Date& date, const Date& today);

YearGrid buildYearGrid(int year, const Date& today, int weekStart = 0);
MonthGrid buildMonthGrid(int year, int month, const Date& today, int weekStart = 0);

}  // namespace cal
