# RAVEN NEWS: the hub's ticker, daily digest, rivals and challenges

Added 2026-12-17 (owner: "make the game better ... I want to be surprised"; the project's coordinator picked
"make the hub feel populated"). Code: `src/platform/sdl3/raven_news.{h,c}`, the RAVEN NEWS thread in `mail.c`,
the relay's `GET /v1/news` in `relay/worker.js`.

## What the player sees

- **The ticker.** A band across the top of the hub (the cross menu) scrolls RAVEN NET's news, 10-unit letters
  (readable on a 480-line 4:3 CRT). Every item carries a coloured tag:
  - `LIVE` (green): real players, from the relay. "N RAVENS FLEW N SORTIES THIS WEEK", the newest timed clears
    ("RAVEN <pilot> CLEARED C12 <name> IN 2:09, 5 MIN AGO") and mission records. Only when the relay answers.
  - `SIM` (grey): **simulated Ravens**, made up to keep the board busy when few real players are about (fewer
    than 6 recent real clears). Call signs from a fixed list of invented names; never presented as players.
  - `ARENA` (amber): ACR ARENA and DEEP LEAGUE pilots (the game's own characters, `data/arena/acr-arena.txt`):
    practice bouts within a class, sponsors, refits, and your rival's rank.
  - `CITY` (blue): Calder City headlines (flavour, fixed list).
  - `YOU` (yellow): your open challenge and your own last four news lines (challenge met / missed / ran out).
- **MAIL > RAVEN NEWS** (a third thread after SYSTEM UPDATES and COMMUNITY ARENA; each notice says who sent it):
  - a one-off welcome that explains the tags (so SIM is never mistaken for real players);
  - once a day (the first start of the day, after the relay answers or fails): a **DAILY DIGEST** (live
    numbers, two headlines, who your rival is);
  - **your rival** = the ACR ARENA pilot one rank above you (at rank 1: the DEEP LEAGUE's number one). When no
    challenge is open they send a **CHALLENGE** (with the NEW MAIL box): clear one of the missions the clients
    offer now (our own folder) either with N% AP or more left (40-80 %), or, when real players hold a record on
    it, in under the record plus a third (rounded up to 5 s). Prize 5,000-60,000 COAM (half the mission's pay,
    more for a harder mark), open 3 days. Otherwise a taunt.
  - Meeting the mark pays the prize into the save you flew with, on landing (`missions_fight_over`), with a
    CHALLENGE MET notice. Missing it keeps the challenge open.

## Data and switches

- `raven-news.txt` in the pref folder (not the save): `day`, `welcomed`, the open challenge
  `ch=<id>|<name>|<rival>|<kind 1 AP, 2 time>|<target % or ms>|<prize>|<last day, days since 1970>`, `you=` lines.
- Mail: `mail.txt` gets `news` records (same fields as `mail`); older builds skip them.
- `ACR_NO_NEWS=1`: all of it off (ticker, mail, relay call). `ACR_NEWS_NOW=1`: the daily mail again today.
- Relay: `GET /v1/news` -> `ravens N`, `flights N` (7 days), `clear <age s> <mission> <time_ms> <pilot>` (12
  newest timed clears, 7 days), `best <mission> <time_ms> <pilot>` (each mission's record). Banned players are
  left out; names were cleaned and word-filtered when sent. Test: `node relay/test.mjs`.
- Headless: a fresh home gets the NEW MAIL box for the challenge (one `ok` after ~16 waits clears it, together
  with Master of Arena's). `ACR_MISSION=C5 ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=5000` with a `ch=C5|...|1|65|...`
  line pays the prize (log: "raven news: challenge on C5 met").

## Not done (ideas)

- Named AI wingmen in empty co-op slots: mission squads are enemy ACs today; allies need fight-setup work in
  `main.c` and a play-test.
- A setting to hide the ticker; ticker emblems; challenges in the arenas.

## Way back

Revert the change (raven_news.{h,c}, the RAVEN NEWS thread in mail.c, the hooks in garage.c / missions.c /
arena.c / main.c, `/v1/news` in the relay). Leftover `raven-news.txt` and `news` records in mail.txt are harmless.
