#include "pch.h"
#include "DeathCoords.h"
#include "client/event/events/TickEvent.h"
#include <cmath>

namespace {
    std::wstring posToText(Vec3 const& p) {
        return std::to_wstring(static_cast<int>(std::floor(p.x))) + L" " +
               std::to_wstring(static_cast<int>(std::floor(p.y))) + L" " +
               std::to_wstring(static_cast<int>(std::floor(p.z)));
    }
}

DeathCoords::DeathCoords()
    : TextModule("DeathCoords", L"Death Coords", L"Remembers where you died and shows it after you respawn.", HUD) {
    addSetting("copy", L"Copy on death", L"Puts the death position on the clipboard", copyOnDeath);
    addSetting("distance", L"Show distance", L"Shows how far you are from where you died", showDistance);
    addSliderSetting("keep", L"Keep for (seconds)", L"0 keeps it until the next death", keepSeconds, FloatValue(0.f),
                     FloatValue(600.f), FloatValue(10.f));
    listen<TickEvent>(static_cast<EventListenerFunc>(&DeathCoords::onTick));
}

void DeathCoords::onTick(Event& ev) {
    auto ci = SDK::ClientInstance::get();
    if (!ci) return;
    auto plr = ci->getLocalPlayer();
    if (!plr) {
        dead = false;
        return;
    }
    auto hp = plr->getHealth();
    if (!hp) return;
    if (*hp <= 0.f) {
        if (!dead) {
            dead = true;
            deathPos = plr->getPos();
            deathAt = std::chrono::steady_clock::now();
            hasDeath = true;
            auto txt = posToText(deathPos);
            if (std::get<BoolValue>(copyOnDeath)) {
                util::SetClipboardText(txt);
                Latite::getNotifications().push(L"Death coords copied: " + txt);
            } else {
                Latite::getNotifications().push(L"Died at " + txt);
            }
        }
    } else {
        dead = false;
    }
}

std::wstringstream DeathCoords::text(bool isDefault, bool inEditor) {
    std::wstringstream wss;
    if (!hasDeath) {
        if (inEditor) wss << L"Died at 0 64 0";
        return wss;
    }
    float keep = std::get<FloatValue>(keepSeconds);
    if (keep > 0.f) {
        auto secs = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - deathAt).count();
        if (static_cast<float>(secs) > keep) return wss;
    }
    wss << L"Died at " << posToText(deathPos);
    if (std::get<BoolValue>(showDistance)) {
        auto ci = SDK::ClientInstance::get();
        if (ci) {
            if (auto plr = ci->getLocalPlayer()) {
                wss << L"  (" << static_cast<int>(plr->getPos().distance(deathPos)) << L"m)";
            }
        }
    }
    return wss;
}
