#pragma once

#include <cstdint>
#include <vector>
#include <algorithm>
#include "hd_common.hpp"
#include "hd_physics.hpp"

namespace hdrift {

// ============================================================================
// Interactive 4-Tab F2 Horizon Drift Hub — State, Hit-Testing & Actions (v4.0)
// ============================================================================
enum class HubTab : int {
    Overview = 0,
    Tricks   = 1,
    Ranks    = 2,
    Settings = 3
};

enum class TricksFilter : int {
    All        = 0,
    Initiation = 1,
    FlowAngle  = 2,
    ProxStunt  = 3
};

enum class HubBtnId : int {
    None = 0,
    Close,
    QuickHudToggle,

    TabOverview,
    TabTricks,
    TabRanks,
    TabSettings,

    DemoPreview,
    TestSound,
    ResetSession,

    FilterAll,
    FilterInitiation,
    FilterFlowAngle,
    FilterProxStunt,
    TricksPrevPage,
    TricksNextPage,

    ToggleHud,
    ThemeGold,
    ThemeCrimson,
    ThemeClean,
    ScaleDown,
    ScaleUp,
    ToggleAngle,
    ToggleGrade,
    ToggleDistance,
    TogglePbBadge,
    ToggleSound,
    VolDown,
    VolUp,
    ToggleCrashBreak,
    SensForgiving,
    SensBalanced,
    SensStrict,
    ToggleExtraSkills,
    ToggleCashReward,
    ResetCareer
};

struct HubHitRect {
    float    x  = 0.0f;
    float    y  = 0.0f;
    float    w  = 0.0f;
    float    h  = 0.0f;
    HubBtnId id = HubBtnId::None;

    bool Contains(float px, float py) const {
        return px >= x && px <= (x + w) && py >= y && py <= (y + h);
    }
};

struct HubUiState {
    HubTab       tab            = HubTab::Overview;
    TricksFilter tricksFilter   = TricksFilter::All;
    int          tricksPage     = 0;
    HubBtnId     hovered        = HubBtnId::None;
    float        mouseX         = -100.0f;
    float        mouseY         = -100.0f;
    bool         showCursor     = false;
    bool         hudEnabled     = true;
    float        resetArmTimer  = 0.0f;
    float        statusFlashT   = 0.0f;
    std::wstring statusMsg;
};

struct HubActionResult {
    bool closeRequested   = false;
    bool demoRequested    = false;
    bool testSound        = false;
    bool configChanged    = false;
    bool recordsChanged   = false;
    bool hudToggleChanged = false;
    bool uiDirty          = false;
};

struct TrickCatalogEntry {
    const wchar_t* name;
    const wchar_t* tip;
    const wchar_t* ptsText;
    SkillIcon      icon;
    TricksFilter   category;
    int64_t        DriftRecords::* field;
};

// 26 tracked pro drift & street technique categories (spanning 35+ in-game callouts!)
inline const std::vector<TrickCatalogEntry>& GetTrickCatalog() {
    static const std::vector<TrickCatalogEntry> kCatalog = {
        // Initiation (6)
        { L"REVERSE ENTRY",    L"Whip 85\u00B0+ backwards, pull back into slide", L"+1,300", SkillIcon::BackwardEntry, TricksFilter::Initiation, &DriftRecords::backwardEntries },
        { L"FEINT ENTRY",      L"Scandinavian flick into opposite corner slide",  L"+750",   SkillIcon::Feint,         TricksFilter::Initiation, &DriftRecords::feintEntries    },
        { L"CLUTCH KICK",      L"Mid-slide sudden +19\u00B0 angle extension",     L"+650",   SkillIcon::Drift,         TricksFilter::Initiation, &DriftRecords::clutchKicks     },
        { L"BRAKE DRIFT",      L"Trail-brake hard straight into a corner slide",  L"+550",   SkillIcon::Drift,         TricksFilter::Initiation, &DriftRecords::brakeDrifts     },
        { L"POWER OVER",       L"Throttle kick breaking rear traction mid-turn",  L"+500",   SkillIcon::Drift,         TricksFilter::Initiation, &DriftRecords::powerOvers      },
        { L"DRIFT LANDING",    L"Land cleanly from a jump straight into drift",   L"+850",   SkillIcon::Air,           TricksFilter::Initiation, &DriftRecords::driftLandings   },

        // Flow, Endurance & Angle (9)
        { L"MANJI CHAIN",      L"Link 3+ consecutive left-right switchbacks",     L"+1,350", SkillIcon::Manji,         TricksFilter::FlowAngle,  &DriftRecords::manjiChains     },
        { L"TRANSITIONS",      L"Clean switchback from left slide to right",      L"+650",   SkillIcon::Transition,    TricksFilter::FlowAngle,  &DriftRecords::transitions     },
        { L"180\u00B0 DRIFT",  L"Sweep a continuous 165\u00B0+ hairpin slide",    L"+700",   SkillIcon::Transition,    TricksFilter::FlowAngle,  &DriftRecords::drifts180       },
        { L"CHOKU DORI",       L"Hold steady 30\u00B0-68\u00B0 straight crab-drift", L"+750",SkillIcon::ChokuDori,     TricksFilter::FlowAngle,  &DriftRecords::chokuDoris      },
        { L"FIGURE EIGHT",     L"Chain two opposite 240\u00B0+ drift loops",      L"+950",   SkillIcon::FigureEight,   TricksFilter::FlowAngle,  &DriftRecords::figureEights    },
        { L"EXTREME ANGLE",    L"Hold razor-edge 70\u00B0-84\u00B0 near spin-out",L"+950",   SkillIcon::DeepAngle,     TricksFilter::FlowAngle,  &DriftRecords::extremeAngles   },
        { L"HYPER DRIFT",      L"Hold controlled sideways slide at 155+ km/h",    L"+1,100", SkillIcon::HighSpeed,     TricksFilter::FlowAngle,  &DriftRecords::hyperDrifts     },
        { L"LONG / ENDLESS",   L"Hold one unbroken drift for 180m / 350m+",       L"+1,200", SkillIcon::Drift,         TricksFilter::FlowAngle,  &DriftRecords::longSlides      },
        { L"UNTOUCHABLE",      L"15+ sec of active drifting with zero wall hits", L"+1,100", SkillIcon::CrownPB,       TricksFilter::FlowAngle,  &DriftRecords::untouchables    },

        // Proximity & Stunts (11)
        { L"SPLIT / DRIFT GAP",L"Slide or thread cleanly between TWO cars at once",L"+1,400",SkillIcon::SplitGap,      TricksFilter::ProxStunt,  &DriftRecords::splitGaps       },
        { L"WALL TAP / KISS",  L"Graze guardrail sideways without crashing",      L"+950",   SkillIcon::DriftTap,      TricksFilter::ProxStunt,  &DriftRecords::wallTaps        },
        { L"DOOR TO DOOR",     L"Tandem hug alongside a moving car sideways",     L"+1,150", SkillIcon::DoorToDoor,    TricksFilter::ProxStunt,  &DriftRecords::doorToDoors     },
        { L"THREAD NEEDLE",    L"Pass 2 traffic cars closely within 2.3 sec",     L"+1,100", SkillIcon::SplitGap,      TricksFilter::ProxStunt,  &DriftRecords::threadNeedles   },
        { L"ONCOMING DRIFT",   L"Drift sideways past head-on oncoming traffic",   L"+900",   SkillIcon::DriftPass,     TricksFilter::ProxStunt,  &DriftRecords::oncomingDrifts  },
        { L"CLOSE SHAVE",      L"Razor-close pass (<2.7m) with zero contact",     L"+850",   SkillIcon::NearMiss,      TricksFilter::ProxStunt,  &DriftRecords::closeShaves     },
        { L"DRIFT PASS",       L"Overtake traffic closely while sideways",        L"+800",   SkillIcon::DriftPass,     TricksFilter::ProxStunt,  &DriftRecords::driftPasses     },
        { L"360\u00B0 / 720\u00B0 SPIN", L"Full spin recovery or 360\u00B0 entry",L"+1,600", SkillIcon::Spin360,       TricksFilter::ProxStunt,  &DriftRecords::spins360        },
        { L"DONUT / DOUBLE",   L"Tight circular skid rings (chain for Double)",   L"+850",   SkillIcon::Donut,         TricksFilter::ProxStunt,  &DriftRecords::donuts          },
        { L"J-TURN",           L"Reverse fast then whip 180\u00B0 into forward",  L"+800",   SkillIcon::JTurn,         TricksFilter::ProxStunt,  &DriftRecords::jTurns          },
        { L"TWO WHEELS",       L"Balance car on two wheels over curb/corner",     L"+650",   SkillIcon::TwoWheels,     TricksFilter::ProxStunt,  &DriftRecords::twoWheels       },
    };
    return kCatalog;
}

inline std::vector<const TrickCatalogEntry*> FilterTricks(TricksFilter f) {
    std::vector<const TrickCatalogEntry*> out;
    for (const auto& e : GetTrickCatalog()) {
        if (f == TricksFilter::All || e.category == f) out.push_back(&e);
    }
    return out;
}

inline HubActionResult DispatchHubClick(HubBtnId id, HubUiState& ui, Config& cfg, DriftRecords& rec) {
    HubActionResult r{};
    if (id == HubBtnId::None) return r;
    r.uiDirty = true;

    auto flash = [&](const wchar_t* msg) {
        ui.statusMsg    = msg;
        ui.statusFlashT = 2.6f;
    };

    switch (id) {
        case HubBtnId::Close:
            r.closeRequested = true;
            break;
        case HubBtnId::QuickHudToggle:
        case HubBtnId::ToggleHud:
            ui.hudEnabled      = !ui.hudEnabled;
            cfg.enabled        = ui.hudEnabled;
            r.hudToggleChanged = true;
            r.configChanged    = true;
            flash(ui.hudEnabled ? L"DRIFT HUD ENABLED" : L"DRIFT HUD DISABLED");
            break;

        case HubBtnId::TabOverview: ui.tab = HubTab::Overview; break;
        case HubBtnId::TabTricks:   ui.tab = HubTab::Tricks;   break;
        case HubBtnId::TabRanks:    ui.tab = HubTab::Ranks;    break;
        case HubBtnId::TabSettings: ui.tab = HubTab::Settings; break;

        case HubBtnId::DemoPreview:
            r.demoRequested  = true;
            r.closeRequested = true;
            break;
        case HubBtnId::TestSound:
            r.testSound = true;
            flash(L"PLAYING FORZA CHIME PREVIEW");
            break;
        case HubBtnId::ResetSession:
            rec.ResetSession();
            flash(L"SESSION STATS CLEARED");
            break;

        case HubBtnId::FilterAll:        ui.tricksFilter = TricksFilter::All;        ui.tricksPage = 0; break;
        case HubBtnId::FilterInitiation: ui.tricksFilter = TricksFilter::Initiation; ui.tricksPage = 0; break;
        case HubBtnId::FilterFlowAngle:  ui.tricksFilter = TricksFilter::FlowAngle;  ui.tricksPage = 0; break;
        case HubBtnId::FilterProxStunt:  ui.tricksFilter = TricksFilter::ProxStunt;  ui.tricksPage = 0; break;
        case HubBtnId::TricksPrevPage:   ui.tricksPage = std::max(0, ui.tricksPage - 1); break;
        case HubBtnId::TricksNextPage: {
            int count   = static_cast<int>(FilterTricks(ui.tricksFilter).size());
            int maxPage = std::max(0, (count - 1) / 8);
            ui.tricksPage = std::min(maxPage, ui.tricksPage + 1);
            break;
        }

        case HubBtnId::ThemeGold:    cfg.theme = HudTheme::FH6Gold;    r.configChanged = true; flash(L"THEME: FH6 GOLD"); break;
        case HubBtnId::ThemeCrimson: cfg.theme = HudTheme::FH6Crimson; r.configChanged = true; flash(L"THEME: CRIMSON TOUGE"); break;
        case HubBtnId::ThemeClean:   cfg.theme = HudTheme::FH6Clean;   r.configChanged = true; flash(L"THEME: CLEAN MINIMAL"); break;

        case HubBtnId::ScaleDown:
            cfg.hudScale = std::max(0.65f, std::round((cfg.hudScale - 0.05f) * 20.0f) / 20.0f);
            r.configChanged = true;
            break;
        case HubBtnId::ScaleUp:
            cfg.hudScale = std::min(1.50f, std::round((cfg.hudScale + 0.05f) * 20.0f) / 20.0f);
            r.configChanged = true;
            break;

        case HubBtnId::ToggleAngle:       cfg.showAngle         = !cfg.showAngle;         r.configChanged = true; break;
        case HubBtnId::ToggleGrade:       cfg.showGrade         = !cfg.showGrade;         r.configChanged = true; break;
        case HubBtnId::ToggleDistance:    cfg.showDistance      = !cfg.showDistance;      r.configChanged = true; break;
        case HubBtnId::TogglePbBadge:     cfg.showPbBadge       = !cfg.showPbBadge;       r.configChanged = true; break;
        case HubBtnId::ToggleSound:       cfg.soundEnabled      = !cfg.soundEnabled;      r.configChanged = true; break;
        case HubBtnId::VolDown:
            cfg.soundVolume = std::max(0.0f, std::round((cfg.soundVolume - 0.05f) * 20.0f) / 20.0f);
            r.configChanged = true;
            r.testSound     = true;
            break;
        case HubBtnId::VolUp:
            cfg.soundVolume = std::min(1.0f, std::round((cfg.soundVolume + 0.05f) * 20.0f) / 20.0f);
            r.configChanged = true;
            r.testSound     = true;
            break;
        case HubBtnId::ToggleCrashBreak:  cfg.crashBreakEnabled = !cfg.crashBreakEnabled; r.configChanged = true; break;
        case HubBtnId::SensForgiving:     cfg.crashSensitivity  = 0.65f; r.configChanged = true; flash(L"CRASH: FORGIVING"); break;
        case HubBtnId::SensBalanced:      cfg.crashSensitivity  = 1.00f; r.configChanged = true; flash(L"CRASH: BALANCED"); break;
        case HubBtnId::SensStrict:        cfg.crashSensitivity  = 1.45f; r.configChanged = true; flash(L"CRASH: STRICT"); break;
        case HubBtnId::ToggleExtraSkills: cfg.enableExtraSkills = !cfg.enableExtraSkills; r.configChanged = true; break;
        case HubBtnId::ToggleCashReward:  cfg.cashRewardEnabled = !cfg.cashRewardEnabled; r.configChanged = true; break;

        case HubBtnId::ResetCareer:
            if (ui.resetArmTimer > 0.0f) {
                rec.ResetAll();
                ui.resetArmTimer = 0.0f;
                r.recordsChanged = true;
                flash(L"ALL CAREER RECORDS RESET");
            } else {
                ui.resetArmTimer = 4.0f;
                flash(L"CLICK AGAIN WITHIN 4s TO CONFIRM RESET");
            }
            break;

        default: break;
    }
    return r;
}

} // namespace hdrift
