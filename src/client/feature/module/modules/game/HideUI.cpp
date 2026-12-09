#include "pch.h"
#include "HideUI.h"
#include "client/event/events/PacketReceiveEvent.h"
#include "client/event/events/RenderLayerEvent.h"
#include "client/input/Typing911.h"
#include "mc/common/client/gui/ScreenView.h"
#include "mc/common/client/gui/controls/VisualTree.h"
#include "mc/common/client/gui/controls/UIControl.h"
#include "mc/common/network/packet/SetTitlePacket.h"
#include "mc/common/network/packet/TextPacket.h"
#include <memory>
#include <string>
#include <vector>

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

    bool nameLooksLikeChat(std::string name) {
        for (auto& c : name) {
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        return name.find("chat") != std::string::npos;
    }

    // Moves a control out of the screen and back, the same way the vanilla chat panel is hidden.
    void shiftControl(SDK::UIControl* control, bool hide) {
        if (!control) return;
        if (hide) {
            if (control->position.x < 20000.f) control->position.x += 20000.f;
        } else {
            if (control->position.x > 20000.f) control->position.x -= 20000.f;
        }
        control->updatePos();
        control->getDescendants([](std::shared_ptr<SDK::UIControl> child) {
            if (child) child->updatePos();
        });
    }
}

HideUI::HideUI()
    : Module("HideUI", L"Hide UI Text",
             L"Hides the raw cc_hotbar_text key on the actionbar, the big title text, and the game's chat UI "
             L"(including server packs like CubeCraft) while the Java chat box is open.",
             GAME, nokeybind) {
    addSetting("stripKey", L"Remove cc_hotbar_text", L"Cuts the raw cc_hotbar_text=NNN key out of actionbar text",
               stripKey);
    addSetting("hideTitle", L"Hide Titles", L"Hides the big full-screen title text", hideTitle);
    addSetting("hideSubtitle", L"Hide Subtitles", L"Hides the subtitle under the big title", hideSubtitle);
    addSetting("hideChatUI", L"Hide Chat UI While Typing",
               L"Hides the game's chat UI (vanilla or server pack) while the Java chat box is open", hideChatUI);
    addSetting("hideChatUIAlways", L"Hide Chat UI Always",
               L"Hides the game's chat UI all the time, not only while typing", hideChatUIAlways);

    listen<PacketReceiveEvent>(&HideUI::onPacketReceive);
    listen<RenderLayerEvent>(&HideUI::onRenderLayer, true);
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

void HideUI::onRenderLayer(Event& evG) {
    auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
    auto* view = ev.getScreenView();
    if (!view || !view->visualTree || !view->visualTree->rootControl) return;

    const bool hide =
        std::get<BoolValue>(hideChatUIAlways) || (std::get<BoolValue>(hideChatUI) && g911Typing.load());

    std::vector<SDK::UIControl*> targets;
    view->visualTree->rootControl->getDescendants([&targets](std::shared_ptr<SDK::UIControl> control) {
        if (control && nameLooksLikeChat(control->name)) targets.push_back(control.get());
    });

    for (auto* control : targets) {
        shiftControl(control, hide);
    }
}
