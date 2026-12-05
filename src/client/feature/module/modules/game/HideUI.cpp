#include "pch.h"
#include "HideUI.h"
#include "mc/common/network/packet/SetTitlePacket.h"
#include "mc/common/network/packet/TextPacket.h"

namespace {
    // Removes every "cc_hotbar_text=<digits>" key from the text. Returns true if something was removed.
    bool stripHotbarKey(std::string& s) {
        static const std::string key = "cc_hotbar_text=";
        bool changed = false;
        size_t pos = 0;
        while ((pos = s.find(key, pos)) != std::string::npos) {
            size_t end = pos + key.size();
            while (end < s.size() && s[end] >= '0' && s[end] <= '9') end++;
            s.erase(pos, end - pos);
            changed = true;
        }
        return changed;
    }
}

HideUI::HideUI()
    : Module("HideUI", L"Hide UI Text", L"Hides the raw cc_hotbar_text key on the actionbar and big title text (kill messages).",
             GAME, nokeybind) {
    addSetting("stripKey", L"Remove cc_hotbar_text", L"Cuts the raw cc_hotbar_text=NNN key out of actionbar text", stripKey);
    addSetting("hideTitle", L"Hide Titles", L"Hides the big full-screen title text", hideTitle);
    addSetting("hideSubtitle", L"Hide Subtitles", L"Hides the subtitle under the big title", hideSubtitle);

    listen<PacketReceiveEvent>(&HideUI::onPacketReceive);
    setEnabled(true);
}

void HideUI::onPacketReceive(Event& evG) {
    auto& ev = reinterpret_cast<PacketReceiveEvent&>(evG);
    auto* pkt = ev.getPacket();
    if (!pkt) return;

    auto id = pkt->getID();
    if (id == SDK::PacketID::SET_TITLE) {
        auto* t = static_cast<SDK::SetTitlePacket*>(pkt);
        switch (t->type) {
        case SDK::TitleType::Actionbar:
        case SDK::TitleType::ActionbarRaw:
            if (std::get<BoolValue>(stripKey)) stripHotbarKey(t->text);
            break;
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
        auto* t = static_cast<SDK::TextPacket*>(pkt);
        if ((t->type == SDK::TextPacketType::TIP || t->type == SDK::TextPacketType::JUKEBOX_POPUP) &&
            std::get<BoolValue>(stripKey)) {
            std::string* m = t->getMessage();
            if (m) stripHotbarKey(*m);
        }
    }
}
