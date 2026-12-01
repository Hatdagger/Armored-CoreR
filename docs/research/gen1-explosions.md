# Explosions, missile looks and missile sounds (Master of Arena, 2026-12-01)

Static read of the owner's Master of Arena disc 1 (SLUS-01030): VS engine FDAT 209 (loads at `0x80050DD8`),
the effect model bank in FDAT 205, the main program (loads at `0x80011000`). `code` = read from instructions,
`?` = a guess or needs a live check. A tick = one Gen 1 step (22 a second).

## 1. The effect model bank (FDAT 205)

VS setup (`0x800559BC`) loads FDAT 205 and hands its first block to `0x80058730(40, block)`: the block is
`u16 count (32), u16 0`, then per slot `u32 size` and the model (size 4 = empty slot). The slots fill the model
table at `0x801A27FC + 4 x slot`, which pool draw kinds 0 and 4 read. Mesh layout as the part meshes
(`gen1-models.md`, "Mesh entries"): one piece, TMD object table at +0x18.

| Slot | Verts / prims | Size (game units) | What |
|---|---|---|---|
| 48 | 26 / 32 | 200 x 410 | missile body (every missile, flight table +0x17); also WG-RF/5, RF/P slugs |
| 49 | 26 / 64 | 1,680 across | WC-GN230 / AW-DC/2 shell |
| **50** | 42 / 80 | unit sphere, radius 4,096 | **the explosion sphere** |
| 53 / 54 | | 184 x 1,640 (54) | rockets, bazookas, WG-PB26 |
| 56 | 37 / 55 | 1,500 x 3,550 | WC-01QL / WC-IR24 / AW-XC5500 shell |
| 51, 52, 55, 60-65 | | | other shot models (WX-ED2 60, WX-C/4 65) |

Prims are TMD packets (`olen, ilen, flag, mode`): mode 4 textured, 8 quad, 0x10 gouraud, 2 semi-transparent,
**0x80 unlit** (a colour word in place of the normal index; the vertex indices follow it). The sphere is 80
unlit, semi-transparent textured triangles, colour 808080, tpage 0x37 (additive), palette 0x79D0: the fire
picture `fx-13.png` of RTIM 61. acr-import writes slots 48-65 as `fx/model-NN.txt` (one triangle a line).

## 2. Explosion records (`0x8009332C`, 48 bytes)

Spawner `0x8008C50C(owner, &pos, &hit record, record, carries damage)`: a pool record of draw kind 4 (rigid
model), model = record +0, a random turn on all three axes (record 19: only one), scale = record +2, growth
= +4, life = byte +1, colour = +0x22, update `0x8008A33C`. With "carries damage" set the hit record is copied
and the update calls the splash `0x8008839C` each tick between last tick's scale / 4 and this tick's.

Each tick (`0x8008A33C`): scale += growth; growth += +6; colour bytes += +0x26..+0x28 (signed).

| Rec | Life | Start | Growth | Change | Falloff (+8) | Colour step | Used by |
|---|---|---|---|---|---|---|---|
| 0 | 15 | 100 | 512 | -26 | 9,000 | -15 | big: WG-PB26, AW-DC/2, the timed shells |
| 5 | 10 | 100 | 400 | -40 | 4,600 | -22 | medium model shots; missile flight kinds 2-4 |
| 18 | 20 | 200 | 1,000 | -29 | 15,000 | -11 | missile flight kind 5 (WM-AT) |
| 4 / 10 | 5 | 100 | 300 | -40 | 2,200 | -40 | `?` |
| 7, 8, 9 / 13-15 | 3-8 | 500 | 500-600 | | | | `?` |
| 16 | 32 | 1,000 | 2,000 | -30 | | -5 | `?` (the AC wreck?) |
| 17 | 10 | | | | | | model 61 `?` |

Colour starts at 240 (0xF0) for all. Final scale: #0 ~5,050, #5 ~2,300, #18 ~14,700.

**Size, open.** The splash reaches scale / 4 (#0 1,262, #5 575, #18 ~3,670). The draw (kind 4, `0x8006288C`)
scales the 4,096-radius sphere by `ScaleMatrix(scale)` (`0x800149FC`: scale / 4,096), which read literally
makes the sphere 4x the splash (a grenade over 5,000 across); ACR draws it at the splash's radius. A live look
at a grenade burst next to an AC settles it.

## 3. Missiles: what the disc does that ACR doesn't yet

Missile update `0x8008907C`, spawner `0x8008B070`.

- **Body**: pool draw kind 0 (a posed model), model 48 for every flight kind (flight table +0x17 = 0x30).
  ACR draws a flame plume and a glow instead.
- **Exhaust**: every other tick while the motor burns (pool +0xCA toggles), `0x8008A660` drops a billboard
  (kind 2) at the missile: sprite = flight +0x08, size = flight +0x0A. Kinds 0, 9, 11: sprite 35 (white
  flare) size 40; kinds 1, 10: 36 (orange) 100; kinds 2-5, 8: 36 (orange) 200; kind 12: 37 (blue) 200.
  (So the owner's "thin white line" is right for small missiles; the big ones leave larger orange flares.)
- **Sounds**: at ignition (age = delay) sound **2** at volume 110 (`0x80052E70`), not at launch; a kind-3
  split's children are silent (+0xC2 = 0). While flying, sound **12** is kept playing on the missile
  (`0x80052B18(12, voice by pool index, missile, velocity, 60, 4000, 0x10CC, 0, 500)`: a positioned loop with
  a Doppler velocity `?`). Kind 4 plays sound 2 at launch and the loop during its rise.
- **Hit** (`0x800895B8`): debris word (flight +0x24), damage, a blast ring on a stage object (`0x8008BB78`, flight
  +0x20 / +0x16), the flash word (flight +0x20), then for kinds 2-7 the explosion record (5, or 18 for kind 5)
  with attack / 8 and impact / 4 (sp+0x58 built at `0x800896C0`). **Done in ACR (2026-12-01).**
- Life running out: only the flash word, no blast.

## 4. Timed shells and grenades

WC-GN230 / WC-IR24 burst: sound 7 at 127, three explosion record 0 spheres 3 ticks apart, the first carrying
the whole hit (`heavy-back-cannons` mapping). WG-PB26 and AW-DC/2 (model shots, record 0): flash word, then
one sphere with attack / 8. AW-DC/2's flash record 7 (no hit sound) `?`.

## 5. Timed shells in flight (`0x80089B64`)

Shell table `0x8009331C` (14 bytes, by pool +0x32): GN230 row 0 = sweep box 20 / 40, light 1600, colour
`fac896` (+9). Each tick, unless it bursts: the area light (`0x8005B96C`, strength +4, colour +9) and the white
lens flare billboard (`0x8008A660`, sprite 35, size 500, life 0: that tick only). Burst: sound 7 at 127 with
near / far 12,000 / 14,000, attached to the shell (`0x80052D9C`). No flight sound and no smoke. The fire sound
(cannon fire `0x80082084`): id 0 (GN230) / 53 (IR24) at 120, at the muzzle (`0x80052E70` = `0x80052D9C` with
near / far 8,000 / 10,000). Model shots (C, `0x8008E8C4`): their own sound (C +8) at 100 at the muzzle.

## 6. Weapon arms

From the import's part files (C record +0x17) and the energy shot update `0x8008D584`:

| Arm | Shot | End |
|---|---|---|
| AW-DC/2 (arm grenade) | C model 49 | explosion #0 (big) + flash; flash record 7 (no hit sound) |
| AW-XC5500 | C model 56 | explosion #5 (medium) + fireball flash 340 |
| AW-XC65 (plasma arm) | D energy streak, sprite 34 | on an AC: hot-glow flash 256, 31 chips; on a wall / floor: **explosion #11** (same growth as #5) with attack / 8, impact / 4 (`0x8008D68C`: life out, end point set at fire time, surface kind 1, shot sprite 34) |
| AW-RF105, AW-RF120, AW-R/4 | C models 53 / 54 | no explosion model: fireball flash only |

D shots precompute their stage end point at fire time (+0x2A..+0x2E, surface kind +0x30: 1 plain, 2 special
= blast ring `0x8008BA40`, 0 = none in range). Only sprite 34 (AW-XC65) turns the plain end into an explosion.

## Next, not done

Missile body model 48 and the exhaust flares from the flight table; the ignition / flight-loop sounds;
shot models 49 / 53 / 54 / 56 for grenades, rockets and the laser cannons in flight; the size question in 2.
