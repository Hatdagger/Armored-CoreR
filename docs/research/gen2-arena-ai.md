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
4. `0x132300` (weapon), `0x133160` (the behaviour's action), `0x132D68` (missile dodge, when bit 1 of +0x27E0 is
   clear), `0x1339B8` (special move), `0x133088` (fire), `0x134368` (extension).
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
- `0x131060(point)`: if the point is more than sqrt(3) m away on the ground, move toward it (`0x130D20` = atan2(dx,
  dz), then `0x130F48`).
- `0x130F48(heading)`: moves toward a heading **without turning**: the difference from the AC's yaw (+0x64) picks one
  of 8 sectors of 45 deg: forward (0x10), forward + R1 strafe (0x810), R1 (0x800), back + R1 (0x840), back (0x40),
  back + L1 (0x440), L1 (0x400), forward + L1 (0x410) (L1 for negative angles). Turning is separate: `0x131370`
  turns toward the target's predicted bearing (right 0x20 / left 0x80) outside a dead zone, on a timer.
- The four ways (below): way 0 `0x1310C8` walks (and presses R3 to end an overboost); way 1 `0x131100` on the ground
  presses cross with any move key held (a ground boost) unless in the air (state 8); way 2 `0x131290` always
  presses cross; on the ground in a ground boost (state 5) it lets cross go for a frame after holding it, and in
  any other ground state it drops the move keys (a straight jump); way 3 `0x131338` presses R3 (overboost) when not
  already in it. Ways 0-2 also end an overboost.
- Conditions (`0x136FC8`, per weapon-table row): row bytes +8 and +0xC switch on two tests from `0x3C79A0`:
  test 0 (`0x136F60`) on the picked weapon's ammo share (slot +0x18 / +0x1A), test 1 (`0x136FA0`) on the AC's AP
  share (unit +0x4 / +0x800). Each is rise(share, byte 2 / 100, byte 3 / 100), or fall when byte 1 is non-zero.
  The row also gives the behaviour's weight (row +1 / 100, also its starting cap), floor (+2), +3, and its
  shortest / longest frames (u16 +4 / +6). A RETURN REGION row is forced to weight 100.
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
  preferred distance. Act: when nearer than +0xCC... sets state flag +0x27E0 bit 0 (no kneeling cannon shot this frame);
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
  on the ground, when nearer than 100, the target is higher and energy allows; presses circle (the blade button)
  when energy is above +0xB64, nearer than 50, the height gap is under 5 and the target is within 20 deg.
- **OBOO ATTACK (9)**, overboost charge, init defaults 5 deg, 20 deg, 60 deg, 60 %, 20 %, distance 200: score 0
  when the target is nearer than 200 on the ground or the line is blocked; else rise(energy, 0.6, 0.2) x
  fall(angle +0x100, 5 deg, 20 deg) (facing the target). Once running it keeps a score of 999 until energy drops
  to 40 % (0.6 - 0.2), the target leaves 60 deg of the nose, or 120 frames pass without the AC in overboost
  (unit state +0xC = 16). Act: sets +0x27E0 bit 1, holds forward, strafes by the angle's sign when +0x108 is
  under 3 deg, aims, then steps: 0 = press the overboost button (R3, pad bit 0x4) until in overboost; 1 = when the
  overboost start-up is done, drop the strafe; 2 = press circle (blade) when nearer than 20 and the angle test
  at 0x433AC0 passes (that constant reads as 859 as a double, so probably always); 3 = press R3 again to stop
  the overboost.
- **AIR STOP (10)**, hover, init defaults 70 %, 20 %, 30 %, 10 %, distance 150, width 10, height 50: score 0
  unless the height gap +0xE4 is at most 50 and there is room above (+0xE4 + unit +0xDA8 at least the AC's
  height + 55); else rise(energy, 0.7, 0.2) x peak(ground distance, 150, 10). Once running: 999 for up to 120
  frames until the AC is up (step 2), then rise(energy, 0.3, 0.1) x the same peak; after 120 frames it ends
  unless unit +0xE bit 0 (airborne, by its use) is set. Act: aims; step 0 holds the booster (`0x131178`, cross)
  to take off, step 1 once the unit is in state 7; in step 2 it keeps boosting up only while the jump arc would
  stay under 50 above the target (`0x1311D8`), so it hangs about 50 over the target and shoots down from there.
- Ids 11-14 are not used by any arena Raven.

## Weapons: which one, and when to fire

Each weapon slot i has a block W = state +0x2330 + 0xC0 x i, built by `0x1386F0` from that weapon's table
(P + 0x800 + t x 0x500, t from the slot type as above). The table is 32 rows of 0x20 (behaviour rows) and a
header at +0x400:

| Header | Meaning |
|---|---|
| +0x400 | firing style 0-8; 0 = pick from the weapon (`0x138950`, below) |
| +0x401 | base score / 100 (W+0x0, W+0x4) |
| +0x402 / +0x403 | score floor / ceiling, / 100 (W+0x8 / W+0xC; ceiling raised to the floor) |
| +0x404 / +0x406 | shortest / longest frames to keep this weapon (W+0x20 / W+0x22) |
| +0x408 | fire chance a frame when locked, / 100 (W+0x10) |
| +0x40E | fire chance a frame when not locked, / 100 (W+0x14) |
| +0x409 | s8 / 100: how much a hit raises the score (W+0x18) |
| +0x40A | preferred distance (W+0x1C; 0 = 3/4 of the weapon's range, capped at 0.9 x range); copied to +0xC8 |
| +0x40C / +0x40D | aim cones for unlocked shots in degrees (0 = 30) |
| +0x40F / +0x410 / +0x411 / +0x412 | lock gate: frames locked before firing / frames after which it always fires / target-still frames / distance |

When a chance is under 1 and the weapon has a reload (slot +0xB, frames between shots), it is turned into
2 x chance / reload: a chance a frame spread over the reload.

**Style from the weapon (`0x138950`)**: inside parts (slot type 3) go by weapon row (the slot's +0 as a word): 0x74-0x75 -> 4, 0x76 -> 5,
0x77 -> 6, 0x78-0x79 -> 7, others -> 8; everything else by the slot's class byte +4: 1 -> 2, 2 -> 3, else 1.
Each style's init (table 0x3C79A8) sets a fire function (W+0xB8) and a score function (W+0xBC):

| Style | Fire | Score | What it does |
|---|---|---|---|
| 0 | - | - | never chosen to fire |
| 1 gun | 0x137460 | 0x137710 | out of range or line blocked: no. Locked (own +0x130 and +0x13E bit 1) and the lock gate (`0x1373E8`) passes: fire with chance W+0x10. Not locked: a cone of +0x40C / +0x40D degrees that narrows to 0 at full range ((range - distance) / range); inside it, and square not held last frame, fire with chance W+0x14 (weapon 0x4B also x fall(target +0xC8C, 120, 120)) |
| 2 missiles | 0x137790 | 0x1379E0 | counts missile locks (unit +0xFA); fires when the lock count stops growing or reaches the slot's +0x18, chance W+0x10 x (0.25 + scaled locks / max locks), only at a target with unit +0x7A0 bit 24; ids 0x44 and 0x53 (vertical missiles) need 200 of headroom (+0xDA8) instead of a clear line. Score 0 while a missile of its own or the target's is in flight (+0xC8C / +0xC94); id 0x47 fall(distance, range, range), others rise(distance, 100, 50) |
| 3 kneel cannon | 0x137A90 (0x137D68 when unit +0x7A2 bit 1 is set) | 0x137D48 (0x137FE0) | standing: inside the stage area, in range, clear line, target within 45 deg on both angles: press fire (square), which kneels. Kneeling (state 14): if still in sights, let go of every move key and fire as a gun; else, with chance 0.8, let go of the keys anyway |
| 4 | 0x1380E8 | 0x1381B0 | fire with chance W+0x10 once 300 frames have passed since the last shot or the AC has moved away from where it fired; score rise(+0x108, 10 deg, 5 deg) x gun score |
| 5, 6 | 0x138210, 0x1382C8 | gun score | fire with chance W+0x10 every frame |
| 7 | 0x138380 | gun score | rear weapon: only while not moving forward, target over 100 deg off the nose, nearer than +0x412, height gap -5..200; then the lock gate rules on a frame counter |
| 8 | 0x1385A8 | gun score | dropped weapon: target within 30, height gap -0.1..3, over 100 deg off the nose: fire with chance W+0x10 |

The gun score (`0x137368`) = 0.25 + 0.5 x fall(distance, 3/4 range, 50) combined (a + b - ab) with
peak(distance, 3/4 range, 100): best at 3/4 of the weapon's range. All shots press square (0x8000).

**Choosing (`0x132300`, every frame)**: a weapon is usable when it has ammo (slot +0x18), is not type 5, and,
for energy weapons, the AC is not charging. Its score = W+0x0, halved for an energy weapon when energy is under
unit +0xB44, x rise(ammo, 1/4 of max, 1/4 of max), for the weapon in hand x the staying bonus (`0x130B78` with
frames held +0x27F8 and longest +0x2800) and x (missile locks / 2) when there are 2 or more, x its style
score, clamped to the floor and ceiling. The best wins, but the weapon in hand stays until its shortest time
(+0x27FC) has passed. A new pick sets +0x120 and rebuilds the behaviour list from that weapon's 32 rows
(`0x1325A8`: each row with byte 3 set copies behaviour slot byte 0 through `0x136FC8`, so **the behaviours on
offer depend on the weapon in hand**) and sets the preferred distance +0xC8 = W+0x1C. Until the AC's selected
weapon (unit +0x1C / +0x1D) is the pick, it pulses triangle (0x1000, weapon change).

**Firing (`0x133088`, every frame)**: only with the picked weapon in hand; an energy weapon needs twice its cost
in the bar; W+0x24 counts frames of lock on a lock weapon (slot +0xC); then the style's fire function.

**Learning (`0x1331D0`)**: on every hit, the running behaviour's weight (+0xC) moves by damage / 2 / AP: down
(floor +0x14) when the AI was hit, up (cap +0x10 x 0.1 more) when it hit, and the weapon's base score rises by
damage / target AP x W+0x18 within its floor and ceiling. So during a fight an AC2 Raven leans toward what has
worked.

`0x133330` keeps the nearest incoming projectile in +0x3030 (used by the AI's evasion, still to read).

## Dodging, blade and shield moves, extensions

AC2's default pad, which the AI's pad word uses: D-pad up/down forward/back, left/right turn, L1/R1 strafe, L2/R2
look, circle blade (or shield), cross boost, triangle change weapon, square fire, L3 extension, R3 overboost.

- **Missile dodge (`0x132D68`)**, skipped while +0x27E0 bit 1 is set (FLYING BLADE, OBOO ATTACK): the sensing step
  finds the nearest incoming projectile within radius +0x38 (`0x1239C0`, kept in +0x3028). For each new one the
  AI reacts with chance +0x3C (pilot data); it reacts only when the projectile is heading at it (both angle
  differences under 20 deg). It then picks a heading 90 deg off the bearing (side by the sign); step 1 looks
  along it (a ray, `0x130E00`) and gives up when something is within 15; step 2 moves that way (`0x130F48`) with the booster held while energy is over 10 %.
- **Special move (`0x1339B8`, block +0x2630)**, set up by `0x134290(state, left-arm part, P)`: the type is the
  left-arm part's byte +0x80 (record w7 low byte: ELS-2772, ELS-3443, ZLS-T/100, LS-MOONLIGHT 0; ZLS-400/SL 1; the
  four shields 2); with no left-arm part (or a byte of 3 and up), 0 for blade arms (arms +0x88 = w11 low byte 2,
  ZAW-2/SAMURAI) and 3 (none) otherwise. Inits (table `0x3C3840`): 0 and 1 `0x133D00`, 2 `0x134208`. Each frame
  the plan runs (none for type 3); `0x133A30` sets a plan (+0x80) with step (+2) and its frame count (+4), which
  the frame routine counts up while neither changes.
  - **Blade** (`0x133A40`, numbers from P + 0x1C40, defaults when byte 0 is 0): two windows (`0x133BD8`: the line
    clear, |height gap +0xE4| under h, ground distance in d0..d1, |+0x100| under a):
    1. With the arm kind (+0xB32, `0x146FB8`: the left part's kind, or 0 for blade arms, 3 none) 0: target in
       (h 5, 0..50 m, 25 deg) for more than n frames (0) and the energy share at least 10 %: press forward +
       circle (0x2010, a lunge) unless the circle timer is busy, and start counting again.
    2. Only with build bit 26 on the ground, or arm kind 1: in a ground swing (state 11) press cross; else target
       in (h 3, 40..300 m, 25 deg) for more than n frames (0) and the energy share over +0x28 (never set, so 0):
       press cross + circle (0x6000, the jump slash).
    The init writes +0x14 twice (r[1] then r[0x11]), so the second window's energy floor stays 0.
  - **Shield** (`0x133E70`, arm kind 2): threat = (a shot coming in (`0x1340D0`) + a bladed target near and facing
    (`0x134110`: fall(ground distance, 12, 3) x (1 - |+0x108| / pi), only when the target's arm kind is 0)) x 0.5.
    Both use `0x133F78`, a cover test (pitch and bearing from the AC's middle within 20 + shield cover +0x87C /
    +0x880; 20 is in radians, so it always passes). Shield down: raise (circle) when the energy share is over up
    (40 %) and the threat at least 0.0001. Shield up (+0x19 = 1): lower when the energy share is at most down
    (20 %), or once it has been up hold (30) frames and the threat is under 0.1.
- **Extension (`0x134368`, block +0x26C0)**, set up by `0x1347B0(state, extension part)`: plan by the part's byte
  +0x80 (w7 low byte), table `0x3C3850`:

  | Kind | Parts | Plan |
  |---|---|---|
  | 0 | BEX-BB210 | `0x1343F8`: the target in a blade swing (state 11 or 13), both angles (+0x100, +0x108) under 60 deg, more than 50 m free behind (`0x130E00` at yaw + 180) and the point 50 m behind at least 50 inside the area: press L3 (the back booster) |
  | 1 | BEX-BD150 | `0x134588`: nothing |
  | 2 | BEX-BRM-04, BEX-BRM-02 | `0x134590`: once, from frame 61, press L3 if it is off (+0x1860) |
  | 3, 4 | EEX-AM45, ZEX-RS/HOUND, BEX-BAMS-287, ZEX-AL/REX | `0x134738`: against a target with EWM-FIN-B00 (row 0x47) `0x1345E0`, else as kind 2 (`0x1346E8`) |

  `0x1345E0` keeps the extension on exactly while `0x134630` says so: on unless the target has FIN-B00 ammo and
  other missile ammo, the AC's own extension ammo (+0xAC8) is under twice the FIN ammo, and the target does not
  hold the FIN-B00. Since 2026-12-17 ACR has AC2's extensions (gen2-extensions.md) and the AI's L3 presses work them.
- **Build bits** (+0x7A0 as a word, `0x145F30` at the AC set-up): by leg kind from table `0x3C8E48` (two legs bit
  16; four legs 16, 17; caterpillar 17, 18, 22; hover 22, 25); 17 and 18 for pilot kind 4 and up; 19 blade arms;
  20 / 21 a part's +0x8D bits; 24 a global option (gp-0x4110 bit 0x800, not known); 26 pilot kind 2 and up. Bit 17
  picks the standing cannon (below); bit 24 lets the missile style fire on full locks; bit 26 the jump slash.

## Missiles and back cannons in full

- **Missiles (`0x137790`)**: the counters W+0x30.. are the most locks seen, the locks held when the lock was lost,
  how many to wait for (starts at the weapon's most locks) and the locks now. Locked: locks now = unit +0xFA.
  Lost: wait for max(1, held - 1) (or 1). Vertical missiles (rows 0x44, 0x53) need 200 m of headroom, others a clear
  line (else the routine returns non-zero, which restarts the lock count). Then: while the sight is still
  gathering locks (unit +0xFC) and fewer than wanted are held, fire only when the locks are full (+0x13A = 1) or
  equal the missiles left, with chance x (0.5 + 0.5 x locks / most), at a target with build bit 24; otherwise fire
  with the plain chance and wait for one more next time, up to the most seen. ACR feeds +0xFC as "a missile is
  selected, the cursor is on a target and the locks aren't full" and +0x13A as "the locks are full" (their game
  writers were not found; a reading of how they are used).
- **Back cannons (style 3)**: the init (`0x138000`) picks `0x137D68` when build bit 17 is set (four legs,
  caterpillar, pilot kind 4+): fire as a gun (`0x137DB8`: locked and the lock gate passes, chance W+0x10; else
  the free cone, W+0x14) whenever the line is clear and the target in range. Otherwise `0x137A90`: standing, with
  the flags bit 0 clear, inside the area by 10 m, in range, the line clear and both angles under 45 deg, press fire
  (which kneels); kneeling (state 14), in the sights: let go of forward, back, the strafes and cross (~0x4C50) and
  fire as a gun; else (inside the area) let go of them with chance 0.8. ACR's AC2 body doesn't kneel yet.

## Angles

An AC at yaw a faces (-sin a, -cos a); `0x130D20`(x, z) is the yaw that faces (x, z), atan2(-x, -z) with
its own edge cases (z = 0: -90 deg for x > 0, else +90 deg; +180 deg rather than -180). +0x100 = bearing - yaw
is 0 when facing the target; +0x108 = (bearing + 180 deg) - the target's yaw is 0 when the target faces the AI.
Turning right (pad 0x20) raises the yaw.

## Slot types

Weapon slot +6: 0 arm weapon, 1 / 2 back (right / left: a guess), 3 inside part, 4 / 5 back variants (by the
part's byte +0x80; 5 is never used to fire), 6 weapon arms. Tables: 0 -> t0, 1 / 4 -> t1, 2 / 5 -> t2,
3 -> t3, 6 -> t0. Styles 4-8 are inside parts, which ACR does not import, so they never come up in ACR.

## The port (`src/gen2/acr_gen2_ai.c`)

The whole frame above in C: sensing, the drift, the behaviour pick and the ten behaviours, the weapon pick and
firing styles 1-8, the missile dodge, hit learning and the button timers. In: the AI's own AC, the target and
the stage's area (`acr_gen2_ai_world`, AC2 units); out: the pad word in AC2's default layout.
`acr_gen2_ai_link.c` runs it for a Gen 2 body in the Gen 1 battle once per AC2 frame (60 a second) and turns the
pad into the Gen 1 controls; the Raven's 0x2000 bytes come from `ac2-ai.bin`, which acr-import writes beside
`raven.toml`.

Checked against the game: `tools/gen2/emu_ai.py` runs the game's own routines in unicorn and the port's through
`emu_ai_harness.c` on the same random cases (12,000): the score shapes, the stay bonus, the heading, the 8-way
move, the gun score, all behaviour scores (both forms), the three behaviour inits, a weapon's set-up, the button
timers, turning (`0x131370` with its predictor `0x1315F0`) and the view tilt (`0x1317E8`). All match. Notes:

- The PS2 FPU has no NaN: x / 0 is the largest float. The shapes with a zero width (a row test like "ammo
  exactly full") then give a huge score; the port does the same (`ps2_div`). unicorn uses IEEE, so this case is
  not in the emulated check.
- The R5900's `sqrt.s` and three-operand `mult` / `mult1` are re-encoded for unicorn; `memset` (`0x29E048`) uses
  128-bit stores, so the timer set-up is filled by hand in the check.
- The button timers' read end moves on whenever its count runs out, even past the write end (`0x134C80`), and
  the busy test checks the write end first, then from the read end on (`0x131560`).
- The turn press checks where holding the turn would leave the AC against the target's bearing (+0xF4), not the
  heading asked for, with the signed turn speed (0 when standing on the ground).

Since 2026-12-17 the special moves, the extensions, the missiles in full and both cannon styles are ported too,
and checked the same way (18,500 cases in all; the VU0 vector subtract `0x276940`, `memset` and the stage ray
`0x130E00` are replaced by plain stand-ins in the check). The AI's circle presses swing the blade or raise and
lower the shield through the AC2 body's own rules; L3 (extensions) is dropped until ACR has AC2 extensions.
Stand-ins in the battle: the AC's height (Gen 1's 10 m), room above it (100 m), no inside parts, back R / L
by the launcher side.

## Still to read

Who writes unit +0xFC and +0x13A (the missile lock state), what sets the global option behind build bit 24, and
the AC spec byte that becomes the pilot kind (+0x71) for arena Ravens (taken as 0, as for the player).
