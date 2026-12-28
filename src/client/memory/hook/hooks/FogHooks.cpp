#include "pch.h"
#include "FogHooks.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>

// ---- target, verified against Mayank's 1.26.51.01 binary -------------------
// LevelRendererCamera::setupFog  RVA 0x046AAB50, 3,088 bytes
//   vtable RVA 0x0E8DE6B0 slot 19; the only caller is preRenderUpdate.
// setupFog rebuilds the distance fog from the camera's render distance every
// frame (fog end == render distance, fog start == 0.75 * end), so the values
// written here are relative to that render distance and nothing else in the
// camera is touched: no view area, no chunk distance, no engine calls.
namespace {
    constexpr uintptr_t kSetupFogRva = 0x046AAB50;

    // member offsets, this-relative, taken from the function's own code
    constexpr uintptr_t kCurStart   = 0x43C;  // mCurrentDistanceFog.mStart
    constexpr uintptr_t kCurEnd     = 0x440;  // mCurrentDistanceFog.mEnd
    constexpr uintptr_t kCurType    = 0x444;  // mCurrentDistanceFog.mType
    constexpr uintptr_t kLastStart  = 0x458;  // mLastTargetDistanceFog.mStart
    constexpr uintptr_t kLastEnd    = 0x45C;  // mLastTargetDistanceFog.mEnd
    constexpr uintptr_t kTransition = 0x5C0;  // mTransitionFogTime
    constexpr uintptr_t kInTransit  = 0x5C4;  // mInTransitionFog
    constexpr uintptr_t kViewArea   = 0x5D8;  // mViewAreaDistance, int, blocks
    constexpr uintptr_t kRenderDist = 0x5E0;  // mRenderDistance, float, blocks
    constexpr uintptr_t kLastFogEnd = 0x9C4;  // mLastFogEnd

    // The renderer normalises fog start/end by the render distance before it
    // uploads them, so a huge constant is outside the range that math expects.
    // These keep the fog well past the world edge at any render distance while
    // staying inside it: normalised end == 2000.
    constexpr float kFogEndFactor   = 2000.0f;
    constexpr float kFogStartFactor = 1000.0f;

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
    std::atomic<bool>     gLoggedGate  { false };
    std::uint32_t         gLastLogTick = 0;

    void logLine(std::string const& line) {
        // %APPDATA%\Latite\Logs\fog.log, appended, never throws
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

    std::string num(float v) {
        char buf[40];
        sprintf_s(buf, "%.3f", v);
        return buf;
    }

    // true only if [addr, addr+64) is readable, inside this module, and matches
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

    // A live camera's fog fields are finite and its render distance is sane.
    // Anything else means we are not looking at what we validated, so we
    // refuse to write instead of corrupting memory.
    bool plausible(std::uint8_t* obj, float* rd, float* curEnd) {
        float end  = *reinterpret_cast<float*>(obj + kCurEnd);
        float dist = *reinterpret_cast<float*>(obj + kRenderDist);
        *rd = dist;
        *curEnd = end;
        if (!(end >= 0.0f) || end > 1.0e7f) return false;
        if (!(dist > 0.0f) || dist > 4096.0f) return false;
        return true;
    }

    void writeFog(std::uint8_t* obj, float rd) {
        float end   = rd * kFogEndFactor;
        float start = rd * kFogStartFactor;
        if (!(end > 0.0f)) return;

        *reinterpret_cast<float*>(obj + kCurStart)   = start;
        *reinterpret_cast<float*>(obj + kCurEnd)     = end;
        *reinterpret_cast<float*>(obj + kLastStart)  = start;
        *reinterpret_cast<float*>(obj + kLastEnd)    = end;
        *reinterpret_cast<float*>(obj + kLastFogEnd) = end;
    }

    // One line every 5s while the toggle is on, so a log says exactly what the
    // camera held if the fog ever misbehaves again.
    void logState(std::uint8_t* obj, float rd, float curEnd) {
        std::uint32_t now = GetTickCount();
        if (now - gLastLogTick < 5000) return;
        gLastLogTick = now;

        int   type      = *reinterpret_cast<int*>(obj + kCurType);
        float start     = *reinterpret_cast<float*>(obj + kCurStart);
        float lastEnd   = *reinterpret_cast<float*>(obj + kLastEnd);
        float tTime     = *reinterpret_cast<float*>(obj + kTransition);
        unsigned char inT = *reinterpret_cast<unsigned char*>(obj + kInTransit);
        int   area      = *reinterpret_cast<int*>(obj + kViewArea);

        logLine("[fog] rd=" + num(rd) + " area=" + std::to_string(area) +
                " cur=" + num(start) + "/" + num(curEnd) +
                " last=" + num(lastEnd) +
                " type=" + std::to_string(type) + " trans=" + std::to_string((int)inT) + "/" + num(tTime));
    }
}

void __fastcall FogHooks::LevelRendererCamera_setupFog(void* self, SDK::ScreenContext* scn, float skyIntensityOverride) {
    setupFogHook->oFunc<decltype(&LevelRendererCamera_setupFog)>()(self, scn, skyIntensityOverride);

    if (!gFogDisabled.load(std::memory_order_relaxed)) return;

    auto* obj = static_cast<std::uint8_t*>(self);
    if (!obj) return;

    float rd = 0.0f;
    float curEnd = 0.0f;
    if (!plausible(obj, &rd, &curEnd)) {
        if (!gLoggedGate.exchange(true))
            logLine("[fog] state check failed, rd=" + num(rd) + " end=" + num(curEnd) + ", write skipped");
        return;
    }

    writeFog(obj, rd);
    logState(obj, rd, curEnd);
}

FogHooks::FogHooks() {
    HMODULE self = GetModuleHandleW(nullptr);
    if (!self) {
        logLine("[fog] no main module, hook skipped");
        return;
    }
    std::uintptr_t base   = reinterpret_cast<std::uintptr_t>(self);
    std::uintptr_t target = base + kSetupFogRva;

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
    gLastLogTick = 0;
    logLine(std::string("[fog] toggle ") + (disabled ? "on" : "off"));
}

bool FogHooks::fogDisabled() {
    return gFogDisabled.load(std::memory_order_relaxed);
}

bool FogHooks::hookActive() {
    return gHookActive.load(std::memory_order_relaxed);
}
