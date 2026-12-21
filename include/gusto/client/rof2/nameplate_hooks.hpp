#pragma once

// include/gusto/client/rof2/nameplate_hooks.hpp

#include "gusto/client/rof2/compatibility.hpp"
#include "gusto/client/rof2/hud_model.hpp"

namespace gusto::client::rof2
{
    struct NameplateOptions {
        bool conColors = true, pinkTarget = true, brackets = true, attackFlash = true;
        float flashChangesPerSecond = 15.5f;
        bool playerStatusColors = true, playerClassColors = false;
        bool targetBlink = true, targetBlinkAttackOnly = false;
        float blinkSpeed = 1.f; // Zeal: shared with target-ring flash speed
    };
    NameplateOptions GetNameplateOptions();
    void SetNameplateOptions(const NameplateOptions& options);
    void TickNameplateOptions();
    void SetNativePetOwnerNames(bool enabled);
    hud::NameplatePalettes GetNameplatePalettes();
    void SetNameplatePalettes(const hud::NameplatePalettes& palettes);
    std::uint32_t GetNameplateTagColor(void* spawn);

    bool InstallNameplateHooks(
        HMODULE module,
        const ValidatedClient& validation);
}
