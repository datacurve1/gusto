#include "gusto/client/rof2/nameplate_hooks.hpp"
#include "gusto/client/rof2/tag_hooks.hpp"
#include "gusto/client/rof2/hud_overlay.hpp"
#include "gusto/client/rof2/hud_model.hpp"

#include "gusto/client/rof2/hook_utils.hpp"
#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/addresses.hpp"
#include "gusto/client/rof2/initialization.hpp"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <unordered_set>
#include <unordered_map>
#include <array>
#include <vector>
#include <fstream>
#include <filesystem>
#include <cstdint>
#include <climits>
#include <cstdio>
#include <cstring>
#include <limits>

namespace gusto::client::rof2
{
    namespace
    {
        constexpr std::uintptr_t SetNameSpriteStateVA = 0x004B0BD9;
        constexpr std::uintptr_t SetNameSpriteTintVA = 0x004B114D;
        constexpr std::uintptr_t ChangeBoneStringSpriteVA = 0x0058BE90;
        constexpr std::uintptr_t AutoRangeAttackSetterVA = 0x00520B40;
        constexpr std::uintptr_t AutoAttackSetterVA = 0x0052D4D0;

        constexpr BYTE StateExpected[] = {0xB8, 0xA8, 0x26, 0x00, 0x00};
        constexpr BYTE TintExpected[] = {0x83, 0xEC, 0x08, 0x57, 0x8B, 0xF9};
        constexpr BYTE ChangeBoneStringSpriteExpected[] =
            {0xB8, 0x00, 0x20, 0x00, 0x00};
        constexpr BYTE AttackSetterExpected[] =
            {0x8A, 0x44, 0x24, 0x04, 0x56};

        constexpr addresses::Global kPcClientGlobal{0x00dd261c,
                                                    addresses::Storage::PointerStorage};
        constexpr std::uintptr_t kPlayerActorOffset = 0x84; // Quarm: Entity.ActorInfo*
        constexpr std::uintptr_t kActorTintVtableOffset = 0x190;
        constexpr std::uintptr_t kCharacterTypeOffset = 0xA8;
        constexpr std::uintptr_t kLevelOffset = 0xAD;
        constexpr std::uintptr_t kDisplayNameSpriteOffset = 0x1228;

        constexpr BYTE kNpcType = 1;
        constexpr int kNameSpriteBone = 0;

        // RoF2 actor tint consumes color bytes in BGR order.
        struct NameplateBGR
        {
            std::uint8_t blue;
            std::uint8_t green;
            std::uint8_t red;
        };

        static_assert(sizeof(NameplateBGR) == 3);

        // Adjustable nameplate palettes (Colors menu page). Defaults are
        // Zeal's palette; con slots: 0 White, 1 Yellow, 2 Red, 3 Blue,
        // 4 LightBlue, 5 Green, 6 Pink(target).
        struct PaletteStore {
            std::array<std::atomic<std::uint32_t>, 12> status{};
            std::array<std::atomic<std::uint32_t>, 16> cls{};
            std::array<std::atomic<std::uint32_t>, 7> con{};
            PaletteStore() {
                const auto d = hud::DefaultNameplatePalettes();
                for (int i = 0; i < 12; ++i) status[i].store(d.status[i]);
                for (int i = 0; i < 16; ++i) cls[i].store(d.cls[i]);
                for (int i = 0; i < 7; ++i) con[i].store(d.con[i]);
            }
        };
        PaletteStore& Palettes() { static PaletteStore store; return store; }
        hud::NameplatePalettes SnapshotPalettes() {
            hud::NameplatePalettes pal;
            auto& store = Palettes();
            for (int i = 0; i < 12; ++i) pal.status[i] = store.status[i].load();
            for (int i = 0; i < 16; ++i) pal.cls[i] = store.cls[i].load();
            for (int i = 0; i < 7; ++i) pal.con[i] = store.con[i].load();
            return pal;
        }
        NameplateBGR BgrFromArgb(std::uint32_t argb) {
            return NameplateBGR{BYTE(argb), BYTE(argb >> 8), BYTE(argb >> 16)};
        }
        NameplateBGR ConColorAt(int idx) {
            return BgrFromArgb(Palettes().con[idx].load());
        }

        bool IsAttackingTargetNpc(void* self);
        // TEMP DIAG writer shared by bracket hooks (remove after diagnosis).
        void DiagBracketLine(ULONGLONG tick, const char* tag, const void* self, int id) {
            HMODULE mod=nullptr;
            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCWSTR>(&DiagBracketLine), &mod) && mod) {
              wchar_t pathBuf[MAX_PATH]{};
              if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                if (f) f << tag << " tick=" << tick << " self=" << self << " id=" << id;
              }
            }
        }
        bool BracketsAttacking(void* self);
        std::atomic_bool conColors{true}, pinkTarget{true}, attackBrackets{true}, attackFlash{true};
        std::atomic_bool targetBlink{true}, targetBlinkAttackOnly{false};
        std::atomic<float> blinkSpeed{1.f};
        std::atomic_bool playerStatusColors{true}, playerClassColors{false};
        std::atomic<float> flashRate{15.5f};
        std::atomic_bool nameOptionsDirty{false}, nativePetOwners{true};
        NameplateBGR TargetTint(void* spawn) {
            const bool attacking=IsAttackingTargetNpc(spawn);
            if (attackFlash && attacking &&
                hud::AttackFlashWhite(GetTickCount64(),flashRate.load()))
                return ConColorAt(0);
            NameplateBGR color=ConColorAt(6);
            if (targetBlink) { // Zeal target blink fade (shares ring flash speed)
                const float fade=hud::TargetBlinkFadeFactor(GetTickCount64(),blinkSpeed.load(),targetBlinkAttackOnly.load(),attacking);
                if (fade<1.f) {
                    color.blue=BYTE(color.blue*fade);
                    color.green=BYTE(color.green*fade);
                    color.red=BYTE(color.red*fade);
                }
            }
            return color;
        }

        constexpr LONG kMaxLoggedCalls = 500;

        using SetNameSpriteStateFn = int(__fastcall*)(void*, void*, void*, int); // Quarm: (display, unused, entity, show)
        using SetNameSpriteTintFn = int(__fastcall*)(void*, void*, void*); // Quarm: (display, unused, entity)
        using SetActorTintFn = void(__thiscall*)(void*, const NameplateBGR*);
        using ChangeBoneStringSpriteFn =
            void(__thiscall*)(void*, int, const char*);
        using ActorNameSetterFn =
            void(__thiscall*)(void*, int, const char*, const char*);
        using AttackStateSetterFn = void(__thiscall*)(void*, bool);

        SetNameSpriteStateFn g_originalState = nullptr;
        thread_local void* currentNameSpawn=nullptr;
        struct NameplateScope {
            void* previous=currentNameSpawn;
            explicit NameplateScope(void* spawn) {currentNameSpawn=spawn;}
            ~NameplateScope(){currentNameSpawn=previous;}
        };
        extern HMODULE g_module;
        extern ValidatedClient g_validation;
        void* NameplateDisplay() {
            static void* cached = nullptr;
            static ULONGLONG cachedAt = 0;
            const auto nowTick = GetTickCount64();
            if (cached && nowTick - cachedAt < 1000) return cached;
            void* display = ResolvePointer(g_module, g_validation, addresses::Display,
                                           addresses::DisplayReferenceSize);
            if (display) { cached = display; cachedAt = nowTick; }
            return display;
        }
        int InvokeNameState(void* spawn,bool show) {
            NameplateScope scope(spawn);
            void* display = NameplateDisplay();
            return (display && g_originalState) ? g_originalState(display,nullptr,spawn,show?1:0) : 0;
        }
        std::string PetOwnerFor(void* spawn);
        SetNameSpriteTintFn g_originalTint = nullptr;
        ChangeBoneStringSpriteFn g_originalChangeBoneStringSprite = nullptr;
        ActorNameSetterFn g_originalActorName = nullptr;
        AttackStateSetterFn g_originalAutoAttackSetter = nullptr;
        AttackStateSetterFn g_originalAutoRangeAttackSetter = nullptr;
        volatile LONG g_actorNameHookState = 0;

        bool IsAttackingTargetNpc(void* self);
        bool BracketsAttacking(void* self)
        {
            // Bracket display debounces the raw autoattack byte: it can
            // drop between swings (and reads can transiently fail), which
            // blinked >>Name<< in and out. Brackets stick for 1.5s after
            // the last attacking read on the same target; tint/flash
            // paths keep using the raw byte (Zeal semantics there).
            static void* lastTarget=nullptr;
            static ULONGLONG lastSeen=0;
            if (!self) return false;
            // >>Name<< is for NPC attack targets only. The Quarm
            // IsAttackingTargetNpc has no type check (the RoF2 one
            // required kNpcType), so targeting a group member with the
            // autoattack byte still set bracketed PCs, and player
            // sprites are rarely re-invoked to strip it afterwards
            // (2026-12-24: >> << stuck on group members not attacked).
            const ULONGLONG nowB=GetTickCount64();
            BYTE bracketType=255; SIZE_T gotType=0;
            const bool typeRead=ReadProcessMemory(GetCurrentProcess(),static_cast<const BYTE*>(self)+kCharacterTypeOffset,&bracketType,sizeof(bracketType),&gotType)!=0 && gotType==sizeof(bracketType);
            const bool isNpc=typeRead && bracketType==kNpcType;
            bool atk=false;
            if (isNpc && IsAttackingTargetNpc(self)) { lastTarget=self; lastSeen=nowB; atk=true; }
            const bool deb=isNpc && lastTarget==self && (nowB-lastSeen<=3000);
            // Stay bracketed while combat with this target is recent: the
            // autoattack byte drops between swings (slow weapons), which
            // made >>Name<< vanish and reappear every swing cycle.
            std::uint16_t id16=0;SIZE_T got=0;
            const bool idRead=ReadProcessMemory(GetCurrentProcess(),static_cast<const BYTE*>(self)+0x94,&id16,sizeof(id16),&got)!=0 && got==sizeof(id16);
            const bool rec=isNpc && idRead && HudRecentCombat(id16,6000);
            const bool result=isNpc && (atk || deb || rec);
            // TEMP DIAG (2026-12-24 brackets vanish mid-fight): log result
            // transitions per spawn with the deciding path, plus strip
            // events logged by the setter hooks below (StripDiag).
            // Remove after diagnosis.
            {
              static std::unordered_map<void*,bool> diagLast;
              auto it=diagLast.find(self);
              if (it==diagLast.end() || it->second!=result) {
                if (diagLast.size()>4096) diagLast.clear();
                diagLast[self]=result;
                DiagBracketLine(nowB, "BracketDiag", self, idRead?int(id16):-1);
                HMODULE mod=nullptr;
                if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       reinterpret_cast<LPCWSTR>(&BracketsAttacking), &mod) && mod) {
                  wchar_t pathBuf[MAX_PATH]{};
                  if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                    std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                    std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                    if (f) f << " id=" << (idRead?int(id16):-1) << " type=" << int(bracketType)
                             << " typeRead=" << typeRead << " atk=" << atk
                             << " deb=" << deb << " debAge=" << (lastTarget==self?static_cast<long long>(nowB-lastSeen):-1)
                             << " rec=" << rec << " result=" << result << "\n";
                  }
                }
              }
            }
            return result;
        }
        void __fastcall ActorNameSetterHook(
            void* actor, void*, int arg1, const char* text, const char* outputText);
        bool InstallActorNameHook(void** slot, void* original);


        HMODULE g_module = nullptr;
        ValidatedClient g_validation{};
        volatile LONG g_installed = 0;

        bool IsReadableRange(const void* address, std::size_t length)
        {
            if (!address || length == 0)
                return false;

            const auto start = reinterpret_cast<std::uintptr_t>(address);

            if (length > std::numeric_limits<std::uintptr_t>::max() - start)
                return false;

            const auto end = start + length;
            auto current = start;

            while (current < end)
            {
                MEMORY_BASIC_INFORMATION info{};

                if (!VirtualQuery(
                    reinterpret_cast<const void*>(current),
                    &info,
                    sizeof(info)))
                    return false;

                if (info.State != MEM_COMMIT ||
                    (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                    return false;

                const DWORD protection = info.Protect & 0xFF;
                const bool readable =
                    protection == PAGE_READONLY ||
                    protection == PAGE_READWRITE ||
                    protection == PAGE_WRITECOPY ||
                    protection == PAGE_EXECUTE_READ ||
                    protection == PAGE_EXECUTE_READWRITE ||
                    protection == PAGE_EXECUTE_WRITECOPY;

                if (!readable)
                    return false;

                const auto regionBase =
                    reinterpret_cast<std::uintptr_t>(info.BaseAddress);

                if (info.RegionSize >
                    std::numeric_limits<std::uintptr_t>::max() - regionBase)
                    return false;

                const auto regionEnd = regionBase + info.RegionSize;

                if (regionEnd <= current)
                    return false;

                current = (std::min)(static_cast<std::uintptr_t>(regionEnd), end);
            }

            return true;
        }

        bool IsExecutableAddress(const void* address)
        {
            if (!address)
                return false;

            MEMORY_BASIC_INFORMATION info{};

            if (!VirtualQuery(address, &info, sizeof(info)))
                return false;

            if (info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                return false;

            const DWORD protection = info.Protect & 0xFF;

            return protection == PAGE_EXECUTE ||
                   protection == PAGE_EXECUTE_READ ||
                   protection == PAGE_EXECUTE_READWRITE ||
                   protection == PAGE_EXECUTE_WRITECOPY;
        }

        template <typename T>
        bool ReadValue(const void* address, T& value)
        {
            if (!IsReadableRange(address, sizeof(T)))
                return false;

            std::memcpy(&value, address, sizeof(T));
            return true;
        }

        // Length of the NUL-terminated string at `text` if it terminates
        // within maxLen readable bytes. One VirtualQuery per VM region
        // instead of one per character.
        bool ReadableStringLength(const char* text, std::size_t maxLen, std::size_t& length)
        {
            length = 0;
            if (!text) return false;
            while (length < maxLen)
            {
                const auto* source = text + length;
                MEMORY_BASIC_INFORMATION info{};
                if (!VirtualQuery(source, &info, sizeof(info)) ||
                    info.State != MEM_COMMIT ||
                    (info.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
                    return false;
                const DWORD protection = info.Protect & 0xFF;
                const bool readable =
                    protection == PAGE_READONLY ||
                    protection == PAGE_READWRITE ||
                    protection == PAGE_WRITECOPY ||
                    protection == PAGE_EXECUTE_READ ||
                    protection == PAGE_EXECUTE_READWRITE ||
                    protection == PAGE_EXECUTE_WRITECOPY;
                if (!readable)
                    return false;
                const auto regionBase = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
                if (info.RegionSize > std::numeric_limits<std::uintptr_t>::max() - regionBase)
                    return false;
                const auto regionEnd = regionBase + static_cast<std::uintptr_t>(info.RegionSize);
                const auto address = reinterpret_cast<std::uintptr_t>(source);
                if (regionEnd <= address)
                    return false;
                const std::size_t chunk = static_cast<std::size_t>(
                    (std::min)(regionEnd, reinterpret_cast<std::uintptr_t>(text) + maxLen) - address);
                const char* nul = static_cast<const char*>(std::memchr(source, '\0', chunk));
                if (nul)
                {
                    length += static_cast<std::size_t>(nul - source);
                    return true;
                }
                length += chunk;
            }
            return false;
        }





        NameplateBGR GetNpcConColor(int playerLevel, int npcLevel)
        {
            const int difference = npcLevel - playerLevel;

            if (difference == 0)
                return ConColorAt(0);

            if (difference > 0)
                return ConColorAt(difference <= 3 ? 1 : 2);

            int greenThreshold = -16;
            int lightBlueThreshold = -11;

            if (playerLevel <= 7)
            {
                greenThreshold = -4;
                lightBlueThreshold = -4;
            }
            else if (playerLevel <= 8)
            {
                greenThreshold = -5;
                lightBlueThreshold = -4;
            }
            else if (playerLevel <= 12)
            {
                greenThreshold = -6;
                lightBlueThreshold = -4;
            }
            else if (playerLevel <= 16)
            {
                greenThreshold = -7;
                lightBlueThreshold = -5;
            }
            else if (playerLevel <= 20)
            {
                greenThreshold = -8;
                lightBlueThreshold = -6;
            }
            else if (playerLevel <= 24)
            {
                greenThreshold = -9;
                lightBlueThreshold = -7;
            }
            else if (playerLevel <= 28)
            {
                greenThreshold = -10;
                lightBlueThreshold = -8;
            }
            else if (playerLevel <= 30)
            {
                greenThreshold = -11;
                lightBlueThreshold = -9;
            }
            else if (playerLevel <= 32)
            {
                greenThreshold = -12;
                lightBlueThreshold = -9;
            }
            else if (playerLevel <= 36)
            {
                greenThreshold = -13;
                lightBlueThreshold = -10;
            }
            else if (playerLevel <= 40)
            {
                greenThreshold = -11;
                lightBlueThreshold = -6;
            }
            else if (playerLevel <= 44)
            {
                greenThreshold = -16;
                lightBlueThreshold = -12;
            }
            else if (playerLevel <= 48)
            {
                greenThreshold = -17;
                lightBlueThreshold = -13;
            }
            else if (playerLevel <= 52)
            {
                greenThreshold = -18;
                lightBlueThreshold = -14;
            }
            else if (playerLevel <= 54)
            {
                greenThreshold = -19;
                lightBlueThreshold = -15;
            }
            else if (playerLevel <= 56)
            {
                greenThreshold = -20;
                lightBlueThreshold = -15;
            }
            else if (playerLevel <= 60)
            {
                greenThreshold = -21;
                lightBlueThreshold = -16;
            }
            else if (playerLevel <= 61)
            {
                greenThreshold = -19;
                lightBlueThreshold = -14;
            }
            else if (playerLevel <= 62)
            {
                greenThreshold = -17;
                lightBlueThreshold = -12;
            }

            if (difference <= greenThreshold)
                return ConColorAt(5);

            if (difference <= lightBlueThreshold)
                return ConColorAt(4);

            return ConColorAt(3);
        }

        const std::unordered_set<std::uint32_t>& GroupMemberIdsCached()
        {
            static std::unordered_set<std::uint32_t> cached;
            static ULONGLONG cachedAt = 0;
            const auto nowTick = GetTickCount64();
            if (nowTick - cachedAt < 250) return cached;
            cachedAt = nowTick;
            cached.clear();
            // Quarm GroupInfo (0x7912B0): LeaderName+0x15C, EntityList+0x148.
            const auto groupInfo = reinterpret_cast<const BYTE*>(
                ResolvePreferredVA(g_module, 0x7912b0, 0x15c + 64));
            char leader[64]{};
            if (!groupInfo || !ReadValue(groupInfo + 0x15c, leader) || !leader[0]) return cached;
            for (int i = 0; i < 5; ++i)
            {
                void* member = nullptr;
                std::uint16_t id = 0;
                if (ReadValue(groupInfo + 0x148 + i * 4, member) && member &&
                    ReadValue(static_cast<const BYTE*>(member) + 0x94, id) && id)
                    cached.insert(id);
            }
            return cached;
        }

        const std::unordered_set<std::string>& RaidNamesCached()
        {
            static std::unordered_set<std::string> cached;
            static ULONGLONG cachedAt = 0;
            const auto nowTick = GetTickCount64();
            if (nowTick - cachedAt < 250) return cached;
            cachedAt = nowTick;
            cached.clear();
            // Quarm RaidInfo (0x7914D0): MemberCount+0x3ACC, names at +0x48+i*0xD0.
            const auto raid = reinterpret_cast<const BYTE*>(
                ResolvePreferredVA(g_module, 0x7914d0, 0x3ad0));
            if (!raid) return cached;
            int count = 0;
            if (!ReadValue(raid + 0x3acc, count)) return cached;
            count = std::clamp(count, 0, 72);
            for (int i = 0; i < count; ++i)
            {
                char text[64]{};
                if (!ReadValue(raid + 0x48 + i * 0xd0, text)) continue;
                text[sizeof(text) - 1] = '\0';
                if (text[0]) cached.emplace(text);
            }
            return cached;
        }

        hud::PlayerNameplateStatus ReadPlayerStatus(const BYTE* selfBytes,
                                                    const BYTE* localBytes)
        {
            hud::PlayerNameplateStatus status;
            auto copy = [&](const BYTE* base, std::uintptr_t off, auto& out) {
                std::memcpy(&out, base + off, sizeof(out));
            };
            BYTE clsByte = 0;
            copy(selfBytes, 0xA9, clsByte);
            status.cls = clsByte;
            int afk = 0;
            copy(selfBytes, 0x11C, afk);
            status.afk = afk != 0;
            BYTE ldByte = 0;
            copy(selfBytes, 0x108, ldByte);
            status.ld = ldByte != 0;
            std::uint32_t anon = 0;
            copy(selfBytes, 0x114, anon);
            status.roleplay = anon == 2;
            short guild = 0, selfGuild = 0;
            copy(selfBytes, 0xA0, guild);
            copy(localBytes, 0xA0, selfGuild);
            status.myGuild = guild > 0 && guild == selfGuild;
            status.otherGuild = guild > 0 && guild != selfGuild;
            status.self = selfBytes == localBytes;
            std::uint16_t id = 0;
            copy(selfBytes, 0x94, id);
            status.group = GroupMemberIdsCached().contains(id);
            char nameText[64]{};
            copy(selfBytes, 0x01, nameText);
            nameText[sizeof(nameText) - 1] = '\0';
            status.raid = RaidNamesCached().contains(std::string(nameText));
            // LFG via ActorInfo.IsLookingForGroup (+0x438, Zeal ActorInfo).
            void* actorInfo = nullptr;
            copy(selfBytes, 0x84, actorInfo);
            std::uint32_t lfg = 0;
            if (actorInfo) copy(static_cast<const BYTE*>(actorInfo), 0x438, lfg);
            status.lfg = lfg != 0;
            status.guildLfg = status.lfg && status.myGuild;
            // PvP per Zeal get_player_color_index: IsPlayerKill flag
            // (+0xB0); self is always the PVP color, guild/group/raid
            // members are allies, everyone else is an enemy.
            BYTE pvpFlag = 0;
            copy(selfBytes, 0xB0, pvpFlag);
            if (pvpFlag)
            {
                if (status.self) status.pvpEnemy = true;
                else if (status.myGuild || status.group || status.raid) status.pvpAlly = true;
                else status.pvpEnemy = true;
            }
            return status;
        }

        void ApplyNpcConColor(void* self)
        {
            if (!self || !g_module || !g_validation.IsValidFor(g_module))
                return;

            // Validate the PlayerClient object before reading its fields.
            // IsReadableRange issues a VirtualQuery per page span and this
            // runs per tint call (hundreds/sec while turning): cache the
            // validation per spawn for 250ms (spawn objects persist far
            // longer than that; the sweep revalidates on expiry).
            {
                static std::unordered_map<void*,ULONGLONG> validatedSpawns;
                const auto nowTick = GetTickCount64();
                const auto hit = validatedSpawns.find(self);
                if (hit==validatedSpawns.end() || nowTick-hit->second>=250)
                {
                    if (!IsReadableRange(
                        self, addresses::PlayerClientReferenceSize))
                        return;
                    if (validatedSpawns.size()>4096) validatedSpawns.clear();
                    validatedSpawns[self]=nowTick;
                }
            }

            const auto selfAddress = reinterpret_cast<std::uintptr_t>(self);

            BYTE characterType = 0;
            BYTE npcLevel = 0;

            // The whole PlayerClient range was validated above; copy the
            // fields directly instead of a VirtualQuery per ReadValue.
            std::memcpy(&characterType,
                reinterpret_cast<const void*>(selfAddress + kCharacterTypeOffset),
                sizeof(characterType));

            const bool isNpc = characterType == kNpcType;
            const bool isPlayer = characterType == 0;
            // Corpses (and any other character types) keep client tinting.
            if (!isNpc && !isPlayer)
                return;

            if (isNpc)
                std::memcpy(&npcLevel,
                    reinterpret_cast<const void*>(selfAddress + kLevelOffset),
                    sizeof(npcLevel));

            // Local player pointer/level changes only on zone or level
            // events; cache the resolved pointer briefly (the level
            // byte itself is still read fresh below).
            static void* cachedLocalPlayer = nullptr;
            static ULONGLONG cachedLocalAt = 0;
            void* localPlayer = nullptr;
            {
                const auto nowTick = GetTickCount64();
                if (cachedLocalPlayer && nowTick - cachedLocalAt < 250)
                    localPlayer = cachedLocalPlayer;
                else
                {
                    localPlayer = ResolvePointer(
                        g_module,
                        g_validation,
                        addresses::LocalPlayer,
                        addresses::PlayerClientReferenceSize);
                    if (localPlayer)
                    {
                        cachedLocalPlayer = localPlayer;
                        cachedLocalAt = nowTick;
                    }
                }
            }

            if (!localPlayer)
                return;

            BYTE playerLevel = 0;

            // localPlayer was range-validated by ResolvePointer above.
            std::memcpy(&playerLevel,
                reinterpret_cast<const BYTE*>(localPlayer) + kLevelOffset,
                sizeof(playerLevel));

            // Zero is not a usable character level.
            if (isNpc && (playerLevel == 0 || npcLevel == 0))
                return;

            void* actorInfo = nullptr;
            std::memcpy(&actorInfo,
                reinterpret_cast<const void*>(selfAddress + kPlayerActorOffset),
                sizeof(actorInfo));
            if (!actorInfo) return;
            void* dag = nullptr;
            if (!ReadValue(reinterpret_cast<const BYTE*>(actorInfo) + 0x288, dag) || !dag) return;
            void* sprite = nullptr;
            if (!ReadValue(static_cast<const BYTE*>(dag) + 0x8, sprite) || !sprite) return;
            std::uint32_t magic = 0;
            if (!ReadValue(static_cast<const BYTE*>(sprite), magic) || magic != 0x51) return;

            const ClientState* clientState = GetClientState();
            const bool isTarget =
                clientState &&
                clientState->GetTarget() ==
                    reinterpret_cast<PlayerClient*>(self);

            NameplateBGR chosen{};
            bool haveChosen = false;
            if (isTarget && pinkTarget.load())
            {
                chosen = TargetTint(self); haveChosen = true;
            }
            else if (isNpc)
            {
                if (!conColors.load()) return;
                chosen = GetNpcConColor(playerLevel, npcLevel); haveChosen = true;
            }
            else
            {
                if (!playerStatusColors.load() && !playerClassColors.load()) return;
                const auto status = ReadPlayerStatus(
                    reinterpret_cast<const BYTE*>(self),
                    reinterpret_cast<const BYTE*>(localPlayer));
                const std::uint32_t argb = hud::PlayerNameplateColor(
                    status, playerStatusColors.load(), playerClassColors.load(),
                    SnapshotPalettes());
                if (!argb) return;
                chosen = BgrFromArgb(argb); haveChosen = true;
            }
            if (!haveChosen) return;
            // GAMESTRINGSPRITE.Color (GAMEARGBCOLOR at +0x48, B,G,R,A order).
            const std::uint32_t spriteColor = 0xff000000u |
                (std::uint32_t(chosen.red) << 16) | (std::uint32_t(chosen.green) << 8) | chosen.blue;
            std::memcpy(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(sprite) + 0x48),
                        &spriteColor, sizeof(spriteColor));
        }

        // __fastcall with the 3rd parameter on the stack matches a thiscall
        // with one stack argument.
        int __fastcall SetNameSpriteStateHook(
            void* self, void*, void* entity, int show)
        {
            TickTags();
            const int result = g_originalState ? g_originalState(self,nullptr,entity,show) : 0;
            // Targets render as >>Name<< only while attacking (Zeal
            // autoattack byte via IsAttackingTargetNpc): rewrite the
            // sprite text through ChangeDagStringSprite in BOTH
            // directions — bracket on attack start, strip on stop
            // (the previous version never stripped, so >>Name<< stuck
            // after combat until the sprite text regenerated).
            if (!entity || !show || !attackBrackets.load()) return result;
            const bool attacking = BracketsAttacking(entity);
            auto diagBail = [&](const char* why) {
                const auto* stB = GetClientState();
                if (attacking && stB && stB->GetTarget()==entity) {
                    DiagBracketLine(GetTickCount64(),"RewriteBail",entity,-1);
                    HMODULE mod=nullptr;
                    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                           reinterpret_cast<LPCWSTR>(&DiagBracketLine), &mod) && mod) {
                      wchar_t pathBuf[MAX_PATH]{};
                      if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                        std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                        std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                        if (f) f << " why=" << why << "\n";
                      }
                    }
                }
                return result;
            };
            if (!IsReadableRange(entity, addresses::PlayerClientReferenceSize)) return diagBail("range");
            const auto* entityBytes = static_cast<const BYTE*>(entity);
            void* actorInfo = nullptr;
            if (!ReadValue(entityBytes + 0x84, actorInfo) || !actorInfo) return diagBail("actorInfo");
            void* dag = nullptr;
            if (!ReadValue(static_cast<const BYTE*>(actorInfo) + 0x288, dag) || !dag) return diagBail("dag");
            void* sprite = nullptr;
            if (!ReadValue(static_cast<const BYTE*>(dag) + 0x8, sprite) || !sprite) return diagBail("sprite");
            std::uint32_t magic = 0;
            if (!ReadValue(static_cast<const BYTE*>(sprite), magic) || magic != 0x51) return diagBail("magic");
            int fontTexture = 0, worldStarted = 0;
            if (!ReadValue(static_cast<const BYTE*>(self) + 0x2ca4, worldStarted) || !worldStarted) return diagBail("worldFont");
            if (!ReadValue(static_cast<const BYTE*>(self) + 0x2e08, fontTexture) || !fontTexture) return diagBail("curText");
            const char* curText = nullptr;
            std::uint32_t curLen = 0;
            if (!ReadValue(static_cast<const BYTE*>(sprite) + 0x18, curText) || !curText) return diagBail("curLen");
            if (!ReadValue(static_cast<const BYTE*>(sprite) + 0x1c, curLen)) return diagBail("lenMismatch");
            std::size_t checkedLen = 0;
            if (!ReadableStringLength(curText, 480, checkedLen) || checkedLen != curLen) return diagBail("changeAddr");
            const std::string bracketed = hud::AttackNameplate(std::string(curText, curLen), attacking);
            if (bracketed == std::string_view(curText, curLen)) return result;
            const auto changeAddr = ResolvePreferredVA(g_module, 0x4B0AA8, 1);
            if (!changeAddr) return result;
            using ChangeDagFn = int(__thiscall*)(void*, void*, int, const char*);
            reinterpret_cast<ChangeDagFn>(changeAddr)(self, dag, fontTexture, bracketed.c_str());
            return result;
        }

        // No stack arguments: matches a thiscall with no arguments.
        int __fastcall SetNameSpriteTintHook(void* self, void*, void* entity)
        {
            const int result = g_originalTint ? g_originalTint(self,nullptr,entity) : 0;

            // Preserve the client's normal tint unless a Gusto color applies.
            ApplyNpcConColor(entity);

            return result;
        }

        bool IsAttackingTargetNpc(void* self)
        {
            // Zeal: auto-attack is the direct byte is_autoattacking()
            // (0x7F6FFE); the blink/flash applies to the current target.
            if (!self) return false;
            const auto* state = GetClientState();
            if (!state || state->GetTarget() != self) return false;
            static std::uintptr_t addr = 0;
            static bool tried = false;
            if (!tried) { tried = true; addr = ResolvePreferredVA(g_module, 0x7f6ffe, 1); }
            BYTE attacking = 0;
            return addr && ReadValue(reinterpret_cast<const void*>(addr), attacking) && attacking != 0;
        }

        void __fastcall ActorNameSetterHook(
            void* actor, void*, int arg1, const char* text, const char* outputText)
        {
            const auto original = g_originalActorName;
            if (!original)
                return;
            if (arg1!=kNameSpriteBone) { original(actor,arg1,text,outputText); return; }

            const std::string tag=GetActorTagText(actor);
            const char* replacement=outputText;
            std::string formatted;
            if (outputText) {
                std::size_t length=0;
                if (ReadableStringLength(outputText,480,length)) {
                    const auto* state=GetClientState();
                    void* target=state?state->GetTarget():nullptr;
                    void* targetActor=nullptr;
                    bool matches=target && ReadValue(static_cast<const BYTE*>(target)+kPlayerActorOffset,targetActor) && targetActor==actor;
                    // Tag text is drawn with the tag icon, not in the
                    // sprite; strip any legacy embedded form so the pet
                    // owner-line dedup below still recognizes the caption.
                    std::string body=hud::StripTagText(
                        std::string_view(outputText,length),tag);
                    void* contextActor=nullptr; BYTE contextType=255;
                    if (currentNameSpawn &&
                        ReadValue(static_cast<const BYTE*>(currentNameSpawn)+kPlayerActorOffset,contextActor) && contextActor==actor &&
                        ReadValue(static_cast<const BYTE*>(currentNameSpawn)+kCharacterTypeOffset,contextType) && contextType==1)
                        body=hud::PetNameplate(body,PetOwnerFor(currentNameSpawn));
                    body=hud::StripMercSuffix(body);
                    const bool atkEval=matches && BracketsAttacking(target);
                    formatted=hud::AttackNameplate(body,attackBrackets && atkEval);
                    replacement=formatted.c_str();
                    // TEMP DIAG: setter identity when the scoped spawn is
                    // the current target (actor vs targetActor equality).
                    if (currentNameSpawn && target && currentNameSpawn==target) {
                        DiagBracketLine(GetTickCount64(),"SetterId",actor,-1);
                        HMODULE mod=nullptr;
                        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                               reinterpret_cast<LPCWSTR>(&DiagBracketLine), &mod) && mod) {
                          wchar_t pathBuf[MAX_PATH]{};
                          if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                            std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                            std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                            if (f) f << " actorEqTargetActor=" << (targetActor==actor)
                                     << " actorEqContext=" << (contextActor==actor)
                                     << " matches=" << matches << " atkEval=" << atkEval
                                     << " bodyBracketed=" << (body.rfind(">>",0)==0) << "\n";
                          }
                        }
                    }
                    // TEMP DIAG: setter writes for the target's actor (or the
                    // scoped spawn's actor) that strip brackets.
                    if ((target && targetActor==actor) || (currentNameSpawn && contextActor==actor)) {
                        const bool wouldAtk=target?BracketsAttacking(target):false;
                        if (!(attackBrackets && atkEval)) {
                            const ULONGLONG nowD=GetTickCount64();
                            DiagBracketLine(nowD,"StripDiag-Setter",actor,-1);
                            HMODULE mod=nullptr;
                            if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                                   reinterpret_cast<LPCWSTR>(&DiagBracketLine), &mod) && mod) {
                              wchar_t pathBuf[MAX_PATH]{};
                              if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                                std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                                std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                                if (f) f << " bone=" << arg1 << " matches=" << matches
                                         << " atkEval=" << atkEval << " wouldAtk=" << wouldAtk
                                         << " scopedIsTarget=" << (currentNameSpawn&&currentNameSpawn==target)
                                         << " bodyBracketed=" << (body.rfind(">>",0)==0) << "\n";
                              }
                            }
                        }
                    }
                }
            }

            original(actor, arg1, text, replacement);
        }

        bool InstallActorNameHook(void** slot, void* original)
        {
            // Fast path: once installed, skip the readable/executable
            // validation reads on every ApplyNpcConColor call.
            if (InterlockedCompareExchange(&g_actorNameHookState, 0, 0) == 2)
                return true;
            if (!slot || !original ||
                !IsReadableRange(slot, sizeof(void*)) ||
                !IsExecutableAddress(original))
                return false;

            const LONG state =
                InterlockedCompareExchange(&g_actorNameHookState, 1, 0);
            if (state != 0)
                return state == 2;

            g_originalActorName =
                reinterpret_cast<ActorNameSetterFn>(original);

            DWORD oldProtection = 0;
            if (!VirtualProtect(
                    slot, sizeof(void*), PAGE_EXECUTE_READWRITE, &oldProtection))
            {
                g_originalActorName = nullptr;
                InterlockedExchange(&g_actorNameHookState, 0);
                return false;
            }

            void* previous = InterlockedCompareExchangePointer(
                reinterpret_cast<PVOID volatile*>(slot),
                reinterpret_cast<PVOID>(&ActorNameSetterHook),
                original);

            DWORD ignoredProtection = 0;
            const BOOL restored =
                VirtualProtect(slot, sizeof(void*), oldProtection, &ignoredProtection);

            const bool installed =
                previous == original ||
                previous == reinterpret_cast<void*>(&ActorNameSetterHook);

            if (installed)
            {
                InterlockedExchange(&g_actorNameHookState, 2);

                return true;
            }

            g_originalActorName = nullptr;
            InterlockedExchange(&g_actorNameHookState, 0);
            return false;
        }

        void RefreshTargetNpcNameplate()
        {
            const ClientState* clientState = GetClientState();
            if (!clientState || !g_originalState)
                return;

            PlayerClient* target = clientState->GetTarget();
            if (!target)
                return;

            const auto* bytes = reinterpret_cast<const BYTE*>(target);
            BYTE characterType = 0;

            if (!IsReadableRange(
                    bytes, addresses::PlayerClientReferenceSize) ||
                !ReadValue(bytes + kCharacterTypeOffset, characterType) ||
                characterType != kNpcType)
                return;

            void* targetActor = nullptr;
            if (!ReadValue(bytes + kPlayerActorOffset, targetActor) ||
                !targetActor)
                return;

            InvokeNameState(target, true);
        }

        void __fastcall AutoAttackSetterHook(void* self, void*, bool enabled)
        {
            const auto original = g_originalAutoAttackSetter;
            if (original)
                original(self, enabled);
        }

        void __fastcall AutoRangeAttackSetterHook(void* self, void*, bool enabled)
        {
            const auto original = g_originalAutoRangeAttackSetter;
            if (original)
                original(self, enabled);
        }





        bool IsAttackingTargetNpcSprite(void* sprite)
        {
            return IsAttackingTargetNpc(sprite);
        }

        void* EntityById(std::uint16_t id) {
            // Zeal get_entity_by_id: Entity*[5000] at 0x78C47C.
            if (!id || id >= 5000) return nullptr;
            const auto table = ResolvePreferredVA(g_module, 0x78c47c, 5000 * sizeof(void*));
            void* ent = nullptr;
            return table && ReadValue(reinterpret_cast<const void*>(
                                   table + std::size_t(id) * sizeof(void*)), ent) ? ent : nullptr;
        }
        std::string PetOwnerFor(void* spawn) {
            if (!nativePetOwners || !g_validation.IsValidFor(g_module)) return {};
            // Zeal Entity: PetOwnerSpawnId WORD +0x96, Name +0x01 (30).
            BYTE type=255; std::uint16_t owner=0;
            if (!ReadValue(static_cast<const BYTE*>(spawn)+kCharacterTypeOffset,type) || type!=1 ||
                !ReadValue(static_cast<const BYTE*>(spawn)+0x96,owner) || !owner) return {};
            void* player=EntityById(owner);
            if (!player || !ReadValue(static_cast<const BYTE*>(player)+kCharacterTypeOffset,type) || type!=0) return {};
            std::array<char,31> name{};
            if (!ReadValue(static_cast<const BYTE*>(player)+0x01,name)) return {};
            name.back()='\0';
            return std::string(name.data());
        }
        void __fastcall ChangeBoneStringSpriteHook(void* self,void*,int bone,const char* text) {
            const auto original=g_originalChangeBoneStringSprite;
            if (!original) return;
            NameplateScope scope(self);
            if (bone!=kNameSpriteBone || !text) {
                // TEMP DIAG: unbracketed passthrough writes for the target.
                const auto* stD=GetClientState();
                if (stD && stD->GetTarget()==self && bone!=kNameSpriteBone) {
                    const ULONGLONG nowD=GetTickCount64();
                    DiagBracketLine(nowD,"StripDiag-BonePass",self,-1);
                    HMODULE mod=nullptr;
                    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                           reinterpret_cast<LPCWSTR>(&DiagBracketLine), &mod) && mod) {
                      wchar_t pathBuf[MAX_PATH]{};
                      if (GetModuleFileNameW(mod, pathBuf, MAX_PATH)) {
                        std::filesystem::path dir=std::filesystem::path(pathBuf).parent_path();
                        std::ofstream f((dir / L"gusto-diaglog.txt"), std::ios::app);
                        if (f) f << " bone=" << bone << " textNull=" << (text==nullptr) << "\n";
                      }
                    }
                }
                original(self,bone,text); return;
            }
            std::size_t length=0;
            if (!ReadableStringLength(text,480,length)) { original(self,bone,text); return; }
            BYTE type=255;
            std::string result(text,length);
            if (ReadValue(static_cast<const BYTE*>(self)+kCharacterTypeOffset,type) && type==1)
                result=hud::PetNameplate(result,PetOwnerFor(self));
            result=hud::AttackNameplate(result,attackBrackets && BracketsAttacking(self));
            original(self,bone,result.c_str());
        }



    }

    NameplateOptions GetNameplateOptions() {
        return {conColors.load(), pinkTarget.load(), attackBrackets.load(),
                attackFlash.load(), flashRate.load(),
                playerStatusColors.load(), playerClassColors.load(),
                targetBlink.load(), targetBlinkAttackOnly.load(), blinkSpeed.load()};
    }
    void SetNameplateOptions(const NameplateOptions& o) {
        conColors=o.conColors; pinkTarget=o.pinkTarget; attackBrackets=o.brackets;
        attackFlash=o.attackFlash;
        playerStatusColors=o.playerStatusColors; playerClassColors=o.playerClassColors;
        flashRate=std::isfinite(o.flashChangesPerSecond)
            ? std::clamp(o.flashChangesPerSecond, 1.f, 16.f) : 15.5f;
        targetBlink=o.targetBlink; targetBlinkAttackOnly=o.targetBlinkAttackOnly;
        blinkSpeed=std::isfinite(o.blinkSpeed) ? std::clamp(o.blinkSpeed, .1f, 5.f) : 1.f;
        nameOptionsDirty=true;
    }
    hud::NameplatePalettes GetNameplatePalettes() {
        return SnapshotPalettes();
    }
    void SetNameplatePalettes(const hud::NameplatePalettes& palettes) {
        auto& store = Palettes();
        for (int i = 0; i < 12; ++i) store.status[i].store(palettes.status[i]);
        for (int i = 0; i < 16; ++i) store.cls[i].store(palettes.cls[i]);
        for (int i = 0; i < 7; ++i) store.con[i].store(palettes.con[i]);
        nameOptionsDirty = true;
    }
    void SetNativePetOwnerNames(bool enabled) {
        if (nativePetOwners.exchange(enabled)!=enabled) nameOptionsDirty=true;
    }
    void TickNameplateOptions() {
        if (!g_installed || !g_validation.IsValidFor(g_module)) return;
        const auto* state=GetClientState();
        if (!state) return;
        void* target=state->GetTarget();
        static void* oldTarget=nullptr;
        static bool oldAttack=false;
        static ULONGLONG lastAttackApply=0;
        // Attack-state validation costs several VirtualQuerys; sample it
        // at 20Hz instead of every frame (tint application below still
        // reads the live state when it runs).
        static ULONGLONG attackCheckAt=0;
        static bool cachedAttacking=false;
        static bool cachedBracketAttack=false;
        static bool oldBracketAttack=false;
        const auto attackNow=GetTickCount64();
        if (attackNow-attackCheckAt>=50) {
            cachedAttacking=IsAttackingTargetNpc(target);
            cachedBracketAttack=BracketsAttacking(target);
            attackCheckAt=attackNow;
        }
        const bool attacking=cachedAttacking;
        const bool bracketAttack=cachedBracketAttack;
        const bool changed=nameOptionsDirty.exchange(false);
        static ULONGLONG petTick=0;
        static std::unordered_map<void*,std::pair<std::uint32_t,std::uint32_t>> owners;
        const auto now=GetTickCount64();
        const bool checkPets=now-petTick>=500;
        const bool targetChanged=target!=oldTarget || attacking!=oldAttack || bracketAttack!=oldBracketAttack;
        // A target/attack change only needs the affected nameplates
        // refreshed, not a walk of the whole spawn list.
        auto refreshOne=[&](void* object){
            if (!object) return;
            BYTE type=255;
            if (!ReadValue(static_cast<const BYTE*>(object)+kCharacterTypeOffset,type) || type>1) return;
            if (g_originalTint) { if (void* d = NameplateDisplay()) g_originalTint(d,nullptr,object); }
            ApplyNpcConColor(object);
            if (g_originalState) InvokeNameState(object,true);
        };
        if (targetChanged && target) {
            // Only the current target is refreshed here: it is live by
            // definition. The previous target may already be despawned, so
            // it is left to the live-list sweep below (spawn==oldTarget),
            // which repaints it within one sweep interval.
            refreshOne(target);
        }
        if (changed || checkPets) {
            // Only invoke native code on objects still in the live Entity list
            // (Zeal: head *(Entity**)0x7F9498, Next +0x7C, magic 0x03).
            void* spawn=nullptr;
            if (const auto entListVar=ResolvePreferredVA(g_module,0x7f9498,sizeof(void*)))
                ReadValue(reinterpret_cast<const void*>(entListVar),spawn);
            static thread_local std::unordered_set<void*> seen;
            seen.clear();
            while (spawn && seen.size()<4096 &&
                   IsReadableRange(spawn,addresses::PlayerClientReferenceSize)) {
                if (!seen.insert(spawn).second) break;
                // The full object range was just validated above, so the
                // fields below can be copied directly instead of paying a
                // VirtualQuery per field via ReadValue.
                const auto* bytes=static_cast<const BYTE*>(spawn);
                if (bytes[0]!=0x03) break; // Entity StructType magic (Zeal check)
                void* next=nullptr;
                std::memcpy(&next,bytes+0x7c,sizeof(next)); // Entity.Next
                BYTE type=255; std::memcpy(&type,bytes+kCharacterTypeOffset,sizeof(type));
                std::uint16_t id16=0,owner16=0;
                std::memcpy(&id16,bytes+0x94,sizeof(id16));   // SpawnId (WORD)
                std::memcpy(&owner16,bytes+0x96,sizeof(owner16)); // PetOwnerSpawnId
                const std::uint32_t owner=owner16;
                const std::pair<std::uint32_t,std::uint32_t> identity{id16,owner16};
                const auto old=owners.find(spawn);
                const bool ownerChanged=type==kNpcType &&
                    ((owner && (old==owners.end() || old->second!=identity)) ||
                     (!owner && old!=owners.end() && old->second.second));
                if (type==kNpcType) owners[spawn]=identity;
                const bool wantPlayer = type==0 &&
                    (playerStatusColors.load() || playerClassColors.load()) &&
                    (changed || spawn==target || spawn==oldTarget);
                if ((type==kNpcType && (changed || ownerChanged || spawn==target || spawn==oldTarget)) || wantPlayer) {
                    if (g_originalTint) { if (void* d = NameplateDisplay()) g_originalTint(d,nullptr,spawn); }
                    ApplyNpcConColor(spawn);
                    if ((spawn==target || spawn==oldTarget || ownerChanged || (changed && owner)) && g_originalState)
                        InvokeNameState(spawn,true);
                }
                spawn=next;
            }
            std::erase_if(owners,[&](const auto& pair){
                return !seen.contains(pair.first);});
            // Completion-based throttle: an overrunning sweep waits a full
            // interval after finishing instead of re-running next frame.
            petTick=GetTickCount64();
        }
        oldTarget=target; oldAttack=attacking; oldBracketAttack=bracketAttack;
        // Attack-flash tint only changes at the flash rate (<=16/sec);
        // reapplying it at most every 30ms avoids ~15 validated reads
        // every single frame while attacking.
        if (target && (attacking||targetBlink.load()) && now-lastAttackApply>=30) { // blink fade needs periodic reapply
            ApplyNpcConColor(target);
            lastAttackApply=now;
        }
    }

    std::uint32_t GetNameplateTagColor(void* spawn)
    {
        const ClientState* state = GetClientState();
        BYTE npcLevel = 0, playerLevel = 0;
        NameplateBGR color = ConColorAt(0);
        BYTE characterType = 0;
        const bool typeKnown = spawn &&
            ReadValue(static_cast<const BYTE*>(spawn) + kCharacterTypeOffset, characterType);
        const bool isPlayer = typeKnown && characterType == 0;
        if (state && spawn == state->GetTarget() && pinkTarget) color = TargetTint(spawn);
        else if (isPlayer && state && state->GetLocalPlayer() &&
            (playerStatusColors.load() || playerClassColors.load()))
        {
            // Player tags follow the same status/class priority as the
            // nameplate tint; NPC tags below always keep con colors.
            const auto status = ReadPlayerStatus(
                static_cast<const BYTE*>(spawn),
                reinterpret_cast<const BYTE*>(state->GetLocalPlayer()));
            const std::uint32_t argb = hud::PlayerNameplateColor(
                status, playerStatusColors.load(), playerClassColors.load(),
                SnapshotPalettes());
            if (argb) color = BgrFromArgb(argb);
            else if (conColors &&
                ReadValue(static_cast<const BYTE*>(spawn) + kLevelOffset, npcLevel) &&
                ReadValue(reinterpret_cast<const BYTE*>(state->GetLocalPlayer()) + kLevelOffset, playerLevel) &&
                npcLevel && playerLevel)
                color = GetNpcConColor(playerLevel, npcLevel);
        }
        else if (conColors && state && spawn &&
            ReadValue(static_cast<const BYTE*>(spawn) + kLevelOffset, npcLevel) &&
            state->GetLocalPlayer() &&
            ReadValue(reinterpret_cast<const BYTE*>(state->GetLocalPlayer()) + kLevelOffset, playerLevel) &&
            npcLevel && playerLevel)
            color = GetNpcConColor(playerLevel, npcLevel);
        return 0xff000000u | (std::uint32_t(color.red) << 16) |
            (std::uint32_t(color.green) << 8) | color.blue;
    }

    bool InstallNameplateHooks(
        HMODULE module,
        const ValidatedClient& validation)
    {


        if (InterlockedCompareExchange(&g_installed, 0, 0) != 0)
            return true;

        if (!module || !validation.IsValidFor(module))
            return false;

        g_module = module;
        g_validation = validation;

        void* state = nullptr;
        void* tint = nullptr;

        // Quarm: SetNameSpriteState 0x4B0BD9 (9-byte prologue) and
        // SetNameSpriteTint 0x4B114D (5-byte prologue). Expected bytes are
        // read at install time (the eqw wrapper may already detour them;
        // the trampoline relocates an E9 if present).
        auto runtimeBytes = [&](std::uintptr_t va, std::size_t n, BYTE* out) {
            const auto addr = ResolvePreferredVA(module, va, n);
            return addr && ReadProcessMemory(GetCurrentProcess(),
                reinterpret_cast<void*>(addr), out, n, nullptr) == TRUE;
        };
        BYTE stateBytes[9]{};
        if (!runtimeBytes(SetNameSpriteStateVA, sizeof(stateBytes), stateBytes)) return false;
        if (!InstallDetour(
            module, validation,
            SetNameSpriteStateVA,
            stateBytes, sizeof(stateBytes),
            reinterpret_cast<const void*>(&SetNameSpriteStateHook),
            &state))
            return false;
        g_originalState = reinterpret_cast<SetNameSpriteStateFn>(state);

        BYTE tintBytes[5]{};
        if (!runtimeBytes(SetNameSpriteTintVA, sizeof(tintBytes), tintBytes)) return false;
        if (!InstallDetour(
            module, validation,
            SetNameSpriteTintVA,
            tintBytes, sizeof(tintBytes),
            reinterpret_cast<const void*>(&SetNameSpriteTintHook),
            &tint))
            return false;
        g_originalTint = reinterpret_cast<SetNameSpriteTintFn>(tint);
        // ChangeBoneStringSprite/AutoAttack setter hooks are RoF2-only
        // (stage 5 remainder); their globals stay null and callers guard.

        InterlockedExchange(&g_installed, 1);
        return true;
    }
}
