<!-- Copied from Hatdagger/ACG1PLUS, branch mapping/quad-caterpillar (commit 8c3771d), 2026-11-28.
     Addresses are Project Phantasma RAM; §14 checks every routine against Master of Arena (identical).
     What ACR took from it: see "Applied to Armored-CoreR" at the end. -->

# Four-legged and caterpillar legs (PP) — mapping round, 2026-11-28

Static read of the Project Phantasma USA VS engine (FDAT 204, loads at `0x800490D0`) and the menu module's
stat compile (FDAT 201). Nothing here was run. Tags: **code** = read from the routine, **data** = read from a
table or animation file on the disc, **guess** = likely but not proven, **test** = needs the live test named.
Addresses are PP RAM; FDAT 204 file offset = address − `0x800490D0`, FDAT 201 the same base.

Words used: *quad* = four-legged legs, *cat* = caterpillar (tank) legs, *biped* = two-legged (incl. reverse
joint). Speeds are 1/64 world units per step; the fight runs ~22 steps a second. Angles: 4,096 = a full turn.

## 1. Plain summary (for the owner)

- **Quads and cats run on their own movement code**, not the biped code. At match start the body frame
  (stat +0x28 = player block +0x280: 0 biped, 1 cat, 2 quad, 3 biped with Human PLUS ≥ 4) picks one of two
  set-ups. Quads and cats share theirs; a handful of "is it a cat?" checks make the differences.
- **They don't walk, they drive.** A biped's walk is animation root motion. A quad / cat has a speed
  (velocity) that builds up and bleeds off, in 8 directions (forward, back, L1, R1 and the 4 diagonals).
- **That speed is fixed by the legs, not the weight.** The menu writes a per-leg number for these 8 legs only
  (§3). Top speed = number × 140, pick-up = number × 14 per step, so every quad / cat reaches full speed in
  about **10 steps (≈ 0.45 s)** and coasts to a stop in about the same. Quads ≈ 42–57 units a step, cats
  13–28. (Biped ground boost tops out at 75.)
- **✕ on the ground always means "jump", never "ground boost".** Quads and cats have no ground boost.
  - **Quad:** a 7-step crouch, then it's thrown up by the crouch animation, then the normal air / rise code.
  - **Cat:** no crouch at all — it lifts off the same step. But an overheated cat (booster lock) can't lift
    off; a quad still can (it just hops).
  - Holding ✕ through a landing jumps again at once (nothing stops a re-jump the way the biped code does):
    the bunny hop. `test`
- **In the air they are exactly bipeds**: same rise / gravity / air-steer routine, same numbers. A cat has no
  booster: its rise uses a flat booster power of 9,800 and the legs' own drain.
- **Landing**: a fall faster than 4,480 is a hard landing for bipeds and quads (they stop, 16-step recovery,
  thud and dust). **Cats never hard-land** — the cat code turns every landing into a soft one.
  A soft landing has **no recovery for quads and cats**: if you were steering in the air, you land straight
  into the matching ground move with your speed kept.
- **Body tilt**: quads and cats lean their body to follow the slope under four probe points; bipeds don't.
- **Sound**: a looping engine / leg sound whose pitch and volume follow speed (quads id 18, cats id 16), a
  separate loop while turning on the spot (quads 13, cats 16), landing id 14, hard landing id 5, jump id 13.
  Bipeds instead get footsteps (id 3) on two walk frames.
- **Back weapons**: cats fire them anywhere, even mid-air. Quads fire them standing or moving on the ground
  without crouching, but not in the air. Bipeds must crouch.
- **Energy**: driving refills at the *moving* rate, standing still or turning on the spot at the *standing*
  rate. Moving with ✕ still held costs half the rise drain (same as a biped ground boost). `test`

## 2. Set-up at match start (code)

Match-start scale-in `0x8007AFD0` reads the body frame at `0x8007B224`:
frames 0 / 3 → biped init `0x8007D200`; frames 1 / 2 → **quad / cat init `0x8007F13C`**.

| AC object field | Biped | Quad / cat |
|---|---|---|
| +0x50 enter-state routine | `0x8007B42C` | **`0x8007D8B8`** |
| +0x54 pad decider | `0x8007CD10` | **`0x8007E8C0`** |
| +0x58 per-step update | `0x8007D1E0` | **`0x8007EC7C`** |
| +0x5C on-hit | `0x80079FE8` | `0x80079FE8` (shared) |
| extra | — | body tilt vector +0x108 / +0x10A / +0x10C = 0 / 500 / 0, smoothed speed +0x10E = 0 |

The same match start fills the movement numbers for every body (player block, from stat bytes; MoA's
battle-system offsets + 8):

| Player block | From | Used by quads / cats as |
|---|---|---|
| +0x208 / +0x20A | thrust ×2 / thrust×0.8 × 200 | rise accel / rise top (shared air code) |
| +0x20C / +0x20E | stat +0x08 × 14 / +0x09 × 140 | air steer accel / air top speed |
| **+0x210 / +0x212** | **stat +0x0A × 14 / +0x0B × 140** | **drive accel / drive top speed** (bipeds: ground boost) |
| +0x214 / +0x216 | turn accel × 5 ÷ 16 / turn speed × 15 ÷ 16 | turning, also on the spot |
| +0x21E | friction × 4 | — |

`+0x4C` points at the AC's **20-byte body record** in the table at `0x80088B24` (72 × 20, one per body
combination; pa-archives.md had it "not decoded"). §7 decodes it.

## 3. The fixed leg numbers (code, FDAT 201)

The stat compile at `0x8009E200` overwrites stat +0x0A and +0x0B (normally thrust × 1.2, from weight) for
these legs only:

| Leg id | Name | Kind | Number | Drive accel / top | Top, units a step |
|---|---|---|---|---|---|
| 21 | LF-205-SF | quad | 26 | 364 / 3,640 | 56.9 |
| 22 | LFH-X3 | quad | 23 | 322 / 3,220 | 50.3 |
| 23 | LF-DEX-1 | quad | 19 | 266 / 2,660 | 41.6 |
| 26 | LFH-X5X | quad | 24 | 336 / 3,360 | 52.5 |
| 27 | LC-MOS18 | cat | 6 | 84 / 840 | 13.1 |
| 28 | LC-UKI60 | cat | 7 | 98 / 980 | 15.3 |
| 30 | LC-HTP-AAA | cat | 13 | 182 / 1,820 | 28.4 |
| 31 | LC-MOS4545 | cat | 11 | 154 / 1,540 | 24.1 |

PP has no code for MoA's leg 24 (LF-TR-0, MoA gives 26) or 32 (LC-HTP-H5, 13): importing them needs these
two lines added (the MoA compile has them). So **weight and booster don't change a quad's / cat's ground
speed at all** — only the legs do. Weight still changes rise, air steering and turning.

## 4. On the ground (code)

### 4a. Pad decider `0x8007E8C0` (each step; pad masks player block +0x296 forward, +0x298 back, +0x29A turn
left, +0x29C turn right, +0x2A0 ✕, +0x2A6 L1, +0x2AA R1; held pad at +0x08)

On the ground, first match wins:

1. ✕ held → **state 0x40 (jump)**, unless player block +0x20 bit 1 is set, or the AC is a cat with the
   booster lock (+0x20 bit 0). Bit 1 is cleared here whenever ✕ is up, but **only the biped decider ever sets
   it** — so for quads / cats nothing blocks a held-✕ re-jump (`guess` for the felt result, `test` 47).
2. Forward + L1 → 2, Forward + R1 → 3, Back + L1 → 7, Back + R1 → 8, Forward → 1, Back → 6, L1 → 4,
   R1 → 5, turn left → 9, turn right → 0x0A, nothing → 0 (and +0x12 cleared).

Note turn left / right only win when no move button is held: while driving, turning is done by the drive
handler itself (below).

### 4b. Drive states 1–8 (enter `0x8007D8B8` → stepper `0x8007D56C`, handler `0x8007D27C`)

| State | Direction (offset from facing) | Animation |
|---|---|---|
| 1 | forward (0) | 2 |
| 2 / 3 | forward-left / forward-right (±512 = 45°) | 4 / 6 |
| 4 / 5 | left / right (±1,024 = 90°) | 9 / 12 |
| 6 | back (2,048) | 15 |
| 7 / 8 | back-left / back-right (2,048 ∓ 512) | 17 / 19 |
| 0 | stand | 0 |

The animations carry **no root motion** on quad / cat sets (data: PA40, PA47, PA57, PA62 anim 2 have none);
they are just leg cycles.

Handler `0x8007D27C`, each step:
- turn with the normal turn helper `0x80075B8C` (+0x214 / +0x216): you can steer while driving;
- states 1–8: velocity += direction × drive accel (+0x210) ÷ 4096, then the length of the horizontal velocity
  is clipped to drive top (+0x212). Because it's one vector, **changing direction swings the momentum
  round instead of stopping**; a diagonal is no faster than straight;
- state 0 (or anything else): velocity eases toward 0 by `0x80014DC0` with the same two numbers (`guess`: by
  drive accel a step, so a stop takes about as long as a start, `test` 46);
- +0x10E (smoothed speed, for sound) moves toward the speed by up to 512 a step;
- while moving and on the floor: **dust** (`0x80074818`, particle kind 40) at the middle of one joint pair
  from the body layout (player block +0x2B5 = pair count, pairs from +0x2B6), a different pair each step.

Stepper `0x8007D56C` (shared by all drive and stand states): movement class **0xB0**; step = velocity ÷ 64
sideways, plus **a downward push of half the horizontal speed** so the AC hugs downhill slopes instead of
launching off them; step size capped at ¾ of the AC's size (`0x8004C730`, as bipeds); floor test
`0x80070DA4` (an upward push is dropped), then wall test `0x80070F40`: **on a wall, each axis that was cut by
more than 6 is set to what actually moved** — momentum into a wall is lost, momentum along it kept (slide).

Walking off a ledge: the enter routine checks the floor 50 below (`0x80071524`); none → state 0x4B (fall),
vertical speed 256, horizontal kept.

### 4c. Turn on the spot, states 9 / 0x0A (code)

Animation 21 (`0x80072BC8`), movement class 2 / 3, handlers `0x800761B8` / `0x800762BC`. Turn speed builds
by the turn accel to the turn top (the same +0x214 / +0x216 as bipeds); re-decided every 2 steps
(+0x66 countdown), keeping the turn going while held. A turning loop sound plays (body record byte 17, §7).

## 5. Jump, rise and air (code)

**State 0x40 (`0x8007E0C0`)**:
- **Cat** (frame 1): straight to animation 25 (rise) with the shared air handler `0x80077950`. No crouch.
- **Quad**: crouch, animation 22, class 0x10 (`0x80072FE8`, root-motion handler `0x80075D5C`), with the body
  record's 4th sound cue (sound 13 on frame 1) and a dust burst on step 6. When the crouch ends, the enter
  routine (`0x8007D8F8`) takes the crouch animation's **last root-motion step × 64 as the take-off velocity**
  and switches to animation 25 in the air.
  - Data: the quad crouch (PA40, PA47) is 7 steps, rising 0 / 0 / … / 250 / 250 on steps 6–7, so the throw is
    about 250 × 64 = 16,000 up; the air code then clips it to the rise top (+0x20A) on the first air step
    (`guess` for the felt height, `test` 48). Cat sets carry a crouch too (−375 a step) that is never used.
  - Blade during the crouch: state 0x40 from the blade animation (56) gets a 1,024 cross-fade (`0x8007E13C`).

**Air (`0x80077950`, shared with bipeds — same routine, same numbers):**
- ✕ held and no booster lock: vertical speed −= rise accel (+0x208), up to the rise top; booster flame.
- else gravity +256 a step to 9,600.
- Air states 0x41–0x48 (picked by the pad decider while class 0xC0, same 8 directions as the ground) steer with
  air accel / top (+0x20C / +0x20E); 0x40, 0x49–0x4B drift, losing a quarter of the air accel a step.
- Animations per air state: 0x41 → 26, 0x42 → 32, 0x43 → 33, 0x44 → 27, 0x45 → 34, 0x46 → 35, 0x47 → 28,
  0x48 → 29, 0x49 → 30, 0x4A → 31, 0x4B (fall) → 24.
- A cat's rise: thrust from a flat booster power 9,800 (stat +0x06) and the legs' own rise drain (legs
  +0x44, `parts-tables.md`), compiled by the menu as before.

## 6. Landing (code)

The shared air stepper `0x80073B00` decides: floor reached while falling →
**state 0x61 (hard) if the fall speed is over 4,480 (0x1180), else 0x60 (soft)**; pad rumble (`0x800179B0`,
strength fall ÷ 64 + 64, 8 steps hard / 4 soft, skipped when the vibration flag is off); AC busy; then the pad
decider with reason 4. **The quad / cat decider turns reason 4 into 0x60 for a cat** (`0x8007E8D4`): cats
can't hard-land.

| | Soft 0x60 (`0x8007E328`) | Hard 0x61 (`0x8007E61C`) |
|---|---|---|
| Sound | 14, volume 60 (`0x8004B4BC`), the same as a biped landing | body record cue 3: sound 5, volume 80, on frame 2 |
| Was steering in the air (anims 26–35) | **straight into the matching drive state, speed kept, no recovery** (table `0x8004A0A4`: 26 → state 1, 27 → 6, 28 → 4, 29 → 5, 30 → 9, 31 → 10, 32 → 2, 33 → 3, 34 → 7, 35 → 8) | — |
| Was rising / falling straight (anims 24, 25) | stand (state 0); speed kept and eased off by the stand rule | — |
| Anything else (e.g. after an air hit) | landing animation 23 (quad 9 steps), speed zeroed | — |
| Speed | kept (see above) | **zeroed** |
| Animation | — / 23 | **36 (quad 16 steps)** |
| Dust | — | ring burst at the feet (`0x80074A2C`, kind 40) |

Both clear AC busy when the animation ends. Animation 36 also exists on cat sets (12 steps) but cats never
reach it.

## 7. Body record `0x80088B24` (data; 72 × 20 bytes, player block +0x4C)

Five 4-byte sound cues: **frame, sound id, volume, 0** (`guess` on the layout; the uses below are code).

| Bytes | Biped | Quad | Cat | Used as |
|---|---|---|---|---|
| +0 | 4, **3**, 50 | 4, **18**, 50 | 4, **16**, 50 | bipeds: footstep cue (and dust on frame 5); **quads / cats: byte 1 = the movement loop sound** (`0x8007EC7C`) |
| +4 | 11, 3, 50 (14 / 9 on combos 4 / 5) | 11, 3, 50 | 11, 3, 50 | bipeds: second footstep (dust on frame 12) |
| +8 | 2, 5, 80 | same | same | hard-landing thud (`0x8007E6CC`) |
| +12 | 1, 13, 60 | same | same | quad jump push-off (`0x8007E134`) |
| +16 | 1, 13, 60 | 1, 13, 60 | 1, **16**, 60 | byte 17 = turn-on-the-spot loop sound (`0x80076290`, `0x8007634C`) |

All quad combinations share one record; all cat combinations another. Caterpillars use their tread sound
(16) for both driving and turning.

**Movement loop** (`0x8007EC7C`, each step, via 3D sound `0x8004B3E8`): id from byte 1, two pitch / volume
arguments = smoothed speed (+0x10E) ÷ 128, + 50 on one of them (`guess`: louder and higher as speed rises).
+0x10E drops by 256 a step on its own, so the sound dies away about 2 steps after the AC stops.

## 8. Body tilt (code, `0x8007EC7C`)

Four floor probes (`0x8007EBD8`) at offsets from the table `0x80089108` (4 × 8 bytes), turned by the
facing, each searching from half the body height up to 200 below. The lowest one is dropped; the other three
heights are taken relative to the lowest of them, each capped at 120, and their plane's normal
(`0x80015078`) is the wanted tilt. The tilt vector (+0x108 / +0x10A / +0x10C) moves toward it by up to 32 a
step and is turned into the root joint's matrix (player block +0x2B4 = joint; joint +0x26 = 0x3A). With no
floor under any probe the AC levels out. Bipeds don't run this.

## 9. Weapons and energy (code)

- **Back weapons** (cannon fire `0x800796D4`): frames 1 (cat) and 3 fire at once, anywhere. Frame 2 (quad)
  fires on the ground without crouching; in the air its back-weapon locks are dropped (`0x80077E28`). Frame
  0 must be crouched (state 0x22). The cannon-stance check at `0x8007AC68` / `0x8007ADB0` only applies to
  frame 0. **Correction 2026-12-01:** "at once" is not quite right: quads and cats first wait ~28 steps after
  selecting the cannon while its barrel hinge eases out (no lock or shot until then), and a quad in the air keeps
  the cannon deployed. Full read: `gen1-back-cannon-mounts.md`.
- **Gun fire** (`0x80079E94`): only frame 0 switches to the alternate arm pose while a move button is held;
  quads / cats always use the normal one.
- **Energy refill** (`0x8007A98C`): frames 1 / 2 refill at the moving rate only in class 0xB0 with non-zero
  speed; class 0x10 (quad jump crouch), 2 / 3 (turning on the spot) and stopped get the standing rate. Bipeds
  get the moving rate for 0x10 and 0xB0. Holding ✕ in class 0xB0 costs half the rise drain and gives no
  refill (same rule as bipeds) — for a quad / cat that means **driving with ✕ still held after a landing**
  (`test` 49).

## 10. What's shared with bipeds (code)

Air / rise / gravity `0x80077950`; landing decision `0x80073B00`; hit stun and knock-back (`0x80073E6C`,
`0x80073EBC`, handler `0x80077C70`); blade states 0x20 / 0x21 (`0x80076A54` ground, animation 56;
`0x800770C8` air, animation 47); lock drop; the AC update `0x8007A48C`. So `blade.md` applies to quads and
cats as-is, using their own animation 56 / 47.

## 11. Notes for Armored-CoreR (and any other engine)

What a faithful quad / cat needs, in build order:
1. Velocity movement in 8 directions with one accel and one top **per leg part** (§3), the vector clipped as
   a whole, eased to 0 at the same rate; steer while driving at the normal turn rates.
2. ✕ on the ground = jump (quad: 7-step crouch then throw; cat: instant). No ground boost. No re-jump guard.
3. Air = the biped air code unchanged.
4. Landing: hard over 4,480 (quads only), soft landing keeps momentum and maps air direction to drive
   direction, no recovery.
5. Slope hugging (half-speed downward push), wall slide (keep the along-wall part), ledge fall.
6. Body tilt from four probes, capped 120, eased 32 a step.
7. Speed-driven engine loop (quad 18 / cat 16), turn loop (13 / 16), landing 14 / 5, jump 13; dust per joint
   pair while moving.
8. Back weapons: cat anywhere, quad on the ground, no crouch; energy refill rules of §9.

## 12. Live tests (added to `ROUND1.md`, numbers 46–53)

46. Drive speed: LF-205-SF on the default AC, hold forward from standing in plain VS; AC +0xCC / +0xD0
    (`0x801D8030` area, P1 object) should grow 364 a step to a length of 3,640, and ease back to 0 in ~10 steps
    on release. Repeat with LC-MOS18: 84 / 840. Add a heavy back weapon: same numbers.
47. Bunny hop: quad, hold ✕ on the ground for 5 s: does it jump again on every landing? Same with a cat.
48. Quad jump: AC +0xCE on the first air step after the crouch (should be minus the rise top, not −16,000).
49. Energy while driving: land a quad while still holding ✕ and drive: energy falls by half the rise drain a
    step instead of refilling.
50. Cat hard landing: drop a cat from high: it keeps moving (no anim 36); a quad stops.
51. Soft landing momentum: quad, air-steer forward, land: drives straight on at speed (state 1, no anim 23).
52. Back weapon in the air: quad can't fire a back cannon mid-air; a cat can.
53. Sounds: quad leg loop vs cat tread loop rising with speed; turn-on-the-spot loop; ids 14 / 5 on landings.

## 13. Open

- What `0x80014DC0` does exactly (stop rate), and the two loop-sound arguments of `0x8004B3E8`.
- The 44-byte object-type record behind AC +0x28 / +0x2A (step-size cap) for quad / cat bodies.
- The arena engine (FDAT 205) and missions (202) copies: expected identical (feel-diff §10–11 found all
  movement copies the same), not re-checked for this code.
- How the AI drives quads / cats (it presses the same pad bits `?`).

## 14. Compared with Master of Arena (MoA-US disc 1, 2026-11-28)

Method: each routine above diffed against its MoA twin from `pp-disc/maps/moa-to-pp-functions.tsv` with
`tools/feeldiff/ld.py` (logic) plus a check of every constant (anim ids, speeds, thresholds); tables and
animation files compared byte for byte.

| What | MoA routine / table | Result |
|---|---|---|
| Quad / cat init, enter-state, per-step, drive handler, drive stepper, tilt probe | `0x800875C8`, `0x80085D40`, `0x80087108`, `0x80085704`, `0x800859F4`, `0x80087064` | **same** logic and numbers (only field offsets and addresses move) `code` |
| Pad decider | `0x80086D48` | **same** decisions in the same order; the 0.89 match score is compiler noise (extra `andi` masks) `code` |
| Air / rise / gravity, landing decision (4,480 hard-landing line), turn on the spot, quad crouch, root-motion handler | `0x8007FBAC`, `0x8007B8B0`, `0x8007E2DC`, `0x8007AD7C`, `0x8007DE50` | **same** `code`. Only difference: the player 2 rumble channel number in the landing rumble call (1 vs 0x10), a pad-port detail |
| Body-frame checks in the shared code (cannon fire, gun pose, energy refill, HUD) | 15 reads of MoA player block +0x278 | same sites, same rules `code` |
| Body records (sounds) `0x80091340` vs `0x80088B24` | 72 × 20 bytes | **identical** `data` |
| Tilt probe points `0x80091924` vs `0x80089108` | ±80 sideways, ±120 front / back | **identical** `data` |
| Root motion + hit size, every quad and cat body set (1–3, 6, 40–47, 57–65, 69–71) | PA files entry 1 | **identical** `data` (so the quad jump throw is the same) |
| Fixed drive numbers (MoA menu `0x800AA974`) | | same for all 8 shared legs; MoA adds **LF-TR-0 (24) = 26** and **LC-HTP-H5 (32) = 13** `code` |
| Leg part stats | `parts.py` | quad legs unchanged; the four caterpillars only lose shell / energy defence (e.g. LC-MOS18 858 / 572 → 773 / 535) `data` |

**So quads and caterpillars move, jump, land, tilt and sound exactly the same in both games.** What feels
different comes from the game-wide changes already in `feel-diff.md`, which hit these legs too:
- **Hit stun**: MoA's 3–5-step flinch, and 0 for very sturdy ACs — quads and caterpillars are the sturdy ones,
  so in MoA they often don't flinch at all; in PP almost every hit is a 1-step flinch for everyone.
- **Generators**: MoA's stronger cheap generators refill faster while driving.
- **Surface flag 2** (seven MoA mission maps): MoA ACs, quads and cats included, stop on it.
- Caterpillars are a little less armoured in MoA.

Import rule: nothing quad / cat specific to carry over except the two new legs' drive numbers (and their body
lists, `parts-pp.md`).


## Applied to Armored-CoreR (2026-11-28)

Already matching before this change: per-leg drive numbers incl. LF-TR-0 / LC-HTP-H5 (`acr_gen1_fixed_boost_moa`),
8-direction velocity drive clipped as one vector, steering while driving, cats rising with no crouch and no
lift-off when locked, the shared air code, back weapons (cats anywhere, quads on the ground, no crouch;
`acr_gen1_stance_ok`), the leg / tread sound pick.

Changed (`src/gen1/acr_gen1_sim.c`, original pad only — SP-MODERN keeps its own rules):
1. **Quads: booster on the ground is always the jump** — moving or not, energy or not. No ground boost and
   no instant moving hop any more; it's the 7-step crouch then the throw (§4a, §5). Drive speed is dropped
   by the crouch.
2. **No re-jump guard**: holding the booster through a landing jumps again (bunny hop, live test 47).
3. **Soft landings for quads / cats skip the landing state**: no recovery, speed kept (§6). Cats never
   hard-land; quads hard-land over 4,480 as before. The soft-landing sound now follows `drive_lands`.
4. **Energy**: the quad crouch refills at the standing rate, not the moving one (§9).

Not done yet (follow-ups): body tilt from four probes (§8); speed-driven engine / tread loop pitch and the
turn-on-the-spot loop (§7); dust per joint pair; the drive stop rate stays a quarter of the accel until live
test 46 settles `0x80014DC0`; the "after an air hit → landing anim 23" case.
