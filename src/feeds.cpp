// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// News sources: built-in feed list, custom feeds, download (WinHTTP), cache, RSS/Atom parser (XmlLite) and the
// health check that decides whether a feed can be used.

#include "feeds.h"

#include <objidl.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <xmllite.h>

#include <algorithm>
#include <cwctype>
#include <map>
#include <set>

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#ifndef WINHTTP_OPTION_DECOMPRESSION
#define WINHTTP_OPTION_DECOMPRESSION 118
#endif
#ifndef WINHTTP_DECOMPRESSION_FLAG_ALL
#define WINHTTP_DECOMPRESSION_FLAG_ALL 3
#endif
#ifndef WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3
#define WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3 0x00002000
#endif

namespace {

const size_t kMaxFeedSize = 8 * 1024 * 1024;   // larger downloads are not a sensible news feed
const size_t kMaxItemsPerFeed = 60;
const size_t kMaxTeaserChars = 420;
const wchar_t kNoticesUrl[] =
    L"https://raw.githubusercontent.com/fixsomebits/GoodNewsScreenSaver/main/feeds/notices.txt";

std::wstring UserAgent()
{
    return L"Mozilla/5.0 (compatible; GoodNewsScreenSaver/" VER_STRING_W L"; +" APP_URL L")";
}

bool StartsWithI(const std::wstring& s, const wchar_t* prefix)
{
    size_t n = wcslen(prefix);
    return s.size() >= n && _wcsnicmp(s.c_str(), prefix, n) == 0;
}

bool IsCancelled(const volatile LONG* cancel)
{
    return cancel && *cancel != 0;
}

uint32_t Fnv1a(const std::wstring& s)
{
    uint32_t h = 2166136261u;
    for (wchar_t c : s) {
        h ^= static_cast<uint32_t>(c);
        h *= 16777619u;
    }
    return h;
}

// Local feed files: "C:\news.xml", "\\server\share\news.xml" or "file:///C:/news.xml".
bool IsLocalPath(const std::wstring& url, std::wstring* path = nullptr)
{
    std::wstring p = url;
    if (StartsWithI(p, L"file:///")) {
        p = p.substr(8);
        for (auto& c : p) if (c == L'/') c = L'\\';
    } else if (StartsWithI(p, L"file://")) {
        p = L"\\\\" + p.substr(7);
        for (auto& c : p) if (c == L'/') c = L'\\';
    }
    bool local = (p.size() > 2 && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) ||
                 (p.size() > 2 && p[0] == L'\\' && p[1] == L'\\');
    if (local && path) *path = p;
    return local;
}

// ---------------------------------------------------------------------------------------------------------------
// HTML entities

struct Entity { const wchar_t* name; wchar_t ch; };
const Entity kEntities[] = {
    { L"amp", L'&' },      { L"lt", L'<' },       { L"gt", L'>' },       { L"quot", L'"' },
    { L"apos", L'\'' },    { L"nbsp", 0x00A0 },   { L"hellip", 0x2026 }, { L"ndash", 0x2013 },
    { L"mdash", 0x2014 },  { L"lsquo", 0x2018 },  { L"rsquo", 0x2019 },  { L"sbquo", 0x201A },
    { L"ldquo", 0x201C },  { L"rdquo", 0x201D },  { L"bdquo", 0x201E },  { L"laquo", 0x00AB },
    { L"raquo", 0x00BB },  { L"lsaquo", 0x2039 }, { L"rsaquo", 0x203A }, { L"auml", 0x00E4 },
    { L"ouml", 0x00F6 },   { L"uuml", 0x00FC },   { L"Auml", 0x00C4 },   { L"Ouml", 0x00D6 },
    { L"Uuml", 0x00DC },   { L"szlig", 0x00DF },  { L"euro", 0x20AC },   { L"pound", 0x00A3 },
    { L"copy", 0x00A9 },   { L"reg", 0x00AE },    { L"trade", 0x2122 },  { L"deg", 0x00B0 },
    { L"middot", 0x00B7 }, { L"bull", 0x2022 },   { L"times", 0x00D7 },  { L"eacute", 0x00E9 },
    { L"egrave", 0x00E8 }, { L"ecirc", 0x00EA },  { L"aacute", 0x00E1 }, { L"agrave", 0x00E0 },
    { L"acirc", 0x00E2 },  { L"iacute", 0x00ED }, { L"oacute", 0x00F3 }, { L"uacute", 0x00FA },
    { L"ccedil", 0x00E7 }, { L"ntilde", 0x00F1 }, { L"Eacute", 0x00C9 }, { L"oslash", 0x00F8 },
    { L"aring", 0x00E5 },  { L"half", 0x00BD },   { L"frac12", 0x00BD }, { L"shy", 0x00AD },
    { L"thinsp", 0x2009 }, { L"ensp", 0x2002 },   { L"emsp", 0x2003 },   { L"zwnj", 0x200C },
    { L"iexcl", 0x00A1 },  { L"iquest", 0x00BF }, { L"sect", 0x00A7 },   { L"para", 0x00B6 },
    { L"prime", 0x2032 },  { L"Prime", 0x2033 },  { L"rarr", 0x2192 },   { L"larr", 0x2190 },
};

void AppendCodePoint(std::wstring& out, unsigned long cp)
{
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return;
    if (cp >= 0x10000) {
        cp -= 0x10000;
        out += static_cast<wchar_t>(0xD800 + (cp >> 10));
        out += static_cast<wchar_t>(0xDC00 + (cp & 0x3FF));
    } else {
        out += static_cast<wchar_t>(cp);
    }
}

bool IsInlineTag(const std::wstring& name)
{
    static const wchar_t* const kInline[] = { L"a",    L"b",    L"i",   L"em",   L"strong", L"span", L"abbr",
                                              L"sup",  L"sub",  L"small", L"u",  L"mark",   L"code", L"font",
                                              L"cite", L"q",    L"s",   L"strike", L"del",  L"ins",  L"time" };
    for (auto t : kInline)
        if (name == t) return true;
    return false;
}

void ReplaceAll(std::wstring& s, const std::wstring& from, const std::wstring& to)
{
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
}

// Removes "The post ... appeared first on ..." (WordPress) and similar boilerplate.
void RemoveBoilerplate(std::wstring& s)
{
    struct Pattern { const wchar_t* start; const wchar_t* marker; };
    const Pattern patterns[] = {
        { L"The post ", L" appeared first on " },
        { L"Der Beitrag ", L" erschien zuerst auf " },
        { L"Der Beitrag ", L" erschien zuerst bei " },
        { L"This article ", L" appeared first on " },
        { L"The post ", L" first appeared on " },
        { L"Der Beitrag ", L" erschien zuerst in " },
    };
    for (const auto& p : patterns) {
        size_t m = s.rfind(p.marker);
        if (m == std::wstring::npos) continue;
        size_t st = s.rfind(p.start, m);
        if (st == std::wstring::npos) continue;
        s.erase(st);
    }
    // Trailing "read more" links
    const wchar_t* const tails[] = { L"Continue reading", L"Read more", L"Read More", L"Weiterlesen",
                                     L"Mehr lesen", L"Keep reading", L"Source", L"Quelle", L"Zur Quelle" };
    for (int pass = 0; pass < 2; ++pass) {
        std::wstring t = Trim(s);
        while (!t.empty() && (t.back() == L'.' || t.back() == 0x2026 || t.back() == L'\u2192' || t.back() == L'>' ||
                              t.back() == L'\u00BB'))
            t.pop_back();
        t = Trim(t);
        for (auto tail : tails) {
            size_t n = wcslen(tail);
            if (t.size() >= n && t.compare(t.size() - n, n, tail) == 0) {
                s = Trim(t.substr(0, t.size() - n));
                break;
            }
        }
    }
    ReplaceAll(s, L"[\u2026]", L"\u2026");
    ReplaceAll(s, L"[...]", L"\u2026");
    ReplaceAll(s, L"[&hellip;]", L"\u2026");
    // "......" or "..." -> one ellipsis character
    std::wstring dots;
    for (size_t i = 0; i < s.size(); ++i) {
        size_t j = i;
        while (j < s.size() && (s[j] == L'.' || s[j] == 0x2026)) ++j;
        size_t run = j - i;
        bool hasEllipsis = false;
        for (size_t k = i; k < j; ++k) hasEllipsis |= s[k] == 0x2026;
        if (run >= 3 || (run >= 2 && hasEllipsis)) {
            dots += L'\u2026';
            i = j - 1;
        } else {
            dots += s[i];
        }
    }
    s = dots;
    ReplaceAll(s, L"\u2026 \u2026", L"\u2026");
    ReplaceAll(s, L"\u2026\u2026", L"\u2026");

    // Leading byline in capitals: "BY THE OPTIMIST DAILY EDITORIAL TEAM Take the cost ..."
    if (s.size() > 3 && (s.compare(0, 3, L"BY ") == 0 || s.compare(0, 3, L"By ") == 0)) {
        size_t pos = 3, upperWords = 0, cut = std::wstring::npos;
        while (pos < s.size()) {
            size_t end = s.find(L' ', pos);
            if (end == std::wstring::npos) break;
            std::wstring w = s.substr(pos, end - pos);
            bool upper = !w.empty();
            for (wchar_t ch : w)
                if (std::iswlower(ch)) upper = false;
            if (!upper) {
                cut = pos;
                break;
            }
            ++upperWords;
            pos = end + 1;
        }
        if (upperWords >= 2 && cut != std::wstring::npos) s = s.substr(cut);
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Feed lists

const std::vector<FeedSource>& BuiltInFeeds()
{
    // Positive news: curated, solutions-oriented or "good news" sites with a public RSS feed. Only headline, teaser and
    // link of each item are shown; see README.md ("News sources and rights").
    static const std::vector<FeedSource> feeds = {
        // German
        { L"squirrel-de", L"Squirrel News (Deutsch)", L"https://squirrel-news.net/de/feed/", L"de", true },
        { L"goodnews-eu", L"Good News (goodnews.eu)", L"https://goodnews.eu/feed/", L"de", true },
        { L"perspective-daily", L"Perspective Daily", L"https://perspective-daily.de/article/feed/rss/public/", L"de", true },
        { L"reset", L"RESET", L"https://reset.org/feed/", L"de", true },
        // English
        { L"squirrel-en", L"Squirrel News (English)", L"https://squirrel-news.net/feed/", L"en", true },
        { L"gnn", L"Good News Network", L"https://www.goodnewsnetwork.org/feed/", L"en", true },
        { L"positive-news", L"Positive News", L"https://www.positive.news/feed/", L"en", true },
        { L"rtbc", L"Reasons to be Cheerful", L"https://reasonstobecheerful.world/feed/", L"en", true },
        { L"goodgoodgood", L"Good Good Good", L"https://www.goodgoodgood.co/articles/rss.xml", L"en", true },
        { L"optimist-daily", L"The Optimist Daily", L"https://www.optimistdaily.com/feed/", L"en", true },
        { L"fixthenews", L"Fix The News", L"https://fixthenews.com/feed", L"en", true },
        { L"dailygood", L"DailyGood", L"https://www.dailygood.org/feed", L"en", true },
        { L"betterindia", L"The Better India", L"https://thebetterindia.com/feed/", L"en", true },
        { L"upworthy", L"Upworthy", L"https://www.upworthy.com/feeds/feed.rss", L"en", true },
        // French
        { L"positivr", L"Positivr", L"https://positivr.fr/feed/", L"fr", true },
        { L"kaizen", L"Kaizen", L"https://www.kaizen-magazine.com/feed/", L"fr", true },
        // Spanish
        { L"cuentamealgobueno", L"Cu\u00e9ntame algo bueno", L"https://www.cuentamealgobueno.com/feed/", L"es", true },
        // Italian
        { L"buonenotizie", L"Buone Notizie", L"https://www.buonenotizie.it/feed/", L"it", true },
        { L"italiachecambia", L"Italia che Cambia", L"https://www.italiachecambia.org/feed/", L"it", true },
        // Portuguese
        { L"sonoticiaboa", L"S\u00f3 Not\u00edcia Boa", L"https://www.sonoticiaboa.com.br/feed/", L"pt", true },
        // Dutch
        { L"goednieuwssite", L"Goed Nieuws", L"https://www.goednieuwssite.org/feed/", L"nl", true },
        { L"nu-goednieuws", L"NU.nl Goed nieuws", L"https://www.nu.nl/rss/goed-nieuws", L"nl", true },
        // Polish
        { L"dobrewiadomosci", L"Dobre Wiadomo\u015bci", L"https://dobrewiadomosci.net.pl/feed/", L"pl", true },
        // Romanian
        { L"romaniapozitiva", L"Rom\u00e2nia Pozitiv\u0103", L"https://www.romaniapozitiva.ro/feed/", L"ro", true },
        // Czech
        { L"pozitivni-zpravy", L"Pozitivn\u00ed zpr\u00e1vy", L"https://www.pozitivni-zpravy.cz/feed/", L"cs", true },

        // General news (second list in the settings). Public broadcasters and news agencies first; only headline,
        // teaser and link of each item are shown.
        // German
        { L"tagesschau", L"tagesschau", L"https://www.tagesschau.de/index~rss2.xml", L"de", true, true },
        { L"zdfheute", L"ZDFheute", L"https://www.zdfheute.de/rss/zdf/nachrichten", L"de", true, true },
        { L"deutschlandfunk", L"Deutschlandfunk", L"https://www.deutschlandfunk.de/nachrichten-100.rss", L"de", true, true },
        { L"dw-de", L"DW Deutsch", L"https://rss.dw.com/rdf/rss-de-all", L"de", true, true },
        { L"srf", L"SRF News", L"https://www.srf.ch/news/bnf/rss/1646", L"de", true, true },
        // English
        { L"bbc", L"BBC News", L"https://feeds.bbci.co.uk/news/rss.xml", L"en", true, true },
        { L"dw-en", L"DW English", L"https://rss.dw.com/rdf/rss-en-all", L"en", true, true },
        { L"npr", L"NPR News", L"https://feeds.npr.org/1001/rss.xml", L"en", true, true },
        { L"rte", L"RT\u00c9 News", L"https://www.rte.ie/feeds/rss/?index=/news/", L"en", true, true },
        { L"aljazeera", L"Al Jazeera English", L"https://www.aljazeera.com/xml/rss/all.xml", L"en", true, true },
        // French
        { L"franceinfo", L"franceinfo", L"https://www.francetvinfo.fr/titres.rss", L"fr", true, true },
        { L"rfi", L"RFI", L"https://www.rfi.fr/fr/rss", L"fr", true, true },
        { L"france24-fr", L"France 24", L"https://www.france24.com/fr/rss", L"fr", true, true },
        { L"rtbf", L"RTBF Info", L"https://rss.rtbf.be/article/rss/highlight_rtbf_info.xml", L"fr", true, true },
        // Spanish
        { L"rtve", L"RTVE Noticias", L"https://api2.rtve.es/rss/temas_noticias.xml", L"es", true, true },
        { L"dw-es", L"DW Espa\u00f1ol", L"https://rss.dw.com/rdf/rss-sp-all", L"es", true, true },
        { L"france24-es", L"France 24 Espa\u00f1ol", L"https://www.france24.com/es/rss", L"es", true, true },
        { L"europapress", L"Europa Press", L"https://www.europapress.es/rss/rss.aspx", L"es", true, true },
        // Italian
        { L"ansa", L"ANSA", L"https://www.ansa.it/sito/ansait_rss.xml", L"it", true, true },
        { L"rainews", L"RaiNews", L"https://www.rainews.it/rss/tutti", L"it", true, true },
        { L"skytg24", L"Sky TG24", L"https://tg24.sky.it/rss/tg24.xml", L"it", true, true },
        // Portuguese
        { L"rtp", L"RTP Not\u00edcias", L"https://www.rtp.pt/noticias/rss", L"pt", true, true },
        { L"agenciabrasil", L"Ag\u00eancia Brasil", L"https://agenciabrasil.ebc.com.br/rss/ultimasnoticias/feed.xml", L"pt", true, true },
        { L"dw-br", L"DW Brasil", L"https://rss.dw.com/rdf/rss-br-all", L"pt", true, true },
        { L"g1", L"g1", L"https://g1.globo.com/rss/g1/", L"pt", true, true },
        // Dutch
        { L"nos", L"NOS", L"https://feeds.nos.nl/nosnieuwsalgemeen", L"nl", true, true },
        { L"vrtnws", L"VRT NWS", L"https://www.vrt.be/vrtnws/nl.rss.articles.xml", L"nl", true, true },
        { L"nu-algemeen", L"NU.nl", L"https://www.nu.nl/rss/Algemeen", L"nl", true, true },
        // Polish
        { L"tvn24", L"TVN24", L"https://tvn24.pl/najnowsze.xml", L"pl", true, true },
        { L"polsatnews", L"Polsat News", L"https://www.polsatnews.pl/rss/wszystkie.xml", L"pl", true, true },
        { L"dw-pl", L"DW Polski", L"https://rss.dw.com/rdf/rss-pol-all", L"pl", true, true },
        // Romanian
        { L"digi24", L"Digi24", L"https://www.digi24.ro/rss", L"ro", true, true },
        { L"rra", L"Radio Rom\u00e2nia Actualit\u0103\u021bi", L"https://www.romania-actualitati.ro/rss", L"ro", true, true },
        { L"g4media", L"G4Media", L"https://www.g4media.ro/feed", L"ro", true, true },
        // Czech
        { L"ct24", L"\u010cT24", L"https://ct24.ceskatelevize.cz/rss/hlavni-zpravy", L"cs", true, true },
        { L"irozhlas", L"iROZHLAS", L"https://www.irozhlas.cz/rss/irozhlas", L"cs", true, true },
        { L"ctk", L"\u010cTK (\u010cesk\u00e9 noviny)", L"https://www.ceskenoviny.cz/sluzby/rss/zpravy.php", L"cs", true, true },

        // Technology portals (general news, own group per language, switched off by default).
        { L"heise", L"heise online", L"https://www.heise.de/rss/heise-atom.xml", L"de", true, true, true },
        { L"golem", L"Golem.de", L"https://rss.golem.de/rss.php?feed=RSS2.0", L"de", true, true, true },
        { L"computerbase", L"ComputerBase", L"https://www.computerbase.de/rss/news.xml", L"de", true, true, true },
        { L"t3n", L"t3n", L"https://t3n.de/rss.xml", L"de", true, true, true },
        { L"borncity", L"Borns IT- und Windows-Blog", L"https://borncity.com/blog/feed/", L"de", true, true, true },
        { L"arstechnica", L"Ars Technica", L"https://feeds.arstechnica.com/arstechnica/index", L"en", true, true, true },
        { L"theregister", L"The Register", L"https://www.theregister.com/headlines.atom", L"en", true, true, true },
        { L"bleepingcomputer", L"BleepingComputer", L"https://www.bleepingcomputer.com/feed/", L"en", true, true, true },
        { L"theverge", L"The Verge", L"https://www.theverge.com/rss/index.xml", L"en", true, true, true },
        { L"techcrunch", L"TechCrunch", L"https://techcrunch.com/feed/", L"en", true, true, true },
        { L"numerama", L"Numerama", L"https://www.numerama.com/feed/", L"fr", true, true, true },
        { L"01net", L"01net", L"https://www.01net.com/feed/", L"fr", true, true, true },
        { L"lemondeinformatique", L"Le Monde Informatique", L"https://www.lemondeinformatique.fr/rss.xml", L"fr", true, true, true },
        { L"clubic", L"Clubic", L"https://www.clubic.com/feed/rss", L"fr", true, true, true },
        { L"xataka", L"Xataka", L"https://www.xataka.com/feedburner.xml", L"es", true, true, true },
        { L"genbeta", L"Genbeta", L"https://www.genbeta.com/feedburner.xml", L"es", true, true, true },
        { L"muycomputer", L"MuyComputer", L"https://www.muycomputer.com/feed/", L"es", true, true, true },
        { L"hdblog", L"HDblog", L"https://www.hdblog.it/feed/", L"it", true, true, true },
        { L"tomshw", L"Tom's Hardware Italia", L"https://www.tomshw.it/feed", L"it", true, true, true },
        { L"dday", L"DDay.it", L"https://www.dday.it/rss", L"it", true, true, true },
        { L"olhardigital", L"Olhar Digital", L"https://olhardigital.com.br/feed/", L"pt", true, true, true },
        { L"pplware", L"Pplware", L"https://pplware.sapo.pt/feed/", L"pt", true, true, true },
        { L"canaltech", L"Canaltech", L"https://canaltech.com.br/rss/", L"pt", true, true, true },
        { L"techzine", L"Techzine", L"https://www.techzine.nl/feed/", L"nl", true, true, true },
        { L"securitynl", L"Security.NL", L"https://www.security.nl/rss/headlines.xml", L"nl", true, true, true },
        { L"computable", L"Computable", L"https://www.computable.nl/feed/", L"nl", true, true, true },
        { L"bright", L"Bright", L"https://www.bright.nl/feed/news.xml", L"nl", true, true, true },
        { L"chip-pl", L"Chip.pl", L"https://www.chip.pl/feed", L"pl", true, true, true },
        { L"antyweb", L"Antyweb", L"https://antyweb.pl/feed", L"pl", true, true, true },
        { L"niebezpiecznik", L"Niebezpiecznik", L"https://feeds.feedburner.com/niebezpiecznik/", L"pl", true, true, true },
        { L"gadget-ro", L"Gadget.ro", L"https://gadget.ro/feed/", L"ro", true, true, true },
        { L"go4it", L"Go4IT", L"https://www.go4it.ro/feed/", L"ro", true, true, true },
        { L"startup-ro", L"Start-up.ro", L"https://start-up.ro/feed/", L"ro", true, true, true },
        { L"zive", L"\u017div\u011b.cz", L"https://www.zive.cz/rss/sc-47/", L"cs", true, true, true },
        { L"lupa", L"Lupa.cz", L"https://www.lupa.cz/rss/clanky/", L"cs", true, true, true },
        { L"rootcz", L"Root.cz", L"https://www.root.cz/rss/clanky/", L"cs", true, true, true },
        { L"cnews", L"CNEWS.cz", L"https://www.cnews.cz/rss/clanky/", L"cs", true, true, true },
    };
    return feeds;
}

const wchar_t* const kDefaultCustomFeeds =
    L"# GoodNewsScreenSaver - own positive news feeds\r\n"
    L"#\r\n"
    L"# One feed per line:\r\n"
    L"#   Name | URL\r\n"
    L"#   Name | URL | language (e.g. de or en)\r\n"
    L"#\r\n"
    L"# The URL must point to an RSS or Atom feed (http or https). A local file or a file on a network share\r\n"
    L"# also works, e.g. for your own company news:  Company news | \\\\server\\share\\news.xml\r\n"
    L"# Lines starting with # are comments.\r\n"
    L"#\r\n"
    L"# Example (remove the # to activate):\r\n"
    L"# My favorite blog | https://example.org/feed/ | en\r\n";

const wchar_t* const kDefaultCustomNewsFeeds =
    L"# GoodNewsScreenSaver - own general news feeds\r\n"
    L"#\r\n"
    L"# One feed per line:\r\n"
    L"#   Name | URL\r\n"
    L"#   Name | URL | language (e.g. de or en)\r\n"
    L"#\r\n"
    L"# The URL must point to an RSS or Atom feed (http or https). A local file or a file on a network share\r\n"
    L"# also works. Lines starting with # are comments.\r\n"
    L"#\r\n"
    L"# Example (remove the # to activate):\r\n"
    L"# Local newspaper | https://example.org/news/rss | de\r\n";

std::vector<FeedSource> ParseCustomFeeds(const std::wstring& text, bool general, int* ignored)
{
    std::vector<FeedSource> list;
    std::set<std::wstring> ids;
    int bad = 0;
    for (const auto& line : SplitLines(text)) {
        if (line[0] == L'#') continue;
        std::vector<std::wstring> parts;
        size_t pos = 0;
        while (true) {
            size_t bar = line.find(L'|', pos);
            parts.push_back(Trim(line.substr(pos, bar == std::wstring::npos ? std::wstring::npos : bar - pos)));
            if (bar == std::wstring::npos) break;
            pos = bar + 1;
        }
        FeedSource f;
        f.builtIn = false;
        f.general = general;
        if (parts.size() == 1) {
            f.url = parts[0];
        } else {
            f.name = parts[0];
            f.url = parts[1];
            if (parts.size() > 2) f.lang = ToLower(parts[2]).substr(0, 5);
        }
        if (!IsWebUrl(f.url) && !IsLocalPath(f.url)) {
            ++bad;
            continue;
        }
        // The same address may be in both lists - the ids differ.
        f.id = Format(general ? L"customnews-%08x" : L"custom-%08x", Fnv1a(ToLower(f.url)));
        if (!ids.insert(f.id).second) continue;   // the same URL twice
        if (f.name.empty()) f.name = IsWebUrl(f.url) ? UrlHost(f.url) : f.url;
        list.push_back(f);
    }
    if (ignored) *ignored = bad;
    return list;
}

// ---------------------------------------------------------------------------------------------------------------
// Text helpers

std::wstring DecodeEntities(const std::wstring& s)
{
    if (s.find(L'&') == std::wstring::npos) return s;
    std::wstring out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != L'&') {
            out += s[i];
            continue;
        }
        size_t semi = s.find(L';', i + 1);
        if (semi == std::wstring::npos || semi - i > 12) {
            out += s[i];
            continue;
        }
        std::wstring name = s.substr(i + 1, semi - i - 1);
        bool done = false;
        if (name.size() > 1 && name[0] == L'#') {
            unsigned long cp = 0;
            wchar_t* end = nullptr;
            if (name[1] == L'x' || name[1] == L'X') cp = wcstoul(name.c_str() + 2, &end, 16);
            else cp = wcstoul(name.c_str() + 1, &end, 10);
            if (end && *end == 0) {
                AppendCodePoint(out, cp);
                done = true;
            }
        } else {
            for (const auto& e : kEntities) {
                if (name == e.name) {
                    out += e.ch;
                    done = true;
                    break;
                }
            }
        }
        if (done) i = semi;
        else out += s[i];
    }
    return out;
}

std::wstring CleanHtml(const std::wstring& html)
{
    std::wstring s = html;
    // Double escaped HTML ("&lt;p&gt;...") - decode once more.
    if (s.find(L'<') == std::wstring::npos && s.find(L"&lt;") != std::wstring::npos) s = DecodeEntities(s);

    std::wstring text;
    text.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != L'<') {
            text += s[i];
            continue;
        }
        if (s.compare(i, 4, L"<!--") == 0) {
            size_t e = s.find(L"-->", i + 4);
            i = e == std::wstring::npos ? s.size() : e + 2;
            continue;
        }
        size_t e = s.find(L'>', i + 1);
        if (e == std::wstring::npos) break;
        size_t n = i + 1;
        bool closing = n < e && s[n] == L'/';
        if (closing) ++n;
        std::wstring name;
        while (n < e && (std::iswalnum(s[n]))) name += static_cast<wchar_t>(std::towlower(s[n++]));
        if (!closing && (name == L"script" || name == L"style")) {
            size_t c = ToLower(s).find(L"</" + name, e);
            i = c == std::wstring::npos ? s.size() : s.find(L'>', c);
            if (i == std::wstring::npos) i = s.size();
            continue;
        }
        if (!IsInlineTag(name)) text += L' ';
        i = e;
    }
    text = DecodeEntities(text);

    // Collapse white space (incl. no-break and zero-width spaces).
    std::wstring out;
    out.reserve(text.size());
    bool space = false;
    for (wchar_t c : text) {
        bool ws = std::iswspace(c) || c == 0x00A0 || c == 0x200B || c == 0x202F || c == 0x2009 || c == 0xFEFF;
        if (c == 0x00AD) continue;   // soft hyphen
        if (ws) {
            space = true;
            continue;
        }
        if (space && !out.empty()) out += L' ';
        space = false;
        out += c;
    }
    ReplaceAll(out, L" ,", L",");
    ReplaceAll(out, L" .", L".");
    RemoveBoilerplate(out);
    return Trim(out);
}

std::wstring ShortenText(const std::wstring& s, size_t maxChars)
{
    if (s.size() <= maxChars) return s;
    size_t cut = s.rfind(L' ', maxChars);
    if (cut == std::wstring::npos || cut < maxChars * 6 / 10) cut = maxChars;
    std::wstring r = s.substr(0, cut);
    while (!r.empty() && (std::iswspace(r.back()) || wcschr(L",;:-\u2013\u2014(", r.back()))) r.pop_back();
    return r + L"\u2026";
}

long long ParseFeedDate(const std::wstring& in)
{
    std::wstring s = Trim(in);
    if (s.size() < 8) return 0;
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, se = 0;
    long tz = 0;   // seconds east of UTC

    if (std::iswdigit(s[0]) && s.size() >= 10 && s[4] == L'-') {
        // ISO 8601: 2026-12-16T14:09:38+01:00 / 2026-12-16T14:09:38.123Z / 2026-12-16
        if (swscanf_s(s.c_str(), L"%4d-%2d-%2d", &y, &mo, &d) != 3) return 0;
        size_t p = 10;
        if (p < s.size() && (s[p] == L'T' || s[p] == L't' || s[p] == L' ')) {
            swscanf_s(s.c_str() + p + 1, L"%2d:%2d:%2d", &h, &mi, &se);
            p = s.find_first_of(L"Zz+-", p + 1);
            if (p != std::wstring::npos && (s[p] == L'+' || s[p] == L'-')) {
                int th = 0, tm = 0;
                std::wstring z = s.substr(p + 1);
                z.erase(std::remove(z.begin(), z.end(), L':'), z.end());
                if (z.size() >= 2) th = _wtoi(z.substr(0, 2).c_str());
                if (z.size() >= 4) tm = _wtoi(z.substr(2, 2).c_str());
                tz = (th * 3600 + tm * 60) * (s[p] == L'-' ? -1 : 1);
            }
        }
    } else {
        // RFC 822: "Wed, 16 Dec 2026 14:09:38 +0000" (day name optional)
        size_t comma = s.find(L',');
        if (comma != std::wstring::npos && comma < 12) s = Trim(s.substr(comma + 1));
        wchar_t mon[16] = {}, zone[16] = {};
        int n = swscanf_s(s.c_str(), L"%d %15ls %d %d:%d:%d %15ls", &d, mon, static_cast<unsigned>(_countof(mon)), &y,
                          &h, &mi, &se, zone, static_cast<unsigned>(_countof(zone)));
        if (n < 3) return 0;
        if (n == 5) {   // no seconds: "16 Dec 2026 14:09 +0000"
            se = 0;
            swscanf_s(s.c_str(), L"%*d %*ls %*d %*d:%*d %15ls", zone, static_cast<unsigned>(_countof(zone)));
        }
        // Month names: English (RFC 822) and the abbreviations some feeds use in their own language
        // (de, fr, es, it, pt, nl, pl, ro). "juin"/"juil" need four letters.
        static const wchar_t* const kMonths[12] = {
            L"jan|gen|ene|sty|ian",           L"feb|f\u00e9v|fev|lut",           L"mar|m\u00e4r|mrz|maa",
            L"apr|avr|abr|kwi",               L"may|mai|mag|mei|maj",            L"jun|juin|giu|iun|cze",
            L"jul|juil|lug|iul|lip",          L"aug|ao\u00fb|aou|ago|sie",       L"sep|set|wrz",
            L"oct|okt|ott|out|pa\u017a",      L"nov|noi|lis",                    L"dec|dez|d\u00e9c|dic|gru",
        };
        std::wstring m = ToLower(mon);
        while (!m.empty() && m.back() == L'.') m.pop_back();
        size_t best = 0;
        for (int i = 0; i < 12; ++i) {
            std::wstring names = kMonths[i];
            for (size_t pos = 0; pos <= names.size();) {
                size_t bar = names.find(L'|', pos);
                if (bar == std::wstring::npos) bar = names.size();
                std::wstring name = names.substr(pos, bar - pos);
                pos = bar + 1;
                if (name.size() <= best || m.compare(0, name.size(), name) != 0) continue;
                best = name.size();   // longest match wins ("juil" before "jul...")
                mo = i + 1;
            }
        }
        if (m.size() >= 3 && m.compare(0, 3, L"jui") == 0 && best < 4) mo = 0;   // "jui" alone is ambiguous
        if (!mo) return 0;
        if (y < 100) y += 2000;
        std::wstring z = zone;
        if (!z.empty() && (z[0] == L'+' || z[0] == L'-') && z.size() >= 5) {
            int th = _wtoi(z.substr(1, 2).c_str()), tm = _wtoi(z.substr(3, 2).c_str());
            tz = (th * 3600 + tm * 60) * (z[0] == L'-' ? -1 : 1);
        } else {
            struct Zone { const wchar_t* name; int hours; };
            static const Zone kZones[] = { { L"EST", -5 }, { L"EDT", -4 }, { L"CST", -6 }, { L"CDT", -5 },
                                           { L"MST", -7 }, { L"MDT", -6 }, { L"PST", -8 }, { L"PDT", -7 },
                                           { L"CET", 1 },  { L"CEST", 2 }, { L"MEZ", 1 },  { L"MESZ", 2 },
                                           { L"BST", 1 } };
            for (const auto& zz : kZones)
                if (_wcsicmp(z.c_str(), zz.name) == 0) tz = zz.hours * 3600;
        }
    }
    if (y < 1990 || y > 2200 || mo < 1 || mo > 12 || d < 1 || d > 31 || h < 0 || h > 23 || mi < 0 || mi > 59 ||
        se < 0 || se > 60)
        return 0;
    return DaysFromCivil(y, static_cast<unsigned>(mo), static_cast<unsigned>(d)) * 86400LL + h * 3600LL + mi * 60LL +
           se - tz;
}

// ---------------------------------------------------------------------------------------------------------------
// RSS / Atom parser

namespace {

struct RawItem {
    std::wstring title, link, atomLink, guid, id, description, summary, encoded, content, date;
    bool guidPermaLink = true;
};

std::wstring GetAttribute(IXmlReader* r, const wchar_t* name)
{
    std::wstring value;
    if (r->MoveToAttributeByName(name, nullptr) == S_OK) {
        const wchar_t* v = nullptr;
        if (SUCCEEDED(r->GetValue(&v, nullptr)) && v) value = v;
    }
    r->MoveToElement();
    return value;
}

NewsItem FinishItem(const RawItem& raw)
{
    NewsItem it;
    it.title = ShortenText(CleanHtml(raw.title), 300);
    std::wstring link = Trim(raw.link);
    if (!IsWebUrl(link)) link = Trim(raw.atomLink);
    if (!IsWebUrl(link) && raw.guidPermaLink) link = Trim(raw.guid);
    if (!IsWebUrl(link)) link = Trim(raw.id);
    it.link = IsWebUrl(link) ? link : std::wstring();

    const std::wstring* teaser = &raw.description;
    if (Trim(*teaser).empty()) teaser = &raw.summary;
    if (Trim(*teaser).empty()) teaser = &raw.encoded;
    if (Trim(*teaser).empty()) teaser = &raw.content;
    std::wstring t = CleanHtml(*teaser);
    // Some feeds repeat the headline at the start of the description.
    if (!it.title.empty() && t.size() >= it.title.size() && t.compare(0, it.title.size(), it.title) == 0)
        t = Trim(t.substr(it.title.size()));
    while (!t.empty() && wcschr(L".:-\u2013\u2014|", t[0])) t = Trim(t.substr(1));
    it.teaser = ShortenText(t, kMaxTeaserChars);
    it.published = ParseFeedDate(raw.date);
    return it;
}

}  // namespace

namespace {

// XmlLite only knows a few encodings on its own. Feeds in other common 8-bit encodings are converted to UTF-8
// first (and the XML declaration is changed accordingly).
std::string NormalizeEncoding(const std::string& data)
{
    if (data.size() >= 2 && ((unsigned char)data[0] == 0xFF || (unsigned char)data[0] == 0xFE)) return data;   // UTF-16
    size_t start = (data.size() >= 3 && (unsigned char)data[0] == 0xEF) ? 3 : 0;
    if (data.compare(start, 5, "<?xml") != 0) return data;
    size_t end = data.find("?>", start);
    if (end == std::string::npos || end > 400) return data;
    std::string decl = data.substr(start, end - start);
    std::string lower = decl;
    for (auto& ch : lower) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    size_t e = lower.find("encoding");
    if (e == std::string::npos) return data;
    size_t q = lower.find_first_of("\"'", e);
    if (q == std::string::npos) return data;
    size_t q2 = lower.find(lower[q], q + 1);
    if (q2 == std::string::npos) return data;
    std::string enc = lower.substr(q + 1, q2 - q - 1);
    struct Cp { const char* name; UINT cp; };
    static const Cp kCodePages[] = {
        { "iso-8859-1", 1252 },  { "latin1", 1252 },        { "latin-1", 1252 },     { "us-ascii", 1252 },
        { "windows-1252", 1252 }, { "cp1252", 1252 },        { "iso-8859-15", 28605 }, { "iso-8859-2", 28592 },
        { "windows-1250", 1250 }, { "windows-1251", 1251 },  { "koi8-r", 20866 },     { "iso-8859-7", 28597 },
        { "windows-1253", 1253 }, { "iso-8859-9", 28599 },   { "windows-1254", 1254 },
    };
    UINT cp = 0;
    for (const auto& c : kCodePages)
        if (enc == c.name) cp = c.cp;
    if (!cp) return data;
    std::string body = data.substr(end + 2);
    int n = MultiByteToWideChar(cp, 0, body.data(), static_cast<int>(body.size()), nullptr, 0);
    std::wstring w(n, L'\0');
    if (n) MultiByteToWideChar(cp, 0, body.data(), static_cast<int>(body.size()), &w[0], n);
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>" + WideToUtf8(w);
}

}  // namespace

bool ParseFeedXml(const std::string& rawData, ParsedFeed& out, std::wstring* error)
{
    // Some servers (often WordPress plugins) send blank lines before "<?xml"; XmlLite rejects that.
    std::string trimmed;
    const std::string* src = &rawData;
    size_t bom = (rawData.size() >= 3 && (unsigned char)rawData[0] == 0xEF && (unsigned char)rawData[1] == 0xBB &&
                  (unsigned char)rawData[2] == 0xBF) ? 3 : 0;
    size_t first = bom;
    while (first < rawData.size() && (rawData[first] == ' ' || rawData[first] == '\t' || rawData[first] == '\r' ||
                                      rawData[first] == '\n'))
        ++first;
    if (first > bom && first < rawData.size() && rawData[first] == '<') {
        trimmed = rawData.substr(0, bom) + rawData.substr(first);
        src = &trimmed;
    }
    std::string data = NormalizeEncoding(*src);
    out = ParsedFeed();
    auto fail = [&](const wchar_t* why) {
        if (error) *error = why;
        return false;
    };
    if (data.empty()) return fail(L"empty response");

    IStream* stream = SHCreateMemStream(reinterpret_cast<const BYTE*>(data.data()), static_cast<UINT>(data.size()));
    if (!stream) return fail(L"out of memory");
    IXmlReader* r = nullptr;
    if (FAILED(CreateXmlReader(__uuidof(IXmlReader), reinterpret_cast<void**>(&r), nullptr))) {
        stream->Release();
        return fail(L"XmlLite not available");
    }
    r->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Parse);   // old RSS 0.91 feeds have a DOCTYPE
    r->SetProperty(XmlReaderProperty_MaxEntityExpansion, 10000);           // no "billion laughs"
    r->SetInput(stream);

    std::vector<std::wstring> stack;
    bool rootChecked = false, isFeed = false, inItem = false;
    size_t itemDepth = 0, captureDepth = 0;
    std::wstring* capture = nullptr;
    bool captureChannelTitle = false;
    RawItem raw;
    XmlNodeType type;
    HRESULT hr = S_OK;
    while ((hr = r->Read(&type)) == S_OK) {
        if (type == XmlNodeType_Element) {
            const wchar_t* ln = nullptr;
            r->GetLocalName(&ln, nullptr);
            std::wstring name = ln ? ln : L"";
            bool empty = r->IsEmptyElement() != FALSE;
            if (!rootChecked) {
                rootChecked = true;
                std::wstring lower = ToLower(name);
                isFeed = lower == L"rss" || lower == L"rdf" || lower == L"feed";
                if (!isFeed) break;
            }
            std::wstring parent = stack.empty() ? L"" : stack.back();
            if (!inItem && (name == L"item" || name == L"entry") && !empty) {
                inItem = true;
                itemDepth = stack.size() + 1;
                raw = RawItem();
            } else if (inItem && !capture && stack.size() == itemDepth) {
                // direct child of an item
                if (name == L"title") capture = &raw.title;
                else if (name == L"link") {
                    std::wstring href = GetAttribute(r, L"href"), rel = GetAttribute(r, L"rel");
                    if (!href.empty()) {
                        if ((rel.empty() || rel == L"alternate") && raw.atomLink.empty()) raw.atomLink = href;
                    } else {
                        capture = &raw.link;
                    }
                } else if (name == L"guid") {
                    raw.guidPermaLink = _wcsicmp(GetAttribute(r, L"isPermaLink").c_str(), L"false") != 0;
                    capture = &raw.guid;
                } else if (name == L"id") capture = &raw.id;
                else if (name == L"description") capture = &raw.description;
                else if (name == L"summary") capture = &raw.summary;
                else if (name == L"encoded") capture = &raw.encoded;
                else if (name == L"content") capture = &raw.content;
                else if (name == L"pubDate" || name == L"published" || name == L"issued" ||
                         (name == L"date" && raw.date.empty()) || (name == L"updated" && raw.date.empty()))
                    capture = &raw.date;
                if (capture) {
                    if (capture == &raw.date) raw.date.clear();
                    captureDepth = stack.size() + 1;
                    if (empty) capture = nullptr;
                }
            } else if (!inItem && !capture && name == L"title" && out.title.empty() &&
                       (parent == L"channel" || parent == L"feed")) {
                captureChannelTitle = !empty;
                if (captureChannelTitle) {
                    capture = &out.title;
                    captureDepth = stack.size() + 1;
                }
            }
            if (!empty) stack.push_back(name);
        } else if (type == XmlNodeType_EndElement) {
            if (capture && stack.size() == captureDepth) {
                capture = nullptr;
                captureChannelTitle = false;
            }
            if (!stack.empty()) stack.pop_back();
            if (inItem && stack.size() + 1 == itemDepth) {
                inItem = false;
                if (out.items.size() < kMaxItemsPerFeed * 2) out.items.push_back(FinishItem(raw));
            }
        } else if (type == XmlNodeType_Text || type == XmlNodeType_CDATA || type == XmlNodeType_Whitespace) {
            if (capture) {
                const wchar_t* v = nullptr;
                UINT len = 0;
                if (SUCCEEDED(r->GetValue(&v, &len)) && v && capture->size() < 200000) capture->append(v, len);
            }
        }
    }
    r->Release();
    stream->Release();
    out.title = CleanHtml(out.title);
    if (!rootChecked) return fail(L"not XML");
    if (!isFeed) return fail(L"not a news feed");
    if (FAILED(hr) && out.items.empty()) return fail(L"invalid XML");
    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// Cache and health record

namespace {

std::wstring CacheBase(const FeedSource& feed)
{
    std::wstring safe;
    for (wchar_t c : feed.id) safe += (std::iswalnum(c) || c == L'-' || c == L'_') ? c : L'_';
    return CacheDir() + L"\\" + safe;
}

struct Meta {
    FeedHealth health;
    std::wstring url, etag, lastModified;
};

Meta LoadMeta(const FeedSource& feed)
{
    Meta m;
    std::wstring text;
    if (!ReadTextFile(CacheBase(feed) + L".meta", text)) return m;
    std::map<std::wstring, std::wstring> kv;
    for (const auto& line : SplitLines(text)) {
        size_t eq = line.find(L'=');
        if (eq != std::wstring::npos) kv[line.substr(0, eq)] = line.substr(eq + 1);
    }
    m.url = kv[L"url"];
    if (m.url != feed.url) return Meta();   // the feed address changed: start from scratch
    m.etag = kv[L"etag"];
    m.lastModified = kv[L"lastmod"];
    FeedHealth& h = m.health;
    h.lastAttempt = _wtoi64(kv[L"attempt"].c_str());
    h.lastSuccess = _wtoi64(kv[L"success"].c_str());
    h.failures = _wtoi(kv[L"failures"].c_str());
    h.lastError = kv[L"error"];
    h.invalid = kv[L"invalid"] == L"1";
    h.newest = _wtoi64(kv[L"newest"].c_str());
    h.items = _wtoi(kv[L"items"].c_str());
    h.linked = _wtoi(kv[L"linked"].c_str());
    h.movedTo = kv[L"moved"];
    return m;
}

void SaveMeta(const FeedSource& feed, const Meta& m)
{
    const FeedHealth& h = m.health;
    std::wstring text;
    text += L"url=" + feed.url + L"\n";
    text += L"etag=" + m.etag + L"\n";
    text += L"lastmod=" + m.lastModified + L"\n";
    text += Format(L"attempt=%lld\nsuccess=%lld\nfailures=%d\n", h.lastAttempt, h.lastSuccess, h.failures);
    text += L"error=" + h.lastError + L"\n";
    text += Format(L"invalid=%d\nnewest=%lld\nitems=%d\nlinked=%d\n", h.invalid ? 1 : 0, h.newest, h.items, h.linked);
    text += L"moved=" + h.movedTo + L"\n";
    WriteTextFile(CacheBase(feed) + L".meta", text);
}

void UpdateStats(const ParsedFeed& parsed, FeedHealth& h)
{
    h.items = static_cast<int>(parsed.items.size());
    h.linked = 0;
    h.newest = 0;
    for (const auto& it : parsed.items) {
        if (!it.link.empty()) ++h.linked;
        h.newest = std::max(h.newest, it.published);
    }
}

// Drops items without headline or web link, duplicates and impossible dates; sets the source name.
void PrepareItems(const FeedSource& feed, ParsedFeed& parsed)
{
    std::wstring source = feed.name;
    if (!feed.builtIn && !parsed.title.empty() && (feed.name.empty() || feed.name == UrlHost(feed.url)))
        source = parsed.title;
    long long now = UnixNow();
    std::set<std::wstring> seen;
    std::vector<NewsItem> items;
    for (auto& it : parsed.items) {
        if (it.title.empty() || it.link.empty()) continue;
        if (!seen.insert(it.Key()).second) continue;
        if (it.published > now + 2 * 86400) it.published = 0;   // date in the future: unknown
        it.source = ShortenText(source, 60);
        it.feedId = feed.id;
        items.push_back(it);
        if (items.size() >= kMaxItemsPerFeed) break;
    }
    parsed.items.swap(items);
}

// ---------------------------------------------------------------------------------------------------------------
// HTTP

struct HttpResult {
    DWORD status = 0;
    std::string body;
    std::wstring etag, lastModified, finalUrl, error;
};

std::wstring QueryHeader(HINTERNET req, DWORD info)
{
    DWORD size = 0;
    WinHttpQueryHeaders(req, info, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &size, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || size == 0) return std::wstring();
    std::wstring v(size / sizeof(wchar_t) + 1, L'\0');
    if (!WinHttpQueryHeaders(req, info, WINHTTP_HEADER_NAME_BY_INDEX, &v[0], &size, WINHTTP_NO_HEADER_INDEX))
        return std::wstring();
    v.resize(wcslen(v.c_str()));
    return v;
}

std::wstring WinHttpErrorText(DWORD e)
{
    switch (e) {
    case ERROR_WINHTTP_TIMEOUT: return L"timeout";
    case ERROR_WINHTTP_NAME_NOT_RESOLVED: return L"server not found";
    case ERROR_WINHTTP_CANNOT_CONNECT: return L"cannot connect";
    case ERROR_WINHTTP_CONNECTION_ERROR: return L"connection aborted";
    case ERROR_WINHTTP_SECURE_FAILURE: return L"certificate/TLS error";
    case ERROR_WINHTTP_REDIRECT_FAILED: return L"redirect failed";
    case ERROR_WINHTTP_INVALID_URL: return L"invalid address";
    case ERROR_WINHTTP_UNRECOGNIZED_SCHEME: return L"invalid address";
    case ERROR_WINHTTP_OPERATION_CANCELLED: return L"cancelled";
    default: return Format(L"network error %lu", e);
    }
}

std::wstring HttpStatusText(DWORD status)
{
    switch (status) {
    case 401: return L"HTTP 401 (login required)";
    case 403: return L"HTTP 403 (access denied)";
    case 404: return L"HTTP 404 (not found)";
    case 410: return L"HTTP 410 (removed)";
    case 429: return L"HTTP 429 (too many requests)";
    default: return status >= 500 ? Format(L"HTTP %lu (server error)", status) : Format(L"HTTP %lu", status);
    }
}

HINTERNET OpenSession()
{
    std::wstring ua = UserAgent();
    HINTERNET s = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) {
        // Windows 7 / 8: use the proxy configured in the Internet options, if any.
        WINHTTP_CURRENT_USER_IE_PROXY_CONFIG ie{};
        if (WinHttpGetIEProxyConfigForCurrentUser(&ie) && ie.lpszProxy && *ie.lpszProxy)
            s = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_NAMED_PROXY, ie.lpszProxy,
                            ie.lpszProxyBypass ? ie.lpszProxyBypass : WINHTTP_NO_PROXY_BYPASS, 0);
        if (ie.lpszProxy) GlobalFree(ie.lpszProxy);
        if (ie.lpszProxyBypass) GlobalFree(ie.lpszProxyBypass);
        if (ie.lpszAutoConfigUrl) GlobalFree(ie.lpszAutoConfigUrl);
        if (!s)
            s = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                            WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!s) return nullptr;
    WinHttpSetTimeouts(s, 10000, 10000, 15000, 20000);
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    if (!WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols))) {
        protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols, sizeof(protocols));
    }
    DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(s, WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof(decompress));   // Windows 8.1+
    return s;
}

bool HttpGet(const std::wstring& url, const std::wstring& etag, const std::wstring& lastModified, HttpResult& res,
             const volatile LONG* cancel)
{
    res = HttpResult();
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) {
        res.error = L"invalid address";
        return false;
    }
    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.lpszExtraInfo) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    if (path.empty()) path = L"/";

    HINTERNET session = OpenSession(), conn = nullptr, req = nullptr;
    bool ok = false;
    do {
        if (!session) break;
        conn = WinHttpConnect(session, host.c_str(), uc.nPort, 0);
        if (!conn) break;
        DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
        req = WinHttpOpenRequest(conn, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                 flags);
        if (!req) break;
        std::wstring headers =
            L"Accept: application/rss+xml, application/atom+xml, application/xml;q=0.9, text/xml;q=0.9, */*;q=0.5\r\n";
        if (!etag.empty()) headers += L"If-None-Match: " + etag + L"\r\n";
        if (!lastModified.empty()) headers += L"If-Modified-Since: " + lastModified + L"\r\n";
        if (!WinHttpSendRequest(req, headers.c_str(), static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) break;
        if (!WinHttpReceiveResponse(req, nullptr)) break;
        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX);
        res.status = status;
        res.etag = QueryHeader(req, WINHTTP_QUERY_ETAG);
        res.lastModified = QueryHeader(req, WINHTTP_QUERY_LAST_MODIFIED);
        DWORD urlLen = 0;
        WinHttpQueryOption(req, WINHTTP_OPTION_URL, nullptr, &urlLen);
        if (urlLen) {
            std::wstring u(urlLen / sizeof(wchar_t) + 1, L'\0');
            if (WinHttpQueryOption(req, WINHTTP_OPTION_URL, &u[0], &urlLen)) res.finalUrl = u.c_str();
        }
        if (status == 200) {
            bool tooBig = false;
            for (;;) {
                if (IsCancelled(cancel)) {
                    SetLastError(ERROR_WINHTTP_OPERATION_CANCELLED);
                    break;
                }
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail)) break;
                if (avail == 0) {
                    ok = true;
                    break;
                }
                if (res.body.size() + avail > kMaxFeedSize) {
                    tooBig = true;
                    break;
                }
                size_t old = res.body.size();
                res.body.resize(old + avail);
                DWORD read = 0;
                if (!WinHttpReadData(req, &res.body[old], avail, &read)) break;
                res.body.resize(old + read);
            }
            if (tooBig) {
                res.error = L"response too large";
                ok = false;
                SetLastError(0);
            }
        } else {
            ok = true;
        }
    } while (false);
    if (!ok && res.error.empty()) res.error = WinHttpErrorText(GetLastError());
    if (req) WinHttpCloseHandle(req);
    if (conn) WinHttpCloseHandle(conn);
    if (session) WinHttpCloseHandle(session);
    return ok;
}

}  // namespace

bool LoadCachedFeed(const FeedSource& feed, ParsedFeed& out)
{
    out = ParsedFeed();
    std::string data;
    if (!ReadBinaryFile(CacheBase(feed) + L".xml", data, kMaxFeedSize)) return false;
    if (LoadMeta(feed).url.empty()) return false;   // belongs to an older address of this feed
    if (!ParseFeedXml(data, out)) return false;
    PrepareItems(feed, out);
    return true;
}

FetchResult RefreshFeed(const FeedSource& feed, long long refreshSeconds, bool force, const volatile LONG* cancel)
{
    FetchResult result;
    Meta meta = LoadMeta(feed);
    FeedHealth& h = meta.health;
    long long now = UnixNow();
    std::wstring localPath;
    bool local = IsLocalPath(feed.url, &localPath);
    if (!force && !local && now < NextAttemptTime(h, refreshSeconds)) {
        result.status = FETCH_SKIPPED;
        return result;
    }
    h.lastAttempt = now;

    std::wstring cacheFile = CacheBase(feed) + L".xml";
    bool haveCache = GetFileAttributesW(cacheFile.c_str()) != INVALID_FILE_ATTRIBUTES && !meta.url.empty();
    std::string body;
    std::wstring error, finalUrl;
    bool notModified = false;

    if (local) {
        if (!ReadBinaryFile(localPath, body, kMaxFeedSize)) error = L"file not found";
    } else {
        HttpResult res;
        if (!HttpGet(feed.url, haveCache ? meta.etag : L"", haveCache ? meta.lastModified : L"", res, cancel)) {
            error = res.error;
        } else if (res.status == 304 && haveCache) {
            notModified = true;
        } else if (res.status != 200) {
            error = HttpStatusText(res.status);
        } else {
            body.swap(res.body);
            meta.etag = res.etag;
            meta.lastModified = res.lastModified;
            finalUrl = res.finalUrl;
        }
    }
    if (IsCancelled(cancel)) {
        result.error = L"cancelled";
        return result;   // not recorded: the screen saver was closed during the download
    }

    if (!error.empty()) {
        ++h.failures;
        h.lastError = error;
        result.error = error;
    } else if (notModified) {
        h.failures = 0;
        h.lastError.clear();
        h.lastSuccess = now;
        result.status = FETCH_NOT_MODIFIED;
    } else {
        ParsedFeed parsed;
        std::wstring why;
        if (!ParseFeedXml(body, parsed, &why)) {
            // Reachable, but not a feed (any more): e.g. a parked domain or an HTML error page. The old cached copy
            // is kept but not shown.
            h.invalid = true;
            ++h.failures;
            h.lastError = why;
            meta.etag.clear();
            meta.lastModified.clear();
            result.error = why;
        } else {
            PrepareItems(feed, parsed);
            h.invalid = false;
            h.failures = 0;
            h.lastError.clear();
            h.lastSuccess = now;
            UpdateStats(parsed, h);
            h.movedTo.clear();
            if (!finalUrl.empty() && UrlHost(finalUrl) != UrlHost(feed.url)) h.movedTo = UrlHost(finalUrl);
            WriteBinaryFile(cacheFile, body);
            result.status = FETCH_OK;
        }
    }
    meta.url = feed.url;
    SaveMeta(feed, meta);
    return result;
}

// ---------------------------------------------------------------------------------------------------------------
// News archive: <cache>\<feed>.items, UTF-8, one item per line:
//   firstSeen <TAB> published <TAB> link <TAB> title <TAB> teaser

const size_t kMaxArchivePerFeed = 300;

namespace {

std::wstring ArchiveField(const std::wstring& s)
{
    std::wstring r = s;
    for (auto& c : r)
        if (c == L'\t' || c == L'\r' || c == L'\n') c = L' ';
    return r;
}

std::vector<NewsItem> LoadArchive(const FeedSource& feed)
{
    std::vector<NewsItem> list;
    std::string data;
    if (!ReadBinaryFile(CacheBase(feed) + L".items", data, 16 * 1024 * 1024)) return list;
    for (const auto& line : SplitLines(Utf8ToWide(data.data(), data.size()))) {
        // SplitLines trims the line, so an empty teaser also loses its tab.
        std::vector<std::wstring> f;
        for (size_t pos = 0;;) {
            size_t tab = f.size() < 4 ? line.find(L'\t', pos) : std::wstring::npos;
            f.push_back(line.substr(pos, tab == std::wstring::npos ? std::wstring::npos : tab - pos));
            if (tab == std::wstring::npos) break;
            pos = tab + 1;
        }
        if (f.size() < 4) continue;
        NewsItem it;
        it.firstSeen = _wtoi64(f[0].c_str());
        it.published = _wtoi64(f[1].c_str());
        it.link = f[2];
        it.title = f[3];
        if (f.size() > 4) it.teaser = f[4];
        if (it.title.empty() || !IsWebUrl(it.link)) continue;
        list.push_back(it);
    }
    return list;
}

}  // namespace

void UpdateArchive(const FeedSource& feed, std::vector<NewsItem>& items, int maxAgeDays)
{
    long long now = UnixNow();
    long long cutoff = now - std::max(1, maxAgeDays) * 86400LL;
    std::vector<NewsItem> merged;
    std::map<std::wstring, size_t> index;
    // Current items first: their texts and dates are the most recent ones.
    for (auto it : items) {
        if (index.count(it.Key())) continue;
        index[it.Key()] = merged.size();
        merged.push_back(it);
    }
    bool changed = false;
    std::vector<NewsItem> archive = LoadArchive(feed);
    for (const auto& old : archive) {
        auto found = index.find(old.Key());
        if (found != index.end()) {
            merged[found->second].firstSeen = old.firstSeen;   // keep the time it was seen first
            continue;
        }
        NewsItem it = old;
        it.source = items.empty() ? feed.name : items.front().source;
        it.feedId = feed.id;
        it.general = feed.general;
        index[it.Key()] = merged.size();
        merged.push_back(it);
    }
    for (auto& it : merged)
        if (!it.firstSeen) {
            it.firstSeen = now;
            changed = true;
        }
    // Drop news that are too old, keep the newest ones.
    size_t before = merged.size();
    merged.erase(std::remove_if(merged.begin(), merged.end(),
                                [&](const NewsItem& it) { return it.Age() < cutoff; }),
                 merged.end());
    std::stable_sort(merged.begin(), merged.end(),
                     [](const NewsItem& a, const NewsItem& b) { return a.Age() > b.Age(); });
    if (merged.size() > kMaxArchivePerFeed) merged.resize(kMaxArchivePerFeed);
    changed = changed || merged.size() != before || merged.size() != archive.size();
    if (changed) {
        std::wstring text;
        for (const auto& it : merged)
            text += Format(L"%lld\t%lld\t", it.firstSeen, it.published) + ArchiveField(it.link) + L"\t" +
                    ArchiveField(it.title) + L"\t" + ArchiveField(it.teaser) + L"\n";
        WriteBinaryFile(CacheBase(feed) + L".items", WideToUtf8(text));
    }
    items.swap(merged);
}

void ClearFeedCache()
{
    std::wstring dir = CacheDir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((dir + L"\\" + fd.cFileName).c_str());
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

// ---------------------------------------------------------------------------------------------------------------
// Health check

FeedHealth LoadFeedHealth(const FeedSource& feed)
{
    return LoadMeta(feed).health;
}

FeedState EvaluateFeed(const FeedHealth& h, long long now, int maxAgeDays)
{
    if (h.lastAttempt == 0 && h.lastSuccess == 0) return FEED_UNKNOWN;
    if (h.invalid) return FEED_INVALID;
    if (h.lastSuccess == 0) return h.failures >= 3 ? FEED_UNAVAILABLE : FEED_FAILING;
    if (now - h.lastSuccess > kCacheMaxAgeDays * 86400LL) return FEED_UNAVAILABLE;
    if (h.items == 0 || h.linked == 0) return FEED_EMPTY;
    if (h.newest > 0 && now - h.newest > maxAgeDays * 86400LL) return FEED_INACTIVE;
    if (h.failures > 0) return FEED_FAILING;
    return FEED_OK;
}

bool IsFeedUsable(FeedState s)
{
    return s == FEED_OK || s == FEED_FAILING || s == FEED_UNKNOWN;
}

long long NextAttemptTime(const FeedHealth& h, long long refreshSeconds)
{
    if (h.lastAttempt == 0) return 0;
    long long pause = std::max(600LL, refreshSeconds);
    if (h.failures > 0) {
        // 1x, 2x, 4x, ... the update interval, at most once a day
        for (int i = 1; i < h.failures && pause < kMaxRetryPauseHours * 3600LL; ++i) pause *= 2;
        pause = std::min(pause, kMaxRetryPauseHours * 3600LL);
    }
    return h.lastAttempt + pause;
}

std::map<std::wstring, std::wstring> LoadFeedNotices(bool allowDownload, const volatile LONG* cancel)
{
    FeedSource src;
    src.id = L"_notices";
    src.url = kNoticesUrl;
    std::wstring file = CacheBase(src) + L".txt";
    if (allowDownload) {
        Meta meta = LoadMeta(src);
        long long now = UnixNow();
        if (now - meta.health.lastAttempt > 86400) {
            HttpResult res;
            meta.health.lastAttempt = now;
            if (HttpGet(src.url, L"", L"", res, cancel) && !IsCancelled(cancel)) {
                if (res.status == 200 && res.body.size() < 256 * 1024) WriteBinaryFile(file, res.body);
                else if (res.status == 404) WriteBinaryFile(file, std::string());   // no list (yet): nothing withdrawn
            }
            meta.url = src.url;
            if (!IsCancelled(cancel)) SaveMeta(src, meta);
        }
    }
    std::map<std::wstring, std::wstring> notices;
    std::wstring text;
    if (!ReadTextFile(file, text)) return notices;
    for (const auto& line : SplitLines(text)) {
        if (line[0] == L'#') continue;
        size_t a = line.find(L'|');
        if (a == std::wstring::npos) continue;
        size_t b = line.find(L'|', a + 1);
        std::wstring key = ToLower(Trim(line.substr(0, a)));
        std::wstring action = ToLower(Trim(line.substr(a + 1, b == std::wstring::npos ? std::wstring::npos : b - a - 1)));
        std::wstring reason = b == std::wstring::npos ? L"" : Trim(line.substr(b + 1));
        // The list can only switch feeds off - it never adds addresses or content.
        if (!key.empty() && action == L"disable") notices[key] = reason;
    }
    return notices;
}

bool IsWithdrawn(const FeedSource& feed, const std::map<std::wstring, std::wstring>& notices, std::wstring* reason)
{
    auto it = notices.find(ToLower(feed.id));
    if (it == notices.end() && IsWebUrl(feed.url)) it = notices.find(UrlHost(feed.url));
    if (it == notices.end()) return false;
    if (reason) *reason = it->second;
    return true;
}
