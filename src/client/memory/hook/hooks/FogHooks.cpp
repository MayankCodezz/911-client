#include "pch.h"
#include "FogHooks.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

// ---- targets, verified against Mayank's 1.26.51.01 binary -------------------
// LevelRendererCamera::setupFog            RVA 0x046AAB50  (vtable slot 19)
// LevelRendererCamera view-area applier    RVA 0x04671A60
//   The engine calls it with (camera, oldDistance == -1) right after it writes
//   mViewAreaDistance: see 0x04682110 (setter: compare, store, tail-jump to it)
//   and 0x046D923A (sync: store, then call it with dl = (old == -1)).
//
// setupFog rebuilds the distance fog from the camera's render distance every
// frame, so the fog write has to happen after it on every frame the toggle is
// on. The chunk distance is a different thing: it is written once per toggle
// change, through the engine's own applier, with the engine's own arguments.
namespace {
    constexpr uintptr_t kSetupFogRva  = 0x046AAB50;
    constexpr uintptr_t kApplyViewRva = 0x04671A60;

    // member offsets, this-relative, taken from the engine's own code
    constexpr uintptr_t kCurStart   = 0x43C;  // mCurrentDistanceFog.mStart
    constexpr uintptr_t kCurEnd     = 0x440;  // mCurrentDistanceFog.mEnd
    constexpr uintptr_t kLastStart  = 0x458;  // mLastTargetDistanceFog.mStart
    constexpr uintptr_t kLastEnd    = 0x45C;  // mLastTargetDistanceFog.mEnd
    constexpr uintptr_t kViewArea   = 0x5D8;  // mViewAreaDistance, int, blocks
    constexpr uintptr_t kTransTime  = 0x5C0;  // mTransitionFogTime
    constexpr uintptr_t kInTransit  = 0x5C4;  // mInTransitionFog
    constexpr uintptr_t kLastFogEnd = 0x9C4;  // mLastFogEnd
    constexpr uintptr_t kRenderDist = 0x5E0;  // mRenderDistance, float, blocks

    // The renderer divides fog start/end by the render distance before it
    // uploads them, so these stay inside that range at any distance.
    constexpr float kFogEndFactor   = 2000.0f;
    constexpr float kFogStartFactor = 1000.0f;

    // Toggle on (fog hidden) keeps the world visible: 5 chunks.
    // Toggle off (fog back) is his fps setting: 1 chunk.
    constexpr int kChunksFogOn  = 5;
    constexpr int kChunksFogOff = 1;
    constexpr int kBlocksPerChunk = 16;

    // If the engine re-syncs the distance from its own chunk radius, put ours
    // back, but never more than once every two seconds.
    constexpr std::uint32_t kReapplyMs = 2000;

    // first 64 bytes of setupFog; unique in .text
    constexpr std::uint8_t kSig[64] = {
        0x55, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xec, 0xb0, 0x00, 0x00, 0x00, 0x48, 0x8d, 0xac,
        0x24, 0x80, 0x00, 0x00, 0x00, 0x44, 0x0f, 0x29, 0x4d, 0x20, 0x44, 0x0f, 0x29, 0x45, 0x10, 0x0f,
        0x29, 0x7d, 0x00, 0x0f, 0x29, 0x75, 0xf0, 0x48, 0xc7, 0x45, 0xe8, 0xfe, 0xff, 0xff, 0xff, 0x48,
        0x89, 0xce, 0xf3, 0x0f, 0x10, 0x72, 0x08, 0xe8, 0xa4, 0x75, 0xfd, 0xff, 0x48, 0x8b, 0x8e, 0x68
    };

    std::shared_ptr<Hook> setupFogHook;
    std::atomic<bool>     gFogDisabled { false };
    std::atomic<bool>     gHookActive  { false };
    std::atomic<int>      gApplied     { -1 };   // -1 none, 0 fog visible, 1 fog hidden

    std::uintptr_t gBase      = 0;
    std::uint32_t  gLastApply = 0;

    void logLine(std::string const& line) {
        // %APPDATA%\Latite\Logs\fog.log, appended, never throws.
        // Only ever called from install and from a toggle change / re-apply.
        char* appdata = nullptr;
        std::size_t len = 0;
        if (_dupenv_s(&appdata, &len, "APPDATA") != 0 || !appdata) return;
        std::string path(appdata);
        free(appdata);
        path += "\\Latite\\Logs";
        CreateDirectoryA(path.c_str(), nullptr);
        path += "\\fog.log";
        std::ofstream out(path, std::ios::app);
        if (out) out << line << '\n';
    }

    std::string hex(std::uintptr_t v) {
        char buf[32];
        sprintf_s(buf, "0x%llX", static_cast<unsigned long long>(v));
        return buf;
    }

    bool validateTarget(std::uintptr_t base, std::uintptr_t addr) {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
        if (nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;

        auto* sec = IMAGE_FIRST_SECTION(nt);
        bool inText = false;
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
            if (std::memcmp(sec[i].Name, ".text", 5) != 0) continue;
            std::uintptr_t start = base + sec[i].VirtualAddress;
            std::uintptr_t end   = start + sec[i].Misc.VirtualSize;
            inText = addr >= start && addr + sizeof(kSig) <= end;
            break;
        }
        if (!inText) return false;

        MEMORY_BASIC_INFORMATION mbi {};
        if (VirtualQuery(reinterpret_cast<void*>(addr), &mbi, sizeof(mbi)) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        if (!(mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) return false;

        return std::memcmp(reinterpret_cast<void*>(addr), kSig, sizeof(kSig)) == 0;
    }

    // The engine's own sequence, exactly as 0x04682110 and 0x046D923A do it:
    // store the distance in blocks, then hand the camera to the applier with
    // dl = (old distance == -1).
    void applyChunkDistance(std::uint8_t* obj, int blocks) {
        auto* cur = reinterpret_cast<int*>(obj + kViewArea);
        int old = *cur;
        *cur = blocks;

        using ApplyFn = void(__fastcall*)(void*, bool);
        auto fn = reinterpret_cast<ApplyFn>(gBase + kApplyViewRva);
        fn(obj, old == -1);

        logLine("[fog] chunk distance " + std::to_string(old) + " -> " + std::to_string(blocks) + " blocks");
    }
}

void __fastcall FogHooks::LevelRendererCamera_setupFog(void* self, SDK::ScreenContext* scn, float skyIntensityOverride) {
    setupFogHook->oFunc<decltype(&LevelRendererCamera_setupFog)>()(self, scn, skyIntensityOverride);

    auto* obj = static_cast<std::uint8_t*>(self);
    if (!obj) return;

    bool off = gFogDisabled.load(std::memory_order_relaxed);
    int  state = off ? 1 : 0;
    int  want = (off ? kChunksFogOn : kChunksFogOff) * kBlocksPerChunk;

    int cur = *reinterpret_cast<int*>(obj + kViewArea);
    bool changed = (gApplied.load(std::memory_order_relaxed) != state);

    if (changed || cur != want) {
        std::uint32_t now = GetTickCount();
        if (changed || now - gLastApply >= kReapplyMs) {
            gLastApply = now;
            gApplied.store(state, std::memory_order_relaxed);

            if (cur != want) applyChunkDistance(obj, want);

            // Whatever the engine was blending towards, drop it: both
            // directions have to land on the toggle frame, not ease in.
            *reinterpret_cast<unsigned char*>(obj + kInTransit) = 0;
            *reinterpret_cast<float*>(obj + kTransTime) = 0.0f;

            if (!off) {
                // leaving fog-hidden: put the engine's own fog values back so
                // it returns on this frame instead of blending down from ours
                float rd = *reinterpret_cast<float*>(obj + kRenderDist);
                if (rd > 0.0f && rd < 4096.0f) {
                    *reinterpret_cast<float*>(obj + kCurStart)   = rd * 0.75f;
                    *reinterpret_cast<float*>(obj + kCurEnd)     = rd;
                    *reinterpret_cast<float*>(obj + kLastStart)  = rd * 0.75f;
                    *reinterpret_cast<float*>(obj + kLastEnd)    = rd;
                    *reinterpret_cast<float*>(obj + kLastFogEnd) = rd;
                }
            }
        }
    }

    if (!off) return;

    float rd  = *reinterpret_cast<float*>(obj + kRenderDist);
    float end = rd * kFogEndFactor;
    if (!(end > 0.0f) || end > 1.0e9f) return;

    *reinterpret_cast<float*>(obj + kCurStart)   = rd * kFogStartFactor;
    *reinterpret_cast<float*>(obj + kCurEnd)     = end;
    *reinterpret_cast<float*>(obj + kLastStart)  = rd * kFogStartFactor;
    *reinterpret_cast<float*>(obj + kLastEnd)    = end;
    *reinterpret_cast<float*>(obj + kLastFogEnd) = end;
}

FogHooks::FogHooks() {
    HMODULE self = GetModuleHandleW(nullptr);
    if (!self) {
        logLine("[fog] no main module, hook skipped");
        return;
    }
    std::uintptr_t base   = reinterpret_cast<std::uintptr_t>(self);
    std::uintptr_t target = base + kSetupFogRva;
    gBase = base;

    logLine("[fog] module base " + hex(base) + " setupFog " + hex(target));

    if (!validateTarget(base, target)) {
        logLine("[fog] signature mismatch, hook skipped (toggle inert)");
        return;
    }
    logLine("[fog] signature matched");

    setupFogHook = addHook(target, LevelRendererCamera_setupFog, "LevelRendererCamera::setupFog");
    gHookActive.store(true);
    logLine("[fog] hook installed");
}

void FogHooks::setFogDisabled(bool disabled) {
    gFogDisabled.store(disabled, std::memory_order_relaxed);
    logLine(std::string("[fog] toggle ") + (disabled ? "on" : "off"));
}

bool FogHooks::fogDisabled() {
    return gFogDisabled.load(std::memory_order_relaxed);
}

bool FogHooks::hookActive() {
    return gHookActive.load(std::memory_order_relaxed);
}
