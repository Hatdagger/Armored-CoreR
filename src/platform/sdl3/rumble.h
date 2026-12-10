/* Controller vibration (SYSTEM > SETTINGS > SOUND > VIBRATION, 0..10, 7 as
 * standard): a controller shakes when its player's AC takes damage, harder
 * for bigger hits, and a long shake when the AC goes down. Presentation
 * only: it reads AP after the fight steps and never changes the fight.
 * No OS calls here (tests/test_rumble.c); main.c hands the result to
 * SDL_RumbleGamepad. */
#ifndef RUMBLE_H
#define RUMBLE_H

#include <stdint.h>

typedef struct rumble_out {
    uint16_t low, high;   /* motor strengths, 0..0xFFFF (SDL_RumbleGamepad) */
    uint32_t ms;          /* 0: no shake */
} rumble_out;

/* The shake for one AC whose AP went from prev_ap to ap (full AP ap_max) at
 * strength level 0..10 (0 off). No loss (or a new fight's higher AP): none. */
rumble_out rumble_for_hit(int32_t prev_ap, int32_t ap, int32_t ap_max, int level);

#endif
