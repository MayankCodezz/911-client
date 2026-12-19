#include "pch.h"
#include "JavaChat.h"
#include "client/Latite.h"
#include "client/input/Typing911.h"
#include "client/screen/ScreenManager.h"
#include "client/event/events/KeyUpdateEvent.h"
#include "client/event/events/CharEvent.h"
#include "client/event/events/RenderOverlayEvent.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/network/packet/CommandRequestPacket.h"
#include "mc/common/network/packet/TextPacket.h"
#include "mc/common/network/MinecraftPackets.h"

JavaChat::JavaChat()
    : Module("JavaChat", L"Java Chat", L"Small chat box at the bottom of the screen. Press T (or /) to type, Enter to send, Esc to cancel. Experimental.",
             GAME, nokeybind) {
    addSetting("slashOpens", L"Slash opens", L"Pressing / opens the box with a slash already typed", slashOpens);
    listen<KeyUpdateEvent>(static_cast<EventListenerFunc>(&JavaChat::onKey), false, 3);
    listen<CharEvent>(static_cast<EventListenerFunc>(&JavaChat::onChar), false, 3);
    listen<RenderOverlayEvent>(static_cast<EventListenerFunc>(&JavaChat::onRender), true);
    listen<TickEvent>(static_cast<EventListenerFunc>(&JavaChat::onTick));
}

void JavaChat::closeBox() {
    typing = false;
    buf.clear();
    skip = 0;
    g911Typing.store(false);
}

void JavaChat::sendBox() {
    std::string msg = util::WStrToStr(buf);
    closeBox();
    if (msg.empty() || msg.size() > 256) return;
    auto ci = SDK::ClientInstance::get();
    if (!ci || !ci->getLocalPlayer() || !ci->getLocalPlayer()->packetSender) return;
    if (msg[0] == '/') {
        auto pkt = SDK::MinecraftPackets::createPacket(SDK::PacketID::COMMAND_REQUEST);
        SDK::CommandRequestPacket* cmd = reinterpret_cast<SDK::CommandRequestPacket*>(pkt.get());
        cmd->applyCommand(msg);
        ci->getLocalPlayer()->packetSender->sendToServer(pkt.get());
    } else {
        auto pkt = SDK::MinecraftPackets::createPacket(SDK::PacketID::TEXT);
        SDK::TextPacket* tp = reinterpret_cast<SDK::TextPacket*>(pkt.get());
        tp->chat(msg);
        ci->getLocalPlayer()->packetSender->sendToServer(pkt.get());
    }
}

void JavaChat::onKey(Event& evG) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evG);
    auto ci = SDK::ClientInstance::get();
    if (!ci || !ci->getLocalPlayer()) {
        if (typing) closeBox();
        return;
    }

    if (typing) {
        bool uiOpen = ev.inUI() || Latite::getScreenManager().getActiveScreen().has_value();
        if (uiOpen) {
            closeBox();
            return;
        }
        if (!ev.isDown()) return;
        int k = ev.getKey();
        if (k == VK_ESCAPE) {
            // Close the box and let the game see the same Esc, so Esc always reaches the pause menu.
            closeBox();
            return;
        }
        if (k == VK_RETURN) {
            sendBox();
            ev.setCancelled(true);
            return;
        }
        ev.setCancelled(true);
        return;
    }

    // Box closed: this module never swallows a key. Esc in particular has to reach the game.
    g911Typing.store(false);
    bool uiOpen = ev.inUI() || Latite::getScreenManager().getActiveScreen().has_value();
    if (uiOpen || !ev.isDown()) return;
    int k = ev.getKey();
    if (k == 'T') {
        typing = true;
        buf.clear();
        skip = L't';
        g911Typing.store(true);
        ev.setCancelled(true);
    } else if (k == VK_OEM_2 && std::get<BoolValue>(slashOpens)) {
        typing = true;
        buf = L"/";
        skip = L'/';
        g911Typing.store(true);
        ev.setCancelled(true);
    }
}

void JavaChat::onTick(Event& evG) {
    (void)evG;
    // Keep the shared "typing" flag honest, so nothing else stays hidden after the box is gone.
    if (!typing) g911Typing.store(false);
}

void JavaChat::onChar(Event& evG) {
    if (!typing) return;
    auto& ev = reinterpret_cast<CharEvent&>(evG);
    if (!ev.isChar()) return;
    wchar_t ch = ev.getChar();
    ev.setCancelled(true);
    if (skip && towlower(ch) == skip) {
        skip = 0;
        return;
    }
    skip = 0;
    if (ch == L'\b') {
        if (!buf.empty()) buf.pop_back();
    } else if (ch >= 32 && ch != 127 && buf.size() < 256) {
        buf.push_back(ch);
    }
}

void JavaChat::onRender(Event& evG) {
    if (!typing) return;
    auto ci = SDK::ClientInstance::get();
    if (!ci || !ci->minecraftGame || !ci->minecraftGame->isCursorGrabbed()) {
        closeBox();
        return;
    }
    auto& ev = reinterpret_cast<RenderOverlayEvent&>(evG);
    ID2D1DeviceContext* ctx = ev.getDeviceContext();
    Renderer* renderer = &Latite::getRenderer();
    ID2D1SolidColorBrush* br = renderer->getSolidBrush();
    IDWriteTextFormat* fmt = renderer->getTextFormat(Renderer::FontSelection::PrimaryRegular);
    if (!ctx || !br || !fmt) return;
    D2D1_SIZE_F ss = renderer->getScreenSize();
    float h = 30.f, x = 6.f, w = ss.width * 0.6f, y = ss.height - h - 6.f;
    br->SetColor(D2D1::ColorF(0.f, 0.f, 0.f, 0.6f));
    ctx->FillRectangle(D2D1::RectF(x, y, x + w, y + h), br);
    std::wstring shown = buf;
    if (shown.size() > 70) shown = shown.substr(shown.size() - 70);
    if ((GetTickCount64() / 500) % 2 == 0) shown += L"_";
    br->SetColor(D2D1::ColorF(1.f, 1.f, 1.f, 1.f));
    ctx->DrawText(shown.c_str(), (UINT32)shown.size(), fmt, D2D1::RectF(x + 6.f, y + 4.f, x + w - 6.f, y + h), br,
                  D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
