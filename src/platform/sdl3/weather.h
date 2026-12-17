/* Rain splashes and steam vents (2026-12-17, owner: "give users more eye
 * candy all around"; docs/GRAPHICS.md "RAIN and STEAM VENTS"). Not on the
 * disc: our own, part of GRAPHICS > VISUALS (UPGRADED).
 *
 * RAIN: on the rainy stages (weather_rain) the falling streaks are
 * atmos.h's ATMOS_RAIN; this file adds where they land: small rings
 * spreading on the floor around the camera, each with a drop jumping up.
 *
 * STEAM VENTS: a dark grate on the floor at a few hand-picked spots of the
 * industrial stages (Green Silo so far), breathing white steam in
 * slow bursts.
 *
 * Looks only. Nothing is kept from frame to frame but a small table of
 * floor heights: every view (split screen too) draws its own from the
 * clock, and the fight never knows. */
#ifndef ACR_WEATHER_H
#define ACR_WEATHER_H

#include "demo_stage.h"

/* 1 when it rains on this stage (stage_list.h ids). ACR_RAIN=1 / 0 forces
 * it on everywhere / off (test aid). */
int weather_rain(int stage_id);

/* Draws the splashes (when it rains) and the stage's vents into the
 * current 3D view, after the effects. `eye`, `fwd` as fx_draw's; `paused`
 * 1 holds everything still. ACR_VENTS=0: no vents; ACR_VENTS_AT="x,z;x,z"
 * puts vents there instead of the stage's own; ACR_VENTS_LOG=1 logs where
 * each stands (test aids). */
void weather_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused);

#endif
