# Daily and weekly challenges

Added 2026-12-17 (the owner's "queue up a lot of improvements ... I want to be surprised": idea 5 of the
coordinator's list, a set mission with a twist each day and an online leaderboard). Readable on a 4:3 screen at
480 lines.

## CHALLENGES (hub: MISSION > CHALLENGES)

The last row of the hub's MISSION column. One screen, two panels:

- **DAILY CHALLENGE:** one of our own missions (C1, C2, ...) with one twist. Changes at 00:00 UTC.
- **WEEKLY CHALLENGE:** another mission with two twists. Changes on Monday 00:00 UTC.

Each panel shows the mission, the twists, the first-clear bonus (PAID once earned), your best clear (time and AP
left, and your rank once the relay answered), and the top 4 (3 for the weekly) of the online leaderboard.
UP / DOWN picks a panel, A flies it straight away (no briefing), X asks the relay again, B goes back to the hub.
Flown alone, like the training (the hub refuses while linked).

Everyone gets the same challenge on the same day without asking a server: the game picks it from a hash of the
day's key (`D20261217`, the week's Monday `W20261214`) over the built-in mission files
(`acr_gen1_challenge_pick`). The weekly is picked first; the daily never takes the week's mission.

**Which missions:** an ACR mission file `C<n>` that isn't the training, has no `needs` (no story gate) and is no
uplink job (`acr_gen1_challenge_eligible`). Missions on Project Phantasma's or Armored Core's maps fly only with
that disc imported, as in MISSION SELECT: the panel then says NEEDS ITS DISC IMPORTED.

## Twists

| Twist | What it does (to the mission file as it is read) | When |
|---|---|---|
| HEAVY FIRE | `enemy_damage` x2, `squad_damage` x1.5 (both capped at 200) | any |
| HARDENED | `squad_ap` x2 (cap 200): enemy squads and `ac_unit` ACs | missions with enemy ACs |
| BEAT THE CLOCK | a clock: 3/4 of the mission's own (3:00 at least), else 4:00 + 0:15 an enemy + 1:00 a wave (5:00 with disc units only), 10:00 at most | no `time` trigger |
| LOW VISIBILITY | `fog = [1200, 7000]` | any |
| ON ALERT | `enemy_reach = 200` (enemies wake from twice as far) | any |

How: `acr_gen1_challenge_arm(id, twists)` before the sortie; while armed, `acr_gen1_custom_find` applies the
twists to that mission's file, so the spec (`demo_units.c`), the clock, the haze and the squad numbers all follow.
missions.c also copies the clock, haze and squad numbers into the sortie (the list row stays untouched). Any other
way into MISSIONS (`missions_open`) and the end of the fight disarm it.

## Pay, records and the board

- **Bonus:** 15,000 C (daily) / 60,000 C (weekly) on the first clear of that day's / week's challenge, paid as the
  report's special addition. The mission's own reward is paid as usual. Repeat clears pay the reward only.
- A challenge run is **not booked** on the mission record (no COMPLETED, no story moves) and **not sent** as a
  mission result (`/v1/results`): a twisted run isn't the mission's own. For the same reason it gets no mission
  grade (docs/missions/GRADES.md): no grade screen, no grade pay, no best rank. The pilot career still logs the sortie.
- **Time:** the fight's live time after READY (`g_fight_ms` in main.c, clock or not; `missions_set_fight_ms`).
- `challenges.txt` (save folder): `KEY BOARD best_ms best_ap paid tries rank of`, newest 24 kept.
- **Relay** (`relay/worker.js`, deployed by the Relay deploy workflow on merge):
  - `POST /v1/challenge` body `player`, `board` (`D20261217-C12-5`: key, mission, twist mask), `cleared`,
    `time_ms` (a clear: 10 s or more), `ap_pct`, `pilot` -> `ok=1`, `rank=N` (0: no clear), `of=M` (players).
    A daily board takes runs on its day and the next (UTC), a weekly one for two weeks from its Monday. 30 runs a
    player and board a day; banned players refused; pilot names through the word filter.
  - `GET /v1/challenge/<board>` -> `players N`, `clears N`, `best <time_ms> <ap_pct> <pilot>` (each player's best:
    fastest, then most AP left; 10 at most).
  - Table `challenge_runs` (made on first use).
- RAVEN NEWS: the hub ticker carries today's daily as a YOU item ("DAILY CHALLENGE: C12 MOAT FORTRESS, HEAVY
  FIRE. MISSION > CHALLENGES", `challenges_headline()` in raven_news.c's build_items).

## Testing

- `ACR_CHALLENGE_DATE=20261223` picks as if it were that UTC day (the relay refuses runs on boards that aren't
  current: the log says `board closed`).
- Hub keys from a fresh start (`ACR_NO_TIPS=1`, 16 waits): `right,wait,down,wait,down,wait,down,wait,ok` opens
  CHALLENGES; `ok` flies the daily, `down,wait,ok` the weekly. `ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=70000` wins it
  (headless runs slowly: under ~60 s of real time the fight may not reach the relay's 10 s).
- Dev relay: `node relay/dev_server.mjs 8787` and `ACR_RELAY=http://127.0.0.1:8787`.
- `tests/test_gen1_challenge.c`: keys, the pick (stable, a year of days all flyable with fitting twists), twists.
  `relay/test.mjs`: the board rules.

## Way back

Revert the merge commit (`git revert -m 1 <merge>`). `challenges.txt` is then ignored; the relay's
`challenge_runs` table stays unused. See docs/CHANGELOG.md, 2026-12-17.
