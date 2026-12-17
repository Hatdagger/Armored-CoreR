# Mission grades and hidden bonus objectives

Added 2026-12-17 (coordinator's pick 4 of the owner's "queue up a lot of improvements ... merge it all").
Our own mission files only (ARMORED CORE [R] folder and MY MISSIONS). Master of Arena, Project Phantasma and the
training are not graded.

## What the player sees

- After a sortie, a **MISSION GRADE** screen comes before the income and expense report: five scored rows, the
  hidden objectives, the extra pay, and the rank letter (S, A, B, C, D) stamped on the right. A failure has no grade.
- The mission list shows the best rank in place of COMPLETED (`RANK S` in gold).
- The briefing's first page shows BEST RANK and HIDDEN OBJECTIVES n / m. Objectives never met read `? ??????`;
  once met in any sortie, their name and goal are shown from then on.

## Scoring (0-100)

| Part | Points |
|---|---|
| AP left | 35 x AP left / AP max |
| Time | 25 within par, falling to 0 at 3 x par |
| Enemies down | 15 x downed / enemies that showed up (15 when none) |
| Ammunition | 10 at no ammo bill, 0 at half the reward |
| Hidden objectives | 15 x met / count |

S 88+, A 74+, B 58+, C 40+, D below.

**Pay** (special addition on the report, success only): S +30%, A +15%, B +5% of the reward, and +5% of the reward
(at least 500 C) for every hidden objective met in that sortie. Paid every time, not only the first.

**Par**: the file's `par`, else 60 s + 12 s per enemy, kept within 1:30 .. 7:00, and never over 3/4 of the
mission's time limit. Time is the battle's own tick count (22 a second; the intro hold isn't counted).

## Hidden objectives

Mission file key `hidden = [...]`, up to 3:

| Entry | Name | Asks |
|---|---|---|
| `"ap N"` | IRON HIDE | clear with N% AP or more |
| `"time N"` | BLITZ | clear within N seconds (`"time"` alone: within par) |
| `"sweep"` | CLEAN SWEEP | down every enemy that showed up |
| `"ammo N"` | PENNY PINCHER | ammo bill of N C or less (`"ammo"` alone: a tenth of the reward) |
| `"kills N"` | HEADHUNTER | down N enemies yourself |
| `"flawless"` | UNTOUCHED | clear without losing any AP |

No `hidden` key: two are picked from the mission id (always the same two for a mission): one of AP 70 / par time /
sweep / ammo, plus a different second one that can also be flawless or AP 85.

## Code

- Rules: `acr_gen1_mission_grade`, `acr_gen1_hidden_*`, `acr_gen1_grade_par` in `src/gen1/acr_gen1_missions.c`.
- Record: `grade[]` / `found[]` in `acr_gen1_mission_record`; save key `grades = ["C1 5 3", ...]` (id, grade 1 D ..
  5 S, objective bits) in `[missions]`. Older builds ignore the key.
- Enemy tally: `acr_gen1_battle_enemy_tally` (units that became active or were downed, not quietly removed ones,
  plus enemy ACs). main.c passes it and the time with `missions_set_tally` before `missions_fight_over`.
- Screens: `draw_grade`, `brief_grades`, `status_of` in `src/platform/sdl3/missions.c`.
- Tests: `test_grades` in `tests/test_gen1_missions.c`.
- Headless check: `ACR_NO_TIPS=1 ACR_MISSION=C1 ACR_UNITS_DOWN_AT=2000 ACR_UNITS_DOWN_WAITING=1`, picture at ~75 s;
  the log line `missions: C1 graded S (score ...)` gives every part.

## Way back

Revert the merge commit. Saves keep a `grades` line that older builds skip.
