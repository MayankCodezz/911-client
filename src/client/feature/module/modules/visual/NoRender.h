#pragma once
#include "../../Module.h"

// Turns off parts of the game's own rendering by flipping Minecraft's hidden dev_* render options.
// Nothing is patched in the game code and nothing is sent to the server.
class NoRender : public Module {
public:
    NoRender();
    ~NoRender() override = default;

    void onEnable() override;
    void installPackAtStartup();
    void onDisable() override;

private:
    void onTick(Event& evG);
    void onFogColor(Event& evG);
    void applyAll();
    void restoreAll();
    void dumpOptions();
    void logStatus();

    ValueType fog = BoolValue(false);
    ValueType particles = BoolValue(false);
    ValueType sky = BoolValue(false);
    ValueType weather = BoolValue(false);
    ValueType entities = BoolValue(false);
    ValueType blockEntities = BoolValue(false);
    ValueType itemInHand = BoolValue(false);
    ValueType hud = BoolValue(false);
    ValueType chunkMap = BoolValue(false);
    bool dumped = false;
    bool fogFired = false;
    int statusTicks = 0;
};

// Installs the fog and particle resource pack once per launch, before any module runs.
void g0th1cInstallPackAtStartup();
