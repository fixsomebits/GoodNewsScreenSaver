# FixSomeBits GoodNewsScreenSaver

A Windows screen saver for news - a "good" one: it shows **current positive news** - solutions-oriented, positive
stories from hand-picked news sources - with headline, short teaser, source, date and a QR code that leads to the
full article. If you like, it mixes in **general news** (news agencies, public broadcasters, technology portals) at a
ratio you choose.

![GoodNewsScreenSaver with buttons (interactive mode)](docs/screenshots/saver_sunrise_interactive.png)

*All screenshots show sample texts. In the screen saver, the news come from the feeds you selected.*

| | |
|---|---|
| ![Paper theme](docs/screenshots/saver_paper.png) | ![Night theme](docs/screenshots/saver_night.png) |
| *Theme "Paper (light)"* | *Theme "Night"* |

Settings (the dialog follows the Windows display language, or choose one of 14 languages):

![Settings dialog](docs/screenshots/settings.png)

## Features

- Current positive news from curated RSS/Atom feeds - headline, teaser, source and date ("today", "yesterday", ...)
- **QR code** with the link to the article: scan it with your phone and read on
- **25 positive news sources and 74 general news sources (37 of them technology portals) in 10 languages**, in two separate lists grouped by language -
  switch a whole language or single sources on and off
- **Mix of positive and general news** adjustable in steps of 5 % (default 75 % positive news, 25 % general news; 100 %
  shows only positive news). When both are mixed, every item is marked "Positive news" or "News"
- **Own feeds** for both lists: add any RSS or Atom feed as positive news or as general news (e.g. your company news on a
  network share, your local newspaper) - they take part in the mix like the built-in sources
- **Automatic health check** of every source: sources that do not work (any more) are skipped, see below
- **Interactive mode** (optional): the screen saver stays open when the mouse is moved - click a headline to open
  the article in your browser
- **Word filter**, separately for positive news and general news; hide news older than 1-60 days; skip news that are only a headline (optional)
- Color themes: Sunrise, Ocean, Forest, Lavender, Night, Paper (light) and Random
- Softly animated background, status bar with date and time (both optional)
- Font, text size and display time adjustable
- All monitors, primary monitor only or one specific monitor; optionally the same news on all monitors
- The news card moves a little from item to item (no burn-in)
- **News archive and random order**: every news item a source delivers is kept until it is older than the maximum
  age (also after it left the feed); the news are shown in random order without repeats, mixed across all sources
- Works offline with the archived news
- Lets the monitor go into standby as set in the Windows power plan and pauses while the monitor is off
- Settings dialog **and** screen texts in 14 languages (see [Languages](#languages)) with tooltips for every setting
- Preview in the Windows screen saver settings, **Test** button in the settings dialog
- Per-monitor DPI aware, 64-bit build (64-bit Windows, x64 or ARM64)

## Installation

1. Unpack the ZIP file.
2. Run `install.cmd` (it asks for administrator rights). It copies `GoodNewsScreenSaver.scr` to
   `%SystemRoot%\System32` and opens the screen saver settings with GoodNewsScreenSaver selected.
3. Click **Settings...** to choose the news sources.

Alternatively: right-click `GoodNewsScreenSaver.scr` and choose **Install**.

The release files are signed (Markus Debus).

If the Windows screen saver settings or GoodNewsScreenSaver are still open, `install.cmd` and `uninstall.cmd` offer to close
them first. Otherwise the file is in use and the open window would show the old version.

`uninstall.cmd` removes the screen saver and offers to delete its settings and the news cache.

## Settings

| Setting | Description |
|---|---|
| Color theme | Sunrise, Ocean, Forest, Lavender, Night, Paper (light) or Random (default: a different theme at every start) |
| Font / Text size | Font of all texts and size of headline and teaser (1-10) |
| Display time | How long a news item is shown (6-60 s) |
| Show teaser / QR code / Animated background / Status bar | Switch the elements on or off |
| Monitors | All monitors, primary monitor only, or one specific monitor; optionally the same news on all monitors |
| Do not close when the mouse is moved | Interactive mode, see below |
| Language | Language of the settings and the screen texts - automatic (Windows display language) or chosen manually |
| Positive news / General news | Two lists of sources grouped by language: check a language to switch all its sources. Every source shows its status |
| All / None | Switch all sources of the list on or off |
| Own feeds... | Editor for your own feeds of the list (positive news or general news), with import and export |
| Ratio of positive to general news | Mix of both types in steps of 5 %: 75 % / 25 % shows three positive news, then one general news item. At 100 % only positive news are shown, at 0 % only general news; sources of a type that is not shown are not downloaded (default 75 %). Own feeds count as the type of their list |
| Check now | Downloads all switched-on sources at once and shows whether they can be used |
| Update every | How often the sources are checked for new news (30 minutes to 12 hours) |
| Maximum age of news | Older news are hidden; a source without news in this period is skipped (1-60 days, default 7) |
| Skip news without text | News that are only a headline, with no or very little text (fewer than 40 letters or digits besides the headline), are not shown (default: on). Switch it off for sources that deliver headlines only |
| Use the online list of withdrawn feeds | See [Online notice list](#online-notice-list) |
| Filter | Two lists, for positive news and for general news: news whose headline or teaser contains one of these words or phrases are not shown |

**Defaults** resets everything except your own feeds and the language. **Test** starts the screen saver with the
current, not yet saved settings.

## Interactive mode

With **Do not close when the mouse is moved** switched on:

- Moving the mouse shows the cursor and the buttons **Previous**, **Open article**, **Next** and a close button
  (X). They disappear again after 4 seconds without movement; while they are visible, the current news item stays
  on screen.
- A click on the **headline**, the **QR code** or **Open article** closes the screen saver and opens the article in
  the default browser. Only `http://` and `https://` links are opened.
- The mouse wheel and the arrow keys (left/right) browse through the news, **Enter** opens the article.
- **Any other key** closes the screen saver as usual.

If "On resume, display logon screen" is set in the Windows screen saver settings, Windows locks the computer when
the screen saver closes - the browser then opens behind the logon screen.

## News sources

99 built-in sources in 10 languages, in two lists: **25 positive news sources** and **74 general news sources**
(37 news sources plus 37 technology portals). All can be switched on and off; by default the sources of both lists in
the Windows display language are on (English otherwise) - except the technology portals, which are off at first. Each one was checked for a working feed with current news when it was added; the
[health check](#health-check) takes care of sources that stop working later.

### Positive news

| Language | Source | Feed |
|---|---|---|
| German | Squirrel News (Deutsch) | https://squirrel-news.net/de/feed/ |
| German | Good News (goodnews.eu) | https://goodnews.eu/feed/ |
| German | Perspective Daily (public articles) | https://perspective-daily.de/article/feed/rss/public/ |
| German | RESET | https://reset.org/feed/ |
| English | Squirrel News (English) | https://squirrel-news.net/feed/ |
| English | Good News Network | https://www.goodnewsnetwork.org/feed/ |
| English | Positive News | https://www.positive.news/feed/ |
| English | Reasons to be Cheerful | https://reasonstobecheerful.world/feed/ |
| English | Good Good Good | https://www.goodgoodgood.co/articles/rss.xml |
| English | The Optimist Daily | https://www.optimistdaily.com/feed/ |
| English | Fix The News | https://fixthenews.com/feed |
| English | DailyGood | https://www.dailygood.org/feed |
| English | The Better India | https://thebetterindia.com/feed/ |
| English | Upworthy | https://www.upworthy.com/feeds/feed.rss |
| French | Positivr | https://positivr.fr/feed/ |
| French | Kaizen | https://www.kaizen-magazine.com/feed/ |
| Spanish | Cuéntame algo bueno | https://www.cuentamealgobueno.com/feed/ |
| Italian | Buone Notizie | https://www.buonenotizie.it/feed/ |
| Italian | Italia che Cambia | https://www.italiachecambia.org/feed/ |
| Portuguese | Só Notícia Boa | https://www.sonoticiaboa.com.br/feed/ |
| Dutch | Goed Nieuws | https://www.goednieuwssite.org/feed/ |
| Dutch | NU.nl Goed nieuws | https://www.nu.nl/rss/goed-nieuws |
| Polish | Dobre Wiadomości | https://dobrewiadomosci.net.pl/feed/ |
| Romanian | România Pozitivă | https://www.romaniapozitiva.ro/feed/ |
| Czech | Pozitivní zprávy | https://www.pozitivni-zpravy.cz/feed/ |

### General news

Mostly public broadcasters and news agencies. They are mixed in at the ratio set in the settings (default 75 % positive
news, 25 % general news); at 100 % they are neither shown nor downloaded.

| Language | Source | Feed |
|---|---|---|
| German | tagesschau | https://www.tagesschau.de/index~rss2.xml |
| German | ZDFheute | https://www.zdfheute.de/rss/zdf/nachrichten |
| German | Deutschlandfunk | https://www.deutschlandfunk.de/nachrichten-100.rss |
| German | DW Deutsch | https://rss.dw.com/rdf/rss-de-all |
| German | SRF News | https://www.srf.ch/news/bnf/rss/1646 |
| English | BBC News | https://feeds.bbci.co.uk/news/rss.xml |
| English | DW English | https://rss.dw.com/rdf/rss-en-all |
| English | NPR News | https://feeds.npr.org/1001/rss.xml |
| English | RTÉ News | https://www.rte.ie/feeds/rss/?index=/news/ |
| English | Al Jazeera English | https://www.aljazeera.com/xml/rss/all.xml |
| French | franceinfo | https://www.francetvinfo.fr/titres.rss |
| French | RFI | https://www.rfi.fr/fr/rss |
| French | France 24 | https://www.france24.com/fr/rss |
| French | RTBF Info | https://rss.rtbf.be/article/rss/highlight_rtbf_info.xml |
| Spanish | RTVE Noticias | https://api2.rtve.es/rss/temas_noticias.xml |
| Spanish | DW Español | https://rss.dw.com/rdf/rss-sp-all |
| Spanish | France 24 Español | https://www.france24.com/es/rss |
| Spanish | Europa Press | https://www.europapress.es/rss/rss.aspx |
| Italian | ANSA | https://www.ansa.it/sito/ansait_rss.xml |
| Italian | RaiNews | https://www.rainews.it/rss/tutti |
| Italian | Sky TG24 | https://tg24.sky.it/rss/tg24.xml |
| Portuguese | RTP Notícias | https://www.rtp.pt/noticias/rss |
| Portuguese | Agência Brasil | https://agenciabrasil.ebc.com.br/rss/ultimasnoticias/feed.xml |
| Portuguese | DW Brasil | https://rss.dw.com/rdf/rss-br-all |
| Portuguese | g1 | https://g1.globo.com/rss/g1/ |
| Dutch | NOS | https://feeds.nos.nl/nosnieuwsalgemeen |
| Dutch | VRT NWS | https://www.vrt.be/vrtnws/nl.rss.articles.xml |
| Dutch | NU.nl | https://www.nu.nl/rss/Algemeen |
| Polish | TVN24 | https://tvn24.pl/najnowsze.xml |
| Polish | Polsat News | https://www.polsatnews.pl/rss/wszystkie.xml |
| Polish | DW Polski | https://rss.dw.com/rdf/rss-pol-all |
| Romanian | Digi24 | https://www.digi24.ro/rss |
| Romanian | Radio România Actualități | https://www.romania-actualitati.ro/rss |
| Romanian | G4Media | https://www.g4media.ro/feed |
| Czech | ČT24 | https://ct24.ceskatelevize.cz/rss/hlavni-zpravy |
| Czech | iROZHLAS | https://www.irozhlas.cz/rss/irozhlas |
| Czech | ČTK (České noviny) | https://www.ceskenoviny.cz/sluzby/rss/zpravy.php |

### Technology portals

Part of the general news list, in a group of their own per language ("German - Technology" etc.) and switched off by
default. Once switched on, they share the general news part of the mix with the other general news sources.

| Language | Source | Feed |
|---|---|---|
| German | heise online | https://www.heise.de/rss/heise-atom.xml |
| German | Golem.de | https://rss.golem.de/rss.php?feed=RSS2.0 |
| German | ComputerBase | https://www.computerbase.de/rss/news.xml |
| German | t3n | https://t3n.de/rss.xml |
| German | Borns IT- und Windows-Blog | https://borncity.com/blog/feed/ |
| English | Ars Technica | https://feeds.arstechnica.com/arstechnica/index |
| English | The Register | https://www.theregister.com/headlines.atom |
| English | BleepingComputer | https://www.bleepingcomputer.com/feed/ |
| English | The Verge | https://www.theverge.com/rss/index.xml |
| English | TechCrunch | https://techcrunch.com/feed/ |
| French | Numerama | https://www.numerama.com/feed/ |
| French | 01net | https://www.01net.com/feed/ |
| French | Le Monde Informatique | https://www.lemondeinformatique.fr/rss.xml |
| French | Clubic | https://www.clubic.com/feed/rss |
| Spanish | Xataka | https://www.xataka.com/feedburner.xml |
| Spanish | Genbeta | https://www.genbeta.com/feedburner.xml |
| Spanish | MuyComputer | https://www.muycomputer.com/feed/ |
| Italian | HDblog | https://www.hdblog.it/feed/ |
| Italian | Tom's Hardware Italia | https://www.tomshw.it/feed |
| Italian | DDay.it | https://www.dday.it/rss |
| Portuguese | Olhar Digital | https://olhardigital.com.br/feed/ |
| Portuguese | Pplware | https://pplware.sapo.pt/feed/ |
| Portuguese | Canaltech | https://canaltech.com.br/rss/ |
| Dutch | Techzine | https://www.techzine.nl/feed/ |
| Dutch | Security.NL | https://www.security.nl/rss/headlines.xml |
| Dutch | Computable | https://www.computable.nl/feed/ |
| Dutch | Bright | https://www.bright.nl/feed/news.xml |
| Polish | Chip.pl | https://www.chip.pl/feed |
| Polish | Antyweb | https://antyweb.pl/feed |
| Polish | Niebezpiecznik | https://feeds.feedburner.com/niebezpiecznik/ |
| Romanian | Gadget.ro | https://gadget.ro/feed/ |
| Romanian | Go4IT | https://www.go4it.ro/feed/ |
| Romanian | Start-up.ro | https://start-up.ro/feed/ |
| Czech | Živě.cz | https://www.zive.cz/rss/sc-47/ |
| Czech | Lupa.cz | https://www.lupa.cz/rss/clanky/ |
| Czech | Root.cz | https://www.root.cz/rss/clanky/ |
| Czech | CNEWS.cz | https://www.cnews.cz/rss/clanky/ |

Suggestions for more sources (especially in languages with only one or two sources) are welcome - please open an
issue with the feed address.

GoodNewsScreenSaver is not affiliated with any of these publishers.

### Own feeds

Both lists in the settings have their own **Own feeds...** button: one for your own **positive news** feeds, one for
your own **general news** feeds. Own feeds are mixed in at the set ratio like the built-in sources of their list
(e.g. at 75 % / 25 % an own general news feed shares the 25 % with the built-in general news). One feed per line:

```
Name | Address
Name | Address | Language
```

- The address must point to an RSS 2.0, RSS 1.0 (RDF) or Atom feed - `http://`, `https://`, a local file
  (`C:\News\feed.xml`) or a network share (`\\server\share\news.xml`).
- The language (two-letter code such as `de`, `en`, `fr`) decides in which group the feed appears; without a
  language it appears under "Other languages".
- Lines starting with `#` are comments. New feeds are switched on automatically.

Example for the positive news list:

```
Company news | \\fileserver\intranet\news.xml | de
My favorite blog | https://example.org/feed/ | en
```

Example for the general news list:

```
Local newspaper | https://example.org/news/rss | de
```

### Health check

The availability of a feed can change at any time - a site is redesigned, a feed is moved or discontinued, a
domain expires. Every source is therefore checked at every download, and the result is shown in the settings:

| Status | Meaning | Used? |
|---|---|---|
| OK, n news | Works | yes |
| problem: ... (stored copy is used) | The last downloads failed; the last good copy is still shown | yes |
| unavailable for days | Fails for more than 7 days - the stored copy is too old | no |
| no news feed (any more) | The address delivers something else, e.g. an HTML page of a parked domain | no |
| no current news | The newest news item is older than the maximum age | no |
| no usable news | No news item with headline and web link | no |
| withdrawn | Switched off by the online notice list | no |

Further rules:

- A source that fails is retried with a growing pause (1x, 2x, 4x ... the update interval, at most once a day),
  so a broken server is not hammered.
- Feeds are downloaded with conditional requests (`If-None-Match` / `If-Modified-Since`): an unchanged feed costs
  almost no data.
- Downloads larger than 8 MB, items without a web link, links other than `http`/`https` and duplicate items are
  ignored; HTML in teasers is removed, typical boilerplate ("The post ... appeared first on ...") is cut off.
- If a feed is redirected to another site, the settings show it ("redirected to ...").

### Online notice list

If **Use the online list of withdrawn feeds** is on (default), the screen saver downloads the small text file
[`feeds/notices.txt`](feeds/notices.txt) from this repository at most once a day. A feed listed there is switched
off - for example if a publisher asks for its feed to be removed. The list can **only switch feeds off**; it never
adds addresses or content.

## News sources and rights

- Each installation downloads the feeds **directly from the publishers**; there is no server in between, and
  nothing is collected or forwarded.
- Only **headline, a short teaser and the link** of each item are shown - no images, no full texts. All rights to
  the news remain with the publishers.
- The same applies to the general news sources. Their publishers offer the feeds for news readers and, in part,
  for use on other websites with a credit; the screen saver always shows the name of the source with every item.
  Single publishers allow more (Agência Brasil, for example, allows reproduction with a credit), others reserve all
  rights - the terms of each publisher apply.
- Showing the news on your own screen is private use. **Showing them on screens that other people can see (e.g.
  reception, waiting room, shop window) is a legal grey area** - please check this yourself before such a use, or
  ask the publisher.
- Publishers who do not want their feed to be offered: please open an issue - the feed is withdrawn via the online
  notice list at once and removed from the built-in list with the next release.

## Network and privacy

The screen saver connects only to

- the addresses of the switched-on feeds, at most once per update interval, and
- `raw.githubusercontent.com` for the online notice list, at most once a day (can be switched off).

It uses the proxy settings of Windows and identifies itself as
`Mozilla/5.0 (compatible; GoodNewsScreenSaver/<version>; +https://github.com/fixsomebits/GoodNewsScreenSaver)`.
The preview in the Windows screen saver settings never downloads anything.

## Languages

The settings dialog and the texts on the screen are available in 14 languages: Čeština, Dansk, Deutsch, English,
Español, Français, Italiano, Nederlands, Norsk, Polski, Português, Română, Suomi and Svenska. By default the Windows
display language is used (English if it is not available); the language can also be chosen in the settings.

There are no built-in news sources in Danish, Finnish, Norwegian and Swedish yet: with these languages the English
sources are switched on by default. Other sources can be chosen or added as [own feeds](#own-feeds).

Translations live in `lang/<code>.txt` (`key=value`, UTF-8) and are embedded into the `.scr` as resources. To add a
language:

1. Copy `lang/en.txt` to `lang/<code>.txt` (two-letter ISO 639-1 code, e.g. `hu`) and translate the values.
   Keep placeholders such as `%d` and `%s` in the same order.
2. Add a line `LANG_<CODE> RCDATA "../lang/<code>.txt"` to `src/GoodNewsScreenSaver.rc`.
3. Run `python3 tools/check_lang.py` to check for missing keys and placeholders, then rebuild.

## Files

| What | Where |
|---|---|
| Settings | `HKEY_CURRENT_USER\Software\fixsomebits\GoodNewsScreenSaver` (the **Test** button uses the subkey `Test`) |
| News cache, news archive (`*.items`) and health records | `%LOCALAPPDATA%\GoodNewsScreenSaver\cache` |

## Command line

| Parameter | Meaning |
|---|---|
| `/s` | Run the screen saver |
| `/c` | Settings dialog (also without parameters) |
| `/p <hwnd>` | Preview in the given window |
| `/s /test` | Run with the "Test" settings of the settings dialog |
| `/s /offline` | Show only the cached news, download nothing |

## Building

- **Visual Studio / CMake:** `build.cmd` builds the x64 version and collects the release files in `dist\`.
- **MinGW-w64 on Linux:** `./build_mingw.sh` builds `bin/x64` (`./build_mingw.sh x86` also builds a 32-bit version, which is not released).
- The feed module has a self test: `tests/test_feeds.cpp` (console program, also runs under Wine).
- `tests/feedcheck.cpp` checks a list of candidate feeds (`lang|name|url` per line) with the real feed code.
- `tools/make_icon.py` generates the icon, `tools/check_lang.py` checks the language files.

## License

GPL-3.0-or-later with additional terms under section 7 of the GPL:
attribution of the author (7(b)) and marking of modified versions (7(c)).
See [`LICENSE`](LICENSE) and [`NOTICE`](NOTICE) for the exact wording.

QR codes are generated with the [QR Code generator library](https://www.nayuki.io/page/qr-code-generator-library)
by Project Nayuki (MIT license, `third_party/qrcodegen`).

## Disclaimer / Haftungsausschluss

**EN:** This software is provided free of charge as a private, non-commercial
project, **without any warranty**. Use it at your own risk and keep backups.
Liability is limited to intent and gross negligence as far as the law allows;
mandatory statutory liability remains unaffected. Sections 15 to 17 of the GNU GPL v3 apply in addition.

**DE:** Diese Software wird unentgeltlich als privates, nicht-kommerzielles
Projekt bereitgestellt, **ohne Gewähr** für Fehlerfreiheit, Eignung für einen
bestimmten Zweck oder ununterbrochenen Betrieb. Die Nutzung erfolgt auf eigenes
Risiko; legen Sie vor dem Einsatz Datensicherungen an. Der Autor haftet nur für
Vorsatz und grobe Fahrlässigkeit (§§ 521, 523, 524 BGB); zwingende gesetzliche
Haftung bleibt unberührt. Ergänzend gelten die Abschnitte 15 bis 17 der GNU GPL v3.

## Contact

fixsomebits is a private, non-commercial hobby project.
Website: [www.fixsomebits.net](https://www.fixsomebits.net) · E-Mail: [info@fixsomebits.net](mailto:info@fixsomebits.net)
