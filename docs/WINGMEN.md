# Hireable AI wingmen

Added 2026-12-17 (owner's "queue up a lot of improvements ... I want to be surprised" night; idea 1 of the
coordinator's list: "named AI Ravens with their own emblems and records fill empty mission slots, and you can hire
your favourites again").

## How it plays

- **Where:** any of our own mission files (MISSION > ARMORED CORE [R], and MY MISSIONS), flown alone on this PC.
  ACCEPT THIS MISSION? now reads **YES / WINGMAN / NO**. YES flies alone as before (key scripts unchanged).
  WINGMAN opens **HIRE A WINGMAN**.
- **Who:** every Raven of ACR ARENA and the ACR DEEP LEAGUE (docs/ACR-ARENA.md, 98 ACs), open from the start. Each
  flies its own league build, paint, emblem, option parts and Human PLUS, with its own AI sliders and skill, on our
  hard (utility) AI.
- **The list:** GO ALONE first, then your favourites (`*`, gold), then the Ravens you have flown with (`+`, most
  sorties first), then the rest by fee. The list opens on the last Raven you hired (**hire again** is two presses:
  WINGMAN, A). X marks or unmarks a favourite. LEFT / RIGHT (or L1 / R1) page. The right pane shows the emblem,
  pilot, AC, league and place, class, team, skill and Human PLUS, your record together (sorties, won, kills, times
  shot down), the fee and the profile text.
- **Fee:** 1,000 C + 180 C a skill point over 30 + 1,000 C a Human PLUS level + 60 C a place up its ladder; the Deep
  League a quarter more. ACR ARENA's #49 costs 1,000 C, Solace about 22,500 C, the Architect about 31,900 C. 10% off
  after 3 sorties together, 20% after 10. A fee you can't pay shows red, a fee above the mission's pay amber.
  It is taken off the mission's **income and expense report** as the **Special deduction** row, win or lose
  (nothing if the wingman never flew).
- **In the fight:** the wingman is a real AC on your side (team 0), the fighter after the mission's squad. It starts
  beside your start (900 to the right and 300 back, else the left, else behind: never through a wall), waits out the
  mission intro, then fights: enemy ACs and, unlike other AI pilots, the mission's units too. With no enemy within
  7,000 of it and you more than 1,800 away, it comes back to you (walking, boosting past 4,000). Light blue on the
  radar; **WING <PILOT> <AP>** top left (red when under a third, DOWN when shot down). Radio: an opening line, one
  when it is hurt, one per kill, one when it is shot down.
- **Record:** after the sortie its record with you is updated: a sortie, a success, the units it brought down, shot
  down or not. Kept in `wingmen.txt` in the save folder (one per device, not per save).
- **Not with:** split screen or online co-op, big matches, the training, the disc's own missions (MoA, AC1, PP keep
  their fighter slots), and nothing about Gen 2.

## Also in this change

- **ACR ARENA pilots now fly as written.** The roster's `ai =` line was read through `SDL_clamp(SDL_strtol(...))`,
  which reads the next number two or three times: every slider took a later number, and skill and Human PLUS came
  out 0 for all 98 ACs (the Architect flew at skill 0 with no Human PLUS). Each number is now read once. ACR ARENA and
  DEEP LEAGUE fights are harder than before, as designed.
- **Our AI can take a unit as its target** (`acr_gen1_fighter.sees_units`, `acr_gen1_ai_look`): only the wingman has
  it on. Every other AI pilot still sees no target when the battle picks a unit for it, as before.

## Files

- `src/platform/sdl3/wingmen.{h,c}`: the hire screen, fees, records (`wingmen.txt`), radio lines.
- `src/platform/sdl3/missions.c`: `MS_HIRE`, the YES / WINGMAN / NO box (`hire_ok`), the fee as the report's
  deduction (`wingmen_bill`).
- `src/platform/sdl3/main.c`: the wingman's fighter in a sortie (search "hired wingman"): build, paint, emblem,
  options, Human PLUS, AI, `wing_spawn`, `wing_regroup`, `wing_kills`, the radio and the HUD line; the record after
  the mission (`wingmen_after`).
- `src/platform/sdl3/arena.c`: `arena_acr_ac` (a league AC by place); the `ai =` fix.
- `src/gen1/acr_gen1_ai.c`, `acr_gen1_battle.h`: `sees_units`.

## Testing aids

- `ACR_NO_WINGMEN=1`: the box is YES / NO again.
- `ACR_WING_LOG=1`: every 2 s, the wingman's place, yours, its AP, target and controls.
- Key script (fuller MoA import, fresh HOME, `ACR_NO_TIPS=1`): 14 waits, `ok,wait,wait` (mail), `right,wait,ok`
  (MISSION), `down` x3 `,ok` (ARMORED CORE [R]), pick a row, `ok`, `right` x5 (pages), `ok` (box), `right,ok`
  (WINGMAN), then `up,ok` hires the dearest, `ok` alone flies alone.
- Copying a HOME: rewrite its `current-save.txt` to its own save, or the runs share the first copy's save.

## Way back

Revert the merge commit (`git revert -m 1 <merge>`). `wingmen.txt` can be deleted; nothing in saves depends on it.
To keep wingmen but put the old ACR ARENA pilots back, revert only the `ai =` hunk in `arena.c` (not recommended:
it was a bug).
