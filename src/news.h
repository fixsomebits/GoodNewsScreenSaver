// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// NewsStore: keeps the news of all usable feeds, refreshes them in a background thread and skips feeds that fail
// the health check. NewsPicker: decides which news item is shown next.
#pragma once

#include <map>
#include <mutex>
#include <set>

#include "feeds.h"
#include "settings.h"

class NewsStore {
public:
    ~NewsStore();
    // Loads the cached news at once; with network = true a background thread keeps the feeds up to date.
    void Start(const Settings& settings, bool network);
    // Returns false if the background thread is still busy (a download that cannot be interrupted); the object
    // must not be destroyed then.
    bool Stop();

    unsigned Version() const { return version_; }   // changes whenever the news list changes
    std::vector<NewsItem> Items() const;
    struct Status {
        int feedsUsed = 0;      // feeds with news on screen
        int feedsSkipped = 0;   // enabled feeds skipped by the health check
        long long lastUpdate = 0;
        bool busy = false;      // a download is running
        bool network = false;
    };
    Status GetStatus() const;

private:
    void ThreadProc();
    void LoadFeed(const FeedSource& feed);   // (re)loads the cached copy if the feed passes the health check

    Settings settings_;
    std::vector<FeedSource> feeds_;
    std::map<std::wstring, std::wstring> notices_;
    mutable std::mutex mutex_;
    std::map<std::wstring, std::vector<NewsItem>> byFeed_;
    std::set<std::wstring> skipped_;
    long long lastUpdate_ = 0;
    volatile unsigned version_ = 0;
    volatile bool busy_ = false;
    bool network_ = false;
    volatile LONG stop_ = 0;
    HANDLE stopEvent_ = nullptr;
    HANDLE thread_ = nullptr;
    static DWORD WINAPI ThreadStart(LPVOID self);
};

// Good and general news are kept in two pools; Next() takes them in the ratio of Settings::goodShare (75 % ->
// good, general, good, good, good, general, ...) and draws a random, not yet shown item from the pool. If one pool
// is empty, the other one is used.
class NewsPicker {
public:
    void Rebuild(const std::vector<NewsItem>& all, const Settings& settings);
    bool Next(NewsItem& out);
    int Count() const { return static_cast<int>(order_[0].size() + order_[1].size()); }
    int Sources() const { return sources_; }
    bool Mixed() const { return !order_[0].empty() && !order_[1].empty(); }   // both types are on screen

private:
    bool NextFrom(int list, NewsItem& out);

    std::vector<NewsItem> order_[2];   // [0] positive news, [1] general news
    std::set<std::wstring> shown_;
    std::wstring last_, lastFeed_;
    int sources_ = 0;
    int share_ = 100;    // percent of positive news
    int credit_ = -1;    // ratio counter (-1 = not started)
};

// True if the item contains one of the blocked words (one per line, case-insensitive).
// True if the item has a real text besides the headline (at least kMinTextChars letters or digits that do not just
// repeat the headline).
const int kMinTextChars = 40;
bool HasText(const NewsItem& item);
bool IsBlocked(const NewsItem& item, const std::vector<std::wstring>& blockedLower);
