# AI pilot training

Owner's design (2026-12-03, project doc `claude/ai-training-mode.md`): the game learns how a player fights from
their own VS and Arena fights and builds an AI pilot that plays like them, mistakes included. The player opts in,
arms the pilot's own AC and can send it to the Community Arena (one entry per player).

Built in five steps. **Step 1: foundation and recording. Step 2: the analyzer** (summaries -> pilot, BEST FIT
base AC at 10 fights; "The analyzer" below). **Step 3: the GARAGE > AI PILOT screens. Step 4: the written
profile and SUBMIT** ("The written profile" below). Step 5: play-test fixes.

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

**Not a pilot number: holding fire when the stage is in the way** (`docs/AI.md`, "No shooting at the stage").
The brain's own rule, the same for every pilot, trained or not: no trigger while the shots' own way to the target
meets the stage (since 2026-12-04 judged from the barrels along the aim, not only chest to chest). The summary
records how long the stage stood between the two ACs (`blocked_ms`) but not shots fired into it, so a pilot
cannot pick the habit up from its player. (Owner, 2026-12-04: a learned "fires into cover" habit was looked at
and left out for now; it would need a new summary format.)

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
- `stage` (added 2026-12-05, still format 1): the stage's id + 1 (1 = the open floor); 0 in fights recorded
  before it (not known). Older games skip the key. Feeds the pilot's stage list (below).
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
phrase_format = 1        (the phrase list, acr_gen1_profile.h; 0: from before the lists, no lines)
rules = 35
fights = 12              (the relay refuses under 10)
phrases = [7, 70]        (the written profile: picked phrase numbers, the style line first)
stages = [27, 74]        (2026-12-05, optional: the stage ids the pilot has fight data for)
[pilot]
format = 1
react_ms = 220 ...       (every number, then the weapons in use)
ACRBUILD 1
[build] ...              (the build, as a share file without its player line)
```

`acr_gen1_arena_entry_write / _read`. In the list the game reads the pilot and flies it (`community_foe`:
`ai.pilot`); a pilot format it doesn't know flies as the balanced pilot. Games from before this read only the
`ACRBUILD` part, so they still show the entry. The profile text of an entry is its written profile, built
from this game's own phrase list (`acr_gen1_profile_text`); picks this game wouldn't write for that pilot
(`acr_gen1_profile_check`) or an older phrase format show a plain line instead. No share code anywhere in the
arena. Example: `relay/fixtures/arena-entry.txt` (written by the game; `test_gen1_community` fails if it
drifts).

Sent by GARAGE > AI PILOT > SUBMIT (step 4, "On the PC").

**Stages (owner, 2026-12-05).** Players fight differently on different layouts, so a pilot only fights where it
has data. `stages` lists the stage ids its kept fights (the newest 100) were on (`acr_gen1_trainer_stages`;
ascending, at most 32). Challenging it in ARENA > COMMUNITY ARENA offers only those stages in the challenge
window (`arena.c` `ask_stages`); NEXT after a win moves to the next pilot's first stage when it hasn't fought on
the current one. If none of its stages are in the challenger's import, the challenge is refused with a message.
No line or an empty list (an older entry, or a pilot whose fights all predate stage recording): any stage. SPAR
offers the same stages for your own pilot. The ranker still fights everyone on Green Silo (27).

## The written profile (step 4, `acr_gen1_profile`)

The profile text a Community Arena entry shows (owner, 2026-12-03): built from **phrase lists**, not typed text
or a text AI. `src/gen1/acr_gen1_profile.{h,c}`, no OS calls.

- **Strengths only.** Every line says what the pilot is good at, or its style in a good light. Weak areas show
  only as numbers in the player's own PILOT REPORT.
- **Traits** come from the **pilot's own numbers** (not the fight data, which never leaves the device), so the
  relay and every game can check them against the uploaded pilot. 23 traits (`k_rule` in
  `acr_gen1_profile.c`), each holding when all its rules hold, thresholds past the balanced pilot's numbers
  (a number the fights never moved is no strength):

  | # | Trait | Rule |
  |---|---|---|
  | 1-3 | close / mid / long range | `range` <= 1300 / 1301-3199 / >= 3200 (`range`: `dist_blade` with a blade habit, else `dist`) |
  | 4 | in the air | `hop` >= 15 |
  | 5 | the blade | `blade` >= 45 and a `weapon_blade` habit (the AI build has a blade it fought with) |
  | 6 | quick reactions | `react_ms` <= 170 |
  | 7 | sharp aim | `aim_err` <= 40 |
  | 8 | dodges fire | `dodge` >= 55 |
  | 9 | footwork | `strafe_ms` <= 1100 |
  | 10 | waits for a lock | `lock_wait` >= 100 |
  | 11 | full missile volleys | `missile_locks` >= 75 |
  | 12 | steady fire | `fire_gun` >= 80 |
  | 13 | missile pressure | `fire_missile` >= 85 |
  | 14 | presses when ahead | `ahead_push` <= -400 |
  | 15 | fights back when behind | `behind_push` <= -400 |
  | 16 | calm when behind | `behind_push` >= 400 |
  | 17 | holds its distance | `band` <= 250 |
  | 18 | boost dashes | `dash` >= 65 |
  | 19 | energy kept | `reserve` >= 40 and `overdrain` <= 10 |
  | 20 | backs off when hurt | `retreat_ap` >= 1 |
  | 21 | uses cover | `cover` >= 20 |
  | 22 | opens on the attack | `open_move` = 1 and `open_ms` >= 1500 |
  | 23 | well-rounded | always (the line for a pilot with no standout strength) |

- **Phrases** (`k_ph`, 75 lines, **format 1**): three wordings of each. **Style lines** (first in a text: the
  distance, the air, the blade; at most 50 characters) and **strength lines** (at most 48). Third person,
  short, dossier-like, like the disc's arena profiles (58 to 103 characters there, measured from the import).
  **Numbers are forever**: a line is never renumbered or reworded under its number; new lines go on the end.
  Changing or removing one is a new `ACR_GEN1_PROFILE_FORMAT`.
- **A text**: one style line and one to three strength lines, at most 100 characters, and it must wrap into the
  arena's profile box: **4 lines of 30 characters** (the box beside an emblem at 480p, `arena.c`
  `draw_profile`; without an emblem it has 36).
- **Three samples** (`acr_gen1_profile_samples`): traits ranked by how far past their threshold the pilot is;
  style lines put the blade and the air before the distance. Sample k uses wording k, starts its strengths at
  the k-th standout one and adds more while they fit; a pilot with none gets the well-rounded line. Sample 1 is
  the default. Examples (the trainer test's fitted pilots): "A BLADE SPECIALIST WHO HUNTS FOR THE CLOSE KILL.
  HOLDS FIRE FOR FULL MISSILE VOLLEYS." / "A MID-RANGE PILOT WHO TAKES ON ALL COMERS. A STEADY, WELL-ROUNDED
  PILOT."
- **Sent as phrase numbers** (`phrases = [...]`): every copy of the game builds the text from its own list, so
  there is nothing typed for the word filter to miss.
- **Checked** (`acr_gen1_profile_check`, the relay's `profileOk`): 1 to 4 known numbers, a style line first and
  strength lines after, no trait twice, at most 100 characters, every trait one the pilot has. The relay keeps
  each phrase's trait, kind and length and the trait rules (`TRAIT_RULES`, `PHRASES` in `worker.js`);
  `relay/test.mjs` reads both tables from `acr_gen1_profile.c` and fails if they differ. The game also checks
  the box's word wrap (the relay can't: it has no texts).
- **Refitting** rebuilds the samples; a pick that is no longer one of them gives way to sample 1 until the
  player picks again.

## Relay

- `POST /v1/arena`: an entry. One per player id: a new one replaces the old and keeps its code (and the owner's
  names; a taken-down one stays down). Refused: under 10 fights (403 `not enough fights`), unknown formats,
  a pilot number outside its range (the relay's ranges are the game's; the relay test reads them from
  `acr_gen1_pilot.c` and tries both ends of every one), profile lines that aren't a text the game would write
  for that pilot (400 `bad profile lines`: see "The written profile"), the word filter, bans, the daily
  limit. Body up to 8 KB.
- Stored in `builds` with `kind = 'arena'` (a column added on first use). `GET /v1/builds/<code>` answers 404 for
  them (no share codes for AI pilots).
- `/v1/community`: once a player has an entry, their older shared builds leave the arena (their codes still
  import). Older shared builds stay until then, or until the owner removes them.
- Admin page: entries show "AI PILOT (N fights)"; rename, take down, ban work as for builds.
- **Shared builds no longer feed the arena (step 4).** `POST /v1/builds` still gives a share code (IMPORT works
  as before), but the row is `kind = 'share'` and never goes in `/v1/community`. Builds shared before step 4
  (`kind` NULL) stay in the arena until their player submits an entry or uploads that build again (the
  re-upload keeps its code, becomes `'share'` and leaves the arena), or the owner removes them. The admin page
  shows code-only builds as **CODE ONLY** (their own tab); take down / ban / delete work on them as before.

## Ghost pilots (2026-12-16)

Coordinator's ask for the owner's "do more" night (2026-12-16): players upload their trained pilot with their build
and emblem, and others fight it offline as a ghost with that player's name and habits, **labelled as AI**. Upload,
offline fights and habits were already this section's Community Arena (the list is kept on the PC); this adds:

- **The emblem picture goes with it.** SUBMIT now takes the garage's emblem with the names (the SUBMIT page shows an
  `EMBLEM` line). A picture of the player's own (`u:...`, only their PC has it) is packed as the online emblems are
  (`src/net/acr_emblem_wire.h`, at most 24 KB) and sent as `emblem_picture = "<base64>"` in the entry's head
  (`acr_emblem_wire_b64_encode`). Disc emblems still go by name only (no disc data on the relay).
- **Relay:** `takeEmblem` checks the picture whole (`emblemWireOk`: an "EW" 1 picture that unpacks to exactly its
  side, every index in its palette; 400 `bad emblem picture`), keeps it in the `emblem` column and stores the entry
  with `emblem_pic = "<8 hex>"` (FNV-1a, as `acr_emblem_wire_check`) in its place. A new entry without a picture
  drops the old one; a player's own `emblem_pic` line is dropped. `GET /v1/emblems/<code>` serves `emblem=<base64>`
  only while the entry is in the arena list. Upload limit: 8 KB entry + the picture line.
- **Game:** `acr_gen1_community_entry.emblem_pic`. `arena.c` (`pic_poll`, `comm_emblem`) fetches each listed
  picture once while COMMUNITY ARENA is open, checks it against `emblem_pic`, and keeps it as
  `ghost-emblem-<check>.ew` in the pref folder, so it shows offline from then on: on the profile, on the ghost's
  shoulder in the fight. GRAPHICS > PLAYERS' EMBLEMS HIDE hides these pictures too.
- **Labelled as AI.** Every Community Arena pilot is AI (a trained pilot, or the hard AI for older shared builds):
  the list's column reads AI PILOT, the profile's label AI PILOT with **PLAYER'S AI GHOST** (amber) or **FLOWN BY
  HARD AI** under the AC name, the pilot name has **(AI)** after it wherever it goes (fight intro, results,
  REPORT), and the intro card says **GHOST MATCH**.
- **Moderation:** the owner's page shows the picture on the entry's card and has **REMOVE PICTURE**
  (`POST /v1/admin/builds/<code>/nopicture`); reports, approval, take down and bans cover the picture with its entry.
- Not changed: co-op is never recorded; Xbox has no AI pilot training; the ranker ignores pictures.

## Rankings

Each entry flies with its own pilot (fighter 0's was the opponent's until now; both were balanced, so the same).
Each pair fights on a stage both pilots know (owner, 2026-12-06; `acr_gen1_rank_pair_stage`): Green Silo when both
have fought there (or list no stages), else the lowest stage both list, Green Silo if they share none.
An entry that changes under its code (a re-submission) is fought again: the ranker keeps each code's
fingerprint (the entry's text) in `ranker/builds.txt` and drops the old results of a code whose fingerprint
changed. Codes it hasn't seen before keep their results.

## The analyzer (step 2, `acr_gen1_trainer`)

`src/gen1/acr_gen1_trainer.{h,c}`: no OS calls, integer maths only, so the same fights give the same pilot on
every machine. Two stages, each usable alone.

**1. Stats** (`acr_gen1_trainer_stats`): the fights pooled into plain numbers (also what step 3's PILOT REPORT
draws). Newest first by `seq`, at most 200; a fight's weight halves every 10 newer fights
(`ACR_GEN1_TRAIN_HALF`); fights on the leg type of the AC the pilot is for count 4 times
(`ACR_GEN1_TRAIN_LEGS`). Among them:
- **The distance it fights for** (`push_dist`, with a blade fitted `push_blade`, without `push_noblade`): the
  distance where the player stops backing off and starts closing in, read from forward / back held in each
  distance bin. The distance a fight actually happens at is a tug of war with the other side, so it hides the
  player's own wish (a pilot that wants 900 ends up at about 1500 against the balanced pilot). A run of bins where
  they did neither much is the dead band (`push_zone`, its half width).
- Air, strafing (sides, average time on one side), boosts a minute, hops, dashes, burst length, energy at a
  boost start / let-go / landing, overdrains, boosts while threatened, missile reactions, box-to-first-press
  (also from gun fights alone: missiles wait for locks), lock waits, time in the lock box, AP standing, low AP,
  the opening (and how many fights agree with it).
- Per weapon (slot + part): time in hand and share, where it is held (`held_bin`), presses a minute, press
  distance and aim, out of reach, unlocked, hits, average / most missile locks, blade whiffs.

**2. Pilot** (`acr_gen1_trainer_pilot`): every number starts at the balanced pilot's and moves only with enough
data (15 s of fights at all, 30 s for movement habits, 5 presses for weapon habits...). The conversions are
tables measured by flying AI pilots with known numbers (the balanced pilot with one number changed, ten 60 s
fights against the balanced pilot) and reading them backwards:

| Number(s) | From |
|---|---|
| dist, dist_blade, band | the distance it fights for; the dead band's half width (x 0.9; a single bin: 350) |
| strafe_right, strafe_flip, strafe_ms | the favourite side (only past 42 / 58 %); time on one side ~ (strafe_ms + 480) / change chance |
| dodge | boosts a minute while threatened (94 -> 0 %, 256 -> 35, 456 -> 100) |
| hop, chase_hop | hops a minute (chase_hop = 3 x hop, as balanced) |
| dodge_ms and the other burst lengths | the average boost (540 ms -> 300, scaled together) |
| reserve, boost_floor, overdrain | energy at boost starts (10th percentile; only with 10+ boosts a minute), at let-goes, overdrains per boost |
| dash | dashes a minute spent past 3000 (only with 10 % of the time there) |
| react_ms, sight_ms | box to first press (gun fights; with missiles, against the balanced pilot's for the same mix); past 561 ms the rest is sight_ms |
| aim_err | time with the target in the lock box (any weapon), averaged with the aim at gun presses |
| fire_gun, lock_wait | gun presses a minute against what the reaction gives; unlocked presses (only many move it); few presses, many unlocked and a good aim: a trigger holder (100 %) |
| fire_missile, missile_locks | volleys a minute against the balanced pilot's at this lock wait; average / most locks |
| waste, missile_react_ms | presses out of reach; missile reactions past 550 ms |
| blade, blade_reach | swings a minute spent close; press distance x 1.4 |
| ahead_push, behind_push | the average distance ahead / behind on AP against even (300+ apart, 10 % of the time each) |
| retreat_ap, retreat_dist, cover | low AP (8 s): backing off 15 % more than usual; staying out of sight more |
| open_* | only a routine 70 % of the fights share |

Per weapon (the parts in the AC's weapon slots that the fights have): its distance (the pilot's, moved by where
that weapon was held against all), its keenness, and its choice bias: the biases (steps of 5) that make the
brain's own weapon scoring pick, at each distance, the weapon the player held there most. A weapon that was fitted
but hardly used gets a habit too (a negative bias). The general missile / gun biases go to 0 then.

**What it can't see** (the frozen summary doesn't hold it): how long the trigger is held (so a trigger holder
and a rare shooter can look alike; the unlocked share tells them apart), whether a player stands still instead
of strafing (the brain always strafes), the reaction of a missile user (the lock wait hides it).

**Parts with data and BEST FIT** (`acr_gen1_trainer_parts`, `_confidence`, `_best_fit`): weighted time and fights
per part and slot (confidence 2 = 3+ fights and 60 s, 1 = less, 0 = none). BEST FIT starts from the whole AC
fought with most (that passes the VS START check), then puts in each slot (legs first, then core, arms, weapons,
head, booster, generator, FCS) the part used most there, an empty slot counting as a choice too, where the AC
still passes the check. Names, paint and emblem come from the player's garage.

**Checked** (`tests/test_gen1_trainer.c`): six scripted pilots (brawler, sniper, flyer, sloppy, gunner,
camper) fight 12 times, get fitted, and fight 12 more next to their originals: every fitted pilot is less
unlike its original than the balanced pilot is (about 40 % as unlike overall), and the standout habits come back
(brawler close with the blade, sniper far, flyer jumps and favours the right, sloppy aims badly, gunner avoids
its missiles, camper holds a wide band). With guns only, distances 900-3500 come back within 450 and a slow,
off-target pilot is read as slow and off target. Newer fights win over older ones, the AC's leg type wins, the
same fights give the same pilot, bad numbers still give a valid one.

## On the PC

- **Opt-in** (per save): GARAGE > AI PILOT (after AC TEST). The first time it explains what is recorded and
  asks OPT IN / NO THANKS; B is not an answer (asked again). NO THANKS removes the GARAGE entry; from then on
  SYSTEM shows AI PILOT TRAINING: OFF / ON (A switches it; ON brings the GARAGE entry back). Switching it off
  keeps everything recorded.
- **Recorded:** 1v1 only: versus (split screen; online only your own fighter) and Arena fights (Phantasma, MoA,
  MoA Sub-Arena, Community, Ex). Not: co-op (an Arena fight with a partner, split screen or online; owner,
  2026-12-06: play there is too different from a normal 1v1), Rogue Arena, missions, AC TEST, rankings. The HUD's REC marker shows in the recorded player's view.
- **Counted (2026-12-05):** a win or a loss after at least 5 s of fighting **and engaged**: the player pressed a
  weapon or swung at least 3 times and moved (forward / back / strafe / boost) for at least 2 s
  (`acr_gen1_rec_engaged`). Was 15 s: fast-kill builds died before that and nothing was recorded. Not a draw,
  a give-up, leaving a split screen fight, a disconnect, an idle fight or anything shorter. The log says
  "not engaged" or "too short". Each counted round is a fight (a versus of several rounds gives several). The
  analyzer already weighs by fighting time, so a short fight moves the habits less than a long one.
- **Files:** `ai-pilot/<save file name>.toml` in the save folder: the answer, the count, from 10 fights the
  fitted pilot (`pilot_fights`, `[pilot]`) and its AI build (an `ACRBUILD` section), then the newest 100
  summaries. Never uploaded. Saves, LOAD and NEW GAME don't touch it.
- **Training done** (step 2): at the 10th counted fight the base AC is assembled (BEST FIT) and the pilot fitted
  to it; every counted fight after that fits it again. A save that had 10 fights before step 2 is fitted when
  GARAGE > AI PILOT opens. The log says "ai pilot: pilot fitted from N fights (distance, band, dodge, aim,
  react)".
- **Past 10 fights**: recording never stops at 10. Every counted fight after it is kept (the newest 100) and the
  pilot is fitted again; newer fights count more. The page's title becomes TRAINED ON N FIGHTS.
- GARAGE > AI PILOT (step 3) shows TRAINING x / 10, the ten boxes, what was seen so far (before training) or
  "fitted from N fights" and the AC's name (after), then the section's list: PILOT REPORT, AI BUILD,
  PROFILE TEXT, SPAR, SUBMIT, DATA. Crossed out until they can open: PILOT REPORT until the first fight, the
  rest but DATA until the pilot is fitted (10 fights). A on a crossed row says why in the footer. Code:
  `ai_pilot_pages.inc` (included by `ai_pilot.c`).
- **PROFILE TEXT** (step 4): the pilot's three written profile samples, each in a box of the arena's own size
  and word wrap (30 characters, 4 lines), so what is picked is what the Community Arena shows. A picks one
  (saved as phrase numbers, `profile = [...]` in the save's file); none picked = sample 1 (the default). The
  number in green with a square is the one in use. When the pilot is fitted again and the picked text is no
  longer among the three, sample 1 stands and the page says "THE PILOT LEARNED MORE: NEW SAMPLES. PICK AGAIN."
- **SUBMIT** (step 4): what will be sent (the pilot and AC names from the player's garage, the fight count, the
  profile text in use, STAGES: the stages it has fought on, which challengers are limited to), whether the AI build passes VS START, and a SUBMIT button (UPDATE once sent from this
  save). A opens SEND YOUR AI PILOT? (NO / YES, NO first); YES posts the entry (`/v1/arena`) and the footer
  says SENT / UPDATED or the relay's reason (a refused name: rename in the garage and submit again). The
  names come from the garage so a refused name can be fixed with RENAME; the AI build takes them too. The
  player id is the save's own (the one shared builds use, made here if the save has none; the AI pilot file
  keeps a copy until the save is saved). B is ignored while sending.
- **PILOT REPORT**: five pages (LEFT / RIGHT): OVERVIEW (wins, modes, the AC's leg type, time ahead / even /
  behind on AP and how often it closes in there, retreating at low AP, the first 5 seconds), DISTANCE (time
  at each distance bin as columns, the distance it pushes for boxed, closing in / backing off, air, above /
  below, strafing, side changes), BOOSTER (boosting, boosts / hops / dashes a minute, boost length, energy at a
  boost start / let-go / landing, overdrains, under fire, missile dodges), WEAPONS (sight to shot, switches,
  lock time and losses; per weapon, most held first: in hand, hits, distance, out of reach, shots without a
  lock, missile locks, blade hits and swings), PARTS (each slot's most used part and its share of the
  fighting time, +N other parts used). All from `acr_gen1_trainer_stats` / `_parts`. Every bar has the same
  colour and no text calls a number weak (owner's rule: weak areas show only as numbers here).
- **AI BUILD**: the 11 slots of the pilot's own AC. LEFT / RIGHT cycles the parts the pilot has data for in
  that slot (owned or not; NONE too for slots that may be empty), by the game's fitting rules (parts that
  can't go together come off). The part's
  fights are on the right; **amber = little data** (`acr_gen1_trainer_confidence` 1: under 3 fights or 60 s).
  BEST FIT (last row) builds it again from the parts used most. The page says PASSES VS START or the game's
  reason (weight, energy, incomplete). B keeps the build and fits the pilot to it again (its per-weapon
  habits go to the new weapons; its leg type's fights count more).
- **Option parts are placed automatically** (owner, 2026-12-03), never picked: each option the player had
  fitted for at least half of the fighting time (newer fights weigh more), most used first, while the core
  has slots for it; never SP-MODERN. Placed again at every refit, after every AI BUILD change and BEST FIT,
  and when the section opens (builds from before this rule). AI BUILD shows how many.
- **SPAR**: fight your own pilot as it is now. STAGE: the fight stages this import has (preview); FIGHT. Your garage's AC against the AI build flown by the pilot (the
  hard brain with its numbers, as a Community Arena entry), with the AI build's options and paint, no time
  limit. Refused while your AC or the AI build fails VS START (the page says which and why), and in split
  screen / two hubs / online. `g_rogue_fight` 5 in `main.c`: **not recorded, booked nowhere** (no ladder,
  record, Community Arena list, rankings or online co-op). After the fight: back to SPAR with "SPAR OVER: YOU
  WON / YOUR AI PILOT WON / A DRAW".
- **DATA**: fights counted, summaries kept, when the pilot was fitted, recording on / off, a note that it
  keeps learning past 10; RESET AI PILOT with a NO / YES box ("cannot be undone"). The reset deletes the
  fights, the pilot, its AI build and the profile pick (TRAINING 0 / 10); the answer (recording on / off) and
  the Community Arena entry stay.
- **No snapshots** (the first build of step 3 had them; the owner never asked for them, removed the same
  day). A leftover `ai-pilot/<save>-snapshots.toml` is deleted when the save's file is read.
- **Ready**: at the 10th fight a RAVEN NET mail "AI PILOT READY" (system thread, no NEW MAIL notice, as the
  update mails) and the GARAGE's AI PILOT entry glows amber until the section is opened (`ready_seen` in the
  save's file).

## Testing

- `ctest` (gen1_pilot, gen1_trainer, gen1_community, gen1_rank, gen1_profile) and `node relay/test.mjs`
  (the relay test also checks its phrase and trait tables against `acr_gen1_profile.c`).
- SUBMIT against a relay on this PC: `ADMIN_KEY=<16+ characters> node relay/dev_server.mjs 8787` and run the game
  with `ACR_RELAY=http://127.0.0.1:8787`. Main page rows from PILOT REPORT: PROFILE TEXT 2 downs, SUBMIT 4.
  In a key script, mind the commas: `wait` glued to the next key (`waitok`) is read as a plain wait.
- On screen (`docs/` headless notes): a fresh save first shows a NEW MAIL notice (`ok` first). GARAGE > AI PILOT
  is 6 downs from ASSEMBLY.
- A fitted pilot fast (step 3): record two or three fights (`ACR_AIPILOT_TEST=1 ACR_ROGUE_AUTOWIN=1
  ACR_AUTOEND_MS=25000 ACR_AIPILOT_MIN_MS=3000 ACR_HOLD=...`, SUB ARENA: `left, down, down, down, down, ok, ok, ok, ok, ok`
  from the hub), copy their `[fight]` sections into one file up to 9 (`fights = 9`, `seq = 9`), record the
  10th. The first press after a page opens is often lost in a key script: send a harmless one first (`left`
  on the main page, `lb` elsewhere). Rows from the main page's PILOT REPORT: AI BUILD 1 down, SPAR 3, DATA 1
  up.
- `ACR_AIPILOT_TEST=1` lets a fight ended by `ACR_ROGUE_AUTOWIN` / `ACR_AUTOEND_MS` count with that result;
  `ACR_AIPILOT_MIN_MS=<ms>` changes the 5 s rule (the engaged test still applies). Example: SUB ARENA from the hub (`left`, 4 downs, `ok, ...`; hub order since 2026-12-04)
  with `ACR_AUTOEND_MS=40000 ACR_HOLD="1,1,1,0,1"` at 640x360 records one fight.

## Way back

`docs/CHANGELOG.md`, "AI pilot training, step 1", "step 2", "step 3" and "step 4", and 2026-12-16 "Ghost pilots".
