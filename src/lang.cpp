// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "lang.h"

#include <algorithm>
#include <cwctype>
#include <map>

namespace {

using Table = std::map<std::wstring, std::wstring>;

Table g_english;
Table g_current;
std::wstring g_code = L"en";
bool g_init = false;

std::wstring Lower(std::wstring s)
{
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

BOOL CALLBACK EnumNamesProc(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR lp)
{
    if (IS_INTRESOURCE(name)) return TRUE;
    std::wstring n = name;
    if (n.size() > 5 && _wcsnicmp(n.c_str(), L"LANG_", 5) == 0)
        reinterpret_cast<std::vector<std::wstring>*>(lp)->push_back(Lower(n.substr(5)));
    return TRUE;
}

std::vector<std::wstring> LanguageCodes()
{
    std::vector<std::wstring> codes;
    EnumResourceNamesW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(10) /* RT_RCDATA */, EnumNamesProc,
                       reinterpret_cast<LONG_PTR>(&codes));
    return codes;
}

bool LoadTable(const std::wstring& code, Table& out)
{
    out.clear();
    std::wstring res = L"LANG_" + code;
    for (auto& c : res) c = static_cast<wchar_t>(std::towupper(c));
    HMODULE mod = GetModuleHandleW(nullptr);
    HRSRC r = FindResourceW(mod, res.c_str(), MAKEINTRESOURCEW(10));
    if (!r) return false;
    HGLOBAL h = LoadResource(mod, r);
    DWORD size = SizeofResource(mod, r);
    const char* data = h ? static_cast<const char*>(LockResource(h)) : nullptr;
    if (!data || !size) return false;
    if (size >= 3 && static_cast<unsigned char>(data[0]) == 0xEF) { data += 3; size -= 3; }
    std::wstring text = Utf8ToWide(data, size);

    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == L'#') continue;
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = Trim(line.substr(0, eq));
        std::wstring raw = Trim(line.substr(eq + 1)), value;
        for (size_t i = 0; i < raw.size(); ++i) {
            if (raw[i] == L'\\' && i + 1 < raw.size() && raw[i + 1] == L'n') {
                value += L'\n';
                ++i;
            } else {
                value += raw[i];
            }
        }
        out[key] = value;
    }
    return true;
}

void EnsureInit()
{
    if (g_init) return;
    g_init = true;
    LoadTable(L"en", g_english);
    SetLanguage(L"");
}

}  // namespace

std::vector<LangInfo> AvailableLanguages()
{
    std::vector<LangInfo> list;
    for (const auto& code : LanguageCodes()) {
        Table t;
        if (!LoadTable(code, t)) continue;
        auto it = t.find(L"LANGUAGE_NAME");
        list.push_back({ code, it != t.end() ? it->second : code });
    }
    std::sort(list.begin(), list.end(), [](const LangInfo& a, const LangInfo& b) {
        return CompareStringEx(LOCALE_NAME_INVARIANT, NORM_IGNORECASE, a.name.c_str(), -1, b.name.c_str(), -1,
                               nullptr, nullptr, 0) == CSTR_LESS_THAN;
    });
    return list;
}

std::wstring SystemLanguageCode()
{
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = {};
    LANGID id = GetUserDefaultUILanguage();
    std::wstring code = L"en";
    if (LCIDToLocaleName(MAKELCID(id, SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0) > 0) {
        std::wstring n = name;
        code = Lower(n.substr(0, n.find(L'-')));
        if (code == L"no" || code == L"nn") code = L"nb";   // Norwegian
    }
    auto codes = LanguageCodes();
    return std::find(codes.begin(), codes.end(), code) != codes.end() ? code : L"en";
}

void SetLanguage(const std::wstring& code)
{
    if (!g_init) {
        g_init = true;
        LoadTable(L"en", g_english);
    }
    std::wstring c = code.empty() ? SystemLanguageCode() : Lower(code);
    if (!LoadTable(c, g_current)) {
        c = L"en";
        g_current = g_english;
    }
    g_code = c;
}

std::wstring CurrentLanguageCode()
{
    EnsureInit();
    return g_code;
}

bool HasText(const wchar_t* key)
{
    EnsureInit();
    return g_current.count(key) || g_english.count(key);
}

std::wstring Tr(const wchar_t* key)
{
    EnsureInit();
    auto it = g_current.find(key);
    if (it != g_current.end()) return it->second;
    it = g_english.find(key);
    if (it != g_english.end()) return it->second;
    return key;
}

std::wstring Tr(const std::wstring& key)
{
    return Tr(key.c_str());
}
