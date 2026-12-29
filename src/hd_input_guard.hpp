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
#include <cctype>
#include "hd_common.hpp"

#pragma comment(lib, "psapi.lib")

namespace hdrift {

// ============================================================================
// Surgical Zero-Overhead Mouse & RawInput Guard for Interactive F2 Drift Hub
// - When F2 is CLOSED (99.9% of gameplay): single relaxed atomic load (<1 ns!)
// - When F2 is OPEN: cleanly zeroes RawInput mouse/clicks & blocks SetCursorPos/
//   ClipCursor/ShowCursor(FALSE) so GTA VI / VODKA / SDL3 NEVER rotates the
//   camera or fires clicks while the player interacts with the Drift Hub!
// ============================================================================
class HubInputGuard {
public:
    static void Install(HMODULE selfMod, Logger& log) {
        if (installed_.exchange(true, std::memory_order_acq_rel)) return;
        selfMod_ = selfMod;

        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        if (!u32) return;

        origSetCursorPos_     = reinterpret_cast<SetCursorPosFn>(GetProcAddress(u32, "SetCursorPos"));
        origClipCursor_       = reinterpret_cast<ClipCursorFn>(GetProcAddress(u32, "ClipCursor"));
        origShowCursor_       = reinterpret_cast<ShowCursorFn>(GetProcAddress(u32, "ShowCursor"));
        origGetCursorPos_     = reinterpret_cast<GetCursorPosFn>(GetProcAddress(u32, "GetCursorPos"));
        origGetAsyncKeyState_ = reinterpret_cast<GetAsyncKeyStateFn>(GetProcAddress(u32, "GetAsyncKeyState"));
        origGetKeyState_      = reinterpret_cast<GetKeyStateFn>(GetProcAddress(u32, "GetKeyState"));
        origGetKeyboardState_ = reinterpret_cast<GetKeyboardStateFn>(GetProcAddress(u32, "GetKeyboardState"));
        origGetRawInputData_  = reinterpret_cast<GetRawInputDataFn>(GetProcAddress(u32, "GetRawInputData"));
        origGetRawInputBuf_   = reinterpret_cast<GetRawInputBufFn>(GetProcAddress(u32, "GetRawInputBuffer"));

        int stubs = 0;
        if (PatchUser32Stub(u32, "SetCursorPos",     reinterpret_cast<void*>(&DetourSetCursorPos),     origSetCursorPos_))     ++stubs;
        if (PatchUser32Stub(u32, "ClipCursor",       reinterpret_cast<void*>(&DetourClipCursor),       origClipCursor_))       ++stubs;
        if (PatchUser32Stub(u32, "ShowCursor",       reinterpret_cast<void*>(&DetourShowCursor),       origShowCursor_))       ++stubs;
        if (PatchUser32Stub(u32, "GetKeyboardState", reinterpret_cast<void*>(&DetourGetKeyboardState), origGetKeyboardState_)) ++stubs;
        if (PatchUser32Stub(u32, "GetRawInputData",  reinterpret_cast<void*>(&DetourGetRawInputData),  origGetRawInputData_))  ++stubs;

        int iat = PatchGameModuleIats(log);
        log.Printf("input_guard: installed (user32_stubs=%d/5, game_iat=%d)", stubs, iat);
    }

    static void AttachWindow(HWND hwnd) {
        if (!hwnd || !IsWindow(hwnd)) return;
        if (subclassedHwnd_ == hwnd && origWndProc_ != nullptr) return;
        DetachWindow();
        WNDPROC prev = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&DetourWndProc)));
        if (prev && prev != &DetourWndProc) {
            origWndProc_    = prev;
            subclassedHwnd_ = hwnd;
        }
    }

    static void DetachWindow() {
        if (subclassedHwnd_ && origWndProc_ && IsWindow(subclassedHwnd_)) {
            WNDPROC cur = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(subclassedHwnd_, GWLP_WNDPROC));
            if (cur == &DetourWndProc) {
                SetWindowLongPtrW(subclassedHwnd_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origWndProc_));
            }
        }
        subclassedHwnd_ = nullptr;
        origWndProc_    = nullptr;
    }

    static void SetCaptured(bool captured) {
        if (captured) {
            POINT pt{};
            if (origGetCursorPos_) origGetCursorPos_(&pt);
            else ::GetCursorPos(&pt);
            frozenX_.store(pt.x, std::memory_order_relaxed);
            frozenY_.store(pt.y, std::memory_order_relaxed);
            if (origClipCursor_) origClipCursor_(nullptr);
            else ::ClipCursor(nullptr);
        }
        captured_.store(captured, std::memory_order_release);
    }

    static bool IsCaptured() {
        return captured_.load(std::memory_order_acquire);
    }

    // Real unblocked OS helpers exclusively for Horizon Drift's own Hub polling
    static SHORT RealGetAsyncKeyState(int vk) {
        return origGetAsyncKeyState_ ? origGetAsyncKeyState_(vk) : ::GetAsyncKeyState(vk);
    }

    static BOOL RealGetCursorPos(LPPOINT pt) {
        return origGetCursorPos_ ? origGetCursorPos_(pt) : ::GetCursorPos(pt);
    }

    static void Uninstall() {
        captured_.store(false, std::memory_order_release);
        DetachWindow();
        for (auto it = patchedSlots_.rbegin(); it != patchedSlots_.rend(); ++it) {
            DWORD oldProt = 0;
            if (VirtualProtect(it->slot, sizeof(void*), PAGE_READWRITE, &oldProt)) {
                *(it->slot) = it->orig;
                DWORD tmp = 0;
                VirtualProtect(it->slot, sizeof(void*), oldProt, &tmp);
            }
        }
        patchedSlots_.clear();
        installed_.store(false, std::memory_order_release);
    }

private:
    using SetCursorPosFn     = BOOL(WINAPI*)(int, int);
    using ClipCursorFn       = BOOL(WINAPI*)(const RECT*);
    using ShowCursorFn       = int(WINAPI*)(BOOL);
    using GetCursorPosFn     = BOOL(WINAPI*)(LPPOINT);
    using GetAsyncKeyStateFn = SHORT(WINAPI*)(int);
    using GetKeyStateFn      = SHORT(WINAPI*)(int);
    using GetKeyboardStateFn = BOOL(WINAPI*)(PBYTE);
    using GetRawInputDataFn  = UINT(WINAPI*)(HRAWINPUT, UINT, LPVOID, PUINT, UINT);
    using GetRawInputBufFn   = UINT(WINAPI*)(PRAWINPUT, PUINT, UINT);

    struct PatchedSlot { void** slot; void* orig; };

    static bool Active() { return captured_.load(std::memory_order_relaxed); }

    static LRESULT CALLBACK DetourWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        if (msg == WM_NCDESTROY) {
            WNDPROC orig = origWndProc_;
            DetachWindow();
            return orig ? CallWindowProcW(orig, hwnd, msg, wParam, lParam)
                        : DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        if (Active()) {
            switch (msg) {
                case WM_MOUSEMOVE:
                case WM_LBUTTONDOWN:
                case WM_LBUTTONUP:
                case WM_LBUTTONDBLCLK:
                case WM_RBUTTONDOWN:
                case WM_RBUTTONUP:
                case WM_RBUTTONDBLCLK:
                case WM_MBUTTONDOWN:
                case WM_MBUTTONUP:
                case WM_MBUTTONDBLCLK:
                case WM_XBUTTONDOWN:
                case WM_XBUTTONUP:
                case WM_XBUTTONDBLCLK:
                case WM_MOUSEWHEEL:
                case WM_MOUSEHWHEEL:
                    return 0;
                case WM_SETCURSOR:
                    if (LOWORD(lParam) == HTCLIENT) {
                        SetCursor(nullptr); // Hide OS cursor so only our crisp gold Hub cursor shows
                        return TRUE;
                    }
                    break;
                default:
                    break;
            }
        }
        return origWndProc_ ? CallWindowProcW(origWndProc_, hwnd, msg, wParam, lParam)
                            : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static BOOL WINAPI DetourSetCursorPos(int x, int y) {
        if (Active()) return TRUE;
        return origSetCursorPos_ ? origSetCursorPos_(x, y) : TRUE;
    }

    static BOOL WINAPI DetourClipCursor(const RECT* lpRect) {
        if (Active() && lpRect != nullptr) return TRUE;
        return origClipCursor_ ? origClipCursor_(lpRect) : TRUE;
    }

    static int WINAPI DetourShowCursor(BOOL bShow) {
        if (Active() && !bShow) return 1;
        return origShowCursor_ ? origShowCursor_(bShow) : 0;
    }

    static BOOL WINAPI DetourGetCursorPos(LPPOINT pt) {
        if (Active() && pt) {
            pt->x = frozenX_.load(std::memory_order_relaxed);
            pt->y = frozenY_.load(std::memory_order_relaxed);
            return TRUE;
        }
        return origGetCursorPos_ ? origGetCursorPos_(pt) : FALSE;
    }

    static SHORT WINAPI DetourGetAsyncKeyState(int vk) {
        if (Active() && (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                         vk == VK_XBUTTON1 || vk == VK_XBUTTON2)) {
            return 0;
        }
        return origGetAsyncKeyState_ ? origGetAsyncKeyState_(vk) : 0;
    }

    static SHORT WINAPI DetourGetKeyState(int vk) {
        if (Active() && (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON ||
                         vk == VK_XBUTTON1 || vk == VK_XBUTTON2)) {
            return 0;
        }
        return origGetKeyState_ ? origGetKeyState_(vk) : 0;
    }

    static BOOL WINAPI DetourGetKeyboardState(PBYTE lpKeyState) {
        BOOL ok = origGetKeyboardState_ ? origGetKeyboardState_(lpKeyState) : FALSE;
        if (ok && Active() && lpKeyState) {
            lpKeyState[VK_LBUTTON]  = 0;
            lpKeyState[VK_RBUTTON]  = 0;
            lpKeyState[VK_MBUTTON]  = 0;
            lpKeyState[VK_XBUTTON1] = 0;
            lpKeyState[VK_XBUTTON2] = 0;
        }
        return ok;
    }

    static UINT WINAPI DetourGetRawInputData(HRAWINPUT hRaw, UINT uiCmd, LPVOID pData, PUINT pcbSize, UINT cbSizeHeader) {
        UINT res = origGetRawInputData_ ? origGetRawInputData_(hRaw, uiCmd, pData, pcbSize, cbSizeHeader) : static_cast<UINT>(-1);
        if (Active() && pData && res != static_cast<UINT>(-1) && uiCmd == RID_INPUT && res >= sizeof(RAWINPUTHEADER)) {
            auto* ri = reinterpret_cast<RAWINPUT*>(pData);
            if (ri->header.dwType == RIM_TYPEMOUSE) {
                ri->data.mouse.lLastX        = 0;
                ri->data.mouse.lLastY        = 0;
                ri->data.mouse.usButtonFlags = 0;
                ri->data.mouse.usButtonData  = 0;
                ri->data.mouse.ulRawButtons  = 0;
            }
        }
        return res;
    }

    static UINT WINAPI DetourGetRawInputBuf(PRAWINPUT pData, PUINT pcbSize, UINT cbSizeHeader) {
        if (Active()) return 0;
        return origGetRawInputBuf_ ? origGetRawInputBuf_(pData, pcbSize, cbSizeHeader) : 0;
    }

    static bool WriteSlot(void** slot, void* newVal) {
        if (!slot || *slot == newVal) return false;
        DWORD oldProt = 0;
        if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProt)) return false;
        void* orig = *slot;
        *slot = newVal;
        DWORD tmp = 0;
        VirtualProtect(slot, sizeof(void*), oldProt, &tmp);
        patchedSlots_.push_back({ slot, orig });
        return true;
    }

    template <typename Fn>
    static bool PatchUser32Stub(HMODULE u32, const char* exportName, void* detour, Fn& outOrig) {
        auto* p = reinterpret_cast<uint8_t*>(GetProcAddress(u32, exportName));
        if (!p || p[0] != 0xFF || p[1] != 0x25) return false;
        int32_t disp = 0;
        std::memcpy(&disp, p + 2, 4);
        auto** slot = reinterpret_cast<void**>(p + 6 + disp);
        outOrig = reinterpret_cast<Fn>(*slot);
        return WriteSlot(slot, detour);
    }

    static bool IsTargetModule(const char* name) {
        if (!name || !name[0]) return false;
        char low[MAX_PATH] = {};
        for (size_t i = 0; i < MAX_PATH - 1 && name[i]; ++i) {
            low[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(name[i])));
        }
        if (std::strcmp(low, "vodka.exe") == 0)     return true;
        if (std::strcmp(low, "sdl3.dll") == 0)      return true;
        if (std::strcmp(low, "vicehook.dll") == 0)  return true;
        if (std::strcmp(low, "vise_core.dll") == 0) return true;
        if (std::strstr(low, "vodka") != nullptr)   return true;
        if (std::strstr(low, "larp") != nullptr)    return true;
        if (std::strstr(low, "game_scarlett") != nullptr) return true;
        return false;
    }

    // Pure-C SEH helper (zero C++ objects with destructors inside __try!)
    static int PatchOneModuleIatSafe(HMODULE mod, PatchedSlot* outBuf, int maxOut) {
        int count = 0;
        __try {
            auto* base = reinterpret_cast<uint8_t*>(mod);
            auto* dos  = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
            if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
            auto* nt   = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
            if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;
            auto& dir  = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
            if (!dir.VirtualAddress || !dir.Size) return 0;

            auto* desc = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
            for (; desc->Name != 0; ++desc) {
                const char* dllName = reinterpret_cast<const char*>(base + desc->Name);
                if (_stricmp(dllName, "user32.dll") != 0) continue;

                auto* origThunk = reinterpret_cast<IMAGE_THUNK_DATA64*>(
                    base + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
                auto* iatThunk  = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc->FirstThunk);

                for (; origThunk->u1.AddressOfData != 0; ++origThunk, ++iatThunk) {
                    if (IMAGE_SNAP_BY_ORDINAL64(origThunk->u1.Ordinal)) continue;
                    auto* imp = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + origThunk->u1.AddressOfData);
                    const char* fn = reinterpret_cast<const char*>(imp->Name);
                    void* detour = nullptr;

                    if      (std::strcmp(fn, "GetRawInputData")   == 0) detour = reinterpret_cast<void*>(&DetourGetRawInputData);
                    else if (std::strcmp(fn, "GetRawInputBuffer") == 0) detour = reinterpret_cast<void*>(&DetourGetRawInputBuf);
                    else if (std::strcmp(fn, "GetCursorPos")      == 0) detour = reinterpret_cast<void*>(&DetourGetCursorPos);
                    else if (std::strcmp(fn, "SetCursorPos")      == 0) detour = reinterpret_cast<void*>(&DetourSetCursorPos);
                    else if (std::strcmp(fn, "ClipCursor")        == 0) detour = reinterpret_cast<void*>(&DetourClipCursor);
                    else if (std::strcmp(fn, "ShowCursor")        == 0) detour = reinterpret_cast<void*>(&DetourShowCursor);
                    else if (std::strcmp(fn, "GetAsyncKeyState")  == 0) detour = reinterpret_cast<void*>(&DetourGetAsyncKeyState);
                    else if (std::strcmp(fn, "GetKeyState")       == 0) detour = reinterpret_cast<void*>(&DetourGetKeyState);
                    else if (std::strcmp(fn, "GetKeyboardState")  == 0) detour = reinterpret_cast<void*>(&DetourGetKeyboardState);

                    if (detour && count < maxOut) {
                        auto** slot = reinterpret_cast<void**>(&iatThunk->u1.Function);
                        if (*slot != detour) {
                            DWORD oldProt = 0;
                            if (VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &oldProt)) {
                                void* orig = *slot;
                                *slot = detour;
                                DWORD tmp = 0;
                                VirtualProtect(slot, sizeof(void*), oldProt, &tmp);
                                outBuf[count++] = { slot, orig };
                            }
                        }
                    }
                }
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        return count;
    }

    static int PatchGameModuleIats(Logger& log) {
        HMODULE mods[1024];
        DWORD needed = 0;
        if (!EnumProcessModules(GetCurrentProcess(), mods, sizeof(mods), &needed)) return 0;
        DWORD count = std::min<DWORD>(needed / sizeof(HMODULE), 1024);
        int total = 0;
        PatchedSlot localBuf[64];
        for (DWORD i = 0; i < count; ++i) {
            if (!mods[i] || mods[i] == selfMod_) continue;
            char name[MAX_PATH] = {};
            GetModuleBaseNameA(GetCurrentProcess(), mods[i], name, MAX_PATH);
            if (!IsTargetModule(name)) continue;
            int n = PatchOneModuleIatSafe(mods[i], localBuf, 64);
            for (int k = 0; k < n; ++k) patchedSlots_.push_back(localBuf[k]);
            if (n > 0) {
                log.Printf("input_guard: patched %d USER32 IAT slots in %s", n, name);
                total += n;
            }
        }
        return total;
    }

    static inline HMODULE            selfMod_        = nullptr;
    static inline HWND               subclassedHwnd_ = nullptr;
    static inline WNDPROC            origWndProc_    = nullptr;
    static inline std::atomic<bool>  installed_{ false };
    static inline std::atomic<bool>  captured_{ false };
    static inline std::atomic<LONG>  frozenX_{ 960 };
    static inline std::atomic<LONG>  frozenY_{ 540 };
    static inline std::vector<PatchedSlot> patchedSlots_{};

    static inline SetCursorPosFn     origSetCursorPos_     = nullptr;
    static inline ClipCursorFn       origClipCursor_       = nullptr;
    static inline ShowCursorFn       origShowCursor_       = nullptr;
    static inline GetCursorPosFn     origGetCursorPos_     = nullptr;
    static inline GetAsyncKeyStateFn origGetAsyncKeyState_ = nullptr;
    static inline GetKeyStateFn      origGetKeyState_      = nullptr;
    static inline GetKeyboardStateFn origGetKeyboardState_ = nullptr;
    static inline GetRawInputDataFn  origGetRawInputData_  = nullptr;
    static inline GetRawInputBufFn   origGetRawInputBuf_   = nullptr;
};

} // namespace hdrift
