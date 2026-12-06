/* AI pilot training: the pilot profile, the per-fight summary and its
 * recorder. See acr_gen1_pilot.h and docs/AI-PILOT.md. */
#include "acr_gen1_pilot.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_fit.h"

/* ---- 1. the pilot profile ---------------------------------------------- */

typedef struct pfield { const char *name; size_t off; int16_t lo, hi; } pfield;
#define F(n, lo, hi) { #n, offsetof(acr_gen1_pilot, n), lo, hi }
/* Ranges: wide enough for any real player, tight enough that an edited
 * upload can't make a pilot that never misses or never waits (the relay
 * checks the same ranges: relay/worker.js PILOT_FIELDS). */
static const pfield k_fields[ACR_GEN1_PILOT_FIELDS] = {
    F(react_ms, 60, 700), F(react_spread, 0, 400), F(aim_err, 0, 300),
    F(dist, 300, 9000), F(dist_blade, 300, 9000), F(band, 50, 2000), F(lively, 0, 100),
    F(strafe_flip, 0, 100), F(strafe_ms, 200, 8000), F(strafe_spread, 0, 4000), F(strafe_right, 0, 100),
    F(dodge, 0, 100), F(dodge_ms, 50, 2000), F(dodge_spread, 0, 2000), F(dodge_hop, 0, 100),
    F(dash, 0, 100), F(dash_gap, 0, 6000), F(dash_ms, 50, 3000), F(dash_spread, 0, 3000),
    F(hop, 0, 100), F(hop_ms, 50, 3000), F(hop_spread, 0, 3000),
    F(chase_hop, 0, 100), F(chase_height, 0, 3000), F(chase_ms, 50, 3000), F(chase_spread, 0, 3000),
    F(reserve, 0, 90), F(reserve_blade, 0, 1), F(boost_floor, 0, 90),
    F(missile_bias, -50, 50), F(gun_bias, -50, 50), F(cannon_bias, -60, 40), F(stay_bonus, 0, 40),
    F(lock_wait, 0, 100), F(missile_locks, 0, 100), F(fire_missile, 0, 100), F(fire_gun, 0, 100), F(fire_rocket, 0, 100),
    F(plant_ms, 200, 6000), F(plant_spread, 0, 6000),
    F(blade, 0, 100), F(blade_reach, 200, 1500), F(blade_cone, 50, 1024), F(blade_wait, 0, 3000),
    F(hurt_ms, 0, 5000),
    F(missile_react_ms, 0, 3000), F(sight_ms, 0, 3000), F(waste, 0, 100), F(overdrain, 0, 100),
    F(ahead_push, -3000, 3000), F(behind_push, -3000, 3000),
    F(retreat_ap, 0, 90), F(retreat_dist, 0, 5000), F(cover, 0, 100),
    F(open_ms, 0, 5000), F(open_move, -1, 1), F(open_strafe, -1, 1), F(open_boost, 0, 1), F(open_hop, 0, 1),
};
#undef F
/* The weapon habits' ranges: dist, bias, fire. */
#define W_DIST_LO 0
#define W_DIST_HI 9000
#define W_BIAS_LO -50
#define W_BIAS_HI 50
#define W_FIRE_LO 0
#define W_FIRE_HI 100

static const char *const k_wkey[ACR_GEN1_PILOT_WEAPONS] = {
    "weapon_arms", "weapon_hand", "weapon_back_l", "weapon_back_r", "weapon_blade"
};

const char *acr_gen1_pilot_field_name(int i) { return i >= 0 && i < ACR_GEN1_PILOT_FIELDS ? k_fields[i].name : ""; }
int acr_gen1_pilot_field_min(int i) { return i >= 0 && i < ACR_GEN1_PILOT_FIELDS ? k_fields[i].lo : 0; }
int acr_gen1_pilot_field_max(int i) { return i >= 0 && i < ACR_GEN1_PILOT_FIELDS ? k_fields[i].hi : 0; }
int16_t *acr_gen1_pilot_field(acr_gen1_pilot *p, int i) {
    return i >= 0 && i < ACR_GEN1_PILOT_FIELDS ? (int16_t *)((char *)p + k_fields[i].off) : NULL;
}
const char *acr_gen1_pilot_weapon_key(int w) { return w >= 0 && w < ACR_GEN1_PILOT_WEAPONS ? k_wkey[w] : ""; }

int acr_gen1_pilot_weapon_slot(int slot) {
    switch (slot) {
    case ACR_GEN1_SLOT_ARMS: return ACR_GEN1_PILOT_W_ARMS;
    case ACR_GEN1_SLOT_HAND: return ACR_GEN1_PILOT_W_HAND;
    case ACR_GEN1_SLOT_BACK_L: return ACR_GEN1_PILOT_W_BACK_L;
    case ACR_GEN1_SLOT_BACK_R: return ACR_GEN1_PILOT_W_BACK_R;
    case ACR_GEN1_SLOT_BLADE: return ACR_GEN1_PILOT_W_BLADE;
    default: return -1;
    }
}

static int32_t lerp100(int32_t a, int32_t b, int t) { return a + (b - a) * t / 100; }

/* The RANGE slider's distance (acr_gen1_ai.c had it as wanted_distance):
 * from `close` (blade reach with a blade, else 900) to long range. */
static int32_t slider_distance(int range, int close) {
    return range <= 50 ? lerp100(close, 2400, range * 2) : lerp100(2400, 5200, (range - 50) * 2);
}

void acr_gen1_pilot_from_sliders(acr_gen1_pilot *p, const uint8_t slider[6], int skill) {
    int s[6];
    for (int i = 0; i < 6; ++i) s[i] = slider[i] > 100 ? 100 : slider[i];
    if (skill > 100) skill = 100;
    if (skill < 0) skill = 0;
    const int shoot = s[ACR_GEN1_AI_SHOOT], blade = s[ACR_GEN1_AI_BLADE], lock = s[ACR_GEN1_AI_LOCK];
    const int avoid = s[ACR_GEN1_AI_AVOID], fly = s[ACR_GEN1_AI_FLY], range = s[ACR_GEN1_AI_RANGE];
    memset(p, 0, sizeof *p);
    p->present = 1;
    /* Every formula below is the one the brain used with the sliders
     * (acr_gen1_ai.c before 2026-12-03); keep them in step. */
    p->react_ms = (int16_t)(350 - skill * 26 / 10);
    p->react_spread = 80;
    p->aim_err = (int16_t)((100 - skill) * 12 / 10);
    p->dist = (int16_t)slider_distance(range, 900);
    p->dist_blade = (int16_t)slider_distance(range, blade >= 50 ? 450 : 900);
    p->band = (int16_t)(250 + avoid * 4);
    p->lively = 25;
    p->strafe_flip = (int16_t)(35 + avoid / 3);
    p->strafe_ms = (int16_t)(2600 - avoid * 18);
    p->strafe_spread = 700;
    p->strafe_right = 50;
    p->dodge = (int16_t)(avoid * 7 / 10);
    p->dodge_ms = 300; p->dodge_spread = 400;
    p->dodge_hop = (int16_t)(fly / 2);
    p->dash = (int16_t)(30 + fly / 3);
    p->dash_gap = 1500; p->dash_ms = 500; p->dash_spread = 600;
    p->hop = (int16_t)(fly / 12);
    p->hop_ms = (int16_t)(300 + fly * 8); p->hop_spread = 300;
    p->chase_hop = (int16_t)(fly / 4);
    p->chase_height = 400; p->chase_ms = 600; p->chase_spread = 400;
    p->reserve = (int16_t)(15 + (100 - fly) / 4);
    p->reserve_blade = (int16_t)(blade >= 40);
    p->boost_floor = (int16_t)(10 + (100 - fly) / 5);
    p->missile_bias = (int16_t)((lock - 50) / 3);
    p->gun_bias = (int16_t)((shoot - 50) / 3);
    p->cannon_bias = (int16_t)(-(avoid / 4));
    p->stay_bonus = 8;
    p->lock_wait = (int16_t)lock;
    p->missile_locks = (int16_t)lock;
    p->fire_missile = (int16_t)(40 + shoot * 6 / 10);
    p->fire_gun = (int16_t)(30 + shoot * 7 / 10);
    p->fire_rocket = (int16_t)(30 + shoot * 7 / 10);
    p->plant_ms = 1500; p->plant_spread = 1500;
    p->blade = (int16_t)(blade / 3 + 5);
    p->blade_reach = 760;
    p->blade_cone = 400;
    p->blade_wait = (int16_t)(250 + (100 - skill) * 3);
    p->hurt_ms = 800;
    /* the new habits stay off */
}

static int16_t clamp16(int v, int lo, int hi) { return (int16_t)(v < lo ? lo : v > hi ? hi : v); }

void acr_gen1_pilot_clamp(acr_gen1_pilot *p) {
    for (int i = 0; i < ACR_GEN1_PILOT_FIELDS; ++i) {
        int16_t *v = acr_gen1_pilot_field(p, i);
        *v = clamp16(*v, k_fields[i].lo, k_fields[i].hi);
    }
    for (int w = 0; w < ACR_GEN1_PILOT_WEAPONS; ++w) {
        acr_gen1_pilot_weapon *x = &p->weapon[w];
        x->on = (int16_t)(x->on != 0);
        x->part = clamp16(x->part, 0, 255);
        x->dist = clamp16(x->dist, W_DIST_LO, W_DIST_HI);
        x->bias = clamp16(x->bias, W_BIAS_LO, W_BIAS_HI);
        x->fire = clamp16(x->fire, W_FIRE_LO, W_FIRE_HI);
    }
}

int acr_gen1_pilot_valid(const acr_gen1_pilot *p) {
    acr_gen1_pilot c = *p;
    acr_gen1_pilot_clamp(&c);
    return !memcmp(&c, p, sizeof c);
}

typedef struct obuf { char *buf; size_t size, len; } obuf;
static void put(obuf *o, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const size_t room = o->len < o->size ? o->size - o->len : 0;
    const int n = vsnprintf(room ? o->buf + o->len : NULL, room, fmt, ap);
    va_end(ap);
    if (n > 0) o->len += (size_t)n;
}

size_t acr_gen1_pilot_write(const acr_gen1_pilot *p, char *buf, size_t size) {
    obuf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    put(&o, "format = %d\n", ACR_GEN1_PILOT_FORMAT);
    for (int i = 0; i < ACR_GEN1_PILOT_FIELDS; ++i)
        put(&o, "%s = %d\n", k_fields[i].name, *acr_gen1_pilot_field((acr_gen1_pilot *)p, i));
    for (int w = 0; w < ACR_GEN1_PILOT_WEAPONS; ++w) {
        const acr_gen1_pilot_weapon *x = &p->weapon[w];
        if (x->on) put(&o, "%s = [%d, %d, %d, %d]   # part, distance, bias, fire\n", k_wkey[w], x->part, x->dist, x->bias, x->fire);
    }
    return o.len;
}

static const char *skip_sp(const char *s) { while (*s == ' ' || *s == '\t') ++s; return s; }

int acr_gen1_pilot_read(acr_gen1_pilot *p, const char *text, const acr_gen1_pilot *base) {
    acr_gen1_pilot r;
    if (base) r = *base; else memset(&r, 0, sizeof r);
    for (int w = 0; w < ACR_GEN1_PILOT_WEAPONS; ++w) r.weapon[w].on = 0;   /* only the listed weapons */
    int format = 0;
    for (const char *l = text; l && *l;) {
        const char *eol = strchr(l, '\n');
        const char *k = skip_sp(l);
        if (*k == '[') break;                       /* the next section */
        const char *ke = k;
        while ((*ke >= 'a' && *ke <= 'z') || (*ke >= '0' && *ke <= '9') || *ke == '_') ++ke;
        const char *eq = skip_sp(ke);
        if (ke > k && *eq == '=') {
            const size_t kn = (size_t)(ke - k);
            const char *v = skip_sp(eq + 1);
            if (kn == 6 && !strncmp(k, "format", 6)) format = atoi(v);
            for (int i = 0; i < ACR_GEN1_PILOT_FIELDS; ++i)
                if (strlen(k_fields[i].name) == kn && !strncmp(k, k_fields[i].name, kn)) {
                    const long n = strtol(v, NULL, 10);
                    *acr_gen1_pilot_field(&r, i) = (int16_t)(n < -32768 ? -32768 : n > 32767 ? 32767 : n);
                }
            for (int w = 0; w < ACR_GEN1_PILOT_WEAPONS; ++w)
                if (strlen(k_wkey[w]) == kn && !strncmp(k, k_wkey[w], kn) && *v == '[') {
                    long n[4] = { 0, 0, 0, 0 };
                    const char *c = v + 1;
                    int got = 0;
                    for (; got < 4; ++got) {
                        char *end;
                        n[got] = strtol(c, &end, 10);
                        if (end == c) break;
                        c = skip_sp(end);
                        if (*c == ',') ++c;
                    }
                    if (got == 4) {
                        acr_gen1_pilot_weapon *x = &r.weapon[w];
                        x->on = 1;
                        x->part = (int16_t)(n[0] < 0 ? 0 : n[0] > 255 ? 255 : n[0]);
                        x->dist = clamp16((int)(n[1] < -32768 ? -32768 : n[1] > 32767 ? 32767 : n[1]), -32768, 32767);
                        x->bias = clamp16((int)(n[2] < -32768 ? -32768 : n[2] > 32767 ? 32767 : n[2]), -32768, 32767);
                        x->fire = clamp16((int)(n[3] < -32768 ? -32768 : n[3] > 32767 ? 32767 : n[3]), -32768, 32767);
                    }
                }
        }
        l = eol ? eol + 1 : NULL;
    }
    if (format != ACR_GEN1_PILOT_FORMAT) return 0;
    r.present = 1;
    acr_gen1_pilot_clamp(&r);
    *p = r;
    return 1;
}

/* ---- 2. the per-fight summary ------------------------------------------ */

typedef struct sfield { const char *name; size_t off; int count; } sfield;
#define S(n) { #n, offsetof(acr_gen1_rec_summary, n), (int)(sizeof ((acr_gen1_rec_summary *)0)->n / sizeof(uint32_t)) }
/* FROZEN at format 1: these names, in this order (new names only added, never changed). */
static const sfield k_sum[] = {
    S(format), S(rules), S(seq), S(mode), S(result), S(live_ms), S(ap_left), S(foe_ap_left),
    S(legs), S(parts), S(options), S(foe_legs), S(analog),
    S(range_ms), S(fwd_ms), S(back_ms), S(ground_ms), S(air_ms), S(above_ms), S(level_ms), S(below_ms),
    S(strafe_l_ms), S(strafe_r_ms), S(strafe_none_ms), S(strafe_flips),
    S(boost_ms), S(boosts), S(hops), S(dashes), S(threat_boosts), S(air_boost_ms),
    S(boost_start_e), S(boost_end_e), S(land_e), S(drains),
    S(threat_ms), S(missiles_seen), S(missile_react_ms), S(missile_reacts), S(missile_hits),
    S(switches), S(box_ms), S(locks), S(lock_wait_ms), S(locks_lost), S(react_ms), S(reacts),
    S(blade_swings), S(blade_hits), S(blade_far),
    S(stand_ms), S(stand_fwd_ms), S(stand_back_ms), S(stand_dist),
    S(low_ms), S(low_back_ms), S(low_blocked_ms), S(blocked_ms),
    S(open_fwd_ms), S(open_back_ms), S(open_l_ms), S(open_r_ms), S(open_boost_ms), S(open_air_ms),
    S(open_dist_start), S(open_dist_end), S(open_first_slot),
    S(stage),   /* added 2026-12-05, still format 1: older fights read 0 (not known), older games skip it */
    S(weapons),
};
#undef S
#define W(n) { #n, offsetof(acr_gen1_rec_weapon, n), (int)(sizeof ((acr_gen1_rec_weapon *)0)->n / sizeof(uint32_t)) }
static const sfield k_wsum[] = {
    W(slot), W(part), W(kind), W(straight), W(stance), W(held_ms), W(presses), W(press_dist), W(press_aim),
    W(out_of_reach), W(unlocked), W(hits), W(damage), W(locks_at_fire), W(whiffs),
};
#undef W

static void put_field(obuf *o, const char *prefix, const sfield *f, const void *base) {
    const uint32_t *v = (const uint32_t *)((const char *)base + f->off);
    if (f->count == 1) { put(o, "%s%s = %lu\n", prefix, f->name, (unsigned long)v[0]); return; }
    put(o, "%s%s = [", prefix, f->name);
    for (int i = 0; i < f->count; ++i) put(o, i ? ", %lu" : "%lu", (unsigned long)v[i]);
    put(o, "]\n");
}

size_t acr_gen1_rec_write(const acr_gen1_rec_summary *s, char *buf, size_t size) {
    obuf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    put(&o, "\n[fight]\n");
    for (size_t i = 0; i < sizeof k_sum / sizeof k_sum[0]; ++i) put_field(&o, "", &k_sum[i], s);
    for (uint32_t k = 0; k < s->weapons && k < ACR_GEN1_REC_WEAPONS; ++k) {
        char prefix[8];
        snprintf(prefix, sizeof prefix, "w%lu_", (unsigned long)k);
        for (size_t i = 0; i < sizeof k_wsum / sizeof k_wsum[0]; ++i) put_field(&o, prefix, &k_wsum[i], &s->w[k]);
    }
    return o.len;
}

static void read_values(uint32_t *v, int count, const char *s) {
    s = skip_sp(s);
    if (count == 1) { v[0] = (uint32_t)strtoul(s, NULL, 10); return; }
    if (*s != '[') return;
    ++s;
    for (int i = 0; i < count; ++i) {
        char *end;
        const unsigned long n = strtoul(s, &end, 10);
        if (end == s) break;
        v[i] = (uint32_t)n;
        s = skip_sp(end);
        if (*s == ',') ++s;
    }
}

int acr_gen1_rec_read(acr_gen1_rec_summary *s, const char *text) {
    memset(s, 0, sizeof *s);
    if (!text) return 0;
    const char *l = text;
    /* the [fight] line itself, if given */
    l = skip_sp(l);
    while (*l == '\n' || *l == '\r') l = skip_sp(l + 1);
    if (!strncmp(l, "[fight]", 7)) { const char *e = strchr(l, '\n'); l = e ? e + 1 : l + 7; }
    for (; l && *l;) {
        const char *eol = strchr(l, '\n');
        const char *k = skip_sp(l);
        if (*k == '[') break;
        const char *ke = k;
        while ((*ke >= 'a' && *ke <= 'z') || (*ke >= '0' && *ke <= '9') || *ke == '_') ++ke;
        const char *eq = skip_sp(ke);
        if (ke > k && *eq == '=') {
            const size_t kn = (size_t)(ke - k);
            const char *v = eq + 1;
            const sfield *tab = k_sum;
            size_t tn = sizeof k_sum / sizeof k_sum[0];
            void *base = s;
            if (k[0] == 'w' && k[1] >= '0' && k[1] <= '9' && k[2] == '_') {
                const int wi = k[1] - '0';
                if (wi < ACR_GEN1_REC_WEAPONS) { tab = k_wsum; tn = sizeof k_wsum / sizeof k_wsum[0]; base = &s->w[wi]; }
                else tn = 0;
                k += 3;
            }
            const size_t n2 = (size_t)(ke - k);
            for (size_t i = 0; i < tn; ++i)
                if (strlen(tab[i].name) == n2 && !strncmp(k, tab[i].name, n2))
                    read_values((uint32_t *)((char *)base + tab[i].off), tab[i].count, v);
            (void)kn;
        }
        l = eol ? eol + 1 : NULL;
    }
    if (s->weapons > ACR_GEN1_REC_WEAPONS) s->weapons = ACR_GEN1_REC_WEAPONS;
    return s->format == ACR_GEN1_REC_FORMAT;
}

/* ---- 3. the recorder ---------------------------------------------------- */

int acr_gen1_rec_range_bin(int32_t d) {
    static const int32_t edge[ACR_GEN1_REC_RANGES - 1] = { 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000 };
    int i = 0;
    while (i < ACR_GEN1_REC_RANGES - 1 && d >= edge[i]) ++i;
    return i;
}

int acr_gen1_rec_energy_bin(int32_t e, int32_t emax) {
    if (emax <= 0 || e <= 0) return 0;
    const int b = (int)((int64_t)e * 10 / emax);
    return b < 0 ? 0 : b > 9 ? 9 : b;
}

static int32_t iabs32(int32_t v) { return v < 0 ? -v : v; }

void acr_gen1_rec_start(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int mode, int rules, int seq) {
    memset(r, 0, sizeof *r);
    r->on = 1;
    acr_gen1_rec_summary *s = &r->s;
    s->format = ACR_GEN1_REC_FORMAT;
    s->rules = (uint32_t)rules;
    s->seq = (uint32_t)seq;
    s->mode = (uint32_t)mode;
    for (int k = 0; k < 11; ++k) s->parts[k] = 255;
    r->box_since_ms = r->react_since_ms = -1;
    r->last_fired = -1;
    r->swing_ms = -1;
    r->last_target_ap = r->last_ap = -1;
    r->last_selected = 255;
    memset(r->weapon_of, 255, sizeof r->weapon_of);
    if (!b || me < 0 || me >= acr_gen1_battle_fighters(b)) { r->on = 0; return; }
    const acr_gen1_fighter *f = &b->f[me];
    s->legs = f->legs;
    const int ti = acr_gen1_battle_target(b, me);
    if (ti >= 0) s->foe_legs = b->f[ti].legs;
    for (int k = 0; k < f->weapons && k < ACR_GEN1_MAX_WEAPONS; ++k) {
        if (s->weapons >= ACR_GEN1_REC_WEAPONS) break;
        const acr_gen1_weapon *w = &f->weapon[k];
        acr_gen1_rec_weapon *x = &s->w[s->weapons];
        x->slot = w->slot;
        x->part = w->part;
        x->kind = w->kind;
        x->straight = (uint32_t)(w->kind == ACR_GEN1_GUN && (w->straight || (!w->box_w && !w->box_h)));
        x->stance = w->stance;
        r->weapon_of[k] = (uint8_t)s->weapons++;
    }
}

void acr_gen1_rec_step(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int32_t half,
                       const acr_gen1_input *in, const acr_gen1_actions *act, int ms, int live) {
    if (!r->on || !b || me < 0 || me >= acr_gen1_battle_fighters(b) || ms <= 0) return;
    acr_gen1_ai_view v;
    acr_gen1_ai_look(b, me, half, &v);
    const int ti = acr_gen1_battle_target(b, me);
    const int32_t tap_max = ti >= 0 ? b->f[ti].ap_max : 0;
    if (!live) {   /* READY, or decided: only keep up with the numbers */
        r->last_target_ap = v.target_ap;
        r->last_ap = v.ap;
        return;
    }
    acr_gen1_rec_summary *s = &r->s;
    const uint32_t t = s->live_ms;   /* live time before this step */
    s->live_ms += (uint32_t)ms;
    if (!r->live_seen) {
        r->live_seen = 1;
        s->open_dist_start = (uint32_t)v.dist;
        r->last_strafe = in->strafe;
        r->last_air = v.state != ACR_GEN1_GROUND;
        r->last_selected = v.selected;
        r->last_drained = v.drained;
    }
    const int rb = acr_gen1_rec_range_bin(v.dist);
    const int air = v.state != ACR_GEN1_GROUND;
    const int boost = in->boost || in->cruise;
    const int eb = acr_gen1_rec_energy_bin(v.energy, v.energy_max);
    const int threatened = v.target_locked || v.missiles_in || v.target_swinging;
    s->range_ms[rb] += (uint32_t)ms;
    if (in->move > 0) s->fwd_ms[rb] += (uint32_t)ms;
    if (in->move < 0) s->back_ms[rb] += (uint32_t)ms;
    if (air) s->air_ms += (uint32_t)ms; else s->ground_ms += (uint32_t)ms;
    {
        const int32_t dh = v.target_height + v.y;   /* the target's height off the ground minus ours */
        if (dh > 300) s->above_ms += (uint32_t)ms; else if (dh < -300) s->below_ms += (uint32_t)ms; else s->level_ms += (uint32_t)ms;
    }
    if (in->strafe < 0) s->strafe_l_ms += (uint32_t)ms;
    else if (in->strafe > 0) s->strafe_r_ms += (uint32_t)ms;
    else s->strafe_none_ms += (uint32_t)ms;
    if (in->strafe && r->last_strafe && in->strafe != r->last_strafe) ++s->strafe_flips;
    if (in->stick_lx || in->stick_ly || in->stick_rx || in->stick_ry) s->analog = 1;

    /* booster and energy */
    if (boost) {
        s->boost_ms += (uint32_t)ms;
        if (air) s->air_boost_ms += (uint32_t)ms;
        if (!r->last_boost) {
            ++s->boosts;
            ++s->boost_start_e[eb];
            if (!air && !in->move && !in->strafe) ++s->hops;
            else if (in->move > 0 && v.dist > 3000) ++s->dashes;
            if (threatened) ++s->threat_boosts;
        }
    } else if (r->last_boost) ++s->boost_end_e[eb];
    if (r->last_air && !air) ++s->land_e[eb];
    if (v.drained && !r->last_drained) ++s->drains;

    /* threats */
    if (threatened) s->threat_ms += (uint32_t)ms;
    if (v.missiles_in && !r->last_missiles) { ++s->missiles_seen; r->missile_pending = 1; r->missile_ms = 0; }
    if (!v.missiles_in) r->missile_pending = 0;
    if (r->missile_pending) {
        r->missile_ms += ms;
        if ((boost && !r->last_boost) || (in->strafe != r->last_strafe)) {
            s->missile_react_ms += (uint32_t)r->missile_ms;
            ++s->missile_reacts;
            r->missile_pending = 0;
        }
    }
    if (r->last_ap >= 0 && v.ap < r->last_ap && r->last_missiles) ++s->missile_hits;

    /* weapons */
    if (v.selected != r->last_selected && r->last_selected != 255) ++s->switches;
    const int cur = v.current < ACR_GEN1_MAX_WEAPONS ? r->weapon_of[v.current] : 255;
    acr_gen1_rec_weapon *cw = cur < ACR_GEN1_REC_WEAPONS ? &s->w[cur] : NULL;
    if (cw) cw->held_ms[rb] += (uint32_t)ms;
    if (v.in_box) {
        s->box_ms += (uint32_t)ms;
        if (!r->last_in_box) { r->box_since_ms = 0; r->react_since_ms = 0; }
        else {
            if (r->box_since_ms >= 0) r->box_since_ms += ms;
            if (r->react_since_ms >= 0) r->react_since_ms += ms;
        }
    } else r->box_since_ms = r->react_since_ms = -1;
    if (v.locked && !r->last_locked) {
        ++s->locks;
        if (r->box_since_ms >= 0) s->lock_wait_ms += (uint32_t)r->box_since_ms;
        r->box_since_ms = -1;
    }
    if (!v.locked && r->last_locked && v.target_alive && v.selected == r->last_selected) ++s->locks_lost;
    const int press = act->fire && !r->last_fire;
    if (press && cw) {
        ++cw->presses;
        cw->press_dist += (uint32_t)v.dist;
        cw->press_aim += (uint32_t)iabs32(v.bearing);
        if (v.range[v.current] > 0 && v.dist > v.range[v.current]) ++cw->out_of_reach;
        if (cw->kind == ACR_GEN1_GUN && !cw->straight && !v.locked) ++cw->unlocked;
        if (cw->kind == ACR_GEN1_MISSILE && v.locks > 0) ++cw->locks_at_fire[(v.locks > ACR_GEN1_REC_LOCKS ? ACR_GEN1_REC_LOCKS : v.locks) - 1];
        if (r->react_since_ms >= 0) { s->react_ms += (uint32_t)r->react_since_ms; ++s->reacts; r->react_since_ms = -1; }
        r->last_fired = (int8_t)cur;
        r->fired_ms = 0;
        if (t < ACR_GEN1_REC_OPEN_MS && !s->open_first_slot) s->open_first_slot = cw->slot + 1;
    }
    const int bi = v.blade >= 0 && v.blade < ACR_GEN1_MAX_WEAPONS ? r->weapon_of[v.blade] : 255;
    if (act->blade && !r->last_blade && !v.swinging) {
        ++s->blade_swings;
        if (v.dist > 760) ++s->blade_far;
        if (bi < ACR_GEN1_REC_WEAPONS) {
            acr_gen1_rec_weapon *bw = &s->w[bi];
            ++bw->presses;
            bw->press_dist += (uint32_t)v.dist;
            bw->press_aim += (uint32_t)iabs32(v.bearing);
            if (v.dist > 760) ++bw->out_of_reach;
            r->last_fired = (int8_t)bi;
            r->fired_ms = 0;
            if (r->swing_ms >= 0 && r->swing_ap == v.target_ap) ++bw->whiffs;   /* the one before never landed */
            r->swing_ms = 0;
            r->swing_ap = v.target_ap;
            if (t < ACR_GEN1_REC_OPEN_MS && !s->open_first_slot) s->open_first_slot = bw->slot + 1;
        }
    }
    if (r->swing_ms >= 0) {
        r->swing_ms += ms;
        if (r->swing_ms > 1500) {
            if (r->swing_ap == v.target_ap && bi < ACR_GEN1_REC_WEAPONS) ++s->w[bi].whiffs;
            r->swing_ms = -1;
        }
    }
    if (r->last_fired >= 0) r->fired_ms += ms;
    if (r->last_target_ap >= 0 && v.target_ap < r->last_target_ap) {
        const uint32_t dmg = (uint32_t)(r->last_target_ap - (v.target_ap > 0 ? v.target_ap : 0));
        int who = -1;
        if ((v.swinging || (r->swing_ms >= 0 && r->swing_ms <= 1500)) && bi < ACR_GEN1_REC_WEAPONS) {
            who = bi;
            ++s->blade_hits;
            r->swing_ms = -1;
        } else if (r->last_fired >= 0 && r->fired_ms <= 3000) who = r->last_fired;
        if (who >= 0) { ++s->w[who].hits; s->w[who].damage += dmg; }
    }

    /* AP standing */
    {
        const int mine = v.ap_max > 0 ? (int)((int64_t)(v.ap > 0 ? v.ap : 0) * 100 / v.ap_max) : 0;
        const int theirs = tap_max > 0 ? (int)((int64_t)(v.target_ap > 0 ? v.target_ap : 0) * 100 / tap_max) : 0;
        const int st = mine - theirs > 10 ? ACR_GEN1_REC_AHEAD : mine - theirs < -10 ? ACR_GEN1_REC_BEHIND : ACR_GEN1_REC_EVEN;
        s->stand_ms[st] += (uint32_t)ms;
        if (in->move > 0) s->stand_fwd_ms[st] += (uint32_t)ms;
        if (in->move < 0) s->stand_back_ms[st] += (uint32_t)ms;
        s->stand_dist[st] += (uint32_t)((int64_t)v.dist * ms / 1000);
        if (mine < 30) {
            s->low_ms += (uint32_t)ms;
            if (in->move < 0) s->low_back_ms += (uint32_t)ms;
            if (v.blocked) s->low_blocked_ms += (uint32_t)ms;
        }
        if (v.blocked) s->blocked_ms += (uint32_t)ms;
    }

    /* the opening */
    if (t < ACR_GEN1_REC_OPEN_MS) {
        if (in->move > 0) s->open_fwd_ms += (uint32_t)ms;
        if (in->move < 0) s->open_back_ms += (uint32_t)ms;
        if (in->strafe < 0) s->open_l_ms += (uint32_t)ms;
        if (in->strafe > 0) s->open_r_ms += (uint32_t)ms;
        if (boost) s->open_boost_ms += (uint32_t)ms;
        if (air) s->open_air_ms += (uint32_t)ms;
        s->open_dist_end = (uint32_t)v.dist;
    }

    r->last_strafe = in->strafe;
    r->last_boost = (uint8_t)boost;
    r->last_air = (uint8_t)air;
    r->last_drained = v.drained;
    r->last_fire = act->fire;
    r->last_blade = act->blade;
    r->last_in_box = v.in_box;
    r->last_locked = v.locked;
    r->last_missiles = v.missiles_in;
    r->last_selected = v.selected;
    r->last_target_ap = v.target_ap;
    r->last_ap = v.ap;
}

void acr_gen1_rec_set_stage(acr_gen1_rec *r, int stage_id) {
    if (r) r->s.stage = (uint32_t)(stage_id < 0 ? 0 : stage_id) + 1;
}

int acr_gen1_rec_engaged(const acr_gen1_rec_summary *s) {
    uint32_t presses = s->blade_swings;
    for (uint32_t k = 0; k < s->weapons && k < ACR_GEN1_REC_WEAPONS; ++k)
        if (s->w[k].kind != ACR_GEN1_BLADE) presses += s->w[k].presses;
    /* moving: any of forward / back held, a strafe, or the booster */
    uint32_t moved = s->strafe_l_ms + s->strafe_r_ms + s->boost_ms;
    for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) moved += s->fwd_ms[k] + s->back_ms[k];
    return presses >= ACR_GEN1_REC_MIN_PRESSES && moved >= ACR_GEN1_REC_MIN_MOVE_MS;
}

int acr_gen1_rec_finish(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int result, int min_ms) {
    if (!r->on) return 0;
    r->on = 0;
    acr_gen1_rec_summary *s = &r->s;
    int team = 0;
    if (b && me >= 0 && me < acr_gen1_battle_fighters(b)) {
        team = acr_gen1_battle_team(b, me);
        const acr_gen1_fighter *f = &b->f[me];
        s->ap_left = f->ap_max > 0 ? (uint32_t)((int64_t)(f->ap > 0 ? f->ap : 0) * 100 / f->ap_max) : 0;
        const int ti = acr_gen1_battle_target_any(b, me);
        if (ti >= 0 && b->f[ti].ap_max > 0)
            s->foe_ap_left = (uint32_t)((int64_t)(b->f[ti].ap > 0 ? b->f[ti].ap : 0) * 100 / b->f[ti].ap_max);
    }
    if (r->swing_ms >= 0) {   /* a swing still in the air at the end */
        for (uint32_t k = 0; k < s->weapons; ++k)
            if (s->w[k].kind == ACR_GEN1_BLADE && r->swing_ap == r->last_target_ap) ++s->w[k].whiffs;
        r->swing_ms = -1;
    }
    s->result = result == 3 ? ACR_GEN1_REC_DRAW : result == team + 1 ? ACR_GEN1_REC_WIN : result ? ACR_GEN1_REC_LOSS : 0;
    return (s->result == ACR_GEN1_REC_WIN || s->result == ACR_GEN1_REC_LOSS) && s->live_ms >= (uint32_t)(min_ms > 0 ? min_ms : 0)
           && acr_gen1_rec_engaged(s);
}
