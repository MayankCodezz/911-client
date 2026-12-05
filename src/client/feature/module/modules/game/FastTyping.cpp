#include "pch.h"
#include "FastTyping.h"
#include "client/input/Typing911.h"
#include "client/event/events/RenderOverlayEvent.h"

FastTyping::FastTyping()
    : Module("FastTyping", L"Fast Typing", L"Skips per-key text translation unless the 911 menu or Java Chat is open. May reduce stutter when pressing keys.",
             GAME, nokeybind) {
    listen<RenderOverlayEvent>(static_cast<EventListenerFunc>(&FastTyping::onRender), true);
    setEnabled(true);
}

void FastTyping::onRender(Event&) {
    g911FastTyping.store(isEnabled());
}
