# Changelog

## Unreleased

- Add adjustable player-bar layer (under/over native UI; under by default) covering all player bar stacks, and extend bar range by camera zoom distance so bars stay attached when zoomed out.
- Draw tag text with the tag icon (larger font, under the icon) instead of inside the nameplate sprite; lift bar stacks above tag icons so bars never cover them. Pet bars clear the owner-name line.
- Make the expanded map fully transparent (zone lines/labels/arrows only, no panel or captions).
- Add raid-player map arrows (client raid roster by name, cached) and exclude enemy/NPC pets from map arrows (friendly pets only).
- Lower the remote heal-float threshold from 5% to 2% of maximum HP.
- Performance: completion-based spawn/nameplate sweeps, cached InGame/zone/group/raid/tag snapshots, minimap vertex caching, bulk spawn/actor/pipe reads, reused D3D state blocks merged to one world-pass capture, throttled gamepad/pipe/UI-cleanup polling, batched string reads, and atomic client-state lookups.

## 1.1.0-beta.5

- Bind mercenary hotkeys to the owned mercenary across roster reordering. Use a Mercenaries window hotkey when the selected entry is ambiguous.
- Suppress the New Beginnings Quest Journal popup, the level-5 Origin tutorial, and the Leadership Abilities window.
- Display the matching RoF2 spell icon alongside floating spell damage.

## 1.1.0-beta.4

- Add five native RoF2 AA tabs for Vanguard's General, Archetype, Class, PoP Advancement, and PoP Ability groups.
- Add a UI installer that extends the existing AA window and keeps a backup.

## 1.1.0-beta.3 — 2026-11-10

- Hide HP bars for race 240 (Teleport Man / TPN_ACTORDEF) placeholder NPCs. Read-only live Nexus diagnostics identified Scion, Mystic Voice, spire and trap helpers that reported visible actor state despite having no visible body.

## 1.1.0-beta.2 — 2026-11-10

- Suppress NPC/pet health bars when the graphics actor has no model definition, is invisible or transparent, or is not visible in the current graphics frame. Exclude Invisible Man placeholder NPCs.

## 1.1.0-beta.1 — 2026-11-10

First semantic-versioned beta collecting the HUD development previews after 1.0.

- Add Hailstone-style minimap, external map window and player/pet heading arrows.
- Add damage/healing floats, individually styled resource bars, nameplate and camera controls.
- Add configurable death ghosts and feign-death jester effects with original editable artwork.
- Add Windows/Wine gamepad backends, two-stage keyboard/mouse mapping, held stick directions and pointer controls.
- Fix controller holds being canceled by ordinary key-down mode and normal focused UI buttons.
- Add outbound Gusto/Zeal named-pipe snapshots and an example reader.
- Include GUSTOTAG tagging and native 3D markers from the earlier tagging preview.
- Draw NPC/pet HP bars before the game's label/UI pass to retain world depth; live occlusion confirmation remains pending.
- Synchronize runtime, CMake, Windows metadata and package versions through VERSION.
- Include Windows installer, source, tests, original assets, checksums and attribution.

## 1.0

Native slow-turn and Toggle All Bags keybinds, compatibility checks and initial Windows/Wine package.
