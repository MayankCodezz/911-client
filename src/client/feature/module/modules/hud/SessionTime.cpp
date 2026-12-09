#include "pch.h"
#include "SessionTime.h"
#include "client/event/events/LeaveGameEvent.h"
#include <iomanip>

SessionTime::SessionTime()
    : TextModule("SessionTime", L"Session Time", L"How long this session has been running.", HUD) {
    listen<LeaveGameEvent>(static_cast<EventListenerFunc>(&SessionTime::onLeave), true);
}

void SessionTime::onLeave(Event& evG) {
    start = std::chrono::steady_clock::now();
}

std::wstringstream SessionTime::text(bool isDefault, bool inEditor) {
    std::wstringstream wss;
    auto secs =
        std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start).count();
    auto hours = secs / 3600;
    auto mins = (secs / 60) % 60;
    auto rem = secs % 60;
    wss << std::setfill(L'0') << std::setw(2) << hours << L":" << std::setw(2) << mins << L":" << std::setw(2) << rem;
    return wss;
}
