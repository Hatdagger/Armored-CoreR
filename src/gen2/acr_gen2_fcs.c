/* Gen 2 FCS on Gen 1 weapons: see acr_gen2_fcs.h. */
#include "acr_gen2_fcs.h"

#include <math.h>

int32_t acr_gen2_fcs_angle(int degrees)
{
    if (degrees <= 0) return 0;
    const long a = lround(degrees * 4096.0 / 360.0);
    return (int32_t)(a > 1024 ? 1024 : a);
}

static uint16_t angle_u16(int degrees) { return (uint16_t)acr_gen2_fcs_angle(degrees); }

int acr_gen2_fcs_apply(const acr_gen2_fcs *fcs, const acr_gen2_weapon_lock *lk, acr_gen1_weapon *w)
{
    if (!fcs || !fcs->ok || !lk || !w || lk->lock_class < 0 || lk->lock_class > 3) return 0;
    if (w->kind == ACR_GEN1_BLADE) return 0;
    if (!lk->max_locks) {   /* AC2: rockets, the flamethrower: no lock at all */
        w->box_w = w->box_h = w->inner_w = w->inner_h = 0;
        w->lock_ms = 0;
        return 1;
    }
    const acr_gen2_fcs_class *c = &fcs->cls[lk->lock_class];
    /* Lock range: the smaller of the class's and the weapon's own (w->range
     * is already the AC2 range in world units, acr-import). */
    const long cr = lround(c->range_m * ACR_GEN2_FCS_WORLD_PER_M);
    w->lock_range = cr > 0 && cr < w->range ? (int32_t)cr : w->range;
    w->box_h = angle_u16(c->box_v);
    w->box_w = angle_u16(c->box_h);
    w->inner_h = angle_u16(c->inner_v);
    w->inner_w = angle_u16(c->inner_h);
    if (!w->box_w) w->box_w = 1;   /* keep "locks" (box_w 0 = never) */
    /* Missiles: ticks on target per lock = the class time x the weapon's
     * percentage, AC2 frames to Gen 1 steps (22.003 a second). */
    if (w->kind == ACR_GEN1_MISSILE && c->time > 0 && lk->time_pct) {
        const long t = lround(c->time * (double)lk->time_pct / 100.0 * 22.003 / 60.0);
        w->lock_ticks = (uint8_t)(t < 1 ? 1 : t > 254 ? 254 : t);
    }
    unsigned most = lk->max_locks;
    if (fcs->max_locks && most > fcs->max_locks) most = fcs->max_locks;
    if (w->kind == ACR_GEN1_MISSILE) w->max_locks = (uint8_t)most;
    return 1;
}
