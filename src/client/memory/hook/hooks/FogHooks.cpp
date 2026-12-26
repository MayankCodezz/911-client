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
// vtable RVA 0x0E8DE6B0 slot 19; single direct caller is preRenderUpdate.
namespace {
    constexpr uintptr_t kSetupFogRva = 0x046AAB50;

    // member offsets, this-relative (validated from the function's own code)
    constexpr uintptr_t kCurStart  = 0x43C;  // mCurrentDistanceFog.mStart
    constexpr uintptr_t kCurEnd    = 0x440;  // mCurrentDistanceFog.mEnd
    constexpr uintptr_t kCurType   = 0x444;  // mCurrentDistanceFog.mType (0 = Fixed, 1 = Render)
    constexpr uintptr_t kLastStart = 0x458;  // mLastTargetDistanceFog.mStart
    constexpr uintptr_t kLastEnd   = 0x45C;  // mLastTargetDistanceFog.mEnd

    constexpr float kFarStart = 1.0e6f;
    constexpr float kFarEnd   = 2.0e6f;

    // first 64 bytes of the function; unique in .text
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
}

void __fastcall FogHooks::LevelRendererCamera_setupFog(void* self, SDK::ScreenContext* scn, float skyIntensityOverride) {
    setupFogHook->oFunc<decltype(&LevelRendererCamera_setupFog)>()(self, scn, skyIntensityOverride);

    if (!gFogDisabled.load(std::memory_order_relaxed)) return;

    auto* obj = static_cast<std::uint8_t*>(self);
    if (!obj) return;

    int type = *reinterpret_cast<int*>(obj + kCurType);
    if (type != 0 && type != 1) {
        // layout is not what we verified; never write
        if (!gLoggedGate.exchange(true)) logLine("[fog] mType gate failed, value=" + std::to_string(type) + " write skipped");
        return;
    }

    *reinterpret_cast<float*>(obj + kCurStart)  = kFarStart;
    *reinterpret_cast<float*>(obj + kCurEnd)    = kFarEnd;
    *reinterpret_cast<float*>(obj + kLastStart) = kFarStart;
    *reinterpret_cast<float*>(obj + kLastEnd)   = kFarEnd;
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
    logLine(std::string("[fog] toggle ") + (disabled ? "on" : "off"));
}

bool FogHooks::fogDisabled() {
    return gFogDisabled.load(std::memory_order_relaxed);
}

bool FogHooks::hookActive() {
    return gHookActive.load(std::memory_order_relaxed);
}
