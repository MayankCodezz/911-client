#pragma once
#include "client/event/Eventing.h"
#include "client/event/events/RenderLayerEvent.h"
#include "client/feature/module/Module.h"
#include <mc/common/client/gui/controls/UIControl.h>

// Hides parts of the vanilla HUD by moving their UI control off screen (the same technique the
// old MovableScoreboard used). Control names come from Mojang's published vanilla hud_screen.json
// (bedrock-samples v1.21.120.4), not from the running game.
class UiHider : public Module {
public:
	UiHider();
	void onDisable() override;
	void onRenderLayer(Event& genericEv);
private:
	void apply(SDK::UIControl* root, const char* controlName, bool hide, bool& moved);

	ValueType hideScoreboard = BoolValue(true);
	ValueType hideItemName = BoolValue(true);
	bool scoreboardMoved = false;
	bool itemNameMoved = false;
};
