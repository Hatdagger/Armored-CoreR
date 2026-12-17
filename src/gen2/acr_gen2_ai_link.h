/* [Gen2] Armored Core 2's own arena AI (acr_gen2_ai.h) flying a Gen 2 body
 * in the Gen 1 battle (acr_gen2_link.h).
 *
 * Each Gen 1 step the pilot:
 *  - tells the AI what AC2's game would: its own AC2 body (the link), the
 *    target and the stage's area, in AC2 units and axes,
 *  - runs the AI once for each AC2 frame the step holds (60 a second),
 *  - and turns its pad (AC2's default layout) back into the Gen 1 controls
 *    the link and the battle read: held buttons from the last frame, the
 *    presses (fire, change weapon, blade / shield, overboost) from any.
 *
 * The pilot data is the Raven's 0x2000 bytes from the disc (acr-import
 * writes them as ac2-ai.bin beside raven.toml). Gen 2 project. */
#ifndef ACR_GEN2_AI_LINK_H
#define ACR_GEN2_AI_LINK_H
#include <stddef.h>
#include <stdint.h>
#include "acr_gen2_ai.h"
#include "acr_gen2_link.h"
#include "acr_gen1_battle.h"

typedef struct acr_gen2_ai_pilot {
    acr_gen2_ai ai;
    uint8_t  data[ACR_GEN2_AI_PILOT_BYTES];
    uint8_t  loaded, started;
    int32_t  frame_acc;                     /* AC2 frames owed, in 1/rate parts */
    int32_t  link_frames;                   /* the link's frame count last step (a drop = a new round) */
    int32_t  ap_seen[2];                    /* own and the target's AP last step (hit learning) */
    int8_t   wmap[ACR_GEN2_AI_WEAPONS];     /* the AI's weapon i = the fighter's weapon wmap[i] */
    uint8_t  weapons;
    uint32_t seed;
    const acr_gen1_stage *stage;            /* for the ray (the missile dodge) */
    uint8_t  ext_press;                     /* [Gen2] the last step pressed L3 (the extension):
                                             * the caller gives it to the link's input */
} acr_gen2_ai_pilot;

/* The pilot data (ac2-ai.bin). 1 if it is the right size. */
int acr_gen2_ai_pilot_load(acr_gen2_ai_pilot *p, const uint8_t *bytes, size_t n, uint32_t seed);

/* One Gen 1 step of step_rate a second for fighter `me`, whose AC2 body is
 * `l`: writes its controls into *in and *act and the overboost press into
 * *ob (1 = press). Call before acr_gen2_link_step. */
void acr_gen2_ai_pilot_step(acr_gen2_ai_pilot *p, const acr_gen1_battle *b, int me, const acr_gen2_link *l,
                            int step_rate, acr_gen1_input *in, acr_gen1_actions *act, int *ob);
#endif
