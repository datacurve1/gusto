#include "gusto/client/rof2/interpret_cmd_hook.hpp"
#include "gusto/client/rof2/pvp_guard.hpp"

#include "gusto/client/rof2/globals.hpp"
#include "gusto/client/rof2/hud_model.hpp"
#include "gusto/client/rof2/tag_hooks.hpp"
#include "gusto/client/rof2/hud_overlay.hpp"
#include "gusto/client/rof2/hook_utils.hpp"
#include <cmath>
#include <string>
#include <windows.h>
#include <tlhelp32.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <filesystem>
#include <fstream>
#include <algorithm>

extern "C" const char* GustoVersion();

namespace gusto::client::rof2
{
    namespace
    {
        constexpr std::uintptr_t InterpretCmdVA = 0x0051FCE0;
        constexpr std::uintptr_t DspChatVA = 0x0051F1A0;
        constexpr int UserColorDefault = 273;
        constexpr std::size_t PatchLength = 7;

        constexpr std::uintptr_t ExceptionHandlerVA = 0x0097852C;
        constexpr BYTE ExpectedBytes[PatchLength] =
        {
            0x6A, 0xFF, 0x68, 0x2C, 0x85, 0x97, 0x00
        };

        using InterpretCmdFunction =
            void (__thiscall *)(void*, void*, const char*);

        using DspChatFunction =
            void (__thiscall *)(void*, const char*, int, bool); // Quarm dsp_chat (no percent)

        InterpretCmdFunction g_original = nullptr;
        DspChatFunction g_dspChat = nullptr;
        HMODULE g_module = nullptr;
        ValidatedClient g_validation;
        void* g_lastSelf = nullptr;
        void* g_lastWho = nullptr;
        void* g_trampoline = nullptr;
        volatile LONG g_installed = 0;
        struct ThreadHandle
        {
            HANDLE handle = nullptr;
            DWORD id = 0;
            bool suspended = false;
        };

        bool IsExecutableSection(HMODULE module, std::uintptr_t address)
        {
            const auto base = reinterpret_cast<std::uintptr_t>(module);
            const auto rva = address - base;

            const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
            const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(
                base + static_cast<std::uintptr_t>(dos->e_lfanew));

            const auto* section = IMAGE_FIRST_SECTION(nt);

            for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
            {
                const auto begin =
                    static_cast<std::uintptr_t>(section[i].VirtualAddress);

                const auto size = static_cast<std::uintptr_t>(
                    (std::max)(section[i].Misc.VirtualSize,
                               section[i].SizeOfRawData));

                if (rva >= begin && rva - begin < size)
                    return (section[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) != 0;
            }

            return false;
        }

        bool IsExecutableMemory(const void* address, std::size_t length)
        {
            MEMORY_BASIC_INFORMATION info{};

            if (!VirtualQuery(address, &info, sizeof(info)) ||
                info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
                return false;

            const DWORD protection = info.Protect & 0xFF;

            if (protection != PAGE_EXECUTE &&
                protection != PAGE_EXECUTE_READ &&
                protection != PAGE_EXECUTE_READWRITE &&
                protection != PAGE_EXECUTE_WRITECOPY)
                return false;

            const auto start = reinterpret_cast<std::uintptr_t>(address);
            const auto regionStart =
                reinterpret_cast<std::uintptr_t>(info.BaseAddress);
            const auto regionEnd = regionStart + info.RegionSize;

            return start >= regionStart &&
                   start <= regionEnd &&
                   length <= regionEnd - start;
        }

        bool SnapshotContainsOnlyKnownThreads(
            DWORD processId,
            const std::vector<ThreadHandle>& threads)
        {
            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);

            if (snapshot == INVALID_HANDLE_VALUE)
                return false;

            THREADENTRY32 entry{};
            entry.dwSize = sizeof(entry);

            bool valid = true;

            if (Thread32First(snapshot, &entry))
            {
                do
                {
                    if (entry.th32OwnerProcessID != processId ||
                        entry.th32ThreadID == GetCurrentThreadId())
                        continue;

                    const bool known = std::any_of(
                        threads.begin(), threads.end(),
                        [&](const ThreadHandle& thread)
                        {
                            return thread.id == entry.th32ThreadID;
                        });

                    if (!known)
                    {
                        valid = false;
                        break;
                    }
                }
                while (Thread32Next(snapshot, &entry));
            }
            else
            {
                valid = false;
            }

            CloseHandle(snapshot);
            return valid;
        }

        void ResumeThreads(std::vector<ThreadHandle>& threads)
        {
            for (auto it = threads.rbegin(); it != threads.rend(); ++it)
            {
                if (it->suspended)
                    ResumeThread(it->handle);

                if (it->handle)
                    CloseHandle(it->handle);
            }

            threads.clear();
        }

        bool SuspendAndCheckThreads(
            std::uintptr_t target,
            std::vector<ThreadHandle>& threads)
        {
            const DWORD processId = GetCurrentProcessId();
            const DWORD currentThread = GetCurrentThreadId();

            HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);

            if (snapshot == INVALID_HANDLE_VALUE)
                return false;

            THREADENTRY32 entry{};
            entry.dwSize = sizeof(entry);

            bool enumerated = Thread32First(snapshot, &entry) != FALSE;

            if (enumerated)
            {
                do
                {
                    if (entry.th32OwnerProcessID != processId ||
                        entry.th32ThreadID == currentThread)
                        continue;

                    HANDLE thread = OpenThread(
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT |
                        THREAD_QUERY_INFORMATION,
                        FALSE,
                        entry.th32ThreadID);

                    if (!thread)
                    {
                        enumerated = false;
                        break;
                    }

                    threads.push_back({thread, entry.th32ThreadID, false});
                }
                while (Thread32Next(snapshot, &entry));
            }

            CloseHandle(snapshot);

            if (!enumerated)
                return false;

            for (auto& thread : threads)
            {
                if (SuspendThread(thread.handle) == static_cast<DWORD>(-1))
                    return false;

                thread.suspended = true;
            }

            // Every thread in the first snapshot is now stopped. Check that
            // none created another process thread while the others were
            // being suspended.
            if (!SnapshotContainsOnlyKnownThreads(processId, threads))
                return false;

            for (const auto& thread : threads)
            {
                CONTEXT context{};
                context.ContextFlags = CONTEXT_CONTROL;

                if (!GetThreadContext(thread.handle, &context))
                    return false;

                const auto ip = static_cast<std::uintptr_t>(context.Eip);

                if (ip >= target && ip < target + PatchLength)
                    return false;
            }

            return true;
        }

        bool CopyCommandText(
            const char* source,
            char* destination,
            std::size_t capacity,
            std::size_t& copied)
        {
            copied = 0;

            if (!source || capacity < 2)
                return false;

            while (copied < capacity - 1)
            {
                MEMORY_BASIC_INFORMATION info{};

                const auto* current = source + copied;

                if (!VirtualQuery(current, &info, sizeof(info)) ||
                    info.State != MEM_COMMIT ||
                    (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
                    return false;

                const DWORD protection = info.Protect & 0xFF;

                if (protection != PAGE_READONLY &&
                    protection != PAGE_READWRITE &&
                    protection != PAGE_WRITECOPY &&
                    protection != PAGE_EXECUTE_READ &&
                    protection != PAGE_EXECUTE_READWRITE &&
                    protection != PAGE_EXECUTE_WRITECOPY)
                    return false;

                const auto regionEnd =
                    reinterpret_cast<std::uintptr_t>(info.BaseAddress) +
                    info.RegionSize;

                const auto currentAddress =
                    reinterpret_cast<std::uintptr_t>(current);

                if (regionEnd <= currentAddress)
                    return false;

                const std::size_t available = (std::min)(
                    capacity - 1 - copied,
                    static_cast<std::size_t>(regionEnd - currentAddress));

                const void* terminator = std::memchr(current, '\0', available);
                const std::size_t count = terminator
                    ? static_cast<const char*>(terminator) - current
                    : available;

                std::memcpy(destination + copied, current, count);
                copied += count;

                if (terminator)
                {
                    destination[copied] = '\0';
                    return true;
                }
            }

            destination[copied] = '\0';
            return false; // A truncated command must not be interpreted as a different command.
        }



        bool ReadMercMemory(
            std::uintptr_t address, void* output, std::size_t length)
        {
            if (!address || !output || !length)
                return false;

            MEMORY_BASIC_INFORMATION info{};
            if (!VirtualQuery(reinterpret_cast<const void*>(address),
                              &info, sizeof(info)) ||
                info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
                return false;

            const DWORD protection = info.Protect & 0xFF;
            if (protection != PAGE_READONLY &&
                protection != PAGE_READWRITE &&
                protection != PAGE_WRITECOPY &&
                protection != PAGE_EXECUTE_READ &&
                protection != PAGE_EXECUTE_READWRITE &&
                protection != PAGE_EXECUTE_WRITECOPY)
                return false;

            const auto begin =
                reinterpret_cast<std::uintptr_t>(info.BaseAddress);
            if (address < begin ||
                address - begin >= info.RegionSize ||
                length > info.RegionSize - (address - begin))
                return false;

            std::memcpy(output,
                        reinterpret_cast<const void*>(address), length);
            return true;
        }

        std::string GetMercenaryDiagnostic()
        {
            constexpr std::uintptr_t ManagerGlobal = 0x00E63E90;

            std::uint32_t manager = 0;
            if (!ReadMercMemory(ManagerGlobal, &manager, sizeof(manager)))
                return "GUSTO mercs: manager global unreadable";

            if (!manager)
                return "GUSTO mercs: manager not initialized";

            std::uint32_t count = 0;
            std::uint32_t roster = 0;
            std::uint32_t maximum = 0;

            if (!ReadMercMemory(
                    static_cast<std::uintptr_t>(manager) + 0x1E8,
                    &count, sizeof(count)) ||
                !ReadMercMemory(
                    static_cast<std::uintptr_t>(manager) + 0x1EC,
                    &roster, sizeof(roster)) ||
                !ReadMercMemory(
                    static_cast<std::uintptr_t>(manager) + 0x1F8,
                    &maximum, sizeof(maximum)))
                return "GUSTO mercs: manager fields unreadable";

            char message[192]{};
            std::snprintf(
                message, sizeof(message),
                "GUSTO mercs: count=%u max=%u roster=0x%08X",
                static_cast<unsigned>(count),
                static_cast<unsigned>(maximum),
                static_cast<unsigned>(roster));

            return message;
        }

        template <class T> bool ReadFieldAt(void* object, std::size_t offset, T& out)
        {
            if (!object) return false;
            SIZE_T got = 0;
            auto* address = static_cast<BYTE*>(object) + offset;
            return ReadProcessMemory(GetCurrentProcess(), address, &out,
                                     sizeof(out), &got) &&
                   got == sizeof(out);
        }

        int SpawnPercent(void* spawn)
        {
            int current = 0, maximum = 0;
            if (!ReadFieldAt(spawn, 0x2e4, current) ||
                !ReadFieldAt(spawn, 0x2dc, maximum))
                return -1;
            const float ratio = hud::ResourceRatio(current, maximum);
            return ratio >= 0 ? int(ratio * 100.0f + .5f) : -1;
        }

        std::string SpawnNameAt(void* spawn, std::size_t offset)
        {
            char buffer[64]{};
            if (!ReadFieldAt(spawn, offset, buffer)) return {};
            buffer[sizeof(buffer) - 1] = '\0';
            return buffer;
        }

        // Zeal % replacements, resolved against the live client at send time.
        hud::ChatPercentValues CurrentChatPercents()
        {
            hud::ChatPercentValues values;
            if (!g_module || !g_validation.IsValidFor(g_module)) return values;
            void* local = ResolvePointer(g_module, g_validation,
                                         addresses::LocalPlayer,
                                         addresses::PlayerClientReferenceSize);
            void* target = ResolvePointer(g_module, g_validation,
                                          addresses::Target,
                                          addresses::PlayerClientReferenceSize);
            values.hpPct = SpawnPercent(local);
            int mana = 0, maxMana = 0, endurance = 0, maxEndurance = 0;
            ReadHudLocalResources(mana, maxMana, endurance, maxEndurance);
            if (maxMana > 0)
                values.manaPct = int(float(mana) * 100.0f / float(maxMana) + .5f);
            values.targetHpPct = SpawnPercent(target);
            values.targetName = SpawnNameAt(target, 0xe4);
            if (values.targetName.empty())
                values.targetName = SpawnNameAt(target, 0xa4);
            float x = 0, y = 0, z = 0;
            if (ReadFieldAt(local, 0x64, y) && ReadFieldAt(local, 0x68, x) &&
                ReadFieldAt(local, 0x6c, z) && std::isfinite(x) &&
                std::isfinite(y) && std::isfinite(z))
            {
                char buffer[96]{};
                std::snprintf(buffer, sizeof(buffer), "%.2f, %.2f, %.2f",
                              double(y), double(x), double(z));
                values.loc = buffer;
            }
            return values;
        }

        void __fastcall InterpretCmdHook(
            void* self,
            void*,
            void* who,
            const char* text)
        {
            g_lastSelf = self;
            g_lastWho = who;

            char safeText[1024]{};
            std::size_t copied = 0;
            if (!CopyCommandText(text, safeText, sizeof(safeText), copied)) {
                if (g_original) g_original(self, who, text);
                return;
            }
            text = safeText;
            if (RejectPvpOffCommand(self, text)) return;
            TickTags();
            std::string hudReply;
            if (HandleHudCommand(text, hudReply)) {
                if (!hudReply.empty() && g_dspChat) g_dspChat(self, hudReply.c_str(), UserColorDefault, true);
                return;
            }
            if (_strnicmp(text, "/tag", 4) == 0 &&
                (text[4] == '\0' || text[4] == ' ' || text[4] == '\t')) {
                struct Context { void* self; void* who; } context{self, who};
                std::string reply;
                HandleTagCommand(text + 4, &context, [](void* raw, const char* command) {
                    const auto& ctx = *static_cast<Context*>(raw);
                    if (g_original) g_original(ctx.self, ctx.who, command);
                }, reply);
                if (!reply.empty() && g_dspChat) g_dspChat(self, reply.c_str(), UserColorDefault, true);
                return;
            }

            if (text &&
                _strnicmp(text, "/ct", 3) == 0 && // Crosstalk send; /xt is a native command
                (text[3] == '\0' || text[3] == ' ' || text[3] == '\t'))
            {
                std::string reply;
                HandleCrosstalkCommand(text, reply);
                if (!reply.empty() && g_dspChat) g_dspChat(self, reply.c_str(), UserColorDefault, true);
                return;
            }

            if (text &&
                _strnicmp(text, "/gusto", 6) == 0 &&
                (text[6] == '\0' || text[6] == ' ' || text[6] == '\t'))
            {
                const char* command = text + 6;

                while (*command == ' ' || *command == '\t')
                    ++command;

                const auto dspChat = g_dspChat;

                if (dspChat)
                {
                    if (_stricmp(command, "version") == 0)
                    {
                        dspChat(self, GustoVersion(), UserColorDefault, true);
                    }
                    else if (_stricmp(command, "mercs") == 0)
                    {
                        const auto reply = GetMercenaryDiagnostic();
                        dspChat(self, reply.c_str(), UserColorDefault, true);
                    }
                    else
                    {
                        dspChat(self, "Usage: /gusto version | mercs", UserColorDefault, true);
                    }

                    return;
                }
            }

            {
                // Remember who we tell so chat tab-completion can cycle them.
                std::string_view view(text);
                const auto sp1 = view.find_first_of(" \t");
                if (sp1 != std::string_view::npos) {
                    std::string cmd(view.substr(0, sp1));
                    for (auto& c : cmd)
                        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
                    if (cmd == "/tell" || cmd == "/t") {
                        const auto nameBegin = view.find_first_not_of(" \t", sp1);
                        if (nameBegin != std::string_view::npos) {
                            const auto nameEnd = view.find_first_of(" \t", nameBegin);
                            const auto name = view.substr(
                                nameBegin, nameEnd == std::string_view::npos
                                               ? std::string_view::npos
                                               : nameEnd - nameBegin);
                            if (!name.empty() && name.size() <= 63)
                                RecordOutgoingTell(std::string(name));
                        }
                    }
                }
            }

            std::string expanded;
            const char* dispatchText = text;
            if (std::strchr(text, '%') && hud::IsChatTextForPercents(text))
            {
                expanded = hud::ExpandChatPercents(text, CurrentChatPercents());
                if (expanded != text) dispatchText = expanded.c_str();
            }

            const auto original = g_original;

            if (original)
                original(self, who, dispatchText);
        }

        bool WriteRelativeJump(
            BYTE* destination,
            const void* instructionAddress,
            const void* target)
        {
            destination[0] = 0xE9;

            const auto nextInstruction =
                reinterpret_cast<std::uintptr_t>(instructionAddress) + 5;

            const auto targetAddress =
                reinterpret_cast<std::uintptr_t>(target);

            const std::uint32_t displacement =
                static_cast<std::uint32_t>(targetAddress - nextInstruction);

            std::memcpy(destination + 1, &displacement, sizeof(displacement));
            return true;
        }
    }

    bool InstallInterpretCmdHook(
        HMODULE module,
        const ValidatedClient& validation)
    {
        // Quarm: standard detour at fn_interpretcmd 0x54572F (Zeal's
        // InterpretCommand). Prologue from the TAKP exe:
        // push ebp; mov ebp,esp; sub esp,0x614 (9 whole bytes).
        if (InterlockedCompareExchange(&g_installed, 0, 0) != 0)
            return true;
        if (!validation.IsValidFor(module))
            return false;
        g_module = module;
        g_validation = validation;
        const auto dspChatAddress = ResolvePreferredVA(module, 0x537f99, 1);
        if (!dspChatAddress ||
            !IsExecutableMemory(reinterpret_cast<const void*>(dspChatAddress), 1) ||
            !IsExecutableSection(module, dspChatAddress))
            return false;
        g_dspChat = reinterpret_cast<DspChatFunction>(dspChatAddress);
        // The eqw wrapper already detours this entry (E9 + padding in
        // memory): read the actual first 5 bytes and chain through them
        // (CopyEntryInstructions relocates the E9 jmp in the trampoline).
        BYTE expected[5]{};
        if (const auto addr = ResolvePreferredVA(module, 0x54572f, sizeof(expected))) {
            if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(addr), expected, sizeof(expected), nullptr))
                return false;
        } else return false;
        const bool detourOk = InstallDetour(module, validation, 0x54572f, expected, sizeof(expected),
                           reinterpret_cast<void*>(&InterpretCmdHook),
                           reinterpret_cast<void**>(&g_original));
        { // temporary install diagnostic
            BYTE actual[9]{};
            if (const auto addr = ResolvePreferredVA(module, 0x54572f, sizeof(actual)))
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(addr), actual, sizeof(actual), nullptr);
            wchar_t buf[32768]{};
            if (GetModuleFileNameW(module, buf, 32768)) {
                std::ofstream out(std::filesystem::path(buf).parent_path() / L"gusto-quarm-debug.log", std::ios::app);
                if (out) out << "interpret detour=" << (detourOk?1:0) << " bytes=";
                if (out) for (BYTE b : actual) out << " " << std::hex << int(b) << std::dec;
                if (out) out << "\n";
            }
        }
        if (!detourOk)
            return false;
        InterlockedExchange(&g_installed, 1);
        return true;
    }

    bool SubmitHudCommand(const char* command)
    {
        if (!command) return false;
        if (g_original && g_lastSelf) {
            g_original(g_lastSelf, g_lastWho, command);
            return true;
        }
        // Before the first hooked command (fresh login) g_lastSelf is null:
        // fall back to the resolved interpret entry with the EQ global as
        // self and the local player as who (same call shape as tag_hooks
        // NativeCommand) instead of silently dropping the post.
        const auto address = ResolvePreferredVA(g_module, 0x54572f, 1);
        auto resolveGlobal = [](const addresses::Global& global, std::size_t size) {
            return global.storage == addresses::Storage::DirectObject
                ? ResolveObject(g_module, g_validation, global, size)
                : ResolvePointer(g_module, g_validation, global, size);
        };
        auto* player = resolveGlobal(addresses::LocalPlayer, addresses::PlayerClientReferenceSize);
        void* game = nullptr; // GameClass* var at 0x809478 (InterpretCmd self)
        if (const auto gameVar = ResolvePreferredVA(g_module, 0x809478, sizeof(void*)))
            std::memcpy(&game, reinterpret_cast<void*>(gameVar), sizeof(void*));
        if (!address || !player || !game) return false;
        reinterpret_cast<InterpretCmdFunction>(address)(game, player, command);
        return true;
    }
}
