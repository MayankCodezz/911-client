#include "pch.h"
#include "UiHider.h"
#include <mc/common/client/gui/ScreenView.h>
#include <mc/common/client/gui/controls/VisualTree.h>
#include <mc/common/client/gui/controls/UIControl.h>

namespace {
	constexpr float kOffscreen = 20000.f;
}

UiHider::UiHider() : Module("UiHider", L"UI Hider", L"Hide the scoreboard and the item name above the hotbar.", HUD) {
	addSetting("hideScoreboard", L"Hide scoreboard", L"Hides the sidebar scoreboard", hideScoreboard);
	addSetting("hideItemName", L"Hide item name", L"Hides the item name that appears above the hotbar", hideItemName);
	setEnabled(true);
	listen<RenderLayerEvent>(&UiHider::onRenderLayer, true, 10);
}

void UiHider::apply(SDK::UIControl* root, const char* controlName, bool hide, bool& moved) {
	auto* ctrl = root->findFirstDescendantWithName(controlName);
	if (!ctrl) return;
	bool changed = false;
	if (hide) {
		if (ctrl->position.x < kOffscreen / 2.f) { ctrl->position.x += kOffscreen; changed = true; }
		moved = true;
	}
	else if (moved) {
		if (ctrl->position.x > kOffscreen / 2.f) { ctrl->position.x -= kOffscreen; changed = true; }
		moved = false;
	}
	if (changed) {
		ctrl->getDescendants([](std::shared_ptr<SDK::UIControl> c) { c->updatePos(); });
	}
}

void UiHider::onRenderLayer(Event& evG) {
	auto& ev = reinterpret_cast<RenderLayerEvent&>(evG);
	auto* root = ev.getScreenView()->visualTree->rootControl;
	if (!root || root->name != "hud_screen") return;

	// Two control searches per frame was the whole cost of this module. Once a control is parked it
	// stays parked, so the searches run every 20th frame instead.
	static int searchTick = 0;
	if (++searchTick % 20 != 0) return;

	bool on = isEnabled();
	apply(root, "sidebar", on && std::get<BoolValue>(hideScoreboard), scoreboardMoved);
	apply(root, "item_text", on && std::get<BoolValue>(hideItemName), itemNameMoved);
}

void UiHider::onDisable() {
	// Controls are restored on the next HUD frame (apply() runs with hide = false).
}

