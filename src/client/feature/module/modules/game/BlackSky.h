#pragma once
#include "client/feature/module/Module.h"

// Display-only: pushes the sky colour the game asks for to black. The star field is drawn by the
// engine and is not affected by this.
class BlackSky : public Module {
public:
    BlackSky();
    ~BlackSky() override = default;

    void onFogColor(Event& evG);

private:
    ValueType blackSky = BoolValue(true);
};
