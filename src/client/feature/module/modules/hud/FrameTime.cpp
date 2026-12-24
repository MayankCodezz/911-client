#include "pch.h"
#include "FrameTime.h"
#include "client/Latite.h"
#include "client/render/Renderer.h"

FrameTime::FrameTime()
    : TextModule("FrameTime", L"Frame Time",
                 L"Milliseconds per frame, next to the FPS. Turn it on and read the number off the screen.",
                 HUD, 400.f, 0, true) {
    std::get<TextValue>(this->prefix).str = L"ms: ";
}

std::wstringstream FrameTime::text(bool isDefault, bool inEditor) {
    (void)isDefault;
    (void)inEditor;
    std::wstringstream wss;
    const float ms = Latite::getRenderer().getDeltaTime() * 17.f;
    int tenths = static_cast<int>(ms * 10.f + 0.5f);
    if (tenths < 0) tenths = 0;
    wss << (tenths / 10) << L'.' << (tenths % 10) << L"  fps " << Latite::get().getTimings().getFPS();
    return wss;
}
