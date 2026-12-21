#pragma once

#include <cstdint>
#include <cstddef>

namespace gusto::client::rof2::addresses
{
    inline constexpr std::uintptr_t PreferredImageBase = 0x00400000;

    // Address interpretation is important:
    // DirectObject: the address itself is the object.
    // PointerStorage: the address contains a pointer to the object.
    enum class Storage
    {
        DirectObject,
        PointerStorage
    };

    struct Global
    {
        std::uintptr_t preferredVA;
        Storage storage;

        constexpr std::uintptr_t RVA() const
        {
            return preferredVA - PreferredImageBase;
        }
    };

    // Project Quarm / TAKP Titanium globals from the Quarm Zeal source
    // (CoastalRedwood/Zeal, Zeal/game_addresses.h). See docs/quarm-port.md.
    // There is no EverQuestInfo mega-struct on this client; EverQuestInfo
    // aliases the GAMEZONEINFO base so existing resolve calls stay in
    // bounds (features that read EverQuestInfo fields are inert until
    // mapped — see the port plan).

    // Direct object globals.
    inline constexpr Global EverQuestInfo{
        0x00798784, Storage::DirectObject // GAMEZONEINFO base (alias, see above)
    };

    inline constexpr Global ZoneInfo{
        0x00798784, Storage::DirectObject // GAMEZONEINFO
    };

    // Pointer-storage globals (address holds a pointer to the object).
    inline constexpr Global LocalPlayer{
        0x007F94CC, Storage::PointerStorage // Self (Entity*)
    };

    inline constexpr Global ControlledPlayer{
        0x007F94E0, Storage::PointerStorage // _ControlledPlayer (Entity*)
    };

    inline constexpr Global Target{
        0x007F94EC, Storage::PointerStorage // Target (Entity*)
    };

    inline constexpr Global TradeTarget{
        0x007F94EC, Storage::PointerStorage // no separate trade-target global found yet; alias of Target
    };

    inline constexpr Global Display{
        0x007F9510, Storage::PointerStorage // *(Display**)
    };

    inline constexpr Global SidlManager{
        0x0063D5CC, Storage::PointerStorage // pInstWindows (placeholder; SidlManager unused by Gusto today)
    };

    inline constexpr Global WindowManager{
        0x00809DB4, Storage::PointerStorage // CXWndManager**
    };

    inline constexpr Global ChatWindowManager{
        0x0063D5CC, Storage::PointerStorage // placeholder until the Quarm manager layout is mapped (stage 4)
    };

    // Additional Quarm globals used by the port (not in the RoF2 table).
    inline constexpr Global EntityListHead{
        0x007F9498, Storage::PointerStorage // *(Entity**) — linked-list head (Next at Entity+0x7C)
    };

    inline constexpr Global EntityIdArray{
        0x0078C47C, Storage::DirectObject // Entity*[5000] spawn-id LUT (direct base)
    };

    inline constexpr Global GroupInfo{
        0x007912B0, Storage::DirectObject // GroupInfo (direct base)
    };

    inline constexpr Global RaidInfo{
        0x007914D0, Storage::DirectObject // RaidInfo (direct base)
    };

    inline constexpr Global ActiveCorpse{
        0x007F9500, Storage::PointerStorage // Active_Corpse (Entity*)
    };

    // Sizes from the Quarm Zeal struct definitions (game_structures.h).
    inline constexpr std::size_t EverQuestInfoReferenceSize = 0x240;
    inline constexpr std::size_t ZoneInfoReferenceSize = 0x240; // GAMEZONEINFO (valid >= 0x23C)
    inline constexpr std::size_t DisplayReferenceSize = 0x3000; // Display (fields to 0x2CD0+)
    inline constexpr std::size_t PlayerClientReferenceSize = 0x160; // Entity allocation size
}
