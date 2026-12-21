// src/client/rof2/hook_utils.cpp
//
// Generic detour installer. The checks and thread-suspension logic are the
// ones from interpret_cmd_hook.cpp, with the patch length made a parameter.
// (A later cleanup can make interpret_cmd_hook.cpp use this too.)

#include "gusto/client/rof2/hook_utils.hpp"

#include <tlhelp32.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace gusto::client::rof2
{
    namespace
    {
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
            std::size_t length,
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

            if (!SnapshotContainsOnlyKnownThreads(processId, threads))
                return false;

            for (const auto& thread : threads)
            {
                CONTEXT context{};
                context.ContextFlags = CONTEXT_CONTROL;

                if (!GetThreadContext(thread.handle, &context))
                    return false;

                const auto ip = static_cast<std::uintptr_t>(context.Eip);

                if (ip >= target && ip < target + length)
                    return false;
            }

            return true;
        }

        void WriteRelativeJump(
            BYTE* destination,
            const void* instructionAddress,
            const void* target)
        {
            destination[0] = 0xE9;

            const auto nextInstruction =
                reinterpret_cast<std::uintptr_t>(instructionAddress) + 5;

            const std::uint32_t displacement = static_cast<std::uint32_t>(
                reinterpret_cast<std::uintptr_t>(target) - nextInstruction);

            std::memcpy(destination + 1, &displacement, sizeof(displacement));
        }
        bool CopyEntryInstructions(BYTE* trampoline,const BYTE* target,std::size_t length)
        {
            if(length==5 && target[0]==0xe9){
                std::int32_t displacement=0;std::memcpy(&displacement,target+1,4);
                auto destination=reinterpret_cast<std::uintptr_t>(target)+5+displacement;
                if(!IsExecutableMemory(reinterpret_cast<void*>(destination),1))return false;
                WriteRelativeJump(trampoline,trampoline,reinterpret_cast<void*>(destination));
            } else std::memcpy(trampoline,target,length);
            return true;
        }
    }

    bool InstallDetour(
        HMODULE module,
        const ValidatedClient& validation,
        std::uintptr_t preferredVa,
        const BYTE* expectedBytes,
        std::size_t length,
        const void* hook,
        void** trampolineOut)
    {
        if (preferredVa < PreferredImageBase) return false;
        return InstallModuleDetour(module, validation, module,
            preferredVa - PreferredImageBase, expectedBytes, length, hook, trampolineOut);
    }

    bool InstallModuleDetour(
        HMODULE clientModule,
        const ValidatedClient& validation,
        HMODULE module,
        std::uintptr_t rva,
        const BYTE* expectedBytes,
        std::size_t length,
        const void* hook,
        void** trampolineOut)
    {
        if (!expectedBytes || !hook || !trampolineOut || length < 5 || length > 16)
            return false;

        if (!validation.IsValidFor(clientModule) || !module ||
            rva > UINTPTR_MAX - PreferredImageBase)
            return false;

        const auto targetAddress = ResolvePreferredVA(module, PreferredImageBase + rva, length);

        if (!targetAddress ||
            !IsExecutableMemory(reinterpret_cast<const void*>(targetAddress), length) ||
            !IsExecutableSection(module, targetAddress))
            return false;

        auto* target = reinterpret_cast<BYTE*>(targetAddress);

        if (std::memcmp(target, expectedBytes, length) != 0)
            return false;

        // Build the trampoline before stopping threads or modifying the game.
        auto* trampoline = static_cast<BYTE*>(
            VirtualAlloc(nullptr, length + 5,
                         MEM_COMMIT | MEM_RESERVE,
                         PAGE_EXECUTE_READWRITE));

        if (!trampoline)
            return false;

        if(!CopyEntryInstructions(trampoline,target,length)){VirtualFree(trampoline,0,MEM_RELEASE);return false;}
        WriteRelativeJump(trampoline + length, trampoline + length, target + length);

        if (!FlushInstructionCache(GetCurrentProcess(), trampoline, length + 5))
        {
            VirtualFree(trampoline, 0, MEM_RELEASE);
            return false;
        }

        std::vector<ThreadHandle> threads;

        if (!SuspendAndCheckThreads(targetAddress, length, threads))
        {
            ResumeThreads(threads);
            VirtualFree(trampoline, 0, MEM_RELEASE);
            return false;
        }

        // Another hook may have changed the entry while threads were stopping.
        if (std::memcmp(target, expectedBytes, length) != 0)
        {
            ResumeThreads(threads);
            VirtualFree(trampoline, 0, MEM_RELEASE);
            return false;
        }

        DWORD oldProtection = 0;

        if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &oldProtection))
        {
            ResumeThreads(threads);
            VirtualFree(trampoline, 0, MEM_RELEASE);
            return false;
        }

        BYTE patch[16];
        std::memset(patch, 0x90, sizeof(patch));
        WriteRelativeJump(patch, target, hook);

        // Publish the trampoline before the jump goes live.
        *trampolineOut = trampoline;
        std::memcpy(target, patch, length);

        const BOOL flushed = FlushInstructionCache(GetCurrentProcess(), target, length);

        DWORD ignoredProtection = 0;
        const BOOL restored =
            VirtualProtect(target, length, oldProtection, &ignoredProtection);

        ResumeThreads(threads);





        return true;
    }
    bool ApplyCodePatches(HMODULE module, const ValidatedClient& validation,
        std::span<const CodePatch> patches,
        std::span<const CodeRange> guardedRanges,
        std::span<const std::uintptr_t> zeroGlobals)
    {
        if (!validation.IsValidFor(module) || patches.empty()) return false;
        struct Site { BYTE* address; DWORD protection = 0; };
        std::vector<Site> sites;
        std::vector<const std::uintptr_t*> globals;
        std::vector<CodeRange> ranges;
        sites.reserve(patches.size());
        for (const auto& patch : patches) {
            if (patch.expected.empty() || patch.expected.size() != patch.replacement.size()) return false;
            auto address = ResolvePreferredVA(module, patch.preferredVa, patch.expected.size());
            if (!address || !IsExecutableSection(module, address) ||
                !IsExecutableMemory(reinterpret_cast<void*>(address), patch.expected.size())) return false;
            for (std::size_t i = 0; i < sites.size(); ++i) {
                auto previous = reinterpret_cast<std::uintptr_t>(sites[i].address);
                if (address < previous + patches[i].expected.size() && previous < address + patch.expected.size()) return false;
            }
            sites.push_back({reinterpret_cast<BYTE*>(address)});
            ranges.push_back({address, address + patch.expected.size()});
        }
        for (auto range : guardedRanges) {
            if (range.end <= range.begin) return false;
            auto address = ResolvePreferredVA(module, range.begin, range.end - range.begin);
            if (!address) return false;
            ranges.push_back({address, address + range.end - range.begin});
        }
        for (auto va : zeroGlobals) {
            auto address = ResolvePreferredVA(module, va, sizeof(std::uintptr_t));
            if (!address) return false;
            globals.push_back(reinterpret_cast<const std::uintptr_t*>(address));
        }
        std::vector<ThreadHandle> threads;
        if (!SuspendAndCheckThreads(0, 0, threads)) { ResumeThreads(threads); return false; }
        bool valid = true;
        for (const auto& thread : threads) {
            CONTEXT context{};
            context.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(thread.handle, &context)) { valid = false; break; }
            for (auto range : ranges)
                if (context.Eip >= range.begin && context.Eip < range.end) valid = false;
        }
        for (auto global : globals) if (*global) valid = false;
        for (std::size_t i = 0; i < patches.size(); ++i)
            if (std::memcmp(sites[i].address, patches[i].expected.data(), patches[i].expected.size())) valid = false;
        std::size_t writable = 0;
        if (valid) {
            for (; writable < sites.size(); ++writable) {
                if (!VirtualProtect(sites[writable].address, patches[writable].expected.size(),
                    PAGE_EXECUTE_READWRITE, &sites[writable].protection)) break;
            }
            valid = writable == sites.size();
        }
        if (valid) {
            for (std::size_t i = 0; i < sites.size(); ++i)
                std::memcpy(sites[i].address, patches[i].replacement.data(), patches[i].replacement.size());
            if (!FlushInstructionCache(GetCurrentProcess(), nullptr, 0)) {
                for (std::size_t i = 0; i < sites.size(); ++i)
                    std::memcpy(sites[i].address, patches[i].expected.data(), patches[i].expected.size());
                FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
                valid = false;
            }
        }
        while (writable) {
            --writable;
            DWORD ignored = 0;
            VirtualProtect(sites[writable].address, patches[writable].expected.size(),
                sites[writable].protection, &ignored);
        }
        ResumeThreads(threads);
        return valid;
    }

    IDirect3DDevice8* g_dxDevice = nullptr; // latest device seen by the BeginScene hook (tag_hooks.cpp)

    namespace
    {
        IDirect3DDevice8* g_stateBlockDevice = nullptr;
        DWORD g_stateBlockToken = 0; // D3D8 state blocks are DWORD tokens, not objects
    }

    // (definition below; stale-guard compares against the latest device)

    void ReleaseCachedStateBlock()
    {
        // Never call into a superseded device object (freed at mode
        // change/recration): just forget the token then.
        if (g_stateBlockToken && g_stateBlockDevice && g_stateBlockDevice == g_dxDevice)
            g_stateBlockDevice->DeleteStateBlock(g_stateBlockToken);
        g_stateBlockToken = 0;
        g_stateBlockDevice = nullptr;
    }

    DWORD CaptureDeviceStateBlock(IDirect3DDevice8* device)
    {
        if (!device) return 0;
        // While the device is lost/not-reset (mode change in flight) the
        // cached block must not be used or held across EQ's Reset call.
        if (device->TestCooperativeLevel() != D3D_OK)
        {
            ReleaseCachedStateBlock();
            return 0;
        }
        if (g_stateBlockToken && g_stateBlockDevice != device)
            ReleaseCachedStateBlock();
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (!g_stateBlockToken)
            {
                if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &g_stateBlockToken)))
                {
                    g_stateBlockToken = 0;
                    continue;
                }
                g_stateBlockDevice = device;
            }
            if (SUCCEEDED(device->CaptureStateBlock(g_stateBlockToken))) return g_stateBlockToken;
            ReleaseCachedStateBlock();
        }
        return 0;
    }

}
