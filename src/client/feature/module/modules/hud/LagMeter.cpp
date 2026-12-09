#include "pch.h"
#include "LagMeter.h"
#include "client/Latite.h"

LagMeter::LagMeter()
    : TextModule("LagMeter", L"Lag Meter",
                 L"Shows the worst frame time and the number of frame spikes in the last 10 seconds.", HUD) {}

std::wstringstream LagMeter::text(bool isDefault, bool inEditor) {
    auto now = std::chrono::steady_clock::now();
    samples.emplace_back(now, Latite::getRenderer().getDeltaTime());
    while (!samples.empty() && now - samples.front().first > std::chrono::seconds(10)) {
        samples.pop_front();
    }

    float worst = 0.f;
    int spikes = 0;
    for (auto& sample : samples) {
        if (sample.second > worst) worst = sample.second;
        if (sample.second > 0.05f) spikes++;
    }

    std::wstringstream wss;
    wss << L"worst " << static_cast<int>(worst * 1000.f) << L"ms  spikes " << spikes;
    return wss;
}
