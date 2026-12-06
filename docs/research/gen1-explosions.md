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

**Size, settled (`code`): the sphere's radius is scale / 4 world units, the splash's.** The rigid draw
(`0x8006288C`) builds object rotation x `ScaleMatrix(scale)` (`0x800149FC`: scale / 4,096) and multiplies it by
the matrix at `0x801A9AF0`, which is the view rotation scaled by a quarter: the AC draw uses the same matrix in its
near case (`0x80062294`) and the full view `0x801B9AC0` with the translation x 4 and shift 2 in its far case
(`0x800622E4`), and the renderer map (ACG1PLUS `renderer.md`) reads that as "a model unit is 1/4 of a world
unit". The translation is position - eye in world units, unscaled, and `0x801A2564` (the shift) is set to 0. So a
model vertex at 4,096 lands scale / 4 world units out: #0 grows to ~1,262, #5 ~575, #18 ~3,670, the same shell
the splash `0x8008839C` hurts with. ACR already draws it so (`fx.c` `domes_draw`, `rad = scale x 0.25`).

## 3. Missiles

Missile update `0x8008907C`, spawner `0x8008B070`. Age = pool +0x3C, ignition = +0x3E (the launcher's delay),
flight row = `0x80093114 + 40 x kind` (pool +0x40). At the top `s7` = 1, or 2 for kind 5 (WM-AT); age >= fuel
(+0) or coasting before ignition (any kind but 4) sets `s7` = 0 (`0x8008922C`).

- **Body** (`code`): pool draw kind 0 (posed model, `0x80061F64`: no scale of its own, the near quarter-view matrix
  as the AC), model = flight +0x17 = **48 for every kind**, turned by the missile's angles (+0xBC). Drawn whole all
  the way (coasting too). Model 48 points along its **-z**: the grey body (opaque, lit, `fx-28`) from z -110 to
  70, red fins, then an additive flame (unlit, semi 2, `fx-10`) from z 70 back to 300. In the world: 50 x 100.
- **Exhaust flare** (`code`, `0x80089778`): while `s7` = 1, **every tick** (pool +0xCA toggles each tick but is not
  tested here; it is handed to the model draw) `0x8008A660(0, missile, sprite, size, life 0, …)` drops a billboard
  (kind 2) at the missile for that tick: sprite = flight +0x08, size = flight +0x0A. Kinds 0, 9, 11: sprite 35
  (white flare) size 40; 1, 10: 36 (orange) 100; 2, 4, 5, 8: 36 size 200; **3: 36 size 180; 12: 37 (blue) 180**.
  **WM-AT (kind 5) drops none** (`s7` = 2). With `s7` = 1 every other frame (`0x801D4B10 + 0x23AC` bit 0) it also
  feeds `0x80088E4C`, a trail ribbon (flight +4 / +6, colours +0x18 `505050` / +0x1C `fcfcfc`; `?` not drawn by ACR,
  whose white dot line stands in for it), and on a hit it ends the ribbon there.
- **Billboard size** (`code`, kind 2 draw `0x80064C68`): the point goes through the full view matrix (world
  units), and the corners go `size x 40 / (SZ / 4)` pixels either side at H = 160 (`0x8005C21C`
  `SetGeomScreen(160)`): `size` world units either side, so a billboard is **2 x size across** (flag 0x800: half as
  tall). The ACR flash words, B shot sprites and the timed shell's flare (size 500) are drawn `size` across:
  half the game's, `?` to change together after a look.
- **Sounds** (`code`): at age == ignition sound **2** at 110 (`0x80052E70`), only if +0xC2 is set (a kind-3
  split's four children: 0, silent). Kind 4 also at launch (age 0). While the motor burns (age < fuel, and age >
  ignition or kind 4), each tick **sound 12** (#19, a loop) on the missile:
  `0x80052B18(12, a voice handle from the pool slot, missile, &velocity, 60, 4000, 4300, 0, 500)`: volume 60 x
  (4,300 - distance) / 4,300, silent from 4,000 (`0x80052A10`: no floor at 30), the louder of the two ears, pitch
  shifted by -(velocity . direction to the missile) x 500 / 4,096 sixteenths of a semitone (Doppler). Nothing
  after the fuel runs out.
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

## 7. Model shots in flight

C spawner `0x8008E664` (record = C table `0x80092C20 + 36 x r`): records **6, 7, 11 and 12** (all model 60, WX-ED2
and kin) are rigid models (kind 4, `0x8008A5F0`) scaled by C +2 / 4,096 on all three axes; every other record is a
posed model (kind 0, `0x8008A5B0`, +0xCA = random bit), no scale. Timed shells (`0x8008B1C0`) are posed too
(model 49 for WC-GN230, 56 for WC-IR24). So in the world (a quarter of the model): 49 is a fire-textured
additive shell 420 across; 53 / 54 a grey rocket 230 long with a flame behind; 56 a laser bolt reaching 890 ahead
of the shot (z -3,550 to 0; the bright `fx-25` core from -2,750 to -750, quarter-additive, semi 4). Like the
missile, every model points along -z.

## In ACR (2026-12-01)

- `acr-import` writes `fx/shots.txt`: `m kind model sprite size` (flight table) and `c record model scale rigid`
  (C table). Older imports get it on the next start (refresh bit 512, "MISSILE AND SHOT MODELS").
- `fx.c`: missiles draw model 48, model shots and timed shells their model (posed: x 0.25; rigid: x 0.25 x C +2 /
  4,096); solid faces lit by a fixed light (`?` the stage's own light isn't applied), the rest added. The stand-in
  plume / blob streaks are drawn only when the model is missing. The exhaust flare each tick the motor burns
  (2 x size across), and the white dot line only while it burns (not while coasting, not for WM-AT).
- `sfx.c`: sound 2 at ignition (kind 4 also at launch; split children silent; units' missiles keep the launch
  sound), sound 12 held per missile while it burns, with the Doppler pitch.

## Next, not done

- ~~The trail ribbon `0x80088E4C`~~ done 2026-12-02 (sprite 34, flight +6 wide, grey 0x50 -4 a tick, a segment every
  other tick; CHANGELOG). Drift read too (each end moves by -the missile's step a tick).
- Billboards at 2 x size across everywhere (flash words, B sprites, the timed shell's flare), after a look.
- What pool +0xCA does in the posed draw (a flicker or a mirror `?`).
