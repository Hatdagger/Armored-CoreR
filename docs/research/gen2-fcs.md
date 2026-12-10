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

## Unsure

- Whether AC2's box is the angle either side (taken so) or the full width.
- The 0.64 box factor: which pilots have the flag (player or AI). Not applied.
- Guns keep Gen 1's lock build-up (from the Gen 1 FCS the opponent's build copies); AC2's gun lock time
  (class time, the row percentage is 0 on guns) isn't used yet.
- Sight speed (record w8 high byte) isn't used: the missile cursor keeps the Gen 1 FCS value's speed.
