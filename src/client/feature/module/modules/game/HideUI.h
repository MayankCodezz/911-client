#pragma once
#include "client/feature/module/Module.h"

// Display-only text filter, plus hiding of the game's own chat UI (vanilla and server packs like CubeCraft).
// It reads no extra data and gives no advantage.
class HideUI : public Module {
public:
    HideUI();
    ~HideUI() override = default;

    void onPacketReceive(Event& evG);
    void onRenderLayer(Event& evG);

private:
    ValueType stripKey = BoolValue(true);
    ValueType hideTitle = BoolValue(true);
    ValueType hideSubtitle = BoolValue(true);
    ValueType hideChatUI = BoolValue(true);
    ValueType hideChatUIAlways = BoolValue(false);
};
