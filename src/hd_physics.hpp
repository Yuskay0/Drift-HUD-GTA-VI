#pragma once

#include <cstdint>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>
#include "hd_common.hpp"
#include "hd_vicehook.hpp"

namespace hdrift {

// ============================================================================
// Skill Definitions & HUD Visual Model (v4.0 — 35+ Pro Drift & Street Tricks!)
// ============================================================================
enum class SkillIcon : int {
    Drift = 0,
    EDrift,
    Feint,
    Transition,
    Manji,
    ChokuDori,
    FigureEight,
    BackwardEntry,
    DeepAngle,
    HighSpeed,
    DriftTap,
    NearMiss,
    DriftPass,
    SplitGap,
    DoorToDoor,
    Air,
    Burnout,
    Donut,
    Spin360,
    JTurn,
    TwoWheels,
    NitroDrift,
    CrownPB
};

enum class SkillTier : int {
    Base     = 0,
    Great    = 1,
    Awesome  = 2,
    Ultimate = 3
};

struct SkillBadge {
    std::wstring label;
    int64_t      points = 0;
    SkillIcon    icon   = SkillIcon::Drift;
    SkillTier    tier   = SkillTier::Base;
    float        age    = 0.0f;
};

enum class ChainState : int {
    Idle = 0,
    Active,
    Banked,
    Broken
};

enum class AudioCue : int {
    None = 0,
    SkillPop,
    ProSkillPop,
    MultUp,
    BankSuccess,
    NewPersonalBest,
    ChainBroken
};

struct HudSnapshot {
    ChainState state = ChainState::Idle;

    float visibility      = 0.0f;
    float stateTimer      = 0.0f;
    float shakeTimer      = 0.0f;
    float ribbonGlintAge  = 1.0f;

    int64_t displayScore  = 0;
    int64_t rawScore      = 0;
    int64_t bankedRaw     = 0;
    float   multiplier    = 1.0f;
    float   maxMult       = 5.0f;
    float   multProgress  = 0.0f;
    float   multPulse     = 0.0f;
    float   ringWave      = 0.0f;
    float   scorePulse    = 0.0f;

    float  graceFraction  = 1.0f;
    bool   isDriftingNow  = false;
    bool   isDeepAngle    = false;
    bool   isHighSpeed    = false;
    float  slipAngleDeg   = 0.0f;
    int    driftDir       = 0;
    double chainMeters    = 0.0;
    float  chainMaxAngle  = 0.0f;
    int    manjiLinks     = 0;
    int    livePtsPerSec  = 0;

    int64_t finalTotal    = 0;
    bool    isNewPB       = false;
    int64_t personalBest  = 0;
    int64_t cashAwarded   = 0;

    std::vector<SkillBadge> skills;

    HudTheme theme        = HudTheme::FH6Gold;
    bool     showAngle    = true;
    bool     showGrade    = true;
    bool     showDistance = true;
    bool     showPbBadge  = true;
    float    masterAlpha  = 1.0f;
};

struct VehicleTelemetry {
    bool         validGroundDriver = false;
    EntityHandle veh{};
    float        speedMps          = 0.0f;
    float        speedKmh          = 0.0f;
    Vec3f        velWorld{};
    float        vForward          = 0.0f;
    float        vRight            = 0.0f;
    float        slipAngleSigned   = 0.0f;
    float        slipAngleAbs      = 0.0f;
    float        yawRateDegPerSec  = 0.0f;
    float        steerRad          = 0.0f;
    bool         handbrake         = false;
    bool         burnout           = false;
    bool         nitrous           = false;
    bool         inAir             = false;
    bool         onAllWheels       = true;
    bool         inWater           = false;
    bool         upsideDown        = false;
    bool         collided          = false;
    float        heightAboveGround = 0.0f;
    float        bodyHealth        = 1.0f;
    float        engineHealth      = 1.0f;
    Vec3f        pos{};

    // Dual-side lateral traffic sensors (enables true simultaneous SPLIT THE GAP!)
    EntityHandle closestTraffic{};
    float        closestTrafficDist     = 999.0f;
    bool         closestTrafficOncoming = false;
    EntityHandle closestLeftVeh{};
    float        closestLeftDist        = 999.0f;
    EntityHandle closestRightVeh{};
    float        closestRightDist       = 999.0f;
};

// ============================================================================
// Pro Drift & Skill Chain Physics Engine (v4.0 — 35+ Authentic Tricks!)
// ============================================================================
class DriftPhysicsEngine {
public:
    struct FrameEvents {
        AudioCue cue          = AudioCue::None;
        int      multStep     = 0;
        int64_t  bankedCash   = 0;
        bool     recordsDirty = false;
    };

    void ResetAll() {
        state_ = ChainState::Idle;
        visibility_ = 0.0f;
        stateTimer_ = 0.0f;
        shakeTimer_ = 0.0f;
        burnLockoutTimer_ = 0.0f;
        ribbonGlintAge_ = 1.0f;
        rawScoreF_ = 0.0;
        displayScoreF_ = 0.0;
        bankedRaw_ = 0;
        multiplier_ = 1.0f;
        multEnergy_ = 0.0f;
        multPulse_ = 0.0f;
        ringWave_ = 0.0f;
        scorePulse_ = 0.0f;
        graceLeft_ = 0.0f;
        chainMeters_ = 0.0;
        chainMaxAngle_ = 0.0f;
        chainAge_ = 0.0f;
        chainCleanDriftTime_ = 0.0f;
        chainHadCollision_ = false;
        zeroToHeroDone_ = false;
        untouchableDone_ = false;
        livePtsPerSec_ = 0.0f;
        skills_.clear();
        histCount_ = 0;
        ResetSlideTrackers();
    }

    void HandleDrivingInterrupted(const Config& cfg, DriftRecords& rec, FrameEvents& ev) {
        if (state_ == ChainState::Active && rawScoreF_ >= 100.0) {
            CompleteBank(cfg, rec, ev);
        } else if (state_ == ChainState::Active) {
            state_ = ChainState::Idle;
            skills_.clear();
        }
        hasPrevVeh_ = false;
        histCount_ = 0;
        ResetSlideTrackers();
    }

    FrameEvents Update(float rawDt, const VehicleTelemetry& tel, const Config& cfg, DriftRecords& rec) {
        FrameEvents ev{};

        const bool frameHitched = (rawDt > 0.25f);
        const float dt = std::clamp(rawDt, 0.001f, 0.085f);
        clockSec_ += dt;

        multPulse_      = std::max(0.0f, multPulse_ - dt * 3.4f);
        scorePulse_     = std::max(0.0f, scorePulse_ - dt * 4.2f);
        shakeTimer_     = std::max(0.0f, shakeTimer_ - dt);
        ribbonGlintAge_ = std::min(1.0f, ribbonGlintAge_ + dt * 2.8f);
        if (ringWave_ > 0.0f) {
            ringWave_ += dt * 2.4f;
            if (ringWave_ >= 1.0f) ringWave_ = 0.0f;
        }
        for (auto& s : skills_) s.age += dt;

        if (!tel.validGroundDriver) {
            HandleDrivingInterrupted(cfg, rec, ev);
            TickOutcomeStates(dt);
            return ev;
        }

        bool teleported = hasPrevVeh_ && (tel.pos.DistTo(prevPos_) > 18.0f);
        if (!hasPrevVeh_ || tel.veh != prevVeh_ || teleported) {
            hasPrevVeh_       = true;
            prevVeh_          = tel.veh;
            prevPos_          = tel.pos;
            smoothAngleAbs_   = tel.slipAngleAbs;
            smoothAngleSign_  = tel.slipAngleSigned;
            smoothSpeedKmh_   = tel.speedKmh;
            impactDebounce_   = 0.50f;
            histCount_        = 0;
            PushHistory(tel);
            ResetSlideTrackers();
            TickOutcomeStates(dt);
            return ev;
        }

        const float frameDistM = tel.pos.DistTo(prevPos_);
        prevPos_ = tel.pos;

        const float alphaA = 1.0f - std::exp(-dt * 19.0f);
        smoothAngleAbs_  += (tel.slipAngleAbs - smoothAngleAbs_) * alphaA;
        smoothAngleSign_ += (tel.slipAngleSigned - smoothAngleSign_) * alphaA;
        smoothSpeedKmh_  += (tel.speedKmh - smoothSpeedKmh_) * alphaA;

        // Tick outcome/burn animations first so burn lockout & smooth fade-out always advance
        if (burnLockoutTimer_ > 0.0f) {
            burnLockoutTimer_ = std::max(0.0f, burnLockoutTimer_ - dt);
        }

        // Do not abruptly interrupt a burning chain with a new counter from crash rebound / bounce!
        // Wait until the burn flame finishes its core pass & starts fading out cleanly.
        if (state_ == ChainState::Broken && (burnLockoutTimer_ > 0.0f || visibility_ > 0.08f)) {
            PushHistory(tel);
            TickOutcomeStates(dt);
            return ev;
        }

        // Tick cooldowns
        driftTapCooldown_     = std::max(0.0f, driftTapCooldown_ - dt);
        nearMissDebounce_     = std::max(0.0f, nearMissDebounce_ - dt);
        splitGapCooldown_     = std::max(0.0f, splitGapCooldown_ - dt);
        transitionCooldown_   = std::max(0.0f, transitionCooldown_ - dt);
        burnoutCooldown_      = std::max(0.0f, burnoutCooldown_ - dt);
        spinCooldown_         = std::max(0.0f, spinCooldown_ - dt);
        donutCooldown_        = std::max(0.0f, donutCooldown_ - dt);
        deepAngleCooldown_    = std::max(0.0f, deepAngleCooldown_ - dt);
        extremeAngleCooldown_ = std::max(0.0f, extremeAngleCooldown_ - dt);
        highSpeedCooldown_    = std::max(0.0f, highSpeedCooldown_ - dt);
        hyperDriftCooldown_   = std::max(0.0f, hyperDriftCooldown_ - dt);
        counterSteerCooldown_ = std::max(0.0f, counterSteerCooldown_ - dt);
        nitroCooldown_        = std::max(0.0f, nitroCooldown_ - dt);
        backwardCooldown_     = std::max(0.0f, backwardCooldown_ - dt);
        chokuCooldown_        = std::max(0.0f, chokuCooldown_ - dt);
        feintCooldown_        = std::max(0.0f, feintCooldown_ - dt);
        brakeDriftCooldown_   = std::max(0.0f, brakeDriftCooldown_ - dt);
        powerOverCooldown_    = std::max(0.0f, powerOverCooldown_ - dt);
        clutchKickCooldown_   = std::max(0.0f, clutchKickCooldown_ - dt);
        figure8Cooldown_      = std::max(0.0f, figure8Cooldown_ - dt);
        drift180Cooldown_     = std::max(0.0f, drift180Cooldown_ - dt);
        doorToDoorCooldown_   = std::max(0.0f, doorToDoorCooldown_ - dt);
        threadNeedleCooldown_ = std::max(0.0f, threadNeedleCooldown_ - dt);
        jTurnCooldown_        = std::max(0.0f, jTurnCooldown_ - dt);
        twoWheelsCooldown_    = std::max(0.0f, twoWheelsCooldown_ - dt);
        impactDebounce_       = std::max(0.0f, impactDebounce_ - dt);
        recentLandingTimer_   = std::max(0.0f, recentLandingTimer_ - dt);
        recentDonutTimer_     = std::max(0.0f, recentDonutTimer_ - dt);
        recentSpinTimer_      = std::max(0.0f, recentSpinTimer_ - dt);
        recentPassTimer_      = std::max(0.0f, recentPassTimer_ - dt);
        if (recentPassTimer_ <= 0.0f) {
            recentPassCount_ = 0;
            recentVeh0_ = {};
            recentVeh1_ = {};
        }

        // --------------------------------------------------------------------
        // 1. Rolling-Window High-FPS Impact & Crash Burn Detector
        // --------------------------------------------------------------------
        float winMaxSpd170   = tel.speedKmh;
        float winMaxVelImp   = 0.0f;
        float winHealthDrop  = 0.0f;
        bool  recentCollided = tel.collided;
        float spd500Ago      = tel.speedKmh;
        float angle350Ago    = smoothAngleAbs_;

        for (int i = 0; i < histCount_; ++i) {
            const auto& h = hist_[i];
            float age = clockSec_ - h.timeSec;
            if (age < 0.0f) continue;

            if (age <= 0.175f) {
                if (h.speedKmh > winMaxSpd170) winMaxSpd170 = h.speedKmh;
                if (age <= 0.145f && h.collided) recentCollided = true;
                float dvx = tel.velWorld.x - h.velWorld.x;
                float dvy = tel.velWorld.y - h.velWorld.y;
                float dvz = tel.velWorld.z - h.velWorld.z;
                float dv  = std::sqrt(dvx * dvx + dvy * dvy + dvz * dvz);
                if (dv > winMaxVelImp) winMaxVelImp = dv;
            }
            if (age <= 0.265f) {
                float bScale = (h.bodyHealth > 2.0f) ? 1000.0f : 1.0f;
                float eScale = (h.engineHealth > 2.0f) ? 1000.0f : 1.0f;
                float bDrop  = std::max(0.0f, h.bodyHealth - tel.bodyHealth) / bScale;
                float eDrop  = std::max(0.0f, h.engineHealth - tel.engineHealth) / eScale;
                winHealthDrop = std::max(winHealthDrop, std::max(bDrop, eDrop));
            }
            if (age >= 0.35f && age <= 0.60f) spd500Ago   = h.speedKmh;
            if (age >= 0.22f && age <= 0.42f) angle350Ago = h.angleAbs;
        }
        const float winSpeedDrop = std::max(0.0f, winMaxSpd170 - tel.speedKmh);
        PushHistory(tel);

        if (tel.collided) chainHadCollision_ = true;

        if (state_ == ChainState::Active) {
            chainAge_ += dt;
            if (tel.inWater || tel.upsideDown) {
                TriggerBreak(rec, ev);
                TickOutcomeStates(dt);
                return ev;
            }

            if (impactDebounce_ <= 0.0f && !frameHitched) {
                const float sens = cfg.crashSensitivity;
                const bool hardConfirmedCrash =
                    recentCollided && (
                        (winSpeedDrop  >= 21.0f / sens) ||
                        (winMaxVelImp  >= 7.2f  / sens) ||
                        (winHealthDrop >= 0.015f / sens) ||
                        (winMaxSpd170  >= 28.0f && tel.speedKmh < 10.5f)
                    );
                const bool hardUnflaggedSlam =
                    (winMaxVelImp  >= 12.2f / sens) ||
                    (winHealthDrop >= 0.042f / sens) ||
                    (winMaxSpd170  >= 48.0f && tel.speedKmh < 12.0f && winSpeedDrop >= 35.0f / sens);

                if (cfg.crashBreakEnabled && (hardConfirmedCrash || hardUnflaggedSlam)) {
                    impactDebounce_ = 0.55f;
                    TriggerBreak(rec, ev);
                    TickOutcomeStates(dt);
                    return ev;
                }

                if (tel.collided &&
                    isDriftingNow_ &&
                    driftTapCooldown_ <= 0.0f &&
                    tel.speedKmh >= cfg.minSpeedKmh &&
                    smoothAngleAbs_ >= 16.0f &&
                    winSpeedDrop < 15.0f &&
                    winMaxVelImp < 5.8f &&
                    winHealthDrop < 0.011f) {
                    driftTapCooldown_ = 2.4f;
                    impactDebounce_   = 0.26f;
                    rec.wallTaps++;
                    ev.recordsDirty = true;
                    if (smoothAngleAbs_ >= 40.0f && smoothSpeedKmh_ >= 55.0f) {
                        AwardSkill(L"KISS THE WALL", 950, SkillIcon::DriftTap, SkillTier::Ultimate, cfg, ev, true);
                    } else {
                        AwardSkill(L"WALL TAP", 550, SkillIcon::DriftTap, SkillTier::Awesome, cfg, ev, true);
                    }
                    shakeTimer_ = 0.14f;
                }
            }
        }

        // --------------------------------------------------------------------
        // 2. Pre-Slide Trackers: Feint, Reverse Entry, J-Turn, 360/720, Donut, Two Wheels
        // --------------------------------------------------------------------
        const bool movingForward = (tel.vForward >= 1.6f);
        const bool grounded      = (!tel.inAir && !tel.inWater && !tel.upsideDown &&
                                    (tel.onAllWheels || tel.heightAboveGround < 0.85f));
        const bool angleInWindow = (smoothAngleAbs_ >= cfg.minAngleDeg && smoothAngleAbs_ <= cfg.maxAngleDeg);
        const bool speedOk       = (smoothSpeedKmh_ >= cfg.minSpeedKmh);
        const bool rawDriftCond  = grounded && movingForward && speedOk && angleInWindow && !tel.burnout;

        if (grounded && movingForward && smoothSpeedKmh_ >= 44.0f && smoothAngleAbs_ < 15.0f) {
            if (std::abs(tel.yawRateDegPerSec) >= 26.0f) {
                feintPreDir_   = (tel.yawRateDegPerSec > 0.0f) ? 1 : -1;
                feintPreTimer_ = 0.72f;
            } else {
                feintPreTimer_ = std::max(0.0f, feintPreTimer_ - dt);
            }
        } else {
            feintPreTimer_ = std::max(0.0f, feintPreTimer_ - dt);
        }

        if (grounded && movingForward && smoothSpeedKmh_ >= 42.0f && smoothAngleAbs_ < 68.0f) {
            recentForwardEntrySpeed_ = smoothSpeedKmh_;
            recentForwardEntryTimer_ = 1.6f;
        } else {
            recentForwardEntryTimer_ = std::max(0.0f, recentForwardEntryTimer_ - dt);
        }

        // REVERSE ENTRY
        if (grounded && !backwardArmed_ && backwardCooldown_ <= 0.0f &&
            recentForwardEntryTimer_ > 0.0f && recentForwardEntrySpeed_ >= 42.0f &&
            smoothSpeedKmh_ >= 28.0f && smoothAngleAbs_ >= 84.0f && smoothAngleAbs_ <= 148.0f) {
            backwardArmed_     = true;
            backwardTimer_     = 0.0f;
            backwardPeakAngle_ = smoothAngleAbs_;
            if (state_ == ChainState::Active) graceLeft_ = std::max(graceLeft_, 2.0f);
        } else if (backwardArmed_) {
            backwardTimer_ += dt;
            backwardPeakAngle_ = std::max(backwardPeakAngle_, smoothAngleAbs_);
            if (state_ == ChainState::Active) graceLeft_ = std::max(graceLeft_, 1.5f);
            if (backwardTimer_ > 2.4f || !grounded || smoothSpeedKmh_ < 15.0f || tel.collided) {
                backwardArmed_ = false;
            } else if (movingForward && smoothAngleAbs_ >= 16.0f && smoothAngleAbs_ <= 74.0f &&
                       backwardPeakAngle_ >= 88.0f && smoothSpeedKmh_ >= 24.0f) {
                backwardArmed_    = false;
                backwardCooldown_ = 5.5f;
                EnsureChainActive(cfg);
                rec.backwardEntries++;
                if (backwardPeakAngle_ > rec.maxAngleDeg) rec.maxAngleDeg = std::min(145.0f, backwardPeakAngle_);
                ev.recordsDirty = true;
                AwardSkill(L"REVERSE ENTRY", 1300, SkillIcon::BackwardEntry, SkillTier::Ultimate, cfg, ev, true);
            }
        }

        // J-TURN
        if (cfg.enableExtraSkills && grounded && jTurnCooldown_ <= 0.0f) {
            if (!jTurnArmed_ && tel.vForward <= -5.2f && smoothSpeedKmh_ >= 20.0f) {
                jTurnArmed_    = true;
                jTurnTimer_    = 0.0f;
                jTurnYawAccum_ = 0.0f;
            } else if (jTurnArmed_) {
                jTurnTimer_    += dt;
                jTurnYawAccum_ += std::abs(tel.yawRateDegPerSec) * dt;
                if (jTurnTimer_ > 2.6f || !grounded || tel.collided) {
                    jTurnArmed_ = false;
                } else if (tel.vForward >= 3.8f && jTurnYawAccum_ >= 140.0f && smoothAngleAbs_ <= 55.0f) {
                    jTurnArmed_    = false;
                    jTurnCooldown_ = 5.5f;
                    EnsureChainActive(cfg);
                    rec.jTurns++;
                    ev.recordsDirty = true;
                    AwardSkill(L"J-TURN", 800, SkillIcon::JTurn, SkillTier::Awesome, cfg, ev, true);
                }
            }
        }

        // 360° ENTRY / 360° SPIN / 720° SPIN & DONUT / DOUBLE DONUT
        if (grounded && smoothSpeedKmh_ >= 16.0f && std::abs(tel.yawRateDegPerSec) >= 56.0f) {
            if (spinAccumDeg_ != 0.0f && (spinAccumDeg_ * tel.yawRateDegPerSec < 0.0f)) {
                spinAccumDeg_   = 0.0f;
                spinTimer_      = 0.0f;
                donutDistAccum_ = 0.0;
            }
            spinAccumDeg_   += tel.yawRateDegPerSec * dt;
            spinTimer_      += dt;
            donutDistAccum_ += frameDistM;

            if (spinTimer_ > 4.4f) {
                spinAccumDeg_   = 0.0f;
                spinTimer_      = 0.0f;
                donutDistAccum_ = 0.0;
            }

            if (cfg.enableExtraSkills) {
                if (spinCooldown_ <= 0.0f &&
                    std::abs(spinAccumDeg_) >= 305.0f &&
                    spinTimer_ <= 2.8f &&
                    smoothSpeedKmh_ >= 34.0f &&
                    movingForward && smoothAngleAbs_ <= 52.0f) {
                    spinCooldown_   = 4.2f;
                    spinAccumDeg_   = 0.0f;
                    spinTimer_      = 0.0f;
                    donutDistAccum_ = 0.0;
                    EnsureChainActive(cfg);
                    rec.spins360++;
                    ev.recordsDirty = true;
                    const bool intoDrift = (smoothAngleAbs_ >= 16.0f);
                    if (recentSpinTimer_ > 0.0f) {
                        recentSpinTimer_ = 0.0f;
                        AwardSkill(L"720\u00B0 SPIN", 1600, SkillIcon::Spin360, SkillTier::Ultimate, cfg, ev, true);
                    } else {
                        recentSpinTimer_ = 2.8f;
                        AwardSkill(intoDrift ? L"360\u00B0 ENTRY" : L"360\u00B0 SPIN",
                                   intoDrift ? 1400 : 1000,
                                   SkillIcon::Spin360, SkillTier::Ultimate, cfg, ev, true);
                    }
                } else if (donutCooldown_ <= 0.0f &&
                           std::abs(spinAccumDeg_) >= 335.0f &&
                           smoothSpeedKmh_ >= 16.0f && smoothSpeedKmh_ <= 54.0f &&
                           smoothAngleAbs_ >= 24.0f &&
                           donutDistAccum_ >= 12.0 && donutDistAccum_ <= 75.0) {
                    donutCooldown_  = 3.4f;
                    spinAccumDeg_   = 0.0f;
                    spinTimer_      = 0.0f;
                    donutDistAccum_ = 0.0;
                    EnsureChainActive(cfg);
                    rec.donuts++;
                    ev.recordsDirty = true;
                    if (recentDonutTimer_ > 0.0f) {
                        recentDonutTimer_ = 0.0f;
                        AwardSkill(L"DOUBLE DONUT", 850, SkillIcon::Donut, SkillTier::Awesome, cfg, ev, true);
                    } else {
                        recentDonutTimer_ = 3.8f;
                        AwardSkill(L"DONUT", 450, SkillIcon::Donut, SkillTier::Great, cfg, ev, false);
                    }
                }
            }
        } else {
            spinAccumDeg_ *= std::max(0.0f, 1.0f - dt * 2.8f);
            if (std::abs(spinAccumDeg_) < 12.0f) {
                spinTimer_      = 0.0f;
                donutDistAccum_ = 0.0;
            }
        }

        // TWO WHEELS
        if (cfg.enableExtraSkills && !tel.inAir && !tel.inWater && !tel.upsideDown &&
            !tel.onAllWheels && tel.heightAboveGround < 0.78f && smoothSpeedKmh_ >= 30.0f &&
            twoWheelsCooldown_ <= 0.0f) {
            twoWheelsTimer_ += dt;
            if (twoWheelsTimer_ >= 0.55f) {
                twoWheelsTimer_    = 0.0f;
                twoWheelsCooldown_ = 5.0f;
                EnsureChainActive(cfg);
                rec.twoWheels++;
                ev.recordsDirty = true;
                AwardSkill(L"TWO WHEELS", 650, SkillIcon::TwoWheels, SkillTier::Awesome, cfg, ev, true);
            }
        } else {
            twoWheelsTimer_ = std::max(0.0f, twoWheelsTimer_ - dt * 2.5f);
        }

        // --------------------------------------------------------------------
        // 3. Active Drift Accumulation + Initiation, Flow, Endurance & Precision Tricks
        // --------------------------------------------------------------------
        if (rawDriftCond) {
            slideConfirmTimer_ += dt;
            const float neededConfirm = (state_ == ChainState::Active) ? 0.045f : 0.16f;
            if (slideConfirmTimer_ >= neededConfirm) {
                const bool freshSlideStart = !isDriftingNow_;
                isDriftingNow_ = true;
                EnsureChainActive(cfg);
                graceLeft_ = cfg.graceSeconds;

                if (!chainHadCollision_) {
                    chainCleanDriftTime_ += dt;
                    if (cfg.enableExtraSkills && !untouchableDone_ && chainCleanDriftTime_ >= 15.0f) {
                        untouchableDone_ = true;
                        rec.untouchables++;
                        ev.recordsDirty = true;
                        AwardSkill(L"UNTOUCHABLE", 1100, SkillIcon::CrownPB, SkillTier::Ultimate, cfg, ev, true);
                    }
                }

                // DRIFT LANDING
                if (recentLandingTimer_ > 0.0f && smoothAngleAbs_ >= 18.0f) {
                    recentLandingTimer_ = 0.0f;
                    rec.driftLandings++;
                    ev.recordsDirty = true;
                    AwardSkill(L"DRIFT LANDING", 850, SkillIcon::Air, SkillTier::Ultimate, cfg, ev, true);
                }

                chainMeters_         += frameDistM;
                currentSlideMeters_  += frameDistM;
                rec.totalDriftMeters += frameDistM;
                rec.sessionMeters    += frameDistM;
                if (currentSlideMeters_ > rec.longestDriftMeters) rec.longestDriftMeters = currentSlideMeters_;
                if (smoothAngleAbs_ > chainMaxAngle_) chainMaxAngle_ = smoothAngleAbs_;
                if (smoothAngleAbs_ > rec.maxAngleDeg) rec.maxAngleDeg = smoothAngleAbs_;
                if (smoothSpeedKmh_ > rec.maxDriftSpeedKmh) rec.maxDriftSpeedKmh = smoothSpeedKmh_;

                // LONG SLIDE (180m) & ENDLESS DRIFT (350m) single continuous slide!
                if (cfg.enableExtraSkills) {
                    if (!longSlideDone_ && currentSlideMeters_ >= 180.0) {
                        longSlideDone_ = true;
                        rec.longSlides++;
                        ev.recordsDirty = true;
                        AwardSkill(L"LONG SLIDE", 650, SkillIcon::Drift, SkillTier::Awesome, cfg, ev, true);
                    } else if (!endlessSlideDone_ && currentSlideMeters_ >= 350.0) {
                        endlessSlideDone_ = true;
                        rec.longSlides++;
                        ev.recordsDirty = true;
                        AwardSkill(L"ENDLESS DRIFT", 1200, SkillIcon::Drift, SkillTier::Ultimate, cfg, ev, true);
                    }
                }

                int curDir = (smoothAngleSign_ >= 0.0f) ? 1 : -1;

                // INITIATION STYLES
                if (cfg.enableExtraSkills && freshSlideStart && !initiationAwarded_ && currentSlideDur_ < 0.25f) {
                    if (feintPreTimer_ > 0.0f && feintPreDir_ != 0 && curDir == -feintPreDir_ &&
                        smoothAngleAbs_ >= 20.0f && smoothSpeedKmh_ >= 44.0f && feintCooldown_ <= 0.0f) {
                        initiationAwarded_ = true;
                        feintCooldown_     = 4.5f;
                        feintPreTimer_     = 0.0f;
                        rec.feintEntries++;
                        ev.recordsDirty = true;
                        AwardSkill(L"FEINT ENTRY", 750, SkillIcon::Feint, SkillTier::Awesome, cfg, ev, true);
                    } else if (!tel.handbrake && (spd500Ago - tel.speedKmh) >= 12.0f &&
                               spd500Ago >= 52.0f && smoothAngleAbs_ >= 22.0f && brakeDriftCooldown_ <= 0.0f) {
                        initiationAwarded_  = true;
                        brakeDriftCooldown_ = 5.0f;
                        rec.brakeDrifts++;
                        ev.recordsDirty = true;
                        AwardSkill(L"BRAKE DRIFT", 550, SkillIcon::Drift, SkillTier::Great, cfg, ev, false);
                    } else if (!tel.handbrake && (tel.speedKmh - spd500Ago) >= 8.5f &&
                               smoothSpeedKmh_ >= 32.0f && smoothAngleAbs_ >= 20.0f && powerOverCooldown_ <= 0.0f) {
                        initiationAwarded_ = true;
                        powerOverCooldown_ = 5.0f;
                        rec.powerOvers++;
                        ev.recordsDirty = true;
                        AwardSkill(L"POWER OVER", 500, SkillIcon::Drift, SkillTier::Great, cfg, ev, false);
                    }
                }

                // CLUTCH KICK
                if (cfg.enableExtraSkills && currentSlideDur_ >= 0.55f && !tel.handbrake && !tel.collided &&
                    clutchKickCooldown_ <= 0.0f && (smoothAngleAbs_ - angle350Ago) >= 19.0f &&
                    smoothAngleAbs_ >= 38.0f && smoothSpeedKmh_ >= 38.0f) {
                    clutchKickCooldown_ = 5.5f;
                    rec.clutchKicks++;
                    ev.recordsDirty = true;
                    AwardSkill(L"CLUTCH KICK", 650, SkillIcon::Drift, SkillTier::Awesome, cfg, ev, true);
                }

                // TRANSITION / SNAP TRANSITION / MANJI CHAIN
                if (smoothAngleAbs_ >= 17.0f) {
                    if (lastStrongDir_ != 0 && curDir != lastStrongDir_ &&
                        sinceLastStrongDir_ <= 1.45f && transitionCooldown_ <= 0.0f) {
                        transitionCooldown_ = 1.10f;
                        chainedTransitions_++;
                        rec.transitions++;
                        if (chainedTransitions_ > rec.highestManjiLink) rec.highestManjiLink = chainedTransitions_;
                        ev.recordsDirty = true;

                        if (chainedTransitions_ >= 3) {
                            rec.manjiChains++;
                            wchar_t buf[32];
                            swprintf_s(buf, L"MANJI CHAIN \u00D7%d", chainedTransitions_);
                            int64_t mPts = std::min<int64_t>(1350, 500 + chainedTransitions_ * 150);
                            AwardSkill(buf, mPts, SkillIcon::Manji, SkillTier::Ultimate, cfg, ev, true);
                        } else if (smoothSpeedKmh_ >= 75.0f && std::abs(tel.yawRateDegPerSec) >= 95.0f) {
                            AwardSkill(L"SNAP TRANSITION", 650, SkillIcon::Transition, SkillTier::Awesome, cfg, ev, true);
                        } else if (chainedTransitions_ == 2) {
                            AwardSkill(L"LINKED TRANSITION", 500, SkillIcon::Transition, SkillTier::Awesome, cfg, ev, false);
                        } else {
                            AwardSkill(L"TRANSITION", 350, SkillIcon::Transition, SkillTier::Awesome, cfg, ev, false);
                        }
                    }
                    lastStrongDir_      = curDir;
                    sinceLastStrongDir_ = 0.0f;
                }
                driftDir_ = curDir;

                // 180° DRIFT (Hairpin sweep like FH6 "180°") & FIGURE EIGHT
                if (cfg.enableExtraSkills && smoothAngleAbs_ >= 22.0f) {
                    if (fig8CurDir_ != curDir) {
                        if (std::abs(fig8ArcDeg_) >= 235.0f) {
                            fig8LastCompletedDir_ = fig8CurDir_;
                            fig8LastCompletedAt_  = clockSec_;
                        }
                        fig8CurDir_     = curDir;
                        fig8ArcDeg_     = 0.0f;
                        drift180Fired_  = false;
                    }
                    fig8ArcDeg_ += std::abs(tel.yawRateDegPerSec) * dt;

                    if (!drift180Fired_ && drift180Cooldown_ <= 0.0f &&
                        fig8ArcDeg_ >= 165.0f && smoothSpeedKmh_ >= 30.0f) {
                        drift180Fired_    = true;
                        drift180Cooldown_ = 5.5f;
                        rec.drifts180++;
                        ev.recordsDirty = true;
                        AwardSkill(L"180\u00B0 DRIFT", 700, SkillIcon::Transition, SkillTier::Awesome, cfg, ev, true);
                    }

                    if (figure8Cooldown_ <= 0.0f &&
                        fig8LastCompletedDir_ != 0 &&
                        fig8LastCompletedDir_ == -fig8CurDir_ &&
                        (clockSec_ - fig8LastCompletedAt_) <= 7.0f &&
                        fig8ArcDeg_ >= 235.0f) {
                        figure8Cooldown_      = 8.0f;
                        fig8LastCompletedDir_ = 0;
                        fig8ArcDeg_           = 0.0f;
                        rec.figureEights++;
                        ev.recordsDirty = true;
                        AwardSkill(L"FIGURE EIGHT", 950, SkillIcon::FigureEight, SkillTier::Ultimate, cfg, ev, true);
                    }
                }

                // CHOKU DORI
                if (cfg.enableExtraSkills && smoothAngleAbs_ >= 30.0f && smoothAngleAbs_ <= 68.0f &&
                    smoothSpeedKmh_ >= 64.0f && std::abs(tel.yawRateDegPerSec) <= 16.0f && chokuCooldown_ <= 0.0f) {
                    chokuTimer_ += dt;
                    if (chokuTimer_ >= 1.35f) {
                        chokuTimer_    = 0.0f;
                        chokuCooldown_ = 6.0f;
                        rec.chokuDoris++;
                        ev.recordsDirty = true;
                        AwardSkill(L"CHOKU DORI", 750, SkillIcon::ChokuDori, SkillTier::Awesome, cfg, ev, true);
                    }
                } else {
                    chokuTimer_ = std::max(0.0f, chokuTimer_ - dt * 2.2f);
                }

                currentSlideDur_ += dt;
                if (currentSlideDur_ > rec.longestDriftSec) rec.longestDriftSec = currentSlideDur_;

                // ANGLE & SPEED TIERS
                const bool isExtremeAngle = (smoothAngleAbs_ >= 70.0f && smoothAngleAbs_ <= 84.5f && smoothSpeedKmh_ >= 36.0f);
                isDeepAngle_ = (smoothAngleAbs_ >= 56.0f && smoothAngleAbs_ <= 84.5f && smoothSpeedKmh_ >= 38.0f);
                isHighSpeed_ = (smoothSpeedKmh_ >= 112.0f && smoothAngleAbs_ >= 18.0f);

                if (isExtremeAngle) {
                    extremeAngleTimer_ += dt;
                    if (extremeAngleTimer_ >= 0.72f && extremeAngleCooldown_ <= 0.0f) {
                        extremeAngleCooldown_ = 5.0f;
                        extremeAngleTimer_    = 0.0f;
                        deepAngleCooldown_    = std::max(deepAngleCooldown_, 2.5f);
                        rec.extremeAngles++;
                        ev.recordsDirty = true;
                        AwardSkill(L"EXTREME ANGLE", 950, SkillIcon::DeepAngle, SkillTier::Ultimate, cfg, ev, true);
                    }
                } else {
                    extremeAngleTimer_ = std::max(0.0f, extremeAngleTimer_ - dt * 2.5f);
                }

                if (isDeepAngle_) {
                    deepAngleTimer_ += dt;
                    if (deepAngleTimer_ >= 1.05f && deepAngleCooldown_ <= 0.0f) {
                        deepAngleCooldown_ = 4.5f;
                        deepAngleTimer_    = 0.0f;
                        AwardSkill(L"DEEP ANGLE", 600, SkillIcon::DeepAngle, SkillTier::Awesome, cfg, ev, true);
                    }
                } else {
                    deepAngleTimer_ = std::max(0.0f, deepAngleTimer_ - dt * 2.0f);
                }

                if (smoothSpeedKmh_ >= 155.0f && smoothAngleAbs_ >= 18.0f) {
                    hyperDriftTimer_ += dt;
                    if (hyperDriftTimer_ >= 0.70f && hyperDriftCooldown_ <= 0.0f) {
                        hyperDriftCooldown_ = 5.5f;
                        hyperDriftTimer_    = 0.0f;
                        highSpeedCooldown_  = std::max(highSpeedCooldown_, 2.5f);
                        rec.hyperDrifts++;
                        ev.recordsDirty = true;
                        AwardSkill(L"HYPER DRIFT", 1100, SkillIcon::HighSpeed, SkillTier::Ultimate, cfg, ev, true);
                    }
                } else {
                    hyperDriftTimer_ = std::max(0.0f, hyperDriftTimer_ - dt * 2.5f);
                }

                if (isHighSpeed_) {
                    highSpeedTimer_ += dt;
                    if (highSpeedTimer_ >= 0.85f && highSpeedCooldown_ <= 0.0f) {
                        highSpeedCooldown_ = 4.5f;
                        highSpeedTimer_    = 0.0f;
                        AwardSkill(L"HIGH SPEED DRIFT", 700, SkillIcon::HighSpeed, SkillTier::Awesome, cfg, ev, true);
                    }
                } else {
                    highSpeedTimer_ = std::max(0.0f, highSpeedTimer_ - dt * 2.0f);
                }

                // FULL LOCK & NITRO DRIFT
                const bool isCounterSteer = (std::abs(tel.steerRad) > 0.14f && (tel.steerRad * smoothAngleSign_ < 0.0f));
                if (isCounterSteer && smoothAngleAbs_ >= 26.0f) {
                    counterSteerTimer_ += dt;
                    if (counterSteerTimer_ >= 1.75f && counterSteerCooldown_ <= 0.0f) {
                        counterSteerCooldown_ = 5.5f;
                        counterSteerTimer_    = 0.0f;
                        AwardSkill(L"FULL LOCK", 400, SkillIcon::Drift, SkillTier::Great, cfg, ev, false);
                    }
                } else {
                    counterSteerTimer_ = std::max(0.0f, counterSteerTimer_ - dt * 1.5f);
                }

                if (tel.nitrous) {
                    nitroTimer_ += dt;
                    if (nitroTimer_ >= 0.65f && nitroCooldown_ <= 0.0f) {
                        nitroCooldown_ = 4.0f;
                        nitroTimer_    = 0.0f;
                        AwardSkill(L"NITRO DRIFT", 550, SkillIcon::NitroDrift, SkillTier::Awesome, cfg, ev, true);
                    }
                } else {
                    nitroTimer_ = 0.0f;
                }

                // DOOR TO DOOR (sustained tandem alongside traffic while drifting)
                if (cfg.enableExtraSkills && doorToDoorCooldown_ <= 0.0f &&
                    tel.closestTraffic.IsValid() && tel.closestTraffic != tel.veh &&
                    tel.closestTrafficDist <= 5.6f && smoothSpeedKmh_ >= 40.0f &&
                    smoothAngleAbs_ >= 20.0f && !tel.collided) {
                    if (doorToDoorVeh_ != tel.closestTraffic) {
                        doorToDoorVeh_   = tel.closestTraffic;
                        doorToDoorTimer_ = 0.0f;
                    }
                    doorToDoorTimer_ += dt;
                    if (doorToDoorTimer_ >= 0.72f) {
                        doorToDoorTimer_    = 0.0f;
                        doorToDoorCooldown_ = 5.5f;
                        rec.doorToDoors++;
                        ev.recordsDirty = true;
                        AwardSkill(L"DOOR TO DOOR", 1150, SkillIcon::DoorToDoor, SkillTier::Ultimate, cfg, ev, true);
                    }
                } else {
                    doorToDoorTimer_ = std::max(0.0f, doorToDoorTimer_ - dt * 2.5f);
                }

                // Core points & multiplier gain
                float fAngle = ComputeAngleFactor(smoothAngleAbs_, cfg.minAngleDeg, cfg.maxAngleDeg);
                float fSpeed = ComputeSpeedFactor(smoothSpeedKmh_, cfg.minSpeedKmh);
                float fCtrl  = 1.0f;
                if (isCounterSteer)           fCtrl += 0.15f;
                if (tel.nitrous)              fCtrl += 0.22f;
                if (chainedTransitions_ >= 2) fCtrl += std::min(0.32f, chainedTransitions_ * 0.06f);

                const float ptsPerSec = 265.0f * fAngle * fSpeed * fCtrl * cfg.scoreMultiplier;
                livePtsPerSec_ += (ptsPerSec - livePtsPerSec_) * std::min(1.0f, dt * 10.0f);

                const float deltaPts = ptsPerSec * dt;
                rawScoreF_        += deltaPts;
                slidePointsAccum_ += deltaPts;
                float flowBonus = (isDeepAngle_ || isHighSpeed_) ? 1.25f : 1.0f;
                AddMultiplierEnergy(deltaPts * 0.00058f * flowBonus, cfg, ev);

                // ZERO TO HERO: reached max multiplier within 7.5 seconds of starting the chain!
                if (cfg.enableExtraSkills && !zeroToHeroDone_ &&
                    multiplier_ >= cfg.maxMultiplier - 0.01f && cfg.maxMultiplier >= 4.0f && chainAge_ <= 7.5f) {
                    zeroToHeroDone_ = true;
                    AwardSkill(L"ZERO TO HERO", 1000, SkillIcon::HighSpeed, SkillTier::Ultimate, cfg, ev, true);
                }

                if (tel.handbrake) handbrakeSlideTime_ += dt;
                bool isEDrift = (handbrakeSlideTime_ >= currentSlideDur_ * 0.42f && handbrakeSlideTime_ >= 0.25f);

                if (driftTierEmitted_ < 1 && (currentSlideDur_ >= 0.38f || slidePointsAccum_ >= 135.0f)) {
                    driftTierEmitted_ = 1;
                    AwardSkill(isEDrift ? L"E-DRIFT" : L"DRIFT", 100,
                               isEDrift ? SkillIcon::EDrift : SkillIcon::Drift, SkillTier::Base, cfg, ev, false);
                } else if (driftTierEmitted_ < 2 && (currentSlideDur_ >= 1.50f && slidePointsAccum_ >= 600.0f)) {
                    driftTierEmitted_ = 2;
                    AwardSkill(isEDrift ? L"GREAT E-DRIFT" : L"GREAT DRIFT", 250,
                               isEDrift ? SkillIcon::EDrift : SkillIcon::Drift, SkillTier::Great, cfg, ev, false);
                } else if (driftTierEmitted_ < 3 && (currentSlideDur_ >= 2.90f && slidePointsAccum_ >= 1400.0f)) {
                    driftTierEmitted_ = 3;
                    AwardSkill(isEDrift ? L"AWESOME E-DRIFT" : L"AWESOME DRIFT", 500,
                               isEDrift ? SkillIcon::EDrift : SkillIcon::Drift, SkillTier::Awesome, cfg, ev, false);
                } else if (driftTierEmitted_ < 4 && (currentSlideDur_ >= 4.70f && slidePointsAccum_ >= 2550.0f)) {
                    driftTierEmitted_ = 4;
                    nextUltimateAt_   = currentSlideDur_ + 2.50f;
                    AwardSkill(isEDrift ? L"ULTIMATE E-DRIFT" : L"ULTIMATE DRIFT", 1000,
                               isEDrift ? SkillIcon::EDrift : SkillIcon::Drift, SkillTier::Ultimate, cfg, ev, true);
                } else if (driftTierEmitted_ >= 4 && currentSlideDur_ >= nextUltimateAt_) {
                    nextUltimateAt_ = currentSlideDur_ + 2.50f;
                    AwardSkill(isEDrift ? L"ULTIMATE E-DRIFT" : L"ULTIMATE DRIFT", 1000,
                               isEDrift ? SkillIcon::EDrift : SkillIcon::Drift, SkillTier::Ultimate, cfg, ev, true);
                }
            }
        } else {
            slideConfirmTimer_ = 0.0f;
            isDriftingNow_     = false;
            isDeepAngle_       = false;
            isHighSpeed_       = false;
            driftDir_          = 0;
            livePtsPerSec_    *= std::max(0.0f, 1.0f - dt * 10.0f);
            sinceLastStrongDir_ += dt;
            if (sinceLastStrongDir_ > 1.75f) {
                lastStrongDir_      = 0;
                chainedTransitions_ = 0;
            }
            if (currentSlideDur_ > 0.0f) {
                straightGapTimer_ += dt;
                if (straightGapTimer_ >= 0.78f) {
                    currentSlideDur_    = 0.0f;
                    currentSlideMeters_ = 0.0;
                    slidePointsAccum_   = 0.0f;
                    handbrakeSlideTime_ = 0.0f;
                    driftTierEmitted_   = 0;
                    nextUltimateAt_     = 0.0f;
                    straightGapTimer_   = 0.0f;
                    initiationAwarded_  = false;
                    longSlideDone_      = false;
                    endlessSlideDone_   = false;
                    drift180Fired_      = false;
                    deepAngleTimer_     = 0.0f;
                    extremeAngleTimer_  = 0.0f;
                    highSpeedTimer_     = 0.0f;
                    hyperDriftTimer_    = 0.0f;
                    counterSteerTimer_  = 0.0f;
                    nitroTimer_         = 0.0f;
                    chokuTimer_         = 0.0f;
                    doorToDoorTimer_    = 0.0f;
                }
            }
        }

        // --------------------------------------------------------------------
        // 4. Dual-Side SPLIT THE GAP + Traffic Proximity + Sideways Air + Burnout
        // --------------------------------------------------------------------
        if (cfg.enableExtraSkills) {
            // SIMULTANEOUS DUAL-SIDE GAP DETECTOR (passing cleanly between TWO cars at once!)
            if (splitGapCooldown_ <= 0.0f &&
                grounded && !tel.collided &&
                smoothSpeedKmh_ >= 42.0f &&
                tel.closestLeftVeh.IsValid() && tel.closestRightVeh.IsValid() &&
                tel.closestLeftVeh != tel.veh && tel.closestRightVeh != tel.veh &&
                tel.closestLeftVeh != tel.closestRightVeh &&
                tel.closestLeftDist <= 5.5f && tel.closestRightDist <= 5.5f &&
                (tel.closestLeftDist + tel.closestRightDist) <= 10.2f) {
                splitGapCooldown_ = 3.2f;
                nearMissDebounce_ = 0.70f;
                recentVeh0_       = tel.closestLeftVeh;
                recentVeh1_       = tel.closestRightVeh;
                recentPassTimer_  = 2.2f;
                EnsureChainActive(cfg);
                rec.splitGaps++;
                ev.recordsDirty = true;
                if (isDriftingNow_ && smoothAngleAbs_ >= 18.0f) {
                    AwardSkill(L"DRIFT GAP", 1400, SkillIcon::SplitGap, SkillTier::Ultimate, cfg, ev, true);
                } else {
                    AwardSkill(L"SPLIT THE GAP", 1250, SkillIcon::SplitGap, SkillTier::Ultimate, cfg, ev, true);
                }
            }

            // AIR / SIDEWAYS AIR / JUMP
            if (tel.inAir && tel.heightAboveGround >= 1.10f && !tel.inWater && !tel.upsideDown) {
                if (airTimer_ == 0.0f) launchedSideways_ = (smoothAngleAbs_ >= 22.0f);
                airTimer_    += dt;
                maxAirHeight_ = std::max(maxAirHeight_, tel.heightAboveGround);
                if (state_ == ChainState::Active && airTimer_ >= 0.18f) {
                    graceLeft_ = std::max(graceLeft_, std::min(cfg.graceSeconds, 1.6f));
                }
            } else if (airTimer_ >= 0.42f && maxAirHeight_ >= 1.25f && grounded && !tel.collided) {
                EnsureChainActive(cfg);
                recentLandingTimer_ = 0.85f;
                if (launchedSideways_) {
                    AwardSkill(L"SIDEWAYS AIR", 950, SkillIcon::Air, SkillTier::Ultimate, cfg, ev, true);
                } else if (airTimer_ >= 1.55f || maxAirHeight_ >= 4.8f) {
                    AwardSkill(L"ULTIMATE AIR", 1000, SkillIcon::Air, SkillTier::Ultimate, cfg, ev, true);
                } else if (airTimer_ >= 0.90f || maxAirHeight_ >= 2.7f) {
                    AwardSkill(L"GREAT AIR", 600, SkillIcon::Air, SkillTier::Great, cfg, ev, false);
                } else {
                    AwardSkill(L"AIR", 300, SkillIcon::Air, SkillTier::Great, cfg, ev, false);
                }
                airTimer_         = 0.0f;
                maxAirHeight_     = 0.0f;
                launchedSideways_ = false;
            } else if (!tel.inAir) {
                airTimer_         = 0.0f;
                maxAirHeight_     = 0.0f;
                launchedSideways_ = false;
            }

            // BURNOUT
            if (tel.burnout && grounded && burnoutCooldown_ <= 0.0f) {
                burnoutTimer_ += dt;
                if (burnoutTimer_ >= 0.90f) {
                    burnoutTimer_    = 0.0f;
                    burnoutCooldown_ = 4.2f;
                    EnsureChainActive(cfg);
                    AwardSkill(L"BURNOUT", 200, SkillIcon::Burnout, SkillTier::Base, cfg, ev, false);
                }
            } else {
                burnoutTimer_ = 0.0f;
            }

            // FAST RESPONSIVE TRAFFIC OVERTAKE:
            // Tracks last 2 DISTINCT cars with only 0.18s debounce so passing Car B right after Car A works!
            if (nearMissDebounce_ <= 0.0f &&
                tel.closestTraffic.IsValid() &&
                tel.closestTraffic != tel.veh &&
                tel.closestTraffic != recentVeh0_ &&
                tel.closestTraffic != recentVeh1_ &&
                tel.closestTrafficDist <= 4.65f &&
                smoothSpeedKmh_ >= 46.0f &&
                !tel.collided &&
                grounded) {
                nearMissDebounce_ = 0.18f;
                recentVeh1_       = recentVeh0_;
                recentVeh0_       = tel.closestTraffic;
                recentPassCount_++;
                recentPassTimer_  = 2.30f;
                EnsureChainActive(cfg);

                if (recentPassCount_ >= 2 && smoothSpeedKmh_ >= 52.0f && threadNeedleCooldown_ <= 0.0f) {
                    threadNeedleCooldown_ = 3.5f;
                    recentPassCount_      = 0;
                    rec.threadNeedles++;
                    ev.recordsDirty = true;
                    AwardSkill(L"THREAD THE NEEDLE", 1100, SkillIcon::SplitGap, SkillTier::Ultimate, cfg, ev, true);
                } else if (isDriftingNow_ && smoothAngleAbs_ >= 18.0f && tel.closestTrafficOncoming) {
                    rec.oncomingDrifts++;
                    ev.recordsDirty = true;
                    AwardSkill(L"ONCOMING DRIFT", 900, SkillIcon::DriftPass, SkillTier::Ultimate, cfg, ev, true);
                } else if (tel.closestTrafficDist <= 2.75f && smoothSpeedKmh_ >= 58.0f) {
                    rec.closeShaves++;
                    ev.recordsDirty = true;
                    AwardSkill(L"CLOSE SHAVE", 850, SkillIcon::NearMiss, SkillTier::Awesome, cfg, ev, true);
                } else if (isDriftingNow_ && smoothAngleAbs_ >= 18.0f) {
                    rec.driftPasses++;
                    ev.recordsDirty = true;
                    AwardSkill(L"DRIFT PASS", 800, SkillIcon::DriftPass, SkillTier::Ultimate, cfg, ev, true);
                } else if (smoothSpeedKmh_ >= 115.0f) {
                    AwardSkill(L"AWESOME NEAR MISS", 650, SkillIcon::NearMiss, SkillTier::Awesome, cfg, ev, false);
                } else {
                    AwardSkill(L"NEAR MISS", 400, SkillIcon::NearMiss, SkillTier::Great, cfg, ev, false);
                }
            }
        }

        // --------------------------------------------------------------------
        // 5. Grace Window & Banking / Outcome Transitions
        // --------------------------------------------------------------------
        if (state_ == ChainState::Active) {
            if (!isDriftingNow_ && !backwardArmed_) {
                graceLeft_ -= dt;
                if (graceLeft_ <= 0.0f) CompleteBank(cfg, rec, ev);
            }
            double diff = rawScoreF_ - displayScoreF_;
            displayScoreF_ += diff * std::min(1.0, static_cast<double>(dt) * 17.0);
            if (std::abs(rawScoreF_ - displayScoreF_) < 1.5) displayScoreF_ = rawScoreF_;
        }

        TickOutcomeStates(dt);
        return ev;
    }

    HudSnapshot BuildSnapshot(const Config& cfg, const DriftRecords& rec) const {
        HudSnapshot s{};
        s.state          = state_;
        s.visibility     = visibility_;
        s.stateTimer     = stateTimer_;
        s.shakeTimer     = shakeTimer_;
        s.ribbonGlintAge = ribbonGlintAge_;
        s.displayScore   = static_cast<int64_t>(std::llround(displayScoreF_));
        s.rawScore       = static_cast<int64_t>(std::llround(rawScoreF_));
        s.bankedRaw      = bankedRaw_;
        s.multiplier     = multiplier_;
        s.maxMult        = cfg.maxMultiplier;
        s.multProgress   = (multiplier_ >= cfg.maxMultiplier - 0.001f) ? 1.0f : std::clamp(multEnergy_, 0.0f, 1.0f);
        s.multPulse      = multPulse_;
        s.ringWave       = ringWave_;
        s.scorePulse     = scorePulse_;
        s.graceFraction  = (cfg.graceSeconds > 0.01f) ? std::clamp(graceLeft_ / cfg.graceSeconds, 0.0f, 1.0f) : 0.0f;
        s.isDriftingNow  = isDriftingNow_;
        s.isDeepAngle    = isDeepAngle_;
        s.isHighSpeed    = isHighSpeed_;
        s.slipAngleDeg   = smoothAngleAbs_;
        s.driftDir       = driftDir_;
        s.chainMeters    = chainMeters_;
        s.chainMaxAngle  = chainMaxAngle_;
        s.manjiLinks     = chainedTransitions_;
        s.livePtsPerSec  = static_cast<int>(std::lround(livePtsPerSec_));
        s.finalTotal     = finalTotal_;
        s.isNewPB        = isNewPB_;
        s.personalBest   = rec.bestChain;
        s.cashAwarded    = lastCashAwarded_;
        s.skills         = skills_;
        s.theme          = cfg.theme;
        s.showAngle      = cfg.showAngle;
        s.showGrade      = cfg.showGrade;
        s.showDistance   = cfg.showDistance;
        s.showPbBadge    = cfg.showPbBadge;
        s.masterAlpha    = cfg.hudOpacity;
        return s;
    }

private:
    struct HistSample {
        float timeSec      = 0.0f;
        float speedKmh     = 0.0f;
        Vec3f velWorld{};
        float angleAbs     = 0.0f;
        float bodyHealth   = 1.0f;
        float engineHealth = 1.0f;
        bool  collided     = false;
    };
    static constexpr int kHistCap = 24;

    void PushHistory(const VehicleTelemetry& tel) {
        hist_[histHead_] = HistSample{
            clockSec_, tel.speedKmh, tel.velWorld, smoothAngleAbs_,
            tel.bodyHealth, tel.engineHealth, tel.collided
        };
        histHead_ = (histHead_ + 1) % kHistCap;
        if (histCount_ < kHistCap) histCount_++;
    }

    static float ComputeAngleFactor(float deg, float minDeg, float maxDeg) {
        if (deg < minDeg) return 0.0f;
        if (deg <= 46.0f) {
            float t = (deg - minDeg) / std::max(1.0f, 46.0f - minDeg);
            return 0.55f + 1.30f * std::sin(t * 1.5707963f);
        }
        if (deg <= 66.0f) return 1.88f;
        float t = std::clamp((deg - 66.0f) / std::max(1.0f, maxDeg - 66.0f), 0.0f, 1.0f);
        return 1.88f - 0.85f * t;
    }

    static float ComputeSpeedFactor(float kmh, float minKmh) {
        if (kmh < minKmh) return 0.0f;
        float t = std::clamp((kmh - minKmh) / 118.0f, 0.0f, 1.0f);
        return 0.62f + 1.85f * std::pow(t, 0.78f);
    }

    void EnsureChainActive(const Config& cfg) {
        if (state_ != ChainState::Active) {
            // Always start a brand-new chain with a clean fade-in from 0 alpha (never pop abruptly!)
            if (state_ == ChainState::Broken || state_ == ChainState::Banked) {
                visibility_ = 0.0f;
            }
            state_               = ChainState::Active;
            stateTimer_          = 0.0f;
            chainAge_            = 0.0f;
            chainCleanDriftTime_ = 0.0f;
            chainHadCollision_   = false;
            zeroToHeroDone_      = false;
            untouchableDone_     = false;
            rawScoreF_           = 0.0;
            displayScoreF_       = 0.0;
            bankedRaw_           = 0;
            multiplier_          = 1.0f;
            multEnergy_          = 0.0f;
            graceLeft_           = cfg.graceSeconds;
            chainMeters_         = 0.0;
            chainMaxAngle_       = 0.0f;
            finalTotal_          = 0;
            isNewPB_             = false;
            lastCashAwarded_     = 0;
            skills_.clear();
        } else {
            graceLeft_ = cfg.graceSeconds;
        }
    }

    void AwardSkill(const wchar_t* label, int64_t basePts, SkillIcon icon, SkillTier tier,
                    const Config& cfg, FrameEvents& ev, bool isProMove) {
        int64_t pts = static_cast<int64_t>(std::llround(basePts * cfg.scoreMultiplier));
        rawScoreF_     += static_cast<double>(pts);
        graceLeft_      = cfg.graceSeconds;
        scorePulse_     = 1.0f;
        ribbonGlintAge_ = 0.0f;

        SkillBadge b{};
        b.label  = label;
        b.points = pts;
        b.icon   = icon;
        b.tier   = tier;
        b.age    = 0.0f;
        skills_.insert(skills_.begin(), b);
        if (skills_.size() > 3) skills_.resize(3);

        float energyBoost = 0.24f + static_cast<float>(tier) * 0.14f;
        bool leveledUp = AddMultiplierEnergy(energyBoost, cfg, ev);
        if (!leveledUp && ev.cue == AudioCue::None) {
            ev.cue = isProMove ? AudioCue::ProSkillPop : AudioCue::SkillPop;
        }
    }

    bool AddMultiplierEnergy(float amount, const Config& cfg, FrameEvents& ev) {
        if (multiplier_ >= cfg.maxMultiplier - 0.001f) {
            multEnergy_ = 1.0f;
            return false;
        }
        float resistance = 1.0f + (multiplier_ - 1.0f) * 0.25f;
        multEnergy_ += amount / resistance;
        bool leveled = false;
        while (multEnergy_ >= 1.0f && multiplier_ < cfg.maxMultiplier - 0.001f) {
            multEnergy_ -= 1.0f;
            multiplier_ = std::min(cfg.maxMultiplier, std::round((multiplier_ + 0.5f) * 10.0f) / 10.0f);
            multPulse_  = 1.0f;
            ringWave_   = 0.01f;
            leveled     = true;
            ev.cue      = AudioCue::MultUp;
            ev.multStep = static_cast<int>(std::lround((multiplier_ - 1.0f) * 2.0f));
        }
        if (multiplier_ >= cfg.maxMultiplier - 0.001f) multEnergy_ = 1.0f;
        return leveled;
    }

    void CompleteBank(const Config& cfg, DriftRecords& rec, FrameEvents& ev) {
        int64_t raw = static_cast<int64_t>(std::llround(rawScoreF_));
        int64_t tot = static_cast<int64_t>(std::llround(static_cast<double>(raw) * static_cast<double>(multiplier_)));
        if (tot < 50) {
            state_ = ChainState::Idle;
            skills_.clear();
            return;
        }
        bankedRaw_  = raw;
        finalTotal_ = tot;
        isNewPB_    = (tot > rec.bestChain && rec.bestChain > 0);
        if (tot > rec.bestChain)        rec.bestChain        = tot;
        if (tot > rec.sessionBestChain) rec.sessionBestChain = tot;
        rec.sessionBanked  += tot;
        rec.sessionChains  += 1;
        rec.lastBankedChain = tot;
        rec.totalBanked    += tot;
        rec.chainsBanked   += 1;
        ev.recordsDirty     = true;

        lastCashAwarded_ = 0;
        if (cfg.cashRewardEnabled) {
            int64_t cash = (tot * cfg.cashPer1000Points) / 1000;
            if (cash > 0) {
                lastCashAwarded_ = cash;
                ev.bankedCash = cash;
            }
        }

        state_      = ChainState::Banked;
        stateTimer_ = 0.0f;
        ringWave_   = 0.01f;
        multPulse_  = 1.0f;
        ev.cue      = isNewPB_ ? AudioCue::NewPersonalBest : AudioCue::BankSuccess;
        ResetSlideTrackers();
    }

    void TriggerBreak(DriftRecords& rec, FrameEvents& ev) {
        int64_t raw = static_cast<int64_t>(std::llround(rawScoreF_));
        bankedRaw_  = raw;
        finalTotal_ = static_cast<int64_t>(std::llround(static_cast<double>(raw) * static_cast<double>(multiplier_)));
        isNewPB_    = false;
        lastCashAwarded_ = 0;
        if (raw < 50) {
            state_ = ChainState::Idle;
            skills_.clear();
            ResetSlideTrackers();
            return;
        }
        rec.chainsBroken += 1;
        ev.recordsDirty   = true;
        state_            = ChainState::Broken;
        stateTimer_       = 0.0f;
        shakeTimer_       = 0.36f;
        burnLockoutTimer_ = 1.65f; // Let volumetric fire finish cleanly before any new chain starts
        ev.cue            = AudioCue::ChainBroken;
        ResetSlideTrackers();
    }

    void TickOutcomeStates(float dt) {
        stateTimer_ += dt;
        if (state_ == ChainState::Banked) {
            const float bankDur = isNewPB_ ? 3.10f : 2.55f;
            if (stateTimer_ >= bankDur) { state_ = ChainState::Idle; skills_.clear(); }
        } else if (state_ == ChainState::Broken) {
            if (stateTimer_ >= 2.15f) { state_ = ChainState::Idle; skills_.clear(); }
        }

        float targetVis = (state_ == ChainState::Idle) ? 0.0f : 1.0f;
        if (state_ == ChainState::Banked) {
            float bankDur = isNewPB_ ? 3.10f : 2.55f;
            if (stateTimer_ > bankDur - 0.50f) targetVis = 0.0f;
        } else if (state_ == ChainState::Broken && stateTimer_ > 1.50f) {
            targetVis = 0.0f;
        }

        // Smooth linear-ramp visibility (paired with SmoothStep in renderer) so HUD fades in
        // silkily over ~0.32s and fades out gracefully over ~0.48s instead of snapping abruptly!
        if (targetVis > visibility_) {
            visibility_ = std::min(targetVis, visibility_ + dt * 3.10f);
        } else if (targetVis < visibility_) {
            visibility_ = std::max(targetVis, visibility_ - dt * 2.10f);
        }
        if (visibility_ < 0.002f && targetVis == 0.0f) visibility_ = 0.0f;
    }

    void ResetSlideTrackers() {
        isDriftingNow_        = false;
        isDeepAngle_          = false;
        isHighSpeed_          = false;
        driftDir_             = 0;
        livePtsPerSec_        = 0.0f;
        slideConfirmTimer_    = 0.0f;
        currentSlideDur_      = 0.0f;
        currentSlideMeters_   = 0.0;
        slidePointsAccum_     = 0.0f;
        handbrakeSlideTime_   = 0.0f;
        driftTierEmitted_     = 0;
        nextUltimateAt_       = 0.0f;
        straightGapTimer_     = 0.0f;
        initiationAwarded_    = false;
        longSlideDone_        = false;
        endlessSlideDone_     = false;
        drift180Fired_        = false;
        lastStrongDir_        = 0;
        sinceLastStrongDir_   = 99.0f;
        chainedTransitions_   = 0;
        feintPreDir_          = 0;
        feintPreTimer_        = 0.0f;
        deepAngleTimer_       = 0.0f;
        extremeAngleTimer_    = 0.0f;
        highSpeedTimer_       = 0.0f;
        hyperDriftTimer_      = 0.0f;
        counterSteerTimer_    = 0.0f;
        nitroTimer_           = 0.0f;
        chokuTimer_           = 0.0f;
        doorToDoorTimer_      = 0.0f;
        twoWheelsTimer_       = 0.0f;
        fig8CurDir_           = 0;
        fig8ArcDeg_           = 0.0f;
        backwardArmed_        = false;
        backwardTimer_        = 0.0f;
        backwardPeakAngle_    = 0.0f;
        jTurnArmed_           = false;
        jTurnTimer_           = 0.0f;
        jTurnYawAccum_        = 0.0f;
        airTimer_             = 0.0f;
        maxAirHeight_         = 0.0f;
        launchedSideways_     = false;
        recentLandingTimer_   = 0.0f;
        burnoutTimer_         = 0.0f;
        spinAccumDeg_         = 0.0f;
        spinTimer_            = 0.0f;
        donutDistAccum_       = 0.0;
    }

    float      clockSec_         = 0.0f;
    ChainState state_            = ChainState::Idle;
    float      visibility_       = 0.0f;
    float      stateTimer_       = 0.0f;
    float      shakeTimer_       = 0.0f;
    float      burnLockoutTimer_ = 0.0f;
    float      ribbonGlintAge_   = 1.0f;

    double     rawScoreF_      = 0.0;
    double     displayScoreF_  = 0.0;
    int64_t    bankedRaw_      = 0;
    float      multiplier_     = 1.0f;
    float      multEnergy_     = 0.0f;
    float      multPulse_      = 0.0f;
    float      ringWave_       = 0.0f;
    float      scorePulse_     = 0.0f;
    float      graceLeft_      = 0.0f;
    double     chainMeters_    = 0.0;
    float      chainMaxAngle_  = 0.0f;
    float      chainAge_       = 0.0f;
    float      chainCleanDriftTime_ = 0.0f;
    bool       chainHadCollision_   = false;
    bool       zeroToHeroDone_      = false;
    bool       untouchableDone_     = false;
    float      livePtsPerSec_  = 0.0f;

    int64_t    finalTotal_      = 0;
    bool       isNewPB_         = false;
    int64_t    lastCashAwarded_ = 0;
    std::vector<SkillBadge> skills_;

    HistSample   hist_[kHistCap]{};
    int          histHead_         = 0;
    int          histCount_        = 0;

    bool         hasPrevVeh_       = false;
    EntityHandle prevVeh_{};
    Vec3f        prevPos_{};
    float        smoothAngleAbs_   = 0.0f;
    float        smoothAngleSign_  = 0.0f;
    float        smoothSpeedKmh_   = 0.0f;

    bool         isDriftingNow_      = false;
    bool         isDeepAngle_        = false;
    bool         isHighSpeed_        = false;
    int          driftDir_           = 0;
    float        slideConfirmTimer_  = 0.0f;
    float        currentSlideDur_    = 0.0f;
    double       currentSlideMeters_ = 0.0;
    float        slidePointsAccum_   = 0.0f;
    float        handbrakeSlideTime_ = 0.0f;
    int          driftTierEmitted_   = 0;
    float        nextUltimateAt_     = 0.0f;
    float        straightGapTimer_   = 0.0f;
    bool         initiationAwarded_  = false;
    bool         longSlideDone_      = false;
    bool         endlessSlideDone_   = false;
    bool         drift180Fired_      = false;
    int          lastStrongDir_      = 0;
    float        sinceLastStrongDir_ = 99.0f;
    int          chainedTransitions_ = 0;

    int          feintPreDir_        = 0;
    float        feintPreTimer_      = 0.0f;
    float        deepAngleTimer_     = 0.0f;
    float        extremeAngleTimer_  = 0.0f;
    float        highSpeedTimer_     = 0.0f;
    float        hyperDriftTimer_    = 0.0f;
    float        counterSteerTimer_  = 0.0f;
    float        nitroTimer_         = 0.0f;
    float        chokuTimer_         = 0.0f;
    float        twoWheelsTimer_     = 0.0f;

    int          fig8CurDir_           = 0;
    float        fig8ArcDeg_           = 0.0f;
    int          fig8LastCompletedDir_ = 0;
    float        fig8LastCompletedAt_  = -99.0f;

    EntityHandle doorToDoorVeh_{};
    float        doorToDoorTimer_    = 0.0f;
    int          recentPassCount_    = 0;
    float        recentPassTimer_    = 0.0f;
    EntityHandle recentVeh0_{};
    EntityHandle recentVeh1_{};

    float        recentForwardEntrySpeed_ = 0.0f;
    float        recentForwardEntryTimer_ = 0.0f;
    bool         backwardArmed_      = false;
    float        backwardTimer_      = 0.0f;
    float        backwardPeakAngle_  = 0.0f;

    bool         jTurnArmed_         = false;
    float        jTurnTimer_         = 0.0f;
    float        jTurnYawAccum_      = 0.0f;

    float        airTimer_           = 0.0f;
    float        maxAirHeight_       = 0.0f;
    bool         launchedSideways_   = false;
    float        recentLandingTimer_ = 0.0f;
    float        burnoutTimer_       = 0.0f;
    float        spinAccumDeg_       = 0.0f;
    float        spinTimer_          = 0.0f;
    double       donutDistAccum_     = 0.0;
    float        recentDonutTimer_   = 0.0f;
    float        recentSpinTimer_    = 0.0f;

    // Cooldowns
    float        driftTapCooldown_     = 0.0f;
    float        nearMissDebounce_     = 0.0f;
    float        splitGapCooldown_     = 0.0f;
    float        transitionCooldown_   = 0.0f;
    float        burnoutCooldown_      = 0.0f;
    float        spinCooldown_         = 0.0f;
    float        donutCooldown_        = 0.0f;
    float        deepAngleCooldown_    = 0.0f;
    float        extremeAngleCooldown_ = 0.0f;
    float        highSpeedCooldown_    = 0.0f;
    float        hyperDriftCooldown_   = 0.0f;
    float        counterSteerCooldown_ = 0.0f;
    float        nitroCooldown_        = 0.0f;
    float        backwardCooldown_     = 0.0f;
    float        chokuCooldown_        = 0.0f;
    float        feintCooldown_        = 0.0f;
    float        brakeDriftCooldown_   = 0.0f;
    float        powerOverCooldown_    = 0.0f;
    float        clutchKickCooldown_   = 0.0f;
    float        figure8Cooldown_      = 0.0f;
    float        drift180Cooldown_     = 0.0f;
    float        doorToDoorCooldown_   = 0.0f;
    float        threadNeedleCooldown_ = 0.0f;
    float        jTurnCooldown_        = 0.0f;
    float        twoWheelsCooldown_    = 0.0f;
    float        impactDebounce_       = 0.0f;
};

} // namespace hdrift
