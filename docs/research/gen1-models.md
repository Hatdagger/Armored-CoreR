# Gen 1 models (Master of Arena): first findings

How the game stores an AC's meshes, textures and colours. Found from the
disc layout, a CD read log and a VRAM read during a VS fight in the recomp.
Research scripts: `tools/research/moa_model.py` (mesh reader),
`moa_model_view.py` (quick picture of a mesh), `moa_tim.py` (TIM lister).
They read your own import folder; nothing from the disc is in the repo.

## What an AC loads

The body model set is one of the 72 archives `GG/P<n/20>/PA<nn>.T`, picked
from the core, arms and legs (table at `0x800D4A64`, already used for
root motion). For the starting AC the fight reads these entries of PA00:

| Entry | What |
| --- | --- |
| 0 | joint animations (rotations) for all 57 animations, see below |
| 1 | root motion (already decoded, `acr_motion_moa.c`) |
| 2 | core (1 piece) |
| 18 | legs (7 pieces) |
| 62 | head (1 piece) |
| 128 | arms (7 pieces) |
| 81, 100, 155, 255 | weapons / back units (1-2 pieces) |

Each player loads their own copy.

### Entry numbers (mapped 2026-11-14)

Every PA archive uses the same numbering; it only holds the cores, arms
and legs that its set (table `0x800D4A64`) lists, plus all heads, boosters,
hand weapons and back units. Checked against all 72 sets.

| Entries | Part (game index i) | Pieces |
| --- | --- | --- |
| 2 + i | core | 1 |
| 15 + i | legs | 7 (caterpillars 1) |
| 57 + i | head | 1 |
| 81 + i | booster | 2 |
| 99 + i | hand weapon (99 = none) | 1 |
| 127 + i | arms | 7 (weapon arms 8) |
| 155 + i | back unit, left | 2 |
| 215 + i | back unit, right | 2 |

No blade model was seen yet (`WEL_T` holds 5 blade textures). The second
piece of every back unit is a single repeated point (likely a muzzle or
launch point).

**Each set has its own copy of every back unit** (found 2026-12-01). The copies
differ by skeleton: the four-legged and caterpillar sets (e.g. 1-3, 6, 42, 43)
model the cannons lying forward over the shoulder, the two-legged sets have them
standing up. The owner's MoA clips agree: a quad's or tank's grenade launcher
sits level, pointing forward, until it's selected, then tilts up with the aim
(aim tables 3 / 4, rest 0 on these sets). Grouping all 72 sets by their back-unit
copies gives 8 kinds (sets 55-71 hold none). `acr-import` writes the first
set's copy as the default and every different copy to `set-NN/` beside it, with
`variant_NN = "set-MM"` lines in `part.toml` for each set that uses it; the game
loads the copy of the AC's own set.

### Texture entries

`CORE_T`, `HEAD_T`, `ARMS_T`, `LEG_T` hold 16 versions of each part:
entry = pattern x (table size) + i, table sizes 11, 18, 24, 40. The 16
versions differ only in which colour slot each pixel uses, so they are the
16 colour patterns. `BST_T` (14), `WER_T` (26, hand weapons) `WEL_T` (6,
blades), `BWL_T`/`BWR_T` (60, back left/right) have one each and carry
their own palette. `GENE_T`, `COMP_T`, `SPEC_T` (generators, FCS,
optional parts) are 64x128 pictures with palettes, likely the garage and
shop pictures for parts without a model.

## Mesh entries

```
u32 size, u32 0, u32 0x0C, u32 pieces, u32 lods (3), u32 objects (= pieces x 3)
then a PlayStation TMD object table at 0x18, offsets relative to 0x18:
  vert_top, n_vert, normal_top, n_normal, prim_top, n_prim (low 16 bits;
  high 16 bits unknown, falls by piece), extra_top
```

- Objects come in three groups of `pieces`: full detail, simple boxes
  (8-12 vertices; likely hit or shadow volumes), low detail.
- Vertices and normals: `s16 x, y, z, pad` (y down, as on the PS1).
- Primitives are standard TMD packets (`olen, ilen, flag, mode`); seen so
  far: lit flat/gouraud, textured, triangles and quads (modes 0x20-0x2F).
- `extra_top` points at 8 bytes after the normals: `s16 x, y, z`, a point
  near the piece's centre in the bind pose (legs: hip 462 up, thighs 402,
  knees 211, ankles 32; x +-77 for right/left). It is **not** the joint
  position (head: -686 here, joint at -657); the joint position comes from
  the skeleton (a pivot's position is minus its joint's place).
- The same part's mesh differs between sets only by where the set's
  skeleton puts it: moved into its joint's space (vertex + pivot position)
  the pieces match to within 1 unit. Legs 9 is the exception: sets that do
  not list it carry a different, unused mesh, so take each part from a set
  that lists it.

## Animations (entry 0)

Decoded 2026-11-14; `tools/research/moa_anim.py` parses all 3540
animation records in the 72 sets and poses a picture.

Header: `u32 size, u32 ?, u32 ?, u32 joint_table, u32 list, u32 a, u32 b`.
`list` holds 57 offsets (relative to `list`; 0 = not in this set).

**Joint table** (byte codes): `n, 0`, then `08 node` per node, then 4-byte
commands `02 node slot 00` and `03 node parent(u16, ffff = root)`. Nodes
come in two kinds:

- joints (rotation + position = the joint's place in the bind pose),
- pivots (position = minus the joint's place; parent = that joint). A
  joint's parent is the pivot of the joint above it, so world =
  parent pivot x T(position) x R(rotation).

Each pivot draws one slot (`02`); a piece is drawn with its pivot's matrix,
because the mesh vertices are already in bind-pose model space. Node 2 is
the root (pivot without joint, small up/down bob).

**Slots**, from the highest number down, hold: head, core, legs piece 0
(hip, on the root), all arms pieces (+x side first: shoulder, upper arm,
elbow, wrist), the hand weapon (regular arms only, on the -x wrist), the
remaining legs pieces (+x leg, then -x), back right 0, back left 0, back
left 1, booster 0, booster 1, back right 1. Standard sets have 45 nodes and
23 slots; caterpillars 36/17 (one legs piece).

- 47 nodes / 23 slots: weapon arms (8 pieces, arms 12-21). Same order with
  8 arms pieces and **no hand slot**.
- 52 nodes / 25 slots: four legs (9 pieces, legs 21-26). Legs 1-4 (front
  pair) come before the back units, legs 5-8 (rear pair) after them.

Checked by drawing every kind of set (`moa_anim.py`, `moa_export_view.py`).

**Animation record**: `s16 last_tick, s16 frames, 0`, then `frames - 1`
hold times in ticks (1-7), then frames. A frame is `s16 n` and n node
records: `u16` (node << 8 | flags), then data by the flags:

| Bits | Meaning |
| --- | --- |
| 0-1 | 0 in the first frame, 1 in later frames (partial frame) |
| 2-3 | rotation: 1 = 3 x s16, 2 = 3 x s8 (+1 pad byte), 3 = zero, 0 = keep |
| 6-7 | position: same coding |

Frame 0 holds absolute values (bits 0-1 = 0); every later frame (bits
0-1 = 1) holds **steps added to the frame before**, and "zero" there means
no change (corrected 2026-11-19: read as absolute values before, which made
walking and the blade swing snap between unrelated poses while the
single-pose animations looked right). Checked on all 72 sets: each walk
loop comes back to its first pose to within one unit (rounding), and a
position "zero" in a step frame falls on a joint with a non-zero offset
161 times, so it cannot mean "set to 0". Nodes not listed keep their value.
The walk-start animations end up to ~113 units (10 degrees) from their
loop's first pose on a few joints; the engine cuts from start to loop.
Rotations: 4096 = a full turn, the same units for s8 and s16.

**Rotation order: M = Rx · Ry · Rz** (confirmed 2026-11-14). The game's
rotation-matrix routine (main executable `0x80029F94`, PsyQ RotMatrix) builds
exactly this; a Ry · Rx · Rz version also exists (`0x8002A224`) but nothing
calls it. Checked in the recomp's split-screen VS: a replacement idle record
with large core rotations was planted in RAM (each player's entry 0 copy) and
the AC matched the X·Y·Z picture for (1024, 1024, 0) and (1024, 0, 1024),
which rule out every other order.

Tables `a` and `b`: `a` (header +0x14) is the aim tables, `b` (+0x18) the
second animation layer (firing). See "Aiming" below.

## Textures

Not in the PA archive. Each part type has its own archive in `GG/MS`:
`CORE_T`, `HEAD_T`, `ARMS_T`, `LEG_T`, `WEL_T`/`WER_T` (weapons left and
right), `BWL_T`/`BWR_T` (back), `BST_T` (booster), `GENE_T`, `COMP_T`.
Each entry is one 8-bit TIM **without a palette**, e.g. cores at VRAM
(704,256) 128x128 px, arms (768,256), head (768,352), legs (704,416).
How an entry is chosen (CORE_T has 176 entries for 5 cores) is open.

The pixels are shading levels, not colours: index = slot x 64 + shade.
The palette is generated from the AC's colour scheme: 4 colour slots, each
a 64-step ramp from the slot colour down to black. Each part type has its
own palette row in VRAM (player 1): core 486, booster 487 (own CLUT), legs
488, arms 489, head 490, hand weapon 492, back left 493, back right 494;
player 2's AC palette is row 495. With one colour scheme the core, legs,
arms and head rows are identical.

Colour schemes are stored as 4 x RGB in 0-63 steps (above 31 is clipped to
the 5-bit maximum, which brightens slot 0). The menu module holds named
presets; "DEFAULT" (the starting AC) is the 12 bytes after its name.
colour x (64 - (shade & ~1)) / 64, rounded, matches the game's palette
to within about 1 step per channel (not exactly; the exact routine is not
found yet). So our engine can build the palette from any colours the player
picks and keep the original look.

Textured faces pick their texture by palette row, not by the part: hand
weapons draw part of themselves (the hand) with the **arms'** palette and
texture, a few back-right units use the back-left texture, and some arms and
back units use a 4-bit effects page at (512, 256) with palette row 510 (not
found on the disc yet).

## Export (acr-import, `tools/acr_import/acr_models_moa.c`)

`<import>/models/`:

- `<part>/<NN>/pieceK.obj`: one OBJ per piece, full detail only, in its
  joint's space (vertex + pivot position from the part's source set), axes
  converted to x right, y up, z back (`(x, -y, -z)`, keeps the winding).
  Normals included. Materials are named after the part type whose texture
  and palette a face uses (`core`, `arms`, ...), `fx`, or `rgb-RRGGBB` for
  untextured faces; `-semi` = semi-transparent, `-2side` = no culling.
- `<part>/<NN>/texture.png`: 8-bit indexed. Core/head/arms/legs: colour
  pattern 0, palette from the DEFAULT scheme (indices are exact, so the
  engine can swap the palette). Others: their own palette, colour 0x0000
  transparent.
- `<part>/<NN>/part.toml`: source set, pieces, each piece's node and
  bind joint position.
- `sets/set-NN.toml`: nodes (parent, slot, which piece it draws, bind
  position/rotation from animation 0 frame 0) in game space.
- `sets/set-NN-anims.txt`: all animations as text (hold ticks, per-frame
  node changes).

`tools/research/moa_export_view.py` rebuilds an AC from these files only.

## In the engine (2026-11-14)

`src/model/acr_model.c` (skeleton, animations, OBJ/MTL, pose matrices,
colour ramp) and `acr_png.c` (PNG reader with a full inflate, so edited
textures load); `src/platform/sdl3/demo_model.c` loads a build and draws it.

- Model space (OBJ) has the AC facing +z with its right hand at -x; the
  test build's world is mirrored on screen (right = +x), so x is negated
  when an AC is placed.
- Pose at a tick: bind pose, then frames 0..k of the animation; frame i
  stays for its hold ticks, the last one for good. Frame ticks are movement
  steps, the same count the root motion uses (`anim_frame`).
- Textured faces marked semi-transparent are drawn solid: on the PS1 only
  texels with the STP bit blend, and neither the export nor the colour ramp
  keeps that bit. Untextured semi faces blend 50/50.
- Hand weapons and some back units use another part's texture (material
  named after it): the engine uses the fitted part of that kind, as the
  game does through VRAM.
- Lighting: vertex colour 128 = the texel as it is (texel x colour / 128),
  like the PS1, with the default lights until stage lights are read.

## Next

1. Garage/shop on the real models; open items above and below.
2. Find the effects texture (page 512,256, palette row 510) and the
   exact palette ramp routine.

## Which animation the game shows (measured, AC object +108)

Walk start 1 then 2; jump start 22, rising 25, falling 24, landing 36;
blade swing 56 (from ~10 refreshes after Circle, ~77 refreshes long);
ground boost 48 while boosting forward and 49 after letting go, reversed
for a backward boost (49 while boosting back, 48 after): 48 leans into the
direction of travel, 49 brakes against it. Firing changes no body
animation. Kneel not checked yet (needs a cannon build).
The code behind these (and the direction poses, fades and the turn pose)
is under "Blending and which pose shows" below.

## From the AC1Recomp mapping (2026-11-18)

- **Paint ramp** (`0x80082530`): each colour is 32 shades written twice; a
  channel p of 0-31 runs from p down towards 1, 32-64 from 31 down towards
  p - 30 (lighter shadows, 61+ stays full). `acr_colour_ramp` and the
  importer now match it (they faded everything to black before).
- **Garage models**: GG/MS/MENU_TMD holds every part on its own (core 3,
  legs 14, arms 54, head 78, booster 96, back 110, blade 170, hand 176,
  FCS 202, options 218, generator 237 + part number); `acr-import` writes
  them to `models/menu/<kind>/NN/` (from the fork).
- **Pose** (VS `0x80059624`): a main animation, a second layer (firing,
  AC +0x6D), aim angles clamped by an aim table (AC +0x84), and a
  cross-fade on animation changes (AC +0x7A, 4.12 a frame). See the fork's
  `renderer.md`, "ACs (VS)".

## Parts in another set's skeleton (2026-11-19)

Each exported piece's vertices are moved by its node's bind position in
the set it was exported from (`joint` in part.toml); other sets can place
that node elsewhere. Drawing adds back node position + joint (model
space: y and z negated), as AC1Recomp's launcher does (`moa_ac_view.c`).
Measured on the user's disc with the starting head and booster: weapon-arm
sets (31-39, 63-71) put the hips (legs piece 0) 480-530 units higher (they
hang it under a root joint), so the hips floated above the head; 57 of the
72 sets had some piece off (boosters 44 / -47, arms 10-70, the caterpillar
core 20). Weapon arms also draw no hand weapon.

**Per-set booster copies (2026-12-07).** Each set's archive holds its own copy of every booster (entries
81 + i). Measured on the user's disc (booster 00, against set 0's copy): XCL-01 sets hold a one-booster copy,
piece 0 centred and about 50 units lower, piece 1 a hidden one-triangle marker (sets 14 / 17 / 51 put node 20
itself at x 0, y -572 / -575; set 7 keeps the node and moves the vertices); XCH-01 sets' pods sit 12 lower;
sets 48 / 51 / 54 move pod 1 to x -49, sets 63 / 65 hang the pods on nodes 18 / 19 at x 40. acr-import writes
them as variants (as for back units), so ACR draws each set's own copy.

## Blending and which pose shows (2026-11-19)

Read from the VS engine (FDAT 209, loaded at `0x80050DD8`) in a static
disassembly of the user's disc, plus the animation records. Engine:
`src/gen1/acr_gen1_pose.{h,c}` (tested in `tests/test_gen1_pose.c`), drawn
by the PC test build.

**Two state handlers.** At match start each AC gets one of two handler
sets by player block +0x278: 0 (and 3) → `0x80085688`, whose state handler
(the "animation-finished callback", AC +0x58) is `0x8008389C`; 1 or 2 →
`0x800875C8`, handler `0x80085D40`. The second goes with the animation
sets that have no ground-boost poses (four-legged and caterpillar sets,
below), so it is most likely their handler; +0x278's meaning is not read
yet. Everything below is the first handler (two-legged ACs).

**Cross-fade step** (AC +0x7A, 4.12 a tick; the pose routine takes each
joint's drawn pose as "from" and moves to the new animation by the step
each tick: 0x200 = 8 ticks, 0x400 = 4, 0 = a cut). The animation starter
`0x80054A2C(player, anim, speed, step)` ignores a restart of the playing
animation; the wrappers `0x8007A884` / `0x8007A8F0` pass 0, others pass
the step or write +0x7A just after.

| Change | Step | Where |
| --- | --- | --- |
| starting to walk, strafe or back off (commands 1-10) | 0x200 | `0x80084890`... |
| back to standing after walking or a slide | 0x200 | `0x8008449C`, `0x80084ECC` |
| jump take-off (22) | 0x400 | `0x80084648` |
| rising and the air poses (24-35) | 0x200 | `0x8007FF44`, `0x80084684`... |
| ground boost and slide poses (48-55) | 0x200 | `0x8007FFF0`, `0x80084EA0` |
| turning on the spot (21) | 0x200 | `0x8007A95C` |
| blade swing (56) | 0x400 | `0x80084F98` |
| landing (36) in, and out to standing | 0 (cut) | `0x80084C98`, `0x80084C58` |
| hit stagger (37-40) | 0x400 | `0x8007BC6C` callers |

The walk/strafe loops started through `0x800859F4` (anims 0, 2, 4, 6, 9,
12, 15, 17, 19) use 0x100 (16 ticks); all its callers are in the second
handler's family (`0x80085D40`), so four-legged and caterpillar ACs blend
twice as slowly. Not used yet. The game interpolates between keys too
(`0x8005953C`: frame and a 4.12 fraction rounded at half a tick).

**Which pose** (handler `0x8008389C`, AC +0x6C):

- In the air (states 0x40-0x4B from the input decoder `0x800853E0`,
  diagonals checked first): forward 26, back 27, left 28, right 29,
  forward-left 32, forward-right 33, back-left 34, back-right 35; turning
  30 / 31 (the d-pad's two turn masks, +0x292 / +0x294; which is left is
  assumed); the booster alone 25; nothing 24. This is the measured
  "rising 25, falling 24".
- On leaving the ground, the first air pose comes from the animation
  playing (table `0x80051240`): walking 1/2 → 26, 3/4 → 32, 5/6 → 33,
  8/9 → 28, 11/12 → 29, 14/15 → 27, 16/17 → 34, 18/19 → 35, a boost pose
  48-55 → 26, 27, 28, 29, 32, 33, 34, 35, else 24.
- Boosting along the ground (states 0x30-0x37, set from the walking
  animation by table `0x80051320`): forward 48, back 49, left 50, right 51,
  forward-left 52, forward-right 53, back-left 54, back-right 55. So the
  game has eight walking directions (3/4, 5/6, 16/17, 18/19 are the
  diagonals); the engine walks diagonally on the straight tracks for now.
- Sliding after a boost (state 0x38, table `0x800517F8`): by the speed's
  direction against the facing, sector = (ratan2(vx, vz) negated, less the
  facing, + 0x100) >> 9: 0-7 → 49, 55, 51, 53, 48, 52, 50, 54. That is the
  pose of a boost the other way (a brake): the measured "49 after letting
  go of a forward boost".
- Turning on the spot: 21 (a single pose in set 0).

**Poses missing from some sets** (checked on all 72): the ground-boost
poses 48-55 are not in the caterpillar sets (1-3, 57-62, 69-71) or the
four-legged sets (6, 40-47, 63-65); the blade swing 56 is not in the
weapon-arm sets (31-39, 66-68) or 63-65, 69-71. The test build falls back
to the nearest pose it has.

**Jump take-off** (22): the engine now counts its frames through the crouch
and into the air (before, its frame stayed at 0 and a standing jump showed
the first take-off frame until it landed). Set 0's take-off is 9 ticks,
the measured wait before lift-off.

## Aiming (2026-11-19)

Read from the VS engine (FDAT 209) and the main program; engine:
`src/model/acr_aim.{h,c}`, `acr_gen1_aim` (battle), drawn by the PC test
build. Before, the gun arm swung with the walk.

**Aim tables** (PA entry 0, header +0x14): a list of offsets from the
entry's start, then per table: u16 joints, s16 rest[3], min[3], max[3]
(the aim's range on x, y, z), then 20 bytes a joint: u16 node, s16
rest[3], weights for a negative aim[3], for a positive aim[3] (4.12). Set
0 has 7: 0 the hand-weapon arm (joints 29-32, rest x -1024 = arm forward),
1 / 2 the left / right back unit raised (fixed), 3 / 4 the cannon stance
(waist 23 on y, back unit, legs), 5 / 6 a back unit aiming +-512. The
weapon-arm sets have an 8th (table 7, used by AW-MG25/2, AW-30/3,
AW-S60/2, AW-DC/2). `acr-import` writes them after the animations
("aim N", "range", "joint" lines).

**Which table**: every tick the AC handler sets AC +0x84 = -1
(`0x80083110`), then the selected weapon's fire routine (by slot kind:
gun `0x80080DF4`, missile `0x80081888`, cannon `0x80081B18`) writes slot
+10 there (`0x80081000`). Slot +10 is weapon detail +3 (+1 on the right
back slot) - the part files' `firing_anim`, which is the aim table, not
an animation. Values on the disc: hand weapons 0, missiles 1, cannons 3,
rockets and WRR-10 5, weapon arms 0 or 7, two-slot back units 255 (none).

**Aim angles** (AC +0x7E / +0x80 / +0x82, lock routine `0x800800E4`): x
= the lock record's angle to the target + the view tilt (player block
+0x218) while the target is in the lock box (lock record +0x16 bit 2),
else the tilt alone; the target's angle off the facing, negated, on y
(cannons always, guns with detail +2 bit 3: weapon arms) or z (hand
weapons). Sight bit 2 (rockets): tilt only. Signs in the engine, checked
by drawing set 0: x + = down, y / z + = toward the AC's right.

**Pose** (`0x80059624`, after the main animation): clamp (`0x800595B0`)
rest + aim into [min + p, max + p] the short way round a 4096 turn, where
p = the first joint's parent's angles (`0x800148D0`: y = atan2(m02,
sqrt(1 - m02^2)), x = atan2(-m12, m22), z = atan2(-m01, m00)); delta =
clamped - rest. Each joint (not on the second layer): angle = rest +
delta x weight >> 12 (neg weight below 0), in place of the animation;
flags 0x1C (easing). The first joint also gets 0x20: its rotation is its
own, not its parent's x its own (position still from the parent). Eased
angles chase their targets by 1/8 a frame, snapping within 64 (fork
mapping). A new table: its first joint's angles become its drawn
rotation (`0x80059AB4`); the old table's joints lose 0x20 with their
parent's angles taken off (`0x800599AC`) and ease back into the
animation. Aimed joints skip the cross-fade (`0x80059C88`: flags 0x50).

The second layer (firing poses, table `b`, AC +0x6D): done 2026-12-03, `docs/feel/animations.md` "Firing layer". Not done: the
state check that skips aiming (AC +0x45 = 0x20 / 0x21; the engine skips
it during a blade swing), the game's lock angles (lock record +0x18 /
+0x1A; the engine aims at the target's position).

### Garage pose and the cannon tilt (2026-12-02)

- **Garage AC** (menu module, FDAT 206): built from the menu models (MENU_TMD, slots 3-14: core 4, legs 6, arms 5,
  head 3, booster 14, back units 9 / 10, hand 7, ...) by `0x80081248`, each placed by `0x80081550(.., slot, legs
  object, parent)`. The legs object's part (+0x80 = index 0xB) decides: legs id 21 and up and a back unit 28..51
  other than 47 get rotation x = 512 (object +0x44). The menu back models stand upright, so that is a 45 degree
  forward lean on quads and tanks only. ACR: `demo_model_garage_pose`.
- **Selected cannon tilt checked**: at a level aim the clamp is inside its range (parent angles 0, also kneeling:
  z -170 only), so the pivot sits at its table rest: biped 1024, quad / tank 0, both level forward. Aim range on x
  is -681..454 around that, weight 3416 / 3076: up to about 50 degrees up (plus the waist, about 60 in all) and
  30 down. Near-vertical frames in play are a full look up or the deploy swing (barrel -2048 to 0 through upright).
  The earlier note "joint 39 clamps to min at level aim" did not hold in a fresh check.

## Camera swing and the FCS box (2026-11-19)

Play-test: the camera's focus felt off; the FCS doesn't tilt and sway as
in Master of Arena. From the VS engine:

- **Camera angles** (camera record +0x2C pitch, +0x2E yaw; `0x8008774C`,
  once a tick, unless `0x80097EAC` bit 0x2000): they turn
  (`0x800136E0`) toward
  - 3/4 of the target's angle from the view (lock record +0x18 / +0x1A,
    v - (v >> 2)), **64 a tick**, while the latest missile launched at the
    target is still flying (player block +0x1C, cleared when it dies,
    `0x80081934`);
  - else 1/2 of it (v >> 1), **20 a tick**, while the selected weapon's
    sight sees the target (lock record +0x16 bit 1, set by the sight sweep
    `0x80078230` with the outer lock box);
  - else 0 (the default at `0x8003EA48`), 20 a tick.
- **Chase camera** (`0x800878FC`): pitch = view tilt (+0x218) + camera
  pitch, clamped to +-800; yaw = facing + camera yaw - 2048. The eye sits
  half the camera distance (650 / 2) out along it, 40 higher; the look-at
  point 650 / 8 the other way, from a follow point 186 up the AC
  (`0x80087B90`: AC y - height + height / 8). Each tick the eye moves a
  quarter of the way to its spot (+0x0E = 2) and the look-at point half.
- **The FCS box** (HUD sight `0x800576E0`) is not a fixed screen box: it is
  a frame 16,384 out along the AC's facing (and view tilt), drawn through
  the camera. So when the camera trails a turn, or swings toward the
  target, the box drifts off the screen's centre and the target and box
  meet part way.

Engine: `acr_gen1_fighter.cam_pitch / cam_yaw` (battle, per tick), the PC
shell's camera and lock box. The box size is unchanged (it uses
`ACR_GEN1_BOX_UNITS`); the sight's own corner sizes (slot +28 / +30, the
inner box, x 4 sine) are not brought over yet.
