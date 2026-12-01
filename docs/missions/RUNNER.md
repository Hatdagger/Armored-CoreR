# Missions played from specs (the mission runner)

Since 2026-11-30 a Master of Arena mission can be played from a **spec**: the mission written down as data
(objectives, triggers, spawns, win and fail, scripted moments) instead of rules typed into the engine.
**Eliminate Fugitive (MoA 0)** and **Destroy Giant Tank (MoA 15)** play this way. The other 18 still use
their hand-written rules in `src/gen1/acr_gen1_mission.c` until their specs are filled in (chat 4 of the plan in
Project doc `claude/moa-missions-acr-plan.md`).

## Where things are

| What | Where |
|---|---|
| The specs (research, not game data) | `data/missions/moa/moa-mNN.json`, copied from ACG1PLUS `docs/research/missions/moa/specs/` (main since PR #49). Built into the program by `cmake/acr_embed_specs.cmake`. |
| The format | ACG1PLUS `docs/research/missions/moa/mission-spec.md` (`acg1-mission-spec/1`) |
| Reader + runner | `src/gen1/acr_gen1_mspec.{h,c}` (JSON read with the vendored `src/third_party/jsmn`, MIT) |
| Unit kinds (enemy behaviour) | `src/gen1/acr_gen1_battle.c`, "Unit kinds from mission specs" (`k_kind_rules`) |
| Game data the specs point at | the player's import: `stages/MM/objects.toml` (placements), `gimmicks.txt` (doors, breakables), **`sections.txt`** (map sections, new), `missions/radio-moa.txt` (radio lines, new) |
| Checker | `acr-mspec-check` (`tools/missions/acr_mspec_check.c`): lists what each spec needs that the runner can't play yet. Also a test (`ctest -R mspec_check`). |
| Tests | `tests/test_gen1_mspec.c` (made-up maps, no game data) |

A spec is played when its `"detail"` is `"full"`. Switch with the environment variable `ACR_MISSION_SPECS`:
`all` plays the outlines too (for testing them), `off` plays none (the old rules everywhere).

## What the runner does (every mission)

- **Start sequence:** ticks 0-35 the fight is frozen (no pilot input, no enemy), COM line 151 ("Combat system
  engaged"), sound 35 at tick 22. "Control" = tick 36.
- **Who exists:** placements 4-63 wait. Flag `0x40` ones wait for a `spawn` action (or a skipped cutscene that
  takes them); the rest appear when their **map section is active**: the player's section plus the sections
  linked to it (read from the missions engine, see `acr_gen1_mspec.h`). Four placements are checked a tick, as the
  game. Without `sections.txt` (an old import) everything appears at the start.
- **Events:** every tick each event's condition is checked; when it holds its actions run in order. Once an
  ending is requested no more events run, and the mission ends 100 ticks later.
- **Cutscenes are skipped**, but the placements they take are made at once.
- **"Everything destroyed"** counts placements 4-63 made or not; one the import couldn't make (no model, not on a
  floor) counts as destroyed.
- **Damage:** in any disc mission, hits on the player cost half a VS hit (the missions engine keeps AP in
  quarters and takes damage x 2; VS takes x 4). VS fights are unchanged. ACR's own P4 mission is unchanged.
- **Thinking:** every mission enemy thinks once every 16 ticks, in turn by its slot (the map 6 MT too, now).
- **Radio lines** show on the HUD (the game's words from your disc, markup removed). Sounds, music, fades, parts
  and Ravens are logged only (see "Not done").

## Unit kinds played so far

| Kind | Brain | Rules (from ACG1PLUS `enemy-units.md`) |
|---|---|---|
| `prop` | none | no weapons |
| `mt-short` (m0, m9) | `ACR_GEN1_BRAIN_MT_SHORT` | wakes within 4,000; closes in beyond 2,000 to a spot within 2,000 of the target; else a weighted pick of 8 directions; 31 units a tick; 5 shots one every 2 ticks, then 11-18 ticks; no sight-line test |
| `cannon-20000` (m15, m1) | `ACR_GEN1_BRAIN_CANNON` | m15 type 1: wakes within 7,500, seeking shell (missile row 5), 1 shot then 30 ticks; m15 type 3: wakes within 10,000, sight line every 10 ticks, 1 shot then 120 ticks, none in its first 120 |
| `launcher` (m15, m1) | `ACR_GEN1_BRAIN_LAUNCHER` | target within 12,500: 4 seeking missiles (row 4) 8 ticks apart, then 200 ticks; first volley after 200 |

| `mt-7000` (m12, m6, m13, m16) | the platform MT brain | enemy-units.md 8c: the same fire rule as the platform's light MT (checked line by line there), so it keeps that brain; no new rules |
| `mt-short-b` (m2) | `ACR_GEN1_BRAIN_MT_SHORT` | wakes within 4,000; closes in beyond 2,500 to a spot within 4,000; inside 2,500 a weighted pick (table read in 8b); sight 4,000 +-1,024; 10 shots one every 3 ticks, then 0-7 ticks (counted on aim); first burst after 10 ticks on aim. Not played: bumping a wall (half the time a new goal), removal with no floor |
| `turret-burst` (m5 type 1) | `ACR_GEN1_BRAIN_CANNON` | wakes within 5,000, sight 10,000, pitch -768..+256, turns 16; 5 shots one every 2 ticks, then 2; no sight-line test; shot 900 / 10,000 |
| `turret-single` (m5 type 2) | `ACR_GEN1_BRAIN_CANNON` | as above, pitch -512..+256; sight line every 10 ticks; 1 shot, then 60 ticks (counted aimed or not) |

The aim box (range, up / down, left / right off the unit's facing) and the gun's turn rate are per kind in
`k_kind_rules`. Distances are real ones (the game's target picker uses doubled numbers; already halved).

## Stand-ins (guesses to check in play)

- Muzzles are the front of the unit's body, 2/3 up (the muzzle joints aren't read). Shots from a spec unit
  ignore walls for their first 800 units (missiles: 20 ticks) so the giant tank's guns can fire out of its hull.
- The pod's missiles leave 67 degrees up and fly straight along their heading (the missile stepper isn't read).
  From straight in front of the tank they hit the tank's own front; from behind and the sides they reach you.
- The heavy guns' shot (class 7) isn't decoded: a plain shot at 700 a tick stands in.
- mt-short's 8 direction weights are a reading of the bytes at module `0x800A8798`; left / right may be swapped
  (ACG1PLUS live tests 89, 103).
- A unit's slot (for its think tick) is its number in the fight.
- Radio lines stay 3 seconds for `radio_idle` (the radio's own timing isn't read).
- Wrecks that keep smoking (m15) are drawn as a grey puff every 8 ticks (matched by eye).

## Not done (for chat 4)

`acr-mspec-check` lists the gaps per spec. Besides those:

- **Kinds:** `enemy-ac` (14 missions; `enemy-ac.md` §10 describes the record player), `big-mt`,
  `turret-b` (its range is a placement field nobody has traced: ACG1PLUS live test 101), `drone-missile`, `emitter-3`, `vehicle` (routes), and
  the four flyers (`flyer-gun-missile`, `hover-gun-shell`, `heli-gun-bomb`, `flyer-indoor`), which need a flying
  mover. Until a kind is played, its units keep the old MT / turret brain.
- **Conditions:** `hook_event` (route ends, watchers: the vehicles aren't played). Event points are imported now
  (`point` lines in `sections.txt`) and `player_in_box`, `point_gone`, `remove_point` work; pickups (using a point:
  m2 / m8 / m9 / m12 hidden parts, m9's container) and watcher points (class 0xF4) aren't played.
- **Actions:** `keep_alive`; `respawn_off` and placement flag `0x10` (respawning; m2).
- **Spawning by trigger zone** (placement flag bit 0): treated as spawning by section.
- **Out of area** (area boxes = event points of class 249) and the pause dialog's quit.
- **Sounds and music:** the missions engine's sound and music numbers aren't matched to the import's sounds yet
  (logged as `mission spec: sound 35`, `music 39`).
- Mission 1's own target picker; the final boss's own routines (m19); the enemy-AC shot tables.

## Adding a mission (chat 4)

1. In ACG1PLUS, finish the spec (`detail: "full"`): every event, condition and action from its module read, and
   every unit given a kind. Check it with `moa_spec_check.py --data OUT`.
2. Copy it to `data/missions/moa/` here. Run `acr-mspec-check`: anything listed (not "cosmetic") has to be
   added to the runner first: a kind in `k_kind_rules` + its brain, a condition in `cond()`, an action in
   `run_action()` (`acr_gen1_mspec.c`).
3. Add a test with a made-up map to `tests/test_gen1_mspec.c` (no game data in tests): its win path and at least
   one fail path.
4. Remove the map's hand-written case from `acr_gen1_mission.c` (it no longer runs once the spec is `full`).
5. Play it with `ACR_MISSION_SPECS=all` before marking it full, and compare with the real game (the log prints
   what the spec did: `mission spec: ...`).

## Ravens beaten in missions (as the MoA disc does it, 2026-11-30)

A spec's `raven_beaten` action takes that Raven out of the MoA arena list (`arena_mission_raven` ->
`acr_gen1_arena_mission_kill`, arena.toml keeps it): he isn't shown and can't be challenged; no win, no money. Once
MoA is finished, a mission kill does nothing. When the Final Mission (19, the end of MoA: confirmed by the owner) is
won, `arena_mission_game_end` -> `acr_gen1_arena_game_end`: every hidden Raven comes back unbeaten (first win pays as
usual), Nine-Ball (rank 1) leaves the list for good, and MoA counts as finished. Disc addresses and the reasoning:
`docs/ARENA.md` "Ravens beaten in missions". (Chat 4's default-win version was not the game's rule.)
