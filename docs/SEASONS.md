# Arena seasons

Added 2026-12-17 (owner asked for ongoing improvement work, merged without review; coordinator's pick: monthly
arena seasons with prizes). No factions (removed by the owner 2026-12-16).

## What the player sees

- **A season is a calendar month (UTC)** for three arenas: the **Community Arena**, **ACR ARENA** and **ACR DEEP
  LEAGUE**. Master of Arena's, Project Phantasma's, the Ex Arenas' and AC2's ladders are story ladders and are never
  touched.
- **The list** of those three arenas has a strip under it: `DEC 2026: 15 DAYS LEFT` and the tier you hold now.
  **Y** (Triangle / Tab) opens the **SEASON** page: each arena's season record, its tier and prize now, and what the
  next tier needs ("NEXT: REACH RANK 7 FOR CLASS A"), then the latest titles won. Any of A / B / Y goes back.
- **What counts:**
  - ACR ARENA / DEEP LEAGUE: your best rank reached this season and your wins (rematches don't count).
  - Community Arena: distinct builds beaten this season.
  - The first time the season system runs on a save, the rank you hold already counts as this season's best.
- **Season purse:** the first win of a season over an ACR ARENA / DEEP LEAGUE AC whose prize you were paid in an
  earlier season pays **25 % of its prize** (shown as SEASON PURSE on the result). A first-ever win pays the full prize as
  before and no purse.
- **At the month's end** (seen at the next start, after a LOAD, or within a minute in the garage if the game is open):

  | Tier | ACR ARENA (best rank) | DEEP LEAGUE | Community Arena (builds beaten) |
  |---|---|---|---|
  | CONTENDER | any win, 10,000 C | 20,000 C | 1+, 10,000 C |
  | CLASS C / BRONZE | #15-21, 30,000 C | 60,000 C | 3+, 25,000 C |
  | CLASS B / SILVER | #8-14, 80,000 C | 150,000 C | 6+, 50,000 C |
  | CLASS A / GOLD | #2-7, 180,000 C | 350,000 C | 10+, 100,000 C |
  | CHAMPION / LEGEND | #1, 400,000 C | 800,000 C | 15+, 200,000 C |

  (Rank tiers follow ACR ARENA's classes of seven. Against the leagues' own first-win purses: ACR ARENA 1,600-300,000,
  DEEP LEAGUE 7,000-750,000.) **TOP RAVEN:** one of your ACs at #1 of the Community Arena rankings at the close pays
  150,000 C, #2-3 60,000 C (your ACs = `community-mine.txt`, docs/RANKINGS.md).
  - Tier CLASS C / BRONZE and up (and TOP RAVEN) gives a **title**, e.g. `DEC 2026 ACR ARENA CLASS A`.
  - Tier CLASS B / SILVER and up (and TOP RAVEN) gives a **season emblem** in GARAGE > EMBLEM > WON (drawn by the
    game: frame by arena, rim bronze / silver / gold by tier, the field's colour by month).
  - Credits go straight into the garage; a RAVEN NET mail **"DEC 2026 SEASON RESULTS"** lists everything, with the
    NEW MAIL pop-up.
  - **Then ACR ARENA and DEEP LEAGUE start again**: the ACs back in roster order, you at the bottom. Their DEFEATED
    marks, the emblems won from them, your all-time best and your record stay. The Community Arena has nothing to
    reset (your record there stays).
  - A month with nothing earned and nothing to reset closes quietly (no mail). Months away count as one close (the
    last season you played).

## Where it lives

- `src/gen1/acr_gen1_season.{h,c}`: the rules (tiers, prizes, purse, titles, emblem specs, the close, save text).
  Tests: `tests/test_gen1_season.c`.
- The state is `acr_gen1_arena.season`, saved in `arena.toml`'s head as `season`, `season_best`, `season_wins`,
  `season_first_acr`, `season_first_deep`, `season_comm` (hashes of the builds beaten), `season_log`
  (`season:arena:tier:place`; arena 0 community, 1 ACR, 2 DEEP, 3 TOP RAVEN). Older builds skip these lines (and drop
  them if they rewrite the file: the next start begins a fresh season, nothing else lost). It travels with saves the
  same way the ladders do (NEW GAME starts it afresh).
- `src/platform/sdl3/arena.c`: `arena_season_check` (start, LOAD, each minute in the garage), the purse in
  `arena_fight_over`, the strip on the list, `AS_SEASON` / `draw_season`, the result lines, the mail
  (`season_mail`), `arena_season_emblems` (garage WON tab), `arena_season_headline` and `arena_season_titles`.
- `src/platform/sdl3/raven_news.c`: the hub ticker's YOU items start with the season line ("ARENA SEASON JAN 2027:
  30 DAYS LEFT. YOU: ACR ARENA #12").
- `src/platform/sdl3/emblem.c`: `z:YYYYMM:A:T` emblem ids. `garage.c`: WON tab lists them.
- Split screen: player 2's ladder (swapped in) is never closed or booked in a season.
- `src/platform/sdl3/career.c`: MISSION > PILOT CAREER > TITLES lists the season titles after the career's own 20
  (marked SEASON); A wears one (shown as your title on the career page; kept in `career-season-title.txt` beside
  `career.txt`), A again takes it off.
- Found while testing: `MODE_CAREER` and `MODE_TITLE` in main.c were both 35 (two merges the same day), so the PILOT
  CAREER page lost presses to the title screen's code and started the attract demo after 25 s. `MODE_TITLE` is 37 now (36 is DATA > REPLAYS).

## Testing aids

- `ACR_SEASON_NOW=YYYYMM` or `YYYYMMDD`: pretend it is that date (e.g. `20270102` closes a December season at start).
- `ACR_NO_SEASONS=1`: no season check at all (no start, no close, no reset). Wins still count.
- Headless 2026-12-17 (640x480): the strip and SEASON page on ACR ARENA, a won rank-49 fight paying a 400 C purse, a
  close with COMMUNITY SILVER + ACR CLASS A + DEEP CLASS C (290,000 C, ACR ladder reset, mail and NEW MAIL), the two
  season emblems in the WON tab. Seed `arena.toml` season lines by hand to get there. Copying a HOME folder keeps
  `current-save.txt` pointing at the old folder's save: rewrite it.
- Not owner-played.

## Way back

Run with `ACR_NO_SEASONS=1` to stop closes and ladder restarts. To take it out: revert the PR (the season files, the
`season` member and its two calls in `acr_gen1_arena.c`, the arena.c / emblem.c / garage.c / main.c hooks). Saves
keep working: the `season_*` lines are ignored, and a worn `z:` emblem just shows no emblem.
