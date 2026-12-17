/* Warning lights (2026-12-17, owner: "give users more eye candy all
 * around"; docs/GRAPHICS.md "WARNING LIGHTS"): a slow red blinking light on
 * top of each tall structure of an open-air stage (towers, pillars, roof
 * corners, wall ends), as real masts carry. Not on the disc: our own, part
 * of GRAPHICS > VISUALS (UPGRADED).
 *
 * The tops are found from the stage's own drawn faces when it is first
 * seen (the highest point of each 1,200-unit square that stands clear of
 * its neighbours and well above the ground), at most 14, the tallest
 * first. Looks only: nothing in the fight reads them. */
#ifndef ACR_BEACONS_H
#define ACR_BEACONS_H

#include "demo_stage.h"

/* Draws them into the current 3D view, after the effects. `eye`, `fwd` as
 * fx_draw's; `paused` 1 holds the blinking. ACR_BEACONS=0: none; ACR_BEACONS_LOG=1 logs the tops found (test aids). */
void beacons_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused);

#endif
