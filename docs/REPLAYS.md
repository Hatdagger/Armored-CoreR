# Replays

A replay is a fight saved as **the controls that were pressed**, not as a
film. The fight's rules give the same result from the same controls on every
machine (rollback netplay relies on the same thing), so the pads are all it
takes to watch a fight again, from any camera. Design: [DESIGN.md](DESIGN.md),
"Replays" and "Spectating".

## Watching a fight again and photo mode (2026-12-17)

In the game now, on this PC (not saved to files yet):

- **Recording.** Every fight run on this PC (Arena, VS and split screen, AC TEST,
  Rogue Arena, missions, SPAR) is recorded while it runs: the battle every 10 s
  (a base), each step's controls for every AC (the computer pilots' too) and,
  when the game changed the battle between two steps by itself (intros putting
  ACs on their spots, refills, a challenger dropping in), exactly what changed.
  About 1 KB a second, the last 8 minutes kept, in memory only. A new round
  starts a new recording. Not online fights (both PCs would have to wait), not
  the rankings, not the title screen's film. `src/platform/sdl3/fight_replay.{h,c}`,
  tests in `tests/test_fight_replay.c`.
- **REC** on the HUD while it records, in the Arena and VS only (never in
  missions, the owner's 2026-11-19 rule).
- **Watching.** Once a round is over, **Y** (Tab) opens the replay: the fight's
  own step runs again on the same controls, so it plays out exactly as it did,
  with its effects and sounds. The result waits while you watch. Headless runs
  check it: every 30 steps the replay compares the battle with the recording
  ("replay: played to the end, 0 checks played out differently" in the log).
  - A play / pause, LB / RB 5 s back / on (Q / E), d-pad up / down speed (1/4 to
    4x), d-pad left / right which AC (Z / C), X the camera: **CHASE** (the game's
    own camera on that AC), **ORBIT** (round it, sticks steer), **TV** (set
    cameras near the AC, a cut every few seconds; the first one shown), **FREE**
    (fly anywhere: left stick moves, right stick looks, LT / RT down / up;
    WASD, IJKL, R / F). Back (H) hides the words, B (Esc) back to the result.
- **Photo mode.** From the pause menu (PHOTO MODE, mid-fight) or Y in a replay:
  the fight stands still, the HUD goes, a free camera with zoom (LB / RB, Q / E).
  X picks the look: **CRT** (cut to 4:3, a 640 x 480 signal, scanlines, the
  shadow mask's stripes, the glass's curve and a slight glow), **CRT FLAT** (the
  same without the curve) or **CLEAN** (the window as drawn). A (Enter) saves a
  PNG to `photos/` in the save folder (`ACR-<date>-<time>.png`, 1280 x 960 for
  the CRT looks). `src/platform/sdl3/fight_cam.{h,c}`, `photo_filter.{h,c}`
  (`tests/test_photo_filter.c`).
- Testing aids: `ACR_ROUND_MS=ms` (the first fight's round that long),
  `ACR_REPLAY_AT=ms` (opens the replay that long after the round ends),
  `ACR_REPLAY_SEEK=ms`, `ACR_REPLAY_CAM=0..3` (CHASE ORBIT TV FREE),
  `ACR_REPLAY_PAUSE=1`, `ACR_PHOTO_AT=ms` (a photo that long after the start),
  `ACR_PHOTO_STYLE=0..2`, `ACR_PHOTO_DIR=folder`. Example:
  `ACR_STAGE=39 ACR_NO_INTRO=1 ACR_ROUND_MS=12000 ACR_REPLAY_AT=1000 ACR_REPLAY_CAM=2 tools/headless/shot.sh <import> /tmp/h /tmp/r.bmp 30000 "" 640x480 --test --ai-vs-ai`.
- Not yet: online fights, spectating. Saving to files: next section.

## Saved replays and sharing them (2026-12-17)

- **Saving.** In the replay viewer, **START** (F5) keeps the fight as a file:
  `replays/ACR-<date>-<time>-<title>.acrreplay` in the save folder. "REPLAY
  SAVED: DATA > REPLAYS." says it worked. About 1 KB a second of fight; a
  16 s VERSUS round is 14 KB.
- **DATA > REPLAYS** (the hub's DATA column, last row): every replay in the
  folder, newest first (what, length, when; the ACs and pilots under the
  list). A: **WATCH**, **EXPORT A COPY** (to `Documents/Armored-CoreR Replays/`),
  **DELETE** (A twice). WATCH builds the fight from the file and opens the
  viewer at once (all cameras, speeds, photo mode); B goes back to the list.
  Nothing is booked.
- **Sharing.** Send the exported file to another player; they drop it on the
  game's window while DATA > REPLAYS is up (or copy it into their `replays/`
  folder). Their game rebuilds the ACs from **their own disc import**, so the
  file holds no disc data: no models, textures, maps, sounds or part tables.
- **What is in a file** (`src/platform/sdl3/replay_file.{h,c}`): a text head
  (title, kind, when, stage and map side, each AC's name, pilot, part numbers
  and paint), then each AC's figures as flown kept as the **difference** from
  what its parts give (Human PLUS energy, Rogue Arena boons, the step rate),
  then the steps (`fr_export`): controls, the game's own changes between steps,
  and a base every 10 s, the bases also kept as differences from a template
  the watching PC makes from the parts (full AP, weapons, ammo). The battle's
  pointers are left out and put back by the watching PC (`replay_link` in
  main.c). The checks every 30 steps are of the battle without pointers, so a
  file is checked on any PC ("replay: played to the end, 0 checks played out
  differently"; checked 2026-12-17 on a second, fresh save folder).
- **Version guard.** The head carries the battle's layout (`rf_layout`: the
  sizes of the battle, fighter, unit, AC figures, weapon and controls). A file
  from a build laid out differently shows **OLD** in red and isn't played.
- **Not saved yet:** Gen 2 fights, online fights (not recorded), a mission
  whose units are borrowed from another map (P4 Alternate layout's drones).
  The viewer says so when START is pressed. Missions are saved: see "Mission
  replays" below.
- Testing aids: `ACR_REPLAY_SAVE=1` (with `ACR_REPLAY_AT`: saves as it opens),
  `ACR_REPLAY_DIR=folder` (instead of `replays/`), `ACR_REPLAY_WATCH=file`
  (watches it from the hub, `ACR_REPLAY_WATCH_AT` ms after the start, default
  6000; `ACR_REPLAY_SEEK` / `_CAM` / `_PAUSE` apply), `ACR_REPLAY_LEAVE=1`
  (leaves a file's viewer at its end, back to the list). Example: save with
  `ACR_NO_INTRO=1 ACR_ROUND_MS=15000 ACR_REPLAY_AT=1500 ACR_REPLAY_SAVE=1
  ACR_REPLAY_DIR=/tmp/rp tools/headless/shot.sh <import> /tmp/h1 /tmp/a.bmp
  45000 "" 640x480 --test --ai-vs-ai --stage 27`, then watch on another home:
  `ACR_REPLAY_WATCH=/tmp/rp/<file> ACR_REPLAY_LEAVE=1 tools/headless/shot.sh
  <import> /tmp/h2 /tmp/b.bmp 40000 "" 640x480`.

## Mission replays (2026-12-17)

Fights with enemy units save and replay exactly too: our own missions (C
missions, MY MISSIONS), Master of Arena's missions, and a menu fight on a
mission map. START (F5) in the viewer after the mission ends, as for any fight.
In DATA > REPLAYS they are titled `MISSION C3: CRATER PATROL`.

- **How.** A mission's replay is file **version 2** (a fight without units is
  still written as version 1). Its head adds `units_map` (the map whose units
  joined), `units` and `units_check` (how many the mission set up, and a check
  of them), `mission` (the mission's id, e.g. `C3`, `MOA-00`; none for a menu
  fight on the map) and `variant`.
- **Watching** sets the mission up from the watching PC's own import and
  mission files, the same way a sortie does (`missions_replay_use` puts the
  mission in as flown; `demo_units_join` joins its units into a scratch battle,
  `g_rl_units` in main.c; the mission file's perimeter, fog and dust apply).
  The steps then play on it. `replay_link` gives the file's battle this PC's
  pointers: each unit's animations, the enemy-AC records and their weapons,
  the mission's spec and map sections.
- **Still no disc data in the file.** The units as the mission set them up
  (places, AP, attack: figures from the disc's placements) go into the
  template the bases are kept against (`rf_template_units`), so they cancel
  out like the ACs' parts do; the file keeps only what the fight changed.
  A mission pointer is kept as "was set" (`fr_sanitize`: 1 or 0), never as an
  address.
- **Guards.** The watching PC must set up the same mission: same number of
  units and the same check, else "THIS REPLAY'S MISSION IS SET UP DIFFERENTLY
  HERE." (a different disc import, or a different version of the mission
  file). A mission this PC doesn't have: "THIS REPLAY'S MISSION ISN'T ON THIS
  PC." (a MY MISSIONS file has to be shared along with its replay).
- **Checked 2026-12-17**, headless at 640x480, each saved on one save folder
  and watched to the end on a fresh one, "0 checks played out differently":
  C2 Salvage Squad (4 ACs), C3 Crater Patrol (waves, an enemy AC), C7
  Causeway Blockade, C34 Squad Rematch and C35 (AC-bodied units), Master of
  Arena's first mission (map 0, 32 MTs). A plain VERSUS file (version 1) still
  saves and plays. Missions on Project Phantasma / AC1 maps were not flown
  here (the test import had Master of Arena only); they use the same path.
- Example: `ACR_MISSION=C3 ACR_MISSIONS_ALL=1 ACR_NO_INTRO=1
  ACR_HOLD="1,0,0,0,1" ACR_UNITS_DOWN_AT=45000 ACR_UNITS_DOWN_WAITING=1
  ACR_REPLAY_AT=1500 ACR_REPLAY_SAVE=1 ACR_REPLAY_DIR=/tmp/rp
  ACR_SHOT_KILL=260 tools/headless/shot.sh <import> /tmp/h1 /tmp/a.bmp 170000
  "" 640x480`, then `ACR_REPLAY_WATCH=/tmp/rp/<file> ACR_REPLAY_LEAVE=1
  ACR_SHOT_KILL=250 tools/headless/shot.sh <import> /tmp/h2 /tmp/b.bmp 120000
  "" 640x480`. A mission that only ends when the player does something
  (MOA-00) ends with `ACR_AP_PCT=4` (shot down: the replay opens all the same).

## Where it stood (2026-11-25)

**In:** the engine part, `src/net/acr_replay.{h,c}`, with its tests
(`tests/test_replay.c`). No files, clocks or memory allocation in it, so it
goes to the Xbox as it is.

- Recording a match step by step (2 to 4 players), or an **online match** from the pads that
  are final behind rollback: both machines end up with the same file, byte
  for byte.
- Playing back: a step at a time (for watching) or all at once (for checking
  a file). Jumping back is copying the reader along with the match.
- Saving **while the fight goes on**: a replay that was never closed (the
  game shut mid-fight) still plays as far as it goes.
- **Following a fight that is still going**: fed the bytes as they are
  recorded, in pieces of any size, a spectator runs the fight from its
  first step and follows along. A player who joins late catches up the
  same way (a minute of fight replays in a fraction of a second), so no
  snapshot has to be sent.
- Refusing what can't play: damaged files, files from a build whose fights
  play out differently, files made from different game data. Each with its
  own message.

**Not in yet (needs the game's main loop, so it waits for the open PRs):**

- The game recording its fights and saving the files.
- The **REC** light on the HUD: on only while a replay is being recorded,
  in the Arena and VS, never in missions (user, 2026-11-19).
- A REPLAY screen to pick and watch one, and the replay cameras.
- Spectating: the replay's bytes sent to the watchers as they are recorded
  (the reading side is in: `acr_replay_grow`).

## Size

Measured in the tests, at 60 steps a second:

| Fight | Steps | Bytes |
|---|---|---|
| Two players holding their controls | 4,000 (64 s) | 462 |
| Two restless players (about ten changes a second each) | 4,000 (64 s) | 20,938 |
| The same as raw pads | 4,000 | 56,000 |
| Co-op, two players and two computer pilots | 3,000 (48 s) | 15,289 |

(Format 2, 7-byte pads. With Dual Analog the sticks change most steps
while they are moving, so a Dual Analog fight will be larger: up to about
the raw size for that player.)

A pad only costs bytes when it changes. Computer pilots that fly inside the
match (co-op) cost nothing: they are flown again from the seed.

## What a file holds

Little-endian. A 32-byte header, the game's setup block, then records.

| Bytes | Header field |
|---|---|
| 0-3 | `ACRP` |
| 4 | format (2; 1 before 2026-11-30) |
| 5 | kind: 0 a match (`acr_gen1_match_step`), 1 a fight the game runs itself |
| 6 | tracks: pads saved each step, 1 to 4 |
| 7 | bytes in a pad (7; 3 in format 1) |
| 8-11 | rules version (`ACR_REPLAY_RULES`) |
| 12-15 | data check (the online one: parts, motion, stage) |
| 16-17 | step length, ms |
| 18-19 | steps between checks |
| 20-23 | random seed |
| 24-25 | length of the setup block |
| 28-31 | hash of the header and the setup block |

The **setup block** is the game's own: who fights whom and where (builds,
colours, stage, mode, names, computer pilots' profiles). The replay code
keeps it safe and hands it back; it doesn't read it.

| Record | Meaning |
|---|---|
| `00`-`7F` | that many + 1 steps with the pads as they stand |
| `80` + track, 7 bytes | that track's pad from the next step on: 3 bytes of buttons, then the shaped sticks as signed bytes (left x, left y, right x, right y; `src/net/acr_rollback.h`). Format 1: the 3 button bytes alone |
| `C0`, 4 bytes | a check: the fight's hash after the steps so far |
| `FE`, 16 bytes | the end: steps, last hash, result, rounds, wins, and a hash of every record before it |

Format 1 files (3-byte pads, before 2026-11-30) still open and play: their
sticks read as 0, which is what a Classic pad sends, so the fight is the
same. The rules version did not change with format 2.

Playback compares the checks (every 60 steps, the same ones online play
uses for its desync check), so a fight that goes differently is found at
the step where it happens.

## The tripwire test

`tests/test_replay.c` holds one fixed fight and the numbers it must end on
(`GOLDEN_*`). They are the same on every compiler and on Windows and
Linux; a build that disagrees would also fall out of step online.

When a change makes fights play out differently, that test fails and
prints what to do:

- **Meant** (a rule was changed): raise `ACR_REPLAY_RULES` in
  `src/net/acr_replay.h` and put the printed numbers in the test. Replays
  from before are then refused with "MADE BY ANOTHER VERSION OF THE GAME"
  instead of playing out wrongly.
- **Not meant:** the change broke something. Fix the change.

## Hooking it up (next)

- **Online** (`acr_rb`): `acr_replay_rec_rollback` after every
  `acr_rb_tick` / `acr_rb_settle`; `acr_replay_rec_end_rollback` when the
  match stops. The setup block can be what WELCOME already carries.
- **Local fights** (the main loop around `acr_gen1_battle_step`): kind 1,
  one track per AC, the computer pilot's pad saved like a player's
  (`acr_rb_pack`), with a check from the fight's hash every 60 steps.
- **Files:** a `replays/` folder beside the save, written a buffer at a
  time (`acr_replay_rec_drop`).
- **Spectators and late joiners:** the host sends the replay's bytes as
  they are recorded and the watcher calls `acr_replay_grow`. The message
  layer from the Rogue Arena co-op work (`acr_msg`, PR #20) already
  delivers whole messages in order over UDP, so each saved buffer can go
  out as one message; nothing new is needed for the transport.
- **Lockstep matches** (PR #26): every step that runs is final, so the
  recorder takes `acr_ls_pads` after each tick, a track per player.
