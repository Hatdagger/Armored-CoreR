/* An arena stage from acr-import's stages/<NN>/ files: the collision the
 * fight uses, the start points, and the models drawn. */
#ifndef DEMO_STAGE_H
#define DEMO_STAGE_H

#include <stdint.h>

#include "acr_gen1_stage.h"
#include "acr_render.h"
#include "acr_light.h"

/* [Gen2] Armored Core 2's arenas have up to ~60 textures (and so 2 batches
 * each) and several sky models; Gen 1's stages fit in 64 and 4 (a batch per
 * texture and depth layer: up to 8 textures x 7 layers, 2026-12-24). */
#ifdef ACR_GEN2
#define DEMO_STAGE_BATCHES 128
#define DEMO_STAGE_SKIES   16
#else
#define DEMO_STAGE_BATCHES 64
#define DEMO_STAGE_SKIES   4
#endif
/* [Gen2] Armored Core 2 stages: ids from 1000 (1000 + the AC2DATA.BIN file),
 * read from <import>/gen2/ac2/stages/<file>/. */
#define DEMO_STAGE_AC2_BASE 1000

typedef struct demo_stage {
    int ok;
    int id;
    int mirror;                     /* the map side it was loaded with (demo_stage_mirror then) */
    char name[32];
    acr_gen1_stage collision;
    int32_t start[2][4];            /* x, y (down), z, facing */
    int32_t record0[4];             /* mission maps: placement 0 (the player's), as start[]; */
    int     record0_ok;             /* 0 when the import has no objects.toml */
    acr_vtx *tris, *semi, *edges;   /* drawn: solid faces, see-through faces, outlines */
    int tri_count, semi_count, edge_count;
    /* Textured faces, two batches per texture (the game's texture pages):
     * the faces, then those lying over another face in the same plane
     * (drawn pulled toward the eye so they don't flicker through it). */
    struct { acr_vtx *v; int16_t *area; int count; uint32_t texture; uint8_t semi, overlay /* depth layer, 0 = on nothing */; } batch[DEMO_STAGE_BATCHES];
    int16_t *tri_area, *semi_area;  /* the area each vertex of tris / semi belongs to (-1 none) */
    int batches;
    /* The sky (sky.obj, imports from 2026-11-19 on): drawn around the eye. */
    struct { acr_vtx *v; int count; uint32_t texture; } sky[DEMO_STAGE_SKIES];
    int skies;
    /* The far plane (far.obj, chunk 3: Ocean Platform's sea, Garden Plaza's
     * grass), tiled out to the horizon just under the stage. */
    struct { acr_vtx *v; int count; uint32_t texture; } far[4];
    int fars;
    /* Our own backdrop (not from the disc) for stages without a sky: a
     * colour gradient around the eye and a cloud layer high up. */
    int backdrop;
    uint8_t zenith[3], horizon[3], cloud[3];
    float cloud_cover;              /* 0..1 */
    acr_vtx *dome; int dome_count;
    uint32_t cloud_tex;
    int textured;                   /* 1: the textured models; 0: the flat green ones */
    int smooth;                     /* [Gen2] colour each point (Gouraud, as the PS2 does), not each face */
    int fog_on; float fog_start, fog_end; uint8_t fog_rgb[3];   /* [Gen2] the AC2 stage's own fog (stage.toml fog) */
    int32_t half;                   /* half width of a square inside the walls, for the AI */
    /* The stage's own out-of-area boxes (stage.toml out_of_area, imports
     * from 2026-11-25 on), also put in collision.bound when loaded; kept
     * here so AC TEST's test boundary can be swapped back. */
    acr_gen1_stage_bound own_bound[ACR_GEN1_STAGE_BOUNDS];
    uint8_t own_bounds;
    /* Mission maps: gimmicks.txt (imports from 2026-11-27 on; NULL: none),
     * read into the battle (acr_gen1_gimmicks_parse) when a fight starts. */
    char *gimmicks;
    struct { int16_t area; int32_t off[3]; } drawn_moved[ACR_GEN1_STAGE_MOVED];
    uint8_t drawn_moveds;
    /* lights.txt (imports from 2026-12-07 on): the disc's light sets and the
     * set each area uses, so an AC can be lit as the stage around it is
     * (demo_stage_light). Boxes in the engine's x (the map side applied),
     * game y (down) and z; light_areas 0 = none. */
    struct { int16_t llm[9], lcm[9]; uint8_t bk[3], ok; } light_set[32];
    struct demo_stage_light_area { int32_t lo[3], hi[3]; uint8_t set; } *light_area;
    int light_areas;
} demo_stage;

/* Loads <import_dir>/stages/<id>/ (Gen 2 builds: ids from DEMO_STAGE_AC2_BASE
 * from <import_dir>/gen2/ac2/stages/); 0 (and nothing kept) if it isn't there. */
int  demo_stage_load(const char *import_dir, int id, demo_stage *out);
void demo_stage_free(demo_stage *s);
/* Draws area `area` `off` from where the disc puts it (game axes: x not
 * mirrored, y down): a moving map part (acr_gen1_gimmick.h). The collision
 * is moved by the battle (acr_gen1_stage_place_area). */
void demo_stage_place_area(demo_stage *s, int area, const int32_t off[3]);
/* Draws it in the current 3D view: pass 0 = solid faces and outlines,
 * pass 1 = see-through faces (after everything else). */
void demo_stage_draw(const demo_stage *s, int pass);
/* The sky around the eye (world position), before demo_stage_draw; `t`
 * seconds move the clouds. */
void demo_stage_draw_sky(const demo_stage *s, const float eye[3], float t);
/* 1 and the distance haze to use when the stage has our backdrop (the far
 * planes fade into its horizon colour); 0 to keep the default. */
int  demo_stage_fog(const demo_stage *s, acr_fog *out);
/* 1 for a stage under an open blue sky (our backdrop with a clearly blue
 * zenith: Garden Plaza, Ocean Platform, Snow Bunkers, Castle Towers, River
 * Plains, Floating Islands, Abandoned Factory), for CONTRAILS (2026-12-07). */
int  demo_stage_blue_sky(const demo_stage *s);
/* 1 for a desert stage (map 15, the C2 mission desert; Sundown Desert, 81):
 * trails there are black smoke instead of white (fx_set_desert; owner,
 * 2026-12-08). */
int  demo_stage_desert(const demo_stage *s);
/* SETTINGS > GRAPHICS > AC LIGHTING (2026-12-07): the light of the area
 * nearest `pos` (engine world, y up), as the disc's AC draw (0x80062C00)
 * lights an AC: its area's light set (light matrix, colour matrix, back
 * colour) in acr_light's terms, assuming the AC's faces carry the same
 * 0x404040 the stage draw lights its faces with (so an AC standing on a
 * floor is as bright as the floor). 0 (and `out` untouched) when the
 * import has no lights.txt. */
int  demo_stage_light(const demo_stage *s, const float pos[3], acr_lighting *out);

#endif/* SYSTEM > SETTINGS > DISPLAY > MAP SIDE (1 as on the discs); taken by the next
 * demo_stage_load into acr_gen1_world_mirror. */
extern int demo_stage_mirror;

