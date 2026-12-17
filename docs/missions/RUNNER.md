# Missions played from specs (the mission runner)

Since 2026-11-30 a Master of Arena mission can be played from a **spec**: the mission written down as data
(objectives, triggers, spawns, win and fail, scripted moments) instead of rules typed into the engine.
**Eliminate Fugitive (MoA 0)**, **Defend Submarine (MoA 1, chat 4i)**, **Destroy Berserk MTs (MoA 2, chat 4b)**,
**Assist MTs (MoA 12, chat 4c)** and **Destroy Giant Tank (MoA 15)** play this way. The other 15 still use their
hand-written rules in `src/gen1/acr_gen1_mission.c` until their specs are filled in (plan: Project doc `claude/moa-missions-acr-plan.md`). Play-test checklists: `PLAYTEST-mNN.md` here.

## Where things are

| What | Where |
|---|---|
| The specs (research, not game data) | `data/missions/moa/moa-mNN.json`, copied from ACG1PLUS `docs/research/missions/moa/specs/` (main since PR #49). Built into the program by `cmake/acr_embed_specs.cmake`. |
| The format | ACG1PLUS `docs/research/missions/moa/mission-spec.md` (`acg1-mission-spec/1`) |
| Reader + runner | `src/gen1/acr_gen1_mspec.{h,c}` (JSON read with the vendored `src/third_party/jsmn`, MIT) |
| Unit kinds (enemy behaviour) | `src/gen1/acr_gen1_battle.c`, "Unit kinds from mission specs" (`k_kind_rules`) |
| Game data the specs point at | the player's import: `stages/MM/objects.toml` (placements), `gimmicks.txt` (doors, breakables), **`sections.txt`** (map sections, new), `missions/radio-moa.txt` (radio lines), `missions/radio-ticks-moa.txt` (how long each stays, chat 4f) |
| Checker | `acr-mspec-check` (`tools/missions/acr_mspec_check.c`): lists what each spec needs that the runner can't play yet. Also a test (`ctest -R mspec_check`). |
| Tests | `tests/test_gen1_mspec.c` (made-up maps, no game data) |

A spec is played when its `"detail"` is `"full"`. Switch with the environment variable `ACR_MISSION_SPECS`:
`all` plays the outlines too (for testing them), `off` plays none (the old rules everywhere).

## What the runner does (every mission)

- **Start sequence:** ticks 0-35 the fight is frozen (no pilot input, no enemy), COM line 151 ("Combat system
  engaged"), sound 35 at tick 22. "Control" = tick 36. A spec with `"start_sequence": false` (missions 3, 5, 13,
  14 and 19 never call the start routine `0x8009105C`) has none of it: control from tick 0.
- **Who exists:** placements 4-63 wait. Flag `0x40` ones wait for a `spawn` action (or a skipped cutscene that
  takes them); the rest appear when their **map section is active**: the player's section plus the sections
  linked to it (read from the missions engine, see `acr_gen1_mspec.h`). Four placements are checked a tick, as the
  game. Without `sections.txt` (an old import) everything appears at the start.
- **Events:** every tick each event's condition is checked; when it holds its actions run in order. Once an
  ending is requested no more events run, and the mission ends 100 ticks later.
- **Cutscenes are skipped**, but the placements they take are made at once, their radio lines are said, their
  map section commands are sent, their `moves` put each unit where its last move ends, and what their own hook
  does (`hook_does`) happens at once (chat 4q, owner's choice). When a skipped cutscene with radio lines is
  followed in the same step by a ranked COM line (m10's win: COM 153 in box 200), the rest of that step waits,
  the fight held, until the cutscene's lines have shown (owner's choice, 2026-12-04): otherwise the COM line's
  rank would clear them at once. On the disc the lines show over the film. A move of placement 0 puts the player there
  (m18: past door 68, which the film then shuts; co-op partners 600 to the side each).
- **"Everything destroyed"** counts placements 4-63 made or not; one the import couldn't make (no model, not on a
  floor) counts as destroyed.
- **Damage:** in any disc mission, hits on the player cost half a VS hit (the missions engine keeps AP in
  quarters and takes damage x 2; VS takes x 4). VS fights are unchanged. ACR's own P4 mission is unchanged.
- **Thinking:** every mission enemy thinks once every 16 ticks, in turn by its slot (the map 6 MT too, now).
- **Radio lines** show on the HUD (the game's words from your disc, markup removed), one at a time, each for as
  long as the game keeps its box up; lines said meanwhile wait their turn (see "Radio" below). Sounds and music are
  logged only (see "Not done"); fades are drawn as a full-screen black or white wash (2026-12-07).

## Unit kinds played so far

Every number below was read on the Master of Arena disc; the routine it comes from is named in the comments of
`k_kind_rules` (`src/gen1/acr_gen1_battle.c`) and in ACG1PLUS `enemy-units.md`.

| Kind | Brain | Rules |
|---|---|---|
| `prop` | none | no weapons |
| `mt-short` (m0, m9) | `ACR_GEN1_BRAIN_MT_SHORT` | target: the nearest enemy at any distance; closes in beyond 2,000; else a weighted pick of 8 commands; flies straight along its facing at 31 a tick; stopped by a wall it decides again at once; 5 shots one every 2 ticks, then a wait of 11-18 that counts twice as fast on aim (5-9 aimed ticks); no sight-line test |
| `mt-short-b` (m2) | `ACR_GEN1_BRAIN_MT_SHORT` | the same think and movement with 2,500 and a goal offset of +-4,000; gun covers +-1,024 of its facing; 10 shots one every 3 ticks, then 0-7 ticks; wait and burst only run on aim. Stopped by a wall: half the time it heads for its target again with a new goal. With no floor under it, it is removed at once, without an explosion (destroyed for the mission) |
| `cannon-20000` (m15, m1) | `ACR_GEN1_BRAIN_CANNON` | m15 type 1: wakes within 7,500, seeking shell (missile row 5), 1 shot then 30 aimed ticks; m15 type 3: wakes within 10,000, sight line every 10 ticks, 1 shot then 120 ticks (counted aimed or not), none in its first 120; **m1 type 2**: wakes within 10,000 through mission 1's picker, turns 16, sight line every 10 ticks (it passes breakable structures and its own ship), 1 shot then 60 ticks (counted aimed or not); destroyed, it leaves its wreck |
| `launcher` (m15, m1) | `ACR_GEN1_BRAIN_LAUNCHER` | target within 12,500: 4 seeking missiles (row 4) 8 ticks apart, then 200 ticks; first volley after 200; **m1 type 3**: 6 missiles a volley, mission 1's picker, leaves its wreck |
| `heli-gun-bomb` (m1) | `ACR_GEN1_BRAIN_FLYER` | flies 60 a tick, 1,500-2,500 above the floor or the sea; mission 1's picker; gun: a shot every tick in 20-shot bursts; the drop: armed, it faces its target for 50 ticks, then 8 bombs that fall (direct hits only). Comes back from its placement when destroyed (flag 0x10). Details: "Piece 1, the helicopter" below |
| `aim-marker` (m1) | none | no body: nothing hits, locks or sees it. The player's side; it is what mission 1's enemies aim at to hit the submarine |
| `mt-7000` (m12, m6, m13, m16) | the platform MT brain | decides every 16 ticks: walks in beyond 1,250, backs off inside 500, between them a dice of 80; a blocked step is swapped for its opposite; gun: range 7,000, 8% a tick to start a 3-shot burst, sight line; **energy shots** (see the audit) |
| `turret-burst` (m5 type 1) | `ACR_GEN1_BRAIN_CANNON` | awake while a target is within 5,000 (asleep: nothing runs), sight 10,000, pitch -768..+256, turns 16; 5 shots one every 2 ticks, a cycle of 12; no sight-line test; shot 900 / 10,000 |
| `turret-single` (m5 type 2) | `ACR_GEN1_BRAIN_CANNON` | as above, pitch -512..+256; sight line every 10 ticks; 1 shot, then 60 ticks (counted aimed or not). Its shot is a kind that isn't decoded: a plain shot at 900 stands in |
| `flyer-indoor` (m10 type 1; m9 type 2) | `ACR_GEN1_BRAIN_FLYER` | the helicopter's flying frame (60 a tick, the same push and brake), its own distances (always at you beyond 10,000; else half the time keeps going, beyond 4,000 at you, inside 1,000 away) and move table; **hovers 128-384 above the floor** (the player's height over no floor), climbing at most 20 a tick, with the disc's swing of a few hundred; the engine's picker at any distance. Two modes, a coin flip every 101 ticks: **gun** (box 10,000, +-512 both ways, turns 32; 5 shots one every 2 ticks, then wait 10 counting twice on aim; plain shot 900 / 10,000) and **energy** (faces the player at once, the same box turning its whole body; 3 shots, then wait 30; speed 720, range 10,000: the player's B shot row 6 on the disc, a plain shot stands in). Details: "Mission 10 is full" below |
| `hover-gun-shell` (m4 type 1) | `ACR_GEN1_BRAIN_FLYER` | the helicopter's flying frame (the same push, brake, goal roll and move table) at **120 a tick**; its own distances (always at you beyond 5,000; else half the time keeps going, beyond 2,500 at you, inside 500 away); **held 200 above the floor** (it closes 1/64 of the gap a tick, so it follows the ground); the engine's picker at any distance. **Gun**: box 4,000, level to 512 below, +-1,024, turns 32; 20 shots one a tick, then 2 aimed ticks (plain shot 900 / 4,000, the placement's first pair). **Shell**: every tick you are in its shell box (10,000, level to 512 below, +-256) takes 1 off the gun's counter; at 0 one shell 2 ticks later (plain shot 900 / 4,000, the placement's **second** pair; its own look isn't drawn), no gun meanwhile. Details: "Mission 4 is full" below |
| `turret-b` (m8 type 2; m10) | `ACR_GEN1_BRAIN_CANNON` | its range is the placement's own value (word 15, `acr_gen1_unit.arg`: m8 8,000, m10 5,000): awake within half of it, aim box and shot reach the whole of it; pitch -708..+1,024, yaw +-2,048, turns 32 (16 back); sight line every 10 ticks; 1 shot, then 30 ticks (counted aimed or not), none in its first 20; plain shot at 700 (record `0x800A81B4`). With no value it never wakes |

The aim box (range, up / down, left / right off the unit's facing) and the gun's turn rate are per kind in
`k_kind_rules`. A gun is "on aim" when the target is in the box and the gun reached it this tick (its turn was
less than a full step). A burst stops while the gun is off its target and carries on when it is back.
Distances are real ones (the game's target picker uses doubled numbers; already halved).

## Audit, chat 4b (2026-11-30)

Chat 4 called one guess "the game's code" (the Raven rule, fixed in PR #171), so everything it wrote was checked
against its source: the routine on the MoA-US disc (addresses below; FDAT 5n for mission n, engine FDAT 207) or a
line in a research doc. "Fixed" = Armored-CoreR now does what the source says.

| # | What was claimed | What ACR did | What the source says | Result |
|---|---|---|---|---|
| a1 | `mt-7000` fire rule "checked line by line" | 2,622 / 32,768 a tick to start a burst, 328 skip the sight line, 3 shots | m12 per tick `0x800A20A8`: the same numbers (`0xA3E`, `0x148`, counter 6) | OK |
| a2 | its shot | solid | **energy** unless object byte +0x104 is 2 (m12 `0x800A2178`). +0x104 is the placement's byte 0x1E (engine `0x8007EC18` copies record +0x22..+0x2B to object +0x104..+0x10D) and it is 0 on every MoA light MT | **fixed** |
| a3 | how often it decides | every 16 ticks, but only after a 24-tick "step" of ours ran out (about every 32) | every 16 ticks: its +0x4B gate is set to 1 when it is made (m12 `0x800A2694`) and never written again | **fixed** |
| a4 | its decision numbers | 1,250 / 500, dice of 80 (6 forward, 2 each for six directions, 4 each for the turns, 52 nothing) | m12 think `0x800A2290`: the same | OK |
| a5 | "a step that meets a wall is turned around" (listed as a stand-in) | swaps the command for its opposite | that is the game's rule: the walk routines send message 5 when a move comes up short (engine `0x8007ACC4`), and the think swaps 1-6, 2-8, 3-7, 4-5 on it (m12 `0x800A2304`) | OK, no longer a stand-in |
| a6 | "a hit turns the step around" (older code, not chat 4's) | swaps the command when it is hit | not found: the hit routine (m12 `0x800A24B4`) only staggers it when the hit has impact | **still a guess**, left as it was |
| a7 | messages 1 and 2 (1 time in 3: forward or back) | not played | m12 `0x800A237C`; sent by the missions engine to the player's first lock entry after a gun trigger (1, `0x80082D54`) or a missile launch (2, `0x80083338`) (chat 4n) | not played |
| a8 | the four missions' type really is that MT | specs: 6:2, 12:1, 13:3, 16:2 | `enemy-units.md` section 5: model 181, the same routines in all four. m6 type 1 is `big-mt` (its own kind, not played yet). **m12 type 2, the allies, is also listed `mt-7000` but its think is a different routine (`0x800A3378`) that nobody has read** | OK for the four; the allies are open |
| b | `mt-short-b`: 10 shots one every 3 ticks, 0-7 wait on aim, first burst after 10 | as claimed, but a burst ran on while the gun was off its target; "wakes within 4,000"; its body faced its target and it side-stepped | m2 per tick `0x800A19B8`: the numbers are right; nothing runs off aim. Think `0x800A1B7C`: the target is the nearest enemy at any distance. Movement `0x800A1608`: the body turns toward its goal plus the command's angle and it flies straight along its facing; the goal is the target's position now plus an offset rolled at every think | numbers OK; burst, range, facing and goal **fixed** |
| c | `turret-burst`: 5 shots, cycle 12, no sight line, wakes at 5,000 | as claimed; "on aim" within 32 | m5 per tick `0x800A17D0`, think `0x800A1934`: right. On aim = this tick's turn under the gun's step, 16 (`0x800A1728`); asleep nothing runs (+0x84) | numbers OK; aim test and sleep **fixed** |
| d | `turret-single`: 1 shot every 60 ticks, sight line, wakes at 5,000; not mixed with the common turret's 30 | 60, sight line every 10 | m5 per tick `0x800A1C18`: right (the "30" belongs to `turret-b`, m8 / m10). Its shot record `0x800A9BA8` is class 7 with speed 0: "shot 900" was not a reading | OK; the shot is now marked a **stand-in** |
| e | event points: map block 9 = file chunk 10, classes block 8 = chunk 9; box = position + signed bytes x 256 | reads 128 records of 32 bytes and 24-byte classes; low corner bytes 0-2, high corner bytes 3-5, 16-bit | ACG1PLUS `missions.md` "Event points" / "Point classes" (same sizes and offsets); the box rule in code: m10 builds its exit box at `0x800A3AB4`-`0x800A3B4C` from bytes +0x22..+0x24 (low) and +0x25..+0x27 (high) x 256 and stores it as 16-bit values | OK |
| f | chat 3: mission damage halved; one think in 16 by slot; picker distances doubled | as claimed | engine `0x8007AF40` (damage x 2 for the player, VS x 4); `0x8007F5F0`-`0x8007F654` (think to slot = step counter mod 16); `0x8007931C` (halves x and z, compares with limit / 4) | OK |
| g1 | `mt-short` "wakes within 4,000" (chat 3) | no target beyond 4,000 | m0 think `0x800A1C60`: picker limit `0x7FFFFFFF`, any distance (4,000 is its gun's range) | **fixed** |
| g2 | `mt-short` command weights "a reading of the bytes" | tables in file order | the jump table at module `0x800A0F30` picks them: commands 0-8 use tables 0, 1, 3, 4, 5, 6, 2, 7, 8 | **fixed** |
| g3 | `mt-short` waits 11-18 ticks after a burst | 11-18 | the wait loses 2 a tick on aim (m0 `0x800A1AFC` and `0x800A1BB0`): 5-9 aimed ticks | **fixed** |
| g4 | m15 heavy guns: wait "only on aim" | on aim | counted every tick (m15 `0x800A2200`); asleep nothing runs | **fixed** |
| g5 | m15 main guns | first shot at once | made with a wait of 30 aimed ticks (m15 `0x800A1AAC`) | **fixed** |
| g6 | m1 cannon (not played yet) | turns 32, no sight line, wait on aim | `enemy-units.md` 8a: turns 16, sight line every 10 ticks, wait counted every tick | numbers **fixed** |

Found on the way (for chat 5): `turret-b`'s range (object +0x104) is the placement's word at disc +0x1E:
**8,000 in mission 8, 5,000 in mission 10**. It is in `objects.toml` already (`raw` word 15) and on each unit as
`arg`. The same copy fills +0x106 (`arg2`): the map point (m15) or placement (m1) a destroyed gun turns into its wreck.

## Using a point: pickups (chat 4b)

The hidden parts of missions 2 (HD-HELM), 8 (WX-ED2) and 12 (P/CV), and mission 9's container. Read on the disc
first (addresses in `src/gen1/acr_gen1_mspec.h`, "Using a point", and ACG1PLUS `mission-spec.md` section 3.7):

- **How:** press the **blade button** while standing in front of it. The game checks for something to use before
  it swings the blade, so no blade is needed and using something costs no swing. In reach = a spot 250 ahead of
  the AC, 200 wide, up to 575 above its feet, against the point's own size.
- **What happens:** the point's line shows on the radio ("AC Head part acquired"), and **the part is yours from
  that moment**, whatever happens to the mission afterwards: the missions engine adds it to the inventory at once
  and has no code that takes it back. (That the hub doesn't undo it after a failed mission is the one guess here:
  ACG1PLUS live test 106.) Mission 9's container shows "Battle over" and completes the mission.
- **When it isn't there:** a hidden part's point is removed as the mission loads if you already own the part or
  the shop offers it. The log says so (`mission spec: the hidden part at point 4 isn't here`).
- **What it looks like:** the part itself lying on the ground, turning slowly, a little larger than real
  (1.3x) so it is easy to spot (owner, 2026-12-02; the disc's own look isn't read). `ACR_SHOW_POINTS=1` still
  adds a green glow at every point you can use.

In a spec: `{"point": 4, "role": "pickup", "once": true, "do": [{"message": 165}, {"give_part": 12}]}` under
`points`, or the condition `{"point_used": p}` in any event. `acr-mspec-check` lists each mission's pickups.
The platform gives the part (`ACR_MSO_GIVE_PART` -> `acr_gen1_owned_part` -> the garage, saved at once) and applies
the "isn't there" rule (`mission_hidden_parts` in `main.c`).

## The mission's hook, respawning placements, watcher points (chat 4b)

Read on the disc first (addresses in `src/gen1/acr_gen1_mspec.h` and `acr_gen1_gimmick.h`):

- **Breakables carry an event** that runs when they break (the same five bytes event points carry). The importer
  now writes all of it (`breakable` lines in `gimmicks.txt`; **old imports refresh themselves on the next start**).
  Kind 1 shows a line and **unlocks** doors; kind 9 **calls the mission's hook** with a number; kind 10 shows a
  line and commands doors.
- **`{"hook_event": n}`** holds once the hook was called with n. Mission 2: the production line (section 143)
  calls it with 0 when it breaks. (Missions 7 and 13 call it from route ends: their vehicles aren't played yet.)
- **Respawning placements** (flag 0x10; mission 2's 9-12): destroyed, they are made again at their placement
  with full AP while their map section is active, so "everything destroyed" can't hold. `respawn_off` clears the
  flag: the next death is final.
- **Watcher points** (class 0xF4): a point that removes itself once the map sections (or points) it watches are
  gone; `point_gone` sees it. Mission 2 has three (on the production line and the two gate locks) that its code
  never tests; mission 3 uses them.

**Two corrections that change Eliminate Fugitive (mission 0) a little:**
1. *Breaking the gate's control device unlocks the gates; it doesn't open them.* The game shows "Gate lock
   unlocked." and the gates stay shut until you **use** them (blade button in front of the gate). We had them
   slide open for good by themselves, with no line: a misreading of the event's bytes (the "2" is how many doors
   to unlock, not a door command). Disc: dispatcher `0x80090990`.
2. *Using a door needs no blade.* The blade button's press itself is the "use" (it comes before the swing,
   `0x800849A4`). We only reached doors when a blade swing started, so an AC without a blade could not open one.
   Which uses take the press away from the blade is read for points; for doors it is taken as "whenever a door
   reacted" (a guess).

Also fixed: the spec reader dropped the values of `respawn_off` and `section_command` (they did nothing).

## Radio (chat 4f, 2026-12-02)

Read on the MoA disc, missions engine FDAT 207 and the boot program `SLUS_010.30`. **Chat 4e's "no queue" was a
misreading: the game queues.**

- **Eight boxes in a ring** (`0x800AE5D8`, 8 x 0x14: +0x0C flags, +0x0D rank, +0x10 text; +0xA0 the next free
  box, +0xA4 the one on screen). `say(flags, rank, line)` = `0x80058B1C` -> layout `0x800588A8` -> `0x80058770`.
- **A new line is dropped** when the next free box is taken (8 waiting), or when any box holds the same line or a
  higher rank (`0x800587A4`..`0x800587D4`). Otherwise it waits behind the others.
- **A line with a rank above 0 clears every box of a lower rank**, the one on screen too, and the rest move up
  (`0x80058578`). Only the end's COM lines use a rank (200: "Battle over", "Mission failed"); every other call
  passes 0, **the start's "Combat system engaged" too** (`0x800910EC`..`0x80091104`; ACR used 200 before).
- **How long a line stays** (box updater `0x800592BC`, once a tick from the frame routine `0x80068980`):
  opens in 4 ticks (`0x800593A8`); types one letter a tick (`0x800594D8` with the drawer `0x80058C4C`: letters
  are the bytes 0x80 and up, 0xF0 and up two bytes each; `W`n waits n ticks); holds at least 31 ticks
  (`0x8005954C`, counter to 30), longer while its voice plays (`0x80059570`: XA state `0x80044209` (plays once) and `0x8004420A` (0 = playing));
  closes in 4 (`0x8005959C`); then the next line opens. **Life = max(letters + 41, voice + 5) ticks.**
- **The voice**: the first `X`n (radio, XA id 64 + n) or `V`n (COM, XA 176 + 64 x voice type + n; ACR's lines
  are block 4 = type 0) after the layout codes. Its length is in the boot program's XA table (`0x80036C74`,
  23 records of 16 u16 + a CD position): low 12 bits x 6 vertical blanks (set at `0x80053C84`, checked at
  `0x80053B28`; the clock `0x80043C74` counts vertical blanks, handler `0x800166A0` on root counter 3). Bit 15 =
  plays once (voices); music (bit 15 clear) loops and doesn't hold a box. A tick is 715 scanlines, a vertical
  blank 263, so ticks = blanks x 263 / 715.
- **In ACR:** the importer writes `missions/radio-ticks-moa.txt` (`<n> <ticks>`, all 250 lines; needs the boot
  program, which the launcher's install now keeps); `acr_gen1_mspec.line_ticks`; `say()` in `acr_gen1_mspec.c`.
  `radio_showing n` = line n's box is up (opening to closing), `radio_idle` = no box up and none waiting.
  Examples: COM 151 (start) 65 ticks, COM 157 (out of area) 74, radio 3 (Lana's first line) 108.

## Stand-ins (guesses to check in play)

- Muzzles are the front of the unit's body, 2/3 up (the muzzle joints aren't read). Shots from a spec unit
  ignore walls for their first 800 units (missiles: 20 ticks) so the giant tank's guns can fire out of its hull.
- The pod's missiles leave 67 degrees up and fly straight along their heading (the missile stepper isn't read).
  From straight in front of the tank they hit the tank's own front; from behind and the sides they reach you.
- The heavy guns' shot (class 7) isn't decoded: a plain shot at 700 a tick stands in.
- The drones' left / right may be swapped (ACG1PLUS live tests 89, 103); it only swaps mirror-image commands.
- A drone doesn't leave its floor (the game's floor-follow isn't read), so mission 2's "no floor: removed" rule
  only fires where a drone is placed off a floor or its floor goes.
- The light MT turns its step around when it is hit (audit a6): not found on the disc.
- `turret-single`'s and the m15 heavy guns' shot (a kind that isn't decoded) is a plain shot.
- The fixed guns turn their gun, not their whole body as on the disc (the look only).
- The target picker doesn't share targets out between team-mates as the engine's does (`0x8007931C`).
- A unit's slot (for its think tick) is its number in the fight.
- Radio: the voice is counted from the moment its box opens; the disc's CD seek before the voice starts isn't
  counted (a line may stay a few ticks longer on the PS1). Imports without `radio-ticks-moa.txt` (or without the
  boot program) give every line about 3 seconds.
- Smoke and burn on units (chat 4e): your WR-RS7 makes a unit smoke, your WG-FGI-00 sets it burning (100 steps of
  1/16 of the hit, no defence). No enemy carries either in MoA's missions.
- Sounds and music are logged only (fades are drawn since 2026-12-07); **parts are given** (pickups) and **Ravens are hidden** (PR #171).
- Wrecks that keep smoking (m15) are drawn as a grey puff every 8 ticks (matched by eye).
- m14's streaks (chat 4q): the game's have no shooter and can hit anything; ACR's shots need one, so they count as
  Hercules's (the first enemy placement): they pass the enemy's own units. They are drawn as plain enemy shots
  (the AW-XC65 look isn't drawn) and fly straight (the D row's spread, mask 32, isn't played). They aim at the
  player's middle, not the feet as the game does, because ACR's hit test looks at one point only. Owner's choice,
  2026-12-03.

## Not done (for chat 4)

`acr-mspec-check` lists the gaps per spec. Besides those:

- **Kinds:** `enemy-ac` (14 missions; `enemy-ac.md` §10 describes the record player; **the work list is "Enemy
  ACs: what to build" at the end**), `big-mt`,
  `turret-b` (its range is a placement field nobody has traced: ACG1PLUS live test 101), `drone-missile`, `emitter-3`, `vehicle` (routes), and
  the last other flyer (`flyer-gun-missile`; `flyer-indoor` is played since chat 4s, `hover-gun-shell` since 4u; the
  helicopter's flyer brain, chat 4h, is the base for them). Until a kind is played, its units keep the old MT / turret brain.
- **Conditions:** all of the format's are played. `hook_event` only has callers in mission 2 so far (missions 7
  and 13 call the hook from route ends: the vehicles aren't played).
- **Actions:** `keep_alive`.
- **Solid props** (event points of classes 0x2C-0x2E; mission 2 has eight, missions 12 and 14 some): things that
  pop with an effect when something bumps into them. Not imported, not drawn, not solid here.
- **Spawning by trigger zone** (placement flag bit 0): treated as spawning by section.
- The pause dialog's quit.
- **Done (chat 4e): out of area.** Area boxes = event points of class 249. Each sets its bit
  while you're inside (box number = the point's byte 6); inside box 0 but outside boxes 1 and 2 is out of
  area: COM 157 and the mission fails (`0x80052604`, `0x8005273C`, m2 `0x800A3408`). Outside box 0 is never
  out of area (m2's factory floor). **Corrected in chat 4g:** ten missions have the boxes (1-8, 13, 15: the same
  routine in each module), and the corners are 16-bit sums that can wrap round. Mission 8's outer box is not empty
  after all, so **mission 8 can end out of area**; mission 1's outer box only works with the wrap. A mission's own
  rule is tested first (the pass order `0x80052608` hook, `0x80052610` boxes, `0x8005273C` test), so mission 1's
  sea ends with COM 158, not "Out of area".
- Shot-proof objects (+0x32 value 4, skipped by the shot sweep `0x8007A310`): only mission 3 sets it
  (`0x800A21B4` / `0x800A21F0`), on an object that rises while it is set (its cannon `guess`).
- **Sounds and music:** the missions engine's sound and music numbers aren't matched to the import's sounds yet
  (logged as `mission spec: sound 35`, `music 39`).
- The final boss's own routines (m19); the enemy-AC shot tables. (Mission 1's own target picker: done in chat 4h.)

## Mission 12 and target sharing (chat 4c, 2026-12-01)
- **Allied MT** (12:2): the light MT's code (state, think, per step, gun, hit, command table all identical) with
  team 4 and its own picker `0x800A2718` that excludes "team 5" instead of its own team; nothing is ever team 5,
  so on the disc an ally goes for the nearest machine of any side, the player included. MoA shots have no sides
  either (sweep `0x8007A310` skips only the shooter). **ACR keeps sides** (owner decision): allies are battle team
  0 and use `mt-7000` like the enemies. Source: ACG1PLUS `enemy-units.md` §2, §8c-ally.
- **`unit_pick`** = the engine picker `0x8007931C` with its sharing: half-distance × (1 + team-mates already on that
  target) ÷ team-mates, when there are two or more. Team-mates = active units of the same side (enemy ACs will
  count once the enemy-AC player exists).
- **Light MT target**: picked when it thinks (its think calls the picker first, m12 `0x800A22B8`) or when it has
  none / it is gone (stand-in: the disc keeps the old pointer until the next think).
- **Mission 12's timing**: line 101 at `ticks_after_control` 20 (M+0x12 is 0 on the release tick and +1 at the end
  of every pass, `0x800527D4`); lost: line 59 nineteen ticks after the event, then `radio_idle` → 158 + failed;
  once lost, the win can't fire (the hook stops checking the targets).
- Real-map check (sandbox, not committed): 9 units, sides right; with the player idle the enemies beat the allies
  (2 lost after ~18-20 s, the third ~75 s); win and fail run as above. The sandbox harness gives units the
  turret brain unless told they walk (the game does that from the model's animations, `demo_units.c`).

## Why the other missions aren't full yet (m12 is full since chat 4c, m1 since chat 4i, m11 since 4m, m14 since 4q, m8 since 4r, m10 since 4s, m18 since 4t, m4 since 4u, m17 and m9 since 4v)

| Mission | What it still needs |
|---|---|
| m5 | `drone-missile`, an enemy AC |
| m13 | route vehicles (they call the hook), a flyer |
| m3 | flyers and enemy ACs (`flyer-indoor`, m9's flyer, is played since chat 4s; `hover-gun-shell` since 4u) |
| m6, m7, m16, m19 | enemy ACs (m6 `big-mt`, m7 a vehicle and `emitter-3`) |

## Adding a mission (chat 4)

1. In ACG1PLUS, finish the spec (`detail: "full"`): every event, condition and action from its module read, and
   every unit given a kind. Check it with `moa_spec_check.py --data OUT`.
2. Copy it to `data/missions/moa/` here. Run `acr-mspec-check`: anything listed (not "cosmetic") has to be
   added to the runner first: a kind in `k_kind_rules` + its brain, a condition in `cond()`, an action in
   `run_action()` (`acr_gen1_mspec.c`).
3. Add a test with a made-up map to `tests/test_gen1_mspec.c` (no game data in tests): its win path and at least
   one fail path.
4. The map's hand-written case in `acr_gen1_mission.c` no longer runs once the spec is `full`; it stays as the
   fallback for `ACR_MISSION_SPECS=off`.
5. Play it with `ACR_MISSION_SPECS=all` before marking it full, and compare with the real game (the log prints
   what the spec did: `mission spec: ...`).

## Ravens beaten in missions (as the MoA disc does it, 2026-11-30)

A spec's `raven_beaten` action takes that Raven out of the MoA arena list (`arena_mission_raven` ->
`acr_gen1_arena_mission_kill`, arena.toml keeps it): he isn't shown and can't be challenged; no win, no money. Once
MoA is finished, a mission kill does nothing. When the Final Mission (19, the end of MoA: confirmed by the owner) is
won, `arena_mission_game_end` -> `acr_gen1_arena_game_end`: every hidden Raven comes back unbeaten (first win pays as
usual), Nine-Ball (rank 1) leaves the list for good, and MoA counts as finished. Disc addresses and the reasoning:
`docs/ARENA.md` "Ravens beaten in missions". (Chat 4's default-win version was not the game's rule.)

## Mission 1: what to build (chat 4g, 2026-12-02)

**Status: all built (chats 4h and 4i); the spec is copied and `full` since chat 4i ("Mission 1 is full" at the
end).** The list as chat 4g wrote it:

Defend Submarine was read in full on the disc (ACG1PLUS PR #60: `specs/moa-m01.json`, `enemy-units.md` §8a / §8d).
The spec is **not copied here yet**: a full spec is played at once, and these pieces are still missing. Each has
its disc address in the spec or in `enemy-units.md`.

| # | Piece | Where it goes |
|---|---|---|
| 1 | **Helicopter** `heli-gun-bomb`: a flying mover (60 a tick, 1,500-2,500 above the floor / sea), the flyers' think and weighted commands, the gun (a shot every tick, 20-shot bursts) sharing its counter with the drop; the drop = 8 bombs that fall (8 a tick faster each tick, up to 500), direct hits only | `k_kind_rules` + a new brain in `acr_gen1_battle.c`; a falling shot kind |
| 2 | **Aim markers** `aim-marker` (type 6, placements 7-9, no model): units with no body on the player's side that can't be hit, so the enemy has the submarine to fire at; the platform skips model-less placements today (`demo_units.c`) | `demo_units.c`, `acr_gen1_mspec_start` |
| 3 | **Mission 1's picker**: the player counts four times closer, and is never picked while standing in section 59 or 60 | `unit_pick` (per rule) |
| 4 | **Wrecks**: a destroyed gun makes its wreck placement (`arg2`: 10 -> 14, 11 -> 13, 12 -> 15) on its own spot; the wrecks smoke every 8th tick | `kind_cannon` / `kind_launcher` death, `spawn` |
| 5 | **Launcher with 6 missiles** a volley on this map (4 on mission 15) | a `k_kind_rules` row for 1:3 |
| 6 | **Cutscene leftovers**: a skipped cutscene must still show its `radio` lines and send its `sections` commands (new lists in the spec) | `acr_gen1_mspec.c` parse + `run_action` (cutscene) |
| 7 | **Player start** `rides_lift`: placement 0 on lift 58, hatch 57 opened, the lift sent up, the start sequence held until it arrives | `main.c` (map 1 has its own start today), `section_command` for lifts |
| 8 | **Ship steering** (`steer` on the `ship` gimmick): the cruiser comes alongside piece 55 and stays | `acr_gen1_gimmick.c` ships |
| 9 | **Hull**: pieces 55 / 54 break without ending the mission; piece 56: 41 ticks, then COM 158 (from cutscene 1) and failed at once | events are in the spec; the explosions are cosmetic |
| 10 | "Standing on the hull": `player_in_section` plus within 10 of the floor height | `cond()` (a note on the condition today) |

Then `docs/missions/PLAYTEST-m01.md` (style: PLAYTEST-m02.md) and a made-up-map test (win, the fall, the hull).

### Built in chat 4h (2026-12-02): every piece but the helicopter (1) and the explosions (9)

The spec is still not copied (the helicopter is missing). What each piece does now, and where it comes from:

| # | Now | Source |
|---|---|---|
| 2 | `aim-marker` kind: the unit joins with no model and AP 0 (the platform used to drop it), gets `ghost` = 1 and the player's side. Units' pickers can choose it; no shot, blast, blade, lock, body or the radar sees it | handler `0x800A3D3C` (team 1, +0x32 = 1); what +0x32 switches off is a `guess` |
| 3 | `PICK_M1` on a kind rule: after the sharing, an AC on the player's side counts score >> 2, and is skipped while its section is 59 or 60. Used by the m1 cannon and launcher rows (the helicopter in job 2) | `0x800A2DC0`, read again in chat 4h: limit >> 2 against the half-distance (`0x800A2DFC`, `0x800A2EA4`), the player test `0x800A2F34`-`0x800A2F60` |
| 4 | A unit kind with `"wreck": "placement"` (new spec key): once destroyed, placement `arg2` (object +0x106) is made on its spot with its angles and rides what the gun rode; then arg2 = 255. The effect `wreck_smoke` (new, `"types": [4, 5]`) makes those types smoke while they stand | `0x800A3220` / `0x800A376C` -> `0x8007ECEC`; smoke `0x800A3A0C` / `0x800A3BA4` (the same numbers as m15's, drawn by `fx.c`) |
| 5 | Kind rule row `1:3`: 6 missiles a volley, 8 apart, then 200, first after 200, wake 12,500 | `enemy-units.md` 8a (`0x800A3988`, `0x800A3710`) |
| 6 | A cutscene's `"radio"` lines are said in order when it is skipped, and its `"sections"` commands are sent, each part then moved on by the ticks the cutscene had left after the command | track words 1009 (`moa-m01.json` cutscene 0) |
| 7 | `"rides_lift": n`: the platform puts the player at placement 0 (only when the spec plays); the intro's lift command carries everyone on the player's side standing over the lift. The lift is then **locked**: the player's touch, button or "use" no longer flips it; the script's command still does | lift messages `0x800A4570` (0x8100 from the player or 0x8200 -> flip `0x800A44D0`; other commands ignored), read in chat 4h. The lock is the **owner's decision (2026-12-02)**, not the game's |
| 8 | `"steer"` on a ship gimmick: `acr_gen1_mspec_gimmicks`, called before the moving parts move | `0x800A6058`-`0x800A615C`, read in chat 4h. **Correction:** `0x80015168(n)` is `(rand() + rand() - 0x8000) * n >> 15` (read in chat 4h), so the jitter is -500..+500, most often near 0, not "under 500" as the spec says |
| 10 | Condition `"player_on_floor": 10` (new spec key): the player's feet within 10 of the floor under them, either way | `0x800A66A8` compares object +0x0A with +0x2C; ACR's `acr_gen1_stage.h` already names +0x2C the floor under the AC (`0x8007C964` / `0x800792BC`) |

Still guesses: whether the lift has arrived when the intro ends (ACR runs it on for the 120 ticks the cutscene had
left; if it hasn't, it finishes in the first ticks of control; **chat 4i: on the real map it arrives after 112**);
the hull-lost ending leaves after the usual 100 ticks (the game sets the countdown to 1 after its 300-tick film, so
ACR keeps COM 158 on screen instead). (The cannon's sight line and section `0x801DFAC0`: read and played in chat
4i, below.)
**Piece 1, the helicopter (job 2, same day):** kind `heli-gun-bomb`, brain `ACR_GEN1_BRAIN_FLYER`, `kind_heli` in
`acr_gen1_battle.c`. Read on the disc in chat 4h (module 1): handler `0x800A2D20` (counter 20, wait 2, team 2), state
`0x800A20E0` (armed: by distance 5,000 / 250), movement `0x800A15D8` with its step `0x800A1DAC` (turn, push 2,048 a
tick, flat speed capped at 3,840, brake 128 via `0x80014790`; height: sink +256 to 9,600 at 2,500 up or toward a goal
below while 1,500 up and vy under 1,201, else climb -128 to -2,560), command angles `0x800A0EF0`, think `0x800A297C`
(weights and commands `0x800ABF90`-`0x800ABFDF`, goals `0x800A2838`: +-4,000, 0..1,999 above), per step
`0x800A256C`, gun box `0x800A2314` (10,000, 0..+320, +-512, turns 32), drop box `0x800A24B0` (4,000, 128..1,024 below,
+-768). Bombs: `acr_gen1_shot.bomb` (8 a drop, 70 a tick along the aim, +-255 spread `guess`, 256..767 down, a
quarter of the helicopter's own speed; fall +8 a tick to 500; direct hits only). The gun takes the placement's first
attack pair, the bombs the second (disc +0x1A, +0x1D; runtime record +0x1E / +0x21, `0x800A27A4`). **Correction:**
the platform now reads a placement's two impacts as the two bytes of word 14 (it took the whole word: 255 for the
flyers of maps 1, 3, 6, 9, 10, 13; every other placement on the disc is unchanged). Not played: the heavy-hit fall
and the crash (`0x800A1ACC`: it explodes where it is), walls (it flies through them), the turn rate's source
(90 a tick from its chunk 12 entry, `guess` on the word). Seen in the made-up test: from where it usually arms, its
bombs fall short (they only reach about 400-1,000 ahead), so a drop mostly hurts a player under it.

For job 3 the copied spec needs these keys added (and ACG1PLUS's copy too): `"wreck": "placement"` on types 2 and 3,
`"wreck_smoke"`'s `"types": [4, 5]`, and `"player_on_floor": 10` in the win's `when`.
Tests: `tests/test_gen1_mspec.c` `test_m1_pieces` (a made-up map shaped like the mission: the start, the cruiser
coming alongside, wrecks, the picker, the win, the fall, the hull).

### Flown on the real map in chat 4i (2026-12-02): four things the made-up maps could not show

Mission 1 was flown in the sandbox on the real map for the first time (how: "Checking a mission on the real map"
below). Four rules were wrong there, each right on the made-up test map. All four were read on the MoA disc
(missions engine FDAT 207, mission 1's module FDAT 5) before they were changed.

| # | What went wrong on the real map | What the disc does (source) | Now |
|---|---|---|---|
| 1 | **The mission could not be won**, and the cruiser's guns kept aiming at a player standing on the cruiser. `player_in_section` and the picker asked "which section is the player in by position" (`acr_gen1_section_find`), which never names a section with flag bit 9, and on this map the hull pieces 54-56, the hatch, the lift and the cruiser 59 all carry that bit | Both read player object **+0x30**, and that is the map section of the **floor under** the object: the ground routine `0x8007E238` writes the floor's height to +0x2C and its section to +0x30 (probe `0x8007ABF0`, to 4,096 below the feet; 0x7FFF and -1 with none). Win `0x800A66DC`, picker `0x800A2F3C` | `acr_gen1_mspec_floor()`: the floor probe now also says which area the floor is (`acr_gen1_stage_floor_probe_area`), and the area is paired with its section by its box (`acr_gen1_section_of_area`: the importer's area numbers skip unused records, map 19 has 18). Used by `player_in_section`, `player_on_floor` and mission 1's picker. Spawning still goes by position, as the engine's `0x80074040` |
| 2 | **A broken hull piece vanished** and whoever stood on it fell into the sea (mission failed), also for pieces 55 and 54, whose loss costs nothing on the disc | The hull's hit handler `0x800A51B8` calls `0x800A50BC`, which swaps the section for its wreck record (data +0x10 the model, +0x14..+0x23 the box) and clears its controller. For all three pieces that record is the model and box the piece already has: **it stays, solid**, and only takes no more hits | New spec key on a gimmick: `"broken": "stays"`. The runner marks those breakables (`acr_gen1_breakable.stays`); `acr_gen1_gimmicks_hit` leaves their area where it is |
| 3 | **The cruiser's cannons never fired at the submarine.** Their sight line to an aim marker (inside the hull) was stopped by the hull | The engine's sight test `0x8007DEA4`: clear when nothing is hit, **and when what it hits is a map section of type 0x30** (the section record's word +6: the breakable structures; the three hull pieces are the only ones on this map). Mission 1's cannon adds its own: a test stopped by section 59 or 60 (its own ship) is clear too (`0x800A31C4`-`0x800A3200`; it reads `0x801DFAC0`, where the hit routine leaves the section it hit, `0x80076674`-`0x80076690`). This replaces the `guess` that `0x801DFAC0` was the player's section | `unit_sees` (the kind rules' sight line): a line that ends on an area the import lists as breakable is clear; kind rule field `los_own` for mission 1's cannon. `acr_gen1_stage_segment_area` says which area a line hit |
| 4 | **The cruiser lost its collision** a little over halfway to the submarine: nobody could stand on it (you fell through into the sea) | The game tests a query against the section's second, tight box (+0x18 / +0x20; `0x8007775C`-`0x800777B4`), which it moves with the section (`0x80077D8C`) | The import only carries the record's first box, which for a ship is the whole lane it sails (to x 17,760 here). Moved as 16-bit words its far end wrapped past 32,767. `acr_gen1_stage_area` keeps it in 32 bits now. Any ship gains from this (map 6 has one) |

Also checked on the real map, with nothing to change: the start on the raised lift (hatch open for good, lift
locked, a blade press on it does nothing); lines 151, 22, 23, 24, 25 in that order; the helicopters come in, fire,
drop their bombs and come back from their start when destroyed; the cruiser reaches the submarine's middle at about
tick 1,320 (one minute) and then stays within about 100 of it; the guns' wrecks appear on their spots and ride the
cruiser; lines 26 and 27 at 100 and 660 ticks; the win (COM 153) standing on the deck (on the raised lift too: the
floor found there is the deck piece's, at the lift's height); the sea (COM 158); the hull's last piece (40 ticks,
COM 158, failed); out of area.

Stand-ins this leaves: the sight line knows the game's type-0x30 sections only as "the areas the import lists as
breakable" (maps 4 and 11 have type-0x30 sections whose handler isn't read, so they are not in `gimmicks.txt`;
**corrected in chat 4j:** the import does list them, 13 on map 11 and 21 on map 4, because the importer goes by the
handler's shape, and map 11's handler is the same code as mission 12's breakables, compared instruction for
instruction; map 4's was not compared);
the collision is still tested against the record's first box, not the tight one.

Seen on the real map and left for the play-test to judge (nothing on the disc was found to settle them):
- Standing still on the deck when the cruiser arrives, the cannon shells and missiles shove the AC sideways onto
  the hull's sloping side, and it slides into the sea within a few seconds.
- With nobody stopping them (the player on the cruiser, so every gun and helicopter fires at the submarine), the
  enemy took the hull's last piece (30,000) down in about two minutes: it broke at tick 2,715.
- After falling into the sea the AC keeps sinking and the camera follows it down for the 100 ticks the ending
  takes. The disc holds the camera above the water (`0x800A643C`) and stops the AC at 30,000 (`0x800A6490`).
- A line said while others wait is shown after them (the game's own queue): if the hull is lost or the area left
  while the briefing lines are still up, "Mission failed" / "Out of area" may not get its turn before the mission
  leaves.

### Checking a mission on the real map (sandbox, no owner needed)

Since chat 4i the sandbox can fly a mission on the real map, without game data ever entering the repo:
1. Put a test disc image together from the owner's `ma-work` pack (ACG1PLUS `tools/build/packs_to_test_image.py`;
   it is written for Project Phantasma, so its sector count has to be set from the MoA table of contents: the
   handover zip's `tools-work/moa_test_image.py` does that). Music and movies are zero-filled.
2. `acr-import` that image into a scratch folder.
3. Build the game with its window (SDL needs the OpenGL headers: `libgl-dev`, `libegl-dev`), then
   `xvfb-run armored-corer IMPORT` with `ACR_MISSION=MOA-01`, `ACR_SHOT=file.bmp` and `ACR_SHOT_MS` (a picture, then
   it quits), `ACR_HOLD` to walk. The log prints the radio lines and what the spec did.
A trace of the mission's state every N ticks (events, units, the map's moving parts, the floor under the player),
with switches to destroy units, break a section or move the player, is a patch kept outside the repo
(`tools-work/acr_trace_patch.py`, applied to a copy of the source by `trace_build.sh`).

### Two-legged enemy ACs and waypoints (chat 4o, 2026-12-03)

Piece 5 of the enemy-AC player (`acr_gen1_battle.c`, sections "enemy-ac bipeds" and "enemy-ac waypoints"; disc
lines in ACG1PLUS `enemy-ac.md` 12.10). Every routine was read line by line in module 11's library (the same code
in every module): the biped state `0x800A6508`, its movers, the waypoint goal pick `0x800A3B2C` and the per tick's
waypoint box.
- **Walking is by animation**, not a glide: each walk plays a start, then a loop, and the loop's root track moves
  the AC (as the MTs walk), turning toward its goal. Changing walk direction keeps the frame. Standing, it doesn't
  turn.
- **Boosts** (commands 0x30-0x37) push along the same eight ways as the four legs' glide, up to the record's top
  speed. A walk given while boosting is the **brake** (0x38): it slows and stands under 21 a tick.
- **Jumps:** standing or walking, the crouch first (as the four legs); while boosting it goes straight up keeping
  its speed. **Landing:** falling at 0x1181 (70 units a tick) or more is a hard landing (animation 0x24), else
  0x17; a walk given as it lands starts at once, anything else waits for the next think.
- **Waypoints** (missions 6, 9, 14, 17): the handler's group picks a goal among the map's zone points (class
  0xF8) of that group; outside the goal's box the AC heads for the nearest point that leads there, using that
  point's mode; inside the box it fights normally. The spec's `ac` object carries the handler's numbers
  (`waypoint_group`, `fly_height_range`, `fly_height_from`; now read).
- Flown on map 14 in the sandbox (`ACR_MISSION_SPECS=all`, the spec is an outline): Hercules walks, boosts, jumps,
  lands and walks back into its area; map 14 has one zone point (3), its goal. Mission 11 unchanged.
Not played yet: the blade (Hercules has one, reach 500), a biped kneeling for a cannon (it fires standing), dust,
flames, sounds. Guesses: listed in the code's comments (`guess`).

### Enemy ACs being hit (chat 4n, 2026-12-03)

Piece 4 of the enemy-AC player: what an enemy AC does when it is hit or shot at (`acr_gen1_battle.c`, section
"enemy-ac hits"; disc lines in ACG1PLUS `enemy-ac.md` 12.9). A hit with impact knocks it back: on the ground it
slides away for its hit animation (map 11: 16 frames), in the air it is pushed and goes on flying; the push is
3.2 world units a tick per point of impact, held to the body's size. Commands the think gives meanwhile wait and
start when the hit animation ends. Being shot at (the player's gun trigger, missile launch or cannon shot on its
target) makes the shooter its target, and 30 % of the time it picks a new move set and action at once (a dodge).
The hit level is almost always 0 for an enemy AC (its AP x 4 in 16 bits), so the "stun" part rarely runs.
Units' motion sets now load up to 64 animations (was 32): the hit animations are 0x25-0x2C.
Flown on map 11 in the sandbox: Goldy knocked back on each rifle hit and air hits push it while flying.
Who sends messages 1-3 (the a7 row above, mission 12's MT): the same three engine calls, so an MT gets them too
when the player fires at it (not played for MTs yet).
Not played yet: the blade (neither mission 11 AC swings one: Goldy has none, Super Bow's reach is 0; among the
four-legged ACs only m6's Barrel swings), a kneeling biped's push, a homing missile's own messages.

### Mission 4 is full (chat 4u, 2026-12-06)

`data/missions/moa/moa-m04.json` is the copy of ACG1PLUS's spec (its PR #69), `detail: "full"`: Recover Meteorite.
The runner gained three things: the kind `hover-gun-shell` (`kind_hover`, the table above), the action
`break_sections` (a hit of 10,000 to breakables; `acr_gen1_breakable_damage`, which `acr_gen1_gimmicks_hit` now
uses too) and the condition `idle_ticks` (passes with no line up since an event). A fade "from black" is posted
as its own kind (`ACR_MSO_FADE_IN`).

What the mission does (spec events): on the first pass the intro film (skipped: lines 3 and 5) and **eight map
sections broken at once** (5, 20, 30, 51, 60, 61, 70, 75: on the disc they turn into their wreck pieces, the
meteorite's crater by the look; here they stay where they are, solid, and take no more hits: `"broken":
"stays"`); a fade from black over 18 passes; line 6 at pass 120; the five hover craft (placements 5-9) destroyed:
line 94 19 passes later; once the radio is idle Regulon (placement 4) is made (film 1 skipped: line 7), line 8 19
passes after him; Regulon destroyed: rank 22 beaten, line 9 9 passes later, then after 9 passes with no line up
line 153 (box 200) and the win. Area boxes 0-2 (out of area: the engine rule). No clock, no failure of its own.

**2026-12-07 (owner play-test: no meteor, no crater, Regulon off the map).** The eight sections now swap to their
disc wreck models when broken (the importer exports each wreck as an extra area, `gimmicks.txt`'s last field), which
makes the crater. New action `{"fall":{"model","from_point","to_point","speed","ticks"}}` flies an extra map model
(MoA map chunk 0, `extra.obj`; slot 72 = the meteorite) between two stage points: the intro drops it from point 6
to point 5 at 128 a pass (film 0's hook at film tick 150), then a fade to white over 32, the crater breaks, and a
fade from white (`"from":"white"`, the disc's post-film fade uses the additive register) over 18. Film moves take
`"put_at":[x,y,z]` for a literal spot: Regulon's film 1 puts him at (-8000, 0, 4000) facing 0x800.

**Before this, every one of the map's 21 breakable sections broke with any hit** (they have 0 HP on the disc), so a
stray shot could make one of those eight large pieces vanish. The other 13 (small props, 184-194, 204, 206) still
break with any hit and go, as on the disc.

Flown in the sandbox on the real map (killed with the sandbox switches): the eight sections broken at tick 0; the
hover craft settle 213 above the map's 0 (its floor is about 13 below), come in and fire; lines 3 / 5 / 6 as above;
units down at 600: line 94 at 619, Regulon at 689 (line 7), line 8 at 708; Regulon down at 1300: rank 22, line 9 at
1309, line 153 and the ending at 1445, DONE 100 ticks later.

Stand-ins and gaps:
- The eight crater sections keep their whole models: the wreck models (sections' model words 2, 14, 7, 8, 19 with
  their own boxes) aren't swapped in.
- The intro film's meteorite (model 72 and its debris, launched by the film's own hook) is film only: not shown.
- Film 1's command 1006 (after it takes Regulon) isn't decoded: he stays at his placement.
- The hover's shell has the plain shot's look; its heavy-hit sink, death fall, spray and sound 188 aren't played.
- Its turn speed (64) is the type's entry word 2, taken as the turn as for the indoor flyer (`guess` on the word).

### Mission 18 is full (chat 4t, 2026-12-04)

`data/missions/moa/moa-m18.json` is the copy of ACG1PLUS's spec (its PR #68), `detail: "full"`: Enter Factory.
The runner gained one thing: a skipped cutscene's move of placement 0 moves the player (`cut_moves`).

What the mission does (spec events): the start sequence; a 140-tick radio clock from control (it runs out at 139
and every 140 after); at its run-outs, lines 105 and 106 (an unknown voice), or, once the player has been inside
point 0's box (section 33), lines 107-110 instead, one a run-out; door 68 (one of the four panels before the AC
hall) opening: placements 4 and 5 (enemy ACs, AP 17,000) are made and the film plays (skipped: the player is put
at point 10 past the door, which opens for good and then shuts; lines 111-113 queued); both ACs destroyed: line
114, and once the radio is idle doors 92 / 93 open for good; lift 96 used: everything held, a 32-tick fade to black
from 32 ticks later, the end (complete) 64 ticks after the lift, no line; the Final Mission follows. Placement 7
(an enemy AC, AP 15,000, section 20) is made by its section and is optional. No clock, no failure of its own, no
area boxes. `acr-mspec-check moa`: nothing missing but `{enemy-ac: no blade, no kneel yet}`.

Flown in the sandbox on the real map (moved and killed with the sandbox switches): lines 105 / 106 at ticks 175 /
315; in point 0's box at 100: lines 107-110 at 175 / 315 / 455 / 595; at door 68 at 800: the ACs made, the player
at point 10, lines 111-113 one after another, door 68 shut again; both ACs destroyed at 1100: line 114, doors 92 /
93 open for good at 1275; on lift 96 at 1500: it goes down, fade at 1539, win at 1571, DONE at 1671, then the Final
Mission starts.

Stand-ins and gaps:
- The hold freezes the whole fight (as `hold_controls` does everywhere); the disc only ignores the pad (M+0x0C bit
  0x400). The lift still runs to the bottom.
- The fade is only posted (the platform draws no mission fades yet).
- The film's 1008 frames on the door panels 68-71, its word 0x12 and 1006 0x10 are not played (not decoded).

### Mission 10 is full (chat 4s, 2026-12-03)

`data/missions/moa/moa-m10.json` is the copy of ACG1PLUS's spec (its PR #67), `detail: "full"`: Board Spaceship.
It needed nothing new in the runner, only the `flyer-indoor` kind (table above; `kind_flyer_indoor` in
`acr_gen1_battle.c`, which shares `flyer_think` and `flyer_push` with the helicopter; ACG1PLUS `enemy-units.md`
8e has the disc reading).

What the mission does (spec events): the start sequence; line 49 (the ship lies on its side) 20 ticks after
control, once; the first time the player is inside point 1's box, lines 50 and 51 (William, rank 15; attack him) at
19 and 139 ticks, dropped if William dies first; William destroyed: Raven rank 15 at once, no line (he is
optional); inside point 0's box (the spaceship): the pad is ignored for 50 ticks, then the win cutscene (skipped:
its lines 52-54 show one after another, the fight held), then COM 153, complete. No clock, no failure of its own, and no area boxes (no "out of
area"). `acr-mspec-check moa`: nothing missing but `{enemy-ac: no blade, no kneel yet}`.

Flown in the sandbox on the real map (moved with the sandbox switches): line 49 at tick 56; put in point 1's box
at 100: lines 50 / 51 at 119 / 239; William destroyed at 300: rank 15; put in point 0's box at 100 (another run):
held, then win at 149, COM 153, DONE. The flyers by the start: they hover 20-530 above the floor, circle the
player and fire.

Stand-ins and gaps:
- The energy shot is a plain unit shot (speed 720, range 10,000): the disc's is the player's B billboard shot, row
  6, but no player part has that model (26) and which cannon fires B row 6 is open (ACG1PLUS `enemy-ac.md` 12.1).
- The flyer stops on a floor (the engine does that through its landing message 4, which was not read).
- Not played: walls (it flies through them, as the helicopter), the heavy-hit sink and the falling explosion, the
  running lights, sound 190, the smoke when hurt. Turn rate 64 a tick (`guess` on the word, as the helicopter's).
- Which runs first in a tick, its per-step part or its mover: `guess` (per-step first).
- The win cutscene's lines 52-54 now show before COM 153, the fight held while they do (owner's choice,
  2026-12-04; chat 4t). On the disc they show over the film (380 ticks; lines at film ticks 0 / 120 / 240);
  when COM 153 shows relative to the film was not read, so the order is the owner's, not the disc's.

### Mission 8 is full (chat 4r, 2026-12-03)

`data/missions/moa/moa-m08.json` is the copy of ACG1PLUS's spec (its PR #66), `detail: "full"`: Cavern Invasion.
It needed nothing new in the runner but the `turret-b` kind (table above) and one fix:
- `player_in_box` is now **strictly** inside (low < p < high on each axis), as both missions that use it test
  (m8 `0x800A235C`, m10 `0x800A3CBC`: `slt` both ways). It was "on the edge counts". The m10 unit test stood
  exactly on its box's z edge and moved in by one.

What the mission does (spec events): the start sequence; the first time the player is inside point 3's box (near
Evil Kiss's ledge), Lana's lines 41, 42, 43 at 19, 139, 259 ticks, whether the player stays or not; Evil Kiss
destroyed: Raven rank 17 at once, line 44 ("evacuate") 19 ticks later, which also drops any of 41-43 not yet
shown; from line 44 on, being inside point 4's box (the exit, beside the start) wins: COM 153, complete (COM 153
takes the box on the same tick if the player waited in the exit). No clock and no failure of its own (AC
destroyed, out of area). The WX-ED2 pickup (point 6) works as m2's. `acr-mspec-check moa`: nothing missing but
`{enemy-ac: no blade, no kneel yet}`.

Flown in the sandbox on the real map (moved with the sandbox switches): put in point 3's box at tick 100, lines
41 / 42 / 43 came at 119 / 239 / 359; Evil Kiss destroyed at 400: rank 17 at 400, line 44's event at 419; put in
the exit at 420: COM 153, complete 100 ticks later. Beside the six turrets (they hang high in one tunnel): the
four within 4,000 took the player and fired, one shot every 30 ticks each; the two farther away stayed asleep.
(Line 44 itself waited behind line 43 there and COM 153 took the box: only because the player was moved there in
one tick.)

Not played: the turret's "open" look while it has a target (object +0x45 = 1, its routine `0x800A15B4`); the
game also checks the turret's sight line every 10 ticks with or without a target (ours: only with one), so its
first shot after waking can come a few ticks apart from the game's.

### Mission 14 is full (chat 4q, 2026-12-03)

`data/missions/moa/moa-m14.json` is the copy of ACG1PLUS's spec (its PR #65), `detail: "full"`: Attack Chrome HQ.
New in the runner for it (the spec keys are in ACG1PLUS `mission-spec.md`):
- `"start_sequence": false`: no freeze, no COM 151, no sound 35; control (and `ticks_after_control`) from tick 0.
- Condition `{"every": {"after_event", "first", "ticks"}}`: `first` ticks after the event, then every `ticks`.
- Action `{"freeze": [n]}`: the unit stops thinking, moving, turning and firing, and no longer reacts to hits
  (`acr_gen1_unit.frozen`; m14's `0x800A24F4` clears the object's five routines). It can still be hit.
- Action `{"unfreeze": [n]}` (m16, m19; ACG1PLUS handover 2026-12-17): the opposite, the unit thinks, moves and
  fires again (the disc re-runs the unit's type handler). Not yet flown on the real maps.
- Action `{"streaks": {...}}`: one shot from each point at the player (`acr_gen1_battle_streak`), attack 1,000
  (solid), impact 32, speed 900 (shot D row 2; the only row read), reach 10,000. Stand-ins: see "Stand-ins".
- Cutscene `moves` and `hook_does` (see "What the runner does").

The time-out, skipped: when the clock reaches 3 it stops; 10 ticks later Hercules is put at point 9 (inside the
HQ) and frozen, the film's one volley fires, line 62; the HQ then fires every 26 ticks (first 25 after); when line
62 is over, COM 158 and the mission fails. Destroying Hercules first: Raven rank 21, COM 153, complete.
Flown in the sandbox on the real map (clock cut short with a sandbox switch): the steps came at the ticks above,
each volley of four streaks hit the player (about 140 AP a streak at 1,000 attack), Hercules stood frozen at
(0, -50, 5500), the doors stayed shut, and the mission failed after line 158. `acr-mspec-check moa` notes only
`fx:solid_props` (cosmetic: the props stand still and aren't drawn as the game's) and `{enemy-ac: no blade, no
kneel yet}`.

### Mission 11 is full (chat 4m, 2026-12-03)

`data/missions/moa/moa-m11.json` is the copy of ACG1PLUS's spec (its PR #62), `detail: "full"`: Attack Terrorists
plays from it, with the enemy-AC player (pieces 1-3: the import #256, moving and thinking #257, the weapons #258).
`acr-mspec-check moa` lists nothing missing; it notes `{enemy-ac: no blade, no kneel yet}` (until chat 4o: "four
legs only").
Flown in the sandbox on the real map: both ACs armed (5 weapons), they close in and fly, the radio lines 55-58
come 120 ticks apart, the player standing still is destroyed in about 18 seconds, destroying both wins and marks
both Ravens. Play-test list: `PLAYTEST-m11.md` (its first question: Super Bow's cannon fires every few ticks, as
the disc's cannon table says).

### Mission 1 is full (chat 4i, 2026-12-02)

`data/missions/moa/moa-m01.json` is the copy of ACG1PLUS's spec (its PR on top of #60), `detail: "full"`: Defend
Submarine plays from it. `acr-mspec-check moa` listed two looks it didn't play (`fx:hull_smoke`,
`skip:cutscene hook`); since the same night the hull's look is drawn ("The hull's explosions and smoke" below) and
only the cutscene hook is listed. The hand-written map 1 rules in `acr_gen1_mission.c` stay for `ACR_MISSION_SPECS=off`.
Tests: `test_m1_pieces` now flies the spec that ships on its made-up map (start, cruiser, wrecks, picker, the win,
the fall, the hull); `test_m1_real_map_rules` the four real-map rules. Play-test list: `PLAYTEST-m01.md`.

What the copy brought beyond chat 4h's keys: the endings are listed in the order the game's hook acts on them
when two come true on the same tick (the fall, then the hull, then the win: `0x800A6764`-`0x800A6824`), and the
hull carries `"broken": "stays"`.

Not played in mission 1 (each is in the spec or in `enemy-units.md`):
- The **blast** of the broken hull's large explosion (attack 5,000; its reach isn't decoded, so who it would hurt
  is open). Cutscene 1's own explosions and its fade to white.
- The films themselves: the intro's three camera shots and the 300 ticks of the submarine going down. After the
  hull is lost ACR waits the usual 100 ticks with COM 158 instead.
- The camera held above the water after a fall, and the AC's "wading" byte while its feet are under y 0
  (`0x800A6554`, not read).
- The helicopter's fall and crash after a heavy hit (`0x800A1ACC`); flyers fly through walls.
- Message 8 to helicopters outside area box 1 (who sets their bit 0x100 isn't found).
- The lift is locked for the fight (owner decision); on the disc its handler would still flip it for a player
  who can send it a "use" (`0x800A4570`).

### The hull's explosions and smoke (2026-12-02, night)

The spec's `hull_smoke` effect is drawn when its entry has the numbers the runner reads. ACR's copy of the spec
has them; **ACG1PLUS's copy needs the same keys** (hand to the ACG1P chat), taken from the spec's own gimmick
note (hook tables `0x800AC0B8` / `0x800AC0D0`):

```
"pieces": [{"section": 56, "points": [9, 14, 15, 16, 17]},
           {"section": 55, "points": [10, 18, 19, 20, 21, 22]},
           {"section": 54, "points": [11, 23, 24, 25, 26, 27]}],
"small_ticks": 41, "small_every": 4, "small_reach": 500, "smoke_every": 5, "big_sound": 17
```

Each piece's first point is where its explosions are; all of them smoke. Checked against the import: every
listed point lies on its own piece (points 9 / 10 / 11 at game x 5,988 / 7,576 / 9,598).

- Runner (`acr_gen1_mspec.c`): `run->hull_broke[k]` keeps the tick + 1 piece k's breakable reached 0; when the
  small explosions are over it posts the large one's sound (`ACR_MSO_SOUND` 17: logged, like the other sounds).
- Platform (`fx.c`, beside the wreck smoke): for `small_ticks` ticks a small explosion every `small_every`th tick
  within `small_reach` of the first point; then a large one; then a smoke puff from each point every
  `smoke_every` ticks (the wreck smoke's puff). Driven by the mission's tick; sizes matched by eye.
- An entry without `"pieces"` still reads and plays; it is then a look that isn't drawn (`fx:hull_smoke`, in the
  checker's cosmetic list).
- Not played: the large explosion's blast.
- Tests: `test_m1_pieces` (the shipped spec's numbers; a piece broken -> its tick kept, the sound 41 ticks on, the
  other pieces untouched). Seen with no screen on the real map: the middle piece broken, the deck still there,
  smoke rising from it, the sound cue in the log.

### Test switches for flying a spec mission (2026-12-02, night)

In `main.c`, for checks with no screen (`claude/headless-testing.md`) or from a terminal:
`ACR_MISSION_WATCH=1` (once a second: the section the player is in, the one stood on, the feet against the floor,
the radio line up), `ACR_UNITS_DOWN_AT=<ms>` (destroys the enemy units then in the fight; counts from the moment
the player gets the controls, so it reaches units the script makes after the start, which `ACR_UNITS_DOWN=1`
misses), `ACR_BREAK_AREA=<ms>:<game area>` (a hit of all its points on that breakable, through
`acr_gen1_gimmicks_hit`), `ACR_HOLD_FOR=<ms>` (lets `ACR_HOLD`'s controls go: walk a little, then stand).

## Enemy ACs: what to build (chat 4j, 2026-12-02)

The owner picked the enemy ACs as the next job, with **Attack Terrorists (mission 11)** as the first mission: two
ACs, Goldy and Super Bow, and nothing else on the map. Chat 4j did the reading (ACG1PLUS PR #62: `specs/moa-m11.json`
is `full`, `enemy-ac.md` §12 is new). **Nothing is built yet, and the spec is not copied here**: a full spec is
played at once, and `tests/test_gen1_mspec.c` refuses a full spec with an unplayed kind (tried in a throwaway
copy: the reader takes the spec, "full, 7 events, `kind:enemy-ac`"; the test's `full == 5` and its "nothing
missing" check fail, as they should).

### Three things the reading settled

1. **Enemy ACs fire the player's weapon shots.** The missions engine (FDAT 207) carries the VS engine's weapon
   tables byte for byte and its shot spawners 0x1408 higher. A record weapon's "shot code" is a player weapon's
   model number: gun `0x2r` = B row r (model 20 + r), `0x4r` = C (40 + r), `0x6r` = D (60 + r), high byte 0 = A
   (row = low nibble); launcher = the launcher table's row; cannon = a cannon number. `acr-import` already writes
   every one of these shots per weapon by model id (`tools/acr_import/acr_parts_moa.c`), so **no new shot has to
   be researched**: the shot of a record weapon is the shot of the player weapon with that model id, with the
   record's own attack, impact, hit flags and range.
2. **The lead** is the main program's `0x800155DC`, which the battle already has for the player's lock ("aiming
   ahead" in `acr_gen1_battle.c`). The record weapon's lead value is its number of passes; the target's movement
   is its position now less its position on the last tick.
3. **No wall test.** An enemy AC fires its gun and launcher at a target behind a wall (in the whole AC code only
   cannon 3, the grenade type, calls the sight-line test).

### Where it goes

Enemy ACs are mission **units**, not fighters: they have no parts (one model, AP from the placement, everything
else from the record), and missions 8 and 16 field more of them than the battle has fighters. So: a unit kind
`enemy-ac` with its own brain beside `kind_heli` in `src/gen1/acr_gen1_battle.c`.

### The pieces

| # | Piece | Source (ACG1PLUS `enemy-ac.md`) | Where it goes |
|---|---|---|---|
| 1 | **The records in the import.** Each mission AC has a 1,348-byte record in its mission's code file, found through its type handler (the pointer stored to object +0x110). Write them as numbers per map: movement numbers, blade, up to 3 weapons, modes, move sets, the action list | §1, §3; ACG1PLUS `tools/mapping/enemies/enemy_ac_dump.py` finds and prints every record (`--json`) and is the model to follow | `tools/acr_import/acr_missions_moa.c`; old imports refresh themselves |
| 2 | **Each record weapon as a player weapon**: kind + model id from the shot code, then the same shot block `acr_parts_moa.c` writes for a player weapon | §12.1 | the importer, next to piece 1 |
| 3 | **A unit that fires weapon shots**: the unit side makes plain shots and seeking missiles today; an AC needs the player's streak / billboard / model shots, missiles with locks, and its cannon, hitting with the record's numbers. Hits on the player follow the mission rule (half a VS hit) | §12.1, §4 (per tick) | `acr_gen1_battle.c`, the bridge between `spawn_shot` and the unit kinds |
| 4 | **Think**, once every 16 ticks by slot, with clocks that count 60 a second: mode by distance, move set, one action from the weighted list, weapon pick | §2, §4 | the new brain |
| 5 | **Commands and movement, four legs first.** The four-legs state routine (`0x800A7940` in module 11, 878 instructions) and the movement routines it installs are **not read line by line yet: read them first** (§12.5 has the map). Known: glide accelerates 640 up to 3,840 (60 a tick), turn 512 a tick; in the air lift 64 up to 4,736, sideways 256 up to 2,048; gravity 256, fall up to 9,600; a ground action in the air lands, an air action on the ground jumps first | §5, §12.5 | the new brain's mover |
| 6 | **Per tick**: aim (muzzle, sight box, lock counter, lead), the fire chance ((value + 1) ÷ 256 a tick), bursts and waits; gun, launcher (locks, "needs all", "all at once", muzzle pairs in turn), cannon; the blade (neither of mission 11's ACs swings one) | §4, §12.1, §12.2 | the new brain |
| 7 | **Hits and death**: AP in plain points, the energy rule, recoil on impact, the death sequence | §7 | as the other unit kinds |
| 8 | **Mission 11 itself needs nothing new in the runner.** Its events use what is played already: `spawn`, a skipped cutscene's `radio`, `ticks_after_control`, `destroyed`, `raven_beaten`, `message`, `end` | `specs/moa-m11.json` | — |

Then: copy the spec (and raise the test's `full == 5`), a made-up-map test (the win; an AC that closes in, fires
each weapon, takes hits), **fly it on the real map** ("Checking a mission on the real map" above; the test
switches below it), and `PLAYTEST-m11.md`.

### What mission 11 needs of the above

| | Goldy (placement 4, rank 28) | Super Bow (placement 5, rank 24) |
|---|---|---|
| Gun | model 40 (AW-RF120's shot): two at once, one from each arm | model 20 (WG-HG512's) |
| Launcher | row 8 (WM-PS-2's): 3 locks, waits for all 3, all leave together | row 10 (WM-SMSS24's): 4 locks, one missile a tick |
| Cannon | — | cannon 6 (WC-01QL's shot) |
| Blade | none | never swings (reach 0) |

Both: four legs (legs class 2: no kneeling), no waypoints, no fly-height setting, one mode, six move sets (walk
toward / away / around, fly toward / away / toward), 17 actions. Far away they mostly fly at you; inside 3,500
they only move away (ACG1PLUS `enemy-ac.md` §8).

### Already there for map 11 (seen in a sandbox import)

`stages/11/objects.toml` has both ACs (units U33 and U34, box 112 × 150, AP 13,000) with their motion sets;
`gimmicks.txt` has the 13 breakable structures (5,000 each); the radio lines and their on-screen times; the arena
roster for `raven_beaten` (rank 24 Super Bow, rank 28 Goldy: **both are marked only when both are destroyed**).

### Later, with the same bridge (not part of mission 11)

The stand-in shots above can become the real ones: the class-7 shot of mission 15's heavy guns, mission 1's
cannons and `turret-single` is the player's **timed shell** (the grenade type), the indoor flyers' energy weapon
is a **B shot**, and `emitter-3`'s shot is the **mine** (ACG1PLUS `enemy-units.md` §9, §10).

## Missions 17 and 9 are full (chat 4v, 2026-12-07)

- **m17 Defend Laboratory:** placements 4-5, 6-7, 8-9 come in three waves; each AC walks to its gate's waypoint
  (`"waypoint_group": {"4": 3, "5": 3, "6": 1, ...}`: a group per placement, read into `wp_first` / `wp_recs`).
  Each wave's gate line twice, counted on radio-idle passes (`idle_ticks`), dropped once the wave is down. Hustler
  One (10) after wave 3: line 75 on his first hit (`{"damaged": n}`: made, AP below its placement's AP), and at
  AP 0 he stands (`{"keep_alive": n}`: any placement a keep_alive names gets `acr_gen1_unit.keep` when made, so
  the hit that takes him to 0 doesn't put him down; the action itself re-applies it). Then freeze, film 0 skipped,
  COM 153, win. No failure of its own (the gates aren't checked, as on the disc).
  Stand-in: the attackers' move / hold record swap (m7's guards) is not played.
- **m9 Enter Abandoned Mine:** nothing new in the runner: line 45, The Wolf's lines in point 3's box, rank 14 and
  door 169 unlocked when he is down, line 48 when it opens, the container wins. The lift (section 142) runs on the
  import's lift rules; its own handler was not read.
- Neither was flown on the real map in chat 4v: play-test lists `PLAYTEST-m17.md`, `PLAYTEST-m9.md`.
