#pragma once
#include "../../TextModule.h"
#include <chrono>

class SessionTime : public TextModule {
public:
    SessionTime();

private:
    void onLeave(Event& ev);

    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();

protected:
    std::wstringstream text(bool isDefault, bool inEditor) override;
};
