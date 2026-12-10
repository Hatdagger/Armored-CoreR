# The Arena (roadmap step 7)

Main menu > **ARENA**: Master of Arena's ranked ladders, fought with the
garage's own AC, paying prize money and prize parts into the garage.

- Rules: `src/gen1/acr_gen1_arena.{h,c}` (no OS calls), tests in
  `tests/test_gen1_arena.c`.
- Screens: `src/platform/sdl3/arena.{h,c}`; standings saved to
  `arena.toml` next to the garage save (`ACR_ARENA_FILE` overrides).
- Opponents and prizes come from the import (`<import>/arena/`, the same
  files Rogue Arena reads; `prize_money` and `prize_part` are already in
  them). No re-import needed if Rogue Arena works.

## Project Phantasma's arena is the main Arena (user, 2026-11-27)

The normal Arena is **Project Phantasma's 49 + 1** (arena number 9). Master of Arena's ladders stay as
Ex Arenas: its 50-place main ladder (number 0, now called MASTER OF ARENA, still ranked 1-15 + sub arena)
and its eight Ex Arenas (1-8). Master of Arena keeps the low numbers so old `arena.toml` standings and
Rogue Arena runs carry on unchanged. The game takes both discs (content rebase: arena, opponents, AI,
and later parts, stages and missions come from Phantasma; the fight rules stay Master of Arena's).

- **Import.** Either disc can go first, on the first-run screen, `acr-import <disc> <folder>`, by dropping
  it on the ARENA screen, or with its row "A: ADD PROJECT PHANTASMA DISC". A Phantasma disc's archives go
  to `<import>/pp/unpacked`, its arena to `<import>/arena/09-phantasma` (`tools/acr_import/acr_arena_pp.c`).
- **Data** (ACG1PLUS `docs/research/mapping/content-data.md` 4, `ai.md` 3): builds, names, emblems, prize
  money and the nine prize parts from `MENU_TIM.T` 282-483. Back weapons 17 and up are one higher in
  Master of Arena's numbering (checked by name against the disc). Prize ids 23-31 = Phantasma's 0-8.
- **AI:** Phantasma keeps 49 AI records of 60 bytes in its arena engine. **Record n belongs to opponent
  number n = its starting rank − 1** (confirmed, ACG1PLUS `ai.md` §3a: the menu stores the opponent's
  list number as the AI record number; the record follows the opponent, not the rank it holds now).
  The whole record goes into the opponent's file (`ai_record_pp`) and drives the original brain
  (docs/AI.md). The editor rows read from it (fly = desire C, blade = lunge chance, lock = from the
  reaction delay; no fire-chance, dodge or range fields: 75 / 50 / 50) only matter to the utility brain.
- **Names:** four "Panzern" pilots carry a symbol from Phantasma's font (bytes 0xA2-0xA5); written as
  Panzern I-IV (a guess at which is which).
- **Unlocks (ours):** Phantasma's arena from the start, one list (no sub arena); MASTER OF ARENA once
  Phantasma's is topped (or at once without the Phantasma disc); its Ex Arenas as before, from its ladder.
- **Rogue Arena** still draws from Master of Arena's arenas only (parity with AC1Recomp).

## How it plays

```mermaid
flowchart TD
    M["Main menu > ARENA"] --> L["Arena list<br/>(main + 8 Ex Arenas)"]
    L --> R["Ladder: RANK, PILOT, CHALLENGE / REFERENCE ONLY"]
    R -- "A on an opponent above,<br/>or a DEFEATED one below" --> Q{"CHALLENGE / REMATCH ...?"}
    Q -- YES --> V["VS screen: both ACs, emblem,<br/>count 3..1, shutters"]
    V -- "count out / A" --> F["Fight: your garage AC vs their AC and pilot"]
    V -- B --> R
    F -- win --> W["YOU WIN: up one rank,<br/>prize money, maybe a part"]
    F -- "loss / draw / give up" --> X["YOU LOSE: rank stays"]
    W --> R
    X --> R
```

## Rules

From the AC1Recomp mapping (`docs/mapping/arena-prizes.md`,
`menus-screens.md`, `moa_arena_run_boot.c`):

| Rule | |
|---|---|
| Main arena | 50 places: ranks 1-15 the **ranked** list (**MoA ARENA**), 16-50 the **sub arena** (**MoA SUB-ARENA**), each its own row in the ARENA list; Project Phantasma's is **PP ARENA** |
| Sub arena | in the game each opponent is beaten once and can't be fought again; here they can, as a rematch (below) |
| Ranked list | opens at the top of the sub arena (rank 16) |
| Sub arena left behind (2026-12-09) | going up into MoA ARENA from the sub arena (every arena open) leaves its unbeaten opponents below you. They stay open challenges: a win pays as a first win and marks them DEFEATED, and **nobody moves** (as on the disc, where a sub-arena win never moves the rank: the result handler `0x800BBEA8` changes arena 0's rank only below 16). Beaten ones are rematches as before |
| Winning | ranked ladders (MoA ARENA, PP ARENA, the Ex Arenas): only the rank **just above you** can be challenged (others: CHALLENGE THE RANK JUST ABOVE YOU.); the **MoA SUB-ARENA** is unranked: anyone above you in it, in any order. A win moves you **up one rank** |
| Prize money | the first win over an opponent only (user, 2026-11-24); credits cap at 99,999,999 |
| Prize parts | 23 parts on the disc; the part goes into the garage (+1 copy, +1 more for paired back weapons) |
| Champion / Guest | their part comes only once every opponent there is beaten |
| Ex Arenas 1-4 | need the matching legs (humanoid, four legs, reverse joint, caterpillar) |
| Blocked fights | the game's messages: "REFERENCE ONLY", "UNABLE TO CHALLENGE AT THIS TIME", "REQUIRES A SPECIFIC LEG TYPE", "YOUR EQUIPMENT IS INCOMPLETE" |
| No timer | a fight goes on until one side is down or out of the area, or you give up (Esc twice / Back + Start), which is a loss (user, 2026-11-25) |
| Out of area | inside the stage's whole-level box but outside both inner boxes loses, as in the game (Garden Plaza, Night City, Ocean Platform; Green Silo is closed in) |

## Our own choices (the mapping doesn't say) — confirmed by the user 2026-11-25

1. **Who drops when you win:** the beaten opponent drops to just below you;
   the ones in between move up one. This keeps the sub arena from ever
   leaving you with only beaten opponents above you.
2. **Parts only the first time** an opponent is beaten (money too: user's call).
3. **When the Ex Arenas open:** the four leg arenas at main-arena rank 15;
   Champion, Guest and FromSoft at main-arena rank 1; Master once Champion,
   Guest and FromSoft have each been topped. (`ACR_ARENA_UNLOCK=1` opens
   them all for testing.)
4. **Giving up counts as a loss.** With no timer a draw only happens when
   both sides go down at the same moment; that counts as a loss too.
5. **Prize 22** (Champion's, given once all 15 are beaten) is the option
   part **SP-ABS_Re** (owned index 136 = 124 + option bit 12; ACG1PLUS
   `content-data.md` 4a/4b). Until 2026-12-04 the owned table stopped at
   the FCS, so the result screen said "A PART THIS BUILD DOESN'T HAVE YET"
   and nothing was given. A save that finished Champion before then gets it
   on its next load, with a RAVEN NET mail "CHAMPION ARENA PRIZE"
   (`acr_gen1_arena_late_prizes`; `set_given` 1 = booked by an old build,
   2 = given with its part). Like every prize part it is no longer sold in
   the shop until you sell it back.
6. **Rematches** (user, 2026-11-25): whoever you beat drops to just
   below you and is marked **DEFEATED** on the ladder. You can fight them
   again in any arena, for fun: no rank change, no money, no part (it still
   counts in the ARENA REPORT, and Ex Arenas still need their legs). Beating
   the pilot just above you means taking their place; beating someone
   further up still moves you up one rank (the game's rule).

## The VS screen

Every Arena fight opens with a VS screen (the user's simpler pick,
2026-11-25; the code is shared with Rogue Arena, `src/platform/sdl3/vs_screen.{h,c}`):
your AC (blue, left), the opponent's (red, right) with their emblem from
your disc behind it (`<import>/arena/<AA-name>/<RR>-emblem.tim`), RANK
badges, the pilot names, VS (REMATCH under it for a rematch), "UNITS
DEPLOY IN 3..1" and the stage; then the hangar shutters close and the
fight starts. A skips the count, B goes back to the ladder. No strip in the
bottom band (Rogue Arena keeps its strip of small boxes and its 5 count).

Your own emblem: none yet. The garage has no EDIT EMBLEM and the save keeps
no emblem, so the left box shows your AC only.

## Emblems

Each opponent's emblem shows small on its ladder row and large behind its
AC on the ladder panel and the VS screen.

## Ravens beaten in missions

Read from the Master of Arena disc (US, 2026-11-30; menu module FDAT 206, missions engine), and played the same
way here:

| When | The game (MoA) | Armored-CoreR |
|---|---|---|
| A mission kills a ranked Raven | The mission calls `0x800907D0(rank)`: bit 1 of his byte in arena 0's flag table (`0x8004B5D5 + rank`), only while `0x8003EAC9` (game finished) is 0 | `raven_beaten` in a mission spec -> `acr_gen1_arena_mission_kill` (nothing once MoA is finished) |
| In the arena meanwhile | The list builder (`0x800BC1CC`-`0x800BC3F4`) skips every opponent with bit 1: not shown, can't be picked, above or below you. No message, no win, no money | The row isn't shown and can't be challenged; the "next rank up" (and MoA ARENA's bottom rank from the sub arena) skips him. A win carries him up with everyone between, so he stays above you |
| The game is finished (Final Mission won) | `0x800571D0` (the hub opened after the ending, from `0x800AC2CC`; the menu runs it only when Enter Factory is booked as won in story mode, `0x800A6F4C`. The Final Mission's win is booked on Enter Factory, docs/MISSIONS.md "Master of Arena's story"): `0x8003EAC9` = 1, bit 1 set on rank 1 (Nine-Ball, gone for good), cleared on ranks 2-49 | `acr_gen1_arena_game_end`: `moa_cleared` set, Nine-Ball (disc rank 1) out of the list, everyone else back |
| After that | The mission never set their "beaten" bit 0, so they are back as opponents you haven't beaten: the first win pays prize money and part as usual | The same (first-win prizes as for anyone) |
| A mission after the end | Takes no one out | The same |

`0x8003EAC9` is written only by `0x800571D0`, so it is the **game-finished** flag (the RAM map called it
`sub_arena_fight`; cheat lists call it "champion arena unlocked").

**"Opponent unavailable, default win." is not a mission rule.** The challenge step (`0x800BF43C`; strings at
`0x80053FE0` / `0x80054004`) runs that path only when `0x8003EA7D` is not 0 (the Arena Maker's modes) **and** the
sortie check `0x8007E164` fails on the AC loaded at `0x80036FB0` (an illegal ranker). Then the opponent is marked
beaten with no fight ("default win"), and asking again gives "Opponent is unable to compete." Normal arena play never
reaches it. Armored-CoreR has no Arena Maker, so it isn't used (the 2026-11-30 build that gave a default win for
mission kills was wrong; see the changelog).

Save: `moa_cleared = 0/1` at the top of `arena.toml`, `hidden = [...]` per arena (by disc rank, 1 = out of the
list). Saves with the older `absent = [...]` line read every non-zero entry as hidden; saves with neither line read
as no one hidden.

Test switch: `ACR_ARENA_HIDE="0:49,0:48"` takes (arena : disc rank) out of the list, as a mission kill does. Disc
rank is the rank on a new game. (`ACR_ARENA_ABSENT`, its old name, still works.)

## Stages

Pick in the challenge window (left / right; A fights, B backs out). All four come from the
disc import; out of area (OoA) boxes are the stage's own, read from the
disc by acr-import (re-import to get them):

| Stage | Id | Out of area |
|---|---|---|
| Green Silo | 27 | none (closed dome) |
| Ocean Platform | 39 | yes |
| Garden Plaza | 25 | yes |
| Night City | 36 | yes |

Walking out at the edges is stopped by walls on all three; you leave the
area by flying over the edge. Leaving the inner area shows the warning,
leaving it completely loses the fight.

## Testing

- `ACR_ROGUE_AUTOWIN=1` now also wins Arena fights a moment after they
  start (headless screen tests).
- Checked with the real disc (2026-11-25, Master of Arena USA): ladder
  names (Nine-Ball / Hustler One at rank 1 ... Angst / No Problem at 49),
  their ACs and emblems on the ladder panel, VS screen, a real win over Top
  Cap paying 10,000 C and HD-H10, a rematch, the Humanoid Ex Arena. All 23
  prize ids resolve to the part names in AC1Recomp's `arena-prizes.md`
  (prize 22 had no part table then; since 2026-12-04 it is SP-ABS_Re, rule 5).

## Stage lights (2026-11-25, branch `stage-lights`)

Every Arena stage is lit the game's way: each area uses its own light set
from the disc (three directional lights, a colour matrix and a back
colour), and every face gets the colour the game's GTE gives it (details:
`docs/research/gen1-stages.md`, "Stage lights"). Green Silo's middle floor
and dome use the dim, green-tinted set 10, so it's darker than before;
Night City's buildings use set 1 (dimmer, cooler); Ocean Platform and
Garden Plaza use set 0 (floors a little brighter than the texture). Needs
a re-import (`acr-import`); older imports and custom maps keep the fixed
light. No fog: the game's stage draw doesn't use it (it only exists to hide
the PS1's short draw distance), so it stays off.

## Backgrounds (2026-11-25, branch `stage-backgrounds`)

- **Far planes (from the disc):** Ocean Platform's sea and Garden Plaza's
  grass are flat sheets in the stage file (chunk 3, 11,750 units square).
  The engine tiles them out to the horizon just under the stage, lit like
  the stage's floors, so the sea and the grass reach the sky instead of
  stopping at the stage's edge. (How the game itself places them isn't
  read yet.) Since 2026-12-07 the sheet (a round model with a hole, the
  same on every stage) isn't copied as it is: its repeating picture is
  laid over one flat sheet past the stage's edge, so no round patches or
  gaps show far off (CHANGELOG 2026-12-07, "Far ground").
- **Skies (our own, not from the disc):** Ocean Platform and Garden Plaza
  get a daytime gradient (blue overhead, pale haze at the horizon) with
  drifting clouds high up; Night City (black in the game) a dark navy
  gradient with faint dark clouds. Green Silo keeps the game's starfield.
  The colours are in `k_backdrops` in `src/platform/sdl3/demo_stage.c`;
  the cloud picture is made by the program (no files).
- **Horizon haze:** on those three stages the distance fades into the
  sky's horizon colour from 18,000 to 39,000 units, so the far planes meet
  the sky without a hard edge. This is not the PS1's fog (that stays off);
  inside the arenas nothing is close enough to be touched by it.
- Needs a re-import for the far planes (`far.obj`); the skies need none.
- **Added 2026-12-02:** Snow Bunkers (lavender into a pale haze, light
  cloud) and Seabed (lit water above, deep blue below, faint light
  patches), coloured from each stage's own preview picture on the disc
  (MENU_TIM entry 9 + stage - 20). Not yet seen in the game: adjust in
  `k_backdrops` after a look.

## More stages (2026-12-02)

Pillar Hall (22), Dark Warehouse (26), Seabed (29) and Snow Bunkers (32)
are in the arena's stage list and the versus stage list (both hubs'
VERSUS offer and the network screen), owner's pick. 26 and 32 are link-cable-only stages on the disc
(no arena or VS code). Snow Bunkers' perimeter (out of area) is read from
its link code, so **it needs a re-import**. `test_gen1_stage` checks each
one: starts on a floor, a two-minute computer fight stays inside, and a
walk out of Snow Bunkers ends out of area.

**2026-12-03 (owner):** every mode offers the same eight stages: the Arena, Rogue Arena (solo and co-op) and
online / LAN versus (which also lacked Garden Plaza and Night City). Online keeps the open test floor last.

**2026-12-03 (owner), later:** 18 stages in the Arena, Rogue Arena and versus, and 3 more in versus only
(`src/platform/sdl3/stage_list.c`, one list for every mode):

| | Stages |
| --- | --- |
| Every mode | the eight above; Master of Arena's Lunar Base (20), Scaffold Yard (24), Red Dusk Town (28); Project Phantasma's Dark Cavern (75), River Plains (78), Floating Islands (79), Abandoned Factory (82), Chrome Test Lab (84), Snow Town (85), Sundown Desert (81) |
| Versus only | Space Ice Floes (21), Flooded City (76), Castle Towers (77) |

Project Phantasma's stages are its stage number + 50 (its stage 25 = ACR 75; its mission maps are 50-66). acr-import
writes all 20 of its fight stages (20-39 -> 70-89) from that disc alone (`acr_export_pp_fight_stages`): its own
light sets (FDAT 200) and out-of-area boxes (its arena code at `0x800956F0`; stages outside its arena list carry a
stale arena file, so their VS code at `0x8008F5D0`, else their link code at `0x800904B0`). An import that already
has Phantasma gets them at the next start (refresh; probe `stages/75/stage.toml`). A stage the import lacks is
left out of the pickers. Names (working names for 21 and 28) stay for the fight screens; **the pickers show no
names**: the stage's preview and "3 / 18" under it, turned with LEFT / RIGHT (Rogue Arena's STAGE row notes the
same number).

**Previews at the disc picture's angle (2026-12-03, owner).** `stage_preview.c` `k_shots`: for each listed stage,
the eye, yaw, pitch and field of view of its picture on the disc (MoA MENU_TIM 10 + id - 20, PP MENU_TIM 52 +
its stage - 20), found by matching flat-shaded renders of the imported stage against the picture by eye. The
preview holds that view, swaying 4 degrees each way. Approximate: adjust a row after a look in the game.
`test_gen1_stage` (with `ACR_STAGE_DIR`) checks the new stages' starts and a computer fight; 20 and 24 start in
the air over their floor (a drop); 21 and 77 are floors over a drop (falling ends the round out of area).

## Still to do (step 7)

- Missions calling `acr_gen1_arena_set_absent` when an arena pilot dies.
- The player's emblem on the VS screen once EDIT EMBLEM exists.

## All arenas open (2026-11-29)

**Why:** until progression is added, the user wants every arena playable. The MoA arenas (MoA ARENA, the
leg arenas, the Ex Arenas) were all locked behind earlier ladders.

**What changed (`src/platform/sdl3/arena.c` only):** `all_open()` is on by default. Every arena row in
the list and the hub is OPEN, and on any ladder you can challenge any rank above you (not only the next
one, and MoA ARENA without first topping the sub arena). Still enforced: the leg arenas need their legs,
the AC must be complete, and below you is rematches only. The rules in `src/gen1/acr_gen1_arena.c`, the
ranks, wins and saves are unchanged.

**To revert:** run with `ACR_ARENA_LOCKS=1` for the game's locks, or revert the merge commit.
(`ACR_ARENA_UNLOCK=1` still works and opens everything either way.)
