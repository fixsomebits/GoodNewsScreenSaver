// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// News sources: built-in feed list, custom feeds, download (WinHTTP), cache, RSS/Atom parser (XmlLite) and the
// health check that decides whether a feed can be used.
#pragma once

#include <map>

#include "common.h"

struct FeedSource {
    std::wstring id;        // "squirrel-de" for built-in feeds, "custom-<hash>" for custom feeds
    std::wstring name;      // display name
    std::wstring url;       // http(s) URL or a local file path (for own news and testing)
    std::wstring lang;      // "de", "en", ... ("" = unknown)
    bool builtIn = true;
    bool general = false;   // false = positive news, true = general news
    bool tech = false;      // technology portal (general news; own group per language, off by default)
};

const std::vector<FeedSource>& BuiltInFeeds();

// Custom feeds: one feed per line, "Name | URL" or "Name | URL | language". Lines starting with # are comments.
// There are two lists: own positive news feeds and own general news feeds (general = true).
std::vector<FeedSource> ParseCustomFeeds(const std::wstring& text, bool general, int* ignored = nullptr);
extern const wchar_t* const kDefaultCustomFeeds;
extern const wchar_t* const kDefaultCustomNewsFeeds;

struct NewsItem {
    std::wstring title;     // plain text
    std::wstring teaser;    // plain text, shortened
    std::wstring link;      // article URL (only http/https links are kept)
    std::wstring source;    // name of the feed
    std::wstring feedId;
    long long published = 0;   // Unix time, 0 = unknown
    long long firstSeen = 0;   // when the screen saver saw the item for the first time (news archive)
    bool general = false;      // from a general news feed (not a positive news feed)
    bool showType = false;     // show "Positive news" / "News" on screen (set by NewsPicker if both types are mixed)

    std::wstring Key() const { return link.empty() ? title : link; }
    long long Age() const { return published ? published : firstSeen; }   // time used for the maximum age
};

struct ParsedFeed {
    std::wstring title;
    std::vector<NewsItem> items;
};

// Returns false (with a short reason) if the data is not an RSS or Atom feed.
bool ParseFeedXml(const std::string& data, ParsedFeed& out, std::wstring* error = nullptr);

// Text helpers (also used by the self test).
std::wstring DecodeEntities(const std::wstring& s);
std::wstring CleanHtml(const std::wstring& html);
std::wstring ShortenText(const std::wstring& s, size_t maxChars);
long long ParseFeedDate(const std::wstring& s);   // RFC 822 or ISO 8601 -> Unix time (0 = unknown)

// ---------------------------------------------------------------------------------------------------------------
// Health check
//
// Every download is recorded in the cache (time, result, consecutive failures, newest news item, ...). From that
// record EvaluateFeed() decides whether a feed is used:
//   - a feed that cannot be downloaded is retried with a growing pause (1x, 2x, 4x ... the update interval, at most
//     once a day) and its cached copy is used for up to kCacheMaxAgeDays; after that it is skipped
//   - a feed that does not deliver RSS/Atom any more (e.g. a parked domain or an HTML error page) is skipped
//   - a feed whose newest news item is older than the maximum age is skipped ("inactive")
//   - a feed without a single news item with a valid web link is skipped
//   - a feed listed in the online notice list of the project (optional) is skipped, e.g. if a publisher asked
//     for its feed to be removed

enum FeedState {
    FEED_UNKNOWN = 0,     // never checked
    FEED_OK,              // works
    FEED_FAILING,         // the last downloads failed - the cached copy is still used
    FEED_UNAVAILABLE,     // fails for a long time, cached copy too old - skipped
    FEED_INVALID,         // the address does not deliver a news feed (any more) - skipped
    FEED_INACTIVE,        // no news within the maximum age - skipped
    FEED_EMPTY,           // no usable news items (no titles or no web links) - skipped
    FEED_WITHDRAWN,       // switched off by the online notice list - skipped
    FEED_DISABLED,        // not selected in the settings
};

const int kCacheMaxAgeDays = 7;          // a cached copy older than this is not shown any more
const int kMaxRetryPauseHours = 24;      // longest pause between two attempts of a failing feed

struct FeedHealth {
    long long lastAttempt = 0;    // Unix time of the last download attempt
    long long lastSuccess = 0;    // Unix time of the last successful contact (200 or 304)
    int failures = 0;             // consecutive failed attempts
    std::wstring lastError;       // reason of the last failure
    bool invalid = false;         // the last successful download was not a feed
    long long newest = 0;         // date of the newest news item
    int items = 0;                // news items in the cached copy
    int linked = 0;               // ... of which have a valid web link
    std::wstring movedTo;         // host name if the server redirected to another site
};

FeedHealth LoadFeedHealth(const FeedSource& feed);
FeedState EvaluateFeed(const FeedHealth& h, long long now, int maxAgeDays);
bool IsFeedUsable(FeedState s);
// Earliest time of the next download attempt (update interval, longer pause after failures).
long long NextAttemptTime(const FeedHealth& h, long long refreshSeconds);

// Online notice list (feeds/notices.txt in the project repository): "id-or-host | disable | reason".
// Downloaded at most once a day; returns the withdrawn feed ids/hosts with their reason.
std::map<std::wstring, std::wstring> LoadFeedNotices(bool allowDownload, const volatile LONG* cancel = nullptr);
bool IsWithdrawn(const FeedSource& feed, const std::map<std::wstring, std::wstring>& notices,
                 std::wstring* reason = nullptr);

// ---------------------------------------------------------------------------------------------------------------
// Download and cache

enum FetchStatus { FETCH_OK = 0, FETCH_NOT_MODIFIED, FETCH_SKIPPED, FETCH_ERROR };

struct FetchResult {
    int status = FETCH_ERROR;
    std::wstring error;     // for FETCH_ERROR: short description ("HTTP 404", "timeout", "not a feed", ...)
};

// Loads the cached copy of a feed. Returns false if there is none.
bool LoadCachedFeed(const FeedSource& feed, ParsedFeed& out);

// News archive of a feed: keeps every item the feed delivered (also after it disappeared from the feed) until it is
// older than maxAgeDays, at most kMaxArchivePerFeed items. Merges the current items into the archive and returns the
// complete archive in items (newest first).
extern const size_t kMaxArchivePerFeed;
void UpdateArchive(const FeedSource& feed, std::vector<NewsItem>& items, int maxAgeDays);

// Downloads the feed if it is due (see NextAttemptTime; force = always ask the server). A conditional request is
// used, so an unchanged feed costs almost nothing. The result is recorded in the feed's health record.
FetchResult RefreshFeed(const FeedSource& feed, long long refreshSeconds, bool force,
                        const volatile LONG* cancel = nullptr);

void ClearFeedCache();
