#pragma once
#include "client/feature/module/Module.h"

// Removes distance fog by pushing the camera's fog start/end past the render distance.
// Underwater and lava fog are separate volumetric paths and are not affected.
class NoFog : public Module {
public:
    NoFog();
    ~NoFog() override = default;

    void onEnable() override;
    void onDisable() override;

private:
    ValueType noFog = BoolValue(true);
};
