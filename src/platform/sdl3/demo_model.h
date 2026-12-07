/* The real AC model for the test build: loads a build's pieces, skeleton
 * and joint animations from acr-import's models folder, builds textures
 * from the player's colours and draws the AC with PS1-style lighting. */
#ifndef DEMO_MODEL_H
#define DEMO_MODEL_H

#include <stdint.h>

#include "demo_data.h"
#include "../../model/acr_model.h"
#include "../../render/acr_light.h"

#define DEMO_MAX_PIECES 9

typedef struct demo_part_model {
    int present;
    int index;                        /* game index, for the folder name */
    acr_mtl mtl;
    int pieces;
    acr_mesh piece[DEMO_MAX_PIECES];
    /* Each piece's joint: the bind position (game space) the export moved
     * its vertices by, in the animation set it was exported from. */
    int has_joint[DEMO_MAX_PIECES];
    int joint[DEMO_MAX_PIECES][3];
    /* A piece that is one untextured triangle: a launch / muzzle point
     * (every back unit's second piece, the weapon arms' extra pieces), not
     * meant to be seen. Kept for demo_model_part_tip, never drawn. */
    int marker[DEMO_MAX_PIECES];
    uint32_t texture;                 /* this part's own texture.png, 0 = none */
    /* Extra model-space x added to a piece as drawn (demo_model_single_booster). */
    float shift_x[DEMO_MAX_PIECES];
    /* Missile launch tubes ("#tube" lines in the piece's obj, acr-import
     * 2026-12-02): base then tip, in the vertices' space; tubes[k] 0 = none. */
    int tubes[DEMO_MAX_PIECES];
    short tube[DEMO_MAX_PIECES][3][6];
    /* The missile interceptor's point ("#intercept" in the core's piece 0,
     * 2026-12-02): point 1 of the core's point list, in its vertices' space. */
    int has_intercept[DEMO_MAX_PIECES];
    short intercept[DEMO_MAX_PIECES][3];
} demo_part_model;

typedef struct demo_model {
    int ok;
    acr_skeleton skel;
    acr_anim_set anims;
    demo_part_model part[ACR_PART_KINDS];
    /* The emblem drawn on the arms' emblem square (texture, 0 = none: the
     * square is left out). Set by the caller; not freed with the model. */
    uint32_t emblem;
} demo_model;

/* Loads the model for `parts` (garage order, see demo_data.h) on animation
 * set `set`. `colours` (4 slots of RGB, 0..63) recolours the patterned
 * parts; NULL keeps the colours in the exported textures. Returns 0 (and
 * leaves the stand-in to be drawn) when the import has no models. */
int  demo_model_load(const char *import_dir, int set, const int parts[SLOT_COUNT],
                     const uint8_t colours[4][3], demo_model *m);
/* The same with each body part painted on its own, as CHANGE COLOR keeps
 * it: paint[part][colour][rgb], parts head, core, arms, legs; colours BASE,
 * OPTIONAL, DETAIL, JOINT; 0..64 per channel. NULL: the textures' own colours. */
int  demo_model_load_paint(const char *import_dir, int set, const int parts[SLOT_COUNT],
                           const uint8_t paint[4][4][3], demo_model *m);
void demo_model_free(demo_model *m);
/* Cores with one centred booster (XCL-01; XXL-D0 dropped 2026-12-07, the
 * disc draws both pods on it): the
 * skeleton still has both booster mounts, so draw only booster piece 0 and
 * move it to the middle of the back. The flames follow (one nozzle).
 * Imports from 2026-12-07 carry the XCL-01 sets' own one-booster copy
 * (models/booster/NN/set-MM): then nothing is moved. */
void demo_model_single_booster(demo_model *m);
/* 1 for a core name (as the parts list has it) that takes one booster. */
int  demo_core_single_booster(const char *core_name);

/* Draws the AC standing at (x, y, z) (engine world, y up) facing `yaw`
 * (radians, forward = (sin, cos)), posed by animation `anim` at `tick`,
 * at `scale` times its model's size. */
void demo_model_draw(const demo_model *m, int anim, unsigned tick, float x, float y, float z,
                     float yaw, float scale, const acr_lighting *light);
/* From now on, draw the part kinds in `kinds` (bits 1 << ACR_PART_*) as a
 * wireframe in one colour instead of solid; 0 = all solid again. */
void demo_model_set_wire(unsigned kinds, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/* SHADOWS (SETTINGS > GRAPHICS, 2026-12-07): the next demo_model_draw_pose
 * also draws the model flattened onto the floor at height floor_y (world,
 * y up) as its shadow, black at `alpha`. Used once, then off. */
void demo_model_shadow_next(int on, float floor_y, uint8_t alpha);
/* The same with a pose already worked out (smooth playback, crossfades). */
void demo_model_draw_pose(const demo_model *m, const acr_pose *pose, float x, float y, float z,
                          float yaw, float scale, const acr_lighting *light);

/* Master of Arena's garage pose (menu module, part placement 0x80081550):
 * on four legs or caterpillars (legs 21 and up), a back unit 28..51 other
 * than 47 (the cannons and grenade launcher, the radars but RZ-Fw2) leans
 * 45 degrees forward from upright. On two legs nothing changes. `pose` comes
 * in as the animation's (anim 0) and leaves with the lean. */
void demo_model_garage_pose(const demo_model *m, acr_pose *pose);

/* The AC's box posed by `anim` at `tick` (right, up, forward of its feet,
 * world units at scale 1, facing yaw 0). 0 when nothing is drawn. */
int demo_model_bounds(const demo_model *m, int anim, unsigned tick, float mn[3], float mx[3]);

/* The forward-most point of the parts in `kinds` (bits 1 << ACR_PART_*),
 * posed: right, up and forward of the AC's feet, in world units (`scale`
 * as drawn). Where a weapon's shots leave from. 0 when none is drawn. */
int demo_model_part_tip(const demo_model *m, const acr_pose *pose, unsigned kinds, float scale, float out[3]);
/* The standing model's forward-most vertex of those parts, placed by `pose`
 * (hand weapons, weapon arms: the barrel end whatever the arm is doing). */
int demo_model_part_muzzle(const demo_model *m, const acr_pose *stand, const acr_pose *pose, unsigned kinds, float scale,
                           float out[3]);

/* Launch tube n of piece `piece` of part kind `kind` (ACR_PART_*), posed:
 * base and tip, right / up / forward of the AC's feet in world units at
 * `scale`, as demo_model_part_tip. 0 when that piece isn't drawn or has no
 * such tube (an older import). */
/* The core's interceptor point, posed (right, up, ahead of the feet); 0 when the core has none. */
int demo_model_intercept(const demo_model *m, const acr_pose *pose, float scale, float out[3]);
int demo_model_tube(const demo_model *m, const acr_pose *pose, int kind, int piece, int n, float scale,
                    float base[3], float tip[3]);

/* The posed box of the parts in `kinds` (right, up, forward of the AC's
 * feet, world units at `scale`), only vertices on one side when `side` is
 * -1 (left) or +1 (right), 0 for all. 0 when none is drawn. */
int demo_model_part_box(const demo_model *m, const acr_pose *pose, unsigned kinds, int side, float scale,
                        float mn[3], float mx[3]);

/* The back face of each nozzle of the parts in `kinds` (booster pods): up
 * to `max` spots, same space as demo_model_part_box. Returns how many. */
int demo_model_part_nozzles(const demo_model *m, const acr_pose *pose, unsigned kinds, float scale,
                            float out[][3], int max);

/* An arm's reach on one side (-1 left, +1 right): `root` its shoulder (the
 * side's first node drawing `kinds`), `tip` its vertex farthest from it.
 * Same space as demo_model_part_box. Where a blade's beam leaves from. */
int demo_model_part_reach(const demo_model *m, const acr_pose *pose, unsigned kinds, int side, float scale,
                          float root[3], float tip[3]);

/* A garage model on its own (acr-import's models/menu/<kind>/NN: one OBJ,
 * its MTL and the textures it names), as the garage and shop show a part.
 * Each material has its own map_Kd: blades share the blade archive's
 * texture (texture-1.png, no texture.png) and back units carry a second one
 * for the right shoulder's half (2026-12-01: those had drawn white). */
typedef struct demo_object {
    int ok;
    acr_mtl mtl;
    acr_mesh mesh;
    uint32_t texture;              /* texture.png's (the paintable one), 0 if none */
    uint32_t tex[ACR_MTL_MAX];     /* each material's own map_Kd texture, 0 if none */
    float center[3], radius;   /* the model's middle and how far it reaches */
} demo_object;

int  demo_object_load(const char *import_dir, const char *kind, int index, demo_object *o);
/* Frees the mesh (the renderer keeps textures, as demo_model_free does). */
void demo_object_free(demo_object *o);
/* Draws it centred on the origin, `size` world units across, turned by
 * `yaw` (radians) about the vertical and tipped by `pitch`. */
void demo_object_draw(const demo_object *o, float size, float yaw, float pitch, const acr_lighting *light);
/* The same in the battle's world (y up), its middle at (x, y, z): a
 * mission's pickup lying on the ground. */
void demo_object_draw_at(const demo_object *o, float size, float yaw, float pitch,
                         float x, float y, float z, const acr_lighting *light);
/* Repaints a garage model (core, head, arms, legs: their texture holds
 * colour slot x 64 + shade) in `colours` (4 slots of RGB, 0..64), as the
 * AC's own parts are; NULL puts the import's colours back. Other kinds keep
 * their texture. Returns 0 when the texture couldn't be read. */
int  demo_object_paint(demo_object *o, const char *import_dir, const char *kind, int index, const uint8_t colours[4][3]);
/* How far it reaches from its middle as demo_object_draw turns it (any
 * yaw) and tips it by `pitch`, in units of `size` 1: across (`half_w`) and
 * up and down (`half_h`). For framing it in a box. */
void demo_object_extent(const demo_object *o, float pitch, float *half_w, float *half_h);

#endif
