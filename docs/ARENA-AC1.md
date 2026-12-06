# Armored Core (AC1) arena: reference only (2026-12-04)

Hub **ARENA > ARMORED CORE** is crossed out: nothing to play yet (for the owner, with its password file, it opens
the AC1 workbench: `docs/AC1-WORKBENCH.md`). This page records what the AC1 disc has, so the
arena can be built later. Names only here; the profile texts and portraits stay on the disc (read at import time,
like every other disc text), never copied into the repo.

## What AC1 has
AC1 has **no arena fights** (no arena engine, no VS replay: ACG1PLUS `docs/research/ac1/foundations.md`). What it
has is a **Raven ranking screen** that Project Phantasma lacks.

- **The ranking table:** FDAT 201 +0x73228 (RAM 0x800BDFC8; module base 0x8004ADA0), 16 records of 16 bytes:
  pilot name pointer, AC name pointer, portrait number, points. Record 16 is the player (blank names, portrait 15,
  0 points). The names themselves are at FDAT 201 +0x2C40, headed RANK / PILOT / POINTS.
- **Portraits:** MENU_TIM entry 11 + portrait number (120 x 128; one is 128 x 144). Entry 26 (the player's) is blank.
- **Profile texts:** MENU_TIM entries 27-41 = ranks 1-15 in order (checked against the portraits: the tank, the
  four-legged AC, the chess player, the good-luck charm). Entries 42-51: the player's own profile, which changes as
  they climb (order not read yet).

| Rank | Pilot | AC | Points | Portrait (MENU_TIM) |
|---|---|---|---|---|
| 1 | Hustler One | Nine-Ball | 150 | 11 |
| 2 | Losvaize | Valkyrie | 140 | 12 |
| 3 | Barutazaru | Fefnir | 130 | 13 |
| 4 | Wolf | Fenrir | 120 | 14 |
| 5 | Crescent Moon | Crescent Moon | 110 | 15 |
| 6 | Lynx Minx | Pretty Kitty | 100 | 16 |
| 7 | Nick Kawasaki | Dragon Killer | 90 | 17 |
| 8 | Mizuho Kamui | Kamui mk. 17 | 80 | 18 |
| 9 | Peace Maker | Blue Steel | 70 | 19 |
| 10 | White Queen | Check Mate II | 60 | 20 |
| 11 | Puryunu Touri | Toufuku-go | 50 | 21 |
| 12 | Invincible Q | Bounty | 40 | 22 |
| 13 | Boss Savage | Sledgehammer | 30 | 23 |
| 14 | Dynamitable | Blockbuster | 20 | 24 |
| 15 | Falcon | Vigilante | 10 | 25 |
| 16 | (the player) | (the player's AC) | 0 | 26 (blank) |

How points move and when the player's row climbs is in the ranking screen's code (labels referenced at
FDAT 201 +0x677F8 / +0x682C4), not read yet.

## Not on the disc
AC1 never fights these Ravens in an arena, so most have **no AC build and no AI** on the disc (a few are met as
enemy ACs in missions). The portraits show each AC, which helps rebuild them by hand.

## Owner's plan (2026-12-04)
- **The owner makes these units' AI himself:** he pilots each mech and provides each unit's capabilities (build
  and behaviour), with the AC1 workbench (`docs/AC1-WORKBENCH.md`, 2026-12-04): the AI pilot recorder per Raven.
  The ranking table itself (points, portrait and profile per rank) is now read: see that page.
- **Hustler One** (rank 1, AC Nine-Ball) appears in two lists: both of his ACs will use the newer Hustler One AI (not made yet). **A win
  over one does not count for the other:** separate entries, separate WON marks.
  - Today his only fightable AC is Nine-Ball in the MoA Arena, on the hard AI (2026-11-30). It moves to the new AI
    when that exists.

## Hub ARENA order (owner, 2026-12-04)
```
COMMUNITY ARENA
ARMORED CORE          (crossed out)
PROJECT PHANTASMA
  MASTER OF ARENA     (heading, never chosen)
    MAIN ARENA
    SUB ARENA
    EX ARENA
  ROGUE ARENA
```
`garage.c`: `k_col_items[X_ARENA]`, `M_AR_AC1`, `M_AR_MOA_HEAD` (`is_heading`, `indent_of`). The cursor steps over
the heading. The ARENA screen's own list is unchanged.

**Way back:** revert the PR (`docs/CHANGELOG.md`, "Hub ARENA order").
