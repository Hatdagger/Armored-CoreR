# Community rankings

Owner's plan, 2026-12-03: rank the Community Arena's builds by fighting them against each other, AI against AI,
on the owner's PC, and show the ranks in the game. Plan and decisions: project doc `claude/community-rankings.md`.

**Status:** both parts done. Part 1 (PR #270): the fights and the standings. Part 2: the **ACR Ranker** app, the
ranks on the relay, and a RANK column in COMMUNITY ARENA.

## The ACR Ranker (what the owner does)

Double-click **acr-ranker** (`acr-ranker.exe` on Windows) in the game's folder. It opens a small window (640 x 480)
and does the rest; nothing to type.

1. **First time only:** it asks for the relay's admin key (the one for the admin page). Copy the key, then press
   A / Enter (or Ctrl+V) in the window. It checks the key with the relay and keeps it in `ranker/key.txt` in the game's
   save folder. If the key is changed on the relay later, it asks again.
2. It fetches the Community Arena list from the relay.
3. It fights every pair of builds with no result yet: a progress bar, the time left and the pair each core is on.
   B / Esc stops it; every result so far is kept (`ranker/results.txt`), so the next run carries on.
4. It works out the standings, sends the ranks to the relay and shows the table (A: run again, B: close).

The fights run in hidden copies of the game (one a CPU core, leaving one free, at most 8), each with its own save
folder (`ranker/work-N`, through `ACR_PREF_DIR`), so they never touch the player's saves.

## In the game

COMMUNITY ARENA's list has a **RANK** column: the build's place, or **NEW** until the ranker has fought it. The list opens
**by rank** (owner, 2026-12-03): 1 on top and down from there, NEW builds last (newest first among them). **X: SORT**
switches to newest first and back (the cursor stays on its build). A build's profile shows its rank and its
record (won-lost-drawn). The ranks come with the list the game fetches on opening it (PR #268): the relay puts
`#ranked <time>` and `#rank CODE RANK WINS LOSSES DRAWS` lines first, which older builds of the game skip as comments.
A build taken down leaves the list and so has no rank line; its fights stay out of the next standings.

## Live rankings (2026-12-16)

- **The ranker left open runs again every 30 minutes** (fetch, fight the new pairs, send). With each upload it
  sends the fights of that run as `BOUT CODE_A CODE_B WINS_A WINS_B DRAWS` lines; the relay keeps the newest 30 (a
  pair once, its newest fight) and lists up to 12 in `/v1/community` as `#bout` lines after the `#rank` lines.
- **The game** fetches the list in the background at start and every 30 minutes while open (plus on opening the
  arena, as before). When its ranks differ from the ones this PC saw last (`community-ranks-seen.txt`), a notice
  goes in MAIL > COMMUNITY ARENA (`acr_gen1_rank_news.c`): your ACs first ("X IN Y TOOK YOUR #3 SPOT", climbed,
  first rank, holds), the top 3, the biggest moves and new arrivals, the latest bouts. NEW MAIL pops up only when one
  of your ACs moved. The same ranks sent again write nothing.
- **Your ACs:** the code the relay gives a SUBMIT, and `POST /v1/arena/mine` (`player=<id>` in the body) at start:
  that player's codes in the list (their AI pilot entry; older shared builds if they have none).
  Kept in `community-mine.txt`.
- Headless check (2026-12-16): a list with ranks via `ACR_COMMUNITY_FILE`, a seeded `community-ranks-seen.txt` and
  `community-mine.txt` in `ACR_PREF_DIR`; the log says `mail: Community Arena rankings notice "..."`.

## The rules

- **Green Silo** (stage 27), not mirrored, whatever SETTINGS says. **AI pilot entries** (owner, 2026-12-06): a pair
  fights on a stage both pilots have fought on: Green Silo when both have (or an entry lists no stages), else the
  lowest stage id both list that the import has; Green Silo if they share none (`acr_gen1_rank_pair_stage`). The
  results file has `pick = 1` for this rule; a file without it is fought again.
- **Both ACs flown by the community pilot**: the hard ACR UTILITY brain with balanced sliders, no Human PLUS,
  SP-MODERN off (as the Community Arena's opponents), whatever SETTINGS > AI says. An AI pilot entry
  (`ACRARENA`, 2026-12-03, `docs/AI-PILOT.md`) is flown by its own trained pilot instead; an entry that changes
  under its code is fought again (fingerprints in `ranker/builds.txt`).
- **Best of 5** (owner, 2026-12-03; was best of 3), VS mode's two-minute rounds; a fight ends once one side has 3 rounds. A knock-out (or leaving the area) wins a round; at time up the higher AP
  wins; equal AP is a draw.
- **Sides swap every round.** The build whose code sorts first starts on side 1.
- **Every build fights every other once** (a round robin). Standings: points (a fight won 2, drawn 1), then rounds won
  minus rounds lost, then AP % left over all rounds, then the code.
- It ranks **the build under the AI**, not a player's skill.

## The same fight always ends the same way

A fight depends only on the two builds, the rules version (`ACR_REPLAY_RULES`), the stage and the rounds:
- each pilot's random numbers come from its own build's code, and the fight's from both;
- each round starts clean, as online play does (no shots, blasts or doors left over from the last fight);
- shots leave from each weapon's muzzle measured on the standing model, as online play (not from the drawn model,
  which depends on when frames were drawn).

So listing a pair either way round, or in any order in a batch, gives the same result (checked: the 7 builds' 42
ordered pairs in two shuffled orders, no differences). Results are kept, and only new pairs are fought: a new build
needs one fight against each of the others. A new rules version starts the results afresh.

## Running the fights by hand

```
armored-corer <import folder> --rank-fight CODE_A CODE_B
armored-corer <import folder> --rank-pairs pairs.txt       # "CODE CODE" a line, '#' comments
    [--rank-rounds 5] [--rank-stage 27]
```
The game skips the menus, runs each fight as fast as the PC can step it (4,000 steps a frame), prints to stdout and
exits. Without a screen: `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy` (and the software GL settings in
`tools/headless/shot.sh` inside a container). `ACR_COMMUNITY_FILE=list.txt` fights a list from a file.

```
RANK-START builds=7 pairs=1 rounds=3 stage=27 rules=32
RANK-ROUND a=WAF9-ZN32 b=JEC6-BLRT round=1 winner=a ap=80:0 time_ms=43792
RANK-ROUND a=WAF9-ZN32 b=JEC6-BLRT round=2 winner=a ap=84:0 time_ms=43040
RANK a=WAF9-ZN32 b=JEC6-BLRT wins=2:0 draws=0 ap=164:0 rounds=2 steps=5551
RANK-DONE
```
A code not in the list gives `RANK-ERROR ... not in the community list` and is skipped. The log (stderr) has each
round's weapons fired / ammo per AC (`rankings: ...`). `ACR_RANK_DEBUG=1` logs the fight's check numbers at each round
start (for chasing a result that changed).

## Speed

Measured 2026-12-03 in a 2-core container (one game process): about **0.15 s a fight** (best of 3; best of 5 is about 1.5x), the game's start
about 0.5 s. The 7 builds' round robin (21 fights): 3.5 s. A full list of 100 builds is 4,950 fights, about
**12 minutes on one core** (a few minutes with one process a core); after that a new build is 99 fights, about 15 s.
Much faster than first guessed (1-3 s a fight), so the plan's Elo rating (part-way fights) was dropped for a full
round robin.

## Relay

- `POST /v1/admin/ranks` (X-ACR-Admin): `CODE RANK WINS LOSSES DRAWS` a line; replaces the last upload (kept in the
  settings table as `ranks` / `ranks_at`). `GET /v1/admin/ranks` reads it back.
- `GET /v1/community` (and the update build's `/v1/builds?latest=`): the rank lines of builds in the list, first.
- Tests: `node relay/test.mjs` (rankings block at the end).

## Code

- `src/gen1/acr_gen1_rank.{h,c}`: RANK lines, the results file (`rules` / `stage` / `rounds` header, one fight a
  line), the pairs still to fight, the standings, the ranks file (`CODE RANK` a line). Tests: `tests/test_gen1_rank.c`.
- `src/platform/sdl3/main.c`: `--rank-*` (`g_rank`, `rank_prepare_round`, `rank_round_over`, `rank_seed`), hooked
  into the Arena's fight start and the round end.
- `src/platform/sdl3/arena.c`: `arena_rank_prepare` (two community builds as the Arena's fight), `arena_rank_use_list`,
  the RANK column, X: SORT, the profile's rank.
- `src/platform/sdl3/ranker.{h,c}`: the ACR Ranker window (`--ranker`). Testing aids: `ACR_RANKER_KEY` (a key in place
  of the saved one), `ACR_RANKER_EXIT=1` (close when done), `ACR_RANKER_SHOT=/tmp/rk` (a picture of each screen).
- `tools/ranker/main.c`: `acr-ranker`, the launcher (starts the game beside it with `--ranker`).
- `src/platform/sdl3/pref_path.h`: `acr_pref_path()` (the save folder, or `ACR_PREF_DIR`); every
  `SDL_GetPrefPath` now goes through it.
- `src/gen1/acr_gen1_community.c`: reads the `#rank` lines (entry `rank` / `wins` / `losses` / `draws`).

## Luck

Each pilot's random numbers come from its build's code, so a close pair can go either way depending on the codes:
the same 7 builds re-uploaded with new codes (a test relay) came out with the top two swapped (6-0 and 5-1) at best
of 3. The order is fixed for a given set of codes. To cut that luck the ranker now fights **best of 5** (`RANK_ROUNDS`
in `ranker.c`, owner 2026-12-03): about 1.5x the time, and since the rounds are part of the results key, the first run
after the change fights every pair again once.

## Found by the first run

PILLBOX (EKV7-D6EZ: weapon arms 12, back units 19 / 19, no hand weapon) never fired a shot in any of its 6 fights
(0 / 400, 0 / 100, 0 / 100). **Fixed** (rules 33, `docs/CHANGELOG.md`): the hard brain never fired rockets (no lock
box) and stayed on them, so the arm gun never came out either. After the fix PILLBOX tops the 7-build table (6-0); the
other six keep their order.
