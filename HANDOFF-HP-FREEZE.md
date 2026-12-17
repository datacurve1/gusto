# Handoff: HP Windows freeze diagnosis (Gusto)

Read this file in the OpenCode session running on the HP Windows machine, then follow it.

## Symptom

- On the HP laptop (native Windows): the game freezes for about half a second, every 1–2 seconds, including while spinning the camera in a circle.
- The same build runs fine under Wine on the Linux machine (`labone`, garrett). **Wine measurements do not transfer to Windows behavior here.**
- User reports: gamepad feature enabled, no controller connected. (Verify on the HP — see step 3.)
- After the poll/log fixes below it “seems faster” on the HP but still freezes.

## What has already been changed (commit `d99164e`, local on labone, not pushed)

Commit message: *“Back off gamepad/pipe/server-select polls, gate verbose logs, add perf sections”* (12 files).

- Gamepad: failed `joyGetDevCapsW` probe backs off to 5s instead of re-probing every 1s forever (`src/client/rof2/gamepad.cpp`). Note: a *successful* caps probe still refreshes at 1Hz — if the HP has a phantom/virtual joystick (e.g. Steam Input), the 1Hz probe remains.
- Named-pipe snapshot: completion-based throttle (timestamp after the snapshot) so a slow walk cannot rerun back-to-back (`pipe_snapshot.cpp`).
- Server-select worker: polls every 250ms only until hooks are installed, then every 5s; failures back off to 1s (`server_select.cpp`).
- O(n²) `std::find(seen)` scans in the three spawn walks (`RefreshHudSpawns`, nameplate sweep, pipe snapshot) replaced with hash sets.
- All verbose `gusto-*.log` writes (loader, server-select, ui-cleanup, chat-input, pvp-guard, instance-gate) are **off by default**. Set env `GUSTO_VERBOSE_LOG=1` before launching the client to re-enable for a session.
- New `PerfScope` aggregate timers in `hook_utils.hpp/.cpp`: sections accumulate per 1s window and flush to **`gusto-perf.log` beside `eqgame.exe`** when a section totals ≥50ms in the window or has a single call ≥25ms. Silent otherwise. Set `GUSTO_PERF_LOG=0` to disable perf logging entirely.
- Instrumented sections: `overlay-frame`, `worldbars-frame`, `overlay-gamepad`, `nameplate-options`, `draw-bars`, `world-tag-texts`, `overlay-effects`, `overlay-minimap`, `overlay-fullmap`, `overlay-menu`, `stateblock-capture`, `camera-hook`, `tick-tags`, `name-sprite-state`, `apply-tint`, `tag-text-rebuild`, `tag-icon-rebuild`, `install-detour`, `render-tags-late`. The three spawn sweeps also keep their older >100ms direct log lines in the same file.

## Evidence already gathered on labone (Wine) — do not over-trust for Windows

- `joyGetDevCapsW`: 0.000ms steady-state under Wine (146ms first call only). `XInputGetState`: 0.000ms. Suspend-all-threads detour sequence: ~7–15ms. `VirtualQuery` sweep: negligible. `ReadProcessMemory` 4KB self-reads: ~16µs each under Wine.
- In a Wine session with the first perf build, none of the three instrumented sweeps ever exceeded 100ms — no `gusto-perf.log` was created.
- No `gusto-*.log` was written during that play session (mtimes stayed at launch), yet the freeze was reported on the HP — logs were probably not the cause. They are off now anyway.
- Tests on labone (Wine): safety, gamepad, pipe, pipe-snapshot, server-select, HUD, tagging, life, instance-gate, PvP, hook-chain suites pass. `bank`, `early_loader`, `instance_gate_hook` fail identically on unmodified baseline (pre-existing fixture issues).

## Artifact

Prebuilt instrumented build on labone: `GUSTO-perf.asi` in the repo root (= `build/GUSTO.dll`), sha256
`2769a2e60e1231cdad3580035f64581262e78a9b9d8cb3ac904c023599f6aa3e` (unstripped, ~15MB, fine to load).

If that file is not on the HP, build from source at commit `d99164e` (pull/cherry-pick it; labone could not push — no GitHub credentials there):

```powershell
cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win32 --target gusto gusto_early_loader
# outputs: build-win32\GUSTO.dll (distribute as GUSTO.asi) and build-win32\dinput8.dll
```

## Steps on the HP

1. Fully exit EverQuest. Beside `eqgame.exe`, back up the current `GUSTO.asi` (e.g. `GUSTO.asi.before-perf`). Replacing `dinput8.dll` is optional (only affects the loader log line); back it up too if you do.
2. Copy `GUSTO-perf.asi` beside `eqgame.exe` renamed as `GUSTO.asi` (or the freshly built `GUSTO.dll` → `GUSTO.asi`).
3. Record the HP's gamepad settings from `%LOCALAPPDATA%\Gusto\hud.ini` section `[Gamepad]`: `Enabled`, `Backend`, `Slot`. Also note whether `joy.cpl` or Steam shows any virtual/phantom controller.
4. Launch EQ normally, log in, go to the freeze spot, and spin the camera in a circle for 30–60 seconds until the freeze happens several times.
5. Read `gusto-perf.log` beside `eqgame.exe`. Lines look like:
   `<tick> perf <section> total=<ms>ms max=<ms>ms calls=<n> aux=<n>`

## How to interpret the perf log

- **`overlay-gamepad` with max ≈500ms and low calls** → gamepad polling blocks on Windows (prime suspect: `joyGetDevCapsW` and/or `XInputGetState` against a missing/phantom HID device). Fix: extend the caps backoff to successful refreshes too (e.g. probe at most every 5s regardless), and/or probe the WinMM backend only periodically when XInput has never succeeded, and/or skip hardware polls entirely while enabled-but-never-connected until the menu opens.
- **`install-detour` repeated/high** → detour installs retrying (camera/primitive hooks from `TickTags`, or server-select) and suspending all threads each attempt. Fix: cache install failure and back off instead of retrying per sprite-state call.
- **`tick-tags` / `name-sprite-state` high total with huge call counts** → per-sprite hook cost while spinning. Fix: throttle/cache the `TickTags` bootstrap fast path.
- **`tag-text-rebuild` / `tag-icon-rebuild` high (aux = tag entries)** → many tags × spawn `Lookup` per 16ms rebuild. Fix: cache spawn-by-id or widen the cache window.
- **`stateblock-capture` max high** → D3D9 state-block capture stalling on the HP GPU driver. Fix: avoid capture/apply when nothing will draw, or reuse without recapture.
- **`draw-bars` / `overlay-minimap` / frame sections high** → crowded-zone drawing cost. Fix: range culling or time-slicing.
- **No slow sections in `gusto-perf.log` while the freeze persists** → blocker is outside the instrumented Gusto sections (native D3D/driver/Present or EQ itself). Report that explicitly; next step would be Present/GPU frame timing.

## Report back

Perf log lines verbatim; zone and how crowded; whether it also freezes standing completely still; the `[Gamepad]` ini values from step 3; any virtual controller device; and whether FPS elsewhere changed. Do not publish the diagnostic build as the repo-root release `GUSTO.asi` download without a maintainer decision.
