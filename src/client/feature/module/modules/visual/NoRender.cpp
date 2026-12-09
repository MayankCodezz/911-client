#include "pch.h"
#include "NoRender.h"
#include "client/memory/hook/hooks/OptionHooks.h"
#include "client/event/events/TickEvent.h"
#include "client/event/events/FogColorEvent.h"
#include <cstring>
#include <cstdio>
#include <string>

namespace {
    // Layout of the game's own option objects (public 1.26 layout).
    constexpr int optionInfoOffset = 0x8;
    constexpr int optionValueOffset = 0x10;
    constexpr int optionNameOffset = 0x158;
    constexpr int firstOptionIndex = 4;
    constexpr int maxOptionIndex = 450;

    bool readPtr(uintptr_t addr, uintptr_t& out) {
        __try {
            out = *reinterpret_cast<uintptr_t*>(addr);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    bool readBool(uintptr_t addr, bool& out) {
        __try {
            out = *reinterpret_cast<bool*>(addr);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    bool writeBool(uintptr_t addr, bool val) {
        __try {
            *reinterpret_cast<bool*>(addr) = val;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    // Copies the contents of a std::string owned by the game into buf.
    bool readString(uintptr_t addr, char* buf, size_t cap) {
        __try {
            auto* str = reinterpret_cast<std::string*>(addr);
            auto len = str->size();
            if (len == 0 || len >= cap) return false;
            memcpy(buf, str->c_str(), len);
            buf[len] = 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    uintptr_t optionsBase() {
        auto base = reinterpret_cast<uintptr_t>(OptionHooks::getOptionsInstance());
        if (base < 0x10000) return 0;
        return base;
    }

    uintptr_t findOption(const char* fullName) {
        auto base = optionsBase();
        if (!base) return 0;
        char name[160];
        for (int i = firstOptionIndex; i < maxOptionIndex; i++) {
            uintptr_t opt = 0;
            if (!readPtr(base + static_cast<uintptr_t>(i) * 8, opt) || opt < 0x10000) continue;
            uintptr_t info = 0;
            if (!readPtr(opt + optionInfoOffset, info) || info < 0x10000) continue;
            if (!readString(info + optionNameOffset, name, sizeof(name))) continue;
            if (strcmp(name, fullName) == 0) return opt;
        }
        return 0;
    }

    struct OptionSlot {
        const char* name;
        uintptr_t address = 0;
    };

    OptionSlot particleSlot { "options.dev_disableRenderParticles" };
    OptionSlot skySlot { "options.dev_disableRenderSky" };
    OptionSlot weatherSlot { "options.dev_disableRenderWeather" };
    OptionSlot entitySlot { "options.dev_disableRenderEntities" };
    OptionSlot blockEntitySlot { "options.dev_disableRenderBlockEntities" };
    OptionSlot itemInHandSlot { "options.dev_disableRenderItemInHand" };
    OptionSlot hudSlot { "options.dev_disableRenderHud" };
    OptionSlot chunkMapSlot { "options.dev_showChunkMap" };

    bool applySlot(OptionSlot& slot, bool value) {
        if (!slot.address) slot.address = findOption(slot.name);
        if (!slot.address) return false;
        bool current = false;
        if (!readBool(slot.address + optionValueOffset, current)) {
            slot.address = 0;
            return false;
        }
        if (current == value) return true;
        return writeBool(slot.address + optionValueOffset, value);
    }
}

NoRender::NoRender()
    : Module("NoRender",
             L"No Render",
             L"Stops the game drawing particles, sky, weather, entities, block entities, the held item and the HUD. "
             L"Nothing is sent to the server.",
             GAME, nokeybind) {
    addSetting("fog", L"Fog", L"Clears fog in every dimension, including the Nether and underwater", fog);
    addSetting("particles", L"Particles", L"Stops particles (explosions, potions, splashes, smoke, flames)", particles);
    addSetting("sky", L"Sky", L"Stops drawing the sky, sun, moon and clouds", sky);
    addSetting("weather", L"Weather", L"Stops rain and snow", weather);
    addSetting("entities", L"Entities", L"Stops drawing mobs, players and item entities", entities);
    addSetting("blockEntities", L"Block Entities", L"Stops drawing chests, signs, banners and other block entities",
               blockEntities);
    addSetting("itemInHand", L"Item In Hand", L"Hides your hand and the held item", itemInHand);
    addSetting("hud", L"HUD", L"Hides the vanilla HUD (hotbar, hearts, hunger)", hud);
    addSetting("chunkMap", L"Chunk Map", L"Shows the game's chunk map overlay", chunkMap);

    listen<TickEvent>(static_cast<EventListenerFunc>(&NoRender::onTick));
    listen<FogColorEvent>(static_cast<EventListenerFunc>(&NoRender::onFogColor));
}

void NoRender::onEnable() {
    applyAll();
}

void NoRender::onDisable() {
    restoreAll();
}

void NoRender::onTick(Event& evG) {
    if (!dumped && optionsBase()) {
        dumpOptions();
        dumped = true;
    }
    applyAll();
    if (++statusTicks >= 120) {
        statusTicks = 0;
        logStatus();
    }
}

void NoRender::onFogColor(Event& evG) {
    fogFired = true;
    if (!std::get<BoolValue>(fog)) return;
    auto& ev = reinterpret_cast<FogColorEvent&>(evG);
    // Alpha 0 makes the fog blend a no-op: no fog colour and no distance haze.
    ev.setAlpha(0.f);
}

void NoRender::applyAll() {
    applySlot(particleSlot, std::get<BoolValue>(particles));
    applySlot(skySlot, std::get<BoolValue>(sky));
    applySlot(weatherSlot, std::get<BoolValue>(weather));
    applySlot(entitySlot, std::get<BoolValue>(entities));
    applySlot(blockEntitySlot, std::get<BoolValue>(blockEntities));
    applySlot(itemInHandSlot, std::get<BoolValue>(itemInHand));
    applySlot(hudSlot, std::get<BoolValue>(hud));
    applySlot(chunkMapSlot, std::get<BoolValue>(chunkMap));
}

void NoRender::restoreAll() {
    applySlot(particleSlot, false);
    applySlot(skySlot, false);
    applySlot(weatherSlot, false);
    applySlot(entitySlot, false);
    applySlot(blockEntitySlot, false);
    applySlot(itemInHandSlot, false);
    applySlot(hudSlot, false);
    applySlot(chunkMapSlot, false);
}

void NoRender::dumpOptions() {
    auto base = optionsBase();
    if (!base) return;

    std::string out = "911 option dump\n";
    char name[160];
    for (int i = firstOptionIndex; i < maxOptionIndex; i++) {
        uintptr_t opt = 0;
        if (!readPtr(base + static_cast<uintptr_t>(i) * 8, opt) || opt < 0x10000) continue;
        uintptr_t info = 0;
        if (!readPtr(opt + optionInfoOffset, info) || info < 0x10000) continue;
        if (!readString(info + optionNameOffset, name, sizeof(name))) continue;
        bool val = false;
        readBool(opt + optionValueOffset, val);
        out += std::to_string(i);
        out += " ";
        out += name;
        out += val ? " = 1\n" : " = 0\n";
    }

    wchar_t dir[MAX_PATH] {};
    DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    std::wstring full = std::wstring(dir) + L"\\911-devoptions.txt";
    FILE* f = nullptr;
    if (_wfopen_s(&f, full.c_str(), L"w") == 0 && f) {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
}

void NoRender::logStatus() {
    auto base = optionsBase();
    std::string out = "G0th1c No Render status\n";
    out += base ? "options instance: found\n"
                : "options instance: NOT FOUND - the Options::getGamma hook never fired on this build\n";

    OptionSlot* slots[] = { &particleSlot, &skySlot, &weatherSlot, &entitySlot,
                            &blockEntitySlot, &itemInHandSlot, &hudSlot, &chunkMapSlot };
    for (auto* slot : slots) {
        if (!slot->address) slot->address = findOption(slot->name);
        bool value = false;
        bool ok = slot->address != 0 && readBool(slot->address + optionValueOffset, value);
        out += std::string(slot->name) + ": ";
        out += ok ? (value ? "value 1\n" : "value 0\n") : "NOT FOUND\n";
    }
    out += fogFired ? "fog colour hook: fired\n" : "fog colour hook: not fired\n";

    wchar_t dir[MAX_PATH] {};
    DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    std::wstring full = std::wstring(dir) + L"\\Latite\\Logs\\norender.log";
    FILE* f = nullptr;
    if (_wfopen_s(&f, full.c_str(), L"w") == 0 && f) {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
}
