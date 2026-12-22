// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "settings.h"

#include <algorithm>

#include "lang.h"

static const wchar_t* const kRegKey = L"Software\\fixsomebits\\" APP_NAME;
static const wchar_t* const kRegKeyTest = L"Software\\fixsomebits\\" APP_NAME L"\\Test";

//   key                  bgTop     bgBottom  headline  text      accent    glow1     glow2     card   light
const Theme g_themes[THEME_COUNT] = {
    { L"theme.sunrise",  0x1C1A4A, 0xC8625A, 0xFFFFFF, 0xFFEBDF, 0xFFC857, 0xFFB36B, 0xFF7EB3, 0.40f, false },
    { L"theme.ocean",    0x03213A, 0x0B6E8C, 0xFFFFFF, 0xD8F3FF, 0x6FE3D6, 0x4FC3F7, 0x80FFDB, 0.38f, false },
    { L"theme.forest",   0x0A2618, 0x2D6A3E, 0xFFFFFF, 0xE4F5DF, 0xC6F07A, 0x9BE15D, 0xF5E663, 0.38f, false },
    { L"theme.lavender", 0x261838, 0x6A4A98, 0xFFFFFF, 0xF0E5FF, 0xFFB7E3, 0xC3A6FF, 0xFF9ECF, 0.38f, false },
    { L"theme.night",    0x04060D, 0x111829, 0xF2F4F8, 0xAEB7C8, 0x7AA2FF, 0x3D5AFE, 0x00BFA5, 0.32f, false },
    { L"theme.paper",    0xFBF7EF, 0xEADFCB, 0x1E1E1E, 0x4A4A4A, 0xC8661E, 0xF4C27A, 0x9CCFD8, 0.55f, true  },
    { L"theme.random",   0x1C1A4A, 0xC8625A, 0xFFFFFF, 0xFFEBDF, 0xFFC857, 0xFFB36B, 0xFF7EB3, 0.40f, false },
};

const int kRefreshChoices[] = { 30, 60, 120, 240, 480, 720 };
const int kRefreshChoiceCount = static_cast<int>(_countof(kRefreshChoices));
const int kMaxAgeChoices[] = { 1, 3, 7, 14, 30, 60 };
const int kMaxAgeChoiceCount = static_cast<int>(_countof(kMaxAgeChoices));

bool Settings::IsFeedEnabled(const std::wstring& id) const
{
    return enabledFeeds.find(L";" + id + L";") != std::wstring::npos;
}

void Settings::SetFeedEnabled(const std::wstring& id, bool enabled)
{
    std::wstring token = L";" + id + L";";
    size_t pos = enabledFeeds.find(token);
    if (!enabled) {
        if (pos != std::wstring::npos) enabledFeeds.erase(pos, token.size() - 1);
        if (enabledFeeds == L";") enabledFeeds.clear();
    } else if (pos == std::wstring::npos) {
        if (enabledFeeds.empty()) enabledFeeds = L";";
        enabledFeeds += id + L";";
    }
}

void Settings::EnableDefaultFeeds(bool general)
{
    std::wstring lang = language.empty() ? SystemLanguageCode() : language;
    bool any = false;
    // Technology portals are offered but not switched on by default.
    for (const auto& f : BuiltInFeeds())
        if (f.lang == lang && f.general == general && !f.tech) any = true;
    if (!any) lang = L"en";
    for (const auto& f : BuiltInFeeds())
        if (f.lang == lang && f.general == general && !f.tech) SetFeedEnabled(f.id, true);
}

void Settings::InitDefaultFeeds()
{
    enabledFeeds.clear();
    EnableDefaultFeeds(false);
    EnableDefaultFeeds(true);
    feedsInitialized = true;
}

std::vector<FeedSource> Settings::AllFeeds() const
{
    std::vector<FeedSource> all = BuiltInFeeds();
    for (const auto& f : ParseCustomFeeds(customFeeds, false)) all.push_back(f);
    for (const auto& f : ParseCustomFeeds(customNewsFeeds, true)) all.push_back(f);
    return all;
}

std::vector<FeedSource> Settings::EnabledFeeds() const
{
    std::vector<FeedSource> list;
    for (const auto& f : AllFeeds())
        if (IsFeedEnabled(f.id)) list.push_back(f);
    return list;
}

std::vector<FeedSource> Settings::ActiveFeeds() const
{
    std::vector<FeedSource> list;
    for (const auto& f : EnabledFeeds())
        if (f.general ? goodShare < 100 : goodShare > 0) list.push_back(f);
    return list;
}

static DWORD ReadDword(HKEY key, const wchar_t* name, DWORD def)
{
    DWORD value = 0, size = sizeof(value), type = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS &&
        type == REG_DWORD)
        return value;
    return def;
}

static bool HasValue(HKEY key, const wchar_t* name)
{
    return RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
}

static std::wstring ReadString(HKEY key, const wchar_t* name, const std::wstring& def)
{
    DWORD type = 0, size = 0;
    if (RegQueryValueExW(key, name, nullptr, &type, nullptr, &size) != ERROR_SUCCESS || type != REG_SZ)
        return def;
    std::wstring s(size / sizeof(wchar_t) + 1, L'\0');
    if (RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&s[0]), &size) != ERROR_SUCCESS)
        return def;
    s.resize(wcslen(s.c_str()));
    return s;
}

static void WriteDword(HKEY key, const wchar_t* name, DWORD value)
{
    RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
}

static void WriteString(HKEY key, const wchar_t* name, const std::wstring& value)
{
    RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                   static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
}

template <class T> static T Clamp(T v, T lo, T hi) { return std::max(lo, std::min(hi, v)); }

template <size_t N> static int Nearest(const int (&choices)[N], int v)
{
    int best = choices[0];
    for (int c : choices)
        if (std::abs(c - v) < std::abs(best - v)) best = c;
    return best;
}

void Settings::Load(bool test)
{
    *this = Settings();
    bool hasShare = false;
    customFeeds = kDefaultCustomFeeds;
    customNewsFeeds = kDefaultCustomNewsFeeds;
    HKEY key = nullptr;
    // The interface language always lives in the main key (the test run has no dialog).
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
        language = ReadString(key, L"Language", L"");
        RegCloseKey(key);
    }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, test ? kRegKeyTest : kRegKey, 0, KEY_READ, &key) == ERROR_SUCCESS) {
        theme = Clamp<int>(static_cast<int>(ReadDword(key, L"Theme", theme)), 0, THEME_COUNT - 1);
        fontName = ReadString(key, L"Font", fontName);
        textSize = Clamp<int>(static_cast<int>(ReadDword(key, L"TextSize", textSize)), 1, 10);
        displaySeconds = Clamp<int>(static_cast<int>(ReadDword(key, L"DisplaySeconds", displaySeconds)), 6, 60);
        showTeaser = ReadDword(key, L"ShowTeaser", showTeaser) != 0;
        skipWithoutText = ReadDword(key, L"SkipWithoutText", skipWithoutText) != 0;
        showQr = ReadDword(key, L"ShowQrCode", showQr) != 0;
        animatedBackground = ReadDword(key, L"AnimatedBackground", animatedBackground) != 0;
        statusBar = ReadDword(key, L"StatusBar", statusBar) != 0;
        monitorMode = Clamp<int>(static_cast<int>(ReadDword(key, L"MonitorMode", monitorMode)), 0, 2);
        monitorIndex = Clamp<int>(static_cast<int>(ReadDword(key, L"MonitorIndex", monitorIndex)), 0, 31);
        sameOnAll = ReadDword(key, L"SameOnAllMonitors", sameOnAll) != 0;
        interactive = ReadDword(key, L"StayOpenOnMouseMove", interactive) != 0;
        refreshMinutes = Nearest(kRefreshChoices, static_cast<int>(ReadDword(key, L"RefreshMinutes", refreshMinutes)));
        maxAgeDays = Nearest(kMaxAgeChoices, static_cast<int>(ReadDword(key, L"MaxAgeDays", maxAgeDays)));
        hasShare = HasValue(key, L"GoodNewsShare");
        goodShare = Clamp<int>(static_cast<int>(ReadDword(key, L"GoodNewsShare", goodShare)), 0, 100) / 5 * 5;
        onlineNotices = ReadDword(key, L"OnlineNotices", onlineNotices) != 0;
        feedsInitialized = HasValue(key, L"EnabledFeeds");
        enabledFeeds = ReadString(key, L"EnabledFeeds", L"");
        customFeeds = ReadString(key, L"CustomFeeds", customFeeds);
        customNewsFeeds = ReadString(key, L"CustomNewsFeeds", customNewsFeeds);
        blockedWords = ReadString(key, L"BlockedWords", L"");
        blockedNewsWords = ReadString(key, L"BlockedNewsWords", L"");
        RegCloseKey(key);
    }
    if (fontName.empty()) fontName = L"Segoe UI";
    if (!feedsInitialized) InitDefaultFeeds();
    else if (!hasShare) EnableDefaultFeeds(true);   // settings of version 1.0: switch on the general news once
}

void Settings::Save(bool test) const
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, test ? kRegKeyTest : kRegKey, 0, nullptr, 0, KEY_WRITE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return;
    WriteDword(key, L"Theme", theme);
    WriteString(key, L"Font", fontName);
    WriteDword(key, L"TextSize", textSize);
    WriteDword(key, L"DisplaySeconds", displaySeconds);
    WriteDword(key, L"ShowTeaser", showTeaser);
    WriteDword(key, L"SkipWithoutText", skipWithoutText);
    WriteDword(key, L"ShowQrCode", showQr);
    WriteDword(key, L"AnimatedBackground", animatedBackground);
    WriteDword(key, L"StatusBar", statusBar);
    WriteDword(key, L"MonitorMode", monitorMode);
    WriteDword(key, L"MonitorIndex", monitorIndex);
    WriteDword(key, L"SameOnAllMonitors", sameOnAll);
    WriteDword(key, L"StayOpenOnMouseMove", interactive);
    WriteDword(key, L"RefreshMinutes", refreshMinutes);
    WriteDword(key, L"MaxAgeDays", maxAgeDays);
    WriteDword(key, L"GoodNewsShare", goodShare);
    WriteDword(key, L"OnlineNotices", onlineNotices);
    WriteString(key, L"EnabledFeeds", enabledFeeds.empty() ? L";" : enabledFeeds);
    WriteString(key, L"CustomFeeds", customFeeds);
    WriteString(key, L"CustomNewsFeeds", customNewsFeeds);
    WriteString(key, L"BlockedWords", blockedWords);
    WriteString(key, L"BlockedNewsWords", blockedNewsWords);
    if (!test) WriteString(key, L"Language", language);
    RegCloseKey(key);
}

void Settings::ResolveRandomTheme()
{
    if (theme == THEME_RANDOM) theme = RandInt(0, THEME_RANDOM - 1);
}
