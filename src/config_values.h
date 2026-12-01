#pragma once
// Pure parsing/formatting of config values (no Win32) — unit-tested.

#include <cstdint>
#include <string>
#include <string_view>

// "#RRGGBB" or "RRGGBB" (case-insensitive) -> 0xRRGGBB.
bool ParseColor(std::wstring_view text, uint32_t& out);
std::wstring FormatColor(uint32_t rgb);  // "#RRGGBB"

// "Sunday".."Saturday" (case-insensitive, 3-letter prefixes ok) or "0".."6" -> 0 = Sunday.
bool ParseWeekday(std::wstring_view text, int& out);
std::wstring FormatWeekday(int weekday);

bool ParseFloat(std::wstring_view text, float& out);
