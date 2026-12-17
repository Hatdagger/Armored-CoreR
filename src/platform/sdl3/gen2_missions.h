/* [Gen2] MISSION > AC2 MISSIONS (2026-12-17): Armored Core 2's story
 * missions, read off the disc import (gen2/ac2/missions, acr-import;
 * src/gen2/acr_gen2_missions.h). Gen 2 builds only (ACR_GEN2).
 *
 * The list of AC2's 37 missions in the disc's order; A opens a mission's
 * briefing (AC2's own text, page by page: A / RIGHT the next page, LEFT the
 * one before); A on its last page flies the mission's map as GEN 2 TEST
 * does (your Gen 2 pilot, GEN 2 TEST's opponent standing where the first
 * enemy stands). Missions with rules (src/gen2/acr_gen2_mrules.h: the first
 * four) fly with no opponent AC, against the mission's own enemies, radio and
 * goal (main.c gen2_mission_*). B leaves. */
#ifndef GEN2_MISSIONS_H
#define GEN2_MISSIONS_H

#include "garage.h"

/* Once at start-up (and after a re-import): where the disc import is. */
void gen2_missions_init(const char *import_dir);

typedef struct gen2_missions_ui {
    int cur, top;
    int brief;       /* 1: the briefing is open */
    int page, pages;
    char message[96];
} gen2_missions_ui;

/* Opens it: reads the list. 0 (and a message for the hub) if the import has
 * none: RE-IMPORT the Armored Core 2 disc. */
int gen2_missions_open(gen2_missions_ui *ui, char *why, int why_size);
enum { GEN2M_STAY, GEN2M_LEAVE, GEN2M_FLY };
int  gen2_missions_input(gen2_missions_ui *ui, garage_action a);
void gen2_missions_draw(gen2_missions_ui *ui, float hud_w);

/* The reward on success of the (first) mission flown on map `map` (the
 * list's +0x28, credits), 0 if none or not read. */
long gen2_missions_reward(int map);

/* After GEN2M_FLY: the stage id to fly (1000 + the map, demo_stage.h). */
int  gen2_missions_fly_stage(const gen2_missions_ui *ui);

#endif
