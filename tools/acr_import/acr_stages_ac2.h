/* [Gen2] Armored Core 2 (USA) arena stages out of AC2DATA.BIN (roadmap step 1,
 * 2026-12-07). Format notes: docs/research/gen2-stages.md.
 *
 *   <out>/gen2/ac2/stages/<ID>/visual.obj, .mtl  the stage, textured, lit the
 *                                               way the stage's own light sets
 *                                               light it (a colour on every point)
 *   <out>/gen2/ac2/stages/<ID>/texture-NN.png   its textures
 *   <out>/gen2/ac2/stages/<ID>/sky.obj, .mtl    the sky domes and cloud layers,
 *                                               scaled down to be drawn around the eye
 *   <out>/gen2/ac2/stages/<ID>/collision.obj    the stage's own collision polygons
 *   <out>/gen2/ac2/stages/<ID>/stage.toml       name, start points, out-of-area boxes
 *   <out>/gen2/ac2/stages/<ID>/lights.txt       the light set ACs are lit with
 *
 * <ID> is the AC2DATA.BIN file id (150-157, the arena's eight stages; 170-183,
 * the VS mode's fourteen). Every
 * file is in the formats of the Gen 1 stage import (acr_stages_moa.h), in
 * Gen 1 world units (ACR_AC2_SCALE / 4 a unit of AC2's), so the engine loads
 * them as it loads a Gen 1 stage. */
#ifndef ACR_STAGES_AC2_H
#define ACR_STAGES_AC2_H

#include <stddef.h>
#include <stdint.h>

/* The arena's stages: AC2DATA.BIN files 150-157. */
#define ACR_AC2_ARENA_FIRST 150u
#define ACR_AC2_ARENA_COUNT 8u
/* [Gen2] B4: the VS mode's stages, AC2DATA.BIN files 170-183: 170-175 are
 * VS copies of mission maps 121, 101, 108, 127, 133 and 130, 176-183 of the
 * eight arenas (docs/research/gen2-stages.md). */
#define ACR_AC2_VS_FIRST 170u
#define ACR_AC2_VS_COUNT 14u

typedef struct acr_ac2_stage_info {
    uint32_t nodes, objects, textures;
    uint32_t faces, sky_faces, collision_polygons;
    uint32_t unit_models;   /* [Gen2] a mission map's own units written (unit-K.obj) */
} acr_ac2_stage_info;

/* One stage file's bytes (the header at 0: read with the corrected file
 * starts, as acr_models_ac2.c reads them) -> the files above in `dir`
 * (created). 1 on success; on failure 0 and why in err. */
int acr_ac2_stage_export(const uint8_t *data, size_t bytes, unsigned file_id, const char *dir,
                         acr_ac2_stage_info *info, char *err, size_t err_size);

/* [Gen2] A mission map's unit models (AC2 story missions part 2, 2026-12-17;
 * docs/research/gen2-missions.md "Unit models"). After the stage's own
 * objects the map's model stream holds one model per placement type, in the
 * order the placements first use the types; a few maps have one more object
 * before them. The last `count` models found are written, model k into
 * dirs[k] as a Gen 1 mission unit (acr_units_moa.h layout: skeleton.toml with
 * one node drawing piece0.obj, unit.mtl, texture-NN.png), assembled in their
 * rest pose, scaled by scale[k] and in Gen 1 model units (4 a world unit, as
 * the unit drawer takes them): the game's x, -y,
 * z (the game's unit drawer mirrors x: visual.obj's frame); models of fewer
 * than 4 meshes (props, markers) are skipped. Returns how many were written; sizes[k] gets the model's
 * half width and height (world units) for the unit's body box. */
int acr_ac2_stage_units(const uint8_t *data, size_t bytes, unsigned file_id, int count, const char *const *dirs,
                        const float *scale, int (*sizes)[2], char *err, size_t err_size);

#endif
