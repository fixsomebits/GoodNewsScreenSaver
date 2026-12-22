// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
#pragma once

#include <map>

#include "common.h"
#include "news.h"
#include "settings.h"

struct SaverOptions {
    bool preview = false;
    HWND parent = nullptr;
    bool test = false;          // use the "Test" settings written by the settings dialog
    bool offline = false;       // /offline - only the cached news, no downloads (for testing)
};

int RunSaver(const SaverOptions& options);

struct SaverContext {
    Settings settings;
    NewsStore* store = nullptr;
    NewsPicker picker;
    unsigned pickerVersion = static_cast<unsigned>(-1);
    bool preview = false;
    bool interactive = false;                // "do not close on mouse movement"
    ULONGLONG lastMouseMove = 0;             // GetTickCount64() of the last real mouse movement
    std::map<long long, NewsItem> shared;    // shared news sequence for "same news on all monitors"
    std::wstring openUrl;                    // article to open in the browser after the screen saver closed
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dw = nullptr;

    // Returns the news item number seq for the given slot (monitor). False if there is no news (yet).
    bool GetItem(int slot, int seq, NewsItem& out);
    bool OverlayVisible() const;             // interactive mode: buttons and cursor shown
};

extern SaverContext* g_ctx;
