#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <cmath>
#include "hd_common.hpp"

namespace hdrift {

// ============================================================================
// GTA VI 1.0.2.1 fundamental native types (verified via game_scarlett_master.exe)
// ============================================================================
struct EntityHandle {
    uint64_t lo = 0;
    uint64_t hi = 0;

    bool IsValid() const { return lo != 0 || hi != 0; }
    bool operator==(const EntityHandle& o) const { return lo == o.lo && hi == o.hi; }
    bool operator!=(const EntityHandle& o) const { return !(*this == o); }
};

struct Vec3f {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;

    float LengthSq2D() const { return x * x + y * y; }
    float Length2D() const { return std::sqrt(LengthSq2D()); }
    float Length3D() const { return std::sqrt(x * x + y * y + z * z); }
    float Dot(const Vec3f& o) const { return x * o.x + y * o.y + z * o.z; }
    float DistTo(const Vec3f& o) const {
        float dx = x - o.x, dy = y - o.y, dz = z - o.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    }
};

// ============================================================================
// Verified GTA VI 1.0.2.1 native hashes (profiles/natives.1.0.2.1.json)
// ============================================================================
namespace natives {
    static constexpr uint64_t PLAYER_PED_ID                      = 0x6471F11FF69D8A77ULL;
    static constexpr uint64_t IS_PLAYER_CONTROL_ON               = 0xBF3072E0CFFAE89EULL;
    static constexpr uint64_t IS_PLAYER_DEAD                     = 0x98670C68D163C034ULL;

    static constexpr uint64_t GET_VEHICLE_PED_IS_USING           = 0xE5D157829F6B52FEULL;

    static constexpr uint64_t DOES_ENTITY_EXIST                  = 0xD1F0E9882BD42914ULL;
    static constexpr uint64_t IS_ENTITY_A_VEHICLE                = 0xA03313B33C26950BULL;
    static constexpr uint64_t GET_ENTITY_MODEL                   = 0x6DEF2C9A2589560CULL;
    static constexpr uint64_t GET_ENTITY_SPEED                   = 0x5ACC207E04945AEFULL;
    static constexpr uint64_t GET_ENTITY_SPEED_VECTOR            = 0x95BE623A0D24F67EULL;
    static constexpr uint64_t GET_ENTITY_COORDS                  = 0x6C660BB25792A0F9ULL;
    static constexpr uint64_t GET_ENTITY_FORWARD_VECTOR          = 0xA44F6468DBED263FULL;
    static constexpr uint64_t GET_ENTITY_RIGHT_VECTOR            = 0x7704EFEB6CA5CF55ULL;
    static constexpr uint64_t GET_ENTITY_ROTATION_VELOCITY       = 0x9749C5EA51F1FB46ULL;
    static constexpr uint64_t HAS_ENTITY_COLLIDED_WITH_ANYTHING  = 0x38B06F0020E78AE1ULL;
    static constexpr uint64_t IS_ENTITY_DEAD                     = 0x18AFB44582A4E077ULL;
    static constexpr uint64_t IS_ENTITY_IN_AIR                   = 0xB68DFF497791C813ULL;
    static constexpr uint64_t IS_ENTITY_IN_WATER                 = 0x53BB98DC221A3EDAULL;
    static constexpr uint64_t IS_ENTITY_UPSIDEDOWN               = 0xBE5526B5EF621C25ULL;
    static constexpr uint64_t GET_ENTITY_HEIGHT_ABOVE_GROUND     = 0x5F709C16F2C4A451ULL;

    static constexpr uint64_t GET_DRIVER_OF_VEHICLE              = 0x9C8175D8D69C4A3EULL;
    static constexpr uint64_t IS_VEHICLE_ON_ALL_WHEELS           = 0xD69AB11FF2A2EE6AULL;
    static constexpr uint64_t IS_VEHICLE_HANDBRAKE_ON            = 0x2BDACD959D4223F0ULL;
    static constexpr uint64_t GET_VEHICLE_STEERING_ANGLE         = 0x44C7D18B3358FD04ULL;
    static constexpr uint64_t IS_VEHICLE_IN_BURNOUT              = 0x03F9F3B7C0AFD657ULL;
    static constexpr uint64_t IS_NITROUS_ACTIVE                  = 0x6A3A984C13B3B0E7ULL;
    static constexpr uint64_t GET_VEHICLE_BODY_HEALTH            = 0x81CC3E91BDEEC47AULL;
    static constexpr uint64_t GET_VEHICLE_ENGINE_HEALTH          = 0xBC4DDF7E6F240053ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_BICYCLE            = 0xD7CA5AE9D45F5198ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_BIKE               = 0xDEDA33888CCE42E0ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_BOAT               = 0xA48BC4EA86630383ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_CAR                = 0x53852E42645E00E9ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_HELI               = 0x6241EB3F464A92E9ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_PLANE              = 0x535078529427C5E3ULL;
    static constexpr uint64_t IS_THIS_MODEL_A_QUADBIKE           = 0xEAFCEB0E8164EABFULL;
    static constexpr uint64_t IS_THIS_MODEL_A_TRAIN              = 0x3E120E8B03F73707ULL;
    static constexpr uint64_t GET_CLOSEST_VEHICLE                = 0xC9BAE7E4AD0BA2FCULL;

    static constexpr uint64_t IS_CUTSCENE_PLAYING                = 0x5729033625EDA6F2ULL;
    static constexpr uint64_t IS_SCREEN_FADED_IN                 = 0x0430B50DC8065BD9ULL;
    static constexpr uint64_t DISABLE_CONTROL_ACTION             = 0xF863094301664992ULL;
}

// ============================================================================
// Pure-C SEH wrappers (strictly no C++ destructors inside __try blocks!)
// ============================================================================
namespace seh {

using NativeCallFn = uint64_t* (*)();
using NativeInitFn = void (*)(uint64_t);
using NativePushFn = void (*)(uint64_t);
using CreateTexFn  = int (*)(const void*, int, int);
using SetTexFn     = bool (*)(int, const void*, int, int);
using DrawImgFn    = void (*)(int, float, float, float, float, float);
using ReleaseTexFn = void (*)(int);
using GameInViewFn = bool (*)();
using MoneyAddFn   = bool (*)(int, int64_t);
using GetUiBridgeFn= int32_t (*)(void*, uint32_t);
using ViewportFn   = void (*)(void*, float*, float*);

inline bool SafeNativeInvoke(
    NativeInitFn fnInit, NativePushFn fnPush, NativeCallFn fnCall,
    uint64_t hash, const uint64_t* args, int argCount, uint64_t outRet[4]
) {
    outRet[0] = outRet[1] = outRet[2] = outRet[3] = 0;
    __try {
        fnInit(hash);
        for (int i = 0; i < argCount; ++i) {
            fnPush(args[i]);
        }
        uint64_t* res = fnCall();
        if (!res) return false;
        outRet[0] = res[0];
        outRet[1] = res[1];
        outRet[2] = res[2];
        outRet[3] = res[3];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline int SafeCreateTexture(CreateTexFn fn, const void* pbgra, int w, int h) {
    if (!fn || !pbgra) return 0;
    __try {
        return fn(pbgra, w, h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

inline bool SafeSetTexture(SetTexFn fn, int id, const void* pbgra, int w, int h) {
    if (!fn || id <= 0 || !pbgra) return false;
    __try {
        return fn(id, pbgra, w, h);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline void SafeDrawImage(DrawImgFn fn, int id, float x, float y, float w, float h, float alpha) {
    if (!fn || id <= 0) return;
    __try {
        fn(id, x, y, w, h, alpha);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

inline void SafeReleaseTexture(ReleaseTexFn fn, int id) {
    if (!fn || id <= 0) return;
    __try {
        fn(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

inline bool SafeGameInView(GameInViewFn fn) {
    if (!fn) return true;
    __try {
        return fn();
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

inline bool SafeMoneyAdd(MoneyAddFn fn, int64_t amount) {
    if (!fn || amount <= 0) return false;
    __try {
        return fn(0, amount);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline bool SafeQueryViseViewport(GetUiBridgeFn fnBridge, float* outW, float* outH) {
    if (!fnBridge || !outW || !outH) return false;
    __try {
        uint8_t buf[0xF0] = {};
        if (!fnBridge(buf, sizeof(buf))) return false;
        uint32_t sz = 0;
        std::memcpy(&sz, buf, 4);
        if (sz < 0xD8) return false;
        void* ctx = nullptr;
        ViewportFn fnVp = nullptr;
        std::memcpy(&ctx, buf + 0x08, sizeof(ctx));
        std::memcpy(&fnVp, buf + 0xD0, sizeof(fnVp));
        if (!fnVp) return false;
        float vw = 0.0f, vh = 0.0f;
        fnVp(ctx, &vw, &vh);
        if (vw >= 320.0f && vh >= 240.0f && vw <= 16384.0f && vh <= 16384.0f) {
            *outW = vw;
            *outH = vh;
            return true;
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace seh

// ============================================================================
// Dynamic ViceHook.dll + GTA VI 1.0.2.1 Native Bridge
// ============================================================================
class ViceHookBridge {
public:
    using ScriptRegisterFn   = void (*)(HMODULE, void(*)());
    using ScriptUnregisterFn = void (*)(HMODULE);
    using ScriptWaitFn       = void (*)(uint32_t);
    using NativeExistsFn     = bool (*)(uint64_t);

    bool TryBind(Logger& log) {
        HMODULE hVh = GetModuleHandleW(L"ViceHook.dll");
        if (!hVh) return false;

        fnScriptRegister_   = reinterpret_cast<ScriptRegisterFn>(GetProcAddress(hVh, "scriptRegister"));
        fnScriptUnregister_ = reinterpret_cast<ScriptUnregisterFn>(GetProcAddress(hVh, "scriptUnregister"));
        fnScriptWait_       = reinterpret_cast<ScriptWaitFn>(GetProcAddress(hVh, "scriptWait"));
        fnNativeInit_       = reinterpret_cast<seh::NativeInitFn>(GetProcAddress(hVh, "nativeInit"));
        fnNativePush64_     = reinterpret_cast<seh::NativePushFn>(GetProcAddress(hVh, "nativePush64"));
        fnNativeCall_       = reinterpret_cast<seh::NativeCallFn>(GetProcAddress(hVh, "nativeCall"));
        fnNativeExists_     = reinterpret_cast<NativeExistsFn>(GetProcAddress(hVh, "nativeExists"));

        fnCreateTex_        = reinterpret_cast<seh::CreateTexFn>(GetProcAddress(hVh, "createTextureFromPixels"));
        fnSetTex_           = reinterpret_cast<seh::SetTexFn>(GetProcAddress(hVh, "setTexturePixels"));
        fnDrawImage_        = reinterpret_cast<seh::DrawImgFn>(GetProcAddress(hVh, "drawImage"));
        fnReleaseTex_       = reinterpret_cast<seh::ReleaseTexFn>(GetProcAddress(hVh, "releaseTexture"));
        fnGameInView_       = reinterpret_cast<seh::GameInViewFn>(GetProcAddress(hVh, "gameInView"));
        fnMoneyAdd_         = reinterpret_cast<seh::MoneyAddFn>(GetProcAddress(hVh, "moneyAdd"));

        if (!fnScriptRegister_ || !fnScriptWait_ || !fnNativeInit_ || !fnNativePush64_ ||
            !fnNativeCall_ || !fnCreateTex_ || !fnSetTex_ || !fnDrawImage_) {
            log.Printf("vicehook: required exports missing in ViceHook.dll");
            return false;
        }

        // Optional VISE viewport query for exact ultrawide aspect ratio
        if (HMODULE hCore = GetModuleHandleW(L"vise_core.dll")) {
            fnViseUiBridge_ = reinterpret_cast<seh::GetUiBridgeFn>(
                GetProcAddress(hCore, "vise_core_get_ui_bridge"));
        }

        bound_ = true;
        log.Printf("vicehook: bound ViceHook.dll=%p (vise_bridge=%p)", hVh, fnViseUiBridge_);
        return true;
    }

    void ProbeOptionalNatives(Logger& log) {
        auto check = [&](uint64_t h) -> bool {
            if (!fnNativeExists_) return true;
            return fnNativeExists_(h);
        };
        hasHandbrake_       = check(natives::IS_VEHICLE_HANDBRAKE_ON);
        hasSteerAngle_      = check(natives::GET_VEHICLE_STEERING_ANGLE);
        hasBurnout_         = check(natives::IS_VEHICLE_IN_BURNOUT);
        hasNitrous_         = check(natives::IS_NITROUS_ACTIVE);
        hasClosestVeh_      = check(natives::GET_CLOSEST_VEHICLE);
        hasRotVel_          = check(natives::GET_ENTITY_ROTATION_VELOCITY);
        hasHeightAboveGnd_  = check(natives::GET_ENTITY_HEIGHT_ABOVE_GROUND);
        hasCutscene_        = check(natives::IS_CUTSCENE_PLAYING);
        hasScreenFadedIn_   = check(natives::IS_SCREEN_FADED_IN);
        hasControlOn_       = check(natives::IS_PLAYER_CONTROL_ON);
        hasPlayerDead_      = check(natives::IS_PLAYER_DEAD);
        hasDisableControl_  = check(natives::DISABLE_CONTROL_ACTION);

        log.Printf("natives: handbrake=%d steer=%d burnout=%d nitrous=%d closest=%d rotvel=%d",
            (int)hasHandbrake_, (int)hasSteerAngle_, (int)hasBurnout_,
            (int)hasNitrous_, (int)hasClosestVeh_, (int)hasRotVel_);
    }

    bool IsBound() const { return bound_; }

    void RegisterScript(HMODULE mod, void(*entry)()) {
        if (fnScriptRegister_) fnScriptRegister_(mod, entry);
    }
    void UnregisterScript(HMODULE mod) {
        if (fnScriptUnregister_) fnScriptUnregister_(mod);
    }
    void Wait(uint32_t ms) {
        if (fnScriptWait_) fnScriptWait_(ms);
    }

    // Texture / Overlay calls (PBGRA32 pixel format verified in ViceHook.dll!)
    int CreateTexture(const void* pbgra, int w, int h) {
        return seh::SafeCreateTexture(fnCreateTex_, pbgra, w, h);
    }
    bool UpdateTexture(int texId, const void* pbgra, int w, int h) {
        return seh::SafeSetTexture(fnSetTex_, texId, pbgra, w, h);
    }
    void DrawTexture(int texId, float x, float y, float w, float h, float alpha) {
        seh::SafeDrawImage(fnDrawImage_, texId, x, y, w, h, alpha);
    }
    void ReleaseTexture(int texId) {
        seh::SafeReleaseTexture(fnReleaseTex_, texId);
    }

    bool IsGameInView() {
        return seh::SafeGameInView(fnGameInView_);
    }

    bool AddCash(int64_t amount) {
        return seh::SafeMoneyAdd(fnMoneyAdd_, amount);
    }

    // Returns display aspect ratio (e.g. 1.7778 for 16:9, 2.3889 for 21:9)
    float GetViewportAspect() {
        float vw = 0.0f, vh = 0.0f;
        if (fnViseUiBridge_ && seh::SafeQueryViseViewport(fnViseUiBridge_, &vw, &vh)) {
            if (vh > 1.0f) return vw / vh;
        }
        HWND fg = GetForegroundWindow();
        if (fg) {
            DWORD pid = 0;
            GetWindowThreadProcessId(fg, &pid);
            if (pid == GetCurrentProcessId()) {
                RECT rc{};
                if (GetClientRect(fg, &rc) && (rc.right - rc.left) >= 320 && (rc.bottom - rc.top) >= 240) {
                    return static_cast<float>(rc.right - rc.left) / static_cast<float>(rc.bottom - rc.top);
                }
            }
        }
        return 16.0f / 9.0f;
    }

    // ========================================================================
    // Verified GTA VI 1.0.2.1 Native Wrappers
    // ========================================================================
    EntityHandle PlayerPedId() {
        uint64_t ret[4];
        if (!Call(natives::PLAYER_PED_ID, nullptr, 0, ret)) return {};
        return { ret[0], ret[1] };
    }

    bool IsPlayerControlOn() {
        if (!hasControlOn_) return true;
        uint64_t args[1] = { 0 };
        uint64_t ret[4];
        return Call(natives::IS_PLAYER_CONTROL_ON, args, 1, ret) ? (ret[0] != 0) : true;
    }

    bool IsPlayerDead() {
        if (!hasPlayerDead_) return false;
        uint64_t args[1] = { 0 };
        uint64_t ret[4];
        return Call(natives::IS_PLAYER_DEAD, args, 1, ret) ? (ret[0] != 0) : false;
    }

    bool IsCutscenePlaying() {
        if (!hasCutscene_) return false;
        uint64_t ret[4];
        return Call(natives::IS_CUTSCENE_PLAYING, nullptr, 0, ret) ? (ret[0] != 0) : false;
    }

    bool IsScreenFadedIn() {
        if (!hasScreenFadedIn_) return true;
        uint64_t ret[4];
        return Call(natives::IS_SCREEN_FADED_IN, nullptr, 0, ret) ? (ret[0] != 0) : true;
    }

    void DisableControlAction(int padGroup, int control, bool disable = true) {
        if (!hasDisableControl_) return;
        uint64_t args[3] = {
            static_cast<uint64_t>(padGroup),
            static_cast<uint64_t>(control),
            disable ? 1ULL : 0ULL
        };
        uint64_t ret[4];
        Call(natives::DISABLE_CONTROL_ACTION, args, 3, ret);
    }

    EntityHandle GetVehiclePedIsUsing(const EntityHandle& ped, bool includeEntering = false) {
        uint64_t args[3] = { ped.lo, ped.hi, includeEntering ? 1ULL : 0ULL };
        uint64_t ret[4];
        if (!Call(natives::GET_VEHICLE_PED_IS_USING, args, 3, ret)) return {};
        return { ret[0], ret[1] };
    }

    bool DoesEntityExist(const EntityHandle& e) {
        if (!e.IsValid()) return false;
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::DOES_ENTITY_EXIST, args, 2, ret) && (ret[0] != 0);
    }

    bool IsEntityAVehicle(const EntityHandle& e) {
        if (!e.IsValid()) return false;
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::IS_ENTITY_A_VEHICLE, args, 2, ret) && (ret[0] != 0);
    }

    uint64_t GetEntityModel(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::GET_ENTITY_MODEL, args, 2, ret) ? ret[0] : 0ULL;
    }

    float GetEntitySpeed(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::GET_ENTITY_SPEED, args, 2, ret) ? ReadFloat(ret[0]) : 0.0f;
    }

    // Verified: returns packed float[4] via vmovups xmmword ptr [ret], xmm0
    Vec3f GetEntitySpeedVector(const EntityHandle& e, bool relative) {
        uint64_t args[3] = { e.lo, e.hi, relative ? 1ULL : 0ULL };
        uint64_t ret[4];
        if (!Call(natives::GET_ENTITY_SPEED_VECTOR, args, 3, ret)) return {};
        return ReadPackedVec3(ret);
    }

    Vec3f GetEntityCoords(const EntityHandle& e) {
        uint64_t args[3] = { e.lo, e.hi, 1ULL };
        uint64_t ret[4];
        if (!Call(natives::GET_ENTITY_COORDS, args, 3, ret)) return {};
        return ReadPackedVec3(ret);
    }

    Vec3f GetEntityForwardVector(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        if (!Call(natives::GET_ENTITY_FORWARD_VECTOR, args, 2, ret)) return {};
        return ReadPackedVec3(ret);
    }

    Vec3f GetEntityRightVector(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        if (!Call(natives::GET_ENTITY_RIGHT_VECTOR, args, 2, ret)) return {};
        return ReadPackedVec3(ret);
    }

    Vec3f GetEntityRotationVelocity(const EntityHandle& e) {
        if (!hasRotVel_) return {};
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        if (!Call(natives::GET_ENTITY_ROTATION_VELOCITY, args, 2, ret)) return {};
        return ReadPackedVec3(ret);
    }

    bool HasEntityCollidedWithAnything(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::HAS_ENTITY_COLLIDED_WITH_ANYTHING, args, 2, ret) && (ret[0] != 0);
    }

    bool IsEntityDead(const EntityHandle& e) {
        if (!e.IsValid()) return false;
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::IS_ENTITY_DEAD, args, 2, ret) && (ret[0] != 0);
    }

    bool IsEntityInAir(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::IS_ENTITY_IN_AIR, args, 2, ret) && (ret[0] != 0);
    }

    bool IsEntityInWater(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::IS_ENTITY_IN_WATER, args, 2, ret) && (ret[0] != 0);
    }

    bool IsEntityUpsideDown(const EntityHandle& e) {
        uint64_t args[2] = { e.lo, e.hi };
        uint64_t ret[4];
        return Call(natives::IS_ENTITY_UPSIDEDOWN, args, 2, ret) && (ret[0] != 0);
    }

    float GetEntityHeightAboveGround(const EntityHandle& e) {
        if (!hasHeightAboveGnd_) return 0.0f;
        uint64_t args[3] = { e.lo, e.hi, 1ULL };
        uint64_t ret[4];
        return Call(natives::GET_ENTITY_HEIGHT_ABOVE_GROUND, args, 3, ret) ? ReadFloat(ret[0]) : 0.0f;
    }

    EntityHandle GetDriverOfVehicle(const EntityHandle& veh) {
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        if (!Call(natives::GET_DRIVER_OF_VEHICLE, args, 2, ret)) return {};
        return { ret[0], ret[1] };
    }

    bool IsVehicleOnAllWheels(const EntityHandle& veh) {
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::IS_VEHICLE_ON_ALL_WHEELS, args, 2, ret) && (ret[0] != 0);
    }

    bool IsVehicleHandbrakeOn(const EntityHandle& veh) {
        if (!hasHandbrake_) return false;
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::IS_VEHICLE_HANDBRAKE_ON, args, 2, ret) && (ret[0] != 0);
    }

    float GetVehicleSteeringAngle(const EntityHandle& veh) {
        if (!hasSteerAngle_) return 0.0f;
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::GET_VEHICLE_STEERING_ANGLE, args, 2, ret) ? ReadFloat(ret[0]) : 0.0f;
    }

    bool IsVehicleInBurnout(const EntityHandle& veh) {
        if (!hasBurnout_) return false;
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::IS_VEHICLE_IN_BURNOUT, args, 2, ret) && (ret[0] != 0);
    }

    bool IsNitrousActive(const EntityHandle& veh) {
        if (!hasNitrous_) return false;
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::IS_NITROUS_ACTIVE, args, 2, ret) && (ret[0] != 0);
    }

    float GetVehicleBodyHealth(const EntityHandle& veh) {
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::GET_VEHICLE_BODY_HEALTH, args, 2, ret) ? ReadFloat(ret[0]) : 1.0f;
    }

    float GetVehicleEngineHealth(const EntityHandle& veh) {
        uint64_t args[2] = { veh.lo, veh.hi };
        uint64_t ret[4];
        return Call(natives::GET_VEHICLE_ENGINE_HEALTH, args, 2, ret) ? ReadFloat(ret[0]) : 1.0f;
    }

    bool IsModelBicycle(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_BICYCLE, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelBoat(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_BOAT, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelHeli(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_HELI, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelPlane(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_PLANE, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelTrain(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_TRAIN, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelCar(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_CAR, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelBike(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_BIKE, args, 1, ret) && (ret[0] != 0);
    }

    bool IsModelQuadbike(uint64_t modelHash) {
        uint64_t args[1] = { modelHash };
        uint64_t ret[4];
        return Call(natives::IS_THIS_MODEL_A_QUADBIKE, args, 1, ret) && (ret[0] != 0);
    }

    // Verified ABI: args[0..1] = packed float[4](x,y,z,0), args[2] = float radius,
    // args[3] = u64 modelHash(0), args[4] = u32 flags(70 = exclude player veh, traffic)
    EntityHandle GetClosestVehicle(const Vec3f& pos, float radius, uint32_t flags = 70) {
        if (!hasClosestVeh_) return {};
        uint64_t args[5] = {};
        float p4[4] = { pos.x, pos.y, pos.z, 0.0f };
        std::memcpy(&args[0], &p4[0], 16);
        uint32_t rBits = 0;
        std::memcpy(&rBits, &radius, 4);
        args[2] = rBits;
        args[3] = 0ULL;
        args[4] = flags;
        uint64_t ret[4];
        if (!Call(natives::GET_CLOSEST_VEHICLE, args, 5, ret)) return {};
        return { ret[0], ret[1] };
    }

private:
    bool Call(uint64_t hash, const uint64_t* args, int count, uint64_t outRet[4]) {
        if (!bound_) return false;
        return seh::SafeNativeInvoke(fnNativeInit_, fnNativePush64_, fnNativeCall_,
                                     hash, args, count, outRet);
    }

    static float ReadFloat(uint64_t cell) {
        uint32_t bits = static_cast<uint32_t>(cell & 0xFFFFFFFFULL);
        float v = 0.0f;
        std::memcpy(&v, &bits, 4);
        return std::isfinite(v) ? v : 0.0f;
    }

    static Vec3f ReadPackedVec3(const uint64_t ret[4]) {
        float f[4] = {};
        std::memcpy(f, ret, 16);
        Vec3f v{ f[0], f[1], f[2] };
        if (!std::isfinite(v.x)) v.x = 0.0f;
        if (!std::isfinite(v.y)) v.y = 0.0f;
        if (!std::isfinite(v.z)) v.z = 0.0f;
        return v;
    }

    bool bound_ = false;
    ScriptRegisterFn   fnScriptRegister_   = nullptr;
    ScriptUnregisterFn fnScriptUnregister_ = nullptr;
    ScriptWaitFn       fnScriptWait_       = nullptr;
    seh::NativeInitFn  fnNativeInit_       = nullptr;
    seh::NativePushFn  fnNativePush64_     = nullptr;
    seh::NativeCallFn  fnNativeCall_       = nullptr;
    NativeExistsFn     fnNativeExists_     = nullptr;
    seh::CreateTexFn   fnCreateTex_        = nullptr;
    seh::SetTexFn      fnSetTex_           = nullptr;
    seh::DrawImgFn     fnDrawImage_        = nullptr;
    seh::ReleaseTexFn  fnReleaseTex_       = nullptr;
    seh::GameInViewFn  fnGameInView_       = nullptr;
    seh::MoneyAddFn    fnMoneyAdd_         = nullptr;
    seh::GetUiBridgeFn fnViseUiBridge_     = nullptr;

    bool hasHandbrake_      = false;
    bool hasSteerAngle_     = false;
    bool hasBurnout_        = false;
    bool hasNitrous_        = false;
    bool hasClosestVeh_     = false;
    bool hasRotVel_         = false;
    bool hasHeightAboveGnd_ = false;
    bool hasCutscene_       = false;
    bool hasScreenFadedIn_  = false;
    bool hasControlOn_      = false;
    bool hasPlayerDead_     = false;
    bool hasDisableControl_ = false;
};

} // namespace hdrift
