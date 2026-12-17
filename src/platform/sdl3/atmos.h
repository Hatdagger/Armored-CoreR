/* Stage atmosphere (2026-12-17, owner: "give users more eye candy all
 * around"; docs/GRAPHICS.md "ATMOSPHERE"): small things drifting through
 * the air of a fight, by stage: snow on the snow stages, sand on the
 * deserts, bubbles on the seabed, dust motes indoors, embers at dusk,
 * leaves and pollen in the green stages, ice glints in space. Not on the
 * disc: our own, part of GRAPHICS > VISUALS (UPGRADED).
 *
 * Looks only. Nothing is kept from frame to frame: each speck's place is
 * worked out from the clock and the eye, in a box that travels with the
 * camera, so every view (split screen too) draws its own and the fight
 * never knows. */
#ifndef ACR_ATMOS_H
#define ACR_ATMOS_H

enum {
    ATMOS_NONE, ATMOS_SNOW, ATMOS_SAND, ATMOS_BUBBLES, ATMOS_MOTES, ATMOS_EMBERS, ATMOS_LEAVES, ATMOS_POLLEN,
    ATMOS_GLINTS, ATMOS_SPRAY, ATMOS_ASH, ATMOS_RAIN, ATMOS_KINDS
};

/* What drifts on a stage (stage_list.h ids; mission maps: the deserts
 * only). ACR_ATMOS=<kind number> forces one for tests. */
int atmos_kind(int stage_id);

/* Draws it into the current 3D view, after the effects (see-through).
 * `eye` and `fwd` as fx_draw's; `paused` 1 holds everything still. */
void atmos_draw(int kind, const float eye[3], const float fwd[3], int paused);

#endif
