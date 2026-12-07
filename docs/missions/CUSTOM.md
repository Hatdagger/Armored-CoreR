# Our own missions (mission files)

Since 2026-12-07 Armored-CoreR has its own missions written as short text files, instead of copying the disc
missions rule by rule (owner's decision: "I don't think the missions are worth all the effort we're putting in. Can
we generate our own missions using the in games maps and making up our own scenarios that tries to replicate enemy
placement"). Plan and the first five concepts: https://claude.ai/artifact/65oXLXQFiSHTCebPwTicx5

They are listed in MAIN MENU > MISSIONS > **ARMORED CORE [R]**, after P4 Qualifier. Each flies like a disc mission:
your garage AC alone on the mission map, then the usual income and expense report.

| Id | Mission | Requester | Map | Win | Clock |
|---|---|---|---|---|---|
| C1 | Warehouse Raid | Murakumo Millennium | 8 (Cavern Invasion's cavern) | the 6 cannon turrets (placements 5-10) down: they hang high on the walls of the tall store hall, so look up; the 10 heavy MTs are optional and hit at half strength; Evil Kiss left out | 4:00 |

## How a mission file works

One file per mission in `data/missions/acr/`, named `c<number>-<name>.toml`. It is built into the program (no import
needed), read when the MISSIONS screen opens and turned into an ordinary mission spec, so it plays on the same
runner and unit behaviours as the disc missions (`RUNNER.md`). Code: `src/gen1/acr_gen1_custom.{h,c}`.

- **Enemies and the drop point come from a disc mission's layout** on the same map (`layout = "MOA-08"`): the
  placements, their positions, AP and weapons come from your import exactly as that disc mission has them, and
  each enemy moves and shoots by its kind in that mission's spec. That is how a mission keeps the disc's enemy
  placement style without any more disc reading.
- **The layout's own rules are dropped**: its radio, cutscenes, pickups, doors it unlocks, win and fail. The file's
  `win` and `time` take their place. The engine rules every mission shares stay (start sequence, out of area,
  enemies appearing as you reach their map section, AC destroyed = failed).
- `remove = [n, ...]` leaves placements out (enemy placements are numbered from 4). A left-out placement counts as
  destroyed.
- `enemy_damage = 50` / `enemy_impact = 50`: the enemies' attack, and how hard their hits push you, as a percent of
  the disc's (default 100). Applies to every enemy of the mission, enemy-AC-bodied MTs' guns and blades included.
- `win = "destroy targets" with `targets = [n, ...]`, or `win = "destroy all"` (every enemy placement).
- `time = "4:00"` runs a mission clock from the moment you get the controls; at 0 the mission fails. Leave it out
  for no clock. The clock runs at the disc's 22 ticks a second.
- `pages = [...]`: the briefing, one string per page, `\n` for a new line, `@1 ... @0` for highlighted words. Keep a
  line under about 38 characters so it fits the briefing box on a 4:3 screen at 480p.

Which placements a map has: the disc mission's spec in `data/missions/moa/moa-mNN.json` ("units" notes) and
`docs/research/gen1-stages.md` "Mission units".

Not yet (later steps of the plan): extra enemies at new positions, enemies borrowed from another map, enemy ACs
from arena Ravens or AI Battle cards, waves after a count or a time, a "reach this spot" win, radio lines of our
own, and the Alternate / Altered variants (owner: Standard only first, 2026-12-07).

## Testing aids

- `ACR_MISSION=C1` flies it straight away.
- `ACR_UNITS_DOWN_AT=600 ACR_UNITS_DOWN_WAITING=1` destroys every enemy 0.6 s after you get the controls,
  including the ones still waiting for their map section (C1's turrets are far away): the win and the report follow.
- `ACR_MISSION_WATCH=1` logs where you are once a second, as for the disc missions; with
  `ACR_MISSION_WATCH_UNITS=1` also every unit (placement, awake, down, AP, place, target) and your AP.
- `ACR_PLAYER_AT="x,y,z"` (game x, y down, z) and `ACR_PLAYER_FACING=n` start you somewhere else on the map, e.g.
  `ACR_PLAYER_AT="-2500,-6000,6000"` in C1's store hall under the turrets.

## Owner's first play (2026-12-07) and the fixes

- "I don't think the cannons spawned": they do (all six wake and fire), but they hang about 3,600 above the floor of
  the store hall, above the view. Kept where the disc has them; the briefing now says to look up for them.
- "There's an AC on the map that is not tangible and doesn't move": Evil Kiss was left out of the fight but still
  drawn as scenery. Left-out placements are no longer drawn.
- "Enemy MTs are also really strong and have heavy impact": they fire the disc's numbers (machine gun attack 528,
  impact 4, a 1,500 blade). New `enemy_damage` / `enemy_impact`; C1 uses 50 / 50. Headless, standing by the start
  MTs: each hit took 148 AP instead of 296.

## Checked (2026-12-07)

- Unit tests (`tests/test_gen1_mspec.c`, "Our own missions"): reading, files that can't fly, the spec it makes
  (map 8's unit kinds, Evil Kiss left out), the win, the clock's failure, "destroy all"; every built-in file makes
  a spec. `tests/test_gen1_missions.c`: our missions are listed after P4.
- Headless on the real map 8 (MoA import): 16 enemies join (Evil Kiss left out), the clock counts from 4:00, all
  enemies down -> MISSION ACCOMPLISHED and the report pays 24,000 C. Briefing pages read at 640x480.
- Not checked: a real screen and controller, and a full fly-through to the turrets by hand.
