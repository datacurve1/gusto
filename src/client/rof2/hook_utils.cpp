// src/client/rof2/hook_utils.cpp
//
// Generic detour installer. The checks and thread-suspension logic are the
// ones from interpret_cmd_hook.cpp, with the patch length made a parameter.
// (A later cleanup can make interpret_cmd_hook.cpp use this too.)

#include "gusto/client/rof2/hook_utils.hpp"

#include <tlhelp32.h>

#include <algorithm>
#include <cstdio>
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

    bool GustoVerboseLogEnabled()
    {
        static const bool enabled = [] {
            char value[8]{};
            const DWORD length = GetEnvironmentVariableA("GUSTO_VERBOSE_LOG", value, sizeof(value));
            return length > 0 && value[0] != '0';
        }();
        return enabled;
    }

    namespace
    {
        struct PerfStats { long long totalUs = 0, maxUs = 0; unsigned long long calls = 0, aux = 0; };
        PerfStats perfStats[int(PerfSection::Count)];
        SRWLOCK perfLock = SRWLOCK_INIT;
        long long perfWindowStartQpc = 0;
        long long PerfFrequency()
        {
            static const long long freq = [] { LARGE_INTEGER f{}; QueryPerformanceFrequency(&f); return f.QuadPart; }();
            return freq;
        }
        bool PerfEnabled()
        {
            static const bool enabled = [] {
                char value[8]{};
                const DWORD length = GetEnvironmentVariableA("GUSTO_PERF_LOG", value, sizeof(value));
                return length == 0 || value[0] != '0';
            }();
            return enabled;
        }
        const char* PerfName(PerfSection section)
        {
            switch (section) {
            case PerfSection::OverlayFrame: return "overlay-frame";
            case PerfSection::WorldBarsFrame: return "worldbars-frame";
            case PerfSection::OverlayGamepad: return "overlay-gamepad";
            case PerfSection::NameplateOptions: return "nameplate-options";
            case PerfSection::DrawBars: return "draw-bars";
            case PerfSection::WorldTagTexts: return "world-tag-texts";
            case PerfSection::OverlayEffects: return "overlay-effects";
            case PerfSection::OverlayMinimap: return "overlay-minimap";
            case PerfSection::OverlayFullMap: return "overlay-fullmap";
            case PerfSection::OverlayMenu: return "overlay-menu";
            case PerfSection::StateBlockCapture: return "stateblock-capture";
            case PerfSection::CameraHook: return "camera-hook";
            case PerfSection::TickTags: return "tick-tags";
            case PerfSection::NameSpriteState: return "name-sprite-state";
            case PerfSection::ApplyTint: return "apply-tint";
            case PerfSection::TagTextRebuild: return "tag-text-rebuild";
            case PerfSection::TagIconRebuild: return "tag-icon-rebuild";
            case PerfSection::InstallDetour: return "install-detour";
            case PerfSection::RenderTagsLate: return "render-tags-late";
            default: return "?";
            }
        }
    }

    PerfScope::PerfScope(PerfSection section) : section(section)
    {
        LARGE_INTEGER now{}; QueryPerformanceCounter(&now); startQpc = now.QuadPart;
    }
    PerfScope::~PerfScope()
    {
        if (!PerfEnabled()) return;
        LARGE_INTEGER nowQ{}; QueryPerformanceCounter(&nowQ);
        long long us = (nowQ.QuadPart - startQpc) * 1000000 / PerfFrequency();
        if (us < 0) us = 0;
        PerfStats snapshot[int(PerfSection::Count)];
        bool flush = false;
        AcquireSRWLockExclusive(&perfLock);
        auto& stats = perfStats[int(section)];
        stats.totalUs += us; if (us > stats.maxUs) stats.maxUs = us; ++stats.calls; if (aux > stats.aux) stats.aux = aux;
        if (!perfWindowStartQpc) perfWindowStartQpc = startQpc;
        if (nowQ.QuadPart - perfWindowStartQpc >= PerfFrequency()) {
            for (int i = 0; i < int(PerfSection::Count); ++i) { snapshot[i] = perfStats[i]; perfStats[i] = {}; }
            perfWindowStartQpc = nowQ.QuadPart;
            flush = true;
        }
        ReleaseSRWLockExclusive(&perfLock);
        if (!flush) return;
        if (auto* f = std::fopen("gusto-perf.log", "a")) {
            for (int i = 0; i < int(PerfSection::Count); ++i) {
                const auto& s = snapshot[i];
                if (s.totalUs >= 50000 || s.maxUs >= 25000)
                    std::fprintf(f, "%lu perf %-18s total=%lldms max=%lldms calls=%llu aux=%llu\n",
                        (unsigned long)GetTickCount(), PerfName(PerfSection(i)), s.totalUs / 1000, s.maxUs / 1000, s.calls, s.aux);
            }
            std::fclose(f);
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
        PerfScope perf(PerfSection::InstallDetour); perf.aux = rva;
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

    IDirect3DStateBlock9* CaptureDeviceStateBlock(IDirect3DDevice9* device)
    {
        PerfScope perf(PerfSection::StateBlockCapture);
        static IDirect3DDevice9* cachedDevice = nullptr;
        static IDirect3DStateBlock9* block = nullptr;
        if (!device) return nullptr;
        if (block && cachedDevice != device)
        {
            block->Release();
            block = nullptr;
            cachedDevice = nullptr;
        }
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            if (!block)
            {
                if (FAILED(device->CreateStateBlock(D3DSBT_ALL, &block)))
                {
                    block = nullptr;
                    continue;
                }
                cachedDevice = device;
            }
            if (SUCCEEDED(block->Capture())) return block;
            block->Release();
            block = nullptr;
            cachedDevice = nullptr;
        }
        return nullptr;
    }

}
