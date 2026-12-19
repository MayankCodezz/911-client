#pragma once
#include "../../HUDModule.h"
#include <deque>

class FPSGraph : public HUDModule {
public:
    FPSGraph();

    void render(DrawUtil& dc, bool isDefault, bool inEditor) override;

private:
    ValueType graphWidth = FloatValue(180.f);
    ValueType graphHeight = FloatValue(60.f);
    ValueType topFps = FloatValue(240.f);
    ValueType barCount = FloatValue(60.f);
    ValueType showNumber = BoolValue(true);
    ValueType textSize = FloatValue(22.f);
    ValueType background = ColorValue(0.f, 0.f, 0.f, 0.45f);
    ValueType barColor = ColorValue(0.75f, 0.1f, 0.12f, 1.f);
    ValueType textColor = ColorValue(1.f, 1.f, 1.f, 1.f);

    std::deque<float> samples;
};
