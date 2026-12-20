# Gusto 1.1.0-beta.5

Gusto brings Zeal-inspired features to the **EverQuest Rain of Fear 2 (RoF2)**
client, with a Hailstone-style minimap and native Windows/Wine controller support.
It is a 32-bit ASI plugin for the **May 10, 2013, 23:30:08** client.

This beta follows Gusto 1.0 and replaces the numbered HUD development previews.
Gusto is an independent community project, not affiliated with or endorsed by
Daybreak Game Company.

For server-select features, use an early loader such as the included [`dinput8.dll`](dinput8.dll) beside `eqgame.exe` and `GUSTO.asi`. The Miles audio loader starts Gusto after login and cannot modify the initial server list. On Wine, enable the `dinput8` native,builtin override for `eqgame.exe`. Fully restart after installation.

The in-game UI cleanup removes the Evolution, Shrouds, and Alt. Currency inventory tabs; Radiant/Ebon crystal controls; Reclaim and Plot Items buttons; the Power Source slot; and the floating Marketplace/EQ-menu button panel. Inventory and Stats remain available. The cleanup reapplies after UI reloads, with diagnostics in `gusto-ui-cleanup.log`.

Character select hides Buy Slot, Gold membership/upgrade offers, and Drakkin race-selection buttons (including the purchase controls in character creation). Gusto also blocks PvP-off commands and disabling toggles before submission in zones labeled `(PVP)`/`[PVP]` or native PvP areas. Explicit enabling commands and toggles outside those zones remain available. `gusto-pvp-guard.log` records installation and blocked attempts.

Chat input supports Ctrl+A/C/X/V, arrow-key movement, Shift+arrow selection, and Home/End. Clipboard copy and paste preserve RoF2 item-link markup. Outgoing chat expands Zeal percent tokens (`%n`/`%mana`, `%h`/`%hp`, `%loc`, `%th`/`%targethp`, `%t`). Displayed chat can carry Zeal `/timestamp` prefixes, `/triggers` countdown timers parsed from `<character>-Triggers.txt`, a tell/invite sound, Tab completion for `/tell` names, and `/abbreviatedchat` (`[S] [Name]: msg`, mode 1 chat-only / 2 chat+log, with `/random` roll pairing).

In Manage Mercenaries, select an owned mercenary and click **Make Hotkey** to create a key that follows that mercenary as the roster changes order. Recreate older mercenary hotkeys from this window because they store row numbers. If a roster entry has no unique identity, the button creates a **Mercenaries** hotkey that opens the management window.

## Download and install

- [Verified Windows x86 build](https://github.com/datacurve1/gusto/raw/refs/heads/master/releases/windows-x86-build.zip) · [SHA256](releases/windows-x86-build.zip.sha256) · [Corresponding source](https://github.com/datacurve1/gusto/archive/cf16e962d81f591d35fba99083338a99a8bac708.zip)
- [Beta.3 Windows package (Wine-tested)](https://github.com/datacurve1/gusto/raw/refs/heads/master/releases/GUSTO-1.1.0-beta.3-RoF2-Windows.zip) · [SHA256](releases/GUSTO-1.1.0-beta.3-RoF2-Windows.zip.sha256)
- [Windows/Wine package with artwork, previews and documentation](https://github.com/datacurve1/gusto/raw/refs/heads/master/releases/GUSTO-1.1.0-beta.3-RoF2-Windows-Wine.zip) · [SHA256](releases/GUSTO-1.1.0-beta.3-RoF2-Windows-Wine.zip.sha256)
- [Current Vanguard ASI build](https://github.com/datacurve1/gusto/raw/refs/heads/master/GUSTO.asi) · [SHA256](GUSTO.asi.sha256)

For Quarm guild/PvP instances, place `GUSTO.asi` beside `eqgame.exe`. Click the instance book once: Gusto answers the server's one-use verification challenge silently, then retries that same book once after confirmation. Challenge and confirmation text are hidden from chat; verification errors remain visible. Bare markers, bracketed markers, and RoF2 clickable-link markers are supported. `gusto-instance-gate.log` records the exchange for troubleshooting.

1. Fully exit EverQuest and back up your existing `GUSTO.asi`.
2. Extract a package and copy `GUSTO.asi` beside `eqgame.exe`.
3. (Optional, for chat-bubble emoticons) Copy the bundled `gusto-emoticons`
   folder beside `eqgame.exe` too — see "Chat-bubble emoticons" below.
4. Install or enable a compatible **32-bit ASI loader** if you do not already use one.
5. Start EverQuest through your normal Windows or Wine launcher.
6. Enter `/gusto version` to verify the version and `/gusto` to open settings.

**Chat-bubble emoticons.** With chat bubbles enabled (Chat display page),
typing `:name:` in a `/say` line renders that image inline in the speaker's
bubble. The bundled starter pack (244 images: 122 animated GIFs including
party parrots, Pepe variants, viral memes and 19 waving country flags, plus
122 static emoticons including the standard emoji faces; sources and licenses
in `assets/emoticons/README.txt`) ships in the repo under `assets/emoticons`
and is copied next to the plugin by the build (`build-win32/gusto-emoticons`).
Copy the whole folder beside `eqgame.exe` to use it. Run `/gusto emoti`
(optionally filtered, e.g. `/gusto emoti flag`) in game to list every loaded
trigger. Add your own `.gif`/`.png`/`.jpg`/`.bmp` files to the folder — the
filename is the trigger (e.g. `dance.gif` → `:dance:`; animated GIFs
animate) — then restart. Size is adjustable on the Chat display page
(**Emoticon size**, 25–400%). Emoticons only render in Gusto bubbles; the
native chat window still shows the `:name:` text.

The Windows package also includes `Install-Gusto.ps1`, which checks the plugin hash and backs up an existing plugin. See [Windows installation](docs/windows.md).
Replacing an ASI while the game runs only stages the update; restart to load it.
The plugin uses Windows system DLLs and embeds its meshes. Players do not need
Blender, Python, a compiler, or a separate GCC/C++ runtime installation.

### Windows startup and release builds

Use the supported 32-bit RoF2 client and put `GUSTO.asi` beside the
`eqgame.exe` your shortcut actually launches. With EverQuest closed, back up
the installed ASI before replacing it. Use the existing compatible 32-bit ASI
loader, restart EverQuest, then enter `/gusto version` to verify the plugin.

If Gusto starts but reports a client-validation failure, run
`python tools/verify_rof2.py "C:\path\to\rof2\eqgame.exe"` from the source
checkout. A passing result confirms the file on disk. The older validator
can still fail at startup with `UnexpectedImageBase` when Windows relocates
the executable. In a Windows reproduction, the verified client loaded at
`0x00900000` instead of its preferred `0x00400000`. A local build initialized
successfully after allowing the mapped PE header's image base to match
either the preferred base or the actual module address. The client version and image size checks still apply; executable and graphics
file hashes no longer gate startup or installation. This startup test did not require
changing Defender or Windows exploit-protection settings.

For a native Windows build, put CMake, Ninja and the 32-bit MinGW-w64
toolchain on PATH, then run from the source checkout:

```powershell
cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win32 --target gusto gusto_early_loader
```

The outputs are `build-win32/GUSTO.dll` and `build-win32/dinput8.dll`.
The build also copies the chat-bubble emoticon pack to
`build-win32/gusto-emoticons` (from `assets/emoticons`); ship that folder
beside `eqgame.exe` alongside the plugin.
Distribute the first as `GUSTO.asi`; install both beside `eqgame.exe` to enable
Vanguard's server-select hook. Building or loading only the ASI starts Gusto too
late to change the initial server list. For a public update, commit
the source fix first, bump `VERSION`, then rebuild and test that version on
Windows. Publish the versioned Windows ZIP and its matching SHA-256 as
release assets, and update the download links above. The Windows x86 download above includes the startup and `/gusto` command
registration fixes for relocated Windows clients.

The Windows x86 package is built from beta.3 with both relocation fixes. The
separate Wine-tested packages are listed above.

### Vanguard AA tabs

The current Vanguard ASI adds native support for five tabs in RoF2's
Alternate Advancement window. The server's AA types 1–5 appear under
General, Archetype, Class, PoP Advancement, and PoP Ability. The standard
Train and Hotkey buttons and list filters work with the fifth tab.

With EverQuest closed, install the current `GUSTO.asi` beside `eqgame.exe`
and use the included early loader. Run the [AA layout installer](tools/install_aa_tabs.py)
with Python 3.9 or later to update your existing UI:

```sh
python3 tools/install_aa_tabs.py /path/to/rof2
```

Pass `--skin <name>` for a custom UI with its own AA window. The installer
keeps the existing layout and saves the first version it replaces as
`EQUI_AAWindow.xml.gusto-aa.bak`. Restart EverQuest and open Alternate
Advancement to see the new tabs. The fifth tab needs both the updated ASI
and the fifth page in the active UI. On non-Vanguard servers, tab contents
depend on the AA types sent by the server.

## Features

| Feature | Included controls and behavior |
| --- | --- |
| Minimap | Hailstone Midnight-style circular map, zone geometry and labels, heading rotation, height filtering, zoom and adjustable arrow sizes. Player arrows use distinct colors; pets use light brown arrows. |
| External map | Independent resizable map window that can be dragged to another monitor. |
| Combat floats | Damage, misses, large hits and healing floats with filters and size controls. |
| Overhead bars | HP, mana and stamina controls with independent sizes/colors and optional RPG frames. NPCs/pets show HP only and require a visible model; other players' mana is limited to known group data. On dual-core machines (≤2 processors) bars are automatically capped nearest-first — self/target/group always shown — and NPC bars limited to 50 units. |
| Nameplates | Con colors, pink target highlighting, brackets, attack flashing, EverQuest-style pet owner labels, and a ground target ring (red while attacking). |
| Assist bar | Target-of-target name + HP bar inferred from combat packets (`/assistbar`), assist/defend modes. |
| Raid bars | Class-priority or by-group raid HP grid (`/raidbars`) with threshold/always/never/filter class lists and optional click-to-target. |
| Tagging | Native labels and 3D arrow/stop/paw markers; local, group, raid and channel exchange using `GUSTOTAG` messages and `Gt...` channel names. |
| Death / feign death | Original extruded ghost and jester meshes; rising/fading effects, color/size controls, and native skeleton laugh for player feign death. |
| Camera | Optional orientation smoothing, FOV, zoom and native camera-mode controls. |
| Named pipes | Outbound Zeal-compatible JSON snapshots through `gusto_PID`, with an optional `zeal_PID` alias. |
| Bank | 32 regular and 8 shared slots through native RoF2 hooks and matching UI files; requires server support. `/gusto bank` reports hook status. See [bank setup](docs/bank.md). |
| Native keybinds | Slow Turn Left, Slow Turn Right and Toggle All Bags in EverQuest Options → Keys. |

The settings menu has Map, Combat, Bars, Nameplates, Camera, Tags, Death / FD,
Pipes, Chat and Colors pages. Slow turn and bag keybinds use the native game options.
Settings persist in `%LOCALAPPDATA%\Gusto\hud.ini` inside the active Windows/Wine
profile. Updating the plugin preserves those settings.

Hold a single click on the minimap to preview the larger map. Double-click and
hold to move the minimap. Ordinary menu clicks do not take ownership of the cursor.
Zone `.txt` map files belong in the game client's `maps` directory; maps are not
bundled with Gusto.

## Useful commands

```text
/gusto
/gusto version
/gusto status
/minimap on
/minimap external
/fcd on
/camera on
/tag status
```

See the detailed guides for complete commands and settings:

- [HUD, map, combat, bars and camera](docs/hud.md)
- [Tagging and chat channels](docs/tagging.md)
- [Death/feign-death effects and artwork](docs/life_effects.md)
- [Named pipes and example reader](docs/pipes.md)

## Compatibility and beta status

RoF2 memory layouts are still required. Modified executables are accepted without
an exact file hash match; startup checks the PE architecture, version and image size
before installing hooks. Removing a file hash restriction does not add support for
other client versions. `tools/verify_hud.py` checks the expected client and
graphics DLL hashes plus the native code anchors used by these features.
MacroQuest and compatible existing entry-JMP hooks can be chained; unrecognized
patches are rejected.

Live testing has confirmed 3D tag visibility, controller keyboard delivery,
sustained stick movement, button remapping and mouse-click mapping under Wine.
The latest NPC/pet bar change draws in the world-complete render stage before
the label/UI pass; automated occlusion tests pass, but **live wall/tree occlusion
still needs confirmation**. Physical Windows hardware, server-channel
interoperability and broader device-reset coverage also need further testing.

Some resource values and pipe fields depend on what the client knows. The pipes
export snapshots; they do not accept inbound game commands. See the guides for
field coverage and implementation limits.

## Build from source

Requirements: CMake 3.20+, a C++20-capable 32-bit Windows toolchain, and Windows
SDK/MinGW headers. On Linux with MinGW-w64:

```sh
cmake -S . -B build-win32 -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw32-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-win32 --target gusto gusto_early_loader -j4
```

The win32 build is the sole source for the plugin binary: the outputs are
`build-win32/GUSTO.dll` (distributed as `GUSTO.asi`, also committed at the
repository root) and `build-win32/dinput8.dll` (the early loader). The
separate `build/` directory is retained only for the Wine test executables
below. `VERSION` is
the source of the semantic version used by CMake, `/gusto version`, Windows file
metadata and release filenames.

The repository includes safety, tagging, HUD, controller, life-effect and pipe
tests, plus opt-in Wine/D3D9 preview and runtime smoke targets. For the graphical
and runtime checks:

```sh
cmake --build build --target gusto_hud_preview gusto_life_preview gusto_windows_runtime_smoke -j4
```

Run Windows test executables on Windows or in an **isolated** Wine prefix. The
HUD preview uses synthetic data and requires a working D3D9 display. Full source,
original Blender/SVG artwork, runtime meshes, packaging tools and third-party
notices are included; proprietary game executables and map packs are not.

After building and generating the preview PNGs, package the current version:

```sh
python3 tools/package_hud.py
python3 tools/package_windows.py
```

## License and credits

Gusto is distributed under the [GNU General Public License v3](LICENSE).
Thanks to Zeal, MacroQuest/eqlib, Hailstone and nlohmann/json. Attribution and
upstream licenses are preserved in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## November 2026 Development Updates

### Mercenary Expansion

GUSTO expands the RoF2 mercenary management interface to support
up to **100 mercenary entries**.

- Expands the mercenary list and selection loops.
- Updates the hardcoded capacity-label maximum to 100.
- Includes an expanded Mercenary Management UI layout.
- Applies version-validated client patches without modifying eqgame.exe on disk.

The expanded mercenary list has been tested in-game with 100 entries.

### Bank Expansion

GUSTO includes bank expansion functionality and custom UI layouts.

- Custom Bank, Big Bank, and Inventory XML layouts.
- Dedicated bank expansion implementation.
- Bank expansion safety tests.
- Additional documentation in docs/bank.md.

### Automatic UI Generation

The CMake build generates the expanded mercenary UI XML:

    build/rof2/uifiles/default/EQUI_MercenaryManageWnd.xml

The generated file must be installed into the active EverQuest UI directory.

### Windows and Wine

GUSTO supports the validated 32-bit RoF2 client on compatible
Windows and Wine environments.

Build using:

    cmake --build build/rof2 --parallel 4

The project includes Windows packaging and installation scripts.

### Testing

The GUSTO safety test suite passes with zero failures under Wine.

Bank expansion tests are also included in the source tree.

### Repository Contents

Release ZIP archives, local backups, build outputs, and third-party
Zeal source directories are excluded from new Git commits.

Previously committed archives may still exist in Git history.
