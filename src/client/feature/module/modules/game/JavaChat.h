#pragma once
#include "client/feature/module/Module.h"

// Java-style chat: press T (or /) for a small input box at the bottom of the screen. Enter sends, Esc
// closes the box and lets the game see the same Esc so it can pause.
class JavaChat : public Module {
public:
    JavaChat();
    ~JavaChat() override = default;

    void onKey(Event& evG);
    void onChar(Event& evG);
    void onRender(Event& evG);
    void onTick(Event& evG);

private:
    void closeBox();
    void sendBox();

    bool typing = false;
    std::wstring buf;
    wchar_t skip = 0;
    ValueType slashOpens = BoolValue(true);
};
