#include "pch.h"
#include "BlackSky.h"
#include "client/event/events/FogColorEvent.h"

BlackSky::BlackSky()
    : Module("BlackSky", L"Black Sky", L"Draws the sky black. The stars are drawn by the game and stay.", GAME,
             nokeybind) {
    addSetting("blackSky", L"Black sky", L"Sets the colour the game uses for the sky to black", blackSky);
    listen<FogColorEvent>(&BlackSky::onFogColor);
    setEnabled(true);
}

void BlackSky::onFogColor(Event& evG) {
    auto& ev = reinterpret_cast<FogColorEvent&>(evG);
    if (!std::get<BoolValue>(blackSky)) return;
    ev.setColor(0.f, 0.f, 0.f);
    ev.setAlpha(1.f);
}
