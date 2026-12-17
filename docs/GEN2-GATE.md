# Gen 2 release gate (2026-11-29)

Gen 2 (Armored Core 2) test content is hidden from release builds until the
owner decides to show it. CMake option `ACR_GEN2`, **default OFF**.

With it OFF:
- AC TEST's opponent is always Gen 1: `GEN2_ON()` is 0 (main.c), so `--gen2`,
  F10 / BACK+L3, F11, F12 and the Gen 2 readouts/help lines do nothing.
- SETTINGS has no TEST OPPONENT entry (with Gen 2 ON it's its own page, the
  old AI PILOTS slot, 2026-12-03); a saved
  `gen2_test_opponent` is read as 0 (settings.c).
- Imported Gen 2 parts in `parts/<category>/gen2/` and `gen2-ai/` (the AC2
  weapons from acr-import) are skipped by the part search, catalog/shop, Rogue
  info and roster walks (demo_data.c, `gen2_hidden`).

Nothing is deleted: the Gen 2 code, tests and the importer are unchanged.
Gen 2 testing: configure with `-DACR_GEN2=ON`.

## The Gen 2 project's setup (2026-12-07, roadmap step 0)

The owner's Gen 2 roadmap (Armored Core 2's arena and stages, then Gen 2
pilots) works behind this gate:

- **Build flag:** `ACR_GEN2` above is the roadmap's `GEN2` flag. Every Gen 2
  change goes in behind it; normal builds don't change.
- **PR marking:** every Gen 2 PR has the title prefix `[Gen2]` and the GitHub
  label `gen2`. The earlier Gen 2 PRs (#64, #65, #81, #83, #85-#87, #91, #95,
  #97, #98, #100, #101, #118) carry the label too.
- **Merging:** Gen 2 PRs merge into main behind the flag; no long-running branch.
- **Changelog:** a Gen 2 PR adds its own note, `docs/changelog.d/<time>-<words>.md` with a heading starting
  `[Gen2]` (`python3 tools/changelog/changelog.py new "Title" --gen2`), and does not edit docs/CHANGELOG.md.
  See docs/changelog.d/README.md.
- **Gen 2 test app (Android):** `./gradlew assembleRelease -Pgen2` builds
  "ACR Gen 2": `ACR_GEN2` on, package `io.github.hatdagger.armoredcorer.gen2`,
  so it installs beside the normal app with its own import and saves. CI
  builds it on every push as the workflow artifact
  `armored-corer-android-gen2` (Actions > the run > Artifacts; a zip with
  the APK inside). It is **not published on any release** until the owner
  decides Gen 2 is ready for a substantial release, so its SYSTEM > SETTINGS >
  UPDATES only says to get a newer build from Actions (Updater.java). Import both discs in it (Master of
  Arena first, then Armored Core 2 with RE-IMPORT DISC).
- **Gen 2 test game (Windows, 2026-12-14):** CI's `windows-x64-gen2` row builds the PC game with `ACR_GEN2`
  on, as the workflow artifact `armored-corer-windows-x64-gen2` only (no release, no updater pack). Unzip it
  into its own new folder: it keeps its own `import` and `saves` there. Its UPDATES page refuses to update
  (`update.c`). Import both discs in it (Master of Arena first, then Armored Core 2 from SETTINGS > RE-IMPORT DISC).
- **Gen 2 test menu:** GARAGE > GEN 2 TEST, Gen 2 builds only. AC TEST with
  your AC against the Gen 2 test AC flown by the AI, whatever SETTINGS > TEST
  OPPONENT says (main.c `g_gen2_menu`). Without an Armored Core 2 import it
  says so and stays in the hub. Later steps add AC2 stages and opponents here.
  Since step 1 it starts on Armored Core 2's first arena stage (stage id 1150);
  BACK + D-pad LEFT (F7) goes through the eight (1150-1157), then the open
  floor (docs/research/gen2-stages.md).
- **Gen 2 AI opponents (2026-12-07, roadmap step 2):** acr-import assembles AC2
  ACs from shop parts (`gen2/ac2/acs.toml` lists them). SETTINGS > TEST
  OPPONENT > GEN 2 OPPONENT picks the one GEN 2 TEST fights; it moves, drains,
  overheats and takes hits by its own parts and fires its own AC2 weapons:
  arm weapon, laser blade and back units (since round 2), and the AI
  overboosts (main.c, `acr_gen2_link_ai_overboost`). The AC2 weapons only the
  AI uses are in `parts/hand/gen2-ai/`, `parts/blade/gen2-ai/` and
  `parts/back/gen2-ai/`: found by the part search with the flag on, never
  listed in a shop or garage. Blades and back units borrow how they fly and
  look from a Gen 1 part of the same kind (`behave_as`, demo_data.c).
- **AC2 arena Ravens (2026-12-07, roadmap step 3):** acr-import also builds the arena's Ravens from AC2's rank table
  and their records (`gen2/ac2/arena`, after the test builds in `acs.toml`; docs/research/gen2-arena.md), each with
  its own pilot for ACR's AI builder (`ai.toml`). In GEN 2 TEST, BACK + RB / BACK + X (`]` / `[`) step through the
  opponents.
- **AC2 ARENA (2026-12-07, roadmap step 4):** GARAGE > AC2 ARENA (or the ARENA list's last row): your Gen 1 AC
  climbs Armored Core 2's ladder from rank 50, on the arena screens the other ladders use, with AC2's rules (the
  rank just above only, a win swaps places, first win pays prize x 100, no rematches). Arena number 10
  (`ACR_GEN1_ARENA_AC2`); its opponents come from `gen2/ac2/arena` (arena.c `ac2_add_foes`) and fight as GEN 2
  TEST's opponent (main.c `g_gen2_arena`). One player only for now. Without `ACR_GEN2` it has no opponents and
  doesn't show.
- **AC2 ARENA screens (2026-12-17):** the AC2 ARENA's ranking board, profile, challenge and result screens are
  drawn in AC2's own layout, colours and words (arena_ac2_screens.inc; docs/research/gen2-arena-screens.md).
- **Finished opponents (2026-12-07, roadmap step 2, part 3):** every leg type animates (heavy reverse joint, four
  legs, caterpillar, hover), weapon arms fire their own gun (`parts/arms/gen2-ai`, build.toml `arms_part`; main.c
  `gen2_opponent_parts`), shields are drawn, back cannons fold up unless picked (gen2_ac.c, build.toml
  `fold_back_l/_r`) and rank 13 Stoic is built (docs/research/gen2-models.md).
- **Gen 2 pilot (2026-12-14, Phase B step B1):** in GEN 2 TEST you fly an AC2 AC yourself: SYSTEM > SETTINGS >
  TEST OPPONENT > GEN 2 PILOT picks it: GEN 2 GARAGE AC (the standard: the AC built in GEN 2 GARAGE, else the
  test AC), YOUR AC (your Gen 1 garage AC), or any AC2 AC of the import's list. It moves, fights,
  takes hits and heats by its AC2 build (main.c `g_g2p`, `gen2_pilot_*`), with AC2's default pad layout (ACR's
  CLASSIC plus R3 = OVER BOOST, from SLUS_200.14 0x25c190) and an AC2-style HUD (battle_hud.h `gen2`). One
  player, offline.
- **GEN 2 GARAGE (2026-12-14, Phase B step B2):** GARAGE > GEN 2 GARAGE: build an AC from all 202 of Armored Core
  2's shop parts by AC2's fitting rules (legs and core weight, energy, option slots, booster, weapon arms, two-slot
  back units; docs/research/gen2-garage.md), store and load four ACs, a shop with its own credits, and a test switch
  (every part free, on at first). Its save is `gen2-garage.toml` in the save folder, never a Gen 1 save. The AC is
  built (ac.glb, gait.toml, build.toml, as GEN 2 TEST's) into `gen2/garage-ac/` in the game's own folder;
  `gen2_garage_active_dir()` gives it to GEN 2 TEST's pilot. Needs an AC2 import from this build or later (acr-import
  now writes `gen2/ac2/shop.toml` and `gen2/ac2/src/`, ~110 MB).
- **Split screen VERSUS with Gen 2 ACs (2026-12-17, Phase B step B4):** MULTIPLAYER > SPLIT SCREEN, then VERSUS as
  usual. Each player has their own GEN 2 GARAGE now (player 2's save `gen2-garage-p2.toml`, their AC in
  `gen2/garage-ac-p2/`; open it from player 2's hub). Its AC DATA page has **VERSUS AC: GEN 2 / GEN 1**: GEN 2 (the
  standard once that player has a Gen 2 garage) flies their Gen 2 garage AC in the fight, by AC2's rules, buttons
  (R3 OVER BOOST, L3 with DUAL ANALOG; F12 for player 1 on the keyboard), AC2 HUD in their pane, and AC2's VS
  rates (x3.6 damage, x2.6 hit heat; `acr_gen2_body.h`). GEN 1, or no Gen 2 garage: their Gen 1 garage AC. So
  Gen 2 vs Gen 2, Gen 2 vs Gen 1 (unbalanced on purpose) and Gen 1 vs Gen 1 all work. The VERSUS picker's stages add
  Armored Core 2's fourteen VS mode stages (AC2DATA.BIN 170-183 = stage ids 1170-1183, `stage_list.c`; acr-import
  writes them, so RE-IMPORT the AC2 disc). main.c: `g_g2p[2]` (one Gen 2 pilot per fighter), `gen2_pilot_*(who)`,
  the `hub2_vs_go` launch; `GEN2_ON()` (GEN 2 TEST's opponent) is off in a split screen versus. Online: not yet
  (Phase B step B5).
- **AC2 ARENA as a Gen 2 pilot (2026-12-17, Phase B step B3):** in the AC2 ARENA you fly your GEN 2 GARAGE AC (the
  test AC before the Gen 2 garage is first opened) whenever GEN 2 PILOT is anything but YOUR AC; YOUR AC keeps the
  old cross-generation fight in your Gen 1 AC. Flown as GEN 2 TEST's pilot (AC2 buttons, R3 OVER BOOST, its own
  weapons, AP, FCS, AC2 HUD) against each Raven on AC2's own arena AI. An AC that fails AC2's garage check can't
  sortie (the arena says why); your Gen 1 build's checks don't count there. Prize money (x 100, first win only, AC2's
  cap 9,999,999) goes into the Gen 2 garage's credits (`gen2_garage_pay`), not your Gen 1 credits, and the AC2
  ladder's header shows them. The ladder standings stay in the arena save beside the other ladders. arena.c
  `arena_set_gen2_pilot`, `GEN2_GARAGE_INDEX` (gen2_ac.h) marks fighter 0; main.c `GEN2_PILOT_ON()`.
- **Switching it on for everyone:** only after the roadmap's readiness
  checklist is signed off by the owner.

Revert: remove the `ACR_GEN2` option in CMakeLists.txt and the `ACR_GEN2`
checks in main.c, settings.c and demo_data.c (or just default the option ON).
