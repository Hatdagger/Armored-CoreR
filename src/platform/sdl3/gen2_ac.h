/* Gen 2: the Armored Core 2 ACs that acr-import writes from an AC2 disc
 * (<import>/gen2/ac2/<folder>/ac.glb; tools/acr_import/acr_models_ac2.c),
 * drawn in AC TEST in place of the opponent's Gen 1 model. Since the Gen 2
 * movement wiring it also moves as an AC2 AC (acr_gen2_link.h, main.c);
 * stats for hits, AP and the AI are still its Gen 1 build's.
 *
 * Since 2026-11-28 it is animated: the glb's parts are posed every frame from
 * its AC2 motions (75 named clips, 60 fps). Which clip plays is picked from
 * how the AC moves (gen2_ac_draw sees only its position): standing = idle,
 * walking on the ground = walk loop, in the air = jump. Textures: the part's
 * own (greyscale in AC2: the game tints them with the paint), tinted by the
 * material colour. Notes: docs/research/gen2-models.md. */
#ifndef GEN2_AC_H
#define GEN2_AC_H

#include <stddef.h>
#include <stdint.h>

#include "../../render/acr_light.h"

typedef struct gen2_ac gen2_ac;

/* [Gen2] The ACs acr-import assembled from AC2 parts (roadmap step 2):
 * <import>/gen2/ac2/acs.toml lists them, the test AC first. An import from
 * before them has only the test AC. gen2_roster_load reads the list (again
 * after a re-import); gen2_roster_select picks the one gen2_ac_load loads. */
int         gen2_roster_load(const char *import_dir);
int         gen2_roster_count(void);
const char *gen2_roster_name(int i);
/* [Gen2] Entry i's folder under gen2/ac2/ ("arena/01-ares"), NULL if none. */
const char *gen2_roster_dir(int i);
void        gen2_roster_select(int i);
int         gen2_roster_selected(void);

/* [Gen2] An AC2 arena Raven as an arena opponent (arena.c, roadmap step 4):
 * its Gen 1 "parts" are only this mark in slot 0 and its roster index in
 * slot 1 (255: a Raven the import doesn't have). main.c draws and fights
 * such an opponent as the Gen 2 AC. */
#define GEN2_FOE_MARK 254
/* [Gen2] B3: with GEN2_FOE_MARK in slot 0, this in slot 1 stands for the
 * player's own Gen 2 GARAGE AC (gen2_garage.h): fighter 0 of an AC2 ARENA
 * fight flown as a Gen 2 pilot (arena_fight_gen2_pilot). */
#define GEN2_GARAGE_INDEX 253
/* [Gen2] Roster entry i's AC (loaded once, as gen2_ac_load), whatever is
 * selected: the arena's pictures of its Ravens. NULL if none. */
gen2_ac *gen2_ac_load_index(const char *import_dir, int i);
/* Its size standing (Gen 1 model units at scale 1): min / max x, y, z. */
int gen2_ac_bounds(gen2_ac *g, float mn[3], float mx[3]);

/* The selected AC (each loads once; NULL if the import has none). Re-run
 * acr-import if an older import only has ac.obj. */
gen2_ac *gen2_ac_load(const char *import_dir);
/* [Gen2] B2: the AC in `folder` (ac.glb, gait.toml, build.toml as acr-import
 * writes them), e.g. the Gen 2 garage's (gen2_garage.h gen2_garage_active_dir).
 * Loaded again only when its build.toml changed; NULL if there is none. Don't
 * gen2_ac_free it. */
gen2_ac *gen2_ac_load_dir(const char *folder);
/* [Gen2] The emblem on its left shoulder (AC2 draws it on a square on every
 * arms part): an emblem.h id ("g:N" one of AC2's 40, "u:NAME" the player's
 * own ...), "" for none (the square isn't drawn). An arena Raven wears its
 * own from the start; gen2_ac_load_dir sets the folder's emblem.txt pick. */
void gen2_ac_set_emblem(gen2_ac *g, const char *id);
/* Its build.toml text (acr_gen2_acfile_parse), NULL if the import has none. */
const char *gen2_ac_build_text(const gen2_ac *g);
/* [Gen2] Its ai.toml text: an arena Raven's computer pilot for ACR's AI
 * builder (acr_gen1_ai_parse), made by acr-import from the Raven's own AI
 * tables (roadmap step 3). NULL for the test builds. */
const char *gen2_ac_ai_text(const gen2_ac *g);
/* [Gen2] The arena Raven's own AC2 pilot data (ac2-ai.bin, 0x2000 bytes;
 * acr_gen2_ai_link.h), or NULL (*n = its size). */
const uint8_t *gen2_ac_ai_bin(const gen2_ac *g, size_t *n);
void     gen2_ac_free(gen2_ac *g);
/* At world x, y (feet), z, turned by yaw, as demo_model_draw_pose draws a
 * Gen 1 AC (`scale` = ACR_GEN1_MODEL_SCALE). `flash`: hit blink. */
void gen2_ac_draw(gen2_ac *g, float x, float y, float z, float yaw, float scale, int flash,
                  const acr_lighting *light);
/* [Gen2] Where the last gen2_ac_draw put the booster's flames (1-2
 * nozzles, 0 for an AC with neither booster nor core) and the left arm
 * (root = shoulder, tip = hand), in world units: the shared effects' rig
 * (fx_set_rig), so boost flames, HEAT HAZE and the blade's beam follow an
 * AC2 AC as they follow a Gen 1 one. 0 before its first draw, 1 with no
 * left arm found (root / tip unset), 2 with both. */
int gen2_ac_rig(const gen2_ac *g, float nozzle[2][3], int *nozzles, float root[3], float tip[3]);
/* Plays a clip by name prefix ("47" or "47_idle_loop"), overriding the
 * automatic pick until called with NULL. 1 if found. */
int  gen2_ac_force_clip(gen2_ac *g, const char *prefix);
/* Test key: auto -> clip 0 -> 1 ... -> last -> auto. The playing clip's name. */
void        gen2_ac_cycle_clip(gen2_ac *g);
const char *gen2_ac_clip_name(const gen2_ac *g);
int         gen2_ac_forced(const gen2_ac *g);

/* Driven by the AC2 movement (acr_gen2_link.h): the clip is the one the
 * game's state plays (gen2-movement.md, state table), not a guess from the
 * position. F11's locked clip still wins. */
struct acr_gen2_ac;
void gen2_ac_follow(gen2_ac *g, const struct acr_gen2_ac *ac);
/* The walk speeds and clip lengths the movement reads, from the imported
 * motion set's clips (distances: the walk table's 30 units a loop, 15 back,
 * 1.5 for a start). 0 if the import has no walk clips (*out unchanged). */
struct acr_gen2_gait;
int  gen2_ac_gait(const gen2_ac *g, struct acr_gen2_gait *out);
/* [Gen2] Which back cannons are out (bit 0 left, bit 1 right): the
 * picked weapon. The others' barrels fold up (build.toml fold_back_l/_r). */
void gen2_ac_back_ready(gen2_ac *g, int sides);
/* [Gen2] A left-arm shield raised (1) or lowered (0): the left arm takes
 * AC2's guard pose (motion 61) over whatever the body plays, easing in and
 * out over a second as AC2 does. Imports without motion 61 for the AC's
 * motion set (before 2026-12-17's acr-import, for non-biped legs) don't move it. */
void gen2_ac_shield(gen2_ac *g, int up);
/* [Gen2] Phase B step B1: roster entry i's AC for the player to fly, a
 * copy of its own (loaded once and kept, apart from gen2_ac_load_index's),
 * so a mirror match's two ACs pick their clips each by their own movement.
 * NULL if none. */
gen2_ac *gen2_ac_load_pilot(const char *import_dir, int i);
/* One line for the on-screen readout: clip, its time, clips loaded, who picks. */
void gen2_ac_status(const gen2_ac *g, char *out, int size);

#endif
