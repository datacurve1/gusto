#include "gusto/client/rof2/mercenary_ui.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/hook_utils.hpp"

#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace gusto::client::rof2
{
    namespace
    {
        constexpr addresses::Global MercManager{0xe63e90, addresses::Storage::PointerStorage};
        constexpr addresses::Global EverQuest{0xe67ccc, addresses::Storage::PointerStorage};
        constexpr int MaxMercs = 100;
        constexpr std::size_t RosterOffset = 0x1e8;
        constexpr std::size_t RecordSize = 0xd0;
        constexpr std::size_t NameOffset = 0x39;
        constexpr std::size_t NameSize = 64;
        constexpr std::string_view SwitchPrefix = "/mercswitch ";
        using SwitchCommand = void(__cdecl *)(void*, const char*);
        using SocialFactory = int(__cdecl *)(const char*, const char*, int, int, int);
        using Unsuspend = void(__thiscall *)(void*);
        using Chat = void(__thiscall *)(void*, const char*, int, bool, bool);
        HMODULE client = nullptr;
        ValidatedClient clientToken;
        SwitchCommand originalSwitch = nullptr;
        SocialFactory createSocial = nullptr;
        Unsuspend requestUnsuspend = nullptr;
        Chat showChat = nullptr;
        bool hotkeysInstalled = false;

        template<class T>
        bool Read(std::uintptr_t address, T& value)
        {
            SIZE_T size = 0;
            return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                     &value, sizeof(value), &size) && size == sizeof(value);
        }

        struct Roster
        {
            int count = 0;
            std::uintptr_t records = 0;
            int capacity = 0;
            int unused = 0;
            int unlocked = 0;
            int selected = -1;
        };

        void* GetRoster(Roster& roster)
        {
            auto* manager = ResolvePointer(client, clientToken, MercManager,
                                           RosterOffset + sizeof(roster));
            if (!manager || !Read(reinterpret_cast<std::uintptr_t>(manager) + RosterOffset, roster) ||
                roster.count <= 0 || roster.count > MaxMercs || !roster.records)
                return nullptr;
            return manager;
        }

        std::uint64_t Identity(const Roster& roster, int row, bool templateOnly)
        {
            std::array<BYTE, NameOffset + NameSize> record{};
            if (!Read(roster.records + row * RecordSize, record))
                return 0;
            std::uint32_t mercTemplate = 0;
            std::memcpy(&mercTemplate, record.data(), sizeof(mercTemplate));
            if (!mercTemplate)
                return 0;
            // The native roster stores a template ID and the owned merc's name.
            // FNV-1a keeps the persistent social line short and free of quoting.
            std::uint64_t hash = 14695981039346656037ull;
            for (std::size_t i = 0; i < sizeof(mercTemplate); ++i)
                hash = (hash ^ record[i]) * 1099511628211ull;
            if (templateOnly)
                return hash;
            const auto* name = record.data() + NameOffset;
            const auto* end = static_cast<const BYTE*>(std::memchr(name, 0, NameSize));
            if (!end || end == name)
                return 0;
            for (; name != end; ++name)
                hash = (hash ^ *name) * 1099511628211ull;
            return hash;
        }

        int FindMerc(const Roster& roster, std::uint64_t id, bool templateOnly)
        {
            if (!id) return -1;
            int match = -1;
            for (int row = 0; row < roster.count; ++row)
            {
                if (Identity(roster, row, templateOnly) != id) continue;
                if (match >= 0) return -1;
                match = row;
            }
            return match;
        }

        template<class T>
        bool ParseNumber(std::string_view text, T& value, int base = 10)
        {
            auto result = std::from_chars(text.data(), text.data() + text.size(), value, base);
            return result.ec == std::errc{} && result.ptr == text.data() + text.size();
        }

        int __cdecl CreateMercSocial(const char* title, const char* command,
                                    int color, int slot, int replace)
        {
            // The native creator supplies a one-based /mercswitch row.
            const std::string_view line(command);
            if (!line.starts_with(SwitchPrefix))
                return createSocial(title, command, color, slot, replace);
            int row = 0;
            Roster roster;
            if (ParseNumber(line.substr(SwitchPrefix.size()), row) && GetRoster(roster) &&
                row > 0 && row <= roster.count)
            {
                --row;
                bool templateOnly = false;
                auto id = Identity(roster, row, templateOnly);
                if (!id)
                {
                    templateOnly = true;
                    id = Identity(roster, row, templateOnly);
                }
                if (FindMerc(roster, id, templateOnly) == row)
                {
                    char bound[32]{};
                    std::snprintf(bound, sizeof(bound), "/mercswitch %c%016llx",
                                  templateOnly ? '~' : '@', static_cast<unsigned long long>(id));
                    return createSocial(title, bound, color, slot, replace);
                }
            }
            return createSocial("Mercenaries", "/mercwindows", color, slot, replace);
        }

        void __cdecl SwitchMerc(void* player, const char* argument)
        {
            if (!argument || (argument[0] != '@' && argument[0] != '~'))
            {
                originalSwitch(player, argument);
                return;
            }
            std::string_view key(argument + 1);
            const auto last = key.find_last_not_of(" \t");
            if (last != std::string_view::npos) key = key.substr(0, last + 1);
            std::uint64_t id = 0;
            Roster roster;
            auto* manager = GetRoster(roster);
            const int row = manager && key.size() == 16 && ParseNumber(key, id, 16)
                ? FindMerc(roster, id, argument[0] == '~') : -1;
            if (row < 0)
            {
                if (auto* game = ResolvePointer(client, clientToken, EverQuest, 4))
                    showChat(game, "Mercenary hotkey could not find a unique match. Recreate it from Manage Mercenaries.",
                             15, true, true);
                return;
            }
            if (row == roster.selected)
            {
                // Use the same toggle as the native Unsuspend button only while
                // the selected merc is suspended. Pressing its key while active
                // leaves it summoned.
                BYTE spawned = 0;
                int state = 0;
                auto address = reinterpret_cast<std::uintptr_t>(manager);
                if (Read(address + 0x10c, spawned) && !spawned &&
                    Read(address + 0x110, state) && state == 1)
                    requestUnsuspend(manager);
                return;
            }
            char currentRow[8]{};
            std::snprintf(currentRow, sizeof(currentRow), "%d", row + 1);
            originalSwitch(player, currentRow);
        }

        template<class Fn, std::size_t N>
        Fn Native(std::uintptr_t va, const BYTE (&bytes)[N])
        {
            const auto address = ResolvePreferredVA(client, va, N);
            if (!address || std::memcmp(reinterpret_cast<const void*>(address), bytes, N))
                return nullptr;
            return reinterpret_cast<Fn>(address);
        }
    }

    bool InstallMercenaryHotkeys(HMODULE module, const ValidatedClient& validation)
    {
        if (!validation.IsValidFor(module)) return false;
        if (hotkeysInstalled) return client == module;
        client = module;
        clientToken = validation;
        createSocial = Native<SocialFactory>(0x4ea9f0, {0x53, 0x55, 0x56, 0x8b, 0x74, 0x24, 0x1c});
        const auto connection = ResolvePreferredVA(module, 0xdd25ac, sizeof(void*));
        BYTE suspendBytes[]{0x83, 0x3d, 0, 0, 0, 0, 0x00};
        std::memcpy(suspendBytes + 2, &connection, sizeof(connection));
        requestUnsuspend = Native<Unsuspend>(0x565290, suspendBytes);
        const auto chatAddress = ResolvePreferredVA(module, 0x51f1a0, 1);
        showChat = reinterpret_cast<Chat>(chatAddress);
        const auto managerAddress = ResolvePreferredVA(module, MercManager.preferredVA, sizeof(void*));
        constexpr std::uintptr_t CreateCall = 0x6e7019;
        const auto createCall = ResolvePreferredVA(module, CreateCall, 5);
        if (!createSocial || !requestUnsuspend || !showChat || !managerAddress || !createCall)
            return false;

        // Hook the native command, so both socials and typed /mercswitch
        // commands reach the same code. Preserve its numeric syntax.
        BYTE switchBytes[]{0x8b, 0x0d, 0, 0, 0, 0};
        std::memcpy(switchBytes + 2, &managerAddress, sizeof(managerAddress));
        if (!originalSwitch && !InstallDetour(module, validation, 0x478ac0,
            switchBytes, sizeof(switchBytes), reinterpret_cast<const void*>(&SwitchMerc),
            reinterpret_cast<void**>(&originalSwitch)))
            return false;

        // Redirect only the mercenary window's native Create Social call.
        CodePatch patch{CreateCall, {0xe8, 0xd2, 0x39, 0xe0, 0xff}, {0xe8, 0, 0, 0, 0}};
        const auto delta = reinterpret_cast<std::uintptr_t>(&CreateMercSocial) - (createCall + 5);
        std::memcpy(patch.replacement.data() + 1, &delta, sizeof(delta));
        hotkeysInstalled = ApplyCodePatches(module, validation, std::span(&patch, 1));
        return hotkeysInstalled;
    }

    bool InstallMercenaryUiExpansion(
        HMODULE module,
        const ValidatedClient& validation)
    {
        if (!validation.IsValidFor(module))
            return false;

        // RoF2 May 10, 2013 client.
        // Expand the mercenary management list to 100 entries.
        // Patch complete CMP instructions, not isolated bytes.
        const std::array<CodePatch, 3> patches{{
            {0x006E6E8C, {0x83, 0xFD, 0x06},
                         {0x83, 0xFD, 0x64}},
            {0x006E6EEF, {0x83, 0xFF, 0x06},
                         {0x83, 0xFF, 0x64}},
            // Mercenary capacity label: "%d of %d Max".
            {0x006E6946, {0x6A, 0x06},
                         {0x6A, 0x64}}
        }};

        return ApplyCodePatches(module, validation, patches);
    }
}
