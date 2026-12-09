#include "pch.h"
#include "NoRender.h"
#include "client/memory/hook/hooks/OptionHooks.h"
#include "client/event/events/TickEvent.h"
#include "client/event/events/FogColorEvent.h"
#include "mc/common/client/game/ClientInstance.h"
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>
#include <utility>

// G0th1c option table
//
// Reads the game's own option table and flips its hidden dev_* render switches.
// Layout comes from the SDK headers this client already ships:
//   Options  { void* unknown; std::array<std::unique_ptr<Option>, 776> options; }
//   Option   { vtable; std::unique_ptr<Impl> impl; }
//   Impl     { char pad[0x1CC]; OptionID id; }
//   BoolOption : Option { bool value; ... }
// The pointer comes from ClientInstance::getOptions() (field 0xE10) and only falls back to the
// Options::getGamma hook. Nothing is written unless 300+ of the 776 slots look like real options.
namespace {
    constexpr int optionsArrayOffset = 0x8;
    constexpr int optionCount = 776;
    constexpr int optionImplOffset = 0x8;
    constexpr int optionValueOffset = 0x10;
    constexpr int optionIdOffset = 0x1CC;
    constexpr int implScanLimit = 0x300;
    constexpr int implScanStep = 8;
    constexpr size_t maxNameLen = 96;
    constexpr int minPlausibleSlots = 300;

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

    bool readInt(uintptr_t addr, int& out) {
        __try {
            out = *reinterpret_cast<int*>(addr);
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

    // MSVC std::string: 16-byte buffer/pointer, size at +0x10, capacity at +0x18.
    bool readStdString(uintptr_t addr, char* buf, size_t cap) {
        __try {
            auto* raw = reinterpret_cast<unsigned char*>(addr);
            size_t len = *reinterpret_cast<size_t*>(raw + 16);
            if (len == 0 || len >= cap || len > 0x200) return false;
            const char* src = len < 16 ? reinterpret_cast<const char*>(raw) : *reinterpret_cast<const char* const*>(raw);
            if (!src) return false;
            memcpy(buf, src, len);
            buf[len] = 0;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    uintptr_t rawOptionsBase(bool& fromClientInstance) {
        fromClientInstance = false;
        if (auto* ci = SDK::ClientInstance::get()) {
            if (auto* opts = ci->getOptions()) {
                fromClientInstance = true;
                return reinterpret_cast<uintptr_t>(opts);
            }
        }
        return reinterpret_cast<uintptr_t>(OptionHooks::getOptionsInstance());
    }

    int countPlausibleSlots(uintptr_t base) {
        if (base < 0x10000) return 0;
        int good = 0;
        for (int i = 0; i < optionCount; i++) {
            uintptr_t obj = 0;
            if (!readPtr(base + optionsArrayOffset + static_cast<uintptr_t>(i) * 8, obj) || obj < 0x10000) continue;
            uintptr_t impl = 0;
            if (!readPtr(obj + optionImplOffset, impl) || impl < 0x10000) continue;
            int id = -1;
            if (!readInt(impl + optionIdOffset, id)) continue;
            if (id >= 0 && id < optionCount) good++;
        }
        return good;
    }

    struct OptionEntry {
        int index = -1;
        int id = -1;
        uintptr_t object = 0;
        bool value = false;
        std::string name;
    };

    struct Probe {
        uintptr_t base = 0;
        bool fromClientInstance = false;
        int plausible = 0;
        bool accepted = false;
    };

    Probe probe;

    const std::vector<OptionEntry>& optionTable() {
        static std::vector<OptionEntry> entries;
        static uintptr_t builtFor = 0;

        bool fromClientInstance = false;
        uintptr_t base = rawOptionsBase(fromClientInstance);

        probe = Probe {};
        probe.base = base;
        probe.fromClientInstance = fromClientInstance;
        if (!base) return entries;

        if (base == builtFor && !entries.empty()) {
            probe.plausible = static_cast<int>(entries.size());
            probe.accepted = true;
            return entries;
        }

        probe.plausible = countPlausibleSlots(base);
        if (probe.plausible < minPlausibleSlots) return entries;

        entries.clear();
        for (int i = 0; i < optionCount; i++) {
            uintptr_t obj = 0;
            if (!readPtr(base + optionsArrayOffset + static_cast<uintptr_t>(i) * 8, obj) || obj < 0x10000) continue;
            uintptr_t impl = 0;
            if (!readPtr(obj + optionImplOffset, impl) || impl < 0x10000) continue;

            OptionEntry e;
            e.index = i;
            e.object = obj;
            readInt(impl + optionIdOffset, e.id);
            readBool(obj + optionValueOffset, e.value);

            char name[maxNameLen] {};
            for (int off = 0; off < implScanLimit; off += implScanStep) {
                char buf[maxNameLen] {};
                if (!readStdString(impl + off, buf, sizeof(buf))) continue;
                if (strncmp(buf, "options.", 8) == 0) {
                    e.name = buf;
                    break;
                }
            }
            entries.push_back(std::move(e));
        }
        builtFor = base;
        probe.plausible = static_cast<int>(entries.size());
        probe.accepted = true;
        return entries;
    }

    const OptionEntry* findOption(const char* fullName) {
        for (const auto& e : optionTable()) {
            if (!e.name.empty() && strcmp(e.name.c_str(), fullName) == 0) return &e;
        }
        return nullptr;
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
        if (!slot.address) {
            if (auto* e = findOption(slot.name)) slot.address = e->object;
        }
        if (!slot.address) return false;
        bool current = false;
        if (!readBool(slot.address + optionValueOffset, current)) {
            slot.address = 0;
            return false;
        }
        if (current == value) return true;
        return writeBool(slot.address + optionValueOffset, value);
    }

    std::string hexString(uintptr_t value) {
        char buf[32] {};
        snprintf(buf, sizeof(buf), "0x%llx", static_cast<unsigned long long>(value));
        return std::string(buf);
    }

    bool writeToAppData(const std::wstring& relative, const std::string& text) {
        wchar_t dir[MAX_PATH] {};
        DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) return false;
        std::wstring full = std::wstring(dir) + L"\\" + relative;
        FILE* f = nullptr;
        if (_wfopen_s(&f, full.c_str(), L"w") != 0 || !f) return false;
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
        return true;
    }

    std::string sourceLine() {
        if (!probe.base) return "none";
        return probe.fromClientInstance ? "ClientInstance::getOptions (0xE10)" : "Options::getGamma hook";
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
    if (!dumped && !optionTable().empty()) {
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
    const auto& table = optionTable();

    std::string out = "G0th1c option table\n";
    out += "options base: " + (probe.base ? hexString(probe.base) : std::string("not found")) + "\n";
    out += "source: " + sourceLine() + "\n";
    out += "plausible slots: " + std::to_string(probe.plausible) + " of " + std::to_string(optionCount) + "\n";
    out += "accepted: " + std::string(probe.accepted ? "yes" : "no - nothing was written") + "\n";
    out += "entries with a readable name: " + std::to_string(table.size()) + "\n";
    out += "--- index id name value ---\n";
    for (const auto& e : table) {
        out += std::to_string(e.index) + " id=" + std::to_string(e.id) + " ";
        out += e.name.empty() ? std::string("(no name)") : e.name;
        out += e.value ? " = 1\n" : " = 0\n";
    }

    writeToAppData(L"Latite\\Logs\\norender-options.txt", out);
    // Same dump under the name the last build used, so the file asked for earlier still lands.
    writeToAppData(L"911-devoptions.txt", out);
}

void NoRender::logStatus() {
    optionTable();

    std::string out = "G0th1c No Render status\n";
    out += "options base: " + (probe.base ? std::string("found") : std::string("NOT FOUND")) + "\n";
    out += "source: " + sourceLine() + "\n";
    out += "plausible slots: " + std::to_string(probe.plausible) + " of " + std::to_string(optionCount);
    out += probe.accepted ? " (accepted)\n" : " (rejected, nothing written)\n";
    out += "named options: " + std::to_string(optionTable().size()) + "\n";

    OptionSlot* slots[] = { &particleSlot, &skySlot, &weatherSlot, &entitySlot,
                            &blockEntitySlot, &itemInHandSlot, &hudSlot, &chunkMapSlot };
    for (auto* slot : slots) {
        if (!slot->address) {
            if (auto* e = findOption(slot->name)) slot->address = e->object;
        }
        bool value = false;
        bool ok = slot->address != 0 && readBool(slot->address + optionValueOffset, value);
        out += std::string(slot->name) + ": ";
        out += ok ? (value ? "value 1\n" : "value 0\n") : "NOT FOUND\n";
    }
    out += fogFired ? "fog colour hook: fired\n" : "fog colour hook: not fired\n";

    writeToAppData(L"Latite\\Logs\\norender.log", out);
}
