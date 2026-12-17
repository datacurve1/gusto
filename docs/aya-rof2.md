# Aya for RoF2

A local port of `TAKPv22/uifiles/Aya7.50X_p2002_v1`. Aya artwork belongs to
its original authors. Generated artwork stays in build output.

## Current layout work

The visual reference is the user-provided `quarm.png`, compared with the
RoF2 screenshots in the workspace. Explicit conversions in `tools/aya_layouts.py`
now cover group, selector, player/target, spellbar, hotbars, buffs/songs, chat,
inventory and bags:

- Group: Aya's five horizontal member columns, original 120x38 HP bars,
  pet bars and decorations. RoF2 mana/endurance, voice, role and aggro controls
  occupy a footer in each column. Native member IDs and EQTypes are preserved.
- Selector: a compact strip with all 17 native actions, Aya button art and
  short captions. Native tooltips and action identities remain intact.
- Player/target: the original source HUD composition, including target/self
  bars, spheres and decorative panels, with the native target-buff container.
- Spellbar: Aya gem frames and side artwork extended to all 12 native gems.
- Hotbars: Aya square buttons, circular bag shortcuts and weight footer,
  preserving 12 buttons per bar, all ten bars and native page controls.
- Buffs/songs: Aya presentation with all 42 native long-buff and 20 song slots.
- Chat: source output/input styles and textured frame treatment.
- Inventory: Aya's illustrated portrait, right-hand flat tabs, original
  currency/button arrangement and circular equipment backgrounds.
  Ammo is mapped from TAKP slot 21 to RoF2 slot 22; charm and power source
  occupy additional spaces. Ten general slots use Aya's 30-pixel bag art.
  The native stat tabs remain, with displaced legacy information on Details.
- Bags: Aya frame and slot art on RoF2's dynamic bag container. This preserves
  bag sizes instead of hard-coding TAKP's ten container-slot definitions.
- Compass: the Aya XP/AA/breath layout already confirmed working in-game.

Other windows are still at the earlier compatibility-port stage. They have not
all been converted to exact Aya layouts. The new explicit layouts have passed
offline checks but still require in-game visual and interaction testing.

`build/aya-layout-proof.png` is an offline layout proof using actual atlas art.
Its window borders and sample text are schematic; it is not a client screenshot.

## Install

Close EQ, then run in Konsole:

```bash
python3 /home/garrett/gusto/tools/install_aya_rof2.py
```

The installer stages and verifies the files, then replaces `uifiles/Aya-RoF2`.
It removes Aya test copies and backups without creating new install backups,
as requested. On the first install of a new explicit layout revision, it
clears saved geometry only for windows changed by that revision, and only in
character configurations currently using Aya. Revision 2 retains the existing
group and selector placement when upgrading from revision 1; it migrates the
new inventory/player/target/spellbar/hotbar/buff geometry. Other windows, settings and
characters using Default are preserved. Reinstalling the same revision leaves
newly adjusted positions intact.

This session cannot write directly to the Wine game directory. Enter the world
with Default first if recovering from an earlier failure, then use:

```text
/loadskin Aya-RoF2
```

Return with `/loadskin default`. If the client crashes, close it and run
`python3 /home/garrett/gusto/tools/recover_aya_rof2.py` before restarting.

## Checks

```bash
python3 tools/convert_aya_rof2.py --output build/new-aya/Aya-RoF2
python3 tools/verify_aya_rof2.py build/new-aya/Aya-RoF2
python3 tools/verify_aya_layouts.py build/new-aya/Aya-RoF2
python3 tools/preview_aya_layouts.py build/new-aya/Aya-RoF2 build/aya-layout-proof.png
```

Verification covers native control identities and bindings, reachability through
RoF2's typed page/layout references, all 33 inventory slots, nonoverlapping
equipment rectangles, native group footer controls, dynamic bag templates,
sprite dimensions, texture bounds and the one-time saved-geometry migration. The group draw-order check verifies
that cross-file backplates paint before the gauges. Hotbar checks cover pager
bounds, bag bindings and nested spell-icon placement.
The converter refuses an existing output directory. `--profile compass`
produces an isolated diagnostic skin.

The earlier crashing builds were withdrawn. XML declarations now use the
client's required double quotes, animation filenames are remapped explicitly,
native item/spell atlases remain intact, and zero-sized invisible tab edges
are represented by transparent pixels. The missing native `IW_ConsumeKrono`
control is also supplied to address the logged compatibility warning.

Offline checks do not establish client runtime correctness. After loading,
check grouping with actual members, every selector action, equipment placement,
all ten general slots, item dragging, bags and inventory tabs. Preserve
`UIErrors.txt` and `Logs/dbg.txt` if a load fails.

The imported source composite is resolved across files: group backplates live
in EQUI_TargetWindow.xml. Omitting these shared ScreenPieces was a rendering
defect in the earlier conversion. Supplementary source windows present on disk
(such as Songs) are included when the native RoF2 master requires them.

## Revision 3: live screenshot corrections

The 05:15 RoF2 screenshot exposed a layout-manager conflict that was not caught
by the earlier binding checks. Native hotbar/spell screens retained a `Layout`
field, so the client vertically rearranged the newly added artwork and bag
shortcuts. Explicit layouts now remove the actual `Layout` field, and regression
checks require its absence. The spellbar uses the reference's eight-gem first
row; gems 9–12 remain supported on a second row.

The target-buff area retains its native controls but has transparent, borderless
chrome rather than a blue default panel. Inventory tab width is explicitly 120
pixels for the source icon artwork. Numeric HUD labels use a smaller RoF2 font
to avoid clipping percentages. The buff index backdrop is imported, and its
dynamic tile snaps to visible children instead of declaring an always-overflowing
840-pixel area. Captions that were outside the original clipped source regions
remain hidden even when modern containers require larger parent windows.

Upgrades from revision 2 onward clear only affected saved widths/heights,
preserving user-arranged X/Y positions. Revision 3 has passed offline checks;
its live rendering still needs confirmation.

## Revision 4: screenshot at 06:57

The buff index atlas contained 20 rows. The first 15 are now selected with an
explicit 315-pixel source frame and matching 21-pixel row geometry, rather than
squeezing all 20 rows into the visible strip. Empty scrollbars are disabled.
All 42 native long-buff controls remain available in three columns, with a
transparent parent; all 20 song controls remain in their existing grid.

The spellbar now includes the source's equipped-item ornaments on the wings,
with old inventory slot IDs mapped to modern `inventory/Equip` bindings.
Actions, Extended Target and mercenary-management windows use Aya's frame
resources while retaining their native controls and behavior. The hotbar
weight divider has an explicit readable color. Window positions are preserved.

Offline tests cover the 15-row source crop, all native buff controls, ornament
bindings and the new frame references. Actual rendering with active effects
still needs a live check.

## Revision 5: screenshot at 07:40

The live screenshot confirms the 15-row buff strip and horizontal bag shortcuts.
The remaining tab captions were still clipped because RoF2 draws the old wide
word images in an icon-sized tab rectangle. Inventory and Player Stats now use
native tab text with the full uppercase captions, retaining Aya's flat frames.

The supplied Aya file contains the classic attribute/resistance/AC/ATK/level
labels but omits them from the displayed player-window pieces. These source
labels and their EQType bindings are now attached below the Attack Mode header.
The player panel is expanded to 236x170, with modern status/role/aggro controls
moved below the source statistics so they do not overlap.

Group invite/disband/follow/decline keep their source artwork and native actions
and tooltips. The longer RoF2 runtime captions are transparent rather than
wrapping across their small source faces. Existing window positions are retained.
The new statistics and caption rendering still require a client check.

## Revision 6: gray translucent backdrops, statistics only

The Attack Mode decal and indicator artwork are removed from the displayed
player panel. Classic statistics remain and move up into the released space;
all native player controls and data bindings remain present.

Aya's neutral-gray `wnd_bg_light_rock.tga` texture now paints behind the group
strip, main target/self bar, hotkeys, statistics and spellbar. Separate background
panels use `BackgroundTextureTint` alpha 190/255, so the backdrop is translucent
without separately fading the foreground text. Existing parent-window opacity
and fade settings still apply. Backdrops are inserted before all foreground
pieces and ignore mouse input. Only the core target/group/spell areas receive
backdrops, leaving unused modern extension space transparent.

The installer retains window positions. Offline checks cover texture references,
background bounds and draw order, tint alpha, input transparency, removed attack
artwork and retained statistics bindings. The new opacity needs a live check.

## Revision 7: backdrop symbol-table fix

The client rejected the new backdrop links as undeclared ScreenPiece symbols.
They now explicitly reference `Screen:AYA_ROF2_Backdrop_...`, matching native
RoF2 nested-screen references. Validation resolves typed references and rejects
untyped imported Screen links, including the exact failed revision-6 package.
The gray backdrops, translucency and statistics-only player panel remain.
The corrected package passes offline checks and needs a client load check.

## Revision 8: restore foreground artwork, leave opacity to the game

The live screenshot showed the child-Screen backplates covering parent-owned
static graphics, despite appearing first in the Pieces list. Backplates now
use StaticAnimation/Ui2DAnimation in the same static-art layer as Aya's frames,
inserted before the foreground pieces. They cannot act as child-window overlays.

The generated neutral-gray textures have exact positive dimensions and full
alpha. No background tint alpha or transparency preferences are forced; the
user can choose transparency in-game. The Attack Mode art remains removed and
the statistics and foreground graphic references remain intact.

Tests require static backplates, correct draw order, complete frame bounds,
opaque texture pixels and no background-tint override. Client rendering still
needs confirmation.

## Revision 9: fit the backdrop bounds

The 09:06 screenshot shows gray frames ending short of their foreground art.
The backdrop textures now use power-of-two canvases while animation frames keep
the exact visible dimensions. This avoids the coordinate scaling associated
with loading non-power-of-two UI textures. Tests check the physical canvas
sizes as well as the visible frame bounds.

The group backdrop is trimmed to 655x56 to fit its five member panels; the
statistics backdrop is 236x70. The target and hotkey backdrops retain their
visible bounds with corrected canvases. The spellbar's extra gray rectangle
is removed, leaving its original Aya gem/wing artwork. Window positions and
in-game transparency settings remain unchanged. Live fit needs confirmation.

## Revision 10: equipped shortcuts and readable stats

The second hotbar (`HotButtonWnd2`) replaces its duplicated bag strip with ten
worn-slot shortcuts: primary, secondary, ranged, ammo, head, neck, shoulders,
arms, back and waist. Face, chest and legs are excluded because the spellbar
already displays those slots. The first hotbar retains its ten bag shortcuts.
Bindings use native `inventory/Equip` IDs and preserve native tooltips/actions.
The set is defined by `SECOND_BAR_EQUIPMENT` in `tools/aya_layouts.py`.

The inventory stats tile previously filled vertically and then wrapped into a
second column outside the narrow Aya viewport. It now lays out a single column
with room for the vertical scrollbar. All native statistics rows and values
remain, reachable by scrolling down; horizontal scrolling is disabled.

The group window no longer imports a second set of source HP-value labels on
top of the retained native HP labels. Decorative F-key captions and panel art
remain. Regression checks cover the chosen equipment IDs, lack of overlap with
spellbar ornament slots, first/second hotbar references and stats viewport fit.
Live appearance still needs confirmation. Window positions remain unchanged.

## Revision 11: six-slot group and matching extended targets

The group begins with a dedicated player cell using native player HP, name,
mana and endurance bindings, followed by the five native group-member cells.
Member pet-health bars remain beneath their names; the player cell has no pet
bar. The gray backdrop spans all six cells. Existing saved positions remain;
the installer clears saved group and extended-target dimensions for this revision.

Extended Target uses the group gauge artwork and gray backing without group
action buttons. All twenty native targets retain their identities, health,
resources, role buttons and aggro values, arranged in five columns and four
rows. The window remains resizable.

The blue spell icons overlapping the first group slot in the November 18
screenshot belong to TargetWindow. Their buttons shrink from 24 to 16 pixels
(with 14-pixel spell decals), and the strip moves from y=80 to y=42 beneath
the target HUD bars. All 85 target-buff controls remain available; additional
icons wrap after 36 columns. Very large buff lists can still extend below
the compact HUD, so leave room below it when arranging windows.

Offline schema, native-binding, asset, layout and geometry-migration checks
pass. Appearance and native runtime positioning require an in-game check.

## Revision 12

Extended Target now uses the group window's 870 × 94 frame and 780 × 56 gray
strip. Six targets fit across the first row, and the vertical scrollbar reaches
the remaining slots. Upgrading from revision 11 clears Extended Target's saved
dimensions while preserving its position.

## Revision 13

Extended Target displays one row of six slots at the group window's size.
RoF2's extra target controls remain defined outside the visible strip.

The custom HUD panels have native drag title bars with Aya artwork. The target
window ends below its buff strip, which reduces the invisible area that could
intercept clicks. The group bar uses one name label for the player's slot.

Actions uses Aya's compact tabs, main buttons and ability grids. The native Find
and End Find controls share an extra row on the main tab.

## Revision 14

The Actions main tab has an Inventory button. The custom HUD drag strips and
Actions title bar have blank captions. Chat keeps its titles.

Target shares the group window's 870 × 94 frame and gray backdrop. Its two buff
rows fit all 85 native icon slots. Upgrading from revision 13 clears Target's
saved dimensions and keeps its position.

## Revision 15

The custom HUD panels, Actions and compass use flat frames with their title
bars disabled. Chat keeps its title bars. The Window Selector returns to the
34-pixel-tall layout with all 17 native buttons.

## Revision 16

Actions has its four regular tabs in the Aya style. Inventory shows live XP and
AA progress beneath Skills, Destroy and Done.

The Target's Target panel and secondary aggro readouts are hidden. Group members
show health and pet health in place of the mana and stamina lines. The player's
first slot shows health without a pet line.

## Revision 17

Pet Info shows character stats on the left and Aya's Equipment and Pet tabs
on the right. Equipment has all 23 RoF2 worn slots. Pet keeps the native health
readouts, 14 command buttons, and 85 buff slots.

The installer opens the combined panel at the saved Pet Info position and
hides the separate Player panel for Aya characters. It turns off Pet Window
Auto-Popup so the combined panel can stay open when the pet goes away.

## Revision 18

Group pet health uses the space formerly occupied by the mana and stamina
lines. The separate player window shows Aya's Attack Mode artwork and the
native combat-state button beside it. Character stats live in Pet Info.

The Buff window confines type colors to the icons and draws spell names over a
transparent area. RoF2 supplies the blue and red icon artwork at runtime. The
skin's spell-name labels use a fixed text color.

## Revision 19

Attack Mode and its combat status box fit within the 96-pixel ledge in the
November 20 screenshot. The shorter plaque and attack light use scaled frames
from Aya's original artwork.

The first group slot now includes the player's own pet health. Each of the other
five slots continues to use its group member's pet-health binding.

## Revision 20

Mercenary management uses a 296 × 118 horizontal panel. The list is on the
left and command buttons are on the right. Manage and Switch use Aya button
faces with RoF2's existing page selector.

The upgrade places the panel beneath the right side of Pet Info when it fits
within the saved resolution. Windowed positions stay as saved.

## Revision 21

Revision 20 was withdrawn after RoF2 crashed with it active. This build restores
the earlier native mercenary layout with Aya window trim. The other Aya windows
retain their prior layouts. The upgrade clears the mercenary window's saved
width and height so the earlier layout can open at its native size.

## Revision 22

Mercenary management fits beneath the Equipment side of Pet Info at
296 × 118 pixels. The stance and owned mercenary lists sit left of their
commands. Manage and Switch use Aya button art under the existing page selector.
The window uses the same flat selector frame as Pet Info and preserves the
native mercenary pages and control templates.
