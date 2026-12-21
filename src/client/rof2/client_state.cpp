#include "gusto/client/rof2/client_state.hpp"

#include "gusto/client/rof2/addresses.hpp"
#include "gusto/client/rof2/globals.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <limits>

namespace gusto::client::rof2
{
    namespace
    {
        bool IsReadableRange(const void* address, std::size_t length)
        {
            if (!address || length == 0)
                return false;

            const auto start =
                reinterpret_cast<std::uintptr_t>(address);

            if (length >
                std::numeric_limits<std::uintptr_t>::max() - start)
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

                const auto regionEnd = regionBase + static_cast<std::uintptr_t>(info.RegionSize);

                if (regionEnd <= current)
                    return false;

                current = (std::min)(regionEnd, end);
            }

            return true;
        }

        template <typename T>
        bool ReadField(
            const void* object,
            std::size_t offset,
            T& value)
        {
            if (!object)
                return false;

            const auto base =
                reinterpret_cast<std::uintptr_t>(object);

            if (offset >
                std::numeric_limits<std::uintptr_t>::max() - base)
                return false;

            const auto address = base + offset;
            const auto* source =
                reinterpret_cast<const void*>(address);

            if (!IsReadableRange(source, sizeof(T)))
                return false;

            std::memcpy(&value, source, sizeof(T));
            return true;
        }

        template <std::size_t N>
        bool ReadStringField(
            const void* object,
            std::size_t offset,
            char (&destination)[N])
        {
            destination[0] = '\0';

            if (!object || N == 0)
                return false;

            const auto base =
                reinterpret_cast<std::uintptr_t>(object);

            if (offset >
                std::numeric_limits<std::uintptr_t>::max() - base)
                return false;

            const auto address = base + offset;

            // Copy in whole VM-region chunks: one VirtualQuery per region
            // instead of one per character.
            for (std::size_t i = 0; i < N;)
            {
                if (i >
                    std::numeric_limits<std::uintptr_t>::max() - address)
                    return false;

                const auto* source =
                    reinterpret_cast<const void*>(address + i);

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

                const auto regionBase =
                    reinterpret_cast<std::uintptr_t>(info.BaseAddress);

                if (info.RegionSize >
                    std::numeric_limits<std::uintptr_t>::max() - regionBase)
                    return false;

                const auto regionEnd =
                    regionBase + static_cast<std::uintptr_t>(info.RegionSize);

                if (regionEnd <= address + i)
                    return false;

                const std::size_t chunk = static_cast<std::size_t>(
                    (std::min)(regionEnd, address + N) - (address + i));

                if (!chunk)
                    return false;

                std::memcpy(destination + i, source, chunk);

                for (std::size_t j = 0; j < chunk; ++j)
                {
                    if (destination[i + j] == '\0')
                        return true;
                }

                i += chunk;
            }

            destination[0] = '\0';
            return false;
        }

        bool ReadFiniteFloat(
            const void* object,
            std::size_t offset,
            float& value)
        {
            float candidate = 0.0f;

            if (!ReadField(object, offset, candidate) ||
                !std::isfinite(candidate))
                return false;

            value = candidate;
            return true;
        }
    }

    ClientState::ClientState(
        HMODULE module,
        const ValidatedClient& validation)
        : m_module(module),
          m_validation(validation)
    {
    }

    bool ClientState::IsValid() const
    {
        return m_validation.IsValidFor(m_module);
    }

    EverQuestInfo* ClientState::GetEverQuestInfo() const
    {
        return static_cast<EverQuestInfo*>(
            ResolveObject(
                m_module, m_validation,
                addresses::EverQuestInfo,
                addresses::EverQuestInfoReferenceSize));
    }

    ZoneInfo* ClientState::GetZoneInfo() const
    {
        return static_cast<ZoneInfo*>(
            ResolveObject(
                m_module, m_validation,
                addresses::ZoneInfo,
                addresses::ZoneInfoReferenceSize));
    }

    Display* ClientState::GetDisplay() const
    {
        return static_cast<Display*>(
            ResolvePointer(
                m_module, m_validation,
                addresses::Display,
                addresses::DisplayReferenceSize));
    }

    PlayerClient* ClientState::GetLocalPlayer() const
    {
        // Same one-frame cache as GetTarget: the local player pointer
        // only changes on zone/character transitions.
        static PlayerClient* cached=nullptr;
        static ULONGLONG cachedAt=0;
        static bool hasCache=false;
        const auto now=GetTickCount64();
        if(hasCache&&now-cachedAt<16)return cached;
        cached=static_cast<PlayerClient*>(
            ResolvePointer(
                m_module, m_validation,
                addresses::LocalPlayer,
                addresses::PlayerClientReferenceSize));
        cachedAt=now;
        hasCache=true;
        return cached;
    }

    PlayerClient* ClientState::GetControlledPlayer() const
    {
        return static_cast<PlayerClient*>(
            ResolvePointer(
                m_module, m_validation,
                addresses::ControlledPlayer,
                addresses::PlayerClientReferenceSize));
    }

    PlayerClient* ClientState::GetTarget() const
    {
        // Called per nameplate tint (hundreds/sec while turning), so
        // cache the validated resolution for one frame (16ms); target
        // changes are user actions and a frame of staleness is invisible.
        static PlayerClient* cached=nullptr;
        static ULONGLONG cachedAt=0;
        static bool hasCache=false;
        const auto now=GetTickCount64();
        if(hasCache&&now-cachedAt<16)return cached;
        cached=static_cast<PlayerClient*>(
            ResolvePointer(
                m_module, m_validation,
                addresses::Target,
                addresses::PlayerClientReferenceSize));
        cachedAt=now;
        hasCache=true;
        return cached;
    }

    PlayerClient* ClientState::GetTradeTarget() const
    {
        return static_cast<PlayerClient*>(
            ResolvePointer(
                m_module, m_validation,
                addresses::TradeTarget,
                addresses::PlayerClientReferenceSize));
    }

    bool ClientState::GetPlayerSnapshot(
        PlayerSnapshot& snapshot) const
    {
        snapshot = {};

        if (!IsValid())
            return false;

        const auto* player = GetLocalPlayer();

        if (!player)
            return false;

        snapshot.available = true;

        // Quarm Entity layout (Zeal game_structures.h): Name+0x01,
        // LastName+0x12C, Level+0xAD, Position Vec3+0x48, Heading+0x54.
        snapshot.nameValid =
            ReadStringField(player, 0x01, snapshot.name);

        {
            char lastName[32]{};
            if (ReadStringField(player, 0x12C, lastName) && lastName[0]) {
                // Displayed name = first name + surname (composed here;
                // the Entity has no single displayed-name field).
                std::snprintf(snapshot.displayedName, sizeof(snapshot.displayedName),
                              "%s %s", snapshot.name, lastName);
                snapshot.displayedNameValid = true;
            } else {
                std::memcpy(snapshot.displayedName, snapshot.name, sizeof(snapshot.name));
                snapshot.displayedNameValid = snapshot.nameValid;
            }
        }

        snapshot.levelValid =
            ReadField(player, 0xAD, snapshot.level);

        // Quarm Entity Position is stored Y,X,Z in memory (Zeal:
        // "Position is y,x,z"). Gusto's snapshot convention is X,Y, so
        // Y reads the first float (+0x48) and X the second (+0x4C). With
        // that labeling, the minimap's (-x,-y) map conversion matches
        // Zeal's (-Position.y,-Position.x) transform.
        const bool yValid =
            ReadFiniteFloat(player, 0x048, snapshot.y);

        const bool xValid =
            ReadFiniteFloat(player, 0x04C, snapshot.x);

        const bool zValid =
            ReadFiniteFloat(player, 0x050, snapshot.z);

        snapshot.positionValid = yValid && xValid && zValid;

        {
            float heading = 0.f;
            snapshot.headingValid = ReadFiniteFloat(player, 0x054, heading);
            // Zeal treats Entity Heading as already 0..512 per turn
            // (direction = heading * pi / 256), which is also Gusto's
            // convention for arrows and the rotating minimap.
            if (snapshot.headingValid)
            {
                heading = std::fmod(heading, 512.f);
                if (heading < 0.f) heading += 512.f;
            }
            snapshot.heading = heading;
        }

        return true;
    }

    bool ClientState::GetZoneSnapshot(
        ZoneSnapshot& snapshot) const
    {
        snapshot = {};

        if (!IsValid())
            return false;

        const auto* zone = GetZoneInfo();

        if (!zone)
            return false;

        snapshot.available = true;

        snapshot.characterNameValid =
            ReadStringField(zone, 0x000, snapshot.characterName);

        snapshot.shortNameValid =
            ReadStringField(zone, 0x040, snapshot.shortName);

        snapshot.longNameValid =
            ReadStringField(zone, 0x060, snapshot.longName);

        // GAMEZONEINFO has no zone id; the self Entity carries ZoneId (+0x44).
        if (const auto* self = GetLocalPlayer())
            snapshot.zoneIdValid = ReadField(self, 0x044, snapshot.zoneId);

        return true;
    }
}
