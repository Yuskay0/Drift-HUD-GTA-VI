#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <share.h>

namespace hdrift {

// ============================================================================
// Thread-safe logger (creates zero files when debug_log = false)
// ============================================================================
class Logger {
public:
    void Open(const std::wstring& path, bool enabled) {
        std::lock_guard<std::mutex> lock(mtx_);
        path_ = path;
        enabled_ = enabled;
        if (file_) {
            fclose(file_);
            file_ = nullptr;
        }
        if (enabled_ && !path_.empty()) {
            file_ = _wfsopen(path_.c_str(), L"w", _SH_DENYNO);
        }
    }

    void SetEnabled(bool enabled) {
        std::lock_guard<std::mutex> lock(mtx_);
        enabled_ = enabled;
        if (enabled_ && !file_ && !path_.empty()) {
            file_ = _wfsopen(path_.c_str(), L"a", _SH_DENYNO);
        } else if (!enabled_ && file_) {
            fclose(file_);
            file_ = nullptr;
        }
    }

    void Close() {
        std::lock_guard<std::mutex> lock(mtx_);
        if (file_) {
            fclose(file_);
            file_ = nullptr;
        }
    }

    void Printf(const char* fmt, ...) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!enabled_ || !file_) return;
        DWORD tick = GetTickCount();
        fprintf(file_, "[%u] ", static_cast<unsigned>(tick));
        va_list ap;
        va_start(ap, fmt);
        vfprintf(file_, fmt, ap);
        va_end(ap);
        fputc('\n', file_);
        fflush(file_);
    }

private:
    std::mutex mtx_;
    std::wstring path_;
    FILE* file_ = nullptr;
    bool enabled_ = false;
};

// ============================================================================
// Asynchronous Background Atomic File Writer (ZERO disk I/O on game thread!)
// ============================================================================
class AsyncFileWriter {
public:
    void Start() {
        if (running_.exchange(true, std::memory_order_acq_rel)) return;
        worker_ = std::thread([this]() { Loop(); });
    }

    void Stop(bool fastExit = false) {
        if (!running_.exchange(false, std::memory_order_acq_rel)) return;
        cv_.notify_all();
        if (worker_.joinable()) {
            if (fastExit) worker_.detach();
            else worker_.join();
        }
    }

    void Enqueue(const std::wstring& path, std::string content) {
        if (path.empty()) return;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            // Coalesce multiple updates to the same file so disk stays super quiet
            for (auto& j : queue_) {
                if (j.first == path) {
                    j.second = std::move(content);
                    cv_.notify_one();
                    return;
                }
            }
            queue_.emplace_back(path, std::move(content));
        }
        cv_.notify_one();
    }

private:
    static void WriteAtomicNoFlush(const std::wstring& path, const std::string& data) {
        std::wstring tmp = path + L".tmp";
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            if (!f.is_open()) return;
            f.write(data.data(), static_cast<std::streamsize>(data.size()));
        }
        // Atomic rename WITHOUT MOVEFILE_WRITE_THROUGH so NTFS never stalls the system
        MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
    }

    void Loop() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        while (true) {
            std::vector<std::pair<std::wstring, std::string>> batch;
            {
                std::unique_lock<std::mutex> lk(mtx_);
                cv_.wait(lk, [this]() { return !queue_.empty() || !running_.load(std::memory_order_acquire); });
                if (queue_.empty() && !running_.load(std::memory_order_acquire)) break;
                batch.swap(queue_);
            }
            for (const auto& item : batch) {
                WriteAtomicNoFlush(item.first, item.second);
            }
        }
    }

    std::atomic<bool> running_{ false };
    std::thread worker_;
    std::mutex mtx_;
    std::condition_variable cv_;
    std::vector<std::pair<std::wstring, std::string>> queue_;
};

// ============================================================================
// String / Path / Key / Number formatting helpers
// ============================================================================
inline std::wstring GetModuleDirectory(HMODULE mod) {
    wchar_t buf[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(mod, buf, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return L".";
    std::wstring s(buf, len);
    size_t pos = s.find_last_of(L"\\/");
    return (pos == std::wstring::npos) ? L"." : s.substr(0, pos);
}

inline std::string Trim(std::string s) {
    auto is_ws = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && is_ws(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

inline std::string ToLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline int ParseVirtualKey(const std::string& name, int fallback) {
    std::string s = ToLower(Trim(name));
    if (s.empty() || s == "none" || s == "off") return 0;
    if (s.size() >= 2 && s[0] == 'f') {
        int n = atoi(s.c_str() + 1);
        if (n >= 1 && n <= 24) return VK_F1 + (n - 1);
    }
    if (s.size() == 1 && s[0] >= 'a' && s[0] <= 'z') return 'A' + (s[0] - 'a');
    if (s.size() == 1 && s[0] >= '0' && s[0] <= '9') return '0' + (s[0] - '0');
    if (s == "insert" || s == "ins") return VK_INSERT;
    if (s == "delete" || s == "del") return VK_DELETE;
    if (s == "home") return VK_HOME;
    if (s == "end") return VK_END;
    if (s == "pageup" || s == "pgup") return VK_PRIOR;
    if (s == "pagedown" || s == "pgdn") return VK_NEXT;
    if (s == "pause") return VK_PAUSE;
    if (s == "scrolllock") return VK_SCROLL;
    if (s.rfind("0x", 0) == 0) {
        return static_cast<int>(strtol(s.c_str() + 2, nullptr, 16));
    }
    int num = atoi(s.c_str());
    return num > 0 ? num : fallback;
}

inline std::string VirtualKeyToName(int vk) {
    if (vk <= 0) return "none";
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    if (vk >= 'A' && vk <= 'Z') return std::string(1, static_cast<char>(vk));
    if (vk >= '0' && vk <= '9') return std::string(1, static_cast<char>(vk));
    if (vk == VK_HOME) return "Home";
    if (vk == VK_END)  return "End";
    if (vk == VK_PRIOR) return "PageUp";
    if (vk == VK_NEXT)  return "PageDown";
    char buf[16];
    snprintf(buf, sizeof(buf), "0x%X", vk);
    return buf;
}

inline std::wstring FormatWithCommas(int64_t val) {
    bool neg = val < 0;
    uint64_t u = neg ? static_cast<uint64_t>(-val) : static_cast<uint64_t>(val);
    std::wstring raw = std::to_wstring(u);
    std::wstring out;
    out.reserve(raw.size() + raw.size() / 3 + 2);
    if (neg) out.push_back(L'-');
    size_t len = raw.size();
    for (size_t i = 0; i < len; ++i) {
        if (i > 0 && ((len - i) % 3 == 0)) out.push_back(L',');
        out.push_back(raw[i]);
    }
    return out;
}

inline std::wstring FormatCompactScore(int64_t val) {
    if (val >= 1000000000LL) {
        wchar_t buf[32];
        swprintf_s(buf, L"%.2fB", static_cast<double>(val) / 1e9);
        return buf;
    }
    if (val >= 10000000LL) {
        wchar_t buf[32];
        swprintf_s(buf, L"%.2fM", static_cast<double>(val) / 1e6);
        return buf;
    }
    return FormatWithCommas(val);
}

inline std::wstring FormatDistance(double meters) {
    wchar_t buf[32];
    if (meters >= 1000.0) {
        swprintf_s(buf, L"%.2f km", meters / 1000.0);
    } else {
        swprintf_s(buf, L"%d m", static_cast<int>(std::llround(std::max(0.0, meters))));
    }
    return buf;
}

// ============================================================================
// Lightweight flat TOML reader
// ============================================================================
class SimpleToml {
public:
    bool Load(const std::wstring& path) {
        entries_.clear();
        std::ifstream f(path);
        if (!f.is_open()) return false;
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.size() >= 3 &&
                static_cast<unsigned char>(line[0]) == 0xEF &&
                static_cast<unsigned char>(line[1]) == 0xBB &&
                static_cast<unsigned char>(line[2]) == 0xBF) {
                line.erase(0, 3);
            }
            bool in_q = false;
            for (size_t i = 0; i < line.size(); ++i) {
                if (line[i] == '"') in_q = !in_q;
                else if (line[i] == '#' && !in_q) {
                    line.resize(i);
                    break;
                }
            }
            line = Trim(line);
            if (line.empty() || line[0] == '[') continue;
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = ToLower(Trim(line.substr(0, eq)));
            std::string val = Trim(line.substr(eq + 1));
            if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }
            entries_.push_back({key, val});
        }
        return true;
    }

    bool GetBool(const char* key, bool def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                std::string v = ToLower(kv.second);
                if (v == "true" || v == "1" || v == "yes" || v == "on") return true;
                if (v == "false" || v == "0" || v == "no" || v == "off") return false;
            }
        }
        return def;
    }

    float GetFloat(const char* key, float def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                char* endp = nullptr;
                float v = strtof(kv.second.c_str(), &endp);
                if (endp && endp != kv.second.c_str() && std::isfinite(v)) return v;
            }
        }
        return def;
    }

    int GetInt(const char* key, int def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                char* endp = nullptr;
                long v = strtol(kv.second.c_str(), &endp, 10);
                if (endp && endp != kv.second.c_str()) return static_cast<int>(v);
            }
        }
        return def;
    }

    int64_t GetInt64(const char* key, int64_t def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                char* endp = nullptr;
                long long v = _strtoi64(kv.second.c_str(), &endp, 10);
                if (endp && endp != kv.second.c_str()) return static_cast<int64_t>(v);
            }
        }
        return def;
    }

    double GetDouble(const char* key, double def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) {
                char* endp = nullptr;
                double v = strtod(kv.second.c_str(), &endp);
                if (endp && endp != kv.second.c_str() && std::isfinite(v)) return v;
            }
        }
        return def;
    }

    std::string GetString(const char* key, const char* def) const {
        std::string k = ToLower(key);
        for (const auto& kv : entries_) {
            if (kv.first == k) return kv.second;
        }
        return def;
    }

private:
    std::vector<std::pair<std::string, std::string>> entries_;
};

// ============================================================================
// Theme enum & Mod Config (v3.0 — live editable from F2 Hub!)
// ============================================================================
enum class HudTheme : int {
    FH6Gold    = 0,
    FH6Crimson = 1,
    FH6Clean   = 2
};

inline const char* ThemeKeyName(HudTheme th) {
    switch (th) {
        case HudTheme::FH6Crimson: return "fh6_crimson";
        case HudTheme::FH6Clean:   return "fh6_clean";
        default:                   return "fh6_gold";
    }
}

inline const wchar_t* ThemeDisplayName(HudTheme th) {
    switch (th) {
        case HudTheme::FH6Crimson: return L"CRIMSON TOUGE";
        case HudTheme::FH6Clean:   return L"CLEAN MINIMAL";
        default:                   return L"FH6 GOLD";
    }
}

struct Config {
    bool enabled = true;
    bool debugLog = false;

    // Visuals
    HudTheme theme = HudTheme::FH6Gold;
    float hudX = 0.50f;
    float hudY = 0.080f;
    float hudScale = 1.0f;
    float hudOpacity = 1.0f;
    bool showAngle = true;
    bool showGrade = true;
    bool showDistance = true;
    bool showPbBadge = true;

    // Drift & Skill tuning
    float minSpeedKmh = 18.0f;
    float minAngleDeg = 12.0f;
    float maxAngleDeg = 82.0f;
    float graceSeconds = 3.2f;
    float maxMultiplier = 5.0f;
    float scoreMultiplier = 1.0f;
    bool allowBikes = true;
    bool enableExtraSkills = true;
    bool crashBreakEnabled = true;
    float crashSensitivity = 1.0f;

    // Audio (crisp Forza glass chimes — quiet & refined default)
    bool soundEnabled = true;
    float soundVolume = 0.22f;

    // Optional Story Cash Reward (off by default)
    bool cashRewardEnabled = false;
    int cashPer1000Points = 10;

    // Hotkeys (F2 opens interactive Hub; F3 disabled by default to prevent accidental HUD off!)
    int toggleStatsVk  = VK_F2;
    int toggleHudVk    = 0;     // "none" by default — toggle HUD inside F2 -> Settings!
    int reloadConfigVk = 0;

    void LoadFrom(const std::wstring& path) {
        SimpleToml t;
        if (!t.Load(path)) return;

        enabled           = t.GetBool("enabled", enabled);
        debugLog          = t.GetBool("debug_log", debugLog);

        std::string th    = ToLower(t.GetString("theme", "fh6_gold"));
        if (th == "fh6_crimson" || th == "crimson" || th == "japan" || th == "touge") {
            theme = HudTheme::FH6Crimson;
        } else if (th == "fh6_clean" || th == "clean" || th == "minimal") {
            theme = HudTheme::FH6Clean;
        } else {
            theme = HudTheme::FH6Gold;
        }

        hudX              = std::clamp(t.GetFloat("hud_x", hudX), 0.15f, 0.85f);
        hudY              = std::clamp(t.GetFloat("hud_y", hudY), 0.01f, 0.80f);
        hudScale          = std::clamp(t.GetFloat("hud_scale", hudScale), 0.60f, 1.60f);
        hudOpacity        = std::clamp(t.GetFloat("hud_opacity", hudOpacity), 0.20f, 1.0f);
        showAngle         = t.GetBool("show_angle", showAngle);
        showGrade         = t.GetBool("show_grade", showGrade);
        showDistance      = t.GetBool("show_distance", showDistance);
        showPbBadge       = t.GetBool("show_pb_badge", showPbBadge);

        minSpeedKmh       = std::clamp(t.GetFloat("min_speed_kmh", minSpeedKmh), 8.0f, 60.0f);
        minAngleDeg       = std::clamp(t.GetFloat("min_angle_deg", minAngleDeg), 6.0f, 30.0f);
        maxAngleDeg       = std::clamp(t.GetFloat("max_angle_deg", maxAngleDeg), 65.0f, 89.0f);
        graceSeconds      = std::clamp(t.GetFloat("grace_seconds", graceSeconds), 1.2f, 8.0f);
        maxMultiplier     = std::clamp(t.GetFloat("max_multiplier", maxMultiplier), 1.0f, 10.0f);
        scoreMultiplier   = std::clamp(t.GetFloat("score_multiplier", scoreMultiplier), 0.2f, 5.0f);
        allowBikes        = t.GetBool("allow_bikes", allowBikes);
        enableExtraSkills = t.GetBool("enable_extra_skills", enableExtraSkills);
        crashBreakEnabled = t.GetBool("crash_break_enabled", crashBreakEnabled);
        crashSensitivity  = std::clamp(t.GetFloat("crash_sensitivity", crashSensitivity), 0.35f, 2.5f);

        soundEnabled      = t.GetBool("sound_enabled", soundEnabled);
        soundVolume       = std::clamp(t.GetFloat("sound_volume", soundVolume), 0.0f, 1.0f);

        cashRewardEnabled = t.GetBool("cash_reward_enabled", cashRewardEnabled);
        cashPer1000Points = std::clamp(t.GetInt("cash_per_1000_points", cashPer1000Points), 1, 5000);

        toggleStatsVk     = ParseVirtualKey(t.GetString("toggle_stats_key", "F2"), VK_F2);
        toggleHudVk       = ParseVirtualKey(t.GetString("toggle_hud_key", "none"), 0);
        reloadConfigVk    = ParseVirtualKey(t.GetString("reload_config_key", "none"), 0);
    }

    std::string SerializeToml() const {
        char buf[4096];
        snprintf(buf, sizeof(buf),
            "# =============================================================================\n"
            "# Horizon Drift v1.0 for GTA VI (Build 1.0.2.1 — VODKA / VISE / ViceHook)\n"
            "# Author: Yuskay0\n"
            "# Tip: Most settings can be changed live in-game inside the F2 Hub!\n"
            "# =============================================================================\n\n"
            "[general]\n"
            "enabled = %s\n"
            "debug_log = %s\n\n"
            "[visual]\n"
            "# Themes: \"fh6_gold\", \"fh6_crimson\", \"fh6_clean\"\n"
            "theme = \"%s\"\n"
            "hud_x = %.3f\n"
            "hud_y = %.3f\n"
            "hud_scale = %.2f\n"
            "hud_opacity = %.2f\n"
            "show_angle = %s\n"
            "show_grade = %s\n"
            "show_distance = %s\n"
            "show_pb_badge = %s\n\n"
            "[scoring]\n"
            "min_speed_kmh = %.1f\n"
            "min_angle_deg = %.1f\n"
            "max_angle_deg = %.1f\n"
            "grace_seconds = %.1f\n"
            "max_multiplier = %.1f\n"
            "score_multiplier = %.2f\n"
            "allow_bikes = %s\n"
            "enable_extra_skills = %s\n"
            "crash_break_enabled = %s\n"
            "crash_sensitivity = %.2f\n\n"
            "[audio]\n"
            "sound_enabled = %s\n"
            "sound_volume = %.2f\n\n"
            "[rewards]\n"
            "cash_reward_enabled = %s\n"
            "cash_per_1000_points = %d\n\n"
            "[hotkeys]\n"
            "# F2 opens interactive Drift Hub (Stats, Tricks, Ranks & Settings)\n"
            "# toggle_hud_key defaults to \"none\" (toggle HUD cleanly inside F2 -> Settings!)\n"
            "toggle_stats_key = \"%s\"\n"
            "toggle_hud_key = \"%s\"\n"
            "reload_config_key = \"%s\"\n",
            enabled ? "true" : "false",
            debugLog ? "true" : "false",
            ThemeKeyName(theme),
            hudX, hudY, hudScale, hudOpacity,
            showAngle ? "true" : "false",
            showGrade ? "true" : "false",
            showDistance ? "true" : "false",
            showPbBadge ? "true" : "false",
            minSpeedKmh, minAngleDeg, maxAngleDeg, graceSeconds, maxMultiplier, scoreMultiplier,
            allowBikes ? "true" : "false",
            enableExtraSkills ? "true" : "false",
            crashBreakEnabled ? "true" : "false",
            crashSensitivity,
            soundEnabled ? "true" : "false",
            soundVolume,
            cashRewardEnabled ? "true" : "false",
            cashPer1000Points,
            VirtualKeyToName(toggleStatsVk).c_str(),
            VirtualKeyToName(toggleHudVk).c_str(),
            VirtualKeyToName(reloadConfigVk).c_str());
        return std::string(buf);
    }
};

// ============================================================================
// 12-Tier Career Drift Rank Progression & 8-Tier Chain Grade Scale
// ============================================================================
struct CareerRankDef {
    const wchar_t* roman;
    const wchar_t* title;
    int64_t        minPoints;
};

static constexpr int kCareerRankCount = 12;
static constexpr CareerRankDef kCareerRanks[kCareerRankCount] = {
    { L"I",    L"STREET ROOKIE",      0LL        },
    { L"II",   L"PARKING LOT SLIDER", 10000LL    },
    { L"III",  L"CLUB DRIFTER",       35000LL    },
    { L"IV",   L"MIDNIGHT RUNNER",    100000LL   },
    { L"V",    L"TOUGE CHASER",       250000LL   },
    { L"VI",   L"STREET ACE",         550000LL   },
    { L"VII",  L"PRO AMATEUR",        1100000LL  },
    { L"VIII", L"FORMULA PRO",        2200000LL  },
    { L"IX",   L"D1 MASTER",          4000000LL  },
    { L"X",    L"DRIFT KING",         7500000LL  },
    { L"XI",   L"APEX PHANTOM",       14000000LL },
    { L"XII",  L"HORIZON LEGEND",     25000000LL },
};

// ============================================================================
// Persistent Career & Session Drift Records (20+ tracked pro techniques!)
// ============================================================================
struct DriftRecords {
    // Persistent all-time totals
    int64_t bestChain         = 0;
    int64_t totalBanked       = 0;
    int64_t chainsBanked      = 0;
    int64_t chainsBroken      = 0;
    double  totalDriftMeters  = 0.0;
    double  longestDriftMeters= 0.0;
    float   longestDriftSec   = 0.0f;
    float   maxAngleDeg       = 0.0f;
    float   maxDriftSpeedKmh  = 0.0f;
    int64_t highestManjiLink  = 0;

    // Pro technique career counters (all 18 key skill categories!)
    int64_t backwardEntries   = 0;
    int64_t feintEntries      = 0;
    int64_t brakeDrifts       = 0;
    int64_t powerOvers        = 0;
    int64_t clutchKicks       = 0;
    int64_t wallTaps          = 0;
    int64_t transitions       = 0;
    int64_t manjiChains       = 0;
    int64_t chokuDoris        = 0;
    int64_t figureEights      = 0;
    int64_t extremeAngles     = 0;
    int64_t hyperDrifts       = 0;
    int64_t driftPasses       = 0;
    int64_t splitGaps         = 0;
    int64_t oncomingDrifts    = 0;
    int64_t closeShaves       = 0;
    int64_t doorToDoors       = 0;
    int64_t threadNeedles     = 0;
    int64_t drifts180         = 0;
    int64_t longSlides        = 0;
    int64_t untouchables      = 0;
    int64_t spins360          = 0;
    int64_t donuts            = 0;
    int64_t jTurns            = 0;
    int64_t twoWheels         = 0;
    int64_t driftLandings     = 0;

    // Live current-session stats (resettable in F2 Hub)
    int64_t sessionBestChain  = 0;
    int64_t sessionBanked     = 0;
    int64_t lastBankedChain   = 0;
    int64_t sessionChains     = 0;
    double  sessionMeters     = 0.0;

    static int CareerRankIndex(int64_t totalPts) {
        int idx = 0;
        for (int i = 0; i < kCareerRankCount; ++i) {
            if (totalPts >= kCareerRanks[i].minPoints) idx = i;
        }
        return idx;
    }

    static const wchar_t* DriverRankTitle(int64_t totalPts) {
        return kCareerRanks[CareerRankIndex(totalPts)].title;
    }

    static const wchar_t* ChainGradeLabel(int64_t chainTotal) {
        if (chainTotal >= 250000LL) return L"GOD";
        if (chainTotal >= 140000LL) return L"PRO";
        if (chainTotal >= 80000LL)  return L"S+";
        if (chainTotal >= 40000LL)  return L"S";
        if (chainTotal >= 18000LL)  return L"A";
        if (chainTotal >= 7500LL)   return L"B";
        if (chainTotal >= 2500LL)   return L"C";
        return L"D";
    }

    void ResetSession() {
        sessionBestChain = 0;
        sessionBanked    = 0;
        lastBankedChain  = 0;
        sessionChains    = 0;
        sessionMeters    = 0.0;
    }

    void ResetAll() {
        *this = DriftRecords{};
    }

    void Load(const std::wstring& path) {
        SimpleToml t;
        if (!t.Load(path)) return;
        bestChain          = std::max<int64_t>(0, t.GetInt64("best_chain", 0));
        totalBanked        = std::max<int64_t>(0, t.GetInt64("total_banked", 0));
        chainsBanked       = std::max<int64_t>(0, t.GetInt64("chains_banked", 0));
        chainsBroken       = std::max<int64_t>(0, t.GetInt64("chains_broken", 0));
        totalDriftMeters   = std::max(0.0, t.GetDouble("total_drift_meters", 0.0));
        longestDriftMeters = std::max(0.0, t.GetDouble("longest_drift_meters", 0.0));
        longestDriftSec    = std::max(0.0f, t.GetFloat("longest_drift_sec", 0.0f));
        maxAngleDeg        = std::clamp(t.GetFloat("max_angle_deg", 0.0f), 0.0f, 145.0f);
        maxDriftSpeedKmh   = std::max(0.0f, t.GetFloat("max_drift_speed_kmh", 0.0f));
        highestManjiLink   = std::max<int64_t>(0, t.GetInt64("highest_manji_link", 0));

        backwardEntries    = std::max<int64_t>(0, t.GetInt64("backward_entries", 0));
        feintEntries       = std::max<int64_t>(0, t.GetInt64("feint_entries", 0));
        brakeDrifts        = std::max<int64_t>(0, t.GetInt64("brake_drifts", 0));
        powerOvers         = std::max<int64_t>(0, t.GetInt64("power_overs", 0));
        clutchKicks        = std::max<int64_t>(0, t.GetInt64("clutch_kicks", 0));
        wallTaps           = std::max<int64_t>(0, t.GetInt64("wall_taps", 0));
        transitions        = std::max<int64_t>(0, t.GetInt64("transitions", 0));
        manjiChains        = std::max<int64_t>(0, t.GetInt64("manji_chains", 0));
        chokuDoris         = std::max<int64_t>(0, t.GetInt64("choku_doris", 0));
        figureEights       = std::max<int64_t>(0, t.GetInt64("figure_eights", 0));
        extremeAngles      = std::max<int64_t>(0, t.GetInt64("extreme_angles", 0));
        hyperDrifts        = std::max<int64_t>(0, t.GetInt64("hyper_drifts", 0));
        driftPasses        = std::max<int64_t>(0, t.GetInt64("drift_passes", 0));
        splitGaps          = std::max<int64_t>(0, t.GetInt64("split_gaps", 0));
        oncomingDrifts     = std::max<int64_t>(0, t.GetInt64("oncoming_drifts", 0));
        closeShaves        = std::max<int64_t>(0, t.GetInt64("close_shaves", 0));
        doorToDoors        = std::max<int64_t>(0, t.GetInt64("door_to_doors", 0));
        threadNeedles      = std::max<int64_t>(0, t.GetInt64("thread_needles", 0));
        drifts180          = std::max<int64_t>(0, t.GetInt64("drifts_180", 0));
        longSlides         = std::max<int64_t>(0, t.GetInt64("long_slides", 0));
        untouchables       = std::max<int64_t>(0, t.GetInt64("untouchables", 0));
        spins360           = std::max<int64_t>(0, t.GetInt64("spins_360", 0));
        donuts             = std::max<int64_t>(0, t.GetInt64("donuts", 0));
        jTurns             = std::max<int64_t>(0, t.GetInt64("j_turns", 0));
        twoWheels          = std::max<int64_t>(0, t.GetInt64("two_wheels", 0));
        driftLandings      = std::max<int64_t>(0, t.GetInt64("drift_landings", 0));
    }

    std::string Serialize() const {
        std::ostringstream f;
        f << "# Horizon Drift v3 - Career Records & Telemetry (auto-generated)\n";
        f << "best_chain = " << bestChain << "\n";
        f << "total_banked = " << totalBanked << "\n";
        f << "chains_banked = " << chainsBanked << "\n";
        f << "chains_broken = " << chainsBroken << "\n";
        f << "total_drift_meters = " << totalDriftMeters << "\n";
        f << "longest_drift_meters = " << longestDriftMeters << "\n";
        f << "longest_drift_sec = " << longestDriftSec << "\n";
        f << "max_angle_deg = " << maxAngleDeg << "\n";
        f << "max_drift_speed_kmh = " << maxDriftSpeedKmh << "\n";
        f << "highest_manji_link = " << highestManjiLink << "\n";
        f << "backward_entries = " << backwardEntries << "\n";
        f << "feint_entries = " << feintEntries << "\n";
        f << "brake_drifts = " << brakeDrifts << "\n";
        f << "power_overs = " << powerOvers << "\n";
        f << "clutch_kicks = " << clutchKicks << "\n";
        f << "wall_taps = " << wallTaps << "\n";
        f << "transitions = " << transitions << "\n";
        f << "manji_chains = " << manjiChains << "\n";
        f << "choku_doris = " << chokuDoris << "\n";
        f << "figure_eights = " << figureEights << "\n";
        f << "extreme_angles = " << extremeAngles << "\n";
        f << "hyper_drifts = " << hyperDrifts << "\n";
        f << "drift_passes = " << driftPasses << "\n";
        f << "split_gaps = " << splitGaps << "\n";
        f << "oncoming_drifts = " << oncomingDrifts << "\n";
        f << "close_shaves = " << closeShaves << "\n";
        f << "door_to_doors = " << doorToDoors << "\n";
        f << "thread_needles = " << threadNeedles << "\n";
        f << "drifts_180 = " << drifts180 << "\n";
        f << "long_slides = " << longSlides << "\n";
        f << "untouchables = " << untouchables << "\n";
        f << "spins_360 = " << spins360 << "\n";
        f << "donuts = " << donuts << "\n";
        f << "j_turns = " << jTurns << "\n";
        f << "two_wheels = " << twoWheels << "\n";
        f << "drift_landings = " << driftLandings << "\n";
        return f.str();
    }
};

} // namespace hdrift
