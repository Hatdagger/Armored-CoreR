# Dual Analog and the shared stick code

Three ways to play Gen 1: **Classic** (buttons / d-pad, as on the disc),
**Dual Analog** (AC1's controls and every AC1 limit, driven proportionally
by two sticks; a setting, not a part) and **Modern** (SP-MODERN,
docs/MODERN-CONTROLS.md). The full design is the project doc
`modern-controls.md`. All numbers are stand-ins, to tune on a real
DualShock.

## Build order

1. **Stick shaping + 7-byte pad + replays storing the sticks.** Done
   2026-11-30 (PR #179).
2. **Dual Analog setting and movement.** Done 2026-11-30 (below).
3. SP-MODERN moves onto the same stick code.

Credit: analog control feel inspired by VanLaser's True Analogs patches
for Armored Core (which use algorithms from AC Nine Breaker). Only the
ideas are used; the code here is our own.

## The setting

**SYSTEM > SETTINGS > CONTROLS**, controller tab: **P1 STICKS** and **P2
STICKS**, each CLASSIC or DUAL ANALOG (A toggles). Saved in
`controls.toml` beside the save as `sticks_p1` / `sticks_p2` (0 / 1), per
player slot, next to the button mapping. (The design said "saved with the
pilot"; the button mapping already lives per machine in controls.toml, so
the scheme sits with it.)

### Buttons (owner, 2026-11-30)

Dual Analog has its own button layout, mapped on its own tab of the
CONTROLS page (**CLASSIC / DUAL ANALOG / KEYS**); each player uses the
layout of their own stick scheme. Standard:

| Button | Does |
|---|---|
| L1 | weapon change |
| L2 | boost |
| R1 | blade |
| R2 | shoot |
| R3 (click) | level the sight, also while the stick is pushed up or down (fixed, can't be remapped) |
| Select | switch target (as CLASSIC) |

Strafe and tilt rows start unbound (`--` on the page; the sticks do them)
and can be given a button. Saved in `controls.toml` as `dual_boost`,
`dual_fire`, ... (`-1` = unbound); files from before keep the standard.
R3 sends the sim's "level" look (as L2 + R2 on CLASSIC) for 0.4 s after a
click, long enough to come level from the furthest tilt; moving the right
stick up/down or a tilt button ends it.

| Dual Analog | Does |
|---|---|
| Left stick up / down | walk forward / back, speed by the push |
| Left stick left / right | strafe, speed by the push |
| Right stick left / right | turn, speed by the push |
| Right stick up / down | tilt the view, speed by the push |
| D-pad | walk and turn as CLASSIC, at full speed |
| Mapped strafe / tilt buttons, boost and the rest | as mapped, a full push |

Directions are the sticks' 8-way buttons (`acr_stick_dirs`): an axis
counts within 67.5 degrees of it, so a push mostly forward does not also
turn on a little strafe, and the right stick turning does not drift the
view. `read_input` in `main.c` fills the stick bytes; SP-MODERN pilots keep
their own reading (`read_modern`) until step 3.

## Movement (`src/gen1/acr_gen1_sim.c`, `ACR_DUAL_*`)

Only when a stick byte is not 0 and the pilot is not on modern controls.
A full push is exactly AC1 (tests check it), never faster.

| What | Rule | Stand-in |
|---|---|---|
| Walk / strafe | the walk animation, with the ground it covers, plays at (left stick length / 127) of its speed, linear: the feet never slide | |
| Slowest walk | never below this share, so a step always ends | `ACR_DUAL_MOVE_MIN_PCT` 25 |
| Letting go | the step under way finishes at full speed, as in AC1 | |
| Turn | the legs' turn cap times (right x / 127)^1.5; the turn still builds up at the legs' rate, and easing back slows it at once | |
| Look | grows from 0 to `LOOK_PROP_PCT` of AC1's speed up to `LOOK_EDGE_PCT` of the travel; held past it, ramps to AC1's speed over `LOOK_EDGE_TICKS` game ticks | 60 %, 90 %, 10 |
| Boost, jump, energy, FCS, weapons | untouched; boost direction steers from the stick, boost speed does not drop on a half push | |

The sim keeps two new values per AC (`walk_acc`, `look_hold`), in the
match hash, so `ACR_REPLAY_RULES` is 20: replays from rules 19 are refused
as "another version". Fights without sticks play exactly as in 19.

Smooth part push (2026-12-07, `ACR_REPLAY_RULES` 42; a first try, rules 41
/ PR #337, was reverted in PR #340): on a part push the AC used to move a
whole walk frame on some ticks and none on others (at a half push, every
other tick), and the pose held a frame for several ticks, so a slow walk
looked jittery. Now:
- each tick moves its share of the coming frame (`walk_lead`; `walk_done_x`
  / `_z` keep what of it has moved; the tick that plays the frame adds the
  rest, so each frame still covers exactly its own ground);
- what is left over when a step ends leads into the next step as soon as
  the pad has picked it (the disc's walks are made of 2-frame steps, so
  without this every other tick caught up: #337's bug);
- a stick length of `ACR_DUAL_MOVE_FULL` (124) or more is a full push: the
  shaping rounds each axis down, so a full diagonal comes out about 125
  long (#337 walked it on the part-push path, which showed its bug at full
  tilt);
- the renderer draws the pose part way into the frame
  (`acr_gen1_walk_frame`, from `walk_acc` and `walk_last`), also on a new
  animation's first frame.

Measured at 60 frames a second on the disc's walk sets (a harness on
`acr_gen1_ac_step`): a half push used to stand still on 180 of 540 frames;
now none, with the per-frame movement as even as a full push's, and the
pose advancing evenly. A full push (straight or diagonal) and the
original pad play exactly as before.

## Stick shaping (`src/core/acr_stick.{h,c}`)

Written from the design doc's numbers; integers only, no OS calls.

| What | Value | Where |
|---|---|---|
| Deadzone | 12 % of travel, measured on the stick's length (radial), so diagonals don't snap to an axis | `ACR_STICK_DEADZONE_PCT` |
| Past the deadzone | output starts from 0 and grows evenly to full: no jump | `acr_stick_shape` |
| Outer edge | the last 6 % counts as full tilt | `ACR_STICK_EDGE_PCT` |
| Diagonals | never longer than a straight full push | |
| Output | one signed byte per axis, -127..127 | `acr_stick` |
| Direction buttons | 8 ways: an axis counts within 67.5 degrees of it, so menus and anything reading buttons keep working | `acr_stick_dirs` |

## The pad (rollback version 3)

`acr_rb_pad` is now 64 bits, 7 bytes on the wire and in replays:

| Bytes | What |
|---|---|
| 0-2 | the buttons, as before (18 bits) |
| 3 | left stick x (+ right) |
| 4 | left stick y (+ forward) |
| 5 | right stick x (+ right) |
| 6 | right stick y (+ up) |

The values are `acr_gen1_input.stick_lx / _ly / _rx / _ry`. A Classic pad
sends 0.

Every pad, so split screen and player 2 get the same treatment. The
rollback guess keeps the sticks like held buttons.

- Rollback packets: version 3, at most 32 pads (was 48), 252 bytes at
  most, under the SDL link's 256.
- Lockstep packets: version 2 (not on the link yet; see docs/LOCKSTEP.md).
- Handshake: protocol 7, so an older build is refused with the usual
  "different builds" message.
- Replays: format 2 (docs/REPLAYS.md). Format 1 files still play, sticks 0.

## Online and replays

- Analog values change most steps while a stick moves, so the rollback
  guess (the last pad) will miss more often than with buttons. If
  corrections get heavy online (the netplay screen shows them), round the
  axes before packing (e.g. to steps of 4) rather than changing the
  shaping.
- Replays of Dual Analog fights are larger for the same reason.
- Classic and Dual Analog pilots meet online with no handicap: each
  machine sends its own pad and both run the same rules.

## Revert

- Step 2 (setting + movement): `git revert -m 1 <merge>` of its PR. Or,
  without a build: set both players to CLASSIC on the CONTROLS page
  (`sticks_p1 = 0`, `sticks_p2 = 0`), which sends no stick bytes and plays
  exactly as before.
- Step 1 (#179): revert its merge too. That brings back 3-byte pads
  (rollback 2, lockstep 1, protocol 6, replay format 1).
Replays recorded in between are then refused, which is expected.
