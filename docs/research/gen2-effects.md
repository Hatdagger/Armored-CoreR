# AC2's weapon and hit effects

How Armored Core 2 (USA, SLUS_200.14, AC2DATA.BIN) stores and runs its weapon effects, and how ACR
uses them for Gen 2 ACs. Read from the disc and the game code, 2026-12-17 (Gen 2 project).

## Where they are

| Disc file | What | Layout |
|---|---|---|
| 1 | The effect pictures: 180 textures (170 4-bit, 10 8-bit) | Pack at 0x8000: u32 total size, u32 count, then 16-byte entries (offset from 0x8000, TEX0-style size and format). The pack runs past the end of file 1 into file 2's first 0x1450 bytes (files are contiguous on the disc), so the importer joins files 1, 2 and 3 |
| 2 | The effect models: 356 models, and 46 more textures | Pack at 0x8000: u32 count (356), u32 total, u32 offset of its own texture pack (0x95E10), then entries (u16 id, u16 kind, u32 offset). Kind 3 models use file 1's pictures, kind 0 file 2's |
| 10 | The effect table and the ballistics table | File 10's pack (loaded at 0x1021B0): block 1 at file offset 0x180B0 = ballistics (gp-0x4D14), block 2 at 0x280B0 = weapons (gp-0x4D1C), block 3 at 0x300B0 = effects, 512 records of 0x100 bytes (gp-0x4D10) |

Pictures by index (file 1): 0 haze, 2 flare, 3-18 star-burst sparks, 23-47 an explosion fireball (25 frames),
49-64 dark fire and embers, 66 debris, 67 comet, 68-83 flames, 86 cloud, 90-107 white smoke puff, 108-115 dust
spray, 120-131 energy ball and ring, 132-147 a sideways flame, 148-179 wavy streaks.

### An effect model

u32 flags, 0, u32 mesh count, 0; then 0x50 bytes a mesh: position[3] 1, rotation[3] 1, scale[3] 1, u32 strips,
strip offset, vertex count, position offset, 0, end, 0, -1. **Mesh m's offsets are shifted** by the previous
meshes' vertex count x 16 (real offset = given - shift). A strip: u16 corners, u16 (9 or 11), u32, TEX0 (u64),
16 bytes, then 32 bytes a corner: u16 position index, u16, u32, float u, float v, 4 floats colour (128 = 1.0).
Positions are x y z 1. AC2's axes are y down, forward -z; acr-import turns them into ACR's (x, -y, -z).

### An effect record (0x100 bytes)

| Offset | What |
|---|---|
| +0 | flags (0x80: rides along with what spawned it) |
| +1 | type (0-37; init table 0x3CC480, e.g. 5 a plain model, 6 a flipbook burst, 10/11 streaks, 13 a solid body) |
| +2 | draw flags: 0x08 added on (glows), else blended (0x44: rockets, missiles) |
| +8 | life, frames (60 a second); 1 = as long as what carries it (a shot) |
| +0xA | frames a picture (age divisor) |
| +0xC, +0xE | model id, and how many models in a row make a flipbook |
| +0x10 | u16[4]: the colour curve's key frame per channel (0 = no key) |
| +0x18 | u16[3]: the scale curve's key frame per axis |
| +0x1E | a second effect it brings (a rocket's flame) |
| +0x20 / +0x30 / +0x40 | colour at the start, the key and the end, RGBA (128 = 1.0) |
| +0x50 / +0x60 / +0x70 | scale at the start, the key and the end, xyz |
| +0x80 | spin a frame |
| +0x90 | light radius |

Spawn: 0x18AD38(id, ...) -> create 0x18AB90 (model pointer = 0x2F4D00 + model x 0x180, position +0x80,
direction +0x90, scale +0xA0, colour +0xB0). Age and frame: 0x1949A0. Curves: 0x194A50, three keys, linear.
A key frame of 0 is read as "no key", straight from start to end (the bazooka's muzzle smoke 0xAE has a key
scale of 1 x 1 x -1 that would make it 50 units wide on frame 1 otherwise).

### Which weapon uses which

A weapon row's projectile id (weapons block) picks a ballistics record: +0 kind, +2 the shot's effect (one per
projectile, count +4), +6 the hit effect (kept at shot +0xC8), +8 and +0xA two muzzle effects spawned and
attached when the shot is made (loop at 0x1A1DF0). Projectile code: 0x1A16A8 / 0x1A1600-0x1A19A8, kinds 0x3EB5F0
(kind 2 bullet 0x1A1DB8; shot effects spawned 0x1A2048).

Examples: ZWG-RF/37 (row 32): shot 0x97 (type 11, a tracer: start 3 x 3 x 6, orange), muzzle 0x96 (type 5,
a flash cone, 7 frames), hit 0x15. Bazookas (rows 44-46): shot a rocket body (type 13, solid) with a flame
0x20, hit 0x39 (type 6, a 25-picture fireball over 35 frames). KARASAWA-MK2 (row 51): shot 0xBD (type 11, a
long blue bolt), hit 0x3D (type 20, a flat ring). Grenade launchers: hit 0x6B (type 6, 16 pictures).

A destroyed AC part (code 0x140480): kind 0 smoke cloud 0x34, kind 1 **sparks 0x37** (an 8-picture star-burst,
8 frames), kind 2 fire cloud 0x35, kind 3+ 0x36.

## What ACR does with them (PR "[Gen2] AC2's own weapon effects")

- **acr-import** writes `gen2/ac2/fx/`: `tex-NNN.png` (0-179 file 1, 200-245 file 2) and `fx.txt` (every
  model as triangles in ACR's axes with its picture, every record that has a model, and each weapon row's shot,
  hit and muzzle effects). Needs RE-IMPORT DISC for AC2. `tools/acr_import/acr_fx_ac2.c`.
- **The game** (`src/platform/sdl3/fx_gen2.c`, called from `fx.c`, only with `ACR_GEN2`): a shot fired by a Gen 2
  AC (fighter `gen2`) from a weapon with an AC2 row gets AC2's two muzzle effects, its shot effect drawn on the
  shot every frame, and on a hit AC2's hit effect; none of Gen 1's looks. Sizes: 1 AC2 unit = 20.875 world units.
- **Choices not read from the code** (to check against the real game):
  - Streak types 10 and 11 are drawn trailing behind the shot (their models run 0 to +z; drawn ahead, a laser
    bolt would reach 1,000 units past its own shot). A rocket body (type 13) is modelled behind its nose already.
  - A bullet's hit record (+6) is a type 11 streak (0x15: a 35-unit blue line), not a flash, and where AC2
    uses it is not traced; ACR shows the part sparks 0x37 there instead. Records of type 10/11 on +6 are
    treated this way; explosions (type 6) and energy rings (type 20) are used as they are.
  - A flat picture (no depth) faces the camera; anything else keeps its forward along the shot.
  - What the 38 types do beyond "a model with curves" (sub-effects with their own life, lights, trails,
    spin rules) is not traced. One-frame sub-effects (a rocket's flame) are drawn with their shot.
- **Missiles (2026-12-17, part 2)**: a Gen 2 AC's missile is drawn as its row's own shot record from AC2 (rows
  64-71: records 0x23 / 0x11 type 15, 0x1B type 16 = **model 1**, a dart 0.6 x 0.6 x 1.5 AC2 units with the nose
  at 0 and the body behind; 0x10 type 29 = model 160, a 4 x 4 x 5 body scaled 0.6 -> 1.8 over its flight),
  pointed along the missile's heading. Their ballistics records have no hit effect (+6 = 0) and what types
  15 / 16 / 29 spawn while flying (smoke, flame) is not traced, so the exhaust flare, trail and blast stay Gen 1's.
- **Not yet**: missiles' own exhaust and blast (above), the booster flame (records
  0x1FC/0x1FD found from code 0x22F308, but at their own scale the flame is twice an AC's height, so the
  reading is doubtful), a destroyed Gen 2 AC's blast, light from the effects (FLASH LIGHTS), blades.

## Tools

`tools/gen2/fx_view.py <import>/gen2/ac2/fx ID...` draws effects over their life from the exported `fx.txt`,
with an AC-tall bar for scale, using the same rules as `fx_gen2.c`.
