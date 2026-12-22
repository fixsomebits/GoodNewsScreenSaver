// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// Settings dialog (localized, with tooltips): appearance, monitors, interactive mode, two lists of news sources
// (positive news and general news, grouped by language; groups and single feeds can be switched on and off), the mix of
// both types, custom feeds, feed check and filter.

#include "config_dialog.h"

#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <map>
#include <set>

#include "feeds.h"
#include "lang.h"
#include "settings.h"

#include <uxtheme.h>
#include <vssym32.h>

namespace {

const UINT WM_APP_CHECKED = WM_APP + 2;     // feed check: one feed done (wParam = feed index)
const UINT WM_APP_CHECKDONE = WM_APP + 3;   // feed check finished

enum { CHECK_OFF = 0, CHECK_ON = 1, CHECK_PARTIAL = 2 };

Settings g_s;
std::vector<LangInfo> g_langs;
std::vector<FeedSource> g_feeds;                       // all feeds shown in the tree
std::map<std::wstring, std::wstring> g_notices;
HWND g_dlg = nullptr;
HWND g_tipMain = nullptr;
HWND g_tipCustom = nullptr;
HFONT g_monoFont = nullptr;
bool g_filling = false;
HANDLE g_checkThread = nullptr;
int g_infoTree = IDC_FEEDS;                            // tree whose selection is shown below the lists
HIMAGELIST g_checkImages = nullptr;
volatile LONG g_cancelCheck = 0;

struct TextItem { int id; const wchar_t* key; };

const TextItem kMainTexts[] = {
    { IDC_GRP_APPEARANCE, L"grp.appearance" }, { IDC_LBL_THEME, L"lbl.theme" },
    { IDC_LBL_FONT, L"lbl.font" },             { IDC_LBL_SIZE, L"lbl.size" },
    { IDC_LBL_DISPLAY, L"lbl.display" },       { IDC_TEASER, L"chk.teaser" },
    { IDC_QRCODE, L"chk.qrcode" },             { IDC_ANIMBG, L"chk.animbg" },
    { IDC_STATUSBAR, L"chk.statusbar" },       { IDC_GRP_MONITORS, L"grp.monitors" },
    { IDC_SAMEONALL, L"chk.sameonall" },       { IDC_GRP_MOUSE, L"grp.mouse" },
    { IDC_INTERACTIVE, L"chk.interactive" },   { IDC_INTERACTIVE_INFO, L"interactive.info" },
    { IDC_GRP_LANGUAGE, L"grp.language" },     { IDC_LEGAL, L"legal.short" },
    { IDC_GRP_FEEDS, L"grp.feeds" },           { IDC_ALL, L"btn.all" },
    { IDC_NONE, L"btn.none" },                 { IDC_CUSTOM, L"btn.custom" },
    { IDC_GRP_GOOD, L"grp.good" },             { IDC_GRP_NEWS, L"grp.general" },
    { IDC_ALL2, L"btn.all" },                  { IDC_NONE2, L"btn.none" },
    { IDC_LBL_RATIO, L"lbl.ratio" },
    { IDC_CHECK, L"btn.check" },               { IDC_LBL_REFRESH, L"lbl.refresh" },
    { IDC_LBL_MAXAGE, L"lbl.maxage" },         { IDC_NOTICES, L"chk.notices" },
    { IDC_SKIPNOTEXT, L"chk.skipnotext" },
    { IDC_GRP_FILTER, L"grp.filter" },         { IDC_LBL_BLOCKED, L"lbl.blocked" },
    { IDC_LBL_BLOCKED2, L"lbl.blocked_news" }, { IDC_CUSTOM2, L"btn.custom" },
    { IDC_ABOUT, L"btn.about" },               { IDC_DEFAULTS, L"btn.defaults" },
    { IDC_TEST, L"btn.test" },                 { IDOK, L"btn.ok" },
    { IDCANCEL, L"btn.cancel" },
};

const TextItem kMainTips[] = {
    { IDC_THEME, L"tip.theme" },         { IDC_FONT, L"tip.font" },
    { IDC_TEXTSIZE, L"tip.size" },       { IDC_DISPLAY, L"tip.display" },
    { IDC_TEASER, L"tip.teaser" },       { IDC_QRCODE, L"tip.qrcode" },
    { IDC_ANIMBG, L"tip.animbg" },       { IDC_STATUSBAR, L"tip.statusbar" },
    { IDC_MONITOR, L"tip.monitor" },     { IDC_SAMEONALL, L"tip.sameonall" },
    { IDC_INTERACTIVE, L"tip.interactive" },
    { IDC_LANGUAGE, L"tip.language" },   { IDC_FEEDS, L"tip.feeds" },
    { IDC_ALL, L"tip.all" },             { IDC_NONE, L"tip.none" },
    { IDC_NEWSFEEDS, L"tip.newsfeeds" }, { IDC_ALL2, L"tip.all2" },
    { IDC_NONE2, L"tip.none2" },         { IDC_RATIO, L"tip.ratio" },
    { IDC_CUSTOM, L"tip.custom" },       { IDC_CHECK, L"tip.check" },
    { IDC_REFRESH, L"tip.refresh" },     { IDC_MAXAGE, L"tip.maxage" },
    { IDC_NOTICES, L"tip.notices" },     { IDC_BLOCKED, L"tip.blocked" },
    { IDC_SKIPNOTEXT, L"tip.skipnotext" },
    { IDC_BLOCKED2, L"tip.blocked_news" }, { IDC_CUSTOM2, L"tip.custom2" },
    { IDC_ABOUT, L"tip.about" },         { IDC_DEFAULTS, L"tip.defaults" },
    { IDC_TEST, L"tip.test" },
};

const TextItem kCustomTexts[] = {
    { IDC_CUSTOM_HELP, L"custom.help" }, { IDC_IMPORT, L"btn.import" }, { IDC_EXPORT, L"btn.export" },
    { IDOK, L"btn.ok" },                 { IDCANCEL, L"btn.cancel" },
};

const TextItem kCustomTips[] = {
    { IDC_CUSTOM_EDIT, L"tip.custom_edit" }, { IDC_IMPORT, L"tip.import" }, { IDC_EXPORT, L"tip.export" },
};

template <size_t N> void ApplyTexts(HWND dlg, const TextItem (&items)[N])
{
    for (const auto& it : items) SetDlgItemTextW(dlg, it.id, Tr(it.key).c_str());
}

// Creates a tooltip window for the given controls (the old one is destroyed).
template <size_t N> HWND CreateTips(HWND dlg, HWND old, const TextItem (&items)[N])
{
    if (old) DestroyWindow(old);
    HWND tip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                               CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, dlg, nullptr,
                               GetModuleHandleW(nullptr), nullptr);
    if (!tip) return nullptr;
    SendMessageW(tip, TTM_SETMAXTIPWIDTH, 0, 380);
    SendMessageW(tip, TTM_SETDELAYTIME, TTDT_AUTOPOP, 25000);
    for (const auto& it : items) {
        HWND ctl = GetDlgItem(dlg, it.id);
        if (!ctl) continue;
        std::wstring text = Tr(it.key);
        std::vector<HWND> targets{ ctl };
        COMBOBOXINFO cbi{ sizeof(cbi) };
        if (GetComboBoxInfo(ctl, &cbi) && cbi.hwndItem && cbi.hwndItem != ctl) targets.push_back(cbi.hwndItem);
        for (HWND h : targets) {
            TOOLINFOW ti{};
            ti.cbSize = sizeof(ti);
            ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
            ti.hwnd = dlg;
            ti.uId = reinterpret_cast<UINT_PTR>(h);
            ti.lpszText = const_cast<wchar_t*>(text.c_str());
            SendMessageW(tip, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        }
    }
    return tip;
}

std::wstring GetEditText(HWND dlg, int id)
{
    int len = GetWindowTextLengthW(GetDlgItem(dlg, id));
    std::wstring text(len + 1, L'\0');
    GetDlgItemTextW(dlg, id, &text[0], len + 1);
    text.resize(len);
    return text;
}

std::wstring ToCrLf(const std::wstring& s)
{
    std::wstring r;
    r.reserve(s.size() + 64);
    for (wchar_t c : s) {
        if (c == L'\r') continue;
        if (c == L'\n') r += L"\r\n";
        else r += c;
    }
    return r;
}

bool FileDialog(HWND owner, bool save, std::wstring& path, const wchar_t* defName)
{
    wchar_t buf[MAX_PATH] = {};
    if (defName) wcsncpy_s(buf, defName, _TRUNCATE);
    std::wstring filter = Tr(L"file.filter_txt") + std::wstring(1, L'\0') + L"*.txt" + std::wstring(1, L'\0') +
                          Tr(L"file.filter_all") + std::wstring(1, L'\0') + L"*.*" + std::wstring(2, L'\0');
    OPENFILENAMEW ofn{ sizeof(ofn) };
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = save ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST) : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);
    BOOL ok = save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    if (ok) path = buf;
    return ok != FALSE;
}

// ------------------------------------------------------------------------------------------------------------
// Custom feeds dialog

// Parameter of the custom feeds dialog: the list text (in/out) and its type.
struct CustomList {
    std::wstring text;
    bool general;
};

void UpdateCustomInfo(HWND dlg)
{
    auto* list0 = reinterpret_cast<CustomList*>(GetWindowLongPtrW(dlg, GWLP_USERDATA));
    int ignored = 0;
    auto list = ParseCustomFeeds(GetEditText(dlg, IDC_CUSTOM_EDIT), list0 && list0->general, &ignored);
    std::wstring info = Format(Tr(L"custom.info").c_str(), static_cast<int>(list.size()));
    if (ignored) info += Format(Tr(L"custom.ignored").c_str(), ignored);
    SetDlgItemTextW(dlg, IDC_CUSTOM_INFO, info.c_str());
}

INT_PTR CALLBACK CustomProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        auto* list = reinterpret_cast<CustomList*>(lp);
        SetWindowLongPtrW(dlg, GWLP_USERDATA, lp);
        SetWindowTextW(dlg, Tr(list->general ? L"custom.title_news" : L"custom.title").c_str());
        ApplyTexts(dlg, kCustomTexts);
        HWND edit = GetDlgItem(dlg, IDC_CUSTOM_EDIT);
        if (g_monoFont) SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_monoFont), TRUE);
        SendMessageW(edit, EM_SETLIMITTEXT, 256 * 1024, 0);
        SetWindowTextW(edit, ToCrLf(list->text).c_str());
        UpdateCustomInfo(dlg);
        g_tipCustom = CreateTips(dlg, nullptr, kCustomTips);
        SetFocus(edit);
        SendMessageW(edit, EM_SETSEL, 0, 0);
        return FALSE;
    }
    case WM_DESTROY:
        g_tipCustom = nullptr;
        break;
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_CUSTOM_EDIT:
            if (HIWORD(wp) == EN_CHANGE) UpdateCustomInfo(dlg);
            return TRUE;
        case IDC_IMPORT: {
            std::wstring path, text;
            if (FileDialog(dlg, false, path, nullptr)) {
                if (ReadTextFile(path, text)) SetDlgItemTextW(dlg, IDC_CUSTOM_EDIT, ToCrLf(text).c_str());
                else MessageBoxW(dlg, Tr(L"msg.read_fail").c_str(), APP_NAME, MB_ICONWARNING);
            }
            return TRUE;
        }
        case IDC_EXPORT: {
            std::wstring path;
            auto* list = reinterpret_cast<CustomList*>(GetWindowLongPtrW(dlg, GWLP_USERDATA));
            if (FileDialog(dlg, true, path, list->general ? L"news_feeds.txt" : L"goodnews_feeds.txt") &&
                !WriteTextFile(path, GetEditText(dlg, IDC_CUSTOM_EDIT)))
                MessageBoxW(dlg, Tr(L"msg.write_fail").c_str(), APP_NAME, MB_ICONWARNING);
            return TRUE;
        }
        case IDOK: {
            auto* list = reinterpret_cast<CustomList*>(GetWindowLongPtrW(dlg, GWLP_USERDATA));
            list->text = GetEditText(dlg, IDC_CUSTOM_EDIT);
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

// ------------------------------------------------------------------------------------------------------------
// Feed trees (positive news / general news): language groups with their feeds

bool IsGeneralTree(HWND tv)
{
    return GetDlgCtrlID(tv) == IDC_NEWSFEEDS;
}

std::wstring LanguageName(const std::wstring& code)
{
    if (code.empty()) return Tr(L"feeds.lang_other");
    wchar_t buf[LOCALE_NAME_MAX_LENGTH * 2] = {};
    std::wstring name;
    if (GetLocaleInfoEx(code.c_str(), LOCALE_SNATIVELANGUAGENAME, buf, _countof(buf)) > 0) name = buf;
    if (name.empty()) name = code;
    if (!name.empty())   // "čeština" -> "Čeština" (towupper only knows ASCII here)
        LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_UPPERCASE, name.c_str(), 1, &name[0], 1, nullptr, nullptr, 0);
    return name;
}

// Group of a feed in the tree: its language, technology portals in a group of their own ("de|tech").
std::wstring GroupKey(const FeedSource& f)
{
    return f.tech ? f.lang + L"|tech" : f.lang;
}

std::wstring GroupLabel(const std::wstring& key)
{
    size_t bar = key.find(L'|');
    if (bar == std::wstring::npos) return LanguageName(key);
    return LanguageName(key.substr(0, bar)) + L" \u2013 " + Tr(L"feeds.group_tech");
}

// Groups of one tree in display order: interface language, English, then the others by name, "other" last; the
// technology group follows the group of its language.
std::vector<std::wstring> GroupOrder(bool general)
{
    std::set<std::wstring> keys;
    for (const auto& f : g_feeds)
        if (f.general == general) keys.insert(GroupKey(f));
    std::wstring ui = CurrentLanguageCode();
    std::vector<std::wstring> order(keys.begin(), keys.end());
    std::sort(order.begin(), order.end(), [&](const std::wstring& ka, const std::wstring& kb) {
        std::wstring a = ka.substr(0, ka.find(L'|')), b = kb.substr(0, kb.find(L'|'));
        auto rank = [&](const std::wstring& l) { return l == ui ? 0 : l == L"en" ? 1 : l.empty() ? 3 : 2; };
        if (rank(a) != rank(b)) return rank(a) < rank(b);
        if (a != b) {
            std::wstring na = LanguageName(a), nb = LanguageName(b);
            return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE, na.c_str(), -1, nb.c_str(), -1,
                                   nullptr, nullptr, 0) == CSTR_LESS_THAN;
        }
        return ka.size() < kb.size();   // "de" before "de|tech"
    });
    return order;
}

std::wstring StatusText(const FeedSource& f)
{
    std::wstring reason;
    if (IsWithdrawn(f, g_notices, &reason))
        return Format(Tr(L"state.withdrawn").c_str(), reason.empty() ? L"-" : reason.c_str());
    FeedHealth h = LoadFeedHealth(f);
    switch (EvaluateFeed(h, UnixNow(), g_s.maxAgeDays)) {
    case FEED_OK: return Format(Tr(L"state.ok").c_str(), h.linked);
    case FEED_FAILING:
        return h.lastSuccess ? Format(Tr(L"state.failing").c_str(), h.lastError.c_str())
                             : Format(Tr(L"state.error").c_str(), h.lastError.c_str());
    case FEED_UNAVAILABLE: return Format(Tr(L"state.unavailable").c_str(), h.lastError.c_str());
    case FEED_INVALID: return Tr(L"state.invalid");
    case FEED_INACTIVE: return Tr(L"state.inactive");
    case FEED_EMPTY: return Tr(L"state.empty");
    default: return Tr(L"state.unknown");
    }
}

std::wstring FeedLabel(const FeedSource& f)
{
    std::wstring label = f.name;
    if (!f.builtIn) label += L" (" + Tr(L"feeds.own") + L")";
    return label + L"   \u2013   " + StatusText(f);
}

int GetCheck(HWND tv, HTREEITEM item)
{
    UINT state = TreeView_GetItemState(tv, item, TVIS_STATEIMAGEMASK) >> 12;
    return state == 2 ? CHECK_ON : state == 3 ? CHECK_PARTIAL : CHECK_OFF;
}

void SetCheck(HWND tv, HTREEITEM item, int check)
{
    TreeView_SetItemState(tv, item, INDEXTOSTATEIMAGEMASK(check == CHECK_ON ? 2 : check == CHECK_PARTIAL ? 3 : 1),
                          TVIS_STATEIMAGEMASK);
}

LPARAM ItemParam(HWND tv, HTREEITEM item)
{
    TVITEMW it{};
    it.mask = TVIF_PARAM;
    it.hItem = item;
    TreeView_GetItem(tv, &it);
    return it.lParam;
}

void SetItemText(HWND tv, HTREEITEM item, const std::wstring& text)
{
    TVITEMW it{};
    it.mask = TVIF_TEXT;
    it.hItem = item;
    it.pszText = const_cast<wchar_t*>(text.c_str());
    TreeView_SetItem(tv, &it);
}

// Own check box images (state images 1 = off, 2 = on, 3 = partial), drawn with the visual style of the system.
// The tree view's TVS_CHECKBOXES style is not used: it knows no "partial" state on all Windows versions and loses
// its state when created from a dialog resource.
void CreateCheckImages(HWND dlg)
{
    HWND tv = GetDlgItem(dlg, IDC_FEEDS);
    int size = GetSystemMetrics(SM_CXSMICON);
    if (g_checkImages) ImageList_Destroy(g_checkImages);
    g_checkImages = ImageList_Create(size, size, ILC_COLOR24, 4, 0);
    HDC screen = GetDC(tv);
    HDC dc = CreateCompatibleDC(screen);
    HTHEME theme = OpenThemeData(tv, L"BUTTON");
    for (int i = 0; i < 4; ++i) {
        HBITMAP bmp = CreateCompatibleBitmap(screen, size, size);
        HGDIOBJ old = SelectObject(dc, bmp);
        RECT r{ 0, 0, size, size };
        FillRect(dc, &r, GetSysColorBrush(COLOR_WINDOW));
        if (i > 0) {
            RECT box{ 1, 1, size - 1, size - 1 };
            if (theme) {
                int st = i == 1 ? CBS_UNCHECKEDNORMAL : i == 2 ? CBS_CHECKEDNORMAL : CBS_MIXEDNORMAL;
                DrawThemeBackground(theme, dc, BP_CHECKBOX, st, &box, nullptr);
            } else {
                UINT st = DFCS_BUTTONCHECK | (i >= 2 ? DFCS_CHECKED : 0) | (i == 3 ? DFCS_INACTIVE : 0);
                DrawFrameControl(dc, &box, DFC_BUTTON, st);
            }
        }
        SelectObject(dc, old);
        ImageList_Add(g_checkImages, bmp, nullptr);
        DeleteObject(bmp);
    }
    if (theme) CloseThemeData(theme);
    DeleteDC(dc);
    ReleaseDC(tv, screen);
    TreeView_SetImageList(tv, g_checkImages, TVSIL_STATE);
    TreeView_SetImageList(GetDlgItem(dlg, IDC_NEWSFEEDS), g_checkImages, TVSIL_STATE);
}

// Group check box: on if all feeds are on, off if none, partial otherwise. Also updates the group label.
void UpdateGroup(HWND tv, HTREEITEM group)
{
    int on = 0, total = 0;
    for (HTREEITEM c = TreeView_GetChild(tv, group); c; c = TreeView_GetNextSibling(tv, c)) {
        ++total;
        if (GetCheck(tv, c) == CHECK_ON) ++on;
    }
    SetCheck(tv, group, on == 0 ? CHECK_OFF : on == total ? CHECK_ON : CHECK_PARTIAL);
    LPARAM p = ItemParam(tv, group);
    std::vector<std::wstring> order = GroupOrder(IsGeneralTree(tv));
    size_t gi = static_cast<size_t>(-1 - p);
    if (gi < order.size())
        SetItemText(tv, group, GroupLabel(order[gi]) + L"  " + Format(Tr(L"feeds.group_count").c_str(), on, total));
}

void UpdateFeedInfo(HWND dlg)
{
    for (int general = 0; general < 2; ++general) {
        int on = 0, total = 0;
        for (const auto& f : g_feeds) {
            if (f.general != (general != 0)) continue;
            ++total;
            if (g_s.IsFeedEnabled(f.id)) ++on;
        }
        SetDlgItemTextW(dlg, general ? IDC_NEWS_COUNT : IDC_GOOD_COUNT,
                        Format(Tr(L"feeds.tree_count").c_str(), on, total).c_str());
    }
    HWND tv = GetDlgItem(dlg, g_infoTree);
    HTREEITEM sel = TreeView_GetSelection(tv);
    LPARAM p = sel ? ItemParam(tv, sel) : -1;
    std::wstring info;
    if (sel && p >= 0 && p < static_cast<LPARAM>(g_feeds.size())) {
        const FeedSource& f = g_feeds[p];
        FeedHealth h = LoadFeedHealth(f);
        info = f.url;
        if (h.lastSuccess) {
            SYSTEMTIME st{};
            ULARGE_INTEGER u;
            u.QuadPart = static_cast<ULONGLONG>((h.lastSuccess + 11644473600LL) * 10000000LL);
            FILETIME ft{ u.LowPart, u.HighPart }, lft{};
            FileTimeToLocalFileTime(&ft, &lft);
            FileTimeToSystemTime(&lft, &st);
            wchar_t d[64] = {}, t[64] = {};
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &st, nullptr, d, 64, nullptr);
            GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, t, 64);
            info += L"\n" + Format(Tr(L"feeds.last_ok").c_str(), d, t);
        }
        if (!h.movedTo.empty()) info += L"  \u00B7  " + Format(Tr(L"feeds.moved").c_str(), h.movedTo.c_str());
    } else {
        int on = 0;
        for (const auto& f : g_feeds)
            if (g_s.IsFeedEnabled(f.id)) ++on;
        info = Format(Tr(L"feeds.count").c_str(), on, static_cast<int>(g_feeds.size()));
    }
    SetDlgItemTextW(dlg, IDC_FEEDINFO, info.c_str());
}

void FillTree(HWND tv)
{
    bool general = IsGeneralTree(tv);
    SendMessageW(tv, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(tv);
    std::vector<std::wstring> order = GroupOrder(general);
    for (size_t gi = 0; gi < order.size(); ++gi) {
        TVINSERTSTRUCTW ins{};
        ins.hParent = TVI_ROOT;
        ins.hInsertAfter = TVI_LAST;
        ins.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_STATE;
        std::wstring label = GroupLabel(order[gi]);
        ins.item.pszText = const_cast<wchar_t*>(label.c_str());
        ins.item.lParam = -1 - static_cast<LPARAM>(gi);
        ins.item.state = TVIS_BOLD | TVIS_EXPANDED;
        ins.item.stateMask = TVIS_BOLD | TVIS_EXPANDED;
        HTREEITEM group = TreeView_InsertItem(tv, &ins);
        for (size_t i = 0; i < g_feeds.size(); ++i) {
            if (GroupKey(g_feeds[i]) != order[gi] || g_feeds[i].general != general) continue;
            std::wstring text = FeedLabel(g_feeds[i]);
            TVINSERTSTRUCTW c{};
            c.hParent = group;
            c.hInsertAfter = TVI_LAST;
            c.item.mask = TVIF_TEXT | TVIF_PARAM;
            c.item.pszText = const_cast<wchar_t*>(text.c_str());
            c.item.lParam = static_cast<LPARAM>(i);
            HTREEITEM item = TreeView_InsertItem(tv, &c);
            SetCheck(tv, item, g_s.IsFeedEnabled(g_feeds[i].id) ? CHECK_ON : CHECK_OFF);
        }
        UpdateGroup(tv, group);
        TreeView_Expand(tv, group, TVE_EXPAND);
    }
    SendMessageW(tv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(tv, nullptr, TRUE);
    HTREEITEM first = TreeView_GetRoot(tv);
    if (first) TreeView_EnsureVisible(tv, first);
}

void FillFeeds(HWND dlg)
{
    g_filling = true;
    FillTree(GetDlgItem(dlg, IDC_FEEDS));
    FillTree(GetDlgItem(dlg, IDC_NEWSFEEDS));
    g_filling = false;
    UpdateFeedInfo(dlg);
}

// Reads the check boxes of both trees into g_s.
void ReadFeedChecks(HWND dlg)
{
    for (int id : { IDC_FEEDS, IDC_NEWSFEEDS }) {
        HWND tv = GetDlgItem(dlg, id);
        for (HTREEITEM g = TreeView_GetRoot(tv); g; g = TreeView_GetNextSibling(tv, g))
            for (HTREEITEM c = TreeView_GetChild(tv, g); c; c = TreeView_GetNextSibling(tv, c)) {
                LPARAM p = ItemParam(tv, c);
                if (p >= 0 && p < static_cast<LPARAM>(g_feeds.size()))
                    g_s.SetFeedEnabled(g_feeds[p].id, GetCheck(tv, c) == CHECK_ON);
            }
    }
}

// A check box was clicked: a group switches all its feeds (partial -> all on), a feed updates its group.
void ToggleTreeItem(HWND dlg, HWND tv, HTREEITEM item)
{
    LPARAM p = ItemParam(tv, item);
    int target = GetCheck(tv, item) == CHECK_ON ? CHECK_OFF : CHECK_ON;
    if (p < 0) {
        for (HTREEITEM c = TreeView_GetChild(tv, item); c; c = TreeView_GetNextSibling(tv, c)) SetCheck(tv, c, target);
        UpdateGroup(tv, item);
    } else {
        SetCheck(tv, item, target);
        UpdateGroup(tv, TreeView_GetParent(tv, item));
    }
    ReadFeedChecks(dlg);
    UpdateFeedInfo(dlg);
}

// True if the point (client coordinates of the tree) is on the check box of the item. Computed from the text
// rectangle, because not every tree view implementation reports TVHT_ONITEMSTATEICON for own state images.
bool OnCheckBox(HWND tv, HTREEITEM item, POINT pt, UINT flags)
{
    if (flags & TVHT_ONITEMSTATEICON) return true;
    RECT r{};
    if (!TreeView_GetItemRect(tv, item, &r, TRUE)) return false;
    int cx = 16, cy = 16;
    if (g_checkImages) ImageList_GetIconSize(g_checkImages, &cx, &cy);
    return pt.y >= r.top && pt.y < r.bottom && pt.x >= r.left - cx - 3 && pt.x < r.left;
}

// The space key toggles the selected item (handled here so that it works on every Windows version).
LRESULT CALLBACK TreeSubclass(HWND tv, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR dlg)
{
    if (wp == VK_SPACE && (msg == WM_KEYDOWN || msg == WM_CHAR)) {
        HTREEITEM item = TreeView_GetSelection(tv);
        if (msg == WM_KEYDOWN && item) ToggleTreeItem(reinterpret_cast<HWND>(dlg), tv, item);
        return 0;
    }
    if (msg == WM_NCDESTROY) RemoveWindowSubclass(tv, TreeSubclass, 1);
    return DefSubclassProc(tv, msg, wp, lp);
}

void SetAllFeeds(HWND dlg, int treeId, bool on)
{
    HWND tv = GetDlgItem(dlg, treeId);
    for (HTREEITEM g = TreeView_GetRoot(tv); g; g = TreeView_GetNextSibling(tv, g)) {
        for (HTREEITEM c = TreeView_GetChild(tv, g); c; c = TreeView_GetNextSibling(tv, c))
            SetCheck(tv, c, on ? CHECK_ON : CHECK_OFF);
        UpdateGroup(tv, g);
    }
    ReadFeedChecks(dlg);
    UpdateFeedInfo(dlg);
}

void RefreshFeedLabels(HWND dlg)
{
    for (int id : { IDC_FEEDS, IDC_NEWSFEEDS }) {
        HWND tv = GetDlgItem(dlg, id);
        for (HTREEITEM g = TreeView_GetRoot(tv); g; g = TreeView_GetNextSibling(tv, g))
            for (HTREEITEM c = TreeView_GetChild(tv, g); c; c = TreeView_GetNextSibling(tv, c)) {
                LPARAM p = ItemParam(tv, c);
                if (p >= 0 && p < static_cast<LPARAM>(g_feeds.size())) SetItemText(tv, c, FeedLabel(g_feeds[p]));
            }
    }
    UpdateFeedInfo(dlg);
}

// ------------------------------------------------------------------------------------------------------------
// Feed check ("Check now"): downloads all enabled feeds in a background thread.

struct CheckJob {
    HWND dlg;
    std::vector<std::pair<int, FeedSource>> feeds;
    bool notices;
};

DWORD WINAPI CheckThread(LPVOID p)
{
    CheckJob* job = static_cast<CheckJob*>(p);
    if (job->notices) LoadFeedNotices(true, &g_cancelCheck);
    for (const auto& f : job->feeds) {
        if (g_cancelCheck) break;
        RefreshFeed(f.second, 0, true, &g_cancelCheck);
        if (g_cancelCheck) break;
        PostMessageW(job->dlg, WM_APP_CHECKED, static_cast<WPARAM>(f.first), 0);
    }
    PostMessageW(job->dlg, WM_APP_CHECKDONE, 0, 0);
    delete job;
    return 0;
}

void StartCheck(HWND dlg)
{
    if (g_checkThread) return;
    ReadFeedChecks(dlg);
    g_s.onlineNotices = IsDlgButtonChecked(dlg, IDC_NOTICES) == BST_CHECKED;
    auto* job = new CheckJob{ dlg, {}, g_s.onlineNotices };
    for (size_t i = 0; i < g_feeds.size(); ++i)
        if (g_s.IsFeedEnabled(g_feeds[i].id)) job->feeds.emplace_back(static_cast<int>(i), g_feeds[i]);
    if (job->feeds.empty()) {
        delete job;
        MessageBoxW(dlg, Tr(L"msg.check_none").c_str(), APP_NAME, MB_ICONINFORMATION);
        return;
    }
    g_cancelCheck = 0;
    g_checkThread = CreateThread(nullptr, 0, CheckThread, job, 0, nullptr);
    if (!g_checkThread) {
        delete job;
        return;
    }
    EnableWindow(GetDlgItem(dlg, IDC_CHECK), FALSE);
    SetDlgItemTextW(dlg, IDC_CHECK, Tr(L"btn.checking").c_str());
}

void StopCheck()
{
    if (!g_checkThread) return;
    InterlockedExchange(&g_cancelCheck, 1);
    if (WaitForSingleObject(g_checkThread, 3000) == WAIT_OBJECT_0) CloseHandle(g_checkThread);
    g_checkThread = nullptr;   // otherwise it ends with the process
}

// ------------------------------------------------------------------------------------------------------------
// Main settings dialog

BOOL CALLBACK EnumMonProc(HMONITOR mon, HDC, LPRECT, LPARAM lp)
{
    auto* cb = reinterpret_cast<HWND>(lp);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    int n = ComboBox_GetCount(cb) - 1;
    bool primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    std::wstring label = Format(Tr(primary ? L"mon.item_primary" : L"mon.item").c_str(), n,
                                mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top);
    ComboBox_AddString(cb, label.c_str());
    return TRUE;
}

int CALLBACK EnumFontProc(const LOGFONTW* lf, const TEXTMETRICW*, DWORD type, LPARAM lp)
{
    auto* names = reinterpret_cast<std::set<std::wstring>*>(lp);
    if (lf->lfFaceName[0] != L'@' && (type & TRUETYPE_FONTTYPE) && lf->lfCharSet != SYMBOL_CHARSET)
        names->insert(lf->lfFaceName);
    return 1;
}

void FillFonts(HWND dlg)
{
    std::set<std::wstring> names;
    LOGFONTW lf{};
    lf.lfCharSet = DEFAULT_CHARSET;
    HDC dc = GetDC(dlg);
    EnumFontFamiliesExW(dc, &lf, reinterpret_cast<FONTENUMPROCW>(EnumFontProc), reinterpret_cast<LPARAM>(&names), 0);
    ReleaseDC(dlg, dc);
    names.insert(L"Segoe UI");
    HWND cb = GetDlgItem(dlg, IDC_FONT);
    ComboBox_ResetContent(cb);
    for (const auto& n : names) ComboBox_AddString(cb, n.c_str());
}

std::wstring RefreshLabel(int minutes)
{
    return minutes < 60 ? Format(Tr(L"refresh.minutes").c_str(), minutes)
                        : minutes == 60 ? Tr(L"refresh.hour") : Format(Tr(L"refresh.hours").c_str(), minutes / 60);
}

std::wstring MaxAgeLabel(int days)
{
    return days == 1 ? Tr(L"maxage.day") : Format(Tr(L"maxage.days").c_str(), days);
}

void FillLocalizedCombos(HWND dlg)
{
    HWND theme = GetDlgItem(dlg, IDC_THEME);
    ComboBox_ResetContent(theme);
    for (int i = 0; i < THEME_COUNT; ++i) ComboBox_AddString(theme, Tr(g_themes[i].key).c_str());

    HWND mon = GetDlgItem(dlg, IDC_MONITOR);
    ComboBox_ResetContent(mon);
    ComboBox_AddString(mon, Tr(L"mon.all").c_str());
    ComboBox_AddString(mon, Tr(L"mon.primary").c_str());
    EnumDisplayMonitors(nullptr, nullptr, EnumMonProc, reinterpret_cast<LPARAM>(mon));

    HWND refresh = GetDlgItem(dlg, IDC_REFRESH);
    ComboBox_ResetContent(refresh);
    for (int i = 0; i < kRefreshChoiceCount; ++i) ComboBox_AddString(refresh, RefreshLabel(kRefreshChoices[i]).c_str());
    HWND age = GetDlgItem(dlg, IDC_MAXAGE);
    ComboBox_ResetContent(age);
    for (int i = 0; i < kMaxAgeChoiceCount; ++i) ComboBox_AddString(age, MaxAgeLabel(kMaxAgeChoices[i]).c_str());

    HWND lang = GetDlgItem(dlg, IDC_LANGUAGE);
    ComboBox_ResetContent(lang);
    ComboBox_SetItemData(lang, ComboBox_AddString(lang, Tr(L"lang.auto").c_str()), -1);
    int sel = 0;
    for (size_t i = 0; i < g_langs.size(); ++i) {
        int idx = ComboBox_AddString(lang, g_langs[i].name.c_str());
        ComboBox_SetItemData(lang, idx, static_cast<LPARAM>(i));
        if (_wcsicmp(g_langs[i].code.c_str(), g_s.language.c_str()) == 0) sel = idx;
    }
    ComboBox_SetCurSel(lang, sel);
}

void UpdateTrackLabels(HWND dlg)
{
    int size = static_cast<int>(SendDlgItemMessageW(dlg, IDC_TEXTSIZE, TBM_GETPOS, 0, 0));
    int disp = static_cast<int>(SendDlgItemMessageW(dlg, IDC_DISPLAY, TBM_GETPOS, 0, 0));
    SetDlgItemTextW(dlg, IDC_TEXTSIZE_VAL, Format(L"%d", size).c_str());
    SetDlgItemTextW(dlg, IDC_DISPLAY_VAL, Format(Tr(L"display.seconds").c_str(), disp).c_str());
    int good = static_cast<int>(SendDlgItemMessageW(dlg, IDC_RATIO, TBM_GETPOS, 0, 0)) * 5;
    SetDlgItemTextW(dlg, IDC_RATIO_VAL, Format(Tr(L"ratio.value").c_str(), good, 100 - good).c_str());
}

int IndexOf(const int* choices, int count, int v)
{
    for (int i = 0; i < count; ++i)
        if (choices[i] == v) return i;
    return 0;
}

void Check(HWND dlg, int id, bool on)
{
    CheckDlgButton(dlg, id, on ? BST_CHECKED : BST_UNCHECKED);
}

bool Checked(HWND dlg, int id)
{
    return IsDlgButtonChecked(dlg, id) == BST_CHECKED;
}

void LoadControls(HWND dlg)
{
    ComboBox_SetCurSel(GetDlgItem(dlg, IDC_THEME), g_s.theme);
    SetDlgItemTextW(dlg, IDC_FONT, g_s.fontName.c_str());
    SendDlgItemMessageW(dlg, IDC_TEXTSIZE, TBM_SETPOS, TRUE, g_s.textSize);
    SendDlgItemMessageW(dlg, IDC_DISPLAY, TBM_SETPOS, TRUE, g_s.displaySeconds);
    Check(dlg, IDC_TEASER, g_s.showTeaser);
    Check(dlg, IDC_QRCODE, g_s.showQr);
    Check(dlg, IDC_ANIMBG, g_s.animatedBackground);
    Check(dlg, IDC_STATUSBAR, g_s.statusBar);
    HWND mon = GetDlgItem(dlg, IDC_MONITOR);
    int monSel = g_s.monitorMode == MON_SPECIFIC ? 2 + g_s.monitorIndex : g_s.monitorMode;
    if (monSel >= ComboBox_GetCount(mon)) monSel = 0;
    ComboBox_SetCurSel(mon, monSel);
    Check(dlg, IDC_SAMEONALL, g_s.sameOnAll);
    Check(dlg, IDC_INTERACTIVE, g_s.interactive);
    ComboBox_SetCurSel(GetDlgItem(dlg, IDC_REFRESH), IndexOf(kRefreshChoices, kRefreshChoiceCount, g_s.refreshMinutes));
    ComboBox_SetCurSel(GetDlgItem(dlg, IDC_MAXAGE), IndexOf(kMaxAgeChoices, kMaxAgeChoiceCount, g_s.maxAgeDays));
    SendDlgItemMessageW(dlg, IDC_RATIO, TBM_SETPOS, TRUE, g_s.goodShare / 5);
    Check(dlg, IDC_NOTICES, g_s.onlineNotices);
    Check(dlg, IDC_SKIPNOTEXT, g_s.skipWithoutText);
    SetDlgItemTextW(dlg, IDC_BLOCKED, ToCrLf(g_s.blockedWords).c_str());
    SetDlgItemTextW(dlg, IDC_BLOCKED2, ToCrLf(g_s.blockedNewsWords).c_str());
    FillFeeds(dlg);
    UpdateTrackLabels(dlg);
}

void ReadControls(HWND dlg)
{
    g_s.theme = std::max(0, ComboBox_GetCurSel(GetDlgItem(dlg, IDC_THEME)));
    wchar_t font[LF_FACESIZE] = {};
    GetDlgItemTextW(dlg, IDC_FONT, font, LF_FACESIZE);
    g_s.fontName = Trim(font);
    if (g_s.fontName.empty()) g_s.fontName = L"Segoe UI";
    g_s.textSize = static_cast<int>(SendDlgItemMessageW(dlg, IDC_TEXTSIZE, TBM_GETPOS, 0, 0));
    g_s.displaySeconds = static_cast<int>(SendDlgItemMessageW(dlg, IDC_DISPLAY, TBM_GETPOS, 0, 0));
    g_s.showTeaser = Checked(dlg, IDC_TEASER);
    g_s.showQr = Checked(dlg, IDC_QRCODE);
    g_s.animatedBackground = Checked(dlg, IDC_ANIMBG);
    g_s.statusBar = Checked(dlg, IDC_STATUSBAR);
    int mon = std::max(0, ComboBox_GetCurSel(GetDlgItem(dlg, IDC_MONITOR)));
    if (mon < 2) {
        g_s.monitorMode = mon;
        g_s.monitorIndex = 0;
    } else {
        g_s.monitorMode = MON_SPECIFIC;
        g_s.monitorIndex = mon - 2;
    }
    g_s.sameOnAll = Checked(dlg, IDC_SAMEONALL);
    g_s.interactive = Checked(dlg, IDC_INTERACTIVE);
    g_s.refreshMinutes = kRefreshChoices[std::max(0, ComboBox_GetCurSel(GetDlgItem(dlg, IDC_REFRESH)))];
    g_s.maxAgeDays = kMaxAgeChoices[std::max(0, ComboBox_GetCurSel(GetDlgItem(dlg, IDC_MAXAGE)))];
    g_s.goodShare = static_cast<int>(SendDlgItemMessageW(dlg, IDC_RATIO, TBM_GETPOS, 0, 0)) * 5;
    g_s.onlineNotices = Checked(dlg, IDC_NOTICES);
    g_s.skipWithoutText = Checked(dlg, IDC_SKIPNOTEXT);
    g_s.blockedWords = GetEditText(dlg, IDC_BLOCKED);
    g_s.blockedNewsWords = GetEditText(dlg, IDC_BLOCKED2);
    HWND lang = GetDlgItem(dlg, IDC_LANGUAGE);
    int li = static_cast<int>(ComboBox_GetItemData(lang, ComboBox_GetCurSel(lang)));
    g_s.language = (li >= 0 && li < static_cast<int>(g_langs.size())) ? g_langs[li].code : L"";
    ReadFeedChecks(dlg);
    g_s.feedsInitialized = true;
}

// Sets all texts of the dialog in the current language and reloads the controls from g_s.
void ApplyLanguage(HWND dlg)
{
    SetWindowTextW(dlg, Format(Tr(L"title").c_str(), VER_STRING_W).c_str());
    ApplyTexts(dlg, kMainTexts);
    FillLocalizedCombos(dlg);
    LoadControls(dlg);
    g_tipMain = CreateTips(dlg, g_tipMain, kMainTips);
}

void RunTest(HWND dlg)
{
    ReadControls(dlg);
    g_s.Save(true);   // the test run reads the "Test" key (/test) - the real settings stay untouched
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" /s /test";
    STARTUPINFOW si{ sizeof(si) };
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

HRESULT CALLBACK AboutProc(HWND wnd, UINT msg, WPARAM, LPARAM lp, LONG_PTR)
{
    if (msg == TDN_HYPERLINK_CLICKED)
        ShellExecuteW(wnd, L"open", reinterpret_cast<const wchar_t*>(lp), nullptr, nullptr, SW_SHOWNORMAL);
    return S_OK;
}

// About window. The first line of the text is the heading; the project address in it becomes a link, the
// address of the website is added below.
void ShowAbout(HWND dlg)
{
    std::wstring text = Format(Tr(L"about.text").c_str(), VER_STRING_W);
    std::wstring title = Tr(L"about.title");
    size_t eol = text.find(L'\n');
    std::wstring heading = L"FixSomeBits " + text.substr(0, eol);
    std::wstring body = eol == std::wstring::npos ? L"" : text.substr(eol + 1);
    const std::wstring url = L"https://github.com/fixsomebits/GoodNewsScreenSaver";
    size_t pos = body.find(url);
    if (pos != std::wstring::npos)
        body.replace(pos, url.size(), L"<a href=\"" + url + L"\">" + url.substr(8) + L"</a>\n"
                                      L"<a href=\"https://www.fixsomebits.net\">www.fixsomebits.net</a>");

    TASKDIALOGCONFIG tc{};
    tc.cbSize = sizeof(tc);
    tc.hwndParent = dlg;
    tc.hInstance = GetModuleHandleW(nullptr);
    tc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    tc.dwCommonButtons = TDCBF_OK_BUTTON;
    tc.pszWindowTitle = title.c_str();
    tc.pszMainIcon = MAKEINTRESOURCEW(IDI_APP);
    tc.pszMainInstruction = heading.c_str();
    tc.pszContent = body.c_str();
    tc.pfCallback = AboutProc;
    tc.cxWidth = 280;
    if (FAILED(TaskDialogIndirect(&tc, nullptr, nullptr, nullptr)))
        MessageBoxW(dlg, text.c_str(), title.c_str(), MB_ICONINFORMATION);
}

INT_PTR CALLBACK ConfigProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_INITDIALOG: {
        g_dlg = dlg;
        HICON icon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDI_APP));
        SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
        SendMessageW(dlg, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        SendDlgItemMessageW(dlg, IDC_TEXTSIZE, TBM_SETRANGE, TRUE, MAKELPARAM(1, 10));
        SendDlgItemMessageW(dlg, IDC_DISPLAY, TBM_SETRANGE, TRUE, MAKELPARAM(6, 60));
        SendDlgItemMessageW(dlg, IDC_DISPLAY, TBM_SETTICFREQ, 6, 0);
        SendDlgItemMessageW(dlg, IDC_RATIO, TBM_SETRANGE, TRUE, MAKELPARAM(0, 20));   // steps of 5 %
        SendDlgItemMessageW(dlg, IDC_RATIO, TBM_SETTICFREQ, 5, 0);
        SendDlgItemMessageW(dlg, IDC_RATIO, TBM_SETPAGESIZE, 0, 5);
        FillFonts(dlg);
        CreateCheckImages(dlg);
        SetWindowSubclass(GetDlgItem(dlg, IDC_FEEDS), TreeSubclass, 1, reinterpret_cast<DWORD_PTR>(dlg));
        SetWindowSubclass(GetDlgItem(dlg, IDC_NEWSFEEDS), TreeSubclass, 1, reinterpret_cast<DWORD_PTR>(dlg));
        ApplyLanguage(dlg);
        return TRUE;
    }
    case WM_DESTROY:
        StopCheck();
        g_dlg = nullptr;
        g_tipMain = nullptr;
        break;
    case WM_HSCROLL:
        UpdateTrackLabels(dlg);
        return TRUE;
    case WM_THEMECHANGED:
    case WM_SYSCOLORCHANGE:
        CreateCheckImages(dlg);
        break;
    case WM_APP_CHECKED:
        RefreshFeedLabels(dlg);
        return TRUE;
    case WM_APP_CHECKDONE:
        if (g_checkThread) {
            CloseHandle(g_checkThread);
            g_checkThread = nullptr;
        }
        g_notices = g_s.onlineNotices ? LoadFeedNotices(false) : std::map<std::wstring, std::wstring>();
        RefreshFeedLabels(dlg);
        EnableWindow(GetDlgItem(dlg, IDC_CHECK), TRUE);
        SetDlgItemTextW(dlg, IDC_CHECK, Tr(L"btn.check").c_str());
        return TRUE;
    case WM_NOTIFY: {
        auto* hdr = reinterpret_cast<NMHDR*>(lp);
        if ((hdr->idFrom == IDC_FEEDS || hdr->idFrom == IDC_NEWSFEEDS) && !g_filling) {
            HWND tv = hdr->hwndFrom;
            if (hdr->code == NM_CLICK) {
                TVHITTESTINFO hit{};
                DWORD pos = GetMessagePos();
                hit.pt = { GET_X_LPARAM(pos), GET_Y_LPARAM(pos) };
                ScreenToClient(tv, &hit.pt);
                HTREEITEM item = TreeView_HitTest(tv, &hit);
                if (item && OnCheckBox(tv, item, hit.pt, hit.flags)) {
                    ToggleTreeItem(dlg, tv, item);
                    SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
            } else if (hdr->code == TVN_ITEMEXPANDINGW || hdr->code == TVN_ITEMEXPANDINGA) {
                // The language groups always stay open (there is no expand button).
                if (reinterpret_cast<NMTREEVIEWW*>(lp)->action & TVE_COLLAPSE) {
                    SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
                    return TRUE;
                }
            } else if (hdr->code == TVN_SELCHANGEDW) {
                g_infoTree = static_cast<int>(hdr->idFrom);
                UpdateFeedInfo(dlg);
            } else if (hdr->code == NM_SETFOCUS) {
                g_infoTree = static_cast<int>(hdr->idFrom);
                UpdateFeedInfo(dlg);
            }
        }
        break;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_LANGUAGE:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                ReadControls(dlg);   // keep everything the user changed so far
                SetLanguage(g_s.language);
                ApplyLanguage(dlg);
            }
            return TRUE;
        case IDC_MAXAGE:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                g_s.maxAgeDays = kMaxAgeChoices[std::max(0, ComboBox_GetCurSel(GetDlgItem(dlg, IDC_MAXAGE)))];
                RefreshFeedLabels(dlg);   // "inactive" depends on the maximum age
            }
            return TRUE;
        case IDC_ALL:
        case IDC_NONE:
            SetAllFeeds(dlg, IDC_FEEDS, LOWORD(wp) == IDC_ALL);
            return TRUE;
        case IDC_ALL2:
        case IDC_NONE2:
            SetAllFeeds(dlg, IDC_NEWSFEEDS, LOWORD(wp) == IDC_ALL2);
            return TRUE;
        case IDC_CUSTOM:
        case IDC_CUSTOM2: {
            ReadFeedChecks(dlg);
            bool general = LOWORD(wp) == IDC_CUSTOM2;
            std::wstring& target = general ? g_s.customNewsFeeds : g_s.customFeeds;
            CustomList list{ target, general };
            if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_CUSTOM), dlg, CustomProc,
                                reinterpret_cast<LPARAM>(&list)) == IDOK) {
                std::set<std::wstring> before;
                for (const auto& f : ParseCustomFeeds(target, general)) before.insert(f.id);
                target = list.text;
                g_feeds = g_s.AllFeeds();
                for (const auto& f : ParseCustomFeeds(target, general))   // new custom feeds are switched on
                    if (!before.count(f.id)) g_s.SetFeedEnabled(f.id, true);
                FillFeeds(dlg);
            }
            return TRUE;
        }
        case IDC_CHECK:
            StartCheck(dlg);
            return TRUE;
        case IDC_ABOUT:
            ShowAbout(dlg);
            return TRUE;
        case IDC_DEFAULTS: {
            Settings d;
            d.language = g_s.language;         // the language is not a "look" setting - keep it
            d.customFeeds = g_s.customFeeds;   // nor are the user's own feeds (they stay switched on or off)
            d.customNewsFeeds = g_s.customNewsFeeds;
            d.InitDefaultFeeds();
            for (const auto& f : d.AllFeeds())
                if (!f.builtIn && g_s.IsFeedEnabled(f.id)) d.SetFeedEnabled(f.id, true);
            g_s = d;
            g_feeds = g_s.AllFeeds();
            LoadControls(dlg);
            return TRUE;
        }
        case IDC_TEST:
            RunTest(dlg);
            return TRUE;
        case IDOK:
            ReadControls(dlg);
            g_s.Save(false);
            EndDialog(dlg, IDOK);
            return TRUE;
        case IDCANCEL:
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

}  // namespace

int ShowConfigDialog(HWND parent)
{
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_WIN95_CLASSES | ICC_BAR_CLASSES | ICC_TREEVIEW_CLASSES };
    InitCommonControlsEx(&icc);
    g_s.Load(false);
    g_langs = AvailableLanguages();
    SetLanguage(g_s.language);
    g_feeds = g_s.AllFeeds();
    g_notices = g_s.onlineNotices ? LoadFeedNotices(false) : std::map<std::wstring, std::wstring>();
    g_monoFont = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_CONFIG), parent, ConfigProc, 0);
    if (g_monoFont) DeleteObject(g_monoFont);
    g_monoFont = nullptr;
    if (g_checkImages) ImageList_Destroy(g_checkImages);
    g_checkImages = nullptr;
    return 0;
}
