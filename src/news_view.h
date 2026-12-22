// SPDX-License-Identifier: GPL-3.0-or-later
// GoodNewsScreenSaver - Copyright (c) 2026 Markus Debus
// See LICENSE and NOTICE for details.
#pragma once

#include "common.h"
#include "feeds.h"
#include "settings.h"

// One NewsView renders one window (one monitor, or the preview window).
class NewsView {
public:
    enum Hit { HIT_NONE = 0, HIT_ARTICLE, HIT_PREV, HIT_NEXT, HIT_CLOSE };

    NewsView(HWND hwnd, int index, bool preview);
    ~NewsView();

    void Frame(double t, double dt);
    void OnResize();
    HWND Hwnd() const { return hwnd_; }

    // Interactive mode
    Hit HitTest(float x, float y) const;
    void SetHover(Hit h) { hover_ = h; }
    void Step(int dir);                      // -1 previous, +1 next news item
    std::wstring CurrentLink() const;

private:
    struct Slide {
        bool valid = false;
        NewsItem item;
        IDWriteTextLayout* meta = nullptr;
        IDWriteTextLayout* head = nullptr;
        IDWriteTextLayout* teaser = nullptr;
        IDWriteTextLayout* host = nullptr;
        IDWriteTextLayout* qrCaption = nullptr;
        std::vector<uint8_t> qr;             // QR code modules (row by row), empty = no QR code
        int qrN = 0;
        D2D1_RECT_F card{}, headRect{}, qrRect{};
        float yMeta = 0, yHead = 0, yTeaser = 0, yHost = 0, xText = 0;
        void Release();
    };

    bool CreateDeviceResources();
    void DiscardDeviceResources();
    void CreateTextFormats();
    void ReleaseTextFormats();
    IDWriteTextFormat* MakeFormat(float size, DWRITE_FONT_WEIGHT weight, const std::wstring& family);
    IDWriteTextLayout* MakeLayout(const std::wstring& s, IDWriteTextFormat* f, float maxW, float maxH = 100000.0f);
    IDWriteTextLayout* MakeLimited(const std::wstring& s, IDWriteTextFormat* f, float maxW, int maxLines);

    void LayoutSlide(Slide& sl);
    void ShowNext(double t);
    void ShowPrevious(double t);
    void Present(const NewsItem& item, double t, bool quick);
    std::wstring DateText(long long published) const;

    void InitGlows();
    void DrawBackground(double t, double dt);
    void DrawSlide(const Slide& sl, float alpha, float dy, float progress);
    void DrawQr(const Slide& sl, float alpha);
    void DrawEmpty(double t);
    void DrawStatusBar(double t);
    void DrawOverlay(double t);
    void DrawButton(const D2D1_RECT_F& r, IDWriteTextLayout* label, bool hover, float alpha);
    void LayoutButtons();
    void Color(const D2D1_COLOR_F& c) { brush_->SetColor(c); }

    HWND hwnd_;
    int index_;
    bool preview_;
    float W_ = 0, H_ = 0, s_ = 1, f_ = 1;
    const Theme* theme_ = nullptr;
    D2D1_COLOR_F cHead_{}, cText_{}, cAccent_{}, cCard_{};

    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1SolidColorBrush* brush_ = nullptr;
    ID2D1LinearGradientBrush* bg_ = nullptr;
    ID2D1RadialGradientBrush* glow_[2] = {};
    bool layoutValid_ = false;

    IDWriteTextFormat* fmtMeta_ = nullptr;
    IDWriteTextFormat* fmtHead_ = nullptr;
    IDWriteTextFormat* fmtTeaser_ = nullptr;
    IDWriteTextFormat* fmtSmall_ = nullptr;
    IDWriteTextFormat* fmtStatus_ = nullptr;
    IDWriteTextFormat* fmtButton_ = nullptr;
    IDWriteTextFormat* fmtBig_ = nullptr;
    IDWriteTextFormat* fmtClock_ = nullptr;

    struct Glow { float x, y, r, vx, vy, phase, alpha; int brush; };
    std::vector<Glow> glows_;

    Slide cur_, old_;
    double slideStart_ = 0;     // time the current slide started (moved forward while paused)
    double oldStart_ = -100;    // time the old slide started to fade out
    double fadeIn_ = 0.9, fadeOut_ = 0.7;
    bool waiting_ = true;       // no news yet
    bool noFeeds_ = false;      // no news source switched on
    double nextPoll_ = 0;
    std::vector<NewsItem> history_;
    int pos_ = -1;              // position in history_
    int seq_ = 0;               // next sequence number for SaverContext::GetItem
    double lastT_ = 0;

    // interactive overlay
    Hit hover_ = HIT_NONE;
    D2D1_RECT_F btnPrev_{}, btnOpen_{}, btnNext_{}, btnClose_{};
    IDWriteTextLayout* lblPrev_ = nullptr;
    IDWriteTextLayout* lblOpen_ = nullptr;
    IDWriteTextLayout* lblNext_ = nullptr;
    IDWriteTextLayout* lblClose_ = nullptr;
    IDWriteTextLayout* lblHint_ = nullptr;
    float overlayAlpha_ = 0;
};
