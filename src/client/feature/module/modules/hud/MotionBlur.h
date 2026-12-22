#pragma once
#include "client/feature/module/HUDModule.h"

// Cheap motion blur: keeps one copy of the previous frame and blends it back over the current one.
// Strength 0 turns it off, and it does nothing at all while the module is disabled.
class MotionBlur : public HUDModule {
public:
    MotionBlur();
    ~MotionBlur() override = default;

    void render(DrawUtil& ctx, bool isDefault, bool inEditor) override;
    void onDisable() override;
    void onRendererCleanup(Event& evG);

private:
    void dropHistory();

    ValueType intensity = FloatValue(0.35f);
    ID2D1Bitmap1* history = nullptr;
};
