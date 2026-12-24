#pragma once
#include "client/feature/module/TextModule.h"

// Shows how long a frame actually takes, in milliseconds. He can read it off and tell us what the
// client costs on his machine, instead of guessing.
class FrameTime : public TextModule {
public:
    FrameTime();
    ~FrameTime() override = default;

    std::wstringstream text(bool isDefault, bool inEditor) override;
};
