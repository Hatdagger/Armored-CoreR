# Gen 2 (Armored Core 2) AC models

First notes, 2026-11-27: enough to put one complete AC2 AC in AC TEST.
Code: `tools/acr_import/acr_models_ac2.c` (import), `src/platform/sdl3/gen2_ac.c`
(drawing). Disc: Armored Core 2 USA (SLUS-200.14).

## AC2DATA.BIN

- First 32 KB: `u32 sector, u32 sectors` pairs; the pair's index is the file
  id. Files are not compressed.
- **The table's offsets are 16 sectors (32 KB) early** (solved 2026-11-27,
  session 4; `gen2-archive.md`): a file really starts at table offset + 16
  and runs to the next file's start. The import checks the start against the
  file's header (part model, or a JOIN package with its category index),
  trying +16, 0, +32, -16, and otherwise uses +16, as `tools/gen2/split_bin.py`
  does. Every part file then has its model header at 0. (The first version
  read the table offset as is and found models at 0 or 0x8000, reading 32 KB
  more to catch tails that ran into the next id: no longer needed.)
- `acr-import <split folder>` reads split_bin.py's output
  (`<group>/NNNNN.bin`) instead of the disc.

## Part model

- Header: `u32 mesh count, u32 bytes, 0xFFFFFFFF, 0`.
- Per mesh 16 bytes: `u32, u32 chain start, u16, u16, u32 0`. Mesh m's DMA
  chain runs from its start to mesh m + 1's (the last to the header's size).
- Per mesh a 0x50 block: joint position (3 floats), rotation (3 floats),
  scale, counts/offsets, -1 (likely the parent; all -1 so far).
- Geometry: VIF UNPACK V4-32 (0x6C) blocks. Each is a GIF tag (NLOOP =
  vertices, triangle strip) and per vertex 4 qwords: position, normal, UV,
  colour (128s).
- Vertex = joint position + vertex. **Parts are stored already assembled**:
  the joint positions place every part where it goes on a standard AC, so a
  core, head, arms, legs and booster drawn together make the AC without a
  skeleton. Hand weapons (and some heads) sit at 0 and go on the hand (the
  arms' last joint).
- AC2 space: y down, the AC faces -z. Gen 1 model space (what the import
  writes): y and z negated, so x stays and the AC faces +z.
- The joint positions are the pivots: legs are hip, then per side thigh,
  shin, foot (+ a piece); arms per side shoulder, upper arm, forearm, hand.
  Walking and aiming can be built on them later.

## Ids (checked by drawing them)

| Ids | What |
|---|---|
| 301-306 | cores (+ 4 joint pieces each: shoulders, back mounts) |
| 310-325 | boosters (a pair on the back, x +-0.88) |
| 332-342, 351 | heads (some at 0: put on the core) |
| 352-373 | arms (8 meshes: 4 a side) |
| 381-411 | legs |
| 501-525 | right-arm weapons (at 0) |
| 561-569 | left-arm weapons |
| 601-632 | back units (681-712 is the same set again) |
| 761-768 | extensions |

Low-detail copies follow at +600 (951 = 351's). Not placed yet: 421-492,
531-555, 581-589, 641-672, 721-752, 781-828.

Shop package (F block) per model, k-th model = k-th package of its
category: cores 3420, heads 3400 (351 = 3411), arms 3430, legs 3460,
right weapons 3700, left weapons 3730, back units 3620, extensions 3600.
Checked by the TEX0 values (each category's models use the TEX0s its
packages hold). Two gaps: boosters use a TEX0 (…9e80) that is in none of
3500-3506, so they stay untextured; arms have 23 packages (14 with three
textures, 9 with two) but 22 models (13 and 9). Since 2026-12-07 (step 2,
part 3) the split follows the textures: B 352-364 (the arms' third TEX0)
are the 14 arm units F 3430-3443 (13 models: the last, EAN-MHKS, is drawn
with B 364, VISE's, a guess), and B 365-373 (only the two TEX0s every arm
shares) are the 9 weapon arms F 3444-3452 (ZAW-2/SAMURAI, EAW-MG-03, EAW-BZD,
EAW-DC10, ZAW-XP/T9, ZAW-SPLASH, ZAW-LC/NPM, EAW-H801, EAW-S604) in order.
So EAW-S604 (rank 13 Stoic's arms) is B 373.

## Textures

- A GIF A+D packet sent to VU address 256 before a mesh's strips sets
  register 0x06 (TEX0_1): the strips after it use the package texture whose
  header holds the same TEX0. TEX0 0 = untextured.
- Texture: 0x20 header (`total, pixel bytes, count, 0, TEX0`), linear 4- or
  8-bit pixels, then the palette (8-bit: CSM1 row swap). Alpha x2, 0x80 =
  opaque. Greyscale: the game tints them with the paint.
- Untextured lone triangles are markers (muzzle, mounts, head camera, feet):
  left out of the OBJs, empty nodes in the glTFs.
- Still untextured: boosters and some leg and core pieces with a TEX0
  outside their own package (probably a shared page).
- The arms' extra TEX0 (0x8007af05dd309fd0: TBP0 0x1fd0, 8-bit, 128 x 128) is
  the **emblem**: all 23 arms models (B 351-373) draw exactly one strip with
  it, a square (UV 0-1) on top of the left shoulder (mesh 0, +x side, facing
  up). acr-import gives it the glb material `emblem`; ACR draws the pilot's
  emblem there (2026-12-17). AC2's 40 preset emblems are F 3800 (a JOIN
  package of 40 such 128 x 128 textures, alpha 0x80 = opaque), written as
  `gen2/ac2/emblems/NN.png`.

## glTF

`parts/<kind>/NNNN.glb` and `test-ac/ac.glb` (binary glTF 2.0, textures
embedded): a node per mesh at its joint, rotations from the 0x50 block
(R = Rz Ry Rx, unconfirmed), parents inferred (none are stored: arms and legs
chain each mesh to the previous one on the same side, centre pieces hang off
mesh 0), markers as empty child nodes, the hand weapon under the right hand.
Axes as the OBJs (y up, right hand at -x) in AC2 units; the test AC's root
lifts the feet to 0. Same output as `tools/gen2/gltf.py` (65 nodes, 27
meshes, 12 textures for the test AC).

## The test AC

core 301, head 332, arms 352, legs 390, booster 310, arm weapon 501 on the
right hand. `<import>/gen2/ac2/test-ac/` (`ac.glb` with its textures
inside, `build.toml`); every part on its own in
`<import>/gen2/ac2/parts/<kind>/NNNN.glb`. (Imports before 2026-12-17 also
wrote `.obj` / `.mtl` / loose PNG copies, never read: docs/research/gen2-import.md.)
AC TEST draws it textured (PS2 modulate: texel x vertex colour x 2).

## Gen 2 AI opponents (2026-12-07, roadmap step 2)

acr-import assembles more ACs the same way (`k_builds` in
`acr_models_ac2.c`), each named by its parts' shop packages (F ids): the
model from the B block (k-th package = k-th model), the numbers from the
package records. Folders `gen2/ac2/acs/NN-<name>/`, listed with the test AC
in `gen2/ac2/acs.toml`. `build.toml` now holds every number the compile
(`acr_gen2_compile.h`) and the body (`acr_gen2_body.h`) read, and the Gen 1
Gen 1 parts of its weapons (hand_part, blade_part, back_l_part,
back_r_part); `src/gen2/acr_gen2_acfile.c` reads it.

| Folder | Head, core, arms, legs | Booster, FCS, generator, radiator | Weapons (right, left, back L, back R) |
|---|---|---|---|
| test-ac | ZHD-GE/OHR, ZCX-F/ROOK, ZAN-414/SLA, ELN-STVM | EBT-GE, DOX-105, HOY-B999, RBG-CM6 | ZWG-RF/37 |
| 01-light-mg | ZHD-2000/SV, ECL-ONE, ZAN-303/S, ZLN-EK1/SRRT | ZBT-H4/T, DOX-ALM, GR-XR/15000, RPS-MER/SA | ZWG-AR/K, ELS-2772, EWM-S612, - |
| 02-sniper | ZHD-MO/EGRET, ZCL-XA/2, EAN-02-BG, ZLN-XA1/FA | EBT-V55, VERTEX-124/EE, GPS-VA, RBG-CM6 | ZWG-SRF/8, -, ZWR-S/60, ZWR-S/60 |
| 03-heavy-bazooka | EHD-GN-92, ZCH-GR/1, ZAN-707/E, ZLN-2A/GR | ZBT-Z1/ARTERE, DOX-125, HOY-B1000, RRX-COT-1000 | ZWG-BZ/S55, -, -, EWC-GN44-AC |
| 04-plasma | ZHD-8008/S, ECM-XR00, EAN-CEX, ELN-2002AT | ZBT-GEX/3000, LODD-BLAZER, GPS-BVX/10, RPS-MER/A3 | ZWG-HC-IR/K99, ELS-3443, EWM-S602, - |
| 05-reverse-joint | ZHD-06/RW, ZCX-F/ROOK, ZAN-616/AUR, ZLB-3322/OP | EBT-GE2100, DOX-PG2, GR-XR/SEED, RPS-MB/MKD | ZWG-XP/400, ZLS-400/SL, ZWM-LD2/1DA x2 |
| 06-karasawa | EHD-NIGHTEYE, ECH-D4, EAN-MWZ, ZLN-9001/A | EBT-GR4300, LODD-8, HOY-BV2500, RRX-COT-1550 | KARASAWA-MK2, ZLS-T/100, ZWM-M24/1MU, EWM-S602 |

Each AC is under AC2's weight limit (everything but the legs against the
legs' limit) and its generator's output.

These are not AC2's arena Ravens (roadmap step 3 reads those off the disc).
Humanoid light, mid and heavy, and light reverse joint motion sets have 33
nodes (heavy humanoid) or 32 (the same layout without node 32, the ground
track, and with node 31, the leg back piece, unused), so the biped node map
covers them. Since step 2 part 3 the other legs are mapped too: heavy
reverse joint (legs group 3, 34 nodes), four legs (5, 36), caterpillar (6,
30) and hover (7, 36). Their first 12 nodes (centre, waist, head, arms) are
the bipeds'; legs mesh m is driven by node 22 + m. Leg mesh parents (none
are stored; checked against the nodes' rest offsets):

| Legs | Meshes | Parent of mesh 0..n |
|---|---|---|
| heavy reverse joint | 11 | -1 0 1 2 3 3 0 6 7 8 8 |
| four legs | 13 | -1 0 1 2 0 4 5 0 7 8 0 10 11 |
| caterpillar | 7 | -1 0 0 0 0 0 0 |
| hover | 13 | -1 0 1 1 0 4 0 0 7 7 0 10 0 |

Parts are stored assembled at biped height, so on these legs the waist sits
on legs mesh 0 (the OBJ shifts everything above the legs by the difference);
in ac.glb four legs, heavy reverse joint and caterpillar put legs mesh 0 and
the waist at the motion set's centre (node 1 at rest), so spread legs reach
the floor. Hover keeps the parts' height (its set's centre floats 2.9 m up).

Motion keys (fixed 2026-12-07): each 0x80-byte key starts u16 frame, then
u16 = frames to the next key (0xffff on the last), not the next key's frame.
Clips read before this stopped after their second key (since PR #345), so
walks looked stiff.

Boosters (2026-12-07): B 310-325 hold seven different models, some stored
more than once (310-314 are one model, then 315/316, 317/318, 319/320,
321/322, 323/324 are pairs, 325 is alone): seven models for the seven
boosters (F 3500-3506). No record names a booster's model, so they are
matched in order (EBT-GE 310, EBT-GE2100 315, ZBT-H4/T 317, EBT-V55 319,
ZBT-Z1/ARTERE 321, ZBT-GEX/3000 323, EBT-GR4300 325). A best guess, to check
against AC2's garage; boosters are still untextured.

Left-arm parts: F 3730-3734 are the five laser blades (ELS-2772, ELS-3443,
ZLS-400/SL, ZLS-T/100, LS-MOONLIGHT) = B 561-565 (ELS-2772 and ELS-3443 share
a model), F 3735-3738 the shields = B 566-569. Blade record words (from
+114): w0 weight, w1 drain, w8 energy a swing, w12 attack. A blade sits on
the arms' last mesh on +x (the left hand). Shields (step 2, part 3) are drawn
there the same way; what they do is in gen2-archive.md "Shields" (2026-12-10).

Back units: F 3620-3651 = B 601-632 (the right-side model, reaching to -x)
and F 3660-3691 = B 681-712 (the same unit for the left side, reaching to +x).
Corrected 2026-12-17 from the code: AC2's loader (0x1B1D78 / 0x1B1E64) loads the
record's slot 10 (back right, "...rn") from B 600 + k + 1 and slot 11 (back left,
"...ln") from B 680 + k + 1, and hangs them on the core's mount markers 2 and 0
(markers carry their number in the vertex colour's red: 0 at +x, 2 at -x;
0x13E3D8 finds them, 0x13A200 places the units). So each unit hangs outboard. Weapon rows 64-81 and 82-87
(the EWX/ZWX ones); 3638-3644 are magazines and radars, 3651 the stealth unit.
They are stored at 0, barrels forward. On the AC they go on the core's two
back mount markers (core mesh 0's markers off the centre line, +x the left),
as stored. (The motion set's nodes 10 / 11 are children of nodes 7 / 8, the
forearms, 60 degrees at rest: not the back mounts. Corrected 2026-12-10.)

How AC2 folds a cannon (2026-12-10): each back unit has its own motion bank,
B 641 + k for the right unit B 601 + k and B 721 + k for the left B 681 + k
(u32 count, then 16-byte rows from +0x10: row 0 empty, row r = motion r - 1,
u32 number, u32 offset). Motion 0 is the rest pose; the weapon row's byte
0x12 (1) is the deploy clip and 0x13 (2) the stow clip, played on the back
model object (AC +0xC50 / +0xC54) by `0x1482E0` / `0x1481D0`, a clip the bank
doesn't have skipped. Laser (3633), plasma (3635) and pulse (3637) cannons
rest with node 1 (the barrel) at -180 degrees about x, folded back, and
deploy to 0 over 40 frames; laser and plasma stow over 40, the pulse cannon
has no stow clip (it stays out once used). The grenade launcher (3634) is the
same with no stow (its 60-frame clip has the barrel out by frame 40). The
chain gun (3632) has no motions and the linear gun (3636) only opens its
sides 45 degrees: neither folds. Missile launchers animate too (base and
hatches); not used yet.

acr-import reads the bank (`back_fold_read`) and writes `fold_back_l/_r` only
for a unit that folds, with `fold_angle_*` (radians, rest - deployed: -pi),
`fold_frames_*` (40) and `fold_stow_*`. gen2_ac.c turns the barrel meshes
(mesh 1 and up, together about mesh 1's mount: the models have more meshes
than the clips have nodes) by that angle while the cannon isn't the picked
weapon, over that time, and leaves a unit with no stow out once deployed.
Imports from before keep the old stand-in (75 degrees up, a quarter second).

Weapon arms (step 2, part 3): their gun is weapon row = record word 21
(+156; MG-03 127, BZD 128, DC10 129, XP/T9 130, SPLASH 131, LC/NPM 132,
S604 133, H801 134). They are written as Gen 1 weapon arms (arms index 12
and up are the gun there) at 40 + k in `parts/arms/gen2-ai`, borrowing a
Gen 1 weapon arm's look (MG-03 AW-MG25/2, BZD AW-RF105, DC10 AW-DC/2,
XP/T9 and SPLASH AW-XC65, LC/NPM AW-XC5500, H801 AW-30/3, S604 AW-S60/2);
build.toml `arms_part`. ZAW-2/SAMURAI (a blade arm, no row) is left out.

The right-arm weapons (all 25, F 3700-3724 = B 501-525) are written as Gen 1
hand parts at 40 + k with AC2's numbers; their shots borrow the look of the
Gen 1 hand part of the same type (rifle WG-RF35, sniper WG-RF/5, machine
gun WG-MGA1, hand gun WG-HG512, bazookas and hand rocket WG-B2120, pulse
WG-XP1000, laser WG-1-KARASAWA, energy machine gun WG-MG500/E, plasma WG-XC4,
grenade WG-PB26, flamethrower WG-FG99). Shotguns and the spread bazooka fire
AC2's projectiles a shot (ballistics +4); their spread is a guess.

## Size against Gen 1

**Step 2 (2026-12-07):** every Gen 2 AC is drawn at the same metre scale,
x83.5 (1 AC2 metre = 20.875 Gen 1 world units), so a heavy AC2 build stands
taller than a light one, as in AC2 (the seven above: 9.8 to 10.8 m). No
evidence yet for another Gen 1 to Gen 2 size ratio: gen2-movement.md,
"Scale", finds walk, boost and rise speeds agree within about 10% at this
scale.


Not settled. What we have:

- Gen 1: an AC is 212 world units tall (body height, also the camera's) =
  848 model units; legs piece centre at 462.
- AC2: the test AC is 10.16 AC2 units sole to top, hip joint at 7.2.
- AC2's legs are longer for the body: matching the hip (x64) makes Gen 2 ACs
  a quarter shorter than Gen 1, matching the height (x83.5) puts Gen 2 hips
  higher.

Default: **the same height (x83.5, `ACR_AC2_SCALE`)**. Fan-calculated sizes
are not used. To settle it from the games themselves: each game's speed is
shown in km/h, so km/h against world units per tick in both programs (Gen 1:
`docs/research/gen1-movement.md`; AC2: needs SLUS_200.14) gives metres per
unit in each, and the AC heights in metres follow. AC2's own body height
(its collision box) would also do.

## Not done yet

- Animation (rigid model; the joints are known).
- Gen 2 stats and handling: the opponent runs on its Gen 1 build.
- Back units and extensions on the AC (mount markers), the low-detail
  copies, Another Age.

## Animations in ac.glb (session 8, Gen 2)
`acr-import` now writes the test AC's motion set (B 453 for ZCX-F/ROOK + ZAN-414/SLA + ELN-STVM) into `test-ac/ac.glb` as 75 named glTF animations (`02_walk_loop_dir0`, `38_land`, `56_kneel_backL`, ...; 60 fps, linear). Node map from `tools/gen2/skeleton.py`: arms and legs get each joint's rotation, the core's first mesh (waist) gets node 3, the legs' first mesh gets the pelvis (22), both get the centre's (node 1) movement. Head, arms and booster now hang under the waist so they follow its twist. Only biped sets (33 nodes) are exported; other leg types are skipped. The game draw (`gen2_ac.c`, OBJ) is still static: AC TEST animating in-game needs the renderer to use these node transforms.

## Gen 2 hand weapons in the Gen 1 garage (2026-11-28, Gen 2)
`acr-import` on the AC2 disc also writes AC2 right-arm weapons as Gen 1 hand
parts, so a Gen 1 AC can fit and fire them (table `k_gen2_hand` in
`acr_models_ac2.c`; first one: **ZWG-RF/37**, B 501 / F 3700, hand index 40):

- `parts/hand/gen2/040-ZWG-RF_37.toml`: Gen 1 part format, `generation = "gen2"`.
  Price, weight, drain (shop record +36, +114, +116), attack, ammo, ammo price
  (file 10 weapon row = record +132) are AC2's own numbers: no
  cross-generation balancing. Raw AC2 values kept under `[gen2]` (`gen2_ammo_heat`...).
- Converted to keep AC2's real distances and timing: range and shot speed by
  AC2 unit = ACR_AC2_SCALE / 4 world units, 60 AC2 frames a second, 22.003 Gen 1
  steps a second. RF/37: range 467 -> 9749, velocity 8.0/frame -> 455 a step,
  reload 33 frames -> a shot every 12 steps (WG-RF35: 13).
- Impact: AC2 weapon row w15 (was "stun, probably"). Same scale as Gen 1's
  detail +0x16: bazookas B2120/B2180 15/28, AC2 BZ-B1100/BZ-S55 15/28. RF/37 = 1
  (WG-RF35 3).
- Behaviour from the type until Gen 2's own is mapped: lock, sight, firing
  animation, shot look and sound as WG-RF35 (RIFLE).
- `models/hand/40` and `models/menu/hand/40`: one piece around the grip (AC2
  keeps hand weapons at 0), joint [0,0,0] so it is drawn at the hand node.
  Textures stacked into one greyscale atlas.
- Not checked in game yet: the grip orientation against Gen 1's hand node.
  Heat on Gen 1 targets (heat -> burn) is a later step.
