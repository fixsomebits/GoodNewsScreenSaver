// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
#pragma once

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <cstdint>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "resource.h"

#define APP_NAME L"GoodNewsScreenSaver"
#define APP_URL L"https://github.com/fixsomebits/GoodNewsScreenSaver"

template <class T> inline void SafeRelease(T*& p)
{
    if (p) { p->Release(); p = nullptr; }
}

std::mt19937& Rng();
double Rand01();                         // [0, 1)
double RandRange(double lo, double hi);  // [lo, hi)
int RandInt(int lo, int hi);             // [lo, hi] inclusive

D2D1_COLOR_F ColorRGB(uint32_t rgb, float a = 1.0f);   // 0xRRGGBB
D2D1_COLOR_F ColorLerp(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t);
D2D1_COLOR_F WithAlpha(D2D1_COLOR_F c, float a);

std::wstring Utf8ToWide(const char* s, size_t len);
std::string WideToUtf8(const std::wstring& s);
std::wstring Trim(const std::wstring& s);
std::wstring Format(const wchar_t* fmt, ...);
std::wstring ToLower(std::wstring s);
std::vector<std::wstring> SplitLines(const std::wstring& text);   // trimmed, empty lines removed

// Reads a whole UTF-8 text file (BOM tolerated). Returns false if the file cannot be read.
bool ReadTextFile(const std::wstring& path, std::wstring& out);
bool WriteTextFile(const std::wstring& path, const std::wstring& text);
bool ReadBinaryFile(const std::wstring& path, std::string& out, size_t maxSize);
bool WriteBinaryFile(const std::wstring& path, const std::string& data);

std::wstring LocalAppDataDir();   // %LOCALAPPDATA%\GoodNewsScreenSaver (created on demand)
std::wstring CacheDir();          // ...\cache (created on demand)

long long UnixNow();                                  // seconds since 1970-01-01 UTC
long long DaysFromCivil(int y, unsigned m, unsigned d);   // days since 1970-01-01

// Only http:// and https:// links are opened or shown as QR code.
bool IsWebUrl(const std::wstring& url);
std::wstring UrlHost(const std::wstring& url);       // "www.example.org" -> "example.org"
