#include "pch.h"
#include "Chat.h"
#include <filesystem>
#include <mc/common/client/gui/ScreenView.h>
#include <mc/common/client/gui/controls/VisualTree.h>
#include <mc/common/client/gui/controls/UIControl.h>

Chat::Chat()
    : HUDModule("Chat", L"Custom Chat", L"A custom chat, replacing the vanilla chat.", HUD) {
    listen<ChatMessageEvent>((EventListenerFunc)&Chat::onText);
    // listen<LatiteClientMessageEvent>((EventListenerFunc)&Chat::onLatiteMessage);
    listen<RenderLayerEvent>((EventListenerFunc)&Chat::onRenderLayer, true);

    anchorData.addEntry(EnumEntry { anchor_auto, L"Auto" });
    anchorData.addEntry(EnumEntry { anchor_top, L"Top" });
    anchorData.addEntry(EnumEntry { anchor_bottom, L"Bottom" });

    setEnabled(true);
    // std::get<SnapValue>(snappingX).doSnapping = true;
    // std::get<SnapValue>(snappingX).type = SnapValue::Type::Normal;
    // std::get<SnapValue>(snappingX).position = SnapValue::Left;
    // std::get<SnapValue>(snappingX).index = 0;
    //
    // std::get<SnapValue>(snappingY).doSnapping = true;
    // std::get<SnapValue>(snappingY).type = SnapValue::Type::Normal;
    // std::get<SnapValue>(snappingX).position = SnapValue::Left;
    // std::get<SnapValue>(snappingY).index = 2;

	addSliderSetting("chatLines", L"Chat Height (lines)", L"How many message lines fit in the chat box", chatLines, FloatValue(1.f), FloatValue(30.f), FloatValue(1.f));
	addSliderSetting("textSize", L"Text Size", L"", textSizeSetting, FloatValue(10.f), FloatValue(60.f), FloatValue(1.f));
	addSetting("hideVanillaPanel", L"Hide vanilla chat panel", L"Moves the vanilla HUD chat panel off screen so messages are not shown twice. Chat history in the chat screen is not affected", hideVanillaPanel);
	addSetting("showBackground", L"Show Background", L"Turn the message background on or off", showBackground);
    addSliderSetting("chatWidth", L"Chat Width", L"", chatWidth, FloatValue(100.f), FloatValue(1000.f),
                     FloatValue(10.f));
    addSetting("backgroundColor", L"Background Color", L"The color of the background", backgroundColor);
    addSetting("textColor", L"Text Color", L"The color of the text", textColor);
    addSetting("antiSpam", L"Anti Spam", L"Prevent spam messages in chat.", antiSpam);
    addSliderSetting("animSpeed", L"Animation Time", L"The speed of the animation", animationSpeed, FloatValue(0.f),
                     FloatValue(5.f), FloatValue(0.1f));
    addSliderSetting("messageDuration", L"Message Duration", L"The duration of the message, excluding the animation",
                     messageDuration, FloatValue(1.f), FloatValue(15.f), FloatValue(0.5f));
    addEnumSetting("anchor", L"Anchor", L"How the chat window will be anchored", anchorData);

    showPreview = false;
}

void Chat::render(DrawUtil& ctx, bool isDefault, bool inEditor) {
    d2d::Color bgCol = std::get<ColorValue>(backgroundColor).getMainColor();
    d2d::Color fgCol = std::get<ColorValue>(textColor).getMainColor();

    float windowWidth = std::get<FloatValue>(chatWidth);
	maxMessages = std::max(1, std::get<FloatValue>(chatLines).getInt());
	textSize = std::get<FloatValue>(textSizeSetting);
	messageHeight = textSize;
	bool drawBackground = std::get<BoolValue>(showBackground);
    float windowHeight = messageHeight * maxMessages;
    auto tm = std::chrono::system_clock::now();

    auto messageDuration =
        std::chrono::milliseconds(static_cast<int64_t>(std::get<FloatValue>(this->messageDuration).value * 1000));
    auto messageAnimDuration =
        std::chrono::milliseconds(static_cast<int64_t>(std::get<FloatValue>(this->animationSpeed).value * 1000));

	// Remove expired messages (the old code popped the wrong element while iterating).
	messages.erase(std::remove_if(messages.begin(), messages.end(), [&](ChatMessage const& m) {
		return tm - m.timeCreated >= (messageDuration + messageAnimDuration);
	}), messages.end());
	if (messages.size() > static_cast<size_t>(maxMessages) * 2 + 10) messages.erase(messages.begin() + (static_cast<size_t>(maxMessages) * 2 + 10), messages.end());

    float y = windowHeight;
    for (size_t i = 0; i < std::min(messages.size(), static_cast<size_t>(maxMessages)); i++) {
        auto& msg = messages[i];

        auto textWrap = [](DrawUtil& util, std::wstring txt, float tSize, float width) -> std::wstring {
            std::wstring ret = txt;
            std::wstring work = ret;

            size_t retIndex = 1;
            for (size_t i = retIndex; i < work.size(); i++) {
                float size = util.getTextSize(work.substr(0, i), Renderer::FontSelection::PrimaryRegular, tSize).x;
                if (size > width) {
                    ret.insert(ret.begin() + (retIndex - 1), L'\n');
                    i = 1;
                    work = ret.substr(retIndex);
                }
                retIndex++;
            }

            return ret;
        };

        auto sineCurve = [](float x) {
            return sin(x * 0.5f * pi_f);
        };

        float animMs = (float)messageAnimDuration.count();
        if (tm - msg.timeCreated > messageDuration) {
            float t = animMs > 0.f ? (float)std::chrono::duration_cast<std::chrono::milliseconds>(tm - msg.timeCreated - messageDuration).count() / animMs : 1.f;
            msg.animation = 1.f - std::clamp(t, 0.f, 1.f);
        } else if (animMs > 0.f && tm - msg.timeCreated < messageAnimDuration && msg.duplicate < 2) {
            msg.animation = sineCurve(std::clamp((float)std::chrono::duration_cast<std::chrono::milliseconds>(tm - msg.timeCreated).count() / animMs, 0.f, 1.f));
        } else {
            msg.animation = 1.f;
        }

        std::string content = msg.content;
        if (msg.duplicate > 1) {
            content += " \xC2\xA7\x37[" + std::to_string(msg.duplicate) + "]";
        }

        // Wrap once per message (or when the width or the duplicate counter changes), not every
        // frame. textWrap measures the line character by character, which is the expensive part.
        if (msg.wrappedFor != windowWidth || msg.wrappedSize != textSize || msg.wrappedDuplicate != msg.duplicate) {
            msg.wrapped = textWrap(ctx, util::StrToWStr(content), textSize, windowWidth);
            msg.wrappedHeight = ctx.getTextSize(msg.wrapped, Renderer::FontSelection::PrimaryRegular, textSize).y;
            msg.wrappedFor = windowWidth;
            msg.wrappedSize = textSize;
            msg.wrappedDuplicate = msg.duplicate;
        }
        std::wstring const& text = msg.wrapped;
        const float textHeight = msg.wrappedHeight;

        d2d::Rect tRect = { 0, y - textHeight, windowWidth, y };

		if (drawBackground) ctx.fillRectangle(tRect, bgCol.asAlpha(msg.animation * bgCol.a));

        tRect = { (1.f - msg.animation) * -windowWidth, y - textHeight, windowWidth * (msg.animation), y };

        y -= textHeight;

        /*we will cache the message in d2d. it's more worth it*/
        ctx.drawText(tRect, text, fgCol.asAlpha(msg.animation * fgCol.a), Renderer::FontSelection::PrimaryRegular,
                     textSize, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
    }

    rect.right = rect.left + windowWidth;
    rect.bottom = rect.top + windowHeight;
}

void Chat::onText(Event& evG) {
    auto& ev = reinterpret_cast<ChatMessageEvent&>(evG);
    // auto pkt = ev.getTextPacket();

    // std::string content = pkt->str;
    // if (pkt->source.textSize > 0) {
    //	content = "<" + pkt->source.str() + "> " + content;
    // }

	// Do not cancel: vanilla chat history keeps receiving the message.
    addMessage(ev.getMessage());
}

void Chat::onLatiteMessage(Event& evG) {
    auto& ev = reinterpret_cast<LatiteClientMessageEvent&>(evG);
    addMessage(ev.getMessage());
}

void Chat::onRenderLayer(Event& evG) {
    auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
    auto* root = ev.getScreenView()->visualTree->rootControl;
    if (!root || root->name != "hud_screen") return;

    // The panel stays where it was parked, so the search and the updatePos walk only run every
    // few frames instead of every frame.
    static int panelTick = 0;
    if (++panelTick % 15 != 0) return;

    // The vanilla panel stays parked off-screen the whole time our chat is on. It used to be
    // let back on screen whenever the message list was empty, and every other module that
    // nudged the same control made it flicker back next to ours.
    bool want = isEnabled() && std::get<BoolValue>(hideVanillaPanel);

    std::vector<SDK::UIControl*> targets;
    bool panelFound = false;
    if (auto* panel = root->findFirstDescendantWithName("chat_panel")) {
        targets.push_back(panel);
        panelFound = true;
    } else {
        root->getDescendants([&](std::shared_ptr<SDK::UIControl> control) {
            if (!control) return;
            std::string lower = control->name;
            for (auto& c : lower) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
            if (lower.find("chat") == std::string::npos) return;
            if (lower.find("button") != std::string::npos) return;
            if (lower.find("screen") != std::string::npos) return;
            targets.push_back(control.get());
        });
        if (!loggedTree) {
            loggedTree = true;
            logChatControls(root);
        }
    }
    if (!hideLogged) {
        hideLogged = true;
        std::string line = std::string("G0th1c chat hide: chat_panel ") +
                           (panelFound ? "found" : "missing") + ", want " + (want ? "on" : "off") +
                           ", targets " + std::to_string(static_cast<int>(targets.size())) +
                           ", messages " + std::to_string(static_cast<int>(messages.size())) + "\n";
        wchar_t dir[MAX_PATH] {};
        DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
        if (len != 0 && len < MAX_PATH) {
            std::error_code ec;
            std::wstring logs = std::wstring(dir) + L"\\Latite\\Logs";
            std::filesystem::create_directories(logs, ec);
            std::wstring full = logs + L"\\chat-hide.log";
            FILE* f = nullptr;
            if (_wfopen_s(&f, full.c_str(), L"a") == 0 && f) {
                fwrite(line.data(), 1, line.size(), f);
                fclose(f);
            }
        }
    }
    if (targets.empty()) return;

    for (auto* t : targets) {
        if (!t) continue;
        // Absolute, never relative: the panel gets one remembered home position and is parked a
        // fixed distance from it, so two modules touching the same control cannot fight over it.
        if (t->position.x >= 0.f && t->position.x < 20000.f) chatPanelBaseX = t->position.x;
        if (chatPanelBaseX > 1e8f) chatPanelBaseX = 0.f;
        t->position.x = want ? chatPanelBaseX + 20000.f : chatPanelBaseX;
        t->getDescendants([](std::shared_ptr<SDK::UIControl> control) {
            if (control) control->updatePos();
        });
        t->updatePos();
    }
    vanillaMoved = want;
}

void Chat::afterLoadConfig() {
    // Builds before v1.21 stored this as false. A stored value beats the new default,
    // which left the vanilla chat panel drawing on top of ours, so every config is
    // forced on here, old or new.
    hideVanillaPanel = BoolValue(true);
}

void Chat::logChatControls(SDK::UIControl* root) {
    std::string out = "G0th1c chat controls under hud_screen\n";
    root->getDescendants([&](std::shared_ptr<SDK::UIControl> control) {
        if (!control) return;
        std::string lower = control->name;
        for (auto& c : lower) c = static_cast<char>(::tolower(static_cast<unsigned char>(c)));
        if (lower.find("chat") == std::string::npos) return;
        out += control->name + " at " + std::to_string(static_cast<int>(control->position.x)) + "," +
               std::to_string(static_cast<int>(control->position.y)) + "\n";
    });
    wchar_t dir[MAX_PATH] {};
    DWORD len = GetEnvironmentVariableW(L"APPDATA", dir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    std::wstring full = std::wstring(dir) + L"\\Latite\\Logs\\chat-hide.log";
    FILE* f = nullptr;
    if (_wfopen_s(&f, full.c_str(), L"w") == 0 && f) {
        fwrite(out.data(), 1, out.size(), f);
        fclose(f);
    }
}

void Chat::addMessage(std::string const& message) {
    if (std::get<BoolValue>(antiSpam)) {
        for (size_t i = 0; i < messages.size(); i++) {
            if (messages[i].content == message) {
                messages[i].duplicate++;
                messages[i].timeCreated = std::chrono::system_clock::now();

                // Put the message in the front of the message list.
                std::swap(messages[i], messages[0]);
                return;
            }
        }
    }

    messages.emplace(messages.begin(), message);
}

