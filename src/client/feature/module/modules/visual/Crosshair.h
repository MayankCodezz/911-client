#pragma once
#include "client/event/Event.h"
#include "client/feature/module/Module.h"

// Custom drawn crosshair (draw-only). It does not touch the vanilla crosshair.
class Crosshair : public Module {
public:
    Crosshair();
    ~Crosshair() override = default;

    void onRenderLayer(Event& genericEv);
    void onRenderOverlay(Event& genericEv);

private:
    bool onHudThisFrame = false;

    EnumData styleData;
    ValueType size = FloatValue(10.f);
    ValueType thickness = FloatValue(2.f);
    ValueType gap = FloatValue(4.f);
    ValueType color = ColorValue(1.f, 1.f, 1.f, 1.f);
    ValueType outline = BoolValue(true);
};
