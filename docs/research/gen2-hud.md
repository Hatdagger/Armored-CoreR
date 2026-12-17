# Armored Core 2's battle HUD (Gen 2 project)

How SLUS_200.14 draws its battle HUD, read from the code and from its own draw routines run in a MIPS emulator
(`tools/gen2/hud_emu.py`). ACR draws it the same way for an AC2 AC you fly (`src/platform/sdl3/battle_hud_gen2.c`,
behind `ACR_GEN2`). 2026-12-17.

## Screen and drawing

- The HUD is laid out on the PS2's 640 x 448 screen. The sprite helper `0x114800` takes (a0 x, a1 y, a2 w, a3 h,
  f12 u, f13 v, t1 colour) and adds the GS offset (x + 0x6C0, y / 2 + 0x790, 4-bit fractions). `0x114A98` is a
  sprite with its own u0 v0 u1 v1; `0x1144A0` a quad from GS xyz and ST (0-1) values; `0x1146D8` sets TEX0;
  `0x114778` the GS ALPHA register: (0,1,0,1) is the normal blend, (2,0,0,1) takes the picture off the screen and
  (0,2,0,1) adds it.
- Textures are modulated: texel x colour / 128, alpha 128 = solid.
- ACR maps the 640 x 448 screen onto the same 4:3 frame as the Gen 1 HUD (640 across, 480 / 448 down), with the
  left and right columns moving out under DISPLAY > HUD FRAME: WIDE.

## Pictures (file 10)

Six textures in file 10 (A block), each a record: u32 record bytes, u32 pixel bytes, u32 1, 0, the TEX0 it loads
with, the pixels (linear) and the palette (RGBA, alpha 0-128; 8-bit palettes in CSM1 order). The game keeps their
TEX0s at `0x3C2988`. acr-import writes them as `<import>/gen2/ac2/hud/hud-a..f.png` (greys up to 255 at 160,
alpha doubled; ACR tints by colour x 160 / 128 to match).

| PNG | TEX0 | Holds |
|---|---|---|
| hud-a | `0x8007ec0622411180` (4HL, tbp 0x1180) | AP frames, energy gauge, digits in five sizes, ARM UNIT R / BACK UNIT L / R / INSIDE |
| hud-b | `0x8007ec0622c11180` (4HH) | weapon slot names (big, v 8 x slot; small, v 64 + 8 x slot), panels, the angular frames |
| hud-c | `0x8007ec0622411580` (4HL, tbp 0x1580) | weapon pictures (v 32 x slot), messages, EXTENSION OPERATING / LEAVING AREA / LOCKED / OVER BOOST, tape tick |
| hud-d | `0x8007ec0622c11580` (4HH) | Zio's rounded frames, the radar ring, PAUSE and menus |
| hud-e | `0x8007e085e13139c0` (8-bit 256 x 128) | four radar screens (44 x 88 halves, mirrored) and a compass |
| hud-f | `0x8007ed05dd30b980` (8-bit 128 x 128) | the speed dial's ring: its alpha runs 216 to 0 round the ring |

## Pieces

The table at `0x3C2AA0`: 34 pieces of 64 bytes (+0 on, +1 lit, +8 draw function, +0x10 x, +0x14 y, +0x20 RGBA).
The one-player dispatcher is `0x115078` (split screen `0x115250`). `0x114C50` turns on 0, 1, 3, 4, 5, 6, 8, 20, 21,
22 and, by the flags at `0x3B8C9C`, 14 (0x10), 15 (0x20), 16 (0x40), 18 and 19 (0x200), 33 (0x400).

The design goes by the head's maker (`gp-0x4140`, the head record's byte +0x28): 0 (Zio) has rounded frames
(sheets C and D), the others angular ones (sheet A). `battle_hud_gen2.c` holds both sets of fixed pictures,
printed by `hud_emu.py --table`.

| # | Where | What |
|---|---|---|
| 0 | (448, 16) | Radar: a screen from hud-e (u 44 x type) added in the HUD colour, left half at (523, 28) and mirrored at (567, 28), 88 tall: centre (567, 72), radius 44. Frame. N E S W (hud-a 12 x 8) at (564, 69) + 56 round, turned with the facing. |
| 1 | (16, 16) | AP: "%04d" in the 36 x 28 digits (38 apart) at (21, 20), (21, 28) for other makers; red with unit +0x10 bit 0x8. AP is stored x 4. |
| 2 | (16, 60) | The enemy's AP, "%04d" in the 12 x 14 digits at (122, 60) / (120, 64). |
| 3 | (16, 100) | Energy: a bar x 20-32 from y 416 up 300 lines, HUD colour, red (255, 0, 0) up to the red zone (all of it while charging). |
| 4 | (436, 136) | Weapons: the one in hand in green (15, 215, 65), slot name, picture and label, ammo "%4d/%4d"; the rest under it in (208, 143, 24), 24 apart; red (255, 70, 60) with no ammo. |
| 5 | (44, 91) | System messages, 12 apart (hud-c u 0, v 144 + 10 x id: SYSTEM ERROR, OPTIMIZING, RADAR ERROR, FCS ERROR, DANGER HEAT, OUT PUT DOWN, LIMITER RELEASE, OB DOWN, DRIVE ERROR, ENERGY DOWN, NONE LOCKED), (180, 90, 50), taken off then added. |
| 6 | (512, 287) | Fight messages (u 144, v 80 + 10 x id: HIT, DAMAGE, CHARGING, ARMOR LOW, DESTROY, GUARD). |
| 7 | (262, 40) | MISSION TIME: MM at 262 / 290, SS at 324 / 352 (26 x 20 digits), colon, label, brackets. |
| 8 | (460, 364) | Temperature: bar x 463-563, 999 to the full bar, "%3d" at (584, 422). |
| 18 | (48, 344) | Speed: "%3d." (12 x 14) at (107, 412) / (100, 412), the tenth at (147, 417) / (140, 417); km/h x 10 = unit +0xD80 x 60^3 x 10 / 1000. The dial (hud-f) is drawn with the GS alpha test at 216 - km/h x 10 x 216 / 10000 (`0x11B4E4`), so it fills round from the bottom as the speed climbs to 1,000 km/h. |
| 19 | (64, 369) | OVER BOOST: dim (80, 80, 80, 80); while it burns (unit +0xD0 = 3) (255, 70, 60) pulsing on a 64-frame sine. |
| 20-22 | (448, 16), (458, 58), (458, 86) | EXTENSION OPERATING, LEAVING AREA, LOCKED: dim, or lit (255, 80, 80, 128). |
| 33 | (224 / 408, 84-344) | Altitude tapes: a tick picture (hud-c (124, 68), 8 x 40) every 50 units, 0.8 lines a unit, labels "%d" (8 x 8) at x 418 where they fit between y 84 and 336; height = -(camera +0x14) + the stage's base. |

Fonts (`0x3C2968`, all hud-a unless said): 0 `0x112ED8` 36 x 28 (u (d % 4) x 36 at v 168 for 0-3, (d - 4) x 36 at
196); 1 `0x112FE8` 26 x 20 (u (d % 5) x 26, v 128 + (d / 5) x 20); 2 `0x113120` 12 x 14 at v 224 ("0123456789cSW",
'.' 4 x 4); 3 `0x113300` 12 x 8 at v 238; 4 `0x113450` 8 x 8 at v 248; 5 and 6 hud-c 12 x 10.

Colours: the HUD colour by the player's choice (`0x3C2A20`: (205, 115, 30) the standard, (170, 77, 118),
(141, 67, 196), (50, 114, 201), (50, 175, 148), (54, 153, 69), (169, 164, 53)). ACR maps HUD COLOR onto these.

## Not read yet

- Radar blips: the radar's compass and blips go through VU0 code the emulator leaves out; ACR draws its own dots.
- Pieces 14-16 (REMNANTS of ENEMIES, an arc gauge of unit +0x30, a value at camera +0x98 with a degree sign) and
  who sets the flags at `0x3B8C9C`. ACR shows 18, 19 and 33 always.
- Which radar screen (unit +0x7A7) each head has; ACR uses the second.
- The lock sight and lock boxes are still ACR's Gen 1 ones.
