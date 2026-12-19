#include "pch.h"
#include "FPSGraph.h"
#include "client/render/Renderer.h"
#include <algorithm>

FPSGraph::FPSGraph()
    : HUDModule("FPSGraph", L"FPS Graph", L"Live bar graph of the frame rate over the last few seconds.", HUD) {
    addSliderSetting("width", L"Width", L"", graphWidth, FloatValue(60.f), FloatValue(400.f), FloatValue(5.f));
    addSliderSetting("height", L"Height", L"", graphHeight, FloatValue(20.f), FloatValue(200.f), FloatValue(2.f));
    addSliderSetting("top", L"Top of the graph", L"Frame rate that fills the graph to the top", topFps,
                     FloatValue(30.f), FloatValue(1000.f), FloatValue(10.f));
    addSliderSetting("bars", L"Bars", L"How many frames the graph remembers", barCount, FloatValue(10.f),
                     FloatValue(240.f), FloatValue(10.f));
    addSetting("number", L"Show FPS number", L"", showNumber);
    addSliderSetting("textSize", L"Text size", L"", textSize, FloatValue(10.f), FloatValue(60.f), FloatValue(1.f));
    addSetting("background", L"Background", L"", background);
    addSetting("barColor", L"Bar colour", L"", barColor);
    addSetting("textColor", L"Text colour", L"", textColor);
}

void FPSGraph::render(DrawUtil& dc, bool isDefault, bool inEditor) {
    float w = std::get<FloatValue>(graphWidth);
    float h = std::get<FloatValue>(graphHeight);
    float top = std::max(1.f, static_cast<float>(std::get<FloatValue>(topFps)));

    int fps = Latite::get().getTimings().getFPS();
    samples.push_back(static_cast<float>(fps));
    size_t cap = static_cast<size_t>(std::max(1.f, static_cast<float>(std::get<FloatValue>(barCount))));
    while (samples.size() > cap) samples.pop_front();

    dc.fillRoundedRectangle({ 0.f, 0.f, w, h }, std::get<ColorValue>(background).getMainColor(), 4.f);

    float textH = std::get<BoolValue>(showNumber) ? std::get<FloatValue>(textSize) * 1.25f : 0.f;
    float graphTop = textH;
    float graphH = std::max(2.f, h - textH);

    if (!samples.empty()) {
        float barW = w / static_cast<float>(samples.size());
        auto col = std::get<ColorValue>(barColor).getMainColor();
        float x = 0.f;
        for (float s : samples) {
            float f = std::clamp(s / top, 0.f, 1.f);
            float bh = std::max(1.f, graphH * f);
            dc.fillRectangle({ x, graphTop + (graphH - bh), x + std::max(1.f, barW - 0.5f), graphTop + graphH }, col);
            x += barW;
        }
    }

    if (std::get<BoolValue>(showNumber)) {
        dc.drawText({ 0.f, 0.f, w, textH }, L"FPS " + std::to_wstring(fps), std::get<ColorValue>(textColor).getMainColor(),
                    Renderer::FontSelection::PrimaryRegular, std::get<FloatValue>(textSize),
                    DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    this->rect.right = rect.left + w;
    this->rect.bottom = rect.top + h;
}
