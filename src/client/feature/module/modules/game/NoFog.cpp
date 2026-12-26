#include "pch.h"
#include "NoFog.h"
#include "client/memory/hook/hooks/FogHooks.h"

NoFog::NoFog()
    : Module("NoFog", L"No Fog", L"Removes distance fog. Underwater and lava fog are separate and stay.",
             GAME, 0x76 /* F7 */) {
    auto set = addSetting("noFog", L"No distance fog",
                          L"Pushes the game's distance fog past the render distance", noFog);
    set->callback = [this](Setting& s) {
        FogHooks::setFogDisabled(isEnabled() && std::get<BoolValue>(*s.value));
    };
    setEnabled(true);
}

void NoFog::onEnable() {
    FogHooks::setFogDisabled(std::get<BoolValue>(noFog));
}

void NoFog::onDisable() {
    FogHooks::setFogDisabled(false);
}
