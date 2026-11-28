/* Gen 1 root motion: how animations move the AC (walking, strafing, the
 * jump take-off). Tracks come from the player's own disc (acr-import writes
 * them to <out>/motion); nothing here is game data.
 *
 * A track is a list of keys: frame, and the root's displacement since the
 * animation began, in 1/4 world units. Between two keys the game spreads the
 * displacement over the frames in between with a small integer stepper
 * (EXE 0x800135DC, run each step by VS engine 0x80054FF8), so a walk of 249
 * over 2 frames moves 125 then 124. acr_gen1_stepper reproduces it exactly. */
#ifndef ACR_GEN1_ANIM_H
#define ACR_GEN1_ANIM_H

#include <stdint.h>

typedef struct acr_gen1_root_key {
    uint16_t frame;
    int16_t  x, y, z;
} acr_gen1_root_key;

typedef struct acr_gen1_root_track {
    uint16_t length;                 /* frames */
    uint16_t count;
    const acr_gen1_root_key *keys;
    /* The animation record's two header words (motion files: `header`):
     * the most one loaded span may move sideways / up, in track units,
     * when it starts between two keys (acr_gen1_root_span_at). 0 = none. */
    uint16_t limit_xz, limit_y;
} acr_gen1_root_track;

/* The game's per-axis stepper: spreads `total` over `frames` steps. */
typedef struct acr_gen1_stepper {
    int16_t step, step_alt;          /* the two step sizes it alternates between */
    int16_t counter, dec, frames;
} acr_gen1_stepper;

void    acr_gen1_stepper_init(acr_gen1_stepper *s, int frames, int total);
int16_t acr_gen1_stepper_next(acr_gen1_stepper *s);

/* Key span that `frame` falls in: the displacement from the previous key
 * (or the start) to the next key, and the number of frames it covers.
 * Returns 0 past the end of the track. */
int acr_gen1_root_span(const acr_gen1_root_track *t, unsigned frame,
                       int32_t delta[3], unsigned *frames);

/* The same as the game's loader does it (VS engine 0x800542D4), for an
 * animation that may be entered part-way (a walk changing direction keeps
 * its frame, 0x80054B30):
 * - frame 0, or a frame on a key: the displacement to the next key;
 * - a frame between two keys: the displacement of the span *after* the
 *   next key (of this span, when that key is the last), stretched over the
 *   frames left to that span's end: x frames left / the span's frames;
 *   then each axis is cut to the track's limits, and if one was cut the
 *   frames are cut by the same ratio (lengths by the game's square root).
 * Returns 0 past the end of the track. */
int acr_gen1_root_span_at(const acr_gen1_root_track *t, unsigned frame,
                          int32_t delta[3], unsigned *frames);

/* The game's square root (the PlayStation library's SquareRoot0, boot
 * program 0x80028E74): the top eight bits of v pick a table value, so the
 * result is a little under or over the true root (5,320 comes out between
 * 5,320 and 5,341). The movement code measures speeds with it, which is
 * why a ground boost's top speed wobbles as it does on the console. */
uint32_t acr_gen1_sqrt0(uint32_t v);

#endif
