// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "news.h"

#include <algorithm>
#include <cwctype>

// ---------------------------------------------------------------------------------------------------------------
// NewsStore

NewsStore::~NewsStore()
{
    Stop();
}

void NewsStore::Start(const Settings& settings, bool network)
{
    settings_ = settings;
    feeds_ = settings.ActiveFeeds();
    network_ = network;
    notices_ = settings.onlineNotices ? LoadFeedNotices(false) : std::map<std::wstring, std::wstring>();
    for (const auto& f : feeds_) LoadFeed(f);
    if (network_ && !feeds_.empty()) {
        stop_ = 0;
        stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        thread_ = CreateThread(nullptr, 0, ThreadStart, this, 0, nullptr);
    }
}

bool NewsStore::Stop()
{
    if (thread_) {
        InterlockedExchange(&stop_, 1);
        SetEvent(stopEvent_);
        // A running download notices the stop flag between two blocks; do not keep the user waiting longer.
        if (WaitForSingleObject(thread_, 1500) != WAIT_OBJECT_0) {
            CloseHandle(thread_);   // the process ends right after this anyway
            thread_ = nullptr;
            return false;           // the thread still uses this object - keep it
        }
        CloseHandle(thread_);
        thread_ = nullptr;
    }
    if (stopEvent_) {
        CloseHandle(stopEvent_);
        stopEvent_ = nullptr;
    }
    return true;
}

std::vector<NewsItem> NewsStore::Items() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<NewsItem> all;
    for (const auto& kv : byFeed_) all.insert(all.end(), kv.second.begin(), kv.second.end());
    return all;
}

NewsStore::Status NewsStore::GetStatus() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    Status s;
    for (const auto& kv : byFeed_)
        if (!kv.second.empty()) ++s.feedsUsed;
    s.feedsSkipped = static_cast<int>(skipped_.size());
    s.lastUpdate = lastUpdate_;
    s.busy = busy_;
    s.network = network_;
    return s;
}

void NewsStore::LoadFeed(const FeedSource& feed)
{
    ParsedFeed parsed;
    bool use = false;
    if (!IsWithdrawn(feed, notices_)) {
        FeedState state = EvaluateFeed(LoadFeedHealth(feed), UnixNow(), settings_.maxAgeDays);
        use = IsFeedUsable(state) && LoadCachedFeed(feed, parsed);
    }
    for (auto& it : parsed.items) it.general = feed.general;
    if (use) UpdateArchive(feed, parsed.items, settings_.maxAgeDays);   // also the news that left the feed
    std::lock_guard<std::mutex> lock(mutex_);
    if (use) {
        byFeed_[feed.id] = parsed.items;
        skipped_.erase(feed.id);
        if (parsed.items.empty()) byFeed_.erase(feed.id);
    } else {
        byFeed_.erase(feed.id);
        // "Never downloaded yet" is not a problem of the feed - only count feeds that failed the check.
        FeedHealth h = LoadFeedHealth(feed);
        if (h.lastAttempt != 0 || IsWithdrawn(feed, notices_)) skipped_.insert(feed.id);
    }
    ++version_;
}

DWORD WINAPI NewsStore::ThreadStart(LPVOID self)
{
    static_cast<NewsStore*>(self)->ThreadProc();
    return 0;
}

void NewsStore::ThreadProc()
{
    const long long refresh = settings_.refreshMinutes * 60LL;
    while (!stop_) {
        busy_ = true;
        if (settings_.onlineNotices) {
            auto n = LoadFeedNotices(true, &stop_);
            if (stop_) break;
            notices_ = n;
        }
        bool contacted = false;
        for (const auto& f : feeds_) {
            if (stop_) break;
            if (IsWithdrawn(f, notices_)) {
                LoadFeed(f);
                continue;
            }
            FetchResult r = RefreshFeed(f, refresh, false, &stop_);
            if (stop_) break;
            if (r.status != FETCH_SKIPPED) LoadFeed(f);
            if (r.status == FETCH_OK || r.status == FETCH_NOT_MODIFIED) contacted = true;
        }
        busy_ = false;
        if (stop_) break;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (contacted) lastUpdate_ = UnixNow();
            else if (!lastUpdate_) {
                // Nothing downloaded in this round: show the time of the newest cached copy instead.
                for (const auto& f : feeds_) lastUpdate_ = std::max(lastUpdate_, LoadFeedHealth(f).lastSuccess);
            }
            ++version_;
        }
        // Sleep until the next feed is due (at least one minute, at most one update interval).
        long long now = UnixNow(), next = now + refresh;
        for (const auto& f : feeds_) next = std::min(next, NextAttemptTime(LoadFeedHealth(f), refresh));
        long long wait = std::max(60LL, next - now);
        WaitForSingleObject(stopEvent_, static_cast<DWORD>(std::min(wait, 86400LL) * 1000));
    }
    busy_ = false;
}

// ---------------------------------------------------------------------------------------------------------------
// NewsPicker

bool HasText(const NewsItem& item)
{
    std::wstring text = ToLower(Trim(item.teaser));
    std::wstring title = ToLower(Trim(item.title));
    if (!title.empty() && text.compare(0, title.size(), title) == 0) text.erase(0, title.size());   // repeats the headline
    int chars = 0;
    for (wchar_t c : text)
        if (std::iswalnum(c)) ++chars;
    return chars >= kMinTextChars;
}

bool IsBlocked(const NewsItem& item, const std::vector<std::wstring>& blockedLower)
{
    if (blockedLower.empty()) return false;
    std::wstring text = ToLower(item.title + L" " + item.teaser);
    for (const auto& w : blockedLower)
        if (text.find(w) != std::wstring::npos) return true;
    return false;
}

void NewsPicker::Rebuild(const std::vector<NewsItem>& all, const Settings& settings)
{
    // Separate word filters for positive news [0] and general news [1].
    std::vector<std::wstring> blocked[2];
    for (int t = 0; t < 2; ++t)
        for (const auto& w : SplitLines(t ? settings.blockedNewsWords : settings.blockedWords))
            if (w[0] != L'#') blocked[t].push_back(ToLower(w));
    long long cutoff = UnixNow() - settings.maxAgeDays * 86400LL;
    share_ = settings.goodShare;

    // All usable news of each type form one pool; Next() draws from it at random.
    order_[0].clear();
    order_[1].clear();
    std::set<std::wstring> feeds, keys;
    for (const auto& it : all) {
        if (it.Age() != 0 && it.Age() < cutoff) continue;
        if (it.general ? share_ >= 100 : share_ <= 0) continue;   // type switched off by the share
        if (IsBlocked(it, blocked[it.general ? 1 : 0])) continue;
        if (settings.skipWithoutText && !HasText(it)) continue;                // only a headline
        if (!keys.insert(it.Key()).second) continue;                  // same article in two feeds
        order_[it.general ? 1 : 0].push_back(it);
        feeds.insert(it.feedId);
    }
    sources_ = static_cast<int>(feeds.size());
}

// Draws a random item of one type that was not shown yet in this run; when all were shown, the type starts over.
// The same source twice in a row is made less likely (one more draw), without favoring small sources.
bool NewsPicker::NextFrom(int list, NewsItem& out)
{
    const auto& pool = order_[list];
    if (pool.empty()) return false;
    std::vector<size_t> candidates;
    for (int pass = 0; pass < 2 && candidates.empty(); ++pass) {
        if (pass == 1)
            for (const auto& it : pool) shown_.erase(it.Key());   // everything shown: start this type over
        for (size_t i = 0; i < pool.size(); ++i) {
            std::wstring key = pool[i].Key();
            if (shown_.count(key) || (key == last_ && pool.size() > 1)) continue;
            candidates.push_back(i);
        }
    }
    if (candidates.empty()) candidates.push_back(0);
    auto draw = [&]() { return candidates[std::min(candidates.size() - 1,
                                                   static_cast<size_t>(Rand01() * candidates.size()))]; };
    size_t pick = draw();
    if (pool[pick].feedId == lastFeed_) pick = draw();
    out = pool[pick];
    shown_.insert(out.Key());
    last_ = out.Key();
    lastFeed_ = out.feedId;
    return true;
}

bool NewsPicker::Next(NewsItem& out)
{
    // Ratio counter: every step adds the share of positive news; 100 credit points buy one positive news item.
    // Starts with a positive news item.
    if (credit_ < 0) credit_ = 100 - share_;
    credit_ += share_;
    int list = 1;
    if (credit_ >= 100) {
        credit_ -= 100;
        list = 0;
    }
    bool ok = NextFrom(list, out) || NextFrom(1 - list, out);   // other type if nothing of this type is available
    if (ok) out.showType = Mixed();
    return ok;
}
