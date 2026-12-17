# Armored-CoreR's own maps (built from the disc maps' tiles)

Added 2026-12-09. Owner: "Using the current stages we use as a template, can you generate new maps of similar
theme? Warehouses, airfields and fortresses for more single player maps", and "Can we get a long corridor type
indoor city map too".

## What it is

Every mission map on the discs (Master of Arena 0-19, Project Phantasma 50-66, Armored Core 101-160) is built from
**tiles**: an *area* places one model at a centre, turned in quarter turns, and each model carries its own
textured faces, its collision (the game's own rules) and its light set. A new layout of the same areas brings its
walls and floors with it.

On start, the game builds the new maps from the tiles of the maps the import already wrote. Each new map follows
a **recipe**, a short text file in `data/maps/acr/` that says which areas to take from which stage and where to put
them. The recipes are built into the program. Nothing from the discs is in the repository: the new stage folders
are written into the player's own import (`stages/170` ... `stages/189`), in the same layout acr-import writes.

| Map | Name | Theme | Made from | Mission |
|---|---|---|---|---|
| 170 | Hangar Row | airfield | AC1 111 (Guard Airplane): its runway strip twice, side by side, the second turned round, on its grass | C27 Runway Raid |
| 171 | Chrome Air Base | indoor airfield | MoA 14 (Attack Chrome HQ): the loading-bay end at both ends, 15 rows of the hall between (about 45,000 long) | C28 Hangar Hall |
| 172 | Freight Yard | warehouses | AC1 117 (Guard Wharf Warehouse): its block of sheds four times round a cross of roads, water past the yard | C29 Freight Yard |
| 173 | Warehouse District | indoor warehouses | PP 64 (Destroy the Detachment's covered city) with AC1 117's sheds in four blocks | C30 Warehouse District |
| 174 | Twin Bastions | fortress | PP 65 (Intercept Enemy Units): its moated fort twice, side by side on grass | C31 Bastion Siege |
| 175 | Moat Citadel | fortress | PP 65: the whole fortress, its keep copied as a bastion into each corner | C32 Citadel Storm |
| 176 | Long Arcade | indoor city | AC1 135 (Stop Security MTs' covered street) and 128 (Attack Urban Center's T-junction): one street about 135,000 long, up, across and down | C33 Arcade Ambush |
| 177 | Rail Depot | rail yard | AC1 108 (Guard Freight Train): its line three times side by side, four of its goods sheds between them, the signal yard's crates, rocks | C55 Depot Sweep, C56 Last Train Out |
| 178 | Battery Isles | sea battery | AC1 102 (Remove Gun Emplacement): its gun islands as a ring of eight round the jetty, shallow walkable sea | C57 Silence the Battery, C58 Isle Hunters |
| 179 | Twin Command | command posts | PP 62 (Disrupt Military Units): its H-shaped post twice, back to back, a landing pad by each, on grass | C59 Decapitation, C60 Pad Defence |
| 180 | Frost Crossing | snow base | PP 63 (Destroy Receiving Base): its plated cross in the middle, the ridges cleared, its round hill in all four corners | C61 Frost Line Clash, C62 Crossing Bounty |
| 181 | Atoll Twelve | big-match arena | AC1 102: twelve gun islands in a chequer round a lagoon (docs/maps/BIG-ARENAS.md) | none (versus arena) |
| 182 | Crossfire Quay | big-match arena | AC1 117: its shed block four times as one maze, apron and water round it | none (versus arena) |

A map needs every stage its recipe names: 170-176 need MoA, PP and AC1 imported (177 and 178 only AC1, 179 and 180 only PP) (the missions show greyed
otherwise, as the AC1 maps' do).

Each map has an out-of-area box (stage.toml `out_of_area`): a warning past the recipe's `area`, out of area 1,500
further. Missions on them give their own `fence` as on the PP and AC1 maps.

## When they are built

`acr_import_refresh` (every start, `tools/acr_import/acr_import.c`) calls `acr_kitbash_build_all`: a recipe is
built when its stage is missing or its `stage.toml` lacks the recipe's stamp (`kitbash = "k170 v1"`), and every
source stage it names is there. So **changing a recipe means raising its `version`**: every player's copy is
built again on the next start. The player gets the usual DISC DATA UPDATED mail ("ARMORED CORE [R] MISSION MAPS").

By hand (to try a recipe without starting the game):

```
build/acr-kitbash <import folder>                         # every built-in recipe, again
build/acr-kitbash <import folder> data/maps/acr/k170-hangar-row.toml
ACR_STAGE=170 ./armored-corer <import folder> --test       # walk it in AC TEST
ACR_MISSION=C27 ACR_MISSIONS_ALL=1 ./armored-corer <import folder>
```

## Recipe format

One `key = value` a line, `#` comments. Positions are the **game's axes** (x not mirrored, y down), world units,
as `collision.txt` and `lights.txt` write them. Quarter turns go the area records' way (1: x, z -> -z, x).

| Key | Meaning |
|---|---|
| `id` | 170-189 |
| `version` | raise it whenever the recipe changes |
| `name` | shown in the game |
| `sky` | a stage whose far backdrop (`far.obj`) is copied as it is (optional) |
| `copy = [stage, x0, z0, x1, z1, to x, to z, turns, dy, models left out...]` | every area of `stage` whose centre is in the box, turned `turns` quarter turns about the box's middle, the middle moved to (to x, to z), raised by `dy` (y down) |
| `pick = [same, models taken...]` | the same, only areas of the models listed (for props: sheds, keeps) |
| `tile = [stage, area, x, z, turns, dy]` | one area (its number in `collision.txt`'s order) moved so its centre is at x, z |
| `fill = [stage, area, x0, z0, x1, z1, step, turns]` | that area at every step of the box, where no earlier area at least half a step wide covers the spot (ground, water) |
| `drop = [x, y, z, facing]` | the player's start (objects.toml record 0); `facing` 4,096 a turn, 0 = +z |
| `start_1`, `start_2` | the AC TEST / versus starts (default: the drop, and 2,500 ahead facing back) |
| `area = [x0, z0, x1, z1]` | the play area for the out-of-area boxes |

Ops run in order. Limits (the program's): 16 materials (textures) a map (`ACR_MTL_MAX`), four source stages, 1,024
models, 2,048 areas, and every area within +-32,767 (the game's 16-bit words). The builder refuses a recipe past
them and says why.

What the builder writes, per new map: `collision.txt` (the areas, their boxes and models renumbered),
`collision.obj` (the stand-in faces), `visual.obj` / `visual.mtl` (each area's faces moved, materials `k<stage>_<name>`,
textures copied as `k<stage>-texture-NN.png`), `lights.txt` (the source's light sets, one copy each), `objects.toml`
(the drop and starts; no units: missions bring theirs), `stage.toml` (name, starts, `kind = "mission"`, the stamp,
`out_of_area`), and `far.*` from `sky`.

Known limits: faces keep the colours their source lit them with (a tile turned round keeps its old shading); no map
sections (every mission unit appears at the start, as on PP and AC1 maps); no moving parts (doors, lifts) are
carried over.

Tools used to design them (outside the repo): `map-previews/render_map.py` in the project files draws a stage from
above (pitch 90: `render_map.py <stage dir> out.png 900 900 180 90`); a grid of tile centres helps place `copy` boxes.

Added 2026-12-17 (177-180): recipes that move whole tiles cell by cell (7,500 grid) use `tile` lines for the ground
where a source's ground tile would land under a smaller structure tile (`fill` only skips cells an area at least half a
cell wide covers). PP 62's grass tiles carry a tree in the middle of the tile: keep drops and starts off tile centres.

## Player maps (190-209)

Since 2026-12-10 a player's mission file can carry a recipe as `kit_` lines (made by the ACR Mission Builder,
docs/missions/BUILDER.md). `acr_kitbash_player_recipe` turns them into a recipe for stage 190-208 (its version a
hash of the lines) and `acr_kitbash_player_build` builds it when the stage's stamp differs. The game does this for
MY MISSIONS files as it reads them (`missions.c load_user_missions`); the builder uses 209 for its preview.
`ACR_GEN1_OWN_MAP_LAST` went from 189 to 209 so the missions accept those maps.

## Code

- `tools/acr_import/acr_kitbash.{h,c}`: reads source stages, the recipe, writes the stage. `acr_kitbash_stale`,
  `acr_kitbash_build_all`, `acr_kitbash_build`.
- `cmake/acr_embed_specs.cmake` (now takes `SYM` / `COUNT`): `data/maps/acr/*.toml` -> `build/acr_kitbash_data.c`.
- `tools/acr_import/acr_import.c`: the refresh step (bit 32768). `src/platform/sdl3/mail.c`: its mail line.
- `src/gen1/acr_gen1_mission.{h,c}`: `ACR_GEN1_OWN_MAP_FIRST` / `_LAST`; `acr_gen1_mission_map_ok` takes 170-189.
- `tools/maps/acr_kitbash_main.c`: `acr-kitbash`. Test: `tests/test_kitbash.c` (ctest `kitbash`).
- Missions: `data/missions/acr/c27-*.toml` ... `c33-*.toml`, `c55-*.toml` ... `c62-*.toml` (docs/missions/CUSTOM.md).

## Way back

- One map: delete its recipe (`data/maps/acr/k17N-*.toml`) and its mission file; players' copies of the stage stay
  in their import but nothing uses them (delete `stages/17N` to tidy).
- All of it: `git revert -m 1 <this PR's merge commit>`. The built stages stay in imports and are unused (no mission
  points at them, and ids 170-189 are no longer mission maps).
- A map that looks wrong after a recipe change: raise `version` back past the bad one with the old lines.
