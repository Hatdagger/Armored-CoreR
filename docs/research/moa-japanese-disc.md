# Japanese Master of Arena disc (SLPS-01855)

Added 2026-12-04. `acr-import` (and the in-game import) takes the Japanese
Master of Arena disc 1 as well as the US one (SLUS-01030). Checked with the
owner's D2D dump (701,578,080 B, SHA-256 `bd15f6c9…f9de8574`); see ACG1PLUS
`docs/research/disc-versions.md` for both dumps.

## What differs from the US disc

Compared file by file:

- **Same, byte for byte:** every part model and texture archive
  (`GG/MS/*_T.T`), every stage archive (`GG/P0`-`P3`), `MENU_VAB`, and
  most of `FDAT`, `RTIM` and `MENU_TIM`. The part tables, shot tables,
  cannon table and voice-length table are the same bytes too, at other
  addresses.
- **Moved:** the program code differs (JP is version 1.1, US 2.0), so the
  engine modules load 0x20 higher and the data inside them sits elsewhere.

  | | US | JP |
  |---|---|---|
  | engines (FDAT 205-211) | `0x80050DD8` | `0x80050DF8` |
  | a mission's code (FDAT 5m) | `0x800A0DD0` | `0x800A0DD8` |
  | a stage's arena code (5s+2) | `0x8009EFE8` | `0x8009F008` |
  | a stage's link code (5s) | `0x80098E40` | `0x80098E50` |
  | menu part tables | offset `0x7D8B8`… | 0x1290 lower |
  | VS shot / effect tables | `0x80091198`… | 0x44 higher |
  | missions cannon table | `0x800968B8` | `0x800968C0` |
  | boot program XA table | `0x80036C74` | `0x80036C98` |
  | out-of-area handler words | `addiu s0,s0,0x5198`, `lw a0,-0x155C(v0)` | `0x51B8`, `-0x153C` |
  | object spawn / event jal | `0x0C01DF4A`, `0x0C02424D` | `0x0C01DF52`, `0x0C02424F` |

- **Text:** briefings, mail, mission names, option descriptions, shop text
  (MIS.T 385: one 38-byte line per part instead of 76) and pilot
  names/profiles are Shift-JIS, ending in `>`. The radio / COM lines (FDAT
  205 block 4) use the game's own two-byte letters (`F0+h, 0x80+l`) from
  the HUD font (RTIM 61, VRAM 832,256: 12×12 cells, 21 a row; letters
  0-293 in bit plane 0 from y=72, 294-394 in plane 1).
- **Real data differences:** maps 08 and 11 have a few collision faces that
  differ (two extra vertices on map 11). These come from the disc, so a JP
  import has them.

## How the importer handles it

- `tools/acr_import/acr_moa_region.{h,c}`: the region (set from the boot
  program's name when the disc is read, kept in `<import>/region.txt`),
  its load addresses and instruction words, `acr_moa_off()` /
  `acr_moa_engine_off()` (US offset → the disc's), Shift-JIS → UTF-8, and
  the radio letter table.
- `acr_moa_jp_shifts.inc` is made by `moa_jp_shifts.py` from both discs:
  every 16-byte window of the US module found exactly once in the JP one
  gives a shift there, and runs of the same shift become ranges. Only
  offsets and shifts are written. `acr_sjis_table.inc` (`sjis_table.py`)
  is the cp932 → Unicode table from Python's codec.
- Readers changed to look addresses up instead of using US constants:
  parts, motion, models, arena, HUD/effects, enemy ACs, stages
  (out-of-area boxes, gimmicks), missions (radio ticks).
- Text is stored in the import as UTF-8. The game's shop text
  (`demo_data.c`) reads MIS.T 385 in the Japanese layout.
- US imports are unchanged: a full US import made before and after this
  change compares equal file for file.

## Check (2026-12-04)

A US import and a JP import compared file for file: parts (except option
descriptions), motion, models, units, effects, sounds: identical. Stages:
only the enemy-AC files' absolute addresses (`record`, `handler code`) and
the collision noted above. Counts identical (187 parts, 72 sets, 388 part
models, 41 stages, 43 units, 158 opponents, 20 missions). No text came out
as `?`. `tests/test_moa_region.c` holds the lookups.

## Not done yet

- **Drawing Japanese text.** ACR's HUD font is 8×8 ASCII, so the UTF-8
  text doesn't show properly in game yet. Next step: draw it with the
  disc's own fonts. The radio font is known (above). The menu's font for
  Shift-JIS text is not found yet: the game makes no BIOS kanji-font calls,
  and MENU_TIM's 960,0 pages are title and loading pictures.
- **Project Phantasma (Japan)**: waits for the owner's dump. The MoA
  module names its saves `BISLPS-01130`.

## Reverting

The change is self-contained: drop `acr_moa_region.*`, the two `.inc`
files and the two scripts, and revert the reader edits (each US constant
is still written where it is used, wrapped in `acr_moa_off()` or
`acr_moa_engine_off()`, or in `acr_moa_region.c`'s US row). With the
region left at US (no `region.txt`, or `US` in it), everything runs as
before.
