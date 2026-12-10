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
  the map from straight above, as the game draws it. The orange box is the mission area: outside it the game says
  "Out of area".
- **UNIT** (key 1): pick a unit in the list, then left click on the map to place it. The list is the roster of every
  disc you imported. Grey rows are unarmed (they stand still). A mission takes up to 14 units. Units face your start
  when placed. Flyers are placed 1,200 above the ground.
- **START** (key 2): left click puts your start there. A new mission starts at the map's own player spot.
- **PICK** (key 3): left click picks a unit or your start without placing anything. In any tool, clicking a marker
  picks it, and dragging moves it.
- Picked: **Q** / **E** turn it by an eighth, **Delete** removes it, **Esc** lets go.
- View: right or middle drag pans, WASD or the arrow keys pan, the wheel zooms.
- **NAME**, **BRIEFING**: click and type. Enter or Esc finishes. The briefing becomes page 1. Page 2 is the usual
  summary (map, enemy count, objective, time limit).
- **TIME** (`-` `+`: 30 s steps, down to none), **REWARD** (1,000 C steps). The win is "destroy all" for now.
- **SAVE** (Ctrl+S): checked as the game will read it, then written as `<name>.toml`. Saving again writes the same
  file. **NEW** starts over. **OPEN** opens the next file in the folder that the builder can edit, meaning one made
  of `unit` lines and `start_at` (hand-made files with squads, waves or `add` lines are skipped: use a text editor).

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

Positions: `unit` x and facing as the import's `objects.toml` writes them (minus the engine's x, with MAP SIDE as on
the discs), `start_at` in the engine's axes, as the game reads each (`demo_units.c` `ACR_FX` / `ACR_FYAW`, `main.c`
`missions_start_at`). The builder keeps everything in engine axes and converts only when writing and reading.

## Testing without a screen

`ACR_BUILDER_SCRIPT` runs commands and exits, separated by `;`: `map N`, `unit M:T` (pick it in the list),
`click X Y` (HUD units, 480 high), `tool unit|start|pick`, `turn N` (4096 a turn), `zoom F`, `name ...`,
`brief ...`, `save`, `open`, `new`, `shot file.bmp`. Example, as checked 2026-12-10 on the MoA import:

```
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 LP_NUM_THREADS=0 HOME=/tmp/h1 ACR_WINDOW=1280x720 \
ACR_BUILDER_SCRIPT="map 4;unit 4:1;click 300 200;click 420 200;unit 16:2;click 300 300;tool start;click 330 420;name TEST RAID;save;shot /tmp/b.bmp" \
build/acr-mission-builder <import>
```

The game then listed TEST RAID under MY MISSIONS and flew it: "2 unit(s) of map 4", "1 unit(s) of map 16", all on
a floor.

## Code

`tools/mission_builder/main.c` (one file), with the game's `demo_stage.c` (the map drawn as in a fight),
`pref_path.c` (the game's folder), `acr_gen1` (roster, mission file reading for the check) and the renderer.
CMake target `acr-mission-builder` (not Android). Packed by `.github/workflows/build.yml` Collect.

## Next

- Sharing by code through the relay (stage 3).
- Triggers: waves, areas, keys and doors (stage 4). Also allies, defend, targets, AC units and groups.
- Unit models drawn on the map instead of markers, a tilted view, and heights for flyers.
