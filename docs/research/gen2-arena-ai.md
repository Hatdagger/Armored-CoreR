# Gen 2: Armored Core 2's arena AI, from the game's code

Roadmap step 5 (feel pass): how AC2's arena Ravens decide what to do, read from SLUS_200.14 (USA), so ACR's Gen 2
opponents can fight the same way. Work in progress, started 2026-12-14. Addresses are SLUS_200.14's; dump a range
with `tools/gen2/ai_dump.py` (needs `llvm-objdump -d --mcpu=mips3`). `<unknown>` lines in the dump are EE-only
instructions (128-bit loads, `sqrt.s`).

## When it runs

- The battle-mode byte at `0x2B6902` is set at `0x100450` from the main menu's choice: 0 story missions, **2 arena**,
  1 and 3 two-player VS. The AI opponent is set up (`0x10076c` -> `0x133460`) and run every frame (`0x10895c` ->
  `0x132680`) only in mode 2. Mission enemies use other code.
- Because mode 2 is non-zero, arena fights take the VS damage and heat rates (x 3.6, x 2.6): see gen2-feel-pass.md.
- The AI's result is a pad word (AI state +0xC) fed to the AC exactly like player 2's pad (`0x138ab8` ->
  `0x138df8`: an 8-frame input ring, unit +0xB4 held, +0xB8 pressed). So the AI drives the AC through the same
  buttons a player uses; ACR's AC2 body (`acr_gen2_move`) takes the same buttons.

## Data

- The arena loads Raven k's file (2200 + k, record at +0x8000) and copies (`0x255cc0`) record +0x1170 onwards to
  the pilot block **P** = `0x3C3868 + n x 0x2000` (n = AI pilot, 0 in the arena). So P + x = record + 0x1170 + x.
- **Behaviours**: P + k x 0x40, 32 slots: u8 id (0 = empty), u8 flag, 2 bytes, 4 x u8 parameters (+4, / 100),
  name (+8, a designer's label only: the id decides what it does), 4 x s8 (+0x18, / 100), more at +0x1C when the
  flag is set, u16 +0x3C / +0x3E (copied as the shortest / longest time in it, frames).
- **Weapon tables**: P + 0x800 + t x 0x500, four of them. Not situations: each weapon slot of the AC (unit +0x8B0
  + 0x80 i, unit +0xB30 slots) picks table t by its slot type (unit slot +6): 0 -> 0, 1 -> 1, 2 -> 2, 3 -> 3, 4 -> 1,
  5 -> 2, 6 -> 0 (`0x133748`), and `0x1386F0` builds that weapon's AI from the table's +0x400 header. Rows (0x20
  bytes): u8 behaviour slot, u8 weight, ..., u16 frames at +6, conditions at +8. Still being read.
- **General values**: P + 0x1C00.. (record +0x2D70): +0x1C04 / 100 = the chance (each 60 frames) of the random
  drift below; +0x1C05, +0x1C08, +0x1C00, +0x1C02 also read at set-up (`0x1337E8`); +0x1C10 bit 0 and +0x1C20..
  (`0x1335E8`).

## The AI state (0x3050 bytes at `0x1C81280` + 0x3050 n)

| Offset | What |
|---|---|
| +0x0 / +0x4 / +0x8 | pilot number, own AC unit, target AC unit (also gp-0x4C50 / gp-0x4C4C) |
| +0xC | the pad word it outputs this frame |
| +0x110 + 4k (k < 4) | four drifting values; every 60 frames, with chance +0x34, each moves by +0x134 + 4k x (2 x rand - 1) (`0x132C80`) |
| +0x121 | behaviour slots in use |
| +0x130 + 0x110 k | behaviour k's working copy (`0x137220`), handlers at +0xF0.. |
| +0x2330 + 0xC0 i | weapon slot i's AI |
| +0x27E4 / +0x27EC / +0x27F0 / +0x27F4 | current behaviour, frames in it, its shortest and longest time |
| +0x2810 | frames the current behaviour has been "stuck" |

## One frame (`0x132680`)

1. Sense (`0x1328B8`): distances and angles to the target, its height, the AC's energy share, the target's
   speed, and so on.
2. Every 60 frames, with chance +0x34: the drift (`0x132C80`).
3. **Pick a behaviour** (`0x132068`), below.
4. `0x132300`, `0x133160`, `0x132D68` (when flag bit 0 of +0x27E0 is clear), `0x1339B8`, `0x133088`, `0x134368`:
   still being read (weapons, aim, the behaviour's own action).
5. Button timers (`0x134B00`, `0x134C80`) turn the decisions into held / pulsed buttons in +0xC.

## Picking a behaviour (`0x132068`)

A utility choice, every frame. For each slot k:

    score = weight (+0xC)
          x the behaviour's own score (+0xF8 if it is the current one, else +0xF4)
          x its two condition tests (+0xE8 / +0xEC, with the parameters at +0xD8)
          x (current only) a staying bonus 1 + sqrt((longest - frames) / longest), 1 once past the longest (0x130B78)
          x (current only) a stuck penalty: if the validity test (+0x104) fails, frames stuck n counts up; from 31 the
            score is x clamp(1 - (n - 30) / 60, 0, 1) (0x130A80 with 60, 30); reset when it passes

The highest score wins. A change waits until the current behaviour has run its shortest time, except a change to
RETURN REGION (id 1, or 11), which happens at once. (The table's "may leave" check, +0xFC, is empty for ids 1-12.)
On a change: +0x27E4 = k, frames = 0, shortest = +0x3C, longest = +0x3E, and the
behaviour's 4 + 4 parameters are copied to state +0x24 / +0x110.

The validity tests: ids 1, 3, 6, 7, 8 and 12 need the AC to move at least 0.5 m a frame (`0x134CE8`); 2, 4 and 5 the
same along the ground (`0x134D60`).

## The behaviours (table `0x3C7868`, 0x18 bytes an id: init, score, score when current, may-leave, act, valid)

| id | Label in the records | Init | Score | Score (current) | Act | Valid |
|---|---|---|---|---|---|---|
| 1 | RETURN REGION | - | 0x134DC8 | 0x134DC8 | 0x1350F0 | moving |
| 2 | ROUND REAR (3 Ravens: ROUND DASH) | - | 0x135170 | 0x135170 | 0x1351F0 | moving on the ground |
| 3 | FLY REAR | - | 0x135350 | 0x135350 | 0x1353B8 | moving |
| 4 | BACK RANGE | - | 0x135558 | 0x135558 | 0x135590 | moving on the ground |
| 5 | ROUND HOPPING | - | 0x135680 | 0x135680 | 0x1356F8 | moving on the ground |
| 6 | BOOST CHARGE | 0x135838 | 0x1358F8 | 0x1358F8 | 0x1359D8 | moving |
| 7 | FINAL ATTACK | - | 0x1359E0 | 0x135A90 | 0x135B68 | moving |
| 8 | FLYING BLADE | - | 0x135C10 | 0x135C88 | 0x135CE0 | moving |
| 9 | OBOO ATTACK (overboost) | 0x1360C0 | 0x1362E0 | 0x136360 | 0x136428 | - |
| 10 | AIR STOP | 0x136660 | 0x136758 | 0x136800 | 0x1368A0 | - |
| 11-14 | not used by any arena Raven | | | | | |

## Moving (shared helpers)

- The pad word uses the PS2 bit order: 0x10 up, 0x20 right, 0x40 down, 0x80 left, 0x100 L2, 0x200 R2, 0x400 L1,
  0x800 R1, 0x1000 triangle, 0x2000 circle, 0x4000 cross, 0x8000 square (AC2's default layout; which game action
  each is follows the AC's button masks at unit +0x730, gen2-movement.md).
- `0x1317E8`, at the start of every act: aim up / down (0x100 / 0x200) toward the target's height, with a dead
  zone in steps (table at `0x4299C8`).
- `0x131060(point)`: if the point is more than sqrt(3) m away on the ground, turn and move toward it (`0x130D20`
  atan2, then `0x130F48`).
- `0x131BF0(behaviour, mode)`: how to get there. Nothing while the AC is charging (unit +0x10 flag 0x4) or +0xEA is
  set. Four ways, scored and the highest taken:

  | Way | Score | Then |
  |---|---|---|
  | 0 | drift 0 x behaviour +0x1C | `0x1310C8` |
  | 1 | drift 1 x behaviour +0x20 x E | `0x131100` (cross = booster while moving) |
  | 2 | drift 2 x behaviour +0x24 x E x H | `0x131290` |
  | 3 | drift 3 x behaviour +0x28 x E | `0x131338` |

  E = `0x130A18`(energy, a reserve, the capacity): the reserve is half the bar plus extra when the target is far
  (+0xCC beyond +0x2808), when the angle +0x108 is outside gp-0x7C18 / gp-0x7C14, when energy is low, when the
  AC kneels (unit +0x7A1 > 5) and when the slot's energy weapon needs it (twice its cost); capped at the bar.
  H = `0x130A18`(-height difference +0xE4, ...). Way 3 is off (behaviour +0x28 treated as 0) when the AI is
  already pressing 0x40, when unit +0x14 is set or the AC is inside the stage's area test (`0x130BF8`, -50).
  Way 2's weight is 0 in some leg states (unit +0x7A0 not 0 / 3). So the four drift values (state +0x110..)
  are the pilot's leanings toward four ways of moving, nudged at random every 60 frames, and each behaviour's
  +0x1C..+0x28 (s8 / 100) weights them.
- History: the state keeps the target's last 64 positions and yaws (+0x2820, 0x20 each; +0x3020 = the newest,
  +0x3024 = the write pointer), used to aim around where the target was.

## What each behaviour does

Shape helpers used by the scores (x = value, a = middle, b = half width):
`0x130A18` rise(x, a, b) = 0 below a - b, 1 above a + b, a straight line between; `0x130A80` fall(x, a, b) =
1 - rise; `0x130AF0` peak(x, a, b) = 1 - |x - a| / b, 0 further than b. Parameter bytes +0x1C.. of a behaviour
(raw in the Raven record) get defaults from its init when byte +1 is 0; degrees are turned to radians, percents to
fractions.

Sensing fields used below (`0x1328B8`): +0xD0 = energy left as a fraction of the bar (0 while charging, unit
+0x10 bit 2, or while unit +0xEA > 0); +0x280C = 1 when the line between the two ACs (at 3/4 of their height) is
clear (`0x14F1B0`); +0x2804 / +0x2808 = the range (slot +0x20) of the own / the target's selected weapon (8 when
the target has none); +0x303A = frames the target has stood still (speed under 0.1, cap 30000); +0x100 and +0x10C =
angles between the AC's facing and the target (the sign picks the side); +0xE4 = height gap to the target.


- **RETURN REGION (1)**: score = how far outside the stage's play area the AC is (area corners from the stage
  block at gp-0x4D0C +0x170..+0x1A0; `0x134DCC`). Act: head for the middle of the area, booster mode 1.
- **ROUND REAR (2)**: +0x108 is a signed angle from the sensing step (probably where the AC stands against the
  target's facing; to confirm). Score = the larger of drift values 0 and 1, times 1 - |angle| / a constant (one
  constant for each sign, gp-0x7BCC / gp-0x7BC8). Act: circle round the target at the distance in +0xC8: the goal is
  the target's newest recorded position plus that distance along (its recorded yaw + side x a constant angle,
  gp-0x7BC4). The side is chosen from the angle's sign every 120 frames, and flipped instead when the AC has been
  stuck for more than (+0x26CE) + 10 frames.
- **FLY REAR (3)**: score = drift 2 x (1 - |angle +0x108| / a constant, gp-0x7BC0 / gp-0x7BBC). Act: the goal is
  the target's newest position plus +0xC8 along its recorded yaw (straight behind it at the preferred distance);
  when nearer than +0x2808 and both +0x108 and +0x10C are inside small limits (gp-0x7BB8.. / gp-0x7BB0..), it
  also strafes (L1 or R1 by the sign of +0x108, replacing any strafe already held). Then the move, with the
  behaviour's way-2 (jump) weight x the triangle 0x130A80(+0x108, gp-0x7BA8, gp-0x7BA4) for this frame only.
- **BACK RANGE (4)**: score = 0.75 x 0x130A80(ground distance +0xD4, +0xC8, +0xC8 x gp-0x7BA0): highest at the
  preferred distance. Act: when nearer than +0xCC... sets state flag +0x27E0 bit 0 (skips `0x132D68` this frame);
  once a second (rand % 60 == 0) it presses back (0x40) if nearer than +0xC8, else strafes by the angle's sign; the
  other frames it keeps the AI's previous-frame movement keys (+0x10 & 0xC50). Moves with mode 1.
- **ROUND HOPPING (5)**: score 0 unless the legs' state (unit +0x7A0) is 0 or 3; 0.5, or 1 when energy is under a
  quarter and the height difference (unit +0x54 - +0xAC) is above -10. Act: forward (0x10) when further than
  +0xC8 + 1, back (0x40) when nearer than +0xC8 - 1, always strafing (R1 if +0x108 < 0, else L1); the booster
  (cross) is pressed whenever the AC is not in state 8 (air), and in a ground boost (state 5) it starts a 20-frame
  hold: so it hops from boost to boost. (The behaviour's +0x100 sign picks the first side.)
- **BOOST CHARGE (6)**, init defaults 45 deg, 45 deg, 60 %, 30 %: score = fall(energy +0xD0, 0.60, 0.30), so 1
  under 30 % energy and 0 over 90 %; but 0 when the AC is in the target's sights: the line is clear, both angles
  +0x10C and +0x108 are inside the two limits, and the AC is within the target's weapon range (+0x2808). Act: only
  aims (`0x1317E8`); with no move keys the booster rests and the bar refills. So it is "back off and recharge".
- **FINAL ATTACK (7)**: score = rise(energy, 0.5, 0.3), times, unless the target is charging (out of energy) or
  the behaviour's +0xE4 flag is set, fall(own selected weapon's ammo slot +0x18, 10 % of +0x1A, 10 % of +0x1A):
  so it goes all in when the target is out of energy or the AI's own gun is nearly empty. While it runs, the
  score uses rise(energy, 0.5, 0.4) x fall(target's height above ground, 10, 40) instead. Act: sets +0x27E0 bit 0,
  aims, heads straight for the target (`0x131060`); inside the target's weapon range it strafes by the sign of
  +0x108; then the 4-way locomotion choice.
- **FLYING BLADE (8)**: score = rise(target's height off the ground, 10, 10) x rise(energy, 0.4, 0.2) x
  fall(ground distance +0xD4, 150, 60): an airborne target within about 150. While running the distance limit
  grows to 210. Act: sets +0x27E0 bit 1 and aims; forward while the target is within 135 deg of the nose
  (strafing toward it when more than 10 deg off and within 90 deg), back otherwise; strafes inside the
  target's weapon range; jumps or boosts up (`0x131290`) while the jump arc (vertical speed +0x94, gravity
  +0xBA0) would not reach 10 above the target and energy is above twice unit +0xB64 and half unit +0xB44, or,
  on the ground, when nearer than 100, the target is higher and energy allows; presses circle (fire, the blade)
  when energy is above +0xB64, nearer than 50, the height gap is under 5 and the target is within 20 deg.
- **OBOO ATTACK (9)**, overboost charge, init defaults 5 deg, 20 deg, 60 deg, 60 %, 20 %, distance 200: score 0
  when the target is nearer than 200 on the ground or the line is blocked; else rise(energy, 0.6, 0.2) x
  fall(angle +0x100, 5 deg, 20 deg) (facing the target). Once running it keeps a score of 999 until energy drops
  to 40 % (0.6 - 0.2), the target leaves 60 deg of the nose, or 120 frames pass without the AC in overboost
  (unit state +0xC = 16). Act: sets +0x27E0 bit 1, holds forward, strafes by the angle's sign when +0x108 is
  over 3 deg, aims, then steps: 0 = press the overboost button (pad bit 0x4) until in overboost; 1 = when the
  overboost start-up is done, drop the strafe; 2 = press circle (fire) when nearer than 20 and the angle test
  at 0x433AC0 passes (that constant reads as 859 as a double, so probably always); 3 = press 0x4 again to stop
  the overboost.
- **AIR STOP (10)**, hover, init defaults 70 %, 20 %, 30 %, 10 %, distance 150, width 10, height 50: score 0
  unless the height gap +0xE4 is at most 50 and there is room above (+0xE4 + unit +0xDA8 at least the AC's
  height + 55); else rise(energy, 0.7, 0.2) x peak(ground distance, 150, 10). Once running: 999 for up to 120
  frames until the AC is up (step 2), then rise(energy, 0.3, 0.1) x the same peak; after 120 frames it ends
  unless unit +0xE bit 0 (airborne, by its use) is set. Act: aims; step 0 holds the booster (`0x131178`, cross)
  to take off, step 1 once the unit is in state 7; in step 2 it keeps boosting up only while the jump arc would
  stay under 50 above the target (`0x1311D8`), so it hangs about 50 over the target and fires from there.
- Ids 11-14 are not used by any arena Raven.

## Still to read

The weapon tables and how weapons are chosen and fired; the rest of the sensing fields;
the button timers. Then a C port (`src/gen2/acr_gen2_ai.c`) that gives the AC2 body its buttons directly, checked
against this code run in a MIPS emulator as the movement port was (`tools/gen2/emu_move.py`).
