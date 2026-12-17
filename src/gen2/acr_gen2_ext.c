/* [Gen2] Extension parts in a Gen 1 fight: see acr_gen2_ext.h. */
#include "acr_gen2_ext.h"

#include <math.h>

void acr_gen2_ext_to_battle(acr_gen1_fighter *f, const acr_gen2_link *l)
{
    const acr_gen2_stats *s = &l->stats;
    f->gen2_ext_fired = 0;
    if (s->ext_kind < ACR_GEN2_EXT_RELATION) {   /* none, or a booster: the body's own */
        f->gen2_ext_kind = (uint8_t)s->ext_kind;
        f->gen2_ext_armed = 0;
        return;
    }
    f->gen2_ext_kind = (uint8_t)s->ext_kind;
    f->gen2_ext_armed = (uint8_t)(l->ac.ext_on && l->ac.ext_armed);
    f->gen2_ext_ammo = l->ac.ext_ammo;
    f->gen2_ext_points = (uint8_t)(s->ext_points > 0 ? s->ext_points : 1);
    f->gen2_ext_attack = (uint16_t)(s->ext_attack > 0 ? s->ext_attack : 0);
    f->gen2_ext_chance = (uint8_t)s->ext_chance;
    f->gen2_ext_miss = (uint8_t)s->ext_miss;
    f->gen2_ext_range = (int32_t)s->ext_range;
    f->gen2_ext_shot_energy = (uint16_t)s->ext_shot_energy;
    /* radians -> angle units (4096 a turn) */
    f->gen2_ext_angle = (uint16_t)lroundf(s->ext_angle * (4096.0f / 6.2831853f));
}

void acr_gen2_ext_from_battle(acr_gen1_fighter *f, acr_gen2_link *l)
{
    if (l->stats.ext_kind < ACR_GEN2_EXT_RELATION) return;
    l->ac.ext_ammo = f->gen2_ext_ammo;
    l->ac.ext_side = f->gen2_ext_side;
    if (f->gen2_ext_fired) acr_gen2_ext_fired(&l->ac);
    f->gen2_ext_fired = 0;
}

const char *acr_gen2_ext_state(const acr_gen2_link *l)
{
    const acr_gen2_stats *s = &l->stats;
    const acr_gen2_ac *a = &l->ac;
    switch (s->ext_kind) {
    case ACR_GEN2_EXT_BACK:
    case ACR_GEN2_EXT_DIVE:
        if (a->ext_on) return "BOOST";
        return a->charging || a->energy < s->ext_cost ? "NO EN" : "READY";
    case ACR_GEN2_EXT_RELATION:
    case ACR_GEN2_EXT_GUARD:
        if (!a->ext_ammo) return "EMPTY";
        if (!a->ext_on) return "OFF";
        return a->ext_handler == ACR_GEN2_EXTH_RELOAD ? "RELOAD" : "ON";
    default:
        return NULL;
    }
}

const char *acr_gen2_ext_type(const acr_gen2_link *l)
{
    switch (l->stats.ext_kind) {
    case ACR_GEN2_EXT_BACK: return "BACK BOOSTER";
    case ACR_GEN2_EXT_DIVE: return "DIVE BOOSTER";
    case ACR_GEN2_EXT_RELATION: return "RELATION MISSILE";
    case ACR_GEN2_EXT_GUARD: return l->stats.ext_shot_energy ? "ANTI LASER" : "ANTI MISSILE";
    default: return NULL;
    }
}
