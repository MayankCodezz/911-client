#include "pch.h"
#include "HideUI.h"
#include "client/event/events/PacketReceiveEvent.h"
#include "client/event/events/RenderLayerEvent.h"
#include "mc/common/client/gui/ScreenView.h"
#include "mc/common/client/gui/controls/VisualTree.h"
#include "mc/common/client/gui/controls/UIControl.h"
#include "mc/common/network/packet/SetTitlePacket.h"
#include "mc/common/network/packet/TextPacket.h"
#include <memory>
#include <string>
#include <vector>

namespace {
    constexpr float kOffscreen = 20000.f;

    bool isKeyChar(char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.' ||
               c == '-';
    }

    // Server packs send their HUD text as translation keys. When a key is not in the language file
    // the game prints the key and its parameters, e.g. "cc_hotbar_text*1000".
    bool looksLikeRawServerText(std::string const& s) {
        if (s.find("cc_") != std::string::npos) return true;
        if (s.find("textures/") != std::string::npos) return true;
        if (s.find("\xC3\x97") != std::string::npos) return true;

        for (size_t i = 1; i < s.size(); i++) {
            if (s[i] != '*') continue;
            size_t back = i;
            while (back > 0 && isKeyChar(s[back - 1])) back--;
            if (back < i && s.find('_', back) < i) return true;
        }

        bool hasSpace = s.find(' ') != std::string::npos;
        bool hasUnderscore = s.find('_') != std::string::npos;
        if (!hasSpace && hasUnderscore && s.size() > 4) {
            for (char c : s) {
                if (!isKeyChar(c)) return false;
            }
            return true;
        }
        return false;
    }

    bool cleanServerText(std::string& s) {
        if (s.empty() || !looksLikeRawServerText(s)) return false;
        s.clear();
        return true;
    }

    // The same trick the vanilla chat panel uses: park the control off the right edge of the screen.
    void parkControl(SDK::UIControl* control) {
        if (!control) return;
        if (control->position.x < kOffscreen) control->position.x += kOffscreen;
        control->getDescendants([](std::shared_ptr<SDK::UIControl> child) {
            if (child) child->updatePos();
        });
        control->updatePos();
    }

    bool isTitleControl(std::string const& name) {
        return name == "hud_title_text" || name == "title_frame" || name == "subtitle_frame";
    }
}

HideUI::HideUI()
    : Module("HideUI", L"Hide UI Text",
             L"Hides the game's big title text, including server text that shows up unresolved like "
             L"cc_hotbar_text, and cuts raw server text keys out of the actionbar and popups.",
             GAME, nokeybind) {
    addSetting("stripKey", L"Remove Raw Server Text",
               L"Cuts unresolved server text keys out of the actionbar, titles and popups", stripKey);
    addSetting("hideTitle", L"Hide Titles", L"Hides the big full-screen title and subtitle text", hideTitle);
    addSetting("hideSubtitle", L"Hide Subtitles", L"Hides the subtitle line when titles are kept", hideSubtitle);

    listen<PacketReceiveEvent>(&HideUI::onPacketReceive);
    listen<RenderLayerEvent>(&HideUI::onRenderLayer, true, 20);
    setEnabled(true);
}

void HideUI::afterLoadConfig() {
    // Older builds stored these off, and a stored value beats the default, so every config is
    // forced on here, old or new.
    stripKey = BoolValue(true);
    hideTitle = BoolValue(true);
    hideSubtitle = BoolValue(true);
}

void HideUI::onRenderLayer(Event& evG) {
    auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
    auto* view = ev.getScreenView();
    if (!view || !view->visualTree || !view->visualTree->rootControl) return;

    auto* root = view->visualTree->rootControl;
    if (!root || root->name != "hud_screen") return;

    const bool hideTitles = std::get<BoolValue>(hideTitle);
    const bool hideSubtitles = std::get<BoolValue>(hideSubtitle);
    if (!hideTitles && !hideSubtitles) return;

    std::vector<SDK::UIControl*> targets;
    root->getDescendants([&](std::shared_ptr<SDK::UIControl> control) {
        if (!control) return;
        if (!isTitleControl(control->name)) return;
        // hud_title_text is the stack that holds the title label and the subtitle label, which is
        // where the CubeCraft line with the raw cc_hotbar_text key is drawn.
        if (control->name == "hud_title_text") {
            if (hideTitles || hideSubtitles) targets.push_back(control.get());
        } else if (control->name == "title_frame") {
            if (hideTitles) targets.push_back(control.get());
        } else if (hideTitles || hideSubtitles) {
            targets.push_back(control.get());
        }
    });

    for (auto* target : targets) parkControl(target);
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
    } else if (id == SDK::PacketID::TEXT) {
        if (!strip) return;
        auto* t = static_cast<SDK::TextPacket*>(pkt);
        if (!t) return;
        if (t->type == SDK::TextPacketType::CHAT || t->type == SDK::TextPacketType::WHISPER ||
            t->type == SDK::TextPacketType::OBJECT_WHISPER) {
            return;
        }
        std::string* m = t->getMessage();
        if (m) cleanServerText(*m);
    }
}
