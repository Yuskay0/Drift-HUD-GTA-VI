#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <cstdint>
#include <cstring>
#include <vector>
#include <atomic>
#include <algorithm>
#include "hd_common.hpp"

#pragma comment(lib, "psapi.lib")

namespace hdrift {

// ============================================================================
// Minimal near-memory 5-byte E9 hook manager
// ============================================================================
class MiniHookManager {
public:
    bool Init(uintptr_t imageBase, uint32_t imageSize) {
        if (slab_) return true;
        const uintptr_t step = 0x10000;
        const uintptr_t maxDist = 0x60000000;
        uintptr_t startUp = (imageBase + imageSize + step - 1) & ~(step - 1);
        for (uintptr_t addr = startUp; addr < startUp + maxDist; addr += step) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(addr), 0x1000,
                                   MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) { slab_ = reinterpret_cast<uint8_t*>(p); slabSize_ = 0x1000; slabUsed_ = 0; return true; }
        }
        uintptr_t startDown = (imageBase > step) ? ((imageBase - step) & ~(step - 1)) : 0;
        uintptr_t minAddr = (imageBase > maxDist) ? (imageBase - maxDist) : 0x10000;
        for (uintptr_t addr = startDown; addr >= minAddr; addr -= step) {
            void* p = VirtualAlloc(reinterpret_cast<void*>(addr), 0x1000,
                                   MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE);
            if (p) { slab_ = reinterpret_cast<uint8_t*>(p); slabSize_ = 0x1000; slabUsed_ = 0; return true; }
            if (addr < step) break;
        }
        return false;
    }

    template <typename Fn>
    bool Install(uintptr_t targetAddr, const uint8_t* expected, size_t verifyLen, size_t copyLen,
                 void* detourAddr, Fn* outOriginal, Logger* log, const char* label) {
        if (!slab_ || copyLen < 5 || copyLen > 32) return false;
        auto* target = reinterpret_cast<uint8_t*>(targetAddr);
        if (verifyLen > 0 && std::memcmp(target, expected, verifyLen) != 0) {
            if (log) {
                log->Printf("hook[%s]: prologue mismatch at 0x%llX (%02X %02X %02X %02X %02X)",
                    label, static_cast<unsigned long long>(targetAddr),
                    target[0], target[1], target[2], target[3], target[4]);
            }
            return false;
        }

        slabUsed_ = (slabUsed_ + 15) & ~size_t(15);
        if (slabUsed_ + 16 + copyLen + 32 > slabSize_) return false;

        uint8_t* relay = slab_ + slabUsed_;
        slabUsed_ += 16;
        WriteAbsJump(relay, reinterpret_cast<uintptr_t>(detourAddr));

        intptr_t delta = reinterpret_cast<intptr_t>(relay) - static_cast<intptr_t>(targetAddr + 5);
        if (delta < INT32_MIN || delta > INT32_MAX) return false;

        uint8_t* tramp = slab_ + slabUsed_;
        slabUsed_ += ((copyLen + 14) + 15) & ~size_t(15);
        std::memcpy(tramp, target, copyLen);
        WriteAbsJump(tramp + copyLen, targetAddr + copyLen);
        if (outOriginal) *outOriginal = reinterpret_cast<Fn>(tramp);

        HookRecord rec{};
        rec.target = target;
        rec.copyLen = copyLen;
        std::memcpy(rec.origBytes, target, copyLen);

        DWORD oldProt = 0;
        if (!VirtualProtect(target, copyLen, PAGE_EXECUTE_READWRITE, &oldProt)) return false;
        target[0] = 0xE9;
        int32_t rel32 = static_cast<int32_t>(delta);
        std::memcpy(target + 1, &rel32, 4);
        for (size_t i = 5; i < copyLen; ++i) target[i] = 0x90;
        DWORD tmp = 0;
        VirtualProtect(target, copyLen, oldProt, &tmp);
        FlushInstructionCache(GetCurrentProcess(), target, copyLen);
        FlushInstructionCache(GetCurrentProcess(), slab_, slabUsed_);

        hooks_.push_back(rec);
        if (log) log->Printf("hook[%s]: installed OK at 0x%llX", label, static_cast<unsigned long long>(targetAddr));
        return true;
    }

    void UninstallAll() {
        for (auto it = hooks_.rbegin(); it != hooks_.rend(); ++it) {
            DWORD oldProt = 0;
            if (VirtualProtect(it->target, it->copyLen, PAGE_EXECUTE_READWRITE, &oldProt)) {
                std::memcpy(it->target, it->origBytes, it->copyLen);
                DWORD tmp = 0;
                VirtualProtect(it->target, it->copyLen, oldProt, &tmp);
                FlushInstructionCache(GetCurrentProcess(), it->target, it->copyLen);
            }
        }
        hooks_.clear();
    }

private:
    struct HookRecord {
        uint8_t* target;
        size_t copyLen;
        uint8_t origBytes[32];
    };

    static void WriteAbsJump(uint8_t* dst, uintptr_t target) {
        dst[0] = 0xFF; dst[1] = 0x25;
        dst[2] = 0x00; dst[3] = 0x00; dst[4] = 0x00; dst[5] = 0x00;
        std::memcpy(dst + 6, &target, 8);
    }

    uint8_t* slab_ = nullptr;
    size_t slabSize_ = 0;
    size_t slabUsed_ = 0;
    std::vector<HookRecord> hooks_;
};

// ============================================================================
// Lock-free double-buffered Straight-RGBA32 Canvas with LUT-accelerated
// un-premultiply (~8x faster, zero per-pixel integer divisions!) + exact
// screen-rect reporting for interactive mouse hit-testing.
// ============================================================================
class HudCanvasStore {
public:
    HudCanvasStore(uint32_t w, uint32_t h, float heightFrac, bool centerY)
        : w_(w), h_(h), byteSize_(static_cast<size_t>(w) * h * 4),
          heightFrac_(heightFrac), centerY_(centerY) {
        InitInvAlphaLut();
    }

    // Converts Direct2D Premultiplied BGRA32 -> Straight RGBA32 (called on background render thread!)
    void PublishFromPbgra(const uint8_t* pbgra, float hudX, float hudY, float hudScale, bool visible) {
        hudX_.store(hudX, std::memory_order_relaxed);
        hudY_.store(hudY, std::memory_order_relaxed);
        hudScale_.store(hudScale, std::memory_order_relaxed);

        if (!visible || !pbgra) {
            visible_.store(false, std::memory_order_release);
            return;
        }

        if (buf_[0].empty()) {
            buf_[0].assign(byteSize_, 0);
            buf_[1].assign(byteSize_, 0);
        }

        int back = 1 - front_.load(std::memory_order_relaxed);
        uint8_t* dst = buf_[back].data();
        const size_t n = static_cast<size_t>(w_) * h_;

        for (size_t i = 0; i < n; ++i) {
            const uint8_t* s = pbgra + i * 4;
            uint8_t*       d = dst   + i * 4;
            uint8_t a = s[3];
            if (a == 0) {
                d[0] = d[1] = d[2] = d[3] = 0;
            } else if (a == 255) {
                d[0] = s[2];
                d[1] = s[1];
                d[2] = s[0];
                d[3] = 255;
            } else {
                uint32_t inv = kInvAlpha_[a]; // fixed-point (255 * 256) / a
                uint32_t ur = (static_cast<uint32_t>(s[2]) * inv + 128u) >> 8;
                uint32_t ug = (static_cast<uint32_t>(s[1]) * inv + 128u) >> 8;
                uint32_t ub = (static_cast<uint32_t>(s[0]) * inv + 128u) >> 8;
                d[0] = static_cast<uint8_t>(ur > 255u ? 255u : ur);
                d[1] = static_cast<uint8_t>(ug > 255u ? 255u : ug);
                d[2] = static_cast<uint8_t>(ub > 255u ? 255u : ub);
                d[3] = a;
            }
        }

        front_.store(back, std::memory_order_release);
        seq_.fetch_add(1, std::memory_order_release);
        visible_.store(true, std::memory_order_release);
    }

    void SetHidden() {
        visible_.store(false, std::memory_order_release);
    }

    void ReportScreenRect(float px, float py, float pw, float ph, float vw, float vh) {
        rectPx_.store(px, std::memory_order_relaxed);
        rectPy_.store(py, std::memory_order_relaxed);
        rectPw_.store(pw, std::memory_order_relaxed);
        rectPh_.store(ph, std::memory_order_relaxed);
        vpW_.store(vw, std::memory_order_relaxed);
        vpH_.store(vh, std::memory_order_relaxed);
    }

    bool MapClientToCanvas(float clientX, float clientY, float& outCx, float& outCy) const {
        float pw = rectPw_.load(std::memory_order_relaxed);
        float ph = rectPh_.load(std::memory_order_relaxed);
        if (pw < 10.0f || ph < 10.0f) return false;
        float px = rectPx_.load(std::memory_order_relaxed);
        float py = rectPy_.load(std::memory_order_relaxed);
        outCx = ((clientX - px) / pw) * static_cast<float>(w_);
        outCy = ((clientY - py) / ph) * static_cast<float>(h_);
        return true;
    }

    float ViewportW() const { return vpW_.load(std::memory_order_relaxed); }
    float ViewportH() const { return vpH_.load(std::memory_order_relaxed); }

    uint32_t Width() const      { return w_; }
    uint32_t Height() const     { return h_; }
    size_t   ByteSize() const   { return byteSize_; }
    float    HeightFrac() const { return heightFrac_; }
    bool     CenterY() const    { return centerY_; }

    bool  IsVisible() const { return visible_.load(std::memory_order_acquire); }
    float HudX() const      { return hudX_.load(std::memory_order_relaxed); }
    float HudY() const      { return hudY_.load(std::memory_order_relaxed); }
    float HudScale() const  { return hudScale_.load(std::memory_order_relaxed); }

    const uint8_t* FrontData(uint64_t& outSeq) const {
        outSeq = seq_.load(std::memory_order_acquire);
        if (outSeq == 0) return nullptr;
        int idx = front_.load(std::memory_order_acquire);
        return buf_[idx].empty() ? nullptr : buf_[idx].data();
    }

private:
    static void InitInvAlphaLut() {
        static std::atomic<bool> inited{ false };
        if (inited.load(std::memory_order_acquire)) return;
        kInvAlpha_[0] = 0;
        for (uint32_t a = 1; a <= 255; ++a) {
            kInvAlpha_[a] = (255u * 256u + (a >> 1)) / a;
        }
        inited.store(true, std::memory_order_release);
    }

    static inline uint32_t kInvAlpha_[256] = {};

    uint32_t w_;
    uint32_t h_;
    size_t   byteSize_;
    float    heightFrac_;
    bool     centerY_;

    std::vector<uint8_t> buf_[2];
    std::atomic<int>      front_{ 0 };
    std::atomic<uint64_t> seq_{ 0 };
    std::atomic<bool>     visible_{ false };
    std::atomic<float>    hudX_{ 0.50f };
    std::atomic<float>    hudY_{ 0.080f };
    std::atomic<float>    hudScale_{ 1.0f };

    std::atomic<float>    rectPx_{ 0.0f };
    std::atomic<float>    rectPy_{ 0.0f };
    std::atomic<float>    rectPw_{ 0.0f };
    std::atomic<float>    rectPh_{ 0.0f };
    std::atomic<float>    vpW_{ 1920.0f };
    std::atomic<float>    vpH_{ 1080.0f };
};

// ============================================================================
// Pure-C SEH helpers for ViseUiBridge & VISE Input Capture (zero C++ objects inside __try!)
// ============================================================================
namespace vise_seh {

using GetBridgeFn       = int32_t (*)(void* outBuf, uint32_t bufSize);
using SetFlagFn         = void (*)(int32_t enable);
using CanvasCreateFn    = uint32_t (*)(void* ctx, uint32_t w, uint32_t h);
using CanvasUpdateFn    = int32_t (*)(void* ctx, uint32_t id, const void* rgba, size_t byteLen, uint32_t stride);
using CanvasDrawFn      = int32_t (*)(void* ctx, uint32_t id, float x, float y, float w, float h,
                                      float r, float g, float b, float a);
using CanvasDestroyFn   = void (*)(void* ctx, uint32_t id);
using ViewportSizeFn    = void (*)(void* ctx, float* outW, float* outH);

inline void SafeSetViseFlag(SetFlagFn fn, int32_t val) {
    if (!fn) return;
    __try {
        fn(val);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

inline bool SafeAcquireUiBridge(GetBridgeFn fnGet, uint8_t outBuf[0xF0]) {
    if (!fnGet) return false;
    __try {
        std::memset(outBuf, 0, 0xF0);
        if (!fnGet(outBuf, 0xF0)) return false;
        uint32_t sz = 0;
        std::memcpy(&sz, outBuf, 4);
        return sz >= 0xE8;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

inline void SafeDestroyCanvas(const uint8_t uiBuf[0xF0], uint32_t* canvasId) {
    if (!canvasId || *canvasId == 0) return;
    __try {
        void* ctx = nullptr;
        CanvasDestroyFn fnDestroy = nullptr;
        std::memcpy(&ctx, uiBuf + 0x08, sizeof(ctx));
        std::memcpy(&fnDestroy, uiBuf + 0xC8, sizeof(fnDestroy));
        if (fnDestroy) fnDestroy(ctx, *canvasId);
        *canvasId = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *canvasId = 0;
    }
}

inline bool SafeRenderCanvas(
    const uint8_t uiBuf[0xF0], uint32_t* canvasId, uint64_t* lastSeq,
    const uint8_t* rgba, uint64_t seq, uint32_t w, uint32_t h,
    size_t byteSize, float hudX, float hudY, float hudScale,
    float heightFrac, bool centerY,
    float* outPx, float* outPy, float* outPw, float* outPh,
    float* outVw, float* outVh
) {
    if (!rgba || seq == 0) return false;
    __try {
        void* uiCtx = nullptr;
        CanvasCreateFn fnCreate = nullptr;
        CanvasUpdateFn fnUpdate = nullptr;
        CanvasDrawFn   fnDraw   = nullptr;
        ViewportSizeFn fnVp     = nullptr;

        std::memcpy(&uiCtx,    uiBuf + 0x08, sizeof(uiCtx));
        std::memcpy(&fnCreate, uiBuf + 0xB0, sizeof(fnCreate));
        std::memcpy(&fnUpdate, uiBuf + 0xB8, sizeof(fnUpdate));
        std::memcpy(&fnDraw,   uiBuf + 0xC0, sizeof(fnDraw));
        std::memcpy(&fnVp,     uiBuf + 0xD0, sizeof(fnVp));

        if (!fnCreate || !fnUpdate || !fnDraw || !fnVp) return false;

        if (*canvasId == 0) {
            *canvasId = fnCreate(uiCtx, w, h);
            if (*canvasId == 0) return false;
        }

        if (seq != *lastSeq) {
            if (fnUpdate(uiCtx, *canvasId, rgba, byteSize, 0) != 0) {
                *lastSeq = seq;
            }
        }

        float vw = 1920.0f, vh = 1080.0f;
        fnVp(uiCtx, &vw, &vh);
        if (vw < 320.0f || vh < 240.0f) { vw = 1920.0f; vh = 1080.0f; }

        const float canvasAspect = static_cast<float>(w) / static_cast<float>(h);
        float ph = vh * (heightFrac * hudScale);
        float pw = ph * canvasAspect;
        if (pw > vw * 0.88f) {
            pw = vw * 0.88f;
            ph = pw / canvasAspect;
        }
        const float px = vw * hudX - pw * 0.5f;
        const float py = centerY ? (vh * hudY - ph * 0.5f) : (vh * hudY);

        if (outPx) *outPx = px;
        if (outPy) *outPy = py;
        if (outPw) *outPw = pw;
        if (outPh) *outPh = ph;
        if (outVw) *outVw = vw;
        if (outVh) *outVh = vh;

        fnDraw(uiCtx, *canvasId, px, py, pw, ph, 1.0f, 1.0f, 1.0f, 1.0f);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace vise_seh

// ============================================================================
// Dual-Canvas Live DX12 Overlay Hook + Official VISE Input Capture Bridge
// ============================================================================
class ViseCanvasOverlay {
public:
    static bool TryAttach(HudCanvasStore& hudStore, HudCanvasStore& statsStore, Logger& log) {
        if (attached_.load(std::memory_order_acquire)) return true;

        HMODULE hCore = GetModuleHandleW(L"vise_core.dll");
        HMODULE hLuau = GetModuleHandleW(L"vise-luau.asi");
        if (!hCore || !hLuau) return false;

        auto fnBridge  = reinterpret_cast<vise_seh::GetBridgeFn>(GetProcAddress(hCore, "vise_core_get_ui_bridge"));
        auto pDispatch = reinterpret_cast<uintptr_t>(GetProcAddress(hLuau, "vise_luau_dispatch_ui"));
        if (!fnBridge || !pDispatch) return false;

        fnSetMenuOpen_     = reinterpret_cast<vise_seh::SetFlagFn>(GetProcAddress(hCore, "vise_core_set_menu_open"));
        fnSetInputCapture_ = reinterpret_cast<vise_seh::SetFlagFn>(GetProcAddress(hCore, "vise_core_set_input_capture"));

        MODULEINFO mi{};
        GetModuleInformation(GetCurrentProcess(), hLuau, &mi, sizeof(mi));
        if (!hooks_.Init(reinterpret_cast<uintptr_t>(hLuau), mi.SizeOfImage ? mi.SizeOfImage : 0x200000)) {
            return false;
        }

        hudStore_    = &hudStore;
        statsStore_  = &statsStore;
        log_         = &log;
        fnGetBridge_ = fnBridge;

        static const uint8_t kSig[13] = {
            0x48, 0x89, 0x5C, 0x24, 0x08,
            0x57,
            0x48, 0x81, 0xEC, 0x10, 0x01, 0x00, 0x00
        };
        if (!hooks_.Install(pDispatch, kSig, sizeof(kSig), 13,
                            &DetourDispatchUi, &origDispatchUi_, &log, "vise_luau_dispatch_ui")) {
            return false;
        }

        attached_.store(true, std::memory_order_release);
        log.Printf("vise_overlay: v3.0 dual-canvas DX12 overlay + input capture ready!");
        return true;
    }

    static bool IsAttached()     { return attached_.load(std::memory_order_acquire); }
    static bool HasSeenHudPass() { return hudPassSeen_.load(std::memory_order_acquire); }

    // Uses official VISE exports (same path as vise-menu.asi!) to release cursor & block camera while F2 Hub is open
    static void SetMenuInputCapture(bool enable) {
        if (enable == menuCaptureState_) return;
        menuCaptureState_ = enable;
        vise_seh::SafeSetViseFlag(fnSetMenuOpen_,     enable ? 1 : 0);
        vise_seh::SafeSetViseFlag(fnSetInputCapture_, enable ? 1 : 0);
        if (enable) {
            ClipCursor(nullptr);
        }
    }

    static void Shutdown() {
        SetMenuInputCapture(false);
        attached_.store(false, std::memory_order_release);
        hooks_.UninstallAll();
        if (uiValid_) {
            if (hudCanvasId_ != 0)   vise_seh::SafeDestroyCanvas(uiBuf_, &hudCanvasId_);
            if (statsCanvasId_ != 0) vise_seh::SafeDestroyCanvas(uiBuf_, &statsCanvasId_);
        }
        uiValid_ = false;
    }

private:
    using DispatchUiFn = void (*)(int32_t phase);

    static void DrawSlot(HudCanvasStore* store, uint32_t& canvasId, uint64_t& lastSeq, bool& loggedOnce, const char* tag) {
        if (!store || !store->IsVisible()) return;
        uint64_t seq = 0;
        const uint8_t* rgba = store->FrontData(seq);
        if (!rgba || seq == 0) return;

        float px = 0, py = 0, pw = 0, ph = 0, vw = 0, vh = 0;
        bool ok = vise_seh::SafeRenderCanvas(
            uiBuf_, &canvasId, &lastSeq,
            rgba, seq, store->Width(), store->Height(), store->ByteSize(),
            store->HudX(), store->HudY(), store->HudScale(),
            store->HeightFrac(), store->CenterY(),
            &px, &py, &pw, &ph, &vw, &vh);
        if (ok) {
            store->ReportScreenRect(px, py, pw, ph, vw, vh);
            if (!loggedOnce && log_) {
                loggedOnce = true;
                log_->Printf("vise_overlay[%s]: first frame drawn! canvasId=%u viewport=%.0fx%.0f",
                    tag, canvasId, vw, vh);
            }
        }
    }

    static void DetourDispatchUi(int32_t phase) {
        if (origDispatchUi_) origDispatchUi_(phase);

        if (phase != 0 || !attached_.load(std::memory_order_acquire) || inHook_) return;
        inHook_ = true;
        hudPassSeen_.store(true, std::memory_order_release);

        if (!uiValid_) {
            if (vise_seh::SafeAcquireUiBridge(fnGetBridge_, uiBuf_)) {
                uiValid_ = true;
                if (log_) log_->Printf("vise_overlay: acquired ViseUiBridge OK");
            }
        }

        if (uiValid_) {
            DrawSlot(hudStore_,   hudCanvasId_,   lastHudSeq_,   loggedHudDraw_,   "hud");
            DrawSlot(statsStore_, statsCanvasId_, lastStatsSeq_, loggedStatsDraw_, "hub");
        }

        inHook_ = false;
    }

    static inline HudCanvasStore*       hudStore_          = nullptr;
    static inline HudCanvasStore*       statsStore_        = nullptr;
    static inline Logger*               log_               = nullptr;
    static inline MiniHookManager       hooks_{};
    static inline vise_seh::GetBridgeFn fnGetBridge_       = nullptr;
    static inline vise_seh::SetFlagFn   fnSetMenuOpen_     = nullptr;
    static inline vise_seh::SetFlagFn   fnSetInputCapture_ = nullptr;
    static inline DispatchUiFn          origDispatchUi_    = nullptr;
    static inline std::atomic<bool>     attached_{ false };
    static inline std::atomic<bool>     hudPassSeen_{ false };
    static inline bool                  menuCaptureState_  = false;

    static inline uint8_t  uiBuf_[0xF0]     = {};
    static inline bool     uiValid_         = false;
    static inline uint32_t hudCanvasId_     = 0;
    static inline uint64_t lastHudSeq_      = 0;
    static inline bool     loggedHudDraw_   = false;
    static inline uint32_t statsCanvasId_   = 0;
    static inline uint64_t lastStatsSeq_    = 0;
    static inline bool     loggedStatsDraw_ = false;
    static inline thread_local bool inHook_ = false;
};

} // namespace hdrift
