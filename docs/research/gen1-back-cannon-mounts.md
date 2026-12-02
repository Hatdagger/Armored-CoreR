<!-- Copied from Hatdagger/ACG1PLUS, branch mapping/back-cannons-quad-cat (PR #56), 2026-12-01. -->

# Back cannons on four-legged and caterpillar ACs — mount, animation, firing (2026-12-01)

Extra topic (owner request 2026-12-01), for ACG1PLUS and for Armored-CoreR ("ACR"). **Static read** of the owner's
Project Phantasma USA disc (SLUS-00670): VS engine FDAT 204 (base `0x800490D0`, file offset = address − base),
menu module FDAT 201 (same base), body archives `GG/P0`–`P3/PA00`–`PA71.T` (entry 0 body, entry 1 body record,
entries 150 + id / 209 + id the left / right back weapon). Nothing was run. `code` = read from instructions, `data` =
read from the disc files, `?` = a guess or needs a live check. A **step** = one game tick (22 a second, `weapon-map.md`);
the AC pose is worked out once a step. Angles: 4,096 = a full turn (1,024 = 90°).
Tool: `tools/mapping/pa/cannon_mounts.py` (prints numbers only; rerun it, don't commit its output).
Builds on `quad-caterpillar.md` §9, `heavy-back-cannons.md`, `pa-archives.md`, `animation-fields.md`, `stat-block.md`,
and ACR's `docs/research/gen1-models.md` ("Aiming").

"Cannon" here = the nine back weapons of kind 2: WC-CN35 (id 27), WC-ST120 (28), WC-LN350 (29), WC-GN230 (30),
WC-XP4000 (31), WC-XC8000 (32), WC-01QL (33), WC-SPGUN (34), WC-IR24 (35). "Quad" = four-legged, "cat" = caterpillar.

## In plain words

- **Where it sits.** Every back weapon is two pieces on two joints: a **housing** on a mount joint hanging off the
  core, and a **barrel** on a hinge joint at the housing's front. Quads and cats use the same mount spots and the
  same part shapes as two-legged ACs; only the joint numbers differ (§1).
- **Two-legged ACs carry the cannon upright** along the back. Kneeling swings the mount down 90° over the shoulder.
- **Quads and cats carry it already lying level over the shoulder, pointing forward.** They never kneel. For six of
  the nine cannons the barrel piece is a tiny stub, so the cannon looks the same stowed and ready. **WC-CN35,
  WC-GN230 and WC-IR24 have a real folding barrel**: stowed, it lies folded back on top of the housing; when the
  cannon is **selected** (not when fired) it swings 180° over the top to point forward (§2).
- **There's a hidden deploy wait on quads and cats.** The game won't aim, lock or fire the cannon until the barrel
  hinge has finished swinging, and that hinge swings for **every** cannon, stub or not: about **28 steps (~1.3 s)
  after you switch to the cannon** (§3, §4). After that it fires freely, moving or not (cats also mid-air; quads only
  on the ground). Two-legged ACs instead wait for the kneel (8–17 steps after the fire press, standing still only).
- **The cannon folds away again** (and the wait starts over) on a weapon change and during every blade swing (§7).
- **Aiming.** In the stance the upper body turns toward the locked target: two-legged ACs twist their waist up to
  **±120°**, quads and cats only **±30°**. Up/down is the same for all (about −60° to +40°). Because the shot leaves
  along the drawn barrel (`heavy-back-cannons.md` §2), this is a real difference: a quad or cat must face its target
  much more squarely. With a **left** cannon the left arm also lifts and follows the aim (§5).
- **Recoil look.** Only WC-GN230 and WC-IR24 play a recoil animation (everything else just fires). Two-legged: the
  waist and mount jerk up. Cats: the whole upper body jerks up ~10° and twists ~5°. Quads: **only some quad bodies
  jerk** (core XCL-01 with AN-K1 arms, core XCH-01 with AN-3001 / ANKS-1A46J / AN-K1 arms, and all weapon-arm quads);
  the rest show no motion at all. The next shot waits for this layer to end (§6).
- **Master of Arena is the same**: identical body files and part models for every quad / cat body, same code (§9).

## 1. The mount (data)

Each back part model (archive entry 150 + id left, 209 + id right) has **2 pieces**; each piece names a body mesh slot
(object +0x16), and the body's joint table ties that slot to a joint (`pa-archives.md` §3). Piece 0 = housing, piece 1 =
barrel. The joints, per body family (all 72 sets checked, `cannon_mounts.py tables`):

| Family (sets) | Mount joint L / R (parent) | Barrel hinge L / R | Housing / barrel mesh joints L | R | Aim "turn" joint | Left arm joints |
|---|---|---|---|---|---|---|
| Two-legged (0, 4, 5, 7–30, 48–56) | 39 / 41 (core joint 1) | 40 / 42 | 18 / 19 | 17 / 22 | 23 waist (parent 2) | 25–28 |
| Two-legged, weapon arms (31–39, 66–68) | 41 / 43 | 42 / 44 | | | 25 | none |
| **Four-legged (6, 40–47)** | **46 / 48** (core joint 1) | **47 / 49** | 16 / 17 | 15 / 20 | **27** (an upper-body root, no parent) | 30–33 |
| Four-legged, weapon arms (63–65) | 46 / 48 | 47 / 49 | | | 27 | none |
| **Caterpillar (1–3, 57–62)** | **30 / 32** (core joint 1) | **31 / 33** | 12 / 13 | 11 / 16 | **20** (under root 19) | 22–25 |
| Caterpillar, weapon arms (69–71) | 30 / 32 | 31 / 33 | | | 19 (a root) | none |

The mount joint sits at the same spot on the core in every family (150 sideways, 664 up from the core joint, 107
behind it); the barrel hinge's offset differs (it hangs further back on two-legged ACs). The core body
**layout** (menu `0x800BCCD8`, file 201 +0x73C08; `stat-block.md` "Body layout") repeats these as
(joint, mesh slot) pairs in layout bytes 26–33: two-legged 18 4 19 3 17 5 22 0, quad 16 8 17 7 15 9 20 4, cat 12 4 13 3
11 5 16 0.

**Shapes** (`cannon_mounts.py pieces`, left side; heights from the hips in the standing pose, − = ahead):

| | Two-legged stowed | Two-legged stance | Quad / cat stowed | Quad / cat stance |
|---|---|---|---|---|
| Housing | upright on the back (e.g. ST120 398–1,056 high) | level, over the shoulder | **level, over the shoulder** (same shape as the two-legged stance) | unchanged |
| Barrel, CN35 / GN230 / IR24 | upright, folded alongside | forward (GN230 to −471) | **folded back on top of the housing** (GN230 48 … 567 behind) | **forward** (GN230 to −474) |
| Barrel, the other six | a stub (zero length) | stub | stub | stub |

So the six one-piece cannons look ready all the time on a quad or cat; their housing already points forward.

## 2. Stowed and stance poses (data)

Stowed = what the body animation shows. In main animation 0 (standing) of every set the mount joint has no turn and
the barrel hinge is at **−2,047** (folded 180°). No other animation moves those two joints
(checked on sets 0, 6 and 1: only the two-legged kneels 45 / 46 do).

- **Two-legged:** the kneel animations **45 (left) / 46 (right)** turn the mount +128 a step for 8 steps (+1,024 = 90°
  down over the shoulder), then unfold the barrel (+127, +128 × 3, +192 × 8 = **+2,047**, ending exactly at 0), and
  move the waist and left arm. Lengths (body record): set 0 = 17 / 16 steps; sets 5, 12, 21, 48 = 12 / 12; weapon arms (31) 8 / 8.
- **Quads and cats have no animations 45 / 46** (their sets hold 35 moves). The stance is reached **only through the
  aim table** (§5): aim tables 3 / 4 hold the mount at rest 0 (it is already level) and the barrel hinge at rest 0.
  The barrel gets there by the pose routine's easing (§4).

## 3. The cannon routine each step (code, cannon fire `0x800796D4`, file +0x30604)

Called each step while a cannon is the selected weapon (weapon handler `0x8007AC98` area: it first sets AC +0x7C =
−1, "no aim table", and skips all weapons during blade states 0x20 / 0x21). Player block +0x280 = body frame
(0 two-legged, 1 cat, 2 quad, 3 two-legged with Human PLUS).

1. **In the air** (AC +0x3D = 0xC0) and frame 0 or 2: drop all locks (`0x80077E28`), zero the aim angles (AC +0x76 /
   +0x78 / +0x7A). Then **a quad still sets AC +0x7C = the cannon's aim table** (slot +0x0A) and stops; a two-legged AC
   stops with no table. So in the air a quad's cannon **stays deployed**, pointing straight along the body, but can't
   lock or fire; a two-legged AC's cannon stows. Cats (1) and Human PLUS (3) skip this and carry on as on the ground.
2. **Two-legged only**: needs AC state 0x22 (kneeling) and the kneel animation finished (AC +0x64 = player block
   +0x1A and `0x8004D294`: time ≥ length − 1). Otherwise go to the kneel / stand-up handling (step 8).
3. **Set AC +0x7C = aim table** (slot +0x0A = weapon detail +3: 3 for every cannon on the left, 4 on the right).
   Quads and cats get here at once, every step the cannon is selected: **selecting the cannon starts the deploy**.
4. **Deploy gate** (`0x80079800`–`0x8007988C`): the pose record (AC +0x60) must already be using this table (record
   +0x0E = table `?` what else that field holds), and the table's **third joint — the barrel hinge** (table +0x3C) — must not be easing any more
   (joint record +0x26 bit 2 clear). Otherwise: nothing else happens this step (no sight sweep, no lock, no fire).
5. **Sight / lock sweep** `0x80077E84` (file +0x2EDB4), with "turn on y" = 1: while the target is seen (lock record
   +0x16 bit 1), aim x = the target's angle up / down + view tilt, aim y = −(its angle off the facing); else x = view
   tilt, y = 0 (`0x80078304`).
6. **Fire gate** (two-legged: kneel still finished, as step 2): no recoil layer playing (AC +0x65 = 0xFF), cooldown
   AC +0x3F = 0, ammo, trigger rule (`heavy-back-cannons.md` §2.2), `0x80078AF4`. Then the shot (`heavy-back-cannons.md`
   §2 steps 3–12 for GN230 / IR24; the other cannons by their model id).
7. **After the shot** (`0x80079E60`): AC +0x65 = slot +0x0B (recoil layer, §6), +0x74 = 0, cooldown +0x3F = slot +0x23
   (fire interval). The cooldown only counts down while no layer plays (`0x80079FA4`).
8. **Two-legged kneel / stand** (`0x80079E88`–`0x80079F70`): with no kneel yet, a **fresh** fire press that isn't in
   the air (0xC0) or moving (0xB0) sets player block +0x1A = aim table + 42 (= animation 45 / 46), stops the AC
   (+0x18…+0x1C = 0) and sets state 0x22 ("fresh" = held in pad word +0x08, not in +0x0C `?`). Until it kneels, the
   lock target (player block +0x84) is cleared every step (the store sits in a branch delay slot, `0x80079F14`). Kneeling, any move / boost input
   (+0x2A0, +0x296, +0x298, +0x2A6, +0x2AA) stands it up (state 0x23). None of this runs for quads or cats.

## 4. How long the quad / cat deploy takes (code + arithmetic)

The pose routine eases each aimed joint toward its target once a step (`0x80052960`, file +0x9890): difference d =
target − now; if −64 ≤ d ≤ 64 it snaps and clears bit 2, else now += d >> 3 and sets bit 2. The barrel hinge starts
at the animation's −2,047 and heads for 0: **27 easing steps, snapping on the 28th** (−2,047 → −1,792 → … ), plus a step
for the pose record to take the table. So **about 28–29 steps (~1.3 s) from selecting the cannon to the first
possible lock or shot**, for all nine cannons (the gate reads the hinge, not the piece). `?` live: count steps.

Two-legged ACs reach the hinge at exactly 0 through the kneel animation, so their wait is the kneel (8–17 steps from
the fire press) plus a step.

## 5. Aiming in the stance (data: aim tables 3 / 4, entry 0 +0x14)

Format and pose maths: ACR `gen1-models.md` "Aiming" (rest, min, max on x / y / z; per joint rest and weights for a
negative / positive aim, 4.12; the first joint takes its own rotation, not its parent's).

| | Two-legged | Quad | Cat |
|---|---|---|---|
| Table rest x (mount angle) | 1,024 (the kneel's 90°) | **0** (already level) | **0** |
| Up / down range | 342 … 1,478 = **−682 … +454** around rest | **−681 … +454** | **−681 … +454** |
| Left / right range | **±1,365 (±120°)** | **±341 (±30°)** | **±341 (±30°)** |
| Turn joint (y weight 4,096; x 678–1,019) | waist 23 | upper-body root 27 | 20 (19 on weapon-arm cats) |
| Mount x weight | 3,417 / 3,076 | 3,416 / 3,076 | 3,416 / 3,076 |
| Barrel hinge | rest 0, no weights | same | same |
| Left table only: arm | shoulder 25 rest −682 (weights 4,102 / 3,590), elbow 27 rest −910 | 30 / 32, same values | 22 / 24, same values |

So the yaw clamp is the one real difference: a quad / cat cannon can only swing 30° off the body's facing toward the
target (the body turns, not the turret), a two-legged AC's 120°. Up / down splits ~17–25 % on the turn joint and ~75–83 %
on the mount for every family. Two-legged set 5 and 15 hold the left arm a little differently (−568 / −1,251).

While the table is on, the turn joint ignores the body animation's own turn for that joint: a quad's upper body is held
level on the aim while the legs walk (the jump crouch's pitch of joint 27 is replaced too `?` visual check).

## 6. Recoil layer and the hold between shots (code + data)

- **Which cannons**: weapon detail +4 (menu `0x800B9F54`, 24 bytes per part) = **1 (2 on the right) for WC-GN230 and
  WC-IR24 only**; 255 (none) for the other seven, which fire with no body animation.
- **The layer** (entry 0 +0x18, layers 1 / 2; format = a joint list, then a main-animation record):

| Body | Joints | Keys (step: joint turn) |
|---|---|---|
| Two-legged (set 0) | waist 23, mount, hinge, left arm (left layer) | 0: shoulder −456 · 1: waist −227, mount −340 (up ~30°) · 14: back |
| Cat (1–3, 57–62) | 20 | 2: −113 up, ∓56 twist · 14: back |
| Cat, weapon arms (69–71) | 19, mount, hinge | 2: 19 −113, ∓56 · 14: back |
| Quad 45–47, 63–65 | 28 (under root 27) | 1: −113 up, ∓56 twist · 10: back |
| **Quad 6, 40–44** | 28 | **no keys: no motion** |

  Quad sets without motion: XCA-00 with any hand arms (6, 42, 43); XCL-01 with arms group A (AN-101, AN-201,
  AN-D-7001, AN-863-B, AN-25: 40) or AN-3001 / ANKS-1A46J (44); XCH-01 with group A (41). Looks like an unfinished data set on the disc, not a rule.
- **Length** (`0x8004D3F0`, file +0x4320, once a step via `0x80078B50`): layer time += 1; it ends (AC +0x65 = 0xFF)
  when time ≥ **the first u16 of the body record's length table + the layer number**. The table (body record +8 →
  entry 1) holds 7, 15, 15 (quads 7, 11, 11), but the code adds the layer number to the **first value** instead of
  using it as an index, so the layer runs **8 steps (left) / 9 steps (right)** on every body, and the 15 / 11 are
  never read. `code`; effect `?` (live: GN230 left vs right shot rate). The kick's "back" key (step 10 / 14) is
  then never reached; the joints ease back on their own after the layer ends `?`.
- **The hold**: no cannon or gun fires while a layer plays, and the cooldown (fire interval) only starts counting when
  it ends. So GN230's real shot gap = 8 (9 right) + 32 steps, IR24's 8 (9) + 40.
- **Kick**: as `heavy-back-cannons.md` §2.4, for every frame except Human PLUS two-legged in state 0x10. New here: if
  the AC is **turning on the spot** (AC +0x3D = 2 or 3, the quad / cat turn classes), the shot first puts it into the
  drive state (`0x8007D56C`: class 0xB0, animation 0, cross-fade 0x100) so the push can move it.

## 7. When the cannon folds away (code)

The table is cleared (AC +0x7C = −1) at the start of every step and set again only by the cannon routine, so the
barrel eases back to its stowed −2,047 (and the deploy wait starts over) whenever:
- the weapon is switched (two-legged ACs also stand up, `0x8007AC68`);
- a **blade** swing runs (states 0x20 / 0x21 skip the weapon routines, `0x8007ACC4`);
- the weapons-off flag is set (`0x8008F5BC` bit 0x400, `0x8007ACE4`; with it a kneeling AC stands up);
- a two-legged AC is in the air or not kneeling.

A quad in the air keeps it out (§3.1); a cat never folds while the cannon stays selected.

## 8. Muzzle point and the flash bits (code)

- The slot record's +2 / +3 (`stat-block.md`) are a (joint, mesh slot) pair from the layout: for **WC-CN35, WC-GN230
  and WC-IR24 the barrel** (layout bytes 28 / 29 left, 32 / 33 right), for the other cannons **the housing** (26 / 27,
  30 / 31) (menu `0x8009C6C0` left, `0x8009D7B8` right). The fire routine hands them to `0x80070B7C` →
  `0x80052DF4`, which takes the muzzle point and direction from that joint's matrix (`?` which two points of the mesh
  slot). Slot +6 = the housing's mesh slot in all cases.
- AC +0x15C is a bit mask by mesh slot (with AC +0x148 flags and +0x14A–0x14C a colour `?` what it draws): the shot
  sets the muzzle slot's bit (`0x80076510`) and the next step clears it (`0x80076548`); while the cooldown is ≥ 20 the
  housing's bit flips every step (`0x80076568`), < 20 it's cleared (`0x80076584`). Same for every body.

## 9. Master of Arena (data + code)

All quad and cat bodies (entries 0 and 1 of sets 1–3, 6, 40–47, 57–65, 69–71) and every cannon model in them are
**byte-identical** on MoA (checked here). The cannon routine (MoA `0x80081B18`) has the same steps (same checks on
+0x278 = PP +0x280, the hinge bit, 0x22 / 0x23, 0xB0 / 0xC0, +42), and the layer routine (MoA `0x80054DE4`) is
identical, length quirk included. The only body-file differences between the games are in two-legged sets
(`pa-archives.md` §5).

## 10. For Armored-CoreR

Rules to copy (engine-neutral):
1. Quad / cat cannon = level housing over the shoulder + hinge. Selecting the cannon swings the hinge 180° forward
   by easing (1/8 of the gap a step, snap within 64): ~28 steps. No aim, lock or shot until it has snapped.
2. The deploy restarts after a weapon change or a blade swing. Quads keep it out in the air (aim straight, no lock,
   no shot); cats fire in the air.
3. Aim in the stance: body-turn joint yaw clamp ±30° (two-legged ±120°), pitch −682…+454, ~80 % on the mount.
   The shot follows the barrel, so the clamp limits where a shot can go.
4. Recoil layer only for GN230 / IR24: 8 steps left, 9 right, then the cooldown starts. Quad bodies 6 and 40–44 show
   no recoil; 45–47 and 63–65 and all cats tip up ~10° and twist ~5°.
5. Firing while turning on the spot drops the AC into the drive state first.

Where ACR differs today (`src/gen1/acr_gen1_battle.c`, read 2026-12-01): `acr_gen1_stance_ok` gives quads "ready
when on the ground" and cats "always ready", with no deploy wait; in the air a quad's aim table is dropped (the game
keeps it); the blade swing doesn't restart a deploy. Up to the owner whether to match.

## 11. Live checks still open

1. Deploy time: quad (set 6) and cat (set 1) with GN230: switch to it, count steps to the first lock / shot (≈ 28–29).
   Same with WC-ST120 (stub barrel): expected the same wait.
2. Hinge on screen: GN230 on a quad: stowed folded back over the housing, swings forward on selection.
3. Quad jump with the cannon selected: barrel stays out in the air, no lock.
4. Yaw clamp: lock a target 60° off the nose; a two-legged AC's waist turns to it, a quad's upper body stops at 30°,
   and the shell flies along the barrel (misses wide).
5. Recoil: GN230 on quad set 6 (no motion) vs 45 (tips) vs cat; layer length left 8 vs right 9 steps (watch AC +0x65).
6. Blade swing with a cannon selected: barrel folds, and the wait restarts after.
7. What AC +0x15C draws (muzzle flash on the shot step, housing blink while cooldown ≥ 20?).

## Addresses (PP; file offset = address − `0x800490D0`)

| What | Where | File |
|---|---|---|
| Cannon routine | VS `0x800796D4` | 204 +0x30604 |
| Air branch / quad keeps the table | `0x80079758` / `0x80079780` | +0x30688 / +0x306B0 |
| Deploy gate (pose record table, hinge bit) | `0x80079800`–`0x8007988C` | +0x30730 |
| Sight sweep (cannon: turn on y) | `0x80077E84`, angles `0x80078304` | +0x2EDB4, +0x2F234 |
| After the shot (layer, cooldown) | `0x80079E60` | +0x30D90 |
| Two-legged kneel / stand | `0x80079E88`–`0x80079F70` | +0x30DB8 |
| Weapon handler (table reset, switch, blade skip) | `0x8007AC10`–`0x8007AD74` | +0x31B40 |
| Turning → drive state | `0x8007D56C` | +0x3449C |
| Layer step / end | `0x8004D3F0` | +0x4320 |
| Joint easing | `0x80052960` | +0x9890 |
| Flash bits | `0x80076510`–`0x800765A0` | +0x2D440 |
| Slot muzzle pair (left / right back) | menu `0x8009C6C0` / `0x8009D7B8` | 201 +0x535F0 / +0x546E8 |
| Body layouts | menu `0x800BCCD8` | 201 +0x73C08 |
| Weapon detail (+3 table, +4 layer) | menu `0x800B9F54` + 24 × id | 201 +0x70E84 |
| Aim tables / layers / layer lengths | PA entry 0 (+0x14 / +0x18 lists), entry 1 (record +8) | per set |
