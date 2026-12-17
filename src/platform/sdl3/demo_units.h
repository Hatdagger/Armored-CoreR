/* Mission units on a mission map (stages 0-19): the objects of
 * stages/MM/objects.toml drawn with their models from units/UNN/ (both
 * written by acr-import, tools/acr_import/acr_units_moa.c). Joined to a
 * battle they fight (acr_gen1_battle.h, "Mission units"): lockable, hit,
 * destroyed, and MTs and turrets fire back; drawn where the battle has them. */
#ifndef DEMO_UNITS_H
#define DEMO_UNITS_H

#include <stdint.h>

#include "../../model/acr_model.h"
#include "../../render/acr_light.h"
#include "../../gen1/acr_gen1_battle.h"
#include "../../gen1/acr_gen1_missions.h"

#define DEMO_UNIT_MODELS   16    /* different units on one map (the most is 5) */
#define DEMO_UNIT_PIECES   32
#define DEMO_UNIT_OBJECTS  64

typedef struct demo_unit_model {
    char id[8];                         /* "U20" */
    char skin[32];                      /* its .mtl on this map */
    acr_skeleton skel;
    acr_anim_set anims;
    acr_mtl mtl;
    uint32_t texture[ACR_MTL_MAX];      /* per material, 0 = flat colour */
    uint8_t hidden[ACR_MTL_MAX];        /* per material: a marker, never drawn (demo_units.c load_model) */
    int pieces;
    acr_mesh piece[DEMO_UNIT_PIECES];
} demo_unit_model;

typedef struct demo_unit_object {
    int record, handler;
    int model;                          /* index into model[], -1 = none (not drawn) */
    float pos[3];                       /* engine world, y up */
    float yaw;                          /* radians, forward = (sin, cos) */
    int type;
    int half, height;                   /* body box (chunk 12), 0 = not in the import */
    int ap, attack, energy_n;           /* record +22, +24, +16 bits 8-11 */
    int flags;                          /* record +16 (raw word 8): 0x40 = made later by the script */
    int section;                        /* record +14 (raw word 7): its map section */
    int impact, impact2;                /* record +28 / +29 (raw word 14's two bytes): its shots' impacts */
    int attack2;                        /* record +26 (raw word 13): the second attack (m1's bombs) */
    int arg, arg2;                      /* record +30 / +32 (raw words 15, 16): object +0x104 / +0x106 */
    int unit;                           /* its unit in the joined battle, -1 none */
    int left_out;                       /* left out by one of our own missions: not drawn either ... */
    int wrecked;                        /* ... unless it stands as a dark, smoking wreck ("wrecked") */
} demo_unit_object;

#define DEMO_UNIT_MOTION_KEYS 512

/* A handler's root motion (stages/MM/motion-HH.toml): how its animations
 * move it. anim[] points into track[] (NULL = no such animation). */
typedef struct demo_unit_motion {
    int handler;
    acr_gen1_root_track track[ACR_GEN1_UNIT_ANIMS];
    const acr_gen1_root_track *anim[ACR_GEN1_UNIT_ANIMS];
    acr_gen1_root_key keys[DEMO_UNIT_MOTION_KEYS];
} demo_unit_motion;

typedef struct demo_units {
    int map;                            /* -1 = nothing loaded */
    int mirror;                         /* the map side they were loaded for (acr_gen1_world_mirror then) */
    int models, objects, drawn;         /* drawn: objects with a model */
    demo_unit_model model[DEMO_UNIT_MODELS];
    demo_unit_object object[DEMO_UNIT_OBJECTS];
    int motions;                        /* handlers' motion sets loaded (the battle's units point here) */
    demo_unit_motion motion[DEMO_UNIT_MODELS];
    /* The map's extra models (stages/MM/extra.obj, imports from 2026-12-07 on):
     * "o areaN" = model-table slot 72 + N, each around its own origin (m4's
     * meteorite). extra.tri_count 0 = none. */
    acr_mesh extra;
    acr_mtl extra_mtl;
    uint32_t extra_tex[ACR_MTL_MAX];
} demo_units;

/* Loads mission map `map`'s objects and their units; returns the number of
 * objects with a model (0: none, or an import from before 2026-11-23). */
int  demo_units_load(const char *import_dir, int map, demo_units *u);
void demo_units_free(demo_units *u);
/* Puts map `map`'s units into battle b (loading them first if needed) as
 * team 1: those with a model, AP and floor under them (stage given), and
 * those the map's script raises later (acr_gen1_mission.h) as waiting. A
 * unit with 10 or more animations gets the MT brain, an armed one with
 * fewer the turret brain. Clears b's units first; map -1: none. Returns
 * the number joined. A unit whose handler has a motion set
 * (motion-HH.toml, imports from 2026-11-24 on) walks by it. */
int  demo_units_join(demo_units *u, const char *import_dir, int map, acr_gen1_battle *b, const acr_gen1_stage *stage);
/* Master of Arena's mission maps with a spec (data/missions/moa/, built in)
 * are played from it (acr_gen1_mspec.h) instead of the map's rules in
 * acr_gen1_mission.c: those marked "full" (2026-11-30: missions 0 and 15).
 * ACR_MISSION_SPECS=all plays the outlines too (testing), =off none. The
 * map's sections come from the import (stages/MM/sections.txt). The spec
 * and sections stay here for the fight (the battle points to them). */
const acr_gen1_mspec *demo_units_spec(void);
/* The next demo_units_join plays our own mission `id` ("C1", acr_gen1_custom.h)
 * if it is on that map; NULL or "": the map's own spec as before. */
void demo_units_use_custom(const char *id);
/* Draws our own missions' added units ("add", borrowed from another map). */
void demo_units_draw_added(const acr_gen1_battle *b, float tick, const acr_lighting *light);
#define DEMO_UNIT_WRECKS 16
/* Radio / COM line n as the HUD shows it (missions/radio-moa.txt, the
 * game's markup taken out), or NULL. */
const char *demo_units_radio(const char *import_dir, int n);
/* Armored-CoreR's own missions: `n` copies of map `from_map`'s object
 * `record` (its unit, skin, AP, attack and body) at `spots`, joined to
 * battle b as team 1 without a script, after demo_units_join has cleared
 * b's units. u holds them for drawing (use a demo_units of its own, not
 * the mission map's: its map becomes DEMO_UNITS_BORROWED + from_map).
 * Returns the number joined. */
#define DEMO_UNITS_BORROWED 100
int  demo_units_borrow(demo_units *u, const char *import_dir, int from_map, int record, const acr_gen1_mission_spot *spots,
                       int n, acr_gen1_battle *b, const acr_gen1_stage *stage);
/* [Gen2] AC2 story missions: a body of its own for a borrowed unit. Loads
 * units/<id> (acr-import's AC2 unit models, units/A137_1F) as one more model
 * of u; returns its index, -1 if the import has none. */
int  demo_units_load_look(demo_units *u, const char *import_dir, const char *id);
/* Draws u's model `model` where battle unit un is, turned `yaw_add` (4,096 a
 * turn) from the unit's facing, playing its animation `anim` (looped; one it
 * lacks: 0); nothing once it is down or waiting. */
void demo_units_draw_look(const demo_units *u, int model, const acr_gen1_unit *un, int yaw_add, int anim, float tick,
                          const acr_lighting *light);
/* Draws every object, `tick` game ticks in: joined ones where battle b has
 * them, in their state's animation (MTs) or animation 0, blinking when hit
 * and gone once destroyed; the rest standing in animation 0. b may be NULL. */
void demo_units_draw(const demo_units *u, const acr_gen1_battle *b, float tick, const acr_lighting *light);
/* Draws extra model `slot` (72 + n) at pos (engine world, y up), turned
 * `spin` radians about the axis `dir` points along (a unit vector, engine
 * world). 0 when the map has no such model. */
int  demo_units_draw_extra(const demo_units *u, int slot, const float pos[3], const float dir[3], float spin);

#endif
