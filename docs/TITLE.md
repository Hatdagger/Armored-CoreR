# Intro movie, title screen and attract demo

Added 2026-12-16 on the owner's ask ("Add an intro movie, title screen,
attract video etc."). Our own look and words: the shell font, the HUD's
amber, the disc's stages and arena ACs from the player's own import. Nothing
is shipped and nothing is copied from the discs' films.

## What the player sees

1. **Intro movie** (41 s, any button skips). Two of the disc's arena ACs,
   picked at random, fight on a random arena stage, each flown by its own
   pilot with its own colours and option parts. The engine films it:

   | ms | Shot | Words (lower bar) |
   |---|---|---|
   | 0-4000 | black | THE SURFACE WAS LOST LONG AGO. / WHAT REMAINS LIVES UNDERGROUND. |
   | 0-9500 | crane: high off the first AC's side, coming down round it | THE CORPORATIONS RULE WHAT IS LEFT. |
   | 9500-14000 | low track beside the first AC | THEY FIGHT THEIR WARS BY CONTRACT, |
   | 14000-18500 | orbit round the first AC (its name plate) | WITH HIRED PILOTS IN ARMORED CORES. |
   | 18500-23000 | over the second AC's shoulder | NO FLAGS. NO SIDES. ONLY THE PAY. |
   | 23000-27500 | low close-up of the second AC (its name plate) | THEY ARE CALLED RAVENS. |
   | 27500-32000 | high behind the first AC (the stage's name) | |
   | 32000-36400 | rising away from them | THE ARENA IS WAITING. |
   | 36400-41000 | to black, the logo builds itself | |

   Black bars top and bottom, a quick dip to black at each cut, no HUD,
   "START: SKIP" in the top bar.
2. **Title screen.** The logo (ARMORED CORE, an amber rule, [R]) builds
   itself in over a stage seen from the stage pickers' slow, high camera
   (a different stage each time), dimmed, with faint scan lines. PRESS START
   (A / ENTER / CLICK, a tap on Android) goes on to the hub. The foot says
   "A FAN PROJECT. IT PLAYS FROM YOUR OWN DISCS."; the build number is top right.
3. **Attract.** Left alone on the title for 25 s, the game plays a **DEMO**
   (two random arena ACs, the fight's own camera and HUD with three set
   shots between, the match card after GO, DEMO PLAY / PRESS START in a band
   across the lower middle; up to 50 s, or 4 s after a KO), then back to the
   title; the next time, the **intro movie**; and so on, taking turns. Any
   button, key, click or tap goes back to the title.

Text is 12-20 HUD units (a 480-line grid), whole units, so it reads on a 4:3
CRT at 480p; long names shrink to fit.

## Setting

SYSTEM > SETTINGS > GRAPHICS > **TITLE SCREEN**: MOVIE + TITLE (standard),
TITLE ONLY (the title at start, demos and movies when idle), OFF (straight
to the hub, as before). settings.toml `title_screen` 2 / 1 / 0.

## Rules

- The films are `g_rogue_fight` 6 in main.c: booked nowhere (no ladder,
  record, credits, Community Arena, rankings), never recorded for AI pilot
  training (`g_autopilot` is on), no save touched. Afterwards the garage's
  own AC is loaded back, as after an Arena fight.
- An import with fewer than two arena opponents (the old thin import) gets
  the title only: no movie, no demos.
- Skipped when the game starts somewhere else: `--test` and every command
  line that starts a fight or a link, the community rankings and the ranker,
  key scripts (`ACR_KEYS`), `ACR_MISSION`.
- Each set shot is about one AC: a wall or pillar between it and the eye
  pulls the eye in toward that AC; at each cut main.c tries the shot on both
  sides of the two ACs and keeps the side the stage leaves clearer. On a big
  field (Ocean Platform) no shot frames the empty middle.

## Testing aids

- `ACR_TITLE=1`: the title even with `ACR_KEYS` (an `ok` in the script is
  START, or skips a film).
- `ACR_TITLE_NO_MOVIE=1`: the title at start without the movie.
- `ACR_TITLE_DEMO=1`: a demo straight away.
- `ACR_TITLE_STAGE=<id>`: the films on that stage.
- `ACR_NO_TITLE=1`: straight to the hub.
- `ACR_SHOT_EVERY=<ms>` with `ACR_SHOT_SEQ=N`: N pictures that many ms
  apart (rather than N frames in a row), to look at a whole film in one run.

Stills: project files `screens/title/`.

## Code

- `src/platform/sdl3/title.{h,c}`: the title screen, the logo, the idle
  clock, the films' shots and overlays.
- `src/platform/sdl3/main.c`: `MODE_TITLE`, the start, presses, starting a
  film (`g_title_go`), its camera (side choice, stage clip), the HUD hidden,
  its end.
- `src/platform/sdl3/settings.{h,c}`: the TITLE SCREEN row.
