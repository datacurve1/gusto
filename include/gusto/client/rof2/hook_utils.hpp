#pragma once

// include/gusto/client/rof2/hook_utils.hpp

#include <windows.h>
#include <d3d9.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "gusto/client/rof2/compatibility.hpp"

namespace gusto::client::rof2
{
    // Installs a 5-byte relative-jmp detour at preferredVa.
    //
    //  - expectedBytes/length: the bytes the target must start with. `length`
    //    must be 5..16 and cover WHOLE instructions that are position
    //    independent (no relative call/jmp among them), except a single 5-byte
    // entry JMP, which is relocated to preserve an existing compatible hook. They are copied into
    //    the trampoline, which then jumps to target + length.
    //  - hook: the replacement function (same calling convention/signature).
    //  - trampolineOut: receives a callable pointer to the original function.
    //    It is assigned before the target is patched.
    //
    // Returns false without modifying the client if validation, the address
    // checks, the byte comparison, or the thread check fails.
    bool InstallDetour(
        HMODULE module,
        const ValidatedClient& validation,
        std::uintptr_t preferredVa,
        const BYTE* expectedBytes,
        std::size_t length,
        const void* hook,
        void** trampolineOut);
    // Detour a loaded companion module by RVA, authorized by the validated
    // game executable. The caller must provide audited whole-instruction bytes.
    bool InstallModuleDetour(
        HMODULE clientModule,
        const ValidatedClient& validation,
        HMODULE codeModule,
        std::uintptr_t rva,
        const BYTE* expectedBytes,
        std::size_t length,
        const void* hook,
        void** trampolineOut);

    struct CodePatch
    {
        std::uintptr_t preferredVa;
        std::vector<BYTE> expected;
        std::vector<BYTE> replacement;
    };

    struct CodeRange
    {
        std::uintptr_t begin;
        std::uintptr_t end;
    };

    // All sites are checked before any write. Other threads stay stopped until
    // the complete patch set is published. Zero globals and guarded routines
    // prevent changing object layouts after construction has started.
    bool ApplyCodePatches(HMODULE module, const ValidatedClient& validation,
        std::span<const CodePatch> patches,
        std::span<const CodeRange> guardedRanges = {},
        std::span<const std::uintptr_t> zeroGlobals = {});

    // Returns a borrowed, cached D3DSBT_ALL state block captured from
    // `device`'s current state, or nullptr on failure. The block is
    // reused across frames (re-created on device change or repeated
    // capture failure), avoiding per-frame Create/Release allocation.
    // Callers Apply() it when done and must NOT Release() it. Render
    // thread only; captures must not nest.
    IDirect3DStateBlock9* CaptureDeviceStateBlock(IDirect3DDevice9* device);

    // Verbose diagnostic logs (gusto-*.log beside eqgame.exe) are off by
    // default: every write is an fopen/fprintf/fclose, usually on the game
    // thread. Set the GUSTO_VERBOSE_LOG=1 environment variable before
    // launching the client to re-enable them (and the perf log) for a
    // session. Read once per process.
    bool GustoVerboseLogEnabled();

    // Aggregate timing for hot guest-side sections (overlay frame, sprite
    // hooks, detour installs). Scopes accumulate per-section totals; once
    // a second the window flushes to gusto-perf.log for any section that
    // burned >=50ms in the window or had a single call >=25ms. Silent
    // when nothing is slow. Set GUSTO_PERF_LOG=0 to disable entirely.
    enum class PerfSection {
        OverlayFrame, WorldBarsFrame, OverlayGamepad, NameplateOptions,
        DrawBars, WorldTagTexts, OverlayEffects, OverlayMinimap,
        OverlayFullMap, OverlayMenu, StateBlockCapture, CameraHook,
        TickTags, NameSpriteState, ApplyTint, TagTextRebuild, TagIconRebuild,
        InstallDetour, RenderTagsLate, Count
    };
    struct PerfScope {
        explicit PerfScope(PerfSection section);
        ~PerfScope();
        PerfScope(const PerfScope&) = delete;
        PerfScope& operator=(const PerfScope&) = delete;
        PerfSection section;
        unsigned long long aux = 0;
        long long startQpc = 0;
    };


}
