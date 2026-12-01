# Dual Analog and the shared stick code

Three ways to play Gen 1: **Classic** (buttons / d-pad, as on the disc),
**Dual Analog** (AC1's controls and every AC1 limit, driven proportionally
by two sticks; a setting, not a part) and **Modern** (SP-MODERN,
docs/MODERN-CONTROLS.md). The full design is the project doc
`modern-controls.md`. All numbers are stand-ins, to tune on a real
DualShock.

## Build order

1. **Stick shaping + 7-byte pad + replays storing the sticks.** Done
   2026-11-30 (this page).
2. Dual Analog setting (Options > Controls, per pad, saved with the
   pilot): the sticks drive walk / strafe / turn / look proportionally,
   never above AC1's own speeds.
3. SP-MODERN moves onto the same stick code.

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
sends 0, and **nothing sends anything else yet**: the platform code fills
them in step 2. Nothing in the sim reads them yet either, so fights play
out exactly as before (`ACR_REPLAY_RULES` unchanged, the tripwire fight's
hash unchanged).

Every pad, so split screen and player 2 get the same treatment. The
rollback guess keeps the sticks like held buttons.

- Rollback packets: version 3, at most 32 pads (was 48), 252 bytes at
  most, under the SDL link's 256.
- Lockstep packets: version 2 (not on the link yet; see docs/LOCKSTEP.md).
- Handshake: protocol 7, so an older build is refused with the usual
  "different builds" message.
- Replays: format 2 (docs/REPLAYS.md). Format 1 files still play, sticks 0.

## For step 2

- Analog values change most steps while a stick moves, so the rollback
  guess (the last pad) will miss more often than with buttons. If
  corrections get heavy online, round the axes before packing (e.g. to
  steps of 4) rather than changing the shaping.
- Replays of Dual Analog fights will be larger for the same reason.

## Revert

Revert the merge commit of this change on main (`git revert -m 1 <merge>`).
That brings back 3-byte pads (rollback 2, lockstep 1, protocol 6, replay
format 1). Format 2 replays recorded in between will then be refused as
"made by a newer version", which is expected.
