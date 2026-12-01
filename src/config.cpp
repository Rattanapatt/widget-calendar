#include "config.h"

#include <windows.h>

#include <knownfolders.h>
#include <shlobj.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string_view>

#include "config_values.h"

namespace {

constexpr wchar_t kWindow[] = L"Window";
constexpr wchar_t kAppearance[] = L"Appearance";
constexpr wchar_t kCalendar[] = L"Calendar";
constexpr wchar_t kGlass[] = L"Glass";

std::wstring ConfigDir() {
    PWSTR appData = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appData))) dir = appData;
    CoTaskMemFree(appData);
    return dir.empty() ? std::wstring{} : dir + L"\\AnnualCalendar";
}

class IniFile {
public:
    explicit IniFile(std::wstring path) : path_(std::move(path)) {}

    std::wstring Get(const wchar_t* section, const wchar_t* key) const {
        wchar_t buf[512];
        GetPrivateProfileStringW(section, key, L"", buf, static_cast<DWORD>(std::size(buf)), path_.c_str());
        return buf;
    }
    bool GetInt(const wchar_t* section, const wchar_t* key, int& out) const {
        const std::wstring s = Get(section, key);
        if (s.empty()) return false;
        wchar_t* end = nullptr;
        const long v = std::wcstol(s.c_str(), &end, 10);
        if (end == s.c_str()) return false;
        out = static_cast<int>(v);
        return true;
    }
    void GetBool(const wchar_t* section, const wchar_t* key, bool& out) const {
        const std::wstring s = Get(section, key);
        if (!s.empty()) out = s == L"1" || _wcsicmp(s.c_str(), L"true") == 0;
    }
    void GetFloat(const wchar_t* section, const wchar_t* key, float& out, float lo, float hi) const {
        float v = 0;
        if (ParseFloat(Get(section, key), v)) out = std::clamp(v, lo, hi);
    }
    void GetColor(const wchar_t* section, const wchar_t* key, uint32_t& out) const {
        uint32_t v = 0;
        if (ParseColor(Get(section, key), v)) out = v;
    }

    bool Set(const wchar_t* section, const wchar_t* key, const std::wstring& value) const {
        return WritePrivateProfileStringW(section, key, value.c_str(), path_.c_str()) != FALSE;
    }

private:
    std::wstring path_;
};

std::wstring FormatFloat(float v) {
    wchar_t buf[32];
    swprintf_s(buf, L"%g", static_cast<double>(v));
    return buf;
}

}  // namespace

std::wstring ConfigPath() {
    const std::wstring dir = ConfigDir();
    return dir.empty() ? std::wstring{} : dir + L"\\config.ini";
}

Config LoadConfig() {
    Config c;
    const std::wstring path = ConfigPath();
    if (path.empty()) return c;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        SaveConfig(c);  // first run: write defaults so the user can find and edit them
        return c;
    }

    const IniFile ini(path);
    // [Widget] was the section name in early builds; read it as a fallback.
    for (const wchar_t* section : {L"Widget", kWindow}) {
        int x = 0, y = 0;
        if (ini.GetInt(section, L"x", x) && ini.GetInt(section, L"y", y)) {
            c.hasPosition = true;
            c.x = x;
            c.y = y;
        }
        if (std::wstring m = ini.Get(section, L"monitor"); !m.empty()) c.monitor = std::move(m);
        ini.GetBool(section, L"locked", c.locked);
    }
    WritePrivateProfileStringW(L"Widget", nullptr, nullptr, path.c_str());  // drop the legacy section

    ini.GetFloat(kAppearance, L"dotSize", c.layout.dotDiameter, 3.0f, 40.0f);
    ini.GetFloat(kAppearance, L"spacing", c.layout.spacing, 0.0f, 40.0f);
    ini.GetColor(kAppearance, L"colorPast", c.theme.past);
    ini.GetColor(kAppearance, L"colorToday", c.theme.today);
    ini.GetColor(kAppearance, L"colorAhead", c.theme.ahead);
    ini.GetColor(kAppearance, L"colorEmpty", c.theme.empty);
    ini.GetColor(kAppearance, L"colorBackground", c.theme.panel);

    int weekStart = 0;
    if (ParseWeekday(ini.Get(kCalendar, L"weekStart"), weekStart)) c.weekStart = weekStart;

    ini.GetBool(kGlass, L"enabled", c.glass.enabled);
    ini.GetFloat(kGlass, L"blur", c.glass.blur, 0.0f, 64.0f);
    ini.GetFloat(kGlass, L"tintOpacity", c.glass.tintOpacity, 0.0f, 1.0f);
    ini.GetFloat(kGlass, L"refraction", c.glass.refraction, 0.0f, 60.0f);

    SaveConfig(c);  // add any keys missing from older/hand-edited files, normalise values
    return c;
}

bool SaveConfig(const Config& c) {
    const std::wstring dir = ConfigDir();
    if (dir.empty()) return false;
    CreateDirectoryW(dir.c_str(), nullptr);  // ok if it already exists
    const IniFile ini(ConfigPath());

    bool ok = true;
    if (c.hasPosition) {
        ok &= ini.Set(kWindow, L"x", std::to_wstring(c.x));
        ok &= ini.Set(kWindow, L"y", std::to_wstring(c.y));
        ok &= ini.Set(kWindow, L"monitor", c.monitor);
    }
    ok &= ini.Set(kWindow, L"locked", c.locked ? L"1" : L"0");

    ok &= ini.Set(kAppearance, L"dotSize", FormatFloat(c.layout.dotDiameter));
    ok &= ini.Set(kAppearance, L"spacing", FormatFloat(c.layout.spacing));
    ok &= ini.Set(kAppearance, L"colorPast", FormatColor(c.theme.past));
    ok &= ini.Set(kAppearance, L"colorToday", FormatColor(c.theme.today));
    ok &= ini.Set(kAppearance, L"colorAhead", FormatColor(c.theme.ahead));
    ok &= ini.Set(kAppearance, L"colorEmpty", FormatColor(c.theme.empty));
    ok &= ini.Set(kAppearance, L"colorBackground", FormatColor(c.theme.panel));

    ok &= ini.Set(kCalendar, L"weekStart", FormatWeekday(c.weekStart));

    ok &= ini.Set(kGlass, L"enabled", c.glass.enabled ? L"1" : L"0");
    ok &= ini.Set(kGlass, L"blur", FormatFloat(c.glass.blur));
    ok &= ini.Set(kGlass, L"tintOpacity", FormatFloat(c.glass.tintOpacity));
    ok &= ini.Set(kGlass, L"refraction", FormatFloat(c.glass.refraction));
    return ok;
}
