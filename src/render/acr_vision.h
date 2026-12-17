/* COLOUR VISION (SYSTEM > ACCESSIBILITY, 2026-12-17; docs/ACCESSIBILITY.md):
 * every colour drawn on the HUD grid (the fight HUD, the menus, text and
 * tinted pictures) can go through a colour-blind safe palette. Pure maths,
 * no GL: the renderers call it per HUD vertex, the tests call it directly.
 *
 * STANDARD     as drawn.
 * RED-GREEN    (protan / deutan, the common kinds): greens become sky blue,
 *              reds a brighter vermilion, so the HUD's green and its red
 *              locks / low AP / bad values sit on the blue-orange axis.
 * BLUE-YELLOW  (tritan): yellows become near white, cyans and blues pink.
 *
 * Greys, near blacks and weak tints (the cream text, the steel panels) are
 * left as they are, so the menus keep their look. Nothing here touches the
 * 3D world or what happens in a fight. */
#ifndef ACR_VISION_H
#define ACR_VISION_H

#include <stdint.h>

enum { ACR_VISION_STANDARD, ACR_VISION_RED_GREEN, ACR_VISION_BLUE_YELLOW, ACR_VISION_COUNT };

void acr_vision_map(int mode, uint8_t *r, uint8_t *g, uint8_t *b);

#endif
