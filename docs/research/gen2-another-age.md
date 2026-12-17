# Armored Core 2: Another Age's new parts (2026-12-17)

Gen 2 project, owner's task list item 13: "port Another Age's extra parts into the Gen 2 garage and shop,
used only where AA has evidence over AC2". AC2 stays the base: AA's stat changes to AC2's own parts
(`gen2-aa-diff.md`, 57 parts) are **not** applied. Only the parts AC2 doesn't have are added.

Item 14 (AA's arena and Ravens as a separate mode) was dropped: Another Age has no arena mode (checked on the
disc: no rank table like AC2DATA.BIN 2200, and its menus have no ARENA). Its Ravens are mission enemies and come
with the story missions port.

## What the player gets

RE-IMPORT DISC with the **Another Age** disc after AC2's (SYSTEM > SETTINGS). The game says "ANOTHER AGE'S NEW
PARTS IMPORTED" and closes; after a restart GEN 2 GARAGE > SHOP lists 23 new parts after AC2's own, marked
"(AA)" on the part's spec line. Without AC2's import first the AA import stops with an error (it needs
`gen2/ac2/shop.toml`). Re-importing AC2 later keeps the AA parts.

| Kind | Parts | Notes |
|---|---|---|
| Head | EHD-SCOPEEYE, ZHD-102/ROCK | |
| Legs | ELN-02SLD, ELN-070, ZLN-01/BARREL, ZLR-ARROW (hover) | motion set by the leg rule below |
| Inside | INW-DM-MV, INW-RV-08, INW-OM-PRT | no model (AC2's insides have none either) |
| Back | EWM-NAP-02, EWM-M03, ZWM-M55/6, ZWM-GT/00, ZWR-M/30, EWR-M40, ZWC-CN/500, EWC-GN-81, ZWC-XP02/QL | Gen 1 back parts 120-128 |
| Right arm | EWG-RF-10LB, EWG-XC213, ZWG-XC/01, EWG-HM-04 | Gen 1 hand parts 70-73 |
| Left arm | ELS-7880 (blade) | Gen 1 blade part 20 |

Left out (3 of AA's 26): BEX-BT180 and BEX-AA00 (extension kinds ACR has no mechanic for yet), EXM-DD02 (its
left and right models aren't mirror images, so which model is which is unsure). `gen2-aa-diff.md` listed
EWG-XC213, ZWG-XC/01 and EWG-HM-04 as left-arm; their records and texture group say right arm.

New kinds get Gen 1 stand-ins for flight and look like AC2's other weapons (`k_gen2_back_as`, `k_gen2_look`):
NAPALM MISSILE and GROUND TORPEDO fly as WM-S40/1, MIDDLE ROCKET as WR-M50, HAND MISSILE looks like WG-B2120.
Damage, ammo, price and reload are AA's own (its file 10 row). Back weapons on AA models don't fold (AA's motion
banks aren't kept).

## Disc facts

- AA = `SLUS_202.49` + `AC25DATA.BIN`; same archive table as AC2DATA.BIN (sector offset, count per id), same
  groups (B 300-899 models, F 3400-3999 shop packages). AA's file ids drift from AC2's, so the importer reads the
  B and F ranges as one stream (with 64 sectors either side) and finds packages and models by content.
- Shop record: the same layout as AC2's for every part kind ACR imports (checked heads, legs, rifles, missiles,
  cannons, blades, insides). Extensions put a field before the weapon-row word (2 bytes later).
- Models: each strip has **two** GIF tags (NLOOP*4+2 qwords) where AC2 has one (NLOOP*4+1). `decode()` takes both;
  AC2's output is unchanged (a full AC2 import diffed byte for byte).
- File 10 (weapon rows and shells): AA's rows start at 0x380f0 and shells at 0x200f0 (AC2: 0x280b0, 0x180b0). The
  importer finds them by AC2's row 0 / shell 0 bytes and writes a copy in AC2's layout (`G/04095.bin`).
- Which model is which part: a TEX0 value is per VRAM slot, so it is the same for every part of a category. A
  package's sorted TEX0 set names its group; the group's models are the B models with those TEX0s, in disc order,
  and the k-th package gets the k-th model. Heads 14/14, legs 35/35, right arm 29/29 match. Groups with one model
  more than packages (left arm, back left and right sets) use AC2's own parts as anchors: AC2's model for the
  same part is found in AA's stream by shape (meshes, drawn triangles, rounded position sums), and the gaps
  between anchors are filled when their counts agree. `ACR_AA_DEBUG=1 acr-import ...` prints each group.
- Back units have a model per side; the right one must be the left one with x negated, else the part is left
  out.
- Legs' motion group from the record: w11 low byte = leg type, w13 = speed. Humanoid: speed < 200 group 0,
  < 350 group 1, else 2; reverse joint < 270 group 3, else 4; four legs 5, caterpillar 6, hover 7. This rule
  gives all 31 of AC2's legs their known group.

## Files acr-import writes

- `gen2/ac2/src/G/04000.bin`-`04047.bin` AA's packages, `04048`-`04094` their models, `04095` AA's file 10 in AC2's
  layout. `gen2/ac2/src/aa-parts.txt` maps them: `f f2 b b2 gen1 legs blade` per part (f2/b2: the back unit's
  right side).
- `gen2/ac2/shop-aa.toml`: the parts as `shop.toml` entries plus `aa = 1`. The garage reads it after
  `shop.toml` (`acr_gen2_shop_parse_more`); an id AC2's shop already has is skipped.
- Gen 1 weapon parts for the fights: hand 70+, back 120+, blade 20+ (AC2's own use 40-64, 80-111, 10-14).

Tested in the cloud on split disc files (AC2 then AA): 23 parts, ACs with AA head, legs, rifle, blade, back
units and inside assemble with their animations (build.toml, gait.toml). The ISO path (an AA `.iso` / `.bin`)
uses the same code after reading AC25DATA.BIN's table, and is untested without an AA image here.
