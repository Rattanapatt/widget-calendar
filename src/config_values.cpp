#include "config_values.h"

#include <array>
#include <cmath>
#include <cwctype>
#include <string>

namespace {

constexpr std::array<std::wstring_view, 7> kWeekdays = {L"Sunday",   L"Monday", L"Tuesday", L"Wednesday",
                                                        L"Thursday", L"Friday", L"Saturday"};

std::wstring_view Trim(std::wstring_view s) {
    while (!s.empty() && std::iswspace(s.front())) s.remove_prefix(1);
    while (!s.empty() && std::iswspace(s.back())) s.remove_suffix(1);
    return s;
}

bool EqualsNoCase(std::wstring_view a, std::wstring_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
    return true;
}

int HexDigit(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
}

}  // namespace

bool ParseColor(std::wstring_view text, uint32_t& out) {
    text = Trim(text);
    if (!text.empty() && text.front() == L'#') text.remove_prefix(1);
    if (text.size() != 6) return false;
    uint32_t v = 0;
    for (wchar_t c : text) {
        const int d = HexDigit(c);
        if (d < 0) return false;
        v = (v << 4) | static_cast<uint32_t>(d);
    }
    out = v;
    return true;
}

std::wstring FormatColor(uint32_t rgb) {
    constexpr wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring s = L"#";
    for (int shift = 20; shift >= 0; shift -= 4) s += kHex[(rgb >> shift) & 0xF];
    return s;
}

bool ParseWeekday(std::wstring_view text, int& out) {
    text = Trim(text);
    if (text.size() == 1 && text[0] >= L'0' && text[0] <= L'6') {
        out = text[0] - L'0';
        return true;
    }
    if (text.size() < 3) return false;
    for (int i = 0; i < 7; ++i) {
        const std::wstring_view name = kWeekdays[static_cast<size_t>(i)];
        if (text.size() <= name.size() && EqualsNoCase(text, name.substr(0, text.size()))) {
            out = i;
            return true;
        }
    }
    return false;
}

std::wstring FormatWeekday(int weekday) {
    return std::wstring{kWeekdays[static_cast<size_t>(((weekday % 7) + 7) % 7)]};
}

bool ParseFloat(std::wstring_view text, float& out) {
    const std::wstring s{Trim(text)};
    if (s.empty()) return false;
    wchar_t* end = nullptr;
    const float v = std::wcstof(s.c_str(), &end);
    if (end != s.c_str() + s.size() || !std::isfinite(v)) return false;
    out = v;
    return true;
}
