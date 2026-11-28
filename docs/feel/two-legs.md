# Two-legged movement, from the game's own code (2026-11-28)

**What this is.** The Gen 2 chat checked its movement port against the game's
own code run in an emulator. This is the same for Gen 1 (Master of Arena
rules), taken further: the whole two-legged movement state machine was run
in the emulator, and Armored-CoreR's sim was changed until both give the
same move and the same facing on every tick.

**It matters because** the earlier audit ("already matches", `movement.md`)
compared measurements. Running the code showed most of the timing was off by
a tick or two, and several rules were missing outright.

**Nothing here has been play-tested.** It builds, every test passes, and the
emulator comparison below is clean.

## How to go back

- **Branch `rollback/pre-two-legs`** is main as it was before this change
  (commit `8eec34c`).
- To undo on main: revert the merge commit of pull request #90 ("Gen 1:
  two-legged movement as the game runs it") with `git revert -m 1 <merge>`, or
  reset main to `rollback/pre-two-legs`.
- Replays and online play: `ACR_REPLAY_RULES` went 12 -> 13. Replays saved
  before this are refused (not played wrongly); both players need the same
  build. Reverting brings 12 back and refuses the 13 ones.
- There is no switch to turn this off in the game. It replaces the rules
  for two-legged ACs on the original pad layout.

## Who gets the new rules

| AC | Ground rules | Air, take-off, landing, walking steps |
| --- | --- | --- |
| Two legs (humanoid, reverse joint), original pad | **new** | **new** |
| Four legs, caterpillar | as before | **new** (shared code) |
| Any legs on the modern control layout | as before | **new** (shared code) |

Four legs and caterpillars run a second set of handlers in the game
(`0x80085D40`); that set has not been run in the emulator yet.

## What changed, in play terms

**The pad is read when a step ends, not every tick.** A standing AC "steps"
every 2 ticks; a walking AC finishes the step it is on. So everything starts
1-2 ticks after the press, and a walking AC takes its step to the end after
you let go or change direction.

**Walking**

- The first step comes on the tick after the stand check.
- Changing direction between two walk loops keeps the animation frame;
  starts within the forward family (forward, forward-left, forward-right)
  or the back family keep it too; any other change starts the new walk from
  its first frame.
- The step's distance is turned by the facing *at the moment the step was
  loaded* and rounded down, which gives the game's 1-unit wobble by
  direction.
- A walking step is not cut to 75 units a tick (heavy weapon-arm legs take
  99 in one frame).

**Turning**

- Turning on the spot is its own state: entered at a stand check, starting
  from zero, and it **stops at once** when let go. The booster is ignored
  while turning on the spot.
- Turning while moving (walking, boosting, sliding, in the air) **winds
  down** by the turn acceleration a tick after you let go. This is the one
  players will feel most: aim overshoots unless you let go early.
- Starting a walk or a jump from a stand zeroes the turn.
- No turning during the landing animation.

**Ground boost**

- It starts **only from a walk**: booster held when a walk step ends, in the
  walk's direction, at that step's own pace. Booster + direction from a
  stand therefore walks one step and then boosts. It never jumps.
- **The jump needs the booster alone**: no direction and no turn held.
- While the booster is held the stick steers in 8 directions.
- Direction let go, booster still held: 5 more ticks of boost, then a slide;
  no jump until the booster has been let go once. A direction again resumes
  the boost.
- Booster let go: the boost **carries on by itself for 6 ticks** (free),
  then slides, braking by the boost acceleration a tick, and stops below 21
  on both axes.
- **Boost hop**: press the booster again while still boosting or sliding ->
  into the air at a quarter of the top rise speed, keeping the ground speed.
- A one-tick booster tap while walking gives the full short dash.
- Energy: half the rise cost a tick while the booster is held in a boost or
  its slide; the carry-on ticks are free; the hop tick costs a rise tick.

**Jump**

- The take-off is the jump animation's own movement for its whole length
  (default AC: 7 still frames, 2 rising). The pad is not read during it
  (turning is allowed).
- The flight then starts at the animation's last pace on all three axes, so
  weapon-arm legs get about twice the kick plus a little forward speed.
- The air code never lets the upward speed exceed the booster's top rise
  speed, so a weak booster cuts a strong kick.

**Air**

- Steering uses the direction read at the last state check (every 1-2
  ticks), so a new direction takes a moment.
- The speed limit goes through the game's own square root table, so top
  speed wobbles by a few units instead of sitting exactly on the number.

**Landing**

- The fall speed that decides soft or hard (4,481) is the one the last move
  was loaded with.
- A slow fall's last move covers 2 ticks and both are played, with sideways
  drift and turning, before the landing animation starts.
- A landing lasts its animation rounded down to an even number of ticks
  (default hard landing 13 -> 12).
- A soft landing can only be cut short at its 2-tick checks.
- After a soft landing that played out, the first stand check ignores the
  booster alone (no instant re-jump).

## Addresses (Master of Arena, VS engine = FDAT.T entry 209 at 0x80050DD8)

| Routine | Address |
| --- | --- |
| Per-tick driver | `0x8007DAC8` |
| Pad decider (AC +0x5C) | `0x80085180` |
| State picker (AC +0x58) | `0x8008389C` |
| Stand / walk + take-off handlers | `0x8007DD60` / `0x8007DE50` |
| Spot-turn handlers | `0x8007E2AC`, `0x8007E3B0` |
| Moving-turn helper | `0x8007DC80` |
| Ground boost handler | `0x8007F7BC` |
| Air handler | `0x8007FBAC` |
| State installers: walk / ground / air | `0x8007A9E0` / `0x8007B60C` / `0x8007B8B0` |
| Step cap, root-span loader, stepper init | `0x80054124`, `0x800542D4`, `0x800135DC` |
| Square root (table `0x800389A8`) | `0x80028E74` |
| Limit + slow | `0x80014790` |
| Energy routine | `0x80082D90`-`0x80082F68` |
| Two-legged setup (four legs / caterpillar: `0x800875C8`) | `0x80085688` |

ACG1PLUS was checked first, as the project asks: its mapping
(`docs/research/mapping/battle-system.md`, `feel-diff.md`) has these routines
named and says all five fight engines share the movement code; the tick-level
rules above were not in it.

## How it was checked

`tools/gen1/` (see its README) loads the engine from **your own disc files**
into a MIPS emulator, stands one AC on a flat floor and feeds it a pad
script; `acr_gen1_trace` runs the same script through the sim.

| Check | Size | Result |
| --- | --- | --- |
| 41 named scripts x 48 two-legged animation sets | 1,968 runs | same move and facing every tick |
| Random scripts, mixed sets | 2,300 scripts, about 391,000 ticks | 0 with a difference |
| Made-up animation set (in the test suite, no disc) | 65 scripts, 6,105 ticks | 0 differ |

The last row is the `gen1_moves` test: `tests/data/gen1_moves/golden.txt`
records what the game's code does with an invented animation set, and the
test holds the sim to it on every build.

## Other code that had to follow

- **Poses**: the boost pose is the boost's own direction (also during the
  carry-on); the slide shows the brake pose.
- **Cannon kneel**: not while boosting or sliding.
- **Sound**: the booster sounds during the carry-on ticks too.
- **Opponents (utility AI)**: lets go of the turn for a jump.
- **Motion import**: `header = [a, b]` of each animation is now read (the
  most one span may move when it is entered between keys).
- **Tests**: the scripted "average player" in the AI ladder test now lets go
  of a turn early (half the wind-down). With that the ladder reads as
  before: Phantasma ranks 49/40/30/20/10/1 win 0/0/1/8/10/10 of 10 (before:
  0/0/3/7/10/10).

## Still open

1. **Four legs and caterpillars** on the ground: the second handler family,
   not run in the emulator yet.
2. **Walking off a ledge** (the game carries twice the walk pace into the
   fall): not ported.
3. **Walls and slopes**: the emulator used a flat floor only.
4. **Energy**: the energy routine was read, not run in the emulator.
5. **Opponents never jump from a stand now.** The original-AI port always
   adds a direction to a ground boost (its own shim), which used to jump
   from a stand and now dashes. It still gets airborne through boost hops.
   What the real opponents press needs checking against the game's AI code.
6. **Walk animations of different timings in one family**: the made-up set
   showed the frame-keeping rule is not matched when two walks of a family
   have different key frames. No set on the disc does that.
7. **Modern controls** keep the old ground rules on purpose (they were tuned
   by feel); they could be rebuilt on top of these.
