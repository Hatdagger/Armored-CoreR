# Big-match arenas (maps 181 and up)

Added 2026-12-17. Owner: "let's have another thread focus on new and interesting arenas with increased player
counts in mind." The disc arenas were made for two ACs; these are our own, built from disc map tiles at import
time like the mission maps (docs/maps/KITBASH.md), and sized for 8 to 16 ACs.

| Map | Name | Made from | Size | Starts | Idea |
|---|---|---|---|---|---|
| 181 | ATOLL TWELVE | AC1 102 (Remove Gun Emplacement): twelve gun islands in a chequer round an open lagoon, shallow walkable sea | 52,500 square | ring of 22,000 | Lanes of water between the islands; every start looks down a lane with an island to duck behind; the lagoon in the middle is the open killing ground; island tops are high ground. |
| 182 | CROSSFIRE QUAY | AC1 117 (Guard Wharf Warehouse): its block of sheds four times, packed into one maze of alleys, a wide apron round it, water past the apron | 60,000 square | ring of 23,500 | Short way across is through the alleys (close fights), safe way is round the apron (long shots). |
| 183 | FROST CROWN | PP 63 (Destroy Receiving Base): its round rocky hill five times, one in the middle and one on each side, open snow between | 60,000 square | ring of 25,500 | Hills are the high ground and the only cover: the middle one sees the whole field and is seen by everyone. Needs the Project Phantasma disc. |

181 and 182 need the Armored Core (AC1) disc imported, 183 Project Phantasma's; without the disc they are skipped in the stage pickers, as any stage
the import lacks.

Added later on 2026-12-17: 183 Frost Crown, and cover on 182's apron (recipe v2: eight pairs of the quay's small
sheds 19,500 out, in front of every other free-for-all start and to both sides of the team starts). Both recipes
fill the ground first and put the pieces on top (a `fill` after small pieces leaves holes under them).

## Starts (teams and free-for-all)

A big fight places its ACs with `big_spawn` (main.c): the teams spread evenly on a ring whose middle is half way
between the stage's two starts and whose radius is half the distance between them, each team in a line, facing
in. So an arena's recipe sets the ring with `start_1` / `start_2` (opposite ends of it). Both arenas keep the whole
ring clear of cover for any count: 2 teams start at opposite ends, 4 at the compass points, a 16-AC free-for-all
every 22.5 degrees. A plain two-AC versus uses the same two starts (a long walk: these are big).

## Where they show

- Versus stage pickers (split screen VERSUS, NETWORK host STAGE row, BIG MATCH): after the versus-only stages,
  before OPEN TEST FLOOR (`stage_list_versus`, now 25 long; `NET_MENU_STAGES` 25).
- Not in the Arena / Rogue Arena list (`stage_list_fight`): ranked 1-on-1 fights stay on the disc arenas.
- `stage_list_own_arena(id)`: 1 for 181 to 183. A fight on them never starts a mission (they are kitbash maps,
  which otherwise count as mission maps).

## Testing (no screen)

```
ACR_STAGE=181 build/armored-corer <import> --test --ai-vs-ai --big 8 --teams 2
ACR_STAGE=182 build/armored-corer <import> --test --ai-vs-ai --big 16 --teams 16
```

Checked 2026-12-17 at 640x480: 8 ACs on 2 teams on 181 and a 16-AC free-for-all on 182 start on the ring and
fight. Not played by the owner yet; AI route-finding round the sheds and islands is the stock fight AI's.

## Adding one

A recipe `data/maps/acr/k18N-*.toml` with `start_1` / `start_2` as the ring, its id in `stage_list_versus`
(raise `STAGE_LIST_VERSUS_N` and `NET_MENU_STAGES`), a name in `k_names`, and the id in `stage_list_own_arena`.
Ids up to 189 are ours.

## Way back

Take 181 / 182 out of `stage_list_versus` (counts back to 22) to hide them; delete the recipes to stop building
them (players' `stages/181`, `stages/182` stay in their import, unused). Or `git revert -m 1 <merge commit>`.
