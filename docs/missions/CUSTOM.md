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
| C2 | Salvage Squad | Murakumo Millennium | 15 (Destroy Giant Tank's desert) | destroy all: three ACs borrowed from map 18 (Enter Factory), at half strength. The giant tank is already a wreck: its 7 guns stay on it, dark, still and smoking/sparking | none |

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
- `wrecked = [n, ...]`: placements left out of the fight but still drawn, darkened to 2/5 and never moving, with
  the low-AP smoke and sparks (DAMAGE SMOKE's worst) rising from their top for the whole mission, whatever the
  DAMAGE SMOKE setting. The puffs are sized to the placement (`fx_set_wreck_points`). Wrecks count as destroyed.
- `add_from = 18` with up to 8 `add = [placement, x, y, z, facing]`: units borrowed from another mission map's
  layout (its AP, weapons and enemy-AC build from your import), put at our own spots (positions as objects.toml
  writes them: engine x, y down, z; facing 0-4095). They join as placements 50, 51 ... of type 100 + their own
  type so they never clash with this map's, keep the kind they have on their own map, and are always enemies.
- `fence = 22000`: on a map with no edge walls, units are kept within that many units of the map's middle on x
  and z (they are put back on the edge and stop going that way). 0 or left out: no fence. Not the disc's.
- `win = "destroy targets" with `targets = [n, ...]`, or `win = "destroy all"` (every enemy placement).
- `time = "4:00"` runs a mission clock from the moment you get the controls; at 0 the mission fails. Leave it out
  for no clock. The clock runs at the disc's 22 ticks a second.
- `pages = [...]`: the briefing, one string per page, `\n` for a new line, `@1 ... @0` for highlighted words. Keep a
  line under about 38 characters so it fits the briefing box on a 4:3 screen at 480p.

Which placements a map has: the disc mission's spec in `data/missions/moa/moa-mNN.json` ("units" notes) and
`docs/research/gen1-stages.md` "Mission units".

Not yet (later steps of the plan): enemy ACs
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

## C2 Salvage Squad (2026-12-07)

Owner: "Can we do 15 but make the tank already destroyed and smoking. Player encounters a squad of 3 AC's and had to
take all 3 of them down" and "Just add in the smoke and sparking effects we added to low ap AC's where the guns
were. The guns themselves should still be present but darker and not move".

- Map 15's placements 4-10 (the tank's guns) are `wrecked`; the tank body is map scenery and stays as it is.
- The squad is map 18's placements 4, 5 and 7 (enemy ACs, AP 17,000 / 17,000 / 15,000) at (-2500, 0, -1500),
  (0, 0, -500), (2500, 0, -1500), between your start (z -11,000) and the tank, facing you. Enemies at 50 / 50.
- `fence = 22000`: the desert floor runs 26,250 out each way and has no walls.
- Headless on the real map 15 (MoA import): 3 units added from map 18, 7 wrecks smoking; the ACs wake, close in and
  fight you near the start (they stayed within about 1,000 of you over 90 s). An AC placed at x 25,000 for the test was
  inside 22,000 a second later. Smoke shows as dark grey columns over the gun domes from the start point.
- Not checked: a real screen and controller, and a full win by hand.
