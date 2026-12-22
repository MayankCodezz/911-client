#include "pch.h"
#include "MotionBlur.h"
#include "client/Latite.h"
#include "client/render/Renderer.h"
#include "client/event/events/RendererCleanupEvent.h"

MotionBlur::MotionBlur()
    : HUDModule("MotionBlur", L"Motion Blur",
                L"Blends the previous frame over the current one. Set the strength to 0 to turn it off.", HUD) {
    addSliderSetting("intensity", L"Strength", L"How much of the previous frame is blended in. 0 is off.", intensity,
                     FloatValue(0.f), FloatValue(1.f), FloatValue(0.05f));
    listen<RendererCleanupEvent>(&MotionBlur::onRendererCleanup);
    setEnabled(false);
}

void MotionBlur::dropHistory() {
    if (history) {
        history->Release();
        history = nullptr;
    }
}

void MotionBlur::onDisable() {
    dropHistory();
}

void MotionBlur::onRendererCleanup(Event&) {
    // The renderer rebuilds its device on resize and device loss; the old bitmap dies with it.
    dropHistory();
}

void MotionBlur::render(DrawUtil& ctx, bool isDefault, bool inEditor) {
    (void)ctx;
    (void)isDefault;
    (void)inEditor;

    const float strength = std::get<FloatValue>(intensity);
    if (strength <= 0.01f) {
        return;
    }

    Renderer& renderer = Latite::getRenderer();
    ID2D1DeviceContext* dc = renderer.getDeviceContext();
    if (!dc) return;

    if (!history) {
        history = renderer.createBitmapOfCurrentSize();
        if (!history) return;
        renderer.copyCurrentInto(history);
        return;
    }

    D2D1_SIZE_F screen = renderer.getScreenSize();
    if (screen.width <= 0.f || screen.height <= 0.f) return;

    // One full-screen blend of last frame's copy, then remember this frame for the next one.
    dc->DrawBitmap(history, D2D1::RectF(0.f, 0.f, screen.width, screen.height), strength * 0.45f,
                   D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    renderer.copyCurrentInto(history);
}
