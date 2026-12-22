// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
#pragma once

#include "common.h"
#include "feeds.h"

struct Theme {
    const wchar_t* key;      // language key of the name
    uint32_t bgTop, bgBottom, headline, text, accent, glow1, glow2;
    float card;              // opacity of the card behind the text (black, or white for light themes)
    bool light;
};

enum ThemeId {
    THEME_SUNRISE = 0, THEME_OCEAN, THEME_FOREST, THEME_LAVENDER, THEME_NIGHT, THEME_PAPER,
    THEME_RANDOM,            // picks one of the themes above at every start
    THEME_COUNT
};

extern const Theme g_themes[THEME_COUNT];

enum MonitorModeId { MON_ALL = 0, MON_PRIMARY, MON_SPECIFIC };

// Update intervals (minutes) and maximum news ages (days) offered in the settings.
extern const int kRefreshChoices[];
extern const int kRefreshChoiceCount;
extern const int kMaxAgeChoices[];
extern const int kMaxAgeChoiceCount;

struct Settings {
    int theme = THEME_RANDOM;
    std::wstring fontName = L"Segoe UI";
    int textSize = 5;            // 1..10
    int displaySeconds = 15;     // 6..60
    bool showTeaser = true;
    bool skipWithoutText = true;   // skip news that are only a headline (no or very little text)
    bool showQr = true;
    bool animatedBackground = true;
    bool statusBar = true;
    int monitorMode = MON_ALL;
    int monitorIndex = 0;        // used with MON_SPECIFIC
    bool sameOnAll = false;
    bool interactive = false;    // do not close on mouse movement; headlines can be clicked
    int refreshMinutes = 60;
    int maxAgeDays = 7;
    int goodShare = 75;          // share of positive news in percent (0..100, steps of 5); the rest is general news
    bool onlineNotices = true;   // use the online notice list of withdrawn feeds
    std::wstring enabledFeeds;   // ";id;id;" - built-in and custom feeds that are switched on
    bool feedsInitialized = false;
    std::wstring customFeeds;        // text of the list of own positive news feeds
    std::wstring customNewsFeeds;    // text of the list of own general news feeds
    std::wstring blockedWords;       // word filter for positive news: one word or phrase per line
    std::wstring blockedNewsWords;   // word filter for general news
    std::wstring language;       // user interface language ("" = system language)

    bool IsFeedEnabled(const std::wstring& id) const;
    void SetFeedEnabled(const std::wstring& id, bool enabled);
    void InitDefaultFeeds();     // built-in feeds in the Windows display language (English if none)
    void EnableDefaultFeeds(bool general);   // switches on the built-in feeds of one type in that language

    std::vector<FeedSource> AllFeeds() const;       // built-in + custom
    std::vector<FeedSource> EnabledFeeds() const;
    // Enabled feeds of the types that are shown with the current share (no general news at 100 %, ...).
    std::vector<FeedSource> ActiveFeeds() const;

    void Load(bool test = false);
    void Save(bool test = false) const;

    void ResolveRandomTheme();   // THEME_RANDOM -> a concrete theme for this run
};
