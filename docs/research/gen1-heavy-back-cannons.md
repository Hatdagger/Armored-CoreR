<!-- Copied from Hatdagger/ACG1PLUS, branch mapping/heavy-back-cannons, 2026-11-28. -->

# Mapping — WC-GN230 and WC-IR24, the heavy back cannons (2026-11-28)

Focus lane for Armored-CoreR ("ACR") balance. **Static read** of the owner's Project Phantasma USA disc
(SLUS-00670): menu module FDAT 201 (part tables), VS engine FDAT 204 (base `0x800490D0`, file offset =
address − base), EXE `SLUS_006.70` (loads at `0x80011000`). Nothing was run. `code` = read from instructions,
`data` = read from the disc tables, `?` = a guess or needs a live check. Builds on `weapon-map.md` (MoA),
`mapping-weapon-effects.md` / repo `weapon-effects.md` (PP, PR #41), `parts-tables.md`, `stat-block.md`,
`battle-system.md`. A **step** = one game tick (22 a second per `weapon-map.md`).

## In plain words

- Both are **one shell per pull that explodes**. Neither is a beam or a spread: the damage is the explosion.
- The shell flies **straight along the barrel** (no arc, no homing). The lock only decides **when it blows
  up**: its fuse is set to the time it takes to reach where the target will be. So you aim with your body,
  the lock times the burst, and the big blast covers the miss.
- **The blast does the full attack** (3,520 solid / 3,025 energy), not the ⅛ that bazooka and rocket
  splash does. This settles the `?` left in `weapon-effects.md` §2c. The blast is huge: about **1,260 units**
  across 15 steps, still ~72 % damage at the edge.
- **The shooter can be caught by their own blast** (no one is exempt). Firing at a close target hurts you too.
- **WC-IR24 is the only energy weapon in the game that staggers** (impact 48). Every other energy weapon has
  impact 0.
- **GN230 fires on a fresh press; IR24 keeps firing while held** `?` (cannon table flag, see §3).
- MoA left both weapons' combat numbers alone and **nearly doubled IR24's weight** (528 → 1,006), its one
  balance change to either.

## 1. Part data (PP, `data`)

Part record `0x800B7F58` (52 B) and detail `0x800B9F54` (24 B), back IDs 30 and 35.

| Field | WC-GN230 | WC-IR24 | Notes |
|---|---|---|---|
| Type text | GRENADE LAUNCHER | LASER CANNON | |
| Price | 75,200 | **159,500** | IR24 the dearest cannon by far |
| Weight | **1,230** | 528 (MoA 1,006) | GN230 is the heaviest cannon |
| Energy drain (fitted) | 8 | **806** | IR24 drain alone is ~ an FCS's worth |
| Damage type (detail +0x12) | 0x17 → **solid** | 0x27 → **energy** | |
| Attack | 3,520 | 3,025 | |
| Impact | **52** | 48 | |
| Ammo | 15 | 20 | |
| Energy per shot | 0 | **4,800** | IR24 uses ammo **and** energy |
| Ammo price | 985 a round | 0 | GN230 refill 14,775 in missions |
| Range (FCS-capped) | 12,000 | 15,000 | |
| Fire interval (detail +0x11) | 32 | 40 | → cannon cooldown, steps |
| Base recoil (detail +2) | **64** | 50 | max possible is 64 |
| Post-shot hold (+4) | 1 (2 right) | 1 (2 right) | locks out every gun/cannon until the fire animation ends |
| Sight (+5) | 3 (box + aim guide) | 3 | |
| Lock class (+6) | 3 | 3 | same FCS group |
| Fire animation (+3) | 3 (4 right) | 3 (4 right) | |

## 2. The path of one shot (`code`)

Cannon fire `0x800796D4` (MoA `0x80081B18`), jump table `0x800494B0` → case 3 `0x80079C40` (GN230),
case 7 `0x80079C5C` (IR24). The two cases differ only in **fire sound** (0 / 53) and **shell model**
(49 / 56); everything else is the detail stats and the cannon table.

1. **Gate.** The cannon stance: two-legged ACs must be crouched (AC state 0x22); player block +0x280 = 1 or 3
   (the bodies that fire standing, incl. Human Plus two-legged) skip it. Needs ammo (slot +0x10 > 0), the
   cooldown at 0 and no post-shot hold running.
2. **Trigger rule** (cannon table `0x80088AF4` +4, 6-byte records): +4 = 1 on every cannon except GN230
   (0). With 1 the cannon fires whenever the button is held; with 0 it needs the button held **and** not held
   in the pad word at player block +0x0C — read as "a fresh press" `?` (if +0x0C is the previous frame).
   So GN230 is semi-auto, IR24 auto-repeats.
3. **Ammo −1** (one round, both weapons), muzzle point and barrel direction from the model (`0x80070B7C`),
   direction normalised (`0x800298C0`).
4. **Kick.** k = player block +0x21C (slot recoil, from detail +2 × stability × weight, `stat-block.md`) ×
   cannon table +2 >> 8. Cannon table +2 is **256 for both** (full kick; 32 for most other cannons, 256 for
   WC-01QL). The AC's velocity −= direction × k >> 6, and the shooter's pad rumbles (k + 128, 5 steps).
   Human Plus standing two-legged in AC state 0x10 skips the kick. GN230's higher base recoil (64 vs 50)
   makes it kick ~28 % harder on the same AC.
5. **Fire sound** at volume 120 (`0x8004B4BC`): id 0 (cannon shot) for GN230, id 53 for IR24.
6. **Velocity** = direction × cannon speed (table +0: **600** GN230, **800** IR24) >> 12.
7. **Fuse.** If the player has a lock target: **lead solve `0x80015C18`** (EXE), 8 rounds of
   t = distance(muzzle, aim point) ÷ speed, aim point = target position (+0x94) + target velocity (+0xAC) × t.
   **t (whole steps, rounded down) becomes the fuse.** The aim point it also writes (sp+0x58) is **never read**:
   the shell is not steered toward it. No lock: fuse = range ÷ speed (GN230 20 steps, IR24 18).
8. **Spawn** `0x80082CBC`: the slot's 6-byte hit record (flags, attack, impact) is copied **unchanged**,
   draw model 49 / 56, record `0x8008AA40` #0, update `0x8008169C`.
9. **Flight**, each step (`0x8008169C` → `0x80081454`): the step is cut into sub-steps
   (`0x80081394`: n = max(max(|vx|, |vz|) ÷ 2 ÷ 20, |vy| ÷ 40) + 1), each sweeping a box **±20 wide,
   40 tall** against the stage (`0x8006DB4C`) and units (`0x8006A338`). Straight line, no gravity (record
   +0 / +2 = 20 / 40 are these box sizes, not gravity as guessed before). Lights the area warm-white
   (`fac896`, 1600) and trails a flare (sprite 35, size 500).
10. **Burst** on touch **or** fuse 0: sound 7 (big explosion) at 127, then `0x80080130` turns the shell into a
    7-step burst that spawns **explosion model #0 three times, 3 steps apart**; only the first carries the
    damage flag (`0x800800C0`: flag = counter == 0).
11. **Blast** (`0x80083F88` → update `0x80081E60` → splash `0x8007FEC8`): the explosion copies the hit record
    **as is** (no ÷ 8 / ÷ 4 as model shots get), so the splash hits with **full attack and impact × falloff**:
    factor = 4096 − d × 4096 ÷ R. Growing shell: start scale 100, +512 a step, growth −26 a step, life 15;
    outer radius = scale ÷ 4 → **~153 at step 0, ~867 at step 7, ~1,262 at the end**; ~72 % at the final edge
    (numbers from `weapon-effects.md` §2c). Each unit at most once; the test is the unit's middle point.
    **No one is exempt**, the shooter included.
12. **Hit** → damage `0x800717F4`: attack × (shell or energy factor, player block +0x27A / +0x27B, 1–45) >> 6,
    × 2 ÷ 3; AP −= damage × 4. Then the on-hit callback `0x80079FE8`: impact > 0 → **stagger**, strength
    impact × 50 ÷ stability (AC +0x164), 1–30, with knock-back (`battle-system.md`).

## 3. What decides the balance

**Per shot, before defence** (damage = attack × F ÷ 64 × ⅔, F = the target's 1–45 factor; example F = 30):

| | GN230 | IR24 | IR24 + SP-E+ |
|---|---|---|---|
| Hit at centre (F 30) | 1,100 | 945 | 1,087 |
| Hit at blast edge (~72 %) | ~790 | ~680 | ~780 |
| Whole magazine (attack) | 52,800 | 60,500 | 69,575 |
| Cooldown (steps) | 32 | 40 (33 with SP-EH) | |
| Attack per cooldown step | 110 | 76 (105 with SP-EH + SP-E+) | |
| Stagger strength | impact 52 | impact 48 | |

**Options that touch only one of them** (`stat-block.md`):
- SP-E+ (attack × 1.15) and SP-EH (fire interval × ⅚) are energy-only → **IR24 only**.
- SP-AXL changes lock time × 1.15 for solid, × 0.85 for the rest → **GN230 locks ~15 % slower, IR24 ~15 %
  faster**. (The lock here times the fuse, so a slow lock = more unfused, full-range shells.)
- SP-SAP / heavier ACs cut recoil for both.

**Trade-off as the game sets it:** GN230 = cheap, ammo you pay for, no energy, the heaviest cannon, harder kick,
harder hits per second, semi-auto, slow shell (600). IR24 = light, dear, a constant 806 drain plus 4,800 a
shot, more ammo, longer range, faster shell (800), auto-fire, energy damage (hits the other defence) and the
one energy weapon that staggers; and it is the one that options scale.

**Quirks worth keeping in mind (for a faithful feel):**
- The fuse is rounded down to a whole step, so a locked shell bursts up to one step of travel **short**
  (≤ 600 / ≤ 800 units) — well inside the blast, so it still hits. `code`, timing of the fuse countdown `?`.
- Because the shell follows the barrel, a target moving across the line is hit by the **blast**, not the
  shell. The blast radius is the real aim assist.
- Self-hit: the burst centre is at the target, and the blast reaches ~1,260, so any fight closer than that
  risks hitting yourself with up to the full attack and a stagger.
- Direct contact needs the ±20 box to touch the unit; in practice almost every hit is the blast.

## 4. MoA vs PP

Same code path (MoA spawner `0x8008B1C0` ↔ PP `0x80082CBC`), same cannon table values, same attack, impact,
ammo, interval and speed (`weapon-map.md`). Differences: **IR24 weight 528 → 1,006** in MoA (`feel-diff.md`),
and MoA's stagger rule (no stagger when impact × 256 ÷ stability rounds to 0; irrelevant here, both always
stagger). PP stagger strength is impact × 50 ÷ stability.

## 5. For Armored-CoreR

Engine-neutral rules to copy:
1. One shell per pull; straight flight along the barrel; speed 600 / 800 units a step (22 steps a second).
2. Fuse = whole steps to the lead point (8-round lead solve), else range ÷ speed. Burst on touch or fuse.
3. Burst = 3 fireball visuals 3 steps apart, **one** damaging blast: growing sphere to ~1,262 over 15 steps,
   linear falloff to ~72 % at the edge, **full attack and impact**, each unit once, shooter included.
4. Recoil kick at full scale (table 256), GN230 base 64, IR24 50; post-shot hold; cannon crouch rule.
5. IR24 energy damage with impact 48 (stagger) and both ammo and energy per shot; GN230 solid, ammo only.
6. GN230 fresh-press only, IR24 hold-to-fire `?`.
7. Pick a weight for IR24: PP 528 or MoA 1,006. That's the one number the two games disagree on.

## 6. Live checks still open

1. Is the blast really full attack? Hit a default AC once with each at the centre and read AP
   (expected ≈ attack × F ÷ 64 × ⅔, not ⅛ of it).
2. Self-hit: fire at a target ~500 away; does the shooter lose AP and stagger?
3. Trigger: hold the button — does IR24 repeat and GN230 not?
4. Fuse: lock a still target at 6,000; does the burst happen just short of it?
5. Post-shot hold length (AC +0x6D) and the cooldown counter (AC +0x3F) in steps.

Unknowns: cannon table +5 (GN230 0x24, others 2); the shell's model 56 look vs IR24's three barrels (the owner
reads it as one shell); the PP factor formula behind +0x27A / +0x27B; whether the arena AI treats these two
specially (not read).


## Applied to Armored-CoreR (2026-11-28)

Already matching: one shell per pull; full-attack, full-impact blast (#0, 15 ticks to ~1,262, linear falloff,
shooter included); 3-fireball look with one damaging blast; cannon kick, post-shot hold, crouch rule; solid /
energy split; IR24 ammo + energy per shot.

Changed:
- PR #102: no contact hit on top of the blast (it was counting each shell twice).
- This change: timed shells fly **along the barrel** even when locked (no lead aim), and with a lock they
  burst at the **fuse** = whole ticks to the lead point × speed (min 1 tick), else at range.

Decided (owner, 2026-11-28): **WC-IR24 uses Master of Arena's spec** (weight 1,006). ACR's parts come from the
MoA disc, so this is already the case; only the five generators in `pp_generator_output` (demo_data.c) are
switched to Phantasma's numbers.

Not done: GN230 fresh-press only / IR24 hold-to-fire (marked `?`); the ±20 contact box (ACR still uses the AC's hit cylinder for contact; contact only bursts now).
