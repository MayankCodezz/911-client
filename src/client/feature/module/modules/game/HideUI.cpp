#include "pch.h"
#include "HideUI.h"
#include "client/event/events/PacketReceiveEvent.h"
#include "mc/common/network/packet/SetTitlePacket.h"
#include "mc/common/network/packet/TextPacket.h"
#include <string>

namespace {
    bool isKeyChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
               c == '-';
    }

    // Server packs (CubeCraft and friends) send their HUD text as translation keys. When the key is
    // not in the language file the game prints the key and its parameters, so the screen ends up
    // showing lines like "cc_hotbar_text*1000" or "battlearena_hud*textures/ui/game_icons/...".
    // Those lines are never text a player should see, so the whole line goes.
    bool looksLikeRawServerText(std::string const& s) {
        if (s.find("cc_") != std::string::npos) return true;
        if (s.find("textures/") != std::string::npos) return true;
        if (s.find("\xC3\x97") != std::string::npos) return true; // the game's key/parameter separator

        // "key*param", where the part before the star reads like a key
        for (size_t i = 1; i < s.size(); i++) {
            if (s[i] != '*') continue;
            size_t back = i;
            while (back > 0 && isKeyChar(s[back - 1])) back--;
            if (back < i && s.find('_', back) < i) return true;
        }

        // the whole line is a single key-looking token, e.g. "cc_hotbar_text" or "galaxite_kills"
        bool hasSpace = s.find(' ') != std::string::npos;
        bool hasUnderscore = s.find('_') != std::string::npos;
        if (!hasSpace && hasUnderscore && s.size() > 4) {
            bool allKeyChars = true;
            for (char c : s) {
                if (!isKeyChar(c)) {
                    allKeyChars = false;
                    break;
                }
            }
            if (allKeyChars) return true;
        }

        return false;
    }

    bool cleanServerText(std::string& s) {
        if (s.empty() || !looksLikeRawServerText(s)) return false;
        s.clear();
        return true;
    }
}

HideUI::HideUI()
    : Module("HideUI", L"Hide UI Text",
             L"Cuts the raw server text (cc_hotbar_text and friends) out of the actionbar and popups, and hides the "
             L"big title text.",
             GAME, nokeybind) {
    addSetting("stripKey", L"Remove Raw Server Text",
               L"Cuts unresolved server text keys out of the actionbar, titles and popups", stripKey);
    addSetting("hideTitle", L"Hide Titles", L"Hides the big full-screen title text", hideTitle);
    addSetting("hideSubtitle", L"Hide Subtitles", L"Hides the subtitle under the big title", hideSubtitle);

    listen<PacketReceiveEvent>(&HideUI::onPacketReceive);
    setEnabled(true);
}

void HideUI::afterLoadConfig() {
    // Older builds stored these off, and a stored value beats the default, so every config is
    // forced on here, old or new.
    stripKey = BoolValue(true);
    hideTitle = BoolValue(true);
    hideSubtitle = BoolValue(true);
}

void HideUI::onPacketReceive(Event& evG) {
    auto& ev = reinterpret_cast<PacketReceiveEvent&>(evG);
    auto* pkt = ev.getPacket();
    if (!pkt) return;

    const bool strip = std::get<BoolValue>(stripKey);
    auto id = pkt->getID();

    if (id == SDK::PacketID::SET_TITLE) {
        auto* t = static_cast<SDK::SetTitlePacket*>(pkt);
        if (!t) return;

        if (strip) cleanServerText(t->text);

        switch (t->type) {
        case SDK::TitleType::Title:
        case SDK::TitleType::TitleRaw:
            if (std::get<BoolValue>(hideTitle)) t->type = SDK::TitleType::Clear;
            break;
        case SDK::TitleType::Subtitle:
        case SDK::TitleType::SubtitleRaw:
            if (std::get<BoolValue>(hideSubtitle)) t->type = SDK::TitleType::Clear;
            break;
        default:
            break;
        }
    } else if (id == SDK::PacketID::TEXT) {
        if (!strip) return;
        auto* t = static_cast<SDK::TextPacket*>(pkt);
        if (!t) return;
        // Only the server's own HUD lines; player chat is left exactly as typed.
        if (t->type == SDK::TextPacketType::CHAT || t->type == SDK::TextPacketType::WHISPER ||
            t->type == SDK::TextPacketType::OBJECT_WHISPER) {
            return;
        }
        std::string* m = t->getMessage();
        if (m) cleanServerText(*m);
    }
}
