# Changelog

## Unreleased

- Advanced chat window ("Gusto Chat", on by default; toggle on the Chat page or `/gusto chatwindow`): an EQ-skin framed chat window (gold title banner with pointed caps, centered label, Minimize-to-bar and Close at the right, Clear button, bottom-right resize grip) mirroring the native chat log with channel filter chips (Say/Tell/Guild/Group/Public/Emote/Other), clickable item links, dialog phrases, URLs and sound files. Its own input box suppresses game hotkeys while focused (native edit-box focus + keyboard-hook swallow), Enter sends and returns keyboard control, clicking anything outside the window releases focus, and position/size/opacity (`AdvChat*` in `hud.ini`, menu slider 20-100%) persist. The window auto-hides the native "Other Chat" window while enabled (restored when toggled off). Scrolling works by mouse wheel, Shift+Up/Down, arrow buttons, and dragging the scrollbar thumb (track clicks page); it only follows new lines to the bottom when already at the bottom. Long typed input scrolls horizontally inside the box, and the chip row wraps instead of overflowing when the window is narrow.
- Soundboard: 135 short clips bundled in `assets/sounds` (copied to a `gusto-sounds` folder beside `eqgame.exe` by CMake, one-word lowercase filenames). Type `snd:<name>` anywhere in chat (hyphenated forms match too) or a full filename token: it renders as an emoticon-sized play button (button only for `snd:`/`:name:` forms, button + filename for `*.mp3`) and clicking plays it locally for each viewer who has the pack. The Sounds chip opens a scrollable panel of every clip; clicking a clip previews it and inserts `snd:<name>` at the chat-bar cursor. Own `/say` echoes of a lone sound (quoted by EQ as `'snd:name'`) are recognized. `/gusto sounds [page|filter]` lists clickable filenames; posts from the adv bar work immediately after login via a fresh-login fallback in `SubmitHudCommand`.
- Emoticon picker: the Emotes chip opens a scrollable grid of the bundled emoticon images (animated frames preserved); clicking one inserts `:name:` at the chat-bar cursor. `/gusto emoticons [page|filter]` lists `:name:` tokens that render as images in the advanced chat window.
- Chat bubbles for `/say` lines within 20 units (comic card/tail, depth-occluded by walls, 4 s hover-paused lifetime, scrollable 5-line window with scrollbar when needed): item links render inline (hover shows a decoded tooltip, click posts the native link), NPC dialog brackets render as one orange phrase and clicking sends the keyword via `/say` (body-click sends the first option when present, hail otherwise); `/me` emote bubbles use the same comic style. Bubble size/color/font-color are adjustable on the Chat display page.
- Bubble emoticons: `:name:` tokens in `/say` text render inline images from a `gusto-emoticons` folder beside `eqgame.exe` (`.gif`/`.png`/`.jpg`/`.bmp`; animated GIFs keep their frames/delays; unknown names stay literal text). A 244-file starter pack (122 animated / 122 static: party parrots, Pepe family, viral memes, standard Twemoji faces, and 19 waving country flags) is bundled in `assets/emoticons` (per-file sources/licenses in its README) and copied to the build output by CMake. `/gusto emoti [filter]` lists loaded triggers; size is adjustable via Chat display > Emoticon size (25–400%).
- Mercenary display fixes: `(M)` is filtered from the chat log/display, nameplates and the assist bar; raid bars show actual mercenary NPC health (matched by cleaned base name, trailing `000`s hidden) and are draggable by their grip; the exp-rate/tick panel is separate and draggable; the expanded map stays open across zoning when selected; with status+class nameplate toggles both on, class colors take over nameplates except AFK/LFG/grouped/raided other players keep status colors, and NPC con colors are unaffected by the status toggle.
- Single-core micro-optimizations: coarser minimap cache quantum (vertex rotation/translation keeps motion smooth), life-sample early-out when death/FD features are off, allocation-free consent-tell tail check.
- Gamepad support removed entirely (menu page, backends, capture wizard, `PerfTuning.gamepadPollMs`); it was the prime freeze suspect on the HP laptop (caps probing against phantom devices). Existing `[Gamepad]` ini settings are ignored and left untouched.

- Add adjustable player-bar layer (under/over native UI; under by default) covering all player bar stacks, and extend bar range by camera zoom distance so bars stay attached when zoomed out.
- Draw tag text with the tag icon (larger font, under the icon) instead of inside the nameplate sprite; lift bar stacks above tag icons so bars never cover them. Pet bars clear the owner-name line.
- Make the expanded map fully transparent (zone lines/labels/arrows only, no panel or captions).
- Add raid-player map arrows (client raid roster by name, cached) and exclude enemy/NPC pets from map arrows (friendly pets only).
- Lower the remote heal-float threshold from 5% to 2% of maximum HP.
- Performance: completion-based spawn/nameplate sweeps, cached InGame/zone/group/raid/tag snapshots, minimap vertex caching, bulk spawn/actor/pipe reads, reused D3D state blocks merged to one world-pass capture, throttled gamepad/pipe/UI-cleanup polling, batched string reads, and atomic client-state lookups.
- Zeal ports: target-of-target assist bar (`/assistbar`, packet-inferred assist/defend), raid HP bars (`/raidbars` with class priority/threshold/always/never/filter lists, group mode, and click-to-target), a ground target ring (red while attacking), and outgoing-chat `%` replacements (`%n`, `%h`, `%loc`, `%th`, `%t`). All persist in `hud.ini`; `/gusto status` reports their state.
- Zeal chat batch: `/timestamp` modes in the existing chat-display detour (after tag-protocol filtering), `/triggers` countdown timers (`<character>-Triggers.txt`, Add/Refresh/Clear, full-match regex, first match wins), tell/group-invite mail sound, and Tab/Shift+Tab tell-name completion in the chat edit box (tell history + raid/group/zone candidates).
- Abbreviated chat (`/abbreviatedchat`, `/abc`): Zeal `[prefix] [Sender]: msg` rewriting with mode 1 (chat only) / 2 (chat+log), `/random` two-line roll pairing (first line suppressed), and a RoF2 channel-phrase pre-pass (`says to your party` etc.). Class chat colors (`/classchatcolors`, `/clc`) wrap known player names in STML class-color tags (fixed color table; relies on RoF2 STML chat rendering).
- Target ring rebuilt to match Zeal: flat annulus (10u outer / 50% inner) in con or target color with transparency, cone walls, auto-attack fade pulse, hidden on self by default, five procedural styles (classic/dashed/arrows/dots/double), heading-matched or slow rotation, and user `.tga` textures from a `targetrings` folder (`/targetring texture <name>`). Includes fixes: class colors now wrap only the speaker name on speech lines, and abbreviation only rewrites known-player lines (NPC dialogue untouched).
- Live-test fixes: ring grounded at spawn feet (no longer floats up the model), Zeal's 18 ring TGAs bundled (`assets/targetrings`, installed beside `eqgame.exe`), tell sound falls back to always-loaded global/UI waves and a generated WinMM WAV (mail/theater assets are zone-bank resident only), with playback diagnostics in `/gusto tellsound status`, a test blip on enable (command and menu), and tell detection that tolerates STML-wrapped sender names.
- Menu cleanup: new Chat page (display + sounds sections), section headers on Combat/Chat, Combat page slimmed to combat text and overlays.
- Player nameplate colors in Zeal's priority order (PvP/AFK/LFG/group/raid/guild/adventurer from client status fields) plus optional class tinting, through the existing sprite tint path.
- New **Colors** menu page: every Gusto nameplate tint (player status, per-class, NPC con/target) is cyclable with live swatches, persists in hud.ini, and can be reset to Zeal's defaults.
- Smoother minimap movement: cached zone lines translate by the exact player delta between rebuilds, and player/pet arrows extrapolate between spawn snapshots (velocity-capped, teleport-safe).
- Zeal consent set: `/consentclerics|monks|rogues`, `/tellconsent` (`/tc`, targeted or nearest player corpse), `/replyconsent` (`/rc`), plus optional auto-consent on "Consent me" tells from group/raid/guild members (Chat page, off by default).
- `/targetprevious` toggles between current and previous targets.
- Experience rate tracking (points/hour from the PcClient Exp field): `/gusto exp`, `/resetexp`, optional rate line under the minimap clock (Map page).
- Zeal `/sit on|off` (StandState-aware, native toggle otherwise).
- Floating combat text size cycler on the Combat page (75–200%).
- `/drag` autodrag (Zeal): auto-targets the nearest player corpse within 250 units and uses RoF2's native `/corpsedrag`.
- Buff timers and approximate tick bar, reimplemented safely: PcProfile EQ_Affect array sampled once per spawn refresh (no per-frame polling), 6-second tick durations, `/gusto buffdiag` for raw slot/tick diagnostics.
- Buff panel separated from the minimap to its own position (`/buffpos X Y`, or drag it with the mouse).
- Expanded map gains a windowed mode: movable/resizable panel with toggleable frame (frameless drags by its top edge); Gamepad page gains a clickable binding list. Texture rings render V-flipped to match Zeal at full opacity with no alpha (transparency applies only to cone walls), 3D tag text is now depth-tested against meshes/walls like NPC bars, the framed map window has an opacity slider, and class colors replaced by RoF2-native class tags in chat (`[WAR Bob]: …`) after a live test showed RoF2 chat renders `<c>` tags literally rather than coloring names; named sound assets are force-loaded via the client `WaveLoad` with the sound-manager gate byte temporarily cleared so the real sounds play. Texture rings render in their own colors (no con tint, full opacity); tell detection also fires on the raw ` tells you` substring and `/gusto tellsound status` reports the last line seen; tell/invite sounds are Zeal-style named choices (menu cyclers + `file` command, None = silent) with separate invite toggle; named client assets are force-loaded via the client's `WaveLoad` on first use (RoF2 lazy zone banks), with a per-sound synthesized tone only if loading fails.
- Single-core ultra-low tuning tier (8 bar stacks, 40-unit NPC range, 300 ms sweeps, 20-segment circles, coarser minimap cache, no external-map publishing while minimized) on top of the automatic dual-core (low-spec) tuning, no toggle: on machines with at most two logical processors, overhead bars are nearest-first capped (16 non-exempt stacks; self/target/group always shown) with NPC/pet bars limited to 50 units, the spawn sweep and external-map updates drop to 200 ms, minimap/external-map lines are culled before projection (minimap unchanged visually, external window pauses while minimized), circles use 32 segments, and the controller polls at 30 Hz — never while disabled. The Bars maximum-distance slider now reaches 10 units for melee-only bars. `/gusto status` reports `perf=`, `cores=` and `maxBarStacks=`.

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
