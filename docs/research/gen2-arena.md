# Gen 2: Armored Core 2's arena roster (roadmap step 3)

What acr-import reads from AC2DATA.BIN (Armored Core 2, USA) for the arena's Ravens, and how they reach the
game. Code: `tools/acr_import/acr_arena_ac2.c` (reader), `acr_models_ac2.c` (`export_ravens`). Test:
`tests/test_gen2_arena.c` (made-up records, no game data). Found 2026-12-07 on the split disc files.

## Files

The files are read where the table puts them (the D block's global shift is 0, as `split_bin.py` logs).

| File | What |
|---|---|
| 2200 | The rank table: 64-byte rows. Row 0 is the player: a Japanese name, and at +0x30 a u32 = **the player's starting rank, 50**. Row r (1..58) is rank r: the pilot's name (ASCII, up to 0x30 bytes; Japanese bytes may follow its NUL) and at +0x30 a u32 = the Raven's number k. Row 50 is empty (the player's place). |
| 2200 + k | Raven k's file (k = 1..58, about 1.1-1.5 MB). Its record starts **0x8000** in. Raven 50's file exists but no rank uses it. |
| 2301-2358 | Copies of the emblems (the same pixels as in the Ravens' files). Not needed. |

Ranks 1-49 are above the player's start and 51-58 below it.

## Raven record (Raven k's file + 0x8000)

| Offset | What |
|---|---|
| +0x00 | AC name, 16 bytes (ASCII, then Japanese leftovers). Shift-JIS Roman numerals occur ("MK-" + 0x875B = MK-VIII; the importer spells them out) |
| +0x30 | 14 x u16, one per slot: head, core, arms, legs, booster, FCS, generator, radiator, inside, extension, back right, back left, right arm, left arm. **The game's part number = slot x 100 + index in its shop category** (back left = 1100 + index, the second back-unit set). 0xFFFF = none. Shop package (F block) = the category's first id + index (`acr_ac2_part_shop`) |
| +0x4C | u16: the optional parts, one bit each (F 3750-3765) |
| +0x5F | Paint: 4 groups (head, core, arms, legs) x 5 colours x RGB |
| +0xA2 | u16 prize (rank 1: 15000, rank 2: 6000 ...), u8 rank, u8 Raven number, then two bytes not known yet (5, 5 at the top; 1, 0 near the bottom) |
| +0xD0 | The same parts as model codes, 10 bytes a slot ("h11n", "wbc03rn"). Some slots the numbers say are empty still hold a code: the numbers win |
| +0x160 | After some NULs: the pilot's description, ASCII, padded with spaces, `@/` = line break |
| +0x1170 | **AI behaviours**: up to 16 x 0x40 bytes: u8 id, u8 flag, 2 zero, 4 parameters (0-100), the name at +8 ("RETURN REGION", "ROUND REAR", "FLY REAR", "BACK RANGE", "ROUND HOPPING", "BOOST CHARGE", "FINAL ATTACK", "FLYING BLADE", "OBOO ATTACK" (overboost), "AIR STOP", "ROUND DASH", "GUN&BLADE", "FLY"), more parameters at +0x1C when the flag is 1 |
| +0x1970 + 0x500 s | **Situation table s** (s = 0..3): 0x20-byte rows: u8 behaviour id (0 = none of the named ones), u8 weight, 0, u8 (mostly 100), u8 (0 or 60), 0, u16 frames (600 = 10 s) at +6, 8 more bytes. At +0x400 a 24-byte block per table. Which situation each table is for is not known yet |
| +0x2D40 | 256 bytes of general AI values, not decoded |
| +0x3170 | **Emblem**: a 128 x 128 8-bit texture (the 0x20-byte texture header of gen2-archive.md, pixels, 256 RGBA with the CSM1 swap) |

## What the importer writes

For every rank, `gen2/ac2/arena/RR-<pilot>/` (RR = rank):

- `ac.glb`, `ac.obj`, `build.toml`, `gait.toml`: the AC assembled from its parts, as the step 2 opponents are, with its
  laser blade and back units fitted (back units by their set-1 package, F 3620 + k, as step 2 names them; the record's
  slot 10, game numbers 1000 + k with "...rn" codes, is the right unit, slot 11 the left). Inside, extension and a
  shield count for weight and drain only. No booster (caterpillar legs) and no right-arm gun (weapon arms, back weapons
  only) are allowed: `hand_part = -1`, and the hand stays empty in the fight.
- `raven.toml`: pilot, AC name, rank, prize, every slot's shop id, the optional mask, paint, description.
- `emblem.png`.
- `ai.toml`: the pilot for ACR's AI builder (`acr_gen1_ai_parse`), see below.
- `ac2-ai.toml`: the behaviours and situation tables as they are on the disc, for later work.

`gen2/ac2/acs.toml` lists the Ravens after the seven test builds, top rank first, named "RANK. PILOT - AC".

Left out on the USA disc: rank 13 (Stoic, ANESTHETIC): its arms (EAW-S604, the 23rd arm) have no in-game model in the B
block (22 arm models for 23 arms, gen2-models.md), so 56 of 57 Ravens are built.

## Into ACR's AI builder (first mapping)

AC2's AI code is not traced yet, so the six sliders are a first, readable mapping from the Raven's own tables:
each situation row's weight is counted for what its behaviour's name says it does.

| Kind | Behaviours |
|---|---|
| keep away | RETURN REGION, BACK RANGE, ROUND REAR |
| close in | BOOST CHARGE, FINAL ATTACK, OBOO ATTACK, FLYING BLADE, GUN&BLADE, ROUND DASH |
| dodge | ROUND REAR, ROUND HOPPING, ROUND DASH, FLY REAR |
| air | ROUND HOPPING, FLY REAR, AIR STOP, FLY, OBOO ATTACK, FLYING BLADE |
| blade | FLYING BLADE, GUN&BLADE |

- range = 50 + 50 x (keep - close) / (keep + close)
- shoot = 55 + 90 x close / all; avoid = 200 x dodge / all; fly = 200 x air / all (each 0-100)
- blade = 0 without a laser blade in the left arm, else 30 + 200 x blade / all
- lock = 50 (nothing read for it yet); skill = 100 at rank 1 down to 20 at the last rank

GEN 2 TEST flies a Raven with this pilot where it would fly BALANCED. The feel pass (step 5) replaces the mapping once
the AI code is traced and compared on PCSX2.

## Open

- The four situation tables' triggers, the +0x400 blocks, the general values, the two bytes at +0xA6.
- Shields, inside parts, extensions and optional parts are counted for weight but not fitted or used. Weapon arms'
  own guns are not fired yet: those Ravens fight with their back weapons (and blade).
- Paint is read but not applied to the model; the emblem is written but not drawn.
- Stage choice and rewards per rank (the roadmap's open question): not in the record; still to look for.
