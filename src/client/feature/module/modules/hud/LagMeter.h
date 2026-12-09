#pragma once
#include "../../TextModule.h"
#include <chrono>
#include <deque>
#include <utility>

class LagMeter : public TextModule {
public:
    LagMeter();

protected:
    std::wstringstream text(bool isDefault, bool inEditor) override;

private:
    std::deque<std::pair<std::chrono::steady_clock::time_point, float>> samples;
};
