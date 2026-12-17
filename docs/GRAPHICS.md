# Graphics options

SYSTEM > SETTINGS > GRAPHICS has two rows since 2026-12-08: **VISUALS** (UPGRADED, the standard, or ORIGINAL) and
**FIGHT INTRO**; a third since 2026-12-15, **PLAYERS' EMBLEMS** (SHOW, the standard, or HIDE: other players' emblems
on their ACs online, docs/CHANGELOG.md). VISUALS turns every look below on or off together; they are no longer rows of their own. Looks
only: none of them changes what happens in a fight, so two players with different settings stay in step online.
Target: readable on a 4:3 CRT at 480 lines; cost noted for Android tablets, which are already held back by their
graphics chips (docs/PERFORMANCE.md).

Since 2026-12-17 VISUALS also sets **hangar life** (the hub room's crane, crew, status board, chase lamps, dust and camera drift, `hangar3d_life`) and **menu flair** (hub terminal radar and signal trace, garage part scanner, `flair_*` in garage.c).

## VISUALS (one row, UPGRADED as standard; 2026-12-08)

**Why.** Owner, 2026-12-08, with a screenshot of every row turned on: "let's make these the default settings so
people see the upgrades. if they have little cost just make it a whole original or upgraded visuals toggle and remove
individual settings".

**What it sets.** UPGRADED: AC LIGHTING DISC, FLASH LIGHTS, GLOW, SHADOWS AC SHAPE, CONTRAILS, LANDING DUST, BOOST
DUST, DAMAGE SMOKE, WATER SPLASHES, HEAT HAZE, all on. ORIGINAL: all off (one fixed light, round shadows, no extra
effects: the game's look before 2026-12-07). FIGHT INTRO stays its own row: it is not a look but a 14 s sequence
before the first round, online it is the host's choice, and some players will want it off while keeping the looks.

**Cost, measured** headless (Mesa's software renderer, one core, 640x480 with 4x anti-aliasing, `--test --ai-vs-ai`,
a 30 s window from 9 s in, same build with a local frame counter in `gl_swap`), both renderers: desktop OpenGL and
the OpenGL ES one Android uses (`-DACR_RENDER_GLES=ON`). Frames a second, ORIGINAL -> UPGRADED:

| Stage | OpenGL | OpenGL ES (Android path) |
| --- | --- | --- |
| Ocean Platform (39: sky, sea, few effects) | 32.0 -> 29.4 (+2.7 ms a frame) | 25.8 -> 25.1 (+1.0 ms) |
| Desert (15: busy, dust, black smoke) | 37.4 -> 31.9 (+4.6 ms) | 29.5 -> 25.7 (+5.0 ms) |

One look at a time on the desert, OpenGL ES (the busiest case): GLOW +2.9 ms, HEAT HAZE +1.9, LANDING DUST +1.5,
BOOST DUST +1.3, SHADOWS +1.3, DAMAGE SMOKE +0.8, FLASH LIGHTS and AC LIGHTING about nothing (CPU only). Repeat runs
of the same setting differ by up to 2 fps, so single numbers under about 1.5 ms are within noise. No single look
stands out: the cost is spread over the see-through effects (fill), and the software renderer exaggerates fill, so a
real graphics chip pays less. Hence one row. If a slow machine needs speed, DISPLAY's 3D RESOLUTION and ANTI-ALIASING
gain far more (docs/PERFORMANCE.md). Original Xbox: not measured (its build is still only a core smoke test,
docs/ROADMAP.md); GLOW is the first look to give its own row again if it turns out costly there or on a tablet.

**Old settings files.** `settings.toml` now has `visuals` (0/1). The older lines (`ac_lighting`, `flash_lights`,
`glow`, `shadows`, `contrails`, `landing_dust`, `boost_dust`, `damage_smoke`, `water_splashes`, `heat_haze`) are
ignored: every visit to SETTINGS used to write them all as 0, so they say nothing about a player's choice. A file
from before loads as UPGRADED with every other setting (FIGHT INTRO included) kept, and the next save writes
`visuals` in their place. Headless tests: `visuals = 0` in an `ACR_SETTINGS` file for the old look.

**How.** `settings.c`: `SETTINGS_STANDARD` (now named fields) has `visuals = 1` and every look on;
`settings_visuals()` copies `visuals` into the ten fields after loading, on the row and on STANDARD SETTINGS.
`main.c` still reads the ten fields, unchanged. `garage.c`: the GRAPHICS entry's two info lines.

**Checked.** Headless: an old settings.toml with every look 0 and FIGHT INTRO 0 opens the page as VISUALS UPGRADED,
FIGHT INTRO OFF, other values kept; RIGHT on VISUALS shows ORIGINAL and saves `visuals = 0`. Page at 640x480:
project files `screens/visuals-toggle/`.

**Way back.** See docs/CHANGELOG.md, 2026-12-08 "VISUALS".

Survey and ranking: owner approved four upgrades on 2026-12-07, built in this order, one PR each.

The looks VISUALS sets (until 2026-12-08 each was its own row with the first value as standard):

| Row | Values | What it does | Cost |
| --- | --- | --- | --- |
| AC LIGHTING | CLASSIC (standard), DISC | DISC lights each AC with the light set of the stage area it stands in, as the disc's AC draw does. CLASSIC is one fixed light everywhere. | CPU only, the same work as before: none on tablets |
| FLASH LIGHTS | OFF (standard), ON | Muzzle flashes, hits, fireballs, flares, energy glows and explosions light up the ACs near them for as long as they burn. | CPU only: one pass over the effects a view, a few sums an AC; nothing on tablets |
| SHADOWS | ROUND (standard), AC SHAPE | AC SHAPE lays each AC's own outline on the floor under it (straight down), in place of the round shadow. | The AC's triangles drawn a second time, flat and see-through: small, a little more on tablets |
| GLOW | OFF (standard), ON | A soft halo round flashes, fireballs, explosions, energy shots (down the length of laser and beam bolts), rifle blobs, laser blades and boost flames. Not on the disc. | A few more see-through squares round each effect: small, but it is extra filling, so tablets pay a little during busy moments |

| CONTRAILS | OFF (standard), ON | Under an open blue sky, an AC boosting high and fast leaves thin white trails from its nozzles, like a plane's, that widen and fade. Not on the disc. Added 2026-12-07 on the owner's ask. | A few see-through strips an AC while it flies: small; nothing on other stages |

| LANDING DUST | OFF (standard), ON | A ring of dust where an AC lands, bigger the harder it lands; in water a splash at the surface (white burst, drops and spray). Not on the disc. Added 2026-12-07 on the owner's ask. | 6-16 soft puffs (and up to 26 drops in water) a landing: small |
| BOOST DUST | OFF (standard), ON | Dust kicked up behind an AC boosting along the ground (spray in water), and sparks from its feet while it skids to a stop after a two-legged ground boost. Not on the disc. Added 2026-12-07. | About 30 soft puffs an AC while it ground-boosts: small, some extra filling on tablets |

| DAMAGE SMOKE | OFF (standard), ON | An AC below half its AP trails grey smoke from its body, more often, bigger and darker the lower it gets; below about a fifth, the odd spark. Not on the disc. Added 2026-12-07. | One soft puff every 60-220 ms per damaged AC: small |
| WATER SPLASHES | OFF (standard), ON | A splash at each step of an AC walking in water, as the disc's footsteps do, and where a shot meets the water. Added 2026-12-07. | A dozen drops and a few puffs a splash: small |
| HEAT HAZE | OFF (standard), ON | Hot air shimmers behind a burning booster (fades in as it lights, lingers half a second after) and at the barrel of an energy weapon just fired (laser and pulse rifles, energy arm guns; rises and fades in about half a second). The bend is at most about 2.5 pixels at 480 lines and never touches the HUD. Not on the disc. Added 2026-12-08 on the owner's ask. | One copy of the screen box round the spots and a small grid per spot (up to 24): measured no fps change headless at 640x480; nothing while nothing is hot |
| MORE FIGHT EFFECTS | with VISUALS (never its own row) | Embers out of fireballs, sparks and grit where rounds land, gun smoke at the barrel; an AC's end throws a shock ring, its plating and dust, then the wreck burns and smoulders; destroyed mission units throw wreckage and smoke. Not on the disc. Added 2026-12-17 ("MORE FIGHT EFFECTS" below). | Small glows and puffs: a normal fight measured within noise; about +1 to +5 ms a frame while a wreck burns right in front of the camera (software renderer, 640x480) |
| FIGHT INTRO | ON (standard), OFF | Arena and VS fights open with a skippable intro (a glide over the field with the match card, each AC up close, a wide shot), then READY swings the camera into place and fades the HUD in. Online: the host's. docs/FIGHT-INTRO.md. Added 2026-12-07 on the owner's ask. | Nothing in the fight; 14 s before the first round (A skips) |
| TITLE SCREEN | MOVIE + TITLE (standard), TITLE ONLY, OFF | At start: the intro movie (any button skips), then the title screen; left alone on the title it plays demo fights and the movie in turn. OFF starts at the hub as before. docs/TITLE.md. Added 2026-12-16 on the owner's ask. | Nothing in fights; the films book nothing |

`settings.toml`: `visuals` (0/1) since 2026-12-08. The older per-look keys (`ac_lighting` ... `heat_haze`) are no
longer read.

## MORE FIGHT EFFECTS (with VISUALS; 2026-12-17)

**Why.** Owner, 2026-12-17: "give users more eye candy all around. things to look at, make looking at things feel
interesting". This is the fight-effects part (hub, menus, map ambience and result screens were other threads').
Shell casings and scorch marks stay out: the owner skipped both on 2026-12-07.

**What it adds** (all our own, none on the disc; on with VISUALS UPGRADED, all gone with ORIGINAL):
- **Embers**: every fireball throws 3-5 glowing specks that arc and fall (missiles, rockets, shells, unit blasts).
- **Where a round lands**: 4-5 sparks bounce back off the AC or the wall and fall (3 slow blue motes for energy
  weapons); a solid round also knocks a puff of grit off a wall. Blade waves keep the disc's own sparks.
- **Gun smoke**: a faint wisp at the barrel of solid-round weapons (4 rounds in 10, so machine guns don't fog up).
- **An AC's end**: two shock rings race out over the floor under it (none when it dies more than 700 units up),
  its plating flies off in its own paint with bare-metal pieces, dust is kicked up (a splash in water), 26 embers.
  Then the wreck **burns** for 16 s (flames at its feet and out of the body, a leaning column of black smoke,
  embers), dying down, and **smoulders** with thin grey smoke for the rest of the round.
- **A destroyed mission unit**: grey wreckage sized to its body and three puffs of dark smoke; the big ones a ring.

**How.** All in `fx.c` under "MORE EFFECTS": `fx_set_more` (main.c passes `g_settings.visuals`), `ember`/`embers`,
`more_hit` (called from `shot_ended` before the disc's own flash), `ring_add` + a made ring picture drawn flat with
the additive blend, `pyre` (per fighter, from the fighter loop of `fx_update`), `ac_blast_more`, `unit_blast_more`.
Looks only: nothing reads back into the fight, so replays and online play are untouched. With several wrecks
burning each one's fire and smoke thin out (the rate divides by wrecks / 3), so a 30-AC battle stays inside the
1,536-particle pool.

**Cost, measured** headless (Mesa's software renderer, one core, 640x480, 4x anti-aliasing, a local frame counter),
same build with `ACR_NO_MORE_FX=1` as the old look: desert AI-vs-AI fight, 30 s, two runs each: 28.2 / 27.4 fps
with, 29.2 / 27.3 without (inside the 2 fps run-to-run noise). The worst case, the camera right behind its own
burning wreck on Dark Warehouse, 15 s: 18.8 / 17.8 with, 19.1 / 19.7 without (+1 to +5 ms a frame, all fill, which
the software renderer exaggerates). The round is over by then. Android and Xbox: not measured on real hardware.

**Checked.** Headless at 640x480: Dark Warehouse, Ocean Platform (in the sea: splash, no dust), the desert, mission
C26 (seven guns destroyed at once), deaths on the ground and in the air. Pictures: project files `fight-effects/`.
Test aids: `ACR_NO_MORE_FX=1` (off), `ACR_KILL_AT="ms[,fighter]"` (an AC loses all AP then),
`ACR_CAM_OFF="dx,dy,dz"` (a camera that far from the player, looking at it).

**Way back.** See docs/CHANGELOG.md, 2026-12-17 "More fight effects".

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

## FLASH LIGHTS

**What the disc does.** Each frame the disc gathers up to 16 area lights (`0x8005B96C`, list `0x801ADC70`) and
the object draw lights models with them through a per-corner lamp table (`0x800A40A8`). Known sources: unit muzzle
lights (unit +0x150: 15, colour 180, 160, 140), the impact flash word's light colour (bits 10-12), and timed
shells in flight (shell table +4 strength 1,600, +9 colour fac896). The falloff and the lamp table are not traced.

**How.**
- `fx.c` `fx_lights`: the effects being drawn as points of light, the strongest 8: additive hot glows, fireballs,
  fire, flares, energy glows, sparks and the flash word's atlas sprites (warm, fire, blue or magenta by kind,
  times the sprite's tint), and the explosion spheres. Reach = 5 x the sprite's size (300-4,000; spheres 6 x
  their radius, 600-6,000); strength fades with the effect.
- `fx_light_ac`: their sum at a point (falloff (1 - d / reach) squared) as one extra directional light from the
  flashes toward the AC, x 120 (matched by eye: a green AC turns warm but keeps its colour), plus a fifth of it
  as ambient. `acr_light.h` now has room for 4 lights (`ACR_LIGHTS_MAX`): the stage's 3 and this one.
- `main.c`: `g_flash` is taken just before a view's ACs are drawn, `draw_ac` adds it to `g_ac_lit`. Works with
  AC LIGHTING either way. The stage's faces keep their baked light (not lit by flashes).

**Checked.** A headless Dark Warehouse fight, 40 frames in a row: the AC warms when shots and explosions are near
and is unchanged otherwise.

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "FLASH LIGHTS".

## GLOW

**Not on the disc**: an addition. A full-screen bloom (blurring the bright parts of the picture) would need
shaders the desktop back end (OpenGL 2.1, fixed function) doesn't use and a full-screen pass every frame, which
tablets can't spare; it would also soften the stage and the HUD's 3D marks. So the glow is drawn per effect.

**How.** `fx.c` `draw_halos`, the last thing `fx_draw` draws, when `fx_set_glow(1)` (`main.c` passes the row each
frame): one 64 x 64 white falloff texture of our own (`halo_tex`, not the disc's pictures), tinted and added
(no depth writes, no fog), one batch:
- each of the 16 strongest `fx_lights` (flashes, fireballs, flares, energy glows, explosion spheres): 0.4 x the
  light's reach across, 40 % of its colour;
- energy shots and glowing billboards (the disc's look, or ENERGY / BLOB by type): 7 x the shot's width across
  (120-600), 30 % of its colour;
- boost flames: 130 across at each nozzle, 16 % of the flame colour (more washed the AC out from behind).
- laser and beam bolts (the disc's ENERGY streaks, 2026-12-07): three more halos down the streak, smaller and
  fainter toward the tail (24 % of the colour at most);
- laser blades (2026-12-07): five halos along the lit beam, 150 across, 22 % of the blade's colour, following
  the beam's fade in and out but not its every-other-tick strobe, so it reads as one steady soft light.
Kept faint so shots, ACs and the HUD stay easy to read at 480 lines.

**Checked.** Headless Dark Warehouse fight, 40 frames with the row on and off: halos round fireballs and shots,
the AC behind its boost flames keeps its colour. Bolts and blades: headless test fights with WG-XFwPPk
(`--hand 17`, `ACR_HOLD="0,0,0,0,2"`) and a blade swing (`ACR_HOLD="0,0,0,0,0,6200"`, `ACR_DIST=400`).

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "GLOW" and "GLOW on laser bolts and blades".

## SHADOWS

**What the disc does.** The AC draw is followed by a shadow draw (`0x800629E0` -> `0x8005CB2C`, ACG1PLUS
renderer.md) that works from the pose's joints (`?`, not traced). ACR draws a soft round shadow (`fx.c`
`draw_shadows`); that stays the standard.

**How (AC SHAPE).**
- `main.c` `draw_ac`: the floor under the AC (`acr_gen1_stage_floor`, as the round one) and, within 2,500 of it,
  `demo_model_shadow_next(1, floor + 3, alpha)`: alpha 140, fading to nothing by 2,500 up.
- `demo_model.c` `demo_model_draw_pose`: right after the model, the same posed triangles with every point's
  height set to the floor's, black at that alpha, drawn with `ACR_MESH_SHADOW` (new in `acr_render.h`, both back
  ends): depth test LESS with depth writes, so overlapping faces darken a pixel once, and a decal-style polygon
  offset (-2, -16 depth steps) so it shows over the floor with a 16-bit depth buffer too. Straight down, as the
  disc's main stage light (set 0) falls.
- `fx.c` `fx_set_ac_shadows(1)` leaves out the round shadows under the ACs.
- An AC over an edge casts onto the floor height under its middle only (as the round one does).

**Checked.** Headless Green Silo, AC TEST: the outline lies on the floor (seen with a test-only sideways shift, as
the camera keeps the player's own feet below the screen's edge).

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "SHADOWS".

## CONTRAILS

**Not on the disc**: an addition (owner, 2026-12-07: "like the trails planes leave", only while the boosters
run, above a height and speed).

**When.** All of these at once, checked every frame for each AC:
- the stage has an open blue sky: our backdrop with a clearly blue zenith (`demo_stage_blue_sky`: blue at
  least 140, more than 40 above red and above green). Today: Garden Plaza, Ocean Platform, Snow Bunkers,
  Castle Towers, River Plains, Floating Islands, Abandoned Factory. Not night, space, dusk, overcast,
  under-water or indoor stages, nor Green Silo (the disc's own starfield);
- the AC is boosting and in the air;
- it is at least 400 units (about two thirds of an AC's height) above the floor it last stood on, so hops
  and short jumps leave nothing;
- it moves at least 40 units a tick (about 880 a second) in any direction; an air boost flies 50-60, so
  hovering in place or drifting leaves nothing.

**How.** `fx.c` `contrail` keeps, per AC and nozzle, a point every 40 units of flight for 1.4 s;
`draw_contrails` joins them with thin strips of the shot sheet's soft capsule (its straight middle), added
faintly (120 at most) so they whiten the sky: nothing at the nozzle, full a tenth of a second back (the line
forms behind the AC), 30 units wide widening to about 80, fading out by 1.4 s. A new boost starts a new line.
`main.c` passes `fx_set_contrails(row on && (blue-sky or desert stage))` each frame.

**Desert stages** (owner, 2026-12-08: "black and smokey instead of white"; `demo_stage_desert`: map 15 and
Sundown Desert, 81): `fx_set_desert` swaps the white lines for dark exhaust puffs (SH_PUFF, colour 14,13,12,
growing 60 to about 540 over 1.4-2 s, drifting up), one every 60 units along the path. Missile ribbons and rocket
smoke there are small black puffs too (`missile_trail`), whether or not this row is on.

**Checked.** Headless Ocean Platform: rise, then fly forward (`ACR_HOLD="1,0,0,1" ACR_HOLD_MOVE_AT=7000`), seen
from a still camera (`ACR_CAM_AT="2200,1800,-6500"`), row on and off; and from the AC's own chase camera, where
the line is mostly behind the AC (a faint band to its side when turning).

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "CONTRAILS".

## LANDING DUST and BOOST DUST

**Not on the disc**: additions (owner, 2026-12-07: landing dust, "the same for landing in water changing
material to water"; ground-boost dust, which they thought the game had). What the disc has, and stays as it
was with both rows off: two dust puffs when a boost lights on the ground (`fx.c` `boost_ignite`).

**Water.** The stage's own: "flag 1" collision floors (class bit 0 of the polygon's second corner word), the
surface the game keeps as the AC's water height (AC +0x2E, VS 0x80074B44, MoA 0x8007C964; ACG1PLUS
mapping/ambient-sound.md 3 and stages.md 5a). ACs pass through it (`ACR_GEN1_STAGE_AC_MASK`).
`acr_gen1_stage_water_probe` finds the highest one in the AC's columns; the AC is in water when it lies
between the AC's feet and the top of its 212-high body. In the Master of Arena import that is the sea round
Ocean Platform (39, about 60 deep where the ACs start), and also a 25-deep layer on Snow Bunkers (32), where
the disc's own footsteps splash too, so the splash there reads as snow. Effects only: the fight is untouched.

**LANDING DUST.** When an AC goes from the air to the ground (`fx.c` `ground_fx`): `hard` = the fall speed at
touchdown over the game's hard-landing speed (4,481), held to 0.3-1.6. Dry: 6 + 6 x hard soft puffs in a ring
at the feet, drifting out, 110-190 across, 0.7-1.1 s. Water: the same ring as white-blue spray at the surface,
10 + 10 x hard drops thrown up that fall back (the only effect parts with gravity), and a white burst.

**BOOST DUST.** While an AC boosts on the ground at 12+ units a tick, or slides to a stop after a two-legged
ground boost (`ACR_GEN1_GB_SLIDE`, 6+ units a tick): two puffs a tick (45 ms) behind the feet, spread across
and in height, left behind (spray and the odd drop in water). While sliding on dry ground, sparks off both
feet every 30 ms, thrown forward and up, falling.

**Puffs.** A soft round cloud made at load (`SH_PUFF`, `puff_texture`): the disc's smoke picture (fx-12) is a
tall band meant for columns and showed as hard squares when used for puffs.

**Checked.** Headless, still camera (`ACR_CAM_AT`): Green Silo jump and landing (`ACR_HOLD="0,0,0,1"
ACR_HOLD_FOR=3800`), ground boost and slide (`ACR_HOLD="1,0,0,1" ACR_HOLD_BOOST_AT=5000 ACR_HOLD_FOR=5600`,
new aid: the booster only from that many ms); Ocean Platform jump and splash. Not yet seen on a real screen.

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "LANDING DUST and BOOST DUST".

## DAMAGE SMOKE

**Not on the disc** (the disc's damaged ACs only burn when a burn weapon hits them; that stays as it was).
`fx.c` `damage_smoke`: below half its AP an AC puts out a soft puff (`SH_PUFF`) from its upper body, a little
behind, every 220 ms at half AP down to 60 ms near none; puffs rise and are left behind as it moves, so a
moving AC trails a line of smoke. Grey 100 at half AP to 50 near none, 150-240 across, 1.2-1.8 s. Below about
a fifth of the AP, a spark now and then. Stops when the AC is destroyed (its own fire and smoke take over).

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "DAMAGE SMOKE and WATER SPLASHES".

## WATER SPLASHES

**On the disc, drawn our way.** The disc splashes each footstep of an AC standing in water (effect 40 and
stage sound 65 at the foot, at water level: VS 0x80075D5C, MoA 0x8007DE50) and a shot that lands on water gets
sound 65 and a ring (ACG1PLUS mapping/ambient-sound.md 3). Effect 40's picture and the ring are not mapped, so
the splash is drawn like LANDING DUST's, smaller: drops thrown up that fall back, a few spray puffs and a white
burst. Water is found as in "LANDING DUST and BOOST DUST" above.

- Steps (`water_steps`): while the AC walks on the ground in water (not boosting: BOOST DUST has the spray
  then), one splash every 85 units walked, at the left and right foot in turn. The disc times them on the walk
  animation's step frames; counting distance is close and works for every leg type.
- Shots (`shot_water`): a shot that ends on the stage with water over that spot (up to 400 below the surface,
  so shots that pass through the water to the bed count) splashes at the surface, as well as its usual hit.
- No sound yet: stage sound 65 is in the stage banks, not in our sound set.

**Way back.** See docs/CHANGELOG.md, 2026-12-07 "DAMAGE SMOKE and WATER SPLASHES".

## HEAT HAZE

**Not on the disc**: an addition (owner, 2026-12-08: "heat distortion effects around the boosters and around the
barrels when firing energy weapons"). Earlier advice was against it because the desktop back end has no shaders;
this way needs none.

**Where.** `fx.c` `fx_haze` lists the spots each frame (at most `ACR_HAZE_MAX`, 24):
- each AC whose booster burns: a spot 55 units behind each nozzle, in the plume's way (back and a little down, as the
  flames go), 70 across-radius (a little larger for the first 0.12 s as it lights), and one fainter, wider spot
  (100, 45 %) 150 units further back where the nozzles' air meets. Heat rises over 0.15 s when the boost lights and
  falls over 0.5 s after it stops (`g_heat`).
- each energy shot fired by an AC (the weapon's `energy` flag; not missiles, not blade waves): a spot at the barrel,
  found by going back down the shot's path by all it has flown (a fast bolt can be steps out when first seen). It
  rides along with the AC that fired, rises 0.12 units a ms, grows from 40 to 75 and fades out over 0.45 s. A gun
  firing fast keeps one spot alive instead of piling them up (16 at most).

**How (both back ends, `src/render/acr_render_haze.inc`).** `acr_render_haze`, called by `main.c` right after
`fx_draw` and before the HUD when the row is on:
1. each spot is projected with the view's matrices; spots behind the eye, off screen or under 4 pixels are left out;
   a spot right at the camera is capped at 0.22 of the view's height across-radius.
2. the screen box round all the spots (plus a margin) is copied into one texture the view's size
   (`glCopyTexSubImage2D`; one copy a frame, never more than the box).
3. per spot a 6 x 6 grid is drawn back over it with that copy, its texture corners nudged by two slow crossing sine
   waves (the vertical one drifting up). Nudge: 6 % of the spot's size, at most 2.5 pixels at 480 lines (scaled with
   the view's height), times the spot's strength. Both the nudge and the grid's alpha go to nothing at its rim, so
   no edge shows. Depth tested at the spot's own depth (no writes): a wall in front of the AC hides it.
- GLES: a 4x window (ANTI-ALIASING on) can't be copied from on GLES 3, so the box is resolved into the texture with
  `glBlitFramebuffer` in the window's own colour format. If the driver turns that down once, the haze stays off on
  that device (never a wrong picture). With ANTI-ALIASING off or 3D RESOLUTION in use it is the plain copy.
- Looks only: nothing in the fight reads it, so online partners with different settings stay in step.

**Checked.** Headless (llvmpipe) AC TEST with WG-XFwPPk (`--hand 17`, `ACR_HOLD="1,0,0,1,2"`, `ACR_DIST=1500`):
with a test-only tint and a 5x bend the spots sit behind the nozzles and at the rifle's barrel, round and edgeless,
on desktop GL and on the GLES build (ANTI-ALIASING on and off). At the real strength the bend is a faint ripple.
15 s of boosting and firing at 640x480: 383 / 413 frames with the row off, 416 / 469 with it on (no cost beyond
noise). Not seen on a real screen or a tablet yet.

**Way back.** See docs/CHANGELOG.md, 2026-12-08 "HEAT HAZE".

## ATMOSPHERE and SKY LIFE (part of VISUALS, 2026-12-17)

**Why.** Owner, 2026-12-17: "give users more eye candy all around. things to look at, make looking at things feel
interesting." Our own, not from the discs. Both are on with VISUALS UPGRADED and off with ORIGINAL (no new row).

**ATMOSPHERE** (`src/platform/sdl3/atmos.c`): small things drifting through the air round the camera, by stage:
snow (Snow Bunkers 32, Snow Town 85), blowing sand (desert 15, Sundown Desert 81), bubbles (Seabed 29), dust motes
(the indoor halls 22, 26, 27, 75, 82, 84), embers (Red Dusk Town 28), leaves (Forest 33, River Plains 78), pollen
(Garden Plaza 25, Castle Towers 77), ice glints (Lunar Base 20, Space Ice Floes 21), spray (Ocean Platform 39,
Flooded City 76, Floating Islands 79), ash (Scaffold Yard 24, Night City 36). Other stages: none. At most 320
specks, one draw.

**SKY LIFE** (`src/platform/sdl3/skylife.c`): things going on in the sky itself, far away. They sit on the sky
(turn with the camera, never come nearer) and the stage is drawn over them, so walls and ACs hide them.
- Blue-sky stages (`demo_stage_blue_sky`): a flock of 5 to 9 birds crossing low in a V, 30 s in every 38, and a high
  aircraft drawing a white trail, 44 s in every 70.
- Night City (36): stars, shooting stars, the aircraft as red and green lights with a white flash.
- Sundown Desert (81): stars high up, shooting stars. Red Dusk Town (28): a few early stars, the aircraft.
- Lunar Base, Space Ice Floes (20, 21): more stars, shooting stars, a glinting satellite.
- A battle on the horizon, on 28, 81, 24, 36 and our missions' maps 15, 106, 136: three fronts with shell bursts
  lighting the haze and strings of red or yellow tracer climbing from it, each front waxing and waning.
- Seabed (29) and Flooded City (76): faint slanting shafts of light from above, swaying.
- Only stages with our own backdrop sky get any of it (plus Seabed's shafts).

**Readable on a 480-line CRT.** Sizes were set on 640x480 pictures: a bird is about 10 pixels across, a star 2 to
4, a tracer 5; nothing is the size or colour of a shot or a lock box, and it all lies behind the stage and the HUD.

**Looks only.** Each is worked out from a clock and the camera every frame, nothing kept, and the fight never reads
it: online partners and replays stay in step whatever is on. The clocks stand still while paused.

**Cost, measured** headless (software renderer, 640x480, 4x anti-aliasing, `--test --ai-vs-ai`, 14 s window from
12 s in, local frame counter), both on vs both off: Snow Bunkers 54.7 -> 56.7 ms a frame, Night City 53.2 -> 55.3,
Red Dusk Town 37.7 -> 37.2 (noise). So 0 to +2 ms where the whole screen is software-drawn.

**Checked.** Headless pictures of Snow Bunkers (snow), Garden Plaza (birds, pollen), Ocean Platform (aircraft and
trail, birds), Night City (stars, ash, aircraft lights), Red Dusk Town (embers, tracer, a burst), Lunar Base
(stars), Seabed (bubbles, shafts). Project Phantasma's stages (76 to 85) and the mission maps were not in the test
import: same code, not pictured. Not seen on a real screen yet.

**Test aids.** `ACR_ATMOS=<kind number>` forces a kind (0 none); `ACR_SKYLIFE=0` none; `ACR_SKYLIFE_T=<seconds>`
starts the sky clock there; `ACR_SKYLIFE_AHEAD=1` puts each crossing and one battle front in front of the camera;
`ACR_CAM_UP=<units>` tips the fight camera up at the sky.

**Way back.** See docs/CHANGELOG.md, 2026-12-17 "Map atmosphere and sky life".

## WARNING LIGHTS (part of VISUALS, 2026-12-17)

**Why.** Owner, 2026-12-17: "give users more eye candy all around." Our own, not from the discs; on with VISUALS
UPGRADED, off with ORIGINAL.

**What.** `src/platform/sdl3/beacons.c`: a red lamp on top of each tall structure of an open-air stage (towers,
pillars, roof corners, wall ends), swelling and fading once every two seconds, each on its own beat, with a soft
glow while lit. The tops are found from the stage's own drawn faces the first time it is seen: the highest point
of each 1,200-unit square that is 500 above the stage's ground and 180 clear of 7 of its 8 neighbours; the 14
tallest, none within 900 of another. Only stages with our backdrop sky (indoors the tops would be the ceiling).
A lamp is never drawn smaller than about 5 pixels at 480 lines, so far ones still read on a CRT. Hidden by
whatever stands in front (depth tested). Looks only: the fight never reads them.

**Cost.** At most 28 small faces in two draws; not measured apart (below the noise of the headless timing).

**Checked.** Headless picture of Snow Bunkers (lamps on the far pillars); the log (`ACR_BEACONS_LOG=1`) lists the
tops on Snow Bunkers (14), Night City (14, roof corners 2,500 up) and Red Dusk Town (3). Other stages not
pictured; Ocean Platform's posts got none in the view tried. Not seen on a real screen yet.

**Way back.** See docs/CHANGELOG.md, 2026-12-17 "Warning lights". `ACR_BEACONS=0` turns them off for a run.

## RAIN and STEAM VENTS (part of VISUALS, 2026-12-17)

**Why.** Owner, 2026-12-17: "give users more eye candy all around." Third part of the map ambience slice. Our own,
not from the discs; on with VISUALS UPGRADED, off with ORIGINAL (no new row).

**RAIN.** On Night City (36) and Flooded City (76), in place of the ash / spray that drifted there. The falling
streaks are one more kind in `atmos.c` (`ATMOS_RAIN`, 460 thin dashes in the box that travels with the camera).
`src/platform/sdl3/weather.c` adds where they land: up to 48 small rings spreading on the floor ahead of the
camera, each with a drop jumping back up, 0.4 s each. A splash lands on the highest floor under it (roofs too);
its floor height is looked up once and remembered while it lives (the floor search walks every polygon).

**STEAM VENTS.** A dark grate on the floor that breathes white steam for about 5 s in every 9, each vent on its
own beat. The spots are hand-picked per stage in `src/platform/sdl3/weather_vents.inc` (stage id, count, x and z
in engine world units; the height is the floor's own). So far only Green Silo (27): six on the outer ring floor.
Scaffold Yard, Dark Warehouse and Ocean Platform were tried and taken out again: the spots picked from the
collision map landed in a pit, on the sea or on open dirt. To add a stage, try spots with `ACR_VENTS_AT` first.

**Cost.** Rain 460 small faces in the atmosphere's one draw; splashes and vents at most 184 small faces in one
more draw. Not timed apart. Nothing is kept between frames but a 256-entry table of floor heights.

**Checked.** Headless 640x480 pictures: Night City in the rain (streaks, rings on the road), Green Silo with
grates and steam beside the AC. Flooded City is not in the test import: same code, not pictured (rings land on
the highest floor, which may be the bed under the water). Not seen on a real screen yet.

**Test aids.** `ACR_RAIN=1` / `0` rain on every stage / none; `ACR_VENTS=0` no vents; `ACR_VENTS_AT="x,z;x,z"`
vents there instead of the stage's own (up to 8); `ACR_VENTS_LOG=1` logs where each stands. Note the start places
in `stage.toml` have x the other way round from the engine world the vents use.

**Way back.** See docs/CHANGELOG.md, 2026-12-17 "Rain and steam vents".
