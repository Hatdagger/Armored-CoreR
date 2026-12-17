# Pilot career (MISSION > PILOT CAREER)

Added 2026-12-17 (owner's "queue up a lot of improvements ... merge it all" night, idea 3: a pilot career page with
lifetime stats, a kill log, mission grades and titles such as "DESERT FOX").

## What the player sees

Hub: MISSION column, last row **PILOT CAREER** (after TRAINING, so older key scripts keep their rows). Three pages,
LEFT / RIGHT (or the shoulder buttons) to change, B to leave. Drawn for 640x480 on a 4:3 CRT: 11-12 px text on a
dark pane, no line over 48 characters.

- **RECORD**: the worn title in big letters, the first sortie's date, then missions / arena / Rogue Arena won of
  flown, win rate, enemies downed, ACs downed, best sortie (kills), best win streak, fastest mission win, mission
  time, flawless wins (95% AP or more left), co-op wins, titles earned, S grades.
- **SORTIE LOG**: the newest 40 sorties, newest first: date, mission id and name (or the opponent), WON / LOST,
  kills, AP left, time, grade. The chosen row's arena / mission and CO-OP show under the list.
- **TITLES**: 20 titles with a progress bar each; A wears an earned one (A again goes back to "the latest earned").
  A new title sends a RAVEN NET notice "NEW TITLE: ..." (no pop-up; MAIL glows).

Titles are for show only: no parts, pay or unlocks (the owner dropped parts-unlock progression).

| # | Title | How |
|---|-------|-----|
| 0 | ROOKIE RAVEN | always |
| 1 | CONTRACTOR | win 10 missions |
| 2 | VETERAN MERC | win 50 missions |
| 3 | DESERT FOX | win 3 missions in the sand (mission files with `dust`: C2, C23, C26, C35, C38) |
| 4 | HUNTER | down 100 enemies |
| 5 | EXTERMINATOR | down 500 enemies |
| 6 | ONE-MAN ARMY | down 20 in one sortie |
| 7 | UNTOUCHABLE | win 3 times with 95% AP left |
| 8 | LAST STAND | win with under 10% AP left |
| 9 | SPEED DEMON | win a mission in under 90 s |
| 10 | IRON WILL | 10 wins in a row (any kind) |
| 11 | ARENA CONTENDER | 10 arena wins |
| 12 | ARENA KING | beat an arena's rank 1 |
| 13 | GAUNTLET RUNNER | 25 Rogue Arena wins |
| 14 | SQUAD LEADER | 10 wins with a partner |
| 15 | PERFECTIONIST | 5 S grades on missions (needs mission grades, see below) |
| 16 | LIFER | 10 hours of missions |
| 17 | RAVEN SLAYER | 50 ACs downed (arena + Rogue Arena wins) |
| 18 | OVERACHIEVER | 10 mission bonuses |
| 19 | WORKHORSE | 100 sorties |

Title numbers are kept in the file (worn, announced): never renumber; new titles go on the end (at most 32).

## What is booked

- Missions: `missions_fight_over` (missions.c), not the training. Kills (`missions_set_kills`), AP left, time
  (`missions_set_time`), co-op, the bonus, `dust` for DESERT FOX. Enter Factory's chain books once, on the Final
  Mission. Split screen player 2 and online partners book on their own copy only (player 2 of a split screen: not
  booked; the file is per device).
- Arena: `arena_fight_over` (arena.c), every arena including COMMUNITY, rematches too. An arena win counts as one
  kill and one AC downed. AP left from `career_fight_facts` (main.c, just before). Arena time isn't known (no clock).
- Rogue Arena: `rogue_fight_over` and `rogue_coop_fight_over` (bonus rounds as "BONUS ROUND"; the co-op final
  free-for-all is not booked).
- Not booked: AC TEST, AI PILOT spars, the AC1 workbench test, versus, the ACR Ranker (it runs with its own
  ACR_PREF_DIR).

## Files

- `src/gen1/acr_gen1_career.{h,c}`: the record, titles and the text file format (no OS calls);
  `tests/test_gen1_career.c`.
- `src/platform/sdl3/career.{h,c}`: `career.txt` in the progress folder (`acr_save_path`), so NEW GAME / SAVE / LOAD
  don't touch it; the page.
- `career.txt`: `career 1`, then `sorties`, `wins`, `kills`, `feats`, `streak`, `time`, `title` lines and one
  tab-separated `log` line per sortie (oldest first). Deleting it starts the career over.

## Mission grades

Mission grades (S to D, docs/missions/GRADES.md) are hooked in: `missions_fight_over` calls
`career_grade(mission_id, 'S')` (career.h) right after booking a cleared, graded sortie (our own mission files
only): it marks the newest log line of that mission and counts S grades for PERFECTIONIST. Failures and ungraded
missions (disc missions, training) leave the GR column empty. Way back for the hook alone: delete the two
`career_letter` lines and the `career_grade` call in missions.c.

## Testing aids

- `ACR_NO_CAREER=1`: nothing is booked (key scripts that must not change the file).
- Headless: seed `career.txt` in `$HOME/.local/share/Hatdagger/Armored-CoreR/`, then after the opening waits
  `ok,wait,wait,wait,right,wait,down,wait,down,wait,down,wait,wait,wait,ok` opens the page (with `ACR_NO_TIPS=1
  ACR_NO_NEWS=1`); `right` / `left` change pages. `ACR_ROGUE_AUTOWIN=1 ACR_AUTOEND_MS=5000` wins fights to see them
  booked ("career: booked ..." in the log).

## Way back

Revert the merge commit (`git revert -m 1 <merge>`). Saves don't depend on it; `career.txt` is left behind unused.
