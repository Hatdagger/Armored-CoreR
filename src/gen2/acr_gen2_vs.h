/* [Gen2] Gen 2 ACs in an online match (Phase B step B5, 2026-12-17).
 *
 * Offline, main.c moves a Gen 2 pilot's AC2 body around each battle step
 * (acr_gen2_link.h). Online the two PCs run the fight as one acr_gen1_match
 * and rollback goes back to a copy of it, so the AC2 bodies have to live in
 * the match too: this is a match extension (acr_gen1_match_ext) that does
 * what main.c does for the offline pilot, for fighters 0 and 1:
 *
 *  - before the battle step: the fighter's controls go to its AC2 body
 *    (OVER BOOST from acr_gen1_input.overboost), the blade only when AC2's
 *    rules allow a swing, the AC2 energy bar into the battle;
 *  - after it: energy weapons pay from that bar, the AC2 body moves (its
 *    blade press when the battle started a swing; a shield's raise / lower)
 *    and is written back into the Gen 1 AC.
 *
 * The AC2 maths are floats, as the game's, built without fused multiply-adds
 * (CMakeLists.txt) so a Windows PC and an Android handheld compute the same
 * bits; the desync check takes each body's position, speed, energy and state.
 *
 * Everything a PC needs is in the setup (the same on both PCs: each player's
 * AC2 build and gait). The fighters' AP, defence, heat and FCS are put in
 * the battle beforehand, as offline (acr_gen2_body_fit, acr_gen2_fcs_apply).
 */
#ifndef ACR_GEN2_VS_H
#define ACR_GEN2_VS_H

#include <stdint.h>

#include "acr_gen1_match.h"
#include "acr_gen2_link.h"

#define ACR_GEN2_VS_FIGHTERS 2

typedef struct acr_gen2_vs_setup {
    uint8_t        on[ACR_GEN2_VS_FIGHTERS];      /* fighter k flies an AC2 body */
    acr_gen2_build build[ACR_GEN2_VS_FIGHTERS];
    acr_gen2_gait  gait[ACR_GEN2_VS_FIGHTERS];
    acr_gen1_match_ext ext;                       /* acr_gen2_vs_init fills it in */
} acr_gen2_vs_setup;

/* What the match keeps (acr_gen1_match.ext_state). */
typedef struct acr_gen2_vs_state {
    acr_gen2_link link[ACR_GEN2_VS_FIGHTERS];
    acr_gen2_input in[ACR_GEN2_VS_FIGHTERS];      /* this step's AC2 buttons (target: NULL between steps) */
    uint8_t  live[ACR_GEN2_VS_FIGHTERS];          /* moving by AC2's rules this step */
    uint8_t  shield_press[ACR_GEN2_VS_FIGHTERS];
    uint16_t swing0[ACR_GEN2_VS_FIGHTERS];        /* the battle's swing before the step */
} acr_gen2_vs_state;

/* Sets up s->ext (the hooks, ctx = s); s must stay put for the match.
 * Then rules.ext = &s->ext. No fighter on: rules.ext can stay NULL. */
void acr_gen2_vs_init(acr_gen2_vs_setup *s);
static inline int acr_gen2_vs_any(const acr_gen2_vs_setup *s) { return s->on[0] || s->on[1]; }

/* The state in a match (NULL without the extension), for drawing: the AC2
 * body's pose, energy and speed for the HUD. */
static inline const acr_gen2_vs_state *acr_gen2_vs_of(const acr_gen1_match *m) {
    return m->ext ? (const acr_gen2_vs_state *)(const void *)m->ext_state : 0;
}

#endif
