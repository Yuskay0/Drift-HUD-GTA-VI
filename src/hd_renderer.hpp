#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "hd_physics.hpp"
#include "hd_hub_ui.hpp"
#include "hd_fire_fx.hpp"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

namespace hdrift {

// ============================================================================
// Direct2D + DirectWrite Forza Horizon 6 Editorial Fusion Renderer (v4.0)
//   - Primary Active HUD (Concept 6 — FH6 Editorial Fusion, 960 x 340):
//     * Giant satin-gold score + clean slanted white slash / stark white x5.0
//     * Embedded multiplier progress bar under x5.0 + clean slim grace bar
//     * Weightless smoked-glass primary skill ribbon with gold left blade + sheen
//     * Volumetric fBm Blackbody Fire & Bokeh Embers burn-away on crash!
//   - Secondary F2 Interactive Hub (940 x 580, NO Quick Actions clutter!)
// ============================================================================
class HorizonHudRenderer {
public:
    static constexpr int kWidth       = 960;
    static constexpr int kHeight      = 340;
    static constexpr int kStatsWidth  = 940;
    static constexpr int kStatsHeight = 580;

    bool Init() {
        if (ready_) return true;

        HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        comInited_ = (hrCo == S_OK || hrCo == S_FALSE);

        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2dFactory_.GetAddressOf()))) return false;
        if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                       reinterpret_cast<IUnknown**>(dwriteFactory_.GetAddressOf())))) return false;
        if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&wicFactory_)))) return false;

        if (!CreateHudTarget()) return false;

        fontFamily_ = PickBestFontFamily();
        CreateTextFormats();
        CreateStrokeStyles();
        dwriteFactory_->CreateTypography(&tabularTypo_);
        if (tabularTypo_) {
            DWRITE_FONT_FEATURE feat{};
            feat.nameTag = DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES;
            feat.parameter = 1;
            tabularTypo_->AddFontFeature(feat);
        }

        pixels_.assign(static_cast<size_t>(kWidth) * kHeight * 4, 0);
        ready_ = true;
        return true;
    }

    void Shutdown() {
        ready_ = false;
        statsReady_ = false;
        fireAtlas_.Reset();
        tabularTypo_.Reset();
        strokeFlat_.Reset();
        strokeRound_.Reset();

        fmtScore_.Reset();
        fmtMultBig_.Reset();
        fmtGrade_.Reset();
        fmtMicroTel_.Reset();
        fmtRibbonLabel_.Reset();
        fmtRibbonPts_.Reset();
        fmtHistoryLabel_.Reset();
        fmtHistoryPts_.Reset();
        fmtBankedTotal_.Reset();
        fmtStamp_.Reset();
        fmtSummary_.Reset();

        fmtStKicker_.Reset();
        fmtStTitle_.Reset();
        fmtStTab_.Reset();
        fmtStRank_.Reset();
        fmtStCardLabel_.Reset();
        fmtStHeroVal_.Reset();
        fmtStMedVal_.Reset();
        fmtStSub_.Reset();
        fmtStTechName_.Reset();
        fmtStTechVal_.Reset();
        fmtStTip_.Reset();
        fmtStFooter_.Reset();

        hudBrush_.Reset();
        statsBrush_.Reset();
        rt_.Reset();
        statsRt_.Reset();
        wicBitmap_.Reset();
        statsBitmap_.Reset();
        wicFactory_.Reset();
        dwriteFactory_.Reset();
        d2dFactory_.Reset();
        if (comInited_) {
            CoUninitialize();
            comInited_ = false;
        }
    }

    bool IsReady() const { return ready_; }
    const uint8_t* Pixels() const { return pixels_.data(); }
    int Width() const { return kWidth; }
    int Height() const { return kHeight; }

    bool IsStatsReady() const { return statsReady_; }
    const uint8_t* StatsPixels() const { return statsPixels_.data(); }
    int StatsWidth() const { return kStatsWidth; }
    int StatsHeight() const { return kStatsHeight; }

    bool Render(const HudSnapshot& s) {
        if (!ready_ || !rt_) return false;

        curRt_    = rt_.Get();
        curBrush_ = hudBrush_.Get();

        const Palette pal = GetPalette(s.theme);
        const float vis = std::clamp(s.visibility, 0.0f, 1.0f);

        curRt_->BeginDraw();
        curRt_->SetTransform(D2D1::Matrix3x2F::Identity());
        curRt_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

        if (vis > 0.002f && s.state != ChainState::Idle) {
            // Silky SmoothStep alpha + gentle EaseOut slide & micro-scale so new counters breathe in softly
            float smoothVis = vis * vis * (3.0f - 2.0f * vis);
            float easeVis   = EaseOutCubic(vis);
            float slideY    = (1.0f - easeVis) * -14.0f;
            float entrySc   = 0.960f + 0.040f * easeVis;
            float shakeX    = 0.0f;
            if (s.shakeTimer > 0.0f) {
                float t = 0.36f - std::min(0.36f, s.shakeTimer);
                shakeX = std::sin(t * 58.0f) * std::exp(-t * 7.5f) * 11.0f;
            }
            if (s.state == ChainState::Banked) {
                float lift = std::max(0.0f, s.stateTimer - 2.05f) * 24.0f;
                slideY -= lift;
            }

            const float alpha = smoothVis * std::clamp(s.masterAlpha, 0.1f, 1.0f);
            D2D1::Matrix3x2F rootXf =
                D2D1::Matrix3x2F::Scale(entrySc, entrySc, D2D1::Point2F(kWidth * 0.5f, 110.0f)) *
                D2D1::Matrix3x2F::Translation(shakeX, slideY);
            curRt_->SetTransform(rootXf);

            if (s.state == ChainState::Active) {
                DrawActiveConcept6(s, pal, alpha, rootXf);
            } else if (s.state == ChainState::Banked) {
                DrawBankedState(s, pal, alpha, rootXf);
            } else if (s.state == ChainState::Broken) {
                DrawVolumetricBurnState(s, pal, alpha, rootXf);
            }
        }

        HRESULT hr = curRt_->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            fireAtlas_.Reset();
            CreateHudTarget();
            return false;
        }
        if (FAILED(hr)) return false;

        WICRect rc{ 0, 0, kWidth, kHeight };
        hr = wicBitmap_->CopyPixels(&rc, kWidth * 4, static_cast<UINT>(pixels_.size()), pixels_.data());
        return SUCCEEDED(hr);
    }

    bool RenderHub(const DriftRecords& rec, const Config& cfg, const HubUiState& ui,
                   float visibility, std::vector<HubHitRect>& outHits) {
        outHits.clear();
        if (!ready_) return false;
        if (!statsReady_ && !CreateStatsTarget()) return false;

        curRt_    = statsRt_.Get();
        curBrush_ = statsBrush_.Get();

        const Palette pal = GetPalette(cfg.theme);
        const float vis   = std::clamp(visibility, 0.0f, 1.0f);

        curRt_->BeginDraw();
        curRt_->SetTransform(D2D1::Matrix3x2F::Identity());
        curRt_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

        if (vis > 0.002f) {
            const float ease  = EaseOutCubic(vis);
            const float alpha = ease * std::clamp(cfg.hudOpacity, 0.30f, 1.0f);
            const float scale = 0.968f + 0.032f * ease;
            const float dy    = (1.0f - ease) * 14.0f;

            D2D1::Matrix3x2F rootXf =
                D2D1::Matrix3x2F::Scale(scale, scale, D2D1::Point2F(kStatsWidth * 0.5f, kStatsHeight * 0.5f)) *
                D2D1::Matrix3x2F::Translation(0.0f, dy);
            curRt_->SetTransform(rootXf);

            DrawInteractiveHub(rec, cfg, ui, pal, alpha, rootXf, outHits);

            if (ui.showCursor && vis > 0.5f &&
                ui.mouseX >= 0.0f && ui.mouseX <= static_cast<float>(kStatsWidth) &&
                ui.mouseY >= 0.0f && ui.mouseY <= static_cast<float>(kStatsHeight)) {
                curRt_->SetTransform(D2D1::Matrix3x2F::Identity());
                DrawMotorsportCursor(ui.mouseX, ui.mouseY, ui.hovered != HubBtnId::None, pal, alpha);
            }
        }

        HRESULT hr = curRt_->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            CreateStatsTarget();
            return false;
        }
        if (FAILED(hr)) return false;

        WICRect rc{ 0, 0, kStatsWidth, kStatsHeight };
        hr = statsBitmap_->CopyPixels(&rc, kStatsWidth * 4,
                                      static_cast<UINT>(statsPixels_.size()), statsPixels_.data());
        return SUCCEEDED(hr);
    }

private:
    struct Palette {
        D2D1_COLOR_F accentMain;
        D2D1_COLOR_F accentHi;
        D2D1_COLOR_F accentDark;
        D2D1_COLOR_F tierBase;
        D2D1_COLOR_F tierGreat;
        D2D1_COLOR_F tierAwesome;
        D2D1_COLOR_F tierUltimate;
        D2D1_COLOR_F crimson;
        D2D1_COLOR_F emberOrange;
        D2D1_COLOR_F emberCore;
        D2D1_COLOR_F emerald;
        D2D1_COLOR_F textWhite;
        D2D1_COLOR_F textMuted;
        D2D1_COLOR_F inkDark;
    };

    static Palette GetPalette(HudTheme theme) {
        Palette p{};
        p.textWhite   = D2D1::ColorF(0.985f, 0.988f, 0.995f, 1.0f);
        p.textMuted   = D2D1::ColorF(0.640f, 0.680f, 0.745f, 1.0f);
        p.inkDark     = D2D1::ColorF(0.068f, 0.078f, 0.098f, 0.94f);
        p.crimson     = D2D1::ColorF(0.880f, 0.195f, 0.235f, 1.0f);
        p.emberOrange = D2D1::ColorF(1.000f, 0.445f, 0.105f, 1.0f);
        p.emberCore   = D2D1::ColorF(1.000f, 0.900f, 0.560f, 1.0f);
        p.emerald     = D2D1::ColorF(0.240f, 0.780f, 0.520f, 1.0f);

        if (theme == HudTheme::FH6Crimson) {
            p.accentMain   = D2D1::ColorF(0.91f, 0.27f, 0.18f, 1.0f);
            p.accentHi     = D2D1::ColorF(0.99f, 0.48f, 0.34f, 1.0f);
            p.accentDark   = D2D1::ColorF(0.76f, 0.18f, 0.13f, 1.0f);
            p.tierBase     = D2D1::ColorF(0.88f, 0.90f, 0.93f, 1.0f);
            p.tierGreat    = D2D1::ColorF(0.95f, 0.76f, 0.28f, 1.0f);
            p.tierAwesome  = D2D1::ColorF(0.94f, 0.36f, 0.19f, 1.0f);
            p.tierUltimate = D2D1::ColorF(0.91f, 0.24f, 0.19f, 1.0f);
        } else if (theme == HudTheme::FH6Clean) {
            p.accentMain   = D2D1::ColorF(0.92f, 0.94f, 0.97f, 1.0f);
            p.accentHi     = D2D1::ColorF(1.00f, 1.00f, 1.00f, 1.0f);
            p.accentDark   = D2D1::ColorF(0.73f, 0.77f, 0.83f, 1.0f);
            p.tierBase     = D2D1::ColorF(0.82f, 0.85f, 0.89f, 1.0f);
            p.tierGreat    = D2D1::ColorF(0.96f, 0.96f, 0.98f, 1.0f);
            p.tierAwesome  = D2D1::ColorF(0.95f, 0.76f, 0.30f, 1.0f);
            p.tierUltimate = D2D1::ColorF(0.96f, 0.78f, 0.26f, 1.0f);
        } else {
            p.accentMain   = D2D1::ColorF(0.953f, 0.733f, 0.239f, 1.0f);
            p.accentHi     = D2D1::ColorF(0.992f, 0.865f, 0.475f, 1.0f);
            p.accentDark   = D2D1::ColorF(0.843f, 0.596f, 0.145f, 1.0f);
            p.tierBase     = D2D1::ColorF(0.86f, 0.88f, 0.92f, 1.0f);
            p.tierGreat    = D2D1::ColorF(0.96f, 0.80f, 0.33f, 1.0f);
            p.tierAwesome  = D2D1::ColorF(0.92f, 0.38f, 0.18f, 1.0f);
            p.tierUltimate = D2D1::ColorF(0.953f, 0.733f, 0.239f, 1.0f);
        }
        return p;
    }

    static std::wstring FormatWithSpaces(int64_t val) {
        bool neg = val < 0;
        uint64_t u = neg ? static_cast<uint64_t>(-val) : static_cast<uint64_t>(val);
        std::wstring raw = std::to_wstring(u);
        std::wstring out;
        out.reserve(raw.size() + raw.size() / 3 + 2);
        if (neg) out.push_back(L'-');
        size_t len = raw.size();
        for (size_t i = 0; i < len; ++i) {
            if (i > 0 && ((len - i) % 3 == 0)) out.push_back(L' ');
            out.push_back(raw[i]);
        }
        return out;
    }

    static D2D1_COLOR_F TierColor(SkillTier t, const Palette& p) {
        switch (t) {
            case SkillTier::Base:     return p.tierBase;
            case SkillTier::Great:    return p.tierGreat;
            case SkillTier::Awesome:  return p.tierAwesome;
            case SkillTier::Ultimate: return p.tierUltimate;
        }
        return p.tierBase;
    }

    static D2D1_COLOR_F GradeColor(int64_t chainTotal, const Palette& p) {
        if (chainTotal >= 250000LL) return D2D1::ColorF(1.00f, 0.93f, 0.65f, 1.0f);
        if (chainTotal >= 80000LL)  return p.accentHi;
        if (chainTotal >= 40000LL)  return p.accentMain;
        if (chainTotal >= 18000LL)  return p.tierAwesome;
        if (chainTotal >= 7500LL)   return p.tierGreat;
        return p.tierBase;
    }

    static D2D1_COLOR_F WithAlpha(D2D1_COLOR_F c, float a) {
        c.a *= std::clamp(a, 0.0f, 1.0f);
        return c;
    }

    static D2D1_COLOR_F LerpColor(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        return D2D1::ColorF(
            a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
            a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t);
    }

    static float EaseOutCubic(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        float inv = 1.0f - t;
        return 1.0f - inv * inv * inv;
    }

    static float EaseOutBack(float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        const float c1 = 1.55f, c3 = c1 + 1.0f;
        float x = t - 1.0f;
        return 1.0f + c3 * x * x * x + c1 * x * x;
    }

    ID2D1SolidColorBrush* Solid(D2D1_COLOR_F c) {
        curBrush_->SetColor(c);
        return curBrush_;
    }

    bool CreateHudTarget() {
        fireAtlas_.Reset();
        hudBrush_.Reset();
        rt_.Reset();
        wicBitmap_.Reset();

        if (FAILED(wicFactory_->CreateBitmap(kWidth, kHeight, GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapCacheOnLoad, &wicBitmap_))) return false;
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);
        if (FAILED(d2dFactory_->CreateWicBitmapRenderTarget(wicBitmap_.Get(), props, &rt_))) return false;
        rt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        return SUCCEEDED(rt_->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &hudBrush_));
    }

    bool CreateStatsTarget() {
        statsReady_ = false;
        statsBrush_.Reset();
        statsRt_.Reset();
        statsBitmap_.Reset();

        if (FAILED(wicFactory_->CreateBitmap(kStatsWidth, kStatsHeight, GUID_WICPixelFormat32bppPBGRA,
                                             WICBitmapCacheOnLoad, &statsBitmap_))) return false;
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);
        if (FAILED(d2dFactory_->CreateWicBitmapRenderTarget(statsBitmap_.Get(), props, &statsRt_))) return false;
        statsRt_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        statsRt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        if (FAILED(statsRt_->CreateSolidColorBrush(D2D1::ColorF(1, 1, 1, 1), &statsBrush_))) return false;
        statsPixels_.assign(static_cast<size_t>(kStatsWidth) * kStatsHeight * 4, 0);
        statsReady_ = true;
        return true;
    }

    std::wstring PickBestFontFamily() {
        Microsoft::WRL::ComPtr<IDWriteFontCollection> coll;
        if (SUCCEEDED(dwriteFactory_->GetSystemFontCollection(&coll))) {
            static const wchar_t* kCandidates[] = { L"Bahnschrift", L"Arial Narrow", L"Segoe UI" };
            for (const wchar_t* name : kCandidates) {
                UINT32 idx = 0; BOOL exists = FALSE;
                if (SUCCEEDED(coll->FindFamilyName(name, &idx, &exists)) && exists) return name;
            }
        }
        return L"Segoe UI";
    }

    void CreateTextFormats() {
        auto makeFmt = [&](float size, DWRITE_FONT_WEIGHT weight, DWRITE_FONT_STRETCH stretch,
                           Microsoft::WRL::ComPtr<IDWriteTextFormat>& out) {
            dwriteFactory_->CreateTextFormat(
                fontFamily_.c_str(), nullptr, weight, DWRITE_FONT_STYLE_NORMAL, stretch,
                size, L"en-us", &out);
            if (out) {
                out->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                out->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            }
        };

        makeFmt(92.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtScore_);
        makeFmt(60.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtMultBig_);
        makeFmt(15.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtGrade_);
        makeFmt(15.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtMicroTel_);
        makeFmt(25.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtRibbonLabel_);
        makeFmt(25.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtRibbonPts_);
        makeFmt(19.5f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_CONDENSED,      fmtHistoryLabel_);
        makeFmt(19.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtHistoryPts_);
        makeFmt(88.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtBankedTotal_);
        makeFmt(21.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStamp_);
        makeFmt(16.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtSummary_);

        makeFmt(12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStKicker_);
        makeFmt(26.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtStTitle_);
        makeFmt(14.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStTab_);
        makeFmt(18.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStRank_);
        makeFmt(12.2f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStCardLabel_);
        makeFmt(40.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtStHeroVal_);
        makeFmt(27.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtStMedVal_);
        makeFmt(12.8f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStSub_);
        makeFmt(13.5f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStTechName_);
        makeFmt(21.0f, DWRITE_FONT_WEIGHT_BOLD,      DWRITE_FONT_STRETCH_CONDENSED,      fmtStTechVal_);
        makeFmt(11.6f, DWRITE_FONT_WEIGHT_NORMAL,    DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStTip_);
        makeFmt(12.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STRETCH_SEMI_CONDENSED, fmtStFooter_);
    }

    void CreateStrokeStyles() {
        D2D1_STROKE_STYLE_PROPERTIES flatP = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER);
        d2dFactory_->CreateStrokeStyle(flatP, nullptr, 0, &strokeFlat_);

        D2D1_STROKE_STYLE_PROPERTIES roundP = D2D1::StrokeStyleProperties(
            D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        d2dFactory_->CreateStrokeStyle(roundP, nullptr, 0, &strokeRound_);
    }

    Microsoft::WRL::ComPtr<IDWriteTextLayout> MakeLayout(
        const std::wstring& text, IDWriteTextFormat* fmt, bool tabular = false, float maxW = 800.0f, float maxH = 24.0f
    ) {
        Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
        if (!fmt) return layout;
        dwriteFactory_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()),
                                         fmt, maxW, maxH, &layout);
        if (layout && tabular && tabularTypo_) {
            DWRITE_TEXT_RANGE all{ 0, static_cast<UINT32>(text.size()) };
            layout->SetTypography(tabularTypo_.Get(), all);
        }
        return layout;
    }

    static float MeasureLayoutWidth(IDWriteTextLayout* layout) {
        if (!layout) return 0.0f;
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(layout->GetMetrics(&m))) return m.widthIncludingTrailingWhitespace;
        return 0.0f;
    }

    void DrawShearedText(IDWriteTextLayout* layout, float x, float y, float pivotY,
                         D2D1_COLOR_F color, float alpha, const D2D1::Matrix3x2F& baseXf,
                         float shearDeg = -10.0f, bool strongShadow = true, ID2D1Brush* customBrush = nullptr) {
        if (!layout || alpha <= 0.002f) return;
        D2D1::Matrix3x2F skew = D2D1::Matrix3x2F::Skew(shearDeg, 0.0f, D2D1::Point2F(x, pivotY));
        curRt_->SetTransform(skew * baseXf);

        if (strongShadow) {
            curRt_->DrawTextLayout(D2D1::Point2F(x + 1.5f, y + 6.0f), layout,
                                   Solid(D2D1::ColorF(0.02f, 0.03f, 0.05f, 0.25f * alpha)));
            curRt_->DrawTextLayout(D2D1::Point2F(x - 1.2f, y + 1.2f), layout,
                                   Solid(D2D1::ColorF(0.02f, 0.03f, 0.05f, 0.22f * alpha)));
            curRt_->DrawTextLayout(D2D1::Point2F(x + 1.2f, y + 2.8f), layout,
                                   Solid(D2D1::ColorF(0.02f, 0.03f, 0.05f, 0.58f * alpha)));
        } else {
            curRt_->DrawTextLayout(D2D1::Point2F(x + 0.8f, y + 1.6f), layout,
                                   Solid(D2D1::ColorF(0.02f, 0.03f, 0.05f, 0.42f * alpha)));
        }

        curRt_->DrawTextLayout(D2D1::Point2F(x, y), layout,
                               customBrush ? customBrush : Solid(WithAlpha(color, alpha)));
        curRt_->SetTransform(baseXf);
    }

    void DrawPlainText(IDWriteTextLayout* layout, float x, float y, D2D1_COLOR_F color,
                       float alpha, bool shadow = false, ID2D1Brush* customBrush = nullptr) {
        if (!layout || alpha <= 0.002f) return;
        if (shadow) {
            curRt_->DrawTextLayout(D2D1::Point2F(x + 0.8f, y + 1.8f), layout,
                                   Solid(D2D1::ColorF(0.01f, 0.02f, 0.03f, 0.46f * alpha)));
        }
        curRt_->DrawTextLayout(D2D1::Point2F(x, y), layout,
                               customBrush ? customBrush : Solid(WithAlpha(color, alpha)));
    }

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> MakeAccentGrad(float y0, float y1, const Palette& pal, float alpha) {
        D2D1_GRADIENT_STOP stops[3] = {
            { 0.00f, WithAlpha(LerpColor(pal.accentHi, D2D1::ColorF(1, 1, 1, 1), 0.45f), alpha) },
            { 0.52f, WithAlpha(pal.accentHi, alpha) },
            { 1.00f, WithAlpha(pal.accentDark, alpha) }
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> br;
        if (SUCCEEDED(curRt_->CreateGradientStopCollection(stops, 3, &gsc))) {
            curRt_->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, y0), D2D1::Point2F(0, y1)),
                gsc.Get(), &br);
        }
        return br;
    }

    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> MakeRibbonInkBrush(float y, float h, float alpha) {
        D2D1_GRADIENT_STOP stops[2] = {
            { 0.0f, D2D1::ColorF(0.112f, 0.128f, 0.160f, 0.94f * alpha) },
            { 1.0f, D2D1::ColorF(0.050f, 0.058f, 0.076f, 0.96f * alpha) }
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> br;
        if (SUCCEEDED(curRt_->CreateGradientStopCollection(stops, 2, &gsc))) {
            curRt_->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, y), D2D1::Point2F(0, y + h)),
                gsc.Get(), &br);
        }
        return br;
    }

    Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildSlantedRectGeo(float x, float y, float w, float h, float slantPx) {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2dFactory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return nullptr;
        sink->BeginFigure(D2D1::Point2F(x + slantPx, y), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1::Point2F(x + w + slantPx, y));
        sink->AddLine(D2D1::Point2F(x + w, y + h));
        sink->AddLine(D2D1::Point2F(x, y + h));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return geo;
    }

    Microsoft::WRL::ComPtr<ID2D1PathGeometry> BuildChamferedRectGeo(float x, float y, float w, float h,
                                                                    float chamTL, float chamBR) {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2dFactory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return nullptr;
        sink->BeginFigure(D2D1::Point2F(x + chamTL, y), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1::Point2F(x + w, y));
        sink->AddLine(D2D1::Point2F(x + w, y + h - chamBR));
        sink->AddLine(D2D1::Point2F(x + w - chamBR, y + h));
        sink->AddLine(D2D1::Point2F(x, y + h));
        sink->AddLine(D2D1::Point2F(x, y + chamTL));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();
        return geo;
    }

    void FillSlantedRect(float x, float y, float w, float h, float slantPx,
                         ID2D1Brush* brush, float strokeW = 0.0f, ID2D1Brush* strokeBrush = nullptr) {
        auto geo = BuildSlantedRectGeo(x, y, w, h, slantPx);
        if (!geo) return;
        if (brush) curRt_->FillGeometry(geo.Get(), brush);
        if (strokeBrush && strokeW > 0.0f) curRt_->DrawGeometry(geo.Get(), strokeBrush, strokeW);
    }

    void DrawRibbonGlint(ID2D1Geometry* clipGeo, float x, float y, float w, float h, float glintAge, float alpha) {
        if (!clipGeo || glintAge <= 0.0f || glintAge >= 0.98f) return;
        float t = EaseOutCubic(glintAge);
        float gx = x - 70.0f + (w + 150.0f) * t;
        float bandW = 58.0f;
        float fade = std::sin(glintAge * 3.14159265f) * 0.28f * alpha;
        if (fade <= 0.005f) return;

        D2D1_GRADIENT_STOP stops[3] = {
            { 0.00f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f) },
            { 0.50f, D2D1::ColorF(1.0f, 0.99f, 0.94f, fade) },
            { 1.00f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.0f) }
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> lbr;
        if (FAILED(curRt_->CreateGradientStopCollection(stops, 3, &gsc))) return;
        if (FAILED(curRt_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(gx, y), D2D1::Point2F(gx + bandW, y + h * 0.25f)),
            gsc.Get(), &lbr))) return;

        Microsoft::WRL::ComPtr<ID2D1Layer> layer;
        if (SUCCEEDED(curRt_->CreateLayer(&layer))) {
            curRt_->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), clipGeo), layer.Get());
            FillSlantedRect(gx, y - 2.0f, bandW, h + 4.0f, 22.0f, lbr.Get());
            curRt_->PopLayer();
        }
    }

    void DrawArc(float cx, float cy, float radius, float startDeg, float sweepDeg,
                 ID2D1Brush* brush, float strokeWidth, ID2D1StrokeStyle* style) {
        if (sweepDeg <= 0.5f || !brush) return;
        if (sweepDeg >= 359.5f) {
            curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), radius, radius), brush, strokeWidth);
            return;
        }
        const float deg2rad = 3.1415926535f / 180.0f;
        float a0 = startDeg * deg2rad, a1 = (startDeg + sweepDeg) * deg2rad;
        D2D1_POINT_2F p0 = D2D1::Point2F(cx + std::cos(a0) * radius, cy + std::sin(a0) * radius);
        D2D1_POINT_2F p1 = D2D1::Point2F(cx + std::cos(a1) * radius, cy + std::sin(a1) * radius);

        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2dFactory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;

        sink->BeginFigure(p0, D2D1_FIGURE_BEGIN_HOLLOW);
        sink->AddArc(D2D1::ArcSegment(p1, D2D1::SizeF(radius, radius), 0.0f,
                                      D2D1_SWEEP_DIRECTION_CLOCKWISE,
                                      (sweepDeg > 180.0f) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL));
        sink->EndFigure(D2D1_FIGURE_END_OPEN);
        sink->Close();
        curRt_->DrawGeometry(geo.Get(), brush, strokeWidth, style);
    }

    void DrawGradeBadge(const wchar_t* label, float cx, float cy, D2D1_COLOR_F accent, float alpha,
                        const D2D1::Matrix3x2F& baseXf, float scale = 1.0f) {
        auto lay = MakeLayout(label, fmtGrade_.Get(), false, 68.0f, 30.0f);
        float tw = MeasureLayoutWidth(lay.Get());
        float bw = std::max(34.0f, tw + 20.0f) * scale;
        float bh = 23.0f * scale;
        float bx = cx - bw * 0.5f, by = cy - bh * 0.5f;

        auto geo = BuildChamferedRectGeo(bx, by, bw, bh, 5.0f * scale, 5.0f * scale);
        if (!geo) return;

        D2D1::Matrix3x2F cur;
        curRt_->GetTransform(&cur);
        curRt_->SetTransform(D2D1::Matrix3x2F::Translation(0.8f, 2.2f) * cur);
        curRt_->FillGeometry(geo.Get(), Solid(D2D1::ColorF(0.01f, 0.02f, 0.03f, 0.58f * alpha)));
        curRt_->SetTransform(cur);

        curRt_->FillGeometry(geo.Get(), Solid(D2D1::ColorF(0.070f, 0.082f, 0.108f, 0.96f * alpha)));
        curRt_->DrawGeometry(geo.Get(), Solid(WithAlpha(accent, alpha * 0.92f)), 1.45f);
        curRt_->FillRectangle(D2D1::RectF(bx + bw - 3.8f * scale, by + 1.5f, bx + bw - 1.4f, by + bh - 5.8f * scale),
                              Solid(WithAlpha(accent, alpha * 0.92f)));

        DrawShearedText(lay.Get(), cx - tw * 0.5f - 2.0f * scale, cy - 15.0f, cy, accent, alpha, baseXf, -7.0f, false);
    }

    // ========================================================================
    // All 23 Hand-Crafted Vector Motorsport Skill Emblems (includes SplitGap!)
    // ========================================================================
    void DrawSkillEmblem(SkillIcon icon, float cx, float cy, float r,
                         D2D1_COLOR_F fg, D2D1_COLOR_F accent, float alpha) {
        auto cFg  = WithAlpha(fg, alpha);
        auto cAcc = WithAlpha(accent, alpha);
        float sw  = std::max(1.3f, r * 0.17f);

        switch (icon) {
            case SkillIcon::Drift:
            case SkillIcon::EDrift: {
                curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.10f, cy), r * 0.76f, r * 0.82f), Solid(cFg), sw * 1.45f);
                curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.10f, cy), r * 0.34f, r * 0.38f), Solid(cFg), sw * 0.75f);
                for (int k = 0; k < 5; ++k) {
                    float a = k * 1.256637f - 0.4f;
                    curRt_->DrawLine(
                        D2D1::Point2F(cx + r * 0.10f + std::cos(a) * r * 0.34f, cy + std::sin(a) * r * 0.38f),
                        D2D1::Point2F(cx + r * 0.10f + std::cos(a) * r * 0.70f, cy + std::sin(a) * r * 0.74f),
                        Solid(cFg), sw * 0.65f);
                }
                curRt_->DrawLine(D2D1::Point2F(cx - r * 1.06f, cy - r * 0.36f), D2D1::Point2F(cx - r * 0.50f, cy - r * 0.36f), Solid(cAcc), sw * 0.85f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx - r * 1.20f, cy + r * 0.04f), D2D1::Point2F(cx - r * 0.60f, cy + r * 0.04f), Solid(cAcc), sw * 0.85f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.94f, cy + r * 0.44f), D2D1::Point2F(cx - r * 0.44f, cy + r * 0.44f), Solid(cAcc), sw * 0.75f, strokeRound_.Get());
                if (icon == SkillIcon::EDrift) {
                    curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.72f, cy - r * 0.68f), r * 0.24f, r * 0.24f), Solid(cAcc));
                }
                break;
            }
            case SkillIcon::Feint: {
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - r * 0.20f, cy + r * 0.68f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddLine(D2D1::Point2F(cx - r * 0.72f, cy + r * 0.08f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.72f, cy - r * 0.52f));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    curRt_->DrawGeometry(geo.Get(), Solid(cFg), sw * 1.1f, strokeRound_.Get());
                }
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.34f, cy - r * 0.64f), D2D1::Point2F(cx + r * 0.74f, cy - r * 0.52f), Solid(cAcc), sw, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.58f, cy - r * 0.14f), D2D1::Point2F(cx + r * 0.74f, cy - r * 0.52f), Solid(cAcc), sw, strokeRound_.Get());
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - r * 0.72f, cy + r * 0.08f), r * 0.20f, r * 0.20f), Solid(cAcc));
                break;
            }
            case SkillIcon::Transition: {
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - r * 0.76f, cy + r * 0.56f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddBezier(D2D1::BezierSegment(
                        D2D1::Point2F(cx - r * 0.76f, cy - r * 0.56f),
                        D2D1::Point2F(cx + r * 0.76f, cy + r * 0.56f),
                        D2D1::Point2F(cx + r * 0.76f, cy - r * 0.56f)));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    curRt_->DrawGeometry(geo.Get(), Solid(cFg), sw * 1.1f, strokeRound_.Get());
                }
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.38f, cy - r * 0.56f), D2D1::Point2F(cx + r * 0.78f, cy - r * 0.58f), Solid(cAcc), sw, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.76f, cy - r * 0.16f), D2D1::Point2F(cx + r * 0.78f, cy - r * 0.58f), Solid(cAcc), sw, strokeRound_.Get());
                break;
            }
            case SkillIcon::Manji: {
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - r * 0.90f, cy + r * 0.45f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddLine(D2D1::Point2F(cx - r * 0.36f, cy - r * 0.45f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.24f, cy + r * 0.45f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.86f, cy - r * 0.45f));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    curRt_->DrawGeometry(geo.Get(), Solid(cFg), sw * 1.1f, strokeRound_.Get());
                }
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - r * 0.36f, cy - r * 0.45f), r * 0.19f, r * 0.19f), Solid(cAcc));
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.24f, cy + r * 0.45f), r * 0.19f, r * 0.19f), Solid(cAcc));
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.86f, cy - r * 0.45f), r * 0.21f, r * 0.21f), Solid(cAcc));
                break;
            }
            case SkillIcon::ChokuDori: {
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.88f, cy - r * 0.42f), D2D1::Point2F(cx + r * 0.88f, cy - r * 0.42f), Solid(WithAlpha(cFg, 0.55f)), sw * 0.8f);
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.88f, cy + r * 0.42f), D2D1::Point2F(cx + r * 0.88f, cy + r * 0.42f), Solid(WithAlpha(cFg, 0.55f)), sw * 0.8f);
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.44f, cy + r * 0.42f), D2D1::Point2F(cx + r * 0.44f, cy - r * 0.42f), Solid(cAcc), sw * 1.5f, strokeRound_.Get());
                break;
            }
            case SkillIcon::FigureEight: {
                curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx - r * 0.44f, cy), r * 0.42f, r * 0.46f), Solid(cFg), sw);
                curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.44f, cy), r * 0.42f, r * 0.46f), Solid(cAcc), sw);
                break;
            }
            case SkillIcon::BackwardEntry: {
                DrawArc(cx, cy + r * 0.08f, r * 0.68f, -155.0f, 225.0f, Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.56f, cy - r * 0.24f), D2D1::Point2F(cx - r * 0.88f, cy + r * 0.22f), Solid(cFg), sw * 1.05f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.56f, cy - r * 0.24f), D2D1::Point2F(cx - r * 0.14f, cy - r * 0.10f), Solid(cFg), sw * 1.05f, strokeRound_.Get());
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.24f, cy + r * 0.12f), r * 0.20f, r * 0.20f), Solid(cFg));
                break;
            }
            case SkillIcon::DeepAngle: {
                float ox = cx - r * 0.65f, oy = cy + r * 0.56f;
                curRt_->DrawLine(D2D1::Point2F(ox, oy), D2D1::Point2F(cx + r * 0.84f, oy), Solid(cFg), sw, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(ox, oy), D2D1::Point2F(cx + r * 0.22f, cy - r * 0.72f), Solid(cFg), sw * 1.1f, strokeRound_.Get());
                DrawArc(ox, oy, r * 0.88f, -60.0f, 60.0f, Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                break;
            }
            case SkillIcon::HighSpeed: {
                for (int i = 0; i < 3; ++i) {
                    float ox = (i - 1) * r * 0.44f;
                    D2D1_COLOR_F col = (i == 2) ? cAcc : cFg;
                    curRt_->DrawLine(D2D1::Point2F(cx + ox - r * 0.20f, cy - r * 0.56f), D2D1::Point2F(cx + ox + r * 0.24f, cy), Solid(col), sw * 1.05f, strokeRound_.Get());
                    curRt_->DrawLine(D2D1::Point2F(cx + ox + r * 0.24f, cy), D2D1::Point2F(cx + ox - r * 0.20f, cy + r * 0.56f), Solid(col), sw * 1.05f, strokeRound_.Get());
                }
                break;
            }
            case SkillIcon::DriftTap: {
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.62f, cy - r * 0.75f), D2D1::Point2F(cx + r * 0.34f, cy + r * 0.75f), Solid(cFg), sw * 1.3f, strokeFlat_.Get());
                float sx = cx + r * 0.20f, sy = cy;
                curRt_->DrawLine(D2D1::Point2F(sx, sy), D2D1::Point2F(cx - r * 0.72f, cy - r * 0.52f), Solid(cAcc), sw * 0.95f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(sx, sy), D2D1::Point2F(cx - r * 0.86f, cy + r * 0.05f), Solid(cAcc), sw * 1.05f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(sx, sy), D2D1::Point2F(cx - r * 0.56f, cy + r * 0.62f), Solid(cAcc), sw * 0.95f, strokeRound_.Get());
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), r * 0.21f, r * 0.21f), Solid(cFg));
                break;
            }
            case SkillIcon::NearMiss: {
                for (int i = 0; i < 2; ++i) {
                    float ox = (i == 0) ? -r * 0.30f : r * 0.24f;
                    D2D1_COLOR_F col = (i == 0) ? cAcc : cFg;
                    curRt_->DrawLine(D2D1::Point2F(cx + ox - r * 0.28f, cy - r * 0.58f), D2D1::Point2F(cx + ox + r * 0.28f, cy), Solid(col), sw * 1.15f, strokeRound_.Get());
                    curRt_->DrawLine(D2D1::Point2F(cx + ox + r * 0.28f, cy), D2D1::Point2F(cx + ox - r * 0.28f, cy + r * 0.58f), Solid(col), sw * 1.15f, strokeRound_.Get());
                }
                break;
            }
            case SkillIcon::SplitGap: {
                // Iconic twin cars on left & right with slanted drift stripe slicing straight between them!
                curRt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx - r * 0.96f, cy - r * 0.48f, cx - r * 0.44f, cy + r * 0.48f), 2.2f, 2.2f), Solid(WithAlpha(cFg, 0.62f)));
                curRt_->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(cx + r * 0.44f, cy - r * 0.48f, cx + r * 0.96f, cy + r * 0.48f), 2.2f, 2.2f), Solid(WithAlpha(cFg, 0.62f)));
                FillSlantedRect(cx - r * 0.26f, cy - r * 0.68f, r * 0.36f, r * 1.36f, r * 0.26f, Solid(cAcc));
                break;
            }
            case SkillIcon::DriftPass: {
                curRt_->FillRoundedRectangle(
                    D2D1::RoundedRect(D2D1::RectF(cx - r * 0.78f, cy - r * 0.42f, cx - r * 0.26f, cy + r * 0.42f), 2.5f, 2.5f),
                    Solid(WithAlpha(cFg, 0.55f)));
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx + r * 0.16f, cy + r * 0.68f), D2D1_FIGURE_BEGIN_HOLLOW);
                    sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(
                        D2D1::Point2F(cx + r * 0.72f, cy), D2D1::Point2F(cx + r * 0.20f, cy - r * 0.66f)));
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    sink->Close();
                    curRt_->DrawGeometry(geo.Get(), Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                }
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.20f, cy - r * 0.66f), D2D1::Point2F(cx + r * 0.56f, cy - r * 0.52f), Solid(cFg), sw * 0.95f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.20f, cy - r * 0.66f), D2D1::Point2F(cx + r * 0.12f, cy - r * 0.28f), Solid(cFg), sw * 0.95f, strokeRound_.Get());
                break;
            }
            case SkillIcon::DoorToDoor: {
                FillSlantedRect(cx - r * 0.76f, cy - r * 0.46f, r * 0.46f, r * 0.92f, r * 0.34f, Solid(WithAlpha(cFg, 0.78f)));
                FillSlantedRect(cx - r * 0.04f, cy - r * 0.46f, r * 0.46f, r * 0.92f, r * 0.34f, Solid(cAcc));
                break;
            }
            case SkillIcon::Air: {
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.78f, cy + r * 0.58f), D2D1::Point2F(cx + r * 0.72f, cy + r * 0.58f), Solid(cFg), sw * 0.95f, strokeFlat_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.68f, cy + r * 0.14f), D2D1::Point2F(cx, cy - r * 0.58f), Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx, cy - r * 0.58f), D2D1::Point2F(cx + r * 0.68f, cy + r * 0.14f), Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                break;
            }
            case SkillIcon::Burnout: {
                curRt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy + r * 0.16f), r * 0.56f, r * 0.56f), Solid(cFg), sw * 1.3f);
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.40f, cy - r * 0.68f), D2D1::Point2F(cx - r * 0.22f, cy - r * 0.42f), Solid(cAcc), sw * 0.95f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.04f, cy - r * 0.78f), D2D1::Point2F(cx + r * 0.16f, cy - r * 0.48f), Solid(cAcc), sw * 0.95f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.46f, cy - r * 0.62f), D2D1::Point2F(cx + r * 0.44f, cy - r * 0.34f), Solid(cAcc), sw * 0.95f, strokeRound_.Get());
                break;
            }
            case SkillIcon::Donut: {
                DrawArc(cx, cy, r * 0.78f, -35.0f, 315.0f, Solid(cFg), sw * 1.10f, strokeRound_.Get());
                DrawArc(cx, cy, r * 0.42f,  60.0f, 285.0f, Solid(cAcc), sw * 1.00f, strokeRound_.Get());
                break;
            }
            case SkillIcon::Spin360: {
                DrawArc(cx, cy, r * 0.68f, -60.0f, 290.0f, Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.35f, cy - r * 0.84f), D2D1::Point2F(cx + r * 0.46f, cy - r * 0.42f), Solid(cFg), sw, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.08f, cy - r * 0.54f), D2D1::Point2F(cx + r * 0.46f, cy - r * 0.42f), Solid(cFg), sw, strokeRound_.Get());
                break;
            }
            case SkillIcon::JTurn: {
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.58f, cy + r * 0.66f), D2D1::Point2F(cx - r * 0.58f, cy - r * 0.12f), Solid(cFg), sw * 1.1f, strokeRound_.Get());
                DrawArc(cx, cy - r * 0.12f, r * 0.58f, -180.0f, 180.0f, Solid(cAcc), sw * 1.15f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.58f, cy - r * 0.12f), D2D1::Point2F(cx + r * 0.58f, cy + r * 0.56f), Solid(cAcc), sw * 1.1f, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.30f, cy + r * 0.28f), D2D1::Point2F(cx + r * 0.58f, cy + r * 0.58f), Solid(cFg), sw, strokeRound_.Get());
                curRt_->DrawLine(D2D1::Point2F(cx + r * 0.86f, cy + r * 0.28f), D2D1::Point2F(cx + r * 0.58f, cy + r * 0.58f), Solid(cFg), sw, strokeRound_.Get());
                break;
            }
            case SkillIcon::TwoWheels: {
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.86f, cy + r * 0.56f), D2D1::Point2F(cx + r * 0.86f, cy + r * 0.56f), Solid(WithAlpha(cFg, 0.55f)), sw * 0.85f);
                curRt_->DrawLine(D2D1::Point2F(cx - r * 0.44f, cy + r * 0.42f), D2D1::Point2F(cx + r * 0.52f, cy - r * 0.42f), Solid(cAcc), sw * 1.25f, strokeRound_.Get());
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx - r * 0.46f, cy + r * 0.40f), r * 0.24f, r * 0.24f), Solid(cFg));
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx + r * 0.52f, cy - r * 0.42f), r * 0.24f, r * 0.24f), Solid(cFg));
                break;
            }
            case SkillIcon::NitroDrift: {
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx + r * 0.16f, cy - r * 0.76f), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLine(D2D1::Point2F(cx - r * 0.56f, cy + r * 0.08f));
                    sink->AddLine(D2D1::Point2F(cx - r * 0.04f, cy + r * 0.08f));
                    sink->AddLine(D2D1::Point2F(cx - r * 0.22f, cy + r * 0.78f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.58f, cy - r * 0.08f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.06f, cy - r * 0.08f));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    curRt_->FillGeometry(geo.Get(), Solid(cAcc));
                }
                break;
            }
            case SkillIcon::CrownPB: {
                Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
                Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
                if (SUCCEEDED(d2dFactory_->CreatePathGeometry(&geo)) && SUCCEEDED(geo->Open(&sink))) {
                    sink->BeginFigure(D2D1::Point2F(cx - r * 0.78f, cy + r * 0.52f), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLine(D2D1::Point2F(cx - r * 0.86f, cy - r * 0.36f));
                    sink->AddLine(D2D1::Point2F(cx - r * 0.36f, cy + r * 0.04f));
                    sink->AddLine(D2D1::Point2F(cx,             cy - r * 0.62f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.36f, cy + r * 0.04f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.86f, cy - r * 0.36f));
                    sink->AddLine(D2D1::Point2F(cx + r * 0.78f, cy + r * 0.52f));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    curRt_->FillGeometry(geo.Get(), Solid(cAcc));
                }
                break;
            }
        }
    }

    // ========================================================================
    // STATE 1: CONCEPT 6 — FH6 EDITORIAL FUSION (Approved Clean Design!)
    //   - Clean telemetry strip above: "542 m  /  62° ◄  /  PRO"
    //   - Satin Gold "36 930"  /  Stark White "×5.0" (NO circle, NO heavy box!)
    //   - Sleek gold multiplier charge underline directly below "×5.0"
    //   - Crisp white grace bar spanning beneath score + multiplier
    //   - Weightless smoked-glass primary ribbon with angled gold left blade
    //   - Crisp floating cascading skill history lines underneath
    // ========================================================================
    void DrawActiveConcept6(const HudSnapshot& s, const Palette& pal, float alpha, const D2D1::Matrix3x2F& rootXf) {
        const float centerX = kWidth * 0.5f;

        // 1. Clean single-line micro-telemetry above centerpiece ("542 m  /  62° ◄  /  PRO")
        {
            std::wstring telLine;
            if (s.showDistance && s.chainMeters >= 5.0) {
                telLine += FormatDistance(s.chainMeters);
            }
            if (s.showAngle && (s.isDriftingNow || s.slipAngleDeg >= 10.0f)) {
                if (!telLine.empty()) telLine += L"   /   ";
                wchar_t ab[24];
                int deg = std::clamp(static_cast<int>(std::lround(s.slipAngleDeg)), 0, 145);
                if (s.isDriftingNow && s.driftDir < 0)      swprintf_s(ab, L"%d\u00B0 \u25C4", deg);
                else if (s.isDriftingNow && s.driftDir > 0) swprintf_s(ab, L"%d\u00B0 \u25BA", deg);
                else                                        swprintf_s(ab, L"%d\u00B0", deg);
                telLine += ab;
            }
            if (s.manjiLinks >= 2) {
                if (!telLine.empty()) telLine += L"   /   ";
                wchar_t mb[24]; swprintf_s(mb, L"MANJI \u00D7%d", s.manjiLinks);
                telLine += mb;
            } else if (s.showGrade) {
                if (!telLine.empty()) telLine += L"   /   ";
                int64_t liveTot = static_cast<int64_t>(std::llround(static_cast<double>(s.displayScore) * s.multiplier));
                telLine += DriftRecords::ChainGradeLabel(liveTot);
            }
            if (!telLine.empty()) {
                auto tl = MakeLayout(telLine, fmtMicroTel_.Get(), true, 480.0f, 24.0f);
                float tw = MeasureLayoutWidth(tl.Get());
                D2D1_COLOR_F tCol = (s.isDeepAngle || s.manjiLinks >= 2) ? pal.accentHi : D2D1::ColorF(1, 1, 1, 0.94f);
                DrawShearedText(tl.Get(), centerX - tw * 0.5f, 16.0f, 28.0f, tCol, alpha, rootXf, -8.5f, true);
            }
        }

        // 2. Hero Score ("36 930")  /  Stark White Multiplier ("×5.0")
        std::wstring scoreStr = FormatWithSpaces(s.displayScore);
        wchar_t multBuf[24];
        swprintf_s(multBuf, L"\u00D7%.1f", s.multiplier);

        auto lScore = MakeLayout(scoreStr, fmtScore_.Get(),   true, 420.0f, 102.0f);
        auto lMult  = MakeLayout(multBuf,  fmtMultBig_.Get(), true, 180.0f, 76.0f);
        float sw = MeasureLayoutWidth(lScore.Get());
        float mw = MeasureLayoutWidth(lMult.Get());
        const float slashSpace = 36.0f;
        const float totW = sw + slashSpace + mw;
        const float sx = centerX - totW * 0.5f;

        // Satin metallic championship-gold score with smooth scale pop
        float scoreScale = 1.0f + s.scorePulse * 0.05f;
        D2D1::Matrix3x2F scoreXf = D2D1::Matrix3x2F::Scale(scoreScale, scoreScale,
            D2D1::Point2F(sx + sw * 0.5f, 88.0f)) * rootXf;
        auto goldBr = MakeAccentGrad(46.0f, 134.0f, pal, alpha);
        DrawShearedText(lScore.Get(), sx, 38.0f, 88.0f, pal.accentHi, alpha, scoreXf, -11.0f, true, goldBr.Get());

        // Clean crisp slanted divider slash "/"
        const float slX = sx + sw + 17.0f;
        curRt_->SetTransform(rootXf);
        curRt_->DrawLine(D2D1::Point2F(slX + 8.0f, 60.0f), D2D1::Point2F(slX - 4.0f, 116.0f),
                         Solid(D2D1::ColorF(0.01f, 0.02f, 0.04f, 0.46f * alpha)), 4.0f);
        curRt_->DrawLine(D2D1::Point2F(slX + 7.0f, 59.0f), D2D1::Point2F(slX - 5.0f, 115.0f),
                         Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.76f * alpha)), 2.2f);

        // Stark white multiplier "×5.0" + subtle editorial pulse + slim gold charge bar directly underneath!
        const float mx = slX + 19.0f;
        float multScale = 1.0f + s.multPulse * 0.18f;
        D2D1::Matrix3x2F multXf = D2D1::Matrix3x2F::Scale(multScale, multScale,
            D2D1::Point2F(mx + mw * 0.45f, 90.0f)) * rootXf;
        DrawShearedText(lMult.Get(), mx, 51.0f, 90.0f, pal.textWhite, alpha, multXf, -10.5f, true);

        // Expanding crisp horizontal gold flash on multiplier step-up
        if (s.ringWave > 0.0f && s.ringWave < 1.0f) {
            float wa = (1.0f - s.ringWave) * 0.72f * alpha;
            float spread = s.ringWave * 28.0f;
            FillSlantedRect(mx - 4.0f - spread * 0.5f, 119.0f, mw + 4.0f + spread, 4.0f, 2.0f,
                            Solid(WithAlpha(pal.accentHi, wa)));
        }

        // Embedded slim gold multiplier charge bar directly beneath "×5.0"
        curRt_->SetTransform(rootXf);
        const float mpW = std::max(64.0f, mw + 4.0f);
        FillSlantedRect(mx - 4.0f, 119.0f, mpW, 4.2f, 2.0f, Solid(D2D1::ColorF(0.05f, 0.06f, 0.09f, 0.56f * alpha)));
        float mpFill = std::clamp(s.multProgress, 0.04f, 1.0f);
        FillSlantedRect(mx - 4.0f, 119.0f, mpW * mpFill, 4.2f, 2.0f, Solid(WithAlpha(pal.accentHi, alpha)));

        // 3. Clean Slim Horizontal Grace Bar beneath entire score + multiplier cluster
        const float barW = std::max(270.0f, totW + 6.0f);
        const float barX = centerX - barW * 0.5f;
        const float barY = 138.0f;
        const float barH = 5.5f;
        {
            FillSlantedRect(barX + 1.0f, barY + 2.0f, barW, barH, 2.5f, Solid(D2D1::ColorF(0.01f, 0.02f, 0.04f, 0.38f * alpha)));
            FillSlantedRect(barX, barY, barW, barH, 2.5f, Solid(D2D1::ColorF(0.05f, 0.06f, 0.09f, 0.58f * alpha)));

            float fillFrac = std::clamp(s.graceFraction, 0.0f, 1.0f);
            D2D1_COLOR_F fillCol = pal.textWhite;
            if (!s.isDriftingNow && fillFrac < 0.32f) {
                float warnPulse = 0.5f + 0.5f * std::sin(s.stateTimer * 18.0f);
                fillCol = LerpColor(pal.accentMain, D2D1::ColorF(0.98f, 0.42f, 0.20f, 1.0f), warnPulse * 0.65f);
            }
            if (fillFrac > 0.01f) {
                FillSlantedRect(barX, barY, std::max(4.0f, barW * fillFrac), barH, 2.5f, Solid(WithAlpha(fillCol, alpha)));
            }
        }

        // 4. Weightless Smoked-Glass Primary Skill Ribbon (fading cleanly right!) + Specular Glint
        if (!s.skills.empty()) {
            const auto& primary = s.skills[0];
            float entryT  = EaseOutBack(std::min(1.0f, primary.age / 0.20f));
            float pAlpha  = alpha * std::min(1.0f, primary.age / 0.09f);
            float pSlideX = (1.0f - std::min(1.0f, primary.age / 0.15f)) * -20.0f;

            std::wstring ptsStr = L"+" + FormatWithCommas(primary.points);
            auto lblLay = MakeLayout(primary.label, fmtRibbonLabel_.Get(), false, 400.0f, 48.0f);
            auto ptsLay = MakeLayout(ptsStr,        fmtRibbonPts_.Get(),   true,  160.0f, 48.0f);
            float lblW  = MeasureLayoutWidth(lblLay.Get());
            float ptsW  = MeasureLayoutWidth(ptsLay.Get());

            const float ribH     = 46.0f;
            const float ribSlant = 12.0f;
            const float ribW     = std::max(380.0f, 68.0f + lblW + 34.0f + ptsW + 52.0f);
            const float ribX     = centerX - (ribW + ribSlant) * 0.5f + pSlideX;
            const float ribY     = 166.0f;

            D2D1::Matrix3x2F ribXf = D2D1::Matrix3x2F::Scale(
                0.96f + 0.04f * entryT, 0.96f + 0.04f * entryT,
                D2D1::Point2F(centerX, ribY + ribH * 0.5f)) * rootXf;
            curRt_->SetTransform(ribXf);

            D2D1_COLOR_F accentCol = TierColor(primary.tier, pal);
            auto bodyGeo = BuildSlantedRectGeo(ribX, ribY, ribW, ribH, ribSlant);

            // Smoked-glass horizontal fade brush (opaque left anchor -> softly dissolving right edge!)
            D2D1_GRADIENT_STOP gs[3] = {
                { 0.00f, D2D1::ColorF(0.055f, 0.065f, 0.092f, 0.92f * pAlpha) },
                { 0.78f, D2D1::ColorF(0.055f, 0.065f, 0.092f, 0.76f * pAlpha) },
                { 1.00f, D2D1::ColorF(0.055f, 0.065f, 0.092f, 0.00f)          }
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> smokeBr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(gs, 3, &gsc))) {
                curRt_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(ribX, ribY), D2D1::Point2F(ribX + ribW + ribSlant, ribY)),
                    gsc.Get(), &smokeBr);
            }

            if (bodyGeo && smokeBr) {
                curRt_->FillGeometry(bodyGeo.Get(), smokeBr.Get());
                // Subtle fading top specular hairline
                curRt_->DrawLine(D2D1::Point2F(ribX + ribSlant + 6.0f, ribY + 0.8f),
                                 D2D1::Point2F(ribX + ribW * 0.72f, ribY + 0.8f),
                                 Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.20f * pAlpha)), 1.0f);
                DrawRibbonGlint(bodyGeo.Get(), ribX, ribY, ribW + ribSlant, ribH, s.ribbonGlintAge, pAlpha);
            }

            // Signature crisp angled left accent blade!
            FillSlantedRect(ribX, ribY, 5.5f, ribH, ribSlant, Solid(WithAlpha(accentCol, pAlpha)));

            DrawSkillEmblem(primary.icon, ribX + 37.0f, ribY + ribH * 0.5f, 13.5f, pal.textWhite, accentCol, pAlpha);
            DrawShearedText(lblLay.Get(), ribX + 64.0f, ribY - 1.0f, ribY + ribH * 0.5f, pal.textWhite, pAlpha, ribXf, -8.5f, false);
            DrawShearedText(ptsLay.Get(), ribX + ribW - ptsW - 44.0f, ribY - 1.0f, ribY + ribH * 0.5f, accentCol, pAlpha, ribXf, -8.5f, true);

            curRt_->SetTransform(rootXf);

            // 5. Weightless Crisp Floating Skill History Lines below (Concept 6 style!)
            for (size_t i = 1; i < s.skills.size() && i <= 2; ++i) {
                const auto& hist = s.skills[i];
                float hAlpha = alpha * ((i == 1) ? 0.92f : 0.62f);
                if (hist.age > 3.5f) hAlpha *= std::max(0.0f, 1.0f - (hist.age - 3.5f) * 1.2f);
                if (hAlpha <= 0.03f) continue;

                std::wstring hPts = L"+" + FormatWithCommas(hist.points);
                auto hlLay = MakeLayout(hist.label, fmtHistoryLabel_.Get(), false, 300.0f, 28.0f);
                auto hpLay = MakeLayout(hPts,       fmtHistoryPts_.Get(),   true,  120.0f, 28.0f);
                float hlw  = MeasureLayoutWidth(hlLay.Get());
                float hpw  = MeasureLayoutWidth(hpLay.Get());
                float tw   = hlw + 16.0f + hpw;
                float hx   = centerX - tw * 0.5f;
                float hy   = 226.0f + static_cast<float>(i - 1) * 30.0f;

                D2D1_COLOR_F hAcc = TierColor(hist.tier, pal);
                DrawShearedText(hlLay.Get(), hx, hy, hy + 14.0f, pal.textWhite, hAlpha, rootXf, -8.0f, true);
                DrawShearedText(hpLay.Get(), hx + hlw + 16.0f, hy, hy + 14.0f, hAcc, hAlpha, rootXf, -8.0f, true);
            }
        }
    }

    // ========================================================================
    // STATE 2: CHAMPIONSHIP PODIUM BANKED PAYOUT
    // ========================================================================
    void DrawBankedState(const HudSnapshot& s, const Palette& pal, float alpha, const D2D1::Matrix3x2F& rootXf) {
        const float centerX = kWidth * 0.5f;

        const float rollT = EaseOutCubic(std::clamp(s.stateTimer / 0.45f, 0.0f, 1.0f));
        const int64_t startVal = (s.bankedRaw > 0 && s.bankedRaw < s.finalTotal) ? s.bankedRaw : s.finalTotal;
        const int64_t shownVal = startVal + static_cast<int64_t>(std::llround(static_cast<double>(s.finalTotal - startVal) * rollT));
        const float popScale   = 1.0f + std::max(0.0f, 1.0f - s.stateTimer * 3.4f) * 0.12f;

        const float plY = 76.0f, plH = 98.0f, plW = 540.0f;
        {
            D2D1_GRADIENT_STOP stops[3] = {
                { 0.00f, D2D1::ColorF(0.04f, 0.05f, 0.07f, 0.00f) },
                { 0.50f, D2D1::ColorF(0.04f, 0.05f, 0.07f, 0.72f * alpha) },
                { 1.00f, D2D1::ColorF(0.04f, 0.05f, 0.07f, 0.00f) }
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> vbr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(stops, 3, &gsc)) &&
                SUCCEEDED(curRt_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(centerX - plW * 0.5f, plY),
                                                        D2D1::Point2F(centerX + plW * 0.5f, plY)),
                    gsc.Get(), &vbr))) {
                curRt_->FillRectangle(D2D1::RectF(centerX - plW * 0.5f, plY, centerX + plW * 0.5f, plY + plH), vbr.Get());
            }

            D2D1_GRADIENT_STOP lStops[3] = {
                { 0.00f, WithAlpha(pal.accentMain, 0.0f) },
                { 0.50f, WithAlpha(pal.accentMain, 0.72f * alpha) },
                { 1.00f, WithAlpha(pal.accentMain, 0.0f) }
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> lgsc;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> lbr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(lStops, 3, &lgsc)) &&
                SUCCEEDED(curRt_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(centerX - 240.0f, plY),
                                                        D2D1::Point2F(centerX + 240.0f, plY)),
                    lgsc.Get(), &lbr))) {
                curRt_->FillRectangle(D2D1::RectF(centerX - 240.0f, plY,              centerX + 240.0f, plY + 1.5f), lbr.Get());
                curRt_->FillRectangle(D2D1::RectF(centerX - 240.0f, plY + plH - 1.5f, centerX + 240.0f, plY + plH),  lbr.Get());
            }
        }

        if (s.isNewPB && s.showPbBadge) {
            const float stampH = 34.0f, stampSlant = 11.0f;
            auto pbLay = MakeLayout(L"NEW PERSONAL BEST", fmtStamp_.Get(), false, 340.0f, 38.0f);
            float pbW  = MeasureLayoutWidth(pbLay.Get());
            const float iconW = 24.0f, gap = 9.0f;
            const float contentW = iconW + gap + pbW;
            const float stampW = contentW + 58.0f;
            const float sx = centerX - (stampW + stampSlant) * 0.5f;
            const float sy = 26.0f;

            auto brInk = MakeRibbonInkBrush(sy, stampH, alpha);
            auto geo   = BuildSlantedRectGeo(sx, sy, stampW, stampH, stampSlant);
            FillSlantedRect(sx + 2.0f, sy + 4.0f, stampW, stampH, stampSlant, Solid(D2D1::ColorF(0.01f, 0.02f, 0.03f, 0.42f * alpha)));
            if (geo) {
                curRt_->FillGeometry(geo.Get(), brInk.Get());
                curRt_->DrawGeometry(geo.Get(), Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f * alpha)), 0.9f);
                DrawRibbonGlint(geo.Get(), sx, sy, stampW + stampSlant, stampH, std::clamp(s.stateTimer / 0.72f, 0.0f, 1.0f), alpha);
            }
            FillSlantedRect(sx, sy, 6.5f, stampH, stampSlant, Solid(WithAlpha(pal.accentMain, alpha)));
            FillSlantedRect(sx + stampW - 6.5f, sy, 6.5f, stampH, stampSlant, Solid(WithAlpha(pal.accentMain, alpha)));

            float contentStart = centerX - contentW * 0.5f;
            DrawSkillEmblem(SkillIcon::CrownPB, contentStart + 10.0f, sy + stampH * 0.5f, 9.8f, pal.textWhite, pal.accentMain, alpha);
            DrawShearedText(pbLay.Get(), contentStart + iconW + gap, sy - 2.0f, sy + stampH * 0.5f, pal.accentHi, alpha, rootXf, -8.5f, false);
        } else {
            std::wstring hdr = L"DRIFT CHAIN COMPLETE";
            if (s.bankedRaw > 0 && s.multiplier > 1.05f) {
                wchar_t fb[64];
                swprintf_s(fb, L"   \u2022   %s \u00D7 %.1f", FormatWithSpaces(s.bankedRaw).c_str(), s.multiplier);
                hdr += fb;
            }
            auto hLay = MakeLayout(hdr, fmtMicroTel_.Get(), true, 460.0f, 24.0f);
            float hw  = MeasureLayoutWidth(hLay.Get());
            DrawShearedText(hLay.Get(), centerX - hw * 0.5f, 42.0f, 54.0f, pal.accentHi, alpha, rootXf, -8.0f, true);
        }

        std::wstring totStr = L"+" + FormatWithSpaces(shownVal);
        auto totLay = MakeLayout(totStr, fmtBankedTotal_.Get(), true, 640.0f, 120.0f);
        float totW  = MeasureLayoutWidth(totLay.Get());
        float totX  = centerX - totW * 0.5f;
        float totY  = 66.0f;

        auto goldGrad = MakeAccentGrad(totY + 20.0f, totY + 100.0f, pal, alpha);
        D2D1::Matrix3x2F totXf = D2D1::Matrix3x2F::Scale(popScale, popScale,
            D2D1::Point2F(centerX, totY + 54.0f)) * rootXf;
        DrawShearedText(totLay.Get(), totX, totY, totY + 54.0f, pal.accentHi, alpha, totXf, -10.5f, true, goldGrad.Get());

        if (s.stateTimer < 0.78f) {
            float burstT = s.stateTimer / 0.78f;
            float bAlpha = (1.0f - burstT) * 0.85f * alpha;
            float spread = 24.0f + EaseOutCubic(burstT) * 48.0f;
            auto* brTick = Solid(WithAlpha(pal.accentMain, bAlpha));
            float midY = totY + 58.0f;
            curRt_->DrawLine(D2D1::Point2F(totX - spread, midY - 12.0f), D2D1::Point2F(totX - spread - 24.0f, midY - 12.0f), brTick, 3.0f);
            curRt_->DrawLine(D2D1::Point2F(totX - spread + 4.0f, midY + 5.0f), D2D1::Point2F(totX - spread - 14.0f, midY + 5.0f), brTick, 2.2f);
            curRt_->DrawLine(D2D1::Point2F(totX + totW + spread, midY - 12.0f), D2D1::Point2F(totX + totW + spread + 24.0f, midY - 12.0f), brTick, 3.0f);
            curRt_->DrawLine(D2D1::Point2F(totX + totW + spread - 4.0f, midY + 5.0f), D2D1::Point2F(totX + totW + spread + 14.0f, midY + 5.0f), brTick, 2.2f);
        }

        std::wstring subText = L"SKILL CHAIN BANKED";
        if (s.cashAwarded > 0) subText += L"   \u2022   +$" + FormatWithCommas(s.cashAwarded);
        auto subLay = MakeLayout(subText, fmtStamp_.Get(), true, 520.0f, 40.0f);
        float subW  = MeasureLayoutWidth(subLay.Get());
        const float sh = 38.0f, ss = 12.0f, sw = subW + 66.0f;
        const float sx = centerX - (sw + ss) * 0.5f - (s.showGrade ? 18.0f : 0.0f);
        const float sy = 190.0f;

        auto brInk  = MakeRibbonInkBrush(sy, sh, alpha * 0.96f);
        auto ribGeo = BuildSlantedRectGeo(sx, sy, sw, sh, ss);
        FillSlantedRect(sx + 2.0f, sy + 4.0f, sw, sh, ss, Solid(D2D1::ColorF(0.01f, 0.02f, 0.03f, 0.42f * alpha)));
        if (ribGeo) {
            curRt_->FillGeometry(ribGeo.Get(), brInk.Get());
            curRt_->DrawGeometry(ribGeo.Get(), Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f * alpha)), 0.9f);
            DrawRibbonGlint(ribGeo.Get(), sx, sy, sw + ss, sh, std::clamp((s.stateTimer - 0.18f) / 0.65f, 0.0f, 1.0f), alpha);
        }
        FillSlantedRect(sx + sw - 7.5f, sy, 7.5f, sh, ss, Solid(WithAlpha(pal.accentMain, alpha)));
        FillSlantedRect(sx, sy, 4.0f, sh, ss, Solid(WithAlpha(pal.accentMain, alpha)));
        DrawShearedText(subLay.Get(), sx + (sw + ss - 4.0f) * 0.5f - subW * 0.5f, sy - 2.0f, sy + sh * 0.5f,
                        pal.textWhite, alpha, rootXf, -9.0f, false);

        if (s.showGrade) {
            const wchar_t* grade = DriftRecords::ChainGradeLabel(s.finalTotal);
            DrawGradeBadge(grade, sx + sw + ss + 28.0f, sy + sh * 0.5f,
                           GradeColor(s.finalTotal, pal), alpha, rootXf, 1.25f);
        }

        std::vector<std::wstring> chips;
        if (s.chainMeters >= 10.0) chips.push_back(FormatDistance(s.chainMeters));
        if (s.chainMaxAngle >= 15.0f) {
            wchar_t ab[32]; swprintf_s(ab, L"PEAK %d\u00B0", static_cast<int>(std::lround(s.chainMaxAngle)));
            chips.push_back(ab);
        }
        if (s.multiplier > 1.05f) {
            wchar_t mb[32]; swprintf_s(mb, L"MAX \u00D7%.1f", s.multiplier);
            chips.push_back(mb);
        }
        if (!chips.empty()) {
            const float chipH = 26.0f, chipSlant = 7.0f, chipGap = 12.0f;
            std::vector<Microsoft::WRL::ComPtr<IDWriteTextLayout>> lays;
            std::vector<float> widths;
            float totalW = 0.0f;
            for (const auto& c : chips) {
                auto l = MakeLayout(c, fmtSummary_.Get(), true, 160.0f, 26.0f);
                float cw = MeasureLayoutWidth(l.Get()) + 28.0f;
                lays.push_back(l); widths.push_back(cw); totalW += cw;
            }
            totalW += chipGap * static_cast<float>(chips.size() - 1) + chipSlant;

            float cx = centerX - totalW * 0.5f;
            const float cy = 242.0f;
            for (size_t i = 0; i < chips.size(); ++i) {
                float cw = widths[i];
                FillSlantedRect(cx + 1.0f, cy + 2.5f, cw, chipH, chipSlant, Solid(D2D1::ColorF(0.01f, 0.02f, 0.03f, 0.36f * alpha)));
                FillSlantedRect(cx, cy, cw, chipH, chipSlant,
                                Solid(D2D1::ColorF(0.085f, 0.100f, 0.132f, 0.86f * alpha)),
                                0.85f, Solid(WithAlpha(pal.accentMain, 0.35f * alpha)));
                FillSlantedRect(cx, cy, 3.0f, chipH, chipSlant, Solid(WithAlpha(pal.accentMain, 0.85f * alpha)));
                float tw = MeasureLayoutWidth(lays[i].Get());
                DrawShearedText(lays[i].Get(), cx + (cw + chipSlant) * 0.5f - tw * 0.5f, cy - 1.5f, cy + chipH * 0.5f,
                                D2D1::ColorF(0.95f, 0.97f, 0.99f, 0.96f), alpha, rootXf, -8.0f, false);
                cx += cw + chipGap;
            }
        }
    }

    // ========================================================================
    // STATE 3: CINEMATIC VOLUMETRIC FLUID-FIRE COMBUSTION (v4.0 — Real Flame Atlas!)
    // Individual organic flame tongues lick around & consume the score digits upward
    // while keeping digits legible as they char, glow molten, and drift into embers!
    // ========================================================================
    void DrawVolumetricBurnState(const HudSnapshot& s, const Palette& pal, float alpha, const D2D1::Matrix3x2F& rootXf) {
        const float centerX = kWidth * 0.5f;

        std::wstring lostStr = FormatWithSpaces(s.finalTotal);
        auto lostLay = MakeLayout(lostStr, fmtScore_.Get(), true, 520.0f, 112.0f);
        float lostW  = MeasureLayoutWidth(lostLay.Get());
        float lostX  = centerX - lostW * 0.5f;
        float lostY  = 74.0f; // Ample headroom (74px!) above digits so tall flame tongues NEVER clip y=0!

        const float t     = s.stateTimer;
        const float burnP = std::clamp((t - 0.08f) / 1.45f, 0.0f, 1.0f);
        const float textTop = lostY + 12.0f;
        const float textBot = lostY + 102.0f;
        const float burnY   = textBot - burnP * (textBot - textTop + 8.0f);

        // Soft volumetric envelope: quick ignition -> sustained roaring burn -> smooth die-out
        const float ignIn   = std::clamp(t / 0.16f, 0.0f, 1.0f);
        const float dieOut  = std::clamp((1.80f - t) / 0.42f, 0.0f, 1.0f);
        const float fireEnv = alpha * ignIn * dieOut;

        // 1. Subtle dark thermal shadow directly behind the digits (makes fire & char crisp on bright Miami sky!)
        {
            D2D1_GRADIENT_STOP hs[2] = {
                { 0.0f, D2D1::ColorF(0.05f, 0.02f, 0.01f, 0.44f * fireEnv) },
                { 1.0f, D2D1::ColorF(0.02f, 0.01f, 0.01f, 0.00f) }
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> hgsc;
            Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> hbr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(hs, 2, &hgsc)) &&
                SUCCEEDED(curRt_->CreateRadialGradientBrush(
                    D2D1::RadialGradientBrushProperties(D2D1::Point2F(centerX, lostY + 56.0f), D2D1::Point2F(0, 0),
                                                        lostW * 0.72f, 68.0f), hgsc.Get(), &hbr))) {
                curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(centerX, lostY + 56.0f), lostW * 0.72f, 68.0f), hbr.Get());
            }
        }

        // 2. BACK VOLUMETRIC FLAME BED (behind the score digits for rich backlit fire depth!)
        const float fireW     = lostW + 155.0f;
        const float fireH     = 148.0f;
        const float fireBaseY = std::clamp(burnY + 26.0f, 134.0f, 184.0f);
        {
            D2D1_RECT_F dstBack = D2D1::RectF(
                centerX - fireW * 0.5f, fireBaseY - fireH,
                centerX + fireW * 0.5f, fireBaseY);
            fireAtlas_.DrawAnimated(curRt_, dstBack, t, fireEnv * 0.90f, false);
        }

        // 3. CHARRED / MOLTEN SCORE DIGITS (kept crystal-legible as flames eat upward!)
        if (burnP < 0.97f) {
            const float gBot = burnY + 8.0f;
            const float gTop = burnY - 78.0f;
            D2D1_GRADIENT_STOP stops[6] = {
                { 0.00f, D2D1::ColorF(0.95f, 0.94f, 0.92f, 0.96f * alpha) }, // Unburnt bright ash-white
                { 0.42f, D2D1::ColorF(0.74f, 0.54f, 0.42f, 0.96f * alpha) }, // Heat-scorched bronze
                { 0.66f, WithAlpha(pal.crimson,     0.98f * alpha)        }, // Glowing red char line
                { 0.82f, WithAlpha(pal.emberOrange, 1.00f * alpha)        }, // Molten orange ignition
                { 0.93f, WithAlpha(pal.emberCore,   0.94f * alpha)        }, // White-hot ember seam
                { 1.00f, D2D1::ColorF(1.00f, 0.52f, 0.10f, 0.00f)         }  // Smoothly vaporized
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> fireBr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(stops, 6, &gsc))) {
                curRt_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, gTop), D2D1::Point2F(0, gBot)),
                    gsc.Get(), &fireBr);
            }

            curRt_->PushAxisAlignedClip(D2D1::RectF(0.0f, 0.0f, static_cast<float>(kWidth), gBot), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            DrawShearedText(lostLay.Get(), lostX, lostY, lostY + 54.0f, pal.emberOrange, alpha, rootXf, -10.5f, true, fireBr.Get());
            curRt_->PopAxisAlignedClip();
        }

        // 4. FRONT TRANSLUCENT FLAME LICKS (flipped & phase-offset tongues licking across the molten edge!)
        {
            const float frontH = 122.0f;
            D2D1_RECT_F dstFront = D2D1::RectF(
                centerX - fireW * 0.46f, fireBaseY - frontH + 4.0f,
                centerX + fireW * 0.46f, fireBaseY + 4.0f);
            fireAtlas_.DrawAnimated(curRt_, dstFront, t * 1.24f + 2.3f, fireEnv * 0.56f, true);
        }

        // 5. FREE-RISING BOKEH EMBERS & SPARKS (escape freely upward & outward beyond the flame envelope!)
        for (int i = 0; i < 34; ++i) {
            uint32_t h1 = static_cast<uint32_t>(i * 2654435761u + 137u);
            uint32_t h2 = static_cast<uint32_t>(i * 1597334677u + 8191u);
            float u  = static_cast<float>(h1 & 0xFFu) / 255.0f;
            float v0 = static_cast<float>(h2 & 0xFFu) / 255.0f;
            float delay = v0 * 0.35f;
            float age   = std::max(0.0f, t - delay);
            float life  = std::fmod(age * (0.78f + (u * 0.45f)), 1.0f);
            float sparkA = fireEnv * std::sin(life * 3.14159265f);
            if (sparkA <= 0.03f) continue;

            float sx = centerX + (u - 0.5f) * (lostW + 90.0f)
                     + std::sin(age * (4.8f + v0 * 3.2f) + static_cast<float>(i)) * (14.0f + life * 24.0f);
            float sy = (burnY + 6.0f) - life * (92.0f + v0 * 52.0f);
            if (sy < 6.0f) continue;

            bool isCore = (i % 3 == 0);
            float rad   = (1.3f + v0 * 2.1f) * (1.0f - life * 0.45f);
            curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), rad * 2.4f, rad * 2.4f),
                                Solid(D2D1::ColorF(1.0f, 0.44f, 0.06f, sparkA * 0.28f)));
            curRt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(sx, sy), rad, rad * 1.35f),
                                Solid(isCore ? WithAlpha(pal.emberCore, sparkA * 0.96f)
                                             : WithAlpha(pal.emberOrange, sparkA * 0.92f)));
        }

        // 6. Scorched Obsidian Banner: "SKILL CHAIN BURNED" (smoked-glass Concept 6 style!)
        auto brkLay = MakeLayout(L"SKILL CHAIN BURNED", fmtRibbonLabel_.Get(), false, 440.0f, 48.0f);
        float brkW  = MeasureLayoutWidth(brkLay.Get());
        const float bh = 46.0f, bs = 12.0f, bw = brkW + 96.0f;
        const float bx = centerX - (bw + bs) * 0.5f;
        const float by = 192.0f;

        D2D1_GRADIENT_STOP bsStops[3] = {
            { 0.00f, D2D1::ColorF(0.06f, 0.04f, 0.045f, 0.94f * alpha) },
            { 0.80f, D2D1::ColorF(0.06f, 0.04f, 0.045f, 0.82f * alpha) },
            { 1.00f, D2D1::ColorF(0.06f, 0.04f, 0.045f, 0.00f)         }
        };
        Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> bgsc;
        Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> bSmoke;
        if (SUCCEEDED(curRt_->CreateGradientStopCollection(bsStops, 3, &bgsc))) {
            curRt_->CreateLinearGradientBrush(
                D2D1::LinearGradientBrushProperties(D2D1::Point2F(bx, by), D2D1::Point2F(bx + bw + bs, by)),
                bgsc.Get(), &bSmoke);
        }
        if (bSmoke) FillSlantedRect(bx, by, bw, bh, bs, bSmoke.Get());
        FillSlantedRect(bx, by, 6.5f, bh, bs, Solid(WithAlpha(pal.emberOrange, alpha)));
        DrawShearedText(brkLay.Get(), centerX - brkW * 0.5f, by - 1.0f, by + bh * 0.5f,
                        pal.textWhite, alpha, rootXf, -9.0f, false);

        if (s.rawScore > 0 || s.finalTotal > 0) {
            wchar_t lbuf[64];
            if (s.rawScore > 0) {
                swprintf_s(lbuf, L"%s  \u00D7 %.1f  BURNED", FormatWithSpaces(s.rawScore).c_str(), s.multiplier);
            } else {
                swprintf_s(lbuf, L"%s PTS BURNED", FormatWithSpaces(s.finalTotal).c_str());
            }
            auto lLay = MakeLayout(lbuf, fmtSummary_.Get(), true, 420.0f, 26.0f);
            float lw = MeasureLayoutWidth(lLay.Get());
            DrawShearedText(lLay.Get(), centerX - lw * 0.5f, 248.0f, 261.0f,
                            D2D1::ColorF(0.98f, 0.62f, 0.36f, 0.94f), alpha, rootXf, -8.0f, true);
        }
    }

    // ========================================================================
    // INTERACTIVE 4-TAB F2 HORIZON DRIFT HUB (940 x 580 — Clean, NO Quick Actions!)
    // ========================================================================
    void DrawButton(float x, float y, float w, float h, const wchar_t* text, HubBtnId id,
                    const HubUiState& ui, const Palette& pal, float alpha,
                    bool active, bool danger, std::vector<HubHitRect>& outHits,
                    IDWriteTextFormat* fmt = nullptr, float cham = 5.0f) {
        outHits.push_back({ x, y, w, h, id });
        bool hov = (ui.hovered == id);

        auto geo = BuildChamferedRectGeo(x, y, w, h, cham, cham);
        if (!geo) return;

        D2D1_COLOR_F bg, border, fg;
        if (danger) {
            bg     = hov ? D2D1::ColorF(0.42f, 0.11f, 0.13f, 0.95f * alpha) : D2D1::ColorF(0.24f, 0.08f, 0.10f, 0.88f * alpha);
            border = WithAlpha(pal.crimson, (hov ? 1.0f : 0.72f) * alpha);
            fg     = pal.textWhite;
        } else if (active) {
            bg     = hov ? WithAlpha(pal.accentHi, 0.28f * alpha) : WithAlpha(pal.accentMain, 0.18f * alpha);
            border = WithAlpha(pal.accentMain, 0.95f * alpha);
            fg     = pal.accentHi;
        } else {
            bg     = hov ? D2D1::ColorF(0.185f, 0.215f, 0.275f, 0.92f * alpha) : D2D1::ColorF(0.115f, 0.134f, 0.172f, 0.85f * alpha);
            border = hov ? WithAlpha(pal.accentMain, 0.72f * alpha) : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.13f * alpha);
            fg     = hov ? pal.textWhite : D2D1::ColorF(0.84f, 0.88f, 0.94f, 1.0f);
        }

        curRt_->FillGeometry(geo.Get(), Solid(bg));
        curRt_->DrawGeometry(geo.Get(), Solid(border), active || hov ? 1.25f : 0.95f);

        auto lay = MakeLayout(text, fmt ? fmt : fmtStTab_.Get(), true, w - 8.0f, h);
        float tw = MeasureLayoutWidth(lay.Get());
        DrawPlainText(lay.Get(), x + (w - tw) * 0.5f, y + 0.5f, fg, alpha);
    }

    void DrawTileBox(float x, float y, float w, float h, bool accentLeft, const Palette& pal, float alpha) {
        auto tg = BuildChamferedRectGeo(x, y, w, h, 7.0f, 7.0f);
        if (!tg) return;
        curRt_->FillGeometry(tg.Get(), Solid(D2D1::ColorF(0.108f, 0.126f, 0.162f, 0.80f * alpha)));
        curRt_->DrawGeometry(tg.Get(), Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.095f * alpha)), 1.0f);
        if (accentLeft) {
            curRt_->FillRectangle(D2D1::RectF(x, y + 7.0f, x + 3.2f, y + h), Solid(WithAlpha(pal.accentMain, alpha)));
        }
    }

    void DrawInteractiveHub(const DriftRecords& rec, const Config& cfg, const HubUiState& ui,
                            const Palette& pal, float alpha, const D2D1::Matrix3x2F& rootXf,
                            std::vector<HubHitRect>& outHits) {
        const float cardX = 20.0f, cardY = 14.0f, cardW = 900.0f, cardH = 552.0f;
        const float innerL = 48.0f, innerR = 892.0f, innerW = innerR - innerL;

        auto cardGeo = BuildChamferedRectGeo(cardX, cardY, cardW, cardH, 18.0f, 18.0f);
        if (!cardGeo) return;

        curRt_->SetTransform(D2D1::Matrix3x2F::Translation(0.0f, 8.0f) * rootXf);
        curRt_->FillGeometry(cardGeo.Get(), Solid(D2D1::ColorF(0.01f, 0.015f, 0.025f, 0.58f * alpha)));
        curRt_->SetTransform(rootXf);

        {
            D2D1_GRADIENT_STOP stops[2] = {
                { 0.0f, D2D1::ColorF(0.088f, 0.102f, 0.132f, 0.955f * alpha) },
                { 1.0f, D2D1::ColorF(0.046f, 0.054f, 0.072f, 0.975f * alpha) }
            };
            Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> gsc;
            Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> bgBr;
            if (SUCCEEDED(curRt_->CreateGradientStopCollection(stops, 2, &gsc)) &&
                SUCCEEDED(curRt_->CreateLinearGradientBrush(
                    D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, cardY), D2D1::Point2F(0, cardY + cardH)),
                    gsc.Get(), &bgBr))) {
                curRt_->FillGeometry(cardGeo.Get(), bgBr.Get());
            }
        }
        curRt_->DrawGeometry(cardGeo.Get(), Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f * alpha)), 1.15f);
        curRt_->FillRectangle(D2D1::RectF(cardX + 18.0f, cardY, cardX + cardW, cardY + 3.5f), Solid(WithAlpha(pal.accentMain, alpha)));

        for (int k = 0; k < 5; ++k) {
            float hx = cardX + cardW - 44.0f - k * 14.0f;
            FillSlantedRect(hx, cardY + 5.0f, 5.0f, 64.0f, 14.0f, Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.03f * alpha)));
        }

        // HEADER + TAB BAR
        {
            DrawPlainText(MakeLayout(L"HORIZON DRIFT v1.0   //   INTERACTIVE TELEMETRY HUB", fmtStKicker_.Get(), false, 460.0f, 18.0f).Get(),
                          innerL, 27.0f, pal.accentMain, alpha);
            DrawShearedText(MakeLayout(L"DRIFT HUB & GARAGE SETTINGS", fmtStTitle_.Get(), false, 460.0f, 32.0f).Get(),
                            innerL, 44.0f, 60.0f, pal.textWhite, alpha, rootXf, -7.5f, false);

            DrawButton(innerR - 148.0f, 34.0f, 102.0f, 30.0f,
                       ui.hudEnabled ? L"HUD: ON" : L"HUD: OFF",
                       HubBtnId::QuickHudToggle, ui, pal, alpha, ui.hudEnabled, !ui.hudEnabled, outHits);
            DrawButton(innerR - 36.0f, 34.0f, 36.0f, 30.0f, L"\u2715", HubBtnId::Close, ui, pal, alpha, false, false, outHits);

            struct TabDef { const wchar_t* label; HubTab tab; HubBtnId id; };
            const TabDef tabs[4] = {
                { L"1  OVERVIEW",   HubTab::Overview, HubBtnId::TabOverview },
                { L"2  TRICKS (26)",HubTab::Tricks,   HubBtnId::TabTricks   },
                { L"3  RANKS (12)", HubTab::Ranks,    HubBtnId::TabRanks    },
                { L"4  SETTINGS",   HubTab::Settings, HubBtnId::TabSettings },
            };
            const float tabW = 148.0f, tabGap = 10.0f, tabY = 82.0f, tabH = 31.0f;
            for (int i = 0; i < 4; ++i) {
                float tx = innerL + i * (tabW + tabGap);
                bool act = (ui.tab == tabs[i].tab);
                DrawButton(tx, tabY, tabW, tabH, tabs[i].label, tabs[i].id, ui, pal, alpha, act, false, outHits);
                if (act) {
                    curRt_->FillRectangle(D2D1::RectF(tx + 4.0f, tabY + tabH - 2.5f, tx + tabW - 6.0f, tabY + tabH),
                                          Solid(WithAlpha(pal.accentHi, alpha)));
                }
            }

            int rIdx = DriftRecords::CareerRankIndex(rec.totalBanked);
            wchar_t rBuf[64];
            swprintf_s(rBuf, L"TIER %s  \u2022  %s", kCareerRanks[rIdx].roman, kCareerRanks[rIdx].title);
            auto rLay = MakeLayout(rBuf, fmtStTab_.Get(), false, 240.0f, 24.0f);
            float rw = MeasureLayoutWidth(rLay.Get());
            DrawSkillEmblem(SkillIcon::CrownPB, innerR - rw - 16.0f, tabY + 15.0f, 7.6f, pal.textWhite, pal.accentMain, alpha);
            DrawPlainText(rLay.Get(), innerR - rw, tabY + 4.0f, pal.accentHi, alpha);
        }

        curRt_->DrawLine(D2D1::Point2F(innerL, 121.0f), D2D1::Point2F(innerR, 121.0f),
                         Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.11f * alpha)), 1.0f);

        if (ui.tab == HubTab::Overview) {
            DrawTabOverview(rec, pal, alpha, rootXf, innerL, innerW);
        } else if (ui.tab == HubTab::Tricks) {
            DrawTabTricks(rec, ui, pal, alpha, rootXf, innerL, innerW, outHits);
        } else if (ui.tab == HubTab::Ranks) {
            DrawTabRanks(rec, pal, alpha, rootXf, innerL, innerW);
        } else {
            DrawTabSettings(cfg, ui, pal, alpha, rootXf, innerL, innerW, outHits);
        }

        curRt_->DrawLine(D2D1::Point2F(innerL, 526.0f), D2D1::Point2F(innerR, 526.0f),
                         Solid(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.09f * alpha)), 1.0f);
        {
            if (ui.statusFlashT > 0.0f && !ui.statusMsg.empty()) {
                DrawPlainText(MakeLayout(ui.statusMsg, fmtStFooter_.Get(), false, 560.0f, 20.0f).Get(), innerL, 534.0f, pal.accentHi, alpha);
            } else {
                DrawPlainText(MakeLayout(L"CLICK ANY TAB OR CONTROL   \u2022   KEYS 1-4 SWITCH TABS   \u2022   F2 / ESC CLOSE",
                                         fmtStFooter_.Get(), false, 580.0f, 20.0f).Get(), innerL, 534.0f, pal.textMuted, alpha * 0.90f);
            }
            auto fRight = MakeLayout(L"HORIZON DRIFT v1.0   \u2022   YUSKAY0", fmtStFooter_.Get(), false, 240.0f, 20.0f);
            DrawPlainText(fRight.Get(), innerR - MeasureLayoutWidth(fRight.Get()), 534.0f, pal.accentMain, alpha * 0.85f);
        }
    }

    // --- TAB 1: CLEAN OVERVIEW (NO Quick Actions — Pure Career Telemetry & Signature Highlights!) ---
    void DrawTabOverview(const DriftRecords& rec, const Palette& pal, float alpha,
                         const D2D1::Matrix3x2F& rootXf, float innerL, float innerW) {
        const float gutter = 14.0f;
        const float colW   = (innerW - gutter * 2.0f) / 3.0f;

        // Career Rank Banner (y = 134..194)
        {
            const float y = 134.0f, h = 60.0f;
            DrawTileBox(innerL, y, innerW, h, true, pal, alpha);
            int rIdx = DriftRecords::CareerRankIndex(rec.totalBanked);
            wchar_t rLine[80];
            swprintf_s(rLine, L"TIER %s / XII   \u2014   %s", kCareerRanks[rIdx].roman, kCareerRanks[rIdx].title);
            DrawShearedText(MakeLayout(rLine, fmtStRank_.Get(), false, 440.0f, 26.0f).Get(),
                            innerL + 18.0f, y + 8.0f, y + 20.0f, pal.accentHi, alpha, rootXf, -6.5f, false);

            float prog = 1.0f;
            std::wstring nextStr = L"MAX CAREER RANK ACHIEVED";
            if (rIdx + 1 < kCareerRankCount) {
                int64_t lo = kCareerRanks[rIdx].minPoints, hi = kCareerRanks[rIdx + 1].minPoints;
                prog = std::clamp(static_cast<float>(rec.totalBanked - lo) / static_cast<float>(hi - lo), 0.0f, 1.0f);
                nextStr = L"NEXT: " + std::wstring(kCareerRanks[rIdx + 1].title) + L"   (" +
                          FormatCompactScore(rec.totalBanked) + L" / " + FormatCompactScore(hi) + L" PTS)";
            }
            auto nl = MakeLayout(nextStr, fmtStSub_.Get(), true, 440.0f, 18.0f);
            DrawPlainText(nl.Get(), innerL + innerW - 18.0f - MeasureLayoutWidth(nl.Get()), y + 12.0f, pal.textMuted, alpha);

            const float pbX = innerL + 18.0f, pbY = y + 41.0f, pbW = innerW - 36.0f, pbH = 7.0f;
            FillSlantedRect(pbX, pbY, pbW, pbH, 3.0f, Solid(D2D1::ColorF(0.18f, 0.21f, 0.27f, 0.85f * alpha)));
            if (prog > 0.005f) FillSlantedRect(pbX, pbY, std::max(6.0f, pbW * prog), pbH, 3.0f, Solid(WithAlpha(pal.accentMain, alpha)));
        }

        // Row 1: 3 Hero Score Tiles (y = 208..320, h = 112)
        const float r1Y = 208.0f, r1H = 112.0f;
        {
            float tx = innerL;
            DrawTileBox(tx, r1Y, colW, r1H, true, pal, alpha);
            DrawPlainText(MakeLayout(L"ALL-TIME BEST CHAIN", fmtStCardLabel_.Get(), false, 190.0f, 18.0f).Get(), tx + 16.0f, r1Y + 12.0f, pal.textMuted, alpha);
            const wchar_t* bg = DriftRecords::ChainGradeLabel(rec.bestChain);
            DrawGradeBadge(bg, tx + colW - 30.0f, r1Y + 24.0f, GradeColor(rec.bestChain, pal), alpha, rootXf, 0.96f);
            DrawShearedText(MakeLayout(FormatWithCommas(rec.bestChain), fmtStHeroVal_.Get(), true, colW - 28.0f, 52.0f).Get(),
                            tx + 16.0f, r1Y + 34.0f, r1Y + 60.0f, pal.accentHi, alpha, rootXf, -8.5f, false);
            DrawPlainText(MakeLayout(std::wstring(L"GRADE ") + bg + L"   \u2022   PERSONAL RECORD", fmtStSub_.Get(), false, colW - 28.0f, 18.0f).Get(),
                          tx + 16.0f, r1Y + 86.0f, pal.accentMain, alpha * 0.88f);
        }
        {
            float tx = innerL + colW + gutter;
            DrawTileBox(tx, r1Y, colW, r1H, false, pal, alpha);
            DrawPlainText(MakeLayout(L"SESSION BEST CHAIN", fmtStCardLabel_.Get(), false, colW - 28.0f, 18.0f).Get(), tx + 16.0f, r1Y + 12.0f, pal.textMuted, alpha);
            DrawShearedText(MakeLayout(FormatWithCommas(rec.sessionBestChain), fmtStHeroVal_.Get(), true, colW - 28.0f, 52.0f).Get(),
                            tx + 16.0f, r1Y + 34.0f, r1Y + 60.0f, pal.textWhite, alpha, rootXf, -8.5f, false);
            DrawPlainText(MakeLayout(L"LAST BANKED   " + FormatWithCommas(rec.lastBankedChain), fmtStSub_.Get(), true, colW - 28.0f, 18.0f).Get(),
                          tx + 16.0f, r1Y + 86.0f, pal.textMuted, alpha);
        }
        {
            float tx = innerL + (colW + gutter) * 2.0f;
            DrawTileBox(tx, r1Y, colW, r1H, false, pal, alpha);
            DrawPlainText(MakeLayout(L"CAREER TOTAL SCORE", fmtStCardLabel_.Get(), false, colW - 28.0f, 18.0f).Get(), tx + 16.0f, r1Y + 12.0f, pal.textMuted, alpha);
            DrawShearedText(MakeLayout(FormatCompactScore(rec.totalBanked), fmtStHeroVal_.Get(), true, colW - 28.0f, 52.0f).Get(),
                            tx + 16.0f, r1Y + 34.0f, r1Y + 60.0f, pal.textWhite, alpha, rootXf, -8.5f, false);
            DrawPlainText(MakeLayout(L"THIS SESSION   +" + FormatCompactScore(rec.sessionBanked), fmtStSub_.Get(), true, colW - 28.0f, 18.0f).Get(),
                          tx + 16.0f, r1Y + 86.0f, pal.accentHi, alpha * 0.88f);
        }

        // Row 2: 3 Telemetry Tiles (y = 334..432, h = 98)
        const float r2Y = 334.0f, r2H = 98.0f;
        {
            float tx = innerL;
            DrawTileBox(tx, r2Y, colW, r2H, false, pal, alpha);
            DrawPlainText(MakeLayout(L"TOTAL DRIFT DISTANCE", fmtStCardLabel_.Get(), false, colW - 28.0f, 18.0f).Get(), tx + 16.0f, r2Y + 12.0f, pal.textMuted, alpha);
            DrawShearedText(MakeLayout(FormatDistance(rec.totalDriftMeters), fmtStMedVal_.Get(), true, colW - 28.0f, 36.0f).Get(),
                            tx + 16.0f, r2Y + 32.0f, r2Y + 50.0f, pal.textWhite, alpha, rootXf, -7.5f, false);
            wchar_t sb[80];
            swprintf_s(sb, L"BEST %s (%.1fs)   \u2022   SES %s",
                       FormatDistance(rec.longestDriftMeters).c_str(), rec.longestDriftSec, FormatDistance(rec.sessionMeters).c_str());
            DrawPlainText(MakeLayout(sb, fmtStSub_.Get(), true, colW - 24.0f, 18.0f).Get(), tx + 16.0f, r2Y + 72.0f, pal.textMuted, alpha);
        }
        {
            float tx = innerL + colW + gutter;
            DrawTileBox(tx, r2Y, colW, r2H, false, pal, alpha);
            DrawPlainText(MakeLayout(L"PEAK TELEMETRY", fmtStCardLabel_.Get(), false, colW - 28.0f, 18.0f).Get(), tx + 16.0f, r2Y + 12.0f, pal.textMuted, alpha);
            wchar_t angS[24], spdS[32], mlb[64];
            swprintf_s(angS, L"%d\u00B0", static_cast<int>(std::lround(rec.maxAngleDeg)));
            swprintf_s(spdS, L"%d km/h", static_cast<int>(std::lround(rec.maxDriftSpeedKmh)));
            auto aLay = MakeLayout(angS, fmtStMedVal_.Get(), true, 90.0f, 36.0f);
            float aw = MeasureLayoutWidth(aLay.Get());
            DrawShearedText(aLay.Get(), tx + 16.0f, r2Y + 32.0f, r2Y + 50.0f, pal.accentHi, alpha, rootXf, -7.5f, false);
            float sepX = tx + 16.0f + aw + 14.0f;
            curRt_->DrawLine(D2D1::Point2F(sepX, r2Y + 38.0f), D2D1::Point2F(sepX, r2Y + 60.0f), Solid(D2D1::ColorF(1, 1, 1, 0.18f * alpha)), 1.2f);
            DrawShearedText(MakeLayout(spdS, fmtStMedVal_.Get(), true, 150.0f, 36.0f).Get(),
                            sepX + 14.0f, r2Y + 32.0f, r2Y + 50.0f, pal.textWhite, alpha, rootXf, -7.5f, false);
            swprintf_s(mlb, L"MAX ANGLE / SPEED   \u2022   MANJI \u00D7%lld", static_cast<long long>(rec.highestManjiLink));
            DrawPlainText(MakeLayout(mlb, fmtStSub_.Get(), true, colW - 24.0f, 18.0f).Get(), tx + 16.0f, r2Y + 72.0f, pal.textMuted, alpha);
        }
        {
            float tx = innerL + (colW + gutter) * 2.0f;
            DrawTileBox(tx, r2Y, colW, r2H, false, pal, alpha);
            DrawPlainText(MakeLayout(L"CHAIN CONSISTENCY", fmtStCardLabel_.Get(), false, colW - 28.0f, 18.0f).Get(), tx + 16.0f, r2Y + 12.0f, pal.textMuted, alpha);
            int64_t totalC = rec.chainsBanked + rec.chainsBroken;
            float rate = (totalC > 0) ? (static_cast<float>(rec.chainsBanked) / static_cast<float>(totalC)) : 1.0f;
            wchar_t pctS[24], cntS[48];
            if (totalC > 0) swprintf_s(pctS, L"%d%%", static_cast<int>(std::lround(rate * 100.0f)));
            else wcscpy_s(pctS, L"--%");
            swprintf_s(cntS, L"%lld OK  /  %lld LOST", static_cast<long long>(rec.chainsBanked), static_cast<long long>(rec.chainsBroken));
            DrawShearedText(MakeLayout(pctS, fmtStMedVal_.Get(), true, 90.0f, 36.0f).Get(), tx + 16.0f, r2Y + 32.0f, r2Y + 50.0f, pal.textWhite, alpha, rootXf, -7.5f, false);
            auto cLay = MakeLayout(cntS, fmtStSub_.Get(), true, 150.0f, 18.0f);
            DrawPlainText(cLay.Get(), tx + colW - 16.0f - MeasureLayoutWidth(cLay.Get()), r2Y + 43.0f, pal.textMuted, alpha);

            const float bx = tx + 16.0f, by = r2Y + 75.0f, bw = colW - 32.0f, bh = 6.5f;
            FillSlantedRect(bx, by, bw, bh, 2.5f, Solid(D2D1::ColorF(0.18f, 0.21f, 0.27f, 0.85f * alpha)));
            if (totalC > 0) {
                float okW = bw * rate;
                if (okW > 2.0f) FillSlantedRect(bx, by, okW, bh, 2.5f, Solid(WithAlpha(pal.accentMain, alpha)));
                if (bw - okW > 2.0f) FillSlantedRect(bx + okW + 2.0f, by, std::max(2.0f, bw - okW - 2.0f), bh, 2.5f, Solid(WithAlpha(pal.crimson, 0.84f * alpha)));
            }
        }

        // Row 3: Signature Career Highlights Strip (4 clean telemetry counters — replaces Quick Actions!)
        {
            DrawPlainText(MakeLayout(L"SIGNATURE HIGHLIGHTS", fmtStCardLabel_.Get(), false, 260.0f, 18.0f).Get(), innerL, 444.0f, pal.accentMain, alpha * 0.92f);
            struct HItem { const wchar_t* name; SkillIcon icon; int64_t val; };
            const HItem hi[4] = {
                { L"SPLIT THE GAP",  SkillIcon::SplitGap,      rec.splitGaps       },
                { L"REVERSE ENTRY",  SkillIcon::BackwardEntry, rec.backwardEntries },
                { L"WALL KISSES",    SkillIcon::DriftTap,      rec.wallTaps        },
                { L"MANJI CHAINS",   SkillIcon::Manji,         rec.manjiChains     },
            };
            const float hw = (innerW - gutter * 3.0f) / 4.0f, hh = 46.0f, hy = 466.0f;
            for (int i = 0; i < 4; ++i) {
                float x = innerL + i * (hw + gutter);
                DrawTileBox(x, hy, hw, hh, hi[i].val > 0, pal, alpha);
                DrawSkillEmblem(hi[i].icon, x + 22.0f, hy + hh * 0.5f, 9.8f,
                                pal.textWhite, hi[i].val > 0 ? pal.accentMain : pal.textMuted, alpha);
                DrawPlainText(MakeLayout(hi[i].name, fmtStCardLabel_.Get(), false, 120.0f, 18.0f).Get(),
                              x + 40.0f, hy + 14.0f, pal.textMuted, alpha);
                auto vl = MakeLayout(FormatWithCommas(hi[i].val), fmtStTechVal_.Get(), true, 64.0f, 26.0f);
                DrawShearedText(vl.Get(), x + hw - 14.0f - MeasureLayoutWidth(vl.Get()), hy + 9.5f, hy + hh * 0.5f,
                                hi[i].val > 0 ? pal.accentHi : pal.textMuted, alpha, rootXf, -7.0f, false);
            }
        }
    }

    // --- TAB 2: TRICKS CATALOG (26 Tracked Categories) ---
    void DrawTabTricks(const DriftRecords& rec, const HubUiState& ui,
                       const Palette& pal, float alpha, const D2D1::Matrix3x2F& rootXf,
                       float innerL, float innerW, std::vector<HubHitRect>& outHits) {
        struct FDef { const wchar_t* label; TricksFilter f; HubBtnId id; float w; };
        const FDef filters[4] = {
            { L"ALL (26)",          TricksFilter::All,        HubBtnId::FilterAll,        104.0f },
            { L"INITIATION (6)",    TricksFilter::Initiation, HubBtnId::FilterInitiation, 140.0f },
            { L"FLOW & ANGLE (9)",  TricksFilter::FlowAngle,  HubBtnId::FilterFlowAngle,  156.0f },
            { L"PROX & STUNT (11)", TricksFilter::ProxStunt,  HubBtnId::FilterProxStunt,  164.0f },
        };
        float fx = innerL;
        for (int i = 0; i < 4; ++i) {
            DrawButton(fx, 132.0f, filters[i].w, 30.0f, filters[i].label, filters[i].id,
                       ui, pal, alpha, ui.tricksFilter == filters[i].f, false, outHits, fmtStSub_.Get());
            fx += filters[i].w + 10.0f;
        }

        auto list = FilterTricks(ui.tricksFilter);
        const int perPage    = 8;
        const int totalPages = std::max(1, (static_cast<int>(list.size()) + perPage - 1) / perPage);
        const int page       = std::clamp(ui.tricksPage, 0, totalPages - 1);

        if (totalPages > 1) {
            float rx = innerL + innerW;
            DrawButton(rx - 34.0f,  132.0f, 34.0f, 30.0f, L"\u25BA", HubBtnId::TricksNextPage, ui, pal, alpha, false, false, outHits);
            DrawButton(rx - 122.0f, 132.0f, 34.0f, 30.0f, L"\u25C4", HubBtnId::TricksPrevPage, ui, pal, alpha, false, false, outHits);
            wchar_t pb[24]; swprintf_s(pb, L"%d / %d", page + 1, totalPages);
            auto pl = MakeLayout(pb, fmtStTab_.Get(), true, 54.0f, 24.0f);
            DrawPlainText(pl.Get(), rx - 61.0f - MeasureLayoutWidth(pl.Get()) * 0.5f, 135.0f, pal.textMuted, alpha);
        }

        const float colGap = 14.0f, rowGap = 10.0f;
        const float cw = (innerW - colGap) * 0.5f, ch = 76.0f;
        int startIdx = page * perPage;

        for (int i = 0; i < perPage && (startIdx + i) < static_cast<int>(list.size()); ++i) {
            const auto* entry = list[startIdx + i];
            int col = i % 2, row = i / 2;
            float x = innerL + col * (cw + colGap);
            float y = 174.0f + row * (ch + rowGap);

            int64_t count = rec.*(entry->field);
            bool unlocked = (count > 0);
            DrawTileBox(x, y, cw, ch, unlocked, pal, alpha);

            DrawSkillEmblem(entry->icon, x + 28.0f, y + ch * 0.5f, 13.0f,
                            pal.textWhite, unlocked ? pal.accentMain : pal.textMuted, alpha * (unlocked ? 0.98f : 0.65f));

            auto nameLay = MakeLayout(entry->name, fmtStTechName_.Get(), false, 210.0f, 20.0f);
            DrawPlainText(nameLay.Get(), x + 54.0f, y + 11.0f, pal.textWhite, alpha);
            DrawPlainText(MakeLayout(entry->ptsText, fmtStCardLabel_.Get(), true, 80.0f, 18.0f).Get(),
                          x + 54.0f + MeasureLayoutWidth(nameLay.Get()) + 10.0f, y + 13.0f, pal.accentMain, alpha * 0.90f);
            DrawPlainText(MakeLayout(entry->tip, fmtStTip_.Get(), false, cw - 120.0f, 22.0f).Get(),
                          x + 54.0f, y + 39.0f, pal.textMuted, alpha * 0.92f);

            auto vLay = MakeLayout(FormatWithCommas(count), fmtStMedVal_.Get(), true, 80.0f, 34.0f);
            DrawShearedText(vLay.Get(), x + cw - 16.0f - MeasureLayoutWidth(vLay.Get()), y + 18.0f, y + ch * 0.5f,
                            unlocked ? pal.accentHi : pal.textMuted, alpha, rootXf, -7.5f, false);
        }
    }

    // --- TAB 3: 12-TIER CAREER RANKS ---
    void DrawTabRanks(const DriftRecords& rec, const Palette& pal, float alpha,
                      const D2D1::Matrix3x2F& rootXf, float innerL, float innerW) {
        const int curIdx = DriftRecords::CareerRankIndex(rec.totalBanked);
        DrawPlainText(MakeLayout(L"CAREER DRIFT LADDER (12 TIERS)", fmtStCardLabel_.Get(), false, 360.0f, 18.0f).Get(),
                      innerL, 132.0f, pal.accentMain, alpha);

        const float colGap = 14.0f, rowGap = 7.0f;
        const float cw = (innerW - colGap) * 0.5f, ch = 40.0f;

        for (int i = 0; i < kCareerRankCount; ++i) {
            int col = i / 6, row = i % 6;
            float x = innerL + col * (cw + colGap);
            float y = 154.0f + row * (ch + rowGap);

            bool unlocked = (i <= curIdx), current = (i == curIdx);
            auto tg = BuildChamferedRectGeo(x, y, cw, ch, 6.0f, 6.0f);
            if (tg) {
                D2D1_COLOR_F bg = current ? WithAlpha(pal.accentMain, 0.16f * alpha)
                                          : D2D1::ColorF(0.105f, 0.122f, 0.158f, (unlocked ? 0.82f : 0.52f) * alpha);
                D2D1_COLOR_F bd = current ? WithAlpha(pal.accentMain, 0.92f * alpha)
                                          : D2D1::ColorF(1.0f, 1.0f, 1.0f, (unlocked ? 0.14f : 0.06f) * alpha);
                curRt_->FillGeometry(tg.Get(), Solid(bg));
                curRt_->DrawGeometry(tg.Get(), Solid(bd), current ? 1.35f : 0.9f);
            }
            if (unlocked) {
                curRt_->FillRectangle(D2D1::RectF(x, y + 6.0f, x + 3.2f, y + ch),
                                      Solid(WithAlpha(current ? pal.accentHi : pal.accentMain, alpha)));
            }

            DrawPlainText(MakeLayout(kCareerRanks[i].roman, fmtStTab_.Get(), false, 36.0f, 24.0f).Get(),
                          x + 14.0f, y + 8.0f, unlocked ? pal.accentHi : pal.textMuted, alpha);
            DrawShearedText(MakeLayout(kCareerRanks[i].title, fmtStTechName_.Get(), false, 220.0f, 24.0f).Get(),
                            x + 54.0f, y + 8.5f, y + ch * 0.5f,
                            unlocked ? pal.textWhite : pal.textMuted, alpha * (unlocked ? 1.0f : 0.65f), rootXf, -6.5f, false);

            std::wstring req = current ? L"CURRENT" : (unlocked ? L"\u2713 UNLOCKED" : (FormatCompactScore(kCareerRanks[i].minPoints) + L" PTS"));
            auto rLay = MakeLayout(req, fmtStSub_.Get(), true, 140.0f, 20.0f);
            D2D1_COLOR_F rCol = current ? pal.accentHi : (unlocked ? pal.emerald : pal.textMuted);
            DrawPlainText(rLay.Get(), x + cw - 14.0f - MeasureLayoutWidth(rLay.Get()), y + 11.0f, rCol, alpha);
        }

        DrawPlainText(MakeLayout(L"SINGLE-CHAIN GRADE SCALE", fmtStCardLabel_.Get(), false, 300.0f, 18.0f).Get(),
                      innerL, 444.0f, pal.accentMain, alpha);
        struct GDef { const wchar_t* g; const wchar_t* req; int64_t pts; };
        const GDef grades[8] = {
            { L"D",   L"0+",     0LL      }, { L"C",   L"2.5k+",  2500LL   },
            { L"B",   L"7.5k+",  7500LL   }, { L"A",   L"18k+",   18000LL  },
            { L"S",   L"40k+",   40000LL  }, { L"S+",  L"80k+",   80000LL  },
            { L"PRO", L"140k+",  140000LL }, { L"GOD", L"250k+",  250000LL },
        };
        const float gw = (innerW - 7.0f * 8.0f) / 8.0f;
        for (int i = 0; i < 8; ++i) {
            float gx = innerL + i * (gw + 8.0f);
            bool reached = (rec.bestChain >= grades[i].pts);
            DrawTileBox(gx, 464.0f, gw, 48.0f, false, pal, alpha * (reached ? 1.0f : 0.60f));
            D2D1_COLOR_F gc = GradeColor(grades[i].pts, pal);
            auto gl = MakeLayout(grades[i].g, fmtStRank_.Get(), false, gw, 24.0f);
            DrawShearedText(gl.Get(), gx + (gw - MeasureLayoutWidth(gl.Get())) * 0.5f, 468.0f, 480.0f,
                            reached ? gc : pal.textMuted, alpha, rootXf, -7.0f, false);
            auto ql = MakeLayout(grades[i].req, fmtStTip_.Get(), true, gw, 16.0f);
            DrawPlainText(ql.Get(), gx + (gw - MeasureLayoutWidth(ql.Get())) * 0.5f, 493.0f, pal.textMuted, alpha);
        }
    }

    // --- TAB 4: LIVE INTERACTIVE SETTINGS ---
    void DrawTabSettings(const Config& cfg, const HubUiState& ui, const Palette& pal,
                         float alpha, const D2D1::Matrix3x2F& rootXf,
                         float innerL, float innerW, std::vector<HubHitRect>& outHits) {
        const float colGap = 14.0f, halfW = (innerW - colGap) * 0.5f;

        {
            DrawTileBox(innerL, 132.0f, halfW, 72.0f, true, pal, alpha);
            DrawPlainText(MakeLayout(L"ACTIVE DRIFT HUD", fmtStCardLabel_.Get(), false, 260.0f, 18.0f).Get(), innerL + 16.0f, 143.0f, pal.textMuted, alpha);
            DrawPlainText(MakeLayout(L"Safe in-panel switch (no accidental F3 off)", fmtStTip_.Get(), false, 280.0f, 18.0f).Get(), innerL + 16.0f, 169.0f, pal.textMuted, alpha * 0.85f);
            DrawButton(innerL + halfW - 118.0f, 148.0f, 102.0f, 38.0f,
                       ui.hudEnabled ? L"ENABLED" : L"DISABLED",
                       HubBtnId::ToggleHud, ui, pal, alpha, ui.hudEnabled, !ui.hudEnabled, outHits);
        }
        {
            float rx = innerL + halfW + colGap;
            DrawTileBox(rx, 132.0f, halfW, 72.0f, false, pal, alpha);
            DrawPlainText(MakeLayout(L"VISUAL THEME (INSTANT PREVIEW)", fmtStCardLabel_.Get(), false, 360.0f, 18.0f).Get(), rx + 16.0f, 142.0f, pal.textMuted, alpha);
            float bw = (halfW - 44.0f) / 3.0f;
            DrawButton(rx + 16.0f,             164.0f, bw, 30.0f, L"FH6 GOLD", HubBtnId::ThemeGold,    ui, pal, alpha, cfg.theme == HudTheme::FH6Gold,    false, outHits, fmtStSub_.Get());
            DrawButton(rx + 22.0f + bw,        164.0f, bw, 30.0f, L"CRIMSON",  HubBtnId::ThemeCrimson, ui, pal, alpha, cfg.theme == HudTheme::FH6Crimson, false, outHits, fmtStSub_.Get());
            DrawButton(rx + 28.0f + bw * 2.0f, 164.0f, bw, 30.0f, L"CLEAN",    HubBtnId::ThemeClean,   ui, pal, alpha, cfg.theme == HudTheme::FH6Clean,   false, outHits, fmtStSub_.Get());
        }

        {
            DrawTileBox(innerL, 216.0f, halfW, 72.0f, false, pal, alpha);
            DrawPlainText(MakeLayout(L"HUD SCALE", fmtStCardLabel_.Get(), false, 200.0f, 18.0f).Get(), innerL + 16.0f, 227.0f, pal.textMuted, alpha);
            wchar_t sc[24]; swprintf_s(sc, L"%d%%", static_cast<int>(std::lround(cfg.hudScale * 100.0f)));
            DrawShearedText(MakeLayout(sc, fmtStMedVal_.Get(), true, 120.0f, 34.0f).Get(), innerL + 16.0f, 246.0f, 263.0f, pal.textWhite, alpha, rootXf, -7.0f, false);
            DrawButton(innerL + halfW - 110.0f, 234.0f, 42.0f, 34.0f, L"\u2212", HubBtnId::ScaleDown, ui, pal, alpha, false, false, outHits);
            DrawButton(innerL + halfW - 58.0f,  234.0f, 42.0f, 34.0f, L"+",      HubBtnId::ScaleUp,   ui, pal, alpha, false, false, outHits);
        }
        {
            float rx = innerL + halfW + colGap;
            DrawTileBox(rx, 216.0f, halfW, 72.0f, false, pal, alpha);
            DrawPlainText(MakeLayout(L"FORZA GLASS CHIMES AUDIO", fmtStCardLabel_.Get(), false, 320.0f, 18.0f).Get(), rx + 16.0f, 226.0f, pal.textMuted, alpha);
            DrawButton(rx + 16.0f, 248.0f, 76.0f, 30.0f, cfg.soundEnabled ? L"SFX: ON" : L"SFX: OFF",
                       HubBtnId::ToggleSound, ui, pal, alpha, cfg.soundEnabled, false, outHits, fmtStSub_.Get());
            DrawButton(rx + 102.0f, 248.0f, 34.0f, 30.0f, L"\u2212", HubBtnId::VolDown, ui, pal, alpha, false, false, outHits);
            wchar_t vb[24]; swprintf_s(vb, L"%d%%", static_cast<int>(std::lround(cfg.soundVolume * 100.0f)));
            auto vl = MakeLayout(vb, fmtStTab_.Get(), true, 64.0f, 24.0f);
            DrawPlainText(vl.Get(), rx + 146.0f + (50.0f - MeasureLayoutWidth(vl.Get())) * 0.5f, 251.0f, pal.accentHi, alpha);
            DrawButton(rx + 206.0f, 248.0f, 34.0f, 30.0f, L"+", HubBtnId::VolUp, ui, pal, alpha, false, false, outHits);
            DrawButton(rx + halfW - 118.0f, 248.0f, 102.0f, 30.0f, L"TEST CHIME", HubBtnId::TestSound, ui, pal, alpha, true, false, outHits, fmtStSub_.Get());
        }

        {
            DrawTileBox(innerL, 300.0f, innerW, 72.0f, false, pal, alpha);
            DrawPlainText(MakeLayout(L"HUD ELEMENTS (CLICK TO TOGGLE)", fmtStCardLabel_.Get(), false, 360.0f, 18.0f).Get(), innerL + 16.0f, 310.0f, pal.textMuted, alpha);
            float bw = (innerW - 32.0f - 30.0f) / 4.0f;
            DrawButton(innerL + 16.0f,             332.0f, bw, 30.0f, cfg.showAngle    ? L"SLIP ANGLE: ON"  : L"SLIP ANGLE: OFF", HubBtnId::ToggleAngle,    ui, pal, alpha, cfg.showAngle,    false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 26.0f + bw,        332.0f, bw, 30.0f, cfg.showGrade    ? L"GRADE BADGE: ON" : L"GRADE BADGE: OFF",HubBtnId::ToggleGrade,    ui, pal, alpha, cfg.showGrade,    false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 36.0f + bw * 2.0f, 332.0f, bw, 30.0f, cfg.showDistance ? L"DISTANCE: ON"    : L"DISTANCE: OFF",   HubBtnId::ToggleDistance, ui, pal, alpha, cfg.showDistance, false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 46.0f + bw * 3.0f, 332.0f, bw, 30.0f, cfg.showPbBadge  ? L"PB CROWN: ON"    : L"PB CROWN: OFF",   HubBtnId::TogglePbBadge,  ui, pal, alpha, cfg.showPbBadge,  false, outHits, fmtStSub_.Get());
        }

        {
            DrawTileBox(innerL, 384.0f, innerW, 72.0f, false, pal, alpha);
            DrawPlainText(MakeLayout(L"CRASH & SCORING PHYSICS", fmtStCardLabel_.Get(), false, 320.0f, 18.0f).Get(), innerL + 16.0f, 394.0f, pal.textMuted, alpha);

            DrawButton(innerL + 16.0f, 416.0f, 146.0f, 30.0f,
                       cfg.crashBreakEnabled ? L"CRASH BURN: ON" : L"CRASH BURN: OFF",
                       HubBtnId::ToggleCrashBreak, ui, pal, alpha, cfg.crashBreakEnabled, false, outHits, fmtStSub_.Get());

            bool sLow = (cfg.crashSensitivity < 0.82f);
            bool sMid = (cfg.crashSensitivity >= 0.82f && cfg.crashSensitivity <= 1.22f);
            bool sHi  = (cfg.crashSensitivity > 1.22f);
            DrawButton(innerL + 174.0f, 416.0f, 92.0f, 30.0f, L"FORGIVING", HubBtnId::SensForgiving, ui, pal, alpha, sLow, false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 272.0f, 416.0f, 92.0f, 30.0f, L"BALANCED",  HubBtnId::SensBalanced,  ui, pal, alpha, sMid, false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 370.0f, 416.0f, 84.0f, 30.0f, L"STRICT",    HubBtnId::SensStrict,    ui, pal, alpha, sHi,  false, outHits, fmtStSub_.Get());

            DrawButton(innerL + 474.0f, 416.0f, 174.0f, 30.0f,
                       cfg.enableExtraSkills ? L"PRO TRICKS: ALL" : L"PRO TRICKS: BASIC",
                       HubBtnId::ToggleExtraSkills, ui, pal, alpha, cfg.enableExtraSkills, false, outHits, fmtStSub_.Get());
            DrawButton(innerL + 658.0f, 416.0f, innerW - 674.0f, 30.0f,
                       cfg.cashRewardEnabled ? L"GTA$ PAYOUT: ON" : L"GTA$ PAYOUT: OFF",
                       HubBtnId::ToggleCashReward, ui, pal, alpha, cfg.cashRewardEnabled, false, outHits, fmtStSub_.Get());
        }

        {
            DrawButton(innerL,          470.0f, 220.0f, 40.0f, L"LAUNCH HUD DEMO", HubBtnId::DemoPreview,  ui, pal, alpha, true,  false, outHits);
            DrawButton(innerL + 234.0f, 470.0f, 180.0f, 40.0f, L"RESET SESSION",   HubBtnId::ResetSession, ui, pal, alpha, false, false, outHits);
            DrawButton(innerL + innerW - 230.0f, 470.0f, 230.0f, 40.0f,
                       (ui.resetArmTimer > 0.0f) ? L"CONFIRM CAREER RESET?" : L"RESET ALL CAREER DATA",
                       HubBtnId::ResetCareer, ui, pal, alpha, false, true, outHits);
        }
    }

    void DrawMotorsportCursor(float mx, float my, bool hovering, const Palette& pal, float alpha) {
        Microsoft::WRL::ComPtr<ID2D1PathGeometry> geo;
        Microsoft::WRL::ComPtr<ID2D1GeometrySink> sink;
        if (FAILED(d2dFactory_->CreatePathGeometry(&geo)) || FAILED(geo->Open(&sink))) return;

        sink->BeginFigure(D2D1::Point2F(mx, my), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLine(D2D1::Point2F(mx,         my + 19.0f));
        sink->AddLine(D2D1::Point2F(mx + 5.2f,  my + 14.2f));
        sink->AddLine(D2D1::Point2F(mx + 13.8f, my + 13.8f));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        sink->Close();

        curRt_->SetTransform(D2D1::Matrix3x2F::Translation(1.2f, 2.0f));
        curRt_->FillGeometry(geo.Get(), Solid(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.55f * alpha)));
        curRt_->SetTransform(D2D1::Matrix3x2F::Identity());

        curRt_->FillGeometry(geo.Get(), Solid(WithAlpha(hovering ? pal.accentHi : pal.textWhite, alpha)));
        curRt_->DrawGeometry(geo.Get(), Solid(D2D1::ColorF(0.05f, 0.06f, 0.08f, 0.95f * alpha)), 1.3f);
    }

    bool ready_ = false;
    bool statsReady_ = false;
    bool comInited_ = false;
    std::wstring fontFamily_;
    std::vector<uint8_t> pixels_;
    std::vector<uint8_t> statsPixels_;

    VolumetricFireAtlas   fireAtlas_;
    ID2D1RenderTarget*    curRt_    = nullptr;
    ID2D1SolidColorBrush* curBrush_ = nullptr;

    Microsoft::WRL::ComPtr<ID2D1Factory>        d2dFactory_;
    Microsoft::WRL::ComPtr<IDWriteFactory>      dwriteFactory_;
    Microsoft::WRL::ComPtr<IWICImagingFactory>  wicFactory_;

    Microsoft::WRL::ComPtr<IWICBitmap>          wicBitmap_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget>   rt_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hudBrush_;

    Microsoft::WRL::ComPtr<IWICBitmap>          statsBitmap_;
    Microsoft::WRL::ComPtr<ID2D1RenderTarget>   statsRt_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> statsBrush_;

    Microsoft::WRL::ComPtr<IDWriteTypography>   tabularTypo_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle>    strokeFlat_;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle>    strokeRound_;

    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtScore_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtMultBig_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtGrade_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtMicroTel_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtRibbonLabel_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtRibbonPts_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtHistoryLabel_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtHistoryPts_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtBankedTotal_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStamp_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtSummary_;

    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStKicker_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStTitle_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStTab_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStRank_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStCardLabel_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStHeroVal_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStMedVal_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStSub_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStTechName_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStTechVal_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStTip_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat>   fmtStFooter_;
};

} // namespace hdrift
