#include "pch.h"
#include "HeldItemInfo.h"
#include "client/event/events/TickEvent.h"
#include "mc/common/world/actor/player/LocalPlayer.h"
#include "mc/common/world/actor/player/PlayerInventory.h"
#include "mc/common/world/ItemStack.h"

HeldItemInfo::HeldItemInfo()
    : TextModule("HeldItemInfo", L"Held Item", L"Shows the item in your hand and how many you carry.", HUD) {
    listen<TickEvent>(static_cast<EventListenerFunc>(&HeldItemInfo::onTick));
}

void HeldItemInfo::onTick(Event& evG) {
    auto ci = SDK::ClientInstance::get();
    if (!ci) return;

    auto* plr = ci->getLocalPlayer();
    if (!plr || !plr->supplies || !plr->supplies->inventory) {
        label = L"-";
        return;
    }

    auto* stack = plr->supplies->inventory->getItem(plr->supplies->selectedSlot);
    if (!stack || !stack->valid || stack->itemCount == 0) {
        label = L"Empty hand";
        return;
    }

    auto name = stack->getHoverName();
    if (name.empty()) {
        label = L"Empty hand";
        return;
    }

    label = util::StrToWStr(name);
    if (stack->itemCount > 1) {
        label += L" x" + std::to_wstring(static_cast<int>(stack->itemCount));
    }
}

std::wstringstream HeldItemInfo::text(bool isDefault, bool inEditor) {
    std::wstringstream wss;
    wss << label;
    return wss;
}
