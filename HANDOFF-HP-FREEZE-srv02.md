# Handoff update: HP Windows freeze diagnosis (Gusto) — perf + PresentMon results

Written from the OpenCode session on the HP Windows machine, 2026-12-10 ~15:17 local.
Updates `/home/wayne/HANDOFF-HP-FREEZE.md` (the original handoff). Read the original first;
this file records what was actually done on the HP and what was found.

## TL;DR

- The perf build was installed on the HP and the freeze was reproduced repeatedly
  (~20 perceived freezes in 46s of manual camera spin, Acrylia Caverns, alone in zone).
- **No instrumented Gusto section ever blocks.** In the spin era only ONE single call
  was >=25ms (27ms); usual max per call <=21ms.
- **PresentMon (manual focused spin, 60s, 3434 frames): rendering never stalls.**
  Median frame 16.6ms, p99 69.8ms, **max 84.3ms, zero frames >100ms**, ~57fps
  (MaxFPS=60), while the user reports the same freezes as before. The perceived
  freeze is therefore **not a render/Present stall** — frames keep presenting
  smoothly while something (camera/world/input update) steps ~every 1-2s.
- Process CPU sampler shows a strong **~1.08s periodic CPU burst** in eqgame
  (autocorrelation lag-4 = 0.78 at ~270ms sampling; bursts 125-266ms CPU per
  interval, median interval 47ms). Prime suspect area: a ~1Hz walk/update whose
  aggregate cost is large even though each call is short — `name-sprite-state`
  totals 150-525ms per 1s window over a suspiciously constant 376 calls/s,
  `tick-tags` similar, even alone in zone and with Tags=0 in hud.ini.
  What drives TickTags at that rate, and on which thread, is unknown (see "Repo" below).
- **New reproducible bug (window move/resize crash):** moving/resizing the EQ
  window crashes the client via D3D9 device reset failure
  (`CRender::ResetDevice: Reset failed` in `Logs\dbg.txt`, x2, then exit).
  Occurred 15:04:14 and 15:09:33 local on 2026-12-10. Do not move/resize the window.
  Whether this happens on the original (pre-perf) ASI was NOT tested.
- Gamepad hypothesis untested in its original form: hud.ini has Enabled=0 (see below).

## HP machine (this machine, native Windows)

- Host `DESKTOP-0S8KVS7`, AMD Athlon Silver 3050U, **2 cores / 2 threads**,
  AMD Radeon integrated graphics, driver 31.0.21924.61 (2025-12-10),
  1366x768@60, 6021MB RAM total, SSDs (128GB HP + 58GB), Balanced power plan,
  Windows Defender real-time on.
- Contrast labone (Wine, no freeze): i3-12100, 8 threads, 15GB RAM. CPU class differs hugely.
- EQ install: `C:\Users\Garrett\rof2\eqgame.exe`, Desktop shortcut args `patchme`,
  working dir same folder. NOT `Z:\rof2` (no active GUSTO.asi there).
  `eqclient.ini`: WindowedMode=TRUE, MaxFPS=60, MaxBGFPS=10, WindowedWidth=1024 Height=757.
- No `d3d9.dll`/DXVK beside eqgame.exe on the HP (native D3D9/AMD). The
  `eqgame_d3d9.log` + `eqgame.dxvk-cache` in that folder are stale Wine/DXVK-v1.10.3
  artifacts copied with the folder (they reference Intel UHD 630 / llvmpipe from labone).
- Memory pressure at zone-in (`Logs\dbg.txt`, both sessions):
  `Memory: Load: 84-85, Total Phys: 6021, Avail Phys: 900-1004, Total Virtual: 2047, Avail Virtual: 1142-1157`

## Original-handoff steps 1-3 (done)

1. EQ confirmed not running before swap. Backed up `GUSTO.asi` ->
   `C:\Users\Garrett\rof2\GUSTO.asi.before-perf`
   (sha256 `1d9f9503581d7e...60d219`, 14,977,310 bytes).
   `dinput8.dll` left untouched (optional per original handoff).
2. Copied labone `/home/wayne/GUSTO-perf.asi` via pscp; sha256
   `2769a2e60e1231...aa3e` (14,982,490 bytes) verified on labone, after transfer,
   and after install as `C:\Users\Garrett\rof2\GUSTO.asi`.
3. `%LOCALAPPDATA%\Gusto\hud.ini` `[Gamepad]`: **Enabled=0, Backend=0, Slot=0**
   (user had reported "gamepad enabled, no controller"; current ini disagrees —
   possibly toggled off after the last session, hud.ini mtime 14:45 that day).
   No connected OK game controller: PnP shows only Unknown/disconnected historical
   entries (Xbox 360, HID game controllers; registry history Nintendo Pro / 8BitDo).
   No Steam process running. No `overlay-gamepad` perf lines in the entire run
   (section silent/skipped with Enabled=0).

## Session 1: perf log, manual spin + still (Acrylia Caverns)

- Zone: **Acrylia Caverns, user the only player on the server.**
- Manual mouse spin 30-60s: user counted **~20 freezes in 46.5s** (tick 595171-641656).
- Standing still: user cannot see a freeze in a static scene; perf log (52.7s after
  tick 652203) also shows no stall (only two >=25ms calls, both max=38ms at tick 661703).
- Spin-era extremes (verbatim from `gusto-perf.log`):
  ```
  601546 perf name-sprite-state  total=211ms max=27ms calls=376 aux=0
  630250 perf name-sprite-state  total=525ms max=15ms calls=372 aux=0
  619234 perf render-tags-late   total=290ms max=7ms calls=98 aux=0
  630250 perf tick-tags          total=183ms max=11ms calls=373 aux=0
  630250 perf apply-tint         total=166ms max=11ms calls=368 aux=0
  ```
- By-section spin era: `name-sprite-state` n=46 avgTotal=188ms/s maxMax=27ms;
  `tick-tags` avg 73ms/s, calls ~376-469/s; `render-tags-late` avg 119ms/s;
  `overlay-frame` maxMax=15ms. Zero `install-detour` lines in spin/still eras
  (startup/zone-in only, e.g. login `total=889ms max=132ms`, zone-in burst at
  tick 557312 `render-tags-late total=546ms max=428ms calls=12`).
  Zero lines whole-run for: `overlay-gamepad`, `stateblock-capture`, `camera-hook`,
  `tag-text-rebuild`, `tag-icon-rebuild`, minimap/fullmap/menu sections.
- Interpretation at the time: "no slow sections while freeze persists -> blocker
  outside instrumented sections". PresentMon (below) refined this: rendering itself
  never stalls either.

## Process CPU sampler (session 1, ended by crash)

- Script sampled eqgame process CPU delta every ~270ms (1200 planned, 254 obtained,
  15:03:09-15:04:17 local). Per-thread `TotalProcessorTime` reads 0 for this 32-bit
  process from 64-bit PowerShell (same reason `\Process(eqgame)\Thread(*)` counters
  were empty) — per-thread attribution needs procdump/ETW stacks, not .NET.
- Results: avg delta 73.7ms CPU per ~270ms interval, median 46.9ms, max 265.6ms.
  61 intervals >=125ms. Inter-spike gaps mostly ~1.08s (plus consecutive spikes).
  Autocorrelation: lag4 (1.08s) 0.779, lag8 0.671, lag12 0.594, lag16 0.526;
  lags 1-3 near zero. I.e. a phase-locked ~1.08s-periodic CPU burst in eqgame.
- The sampler also shows the burst cadence matches the perf-window cadence
  (~1000-1078ms flush gaps in gusto-perf.log depending on segment).

## PresentMon (v2.6.1, downloaded from GitHub; PM service installed via UAC)

Binary: `C:\Users\Garrett\AppData\Local\Temp\opencode\PresentMon-2.6.1-x64.exe`
(sha256 809C3396...2845A). After the first elevated run, captures work non-elevated
for the same-user eqgame process. CSVs are in `%TEMP%\opencode\` (see Artifacts).
Note CSV `TimeInDateTime` is UTC; HP local = UTC-8.

### Auto-spin trace (`presentmon-spin.csv`, 2022 frames, 7:08:35-7:09:33 UTC)

- Overall: median 16.9ms, p99 154.9ms, max 192.9ms, **zero frames >200ms**.
- Segmented: A (7:08:35-46) avg 93.7ms ~10fps; B (7:08:46-7:09:10) 1374 frames,
  avg 17.5ms, max 76.6ms, zero >100ms; C (7:09:10-33) avg 43.6ms with 101 frames >100ms.
- A/C ~100ms frames match `MaxBGFPS=10` (window unfocused — UAC/chat interactions).
  In long A/C frames `MsInPresentAPI` ~0.3-0.5ms (Present call itself trivial),
  GPU busy ~10.3ms constant. This trace does NOT show the freeze as a frame gap.

### Manual focused spin trace (`presentmon-manual.csv`, 3434 frames, 60s)

- User instructed: hold right mouse, spin in circles 30s+, do not focus other windows.
  User afterwards: freezes "same as before" (i.e. still occurring during the spin).
- Result, all ten-second segments alike (avg 17.4-17.5ms, ~57fps, MaxFPS=60 cap):
  p50 16.6ms, p90 19.6ms, p99 69.8ms, **max 84.3ms, zero frames >100ms.**
- Conclusion: while the user feels ~0.5s freezes every 1-2s, rendered frames present
  every ~17ms with no gap >84ms in 60s. The stall/step is in camera/world/input
  update consumed by the renderer, not in Present/GPU/render submission.

## Window move/resize crash (new, reproducible per user report)

`C:\Users\Garrett\rof2\Logs\dbg.txt` (note: dbg.txt rotates per launch; lines below
were captured from the 15:04 session tail before rotation):

```
[Thu Dec 10 15:04:14 2026]00192:CRender::ResetDevice: Retrying without lockable backbuffer.
[Thu Dec 10 15:04:14 2026]00193:CRender::ResetDevice: Reset failed.
[Thu Dec 10 15:04:15 2026]00194:CRender::ResetDevice: Retrying without lockable backbuffer.
[Thu Dec 10 15:04:15 2026]00195:CRender::ResetDevice: Reset failed.
```

Same pattern at 15:09:33 in the next session (PresentMon auto-spin trace ended then;
user: "crashes anytime i try to move the window"). No Application-event fault,
no WER archive, no .dmp for eqgame — EQ's own handler exits after two failed resets.
Last perf flush before each crash was normal (max <=7ms). EQ is windowed-mode.
User now cannot move/resize the window without crashing — do not move/resize it.
Untested: perf ASI vs original ASI for this crash; move vs resize specifically.

## Repo problem (blocks code-level follow-up)

The Gusto source tree was **not found** on labone (`/home/wayne`, searched for
`hook_utils.hpp`, `gamepad.cpp`, `pipe_snapshot.cpp`, `*client/rof2*` dirs) nor in
obvious HP locations (`Z:\Source code`, Users folders). `/home/wayne/GUSTO-perf.asi`
itself is unstripped with symbols (e.g. `gusto::client::rof2::TickTags()` at
0x...2f0, bare source filenames in strings) but no source paths. Maintainer:
please point to the repo path (and whether commit d99164e can be pushed/built on
Windows). Needed to answer: who calls TickTags/name-sprite-state, at what rate,
on which thread, why 376 calls/s persist with Tags=0 and alone in zone, and whether
that walk is the ~1.08s CPU burst.

## Hypotheses ranked / ruled out

Ruled out (HP native Windows, perf build d99164e): gamepad poll block in the
Enabled=0 configuration (no overlay-gamepad activity at all); install-detour retry
loop in zone (zero lines); any >100ms render-frame gap during focused manual spin
(PresentMon); single-call >=25ms instrumented stalls (one 27ms in 46s spin).
Strong lead: a ~1Hz concentrated update walk (376 actor/sprite calls, aggregate
150-525ms/s in name-sprite-state) phase-locked to a 1.08s process-CPU burst,
stretching wall-clock on a 2-thread CPU when other threads (audio/network/Gusto
workers/Defender/OpenCode+ChatGPT apps on 6GB RAM) contend. The renderer keeps
presenting the last camera/world state smoothly, so the user sees the camera
freeze ~0.5s then jump ~every 1-2s. Wine/labone (8 threads, stronger) hides it.

## Recommended next steps for maintainer

1. A/B without Gusto on the HP: rename GUSTO.asi aside (backup `.before-perf` is the
   pre-perf build; also test no-ASI) and manual-spin/ProviderMon — is the freeze
   Gusto-caused or also present in vanilla EQ on this 2-thread HP? (Not yet tested.)
2. Same A/B for the window move/resize ResetDevice crash (perf vs original vs none).
3. Inspect TickTags/name-sprite-state drivers in source; add perf sections around
   camera-yaw/input update and world/actor tick (thread + wall timestamps), and log
   camera yaw per frame so step-times can be diffed against the 1.08s burst.
4. Focused comparison with PresentMon running: mouse spin vs keyboard turn vs
   auto-turn, user calling out freeze wall-times; check yaw stepping vs input polling.
5. One run with gamepad Enabled=1 (original suspect) under perf build.
6. ETW/procdump stack sampling during perceived freezes for thread attribution
   (per-thread .NET counters do not work WOW64-from-64-bit here).
7. Restore decision: perf ASI is still installed on the HP (see below); do not
   publish it as the release GUSTO.asi without maintainer decision (per original).

## Artifacts left on the HP

- Install: `C:\Users\Garrett\rof2\GUSTO.asi` = perf build (2769a2e6...aa3e);
  backup `GUSTO.asi.before-perf` = pre-perf build (1d9f9503...60d219); `dinput8.dll` untouched.
- `C:\Users\Garrett\rof2\gusto-perf.log` (2080 lines at 15:16:52, still appending
  while EQ runs; last tick 1733484). `Logs\dbg.txt` current session (rotates).
- `%TEMP%\opencode\` (= `C:\Users\Garrett\AppData\Local\Temp\opencode\`):
  `presentmon-manual.csv` (990742 B), `presentmon-spin.csv` (583487 B),
  `presentmon-test.csv`, `PresentMon-2.6.1-x64.exe`,
  `eqgame-samples-v2.csv` (CPU sampler), `eqgame-samples.csv` (v1, all-zero bug),
  `sample_eqgame_v2.ps1`, `gusto-perf-*.log` snapshots, `GUSTO-perf.asi` copy.
- PresentMon PM service is installed on this machine (UAC was approved once).

## Live state at writing (2026-12-10 15:16 local)

EQ still running (pid 12588, session 3, in Acrylia Caverns), perf ASI installed,
perf log appending. **Do not move or resize the EQ window** (ResetDevice crash).
User is frustrated; keep instructions to one step at a time, user only logs in / spins.

---

## Maintainer update (from labone `/home/garrett/gusto`, 2026-12-10)

- **Repo location (answers "Repo problem" above):** the Gusto source tree is on
  labone at `/home/garrett/gusto` (user `garrett`), not on srv02 — that is why the
  search of `/home/wayne` found nothing. Local master commits: `d99164e` (poll/log/perf
  fixes + PerfScope) and `a25d8fc` (below). Labone still cannot push (no GitHub
  credentials in its OpenCode environment); branch is ahead of origin by those two.
- **Who calls TickTags / name-sprite-state (answers above):** `TickTags()` is called
  unconditionally from the `SetNameSpriteState` detour
  (`src/client/rof2/nameplate_hooks.cpp`, hook at VA 0x58E2D0) on every EQ
  name-sprite state call — regardless of the Tags setting, which is why ~376 calls/s
  persist with Tags=0 and alone in zone. EQ itself drives that call rate. Other call
  sites: the chat-command hook and `/tag` command handling. There is no Gusto worker
  thread calling it; it runs on whatever EQ thread invokes SetNameSpriteState.
- **New build `GUSTO-perf2.asi`** (on srv02 home `/home/wayne/GUSTO-perf2.asi`,
  sha256 `84af818131bc259010c473665a44d0b3624a2b041dc17b491f2d62caca745160`):
  commit `a25d8fc` throttles the full `TickTags` body (instance-gate drain +
  camera/render attach checks) to at most every 250ms unless tag options changed.
  The pipe tick (16ms internal throttle) still runs per call, and the instance gate
  still runs per frame via `DrawHudOverlay`/`RenderTags`. Expected effect on the HP:
  `tick-tags` calls/s should collapse from ~376/s to ~4/s of full-body work plus cheap
  fast-path returns; `name-sprite-state` total should drop toward the vanilla
  `InvokeNameState`-only cost.
- **Suggested HP sequence (one step at a time):** (1) install `GUSTO-perf2.asi` as
  `GUSTO.asi` (back up the perf build first), spin 30–60s in Acrylia, compare
  `gusto-perf.log` `tick-tags`/`name-sprite-state` lines and whether the perceived
  camera stepping changes; (2) still do the no-ASI A/B (rename `GUSTO.asi` aside,
  spin) to establish the vanilla-EQ baseline on this 2-thread HP; (3) A/B the window
  move/resize ResetDevice crash (perf2 vs `.before-perf` vs none). Do not move/resize
  the window until step (3).

---

## Maintainer update 2: optimized build, logging removed (labone, commit `c811684`)

Supersedes the perf builds for actual use. `GUSTO-optimized.asi` on srv02 home
(sha256 `020efbd7947a347cbf70d925d34713b9a87789c0f337bbeed5cf3a2b56586c3f`) plus
`dinput8-optimized.dll` (the loader with its log line removed).

- **All file logging deleted:** every `gusto-*.log` writer, the `PerfScope` timer
  system, and the sweep perf lines are gone — the plugin and early loader no longer
  `fopen` anything, so there will be **no `gusto-perf.log`** from this build.
  `GUSTO_VERBOSE_LOG` / `GUSTO_PERF_LOG` env vars no longer exist.
- **Low-thread optimizations on top of `a25d8fc`:** `TickInstanceGate` fast path
  (atomic pending flag + cached `InGame()` — no lock or memory read when idle);
  `ApplyNpcConColor` copies fields directly after its single range validation
  instead of a `VirtualQuery` per field; UI-cleanup revalidation 4Hz→1Hz
  (window-root changes still immediate); world-bars pass skips the spawn walk
  when no bars/tag texts are drawn.
- Install as before (back up current `GUSTO.asi` beside `eqgame.exe`, replace;
  `dinput8-optimized.dll` optional). Suites on labone: 12 pass, same 3 pre-existing
  baseline failures (`bank`, `early_loader`, `instance_gate_hook`).

---

## Maintainer update 3: fullscreen/resize/exit crash fix (labone, commit `440a9a9`)

Likely cause of the HP `CRender::ResetDevice: Reset failed` crashes on window
move/resize/fullscreen (and exit): Gusto held D3D resources across frames — the
canvas atlas texture and the cached state block (`CaptureDeviceStateBlock`).
Native D3D9 refuses `device->Reset()` while those exist; DXVK tolerates them,
which is why Wine/labone never crashed. Fix: release both in `HudWndProc` on
`WM_WINDOWPOSCHANGING` / `WM_DESTROY` / Alt+Enter before EQ processes the change,
drop them whenever `TestCooperativeLevel()` reports lost/not-reset, and release
the cached block at shutdown.

`/home/wayne/GUSTO-optimized.asi` on srv02 has been overwritten with this build
(sha256 `31ed553d53fc2acca623ccfcdc80cfe06cfb29651cde3cdb49e0a525224fc335`);
this exact file was tested on labone: launch + resize + Alt+Enter + WM_CLOSE exit
all survived cleanly under Wine. On the HP: reinstall it as `GUSTO.asi`, then
retest fullscreen toggle, window move/resize, and normal exit.

Naming (maintainer preference): the canonical artifact is simply `GUSTO.asi`
everywhere — labone repo root, the Wine install, and srv02 home
(`/home/wayne/GUSTO.asi`, sha256 `31ed553d…c335`). The
`GUSTO-perf*.asi` / `GUSTO-optimized.asi` copies were removed; use `GUSTO.asi`.

