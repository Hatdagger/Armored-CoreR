# Graphics options

SYSTEM > SETTINGS > GRAPHICS holds optional looks. Every row's standard value is the look the game had before
it, so nothing changes until a player turns a row on. Looks only: none of them changes what happens in a fight,
so two players with different settings stay in step online. Target: readable on a 4:3 CRT at 480 lines; cost
noted for Android tablets, which are already held back by their graphics chips (docs/PERFORMANCE.md).

Survey and ranking: owner approved four upgrades on 2026-12-07, built in this order, one PR each.

| Row | Values | What it does | Cost |
| --- | --- | --- | --- |
| AC LIGHTING | CLASSIC (standard), DISC | DISC lights each AC with the light set of the stage area it stands in, as the disc's AC draw does. CLASSIC is one fixed light everywhere. | CPU only, the same work as before: none on tablets |

`settings.toml`: `ac_lighting` (0/1).

## AC LIGHTING

**What the disc does.** Master of Arena's AC draw (`0x80062C00`, ACG1PLUS `docs/research/mapping/renderer.md`)
sets the AC's area light set before drawing it: `SetColorMatrix`, `SetBackColor`, and the light matrix times the
AC's rotation. The stages already used those sets (docs/research/gen1-stages.md, "Stage lights"); the ACs did not.

**How.**
- `acr-import` (`acr_stages_moa.c` `write_lights`) writes `stages/NN/lights.txt`: the light sets the stage uses
  (light matrix, colour matrix, back colour, fog value) and each area's box and set, in game axes. An import from
  before 2026-12-07 gets its stages written again at the next start (`acr_import.c`, probe `stages/39/lights.txt`).
- `demo_stage.c` reads it (`read_lights`, x turned to the engine's map side) and `demo_stage_light` turns the
  set of the area nearest a point into `acr_lighting`: ambient = back colour / 4, each light's colour = colour
  matrix / 64, its direction the light matrix row turned to engine axes and reversed (the GTE's rows point toward
  the light). That assumes an AC's faces are lit from the colour 0x404040 like the stage's (`?`, not traced in
  the mesh draw): an AC standing on a floor comes out as bright as the floor.
- `main.c` `draw_ac`: `g_ac_lit` = the fixed light, or the area's light 200 units above the AC's feet when the row
  is DISC and a stage is loaded. Missiles, mission units and the garage keep the fixed light.
- Not done: the disc also sets fog per set for objects (`SetFogNearFar(v / 16, v / 4, 160)`, far colour black;
  Dark Warehouse and Seabed 20,000, Pillar Hall 10,000). Whether the AC mesh draw uses depth cueing is not
  confirmed, and turning distant ACs black would hurt reading them on a CRT, so it is left out.

**Checked.** Headless fights on Green Silo (the dome floor's set 10: dimmer and green) and Dark Warehouse (set 1:
dimmer) with the row on and off; the GRAPHICS page at 640x480.

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "AC LIGHTING".
