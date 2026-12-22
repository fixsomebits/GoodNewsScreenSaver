// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// Screen saver runtime: one window per monitor (or the preview window), frame loop, exit handling and the
// interactive mode ("do not close on mouse movement"): the mouse shows buttons, a click on the headline (or the
// QR code or "Open article") closes the screen saver and opens the article in the default browser.

#include "saver.h"

#include <algorithm>
#include <memory>
#include <mmsystem.h>
#include <shellapi.h>
#include <windowsx.h>

#include "lang.h"
#include "news_view.h"

SaverContext* g_ctx = nullptr;

namespace {

const wchar_t kWndClass[] = L"GoodNewsScreenSaverWindow";
const ULONGLONG kOverlayMs = 4000;   // buttons and cursor disappear after 4 s without mouse movement

std::vector<std::unique_ptr<NewsView>> g_views;
POINT g_startCursor{};
POINT g_lastCursor{};
ULONGLONG g_startTick = 0;
bool g_quit = false;
bool g_displayOff = false;   // monitor switched off by the power plan: nothing is drawn until it is on again

// Power setting notifications for the display state (defined here to avoid initguid/libuuid differences).
// GUID_CONSOLE_DISPLAY_STATE (Windows 8 and later), GUID_MONITOR_POWER_ON (Windows 7).
const GUID kGuidConsoleDisplayState = { 0x6fe69556, 0x704a, 0x47a0, { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };
const GUID kGuidMonitorPowerOn = { 0x02731015, 0x4510, 0x4526, { 0x99, 0xe6, 0xe5, 0xa1, 0x7e, 0xbd, 0x1a, 0xea } };

void Quit()
{
    g_quit = true;
    PostQuitMessage(0);
}

void RequestQuit()
{
    if (g_ctx && g_ctx->preview) return;
    if (GetTickCount64() - g_startTick < 600) return;   // ignore events while the windows appear
    Quit();
}

NewsView* FindView(HWND hwnd)
{
    for (auto& v : g_views)
        if (v->Hwnd() == hwnd) return v.get();
    return nullptr;
}

void OpenArticle(NewsView* v)
{
    std::wstring url = v ? v->CurrentLink() : std::wstring();
    if (!IsWebUrl(url)) return;
    g_ctx->openUrl = url;
    Quit();
}

void UpdateHover(HWND hwnd)
{
    POINT p;
    GetCursorPos(&p);
    for (auto& v : g_views) v->SetHover(NewsView::HIT_NONE);
    NewsView* v = FindView(hwnd);
    if (!v || !g_ctx->OverlayVisible()) return;
    ScreenToClient(hwnd, &p);
    v->SetHover(v->HitTest(static_cast<float>(p.x), static_cast<float>(p.y)));
}

LRESULT HandleInteractive(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, bool& handled)
{
    handled = true;
    NewsView* v = FindView(hwnd);
    switch (msg) {
    case WM_MOUSEMOVE: {
        POINT p;
        GetCursorPos(&p);
        if (std::abs(p.x - g_lastCursor.x) > 2 || std::abs(p.y - g_lastCursor.y) > 2) {
            g_lastCursor = p;
            if (GetTickCount64() - g_startTick > 600) g_ctx->lastMouseMove = GetTickCount64();
        }
        UpdateHover(hwnd);
        return 0;
    }
    case WM_SETCURSOR: {
        if (!g_ctx->OverlayVisible()) {
            SetCursor(nullptr);
            return TRUE;
        }
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(hwnd, &p);
        bool link = v && v->HitTest(static_cast<float>(p.x), static_cast<float>(p.y)) != NewsView::HIT_NONE;
        SetCursor(LoadCursorW(nullptr, link ? IDC_HAND : IDC_ARROW));
        return TRUE;
    }
    case WM_LBUTTONDOWN: {
        g_ctx->lastMouseMove = GetTickCount64();
        if (!v) return 0;
        switch (v->HitTest(static_cast<float>(GET_X_LPARAM(lp)), static_cast<float>(GET_Y_LPARAM(lp)))) {
        case NewsView::HIT_ARTICLE: OpenArticle(v); break;
        case NewsView::HIT_PREV: v->Step(-1); break;
        case NewsView::HIT_NEXT: v->Step(1); break;
        case NewsView::HIT_CLOSE: RequestQuit(); break;
        default: break;   // a click somewhere else only shows the buttons
        }
        UpdateHover(hwnd);
        return 0;
    }
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        g_ctx->lastMouseMove = GetTickCount64();
        return 0;
    case WM_MOUSEWHEEL: {
        g_ctx->lastMouseMove = GetTickCount64();
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        NewsView* target = FindView(WindowFromPoint(p));
        if (!target) target = v;
        if (target) target->Step(delta > 0 ? -1 : 1);
        return 0;
    }
    case WM_KEYDOWN:
        switch (wp) {
        case VK_LEFT:
        case VK_RIGHT: {
            // the monitor under the mouse, or all monitors
            POINT p;
            GetCursorPos(&p);
            NewsView* target = FindView(WindowFromPoint(p));
            int dir = wp == VK_LEFT ? -1 : 1;
            if (target) target->Step(dir);
            else
                for (auto& view : g_views) view->Step(dir);
            return 0;
        }
        case VK_RETURN: {
            POINT p;
            GetCursorPos(&p);
            NewsView* target = FindView(WindowFromPoint(p));
            OpenArticle(target ? target : (g_views.empty() ? nullptr : g_views.front().get()));
            return 0;
        }
        case VK_SHIFT:
        case VK_CONTROL:
        case VK_MENU:
            return 0;
        default:
            RequestQuit();
            return 0;
        }
    default:
        handled = false;
        return 0;
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_ctx && g_ctx->interactive && !g_ctx->preview) {
        bool handled = false;
        LRESULT r = HandleInteractive(hwnd, msg, wp, lp, handled);
        if (handled) return r;
    }
    switch (msg) {
    case WM_SETCURSOR:
        if (!g_ctx->preview) {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_MOUSEMOVE:
        if (!g_ctx->preview) {
            POINT p;
            GetCursorPos(&p);
            if (std::abs(p.x - g_startCursor.x) > 8 || std::abs(p.y - g_startCursor.y) > 8) RequestQuit();
        }
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
    case WM_MOUSEWHEEL:
        RequestQuit();
        return 0;
    case WM_ACTIVATEAPP:
        if (!wp) RequestQuit();
        return 0;
    case WM_SYSCOMMAND:
        // No second screen saver. SC_MONITORPOWER must reach DefWindowProc: Windows sends it when the display
        // timeout of the power plan has expired - swallowing it keeps the monitor on forever.
        if ((wp & 0xFFF0) == SC_SCREENSAVE) return 0;
        break;
    case WM_POWERBROADCAST:
        if (wp == PBT_POWERSETTINGCHANGE) {
            const auto* ps = reinterpret_cast<const POWERBROADCAST_SETTING*>(lp);
            if (ps && ps->DataLength >= sizeof(DWORD) &&
                (IsEqualGUID(ps->PowerSetting, kGuidConsoleDisplayState) ||
                 IsEqualGUID(ps->PowerSetting, kGuidMonitorPowerOn)))
                g_displayOff = *reinterpret_cast<const DWORD*>(ps->Data) == 0;   // 0 = off, 1 = on, 2 = dimmed
        }
        return TRUE;
    case WM_SIZE:
        if (NewsView* v = FindView(hwnd)) v->OnResize();
        return 0;
    case WM_ERASEBKGND:
        if (!FindView(hwnd)) break;   // unused monitors: let Windows paint them black (class brush)
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_CLOSE:
        Quit();
        return 0;
    case WM_DESTROY:
        if (g_ctx->preview) Quit();
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

struct MonitorList {
    std::vector<RECT> rects;
    int primary = 0;
};

BOOL CALLBACK EnumMonitorProc(HMONITOR mon, HDC, LPRECT, LPARAM lp)
{
    auto* list = reinterpret_cast<MonitorList*>(lp);
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    if (mi.dwFlags & MONITORINFOF_PRIMARY) list->primary = static_cast<int>(list->rects.size());
    list->rects.push_back(mi.rcMonitor);
    return TRUE;
}

}  // namespace

bool SaverContext::GetItem(int slot, int seq, NewsItem& out)
{
    if (store && store->Version() != pickerVersion) {
        pickerVersion = store->Version();
        picker.Rebuild(store->Items(), settings);
    }
    if (!settings.sameOnAll || preview) return picker.Next(out);
    (void)slot;
    auto it = shared.find(seq);
    if (it != shared.end()) {
        out = it->second;
        return true;
    }
    if (!picker.Next(out)) return false;
    shared[seq] = out;
    if (shared.size() > 64) shared.erase(shared.begin());
    return true;
}

bool SaverContext::OverlayVisible() const
{
    return interactive && !preview && lastMouseMove != 0 && GetTickCount64() - lastMouseMove < kOverlayMs;
}

int RunSaver(const SaverOptions& options)
{
    SaverContext ctx;
    g_ctx = &ctx;
    ctx.preview = options.preview;
    ctx.settings.Load(options.test);
    SetLanguage(ctx.settings.language);
    ctx.settings.ResolveRandomTheme();
    ctx.interactive = ctx.settings.interactive && !options.preview;
    ctx.store = new NewsStore();
    ctx.store->Start(ctx.settings, !options.preview && !options.offline);
    ctx.pickerVersion = ctx.store->Version();
    ctx.picker.Rebuild(ctx.store->Items(), ctx.settings);

    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &ctx.d2d)) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&ctx.dw)))) {
        if (!options.preview) MessageBoxW(nullptr, L"Direct2D/DirectWrite is not available.", APP_NAME, MB_ICONERROR);
        if (ctx.store->Stop()) delete ctx.store;
        g_ctx = nullptr;
        return 1;
    }

    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{ sizeof(wc) };
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
    wc.hCursor = nullptr;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kWndClass;
    RegisterClassExW(&wc);

    GetCursorPos(&g_startCursor);
    g_lastCursor = g_startCursor;
    g_startTick = GetTickCount64();
    g_quit = false;

    if (options.preview) {
        RECT rc;
        GetClientRect(options.parent, &rc);
        HWND hwnd = CreateWindowExW(0, kWndClass, APP_NAME, WS_CHILD | WS_VISIBLE, 0, 0, rc.right, rc.bottom,
                                    options.parent, nullptr, inst, nullptr);
        if (hwnd) g_views.push_back(std::make_unique<NewsView>(hwnd, 0, true));
    } else {
        MonitorList list;
        EnumDisplayMonitors(nullptr, nullptr, EnumMonitorProc, reinterpret_cast<LPARAM>(&list));
        if (list.rects.empty()) {
            RECT r{ 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN) };
            list.rects.push_back(r);
        }
        std::vector<int> use;
        const Settings& s = ctx.settings;
        if (s.monitorMode == MON_PRIMARY) use.push_back(list.primary);
        else if (s.monitorMode == MON_SPECIFIC)
            use.push_back(s.monitorIndex < static_cast<int>(list.rects.size()) ? s.monitorIndex : list.primary);
        else
            for (size_t i = 0; i < list.rects.size(); ++i) use.push_back(static_cast<int>(i));

        // Monitors that do not show the screen saver are blacked out.
        for (size_t i = 0; i < list.rects.size(); ++i) {
            const RECT& r = list.rects[i];
            bool active = std::find(use.begin(), use.end(), static_cast<int>(i)) != use.end();
            HWND hwnd = CreateWindowExW(WS_EX_TOPMOST, kWndClass, APP_NAME, WS_POPUP | WS_VISIBLE, r.left, r.top,
                                        r.right - r.left, r.bottom - r.top, nullptr, nullptr, inst, nullptr);
            if (hwnd && active)
                g_views.push_back(std::make_unique<NewsView>(hwnd, static_cast<int>(g_views.size()), false));
        }
        if (!g_views.empty()) SetForegroundWindow(g_views.front()->Hwnd());
    }

    // Find out when the power plan switches the monitor off, to stop drawing meanwhile.
    HPOWERNOTIFY powerNotify = nullptr;
    g_displayOff = false;
    if (!options.preview && !g_views.empty()) {
        HWND h = g_views.front()->Hwnd();
        powerNotify = RegisterPowerSettingNotification(h, &kGuidConsoleDisplayState, DEVICE_NOTIFY_WINDOW_HANDLE);
        if (!powerNotify)
            powerNotify = RegisterPowerSettingNotification(h, &kGuidMonitorPowerOn, DEVICE_NOTIFY_WINDOW_HANDLE);
    }

    timeBeginPeriod(1);
    LARGE_INTEGER freq, start, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&start);
    double last = 0;
    const double frame = 1.0 / 60.0;
    MSG msg;
    while (!g_quit) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                g_quit = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (g_quit) break;
        if (g_displayOff) {
            // Monitor is off: no drawing, just wait for messages (input ends the screen saver as usual).
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 500, QS_ALLINPUT);
            QueryPerformanceCounter(&now);
            last = static_cast<double>(now.QuadPart - start.QuadPart) / freq.QuadPart;
            continue;
        }
        // New news from the background thread?
        if (ctx.store->Version() != ctx.pickerVersion) {
            ctx.pickerVersion = ctx.store->Version();
            ctx.picker.Rebuild(ctx.store->Items(), ctx.settings);
        }
        QueryPerformanceCounter(&now);
        double t = static_cast<double>(now.QuadPart - start.QuadPart) / freq.QuadPart;
        double dt = std::min(0.1, t - last);
        last = t;
        for (auto& v : g_views) v->Frame(t, dt);

        QueryPerformanceCounter(&now);
        double spent = static_cast<double>(now.QuadPart - start.QuadPart) / freq.QuadPart - t;
        if (spent < frame) Sleep(static_cast<DWORD>((frame - spent) * 1000.0));
    }
    timeEndPeriod(1);
    if (powerNotify) UnregisterPowerSettingNotification(powerNotify);

    std::vector<HWND> windows;
    for (auto& v : g_views) windows.push_back(v->Hwnd());
    g_views.clear();
    if (!options.preview) {
        // Close all windows (also the black ones) before the browser opens, so it comes to the front.
        HWND w = nullptr;
        while ((w = FindWindowExW(nullptr, w, kWndClass, nullptr)) != nullptr) {
            if (GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId()) {
                DestroyWindow(w);
                w = nullptr;
            }
        }
    }
    if (!ctx.openUrl.empty() && IsWebUrl(ctx.openUrl)) {
        AllowSetForegroundWindow(ASFW_ANY);
        ShellExecuteW(nullptr, L"open", ctx.openUrl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    if (ctx.store->Stop()) delete ctx.store;   // else: a download still runs - the process ends anyway
    ctx.store = nullptr;
    SafeRelease(ctx.dw);
    SafeRelease(ctx.d2d);
    g_ctx = nullptr;
    return 0;
}
