/* Sky life (2026-12-17, owner: "give users more eye candy all around ...
 * things to look at"; docs/GRAPHICS.md "SKY LIFE"): things going on in a
 * stage's sky, far from the fight. Birds and a high aircraft with its
 * trail under a blue sky, stars and shooting stars at night and in space,
 * a blinking aircraft over the night city, a satellite in space, the
 * flashes and tracer fire of a battle on the horizon of the war-torn
 * stages, and shafts of light under water. Not on the disc: our own, part
 * of GRAPHICS > VISUALS (UPGRADED).
 *
 * Looks only, and only on stages with our own backdrop sky
 * (demo_stage.backdrop). Everything is placed on the sky itself (it turns
 * with the eye but never comes nearer), worked out from a clock each
 * frame, nothing kept: the stage is drawn over it, so walls and ACs hide
 * it, and the fight never knows. */
#ifndef ACR_SKYLIFE_H
#define ACR_SKYLIFE_H

#include "demo_stage.h"

/* Draws it into the current 3D view: right after demo_stage_draw_sky,
 * before the stage. `eye` as the sky's; `paused` 1 holds it still.
 * Test aids: ACR_SKYLIFE=0 none; ACR_SKYLIFE_T=<seconds> starts its clock
 * there (birds cross from 2 s, the aircraft from 30 s);
 * ACR_SKYLIFE_AHEAD=1 puts each crossing and one battle front in front of
 * the camera (`fwd`, the way it looks); ACR_CAM_UP=<units> (main.c) tips the
 * camera up at the sky. */
void skylife_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused);

#endif
