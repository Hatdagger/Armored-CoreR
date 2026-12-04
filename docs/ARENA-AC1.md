# Armored Core (AC1) arena: reference only (2026-12-04)

Hub **ARENA > ARMORED CORE** is crossed out: nothing to play yet. This page records what the AC1 disc has, so the
arena can be built later. Names only here; the profile texts and portraits stay on the disc (read at import time,
like every other disc text), never copied into the repo.

## What AC1 has
AC1 has **no arena fights** (no arena engine, no VS replay: ACG1PLUS `docs/research/ac1/foundations.md`). What it
has is a **Raven ranking screen** that Project Phantasma lacks:
- **The list:** game module FDAT 201 (offset 0x2C40 in the unpacked module), a column of pilot names followed by the
  headings RANK / PILOT / POINTS. 29 names, lowest first; the last, Hustler One, is No. 1 (an AC1 mail calls him
  "the top ranking Hustler 1"). Blank entries just before the first name: probably the player's own row (to check).
- **Profile texts:** MENU_TIM entries 27-51 (25 texts, "The No. 1 Raven..." first; some repeat).
- **Portraits:** MENU_TIM entries 11-26 (16 pictures, 120 x 128, one 128 x 144).

| Place on the disc (low to high) | Pilot |
|---|---|
| 1 | Vigilante |
| 2 | Falcon |
| 3 | Blockbuster |
| 4 | Dynamitable |
| 5 | Sledgehammer |
| 6 | Boss Savage |
| 7 | Bounty |
| 8 | Invincible Q |
| 9 | Toufuku-go |
| 10 | Puryunu Touri |
| 11 | Check Mate II |
| 12 | White Queen |
| 13 | Blue Steel |
| 14 | Peace Maker |
| 15 | Kamui mk. 17 |
| 16 | Mizuho Kamui |
| 17 | Dragon Killer |
| 18 | Nick Kawasaki |
| 19 | Pretty Kitty |
| 20 | Lynx Minx |
| 21 | Crescent Moon |
| 22 | Fenrir |
| 23 | Wolf |
| 24 | Fefnir |
| 25 | Barutazaru |
| 26 | Valkyrie |
| 27 | Losvaize |
| 28 | Nine-Ball |
| 29 | Hustler One (No. 1) |

(Rank = 30 - place if the list really is lowest first and the player isn't counted; the ranking screen's code isn't
read yet.)

## Not on the disc
AC1 never fights these Ravens in an arena, so most have **no AC build and no AI** on the disc (a few are met as
enemy ACs in missions). Points, which portrait and profile text go with which pilot, and how the ranking moves are
in the ranking screen's code, not read yet (ACG1PLUS open item "MIS.T 818 / ranking screen code").

## Owner's plan (2026-12-04)
- **The owner makes these units' AI himself:** he pilots each mech and provides each unit's capabilities (build
  and behaviour). The AI pilot recorder (`docs/AI-PILOT.md`) is the likely tool.
- **Hustler One** appears in two lists: both of his ACs will use the newer Hustler One AI (not made yet). **A win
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
