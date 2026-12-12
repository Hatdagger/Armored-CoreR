# Big matches (16 real ACs, 30 ACs in missions)

Owner, 2026-12-12: "Can we get huge matches into our game like 30 players", then "Increase player count to 16
for real players and 30 for in mission. I want to add coop or 2v2 missions", "Or versus missions with squads of
up to 3 or 4" "Per side". Inspired by NineBreaker PC's 16-AC Versus.

## The plan

| Step | What | State |
| --- | --- | --- |
| 1 | Missions hold 30 ACs (AC units); C35 Thirty ACs | done, PR 396 |
| 2 | The fight engine holds 16 real ACs on up to 16 teams (free-for-all too); `--big` test fights | this PR |
| 3 | Host-runs-the-game online mode: one PC runs the fight, up to 15 others send their controls and get the state | next |
| 4 | A 16-player lobby on the NETWORK screen and the relay | after 3 |
| 5 | Co-op missions and versus missions (squads up to 4 a side) online | after 4 |

Rollback (`docs/NETPLAY.md`) stays the 1v1 / 2-player co-op mode, and lockstep (`docs/LOCKSTEP.md`) stays a 2-4
machine LAN mode (`ACR_LS_PLAYERS` is 4): neither works well past a few players, so 16 players need step 3.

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
