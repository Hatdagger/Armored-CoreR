# Armored Core 2 stages (Gen 2 roadmap step 1, 2026-12-07)

What acr-import reads from AC2DATA.BIN to build the eight AC2 arena stages
(`tools/acr_import/acr_stages_ac2.c`), and how the game loads them.

## Which files

- 101-145: mission maps. 150-157: the **eight arena stages** (two start
  points facing each other). 170-175: copies of mission maps 121, 101, 108,
  127, 133 and 130 (VS?). 176-183: the same bounds as 150-157 (VS copies?).
- Phase B step B4 (2026-12-17): acr-import exports 170-183 too (stage ids
  1170-1183, named AC2 VS MAP 1-6 and AC2 VS ARENA 1-8 in `stage.toml`,
  `kind = "versus"`), and Gen 2 builds offer them in split screen VERSUS
  (`stage_list.c`). All fourteen read: 177 is 151 again face for face; the
  others differ from their arena (176 has a sky, 178's start 1 is higher).
  Starts checked against the collision floors: every one has a floor under it
  but 170's (its floor at the start is a shallow bowl about 970 units down: the
  AC drops onto it). How AC2's own VS menu orders and names them is not
  decoded: no table of 170-183 in SLUS_200.14, no names found as text.
- A stage starts **0x8000 into its file** as the disc's table places it (and
  as `split_bin.py` writes it), and runs into the next file there is (157's
  next is 170). acr-import puts the two together (`export_stages`).

## Layout (offsets from the stage's start)

- Header: u32 total size, ?, u32 texture directory offset, 0, u32 node
  count, ?, 0x00ff0000.
- +0x180: inner bound max, min; outer bound max, min (xyz1 each); start 1,
  start 2 (xyz1). +0x1e0 / +0x1e4: start yaws, radians; yaw t faces
  (-sin t, -cos t) in x, z. **y is down.**
- Nodes from +0x210, 0x80 each: position, rotation (radians, applied
  Rz·Ry·Rx), scale (xyz1 each), u32 id at +0x30. Node 0 is empty.
- Objects, walked from the first model header after the node and runtime
  blocks: [part-style model (n, size, -1, 0)][collision block][tail: u32
  size, u32 model size, ...]. Object k is the k-th distinct non-zero node id
  in order of first appearance (checked on 150 by bounding spheres).
- Models: VIF UNPACK of a GIF tag then 4 qwords a point (position, normal,
  uv, colour). PRIM 0x3c textured strips, 0x2c untextured; TEX0 set by an
  A+D packet. Point colours are a neutral 128 except on the skies: **the
  stage is lit at run time** by its light sets.
- Collision block: u32 polygons, 0x20, vertex offset, u16 vertex count,
  normal offset, u16 normal count; per polygon a 0x20 header (low u16 =
  corners 3-6, high u16 = class) then 16 bytes a corner (vertex index,
  normal index, colour, flags). **Corners are in strip order** (0 1 3 2 round
  a quad); round the edge they are 0 2 4 ... 5 3 1.
- Per-node records, 0x40 each: bounding sphere, fog pointer +0x1c, light
  set A +0x20 (the map's), radius +0x24, light set B +0x28 (probably the
  units'), then 0 0 0 1.0. Pointer + 0x10 = the data.
- Light set: 3 qwords of light directions (columns = lights, toward the
  light), 3 light colours, ambient. Lit colour = point colour x (ambient +
  sum of colour x max(0, n·L)).
- Fog: u32 r, g, b, 128, 0, 0, f32 a, f32 b. The PS2 fog value is
  a + b / depth (255 none, 0 all fog), with a = -255 N / (F - N) and
  b = 255 N F / (F - N) for a fog from N (none) to F (all), in AC2 units:
  157's -255, 153,000 is exactly 300 to 600, 150's 15,000 to 20,000 (past
  the arena: no fog in space). Where a >= 0 (152, 155) it never gets full
  (155: 61% at most). The colour is also the colour behind a stage with no
  sky model (151's is sky blue). A few nodes have their own (154's lights
  none; 151's far sea a deeper blue); the export takes the one most nodes use.
- Polygon header class (high u16): bit flags 0x1, 0x2, 0x8, 0x10, 0x2000
  (values 1, 3, 9, 11, 25, 27, 0x2021, 0x2023, 0x2029, 0x202b). On floors,
  walls and ceilings alike, and **no unit or shot collision code reads it**
  (2026-12-10 and 2026-12-14 searches). What decides collision is the
  corner words below.

## Collision classes (2026-12-14, SLUS_200.14)

What a polygon is to a unit is in its **first corner's** words +8, +0xa
and +0xc (the "colour" and "flags" words of a corner, read as u16s), not
in its slope:

- **+8 == 0xff: wall.** The wall walk (0x14BD48, also 0x14D4BC) tests it
  and pushes the unit out sideways (x and z only, 0x150FB8).
- **+0xa == 0xff: floor / ceiling.** The floor walk (0x14C0F8, also
  0x14CA8C, 0x14E3AC) tests it and sets the unit's height. Both can be set
  (0xff00ff: both).
- **+0xc low u16: the floor's surface type.** The floor walk stores its low
  byte in the unit (+0x11A); effects and sounds look it up in a 12-entry
  table at 0x3C79E0 (0x1432A0; types 0 and 6-11 have no effect). Bit 0 set
  (types 1, 3, 5, 255): the solid floor walk **skips it**; a second walk
  (0x14C584 to 0x14C7EC) only records its height (+0x138) and type (+0x11B):
  **a water surface** units go through to the floor below. Stages 155 and
  157 have shallow water about 40-60 units over a floor at 0; 151's sea has
  no floor under it (sinking in it leaves the out-of-area boxes).
- **Neither (0x7f007f, 0x800080): units pass through.** Small pieces only;
  their objects' header counts are 0.
- The collision block's header counts the corners of each kind: +0x1C wall
  corners, +0x1E floor corners, +0x16 water corners (it is the high half of
  the vertex count word). The disc keeps the walls first.
- Shots and line tests (0x14E540, 0x14EB6C, 0x14FF40, 0x1504B4) walk every
  polygon with no class test: shots hit all of them, water and "none" too.
- 0x129938 swaps a model's walls and floors at run time and 0x1299C8 makes
  them all walls (for moving parts, not used by the arena stages as far as
  seen).

Per stage (polygons after cutting into OBJ faces): 150 1,060 floor / 428
wall; 151 242 / 569 / 93 water; 152 495 / 872 / 3 none; 153 21 / 69 / 7
none; 154 1,180 / 2,420 / 30 none; 155 616 / 680 / 41 water; 156 1,541 /
33 / 7 none; 157 826 / 1,073 / 18 water. The slope rule had disagreed on
25-1,018 a stage. Surface type 4 is most of 156's ground and large parts
of 154, 155 and 157 (sand or dirt dust, by the effect table; not checked).

- Texture directory: u32 size, u32 count, offsets (16 bytes apart from
  +0x10) to part-style textures (PSM 0x13 / 0x14, alpha x 2).

## The export (`<import>/gen2/ac2/stages/<file>/`)

- One AC2 unit = 20.875 world units (ACR_AC2_SCALE / 4). OBJ space as Gen 1's:
  x = -(game x), y up, z = game z. stage.toml as Gen 1's (x = -(game x), y
  down, facing 2048 - t x 4096 / 2pi).
- `visual.obj` (+ `visual-1.obj` ... at 15 textures a file): every node's
  model, each point **coloured by its node's light set A** (baked; 128 = the
  texel as it is). Flat decals lifted 0.05 AC2 units.
- `sky.obj`: nodes reaching past 8,000 AC2 units (150's star dome), in their
  own colours, scaled to fit the far plane.
- `collision.obj`: every node's collision polygons, "o area<node>-model<obj>",
  wound to face the game's normal, each run of one class after a
  `g ac2-<floor|water|wall|none>[-wall][-t<surface type>]` line (imports from
  2026-12-14 on). No collision.txt: the stand-in floor / wall functions run,
  but on an AC2 stage they take the game's class (floor, wall, both; water
  and none are neither; shots hit all) in place of the slope. Older imports
  have no `g` lines and keep the slope rule.
- `stage.toml`: starts, out-of-area (box 0 everywhere, box 1 the inner
  bound, box 2 the outer), `fog = [r, g, b, start, end]` in world units
  (the engine's straight-line fog: N to F, or, where the game's never gets
  full, drawn out to reach its amount at the outer bound's far corner) and
  `fog_ab`, the disc's two numbers. `lights.txt`: node 1's light set B for the
  ACs, over the whole stage.

## In the game (Gen 2 builds)

Stage ids 1000 + file (1150-1157) load from `gen2/ac2/stages/`
(demo_stage.c). AC2 stages are coloured a point at a time (Gouraud), have
up to 128 texture batches and 16 sky models, and their own fog (with no
fog line: the engine's usual haze). GARAGE > GEN 2 TEST starts on
1150; BACK + D-pad LEFT (F7) goes through 1150-1157, then the open floor.

## Checked (cloud, from the split disc files)

All eight export; both starts of each stand on a collision floor (152's,
156's and 157's a little above it: they drop on); renders from start 1 look
like the stages (space station, aircraft carrier, cylinder hall, dome, ...).
Not checked: the game's own look on the device.

## Mission maps' own unit models (2026-12-17)

A mission map (files 101-145) also stores the models of the units it uses:
part-style models of 4+ meshes (the stage's own objects have one mesh), each
followed by a motion block (u32 node count, then `0x0011C200, 0x52,
0x00F6CACD`; 30 nodes after the 28-mesh AC, 2 after the 3-mesh gate) and
before the texture directory. Their textures are in the stage's texture
directory. In map 125 (Raven Test) they sit after the stage's objects:
+0x1D1680 a 28-mesh AC (Strung's), +0x281910 a 10-mesh biped MT, +0x2BCB00
an 11-mesh MT with a shoulder gun (the leader), and +0x1C7760 a 3-mesh gate
(a prop). In 137 (Eliminate Informer, +0x34F760, the same 10-mesh MT, same
size) and 108 (Defend the Bridge, +0x3F5D20, an 11-mesh walker with wide
shoulders) the model is stored among the objects, with no node placing it.
118 (MT Suppression) has none found this way. Which unit kind (file 10)
uses which model is not read yet.

`acr_ac2_stage_export` writes them as `unit-K.obj` / `unit-K.mtl` next to
`visual.obj` (around their own origin, feet at y 0, at rest, in stored
colours, the stage's `texture-NN.png`). Not yet used by the game: AC2
MISSIONS still borrows MoA's MT (PR #475). Next: map unit kinds to models,
read the motion blocks (likely the motion-set format, docs gen2-models.md),
and draw these in place of the stand-in. (Part 3, PR #514: unit types are
mapped and drawn from acr-import's units/A<map>_<type> instead; see
gen2-missions.md "The units' own models".)

## AC2's own names (2026-12-17)

SLUS_200.14's battlefield list: name pointers at 0x427B00 and the map numbers at 0x427B50 (70, 71, ... = files
170-183): OLD DOME OF MURAKUMO 170, MALEA BASE 171, LAVA ZONE 172, ARDEN RIVER 173, ZIO MATRIX'S MARS HQ 174,
FALNA CRATERS 175, ORBITAL RING 176, EMERAUDE CARIER 177, ABYSS 178, BATTLE DOME 179, ETAL BASE 180, SLUICE GATE
181, ABANDONED HIGHWAY 182, CAVE 183 (and the empty slots after). 150-157 are the same eight places as 176-183, in
order; the textures agree (151 "ECV-27" on a hull, 153 the bare dome with 12 nodes, 154 a helipad, 155 water,
grass, sky and gates, 156 city fronts and a road, 157 rock only, 150 the only one with a sky dome).
