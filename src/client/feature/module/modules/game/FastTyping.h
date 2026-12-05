#pragma once
#include "client/feature/module/Module.h"

// Skips the per-key text translation when no text box is open. Removes per-keypress work.
class FastTyping : public Module {
public:
    FastTyping();
    ~FastTyping() override = default;
    void onRender(Event& evG);
};
