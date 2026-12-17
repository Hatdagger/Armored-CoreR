# Training and first-time tips

Added 2026-12-17 (coordinator's ask on the owner's "queue up a lot of improvements": an optional, skippable
training for new players, and first-time hints in the hub menus). Readable on a 4:3 screen at 480 lines.

## TRAINING (hub: MISSION > TRAINING)

The last row of the hub's MISSION column. It flies the mission file `data/missions/acr/c0-training.toml`
(id **T1**, `training = true`) straight away, no briefing: your garage AC on the meteor basin (map 4) with the
disc's units left out. A box low on the screen gives one lesson at a time:

| # | Lesson | Done when |
|---|---|---|
| | Welcome | 7 s |
| 1 | Walk | 2,200 units walked |
| 2 | Turn | a full turn |
| 3 | Strafe | 1,200 units sideways (to the facing) |
| 4 | Boost | 0.9 s of ground boost (caterpillars: in the air) |
| 5 | Jump and rise | 900 units above the start |
| 6 | Energy | the bar ran dry (no boost until full) and refilled; skipped for an AC that can't run dry |
| 7 | Lock on | 0.6 s locked. Three still targets come in 2,000-2,400 ahead (flag `lesson1`) |
| 8 | Fire | a target destroyed (or 20 s in and shots fired) |
| 9 | Switch weapon | the weapon changed; only with two or more guns |
| 10 | Blade | a swing; only with a blade |
| | Live fire | three light MTs (flag `lesson2`), 25% damage; destroying them ends the training |

- **Never stuck:** a lesson not done in 60 s of fight time moves on by itself (NEXT IN n shows from 30 s).
- **Skippable:** pause (Start / Esc) > LEAVE TRAINING. The hub entry is optional; nothing points the player
  at it but the first hub tip.
- **No cost:** no report, no ammo or repair bill, no pay, not counted in the online standings. It is booked
  as cleared (`T1` in the save's mission record), which shows the TRAINING DONE tip.
- **Alone only:** with split screen, a link or online the hub says it is flown alone.
- **Prompts follow the player's controls:** whatever player 1 pressed last (pad, or keyboard / mouse;
  before any press, a pad when one is plugged in), and for a pad its stick scheme (CLASSIC or DUAL ANALOG).
  Button names come from the CONTROLS page's own mapping (`controls_pad_label`, `controls_key_label`), so a
  remapped button shows as remapped. Energy only: Gen 1 has no heat gauge.
- Code: `src/platform/sdl3/tutorial.{h,c}` (reads the fight, changes nothing in it but the lesson flags);
  `main.c` (GC_TRAINING, `tutorial_frame` once a frame with the frame's game time, `tutorial_draw` over the HUD).
  The mission file's new keys are in [missions/CUSTOM.md](missions/CUSTOM.md): `training = true` and the
  `"lesson", n` trigger (`acr_gen1_mspec_set_flag`).

## First-time tips

A box over the screen the first time the player reaches: the hub (WELCOME, RAVEN: points at TRAINING and
CONTROLS), ASSEMBLY, the PARTS SHOP, MISSION SELECT and the ARENA list; and once on the hub after the
training is cleared (next steps). A / Enter closes it; B / Esc turns every tip off. Not in split screen's two
hubs or a Rogue Arena run's garage. Kept per install in `tips.txt` beside `controls.toml` (`seen` bits, `off`).

## Testing aids

- `ACR_MISSION=T1` flies the training directly; `ACR_TRAINING_AT=n` starts at lesson n (1-11; 8 and later
  also bring the targets in).
- `ACR_NO_TIPS=1`: no tips (older key scripts don't expect the box that eats the first press).
  `ACR_TIPS=<file>`: where tips.txt is.
- The log says `training: lesson n`, `lesson n done in t ms`, `moved on by itself`, `flag lessonN raised`.
- Checked headless (2026-12-17, 640x480): every lesson passes with `ACR_HOLD` (walk, turn, strafe, boost,
  rise, energy with `ACR_HOLD_FOR`, lock, fire; walking forward does not pass strafe), the live fire,
  then the whole run from the hub (tip, MISSION > TRAINING, `ACR_UNITS_DOWN_AT` for the end) back to the hub
  with the TRAINING DONE tip. Not checked: a real pad's prompts, switch weapon and blade by hand.

## Way back

Revert the merge (docs/CHANGELOG.md, 2026-12-17). Only the hub row, the overlay, the tips and the T1 file go;
saves are unaffected (a booked `T1` is just an unknown id to an older build; tips.txt is ignored).
