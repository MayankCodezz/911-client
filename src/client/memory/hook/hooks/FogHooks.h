#pragma once
#include "../Hook.h"
#include "mc/common/client/renderer/game/LevelRenderer.h"

// Fog toggle for 1.26.51.01 (G0th1c).
// Hooks LevelRendererCamera::setupFog and, after the original runs, pushes the
// current distance fog past any render distance so no fog is drawn.
class FogHooks : public HookGroup {
    static void __fastcall LevelRendererCamera_setupFog(void* self, SDK::ScreenContext* scn, float skyIntensityOverride);

public:
    FogHooks();

    // Called from the module's enable/disable path. Safe from any thread.
    static void setFogDisabled(bool disabled);
    static bool fogDisabled();
    // True only if the hook was installed and the signature matched.
    static bool hookActive();
};
