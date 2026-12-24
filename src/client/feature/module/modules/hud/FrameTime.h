#pragma once
#include "client/feature/module/TextModule.h"

// Frame time, now and worst. The worst frame over the last few seconds is the number that matters
// for stutter: an average hides the spike he actually feels.
class FrameTime : public TextModule {
public:
    FrameTime();
    ~FrameTime() override = default;

    std::wstringstream text(bool isDefault, bool inEditor) override;
    void onRender(Event& evG);

private:
    static constexpr int window = 240; // about eight seconds at 30 fps
    float samples[window] {};
    int next = 0;
    int filled = 0;
};
