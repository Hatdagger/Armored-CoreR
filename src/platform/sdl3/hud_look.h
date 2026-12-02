/* The fight HUD's look, as the player sets it in SYSTEM > DISPLAY
 * (2026-12-01, asked for by players): the HUD's colour and how thick the
 * FCS lock sight is drawn. Presentation only: no SDL, nothing here changes
 * the fight, nothing is sent to the other player.
 *
 * HUD COLOR replaces what the HUD draws in green (the game's own colour,
 * and the standard) with another colour. Each green shade keeps its own
 * brightness, so dark and bright pieces stay apart. Red, yellow and orange
 * pieces (a lock, low AP, an empty weapon, the selected weapon, the
 * warnings) are never changed.
 *
 * LOCK SIGHT: SMALL is the sight as it always was (a hairline). MEDIUM and
 * LARGE fill a band inside that line: the sight's outer edge stays exactly
 * where it is, so the lock area on screen is the same at every size. */
#ifndef HUD_LOOK_H
#define HUD_LOOK_H

#include <stdint.h>

enum { HUD_LOOK_GREEN, HUD_LOOK_CYAN, HUD_LOOK_BLUE, HUD_LOOK_PURPLE, HUD_LOOK_PINK, HUD_LOOK_WHITE, HUD_LOOK_COLORS };
enum { HUD_LOOK_SIGHT_SMALL, HUD_LOOK_SIGHT_MEDIUM, HUD_LOOK_SIGHT_LARGE, HUD_LOOK_SIGHTS };

const char *hud_look_color_name(int color);
const char *hud_look_sight_name(int sight);

/* The colour the HUD draws in now (HUD_LOOK_GREEN at the start). */
void hud_look_set_color(int color);
int  hud_look_color(void);

/* A green HUD shade in colour `color`. HUD_LOOK_GREEN gives it back as it is. */
void hud_look_tint_as(int color, int r, int g, int b, uint8_t out[3]);
/* ... in the colour set with hud_look_set_color. */
void hud_look_tint(int r, int g, int b, uint8_t out[3]);

/* How wide the sight's band is, in HUD units (480 to the screen's height).
 * 0 for SMALL: the hairline only. MEDIUM is 1 PS1 pixel (2 units), LARGE 2
 * (4 units), and never under 2 / 4 real pixels: `units_per_pixel` is 480 /
 * the view's height in pixels (2 on a 240-line screen), so each step is
 * thicker than the one before on any screen. */
float hud_look_sight_width(int sight, float units_per_pixel);

/* The sight's inner outline: the convex outline (x, y), `n` corners (3 to
 * 16, either way round), moved `width` inward on every side, into (ix, iy).
 * No corner of it lies outside the outline. On a sight too small for the
 * width the band is made thinner. Returns the width used (0: no band). */
float hud_look_inset(const float *x, const float *y, int n, float width, float *ix, float *iy);

#endif
