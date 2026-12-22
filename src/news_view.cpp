// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
//
// Rendering of one screen: soft animated background, the news card (source, date, headline, teaser, link and
// QR code), status bar and the buttons of the interactive mode.

#include "news_view.h"

#include <algorithm>

#include "../third_party/qrcodegen/qrcodegen.hpp"
#include "lang.h"
#include "saver.h"

namespace {

float Clamp01(double v)
{
    return static_cast<float>(v < 0 ? 0 : (v > 1 ? 1 : v));
}

float Ease(float x)   // smoothstep
{
    return x * x * (3 - 2 * x);
}

std::wstring Upper(const std::wstring& s)
{
    std::wstring r = s;
    if (!r.empty())
        LCMapStringEx(LOCALE_NAME_USER_DEFAULT, LCMAP_UPPERCASE | LCMAP_LINGUISTIC_CASING, s.c_str(),
                      static_cast<int>(s.size()), &r[0], static_cast<int>(r.size()), nullptr, nullptr, 0);
    return r;
}

std::wstring TimeText(const SYSTEMTIME& st)
{
    wchar_t buf[64] = {};
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, nullptr, buf, 64);
    return buf;
}

std::wstring LongDateText(const SYSTEMTIME& st)
{
    wchar_t buf[128] = {};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, &st, nullptr, buf, 128, nullptr);
    return buf;
}

SYSTEMTIME UnixToLocal(long long unix)
{
    ULARGE_INTEGER u;
    u.QuadPart = static_cast<ULONGLONG>((unix + 11644473600LL) * 10000000LL);
    FILETIME ft{ u.LowPart, u.HighPart };
    SYSTEMTIME utc{}, local{};
    FileTimeToSystemTime(&ft, &utc);
    if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) local = utc;
    return local;
}

D2D1_RECT_F Inflate(D2D1_RECT_F r, float d)
{
    return D2D1::RectF(r.left - d, r.top - d, r.right + d, r.bottom + d);
}

bool Inside(const D2D1_RECT_F& r, float x, float y)
{
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

// Small cache for texts that change rarely (status bar, empty screen).
struct CachedText {
    std::wstring text;
    IDWriteTextLayout* layout = nullptr;
    void Release() { SafeRelease(layout); text.clear(); }
};
CachedText g_statusLeft[32], g_statusRight[32], g_emptyTitle[32], g_emptySub[32];

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Slide

void NewsView::Slide::Release()
{
    SafeRelease(meta);
    SafeRelease(head);
    SafeRelease(teaser);
    SafeRelease(host);
    SafeRelease(qrCaption);
    valid = false;
}

// ---------------------------------------------------------------------------------------------------------------
// Construction / resources

NewsView::NewsView(HWND hwnd, int index, bool preview) : hwnd_(hwnd), index_(index), preview_(preview)
{
    theme_ = &g_themes[g_ctx->settings.theme];
    cHead_ = ColorRGB(theme_->headline);
    cText_ = ColorRGB(theme_->text);
    cAccent_ = ColorRGB(theme_->accent);
    cCard_ = theme_->light ? D2D1::ColorF(1, 1, 1, theme_->card) : D2D1::ColorF(0, 0, 0, theme_->card);
    nextPoll_ = 0.2;
    noFeeds_ = g_ctx->settings.EnabledFeeds().empty();
}

NewsView::~NewsView()
{
    cur_.Release();
    old_.Release();
    int i = index_ & 31;
    g_statusLeft[i].Release();
    g_statusRight[i].Release();
    g_emptyTitle[i].Release();
    g_emptySub[i].Release();
    SafeRelease(lblPrev_);
    SafeRelease(lblOpen_);
    SafeRelease(lblNext_);
    SafeRelease(lblClose_);
    SafeRelease(lblHint_);
    ReleaseTextFormats();
    DiscardDeviceResources();
}

bool NewsView::CreateDeviceResources()
{
    if (rt_) return true;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    D2D1_SIZE_U size = D2D1::SizeU(std::max<LONG>(1, rc.right - rc.left), std::max<LONG>(1, rc.bottom - rc.top));
    D2D1_RENDER_TARGET_PROPERTIES props =
        D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.0f, 96.0f);
    D2D1_HWND_RENDER_TARGET_PROPERTIES hprops =
        D2D1::HwndRenderTargetProperties(hwnd_, size, D2D1_PRESENT_OPTIONS_NONE);
    HRESULT hr = g_ctx->d2d->CreateHwndRenderTarget(props, hprops, &rt_);
    if (FAILED(hr)) {
        props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        hr = g_ctx->d2d->CreateHwndRenderTarget(props, hprops, &rt_);
    }
    if (FAILED(hr)) return false;
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt_->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1), &brush_);

    W_ = static_cast<float>(size.width);
    H_ = static_cast<float>(size.height);
    s_ = preview_ ? std::min(W_ / 900.0f, H_ / 560.0f) : std::min(W_ / 1920.0f, H_ / 1080.0f);
    if (!preview_ && H_ > W_) s_ = std::min(W_ / 1080.0f, H_ / 1920.0f) * 1.2f;   // portrait monitor
    s_ = std::max(s_, 0.05f);
    f_ = 0.6f + 0.08f * g_ctx->settings.textSize;   // 1 -> 0.68, 5 -> 1.0, 10 -> 1.4

    D2D1_GRADIENT_STOP stops[2] = { { 0.0f, ColorRGB(theme_->bgTop) }, { 1.0f, ColorRGB(theme_->bgBottom) } };
    ID2D1GradientStopCollection* coll = nullptr;
    if (SUCCEEDED(rt_->CreateGradientStopCollection(stops, 2, &coll))) {
        rt_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(W_ * 0.35f, 0), D2D1::Point2F(W_ * 0.65f, H_)), coll,
            &bg_);
        coll->Release();
    }
    const uint32_t glowColors[2] = { theme_->glow1, theme_->glow2 };
    for (int i = 0; i < 2; ++i) {
        D2D1_GRADIENT_STOP gs[3] = { { 0.0f, ColorRGB(glowColors[i], 0.55f) },
                                     { 0.45f, ColorRGB(glowColors[i], 0.22f) },
                                     { 1.0f, ColorRGB(glowColors[i], 0.0f) } };
        coll = nullptr;
        if (SUCCEEDED(rt_->CreateGradientStopCollection(gs, 3, &coll))) {
            rt_->CreateRadialGradientBrush(
                D2D1::RadialGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(0, 0), 100, 100), coll,
                &glow_[i]);
            coll->Release();
        }
    }

    if (!layoutValid_) {
        CreateTextFormats();
        InitGlows();
        if (cur_.valid) {
            NewsItem it = cur_.item;
            cur_.Release();
            cur_.item = it;
            LayoutSlide(cur_);
        }
        old_.Release();
        LayoutButtons();
        layoutValid_ = true;
    }
    return true;
}

void NewsView::DiscardDeviceResources()
{
    SafeRelease(glow_[0]);
    SafeRelease(glow_[1]);
    SafeRelease(bg_);
    SafeRelease(brush_);
    SafeRelease(rt_);
}

void NewsView::OnResize()
{
    DiscardDeviceResources();
    layoutValid_ = false;
}

void NewsView::ReleaseTextFormats()
{
    SafeRelease(fmtMeta_);
    SafeRelease(fmtHead_);
    SafeRelease(fmtTeaser_);
    SafeRelease(fmtSmall_);
    SafeRelease(fmtStatus_);
    SafeRelease(fmtButton_);
    SafeRelease(fmtBig_);
    SafeRelease(fmtClock_);
}

IDWriteTextFormat* NewsView::MakeFormat(float size, DWRITE_FONT_WEIGHT weight, const std::wstring& family)
{
    IDWriteTextFormat* f = nullptr;
    g_ctx->dw->CreateTextFormat(family.c_str(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                std::max(1.0f, size), L"", &f);
    if (!f && family != L"Segoe UI")
        g_ctx->dw->CreateTextFormat(L"Segoe UI", nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, std::max(1.0f, size), L"", &f);
    return f;
}

void NewsView::CreateTextFormats()
{
    ReleaseTextFormats();
    const std::wstring& font = g_ctx->settings.fontName;
    float s = s_, f = f_;
    fmtMeta_ = MakeFormat(21 * s * f, DWRITE_FONT_WEIGHT_SEMI_BOLD, font);
    fmtHead_ = MakeFormat(58 * s * f, DWRITE_FONT_WEIGHT_BOLD, font);
    fmtTeaser_ = MakeFormat(29 * s * f, DWRITE_FONT_WEIGHT_NORMAL, font);
    fmtSmall_ = MakeFormat(20 * s * f, DWRITE_FONT_WEIGHT_NORMAL, font);
    fmtStatus_ = MakeFormat(std::max(9.0f, 18 * s), DWRITE_FONT_WEIGHT_NORMAL, font);
    fmtButton_ = MakeFormat(std::max(10.0f, 21 * s), DWRITE_FONT_WEIGHT_SEMI_BOLD, font);
    fmtBig_ = MakeFormat(48 * s * f, DWRITE_FONT_WEIGHT_BOLD, font);
    fmtClock_ = MakeFormat(std::max(10.0f, 26 * s), DWRITE_FONT_WEIGHT_SEMI_LIGHT, font);
    for (IDWriteTextFormat* fmt : { fmtHead_, fmtTeaser_, fmtMeta_, fmtSmall_ })
        if (fmt) fmt->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_DEFAULT, 0, 0);
}

IDWriteTextLayout* NewsView::MakeLayout(const std::wstring& s, IDWriteTextFormat* f, float maxW, float maxH)
{
    IDWriteTextLayout* l = nullptr;
    if (f)
        g_ctx->dw->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f, std::max(1.0f, maxW),
                                    std::max(1.0f, maxH), &l);
    return l;
}

// Creates a layout with at most maxLines lines; longer texts are shortened at a word boundary with "...".
IDWriteTextLayout* NewsView::MakeLimited(const std::wstring& s, IDWriteTextFormat* f, float maxW, int maxLines)
{
    IDWriteTextLayout* l = MakeLayout(s, f, maxW);
    if (!l) return nullptr;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    if (static_cast<int>(m.lineCount) <= maxLines) return l;
    l->Release();
    size_t lo = 1, hi = s.size();
    while (lo < hi) {
        size_t mid = (lo + hi + 1) / 2;
        IDWriteTextLayout* c = MakeLayout(ShortenText(s, mid), f, maxW);
        if (!c) break;
        c->GetMetrics(&m);
        c->Release();
        if (static_cast<int>(m.lineCount) <= maxLines) lo = mid;
        else hi = mid - 1;
    }
    return MakeLayout(ShortenText(s, lo), f, maxW);
}

void NewsView::LayoutButtons()
{
    SafeRelease(lblPrev_);
    SafeRelease(lblOpen_);
    SafeRelease(lblNext_);
    SafeRelease(lblClose_);
    SafeRelease(lblHint_);
    if (preview_ || !g_ctx->interactive) return;
    lblPrev_ = MakeLayout(L"\u2039  " + Tr(L"screen.prev"), fmtButton_, 2000);
    lblOpen_ = MakeLayout(Tr(L"screen.open") + L"  \u203A", fmtButton_, 2000);
    lblNext_ = MakeLayout(Tr(L"screen.next") + L"  \u203A", fmtButton_, 2000);
    lblClose_ = nullptr;   // the X is drawn
    lblHint_ = MakeLayout(Tr(L"screen.hint"), fmtStatus_, W_ * 0.8f);
    for (IDWriteTextLayout* l : { lblPrev_, lblOpen_, lblNext_, lblClose_, lblHint_ })
        if (l) l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
}

void NewsView::InitGlows()
{
    glows_.clear();
    int n = preview_ ? 5 : 11;
    float m = std::min(W_, H_);
    for (int i = 0; i < n; ++i) {
        Glow g;
        g.x = static_cast<float>(RandRange(0, W_));
        g.y = static_cast<float>(RandRange(0, H_));
        g.r = static_cast<float>(RandRange(0.10, 0.32)) * m;
        float sp = static_cast<float>(RandRange(6, 22)) * s_;
        double a = RandRange(0, 6.2831853);
        g.vx = static_cast<float>(std::cos(a)) * sp;
        g.vy = static_cast<float>(std::sin(a)) * sp * 0.6f;
        g.phase = static_cast<float>(RandRange(0, 6.2831853));
        g.alpha = static_cast<float>(RandRange(0.35, 0.8));
        g.brush = i % 2;
        glows_.push_back(g);
    }
}

// ---------------------------------------------------------------------------------------------------------------
// News items

std::wstring NewsView::DateText(long long published) const
{
    if (published <= 0) return std::wstring();
    SYSTEMTIME then = UnixToLocal(published), now;
    GetLocalTime(&now);
    long long d = DaysFromCivil(now.wYear, now.wMonth, now.wDay) - DaysFromCivil(then.wYear, then.wMonth, then.wDay);
    if (d <= 0) return Tr(L"screen.today");
    if (d == 1) return Tr(L"screen.yesterday");
    if (d < 7) return Format(Tr(L"screen.days_ago").c_str(), static_cast<int>(d));
    wchar_t buf[64] = {};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &then, nullptr, buf, 64, nullptr);
    return buf;
}

void NewsView::LayoutSlide(Slide& sl)
{
    const Settings& st = g_ctx->settings;
    const NewsItem& it = sl.item;
    float s = s_;
    float margin = 60 * s;
    float statusH = st.statusBar ? 56 * s : 0;
    float cardW = std::min(W_ - 2 * margin, 1480 * s * (0.8f + 0.2f * f_));
    float pad = 52 * s;

    sl.qr.clear();
    sl.qrN = 0;
    float qrSize = 0;
    if (st.showQr && !it.link.empty() && !preview_) {
        try {
            qrcodegen::QrCode qr = qrcodegen::QrCode::encodeText(WideToUtf8(it.link).c_str(),
                                                                 qrcodegen::QrCode::Ecc::LOW);
            sl.qrN = qr.getSize();
            sl.qr.resize(static_cast<size_t>(sl.qrN) * sl.qrN);
            for (int y = 0; y < sl.qrN; ++y)
                for (int x = 0; x < sl.qrN; ++x) sl.qr[static_cast<size_t>(y) * sl.qrN + x] = qr.getModule(x, y);
            qrSize = 200 * s;
        } catch (...) {
            sl.qr.clear();
            sl.qrN = 0;
        }
    }
    float qrGap = qrSize > 0 ? 48 * s : 0;
    float textW = cardW - 2 * pad - qrSize - qrGap;

    // meta line: [TYPE  ·]  SOURCE  ·  date  (the type only if good and general news are mixed)
    std::wstring meta = Upper(it.source);
    if (it.showType) meta = Upper(Tr(it.general ? L"screen.tag_general" : L"screen.tag_good")) + L"   \u00B7   " + meta;
    std::wstring date = DateText(it.published);
    if (!date.empty()) meta += L"   \u00B7   " + date;
    sl.meta = MakeLayout(meta, fmtMeta_, textW);
    if (sl.meta) {
        sl.meta->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        IDWriteInlineObject* sign = nullptr;
        g_ctx->dw->CreateEllipsisTrimmingSign(fmtMeta_, &sign);
        DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        sl.meta->SetTrimming(&trim, sign);
        SafeRelease(sign);
    }

    // headline: at most 3 lines, shrinks a little before it is shortened
    sl.head = MakeLayout(it.title, fmtHead_, textW);
    DWRITE_TEXT_METRICS m{};
    if (sl.head) {
        float size = fmtHead_->GetFontSize();
        sl.head->GetMetrics(&m);
        int tries = 0;
        while (m.lineCount > 3 && tries++ < 4) {
            size *= 0.9f;
            sl.head->SetFontSize(size, DWRITE_TEXT_RANGE{ 0, static_cast<UINT32>(it.title.size()) });
            sl.head->GetMetrics(&m);
        }
        if (m.lineCount > 3) {
            SafeRelease(sl.head);
            IDWriteTextFormat* small = MakeFormat(size, DWRITE_FONT_WEIGHT_BOLD, st.fontName);
            sl.head = MakeLimited(it.title, small, textW, 3);
            SafeRelease(small);
        }
    }
    int teaserLines = H_ < W_ ? (f_ > 1.15f ? 3 : 4) : 6;
    if (st.showTeaser && !it.teaser.empty()) sl.teaser = MakeLimited(it.teaser, fmtTeaser_, textW, teaserLines);
    std::wstring host = it.link.empty() ? std::wstring() : UrlHost(it.link);
    if (!host.empty()) sl.host = MakeLayout(L"\u203A  " + host, fmtSmall_, textW);
    if (qrSize > 0) {
        sl.qrCaption = MakeLayout(Tr(L"screen.scan"), fmtSmall_, qrSize + 40 * s);
        if (sl.qrCaption) sl.qrCaption->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }

    auto height = [](IDWriteTextLayout* l) {
        if (!l) return 0.0f;
        DWRITE_TEXT_METRICS mm{};
        l->GetMetrics(&mm);
        return mm.height;
    };
    float hMeta = height(sl.meta), hHead = height(sl.head), hTeaser = height(sl.teaser), hHost = height(sl.host);
    float contentH = hMeta + 18 * s + hHead + (sl.teaser ? 24 * s + hTeaser : 0) + (sl.host ? 30 * s + hHost : 0);
    float qrBlock = qrSize > 0 ? qrSize + 12 * s + height(sl.qrCaption) : 0;
    float cardH = std::max(contentH, qrBlock) + 2 * pad + 10 * s;

    // Position: centered, drifting a little from news item to news item (no burn-in).
    float areaH = H_ - statusH;
    float x = (W_ - cardW) / 2, y = (areaH - cardH) / 2;
    if (!preview_) {
        float dx = std::max(0.0f, (W_ - cardW) / 2 - margin) * 0.6f;
        float dy = std::max(0.0f, (areaH - cardH) / 2 - margin) * 0.45f;
        if (g_ctx->interactive) dy *= 0.4f;   // keep room for the buttons below the card
        x += static_cast<float>(RandRange(-dx, dx));
        y += static_cast<float>(RandRange(-dy, dy));
    }
    sl.card = D2D1::RectF(x, y, x + cardW, y + cardH);
    sl.xText = x + pad;
    float ty = y + pad + (qrBlock > contentH ? (qrBlock - contentH) / 2 : 0);
    sl.yMeta = ty;
    sl.yHead = ty + hMeta + 18 * s;
    sl.yTeaser = sl.yHead + hHead + 24 * s;
    sl.yHost = sl.yHead + hHead + (sl.teaser ? 24 * s + hTeaser : 0) + 30 * s;
    float headW = textW;
    if (sl.head) {
        sl.head->GetMetrics(&m);
        headW = m.widthIncludingTrailingWhitespace;
    }
    sl.headRect = D2D1::RectF(sl.xText, sl.yHead, sl.xText + headW, sl.yHead + hHead);
    if (qrSize > 0) {
        float qx = x + cardW - pad - qrSize, qy = y + pad + (std::max(contentH, qrBlock) - qrBlock) / 2;
        sl.qrRect = D2D1::RectF(qx, qy, qx + qrSize, qy + qrSize);
    } else {
        sl.qrRect = D2D1::RectF(0, 0, 0, 0);
    }
    sl.valid = true;
}

void NewsView::Present(const NewsItem& item, double t, bool quick)
{
    fadeOut_ = quick ? 0.25 : 0.7;
    fadeIn_ = quick ? 0.35 : 0.9;
    old_.Release();
    if (cur_.valid) {
        old_ = cur_;          // takes over the layouts
        oldStart_ = t;
        cur_ = Slide();
    }
    cur_.item = item;
    LayoutSlide(cur_);
    slideStart_ = t + (old_.valid ? fadeOut_ * 0.6 : 0.0);
    waiting_ = false;
}

void NewsView::ShowNext(double t)
{
    if (pos_ + 1 < static_cast<int>(history_.size())) {
        ++pos_;
        Present(history_[pos_], t, false);
        return;
    }
    NewsItem it;
    if (g_ctx->GetItem(index_, seq_, it)) {
        ++seq_;
        if (cur_.valid && it.Key() == cur_.item.Key()) {   // only one news item available: just keep it
            slideStart_ = t - fadeIn_;
            return;
        }
        history_.push_back(it);
        if (history_.size() > 60) history_.erase(history_.begin());
        pos_ = static_cast<int>(history_.size()) - 1;
        Present(it, t, false);
    } else if (cur_.valid) {
        slideStart_ = t - fadeIn_;   // no new news: show the current one a little longer
    } else {
        waiting_ = true;
    }
}

void NewsView::ShowPrevious(double t)
{
    if (pos_ > 0) {
        --pos_;
        Present(history_[pos_], t, true);
    }
}

void NewsView::Step(int dir)
{
    if (dir < 0) {
        ShowPrevious(lastT_);
    } else {
        double before = slideStart_;
        ShowNext(lastT_);
        if (slideStart_ != before && old_.valid) {   // a new slide: switch quickly
            fadeOut_ = 0.25;
            fadeIn_ = 0.35;
            slideStart_ = lastT_ + fadeOut_ * 0.6;
        }
    }
}

std::wstring NewsView::CurrentLink() const
{
    return cur_.valid ? cur_.item.link : std::wstring();
}

NewsView::Hit NewsView::HitTest(float x, float y) const
{
    if (preview_ || !g_ctx->interactive) return HIT_NONE;
    if (overlayAlpha_ > 0.2f) {
        if (Inside(btnClose_, x, y)) return HIT_CLOSE;
        if (Inside(btnPrev_, x, y) && pos_ > 0) return HIT_PREV;
        if (Inside(btnNext_, x, y)) return HIT_NEXT;
        if (Inside(btnOpen_, x, y) && !CurrentLink().empty()) return HIT_ARTICLE;
    }
    if (cur_.valid && !cur_.item.link.empty()) {
        if (Inside(Inflate(cur_.headRect, 6 * s_), x, y)) return HIT_ARTICLE;
        if (cur_.qrN > 0 && Inside(cur_.qrRect, x, y)) return HIT_ARTICLE;
    }
    return HIT_NONE;
}

// ---------------------------------------------------------------------------------------------------------------
// Frame

void NewsView::Frame(double t, double dt)
{
    if (!CreateDeviceResources()) return;
    lastT_ = t;
    const Settings& st = g_ctx->settings;

    bool overlay = g_ctx->OverlayVisible() && !preview_;
    overlayAlpha_ += static_cast<float>((overlay ? 1 : -1) * dt * 4);
    overlayAlpha_ = Clamp01(overlayAlpha_);

    double hold = st.displaySeconds;
    if (waiting_) {
        if (t >= nextPoll_) {
            nextPoll_ = t + 1.0;
            ShowNext(t);
        }
    } else {
        // The news item stays while the buttons are shown, so there is time to click it.
        if (overlay && t - slideStart_ > fadeIn_) slideStart_ += dt;
        if (t - slideStart_ > fadeIn_ + hold) ShowNext(t);
    }

    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    DrawBackground(t, dt);

    if (old_.valid) {
        double k = (t - oldStart_) / fadeOut_;
        if (k >= 1) old_.Release();
        else DrawSlide(old_, Ease(1 - Clamp01(k)), -static_cast<float>(Clamp01(k)) * 14 * s_, -1);
    }
    if (cur_.valid) {
        float a = Clamp01((t - slideStart_) / fadeIn_);
        float progress = static_cast<float>(1.0 - Clamp01((t - slideStart_ - fadeIn_) / hold));
        if (a > 0) DrawSlide(cur_, Ease(a), (1 - Ease(a)) * 26 * s_, preview_ ? -1 : progress);
    } else if (!old_.valid) {
        DrawEmpty(t);
    }
    if (st.statusBar && !preview_) DrawStatusBar(t);
    if (overlayAlpha_ > 0.01f) DrawOverlay(t);

    HRESULT hr = rt_->EndDraw();
    if (hr == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) {
        DiscardDeviceResources();
        layoutValid_ = false;
    }
}

void NewsView::DrawBackground(double t, double dt)
{
    if (bg_) rt_->FillRectangle(D2D1::RectF(0, 0, W_, H_), bg_);
    else rt_->Clear(ColorRGB(theme_->bgTop));
    bool animate = g_ctx->settings.animatedBackground;
    for (auto& g : glows_) {
        if (animate) {
            g.x += g.vx * static_cast<float>(dt);
            g.y += g.vy * static_cast<float>(dt);
            if (g.x < -g.r) g.x = W_ + g.r;
            if (g.x > W_ + g.r) g.x = -g.r;
            if (g.y < -g.r) g.y = H_ + g.r;
            if (g.y > H_ + g.r) g.y = -g.r;
        }
        ID2D1RadialGradientBrush* b = glow_[g.brush];
        if (!b) continue;
        float breathe = animate ? 0.75f + 0.25f * static_cast<float>(std::sin(g.phase + t * 0.25)) : 0.85f;
        b->SetCenter(D2D1::Point2F(g.x, g.y));
        b->SetRadiusX(g.r);
        b->SetRadiusY(g.r);
        b->SetOpacity(g.alpha * breathe * (theme_->light ? 0.6f : 0.38f));
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(g.x, g.y), g.r, g.r), b);
    }
}

void NewsView::DrawSlide(const Slide& sl, float alpha, float dy, float progress)
{
    float s = s_;
    rt_->SetTransform(D2D1::Matrix3x2F::Translation(0, dy));
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(sl.card, 28 * s, 28 * s);
    Color(WithAlpha(cCard_, cCard_.a * alpha));
    rt_->FillRoundedRectangle(rr, brush_);
    Color(WithAlpha(cAccent_, 0.18f * alpha));
    rt_->DrawRoundedRectangle(rr, brush_, std::max(1.0f, 1.5f * s));

    if (sl.meta) {
        Color(WithAlpha(cAccent_, alpha));
        rt_->DrawTextLayout(D2D1::Point2F(sl.xText, sl.yMeta), sl.meta, brush_);
    }
    if (sl.head) {
        bool hover = hover_ == HIT_ARTICLE && g_ctx->interactive && &sl == &cur_;
        DWRITE_TEXT_RANGE all{ 0, static_cast<UINT32>(sl.item.title.size() + 8) };
        sl.head->SetUnderline(hover, all);
        Color(WithAlpha(hover ? ColorLerp(cHead_, cAccent_, 0.5f) : cHead_, alpha));
        rt_->DrawTextLayout(D2D1::Point2F(sl.xText, sl.yHead), sl.head, brush_);
    }
    if (sl.teaser) {
        Color(WithAlpha(cText_, 0.92f * alpha));
        rt_->DrawTextLayout(D2D1::Point2F(sl.xText, sl.yTeaser), sl.teaser, brush_);
    }
    if (sl.host) {
        Color(WithAlpha(cText_, 0.6f * alpha));
        rt_->DrawTextLayout(D2D1::Point2F(sl.xText, sl.yHost), sl.host, brush_);
    }
    if (sl.qrN > 0) DrawQr(sl, alpha);

    if (progress >= 0) {   // remaining display time
        float x0 = sl.card.left + 28 * s, x1 = sl.card.right - 28 * s, y = sl.card.bottom - 12 * s;
        float h = std::max(1.0f, 3 * s);
        Color(WithAlpha(cText_, 0.10f * alpha));
        rt_->FillRectangle(D2D1::RectF(x0, y, x1, y + h), brush_);
        bool paused = g_ctx->OverlayVisible();
        Color(WithAlpha(cAccent_, (paused ? 0.35f : 0.75f) * alpha));
        rt_->FillRectangle(D2D1::RectF(x0, y, x0 + (x1 - x0) * progress, y + h), brush_);
    }
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
}

void NewsView::DrawQr(const Slide& sl, float alpha)
{
    const D2D1_RECT_F& r = sl.qrRect;
    float size = r.right - r.left;
    int quiet = 2;
    float module = std::floor(size / (sl.qrN + 2 * quiet));
    if (module < 1) return;
    float total = module * (sl.qrN + 2 * quiet);
    float x0 = std::floor(r.left + (size - total) / 2), y0 = std::floor(r.top + (size - total) / 2);
    Color(D2D1::ColorF(1, 1, 1, alpha));
    rt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0, y0, x0 + total, y0 + total), module, module), brush_);
    rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    Color(D2D1::ColorF(0.07f, 0.07f, 0.1f, alpha));
    for (int y = 0; y < sl.qrN; ++y) {
        int x = 0;
        while (x < sl.qrN) {
            if (!sl.qr[static_cast<size_t>(y) * sl.qrN + x]) {
                ++x;
                continue;
            }
            int run = x;
            while (run < sl.qrN && sl.qr[static_cast<size_t>(y) * sl.qrN + run]) ++run;
            float px = x0 + (quiet + x) * module, py = y0 + (quiet + y) * module;
            rt_->FillRectangle(D2D1::RectF(px, py, px + (run - x) * module, py + module), brush_);
            x = run;
        }
    }
    rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if (sl.qrCaption) {
        Color(WithAlpha(cText_, 0.65f * alpha));
        rt_->DrawTextLayout(D2D1::Point2F(r.left - 20 * s_, y0 + total + 10 * s_), sl.qrCaption, brush_);
    }
    if (hover_ == HIT_ARTICLE && g_ctx->interactive && &sl == &cur_) {
        Color(WithAlpha(cAccent_, 0.9f * alpha));
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(Inflate(D2D1::RectF(x0, y0, x0 + total, y0 + total), 4 * s_),
                                                    module * 2, module * 2),
                                  brush_, std::max(1.0f, 3 * s_));
    }
}

void NewsView::DrawEmpty(double t)
{
    float s = s_;
    float cx = W_ / 2, cy = H_ / 2 - 70 * s * f_;
    // a friendly little sun
    float r = 46 * s * f_;
    Color(WithAlpha(cAccent_, 0.9f));
    rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush_);
    for (int i = 0; i < 12; ++i) {
        double a = i * 3.14159265 / 6 + t * 0.15;
        float pulse = 1.0f + 0.08f * static_cast<float>(std::sin(t * 1.6 + i));
        D2D1_POINT_2F p0 = D2D1::Point2F(cx + static_cast<float>(std::cos(a)) * r * 1.35f,
                                         cy + static_cast<float>(std::sin(a)) * r * 1.35f);
        D2D1_POINT_2F p1 = D2D1::Point2F(cx + static_cast<float>(std::cos(a)) * r * 1.75f * pulse,
                                         cy + static_cast<float>(std::sin(a)) * r * 1.75f * pulse);
        rt_->DrawLine(p0, p1, brush_, std::max(1.5f, 7 * s * f_));
    }

    NewsStore::Status status = g_ctx->store ? g_ctx->store->GetStatus() : NewsStore::Status();
    std::wstring title = Tr(L"screen.empty_title");
    std::wstring sub;
    if (preview_) sub = Tr(L"screen.preview");
    else if (noFeeds_) sub = Tr(L"screen.no_feeds");
    else if (status.busy || (status.network && status.lastUpdate == 0 && t < 30)) sub = Tr(L"screen.loading");
    else sub = Tr(L"screen.no_news");

    int i = index_ & 31;
    if (g_emptyTitle[i].text != title || !g_emptyTitle[i].layout) {
        g_emptyTitle[i].Release();
        g_emptyTitle[i].text = title;
        g_emptyTitle[i].layout = MakeLayout(title, fmtBig_, W_ * 0.9f);
        if (g_emptyTitle[i].layout) g_emptyTitle[i].layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if (g_emptySub[i].text != sub || !g_emptySub[i].layout) {
        g_emptySub[i].Release();
        g_emptySub[i].text = sub;
        g_emptySub[i].layout = MakeLayout(sub, fmtTeaser_, std::min(W_ * 0.8f, 1100 * s));
        if (g_emptySub[i].layout) g_emptySub[i].layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    float y = cy + r * 2.2f;
    if (g_emptyTitle[i].layout) {
        Color(cHead_);
        rt_->DrawTextLayout(D2D1::Point2F(W_ * 0.05f, y), g_emptyTitle[i].layout, brush_);
        DWRITE_TEXT_METRICS m{};
        g_emptyTitle[i].layout->GetMetrics(&m);
        y += m.height + 16 * s;
    }
    if (g_emptySub[i].layout) {
        Color(WithAlpha(cText_, 0.85f));
        rt_->DrawTextLayout(D2D1::Point2F((W_ - std::min(W_ * 0.8f, 1100 * s)) / 2, y), g_emptySub[i].layout,
                            brush_);
    }
}

void NewsView::DrawStatusBar(double)
{
    float s = s_;
    float h = 56 * s, y = H_ - h;
    NewsStore::Status status = g_ctx->store ? g_ctx->store->GetStatus() : NewsStore::Status();
    std::wstring left = Format(Tr(L"screen.status").c_str(), g_ctx->picker.Count(),
                                            g_ctx->picker.Sources());
    if (status.busy) left += L"   \u00B7   " + Tr(L"screen.updating");
    else if (status.lastUpdate > 0) {
        SYSTEMTIME lt = UnixToLocal(status.lastUpdate);
        left += L"   \u00B7   " + Format(Tr(L"screen.updated").c_str(), TimeText(lt).c_str());
    }
    if (status.feedsSkipped > 0) left += L"   \u00B7   " + Format(Tr(L"screen.skipped").c_str(), status.feedsSkipped);
    SYSTEMTIME now;
    GetLocalTime(&now);
    std::wstring right = LongDateText(now) + L"   " + TimeText(now);

    int i = index_ & 31;
    if (g_statusLeft[i].text != left || !g_statusLeft[i].layout) {
        g_statusLeft[i].Release();
        g_statusLeft[i].text = left;
        g_statusLeft[i].layout = MakeLayout(left, fmtStatus_, W_ * 0.6f, h);
        if (g_statusLeft[i].layout) g_statusLeft[i].layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    if (g_statusRight[i].text != right || !g_statusRight[i].layout) {
        g_statusRight[i].Release();
        g_statusRight[i].text = right;
        g_statusRight[i].layout = MakeLayout(right, fmtClock_, W_ * 0.38f, h);
        if (g_statusRight[i].layout) {
            g_statusRight[i].layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
            g_statusRight[i].layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
    }
    Color(theme_->light ? D2D1::ColorF(1, 1, 1, 0.35f) : D2D1::ColorF(0, 0, 0, 0.22f));
    rt_->FillRectangle(D2D1::RectF(0, y, W_, H_), brush_);
    auto centerY = [&](IDWriteTextLayout* l) {
        DWRITE_TEXT_METRICS m{};
        l->GetMetrics(&m);
        return y + (h - m.height) / 2;
    };
    if (g_statusLeft[i].layout) {
        Color(WithAlpha(cText_, 0.75f));
        // a little sun in front of the text
        float r = 7 * s, cx = 28 * s + r, cy = y + h / 2;
        Color(WithAlpha(cAccent_, 0.9f));
        rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush_);
        for (int k = 0; k < 8; ++k) {
            float a = k * 3.14159265f / 4;
            rt_->DrawLine(D2D1::Point2F(cx + std::cos(a) * r * 1.45f, cy + std::sin(a) * r * 1.45f),
                          D2D1::Point2F(cx + std::cos(a) * r * 2.0f, cy + std::sin(a) * r * 2.0f), brush_,
                          std::max(1.0f, 1.6f * s));
        }
        Color(WithAlpha(cText_, 0.75f));
        rt_->DrawTextLayout(D2D1::Point2F(28 * s + 2 * r + 18 * s, centerY(g_statusLeft[i].layout)),
                            g_statusLeft[i].layout, brush_);
    }
    if (g_statusRight[i].layout) {
        Color(WithAlpha(cHead_, 0.85f));
        rt_->DrawTextLayout(D2D1::Point2F(W_ * 0.62f - 28 * s, centerY(g_statusRight[i].layout)),
                            g_statusRight[i].layout, brush_);
    }
}

void NewsView::DrawButton(const D2D1_RECT_F& r, IDWriteTextLayout* label, bool hover, float alpha)
{
    float s = s_;
    float rad = (r.bottom - r.top) / 2;
    D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, rad, rad);
    Color(theme_->light ? D2D1::ColorF(1, 1, 1, (hover ? 0.95f : 0.8f) * alpha)
                        : D2D1::ColorF(0, 0, 0, (hover ? 0.6f : 0.42f) * alpha));
    rt_->FillRoundedRectangle(rr, brush_);
    Color(WithAlpha(cAccent_, (hover ? 1.0f : 0.45f) * alpha));
    rt_->DrawRoundedRectangle(rr, brush_, std::max(1.0f, (hover ? 2.5f : 1.5f) * s));
    if (label) {
        DWRITE_TEXT_METRICS m{};
        label->GetMetrics(&m);
        Color(WithAlpha(hover ? cHead_ : cText_, alpha));
        rt_->DrawTextLayout(D2D1::Point2F((r.left + r.right - m.width) / 2, (r.top + r.bottom - m.height) / 2), label,
                            brush_);
    }
}

void NewsView::DrawOverlay(double)
{
    if (!g_ctx->interactive || preview_) return;
    float s = s_, a = overlayAlpha_;
    auto width = [](IDWriteTextLayout* l) {
        DWRITE_TEXT_METRICS m{};
        if (l) l->GetMetrics(&m);
        return m.width;
    };
    float bh = 54 * s, gap = 18 * s, padX = 30 * s;
    float wPrev = width(lblPrev_) + 2 * padX, wOpen = width(lblOpen_) + 2 * padX, wNext = width(lblNext_) + 2 * padX;
    float total = wPrev + wOpen + wNext + 2 * gap;
    float statusH = g_ctx->settings.statusBar ? 56 * s : 0;
    float y = cur_.valid ? cur_.card.bottom + 26 * s : H_ - statusH - bh - 40 * s;
    y = std::min(y, H_ - statusH - bh - 20 * s);
    float x = cur_.valid ? (cur_.card.left + cur_.card.right - total) / 2 : (W_ - total) / 2;
    x = std::max(20 * s, std::min(x, W_ - total - 20 * s));
    btnPrev_ = D2D1::RectF(x, y, x + wPrev, y + bh);
    btnOpen_ = D2D1::RectF(btnPrev_.right + gap, y, btnPrev_.right + gap + wOpen, y + bh);
    btnNext_ = D2D1::RectF(btnOpen_.right + gap, y, btnOpen_.right + gap + wNext, y + bh);
    float cs = 58 * s;
    btnClose_ = D2D1::RectF(W_ - cs - 26 * s, 26 * s, W_ - 26 * s, 26 * s + cs);

    DrawButton(btnPrev_, lblPrev_, hover_ == HIT_PREV, a * (pos_ > 0 ? 1.0f : 0.4f));
    bool hasLink = !CurrentLink().empty();
    DrawButton(btnOpen_, lblOpen_, hover_ == HIT_ARTICLE && hasLink, a * (hasLink ? 1.0f : 0.4f));
    DrawButton(btnNext_, lblNext_, hover_ == HIT_NEXT, a);
    DrawButton(btnClose_, lblClose_, hover_ == HIT_CLOSE, a);
    {   // the X of the close button
        float cx = (btnClose_.left + btnClose_.right) / 2, cy = (btnClose_.top + btnClose_.bottom) / 2, d = cs * 0.17f;
        Color(WithAlpha(hover_ == HIT_CLOSE ? cHead_ : cText_, a));
        rt_->DrawLine(D2D1::Point2F(cx - d, cy - d), D2D1::Point2F(cx + d, cy + d), brush_, std::max(1.5f, 3 * s));
        rt_->DrawLine(D2D1::Point2F(cx - d, cy + d), D2D1::Point2F(cx + d, cy - d), brush_, std::max(1.5f, 3 * s));
    }

    if (lblHint_) {
        DWRITE_TEXT_METRICS m{};
        lblHint_->GetMetrics(&m);
        float hx = (W_ - m.width) / 2, hy = 34 * s;
        D2D1_RECT_F pill = D2D1::RectF(hx - 22 * s, hy - 10 * s, hx + m.width + 22 * s, hy + m.height + 10 * s);
        float rad = (pill.bottom - pill.top) / 2;
        Color(theme_->light ? D2D1::ColorF(1, 1, 1, 0.75f * a) : D2D1::ColorF(0, 0, 0, 0.4f * a));
        rt_->FillRoundedRectangle(D2D1::RoundedRect(pill, rad, rad), brush_);
        Color(WithAlpha(cText_, 0.9f * a));
        rt_->DrawTextLayout(D2D1::Point2F(hx, hy), lblHint_, brush_);
    }
}
