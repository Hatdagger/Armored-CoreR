# Armored Core 2 stages (Gen 2 roadmap step 1, 2026-12-07)

What acr-import reads from AC2DATA.BIN to build the eight AC2 arena stages
(`tools/acr_import/acr_stages_ac2.c`), and how the game loads them.

## Which files

- 101-145: mission maps. 150-157: the **eight arena stages** (two start
  points facing each other). 170-175: copies of mission maps 121, 101, 108,
  127, 133 and 130 (VS?). 176-183: the same bounds as 150-157 (VS copies?).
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
- Fog: u32 r, g, b, 128, 0, 0, f32 a, f32 b. Read as the PS2 fog value
  a + b / depth (255 none, 0 all fog). The arena by the sea (151) has a sky
  blue fog colour, so the colour is used as the colour behind a stage with
  no sky model. **The distances are not checked yet** (154 would be black
  from 360 AC2 units), so the game doesn't fog AC2 stages yet.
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
  wound to face the game's normal. No collision.txt: the game's stand-in
  floor / wall rules (by slope) apply.
- `stage.toml`: starts, out-of-area (box 0 everywhere, box 1 the inner
  bound, box 2 the outer), fog. `lights.txt`: node 1's light set B for the
  ACs, over the whole stage.

## In the game (Gen 2 builds)

Stage ids 1000 + file (1150-1157) load from `gen2/ac2/stages/`
(demo_stage.c). AC2 stages are coloured a point at a time (Gouraud), have
up to 128 texture batches and 16 sky models. GARAGE > GEN 2 TEST starts on
1150; BACK + D-pad LEFT (F7) goes through 1150-1157, then the open floor.

## Checked (cloud, from the split disc files)

All eight export; both starts of each stand on a collision floor (152's,
156's and 157's a little above it: they drop on); renders from start 1 look
like the stages (space station, aircraft carrier, cylinder hall, dome, ...).
Not checked: the game's own look on the device.
