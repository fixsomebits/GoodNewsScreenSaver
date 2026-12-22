// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// Checks candidate feeds with the real feed code: feedcheck.exe list.txt  (lines: lang|name|url)
#include <cstdio>
#include "../src/feeds.h"
int wmain(int argc, wchar_t** argv)
{
    if (argc < 2) return 1;
    std::wstring text;
    if (!ReadTextFile(argv[1], text)) return 2;
    long long now = UnixNow();
    for (const auto& line : SplitLines(text)) {
        if (line[0] == L'#') continue;
        size_t a = line.find(L'|'), b = line.find(L'|', a + 1);
        if (a == std::wstring::npos || b == std::wstring::npos) continue;
        FeedSource f;
        f.lang = line.substr(0, a);
        f.name = line.substr(a + 1, b - a - 1);
        f.url = Trim(line.substr(b + 1));
        f.id = Format(L"chk-%08x", (unsigned)std::hash<std::wstring>()(f.url));
        f.builtIn = true;
        FetchResult r = RefreshFeed(f, 0, true);
        FeedHealth h = LoadFeedHealth(f);
        ParsedFeed p;
        LoadCachedFeed(f, p);
        int recent = 0;
        for (auto& it : p.items) if (it.published && now - it.published < 14 * 86400) ++recent;
        double age = h.newest ? (now - h.newest) / 86400.0 : -1;
        printf("%s | %s | state=%d err=%s items=%d recent14d=%d newest=%.1fd moved=%s\n", WideToUtf8(f.lang).c_str(),
               WideToUtf8(f.name).c_str(), EvaluateFeed(h, now, 14), WideToUtf8(r.error).c_str(), h.linked, recent, age,
               WideToUtf8(h.movedTo).c_str());
        for (size_t i = 0; i < p.items.size() && i < 3; ++i)
            printf("      - %s\n", WideToUtf8(p.items[i].title).c_str());
        fflush(stdout);
    }
    return 0;
}
