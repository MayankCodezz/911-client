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

    // End of one parameter that follows a '*' separator. Numeric parameters stop at the first
    // character that is not a digit, so "cc_hotbar_text*1000Objective: ..." keeps the "Objective:".
    size_t skipParam(std::string const& s, size_t i) {
        if (i >= s.size()) return i;
        if (s[i] >= '0' && s[i] <= '9') {
            while (i < s.size() && s[i] >= '0' && s[i] <= '9') i++;
            return i;
        }
        while (i < s.size() && (isKeyChar(s[i]) || s[i] == ':' || s[i] == '/')) i++;
        return i;
    }

    // Server packs (CubeCraft and friends) send their HUD text as translation keys. When the key is
    // not in the language file the game prints the key and its parameters, so the screen ends up
    // showing things like "cc_hotbar_text*1000" or "battlearena_hud*textures/ui/game_icons/...".
    // Cut those out and leave the rest of the line alone.
    bool stripRawKeys(std::string& s) {
        bool changed = false;

        // The game joins a key and its parameters with U+00D7; treat it as the same separator.
        for (size_t i = 0; i + 2 < s.size();) {
            if (static_cast<unsigned char>(s[i]) == 0xC3 && static_cast<unsigned char>(s[i + 1]) == 0x97) {
                s.replace(i, 2, "*");
                changed = true;
                continue;
            }
            i++;
        }

        for (size_t i = 0; i < s.size();) {
            bool junk = s.compare(i, 3, "cc_") == 0 || s.compare(i, 9, "textures/") == 0;

            if (!junk && s[i] == '*') {
                size_t back = i;
                while (back > 0 && isKeyChar(s[back - 1])) back--;
                junk = back < i && s.find('_', back) < i;
            }

            if (!junk) {
                i++;
                continue;
            }

            size_t start = i;
            while (start > 0 && isKeyChar(s[start - 1])) start--;

            size_t end = i;
            while (end < s.size() && (isKeyChar(s[end]) || s[end] == ':' || s[end] == '/')) end++;
            while (end < s.size() && s[end] == '*') {
                end = skipParam(s, end + 1);
            }

            s.erase(start, end - start);
            changed = true;
            i = start;
        }

        while (!s.empty() && (s.front() == ' ' || s.front() == '\n' || s.front() == '\r')) s.erase(s.begin());

        return changed;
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

        if (strip && !t->text.empty()) stripRawKeys(t->text);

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
        if (t->type != SDK::TextPacketType::TIP && t->type != SDK::TextPacketType::POPUP &&
            t->type != SDK::TextPacketType::JUKEBOX_POPUP && t->type != SDK::TextPacketType::SYSTEM_MESSAGE) {
            return;
        }
        std::string* m = t->getMessage();
        if (m && !m->empty()) stripRawKeys(*m);
    }
}
