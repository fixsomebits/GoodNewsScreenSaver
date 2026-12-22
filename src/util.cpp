// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.

#include "common.h"

#include <cstdarg>
#include <cwctype>
#include <shlobj.h>

std::mt19937& Rng()
{
    static std::mt19937 rng(static_cast<unsigned>(GetTickCount64() ^ (GetCurrentProcessId() << 16)));
    return rng;
}

double Rand01()
{
    return std::uniform_real_distribution<double>(0.0, 1.0)(Rng());
}

double RandRange(double lo, double hi)
{
    return lo + (hi - lo) * Rand01();
}

int RandInt(int lo, int hi)
{
    if (hi <= lo) return lo;
    return std::uniform_int_distribution<int>(lo, hi)(Rng());
}

D2D1_COLOR_F ColorRGB(uint32_t rgb, float a)
{
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a);
}

D2D1_COLOR_F ColorLerp(const D2D1_COLOR_F& a, const D2D1_COLOR_F& b, float t)
{
    return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
}

D2D1_COLOR_F WithAlpha(D2D1_COLOR_F c, float a)
{
    c.a = a;
    return c;
}

std::wstring Utf8ToWide(const char* s, size_t len)
{
    if (len == 0) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s, static_cast<int>(len), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, static_cast<int>(len), &w[0], n);
    return w;
}

std::string WideToUtf8(const std::wstring& s)
{
    if (s.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    std::string r(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &r[0], n, nullptr, nullptr);
    return r;
}

std::wstring Trim(const std::wstring& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (std::iswspace(s[a]) || s[a] == 0xA0)) ++a;
    while (b > a && (std::iswspace(s[b - 1]) || s[b - 1] == 0xA0)) --b;
    return s.substr(a, b - a);
}

std::wstring Format(const wchar_t* fmt, ...)
{
    wchar_t buf[2048];
    va_list ap;
    va_start(ap, fmt);
    _vsnwprintf_s(buf, _countof(buf), _TRUNCATE, fmt, ap);
    va_end(ap);
    return buf;
}

std::wstring ToLower(std::wstring s)
{
    if (!s.empty())
        LCMapStringEx(LOCALE_NAME_INVARIANT, LCMAP_LOWERCASE, s.c_str(), static_cast<int>(s.size()), &s[0],
                      static_cast<int>(s.size()), nullptr, nullptr, 0);
    return s;
}

std::vector<std::wstring> SplitLines(const std::wstring& text)
{
    std::vector<std::wstring> lines;
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(pos, end - pos));
        if (!line.empty()) lines.push_back(line);
        pos = end + 1;
    }
    return lines;
}

bool ReadBinaryFile(const std::wstring& path, std::string& out, size_t maxSize)
{
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0,
                           nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || static_cast<unsigned long long>(size.QuadPart) > maxSize) {
        CloseHandle(h);
        return false;
    }
    out.assign(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    BOOL ok = out.empty() ? TRUE : ReadFile(h, &out[0], static_cast<DWORD>(out.size()), &read, nullptr);
    CloseHandle(h);
    if (!ok) return false;
    out.resize(read);
    return true;
}

bool WriteBinaryFile(const std::wstring& path, const std::string& data)
{
    // Write to a temporary file first, so a reader never sees a half written file.
    std::wstring tmp = path + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = data.empty() ? TRUE : WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(h);
    if (!ok || written != data.size()) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

bool ReadTextFile(const std::wstring& path, std::wstring& out)
{
    std::string data;
    if (!ReadBinaryFile(path, data, 16 * 1024 * 1024)) return false;
    size_t off = (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xEF &&
                  static_cast<unsigned char>(data[1]) == 0xBB && static_cast<unsigned char>(data[2]) == 0xBF) ? 3 : 0;
    out = Utf8ToWide(data.data() + off, data.size() - off);
    return true;
}

bool WriteTextFile(const std::wstring& path, const std::wstring& text)
{
    // Normalize line endings to CRLF so that Notepad users are happy.
    std::wstring norm;
    norm.reserve(text.size() + 64);
    for (wchar_t c : text) {
        if (c == L'\r') continue;
        if (c == L'\n') norm += L"\r\n";
        else norm += c;
    }
    return WriteBinaryFile(path, WideToUtf8(norm));
}

std::wstring LocalAppDataDir()
{
    wchar_t path[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path))) return L".";
    std::wstring dir = std::wstring(path) + L"\\" APP_NAME;
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

std::wstring CacheDir()
{
    std::wstring dir = LocalAppDataDir() + L"\\cache";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

long long UnixNow()
{
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    return static_cast<long long>(u.QuadPart / 10000000ULL) - 11644473600LL;
}

// Howard Hinnant's algorithm (proleptic Gregorian calendar).
long long DaysFromCivil(int y, unsigned m, unsigned d)
{
    y -= m <= 2;
    const long long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + static_cast<long long>(doe) - 719468;
}

bool IsWebUrl(const std::wstring& url)
{
    if (url.size() > 2000) return false;
    std::wstring lower = ToLower(url.substr(0, 8));
    bool ok = lower.compare(0, 7, L"http://") == 0 || lower.compare(0, 8, L"https://") == 0;
    if (!ok) return false;
    for (wchar_t c : url)
        if (c <= 0x20 || c == 0x7F || c == L'"' || c == L'<' || c == L'>') return false;
    return url.find(L"://") + 3 < url.size();
}

std::wstring UrlHost(const std::wstring& url)
{
    size_t p = url.find(L"://");
    if (p == std::wstring::npos) return std::wstring();
    p += 3;
    size_t e = url.find_first_of(L"/?#", p);
    std::wstring host = url.substr(p, e == std::wstring::npos ? std::wstring::npos : e - p);
    size_t at = host.rfind(L'@');
    if (at != std::wstring::npos) host = host.substr(at + 1);
    size_t colon = host.find(L':');
    if (colon != std::wstring::npos) host = host.substr(0, colon);
    host = ToLower(host);
    if (host.compare(0, 4, L"www.") == 0) host = host.substr(4);
    return host;
}
