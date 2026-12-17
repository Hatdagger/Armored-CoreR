# Gen 2: Armored Core 2's arena roster (roadmap step 3)

What acr-import reads from AC2DATA.BIN (Armored Core 2, USA) for the arena's Ravens, and how they reach the
game. Code: `tools/acr_import/acr_arena_ac2.c` (reader), `acr_models_ac2.c` (`export_ravens`). Test:
`tests/test_gen2_arena.c` (made-up records, no game data). Found 2026-12-07 on the split disc files.

## Files

The files are read where the table puts them (the D block's global shift is 0, as `split_bin.py` logs).

| File | What |
|---|---|
| 2200 | The rank table: 64-byte rows. Row 0 is the player: a Japanese name, and at +0x30 a u32 = **the player's starting rank, 50**. Row k (1..58) is **Raven k**: the pilot's name (ASCII, up to 0x30 bytes; Japanese bytes may follow its NUL) and at +0x30 a u32 = **the rank Raven k starts at**. Row 50 is empty (there is no Raven 50). Most Ravens start at their own number; Ravens 17/22, 24/35 and 30/34 start in each other's places (2026-12-07, step 4: read from the game's code, below; step 3 had it the other way round, which put those six pilots in each other's ACs). |
| 2200 + k | Raven k's file (k = 1..58, about 1.1-1.5 MB). Its record starts **0x8000** in. Raven 50's file exists but no rank uses it. |
| 2301-2358 | Copies of the emblems (the same pixels as in the Ravens' files). Not needed. |

Ranks 1-49 are above the player's start and 51-58 below it. The record files check the reading: Raven 17's record
(file 2217) is AC Laser Blade, whose description ("isn't traveling at breakneck speeds") is Super Sonic's, row 17's
name; it starts at rank 22.

## Raven record (Raven k's file + 0x8000)

| Offset | What |
|---|---|
| +0x00 | AC name, 16 bytes (ASCII, then Japanese leftovers). Shift-JIS Roman numerals occur ("MK-" + 0x875B = MK-VIII; the importer spells them out) |
| +0x30 | 14 x u16, one per slot: head, core, arms, legs, booster, FCS, generator, radiator, inside, extension, back right, back left, right arm, left arm. **The game's part number = slot x 100 + index in its shop category** (back left = 1100 + index, the second back-unit set). 0xFFFF = none. Shop package (F block) = the category's first id + index (`acr_ac2_part_shop`) |
| +0x4C | u16: the optional parts, one bit each (F 3750-3765) |
| +0x5F | Paint: 4 groups (head, core, arms, legs) x 5 colours x RGB |
| +0xA2 | u16 prize (rank 1: 15000, rank 2: 6000 ...), u8 rank, u8 Raven number, then two bytes not known yet (5, 5 at the top; 1, 0 near the bottom) |
| +0xD0 | The same parts as model codes, 10 bytes a slot ("h11n", "wbc03rn"). Some slots the numbers say are empty still hold a code: the numbers win |
| +0x160 | After some NULs: the pilot's description, ASCII, laid out with spaces, `@/` = line break; 8 lines a page, the first six 12 spaces in beside the emblem (gen2-arena-screens.md) |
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

Rank 13 (Stoic, ANESTHETIC) was left out until step 2 part 3: its arms (EAW-S604) are B 373, found by the arm
models' textures (gen2-models.md). All 57 Ravens are built.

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

## The ladder (roadmap step 4, 2026-12-07)

Read from the arena code in SLUS_200.14 (USA), disassembled with llvm-objdump (`--mcpu=mips3`; EE-only opcodes show
as unknown). The arena's state is a block at 0x3B8C80: +0x00 the player's credits, +0x14 (s16) the player's rank,
+0x120 + k one flag byte per Raven (bit 0: beaten), +0x170 + k each Raven's current rank (k = 0 is the player).

- **Start** (0x253958, argument 1): loads the rank table (game file id 0x897) and copies row k's +0x30 byte into
  +0x170 + k; row 0's goes to the player's rank (50).
- **The list** (0x253F98-0x254240): ranks 1 to **50** in order (80 when the byte at +0x16 is set; what sets it was
  not found, so the normal list stops at the player's starting rank and Ravens 51-58 never show). Each row gets a
  status: 3 for a beaten Raven, else 1, and after the loop **2 (challengeable) for the rank just above the player
  only**. The challenge handler (0x2564A8) only goes on for status 2.
- **A win** (0x253958, argument 0, after the fight with bit 0 set): if the Raven's rank is above the player's, **the
  two swap**: the player takes his rank, he takes the player's old one. Nobody else moves. Then the ranks are packed
  to 1..N with no gaps (a no-op for the table as shipped). Going from 2 to 1 also counts a number at +0x18.
- **Pay** (0x253BD8): for a win, credits += the record's prize (+0xA2) **x 100** (EE `mult` at 0x253C18), capped at
  9,999,999; if the record's s16 at **+0xA0** isn't -1 the game gives that part (category = value / 100, index =
  value % 100). No Raven on the USA disc has one (all -1). When a beaten Raven's record is loaded (0x256404), its
  prize and part are zeroed: **only the first win pays**.
- Not found yet: how AC2 picks the stage for an arena fight (record +0xA7 is copied to +0x296 when a fight is set
  up; its meaning is unknown), and what the rank tiers at 0x25621C (ranks 1, 2, 5, 10, 20, 30, 40) pick (a menu
  picture).

In ACR this is `ACR_GEN1_ARENA_AC2` (src/gen1/acr_gen1_arena.h): the same arena flow as Master of Arena's ladders
(list, profile, challenge window, VS screen, result), with AC2's rules where they differ: the swap, no rematches,
the prize x 100. The challenge window offers the AC2 arena stages; the stage rule above is still open. A Raven the
import can't build (rank 13) is kept out of the list and the next one up is challenged instead.

## Open

- The four situation tables' triggers, the +0x400 blocks, the general values, the two bytes at +0xA6.
- Inside parts, extensions and optional parts are counted for weight but not fitted or used. Shields are drawn but
  don't block yet. Weapon arms fire their own gun (step 2, part 3).
- Paint is read but not applied to the model; the emblem is written but not drawn.
- Stage choice per fight (the roadmap's open question): not traced yet (see "The ladder"). Rewards: prize money x 100
  on the first win; prize parts exist in the format (+0xA0) but none on the USA disc.
- The byte at +0x16 of the arena block that lists all 80 places (and lets every rank be challenged).
