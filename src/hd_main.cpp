#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <cmath>
#include <algorithm>
#include "hd_common.hpp"
#include "hd_vicehook.hpp"
#include "hd_vise_overlay.hpp"
#include "hd_physics.hpp"
#include "hd_audio.hpp"
#include "hd_hub_ui.hpp"
#include "hd_input_guard.hpp"
#include "hd_renderer.hpp"

namespace {

using namespace hdrift;

HMODULE               g_selfMod       = nullptr;
HANDLE                g_loaderThread  = nullptr;
std::wstring          g_modDir;
std::wstring          g_tomlPath;
std::wstring          g_logPath;
std::wstring          g_recordsPath;

Logger                g_log;
AsyncFileWriter       g_fileWriter;
Config                g_cfg;
DriftRecords          g_records;
ViceHookBridge        g_vh;

// Dual lock-free RGBA canvases (Active HUD top-center + Interactive F2 Hub centered)
HudCanvasStore        g_hudCanvas(HorizonHudRenderer::kWidth,      HorizonHudRenderer::kHeight,      0.239f, false);
HudCanvasStore        g_hubCanvas(HorizonHudRenderer::kStatsWidth, HorizonHudRenderer::kStatsHeight, 0.585f, true);

DriftPhysicsEngine    g_engine;
ProceduralAudio       g_audio;

std::atomic<bool>     g_stopRequested{ false };
std::atomic<bool>     g_scriptRegistered{ false };

// Interactive F2 Hub state & hit-testing rects (updated by background render worker!)
HubUiState            g_hubUi;
bool                  g_hubOpen       = false;
float                 g_hubVis        = 0.0f;
bool                  g_hubDirty      = true;
bool                  g_prevHubKey    = false;
bool                  g_prevEscKey    = false;
bool                  g_prevLmbDown   = false;
bool                  g_prevTabKeys[4]= {};
bool                  g_prevToggleKey = false;
bool                  g_prevReloadKey = false;
double                g_lastSavedMeters = 0.0;
HWND                  g_gameHwnd      = nullptr;

uint64_t              g_lastFrameQpc  = 0;
uint64_t              g_qpcFreq       = 1;

// On-demand 5.85s v4.0 showcase demo (launched from F2 -> Settings -> Launch HUD Demo!)
float                 g_demoTimer     = 0.0f;
int                   g_demoCueStage  = 0;

// Cached vehicle model eligibility & throttled dual-side traffic sensors
uint64_t              g_cachedModel           = 0;
bool                  g_cachedEligible        = false;
int                   g_trafficPollTick       = 0;
EntityHandle          g_cachedClosestTraffic{};
float                 g_cachedClosestDist     = 999.0f;
bool                  g_cachedClosestOncoming = false;
EntityHandle          g_cachedLeftVeh{};
float                 g_cachedLeftDist        = 999.0f;
EntityHandle          g_cachedRightVeh{};
float                 g_cachedRightDist       = 999.0f;

// ============================================================================
// Dedicated Background Direct2D Render Worker (ZERO stutter on GTA VI thread!)
// ============================================================================
struct RenderMailbox {
    std::mutex              mtx;
    std::condition_variable cv;
    bool                    running       = false;
    bool                    hasHudJob     = false;
    bool                    hudVisible    = false;
    HudSnapshot             hudSnap{};
    float                   hudX          = 0.50f;
    float                   hudY          = 0.080f;
    float                   hudScale      = 1.0f;

    bool                    hasHubJob     = false;
    bool                    hubVisible    = false;
    DriftRecords            hubRec{};
    Config                  hubCfg{};
    HubUiState              hubUi{};
    float                   hubVis        = 0.0f;

    std::mutex              hitsMtx;
    std::vector<HubHitRect> hubHits;
};

RenderMailbox         g_renderBox;
std::thread           g_renderThread;

void RenderWorkerLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

    HorizonHudRenderer renderer;
    bool ok = renderer.Init();
    g_log.Printf("render_worker: Direct2D v1.0 init=%d (hud %dx%d, hub %dx%d)",
        (int)ok,
        HorizonHudRenderer::kWidth, HorizonHudRenderer::kHeight,
        HorizonHudRenderer::kStatsWidth, HorizonHudRenderer::kStatsHeight);

    uint64_t lastHudPublishMs = 0;
    ChainState lastHudState   = ChainState::Idle;
    std::vector<HubHitRect> localHits;

    while (true) {
        bool doHud = false, hudVis = false;
        HudSnapshot hudSnap{};
        float hx = 0.50f, hy = 0.080f, hs = 1.0f;

        bool doHub = false, hubVis = false;
        DriftRecords hubRec{};
        Config hubCfg{};
        HubUiState hubUi{};
        float hubVisF = 0.0f;

        {
            std::unique_lock<std::mutex> lk(g_renderBox.mtx);
            g_renderBox.cv.wait(lk, []() {
                return !g_renderBox.running || g_renderBox.hasHudJob || g_renderBox.hasHubJob;
            });
            if (!g_renderBox.running) break;

            if (g_renderBox.hasHudJob) {
                doHud   = true;
                hudVis  = g_renderBox.hudVisible;
                hudSnap = g_renderBox.hudSnap;
                hx      = g_renderBox.hudX;
                hy      = g_renderBox.hudY;
                hs      = g_renderBox.hudScale;
                g_renderBox.hasHudJob = false;
            }
            if (g_renderBox.hasHubJob) {
                doHub   = true;
                hubVis  = g_renderBox.hubVisible;
                hubRec  = g_renderBox.hubRec;
                hubCfg  = g_renderBox.hubCfg;
                hubUi   = g_renderBox.hubUi;
                hubVisF = g_renderBox.hubVis;
                g_renderBox.hasHubJob = false;
            }
        }

        if (!ok) continue;

        if (doHud) {
            if (!hudVis || hudSnap.visibility <= 0.002f || hudSnap.state == ChainState::Idle) {
                g_hudCanvas.SetHidden();
                lastHudState = ChainState::Idle;
            } else {
                // Silky 60+ FPS off-thread HUD animation cadence (state transitions upload immediately!)
                // Zero stutter on GTA VI's main fiber; 0 uploads when cruising with idle chain!
                uint64_t nowMs = GetTickCount64();
                constexpr uint64_t kMinIntervalMs = 15;
                if (hudSnap.state != lastHudState || (nowMs - lastHudPublishMs >= kMinIntervalMs)) {
                    lastHudPublishMs = nowMs;
                    lastHudState     = hudSnap.state;
                    if (renderer.Render(hudSnap)) {
                        g_hudCanvas.PublishFromPbgra(renderer.Pixels(), hx, hy, hs, true);
                    }
                }
            }
        }

        if (doHub) {
            if (!hubVis || hubVisF <= 0.002f) {
                g_hubCanvas.SetHidden();
            } else {
                if (renderer.RenderHub(hubRec, hubCfg, hubUi, hubVisF, localHits)) {
                    {
                        std::lock_guard<std::mutex> hlk(g_renderBox.hitsMtx);
                        g_renderBox.hubHits = localHits;
                    }
                    g_hubCanvas.PublishFromPbgra(renderer.StatsPixels(), 0.50f, 0.50f, 1.0f, true);
                }
            }
        }
    }

    g_hudCanvas.SetHidden();
    g_hubCanvas.SetHidden();
    renderer.Shutdown();
}

void StartRenderWorker() {
    std::lock_guard<std::mutex> lk(g_renderBox.mtx);
    if (g_renderBox.running) return;
    g_renderBox.running = true;
    g_renderThread = std::thread(&RenderWorkerLoop);
}

void StopRenderWorker(bool fastExit = false) {
    {
        std::lock_guard<std::mutex> lk(g_renderBox.mtx);
        if (!g_renderBox.running) return;
        g_renderBox.running = false;
    }
    g_renderBox.cv.notify_all();
    if (g_renderThread.joinable()) {
        if (fastExit) g_renderThread.detach();
        else g_renderThread.join();
    }
}

void SubmitHudRender(const HudSnapshot& snap, bool visible) {
    {
        std::lock_guard<std::mutex> lk(g_renderBox.mtx);
        g_renderBox.hudVisible = visible;
        if (visible) {
            g_renderBox.hudSnap  = snap;
            g_renderBox.hudX     = g_cfg.hudX;
            g_renderBox.hudY     = g_cfg.hudY;
            g_renderBox.hudScale = g_cfg.hudScale;
        }
        g_renderBox.hasHudJob = true;
    }
    g_renderBox.cv.notify_one();
}

void SubmitHubRender(bool visible) {
    {
        std::lock_guard<std::mutex> lk(g_renderBox.mtx);
        g_renderBox.hubVisible = visible;
        g_renderBox.hubVis     = g_hubVis;
        if (visible) {
            g_renderBox.hubRec = g_records;
            g_renderBox.hubCfg = g_cfg;
            g_renderBox.hubUi  = g_hubUi;
        }
        g_renderBox.hasHubJob = true;
    }
    g_renderBox.cv.notify_one();
}

// ============================================================================
// Helpers: Timing, Keys, Window, Telemetry & Demo
// ============================================================================
float ComputeRawDeltaTime() {
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (g_lastFrameQpc == 0) {
        g_lastFrameQpc = static_cast<uint64_t>(now.QuadPart);
        return 1.0f / 60.0f;
    }
    uint64_t diff = static_cast<uint64_t>(now.QuadPart) - g_lastFrameQpc;
    g_lastFrameQpc = static_cast<uint64_t>(now.QuadPart);
    float dt = static_cast<float>(static_cast<double>(diff) / static_cast<double>(g_qpcFreq));
    return std::clamp(dt, 0.001f, 5.0f);
}

bool IsKeyJustPressed(int vk, bool& prevState) {
    if (vk <= 0) { prevState = false; return false; }
    bool down = (HubInputGuard::RealGetAsyncKeyState(vk) & 0x8000) != 0;
    bool just = down && !prevState;
    prevState = down;
    return just;
}

HWND ResolveGameWindow() {
    if (g_gameHwnd && IsWindow(g_gameHwnd)) return g_gameHwnd;
    HWND fg = GetForegroundWindow();
    if (fg) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == GetCurrentProcessId()) {
            g_gameHwnd = fg;
            return fg;
        }
    }
    return nullptr;
}

void SetHubOpenState(bool open) {
    if (open) {
        if (HWND hwnd = ResolveGameWindow()) {
            HubInputGuard::AttachWindow(hwnd);
        }
    }
    g_hubOpen = open;
    g_hubDirty = true;
    g_hubUi.showCursor = open;
    HubInputGuard::SetCaptured(open);
    ViseCanvasOverlay::SetMenuInputCapture(open);
}

bool IsVehicleEligible(uint64_t modelHash, const Config& cfg) {
    if (modelHash == 0) return true;
    if (modelHash == g_cachedModel) return g_cachedEligible;
    g_cachedModel = modelHash;

    bool excluded = g_vh.IsModelBoat(modelHash) ||
                    g_vh.IsModelHeli(modelHash) ||
                    g_vh.IsModelPlane(modelHash) ||
                    g_vh.IsModelTrain(modelHash) ||
                    g_vh.IsModelBicycle(modelHash);
    if (!excluded && !cfg.allowBikes && g_vh.IsModelBike(modelHash)) excluded = true;
    g_cachedEligible = !excluded;
    return g_cachedEligible;
}

VehicleTelemetry SampleTelemetry(bool chainActive) {
    VehicleTelemetry tel{};
    if (g_vh.IsCutscenePlaying() || !g_vh.IsScreenFadedIn()) return tel;

    EntityHandle ped = g_vh.PlayerPedId();
    if (!ped.IsValid() || g_vh.IsEntityDead(ped)) return tel;

    EntityHandle veh = g_vh.GetVehiclePedIsUsing(ped, false);
    if (!veh.IsValid() || !g_vh.DoesEntityExist(veh) || !g_vh.IsEntityAVehicle(veh)) return tel;

    EntityHandle driver = g_vh.GetDriverOfVehicle(veh);
    if (driver.IsValid() && driver != ped) return tel;

    uint64_t modelHash = g_vh.GetEntityModel(veh);
    if (!IsVehicleEligible(modelHash, g_cfg)) return tel;

    tel.validGroundDriver = true;
    tel.veh               = veh;
    tel.speedMps          = std::max(0.0f, g_vh.GetEntitySpeed(veh));
    tel.speedKmh          = tel.speedMps * 3.6f;

    // Fast path when parked/stationary & no active chain: skip expensive vector/world queries!
    if (tel.speedKmh < 2.5f && !chainActive) {
        tel.burnout = g_vh.IsVehicleInBurnout(veh);
        if (!tel.burnout) {
            tel.pos = g_vh.GetEntityCoords(veh);
            return tel;
        }
    }

    Vec3f vel   = g_vh.GetEntitySpeedVector(veh, false);
    Vec3f fwd   = g_vh.GetEntityForwardVector(veh);
    Vec3f right = g_vh.GetEntityRightVector(veh);
    tel.velWorld = vel;

    if (vel.LengthSq2D() < 0.01f && tel.speedMps > 0.5f) {
        Vec3f localV = g_vh.GetEntitySpeedVector(veh, true);
        tel.vRight   = localV.x;
        tel.vForward = localV.y;
    } else if (fwd.LengthSq2D() > 0.01f && right.LengthSq2D() > 0.01f) {
        tel.vForward = vel.x * fwd.x   + vel.y * fwd.y;
        tel.vRight   = vel.x * right.x + vel.y * right.y;
    } else {
        Vec3f localV = g_vh.GetEntitySpeedVector(veh, true);
        tel.vRight   = localV.x;
        tel.vForward = localV.y;
    }

    const float rad2deg = 57.2957795f;
    if (tel.speedMps > 0.5f) {
        tel.slipAngleSigned = std::atan2(tel.vRight, tel.vForward) * rad2deg;
        tel.slipAngleAbs    = std::abs(tel.slipAngleSigned);
    }

    Vec3f rotVel         = g_vh.GetEntityRotationVelocity(veh);
    tel.yawRateDegPerSec = rotVel.z * rad2deg;
    tel.steerRad         = g_vh.GetVehicleSteeringAngle(veh);
    tel.handbrake        = g_vh.IsVehicleHandbrakeOn(veh);
    tel.burnout          = g_vh.IsVehicleInBurnout(veh);
    tel.nitrous          = g_vh.IsNitrousActive(veh);
    tel.inAir            = g_vh.IsEntityInAir(veh);
    tel.onAllWheels      = g_vh.IsVehicleOnAllWheels(veh);
    tel.inWater          = g_vh.IsEntityInWater(veh);
    tel.upsideDown       = g_vh.IsEntityUpsideDown(veh);
    tel.collided         = g_vh.HasEntityCollidedWithAnything(veh);
    tel.heightAboveGround = g_vh.GetEntityHeightAboveGround(veh);
    tel.bodyHealth       = g_vh.GetVehicleBodyHealth(veh);
    tel.engineHealth     = g_vh.GetVehicleEngineHealth(veh);
    tel.pos              = g_vh.GetEntityCoords(veh);

    // Dual-side lateral traffic proximity sensors (~15 Hz) for SPLIT THE GAP, DRIFT GAP,
    // THREAD THE NEEDLE, ONCOMING DRIFT, CLOSE SHAVE & DOOR TO DOOR!
    if (g_cfg.enableExtraSkills && tel.speedKmh >= 42.0f) {
        if (++g_trafficPollTick >= 4) {
            g_trafficPollTick       = 0;
            g_cachedClosestTraffic  = {};
            g_cachedClosestDist     = 999.0f;
            g_cachedClosestOncoming = false;
            g_cachedLeftVeh         = {};
            g_cachedLeftDist        = 999.0f;
            g_cachedRightVeh        = {};
            g_cachedRightDist       = 999.0f;

            // Compute travel-aligned forward & right axes so side probes work accurately even at 60 deg drift!
            Vec3f velDir = fwd;
            float vLen = vel.Length2D();
            if (vLen > 1.5f) {
                velDir.x = vel.x / vLen;
                velDir.y = vel.y / vLen;
                velDir.z = 0.0f;
            }
            // In GTA world XY (+Y north, +X east), right = (velDir.y, -velDir.x)
            Vec3f latRight{ velDir.y, -velDir.x, 0.0f };

            Vec3f probeL{ tel.pos.x - latRight.x * 3.4f + velDir.x * 0.9f,
                          tel.pos.y - latRight.y * 3.4f + velDir.y * 0.9f,
                          tel.pos.z };
            Vec3f probeR{ tel.pos.x + latRight.x * 3.4f + velDir.x * 0.9f,
                          tel.pos.y + latRight.y * 3.4f + velDir.y * 0.9f,
                          tel.pos.z };

            auto evalCandidate = [&](EntityHandle cand) {
                if (!cand.IsValid() || cand == veh || !g_vh.DoesEntityExist(cand)) return;
                Vec3f op = g_vh.GetEntityCoords(cand);
                float dist = tel.pos.DistTo(op);
                if (dist > 7.2f) return;

                float dx = op.x - tel.pos.x;
                float dy = op.y - tel.pos.y;
                float sideDot = dx * latRight.x + dy * latRight.y;

                if (sideDot <= 0.0f) {
                    if (dist < g_cachedLeftDist) {
                        g_cachedLeftVeh  = cand;
                        g_cachedLeftDist = dist;
                    }
                } else {
                    if (dist < g_cachedRightDist) {
                        g_cachedRightVeh  = cand;
                        g_cachedRightDist = dist;
                    }
                }

                if (dist < g_cachedClosestDist) {
                    g_cachedClosestTraffic = cand;
                    g_cachedClosestDist    = dist;
                    Vec3f oFwd = g_vh.GetEntityForwardVector(cand);
                    g_cachedClosestOncoming = (velDir.x * oFwd.x + velDir.y * oFwd.y) < -0.45f;
                }
            };

            evalCandidate(g_vh.GetClosestVehicle(probeL, 5.8f, 70));
            evalCandidate(g_vh.GetClosestVehicle(probeR, 5.8f, 70));
        }

        tel.closestTraffic         = g_cachedClosestTraffic;
        tel.closestTrafficDist     = g_cachedClosestDist;
        tel.closestTrafficOncoming = g_cachedClosestOncoming;
        tel.closestLeftVeh         = g_cachedLeftVeh;
        tel.closestLeftDist        = g_cachedLeftDist;
        tel.closestRightVeh        = g_cachedRightVeh;
        tel.closestRightDist       = g_cachedRightDist;
    } else {
        g_cachedClosestTraffic  = {};
        g_cachedClosestDist     = 999.0f;
        g_cachedClosestOncoming = false;
        g_cachedLeftVeh         = {};
        g_cachedLeftDist        = 999.0f;
        g_cachedRightVeh        = {};
        g_cachedRightDist       = 999.0f;
    }

    return tel;
}

// 5.85-second showcase demo demonstrating ALL v4.0 features (Concept 6 + SPLIT THE GAP + Banked Podium + Volumetric Fire Burn!)
HudSnapshot BuildDemoSnapshot(float t) {
    HudSnapshot s{};
    s.theme        = g_cfg.theme;
    s.showAngle    = g_cfg.showAngle;
    s.showGrade    = g_cfg.showGrade;
    s.showDistance = g_cfg.showDistance;
    s.showPbBadge  = g_cfg.showPbBadge;
    s.masterAlpha  = g_cfg.hudOpacity;

    if (t < 1.35f) {
        s.state          = ChainState::Active;
        s.visibility     = std::min(1.0f, t / 0.34f);
        s.stateTimer     = t;
        s.ribbonGlintAge = std::clamp(t / 0.45f, 0.0f, 1.0f);
        s.displayScore   = static_cast<int64_t>(11200.0f + t * 9600.0f);
        s.rawScore       = s.displayScore;
        s.multiplier     = 3.5f;
        s.multProgress   = std::min(0.96f, 0.40f + t * 0.42f);
        s.graceFraction  = 0.86f;
        s.isDriftingNow  = true;
        s.isDeepAngle    = true;
        s.slipAngleDeg   = 58.0f + std::sin(t * 5.0f) * 3.0f;
        s.driftDir       = 1;
        s.chainMeters    = 210.0 + t * 85.0;
        s.manjiLinks     = 4;
        s.skills = {
            { L"FEINT ENTRY",         750, SkillIcon::Feint,     SkillTier::Awesome,  t },
            { L"MANJI CHAIN \u00D74",1100, SkillIcon::Manji,     SkillTier::Ultimate, t + 0.55f },
        };
    } else if (t < 2.75f) {
        float st = t - 1.35f;
        s.state          = ChainState::Active;
        s.visibility     = 1.0f;
        s.stateTimer     = t;
        s.ribbonGlintAge = std::clamp(st / 0.45f, 0.0f, 1.0f);
        s.displayScore   = static_cast<int64_t>(25400.0f + st * 8400.0f);
        s.rawScore       = s.displayScore;
        s.multiplier     = 5.0f;
        s.multProgress   = 0.88f;
        s.multPulse      = (st < 0.30f) ? (1.0f - st / 0.30f) : 0.0f;
        s.ringWave       = (st < 0.45f) ? (st / 0.45f) : 0.0f;
        s.graceFraction  = 0.78f;
        s.isDriftingNow  = true;
        s.isDeepAngle    = true;
        s.slipAngleDeg   = 62.0f + std::sin(st * 6.0f) * 2.5f;
        s.driftDir       = -1;
        s.chainMeters    = 330.0 + st * 150.0;
        s.manjiLinks     = 5;
        s.skills = {
            { L"SPLIT THE GAP", 1250, SkillIcon::SplitGap,      SkillTier::Ultimate, st },
            { L"REVERSE ENTRY", 1300, SkillIcon::BackwardEntry, SkillTier::Ultimate, st + 0.50f },
            { L"KISS THE WALL",  950, SkillIcon::DriftTap,      SkillTier::Ultimate, st + 1.15f },
        };
    } else if (t < 4.30f) {
        float bt = t - 2.75f;
        s.state         = ChainState::Banked;
        s.stateTimer    = bt;
        s.visibility    = (bt < 1.25f) ? 1.0f : std::max(0.0f, 1.0f - (bt - 1.25f) / 0.30f);
        s.bankedRaw     = 36930;
        s.finalTotal    = 184650;
        s.multiplier    = 5.0f;
        s.chainMeters   = 542.0;
        s.chainMaxAngle = 64.0f;
        s.isNewPB       = true;
    } else {
        float br = t - 4.30f;
        s.state      = ChainState::Broken;
        s.stateTimer = br;
        s.shakeTimer = std::max(0.0f, 0.32f - br);
        float fadeIn  = std::min(1.0f, br / 0.16f);
        float fadeOut = (br < 1.25f) ? 1.0f : std::max(0.0f, 1.0f - (br - 1.25f) / 0.35f);
        s.visibility  = fadeIn * fadeOut;
        s.rawScore   = 36930;
        s.multiplier = 5.0f;
        s.finalTotal = 184650;
    }
    return s;
}

void HandleInteractiveHubInput(float uiDt, bool allowOpen) {
    if (g_hubUi.resetArmTimer > 0.0f) {
        g_hubUi.resetArmTimer = std::max(0.0f, g_hubUi.resetArmTimer - uiDt);
        if (g_hubUi.resetArmTimer == 0.0f) g_hubDirty = true;
    }
    if (g_hubUi.statusFlashT > 0.0f) {
        g_hubUi.statusFlashT = std::max(0.0f, g_hubUi.statusFlashT - uiDt);
        if (g_hubUi.statusFlashT == 0.0f) g_hubDirty = true;
    }

    if (!allowOpen) {
        if (g_hubOpen) {
            SetHubOpenState(false);
        }
        return;
    }

    // F2 toggles interactive Drift Hub
    if (IsKeyJustPressed(g_cfg.toggleStatsVk, g_prevHubKey)) {
        SetHubOpenState(!g_hubOpen);
        if (g_cfg.soundEnabled && g_hubOpen) {
            g_audio.Play(AudioCue::SkillPop, 0, g_cfg.soundVolume * 0.65f);
        }
    }

    if (!g_hubOpen) return;

    // Keep camera/attack controls cleanly locked while interacting with Hub (secondary layer on top of HubInputGuard!)
    g_vh.DisableControlAction(0, 1,   true); // LOOK_LR
    g_vh.DisableControlAction(0, 2,   true); // LOOK_UD
    g_vh.DisableControlAction(0, 24,  true); // ATTACK (LMB)
    g_vh.DisableControlAction(0, 25,  true); // AIM (RMB)
    g_vh.DisableControlAction(0, 68,  true); // VEH_AIM
    g_vh.DisableControlAction(0, 69,  true); // VEH_ATTACK
    g_vh.DisableControlAction(0, 106, true); // VEH_MOUSE_CONTROL_OVERRIDE

    // ESC closes Hub cleanly
    if (IsKeyJustPressed(VK_ESCAPE, g_prevEscKey)) {
        SetHubOpenState(false);
        return;
    }

    // Keys 1-4 switch Hub tabs instantly
    const HubTab kNumTabs[4] = { HubTab::Overview, HubTab::Tricks, HubTab::Ranks, HubTab::Settings };
    for (int i = 0; i < 4; ++i) {
        if (IsKeyJustPressed('1' + i, g_prevTabKeys[i])) {
            if (g_hubUi.tab != kNumTabs[i]) {
                g_hubUi.tab = kNumTabs[i];
                g_hubDirty  = true;
                if (g_cfg.soundEnabled) g_audio.Play(AudioCue::SkillPop, 0, g_cfg.soundVolume * 0.55f);
            }
        }
    }

    // Mouse cursor tracking & click hit-testing via unblocked OS cursor!
    HWND hwnd = ResolveGameWindow();
    POINT pt{};
    if (hwnd && HubInputGuard::RealGetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
        float cx = -100.0f, cy = -100.0f;
        if (g_hubCanvas.MapClientToCanvas(static_cast<float>(pt.x), static_cast<float>(pt.y), cx, cy)) {
            if (std::abs(cx - g_hubUi.mouseX) >= 1.0f || std::abs(cy - g_hubUi.mouseY) >= 1.0f) {
                g_hubUi.mouseX     = cx;
                g_hubUi.mouseY     = cy;
                g_hubUi.showCursor = true;
                g_hubDirty         = true;
            }

            HubBtnId hit = HubBtnId::None;
            {
                std::lock_guard<std::mutex> hlk(g_renderBox.hitsMtx);
                for (const auto& r : g_renderBox.hubHits) {
                    if (r.Contains(cx, cy)) { hit = r.id; break; }
                }
            }
            if (hit != g_hubUi.hovered) {
                g_hubUi.hovered = hit;
                g_hubDirty      = true;
            }

            bool lmbClick = IsKeyJustPressed(VK_LBUTTON, g_prevLmbDown);
            if (lmbClick) {
                if (hit != HubBtnId::None) {
                    auto act = DispatchHubClick(hit, g_hubUi, g_cfg, g_records);
                    if (act.uiDirty) g_hubDirty = true;
                    if (act.configChanged) {
                        g_cachedModel = 0;
                        if (g_cfg.soundEnabled) g_audio.Init();
                        g_fileWriter.Enqueue(g_tomlPath, g_cfg.SerializeToml());
                    }
                    if (act.recordsChanged) {
                        g_fileWriter.Enqueue(g_recordsPath, g_records.Serialize());
                        g_lastSavedMeters = g_records.totalDriftMeters;
                    }
                    if (act.hudToggleChanged && !g_hubUi.hudEnabled) {
                        SubmitHudRender(HudSnapshot{}, false);
                    }
                    if (act.testSound && g_cfg.soundEnabled) {
                        g_audio.Init();
                        g_audio.Play(AudioCue::BankSuccess, 6, g_cfg.soundVolume);
                    } else if (!act.testSound && g_cfg.soundEnabled) {
                        g_audio.Play(AudioCue::SkillPop, 0, g_cfg.soundVolume * 0.55f);
                    }
                    if (act.demoRequested) {
                        g_demoTimer    = 0.001f;
                        g_demoCueStage = 0;
                        if (g_cfg.soundEnabled) g_audio.Play(AudioCue::ProSkillPop, 2, g_cfg.soundVolume);
                    }
                    if (act.closeRequested) {
                        SetHubOpenState(false);
                    }
                } else if (cx < 20.0f || cx > 920.0f || cy < 14.0f || cy > 566.0f) {
                    // Clicking outside the card closes the Hub naturally
                    SetHubOpenState(false);
                }
            }
        }
    }
}

void ScriptMain() {
    LARGE_INTEGER freq{};
    QueryPerformanceFrequency(&freq);
    g_qpcFreq = (freq.QuadPart > 0) ? static_cast<uint64_t>(freq.QuadPart) : 1000000ULL;

    g_vh.ProbeOptionalNatives(g_log);
    g_fileWriter.Start();
    StartRenderWorker();

    if (g_cfg.soundEnabled) {
        bool audioOk = g_audio.Init();
        g_log.Printf("script: ProceduralAudio v1.0 init=%d", (int)audioOk);
    }

    g_hubUi.hudEnabled = g_cfg.enabled;
    g_lastSavedMeters  = g_records.totalDriftMeters;
    int overlayRetryCounter = 0;
    int debugLogCounter     = 0;
    bool wasHudVisible      = false;

    while (!g_stopRequested.load(std::memory_order_acquire)) {
        const float rawDt = ComputeRawDeltaTime();
        const float uiDt  = std::clamp(rawDt, 0.001f, 0.085f);

        if (!ViseCanvasOverlay::IsAttached() && (++overlayRetryCounter >= 30)) {
            overlayRetryCounter = 0;
            ViseCanvasOverlay::TryAttach(g_hudCanvas, g_hubCanvas, g_log);
        }

        const bool inView  = g_vh.IsGameInView();
        const bool inCutsc = g_vh.IsCutscenePlaying() || !g_vh.IsScreenFadedIn();

        // Optional legacy/custom hotkeys if user explicitly configured them in .toml
        if (inView && !g_hubOpen) {
            if (g_cfg.toggleHudVk > 0 && IsKeyJustPressed(g_cfg.toggleHudVk, g_prevToggleKey)) {
                g_hubUi.hudEnabled = !g_hubUi.hudEnabled;
                g_cfg.enabled      = g_hubUi.hudEnabled;
                if (!g_hubUi.hudEnabled) SubmitHudRender(HudSnapshot{}, false);
                g_hubDirty = true;
            }
            if (g_cfg.reloadConfigVk > 0 && IsKeyJustPressed(g_cfg.reloadConfigVk, g_prevReloadKey)) {
                g_cfg.LoadFrom(g_tomlPath);
                g_log.SetEnabled(g_cfg.debugLog);
                g_hubUi.hudEnabled = g_cfg.enabled;
                g_cachedModel = 0;
                g_hubDirty    = true;
                if (g_cfg.soundEnabled) g_audio.Init();
            }
        }

        // 1. Interactive F2 Hub Input + Smooth Fade Submission
        HandleInteractiveHubInput(uiDt, inView && !inCutsc);

        const float targetHubVis = (inView && !inCutsc && g_hubOpen) ? 1.0f : 0.0f;
        const float prevHubVis   = g_hubVis;
        g_hubVis += (targetHubVis - g_hubVis) * std::min(1.0f, uiDt * 13.0f);
        if (std::abs(targetHubVis - g_hubVis) < 0.002f) g_hubVis = targetHubVis;

        const bool hubAnimating = (std::abs(g_hubVis - prevHubVis) > 0.0005f);
        if (g_hubVis <= 0.002f) {
            if (prevHubVis > 0.002f) SubmitHubRender(false);
        } else if (hubAnimating || g_hubDirty) {
            g_hubDirty = false;
            SubmitHubRender(true);
        }

        // 2. Active Drift Physics & Background HUD Submission
        if (g_hubUi.hudEnabled && inView) {
            if (g_demoTimer > 0.0f) {
                g_demoTimer += uiDt;
                if (g_demoCueStage < 1 && g_demoTimer >= 1.35f) {
                    g_demoCueStage = 1;
                    if (g_cfg.soundEnabled) g_audio.Play(AudioCue::MultUp, 8, g_cfg.soundVolume);
                } else if (g_demoCueStage < 2 && g_demoTimer >= 2.75f) {
                    g_demoCueStage = 2;
                    if (g_cfg.soundEnabled) g_audio.Play(AudioCue::NewPersonalBest, 8, g_cfg.soundVolume);
                } else if (g_demoCueStage < 3 && g_demoTimer >= 4.30f) {
                    g_demoCueStage = 3;
                    if (g_cfg.soundEnabled) g_audio.Play(AudioCue::ChainBroken, 0, g_cfg.soundVolume);
                }
                if (g_demoTimer >= 5.85f) {
                    g_demoTimer = 0.0f;
                    SubmitHudRender(HudSnapshot{}, false);
                    wasHudVisible = false;
                } else {
                    HudSnapshot demo = BuildDemoSnapshot(g_demoTimer);
                    SubmitHudRender(demo, true);
                    wasHudVisible = true;
                }
            } else {
                VehicleTelemetry tel = SampleTelemetry(wasHudVisible);
                auto ev = g_engine.Update(rawDt, tel, g_cfg, g_records);

                if (g_cfg.soundEnabled && ev.cue != AudioCue::None) {
                    g_audio.Play(ev.cue, ev.multStep, g_cfg.soundVolume);
                }
                if (ev.bankedCash > 0 && g_cfg.cashRewardEnabled) {
                    g_vh.AddCash(ev.bankedCash);
                }

                // Async background save — ZERO disk latency on GTA VI's main thread!
                bool distThreshold = (g_records.totalDriftMeters - g_lastSavedMeters >= 60.0);
                if (ev.recordsDirty || distThreshold) {
                    g_fileWriter.Enqueue(g_recordsPath, g_records.Serialize());
                    g_lastSavedMeters = g_records.totalDriftMeters;
                    if (g_hubOpen) g_hubDirty = true;
                }

                HudSnapshot snap = g_engine.BuildSnapshot(g_cfg, g_records);
                bool nowVis = (snap.visibility > 0.002f && snap.state != ChainState::Idle);
                if (nowVis) {
                    SubmitHudRender(snap, true);
                    wasHudVisible = true;
                } else if (wasHudVisible) {
                    SubmitHudRender(snap, false);
                    wasHudVisible = false;
                }

                if (g_cfg.debugLog && tel.validGroundDriver && (++debugLogCounter >= 45)) {
                    debugLogCounter = 0;
                    g_log.Printf("tel: spd=%.1f ang=%.1f col=%d state=%d pts=%lld x%.1f",
                        tel.speedKmh, tel.slipAngleAbs, (int)tel.collided,
                        (int)snap.state, static_cast<long long>(snap.rawScore), snap.multiplier);
                }
            }
        } else if (wasHudVisible) {
            SubmitHudRender(HudSnapshot{}, false);
            wasHudVisible = false;
        }

        g_vh.Wait(0);
    }

    HubInputGuard::Uninstall();
    ViseCanvasOverlay::Shutdown();
    StopRenderWorker(false);
    g_fileWriter.Stop(false);
    g_audio.Shutdown();
}

DWORD WINAPI LoaderThreadProc(LPVOID) {
    g_modDir      = GetModuleDirectory(g_selfMod);
    g_tomlPath    = g_modDir + L"\\horizon_drift.toml";
    g_logPath     = g_modDir + L"\\horizon_drift.log";
    g_recordsPath = g_modDir + L"\\horizon_drift_records.ini";

    g_cfg.LoadFrom(g_tomlPath);
    g_log.Open(g_logPath, g_cfg.debugLog);
    g_log.Printf("Horizon Drift v1.0 starting (enabled=%d, theme=%d, hubVk=0x%X)",
        (int)g_cfg.enabled, (int)g_cfg.theme, g_cfg.toggleStatsVk);

    g_records.Load(g_recordsPath);

    while (!g_stopRequested.load(std::memory_order_acquire)) {
        if (!ViseCanvasOverlay::IsAttached()) {
            ViseCanvasOverlay::TryAttach(g_hudCanvas, g_hubCanvas, g_log);
        }

        if (g_vh.TryBind(g_log)) {
            HubInputGuard::Install(g_selfMod, g_log);
            g_vh.RegisterScript(g_selfMod, &ScriptMain);
            g_scriptRegistered.store(true, std::memory_order_release);
            g_log.Printf("loader: scriptRegister completed (vise_overlay=%d)",
                (int)ViseCanvasOverlay::IsAttached());
            return 0;
        }
        Sleep(150);
    }
    return 0;
}

} // namespace

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID lpvReserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_selfMod = hModule;
        DisableThreadLibraryCalls(hModule);
        g_loaderThread = CreateThread(nullptr, 0, LoaderThreadProc, nullptr, 0, nullptr);
    } else if (reason == DLL_PROCESS_DETACH) {
        g_stopRequested.store(true, std::memory_order_release);
        if (lpvReserved == nullptr) {
            if (g_loaderThread) {
                WaitForSingleObject(g_loaderThread, 1500);
                CloseHandle(g_loaderThread);
                g_loaderThread = nullptr;
            }
            HubInputGuard::Uninstall();
            ViseCanvasOverlay::Shutdown();
            if (g_scriptRegistered.load(std::memory_order_acquire)) {
                g_vh.UnregisterScript(g_selfMod);
            }
            StopRenderWorker(false);
            g_fileWriter.Stop(false);
            g_audio.Shutdown();
        } else {
            HubInputGuard::SetCaptured(false);
            if (g_loaderThread) {
                CloseHandle(g_loaderThread);
                g_loaderThread = nullptr;
            }
            StopRenderWorker(true);
            g_fileWriter.Stop(true);
        }
        g_log.Close();
    }
    return TRUE;
}
