#pragma once
#include "client/feature/module/Module.h"

// Display-only text filter. Cleans packets before the game shows them. It reads no extra data and gives no advantage.
class HideUI : public Module {
public:
    HideUI();
    ~HideUI() override = default;

    void onPacketReceive(Event& evG);

private:
    ValueType stripKey = BoolValue(true);
    ValueType hideTitle = BoolValue(true);
    ValueType hideSubtitle = BoolValue(true);
};
