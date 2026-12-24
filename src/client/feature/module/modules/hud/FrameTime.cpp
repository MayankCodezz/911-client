#include "pch.h"
#include "FrameTime.h"
#include "client/Latite.h"
#include "client/render/Renderer.h"
#include "client/event/events/RenderOverlayEvent.h"

FrameTime::FrameTime()
    : TextModule("FrameTime", L"Frame Time",
                 L"Milliseconds per frame now, the worst frame in the last few seconds, and the fps. "
                 L"The worst number is the stutter you feel.",
                 HUD, 400.f, 0, true) {
    std::get<TextValue>(this->prefix).str = L"ms: ";
    listen<RenderOverlayEvent>(&FrameTime::onRender);
}

void FrameTime::onRender(Event&) {
    const float ms = Latite::getRenderer().getDeltaTime() * 17.f;
    samples[next] = ms;
    next = (next + 1) % window;
    if (filled < window) ++filled;
}

std::wstringstream FrameTime::text(bool isDefault, bool inEditor) {
    (void)isDefault;
    (void)inEditor;
    std::wstringstream wss;
    float worst = 0.f;
    float sum = 0.f;
    for (int i = 0; i < filled; ++i) {
        const float v = samples[i];
        sum += v;
        if (v > worst) worst = v;
    }
    const float avg = filled > 0 ? sum / static_cast<float>(filled) : 0.f;
    int a = static_cast<int>(avg * 10.f + 0.5f);
    int w = static_cast<int>(worst * 10.f + 0.5f);
    if (a < 0) a = 0;
    if (w < 0) w = 0;
    wss << (a / 10) << L'.' << (a % 10) << L"  worst " << (w / 10) << L'.' << (w % 10) << L"  fps "
        << Latite::get().getTimings().getFPS();
    return wss;
}
