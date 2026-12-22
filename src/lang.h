// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// User interface languages. The language files (lang/*.txt) are embedded as RCDATA resources named
// LANG_<CODE>; every resource with such a name is offered automatically.
#pragma once

#include "common.h"

struct LangInfo {
    std::wstring code;   // e.g. "de"
    std::wstring name;   // native name, e.g. "Deutsch"
};

std::vector<LangInfo> AvailableLanguages();   // sorted by native name
std::wstring SystemLanguageCode();             // UI language of Windows if available, else "en"
void SetLanguage(const std::wstring& code);    // "" = automatic (system language)
std::wstring CurrentLanguageCode();
bool HasText(const wchar_t* key);
std::wstring Tr(const wchar_t* key);           // translated text (falls back to English, then the key)
std::wstring Tr(const std::wstring& key);
