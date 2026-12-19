#pragma once
#include "client/event/Eventing.h"
#include "client/event/events/RenderOverlayEvent.h"
#include "client/event/events/RendererCleanupEvent.h"
#include "../../Module.h"
#include <array>

class MotionBlur : public Module {
public:
    MotionBlur();
    ~MotionBlur() = default;

    void onEnable() override;
    void onDisable() override;

    void onRenderOverlay(Event& genericEv);
    void onCleanup(Event& genericEv);
    void onRendererInit(Event& genericEv);

private:
    void clearFrames();
    bool ensureFrames(size_t count);

    // A full-screen bitmap per remembered frame, created once and reused. The old code created a
    // new full-screen bitmap and copied the whole backbuffer into it every single frame, which is
    // what halved the frame rate on a weak GPU.
    static constexpr size_t maxFrames = 6;
    std::array<ID2D1Bitmap1*, maxFrames> m_frames {};
    size_t m_head = 0;
    size_t m_used = 0;

    // Motion blur only makes sense while the camera moves; standing still costs nothing.
    bool m_hasLast = false;
    Vec2 m_lastRot {};
    Vec3 m_lastPos {};

    ValueType usePixelAverage = BoolValue(true);
    ValueType intensity = FloatValue(5.f);
    ValueType opacity = FloatValue(5.f);
};
