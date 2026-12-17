/* [Gen2] Gen 2 ACs in an online match: see acr_gen2_vs.h. */
#include "acr_gen2_vs.h"

#include <string.h>

_Static_assert(sizeof(acr_gen2_vs_state) <= sizeof(((acr_gen1_match *)0)->ext_state),
               "acr_gen2_vs_state must fit the match's ext_state");

static const acr_gen2_vs_setup *setup_of(const acr_gen1_match_rules *r) {
    return (const acr_gen2_vs_setup *)r->ext->ctx;
}

static void vs_start(void *state, const acr_gen1_battle *b, const acr_gen1_match_rules *r) {
    acr_gen2_vs_state *st = state;
    const acr_gen2_vs_setup *s = setup_of(r);
    (void)b;
    memset(st, 0, sizeof *st);
    for (int k = 0; k < ACR_GEN2_VS_FIGHTERS; ++k)
        if (s->on[k]) acr_gen2_link_init(&st->link[k], &acr_gen2_tuning_ac2, &s->build[k], &s->gait[k]);
}

static void vs_pre(void *state, acr_gen1_battle *b, const acr_gen1_match_rules *r, acr_gen1_input in[],
                   acr_gen1_actions act[]) {
    acr_gen2_vs_state *st = state;
    const acr_gen2_vs_setup *s = setup_of(r);
    for (int k = 0; k < ACR_GEN2_VS_FIGHTERS && k < acr_gen1_battle_fighters(b); ++k) {
        acr_gen1_fighter *f = &b->f[k];
        acr_gen2_link *l = &st->link[k];
        st->live[k] = (uint8_t)(s->on[k] && f->ap > 0);
        memset(&st->in[k], 0, sizeof st->in[k]);
        st->shield_press[k] = 0;
        f->gen2_energy_on = st->live[k];
        if (!st->live[k]) { l->synced = 0; continue; }
        /* the controls go to the AC2 body, not to the Gen 1 rules */
        st->in[k] = acr_gen2_link_input(&in[k], in[k].overboost);
        in[k].move = in[k].turn = in[k].strafe = 0;
        in[k].boost = in[k].boost_tapped = in[k].cruise = 0;
        in[k].overboost = 0;
        /* a shield's arm: the same button raises and lowers it; a swing
         * only when AC2's rules allow one (main.c, the offline pilot) */
        st->shield_press[k] = (uint8_t)(l->stats.shield_drain && act[k].blade);
        if (act[k].blade && !acr_gen2_link_blade_ready(l)) act[k].blade = 0;
        st->swing0[k] = f->swing;
        f->gen2_energy = l->ac.energy;
        f->gen2_energy_max = l->stats.boost_max;
        f->gen2_charging = l->ac.charging;
        f->gen2_en_spent = 0;
    }
}

static void vs_post(void *state, acr_gen1_battle *b, const acr_gen1_match_rules *r) {
    acr_gen2_vs_state *st = state;
    for (int k = 0; k < ACR_GEN2_VS_FIGHTERS && k < acr_gen1_battle_fighters(b); ++k) {
        if (!st->live[k]) continue;
        acr_gen1_fighter *f = &b->f[k];
        acr_gen2_link *l = &st->link[k];
        if (f->gen2_en_spent) {   /* AC2 energy weapons pay from the AC2 bar */
            l->ac.energy -= f->gen2_en_spent;
            if (l->ac.energy < 0) l->ac.energy = 0;
            f->gen2_en_spent = 0;
        }
        acr_gen2_input in = st->in[k];
        acr_gen2_target tg;
        in.blade = (uint8_t)((!st->swing0[k] && f->swing) || st->shield_press[k]);
        const int t = acr_gen1_battle_target(b, k);
        if (t >= 0 && t < acr_gen1_battle_fighters(b)) {   /* locked on an AC */
            acr_gen2_link_target(&tg, &b->f[t].ac);
            in.target = &tg;
        }
        acr_gen2_link_step(l, &f->ac, &in, b->step_rate > 0 ? b->step_rate : 60, b->stage, r->arena_half);
        f->gen2_shield_up = l->ac.shield_up;   /* the battle blocks with it */
        st->in[k].target = NULL;
    }
}

static uint32_t mixf(uint32_t h, float v) {
    uint32_t u;
    memcpy(&u, &v, sizeof u);
    for (int i = 0; i < 4; ++i) { h ^= (u >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}
static uint32_t mixi(uint32_t h, int32_t v) {
    const uint32_t u = (uint32_t)v;
    for (int i = 0; i < 4; ++i) { h ^= (u >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}

static uint32_t vs_hash(const void *state, int k) {
    const acr_gen2_vs_state *st = state;
    if (k < 0 || k >= ACR_GEN2_VS_FIGHTERS) return 0;
    const acr_gen2_link *l = &st->link[k];
    const acr_gen2_ac *a = &l->ac;
    uint32_t h = 2166136261u;
    h = mixf(h, a->x); h = mixf(h, a->y); h = mixf(h, a->z);
    h = mixf(h, a->vx); h = mixf(h, a->vy); h = mixf(h, a->vz);
    h = mixf(h, a->yaw);
    h = mixi(h, a->energy); h = mixi(h, a->state); h = mixi(h, a->charging); h = mixi(h, a->ob_charge);
    h = mixi(h, a->shield_up); h = mixi(h, a->blade_wait);
    h = mixi(h, l->frame_acc); h = mixi(h, l->synced); h = mixi(h, l->ob_pending); h = mixi(h, l->blade_pending);
    h = mixi(h, st->live[k]);
    return h;
}

void acr_gen2_vs_init(acr_gen2_vs_setup *s) {
    s->ext.start = vs_start;
    s->ext.pre = vs_pre;
    s->ext.post = vs_post;
    s->ext.hash = vs_hash;
    s->ext.ctx = s;
}
