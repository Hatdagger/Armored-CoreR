# AI pilot training

Owner's design (2026-12-03, project doc `claude/ai-training-mode.md`): the game learns how a player fights from
their own VS and Arena fights and builds an AI pilot that plays like them, mistakes included. The player opts in,
arms the pilot's own AC and can send it to the Community Arena (one entry per player).

Built in five steps. **Step 1 (this doc's first version): foundation and recording.** Steps 2-5: the analyzer
(summaries -> pilot, BEST FIT base AC at 10 fights), the GARAGE > AI PILOT screens, the written profile and
SUBMIT, play-test fixes.

## What step 1 adds

| Part | Where |
|---|---|
| Pilot profile: the hard brain's numbers | `src/gen1/acr_gen1_pilot.{h,c}` (part 1), `acr_gen1_ai.{h,c}` |
| Per-fight summary (FROZEN, format 1) and its recorder | `acr_gen1_pilot.{h,c}` (parts 2, 3) |
| Community Arena entry (`ACRARENA 1`) | `acr_gen1_community.{h,c}` |
| Ranker flies each entry with its own pilot; re-fights a changed entry | `main.c` (rank start), `arena.c`, `ranker.c`, `acr_gen1_rank.{h,c}` |
| Relay: `POST /v1/arena`, one entry per player | `relay/worker.js` |
| Recording in fights, fight counter, REC marker | `src/platform/sdl3/ai_pilot.{h,c}`, `main.c` |
| Opt-in: GARAGE > AI PILOT, SYSTEM > AI PILOT TRAINING | `ai_pilot.c`, `garage.c` |
| Tests | `tests/test_gen1_pilot.c`, `test_gen1_community.c`, `test_gen1_rank.c`, `relay/test.mjs` |

## The pilot profile (`acr_gen1_pilot`, format 1)

The hard (utility) brain now decides with a pilot: every number it used to work out from the six sliders and
the skill. `acr_gen1_pilot_from_sliders` gives the numbers the sliders always meant, and a profile with no pilot
(`pilot.present` 0, every disc opponent and every older Community Arena build) gets exactly that. So nothing
plays differently: `test_gen1_pilot` checks six whole fights against fingerprints taken on main before this
change, and 36 real rank fights (MoA import, Green Silo, best of 5) came out the same to the step. No
`ACR_REPLAY_RULES` change.

Numbers (balanced = sliders 50, skill 50; ranges are the ones uploads are clamped to and the relay checks):

| Number | Balanced | Range | What |
|---|---|---|---|
| react_ms, react_spread | 220, 80 | 60-700, 0-400 | time between decisions |
| aim_err | 60 | 0-300 | facing error, facing units (4096 a turn) |
| dist, dist_blade | 2400, 2400 | 300-9000 | distance it keeps (with a blade fitted: dist_blade) |
| band, lively | 450, 25 | 50-2000, 0-100 | dead band around it; % chance to move anyway |
| strafe_flip, strafe_ms, strafe_spread | 51, 1700, 700 | | % to change side, how long a side is held |
| strafe_right | 50 | 0-100 | side it favours when it changes (50: just flips, as before) |
| dodge, dodge_ms, dodge_spread, dodge_hop | 35, 300, 400, 25 | | boost when threatened; % of those that jump |
| dash, dash_gap, dash_ms, dash_spread | 46, 1500, 500, 600 | | boost to close a gap past dist + dash_gap |
| hop, hop_ms, hop_spread | 4, 700, 300 | | jumps for no reason |
| chase_hop, chase_height, chase_ms, chase_spread | 12, 400, 600, 400 | | jumps after a target higher than chase_height |
| reserve, reserve_blade, boost_floor | 27, 1, 20 | % of energy | kept before a boost (plus the blade's cost); let go below |
| missile_bias, gun_bias, cannon_bias, stay_bonus | 0, 0, -12, 8 | | weapon choice scores |
| lock_wait, missile_locks | 50, 50 | % | waits for a gun lock; extra missile locks wanted |
| fire_missile, fire_gun, fire_rocket | 70, 65, 65 | % | keenness to fire |
| plant_ms, plant_spread | 1500, 1500 | | time kneeling with a cannon |
| blade, blade_reach, blade_cone, blade_wait | 21, 760, 400, 400 | | blade chance, reach and angle it tries from, wait between |
| hurt_ms | 800 | | a hit counts as a threat this long |
| missile_react_ms | 0 | 0-3000 | missiles count as a threat only after this long (a slow reaction) |
| sight_ms | 0 | 0-3000 | the target in the lock box is acted on only after this long |
| waste | 0 | % | fires with the target past the weapon's reach |
| overdrain | 0 | % | a boost runs on past boost_floor until the energy is gone |
| ahead_push, behind_push | 0, 0 | -3000-3000 | distance change when ahead / behind on AP (10 % either way is even) |
| retreat_ap, retreat_dist, cover | 0, 0, 0 | | below retreat_ap % AP it backs off retreat_dist further; out of sight, cover % chance to stay put |
| open_ms, open_move, open_strafe, open_boost, open_hop | 0 | | opening routine for open_ms from the round's start (READY's second included) |

Per weapon (`weapon_arms`, `weapon_hand`, `weapon_back_l`, `weapon_back_r`, `weapon_blade`): `[part, dist,
bias, fire]`: the distance it keeps with that weapon (0: the pilot's), a score added when choosing it (-50..50)
and its keenness (0: the pilot's). Habits apply only to the same part in that slot (weapons now carry `slot` and
`part`, `acr_gen1_weapon`). Text: `acr_gen1_pilot_write` / `_read`; the new habits stay at 0 for slider pilots and
cost no random numbers while 0.

## The per-fight summary (FROZEN, `ACR_GEN1_REC_FORMAT` 1)

One `[fight]` section per recorded fight, `key = value` lines; weapon fields as `w<N>_<field>`. Change only with a
new format number and a reader for the old one. All numbers are unsigned. Times in ms of fighting (from GO).

- About the fight: `format, rules` (ACR_REPLAY_RULES), `seq` (the save's running number; newer = larger),
  `mode` (1 versus, 2 ranked arena, 3 Community, 4 Ex), `result` (1 win, 2 loss, 3 draw), `live_ms`,
  `ap_left, foe_ap_left` (%), `legs, foe_legs` (ACR_GEN1_LEGS_*), `parts` (11, slot order, 255 none),
  `options`, `analog` (sticks used).
- Distance bins (10): < 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000, more. `range_ms[10]`,
  `fwd_ms[10]`, `back_ms[10]` (forward / back held, by distance).
- Movement: `ground_ms, air_ms, above_ms, level_ms, below_ms` (target 300+ higher, within, lower),
  `strafe_l_ms, strafe_r_ms, strafe_none_ms, strafe_flips`.
- Booster: `boost_ms, boosts, hops` (from standing still on the ground), `dashes` (forward, past 3000),
  `threat_boosts, air_boost_ms`; energy bins (10, tenths of capacity): `boost_start_e[10], boost_end_e[10],
  land_e[10]`; `drains` (overdrains).
- Threats: `threat_ms` (locked on, missiles coming, a blade swinging at us), `missiles_seen, missile_react_ms,
  missile_reacts` (time to a boost or side change), `missile_hits` (AP lost with missiles in the air).
- Weapons: `switches, box_ms, locks, lock_wait_ms, locks_lost, react_ms, reacts` (box to first press),
  `blade_swings, blade_hits, blade_far` (swings from past 760).
- AP standing (ahead / even / behind): `stand_ms[3], stand_fwd_ms[3], stand_back_ms[3], stand_dist[3]`
  (distance x seconds).
- Low AP (< 30 %) and cover: `low_ms, low_back_ms, low_blocked_ms, blocked_ms` (stage between us).
- Opening (first 5 s after GO): `open_fwd_ms, open_back_ms, open_l_ms, open_r_ms, open_boost_ms, open_air_ms,
  open_dist_start, open_dist_end, open_first_slot` (first weapon fired: slot + 1).
- `weapons`, then per weapon: `slot, part, kind` (0 gun, 1 missile, 2 blade), `straight, stance,
  held_ms[10]` (in hand, by distance), `presses, press_dist, press_aim` (sums), `out_of_reach, unlocked`,
  `hits, damage` (the target's AP dropping within 3 s of the weapon's last press; blade 1.5 s),
  `locks_at_fire[8]` (missiles), `whiffs` (blade swings that took no AP).

Recorder: `acr_gen1_rec_start / _step / _finish`. It reads what the player saw through the same view the AI
gets (`acr_gen1_ai_look`), so original controls and Dual Analog record alike. Online it samples once a frame
(the latest step's controls); offline every step.

## The Community Arena entry (`ACRARENA 1`)

```
ACRARENA 1
player     = "<16 hex>"
pilot_format = 1
phrase_format = 0        (no profile lines yet: step 4 adds the phrase lists)
rules = 35
fights = 12              (the relay refuses under 10)
phrases = []             (picked phrase numbers)
[pilot]
format = 1
react_ms = 220 ...       (every number, then the weapons in use)
ACRBUILD 1
[build] ...              (the build, as a share file without its player line)
```

`acr_gen1_arena_entry_write / _read`. In the list the game reads the pilot and flies it (`community_foe`:
`ai.pilot`); a pilot format it doesn't know flies as the balanced pilot. Games from before this read only the
`ACRBUILD` part, so they still show the entry. The profile text of an entry has no share code. Example:
`relay/fixtures/arena-entry.txt` (written by the game; `test_gen1_community` fails if it drifts).

Nothing sends entries yet (SUBMIT comes in step 4).

## Relay

- `POST /v1/arena`: an entry. One per player id: a new one replaces the old and keeps its code (and the owner's
  names; a taken-down one stays down). Refused: under 10 fights (403 `not enough fights`), unknown formats,
  phrases before the phrase lists, a pilot number outside its range (the relay's ranges are the game's; the
  relay test reads them from `acr_gen1_pilot.c` and tries both ends of every one), the word filter, bans, the
  daily limit. Body up to 8 KB.
- Stored in `builds` with `kind = 'arena'` (a column added on first use). `GET /v1/builds/<code>` answers 404 for
  them (no share codes for AI pilots).
- `/v1/community`: once a player has an entry, their older shared builds leave the arena (their codes still
  import). Older shared builds stay until then, or until the owner removes them.
- Admin page: entries show "AI PILOT (N fights)"; rename, take down, ban work as for builds.
- Shared builds (`POST /v1/builds`) are unchanged for now: they still go into the arena until step 4 moves
  SUBMIT to the AI PILOT section.

## Rankings

Each entry flies with its own pilot (fighter 0's was the opponent's until now; both were balanced, so the same).
An entry that changes under its code (a re-submission) is fought again: the ranker keeps each code's
fingerprint (the entry's text) in `ranker/builds.txt` and drops the old results of a code whose fingerprint
changed. Codes it hasn't seen before keep their results.

## On the PC

- **Opt-in** (per save): GARAGE > AI PILOT (after AC TEST). The first time it explains what is recorded and
  asks OPT IN / NO THANKS; B is not an answer (asked again). NO THANKS removes the GARAGE entry; from then on
  SYSTEM shows AI PILOT TRAINING: OFF / ON (A switches it; ON brings the GARAGE entry back). Switching it off
  keeps everything recorded.
- **Recorded:** versus (split screen; online only your own fighter) and Arena fights (Phantasma, MoA, MoA
  Sub-Arena, Community, Ex; split screen co-op on each player's own save). Not: Rogue Arena, missions, AC TEST,
  rankings. The HUD's REC marker shows in the recorded player's view.
- **Counted:** a win or a loss after at least 15 s of fighting. Not a draw, a give-up, leaving a split screen
  fight, a disconnect or anything shorter. Each counted round is a fight (a versus of several rounds gives
  several).
- **Files:** `ai-pilot/<save file name>.toml` in the save folder: the answer, the count, the newest 100
  summaries. Never uploaded. Saves, LOAD and NEW GAME don't touch it.
- GARAGE > AI PILOT shows TRAINING x / 10, the ten boxes, what was seen so far (fights, wins, modes, ground /
  air, the distance most fought at) and the section's pages crossed out (step 3 builds them).

## Testing

- `ctest` (gen1_pilot, gen1_community, gen1_rank) and `node relay/test.mjs`.
- On screen (`docs/` headless notes): a fresh save first shows a NEW MAIL notice (`ok` first). GARAGE > AI PILOT
  is 6 downs from ASSEMBLY.
- `ACR_AIPILOT_TEST=1` lets a fight ended by `ACR_ROGUE_AUTOWIN` / `ACR_AUTOEND_MS` count with that result;
  `ACR_AIPILOT_MIN_MS=<ms>` lowers the 15 s rule. Example: MoA SUB-ARENA from the hub (`left, down, ok, ...`)
  with `ACR_AUTOEND_MS=40000 ACR_HOLD="1,1,1,0,1"` at 640x360 records one fight.

## Way back

`docs/CHANGELOG.md`, "AI pilot training, step 1".
