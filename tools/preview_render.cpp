// Standalone visual verification harness (v4.0):
// Renders our EXACT production HorizonHudRenderer:
//   1. v4_hud_states_sheet.png      (Concept 6 Sky + Concept 6 Night + Championship Podium Banked + Volumetric Fire Burn!)
//   2. v4_fire_burn_progression.png (Volumetric Fluid-Fire Burn progression t=0.25s, 0.62s, 1.05s + bright sky check!)
//   3. v4_hub_tabs_sheet.png        (All 4 cleaned F2 Hub tabs: Overview without Quick Actions, Tricks 26, Ranks 12, Settings)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstdio>
#include <vector>
#include <string>
#include "../src/hd_renderer.hpp"

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

using namespace hdrift;

static bool SavePbgraToPng(const std::wstring& path, const uint8_t* pbgra, int w, int h) {
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) return false;
    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(wic->CreateStream(&stream))) return false;
    if (FAILED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE))) return false;
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> enc;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) return false;
    if (FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return false;
    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(enc->CreateNewFrame(&frame, nullptr))) return false;
    if (FAILED(frame->Initialize(nullptr))) return false;
    if (FAILED(frame->SetSize(w, h))) return false;
    WICPixelFormatGUID fmt = GUID_WICPixelFormat32bppBGRA;
    if (FAILED(frame->SetPixelFormat(&fmt))) return false;

    std::vector<uint8_t> bgra(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < static_cast<size_t>(w) * h; ++i) {
        uint8_t b = pbgra[i * 4 + 0];
        uint8_t g = pbgra[i * 4 + 1];
        uint8_t r = pbgra[i * 4 + 2];
        uint8_t a = pbgra[i * 4 + 3];
        if (a > 0 && a < 255) {
            b = static_cast<uint8_t>(std::min(255, (b * 255 + a / 2) / a));
            g = static_cast<uint8_t>(std::min(255, (g * 255 + a / 2) / a));
            r = static_cast<uint8_t>(std::min(255, (r * 255 + a / 2) / a));
        }
        bgra[i * 4 + 0] = b; bgra[i * 4 + 1] = g; bgra[i * 4 + 2] = r; bgra[i * 4 + 3] = a;
    }

    if (FAILED(frame->WritePixels(h, w * 4, static_cast<UINT>(bgra.size()), bgra.data()))) return false;
    if (FAILED(frame->Commit())) return false;
    return SUCCEEDED(enc->Commit());
}

static void BlitPbgraOver(std::vector<uint8_t>& dst, int dw, int dh,
                          const uint8_t* src, int sw, int sh, int ox, int oy) {
    for (int y = 0; y < sh; ++y) {
        int dy = oy + y;
        if (dy < 0 || dy >= dh) continue;
        for (int x = 0; x < sw; ++x) {
            int dx = ox + x;
            if (dx < 0 || dx >= dw) continue;
            const uint8_t* sp = src + (static_cast<size_t>(y) * sw + x) * 4;
            uint8_t* dp = dst.data() + (static_cast<size_t>(dy) * dw + dx) * 4;
            uint32_t sa = sp[3];
            if (sa == 0) continue;
            uint32_t inv = 255 - sa;
            dp[0] = static_cast<uint8_t>(std::min<uint32_t>(255, sp[0] + (dp[0] * inv + 127) / 255));
            dp[1] = static_cast<uint8_t>(std::min<uint32_t>(255, sp[1] + (dp[1] * inv + 127) / 255));
            dp[2] = static_cast<uint8_t>(std::min<uint32_t>(255, sp[2] + (dp[2] * inv + 127) / 255));
            dp[3] = 255;
        }
    }
}

static void FillSkyGradient(std::vector<uint8_t>& img, int w, int h, int x0, int y0, int rw, int rh) {
    for (int y = 0; y < rh; ++y) {
        int py = y0 + y;
        if (py < 0 || py >= h) continue;
        float t = static_cast<float>(y) / static_cast<float>(std::max(1, rh));
        uint8_t r = static_cast<uint8_t>(104 + t * 110);
        uint8_t g = static_cast<uint8_t>(172 + t * 58);
        uint8_t b = static_cast<uint8_t>(232 + t * 18);
        for (int x = 0; x < rw; ++x) {
            int px = x0 + x;
            if (px < 0 || px >= w) continue;
            size_t idx = (static_cast<size_t>(py) * w + px) * 4;
            img[idx + 0] = b; img[idx + 1] = g; img[idx + 2] = r; img[idx + 3] = 255;
        }
    }
}

int wmain(int argc, wchar_t** argv) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::wstring outDir = (argc >= 2) ? argv[1] : L".";

    {
        HorizonHudRenderer renderer;
        if (!renderer.Init()) {
            printf("Renderer init failed!\n");
            CoUninitialize();
            return 1;
        }

        // --------------------------------------------------------------------
        // 1. v4.0 HUD States Sheet (1960 x 740)
        // --------------------------------------------------------------------
        const int sheetW = 1960, sheetH = 740;
        std::vector<uint8_t> sheet(static_cast<size_t>(sheetW) * sheetH * 4, 255);
        for (int y = 0; y < sheetH; ++y) {
            float t = static_cast<float>(y) / sheetH;
            uint8_t r = static_cast<uint8_t>(24 - t * 8);
            uint8_t g = static_cast<uint8_t>(28 - t * 9);
            uint8_t b = static_cast<uint8_t>(36 - t * 11);
            for (int x = 0; x < sheetW; ++x) {
                bool div = (x == sheetW / 2) || (y == sheetH / 2);
                size_t idx = (static_cast<size_t>(y) * sheetW + x) * 4;
                sheet[idx + 0] = div ? 52 : b;
                sheet[idx + 1] = div ? 46 : g;
                sheet[idx + 2] = div ? 42 : r;
                sheet[idx + 3] = 255;
            }
        }
        // Top-Left Bright Miami Sky
        FillSkyGradient(sheet, sheetW, sheetH, 0, 0, sheetW / 2, sheetH / 2);

        // Panel 1 (Top-Left, Bright Sky): Concept 6 Active — SPLIT THE GAP + REVERSE ENTRY + KISS THE WALL
        {
            HudSnapshot s{};
            s.state = ChainState::Active; s.visibility = 1.0f; s.ribbonGlintAge = 0.42f;
            s.displayScore = 36930; s.rawScore = 36930; s.multiplier = 5.0f; s.multProgress = 0.86f;
            s.graceFraction = 0.82f; s.isDriftingNow = true; s.isDeepAngle = true;
            s.slipAngleDeg = 62.0f; s.driftDir = -1; s.chainMeters = 542.0;
            s.theme = HudTheme::FH6Gold;
            s.skills = {
                { L"SPLIT THE GAP", 1250, SkillIcon::SplitGap,      SkillTier::Ultimate, 0.22f },
                { L"REVERSE ENTRY", 1300, SkillIcon::BackwardEntry, SkillTier::Ultimate, 0.95f },
                { L"KISS THE WALL",  950, SkillIcon::DriftTap,      SkillTier::Ultimate, 1.75f },
            };
            renderer.Render(s);
            BlitPbgraOver(sheet, sheetW, sheetH, renderer.Pixels(), renderer.Width(), renderer.Height(), 10, 15);
        }

        // Panel 2 (Top-Right, Dark Night Tarmac): Concept 6 Active — FEINT ENTRY + MANJI CHAIN x4 + CHOKU DORI
        {
            HudSnapshot s{};
            s.state = ChainState::Active; s.visibility = 1.0f; s.ribbonGlintAge = 1.0f;
            s.displayScore = 16480; s.rawScore = 16480; s.multiplier = 3.5f; s.multProgress = 0.68f;
            s.graceFraction = 0.78f; s.isDriftingNow = true; s.isDeepAngle = false;
            s.slipAngleDeg = 54.0f; s.driftDir = 1; s.chainMeters = 310.0; s.manjiLinks = 4;
            s.theme = HudTheme::FH6Gold;
            s.skills = {
                { L"FEINT ENTRY",          750, SkillIcon::Feint,     SkillTier::Awesome,  0.24f },
                { L"MANJI CHAIN \u00D74", 1100, SkillIcon::Manji,     SkillTier::Ultimate, 0.95f },
                { L"CHOKU DORI",           750, SkillIcon::ChokuDori, SkillTier::Awesome,  1.80f },
            };
            renderer.Render(s);
            BlitPbgraOver(sheet, sheetW, sheetH, renderer.Pixels(), renderer.Width(), renderer.Height(), 990, 15);
        }

        // Panel 3 (Bottom-Left): Championship Podium BANKED + PB + 3 Telemetry Chips
        {
            HudSnapshot s{};
            s.state = ChainState::Banked; s.visibility = 1.0f; s.stateTimer = 0.58f;
            s.bankedRaw = 36930; s.finalTotal = 184650; s.multiplier = 5.0f;
            s.chainMeters = 542.0; s.chainMaxAngle = 64.0f; s.isNewPB = true;
            s.theme = HudTheme::FH6Gold;
            renderer.Render(s);
            BlitPbgraOver(sheet, sheetW, sheetH, renderer.Pixels(), renderer.Width(), renderer.Height(), 10, 385);
        }

        // Panel 4 (Bottom-Right): NEW Volumetric Fluid-Fire Burn (SKILL CHAIN BURNED, mid-burn!)
        {
            HudSnapshot s{};
            s.state = ChainState::Broken; s.visibility = 1.0f; s.stateTimer = 0.65f;
            s.rawScore = 36930; s.multiplier = 5.0f; s.finalTotal = 184650;
            s.theme = HudTheme::FH6Gold;
            renderer.Render(s);
            BlitPbgraOver(sheet, sheetW, sheetH, renderer.Pixels(), renderer.Width(), renderer.Height(), 990, 385);
        }

        SavePbgraToPng(outDir + L"\\hud_showcase.png", sheet.data(), sheetW, sheetH);

        // --------------------------------------------------------------------
        // 2. Volumetric Fire Burn Progression Sheet (1960 x 740)
        //    Inspect fire readability at early / mid / late burn + Bright Sky!
        // --------------------------------------------------------------------
        std::vector<uint8_t> fireSheet(static_cast<size_t>(sheetW) * sheetH * 4, 255);
        for (int y = 0; y < sheetH; ++y) {
            for (int x = 0; x < sheetW; ++x) {
                bool div = (x == sheetW / 2) || (y == sheetH / 2);
                size_t idx = (static_cast<size_t>(y) * sheetW + x) * 4;
                fireSheet[idx + 0] = div ? 52 : 26;
                fireSheet[idx + 1] = div ? 46 : 22;
                fireSheet[idx + 2] = div ? 42 : 20;
                fireSheet[idx + 3] = 255;
            }
        }
        // Bottom-Right panel on Bright Miami Sky to verify fire contrast in daylight!
        FillSkyGradient(fireSheet, sheetW, sheetH, sheetW / 2 + 1, sheetH / 2 + 1, sheetW / 2 - 1, sheetH / 2 - 1);

        const float burnTimes[4] = { 0.28f, 0.62f, 1.02f, 0.58f };
        const int   bx[4]        = { 10, 990, 10, 990 };
        const int   by[4]        = { 15, 15, 385, 385 };
        for (int i = 0; i < 4; ++i) {
            HudSnapshot s{};
            s.state = ChainState::Broken; s.visibility = 1.0f; s.stateTimer = burnTimes[i];
            s.rawScore = 36930; s.multiplier = 5.0f; s.finalTotal = 184650;
            s.theme = HudTheme::FH6Gold;
            renderer.Render(s);
            BlitPbgraOver(fireSheet, sheetW, sheetH, renderer.Pixels(), renderer.Width(), renderer.Height(), bx[i], by[i]);
        }
        SavePbgraToPng(outDir + L"\\fire_burn_fx.png", fireSheet.data(), sheetW, sheetH);

        // --------------------------------------------------------------------
        // 3. All 4 Cleaned Interactive F2 Hub Tabs Sheet (1920 x 1200)
        // --------------------------------------------------------------------
        DriftRecords rec{};
        rec.bestChain          = 248500;
        rec.totalBanked        = 1482600;
        rec.chainsBanked       = 142;
        rec.chainsBroken       = 14;
        rec.totalDriftMeters   = 42850.0;
        rec.longestDriftMeters = 648.0;
        rec.longestDriftSec    = 14.8f;
        rec.maxAngleDeg        = 74.0f;
        rec.maxDriftSpeedKmh   = 164.0f;
        rec.highestManjiLink   = 6;
        rec.backwardEntries    = 19;
        rec.feintEntries       = 27;
        rec.brakeDrifts        = 34;
        rec.powerOvers         = 41;
        rec.clutchKicks        = 16;
        rec.wallTaps           = 47;
        rec.transitions        = 186;
        rec.manjiChains        = 24;
        rec.chokuDoris         = 11;
        rec.figureEights       = 5;
        rec.extremeAngles      = 14;
        rec.hyperDrifts        = 8;
        rec.driftPasses        = 31;
        rec.splitGaps          = 14;
        rec.oncomingDrifts     = 17;
        rec.closeShaves        = 23;
        rec.doorToDoors        = 9;
        rec.threadNeedles      = 6;
        rec.drifts180          = 21;
        rec.longSlides         = 12;
        rec.untouchables       = 5;
        rec.spins360           = 12;
        rec.donuts             = 15;
        rec.jTurns             = 7;
        rec.twoWheels          = 4;
        rec.driftLandings      = 13;
        rec.sessionBestChain   = 184650;
        rec.sessionBanked      = 412800;
        rec.lastBankedChain    = 184650;
        rec.sessionMeters      = 4260.0;

        Config cfg{};
        cfg.theme = HudTheme::FH6Gold;
        cfg.soundVolume = 0.22f;

        const int hubSheetW = 1920, hubSheetH = 1200;
        std::vector<uint8_t> hubSheet(static_cast<size_t>(hubSheetW) * hubSheetH * 4, 255);
        for (int y = 0; y < hubSheetH; ++y) {
            float t = static_cast<float>(y) / hubSheetH;
            uint8_t r = static_cast<uint8_t>(20 - t * 6);
            uint8_t g = static_cast<uint8_t>(24 - t * 7);
            uint8_t b = static_cast<uint8_t>(32 - t * 9);
            for (int x = 0; x < hubSheetW; ++x) {
                size_t idx = (static_cast<size_t>(y) * hubSheetW + x) * 4;
                hubSheet[idx + 0] = b; hubSheet[idx + 1] = g; hubSheet[idx + 2] = r; hubSheet[idx + 3] = 255;
            }
        }

        std::vector<HubHitRect> hits;
        const HubTab tabs[4] = { HubTab::Overview, HubTab::Tricks, HubTab::Ranks, HubTab::Settings };
        const int posX[4] = { 10, 970, 10, 970 };
        const int posY[4] = { 10, 10, 610, 610 };

        for (int i = 0; i < 4; ++i) {
            HubUiState ui{};
            ui.tab = tabs[i];
            ui.hudEnabled = true;
            if (i == 1) {
                ui.tricksFilter = TricksFilter::ProxStunt; // show SPLIT / DRIFT GAP + ONCOMING DRIFT in Tricks tab!
            }
            if (i == 3) {
                ui.showCursor = true;
                ui.mouseX = 768.0f;
                ui.mouseY = 262.0f;
                ui.hovered = HubBtnId::TestSound;
            }
            renderer.RenderHub(rec, cfg, ui, 1.0f, hits);
            BlitPbgraOver(hubSheet, hubSheetW, hubSheetH,
                          renderer.StatsPixels(), renderer.StatsWidth(), renderer.StatsHeight(),
                          posX[i], posY[i]);
        }
        SavePbgraToPng(outDir + L"\\drift_hub.png", hubSheet.data(), hubSheetW, hubSheetH);

        renderer.Shutdown();
    }

    CoUninitialize();
    printf("v4.0 preview render OK!\n");
    return 0;
}
