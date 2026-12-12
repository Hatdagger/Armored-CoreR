# Factions and the corporate war

Owner, 2026-12-12 (by voice): at the start the player swears to **Murakumo Millennium, Chrome, Raven's Nest or
Independent**. Missions are sorted by that side; every mission gets online standings; players' results add up to a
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

## Stages

1. **Done (this change).** The ALLEGIANCE page, the side in the save, the mission list sorted by side.
2. Relay results and per-mission standings (clear rate, best times, rate per side), with limits and checks.
3. The war board: monthly seasons, points fading, pay changes, offered missions changing, Nest hire rates,
   Independent rules.
4. Faction parts and RAID missions; the per-side arenas; defection missions and debt.
5. Mission builder fields, admin tools, the player guide.

## Stage 1: what is in the game

- **ALLEGIANCE** (`src/platform/sdl3/allegiance.c`): over the main menu, the first time it opens on a save that has
  no side. Four cards (2 x 2, 13- and 11-unit text, readable at 640 x 480), arrows choose, A picks, then
  "SWEAR TO ...? A: SWEAR  B: NOT YET". The side is saved in the save file's `[missions]` section as
  `allegiance = "murakumo" | "chrome" | "nest" | "independent"`; a save without the line has no side yet (older
  games ignore the line). There is no way to change side in the game yet (stage 4 adds defection); to change it
  by hand, edit or delete that line in the save.
- **Mission list** (`src/platform/sdl3/missions.c`): every row has a colour tag for its client's side (Murakumo red,
  Chrome blue, Nest purple). The list puts your side's jobs first, then the other sides', then clients outside
  the war (an Independent sees them all alike for now). LEFT / RIGHT shows one client's jobs only (Murakumo,
  Chrome, Nest) and back. The line under MISSION REPORT says your side and what is shown.
- **Mission files**: `requester` decides the side; new optional `against` (docs/missions/CUSTOM.md). C23 Dune Gang
  and C35 Thirty ACs are now Nest jobs (were Murakumo), so each side has some from the start: 17 Murakumo,
  13 Chrome, 3 Nest (with P4).
- **Code**: `src/gen1/acr_gen1_faction.{h,c}` (names, save words, client to side, rivals, list order);
  `acr_gen1_mission_record.allegiance`; `acr_gen1_mission_info.against`.

### Test aids

- `ACR_ALLEGIANCE=murakumo|chrome|nest|independent`: a save with no side gets that one, no page.
- With a key script (`ACR_KEYS`) the page is skipped (old scripts keep working); `ACR_ALLEGIANCE=ask` shows it.
