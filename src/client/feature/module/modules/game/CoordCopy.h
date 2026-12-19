#pragma once
#include "client/feature/module/Module.h"

class CoordCopy : public Module {
public:
    CoordCopy();

private:
    void onKey(Event& ev);

    ValueType copyKey = KeyValue(VK_F6);
    ValueType withCommas = BoolValue(false);
};
