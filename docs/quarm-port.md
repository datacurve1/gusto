# Gusto → Project Quarm port

Target: Project Quarm (TAKP Titanium client, `eqgame.exe` PE timestamp
2002-12-04, SizeOfImage `0x453000`, preferred base `0x400000`, SHA256
`41585afe85f419d57d6ff8a43681cbf7b030a227b8ba0c76e8f3a276d2b81012`;
verified against `~/TAKPv22/eqgame.exe`). Reference for every address and
struct offset below is the Quarm Zeal source (CoastalRedwood/Zeal), cloned
in `../zeal-ref` — Zeal itself does no PE validation, it hardcodes VAs.

This fork (`port/quarm` branch in `gusto-quarm/gusto`) diverges from the
RoF2 Gusto in `~/gusto`, which stays untouched.

## Source-of-truth policy: Zeal first

For Quarm, the Zeal source in `../zeal-ref` is the source of truth for
most features: addresses, struct layouts, coordinate transforms, render
and input hooks, and feature behavior/defaults. Precedence when sources
disagree:

1. **Zeal (Quarm)** — client memory layout and any feature Zeal implements.
2. **Explicit Gusto behavior** the user asked for on Quarm (Crosstalk
   relay/`/ct`, Gusto Chat tabs and per-tab Main Chat filtering, chat
   bubbles/external map window, target-ring heading-lock default,
   `>>Name<<` selected-target marker).
3. **RoF2 Gusto code** — only as the starting point to adapt, never as
   evidence for a Quarm offset or convention. RoF2 offsets left in shared
   code are bugs to remove as they are found, not fallbacks.

Retained Gusto deviations from Zeal: the PE-timestamp/SizeOfImage
validation gate (Zeal hardcodes VAs with no validation), Gusto's settings
file/menu, and the ProcessMouseEvent suppression while Gusto UI owns the
mouse (ZealCam will reconcile this with Zeal's ProcessMouseAndGetKey).

### Parity audit

Aligned to Zeal: Entity/spawn/group/raid snapshots (incl. the Y,X
position order and 0..512 heading), map transforms and bundled maps,
nameplate status/class/con colors and target marker, autoattack byte
(`0x7F6FFE`) and blink fade, player-corpse identification, pet-owner
lookup/sweep, FOV via `t3dSetCameraLens` + CameraInfo sync, full
ZealCam (smoothing/sensitivity, DoCamAI override, wheel zoom, cam-lock,
left-pan cursor, auto-follow, F9 toggle filtering, click-through,
left-click-con, dampen-levitation), target-ring
terrain grounding/height/cone layering, NPC/pet overhead HP-bar
eligibility (`is_hp_updated`: target and self/group pets only),
named-pipe snapshot reads (Entity/GroupInfo/RaidInfo/PetID/autoattack),
pipe message generation ported from Zeal `named_pipe.cpp` main_loop
(raid/group/player + appearance/target-equipment; label/gauge arrays
from the client's native GetLabel/GetGauge exactly as Zeal's labels
hook fallthrough, with Zeal's label-29 clear, buff meta ticks, and
exp/tick gauge overrides; death/spell/consider packet writers and
auto-consider via the HandleWorldMessage hook; Tick chat messages;
item writes from Gusto's item tip; Gusto transport with identical
envelope retained), native buff-window timers/recast tooltips and
buff click-through (`ui_buff.cpp`), melody (`melody.cpp`), and the
helm manager (`helm_manager.cpp`: `/showhelm` toggle, WearChange
packet gating/canonicalization, Velious racial helm materials,
`/showhelm` zone sync), spellsets (`spellsets.cpp`: `/spellset`
save/load/delete/list against per-character `<Name>_spellsets.ini`
(Zeal-file compatible), delayed memorize queue via FinishMemorizing/
FinishScribing detours, native context-menu spell picker on empty-gem
right-click and spellset menu on spellbook-button right-click with
the ContextMenuManager null-check patch; Save/Delete prompts use the
Gusto adv input instead of Zeal's InputDialog window), the Zeal bind
registry (`binds.cpp` operand patches + InitKeyboardAssignments
detour) registering Toggle-all-containers (cmd 215, `utils.cpp` with
`/locktogglebagslot`) and SlowMoveRight/Left (cmds 223/224,
`player_movement.cpp` slow-turn clamps consumed in the movement-bind
handler). ItemDisplay + mouseover tooltips (`item_display.cpp`/
`mouseover_display.cpp`: 5-window pool + dedicated tooltip window,
SetItem/SetSpell detours with enhanced text from embedded
`spell_info.txt`, alt-click routing, `/spellid`, `/mouseover`
auto-fit tooltips with native-hover suppression), spell effects
(`spell_effects.cpp`: `/spelleffects`/`/spellfx` nosprites sprite-crash
patch at `0x52CBB1`, bard-song effect modes 0-3, global/buff/heal
classic-vs-default modes, per-spell overrides persisted to
`zeal_spell_effects_override.ini`; settings in hud.ini + Misc menu
"Spell effects" rows), autofire (`autofire.cpp`: `/autofire`/`/af`
ranged auto-fire with fault-message suppression via the
`game_str.cpp` GetString detour at `0x550EFE` (len-5 steal), drag-string
replacements, combat-music selection; Misc toggle), bandolier
(`bandolier.cpp`: `/bandolier`/`/band`/`/bd` save/load/delete/list/bag
sets in per-char `<Name>_bandolier.ini`, cursor-mediated swap steps via
Zeal's `swap_inventory_slot_items_through_cursor` port; Misc preferred-bag
row), single-click give (`npc_give.cpp`: `/singleclick` toggle/bag,
Shift/Ctrl pickup auto-move to give/trade/tradeskill windows, trade
logging via QtyPickupItem/MoveMoney/MoveItem detours), right-click
equip/clicky (`equip_item.cpp`: CInvSlot_HandleRButtonUp detour,
RightClickToEquip bag-swap with Shift/Ctrl destination selection,
ClickFromInventory + UseAltForClicky via the melody clicky path).
group window (`ui_group.cpp`: `/sortgroup`/`/sg` alpha sort + member
swap, optional raid-class gauge colors via GroupUpdate/PlayerProfile/
ZoneSpawns packets and the CRaidWnd_SetClassColor detour), bank money
labels (`ui_bank.cpp` change logic polled on money-tuple change while
the bank is visible), hotbutton `/timer` (`ui_hotbutton.cpp`:
DoHotButton/SetCheck detours hold a button visually pressed for a
decisecond duration), hide empty bag slots (`ui_hide_fake_slots.cpp`:
container sub-slots past bag capacity hidden via SidlWnd::show,
refreshed on pack-slot clicks, 0x4031 packets, and zone-in), classic
music (`music.cpp`: MusicManager_Play/Set detours remap combat track 2
to classic tracks 2500-2521; Play trampoline uses a second-stage rel32
fixup for its rel8 entry jump), raid moves (`raid.cpp`:
`/raidmove|/rm`, `/raidpromote|/rp`, queued `/raidmoves` at 1/s with
echo-hidden `#raidmove/#raidpromote` says, free-for-all loot-type
notice + options byte patches), chat leftovers (`chat.cpp`:
`/zealinput`, `/autoconsent`, `/classicclasses` level-threshold byte,
`/autoraidinvite` password tell trigger, `/optchat` rs/gs/rsgs,
`/loc noprint`, `/log` text, `%mana/%hp/%loc/%th` percent
replacements via the DoPercentConvert detour), bind expansion
(`zeal.cpp` registry 211-255: cycle/toggle-last-two/reply-target, pet
commands via IssuePetCommand, AutoFire bind, corpse targeting, map and
nameplate toggles mapped to Gusto settings, merchant Buy/Sell stack,
tell-window closes, loot-target, native assist/range-attack calls,
AutoInventory; 211/212/229/237-241 registered as no-op stubs like
Zeal's), physics rate limits (`physics.cpp`: ProcessPhysics capped at
60fps for self with frametime fixup at 0x7D01DC, per-spawn
MovePlayer 60fps gate, levitation fall multiplier operand;
`patches.cpp` was already fully ported in ZealApplyClientPatches),
page-10 binds (`page10_binds.cpp`: hotbar page-10 press via temporary
page swap around ExecuteCmd, social page-10 lines from the char ini
with /pause delays), output files (`outputfile.cpp`:
`/outputfile|/output|/out` inventory/spellbook/quarmy (CRC32-checked)/
raidlist exports, #popflags capture with optional chat hiding, camp
export via GameCamp detour with auto-sit/dismount), chatfilter suppressions (`chatfilter.cpp` subset:
missed-note, non-group fizzle and other-pet message suppression at
Gusto's three chat suppression sites, lifetap-feeling level byte;
extended channel-map routing not ported), inspect alt-click
(`ui_inspect.cpp`: shared InvSlotWnd LButtonDown hook scoped to
inspect-window children, item name->id lookup in an embedded copy of
Zeal's item table, view request via OP_ItemLinkResponse), /shownames raid (`nameplate.cpp`
subset: separate shownames level while in raid with cache/restore on
raid transitions, extended-nameplate gate), QuarmChar-Exporter
(`#export [account|local [name]]`: rich local export with currency
breakout, keys section, all 74 skills, all 228 AAs, spellbook, client
flags, tiered `#popflags 1-5` + `/keys` chat capture, and the
server-shaped Vanguard importer upload via WinINet; ported from the
standalone .asi in ~/sus/source/QuarmChar-Exporter — remove that .asi
from the game folder so #export resolves to Gusto). Rendering
layers:
Gusto Chat/menu draw in the BeginScene world pass clipped (CPU
triangle clip) by visible native window rects so native windows
occlude them like Main Chat; overhead bars, chat bubbles, tag text
and floating damage are depth-tested against scene geometry.

Not yet Zeal-aligned (backlog, in rough priority order):


- Assist-bar rendering uses Gusto's canvas (Zeal uses bitmap sprite
  fonts); inference/request machinery follows `assist_target.cpp`.
- Floating-damage rendering/colors use Gusto's canvas palette (Zeal
  uses sprite fonts + options palette indices 32–40); sources follow
  Zeal (ReportSuccessfulHit damage + HPUpdate heals).
- Nameplate white attack-flash is Gusto's own toggle layered over
  Zeal's blink fade (both in Nameplates menu).

## Key structural differences

| Area | RoF2 (Gusto today) | Quarm/Titanium (Zeal) |
|---|---|---|
| Render API | Direct3D 9 (`EQGraphicsDX9.dll`, render obj `+0x16C0` matrix, device `render+0xF08`) | Direct3D **8** via `eqgfx_dx8.dll`; device ptr at `eqgfx_dx8.dll+0xA4F92C`; EndScene vtable[35] hook after `CDisplayInitDDraw` |
| Spawns | `SpawnManager` list, `PlayerClient` separate from spawn | One unified `Entity` (0x160 bytes); list head `*(Entity**)0x7F9498`, `Next +0x7C`; O(1) lookup `EntityIdArray` at `0x78C47C` (5000 entries) |
| Self/target | `LocalPlayer 0xDD2630`, `Target 0xDD2648` pointer vars | Self `0x7F94CC`, Controlled `0x7F94E0`, Target `0x7F94EC` pointer vars |
| Zone | `ZoneInfo` in EverQuestInfo `+0x2D8` | `GAMEZONEINFO` direct at `0x798784` (PlayerName `+0x0`, ShortName `+0x40`, LongName `+0x60`) |
| Mana/buffs | PcProfile fields + max-mana fns | `Entity->CharInfo (+0x88)` → `GAMECHARINFO`: Mana `+0x9A`, Stamina (inverted) `+0x135E`, Buffs `+0x264` (15) + `+0xDF2` (15 more); max mana fn `0x4B9483`, cur mana fn `0x4B9450` |
| Chat out | DspChat `0x51F1A0` `__fastcall(self,_,msg,color,log,percent)` | `dsp_chat` `0x537F99` `__thiscall(GameClass*,char*,short,bool)` via `*(GameClass**)0x809478`; per-window `AddOutputText` `0x4139A2` |
| InterpretCmd | `0x51FCE0` custom trampoline | `fn_interpretcmd 0x54572F`, hook `InterpretCommand(int,int,Entity*,const char*)` |
| Projection | Matrix at render `+0x16C0` | None stored — build from `CameraInfo` (ptr var `0x63B928`): Position `+0x08`, Heading `+0x14`, Pitch `+0x18`, FOV `+0x20` (**0.5×** engine fov), Aspect `+0x24`; or live D3D8 transforms via `GetTransform` (Zeal `WorldToScreen`) |
| NPC HP | Raw HP | `Entity.HpCurrent` is **percent** for NPCs, raw HP for Players |
| Validation | Date/time strings + SizeOfImage | None in Zeal (hardcoded VAs); Gusto port validates PE timestamp + SizeOfImage instead |

## Entity layout (Zeal `game_structures.h:1294-1379`)

Name `+0x01` (30), ZoneId `+0x44`, Position `+0x48` (Vec3; memory order
Y,X,Z per Zeal — Gusto snapshots relabel to X=`+0x4C`, Y=`+0x48` so its
`(-x,-y)` minimap conversion matches Zeal's `(-Position.y,-Position.x)`),
Heading `+0x54` (float, already 0..512 per turn as Zeal uses it), Next
`+0x7C`, ActorInfo `+0x84`, CharInfo `+0x88`,
SpawnId `+0x94` (WORD), PetOwnerSpawnId `+0x96`, HpMax `+0x98`,
HpCurrent `+0x9C`, GuildId `+0xA0`, Type `+0xA8` (0 Player, 1 NPC,
2 NPC corpse, 3 Player corpse), Class `+0xA9`, Race `+0xAA`, Level `+0xAD`,
Height `+0xF0`, LastName `+0x12C`, GuildStatus `+0x14C`.
Head position: Position + Height (or `ActorInfo->DagHead->Position`,
`GAMEDAGINFO.Position +0x7C` — Zeal nameplates project from DagHeadPoint).

## Hook/function addresses (Zeal Quarm)

From `game_addresses.h` / `game_functions.h`: Self `0x7F94CC`, Target
`0x7F94EC`, EntListPtr `0x7F9498`, EntityIdArray `0x78C47C`, ZoneInfo
`0x798784`, GroupInfo `0x7912B0` (direct; Names `+0x05`, EntityList
`+0x148`, LeaderName `+0x15C`), RaidInfo `0x7914D0` (members `+0x48`,
stride `0xD0`), Display `*(0x7F9510)`, WndManager `0x809DB4`, Windows
`0x63D5CC`, CameraInfo ptr-var `0x63B928`, ViewActor ptr-var `0x63D6C0` (its
`Entity` back-pointer `+0x60`), in_game `0x798550`, key maps `0x7CD84C` /
`0x7CDC4C`, guild names table `0x7F9C94` (512 × 0x60).

Functions: dsp_chat `0x537F99`, AddOutputText `0x4139A2`,
MsgNewText `0x4E25A1`, chatPrintChat `0x524CA2` (replace-call),
fn_interpretcmd `0x54572F`, fn_executecmd `0x54050C`, GetPlayerFromName
`0x5081DB`, GamePlayer ctor `0x506802` / dtor `0x50723D` (spawn callbacks),
CDisplayInitDDraw `0x4A5171`, CDisplayCleanUpDDraw `0x4A954B`, Render_World
`0x4AA8BC`, DrawWindows `0x59E000`, MainLoop `0x5473C3`.

## Staged plan

1. **Stage 1 (this commit)** — validation (PE timestamp `1039031929` +
   SizeOfImage `0x453000`), `addresses.hpp` globals from Zeal, snapshots
   (`client_state.cpp`) from Entity/GameZoneInfo/CharInfo. Builds clean;
   no hooks yet, so nothing runs in-game.
2. **Stage 2** — spawn enumeration (`RefreshHudSpawns` rewrite on
   Entity list + ID array), self resources (CharInfo mana/stamina/buffs),
   group/raid from GroupInfo/RaidInfo globals.
3. **Stage 3** — rendering: D3D8 device acquisition (`eqgfx_dx8+0xA4F92C`),
   EndScene hook after CDisplayInitDDraw, Canvas port
   (`IDirect3DDevice9` → `IDirect3DDevice8`, viewport/matrix from live
   transforms like Zeal `WorldToScreen`), minimap/bars/nameplates/ring.
4. **Stage 4** — chat: dsp_chat/AddOutputText hooks, InterpretCmd hook,
   adv-chat skin (TAKP `EQUI_Templates.xml` shape differs — verify),
   chat bubbles, tags (spawn/despawn callbacks replace RemoveSpawn hook).
5. **Stage 5** — drop or stub RoF2-only features: mercenary UI (no
   mercenaries on Quarm), AA-tab code patches (Titanium AA window is
   native), bank expansion patches, server-select early loader
   (TAKP loads ASIs via Miles `mss32` like Zeal; `dinput8` early loader
   also viable since eqgame imports it directly), Vulkan-era
   hailstone sibling (ignore).

## Open questions to verify in-game

- Entity Heading direction on the rotating minimap (units are already
  0..512 per Zeal; verify the rotation sign in-game).
- `ChatWindowManager`/`WindowManager` focus offsets for native-window
  hiding (chat_input.cpp) — Zeal `game_ui.h` CXWndManager layout needed.
- `EverQuestInfo` equivalent (attacking byte, graphics engine ptr) —
  may not exist on Titanium; features reading it stay inert until mapped.
- eqw.dll/eqgame.dll split (2026 Quarm builds): Zeal supports both legacy
  exe and new split; Gusto port targets the legacy `eqgame.exe` in
  `~/TAKPv22` first.
