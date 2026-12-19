#pragma once
#include "../../TextModule.h"
#include <chrono>

class DeathCoords : public TextModule {
public:
    DeathCoords();

private:
    void onTick(Event& ev);

    ValueType copyOnDeath = BoolValue(true);
    ValueType showDistance = BoolValue(false);
    ValueType keepSeconds = FloatValue(60.f);

    bool dead = false;
    bool hasDeath = false;
    Vec3 deathPos {};
    std::chrono::steady_clock::time_point deathAt;

protected:
    std::wstringstream text(bool isDefault, bool inEditor) override;
};
