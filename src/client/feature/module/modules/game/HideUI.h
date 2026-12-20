#pragma once
#include "client/feature/module/Module.h"

// Display-only text filter: cuts unresolved server-pack text keys out of the actionbar, titles and
// popups, and hides the big title text. It reads no extra data and gives no advantage.
class HideUI : public Module {
public:
    HideUI();
    ~HideUI() override = default;

    void onPacketReceive(Event& evG);
    void onRenderLayer(Event& evG);
    void afterLoadConfig() override;

private:
    ValueType stripKey = BoolValue(true);
    ValueType hideTitle = BoolValue(true);
    ValueType hideSubtitle = BoolValue(true);
};
