# Making maps in Tinkercad

(Armored-CoreR's own mission maps 170-176, put together from the disc maps' tiles at import time, are a
different thing: docs/maps/KITBASH.md.)

Build the map in Tinkercad, export it, drag the zip onto
`play-tinkercad-map.bat` and the game opens on it in AC TEST. Shapes and
colours carry over. Every shape you can see is solid: ACs stand on it, run
into it, and shots hit it.

## Quick start

1. In Tinkercad, make a new design. Build a floor, walls round it, and any
   cover you want (see **Size** below).
2. Add the **start markers**: a small box where each AC drops in, sitting on
   the floor.
   - **Green** = the players' side (team 1).
   - **Red** = the enemies' side (team 2).

   Tinkercad's own green and red work, as does any clear green or red;
   orange, yellow, pink and the like stay scenery. One or two markers a side.
   Two are teammates. The game puts teammates 10 mm (500 units) either side of
   their side's middle, side by side, so set a pair 20 mm apart. In a 1v1, one
   AC starts at each side's middle. Each side faces the other.

   The markers aren't part of the map. If a side has no marker, it starts on
   the map's north-south middle line, near the south edge (players) or the
   north edge (enemies). Magenta `FF00FF` and cyan `00FFFF`, the first
   colours, still work as players and enemies.
3. **Export → .OBJ** (the *Download for 3D Printing* panel). You get a zip.
4. Drag the zip onto **`play-tinkercad-map.bat`**. The map becomes stage 50
   and the game opens on it. Drag a new export on whenever you change the map.

Setting up once: copy `tools/maps/play-tinkercad-map.bat` and
`tools/maps/tinkercad_stage.py` next to `armored-corer.exe`, and install
Python 3 from python.org (tick *Add python.exe to PATH*). Nothing else is
needed.

## Big maps: tiles

Tinkercad's workplane is small, so a big map can be built in pieces that
join up like Lego: one Tinkercad design per tile, all on a grid.

- **Each tile is 200 × 200 mm** (the default workplane). Give every tile a
  full 200 × 200 floor plate, and keep everything inside it: the tile's
  middle is worked out from what's in it, so a short floor shifts it.
- **Name each export after its grid square** before dragging it on:
  letters go west to east, numbers south to north. `A1` is the south-west
  corner, `B1` is east of it, `A2` north of it.
- **Drag all the zips onto the .bat at once.** They're joined into one map.
  Where tiles meet, keep the floors at the same height and leave out the
  walls between them.
- **Reuse a tile** by putting several squares in its name: `C1 C2 C3 corridor.zip`
  fills all three.
- **Turn a tile** with `rot90`, `rot180` or `rot270` in its name (clockwise,
  seen from above): `D4 rot90 corner.zip`.
- Put the markers in tiles that are used only once.
- Tinkercad's top view: north is the back of the workplane.

A different tile size: `--tile 100` (mm) on the command line below.

## Size

**1 mm in Tinkercad = 50 game units.** Some measures to build by:

| Thing | Game units | Tinkercad |
|---|---|---|
| An AC's body (what hits walls) | 200 wide, 212 tall | 4 mm wide, about 4 mm tall |
| Highest step an AC walks up | 120 | 2.4 mm |
| Mission map tile | 2,500 | 50 mm |
| Green Silo, wall to wall | about 12,700 | about 254 mm |
| Default Tinkercad workplane | 10,000 | 200 mm |

For an arena the size of Green Silo, make the workplane bigger: **Settings →
Edit Grid**, 300 × 300 mm. A different scale: `--scale` (see below).

Anything taller than 2.4 mm stops a walking AC; anything lower it walks over.
For ramps, use the Tinkercad *Wedge*. ACs climb any slope gentler than 45
degrees.

## Textures

Tinkercad has no textures, so the converter makes one for every colour on
the map: the **kind of colour picks the pattern** and the colour itself
tints it. They are new pictures drawn by the script (small, few shades,
hard pixels, like the PS1 games' own); nothing is taken from the disc.

| Colour in Tinkercad | Pattern | On walls | On floors and roofs |
|---|---|---|---|
| White, light grey | panel | concrete slabs: seams, bolts, streaks, grime at the foot | four slabs with scuffs |
| Dark grey, black | plate | steel tread plate | the same, in four plates |
| Blue, light blue | facade | two storeys of windows, some lit | a roof with a parapet and vents |
| Yellow | hazard | black and yellow stripes | wider stripes |
| Orange, brown, dark red | crate | a container's ribs, rust, a frame | ribs the other way |
| Purple, violet, pink | lights | light bars in a dark housing, glowing in that colour | a lit square set in the floor |
| Dark green, lime, olive | grass | a hedge | grass |

![The seven patterns as the script draws them: white, dark grey, blue, yellow, orange, purple and dark green; walls above, floors below](maps/textures.png)

Clear green and clear red stay the start markers and are never drawn (a
darker or yellower green is grass).

![A map shaped like Stage 1 (a white container, blue 10 x 10 x 20 mm blocks) with its made textures. A rough preview drawn outside the game, not a screenshot](maps/preview.png)

**To see them all in the game:** drag `texture-gallery.zip` (beside the
.bat in the download; `tools/maps/` in the repo) onto
`play-tinkercad-map.bat`. It is a white container with a floor plate and a
block in each of the other kinds:

![The texture gallery map, as the converter's preview draws it](maps/gallery.png)

- A picture covers a square of about **10 mm** (two and a half AC widths).
  Each shape gets its own squares, stretched a little so a whole number
  fits: a 10 x 10 x 20 mm block is one square wide and two tall on every
  side, so patterns end at a shape's edges instead of being cut off. So
  **make buildings in multiples of 10 mm** and the windows come out even.
- Shapes of the same colour that touch count as one shape (a floor and its
  walls line up).
- The underside of the lowest floor is never seen and isn't drawn. A very
  big map gets wider squares by itself (the script says so).
- `--texture-size 20`: bigger squares. `--plain`: no textures, flat colours
  as before.
- Every conversion also writes **`preview.png`** in the stage's folder: a
  rough picture of the textured map from above one corner (the picture
  above is one). It isn't the game's renderer, but it shows the colours and
  patterns without starting the game, and it's handy for showing a map
  around. `--no-preview` skips it.
- The pictures are `tex-RRGGBB.png` in the stage's folder (64 x 128: the
  upper half for walls, the lower for floors). You can **paint over one**
  in any paint program and the game shows yours; converting the map again
  writes the made one back.

## Things to know

- **Up is Tinkercad's up**, and the map isn't mirrored: seen from above in
  the game, it looks the same as in Tinkercad's top view.
- **Build walls or a roof.** An AC that walks off the floor's edge falls. Make
  the walls tall, or put a roof on (an open-top arena lets boosting ACs fly
  out).
- **Holes:** a Tinkercad hole only cuts once it's *grouped* with the shape it
  cuts. An ungrouped hole is exported as a solid shape.
- **Shapes can overlap or sink into each other.** Hidden faces inside a shape
  do no harm.
- **Colours:** up to 15. Extra, rarely used colours are merged into the
  nearest one. Tinkercad has no textures, so maps are plain colours. The
  disc's stages are lit with the game's own stage lights (after a
  re-import); custom maps have no light sets, so they keep one fixed light
  from above.
- **Round shapes** (cylinders, spheres) are fine. Raise their *Sides* setting
  for smoother walls. Very high side counts make big files.
- **Walls and floors** on these maps follow the engine's stand-in rules (the
  ones the disc's stages used before their own collision was read). They're
  close to the game's, but not exact.

## Without the .bat (any OS)

```
python tools/maps/tinkercad_stage.py my-map.zip <import folder> --id 50 --name "My Map"
python tools/maps/tinkercad_stage.py A1.zip B1.zip "A2 rot90.zip" <import folder> --id 51
ACR_STAGE=50 ./armored-corer
```

- `--id`: stage number. 0-40 are the disc's stages (a new disc import
  overwrites them), so use 50 and up. One map per number.
- `--name`: the name shown in the game.
- `--scale`: game units per mm (default 50).
- `--texture-size`: mm one square of a texture covers (default 10).
  `--plain`: no textures (see "Textures").
- `--up z|y`: the file's up axis. The default works it out by itself. This
  only matters for an OBJ from another program (SketchUp, Blockbench and
  Blender also export OBJ; use the same colours for the starts).

The script writes `stages/<id>/` in the import folder: `stage.toml` (name,
starts), `visual.obj` / `visual.mtl` and the `tex-*.png` textures (what's
drawn), `preview.png` (a picture for you; the game doesn't read it) and `collision.obj`
(what's solid), in the same layout acr-import writes for the disc's stages
(`docs/research/gen1-stages.md`, "Import"). It warns when a start has no floor
under it.

`tools/maps/make_sample.py` writes a small sample map the way Tinkercad
exports one (floor, walls, four pillars, a ledge, both markers), and with
`--tiles <folder>` three joining tiles. The `custom_stage` test converts both
and loads them with the engine's parsers (`tests/test_custom_stage.c`).

## Not yet

- Picking custom maps from a menu (for now it's `ACR_STAGE`, or the .bat).
  F7 in AC TEST still cycles through the disc's stages.
- Mission drops, enemy placement, out-of-area boxes, see-through or no-collision
  shapes, a sky.

## World mirror fix (2026-11-29)

**Why:** play-testing showed mission maps as a mirror image of the discs. Master of Arena's first mission
and Phantasma's Rescue the Allies had left and right swapped, while ACs (weapons on the correct arm) looked
right. The importer writes every map with x = -(game x). The engine kept that x and only partly made up
for it, so the maps (and the arenas, which are mostly symmetrical, so it didn't show) came out mirrored
against the ACs.

**What changed:** with the fix on (the standard), the engine's x is the game's x.
- `acr_gen1_stage.h`: `acr_gen1_world_mirror` plus `ACR_GX` (engine <-> game x), `ACR_FX` (an import
  file's x, or a constant written the old way, -> engine x) and `ACR_FYAW` (import facing -> engine facing).
- When a map loads (`demo_stage.c`), every OBJ (visual, simple, collision, sky, far) is mirrored with its
  faces reversed (`mirror_obj`). So are the starts, the out-of-area boxes, mission record 0's drop and the
  hand-set mission starts. Unit positions and facings (`demo_units.c`) are mirrored too, and so is
  map 6's big MT track (`acr_gen1_mission.c`).
- Engine <-> game conversions no longer always negate: the collision try / floor probe and moving areas
  (`acr_gen1_stage.c`), doors, lifts, ships and breakables (`acr_gen1_battle.c`), the moved-area draw
  (`demo_stage.c`) and mission boxes (`acr_gen1_mission.c`).
- No re-import needed: the import files are unchanged.
- Armored-CoreR's own P4 spots (map 11, symmetrical) stay as they were.

**Switch:** SYSTEM > SETTINGS > DISPLAY > MAP SIDE: AS ON DISC (fix, standard) or OLD MIRROR. It's saved as
`maps_as_on_disc` in settings.toml and takes effect from the next fight (the stage is loaded again if it was
loaded the other way round). Online it isn't used: both PCs always play AS ON DISC.

**2026-11-30:** until then a copy really started on OLD MIRROR (the start values in `settings.c` were two short),
and the setting was saved as `map_side`, 0 on every copy that had opened SETTINGS. That line is no longer read, so
every copy is on AS ON DISC unless OLD MIRROR is picked again (CHANGELOG, "out of step at step 60 fixed").

**To revert:** set MAP SIDE to OLD MIRROR, or revert the merge commit. Tests `gen1_units`, `gen1_stage`
and `gen1_gimmick` run in the old mode (their fixtures are in old x); `gen1_stage` also checks the fix on.

**Confirmed in play (2026-11-29):** MoA mission 1, Eliminate Fugitive, now matches the disc (the user found their way through it from memory on the first try).

**Still to check in play:** arenas now flip too. Night City and other asymmetrical stages should now match
the discs. Mission scripts with hand-set places (MoA maps 1, 7-10, 18 boxes) are converted through
`ACR_GX`, so they should still trigger in the same spots.
