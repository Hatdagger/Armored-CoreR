/* Photo mode's pictures (docs/REPLAYS.md, "Photo mode"): the frame as
 * drawn, as a clean picture or as a CRT would show it: cut to 4:3, brought
 * down to a 640 x 480 signal, a touch of the beam's softness, scanlines,
 * the shadow mask's stripes, the glass's curve and a slight glow. Saved
 * at 1280 x 960 so the lines stay sharp. No SDL: tests/test_photo_filter.c. */
#ifndef PHOTO_FILTER_H
#define PHOTO_FILTER_H

#include <stdint.h>

enum { PHOTO_CRT, PHOTO_CRT_FLAT, PHOTO_CLEAN, PHOTO_STYLES };

const char *photo_style_name(int style);

/* src: RGBA, sw x sh, rows bottom up when bottom_up (as GL reads them).
 * *out (malloc'd, RGBA top down, *ow x *oh); 0 if it couldn't. */
int photo_filter(const uint8_t *src, int sw, int sh, int bottom_up, int style, uint8_t **out, int *ow, int *oh);

#endif
