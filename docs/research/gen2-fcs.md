# Gen 2: the FCS (lock range, sight box, lock time)

Armored Core 2 (USA), SLUS-200.14 and AC2DATA.BIN. Gen 2 project, shared engine work ("lock-on range").

## On the disc

**FCS record** (F block, the JOIN package's name/stats record `r`):

- `r + 0x90 + k x 16`, k = 0..3: one lock class each.
  - `+0` f32: lock range in metres (AC2 units; 1 m = 20.875 Gen 1 world units).
  - `+4` i16 x 4, degrees: outer box pitch, outer box yaw, inner box pitch, inner box yaw. LODD-BLAZER's
    16 / 27 (wide and short) is why the first word is taken as the pitch.
  - `+12` i16: lock time, frames (60 a second).
- Record word 8 (`r + 114 + 16`): low byte = most locks, high byte = how fast the sight moves.
- The shop's "sight range" is the average of the four class ranges, and "lock speed" the average of the four times
  (checked against the shop screen).

DOX-105: class 0 (380, 17, 17, 15, 15, 66), 1 (275, 21, 21, 17, 17, 36), 2 (405, 8, 8, 6, 6, 22),
3 (380, 15, 15, 11, 11, 36), 5 locks. VERTEX-124/EE reaches 780 / 630 / 810 / 660 m, DOX-ELENA 1150 / 1100 /
1250 / 1000 m.

**Weapon row** (file 10, `0x280b0 + row x 0x80`, row = shop record word 9):

- byte `+8`: lock class. Missiles 0; rifles, hand guns 1; rockets and most cannons 2; machine guns, sniper
  rifles, energy weapons, bazookas and the rest 3 (some exceptions: EWG-RF-M35 is 3, EWG-MGSAW 1).
- byte `+0xA`: most locks. 0 = never locks (every rocket, the flamethrower, the pursuit missile).
- byte `+0xB`: lock time as a percentage of the class time (missiles; 0 on guns).

**Code.** Lock range = the smaller of the class range and the weapon's ballistics range (`+0x28`) (`0x147670`).
The boxes are degrees x pi / 180 x a global factor (0.64 when the pilot flag at `s3 + 0x60` is set, else 1)
x 1.2 with SP-VIECH (option bit 15). Option bit 10 = lock time x 0.75.

## In Armored-CoreR

acr-import writes the four classes and the most locks into each Gen 2 AC's `build.toml` (`fcs_class_0..3`,
`fcs_max_locks`), and the row's three bytes into each Gen 2 weapon part's `[gen2]` section (`gen2_lock_class`,
`gen2_max_locks`, `gen2_lock_time`). `src/gen2/acr_gen2_fcs.c` puts them on the Gen 2 opponent's weapons
(`main.c` `gen2_fit_fcs`):

- lock range = min(class range x 20.875, the weapon's own range);
- boxes: degrees x 4096 / 360, used as the angle either side of the facing (as Gen 1's boxes);
- missiles: ticks on target per lock = class time x the weapon's percentage, frames to Gen 1 steps
  (x 22.003 / 60); most locks = min(the weapon's, the FCS's);
- a weapon with 0 locks gets no box (it fires straight, as Gen 1's rockets).

Gen 1 ACs and Gen 1 weapons are not touched.

### Sight, precision and AC2's own lock rules (2026-12-10)

From SLUS_200.14 (USA). The weapon slot's lock record (slot +0x34, built by `0x147670`):

| Offset | What |
|---|---|
| +0 | row byte 0 (lock type, %5 picks the routine from the table at `0x3C9D80`: 0, 2, 4 single-target gun `0x157FB8`; 1 missile multi-lock `0x158638`; 3 none) |
| +4 | lock range |
| +8 / +0xC | outer box; +0x10 / +0x14 inner box (degrees x pi / 180 x factor x option) |
| +0x18 | FCS record byte 0x83 (w8 high byte, **sight**) x option f6 (gp-0x40e8: 0.75 with option bit 10) |
| +0x1A | min(row locks, FCS locks) |
| +0x1C | class time x row byte 0xB / 100 x f6 (0 on guns: row byte 0xB is 0) |

Slot +0x16 = min(ballistics[row byte 1] +0x22 (u16: 1-8; rifles 3, machine guns 2-4), FCS w9 (**precision**, 4-8)).

**Guns** (`0x157FB8`): the target is found by range and the outer box. In the inner box a counter (+0xC) goes up
every frame (to 0x4000) and the lock flag 0x8 is set **at once** (sound 0x1D): AC2's guns have no lock time. The
lead is refined min(counter / sight, slot +0x16) times, each `t = distance / bullet speed; aim = target + velocity x t`
(0 times: straight at the target). Outside the inner box the counter is reset. So the sight byte is frames per lead
refinement for guns: a bigger byte, a slower lead.

**Missiles** (`0x158638`, cursor step `0x156618`): the cursor turns toward the target by sight x 0.2 (gp-0x7614) / 256
radians a frame on both axes. While it is within 0.1 radian of the target on both, the target's counter (+0xA) goes
up; past +0x1C it is a lock. Jamming (AC +0xC92, `0x139BA8`) scales +0x18 by 1 + c92 / 7ac.

| FCS | sight | precision | locks |
|---|---|---|---|
| DOX-105 | 65 | 8 | 5 |
| DOX-125 | 52 | 8 | 2 |
| DOX-PG2 | 50 | 6 | 12 |
| LODD-8 | 30 | 6 | 2 |
| DOX-ALM | 50 | 4 | 4 |
| VERTEX-750/W | 62 | 6 | 6 |
| LODD-BLAZER | 30 | 8 | 12 |
| VERTEX-124/EE | 60 | 4 | 8 |
| LODD-QHT | 45 | 5 | 12 |
| DOX-ELENA | 42 | 8 | 2 |

**The 0.64 box factor is Hard difficulty.** It is the pilot record's +0x60 flag (table at `0x3B8C80`, 0x290 per AC),
toggled in the menu "Select game difficulty and controller vibration settings" (`0x242104`, item 0) and kept across a
new game (`0x102450`). With it set the spec builder (`0x1452A0`) puts 0.64 in gp-0x410c (boxes x 0.64), the player
takes damage x 2.0 (p1_damagerate) instead of x 1.71, and `0x171154` skips the rank / hit-rate evaluation. Only record
0 (the human) can have it: AI opponents always use factor 1, so nothing changes for them in ACR.

In ACR (2026-12-10): acr-import writes `fcs_sight` / `fcs_precision` into build.toml and `gen2_lead_max` (ballistics
+0x22) into each Gen 2 weapon part's `[gen2]`. `acr_gen2_fcs_apply` gives the opponent's weapons `gen2_sight`,
`gen2_lead_max` (the smaller of the two) and `gen2_cursor` (sight x 0.2 / 256 rad a frame in 4096-a-turn units a
Gen 1 step: sight x 1.389). The battle then runs, for those weapons only: guns lock the first step in the inner
box and refine the lead every `sight` frames (steps x 2.727); missiles move the cursor at `gen2_cursor` and count
lock steps within 65 units (0.1 radian) of the target. Weapons from an import before this (no `fcs_sight`) keep
Gen 1's rules.

## Unsure

- Whether AC2's box is the angle either side (taken so) or the full width.
- AC2's jamming slowdown of the sight (1 + c92 / 7ac) isn't used: ACR's jam (WR-RS7) wipes locks as Gen 1's does.
