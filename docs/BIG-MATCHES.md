# Big matches (16 real ACs, 30 ACs in missions)

Owner, 2026-12-12: "Can we get huge matches into our game like 30 players", then "Increase player count to 16
for real players and 30 for in mission. I want to add coop or 2v2 missions", "Or versus missions with squads of
up to 3 or 4" "Per side". Inspired by NineBreaker PC's 16-AC Versus.

## The plan

| Step | What | State |
| --- | --- | --- |
| 1 | Missions hold 30 ACs (AC units); C35 Thirty ACs (2026-12-13: cut to Raider Waves, 16 raiders in 4 waves of 4) | done, PR 396 |
| 2 | The fight engine holds 16 real ACs on up to 16 teams (free-for-all too); `--big` test fights | done, PR 397 |
| 3 | Host-runs-the-game online mode: the engine part (`src/net/acr_hostrun.{h,c}`) and its tests | done, PR 398 |
| 3b | ... hooked into the game: a 16-PC link and lobby (`net_party`), the match, the HUD, NETWORK screen rows | done, PR 399 |
| 4 | Big matches on the online lobby list and briefing codes (the relay), so no port forward is needed | later |
| 5 | Co-op missions online: up to 4 players against one of our own missions | done, PR 403 |
| 5b | Versus missions online (squads up to 4 a side) | done, PR 409 |
| 5c | Co-op Arena: 2-4 players against as many copies of one arena opponent | done (2026-12-15) |

Rollback (`docs/NETPLAY.md`) stays the 1v1 / 2-player co-op mode, and lockstep (`docs/LOCKSTEP.md`) stays a 2-4
machine LAN mode (`ACR_LS_PLAYERS` is 4): neither works well past a few players, so 16 players need step 3.

## Host-run netplay (step 3)

`src/net/acr_hostrun.{h,c}`, no sockets or clocks (as the rollback and lockstep code). The host decides and
never waits:

- Each step the host takes every guest's pad if it came in time, else their last one (held controls kept; a
  press that came late is used at the next step), runs the step, and sends every guest the pads it used.
- Every guest runs the same match from those pads (the fight is deterministic), so all machines end with the
  host's fight. To show its own controls at once, a guest runs ahead of the host's pads by guessing (its own
  real pads, everyone else's held), as rollback does, each frame.
- A guest's clock is kept a little ahead of the host's (`acr_hr_adjust`: hold back a frame or run an extra
  step), so its pads reach the host before their step; on a link where they still come late the guest aims
  earlier (up to 12 steps).
- A step's pads go out as only the ones that changed since the step before, so 16 players cost little.
- A player who leaves is flown by the AI (`rules.ai[p]`) from the next step on every machine (the host's pads
  carry the AI mask). AI seats can also be filled from the start (`rules.ai_mask`).
- Desync check every 60 steps: the host sends its hash, a guest compares and reports a mismatch.
- `acr_gen1_match_rules.human_mask` (new): the fighters whose controls are used; the host-run mode sets it so
  players 2-15 are people too (0 keeps the old rule).

From `tests/test_hostrun.c` (60 steps a second; "late" = steps the host ran with a guess for a guest):

| Link | Players | Late at the host | Host upload | Each guest's upload |
| --- | --- | --- | --- | --- |
| LAN | 16 | 0.5% | 0.7 Mbit/s | 15 kbit/s |
| 40 ms, 2% loss | 16 | 1.3% | 1.8 Mbit/s | 30 kbit/s |
| 90 ms, 5% loss | 16 | 4% | 3.8 Mbit/s | 57 kbit/s |
| 150 ms, 10% loss | 16 | 14% | 5.9 Mbit/s | 89 kbit/s |

Every guest ends with the host's match in every case, and a guest with different data is caught at the first
check. A guest re-runs about as many steps a frame as its round trip is long; a 16-AC step costs about
0.09 ms on Green Silo (measured with `--big 16`), so 12 steps are about 1 ms a frame on a PC.

## The big match link (step 3b)

`src/platform/sdl3/net_party.{h,c}`: one UDP port (7779, so a 1v1 host can run beside it), the host and up
to 15 guests. Guests talk only to the host.

- Lobby (packets start `ACRP`): a guest sends JOIN four times a second (data check, build, its AC, names,
  paint). The host answers with SEAT (the guest's seat, players, ACs, teams, stage and its data check) and, while
  the guest lacks it, the whole roster (one ENTRY per seat). A guest with other data, another build, a full or
  started match is refused with the reason. Seats are numbered in join order; one who leaves the lobby (or is
  quiet for 5 s) is taken out.
- Start: the host fixes the roster and a random seed. Each guest starts once it holds the final roster; the host
  once every guest has said so, or after 5 s with the missing ones flown by the AI from the first step.
- Match (`main.c`, `g_party`): seat k flies fighter k (the host is 0), the AI fills the seats after the players
  with copies of the players' builds in turn (in the game's AI colours), fighter k on team k % teams, each team together
  in a line across a ring (`big_spawn`), with the team intro (docs/FIGHT-INTRO.md) when the host's FIGHT INTRO is on. 2-minute rounds, 5 s between them, the round's text says which team took it. Each player's
  SP-MODERN option and paint travel with their build.
- A guest that goes quiet for 5 s (or says goodbye) is flown by the AI on every PC; the HUD says how many left.
  The host leaving ends it for the guests ("THE HOST LEFT"). Desync and lost-host notices as in 1v1.
- No AI pilot training data is recorded in big matches (only normal 1v1 counts).

Start one from MULTIPLAYER > NETWORK: HOST has a BIG MATCH part (ACS 2-16 with the AI in the empty seats, TEAMS
2-16 or FREE-FOR-ALL, STAGE, HOST A BIG MATCH); JOIN has JOIN A BIG MATCH AT THIS ADDRESS (type the host's
address first). Over the internet the host forwards UDP port 7779 to their PC (no lobby list or briefing codes
for big matches yet). Or from the command line:

```
armored-corer <import> --party-host [port] --party-acs 16 --teams 4 --stage 27    (A / Enter starts)
armored-corer <import> --party-join 192.168.1.20[:7779]
```

`--party-acs N` is how many ACs the match has (players + AI, 2-16), `--teams T` 2-16 (16 = free-for-all).
Testing: `ACR_PARTY_START=N` on the host starts once N players are in; `ACR_NET_MENU=1` opens the NETWORK screen at once; `--net-lag MS` / `--net-loss PCT` fake a
bad link; `--guest-port` picks a guest's port.

Checked with no screen on 2026-12-12: host + 2 guests on one PC, 8 ACs on 4 teams on Green Silo, 27 desync
checks in a row in step on both guests; when the guests closed, the host's AI took their seats. Then 4 copies,
16 ACs free-for-all on Ocean Platform, two guests with 40 ms fake lag (one with 3% loss), one guest leaving after
15 s: 43 checks in step on every guest, no memory errors (address sanitizer build). And a host started from the
NETWORK screen with a guest joining.

## Co-op missions in a big match (step 5)

NETWORK > HOST > BIG MATCH > MODE picks VERSUS or one of our own missions (C1...; they are built into the game,
so every PC has them). PLAYERS is then 2-4 (`NET_MENU_COOP_MAX`), and teams and stage come from the mission.
Command line: `--party-host --party-mission C2 --party-acs 3`.

- Every PC prepares the same sortie (`missions_launch_variant(id, 1)`: variant 1) and builds the fight: players
  are fighters 0..n-1 on team 0 (player 1 on the mission's start, the others in a row beside them, 700 apart),
  the mission's squad (enemy ACs) fighters n.. on team 1 on their own spots, toned down by `squad_ap` /
  `squad_damage`, each flown by its own AI from the match rules. The map's units, `ac_unit`s, waves and
  triggers run inside the match as in a solo sortie.
- One try (no next round); the mission's time limit is the round clock. No pay or save changes: nothing is
  booked, Esc leaves. The squad intro is skipped online.
- The lobby says "CO-OP MISSION C2  PLAYERS 2 OF 4". `net_party` version 2 (the id travels in SEAT): older
  copies can't join newer hosts.

## Co-op Arena in a big match (2026-12-15)

Owner: "increase coop to 4 players and just multiply enemies to 4 for arena", "not just Rogue arena, normal arena
and missions too". MODE's **CO-OP ARENA** entry (after VERSUS): PLAYERS 2-4, FOE (every imported disc arena
opponent, by arena and rank: `MOA 3 GREAT S. / MAX`; AC2 left out), STAGE. Command line: `--party-host
--party-mission A0.3 --party-acs 4` (arena 0 = MoA, 1-8 Ex Arenas, 9 PP; rank 1 = top).

- The id `A<arena>.<rank>` travels in SEAT like a mission id; each PC looks the opponent up in its own import
  (`arena_coop_foe`; same import = same opponent, the data check sees to that). `net_party` version 6.
- Fighters 0..n-1 are the players (team 0) in a row at the stage's first start; fighters n..2n-1 copies of the
  opponent (team 1) at the second, each with its own pilot (`rules.ai`), option parts, colours and Human PLUS.
  As many foes as players joined (4 players: 4 copies).
- No clock (the Arena has none); the round ends when a side is down; rounds repeat 5 s apart with the usual WIN /
  LOSE and "ROUND n TEAM 1 WINS (YOURS)". The team intro names the copies. Nothing is booked; ESC leaves.

Checked with no screen on 2026-12-15: 4 copies on 127.0.0.1, MoA rank 3 on Green Silo, 8 ACs: 59 checks in step on
every guest, no desync; the NETWORK screen's rows at 640x480.

## AI wingmen in empty co-op seats (2026-12-17)

In a co-op mission or co-op Arena, PLAYERS is the seats on the players' side; seats no player took at the start are
flown by named ACR ARENA / DEEP LEAGUE Ravens (fighters after the players, labelled "(AI)"), and the co-op Arena has
a foe copy per seat. Details: docs/WINGMEN.md "Co-op seats".

## Versus missions in a big match (step 5b, 2026-12-13)

Owner: "versus missions with squads of up to 3 or 4" "per side". A mission file with `side_b_at = [x, y, z,
facing]` (docs/missions/CUSTOM.md) is offered twice in MODE: `CO-OP C35 ...` and `VS C35 ...`. VS takes 2-8
players (`NET_MENU_VS_MAX`). Command line: `--party-host --party-mission C35 --party-versus --party-acs 4`.

- Seat k is on side k % 2 (the host, seat 0, on side A). Side A (team 0) flies the mission from `start_at`, as in
  co-op. Side B (team 1, with the mission's enemies: its squad, units and enemy `ac_unit`s) starts in its own
  row at `side_b_at`, 700 apart.
- Side B wins exactly when side A's mission fails: every side-A AC down, the clock out, or a lose condition (a
  `defend` placement lost). That is the match result seen from team 0 (`round_result`, 2 = team 0 lost), so
  nothing new runs in the engine.
- The end: side A reads MISSION ACCOMPLISHED / MISSION FAILED, side B YOU STOPPED THEM / THEY GOT THROUGH, both
  with ESC: LEAVE (co-op missions in a big match now get their words too; before, nothing showed).
- `net_party` version 5 (2026-12-15): the players' emblem pictures, asked for and sent in 1000-byte EMBLEM packets
  in the lobby and, for what's still missing, during the match (docs/CHANGELOG.md).
- `net_party` version 4 (the versus flag in SEAT). The lobby says "VERSUS MISSION C35  PLAYERS 3 OF 8".
- C35 (Raider Waves, was Thirty ACs) is the first: side B starts among the raiders (`side_b_at = [0, 0, -8000, 0]`).
- `missions_side_b_at()` (missions.h) for code that needs the second start (the Uplink Hack versus file builds on
  it).

Checked with no screen on 2026-12-13: 3 copies on C35 versus (2 on side A, 1 on side B), 14-22 checks in step,
no desync. One run of three copies sharing one import folder once refused the third ("THE HOST'S STAGE IS
DIFFERENT") and passed on a rerun: a headless race on the shared folder, not seen with separate imports.

Checked with no screen on 2026-12-12: 3 copies on C2 Salvage Squad (3 players + 3 squad ACs on map 15), 14-15
checks in step; 2 copies on C35 Thirty ACs (29 units) with 40 ms fake lag, 28 checks in step. Headless runs need
`ACR_FAST_CARD=1` there, or software GL's slow frames hold the loading card.

## Limits (as of step 2)

| Limit | Value | Was | Where |
| --- | --- | --- | --- |
| Real ACs (fighters) in one fight | 16 | 4 | `ACR_GEN1_MAX_FIGHTERS` |
| Teams | 16 (`team % 16`) | 2 (`team & 1`) | `ACR_GEN1_MAX_TEAMS` |
| Units (MTs, AC units...) | 96 | 64 | `ACR_GEN1_MAX_UNITS` |
| `ac_unit` lines in a mission | 30 | 10 | `ACR_GEN1_CUSTOM_ACUS` |
| Added units in a mission (placements 50-95) | 46 | 14 | `ACR_GEN1_CUSTOM_ADDS` |
| Shots / explosions at once | 384 / 48 | 128 / 16 | `ACR_GEN1_MAX_SHOTS` / `_BLASTS` |

Fighters + units must stay under 128 (targets are `int8_t`; a compile-time check says so).

## Teams and the result

- Units are still on team 0 (your side) or 1 (the enemy). Fighters can be on any team 0-15.
- `acr_gen1_battle_winner`: the last team with an AC standing wins; all down at once is a draw; at time up the
  team with the most AP left. `acr_gen1_battle_result` is that seen from team 0 (1 won, 2 lost, 3 draw), and with
  two teams it reads exactly as before.

## Testing

- `armored-corer <import> --test --ai-vs-ai --big 16 --teams 4` (with `ACR_STAGE=27` for Green Silo): 16 ACs of
  your build on 4 teams in a ring, every one flown by the AI (drop `--ai-vs-ai` to fly fighter 0 yourself).
  `--teams 16` is free-for-all. Checked with no screen on 2026-12-12 on Green Silo and Ocean Platform.
- `tests/test_rollback.c` "Big matches": 16 AI ACs on 8 teams run a 2-minute match to a result, the same twice
  (about 0.08 ms a step for the whole fight on the test PC).
