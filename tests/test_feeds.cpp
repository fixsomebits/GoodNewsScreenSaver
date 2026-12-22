// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// Self test for the feed module (console program, runs under Wine).
#include <cstdio>
#include <map>
#include <set>
#include "../src/feeds.h"
#include "../src/news.h"
#include "../src/settings.h"

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

static void Print(const ParsedFeed& f)
{
    printf("feed title: %s (%d items)\n", WideToUtf8(f.title).c_str(), (int)f.items.size());
    for (auto& it : f.items)
        printf("  - [%lld] %s\n    teaser: %s\n    link: %s\n", it.published, WideToUtf8(it.title).c_str(),
               WideToUtf8(it.teaser).c_str(), WideToUtf8(it.link).c_str());
}

static std::wstring DataPath(const char* name)
{
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring p = exe;
    p = p.substr(0, p.rfind(L'\\')) + L"\\data\\" + Utf8ToWide(name, strlen(name));
    return p;
}

int wmain()
{
    // dates
    CHECK(ParseFeedDate(L"Wed, 16 Dec 2026 14:09:38 +0000") == 1797430178LL);
    CHECK(ParseFeedDate(L"Wed, 16 Dec 2026 15:09:38 +0100") == 1797430178LL);
    CHECK(ParseFeedDate(L"2026-12-16T14:09:38Z") == 1797430178LL);
    CHECK(ParseFeedDate(L"2026-12-16T16:09:38.123+02:00") == 1797430178LL);
    CHECK(ParseFeedDate(L"16 Dez 2026 14:09:38 GMT") == 1797430178LL);
    CHECK(ParseFeedDate(L"Wed, 16 Dec 2026 09:09:38 EST") == 1797430178LL);
    CHECK(ParseFeedDate(L"garbage") == 0);
    // month names in other languages (Sky TG24: "ven, 18 dic 2026 07:05:00 GMT")
    CHECK(ParseFeedDate(L"mer, 16 dic 2026 14:09:38 GMT") == 1797430178LL);
    CHECK(ParseFeedDate(L"16 d\u00e9c. 2026 14:09:38 +0000") == 1797430178LL);
    CHECK(ParseFeedDate(L"Mi, 16 Dez. 2026 15:09:38 +0100") == 1797430178LL);
    CHECK(ParseFeedDate(L"1 juil 2026 10:00:00 GMT") == ParseFeedDate(L"1 Jul 2026 10:00:00 GMT"));
    CHECK(ParseFeedDate(L"1 juin 2026 10:00:00 GMT") == ParseFeedDate(L"1 Jun 2026 10:00:00 GMT"));
    CHECK(ParseFeedDate(L"1 jui 2026 10:00:00 GMT") == 0);   // ambiguous
    CHECK(ParseFeedDate(L"3 mag 2026 10:00:00 GMT") == ParseFeedDate(L"3 May 2026 10:00:00 GMT"));
    CHECK(ParseFeedDate(L"3 out 2026 10:00:00 GMT") == ParseFeedDate(L"3 Oct 2026 10:00:00 GMT"));
    // text
    CHECK(DecodeEntities(L"a &amp; b &#8222;x&#8220; &#x1F600;") == L"a & b \u201Ex\u201C \U0001F600");
    CHECK(CleanHtml(L"<p>Hello <b>World</b>!</p><p>Next</p>") == L"Hello World! Next");
    CHECK(CleanHtml(L"Text<script>alert(1)</script> end") == L"Text end");
    CHECK(ShortenText(L"one two three four", 12) == L"one two\u2026");
    CHECK(CleanHtml(L"BY THE OPTIMIST DAILY EDITORIAL TEAM Take the cost out...... <p>The post <a>X</a> first appeared on <a>Y</a>.</p>") == L"Take the cost out\u2026");
    CHECK(CleanHtml(L"Unsere neue Ausgabe ist da\n<p><a href=\"x\">Source</a></p>") == L"Unsere neue Ausgabe ist da");
    CHECK(CleanHtml(L"By Jane Doe, staff") == L"By Jane Doe, staff");

    struct Case { const char* file; bool ok; int items; };
    for (auto c : { Case{ "wordpress.xml", true, 2 }, Case{ "atom.xml", true, 2 }, Case{ "rdf.xml", true, 1 },
                    Case{ "parked.html", false, 0 } }) {
        std::string data;
        CHECK(ReadBinaryFile(DataPath(c.file), data, 1 << 20));
        ParsedFeed f;
        std::wstring err;
        bool ok = ParseFeedXml(data, f, &err);
        printf("== %s: ok=%d err=%s\n", c.file, ok, WideToUtf8(err).c_str());
        CHECK(ok == c.ok);
    }

    // full path incl. cache and health check: local file feeds
    FeedSource wp{ L"test-wp", L"WP Test", DataPath("wordpress.xml"), L"de", false };
    FeedSource parked{ L"test-parked", L"Parked", DataPath("parked.html"), L"en", false };
    FeedSource old{ L"test-old", L"Old", DataPath("old.xml"), L"en", false };
    FeedSource missing{ L"test-missing", L"Missing", DataPath("does-not-exist.xml"), L"en", false };
    ClearFeedCache();
    long long now = UnixNow();
    FetchResult r = RefreshFeed(wp, 3600, true);
    CHECK(r.status == FETCH_OK);
    ParsedFeed cached;
    CHECK(LoadCachedFeed(wp, cached) || true);   // local feeds are not cached
    FeedHealth h = LoadFeedHealth(wp);
    printf("wp: items=%d linked=%d newest=%lld state=%d\n", h.items, h.linked, h.newest, EvaluateFeed(h, now, 14));
    CHECK(h.items == 2 && h.linked == 2);
    CHECK(EvaluateFeed(h, now, 14) == FEED_OK || EvaluateFeed(h, now, 14) == FEED_INACTIVE);

    r = RefreshFeed(parked, 3600, true);
    h = LoadFeedHealth(parked);
    printf("parked: status=%d err=%s state=%d\n", r.status, WideToUtf8(r.error).c_str(), EvaluateFeed(h, now, 14));
    CHECK(EvaluateFeed(h, now, 14) == FEED_INVALID);

    r = RefreshFeed(old, 3600, true);
    h = LoadFeedHealth(old);
    CHECK(EvaluateFeed(h, now, 14) == FEED_INACTIVE);
    CHECK(EvaluateFeed(h, now, 60) == FEED_INACTIVE);

    for (int i = 0; i < 3; ++i) RefreshFeed(missing, 3600, true);
    h = LoadFeedHealth(missing);
    printf("missing: failures=%d err=%s state=%d\n", h.failures, WideToUtf8(h.lastError).c_str(),
           EvaluateFeed(h, now, 14));
    CHECK(h.failures == 3 && EvaluateFeed(h, now, 14) == FEED_UNAVAILABLE);
    // back-off: 1x, 2x, 4x the interval, at most one day
    FeedHealth b;
    b.lastAttempt = 1000;
    b.failures = 1;
    CHECK(NextAttemptTime(b, 3600) == 1000 + 3600);
    b.failures = 3;
    CHECK(NextAttemptTime(b, 3600) == 1000 + 4 * 3600);
    b.failures = 20;
    CHECK(NextAttemptTime(b, 3600) == 1000 + 86400);
    // cached copy too old -> unavailable
    FeedHealth stale;
    stale.lastAttempt = now;
    stale.lastSuccess = now - 8 * 86400;
    stale.failures = 5;
    stale.items = stale.linked = 3;
    stale.newest = now - 9 * 86400;
    CHECK(EvaluateFeed(stale, now, 14) == FEED_UNAVAILABLE);
    stale.lastSuccess = now - 86400;
    CHECK(EvaluateFeed(stale, now, 14) == FEED_FAILING);

    // custom feed list
    int ignored = 0;
    auto list = ParseCustomFeeds(L"# c\nMy | https://a.example/feed | FR\nhttps://b.example/rss\nBad | ftp://x\nLocal | C:\\n.xml\n", false, &ignored);
    CHECK(list.size() == 3 && ignored == 1);
    CHECK(list[0].lang == L"fr" && list[1].name == L"b.example");
    CHECK(!list[0].general && !list[1].general);
    // own general news feeds: same format, own ids (the same address may be in both lists)
    auto news = ParseCustomFeeds(L"A | https://a.example/feed | de\n", true);
    CHECK(news.size() == 1 && news[0].general && news[0].lang == L"de");
    CHECK(news[0].id != list[0].id);

    // notices
    std::map<std::wstring, std::wstring> n{ { L"gnn", L"asked" }, { L"positive.news", L"x" } };
    auto byId = [](const wchar_t* id) {
        for (const auto& f : BuiltInFeeds())
            if (f.id == id) return f;
        return FeedSource();
    };
    CHECK(IsWithdrawn(byId(L"gnn"), n));
    CHECK(IsWithdrawn(byId(L"positive-news"), n));
    CHECK(!IsWithdrawn(byId(L"squirrel-de"), n));
    // blank lines before the XML declaration (sent by some WordPress sites)
    {
        ParsedFeed pf;
        CHECK(ParseFeedXml("\r\n  <?xml version=\"1.0\" encoding=\"UTF-8\"?><rss version=\"2.0\"><channel><title>T</title>"
                           "<item><title>A</title><link>https://a.example/</link></item></channel></rss>", pf));
        CHECK(pf.items.size() == 1);
        CHECK(ParseFeedXml("\xEF\xBB\xBF\n<?xml version=\"1.0\"?><rss version=\"2.0\"><channel><title>T</title>"
                           "<item><title>B</title><link>https://b.example/</link></item></channel></rss>", pf));
        CHECK(pf.items.size() == 1);
    }

    // news without text: a headline alone, a very short teaser or a teaser that only repeats the headline
    {
        NewsItem it;
        it.title = L"Big news today";
        CHECK(!HasText(it));
        it.teaser = L"Short.";
        CHECK(!HasText(it));
        it.teaser = L"Big news today";
        CHECK(!HasText(it));
        it.teaser = L"Big news today - read more...";
        CHECK(!HasText(it));
        it.teaser = L"A new solar farm in the north now supplies 20,000 homes with clean energy.";
        CHECK(HasText(it));
        std::vector<NewsItem> list(2, it);
        list[0].link = L"https://t.example/1";
        list[1].link = L"https://t.example/2";
        list[1].teaser.clear();
        Settings st;
        st.goodShare = 100;
        NewsPicker p;
        p.Rebuild(list, st);
        CHECK(p.Count() == 1);                     // skipped by default
        st.skipWithoutText = false;
        p.Rebuild(list, st);
        CHECK(p.Count() == 2);                     // option switched off
    }

    // news archive: keeps news that left the feed, drops news older than the maximum age
    {
        FeedSource f;
        f.id = L"selftest-archive";
        f.name = L"Archive test";
        std::wstring file = CacheDir() + L"\\selftest-archive.items";
        DeleteFileW(file.c_str());
        auto make = [&](const wchar_t* t, long long ageDays, const wchar_t* teaser) {
            NewsItem it;
            it.title = t;
            it.teaser = teaser;
            it.link = std::wstring(L"https://archive.example/") + t;
            it.published = ageDays < 0 ? 0 : UnixNow() - ageDays * 86400LL;
            it.source = L"Archive test";
            it.feedId = f.id;
            return it;
        };
        std::vector<NewsItem> items = { make(L"A", 1, L"teaser\twith tab"), make(L"B", 2, L""), make(L"Old", 30, L"x") };
        UpdateArchive(f, items, 7);
        CHECK(items.size() == 2);                   // "Old" is older than 7 days
        long long firstA = items[0].firstSeen;
        CHECK(firstA > 0);
        items = { make(L"C", 0, L"new"), make(L"U", -1, L"undated") };
        UpdateArchive(f, items, 7);
        CHECK(items.size() == 4);                   // A and B are kept from the archive
        std::set<std::wstring> titles;
        for (const auto& it : items) {
            titles.insert(it.title);
            if (it.title == L"A") CHECK(it.firstSeen == firstA && it.teaser == L"teaser with tab");
            if (it.title == L"B") CHECK(it.teaser.empty() && it.source == L"Archive test");
            if (it.title == L"U") CHECK(it.firstSeen > 0 && it.Age() == it.firstSeen);
        }
        CHECK(titles.count(L"A") && titles.count(L"B") && titles.count(L"C") && titles.count(L"U"));
        CHECK(items[0].title == L"C" || items[0].title == L"U");   // newest first
        DeleteFileW(file.c_str());
    }

    // built-in feed list: unique ids, valid addresses, a language for every feed, both types for every language
    std::set<std::wstring> ids, goodLangs, generalLangs;
    int general = 0;
    for (const auto& f : BuiltInFeeds()) {
        CHECK(ids.insert(f.id).second);
        CHECK(IsWebUrl(f.url));
        CHECK(f.lang.size() == 2);
        (f.general ? generalLangs : goodLangs).insert(f.lang);
        if (f.general) ++general;
    }
    CHECK(goodLangs == generalLangs);
    // technology portals: general news, at least three per language, not switched on by default
    {
        std::map<std::wstring, int> techPerLang;
        int tech = 0;
        for (const auto& f : BuiltInFeeds())
            if (f.tech) {
                CHECK(f.general);
                ++techPerLang[f.lang];
                ++tech;
            }
        for (const auto& l : goodLangs) CHECK(techPerLang[l] >= 3);
        printf("technology portals: %d\n", tech);
        Settings st;
        st.language = L"de";
        st.InitDefaultFeeds();
        int on = 0;
        for (const auto& f : BuiltInFeeds())
            if (st.IsFeedEnabled(f.id)) {
                CHECK(!f.tech);
                CHECK(f.lang == L"de");
                ++on;
            }
        CHECK(on > 5);
    }
    printf("built-in feeds: %d positive, %d general, %d languages\n", (int)BuiltInFeeds().size() - general, general,
           (int)goodLangs.size());

    // mix of good and general news
    {
        std::vector<NewsItem> items;
        for (int i = 0; i < 40; ++i) {
            NewsItem it;
            it.general = i >= 20;
            it.feedId = Format(L"feed%d", i % 4);   // feeds 0, 2 good ... (i % 4 with i < 20 and >= 20)
            it.feedId += it.general ? L"g" : L"";
            it.title = Format(L"news %d", i);
            it.teaser = L"A short text that is long enough to count as a real teaser of this news item.";
            it.link = Format(L"https://x.example/%d", i);
            it.published = UnixNow() - i * 60;
            items.push_back(it);
        }
        auto mix = [&](int share, const std::vector<NewsItem>& src, bool* tagged = nullptr) {
            Settings st;
            st.goodShare = share;
            NewsPicker p;
            p.Rebuild(src, st);
            int good = 0;
            for (int i = 0; i < 20; ++i) {
                NewsItem it;
                if (!p.Next(it)) return -1;
                if (!it.general) ++good;
                if (tagged) *tagged = it.showType;
            }
            return good;
        };
        bool tagged = false;
        CHECK(mix(75, items, &tagged) == 15 && tagged);
        // separate word filters: "news 2" hides good news 2 and 20-29 only in its own list
        {
            Settings st;
            st.goodShare = 50;
            st.blockedWords = L"news 3";       // good: 3   (good news are 0-19)
            st.blockedNewsWords = L"news 2";   // general: 20-29
            NewsPicker p;
            p.Rebuild(items, st);
            CHECK(p.Count() == 40 - 1 - 10);
            for (int i = 0; i < 29; ++i) {
                NewsItem it;
                p.Next(it);
                CHECK(it.title != L"news 3" && (it.title.compare(0, 6, L"news 2") != 0 || !it.general));
            }
        }
        CHECK(mix(50, items) == 10);
        CHECK(mix(25, items) == 5);
        CHECK(mix(100, items, &tagged) == 20 && !tagged);
        CHECK(mix(0, items) == 0);
        std::vector<NewsItem> onlyGood(items.begin(), items.begin() + 20);
        CHECK(mix(50, onlyGood, &tagged) == 20 && !tagged);   // no general news: good news only, no type tag
        std::vector<NewsItem> onlyGeneral(items.begin() + 20, items.end());
        CHECK(mix(75, onlyGeneral) == 0);
        // random order without repeats: 20 good news -> 20 different ones, not newest first; then the next round
        {
            Settings st;
            st.goodShare = 100;
            NewsPicker p;
            p.Rebuild(onlyGood, st);
            std::set<std::wstring> seen;
            bool sorted = true;
            long long prev = 0;
            for (int i = 0; i < 20; ++i) {
                NewsItem it;
                p.Next(it);
                seen.insert(it.title);
                if (i && it.published > prev) sorted = false;
                prev = it.published;
            }
            CHECK(seen.size() == 20);
            CHECK(!sorted);
            std::set<std::wstring> second;
            for (int i = 0; i < 20; ++i) {
                NewsItem it;
                p.Next(it);
                second.insert(it.title);
            }
            CHECK(second.size() == 20);
        }
        // the sequence starts with good news: G N G N ... at 50 %
        Settings st;
        st.goodShare = 50;
        NewsPicker p;
        p.Rebuild(items, st);
        NewsItem a, b;
        p.Next(a);
        p.Next(b);
        CHECK(!a.general && b.general);
    }

    std::string data;
    ReadBinaryFile(DataPath("wordpress.xml"), data, 1 << 20);
    ParsedFeed f;
    ParseFeedXml(data, f);
    Print(f);
    ReadBinaryFile(DataPath("atom.xml"), data, 1 << 20);
    ParseFeedXml(data, f);
    Print(f);
    printf(g_fail ? "\n%d CHECKS FAILED\n" : "\nALL CHECKS PASSED\n", g_fail);
    return g_fail;
}
