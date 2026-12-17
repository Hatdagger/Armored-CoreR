#ifndef ACR_STAGE_LIST_H
#define ACR_STAGE_LIST_H

/* The fight stages every mode offers, in one place (owner, 2026-12-03).
 * Stage ids: 20-40 Master of Arena's, 70-89 Project Phantasma's (its stage
 * number + 50; acr-import ACR_PP_STAGE_BASE), 0 the open test floor.
 *
 * The pickers show no names (owner, 2026-12-03): the stage's own moving
 * preview and its place in the list. The names stay for the fight screens
 * and the waiting boxes. */

/* Arena, Rogue Arena (solo and co-op) and versus. */
#define STAGE_LIST_FIGHT_N 18
extern const int stage_list_fight[STAGE_LIST_FIGHT_N];

/* Versus (local and online): the fight list, then the versus-only stages,
 * our own big-match arenas 181 and 182 (2026-12-17),
 * then the open test floor (kept last: the network menu falls back to it).
 * [Gen2] B4: Gen 2 builds put Armored Core 2's fourteen VS mode stages
 * (AC2DATA.BIN 170-183, stage ids 1170-1183) before the open floor. */
#define STAGE_LIST_GEN2_VS_N 14
#if defined(ACR_GEN2) && ACR_GEN2
#define STAGE_LIST_VERSUS_N (25 + STAGE_LIST_GEN2_VS_N)
#else
#define STAGE_LIST_VERSUS_N 25
#endif
/* [Gen2] An Armored Core 2 stage id (1000 + its AC2DATA.BIN file). */
#define STAGE_LIST_AC2(id) ((id) >= 1000)
extern const int stage_list_versus[STAGE_LIST_VERSUS_N];

/* 1 for our own big-match arenas (181, 182: kitbash maps made for 8 to 16 ACs,
 * docs/maps/BIG-ARENAS.md). They are fought on as arenas: no mission starts on them. */
int stage_list_own_arena(int id);

/* The stage's name ("STAGE" when unknown). */
const char *stage_list_name(int id);

/* 1 when this import has the stage (its folder); the open floor always. */
int stage_list_have(const char *import_dir, int id);

/* A picker: the preview in (x, y, w, h), then "<  3 / 15  >" under it
 * (pos is 0-based; count 0 = "NONE"). `focus` lights the arrows. */
void stage_list_pick_draw(int id, int pos, int count, float x, float y, float w, float h, int focus);

#endif
