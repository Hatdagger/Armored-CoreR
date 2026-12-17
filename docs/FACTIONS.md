# Factions and the corporate war (REMOVED 2026-12-16)

> **Removed.** Owner, 2026-12-16: "Let's drop the factions thing and parts unlocked progression (not counting the
> arena unlocks). Remove the winning factions thing". The allegiance page, the war board, war pay, Independents'
> pay and bills, WAR AID and the relay's `/v1/war` are gone; the planned faction parts, raids-for-parts, per-side
> arenas, defection and debt will not be built. What stays: mission clients (colour tags, the LEFT / RIGHT filter,
> per-client progression) and the per-mission STANDINGS page (clear rate, fastest clears, no sides). The way back
> is in docs/CHANGELOG.md. The rest of this file is kept as the record of what was built.


Owner, 2026-12-12 (by voice): at the start the player swears to **Murakumo Millennium, Chrome or Independent**
(the Nest was a fourth side until 2026-12-13, see below). Missions are sorted by that side; every mission gets online standings; players' results add up to a
monthly war between the corps; Independents are pushed to help whoever is losing. The full plan and the owner's
decisions: project doc "Factions and the corporate war: plan" (https://claude.ai/artifact/9zTDSk8PYPnmyhJot81JkF).

## The owner's decisions (2026-12-12)

| | Decision |
| --- | --- |
| Sides | Murakumo and Chrome are at war. The Nest are enforcers for hire, working for whoever pays best; high-rank Nest pilots get betrayed more often. Independents belong to nobody: hunted by all, near-suicide jobs, the biggest pay, higher repair and ammo costs, but free to pull out of a job. Corp pilots get escorts and partners on hard jobs. |
| A. Switching | Discouraged. Only through a big DEFECTION mission stacked against the pilot. Failing it leaves a debt; until it is paid only that client's missions are offered. |
| B. Parts | Shop parts split into Murakumo, Chrome and Nest groups. Murakumo / Chrome parts unlock by RAID missions on their facilities, Nest parts by Nest contracts. Independents unlock a client's parts by finishing that client's jobs. |
| C. War effects | The war changes pay (the losing corp pays more) and which missions are offered. Must still work with few players. |
| D. What counts | Only missions shipped with the game. No community missions, MY MISSIONS files or custom maps. |
| E. Seasons | Monthly; the first season starts January 2027. Also an arena per side: Murakumo, Chrome and Nest have ranked lists in brackets (C, B, A..., 5-10 entries each, a set number of missions to move up); Independents a free sub-arena-style list where anyone can be challenged. |
| F. Cheating | Limits, sanity checks and admin tools first; replay checks later if needed. |
| Nest neutral (2026-12-13) | Owner: "the NEST should remain neutral and cut from the factions. Instead we will just keep it 3 way with independent". Raven's Nest is no longer a side: it stays a client whose jobs anyone can take, with no war effect and no war bonus. Nest betrayals are dropped. Parts (owner's pick on 2026-12-13): three groups stay, Murakumo, Chrome and Nest; Nest parts are neutral and unlock by finishing Nest contracts, for any side. Arenas (assumed, not yet confirmed): bracket arenas for Murakumo and Chrome, the open list for Independents, and the regular arena as neutral Nest ground. |

## Stages

1. **Done (this change).** The ALLEGIANCE page, the side in the save, the mission list sorted by side.
2. **Done.** Relay results and per-mission standings (clear rate, best times, rate per side), with limits and checks.
3. **Done.** The war board: monthly seasons, points fading, pay changes, Independents' pay,
   costs and WAR AID order.
3b. Offered missions changing with the war; Independents' hard versions and hunters; corp escorts.
   These need mission content (variants per side) and are next.
4. Faction parts and RAID missions; the per-side arenas; defection missions and debt. Started 2026-12-13: Uplink
   Hack team missions locate a corp's resource centres and unlock RAID missions on them (`needs`): C36 Uplink:
   Murakumo unlocks C37 Raid: Murakumo Refinery (docs/missions/CUSTOM.md). Raids don't give parts yet.
5. Mission builder fields, admin tools, the player guide.

## Stage 1: what is in the game

- **ALLEGIANCE** (`src/platform/sdl3/allegiance.c`): over the main menu, the first time it opens on a save that has
  no side. Three cards, one full-width row each (13- and 11-unit text, readable at 640 x 480; four cards in a 2 x 2
  grid until 2026-12-13), arrows choose, A picks, then
  "SWEAR TO ...? A: SWEAR  B: NOT YET". The side is saved in the save file's `[missions]` section as
  `allegiance = "murakumo" | "chrome" | "independent"`; a save without the line has no side yet (older
  games ignore the line). A save sworn to "nest" before the Nest went neutral reads as no side, so the page asks again. There is no way to change side in the game yet (stage 4 adds defection); to change it
  by hand, edit or delete that line in the save.
- **Mission list** (`src/platform/sdl3/missions.c`): every row has a colour tag for its client's side (Murakumo red,
  Chrome blue, Nest purple). The list puts your side's jobs first, then the other sides', then clients outside
  the war (an Independent sees them all alike for now). LEFT / RIGHT shows one client's jobs only (Murakumo,
  Chrome, Nest) and back. The line under MISSION REPORT says your side and what is shown.
- **Mission files**: `requester` decides the side; new optional `against` (docs/missions/CUSTOM.md). C23 Dune Gang
  and C35 Thirty ACs are now Nest jobs (were Murakumo): 17 Murakumo, 13 Chrome, 3 Nest (with P4). Since the Nest
  went neutral these are jobs outside the war for every side.
- **Code**: `src/gen1/acr_gen1_faction.{h,c}` (names, save words, client to side, rivals, list order);
  `acr_gen1_mission_record.allegiance`; `acr_gen1_mission_info.against`.

## Stage 2: online mission standings

- **Results**: when a mission shipped with the game (P4, C<n>) ends, the game queues a result: player id (the save's,
  as for shared builds), mission, side, cleared or failed, time taken, AP left in percent, pilot name. The queue is
  `results-queue.txt` in the pref folder and is sent in the background (`src/platform/sdl3/results.c`); with no
  answer it tries again a minute later, so results made offline go later. No result is sent without a side or for
  MY MISSIONS / disc missions.
- **Relay** (`relay/worker.js`, table `results`): `POST /v1/results`, `GET /v1/results/<mission>` (format at the top
  of the file). Checks: only `P4` / `C<n>`, the three sides (murakumo, chrome, independent; `nest` is refused as a side
  since 2026-12-13 but kept as a client), times 1-3600 s, a clear takes 10 s or more and leaves AP,
  5 results a player and mission a day, 200 a home a day, banned players refused, pilot names through the word
  filter. Standings leave banned players out.
- **STANDINGS** page: X on a mission in the list (not in MY MISSIONS, where X gets a mission by code). The client,
  attempts, clears and clear rate, the same by side with a bar, and the 10 fastest clears (one per pilot) with the
  pilot's side. All-time for now; the monthly seasons come with the war board (stage 3).
- Admin tools for results (zero a player) are in stage 5; banning a player on the admin page already hides their
  results.

## Stage 3: the war board

- **Relay** `GET /v1/war`: monthly seasons (season 1 = January 2027); until then a PRESEASON trial counting from
  1 December 2026. A cleared Murakumo or Chrome job gives its client 10 points (20 when an Independent flew it:
  WAR AID) and takes 5 from the side it hurt (`against`, by default the other corp). Points fade by half every
  7 days. Both corps start each season on 100 and drift up to 10 points a day by themselves (the same for
  everyone), so the line moves with few players. The corp behind pays a bonus on its jobs: 1.5 x how far its
  share is under 50%, at most 40%.
- **Pay** (`acr_faction_pay`): the client's bonus; Nest jobs are neutral and get no war bonus (until 2026-12-13 they
  paid the bigger corp bonus); Independents get +25% on every job and pay +50% for repairs and ammunition (`acr_faction_cost`). Shown in
  the list, the briefing and the report. Offline: no bonus.
- **Independents' list**: the losing corp's jobs first, marked WAR AID in the status column.
- **WAR BOARD** (X on the MISSIONS folders): the season, the two corps as one bar pulled each way, points, the pay
  bonus, a line saying the Nest is neutral, last season's winner, and what it means for your side.

### Test aids

- `ACR_ALLEGIANCE=murakumo|chrome|independent`: a save with no side gets that one, no page.
- With a key script (`ACR_KEYS`) the page is skipped (old scripts keep working); `ACR_ALLEGIANCE=ask` shows it.
- A local relay: `node relay/dev_server.mjs 8787` and `ACR_RELAY=http://127.0.0.1:8787`. Auto-wins
  (`ACR_ROGUE_AUTOWIN`) clear in under 10 s, so the relay refuses those results (the game drops them).
