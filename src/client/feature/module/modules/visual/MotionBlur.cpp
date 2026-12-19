#include "pch.h"
#include "MotionBlur.h"
#include "client/render/Renderer.h"
#include "client/Latite.h"
#include "client/event/events/RendererInitEvent.h"
#include <algorithm>
#include <cmath>

MotionBlur::MotionBlur()
    : Module("MotionBlur", LocalizeString::get("client.module.motionBlur.name"),
             LocalizeString::get("client.module.motionBlur.desc"), GAME) {
    addSetting("usePixelAverage", LocalizeString::get("client.module.motionBlur.usePixelAverage.name"),
               LocalizeString::get("client.module.motionBlur.usePixelAverage.desc"), usePixelAverage);
    addSliderSetting("intensity", LocalizeString::get("client.module.motionBlur.intensity.name"),
                     LocalizeString::get("client.module.motionBlur.intensity.desc"), intensity, FloatValue(0.f),
                     FloatValue(20.f), FloatValue(1.f), "usePixelAverage"_istrue);
    addSliderSetting("opacity", LocalizeString::get("client.module.motionBlur.opacity.name"),
                     LocalizeString::get("client.module.motionBlur.opacity.desc"), opacity, FloatValue(2.f),
                     FloatValue(16.f), FloatValue(1.f));

    listen<RendererCleanupEvent>(&MotionBlur::onCleanup);
    listen<RenderOverlayEvent>(&MotionBlur::onRenderOverlay, true, 100);
    listen<RendererInitEvent>(&MotionBlur::onRendererInit, true);
}

void MotionBlur::clearFrames() {
    for (auto& frame : m_frames) {
        SafeRelease(&frame);
    }
    m_head = 0;
    m_used = 0;
}

void MotionBlur::onEnable() {
    clearFrames();
    m_hasLast = false;
}

void MotionBlur::onDisable() {
    clearFrames();
    m_hasLast = false;
}

void MotionBlur::onCleanup(Event&) {
    clearFrames();
    m_hasLast = false;
}

void MotionBlur::onRendererInit(Event&) {
    clearFrames();
    m_hasLast = false;
}

bool MotionBlur::ensureFrames(size_t count) {
    Renderer* renderer = &Latite::getRenderer();
    ID2D1Bitmap1* target = renderer->getCurrentTarget();
    if (!target) return false;

    D2D1_SIZE_U size = target->GetPixelSize();
    for (size_t i = 0; i < count; ++i) {
        ID2D1Bitmap1* frame = m_frames[i];
        bool wrongSize = frame && frame->GetPixelSize().width != size.width;
        if (!frame || wrongSize) {
            SafeRelease(&m_frames[i]);
            m_frames[i] = renderer->createBitmapOfCurrentSize();
            if (!m_frames[i]) return false;
        }
    }
    return true;
}

void MotionBlur::onRenderOverlay(Event& genericEv) {
    if (!this->isEnabled()) {
        return;
    }
    SDK::ClientInstance* clientInstance = SDK::ClientInstance::get();
    if (!clientInstance || !clientInstance->minecraft || !clientInstance->minecraft->getLevel()) {
        return;
    }
    SDK::LocalPlayer* plr = clientInstance->getLocalPlayer();
    if (!plr) {
        return;
    }

    // No camera movement, no blur, and no work at all.
    Vec2 rot = plr->getRot();
    Vec3 pos = plr->getPos();
    bool still = m_hasLast && std::abs(rot.x - m_lastRot.x) < 0.02f && std::abs(rot.y - m_lastRot.y) < 0.02f &&
                 pos.distance(m_lastPos) < 0.002f;
    m_lastRot = rot;
    m_lastPos = pos;
    m_hasLast = true;
    if (still) {
        m_used = 0;
        return;
    }

    RenderOverlayEvent& ev = reinterpret_cast<RenderOverlayEvent&>(genericEv);
    ID2D1DeviceContext* ctx = ev.getDeviceContext();
    Renderer* renderer = &Latite::getRenderer();
    D2D1_SIZE_F screenSize = renderer->getScreenSize();
    if (screenSize.width <= 0.f || screenSize.height <= 0.f) return;
    D2D1_RECT_F rc = D2D1::RectF(0.f, 0.f, screenSize.width, screenSize.height);

    bool pixelAverage = std::get<BoolValue>(usePixelAverage);
    float opacityValue = std::get<FloatValue>(opacity);

    size_t count = 1;
    if (pixelAverage) {
        count = static_cast<size_t>(std::clamp(std::get<FloatValue>(intensity).getInt(), 1, static_cast<int>(maxFrames)));
    }

    if (!ensureFrames(count)) return;
    if (!renderer->copyCurrentInto(m_frames[m_head])) return;

    if (pixelAverage) {
        float maxOpacity = std::min(1.f, opacityValue / 10.f);
        for (size_t k = m_used; k > 0; --k) {
            size_t slot = (m_head + count - k) % count;
            float age = static_cast<float>(m_used - k + 1) / static_cast<float>(m_used);
            float finalOpacity = maxOpacity * age * age * age;
            if (finalOpacity > 0.002f) ctx->DrawBitmap(m_frames[slot], &rc, finalOpacity);
        }
        m_head = (m_head + 1) % count;
        if (m_used < count) m_used++;
    } else {
        float blendOpacity = std::min(1.f, opacityValue / 12.f);
        if (m_used > 0) ctx->DrawBitmap(m_frames[m_head], &rc, blendOpacity);
        m_head = (m_head + 1) % count;
        m_used = 1;
    }
}
