#pragma once
#include "../../TextModule.h"

class HeldItemInfo : public TextModule {
public:
    HeldItemInfo();

private:
    void onTick(Event& ev);

    std::wstring label = L"-";

protected:
    std::wstringstream text(bool isDefault, bool inEditor) override;
};
