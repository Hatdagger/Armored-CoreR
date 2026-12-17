#include <stdio.h>
#include "acr_gen1_match.h"

#include <string.h>

/* A knock-out (or leaving the area) settles 12 Gen 1 ticks after it. */
#define SETTLE_MS (12 * 1000 / 22)

/* Fresh pilots for a round: seeded from the rules and the round number. */
static void start_ai(acr_gen1_match *m, const acr_gen1_match_rules *r) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) {
        if (!(r->ai_mask >> k & 1)) { memset(&m->ai[k], 0, sizeof m->ai[k]); continue; }
        acr_gen1_ai_init(&m->ai[k], &r->ai[k], r->ai_seed + 0x1234u + (uint32_t)k * 977u + (uint32_t)m->round * 7919u);
    }
}

/* The battle's step with the extension's hooks around it (rules.ext). */
static void battle_step(acr_gen1_match *m, const acr_gen1_match_rules *r, const acr_gen1_input in[],
                        const acr_gen1_actions act[]) {
    if (!r->ext) { acr_gen1_battle_step(&m->b, in, act); return; }
    acr_gen1_input i2[ACR_GEN1_MAX_FIGHTERS];
    acr_gen1_actions a2[ACR_GEN1_MAX_FIGHTERS];
    memcpy(i2, in, sizeof i2);
    memcpy(a2, act, sizeof a2);
    if (r->ext->pre) r->ext->pre(m->ext_state, &m->b, r, i2, a2);
    acr_gen1_battle_step(&m->b, i2, a2);
    if (r->ext->post) r->ext->post(m->ext_state, &m->b, r);
}

static void start_ext(acr_gen1_match *m, const acr_gen1_match_rules *r) {
    m->ext = r->ext;
    memset(m->ext_state, 0, sizeof m->ext_state);
    if (r->ext && r->ext->start) r->ext->start(m->ext_state, &m->b, r);
}

void acr_gen1_match_init(acr_gen1_match *m, const acr_gen1_battle *start, const acr_gen1_match_rules *r) {
    memset(m, 0, sizeof *m);
    m->b = *start;
    /* Each round starts on a Gen 1 tick boundary, whatever the caller's fight
     * was doing before (a phase left over from earlier play differs between
     * PCs and would put the two machines' 22-a-second ticks on different steps). */
    m->b.tick_phase = 0;
    m->round_ms = r->round_ms;
    m->round = 1;
    m->live_ms = r->intro_ms > 0 ? -r->intro_ms : 0;   /* the intro: the first round only */
    acr_gen1_battle_retarget(&m->b);
    start_ai(m, r);
    start_ext(m, r);
}

static void next_round(acr_gen1_match *m, const acr_gen1_battle *start, const acr_gen1_match_rules *r) {
    m->b = *start;
    m->b.tick_phase = 0;
    acr_gen1_battle_retarget(&m->b);
    m->round_ms = r->round_ms;
    m->ko_ms = m->over_ms = m->live_ms = 0;
    m->round_over = m->result = m->time_up = 0;
    m->b.over = 0;
    if (m->round < 255) ++m->round;
    start_ai(m, r);
    start_ext(m, r);
}

/* The open floor's square walls (the shown position too, so drawing stops there). */
static void floor_walls(acr_gen1_match *m, int32_t half) {
    if (m->b.stage || half <= 0) return;
    const int32_t lim = half * 64;
    for (int k = 0; k < acr_gen1_battle_fighters(&m->b); ++k) {
        acr_gen1_ac *q = &m->b.f[k].ac;
        int32_t *const xs[3] = { &q->x, &q->px, &q->sx }, *const zs[3] = { &q->z, &q->pz, &q->sz };
        for (int c = 0; c < 3; ++c) {
            if (*xs[c] > lim) { *xs[c] = lim; q->vx = 0; }
            if (*xs[c] < -lim) { *xs[c] = -lim; q->vx = 0; }
            if (*zs[c] > lim) { *zs[c] = lim; q->vz = 0; }
            if (*zs[c] < -lim) { *zs[c] = -lim; q->vz = 0; }
        }
    }
}

void acr_gen1_match_step(acr_gen1_match *m, const acr_gen1_battle *start, const acr_gen1_match_rules *r,
                         const acr_gen1_input in[], const acr_gen1_actions act[]) {
    const int32_t step = m->b.step_ms;
    const int n = acr_gen1_battle_fighters(&m->b);
    ++m->frame;
    if (m->round_over) {
        /* Controls let go: the ACs drop to the ground where they are. */
        m->over_ms += step;
        if (r->next_round_ms > 0 && m->over_ms >= r->next_round_ms) {
            next_round(m, start, r);
            return;
        }
        static const acr_gen1_input no_in[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        static const acr_gen1_actions no_act[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        battle_step(m, r, no_in, no_act);
        floor_walls(m, r->arena_half);
        return;
    }
    if (m->live_ms < 0 && m->live_ms >= -r->intro_ms + ACR_GEN1_INTRO_SKIP_MS) {
        /* The intro: any player's skip jumps everyone to READY (the same
         * step on both PCs, as it comes from the shared controls). */
        for (int k = 0; k < n && (k < 2 || (r->human_mask >> k & 1)); ++k)
            if (!(r->ai_mask >> k & 1) && acr_gen1_intro_skip(&in[k], &act[k])) { m->live_ms = 0; break; }
    }
    if (m->live_ms < ACR_GEN1_READY_MS) {
        /* READY (and the intro before it): the world runs, nobody's controls (AI included), no clock. */
        m->live_ms += step;
        static const acr_gen1_input no_in[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        static const acr_gen1_actions no_act[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        memset(m->shown_in, 0, sizeof m->shown_in);
        battle_step(m, r, no_in, no_act);
        floor_walls(m, r->arena_half);
        return;
    }
    if (m->live_ms < ACR_GEN1_READY_MS + ACR_GEN1_GO_MS) m->live_ms += step;   /* GO still showing */
    if (r->round_ms > 0) {
        m->round_ms -= step;
        if (m->round_ms < 0) m->round_ms = 0;
    }
    const int time_up = r->round_ms > 0 && m->round_ms <= 0;
    const int res = acr_gen1_battle_result(&m->b, time_up);
    if (!res) m->ko_ms = 0;      /* back in the area before it settled */
    if (res && (time_up || (m->ko_ms += step) >= SETTLE_MS)) {
        m->round_over = 1;
        m->b.over = 1;          /* nothing does damage from here on */
        m->result = (uint8_t)res;
        m->time_up = (uint8_t)time_up;
        if (res == 1 || res == 2) if (m->wins[res - 1] < 255) ++m->wins[res - 1];
        return;
    }
    /* Players' controls, and the computer pilots' for their ACs. */
    acr_gen1_input use_in[ACR_GEN1_MAX_FIGHTERS];
    acr_gen1_actions use_act[ACR_GEN1_MAX_FIGHTERS];
    memset(use_in, 0, sizeof use_in);
    memset(use_act, 0, sizeof use_act);
    const int32_t half = r->ai_half ? r->ai_half : r->arena_half;
    for (int k = 0; k < n; ++k) {
        if (r->ai_mask >> k & 1) {
            acr_gen1_ai_step(&m->ai[k], &m->b, k, half, &use_in[k], &use_act[k]);
            if (r->follow_mask >> k & 1) acr_gen1_match_follow(&m->b, k, r->human_mask, &use_in[k]);
        }
        else if (r->human_mask ? (r->human_mask >> k & 1) : (k < 2 || !r->ai_mask)) { use_in[k] = in[k]; use_act[k] = act[k]; }
    }
    memcpy(m->shown_in, use_in, sizeof m->shown_in);
    battle_step(m, r, use_in, use_act);
    floor_walls(m, r->arena_half);
}

void acr_gen1_match_follow(const acr_gen1_battle *b, int w, uint16_t players, acr_gen1_input *in) {
    const acr_gen1_fighter *f = &b->f[w];
    if (f->ap <= 0 || f->swing || b->over) return;
    const int n = acr_gen1_battle_fighters(b);
    const int team = acr_gen1_battle_team(b, w);
    /* an enemy close by: the pilot fights it */
    for (int k = 0; k < n; ++k) {
        if (k == w || b->f[k].ap <= 0 || acr_gen1_battle_team(b, k) == team) continue;
        const int64_t dx = (b->f[k].ac.x - f->ac.x) / 64, dz = (b->f[k].ac.z - f->ac.z) / 64;
        if (dx * dx + dz * dz < 7000LL * 7000LL) return;
    }
    if (f->sees_units)
        for (int u = 0; u < b->units; ++u) {
            const acr_gen1_unit *q = &b->unit[u];
            if (!q->active || q->down || (int)(q->team & 1) == (team & 1)) continue;
            const int64_t dx = (q->x - f->ac.x) / 64, dz = (q->z - f->ac.z) / 64;
            if (dx * dx + dz * dz < 7000LL * 7000LL) return;
        }
    int lead = -1;
    int64_t best = 0;
    for (int k = 0; k < n; ++k) {
        if (k == w || !(players >> k & 1) || b->f[k].ap <= 0 || acr_gen1_battle_team(b, k) != team) continue;
        const int64_t dx = (b->f[k].ac.x - f->ac.x) / 64, dz = (b->f[k].ac.z - f->ac.z) / 64;
        if (lead < 0 || dx * dx + dz * dz < best) { lead = k; best = dx * dx + dz * dz; }
    }
    if (lead < 0 || best <= 1800LL * 1800LL) return;
    const int64_t dx = (b->f[lead].ac.x - f->ac.x) / 64, dz = (b->f[lead].ac.z - f->ac.z) / 64;
    /* facing (sin, cos): ahead = dot, to the right = side (a positive turn) */
    const int64_t s = acr_gen1_sin(f->ac.yaw), c = acr_gen1_cos(f->ac.yaw);
    const int64_t dot = (s * dx + c * dz) / 4096, side = (c * dx - s * dz) / 4096;
    /* |angle| under ~5 degrees: straight on; under ~61: walk; under ~35: may boost
     * (compared as squares against the distance: dot^2 > k^2 d^2) */
    const int64_t d2 = best;
    in->turn = (int8_t)(side * side * 10000 > d2 * 85 || dot < 0 ? (side >= 0 ? 1 : -1) : 0);
    const int ahead61 = dot > 0 && dot * dot * 10000 > d2 * 2275;
    const int ahead35 = dot > 0 && dot * dot * 10000 > d2 * 6710;
    in->move = (int8_t)(ahead61 ? 1 : 0);
    in->strafe = 0;
    in->boost = (uint8_t)(d2 > 4000LL * 4000LL && ahead35 && !f->ac.drained &&
                          (int64_t)f->ac.energy * 5 > (int64_t)f->def->stats.energy_capacity * 2);
}

/* FNV-1a over 32-bit values. */
static uint32_t mix(uint32_t h, int32_t v) {
    const uint32_t u = (uint32_t)v;
    for (int i = 0; i < 4; ++i) { h ^= (u >> (i * 8)) & 0xFFu; h *= 16777619u; }
    return h;
}

/* One walk over the match feeds the overall check (the value online play
 * compares, unchanged) and a tally per section, so a mismatch can say what
 * differs (2026-11-30: "first different at step 60" alone did not). */
typedef struct hash_ctx { uint32_t all; uint32_t sec[ACR_GEN1_HASH_SECTIONS]; int cur; } hash_ctx;

static void feed(hash_ctx *c, int32_t v) {
    c->all = mix(c->all, v);
    c->sec[c->cur] = mix(c->sec[c->cur], v);
}

static void ctx_init(hash_ctx *c) {
    c->all = 2166136261u;
    for (int i = 0; i < ACR_GEN1_HASH_SECTIONS; ++i) c->sec[i] = 2166136261u;
    c->cur = 0;
}


static void walk(const acr_gen1_match *m, hash_ctx *c) {
#define H(v) feed(c, (int32_t)(v))
#define SEC(id) (c->cur = (id))
    SEC(ACR_SEC_CLOCK);
    H(m->frame); H(m->round_ms); H(m->ko_ms); H(m->over_ms); H(m->live_ms);
    H(m->round_over); H(m->b.over); H(m->result); H(m->time_up); H(m->round); H(m->wins[0]); H(m->wins[1]);
    const acr_gen1_battle *b = &m->b;
    SEC(ACR_SEC_BATTLE);
    H(b->rng); H(b->tick_phase);
    H(b->count); H(b->targeted);
    for (int i = 0; i < acr_gen1_battle_fighters(b); ++i) {
        const acr_gen1_fighter *f = &b->f[i];
        const acr_gen1_ac *a = &f->ac;
        const int pk = i < 4 ? i : 3;
        SEC(ACR_SEC_P_MOVE + pk * 3);
        H(a->x); H(a->y); H(a->z); H(a->vx); H(a->vy); H(a->vz);
        H(a->yaw); H(a->turn_rate); H(a->pitch_fine); H(a->pitch); H(a->coast); H(a->energy);
        H(a->drained); H(a->boost_was_down); H(a->boost_released); H(a->state); H(a->timer);
        H(a->vy_at_touchdown); H(a->landing_pause); H(a->landing_soft); H(a->anim); H(a->anim_frame); H(a->span_left);
        H(a->gb); H(a->gb_want); H(a->gb_count); H(a->gb_held); H(a->gb_left); H(a->gb_mx); H(a->gb_my); H(a->gb_mz);
        H(a->gb_my2); H(a->gb_cut); H(a->gb_vy); H(a->land_drift); H(a->air_dir); H(a->turn_spot); H(a->liftoff);
        H(a->soft_stand);
        H(a->phase);
        H(a->walk_acc); H(a->look_hold); H(a->walk_done_x); H(a->walk_done_z);
        if (m->ext && m->ext->hash) H(m->ext->hash(m->ext_state, i));   /* [Gen2] its AC2 body (none: as before) */
        for (int s = 0; s < 3; ++s) {
            const acr_gen1_stepper *st = &a->step[s];
            H(st->step); H(st->step_alt); H(st->counter); H(st->dec); H(st->frames);
        }
        SEC(ACR_SEC_P_WEAPONS + pk * 3);
        H(f->ap); H(f->current); H(f->locked); H(f->locks); H(f->lock_count);
        for (int w = 0; w < ACR_GEN1_MAX_WEAPONS; ++w) H(f->ammo[w]);
        H(f->cooldown); H(f->hold_left); H(f->lock_wait); H(f->lock_lead); H(f->lead_yaw); H(f->lead_pitch);
        H(f->cursor_yaw); H(f->cursor_pitch); H(f->volley_ticks); H(f->seek1);
        for (int k = 0; k < f->locks && k < ACR_GEN1_MAX_LOCKS; ++k) H(f->lock_on[k]);
        H(f->swing); H(f->swing_hits); H(f->lunge_done); H(f->swing_target); H(f->lunge_x); H(f->lunge_z); H(f->air_swing); H(f->blade_hit_seq);
        H(f->kneeling); H(f->human_plus); H(f->kneel_ms); H(f->stand_ms); H(f->switch_pending); H(f->switch_to);
        H(f->stagger); H(f->knock_x); H(f->knock_z);
        H(f->intercept_burst); H(f->intercept_shot); H(f->intercept_at[0]); H(f->intercept_at[1]); H(f->intercept_at[2]); H(f->intercept_at_ok); H(f->blade_at[0]); H(f->blade_at[1]); H(f->blade_at[2]); H(f->blade_at_ok); H(f->hit_flash); H(f->last_missile); H(f->burst_left); H(f->jam_ticks);
        H(f->cam_pitch); H(f->cam_yaw); H(f->team); H(f->target);
        SEC(ACR_SEC_P_AI + pk * 3);
        const acr_gen1_ai *ai = &m->ai[i];
        H(ai->rng); H(ai->think_ms); H(ai->move); H(ai->strafe); H(ai->strafe_ms); H(ai->boost);
        H(ai->boost_ms); H(ai->hop); H(ai->fire); H(ai->want_locks); H(ai->want_weapon); H(ai->switch_ms);
        H(ai->blade_ms); H(ai->plant_ms); H(ai->aim_error); H(ai->last_ap); H(ai->hurt_ms); H(ai->prev_boost);
        /* the original brain (acr_gen1_ai_orig.c) */
        H(ai->brain); H(ai->o.style); H(ai->o.frame); H(ai->o.at); H(ai->o.cur); H(ai->o.cur_start); H(ai->o.lost);
        H(ai->o.wpick); H(ai->o.side); H(ai->o.fire_q); H(ai->o.tick_acc); H(ai->o.boost_frames); H(ai->o.dodge_frames);
        for (int q = 0; q < ACR_GEN1_AI_ORIG_TUNES; ++q) H(ai->o.learned[q]);
        for (int q = 0; q < 3; ++q) H(ai->o.desire[q]);
    }
    SEC(ACR_SEC_SHOTS);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active) continue;
        H(k); H(s->owner); H(s->weapon); H(s->missile); H(s->flags);
        H(s->x); H(s->y); H(s->z); H(s->vx); H(s->vy); H(s->vz);
        H(s->travelled); H(s->fuse); H(s->yaw); H(s->pitch); H(s->age); H(s->ignition); H(s->split); H(s->target);
        H(s->attack);
        if (s->mine) { H(s->mine); H(s->mine_speed); H(s->mine_bob); H(s->mine_bob_step); }   /* mines only: other hashes as before */
        if (s->eac) H(s->eac);                         /* enemy-AC shots only: other hashes as before */
    }
    SEC(ACR_SEC_UNITS);
    H(b->units);
    for (int u = 0; u < b->units; ++u) {
        const acr_gen1_unit *un = &b->unit[u];
        H(un->active); H(un->x); H(un->z); H(un->yaw); H(un->ap); H(un->state); H(un->state_ticks);
        H(un->burst); H(un->gun_yaw); H(un->gun_pitch); H(un->down); H(un->target);
        H(un->y); H(un->wait);
        if (un->eac) {                                 /* enemy ACs only (acr_gen1_battle.c "enemy-ac") */
            H(un->eac_mode); H(un->eac_set); H(un->eac_weapon); H(un->eac_air); H(un->cmd);
            H(un->fvx); H(un->fvy); H(un->fvz);
            H(un->eac_held); H(un->eac_shots); H(un->eac_wait); H(un->eac_lock_t); H(un->eac_locks);
            H(un->eac_hit); H(un->eac_hit_t); H(un->eac_stun);
            H(un->anim); H(un->anim_frame); H(un->eac_boost); H(un->eac_land);
            H(un->eac_goal_pt); H(un->eac_wp);
        }
    }
    SEC(ACR_SEC_MISSION);
    H(b->mission.phase); H(b->mission.timer); H(b->mission.flags); H(b->mission.result);
    H(b->mission.end_ticks);
    if (b->mission.map) { H(b->mission.clock); H(b->mission.timer2); H(b->mission.step); }   /* mission maps only: an arena fight hashes as before */
#undef H
#undef SEC
}

uint32_t acr_gen1_match_hash(const acr_gen1_match *m) {
    hash_ctx c;
    ctx_init(&c);
    walk(m, &c);
    return c.all;
}

/* What each fighter was built with: not part of the step check (it never
 * changes), but both machines must agree on it from the start. */
static void setup(const acr_gen1_match *m, hash_ctx *c) {
#define H(v) feed(c, (int32_t)(v))
    const acr_gen1_battle *b = &m->b;
    for (int i = 0; i < acr_gen1_battle_fighters(b) && i < 4; ++i) {
        const acr_gen1_fighter *f = &b->f[i];
        c->cur = ACR_SEC_P_BUILD + i;
        H(f->ap_max); H(f->shell_factor); H(f->energy_factor);
        H(f->muzzle[0]); H(f->muzzle[1]); H(f->muzzle[2]); H(f->muzzle_set);   /* from the drawn model (float maths) */
        const acr_gen1_ac_def *d = f->def;
        if (!d) { H(-1); continue; }
        const acr_gen1_stats *s = &d->stats;
        H(s->energy_capacity); H(s->rise_drain); H(s->refill_standing); H(s->red_zone); H(s->refill_moving);
        H(s->blade_power); H(s->stability); H(s->carried_weight); H(s->thrust); H(s->thrust_80); H(s->thrust_120);
        H(s->turn_accel); H(s->turn_speed); H(s->friction); H(s->intercept_chance); H(s->intercept_angle);
        H(s->back_turn_accel); H(s->back_turn_speed);
        const uint16_t *mo = (const uint16_t *)&d->motion;
        for (size_t k = 0; k < sizeof d->motion / 2; ++k) H(mo[k]);
        H(d->landing_steps); H(d->step_rate); H(d->gen1_rate); H(d->no_boost_hop); H(d->no_jump);
        H(d->drive_walk); H(d->cruise_pct); H(d->landing_guess); H(d->stage != NULL);
        c->cur = ACR_SEC_P_ANIM + i;
        for (int a = 0; a < ACR_GEN1_ANIM_COUNT; ++a) {
            const acr_gen1_root_track *t = d->anim[a];
            if (!t) { H(-1); continue; }
            H(t->length); H(t->count); H(t->limit_xz); H(t->limit_y);
            for (int k = 0; k < t->count; ++k) { H(t->keys[k].frame); H(t->keys[k].x); H(t->keys[k].y); H(t->keys[k].z); }
        }
    }
#undef H
}

void acr_gen1_match_hash_sections(const acr_gen1_match *m, uint32_t out[ACR_GEN1_HASH_SECTIONS]) {
    hash_ctx c;
    ctx_init(&c);
    walk(m, &c);
    setup(m, &c);
    for (int i = 0; i < ACR_GEN1_HASH_SECTIONS; ++i) out[i] = c.sec[i];
}

const char *acr_gen1_match_section_name(int s, char *buf, int size) {
    static const char *const fixed[] = { "MATCH CLOCK", "BATTLE (RANDOM)", "SHOTS", "UNITS", "MISSION" };
    static const char *const per[] = { "MOVEMENT", "WEAPONS", "AI" };
    if (s >= 0 && s < ACR_SEC_P_MOVE) { snprintf(buf, (size_t)size, "%s", fixed[s]); return buf; }
    if (s >= ACR_SEC_P_MOVE && s < ACR_SEC_P_BUILD) {
        snprintf(buf, (size_t)size, "P%d %s", (s - ACR_SEC_P_MOVE) / 3 + 1, per[(s - ACR_SEC_P_MOVE) % 3]); return buf;
    }
    if (s >= ACR_SEC_P_BUILD && s < ACR_SEC_P_ANIM) { snprintf(buf, (size_t)size, "P%d AC STATS", s - ACR_SEC_P_BUILD + 1); return buf; }
    if (s >= ACR_SEC_P_ANIM && s < ACR_GEN1_HASH_SECTIONS) { snprintf(buf, (size_t)size, "P%d ANIMATIONS", s - ACR_SEC_P_ANIM + 1); return buf; }
    snprintf(buf, (size_t)size, "?");
    return buf;
}
