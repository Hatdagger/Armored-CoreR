/* Gen 1 computer pilot, first version. See acr_gen1_ai.h and docs/AI.md. */
#include "acr_gen1_ai.h"

#include <string.h>
#include <stdint.h>

/* ---- profiles ---------------------------------------------------------- */

static const struct { const char *name; uint8_t s[ACR_GEN1_AI_SLIDERS]; } k_presets[ACR_GEN1_AI_PRESETS] = {
    /*                shoot blade lock avoid fly range   (AC1Recomp moa_card.c) */
    { "CUSTOM",    {  50,  50,  50,  50,  50,  50 } },
    { "BALANCED",  {  50,  50,  50,  50,  50,  50 } },
    { "AGGRESSOR", {  90,  85,  95,  85,  80,  30 } },
    { "SNIPER",    {  95,  10,  95,  50,  30,  90 } },
    { "DUELIST",   {  40, 100,  70,  60,  70,   0 } },
    { "EVASIVE",   {  60,  30,  60, 100,  90,  70 } },
};

static const char *const k_slider_key[ACR_GEN1_AI_SLIDERS] = {
    "shoot", "blade", "lock", "avoid", "fly", "range"
};

const char *acr_gen1_ai_preset_name(int preset) {
    return preset > 0 && preset < ACR_GEN1_AI_PRESETS ? k_presets[preset].name : "CUSTOM";
}

void acr_gen1_ai_preset(acr_gen1_ai_profile *p, int preset) {
    if (preset <= 0 || preset >= ACR_GEN1_AI_PRESETS) preset = ACR_GEN1_AI_BALANCED;
    memset(p, 0, sizeof *p);
    p->preset = (uint8_t)preset;
    memcpy(p->slider, k_presets[preset].s, sizeof p->slider);
    p->skill = 50;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int word_is(const char *a, int n, const char *b) {
    for (int i = 0; i < n; ++i)
        if (!b[i] || lower(a[i]) != lower(b[i])) return 0;
    return b[n] == 0;
}

int acr_gen1_ai_parse(acr_gen1_ai_profile *p, const char *text) {
    int got = 0;
    const char *s = text;
    while (s && *s) {
        const char *end = s;
        while (*end && *end != '\n') ++end;
        const char *k = s;
        while (k < end && (*k == ' ' || *k == '\t')) ++k;
        const char *ke = k;
        while (ke < end && ((*ke >= 'a' && *ke <= 'z') || (*ke >= 'A' && *ke <= 'Z') || *ke == '_')) ++ke;
        const char *v = ke;
        while (v < end && (*v == ' ' || *v == '\t')) ++v;
        if (ke > k && v < end && *v == '=') {
            ++v;
            while (v < end && (*v == ' ' || *v == '\t' || *v == '"' || *v == '\'')) ++v;
            const char *ve = v;
            while (ve < end && *ve != '"' && *ve != '\'' && *ve != '#' && *ve != ' ' && *ve != '\t' && *ve != '\r') ++ve;
            const int kn = (int)(ke - k), vn = (int)(ve - v);
            int num = 0, is_num = vn > 0;
            for (const char *c = v; c < ve; ++c) {
                if (*c < '0' || *c > '9') { is_num = 0; break; }
                if (num < 1000) num = num * 10 + (*c - '0');
            }
            if (num > 100) num = 100;
            if (word_is(k, kn, "preset")) {
                for (int i = 1; i < ACR_GEN1_AI_PRESETS; ++i)
                    if (word_is(v, vn, k_presets[i].name)) {
                        const uint8_t rebel = p->rebel, skill = p->skill;
                        acr_gen1_ai_preset(p, i);
                        p->rebel = rebel;
                        if (got) p->skill = skill;
                        got = 1;
                    }
                if (word_is(v, vn, "custom")) { p->preset = ACR_GEN1_AI_CUSTOM; got = 1; }
            } else if (is_num) {
                for (int i = 0; i < ACR_GEN1_AI_SLIDERS; ++i)
                    if (word_is(k, kn, k_slider_key[i])) {
                        if (p->slider[i] != num) p->preset = ACR_GEN1_AI_CUSTOM;
                        p->slider[i] = (uint8_t)num;
                        got = 1;
                    }
                if (word_is(k, kn, "skill")) { p->skill = (uint8_t)num; got = 1; }
                if (word_is(k, kn, "rebel")) { p->rebel = (uint8_t)(num > 9 ? 9 : num); got = 1; }
            }
        }
        s = *end ? end + 1 : NULL;
    }
    return got;
}

static int put(char *out, int size, int at, const char *s) {
    while (*s) {
        if (at + 1 < size) out[at] = *s;
        ++at; ++s;
    }
    if (size > 0) out[at + 1 < size ? at : size - 1] = 0;
    return at;
}

static int put_num(char *out, int size, int at, int n) {
    char b[8];
    int k = 0;
    do { b[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 7);
    char r[8];
    for (int i = 0; i < k; ++i) r[i] = b[k - 1 - i];
    r[k] = 0;
    return put(out, size, at, r);
}

int acr_gen1_ai_write(const acr_gen1_ai_profile *p, char *out, int size) {
    int at = put(out, size, 0, "# Armored-CoreR AI profile (Gen 1). Sliders 0..100 as in MoA's AI editor.\n");
    at = put(out, size, at, "preset = \"");
    char name[16];
    const char *n = acr_gen1_ai_preset_name(p->preset);
    int i = 0;
    for (; n[i] && i < 15; ++i) name[i] = (char)lower(n[i]);
    name[i] = 0;
    at = put(out, size, at, name);
    at = put(out, size, at, "\"\n");
    for (int k = 0; k < ACR_GEN1_AI_SLIDERS; ++k) {
        at = put(out, size, at, k_slider_key[k]);
        at = put(out, size, at, " = ");
        at = put_num(out, size, at, p->slider[k]);
        at = put(out, size, at, "\n");
    }
    at = put(out, size, at, "rebel = ");
    at = put_num(out, size, at, p->rebel);
    at = put(out, size, at, "\nskill = ");
    at = put_num(out, size, at, p->skill);
    return put(out, size, at, "\n");
}

void acr_gen1_ai_record(const acr_gen1_ai_profile *p, uint8_t a[ACR_GEN1_AI_RECORD_SIZE]) {
    static const uint8_t k_default[ACR_GEN1_AI_RECORD_SIZE] = {
        0, 50, 50, 50, 0, 0, 0, 0, 80, 50, 55, 51, 12, 51, 50, 0,
        0xE8, 0x03, 0x88, 0x13,                          /* 1000, 5000 */
        50, 25, 50, 25, 50, 25, 50, 25, 50, 25,
        50, 50, 50, 50, 50, 50,
    };
    int s[ACR_GEN1_AI_SLIDERS];
    for (int i = 0; i < ACR_GEN1_AI_SLIDERS; ++i) s[i] = p->slider[i] > 100 ? 100 : p->slider[i];
    memcpy(a, k_default, ACR_GEN1_AI_RECORD_SIZE);
    const int shoot = s[ACR_GEN1_AI_SHOOT], blade = s[ACR_GEN1_AI_BLADE], lock = s[ACR_GEN1_AI_LOCK];
    const int avoid = s[ACR_GEN1_AI_AVOID], fly = s[ACR_GEN1_AI_FLY], range = s[ACR_GEN1_AI_RANGE];
    a[13] = (uint8_t)(shoot + 1);
    a[9] = (uint8_t)blade;
    a[10] = (uint8_t)(105 - blade);
    a[11] = (uint8_t)(lock == 100 ? 0 : lock + 1);
    a[12] = (uint8_t)((100 - lock) / 4);
    a[14] = (uint8_t)avoid;
    a[1] = (uint8_t)(100 - fly);
    a[2] = (uint8_t)(100 - fly);
    a[3] = (uint8_t)fly;
    a[20] = (uint8_t)((range + 100 - fly) / 2);
    a[22] = (uint8_t)((fly + 100 - range) / 2);
    a[24] = (uint8_t)range;
    a[28] = (uint8_t)(100 - range);
    a[0] = p->rebel;
}

/* ---- maths (the movement's sine table, so every machine agrees) --------- */

static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

static int32_t wrap(int32_t a) {
    a &= 4095;
    return a >= 2048 ? a - 4096 : a;
}

static uint16_t angle_of(int64_t s, int64_t c) {
    if (!s && !c) return 0;
    const int64_t as = s < 0 ? -s : s, ac = c < 0 ? -c : c;
    int lo = 0, hi = 1024;
    while (lo < hi) {
        const int mid = (lo + hi) / 2;
        if ((int64_t)acr_gen1_sin((uint16_t)mid) * ac >= (int64_t)acr_gen1_cos((uint16_t)mid) * as) hi = mid;
        else lo = mid + 1;
    }
    if (c >= 0 && s >= 0) return (uint16_t)lo;
    if (c < 0 && s >= 0) return (uint16_t)(2048 - lo);
    if (c < 0) return (uint16_t)(2048 + lo);
    return (uint16_t)((4096 - lo) & 4095);
}

static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

/* ---- what the pilot sees ------------------------------------------------ */

/* How far the hard brain fires straight weapons (rockets): no lead, so
 * further out they mostly miss. */
#define STRAIGHT_REACH 5000

void acr_gen1_ai_look(const acr_gen1_battle *b, int me, int32_t arena_half, acr_gen1_ai_view *v) {
    /* The target the battle picked for us (enemies only); with none, our own
     * AC stands in and target_alive stays 0. */
    const int ti = acr_gen1_battle_target(b, me);
    const acr_gen1_fighter *f = &b->f[me], *t = &b->f[ti < 0 ? me : ti];
    const acr_gen1_ac *a = &f->ac;
    /* A unit picked as the target (2026-12-17): only fighters that look at
     * units (sees_units: hired wingmen, wingmen.h) take it; its body stands
     * in for the target AC (where, how fast, its AP). Every other pilot
     * still sees no target then, as before. */
    acr_gen1_ac ub;
    const acr_gen1_ac *o = &t->ac;
    const int tany = f->sees_units ? acr_gen1_battle_target_any(b, me) : -1;
    const acr_gen1_unit *tu = tany >= ACR_GEN1_MAX_FIGHTERS && tany - ACR_GEN1_MAX_FIGHTERS < b->units
                              ? &b->unit[tany - ACR_GEN1_MAX_FIGHTERS] : NULL;
    if (tu) {
        memset(&ub, 0, sizeof ub);
        ub.x = tu->x; ub.y = tu->y; ub.z = tu->z;
        ub.vx = tu->x - tu->px; ub.vy = tu->y - tu->py; ub.vz = tu->z - tu->pz;
        ub.yaw = tu->yaw;
        o = &ub;
    }
    memset(v, 0, sizeof *v);
    v->x = a->x / 64; v->y = a->y / 64; v->z = a->z / 64;
    v->yaw = a->yaw;
    v->pitch = a->pitch;
    v->turn_rate = a->turn_rate;
    v->turn_accel = f->def ? f->def->motion.turn_accel : 1;
    v->state = a->state;
    v->speed = (int32_t)isqrt64((uint64_t)((int64_t)a->vx * a->vx + (int64_t)a->vz * a->vz));
    v->energy = a->energy;
    v->energy_max = f->def ? f->def->stats.energy_capacity : 0;
    v->drained = a->drained;
    if (f->gen2_energy_on) {   /* [Gen 2] an AC2 body: its own AC2 bar */
        v->energy = f->gen2_energy;
        v->energy_max = f->gen2_energy_max;
        v->drained = f->gen2_charging;
    }
    v->ap = f->ap; v->ap_max = f->ap_max;
    v->legs = f->legs; v->human_plus = f->human_plus; v->kneeling = f->kneeling;
    v->weapons = f->weapons; v->current = f->current;
    v->selected = f->switch_pending ? f->switch_to : f->current;
    v->blade = -1;
    for (int k = 0; k < f->weapons && k < ACR_GEN1_MAX_WEAPONS; ++k) {
        const acr_gen1_weapon *w = &f->weapon[k];
        v->kind[k] = w->kind;
        v->ammo[k] = w->ammo ? f->ammo[k] : 0xFFFF;
        v->range[k] = w->lock_range && w->lock_range < w->range ? w->lock_range : w->range;   /* where it can lock */
        v->stance[k] = w->stance;
        v->max_locks[k] = w->max_locks ? w->max_locks : 1;
        v->straight[k] = (uint8_t)(w->kind == ACR_GEN1_GUN && (w->straight || (!w->box_w && !w->box_h)));
        v->slot[k] = w->slot;
        v->part[k] = w->part;
        if (w->kind == ACR_GEN1_BLADE) { v->blade = (int8_t)k; v->blade_drain = w->charge_drain; }
    }
    if (f->weapons && f->current < f->weapons) {
        const acr_gen1_weapon *w = &f->weapon[f->current];
        v->in_box = (uint8_t)acr_gen1_in_lock_box(b, me, w);
        v->ready = (uint8_t)(!f->cooldown && !f->hold_left && (!w->ammo || f->ammo[f->current]) &&
                             acr_gen1_stance_ok(f));
    }
    v->locked = f->locked; v->locks = f->locks;
    v->volley = (uint8_t)(f->volley_ticks != 0);
    v->swinging = (uint8_t)(f->swing != 0);

    v->target_alive = (uint8_t)(tu ? tu->ap > 0 && !tu->down : ti >= 0 && t->ap > 0);
    const int64_t dx = (o->x - a->x) / 64, dy = (o->y - a->y) / 64, dz = (o->z - a->z) / 64;
    v->dist = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    v->bearing = (int16_t)wrap((int32_t)angle_of(dx, dz) - a->yaw);
    v->elevation = (int16_t)wrap((int32_t)angle_of(-dy, v->dist));
    v->target_height = -o->y / 64;
    /* Line of sight, chest to chest: the hard brain held its trigger on a
     * target in the lock box behind a wall and emptied its guns into the
     * wall (community report, 2026-12-03). */
    if (b->stage && v->target_alive) {
        const int32_t p0[3] = { a->x / 64, a->y / 64 - 120, a->z / 64 }, p1[3] = { o->x / 64, o->y / 64 - 120, o->z / 64 };
        int32_t ht;
        v->blocked = (uint8_t)(acr_gen1_stage_segment(b->stage, p0, p1, &ht) != 0);
        /* The shots themselves (2026-12-04): seeing the target's chest from
         * ours is not a clear shot. The gun sits lower and to one side, a
         * lock aims ahead of a moving target, missiles leave from the
         * shoulders: with the chest line clear the pilots still fired into
         * low cover, pillar edges and the corner a target was running for
         * (Community Arena reports). The fight walks each shot's own way. */
        v->shot_blocked = (uint8_t)(v->blocked || acr_gen1_battle_shot_blocked(b, me));
    }
    /* A straight weapon (rockets): on line when the target's hit cylinder
     * (about 100 wide, 225 tall) is under the facing and the view tilt, and
     * close enough for unled shots to land (STRAIGHT_REACH). */
    if (v->target_alive && f->weapons && f->current < f->weapons && v->straight[f->current]) {
        const int32_t reach = v->range[f->current] && v->range[f->current] < STRAIGHT_REACH ? v->range[f->current] : STRAIGHT_REACH;
        const int32_t d = v->dist > 1 ? v->dist : 1;
        int32_t yaw_tol = 100 * 652 / d, pitch_tol = 112 * 652 / d;   /* 652 facing units a radian */
        if (yaw_tol < 10) yaw_tol = 10;
        if (yaw_tol > 300) yaw_tol = 300;
        if (pitch_tol < 12) pitch_tol = 12;
        if (pitch_tol > 300) pitch_tol = 300;
        v->in_line = (uint8_t)(v->dist <= reach && iabs(v->bearing) <= yaw_tol &&
                               iabs(v->elevation - v->pitch) <= pitch_tol);
    }
    /* Threats: any enemy with a lock on us or swinging at us, and missiles
     * flying at us. */
    const int n = acr_gen1_battle_fighters(b);
    const int my_team = acr_gen1_battle_team(b, me);
    for (int j = 0; j < n; ++j) {
        const acr_gen1_fighter *e = &b->f[j];
        if (j == me || acr_gen1_battle_team(b, j) == my_team || e->ap <= 0 || acr_gen1_battle_target(b, j) != me) continue;
        if (e->locked || e->locks) v->target_locked = 1;
        if (e->swing) v->target_swinging = 1;
    }
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        if (s->active && s->missile && s->owner != me && acr_gen1_battle_team(b, s->owner) != my_team &&
            (!b->count || s->target == me) && v->missiles_in < 255) ++v->missiles_in;
    }
    /* For the original brain. */
    v->step_rate = b->step_rate; v->gen1_rate = b->gen1_rate;
    v->tx = o->x / 64; v->ty = o->y / 64; v->tz = o->z / 64;
    v->tvx = o->vx; v->tvy = o->vy; v->tvz = o->vz;
    v->tyaw = o->yaw;
    v->target_ap = tu ? tu->ap : t->ap;
    v->target_ap_max = tu ? tu->ap_max : t->ap_max;
    v->target_range = 4000;                       /* ai.md 5 +0x236: 4000 with none */
    if (!tu && ti >= 0 && t->weapons && t->current < t->weapons) {
        const acr_gen1_weapon *w = &t->weapon[t->current];
        if (w->range > 0) v->target_range = w->range;
    }
    for (int k = 0; k < f->weapons && k < ACR_GEN1_MAX_WEAPONS; ++k)
        v->shot_speed[k] = f->weapon[k].kind == ACR_GEN1_GUN ? f->weapon[k].speed : 0;
    {
        int64_t best = -1;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            const acr_gen1_shot *s = &b->shot[k];
            if (!s->active || s->owner == me) continue;
            if (s->owner < ACR_GEN1_MAX_FIGHTERS && acr_gen1_battle_team(b, s->owner) == my_team) continue;
            const int64_t sx = s->x / 64 - v->x, sz = s->z / 64 - v->z;
            const int64_t d2 = sx * sx + sz * sz;
            if (s->missile) {
                if (b->count && s->target != me) continue;
                if (best < 0 || d2 < best) {
                    best = d2;
                    v->missile_x = (int32_t)(s->x / 64); v->missile_z = (int32_t)(s->z / 64);
                    v->missile_dist = (int32_t)isqrt64((uint64_t)d2);
                    v->missile_yaw = s->yaw;
                }
            } else if (!s->wave && (s->vx || s->vz)) {
                /* heading at us within about 11 degrees (128 units) */
                const int32_t to_me = (int32_t)angle_of(-sx, -sz);
                const int32_t head = (int32_t)angle_of(s->vx, s->vz);
                if (iabs(wrap(to_me - head)) < 128 && d2 < (int64_t)6000 * 6000 && v->shots_in < 255) {
                    if (!v->shots_in) v->shot_yaw = (uint16_t)head;
                    ++v->shots_in;
                }
            }
        }
    }
    v->arena_half = arena_half;
    /* Where the AC will be in about a second at its speed, plus a body's
     * length more that way (a boost slides on after it is let go). */
    const int64_t spd_ = isqrt64((uint64_t)((int64_t)a->vx * a->vx + (int64_t)a->vz * a->vz));
    int32_t ahx = 0, ahz = 0;
    if (spd_ > 0) {
        ahx = (int32_t)((int64_t)a->vx * 22 / 64 + (int64_t)a->vx * 400 / spd_);
        ahz = (int32_t)((int64_t)a->vz * 22 / 64 + (int64_t)a->vz * 400 / spd_);
    }
    int32_t mx = 0, mz = 0;   /* the middle of the area to head for */
    const acr_gen1_stage *st = b->stage;
    if (st && acr_gen1_stage_has_area_rule(st)) {
        /* The stage's own rule: the warning zone is inside box 0 and
         * outside an inner box. */
        int32_t lo[2] = { INT32_MAX, INT32_MAX }, hi[2] = { INT32_MIN, INT32_MIN };
        for (unsigned i = 0; i < st->bounds && i < ACR_GEN1_STAGE_BOUNDS; ++i) {
            const acr_gen1_stage_bound *bd = &st->bound[i];
            if (bd->bit != 1 && bd->bit != 2) continue;
            if (bd->lo[0] < lo[0]) lo[0] = bd->lo[0];
            if (bd->lo[2] < lo[1]) lo[1] = bd->lo[2];
            if (bd->hi[0] > hi[0]) hi[0] = bd->hi[0];
            if (bd->hi[2] > hi[1]) hi[1] = bd->hi[2];
        }
        if (lo[0] <= hi[0]) { mx = (int32_t)(((int64_t)lo[0] + hi[0]) / 2); mz = (int32_t)(((int64_t)lo[1] + hi[1]) / 2); }
        const uint8_t now_ = acr_gen1_stage_area_bits(st, v->x, v->y, v->z);
        const uint8_t then_ = acr_gen1_stage_area_bits(st, v->x + ahx, v->y, v->z + ahz);
        if ((now_ & 1) && (now_ & ACR_GEN1_AREA_INNER) != ACR_GEN1_AREA_INNER) v->edge = 2;
        else if ((then_ & 1) && (then_ & ACR_GEN1_AREA_INNER) != ACR_GEN1_AREA_INNER) v->edge = 1;
    } else if (arena_half) {
        const int32_t near_ = arena_half - 300;
        if (iabs(v->x) > near_ || iabs(v->z) > near_) v->edge = 2;
        else if (iabs(v->x + ahx) > near_ - 400 || iabs(v->z + ahz) > near_ - 400) v->edge = 1;
    }
    if (arena_half || v->edge) {
        const int32_t fx = acr_gen1_sin(a->yaw), fz = acr_gen1_cos(a->yaw);
        const int64_t cx = (int64_t)mx - v->x, cz = (int64_t)mz - v->z;
        v->centre_ahead = (int32_t)((cx * fx + cz * fz) / 4096);
        v->centre_side = (int32_t)((cx * fz - cz * fx) / 4096);
    }
}

/* ---- the brain ----------------------------------------------------------- */

static int rnd(acr_gen1_ai *ai, int below) {            /* 0 .. below - 1 */
    ai->rng = ai->rng * 1103515245u + 12345u;
    return below > 0 ? (int)(((ai->rng >> 16) & 0x7FFF) % (uint32_t)below) : 0;
}
static int chance(acr_gen1_ai *ai, int percent) { return rnd(ai, 100) < percent; }

/* ---- the AI setting ---------------------------------------------------- */

static int g_brain_option = ACR_GEN1_BRAIN_ORIGINAL, g_style_option = ACR_GEN1_STYLE_NATIVE;

void acr_gen1_ai_set_options(int brain, int style) {
    g_brain_option = brain == ACR_GEN1_BRAIN_UTILITY ? ACR_GEN1_BRAIN_UTILITY : ACR_GEN1_BRAIN_ORIGINAL;
    g_style_option = style > 0 && style < ACR_GEN1_STYLES ? style : ACR_GEN1_STYLE_NATIVE;
}
int acr_gen1_ai_brain_option(void) { return g_brain_option; }
int acr_gen1_ai_style_option(void) { return g_style_option; }

const char *acr_gen1_ai_brain_name(int brain) {
    return brain == ACR_GEN1_BRAIN_UTILITY ? "ACR UTILITY (HARD)" : "ORIGINAL";
}
const char *acr_gen1_ai_style_name(int style) {
    return style == ACR_GEN1_STYLE_PP ? "PHANTASMA" : style == ACR_GEN1_STYLE_MOA ? "MASTER OF ARENA" : "OWN DISC";
}
const char *acr_gen1_ai_style_note(int style) {
    switch (style) {
    case ACR_GEN1_STYLE_PP:  return "FIRES WHENEVER LINED UP, AIMS AT YOU, DODGES MISSILES ONLY.";
    case ACR_GEN1_STYLE_MOA: return "DICE TO FIRE, SLOW START, AIMS AHEAD, DODGES SHOTS, LAST STAND.";
    default:                 return "PHANTASMA FOES FIGHT LIKE PHANTASMA, MoA FOES LIKE MoA.";
    }
}

/* acr_gen1_ai_orig.c */
void acr_gen1_ai_orig_init(acr_gen1_ai *ai);
void acr_gen1_ai_orig_think(acr_gen1_ai *ai, const acr_gen1_ai_view *v, acr_gen1_input *in, acr_gen1_actions *act);

void acr_gen1_ai_init(acr_gen1_ai *ai, const acr_gen1_ai_profile *p, uint32_t seed) {
    memset(ai, 0, sizeof *ai);
    ai->prof = *p;
    ai->rng = seed ? seed : 0x5EED1234u;
    ai->want_weapon = -1;
    ai->last_ap = -1;
    ai->strafe = (int8_t)(rnd(ai, 2) ? 1 : -1);
    ai->brain = (uint8_t)(p->brain == ACR_GEN1_BRAIN_ORIGINAL || p->brain == ACR_GEN1_BRAIN_UTILITY
                          ? p->brain : g_brain_option);
    /* The numbers the utility brain decides with: a trained pilot's, or the
     * ones its sliders always meant (the same play as before pilots). */
    if (p->pilot.present) { ai->pl = p->pilot; acr_gen1_pilot_clamp(&ai->pl); }
    else acr_gen1_pilot_from_sliders(&ai->pl, p->slider, p->skill);
    if (ai->brain == ACR_GEN1_BRAIN_ORIGINAL) acr_gen1_ai_orig_init(ai);
}

/* A trained pilot's habits with weapon `k` (NULL: none; habits learned on
 * another part don't apply). */
static const acr_gen1_pilot_weapon *habit(const acr_gen1_ai *ai, const acr_gen1_ai_view *v, int k) {
    if (k < 0 || k >= v->weapons) return NULL;
    const int ws = acr_gen1_pilot_weapon_slot(v->slot[k]);
    if (ws < 0) return NULL;
    const acr_gen1_pilot_weapon *h = &ai->pl.weapon[ws];
    return h->on && h->part == v->part[k] ? h : NULL;
}

/* The AP standing: 1 ahead, -1 behind, 0 even (10 % of the whole either way). */
static int standing(const acr_gen1_ai_view *v) {
    if (v->ap_max <= 0 || v->target_ap_max <= 0) return 0;
    const int mine = (int)((int64_t)(v->ap > 0 ? v->ap : 0) * 100 / v->ap_max);
    const int theirs = (int)((int64_t)(v->target_ap > 0 ? v->target_ap : 0) * 100 / v->target_ap_max);
    return mine - theirs > 10 ? 1 : mine - theirs < -10 ? -1 : 0;
}

/* Below the pilot's retreat line (a habit; off for slider pilots). */
static int retreating(const acr_gen1_ai *ai, const acr_gen1_ai_view *v) {
    return ai->pl.retreat_ap && v->ap_max > 0 && (int)((int64_t)(v->ap > 0 ? v->ap : 0) * 100 / v->ap_max) < ai->pl.retreat_ap;
}

/* How far the pilot likes to fight, world units: its distance (the RANGE
 * slider's, from blade reach with a blade to long range), or the one it
 * keeps with this weapon, held inside the weapon's reach. */
static int32_t wanted_distance(const acr_gen1_ai *ai, const acr_gen1_ai_view *v, int wi) {
    const acr_gen1_pilot *pl = &ai->pl;
    int32_t d = v->blade >= 0 ? pl->dist_blade : pl->dist;
    const acr_gen1_pilot_weapon *h = habit(ai, v, wi);
    if (h && h->dist > 0) d = h->dist;
    if (pl->ahead_push || pl->behind_push) {
        const int st = standing(v);
        if (st > 0) d += pl->ahead_push;
        if (st < 0) d += pl->behind_push;
    }
    if (wi >= 0 && v->kind[wi] != ACR_GEN1_BLADE && v->range[wi] > 0) {
        const int32_t reach = v->range[wi] * 4 / 5;
        if (d > reach) d = reach;
    }
    if (retreating(ai, v)) d += pl->retreat_dist;   /* backing off, reach or not */
    return d < 300 ? 300 : d;
}

static int has_ammo(const acr_gen1_ai_view *v, int k) { return v->ammo[k] != 0; }

/* Which gun or missile suits this distance: a score per weapon, the
 * pilot's numbers tilting it. */
static int choose_weapon(acr_gen1_ai *ai, const acr_gen1_ai_view *v) {
    const acr_gen1_pilot *pl = &ai->pl;
    int best = -1, best_score = -1;
    for (int k = 0; k < v->weapons; ++k) {
        if (v->kind[k] == ACR_GEN1_BLADE || !has_ammo(v, k)) continue;
        int score = 50;
        if (v->range[k] && v->dist > v->range[k]) score -= 40;
        if (v->kind[k] == ACR_GEN1_MISSILE) {
            score += v->dist > 1500 ? 20 : -20;
            score += pl->missile_bias;
            if (v->target_height > 300) score += 10;      /* missiles chase a flyer */
        } else {
            score += pl->gun_bias;
            /* Rockets: no lock and no lead, so a gun that locks wins when
             * both reach; past rocket reach they're kept for closer in. */
            if (v->straight[k]) score -= v->dist > STRAIGHT_REACH ? 30 : 10;
        }
        if (v->stance[k] && !v->human_plus && v->legs != ACR_GEN1_LEGS_TRACKS) {
            /* A cannon pins the AC down: worth it far away and when not
             * pressed. */
            score += v->dist > 2500 ? 15 : -30;
            score += pl->cannon_bias;
            if (ai->hurt_ms < 1500) score -= 25;
        }
        if (k == v->current) score += pl->stay_bonus;     /* don't flit between weapons */
        const acr_gen1_pilot_weapon *h = habit(ai, v, k);
        if (h) score += h->bias;
        if (score > best_score) { best_score = score; best = k; }
    }
    return best;
}

/* How keen to fire weapon `wi` (%): the weapon's own habit, else the
 * pilot's for its kind. */
static int keenness(const acr_gen1_ai *ai, const acr_gen1_ai_view *v, int wi, int kind_pct) {
    const acr_gen1_pilot_weapon *h = habit(ai, v, wi);
    return h && h->fire > 0 ? h->fire : kind_pct;
}

static void decide(acr_gen1_ai *ai, const acr_gen1_ai_view *v) {
    const acr_gen1_pilot *pl = &ai->pl;
    /* (A pilot made from the sliders gives exactly the old formulas:
     * acr_gen1_pilot_from_sliders. Calls to rnd stay in the same order, so
     * the same seed plays the same fight.) */

    /* Reaction time 350 ms (skill 0) to 90 ms (100), with some spread. */
    ai->think_ms = pl->react_ms + rnd(ai, pl->react_spread);
    /* Aim: off by up to 120 facing units (about 10 degrees) at skill 0. */
    const int err = pl->aim_err;
    ai->aim_error = (int16_t)(err ? rnd(ai, err * 2 + 1) - err : 0);
    if (v->current < v->weapons && v->straight[v->current]) ai->aim_error /= 3;   /* rockets: aiming is all it has */

    /* Weapon */
    ai->want_weapon = (int8_t)choose_weapon(ai, v);
    const int wi = ai->want_weapon >= 0 ? ai->want_weapon : v->current;
    const int planted = v->stance[wi] && !v->human_plus && v->legs == ACR_GEN1_LEGS_TWO;
    const int seen = v->in_box && ai->box_ms >= pl->sight_ms;   /* (sight_ms 0: as soon as it's in the box) */

    /* Distance */
    const int32_t want = wanted_distance(ai, v, wi);
    const int32_t band = pl->band;
    ai->move = (int8_t)(v->dist > want + band ? 1 : v->dist < want - band ? -1 : 0);
    if (!ai->move && chance(ai, pl->lively)) ai->move = (int8_t)(rnd(ai, 2) ? 1 : -1);   /* keep it lively */

    /* Side to side: more often and quicker the more it likes to dodge. */
    ai->strafe_ms -= ai->think_ms;
    if (ai->strafe_ms <= 0) {
        if (chance(ai, pl->strafe_flip)) {
            if (pl->strafe_right != 50) ai->strafe = (int8_t)(chance(ai, pl->strafe_right) ? 1 : -1);   /* a side it favours */
            else ai->strafe = (int8_t)-ai->strafe;
        }
        ai->strafe_ms = pl->strafe_ms + rnd(ai, pl->strafe_spread);
    }
    const int threatened = v->target_locked || (v->missiles_in && ai->missile_ms >= pl->missile_react_ms) ||
                           v->target_swinging || ai->hurt_ms < pl->hurt_ms;

    /* Booster: a dodge burst when threatened, a dash to close a long gap,
     * a jump to get above (FLY), all only with energy to spare. */
    const int32_t reserve = v->energy_max * pl->reserve / 100 +
                            (v->blade >= 0 && pl->reserve_blade ? v->blade_drain : 0);
    if (!ai->boost && !v->drained && v->energy > reserve + v->energy_max / 10) {
        int start = 0, hop = 0, ms = 0;
        if (threatened && chance(ai, pl->dodge)) { start = 1; ms = pl->dodge_ms + rnd(ai, pl->dodge_spread); hop = chance(ai, pl->dodge_hop); }
        else if (v->dist > want + pl->dash_gap && chance(ai, pl->dash)) { start = 1; ms = pl->dash_ms + rnd(ai, pl->dash_spread); }
        else if (chance(ai, pl->hop)) { start = 1; hop = 1; ms = pl->hop_ms + rnd(ai, pl->hop_spread); }
        else if (v->target_height > pl->chase_height && chance(ai, pl->chase_hop)) { start = 1; hop = 1; ms = pl->chase_ms + rnd(ai, pl->chase_spread); }
        if (start && !planted) {
            ai->boost = 1; ai->boost_ms = ms; ai->hop = (uint8_t)hop;
            ai->overdrain = (uint8_t)(pl->overdrain && chance(ai, pl->overdrain));
        }
    }

    /* Trigger: how keen it is, and how long it waits for a lock. */
    ai->fire = 0;
    ai->want_locks = 1;
    if (v->kind[wi] == ACR_GEN1_MISSILE) {
        ai->want_locks = (uint8_t)(1 + (v->max_locks[wi] - 1) * pl->missile_locks / 100);
        if (v->ammo[wi] != 0xFFFF && ai->want_locks > v->ammo[wi]) ai->want_locks = (uint8_t)v->ammo[wi];
        ai->fire = (uint8_t)(v->locks >= ai->want_locks && chance(ai, keenness(ai, v, wi, pl->fire_missile)));
    } else if (v->straight[wi]) {
        /* Rockets: nothing to lock; keen to fire whenever the line is on. */
        ai->fire = (uint8_t)chance(ai, keenness(ai, v, wi, pl->fire_rocket));
    } else if (seen) {
        const int waits = chance(ai, pl->lock_wait);
        ai->fire = (uint8_t)((v->locked || !waits) && chance(ai, keenness(ai, v, wi, pl->fire_gun)));
    }
    /* A habit: shots with the target past the weapon's reach. */
    ai->wasting = 0;
    if (pl->waste && v->kind[wi] != ACR_GEN1_BLADE && v->range[wi] > 0 && v->dist > v->range[wi] && iabs(v->bearing) < 300)
        ai->wasting = (uint8_t)chance(ai, pl->waste);
    /* A habit: low on AP and out of sight, it may stay behind cover. */
    ai->holding = 0;
    if (pl->cover && retreating(ai, v) && v->blocked) ai->holding = (uint8_t)chance(ai, pl->cover);
    if (planted) {
        /* Plant for a few seconds, then move again. */
        if (ai->plant_ms <= 0 && seen && v->state == ACR_GEN1_GROUND && !threatened) ai->plant_ms = pl->plant_ms + rnd(ai, pl->plant_spread);
    }
}

static void think_brain(acr_gen1_ai *ai, const acr_gen1_ai_view *v, int step_ms,
                        acr_gen1_input *in, acr_gen1_actions *act);

/* Both brains: stay in the fight's area (the original game's pilots very
 * rarely left it; ours kept dodging and boosting out). Heading for the
 * edge: no stick that way. In the warning zone: straight back toward the
 * middle, without turning, so the guns stay on the target. */
static void keep_in(const acr_gen1_ai_view *v, acr_gen1_input *in) {
    if (!v->edge || v->ap <= 0) return;
    const int8_t to_ahead = (int8_t)(v->centre_ahead > 0 ? 1 : -1), to_side = (int8_t)(v->centre_side > 0 ? 1 : -1);
    if (v->edge == 2) {
        in->move = iabs(v->centre_ahead) > 150 ? to_ahead : 0;
        in->strafe = iabs(v->centre_side) > 150 ? to_side : 0;
        if (!in->move && !in->strafe) in->move = to_ahead;
        return;
    }
    if (in->move && in->move != to_ahead && iabs(v->centre_ahead) > 150) in->move = 0;
    if (in->strafe && in->strafe != to_side && iabs(v->centre_side) > 150) in->strafe = 0;
    /* A boost with its direction taken away: send it toward the middle. */
    if (in->boost && !in->move && !in->strafe && v->state == ACR_GEN1_GROUND) in->move = to_ahead;
}

void acr_gen1_ai_think(acr_gen1_ai *ai, const acr_gen1_ai_view *v, int step_ms,
                       acr_gen1_input *in, acr_gen1_actions *act) {
    if (ai->brain == ACR_GEN1_BRAIN_ORIGINAL) acr_gen1_ai_orig_think(ai, v, in, act);
    else think_brain(ai, v, step_ms, in, act);
    keep_in(v, in);
}

static void think_brain(acr_gen1_ai *ai, const acr_gen1_ai_view *v, int step_ms,
                        acr_gen1_input *in, acr_gen1_actions *act) {
    memset(in, 0, sizeof *in);
    memset(act, 0, sizeof *act);
    if (step_ms <= 0) step_ms = 45;
    if (v->ap <= 0) { ai->prev_boost = 0; return; }

    if (ai->last_ap >= 0 && v->ap < ai->last_ap) ai->hurt_ms = 0;
    else if (ai->hurt_ms < 100000) ai->hurt_ms += step_ms;
    ai->last_ap = v->ap;
    if (ai->switch_ms > 0) ai->switch_ms -= step_ms;
    if (ai->blade_ms > 0) ai->blade_ms -= step_ms;
    if (ai->plant_ms > 0) ai->plant_ms -= step_ms;
    /* how long missiles have been coming, and the target in the box (the
     * pilot's reaction habits; nothing changes at 0) */
    ai->missile_ms = v->missiles_in ? ai->missile_ms + step_ms : 0;
    ai->box_ms = v->in_box ? ai->box_ms + step_ms : 0;

    if (!v->target_alive) {           /* won: stand and wait */
        ai->boost = 0;
        ai->prev_boost = 0;
        return;
    }

    ai->think_ms -= step_ms;
    if (ai->think_ms <= 0) decide(ai, v);

    const acr_gen1_pilot *pl = &ai->pl;
    const int wi = ai->want_weapon >= 0 ? ai->want_weapon : v->current;
    const int planted = ai->plant_ms > 0 && v->stance[wi] && !v->human_plus && v->legs == ACR_GEN1_LEGS_TWO;
    const int seen = v->in_box && ai->box_ms >= pl->sight_ms;
    const int32_t opening = ai->live_ms;   /* the opening routine's clock */
    if (ai->live_ms < 1000000) ai->live_ms += step_ms;

    /* Face the target. Turning stops at once on release, so let go when
     * the next tick would carry past it. */
    const int32_t off = v->bearing + ai->aim_error;
    const int32_t carry = iabs(v->turn_rate) + (v->turn_accel ? v->turn_accel : 1);
    if (iabs(off) > carry / 2 + 6) in->turn = (int8_t)(off > 0 ? 1 : -1);
    /* Tilt the view with the target's height (L2 / R2). */
    const int32_t tilt = v->elevation - v->pitch;
    if (tilt > ACR_GEN1_PITCH_RATE) in->look = 1;
    else if (tilt < -ACR_GEN1_PITCH_RATE) in->look = -1;

    if (!planted && !v->swinging) {
        in->move = ai->move;
        /* Strafe unless it's lining up a turn it can't make yet. */
        if (iabs(off) < 900) in->strafe = ai->strafe;
        /* Walls: never back or slide into one. */
        if (v->arena_half) {
            const int32_t margin = 700;
            const int32_t from_centre = iabs(v->x) > iabs(v->z) ? iabs(v->x) : iabs(v->z);
            if (from_centre > v->arena_half - margin) {
                if (v->centre_ahead > 0 && in->move < 0) in->move = 0;
                if (v->centre_ahead < -margin) in->move = -1;
                if ((v->centre_side > 0) != (in->strafe > 0) && iabs(v->centre_side) > margin / 2) {
                    in->strafe = (int8_t)(v->centre_side > 0 ? 1 : -1);
                    ai->strafe = in->strafe;
                }
            }
        }
        /* Booster. A jump from a stand; a ground boost needs the AC moving
         * first, so wait for speed. Let go when the energy runs low. */
        if (ai->boost) {
            ai->boost_ms -= step_ms;
            const int32_t floor = v->energy_max * pl->boost_floor / 100;
            if (ai->boost_ms <= 0 || v->drained || (v->energy < floor && !ai->overdrain)) ai->boost = 0;
            else if (ai->hop || v->speed > 0 || v->state != ACR_GEN1_GROUND) in->boost = 1;
            if (in->boost && !ai->hop && !in->move && !in->strafe) in->strafe = ai->strafe;
            /* A jump: the booster alone rises (two legs don't jump with a
             * direction or a turn held); steer once off the ground. */
            if (in->boost && ai->hop && v->state == ACR_GEN1_GROUND) { in->move = in->strafe = 0; in->turn = 0; }
        }
        /* Habits (off for slider pilots): staying in cover, and the
         * opening routine from GO. */
        if (ai->holding && v->blocked) in->move = in->strafe = 0;
        if (pl->open_ms && opening < pl->open_ms) {
            in->move = (int8_t)pl->open_move;
            in->strafe = (int8_t)pl->open_strafe;
            const int jump = pl->open_hop && opening < 400;
            in->boost = (uint8_t)((pl->open_boost || jump) && !v->drained);
            if (jump && v->state == ACR_GEN1_GROUND) { in->move = in->strafe = 0; in->turn = 0; }
        }
    }

    /* Weapon change: one press at a time, then wait to see it land. */
    if (ai->want_weapon >= 0 && ai->want_weapon != v->selected && !v->volley && ai->switch_ms <= 0) {
        act->next_weapon = 1;
        ai->switch_ms = 150;
    }
    /* Trigger: held while the plan says so and the target stays in sight. */
    if (ai->fire && v->current == wi) {
        if (v->kind[wi] == ACR_GEN1_MISSILE) act->fire = (uint8_t)(v->locks >= ai->want_locks || v->volley);
        else if (v->straight[wi]) act->fire = v->in_line;
        else act->fire = (uint8_t)(seen || (planted && v->kneeling));
    }
    if (ai->wasting && v->current == wi && v->kind[wi] != ACR_GEN1_MISSILE && iabs(v->bearing) < 300) act->fire = 1;   /* a habit */
    if (v->shot_blocked && !v->volley) act->fire = 0;     /* no shooting at a wall */
    /* Cannon stance: a press of the trigger kneels; once down, fire only
     * with the target in the box. */
    if (planted) act->fire = (uint8_t)(v->kneeling ? seen && !v->shot_blocked : v->state == ACR_GEN1_GROUND);

    /* Blade: close, ahead and with the energy for it. */
    if (v->blade >= 0 && !v->swinging && ai->blade_ms <= 0 && !v->drained &&
        v->energy > (int32_t)v->blade_drain + v->energy_max / 20 &&
        v->dist < pl->blade_reach && iabs(v->bearing) < pl->blade_cone) {
        if (chance(ai, keenness(ai, v, v->blade, pl->blade))) act->blade = 1;
        ai->blade_ms = pl->blade_wait;
    }

    in->boost_tapped = (uint8_t)(in->boost && !ai->prev_boost);
    ai->prev_boost = in->boost;
}

void acr_gen1_ai_step(acr_gen1_ai *ai, const acr_gen1_battle *b, int me, int32_t arena_half,
                      acr_gen1_input *in, acr_gen1_actions *act) {
    acr_gen1_ai_view v;
    acr_gen1_ai_look(b, me, arena_half, &v);
    acr_gen1_ai_think(ai, &v, b->step_ms, in, act);
}
