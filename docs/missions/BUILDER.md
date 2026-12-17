# ACR Mission Builder

Started 2026-12-10 (stage 2 of the mission builder; stage 1 is [MY-MISSIONS.md](MY-MISSIONS.md)). Owner: "Let's
make a mission builder tool that anyone can use and share. It would allow any map on disc and enemy on disc to be
place anywhere. Player spawns set and keys / door triggers or wave triggers etc", and "I would like it to sit next
to the PC versions exe as a separate app. It would use what the user already provided with their disc imports. The
goal is to be able to share it onto any other platform but the builder would only need to be available for
windows".

`acr-mission-builder.exe` ships in the Windows zip next to `armored-corer.exe` (the Linux tar has it too, so it can
be tested there). It needs the game's disc import: the `import` folder next to it, or a folder given on the command
line. It saves mission files into the game's MY MISSIONS folder, and every version of the game plays them (Windows,
Linux, Android). A file holds no disc data, only map and unit numbers and spots, so it can be shared freely. The
player who plays it needs the same discs in their own import.

## Using it

- **MAP** `<` `>` (or Page Up / Page Down): every mission map in the import. That covers Master of Arena 0-19,
  Project Phantasma 50-66, Armored Core 101-160 and our own 170-189, each named after its disc mission. The view is
  the map from straight above, as the game draws it. The red PLAY AREA box is the map's own mission area: past it
  the game says "Out of area" and the mission fails at once. A unit or your start outside it is marked **OUT!**, and
  SAVE says so (2026-12-10; the start of a test mission past it failed in 2 s).
- **UNIT** (key 1): pick a unit in the list, then left click on the map to place it. The list is the roster of every
  disc you imported. Grey rows are unarmed (they stand still). A mission takes up to 14 units. Units face your start
  when placed. Flyers are placed 1,200 above the ground.
- **START** (key 2): left click puts your start there. A new mission starts at the map's own player spot.
- **AREA** (key 3): drag a box to make a play area (a `perimeter`). Past the box the game warns, and 1,500 further
  it is "Out of area" (the mission fails), as on the disc maps. Up to 5 areas, used together in place of the map's
  own (the red PLAY AREA box: since 2026-12-10 a drawn area really replaces it, on Master of Arena maps too). Click inside an area to pick it. Its **TOP** and **LOW** (`-` `+`, 500 steps, ANY = no
  limit) set the heights the rule holds between, so a map can enforce its edge on an upper level and leave a lower
  level free, as many underground disc maps do (owner: "Many underground stages only have the perimeter enforced
  in the upper levels and ours should be able to do that too"). Delete removes it.
- **TRIG** (key 5, 2026-12-10): triggers, up to 8, each fires once. Drag a box on the map for an ENTER AREA
  trigger, or press **+ OTHER KIND** for one of another kind. Click inside a cyan box (or press its button) to pick
  it; the panel under the map then shows:
  - **WHEN**: ENTER AREA (you fly into the box, any height), TIME (seconds after you get the controls), FIELD CLEAR
    (no enemy left), AFTER (seconds after another trigger fired; pick which with WHICH TRIGGER) or DESTROYED (a
    unit you pick goes down).
  - **THEN**: SAY (a radio line you type, shown in the radio box), BRING IN (units held for it appear: give a unit
    the part ON TRIG 1-4 and it waits for trigger 1-4), WIN or FAIL (the mission ends).
  Delete removes the picked trigger (later triggers move up a number). SAVE checks that a BRING IN trigger has units
  held for it, an AFTER points at an earlier trigger, and a DESTROYED unit still exists. Owner: "keys / door
  triggers or wave triggers etc".
  Two more kinds came with keys and doors: WHEN **KEY PICKED UP** (key 1-4) and THEN **OPEN DOORS** (every locked
  door, or one lock, with `-` `+`).
- **DOOR** (key 6, 2026-12-10): the map's doors show as small squares. Click one to lock it (red, LOCK 1..); click
  again to unlock it. Click the ground to drop a key (up to 4, gold). In the game the key floats and spins at its
  spot; fly into it to pick it up ("Key picked up."). A locked door says "Locked. Find the key." when you run into it.
  Placing a key while a door is locked adds the usual trigger for you: WHEN KEY PICKED UP, THEN OPEN DOORS ("Door
  unlocked."; the door then opens when you run into it). Doors the disc itself locks are marked DISC LOCK: they stay
  shut in our missions unless their lock is shot or you lock them here and a trigger opens them. Locks are dropped
  when you change the map (another map's doors).
- **PICK** (key 4): left click picks a unit or your start without placing anything. In any tool, clicking a marker
  picks it, and dragging moves it.
- Picked: **Q** / **E** turn it by an eighth, **Delete** removes it, **Esc** lets go.
- **IS ...** (a picked unit's part, click to change): **ENEMY** (fights you; "destroy all" means these),
  **ALLY** (on your side; blue), **PROTECT** (an ally that must survive: if it is destroyed the mission fails),
  **TARGET** (gold: with any target the win becomes "destroy the targets", other enemies needn't go down),
  **WAVE 1-4** (purple: held back, each wave comes in once the field is clear, in order), **ON TRIG 1-4** (held
  back until trigger 1-4 brings it in; written as `later`). Written as the game's
  `allies`, `defend`, `targets` and `wave` lines; the briefing's summary page counts enemies, friends and targets.
- **DROP IN**: you start high above your start and fall in (`intro = "drop"`; no drop ship is drawn yet).
- **Undo / redo**: Ctrl+Z / Ctrl+Y (or Ctrl+Shift+Z), 64 steps, for every change: units, roles, start, areas,
  name, numbers and map pieces. A drag is one step. MAP mode's UNDO button is the same undo.
- **View** (2026-12-11, owner: "map builder is hard to navigate and see the depth"). The bar over the map's top left:
  - **TOP / 3D** (key V): the plan from straight above, or a tilted 3D view with perspective. Clicking places
    things in both.
  - **<** **>** (keys Z / X): turn the view by an eighth. Middle drag turns it freely (and tilts it in 3D; keys R / F
    tilt too).
  - **RESET** (Home): back to the whole map from above, at its start level.
  - **LEVEL - +** (or `,` `.`, Shift+Page Up / Down): the cut, 500 at a time. What lies above it isn't drawn or
    clicked, so you can see into a level and place things on its floor. On maps with a roof over your start it
    starts just under that roof (2026-12-10: before, map 2's units went on its hall roof). LEVEL ALL: nothing cut.
  - **SHADE**: floors darker the lower they are (the map's bottom at 45%), so heights read in the top view too.
  - Right drag or WASD / the arrow keys pan (along the view's turn), the wheel zooms.
- **Sample**: SAMPLE PLANT LOCKDOWN comes with the builder (put in MY MISSIONS the first time it starts; OPEN it).
  It uses every part: see [examples/README.md](examples/README.md).
- **NAME**, **BRIEFING**: click and type. Enter or Esc finishes. The briefing becomes page 1. Page 2 is the usual
  summary (map, enemy count, objective, time limit).
- **TIME** (`-` `+`: 30 s steps, down to none), **REWARD** (1,000 C steps). WIN shows "destroy all" or "targets".
- **SAVE** (Ctrl+S): checked as the game will read it, then written as `<name>.toml`. Saving again writes the same
  file. It is written whole beside the old one first (`.saving`) and then put in its place, so a crash or a full
  disk never leaves half a file. **NEW** starts over. **OPEN** opens the next file in the folder that the builder
  can edit, meaning one made of `unit` lines, their parts, `start_at`, `later` and `trigger` lines (hand-made files with
  squads, AC units or `add` lines are skipped: use a text editor). With changes not saved, NEW and OPEN ask for a second press, and
  closing the window asks Save / Don't save / Cancel.
- **SHARE**: saves, then sends the file to the relay and shows its code (also copied). Anyone types the code in the
  game under MISSION SELECT > MY MISSIONS > X (MISSION HUB) > X. Sharing the same file again keeps the code. See
  [SHARING.md](SHARING.md).
- **PUBLISH**: the same, and the mission is also listed in the game's MISSION HUB for anyone to browse, rate and get
  (2026-12-17). SHARE again takes it off the hub. Builder script: `publish`.

## Your own map (MAP mode)

Added 2026-12-10. Owner: "Can we split the original maps into tiles and make it so we can copy and paste sections of
maps together?", "I imagine it would small together like Lego or blocks".

The **MAP** tab (or **M**) puts pieces of disc maps together into a map of your own:

- **DISC MAP** view (**Tab** switches views): pick a disc map with **COPY FROM** `<` `>` (Page Up / Page Down). Its
  tiles (the map's own building blocks, each a model with its walls and floors) are drawn as blue outlines with a dot
  in the middle. Drag a box: every tile whose middle is in it turns gold, and letting go copies them. A tile much
  bigger than the box (a whole-map ground) is left out.
- **YOUR MAP** view: the copy follows the mouse as a gold box, its front marked. Its corner snaps to the copied
  tiles' own grid (GRID, the smallest tile's size), so pieces from the same map fit edge to edge like blocks. **R**
  turns it a quarter, **[** **]** lower and raise it 250. Click pastes it; the map is built and shown at once.
  **Ctrl+Z** / UNDO takes the last piece off, CLEAR all. A paste that overlaps an earlier piece is kept, with a
  warning: floors there flicker in the game.
- The first piece moves your start onto it. Back in MISSION mode the map reads YOUR MAP (N PIECES); place units as
  on any map.
- **,** and **.** lower and raise the view's cut height (both modes). Everything above it is left out of the picture,
  so you can see under roofs and into lower floors. Indoor maps start cut just under their roof.
- The view is a plan (no perspective), so what lines up on screen lines up in the game.

Limits (the map builder's, docs/maps/KITBASH.md): pieces from at most 4 disc maps, 16 textures in all, everything
within +-32,767 of the middle, 48 pieces. Past a limit the paste is refused, with the reason.

In the file the map is kitbash recipe lines, each with `kit_` in front (`kit_copy = [...]`, `kit_drop`, `kit_area`,
`kit_name`), and `map = 190` as a place holder. When the game reads MY MISSIONS it builds each such map from the
player's own import into stages 190-208, in file order, and points the mission at it. A map is built again only when
its lines change (the stage's stamp carries a hash of them). If the player lacks a disc it needs, the mission shows
greyed. The builder itself builds into stage 209 while you work.

## What it writes

```toml
name      = "TEST RAID"
requester = "Player"
map       = 4
layout    = "none"
reward    = 20000
time      = "8:00"
win       = "destroy all"
start_at  = [1864, -13, -15730, 2048]
unit = ["4:1", 757, -13, 3502, 555]   # Hover gunship
unit = ["16:2", 757, -13, -5239, 3505]   # Light MT
pages = [ "...", "Theater of operations: ..." ]
```

`perimeter = [x0, z0, x1, z1, top, bottom]` (engine x and z, y down; top and bottom left out = any height): the
game (`missions.c missions_perimeter_apply`, at the fight's start) turns each into three out-of-area boxes (the
level between those heights, the box, the box 1,500 wider), in place of the stage's own. `ACR_GEN1_STAGE_BOUNDS` went
from 8 to 16 for them.

Positions: `unit` x and facing as the import's `objects.toml` writes them (minus the engine's x, with MAP SIDE as on
the discs), `start_at` in the engine's axes, as the game reads each (`demo_units.c` `ACR_FX` / `ACR_FYAW`, `main.c`
`missions_start_at`). The builder keeps everything in engine axes and converts only when writing and reading.

## Testing without a screen

`ACR_BUILDER_SCRIPT` runs commands and exits, separated by `;`: `map N`, `unit M:T` (pick it in the list),
`click X Y` (HUD units, 480 high), `tool unit|start|pick`, `mode map|mission`, `view src|yours`, `source N`,
`drag X0 Y0 X1 Y1`, `rturn`, `undo`, `tool trig|door`, `trig new|pick N|when N|do N|secs N|after N|unit N|key N|door N|text ...`,
`lock AREA` (the door with that game area), `key X Y Z`, `look X Z` (the view's middle), `3d`, `yaw DEG`, `tilt DEG`, `shade`, `cut N`, `mouse X Y`, `heights TOP LOW` (the picked area; 99999 = any), `turn N` (4096 a turn), `zoom F`, `name ...`,
`brief ...`, `save`, `open`, `new`, `shot file.bmp`. Example, as checked 2026-12-10 on the MoA import:

```
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=0 HOME=/tmp/h1 ACR_WINDOW=1280x720 \
ACR_BUILDER_SCRIPT="map 4;unit 4:1;click 300 200;click 420 200;unit 16:2;click 300 300;tool start;click 330 420;name TEST RAID;save;shot /tmp/b.bmp" \
build/acr-mission-builder <import>
```

The game then listed TEST RAID under MY MISSIONS and flew it: "2 unit(s) of map 4", "1 unit(s) of map 16", all on
a floor.

## Code

`tools/mission_builder/main.c` (one file; the map pieces call `acr_kitbash_build`), with the game's `demo_stage.c` (the map drawn as in a fight),
`pref_path.c` (the game's folder), `net_relay.c` (SHARE), `acr_gen1` (roster, mission file reading for the check) and the renderer.
CMake target `acr-mission-builder` (not Android). Packed by `.github/workflows/build.yml` Collect.

## Next

- Scripting: unit paths, drop ship, opening camera. AC units and groups.
- Unit models drawn on the map instead of markers, a tilted view, and heights for flyers.
