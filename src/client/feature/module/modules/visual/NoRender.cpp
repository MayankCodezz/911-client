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
#include <filesystem>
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

    bool stateDirty = false;
    bool firstStatusLogged = false;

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
        bool found = false;
        int firstSeenValue = -1;
        int valueBefore = -1;
        int valueAfter = -1;
        bool wrote = false;
        bool readBackOk = false;
        bool refused = false;
        int lastRequested = -1;
    };

    OptionSlot particleSlot { "options.dev_disableRenderParticles" };
    OptionSlot skySlot { "options.dev_disableRenderSky" };
    OptionSlot weatherSlot { "options.dev_disableRenderWeather" };
    OptionSlot entitySlot { "options.dev_disableRenderEntities" };
    OptionSlot blockEntitySlot { "options.dev_disableRenderBlockEntities" };
    OptionSlot itemInHandSlot { "options.dev_disableRenderItemInHand" };
    OptionSlot hudSlot { "options.dev_disableRenderHud" };
    OptionSlot chunkMapSlot { "options.dev_showChunkMap" };
    OptionSlot fogQualitySlot { "options.volumetricFogQuality" };

    int fogQualityOriginal = -1;
    int fogQualityTarget = -1;
    int fogQualitySettled = -2;
    bool fogQualityDone = false;
    const int fogRecheckTicks = 300;
    std::string fogAttempts = "not run";

    int readIntAt(uintptr_t addr) {
        int value = -1;
        if (!readInt(addr, value)) return -1;
        return value;
    }

    bool writeIntAt(uintptr_t addr, int value) {
        __try {
            *reinterpret_cast<int*>(addr) = value;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
        return true;
    }

    // The only fog-named option this build has is volumetricFogQuality. Fog distance itself is
    // engine data with no setter here, so this switch is the one live lever.
    //
    // It is written once per state change, never per frame: every write makes the game
    // re-evaluate its options, and doing that 60 times a second is what made the client lag.
    // A read every fogRecheckTicks only re-applies if something changed the value behind us.
    int fogQualityRecheck = 0;

    void applyFogOptions(bool on) {
        if (!fogQualitySlot.address) {
            if (auto* e = findOption(fogQualitySlot.name)) fogQualitySlot.address = e->object;
        }
        if (!fogQualitySlot.address) {
            if (fogAttempts.empty()) fogAttempts = "volumetricFogQuality NOT FOUND\n";
            return;
        }

        int current = readIntAt(fogQualitySlot.address + optionValueOffset);
        if (fogQualityOriginal < 0 && current >= 0) fogQualityOriginal = current;
        int want = on ? 0 : fogQualityOriginal;
        if (want < 0) return;

        if (fogQualityDone && fogQualityTarget == want) {
            if (++fogQualityRecheck < fogRecheckTicks) return;
            fogQualityRecheck = 0;
            if (current == fogQualitySettled) return;
            fogQualityDone = false;
        }

        fogAttempts.clear();
        int after = current;
        if (on) {
            const int tries[3] = { 0, 3, 2 };
            for (int i = 0; i < 3; i++) {
                writeIntAt(fogQualitySlot.address + optionValueOffset, tries[i]);
                after = readIntAt(fogQualitySlot.address + optionValueOffset);
                fogAttempts += "volumetricFogQuality write " + std::to_string(tries[i]) + " -> " +
                               std::to_string(after) + "\n";
                if (after == tries[i]) break;
            }
        } else {
            writeIntAt(fogQualitySlot.address + optionValueOffset, want);
            after = readIntAt(fogQualitySlot.address + optionValueOffset);
            fogAttempts = "volumetricFogQuality restored " + std::to_string(want) + " -> " +
                          std::to_string(after) + "\n";
        }
        fogQualityTarget = want;
        fogQualitySettled = after;
        fogQualityDone = true;
        fogQualityRecheck = 0;
        stateDirty = true;
    }

    bool applySlot(OptionSlot& slot, bool value) {
        int requested = value ? 1 : 0;
        if (slot.lastRequested != requested) {
            slot.lastRequested = requested;
            slot.refused = false;
        }
        if (slot.refused) return false;
        if (!slot.address) {
            if (auto* e = findOption(slot.name)) slot.address = e->object;
        }
        if (!slot.address) {
            slot.found = false;
            return false;
        }
        slot.found = true;
        bool current = false;
        if (!readBool(slot.address + optionValueOffset, current)) {
            slot.address = 0;
            slot.found = false;
            return false;
        }
        if (slot.firstSeenValue < 0) slot.firstSeenValue = current ? 1 : 0;
        slot.valueBefore = current ? 1 : 0;
        if (current != value) {
            slot.wrote = writeBool(slot.address + optionValueOffset, value);
            stateDirty = true;
        }
        bool after = false;
        slot.readBackOk = readBool(slot.address + optionValueOffset, after);
        slot.valueAfter = slot.readBackOk ? (after ? 1 : 0) : -1;
        if (slot.wrote && slot.valueAfter != requested) {
            // The game did not keep the value. Stop writing it every frame; try again only
            // when the setting is toggled.
            slot.refused = true;
            stateDirty = true;
        }
        return current == value || slot.wrote;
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

    // ------------------------------------------------------------------
    // Data-driven no fog / no particles.
    //
    // Bedrock fog is data, not code: every biome points at a fog definition
    // through biomes_client.json, and the definitions live in a pack's fogs/
    // folder. So a small resource pack the client installs and turns on in
    // global_resource_packs.json clears fog without a single signature.
    // Particles use the vanilla particle atlas textures/particle/particles.png,
    // so a transparent copy of that file makes every particle invisible.
    // ------------------------------------------------------------------
    const char* packHeaderUuid = "3f6b1a52-7d1e-4a8c-9b21-5c0d7e9a1b30";
    const char* packModuleUuid = "3f6b1a52-7d1e-4a8c-9b21-5c0d7e9a1b31";
    const char* packFogId = "g0th1c:nofog";
    const wchar_t* packFolderName = L"G0th1cClean";
    const char* transparentPngB64 =
        "iVBORw0KGgoAAAANSUhEUgAAABAAAAAQCAYAAAAf8/9hAAAAEklEQVR42mNgGAWjYBSMAggAAAQQAAGvRYgsAAAAAElFTkSuQmCC";

    std::string packLog;
    bool packInitDone = false;
    bool packAvailable = false;
    bool lastNoFog = false;
    bool packModeLogged = false;
    bool packMissingLogged = false;
    bool lastNoParticles = false;
    std::vector<std::wstring> packDirs;
    std::vector<std::wstring> packRoots;
    std::wstring globalPacksPath;

    void packLogLine(const std::string& line) {
        packLog += line;
        packLog += "\n";
    }

    std::string toUtf8(const std::wstring& w) {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
        if (n <= 0) return {};
        std::string out(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
        return out;
    }

    std::wstring exeDirectory() {
        wchar_t buf[MAX_PATH] {};
        DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return {};
        std::wstring path(buf, n);
        auto pos = path.find_last_of(L"\\/");
        return pos == std::wstring::npos ? std::wstring() : path.substr(0, pos);
    }

    bool dirExists(const std::wstring& path) {
        std::error_code ec;
        return std::filesystem::is_directory(path, ec);
    }

    bool readWholeFile(const std::wstring& path, std::string& out) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
        char buf[8192];
        size_t n = 0;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
        fclose(f);
        return true;
    }

    bool writeWholeFile(const std::wstring& path, const std::string& text) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return false;
        fwrite(text.data(), 1, text.size(), f);
        fclose(f);
        return true;
    }

    std::string base64Decode(const std::string& in) {
        static const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        int val = 0;
        int bits = -8;
        for (unsigned char c : in) {
            auto pos = alphabet.find(static_cast<char>(c));
            if (pos == std::string::npos) continue;
            val = (val << 6) + static_cast<int>(pos);
            bits += 6;
            if (bits >= 0) {
                out.push_back(static_cast<char>((val >> bits) & 0xFF));
                bits -= 8;
            }
        }
        return out;
    }

    std::string packManifestJson() {
        std::string out = "{\n  \"format_version\": 2,\n  \"header\": {\n";
        out += "    \"name\": \"G0th1c No Render\",\n";
        out += "    \"description\": \"Part of the G0th1c client, its No Render module. It clears fog and hides "
               "particles and changes nothing else. The client manages it, you never need to touch it.\",\n";
        out += std::string("    \"uuid\": \"") + packHeaderUuid + "\",\n";
        out += "    \"version\": [1, 0, 0],\n";
        out += "    \"min_engine_version\": [1, 20, 0]\n  },\n";
        out += "  \"modules\": [\n    {\n      \"type\": \"resources\",\n";
        out += std::string("      \"uuid\": \"") + packModuleUuid + "\",\n";
        out += "      \"version\": [1, 0, 0]\n    }\n  ]\n}\n";
        return out;
    }

    std::string fogDefinitionJson(bool noFog) {
        auto block = [noFog](const char* kind, const char* start, const char* end, const char* color, const char* type) {
            std::string s = std::string("      \"") + kind + "\": {";
            if (noFog) {
                s += "\"fog_start\": 4096.0, \"fog_end\": 8192.0, \"fog_color\": \"#000000\", \"render_distance_type\": \"fixed\"";
            } else {
                s += std::string("\"fog_start\": ") + start + ", \"fog_end\": " + end + ", \"fog_color\": \"" + color +
                     "\", \"render_distance_type\": \"" + type + "\"";
            }
            s += "}";
            return s;
        };
        std::string out = "{\n  \"format_version\": \"1.16.100\",\n  \"minecraft:fog_settings\": {\n";
        out += std::string("    \"description\": {\n      \"identifier\": \"") + packFogId + "\"\n    },\n";
        out += "    \"distance\": {\n";
        out += block("air", "0.92", "1.0", "#ABD2FF", "render") + ",\n";
        out += block("weather", "0.23", "0.7", "#666666", "render") + ",\n";
        out += block("water", "0", "60.0", "#44AFF5", "fixed") + ",\n";
        out += block("lava", "0", "0.64", "#991A00", "fixed") + ",\n";
        out += block("lava_resistance", "2.0", "4.0", "#991A00", "fixed") + "\n";
        out += "    }\n  }\n}\n";
        return out;
    }

    std::string biomesClientJson(const std::string& vanilla, int& rewritten) {
        rewritten = 0;
        if (vanilla.empty()) {
            return std::string("{\n  \"biomes\": {\n    \"default\": {\n      \"fog_identifier\": \"") + packFogId +
                   "\"\n    }\n  }\n}\n";
        }
        std::string out = vanilla;
        const std::string key = "\"fog_identifier\"";
        size_t pos = 0;
        while ((pos = out.find(key, pos)) != std::string::npos) {
            size_t colon = out.find(':', pos + key.size());
            if (colon == std::string::npos) break;
            size_t q1 = out.find('"', colon);
            if (q1 == std::string::npos) break;
            size_t q2 = out.find('"', q1 + 1);
            if (q2 == std::string::npos) break;
            out.replace(q1 + 1, q2 - q1 - 1, packFogId);
            rewritten++;
            pos = q1 + 1 + 10;
        }
        return out;
    }

    std::vector<std::wstring> comMojangCandidates() {
        std::vector<std::wstring> out;
        std::wstring dir = exeDirectory();
        std::wstring family;
        if (!dir.empty()) {
            auto pos = dir.find_last_of(L"\\/");
            std::wstring leaf = pos == std::wstring::npos ? dir : dir.substr(pos + 1);
            std::vector<std::wstring> parts;
            size_t start = 0;
            while (start <= leaf.size()) {
                auto next = leaf.find(L'_', start);
                if (next == std::wstring::npos) {
                    parts.push_back(leaf.substr(start));
                    break;
                }
                parts.push_back(leaf.substr(start, next - start));
                start = next + 1;
            }
            if (parts.size() >= 3 && !parts.front().empty() && !parts.back().empty()) {
                family = parts.front() + L"_" + parts.back();
            }
        }
        wchar_t local[MAX_PATH] {};
        DWORD ln = GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
        if (ln > 0 && ln < MAX_PATH) {
            std::wstring base = std::wstring(local) + L"\\Packages\\";
            if (!family.empty()) out.push_back(base + family + L"\\LocalState\\games\\com.mojang");
            out.push_back(base + L"Microsoft.MinecraftUWP_8wekyb3d8bbwe\\LocalState\\games\\com.mojang");
        }
        wchar_t roaming[MAX_PATH] {};
        DWORD rn = GetEnvironmentVariableW(L"APPDATA", roaming, MAX_PATH);
        if (rn > 0 && rn < MAX_PATH) {
            out.push_back(std::wstring(roaming) + L"\\Minecraft Bedrock\\Users\\Shared\\games\\com.mojang");
        }
        return out;
    }

    std::wstring findComMojang() {
        for (const auto& candidate : comMojangCandidates()) {
            bool ok = dirExists(candidate);
            packLogLine(std::string("com.mojang candidate: ") + toUtf8(candidate) + (ok ? " [exists]" : " [missing]"));
            if (ok) return candidate;
        }
        return {};
    }

    std::wstring findGlobalPacksFile(const std::wstring& comMojang) {
        const std::wstring direct[] = { comMojang + L"\\minecraftpe\\global_resource_packs.json",
                                        comMojang + L"\\global_resource_packs.json" };
        for (const auto& path : direct) {
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) return path;
        }
        std::error_code ec;
        for (auto it = std::filesystem::recursive_directory_iterator(
                 comMojang, std::filesystem::directory_options::skip_permission_denied, ec);
             it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
            if (ec) break;
            if (it.depth() > 2) {
                it.disable_recursion_pending();
                continue;
            }
            std::error_code ec2;
            if (it->is_directory(ec2) && it->path().filename() == L"minecraftWorlds") {
                it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(ec2) && it->path().filename() == L"global_resource_packs.json") {
                return it->path().wstring();
            }
        }
        return {};
    }

    std::wstring findVanillaBiomesClient(const std::wstring& comMojang) {
        std::vector<std::wstring> candidates;
        std::wstring exe = exeDirectory();
        if (!exe.empty()) {
            candidates.push_back(exe + L"\\data\\resource_packs\\vanilla\\biomes_client.json");
            candidates.push_back(exe + L"\\data\\biomes_client.json");
        }
        candidates.push_back(comMojang + L"\\resource_packs\\vanilla\\biomes_client.json");
        for (const auto& path : candidates) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(path, ec)) return path;
        }
        return {};
    }

    bool fileHasUuid(const std::wstring& path) {
        std::string text;
        if (!readWholeFile(path, text)) return false;
        return text.find(packHeaderUuid) != std::string::npos;
    }

    // Adds this pack's entry to one pack list file, creating the file when it is missing.
    bool registerInFile(const std::wstring& file, bool& created) {
        created = false;
        std::error_code ec;
        bool exists = std::filesystem::is_regular_file(file, ec);
        std::string text;
        if (exists && !readWholeFile(file, text)) {
            packLogLine("could not read " + toUtf8(file));
            return false;
        }
        if (text.find(packHeaderUuid) != std::string::npos) return true;
        const std::string entry = std::string("{\"pack_id\":\"") + packHeaderUuid + "\",\"version\":[1,0,0]}";
        bool blank = text.find_first_not_of(" \t\r\n") == std::string::npos;
        if (!exists || blank) {
            std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
            if (!writeWholeFile(file, "[\n  " + entry + "\n]\n")) return false;
            created = true;
            return true;
        }
        auto close = text.find_last_of(']');
        if (close == std::string::npos) {
            packLogLine("no closing bracket in " + toUtf8(file) + ", left untouched");
            return false;
        }
        std::string head = text.substr(0, close);
        while (!head.empty() && (head.back() == ' ' || head.back() == '\n' || head.back() == '\r' || head.back() == '\t')) {
            head.pop_back();
        }
        auto open = head.find('[');
        bool emptyArray = open != std::string::npos && head.find_first_not_of(" \t\r\n", open + 1) == std::string::npos;
        std::string updated = head + (emptyArray ? "" : ",") + "\n  " + entry + "\n]" + text.substr(close + 1);
        if (!std::filesystem::exists(file + L".g0th1c.bak", ec)) {
            writeWholeFile(file + L".g0th1c.bak", text);
        }
        return writeWholeFile(file, updated);
    }

    // The global list is read from one of two places depending on the build, so write both.
    void registerGlobally(const std::wstring& comMojang) {
        const std::wstring files[] = { comMojang + L"\\minecraftpe\\global_resource_packs.json",
                                       comMojang + L"\\global_resource_packs.json" };
        for (const auto& file : files) {
            bool created = false;
            bool ok = registerInFile(file, created);
            packLogLine(std::string("global list ") + (created ? "created " : "updated ") + toUtf8(file) +
                        (ok ? " [entry present]" : " [FAILED]"));
        }
    }

    // A world only applies the packs its own list names, so every world gets the entry too.
    void registerInWorlds(const std::wstring& comMojang) {
        const std::wstring roots[] = { comMojang + L"\\minecraftWorlds", comMojang + L"\\worlds" };
        int worlds = 0;
        for (const auto& root : roots) {
            std::error_code ec;
            if (!std::filesystem::is_directory(root, ec)) continue;
            std::filesystem::directory_iterator it(root, ec);
            for (; it != std::filesystem::directory_iterator(); it.increment(ec)) {
                if (ec) break;
                std::error_code ec2;
                if (!it->is_directory(ec2)) continue;
                std::wstring dir = it->path().wstring();
                std::error_code ec3;
                bool isWorld = std::filesystem::is_regular_file(dir + L"\\level.dat", ec3) ||
                               std::filesystem::is_directory(dir + L"\\db", ec3);
                if (!isWorld) continue;
                worlds++;
                std::wstring file = dir + L"\\world_resource_packs.json";
                bool created = false;
                bool ok = registerInFile(file, created);
                packLogLine("world " + toUtf8(it->path().filename().wstring()) + ": " +
                            (created ? "created " : "updated ") + toUtf8(file) +
                            (ok ? " [entry present]" : " [FAILED]"));
            }
        }
        if (worlds == 0) packLogLine("worlds: none found to register in");
    }

    bool installInto(const std::wstring& comMojang) {
        std::error_code ec;
        std::wstring resourcePacks = comMojang + L"\\resource_packs";
        std::filesystem::create_directories(resourcePacks, ec);
        std::wstring dir = resourcePacks + L"\\" + packFolderName;
        std::filesystem::create_directories(dir + L"\\fogs", ec);
        std::filesystem::create_directories(dir + L"\\textures\\particle", ec);
        if (!writeWholeFile(dir + L"\\manifest.json", packManifestJson())) {
            packLogLine("could not write manifest.json in " + toUtf8(comMojang));
            return false;
        }
        std::string vanilla;
        std::wstring vanillaPath = findVanillaBiomesClient(comMojang);
        if (!vanillaPath.empty() && readWholeFile(vanillaPath, vanilla)) {
            packLogLine("biomes_client.json derived from " + toUtf8(vanillaPath));
        } else {
            vanilla.clear();
            packLogLine("vanilla biomes_client.json not found, using a default-only file");
        }
        int rewritten = 0;
        std::string biomes = biomesClientJson(vanilla, rewritten);
        packLogLine("fog identifiers pointed at " + std::string(packFogId) + ": " + std::to_string(rewritten));
        if (!writeWholeFile(dir + L"\\biomes_client.json", biomes)) {
            packLogLine("could not write biomes_client.json in " + toUtf8(comMojang));
            return false;
        }
        if (!writeWholeFile(dir + L"\\fogs\\nofog.json", fogDefinitionJson(true))) {
            packLogLine("could not write the fog definition in " + toUtf8(comMojang));
        }
        std::string png = base64Decode(transparentPngB64);
        if (png.empty() || !writeWholeFile(dir + L"\\textures\\particle\\particles.png", png)) {
            packLogLine("could not write the transparent particle atlas in " + toUtf8(comMojang));
        } else {
            packLogLine("transparent particle atlas written (" + std::to_string(png.size()) + " bytes)");
        }
        registerGlobally(comMojang);
        registerInWorlds(comMojang);
        packDirs.push_back(dir);
        packRoots.push_back(comMojang);
        return true;
    }

    // Reads the disk back and states plainly whether the pack is registered where the game looks.
    std::string verdictLines() {
        std::string out = "G0th1c content pack v1.24\n";
        if (packRoots.empty()) out += "pack folder: none installed\n";
        bool anyListed = false;
        bool anyManifest = false;
        for (size_t i = 0; i < packRoots.size(); i++) {
            const std::wstring& root = packRoots[i];
            std::error_code ec;
            std::wstring dir = i < packDirs.size() ? packDirs[i] : (root + L"\\resource_packs\\" + packFolderName);
            bool folder = std::filesystem::is_directory(dir, ec);
            bool manifest = std::filesystem::is_regular_file(dir + L"\\manifest.json", ec);
            if (manifest) anyManifest = true;
            out += "pack folder: " + toUtf8(dir) + (folder ? " [exists]" : " [MISSING]") + "\n";
            out += "manifest: " + toUtf8(dir + L"\\manifest.json") + (manifest ? " [exists]" : " [MISSING]") + "\n";
            const std::wstring files[] = { root + L"\\minecraftpe\\global_resource_packs.json",
                                           root + L"\\global_resource_packs.json" };
            for (const auto& file : files) {
                bool has = fileHasUuid(file);
                if (has) anyListed = true;
                out += "listed globally " + toUtf8(file) + (has ? " [yes]" : " [no]") + "\n";
            }
            const std::wstring wroots[] = { root + L"\\minecraftWorlds", root + L"\\worlds" };
            int worlds = 0;
            int listed = 0;
            for (const auto& wroot : wroots) {
                std::error_code ec2;
                if (!std::filesystem::is_directory(wroot, ec2)) continue;
                std::filesystem::directory_iterator it(wroot, ec2);
                for (; it != std::filesystem::directory_iterator(); it.increment(ec2)) {
                    if (ec2) break;
                    std::error_code ec3;
                    if (!it->is_directory(ec3)) continue;
                    std::wstring wdir = it->path().wstring();
                    bool isWorld = std::filesystem::is_regular_file(wdir + L"\\level.dat", ec3) ||
                                   std::filesystem::is_directory(wdir + L"\\db", ec3);
                    if (!isWorld) continue;
                    worlds++;
                    bool has = fileHasUuid(wdir + L"\\world_resource_packs.json");
                    if (has) listed++;
                    out += "listed in world " + toUtf8(it->path().filename().wstring()) + (has ? " [yes]" : " [no]") + "\n";
                }
            }
            if (worlds == 0) {
                out += "worlds: none found\n";
            } else {
                out += "worlds listed: " + std::to_string(listed) + " of " + std::to_string(worlds) + "\n";
            }
        }
        bool active = anyManifest && anyListed;
        out += std::string("should be active: ") + (active ? "yes" : "NO") +
               (anyManifest ? "" : " (no manifest on disk)") +
               (anyListed ? "" : " (nothing lists the pack)") + "\n";
        return out;
    }

    void flushLog(const std::string& note) {
        wchar_t dir[MAX_PATH] {};
        DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) return;
        std::wstring logs = std::wstring(dir) + L"\\Latite\\Logs";
        std::error_code ec;
        std::filesystem::create_directories(logs, ec);
        std::string report = verdictLines();
        report += "note: " + note + "\n";
        report += "--- install ---\n";
        report += packLog;
        writeToAppData(L"Latite\\Logs\\nofog.log", report);
    }

    void initContentPack() {
        packInitDone = true;
        auto candidates = comMojangCandidates();
        int installed = 0;
        for (const auto& candidate : candidates) {
            bool ok = dirExists(candidate);
            packLogLine(std::string("com.mojang candidate: ") + toUtf8(candidate) + (ok ? " [exists]" : " [missing]"));
            if (!ok) continue;
            if (installInto(candidate)) installed++;
        }
        if (installed == 0) {
            packLogLine("no com.mojang folder found, nothing installed");
            return;
        }
        packLogLine("installed into " + std::to_string(installed) + " com.mojang folder(s)");
        // installInto wrote the cleared fog and the transparent atlas, so the first mode
        // change has to compare against that, not against vanilla.
        lastNoFog = true;
        lastNoParticles = true;
        packAvailable = true;
    }

    void applyContentPack(bool noFog, bool noParticles) {
        if (!packInitDone) initContentPack();
        if (!packAvailable) {
            if (!packMissingLogged) {
                packMissingLogged = true;
                flushLog("no pack installed");
            }
            return;
        }
        bool modeChanged = noFog != lastNoFog || noParticles != lastNoParticles;
        if (modeChanged) {
            lastNoFog = noFog;
            lastNoParticles = noParticles;
            std::error_code ec;
            for (const auto& dir : packDirs) {
                if (!writeWholeFile(dir + L"\\fogs\\nofog.json", fogDefinitionJson(noFog))) {
                    packLogLine("could not write the fog definition in " + toUtf8(dir));
                }
                std::wstring atlas = dir + L"\\textures\\particle\\particles.png";
                if (noParticles) {
                    std::string png = base64Decode(transparentPngB64);
                    if (!png.empty()) writeWholeFile(atlas, png);
                } else {
                    std::filesystem::remove(atlas, ec);
                }
            }
            packLogLine(std::string("mode: fog ") + (noFog ? "cleared" : "vanilla") + ", particles " +
                        (noParticles ? "hidden" : "visible") + " - takes effect after Minecraft restarts");
        }
        // Only on a real change. This used to run every tick, which meant a disk write per frame
        // and was the main source of the stutter while the module was on.
        if (modeChanged || !packModeLogged) {
            packModeLogged = true;
            flushLog(std::string("mode fog ") + (noFog ? "cleared" : "vanilla") + ", particles " +
                     (noParticles ? "hidden" : "visible"));
        }
    }

}

static NoRender* g_instance = nullptr;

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

    g_instance = this;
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
    // No timer. The log is written when something actually changed, so a steady state costs
    // nothing and nothing touches the disk while he plays.
    if (stateDirty || !firstStatusLogged) {
        logStatus();
        stateDirty = false;
        firstStatusLogged = true;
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
    applyContentPack(std::get<BoolValue>(fog), std::get<BoolValue>(particles));
    applySlot(particleSlot, std::get<BoolValue>(particles));
    applyFogOptions(std::get<BoolValue>(fog));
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

    std::string out = "G0th1c v1.24 option table\n";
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
        out += std::string(slot->name) + ": found " + (slot->found ? "1" : "0") +
               " first " + std::to_string(slot->firstSeenValue) +
               " before " + std::to_string(slot->valueBefore) +
               " wrote " + (slot->wrote ? "1" : "0") +
               " after " + std::to_string(slot->valueAfter) +
               (slot->refused ? " refused" : "") + "\n";
    }
    out += "fog switch: " + fogAttempts;
    out += "fog quality now: " + std::to_string(fogQualitySettled) + " (wanted " +
           std::to_string(fogQualityTarget) + ", original " + std::to_string(fogQualityOriginal) + ")\n";
    int fogNames = 0;
    for (const auto& e : optionTable()) {
        if (e.name.empty()) continue;
        std::string lower = e.name;
        for (auto& ch : lower) ch = static_cast<char>(::tolower(static_cast<unsigned char>(ch)));
        if (lower.find("fog") == std::string::npos) continue;
        fogNames++;
        out += "fog option: " + e.name + (e.value ? " = 1\n" : " = 0\n");
    }
    out += "fog options found: " + std::to_string(fogNames) + "\n";
    out += fogFired ? "fog colour hook: fired\n" : "fog colour hook: not fired\n";

    writeToAppData(L"Latite\\Logs\\norender.log", out);
}

void NoRender::installPackAtStartup() {
    // Runs once per launch from the client startup thread, before any module runs.
    applyContentPack(true, true);
}

void g0th1cInstallPackAtStartup() {
    if (g_instance) g_instance->installPackAtStartup();
}
