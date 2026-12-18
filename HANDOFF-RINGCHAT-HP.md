# Handoff: class chat tags + TGA target ring not showing (HP Windows)

Read this file in the OpenCode session running on the HP Windows machine, then follow it.

## Symptoms (reported Dec 18)

- **Class chat tags not working**: other players' lines show no `[MNK]`-style class tag. Verified broken on labone (Wine) too, not HP-only.
- **TGA target ring selects but does not display**: ring texture can be cycled on the Nameplates page (names list populates from `<game>/targetrings`), the selected texture never renders. Procedural styles are the fallback in code when texture load fails.
- Prior fixes already in this build: (1) spawn class/level reads restored in `RefreshHudSpawns` (`4c592f5`), (2) ring TGA alpha forced opaque on load + failed loads no longer cached (`6598d70`). Neither resolved it on test.

## Current state

- Branch `master`, HEAD `6a15758` (pushed). Repo-root `GUSTO.asi` = win32 build, sha256 `b3310447b892c339f026a2a857d62731317cb98ea86fec47981dafd43288eec6`.
- Sole-source build is win32: `cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32-toolchain.cmake -DCMAKE_BUILD_TYPE=Release`, then `cmake --build build-win32 --target gusto gusto_early_loader`. The `build/` tree is only for Wine test executables.
- Staged beside this file (in `eq stuff/GUSTO-windows/` on labone, copy via fileshare): `GUSTO.asi`, `dinput8.dll`, `targetrings/` (18 TGAs). Install beside `eqgame.exe`; back up the old `GUSTO.asi` first.
- GitHub token was pasted into a labone chat on Dec 17 — treat it as exposed: **rotate it** and use your own credential/gh auth on the HP for any push. Do not reuse that token.

## Evidence already gathered (labone/Wine, Dec 17–18)

- `/gusto status` on affected client: `spawns=231, classTags=1, abbrevChat=1, targetRing=1, ringTex=WolfPack` — config and snapshot are correct; transforms/ring fail downstream.
- Dec 17 10:24 self lines were tagged (`[CLR Healing]: #kill`); remote players' lines are not. Raw spawn class byte is read at `spawn+0xeb8` with fallback `+0x19e` (see `RefreshHudSpawns` in `src/client/rof2/hud_overlay.cpp`).
- Armature of the problem: a HEAD-restore during diag cleanup dropped the class/level reads; restored. If tags still fail, suspect the HP client binary differs (check the version-date string at VA `0x9DD250` — expected `May 10 2013` — and re-verify the `+0xeb8` class byte against a known remote player).
- Ring textures: files are 32bpp type 2/10 TGAs with an unused zero alpha channel (handled). Texture creation is `D3DPOOL_MANAGED` A8R8G8B8 via `canvas.Device()`; selection succeeding in the menu proves scan + at least one successful load at cycle time.

## New diagnostics in this build (use them first)

`/gusto status` now includes two event-only fields (no per-frame cost — keep it that way):

- `chatDiag=` — last chat line's transform stage: `abbr:off|logskip|suppress|unknown|model-raw|ok`, then overwritten by the tag stage: `tag <name> cls=<n> map=<size>` or `tag:abbrparsefail`.
- `ringDiag=` — ring's last early-out: `off/no-render`, `no target`, `target not in snapshot`, `self hidden`, `actor read fail`, `texture load failed`, `ok textured`, `ok procedural`.

Steps on the HP:

1. Install the staged `GUSTO.asi` + `dinput8.dll` beside `eqgame.exe`; confirm `targetrings/` (18 TGAs) sits in the same folder.
2. Launch EQ, log in, enter a zone. Enable **Class tags in chat** (Chat page) and set **Abbreviated chat** to `chat only` or `chat+log` if not already on. Note `/gusto status` values.
3. Have another player (same zone) tell/say something to your character; also say something yourself. Target any mob/NPC.
4. Run `/gusto status` and copy the full line back (especially `chatDiag=`, `ringDiag=`, `spawns=`, `ringTex=`).
5. If `chatDiag` shows `tag <name> cls=0`, the class byte read is wrong on this binary — verify `+0xeb8`/`+0x250` against the HP `eqgame.exe` (version string at `0x9DD250`) and fix the offsets in `RefreshHudSpawns`.
6. If `ringDiag` shows an early-out, fix that stage in `DrawTargetRing` (`src/client/rof2/hud_overlay.cpp`). If it shows `ok textured` but nothing renders on screen, suspect native-driver texture/sampler state in `LoadRingTexture`/`Canvas::UseRingTexture` — compare against the Wine/DXVK behavior.

## Key code locations

- Chat pipeline: `src/client/rof2/tag_hooks.cpp` (~line 422: `HudChatText` → `HudAbbreviateChat` → `HudClassTagText` → `HudTimestampedText`).
- Transforms: `HudAbbreviateChat`, `HudClassTagText`, `KnownPlayerName`, `NormName` in `src/client/rof2/hud_overlay.cpp`; model functions `AbbreviateChatLine`, `ParseTellSender` in `src/client/rof2/hud_model.cpp`.
- Spawn snapshot: `RefreshHudSpawns` in `hud_overlay.cpp` (class byte `+0xeb8`, fallback `+0x19e`, level `+0x250`, guild `+0x34c`).
- Ring: `DrawTargetRing`, `LoadRingTexture`, `DecodeRingTGA`, `RingTextureNames`, `Canvas::UseRingTexture` in `hud_overlay.cpp`.

## Constraints from the user

- No new threads unless dire; no per-frame diagnostic allocations (event-only diag strings that only change on state change are the model to follow).
- Single-core laptop on the HP: keep the ≤2-core auto tuning (`hud::TuningForCores`) intact for any change touching hot paths.
- All client offsets must be byte-verified against the target binary being run (never copy TAKP/Zeal offsets blindly).
- When fixed: rebuild win32, run `gusto_hud_preview` + `gusto_safety_tests` + `hud_model_tests` if available on the HP, copy the new `GUSTO.asi` to the repo root, commit, push, and report the new sha256.
