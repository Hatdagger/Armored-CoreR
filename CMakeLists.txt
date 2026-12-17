cmake_minimum_required(VERSION 3.20)
project(ArmoredCoreR C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(ACR_BUILD_GAME "Build the SDL3 window shell (downloads SDL3)" ON)
# OpenGL ES renderer (src/render/acr_render_gles.c) instead of OpenGL 2.1:
# always on Android; on a PC it is for testing the GLES path.
if(ANDROID)
    set(ACR_RENDER_GLES ON CACHE BOOL "" FORCE)
endif()
# Release gate: Gen 2 content (the AC2 test AC, AC2 hand weapons such as the
# rifle) stays out of the game unless this is ON. Gen 2 testing: -DACR_GEN2=ON.
option(ACR_GEN2 "Include Gen 2 (Armored Core 2) test content: test AC, AC2 weapons" OFF)
option(ACR_RENDER_GLES "Draw with OpenGL ES (Android) instead of OpenGL 2.1" OFF)

if(MSVC)
    add_compile_options(/W4 /D_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core: no operating-system calls, so it ports to the Xbox (nxdk) unchanged.
add_library(acr_core STATIC
    src/core/acr_clock.c
    src/core/acr_pools.c
    src/core/acr_stick.c)
target_include_directories(acr_core PUBLIC src/core)

# Gen 1 (Armored Core, Project Phantasma, Master of Arena) rules.
add_library(acr_gen1 STATIC
    src/gen1/acr_gen1_compile.c
    src/gen1/acr_gen1_fit.c
    src/gen1/acr_gen1_anim.c
    src/gen1/acr_gen1_sim.c
    src/gen1/acr_gen1_pose.c
    src/gen1/acr_gen1_battle.c
    src/gen1/acr_gen1_mission.c
    src/gen1/acr_gen1_gimmick.c
    src/gen1/acr_gen1_missions.c
    src/gen1/acr_gen1_faction.c
    src/gen1/acr_gen1_moa_flow.c
    src/gen1/acr_gen1_story.c
    src/gen1/acr_gen1_garage.c
    src/gen1/acr_gen1_perf.c
    src/gen1/acr_gen1_ai.c src/gen1/acr_gen1_ai_orig.c src/gen1/acr_gen1_pilot.c
    src/gen1/acr_gen1_trainer.c src/gen1/acr_gen1_profile.c
    src/gen1/acr_gen1_career.c
    src/gen1/acr_gen1_stage.c
    src/gen1/acr_gen1_rogue.c
    src/gen1/acr_gen1_coop.c
    src/gen1/acr_gen1_boon.c
    src/gen1/acr_gen1_rogue_mod.c
    src/gen1/acr_gen1_arena.c
    src/gen1/acr_gen1_season.c
    src/gen1/acr_gen1_community.c
    src/gen1/acr_gen1_rank.c src/gen1/acr_gen1_rank_news.c
    src/gen1/acr_gen1_match.c
    src/gen1/acr_gen1_mspec.c
    src/gen1/acr_gen1_custom.c
    src/gen1/acr_gen1_challenge.c
    src/gen1/acr_gen1_roster.c
    src/gen1/acr_gen1_roster_data.c
    src/gen1/acr_gen1_eac.c
    ${CMAKE_CURRENT_BINARY_DIR}/acr_gen1_mspec_data.c)
target_include_directories(acr_gen1 PUBLIC src/gen1)
# The mission specs (data/missions/): built into the program.
file(GLOB_RECURSE ACR_MISSION_SPECS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/missions/*.json
     ${CMAKE_CURRENT_SOURCE_DIR}/data/missions/*.toml)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/acr_gen1_mspec_data.c
    COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_CURRENT_SOURCE_DIR}/data/missions
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/acr_gen1_mspec_data.c -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_specs.cmake
    DEPENDS ${ACR_MISSION_SPECS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_specs.cmake
    COMMENT "Building the mission specs in")

# Gen 2 (Armored Core 2, Another Age) rules. Floats, as the game, with the
# PS2's rounding done by hand (src/gen2/acr_gen2_fp.h), so every machine
# computes the same bits.
add_library(acr_gen2 STATIC
    src/gen2/acr_gen2_compile.c
    src/gen2/acr_gen2_move.c
    src/gen2/acr_gen2_ai.c)
target_include_directories(acr_gen2 PUBLIC src/gen2)
if(MSVC)
    target_compile_options(acr_gen2 PRIVATE /fp:precise)
else()
    target_compile_options(acr_gen2 PRIVATE -ffp-contract=off)
    target_link_libraries(acr_gen2 PUBLIC m)
endif()

# Netplay: rollback over any packet link (no sockets in here, so it ports
# to the Xbox's System Link later).
add_library(acr_net STATIC src/net/acr_rollback.c src/net/acr_msg.c src/net/acr_invite.c src/net/acr_brief.c src/net/acr_brief_words.c src/net/acr_upnp.c
            src/net/acr_emblem_wire.c)
target_include_directories(acr_net PUBLIC src/net)
target_link_libraries(acr_net PUBLIC acr_gen1)
target_link_libraries(acr_gen1 PUBLIC acr_core)

# Renderer: CPU lighting (PS1-style) and an OpenGL 2.1 back end loaded at
# run time, so nothing links against a GL library.
add_library(acr_light STATIC src/render/acr_light.c)
target_include_directories(acr_light PUBLIC src/render)

# Models: PNG reader, skeletons, joint animations, OBJ/MTL (no OS calls).
add_library(acr_model STATIC src/model/acr_png.c src/model/acr_model.c src/model/acr_aim.c)
target_include_directories(acr_model PUBLIC src/model)
if(NOT MSVC)
    target_link_libraries(acr_model PUBLIC m)
endif()

# Disc importer.
add_library(acr_import_lib STATIC
    tools/acr_import/acr_disc.c
    tools/acr_import/acr_import.c
    tools/acr_import/acr_ac1_ranking.c
    tools/acr_import/acr_parts_moa.c
    tools/acr_import/acr_motion_moa.c
    tools/acr_import/acr_models_moa.c
    tools/acr_import/acr_models_ac2.c
    tools/acr_import/acr_sfx_ac2.c
    tools/acr_import/acr_stages_ac2.c
    tools/acr_import/acr_missions_ac2.c
    tools/acr_import/acr_arena_ac2.c
    tools/acr_import/acr_fx_ac2.c
    tools/acr_import/acr_stages_moa.c
    tools/acr_import/acr_units_moa.c
    tools/acr_import/acr_enemy_ac_moa.c
    tools/acr_import/acr_hud_moa.c
    tools/acr_import/acr_sfx_moa.c
    tools/acr_import/acr_arena_moa.c
    tools/acr_import/acr_arena_pp.c
    tools/acr_import/acr_missions_moa.c
    tools/acr_import/acr_moa_region.c
    tools/acr_import/acr_kitbash.c
    tools/acr_import/acr_deflate.c
    ${CMAKE_CURRENT_BINARY_DIR}/acr_kitbash_data.c)
target_include_directories(acr_import_lib PUBLIC tools/acr_import)
target_link_libraries(acr_import_lib PUBLIC acr_gen1)
# [Gen2] acr_inflate_zlib reads the garage's compressed disc copies (gen2/ac2/src)
target_link_libraries(acr_import_lib PUBLIC acr_model)
if(NOT MSVC)
    target_link_libraries(acr_import_lib PUBLIC m)
endif()
# Armored-CoreR's own maps (data/maps/acr/*.toml, built from the disc maps' tiles at import time).
file(GLOB ACR_MAP_RECIPES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/maps/acr/*.toml)
add_custom_command(
    OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/acr_kitbash_data.c
    COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_CURRENT_SOURCE_DIR}/data/maps/acr -DSYM=acr_kitbash_files
            -DCOUNT=acr_kitbash_file_count
            -DOUT=${CMAKE_CURRENT_BINARY_DIR}/acr_kitbash_data.c -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_specs.cmake
    DEPENDS ${ACR_MAP_RECIPES} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_specs.cmake
    COMMENT "Building the map recipes in")
add_executable(acr-import tools/acr_import/main.c)
add_executable(acr-kitbash tools/maps/acr_kitbash_main.c)
target_link_libraries(acr-kitbash PRIVATE acr_import_lib)
target_link_libraries(acr-import PRIVATE acr_import_lib)

enable_testing()
add_executable(test_core tests/test_core.c)
target_link_libraries(test_core PRIVATE acr_core)
add_test(NAME core COMMAND test_core)
add_executable(test_stick tests/test_stick.c)
target_link_libraries(test_stick PRIVATE acr_core)
if(NOT MSVC)
    target_link_libraries(test_stick PRIVATE m)
endif()
add_test(NAME stick COMMAND test_stick)
add_executable(test_battle_warn tests/test_battle_warn.c src/platform/sdl3/battle_warn.c)
add_test(NAME battle_warn COMMAND test_battle_warn)
add_executable(test_rumble tests/test_rumble.c src/platform/sdl3/rumble.c)
add_test(NAME rumble COMMAND test_rumble)
add_executable(test_hud_look tests/test_hud_look.c src/platform/sdl3/hud_look.c)
if(NOT MSVC)
    target_link_libraries(test_hud_look PRIVATE m)
endif()
add_test(NAME hud_look COMMAND test_hud_look)
add_executable(test_mouse_aim tests/test_mouse_aim.c src/platform/sdl3/mouse_aim.c)
target_include_directories(test_mouse_aim PRIVATE src/platform/sdl3)
if(NOT MSVC)
    target_link_libraries(test_mouse_aim PRIVATE m)
endif()
add_test(NAME mouse_aim COMMAND test_mouse_aim)
add_executable(test_access tests/test_access.c src/render/acr_vision.c src/platform/sdl3/aim_assist.c)
add_test(NAME access COMMAND test_access)
add_executable(test_gen1 tests/test_gen1.c)
target_link_libraries(test_gen1 PRIVATE acr_gen1)
add_test(NAME gen1 COMMAND test_gen1)
add_executable(test_gen2_move tests/test_gen2_move.c)
target_link_libraries(test_gen2_move PRIVATE acr_gen2)
add_test(NAME gen2_move COMMAND test_gen2_move)
# [Gen2] AC2's arena AI on a made-up pilot (the routines are checked against
# the game by tools/gen2/emu_ai.py).
add_executable(test_gen2_ai tests/test_gen2_ai.c)
target_link_libraries(test_gen2_ai PRIVATE acr_gen2)
if(NOT MSVC)
    target_link_libraries(test_gen2_ai PRIVATE m)
endif()
add_test(NAME gen2_ai COMMAND test_gen2_ai)
# Gen 2 body in the Gen 1 battle (units, axes, stage).
add_library(acr_gen2_link STATIC src/gen2/acr_gen2_link.c src/gen2/acr_gen2_body.c src/gen2/acr_gen2_acfile.c
            src/gen2/acr_gen2_fcs.c src/gen2/acr_gen2_garage.c
            src/gen2/acr_gen2_ai_link.c src/gen2/acr_gen2_vs.c src/gen2/acr_gen2_ext.c src/gen2/acr_gen2_missions.c
            src/gen2/acr_gen2_mrules.c)
target_link_libraries(acr_gen2_link PUBLIC acr_gen2 acr_gen1)
# [Gen2] Online versus runs these floats on both PCs (acr_gen2_vs.h): no
# fused multiply-adds, so an ARM handheld and an x64 PC get the same bits.
if(MSVC)
    target_compile_options(acr_gen2_link PRIVATE /fp:precise)
else()
    target_compile_options(acr_gen2_link PRIVATE -ffp-contract=off)
endif()
# [Gen2] Online versus with Gen 2 ACs: AC2 bodies in rollback (Phase B step B5).
add_executable(test_gen2_vs tests/test_gen2_vs.c)
target_link_libraries(test_gen2_vs PRIVATE acr_gen2_link acr_net)
if(NOT MSVC)
    target_link_libraries(test_gen2_vs PRIVATE m)
endif()
add_test(NAME gen2_vs COMMAND test_gen2_vs)
# [Gen2] AC2's own arena AI flying a Gen 2 body in the battle (feel pass).
add_executable(test_gen2_ai_link tests/test_gen2_ai_link.c)
target_link_libraries(test_gen2_ai_link PRIVATE acr_gen2_link)
if(NOT MSVC)
    target_link_libraries(test_gen2_ai_link PRIVATE m)
endif()
add_test(NAME gen2_ai_link COMMAND test_gen2_ai_link)
add_executable(test_gen2_link tests/test_gen2_link.c)
target_link_libraries(test_gen2_link PRIVATE acr_gen2_link)
add_test(NAME gen2_link COMMAND test_gen2_link)
add_executable(test_gen2_acfile tests/test_gen2_acfile.c)
target_link_libraries(test_gen2_acfile PRIVATE acr_gen2_link)
add_test(NAME gen2_acfile COMMAND test_gen2_acfile ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/gen2)
# [Gen2] B2: the Gen 2 garage and shop (AC2's fitting rules, the Gen 2 save file).
add_executable(test_gen2_garage tests/test_gen2_garage.c)
target_link_libraries(test_gen2_garage PRIVATE acr_gen2_link)
add_test(NAME gen2_garage COMMAND test_gen2_garage)
# [Gen2] AC2's FCS (lock range, box, lock time) on a Gen 2 opponent's weapons.
add_executable(test_gen2_fcs tests/test_gen2_fcs.c)
target_link_libraries(test_gen2_fcs PRIVATE acr_gen2_link)
add_test(NAME gen2_fcs COMMAND test_gen2_fcs)
# [Gen2] AC2's weapon effects: curves and flipbook pictures (fx_gen2.c without the renderer).
add_executable(test_fx_gen2 tests/test_fx_gen2.c src/platform/sdl3/fx_gen2.c)
target_compile_definitions(test_fx_gen2 PRIVATE FX_GEN2_PURE=1)
if(NOT MSVC)
    target_link_libraries(test_fx_gen2 PRIVATE m)
endif()
add_test(NAME fx_gen2 COMMAND test_fx_gen2)
# [Gen2] The AC2 arena roster reader (roadmap step 3), on made-up records.
add_executable(test_gen2_arena tests/test_gen2_arena.c)
target_link_libraries(test_gen2_arena PRIVATE acr_import_lib)
add_test(NAME gen2_arena COMMAND test_gen2_arena)
# [Gen2] AC2's story missions: the game's reader of the import (its own line: fewer merge clashes).
target_sources(acr_gen2_link PRIVATE src/gen2/acr_gen2_missions.c)
# [Gen2] AC2's story missions: the list, briefings, placements, radio (made-up data).
add_executable(test_gen2_missions tests/test_gen2_missions.c)
target_link_libraries(test_gen2_missions PRIVATE acr_import_lib acr_gen2_link)
add_test(NAME gen2_missions COMMAND test_gen2_missions)
# [Gen2] AC2's first story missions' rules (waves, wakes, radio, win and loss).
add_executable(test_gen2_mrules tests/test_gen2_mrules.c)
target_link_libraries(test_gen2_mrules PRIVATE acr_gen2_link)
add_test(NAME gen2_mrules COMMAND test_gen2_mrules)
add_executable(test_gen1_fit tests/test_gen1_fit.c)
target_link_libraries(test_gen1_fit PRIVATE acr_gen1)
add_test(NAME gen1_fit COMMAND test_gen1_fit)
add_executable(test_gen1_perf tests/test_gen1_perf.c)
target_link_libraries(test_gen1_perf PRIVATE acr_gen1)
add_test(NAME gen1_perf COMMAND test_gen1_perf)
add_executable(test_gen1_anim tests/test_gen1_anim.c)
target_link_libraries(test_gen1_anim PRIVATE acr_gen1)
add_test(NAME gen1_anim COMMAND test_gen1_anim)
add_executable(test_gen1_sim tests/test_gen1_sim.c)
target_link_libraries(test_gen1_sim PRIVATE acr_gen1)
add_test(NAME gen1_sim COMMAND test_gen1_sim)

# Prints the Gen 1 sim's moves for a pad script, in the columns of the
# emulated game's trace (tools/gen1/emu_move.py; docs/feel/two-legs.md).
add_executable(acr_gen1_trace tools/gen1/acr_gen1_trace.c)
target_link_libraries(acr_gen1_trace PRIVATE acr_gen1)
# The sim against what Master of Arena's own movement code does with a
# made-up animation set (tests/data/gen1_moves/README.md): no disc needed.
add_test(NAME gen1_moves COMMAND acr_gen1_trace --check
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/gen1_moves/made-up-set.toml
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/gen1_moves/golden.txt)
add_executable(test_gen1_pose tests/test_gen1_pose.c)
target_link_libraries(test_gen1_pose PRIVATE acr_gen1)
add_test(NAME gen1_pose COMMAND test_gen1_pose)
add_executable(test_gen1_battle tests/test_gen1_battle.c src/platform/sdl3/aim_assist.c)
target_include_directories(test_gen1_battle PRIVATE src/platform/sdl3)
target_link_libraries(test_gen1_battle PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_battle PRIVATE m)
endif()
add_test(NAME gen1_battle COMMAND test_gen1_battle)
add_executable(test_gen1_units tests/test_gen1_units.c)
target_link_libraries(test_gen1_units PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_units PRIVATE m)
endif()
add_test(NAME gen1_units COMMAND test_gen1_units)
add_executable(test_gen1_ours tests/test_gen1_ours.c)
target_link_libraries(test_gen1_ours PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_ours PRIVATE m)
endif()
add_test(NAME gen1_ours COMMAND test_gen1_ours)
add_executable(test_gen1_eac tests/test_gen1_eac.c)
target_link_libraries(test_gen1_eac PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_eac PRIVATE m)
endif()
add_test(NAME gen1_eac COMMAND test_gen1_eac)
add_executable(acr-mspec-check tools/missions/acr_mspec_check.c)
target_link_libraries(acr-mspec-check PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(acr-mspec-check PRIVATE m)
endif()
add_test(NAME mspec_check COMMAND acr-mspec-check moa)
add_executable(test_gen1_mspec tests/test_gen1_mspec.c)
target_link_libraries(test_gen1_mspec PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_mspec PRIVATE m)
endif()
add_test(NAME gen1_mspec COMMAND test_gen1_mspec)
add_executable(test_gen1_stage tests/test_gen1_stage.c)
target_link_libraries(test_gen1_stage PRIVATE acr_gen1)
add_test(NAME gen1_stage COMMAND test_gen1_stage)
# The computer pilots' look ahead: would a shot fired now meet the stage?
add_executable(test_gen1_shot_path tests/test_gen1_shot_path.c)
target_link_libraries(test_gen1_shot_path PRIVATE acr_gen1)
if(NOT MSVC)
    target_link_libraries(test_gen1_shot_path PRIVATE m)
endif()
add_test(NAME gen1_shot_path COMMAND test_gen1_shot_path)
# Maps made in Tinkercad (tools/maps, docs/MAPS.md): needs Python 3 for the converter.
add_executable(test_kitbash tests/test_kitbash.c)
target_link_libraries(test_kitbash PRIVATE acr_import_lib)
add_test(NAME kitbash COMMAND test_kitbash ${CMAKE_CURRENT_BINARY_DIR}/kitbash-test)
add_executable(test_custom_stage tests/test_custom_stage.c)
target_link_libraries(test_custom_stage PRIVATE acr_gen1 acr_model)
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME custom_stage COMMAND ${CMAKE_COMMAND} -DPY=${Python3_EXECUTABLE}
             -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DBIN=${CMAKE_CURRENT_BINARY_DIR}
             -DTEST=$<TARGET_FILE:test_custom_stage> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/custom_stage.cmake)
endif()
add_executable(test_gen1_community tests/test_gen1_community.c)
target_link_libraries(test_gen1_community PRIVATE acr_gen1)
add_test(NAME gen1_community COMMAND test_gen1_community ${CMAKE_CURRENT_SOURCE_DIR}/relay/fixtures/arena-entry.txt)
add_executable(test_gen1_rank tests/test_gen1_rank.c)
target_link_libraries(test_gen1_rank PRIVATE acr_gen1)
add_test(NAME gen1_rank COMMAND test_gen1_rank)
add_executable(test_gen1_challenge tests/test_gen1_challenge.c)
target_link_libraries(test_gen1_challenge PRIVATE acr_gen1)
add_test(NAME gen1_challenge COMMAND test_gen1_challenge)
add_executable(test_gen1_garage tests/test_gen1_garage.c)
target_link_libraries(test_gen1_garage PRIVATE acr_gen1)
add_test(NAME gen1_garage COMMAND test_gen1_garage)
add_executable(test_gen1_ai tests/test_gen1_ai.c)
target_link_libraries(test_gen1_ai PRIVATE acr_gen1)
add_test(NAME gen1_ai COMMAND test_gen1_ai)
add_executable(test_gen1_pilot tests/test_gen1_pilot.c)
target_link_libraries(test_gen1_pilot PRIVATE acr_gen1)
add_test(NAME gen1_pilot COMMAND test_gen1_pilot)
add_executable(test_gen1_trainer tests/test_gen1_trainer.c)
target_link_libraries(test_gen1_trainer PRIVATE acr_gen1)
add_test(NAME gen1_trainer COMMAND test_gen1_trainer)
add_executable(test_gen1_profile tests/test_gen1_profile.c)
target_link_libraries(test_gen1_profile PRIVATE acr_gen1)
add_test(NAME gen1_profile COMMAND test_gen1_profile)
add_executable(test_gen1_career tests/test_gen1_career.c)
target_link_libraries(test_gen1_career PRIVATE acr_gen1)
add_test(NAME gen1_career COMMAND test_gen1_career)
add_executable(test_gen1_ai_orig tests/test_gen1_ai_orig.c)
target_link_libraries(test_gen1_ai_orig PRIVATE acr_gen1)
add_test(NAME gen1_ai_orig COMMAND test_gen1_ai_orig ${CMAKE_CURRENT_BINARY_DIR}/ai-ladder-results.txt)
add_executable(test_gen1_rogue tests/test_gen1_rogue.c)
target_link_libraries(test_gen1_rogue PRIVATE acr_gen1)
add_test(NAME gen1_rogue COMMAND test_gen1_rogue)
add_executable(test_fight_replay tests/test_fight_replay.c src/platform/sdl3/fight_replay.c)
target_include_directories(test_fight_replay PRIVATE src/platform/sdl3)
target_link_libraries(test_fight_replay PRIVATE acr_gen1)
add_test(NAME fight_replay COMMAND test_fight_replay)
add_executable(test_photo_filter tests/test_photo_filter.c src/platform/sdl3/photo_filter.c)
target_include_directories(test_photo_filter PRIVATE src/platform/sdl3)
if(NOT MSVC)
    target_link_libraries(test_photo_filter PRIVATE m)
endif()
add_test(NAME photo_filter COMMAND test_photo_filter)
add_executable(test_gen1_coop tests/test_gen1_coop.c)
target_link_libraries(test_gen1_coop PRIVATE acr_gen1)
add_test(NAME gen1_coop COMMAND test_gen1_coop)
add_executable(test_gen1_follow tests/test_gen1_follow.c)
target_link_libraries(test_gen1_follow PRIVATE acr_gen1)
add_test(NAME gen1_follow COMMAND test_gen1_follow)
add_executable(test_gen1_arena tests/test_gen1_arena.c)
target_link_libraries(test_gen1_arena PRIVATE acr_gen1)
add_test(NAME gen1_arena COMMAND test_gen1_arena)
add_executable(test_gen1_season tests/test_gen1_season.c)
target_link_libraries(test_gen1_season PRIVATE acr_gen1)
add_test(NAME gen1_season COMMAND test_gen1_season)
add_executable(test_gen1_missions tests/test_gen1_missions.c)
target_link_libraries(test_gen1_missions PRIVATE acr_gen1)
add_test(NAME gen1_missions COMMAND test_gen1_missions)
add_executable(test_gen1_moa_flow tests/test_gen1_moa_flow.c)
target_link_libraries(test_gen1_moa_flow PRIVATE acr_gen1)
add_test(NAME gen1_moa_flow COMMAND test_gen1_moa_flow)
add_executable(test_gen1_story tests/test_gen1_story.c)
target_link_libraries(test_gen1_story PRIVATE acr_gen1)
add_test(NAME gen1_story COMMAND test_gen1_story)
add_executable(test_gen1_gimmick tests/test_gen1_gimmick.c)
target_link_libraries(test_gen1_gimmick PRIVATE acr_gen1)
add_test(NAME gen1_gimmick COMMAND test_gen1_gimmick)
add_executable(test_rollback tests/test_rollback.c)
target_link_libraries(test_rollback PRIVATE acr_net)
add_test(NAME rollback COMMAND test_rollback)
add_executable(test_brief tests/test_brief.c)
target_link_libraries(test_brief PRIVATE acr_net)
add_test(NAME brief COMMAND test_brief)
add_executable(test_msg tests/test_msg.c)
target_link_libraries(test_msg PRIVATE acr_net)
add_test(NAME msg COMMAND test_msg)
# Emblems over the network (2026-12-15): packing and unpacking players' emblems.
add_executable(test_emblem_wire tests/test_emblem_wire.c)
target_link_libraries(test_emblem_wire PRIVATE acr_net)
add_test(NAME emblem_wire COMMAND test_emblem_wire)
add_executable(test_invite tests/test_invite.c)
target_link_libraries(test_invite PRIVATE acr_net)
add_test(NAME invite COMMAND test_invite)
add_executable(test_upnp tests/test_upnp.c)
target_link_libraries(test_upnp PRIVATE acr_net)
add_test(NAME upnp COMMAND test_upnp)
# The router talk itself (plain sockets): against a fake router on this PC.
add_library(acr_upnp_io STATIC src/platform/sdl3/net_upnp.c)
target_include_directories(acr_upnp_io PUBLIC src/platform/sdl3)
target_link_libraries(acr_upnp_io PUBLIC acr_net)
if(WIN32)
    target_link_libraries(acr_upnp_io PUBLIC ws2_32)
else()
    add_executable(test_upnp_io tests/test_upnp_io.c)
    target_link_libraries(test_upnp_io PRIVATE acr_upnp_io)
    add_test(NAME upnp_io COMMAND test_upnp_io)
endif()
add_executable(test_light tests/test_light.c)
target_link_libraries(test_light PRIVATE acr_light)
add_test(NAME light COMMAND test_light)
# Replays: a fight saved as its pads and played back through the same rules
# (docs/REPLAYS.md). Part of acr_net.
target_sources(acr_net PRIVATE src/net/acr_replay.c)
add_executable(test_replay tests/test_replay.c)
target_link_libraries(test_replay PRIVATE acr_net)
add_test(NAME replay COMMAND test_replay)
# Damaged input (2026-12-17 audit): packets, shared missions, lists and saves
# with random damage must never crash, overrun or hang their readers. Not on
# Windows (it lists folders with dirent and uses alarm()).
if(UNIX)
    add_executable(test_damaged_input tests/test_damaged_input.c)
    target_link_libraries(test_damaged_input PRIVATE acr_net)
    add_test(NAME damaged_input COMMAND test_damaged_input ${CMAKE_CURRENT_SOURCE_DIR})
endif()
add_executable(test_models tests/test_models.c)
target_link_libraries(test_models PRIVATE acr_import_lib)
add_test(NAME models COMMAND test_models ${CMAKE_CURRENT_BINARY_DIR}/test_models.png)
# Lockstep netplay for LAN: 2 to 4 machines (docs/LOCKSTEP.md). Part of acr_net.
target_sources(acr_net PRIVATE src/net/acr_lockstep.c)
add_executable(test_lockstep tests/test_lockstep.c)
target_link_libraries(test_lockstep PRIVATE acr_net)
add_test(NAME lockstep COMMAND test_lockstep)
# Host-run netplay for big matches: up to 16 machines (docs/BIG-MATCHES.md). Part of acr_net.
target_sources(acr_net PRIVATE src/net/acr_hostrun.c)
add_executable(test_hostrun tests/test_hostrun.c)
target_link_libraries(test_hostrun PRIVATE acr_net)
add_test(NAME hostrun COMMAND test_hostrun)
add_executable(test_model tests/test_model.c)
target_link_libraries(test_model PRIVATE acr_model acr_import_lib)
add_test(NAME model COMMAND test_model ${CMAKE_CURRENT_BINARY_DIR}/test_model.png)
add_executable(test_import tests/test_import.c)
target_link_libraries(test_import PRIVATE acr_import_lib)
add_test(NAME import COMMAND test_import ${CMAKE_CURRENT_BINARY_DIR}/test_import_work)
add_executable(test_moa_region tests/test_moa_region.c)
target_link_libraries(test_moa_region PRIVATE acr_import_lib)
add_test(NAME moa_region COMMAND test_moa_region)
add_executable(test_ac2_model tests/test_ac2_model.c)
target_link_libraries(test_ac2_model PRIVATE acr_import_lib)
add_test(NAME ac2_model COMMAND test_ac2_model)
# [Gen2] the AC2 import's zlib/PNG compressor, read back by the game's inflate
add_executable(test_gen2_deflate tests/test_gen2_deflate.c)
target_link_libraries(test_gen2_deflate PRIVATE acr_import_lib acr_model)
add_test(NAME gen2_deflate COMMAND test_gen2_deflate)
# [Gen2] the whole AC2 import on real disc files (never in this repo): skipped
# unless ACR_AC2_SPLIT names AC2's split files (docs/research/gen2-import.md)
add_executable(test_gen2_import_disc tests/test_gen2_import_disc.c)
target_link_libraries(test_gen2_import_disc PRIVATE acr_import_lib acr_model)
add_test(NAME gen2_import_disc COMMAND test_gen2_import_disc "" ${CMAKE_CURRENT_BINARY_DIR}/gen2_import_disc_work)
set_tests_properties(gen2_import_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)

if(ACR_BUILD_GAME)
    include(FetchContent)
    if(ANDROID)
        # Android: SDL's Java side loads libSDL3.so and the game's libmain.so.
        set(SDL_SHARED ON CACHE BOOL "" FORCE)
        set(SDL_STATIC OFF CACHE BOOL "" FORCE)
    else()
        set(SDL_SHARED OFF CACHE BOOL "" FORCE)
        set(SDL_STATIC ON CACHE BOOL "" FORCE)
    endif()
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG release-3.2.30
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(SDL3)
    set(ACR_GAME_SOURCES src/platform/sdl3/main.c src/platform/sdl3/demo_data.c src/platform/sdl3/demo_model.c
                   src/platform/sdl3/demo_stage.c src/platform/sdl3/demo_units.c src/platform/sdl3/gen2_ac.c src/platform/sdl3/gen2_garage.c src/platform/sdl3/gen2_missions.c src/platform/sdl3/garage.c src/platform/sdl3/hangar_scene.c src/platform/sdl3/hangar3d.c src/platform/sdl3/rogue.c src/platform/sdl3/arena.c
                   src/platform/sdl3/ranker.c src/platform/sdl3/controls.c src/platform/sdl3/mouse_aim.c src/platform/sdl3/aim_assist.c
                   src/platform/sdl3/settings.c src/platform/sdl3/update.c src/platform/sdl3/pref_path.c src/platform/sdl3/save_loc.c src/platform/sdl3/split_android.c
                   src/platform/sdl3/battle_hud.c src/platform/sdl3/battle_hud_gen2.c src/platform/sdl3/battle_warn.c src/platform/sdl3/rumble.c src/platform/sdl3/hud_look.c src/platform/sdl3/fight_intro.c src/platform/sdl3/title.c src/platform/sdl3/fight_replay.c src/platform/sdl3/replay_file.c src/platform/sdl3/replay_list.c src/platform/sdl3/fight_cam.c src/platform/sdl3/end_cam.c src/platform/sdl3/photo_filter.c src/platform/sdl3/mission_intro.c src/platform/sdl3/net_link.c src/platform/sdl3/net_party.c
                   src/platform/sdl3/net_menu.c src/platform/sdl3/net_brief_ui.c src/platform/sdl3/net_relay.c src/platform/sdl3/net_lobby.c src/platform/sdl3/quick_match.c src/platform/sdl3/partner_gate.c src/platform/sdl3/stage_preview.c src/platform/sdl3/stage_list.c src/platform/sdl3/save_list.c
                   src/platform/sdl3/fx.c src/platform/sdl3/fx_gen2.c src/platform/sdl3/sfx.c src/platform/sdl3/music.c src/platform/sdl3/menu_song.c src/platform/sdl3/ambience.c src/platform/sdl3/atmos.c src/platform/sdl3/skylife.c src/platform/sdl3/beacons.c src/platform/sdl3/weather.c src/platform/sdl3/rogue_sound.c
                   src/platform/sdl3/disc_pick.c
                   src/platform/sdl3/vs_screen.c src/platform/sdl3/emblem.c
                   src/platform/sdl3/missions.c src/platform/sdl3/wingmen.c src/platform/sdl3/ui_style.c src/platform/sdl3/mail.c src/platform/sdl3/tutorial.c src/platform/sdl3/raven_news.c src/platform/sdl3/results.c
                   src/platform/sdl3/ai_pilot.c src/platform/sdl3/ac1_workbench.c src/platform/sdl3/career.c src/platform/sdl3/ui_motion.c
                   src/platform/sdl3/challenges.c
                   ${CMAKE_CURRENT_BINARY_DIR}/acr_community_data.c ${CMAKE_CURRENT_BINARY_DIR}/acr_arena_data.c)
    # The Community Arena list (data/community/arena.txt; the update build
    # refreshes it from the relay first: tools/community/fetch.sh).
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/acr_community_data.c
        COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/data/community/arena.txt
                -DOUT=${CMAKE_CURRENT_BINARY_DIR}/acr_community_data.c -DNAME=acr_community_list
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_text.cmake
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/community/arena.txt ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_text.cmake
        COMMENT "Building the Community Arena list in")
    # ACR ARENA's roster (data/arena/acr-arena.txt; docs/ACR-ARENA.md).
    add_custom_command(
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/acr_arena_data.c
        COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR}/data/arena/acr-arena.txt
                -DOUT=${CMAKE_CURRENT_BINARY_DIR}/acr_arena_data.c -DNAME=acr_arena_list
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_text.cmake
        DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/arena/acr-arena.txt ${CMAKE_CURRENT_SOURCE_DIR}/cmake/acr_embed_text.cmake
        COMMENT "Building the ACR ARENA roster in")
    # MAIL's update mail: the changelog's headings ("## date: title"), built in.
    # Newest first: the per-PR notes not yet moved into the changelog
    # (docs/changelog.d/, named by UTC time, so a reverse sort is newest
    # first), then docs/CHANGELOG.md itself.
    file(GLOB ACR_CHANGE_NOTES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/docs/changelog.d/*.md)
    list(FILTER ACR_CHANGE_NOTES EXCLUDE REGEX "/README\\.md$")
    list(SORT ACR_CHANGE_NOTES ORDER DESCENDING)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/docs/CHANGELOG.md ${ACR_CHANGE_NOTES})
    set(ACR_CHANGELOG_INC "")
    foreach(note IN LISTS ACR_CHANGE_NOTES ITEMS ${CMAKE_CURRENT_SOURCE_DIR}/docs/CHANGELOG.md)
        # Each file on its own: a heading with a ";" must stay one heading.
        file(STRINGS ${note} ACR_CHANGE_HEADS REGEX "^## ")
        foreach(h IN LISTS ACR_CHANGE_HEADS)
            string(REGEX REPLACE "^## +" "" h "${h}")
            string(REPLACE "\\" "\\\\" h "${h}")
            string(REPLACE "\"" "\\\"" h "${h}")
            if(h MATCHES "^([0-9-]+): *(.*)$")
                string(APPEND ACR_CHANGELOG_INC "{ \"${CMAKE_MATCH_1}\", \"${CMAKE_MATCH_2}\" },\n")
            else()
                string(APPEND ACR_CHANGELOG_INC "{ \"\", \"${h}\" },\n")
            endif()
        endforeach()
    endforeach()
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/gen/acr_changelog.inc "${ACR_CHANGELOG_INC}")
    if(ANDROID)
        # The game is libmain.so; SDL's Java activity starts it.
        add_library(armored-corer SHARED ${ACR_GAME_SOURCES})
        set_target_properties(armored-corer PROPERTIES OUTPUT_NAME main)
        set(ACR_SDL_TARGET SDL3::SDL3-shared)
    else()
        add_executable(armored-corer WIN32 ${ACR_GAME_SOURCES})
        set(ACR_SDL_TARGET SDL3::SDL3-static)
    endif()
    if(ACR_RENDER_GLES)
        add_library(acr_render_gl STATIC src/render/acr_render_gles.c src/render/acr_vision.c)
        target_compile_definitions(armored-corer PRIVATE ACR_GLES=1)
    else()
        add_library(acr_render_gl STATIC src/render/acr_render_gl.c src/render/acr_vision.c)
    endif()
    target_include_directories(acr_render_gl PUBLIC src/render)
    target_include_directories(armored-corer PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/gen)
    target_link_libraries(armored-corer PRIVATE acr_core acr_gen1 acr_gen2_link acr_import_lib acr_model acr_light acr_render_gl acr_net acr_upnp_io ${ACR_SDL_TARGET})
    # CI passes the Actions run number so the PC updater knows its build.
    set(ACR_BUILD_NUMBER 0 CACHE STRING "Build number (CI run number; 0 = local build)")
    target_compile_definitions(armored-corer PRIVATE ACR_BUILD_NUMBER=${ACR_BUILD_NUMBER})
    # The relay for OPEN LOBBIES and shared builds (relay/README.md); "" for none.
    set(ACR_RELAY_URL "https://acr-relay.surreal64.workers.dev" CACHE STRING "Armored-CoreR relay address")
    target_compile_definitions(armored-corer PRIVATE "ACR_RELAY_URL=\"${ACR_RELAY_URL}\"")
    if(NOT ANDROID)
        # The ACR Mission Builder (docs/missions/BUILDER.md): a separate program
        # next to the game that makes MY MISSIONS files from the disc import.
        add_executable(acr-mission-builder WIN32 tools/mission_builder/main.c src/platform/sdl3/demo_stage.c
                       src/platform/sdl3/pref_path.c src/platform/sdl3/net_relay.c)
        # SHARE (docs/missions/SHARING.md): the same relay as the game
        target_compile_definitions(acr-mission-builder PRIVATE "ACR_RELAY_URL=\"${ACR_RELAY_URL}\"")
        target_include_directories(acr-mission-builder PRIVATE src/platform/sdl3 src/gen1)
        target_link_libraries(acr-mission-builder PRIVATE acr_import_lib acr_gen1 acr_model acr_light acr_render_gl acr_core ${ACR_SDL_TARGET})
        # the sample missions next to it (copied into MY MISSIONS once, docs/missions/examples)
        add_custom_command(TARGET acr-mission-builder POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/docs/missions/examples
                    $<TARGET_FILE_DIR:acr-mission-builder>/mission-examples)
        if(NOT MSVC)
            target_link_libraries(acr-mission-builder PRIVATE m)
        endif()
        # The ACR Ranker's launcher (docs/RANKINGS.md): starts the game with --ranker.
        add_executable(acr-ranker WIN32 tools/ranker/main.c)
        target_link_libraries(acr-ranker PRIVATE ${ACR_SDL_TARGET})
    endif()
    if(ACR_GEN2)
        target_compile_definitions(armored-corer PRIVATE ACR_GEN2=1)
    endif()
    if(WIN32)
        target_link_libraries(armored-corer PRIVATE ws2_32)
    endif()
    if(ANDROID)
        # split screen's video out (split_android.c): its own EGL surface
        target_link_libraries(armored-corer PRIVATE android EGL)
    endif()
    if(NOT MSVC)
        target_link_libraries(armored-corer PRIVATE m)
    endif()
endif()
