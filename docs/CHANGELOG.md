# Changelog

Changes big enough to need a way back. Newest first.

## 2026-12-24: Test aid for filming flicker with the camera moving

**Why.** Owner: z-fighting only shows in motion, so still shots can't confirm the stacked-decal fix (PR 524).

**Now.** (src/platform/sdl3/main.c, testing only, read only when ACR_CAM_AT is set)
- `ACR_CAM_LOOK="x,y,z"`: with ACR_CAM_AT, look at that point instead of at the player.
- `ACR_CAM_STEP="dx,dy,dz"`: move the eye and look point that far every frame drawn (the same path every run).
- Recipe: `ACR_STAGE=82 ACR_HOLD="0,0,0,0,0" ACR_CAM_AT="-2000,250,3000" ACR_CAM_LOOK="2000,0,-3000"
  ACR_CAM_STEP="2,0,1" ACR_SHOT_SEQ=12 --test`, then count pixels that flip and flip back over three frames.
  Abandoned Factory before/after PR 524: 0.27% of the screen -> 0.002% at that low angle, 0.19% -> 0.005% at the
  preview angle. GIF in project files flicker-fix/.

**Way back.** Revert the merge (nothing outside testing uses it).

## 2026-12-24: Flickering floor textures on imported maps (stacked decals)

**Why.** A player asked about flickering textures in the EX ARENA stage preview (Project Phantasma's Abandoned
Factory, stage 82); the owner: imported maps do that, fix all of them. Cause: disc floors are often several
decals deep in one plane (Abandoned Factory: a base floor, 938-unit tiles, then 312/626-unit road and plate tiles on
those, up to five faces over one spot). The PS1 just drew them in order. We had only two depth levels (base and
"overlay", pulled one step toward the eye), so every decal above the first sat at the same depth as the others and
the GPU picked a different winner pixel by pixel as the camera moved. Abandoned Factory had about 8,900 such
face pairs; afterwards 0 (checked with a script that repeats the rule over the stage's visual.obj). Others
checked the same way, old -> new: 27 Green Silo 56 -> 0, 22 Pillar Hall 39 -> 0, 75 Dark Cavern 168 -> 0,
85 Snow Town 111 -> 0, AC1 maps 110 26 -> 0 and 136 0 -> 0, our map 175 741 -> 0.

**Now.** (src/platform/sdl3/demo_stage.c `find_overlays` / `build_faces`, src/render/acr_render.h,
acr_render_gl.c, acr_render_gles.c, demo_stage.h)
- Each face lying on others in its plane gets a layer: one above the highest face it lies on, bigger faces first
  (the old "smaller one is on top" rule, now chained). Layers 1-6 (`ACR_MESH_LAYER_MAX`; our kitbash map 175 has a spot six faces deep); deeper ones share 6.
- Two faces also count as stacked when they overlap without the smaller one's middle inside the bigger one
  (the old rule missed partly overlapping tiles).
- A batch per texture and layer, each sized to its faces (was 2 per texture, each sized to the whole stage).
  Gen 1 batch limit 32 -> 64. Log line: "lying on another face: N (layers up to L)".
- Renderer: `ACR_MESH_LAYER(n)` flag bits pull a mesh n polygon-offset steps toward the eye (`ACR_MESH_OVERLAY`
  alone = layer 1, so AC emblems are unchanged). AC SHAPE shadows moved to just over the top layer (-7, -32; was
  -2, -16) so they still show on the deepest floor.
- Applies to every stage loaded through demo_stage (MoA, PP, AC1 maps, our own kitbash maps, stage previews).
- Headless: Abandoned Factory before/after shots in project files flicker-fix/. Not seen on a real screen.

**Way back.** Revert the merge. Or, to keep the batch sizing but go back to one overlay level, change
`mark[t] = (uint8_t)SDL_min(layer, ACR_MESH_LAYER_MAX)` in `find_overlays` to `SDL_min(layer, 1)`.

## 2026-12-24: Hub status board shows your weapons; hub radar and waveform removed

**Why.** Owner: the hub's waveform drew past the bottom of the CRT and turned to noise outside it, so remove it and the
radar too; and change the monitor on the right with the random graphs to cycle through the player's weapons and show
their specs.

**Now.** (src/platform/sdl3/garage.c, hangar3d.c/.h, main.c, garage.h; VISUALS = UPGRADED only, as before)
- `flair_radar` and `flair_wave` (PR 489) are gone from the hub CRT. The other menu flair (icon glow, underline, the
  ASSEMBLY part scanner) stays.
- The status board (PR 486) moved from behind the AC at (2.3, 1.7, 2.7) H to a monitor on an arm off the right
  tower's front leg (`board_geo`), in front of the tower so nothing covers it and it is whole on a 4:3 screen. Its
  breathing bars, blinking header and sweep line are gone: the screen is blank and lit.
- `hangar3d_board()` gives the screen's corners; `draw_hangar_ac` projects them and passes the rectangle to
  `garage_hub_board()`. The hub (`hub_board_draw`) writes over it: slot (R ARM, L ARM, R BACK, L BACK, BACK for a
  two-slot unit, ARMS for weapon arms), n/N, the name typed in, then ATTACK, AMMO, RANGE, RELOAD, EN/SHOT (if not 0),
  LOCKS (if over 1), WEIGHT and TYPE as room allows, counting up. 4.5 s per weapon, with a thin bar for the time left.
  Parts with no ATTACK (back radars) are skipped; no weapons shows NO WEAPONS FITTED.
- Text 8 units and up on the 480-line HUD grid. Checked headless at 640x480 and 854x480. Not owner-played.

**Way back.** Revert the merge. To keep the old board but not the readout, put back the old `BOARD_*` block in
hangar3d.c and drop the `hub_board_draw` call in `xmb_draw`.

## 2026-12-19: Missions C67-C71 (new batch on our existing maps)

**Why.** Owner's "what's next" item 5: more content. Five new missions of our own, each a different job.

**Now.** (data/missions/acr/c67-c71*.toml; tests/test_gen1_mspec.c count 64 -> 69)
- C67 Crossing Ambush (Rail Depot 177): crossing the main line springs a hidden ambush; kill its two heavy MTs.
- C68 Ace Ladder (snowfield 58): three rival ACs one at a time (waves), rush / flank / sniper.
- C69 Bastion Breach (Twin Bastions 174): push north with an allied AC, destroy three siege MTs.
- C70 Hangar Dash (Chrome Air Base 171): a race, 2:30 clock: kill the key-holding heavy MT, reach the pod.
- C71 Island Convoy (Battery Isles 178): defend two trucks through three waves ending in an AC pair.
- Headless: each loads and flies to DONE with the units-down test aids. Not owner-played.

**Way back.** Delete the five c67-c71 .toml files and the C67-C71 test lines (count back to 64), or revert the merge.

## 2026-12-19: Relay hardening (audit findings 7 and 8)

**Why.** Audit: one PC could fill leaderboards by inventing player ids, the owner-only build list skipped the
wrong-key limiter, lobby addresses were whatever the caller sent, and list requests scanned up to 2,000 rows every time.

**Now.** (relay/worker.js; deployed by the Relay deploy workflow on merge, nothing for the owner to do)
- Results and challenge runs: one home can post as at most 4 different player ids a day (`PLAYERS_PER_HOME_DAY`);
  ids it already used keep working. Extra ids get 429 "too many players from this home today".
- `GET /v1/builds` (owner key) now goes through the same 20-wrong-keys-an-hour limiter as `/v1/admin/...`.
- Lobby create/join: the public IP is taken from the connection; the caller's port is kept. Left as sent when the
  connection is IPv6 or private (local tests). LAN addresses unchanged.
- Community Arena, mission hub and news lists are cached for 60 s (`LIST_CACHE_MS`); any POST/DELETE clears it.
- Arena entries shown in the Community list count as used, so the year-unused clean-up no longer deletes them.
- Game clients need no change.

**Way back.** Revert this merge commit (`git revert -m 1 <merge>`); the deploy workflow puts the old relay back.
For only one part: set `PLAYERS_PER_HOME_DAY` high, `LIST_CACHE_MS = 0`, or make `connAddr` return `addr`.

## 2026-12-17: Stable and test builds: players only get builds that were promoted

**Why.** Audit finding: every push to main went straight to every player through SYSTEM > SETTINGS > UPDATES. A bad
merge reached everyone before anyone had tried it.

**Now.** (docs/UPDATES.md, "Stable and test builds")
- Every push to main still publishes the test builds (`desktop-latest`, `android-latest`), exactly as before.
- The UPDATES page reads new stable releases (`desktop-stable`, `android-stable`) by default. A new row,
  UPDATE CHANNEL: STABLE / TEST, switches a device to the test builds; the choice is kept in
  `<pref>/update-channel.txt`. **To keep testing from main, set it to TEST once on each device.**
- New workflow **Promote to stable** (Actions tab, Run workflow; `.github/workflows/promote.yml`): copies the test
  builds to the stable releases. Give it the build number you tested and it refuses to copy any other build.
- Builds older than this one keep reading the test releases until they update once.

**Way back.** Revert this change, then run Promote to stable once more so players on stable receive the reverted
build (it reads the old releases again). The `*-stable` releases and tags can then be deleted by hand.
## 2026-12-17: One build per pull request commit, not two

**Why.** Audit finding: a pull request from a branch of this repository built every commit twice (once for the
push to the branch, once for the pull request), so the queue was twice as long as it needed to be.

**Now.** `.github/workflows/build.yml`: the push build is the one kept. It still runs for every branch, the Gen 2
branches included, with the same jobs and artifacts, and its result shows on the pull request (same commit). The
pull request's own run still appears in the Actions list but its jobs are skipped (grey) and use no build time.
Pull requests from forks build as before. Main, tags and the players' updates are untouched.
One difference: a pull request is now checked as the branch stands, not as it would be after merging with main.

**Way back.** `git revert -m 1 bf2616b` (PR 516), or delete the three `if:` lines marked `same-repo pull request` in `build.yml`.

## 2026-12-17: [Gen2] AC2's radar blips and lock-on sight for an AC2 AC you fly

**Why.** After AC2's HUD (#447) the radar dots and the sight were still ACR's own. Both are now read from the game.

**Now.** Behind `ACR_GEN2` only, for GEN 2 PILOT (docs/research/gen2-hud.md "Radar blips", "The sight"):
- The radar shows AC2's blips: small triangles, red level with you, bluer above and yellower below, placed by
  your radar's own range, and redrawn only on each sweep of your radar (the head's scanning interval, e.g. 80
  frames for EHD-NIGHTEYE), standing still between. A head without a radar shows no blips, as in AC2; a back
  radar unit's longer range counts (`acr_gen2_radar`).
- The sight is AC2's octagon (tan of the box, corners cut 25 in 1,000), amber, red once locked; the lock-on
  markers are AC2's own pictures from the disc (brackets and arcs by weapon kind, LOCK, the distance in AC2 units,
  the numbered missile lock boxes); the missile cursor is AC2's red cross; the aiming guide's dashes are AC2's red.
- acr-import writes the markers' three 64 x 64 textures (`gen2/ac2/hud/sight-a..c.png`; RE-IMPORT DISC for AC2).
  Without them the Gen 1 sight stays.
- `tools/gen2/hud_sight.py`: prints the marker tables from SLUS_200.14.

**Way back.** Revert this change (`blips`, the sight functions in `battle_hud_gen2.c`, `g2s` in main.c, the
sight sheets in `k_hud_tex`, `acr_gen2_radar`).

## 2026-12-17: [Gen2] AC2's own battle HUD for an AC2 AC you fly, and the shield arm's guard pose

**Why.** The Gen 2 pilot's HUD (B1) was a first guess. AC2's real HUD is now read from the game: its layout from
SLUS_200.14's own draw code (run in an emulator) and its pictures from the disc.

**Now.** Behind `ACR_GEN2` only:
- acr-import writes AC2's six HUD textures (file 10) to `gen2/ac2/hud/hud-a..f.png` (RE-IMPORT DISC for AC2).
- Flying an AC2 AC in GEN 2 TEST (GEN 2 PILOT) shows AC2's HUD as the game draws it (`battle_hud_gen2.c`,
  docs/research/gen2-hud.md): AP top left with the enemy's AP, the energy bar down the left with its red zone, the
  speed dial and km/h bottom left with OVER BOOST, the radar top right with EXTENSION / LEAVING AREA / LOCKED, the
  weapon list (slot name, picture, ammo), the temperature bar bottom right, the altitude tapes either side of the
  sight, MISSION TIME for the round clock, and the messages (HIT, DAMAGE, CHARGING, ARMOR LOW, DANGER HEAT, SYSTEM
  ERROR). Zio heads get AC2's rounded design, other makers the angular one. HUD COLOR maps onto AC2's colours
  (orange the standard). Imports without the pictures keep the first-guess gauges.
- A raised shield now moves the left arm into AC2's guard pose (motion 61, blended in and out over a second), on
  the AI's ACs and yours. acr-import now writes motion 61 for every motion set (the non-biped sets keep it in the
  bipeds' layout and it was skipped). The old note that the shield plays "motion 19" was a misreading: that is
  its sound.
- `tools/gen2/hud_emu.py`: the HUD emulator.

**Way back.** Revert this change (`battle_hud_gen2.c`, the `gen2` HUD fields, `export_hud`, the motion 61 read,
`gen2_ac_shield`).

## 2026-12-17: [Gen2] AC2's own missile bodies on Gen 2 ACs

**Why.** Gen 2 project, owner 2026-12-16/17 ("do as much meaningful work as possible"), follow-up to AC2's weapon
effects: Gen 2 ACs' missiles still flew as Master of Arena's missile.

**Now.** A missile fired by a Gen 2 AC is drawn as AC2's own missile from its weapon's shot record (the small dart
for most launchers, the large body for the big one), pointed along its heading. The exhaust, smoke trail and blast
stay Gen 1's (AC2's are not traced yet; docs/research/gen2-effects.md). Needs RE-IMPORT DISC for AC2 (the effects
import). Gen 1 ACs and Gen 1 builds are unchanged.

**Way back.** Revert the PR (the `g2m` lines in fx.c).
## 2026-12-17: [Gen2] AC2 mission maps' own unit models (MTs, Strung's AC) exported

**Why.** Owner, 2026-12-16: much more Gen 2 progress; AC2's story missions still draw MoA's MT as a stand-in.

**Now.** `acr_ac2_stage_export` (`tools/acr_import/acr_stages_ac2.c`) finds a mission map's own unit models (4+
meshes, after or unplaced among the stage's objects) and writes them as `unit-K.obj` / `.mtl` beside `visual.obj`,
with their textures. Map 125 gives Strung's AC and its two MTs, 137 and 108 one MT each. Arena stages are unchanged
(no such models). The game does not use them yet. Notes: docs/research/gen2-stages.md.
## 2026-12-17: [Gen 2] Armored Core 2's own fight sounds and computer voice

**Why.** Owner approved the Gen 2 task list, 2026-12-17 (item 10: AC2's sound effects and voice lines from the disc).

**Now.** acr-import exports AC2's battle sound bank, its sound-code table, each weapon's shot sound and the English
computer voice (gen2/ac2/sfx, gen2/ac2/voice). In `ACR_GEN2` builds AC2 ACs play AC2's sounds (booster, overboost,
blade, landings, footsteps, shield, shots, missile loops, destruction, the AC2 FCS's lock beeps) and, when you fly
one, its computer speaks the start and end lines and the temperature warning. Gen 1 ACs and Gen 1 builds are
unchanged. docs/research/gen2-sound.md.

**Way back.** Revert the PR (acr_sfx_ac2.{h,c}, the Gen 2 section of sfx.c, the `gen2` fields of `sfx_listen`).
Without a re-import the files are missing and AC2 ACs simply keep Gen 1's sounds.

## 2026-12-17: [Gen2] AC2's own stage names

**Why.** Gen 2 project, owner 2026-12-16/17 ("do as much meaningful work as possible"), follow-up to the AC2 arena
screens and split screen VERSUS: AC2's stages were listed as AC2 ARENA 1-8, AC2 VS MAP 1-6 and AC2 VS ARENA 1-8.

**Now.** Every AC2 arena and VS stage carries AC2's own name from the game's battlefield list (ORBITAL RING, EMERAUDE
CARIER, ABYSS, BATTLE DOME, ETAL BASE, SLUICE GATE, ABANDONED HIGHWAY, CAVE; OLD DOME OF MURAKUMO, MALEA BASE, LAVA
ZONE, ARDEN RIVER, ZIO MATRIX'S MARS HQ, FALNA CRATERS), in the stage pickers at once and in stage.toml after the next
import. Which file is which comes from the game's map table and the stages' own textures
(src/gen2/acr_gen2_stage_names.h). Gen 1 builds are unchanged.

**Way back.** Revert the PR (the header and its lines in stage_list.c and acr_stages_ac2.c).
## 2026-12-17: [Gen2] Gen 2 garage: AC2's own new game, the AC in 3D, EXTENSION TP looked into

**Why.** Three open points of the Gen 2 garage (Phase B step B2): a new Gen 2 garage started with ACR's test AC,
0 credits and every part free; the garage had no picture of the AC; arms' EXTENSION TP was not decoded. Owner
approved the work, 2026-12-17. Gen 2 builds only (ACR_GEN2).

**Now.**
- `acr_gen2_garage_new`: AC2's new game, read from its code (docs/research/gen2-garage.md "A new game"): 5,000 C
  and only the starting AC's twelve parts (`acr_gen2_garage_ac_start`: ZHD-GE/OHR, ECM-XR00, EAN-S0, ZLN-XX0/TP,
  EBT-GE, DOX-105, GPS-VA, RPS-MER/SA, ZWG-RF/37, ELS-2772, EWM-S602 right back, ZRS-554/BW left back). The EVERY
  PART test switch starts off. Existing gen2-garage.toml saves are read as they are.
- GEN 2 GARAGE draws the AC turning beside the pages on 16:9 screens, with the highlighted part tried on (ASSEMBLY
  list, SHOP), built on its own thread into gen2/garage-preview-0/-1 (`gen2_garage_draw_back`,
  `gen2_garage_draw_ac`). `acr_ac2_assemble` calls are now one at a time (a lock). `gen2_ac.c` keeps textures by
  their PNG's bytes so rebuilt ACs reuse them.
- EXTENSION TP: AC2's code never checks it when fitting, so every extension still fits every arm (doc only).

**Way back.** Revert this change. For the old new-garage values alone: in `acr_gen2_garage_new` use
`acr_gen2_garage_ac_default`, credits 0 and `all_parts = 1`. To hide the preview: make `preview_rect` return 0.
## 2026-12-17: [Gen2] AC2 story missions, part 3: AC2's own MTs, walking

**Why.** Gen 2 project: the first story missions (part 2) fought Master of Arena MTs as stand-ins.

**Now.** acr-import writes each mission map's own unit models (one per placement type, read from the map) as
units `A<map>_<type>`, with their skeleton and AC2's own motions where the map has them, and the game draws them in
place of the stand-in: Raven Test's MTs and leader MT, Eliminate Informer's MTs, Defend the Bridge's walkers. They
stand in AC2's stand pose and play AC2's own forward walk while they move; their movement and shots are still the
stand-in's. MT Suppression and the informer's car keep the stand-in (their models were not found). Needs RE-IMPORT
DISC for AC2. Gen 1 builds are unchanged. Notes: docs/research/gen2-missions.md "The units' own models".

**Way back.** Revert the PR (`acr_ac2_stage_units`, `demo_units_*_look`, the `g_g2_look` lines in main.c).

## 2026-12-17: [Gen2] AC2 story missions, part 2: enemies, radio and goals for the first four missions

**Why.** Gen 2 project, owner 2026-12-16/17: "do as much meaningful work as possible", queue item 1: make AC2's first
story missions (Raven Test, MT Suppression, Eliminate Informer, Defend the Bridge) playable.

**Now.** Flying one of those four from MISSION > AC2 MISSIONS puts you alone on the map (no GEN 2 TEST opponent)
against the mission's own enemies, at AC2's own places and with AC2's own AP, and plays the mission's own rules read
from its script (src/gen2/acr_gen2_mrules.c): Raven Test's six MTs, then the leader once they are down; MT
Suppression's ten MTs three times over (Blocks A, B, C at the script's own places; 30 down wins); Eliminate
Informer: the LCC employee's car down wins; Defend the Bridge: all ten MTs down wins. The map's radio lines show at
the script's moments, and success pays the mission's reward into the Gen 2 garage. The enemies' bodies are Master of Arena's MT and heavy MT (map 16, as ACR's own missions borrow
them) until AC2's MT models and behaviour code are decoded; the other 33 missions still fly the map as before. Needs
RE-IMPORT DISC for AC2 (part 1's import) and the Master of Arena import (map 16). Gen 1 builds are unchanged.

**Way back.** Revert the PR (`acr_gen2_mrules.{h,c}`, its test, and the `gen2_mission_*` lines in main.c).

## 2026-12-17: [Gen2] AC2's own weapon effects on Gen 2 ACs

**Why.** Gen 2 project task 9 (owner approved, 2026-12-17): Gen 2 ACs fired with Master of Arena's looks.

**Now.** acr-import reads AC2's effect pictures (disc file 1), effect models (file 2) and effect table (file 10)
into `gen2/ac2/fx/`. With ACR_GEN2, a Gen 2 AC's guns, energy rifles and bazookas show AC2's own muzzle
flashes, tracers / bolts / rocket bodies, and hits (explosions, energy rings, sparks). Missiles, boost flames,
blades and a destroyed AC keep Gen 1's looks for now. docs/research/gen2-effects.md.

**Way back.** Without an AC2 re-import (no `gen2/ac2/fx/fx.txt`) or without ACR_GEN2 nothing changes. To take
it out: revert the PR (`fx_gen2.{h,c}`, the `g2` lines in fx.c, `acr_fx_ac2.{h,c}` and `export_fx` in
acr_models_ac2.c).

## 2026-12-17: [Gen2] AC2 back units on their own sides, and AC2's own motion choice and blends

**Why.** Gen 2 project (behind `ACR_GEN2`). Two checks the owner approved 2026-12-17: whether arena Ravens'
right back unit was drawn on the wrong side, and whether the player AC's AC2 animations (blends, which motion a
state plays, the idle loop) match the disc. The owner had said the animations felt wrong.

**Now.**
- Back units: AC2 loads the right unit (record slot 10, "...rn" codes) from back set 1 (B 600 + k + 1) and the left
  (slot 11, "...ln") from set 2 (B 680 + k + 1), SLUS_200.14 0x1B1D78 / 0x1B1E64, on the core's mount markers 2 (-x)
  and 0 (+x) (0x13E3D8, 0x13A200). acr-import had them the other way round, so each unit sat inboard toward the
  spine with the other side's model. Now each hangs outboard of its mount. Applies to every Gen 2 AC (test AC,
  opponents, arena Ravens, the Gen 2 garage AC; the garage AC is built again once). Needs RE-IMPORT DISC.
- The drawn model follows AC2's state frame handlers (`gen2_ac.c` `gen2_ac_follow`): the turn pose was mirrored
  (AC2 plays 33 while turn left is held, 34 otherwise); the air state picks the jump's rise (36), the fall (37), a
  directional air motion (39-46) or an air turn (69 / 70) as 0x13C0D0 does (`acr_gen2_ac` now keeps this frame's
  held direction, turn and booster, and the rise flag, unit +0xD00); four-legged, caterpillar and hover ACs glide
  in their loop motions (180-frame blend) instead of playing two-legged walk starts.
- Blend lengths from the disc: the per-legs-group table at 0x3C8C48 (debug names walk_core ... airdamage):
  ground boost 90-300 frames by legs, its slide 74-150, landing 15, hard landing 11, jump rise 40, air 180, walk
  start 8 then 15, idle loop 30 (was 120). Walk and landing give the core's twist, the pelvis and the centre their
  own lengths, as AC2 writes them into those nodes. A new walk direction keeps the loop's phase.
- Overboost motions loop, as AC2 plays them.

**Way back.** Revert this change and re-import. For the back units alone: swap `GEN2_BACK_L_F` back to the
right-hand entry in `acr_models_ac2.c` `k_test`. For the motions alone: restore `motion_of_state` /
`blend_of_state` in `gen2_ac.c` from before this change.
## 2026-12-17: [Gen2] Tester's guide: Another Age import step

**Why.** Another Age's new parts merged (Gen 2 project); testers need the extra import step.

**Now.** docs/GEN2-TESTING.md step 2 adds the optional Another Age RE-IMPORT DISC. Docs only.

**Way back.** Revert the PR.

## 2026-12-17: Audit fixes: damaged files and packets, crash-safe saves, relay player id, build queue

**Why.** Owner, 2026-12-17: "run an audit on our game with the goal to make things better". The game was built with
the address and undefined-behaviour sanitizers, every reader of outside data was fed damaged input, the tests and the
importer were run under the sanitizers, our missions were flown headless, and the updater, relay and saves were read
through. Each item below is separate; the report (project thread "Audit the game to make it better") ranks what is
left.

**Now.**
- **Mission files** (`acr_gen1_custom.c`; shared missions come from other players):
  - a `-` with no number after it in a list (`lock = [-]`, a trigger, an `ac_unit` line) no longer hangs the game;
  - `targets`, `break_sections` and `keep_sections` given more than once no longer write past their lists;
  - the text of the spec a mission becomes is built with `app()`, which stops at the buffer's end (each piece used to
    be added with "size minus length", which goes wrong after the first piece that doesn't fit);
  - a time trigger's seconds are kept to 0 s to 10 h.
- **Mission specs** (`acr_gen1_mspec.c`): a key the file lacks no longer reads the token before the list (every
  normal test run did this without noticing), and a file whose objects or lists are cut short is refused
  (`well_formed`).
- **Netplay packets** (`acr_rollback.c`, `acr_lockstep.c`, `acr_hostrun.c`): step differences taken from a packet go
  through `adv_clamp` (acr_rollback.h) before they are scaled. Only the pacing averages use them; fights play the same.
- **Briefing codes** (`acr_brief.c`): a negative time is refused. **AI pilot stats** (`acr_gen1_trainer.c`): presses a
  minute can't overflow on a damaged record.
- **Saves** (`pref_path.c` `acr_save_file`): the save, the Arena and Rogue Arena progress, settings, controls, the
  tips record and a downloaded mission are written to `<file>.new` and then swapped in, so a crash, a kill by Android
  or a dead battery mid-write can't leave a cut-off or empty file. The save's text buffer went from 64 KB to 128 KB,
  and the game logs it if the Arena record ever doesn't fit (it used to be left out silently).
- **Relay** (`relay/worker.js`): `GET /v1/builds/<code>` no longer sends the uploader's `player` line. That id is what
  lets a game replace the player's shared build and Community Arena entry and vote as them, and share codes are
  handed to strangers. Lobby names and joiners' pilot names go through the word filter. `relay/test.mjs` checks both.
- **Tests.** `tests/test_damaged_input.c` (ctest `damaged_input`, Linux): the damaged-input run, the same every time.
  New CI job `checked`: the tests with the sanitizers, no game window (quick). It isn't needed by the release job.
- **Build queue** (`.github/workflows/build.yml` `concurrency`): a newer push to a branch or pull request stops that
  branch's older build. On main and tags a running build always finishes; of the builds waiting behind it only the
  newest is kept. (167 builds were waiting and a result took 45 minutes or more.)

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). For one part alone, undo that bullet's files.
Saves written by this build load in older builds (same file, same format); a leftover `<file>.new` can be deleted.
For the build queue alone, delete the `concurrency:` block. For the relay alone, revert `relay/worker.js` and
`relay/test.mjs` (the Relay deploy workflow puts it live again).

## 2026-12-17: [Gen2] AC2 ARENA screens in Armored Core 2's look

**Why.** Owner approved the Gen 2 task list, 2026-12-17 (item 11: AC2's arena presentation, matching AC2's layout
and text from the disc).

**Now.** In ACR_GEN2 builds the AC2 ARENA's ranking board, Raven profile, challenge window and result screen are
drawn as Armored Core 2 lays them out (read from SLUS_200.14: docs/research/gen2-arena-screens.md): teal boxes and
titled windows at AC2's places and colours, opening from their centre, the board's rows one after another, an
orange focus; AC NAME / PILOT NAME windows, the pilot's words in pages beside the emblem, BATTLEFIELD and MESSAGE
"Challenge opponent?", "Credits acquired." in the ARENA REPORT. ACR's button hints stay under them; the VS screen
is unchanged. acr-import now keeps the words' layout (leading spaces, a bare line break), so the profile wants
RE-IMPORT DISC for AC2. Other ladders are untouched (`arena_ac2_screens.inc`, called from `arena_draw`).

**Way back.** Delete the `if (ACR_GEN2 && A.v.arena == ACR_GEN1_ARENA_AC2)` block at the top of `arena_draw`: the
AC2 ARENA goes back to ACR's screens. The importer change only adds spaces and line breaks to `about`.

## 2026-12-17: Mission replays: fights with enemy units save and replay exactly

**Why.** Coordinator's autonomous-work brief for the owner (2026-12-17, "run 5 threads"): build on saved replays
(PR 479) so our own missions can be saved and replayed exactly, still with no disc data in the file.

**Now.** See docs/REPLAYS.md, "Mission replays".
- `replay_save()` (main.c) no longer refuses a fight with mission units. Such a file is version 2
  (`RF_VERSION` 2; a fight without units is still written as version 1): the head adds `units_map`, `units`,
  `units_check`, `mission`, `variant` (`replay_file.{h,c}`).
- WATCH on a version 2 file sets the mission up from this PC's import and mission files: `missions_replay_use` /
  `missions_replay_done` (missions.c), `demo_units_join` into a scratch battle `g_rl_units`, `g_replay_units` (draws
  the units, fog and dust while watching), `replay_link` gives the units, enemy-AC records and spec this PC's pointers.
- `fr_sanitize` (fight_replay.c) keeps a mission pointer as 1 / 0 ("was set") instead of zeroing it, and a file's
  change between steps is applied to the battle without pointers. The units as set up go into the template
  (`rf_template_units`, captured at `SETUP_FIGHTERS` as `g_replay_unit0`), so their figures aren't in the file.
- Still refused: a mission with units borrowed from another map (P4 Alternate layout), Gen 2, online.
- `tests/test_fight_replay.c` covers the mission pointers.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Version 2 files then show as OLD in
DATA > REPLAYS and aren't played; version 1 files are unaffected. Saves don't change.

## 2026-12-17: [Gen2] AC2 story missions, part 1: the list, briefings and mission maps

**Why.** Gen 2 project, owner approved 2026-12-17: start Armored Core 2's story mode (the map loader, the enemy
data, the mission scripts, the briefings), then make the first missions playable.

**Now.** acr-import reads AC2's mission list (37 missions), every briefing, the 43 mission maps (as stages), each
map's radio lines and its unit placements with the enemies' AP and weapons (docs/research/gen2-missions.md, with
the mission script language decoded there). Gen 2 builds: MISSION > AC2 MISSIONS lists the missions, shows AC2's
own briefing page by page, and on its last page flies the mission's map as GEN 2 TEST does (your Gen 2 pilot,
GEN 2 TEST's opponent standing where the first enemy stands). Needs RE-IMPORT DISC for AC2. Enemies, radio and the
missions' goals come next. Gen 1 builds are unchanged (the row and the screen are behind ACR_GEN2; the importer's
new files are only read by Gen 2 builds).

**Way back.** Revert the PR (`acr_missions_ac2.{h,c}`, `acr_gen2_missions.{h,c}`, `gen2_missions.{h,c}`, the
AC2 MISSIONS row in garage.c and its lines in main.c). Imports keep the extra folders, which nothing else reads.

## 2026-12-17: Title screen showed PILOT CAREER (two screens with one number)

**Why.** Found in the headless smoke run of main after the evening's merges. The title screen (PR 442) and PILOT
CAREER (PR 452) were written apart and both took screen number 35 in `src/platform/sdl3/main.c`. Each PR built and
passed on its own; together, once the intro movie ended (or with TITLE ONLY), the game drew the PILOT CAREER page
in place of the title, and opening PILOT CAREER from the hub ran the title screen's code too.

**Now.** `MODE_TITLE` is 37 (PILOT CAREER keeps 35, REPLAYS 36). A compile-time check beside `MODE_REPLAYS` stops
the build if these numbers collide again. Nothing is saved under these numbers, so saves and settings are untouched.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). That brings the fault back; there is no reason to
unless the check itself breaks a build, in which case delete only the `_Static_assert` lines.
## 2026-12-17: [Gen2] Player feel pass: overboost timing, weapon switching, view tilt (Phase B step B6)

**Why.** Phase B step B6 (owner approved the queued task list, 2026-12-17): compare flying your own AC2 AC with AC2's
code. Three controls followed Gen 1's or a guess instead of AC2's.

**Now.** Only for AC2 bodies (`ACR_GEN2` builds; Gen 1 ACs unchanged):
- Overboost: the core opens first (10 frames), then 90 frames of charge; a second press while charging does nothing;
  after one ends the button does nothing for 60 frames while the core closes; a hard landing no longer calls a
  charge off.
- Weapon switching: at once, mid-reload too; each weapon keeps its own reload while put away (also Gen 2
  opponents).
- View tilt (LOOK UP / DOWN) for your AC2 AC: AC2's speed-up and slow-down, 67.5 degree limit, both buttons level it.
Checklist and code addresses: docs/research/gen2-feel-pass.md "Phase B".

**Way back.** Revert the PR (`overboost_switch` in acr_gen2_move.c, the `f->gen2` switch block in
acr_gen1_battle.c, `acr_gen2_link_look` and its call in main.c). No save or import change.

## 2026-12-17: Rain and steam vents (part of VISUALS)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". Third part of the map ambience slice.

**Old behaviour.** Night City had drifting ash and Flooded City sea spray; Green Silo's floor was bare.

**Now.** See docs/GRAPHICS.md "RAIN and STEAM VENTS". With VISUALS on UPGRADED: rain with splash rings on the
floor on Night City and Flooded City (in place of the ash / spray), and six steam vents on Green Silo's outer
ring. Looks only.

**Files.** `src/platform/sdl3/weather.{h,c}`, `weather_vents.inc` (the vent spots), `atmos.{h,c}` (`ATMOS_RAIN`
and the two stages' switch), one `weather_draw` line in `main.c`, `CMakeLists.txt`.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`), or set VISUALS to ORIGINAL. Rain only: remove
the `weather_rain` line in `atmos_kind` (`atmos.c`) and the two stage ids in `weather_rain` (`weather.c`); ash and
spray come back. Vents only: empty `weather_vents.inc`. `ACR_RAIN=0` and `ACR_VENTS=0` turn them off for a run.
No file changes.

## 2026-12-17: [Gen2] Sync with main: AC2 ACs get boost flames, HEAT HAZE and analog turning

**Why.** Gen 2 roadmap item 18 (owner approved, 2026-12-17): check what main merged since 2026-12-03 against the
Gen 2 code. Two shared features didn't reach AC2 ACs (`ACR_GEN2` builds only; review in
docs/research/gen2-main-sync.md):
- HEAT HAZE (#373) and the boost flames need the effects rig (`fx.c` `g_rig_ok`), which only the Gen 1 model
  draw set. An AC2 AC (your GEN 2 PILOT AC, the Gen 2 opponent, AC2 arena Ravens) returned before it, so it
  boosted with no flame glow and no shimmer, and its blade beam went on a stand-in spot.
- Mouse aim (#360) and Dual Analog's right stick send how far to turn (`stick_rx`), but the Gen 2 link kept only
  the direction: any mouse movement turned an AC2 AC at full speed.

**Now.**
- `gen2_ac.c` tags each primitive by its part (acr-import's node names `booster_`, `core_`, `arms_`) and, while
  drawing, boxes the booster, the core and the left arm; `gen2_ac_rig` gives one or two nozzles at the
  booster's back (the core's back without a booster) and the left arm's shoulder and hand. `main.c`
  `gen2_fx_rig` hands that to `fx_set_rig` after each AC2 draw. Flame / beam colours stay the default
  orange / blue (AC2's own not read yet).
- `acr_gen2_input.turn_amount` (`acr_gen2_link_input` from `stick_rx`, not SP-MODERN): 1-126 caps the AC2 turn
  speed at (amount / 127)^1.5 of the legs' own, Gen 1's Dual Analog curve. D-pad, keys and a full push are
  127 = AC2's buttons, unchanged. Test: tests/test_gen2_link.c.

**Way back.** Revert this change. For the turning alone: drop the `turn_amount` lines in `acr_gen2_link_input`.
For the effects alone: remove the two `gen2_fx_rig` calls in `main.c`.

## 2026-12-17: Unit tactics for our mission AI (cover, flanking, falling back, focus fire, calls for help)

**Why.** Owner's autonomous improvement night (2026-12-17): make our own mission AI smarter (enemy MTs, turrets and
`ac_unit` squads should use cover, flank, retreat when hurt, focus fire and call for help) with the difficulty kept
fair.

**Now.** New part "Unit tactics" in `src/gen1/acr_gen1_battle.c`, only in our mission files with `ai = "ours"`
(the default): units under 30% AP fall back once for about 6 s (never past 8,000 from their target, so none leave
the area box); a unit that is hit calls its side's units within 7,000 onto its attacker for about 8 s; hurt enemies
count up to 40% nearer when units pick a target; one walker, glider or vehicle in three keeps circling (flanks);
walkers, heavies, gliders and AC units (BALANCED / SNIPER / COVER / RESERVE) step behind the map's walls while
reloading and step back out when ready, and step toward a line of sight when they have none. No damage, AP, reach or
fire-rate numbers changed. New fields on `acr_gen1_unit` (`o_role` .. `o_ap_seen`) and `acr_gen1_battle.tactics`
(counters), `mspec.ours_classic`, `custom.classic_ai`. Testing aids `ACR_AI_CLASSIC=1`, `ACR_UNITS_HURT_EVERY` /
`ACR_UNITS_HURT_PCT`; the mission watch's "player AP" line counts the tactics. docs/missions/CUSTOM.md.

**Measured** (headless, all 63 mission files C1-C66, 65-80 s each, the player standing still, every enemy losing 8%
AP every 3 s; old AI = `ACR_AI_CLASSIC=1`): 367 fall-backs, 2,405 calls for help (1,544 team-mates changed target),
208 ducks into cover and 244 steps back out, against 0 before. The AP the player lost in the first 1,000 ticks,
summed over the 63 missions: 112,783 old, 107,354 new (-5%; single missions from -34% to +43%, part of it the dice),
so it is no harder on a player who stands still: units that hide and fall back shoot a little less. Cover only
shows on maps with walls near the fight (C5, C7, C30, C35, C38, C40, C47, C50, C58, C60); on open maps units fall
back and call for help only. Win check (every enemy destroyed in turn): 59 of 63 reach DONE; C20, C36, C45 and C46
need the player to move, as before. Boss ACs (C52-C54) keep their own patterns and only call for help. Not played
by a person yet.

**Way back.** One mission: `ai = "classic"` in its file. All of them: make `tactics_on()` in `acr_gen1_battle.c`
return 0 (everything else then sits unused), or revert the PR. Saves and mission files are untouched; old builds
reject `ai = "classic"`, so only use it after this change.

## 2026-12-17: Victory camera (PR 503) removed: the end camera (PR 501) is the only one
## 2026-12-17: Big-match arena 183 Frost Crown, cover on Crossfire Quay's apron

**Why.** Follow-up to the big-match arenas the same day: the Quay's starts were a long walk from any cover, and
a third arena of another style (hills as high ground) from another disc set.

**Now.** `data/maps/acr/k183-frost-crown.toml` (PP 63's hill five times on open snow, ring starts 25,500); the
Quay's recipe is v2 (eight pairs of small sheds on the apron; players' copies rebuild on the next start).
`stage_list_versus` 24 -> 25, `NET_MENU_STAGES` 25, `stage_list_own_arena` 181-183. Doc: docs/maps/BIG-ARENAS.md.

**Way back.** Quay: delete the `# cover on the apron` lines and raise `version` to 3. Frost Crown: take 183 out of
`stage_list_versus` (count back to 24) and delete its recipe. Or revert the merge commit (`git revert -m 1 <merge>`).
## 2026-12-17: Victory camera (a won fight swings round to the front of your AC)

**Why.** Two threads built a round-end camera at the same time. PR 501's end camera (`end_cam.h`: the last kill in
slow motion, then the winner from the front, the loser's view lifting away) merged first; PR 503's swing ran on top
of it and turned its shots further. The coordinator asked to keep 501's.

**Now.** PR 503's camera block is gone from `src/platform/sdl3/main.c`. Kept from PR 503: the Arena result window's
flair waits for the RETURNING card (`arena.c`).

**Way back.** Nothing to bring back; revert this merge only to compare (`git revert -m 1 <merge>`).
## 2026-12-17: Screen motion (messages being received, news ticker, career, challenges, arena lists)

**Why.** Owner, 2026-12-17: "give users more eye candy all around ... make looking at things feel interesting".
The information screens' share (the mail lists already had theirs, "Mail motion" below).

**Now.** A shared helper, `src/platform/sdl3/ui_motion.{h,c}` (clock per screen, typed text, sweep, picture scan,
signal bars, corner marks, count-up), used by:
- **MAIL** (`mail.c`): an opened thread or mail is "received": the heading is spelled out with a RECEIVING / LINK mark
  and signal bars at the top right, the page arrives line after line (900 letters a second, a full page in about a
  second), build and sponsor pictures scan in, NEW blinks. Rows with unread mail show small signal bars.
- **RAVEN NEWS ticker** (`raven_news.c`): every 5 to 9 seconds the feed glitches for 150 ms (a small jump, a ghost,
  two streaks of static); an item's tag is lit as it enters; the label's edge flashes as an item reaches it; a glint
  runs along the band's lower edge.
- **PILOT CAREER** (`career.c`): the title is spelled out and underlined, the record's numbers count up row by row,
  the sortie log and titles print line by line, title progress bars fill.
- **CHALLENGES** (`challenges.c`): the two cards open one after the other, the bonus counts up, a ticking mark and a
  draining bar by the clock, corner marks on the chosen card, the leaderboard comes in place by place.
- **Arena ranking lists** (`arena.c` `draw_ladder`): rows slide in one after another, corner marks on your own row, a
  mark runs under the chosen open challenge. When your rank has changed since the list was last up (same session),
  your row travels from the old place, the number runs to the new rank and an arrow shows how far (2.6 s).
- Drawn only: nothing saved, no key, layout or timing change. Every effect ends in about a second and leaves the
  screen as before.

**Way back.** GRAPHICS > VISUALS = ORIGINAL or `ACR_NO_FLAIR=1` draws none of it. Or revert the merge commit
(`git revert -m 1 <merge>`).
## 2026-12-17: Big-match arenas (maps 181 Atoll Twelve, 182 Crossfire Quay)

**Why.** Owner, 2026-12-17: "new and interesting arenas with increased player counts in mind".

**Now.** Two arenas of our own, built at import time from AC1 map tiles (recipes `data/maps/acr/k181-*.toml`,
`k182-*.toml`), sized for 8 to 16 ACs, their starts a ring clear of cover for teams and free-for-all. They are in
the versus stage pickers (`stage_list_versus` 22 -> 24, `NET_MENU_STAGES` 24), not in the ranked Arena list. A fight
on them starts no mission (`stage_list_own_arena`). Online: both players need this version (the stage list grew).
Doc: docs/maps/BIG-ARENAS.md.

**Way back.** Remove 181, 182 from `stage_list_versus` (counts back to 22), or revert the merge commit
(`git revert -m 1 <merge>`). Built `stages/181`, `stages/182` folders stay in imports, unused.
## 2026-12-17: Warning lights on tall structures (part of VISUALS)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". Second part of the map ambience slice.

**Now.** See docs/GRAPHICS.md "WARNING LIGHTS". With VISUALS on UPGRADED, open-air stages carry slow red blinking
lamps on their tall tops (up to 14, found from the stage's own faces). Looks only.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`), set VISUALS to ORIGINAL, or remove the
`beacons_draw` call in `src/platform/sdl3/main.c`. `ACR_BEACONS=0` turns them off for a run. No file changes.
## 2026-12-17: More fight effects (embers, sparks, shock ring, burning wrecks)

**Why.** Owner, 2026-12-17: "give users more eye candy all around. things to look at, make looking at things feel
interesting. we have solid base and gameplay already". The fight-effects share of that ask.

**Old behaviour.** A fireball was the disc's pictures only; a round landing gave one flash; a destroyed AC blew up
in a chain of blasts, burned for about 3 s and then stood there; a destroyed mission unit was two fireballs.

**Now.** With GRAPHICS > VISUALS on UPGRADED (the standard): embers out of every fireball; sparks (and grit off
walls) where rounds land; a wisp of gun smoke; an AC's end throws shock rings over the floor, its plating and dust,
then the wreck burns for 16 s and smoulders for the rest of the round; destroyed mission units throw wreckage and
dark smoke. VISUALS ORIGINAL shows none of it. Looks only: fights, replays and online play are unchanged. Details
and measured cost: docs/GRAPHICS.md, "MORE FIGHT EFFECTS". Left out on purpose: shell casings and scorch marks
(owner skipped both, 2026-12-07).

**Files.** `src/platform/sdl3/fx.{h,c}` (the "MORE EFFECTS" block and its five call sites), `main.c` (one
`fx_set_more` line beside the other looks; test aids `ACR_KILL_AT`, `ACR_CAM_OFF`), `docs/GRAPHICS.md`.

**Way back.**
- **A player:** SYSTEM > SETTINGS > GRAPHICS > VISUALS: ORIGINAL (turns every upgraded look off, as before).
- **Only these effects off, the other looks kept:** in `main.c` change the `fx_set_more(...)` line to
  `fx_set_more(0);` (or run with `ACR_NO_MORE_FX=1`).
- **Revert:** revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves or settings depends on it.
## 2026-12-17: Arena result flair (YOU WIN stamps, the prize counts up)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". The Arena result window's share.

**Now.** `draw_result` in `src/platform/sdl3/arena.c`: YOU WIN / YOU LOSE stamps down from a bigger size, a line
runs out under it with a short flash, a win glints, the new rank rolls up from the old one and PRIZE MONEY / SEASON
PURSE count up (about a second). Shown numbers only: what is paid and booked is unchanged. END / RETRY / NEXT work
at once.

**Way back.** `ACR_NO_FLAIR=1` draws the window still, as before. Or revert the merge commit
## 2026-12-17: Calder City story, arc 2: The Winter Line (chapters 11-20)

**Why.** Coordinator, during the owner's 2026-12-16 "run 5 threads constantly until 1930" autonomous run: a second
arc of 8-10 chapters on the newer missions (our maps' C55-C62 and the boss ACs), with briefings, chapter mail and
an ending. Original story, no factions.

**Now.** See docs/CAMPAIGN.md "Arc 2".
- Ten more chapters after the first ten, in the same folder (C55, C56, C57, C63, C58, C52, C59, C61, C65, C66):
  the war moves to the freight line, both corps hire aces, and the parts all come from ASHGATE's founder.
- Chapter 11 opens when chapter 10 is won. Arc 1's ending stays as it was and now also brings a mail, "Winter
  work". Arc 2 has its own ending pages, a 150,000 C bonus and an epilogue mail.
- The chapter list scrolls and names the arc under the cursor. The MISSION column moved 3 characters left.
- `acr_gen1_story.c`: an arcs table (`acr_gen1_story_arcs`); `acr_gen1_story_ending_due`. No mission files changed.
- Saves: `story_done` now counts arcs finished (0-2); an older save's 0 / 1 means the same. Read bits 29 and 30 of
  `story_read` are the new mails.
- Six of the chapters are on our maps 177-180, which need an Armored Core or Project Phantasma import: without it
  they show `NEEDS DISC` and X skips them.

**Way back.** Revert this change's merge commit (`git revert -m 1 <merge>`) to go back to ten chapters. A save that
went past chapter 10 then reads as all ten cleared (the count is capped) and `story_done = 2` as finished; nothing
else depends on it. To keep the code and drop the arc: delete chapters 11-20 and the second row of
`acr_gen1_story_arcs`, set `ACR_GEN1_STORY_ARCS` to 1, and put the test's counts back.

## 2026-12-17: Mail motion (rows come in one after another)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". The mail screens' share.

**Now.** `mail_draw` in `src/platform/sdl3/mail.c` (`mo_in`, `g_mo_t`): opening MAIL, a folder, a thread or a mail,
the rows slide in from the right and fade up one after another (45 ms apart), the rule under a mail's heading
draws itself, a mail's or thread's lines fade in line by line, and unread stars breathe. All done in about half a
second; input is never held.

**Way back.** `ACR_NO_FLAIR=1` draws the mail still, as before. Or revert the merge commit
(`git revert -m 1 <merge>`).
## 2026-12-17: Map atmosphere and sky life (part of VISUALS)

**Why.** Owner, 2026-12-17: "give users more eye candy all around. things to look at". The map ambience slice.

**Now.** See docs/GRAPHICS.md "ATMOSPHERE and SKY LIFE". With GRAPHICS > VISUALS on UPGRADED (the standard):
- Drifting specks by stage: snow, sand, bubbles, dust motes, embers, leaves, pollen, ice glints, spray, ash.
- In the sky, far off: birds in a V and a high aircraft with its trail under blue skies; stars, shooting stars and
  a satellite at night and in space; a battle on the horizon (bursts and tracer) on the war-torn stages; light
  shafts under water.
- Looks only (the fight never reads them); 0 to +2 ms a frame on the software renderer at 640x480.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`), or set VISUALS to ORIGINAL. To drop one half
only: remove the `atmos_draw` or the `skylife_draw` call in `src/platform/sdl3/main.c`; `ACR_ATMOS=0` and
`ACR_SKYLIFE=0` turn each off for a run. No save or settings file changes.
## 2026-12-17: End camera (the last kill in slow motion, then a victory or defeat shot)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". The camera's share of the end-of-fight moment.

**Now.** `src/platform/sdl3/end_cam.{h,c}` (the shots) and three hooks in `main.c` (`g_endcam_t0`, `g_endcam_ko`):
- Arena / versus / Rogue Arena / AC TEST, once the round is decided. The winner's view: if an AC went down, the camera
  cuts to it from the winner's side and swings round it for 1.9 s (`ECAM_KILL_MS`) while the fight runs at 3/10 speed
  for the first 1.5 s (`ECAM_SLOW_MS`); then the winner from the front and low, turning slowly and pushing in. The
  loser's view (and a draw): the camera lifts up and away from its own AC. Split screen: each view its own.
- Missions: the same victory / defeat shot as the fade to black starts (no kill shot: the ending is short).
- The band behind WIN / LOSE clears (150 to 45 alpha, `battle_hud_end_banner_shade`) so the ACs show through.
- Only the picture, so online fights get the shots too; the slow motion is left out online, in big matches, the
  rankings' runs and the title's films (fewer steps of the same fight, nothing else). Replays and photo mode keep
  their own cameras. The camera is kept out of walls and floors as the title's films are.
- Testing aid: `ACR_AP_PCT2=1` starts the opponent at 1% AP (with `--test --ai-vs-ai`: a quick knock-out).
- Not seen yet: online, split screen, the 13 stages one by one (checked headless at 640x480 on the first arena:
  kill + victory, defeat, a mission's ending).

**Way back.** GRAPHICS > VISUALS = ORIGINAL or `ACR_NO_ENDCAM=1`: the fight camera and full-speed ending as before.
Or revert the merge commit (`git revert -m 1 <merge>`).
## 2026-12-17: End banner (MISSION ACCOMPLISHED / FAILED, and a band behind WIN / LOSE)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". The end-of-fight moment's share.

**Now.** `battle_hud_end_banner` (`src/platform/sdl3/battle_hud.{h,c}`), called from the round-over HUD in `main.c`:
- A mission flown alone or split screen (not a big match, which keeps its own words): as the fade to black
  starts, a dark band opens across the view, a line shoots in along its top and bottom, a flash, and
  MISSION ACCOMPLISHED (blue) or MISSION FAILED (red) closes in from wide-spaced letters. It fades with the screen.
- Arena / versus / Rogue: the same band, lines and flash behind the disc's WIN / LOSE / DRAW word.
- Drawn only; the fight, its timing, replays and online play are untouched.

**Way back.** `ACR_NO_FLAIR=1` draws none of it. Or revert the merge commit (`git revert -m 1 <merge>`).
## 2026-12-17: Menu flair (hub terminal radar and signal trace, garage part scanner)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". Second part of the hub/garage/menus slice.

**Now.** With VISUALS = UPGRADED, in `garage.c` (`flair_radar`, `flair_wave`, `flair_scan`): the hub terminal shows
a small radar with a turning sweep and fading blips (bottom left) and a running signal trace (bottom right); the
chosen column's icon glow breathes; the chosen item gets an underline that draws itself and a glint that runs along
it. GARAGE > ASSEMBLY and SHOP: the part window has breathing corner brackets, a ruler and a scan line running down
the part. Thin lines only, clear of every text; nothing is saved and no key or layout changes.

**Way back.** VISUALS = ORIGINAL draws none of it. Or revert the merge commit (`git revert -m 1 <merge>`).
## 2026-12-17: Briefing flair (pages type themselves out, pictures scan in)

**Why.** Owner, 2026-12-17: "give users more eye candy all around". The briefing screens' share.

**Now.** Mission briefings (every folder), in `draw_brief` / `markup_line` of `src/platform/sdl3/missions.c`:
- A bright line runs down the pane as a page opens. Page 1's Sender / Requester / Reward fade in one after another
  and the reward counts up.
- Text pages type themselves out (150 letters a second) with a block cursor that blinks for a moment at the end.
  A still goes to the next page at once; nothing waits for the typing.
- A page's picture scans in from the top, then gets target corners that breathe and a faint scan line now and then.
  (Seen headless: the typing, sweep and page 1. The picture part was not on the pages captured.)

**Way back.** `ACR_NO_FLAIR=1` draws the briefing still, as before. Or revert the merge commit
## 2026-12-17: Hangar life (the hub's room has more going on)

**Why.** Owner, 2026-12-17: "give users more eye candy all around. things to look at". This is the hub slice.

**Now.** With VISUALS = UPGRADED (the standard) the hangar behind the main menu gains, in `hangar3d.c`
(`life_solid`, `life_fx`): a roof crane carrying a crate, a crew (one pacing the right walkway, one at the left
rail, one walking a new catwalk on the left wall), a status board with moving bars on the right, green chase lamps
running up the gantry towers, amber beacons on the bay door, dust twinkling in the roof light, one wall lamp that
stutters, and a slow side-to-side drift of the camera. All of it is drawn from the clock; nothing is saved.

**Way back.** VISUALS = ORIGINAL shows the room as it was (`hangar3d_life(0)`). Or revert the merge commit
(`git revert -m 1 <merge>`).
## 2026-12-17: Results flair (the grade stamp lands, numbers count up)

**Why.** Owner, 2026-12-17: "give users more eye candy all around ... make looking at things feel interesting".
This is the results screens' share (other changes cover fights, the hub and maps). No CRT filters.

**Now.**
- MISSION GRADE: each row's points count up while a bar fills under it (gold when the part is full); the bonus pay
  and the score count up; the letter stamps down with a frame, a flash, two rings running out, a short jolt of the
  pane and the menu OK sound; S (six) and A (three) keep glinting; NEW BEST! blinks. The show now waits for the
  RETURNING card to clear instead of running under it. A: SHOW ALL still jumps to the end.
- INCOME AND EXPENSE REPORT: each number counts up to its value as its row comes in (the disc shows it at once).
- All in `src/platform/sdl3/missions.c` (`draw_grade`, `draw_report`, `flair_ease`). Nothing saved, no pay changed.

**Way back.** `ACR_NO_FLAIR=1` in the environment draws both screens still, as before. Or revert the merge commit
(`git revert -m 1 <merge>`).
## 2026-12-17: QUICK MATCH online, with an AI filling in when nobody comes

**Why.** Owner, 2026-12-16/17: autonomous improvement work ("run 5 threads constantly"). Finding someone online
took hosting, waiting and picking; an empty lobby list meant no game at all.

**Now.** (docs/NETPLAY.md#quick-match) NETWORK > LOBBIES > QUICK MATCH: VERSUS / CO-OP. Joins a waiting quick
lobby of the same kind, else hosts one (relay lobby mode 4 / 5, no relay change) and waits 30 s; two players
pressing at once meet (the larger lobby id joins the smaller). Found: the direct online match, no hubs. Nobody:
an offline fight against an AI ghost pilot (a Community Arena player's AI, else an arena AC) or, for co-op, with an
AI wingman against 2 AI ACs; all labelled "(AI)", booked nowhere, never recorded for AI pilot training. Also: the
NETWORK screen's message no longer vanishes at once after a fight (the time away counted as screen time).

**Way back.** As in docs/NETPLAY.md's "Way back" under Quick match: drop `quick_match.c`, the rows / `NM_QUICK`,
`arena_quick_ghost` and the `quick` lines in `main.c`. Or revert the merge commit.
## 2026-12-17: Spectating in big online matches (knocked-out players watch the rest)

**Why.** Owner's autonomous night, 2026-12-17: knocked-out players in big online matches should be able to watch the
fight with the replay cameras, cycling between pilots, with the match kept in step.

**Now.** See docs/SPECTATING.md. In a big match, 2.5 s after your AC goes down (round still on), the view becomes
`SPECTATING <PILOT> AP <n> <CAMERA>`: d-pad left / right (Z / C) the pilot (only ACs still up, a teammate first),
X the camera (CHASE / ORBIT / TV / FREE), Back (H) hides the words. It closes when the round ends. Camera only:
`fight_cam.{h,c}` (`fcam_spectate_*`, `C.spec`) and one block in `main.c`; nothing in the battle, `acr_hostrun` or
`net_party` changed. Not done: watch-only lobby seats (needs a new `net_party` version), the 2-player hub link.

**Way back.** `ACR_NO_SPECTATE=1` gives the old view from your wreck. Or revert the merge commit
(`git revert -m 1 <merge>`).

## 2026-12-17: Saved replays: keep a fight as a file, DATA > REPLAYS, share replay files

**Why.** Coordinator's autonomous-work brief for the owner (2026-12-17, "run 5 threads"): build on the fight
replays (PR 458) so replays can be saved to files, browsed in the hub and given to other players, with no disc
data inside.

**Now.** See docs/REPLAYS.md, "Saved replays and sharing them".
- Replay viewer: START (F5) saves the watched fight as `<save folder>/replays/ACR-<date>-<time>-<title>.acrreplay`.
  `replay_save()` in main.c; file format in `src/platform/sdl3/replay_file.{h,c}`; the step stream is
  `fr_export` / `fr_import` in `fight_replay.c` (bases against a template made from the parts, pointers left out,
  checks of the battle without its pointers).
- Hub: DATA > REPLAYS (new last row, `M_REPLAYS` / `GC_REPLAYS` / `MODE_REPLAYS` 36, `replay_list.{h,c}`): the list,
  WATCH, EXPORT A COPY (Documents/Armored-CoreR Replays), DELETE (A twice). A `.acrreplay` dropped on the window
  while the list is up joins it.
- WATCH sets the fight up from the file (each AC's parts and paint, the stage and map side) as a SPAR-like menu
  fight (`g_rogue_fight` 5, `g_replay_watching`, back to `MODE_REPLAYS`), loads the steps and opens the viewer at
  once; B leaves to the list. Nothing is booked.
- Not saved: fights with mission units (missions, MT rounds), Gen 2 fights, online fights (not recorded).
- The in-memory check every 30 steps now hashes the battle with its pointers zeroed (`fr_sanitize`), the same on
  every PC.
- New testing aids: ACR_REPLAY_SAVE=1 (with ACR_REPLAY_AT), ACR_REPLAY_DIR, ACR_REPLAY_WATCH=file
  (+ ACR_REPLAY_WATCH_AT), ACR_REPLAY_LEAVE=1.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Saves don't change; the `replays/` folder and
any exported `.acrreplay` files can be deleted by hand.

## 2026-12-17: Fight replays and photo mode

**Why.** Owner, 2026-12-17 ("skip 9, do the rest" of the coordinator's ten ideas): idea 2, save a fight, watch it
from free cameras and take CRT-style screenshots.

**Now.** See docs/REPLAYS.md, "Watching a fight again and photo mode".
- Every offline fight is recorded in memory while it runs (`fight_replay.c`: 10 s bases, every AC's controls, the
  game's own changes between steps). Hooked around `acr_gen1_battle_step` in main.c's step loop; `fr_reset` at the
  end of SETUP_FIGHTERS. Skipped for the rankings (`g_rank`) and the title film (`g_rogue_fight == 6`).
- After a round: Y / Tab opens the replay (CHASE, ORBIT, TV, FREE cameras, speeds, seeking). The live battle is
  kept aside (`g_live_keep`) and put back on B. The result's own timers (menu fights' `rogue_over_at`, split VS
  quit) wait while it is up. The HUD, height marker and result words are hidden; AI pilot training doesn't see the
  replay's battle.
- Pause menu: RESUME / PHOTO MODE / QUIT (was two rows). Photo mode saves PNGs to `<save folder>/photos/`.
- REC light now on while a fight is recorded (Arena and VS; never missions, as before).
- New testing aids: ACR_ROUND_MS, ACR_REPLAY_AT / _SEEK / _CAM / _PAUSE, ACR_PHOTO_AT / _STYLE / _DIR.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves depends on it (photos are plain
files).
## 2026-12-17: Arena seasons (monthly prizes, titles and emblems; ACR ARENA ladders start again each month)

**Why.** Owner, 2026-12-17: keep improvement work going and merge it. Coordinator's pick: monthly seasons for the
Community Arena, ACR ARENA and ACR DEEP LEAGUE, with end-of-season prizes and announcements. No factions.

**Now.** Each calendar month (UTC) is a season. The three arenas' lists show the days left and your tier; Y opens a
SEASON page. Best rank / wins (ACR ARENA, DEEP LEAGUE) and distinct builds beaten (Community Arena) earn a tier
(CONTENDER .. CHAMPION / LEGEND) that pays 10,000-800,000 C at the month's end, with a title from CLASS C / BRONZE up
and a drawn season emblem (GARAGE > EMBLEM > WON) from CLASS B / SILVER up; TOP RAVEN for your AC at #1-3 of the
community rankings. A RAVEN NET mail with NEW MAIL lists it all. Then ACR ARENA and DEEP LEAGUE start again with you at
the bottom (DEFEATED marks, won emblems, all-time best and record kept); the first win of a season over an AC paid
before pays a 25 % season purse. Story ladders (MoA, PP, Ex, AC2) are untouched. Season titles can be worn from
MISSION > PILOT CAREER > TITLES, and RAVEN NEWS shows the season's days left (second PR, same day). docs/SEASONS.md.
Also fixed there: PILOT CAREER and the title screen shared screen number 35 in main.c, so the career page dropped
presses and started the attract demo when left alone; the title screen is 37 now.

**Way back.** `ACR_NO_SEASONS=1` stops the closes and ladder restarts. To take it out, revert the PR
(`acr_gen1_season.{h,c}`, the `season` member of `acr_gen1_arena`, the hooks in arena.c, emblem.c, garage.c, main.c, career.c and raven_news.c; keep `MODE_TITLE 37`).
Saves stay readable both ways: older builds ignore the `season_*` lines in arena.toml; a worn `z:` emblem shows none.

## 2026-12-17: AI wingmen in split screen co-op, and the host's favourites in big matches

**Why.** Owner's 2026-12-17 autonomous-work night; coordinator: let local split screen co-op missions and arena
fill empty seats with labelled AI wingmen, and let the host hire their own picks in big-match missions.

**Now.** See docs/WINGMEN.md "Split screen co-op" and "The host's picks online".
- Split screen: the SORTIE TOGETHER / GO SOLO box has a third row, AI WINGMEN < 0 / 1 / 2 > (starts at 2). Arena
  fights and missions flown together get that many ACR ARENA / DEEP LEAGUE Ravens on your side, named "PILOT (AI)".
  An Arena fight adds a copy of the opponent per wingman. No fee, no record, never recorded for AI pilot training.
- Teammate names in a fight stay inside the view and off each other; the other player reads PLAYER 1 / PLAYER 2.
- Big matches: the host's favourite Ravens (X on HIRE A WINGMAN) take the empty co-op seats first. `net_party`
  version 6 -> 7 (older copies are refused, as mixed builds already are).

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Without a revert: set the row to 0 (old two-player
co-op), unmark favourites (seed picks as before). In code: `SPLIT_COOP_WINGS_LOAD` with `n_` 0, and don't fill
`ps.wing` in main.c.
## 2026-12-17: AI wingmen fill empty co-op seats online (co-op missions and co-op Arena)

**Why.** Owner's 2026-12-17 autonomous-work night; the other half of the wingmen idea (PR 466): named AI Ravens fill
empty slots in co-op.

**Now.** See docs/WINGMEN.md "Co-op seats".
- NETWORK > HOST > BIG MATCH, MODE a co-op mission or CO-OP ARENA: PLAYERS is now the seats. Seats no player took
  when the host starts are flown by ACR ARENA / DEEP LEAGUE Ravens (own build, paint, emblem, sliders, Human PLUS) on
  the players' side, named "PILOT (AI)" over their ACs and in the team intro. The lobby says "(2 AI WINGMEN)".
  Every PC picks the same Ravens from the match's seed.
- Co-op Arena: one copy of the foe per seat (players and wingmen), not per player.
- Wingmen fight the mission's units and keep up with the nearest player when nothing is within 7,000
  (`acr_gen1_match_rules.follow_mask`, `acr_gen1_match_follow`: integer maths, inside the host-run match).
- Versus big matches and versus missions are unchanged. Nothing is booked (no fees, no records) online.
- No net_party version change: the seat count already travelled. All PCs must run this build (the build check
  already refuses mixed builds).

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). To keep the code but have no wingmen, set
`nw_` to 0 in main.c's big match start (search "AI wingmen (2026-12-17"). Hosts can already avoid them by setting
PLAYERS to the number of players coming.

## 2026-12-17: Hireable AI wingmen (YES / WINGMAN / NO) and ACR ARENA pilots read right

**Why.** Owner, 2026-12-17 ("queue up a lot of improvements ... I want to be surprised"), idea 1 of the
coordinator's list: named AI Ravens with their own emblems and records fill empty mission slots, and you can hire
your favourites again.

**Now.** See docs/WINGMEN.md.
- Our own mission files, flown alone: ACCEPT THIS MISSION? reads YES / WINGMAN / NO. WINGMAN opens HIRE A WINGMAN:
  any ACR ARENA or DEEP LEAGUE Raven (98) flies its own AC beside you on our AI, for a fee taken off the report as
  the Special deduction row. Favourites (X), the last one hired first, a record with you (sorties, won, kills, shot
  down) and a loyalty discount, kept in `wingmen.txt` in the save folder.
- The wingman fights units too (`acr_gen1_fighter.sees_units`, read by `acr_gen1_ai_look`; only the wingman has it),
  comes back to you when nothing is near, has radio lines and a WING line on the HUD.
- Fix: the ACR ARENA roster's `ai =` line was read through `SDL_clamp(SDL_strtol(...))` (the argument is evaluated
  more than once): every ACR ARENA / DEEP LEAGUE pilot had shifted sliders and skill 0, Human PLUS 0. Now as written,
  so those ladders are harder.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). `wingmen.txt` can be deleted. YES still flies
alone, so key scripts are unchanged; `ACR_NO_WINGMEN=1` hides the WINGMAN choice.
## 2026-12-17: Calder City story (MISSIONS > CALDER CITY STORY)

**Why.** Owner, 2026-12-17 ("skip 9, do the rest" on the coordinator's idea list): idea 7, a light story campaign
that chains our missions in order with briefings, mail and an ending. ACR's own story, set in Calder City; no
factions and no part unlocks.

**Now.** See docs/CAMPAIGN.md.
- Ten chapters on our own mission files (C3, C1, C7, C26, C2, C5, C28, C34, C4, C35), all on Master of Arena maps.
  Text and order: `src/gen1/acr_gen1_story.c`. Each briefing gets the story's pages in front of the mission's own.
- New last folder in MISSIONS (older key scripts keep their rows): the cleared chapters and the open one, later ones
  as `???`. A chapter can't be flown (its disc missing): X skips it.
- A mail after each chapter, in a new last MAIL folder ARMORED CORE [R]; the prologue mail is there from the start.
- After the last chapter's report: four ending pages, then a one-time 100,000 C bonus and an epilogue mail.
- Saves: `story_cleared`, `story_done`, `story_read` in `[missions]` (older saves read as a fresh story).

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Saves made since keep three `story_*` lines,
which older builds ignore.
## 2026-12-17: Accessibility: colour vision, text style, aim assist, menu buttons

**Why.** Owner picked the coordinator's pitch #8 on 2026-12-17: colour-blind HUD options, text size, aim assist
strength and button remapping in every menu.

**Now.** See docs/ACCESSIBILITY.md.
- SYSTEM > SETTINGS > ACCESSIBILITY: COLOR VISION (STANDARD / RED-GREEN / BLUE-YELLOW, every HUD and menu
  colour through `acr_vision_map`), TEXT (STANDARD / BOLD / LARGE, same layout), AIM ASSIST (OFF / LOW / MEDIUM /
  HIGH). All off as standard; `settings.toml` keys `color_vision`, `text_style`, `aim_assist`.
- Aim assist is never on online, in split-screen versus, for modern controls or while AI pilot training records.
  It writes part-way right-stick pushes before the input is recorded or sent (`acr_gen1_battle_aim_info`).
- CONTROLS > MENUS tab: OK, BACK, tabs, INFO, EXTRA mapped on pad and keyboard (`controls.toml` `menu_pad_*`,
  `menu_key_*`). Enter = OK and Esc = BACK always; main.c's `key_action` / `button_action` read the table.
- Tests: `test_access` (new), `test_gen1_battle` (assist through the sim).

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves depends on it; older builds
ignore the new settings lines. Per-part notes in docs/ACCESSIBILITY.md.
## 2026-12-17: Daily and weekly challenges (MISSION > CHALLENGES)

**Why.** Coordinator's list on the owner's 2026-12-16 "queue up a lot of improvements ... merge it all" (owner: "skip
9, do the rest"): idea 5, a set mission with a twist each day and an online leaderboard for it.

**Now.** See docs/CHALLENGES.md.
- Hub: MISSION > CHALLENGES (last row): today's daily (one twist, 15,000 C first-clear bonus) and this week's weekly
  (two twists, 60,000 C), picked from the UTC date so everyone flies the same; your best, your rank, the top 4.
- Twists HEAVY FIRE, HARDENED, BEAT THE CLOCK, LOW VISIBILITY, ON ALERT change the mission file while armed
  (`src/gen1/acr_gen1_challenge.{h,c}`, called from `acr_gen1_custom_find`). Screen: `src/platform/sdl3/challenges.{h,c}`,
  drawn as missions.c's MS_CHAL.
- Challenge runs are not booked on the mission record and not sent to `/v1/results`.
- main.c: `g_fight_ms` (live fight time, clock or not) handed over with `missions_set_fight_ms`.
- Relay: `POST /v1/challenge`, `GET /v1/challenge/<board>`, table `challenge_runs`.
- Save folder: `challenges.txt`.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves depends on it; the relay's
table is left unused.
## 2026-12-17: Pilot career page (MISSION > PILOT CAREER): lifetime record, sortie log, titles

**Why.** Owner, 2026-12-17 ("skip 9, do the rest" of the coordinator's ten ideas): idea 3, a pilot career page with
lifetime stats, a kill log, mission grades and titles such as "DESERT FOX".

**Now.** See docs/CAREER.md.
- Hub MISSION column, last row PILOT CAREER: RECORD, SORTIE LOG (newest 40) and TITLES (20, A wears one).
- Missions, every arena and the Rogue Arena book each sortie into `career.txt` (progress folder, kept across NEW
  GAME / LOAD). A new title sends a RAVEN NET notice. Cleared, graded
  missions (mission grades) mark the log's GR column and count for PERFECTIONIST via `career_grade()` in missions.c.
- `ACR_NO_CAREER=1` books nothing (key scripts).

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves depends on it.
## 2026-12-17: More boss AC showdowns (C63-C66)

**Why.** Coordinator, during the owner's 2026-12-16 "run 5 threads constantly until 1930" autonomous run: "add 3-4
more boss showdowns with new patterns", building on the first set (C52-C54, below).

**Now.** Details in docs/missions/CUSTOM.md "Boss ACs", "Second set".
- `acr_gen1_battle.c` "Boss ACs": four more moves (SNIPE, ORBIT, CALL, RETREAT) and four more patterns (HAWK,
  CYCLONE, WARDEN, REVENANT) in `k_boss`. `acr_gen1_unit` gained `a_calls`. A boss in a special move no longer
  swaps sides at random (also true for the first set's moves now).
- Mission files: patterns HAWK / CYCLONE / WARDEN / REVENANT; trigger `["call", 1|2|3, ...]` (spec flags
  `call1`..`call3`, raised by the CALL move).
- HUD warnings `!! SNIPER LOCK !!`, `!! CIRCLING !!`, `!! REINFORCEMENTS !!` (`battle_hud.c`).
- New missions C63 Long Shot (map 15), C64 Eye of the Storm (map 4), C65 Warden's Call (map 12), C66 Revenant
  (map 19). `test_gen1_mspec.c` counts 64 mission files (with C52-C54 and C55-C62), checks a HAWK's heavy shot, a
  WARDEN's call flag and a CYCLONE's orbit distance. Not owner-played; songs picked unheard.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`): nothing in saves depends on it. To keep the code
and drop the missions: delete `data/missions/acr/c63-*.toml` to `c66-*.toml`, their table rows, the test's C63-C66
lines and its "Second boss set" blocks, and take 4 off the test's count. Tuning lives in `k_boss`.

## 2026-12-17: Boss AC showdowns (C52-C54)

**Why.** Owner, 2026-12-17, from the coordinator's list of ideas ("skip 9, do the rest"): "Boss ACs: a few big
story-style showdowns against an AC with unique patterns and its own music".

**Now.** Details in docs/missions/CUSTOM.md "Boss ACs".
- Mission files: a `boss` line (an AC unit with a pattern: STORM, PHANTOM, BASTION) and `boss_card`, `boss_paint`,
  `boss_ap`, `boss_damage`, `boss_lines`, `boss_music`; trigger `["boss", 2|3, ...]` (spec flags `boss2` / `boss3`).
- `acr_gen1_battle.c` "Boss ACs": three phases by AP, special moves with a tell (salvo, charge, suppressing fire,
  skyfall), a break-off at each phase change; a boss with no line of sight works round cover. Other AC units are
  unchanged (`acr_gen1_unit` gained a_boss .. a_move_dz, all 0 for them).
- HUD: the boss's name, phase and AP bar under the compass, flashing move warnings (`battle_hud.c`); the rival intro
  reads WARNING: BOSS AC; its pilot's lines by phase and the phase 3 song (`main.c`).
- New missions C52 Hailstorm (map 3), C53 Pillar Waltz (map 11), C54 Last Bulwark (map 19). `test_gen1_mspec.c`
  counts 52 mission files and flies a boss through its salvo and phases. Not owner-played; songs picked unheard.
- Testing aid `ACR_BOSS_AP=<percent>`.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`): nothing in saves depends on it. To keep the code
and drop the missions: delete `data/missions/acr/c52-*.toml` to `c54-*.toml`, their table rows, and set the test's
count back by 3 (drop its C52-C54 lines and the boss fight block). Tuning lives in `k_boss` (acr_gen1_battle.c).
## 2026-12-17: Mission grades (S-D) and hidden bonus objectives

**Why.** Coordinator's pick 4 on the owner's 2026-12-16 "queue up a lot of improvements ... merge it all": S to D
ranks, hidden bonus objectives and better pay for an S, for replay value in our own missions.

**Now.** See docs/missions/GRADES.md.
- A MISSION GRADE screen before the income and expense report (our mission files only; not MoA / PP / training).
- Rank pay (S +30%, A +15%, B +5% of the reward) and +5% per hidden objective met, as the special addition.
- Best rank in the mission list's STATUS column (`RANK S`), best rank and found objectives on the briefing.
- New mission keys `par` and `hidden`; missions without them get a par from their enemy count and two objectives
  picked from the id. New save key `grades` in `[missions]`.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Saves keep a `grades` line that older builds
ignore; nothing else depends on it.

## 2026-12-17: MISSION HUB: browse, rate and get published missions in the game

**Why.** Owner, 2026-12-17, picking idea 10 ("Mod and mission sharing hub: browse, rate and download other players'
MY MISSIONS files in the game") from the coordinator's list ("skip 9, do the rest").

**Now.** See docs/missions/SHARING.md, "The MISSION HUB".
- Builder: PUBLISH next to SHARE uploads with `listed = 1` (SHARE again unlists; the code stays).
- Game: MY MISSIONS > X opens the MISSION HUB (NEW / TOP RATED / MOST PLAYED, 20 a page, A gets, Triangle rates
  1-5 or reports, X types a code as before). Was: X opened the code keyboard straight away.
- Relay: `GET /v1/missions` (list), `POST /v1/missions/<code>/rate`; downloads counted once a home; tables
  `mission_ratings`, `mission_gets`, columns `builds.listed`, `builds.downloads` (added on first use, harmless if
  left). Deployed by the Relay deploy workflow on merge. Still only mission files travel: no disc data.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`); the relay redeploys without the list and votes.
The extra tables and columns can stay (nothing else reads them). Saves are untouched: a rating only uses the save's
existing player id.
## 2026-12-16: Ghost pilots: players' own emblem pictures, every Community Arena pilot labelled AI

**Why.** The owner's "do more" night (2026-12-16); the coordinator's ask: let players upload their trained pilot
with their build and emblem so others can fight it offline as a ghost with that player's name and habits,
labelled as AI. The trained pilot, its build, the offline list and the habits were already the Community Arena
(AI pilot training steps 1-4); the emblem went by name only, so a picture of a player's own showed for nobody else,
and nothing on screen said the pilot was AI.

**Now.** (docs/AI-PILOT.md "Ghost pilots")
- GARAGE > AI PILOT > SUBMIT sends the garage's emblem; a picture of the player's own goes as the picture
  (`emblem_picture`, base64 of the packed emblem, `src/net/acr_emblem_wire.h`). Disc emblems by name only.
- Relay: the picture is checked whole and kept apart (`builds.emblem`); the list names it `emblem_pic = "<check>"`;
  `GET /v1/emblems/<code>` serves it while the entry is listed. Owner's page: the picture on the card and REMOVE
  PICTURE. Relay test 217 checks.
- Game: COMMUNITY ARENA fetches each picture once and keeps it (`ghost-emblem-<check>.ew`): profile and the
  ghost's shoulder, offline afterwards. PLAYERS' EMBLEMS HIDE hides them.
- Labels: AI PILOT (list and profile), PLAYER'S AI GHOST / FLOWN BY HARD AI, "(AI)" after the pilot's name
  (intro, results, REPORT), intro card GHOST MATCH.
- Seen headless at 640x480 with a local relay: the profile with the fetched picture and labels, the GHOST MATCH
  card, the ghost's close-up with its emblem and "PILOT ... (AI)". Not seen on screen: the SUBMIT page's EMBLEM line
  (needs a 10-fight pilot).

**Way back.** Revert this change. Entries already sent keep their `emblem_pic` line, which older games skip; the
`emblem` column can stay (unused) or be dropped. Pictures kept on players' PCs (`ghost-emblem-*.ew`) are unused.
## 2026-12-16: Factions removed (allegiance, the war board, war pay)

**Why.** Owner: "Let's drop the factions thing and parts unlocked progression (not counting the arena unlocks).
Remove the winning factions thing".

**Now.** Gone: the ALLEGIANCE page (src/platform/sdl3/allegiance.c/.h deleted), the side in the save (an old
`allegiance` line is skipped and dropped on the next save), the WAR BOARD (X on the MISSIONS folders), war pay
bonuses, Independents' +25% pay and +50% repair/ammo bills, WAR AID, "your side first" in the list, the side in
mission results and in STANDINGS, the relay's `GET /v1/war`. `acr_gen1_faction.{h,c}` keeps only client names and
colours. Kept: clients' colour tags, the LEFT / RIGHT client filter, per-client mission progression, the STANDINGS
page (attempts, clear rate, fastest clears). The relay ignores `side`/`client`/`against` from older games and
answers `best <time> - <pilot>` so they still read it. Parts-unlock progression: none was built (only planned as
faction parts); arena prize unlocks are untouched. docs/FACTIONS.md is marked removed.

**Way back.** Revert this PR (PR 434, merge commit 83bdcc6). Saves written in between have no `allegiance` line, so
players pick a side again. Relay results stored in between have no side (NULL), which the old war board skips.
## 2026-12-17: Four more of our own maps (177-180) and two missions on each (C55-C62)

**Why.** Owner, 2026-12-17: "run 5 threads constantly"; the project chat asked for 3-4 more of our own maps built
from disc map tiles at import time (as 170-176, docs/maps/KITBASH.md) with missions using our AI, AC unit squads and
the newer mission keys.

**Now.** New recipes `data/maps/acr/k177-rail-depot.toml` (AC1 108), `k178-battery-isles.toml` (AC1 102),
`k179-twin-command.toml` (PP 62), `k180-frost-crossing.toml` (PP 63): built into each player's import on the next
start, like 170-176. New missions `data/missions/acr/c55-*.toml` ... `c62-*.toml` (Depot Sweep, Last Train Out,
Silence the Battery, Isle Hunters, Decapitation, Pad Defence, Frost Line Clash, Crossing Bounty), each with
`par` / `hidden` (read once mission grades are on main, ignored before). Mission numbers C52-C54 are left to the
open boss PR. No engine code changed; `tests/test_gen1_mspec.c` counts the new files.

**Way back.** One map: delete its recipe and its two mission files (the built stage stays in imports, unused).
All of it: `git revert -m 1 <this PR's merge commit>`.

## 2026-12-17: Eight new missions (C44-C51)

**Why.** Owner, 2026-12-16: "let's queue up a lot of improvements, features and work to make the game better. go on
without my approvals ... I want to be surprised". A batch of our own missions, each a kind of job we didn't have yet.

**Now.** Mission files only (no code): C44 Arcade Gauntlet (ambushes by `area` trigger on the Long Arcade), C45
Blackbox Run (a 6:00 race to a wreck, `capture`), C46 Snow Relay (an Uplink Hack on PP's snow base, counters on a
clock), C47 Mirror Match (4 against 4 AC units), C48 Ace Hunt (an ace, his wingmen come in when he falls), C49 Hold
the Pass (hold 3:00 with a `"time" ... "win"` trigger), C50 Hangar Lockdown (defend two transports from 3 waves),
C51 Bounty Gauntlet (5 rounds, 2,500 per kill). Details in docs/missions/CUSTOM.md. `test_gen1_mspec.c` counts 48
missions and checks each new one's keys.

**Way back.** Delete `data/missions/acr/c44-*.toml` to `c51-*.toml`, the rows and paragraph in CUSTOM.md, and set the
test's count back by 8 (drop its C44-C51 lines and the C45 clock line).
## 2026-12-17: RAVEN NEWS: a news ticker on the hub, a daily digest, rival taunts and challenges

**Why.** Owner, 2026-12-16: queue up improvements and surprise me. Make the hub feel populated.

**Now.** (docs/RAVEN-NEWS.md)
- A scrolling RAVEN NEWS band across the top of the hub. Tags: LIVE (real players' clears and records from the
  relay's new `GET /v1/news`), SIM (simulated Ravens, clearly tagged, only to fill a quiet board), ARENA (ACR
  ARENA / DEEP LEAGUE pilots), CITY (Calder City headlines), YOU (your challenge and results).
- MAIL > RAVEN NEWS thread: a welcome that explains the tags, a daily digest, and your rival (the ACR ARENA pilot
  one rank above you) sends a taunt or a challenge: clear an offered mission with N% AP left, or under a real
  record plus a third, for 5,000-60,000 COAM paid on landing. Open 3 days.
- `ACR_NO_NEWS=1` turns it off; state in `raven-news.txt` (pref folder).

**Way back.** Revert this change (raven_news.{h,c}, the RAVEN NEWS thread in mail.c, the one-line hooks in
garage.c, missions.c, arena.c, main.c, and `/v1/news` in relay/worker.js). Leftover files are ignored.
## 2026-12-17: [Gen2] AC2 extension pods on their real mounts, booster flame

**Why.** Gen 2 project, follow-up to the extension parts: the pods sat at a guessed spot.

**Now.** acr-import puts the pods on the arms' extension markers (ids 4 and 6, SLUS_200.14 0x13E3D8), as AC2 does;
marker ids are read from the model (`acr_ac2_tri.marker_id`). The extension boosters show a flame out of the pods.
The pods' open motion was checked: one-frame poses on the disc, so opening stays instant. Needs RE-IMPORT DISC for
AC2. Details: docs/research/gen2-extensions.md.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`).

## 2026-12-17: [Gen2] AC2 extension parts work (boosters, relation missiles, anti-missile pods)

**Why.** Gen 2 project, follow-up to PR #443: AC2's AI already decided when to use its extension, but ACR had none.
Owner, 2026-12-16: do as much meaningful Gen 2 work as possible.

**Now.** All behind `ACR_GEN2`; details in docs/research/gen2-extensions.md.
- The 8 AC2 extensions behave as in SLUS_200.14: back and dive boosters (energy, kick, thrust frames), relation
  missiles (a missile from each launch point with the AC's own volley, then a reload), anti-missile / anti-laser
  pods (range, angle, chance, misses; REX pays energy a shot).
- Player (GEN 2 PILOT): L3, Y with DUAL ANALOG, Z on the keyboard. HUD: type, rounds and state bottom right.
- AC2's arena AI presses its extension (the #443 plans).
- acr-import: `extension_def` / `extension_weapon` lines in build.toml, the pods on the AC model. Needs RE-IMPORT
  DISC for AC2.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Older build.toml files without the new lines
load as before (the extension only weighs and drains).
## 2026-12-17: [Gen2] AC2 emblems on the player's Gen 2 AC (and the arena Ravens')

**Why.** Owner approved the Gen 2 task list on 2026-12-17, item 16: AC2's emblem picker (Gen 2 project).

**Now.** acr-import writes AC2's 40 preset emblems (F 3800, 128 x 128) to `gen2/ac2/emblems/NN.png` and gives
the emblem square every AC2 arms part carries (the strip with TEX0 0x8007af05dd309fd0, on top of the left
shoulder) its own glb material, `emblem`. GARAGE > GEN 2 GARAGE has a new EMBLEM page (between SHOP and AC DATA):
NONE, AC2's 40, then the player's own pictures from the Gen 1 EMBLEM > YOURS; A puts it on the AC. The pick is
saved per AC (`emblem = "g:N"` in gen2-garage.toml, stored ACs keep theirs) and written beside the built AC as
`emblem.txt`; `gen2_ac_load_dir` reads it. AC2 arena Ravens now wear their own `emblem.png`. New emblem id `g:N`
(emblem.h). AC2's emblem editor (a paint program) is not ported. Needs RE-IMPORT DISC for AC2.

**Way back.** Pick NONE on the EMBLEM page (the square isn't drawn). To take it out: revert the PR; older builds
ignore the `emblem` keys and files.

## 2026-12-17: [Gen2] Another Age's new parts in the Gen 2 garage

**Why.** Owner approved the Gen 2 task list on 2026-12-17, item 13: Another Age's extra parts in the Gen 2 garage
and shop, AC2 still the base (Gen 2 project). Item 14 (AA's arena) was dropped by the owner: AA has no arena.

**Now.** acr-import reads an Armored Core 2: Another Age disc (or split folder) after AC2's and adds AA's new parts
only: 23 of its 26 (2 heads, 4 legs, 3 insides, 9 back units, 4 right-arm weapons, 1 blade) to
`gen2/ac2/shop-aa.toml`, with their models and AA's weapon rows under `gen2/ac2/src/G` (`aa-parts.txt`). The GEN 2
GARAGE shop lists them after AC2's parts, marked "(AA)". AA's stat changes to AC2's own parts are not used.
RE-IMPORT DISC with the AA disc says "ANOTHER AGE'S NEW PARTS IMPORTED" and closes the game. Details and what was
left out: `docs/research/gen2-another-age.md`.

**Way back.** Delete `gen2/ac2/shop-aa.toml` from the import folder (the shop goes back to AC2's parts; take AA
parts off your Gen 2 AC first). To take it out: revert the PR.
## 2026-12-17: Stability sweep, batch 2 (Rogue preparation button label)

**Why.** The sweep's second half (ACR Arena, Rogue Arena, split-screen and online versus, online co-op missions
C2 and C38 over 127.0.0.1: all ran, no desync) found one wrong label.

**Now.** Rogue Arena's PREPARATION pane said "TRIANGLE COMPARE" while the bottom bar says "Y COMPARE"; it says
"Y COMPARE" now (`rogue_prep.inc`). Split-screen HUD text running off each half was looked at: it only happens on a
test import without `hud/` (the fallback font); a real disc import's HUD fits.

**Way back.** Revert the one string in `src/platform/sdl3/rogue_prep.inc`.

## 2026-12-17: [Gen2] Gen 2 tester's guide

**Why.** Owner approved the queued Gen 2 tasks, 2026-12-17 (task 20: a tester's guide). The Gen 2 modes are spread
over many PRs and menus.

**Now.** docs/GEN2-TESTING.md: where the Android and Windows Gen 2 builds are, RE-IMPORT DISC, the Gen 2 buttons
(over boost, extension), and each Gen 2 mode with what to press and expect. Docs only; no code change.

**Way back.** Delete the file.

## 2026-12-17: [Gen2] Armored Core 2 import a third the size, read once, and tested end to end

**Why.** Owner approved (2026-12-17, queued tasks 17 and 19): tests so AC2 imports can't silently break, and a
faster, smaller AC2 import (the garage's disc copies alone were 110 MB).

**Now.** An AC2 import is 127 MB in 1,731 files instead of 358 MB in 3,464, with the same models, textures and
animations: AC2 PNGs are really compressed (new `tools/acr_import/acr_deflate.c`), the garage's disc copies are
compressed (`gen2/ac2/src/*/NNNNN.z`), the `ac.obj` / `ac.mtl` / loose PNG copies nothing read are gone (assembled
ACs and `parts/` keep `.glb` only), and animation arrays a clip repeats are stored once. The import keeps recently
read disc files in memory (64 MB at most), so it reads about 470 MB from the disc instead of 1 GB. New tests:
`gen2_deflate` (CI) and `gen2_import_disc`, the whole import on real AC2 disc files (every part, AC, arena Raven,
stage and shop entry, and a garage AC built with each shop part), skipped where the disc files aren't there, as in
CI. Gen 1 imports are unchanged. docs/research/gen2-import.md.

**Way back.** Revert the PR. Imports made with it still load in older builds except the Gen 2 garage, which needs
RE-IMPORT DISC to get plain `.bin` copies back.

## 2026-12-16: Intro movie, title screen and attract demo

**Why.** Owner, 2026-12-16: "Add an intro movie, title screen, attract video etc."

**Now.** At start: a 41 s intro movie made in the engine (two random disc arena ACs fight on a random arena stage, filmed
with set shots under black bars, our own story lines, then the logo; any button skips), then a title screen (the logo
over a slowly circling stage, PRESS START). Left alone on the title for 25 s it plays a DEMO fight, then the movie,
taking turns; any press goes back. The films are `g_rogue_fight` 6: booked nowhere, never recorded for AI pilot
training, no save touched. New row SYSTEM > SETTINGS > GRAPHICS > TITLE SCREEN (MOVIE + TITLE standard, TITLE ONLY,
OFF). Key scripts (`ACR_KEYS`), `--test` and every command line that starts elsewhere skip it. Testing aids
`ACR_TITLE`, `ACR_TITLE_DEMO`, `ACR_TITLE_NO_MOVIE`, `ACR_TITLE_STAGE`, `ACR_NO_TITLE`, and `ACR_SHOT_EVERY` for
spaced screenshots. docs/TITLE.md.

**Way back.** Set TITLE SCREEN to OFF (the old start, straight to the hub). To take it out: revert the PR
(`title.{h,c}`, `MODE_TITLE` and the `g_rogue_fight == 6` branches in main.c, the settings row and
`title_screen` in settings.toml, which older builds simply ignore).


## 2026-12-17: Faster hub and stage drawing (hangar sprites batched and trimmed, stage in vertex buffers)

**Why.** The two ideas left open in docs/PERFORMANCE.md (2026-12-07 survey) for weaker devices: the hub ran at
about 17 fps against 42 in a fight on the software test renderer, half of it the hangar's glow and steam sprites,
and every fight sent the whole stage to the graphics chip again each frame. Owner asked for queued improvements
without approvals, 2026-12-16; looks must stay the same.

**Now.**
- `hangar3d.c` `flush_sprites`: one draw per run of sprites with the same blending instead of one draw each
  (hub 796 -> 519 draws a frame), still sorted far to near. Each sprite is an octagon cut to the radius where its
  puff still changes a pixel by half a colour step or more (alpha falls off as (1 - d)^2), instead of the whole
  square. Same picture: against the old build at a frozen hangar clock, 10-28 of 147,000 pixels differed, by 1-4
  colour steps (rounding along the new triangle edges). Hub 56.4 -> 53.7 ms a frame (17.7 -> 18.6 fps).
- `acr_render_mesh_kept` (new, `src/render/acr_render_kept.inc`, both back ends): a mesh that stays as it is
  goes into a vertex buffer once, found by its pointer; `demo_stage_draw` uses it for the stage's faces and far
  ground. `demo_stage_place_area` marks moved arrays changed, `demo_stage_free_draw` drops them first. Count and
  first/last vertex are checked as a guard. Falls back to the old path without buffer entry points, with the
  table (512) full or while the HUD fades. `ACR_NO_KEPT=1` turns it off to compare. No change on the software
  renderer (it does the same work either way); the gain is on real graphics chips, phones most, unmeasured here.
  Checked on screen headless with desktop GL and the GLES build (`-DACR_RENDER_GLES=ON`).

**Way back.** Revert this change. Or, for the stage buffers alone: run with `ACR_NO_KEPT=1`, or change
`acr_render_mesh_kept(` back to `acr_render_mesh(` in `demo_stage_draw`. For the sprites alone: restore
`flush_sprites` in `hangar3d.c` from before this change.
## 2026-12-16: Rogue Arena variety: fight conditions, elite and champion rivals, run summary, personal bests

**Why.** Owner, 2026-12-16: "queue up a lot of improvements, features and work to make the game better ... merge it
all". Rogue Arena's 49 fights all played the same way; this adds variety on top of the owner's design (bonus rounds,
prizes, ladder) without changing it.

**Now.** Solo runs only (co-op ladders keep the plain rules). Rules in `src/gen1/acr_gen1_rogue_mod.c`.
- **Fight conditions**: from the 6th fight on, about one fight in three holds a condition for both ACs: LOW GRAVITY
  (gravity and fall speed 45%, `acr_gen1_ac_def.gravity_pct`), DENSE FOG (fog 2,500-12,000, drawing only),
  AMMO SHORTAGE (ammunition halved, at least 1; blades untouched), OVERCHARGE (energy recharge +60%), HEAVY ARMOR
  (AP +60%), GLASS ARMOR (AP -40%). Drawn from the run's seed and the rung, so a ladder always has the same ones.
- **Elite rivals** at ranks 45, 35, 25, 15, 5: AP +30%, Human PLUS at least 5, pilot skill +15; a win pays +2 P
  more (the +P notice says ELITE BONUS). **The champion** (rank 1): AP +60%, full Human PLUS, skill +25. Those rungs
  never have a condition.
- The hub's MENU pane names the next fight's condition / elite; the LADDER marks the rungs ahead (ELITE, CHAMP,
  LOW-G, FOG, AMMO, OVERCH, ARMOR, GLASS); a banner over the fight's first 6 seconds says it again.
- **Run summary** on DEFEATED and CLEARED: wins, elites beaten, condition fights won, P earned / spent, upgrades
  held, and any record broken. **Personal bests** per save in `rogue-bests-<save>.toml` (runs, clears, best rank,
  most P in a run, elites, fewest attempts to a clear), shown on the Rogue Arena start menu.
- Run file: two new keys, `elites` and `cond_wins` (older files read them as 0; older builds ignore them).
- Test aids: `ACR_ROGUE_COND=<1-6>` and `ACR_ROGUE_RIVAL=<1 elite, 2 champion>` force the next fight's.

**Way back.** Revert this change. Or keep the screens and switch the rules off: make `acr_gen1_rogue_cond_at` and
`acr_gen1_rogue_rival_at` return 0. Run files and bests files can stay (old builds ignore the new keys and file).

## 2026-12-17: Stability sweep, batch 1 (mission intro out-of-area, hub info text, CI retries)

**Why.** Owner, 2026-12-16: queue up work and merge it. A headless sweep of main flew all 40 of our missions (with
the MoA, Project Phantasma and AC1 imports) and looked at the menus at 640x480.

**Now.**
- **C3 Crater Patrol failed at once.** Our missions' battle / rival intros boost you in from 9,000 behind your
  start; on map 4 that point is outside both area boxes, so the mission ended "Out of area. Combat halted." before
  you had the controls. `acr_gen1_mspec.c`: the out-of-area test waits while our intro holds the controls
  (`run.skip_start` set and `run.control_at` still -1); `main.c` sets `control_at = -1` with `skip_start` so a
  `no_start` spec waits too. Disc missions (no `skip_start`) are unchanged.
- **Hub details box readable at 480p.** Next to a long entry name (COMMUNITY ARENA) the two info lines were shrunk
  to fit, down to ~4 px a letter. They now stay at 6 or more and wrap at spaces; the box grows to fit (`garage.c`).
- **CI:** the Android build retries Gradle up to 3 times and caches Gradle (Maven Central's 429s failed main on
  2026-12-15 and PR 434); the Linux and Xbox jobs drop the runner's packages.microsoft.com source, whose 403 failed
  apt-get update.

**Way back.** Revert this change: the `intro_playing` test in `acr_gen1_mspec.c` and the two `control_at = -1`
lines in `main.c`; the details-box block in `garage.c`; the retry / cache / rm lines in `.github/workflows/build.yml`.


## 2026-12-17: [Gen2] Fly the AC2 ARENA in your Gen 2 garage AC (Phase B step B3)

**Why.** Phase B (the player pilots Gen 2 ACs), step B3: climb Armored Core 2's arena ladder as an AC2 pilot, in the
AC built in GEN 2 GARAGE, against the Ravens on AC2's own arena AI, and earn the prize money AC2 pays into that
garage.

**Now.** Behind `ACR_GEN2` only:
- AC2 ARENA fights put you in your GEN 2 GARAGE AC (the test AC before the Gen 2 garage is first opened) when
  SETTINGS > TEST OPPONENT > GEN 2 PILOT is anything but YOUR AC (the standard is GEN 2 GARAGE AC). It flies as
  GEN 2 TEST's pilot does: AC2 movement and buttons, R3 OVER BOOST, its own weapons, AP, defence, heat and FCS, the
  AC2-style HUD. YOUR AC keeps the old fight in your Gen 1 AC.
- AC2's garage check stops the sortie: an AC that fails it can't be taken into a fight (the arena shows AC2's
  reason). Your Gen 1 build's checks don't count there.
- A win's prize money (prize x 100, first win only, as AC2's 0x253BD8) is paid into the Gen 2 garage's credits,
  capped at AC2's 9,999,999 (`acr_gen2_garage_earn`, unit-tested), and saved in `gen2-garage.toml`; the Gen 1
  credits are untouched. The AC2 ladder's header shows the Gen 2 credits, the result says where the money went, and
  your row, VS screen and intro show your Gen 2 AC and its name.

**Way back.** Revert this change (`arena_set_gen2_pilot` and its checks in arena.c, the arena block in main.c, the
`GEN2_PILOT_ON()` arena case, `gen2_garage_pay` and friends).

## 2026-12-17: New-player training (MISSION > TRAINING) and first-time tips

**Why.** Coordinator's ask on the owner's 2026-12-16 "queue up a lot of improvements, features and work to make the
game better ... merge it all": an optional, skippable training covering movement, boosting, lock-on, weapons and
energy, with prompts for pad, Dual Analog and keyboard / mouse, plus first-time hints in the hub menus.

**Now.** See docs/TRAINING.md.
- Hub: MISSION > TRAINING (last row) flies `data/missions/acr/c0-training.toml` (T1, `training = true`) with the
  lesson box (`src/platform/sdl3/tutorial.c`). Not in MISSION SELECT, no report or pay, booked as cleared.
- Mission files: `training = true`, and the trigger `["lesson", n, ...]` waiting on spec flag `lesson<n>`
  (`acr_gen1_mspec_set_flag`). test_gen1_mspec counts 41 built-in files (T1 first).
- First-time tips over the hub, ASSEMBLY, PARTS SHOP, MISSION SELECT, ARENA and after the training (`tips.txt`).
  Headless key scripts: set `ACR_NO_TIPS=1`, or add an `ok` after the NEW MAIL one.
- `controls_pad_label` / `controls_key_label` / `controls_last_device` (controls.h) for prompts.
- Pause in the training reads LEAVE TRAINING.

**Way back.** Revert the merge commit (`git revert -m 1 <merge>`). Nothing in saves depends on it.
## 2026-12-17: [Gen2] Online VERSUS with Gen 2 ACs (Phase B step B5)

**Why.** Gen 2 Phase B, step B5: the two players of an online match fight with their Armored Core 2 ACs, as split
screen VERSUS (B4) does on one machine. Gen 2 vs Gen 1 allowed (and unbalanced by design).

**Now.** Behind `ACR_GEN2` only (normal builds unchanged, apart from the hooks below doing nothing):
- Linked with MULTIPLAYER (NETWORK), a VERSUS puts each player whose GEN 2 GARAGE > AC DATA > VERSUS AC says GEN 2
  in that Gen 2 garage AC: AC2 movement, weapons, AP, heat, FCS, AC2 HUD, R3 (or F12) OVER BOOST, AC2's VS rates.
  The other PC builds the same AC from its parts (hub build message 'B' carries a `net_gen2` at its end; built in
  `gen2/net-ac-<n>/`) and compares a check of build.toml + gait.toml; if the two AC2 imports differ the fight is
  called off with a message. AC2's VS stages (1170-1183) can be picked online now (`net_stage_check` looks in
  `gen2/ac2/stages/`).
- The AC2 bodies run inside the rollback match, so corrections and the desync check cover them: new
  `acr_gen1_match_rules.ext` (hooks around every battle step, state in `acr_gen1_match.ext_state`, NULL = as before)
  and `src/gen2/acr_gen2_vs.{h,c}` (main.c's offline pilot step, for fighters 0 and 1). `acr_gen2_link` is built
  with `-ffp-contract=off` (`/fp:precise`) so an ARM handheld and an x64 PC compute the same floats.
- OVER BOOST is pad bit 18 (`acr_gen1_input.overboost`, a press). Gen 2 builds use link protocol 9.
- tests/test_gen2_vs.c: snapshots replay the AC2 bodies exactly; Gen 2 vs Gen 2 and Gen 2 vs Gen 1 over LAN, 40 ms
  2% loss and 90 ms 5% loss end identical on both sides and to a plain run.

**Way back.** Revert this change. Gen 1 matches never set `rules.ext`, so their hashes and replays are unchanged.

## 2026-12-17: [Gen2] Split screen VERSUS with Gen 2 ACs (Phase B step B4)

**Why.** Gen 2 Phase B, step B4: two players on one machine fight with Armored Core 2 ACs, at AC2's VS rates, on
AC2's VS stages; Gen 2 vs Gen 1 allowed (and unbalanced by design).

**Now.** Behind `ACR_GEN2` only (normal builds unchanged):
- Each split screen player has their own GEN 2 GARAGE (allowed from either of the two hubs; not online). Player 2's
  save is `gen2-garage-p2.toml`, their built AC `gen2/garage-ac-p2/` (`gen2_garage_use_player`, from `p2_swap`).
- GEN 2 GARAGE > AC DATA > **VERSUS AC: GEN 2 / GEN 1** (save key `versus_gen1`). With GEN 2, a split screen VERSUS
  puts that player in their Gen 2 garage AC: AC2 movement, weapons, AP, heat, FCS, AC2 HUD in their pane, R3 OVER
  BOOST, AC2's VS rates (x3.6 damage, x2.6 heat).
- main.c: the B1 pilot state is one per fighter (`g_g2p[2]`, `gen2_pilot_*(who)`, `gen2_pilot_off`);
  `g_r3_overboost` is a bit per player; `GEN2_ON()` is off in a split screen versus. `gen2_ac_load_dir` keeps four
  ACs (one per folder) instead of one, so both players' Gen 2 ACs are drawn.
- acr-import exports AC2DATA.BIN 170-183 (AC2's VS mode stages) beside the arenas; the VERSUS stage list (local and
  online) adds them as stage ids 1170-1183 (`stage_list.c`, `STAGE_LIST_VERSUS_N` 39 in Gen 2 builds,
  `NET_MENU_STAGES` follows it; stage previews keep 40).

**Way back.** Revert this change: `g_g2p` back to one struct, the garage's player switch and VERSUS AC row, the
importer's VS stage range and the stage list's Gen 2 rows.

## 2026-12-17: Garage and shop quality-of-life pass

**Why.** Owner, 2026-12-16: "queue up a lot of improvements ... to make the game better", merged without asking.
This pass makes picking parts quicker: what a part changes, what you can afford, and trying the AC out.

**Now.**
- **ASSEMBLY, PARTS tab:** a part you are looking at but haven't fitted shows its EN. DRAIN / OUTPUT and WEIGHT
  against the fitted one (`218 (+40)`, orange when worse). The AC box's totals (EN. SPARE, LEGS LOAD, ARM LOAD,
  AP) show the AC **as it would be with that part on**, each with how far it moves, and the last line says
  `IF EQUIPPED: READY FOR SORTIE` or what would stop it (`IF EQUIPPED: TOO HEAVY`, `CAN'T GO ON WITH THESE PARTS`).
  Worked out on a copy of the garage (`acr_gen1_garage_fit`); nothing is fitted until A, as before.
- **ASSEMBLY: Start / T = AC TEST** straight away (same check as GARAGE > AC TEST; back in ASSEMBLY after). Not in a
  Rogue Arena run's garage. "START/T: TEST FIGHT" sits at the top of the AC box.
- **Details window (Y) in the shop** now sets the part against the one fitted in that slot (the left shoulder for
  back units), as ASSEMBLY's already did; both now show the difference beside each number (`+132`) and name the
  part compared (`VS HD-GRY-NX`).
- **Shop: X sorts the list**: LIST ORDER, PRICE LOW, PRICE HIGH, LIGHTEST, NAME A-Z, and (BUY only) CAN AFFORD,
  which hides what the credits don't cover. Shown top right as `X SORT: ...`; not saved (opens on LIST ORDER after
  a restart). Prices over your credits show orange in BUY. The part panel shows `NOW: <fitted part>`.
- **BUILDS: Start / T loads the build under the cursor at once**, and the window opens on the build the AC came
  from (docs/BUILDS.md).
- Main.c: Start / T reach the garage as `GA_START` only while a garage page (not the hangar menu) is open;
  `ACR_KEYS` takes `start`.

**Way back.** Revert this PR. Nothing in the save changed. The pieces: `GA_START` (garage.h, main.c's mode-0
input and `script_action`), `shop_sort` / `shop_cmp` / `cat_fitted` and the preview block in
`assembly_parts_tab` (garage.c), `bld_open(ui, d)` and the `GA_START` case (garage_builds.inc).


## 2026-12-16: Live Community Arena rankings: rankings mail, latest bouts, ranker left running

**Why.** Owner, 2026-12-16 (queueing improvements to be surprised by): make the Community Arena feel alive. The
ACR Ranker already fights every shared AC against every other (docs/RANKINGS.md); players only saw the result if
they opened the arena's RANK column.

**Now.**
- **Rankings mail.** When the game gets a list whose ranks differ from the ones it saw last (on start, a fetch in
  the background at start and every 30 minutes, or opening ARENA > COMMUNITY), a notice goes in MAIL > COMMUNITY
  ARENA: your own ACs first ("SALT IN BRUNO'S HOPE TOOK YOUR #3 SPOT. YOUR CHARLIE IS NOW #5", "CLIMBED FROM #5 TO
  #2"), the top 3 (UP / DOWN / NEW), the biggest moves and new arrivals, and the ranker's latest fights ("DELTA BEAT
  ALPHA 3-1"). The NEW MAIL pop-up only when one of your ACs moved; otherwise MAIL glows. The same ranks again
  write nothing. The first time: one "RANKINGS ARE LIVE" notice.
- **Which ACs are yours:** the code the relay answers a SUBMIT with, and at start `POST /v1/arena/mine` (body
  `player=<id>`: the save's player id, sent in the body, never the address) answers this player's codes in the list.
  Kept in `community-mine.txt`; the ranks last seen in `community-ranks-seen.txt` (save folder).
- **Relay:** the ranks upload takes `BOUT CODE_A CODE_B WA WB D` lines (the fights of that run); it keeps the
  newest 30 (a pair once) and `/v1/community` lists up to 12 as `#bout` lines after the `#rank` lines (older games
  skip them). Deployed by the Relay deploy workflow on merge.
- **ACR Ranker:** sends this run's fights with the ranks, and when left open it runs again every 30 minutes
  ("LEFT OPEN: NEXT RUN IN 29:12"), so new entries get ranked and the mail goes out without anyone pressing A.
- Code: `src/gen1/acr_gen1_rank_news.{h,c}` (the notice, the snapshot, your codes; tests in
  `tests/test_gen1_community.c`), `arena.c` (`arena_comm_online` / `arena_comm_idle` / `arena_comm_mine_add`),
  `mail.c` (`mail_community_news`, saved as `cnews` records that older games skip), `ranker.c`, `relay/worker.js`.

**Way back.** Revert this change. Older games and an older relay ignore what the other side adds (`#bout` lines,
`BOUT` lines, `cnews` records); the two new files in the save folder can be deleted.

## 2026-12-15: Co-op Arena for 2-4 players in a big match

**Why.** Owner, 2026-12-15: "increase coop to 4 players and just multiply enemies to 4 for arena", "not just Rogue
arena, normal arena and missions too". The hub's Arena co-op (rollback) is 2 players against 2 copies; the big
match (host-run) engine already takes 16 ACs and co-op missions for 2-4 players (PR 403), so the Arena joins it.

**Now.**
- NETWORK > HOST > BIG MATCH > MODE has **CO-OP ARENA** (after VERSUS, when the import has arena opponents).
  PLAYERS 2-4, FOE (any imported disc arena opponent: MoA, Ex Arenas, PP; not AC2), STAGE. The players (team 0,
  the stage's first start, in a row) fight as many copies of that opponent as there are players (team 1, the second
  start), each flown by the opponent's own pilot, with its option parts, colours and Human PLUS. No clock (as the
  Arena); rounds repeat 5 s apart; ESC leaves. Nothing is booked on anyone's ladder or credits.
- The opponent travels as the mission id `A<arena>.<rank>` (`main.c` `party_arena_foe`, `arena.c`
  `arena_coop_*`), so every PC finds it in its own import. `net_party` version 6: older copies are refused instead
  of flying it as a versus match. Command line: `--party-host --party-mission A0.3 --party-acs 4`.
- `coop_spawn` places any number in a row (1000 apart; two stay at -500 / +500 as before; split screen's
  "behind" spacing stacks 600 per player).
- Co-op missions for 4 were already in (MODE `CO-OP Cnn`, PLAYERS 2-4); unchanged.

**Way back.** Revert this change (the menu entry, `party_arena_foe`, `arena_coop_*`, `net_party` back to version 5).

## 2026-12-15: ACR ARENA / DEEP LEAGUE: varied backstories, fewer ties, profile fits the whole text

**Why.** Owner: "the units seem to share a lot of similar backstories in the new arena. the scrolling pages are a
nice touch but the layout should probably be re-arranged to better accommodate all the new text instead of
scrolling it. not everyone has to be related".

**Now.**
- `data/arena/acr-arena.txt`: about 55 profiles rewritten to stop repeating the same shapes ("a former X who...",
  "leader of the X, a Y crew that...", "X's sister", "the first AC new pilots meet"). `ties` is now optional and
  kept on 13 ACs only (Solace, Halo Meridian, Sandor Peak, Rosa Fletcher, General Volk, Nell Vance, the Architect,
  Dr. Kalderon, Subject 7, Echo, Marshal Dean, Rosalind Faire, Coral Vance). Nine family links are gone, and ten
  pilots were renamed so they no longer share a surname or first name with someone else: Odell Price, Tobias
  Lindqvist, Suzu Hara, Sgt. Nadia Orlova, Cole Brandt, Otto Graef, Emery Quinn, Leila Saab, Peggy Mole, Zaza
  Moreau. Builds, paint, emblems, AI, prizes and order are unchanged.
- `src/platform/sdl3/arena.c`: these two arenas get their own profile page, `draw_acr_profile`. A 172 px top row
  holds the emblem, rank, pilot, AC, class and team on the left and the AC on the right. Under it, a full-width box
  shows the whole story (9 lines of 36 characters at 16 px) with the ties in yellow below. No more pages turning
  every 6 s (`draw_acr_pages` is gone). Other arenas' profiles are unchanged; the footer hints moved to
  `profile_hints`, shared by both.
- `tools/arena/acr_arena_check.py`: fails an AC whose story + ties need more than 9 lines, and reads imports that
  repeat a key in a part file.

**Checked.** Checker: 98 ACs, 0 failing. ctest 61/61. Headless 640x480: profiles for ranks 1, 47, 48 of ACR ARENA
and 1, 11, 38, 48 of the Deep League (the longest texts, the Architect and Solace with ties, fill 9 lines and fit).

**Way back.** `git revert -m 1 <this PR's merge commit>`. Saves are untouched (ladders key on rank, not names).

## 2026-12-17: [Gen2] Feel pass, part 3: AC2 Ravens' blade, shield and extension moves, full missile and cannon rules

**Why.** Roadmap step 5 (feel pass), finishing the port of AC2's arena AI (part 2 left out the special moves, the
extensions, missiles in full and the cannons that fire standing).

**Now.** Behind `ACR_GEN2` only, for Ravens flown by AC2's own AI (AC2 ARENA, GEN 2 TEST on BALANCED):
- **Blade** (SLUS_200.14 `0x133A40`): a lunge (forward + blade) once the target has sat within 50 m, 25 deg and 5 m of
  height for the pilot's frames with the energy to spare; the jump slash from 40-300 m for the pilots who have it.
- **Shield** (`0x133E70`): raised when a shot comes in or a bladed AC is close and facing it, with 40 % energy;
  dropped at 20 % energy, or 30 frames after the threat has gone. Replaces ACR's own shield rule for these Ravens.
- **Extensions** (`0x134368`): the AI presses L3 by the extension's plan (back booster away from a blade swing,
  radar on after a second, interceptor against EWM-FIN-B00). ACR has no AC2 extensions yet, so nothing happens.
- **Missiles** in full (`0x137790`): fire at once, then wait for one more lock each time, up to the most seen.
- **Back cannons** (`0x137A90` / `0x137D68`): four-legged and caterpillar ACs fire them standing, like a gun; others
  as before (the 10 m area margin now as in the game).
- All of it checked against the game's own code in an emulator (`tools/gen2/emu_ai.py`: 18,500 cases, all equal).
- acr-import writes `ai_left_kind`, `ai_arms_type`, `ai_ext_kind` into each AC2 `build.toml`, and each weapon's
  `gen2_weapon_row` now reaches the battle (`acr_gen1_weapon.gen2_row`). An import from before works (blade or
  shield from the parts it has; no extension plan); RE-IMPORT DISC for AC2 gets the rest.

**Way back.** Revert this change: the AI falls back to part 2 (no special moves, no extension presses, the simple
missile rule), and the shield goes back to ACR's rule.
## 2026-12-15: [Gen2] Feel pass, part 2: AC2 Ravens fly on AC2's own arena AI

**Why.** Roadmap step 5 (feel pass): an arena Raven should fight the way it does in Armored Core 2. Until now its
pilot was ACR's own AI with sliders guessed from the Raven's tables (ai.toml).

**Now.** Behind `ACR_GEN2` only:
- `src/gen2/acr_gen2_ai.c` is a C port of AC2's arena AI (SLUS_200.14 `0x132680` and what it calls; notes in
  docs/research/gen2-arena-ai.md): each Raven's own ten behaviours and weights, weapon choice and firing styles,
  missile dodging, hit learning and its reaction-time button timers, run 60 times a second. Its routines were
  checked against the game's own code in an emulator (`tools/gen2/emu_ai.py`, 12,000 cases, all equal).
- acr-import writes each arena Raven's AI data (`ac2-ai.bin`, the 0x2000 bytes from the disc) beside its
  raven.toml. When it is there, the Raven flies on the port in AC2 ARENA and in GEN 2 TEST on BALANCED; the
  other presets, and imports without the file, keep ACR's AI. Its overboost and shield then come from the port
  too, not ACR's rules.
- Not ported yet: AC2's special moves (blade lunge plans, the shield plan) and extensions; missiles are fired by
  a simplified rule.

**Needs** RE-IMPORT DISC for Armored Core 2 (to write ac2-ai.bin). Gen 1 plays as before; with `ACR_GEN2` off
nothing changes. **Way back:** revert this PR; the Ravens go back to ai.toml.
## 2026-12-15: ACR DEEP LEAGUE (98 ACs), better profiles and emblems

**Why.** Owner, 2026-12-15, on ACR ARENA: "Double it and make it better".

**Now.** A second league, arena 12 "ACR DEEP LEAGUE" (hub ARENA > DEEP LEAGUE): 49 more ACs in 7 classes on Seabed,
Green Silo, Garden Plaza, Red Dusk Town, Dark Cavern, Sundown Desert and Chrome Test Lab (the Phantasma three fall
back to MoA stages when Phantasma isn't imported). Every AC in both leagues has a ties line; profiles show class and
team and turn their text page every 6 s; emblems have frames, patterns and outlined, smoothed pictures. All 98
builds legal. `docs/ACR-ARENA.md`.

**Way back.** Revert the PR: `ACR_GEN1_ARENA_COUNT` back to 12, the roster file back to one league.

## 2026-12-15: Rogue Arena co-op with 3-4 players on one PC (four-way split screen)

**Why.** Owner, 2026-12-15: "increase coop to 4 players and just multiply enemies to 4 for arena". Second step after
the run rules (entry below): the one-PC screens and fights.

**Now.**
- CO-OP menu: NEW ARENA PLAYERS < 2-4 > (left / right / A) sets how many the next NEW ARENA starts with. Online stays
  2 players (a 3-4 player run isn't offered there; NEW ARENA online always makes 2).
- Fights (main.c): players 3 and 4 are fighters 2 and 3 on controllers 3 and 4 (`pads[2]`, `pads[3]`, opened only
  for these fights by `pads_open_extra`, closed after), CLASSIC controls on players 1 / 2's CONTROLS layouts, no
  keyboard or SP-MODERN. `LOCAL_N()` is the number of local players; the input, latch, rumble and button arrays are 4
  long. The rung's opponents follow the players (`g_team1_from = humans`), AI from fighter `LOCAL_N()` up.
- Four-way split: P1 top left, P2 top right, P3 bottom left, P4 bottom right (3 players: the fourth pane stays dark);
  sound is player 1's; no second-monitor window. A destroyed player's view follows a teammate still up (their partner
  first, as before).
- Co-op starts spread a team 1000 apart along the start line (two players: the same -500 / +500 as before).
- The 3-4 player final duel is a free-for-all (`g_rogue_ffa`: one team each, the big-match ring start); the order the
  players went down (`g_down_at`) gives ranks 2-4 (`rogue_coop_ffa_over`); nobody left standing = fought again.
- Screens (rogue_coop.inc): PREPARATION P3 / P4 rows, players' colours (blue, red, green, yellow), the hub's text
  cards for 3-4 players, the ladder's 3-4 names a rank, "N AGAINST N" VS screen (bonus N against N + 1), the result,
  bonus prize, duel and cleared screens for every player, a missing-controller warning on the VS screen.
- `rogue.h`: `ROGUE_FIGHT_MAX` 9, `boons[4]`, `rogue_coop_fight_over(result, down_mask)`,
  `rogue_bonus_traits(traits[], n)`, `rogue_coop_ffa_over`, `rogue_set_pads`.
- Fix (from the 49 + 1 change): a co-op player's PREPARATION showed solo ranks (RANK 49) and "NO OPPONENT LEFT"; it
  now shows the co-op rank and the next rung's rivals.

**Checked.** Headless 640x480: a 4v4 fight on the four-way split, a 4v5 bonus round, the free-for-all start and its
ranks in the run file (`places = [1, 2, 3, 4]` with the autowin aid), the 4-player hub; a 2-player co-op fight still
splits in two. Not checked with real controllers 3 and 4 (headless has none). Pictures:
/mnt/project-files/screens/rogue-coop-4/.

**Way back.** Revert the commit; 3-4 player run files then don't load in the menus (2-player runs are unchanged).

## 2026-12-15: Players see each other's emblems online

**Why.** Owner, 2026-12-15: "could we make it so players can see each others custom emblems?" Until now an emblem
travelled by its id only (`u:user-001`, `s:3`), and online the other player's AC showed no emblem at all; a picture
of your own (GARAGE > EMBLEM > IMPORT) lives only on your PC, so the other PC couldn't have drawn it anyway.

**Now.**
- `src/net/acr_emblem_wire.{h,c}`: an emblem as a small picture to send. The disc's 64 x 64 emblems go exactly as
  they are (16 colours, about 1-2 KB); a picture of your own goes at 128 x 128, cut to 256 colours if it has more
  (logos 2-5 KB, a photo about 17 KB, never more than 24 KB). Unpacking checks every length (the bytes come from
  another PC). Test: `test_emblem_wire`.
- `emblem.c`: `emblem_wire_of` (your emblem packed) and `emblem_wire_texture` (another PC's picture as a 256 x 256
  texture, like every emblem).
- 1v1 links (hub, VERSUS, co-op, Rogue Arena co-op, missions together): `net_link` version 8. Once linked, each PC
  sends its emblem as a menu message (tag `E3 'E' 'M' 'B'`), again if you change it while linked. `net_link_msg_recv`
  keeps it out of the hub's, fights' and Rogue Arena's own messages. A build from before is refused at the
  handshake (different version), as with every protocol change.
- Big matches: `net_party` version 5. Each member names its emblem (length + check) in JOIN / ENTRY; the pictures go
  in EMBLEM packets of 1000 bytes, asked for at the end of SEAT / JOIN in the lobby, and with EMB_ASK during the match
  for whatever the lobby didn't finish (a short lobby). The match never waits for an emblem.
- `main.c` `net_emblems_tick` (every frame): sends yours, puts each other player's on their AC (`g_net_emblem`).
  AI and mission ACs are unchanged. Log line: "netplay: player N's emblem came (B bytes)".
- SYSTEM > SETTINGS > GRAPHICS > **PLAYERS' EMBLEMS**: SHOW (standard) / HIDE (other players' shoulders stay bare,
  as before). `player_emblems` in settings.toml. Looks only: both PCs stay in step whatever it says.
- Not covered: builds shared through the relay (COMMUNITY ARENA, build codes, ghosts) still carry the emblem by name
  only (docs/BUILDS.md), so a picture of your own doesn't show there.

**Checked.** Headless, two copies over 127.0.0.1: a hub VERSUS (host wearing disc emblem `s:3`, guest a picture of
its own the host doesn't have): each PC's intro close-up of the other's AC shows the other's emblem, desync report
"every part the same". A big match (2 players + 1 AI): both emblems arrive, no desync. All 57 tests pass.

**Way back.** Revert this change. Both protocol versions go back down (7 / 4), so both PCs must run the same build
either way; saves are untouched and an extra `player_emblems` line in settings.toml is ignored by older builds.
## 2026-12-15: ACR ARENA, our own ranked arena of 49 original ACs

**Why.** Owner, 2026-12-15: a new ranked arena full of original ACs, each with lore, paint and emblem (squads
share theirs), split into classes that each use one map and are built to use it, with prize money. All builds legal.

**Now.** Arena 11, "ACR ARENA" (hub ARENA > ACR ARENA): 7 classes x 7 ACs on Dark Warehouse, Scaffold Yard, Snow
Bunkers, Night City, Ocean Platform, Pillar Hall and Lunar Base. Roster in `data/arena/acr-arena.txt` (built in),
checked by `tools/arena/acr_arena_check.py`; emblems drawn in `emblem.c`. Details and the full roster:
`docs/ACR-ARENA.md`.

**Way back.** Revert the PR. `ACR_GEN1_ARENA_COUNT` goes back to 11; saves with the new ladder still load (an
older build skips arena 11).
## 2026-12-15: Rogue Arena co-op rules for up to 4 players

**Why.** Owner, 2026-12-15: "increase coop to 4 players and just multiply enemies to 4 for arena". This step is the
run's rules only; the screens and fights still start 2-player runs until the 4-player split screen lands.

**Now.**
- `acr_gen1_coop`: `players` (2-4, `ACR_GEN1_COOP_PLAYERS` is now the most, 4). Each rung holds one opponent a player
  (`pair[rung][0 .. players-1]`), drawn on the same curve (`acr_gen1_rogue_lineup_pairs(w, seed, per, out)`, rows of
  4; two players keep the same seed stream, so their ladders are unchanged). Ghost teams, the stash (4 owners), the
  stash lock (held against every other player) and the rejoin follow the count.
- Bonus rounds: one opponent more than the players (`acr_gen1_coop_bonus_foes` fills `players + 1`).
- `acr_gen1_coop_won(c, down_mask)` (bit p = player p destroyed) replaces `(c, down0, down1)`.
- The final duel with 3-4 players is a free-for-all: `acr_gen1_coop_duel_order(c, order)` (winner first, then the
  last one down) sets `place[]`; `acr_gen1_coop_rank` gives 1-4. `acr_gen1_coop_duel(c, winner)` still works.
- Run file: `players` (missing = 2, so older runs load), `places` once cleared, `p3_` / `p4_` keys, the ladder list
  `3 * players` values a rank. Online state: garages 1-4, `hold1`-`hold4`.
- Online co-op stays 2 players: a 3-4 player run isn't offered there.
- Tests: `test_four` in `tests/test_gen1_coop.c` (76 different opponents, rejoin mask, lock, bonus 5, ghosts, the
  free-for-all ranks, file and online round trips). The made-up roster array is 160 long (still filled to 80).

**Way back.** Revert the commit; run files written by it with `players = 2` read the same in the older build.

## 2026-12-15: Rogue Arena bonus rounds and their upgrades

**Why.** Owner, 2026-12-15: bonus rounds after ranks 40, 30, 20 and 10, "1player vs 2 AI. in coop it would be 2
players vs 3 AIs", losing doesn't count against progress; prizes that last the whole run, "players don't pick
prizes, but ones that fit their build are given", "all prizes are stackable", and "slightly worse upgrades first at
ranks 30 and 40".

**Now.**
- `src/gen1/acr_gen1_boon.{h,c}` (new): 12 upgrades. Milder tier (after ranks 40, 30): IMPACT +1 (gun impact +6,
  about one stagger level), FCS UPGRADE (locks faster, +1 missile lock), AMMO +50%, ENERGY RECHARGE +50%, FIRE RATE
  +15%, BOOSTER +30%, MISSILES +1 (one more a volley, no round for it). Strong tier (after 20, 10): UNLIMITED ENERGY,
  FIRE RATE +50%, BOOSTER X2 (the per-tick speed cap x3), DOUBLE AMMO, BLADE BEAM (every slash, any blade). Drawn
  from the run's seed among those that fit the build (`acr_gen1_boon_traits`); unlimited energy and the blade beam
  only once, the rest stack.
- Engine hooks: `acr_gen1_ac_def.full_energy` (sim energy: the bar stays full), `acr_gen1_weapon.free_missiles`
  (missile volley: the extra ones cost no ammo), `acr_gen1_fighter.blade_wave` (`blade_wave` in battle.c). The rest
  are stat edits before the fight (`acr_gen1_boon_def` / `_weapon`, main.c `ROGUE_BOONS`).
- Rules (`acr_gen1_rogue.{h,c}`): `acr_gen1_rogue_bonus_at` (every slots / 5 ranks: solo 40/30/20/10, co-op
  16/12/8/4), `_bonus_due`, `_bonus_foes` (arena opponents not on the ladder, near the next 5 rungs' difficulty),
  `_bonus_over`. Run file keys `bonus_done`, `boons`; a Retry starts them over. Co-op (`acr_gen1_coop.{h,c}`):
  `bonus_done`, each player's `pN_boons` / `pN_boon_last`; a new AC after being destroyed keeps them.
- Solo screens (`rogue.c`, `rogue_prep.inc`): after the +P notice a BONUS ROUND pop-up (FIGHT NOW / PREPARE FIRST /
  SKIP IT), the fight (`rogue_fight.fighters` 3, `bonus`), then BONUS ROUND WON / LOST naming the upgrade. The hub
  lists the upgrades held. Co-op (`rogue_coop.inc`): a BONUS ROUND pop-up after the prize screens, then the hub's
  NEXT BATTLE / READY is the bonus round (2 against 3, `fighters` 5); the pop-up after names each player's upgrade.
- main.c: `rogue_fight` holds 5 ACs (`ROGUE_FIGHT_MAX`); `g_team1_from` (1 for a solo bonus round: the player
  against fighters 1 and 2); the AI loop flies fighter 2 in a solo bonus round; `rogue_bonus_traits` before the
  result.
- Tests: `test_gen1_rogue` `test_bonus`.

**Not checked on screen:** co-op bonus rounds (one PC or online). Solo: pop-up, the 3-AC fight and the prize pop-up
seen headless (`/mnt/project-files/screens/rogue-bonus/`).

**Way back.** Revert this change. Run files keep two extra keys the old build ignores.

## 2026-12-15: Missions: an intro for every mission, enemy AC voice lines, AC pairs and squads (C39-C43), more unit kinds

**Why.** Owner, 2026-12-14/15: "missions need intros and transitions too. it's just so boring and repetitive to get
same thing every time", "enemy AC's in missions should get their own intros and voice lines", "let's add more AC
squads of 3 and AC pairs for players to encounter", "we need more enemy variety and mission variety".

**Now.**
- Three new camera intros beside C38's battle intro (`intro = "recon"` / `"insert"` / `"rival"` / `"none"`), each
  with its own way in from black (static, shutters, a red wipe). A mission file with no `intro` gets one picked
  (`acr_gen1_custom_intro`): rival with enemy AC units, battle with allies, else insert / recon by turns. Drop and
  squad missions keep theirs. Details in `docs/missions/CUSTOM.md`.
- The rival intro shows the lead enemy AC close up with its AC and pilot names and a line from the pilot; in the
  fight, enemy AC pilots speak in the radio box (opening, hurt, downed, a teammate lost, a taunt when you're low).
- New missions C39 Twin Fangs (pair), C40 Crossfire Trio (squad), C41 Hunter Pair (pair + MTs), C42 Two Squads
  (two trios, the second as a wave), C43 Bridge Duel (pair on the causeway); each its own build and paint.
- C9, C11, C13, C18, C23, C29 swap some of their MTs for other discs' units (tanks, spider MTs, siege MTs, moth
  snipers, energy MTs, AC1 walkers).
- Headless: every new style seen on screen, C39-C43 and the six changed missions won with
  `ACR_UNITS_DOWN_EVERY`, `test_gen1_mspec` checks the picks.

**Way back.** Revert this PR. Only the automatic intros: make `acr_gen1_custom_intro` return `c->battle_intro`
when set and 0 otherwise. Only the voice lines: drop the `g_voice` block in `main.c`'s fight loop.

## 2026-12-15: Rogue Arena's solo ladder back to 49 + 1 (50 ranks)

**Why.** Owner, 2026-12-15: "let's increase it back up to 50 like it originally had". AC1Recomp's run (where Rogue
Arena comes from) is 49 opponents + the player; ACR had cut it to 19 + 1 on 2026-11-19.

**Now.**
- `acr_gen1_rogue.h`: `ACR_GEN1_ROGUE_SLOTS` 50 (was 20). The player starts at rank 50. The ladder rules are
  AC1Recomp's again: KARASAWA users only in the top 25, Human PLUS users in the top 20, the strictly ordered top 21
  (`k_solo_tops` in `acr_gen1_rogue.c`; they were 10 / 8 / 8). Belts (11) now span about five ranks each.
- **Co-op is unchanged: 19 pairs.** It has its own size now, `ACR_GEN1_COOP_RUNGS` 20 (`acr_gen1_coop.{h,c}`,
  `rogue_coop.inc` `CSLOTS`, `k_coop_tops` 10 / 8 / 8). Co-op's files and online messages are the same as before.
  After the last pair, co-op still goes straight to the duel (`acr_gen1_coop_won` closes each side's prizes, which
  the solo top used to do).
- Old solo runs (20-rung files) still load: their 19 opponents become ranks 19-1, the player keeps their rank (and
  every count of wins, shop batches and re-rolls moves up by 30), and ranks 49-20 are drawn from the run's seed
  (`acr_gen1_rogue_read` sets `widen_pending`, `acr_gen1_rogue_widen` fills them; `rogue.c` `load_run`). The next
  save writes a 50-rung file.
- LADDER screen (`rogue_prep.inc` `ladder_list`): shows 20 ranks at a time at the old row size (4:3 / 480p), opens
  with you near the bottom; up / down scroll a rank, left / right a page, ^ / v marks when there is more.
- Texts: "49 RIVALS", "RETRY: THE SAME 49", victory lines that named a top N now fit the 50 ladder (top 25 / 20 /
  15 / 10 / 5).
- Tests: `test_gen1_rogue` (top 25 / 20 rules, a 20-rung file widened), `test_gen1_coop` on the co-op size.

**Way back.** Revert this change. A run saved as 50 rungs won't load on the old build (the Rogue Arena then offers
NEW ARENA); a run from before this change loads on either.

## 2026-12-15: Missions: stuck enemies moved out of walls, most clocks dropped, enemies in packs, "heavy MT"

**Why.** Owner, 2026-12-14: "drop timer from most missions, and group enemies closer together. many enemies are
spawning inside of walls or structures and can't be defeated to end missions." and "AC-brain MT's should just be
reclassified as MT's".

**Now.**
- Spawn check (`acr_gen1_battle.c` "Units put inside the map", our mission files only, placements 50 on: the
  `add` / `unit` / `ac_unit` lines; the disc's own placements are left alone). A unit is stuck when every way out
  of its body is shut within 2,500, a floor runs through its body, it is under the top of something with no
  ceiling between and most ways shut, or a wall runs through its body. It is moved to the nearest open floor on
  rings round its spot (up to 9,000 away, inside the `fence`); with none it is taken out quietly and counts as
  destroyed, so "destroy all" still ends. Checked when it appears and again every 64 ticks (one unit a tick).
  Headless over all 34 missions: 7 stuck units in C5, C7, C11, C27, C30, C37 (two). `ACR_MISSION_WATCH_UNITS=1`
  logs `spawn fix:` lines. New `acr_gen1_stage_above` (the nearest flat polygon over a point, and its facing).
- Clocks: only C10, C20 and C37 keep 8:00 (the jobs that are a race); the rest (C38 Dune War too) have none, and their briefings no
  longer say "Finish within eight minutes" / "Time limit: 8:00".
- Packs: C7, C9-C11, C14-C16, C18, C20, C23, C27-C32 had their `add` / `unit` lines regrouped into packs of 3-4
  (k-means), each pack within 1,800 of its middle, the packs pulled 35% toward the enemies' middle (kept 5,000
  off `start_at`), heights put on the floor there (the game's probe). C33's arcade line and the hand-placed missions
  (C5, C12, C19, C22, C25, C34-C37) are as they were.
- "AC-bodied unit" is now "heavy MT" in every briefing, and the roster's "Heavy MT (AC brain)" / "Guard MT (AC
  brain)" / "Gate attacker (AC brain)" are "Heavy MT" / "Guard MT" / "Gate attacker MT". They still play our
  heavy-walker AI.

**Way back.** Revert this PR. Only the spawn check: drop the two loops at the top of `units_step`. Only the
clocks or packs: `git show <merge>^1:data/missions/acr/<file>` has each file as it was.

## 2026-12-14: C38 Dune War, a big battle on AC1's dunes, with its own battle intro

**Why.** Owner, 2026-12-14: "missions need intros and transitions too. it's just so boring and repetitive to get
same thing every time", and of the big desert map (AC1 map 136, C23 Dune Gang's, whose units stand up to 20,000
apart): "enemies are far too spread out. let's repurpose that stage for some kind of big battle".

**Now.**
- New mission C38 Dune War (`data/missions/acr/c38-dune-war.toml`, Murakumo job against Chrome, 50,000 + 1,500 a
  kill): your side's line (4 AC units, 6 light MTs) against a packed enemy force (4 AC units, 6 light and 3 heavy
  MTs, 2 hover gunships, all within about 4,500 of one spot 10,000 north of you), then a second wave of 6 MTs out
  of the haze. C23 Dune Gang is unchanged.
- New mission file key `intro = "battle"` (`mission_intro.{h,c}` `battle_intro_*`, `main.c` `g_bintro`): 11 s, its
  own shots (none of the squad intro's or the arena's): up beside the gap between the forces with the mission's
  name; low in front of the enemy force (ENEMY FORCES plate: AC / MT / AIR counts, MORE INBOUND for held waves);
  behind your line (ALLIED FORCES plate); then your AC ground boosting in from 3,600 behind your start, easing
  into the fight camera. The units' AI runs through it (the lines close, the first shots fly); you're held out of
  sight until your run, so nothing hits you. The mission clock and controls start at its end; A skips (you're put
  on your start). GRAPHICS > FIGHT INTRO off skips it. Not online.

**Way back.** Delete the C38 file (and the count in `tests/test_gen1_mspec.c`); for the intro, revert this
change's `battle_intro` lines in `acr_gen1_custom.{h,c}`, `acr_gen1_missions.h`, `missions.{h,c}`,
`mission_intro.{h,c}` and `main.c` (`g_bintro`).

## 2026-12-14: [Gen2] Windows: import disc images over 2 GB (the Armored Core 2 ISO)

**Why.** On Windows, RE-IMPORT DISC with the AC2 ISO said "THE DISC COULD NOT BE IMPORTED" and acr-import.exe
called the image empty: `tools/acr_import/acr_disc.c` used `fseek`/`ftell` with `long`, which is 32 bits on Windows,
so any image over 2 GB failed. Android and Linux (64-bit `long`) were never affected.

**Now.** The disc reader uses `_fseeki64`/`_ftelli64` on Windows. Every platform otherwise reads discs as before.

**Way back.** Revert the `DISC_*` macros in `acr_disc.c`.
## 2026-12-14: [Gen2] B1 fixes: your AC2 AC jumps and rises, stands still, blends its poses, less bright

**Why.** Owner's test of B1 (Windows Gen 2 build, 2026-12-14): "parts look too bright. idle animation has the
unit panning left and right which it shouldn't. also vertical boost doesn't work or jump. animations feel wrong".

**Now.** Behind `ACR_GEN2` only:
- **Jump and rise.** An AC2 body (yours, and the Gen 2 opponents') could not leave the ground on a stage: Gen 1's
  own rules still took the AC as walking and put it back on the floor each step, and once that pulled it down
  more than 1 m the link started the body afresh, so it squatted again and again. The link now marks the Gen 1
  AC as in the air while the AC2 body is off the ground (`acr_gen2_link.c`), so the jump, holding the booster to
  rise, and the landing work as AC2's. New check in `tests/test_gen2_link.c` (fails without the fix).
- **Standing.** AC2 stands in motion 0, a still stance (state 0, `0x13b8f8`). Motion 47, the swaying "idle loop"
  that turned the core about 20 degrees side to side, is AC2's state 2: it starts only after 1,800 frames
  (30 s) standing untouched (`0x13b938`). Both are now so.
- **Animations.** AC2 eases every change of motion in (`0x127c10`: each frame k of n the pose moves k / n of the
  way); ACR snapped from pose to pose, which the one-frame boost, turn and jump poses made jerky. Now blended
  with AC2's lengths from the state entry code: stand and turn 120 frames, walk, slide and jump squat 20,
  blade 60, blade recovery 500, overboost 300 (boost lean and jump poses use tuning values not yet read: 20).
- **Brightness.** Textured AC2 parts were lit from the import's grey material (0.6, a viewer's tint), 1.2x the
  neutral 128 that Gen 1's parts use; now 128, as Gen 1's.

No re-import needed. Gen 1 plays as before; with `ACR_GEN2` off nothing changes.

**Checked.** Builds with and without `ACR_GEN2`, no new warnings; all 58 tests pass. The jump was reproduced
and fixed in a test harness on the AC2 arena 150 collision with the Gen 1 rules run alongside (every imported
AC2 build). Not checked in the running game (no Master of Arena import in the cloud) or on a device.

**Way back.** `git revert -m 1 <this PR's merge commit>`.

## 2026-12-14: [Gen2] Phase B step B1: fly an AC2 AC yourself in GEN 2 TEST

**Why.** Phase B plan (owner approved the order, 2026-12-14): step B1 lets the player pilot a ready-made Armored
Core 2 AC in GARAGE > GEN 2 TEST, with AC2's button layout, an overboost button and an AC2-style HUD.

**Now.** Behind `ACR_GEN2` only:
- SYSTEM > SETTINGS > TEST OPPONENT has a new row, GEN 2 PILOT: GEN 2 GARAGE AC (the standard: the AC you built
  in GEN 2 GARAGE, or the test AC while there is none), YOUR AC (your Gen 1 AC), or any AC2 AC of the import's list. In GEN 2 TEST you then fly that AC2 AC: it moves by AC2's rules (its own
  `acr_gen2_link`), fights with its own AC2 weapons, takes hits with its own AP, defence, stability and heat,
  locks with its own FCS, pays energy weapons from its AC2 bar, and is drawn as its AC2 model. The opponent is
  the GEN 2 OPPONENT as before, so a mirror match works (`gen2_ac_load_pilot`: the player's own copy).
- Buttons: AC2's own default layout, read from the disc (SLUS_200.14 0x25c190: D-pad move and turn, L1 / R1
  strafe, L2 / R2 look, cross boost, square fire, triangle weapon change, circle blade, R3 over boost, L3
  extension). It is ACR's CLASSIC pad layout plus **R3 = OVER BOOST** (L3 with DUAL ANALOG, where R3 levels
  the sight; F12 on a keyboard). While flying an AC2 AC, R3 no longer levels the sight on CLASSIC.
- HUD: AP and its bar top centre (enemy AP under it), heat gauge and the AC2 energy bar (red zone, CHARGING)
  bottom centre, OVER BOOST while it charges or burns, speed in km/h bottom left. A first layout from AC2's
  look: AC2's own HUD positions are still to be measured.
- One player, offline only; leaving to the garage gives you your own AC back.

No re-import needed. Gen 1 plays as before; with `ACR_GEN2` off nothing changes.

**Checked.** Builds with and without `ACR_GEN2`, no new warnings; all 58 tests pass. Not checked: in the running
game (the cloud has no Master of Arena import) or on a device.

**Way back.** `git revert -m 1 <this PR's merge commit>`.

## 2026-12-14: [Gen2] Windows Gen 2 test build (CI artifact only)

**Why.** The owner wanted to test Gen 2 on PC; CI only built the Android Gen 2 app.

**Now.**
- The build matrix has a `windows-x64-gen2` row (`-DACR_GEN2=ON`): workflow artifact
  `armored-corer-windows-x64-gen2` (Actions > the run > Artifacts). It makes no `update-*` pack, so neither
  desktop-latest nor a numbered release can pick it up, and it skips the updater self-test.
- A Gen 2 PC build never updates itself: SYSTEM > SETTINGS > UPDATES says to get a newer one from Actions
  (`update.c`, like the Android Gen 2 app). Unzipped into its own folder it keeps its own import and saves
  (`import` and portable `saves` next to the game; the first start copies the per-user saves in, as any portable copy does).

**Way back.** Remove the matrix row and the two `ACR_GEN2` checks in `update.c`. Normal builds don't change.

## 2026-12-14: [Gen2] AC2 arena stages use AC2's own wall / floor / water classes

**Why.** Gen 2 project leftover from PR #391: AC2 stage collision classes were still unresolved, so AC2 stages used
ACR's stand-in rule (steeper than 45 degrees = wall).

**Now.** Found in SLUS_200.14 (docs/research/gen2-stages.md "Collision classes"): a polygon's first corner says
wall (+8 = 0xff), floor (+0xa = 0xff) or both; floors with surface bit 0 are water surfaces units go through; the
rest units pass through. Shots hit every polygon.
- acr-import (`acr_stages_ac2.c`) writes each AC2 stage's classes into `collision.obj` as `g ac2-...` lines.
- The stage code (`acr_gen1_stage.c`) uses that class instead of the slope for floors, ceilings and wall pushes
  when a polygon has one. Only AC2 exports have these lines (AC2 stages load in `ACR_GEN2` builds only), so Gen 1
  stages are unchanged.
- In play: 155's and 157's shallow water is waded through to the floor (it was a solid floor), 151's sea is no
  longer a floor (fall in and you leave the arena's area), and level ledges the disc calls walls no longer catch an
  AC; steep slopes the disc calls floors count as floor.

Needs RE-IMPORT DISC for AC2.

**Checked.** All 57 tests pass (`test_gen1_stage` has new checks); acr-import on the split AC2 files writes the
classes for all 8 stages and both starts of each still stand on a floor. Not checked: on a device.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Older imports (no `g` lines) keep the slope rule.

## 2026-12-14: [Gen2] GEN 2 GARAGE: build AC2 ACs from AC2's whole shop, by AC2's rules (Phase B step B2)

**Why.** Gen 2 Phase B step B2 (owner approved the Phase B order): build, save and load AC2 ACs from AC2's full
parts list, with AC2's fitting rules, Gen 2 saves kept apart from Gen 1's. Gen 2 builds only (`ACR_GEN2`).

**Now.**
- acr-import (AC2 disc) also writes `gen2/ac2/shop.toml` (all 202 shop parts with their records and weapon rows)
  and `gen2/ac2/src/` (the disc files ACs are built from, ~110 MB); `acr_ac2_assemble` builds any AC from them with
  the code that builds GEN 2 TEST's ACs (`build.toml` now carries the AC's `option_mask`).
- `src/gen2/acr_gen2_garage.c`: the shop list, AC2's sortie check (incomplete, overweight, arms overweight, energy)
  and fitting rules (booster on caterpillar / hover legs, weapon arms, two-slot back units, option slots), buy /
  sell, and the Gen 2 save file. Rules and evidence: `docs/research/gen2-garage.md`.
- GARAGE > GEN 2 GARAGE (`gen2_garage.c`): ASSEMBLY, OPTIONAL PARTS, SHOP, AC DATA (four stored ACs, EVERY PART
  test switch, NEW GEN 2 GARAGE). Saved as `gen2-garage.toml` in the save folder (moves with SAVE LOCATION); the
  AC is built into `gen2/garage-ac/` for GEN 2 TEST (`gen2_garage_active_dir`, `gen2_ac_load_dir`). One player,
  not in split screen or online yet. The GARAGE column has up to 10 rows in Gen 2 builds.

**Checked.** New `test_gen2_garage` (24 real parts: every rule, the shop, the save file there and back) passes; a
custom AC (caterpillar legs, weapon arms, a two-slot unit, inside, extension, two options) built from a cloud import
of the AC2 disc in 53 ms and read back by `acr_gen2_acfile_parse`. The game builds with `ACR_GEN2=ON`. Not
owner-played; the screen wasn't seen running (no GL in the cloud).

**Way back.** `git revert -m 1 <this PR's merge commit>`; imports keep the extra files (delete `gen2/ac2/src`).

## 2026-12-14: [Gen2] Feel pass, part 1: AC2 energy weapons and reloads

**Why.** Roadmap step 5 (feel pass): compare the Gen 2 AI opponents with Armored Core 2's code and fix what
doesn't match (docs/research/gen2-feel-pass.md).

**Now.** Behind `ACR_GEN2`, for Gen 2 opponents only:
- Damage and heat rates checked: AC2's arena uses the VS rates (x 3.6 damage, x 2.6 heat), which Gen 2
  opponents already had. Named as the arena's now, with the story rates beside them for later.
- Their energy weapons (KARASAWA-MK2, pulse and plasma rifles, back energy cannons) pay from the AC2 energy bar
  by AC2's rule; before, they never used any energy. The AI reads the AC2 bar too.
- Their weapons refire by AC2's reload in frames, not rounded to whole steps (machine guns were up to 10 % off).

No re-import needed. Gen 1 plays as before.

**Checked.** Builds with and without `ACR_GEN2`; all 57 tests pass, with new checks in `test_gen1_battle`
(energy shots from the AC2 bar, reload rates over 22 seconds, story and arena heat) and `test_gen2_link`.
Not checked: on a device.

**Way back.** `git revert -m 1 <this PR's merge commit>`.

## 2026-12-14: C35 down to 6 raiders (attack group + RESERVE group); AC units' sounds, barrels and smooth movement

**Why.** Owner, on C35 Raider Waves: "Mission is still too hard. I noticed enemies shot sounds changed. I switched my
weapon to a pulse rifle and their shots sound the same as mine. Let's reduce enemy count to 6, two groups of 3. One
group engages while the other 3 sit back and occasionally fire missiles off until the first group is beat"; "Also
these ACs movement seem really jittery and look like they're glitching"; "Bullets fired aren't coming from the
barrel of their weapon either".

**Now.**
- C35 (`data/missions/acr/c35-thirty-acs.toml`): 3 allies as before; raiders A1-A3 (group 2: RUSH, BALANCED,
  FLANK) attack, B1-B3 (group 3) are RESERVE; the three `wave` lines are gone; briefing says AC x6 (2 groups).
- New tactic RESERVE (`acr_gen1_battle.c` "AC units", `acu_held` / `acu_tactic_now`): while any AC unit of its
  side with another tactic stands it keeps 6,000-8,500 off, holds its hand weapon and fires its back weapon every
  `ACU_RESERVE_WAIT` 260 + up to 120 ticks; after that it plays BALANCED.
- Sounds (`sfx.c unit_fire_sound`): a unit's shot used to take fighter 0's weapon in the same slot, so every unit
  sounded like the player's gun. AC units' shots now carry their kind (`shot.weapon` = `ACR_GEN1_OWPN_*`): MG,
  rifle, laser (energy), heavy gun (cannon), missile; enemy-AC units use their record's weapon; others a rifle
  (laser if energy). `fx.c`: AC units' energy shots drawn as energy.
- Barrels: `join_acu_lines` measures the hand and right back weapon's tip on the build's standing model (as
  `net_weapon_muzzles`) into `a_hand_mz` / `a_back_mz`; `acu_muzzle` fires from there (before: the front of the
  body, 2/3 up).
- Jitter: `draw_acus` eased position by the wall clock's tick fraction, unrelated to when the battle stepped, so AC
  units were drawn back and forth by up to a step each frame; facing wasn't eased and new animations started in one
  frame. Now eased by the unit's own step clock (facing too) and a 200 ms blend into a new animation. The sim also
  hopped on every small wall/slope trim and 4-12% a think: a wall hop now needs the step cut under half, random hops
  2-6%.

**Checked.** All 57 test programs pass; `test_gen1_mspec`: C35 parses as 9 AC units (2 RESERVE, no waves); a RESERVE
unit beside a standing rusher fires only missiles (2-8 in 30 s) and stays over 5,000 off, then once the rusher is
down closes in under 4,600 and fires its MG (shots tagged MG). Headless C35 logs barrels for all 9 (hand 40,128,24).
Not owner-played.

**Way back.** `git revert -m 1 <this PR's merge commit>` (C35 back to 16 raiders in waves; units' shots sound like
fighter 0's weapon again; old muzzle, drawing and hops).

## 2026-12-14: AC units' hits stun as a fighter's (no stun from WG-MGA1)

**Why.** Owner: "I noticed ac bodied acs have a really heavy stun on their weapons". An AC unit's hand and back
weapon impact went through the same percent scaling as its attack (`squad_damage`), whose floor is 1: WG-MGA1,
impact 0 on the disc (no stun at all from a fighter carrying it), stunned on every bullet, and the MG's bursts kept
you stunned.

**Now.** `demo_units.c join_acu_lines`: the impact is the part's own, as a squad fighter's (WG-MGA1 0, WM-S40/2 and
WM-S60/4 12, WM-MVG404 23). The attack is still x `squad_damage` %. Docs: `docs/missions/CUSTOM.md`.

**Checked.** All 57 test programs pass; `test_gen1_mspec`: an AC unit's machine gun with impact 0 hits you and never
staggers you, the same gun with impact 40 does. Headless C34 logs hand impact 0, back 12 / 23.

**Way back.** `git revert -m 1 <this PR's merge commit>` (the impacts go back to the part's x `squad_damage` %,
at least 1).

## 2026-12-13: Mission progression: each client offers its next few jobs

**Why.** Owner: "Sort missions so there's some progression. Only show a few at a time from each client".

**Now.** In the ARMORED CORE [R] folder each client (Murakumo, Chrome, the Nest) lists its jobs easiest first and
offers only its next 3 not cleared yet (`ACR_GEN1_MISSIONS_OPEN_PER_CLIENT`); clearing one brings the next. Order:
the new optional `step` key, then reward, then id. Cleared jobs stay listed (after that client's open ones) to fly
again; `needs` teasers (SIGNAL LOST) still show; missions this import can't fly are left out. The list header
says how many jobs are held back ("+N LATER"). Other folders are unchanged. `ACR_MISSIONS_ALL=1` shows everything.
Code: `acr_gen1_missions_progress` (src/gen1/acr_gen1_missions.c), `progress_rows` in src/platform/sdl3/missions.c.

**Way back.** Revert this PR (PR 412, merge commit 7244811); or for one build, `progress_rows` returning `n` shows all.

## 2026-12-13: Raven's Nest is neutral; three sides (factions)

**Why.** Owner: "Actually, I think the NEST should remain neutral and cut from the factions. Instead we will just
keep it 3 way with independent".

**Now.** The ALLEGIANCE page offers Murakumo, Chrome and Independent (three full-width cards). A save sworn to
"nest" reads as no side, so the page asks again. Nest jobs (C23, C35) stay in the list as a client's jobs outside
the war: no war bonus (`acr_faction_pay`), no Nest line on the standings or the war board (which now says the Nest
is neutral). Relay: `side=nest` is refused, `client=nest` still allowed, `/v1/war` no longer sends `nest_jobs`.
New `acr_faction_pickable`. Docs: docs/FACTIONS.md.

**Way back.** Revert this PR (PR 406, merge commit fe02709). Saves written in between hold no "nest" side, so nothing in
them needs fixing; relay results stored in between have no `nest` side either.
## 2026-12-13: Uplink Hack versus: players attack the uplink (VS C36)

**Why.** Owner picked "Both from the start" for who attacks the uplink: the AI waves and other players.

**Now.** C36 has `side_b_at` (the deck's west end), so a big match offers VS C36 (2-8 players, built on PR 409's
versus missions): side B fights beside Murakumo's units and wins when the hack is stopped (truck destroyed, every
defender down, or the clock out). Side B's HUD reads the bar the other way (STOP THE HACK in red while it climbs,
STALLED when it doesn't) and its end words are HACK STOPPED / HACK COMPLETED. Solo and co-op C36 are unchanged.

**Way back.** Revert this PR; or drop the `side_b_at` line from `c36-uplink-murakumo.toml` to stop offering VS C36.

## 2026-12-13: C35 cut to 16 raiders in 4 waves of 4 (Raider Waves)

**Why.** Owner: "30 ACs mission is crazy, let's do it in 4 waves of 4 and reduce total to 16".

**Now.** C35 is "Raider Waves": 16 raider ACs, 4 at the start and three `wave` lines of 4 (each comes in once the
one before is down, from alternating sides); your allies cut from 5 to 3, so your side is 4 too. At most 8 ACs at
once (was 30). `squad_ap` 60 / `squad_damage` 50 (was 40 / 35). Briefing pages say so. The 30-AC limit itself
stays (tested with a made-up file in `test_gen1_mspec`).

**Way back.** Revert the PR: `data/missions/acr/c35-thirty-acs.toml` and the C35 checks in `tests/test_gen1_mspec.c`.

## 2026-12-13: Versus missions in big matches (big matches, step 5b)

**Why.** Owner: "Or versus missions with squads of up to 3 or 4" "Per side". The Uplink Hack players-vs-players
version builds on it.

**Now.**
- Mission key `side_b_at = [x, y, z, facing]`: the second side's start. Such a mission is also offered in
  NETWORK > HOST > BIG MATCH > MODE as `VS <id>`, 2-8 players. `--party-versus` on the command line.
- Seat k on side k % 2; side A flies the mission from `start_at`, side B starts at `side_b_at` with the mission's
  enemies and wins when side A fails. End words per side (co-op big-match missions get theirs too).
- `net_party` version 4 (versus flag in SEAT): older copies can't join newer hosts.
- C35 Thirty ACs gets `side_b_at = [0, 0, -8000, 0]`.

**Way back.** Revert the PR. Only C35 out of the VS list: delete its `side_b_at` line. docs/BIG-MATCHES.md step 5b.

## 2026-12-13: Uplink Hack team missions (C36) and the first resource-centre raid (C37)

**Why.** Owner: "A team has to protect a hacker who is looking up assets and locations to unlock more missions.
Success allows the team to attack resource centers." Plan doc: https://claude.ai/artifact/Drnqt4wZ8MyTDbNKZKtDbE.

**Now.**
- Mission files take `uplink = [x, z, radius, seconds]` and `win = "uplink"`: the hack climbs only while a player
  (any team-0 fighter, so co-op partners too) is in the zone and no enemy is; allied units (the hacker) count for
  nobody. Radio lines at the start, 25 / 50 / 75%, when it stalls (contested / unguarded, again after 15 s of
  quiet) and at 100%. Spec condition `uplink_done`; runner state `run.uplink_*` (`acr_gen1_mspec.c` `uplink_tick`).
- HUD: an UPLINK bar under the compass (green hacking, amber CONTESTED, grey HOLD THE ZONE) and the zone's circle on
  the radar (an arc on the rim when it is out of range), `battle_hud.c`.
- Mission files take `needs = ["C36", ...]` (up to 4): the mission shows greyed with SIGNAL LOST until those are
  cleared on this save (`acr_gen1_mission_locked`); its briefing says which mission locates it.
- C36 Uplink: Murakumo (map 120, AC1's generator deck; Chrome job against Murakumo): guard the hacker's truck at
  the dome, 4:00 of holding, timed attacks at 0:45 / 1:50 (an AC team) / 3:00. C37 Raid: Murakumo Refinery (map
  109, AC1's fuel depot hall): destroy three fuel tanks; needs C36. Both need the AC1 disc imported.

**Way back.** Revert this PR. To keep the keys but drop the missions, delete
`data/missions/acr/c36-uplink-murakumo.toml` and `c37-raid-murakumo-refinery.toml` (and set the count in
`tests/test_gen1_mspec.c` back to 32). Saves are unchanged (the lock reads the cleared marks already kept).

## 2026-12-13: Team intro for matches bigger than 1v1

**Why.** Owner: "If matches are larger than 1v1 we should change how intros are done for each team".

**Now.**
- With more than two ACs the pre-fight intro shows teams: the card reads TEAM 1 VS TEAM 2 (or `12 ACS  4 TEAMS` /
  `FREE-FOR-ALL`), the close-ups frame the facing team and then your own team, and the plates list each team's
  pilots. docs/FIGHT-INTRO.md "Team intro".
- Online big matches (versus) now have the intro at all: the host's FIGHT INTRO goes to every PC in SEAT
  (net_party version 3: older copies can't join newer hosts).
- Big matches start each team together in a line across the ring instead of spread over its share of it.

**Way back.** Revert the PR. Only the spawn: the old `big_spawn` body (slot = team * per-team + member, spread
evenly round the ring). Only the online intro: drop `rules.intro_ms` in main.c's party start.

## 2026-12-13: No yellow opponent name at the top of the fight screen

**Why.** Owner: "We don't need the yellow text on screen with the enemy AC name or pilot name honestly", "It can
be removed altogether. It gets funky in missions".

**Now.** `main.c` no longer draws the yellow line at the top of fights (Arena / Rogue Arena: the opponent's AC
name; AC TEST: "OPPONENT: AI <preset>" and "AI VS AI"; Gen 2 test: the opponent pilot). The pre-fight intro card,
the mission squad intro's names and the green teammate names over allies are unchanged.

**Way back.** Revert this PR (it restores the `who` block before the mission radio in the fight HUD).

## 2026-12-12: Factions, stage 3: the war board, pay and Independents' rules

**Why.** Owner: players' results "will have an online standing that will show the current economy between the
... factions", "Independent will usually be pushed to support the losing factions", war affects pay, monthly
seasons from the new year, Independents get bigger rewards but higher repair and ammo costs. docs/FACTIONS.md.

**Now.**
- Relay: `GET /v1/war` (season, both corps' points, share and pay bonus, Nest jobs, last season's winner).
  Results carry `client` and `against` (new columns, added on first use). Monthly seasons from 2027-01; until
  then a PRESEASON trial counting from 2026-12-01.
- Game: `acr_faction_war_parse`, `acr_faction_pay`, `acr_faction_cost`, `acr_faction_war_aid`,
  `acr_faction_list_order_war` (`acr_gen1_faction.c`, tested in `test_gen1_missions`). MISSIONS fetches the board
  when it opens (at most every 5 minutes). Rewards in the list, the briefing and the report include the losing
  corp's bonus (Nest jobs the bigger bonus); Independents get +25% pay and +50% repair and ammo bills.
  Independents' lists put the losing corp's jobs first, marked WAR AID.
- MISSIONS folders: X opens the WAR BOARD.
- The list's requester column shows a side's short name (MURAKUMO, CHROME, NEST): the full name ran into the
  reward.

**Way back.** `git revert 2d8a124` (PR #402). Offline the game already plays without the board (no bonuses); the relay's new
columns are harmless. Only the numbers: `ACR_FACTION_INDEPENDENT_PAY` / `_COST` in `acr_gen1_faction.h`, the
points and bonus rules in `warBoard` (relay/worker.js).

## 2026-12-12: Factions, stage 2: mission results online and a STANDINGS page

**Why.** Owner: "I would also like the missions to have an online ranking of who's succeeding and who's not doing
so great". docs/FACTIONS.md.

**Now.**
- Relay: new table `results`, `POST /v1/results` and `GET /v1/results/<mission>`, with checks and daily limits.
  It deploys with main (relay-deploy.yml); the table is made on first use.
- Game: a result is queued after every mission shipped with the game when the pilot has a side
  (`src/platform/sdl3/results.c`, `results-queue.txt` in the pref folder), sent in the background, retried when
  offline. `missions_set_time` gives it the time taken. The save's player id is made on the first result if the
  save had none (as a first build upload does).
- MISSIONS: X on a mission opens STANDINGS (clear rate, by side, 10 fastest clears). The list's hint shows
  X: STANDINGS in place of TRIANGLE: READ ANY (Triangle still reads any briefing).

**Way back.** `git revert ddddd17` (PR #401). The relay keeps the `results` table (harmless; `DROP TABLE results` in the D1 console
removes it). Delete `results-queue.txt` from the pref folder to drop unsent results.

## 2026-12-12: Factions, stage 1: pick a side, missions sorted by side

**Why.** Owner: "When the game starts, I want players to pick a faction or an allegiance ... Murakumo, Chrome, or
the Nest, or they could be independent. And I would like for the game to sort missions". Plan and decisions:
docs/FACTIONS.md.

**Now.**
- New ALLEGIANCE page over the main menu the first time it opens on a save with no side (`allegiance.c`, hooked
  in `main.c` next to the NEW MAIL notice). The pick is saved as `allegiance = "..."` in the save's `[missions]`
  section.
- MISSIONS lists: a side colour tag before each requester, your side's jobs first, LEFT / RIGHT shows one client's
  jobs, the side line under MISSION REPORT (it replaces the Master of Arena note outside the MASTER OF ARENA
  folder). The page count moved next to the MISSION heading.
- Mission files: new optional key `against`. C23 Dune Gang and C35 Thirty ACs: requester Murakumo Millennium ->
  Raven's Nest.
- New `src/gen1/acr_gen1_faction.{h,c}` (also in the Xbox Makefile); tests in `test_gen1_missions`.
- Test aids `ACR_ALLEGIANCE=<side>|ask`.

**Way back.** `git revert 7e52172` (PR #400). Saves keep an `allegiance` line that older builds ignore. To undo only the two Nest
jobs, set their `requester` back to "Murakumo Millennium".

## 2026-12-12: Co-op missions in big matches (big matches, step 5)

**Why.** Owner: "I want to add coop or 2v2 missions" ... "squads of up to 3 or 4".

**Now.**
- NETWORK > HOST > BIG MATCH has a MODE row: VERSUS or one of our own missions; PLAYERS 2-4 for a mission.
  `--party-mission ID` does the same from the command line.
- A big match with a mission: every player on team 0 at the mission's start, the mission's squad, units and
  script as in a solo sortie, run by the host-run match. Flown once, nothing booked to the save.
- `net_party` packets are version 2 (the mission id in SEAT).
- docs/BIG-MATCHES.md: "Co-op missions in a big match (step 5)".

**Way back.** Revert this PR. Versus big matches and every offline mission are as before (the sortie-end code
only skips big matches).

## 2026-12-12: Big matches online: the 16-PC link and the match in the game (big matches, step 3b)

**Why.** Owner: "16 for real players" online. Step 3 built the host-run engine; this puts it in the game.

**Now.**
- New `src/platform/sdl3/net_party.{h,c}`: a UDP link for one host and up to 15 guests (port 7779): lobby,
  roster, refusals (other data / build, full, started), start, then the host-run packets.
- MULTIPLAYER > NETWORK: HOST gets a BIG MATCH part (ACS, TEAMS, STAGE, HOST A BIG MATCH), JOIN gets JOIN A BIG
  MATCH AT THIS ADDRESS (`net_menu.c`). `--party-host [port]` / `--party-join ADDR` (with `--party-acs N`,
  `--teams T`, `--stage N`) do the same from the command line. The BIG MATCH lobby lists the pilots; A starts it. Seat k flies fighter k, the AI fills the rest; quiet or departed guests are
  flown by the AI. Its own HUD lines (team that took the round, players left, desync / host lost).
- Arrays that held 2 per player now hold 16 where a big match reaches them: `g_options`, `g_net_paint(_on)`,
  the chase camera's per-view state, and `g_plus_ai` (was `[2]` and read past its end in `--big` fights).
- docs/BIG-MATCHES.md: "The big match link (step 3b)".

**Way back.** Revert this PR. 1v1 netplay (`net_link`, rollback) is untouched apart from the arrays above
growing; nothing starts a big match without the new command-line options.

## 2026-12-12: Host-run netplay for up to 16 players, engine part (big matches, step 3)

**Why.** Owner: "16 for real players" online ("4-5mbps upload is easy, let's do it"). Rollback and lockstep don't
hold up past a few players (docs/BIG-MATCHES.md).

**Now.**
- New `src/net/acr_hostrun.{h,c}` (in `acr_net`): the host runs the match and sends the pads it used; guests run
  the same match and guess ahead to show their own controls at once; players who leave are flown by the AI.
  No sockets yet: the NETWORK screen and the link come in the next PR.
- New `acr_gen1_match_rules.human_mask`: the fighters flown by players' controls (0 = the old rule, so every
  existing mode plays as before).
- New test `tests/test_hostrun.c` (about a minute): 2-16 machines over simulated links, all end in step.

**Way back.** Revert this PR. Nothing in the game uses the new mode yet.

## 2026-12-12: The fight engine holds 16 ACs on up to 16 teams (big matches, step 2)

**Why.** Owner: "Increase player count to 16 for real players". The engine first; the online mode for 16 players
comes next (docs/BIG-MATCHES.md).

**Now.**
- `ACR_GEN1_MAX_FIGHTERS` 4 -> 16, new `ACR_GEN1_MAX_TEAMS` 16: a fighter's team is `team % 16` (was `& 1`).
- New `acr_gen1_battle_winner` (any number of teams: last team standing, time up the most AP) and
  `acr_gen1_battle_teams`; `acr_gen1_battle_result` now reads through it (same answers with two teams; the tests
  check both).
- A blast's `fmask` is 16 bits; `acr_gen1_match_rules.ai_mask` is 16 bits.
- Lockstep stays a 2-4 machine mode (`ACR_LS_PLAYERS` 4, was `ACR_GEN1_MAX_FIGHTERS`). Replays take up to 16 tracks.
- `main.c`: the per-fighter tables that started at `{ -1, -1, -1, -1 }` are set by `fighters_arrays_init`; the
  computer ACs' builds are `parts_ai[14]`; the Rogue / Arena fight tables (4 ACs) are read for 4 only.
- Test aid `--big N [--teams T]`: N ACs of your build on T teams in a ring, the rest AI (docs/BIG-MATCHES.md).

**Way back.** Revert this PR. Nothing a player has saved changes; replays and online matches with 2-4 ACs play as
before.

## 2026-12-12: Missions take 30 AC units; C35 Thirty ACs (big battles, step 1)

**Why.** Owner: "Can we get huge matches into our game like 30 players", then "Increase player count to 16 for
real players and 30 for in mission". Step 1 of the plan: big battles in missions, no network change.

**Now.**
- Placement sets (`allies`, `defend`, `later`, `wave`, `remove`, `wrecked`, the spec's `leave_out` / `allies` /
  `later`) are 128 bits (`acr_gen1_pset` in `acr_gen1_mspec.h`) instead of one `uint64_t` (placements 0-63).
- `ACR_GEN1_CUSTOM_ADDS` 14 -> 46 (added units are placements 50-95), `ACR_GEN1_CUSTOM_ACUS` (`ac_unit` lines)
  10 -> 30, `ACR_GEN1_MAX_UNITS` 64 -> 96, `ACR_GEN1_MAX_SHOTS` 128 -> 384, `ACR_GEN1_MAX_BLASTS` 16 -> 48, a blast's
  `umask` two words, `BATTLE_HUD_MAX_OTHERS` 72 -> 112, a ship's `rider[]` 96. The mission script buffer
  (`acr_gen1_custom.c`) 4 KB -> 16 KB. A compile-time check keeps fighters + units under 128 (targets are `int8_t`).
- New mission key `ally_paint = [12]`: the paint of the `ac_unit` lines named in `allies`.
- New mission C35 Thirty ACs (`data/missions/acr/c35-thirty-acs.toml`): you and 5 allied AC units against 24 raider
  AC units in four groups of six, on map 15's desert. Flown with no screen: all 29 join, the raiders come in and
  fight, the clock runs at about real time in software GL at 640x480.
- The mission builder takes up to 46 units (its limit is `ACR_GEN1_CUSTOM_ADDS`).

**Way back.** Revert this PR. Mission files written for it (more than 14 added units, placements past 63,
`ally_paint`) are refused or lose those lines on the old build; every older mission file reads the same.

## 2026-12-11: Missiles lead their target; the vertical missile comes back down (rules 44)

**Why.** Owner: "WM-L201 keeps crashing into the ground", "missiles with multi lock that shoot forward still have a
tendency to hit the ground", "WM-SS24 vertical missiles when close don't come back down ... they just fly across",
"our missile defense is too strong and shoots down too many missiles".

**Checked against the disc** (MoA VS engine, FDAT 209):
- Homing aims ahead (`0x80088F60` -> `0x800155DC`): the target's middle moved on by its last step times the steps
  the missile needs to get there at top speed, worked out flight +0x14 times over (kind 0: 1, kind 1: 2, kinds 2-5,
  11, 12: 3, kind 9: 0). Ours aimed at where the target was, so missiles chased a moving AC and swung past it into
  the floor.
- The vertical missile before ignition (`0x80089168` -> `0x8008951C`, mover `0x80088BF8` with thrust 0): its heading
  turns toward the target (yaw and pitch) at the flight's rate, while it keeps flying the way it was launched (up).
  Rules 29 held its pitch straight up, so at ignition it still pointed at the sky, climbed on to ~5,000 above the
  floor and turned over so wide that it left its cone (gave up) and flew across the arena.
- Launch (`0x800815A4`, `0x800816F0`): the missile takes the AC's sideways motion but only a quarter of its rise or
  fall (ours took all of it: a falling AC threw its missiles at the floor).
- Unlit and burnt-out missiles (`0x8008922C`): fall 8 faster a tick (ours 4 before ignition), capped at the top speed.
- The interceptor (`0x800829E4`, and the arena engine's `0x80084694`): already matches line for line (chance core
  +0x34 / 128 a tick, range 5,000, cone core +0x35 x 4, 1 in 32 shots destroys the missile). Not changed.

**Now.**
- `acr_gen1_battle.c`: `missile_aim` (the lead), `coast_tick`; `missile_tick` kind 4 turns its heading only;
  `launch_from_tube` / `launch_missile` take `me->vy / 4`.
- `acr_gen1_flight.lead` (new); `acr-import` writes `lead` / `split_lead` (flight +0x14); imports without it get
  the part files again on the next start (probe: WM-PS-2's file). Imports from before this read lead 0 (as before).
- `fx.c`: the vertical missile is drawn along its way (up) until ignition, not along its turning heading.
- `ACR_REPLAY_RULES` 44: online play needs both sides on this build; older replays and ghosts don't play; the
  Ranker starts its results afresh.

**Seen** (headless `--rank-pairs`, 5 missile builds against a rifle build, best of 5, Green Silo / Lunar Base,
counted with test code not in this change), before -> after:

| | hit | ended on the stage without coming within 600 of the target |
|---|---|---|
| small missiles (kind 0: S60/4, S60/6, MVG802) | 18 % / 14 % -> 25 % / 26 % | 41 % / 42 % -> 31 % / 28 % |
| kind 1 | 20 % / 20 % -> 43 % / 42 % | 12 % / 9 % -> 2 % / 12 % |
| WM-L201 (kind 2) | 25 % / 19 % -> 44 % / 38 % | 14 % / 11 % -> 3 % / 9 % |
| WM-SMSS24 (kind 4) | 0 % / 0 % -> 3 % / 6 % | 90 % / 88 % -> 0 % / 0 % |

WM-SMSS24 now passes a median ~260 from the target's middle and lands beside it (vertical missiles are slow to
bend: thrust 60 a tick against a top speed of 300). Missiles shot down: 6-19 % of each kind, before and after.

**Tests.** ctest 56/56. `test_gen1_battle`: the vertical missile rises as launched with its nose turning down, then
hits a target 3,000 away. `test_gen1_pilot`: the fight fingerprints are new (missiles fly differently; pilots still
equal sliders). `test_gen1_trainer`: the flyer's strafe comes back 60 of 80 (was 68). `test_replay`: rules 44, the
fixed fight's hash unchanged.

**Way back.** `git revert cf4c89b` (PR #395; rules back to 43). One part alone: the lead: `missile_aim` back to
`dir_of` at the target's middle (or set `lead = 0`); the vertical missile: put back the rules 29 block (yaw only,
speed turned with the heading); the launch: `me->vy` in full; the fall: `ACR_GEN1_GRAVITY` before ignition.

## 2026-12-11: Mission builder view: 3D, turning, levels, height shading

**Why.** Owner: "map builder is hard to navigate and see the depth".

**Now.** `tools/mission_builder/main.c`: a view bar over the map (readable at 640x480): TOP / 3D (V; 3D is a tilted
perspective view, clicks still land on the floor under the mouse), turn by an eighth (< > or Z / X; middle drag
turns and tilts, R / F tilt), RESET (Home), LEVEL - + (the cut, shown as a number; was only the `,` `.` keys) and
SHADE (floors darker the lower they are). The cut now also works in 3D: faces wholly above it are left out of a copy
of the map's meshes (`draw_stage_cut`, rebuilt when the map, cut or shading changes); markers' facing arrows follow
the view's turn; right drag and WASD pan along the turned view. Script commands `3d`, `yaw`, `tilt`, `shade`.

**Checked.** Headless at 640x480 on the sample: top view, 3D turned 30 degrees and tilted 45, and 3D cut at -350
(the start hall gone, the bays and tunnels under it shown); a 3D readout under a marker gave its spot within 250.

**Way back.** `git revert <this PR's merge commit>`: the plan-only view comes back; mission files don't change.

## 2026-12-10: Mission keys and locked doors (game and mission builder)

**Why.** Owner: "Player spawns set and keys / door triggers or wave triggers etc", then "Let's focus on the mission
builder, making sure it works right and is fully featured for the community to start using".

**Now.**
- Mission files: `key = [x, y, z]` (up to 4: drawn floating and spinning, picked up by flying into it), `lock = [door
  areas]` (locked at the start, "Locked. Find the key."), trigger WHEN `"key", n` and DO `"open", areas`.
- Game: `acr_gen1_door_lock` (a door and its partner pieces get a locked line, 0 unlocks), spec actions `lock` and
  `unlock` with `"pieces"`, `acr_gen1_mspec_flag`; `acr_gen1_door.radio` widened to 16 bits for our line numbers
  (1008-1010); `missions_own_keys` + `draw_keys` in `main.c`.
- Builder: DOOR tool (key 6): click a door to lock / unlock it, click the ground for a key; a key placed while a
  door is locked adds "WHEN KEY PICKED UP, THEN OPEN DOORS". Doors the disc locks are marked DISC LOCK.
- Tests: `test_gen1_gimmick` (own lock, partners, unlock then it opens), `test_gen1_missions` (key / lock / open lines).
- Sample mission (owner: "Can you give me a sample map using the builder so I have a template for reference?"):
  `docs/missions/examples/sample-plant-lockdown.toml` + README (how each part was made), packed as
  `mission-examples/` next to the builder (build.yml Collect, CMake post-build) and copied into MY MISSIONS once
  (`copy_examples`, names kept in `builder-examples.txt`).
- Builder fixes found making it: on maps with a roof over the start (map 2's halls) clicks landed on the roof,
  1,250 over the floor; the view now starts cut under the roof over your start and clicks start at the cut. The cut
  can go below 0 (levels under the ground). Doors list only pieces that move (map 2's still "message" pieces were
  shown as doors). Script command `look X Z`.

**Checked.** ctest 55/55. Headless builder on map 2: locked door 88, dropped a key (trigger added), saved, NEW,
OPEN, saved: the same file. Headless game: the key showed floating ahead of the start; with it at the start the radio
said "Key picked up." then "Door unlocked.". The sample: 10 units all on a floor, walking into the locked west bay
door said "Locked. Find the key.", starting at the key: "Key picked up.", "Door unlocked.", the drones' line.

**Way back.** `git revert <this PR's merge commit>`. Files with `key` / `lock` lines still load (unknown keys are
skipped); their `"key"` / `"open"` triggers then fail to load, so remove those lines.
## 2026-12-10: [Gen2] AC2 gun lock and sight speed, shields, the real back-cannon fold

**Why.** Gen 2 project leftovers: AC2's gun lock time, sight speed and 0.64 box factor, shields, the back-cannon
fold (a stand-in until now) and the stage collision classes, all from the disc.

**Now.** Behind `ACR_GEN2`, for Gen 2 opponents only (docs/research/gen2-fcs.md, gen2-archive.md "Shields",
gen2-models.md):
- Guns lock at once in the FCS's inner box and lead the target more the longer it stays there (once every FCS
  "sight" frames, at most the shell's / FCS's precision); missiles' lock cursor moves at the FCS's sight speed.
- The 0.64 box factor is AC2's Hard difficulty, for the human player only: nothing to do for AI opponents.
- Arena Ravens with a shield (8 of 57) raise it with the left-arm button (the AI: ACR's own rule), pay its energy
  each frame, and a hit from the front within its angles takes the shield's defence, no stagger, less heat. The
  shield doesn't move on the model yet.
- Back laser, plasma, pulse cannons and grenade launchers fold back 180 degrees over 40 frames as AC2's motion
  banks have it; pulse and grenade stay out once used; the chain gun and linear gun don't fold.
- Stage collision classes: still not found in AC2's code (gen2-stages.md).

Needs RE-IMPORT DISC for AC2. Gen 1 plays as before.

**Checked.** Builds with and without `ACR_GEN2`; all 56 tests pass, with new checks in `test_gen1_battle`,
`test_gen2_move`, `test_gen2_fcs`, `test_gen2_acfile`; acr-import on the split AC2 files writes the new lines
(8 shields, 18 folding cannons). Not checked: on a device.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Older imports keep the old behaviour.

## 2026-12-10: Controller vibration on hits (SOUND > VIBRATION)

**Why.** The next-release list had "vibration on" as a standard for the MoA build; ACR had no controller vibration at all.

**Now.** `src/platform/sdl3/rumble.{h,c}` (no OS calls): a controller shakes when its player's AC loses AP, harder and longer
for bigger hits (a twentieth of full AP or more is a full shake), a long shake when the AC goes down. SYSTEM > SETTINGS >
SOUND has a new VIBRATION row, 0 (off) to 10, 7 as standard (`vibration` in settings.toml). Offline fights only (one or two
players on one PC); online fights don't shake yet. Presentation only, never changes the fight.

**Checked.** Builds; all 56 tests pass, including the new `test_rumble`. Not checked: a real controller.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Older settings files load with vibration 7.

## 2026-12-07: Missions 17 (Defend Laboratory) and 9 (Enter Abandoned Mine) played from their specs

**Why.** Owner: build m17 and m9 from the full specs read in ACG1PLUS PR #70.

**Now.**
- Both specs copied from ACG1PLUS (`detail: "full"`); 13 of 20 MoA missions now play from specs.
- m17: three waves of two ACs, each sent to its own gate (`waypoint_group` can now be given per placement); each
  gate's warning line twice, 60 radio-idle passes apart, dropped once that wave is down; then Hustler One. His
  first hit says "Why are you here?" (new condition `damaged`). At AP 0 he stays standing (new: `keep_alive`, unit
  field `keep`: no explosion, no more damage), the ending film is skipped (line 76, player and Hustler moved), COM
  153, win. The ACR copy of the spec adds the second lines of waves 2 and 3 and uses `idle_ticks` for the line
  clock (the code's numbers; ACG1PLUS's copy had them only in notes).
- m9 needed no new runner code; it now plays from its spec instead of the hand-written rules.
- `test_m17`, `test_m9`; full count 13; 49/49.
- Not flown on the real maps yet (no disc data in this build). Stand-in: m17's attackers always use their move
  record (the disc swaps to a hold record now and then, as mission 7's guards; the import has no hold record).

**Way back.** Revert this PR, or `ACR_MISSION_SPECS=off` for the old hand-written rules.

## 2026-12-10: Mission triggers (game and mission builder)

**Why.** Owner: "keys / door triggers or wave triggers etc", then "Let's focus on the mission builder, making sure it
works right and is fully featured for the community to start using" and "Ok go".

**Now.**
- Mission files take `trigger = ["when", a, b, c, d, "do", ...]` lines (up to 8, each fires once): when you enter a
  box, after some seconds, when the field is clear, some seconds after another trigger, or when a unit is
  destroyed; then a radio line, units held with `later` brought in, a win or a fail. Read and checked in
  `acr_gen1_custom.c`, played as mission-spec events (`t0`..) with a new `player_in_area` condition in
  `acr_gen1_mspec.c`. Their radio lines are numbers 1000+ that `main.c` takes from `missions_own_line`.
- Builder: TRIG tool (key 5): drag a box or add another kind, set WHEN / THEN, type the line; units can be ON TRIG
  1-4 (held for that trigger). Saved and opened again as `later` / `trigger` lines; SAVE checks them.
- Test: `test_gen1_missions` reads a file with four triggers and refuses five broken lines.

**Checked.** ctest 55/55. Headless builder: a mission with area, time and after triggers saved, NEW, OPEN, saved
again: the same lines. Headless game: flying into the box brought the held unit in; the TIME and AFTER lines showed
in the radio box ("Enemy reinforcements are coming, Raven.", then "Second line, two seconds later."); the
builder-made mission ended DONE.

**Way back.** `git revert <this PR's merge commit>`. Files with `trigger` lines still load: the lines are skipped
(unknown keys are), so held `later` units then never come in.

## 2026-12-10: Mission builder polish: unit roles, undo/redo, safe saving, play area shown

**Why.** Owner: "Let's focus on the mission builder, making sure it works right and is fully featured for the
community to start using".

**Now.**
- Builder (`tools/mission_builder/main.c`): each unit has a part (ENEMY, ALLY, PROTECT, TARGET, WAVE 1-4), written
  as `allies` / `defend` / `targets` (+ `win = "destroy targets"`) / `wave` lines and read back by OPEN; DROP IN
  (`intro = "drop"`); undo / redo of every change (64 steps, state compared after each input); saving through a
  `.saving` file then a rename; NEW / OPEN / closing warn about unsaved changes; the map's play area (its mission
  area boxes from sections.txt, and stage boxes) drawn in red, spots outside it marked OUT! and named on SAVE.
- Game fix: a mission's drawn `perimeter` now also turns off the map's mission-spec area boxes (fail rule and
  radar lines): `acr_gen1_mission.own_area`, set in `main.c` from `missions_perimeter_apply`, read in
  `acr_gen1_mspec.c`. Before, a perimeter on a Master of Arena map still failed you at the disc's edge.

**Checked.** ctest 55/55. Headless builder: 4 units given ALLY / TARGET / WAVE 1 / PROTECT, saved, undo / redo,
NEW, OPEN, saved again: the same file. Headless game: that mission (start inside the area) ended DONE once the
target went down; a start outside map 4's area was marked OUT! in the builder (the game fails it "Out of area");
the same start with a perimeter around it flew and ended DONE.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Files saved with roles keep working in the game (the keys
were already there); only the builder's OPEN of them and the perimeter fix go.

## 2026-12-10: Our missions after the owner's second play-test

**Why.** Owner's second play-test of our missions on Armored Core's maps (with a video): sky chunks floating far
out, enemies frozen in the air or stuck on decks, Island Battery's enemies scattered and its sky missing, Canal
Works' limit far past its geometry, Gas Plant and Highway Patrol broken ("drop this map", "remove this map"), Walled
Yard to become a defence with allies against waves, Sunken Fort to become Crash Site, Dune Gang to get a sky and a
sandstorm, the gun raised again after a mission's end, the camera to come level at the end, and AC-bodied MTs that
"twitch from time to time".

**Now.**
- Armored Core's maps (101-160): areas wholly 9,000+ up, 20,000+ out and touching no other area aren't drawn
  (`demo_stage.c drop_parked_areas`; e.g. 123's area 328, the "floating X"). Collision unchanged. A guess at why
  the disc never shows them.
- A mission's end: the gun stays down and the controls stay let go from the result until the round is over (there
  were ~12 ticks between `end_ticks` running out and `round_over`, in which the gun came up again), and the chase
  camera's pitch goes to level (`main.c`, `mission_ending_`, the aim table, `th_units`).
- Our AI's units: a ground unit placed in the air lands on the floor under it, up to 8,000 down
  (`ours_spawn_on_ground`, `OURS_SPAWN_DOWN`); its walk switches are eased over 240 ms in the drawing
  (`demo_units.c draw_object`, our AI and enemy-AC brains only).
- Mission key `capture = [x, z, radius]` and spec condition `player_near` (C20).
- Skies (`k_backdrops`): 102 Ocean Platform's, 106 grey overcast, 136 dusty desert.
- Missions: C17 Gas Plant and C21 Highway Patrol removed. C13 two groups (second as a wave). C14 map 9's records
  5 and 6 were the wrong way round (gliders hung in the air): swapped; fence 16,000, fog. C19 our AC-bodied unit
  and 2 map-5 burst turrets as allies against 3 waves ending in 3 AC-bodied units. C20 renamed Crash Site: drop
  in south of the fort, clear the guards and a wave, reach the wreck. C23 fog 2,500-14,000 and dust. C24 records
  swapped as C14, the top-deck pair moved to the water. Docs in `docs/missions/CUSTOM.md`.

**Checked.** All 55 test programs pass (mission ids now skip 8, 17, 21). Headless: C14 and C24 flyers fly and
gliders walk; C19 allies fight, the waves come in turn and it ends accomplished; C20 doesn't end with the field
clear and you far off, ends accomplished at the wreck; skies on C13, C14, C23; map 123 logs one parked area left
out. Not checked on a real screen: the twitch fix, the end camera, the ground texturing on Walled Yard (not
changed: its ground is a coarse base plus detail faces laid on it; looked at headless, no cause found).

**Way back.**
- Parked areas: remove `drop_parked_areas` and the `g_build_ac1` lines in `demo_stage.c`.
- Mission end: drop `|| battle.mission.result` from `mission_ending_` and the aim table line, and the `th_units = 0`
  line, in `main.c`.
- Units in the air: in `ours_spawn_on_ground` probe `OURS_SPAWN_UP` only and return when `fy >= u->y / 64`.
- Twitch: remove the blend block after `acr_pose_play_smooth` in `demo_units.c draw_object`.
- Missions: restore the files from git (`git checkout <before> -- data/missions/acr`).

## 2026-12-10: Sharing missions by code (mission builder stage 4)

**Why.** Owner: missions made in the builder should be shareable and playable on any platform.

**Now.**
- Relay (`relay/worker.js`): `POST /v1/missions`, `GET /v1/missions/<code>`, `POST /v1/missions/<code>/report`.
  Missions are builds-table rows of kind `mission` (32 KB max), with the builds' limits, bans and word filter; never in
  the Community Arena and never served as builds. The owner's page marks them MISSION.
- Builder: SHARE button (saves, uploads, shows and copies the code; the same file keeps its code). Links `net_relay.c`.
- Game: MY MISSIONS opens even when empty; X / Square there opens a code keyboard (letters, keyboard typing, paste),
  fetches the mission, saves it as `shared-<CODE>.toml` and re-reads the list (`missions.c build_list`).
- `acr_gen1_custom_share_write` / `_share_file` / `acr_gen1_custom_user_check`. Docs: `docs/missions/SHARING.md`.

**Checked.** `node relay/test.mjs` (175 checks, new mission section), `test_gen1_missions` (`test_share`). Headless
against the local relay: the builder shared a mission and got the same code on a second share; the game, driven by
`ACR_KEYS` through the code keyboard, fetched a shared mission, saved it and listed it ("GOT SQUAD REMATCH").
Not checked: a real Windows PC or Android device, the live relay (it deploys on merge).

**Way back.** `git revert -m 1 <this PR's merge commit>`. The relay redeploys without the missions routes (stored
missions stay in its database, unserved); `shared-*.toml` files players fetched stay in MY MISSIONS and keep working.

## 2026-12-10: Mission builder: your own maps from pieces of disc maps, and drawn perimeters (stage 3)

**Why.** Owner: "Can we split the original maps into tiles and make it so we can copy and paste sections of maps
together?", "I imagine it would small together like Lego or blocks".

**Now.**
- Builder MAP mode (`tools/mission_builder/main.c`): a disc map's tiles drawn as outlines; drag a box to copy them;
  paste onto your map, snapped to the tiles' grid, turned with R, raised with [ ]; undo, clear. The view is now a plan
  (orthographic) with a cut height (, .) so roofs and upper floors can be left out of the picture.
- The mission file carries the map as `kit_` recipe lines. `tools/acr_import/acr_kitbash.{h,c}`:
  `acr_kitbash_player_recipe`, `acr_kitbash_player_build`, ids 190-209 allowed. `missions.c load_user_missions`
  builds each file's map into stages 190-208 and flies the mission there. `ACR_GEN1_OWN_MAP_LAST` 189 -> 209.
- Perimeters (owner: "being able to draw the perimeter for the stages is important. Many underground stages only
  have the perimeter enforced in the upper levels"): mission key `perimeter = [x0, z0, x1, z1, top, bottom]`, up to
  5 (`acr_gen1_custom.c`), turned into out-of-area boxes at the fight's start in place of the map's own
  (`missions.c missions_perimeter_apply`, hooked in `main.c` next to `start_at`); `ACR_GEN1_STAGE_BOUNDS` 8 -> 16.
  Builder AREA tool: drag a box, set its TOP / LOW heights.
- Docs: `docs/missions/BUILDER.md` "Your own map" and AREA, `docs/maps/KITBASH.md` "Player maps".

**Checked.** `test_kitbash`: recipe from kit_ lines (other lines and kit_id ignored), built once, left alone when
unchanged, built again when a line changes. Headless: a map of two Chrome HQ hall sections and a Recover Meteorite
patch, built in the builder; the game built it as stage 190, flew the mission there with both units on a floor and
drew the stitched floors (they flickered where the test pieces overlapped, hence the new overlap warning).
Perimeter: `test_gen1_missions` reads the key; headless on map 4, a start outside the drawn area failed the mission
at once (Out of area), and the same area limited to heights 1,000-3,000 above the floor left the fight running.
Not checked: a real Windows PC, maps from AC1 / PP pieces, skies (a player map has none yet).

**Way back.** `git revert -m 1 <this PR's merge commit>`. Mission files with kit_ lines then fail to read (map 190
is no mission map), and are left out of MY MISSIONS; the stages 190-209 stay in imports, unused. `perimeter` lines
are then ignored (the map's own boxes hold).

## 2026-12-10: ACR Mission Builder: a separate Windows program that makes MY MISSIONS files (stage 2)

**Why.** Owner: "Let's make a mission builder tool that anyone can use and share", "I would like it to sit next to the
PC versions exe as a separate app. It would use what the user already provided with their disc imports."

**Now.**
- New program `acr-mission-builder` (`tools/mission_builder/main.c`, CMake target, packed into the desktop zip and
  tar by `build.yml`). It reads the game's import and shows a mission map from above, drawn as in a fight. The
  player places roster units (any imported disc's, up to 14) and their own start, names the mission, writes a
  briefing, sets time and reward, and saves a mission file into the game's MY MISSIONS folder. OPEN edits a saved
  one again.
- Docs: `docs/missions/BUILDER.md`.
- The game itself is unchanged.

**Checked.** Headless on the MoA import: map 4 drawn from above, clicks put units under the cursor, the saved file
reads back with OPEN at the same spots, and the game lists TEST RAID under MY MISSIONS and flies it with all 3 units
joined on a floor. A 640x480 window fits the panel. Not checked: a real Windows PC and mouse, other maps' framing.

**Way back.** `git revert -m 1 <this PR's merge commit>`. The game doesn't need the builder: files it made keep
playing.

## 2026-12-10: MY MISSIONS: player-made mission files (mission builder, stage 1)

**Why.** Owner: "Let's make a mission builder tool that anyone can use and share." The owner picked a separate
Windows builder app next to the game, reading the player's disc import, with the missions it makes playable on
every platform. The game first has to play mission files that aren't built into the program.

**Now.**
- Every `.toml` file in the `missions` folder of the game's folder is read at start (`missions.c load_user_missions`,
  `acr_gen1_custom_user_add`), in the format of `docs/missions/CUSTOM.md`. Each gets the id `U-` + a hash of its
  file name (its own `id` is replaced and may be left out). A file that doesn't read is left out, with the reason
  in the log.
- MAIN MENU > MISSIONS has a fifth folder, **MY MISSIONS**, listing them. With the cursor on it, the folder screen
  shows where the files go.
- `ACR_GEN1_MISSIONS_MAX` 64 -> 224 and `ACR_GEN1_MISSION_RECORD_MAX` 48 -> 224. The old 64 was already too small
  for P4 + our 34 + MoA's 20 + PP's 17, so Project Phantasma's last missions were cut from the list, and the
  completed / failed record stopped at 48 missions.
- Docs: `docs/missions/MY-MISSIONS.md`.

**Checked.** All 55 test programs pass (`test_gen1_missions` `test_user_missions`: a file with no id reads, same
name refused, broken file refused, a file saying `id = "C1"` doesn't replace our C1, list order and `user` flag).
Headless with the MoA import: the folder is made, a broken file is logged and left out, MY MISSIONS shows 1 with
the folder path, its list shows the mission, and A ... A flies it on map 4 ("mission U-a6ec6a66 "Test Raid": our
own mission on map 04"). Not checked: Windows and Android folders on a real device.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Players' files in the `missions` folder are left alone
and simply no longer listed. Save files keep working either way (the record is a list of ids).

## 2026-12-10: AC units (`ac_unit`): AC builds as mission units, in groups with tactics; C34 Squad Rematch

**Why.** Owner: "Let's look into stream lining the process to convert AC's into AC bodied units into single player.
accurately depicting an AC isn't as important in a mission format ... If we can have a convincing enough AC-body
enemy, it might be good enough. Our first test should be replacing Salvage Squad. run it as a "2nd encounter"
rematch type mission on another field", and "I want missions where I can fight several AC groups or pairs with their
own strategies built into the gameplay". A mission could only have 3 enemy ACs (fighters 1-3, solo only).

**Now.**
- Key `ac_unit = ["AC", "PILOT", hand, back_right, x, y, z, facing, "TACTIC", group]` (`acr_gen1_custom.{h,c}`):
  the squad card's build as a unit, up to 10 a mission (sharing the 14 added places), in co-op too.
- `demo_units.c join_acu_lines`: AP, weapons, walk and boost speeds from the build (`demo_load`), the build's model
  in the card's paint, drawn in the AC animation of what it does (`draw_acus`).
- `acr_gen1_battle.c` "AC units" (`acu_tick`, brain `ACR_GEN1_BRAIN_OURS` with `unit.acu` set): faces its target,
  walks / ground boosts to its tactic's spot, dodges, hops walls, falls under gravity; hand bursts and back
  missile pairs / cannon shots. Tactics BALANCED, RUSH, SNIPER, FLANK, COVER; groups share their leader's target.
  `acr_gen1_unit_set_kind` leaves AC units to `acr_gen1_unit_set_acu`.
- C34 Squad Rematch (`data/missions/acr/c34-squad-rematch.toml`): C2's three ACs as AC units on map 4. C2 unchanged.
- Docs: `docs/missions/CUSTOM.md` (the key, tactics, C34 row).

**Checked.** All 54 test programs pass (`test_gen1_mspec`: C34 reads, its parts, bad tactic / no card refused, a
rusher closes from 8,400 to under 2,600 and hits, group mates share the leader's target). Headless C34 on map 4
(MoA import): the three join (AP 15,031 each from the build's 8,455 at 50 %), drawn with the card's model and paint,
walk, boost and hop; after ~35 s of the player's rifle M45 was at 11,325; the rusher held ~1,200 off, M45 ~3,000,
Red Star F ~5,000 behind; all down -> "Battle over" and the report. C2 still flies its squad of 3 fighters. Seen: a
player who stands still is pushed back by the hits (even at half impact) and out of map 4's area in about 30 s.
Not checked: a real screen and controller, balance against C2, co-op.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Only the mission: delete
`data/missions/acr/c34-squad-rematch.toml` and its lines in `tests/test_gen1_mspec.c` (count back to 32). Saves are
not touched.

## 2026-12-10: Greyed missions say which disc they need

**Why.** Owner: "there's a lot of missions greyed out still". Our missions on Armored Core's maps (C13-C25, maps
101-160) and Project Phantasma's maps (C9-C12) are greyed when that disc's maps aren't in the import
(`missions_init`); Armored Core's maps only come in since PR 370 (2026-12-08), so an older import of that disc
lacks them. The briefing didn't say so.

**Now.** A greyed mission of ours shows "NEEDS YOUR ARMORED CORE DISC IMPORTED (ITS MAPS)." or "NEEDS YOUR
PROJECT PHANTASMA DISC IMPORTED." (our own maps 170-189, built from either disc's tiles at import: "NEEDS ITS MAP'S DISC
IMPORTED (AC OR PP).") under "ARMORED-CORER MISSION." in its briefing (`missions.c`). Nothing else changed.

**Checked.** Builds; all tests pass. Headless with an import without Armored Core's maps: C13 is not playable.

**Way back.** Remove the `if (!m->playable)` line under `m->custom` in `missions.c`'s briefing.

## 2026-12-10: Our ground units start on the floor (Causeway units in the ground)

**Why.** Owner after PR 377/378: "causeway is spawning a couple units in the ground still". Two of C7's added MTs
(placements 50 and 53) land on the island's ground at y -250 (adds are mirrored with the map), but the file gave
y 0 / -154, so they stood 100-250 inside it, and our AI's walkers won't climb more than 160 (`ours_move`).

**Now.** `acr_gen1_battle.c ours_spawn_on_ground`, called at the end of `acr_gen1_unit_set_ours`: a ground unit of
ours (not flyers, hovers or turrets) with a floor up to 600 above its feet is put on it at its start. Higher floors
(a bridge or roof over it) are left alone. C7's file has a note only; its numbers are unchanged.

**Checked.** All 54 test programs pass. Headless C7: placements 50 and 53 start at -250 on the island's ground
(before: 0 and -154); the other units are where they were. Not checked on a real screen.

**Way back.** Remove the `ours_spawn_on_ground(b, u);` call in `acr_gen1_unit_set_ours` (and the function).

## 2026-12-09: Armored-CoreR's own maps (170-176) and missions C27-C33

**Why.** Owner: "Using the current stages we use as a template, can you generate new maps of similar theme?
Warehouses, airfields and fortresses for more single player maps"; "Can we get a long corridor type indoor city map
too".

**Now.** On start the game puts seven new maps together from the tiles of the imported MoA, PP and AC1 mission maps
(each tile brings its own textures, collision and lights), by recipes in `data/maps/acr/`: Hangar Row, Chrome Air
Base, Freight Yard, Warehouse District, Twin Bastions, Moat Citadel, Long Arcade (stages 170-176). One mission each,
C27-C33, in MISSIONS > ARMORED CORE [R]. Nothing from the discs is in the repository. Details, recipe format:
docs/maps/KITBASH.md.
- `tools/acr_import/acr_kitbash.{h,c}` (new), called from `acr_import_refresh` (bit 32768, mail line in `mail.c`).
- `cmake/acr_embed_specs.cmake`: `SYM` / `COUNT` parameters; CMake embeds `data/maps/acr/*.toml`.
- `src/gen1/acr_gen1_mission.{h,c}`: 170-189 are maps our own missions may use.
- `tools/maps/acr_kitbash_main.c` (`acr-kitbash`), `tests/test_kitbash.c`; `tests/test_gen1_mspec.c` counts 32 (with C8 dropped).
- `data/missions/acr/c27-*.toml` ... `c33-*.toml`; docs/missions/CUSTOM.md table.

**Way back.** `git revert -m 1 <this PR's merge commit>`; built stages left in imports are unused. One map: delete
its recipe and mission file. docs/maps/KITBASH.md "Way back".

## 2026-12-09: Our own enemy AI for every mission unit; units from all three discs (`unit` lines)

**Why.** Owner: "instead of importing the units as is, let's get their animations to display properly but use our
own logic for the units. Armored Core in general didn't have the best enemy AI". Phantasma's and Armored Core's
units were models only (no ACR behaviour), and the disc kinds only work on their own maps.

**Now.**
- Unit roster in code (`src/gen1/acr_gen1_roster.{h,c}`, `acr_gen1_roster_data.c`, generated from the roster page's
  data): 244 rows, one per (map, object type) a unit model is placed with on any disc, each with a class and weapon.
- One shared enemy AI (`acr_gen1_battle.c`, "Our enemy AI", brain `ACR_GEN1_BRAIN_OURS`): range bands per weapon,
  sight-line checks, bursts, missiles (row 4 of the seeking missiles), circling flyers, hovers, turning turrets,
  vehicles. Walk animations picked from each unit's disc motion set (`ours_pick_anims`), root motion when the track
  goes that way. Walkers step up 160 / down 600 (`ours_move`; the disc's 50 froze a unit on a rail).
- Our mission files use it by default (`acr_gen1_mspec.ours_ai`; `acr_gen1_unit_set_kind` hands armed units over
  after the disc kind is set). Key `ai = "disc"` keeps the disc kinds; C26 Tank Breaker sets it.
- Key `unit = ["50:3", x, y, z, facing, ap]`: any disc's unit by roster id (`demo_units.c join_unit_lines`).
  `add_from` may now name a Phantasma or Armored Core map when the AI is ours.
- `ACR_MISSION_WATCH_UNITS` also logs brain, animation, move and the picked walks.

**Checked.** All 54 test programs pass (new `test_gen1_ours`: roster, `unit`/`ai` parsing, a walker closes in and
hits, a turret turns and fires without moving, a flyer holds 1,000-3,000 up, a prop stays a prop). Headless on
map 04 with a test mission (not shipped) of PP spider MT, moth sniper, pop-up turret, AC1 chicken walkers, jet
drone, pylon turret and MoA light MT: all joined, walkers walk with their disc walks (PP/AC1 2/15/9/12, MoA light MT
2/13/9/11 from its motion set), flyers hold height, the player was hit (8,384 -> 6,753 AP in ~15 s idle). C1 and
C13 run under the new AI. Not checked: a real screen and controller, balance.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Per mission: `ai = "disc"` in its file. Everywhere
without a revert: make `out->ours_ai = !c->disc_ai;` in `acr_gen1_custom.c` read `out->ours_ai = 0;` (then `unit`
lines get the plain MT / turret brain). Saves are not touched.

## 2026-12-09: Our missions after the owner's play-test (turrets, flyers, waves, C3/C4/C5/C7/C12, C8 dropped)

**Why.** Owner's play-test of the mission files: turrets don't turn and carry a red triangle on the barrel; units
sink under the ground (Crater Patrol, Valley Air Patrol, Trench Run); MTs in Compound Sweep and the heavy MT have no
animations; Crater Patrol's crater appears bit by bit with gaps; Seabed Sweep too easy; Fortress Breach starts you
beside a turret; Causeway Blockade's flyers and trucks are out of reach; Moat Fortress's enemies too spread out;
Trench Run's base door never opens (also on the original map): "maybe we should drop this map".

**Now.**
- Shared, all missions (`demo_units.c`): the flat pure-red triangles on armed units' guns (rgb-FF0000/FF0001, the
  guns' aim markers: U15, U19, U20, U23, U27, U31 and PP's U48, U67, U72) are no longer drawn (a guess from their
  shape: the disc's own test that skips them was not found). Fixed guns (brain CANNON: turret-burst, turret-single,
  turret-b, the cannons) are drawn facing their aim (`yaw + gun_yaw`; ACG1PLUS enemy-units.md 8a "the whole unit
  turns"). Enemy-AC units on unit bodies (map 7's guards U24, map 8/16's heavy MT U26) play the animation their AC
  routines pick (`un->anim`), as MTs already did.
- Our missions only (`acr_gen1_mspec.ours`, `acr_gen1_battle.c ours_above_ground`): heli, indoor flyer and hover
  gunship are put back on the highest floor within 3,000 above them when they end a tick under it. The disc's
  floor test only looks from the unit's top down, so on open maps they flew into a slope and sank under the map.
- Mission file keys (docs/missions/CUSTOM.md): `wave`, `later`, `allies`, `defend`, `kill_pay`, `start_at`,
  `intro = "drop"`, `break_sections`, `keep_sections`, `add_from2` / `add2`, an `add`'s 6th number (AP). New spec
  condition `field_left_le`, action `harden`; "destroy all" no longer waits for our files' allies; units added on
  a Master of Arena map are made at the start (their own map's section number meant nothing here). Battle:
  `acr_gen1_unit.hit_by`, `acr_gen1_battle_fighter_kills`; the report's special addition pays `kill_pay`.
- C3 Crater Patrol: the crater broken from the start (seven of MOA-04's eight sections; section 60's wreck piece
  leaves a hole, so it stays whole and takes no hits); the gunships come 2, 2, 1.
- C4 Fortress Breach: dropped in from 2,600 up onto the plain south of the fort, out of every turret's wake.
- C5 Seabed Sweep, redone: defend the lab's gun (map 5's turret, 20,000 AP, idle), Barrel on your side, the five
  MTs, then 4 + 4 of map 16's MTs, then one of its AC-bodied intruders; 12,000 C + 2,000 C per enemy you down.
- C7 Causeway Blockade: the trucks and map 13's flyers (past the area limit, never moving) left out; four more map
  13 MTs and two map 4 hover gunships inside the area.
- C12 Moat Fortress: three battalions (an AC-bodied unit leading three MTs) one behind another on the south road,
  marching on the fortress over its only bridge.
- C8 Trench Run removed (the shield door is the map's own and can't be opened here). The others keep their ids.
- Testing aids: `ACR_UNITS_DOWN_EVERY=ms` (waves in turn, kills as the player's); `ACR_MISSION_WATCH` logs the
  map's area boxes once.

**Checked.** All 53 test programs pass (new: waves, allies, defend, kills, the new keys, C3/C4/C5). Headless on the
real maps: C3 crater whole from the start and 2-2-1 waves to MISSION ACCOMPLISHED; C4 drop lands at the new start,
no fire taken; C5 14 kills paid 28,000 C, the gun at 15,578 AP of 20,000 after the waves with an idle player (at
6,000 AP it fell in wave 2: hence 20,000); C7 all 8 enemies made inside the area; C10 flyers stay over the ground;
C12 the column comes up the road and over the bridge (two AC-bodied units dropped into the moat and climbed out).
Not checked: a real screen and controller.

**Way back.** `git revert -m 1 <this PR's merge commit>` (brings back C8 and the old files). Pieces alone: the red
triangles, `hidden[]` in `demo_units.c load_model`; turret facing, the `gy` line in `draw_object`; animations, the
EAC lines in `state_anim`; flyers, the three `ours_above_ground` calls. Saves are not touched (mission records are
by id; a C8 record stays in the save, unused).

## 2026-12-09: MoA SUB-ARENA still playable after MoA ARENA is done

**Why.** Owner: "I completed moa main arena before doing sub arena and now sub arena broke. Can't challenge anyone
else except the person on the bottom of the list who was originally on main arena".

**Cause.** With every arena open, MoA ARENA's rank 15 can be challenged from anywhere in the sub arena. That win
puts you at rank 15 and the beaten pilot at your old sub-arena place (the bottom). Everyone still in the sub arena is
then below you, and below you only rematches (opponents already beaten) were allowed, so the 34 unbeaten pilots
were REFERENCE ONLY and only the beaten main-arena pilot at the bottom could be fought. (Hustler One dropping to rank
2 is not the cause: nothing overflows. On the disc, winning the game (`0x800571D0`) takes him out of the list and
sets your arena 0 rank to 1; Armored-CoreR's `acr_gen1_arena_game_end` takes him out but leaves your rank as it is.)

**Now.** A MoA sub-arena pilot below you who hasn't been beaten yet can be challenged. A win pays his prize money
and part (first win), marks him DEFEATED and moves nobody; after that he is a rematch as before. The disc does the
same with a sub-arena win: its result handler (`0x800BBEA8`, menu module FDAT 206) changes arena 0's rank only
below rank 16. Saves already in this state work again on their next load; nothing in the save file changes.
- `acr_gen1_arena.c/.h`: `acr_gen1_arena_is_sub_left`; `acr_gen1_arena_can_challenge` and `acr_gen1_arena_result`
  allow that fight (no rank change).
- `arena.c` (platform): `why_at` allows it; NEXT after such a win offers the next unbeaten pilot there; the MoA
  SUB-ARENA row says OPEN (not CLEARED) while any are left.
- `tests/test_gen1_arena.c`: `test_sub_left_behind` (the owner's path, the fights, a save round trip).
- Checked headless with a save in the owner's state: every sub-arena pilot shows CLG, a won fight paid 10,000 and
  left the player at rank 1 with the ladder unchanged.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Saves made meanwhile load fine either way (only `beaten`
flags were added by the new fights).

## 2026-12-08: VISUALS (one GRAPHICS row, the upgrades on as standard)

**Why.** Owner: "let's make these the default settings so people see the upgrades. if they have little cost just
make it a whole original or upgraded visuals toggle and remove individual settings".

**Now.** SYSTEM > SETTINGS > GRAPHICS has VISUALS (**UPGRADED as standard**, or ORIGINAL) and FIGHT INTRO. The ten
look rows (AC LIGHTING, FLASH LIGHTS, GLOW, SHADOWS, CONTRAILS, LANDING DUST, BOOST DUST, DAMAGE SMOKE, WATER
SPLASHES, HEAT HAZE) are gone; VISUALS turns them all on or off. Measured cost and the reasons: docs/GRAPHICS.md
"VISUALS".
- `settings.h` / `settings.c`: field `visuals`, `settings_visuals()`; `SETTINGS_STANDARD` with named fields and
  every look on; `settings.toml` key `visuals`; the old per-look keys are no longer read (an old file loads as
  UPGRADED, everything else kept) or written; the page, its hints.
- `garage.c`: the GRAPHICS entry's info lines.
- `main.c`, `fx.c`, the renderers: unchanged (they read the same fields).

**Way back.**
- A player: VISUALS > ORIGINAL (the exact old picture).
- Old look as the standard, keeping one row: in `settings.c` `SETTINGS_STANDARD`, set `.visuals` and the ten look
  fields to 0.
- Separate rows again, or one look out of the bundle: `git revert -m 1 <this PR's merge commit>` (rows and keys come
  back; files saved meanwhile have no per-look lines, so those rows start at their old OFF standard), or take that
  field out of `settings_visuals()` and give it a row as before.

## 2026-12-08: HEAT HAZE (shimmer behind boosters and at energy barrels)

**Why.** Owner: "Let's add some heat distortion effects around the boosters and around the barrels when firing
energy weapons".

**Now.** New row SYSTEM > SETTINGS > GRAPHICS > HEAT HAZE, **OFF as standard** (`heat_haze` in settings.toml), so
nothing changes until it is turned on. With it on, the air shimmers behind a burning booster and at the barrel of an
energy weapon just fired. How it works and what was checked: docs/GRAPHICS.md "HEAT HAZE".
- `src/render/acr_render_haze.inc` (new, included by both back ends): `acr_render_haze` (declared in
  `acr_render.h`): copy the screen box round the spots, draw it back over small wavy grids.
- `acr_render_gl.c` / `acr_render_gles.c`: load `glCopyTexSubImage2D` and `glGetIntegerv`; the GL back end keeps
  the 3D view's matrices; the GLES one resolves a 4x window with `glBlitFramebuffer` (GLES 3), else leaves the haze
  out.
- `fx.c` / `fx.h`: `fx_haze` (the spots), booster heat per AC, barrel puffs per energy shot.
- `main.c`: after `fx_draw`, before the HUD, only with the row on. `settings.c` / `settings.h`: the row, its hint,
  the file key.

**Way back.** Turn the row OFF (the old picture exactly: nothing is copied or drawn). To take it out of the code,
`git revert -m 1 <this PR's merge commit>`; an old settings.toml line `heat_haze = 1` is then simply ignored.

## 2026-12-08: C26 Tank Breaker, the giant tank with its guns firing

**Why.** Owner: "let's do the original mission salvage squad is made from. add cannons and missile launchers that
are functional".

**Now.**
- `data/missions/acr/c26-tank-breaker.toml`: Master of Arena's Destroy Giant Tank (map 15, layout MOA-15) as one of
  ours: the seven guns are the targets, 8:00, enemy damage and impact 50 %, the giant tank song (39), C2's fence,
  haze and dust.
- New mission key `enemy_reach` (percent, 100-250; spec `foe_reach`, used in `unit_pick`, acr_gen1_battle.c). The
  tank's guns pick a target only within 7,500 / 10,000 / 12,500, so from the drop (about 15,000 to 18,000 away) none
  of them fired, and they fell quiet again whenever a hit pushed you back. C26 sets 200 (15,000 / 20,000 / 25,000, as
  ACG1PLUS's moa-m15 notes give). The disc mission (MOA-15) and every other mission are unchanged (0 = 100).

**Seen** headless: at the drop, idle, the heavy gun and the missile pod pick you at once and an AC loses about 2,700
AP in 55 s (MOA-15 from the same spot: no shot at all); won once the seven guns are down; tests pass. Screenshot:
project files screens/custom-missions/c26-tank-breaker.png. Not played on a real screen.

**Way back.** `git revert -m 1 <this PR's merge commit>`, or delete the .toml (and build/acr_gen1_mspec_data.c).

## 2026-12-08: Thirteen missions of ours on the AC1 maps (C13-C25)

**Why.** Owner, after the AC1 maps came in: "I like all the open maps except 19, 21 and 47 from ac1" (maps 102,
106, 108, 111, 112, 117, 123, 126, 133, 134, 136, 137, 140).

**Now.**
- `data/missions/acr/c13-*.toml` to `c25-*.toml`: one mission on each of those maps, built like the PP-map ones
  (`layout = "none"`, Master of Arena units borrowed with `add_from` / `add`, a 25,500 or 26,000 fence, 8:00,
  enemy damage and impact 50 %). The units stand where AC1's own mission has its units, at the floor there. List
  and notes: docs/missions/CUSTOM.md.
- `acr_gen1_mission_map_ok` counts AC1's map slots (101-160, as `acr_gen1_mission_own_map_ok` already did). Before,
  a mission file on an AC1 map passed the file check but the fight treated the map as an arena: no enemies were made
  and the mission spec never ran (no win, no clock end). PP maps were already in.
- `add` positions and facings now go through `ACR_FX` / `ACR_FYAW` like every import file's (demo_units.c): with
  MAP SIDE on (the standard) the map's own placements are mirrored to the disc's side as they load, but our adds
  weren't, so each stood at the mirror image of its spot. C8-C12 (PP maps) now stand where their files say too;
  on the AC1 maps several adds had come out over water or off the floor and were left out.
- A fenced mission's AC that falls 16,000 below the map (`ACR_GEN1_FENCE_FALL`, acr_gen1_battle.c) is lost (AP 0, so
  the mission fails to the report). Map 133's roads (C21) stand over nothing: off the edge, the AC fell forever.
- C11 Base Lockdown: 8 security MTs instead of 10 (the two nearest the drop dropped): with the adds on their
  right side, ten took an idle AC from 8,384 AP to 740 in about 30 s headless.

**Seen** headless: C8-C25 each make every unit (none left out) and are won ("Combat system disengaged") once their
units are down (ACR_UNITS_DOWN_AT); an idle AC keeps at least about 3,400 AP after 45 s on every new one but C24
(about 2,400); off C21's roads the AC falls, is lost and the report follows; all 53 tests pass. Not played on a
real screen.

**Way back.** `git revert -m 1 <this PR's merge commit>`. To drop only some missions, delete their `.toml` files
(and `build/acr_gen1_mspec_data.c` so the build embeds the list again).

## 2026-12-08: Armored Core (AC1) mission maps in the import (stages 101-160)

**Why.** Owner, after the map previews (https://claude.ai/artifact/43PPD1JfanFSAvnVfcDcVE): "Can we look at the
maps from AC 1?", then picked the open ones (AC1 maps 2, 6, 8, 11, 12, 17, 23, 26, 33, 34, 36, 37, 40) for our own
missions.

**Now.**
- acr-import keeps AC1's `GG/COM/RTIM.T` too (it already kept FDAT.T for the ranking) and writes AC1's 47 mission maps
  as stages 101-160 (stage = 100 + AC1 mission slot; 16, 29, 39 have no files, 0 the garage test is left out, 60 is
  the second AC Battle map). AC1's maps are in Phantasma's layout, so `export_one` reads them as a PP map (pp = 2:
  FDAT 2s+1, RTIM s, no arena code, so no out-of-area boxes). Lit with MoA's light sets, like PP's mission maps.
- Their units and object records (`stages/1NN/objects.toml`) are exported after MoA's and PP's (U-numbers of
  those stay put; `acr_export_gen1_units`, MAX_UNITS 384).
- The start-up refresh converts them once when the import has AC1's RTIM.T and no stage 101. **An AC1 disc imported
  before this change has no RTIM.T: import the AC1 disc again.** Imports without AC1 see no change.
- Mission files may use maps 101-160 (`acr_gen1_mission_own_map_ok`); like PP maps they have no area boxes or
  sections, so give a `fence`. No AC1 mission is playable: only our own mission files use these maps.

**Seen** headless: all 47 maps convert from the AC1 disc pack, the unit list grows from 75 to 132, MoA and PP stages
unchanged; stage 108 (Guard Freight Train's desert) loads in GARAGE > TEST; all 53 tests pass.

**Way back.** `git revert -m 1 <this PR's merge commit>`; delete `stages/101`-`160` from the import if wanted
(nothing else reads them).

## 2026-12-08: Every mission of ours on an 8:00 clock

**Why.** Owner: "Let's start all the missions with 8 minutes time".

**Now.** C1-C12 all have `time = "8:00"` (C2 had no clock; the rest 3:00 to 5:00), briefings say eight minutes.

**Way back.** `git revert -m 1 <this PR's merge commit>` (the old times are in that diff).

## 2026-12-08: Ten new missions (C3-C12), five on Project Phantasma's maps

**Why.** Owner: "lets make missions with maps: 04 / 05 / 06/ 07 / 13 / 50 / 51 / 54 / 62 / 65".

**Now.**
- Mission files C3-C7 on Master of Arena maps 4, 5, 6, 7, 13 (each map's own disc enemies, series pilots left out,
  enemy damage / impact 50) and C8-C12 on Project Phantasma maps 50, 51, 54, 62, 65 (Master of Arena units put on
  PP's own unit spots). Table and notes: docs/missions/CUSTOM.md.
- Mission files may use PP maps: `layout = "none"` (every own placement left out); `demo_units.c` `spec_for`
  takes a mission file on maps 50-66. Greyed without the PP import.
- `add` takes up to 14 units (was 8).
- A layout's late units (flag 0x40) wait for their section in our missions (`acr_gen1_mspec.no_late`) instead of
  never appearing.
- Mission files listed by number (`acr_gen1_custom.c` `custom_file`).

**Seen** headless on the MoA and PP imports: every mission launches, its enemies join and wake (C3 gunships, C4
turrets, C5 MTs, C7 flyers waiting for their section, C8-C12 borrowed units moving and firing); C11 first had 16
MTs and took 6,800 AP in 40 s standing still: now 10. Shots of C8, C11, C12 in project files
`screens/custom-missions/pp-missions.png`. Tests: listing order, C7 `no_late`, C11's PP spec, bad PP files refused.
**Not checked:** any mission played through to its end by hand; the time limits are guesses.

**Way back.** `git revert -m 1 <this PR's merge commit>`, or delete single `data/missions/acr/cN-*.toml` files
(re-run cmake so the build drops them).

## 2026-12-08: Missions return to the main menu; Salvage Squad's song; a squad intro of its own

**Why.** Owner: "completing a mission should take the player back to the main hub menu and not back into mission
select menu. there should be some hub opening transition or something. Add the music from the giant tank mission to
salvage squad", and on the intro: "their intro should show them already boosting and when player takes control they
should still be approaching from off field. don't recycle arena camera intros for missions. should be a unique intro
for the mission".

**Now.**
- After a mission's report (OK / B) you are on the main menu, not MISSIONS; a mission without a report (and the MoA
  ending) goes there too. The hub opens with a new transition (`ui_transition_start(3)`: a CRT power-on, 1.1 s,
  input held meanwhile). `missions.c` `g_home_now` / `g_home_open`, `main.c` `g_hub_open_next`.
- Mission files take `music = N` (XA song 0-63); C2 plays 39, Destroy Giant Tank's, from the fight's start.
- The squad intro (`mission_intro.{h,c}`, main.c `g_mintro`) is rebuilt: 9.4 s, squad boosting from the first frame,
  new shots (alongside, planted fly-by, your drop, over the shoulder), squad put 17,000 out toward you at the cut and
  about 9,600 away at the controls; no READY / GO and no arena READY swing (the controls come at the intro's end);
  you land facing them. Their first 1.6 s standstill was the disc start sequence's freeze: with the intro on it is
  skipped (`acr_gen1_mspec_run.skip_start`), and `control_at` is set at the intro's end.

**Seen** headless on C2: hub opening frames, the intro's frames (project files `screens/custom-missions/hub-opening.png`,
`squad-intro-v2.png`), the squad's positions logged through the intro. ctest 53/53. The song: `missions: song 39`
in the log (the container import has no music).
**Not checked:** a real screen and controller; the song by ear.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Pieces: back to the mission list = in `missions.c` input
`MS_REPORT` return `MC_NONE` and drop `g_home_now`; no song = delete `music` from c2-salvage-squad.toml.

## 2026-12-08: Desert stages: black smoke trails instead of white

**Why.** Owner: "On desert maps can we make the trails black and smokey instead of white".

**Now.** On desert stages (`demo_stage_desert`: map 15, the Salvage Squad desert, and Sundown Desert, 81):
- CONTRAILS (when the row is on) are dark exhaust puffs that swell and drift up instead of thin white lines. They
  now also show on Sundown Desert (its dusk sky isn't "blue", so it had none). Same height/speed rules; a puff every
  60 units of flight, filled in along the path on slow frames.
- Missile exhaust (the disc's white ribbon) and rocket smoke are small black puffs too, for every AC and enemy.
- Other stages unchanged. `fx.{h,c}` `fx_set_desert` / `g_desert`; `main.c` passes it each frame. No new setting,
  no save, online or rules change. Details: docs/GRAPHICS.md "CONTRAILS".

**Seen** headless on C2 (map 15), still and chase camera (project files `screens/desert-smoke/`).
**Not checked:** Sundown Desert, a real device / CRT.

**Way back.** `git revert -m 1 <this PR's merge commit>`, or make `demo_stage_desert` return 0 (white trails come back).

## 2026-12-07: Far ground: one continuous sheet past the stage's edge (no round patches or gaps)

**Why.** Owner: "a longer draw distance is really great, but seeing this pattern in almost every stage kinda sucks"
(round floor patches with dark gaps beyond the stage, e.g. mission map 15's desert).

**Cause.** Every MoA `far.obj` (chunk 3; stages 3, 4, 6, 15, 20, 21, 24, 25, 32, 33, 39) is the same model: a round
16-sided sheet 11,750 units across with a square hole in its middle. `load_far` copied it into a 9 x 9 grid out to
the horizon, so past the stage's edge each copy showed as a round patch with a hole, with the sky colour in the gaps
between the circles. The PS1 never draws that far, so it never showed there.

**Now.** `demo_stage.c` `far_ground`: the one picture the sheet repeats (a quarter of its texture page) is cut out as a
repeating, mipmapped texture (`acr_render_texture` mode 3, GL and GLES; power-of-two sizes only) and laid over one flat
sheet: 4,000-unit squares from the stage's box out 40,000 units past it (all round the middle when the stage's floor
doesn't cover it, as on Ocean Platform). Same height (6 under the far plane), same light colour, 16 units a texel
(the stage floors' density). Squares stop at the stage's box edge, so Snow Bunkers' pits stay open. About 1,900
triangles instead of ~12,000 for the old tiles, so it's also cheaper on Android. No new setting; draw distance and
fog unchanged. Log line: `stage: far ground N triangles (...)`. A far.obj of another shape (more than one texture,
a non-power-of-two picture) keeps the old tiling.

**Seen** headless (MoA import) on all 11 stages, before and after from outside the stage's edge
(project files `screens/far-ground/`). **Not checked:** a real device / CRT.

**Way back.** `git revert -m 1 <this PR's merge commit>`, or make `far_ground` return 0 (the old tiles come back).

## 2026-12-08: Missions end the disc's way (no result words, fade to black); fight sounds restored on refresh

**Why.** Owner: "during missions as they resolve do not show win text. missions should fa[d]e to black after radio
transmission that has something like "ending combat mode" ... the players controls are locked and everything in
stage continues to run as AC returns to neutral state with gun lowered." And: no sound in missions or the arena.

**Now.**
- `main.c`, menu missions (`g_rogue_fight == 3`): from the ending request (`mission.end_ticks`: COM 153 "Battle
  over. Combat system disengaged." on a win, COM 158 / 157 on a failure) every pilot's controls are let go, the
  stage and units run on, the player side's gun aim is dropped (`g_aim_table = -1`: the animation's own lowered
  pose). Once decided: no WIN / LOSE word, no MISSION ACCOMPLISHED / ENTER TO GO ON; a 1.5 s fade to black
  (`MISSION_FADE_MS`), then the debrief at 2.6 s (`MISSION_END_MS`, was 4 s).
- `acr_import.c` refresh: the fight's sounds (`sfx/NN.wav`) are exported again when `sfx/01.wav` is missing
  (before, a refresh only made the menu clicks, so an import without them had silent fights).
- Testing aid: `ACR_UNITS_DOWN_AT` also downs a mission's squad ACs.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Smaller: drop `|| mission_ending_` from the input reset,
or the `g_rogue_fight != 3` conditions on the two result texts in `main.c`.

## 2026-12-08: Radar backing and fence arcs; downed squad keeps smoking; intro camera kept out of the tank

**Why.** Owner on Salvage Squad: "mission perimeter still not showing on radar", "intro clips through the tank a
bit", "when Salvage Squad are downed let's keep the smoke and sparks running on downed units".

**Now.**
- `battle_hud.c`: a black box at alpha 170 under the radar screen in **every fight** (the additive screen went
  pale over bright skies). For a mission fence (`area_far`), each side past the radar's range is a short arc on
  the rim toward it.
- `fx.c` `fx_set_down_smoke`: fighters in the mask keep the no-AP smoke and sparks once down; `main.c` sets it
  for the squad (fighters 1-3) in our missions, whatever DAMAGE SMOKE says.
- `acr_gen1_mspec_area_box` + `main.c` radar: a mission map's own area boxes (class 249: 1 warning, 2 limit) are
  drawn on the radar for any spec mission that has them (disc missions too), before the fence. C2's `fence` is
  14,300 (was 22,000), just inside box 2, so it holds you instead of the mission failing "Out of area".
- `main.c`: the mission intro camera goes through `cam_clip` (eye pulled in toward its look point at the first
  map face). New testing aid `ACR_SQUAD_AP`.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Smaller: put C2's `fence` back to 22000; remove the
mission-box branch of the radar in `main.c`; remove the backing `box(R, 260, 56, ...)` in
`battle_hud.c` if the radar looks too dark on night stages; set `fx_set_down_smoke(0)` in `main.c`.

## 2026-12-07: Salvage Squad all carry WG-MGA1

**Why.** Owner: "the sniper rifle and handgun are locking me down and making me unable to move. let's give all 3 MG-A1".

**Now.** `data/missions/acr/c2-salvage-squad.toml`: every squad hand weapon is 2 (WG-MGA1), was 6 / 3 / 8
(WG-RF/5, WG-MG500, WG-HG512). Right backs unchanged.

**Way back.** Put 6, 3, 8 back as the third value of the three `squad` lines.

## 2026-12-07: Squad ACs take full damage; map 15 sky; mission fog, dust and the squad intro

**Why.** Owner on Salvage Squad: "I don't think they're taking damage. Let's get the sky box fixed too and add a
dust and fog effect so the far out space beyond the perimeter [is] better hidden", and "can we have an intro for the
stage focusing on the 3 units ground boosting into the map in a formation then switch to the player dropping in".

**Now.**
- `acr_gen1_battle.c` `damage_by`: the missions' half damage only applies to team-0 fighters (you, a partner).
  Mission-file squad ACs (team 1) take hits whole; before, their 50% AP plus the halved hits made each take about
  70 rifle hits.
- `demo_stage.c` `k_backdrops`: map 15 (mission desert) gets our made-up backdrop (it had none: dark navy). That
  also gives it the backdrop haze (fog 18,000 to 39,000) for every mission on map 15.
- Mission-file keys `fog = [start, end]` (`missions_fog`, applied after the stage's fog in `main.c`) and
  `dust = true` (`fx_set_wind_dust`, `fx.c` `wind_dust`). C2: fog 7,000 to 28,000, dust on.
- Mission-file key `intro = "squad"`: `mission_intro.c/.h` (cameras, overlay), `main.c` (squad held on forward +
  boost, player held out of sight then dropped, skip puts everyone on their spots, radio line and height marker
  hidden during it). C2 uses it.

**Way back.** `git revert -m 1 <this PR's merge commit>`. Smaller: remove `intro`, `fog` or `dust` from
`data/missions/acr/c2-salvage-squad.toml`; drop the `15` row from `k_backdrops`; or drop `&& t->team == 0` in
`damage_by` to halve hits on the squad again.

## 2026-12-07: Mission fence on the radar, and it holds the ACs too

**Why.** Owner on Salvage Squad: "the map doesn't show the perimeter on radar". Map 15's desert has no boundary
boxes; the mission file's `fence` (22,000) only held disc units, not ACs, and wasn't drawn.

**Now.**
- `acr_gen1_battle.c` `fighters_fence`: every AC (player, squad) past a mission's fence is put back on its edge
  and its speed that way stopped (a wall, not out of area: no failure).
- The radar (`main.c` HUD) draws the fence like an arena's boundary: red limit at the edge, yellow 2,000 inside,
  for any mission file with a fence on a map without boundary boxes.

**Way back.** `git revert -m 1 <this PR's merge commit>`, or remove `fence` from the mission file.

## 2026-12-07: Salvage Squad's ACs at half AP and half attack

**Why.** Owner after playing C2: "salvage squad is too strong. reduce their health by half and damage to half. I
couldn't defeat any of them."

**Now.** New mission-file keys `squad_ap` / `squad_damage` (percent of the squad builds' AP and weapon attack,
default 100; applied in `main.c`'s mission sortie to fighters 1-3). C2 uses 50 / 50. The player's mission half
damage still applies on top.

**Way back.** Set `squad_ap` / `squad_damage` back to 100 (or remove them) in `data/missions/acr/c2-salvage-squad.toml`,
or `git revert -m 1 <this PR's merge commit>`.

## 2026-12-07: Human PLUS blade waves start at the blade arm (rules 43)

**Why.** Owner's play-test: "sword beam seems to hit offset to the right and not center ahead".

**Now.** The waves started at the *selected weapon's* muzzle (`muzzle_at`), so with a right-hand gun selected they
flew off to the right of the AC. The disc starts them at the blade line's base (ACG1PLUS `mapping/blade.md` 7: point A,
pb +0x38) and flies them flat along the facing. New fighter field `blade_at` (the left arm's hand on the standing
model, `fighter_blade` in `main.c`, 8-unit grid so online PCs agree; the match hash takes it); `wave_origin` in
`acr_gen1_battle.c` uses it, or the AC's middle when no model is loaded. So a wave now runs straight ahead from the
blade arm, slightly left of centre, as on the disc. Mouse aim plays no part (the wave follows the facing).
`ACR_REPLAY_RULES` 43 (older replays don't play on this build). Test: `test_gen1_battle` "wave starts at the blade arm".

**Way back.** `git revert -m 1 <this PR's merge commit>` (rules go back to 42).

## 2026-12-07: Keyboard and mouse controls (mouse aim, WASD strafe)

**Why.** Owner: "lets add keyboard and mouse controls so I can test on pc", then "space should be boost, click for
weapons, wheel to swap weapons or tab. WASD for movement, tab for weapon change, mouse for look".

**Now.** (docs/KEYBOARD-MOUSE.md)
- The mouse turns the AC and tilts the view for player 1 (MOUSE AIM, on as standard). It fills Dual Analog's
  right-stick bytes, so it is never faster than the legs' turn or AC1's look speed; the sim, rollback pad and
  replays are unchanged.
- Mouse buttons: left click fires, right click blade, wheel switches weapon, middle click switches target.
- Standard keys move to WASD: A / D now strafe, Q / E turn (arrows still turn). An untouched old `controls.toml`
  moves over on load (`key_layout = 2`).
- CONTROLS page: the KEYBOARD tab is now KEYS+MOUSE, each action row can take a mouse button (Delete clears it),
  plus MOUSE AIM, MOUSE SPEED (1-10) and MOUSE Y rows.

**Way back.** `git revert -m 1 <this PR's merge commit>` (keys go back to A / D turn, Q / E strafe; a
`controls.toml` saved meanwhile keeps its keys, and its `mouse_*` lines are ignored). To keep the new keys but
stop mouse aim without code: MOUSE AIM OFF on the CONTROLS page.

## 2026-12-07: Salvage Squad's squad is built from the owner's UTUROA card (enemy ACs from builds)

**Why.** Owner on C2's first squad (Enter Factory's AC from map 18): "that's a poor choice, thats one of the main
villains of the series. I want this to be the base of 3 units who share the same paint scheme. no emblem required",
with arm weapon R and back weapon R filled and varied, and themed names.

**Now.**
- Mission files can bring a **squad** of up to three enemy ACs from an AI Battle card: `squad_card`, `squad_paint`,
  `squad = [...]` (`acr_gen1_custom.c`; docs/missions/CUSTOM.md). They fly as fighters 1-3 (`main.c` mission
  sortie: `missions_squad`, each with its own AI preset, spot and paint, no emblem); `all_destroyed`
  (`acr_gen1_mspec.c`) counts team-1 fighters still standing. Such a mission is flown alone for now (the partner
  gate says "THIS MISSION IS FLOWN ALONE FOR NOW.").
- C2 Salvage Squad: M45 / TAURUA, Seven Sisters / MATARII, Red Star F / FETUURA, the UTUROA card's build and paint with
  different hand and right back weapons; the map 18 borrowed units are gone from C2 (`add_from` / `add` stay in
  the format).
- `ACR_MISSION_WATCH_UNITS` also logs each enemy AC (team, AP, place, target, weapon, kneeling, energy).

**Way back.** `git revert -m 1 <this PR's merge commit>` (C2 goes back to the three map 18 units); disc missions
never have a squad, so nothing else changes.

## 2026-12-07: C2 Salvage Squad (wrecked tank, three-AC squad) and new mission-file keys

**Why.** Owner: "Can we do 15 but make the tank already destroyed and smoking. Player encounters a squad of 3 AC's
and had to take all 3 of them down", with the low-AP smoke and sparks where the guns were and the guns "darker and
not move".

**Now.**
- New mission `data/missions/acr/c2-salvage-squad.toml` (listed after C1 in ARMORED CORE [R]).
- New mission-file keys (`acr_gen1_custom.c`, docs/missions/CUSTOM.md): `wrecked` (left out of the fight, drawn at
  2/5 brightness, smoke and sparks from `fx.c` `wreck_smoke`), `add_from` / `add` (units borrowed from another
  map's layout, joined by `demo_units.c` `join_added` as placements 50+ of type 100+), `fence` (`acr_gen1_mspec.fence`,
  `acr_gen1_battle.c` `unit_fence` after every unit move; 0 = off, so disc missions are unchanged).

**Way back.** `git revert -m 1 <this PR's merge commit>`; or delete `c2-salvage-squad.toml` to drop only the mission
(the new keys do nothing in a file that doesn't use them).

## 2026-12-07: Warehouse Raid fixes after the first play (turrets, leftover Evil Kiss, MT strength)

**Why.** Owner: "I don't think the cannons spawned. Also there's an ac on the map that is not tangible and doesn't
move" and "Enemy MTs are also really strong and have have heavy impact".

**Now.**
- Placements a mission file leaves out are not drawn either (`demo_units.c`, `left_out`): Evil Kiss is gone.
- New mission-file settings `enemy_damage` / `enemy_impact` (percent of the disc's; `acr_gen1_mspec.foe_damage` /
  `foe_impact`), applied when units join: unit attacks and impacts, enemy-AC weapons and blades. C1 uses 50 / 50.
  Disc missions are unchanged (their specs leave them at 0 = 100%).
- C1's briefing says the turrets hang high on the store hall's walls (they were there and firing, above the view).
- Testing aids: `ACR_PLAYER_AT` / `ACR_PLAYER_FACING` (start somewhere else in a mission), `ACR_MISSION_WATCH_UNITS`.

**Way back.** `git revert -m 1 <this PR's merge commit>`; or set `enemy_damage` / `enemy_impact` back to 100 in
`data/missions/acr/c1-warehouse-raid.toml`.
## 2026-12-07: [Gen2] Gen 2 opponents lock on with their own AC2 FCS

**Why.** Shared engine work from the Gen 2 roadmap: lock-on range. A Gen 2 opponent locked on with the Gen 1 FCS its
build copied from the player, so its range and sight box were Gen 1's, not its AC2 FCS's.

**Now.**
- acr-import writes each Gen 2 AC's FCS lock classes (`fcs_class_0..3`, `fcs_max_locks`) into its `build.toml`, and
  each AC2 weapon's lock class, most locks and lock time (`gen2_lock_class`, `gen2_max_locks`, `gen2_lock_time`)
  into its part's `[gen2]` section. Format: `docs/research/gen2-fcs.md`.
- `src/gen2/acr_gen2_fcs.c`, applied to fighter 1 when it is a Gen 2 opponent (`main.c` `gen2_fit_fcs`): lock range
  = min(FCS class range, the weapon's range), the sight boxes from the FCS's degrees, missile lock time and most
  locks. AC2 rockets and the flamethrower never lock. Gen 1 ACs and weapons are unchanged.
- Needs a fresh Armored Core 2 import (RE-IMPORT DISC); an older import keeps the Gen 1 FCS.

**Way back.** Remove the `gen2_fit_fcs` call in `SETUP_FIGHTER`.

## 2026-12-07: [Gen2] Gen 2 opponents lunge with the blade by AC2's rules

**Why.** Shared-engine work in the Gen 2 roadmap: the blade's lunge. A Gen 2 AI opponent's swing moved the Gen 1
way (the Gen 1 lunge dragged the AC2 body along, re-syncing it every step), not AC2's.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- The AC2 body does the swing (`acr_gen2_move.c`, states 11-13, read from SLUS_200.14; `gen2-movement.md`, "The
  blade"): a wind-up to the arms' own lunge frame, then straight ahead at 3 m a frame (648 km/h), braking from
  motion frame 10 unless forward is held, dead stop on frame 19, the recovery (8 frames locked). It turns to a locked
  target at its top turn speed. The air slash flies at where the target will be, at up to the air top speed, and
  drops or climbs to its height.
- AC2's rules decide whether a swing starts (energy above the blade's cost, the wait after a lunge, the state); the
  Gen 1 battle swings with it and still owns the hit. The lunge stops at the target's body.
- acr-import writes each AC's swing timing (arms w15, w18) and its blade's cost and wait (w8, w10) into
  `build.toml`. Older imports: frame 7 and no AC2 cost or wait.
- The Gen 2 model plays its swing motions (49, 50).
- Normal builds: no change.
- Checked: build and ctest (51) with `ACR_GEN2` on; new blade tests in `gen2_move` and `gen2_link`; acr-import on the
  AC2 split files. Not play-tested.

**Way back.** Revert this PR.

## 2026-12-07: [Gen2] Finished AC2 opponents: every leg type, weapon arms, shields, cannon fold, Stoic (roadmap step 2, part 3)

**Why.** The rest of roadmap step 2: the AC2 opponents on non-two-legged legs stood still, ten Ravens' weapon arms
didn't fire, shields and cannon folding were missing, and rank 13 wasn't built.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- Motion fix for every Gen 2 AC: a motion key's second word is the frames to the next key, not its frame, so every
  clip stopped after two keys. Walks, boosts and turns now play in full.
- Heavy reverse joint, four-legged, caterpillar and hover legs are animated (their node maps and leg parents) and
  stand on the floor.
- Weapon arms (EAW-MG-03, EAW-BZD, EAW-DC10, ZAW-XP/T9, ZAW-SPLASH, ZAW-LC/NPM, EAW-H801, EAW-S604) are their right
  B models (365-373, by texture) and fire their own AC2 gun as a Gen 1 weapon arm (`parts/arms/gen2-ai`,
  `arms_part`).
- Rank 13 Stoic is built (its arms are B 373): all 57 Ravens.
- Shields are drawn on the left arm (they don't block yet).
- Back cannons fold their barrel up unless they are the picked weapon (a stand-in: AC2's own fold isn't decoded).
- Normal builds: no change.
- Checked: build and ctest with `ACR_GEN2` on and off; acr-import on the AC2 split files (57 Ravens, every leg type's
  clips), poses drawn from ac.glb.

**Way back.** Revert this PR and re-import. Older imports keep working (no `arms_part` / fold lines: no change).

## 2026-12-07: [Gen2] Armored Core 2's arena: climb AC2's ladder with your Gen 1 AC (roadmap step 4)

**Why.** Roadmap step 4: the AC2 rank ladder climbed by a Gen 1 player, with challenges, rewards and menus, on ACR's
Master of Arena arena flow.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- A new arena, AC2 ARENA: GARAGE > AC2 ARENA, or the last row of the ARENA list. Your garage AC starts at rank 50
  and climbs AC2's ladder of Ravens (ranks 1-49), with the ladder, profile, challenge window, VS screen and result
  screen the other arenas use. The Raven is drawn and fights as GEN 2 TEST's opponent does (AC2 movement, energy,
  AP, heat, its own weapons), flown by its own pilot. Stages: the eight AC2 arenas in the challenge window.
- AC2's own rules, read from the game's code (docs/research/gen2-arena.md "The ladder"): only the Raven just above
  you can be challenged; a win swaps your two places; a Raven you beat can't be fought again; the first win pays
  his prize x 100 credits into your garage. No prize parts (none on the USA disc).
- Rank 13 (Stoic) isn't built by acr-import yet: he is kept out of the list and rank 12 is next from 14.
- acr-import: the rank table is read the right way round (row = Raven, value = starting rank). Six Ravens were in
  each other's ACs (17/22, 24/35, 30/34): Higher Force now flies Bipolar at rank 17, Super Sonic Laser Blade at 22,
  and so on. Re-import the Armored Core 2 disc to get it.
- AC2 Ravens' emblems (emblem.png) show on the VS screen and, once beaten, in EMBLEM's WON tab.
- One player only for now: split screen and online refuse AC2 ARENA challenges with a message.
- Normal builds: no change (the arena list and saves are the same; `ACR_GEN1_ARENA_COUNT` is 11, the AC2 arena has
  no opponents there).
- Checked: build and ctest with `ACR_GEN2` on and off (new `test_ac2_arena` in gen1_arena, gen2_arena updated);
  acr-import on the AC2 split files: 56 Ravens at their right starting ranks.

**Way back.** Revert this PR. Saves keep working: an arena.toml with the AC2 arena in it reads in older builds
(arena 10 is skipped).

## 2026-12-07: Our own missions from mission files; first one, C1 Warehouse Raid

**Why.** Owner: "I don't think the missions are worth all the effort we're putting in. Can we generate our own
missions using the in games maps and making up our own scenarios that tries to replicate enemy placement". Plan:
https://claude.ai/artifact/65oXLXQFiSHTCebPwTicx5 (owner picked "Standard variant only first").

**Now.**
- New `src/gen1/acr_gen1_custom.{h,c}`: reads a mission file (`data/missions/acr/*.toml`, built into the program
  next to the specs) and turns it into a mission spec: the units and drop of a disc mission's layout on the same map,
  minus the placements it removes, with the file's own win and clock in place of the disc rules.
- Specs can leave placements out (`acr_gen1_mspec.leave_out`; `demo_units.c` doesn't make them).
- The MISSIONS list puts our missions after P4 in the ARMORED CORE [R] folder (`acr_gen1_missions_build`); the list
  holds 64 rows (was 48). Their briefing says "ARMORED-CORER MISSION."
- First mission, C1 Warehouse Raid (Murakumo Millennium, map 8, 24,000 C, 4:00): destroy Cavern Invasion's six
  cannon turrets; Evil Kiss is left out. How-to and status: `docs/missions/CUSTOM.md`.
- Testing aid `ACR_UNITS_DOWN_WAITING=1` (with `ACR_UNITS_DOWN_AT`) also destroys enemies waiting for their section.
- The disc missions are unchanged.

**Way back.** `git revert -m 1 <this PR's merge commit>` removes it all. To hide only the missions, delete the files
in `data/missions/acr/`.
## 2026-12-07: Meteorite mission: the meteor falls, the crater forms, Regulon stays on the map

**Why.** Owner played Recover Meteorite (MoA mission 4): "the meteor never falls or creates a crater and enemy AC
doesn't move or behave normally. I lost due to chasing him but he was way out of bounds. also he lacks animations."

**Now.**
- Importer (`tools/acr_import/acr_stages_moa.c`): each breakable section's wreck model (disc data +0x10, box at
  +0x14..+0x23) is exported as an extra area, kept out of sight until its section breaks. Mission maps also export
  MoA's extra models (map file chunk 0) as `extra.obj` (map 4: the meteorite, model slot 72). An import without the
  new `(wreck area: ` line in `gimmicks.txt` is refreshed on start (`acr_import.c`).
- Breakables (`acr_gen1_gimmick.c`): a section with a wreck swaps to it when it breaks (drawing and collision).
- Mission runner: new `fall` action (a model flies from one stage point to another at a set speed), `fade` from
  white, and `put_at` in a film's moves (a placement put at a literal spot). The renderer draws the fall and the
  mission fades (they were sent but not drawn before).
- `moa-m04.json`: the start film's meteorite falls from point 6 to point 5 (disc film 0 hook: tick 150, speed 128),
  white flash, the eight crater sections (5, 20, 30, 51, 60, 61, 70, 75) break into their wrecks, fade back from
  white. Regulon's film puts him at (-8000, 0, 4000) facing 0x800 (disc cutscene 1), inside the combat area; his own
  placement (-13000, 10000) is outside it.
- Enemy ACs (`acr_gen1_battle.c`, all missions): a two-legged enemy AC standing or walking now brakes on the ground.
  Gun recoil pushed him and nothing slowed him down, so a rapid-fire AC like Regulon slid off the map in his standing
  pose and fell forever. Marked a guess in the code (the disc's brake call for this state isn't pinned yet).
- Checked headless: the meteor falls in front of the player, the flash, a crater about 750 deep with the rock in it,
  its walls stop the player; Regulon over two minutes stays within x -13169..5391, z -12451..5027, walking,
  boosting and jumping with his animations (before: slid to (-22687, -18006) and fell). ctest 49/49 with updated
  mission 4 checks. Not checked: a real screen; enemy AC boost flames, dust and sounds (not built yet).

**Way back.** Revert the PR (`git revert -m 1 <merge commit>`). The importer refresh then no longer triggers;
leftover wreck / extra files in an import are ignored by the old code. To undo only the slide fix, remove the
`eac_brake` call at the end of `eac_biped_ground`.

## 2026-12-07: [Gen2] Armored Core 2's arena Ravens as GEN 2 TEST opponents (roadmap step 3, part 1)

**Why.** Roadmap step 3: the AC2 arena Ravens taken from the disc (names, ranks, builds, emblems, AI behaviour) and
fed into ACR's AI builder.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- acr-import reads AC2's rank table (AC2DATA.BIN 2200) and each Raven's record (2200 + k): 56 of the 57 Ravens are
  built in `gen2/ac2/arena/RR-<pilot>/` (rank 13 has arms with no in-game model on the disc) with `raven.toml`
  (pilot, AC, rank, prize, parts, paint, description), `emblem.png`, `ai.toml` and `ac2-ai.toml` (their AI tables
  as on the disc). Format: `docs/research/gen2-arena.md`.
- `ai.toml` is the Raven's pilot for ACR's AI builder (the six sliders and skill), a first mapping from its own
  behaviour weights. GEN 2 TEST flies a Raven with it in place of BALANCED.
- The Ravens follow the seven test builds in `acs.toml`, top rank first, named "RANK. PILOT - AC". GEN 2 TEST:
  BACK + RB / BACK + X (keys `]` / `[`) go to the next / previous AC2 opponent and start a fresh round. SETTINGS >
  TEST OPPONENT > GEN 2 OPPONENT lists them too.
- Ravens wear and fire their own laser blades and back units (the step 2 part 2 parts). A Gen 2 AC may now have no
  booster (caterpillar legs) or no right-arm gun (its hand stays empty); inside, extension and shields count for
  weight and drain. Roster up to 72 ACs.
- Normal builds: no change.
- Checked: build and ctest with `ACR_GEN2` on and off (new test `gen2_arena`); acr-import on the AC2 split files, every
  Raven's build and pilot read back.

**Way back.** Revert this PR. Older imports keep working (the seven test builds only).

## 2026-12-07: [Gen2] Gen 2 AI opponents: blades, back weapons, overboost, boosters (roadmap step 2, part 2)

**Why.** Roadmap step 2, round 2: the Gen 2 opponents only had their right-arm gun, wore one booster model and
never overboosted.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- acr-import writes AC2's five laser blades and 22 back weapons (missiles, rockets, cannons) as hidden Gen 1
  parts (`parts/blade/gen2-ai` index 10-14, `parts/back/gen2-ai` index 80-110) with AC2's own attack, ammo,
  reload, range, heat and blade energy. How they fly, lock and look comes from a Gen 1 part of the same kind
  (new `behave_as` key in demo_data.c: the Gen 1 part's lines the file doesn't set itself).
- Six of the seven Gen 2 ACs now carry a blade and/or back units (the test AC is unchanged), each within AC2's
  weight limit and energy output; they are drawn on the AC (blade on the left hand, back units on the core's
  back mounts) and the opponent fights with them.
- Each AC wears its own booster model (seven AC2 booster models matched to the seven boosters in order: a best
  guess, docs/research/gen2-models.md).
- The AI overboosts: it lights the overboost when the target is far (over 250 m) and its energy is near full,
  and puts it out up close (under 100 m) or when energy runs low.
- Normal builds: no change. Other leg types (heavy reverse joint, four legs, caterpillar, hover) are still not
  animated, so no Gen 2 AC uses them yet.
- Checked: build and ctest with `ACR_GEN2` on (new checks in `gen2_acfile` and `gen2_link`); acr-import run on the
  AC2 split files; the blade and back parts read back through demo_data.c with a Gen 1 stand-in part.

**Way back.** Revert this PR. Older imports keep working (the opponents fight with their arm gun only).

## 2026-12-07: [Gen2] AC2 arenas get their own distance fog

**Why.** Known gap from the AC2 arena stages: the fog numbers on the disc weren't understood, so the arenas had none.

**Now.**
- Read: the fog is a + b / depth with a, b made from a near and far distance (157: exactly 300 to 600 AC2 units).
  acr-import writes `fog = [r, g, b, start, end]` (world units) and `fog_ab` to each AC2 stage's `stage.toml`.
- Gen 2 builds: AC2 stages draw with that fog (154 and 157 are dark, close fog arenas; 151's sea fades to sky blue).
  Needs a re-import of the AC2 disc. Gen 1 stages unchanged.
- Surface classes looked at: they are bit flags found on floors and walls alike, so floors and walls stay by slope
  (`docs/research/gen2-stages.md`).
- Checked: build and ctest with `ACR_GEN2` on; export of all eight stages.

**Way back.** Revert this PR (the stages go back to the engine's usual haze).

## 2026-12-07: [Gen2] Gen 2 AI opponents built from AC2 parts (roadmap step 2, part 1)

**Why.** Roadmap step 2: full AC2 builds assembled from parts as AI-controlled opponents, with Gen 2 movement,
energy, heat and weapons. Until now there was one hard-wired test AC, with its numbers typed into the code and a
Gen 1 weapon set copied from your own AC.

**Now (Gen 2 builds only, `ACR_GEN2`).**
- acr-import assembles seven AC2 ACs from shop parts (`gen2/ac2/test-ac`, `gen2/ac2/acs/NN-*`, listed in
  `gen2/ac2/acs.toml`): model, motions, gait, and a `build.toml` with every number the Gen 2 rules read, taken from the
  parts' records on the disc. The test AC read this way gives exactly the hand-typed test numbers (new test
  `gen2_acfile`).
- Motions now also load for mid and light humanoid legs and light reverse-joint legs (their motion sets have 32
  nodes in the same layout).
- All 25 AC2 right-arm weapons are written as Gen 1 hand parts (index 40-64). ZWG-RF/37 stays in `parts/hand/gen2`;
  the others go in `parts/hand/gen2-ai`, which no shop, garage or list shows.
- SETTINGS > TEST OPPONENT > GEN 2 OPPONENT picks the AC GEN 2 TEST fights. That AC moves, drains energy, overheats
  and takes hits by its own parts, and fires its own AC2 arm weapon (no Gen 1 blade or back units).
- Every Gen 2 AC uses the same metre scale (x83.5: 1 m = 20.875 Gen 1 world units), so their heights differ as in AC2.
- Normal builds: no change.
- Checked: build and ctest with `ACR_GEN2` on; acr-import run on the AC2 split files.

**Way back.** Revert this PR. Older imports keep working (only the test AC, as before).

## 2026-12-07: [Gen2] Armored Core 2's eight arena stages in GEN 2 TEST

**Why.** Gen 2 roadmap step 1: AC2's arena stages, from the disc, with their geometry, textures, collision and
original lighting, playable with a Gen 1 AC.

**Now.**
- acr-import (Armored Core 2 import) also writes AC2DATA.BIN 150-157 to `gen2/ac2/stages/<file>/`
  (`tools/acr_import/acr_stages_ac2.c`; format in `docs/research/gen2-stages.md`).
- Gen 2 builds: stage ids 1150-1157 load them. GARAGE > GEN 2 TEST starts on the first; BACK + D-pad LEFT (F7)
  goes to the next. AC TEST goes back to its own stage.
- `demo_stage.c` with `ACR_GEN2`: more texture batches and sky models, extra `visual-N.obj` files, colour per point
  for AC2 stages, fog colour behind a stage with no sky. Gen 1 stages draw as before.
- Normal builds: no change (all behind `ACR_GEN2`; the importer only adds files under `gen2/`).
- Checked: build and ctest with `ACR_GEN2` on, the changed files built with it off; the eight stages exported from
  the split disc files, both starts of each on a floor.

**Way back.** Revert this PR. Old imports keep working; the extra `gen2/ac2/stages` folder is ignored.

## 2026-12-07: [Gen2] Gen 2 project setup: test app, GEN 2 TEST menu, gen2 label

**Why.** Roadmap step 0 for the Gen 2 project (AC2 arena and stages): the owner tests on a Retroid Pocket 5, and
there was no way to get a Gen 2 build on it; the roadmap asks for a Gen 2 test menu behind the flag.

**Now.**
- Android `-Pgen2` builds "ACR Gen 2" (`ACR_GEN2` on, its own package, installs beside the normal app). CI builds it
  on every push as a workflow artifact only; no release carries it (owner: not published until a substantial release).
  Its updater doesn't update it.
- GARAGE > GEN 2 TEST (Gen 2 builds only): AC TEST against the Gen 2 test AC, AI flown.
- GitHub label `gen2` made and put on the earlier Gen 2 PRs. Docs: `docs/GEN2-GATE.md`.
- Normal builds: no change (the menu entry and the test app exist only with the flag on).
- Checked: build and ctest with `ACR_GEN2` off and on.

**Way back.** Revert this PR.

## 2026-12-07: Two-legged idle thump removed

**Why.** Owner listened: "Idle sound is wrong. Remove it.. turning sound is fine."

**Now.**
- `sfx.c` is back to how it was before PR #338: two-legged ACs make no idle sound. Turning hums and the four-legs /
  caterpillar drive drone are unchanged. The `ACR_SFX_LOG` clock print goes too.
- Docs keep the disc read (docs/feel/sound-hud.md), marked as not played by the owner's choice.
- Checked: build and ctest.

**Way back.** Revert this PR to bring the thump back.

## 2026-12-07: Smooth slow walking on Dual Analog (second try)

**Why.** Owner: slow Dual Analog walking looked jittery. The first try (PR #337) made it worse and broke full-tilt
diagonals, and was reverted (PR #340, merge 70dddd1). Cause of the jitter: on a part push the sim moved a whole walk
frame on some ticks and nothing on others, and the pose froze between. #337's bugs: the disc's walks are 2-frame
steps, and what was left over at each step's end was not moved until a catch-up tick (uneven every other tick); and a
full diagonal push (stick length ~125 after shaping) went down that part-push path.

**Now.**
- `walk_step` / new `walk_lead` (src/gen1/acr_gen1_sim.c): each tick of a part push moves its share of the coming
  frame, and the leftover at a step's end leads into the next step once the pad has picked it. Each frame still
  covers exactly its own ground; the walk's speed is unchanged.
- `ACR_DUAL_MOVE_FULL` 124: a stick length from 124 up is a full push (full diagonals walk exactly as the buttons).
- Renderer: the walk pose is drawn part way into its frame (`acr_gen1_walk_frame`), also on a new animation's first
  frame.
- AC fields `walk_done_x`, `walk_done_z` (in the match hash), `walk_last`. `ACR_REPLAY_RULES` 40 -> 42 (41 was #337;
  41 builds can't meet this one online).
- Checked frame by frame at 60 fps on the disc's walk sets (harness on `acr_gen1_ac_step`): half push, quarter push,
  half diagonal, strafe and back: no frames standing still (was 1 in 3 at a half push), per-frame movement as even as
  a full push's, pose advancing evenly; full straight and full diagonal identical to before. ctest 49/49 with new
  gen1_sim checks (every tick of pushes 40..120 moves its share, a full diagonal stick walks exactly as the buttons;
  both fail on #337's code). Not checked: a real pad (owner to play-test).

**Way back.** Revert the PR (`git revert -m 1 <merge commit>`); replays and online go back to rules 40.

## 2026-12-07: Reverted "Smooth slow walking on Dual Analog" (PR #337)

**Why.** Owner play-test: slow analog walking got worse, and diagonals became jittery at full tilt (a full diagonal
push shapes to a stick length of about 125, not 127, so it took the part-push path).

**Now.** Main walks exactly as before PR #337 (`ACR_REPLAY_RULES` back to 40). A new fix follows separately.

**Way back.** `git revert` this revert's merge commit to bring PR #337 back.

## 2026-12-07: Two-legged idle thump

**Why.** Owner remembered movement sounds while idling and turning. Turning (all legs) and the four-legs /
caterpillar drone were already in; the two-legged ACs' idle sound was left out because the static read couldn't
say what the game does with it. Now settled from the disc code (docs/feel/sound-hud.md, "The two-legged idle thump").

**Now.**
- Two-legged ACs play sample #01 (the footstep) at the drive's volume and pitch, then wait 1 s and play it again:
  about every 1.6 s, standing, walking or flying, as Master of Arena's voice manager does. Louder and higher while
  ground boosting. Presentation only (`sfx.c`); fights, replays and online are untouched.
- `ACR_SFX_LOG=1` now prints the mix clock with each held sound that starts.
- Docs: sound-hud.md gains the voice-manager read and an AC1 comparison (AC1 has no repeating thump; its turning
  hum is about twice as loud as MoA's).
- Checked: ctest 49/49; headless `--test` fight on Green Silo with `ACR_SFX_LOG=1` (thump every 1.6-1.7 s of mix
  clock). Not listened to on real speakers.

**Way back.** Revert the PR (merge commit a2f50a3, PR #338: `git revert -m 1 a2f50a3`): the thump goes, nothing else
changes.

## 2026-12-07: Pre-fight intro fixes (opponent first, Ocean Platform glide)

**Why.** Owner play-test: on Ocean Platform the intro started below the floor and the ACs weren't visible until
the close-ups; and the close-ups should show the opponent's AC first, then the player's, then go to the fight.

**Now.**
- Close-ups swapped: 5.0-8.5 s the opponent's AC (amber plate), 8.5-12 s the own AC; the wide shot and READY as
  before. Split screen: each half its own opponent first.
- Glide looks at the opponent (a little below mid-screen) instead of the ground ahead, and on a big field it
  flies only the last 3000 units, ending 2400 short of the opponent (Ocean Platform's ACs are 19000 apart, so they
  were specks). The match card moved up (HUD y 50-220, was 150-320) so it no longer covers that AC; placement (main.c) also tries lower and higher
  glides and wide shots, and marks down spots whose eye has stage above it when the ACs are in the open.
- Run-time camera: the eye is pulled in toward the look point only when it or the look point is under cover, and
  clamped to a ceiling only when the look point is under one (on Ocean Platform both used to put the eye under the
  rig deck). Floor clamp unchanged.
- Checked: ctest; headless stills of all 13 named stages at 1.0, 3.8 and 13.0 s (opponent in view under the card
  on all 13), and the plate order on Ocean
  Platform. Not checked on a real screen.

**Way back.** Revert the PR (merge commit e56e46b, PR #335: `git revert -m 1 e56e46b`). Only
fight_intro.c/.h and the intro placement in main.c change; fight rules, replays and online are untouched.

## 2026-12-07: Pre-fight intro (FIGHT INTRO)

**Why.** Owner: a pre-fight intro like a later Armored Core's (from their recording), without the commentary and
with slower camera moves; at READY the camera works its way into the fight angle and the HUD fades in; at GO both
players get control together, in split screen and online.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains FIGHT INTRO: ON (standard) / OFF. settings.toml `fight_intro`.
- Arena and VS fights (split screen, online; first round only) open with a 14 s intro: a glide over the field with
  the match card, each AC up close with its name, a wide shot from behind; A (or blade / switch) skips it for
  everyone. READY then swings the camera into place and fades the HUD in; GO as before. docs/FIGHT-INTRO.md.
- Fight rules: `acr_gen1_match_rules.intro_ms` (the round starts that far before READY, held as READY), the skip
  read from the shared controls. `ACR_REPLAY_RULES` 39 -> 40 (with the intro off a fight is unchanged: the replay
  test's fixed fight has the same hash). Online: the host's row, one byte added at the end of the welcome packet.
- Renderer: `acr_hud_fade`; scaled HUD text samples a hair inside each glyph (it could show a sliver of the next one).
- Testing aids: `ACR_NO_INTRO=1`, `ACR_INTRO_TEST=1` (with `--test`), `ACR_INTRO_AT=ms`.
- Checked: ctest (rollback test has the intro: held controls, skip by player 2, GO, in step over a bad network);
  headless stills at 640x480 on Red Dusk Town, Green Silo, Pillar Hall and Forest, one view and split screen.
  Not checked: a real online pair or a pad on a real screen.

**Way back.** Turn the row OFF (the fight then starts as before), or revert the PR (merge commit 9aa8c84, PR #333:
`git revert -m 1 9aa8c84`). Older builds ignore the `fight_intro` line in settings.toml. Online, both PCs need the same build anyway
(the rules number changed).
## 2026-12-07: DAMAGE SMOKE and WATER SPLASHES

**Why.** Owner approved two more of the offered flourishes: smoke from damaged ACs, and water splashes.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains DAMAGE SMOKE and WATER SPLASHES: OFF (standard) / ON. settings.toml
  `damage_smoke`, `water_splashes`.
- `fx.{h,c}`: `fx_set_damage_smoke`, `fx_set_water_splashes`, `damage_smoke`, `water_steps`, `shot_water`,
  `small_splash`; `shot_ended` calls `shot_water` for shots that end on the stage. `main.c` passes the rows.
  Rules and numbers: docs/GRAPHICS.md.
- Testing aid (`main.c`): `ACR_AP_PCT=N` starts player 1 at N% of its AP.
- Checked: ctest 49/49; headless Ocean Platform, walking in the sea at 15% AP, firing into the water.

**Way back.** Revert the PR (merge commit c7e6704, PR #331: `git revert -m 1 c7e6704`). The rows go away;
older builds ignore the two lines in settings.toml. No save, online or rules change.

## 2026-12-07: LANDING DUST and BOOST DUST

**Why.** Owner: dust on landing, a splash instead when landing in water; dust (and sparks) on ground boosts.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains LANDING DUST and BOOST DUST: OFF (standard) / ON. settings.toml
  `landing_dust`, `boost_dust`.
- `acr_gen1_stage.{h,c}`: `acr_gen1_stage_water_probe` (the floor probe's column search, flag-1 surfaces
  only; the floor probe itself unchanged, now sharing `probe_column`).
- `fx.{h,c}`: `fx_set_landing_dust`, `fx_set_boost_dust`, `ground_fx`, `landing_fx`; parts gain `grav`; a
  generated soft puff sheet `SH_PUFF`. `main.c` passes the rows. Rules and numbers: docs/GRAPHICS.md.
- Testing aid (`main.c`): `ACR_HOLD_BOOST_AT=ms` holds `ACR_HOLD`'s booster back until then.
- Checked: ctest 49/49; headless Green Silo landing / ground boost / slide and Ocean Platform splash.

**Way back.** Revert the PR (merge commit 58327c6, PR #330: `git revert -m 1 58327c6`). The rows go away;
older builds ignore the two lines in settings.toml. No save, online or rules change.

## 2026-12-07: CONTRAILS

**Why.** Owner: on blue-sky stages, flying could leave a trail like a plane's, only while the boosters run,
maybe above a height and speed.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains CONTRAILS: OFF (standard) / ON. settings.toml `contrails`.
- `fx.{h,c}`: `fx_set_contrails`, `contrail`, `draw_contrails`; `demo_stage.{h,c}`: `demo_stage_blue_sky`;
  `main.c` passes the row (blue-sky stages only). Rules and numbers: docs/GRAPHICS.md "CONTRAILS".
- Testing aids (`main.c`): `ACR_HOLD`'s boost and fire count from the first frame (no let-go needed);
  `ACR_HOLD_MOVE_AT=ms` holds move / turn / strafe back until then; `ACR_CAM_AT="x,y,z"` a still camera
  that watches the AC.
- Checked: ctest 49/49; headless Ocean Platform, row on and off, still camera and chase camera.

**Way back.** Revert the PR (merge commit 1f626a3, PR #328: `git revert -m 1 1f626a3`). The row goes away; older builds ignore the
`contrails` line in settings.toml. No save, online or rules change.
## 2026-12-07: GLOW on laser bolts and blades

**Why.** Owner: can beams and lasers glow too. GLOW put one halo at an energy shot's head only, and none on
laser blades.

**Now.** Under the same GLOW row (OFF by default, nothing changes with it off), `fx.c` `draw_halos`: three more
halos down each ENERGY streak (laser rifles, beam cannons), fading toward the tail; five along a lit laser blade,
in the blade's colour, steady through the beam's strobe. docs/GRAPHICS.md has the sizes.
Checked: ctest 49/49; headless WG-XFwPPk shots and a blade swing, GLOW off and on.

**Way back.** Revert the PR (merge commit a310cf3, PR #327: `git revert -m 1 a310cf3`). No save, online or rules change.
## 2026-12-07: XCL-01's and XXL-D0's boosters sit where the disc puts them

**Why.** Owner: on XCL-01 the booster sat too high, inside the core. ACR drew every booster from the XCA-00 sets'
copy (two pods) and, for XCL / XXL cores, hid one pod and slid the other to the middle of the back
(`demo_model_single_booster`), at the two-pod height. On the disc each body set holds its own copy of every
booster (docs/research/gen1-models.md; ACG1PLUS `pa-archives.md` §2, "copies are per body"): the XCL-01 sets'
copy is one booster, centred and about 50 units lower (sets 14 / 17 / 51 move the mount itself to x 0, y -572),
its piece 1 a hidden one-triangle marker. The XCH-01 sets' copy also sits 12 units lower.

**Now.**
- `acr-import` writes each booster's per-set copies as it already did for back units (`export_variants`:
  `models/booster/NN/set-MM/`, `variant_NN` lines in part.toml). The game's loader already picks them.
- Older imports get the part models again on the next start (`acr_import.c`, booster 00 without `variant_`).
- `demo_model_single_booster` leaves a copy that already has its marker alone; older imports still get the old move.
- XXL-D0 (owner: "check the other core with a single booster"): it exists only in the XCA-00 sets (Master of Arena
  looks cores 3 and 4 up as core 0; ACG1PLUS `pa-archives.md` MoA-only models), whose booster copies are both
  pods, and nothing found hides one. So the disc draws both pods, mostly inside the core, their ends showing below
  it. `demo_core_single_booster` now names XCL only; XXL-D0 draws both pods (one nozzle each when boosting).
- Checked: ctest; headless fights with `--core 1` (booster below the core's back, not inside it) and `--core 4`
  (both pods' ends under the core).

**Way back.** Revert the PR (merge commit bbb7666, PR #326: `git revert -m 1 bbb7666`). The extra `set-MM` folders under models/booster
are then ignored; deleting them and the `variant_` lines (or a fresh import) restores the old files exactly.
No save, online or rules change.
## 2026-12-07: Boost ignition flash rides along with the AC

**Why.** Owner: when a boost lights, its flash stays where it lit while the AC moves off. The hot flash at the
nozzles (`fx.c` `boost_ignite`, from before the GRAPHICS settings) was spawned at a fixed spot. GLOW's halos and
FLASH LIGHTS take their places from the same flash, so they lagged the same way.

**Now.** `boost_ignite` spawns the nozzle flash as a part that follows its fighter (`g_follow`, as an AC's death
blast already does): it moves with the AC for its 120 ms. The dust kicked up on the ground stays put.
Checked: ctest 49/49; headless Green Silo fight frame by frame with every GRAPHICS row off and with every row on.

**Way back.** Revert the PR (merge commit 6cc8609, PR #325: `git revert -m 1 6cc8609`). No save, online or rules change.
## 2026-12-07: SHADOWS in the AC's shape (graphics upgrade 4 of 4)

**Why.** Owner approved four optional graphics upgrades (docs/GRAPHICS.md). Last: shadows in each AC's own
shape in place of the round one.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains SHADOWS: ROUND (standard) / AC SHAPE. settings.toml `shadows`.
- `acr_render.h` `ACR_MESH_SHADOW` (GL and GLES back ends: depth LESS, polygon offset).
- `demo_model.{h,c}`: `demo_model_shadow_next`; `main.c` `draw_ac` sets it; `fx.c` `fx_set_ac_shadows` drops the
  round ones.
- Checked: ctest 49/49; headless Green Silo, the outline on the floor.

**Way back.** Revert the PR (merge commit 46547aa, PR #323: `git revert -m 1 46547aa`). The row goes away; the `shadows` line in
settings.toml is ignored by older builds. No save, online or rules change.
## 2026-12-07: GLOW (graphics upgrade 3 of 4)

**Why.** Owner approved four optional graphics upgrades (docs/GRAPHICS.md). Third: a soft glow on fire,
energy shots and boost flames (not on the disc).

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains GLOW: OFF (standard) / ON. settings.toml `glow`.
- `fx.{h,c}`: `fx_set_glow`, `halo_tex`, `halo`, `draw_halos` (end of `fx_draw`). `main.c` sets it before
  `fx_draw`.
- Checked: ctest 49/49; a headless fight frame by frame with the row on and off.

**Way back.** Revert the PR (merge commit ac3d57d, PR #322: `git revert -m 1 ac3d57d`). The row goes away; the `glow` line in
settings.toml is ignored by older builds. No save, online or rules change.
## 2026-12-07: FLASH LIGHTS (graphics upgrade 2 of 4)

**Why.** Owner approved four optional graphics upgrades (docs/GRAPHICS.md). Second: on the disc, muzzle
flashes, shells and explosions light the models near them (area lights `0x8005B96C`); ACR drew the flash only.

**Now.**
- SYSTEM > SETTINGS > GRAPHICS gains FLASH LIGHTS: OFF (standard) / ON. settings.toml `flash_lights`.
- `fx.{h,c}`: `fx_lights` (the effects on screen as points of light), `fx_light_ac` (their sum on an AC as one
  more light). `acr_light.h`: 4 light slots (`ACR_LIGHTS_MAX`, was 3).
- `main.c`: `g_flash` taken before a view's ACs, added in `draw_ac`.
- Checked: ctest 49/49; a headless fight frame by frame with the row on.

**Way back.** Revert the PR (merge commit 97765bb, PR #321: `git revert -m 1 97765bb`). The row goes away; the `flash_lights` line in
settings.toml is ignored by older builds. No save, online or rules change.
## 2026-12-07: GRAPHICS page and AC LIGHTING (graphics upgrade 1 of 4)

**Why.** Owner asked which graphical upgrades are possible (lighting, effects) and approved four, in order,
each an optional setting that keeps today's look as standard (docs/GRAPHICS.md). First: the disc lights an AC
with its stage area's light set; ACR lit every AC with one fixed light.

**Now.**
- SYSTEM > SETTINGS gains GRAPHICS (`garage.c` `M_GRAPHICS`, `GC_GRAPHICS`; `settings.c` page 3) with AC
  LIGHTING: CLASSIC (standard) / DISC. settings.toml `ac_lighting`.
- `acr-import` writes `stages/NN/lights.txt` (light sets + each area's set); older imports get their stages
  again at the next start (probe `stages/39/lights.txt`).
- `demo_stage.{h,c}`: `read_lights`, `demo_stage_light`. `main.c` `draw_ac` uses `g_ac_lit`.
- Checked: ctest 49/49; headless fights on Green Silo and Dark Warehouse with the row on and off; the page at
  640x480.

**Way back.** Revert the PR (merge commit 8b58c4a, PR #320: `git revert -m 1 8b58c4a`). The GRAPHICS entry goes away; the
`ac_lighting` line in settings.toml and the stages' `lights.txt` are ignored by older builds. No save, online
or rules change.
## 2026-12-07: Speed settings: 3D RESOLUTION, ANTI-ALIASING, FRAME RATE

**Why.** Owner asked whether there was room for optimizations (Android handheld and tablets). Measured headless
(docs/PERFORMANCE.md): game code is about 0.3 ms a frame; the cost is filling pixels (3x the pixels, about 3x
slower; 4x anti-aliasing off, about 2x faster). Owner approved the top three: lower 3D resolution, an
anti-aliasing switch and a frame rate cap.

**Now.**
- SYSTEM > SETTINGS > DISPLAY gains 3D RESOLUTION (FULL / 1080P / 720P / 480P), ANTI-ALIASING (ON / OFF, from the
  next start) and FRAME RATE (SCREEN'S OWN / 60 / 30). Standard values keep the game as before. The page's rows are
  20 px apart (were 22) so the HUD sample still fits at 480 lines, and the hint line under the rows is the footer's
  yellow (the grey could hardly be read on the panel).
- `src/render/acr_render_scale.inc` (new, both back ends), `acr_render.h`: `acr_render_set_scale`,
  `acr_render_view3d_scaled`, `acr_render_flush`. `main.c`: the fight views and the hangar use the scaled view;
  `gl_swap` flushes; MSAA is asked for only with ANTI-ALIASING on; `frame_pace` replaces the `ACR_FPS` block
  (the env var still wins) and keeps a steady average when a frame runs late.
- `settings.{h,c}`: `render_scale`, `antialias`, `frame_cap` (settings.toml `render_scale`, `anti_aliasing`,
  `frame_rate`); older settings files read as the standard values.
- Checked: ctest 49/49. Headless at 1280x720: fight 15 fps at FULL, 43 at 480P (HUD sharp, picture checked), split
  screen and hub at 480P drawn right; 640x480 settings page fits; FRAME RATE 30 and 60 cap on the timer path.
  The swap-interval path (60 on a 120 Hz screen, 30 on 60 Hz) can't run headless: check on the Retroid / tablet.

**Way back.** Revert the PR (merge commit 2ec1738, PR #319: `git revert -m 1 2ec1738`). The three rows go away; settings.toml lines for
them are ignored by older builds. No save, online or rules change.
## 2026-12-06: AI pilot play-test fixes (stage 5): 1v1 only, ranker stages, SPAR / SUBMIT / challenge text

**Why.** Stage 5 of the AI pilot plan (play-test fixes). A play-test at 640x480 found SPAR's "STAGES IT HAS
FOUGHT ON" line cut off under the stage picture and too dim to read on a CRT, and nothing on SUBMIT or the
challenge window saying which stages the pilot is limited to. Owner, 2026-12-06: the ranker fights each pair on
a stage both pilots know (Green Silo first); and co-op fights must not teach the pilot (play there is too
different from a normal 1v1).

**Now.**
- `main.c`: a fight is recorded for AI pilot training only when it has exactly two ACs (`nf == 2`): an Arena
  2v2 / co-op with a partner (split screen or online) is never recorded. Rogue Arena and missions stay out as before.
- `acr_gen1_rank.{h,c}`: `acr_gen1_rank_pair_stage` (Green Silo when both entries know it or list no stages,
  else the lowest stage id both list that the import has, else Green Silo); the results key gains `pick`
  (`pick = 1` line in the results file). `ranker.c` uses `pick` 1, so results from before are fought again once.
  `arena.c` `arena_rank_prepare` picks the stage per pair (log: "rankings: A vs B on stage N").
- `ai_pilot_pages.inc`: SPAR's note is two white lines ("ONLY STAGES IT / HAS FOUGHT ON.") inside the left
  column; SUBMIT shows "STAGES: ..." (names that fit, then "+N MORE"; "ANY (NO STAGE DATA YET)" for older
  fights) and its two text lines are shorter so the page still fits.
- `arena.c`: the challenge window says "NO TIME LIMIT. ONLY STAGES IT KNOWS." when the entry has a stage list.
- Tests: `test_gen1_rank` (pair stage cases, the `pick` key). ctest 49/49, relay 159 checks. Seen headless at
  640x480: SPAR (1 and 6 stages), SUBMIT to a local relay, the entry's 6 stages in the challenge window, a SPAR
  fight on Ocean Platform; `--rank-pairs` on three entries picked stages 36 and 39 where Green Silo wasn't shared.

**Way back.** Revert the PR (merge commit 819cb0f, PR #318: `git revert -m 1 819cb0f`). Co-op Arena fights are recorded again; the ranker goes back to Green Silo for every
pair and, as its key changes back, fights every pair again once. No save or relay data changes.
## 2026-12-06: Recoil animations finished: checked against ACG1PLUS and the disc code (no gameplay change)

**Why.** Owner's showcase plan: finish the recoil (firing layer) work merged in PR #293 by matching it to the disc
code, checked against the ACG1PLUS mapping first.

**What was checked.**
- ACG1PLUS `docs/research/mapping/back-cannons-quad-cat.md` §6 and `parts-tables.md` (weapon detail +0x04) against
  our import and drawing: hold bytes (WG-RF35 / WG-PB26 0, WC-GN230 / WC-IR24 1, WX-ED2 / WX-C/4 2, +1 in the right
  back slot), lengths (7 + the layer: 7 / 8 / 9 ticks), and the keys of every body family (caterpillars joint 20 at
  tick 2, quads 45-47 / 63-65 joint 28 at tick 1, quads 6 and 40-44 empty, weapon-arm caterpillars joint 19 with the
  mount and hinge). All match what `acr-import` writes from the disc.
- The pose routine in the VS engine (FDAT 209, `0x80059B04`-`0x80059C40`): layer start and end flags as we play them.
- Seen on the ASSEMBLY turntable (headless, `ACR_DBG_LAYER`): a quad (set 45) and a caterpillar (set 1) left cannon
  kick, rest vs peak.

**One gap found, documented, not changed.** WX-ED2 / WX-C/4 in the **right** back slot ask for layer 3, which no set
has: the game reads past its three-entry table (no range check) into unrelated memory, so the original's motion
there is undefined. Ours plays no layer for it and keeps the game's 10-tick hold. `docs/feel/animations.md` "Firing
layer" has the details and the live check it would take.

**What changed.** Docs only (`docs/feel/animations.md`) and one test line (`tests/test_model.c`: layer 3 plays no
motion). Rules stay at the current number; online and replays are unaffected.

**Way back.** Revert merge commit `bb7f07c` (PR #316; docs and a test only, nothing the game runs).

## 2026-12-06: Community fixes: WG-XW11's second shot flies along the barrel (rules 39)

**Why.** Left open from the third community pass (2026-12-03): with a lock, ours aimed both of WG-XW11's shots at
the lock's lead point. In the game only the first does.

**Cause (read from the disc, VS engine FDAT 209).** The gun fire code (`0x800810AC`) aims a locked shot along the
lock (`0x80081164`), an unlocked one along the barrel's own line (`0x800811C8`, point 2 minus point 1 of the
pair). After spawning shot 0x42 (WG-XW11) it moves to the second point pair (+2) and jumps straight into the
no-lock path (`0x800812E8` -> `0x800811C8`), so the lower barrel's shot always flies along the barrel.

**Now.**
- `acr_gen1_battle.c` fire code: the no-lock direction (facing, tilted with the view: ours stands for the
  barrel's line, as for every unlocked gun) is worked out every trigger; a two-sided pellet pair's second shot
  (`two_sides && p`, only WG-XW11) takes it in place of the lock's aim. Its own pellet spread still applies. On
  modern controls the bloom cone is not added to that second shot.
- The computer pilots' look ahead (`acr_gen1_battle_shot_blocked`) still judges both barrels along the lock's
  aim: the first shot is the one that goes to the target.
- `ACR_REPLAY_RULES` 39: online play needs both sides on this build; older replays and ghosts no longer play.
- Test: `test_gen1_battle` "two barrels" now also checks the locked first shot dips to the target while the
  second leaves level (its start positions are read one step back along each shot's way).

**Not checked:** on a real device or online; by eye in a fight.

**Way back.** Revert PR #315's merge commit on main (`git revert -m 1 f0af217`). By hand: delete the `if (two_sides && p) { dx = bx; ... }` line in the fire code
(both shots follow the lock again); `ACR_REPLAY_RULES` stays at 39 (never go back down).

## 2026-12-06: One JOIN at the top of MULTIPLAYER for a waiting partner

**Why.** Owner: when someone waits for a partner, the partner should press a single JOIN at the top of the
MULTIPLAYER tab instead of going into ARENA or MISSIONS.

**Now.**
- `main.c`, `GC_NET_JOIN`: for an Arena fight, a mission or Rogue Arena co-op the pinned MULTIPLAYER row now says
  READY at once (`hub_ready_req`, the same READY as the pinned listing). Before, it only opened ARENA / MISSIONS.
  Versus was already one press. Works the same for split screen and network partners.
- Row names: `> JOIN: ARENA` / `MISSION` / `ROGUE ARENA` / `VERSUS` (`HUB_PINS`); info "A: JOIN THEM AND START."
- Texts: the partner notice "PARTNER WAITS: JOIN IN MULTIPLAYER"; the waiting boxes "THEY JOIN FROM THE TOP OF
  MULTIPLAYER." (`partner_gate.c`, `rogue.c`). The pinned listings in ARENA / MISSIONS stay and still work.
- Seen (headless, PC): split screen, P1 waits on a MoA Sub-Arena fight, P2 presses JOIN from MULTIPLAYER: the 2v2
  starts. Online pair over 127.0.0.1, same: launched from the guest's hub, "every part the same" at the start.

**Way back.** Revert this PR. Or in `GC_NET_JOIN` put back `arena_open_at(-1); mode = MODE_ARENA;` (Arena / Rogue)
and `missions_open(); mode = MODE_MISSIONS;` (missions) in place of `hub_ready_req = 1`.

## 2026-12-06: Split screen fixes from the tablet test (solo fights in their half, the partner step on controllers)

**Why.** Owner, first try on a tablet: AC TEST took the whole screen; an Arena fight with WAIT FOR PARTNER hung on the
pre-fight screen with no way back; after restarting, a solo fight wouldn't start.

**Now.**
- `main.c`, the two-hub block: a solo fight (AC TEST, a solo Arena fight or mission) on one screen is drawn in its
  player's pane; the other pane keeps its hub's last picture (as before, the other player waits). Two screens
  (SCREENS: TWO / video out) unchanged.
- `main.c`, the ARENA / MISSIONS partner step: with two hubs every press is already the frame's own player's
  (`PGATE_WHO`). Before, each hub's controller sat in `pads[0]` with no `pads[1]`, so `split_player_of` called every
  controller button player 2's: A on WAIT FOR PARTNER launched a "together" fight with no partner (the hang), and
  B / GO SOLO did nothing. Keyboards and the headless key scripts were never affected, which is why it wasn't seen.
- Seen on screen (headless, PC): P2's AC TEST in the bottom half (480x768) and the right half (800x450), P1's solo
  MoA Sub-Arena fight in the top half. The controller fix can't be pressed headless (no gamepads there).

**Way back.** Revert this PR. Or: in the two-hub block put back `if (mode != MODE_FIGHT && !two_fight_)` (whole-
window solo fights), and make `PGATE_WHO` plain `split_player_of(pads, (e_))`.

## 2026-12-06: Split screen stacked (tablet upright) and video out on Android

**Why.** Owner: big tablets (Galaxy Tab S4, Legion Tab) could hold the two players one above the other, and both
have video out for a second screen. Branch `android-split-screen` (PR #313), merged to main 2026-12-06 at the owner's go-ahead.

**Now.** Details in `docs/SPLIT-SCREEN-ANDROID.md`.
- MULTIPLAYER > SCREENS cycles ONE (side by side) → STACKED (player 1 on top, player 2 below) → each other screen.
  Any window taller than wide is stacked too. Hubs: 4:3 panes meeting in the middle, names in the spare room
  above and below. Fights: full-width halves, a line across the middle.
- Android: STACKED turns the tablet upright (`GameActivity.upright`) for the split session, landscape again after.
- Android: the tablet's video out is listed under SCREENS as VIDEO OUT ...; player 2's view is drawn there through
  an Android Presentation (`ExtScreen.java`) and its own EGL surface on the game's GL context (`split_android.c`).
  In `main.c`, `g_window2` is then a tag (`ACR_EXT_WIN`) and `SDL_GL_MakeCurrent` / `SDL_GL_SwapWindow` /
  the window size go through `gl_current` / `gl_swap` / `window_size`.
- CMake: `split_android.c`; Android links `android` and `EGL`.
- Seen on screen (headless, PC): stacked hubs and a stacked versus in a portrait window (480x768) and in a
  landscape one with SCREENS: STACKED. Not seen: a real tablet, the video out, the turn upright.

**Way back.** Revert PR #313's merge commit on main (`git revert -m 1 823aeed`). To keep the rest: in `split_output_rows` / the
GC_SPLIT_SCREEN_NEXT cycling, drop the `stack` step; `split_stacked` returning 0 restores side by side everywhere.

## 2026-12-06: Mission 4 (Recover Meteorite) full; the hover craft

**Why.** Owner: Recover Meteorite wasn't working properly; the owner's pick for chat 4u. Played from ACG1PLUS's full
spec (its PR #69). The map's 21 breakable sections have 0 HP on the disc, so any hit broke them, and eight of them
are large pieces around the impact site (the mission's code breaks those itself at the start into wrecks that stay).

**Now.**
- `data/missions/moa/moa-m04.json`: ACG1PLUS's full spec.
- `acr_gen1_battle.c`: kind `hover-gun-shell` (`kind_hover`, enemy-units.md 8f): the helicopter's flying frame at
  120 a tick, held 200 above the floor, a 4,000 gun and one shell from the placement's second attack pair;
  `flyer_push_top` (the frame's push with its top speed as an argument).
- `acr_gen1_gimmick.{h,c}`: `acr_gen1_breakable_damage` (one breakable's hit, now also used by
  `acr_gen1_gimmicks_hit`; no change in what a hit does).
- `acr_gen1_mspec.{h,c}`: kind name `hover-gun-shell`; action `break_sections` (10,000 to each, "stays" applied
  first); condition `idle_ticks` (run field `idle[]`); fade `"from": "black"` posted as `ACR_MSO_FADE_IN`
  (`main.c` logs it as "fade from black").
- Tests: `test_gen1_mspec` `test_m4` (every step with its pass count, the start break, the hover's height, bursts
  and shell); full specs 11. 49/49. Flown on the real map (sandbox).
- `RUNNER.md` "Mission 4 is full", `PLAYTEST-m4.md`.

**Way back.** Revert the PR: mission 4 is an outline again (not played by default), the hover craft keep the old
brain.

## 2026-12-05: AI pilot: quick kills count; stages recorded; challenges only on the pilot's stages

**Why.** Owner: fast time-to-kill builds ended fights before the 15 s rule, so nothing was recorded. And players
fight differently on different layouts: an AI pilot should only be challenged on stages it has data for.

**Now.**
- `acr_gen1_pilot.{h,c}`: `ACR_GEN1_REC_MIN_MS` 15000 -> 5000, plus `acr_gen1_rec_engaged` (at least 3 weapon
  presses / blade swings and 2 s of movement); `acr_gen1_rec_finish` needs both. New summary key `stage`
  (id + 1, 0 = not known) set by `acr_gen1_rec_set_stage`; added to format 1 by name, older fights read 0.
- `ai_pilot.c` / `main.c`: the fight's stage passed in `aip_frame.stage`; the log says why a fight didn't count.
- `acr_gen1_trainer.{h,c}`: `acr_gen1_trainer_stages` (the stages the kept fights were on).
- `acr_gen1_community.{h,c}`: `ACRARENA 1` gets an optional `stages = [...]` line (written by SUBMIT, read into
  the list's entries); `acr_gen1_arena_stage_ok`.
- `arena.c`: the challenge window offers only the AI pilot's stages (`ask_stages`), NEXT respects them, refusal
  message when none are in the import. `ai_pilot_pages.inc`: SPAR the same for your own pilot.
- Relay `worker.js`: `stages` checked when present (ids 0-99, each once, at most 32; else 400 "bad stages").
  The fixture gained the line. **Needs a relay redeploy.**
- Tests: `test_gen1_pilot` (quick kill counts, idle / no shots don't, stage round trip), `test_gen1_community`
  (stages write / read / filter), relay 159 checks. Seen headless: an Arena fight with shooting and moving counts
  with `stage = 28`; the same fight standing idle is "not engaged".

**Way back.** Revert the PR. Fights recorded meanwhile keep a harmless `stage` line (skipped by the old reader);
entries sent meanwhile keep a `stages` line the old game and old relay ignore. Older fights stay counted either
way (no recount).

## 2026-12-04: Hard AI brain: no trigger when the shots' own way meets the stage (rules 38)

**Why.** Owner: the Community Arena's player-submitted ACs "are making bad calls with firing with objects in the
way". (A learned "fires into cover" habit for trained pilots was talked over and left out for now.)

**Cause.** Every Community Arena entry is flown by the hard (utility) brain, with the player's trained pilot when
it has one. Its wall test (rules 32) was one line, chest to chest (120 up, the middle of each AC). Shots don't
fly that line:
- they leave from the weapon's own barrel: lower than the chest (a hand gun) and off to one side, mirrored for
  paired weapons. So low cover the chest sees over, or a pillar's edge beside the gun arm, stopped the shots
  while the test said clear;
- a locked gun aims at the lead point (where the target will be), which can already be behind the corner a
  target in plain view is running for;
- missiles leave from the launcher's tubes on the shoulders.

**Now.**
- `acr_gen1_battle.c` `acr_gen1_battle_shot_blocked(b, i)` (new; declared in `acr_gen1_battle.h`): walks each
  shot a press of the trigger would fire, from where it would start (the same barrel pick as the fire code, both
  sides of a paired or alternating weapon; from the AC's middle when a wall is between it and the barrel, as
  `spawn_clear`), the way it would fly (with a lock: the lock's aim; without, rockets and timed shells: the
  facing and view tilt; a missile: from each tube of the volley straight at the target), as far as the target is,
  less its hit cylinder (a wall right behind the target is not in the way). 1 if any meets the stage. Not judged
  (0): the blade, mines, falling bombs, missiles that leave straight up (the vertical launcher, WM-SMSS24 raised).
  It only reads the fight: no random numbers, nothing changed.
- `shot_exit` (new, same file): which barrel / side offset shot (s, p) of a trigger leaves from. The fire loop's
  own lines, moved into a function so the look ahead asks the same question. No change to how guns fire (checked:
  276 real rank fights came out the same to the step with it, see below).
- `acr_gen1_ai.{h,c}`: new view field `shot_blocked` = the chest line (`blocked`) or the above. The trigger's two
  tests (`acr_gen1_ai_think`: "no shooting at a wall" and the kneeling cannon) ask `shot_blocked`. `blocked` stays
  the plain sight line for what else reads it (the cover habit, the fight recorder's `blocked_ms`), so recorded
  fights and trained pilots mean what they did.
- The original arena AI (the disc's) is untouched. Players' own shots are untouched.
- `ACR_REPLAY_RULES` 38 (the hard brain plays differently: online play needs both sides on this build; **the ACR
  Ranker starts its results afresh and fights every pair again on its next run**, about 12 minutes on one core for
  a full list, `docs/RANKINGS.md`).

**Checked.**
- `tests/test_gen1_shot_path.c` (new, `ctest` 49/49): the cases by hand on a made-up yard (low cover, a pillar's
  edge on the gun's side, paired weapons, a target walking behind a pillar with the lock already aimed past the
  edge, a wall right behind the target, rockets, missile tubes); the look ahead against what a shot then really
  does over 3,261 random stands (2 disagree, both shots grazing an edge by a unit or so; the chest line alone
  would have fired 32 of them into the stage); six hard-brain fights (the trigger is never down while blocked,
  and they still fight).
- Real game, real stages (MoA import, `--rank-pairs`, 24 made-up Community entries: 8 builds x 3 pilots, hand
  guns, weapon arms, missiles, rockets, back cannons on tracks; 92 fights a stage on Pillar Hall, Scaffold Yard,
  Garden Plaza, Dark Warehouse, Snow Bunkers, Forest, Night City, Ocean Platform and stage 20; counted with test
  code that is not in this change), main against this change, 828 fights each:

  | | main | now |
  |---|---|---|
  | gun triggers pulled with the shots' way blocked | 6,647 of 305,817 (2.2 %) | 1,376 of 302,901 (0.5 %) |
  | gun shots that ended on the stage short of the target | 8,148 of 381,458 (2.1 %) | 2,533 of 376,910 (0.7 %) |
  | gun shots that hit | 81.2 % | 82.2 % |
  | missile volleys started with a tube's line blocked | 377 of 73,408 | 102 of 73,162 |
  | missiles that ended on the stage short of the target | 6.6 % | 6.4 % |
  | rounds, time-ups, average round | 2,672, 155, 52.4 s | 2,685, 164, 52.2 s |

  What is left for guns: the look is one step old when the gun fires (both ACs have moved a step and the lock has
  been worked out again), bursts fire on by themselves, and a target can step behind cover while the shot is on
  its way. Fights are no longer (no stand-offs).
- Green Silo (the rankings' stage) is open ground: 276 fights there barely differ (20.8 % of gun shots ended on
  the stage before, 20.5 % now; nearly all of those are misses flying on into the dome).
- The same fights in the other order with the pair turned round give the same results (40 fights on Green Silo,
  40 on Pillar Hall): still deterministic.
- A build of this change with the two trigger tests put back on `blocked`: 276 rank fights the same as main to
  the step (`shot_exit` and the new function change nothing by themselves).

**Not fixed here: missiles.** About 6 % of missiles end on the stage before reaching where the target was at
launch, and the check barely moves that: they die all along the flight (2 in 5 at floor level), not at the
launcher. That is how missiles fly (and targets stepping behind cover), not when the pilot pulls the trigger.
Worth its own look. Vertical missiles under a low ceiling are not judged either.
**Not checked:** by eye in a fight; with real players' entries (the live Community list can't be fetched from a
chat); on a device.

**Way back.** Revert this PR. By hand: in `acr_gen1_ai_think` make the two `v->shot_blocked` tests `v->blocked`
again (the chest line only); `ACR_REPLAY_RULES` stays where it is then (never go back down).
## 2026-12-04: AC1 workbench: MoA's AI for the five MoA twins

**Why.** Owner: use MoA's AI for the Ravens that are also in MoA's arena; he skips piloting them.

**What changed.** `ac1_workbench.c`: `moa_ai` (the opponent's AI from the import's arena roster); TEST FIGHT flies it;
their page says MOA'S AI; the export writes `ai_source`. `ai_pilot_raven_spar` takes an optional AI profile. TEST
FIGHT OVER now lands on the TEST FIGHT row (it was one row off since LOAD THE LISTED BUILD was added).

**Way back.** Revert this PR.

## 2026-12-04: AC1 workbench: the switch file may also be in the save folder (Android)

**Why.** Owner: pilot the AC1 Ravens from his Android tablet, where nothing can be put next to the game.

**What changed.** `ac1_workbench.c` (`ac1wb_init`): `ac1-workbench.txt` is also looked for in the save folder and its
`ac1-workbench` folder. Docs: `docs/AC1-WORKBENCH.md` (the switch, Android).

**Way back.** Revert this PR (only next to the game counts again).

## 2026-12-04: AC1 workbench: Pretty Kitty back to AC1's build

**Why.** Owner: MoA's Kitten is the wrong colours; keep AC1's Pretty Kitty. The rest of the MoA copies stay.

**What changed.** `ac1_workbench.c`: Pretty Kitty out of `k_moa`; a MoA mark only counts for a Raven in `k_moa`.
On the owner's PC `raven-06.toml` restored from `raven-06-yours.toml`.

**Way back.** Revert this PR.

## 2026-12-04: AC1 workbench: MoA's version first for the six MoA twins

**Why.** Owner: start with MoA's versions as the base when possible (Nine-Ball excepted: MoA's loads incorrectly).

**What changed.** `ac1_workbench.c`: `listed_build` uses the MoA build for every `k_moa` Raven; `copy_from_moa` no
longer skips the owner's Ravens (still never a saved AC). On the owner's PC his five MoA-twin saves were replaced by
the MoA copies (kept as `raven-NN-yours.toml`), and Blockbuster's copy added.

**Way back.** Revert this PR; to get his versions back, rename `raven-NN-yours.toml` to `raven-NN.toml` and delete
`raven-NN-source.txt`.

## 2026-12-04: AC1 workbench: the owner's 12 ACs listed; MoA twins copied and marked

**Why.** Owner: take his updated builds first; copy the Ravens that are also in MoA's arena and mark them so he can
focus on the rest.

**What changed.** `ac1_workbench.c`: ranks 1-12's listed parts, paint and options (`k_listed_options`) from his saved
ACs; `k_moa`, `moa_build`, `copy_from_moa` (a MoA Raven without a saved AC, not one of his, gets the MoA AC, marked by
`raven-NN-source.txt`; MOA in the list, AC: COPIED FROM MOA on its page, `ac_source` in the export). Docs:
`docs/AC1-WORKBENCH.md`.

**Way back.** Revert this PR. A copied Raven keeps its saved AC; delete its `raven-NN.toml` and `-source.txt` to undo
the copy.

## 2026-12-04: AC1 workbench: matched paint in the listed builds

**Why.** Owner: "colors are hard, do your best effort to match colors".

**What changed.** `ac1_workbench.c`: `k_listed_paint` (4 colours per Raven; 1-3 the owner's own, 4-15 matched to the
AC1 ranking pictures and MoA's arena colours), filled into the listed build (`listed_build`). Docs:
`docs/AC1-WORKBENCH.md`, "The listed builds and emblems".

**Way back.** Revert this PR: the listed builds keep the garage's paint again. Saved Ravens are not touched either way.

## 2026-12-04: AC1 workbench (the owner's private tool) and the AC1 disc's Raven ranking

**Why.** Owner: make AC1's 15 ranked Ravens playable. He builds and pilots each one; his piloting becomes its AI;
everything is exported as one file to ship. Hidden behind a password file next to the game.

**What changed.** (details: `docs/AC1-WORKBENCH.md`)
- `ac1_workbench.{h,c}` (new): the switch (`ac1-workbench.txt`, SHA-256 checked; the password is in no file),
  the WORKBENCH screen (`MODE_AC1WB`), FLY AS / SAVE CURRENT AC / TEST FIGHT / NOTES / RESET RECORDINGS, UNLIMITED
  EN and HUMAN PLUS toggles, EXPORT ALL, the portraits (8-bit TIMs).
- `ai_pilot.c`, `ai_pilot_pages.inc`, `ai_pilot.h`: Raven stores (`ac1-workbench/raven-NN.toml`): player 1's
  recorded fights go to the Raven flown; its pilot is fitted after every fight to its saved AC; TEST FIGHT reuses
  SPAR (`ai_pilot_raven_spar`).
- `main.c`: the mode, input and drawing; `hangar_save` writes the player's own garage while flying; LOAD / NEW GAME
  stop flying; AC TEST recorded while flying; UNLIMITED EN (fighter 0's energy refilled after each offline step)
  and HUMAN PLUS (`SETUP_FIGHTER`) only where nothing records; `import_disc` returns 3 for the AC1 disc; the
  disc picker / drop on the WORKBENCH; SPAR returns to `g_spar_back`.
- `garage.c` / `.h`: ARENA > ARMORED CORE available only with the switch on (`GC_AC1_WORKBENCH`).
- Listed builds (`k_listed`, from the project doc `claude/ac1-raven-builds.md`) put in the garage when flying as a
  Raven with no saved AC, and LOAD THE LISTED BUILD; AC1 / Phantasma sheet emblems `c:N` / `p:N` (`emblem.c`).
- Nine-Ball's WG-XP2000: impact 4 (WG-HG512's), refire wait 5 (was 6), only for the AI's Nine-Ball in TEST FIGHT
  and player 1 flying as Hustler One, offline (`wb_nine_ball`, `main.c`).
- Importer: `acr_ac1_ranking.{h,c}` (new), `acr_import.c` (AC1 recognised by `SCUS_941.82`; its FDAT and MENU_TIM
  archives into `<import>/ac1/unpacked`, `ac1/ranking.toml`), `acr_import.h` (`ac1`, `ac1_ravens`), `main.c` (CLI line).

**Way back.** Revert this PR. Without the switch file nothing changes for anyone; the owner's `ac1-workbench/` folder
in the save folder and the import's `ac1/` folder are left behind unused.

## 2026-12-04: Hub ARENA order; ARMORED CORE (AC1) entry, reference only

**Why.** Owner: rearrange the hub's ARENA column and add Armored Core 1's arena, crossed out for now (reference only;
the owner will make its units' AI by piloting them).

**What changed.**
- `garage.c`: ARENA column is COMMUNITY ARENA, ARMORED CORE (crossed out), PROJECT PHANTASMA, MASTER OF ARENA (a
  heading the cursor skips) with MAIN ARENA / SUB ARENA / EX ARENA under it, ROGUE ARENA. Entries renamed to fit
  (was PHANTASMA ARENA, MoA ARENA, MoA SUB-ARENA). New `M_AR_AC1`, `M_AR_MOA_HEAD`, `is_heading`, `indent_of`.
- `docs/ARENA-AC1.md`: what the AC1 disc holds for its Raven ranking (29 pilot names, profile texts, portraits) and
  the owner's plan (own AI per unit; Hustler One's two ACs share one AI, wins counted apart).

**Way back.** Revert this PR.

## 2026-12-04: Android SAVE LOCATION: progress in a folder the player picks (for Syncthing)

**Why.** Owner's request: choose a save location on Android so one save can be synced across devices with Syncthing.

**What changed.**
- `pref_path.c` / `.h`: `acr_save_path()` for the progress (saves, current-save, Arena, Community Arena record, Rogue
  Arena, emblems, AI pilot); the picked folder from `save-location.txt`, else the old folder. Callers switched in
  main.c, save_list.c, arena.c, rogue.c, emblem.c, ai_pilot.c. Settings, controls, mail, updater and import unchanged.
- `save_loc.c` / `.h` (new page, `MODE_SAVELOC`), `garage.c` (DATA column / SYSTEM page entry, Android only).
- Android: `SaveFolder.java` (All files access, folder picker, URI to path), `GameActivity.onActivityResult`,
  manifest (`MANAGE_EXTERNAL_STORAGE`, storage permission up to Android 10, `requestLegacyExternalStorage`).
- Docs: `docs/SAVES.md`, `docs/ANDROID.md`.

Not tried on a device (no Android build here): the copy, check and folder logic were run on Linux.

**Way back.** Revert this PR (see `docs/SAVES.md`).

## 2026-12-04: Portable Windows: saves next to the game

**Why.** Owner's request: new Windows installs portable; old installs keep their old files but move over too.

**What changed.**
- `src/platform/sdl3/pref_path.c` (new; `pref_path.h` now only declares `acr_pref_path`): on Windows, a
  `portable.txt` next to the game puts saves in `saves\` beside it. The first time, the old `%APPDATA%` folder is
  copied in (not the `update` folder); the old folder is left as it was. Read-only install: `%APPDATA%` as before.
- Windows zip ships `tools/windows/portable.txt` (build.yml *Collect*), so the next in-game update moves old installs.
- Docs: `docs/SAVES.md` (every platform's folder), README.

**Way back.** Revert this PR (see `docs/SAVES.md`).

## 2026-12-04: Mission 18 (Enter Factory) full

**Why.** Owner's pick for chat 4t: m18 from ACG1PLUS's full spec (its PR #68).

**What changed.**
- Missions: `data/missions/moa/moa-m18.json` (full). A skipped cutscene's move of placement 0 now moves the player
  (`cut_moves` in `acr_gen1_mspec.c`; co-op partners 600 to the side). Missions only (no replay change).
- Tests: `test_m18`; full-spec count 10. Flown in the sandbox on the real map (radio clock, door 68 and the film,
  the ACs, doors 92 / 93, lift 96, the win, the Final Mission after). RUNNER.md, PLAYTEST-m18.md.

**Way back.** Revert this PR.

## 2026-12-04: Mission 10's win: the film's lines show before "Battle over"

**Why.** Owner's answer (chat 4t): the win cutscene's lines 52-54 were cleared at once by COM 153 (box 200).

**What changed.**
- Missions: when a skipped cutscene with radio lines is followed in the same step by a ranked COM line, the rest
  of the step waits, the fight held, until the lines have shown (`run_actions`, run fields `film_ev` / `film_k`
  in `acr_gen1_mspec.c` / `.h`). Only m10's win has that today. Missions only (no replay change).
- Tests: `test_m10` win path; the point-box test follows. RUNNER.md, PLAYTEST-m10.md.

**Way back.** Revert this PR.

## 2026-12-04: Japanese Master of Arena disc (SLPS-01855) imports

**Why.** Owner's request: support the Japanese MoA disc (Phantasma JP to follow once dumped). Japanese text to be
shown with the disc's own font (a later step).

**What changed.**
- Import: `tools/acr_import/acr_moa_region.{h,c}` (region, load addresses, US → JP table moves, Shift-JIS → UTF-8,
  the radio letters), `acr_moa_jp_shifts.inc` / `moa_jp_shifts.py`, `acr_sjis_table.inc` / `sjis_table.py`.
  Parts, motion, models, arena, HUD/effects, enemy ACs, stages and missions look their tables up for the disc.
  `<import>/region.txt` records US or JP. The Japanese boot program (`SLPS_018.55`) is kept for the voice lengths.
- Game: the shop's part text reads the Japanese layout (`demo_data.c`); stored as UTF-8 (shown properly once the
  Japanese font step lands).
- Tests: `test_moa_region`. A US import before and after compares equal; a JP import matches the US one except
  text, address comments and the maps 08/11 collision the JP disc really has.
- Docs: `docs/research/moa-japanese-disc.md` (findings, how it works, how to revert).

**Way back.** Revert the PR. US imports never read `acr_moa_region`'s JP row; deleting `region.txt` from an import
makes refreshes treat it as US.

## 2026-12-04: Champion Arena's prize SP-ABS_Re is handed over

**Why.** Owner asked which parts can be unlocked; the check found Champion Arena's all-beaten prize (prize id 22)
was never given. Its owned index, 136, sits in Master of Arena's option block (124-142), and
`acr_gen1_owned_part` only knew the ten part tables, so the result screen showed "A PART THIS BUILD DOESN'T HAVE
YET" and the garage got nothing.

**What changed.**
- `acr_gen1_arena.c`: the owned table now has the options at 124 (124 + option bit, ACG1PLUS `content-data.md` 4b).
  Prize 22 = option bit 12 = **SP-ABS_Re** (legs stability +1,600, already compiled). All 32 prize ids now map.
- SP-ABS_Re is now a prize part, so the shop stops selling it (as every arena prize: the startup loop in `main.c`
  clears `for_sale`); sold back, the shop stocks it. Anyone who bought it keeps it.
- Old saves: Champion's `set_given` is now 2 when given with its part. A save with 1 (booked by an older build)
  gets SP-ABS_Re once on load (start, or DATA > LOAD), with a RAVEN NET mail "CHAMPION ARENA PRIZE"
  (`acr_gen1_arena_late_prizes`, `arena_late_prizes`). Guest's flag just moves to 2 (its WRR-10 always came).
  Older builds read 2 as given.
- Side effect: a mission's hidden part or `give_part` naming an option ID (124-139) now works too; before it was
  skipped.
- Tests: `test_gen1_arena` (prize 22 -> option 12, the owned table's option edges, the late prize once only and
  its flag through a save). 47/47 pass; the full game builds.

**Not seen in play** (no disc in the sandbox): the result screen naming SP-ABS_Re and the late-prize mail.

**Way back.** Revert this PR. Saves stay readable (a 2 reads as given); SP-ABS_Re goes back on sale and prize 22
gives nothing again.

## 2026-12-03: Mission 10 (Board Spaceship) full; the indoor flyer

**Why.** Owner's pick for chat 4s: m10 from ACG1PLUS's full spec (its PR #67).

**What changed.**
- Missions: `data/missions/moa/moa-m10.json` (full); new unit kind `flyer-indoor` (`ACR_GEN1_KIND_FLYER_INDOOR`,
  `kind_flyer_indoor` in `acr_gen1_battle.c`; unit fields `fl_mode`, `fl_clock`). The helicopter's think and flat
  push are now shared (`flyer_think`, `flyer_push`), same numbers. Missions only (no replay change).
- Platform: flyer-indoor units don't walk (`demo_units.c`).
- Tests: `test_m10`; the old m10 box test now waits the 50 held ticks; full-spec count 9. Flown in the sandbox on
  the real map (radio, William, win, flyers).

## 2026-12-03: Recoil animations: the firing layer is drawn (rules 37)

**Why.** Open since the community passes ("WG-RF35's recoil animation"): the game plays a firing animation on the
AC's second animation layer (AC +0x6D) and ours didn't draw it for any weapon. Only its timing (the post-shot hold)
was in.

**What the game does** (VS engine FDAT 209, read from the disc; `docs/feel/animations.md` "Firing layer"):
- A gun or cannon shot copies the weapon's hold byte (detail +4, **+1 in the right back slot**) to AC +0x6D. That is
  the layer's number: 0 WG-RF35 / WG-PB26 (the hand gun kick), 1 / 2 WC-GN230 / WC-IR24 on the left / right
  shoulder, 2 WX-ED2 / WX-C/4. Every animation set has three, in the set's entry 0 (header +0x18).
- A layer is a list of joints and a short keyframe record whose keys are all steps. When it starts its joints keep
  the angles they are drawn at (animation and aim), the main animation and the aim stop moving them
  (`0x80059C04`, flags 0x48), and its keys are added on top, the next one blended in by the tick (`0x80058E90`
  after the aim). It ends at 7 ticks + its number (`0x80054DE4`); the joints then ease back at 1/8 a tick.
- What it looks like: the rifle's arm kicks the muzzle up about 20 degrees by the third tick and is level again
  by the seventh; a back cannon pitches the upper body back about 20 degrees and the mount 30 (left: the left arm
  lifts with it), cut at 8 / 9 ticks before the record's own return key, then easing back. Quad sets 6 and 40-44
  have empty cannon layers on the disc (no motion, the joint just holds).

**What changed.**
- `acr-import` writes the layers ("layer N" blocks at the end of `models/sets/set-NN-anims.txt`). An import
  without them reads the part models again on the next start by itself (MAIL notice "WEAPON RECOIL ANIMATIONS").
- `acr_model`: `acr_anim_set.layer[]`; `acr_aim_layer` / `acr_layer_steps` play one over the aim.
- `main.c`: each fighter's shot is picked up from the battle's `hold_left` (a bigger value than last seen = a new
  shot) and its layer drawn for the hold, one tick behind as the other animations are; a hit that cuts the hold
  ends it. Drawing only: the sim is untouched apart from the hold below. (Offline, the muzzle the battle reads
  is measured on the drawn AC, so it follows the kick, as the game's does from its drawn joint `0x80078888`; no
  shot leaves during the hold anyway. Online keeps the standing model's muzzles.)
- **Right back slot cannons hold 9 ticks, not 8** (`demo_data.c`: the +1 was missing), so a right WC-GN230 /
  WC-IR24 fires a tick slower, as on the disc. `ACR_REPLAY_RULES` 37: online play needs both sides on this build;
  older replays don't play.
- Test aid: `ACR_DBG_LAYER=<n>[:<tick>]` (`ACR_DBG_YAW=<degrees>`) plays layer n on the ASSEMBLY turntable AC.

**Seen** (headless, MoA import): the layers written for all 72 sets (the same as a separate reading of the disc);
an old import refreshed on start with the MAIL notice; on the ASSEMBLY turntable from the side, WG-RF35's kick
at ticks 2 / 3 / 5 and the left back unit's kick at 1 / 4 / 7.5; a test fight logging the layer each frame
(shot picked up, ticks counting, the shoulder kicking and coming back). Tests: `test_model` (the layer's parse,
steps, blend, hold over a moving aim, ease back, a second shot); `ctest` 46/46.
**Not checked:** on a real device; side by side with the original game (worth a clip: WG-RF35 and a left
WC-GN230); a fight seen from the side (headless frames are slower than the 7-tick layer).

**Way back.** Revert this change. Piece by piece: drawing: make `acr_aim_layer` return at once (or set
`g_look[k].firing = 0` in `main.c`); the right slot's hold: drop `+ (s == SLOT_BACK_R)` in `demo_data.c` and put
`ACR_REPLAY_RULES` back to 36; import: drop `write_layers` in `acr_models_moa.c` (the layer blocks in existing
imports are then ignored by an older build: its parser skips unknown lines).

## 2026-12-03: AI pilot training, step 4: the written profile and SUBMIT

**Why.** Owner's AI pilot training plan (`docs/AI-PILOT.md`, project doc `claude/ai-training-mode.md`), chat 4
of 5: the written profile (strengths only, three samples to pick from), SUBMIT moves into GARAGE > AI PILOT,
build codes stop feeding the Community Arena, and the share code line leaves the arena profile.

**What changed.**
- **Phrase lists** (new `src/gen1/acr_gen1_profile.{h,c}`, format 1): 23 traits read from the pilot's own
  numbers (strengths only; thresholds past the balanced pilot's) and 75 numbered lines, three wordings each:
  style lines (distance, air, blade) and strength lines. A text is a style line and one to three strength
  lines, at most 100 characters, fitting the arena box (4 lines of 30). Three samples, sample 1 the default.
  `acr_gen1_profile_check` is what an entry's picks must pass. New test `tests/test_gen1_profile.c`; the
  trainer test checks the samples of its six fitted pilots.
- **PROFILE TEXT** page (`ai_pilot_pages.inc`): the three samples in arena-sized boxes; A picks one (saved as
  `profile = [...]` in `ai-pilot/<save>.toml`). A refit that changes the samples falls back to sample 1 and
  says so. RESET AI PILOT clears the pick.
- **SUBMIT** page: names (from the garage), fights, the profile text in use, the VS START check, SUBMIT /
  UPDATE with a NO / YES box; posts the `ACRARENA` entry (`phrase_format = 1` with the picked numbers) to
  `/v1/arena` and shows the relay's answer. The player id is the save's (`ai_pilot_bind_player` in `main.c`;
  made and saved with the save if it had none; the AI pilot file keeps `player` and `submitted`). The AI
  build takes the garage's names when sent.
- The main page's PROFILE TEXT and SUBMIT rows open after 10 fights like AI BUILD and SPAR (no more "IN AN
  UPDATE").
- **Community Arena** (`acr_gen1_community.c`): an entry's profile text is built from its phrase numbers (only
  picks that pass the check; else the plain AI pilot line). Older shared builds show "A PLAYER'S AC FROM THE
  COMMUNITY, FLOWN BY THE HARD AI." (the share code sentence is gone). MAIL's COMMUNITY ARENA thread no
  longer shows a code under each build.
- **Relay** (`relay/worker.js`): phrase format 1 accepted and checked (`profileOk`: known numbers, style line
  first, no trait twice, at most 100 characters, every trait one the uploaded pilot has; `TRAIT_RULES` /
  `PHRASES`, compared with the C file by `relay/test.mjs`). Shared builds are now `kind = 'share'` and never in
  `/v1/community`; builds shared before this (`kind` NULL) stay until their player submits an entry or
  re-uploads that build (it keeps its code, becomes `'share'` and leaves the arena), or the owner removes them.
  The owner page shows code-only builds as CODE ONLY (new tab). The fixture `relay/fixtures/arena-entry.txt`
  now has `phrase_format = 1`, `phrases = [7, 70]`. 152 relay checks; ctest 47/47.
- Relay deploy notes fixed (`relay-deploy.yml` comment, `relay/README.md`): `CLOUDFLARE_ACCOUNT_ID` is needed,
  and the token steps follow Cloudflare's current token page.

**Way back.** Revert this PR. The relay redeploys itself from main: after the revert, shared builds uploaded in
the meantime (`kind = 'share'`) still stay out of the arena list until their `kind` is set back to NULL in the
D1 table (`UPDATE builds SET kind = NULL WHERE kind = 'share'`), and entries sent with `phrase_format = 1`
would be refused on re-submit by the old relay (the old game never sends them). Only the arena rule: drop the
`if (r.kind === 'share') continue;` line in `communityList`. Only the written profile in the game: SUBMIT's
`e.phrase_format = 0` and no phrases (the relay still takes format 0).

## 2026-12-03: Dual Analog: the stick click levels the view while the stick is pushed

**Why.** Community report: clicking the right stick should reset the view to straight even with up or down
held on it. Any up / down push cancelled the levelling, and a stick is rarely dead centre while it is clicked.

**What changed.** `main.c` (the Dual Analog pad read): while R3 is held, and for the click's 400 ms, the view
comes level whatever the stick's up / down; after that the stick tilts it again. The look buttons (L2 / R2)
still end the levelling at once. Not a fight rule (the sim's `look` 2 is unchanged): no rules number.
**Not checked:** on a controller (there is none in a chat); it builds and `ctest` passes.

**Way back.** Revert this change (put the `rsy` branch back before the `r3` one).

## 2026-12-03: Community fixes, third pass: AW-R/4's burst, real barrels, mines, WR-RS7's jam, stealth, part specs (rules 36)

**Why.** HexedShadowWolf's third list (0.1-TEST.1193, PC; project doc `claude/community-bug-triage.md`). Each fix
below was read from the disc's own code or data (MoA VS engine FDAT 209, menu module FDAT 206), not guessed.

**Cause and now.**
- **AW-R/4 fired one rocket a trigger** (rules 32 had read its fire pattern as "one a side"). The gun fire routine
  (`0x80080DF4`) keeps a burst counter in AC +0x47: a trigger loads it with pattern bits 4-5 (an alternating
  weapon: x 2 + 1), each further shot comes by itself bits 6-7 ticks later and takes one off, and an alternating
  weapon fires from side B while it is odd. AW-R/4 is 0xAB: **6 rockets a trigger, left and right in turn, every
  third tick**, then the reload. Weapon `burst` / `burst_gap`, fighter `burst_left` (replaces `alt_side`, in the
  match hash). No other gun has bits 4-5.
- **Shots leave from the weapon's own barrels.** The game fires from points kept in the weapon's model
  (`0x80078888` -> `0x8005A8D4`: pair n of the piece's point list, the list missile tubes already came from).
  Ours took the forward-most point of the part as drawn and offset or mirrored the other shots by estimate:
  - **right-shoulder cannons fired from the left** (WC-ST120, WC-LN350, WC-XP4000, WC-XC8000, WC-01QL, WC-SPGUN:
    the forward-most point of the right unit came out mirrored);
  - **WG-XW11's two shots left side by side**; its model has an upper and a lower barrel, 12 apart;
  - **paired weapons closed up or spread with the strafe direction** (WX-C/4, AW-GT2000): the second side was
    the first one mirrored across the AC, and the first moved with the body's lean. Each side now has its own
    barrel; the shots of a trigger fly parallel from them, as the game's (the lock aims from the first barrel);
  - AW-MG25/2's and WX-C/4's four barrels are the model's (were "8 units apart by estimate").
  `acr-import` writes the points for hand weapons and every weapon-arm piece too ("#tube" lines, piece header
  "(points v2)"; AW-R/4 keeps its in arm pieces 2 / 6). `main.c` `weapon_barrels` measures them on the drawn
  model each frame (offline) and on the standing model with the weapon raised (online, rankings: weapon
  `barrel` / `barrel_ok`, to a 4-unit grid); `acr_gen1_battle.c` `barrel_at` / `spawn_shot_from` pick the barrel
  as the game does (side B while the shots still to come are odd, the second pair while & 2). An import without
  the points keeps the old offsets.
- **WRR-10 had no projectile** (range 0 on the disc, removed on its first step, as the bomb dispensers were).
  Its mine now exists (shot family F, update `0x8008D0A4`, record `0x800928E4`): launched at 200 along the aim,
  20 slower each tick (about 1,100 on), then it floats, bobbing; after 10 ticks any living AC within 400, **the
  one that laid it too**, sets it off, as does touching the stage or another AC / unit, or 200 ticks passing.
  The burst is explosion #19 (read from `0x800936BC`: 100 / 500 / -50 / 2250, 5 ticks) with the mine's whole
  hit as splash (2,240, impact 59), sound 6 at 127. Drawn as effect model 63.
- **WR-RS7's hit did not switch the FCS off, and showed nothing.** Hit flag 0x40 (damage routine `0x800796A4`)
  sets AC +0x3A to the attack (200 ticks, about 9 s; half with a NOISE CANCELER head): while it counts down,
  missile locks are wiped every tick and there is no gun lock. Each of those ticks the game puts one of four
  purple pictures (atlas 284-287) over the AC's middle (`0x8007CF28`): the "electrical" effect. Fighter
  `jam_ticks` (in the match hash), `noise_canceler`.
- **P77-ST did nothing.** AC +0x16E: the radar (`0x800570B4`) doesn't draw a stealth AC's blip. That is all it
  does in the fight engine. Fighter `stealth`; `main.c` leaves an enemy stealth AC off the radar.
- **WC-SPGUN played the laser.** It is an energy slug gun on fire sound 4, as WC-ST120 (`sfx.c`).
- **Your own AC in the Arena list was the default green**: it was drawn from the hangar's old four-colour
  field, not its CHANGE COLOR paint (`arena.c`).
- **ASSEMBLY lit only one shoulder of a two-slot back unit**: both now, on either back row (`main.c`).
- **PART SPECS lacked the worded fields.** Added with the disc's own labels and words (menu tables
  `0x800D2988`-`0x800D29E8`): weapons WEAPON LOCK (by lock class: WIDE & SHALLOW, STANDARD, SPECIAL, NARROW &
  DEEP, NONE) and AMMO TYPE; FCS LOCK TYPE (the disc's label for its lock area); heads COMPUTER TYPE, MAP TYPE,
  NOISE CANCELER, BIO SENSOR, RADAR FUNCTION, RADAR TYPE; back radars RADAR FUNCTION and RADAR TYPE (STANDARD,
  CIRCLE, OCTAGON, GRID). `garage.c` `k_word_rows`; five new spec keys in `demo_data`.
- `ACR_REPLAY_RULES` 36 (online play needs both sides on this build; older replays don't play). The disc data
  is read again on the next start by itself (notice "WEAPON BARRELS" in MAIL).

**Seen** (headless, MoA import): the measured barrels (`ACR_DBG_MUZZLE=1` logs them: right-shoulder WC-ST120 at
+40, was -47; WG-XW11's two at 171 / 159 up; AW-MG25/2 and WX-C/4 four each; AW-R/4 one a side); AW-R/4's
rockets in flight together; mines floating in a row behind a walking AC and bursting; the jam's purple flicker
(forced on the player's AC); PART SPECS for a head and a back weapon. Tests: `test_gen1_battle` (burst of 6,
two barrels, the mine's slide, burst and splash, the jam); `ctest` 46/46.
**Not checked:** on a real device; online (the standing-model barrels); the Arena list's colours and the
two-shoulder highlight by eye; WR-RS7's jam on an opponent by eye; the sounds.

**Looked at, not changed.**
- **WG-RF35's recoil animation**: the firing animation is the game's second animation layer (AC +0x6D), which
  ours doesn't play yet for any weapon (`docs/feel/animations.md`). Its timing (the post-shot hold) is in.
- WG-XW11's second shot: in the game it flies along the barrel even with a lock (`0x800812E8` jumps into the
  no-lock path). Ours gives both the lock's aim. (Fixed 2026-12-06, rules 39.)

**Way back.** Revert this change. Piece by piece: burst: `w->burst = 0` in `demo_data.c` (one rocket a trigger
again); barrels: make `weapon_barrels` in `main.c` return 0 (the old muzzle and offsets); mine: drop the
`FX_FAM_MINE` block in `demo_data.c`; jam: `w->jams = 0` there; stealth: drop the two `stealth` tests in
`main.c`; SPGUN: the SLUG line in `sfx.c`; Arena colours: the `mine && g_draw_paint` branch in `arena.c`;
highlight: the `both` block in `main.c`; specs: empty `k_word_rows` in `garage.c`.

## 2026-12-03: AI pilot training, step 3 follow-up: no snapshots, option parts from your fights

**Why.** Owner, after PR #288: snapshots were never asked for (they came from a line in the plan, filled in
by the chat); option parts should be placed from the collected data, not picked; and it should be clear that
the pilot keeps learning past 10 fights.

**What changed.**
- Snapshots removed: no `-snapshots.toml` (a leftover one is deleted when the save's AI pilot file is read),
  no OPPONENT row on SPAR (it always fights the pilot as it is now), no list on DATA (a short note there
  instead: every counted fight after the 10th is recorded and fitted, newest 100 kept, newer count more).
- AI BUILD option parts are automatic (`auto_options()` in `ai_pilot.c`): each option fitted for at least
  half the (weighted) fighting time, most used first, while the core has slots; never SP-MODERN. Placed at
  every refit, after AI BUILD changes and BEST FIT, and once when the section opens for older builds.
- The main page's title reads TRAINED ON N FIGHTS past 10 (was TRAINING 10 / 10).

**Way back.** Revert this PR: snapshots and the page's old title come back; options go back to BEST FIT's.
Only the options: drop the `auto_options()` calls.

## 2026-12-03: AI pilot training, step 3: the GARAGE > AI PILOT pages and SPAR

**Why.** Owner's AI pilot training plan (`docs/AI-PILOT.md`, project doc `claude/ai-training-mode.md`), chat 3
of 5: the section's own pages, SPAR first so the owner can play-test against their own pilot.

**What changed.**
- GARAGE > AI PILOT is now a list: PILOT REPORT, AI BUILD, PROFILE TEXT, SPAR, SUBMIT, DATA (crossed out
  until they can open; PROFILE TEXT and SUBMIT wait for step 4). The pages are in the new
  `src/platform/sdl3/ai_pilot_pages.inc` (included by `ai_pilot.c`); all of it reads at 640x480.
- **SPAR**: your garage's AC against the AI build flown by your pilot (or one of its snapshots), on a stage
  you pick, no time limit. New `g_rogue_fight` 5 in `main.c`: not recorded, not booked anywhere (no ladder,
  record, Community Arena list, rankings, online co-op), not offered in split screen / two hubs / online.
  Ends back on the SPAR page with who won.
- **PILOT REPORT**: five pages of bars from the analyzer's stats (overview, distance, booster, weapons,
  parts). Weak areas show only as numbers; no text points them out.
- **AI BUILD**: the pilot's AC, slot by slot, from the parts it has data for (amber: little data), by the
  game's fitting rules, with BEST FIT and a VS START check. Leaving it fits the pilot to the new parts.
- **DATA**: fights, snapshots (the pilot at every 10th fight, newest 5, `ai-pilot/<save>-snapshots.toml`),
  RESET AI PILOT behind a NO / YES box (fights, pilot, AI build and snapshots deleted; the answer and the
  Community Arena entry stay).
- **Ready**: at the 10th fight a RAVEN NET mail "AI PILOT READY" (new `mail_system()` in `mail.c`; no NEW
  MAIL notice, MAIL glows as for update mails) and the GARAGE's AI PILOT entry glows amber until opened
  (`ready_seen` in the save's `ai-pilot` file).
- Nothing changes in fights, recording, the Community Arena or the rankings. ctest 46/46.

**Way back.** Revert this PR: the page goes back to step 2's (TRAINING x / 10 and one line about an update),
SPAR and the glow go, and older games ignore `ready_seen` and the `-snapshots.toml` file (delete it by hand
if wanted). Only SPAR: in `main.c` drop the `g_spar_go` block and the `g_rogue_fight == 5` lines; the page's
FIGHT then does nothing.

## 2026-12-03: AI pilot training, step 2: the analyzer (your fights become a pilot)

**Why.** Owner's AI pilot training plan (`docs/AI-PILOT.md`, project doc `claude/ai-training-mode.md`), chat 2
of 5: turn the recorded fights into a pilot that fights like the player, mistakes included, and give it its
base AC (BEST FIT) at 10 fights.

**What changed.**
- New `src/gen1/acr_gen1_trainer.{h,c}` (no OS calls, integer maths): the fights pooled into readable stats
  (newer fights count more: a fight's weight halves every 10 newer ones; fights on the AC's own leg type count
  4 times), then the stats turned into the hard brain's numbers. Each number starts at the balanced pilot's and
  moves only with enough data. The conversions were measured by flying AI pilots with known numbers through the
  recorder. Also: parts with data (with a low / enough confidence) and BEST FIT (the whole AC fought with most,
  then each slot's most used part where the AC still passes VS START).
- `ai_pilot.c`: at the 10th counted fight the base AC (BEST FIT, names and paint from the garage) is assembled
  and the pilot fitted to it; every counted fight after that fits the pilot again. Both are kept in
  `ai-pilot/<save>.toml` (`[pilot]` and an `ACRBUILD` section, between the header and the fights). A save that
  reached 10 fights before this update is fitted when GARAGE > AI PILOT opens.
- GARAGE > AI PILOT after training: "fitted from N fights", the AC's name, the distance it fights at, boosts a
  minute and the most used weapon; the section's crossed-out pages fold into one line until step 3.
- Tests: `test_gen1_trainer` (six scripted pilots: each fitted pilot fights more like its original than the
  balanced pilot does, about 40 % as unlike overall; their standout habits come back; recency, leg types, BEST
  FIT, bad input). Nothing else plays differently: no pilot is uploaded yet, the Community Arena and rankings
  are unchanged.

**Way back.** Revert this PR. The game then ignores the `[pilot]` and `ACRBUILD` sections in `ai-pilot/` files
(the step 1 reader skips them) and the page says the pilot comes in an update again. Only the trainer: drop the
`refit()` calls in `ai_pilot.c`.

## 2026-12-03: AI pilot training, step 1: opt-in, recording your fights, pilot entries

**Why.** Owner's AI pilot training plan (`docs/AI-PILOT.md`, project doc `claude/ai-training-mode.md`), chat 1
of 5: the foundation and the recording. Your own versus and Arena fights can now train an AI pilot (opt-in,
GARAGE > AI PILOT); the pilot itself is fitted in the next step.

**What changed.**
- Hard (utility) brain: decides with a pilot profile (`acr_gen1_pilot.{h,c}`) instead of the sliders directly.
  A profile without a pilot gets the numbers its sliders always meant, so every existing opponent and
  Community Arena build plays exactly as before (checked: six fights against fingerprints from before, and 36
  rank fights the same to the step). New habits (slow missile reaction, sight delay, wasted shots, overdrains,
  AP pushes, retreat, cover, an opening routine, per-weapon distance / choice / keenness) are all off at 0.
  Weapons now carry their slot and part (`acr_gen1_weapon.slot / .part`).
- Per-fight summary (format 1, frozen) and its recorder (`acr_gen1_rec_*`); `ai_pilot.c` records versus and
  Arena fights (not Rogue Arena, missions, AC TEST, rankings), counts finished fights (a win or a loss, 15 s or
  more), shows REC, and keeps the newest 100 summaries per save in `ai-pilot/<save>.toml`.
- GARAGE > AI PILOT: OPT IN / NO THANKS the first time, then TRAINING x / 10 and what was seen so far.
  NO THANKS moves it to SYSTEM > AI PILOT TRAINING (ON / OFF).
- Community Arena entries (`ACRARENA 1`: build + pilot + phrase slots + fight count) are read and flown with
  their pilot (arena and rankings); their profile shows no share code. The ranker re-fights an entry that
  changed under its code (`ranker/builds.txt`).
- Relay: `POST /v1/arena` (one entry per player, refused under 10 fights or out-of-range numbers); a player's
  entry replaces their older shared builds in the arena list; entries have no share code. Needs a redeploy.
- Follow-up (PR after #285): the relay fixture check ignores CR LF line ends (Windows checkouts), which
  failed `gen1_community` on the Windows build.

**Way back.** Revert this PR. Game only: the old brain code comes back with the same play. The relay keeps
working with an older game (entries carry their build); to take the relay back, deploy the previous
`relay/worker.js` (the added `kind` column is ignored by it, and entries then show as plain builds).
`ai-pilot/` files left in the save folder are harmless.

## 2026-12-03: 10 more stages everywhere, 3 more in versus; pickers by preview, at the disc's angles

**Why.** Owner: add Project Phantasma's and more of Master of Arena's stages to the Arena, Rogue Arena and
versus; drop the names in stage selection and let the previews show the stage, from the same angle as the
original pictures. Details: `docs/ARENA.md` (end of "More stages").

**What changed.**
- acr-import: Project Phantasma's 20 fight stages as stages 70-89 (`acr_export_pp_fight_stages`), with its own
  lights and out-of-area boxes; existing imports with that disc get them at the next start.
- One stage list for every mode (`stage_list.c`): 18 stages in the Arena, Rogue Arena (solo, co-op) and versus,
  plus 21, 76 and 77 in versus only. Versus skips stages the import lacks.
- Pickers: no names, the preview and its place in the list; Rogue Arena's stage list is now a preview turned with
  LEFT / RIGHT. Previews hold each stage's disc-picture camera (`k_shots`) with a slow sway; skies added for the
  new open-air stages.

Not checked on screen. Co-op online still needs the same discs imported on both PCs (now including Phantasma's
stages, if either has them).

**Way back.** Revert this PR. Stage folders 70-89 left in an import are harmless.

## 2026-12-03: AI settings taken out of SETTINGS

**Why.** Owner: the player doesn't need to mess with the AI. Anyone who had changed it goes back to the
standard (each opponent flies its own disc's AI) when they update. Community Arena keeps our custom AI.

**What changed.**
- `settings.c` / `settings.h`: AI BRAIN and AI STYLE rows gone; `ai_utility` / `ai_style` are no longer read
  from or written to `settings.toml` (an old line is ignored, so the standard comes back by itself). The
  struct fields stay, always 0.
- `garage.c`: SETTINGS (hub SYSTEM column and the menu page) no longer lists AI PILOTS in Gen 1 builds. With
  `-DACR_GEN2=ON` the same slot is now "TEST OPPONENT" (its only row left).
- `main.c`: fights, start-up and leaving SETTINGS set the original brain / own-disc style directly. The
  community rankings still switch to the utility brain themselves.
- Community Arena builds were already pinned to the utility brain in their profile (`acr_gen1_community.c`),
  so they're unchanged. Docs: `docs/AI.md`, `NETPLAY.md`, `GEN2-GATE.md`.

**Way back.** Revert this PR (the old `ai_utility` / `ai_style` lines are still in old settings files, so a
revert picks them up again).
## 2026-12-03: Mission 8 (Cavern Invasion) full; exit boxes strictly inside

**Why.** Owner's pick for chat 4r: m8 from ACG1PLUS's full spec (its PR #66).

**What changed.**
- Missions: `data/missions/moa/moa-m08.json` (full); new unit kind `turret-b` (`acr_gen1_battle.c`
  `k_kind_rules`, range from the placement's word 15).
- `player_in_box` (`acr_gen1_mspec.c`): strictly inside, as m8 and m10's code test; a player standing exactly on a
  box's edge no longer counts. Way back: `<` / `>` in place of `<=` / `>=` there. Missions only (no replay change).
- Tests: `test_m8`; full-spec count 8. Flown in the sandbox on the real map (radio, win, turrets).

## 2026-12-03: Wave bursts catch the swinging AC; MOONLIGHT's sparks and smoke trail

**Why.** Owner: follow the code, where a wave's burst also hurts the AC that swung (the explosion spawner is
passed no owner). And map the last wave effects. Notes: `docs/research/gen1-blade-waves.md`.

**What changed.**
- Fight (`acr_gen1_battle.c` `spawn_wave_blast`): the burst no longer skips the swinging AC (replaces the
  2026-11-28 "waves are the exception" rule). `ACR_REPLAY_RULES` 35. Test: LS-1000W at 400 now hurts the
  swinging AC too; at 3,000 it doesn't.
- Effects (`fx.c`): MOONLIGHT's wave throws 15 sparks where it hits (sprite 282, cyan-white, flying out and up
  for 20 ticks) and leaves a smoke puff every tick it flies (sprite 295, 4 ticks, growing). The other blades'
  waves have neither, as on the disc.

The beam's own colours are still not tied to the disc (the doc lists what was ruled out and the lead).
Not checked on screen.

**Way back.** Revert this PR. To restore only the old splash rule, put back
`if (s->owner < ACR_GEN1_MAX_FIGHTERS) bl->fmask = (uint8_t)(1u << s->owner);` at the end of
`spawn_wave_blast` and set the rules back to 34 (and `GOLDEN_RULES`).

## 2026-12-03: Blade waves in their blade's colour, and they explode

**Why.** Owner: each wave is the colour of its blade, and the waves explode; the explosion is a big part of the
attack. Mapped from the MoA code: `docs/research/gen1-blade-waves.md`.

**What changed.**
- Fight (`acr_gen1_battle.c`, `.h`): a wave that hits an AC, a wall or the floor bursts like a model shot:
  explosion record 0 (the big one) for LS-2001 / 200G / 3303 / 1000W, record 17 for MOONLIGHT (#5's size),
  with a splash of attack / 8 and impact / 4. The swinging AC is never caught in its own wave's burst. A wave
  that runs out of range just goes. New shot field `wave_rec`. `ACR_REPLAY_RULES` 34 (old replays don't play).
  Test: LS-1000W up close now takes a little more than 246 (the burst), the swinging AC nothing.
- Effects (`fx.c`): waves take their blade's colour from the disc table (`0x80051DF4`): LS-2001 purple-pink,
  LS-200G green, LS-3303 yellow, MOONLIGHT blue, LS-1000W red, dimming 4 a tick as in the game. The blade
  beam uses the same colours (replaces the by-eye table: LS-200G was light blue, LS-1000W red-orange).
  MOONLIGHT's burst draws as the blue fire sphere (model 61).
- Import (`acr_hud_moa.c`): an effect model takes the picture whose own palette it uses when several share a
  VRAM spot. Changes model 61 (blue fire, was red), and **models 56 and 65** (WC-IR24 / WC-01QL / AW-XC5500
  bolts and WX-C/4) from the orange fire picture `fx-10` to `fx-21` (white-violet), which is what VRAM holds for
  their palette: to check against the original. `shots.txt` marker "(c v3)": every import re-exports the effect
  pictures on the next start (mail line BLADE WAVE LOOKS).

Not done: MOONLIGHT's 15 sparks and smoke trail; the beam's own palettes (RTIM 61 TIMs 17-21, not yet tied to
the beam mesh). Not checked on screen.

**Way back.** Revert this PR. To keep the colours but drop the bursts, remove the `spawn_wave_blast` calls in
`shots_step` and set `ACR_REPLAY_RULES` back to 33 (and `GOLDEN_RULES` in `tests/test_replay.c`).

## 2026-12-03: Blade waves look like the original's

**Why.** Owner: a fired blade wave looked like a regular shot. The mapping was done (the wave spawns through the C
model-shot spawner `0x8008E664`, records 7 / 11 / 6, see `acr_gen1_battle.h` "Blade waves"), but the effects code gave
waves no look (`fl = NULL`), so they fell back to the stand-in shot streak.

**What changed.**
- `src/platform/sdl3/fx.c`: waves now draw as their C record's model 60, rigid, at the record's scale: record 7 for
  LS-2001 / LS-200G / LS-3303 (scale 3,072), 11 for LS-1000W (3,600), 6 for LS-99-MOONLIGHT (3,600, cyan light).
  Model 60 is a flat additive arc (about 1,700 x 100 x 1,400 model units); WX-ED2 uses the same model at scale 512.
  The light it casts, its hit flash word and flare come from the record too. Wave chips (20) unchanged.
  Not drawn: the explosion the records name on impact (7 and 11: model 0, the big one; 6: model 17). The fight sends
  no blast for waves (they are the splash exception), so the effect isn't shown; to add if the original shows one.
- `tools/acr_import/acr_hud_moa.c`: `fx/shots.txt` "c" lines carry light, light RGB, hit flash, blast and flare
  ("(c v2)" in the header). `acr_import.c`: imports without "(c v2)" re-export the effect pictures on start
  (disc refresh bit 4096, mail line BLADE WAVE LOOKS). Older 4-number lines still parse: the model draws without
  the light / flash.

No fight rule changed (replay rules unchanged). Checked: the importer's output against the MoA disc's C table
(records 6 / 7 / 11 = model 60). Not checked on screen.

**Way back.** Revert this PR (waves go back to the stand-in streak; a v2 shots.txt still reads fine in older builds,
whose sscanf takes the first four numbers).

## 2026-12-03: Rogue Arena and online versus get all eight stages

**Why.** Owner: the four stages added to the Arena on 2026-12-02 should be in Rogue Arena and online too.

**What changed.**
- `src/platform/sdl3/rogue.c`: Rogue Arena's stage list (solo and co-op) adds Pillar Hall, Dark Warehouse, Seabed and
  Snow Bunkers (was the original four). The STAGE popup grows to eight rows (fits a 480-line screen).
- `src/platform/sdl3/net_menu.{c,h}`: online / LAN versus adds Garden Plaza and Night City, which it never had
  (`NET_MENU_STAGES` 7 -> 9; the open test floor stays last). The link sends the stage number, not its place in
  the list, so the order change is safe; both PCs need the stage in their import, as before.

**Way back.** Revert this PR.

## 2026-12-03: COMMUNITY ARENA opens sorted by rank

**Why.** Owner: now that builds have ranks, the list should be by rank, 1 on top.

**What changed.** `src/platform/sdl3/arena.c`: `comm_sort` (0 newest, 1 rank) became `comm_newest` (0 rank, 1 newest),
so the list opens by rank: ranked builds 1, 2, 3 ..., then NEW builds newest first. X: SORT switches to newest first.
The header says BY RANK only when the list has ranks (with none, both orders are the same: newest first).

**Way back.** Revert this PR (the list opens newest first again; X still sorts).

## 2026-12-03: Windows and Xbox builds fixed; community rankings best of 5

**Why.** The Windows and Xbox builds had failed on main since the Gen 1 enemy-AC merges (#256/#257), so no packages
were made for the rankings PRs. Owner chose best of 5 for the rankings (close pairs depended on luck at best of 3).

**What changed.**
- `tools/acr_import/acr_enemy_ac_moa.c`: writes `enemy-acs.toml` with `"wb"`, not `"w"`. On Windows text mode made the
  lines end `\r\n`, which failed the `import` test's line checks (the game's reader was fine either way).
- `src/platform/xbox/Makefile`: adds `src/gen1/acr_gen1_eac.c` (`acr_gen1_battle.c` calls `acr_gen1_eac_find`).
- Rankings: `RANK_ROUNDS` 5 in `ranker.c` (passed to the fight copies; the window says BEST OF 5); `--rank-rounds`
  defaults to 5. The results file is keyed by rounds, so the next ranker run fights every pair again, once.

**Way back.** Revert this PR. For best of 3 only: set `RANK_ROUNDS` / `RANK_ROUNDS_STR` back to 3 (and the default in
`main.c`); the next ranker run then fights everything again at best of 3.

## 2026-12-03: Admin page RENAME for community builds

**Why.** Owner asked to be able to change a build's names from the admin page.

**What changed.** `relay/worker.js`: `POST /v1/admin/builds/<code>/rename` (`{"ac","pilot"}`, cleaned to the HUD font,
19 at most) rewrites `ac_name` / `pilot_name` in the stored build and keeps them in a new `renamed` column (with the
original names), so a re-upload by the player keeps the owner's names. Admin page: RENAME button with an inline form;
"Renamed by you (was ...)" on the card. Code, rank and players' records are unchanged. Tests: `relay/test.mjs` +9.
Game: nothing (it reads the names from the list).

**Way back.** Revert this PR. Renamed builds keep their new names in the stored file; the `renamed` column is then unused.

## 2026-12-03: Community rankings, part 2: the ACR Ranker, ranks on the relay, RANK column in COMMUNITY ARENA

**Why.** Owner: one app that does everything, started by hand; ranks shown in the game. `docs/RANKINGS.md`.

**Now.**
- `acr-ranker` (new, Windows + Linux packages): starts `armored-corer --ranker`. First run: paste the relay admin key
  (checked, kept in `ranker/key.txt`). Then: fetch the list, fight the missing pairs in hidden copies of the game
  (one a core, own save folders), standings, upload, table.
- Relay: `POST/GET /v1/admin/ranks`; `/v1/community` starts with `#ranked` / `#rank` comment lines.
- Game: COMMUNITY ARENA list has a RANK column (NEW when unranked), X: SORT (newest / by rank); the profile shows rank
  and record. `acr_gen1_community_read` reads the rank lines.
- `acr_pref_path()` (`pref_path.h`) replaces every `SDL_GetPrefPath("Hatdagger", "Armored-CoreR")`; `ACR_PREF_DIR`
  overrides it (the ranker's fight copies). Unset, it is the same folder as before.
- `ACR_HIDDEN=1`: the window starts hidden (the fight copies). Rank and ranker runs never go fullscreen.
- **Fix:** relay answers were cut at 8 KB (`RELAY_BODY`, and Relay.java on Android), so a Community Arena list of more
  than about 15 builds arrived cut short since PR #268. Now 256 KB.
- Relay test "report limit 1" failed at random (a report in the same millisecond as the approval); the test waits 5 ms.
- Updater (Linux): `chmod +x` also on `acr-ranker`.

**Way back.** Revert this PR. The relay keeps any uploaded ranks in its settings table (harmless; older games skip
the lines). `ranker/` in the save folder can be deleted.

**Seen** (headless, MoA import, local relay with the 7 shipped builds): key screen, the fight screen, upload, the
table; a second run fought nothing (results kept); `acr-ranker` started the ranker; the list with RANK / NEW, X: SORT
and the profile's rank. `ctest` 44/44, relay 89 checks. **Not checked:** Windows (the hidden fight copies' output pipe
and the launcher); pasting from a real clipboard; the live relay.
## 2026-12-03: The hard (utility) brain fires rockets; Community build PILLBOX fights again

**Why.** Community report: the Community Arena build PILLBOX (EKV7-D6EZ: weapon arms, two back rocket units, no hand
weapon) never fought back (0 shots in all 6 ranking fights, `docs/RANKINGS.md`).

**Cause.** Rockets are straight-firing (no lock box, `box_w`/`box_h` 0). The hard brain only pulled the trigger with
the target in the lock box, so it never fired them. Worse, it picked the rockets at the start (the arm gun was out of
reach at 10,000) and its "stay on the current weapon" bonus kept it there, so the arm gun never came out either.

**Now** (`src/gen1/acr_gen1_ai.{h,c}`, hard brain only; the original brain already fired guns by its own cone):
- The view gets `straight[]` per weapon and `in_line`: the current weapon is straight and the target's hit cylinder
  sits under the facing and view tilt, within 5,000 (`STRAIGHT_REACH`; rockets have no lead).
- Rockets fire when on line (no waiting for a lock); aim error is a third while rockets are up.
- Weapon choice: a straight weapon scores 10 less than a locking gun in reach, 30 less beyond 5,000.
- `ACR_REPLAY_RULES` 33 (online play needs both sides on this build; ranking results start afresh). Golden hash
  unchanged (no rockets in the fixed fight). Test: `test_gen1_ai` (rockets fire on line, hold off line).

**Way back.** Revert this PR.

**Seen** (headless, MoA import, the 7 shipped builds, round robin): PILLBOX now fires its arm gun (210-320 of 400 a
round) and goes from last (0-6) to first (6-0); the other six keep their order. Forcing the rockets, it fires them
(12 a round). `ctest` 44/44. **Not checked:** in play on screen.

## 2026-12-03: Community rankings, part 1: AI-against-AI fights between community builds, and the standings

**Why.** Owner: simulate fights between community submissions and rank them; run on the owner's PC; Green Silo only.
Plan: `docs/RANKINGS.md` and project doc `claude/community-rankings.md`.

**Now.**
- `--rank-fight A B` / `--rank-pairs FILE` (`--rank-rounds`, `--rank-stage`): the game skips the menus, fights
  Community Arena builds against each other (both flown by the community pilot, best of 3, sides swapping, Green
  Silo, not mirrored, the hard utility brain whatever SETTINGS says), as fast as it can step, prints RANK lines and
  exits. Nothing is booked in the player's Community Arena record.
- In those fights only: each pilot's random numbers come from its build's code, each round starts clean
  (`NET_CLEAN_START`), the models are loaded before the fighters are set up, and shots leave from the standing
  model's muzzles (as online), so a fight's result doesn't depend on the order or on frame timing.
- `src/gen1/acr_gen1_rank.{h,c}`: results file, pairs still to fight, standings (tests `test_gen1_rank`).
- Normal play is unchanged: every new line in `main.c` is behind `g_rank` / `rank_start_` except `#include <stdio.h>`
  and `acr_replay.h`.

**Way back.** Revert this PR. Nothing is saved by it (no files written in normal play).

**Seen** (headless, MoA import, the 7 builds shipped on 2026-12-03): the 21-fight round robin in 3.5 s; 42 ordered
pairs in two shuffled batches gave identical results both ways round. `ctest` 44/44. **Not checked:** Windows; a
list of 100.
## 2026-12-03: Community build moderation: owner page, word filter, REPORT, list fetched on opening

**Why.** Owner: a simple way (phone or PC, no Cloudflare dashboard) to take down or delete offensive community builds,
a word filter on uploads, a REPORT button, and builds already shipped in updates leaving games too. Full doc:
docs/MODERATION.md.

**What changed.**
- `relay/worker.js`: owner page at `/admin` (sign in with the ADMIN_KEY) and `/v1/admin/*` routes (take down, put
  back, approve, delete, ban, word list, report limit, approval); word filter on uploads (403 `name not allowed`)
  and on the list; bans (403 `uploads blocked`); `POST /v1/builds/<code>/report` (3 homes = taken down);
  public `GET /v1/community`; the owner's `GET /v1/builds?latest=` now returns that same list (taken-down builds
  left out); a taken-down code answers 404 `removed`. New tables / columns made on first use.
- Game, `src/platform/sdl3/arena.c`: opening COMMUNITY ARENA fetches `/v1/community`, keeps it as
  `community-list.txt` and uses it over the built-in list; the entry is open whenever a relay is set; profile
  **Y: REPORT** (YES / NO window) hides the build on this PC (`community-hidden.txt`) and reports it.
  `garage_builds.inc`: plain messages for a refused name, a blocked save, a taken-down code.
- `.github/workflows/relay-deploy.yml`: deploys the relay when `worker.js` changes on main (needs the
  `CLOUDFLARE_API_TOKEN` secret; without it, tests only). `relay/wrangler.toml`: `keep_vars`, id filled in by CI.
- Tests: `relay/test.mjs` 37 → 80 checks.

**Way back.**
- Everything: revert this PR. The relay keeps working on its old code (paste the old `worker.js`, or let the deploy
  workflow put it back); the new tables and columns are simply unused.
- Game only (keep the shipped-list behaviour): in `comm_load`, read only `ACR_COMMUNITY_FILE` / `acr_community_list`,
  and make `comm_sync_start` return 0. Players' `community-list.txt` / `community-hidden.txt` can be left; they are
  then unused.
- Owner page only: remove the `/admin` route in `handle` (the API stays usable with curl).
## 2026-12-03: MAIL folders, the SYSTEM UPDATES and COMMUNITY ARENA threads; update mail without the NEW MAIL pop-up

**Why.** Owner: mail was piling up and getting lost. Asked for a folder per game, the system update mail as one mail
thread (newest at the bottom, opening on the newest notice), no NEW MAIL pop-up for system updates (the hub's yellow
MAIL glow stays), and a daily Community Arena thank-you thread with the new builds' names and pictures.

**Now.** MISSION > MAIL opens on a top list (cursor on the first row with something unread):
- **SYSTEM UPDATES**: every RAVEN NET notice (update mails, DISC DATA UPDATED) in one mail, oldest at the top, newest
  at the bottom, a rule between notices, unread notices' headings marked NEW. Opens on the newest notice (its heading
  at the top of the box, or the very end if the rest fits); Up/Down scroll a line, Left/Right or L1/R1 a page. Opening
  marks the whole thread read. **No NEW MAIL pop-up** for these any more; MAIL still glows on the hub while unread.
- **COMMUNITY ARENA**: once a day (the first start of a day) the Community Arena list is compared with the codes
  already announced (kept in `mail.txt`, up to 400); new builds go into a new notice with a thank-you line and, per
  build, pilot, AC, share code and its profile picture (the build's own paint; "NOT IN THE ARENA NOW" once it has left
  the list). The first notice lists everyone already there. This one **does** get the NEW MAIL pop-up ("FROM COMMUNITY
  ARENA", kept if the game is closed before A). `ACR_COMM_MAIL_NOW=1` checks again the same day (testing).
- Folders **ARMORED CORE**, **PROJECT PHANTASMA**, **MASTER OF ARENA**: each game's own mail (MoA's 20 story mails
  live in MASTER OF ARENA; the other two are empty until those games' mail is hooked up), dimmed with EMPTY when empty.
- Code: `mail.c/.h` (`mail_set_game(folder, ...)`, `mail_community_check`, `mail_ui.level/top/folder/thread`),
  `arena.c` (`arena_mail_community`), `missions.c` (MoA's mail in its folder), `main.c` (the daily check after the
  arena is loaded; the screen size set before MAIL draws, for the pictures). `MAIL_MAX` 40 -> 80 notices.
- `mail.txt` gains `noticefrom`, `commday`, `commseen` and `cmail` records; old files load unchanged (their mails all
  go into SYSTEM UPDATES).

**Way back.** Revert this PR. An older build reading the new `mail.txt` skips the unknown records (it keeps the
update mails; the Community notices are dropped on its next save).

**Seen** (headless, MoA import, a hand-made 3-build list): the hub's NEW MAIL from COMMUNITY ARENA only (an update mail
arriving the same start gave no pop-up), the top list, SYSTEM UPDATES opening on the newest notice (16-27 / 27), the
Community thread with both notices and the three AC pictures, the MASTER OF ARENA folder. `ctest` 42/42. **Not
checked:** a real device; a live list with many builds; split screen.
## 2026-12-03: Community fixes, second pass: shots through walls, muzzle flash, flamethrower, hard AI, AW-R/4, WM-X15-EX (rules 32)

**Why.** The rest of HexedShadowWolf's reports (`claude/community-bug-triage.md`, project doc); owner: "Let's get
them all fixed".

**Cause and now.**
- **ACs fired through buildings they stood against (and were hit through them).** A shot starts at the weapon's
  muzzle, which is on the far side of a wall the AC is pressed against. `acr_gen1_battle.c` `spawn_clear`: when the
  stage lies between the AC's middle and where the shot (gun shot or missile) would start, it starts from the
  middle instead, so its first step meets the wall.
- **Right-hand muzzle flash and shots left from beside or above the gun while moving.** The muzzle was "the
  weapon's forward-most point as drawn", which is some other corner of the gun once the arm swings or the body
  leans (strafing). `demo_model.c` `demo_model_part_muzzle`: for hand weapons and weapon arms, the vertex that is
  forward-most on the standing model, placed by the current pose (the barrel end whatever the arm does). Back units
  keep the old way (they unfold, so their standing tip isn't their barrel). Offline play only feeds this to the
  fight (online already uses the standing muzzle).
- **WG-FG99's flames were small squares.** Its shot picture is sprite 8, the first frame of the 12-frame fireball
  (sprites 8-19); `fx.c` now plays the frames over the flight, one a step.
- **The hard (utility) brain emptied its guns into a wall.** It fired whenever the target was in the lock box.
  `acr_gen1_ai.c`: new view field `blocked` (the stage between the two ACs, chest to chest); no trigger while
  blocked (a missile volley already under way finishes). The original arena AI is untouched.
- **AW-R/4** (fire pattern bits 0-1 = 3 with bits 4-5): one rocket a trigger from the left and the right barrel in
  turn (weapon `alternate`, fighter `alt_side`, in the match hash).
- **WM-X15-EX**: its bombs are blue-violet and end in explosion #10 with splash (attack / 8, impact / 4, as model
  shots: **the feed is taken from the model shots, not read for this weapon**).
- `ACR_REPLAY_RULES` 32 (online play needs both sides on this build; older replays don't play).

**Seen** (headless, MoA import): the rifle's flash at the barrel end while strafing left (it was above and beside
the gun before); the flamethrower as fireballs. Tests: `test_gen1_battle` (alternating barrels); `ctest` 42/42.
**Not checked:** on a real device; the wall fix and the hard brain on a stage with buildings; WM-X15-EX and AW-R/4
by eye.

**Looked at, not changed.**
- WX-S800/2 / WX-S800-GF "smudged" back: the fight and the garage use the same texture, and the big back faces map
  onto about 30 x 60 texels of it in both. It is the disc's own low-detail panel, filling the screen because the
  pods sit right in front of the chase camera. Nothing wrong found in the model.
- Knockback on hand guns and missiles: as mapped from the disc (level from impact and stability, the push added to
  the velocity; `stagger_hit`). Left as is (owner, 2026-11-26: hit flinch stays Master of Arena's).
- Shots through a roof's corner at an AC standing on it: not reproduced; the wall fix above may cover part of it.

**Way back.** Revert this change. Piece by piece: walls: make `spawn_clear` return at once; muzzle: call
`demo_model_part_tip` for every part again in `main.c` `draw_aimed`; flames: drop the frame pick in `fx.c`;
hard brain: delete the two `blocked` tests in `acr_gen1_ai_think`; AW-R/4: `w->alternate = 0` in `demo_data.c`;
X15-EX: delete the `nb == 4` block in `demo_data.c`.

## 2026-12-03: Community weapon fixes: weapon order, paired weapons, cannons, bomb dispensers, SP-EH / SP-E+ (rules 31)

**Why.** Community reports (HexedShadowWolf, on 0.1-TEST.1051), traced in `claude/community-bug-triage.md` (project
doc); the owner asked for the confirmed ones to be fixed.

**Cause and now.**
- **Missile arms were not the starting weapon; a right-side rocket or cannon came before a left-side missile.**
  `demo_data.c` sorted the carried weapons by kind (gun, missile, blade), so every gun jumped ahead of every
  missile. Now only the blade moves (to the end); the rest keep their slot order: arms / hand, back left, back right.
- **AW-MG25/2 fired in a sideways row; WX-ED2 fired from the left only.** Every shot of a trigger left the one
  measured muzzle, spaced 40 apart sideways. Now, for weapon arms and two-slot back units (`paired_muzzle` in
  `acr_gen1_battle.c`), the shots alternate left and right, mirrored across the AC's middle from the measured
  barrel; four shots go two a side, 8 units either side of the barrel (**by estimate**: the barrels themselves are
  not measured). Applies to every paired weapon with 2 or 4 shots a trigger (AW-GT2000, AW-RF105, AW-RF120,
  AW-XC5500, AW-XC65, AW-DC/2, WX-C/4 too).
- **WC-IR24 fired four shells at once; WC-SPGUN had no lock-on.** A cannon's detail +2 is its base recoil (ACG1PLUS
  mapping/parts-tables.md), but `demo_data.c` also read it as a gun's fire pattern (IR24's 50: four shots; SPGUN's
  5: two shots, straight ahead, no lock). Cannons now always fire one shot a trigger and are only "straight" by
  their sight flags.
- **Bomb dispensers (WM-X5-AA, WM-X10, WM-X15-EX) did nothing.** Their range on the disc is 0 and a shot is removed
  once past its range, so each bomb went on its first step. Now as ACG1PLUS mapping/weapon-effects.md 4: a trigger
  takes one round and drops the record's bombs (8 / 16 / 4), each level along the facing with a random yaw (mask
  511; 255 for the 4-bomb X15-EX), a quarter of the AC's own motion, falling 8 faster a step up to 500, ending on
  the first thing it touches, gone after 100 steps. Drawn as the round glow (sprite 282, size 56). New weapon
  fields `dispenser`, `dispenser_spread`; `dispenser_fire` in `acr_gen1_battle.c`. No re-import.
- **SP-EH and SP-E+ did nothing.** Now as the menu compile does (ACG1PLUS mapping/stat-block.md): on energy weapons
  in the arm, hand and back slots (not the blade), SP-EH makes the refire wait x 100 / 120 and SP-E+ the attack
  x 115 / 100 (`demo_data.c`, beside SP-DEtq).
- `ACR_REPLAY_RULES` 31 (online play needs both sides on this build; older replays don't play).

**Seen** (headless, MoA import, test fight): AW-MG25/2 flashes at both arms and its shots meet at the target;
WM-X10 takes one round a trigger and its bombs burst on the floor in front of the AC; AW-S60/2 listed first above a
back grenade launcher. Tests: `test_gen1_battle` (paired shots left and right, a dispenser volley and its end);
`ctest` 42/42. **Not checked:** on a real device; WC-IR24, WC-SPGUN, WX-ED2 and the two option parts on screen; a
bomb's glow in flight; how close the bombs' fall is to the game's.

**Not done.** WM-X15-EX's own explosion (model 10, with splash) and tint; AW-R/4's "one at a time, alternating
sides" pattern (still fires from one point); the exact barrel points of four-barrel weapons.

**Way back.** Revert this change. Piece by piece: the order: put the kind sort back in `demo_data.c`; paired shots:
make `paired_muzzle` return 0; cannons: drop `kind == 2 ? 1 :` and put `kind != 1` back in the straight test;
dispensers: delete the `FX_FAM_DISPENSER` block in `demo_data.c` (they go back to doing nothing); the option
parts: delete the SP-EH / SP-E+ block.

## 2026-12-03: The camera no longer follows a target while a missile flies; solid weapons cost no energy (rules 30)

**Why.** Community report (HexedShadowWolf, on 0.1-TEST.1051): after firing missiles, if the enemy left the lock
box the camera followed it far beyond the box; AW-DC/2 (grenade launcher arms) took 3,200 energy a shot. Owner:
"Camera control should always be up to the player, especially when we are moving towards increasing # of enemies";
"Solid weapons should have no energy drain when fired".

**Cause.**
- Camera: the disc's own rule (VS `0x8008774C`): while the pilot's last missile is in the air the camera swings 3/4
  of the way to the target at 64 a tick, wherever the target is. Ours did the same.
- Energy: the disc has a number at weapon detail +0xA on two solid weapons (AW-DC/2 3200, WA-Finger 100; ammo
  flags 0x17, no energy bit) and the fight charged any weapon with a number there.

**Now.**
- `acr_gen1_battle.c` `camera_tick`: the missile swing is gone. The camera eases toward a target only while it is
  inside the current weapon's lock box (half the angle, 20 a tick; up / down only with a held lock), else back to
  the middle. **This differs from the disc on purpose** (`docs/feel/camera.md`).
- `demo_data.c` (weapon loading): a weapon that isn't energy damage gets `energy_per_shot` 0. The 18 energy weapons
  are unchanged. No re-import needed.
- `ACR_REPLAY_RULES` 30 (online play needs both sides on this build; older replays don't play). Tests: the camera
  check expects no pull from a flying missile; the replay tripwire moves to 30 with the same hash. `ctest` passes.

**Not checked:** in a real fight on screen.

**Way back.** Revert this change. The camera alone: put the `missile_out` branch back in `camera_tick` (target =
3/4 of the angle, step 64, while `f->last_missile` is an active missile of this fighter). The energy alone: delete
the `if (!w->energy) w->energy_per_shot = 0;` line in `demo_data.c`.

## 2026-12-03: Vertical missiles climb again (rules 29)

**Why.** Owner: "Vertical missiles are broken and barely rise now."

**Cause.** Rules 25 (2026-12-02) turned the vertical missile (flight kind 4, WM-SMSS24) toward the target from the
moment it left the tube, at its full turn rate (90 a step): it was level within about 11 steps, long before the motor
lit at 20. That is what a straight read of MoA's code (`0x80089168` -> `0x8008951C`, turn helper `0x800136E0`, a plain
"at most N a step") gives, but it disagrees with the owner's clip of the game, which shows a clear climb; most likely
the tube's straight-up angle is stored in a way the static read misses. The same read shows the missile gains **no**
speed before ignition (speed add 0 on that path); ours gained 8 a step, which is what carried rules 24's straight
climb into Green Silo's ceiling.

**Now** (`acr_gen1_battle.c` `missile_tick`): before ignition the vertical missile keeps its launch speed, swings round
to face the target (yaw, at the turn rate) and keeps climbing (pitch held); at ignition the normal homing turns it
over onto the target. Launch speed 100 for 20 steps: about 2,000 units of climb, well under Green Silo's roof.
`ACR_REPLAY_RULES` 29 (online play needs both sides on this build). Tests: the vertical-missile check now expects
"still climbing before it lights, turned over after"; the replay tripwire moves to 29 with the same hash (no vertical
missile in the fixed fight).

**Not checked:** in a real fight on screen; the climb height against the clip.

**Way back.** Revert this change. Rules 25's behaviour: put back the pitch turn and the +8 a step before ignition in
`missile_tick` (kind 4), rules 28.

## 2026-12-03: Stage previews closer and slower

**Why.** Owner: bring the preview cameras much closer to the stage centre and pan slower; Snow Bunkers not as
close; then Snow Bunkers and Ocean Platform "a little bit closer" (than before, not as close as the rest).

**Now** (`stage_preview.c`): the camera sits at 0.45 of its old distance (`NEAR`) and 0.6 of its old height on
every stage, except Snow Bunkers (32) and Ocean Platform (39) at 0.75 distance, 0.85 height. One circle takes
150 s (was 60); the indoor sway 50 s (was 20). Which stages count as roofed is unchanged.

**Seen** headless on all eight Arena stages. **Way back:** revert this change (`NEAR` 1, `TURN_S` 60, `SWAY_S` 20,
`wide` stages at 1.0 / 1.0 for the old framing).

## 2026-12-02: Snow Bunkers: no snow drawn over the pits

**Why.** Owner: snow rendered floating over the boxes the ACs drop into.

**Cause.** A stage's far plane (the ground tiled out to the horizon) was drawn everywhere, under the stage too.
On Snow Bunkers (and Garden Plaza, several mission maps) it lies level with the stage's own floor, so it covered
the floor's holes: the pits looked capped with snow while the ACs still fell through.

**Now.** `demo_stage.c` `load_far`: when the stage's own floor at the far plane's height covers half or more of the
box round it, the far plane's triangles inside that box are left out (it only shows beyond the stage). Ocean
Platform's sea is untouched (no stage floor at the sea's height). The log says `stage: far plane left out inside
the stage's floor (...)` when it happens.

**Seen** (headless, MoA import): Snow Bunkers' pits open in the stage preview and the fight; Ocean Platform and
Garden Plaza look as before. **Not checked:** on a real device; the mission maps it also applies to (3, 4, 6, 15,
20, 21, 24, 33) by eye.

**Way back.** Revert this change, or set `cut = 0` in `load_far`.

## 2026-12-02: Stage previews in the Arena and Versus stage pickers

**Why.** Owner: "add the preview images to map selections for vs and arena. right now it is just text."

**Now.** ARENA's challenge window (CHALLENGE ...? / STAGE < >) and MULTIPLAYER > VERSUS (the offer box) show a
320 x 240 (4:3) picture of the picked stage above the stage row. It is the imported stage itself, drawn live as the
fight draws it (sky, textures, haze): nothing new is shipped and nothing is read from the disc beyond the import.
- Open stages (Ocean Platform, Garden Plaza, Night City, Seabed, Snow Bunkers): a high camera circling the middle
  of the two starts once a minute, pulled in when a wall is between it and the middle.
- Roofed stages (Green Silo, Pillar Hall, Dark Warehouse: a ceiling over 3 of 5 points round the middle): from
  behind player 1's start, under the roof, looking across at player 2's, swaying a little.
- The open test floor (VERSUS's last stage) is a drawn grid; a stage missing from the import says
  NO PREVIEW / RE-IMPORT YOUR DISC.
- The challenge window is bigger now (dark pop-up, the profile dimmed behind it); the VERSUS box too. Both stay
  inside the 480-high HUD's bezels.
- Each stage is loaded the first time it is shown and kept (its textures stay with GL anyway). Loading it doesn't
  change the fight's MAP SIDE.
- `ACR_PREVIEW_LOG=1` logs each preview's camera numbers (to tune a stage that frames badly).

Files: `src/platform/sdl3/stage_preview.c/.h` (new), `arena.c` (`draw_ask`), `partner_gate.c` (`vs_pick_draw`),
`main.c` (import folder and screen size handed over), `CMakeLists.txt`.

**Seen** (headless, the fuller MoA import): all eight Arena stages in the challenge window; Green Silo and the open
test floor in VERSUS from the split-screen hubs. `ctest` 42/42. **Not checked:** on a real device; the camera
choices are by eye (Seabed shows its dome from outside; Dark Warehouse is the weakest picture).

**Way back.** Revert this change. The pictures alone: delete the `stage_preview_draw(...)` line in `arena.c`
`draw_ask` and in `partner_gate.c` `vs_pick_draw` (the windows keep their new size with an empty space).

## 2026-12-02: Defend Submarine: a destroyed hull part explodes and smokes

**Why.** The one look chat 4i's mission 1 left undrawn (`fx:hull_smoke`). Without it nothing on screen tells you
a part of the submarine has been lost: the part stays where it is, as on the disc.

**Now.** When one of the hull's three parts is destroyed: small explosions around it for 41 ticks (one every 4th
tick within 500 of the part's first point), a large one with its sound cue, then smoke from the part's points
every 5 ticks for the rest of the fight. The spec's `hull_smoke` entry carries the numbers (`"pieces"` and five
more keys; ACG1PLUS's copy needs them too), `run->hull_broke` keeps when each part broke, `fx.c` draws it.
Details: `docs/missions/RUNNER.md`, "The hull's explosions and smoke".

**Also.** Four test switches for flying a spec mission with no screen: `ACR_MISSION_WATCH`, `ACR_UNITS_DOWN_AT`,
`ACR_BREAK_AREA`, `ACR_HOLD_FOR` (docs/MISSIONS.md, "Testing aids"). The unit table's eight "missing initializer"
warnings are gone.

**Seen** (headless, the real map, on top of chat 4i's fixes): the guns destroyed -> the two repair lines -> the
win standing on the deck; the middle part destroyed -> the deck still there, smoke rising from it, the sound cue
logged. `ctest` 42/42. **Not checked:** on a real device; the sizes are by eye; the big explosion's blast isn't
played (its reach isn't read) and its sound isn't heard yet.

**Way back.** Revert this change. The look alone: take `"pieces"` out of the `hull_smoke` entry in
`data/missions/moa/moa-m01.json` (the mission plays the same, without the look).

## 2026-12-02: Defend Submarine (mission 1) plays from its spec (chat 4i)

**Why.** The last step of mission 1: its spec, read in full in chat 4g and built in chats 4h and 4i, is copied
from ACG1PLUS and marked `full`.

**What changes in play.** Master of Arena mission 1 no longer runs on its hand-written rules but on the game's,
as read on the disc: you start on the raised lift in the open hatch; the radio gives the briefing (lines 22-24)
and Lana's warning (25); three helicopters attack with guns and bombs and come back when destroyed; the cruiser
comes alongside in about a minute and stays there; its two cannons and its missile launcher leave smoking wrecks;
the enemy fires at the submarine when you are far away or on the cruiser; 100 ticks after the third gun goes
"repairs almost complete", 560 later "repairs complete", and the mission is won once you stand on the submarine
with the radio quiet. Lost: falling into the sea, the hull's last piece (56) destroyed, leaving the area, your AC
destroyed. Play-test list: `docs/missions/PLAYTEST-m01.md`.

**Way back.** `ACR_MISSION_SPECS=off` plays the old rules (all missions); for mission 1 alone set `"detail"` back
to `"outline"` in `data/missions/moa/moa-m01.json`, or revert the PR.

## 2026-12-02: Mission 1 on the real map: the floor's section, the hull stays, the sight line, the cruiser's collision (chat 4i)

**Why.** Defend Submarine was flown on its real map for the first time (in the sandbox, from the owner's disc
pack; nothing of it is in the repo). Four rules that pass on the made-up test maps were wrong there. Each was
read on the MoA disc first: `docs/missions/RUNNER.md`, "Flown on the real map in chat 4i".

**What was wrong, and now.**
1. The mission could not be won, and the guns kept aiming at a player standing on the cruiser: "the player's
   section" was taken by position, which can never be the hull pieces or the cruiser (their sections carry a flag
   that rules them out). The disc reads the section of
   the floor under the AC (object +0x30). `player_in_section`, `player_on_floor` and mission 1's picker use that
   now (`acr_gen1_mspec_floor`).
2. A broken hull piece vanished and whoever stood on it fell into the sea. On the disc it stays, solid. New spec
   key `"broken": "stays"`.
3. The cruiser's cannons never fired at the submarine: the hull stopped their sight line. On the disc a sight
   line that ends on a breakable structure is clear, and mission 1's cannon also sees through its own ship.
4. The cruiser lost its collision a little over halfway to the submarine (its box wrapped round as 16-bit
   numbers): nobody could stand on it. Kept in 32 bits now.

**What changes in play.** Nothing in the missions played by default until mission 1's spec is copied (next PR):
rules 1 to 3 are only reached by mission 1. Rule 4 reaches any map with a ship (maps 1 and 6): a ship that has
sailed about 15,000 units stays solid.

**Way back.** Revert the PR. Rule 4 alone: `acr_gen1_stage_area` in `acr_gen1_stage.h` (the box back to 16 bits).
## 2026-12-02: Saves from before Master of Arena's story start it at the beginning (earlier wins kept on record)

**Why.** Found while checking the landing below on screen. The story lists a mission only while its chapter
window is open and it isn't won. A save made before the story has no chapter, so it reads as chapter 0, where
only Eliminate Fugitive is offered. If that save had already won Eliminate Fugitive on the old open list (the
first mission most people fly), nothing was offered: MASTER OF ARENA was crossed out, and chapter 0 has no
arena gate that could move the story on. Stuck for good on every existing save that had flown it.

**Now.** A save with a `[missions]` section but no `moa_chapter` is taken as "from before the story"
(`acr_gen1_mission_record_read` sets `before_story`) and settled once as it is loaded: at the game's start, on
SYSTEM > LOAD and for player 2's save (`story_adopt_old_save` in main.c -> `acr_gen1_moa_adopt`).
- **Its game was finished** (`moa_cleared = 1` in the save's arena part): the story is finished too. Every
  mission stays listed, as before the update.
- **Otherwise the story starts at its beginning.** Each Master of Arena mission's completed mark moves to a
  new mark kept in the save, `moa_before = ["MOA-00", ...]`, which the story and the list's STATUS don't count;
  failed marks go. So Eliminate Fugitive is offered again and the story runs from chapter 0. Credits, parts,
  arena ranks, the sortie totals and Project Phantasma's missions are untouched.
- The save is written back straight away with AUTO SAVE on (it then has `moa_chapter` and is never adopted
  again); with it off the game shows NOT SAVED and does the same again on the next load until it is saved.

**Not done (a choice to review).** The other way would be to work out a chapter from the missions already won.
Not done because the old list let them be won in any order, which fits no point in the story, and most were
won under stand-in rules. `moa_before` keeps what is needed to do that later.

**Seen** (headless): an old save with missions 0 and 15 won opens MASTER OF ARENA on Eliminate Fugitive (OPEN),
the first mail arrives, and its save then reads `completed = []`, `moa_before = ["MOA-00", "MOA-15"]`; the same
save with its game finished lists all 20, Eliminate Fugitive COMPLETED. `test_gen1_moa_flow` covers the stuck
state, both outcomes, the save written and read back, and saves that must not be touched.

**Way back.** Revert commit "Master of Arena's story: saves from before it are adopted, not left stuck". A save
already adopted keeps working either way (`moa_before` is simply not read by an older build, which also drops
it on its next save). To give one save its old marks back by hand: move the ids from `moa_before` to
`completed` in the `.acrsave` file.

## 2026-12-02: The mission list updates after each fight; a solo Enter Factory always leads on to the Final Mission

**Why.** Two things seen while playing the landing below with no screen.
1. After a fight the cursor went back to the mission flown, but the folder's rows were still the ones from
   before the fight. With the story that meant: the mission just won stayed listed, newly offered ones didn't
   show until the folder was closed and opened, and after Enter Factory -> Final Mission the cursor sat on the
   Final Mission, which isn't a listed row. A then opened the Final Mission's briefing and flew it again,
   where the disc offers Enter Factory again after a lost Final Mission.
2. The Final Mission chain was switched off whenever a partner was connected (`g_gate`). That was written for
   the old split screen. With the two hubs (#245) a partner is connected for the whole session, online too, so
   Enter Factory flown **alone** skipped the Final Mission and went straight to the ending.

**Now.**
- `missions_fight_over` rebuilds the open folder once the story has moved (`refresh_folder` in missions.c) and
  puts the cursor on the mission flown if it is still listed (on Enter Factory after the chain), else as near
  its old place as the list allows.
- The chain is off only for a fight **flown together** (`missions_set_together`, set by main.c before
  `missions_fight_over`: 1 for an online co-op mission, the split screen co-op flag otherwise). Flown together,
  Enter Factory is still booked as the finale with no Final Mission, as the stack had it for split screen.

**Seen** (headless): from a chapter 21 save, Enter Factory won -> the Final Mission at once -> won -> chapter 22
-> the ending -> every mission listed, cursor on the first. The same with two hubs up and player 2 idle in
their hangar (GO SOLO on the partner step): chained and finished; player 2's hub untouched.
**Not tried:** Enter Factory flown together (logic unchanged from the stack), real controllers.

**Way back.** The list: revert commit "Missions: the list is rebuilt after each fight...". The chain rule:
in `missions_fight_over` test `!g_gate` again instead of `!g_together`.

## 2026-12-02: Master of Arena's story; Destroy Berserk MTs and Assist MTs as on the disc; hidden parts to find in missions

**Why.** Fifteen pull requests of mission work (chats 4b to 4h: #172-176, #194, #231, #233, #235, #237, #238,
#240-243) sat stacked on each other and none was on main, so none of it could be play-tested (testing is from
main; claude/missions-roadmap.md "Phase 0"). Main had moved under them three more times since the last catch-up
(#244 four stages, #245 the two hubs, #246 Rogue Arena text).

**What is on main now.** Each piece has its own entry further down, with its own way back:
- Mission enemies re-checked against the disc; hidden parts picked up in missions (and drawn as the part);
  the mission hook, respawning enemies, watcher points; the small drones and walls.
- **Destroy Berserk MTs (2)** and **Assist MTs (12)** play from their specs, with Eliminate Fugitive (0) and
  Destroy Giant Tank (15) from before.
- **Master of Arena's story**: the MASTER OF ARENA folder shows what the story offers at your chapter, its 20
  mails arrive in MAIL, the two gifts, arena gates, Enter Factory -> Final Mission, the ending
  (docs/MISSIONS.md "Master of Arena's story"). `ACR_MISSIONS_ALL=1` shows every mission for testing.
- Smoke and burn on damaged mission units, out of area, the radio's own 8-line queue and line times, area
  boxes with 16-bit corners.
- **Mission 1 (Defend Submarine)**: every runner piece and its helicopter. Its spec is still an outline, so
  the mission itself plays as before until the spec is copied in (the next mission job).

**What the merge had to settle** (commit "Merge main into the mission stack (landing it on main)").
- `arena.c`: main keeps each player's place on the Arena screens in `A.v`; the story's "first win over this
  opponent" flag went in there.
- `missions.c`: main gave each player their own copy of the MISSIONS screen (`g_ms[2]`); the story's tables,
  mail text, mail pictures and per-sortie flags joined it. Player 2's copy starts with no sortie in hand. The
  story's progress itself is in the mission record, which was already each save's own.
- `main.c`: leaving MISSIONS goes to the hub the way main does it; the chain check stays.
- This file: both sides kept.

**Checked.** Builds with no new warnings; `ctest` 42/42; `acr-mspec-check moa` unchanged (0, 2, 12, 15 full;
1 "nothing missing"). On screen with no display (claude/headless-testing.md), on the fuller import: missions
0, 2, 12 and 15 start from their specs with their radio; mission 0 won -> the income and expense report ->
chapter 1 -> the next mail; the story's end as in the entry above. The mission PRs themselves were only ever
checked by their tests and builds: **play on a real device is still to do for all of it.**

**Way back.** The whole landing is one merge on main: `git revert -m 1 <the merge commit of the landing PR>`
takes all fifteen PRs and the two fixes above back out (saves written meanwhile keep working: an older build
ignores the `moa_*` lines). One piece only: its own entry below. The story only, without a revert: run with
`ACR_MISSIONS_ALL=1`.

## 2026-12-02: Rogue Arena three-pane screens back to their old text

**Why.** Commit b2f24b9 (the last commit of PR #245) had made every letter on the Rogue Arena run hub and
its neighbours 16 units, so it could be read in a 320x240 window. Owner, 2026-12-02, after trying it from
main: too big on the three-pane menus. The readability target is now a 4:3 CRT at 480p (project rule
changed the same evening), where the old sizes read fine.

**Now.** Of b2f24b9:
- Taken back out: everything in `rogue_prep.inc` and `rogue_coop.inc` (both files are byte for byte what
  they were at 8231ba3) and the bezel title / hint in `rogue.c` (`crt_title`, `crt_front`). So the run hub,
  LADDER, STAGE list, "+n P" notice, pick 1 of 3, PREPARATION and the co-op run hub are as they were: text
  9 to 13 units, the ladder in the menu pane, the stage name beside STAGE, weapons one a line.
- Kept: the 16-unit text on the one-panel solo screens in `rogue.c` (SOLO / CO-OP / BACK, NEW ARENA /
  CONTINUE, DEFEATED, CLEARED), which were 8 units before, with their text broken into short lines. They
  use `row16` and `lines16`; the old `row` is still there for the co-op screens that share it.

**Checked.** 640x480 pictures of NEW ARENA and the run hub; `ctest` 41/41.

**To go back.** The big three-pane text: `git checkout b2f24b9 -- src/platform/sdl3/rogue.c
src/platform/sdl3/rogue_prep.inc src/platform/sdl3/rogue_coop.inc`. The one-panel screens to their old
small text as well: `git checkout 8231ba3 -- src/platform/sdl3/rogue.c`. Saves, run files and netplay
messages are not involved either way.

## 2026-12-02: Arena fights together: the partner climbs only on their own challenge

**Why.** Owner, 2026-12-02: after an Arena 2v2 the partner's own ladder jumped to the picker's rank (the log
said "player 2's ladder 50 -> 15"). The partner should only get credits if they aren't eligible for that
fight; if both players are challenging the next opponent on their own ladders, both move up.

**Now** (`arena.c` `result_vs_foe`, used by split screen `arena_result_other` and online `arena_result_remote`).
- The opponent is looked up on the partner's own ladder and judged by the Arena screen's own rule (`why_at`,
  with the partner's ladder and AC): the next rank up on a ranked ladder, anyone in the MoA sub arena, the Ex
  Arenas' leg types. If they could have challenged it themselves, the fight is booked as their own challenge
  (rank, first-win prize money and part). Before, any opponent ranked above them moved them up.
- Any other fight: a win pays them the opponent's prize money only (no rank, no prize part), and only when the
  fight paid the picker too (not the picker's rematch), so it can't be repeated for credits. Wins and losses
  still count on their record. Online the picker sends that with the fight (`hub_coop_setup.paid`,
  `arena_fight_paid`).
- Note: the MoA sub arena is open challenges (anyone, any order), so a partner who is in it can still jump
  several places there, as they could alone.

**Seen** (headless, two hubs): sub arena fight, partner 50 -> 15 ("their own challenge too"); Ex Arena
Humanoid, player 1 one rank ahead: "player 2's ladder stays at 10 (credits only: not their own challenge)".
Not run over a link (same function).

**Revert.** Revert this commit (arena.c, arena.h, three lines in main.c).

## 2026-12-02: Rogue Arena: each save has its own solo run

**Why.** Owner, 2026-12-02: the co-op run can be one for the PC; solo runs should be separate. Before, one
solo run was shared by every save on the PC (so by both players in split screen).

**Now** (`rogue.c`: `rogue_set_save`, `solo_path`, `g_save_key`; main.c calls `rogue_set_save` with the save's
path before each `rogue_open`).
- The solo run's two files carry the save file's name: `rogue-run-<save>.toml` and `rogue-garage-<save>.toml`
  (for `save-01.acrsave`: `rogue-run-save-01.toml`), in the same folder as before (or `ACR_ROGUE_DIR`).
- The run from before (`rogue-run.toml` / `rogue-garage.toml`) is renamed to the first save that opens the
  Rogue Arena, so nobody loses a run in progress.
- A save written under a new file name starts with no solo run (the run stays with the old file's name).
- Unchanged: the co-op run (`rogue-coop-*.toml`) and the ghosts are the PC's.

**Seen** (headless): a new run writes the two named files; the old pair is taken over ("the PC's solo run is
now this save's") and CONTINUE shows.

**Revert.** Revert this commit; then rename the two files back to `rogue-run.toml` / `rogue-garage.toml` to
keep a run.

## 2026-12-02: Rogue Arena co-op over a hub link (multiplayer step 6, part 2); main merged in

**Why.** The last piece of the multiplayer rework: Rogue Arena co-op from the hubs between two PCs. The
branch also takes in main's Rogue Arena rework (#234, #236) and hit effects fix (#239), which it had missed.

**Now.**
- Linked from NETWORK, ROGUE ARENA's row reads CO-OP (WITH YOUR PARTNER) as in split screen (main.c
  MODE_ROGUE: `rogue_set_partner(hub_linked && net && !rogue_coop_online())`); the partner's READY is on the
  listing pinned at the top of ARENA (`hub_ready_req`, no longer two hubs only).
- On the LAUNCH both PCs start the run's online session (`rogue_coop_hub_begin` in rogue_coop_net.inc): the
  picker keeps the run and is its player 1 **whichever side of the link they are**; the partner is the
  "guest". main.c: `hub_rogue_net`; `hub_link_side` puts `net_info.local` back to the link's side after
  (a fight sets it to the run's player). The hub's own message loop stays out while the session is on.
- Leaving (LEAVE on the run's hub or menu, B on the waiting screen, giving up a fight): the leaver sends `'Z'`
  and the partner leaves too; both go back to their hubs with the link open (`RC_NET_CLOSE` with
  `hub_rogue_net`; `rogue_net_over` when it ended inside a fight). One line says why (`rogue_coop_net_why`).
  A partner who is really gone: PARTNER DISCONNECTED as elsewhere. The menu row reads LEAVE THE RUN (BACK TO
  THE HUBS).
- Hosting with ROGUE ARENA CO-OP picked on the command line (`--rogue-coop`) is unchanged (the link closes
  when that session ends).
- Test aids: `ACR_NET_GIVE_UP="5000@2"` (the run's player 2 gives up 5 s into an online co-op fight);
  `ACR_PAIR_RES` (pair.sh window size), `ACR_SHOT_KILL` (shot.sh's time limit); the log line "fight over ...
  N checks matched" at the end of each online co-op fight.

**Seen** (headless, two copies over 127.0.0.1, new green screens): offer, READY, NEW ARENA, pick 1 of 3 on
both, READY on both, VS, 2v2 fight, YOU WIN on both, with the host and with the joiner as the picker (joiner:
16 s fight, 9 of 9 checks matched on both PCs); the picker leaving from the run's hub (both to their hubs,
MULTIPLAYER still shows VERSUS / DISCONNECT); the partner giving up a fight, then a versus on the same link
(in step, players 1 and 2 as the link has them). Not tried: two real PCs, a slow or lossy connection.

**Revert.** Revert commit "Rogue Arena co-op over a hub link" (main.c, rogue.h, rogue_coop.inc,
rogue_coop_net.inc, tools/headless): CO-OP over a link is then the one-PC co-op menu with PLAY ONLINE, as
before. The merge of main is its own commit; don't revert it (it would drop the Rogue Arena rework).

## 2026-12-02: Rogue Arena co-op from the two hubs (multiplayer step 6, part 1: split screen)

**Why.** Step 6 of the multiplayer rework: Rogue Arena co-op is started from the hub like the other fights
(offer, the partner's READY on a pinned listing), not from a mode picked beforehand.

**Now (two hubs on one PC; the network link is part 2, not done).**
- ROGUE ARENA's SOLO / CO-OP screen: with a partner in the session the row reads CO-OP (WITH YOUR PARTNER).
  A offers it (`RC_COOP_OFFER` -> main.c sends an `ACR_INVITE_ROGUE` offer, label ROGUE ARENA CO-OP) and shows
  the WAITING FOR PARTNER box; B withdraws it (`RC_COOP_CANCEL`). rogue.c: `rogue_set_partner`,
  `rogue_partner_wait`, `g_partner`, `g_partner_wait`.
- The partner sees the notice and the listing pinned at the top of ARENA (`> PARTNER: ROGUE ARENA CO-OP
  [READY]`; MULTIPLAYER's pinned row opens ARENA). READY needs nothing from their save (`hub_ready_req`).
- On the launch the picker's frame opens the existing one-PC co-op screens (`rogue_open_coop`) and keeps the
  whole window and both players' controls until the run is left (`hub2_rogue` = the picker's side + 1; frames
  stop taking turns as they do for a fight together). The picker is player 1 of the run: `g_split_flip` when
  player 2 picked, so their controls fly fighter 0. Fights are the existing split screen 2v2 / duel.
- Leaving: QUIT on the run's hub, BACK on the co-op menu (`g_partner_run`: BACK leaves instead of returning to
  SOLO / CO-OP, and PLAY ONLINE is not listed), or the picker leaving a fight: one empty frame
  (`MODE_TWO_GAP`), then each player back on the hub screen they were on.
- Unchanged: with no partner, CO-OP (2 PLAYERS) opens the one-PC co-op as before. Over a network link CO-OP is
  also as before (the hub offer is two hubs only for now).
- Known: the run files are the PC's (`rogue-coop-*.toml` in the settings folder, not beside a save), so on one
  PC both players share one co-op run whoever picks; the picker flies its player 1.

**Seen on screen** (headless, on an import with Arena data, see claude/headless-testing.md): the row, the
offer and waiting box, notice and pinned listing, READY, the co-op menu, NEW ARENA, the run's hub, VS, the 2v2
fight on the split screen, YOU WIN and PLAYER 1 PRIZE, BACK to both hubs, player 2 as the picker, the picker
leaving a fight. Also seen for the first time: an Arena 2v2 from the two hubs (partner step, pinned listing,
fight, both results). 41 tests pass. Not tried: real controllers.

**Revert.** Revert this commit: CO-OP (2 PLAYERS) always opens the one-PC co-op, and a Rogue offer is never sent.

## 2026-12-02: Old split hub removed; two hubs are the only split screen (multiplayer step 5, last part)

**Why.** The two hubs replaced the old split hub (one shared VERSUS / CO-OP box with READY), but its code still
built the versus fight and held the SCREENS / SOUND picks. Owner (2026-12-02): remove it, no hidden fallback.

**Now.**
- `src/platform/sdl3/split_menu.{h,c}` deleted; `MODE_SPLIT`, `smenu`, the `SM_...` commands and
  `ACR_OLD_SPLIT=1` are gone. MULTIPLAYER > SPLIT SCREEN always opens the two hubs.
- SCREENS / SOUND picks: `split_out g_split_out` in main.c (monitor and sound output lists, `screen_pick`,
  `sound_pick`; `SPLIT_SOUND_...`). Same behaviour: reset to one screen / split sound when a session starts.
- Versus fight: built in main.c where the old hub's frame was, from the launch's own stage and rules
  (`hub2_go_stage`, `hub2_go_rules`). `MODE_TWO_GAP` (the old mode's number, 16) is the single frame between the
  hubs and a fight together: presses are dropped and nothing is shown (it used to be one frame of the old menu).
  After a versus, or when the picker leaves a co-op fight, that frame leads back to each player's hub.
- Went with the old hub (nothing else used them): its per-player garage (`g_split_garage`, `g_p2_editing`), its
  save pick (`g_saves_from_split`, the save list's `SL_MODE_P2` "PLAYER 2'S SAVE" page; each hub's DATA > SAVE /
  LOAD does this now), "versus alone against the computer", and "player 1 exits, the game goes on as player 2's".
- Fix while here: a held direction on a controller repeated from one shared slot for both players' frames
  (`pad_direction` slot 0), so one player holding a direction could disturb the other's repeat. Each player has
  their own slot now (`g_pad_slot`). Not tried with real controllers.

**Seen on screen** (headless, before and after): versus offer / waiting box / READY / fight / back in both hubs
(also with player 2's own window), player 2 leaving a versus, player 2-led mission co-op with both results, the
picker leaving a co-op fight (partner plays on, then both hubs), DISCONNECT after a versus. 41 tests pass.

**Revert.** Revert this commit: split_menu.{h,c} and the old hub come back behind `ACR_OLD_SPLIT=1`, the versus
fight is built by its code again, and the shared repeat slot returns.

## 2026-12-02: Two hubs: SCREENS and SOUND under MULTIPLAYER, a screen each, no pane shimmer (step 5, part 4)

**Why.** The old split hub's SCREEN / SOUND rows could no longer be reached from the two hubs. Owner
(2026-12-02): put them under MULTIPLAYER.

**Now.**
- MULTIPLAYER during split screen: SPLIT SCREEN, VERSUS, **SCREENS**, **SOUND**, DISCONNECT (garage.c
  `k_col_split`, `garage_set_split_outputs`; main.c `split_output_rows`). A steps through the choices
  (`GC_SPLIT_SCREEN_NEXT` / `GC_SPLIT_SOUND_NEXT`): SCREENS: ONE / TWO (player 2 on another monitor, named in
  the details box; "NO OTHER SCREEN FOUND." with one), SOUND: SPLIT / SHARED / P2 OWN (an output, named). Either
  player can change them; they are still kept in the old split hub's `smenu` (the fights read them there).
- SCREENS: TWO: player 2's window (`p2_window`) stays open for the whole session. Each hub fills its player's
  window; a frame draws one, the other window shows its player's kept picture. Player 2's solo fights are drawn
  in their window (`g_frame_window`: the frame's window, for ACR_SHOT and the swap); fights together use the
  existing two-monitor split. DISCONNECT closes it.
- **"Player 2's pane looks dimmer", found:** with 4x multisampling the kept pane picture
  (`acr_render_pane_save`, glCopyTexImage2D) can come out softer than the live drawing (llvmpipe: the
  scanlines averaged). The live side swaps every frame, so each pane flickered between the two looks. Now both
  panes (and both windows) are shown from their kept pictures every frame. Measured over 4 frames: identical.
- Fix: the mission partner step refused P4 Altered on the two hubs ("CAN'T BE FLOWN ONLINE YET"): that limit is
  for the network only (`!g_hubs2`).
- Start message names player 2's screen when SCREENS is TWO. `shot2_maybe` (ACR_SHOT2) shared by hubs and fights.

**Seen on screen** (headless, `ACR_SPLIT_SCREEN2=1` for the second window): the rows and their details box;
SOUND cycles; two windows each with its hub; player 2's AC TEST in their window; player 2-led mission co-op over
two windows, results in each; one-window session and co-op re-run unchanged. Not seen: a real second monitor or
sound device.

**Revert.** Revert this commit: the rows go, player 2's window only opens in fights (old split hub picks), the
panes shimmer again, and P4 Altered is refused in the two hubs again.

## 2026-12-02: Two hubs: player 2 can start co-op fights (multiplayer step 5, part 3)

**Why.** Part 2 let only player 1 start an Arena fight or mission together; the partner step refused it for
player 2.

**Now.**
- Player 2 picks an Arena fight or mission, WAIT FOR PARTNER; player 1 presses READY on the pinned listing;
  the split screen co-op starts on player 2's frame. Player 2's save leads (as the picker's does online):
  player 2's AC starts in front, player 1's behind; player 2 gets the report, player 1's result settles on
  their own save.
- `g_split_flip` (main.c): fighter 0 is player 2's AC. Player -> fighter is `player ^ flip` for pad and
  keyboard presses (`who`, `ctl[]` swapped to fighter order; the keyboard and each CONTROLS layout stay
  with their player), the panes (player 1 still on the left), each player's sound, and leaving
  (`g_split_left[]` / `g_split_quit_ap[]` are now by fighter). Off whenever player 1 leads, so nothing
  changes there.
- `hub2_together` remembers the picker's side (side + 1): before, a READY to player 2's offer would have been
  read and dropped on player 1's frame. Dropped if the picker has left ARENA / MISSIONS by then.
- "PLAYER 1 STARTS CO-OP FIGHTS FOR NOW." removed from the partner step.
- `ACR_HOLD` (testing) holds player 1's controls (fighter 1 when player 2 leads; unchanged otherwise).

**Seen on screen** (headless): player 2's mission offer -> player 1's pinned READY -> co-op fight with player 1
left, player 2 right; player 1's held boost moves the left pane's AC; auto-won: report for player 2, COMPLETED
and reward on player 1's save; player 2 leaving mid-fight leaves player 1's view full screen. Player 1 leading
re-run: unchanged. Not seen: Arena (no Arena data in the test import), real controllers.

**Revert.** Revert this commit: player 2's WAIT FOR PARTNER is refused again (part 2's behaviour).

## 2026-12-02: Two hubs: versus and co-op by invite; menu screens serve the link (step 5, part 2)

**Why.** Part 1 gave each player a hub; this lets them fight together from there, with step 4's invites.

**Now.**
- The invites run between the two hubs on one PC: `HUB_SEND` puts a message in the other player's line
  (`hub2[].in`), `HUB_RECV` reads this player's; `HUB_ON()` replaces `hub_linked && net` where a partner is
  meant. Each player keeps their own invite state (swapped with the rest in `HUB2_KEEP` / `HUB2_TAKE`).
- VERSUS from either hub: picker, waiting box, the other's pinned `> VERSUS [READY]` row; the launch starts the
  split screen versus (`hub2_go`, built by the old split hub's `SM_VERSUS_GO` on player 1's frame) on the picked
  stage with the picked time limit; afterwards both are back in their hubs.
- Player 1's Arena fight or mission: WAIT FOR PARTNER offers it; player 2 presses READY on the pinned listing
  in their own ARENA / MISSIONS; the fight is the usual split screen co-op (`hub2_together`). Each result on
  each player's own save. Player 2 starting one: the partner step refuses WAIT FOR PARTNER for now (GO SOLO
  works: their solo fight takes the window).
- `HUB_PINS()` also runs at the top of each player's frame, so their MULTIPLAYER column is right before their
  input is read.
- **Fix (also online, steps 3-4):** ARENA, MISSIONS, Rogue Arena, mail, settings and the save list drew and went
  straight to `present`, skipping the invite code, which only ran from the hub. A picker waiting in ARENA /
  MISSIONS never read the partner's READY, so Arena 2v2 / mission co-op could not start online. Those screens
  now go through it first (`MENU_PRESENT` -> `hub_link:`).
- partner_gate: `local` (title says SPLIT SCREEN for the other hub). Testing aids `ACR_HUB_LOG`,
  `ACR_FAST_CARD` (ui_style.c).

**Seen on screen** (headless): two hubs versus offer -> READY -> fight -> both hubs; player 1's mission offer ->
player 2's pinned listing -> co-op fight -> report for player 1, COMPLETED and reward on player 2's save;
player 2's solo mission. Over 127.0.0.1: versus, and mission co-op (launch on both, no desync). Not seen: Arena
(the test import has no Arena data), real controllers, two real PCs.

**Revert.** Revert this commit: the two hubs still work for browsing (part 1), MULTIPLAYER > VERSUS only says
it is coming, and the menu screens stop serving the link again (online Arena / mission co-op can't start).

## 2026-12-02: Split screen: two full hubs side by side (multiplayer step 5, part 1)

**Why.** Design (claude/multiplayer-shared-hub.md), owner 2026-12-02: fully independent hubs, each player deep
in their own screens at the same time.

**Now.**
- MULTIPLAYER > SPLIT SCREEN starts the two-hub session (main.c `g_hubs2`): player 1's hub in the left pane,
  player 2's in the right, each with their own cursor, controls and save; both can be in the garage, shop,
  Arena, missions, mail, settings or the save list at once.
- How: the main loop serves one player a frame, turn about (`HUB2_SWITCH`): screen state in `hub2[]`, saves by
  `p2_swap`, `arena_use_player` (arena.c: the view state is now `A.v`, swapped by value) and
  `missions_use_player` (missions.c: two copies of the screen state, `M` points at the one in use).
- Renderer: `acr_render_pane`, `acr_render_pane_save`, `acr_render_pane_show`, `acr_render_size` (both back
  ends; `CopyTexImage2D` added to the loaded GL calls). main.c: `window_size` answers with the pane's size
  while a pane is on (a `#define` over `SDL_GetWindowSizeInPixels` for the rest of the file).
- Input lines per player (`hub2[].q`), a per-player view of `pads[]`, `ACR_KEYS` `2...` on player 2's frame.
- SAVE / LOAD act on the save of the player whose hub it is (`g_save_slot`), and refuse the other's file.
- Rogue Arena: one player at a time. A fight from one hub takes the window; the other waits.
- No fade between menu pages while two hubs are up (it would cover both).
- MULTIPLAYER while in the session: VERSUS (not wired yet: says so) / DISCONNECT (ends the session).
- `ACR_OLD_SPLIT=1`: the old split hub (its versus / co-op still work from there).
- `tools/headless/shot.sh`, `pair.sh`: run the game with no screen and take pictures (DEVELOPING.md).

**Seen on screen** (headless, software GL): both hubs, both in ASSEMBLY at once, player 2 in MISSIONS, DISCONNECT.
Step 4's versus offer / pinned row / waiting box / notice were also run over 127.0.0.1: launch on both, no desync.

**Not yet.** Versus and co-op from the two hubs (part 2); player 2 on a second monitor; on a 4:3 240p screen each
pane is a quarter of the picture, too small to read comfortably.

**Revert.** Revert this commit: SPLIT SCREEN opens the old split hub again; arena.c / missions.c go back to one
screen state; the renderer loses the pane calls.

## 2026-12-02: Pinned READY listings, waiting box, VERSUS picker (multiplayer step 4)

**Why.** Design (claude/multiplayer-shared-hub.md): the partner's offer should sit at the top of the menu it
belongs to, with READY on it, instead of MULTIPLAYER > JOIN PARTNER; the picker gets a waiting box; VERSUS picks
its own stage and rules.

**Now.**
- ARENA (list and ladders) and MISSIONS (folders and list) show the partner's open offer pinned in the strip under
  the header: `> PARTNER: <label>  [READY]`. Up from the first row moves onto it; A = READY (`arena_set_pin`,
  `missions_set_pin`, new `AC_READY` / `MC_READY`; main.c `hub_ready_req` does the old JOIN checks, then READY).
- MULTIPLAYER while linked: JOIN PARTNER is replaced by a pinned top row (`garage_set_partner_pin`): `> VERSUS
  [READY]` readies a versus; `> PARTNER: ARENA` / `> PARTNER: MISSION` opens that menu. DISCONNECT's second-A
  arming resets when the rows move.
- A new offer or a cancel pops a small notice on any menu screen for 4 s (`partner_notice`, drawn at `present:`).
- The picker's online wait is a WAITING FOR PARTNER box (what was offered, where the partner sees it, B: CANCEL)
  — `partner_wait_draw`, used by partner_gate's online mode and the VERSUS picker.
- VERSUS while linked opens a picker (`vs_pick`): STAGE (net_menu's list, `net_menu_stage_at`), TIME LIMIT
  2:00 / 3:00 / NONE, OFFER VERSUS; offer id = stage, arg = rules; the waiting box until READY (B withdraws). The
  launched match applies the time limit (`hub_vs_round_ms`).
- Fix: a hub versus now uses each player's current AC (`'B'` sent with the offer and the ready, put into
  `net_info` at LAUNCH); it used the builds from when the link opened.

**Not yet.** Not seen on screen or tested PC-to-PC. Rogue Arena offers (step 6).

**Revert.** Revert this commit: JOIN PARTNER returns (as the second MULTIPLAYER row, joining directly), the
pins / notice / picker go, versus offers again use the NETWORK screen's stage.

## 2026-12-02: Online Arena 2v2 and mission co-op from the hub (multiplayer step 3, follow-up)

**Why.** Owner: once linked, Arena and missions can be played together online. Arena is 2v2: both players
against two copies of the picker's opponent. Missions are co-op the way split screen does them.

**Now.**
- Picking: with a partner linked, confirming an Arena fight or a sortie opens the partner step (partner_gate,
  `online` texts): WAIT FOR PARTNER or GO SOLO. Waiting sends our build (`'B'`), the whole fight (`'F'`,
  `hub_coop_setup`: the picker's `rogue_fight`, time limit, ladder foe id, mission id + variant), then the
  invite. B stops waiting (CANCEL). P4 Altered (opponent swapped mid-fight outside the match) is refused online.
- Joining: MULTIPLAYER shows **JOIN PARTNER** while the partner has an offer open (`garage_set_partner_offer`);
  it checks our AC passes the garage check and (missions) that the mission is in our import
  (`missions_launch_variant`: the picker's variant, whatever we unlocked), sends our build, then READY.
- The fight (`hub_coop_go` in main.c): fighter 0 the host's AC, 1 the guest's, in their own paint; Arena: the
  opponent twice (2, 3) with its own pilot (`ai_profile(AI_ROGUE)`) and Human PLUS; missions: the opponent (2),
  `mission.foe = 2`, player 2 starts behind player 1 (`g_coop_behind`), P4 Alternate's starts, MoA missions with
  no opponent AC as split screen. The AI pilots run inside the match (`rules.ai_mask`), on rollback, seed from
  the LAUNCH.
- Results: each PC settles once the end is confirmed, on its own save with its own AC's AP / ammo. Missions:
  `missions_fight_over` on both (each sees their own report). Arena: the picker's ladder (`arena_fight_over`);
  the partner climbs their own ladder only if that foe ranks above them (`arena_result_remote`, as split screen's
  player 2). Giving up is a loss and tells the partner; the partner leaving or disconnecting abandons the fight
  (nothing booked).
- The link is now also kept alive during a solo fight while linked.

**Revert.** Revert this commit: Arena / mission offers are only announced again; partner_gate, arena.c and
missions.c lose their online helpers.

## 2026-12-02: Leaving a hub-linked versus tells the partner (multiplayer step 3, follow-up)

**Why.** Step 3 kept the link open after a fight, so a player leaving mid-fight no longer said goodbye: the
partner sat on CONNECTION LOST.

**Now.** `main.c`: leaving a hub-linked fight sends the match's goodbye packet (`acr_rb_write_bye`, 3 times) and a
`'Q'` menu message. The partner's fight reads it (`net_sect_read` → `g_partner_quit_fight` → `net_lost = 2`),
shows "THE OTHER PLAYER LEFT. BACK TO THE HUB...", and goes back to its hub after 3 s with "PARTNER LEFT THE
FIGHT."; the link stays. Only the partner's goodbye or 20 s of silence closes the link now (a clean leave no
longer does). Late `'Q'` / `'D'` messages are dropped quietly in the hub.

**Revert.** Revert this commit: leaving a versus mid-fight leaves the partner on CONNECTION LOST until they quit.

## 2026-12-02: Each player in their own hub over the network (multiplayer step 3 of 6)

**Why.** Owner: once connected, both players browse their own full hub on their own save; fights start by invite
(docs/NETPLAY.md#partner-invites).

**Now.**
- `main.c`: a NETWORK connect (not Rogue co-op from the command line) no longer starts a match. Both PCs go to
  their own hub (`hub_linked`), the link stays open and is serviced every non-fight frame
  (`net_link_service(net, now, 0)`). Menu messages tagged `'I'` go to one `acr_invite` (`hub_inv`); others are
  logged and dropped. The partner saying goodbye, or 20 s of silence (`HUB_QUIET_MS`), closes the link:
  "PARTNER DISCONNECTED.", both solo on their own save.
- MULTIPLAYER while linked (`garage_set_linked`): SPLIT SCREEN (crossed out), VERSUS, DISCONNECT (A twice).
  VERSUS offers a versus (stage = the NETWORK screen's stage); the partner picking VERSUS accepts it; VERSUS again
  withdraws your own offer. A message line says what the partner did (pinned listing comes in step 4).
- A fight starts from the LAUNCH: `net_info.stage` / `.seed` come from the invite, then the old rollback start
  runs (`hub_launch` routes one frame through mode 3). The handshake's stage / seed are no longer used for
  fights. Leaving the match goes back to the hub with the link kept, unless the partner is gone.
- Not yet: Rogue Arena invites (step 6). Arena / mission: see the follow-up entry above.

**Revert.** Revert this commit: a connect starts a versus on the default stage again, leaving it closes the link,
and MULTIPLAYER keeps SPLIT SCREEN / NETWORK.

## 2026-12-02: One NETWORK screen with tabs (multiplayer step 2 of 6)

**Why.** Owner: LAN and online are the same thing underneath; one screen, tabs like ASSEMBLY, no game type picked
when hosting or joining (docs/NETPLAY.md#partner-invites).

**Now.**
- MULTIPLAYER column: SPLIT SCREEN / NETWORK (the LAN entry renamed; ONLINE taken out of the column).
- `net_menu.{h,c}`: tabs LOBBIES | HOST | JOIN (L1/R1, Q/E). LOBBIES merges LAN finds and online lobbies (LAN first,
  tagged; a host seen both ways shows once, `net_menu_merge`); "relay offline" note. HOST: SHOW ON LAN, PUBLIC ONLINE
  LIST, BRIEFING CODE (default all on; both lists off = private), INPUT DELAY, START HOSTING. JOIN: address picker,
  ENTER A BRIEFING CODE. Mode / AI pilot / stage rows removed.
- `net_link`: `net_setup.lan_hidden` stops the host's LAN beacon. `main.c`: the lobby is only listed with PUBLIC
  ONLINE LIST on; the link opens as versus on the default stage until the hub-over-network step replaces that.
- Command-line `--coop` / `--rogue-coop` hosting is unchanged.

**Revert.** Revert this commit; `net_menu.c` / `garage.c` go back to separate LAN / ONLINE screens with mode rows.

## 2026-12-02: Mission 1's helicopter (heli-gun-bomb) and its bombs (chat 4h job 2)

**Why.** The last piece Defend Submarine's spec needed. Read on the disc in full: its think, flying, height band,
gun and the drop of 8 bombs (`docs/missions/RUNNER.md`, "Piece 1, the helicopter").

**What changes in play.** Nothing in the missions played by default until the spec is copied (job 3). One change
does reach play now: placements' impacts are read as bytes. Only flying units have a second byte (maps 1, 3, 6, 9,
10, 13); their impact was 255 and is now the game's (map 6's type 1: 2).

**Way back.** Revert the PR. The impact reading alone: `demo_units.c`, raw word 14.

## 2026-12-02: Mission 1's runner pieces: lift start, cruiser steering, wrecks, aim markers, its picker (chat 4h)

**Why.** Defend Submarine (mission 1) was read in full (ACG1PLUS PR #60), but its spec can't be played until the
runner has its pieces. This adds all of them except the helicopter (next job). Details and disc addresses:
`docs/missions/RUNNER.md`, "Built in chat 4h".

**What changes in play.** Nothing yet in the missions played by default: mission 1's spec is still an outline, so
its hand-written rules play. New for every spec: skipped cutscenes now say their radio lines and send their map
section commands (none of the current full specs lists any), `section_command` also flips lifts, and kind rules can
use mission 1's picker. The platform now joins model-less aim markers when a spec asks for them, and reads
placement 0 on every mission map (used only for a spec with `rides_lift`).

**Also fixed.** A retry on the same mission map kept the last fight's moving parts (open doors, sailed ships, a
broken hull); every fight start now reads them afresh (`SETUP_FIGHTERS` clears `battle.gim.stage`). Mission 1 needs
this: its intro flips the lift, which would send an already raised lift back down.

**Owner decisions (2026-12-02).** Mission 1 starts on the raised lift with the hatch open (the state the disc
leaves when control starts); the lift is locked for the fight.

**Way back.** Revert the PR. The lift lock alone: drop the `locked` tests in `acr_gen1_gimmick.c`.

## 2026-12-02: Hits no longer drawn on an AC standing beside the wall that stopped the shot

**Why.** Player report: attacks looked like they went through walls when standing beside one. No damage
was taken, but the hit flash and chips showed on the AC, which was confusing.

**Cause.** The fight was right (the wall stopped the shot). The effects (`fx.c` `shot_ended`) did not know
what a shot ended on and guessed: any AC within 140 units of the shot's last stretch (looked for up to two
and a half ticks ahead) got the hit flash and chips. An AC just behind a wall was inside that guess.

**Now.**
- The fight notes what every shot ended on: `acr_gen1_shot_end` in `acr_gen1_battle.h` (kind: gone / hit /
  wall, who was hit, where it met the wall), kept in a ring of the last 64 (`b->shot_end`), read with
  `acr_gen1_battle_shot_end(b, serial)`. Written in `shots_step` only. Not in the match hash and nothing in
  the fight reads it: damage, replays and netplay rules are unchanged.
- `shot_ended` draws from that note: a hit only on the AC or unit the fight says was hit; a wall hit exactly
  on the wall (it was drawn half a step past where the shot was last seen, which could be through the wall).
  A shot with no note (shot down, burnt out, split) is never drawn as a hit on an AC.
- Mission units that are hit now get the hit flash on their body too (they got the wall flash before).
- Test: `tests/test_gen1_stage.c` (an AC 150 behind the wall: the note says wall, no damage).

**Not changed.** Splash blasts still reach through walls (as before; not part of the report).

**Revert.** Revert this PR's merge (`git revert -m 1 <merge>`).

## 2026-12-02: Rogue Arena preparation: straight into ASSEMBLY, shop by price, repository selling

**Why.** Owner: GARAGE in Rogue Arena opened a menu before ASSEMBLY; the shop should always be in price order;
selling needs its own button, with the shared inventory showing who brought each part and an extra
confirmation for selling a partner's part.

**Now.**
- PREPARATION > GARAGE opens ASSEMBLY directly (`main.c` `RC_GARAGE` calls `garage_open_assembly`); B out of
  ASSEMBLY returns to PREPARATION.
- The shop is sorted by price, cheapest first (`shop_sort` in `acr_gen1_rogue.c`); when full, the oldest
  prize (lowest batch) is dropped, not the cheapest. Test in `test_prep`.
- STORAGE is now the REPOSITORY tab ("REPO"): co-op rows say BY P1 / BY P2 and the part pane says BROUGHT BY.
  Square / X = SELL with a YES / NO (NO first); a part the partner brought asks a second time
  ("<NAME> BROUGHT IT. SELL ANYWAY?"). SELL in the A pop-up uses the same confirmations.

**Revert.** Revert this PR's merge (`git revert -m 1 <merge>`).

## 2026-12-02: Rogue Arena rework: ASSEMBLY's CRT look, PREPARATION, pick 1 of 3

**Why.** Owner: Rogue Arena's menus were cluttered and the belt pattern behind them distracting; make it look
like GARAGE > ASSEMBLY, keep three panes (your AC / menu / next opponent; 2v2: both players / the pair), and
change the flow after a win. Mockups: project doc `claude/rogue-arena-rework.md`.

**Now.**
- Look: every Rogue Arena screen sits in ASSEMBLY's green CRT window (`crt_back`, `crt_title`, `crt_front`,
  `panel`, `crt_popup`, `crt_focus` in `rogue.c`, copied from garage.c's pop-up style). The belt tiles are gone.
  New screens in `src/platform/sdl3/rogue_prep.inc`.
- Hub: left your AC (3D, turning) with its weapons, centre NEXT BATTLE / PREPARATION / LADDER / STAGE / QUIT,
  right the next opponent. Co-op: left both players, right the pair; PREPARATION P1 / P2 (online: your own).
- After a win: a "+n P" notice in the middle, then PREPARATION (L1/R1: SHOP / GARAGE / STORAGE) until READY.
  - SHOP sells only what came up as prizes: each win adds its prizes, they stay until bought (12 at most,
    oldest dropped); too dear = greyed and struck through; RE-ROLL the newest win's prizes once for 1 P.
    PASS is gone. Bought parts go to storage, never onto the AC.
  - The right pane shows the highlighted part turning (main.c `rogue_draw_part`) with three numbers against the
    fitted part; Triangle opens the full compare. The left pane shows your AC with the part fitted, the slots
    it changes in amber.
  - STORAGE = every spare part (owned, not fitted). A = EQUIP (what comes off goes back to storage) or SELL
    (half its P, at least 1). Co-op: one shared storage; either player fits or sells any part; the seller gets
    the P (rules `acr_gen1_coop_sync / _buy / _sell / _equip`).
  - GARAGE opens the run's ASSEMBLY (co-op too, on the player's side); unequipped parts land in storage.
  - Co-op on one PC: P1's preparation, then P2's; when both pressed READY the fight's VS screen comes up.
    Online: READY in preparation is the hub's READY.
- A new attempt starts with a pick of 1 of 3 ACs (`acr_gen1_rogue_start_choices / _pick_start`); co-op: the
  same three for both players.
- Co-op rejoin: three cards with the ACs drawn: KEEP (costs all your P, no parts any more), NEW AC A, NEW AC B
  (free). `acr_gen1_coop_rejoin(choice)`: 0 new A, 1 keep, 2 new B.
- Run files: a new `extra` list (start pick, shop); old runs load (nothing to pick, saved parts become storage).
  Online messages: 'J' carries 0/1/2, 'T' fits from storage, new 'X' sell and 'K' start pick; 'D' also comes
  mid-preparation.
- Tests: `test_gen1_rogue.c` `test_prep`, `test_gen1_coop.c` `test_storage` (the keep test now expects P only).

**Revert.** Revert this PR's merge (`git revert -m 1 <merge>`). The rules keep the old take / pass / swap calls,
so the old screens can come back by reverting only `src/platform/sdl3/` (`rogue.c`, `rogue_coop*.inc`,
`rogue_prep.inc`, `rogue.h`, `main.c`'s `rogue_draw_part`).

## 2026-12-02: Partner invite messages (multiplayer step 1 of 6)

**Why.** Owner: in multiplayer each player gets the full hub; either picks something and the other presses
READY on a listing to start it together (docs/NETPLAY.md#partner-invites).

**Now.** `src/net/acr_invite.{h,c}`: OFFER / CANCEL / READY / LAUNCH for arena, mission, Rogue Arena and
Versus, safe against crossing messages; `tests/test_invite.c`. Built into `acr_net`. Nothing in the game calls
it yet, so play is unchanged.

**Revert.** Revert this PR's merge (`git revert -m 1 <merge>`), or drop `src/net/acr_invite.c` from `acr_net`
and the `test_invite` lines in CMakeLists.txt.

## 2026-12-02: The interceptor fires from the core's own point; its cone follows the view tilt

**Why.** Owner: map where in the core the interceptor fires from; its cone follows where the core faces.

**Found.** `0x800829E4` -> `0x80078888(ac, out, layout byte 0, layout byte 1, 1, 0)` -> `0x8005A8D4`: byte 0 = joint
1 (the core's), byte 1 = body-model record 21 / 15 / 23 (two legs / caterpillars / four legs) = slot 1 from the
top = the core's piece 0, and the point read is **point 1 of the core's point list**. XCA-00 and XXA-S0: centre,
603 up and 250 ahead of the core joint; XCL-01: 530 up, 225 ahead. XCH-01 and XXL-D0 list only one point, so the
game reads drawing data as point 1 (about 10,000 down and 14,000 ahead: as read, their interceptor would hardly
ever see a missile; not confirmed in play). The cone (`0x80014E9C` returns pitch, then yaw): up / down against
player block +0x218 (the view tilt), sideways against AC object +0x12 (the facing).

**Now.**
- `acr-import`: the core's piece 0 gets an `#intercept x y z` line; older imports get the models again (probe
  XCA-00, mail "MISSILE INTERCEPTOR MUZZLES", bit 2048).
- `demo_model_intercept`; `main.c` `fighter_intercept` (in `SETUP_FIGHTER`) measures it on the standing model, to
  the 8-unit grid, into `acr_gen1_fighter.intercept_at` (hashed).
- `intercept_tick`: range, angles and the red line from that point; the up / down cone against `ac.pitch`.
  Without the point (XCH-01, XXL-D0, no model, tests) the old stand-in (launch height over the AC).
- `ACR_REPLAY_RULES` 28, golden hash updated. Test: the cone follows the view tilt.
- Left out: the core's lean with the view tilt and the walk's sway (the point is taken standing).
Revert: drop the `fighter_intercept` call (the stand-in returns) and the `- f->ac.pitch` in the cone.

## 2026-12-02: Missile homing and the interceptor checked line by line; the interceptor's red line

**Why.** Owner: match the missiles to the game where we can; the interceptor had no visual (in the original a small
red line shoots out at the incoming missile).

**Found and changed** (VS engine, FDAT 209):
- Homing (`0x80089424`-`0x8008951C`): the random wobble moves the aim -32..31 in pitch *and* yaw (ours: yaw only,
  exactly +-32), then turns at the flight's rate. On the tick a missile leaves its cone it still turns toward the
  target once.
- Split children (`0x800893F0` -> spawner `0x8008B070`): keep the parent's velocity (as ours did) and start with an
  ignition delay of 1 (ours 0).
- Interceptor (`0x800829E4`): range is level distance within 5,000 (+-5,000 up or down); the counter AC +0x118 is
  32-bit and only zeroed when the AC is set up (`0x80083690`), every look counts it down, and while it is odd it
  looks without the chance roll. So after its first empty look it looks every other tick. It also shoots on the tick
  it first finds a missile (ours waited a tick). `acr_gen1_fighter.intercept_burst` is now `uint32_t`.
- The red line (`0x80082C80` / `0x80082D74` -> `0x8008A7C0`): a line object, colour FA3200, for its tick only: to
  the missile on a hit (1 in 32), else 5,000 long toward it, off by up to 16 each way. `fx.c` draws it (6 wide,
  solid). The battle sets `intercept_fired` / `intercept_from` / `intercept_to` / `intercept_seq` (not hashed).
- Left out (`?`): the line starts at a joint (layout bytes +0x2A6 / +0x2A7, unmapped); here the launch height over
  the AC. The pitch check is against level (the game's against AC object +0x12, which ACs don't use for tilt as far
  as read).

`ACR_REPLAY_RULES` 27 (golden hash unchanged). `test_gen1_ai_orig`'s rank-20 PP row moved from 7 to 9 AI wins of 10;
its band is now 2-9. Revert: `git revert` this PR.

## 2026-12-02: Missile exhaust ribbons drift back

**Why.** Owner: add the trail drift left out this morning.

**Found.** The vector `0x80088E4C` negates is the one the collision sweep (`0x80088BF8`) leaves holding the
missile's step this tick. A segment's head (the missile's spot when laid) moves by -step every tick, its tail
(the last segment's head, one drift on) by that segment's drift. So the trail streams backward from the missile
as it fades, about twice as long as the path alone.

**Now.** `fx.c` `ribbon_add` / `ribbons_age` move both ends (per-frame, scaled to the 22 Hz tick). Look only, no
replay change. Revert: zero `va` / `vb` in `ribbon_add`.

## 2026-12-02: Split missiles stop diving into the floor; missile trails as the game draws them

**Why.** Owner: multi missiles' four smaller missiles keep crashing into the ground; and the smoke trails should
look more like the original's.

**Split.** At the split (VS `0x80089338`-`0x800893BC`) two of the four children get pitch -0x200. The game's
pitch counts down positive (burn-out eases the nose to +0x400), ours counts up, so that is 45 degrees *up*.
`missile_tick` subtracted it, sending half of every split 45 degrees down into the floor. Now added.
`ACR_REPLAY_RULES` 26 (golden hash unchanged: no split missile in the fixed fight); test in `test_gen1_battle`.
Revert: turn the `+ 0x200` back into `- 0x200` in `missile_tick`'s split block.

**Trail.** The white dot line was a stand-in for the game's exhaust ribbon (`0x80088E4C` -> spawner `0x8008B4BC`,
segment update `0x80089F6C`), now read: every other tick the motor burns, a segment from the last one's spot to the
missile, drawn with atlas sprite 34 (the smoke cloud, flight +4), `size` wide (flight +6: 30 for small missiles,
60 middle, 80 large; drawn 2 x size across like the billboards), added in grey 0x50 that loses 4 a tick, so it
fades where it was left over 20 ticks. WM-AT (kind 5) has none. `fx.c` `ribbon_add` / `ribbons_age` and the
draw before the shots; imports without the atlas keep the dot line. Left out (`?`): each segment's drift (a vector
the caller hands in, not traced: none here). Rockets keep their smoke puffs.
Revert: in `fx_update`'s missile branch, put back `if (missile_burning(s)) missile_trail(k, dt, 0); else memcpy(...)`.

## 2026-12-02: The vertical missile steers during its climb again

**Why.** Owner: WM-SMSS24 now hits Green Silo's ceiling, which the original's only does under a wall, and it
didn't before today. The "climbs straight up until it lights" change (PR #224, from a clip read as a straight
climb) took out the turn toward the target during the ignition delay; climbing straight for ~20 ticks while
speeding up took it into the ceiling.

**Now.** `missile_tick`'s kind-4 branch turns toward the target (with lead) at the flight's turn rate while
coasting again, as the code reads (`0x80089168` -> `0x8008951C`). It still leaves straight up (the raised tube).
The clip fits this too: the arc bends toward the camera's side, which looks straight-on from there.
`ACR_REPLAY_RULES` 25; the test now checks it turns over before lighting. Revert: delete the `if (alive)` turn in
that branch.

## 2026-12-02: Missile tubes measured on each AC's own raised launcher

**Why.** Owner: "fix the rest of the missiles". This morning's launch-tube change left out the launcher's own
pose and used the two-legged launch height on every AC.

**Found.** A selected one-slot missile launcher plays aim table 1 (right shoulder 2): its mount turns +512 about x
(45 degrees, fixed, every one of the 72 sets). The game reads the tubes off that drawn pose, so the raise is part
of every launch: WM-SMSS24's 45-degree back-leaning tube stands straight up (as the owner's side-view clip shows,
now from the data), WM-PS-2 1 / 20 / 34 degrees up, WM-P4001 19 up and 19 out each side, MVG404 9 up, WM-X201
level. Two-slot units (no aim table) and weapon arms point straight ahead. The tube points are the same in every
set's copy; only the mount moves (quads about 30 units lower than two legs, caterpillars about 60).

**Now.**
- `acr_models_moa.c`: launcher pieces (back units' piece 0, weapon arms' 0 / 4) get `#tube` lines in their obj,
  in the vertices' own space. `demo_model` loads them; `demo_model_tube` poses one as drawn.
- `main.c` `fighter_tubes` (in `SETUP_FIGHTER`): each missile weapon's tubes measured on the fighter's own
  model, standing with its aim table settled, to an 8-unit / 8-step grid (two kinds of machine agree online);
  `acr_gen1_weapon.tubes_posed` = 1.
- Parts files (`tubes v2`): one-slot back units' headings raised 45 degrees too, for when no model is loaded.
- `launch_from_tube`: a straight-up tube leaves just short of vertical toward the target; a heading pushed past
  vertical is turned round. This morning's WM-SMSS24 straight-up override is gone (the data gives it).
- `acr_import_refresh`: parts without "tubes v2" and models without `#tube` in back-left 11's piece 0 are
  imported again on the next start (mail "MISSILE LAUNCHER TUBES"). Tests updated to the raised data.
- Still left out: the live aim (the raise is fixed, so one-slot launchers have none; nothing else tilts).
Revert: drop the `fighter_tubes` call in `SETUP_FIGHTER` (the parts files' tubes then apply).

## 2026-12-02: The vertical missile climbs straight up until it lights

**Why.** Owner's side-view MoA clip of WM-SMSS24 (the camera side-on, the target off to the right): the missile
leaves straight up and climbs for its whole ignition delay (about 20 ticks), then turns onto the target. The
launch-tube change earlier today sent it along its model's tube (45 degrees up, leaning back), and the climb
turned toward the target at the flight's turn rate, as the code (`0x80089168` -> `0x8008951C`) reads.

**Now.** `acr_gen1_battle.c`: flight kind 4 leaves straight up over the facing from its tube's base
(`launch_from_tube`), and before ignition flies on without turning; homing starts once lit. The clip wins over
the static read (the delay-phase turn's target isn't understood yet). `ACR_REPLAY_RULES` 24; test added.
Revert: drop the kind-4 block in `launch_from_tube` and restore the turn in `missile_tick`'s kind-4 branch.

## 2026-12-02: Missiles leave along their launcher's own tubes

**Why.** Owner, with four Master of Arena clips (MISSILE, TRIPLE, DUAL, MULTI): the launchers perform wrong. In the
original a triple's three missiles climb out in a stacked fan, a dual's two fan out left and right in a V, and the
others rise at the angle their box points before turning onto the target. Ours left every missile pointed straight
at the target (the launch had a "until the tube vertices are read" stand-in).

**Found** (VS `0x800815A4` -> `0x80078888` -> `0x8005A8D4`): each missile starts at tube n's base and heads along
the tube. The tubes are two points each in the launcher piece's point list (the piece record's 7th word: base at
list + 8 + 32n, tip at list + 24 + 32n), on the muzzle joints from layout bytes 18-33 (two-legged left back = node
18 / slot 4 = back-left piece 0). Heading = tube + a quarter of the lock's direction to the target (lock slot
+0x18 / +0x1A) + the random spread; launcher model 6 (XCS-9900) also tilts 0xC0 up (`0x80081788`). From the disc:
WM-PS-2 46 / 65 / 79 degrees up; WM-P4001 59 up, 36 out to each side; MVG404 / 802 54 up; WX-S800/2 and the weapon
arms straight ahead; WM-SMSS24 45 up, backward; WX-S800-GF 0 / 20 / 36 up, fanned out.

**Now.**
- `acr-import` (`acr_parts_moa.c` `write_tubes`): missile parts get `tubes_left` / `tubes_right` = [count, then
  per tube right, up, ahead (world units from the feet, two-legged bind pose), pitch, yaw (4096 a turn, from the
  facing)]. One-slot units: one list per shoulder; two-slot units and weapon arms: A left, B right.
- `acr_import_refresh`: imports whose WM-PS-2 file lacks `tubes_left` get the part tables again on the next start
  (bit 1024, mail line "MISSILE LAUNCHER TUBES").
- Game: `acr_gen1_weapon` gains `tubes[2]`, `tube[2][3][5]` (`demo_data.c` loads them); `launch_from_tube` in
  `acr_gen1_battle.c` launches from them; with no tubes (older import, tests) the old stand-in runs.
- `ACR_REPLAY_RULES` 23; test `test_gen1_battle` checks a triple's three headings and a dual's V.
- Left out: the back units' own aim tilt (tubes are taken at the bind pose, turned with the facing), and the
  base height on four legs / caterpillars (the two-legged one is used).
Revert: make `launch_from_tube` return 0 (or drop its call in `missile_fire_tick`); the import lines are harmless.

## 2026-12-02: Garage turntable: cannons on four legs and caterpillars lean 45 degrees

**Why.** Owner's MoA clips: in the garage, a quad's or tank's grenade launcher leans about 45 degrees; ACR showed
the battle stowed pose (lying over the shoulder). The menu module (FDAT 206) builds the garage AC from its menu
models and places each part in `0x80081550`: when the legs are 21 or higher (four legs, caterpillars) and a back unit
is 28..51 but not 47, it turns it by x 512 (`0x80081B00` legs check, `0x80081B94` the angle). Two-legged ACs keep
their back units upright.

**Now.** `demo_model_garage_pose` (`demo_model.c`) applies that rule to the set's own copy: the back unit's pivot
(first joint of aim table 1 / 2) goes to its cannon-stance rest (table 3 / 4) - 1024 + 512, i.e. 45 degrees forward
of upright. Only the GARAGE > ASSEMBLY / PAINT turntable (`draw_garage_ac`) uses it; battle, hangar and previews
are unchanged. No re-import. Revert: `git revert` the merge, or put `demo_model_draw` back in `draw_garage_ac`.

## 2026-12-01: Back units drawn from the AC's own set (quad and tank cannons)

**Why.** Owner: on four-legged and caterpillar ACs the cannons stood straight up, folding barrels hung inside the
forearms, and shots left from the wrong place. Their MoA clips (quad and tank with WC-GN230) show the launcher
lying level over the shoulder, pointing forward, until it's selected, then tilting up. Cause: every set file holds
its own copy of each back unit, built for its skeleton, and `acr-import` exported only the first set's (a
two-legged one, cannons upright) for every AC.

**Now.**
- `acr-import` (`acr_models_moa.c`, new `export_variants`): back units also export each set's copy when it differs
  from the default, to `models/back-*/NN/set-MM/` (pieces, materials, joints; the texture stays one folder up),
  and `part.toml` maps each such set: `variant_NN = "set-MM"`. 8 kinds over the 72 sets.
- Game (`demo_model.c` `load_part`): loads the copy for the AC's set; imports without the lines load as before.
- No change to the match or the aim code: the same aim tables now pose the right meshes.
**Needs a re-import** (SETTINGS > RE-IMPORT DISC) to take effect. Revert: drop the variant lines' use in
`load_part` (or re-import with the previous `acr-import`).

## 2026-12-01: Missile locks spread over several targets; the cursor slides onto the target and vanishes; a marker per enemy

**Why.** Owner, comparing our multi missile with Master of Arena's (same FCS, clips): in the original the diamond
slides onto the enemy's middle and disappears when the lock is made; every enemy in view gets a marker with its
distance until it's locked; and missiles can spread onto several targets if the FCS allows it. Ours kept the diamond
up (wandering beside the enemy, aimed at its feet from our feet) and put every lock on the one main target.

**Now.**
- `acr_gen1_battle.c` `missile_lock_tick`: each lock keeps its own target (new fighter fields `lock_on[]`, `seek1`).
  The cursor heads for the enemy in the inner box with the fewest locks (main target first on a tie, then the
  nearest; one already locked needs only the outer box, as before), aimed at its middle from the muzzle
  (`sight_angles_to`, as the gun lock). After each lock it's back in the centre and hidden (`seek1` = 0) until it
  heads out again; with every lock taken there's no cursor. A lock drops only when its own target leaves the outer
  box or dies (SP-JAM: 5% a tick per jammer target). A lone enemy takes all the locks, as before. How the original
  orders locks across several targets isn't mapped (the VS engine only had two ACs): fewest-locks-first is ours.
- Volleys: each fires at its own lock's target (`launch_missile` takes the target; the main target if that one is
  gone). Retarget: a new main target drops only the gun lock now; missile locks stay (each is checked per tick).
- New API `acr_gen1_battle_locks_on`, `acr_gen1_battle_seek`, `acr_gen1_in_lock_box_of`; match hash takes the new
  fields.
- HUD (`main.c`): the diamond only while `acr_gen1_battle_seek` >= 0; with a missile selected, every enemy in the lock
  box (ACs and mission units) gets its own marker: green distance until locked, red LOCK with its own numbered boxes
  once locked.
- **Changes the match**: `ACR_REPLAY_RULES` 22 (also covers the energy-per-shot change), goldens updated; older
  replays are refused and both online PCs need this build.
- Tests: `test_gen1_battle` (two enemies, 4 locks: 2 each, main target first, cursor hidden after each lock and when
  full, one leaving the box drops only its locks).
- Revert: restore `missile_lock_tick` / `launch_missile` / the retarget drop from git, the HUD's old diamond
  condition (`tg_alive && acr_gen1_in_lock_box`) and the single marker; rules back to 21 with the old goldens.

## 2026-12-01: Energy cost paid shot by shot: paired weapons fire one side at low energy

**Why.** Owner, confirmed in Master of Arena (clip of AW-XC5500 plasma cannon arms): at full energy both arms fire
together (ammo -2 a trigger); with the bar in the red only one arm fires (ammo -1 a trigger), and shooting alone
never locks the bar.

**Now.** `acr_gen1_battle.c`: new `pay_shot` takes each shot's `energy_per_shot` (bar not locked, energy strictly
above the cost) inside the fire loop, per shot of a multi-shot trigger (weapon arms, fire pattern 1) and per side of
a two-sided pair (WG-XW11); the first that can't pay stops the rest. Replaces the once-a-trigger charge from the
entry below. **Changes the match.** Revert: take the cost once before the loop, as in that entry.
Tests: `test_gen1_battle` (pair and weapon arms at full and low energy).

## 2026-12-01: Play-test fixes: co-op spectator view, TIME UP with no clock, player 2 and doors, energy weapon cost

**Why.** Owner's local play-test (Windows + Android connected) found four bugs: in Rogue Arena co-op a downed
player's view of their partner showed their own AC laid over the partner; every result said TIME UP although the
Arena / Rogue Arena have no timer; in split-screen co-op player 2 couldn't open the doors in MoA's first mission;
energy weapons cost no energy and still fired in forced charging.

**Now.**
- **Spectator view** (`main.c`, per-view draw): the followed AC is drawn with its own fighter (`cam_`) instead of
  the viewer's model, and the "every other AC" loop skips `cam_` instead of `view`, so the viewer's own wreck shows
  where it fell. Presentation only. Revert: `draw_ac(view, ...)`, skip `j == view`, crouch from `battle.f[view]`.
- **TIME UP** (`main.c`, round-over HUD): shown only when a clock actually ran (`g_round_clock && round_ms <= 0`);
  online it reads the match's own `time_up` flag (`net_rb.cur.time_up`). No-limit fights start `round_ms` at 0 (the
  online co-op rules), which made it show on every result. Presentation only.
- **Doors and lifts for every player** (`acr_gen1_battle.c` `gimmicks_tick`, `acr_gen1_gimmick.c`): new
  `acr_gen1_gimmicks_tick_n` / `acr_gen1_lifts_tick_n` take several positions; a door / button / lift counts as
  approached when any is near, and stays open while any is in the way. Fighter 0 always counts; other fighters count
  when they're on fighter 0's team and standing (co-op player 2; never an enemy AC). The blade's 0x8100 to doors goes
  out from each of them, with `gim.swinging` now a bit per fighter. The one-player functions are unchanged
  wrappers. **Changes the match** (both online PCs need the same build). Revert: call the one-player functions with
  fighter 0's position as before.
- **Energy per shot** (`acr_gen1_battle.c` weapon fire, new weapon field `energy_per_shot`): the disc's weapon
  detail +0xA (already in every part file as `energy_per_shot`, no re-import), x 3 / 4 with SP-DEtq (stat-block
  +18). A trigger needs the bar not locked (forced charging) and energy strictly above the cost, then takes it once:
  the blade's mapped rule (blade.md 6); the original's own gun check isn't mapped yet, so per trigger rather than
  per pellet, and the strict "above" are taken from the blade. Solid weapons (cost 0) are untouched. WC-IR24 (4,800)
  pays both ammo and energy. `no_overdrain` opponents fire down to 1 as the blade does. **Changes the match.**
  Revert: drop the two `energy_per_shot` blocks in fire.
- Tests: `test_gen1_gimmick` (player 2 opens a door alone, it holds while either is in the way),
  `test_gen1_battle` (cost taken, no shot while locked or at/below the cost, solid guns unaffected).

## 2026-12-01: Missiles and model shots drawn as the game's models; missile exhaust flares and sounds

**Why.** Owner: continue the weapon visuals from `docs/research/gen1-explosions.md` (Master of Arena disc):
missiles as their body model with the flight table's exhaust flares, the ignition sound and the flight loop, the
in-flight models of grenades, rockets and laser cannons, and a check of the explosion sphere's size.

**Now.**
- `acr-import` writes `fx/shots.txt` (missile flight table: body model and exhaust flare; C shot table: model,
  scale, rigid). Imports without it get it on the next start (bit 512, mail "MISSILE AND SHOT MODELS").
- `fx.c`: missiles draw effect model 48; C model shots and timed shells their model (49 grenade shells, 53 / 54
  rockets, 56 laser cannons, also 60 / 65) at a quarter of the model's units like the ACs (rigid C records 6, 7,
  11, 12 also x C +2 / 4,096), pointing along the model's -z; solid faces lit by a fixed light, the rest added.
  The old plume / blob stand-ins only draw when a model is missing. Each tick a missile's motor burns: the flight
  table's flare (white 35 x 40 small, orange 36 x 100-200 large, blue 37 for kind 12), 2 x size across (the
  billboard draw `0x80064C68`); none for WM-AT. The white dot line now only while the motor burns.
- `sfx.c`: missiles sound (sound 2, #18, at 110) when the motor lights, not at launch (the vertical missile at
  both; a split's four children silent; units' missiles unchanged), and hold the flight loop (sound 12, #19) at 60,
  heard to 4,000, with a Doppler pitch, while the motor burns.
- Explosion sphere size checked: scale / 4 world units is right (the draw goes through the quarter view matrix
  `0x801A9AF0`); unchanged.
- Presentation only: the fight, replays and online play are unchanged.

**Way back.** Revert the commit; `fx/shots.txt` is then ignored.

## 2026-12-01: The aiming guide (manual-aim reticle) for rockets and the other sight bit 1 weapons

**Why.** Owner: rockets' manual aiming reticle, researched in ACG1PLUS (`docs/research/mapping/manual-reticle.md`,
PR #57), then added here. Until now a rocket showed no sight at all.

**Now.**
- `acr_gen1_aim_guide` (battle): for a weapon with sight bit 1 (rockets WR-S50 / S100 / M50 / M70 / L24, WR-RS7,
  WG-FG99 flamethrower, WRR-10 mines; with the lock box: the energy back cannons, AW-RF105 / RF120 / XC5500 / XC65,
  AW-R/4, WX-ED2, WX-C/4) three dashes 300 across, 2,048 apart, at 1,024 + 1,024 x step ahead, step 1-4 by the
  tick (they march outward). Straight down the facing at the view tilt; toward the target when a non-straight
  weapon has it in the lock box. None for missiles or a stowed cannon. Presentation only: the match is unchanged,
  so online play is not affected.
- `main.c` draws them in the game's colour 12 (80, 10, 10), additive (new `acr_hud_line_add` in both renderers),
  from the same point as the sight's frame; DISPLAY > LOCK SIGHT thickens them like the sight. Modern controls:
  with hard lock only, as the sight.
- Part files' `sight` bit 1 read into the new weapon field `guide` (no re-import needed).
- `tests/test_gen1_battle.c`: positions, the 4-step loop, the view tilt, bending toward a target, no guide for
  rockets' lock or missiles.
- Checked in the sandbox (MoA test import, WR-M50): faint red dashes ahead of the AC.

## 2026-12-01: The game's no-radar screen; two-legged cannons stowed with the FCS off until knelt

**Why.** Owner: the no-radar graphic should match the original (mapped in ACG1PLUS); a two-legged AC's cannon
should be stowed on the backpack with no FCS sight or aimer until the AC is ready to fire, stowed again when it
moves, with no lock-ons meanwhile (the blade still tracks as usual).

**Now.**
- **No radar** (`battle_hud.c`): the game's own no-radar screen (PP `0x80087534`, ACG1PLUS
  `docs/research/mapping/radar.md` §5b): a plain square frame 47 x 48 with a dot in the middle, HUD sheet (1, 73)
  palette row 501 (= our `hud-1.png`), drawn where the radar screen goes with the same tint and blend (follows HUD
  COLOR). Replaces our red X. Our own outline isn't drawn then (the picture is the frame); no blips; the boundary
  lines at 5,000 as before.
- **Cannon out of its stance** (any back weapon with the stance rule: two legs not fully knelt, four legs in the
  air; caterpillars and Human PLUS never): `acr_gen1_battle.c` drops every lock (gun and missile) each step and
  `acr_gen1_aim` returns no aim table, so the cannon keeps the animation's stowed pose (the kneel animation raises
  it). `main.c` draws no FCS sight, no lock marker and no missile cursor then. Once fully knelt everything comes
  back; moving stands the AC up and it is stowed again. Blade tracking (`f->target`) is untouched.
  - This changes the match (locks), so both players need this build online.
- Test aids: `--head N` and `--back-r N` (255 = none) for AC TEST (e.g. `--back-r 255` = the starting AC with no
  radar). `tests/test_gen1_battle.c`: standing with a cannon has no lock and no aim table; still none while going down.
- Checked in the sandbox (MoA import): no-radar screen; a standing biped with WC-ST120 shows the cannon upright on
  the back and no sight.

**Not in this change: four legs / caterpillars' cannon pose and muzzle side.** See the project doc
`claude/cannon-pose-quads-tanks.md` (findings so far; needs mapping in ACG1PLUS first).

**Way back.** Revert this merge.

## 2026-12-01: HUD COLOR, LOCK SIGHT and AUTO SAVE options (community requests)

**Why.** Owner, passing on players' requests after v0.3.x: a choice of HUD colours (replacing the green, red
staying red), a thicker FCS lock sight option that doesn't make the lock area bigger, and a way to turn auto
save off (on stays the standard).

**Now.**
- **SYSTEM > DISPLAY > HUD COLOR**: GREEN (standard, as before), CYAN, BLUE, PURPLE, PINK, WHITE. Every green of
  the fight HUD takes the colour, each shade keeping its own brightness: AP digits, ENERGY and its bar's green
  part, compass, radar frame and back, the other weapons' list, REC, HIT, the unlocked lock sight and gun /
  missile markers, READY / GO, a teammate's name. Never changed: anything red (locks, low AP, empty weapons, the
  energy red zone, the radar's limit line), the yellow selected weapon and hints, the orange warning boxes, the
  radar's height-coloured blips and teammates' light blue. No yellow, orange or red choices for that reason. Blue,
  purple and pink are made paler and brighter so small text stays readable at 240p. Pink leans magenta to stay
  clear of the red low-AP digits. Local only: never sent to the other player.
- **SYSTEM > DISPLAY > LOCK SIGHT**: SMALL (standard: the game's hairline), MEDIUM, LARGE. The sight's outline
  is drawn where it always was; MEDIUM and LARGE fill a band 1 / 2 PS1 pixels wide **inside** it (at least 2 / 4
  real pixels on any screen, so 2 / 4 lines on a 240p CRT), so the lock area on screen is exactly the same size.
  Drawing only: the lock test (`acr_gen1_in_lock_box`) is untouched. Modern controls' smaller sight follows too.
- DISPLAY shows a sample under the page: the sight unlocked (HUD colour) and locked (red), at the chosen size.
- **DATA > AUTO SAVE: ON / OFF** in the hangar menu (and SYSTEM's page list). A flips it. **On** (standard):
  saves itself as before. **Off**: the garage, shop, emblem, paint, mission and arena results no longer write
  the save; the hangar menu shows NOT SAVED (top right) until DATA > SAVE, NEW GAME, or turning AUTO SAVE back on
  (which saves at once). Quitting or DATA > LOAD goes back to the last save, arena ranks included: with it off,
  the game's start reads the ranks from the save rather than `arena.toml` (which the arena still keeps up to
  date while playing).
  - Not covered: player 2's split-screen save (no SAVE screen of its own, so it always saves itself); the
    Rogue Arena run (own file, saved per fight), Community Arena record, mail, settings and controls.
  - Split screen, "player 1 left": player 1's unsaved changes are dropped (their save waits as it was last saved).
- Kept in `settings.toml`: `hud_color` (0-5), `lock_sight` (0-2), `auto_save` (0/1). Older files have none:
  standard values.
- Code: `src/platform/sdl3/hud_look.c/.h` (colours, sight band; no SDL), `battle_hud_sight` (`battle_hud.c`),
  `settings.c` (rows, sample), `garage.c` (`M_AUTOSAVE`, `menu_name`, NOT SAVED), `main.c` (`hangar_autosave`,
  `hangar_touched`, `arena_from_save`, `GC_AUTOSAVE`). Test: `tests/test_hud_look.c` (standard green unchanged,
  other colours not green / not red / readable, band always inside the outline at the right width).
- Checked in the sandbox (software GL, MoA import, 640x480): DISPLAY page and sample; AC TEST fights in all six
  colours with LARGE (outer edge on the same pixel row as SMALL); auto save off: emblem change leaves the save
  file unchanged and shows NOT SAVED, turning it back on writes it.

**Way back.** Revert this merge. Settings files keep the three lines; older builds ignore them.

## 2026-12-01: Explosion spheres; large, vertical and WM-AT missiles blast

**Why.** Owner: weapons that explode didn't seem to explode, notably the grenade launchers, WM-AT and the vertical
missiles. The disc ends them in a 3D explosion model (a growing fire sphere); ACR drew a small sprite fireball for
the grenades and only the hit flash for the missiles, and those missiles had no blast at all.

**Now.**
- **Looks.** acr-import writes the VS engine's effect models (FDAT 205, bank slots 48-65) as `fx/model-NN.txt`;
  slot 50 is the explosion sphere. Every blast in the fight is drawn as that sphere, additive with the fire
  picture, at a random turn, growing and fading by its explosion record (MoA table `0x8009332C`, update
  `0x8008A33C`): #0 15 ticks (WG-PB26, AW-DC/2, WC-GN230, WC-IR24; the timed shells three of them, 3 ticks apart),
  #5 10 ticks (medium model shots, missiles), #18 20 ticks (WM-AT). Drawn at the splash's radius (scale / 4); the
  game's draw may make it bigger (`docs/research/gen1-explosions.md`). The sprite fireballs stay for imports without
  the models; flash words are unchanged.
- **Fight.** Missiles of flight kinds 2-7 (WM-L201, WM-X201 / XCS-9900 before they split, WM-SMSS24, WM-AT) end in a
  blast where they hit (MoA `0x800896A0` -> `0x8008C50C`): record 5, WM-AT record 18 (out to about 3,700), with
  attack / 8 and impact / 4; the shooter can be caught, as with the other blasts. Small missiles and a split
  missile's four children don't.
- Older imports get the models on the next start (mailed as "EXPLOSION MODELS"); no re-import needed.
- **Weapon arms.** AW-DC/2 (arm grenade, record 0) and AW-XC5500 (record 5) get the spheres like the other model
  shots. **AW-XC65** (the plasma arm) now bursts into a medium sphere (record 11, sized as #5) with attack / 8 when
  its shot ends on a wall or the floor; a hit on an AC stays its plain hit (MoA energy shot update `0x8008D68C`:
  only the smoke-cloud shot, sprite 34, does this). AW-RF105, AW-RF120 and AW-R/4 have no explosion model on the
  disc (their hit is the fireball flash), unchanged.
- **Timed shells in flight** (WC-GN230, WC-IR24): the white lens flare (sprite 35, size 500) sits on the shell
  every tick (MoA shell update `0x80089C70`), on top of the warm glow; no smoke trail (the disc makes none).
- **Timed shell sounds**: fired at 120 (was 110), and the burst is the big explosion at 127 (was 70). WC-IR24's
  burst made no sound at all (its type, LASER CANNON, wasn't on the blast list). The disc has no separate flight
  sound: what plays through the flight is the 1.2 s cannon-shot sample (#12) from firing.
- Testing aid: `ACR_HOLD` fire value 2 presses and lets go every 0.4 s (missiles, semi-auto cannons).

**Replays / online.** `ACR_REPLAY_RULES` 20 -> 21; both players need this build.

**Way back.** Revert this commit. Fight only: `spawn_blast`'s missile branch (`acr_gen1_battle.c`) and rules 20.
Looks only: the `g_dome_tris` early return in `model_blast` and the `domes_draw()` call (`fx.c`).

**Checked.** All test suites; new test (WM-AT-style missile blasts as #18 for about attack / 8 more, a small
missile doesn't). Headless frames of WC-GN230, WM-AT and WM-SMSS24 on map 00. Not play-tested.

## 2026-12-01: Windows: no console window for curl during online play

**Why.** Owner's tester (Windows, hosting a lobby): a black `C:\Windows\SYSTEM32\curl.exe` window kept popping up
over the game. The relay's requests (`net_relay.c`: lobby list, hosting, joining, build sharing, Community Arena
uploads) start curl through SDL with their own pipes. That works, unlike the updater's old launch, but Windows
gives a console program started by a windowed one a console window unless told not to, and a hosted lobby asks
the relay every few seconds.

**Now.** On Windows the relay's curl starts with SDL's background option, which sets `CREATE_NO_WINDOW`. That
option also reports exit code 0 always; a failed request is still seen from curl's status line (000 = no answer).
`--update-selftest` now also sends two harmless relay requests (the lobby list, and a join to a lobby that can't
exist, which proves a request body arrives) and the build runs them on Windows and Linux; a relay failure there
is a warning, not a failed build.

**Way back.** Revert this merge (the windows come back; requests work either way).

## 2026-12-01: Windows updater could not start any program

**Why.** Owner: after the fallbacks (below), build 931 on Windows said "COULD NOT REACH GITHUB (NO CURL OR
POWERSHELL FOUND)". Windows always has both, so the fault was the launch itself: `SDL_CreateProcess` passes the
game's standard handles to the program by default (DuplicateHandle of GetStdHandle()), a windowed game started
from Explorer or Steam has none, and the call fails before anything starts. This was the cause of the first
report too. (The relay's curl sets its own pipes, so lobbies and build sharing were never affected.)

**Now.** `update.c`: on Windows the updater's helpers (curl, PowerShell, tar, rmdir, the swap script) start through
`CreateProcessW` with `CREATE_NO_WINDOW`: no handles needed, no console window over the game, real exit codes.
The swap script runs hidden, so it waits with `ping` instead of `timeout` (which needs a console) and gives xcopy
`<nul` (it needs a standard input). New
`armored-corer --update-selftest [report.txt]` does the check, download and unpack without a window; the build
runs it on Windows and Linux after the tests (three tries), so a broken updater fails the build.

**Also fixed: Linux crash on the update check (builds 927-934, v0.3.1's Linux build included).** The 2026-12-01
change below gave `SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER` the environment's list of strings where SDL wants
the `SDL_Environment` itself, so opening SYSTEM > SETTINGS > UPDATES on Linux / Steam Deck crashed the game. The
self-test found it on its first run. Those builds can't update themselves: download the new build by hand once.

**Way back.** Revert this merge (the updater on Windows then fails as before, and Linux crashes on the check). To drop only the build's check,
remove the "Updater self-test" step from `.github/workflows/build.yml`.

## 2026-12-01: START rematches after a VS / split-screen round

**Why.** Owner (split screen): after TIME UP the screen said "START TO RESET", but Start did nothing and both
players were stuck. Offline, Start only paused during a fight; the reset on Start was in the `--test` build only.

**Now.** `main.c`: offline, outside the Arena / Rogue Arena / missions (`g_rogue_fight` 0), once the round is over,
Start (without Back held) or Enter restarts the fight on the same stage (`SETUP_FIGHTERS`), and a fight song plays
again (`g_fight_song_again`). Still ignored for the result screen's first 2 seconds. Esc / Back + Start still leave.

**Way back.** Revert this merge.

## 2026-12-01: PC updater: fallbacks and real error messages

**Why.** Owner: SYSTEM > SETTINGS update check on a PC build (0.1-TEST.866) showed "COULD NOT REACH GITHUB (IS
CURL INSTALLED?)" while the desktop-latest release and its version.txt were there. Any curl failure gave that one
message, and only curl was tried.

**Now.** `update.c`: helper programs (download tools, tar, rm) start on Linux without `LD_PRELOAD` /
`LD_LIBRARY_PATH`, which Steam sets to its own libraries and which can break the system's curl. Downloads try curl,
then wget, then python3 (Linux), or curl, System32's curl.exe, then PowerShell (Windows). The message now says why
(e.g. "NO INTERNET / DNS, CURL 6", "SSL / CERTIFICATE, CURL 60", "NO CURL, WGET OR PYTHON3 FOUND"), and each failed
tool is logged. Android's updater is untouched.

**Way back.** Revert this merge (curl only, the old message).

## 2026-12-01: SP-MODERN shelved

**Why.** Owner: take the modern controls option part out for now, until it is developed further.

**Now.** `ACR_GEN1_MODERN_ENABLED` (`src/gen1/acr_gen1_compile.h`) is 0. `acr_gen1_catalog_add_own_parts` adds
nothing, so SP-MODERN isn't in the shop or garage; a new game doesn't own it; on start a save that owns or fits it
loses it (`main.c`, after `hangar_open`); saved builds carrying it load without it (option not in the catalogue);
`modern_of` is always 0, so no pilot flies modern, an online peer on an older build included; Human PLUS always
gets its full level. Dual Analog (P1 / P2 STICKS) is untouched. All the modern code and its sim/battle tests stay.

**Way back.** Set `ACR_GEN1_MODERN_ENABLED` to 1 (or revert this merge). Saves that lost it get it back on the next
start, unfitted.

## 2026-12-01: Each blade's own skin in the garage and shop

**Why.** Owner: after the white-blade fix every blade still showed the same teal pattern; the original shop gives
each its own (beige/red, grey-blue, camo, gold with blue lenses, teal).

**Now.** A blade's WEL_T entry holds two TIMs: a small one first (CLUT row 491, not the garage model's) and the
garage model's own skin second (CLUT row 481, the row every blade model draws with). acr-import read only the first
TIM of an entry, found no row-481 match, and fell back to blade 5's (WEL_T 4). `menu_load_texs`
(`acr_models_moa.c`) now reads every TIM in the part's own entries (`tim_size`); other parts' imports are byte for
byte the same. Menu part.toml files gain `textures = 2`; `acr_import_refresh_notify` re-exports the part models
on the next start for imports whose blade 00 lacks it (bit 128, mailed as "BLADE PART SKINS").

**Way back.** Revert this commit (all blades share blade 5's skin again; a refreshed import keeps the new skins
until the disc is imported again).

## 2026-12-01: Blade and back-unit textures in the garage and shop

**Why.** Owner: blade parts showed plain white in ASSEMBLY and the shop.

**Now.** The garage/shop part loader (`demo_object_load`, `demo_model.c`) loads each material's own `map_Kd`
texture instead of only `texture.png`, and `demo_object_draw` draws one batch per texture. Four of Master of Arena's
five blades use the blade archive's shared texture (acr-import writes it as `texture-1.png`, with no `texture.png`),
so they had drawn with the materials' plain white; back units also carry a second texture for the right shoulder's
half, which had been drawn with the left half's texture. `demo_object` gains `tex[]`; `texture` stays as
`texture.png`'s, the one CHANGE COLOR repaints (`demo_object_paint` updates both). No re-import needed.

**Way back.** Revert this commit (blades white again, back units' right half mis-textured).

## 2026-12-01: Community Arena profile pictures in each part's own colours

**Why.** Owner: a community build's profile showed the core's colours on the whole AC.

**Now.** The profile picture draws a community build with its whole CHANGE COLOR paint (head, core, arms and legs
each their own), as the fight already did. `arena_set_paint_drawer` (`arena.h`/`arena.c`), `arena_draw_profile_paint`
and the portrait cache's `painted` / `paint` (`main.c`).

**Way back.** Revert this commit (profiles go back to the core's 4 colours).

## 2026-12-01: Community Arena refreshes itself daily

**Why.** Owner: new uploads should reach the game without re-running builds by hand.

**Now.** `.github/workflows/community-refresh.yml` runs once a day (and by hand): when the relay's list differs from
the one the latest update shipped (`community-arena.txt` on the desktop-latest release, uploaded by the Build), it
starts a Build on main (main is protected: nothing is committed). `build.yml`'s desktop-latest and android-latest
publishing now also runs for a by-hand (workflow_dispatch) build of main, so that build ships as an update.
Details: docs/BUILDS.md.

**Way back.** Delete `community-refresh.yml` (or disable it in the Actions tab); put `github.event_name == 'push'`
back as the only condition on the two publish steps in `build.yml`.

## 2026-12-01: Community Arena builds flown by the hard AI

**Why.** Owner: use the older hard AI for community builds.

**Now.** Every Community Arena entry flies with the utility brain ("ACR UTILITY (HARD)", the one Nine-Ball and the
Rogue Arena bonus fights are meant for), whatever SETTINGS > AI picks for disc opponents. Balanced sliders, normal
skill, no Human PLUS. `acr_gen1_community_foe` (`ai.brain`); test in `test_gen1_community.c`; profile text says so.

**Way back.** Revert this commit (back to the SETTINGS > AI choice, the original AI by default).

## 2026-12-01: Community Arena open

**Why.** Owner: players' uploaded builds become a Community Arena: sub-arena style (unranked, any order), refreshed
with every update, the newest 100 uploads, a newer upload of the same build from the same player replacing the old.

**Now.**
- ARENA list and the hub's ARENA tab: **COMMUNITY ARENA**. The uploaded builds, flown by the arena's normal AI, with
  their own names, parts, options and paint; no prizes; your wins kept in `community.toml`. Details: docs/BUILDS.md.
- The list is fetched once per CI run (job `community`, `tools/community/fetch.sh`, secret `ACR_RELAY_ADMIN_KEY`)
  and built into every build (`data/community/arena.txt`, `cmake/acr_embed_text.cmake`).
- `src/gen1/acr_gen1_community.{h,c}` + tests; `arena.c` (the list as arena row 3, Ex Arenas now row 4),
  `arena.h` (`ARENA_ROW_COMMUNITY`, `ARENA_ROW_EX`, `arena_fight_paint`), `garage.c` (hub entry), `main.c`
  (the build's paint on the opponent). `relay/dev_server.mjs` takes `ADMIN_KEY` from the environment.

**Way back.** Revert this commit. `community.toml` is left behind, unused. To ship an empty Community Arena
without reverting, delete the repository secret: the repo's empty list ships.

## 2026-12-01: Paint: RANDOM and FROM EMBLEM

**Why.** Owner: a random button for colours, for the whole AC or on the colour sliders; and the old Raven card
builder's option to take the colours from the current emblem.

**Now.**
- GARAGE > PAINT > EDIT COLOR's part list has two new rows above DEFAULT, both applied at once:
  - **RANDOM**: a new scheme for the whole AC (press again for another). A base, an optional in a matching hue,
    a strong detail accent and a dark joint, so the result looks painted rather than noisy.
  - **FROM EMBLEM**: the worn emblem's 4 most used colours, most used first, as BASE, OPTIONAL, DETAIL, JOINT on
    every part (see-through pixels skipped, near shades merged; fewer than 4 colours fill with darker shades).
- **X / Square (F)** on a part row randomizes that part (GENERAL: the whole AC); on the sliders it randomizes the
  part being edited, and B still puts it back. Footer hints say so.
- Code: `acr_gen1_paint_random`, `acr_gen1_paint_from_image` (`acr_gen1_garage.c`), `emblem_pixels` (`emblem.c`),
  `paint_input` (`garage.c`). Tests `test_paint_random`, `test_paint_from_image`.

**Way back.** Revert this commit. Saves are unchanged (same 48 paint bytes).

## 2026-12-01: Build sharing errors show the relay's status and reason

**Why.** Owner's first real upload said only "THE SERVER REFUSED THE UPLOAD."

**Now.** UPLOAD / IMPORT errors show the HTTP status and the relay's `error=` reason, e.g. "(500: RELAY ERROR)", and log
the answer (`garage_builds.inc`, `share_poll`).

**Way back.** Revert this commit.

## 2026-12-01: Relay address back to acr-relay

**Why.** The owner renamed the Cloudflare worker to `acr-relay` (PR #190 had followed the old name, `ac-relay`).

**Now.** Built-in relay address `https://acr-relay.surreal64.workers.dev` again (`CMakeLists.txt` `ACR_RELAY_URL`, `relay/README.md`).

**Way back.** Change `ACR_RELAY_URL`, or rename the worker.

## 2026-12-01: Build sharing: UPLOAD / IMPORT by code

**Why.** Owner: share builds through the Cloudflare relay; the Community Arena needs "a newer upload replaces the
older one", so each upload carries a player id made once per save, and two uploads are the same entry when both the
player id and the build id match.

**Now.**
- BUILDS: a build's menu has **UPLOAD (SHARE CODE)** (shows the code, X copies it); the list has **+ IMPORT A BUILD
  (CODE)** (on-screen keyboard; the build joins the list with a new id, missing parts in amber).
- Save: `player = "..."` in `[builds]`, made on the first upload (`acr_gen1_builds.player`).
  `acr_gen1_build_share_write/_read`, `acr_gen1_builds_insert`; tests `test_build_share`.
- Relay (`relay/worker.js`): same player + same build id replaces the older upload and keeps its code; owner list
  `GET /v1/builds?latest=N` behind the `ADMIN_KEY` secret. Tests 37 checks. Docs: `docs/BUILDS.md`, `relay/README.md`.

**Way back.** Revert this commit. Saves keep a harmless `player` line in `[builds]` (older readers skip it).

## 2026-12-01: Open lobbies online (Cloudflare relay)

**Why.** Owner: use the Cloudflare account set up for Carnage Heart for ACR's matchmaking and build sharing;
connections stay peer to peer and a list of open lobbies should just work.

**Now.**
- NETWORK > ONLINE lists **OPEN LOBBIES**: every host waiting online. Pick one to join; no codes. HOST ONLINE lists
  you by itself, and lets a joiner in through your router straight away (the read-back, done for you). Briefings
  still work as before.
- `relay/`: the relay (`worker.js`, a Cloudflare Worker with a D1 database), its tests and a local stand-in. It only
  swaps addresses; matches never pass through it. Shared builds (upload a build, get a code) are ready on the relay
  side for the garage's build sharing later. Setup steps in `relay/README.md` (once, on the Cloudflare dashboard).
- Game: `net_relay.{h,c}` (curl on PC, `Relay.java` on Android), `net_lobby.{h,c}`, rows in the online screen, a
  LOBBY line on the host screen, `--join-lobby ID` for testing. Built-in relay address
  `https://acr-relay.surreal64.workers.dev` (`-DACR_RELAY_URL`, `ACR_RELAY` switch). Details: `docs/NETPLAY.md#open-lobbies`.

**Way back.** Build with `-DACR_RELAY_URL=` (no lobbies, briefings only), or revert this commit.
## 2026-12-01: Saved builds (ASSEMBLY > BUILDS, X / Square)

**Why.** Owner: keep several builds in the garage; X on ASSEMBLY opens a menu to pick a saved build or make a new
one; all parts open to every build and builds can share parts; selling a part a build uses is allowed and handled
on load; builds can be sorted, moved, renamed (AC and pilot, kept with the build) and put in folders. Design and the
later Community Arena plan: `docs/BUILDS.md`.

**Now.**
- `src/gen1/acr_gen1_garage.[ch]`: `acr_gen1_builds` (40 builds, 8 folders), add / overwrite / delete / move /
  sort, folders, `acr_gen1_build_load` (missing parts keep what is fitted, then the fitting fix-ups),
  `acr_gen1_build_missing`, and `[builds]` / `[build]` save sections (`acr_gen1_builds_write` / `_read`). Save
  `format` stays 3: older readers skip the new sections. Tests: `test_builds` in `tests/test_gen1_garage.c`.
- `src/platform/sdl3/garage_builds.inc` (new, included by `garage.c`): the BUILDS window, its small menus and the
  on-screen keyboard. `garage.c`: X opens it on ASSEMBLY (not in a Rogue Arena run), hints gain "X BUILDS", the 3D
  previews are hidden while it is open.
- `garage.h`: `GA_EXTRA` (pad WEST = Xbox X / PS Square, key F; script name `extra` in `ACR_KEYS`),
  `garage_data.builds`, the window's fields in `garage_ui`.
- `main.c`: `g_builds` (and player 2's `g_builds2`, swapped in `p2_swap`) read in `hangar_open` / `hangar_load`,
  written by `hangar_save` (its buffer 32 KB -> 64 KB), cleared by `hangar_fresh` (NEW GAME).

**Way back.** Revert the PR. Saves written meanwhile keep their `[builds]` / `[build]` sections, which the old reader
skips; the AC in the garage is unaffected.

## 2026-12-01: v0.3.0, README badges, daily traffic log

**Why.** Owner: publish a new release from where main is now and remove the older numbered one; see visitors,
downloads and interest.

**Now.**
- `docs/releases/v0.3.0.md`: the v0.3.0 notes (tag `v0.3.0` publishes it). v0.2.0's release and tag are deleted.
  `desktop-latest` / `android-latest` stay: the in-game updaters read them.
- README: shields.io badges for the latest release, total downloads (every release's files, the updater
  channels' included) and stars.
- `.github/workflows/traffic.yml` + `tools/traffic/traffic_log.py`: once a day, views, clones, referrers and each
  release file's downloads are merged into CSVs on the `traffic` branch. Needs a `TRAFFIC_TOKEN` repo secret
  (fine-grained token, this repo, Administration: read); without it the job fails with a warning.
- `build.yml`: `branches-ignore: [traffic]` so the daily log doesn't build, plus `tags: ["**"]` (without it, a
  branch filter alone stops tag pushes from building, and releases with them).

**Way back.** Delete `traffic.yml`, the `traffic` branch and the two `build.yml` filter lines; remove the badge
lines at the top of README.md.

## 2026-12-01: Result screen: no HUD, presses held for 2 seconds

**Why.** Owner: when a match ends (arena, mission, versus) the WIN / LOSE screen should drop the player's HUD, and the
controls should be locked for 2 seconds; boost (A) is also "go on", so a win sometimes got skipped the instant it
showed.

**Now.** (`src/platform/sdl3/main.c` only)
- Once `round_over` is set, the per-view HUD is not drawn: the weapon / sight / lock markers (`if (me->weapons &&
  !round_over)`), the ally name tags (`&& !round_over` in their loop) and `battle_hud_draw` (AP, energy, radar, time,
  REC, warnings, `if (!round_over)`). The WIN / LOSE / DRAW word in the same block still draws. (First version
  wrapped the whole block and hid WIN / LOSE too; fixed the same day, PR #184.) The AI opponent's
  name at the top is hidden too. Still shown: WIN / LOSE / DRAW, KNOCKED OUT / TIME UP / MISSION ACCOMPLISHED / FAILED,
  the online round score, split-screen notes.
- `result_since` / `result_locked` (set just before the event loop): for `RESULT_LOCK_MS` (2000) after the result
  first shows in `MODE_FIGHT`, every key, pad button, mouse and touch press is dropped. Releases still pass (so
  Back's held state stays right). The "ENTER TO GO ON" / "START TO RESET" line only appears after the lock.
- Unchanged: Rogue / Arena / mission fights still move on by themselves 4 seconds after the result; online rounds
  as before.

**Way back.** Set `RESULT_LOCK_MS` to 0 to drop the lock; remove the `!round_over` checks on the weapon block, the
name-tag loop, `battle_hud_draw` and the AI-name line to bring the HUD back.

## 2026-11-30: No versus screen, no victory screen (win quote, win sting)

**Why.** Owner: remove the win sound and the pre-match and post-match AC screens: the versus screen and the win quote
screen.

**Now.**
- `vs_screen.h` `VS_SCREEN_ON 0`: `vs_open` makes the screen due at once and `vs_draw` shows black, so the Arena and
  Rogue Arena go from the pick straight to the loading card and the fight (no ACs, count, shots or shutters).
- `rogue.c` `ROGUE_VICTORY_SCREEN 0`: a Rogue Arena win goes straight to the prize screen (or the hub); no AC, win
  quote, typing ticks or win sting. Losses are unchanged.
- Kept: READY / GO, the Arena's END / RETRY / NEXT result page (text only), Rogue Arena's run-over / cleared screens.

**Way back.** Set `VS_SCREEN_ON` and/or `ROGUE_VICTORY_SCREEN` back to 1: the code is all still there.

## 2026-11-30: Dual Analog's own button layout, R3 levels the sight, INPUT DISPLAY

**Why.** Owner: Dual Analog's default map should be L1 weapon change, L2 boost, R1 blade, R2 shoot; clicking the right
stick should reset the sight to level; and an input display in the options, a mock controller showing what's pressed.

**Now.**
- `controls.c`: two pad layouts, `g_bind[0]` CLASSIC (unchanged) and `g_bind[1]` DUAL ANALOG (L2 boost, R2 fire, L1
  switch, R1 blade; strafe / tilt unbound, `CT_NONE`). `controls_held` / `controls_pressed` take the player slot and
  use that player's scheme's layout; every caller in `main.c` passes it. The CONTROLS page has three tabs: CLASSIC,
  DUAL ANALOG, KEYS. Saved as `dual_*` keys in `controls.toml`. R3 can't be mapped on the Dual Analog tab.
- `main.c` `read_input`, Dual Analog: an R3 click holds look = 2 (level) for 400 ms; tilting again cancels it.
- CONTROLS > INPUT DISPLAY (`display_draw`): a drawn controller per connected pad (two side by side for two players):
  buttons and d-pad light red while held, stick dots move (red when clicked), L2 / R2 fill up (red past the press
  point), and a line says what the held buttons do in that player's layout. Nothing is acted on; hold Start 1 s or
  press Esc to leave.

**Way back.** Revert this merge. Classic players' mapping is untouched either way; the `dual_*` lines in
`controls.toml` are simply ignored by an older build.

## 2026-11-30: Dual Analog step 2: the setting, and the sticks scale walk, strafe, turn and look

**Why.** Owner: go on to step 2 (project doc `modern-controls.md`). See docs/DUAL-ANALOG.md.

**Now.**
- SYSTEM > SETTINGS > CONTROLS, controller tab: **P1 STICKS / P2 STICKS**, CLASSIC or DUAL ANALOG (`sticks_p1`,
  `sticks_p2` in controls.toml; default CLASSIC).
- Dual Analog: left stick walks and strafes, right stick turns and tilts the view, by how far each is pushed
  (`read_input` fills the stick bytes through `acr_stick`). D-pad and mapped buttons still work as a full push.
- Sim (`ACR_DUAL_*`): the walk animation plays slower on a part push (root motion with it, no sliding; floor 25 %);
  the turn cap follows (right x / 127)^1.5; the tilt is proportional up to 60 % of AC1's speed, then ramps to AC1's
  when held at the edge. A full push is exactly AC1. Only with stick bytes, never for modern pilots or AI.
- `ACR_REPLAY_RULES` 19 → 20: the match hash takes the two new per-AC values (`walk_acc`, `look_hold`). Fights
  without sticks play as in 19 (checked: the tripwire fight is identical with the new values left out of the hash).
- README: the setting, and the credit line (VanLaser's True Analogs patches).

**Files.**
- `src/gen1/acr_gen1_sim.{h,c}` (ACR_DUAL_* stand-ins, `walk_acc`, `look_hold`, walk / turn / look scaling),
  `src/gen1/acr_gen1_match.c` (hash), `src/net/acr_replay.h` (rules 20).
- `src/platform/sdl3/controls.{h,c}` (setting, page rows, file), `src/platform/sdl3/main.c` (`read_input`).
- `tests/test_gen1_sim.c` (full push = button; half push half the ground; floor; let go; turn cap; look ramp;
  modern ignores sticks), `tests/test_replay.c` (golden for rules 20).
- `docs/DUAL-ANALOG.md`, `README.md`.

**How to switch back.**
- **One setting:** both players to CLASSIC on the CONTROLS page: no stick bytes, play exactly as before.
- **Revert:** `git revert -m 1 <merge>` on main (rules go back to 19; replays from this build are then refused).

**To test (owner, on a real DualShock).**
1. CONTROLS: set P1 STICKS to DUAL ANALOG. In a fight: small left-stick pushes should walk slowly without the feet
   sliding; a full push should match CLASSIC's walk.
2. Right stick: small pushes turn slowly for fine aim; full push = CLASSIC's turn. Up / down tilts slowly, and held
   at the edge speeds up to the normal tilt speed. Check for drift with the sticks let go.
3. Diagonal pushes (forward + strafe) should never feel faster than CLASSIC.
4. Compare with the True Analogs patch's feel: it should be smoother from small pushes.
5. Two players split screen, P2 on DUAL ANALOG: same.
6. Online with one player on DUAL ANALOG: watch the rollback count on the netplay screen while moving the sticks.
   If it is much higher than with CLASSIC, tell me (the fix is rounding the stick values).

## 2026-11-30: Dual Analog step 1: shared stick shaping, 7-byte pads, replays store the sticks

**Why.** Owner: build step 1 of the control schemes (project doc `modern-controls.md`, "Build order"). See
docs/DUAL-ANALOG.md.

**Now.**
- New `src/core/acr_stick.{h,c}`: radial 12 % deadzone, output rising from 0 right after it, last 6 % = full tilt,
  diagonals never longer than full, 8-way direction buttons. Integers only.
- `acr_gen1_input` gains `stick_lx`, `stick_ly`, `stick_rx`, `stick_ry` (signed bytes after shaping). Nothing sets
  or reads them yet (step 2), so every fight plays out as before: `ACR_REPLAY_RULES` stays 19 and the tripwire
  fight's hash is unchanged.
- `acr_rb_pad` is 64 bits, 7 bytes on the wire (`acr_rb_pad_put` / `_get`): rollback version 3, 32 pads a packet
  (was 48) so a packet stays under 256 bytes; lockstep version 2; handshake protocol 7.
- Replays: format 2, 7-byte pad records. Format 1 replays (3-byte pads) still open and play, sticks as 0.

**Files.**
- New: `src/core/acr_stick.{h,c}`, `tests/test_stick.c`, `docs/DUAL-ANALOG.md`.
- `CMakeLists.txt` (acr_core source, `stick` test), `src/platform/xbox/Makefile` (source).
- `src/gen1/acr_gen1_sim.h` (the four stick fields).
- `src/net/acr_rollback.{h,c}`, `src/net/acr_lockstep.{h,c}`, `src/net/acr_replay.{h,c}`,
  `src/platform/sdl3/net_link.c` (VERSION 7).
- `tests/test_rollback.c` (sticks pack and survive the guess), `tests/test_replay.c` (golden stream / bytes for
  format 2 with the same fight hash; sticks recorded; format 1 still plays; size check per pad size).
- `docs/REPLAYS.md`, `docs/NETPLAY.md`, `docs/LOCKSTEP.md`, `docs/MODERN-CONTROLS.md`.

**How to switch back.**
- **Revert:** `git revert -m 1 <merge>` on main. Replays recorded with this build (format 2) are then refused by
  the older build ("made by a newer version").

**To test (owner).**
1. Any offline fight and a replay of it: nothing should feel or play differently.
2. An old replay (from before this build): it should still open and play to the same result.
3. A NETWORK match between two copies of this build: as before. A copy of this build against an older one should
   be refused at the handshake as different builds.

## 2026-11-30: Garage part previews in your colours and larger (ASSEMBLY, shop, OPTIONAL PARTS)

**Why.** Owner: the part previews in ASSEMBLY and the shop should show the player's own colours, and the parts looked
small; they should take closer to 80% of their window.

**Now.**
- `main.c` `draw_menu_part`: core, head, arms and legs previews are repainted in the AC's paint (`menu_part_paint`:
  Rogue Arena's run colours when the garage is the run's, else CHANGE COLOR's colours for that body part, the same
  rule `refresh_model` uses for the garage AC). Each cached preview remembers the paint it was drawn in and is
  repainted when that changes. Weapons, boosters, FCS, generators and options keep the disc's colours (their
  textures aren't patterned).
- `demo_model.c` `demo_object_paint`: reloads a garage model's `texture.png` through the same colour ramp as the
  AC's parts (the menu models' body-part textures are colour slot x 64 + shade, as acr-import writes them).
- Framing: `menu_part_size` sizes each preview from its real reach as it turns (`demo_object_extent`: widest
  distance from the turning axis, height with the 0.35 tilt) to 80% of the box, instead of a fixed 1,600 / 1,500
  across its bounding sphere (which left most parts at roughly 40-50% of the box). OPTIONAL PARTS uses it too.

**Way back.** Revert this commit: `draw_menu_part` / `draw_option_model` go back to the fixed sizes and import colours.
Only the fill is a number: `MENU_PART_FILL` in `main.c`.

## 2026-11-30: Online: out of step at step 60 fixed (MAP SIDE differed); maps are as on the discs on every copy

**Why.** Owner: still OUT OF STEP WITH THE OTHER PC, FIRST DIFFERENT AT STEP 60, two devices on the same build and
import, and no "what differs" line under it.

**Cause, reproduced here** (two copies, same build, same import, one with MAP SIDE on AS ON DISC and one never
touched: out of step at step 60 every time; the same two copies with the setting equal: in step).
- MAP SIDE (2026-11-29) changes the engine's x, so it changes where the ACs start and which way they face. Green
  Silo's starts are at x -5000 / +5000: with the setting different on the two PCs, each PC put player 1 where the other
  put player 2. Nothing sent or checked the setting.
- The setting was never really standard. `settings.c` has three lists of the standard values; the 2026-11-29 change
  added the new value to two of them and missed the one the game starts with (`g_settings`, two values short), so a
  copy started on OLD MIRROR. Pressing STANDARD on the DISPLAY page (or changing MAP SIDE) gave AS ON DISC. Leaving
  SETTINGS saved whichever it was (`map_side = 0` on a copy that never touched it). One device had it on, one off.
  The earlier checks here always ran two copies with one settings file, so they agreed.
- The desync report (#155) never arrived in a NETWORK match: menu messages were only sent by
  `net_link_service`, which only Rogue Arena co-op called. So the screen stayed at two lines.
- Same kind, not yet seen: AI PILOTS (brain / style) is read by the co-op AI ACs, per PC; and the co-op AI ACs'
  Human PLUS levels could be left over from a Rogue Arena co-op fight on one PC.

**Now.**
- `main.c` `fight_world(online)`, called where every fight picks its stage: offline the player's MAP SIDE and AI
  PILOTS; **online (NETWORK matches and Rogue Arena co-op online) always AS ON DISC and the original AI on both PCs**,
  whatever each has in SETTINGS. `stage_ready(id)`: a stage loaded the other way round is loaded again
  (`demo_stage.mirror`; mission units too, `demo_units.mirror`), so MAP SIDE now also applies from the next fight,
  not only the next different stage. A stage that fails to load leaves the side as it was.
- `settings.c`: one list, `SETTINGS_STANDARD`, for the start values, STANDARD and `settings_defaults`. MAP SIDE is
  saved as `maps_as_on_disc`; the old `map_side` line is no longer read (it was 0 on every copy that had opened
  SETTINGS, chosen or not). **So every copy starts on AS ON DISC once; OLD MIRROR has to be picked again** if wanted.
- NETWORK match: `net_link_service(net, now, 1)` each frame, so the report goes out. The desync screen now shows
  e.g. "AT START: P2 WEAPONS" / "DIFFERENT: P2 WEAPONS" (checked on screen); the log has "netplay: desync report".
- NETWORK match start: the co-op AI ACs' Human PLUS levels are cleared.
- Testing aid: `ACR_NET_TEST_DESYNC=1` on one copy starts player 2 7 AP short there (shows the desync screen).
- No change to the fight rules or the link: `ACR_REPLAY_RULES` and the link version stay. Both devices need this
  build (the build check already asks for that).

**Checked here** (PC build against a build with Android's floating-point habits, different ACs): host OLD MIRROR /
guest standard, guest OLD MIRROR / host standard, old `map_side` lines: all in step, 22 checks over 23 s of moving,
boosting and firing. All 37 tests pass. Not checked: two real devices.

**Way back.** Revert the PR. Settings alone: read `map_side` again in `settings_load`. Online side alone: make
`fight_world` use `g_settings.world_mirror` for `online` too (the desync comes back when the two differ).

## 2026-12-02: Out of area: 16-bit box corners, and the mission's own rule goes first (chat 4g)

**Why.** Reading Defend Submarine's module showed the area-box routine in ten mission modules (1-8, 13, 15), not
three, and that it works its corners out as 16-bit sums (docs/missions/RUNNER.md "Not done", the out of area
entry). Mission 8's and mission 1's outer boxes only come out right that way.

**Now.** Spec missions use the wrapped corners: **Cavern Invasion (mission 8, an outline) can now end "Out of
area"**; missions 2 and 15 are unchanged (their corners don't wrap). The out-of-area test runs after the
mission's own events, as the disc's pass does.

**Way back.** Revert the PR.

## 2026-12-02: Mission radio lines wait their turn and stay as long as on the PS1 (chat 4f)

**Why.** The missions engine's message boxes were read (docs/missions/RUNNER.md "Radio"): 8 boxes in a queue, a
line stays while it types, at least 31 ticks more, and while its voice plays (the voice lengths are in the boot
program). Chat 4e had read it as "no queue".

**Now.** A line said while another is up waits (up to 8), the same line or one below a showing COM end line is
dropped, and the end's COM lines clear the radio. Each line stays its own time (`missions/radio-ticks-moa.txt`,
made on the next start from the disc's boot program; the launcher's install now keeps that one file). The
start's COM line has rank 0 as on the disc. Spec missions' `radio_idle` / `radio_showing` timings follow.

**Way back.** Revert the PR. Deleting `radio-ticks-moa.txt` puts every line back to about 3 seconds (queue kept).

## 2026-12-02: Master of Arena's story: chapters, mail, Enter Factory -> Final Mission, the end (chat 4d)

**Why.** The disc's mission flow was read (menu FDAT 206, engine FDAT 207, exe): the chapter windows, the points
(4 per mission won, 2 per new arena opponent beaten), the jumps and arena-rank gates, the chained Final Mission,
the ending, the mail triggers. Details: docs/MISSIONS.md "Master of Arena's story".

**Now.** The MASTER OF ARENA folder lists only what the story offers (`ACR_MISSIONS_ALL=1` lists all for
testing). MoA's 20 mails (new import file `missions/mail-moa.toml`, made on the next start) arrive in MAIL.
Winning Enter Factory starts the Final Mission at once; no report for either. Winning it shows an ending
stand-in, then the game is finished and every mission can be replayed (owner). The arena's game end moved from
the fight to after the ending. Saves keep `moa_chapter`, `moa_points`, `moa_finished`, `moa_mail`.

**Way back.** Revert the PR, or run with `ACR_MISSIONS_ALL=1`. Saves written with it keep working without it
(the extra keys are ignored).

## 2026-12-01: Assist MTs (MoA mission 12) is played from its spec; mission enemies share targets (chat 4c)

**Why.** The allied MT's routines were read in full (ACG1PLUS `enemy-units.md` §8c-ally): the light MT's code with
team 4 and its own target picker. Mission 12's every-step routine was re-read: line 101 on the 20th step after
the release; after the last ally, line 59 twenty steps later, then line 158 and "failed" once the radio is quiet.
Also read: the engine's target picker shares targets between team-mates (§2), so a squad spreads out.

**Now.** `data/missions/moa/moa-m12.json` is `full`. Every unit picker (`unit_pick`) uses the disc's sharing; the
light MT picks a target when it thinks (every 16 steps) or when it has none, not every step. **Owner decision:**
the disc's allies pick any side's machine and MoA shots have no sides; ACR keeps sides (allies target enemies
only, shots pass their own side). Tests: m12's win, the fail's timing, line 101, the sharing. Checklist:
`docs/missions/PLAYTEST-m12.md`.

**Way back.** Revert the PR. Felt in play: walking MTs in missions 6, 12, 13, 16 (and the drones / guns of every
spec mission) spread over the player and the allies instead of all taking the nearest, and change target less often.

## 2026-11-30: Destroy Berserk MTs (MoA mission 2) is played from its spec (chat 4b)

**Why.** With pickups, the hook, respawning placements and the drone's gaps in, nothing mission 2 needs is missing.
Its every-tick routine and hook were read in full: two gate hints (lines 120, 121), the production line's line 28
forty ticks after it breaks, "Battle over" 29 ticks after the last MT (the old hand-written rule had the same 29).

**Now.** `data/missions/moa/moa-m02.json` is `full` (copied from ACG1PLUS). `acr-mspec-check` treats `fx:solid_props`
(eight things that pop when bumped) as cosmetic. Test: the whole mission on a made-up map (win, the player
destroyed, and "can't be won without breaking the line"). Checklist: `docs/missions/PLAYTEST-m02.md`.

**Way back.** `ACR_MISSION_SPECS=off` plays the old rule ("none left"), or set the spec's detail back to `outline`.

## 2026-11-30: The small drones and walls; mission 2's drone with no floor (chat 4b)

**Why.** Left open by chat 4. Read on the disc: a wall stopping a drone sends it a message; mission 0's drone
decides again at once, mission 2's heads for its target again half the time; mission 2's drone is removed (no
explosion) when the floor probe finds nothing under it.

**Now.** `kind_mt_short` in `src/gen1/acr_gen1_battle.c` (`unit_move` reports a stopped move); units have `quiet`
(removed, no explosion: `fx.c` skips the blast). **Way back.** Revert the PR.

## 2026-11-30: Mission hook, respawning enemies, watcher points; gates unlock instead of opening (chat 4b)

**Why.** Mission 2 needs them: its production line calls the mission's hook when it breaks, four of its MTs
respawn until then, and three watcher points sit on the line and the gate locks. Reading the breakables' events on
the disc showed two older mistakes that also touch mission 0 (full): breaking a gate's control device **unlocks**
the gates and shows "Gate lock unlocked." (we opened them for good, silently), and **using a door needs no
blade** (we only reached doors with a blade swing). Details: `docs/missions/RUNNER.md`.

**Now.** Importer (`tools/acr_import/acr_stages_moa.c`): `breakable` lines carry the whole event (kinds 0, 1, 9,
10 with their line and command); `acr_import.c` re-imports the stages of older imports once. `acr_gen1_gimmick.[ch]`:
`kind / count / target / line / cmd`, `broke[]` for the caller, `acr_gen1_gimmicks_blade` returns whether something
took the press. `acr_gen1_battle.c`: `gimmicks_use` on the blade press (before the swing). `acr_gen1_mspec.[ch]`:
`hook_event`, `acr_gen1_mspec_hook`, respawning placements (`ACR_GEN1_RECORD_RESPAWN`, units keep their placement's
spot), `respawn_off`, watcher points. Spec reader: `respawn_off` and `section_command` lost their values (fixed).

**Way back.** Revert the PR; an import refreshed by this build still reads in the older one (extra numbers at the
end of `breakable` lines are ignored, but its kind-9 line would be skipped).

## 2026-11-30: Hidden parts can be picked up in missions (chat 4b)

**Why.** Missions 2, 8 and 12 hide a part, and mission 9 ends by taking a container; the runner couldn't use a
point. Read on the MoA disc first: the blade button uses what is in front of the AC before it swings; the part
goes into the inventory at once and is kept whatever the mission's end; a part you own, or that the shop offers,
isn't in its mission. Details: `docs/missions/RUNNER.md` "Using a point".

**Now.** `src/gen1/acr_gen1_mspec.[ch]`: `acr_gen1_mspec_use` (called from the fighter step on a blade press, before
the swing), spec `points` with role `pickup` and a `do` list, condition `point_used`, `acr_gen1_mspec_remove_point`,
`acr_gen1_mspec_usable_points`. `acr_gen1_arena.[ch]`: `acr_gen1_owned_part` (the disc's part number -> a catalogue
part). `src/platform/sdl3/main.c`: a found part goes into the garage and is saved at once; `mission_hidden_parts`
takes out parts you own or can buy. `fx.c`: test switch `ACR_SHOW_POINTS=1`. Specs m2, m8, m9, m12 name their pickup.

**Way back.** Revert the PR. A part already found stays in the save.

## 2026-11-30: Mission enemies re-checked against the disc (chat 4b audit)

**Why.** Chat 4 presented a guess as the game's rule once, so every enemy rule the mission runner plays was read
again on the Master of Arena disc. Most numbers held. These did not: the light MT's shots are energy, not solid, and
it decides every 16 ticks, not about every 32; the small drones (missions 0 and 2) pick a target at any distance,
fly straight along their facing toward a goal that follows the target, and used the wrong weight table for five of
their nine commands; a burst stops while the gun is off its target; mission 0's drone waits half as long between
bursts while it aims; the giant tank's heavy guns count their wait whether aimed or not. Table with every item and
its disc address: `docs/missions/RUNNER.md` "Audit, chat 4b".

**Now** (`src/gen1/acr_gen1_battle.c`, "Unit kinds from mission specs"): `kind_gun_tick`, `unit_aim`,
`kind_mt_short` and `k_kind_rules` rewritten after the per-tick routines; `unit_fire` marks the light MT's shot as
energy unless the placement says solid; the MT brain's think no longer waits for a 24-tick step. Units carry the
placement's words 15 / 16 (`arg`, `arg2`: object +0x104 / +0x106) from `objects.toml`'s `raw`: no re-import needed.

**Way back.** Revert the PR. Felt in play now: mission 0's drones come from farther and fire a little more often,
and every walking MT decides twice as often. The light MT's energy shots are only seen once its missions (6, 12,
13, 16) are played from their specs (today: with `ACR_MISSION_SPECS=all`).

## 2026-11-30: Ravens beaten in missions leave the arena list (as the MoA disc does it)

**Why.** Owner: he remembered fighting mission-beaten Ravens for rewards after finishing the game. Chat 4 had built a
"default win" for them, called it the game's rule, and never checked. Read from the MoA disc: a mission kill only
takes the Raven out of the arena list; finishing the game brings everyone back unbeaten (first win pays as usual) and
takes Nine-Ball out for good. "Opponent unavailable, default win." belongs to the Arena Maker (an illegal ranker AC),
not to missions. Details and addresses: `docs/ARENA.md` "Ravens beaten in missions".

**Now.** `src/gen1/acr_gen1_arena.[ch]`: `absent[]` / default win replaced by `hidden[]`,
`acr_gen1_arena_mission_kill` (nothing once MoA is finished), `acr_gen1_arena_game_end` (sets `moa_cleared`, brings
ranks 2-49 back, hides rank 1), `acr_gen1_arena_next_up` / `acr_gen1_arena_sub_done` (the next rank up and the sub
arena's end skip hidden ones). A win carries hidden ones up with everyone between, so they stay above the player.
`src/platform/sdl3/arena.c`: hidden rows aren't listed; no default-win screen; test switch `ACR_ARENA_HIDE`
(`ACR_ARENA_ABSENT` still read). `arena.toml`: `moa_cleared`, `hidden = [...]`; old `absent` lines read as hidden.
RAM map: `0x8003EAC9` renamed `game_finished`; `0x8004B5D6` bit 1 described.

**Way back.** Revert the PR. Saves written after it keep a `hidden` line the older build ignores (no one hidden).
## 2026-11-30: The loading card into a fight lasts the load plus one second

**Why.** Owner: the loading card should last the actual loading time plus a second, not a fixed time (it was 2 s).

**Now** (`src/platform/sdl3/ui_style.c`): the card into a fight stays fully up until 1 s after the last load under
it, then fades (0.3 s). A load is any frame under the card slower than 100 ms, or an explicit
`ui_transition_busy()` call (AC models in `refresh_model`, mission units in `main.c`). At least 8 frames are still
drawn under it. The bar fills over that time and never goes back if a late load stretches it. The card back to the
hub is unchanged (0.7 s).

**Way back.** Revert the PR; or set `g_hold_ms` to 2000 in `ui_transition_start()` for the old fixed card.

## 2026-11-30: The loading card puts the fight away

**Why.** Owner: after a mission, AC TEST loaded the mission. The loading screens were only a picture; nothing was
cleared behind them. Ocean Platform's water also played on in the menus (the stage loop was never stopped).

**Now** (`src/platform/sdl3/main.c`, the screen-change block at `present:`): every loading card stops the stage loop
as well as the music. The card back to the menus also clears what a fight leaves behind: `g_rogue_fight`, every
fighter's paint override, the opponents' emblems, `battle.mission` (mission rules, spec runner, result), the borrowed
mission units, the radio line and the round clock. Each menu fight sets these again when it starts. Kept: split
screen and co-op session state, the network link, the loaded stage (AC TEST picks its own, see below).

**Way back.** Revert the PR, or delete the `if (card_ == 2)` block and put back `if (card_) music_stop();`.

## 2026-11-30: AC TEST keeps its own stage

**Why.** Owner's play-test: after a mission, AC TEST opened on that mission's map (with its units). AC TEST never chose
a stage; it used whatever the last menu fight (mission, Arena, Rogue Arena, netplay) had loaded.

**Now** (`src/platform/sdl3/main.c`): `g_test_stage` holds AC TEST's stage, set at start (Green Silo, or `ACR_STAGE`)
and by the F7 / BACK+LEFT stage cycle while in AC TEST. Starting AC TEST loads that stage again and goes back to a
1v1 fight (`battle.count = 0`; a solo MoA mission flew with 1).

**Way back.** Revert the PR, or delete the stage block at the top of `if (gcmd == GC_TEST)`.
## 2026-11-30: M118-TD (ammo pack) adds ammo

**Why.** Owner's play-test: M118-TD, which should carry more ammo into a mission, did nothing. It has no attack value,
so it was never a weapon here and nothing read its bonus.

**Now** (`demo_load` in `src/platform/sdl3/demo_data.c`, after the weapons are ordered): each M118-TD in a back slot
raises every weapon's ammo, x1.2 with one and x1.4 with two, rounded down. These are Master of Arena's numbers (compile
routine 0x800AA76C, ACG1PLUS `docs/research/mapping/content-data.md`; Phantasma's are x1.5 / x2). It applies to every
mode that builds the AC through `demo_load` (missions, arena, versus, Rogue Arena, netplay).

**Way back.** Revert the PR, or delete the `packs` block.
## 2026-11-30: Mission paint and buying a second back weapon

**Why.** Owner's play-test: (1) missions did not show the player's AC in its CHANGE COLOR paint; (2) only one of a
kind of back weapon could be bought, so two could not be carried (the game allows two, left, right or both).

**Now.** (1) `main.c`, mission sortie: fighter 0 no longer takes `hangar.colours` (the 4-colour Rogue run paint) as
its paint, so the garage's per-part paint shows, as in the arena. The mission's opponent keeps its own colours.
(2) `garage.c` `shop_list()`: the buy list hid any part already owned. It now offers a part while owned is under
`acr_gen1_own_cap()` (2 for back weapons, 1 for two-slot units and everything else, which is what it was).

**Way back.** Revert the PR. Paint alone: restore the `for (k < 2)` loop in the mission sortie. Shop alone: put
`!owned` back in `shop_list()`.

## 2026-11-30: Missions played from specs (Eliminate Fugitive, Destroy Giant Tank)

**Why.** Owner: get Master of Arena's missions running properly in ACR, built from the ACG1P mapping work instead of
guesses. Each mission is now data (a spec) that one runner plays, not rules typed into the engine.

**Now** (`docs/missions/RUNNER.md`): the specs ship in `data/missions/moa/` (research from ACG1PLUS, no game data) and
are built into the program. MoA missions 0 and 15 play from theirs: the game's start sequence (1.6 s frozen, "Combat
system engaged"), enemies appear when you reach their part of the map, the game's win / fail rules and radio lines,
100 ticks to the ending. Eliminate Fugitive is won at the garage door (not by killing the Armored Car); Destroy Giant
Tank's seven guns each have their own rules, and their wrecks keep smoking. **Mission hits on the player now cost half
a VS hit** (all disc missions), as in the game. Enemies think once every 16 ticks (the map 6 MT too). The import gains
`stages/MM/sections.txt` and `missions/radio-moa.txt` (old imports get them on the next start).
`ACR_MISSION_SPECS=off` plays the old rules; `=all` plays the unfinished outlines too.

**Way back.** Revert the PR. Half damage alone: make `acr_gen1_mission_half_damage()` return 0.

## 2026-11-30: Nine-Ball fightable in the MoA Arena

**Why.** Owner: Nine-Ball (MoA Arena rank 1) had the wrong model. Master of Arena only lets you fight him in the
story, so the disc's arena record for rank 1 doesn't hold his AC.

**Now** (`nineball_fix()` in `src/platform/sdl3/arena.c`, run after each roster load): rank 1 of the MoA Arena gets
HD-X1487, XCL-01, AN-K1, LN-1001B, GBG-10000, **QX-9009** (FCS, in place of his TRYX-QUAD), B-VR-33, WC-GN230 (back L),
WM-S40/2 (back R), LS-2001, WG-XP2000; colours base 36/10/10, optional 12/12/12, detail 44/12/12, joint 8/8/8; the
**ACR UTILITY (HARD)** brain; full **Human PLUS** (level 9); pilot made more aggressive with a steadier lock: skill 100 (no aim
error, fastest reactions), SHOOT 100, LOCK 100, RANGE 55 (best at mid range, fine at long), FLY 25 (ground / low-mid height), AVOID 70, BLADE 70. Option parts (free, no slot cost): SP-MAW, SP-JAM, SP-ABS, SP-SAP, SP-ABS_Re, SP-CND-K,
SP-AXL, SP-S/SCR, SP-E/SCR, SP-EH, SP-E+, SP-DEtq (not SP-M/AUTO or SP-MODERN; over the core's limits is fine).
**Energy:** his energy runs down but never over-discharges (`no_overdrain` on the AC def: it stops at 1, never
"drained"), so he can keep boosting and swinging.
Arena opponents used to copy the player's option parts; Nine-Ball now uses his own (`arena_fight_options()`, read in
`main.c` where `g_options[1]` is set). Since PR #162 **every** arena opponent fits its own option parts from the disc data (the `options` in its
import file), not the player's. Parts are found by name; a missing one keeps the disc's part (logged). His fight plays
song "9" instead of a random fight song: XA id **54** (`g_nineball_song`), from the Final Mission's `B54` music code
(msg 118, `docs/research/recomp/sound-map.md` section 7). Confirmed by ear (owner, 2026-11-30).

His fight is always on **Green Silo** (stage 27, `g_nineball_stage`), whatever stage is picked; change the
number for a special stage later.

**Way back.** Revert the PR, or delete the Nine-Ball block in `arena.c` and its two `nineball_fix()` calls, and
the `arena_fight_song()` line in `main.c`.

## 2026-11-30: Online: the desync screen says what differs

**Why.** Owner: both devices on build 769 (checked on SYSTEM > UPDATES), same import, still OUT OF STEP WITH THE
OTHER PC, FIRST DIFFERENT AT STEP 60. Different builds and different disc data are both ruled out (the build
check from #154 and the existing data check, `net_data_check`: parts, motion and the stage, would have refused
the match). The screen only said *that* the PCs differ, not *what*.

**Old behaviour.** One hash per check (every 60 steps); a mismatch showed the step and nothing else.

**New behaviour.**
- `acr_gen1_match_hash_sections`: the same walk as `acr_gen1_match_hash`, also tallied by section (match clock,
  battle / random, each fighter's movement, weapons and AI, shots, units, mission) plus each fighter's build,
  which the step check never covers: AC stats, motion, ap_max, damage factors, weapon muzzle, animations.
  `acr_gen1_match_hash` returns the same value as before (tests unchanged); link version unchanged.
- Online VS: each PC sends its section hashes (menu message 'D', hashes only, no game data) at the start of the
  match and for the first step found different. When both have arrived, the desync screen adds a line such as
  "AT START: P2 AC STATS" and "DIFFERENT: P1 MOVEMENT, SHOTS"; the log has the full list
  ("netplay: desync report, ...").
- Rogue Arena co-op online is untouched (it reads its own menu messages).
- test_lockstep: one changed stat names only P2 AC STATS; a moved AC only P1 MOVEMENT.

**Way back.** Revert this commit. Nothing is saved and the wire format of the fight is unchanged, so an older
build simply ignores the 'D' messages.

## 2026-11-30: Online / LAN: both copies must be the same build, and say so with the numbers

**Why.** Owner: still OUT OF STEP at step 60 right away, and online "feels like an older version". Two copies of
the current build were run against each other here (menu path and `--host` / `--join`, different ACs, controls
held, fake lag, GCC against Clang with unsigned chars): they stay in step. So the likely cause is the two
devices not being on the same build; until #151 nothing checked that.

**Old behaviour.** #151 put the fight rules' version into the handshake's version byte: a different build was
refused as "different versions" without numbers, and its host vanished from GAMES ON YOUR NETWORK.

**New behaviour.**
- `net_link`: link version 6; the version byte is the wire format only. HELLO and the beacon carry the fight
  rules' version and the build number (`update_build_number()`, the CI run; 0 = a local build, not checked).
  A different build is refused (`R_BUILD`, with the host's number): the joiner reads
  "DIFFERENT BUILDS OF THE GAME. THIS ONE: BUILD n. THE HOST: BUILD m. UPDATE BOTH: SYSTEM > SETTINGS > UPDATES",
  the host the same under "A PLAYER TRIED TO JOIN BUT COULD NOT".
- GAMES ON YOUR NETWORK lists hosts of other builds as DIFFERENT BUILD (picking one says both numbers).
- The network page shows THIS GAME: BUILD n (bottom right).
- `net_weapon_muzzles`: the online muzzle is rounded to an 8-unit grid (float model maths: PC and Android must
  agree).

**Way back.** Revert this commit (link version back to 5 with the rules in the version byte).

## 2026-11-30: Online: energy / AP / area warning beeps and the over-drain refill ticks

**Why.** Owner: online, the energy warning sounds and the forced-recharge ticks were silent.

**Cause.** The warning beeps (`battle_warn_tick`) ran only in the offline step loop; the online (rollback) path
never called them.

**New behaviour.** `main.c`: that loop is now the `WARN_TICKS(n)` macro, used offline as before and online once a
frame for the game ticks the match moved on (capped at 4 after a stall). Sound only, no effect on the match.

**Way back.** Revert this commit.

## 2026-11-30: Online: both ACs in their pilots' paint; shots leave the gun again

**Why.** Owner: online, one AC showed the default colours and the other the test ACs' colours; shots came out of
the middle of the AC.

**Cause.** Paint never went over the link: each PC drew its own AC in the hangar paint and the other in the
fixed P2 test colours. Shots: offline, the muzzle as drawn each frame is written into the battle; online the
battle is the rollback match's, so that write is lost and every shot used the stand-in (120 up the middle).

**New behaviour.**
- `net_link`: HELLO / WELCOME carry each player's hangar paint (`NET_PAINT`, 48 bytes); link version 5.
  `main.c` draws fighters 0 and 1 with `g_net_paint` while online (`refresh_model`), cleared when leaving.
- `acr_gen1_weapon.muzzle / muzzle_ok`: online, each weapon's muzzle is measured once at the match start on the
  standing model (`net_weapon_muzzles`, animation 0), the same on both PCs; `muzzle_at` uses it when no drawn
  muzzle is fed in. Offline unchanged (golden replay identical). `ACR_REPLAY_RULES` 19 (both PCs must update).

**Known gap.** The muzzle is fixed from the standing pose: it doesn't follow arm aim online.

**Way back.** Revert this commit (rules back to 18).

## 2026-11-30: Online fights no longer fall out of step at step 60; different builds are refused

**Why.** Owner: an online fight showed OUT OF STEP WITH THE OTHER PC (DESYNC), FIRST DIFFERENT AT STEP 60 (the
first desync check) straight away.

**Cause.** The match's starting battle was copied from this PC's own `battle`, and only the fighters, shots and
a few fields were reset. Left over from whatever each PC played before: explosions (`blast[]`), `shot_serial`,
the stage's doors / lifts / breakables and their state (`gim`, never read in the online path), `moving`, the
modern tuning, and `g_rogue_fight` (an Arena fight or mission before going online could add its mission rule on
one PC). Also, the link's version (4) never changed with the fight rules, so two builds with different
`ACR_REPLAY_RULES` (e.g. one PC updated to #148, the other not) connected and drifted at once.

**New behaviour.**
- `main.c` `NET_CLEAN_START()` (both the NETWORK match and Rogue Arena co-op): clears blasts, shots, shot
  serial, `over`, modern tuning, and reads the stage's moving parts fresh, all shut, before `net_start` is taken.
  The NETWORK match also sets `g_rogue_fight = 0`.
- `net_link.c`: handshakes and LAN beacons carry `WIRE_VERSION` = link version x 32 + `ACR_REPLAY_RULES`; a build
  with different fight rules is refused with "different versions" instead of desyncing. Both PCs must update.

**Way back.** Revert this commit.

## 2026-11-30: Arena Retry and Next skip the loading screen; the camera stops following a target that left the lock, and L2+R2 levels it

**Why.** Owner: no loading screens on RETRY / NEXT. When an enemy breaks the lock vertically the camera still
tracked it, and L2+R2 did not snap the camera back to level.

**Old behaviour.** RETRY / NEXT showed the loading card into the fight. The chase camera's swing (VS
`0x8008774C`) followed the target up/down at half its angle whenever it was inside the weapon's sight box,
lock or not; L2+R2 levelled only the view tilt, so the swing kept the camera off level.

**New behaviour.**
- `arena.c` / `main.c`: RETRY / NEXT set `arena_take_quick()`; that fight gets no loading card (the music still
  stops and the fight song starts).
- `acr_gen1_battle.c` `camera_tick`: the up/down swing follows only a held lock (`f->locked`); the side-to-side
  swing is the disc's as before. L2+R2 sets `cam_level`: the camera eases to level (64 a tick) and stays level
  until a new lock is taken. New fighter fields `cam_level`, `cam_was_locked`.
- `ACR_REPLAY_RULES` 18 (older replays are refused); `test_replay.c` golden stream updated.

**Way back.** Revert this commit (rules back to 17, golden stream 0xB41F0D5E).

## 2026-11-30: Fight music fades out at victory or loss; Ocean Platform's water plays under the fight

**Why.** Owner: on victory or loss the song fades out and just the ambient sound plays; Ocean Platform has a
water sound.

**Old behaviour.** The fight song played on until the loading card. No stage sounds.

**New behaviour.** (PR #149, merge `648fe84`)
- `music.c`: `music_fade_out(ms)` / `music_tick()`, a gain ramp, then stop. Any new song cancels a fade.
- `main.c`: once the round is decided (`round_over`), the fight song fades out over 2 s. A fight's loading card
  stops the stage sound with the music.
- `ambience.c` (new): a stage's own looping sound from its map bank (FDAT 5s+4, slot 1, ids 64-127; ACG1PLUS
  `docs/research/sound-map.md` section 4), read from the import, played at the tone's pitch for note 60 with a
  1 s fade-in, at the FIGHT sound volume, not placed in the world. Table `k_amb`: only Ocean Platform (stage 39)
  so far, program 0 tone 14 = id 113, the one loop no other stage has (water). Other stages' banks hold more
  loops (id 112 is on almost every stage) but what plays them is not mapped yet, so they stay out until heard.
- No re-import needed.

**Way back.** Revert PR #149 (`git revert -m 1 648fe84`). To keep the fade but drop the water, empty `k_amb` in
`ambience.c`.

## 2026-11-30: The disc's menu song plays in the garage and every menu screen

**Why.** Owner: garage music first, then arena music. Keep the disc's songs raw (no converting).

**Old behaviour.** Menus were silent. Only fights played music (the disc's XA songs).

**New behaviour.**
- `menu_song.c` (new): plays Master of Arena's menu song, the disc's one SEQ, through its own instruments, read
  straight from the import (`unpacked/GG/MS/MENU_VAB/002-004.bin`; header, VAG samples, SEQ). A small sequencer
  does what the sound chip did: channel n = program n, every tone whose key range holds the note, the chip's
  ADSR envelope, pitch 44,100 Hz x 2^((note - centre - fine/128)/12), level velocity x tone x program x master,
  tone + program pan, played at the game's default BGM level (62 of 127). Loops from the top at the track end
  (51.9 s). Layout from ACG1PLUS `docs/research/sound-map.md`.
- `music.c`: `music_play_menu()`; the menu song and the XA fight songs share the one music output and the
  MUSIC volume setting.
- `main.c`: on any non-fight screen, once the fade is done and nothing plays, the menu song starts. It carries on
  across menu pages; a fight's loading card stops it as before, and it starts again from the top after.
- No re-import needed: the importer already unpacks every .T archive.

**Way back.** Revert this commit (menus silent again). Or delete the `music_play_menu()` lines in `main.c` only.

## 2026-11-30: Every arena can be played from the start; climb each ladder from the bottom

**Why.** Owner: MoA, sub and Ex Arenas were locked again. Let the player into all of them, starting at the bottom
of each list, with only the next opponent and opponents already beaten available. Sub arena: open challenges.

**Old behaviour.** PR #144 turned the game's arena locks back on: MoA ARENA after Phantasma, the leg arenas after
MoA top 15, the Ex Arenas after MoA rank 1, MoA ARENA's ranked list only after the sub arena.

**New behaviour.**
- `arena.c` `row_open`: an arena is never LOCKED (no data and leg type still apply).
- `arena.c` `why_at`: per ladder, the next rank up or a rematch below you; MoA sub arena, anyone in it; from the
  sub arena, MoA ARENA's next opponent is rank 15. Leg arenas still need their legs; the AC must be complete.
- `acr_gen1_arena.c` `climb()`: beating rank 15 from the sub arena puts you at 15 and the beaten one in your sub
  place (move_up assumed the rank just above you). A default win at 15 from the sub arena counts the same way.
- ACR_ARENA_UNLOCK=1 still opens every rank for testing.

**Way back.** Revert this commit (back to the game's arena locks).

## 2026-11-30: Arena Retry and Next start the fight at once; Next goes up from the opponent you beat

**Why.** Owner: NEXT is the opponent above; same stage, new opponent, fighters back at their starts, launched
right away. RETRY the same with the same entries. Sub arena: the next unit not beaten yet. No one left: NEXT
can't be picked. Rank 1 beating rank 50: NEXT is 49, then 48...

**New behaviour.** `arena.c`: RETRY / NEXT return `AC_FIGHT` straight away (no VS screen, no partner question,
the stage of the fight just played). NEXT after a rematch below you = the next challengeable rank above the
opponent you beat, skipping you; after a climb = the rank just above you; sub arena = the next one not beaten.
On a win NEXT is always listed, greyed and silent when there is no one.

**Way back.** Revert this commit (back to RETRY / NEXT via the VS screen).

## 2026-11-30: Arena results offer End, Retry and Next; arena challenges locked to the game's rules again

**Why.** Owner: after an arena fight, END / RETRY / NEXT (NEXT only on a win); only opponents already beaten or
the next one above you can be challenged; the MoA sub arena stays open to anyone.

**Old behaviour.** The result window had only "A: GO ON" back to the ladder. Since 2026-11-29 every rank was
open (`all_open()` defaulted on, ACR_ARENA_LOCKS=1 to lock).

**New behaviour.**
- `arena.c`: the result window has END (the ladder, as before), RETRY (the same opponent, wherever they now
  stand) and NEXT (won only: the rank just above you; in the sub arena the next one not beaten yet). Left/Right
  choose, A picks; RETRY/NEXT go straight to the VS screen with the same stage. A default win has no RETRY.
- `all_open()` is off by default: the rules in `acr_gen1_arena.c` decide (rematch below you, next rank up,
  sub arena anyone). ACR_ARENA_UNLOCK=1 still opens everything for testing.
- Fix: the ladder's challengeable names now really draw yellow (a colour macro inside `?:` gave the wrong colour).

**Way back.** Revert this commit; or set ACR_ARENA_UNLOCK=1 to reopen every rank.

## 2026-11-30: The disc's own fight music; every loading screen stops the music

**Why.** Owner: import the games' own audio; music stops whenever a loading screen comes up.

**New behaviour.**
- `music.c/.h` (new): plays Master of Arena's XA songs (GG/BGM/BGM00-03.XA, id = file x 16 + channel, ACG1PLUS
  sound-map.md) decoded as they play from the import's raw copy (`disc/GG/BGM/*.raw2352`): no new disc read.
  Loops at the song's end. Own audio stream, separate from the sound effects.
- `main.c`: every loading card (into a fight or back to the hub) calls `music_stop()`. Once the card is down in
  a fight, one of the disc's ten VS/Arena songs (16 17 19 20 23 32 33 38 50 54) starts. Missions stay silent.
- SETTINGS > SOUND: new MUSIC volume (default 7), saved as `music_volume`.
- Not yet: the garage/menu song. On the disc it is a sequenced SEQ + VAB (MENU_VAB.T 2-4), not XA, so it needs a
  small sequencer; when it comes, it uses the same stop on loading cards.

**Way back.** Revert this commit (settings.txt keeps a harmless music_volume line).

## 2026-11-30: Air slash beam stays visible longer; the NEW MAIL notice no longer says where mail is; optional parts only in Assembly

**New behaviour.**
- `fx.c` `beam_strobe`: the air slash's beam shows through tick 20 (was 10, the disc's) and on two ticks of
  three (was every other), so it is easier to see. Hit reach and timing are unchanged.
- `mail.c`: the notice reads NEW MAIL / FROM RAVEN NET / A: OK (no "READ IT UNDER MISSION > MAIL").
- `garage.c`: OPTIONAL PARTS removed from the hub's garage column; it stays as ASSEMBLY's tab.

**Way back.** Revert this commit.

## 2026-11-30: Updates that need more from your disc now read it on start and tell you

**Why.** Owner: if an update needs data from the disc, the player should be notified and it should happen
automatically on next boot.

**Old behaviour.** `acr_import_refresh()` already re-read the import's copy of the disc's files on start,
but silently: the start just took longer and nothing said why or what was added.

**New behaviour.**
- `acr_import.c/.h`: `acr_import_refresh_notify(dir, before, ctx)`; `before` is called once just before the
  first export (never when there's nothing to add). `acr_import_refresh()` is the same with no callback.
- `main.c`: `refresh_notice` shows "THIS UPDATE NEEDS MORE FROM YOUR DISC. READING IT NOW..." while it works.
- `mail.c/.h`: `mail_disc_update(bits)` adds a "DISC DATA UPDATED" mail from RAVEN NET listing what was added,
  with the NEW MAIL notice and chime (needs A).
- `docs/UPDATES.md`: the rule and how to add a new disc export to the refresh.

**Way back.** Revert this commit; the refresh goes back to silent.

## 2026-11-30: Mail inbox with update mail and NEW MAIL notice; UPDATES at the top of settings

**Why.** Owner: updates first in settings; after an update, a new-mail notice with a sound that has to be
acknowledged, a mail listing what changed, and a glow on MAIL while anything is unread.

**Old behaviour.** UPDATES sat fifth in SETTINGS (and in the hub's SYSTEM column). The hub's MAIL opened
Mission Select. Nothing told the player what an update changed.

**New behaviour.**
- `garage.c`: UPDATES first in SETTINGS and the hub's SYSTEM column. MAIL opens the inbox (`GC_MAIL`) and glows
  amber, pulsing, while there is unread mail.
- `mail.c/.h` (new): the inbox in `<pref>/mail.txt` (not touched by saves / new game), newest first, up to 40.
  On start, the changelog's headings built into the game (CMake writes `gen/acr_changelog.inc` from this file's
  `## date: title` lines) are compared with the newest one the last build had; newer entries become a
  "SYSTEM UPDATE: BUILD N" mail from RAVEN NET, and a NEW MAIL notice with a two-note chime (ours; `SFX_MAIL`)
  covers the hub until A is pressed (kept across restarts until then). The first start ever sends nothing.
  Inbox: big rows, unread marked, A reads (scrolls with up/down), B back. 240p-readable sizes.
- `update.c`: `update_build_number()` for the mail's subject.
- So each changelog heading here is what players read: keep them plain.

**Way back.** Revert this commit (mail.txt is left in the pref folder, harmless).

## 2026-11-30: Radar from ACG1PLUS radar.md; blade trail follows the beam's strobe

**Why.** ACG1PLUS finished the radar mapping (branch mapping/radar, Phantasma VS HUD 0x8004F504). Owner wanted
to see the beam flicker: the strobe was already in (`beam_strobe`) but the slash trail drew through the hidden
ticks and hid it.

**Old behaviour.** Blips: placeholder thresholds (yellow from 250 height difference, light blue from 1,000,
same both ways), 2 x 2 squares. No boundary lines, no scale square. Trail spots every 12 ms regardless of strobe.

**New behaviour.**
- `battle_hud.c`: enemy blips blend red (level) to cyan (4,096 above) or yellow (4,096 below), linear; a 5 x 3
  up-arrow above / level, down-arrow below. The stage's area boxes drawn as rotating lines clipped to the
  circle: bit 1 yellow (160,160,0), bit 2 red (200,0,0, the real limit), only while inside box 0. Grey scale
  square (80,000 / range px half-size, not rotated) with a radar. No radar: no blips or square, boundary lines
  at a fixed 5,000 to the edge, and the owner's X kept (the game draws a dot). Teammates stay light blue.
- `main.c`: fills `area_lines` / `area_box` from the stage collision bounds.
- `fx.c`: the blade trail only records spots on ticks the beam is shown.
- Not done: magenta missile blips (radars with the missile flag) — the flag isn't read into ACR yet.

**Way back.** Revert this commit.

## 2026-11-30: Air slash reach from ACG1PLUS's posed swing (blade.md 6b)

**Why.** Owner: the air slash was far too strong. ACG1PLUS (branch mapping/blade, 2026-11-30) posed the
game's own skeleton step by step: the air slash only reaches 260 from the AC's centre, on steps 6-7, and
whiffs unless the homing dash brought the AC that close.

**Old behaviour.** Air slash hits on ticks 6 and 7 at the blade's range (or 450) in the 90-degree cone,
any height difference, each at attack x 3.

**New behaviour.** `acr_gen1_battle.c`: an air slash tests `ACR_GEN1_AIR_SLASH_REACH` 260 (all blades) and
the target's height within `ACR_GEN1_AIR_SLASH_HIGH` 225 (our guess: the game assumes the dash matched
heights). Ticks, x 3 attack and the dash unchanged. `ACR_REPLAY_RULES` 16 -> 17.

**Way back.** Revert this commit (rules back to 16).

## 2026-11-30: Shorter, stuttering loading card; computer pilots stay in the area

**Why.** Owner: the sortie card was too long; enemies kept leaving the area, which the original's pilots
very rarely did.

**Old behaviour.** The sortie card held 4 s with a bar filling smoothly. Both AI brains only guarded a
square arena centred on 0,0 (from where the AC stood, not where its momentum carried it), so on stages
with the disc's out-of-area boxes they had no idea where the edge was, and dodges / ground boosts slid out.

**New behaviour.**
- `ui_style.c`: `SORTIE_HOLD_MS` 4000 -> 2000; the bar fills in 6 bursts with stalls between
  (`stutter_fill`, a new pattern each sortie, always full at the end).
- `acr_gen1_ai.c/.h`: `acr_gen1_ai_look` sets `edge` (1 = where its speed takes it in ~1 s, plus 400 units,
  is in the warning zone; 2 = already in it) from the stage's area boxes (or the square arena), and points
  `centre_ahead` / `centre_side` at the middle of the inner boxes. `keep_in`, after either brain: edge 1
  drops any stick pushing outward (a boost left with no direction goes toward the middle); edge 2 walks /
  strafes straight back to the middle without turning, so the aim stays on the target.
- `ACR_REPLAY_RULES` 15 -> 16.

**Way back.** Revert this commit (rules back to 15).

## 2026-11-30: READY / GO, quiet loading card, neutral round end, radar heights, attached death blasts

**Why.** Owner's play-test notes (with a recording of the original's fight start).

**Old behaviour.** Fights started live as the loading card lifted, with no READY / GO. Four-leg and
caterpillar drive sounds played under the loading card. At round end the poses kept the last stick input
(walking, boosting) while the sim had let go. Missions showed the enemy's AP and name. No radar = no radar
frame at all; every enemy blip was one colour. An AC's death blast and fire stayed where it was destroyed
while the wreck fell.

**New behaviour.**
- `acr_gen1_match.c/.h`: `live_ms`; for the first `ACR_GEN1_READY_MS` (1000) of a round the world runs with
  nobody's controls (AI too) and no clock; GO shows `ACR_GEN1_GO_MS` (800) more. In the hash.
  `ACR_REPLAY_RULES` 14 -> 15 (older replays won't play); `tests/test_replay.c` golden updated.
- `main.c`: the same READY for local fights; `battle_hud_start_word` draws READY / GO; poses read no input
  once the round is decided or during READY (neutral stance); fight sounds count as round-over while the
  loading card blocks input; enemy AP and the opponent name line hidden in missions.
- `battle_hud.c`: radar frame and disc always drawn; no radar: a red X in the centre, no blips. With a
  radar, enemy blips are their colour within 250 units of height, yellow from 250, light blue from 1000,
  above or below alike (placeholder thresholds until ACG1PLUS maps the game's).
- `fx.c`: parts spawned by the death blast carry `follow` and move with that AC's feet every frame.

**Way back.** Revert this commit (and set `ACR_REPLAY_RULES` / the replay golden back to 14 /
0xEB96C2DF / 0x09E2A2BB).

## 2026-11-30: Emblems (samples, won, your own PNG); blade colours by eye

**Why.** Owner: drop the white box every AC wore; let players use their own picture, the disc's samples,
or the emblems of arena opponents they have beaten. Blade colours: the owner's description of the original.

**Old behaviour.** The arms' emblem square ("fx" faces: the effects page acr-import doesn't export) drew
as a plain white box on every AC. GARAGE > EMBLEM was "coming soon". Opponents' emblems (VS screen) were the
disc's 64 x 64. Every blade's beam was blue except LS-3303 (a guessed name table).

**New behaviour.**
- `demo_model.c`: the arms' "fx" faces are the emblem square (texels 128..191 of the page, checked on every
  arms part): drawn with the AC's emblem, or left out when it has none. Other parts' "fx" faces are left out.
- `emblem.c` (new): 256 x 256 RGBA emblems (power of two for Xbox / older GLES). Sources: the disc's 32
  samples (MENU_TIM 8 and 9, a 4 x 4 grid each, one CLUT row per emblem), arena opponents
  (`arena/<AA>/<RR>-emblem.tim`), both scaled up 4x with Scale2x twice; and the player's PNGs, cut to the
  middle square, resized, saved as `<pref>/emblems/user-NNN.png`.
- GARAGE > EMBLEM: tabs SAMPLES / WON / YOURS (LB/RB), a 4-wide grid with NONE first; YOURS has ADD (the file
  picker) and takes a PNG dropped on the window; Y twice deletes one of your pictures. WON lists opponents
  marked DEFEATED on any ladder (the arena save's `beaten`).
- Save: `emblem = "..."` ("" none, `s:N`, `a:ARENA:RANK`, `u:NAME`). Older saves load with no emblem.
- The garage AC, the hangar AC and the player in fights wear it; Arena and Rogue Arena opponents wear their
  own (`rogue_fight.emblem`); the VS screen shows both. Split screen, online and AC TEST: no opponent emblem.
- `fx.c` beam colours: LS-2001 purple-pink, LS-200G light blue, LS-3303 yellow, MOONLIGHT the old blue,
  LS-1000W red-orange (by eye, to be tuned).

**To revert.** Revert this PR's merge commit (saves with an `emblem` line still load on the old build: unknown
keys are skipped).

## 2026-11-29: Shadows under ACs; R1 + L1 strafe reversal

**Why.** Owner: flying enemies are hard to track without the shadow the games draw right under them; and
holding R1 then tapping L1 should flip the strafe while L1 is held (a Gen 1 dodge, strongest on light legs).

**Old behaviour.** No shadows. With both strafe buttons (or keys) held, right always won.

**New behaviour.** `fx.c` `draw_shadows`: a soft black disc on the floor under every AC (stage floor under it,
open floor 0), smaller and fainter as it climbs, gone above ~2,500 units. `main.c` `strafe_pick`: with both
strafe sides held the one pressed last wins; releasing it hands back to the side still held (per player,
classic controls, pad and keyboard). Inputs only: replays and netplay rules unchanged.

**To revert.** Revert this PR's merge commit.

## 2026-11-29: Android disc import: copy the picked file when it can't be read in place

**Why.** Owner: on the tablet (not the Retroid) the import stopped with "Could not read the picked file
from here". The tablet's file provider won't let the app reopen the picked file as /proc/self/fd/N.

**Old behaviour.** That case (and a picked file with no stdio handle) gave up with the message.

**New behaviour.** `disc_pick.c` copies the picked image from the open stream into the app's storage
(`picked-disc.bin` / `.iso`), imports from the copy, and deletes it in `disc_pick_close`. Needs about the
disc's size free while importing; says so if the copy fails. Devices that worked before are unchanged.

**To revert.** Revert this PR's merge commit.

## 2026-11-29: Arena list: selection bar fills the big rows

**Why.** Owner: the red bar kept the old 14-unit height after the rows grew to 48.

**Old behaviour.** `row_bar` (14 high, made for 8-unit text) on each selected row.

**New behaviour.** The list's selected row gets `ui_select` the size of its panel (row height - 12, full width).
Also in main since PR #123: profile text box 4 lines high, AC picture box bigger with a tighter camera, no Human
PLUS mark (see the entry below).

**To revert.** Revert this PR's merge commit.

## 2026-11-29: Arena profile: shorter text box, bigger AC picture

**Why.** Owner: the text box was too tall, Human PLUS not needed, the AC picture should be bigger / closer.

**Old behaviour.** Text box 200 high (8 lines) from y 222; picture box 164 high, 42% of the width; "HUMAN+" in
the rank box; profile camera framed the AC at 1.10 x its height, eye back by its width / 2.

**New behaviour.** Text box 116 high (4 lines) from y 308, emblem 84. Picture box 250 high, half the width; the
PILOT / AC box grows to match. No Human PLUS mark. Camera framing 1.02 x the height, eye back by width / 4
(`arena_draw_profile_ac` in `main.c`), so the AC fills the box.

**To revert.** Revert this PR's merge commit.

## 2026-11-29: Arena list + profile: sized for a 4:3 CRT at 240p

**Why.** Owner: text too small, rows too small, prize box not needed; everything must read on a 4:3 CRT at 240p.

**Old behaviour.** 8-unit text (4 TV lines at 240p), 14 list rows of 24, a prize / part / status box on the profile.

**New behaviour.** Smallest text 16 (the font's own 8 lines at 240p), names and rank 24 (`TXT_S` / `TXT_L` in
`arena.c`). List: 7 rows of 48 a page, names cut at 16 characters. Profile: RANK box (Human PLUS as "HUMAN+" on
its right), PILOT / AC box (labels 16 over names 24), AC picture, and the emblem (96) + profile text (16, 22 apart,
up to 8 lines) box. Prize, part and the challenge / rematch line are gone from the screen; what A does is in the
footer. The footer and header are the shared UI ones, unchanged here.

**To revert.** Revert this PR's merge commit.

## 2026-11-29: Arena: ranking list + pilot profile screens; profile pose fixed

**Why.** Owner: the previous profile pose broke the arms off (pieces floating beside the AC); and the Arena menu
should work like Master of Arena's: a ranking list first, then each pilot's profile with a big text box.

**Old behaviour.** One screen: the ladder on the left, the AC under the cursor on the right. The profile pose
(previous entry) turned the drawn arm pieces (`profile_pose` in `main.c`, by arms-piece depth); those pieces hang
off joints of their own, so each swung round its own pivot and came loose.

**New behaviour.**
- **Pose:** `profile_pose` now bends the gun arm with the game's aim table 0 (the hand-weapon arm's real joints,
  the same code as in battle, `acr_aim_apply`), aimed `PROFILE_AIM_DOWN` = 450 (~40 deg below level; + = down).
  Sets without table 0 keep the idle pose. The off arm hangs as in the idle, like the originals.
- **List (`AS_LADDER`):** full width, columns RANK / PILOT / CHALLENGE, one bar per row (14 a page), CLG in yellow
  on the ones you can challenge now, you in green. Up/Down pilot, Left/Right a page, A opens the profile, B back.
- **Profile (`AS_PROFILE`, new):** RANK box, PILOT / AC box (letters spaced), prize / part / Human PLUS / what A
  does below them, the AC picture on the right, and a wide box at the bottom with the emblem and the pilot's
  profile text. Up/Down steps through pilots, A challenges (the stage window as before; B from it returns here),
  B back to the list.
- **Profile text:** acr-import now writes `about = "..."` into each opponent's file, from MENU_TIM "description 1"
  (Phantasma entries 232-281; MoA each arena block's first N entries; ACG1PLUS `content-data.md` section 4).
  Line breaks become spaces; the screen wraps it again. Loaded into `acr_gen1_rogue_foe.about` (200 chars).
  **Re-import your disc** to get the text; without it the box says so.

**To revert.** Revert this PR's merge commit. The new `about` key is ignored by older builds.

## 2026-11-29: Arena: profile pose and a fixed view per AC

**Why.** Owner: Master of Arena's pre-rendered pilot pictures stand the AC still with the arms bent a little, so the
guns point forward and down rather than straight at the floor. Ours spun the AC with its arms hanging straight down.
Each AC should also get its own view (front or back three-quarters, either side) instead of all turning.

**Old behaviour.** The ladder's right-hand panel turned the AC under the cursor (`A.spin`) in animation 0, frame 0
(arms straight down, guns at the ground), camera level with its middle, 30 deg lens.

**New behaviour.** `arena_draw_profile_ac` (`main.c`) draws it still: animation 0 frame 0, then each arm chain bent
on x: the first arms piece (shoulder) `PROFILE_SHOULDER_X` = -150 (~13 deg forward), the third (elbow)
`PROFILE_ELBOW_X` = -420 (~37 deg more), so the gun ends up roughly 40 deg below horizontal. Camera a little below
the middle looking up ~7 deg, 22 deg lens, whole AC in frame. The view comes from `profile_yaw` (`arena.c`), a hash
of the AC's parts picking one of: front 3/4 either side, back 3/4 either side, near side-on either side. The same
AC always gets the same view. The other portraits (Rogue Arena, VS screen) are unchanged. The angles are a first
guess to tune by eye against the originals; the bend assumes -x = forward on the arm joints (the hand-weapon aim
table's rest x -1024 = arm straight out) - if the arms bend backwards, flip the signs.

**To revert.** Revert this PR's merge commit (or set `arena_set_profile_drawer(NULL)` to get the turning AC back).

## 2026-11-29: MISSIONS: folders by game

**Why.** Owner: group the missions in folders by the game they are from: Armored Core, Project Phantasma, Master of
Arena, Armored Core (R).

**Old behaviour.** MISSIONS opened one list of every mission (P4, MoA's 20, Phantasma's 17).

**New behaviour.** MISSIONS opens a folder screen (`MS_FOLDERS` in `missions.c`): ARMORED CORE, PROJECT
PHANTASMA, MASTER OF ARENA, ARMORED CORE [R], each with its mission count. A folder opens its own list (the header
shows the folder's name); B goes back to the folders, B again leaves. A folder with no missions (ARMORED CORE for
now, and any disc not imported) is crossed out and A does nothing. Folder by id: `MOA-` Master of Arena, `PP-`
Phantasma, `AC-` Armored Core (none yet), Armored-CoreR's own (P4 and later) the [R] folder. `ACR_MISSION=` still
flies a mission directly.

**To revert.** Revert this PR's merge commit.

**Checked.** Builds; all 35 test suites. Not play-tested.

## 2026-11-29: Android: quitting the game removes it from recents and ends the app

**Why.** Owner: on the Retroid Pocket 5 the game can't be swiped away in recents, and quitting from the game's menu
left it there.

**Old behaviour.** The manifest launched SDL's own `SDLActivity`; when the game's main returned, SDL only called
`finish()`, which leaves the task card in recents and the process alive.

**New behaviour.** `android/.../GameActivity.java` (extends `SDLActivity`, now the manifest's activity):
`finish()` is `finishAndRemoveTask()`, and once the game has quit, `onDestroy` ends the process, so the next start
is fresh. Leaving with Home is unchanged (the game stays suspended as before).

**To revert.** Revert this PR's merge commit (manifest back to `org.libsdl.app.SDLActivity`, delete
`GameActivity.java`).

**Checked.** Android CI build. Not tried on a device.

## 2026-11-29: no menu input under the loading card back to the hub

**Why.** Owner: while loading back to the hub, inputs were already active before the loading screen finished.

**Old behaviour.** The RAVEN NET // DEBRIEF card (`ui_style.c`, kind 2) only drew over the hub; it held nothing,
so presses went straight to the menu hidden behind it.

**New behaviour.** `ui_transition_input_blocked()`: true while either loading card (into a fight or back to the
hub) is on screen, until it has fully faded off. Outside fights, `main.c` drops key, button, mouse, touch and text
presses while it is true, and `pad_direction_at` ignores a held d-pad / stick and needs a fresh press after.
Fights are unchanged (their clock is already held under the sortie card).

**To revert.** Revert this PR's merge commit, or make `ui_transition_input_blocked` return 0.

**Checked.** Builds; all 35 test suites. Not play-tested.

## 2026-11-29: Android sound: a real 21 ms buffer (SDL 3.2.30), device opened at the mix's format, soft ceiling

**Why.** Owner: the sound quality "really sucks", worst in the menus, on the Retroid Pocket 5: like a recording
whose source was too loud.

**Found.**
- The samples are clean: exported from the disc again and measured, the four menu clicks peak at 0.54-0.71 of
  full scale with no clipped samples, and at the menu volume (0.7) one click cannot reach the mixer's ceiling.
  So the menus' distortion is not in the sounds or the mix; it is in how Android is fed.
- `sfx.c` asked Android for a 1,024-frame buffer ("so the mixer never runs dry"), but SDL 3.2.10's Android
  (AAudio) code never read that hint: the stream was opened in low-latency mode at whatever burst size the
  device picked, with three bursts of slack. A late wake-up of the mixer thread is then a hole of silence, and
  many small holes a second are heard as a rasp over the sound. Menus are worst because the device idles there.
  SDL fixed this in 3.2.14 ("AAudio: Implemented sample frames hint").
- With no format asked for, SDL opened the Android device at 16-bit 44,100 Hz: the 48,000 Hz mix was converted
  down by SDL, then up again by Android.
- In fights several loud sounds add up past full scale and the mixer cut the tops off flat (hard clipping).

**New behaviour.**
- SDL `release-3.2.10` -> `release-3.2.30` (`CMakeLists.txt`, the android job in `build.yml`, `build.gradle`'s
  message, `docs/ANDROID.md`). Same 3.2 line, bug fixes only; PC builds use it too.
- `sfx.c` (Android only): the buffer hint is set before the audio starts and is now honoured (1,024 frames,
  about 21 ms; sounds are that much later than before, well under a frame and a half). The device is asked
  for the mix's own format (float, stereo, 48,000 Hz).
- `sfx.c` (everywhere): the hard clamp is `soft_limit()`: unchanged up to 0.75 of full scale, bent smoothly
  above (`LIMIT_KNEE`). Menu clicks never reach it.
- The log says what was opened: `sfx: sound output 48000 Hz, F32LE, 2 channels, 1024 frames a buffer`.

**To revert.** Revert this PR's merge commit. SDL only: put `release-3.2.10` back in the four files. Ceiling
only: `soft_limit(buf[f])` back to `SDL_clamp(buf[f], -1.0f, 1.0f)` in `feed`. Device format only: pass `NULL`
again to `SDL_OpenAudioDevice` in `sfx_open`.

**If it still rasps on Android.** Next thing to try: `SDL_SetHint(SDL_HINT_ANDROID_LOW_LATENCY_AUDIO, "0")`
beside the buffer hint (Android's ordinary, larger-buffered output), or a bigger buffer ("2048").

**Checked.** PC build with SDL 3.2.30 and all 35 test suites; sample levels measured from a Master of Arena
import. Not heard on Android: the cause was found by reading SDL's Android code, not on a device.

## 2026-11-28: PAINT: no right panel, a large preview that zooms on the part being coloured

**Why.** Owner: remove the menu on the right of the paint screen; make the preview much larger and zoomed in; zoom
in on the part whose colour is being changed.

**Old behaviour.** GARAGE > PAINT had the AC STATUS totals panel on the right and the AC small in the middle box,
framed like the other garage pages.

**New behaviour.**
- No right-hand panel on PAINT; the preview box runs from the left panel to the screen's right edge
  (`garage_view_rect_ui`, screen 5).
- The AC is framed large (about 92 % of the box). In EDIT COLOR on HEAD, CORE, ARMS or LEGS the camera eases in
  on that part (`garage_paint_focus`; framing bands of the AC's height in `draw_garage_ac`, main.c, since the
  models have no per-part boxes). GENERAL, DEFAULT and the menus show the whole AC.

**To revert.** Revert this PR's merge commit. Zoom only: make `garage_paint_focus` return -1. Panel only: drop the
`ui->screen != 5` test on the right `panel(...)` in `garage_draw` and the screen-5 case in `garage_view_rect_ui`
(and put back `totals(d, rx + 10, 46)` after `paint_page`).

**Checked.** Builds; screenshots under software GL of the paint page and of each part's zoom. Not play-tested.

## 2026-11-28: menu sounds: 48 kHz interpolated mix, no restart pops, a light finish on the clicks

**Why.** Owner: the menu sounds are lacking in quality.

**Found.** The disc's clicks are short 22 kHz PS1 ADPCM (back, cursor, OK at 22,050 Hz; equip 17,501 Hz), played
dry. The mixer ran at 22,050 Hz reading the nearest sample (no interpolation), and a click pressed again while
still sounding was cut off hard (a pop on fast cursor moves).

**New behaviour.**
- `sfx.c`: the mix runs at 48,000 Hz; every sample is read at its own rate (`sample.step`) with linear
  interpolation. A menu click that restarts fades the old one out over 2 ms (`DECLICK`) instead of cutting it.
  Fight sounds play at the same pitch and timing as before.
- `rogue_sound.c` `menu_sound_polish()` (called after `sfx_open` in `main.c`): the four menu clicks get the
  Rogue Arena VS sounds' finish, much lighter: DC offset removed, a soft start, the ADPCM hiss rolled off above
  9.5 kHz, a small room with a short tail (0.12-0.30 s), the disc's own peak level kept. No drive.
- `ACR_MENU_SFX_RAW=1` keeps the clicks exactly as on the disc (A/B testing). No re-import needed.

**To revert.** Revert this PR's merge commit. Finish only: set `ACR_MENU_SFX_RAW=1`, or drop the two
`menu_sound_polish()` calls in `main.c`. Mixer only: `MIX_RATE` back to 22050 in `sfx.c` (and remove the
interpolation in `feed`).

**Checked.** Builds; all 35 test suites. Before / after WAVs rendered from a Master of Arena import (peaks
unchanged). Not play-tested; not heard on Android.

## 2026-11-28: sortie card holds 4 s; details window a little see-through

**Why.** Owner: the loading card should sit 3-5 seconds before a fight; the Y details window should be a little
transparent.

**Old behaviour.** The RAVEN NET // SORTIE card held 0.7 s (`HOLD_MS`) before a fight. The details window was
drawn at alpha 250.

**New behaviour.**
- The sortie card into a fight holds 4 s (`SORTIE_HOLD_MS`, 4000 ms), the bar fills over the same 4 s, then fades
  off over 0.3 s. Offline the fight clock still waits while it is fully up. The debrief card back to the hub keeps
  0.7 s, so the hub isn't blocked after a fight.
- The details window (ASSEMBLY and SHOP, Y / Triangle) fills at alpha 205 instead of 250, so the hangar shows
  through a little. Its text and borders are unchanged.

**To revert.** Revert this PR's merge commit. Sortie hold alone: set `SORTIE_HOLD_MS` in `ui_style.c` back to 700.
Transparency alone: set the details window's fill alpha in `details_window` (`garage.c`) back to 250.

**Checked.** Builds (armored-corer target). Not play-tested.

## 2026-11-28: details window (Y); A fits again; shop in the two-box layout; loading card back to the hub

**Why.** Owner: highlighting a part shouldn't fit it (A fits, with the confirm sound); Y should bring up a details
page like the original shop's, with the part's shop text; the shop should follow ASSEMBLY's layout but keep the
tabs; a loading card both ways between the hub and gameplay.

**Old behaviour (#107/#108).** ASSEMBLY left / right fitted the part at once; Y showed specs in the AC box.
Shop: list | details | model panes; Y switched BUY / SELL. The loading card only came before a fight.

**New behaviour.**
- ASSEMBLY: left / right only look; A fits (equip sound; refusal = back sound and the reason).
- Y / Triangle (ASSEMBLY parts and options, SHOP): the details window over the CRT: NAME, TYPE, PRICE and
  every number in two columns (ASSEMBLY: against the fitted part, better bright / worse orange), the shop's
  text under them. Navigation keeps working under it (it follows the cursor); Y or B closes it.
- Shop: BUY / SELL tabs on L1 / R1, folder tabs on left / right; part list with prices on the left; the part
  turning on the right with PRICE (or SELLS FOR) and CREDITS under it; shop text across the bottom.
- Coming back from a fight shows the card too (RAVEN NET // DEBRIEF, RETURNING...). It only covers the first
  frames; nothing is held. ui_transition_start's argument is now 0 fade / 1 into a fight / 2 out of one.

**Revert.** `git revert` this PR's merge commit.

## 2026-11-28: ASSEMBLY in the original garage's layout and navigation; option parts on their own tab

**Why.** Owner, from a Project Phantasma garage recording: keep our CRT look but use the original's layout and
navigation; move option parts to another tab reached with L1 / R1.

**Old behaviour (#107).** Slot list left (12 rows incl. OPTIONAL), part details centre, AC right; left / right
only looked at parts, A fitted; Y switched the centre to AC STATUS.

**New behaviour.**
- Tabs PARTS / OPTIONS, switched with L1 / R1 (LB / RB, Q / E).
- PARTS: the slot box (left) has the slot's name as the lit bar, the part turning between four arrows, EN. DRAIN
  (OUTPUT for generators) / WEIGHT / NAME and n/m under it. Up / down change the slot (OPTIONAL skipped);
  left / right change the part **and fit it at once**, as the original (refused parts show NOT FITTED - A
  and the reason). A still fits. The AC box (right) shows the AC with the slot's wireframe and EN. SPARE,
  LEGS LOAD, ARM LOAD, AP and READY / the problem under it; Y shows the part's specs there instead.
- OPTIONS: the owned option parts as a check list (filled box = fitted), the option's model turning on the
  right with SLOTS REQUIRED and SLOTS USED, A fits / takes off. Description across the bottom on both tabs.

**Revert.** `git revert` this PR's merge commit (back to #107's layout). To keep the layout but go back to
"A fits, left / right only looks", drop the `return assembly_fit(ui, d, 1);` in assembly_input (garage.c).

## 2026-11-28: CRT pop-ups for GARAGE > ASSEMBLY and the PARTS SHOP; shop hides owned parts

**Why.** Owner, reviewing the mockup "AC[R] CRT Shop & Assembly v2" (project doc claude/crt-popup-menus.md):
PR #106's restyle was "somehow worse"; owned parts should not be listed for sale at all; ASSEMBLE should be
called ASSEMBLY; the centre and right windows swapped; highlighted headers more substantial; text larger and
readable as on a 4:3 CRT.

**Old behaviour.** ASSEMBLE: full-screen grey/navy layout, slot wheel left, the whole AC in the middle, the
part (and its turning model) on the right, specs in a red pop-over (Y). Shop: two #106 panels, BUY listed
every part on sale with the owned count, SELL listed owned parts per category folder, text at 8 units.

**New behaviour.**
- Both pages open as a pop-up window over the live 3D hangar (dimmed): grey bezel, title strip
  `RAVEN NET // ...` with COAM, green CRT with scanlines and sweep, button hints under it. Boot-up on open:
  a bright line opens across, then into the screen, then the text fades in (180 / 320 / 470 ms).
- Inside: header row, list left, details centre, 3D preview right, description from the disc across the bottom.
- ASSEMBLY (renamed everywhere): 12 slot rows; centre = the part being looked at (turning model, EQUIPPED /
  A: EQUIP, specs against the fitted part: better bright, worse orange); Y switches the centre to AC STATUS;
  right = the whole AC with the slot's wireframe.
- Shop: BUY tab by folder (11 tabs, L/R) and hides every part you own (no row, no tag; empty folder says
  NO STOCK IN THIS FOLDER); SELL = one list of all owned parts, no folders, with the sell price. Y / LB / RB
  switch BUY and SELL. No owned counts. Confirm box in the CRT.
- Chosen header / folder: solid bright green block, dark text, light border and glow, one size up.
- Text: 9-13 HUD units (of 480 lines), nothing under 9.

**Not changed.** Selling a part that is only on the AC still answers NO SPARE COPY (the spec's "equipped
parts sellable" is still to do). Back weapons you own once are hidden from BUY too, though you may hold two.
The other #106 screens (Performance, Optional Parts, Paint, Settings, ...) keep #106's look for now.

**Files.** src/platform/sdl3/garage.c (pop-up drawing, shop list/input), garage.h (pop_screen, pop_ms,
garage_over_hangar; garage_view_rect_ui returns 2 for "no AC"), main.c (hangar room drawn behind the pop-up).

**Revert.** `git revert` this PR's merge commit; nothing else depends on it (no save or replay change).

## 2026-11-28: one look for every menu; fade between screens; loading card before a fight

**Why.** Owner: the menus outside the hangar and GARAGE > ASSEMBLE looked unfinished; and going into a fight
you could see the ACs being built on the first frames.

**Old behaviour.** Settings, Controls, Updates, Save/Load, Split Screen, LAN/Online, the briefing screens, the
Arena and Mission lists, Rogue Arena's header and the garage's other pages (Parts Shop, Performance, Optional
Parts, Paint) each drew a yellow title at the top left, dark navy panels with a green-grey selection bar, and
their hints as loose text at the bottom. Screens cut straight from one to the next, and a fight's first frames
showed while the models were still being made.

**New behaviour.**
- New `src/platform/sdl3/ui_style.c/.h`: ASSEMBLE's look shared by all those screens: the tinted monitor
  glass, a grey top bezel with a breadcrumb (`SYSTEM > CONTROLS`, `GARAGE > PARTS SHOP`, `VERSUS > LAN`...)
  and AC / COAM on the right, a grey bottom bezel with the button hints and messages, steel-edged glass panes and
  the red focus row with cream text. The single-panel screens are centred.
- Changing screens (and the garage's own pages) fades in from black (0.22 s).
- Going into any fight (Arena, Rogue Arena, missions, AC Test, split screen, online) a RAVEN NET // SORTIE card
  covers the screen for 0.7 s and at least 8 frames, then fades off over 0.3 s. Offline the fight clock waits
  while the card is fully up, so nothing happens in the fight behind it; online the fight runs (the other PC
  keeps time) and only the picture is covered.
- The hangar's own XMB menu and GARAGE > ASSEMBLE are unchanged.

**To revert.** Revert the PR. Only the fade / card: remove the `ui_transition_*` block after `present:` in
`main.c` and the `ui_transition_holding` test on the fight's `ticks`. The timings are `FADE_MS`, `HOLD_MS`,
`HOLD_FRAMES` and `CARD_OUT_MS` in `ui_style.c`.

**Checked.** Builds; all test suites. Screenshots of every restyled screen and of the card with Master of Arena
imported (Linux, software GL). Not play-tested on Android / Steam Deck.

## 2026-11-28: Master of Arena specs for every part (generators too)

**Why.** Owner: use MoA as the spec base for now.

**Old behaviour.** GPS-VVA, GPS-V6, GRD-RX5, GRD-RX6 and GRD-RX7 were put back to Phantasma's lower output
(starting AC refill 129 standing / 46 moving).

**New behaviour.** They keep MoA's output from the import (6,000 / 6,000 / 6,560 / 6,800 / 7,440; starting AC refill
210 / 127): energy refills noticeably faster. Every part now uses MoA's numbers.

**To revert.** Revert the PR (restores `pp_generator_output` in `src/platform/sdl3/demo_data.c`).

**Checked.** All test suites. Not play-tested.

## 2026-11-28: timed shells fly straight and burst on a fuse (WC-GN230 / WC-IR24)

**Why.** ACG1PLUS mapped the two heavy back cannons (`docs/research/gen1-heavy-back-cannons.md`).

**Old behaviour.** Locked, the shell was aimed at the lead point and only burst on contact or at full range.

**New behaviour.** The shell always flies along the barrel; locked, it bursts after the whole ticks it takes to
reach the lead point (so a near miss still catches the target in the blast). Replay rules 13 → 14 (also covers
today's quad / caterpillar and timed-shell changes); older replays are refused.

**To revert.** Revert the PR (`timed_fuse` and `fuse` in `src/gen1/acr_gen1_battle.c` / `.h`, replay rules).

**Checked.** All test suites. No dedicated fuse test yet. Not play-tested.

## 2026-11-28: timed shells hit once (WC-IR24 / WC-GN230)

**Why.** Owner: WC-IR24 was killing ACs in 2 shots.

**Old behaviour.** A timed shell touching an AC dealt its full attack as a direct hit, then its burst's blast dealt
the full attack again (about double damage).

**New behaviour.** No contact damage or contact flinch for timed shells; the burst's blast carries the whole hit
(ACG1PLUS mapping/weapon-effects.md §3). Whether the blast uses the full attack is still marked unproven there.

**To revert.** Revert the PR (the `contact` check in `shots_step`, `src/gen1/acr_gen1_battle.c`).

**Checked.** All test suites; new test in `tests/test_gen1_battle.c` fails on the old code. Not play-tested.

## 2026-11-28: four legs and caterpillars from the ACG1PLUS mapping

**Why.** ACG1PLUS mapped quad / caterpillar movement in PP and diffed it against MoA (identical). Owner asked to
bring it over.

**Old behaviour.** Quads ground-boosted with the booster + a direction while driving, hopped instantly (no crouch)
when moving, needed a fresh press to jump, and every quad / cat landing went through the landing state (speed
zeroed, recovery animation). The quad's jump crouch refilled at the moving rate.

**New behaviour.** Original pad only: quads always crouch-jump on the booster (no ground boost; held = bunny hop);
quad / cat soft landings keep their speed with no recovery; cats never hard-land; the crouch refills at the standing
rate. Details and follow-ups: `docs/research/gen1-quad-caterpillar.md`.

**To revert.** Revert the PR; the only new state field is `acr_gen1_ac.drive_lands` (sound only).

**Checked.** All 35 test suites; new tests in `tests/test_gen1_sim.c`. Not play-tested yet.

## 2026-11-28: two-legged movement as the game runs it

**Why.** The Gen 2 chat checked its movement against the game's code in an emulator; the owner asked what was still
open on the Gen 1 side. Running Master of Arena's own two-legged movement code showed the earlier "already matches"
audit was wrong in timing and missing several rules.

**Old behaviour.** Pad read every tick. Turning stopped at once everywhere. Booster + direction from a stand jumped.
A ground boost ended in a guessed slide. Take-off and landing lengths were approximations.

**New behaviour.** `docs/feel/two-legs.md` has the full list. In short: the pad is read when a step ends; turning
while moving winds down; the ground boost starts only from a walk, carries on 6 ticks after the booster is let go,
then slides, and a re-press hops; only the booster alone jumps; take-off, air steering and landings follow the
game tick for tick. Two-legged ACs on the original pad only; four legs, caterpillars and modern controls keep
their old ground rules.

**Checked.** Game code in an emulator against the sim: 1,968 scripted runs over 48 animation sets and about
391,000 random ticks with no difference; plus a disc-free golden test in the suite (`gen1_moves`).

**Replays / online.** `ACR_REPLAY_RULES` 12 -> 13: older replays are refused, both players need this build.

**Way back.** Branch `rollback/pre-two-legs` is main before this (commit `8eec34c`). Revert pull request #90's
merge commit with `git revert -m 1 <merge>`.
## 2026-11-28: no fight frames between menus; menu A doesn't boost

**Why.** Owner: picking items in the hub sometimes flashed the last stage / test arena for a few frames and
the AC boosted (A is both menu OK and boost).

**Old behaviour.** The main loop draws the menus in a fixed order. When the hangar hub (drawn late) switched
to a screen drawn earlier (Arena, Missions, Rogue, Settings, Controls, Saves, ...), that frame fell through
into the fight: the old battle stepped with A held and was drawn and heard.

**New behaviour.** Just before the fight section, any mode that isn't the fight goes round the loop again
(`if (mode != MODE_FIGHT) continue;`). On the first fight frame after a menu, boost and fire for each player
are ignored until released once, so the A that started the fight doesn't boost.

**Revert.** Remove that `continue` line and the `latch` block / `g_was_fight` in `main.c`.

**Files.** `src/platform/sdl3/main.c`.

## 2026-11-28: point-blank shot sounds, chips on every hit

**Why.** Owner: up close, shots made no sound; ordinary gun hits never threw damage chips.

**Old behaviour.** Sounds and effects noticed a shot only if it was still flying when a frame was drawn. Up
close a round can fire and hit between two frames, so it had no fire sound, no muzzle flash and no hit flash.
Chips came only from weapons with a disc debris word (and blade waves / the line test), so most guns had none.

**New behaviour.** Every shot gets a serial (`acr_gen1_shot.serial`, from `battle.shot_serial`); `sfx.c` and
`fx.c` catch a shot that came and went unseen and play its fire sound (at the shooter), its blast, muzzle
flash and hit. Hits without a debris word now throw 3-8 small chips, count and size by the weapon's attack
(~1,000+ = full size). Presentation only: the fight itself is unchanged.

**Revert.** Drop `small_chips()` and its call in `shot_ended` (fx.c) for the chips; drop the serial checks in
`fx_update` / `update_one` (sfx.c) and the two fields for the point-blank catch.

**Files.** `src/gen1/acr_gen1_battle.{c,h}`, `src/platform/sdl3/fx.c`, `src/platform/sdl3/sfx.c`.

## 2026-11-28: splash damage

**Why.** ACG1PLUS read the blast rule off the Phantasma disc (`docs/research/mapping/weapon-effects.md` 2c,
PR #41 there); the owner asked for it here, and corrected that the shooter can be caught too.

**Old behaviour.** Model shots and timed shells only hurt what they hit directly.

**New behaviour.** WG-PB26, AW-DC/2, WC-GN230 and WC-IR24 end in the big blast (15 ticks, out to 1,262);
WG-B2180, WR-L24, AW-XC5500 and WC-01QL in the medium one (10 ticks, out to 575), on an AC, a wall or the
floor (a timed shell also when its fuse runs out). The blast grows as a shell; each AC or unit whose middle
it passes takes one hit, the shooter included: attack / 8 and impact / 4 for model shots (the whole record
for timed shells, still to be checked live), from 100 % at the centre to about 75 % at the edge. Blade waves
have no blast. Needs the re-import from the earlier passes (the shots' explosion numbers).

**Files.** `src/gen1/acr_gen1_battle.{c,h}`, `src/platform/sdl3/demo_data.c`, `src/net/acr_replay.h`
(rules 11 -> 12), `tests/test_gen1_battle.c`, `tests/test_replay.c`.

**How to switch back.** `git revert` the PR's merge commit, or clear `blast_on` in `demo_data.c`.

## 2026-11-28: hit size and lunge per legs, no air-slash waves, debris chips

**Why.** Follow-up to the blade pass below (user, 2026-11-28): go with ACG1PLUS's hit size and
per-legs lunge, drop Human PLUS waves from air slashes, keep MoA's wave arming (boost held from
before the swing still sends the wave) and MoA's air slash x 3; add debris chips.

**Old behaviour.** Every AC a 75 x 212 cylinder; one measured lunge for every body; air slashes
could send Human PLUS waves; hits cut no chips.

**New behaviour.**
- Hit cylinder (shots, blade lunge contact, air-slash aim point, bodies): two legs 100 x 225, four
  legs and caterpillars 112 x 150 (ACG1PLUS mapping/blade.md 6).
- Ground lunge: the first three ticks come from the body's own swing animation (56) root motion to
  frame 7 (default 375, light legs 390 with the hop, reverse joints 187, four legs / caterpillars
  281); the push after it is shared. No track: the measured table.
- Air slashes send no Human PLUS wave (LS-1000W's wave, the whole attack, stays).
- Debris chips: hits cut the weapon's chip count off the AC (debris word from the disc: guns 4-8,
  missiles 10, bombs 16, AW-XC65 31; blade hits 10, waves 20), tumbling triangles in the AC's
  paint that fall and fade. Grey for an unpainted player 1. Needs a **re-import** for the guns'
  counts (blade and wave chips work without one).

**Files.** `src/gen1/acr_gen1_battle.{c,h}`; `src/platform/sdl3/fx.{c,h}`, `demo_data.c`, `main.c`;
`tools/acr_import/acr_parts_moa.c`; `src/net/acr_replay.h` (rules 10 -> 11); `tests/test_gen1_battle.c`,
`tests/test_replay.c`.

**How to switch back.** `git revert` the PR's merge commit (rules back to 10: `0x7F1ABFAB`,
`0xFD43D177`). Hit size alone: `ac_radius` / `ac_height` in `acr_gen1_battle.c` to 75 / 212.

## 2026-11-28: blade and projectile pass from ACG1PLUS's Phantasma mapping

**Why.** ACG1PLUS mapped the blade (`docs/research/mapping/blade.md`, branch `mapping/blade`) and the
weapon effects (`docs/research/mapping/weapon-effects.md`, branch `mapping/weapon-effects`) on
Phantasma and listed where ACR differs. Only rules that hold on **both** discs were taken (fight rules
stay MoA's); the Phantasma-only blade differences are listed below as not done.

**Old behaviour.** A ground swing kept and moved by the AC's own speed (boosting into a slash slid on);
forward held did not lengthen the lunge; the swing stopped turning after 7 ticks; locks were only
dropped when the swing ended; the seek cone had no up/down limit; an air slash cost no energy with
boost held. Blade hits drew the energy-shot flash; the beam glowed smoothly. Model shots ended in the
flash word only; timed shells looked like any model shot; no light in flight.

**New behaviour.**
- Blade (sim): a ground swing drops the AC's own velocity (stops dead, stands after); forward held keeps
  the push for five ticks (about 695 in all, 516 without); the AC turns toward its target all through
  the swing; the press wipes every lock (and the end still does); the seek cone is +-45 degrees up /
  down around the view tilt as well as sideways; an air slash with boost held drains as a rise.
- Looks: blade hits are a 7-flash spark burst; the beam strobes on and off every tick (ground ticks
  0-20, air 0-10) inside the existing lit window and keeps the per-part colours; model shots with an
  explosion model end in a large (record 0) or medium (record 5) fireball, others in their white
  flare; timed shells (WC-GN230, WC-IR24) burst into three fireballs three ticks apart, also when the
  fuse runs out; lit shots (rockets, bazookas, WC-01QL / AW-XC5500, timed shells) glow in flight.
  The new looks need a **re-import** of the disc; older imports draw as before.

**Not done (decide / test first).** Phantasma-only: air slash attack x 4 (MoA x 3, kept), no Human
PLUS wave from an air slash, wave disarmed by boost held before the hit window. Both discs but
risky without a live test: two line tests a tick in the air slash (up to 4 hits), hit cylinder
mines / HG770 split /
dispenser falling bombs.

**Files.** `src/gen1/acr_gen1_battle.{c,h}`, `acr_gen1_sim.{c,h}`; `src/platform/sdl3/fx.{c,h}`,
`demo_data.c`; `tools/acr_import/acr_parts_moa.c`; `src/net/acr_replay.h` (rules 9 -> 10);
`tests/test_gen1_battle.c`, `tests/test_replay.c`; this file.

**How to switch back.** `git revert` the PR's merge commit. The fight's part alone: revert the
`acr_gen1_battle.c` / `acr_gen1_sim.*` hunks and set `ACR_REPLAY_RULES` and the test's `GOLDEN_*`
back to rules 9 (`0x7EC43318`, `0x5A4D00D4`).

## 2026-11-28: projectiles from the disc's shot tables, Phantasma generators

**Why.** Shots didn't look like the original (one look per weapon type, by eye) and some numbers
around them were off. Details, sources and the full comparison: `docs/feel/projectiles.md`.

**Old behaviour.** Shots drawn by HUD type (rifles a purple blob, MGs a short capsule streak, every
energy shot the same blue); one shot a trigger, no spread; dispensers and five cannons at wrong
speeds; the starting generator at MoA's 6,000 output (refill 210 standing / 127 moving).

**New behaviour.** Each weapon's own picture, tint, width, streak length (trail x speed) and trailing
glow, and its impact flash; pellets (hand guns 3, slugs 7, WA-Finger 5, WG-XW11 2) and the tables'
spread masks in the fight; dispenser and redirected-cannon speeds from their own rows; GPS-VVA /
GPS-V6 / GRD-RX5 / RX6 / RX7 at Phantasma's output (refill 129 / 46). Needs a **re-import** of the
disc for the new looks and speeds; older imports draw and play as before (except the generators).

**Files.** See the changelog table in `docs/feel/projectiles.md` (one commit per change):
`tools/acr_import/acr_parts_moa.c`, `acr_hud_moa.c`; `src/gen1/acr_gen1_battle.{c,h}`;
`src/platform/sdl3/fx.{c,h}`, `demo_data.{c,h}`, `main.c`; `src/net/acr_replay.h` (rules 8 -> 9);
`tests/test_gen1_battle.c`, `tests/test_replay.c`; docs.

**How to switch back.** Revert the one commit you want gone (`git revert <commit>`), or the PR's
merge commit for all of it (`git revert -m 1 <merge>`). Reverting anything that changes fights
(pellets/spread, generators, importer speeds) should raise `ACR_REPLAY_RULES` again.

## 2026-11-28: the original Gen 1 arena AI

**Why.** Arena opponents were far too aggressive and accurate; bottom ranks beat players easily. The
brain they used was this project's own utility AI, not the disc's.

**Old behaviour.** Every computer pilot (Arena, Rogue Arena, co-op, free battle) flew the utility brain,
tuned only by six editor sliders read back from each opponent's record. It fires on nearly every chance,
aims at where you are now and never loses track.

**New behaviour.** By default every computer pilot flies the **original brain**, a port of Project
Phantasma's arena AI with Master of Arena's extra rules as a style (docs/AI.md, "The original brain"):
behaviour scoring every 8 frames, in-fight learning, a per-opponent reaction delay, the lost-track value
that rises under fast strafing, missile dodging, pad presses like a player. Each opponent runs from its
own disc record (Phantasma: record n = opponent n = starting rank − 1). Phantasma opponents fight
Phantasma-style, Master of Arena opponents MoA-style (dice to fire, slow start, 10-20 frame shot hold in
the main arena's ranks, aiming ahead, shot dodging, desperation at low AP), changeable in
SYSTEM > SETTINGS > AI PILOTS. The utility brain is kept, unchanged, as "ACR UTILITY (HARD)".

**Important.** ACG1PLUS's AI mapping, which this port follows, is a static read of the discs' code. It
has not been seen running in a live game yet. Some gaps were filled by reading Phantasma's arena code
from the project's pp-work pack (also static, marked `[read]` in the code) and some are this port's own
choices (marked `[ours]`). See docs/AI.md.

**Files.**
- New: `src/gen1/acr_gen1_ai_orig.c` (the original brain), `tests/test_gen1_ai_orig.c` (records,
  switches, determinism, ladder test), `docs/CHANGELOG.md`.
- `src/gen1/acr_gen1_ai.{h,c}`: profile gains `brain` and the disc record `rec`; the view gains what the
  original brain needs (target position, speed, facing, reach, AP, nearest missile, incoming shots, step
  rate); `acr_gen1_ai_init` / `acr_gen1_ai_think` pick the brain; the AI setting (`acr_gen1_ai_set_options`).
  The utility brain's own code is untouched.
- `src/gen1/acr_gen1_match.c`: the match hash includes the original brain's state (online desync checks).
- `src/gen1/acr_gen1_rogue.c`: a ghost's borrowed record gets the ghost's Human PLUS.
- `src/platform/sdl3/demo_data.c`: opponents' `ai_record_pp` / `ai_record` lines are read into the profile.
- `src/platform/sdl3/settings.{h,c}`, `garage.{h,c}`, `main.c`: the SETTINGS > AI PILOTS page
  (`ai_utility`, `ai_style` in settings.toml) and applying it.
- `src/net/acr_replay.h`: `ACR_REPLAY_RULES` 7 → 8 (fights with computer pilots play out differently, so
  older replays are refused rather than played wrong); `tests/test_replay.c` golden numbers updated.
- `tests/test_gen1_ai.c`: its matches now name the utility brain (they test that brain).
- `tools/acr_import/acr_arena_pp.c`: comment only (record = rank − 1 is confirmed, not a guess).
- `src/platform/xbox/Makefile`: the new source file.
- `docs/AI.md`, `docs/ARENA.md`.

**How to switch back.**
- **One setting:** SYSTEM > SETTINGS > AI PILOTS > AI BRAIN: ACR UTILITY (HARD), or `ai_utility = 1` in
  settings.toml. Every computer pilot then flies the old brain again, exactly as before.
- **Revert:** revert this change's merge commit on main (`git revert -m 1 <merge>`). The old brain alone
  is also on branch `backup/ai-utility-brain-v1`.

**To test in the morning (owner).**
1. Arena, Phantasma ladder, a bottom opponent (rank 45-49): it should be clearly beatable and slow to
   react; strafe left and right fast in front of it and watch it lose track and turn the wrong way.
2. A top Phantasma opponent (rank 1-5): still hard, fires the moment you are lined up, never loses track.
3. A middle one (rank 20-30): about even.
4. A Master of Arena main-ladder opponent: it should shoot noticeably less, especially in the first ~4 s,
   and a little late; it dodges your shots now and then; near death it goes all-out once.
5. SETTINGS > AI PILOTS: flip AI STYLE (Phantasma / Master of Arena) on the same opponent and compare
   how often it shoots in 30 s (ACG1PLUS ai.md §6 open item 4 asks for the same count on the discs).
6. Flip AI BRAIN to ACR UTILITY (HARD): the old opponents should be back, as aggressive as before.
7. Optional, on the real discs (ai.md §8): Phantasma in DuckStation, cheat `801DBA7C 0000` keeps "lost
   track" at zero; with it the AI should stop losing you when you strafe. Tell me if it doesn't.
8. Online co-op against AI: both players need the same AI PILOTS setting, or the fight desyncs.
