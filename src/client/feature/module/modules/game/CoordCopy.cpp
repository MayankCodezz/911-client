#include "pch.h"
#include "CoordCopy.h"
#include "client/event/events/KeyUpdateEvent.h"
#include <cmath>

CoordCopy::CoordCopy()
    : Module("CoordCopy", L"Coord Copy", L"Press a key to copy your current position to the clipboard.", GAME,
             nokeybind) {
    addSetting("key", L"Copy key", L"The key that copies your position", copyKey);
    addSetting("commas", L"Comma separated", L"Copies 123, 64, -45 instead of 123 64 -45", withCommas);
    listen<KeyUpdateEvent>((EventListenerFunc)&CoordCopy::onKey);
    setEnabled(true);
}

void CoordCopy::onKey(Event& evG) {
    auto& ev = reinterpret_cast<KeyUpdateEvent&>(evG);
    if (!ev.isDown()) return;
    if (ev.inUI()) return;
    if (ev.getKey() != std::get<KeyValue>(copyKey)) return;
    auto ci = SDK::ClientInstance::get();
    if (!ci) return;
    auto plr = ci->getLocalPlayer();
    if (!plr) return;
    auto p = plr->getPos();
    std::wstring sep = std::get<BoolValue>(withCommas) ? L", " : L" ";
    std::wstring s = std::to_wstring(static_cast<int>(std::floor(p.x))) + sep +
                     std::to_wstring(static_cast<int>(std::floor(p.y))) + sep +
                     std::to_wstring(static_cast<int>(std::floor(p.z)));
    util::SetClipboardText(s);
    Latite::getNotifications().push(L"Copied " + s);
}
