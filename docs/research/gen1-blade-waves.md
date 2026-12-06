# Blade waves: look, colour and burst (Master of Arena, read 2026-12-03)

Read from the MoA VS module (FDAT 209, loads at `0x80050DD8`) with the owner's disc. ACG1PLUS
`docs/research/mapping/blade.md` 7 has the Project Phantasma side (same records, same flow).

## Spawn (`0x8007EB48` -> C spawner `0x8008E664`)

| Blade (player block +0x283) | C record | Colour row (turn +6) | Speed / range | Hit record |
|---|---|---|---|---|
| LS-2001 (0) | 7 | 0 | 360 / 3,600 | 1,024, impact 16 |
| LS-200G (1) | 7 | 1 | 360 / 3,600 | 1,792, impact 16 |
| LS-3303 (2), three at -128 / 0 / +128 | 7 | 2 (all three) | 360 / 3,600 | 1,024, impact 16 each |
| LS-99-MOONLIGHT (3) | 6 | 3 | 600 / 10,000 | 5,120, impact 32 |
| LS-1000W (4) | 11 | 4 | 360 / 3,600 | the blade's own |

Records 6, 7, 11 and 12 are drawn as rigid models (`0x8008A5F0`, pool draw kind 4): model 60 (a flat arc,
about 1,700 x 100 x 1,400 model units, grey ramp picture `fx-16`, additive), scale C +2 / 4,096 (3,072 for 7,
3,600 for 6 and 11; WX-ED2's record 12 is the same model at 512). The wave call puts the colour row in the
spin vector's 4th halfword; the spawner copies that row of the table at **`0x80051DF4`** (4 bytes a row) to the
model's colour (pool +0xD0..+0xD2):

| Row | R G B (128 = 1.0) | Blade |
|---|---|---|
| 0 | 128 64 128 | LS-2001: purple-pink |
| 1 | 64 128 64 | LS-200G: green |
| 2 | 128 128 64 | LS-3303: yellow |
| 3 | 64 64 128 | LS-99-MOONLIGHT: blue |
| 4 | 128 64 64 | LS-1000W: red |
| 5 | 64 64 128 | unused |

Each tick the C update (`0x8008E1B0`) first lowers each colour byte by 4, not below 0 (`0x8008E190`), so a wave
dims as it flies. The flying light (`0x8005B96C`, C +0x0C / +0x10) is grey 600 for 7 / 11 and cyan
(64, 224, 240) 800 for MOONLIGHT.

## End (C update `0x8008E1B0`)

An AC hit (`0x80071ED4` along the step) cuts chips and hits the AC, then goes to the same end as a surface: the
hit point and its kind are written to +0x2E..+0x34. Kind 1: if C +0x17 is not 255, an explosion
(`0x8008C50C`) of record C +0x17 carrying the hit record with **attack / 8 and impact / 4**; kind 2: the blast
ring `0x8008BA40`. MOONLIGHT (record 6) adds 15 sparks (`0x8008F250`, below). Then the hit flash
(`0x8008B7B8`, C +0x0B / +0x0A). Out of range in the air: nothing. The explosion spawner is passed owner 0
(`0x8008E34C`), as for every model shot, so its splash reaches the swinging AC too.

**MOONLIGHT's sparks** (`0x8008F250`, 15 a hit, update `0x8008F1A4`): pool kind 6 billboards, atlas sprite 282,
size 80 growing 2 a tick, colour (48, 128, 128) losing (2, 4, 4) a tick, 20 ticks, each with its own velocity:
-32..31 on x and z, -40..-1 on y (up), no gravity.

**Smoke trail** (`0x8008C7FC`, called every tick for every C shot): a kind 6 puff (position jitter mask C +0x13), atlas
sprite 293 (295 for record 6), size C +0x19 growing C +0x1A a tick, life C +0x1B ticks, colour 72 losing 8 a
tick (update `0x8008C7B8`). Records 7 and 11 have size 0 and life 0 (no trail); record 6 has 160 / 32 / 4.

| C record | Explosion record | Explosion |
|---|---|---|
| 7 (LS-2001, 200G, 3303), 11 (LS-1000W) | 0 | the big one: model 50 (red fire `fx-13`), 15 ticks, ~1,262 radius, falloff 9,000 |
| 6 (MOONLIGHT) | 17 | model 61: model 50's sphere with the **blue** fire palette (CLUT 0x7A91 = `fx-23`), #5's numbers: 10 ticks, ~575, falloff 4,600 |

Explosion colour starts at 240 for both and is not tinted by the blade.

## The beam (not settled)

What is known (2026-12-03):
- The swing shows and hides the beam every step by flipping one bit of the AC object's mask +0x164
  (`0x8007E5B4` xor, `0x8007E5D8` clears it at the end; LS-1000W never shows it). The bit number is player block
  **+0x2A9**, the blade line's tip joint, so the beam is whatever the AC draws at that joint.
- No code reads the blade id (+0x283) for the beam: only the wave and swing routines do.
- Not found in: the body set's arms entries (PA archives entry 127+; arms 00 is 7 pieces, none beam-shaped),
  the hand entries (99-126), or the effect bank (FDAT 205, slots 40-71).
- RTIM 61 has the flame picture at VRAM (480, 384) five more times with palettes in CLUT rows 505-509 (TIMs
  17-21): red, yellow, green, blue, white-violet, the same five colours as the waves. Row 509 is also the
  laser bolts' (models 56 and 65). Nothing found ties rows 505-508 to the beam.
- The arms' few `fx` faces use CLUT row 510 (player 1; `0x800555D4` moves player 2's to 511). The menu module
  fills row 510 before a fight from VRAM (944, 0) (`MoveImage` at `0x800770F8`, rect `0x800CD4E4`); what puts
  those 16 colours there is not traced. It is the best lead for a per-blade beam palette.

Quickest way to settle it: in an emulator, swing each blade and look at VRAM rows 505-511 and the drawn beam
(which texture page / palette its primitives use). ACR draws the beam in the wave colour meanwhile (owner,
2026-12-03: a blade's beam and its waves are the same colour).

## In ACR

- Fight: `spawn_wave_blast` (`acr_gen1_battle.c`); the burst can catch the swinging AC (as the code does;
  owner's choice 2026-12-03, replacing the 2026-11-28 "never the shooter" rule for waves).
- Effects: `fx.c` `k_wave_rgb`, `wave_look`, the model draw's tint; explosion record 17 in `k_dome` with the
  `fx-23` picture; `wave_sparks` and MOONLIGHT's trail puffs.
- Import: `pic_at` takes the picture whose own palette is the CLUT first (model 61 -> `fx-23`; models 56 and 65
  -> `fx-21`, see the changelog).

Still open: the ring (kind 2) surfaces; the beam (above).
