# Hireable AI wingmen

Added 2026-12-17 (owner's "queue up a lot of improvements ... I want to be surprised" night; idea 1 of the
coordinator's list: "named AI Ravens with their own emblems and records fill empty mission slots, and you can hire
your favourites again").

## How it plays

- **Where:** any of our own mission files (MISSION > ARMORED CORE [R], and MY MISSIONS), flown alone on this PC.
  ACCEPT THIS MISSION? now reads **YES / WINGMAN / NO**. YES flies alone as before (key scripts unchanged).
  WINGMAN opens **HIRE A WINGMAN**.
- **Who:** every Raven of ACR ARENA and the ACR DEEP LEAGUE (docs/ACR-ARENA.md, 98 ACs), open from the start. Each
  flies its own league build, paint, emblem, option parts and Human PLUS, with its own AI sliders and skill, on our
  hard (utility) AI.
- **The list:** GO ALONE first, then your favourites (`*`, gold), then the Ravens you have flown with (`+`, most
  sorties first), then the rest by fee. The list opens on the last Raven you hired (**hire again** is two presses:
  WINGMAN, A). X marks or unmarks a favourite. LEFT / RIGHT (or L1 / R1) page. The right pane shows the emblem,
  pilot, AC, league and place, class, team, skill and Human PLUS, your record together (sorties, won, kills, times
  shot down), the fee and the profile text.
- **Fee:** 1,000 C + 180 C a skill point over 30 + 1,000 C a Human PLUS level + 60 C a place up its ladder; the Deep
  League a quarter more. ACR ARENA's #49 costs 1,000 C, Solace about 22,500 C, the Architect about 31,900 C. 10% off
  after 3 sorties together, 20% after 10. A fee you can't pay shows red, a fee above the mission's pay amber.
  It is taken off the mission's **income and expense report** as the **Special deduction** row, win or lose
  (nothing if the wingman never flew).
- **In the fight:** the wingman is a real AC on your side (team 0), the fighter after the mission's squad. It starts
  beside your start (900 to the right and 300 back, else the left, else behind: never through a wall), waits out the
  mission intro, then fights: enemy ACs and, unlike other AI pilots, the mission's units too. With no enemy within
  7,000 of it and you more than 1,800 away, it comes back to you (walking, boosting past 4,000). Light blue on the
  radar; **WING <PILOT> <AP>** top left (red when under a third, DOWN when shot down). Radio: an opening line, one
  when it is hurt, one per kill, one when it is shot down.
- **Record:** after the sortie its record with you is updated: a sortie, a success, the units it brought down, shot
  down or not. Kept in `wingmen.txt` in the save folder (one per device, not per save).
- **Not with:** the training, the disc's own missions (MoA, AC1, PP keep their fighter slots), and nothing about
  Gen 2. Split screen co-op has its own AI WINGMEN row (below, no hiring); online co-op big matches fill empty
  seats on their own (below).

## Co-op seats online (2026-12-17)

- **Where:** NETWORK > HOST > BIG MATCH with MODE a co-op mission (`CO-OP Cnn`) or CO-OP ARENA. PLAYERS reads
  `< 4 >  (EMPTY: AI WINGMEN)` (co-op Arena: `(A FOE EACH, AI FILLS)`): it is the number of seats on your side. When
  the host starts with fewer players, the empty seats are flown by AI wingmen. The lobby line says so:
  `CO-OP MISSION C2  PLAYERS 2 OF 4  (2 AI WINGMEN)`. No wingmen wanted: set PLAYERS to the players coming.
- **Who:** Ravens of ACR ARENA and the DEEP LEAGUE, a different one per seat, picked from the match's random seed
  (`wingmen_party_pick`), so every PC has the same ones. Each flies its league build, paint, emblem, option parts,
  Human PLUS and its own AI sliders.
- **Labels:** "PILOT (AI)" over their ACs (the teammate name tags) and in the co-op Arena's team intro.
- **In the fight:** fighters after the players (team 0), before the mission's squad or the arena copies. They fight
  the mission's units too (`sees_units`) and, with no enemy within 7,000, walk (boost past 4,000) to the nearest
  player more than 1,800 away (`rules.follow_mask`, `acr_gen1_match_follow`: integer maths in the host-run match,
  so every PC steps alike; tested in `tests/test_gen1_follow.c`). In the co-op Arena there is a copy of the foe for
  every seat, wingmen included.
- **Not:** versus matches and versus missions (the AI already fills versus seats with copies of players' builds),
  no fees, no records, no hiring your own pick online (the host's favourites would have to travel: a later step).
- **Checked with no screen (2026-12-17, 640x480):** host + guest on 127.0.0.1, C2 Salvage Squad with PLAYERS 4
  (2 wingmen, 7 ACs) and CO-OP ARENA MoA rank 3 with PLAYERS 4 (2 wingmen, 4 foe copies): 30 and 16 checks in
  step, no desync; name tags seen; the NETWORK row fits.

## Split screen co-op (2026-12-17)

- **Where:** MULTIPLAYER > SPLIT SCREEN, then any Arena fight or mission the two of you fly together. The box that
  asks SORTIE TOGETHER / GO SOLO has a third row, **AI WINGMEN < 0 / 1 / 2 >** (LEFT / RIGHT on the row; it starts
  at 2 and keeps what you set for the session). They are seats 3 and 4 of the co-op. 0 is the old two-player co-op.
- **Who:** Ravens of ACR ARENA and the DEEP LEAGUE, a different pair each fight (`wingmen_party_pick`, a new seed
  each time), each with its league build, paint, emblem, option parts, Human PLUS and own AI sliders.
- **Labels:** "PILOT (AI)" over their ACs in both players' views. The other player's AC now reads PLAYER 1 /
  PLAYER 2 instead of ALLY. Names stay inside each player's view (right of the AP bar) and move a line up rather
  than write over each other: each half is 320 wide at 640x480.
- **In the fight:** fighters 3 and 4 (team 0), starting beside player 1 (right, then left; never through a wall).
  They fight the mission's units too (`sees_units`) and come back to the nearest player still up when nothing is
  within 7,000 of them (`wing_regroup`). **Arena:** a copy of the opponent for each wingman (2 players + 2 wingmen
  against 3 copies), as the co-op Arena online does. **Missions:** the mission as written, with two more ACs on
  your side.
- **Nothing booked for them:** no fee, no record in `wingmen.txt`. Each player's own result, pay and bill are
  figured as before. **AI pilot training never records these fights** (it only records fights of exactly two ACs:
  owner's rule, 2026-12-06).
- **Not:** GO SOLO from the split hub (player 1 alone: no hire box there yet), split screen versus, Rogue Arena
  co-op (its own AI pair), a hub link partner online (the box there has no row).
- **Testing aids:** `ACR_SPLIT_WINGS=0..2` (overrides the row), `ACR_SPLIT_WING_SEED=N` (the same Ravens each run).
- **Checked with no screen (2026-12-17, 640x480, two hubs):** ACR ARENA rank 49 with 2 wingmen (3 copies of the
  foe; the wingmen brought the foes' AP down on their own; an auto-won fight booked both players' ladders) and
  mission C35 Raider Waves with 2 wingmen; the box's third row.

## The host's picks online (2026-12-17)

- A big match's empty co-op seats (above) go **first to the host's favourite Ravens**: the ones marked with X on
  HIRE A WINGMAN, the most flown-with first, up to three. Seats beyond them are picked from the seed as before.
  No favourites marked: all from the seed, as before. Still no fees and no records online.
- The picks travel in the lobby's SEAT message (`net_party` version 7: all PCs need this build, which the build
  check already asks for). Every PC looks the Ravens up in its own roster by league and place.
- **Testing aid:** `ACR_PARTY_WINGS="12.3,11.7"` on the host (league.place, 11 ACR ARENA, 12 DEEP LEAGUE).
- **Checked with no screen:** host + guest on 127.0.0.1, C2 with PLAYERS 4 and two picks: both PCs flew SUBJECT 7
  and NIKOLA SERAPH, 22 checks in step, no desync.

## Also in this change

- **ACR ARENA pilots now fly as written.** The roster's `ai =` line was read through `SDL_clamp(SDL_strtol(...))`,
  which reads the next number two or three times: every slider took a later number, and skill and Human PLUS came
  out 0 for all 98 ACs (the Architect flew at skill 0 with no Human PLUS). Each number is now read once. ACR ARENA and
  DEEP LEAGUE fights are harder than before, as designed.
- **Our AI can take a unit as its target** (`acr_gen1_fighter.sees_units`, `acr_gen1_ai_look`): only the wingman has
  it on. Every other AI pilot still sees no target when the battle picks a unit for it, as before.

## Files

- `src/platform/sdl3/wingmen.{h,c}`: the hire screen, fees, records (`wingmen.txt`), radio lines.
- `src/platform/sdl3/missions.c`: `MS_HIRE`, the YES / WINGMAN / NO box (`hire_ok`), the fee as the report's
  deduction (`wingmen_bill`).
- `src/platform/sdl3/main.c`: the wingman's fighter in a sortie (search "hired wingman"): build, paint, emblem,
  options, Human PLUS, AI, `wing_spawn`, `wing_regroup`, `wing_kills`, the radio and the HUD line; the record after
  the mission (`wingmen_after`).
- `src/platform/sdl3/arena.c`: `arena_acr_ac` (a league AC by place); the `ai =` fix.
- `src/gen1/acr_gen1_ai.c`, `acr_gen1_battle.h`: `sees_units`.
- Co-op seats: `wingmen_party_pick` (wingmen.c); main.c's big match start ("AI wingmen (2026-12-17"), `g_party_side`,
  `g_party_wing_name`; `acr_gen1_match_follow` and `follow_mask` (acr_gen1_match.{h,c}); net_menu.c / net_party.c
  labels.

## Testing aids

- `ACR_NO_WINGMEN=1`: the box is YES / NO again.
- `ACR_WING_LOG=1`: every 2 s, the wingman's place, yours, its AP, target and controls.
- Key script (fuller MoA import, fresh HOME, `ACR_NO_TIPS=1`): 14 waits, `ok,wait,wait` (mail), `right,wait,ok`
  (MISSION), `down` x3 `,ok` (ARMORED CORE [R]), pick a row, `ok`, `right` x5 (pages), `ok` (box), `right,ok`
  (WINGMAN), then `up,ok` hires the dearest, `ok` alone flies alone.
- Copying a HOME: rewrite its `current-save.txt` to its own save, or the runs share the first copy's save.

## Way back

Split screen wingmen and the host's picks (2026-12-17): revert that merge commit; or set the box's row to 0. To
switch them off in code, make `SPLIT_COOP_WINGS_LOAD` leave `n_` 0 (main.c), and don't fill `ps.wing` (main.c,
search "the host's own AI wingmen"; net_party can stay at version 7).


Revert the merge commit (`git revert -m 1 <merge>`). `wingmen.txt` can be deleted; nothing in saves depends on it.
To keep wingmen but put the old ACR ARENA pilots back, revert only the `ai =` hunk in `arena.c` (not recommended:
it was a bug).
