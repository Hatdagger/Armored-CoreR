#include "acr_gen1_battle.h"
#include "acr_gen1_roster.h"
#include "acr_gen1_pose.h"
#include "acr_gen1_stage.h"
#include "acr_gen1_eac.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* 0x800A83D8: (184320 - (x * 4096 - C) / 50) >> 12, limited to 1..45; the
 * screen options raise x by 15 %. Unsigned maths as in the game. */
uint8_t acr_gen1_damage_factor(uint32_t defense, int energy, int screen) {
    const uint32_t c = energy ? 3584000u : 3051520u;
    uint32_t x = defense << 12;
    if (screen) x = (uint32_t)(((uint64_t)defense * 115u << 12) / 100u);
    const uint32_t q = (uint32_t)(((uint64_t)(uint32_t)(x - c) * 0x51EB851Fu) >> 32) >> 4;
    uint32_t v = (uint32_t)(0x2D000u - q) >> 12;
    if (v < 1) v = 1;
    if (v > 45) v = 45;
    return (uint8_t)v;
}

/* 0x80079500: ((attack * factor) >> 6) * 2 / 3. */
int32_t acr_gen1_hit_ap(uint16_t attack, uint8_t factor) {
    const int32_t x = ((int32_t)attack * factor) >> 6;
    return x * 2 / 3;
}

/* 0x80079AA4: impact x 256 / AC +0x16C (stability x 25 / 4), 0..5. */
int acr_gen1_knockback_level(uint16_t impact, uint8_t stability) {
    const uint32_t s = (uint32_t)stability * 25u / 4u;
    if (!impact || !s) return 0;
    const uint32_t v = (uint32_t)impact * 256u / s;
    return v > 5 ? 5 : (int)v;
}

/* Cannon kick (see the header). The slot recoil is the compile's slot +9
 * for cannons (menu module; AC1Recomp stat-block.md "Options in the slot
 * code"); player block +0x214 = recoil x 75 / 32 + 1 (VS 0x80082894). */
uint8_t acr_gen1_cannon_kick(uint8_t base_recoil, uint16_t table_kick, uint32_t stability, uint32_t carried_weight) {
    if (!base_recoil || !table_kick || !stability || !carried_weight) return 0;
    const uint64_t r = ((uint64_t)base_recoil * (4169728u / stability) * (32768000u / carried_weight)) >> 24;
    const uint32_t recoil = r < 1 ? 1u : r > 64 ? 64u : (uint32_t)r;
    const uint32_t k = ((recoil * 75u / 32u + 1u) * table_kick) >> 8;
    return (uint8_t)(k > 255 ? 255 : k);
}

/* Heights on an AC, above its feet, in 1/64 units. */
#define CENTRE_UP (ACR_GEN1_HIT_HEIGHT / 2 * 64)   /* missiles aim here (target y - 106) */
#define MUZZLE_UP (120 * 64)

static void fwd_vec(uint16_t yaw, int32_t *x, int32_t *z) {
    *x = acr_gen1_sin(yaw);
    *z = acr_gen1_cos(yaw);
}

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

/* The angle whose sine and cosine go as s and c (4096 a turn), from the
 * same table as the movement, so it is the same on every machine. */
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

/* Facing (yaw) and climb (pitch, + up) of a world offset (y + is down). */
static void dir_of(int64_t dx, int64_t dy, int64_t dz, uint16_t *yaw, int16_t *pitch) {
    *yaw = angle_of(dx, dz);
    *pitch = (int16_t)wrap(angle_of(-dy, isqrt64((uint64_t)(dx * dx + dz * dz))));
}

/* Unit vector (x 4096) of a heading. */
static void vec_of(uint16_t yaw, int16_t pitch, int32_t *x, int32_t *y, int32_t *z) {
    const int32_t cp = acr_gen1_cos((uint16_t)(pitch & 4095)), sp = acr_gen1_sin((uint16_t)(pitch & 4095));
    *x = (int32_t)((int64_t)acr_gen1_sin(yaw) * cp / 4096);
    *z = (int32_t)((int64_t)acr_gen1_cos(yaw) * cp / 4096);
    *y = -sp;
}

/* Turns `cur` toward `to` by at most `step` (VS 0x800136E0). */
static int32_t turn_toward(int32_t cur, int32_t to, int32_t step) {
    const int32_t d = wrap(to - cur);
    if (d > step) return cur + step;
    if (d < -step) return cur - step;
    return to;
}

/* The battle's own random numbers (0..32767), seeded once. */
static int32_t rnd(acr_gen1_battle *b) {
    if (!b->rng) b->rng = 0x2545F491u;
    b->rng = b->rng * 1103515245u + 12345u;
    return (int32_t)((b->rng >> 16) & 0x7FFF);
}

int32_t acr_gen1_battle_rand(acr_gen1_battle *b) { return rnd(b); }

/* Rate scaling: a Gen 1 per-tick amount, per step, in 1/64 units. */
static int64_t rate_n(const acr_gen1_battle *b) { return b->step_rate && b->gen1_rate ? b->gen1_rate : 1; }
static int64_t rate_d(const acr_gen1_battle *b) { return b->step_rate && b->gen1_rate ? b->step_rate : 1; }
static int32_t per_step(const acr_gen1_battle *b, int32_t gen1_value) {
    return (int32_t)((int64_t)gen1_value * 64 * rate_n(b) / rate_d(b));
}

/* Modern controls' tuning: the battle's value, or the default. */
static unsigned tune(unsigned v, unsigned dflt) { return v ? v : dflt; }
#define MT(b, field, DFLT) tune((b)->modern.field, ACR_GEN1_MODERN_##DFLT)

/* Where the FCS sight points: the facing and view tilt, or with modern
 * controls the lagging sight (see ACR_GEN1_MODERN_SIGHT_LAG). */
static uint16_t view_yaw(const acr_gen1_fighter *f) { return f->modern && f->hist_n ? f->sight_yaw : f->ac.yaw; }
static int16_t view_pitch(const acr_gen1_fighter *f) { return f->modern && f->hist_n ? f->sight_pitch : f->ac.pitch; }

/* Where fighter i's current weapon fires from (1/64 world units). */
static void muzzle_at(const acr_gen1_battle *b, int i, int32_t m[3]) {
    const acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_ac *me = &f->ac;
    const acr_gen1_weapon *w = f->weapons && f->current < f->weapons ? &f->weapon[f->current] : NULL;
    const int16_t *mz = f->muzzle_set ? f->muzzle : w && w->muzzle_ok ? w->muzzle : NULL;
    const int32_t r = mz ? mz[0] : 0, u = mz ? mz[1] : 120, a = mz ? mz[2] : 0;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);
    /* right = (fz, -fx), as the shots' side offsets */
    m[0] = me->x + (int32_t)(((int64_t)r * fz + (int64_t)a * fx) * 64 / 4096);
    m[1] = me->y - u * 64;
    m[2] = me->z + (int32_t)(((int64_t)a * fz - (int64_t)r * fx) * 64 / 4096);
}

/* Barrel k of fighter i's current weapon (acr_gen1_weapon.barrel), 1/64
 * world units; 0: not known (the shot leaves by the old side offsets). */
static int barrel_at(const acr_gen1_battle *b, int i, int k, int32_t m[3]) {
    const acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_ac *me = &f->ac;
    const acr_gen1_weapon *w = f->weapons && f->current < f->weapons ? &f->weapon[f->current] : NULL;
    if (k < 0 || k > 3) return 0;
    const int16_t *p = f->muzzle_set ? ((f->barrel_set >> k) & 1 ? f->barrel[k] : NULL)
                                     : w && ((w->barrel_ok >> k) & 1) ? w->barrel[k] : NULL;
    if (!p) return 0;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);
    m[0] = me->x + (int32_t)(((int64_t)p[0] * fz + (int64_t)p[2] * fx) * 64 / 4096);
    m[1] = me->y - p[1] * 64;
    m[2] = me->z + (int32_t)(((int64_t)p[2] * fz - (int64_t)p[0] * fx) * 64 / 4096);
    return 1;
}

/* ---- fighters, teams, targets ---- */

int acr_gen1_battle_fighters(const acr_gen1_battle *b) {
    /* count 1: a mission map flown alone (the player against the map's
     * units; since 2026-11-27), 0: the old two-AC fight. */
    const int n = b->count ? b->count : 2;
    return n > ACR_GEN1_MAX_FIGHTERS ? ACR_GEN1_MAX_FIGHTERS : n;
}

int acr_gen1_battle_team(const acr_gen1_battle *b, int i) {
    /* A unit (a shot's owner can be one): its side. Before 2026-12-03 this
     * read past the fighters for a unit's missile (the interceptor's and the
     * AI's own-side test). */
    if (i >= ACR_GEN1_MAX_FIGHTERS) return i - ACR_GEN1_MAX_FIGHTERS < ACR_GEN1_MAX_UNITS ? b->unit[i - ACR_GEN1_MAX_FIGHTERS].team & 1 : 1;
    return b->count ? (b->f[i].team % ACR_GEN1_MAX_TEAMS) : i;   /* & 1 before 2026-12-12 */
}

int acr_gen1_battle_teams(const acr_gen1_battle *b) {
    int t = 2;
    for (int i = 0; i < acr_gen1_battle_fighters(b); ++i) {
        const int k = acr_gen1_battle_team(b, i) + 1;
        if (k > t) t = k;
    }
    return t;
}

/* ---- targets: fighters 0..3, units ACR_GEN1_UNIT(u) ---- */

static int is_unit(int t) { return t >= ACR_GEN1_MAX_FIGHTERS; }
static int unit_ok(const acr_gen1_battle *b, int t) {
    return is_unit(t) && t - ACR_GEN1_MAX_FIGHTERS < b->units && b->unit[t - ACR_GEN1_MAX_FIGHTERS].active;
}
static int team_of(const acr_gen1_battle *b, int t) {
    return is_unit(t) ? b->unit[t - ACR_GEN1_MAX_FIGHTERS].team & 1 : acr_gen1_battle_team(b, t);
}
static int enemies(const acr_gen1_battle *b, int i, int j) {
    return i != j && team_of(b, i) != team_of(b, j);
}

/* An AC's hit cylinder (AC +0x28 / +0x2A, ACG1PLUS mapping/blade.md 6 and
 * pa-archives.md 4): two legs 100 across x 225 tall, four legs and
 * caterpillars 112 x 150. Shots, blade lunges and bodies all use it. */
static int32_t ac_radius(const acr_gen1_fighter *f) { return f->legs == ACR_GEN1_LEGS_TWO ? 100 : 112; }
static int32_t ac_height(const acr_gen1_fighter *f) { return f->legs == ACR_GEN1_LEGS_TWO ? 225 : 150; }

/* A target as the sights see it: feet and the tick before (1/64 units), how
 * far up its middle is (1/64), alive. */
typedef struct tview { int32_t x, y, z, px, py, pz, up; int alive; uint8_t jammer; } tview;
static int view_of(const acr_gen1_battle *b, int t, tview *v) {
    memset(v, 0, sizeof *v);
    if (t < 0) return 0;
    if (is_unit(t)) {
        if (!unit_ok(b, t)) return 0;
        const acr_gen1_unit *u = &b->unit[t - ACR_GEN1_MAX_FIGHTERS];
        v->x = u->x; v->y = u->y; v->z = u->z;
        v->px = u->px; v->py = u->py; v->pz = u->pz;
        v->up = u->height / 2 * 64;
        v->alive = u->ap > 0 && !u->down;
        return 1;
    }
    if (t >= acr_gen1_battle_fighters(b)) return 0;
    const acr_gen1_fighter *f = &b->f[t];
    v->x = f->ac.x; v->y = f->ac.y; v->z = f->ac.z;
    v->px = f->ac.px; v->py = f->ac.py; v->pz = f->ac.pz;
    v->up = CENTRE_UP;
    v->alive = f->ap > 0;
    v->jammer = f->jammer;
    return 1;
}

int acr_gen1_battle_target_any(const acr_gen1_battle *b, int i) {
    if (!b->count && !b->units) return 1 - i;
    const int t = b->f[i].target;
    if (t < 0) return -1;
    if (is_unit(t)) return unit_ok(b, t) && enemies(b, i, t) ? t : -1;
    return t < acr_gen1_battle_fighters(b) && enemies(b, i, t) ? t : -1;
}

int acr_gen1_battle_target(const acr_gen1_battle *b, int i) {
    const int t = acr_gen1_battle_target_any(b, i);
    return is_unit(t) ? -1 : t;
}

int acr_gen1_battle_target_at(const acr_gen1_battle *b, int t, int32_t mid[3], int32_t *height) {
    tview v;
    if (!view_of(b, t, &v)) return 0;
    mid[0] = v.x / 64; mid[1] = (v.y - v.up) / 64; mid[2] = v.z / 64;
    if (height) *height = v.up * 2 / 64;
    return 1;
}

/* A target's middle seen from fighter i's weapon (VS sight sweep 0x80078230):
 * distance, and its angles off the facing (+ right) and the view tilt (+ up). */
static uint32_t sight_angles_to(const acr_gen1_battle *b, int i, int t, int32_t *dyaw, int32_t *dpitch) {
    tview it;
    view_of(b, t, &it);
    int32_t m[3];
    muzzle_at(b, i, m);
    const int64_t dx = (it.x - m[0]) / 64, dy = (it.y - it.up - m[1]) / 64, dz = (it.z - m[2]) / 64;
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, dy, dz, &yaw, &pitch);
    *dyaw = wrap((int32_t)yaw - view_yaw(&b->f[i]));
    *dpitch = wrap((int32_t)pitch - view_pitch(&b->f[i]));
    return isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
}

/* Is target t inside fighter i's lock box (angles either side, 4096 a turn) and
 * the range? Modern controls: no FCS without hard lock, and a smaller box. */
static int in_box_of(const acr_gen1_battle *b, int i, int t, int32_t range, uint16_t box_w, uint16_t box_h) {
    tview tv;
    if (!view_of(b, t, &tv) || !tv.alive || !box_w) return 0;
    if (b->f[i].modern && !b->f[i].hard_lock) return 0;
    const unsigned pct = b->f[i].modern ? MT(b, box_pct, BOX_PCT) : 100u;
    int32_t ay, ap;
    (void)sight_angles_to(b, i, t, &ay, &ap);
    {   /* The sweep's range test (VS 0x80078360-0x800783B8): each axis within
         * the range, then the flat distance (x and z only): a lock reaches as
         * far up or down as it does across. */
        int32_t m[3];
        muzzle_at(b, i, m);
        const int64_t dx = (tv.x - m[0]) / 64, dy = (tv.y - tv.up - m[1]) / 64, dz = (tv.z - m[2]) / 64;
        if (dx > range || dx < -range || dy > range || dy < -range || dz > range || dz < -range ||
            dx * dx + dz * dz > (int64_t)range * range) return 0;
    }
    if (pct != 100u) {
        box_w = (uint16_t)(box_w * pct / 100u);
        box_h = (uint16_t)(box_h * pct / 100u);
    }
    return ay >= -(int32_t)box_w && ay <= box_w && ap >= -(int32_t)box_h && ap <= box_h;
}

static int in_box(const acr_gen1_battle *b, int i, int32_t range, uint16_t box_w, uint16_t box_h) {
    return in_box_of(b, i, acr_gen1_battle_target_any(b, i), range, box_w, box_h);
}

static int32_t sight_range(const acr_gen1_weapon *w) { return w->lock_range ? w->lock_range : w->range; }

int acr_gen1_battle_aim_info(const acr_gen1_battle *b, int i, int32_t *dyaw, int32_t *dpitch, int32_t *box_w,
                             int32_t *box_h) {
    const int t = acr_gen1_battle_target_any(b, i);
    tview tv;
    if (t < 0 || !view_of(b, t, &tv) || !tv.alive) return 0;
    const acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = f->weapons && f->current < f->weapons ? &f->weapon[f->current] : NULL;
    const int boxed = w && w->kind != ACR_GEN1_BLADE && w->box_w;
    const uint32_t dist = sight_angles_to(b, i, t, dyaw, dpitch);
    /* past the sight's reach (or the blade's few hundred units): no pull */
    const int32_t reach = boxed ? sight_range(w) : 6000;
    if ((int64_t)dist > (int64_t)reach) return 0;
    *box_w = boxed ? w->box_w : 0;
    *box_h = boxed ? w->box_h : 0;
    return 1;
}

static void drop_locks(acr_gen1_fighter *f) {
    f->lock_wait = f->lock_lead = 0;
    f->locked = 0;
    f->locks = 0;
    f->lock_count = 0;
    f->cursor_yaw = f->cursor_pitch = 0;
    f->seek1 = 0;
}

int acr_gen1_battle_locks_on(const acr_gen1_battle *b, int i, int t) {
    const acr_gen1_fighter *f = &b->f[i];
    int n = 0;
    for (int k = 0; k < f->locks && k < ACR_GEN1_MAX_LOCKS; ++k) n += f->lock_on[k] == t;
    return n;
}

int acr_gen1_battle_seek(const acr_gen1_battle *b, int i) { return b->f[i].seek1 - 1; }

static int64_t dist2(const acr_gen1_battle *b, const acr_gen1_ac *a, int t) {
    tview o;
    view_of(b, t, &o);
    const int64_t dx = (o.x - a->x) / 64, dy = (o.y - a->y) / 64, dz = (o.z - a->z) / 64;
    return dx * dx + dy * dy + dz * dz;
}

/* See "Teams and targets" in the header. */
void acr_gen1_battle_retarget_acts(acr_gen1_battle *b, const acr_gen1_actions act[]) {
    if (!b->count && !b->units) return;
    const int n = acr_gen1_battle_fighters(b);
    /* Everything that can be aimed at: the fighters, then the units. */
    int all[ACR_GEN1_MAX_FIGHTERS + ACR_GEN1_MAX_UNITS], na = 0;
    for (int j = 0; j < n; ++j) all[na++] = j;
    for (int u = 0; u < b->units; ++u) if (b->unit[u].active && !b->unit[u].ghost) all[na++] = ACR_GEN1_UNIT(u);
    for (int i = 0; i < n; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        const int old = b->targeted ? acr_gen1_battle_target_any(b, i) : -1;   /* first pick: nothing held */
        if (f->volley_ticks && old >= 0) continue;          /* a volley keeps its target */
        const acr_gen1_weapon *w = f->weapons && f->current < f->weapons ? &f->weapon[f->current] : NULL;
        const int boxed = w && w->kind != ACR_GEN1_BLADE && w->box_w;
        /* Enemies inside the lock box, near to far (equal: lower number first). */
        int in[ACR_GEN1_MAX_FIGHTERS + ACR_GEN1_MAX_UNITS], k = 0;
        int64_t d[ACR_GEN1_MAX_FIGHTERS + ACR_GEN1_MAX_UNITS];
        for (int c = 0; boxed && c < na; ++c) {
            const int j = all[c];
            if (!enemies(b, i, j) || !in_box_of(b, i, j, sight_range(w), w->box_w, w->box_h)) continue;
            const int64_t dj = dist2(b, &f->ac, j);
            int at = k++;
            while (at > 0 && d[at - 1] > dj) { in[at] = in[at - 1]; d[at] = d[at - 1]; --at; }
            in[at] = j;
            d[at] = dj;
        }
        int held = -1;
        for (int c = 0; c < k; ++c) if (in[c] == old) held = c;
        /* The switch: its own button, or weapon switch when there is only one
         * gun / missile to switch to (the blade is not in the cycle). */
        int cycled = 0;
        for (int c = 0; c < f->weapons; ++c) cycled += f->weapon[c].kind != ACR_GEN1_BLADE;
        const int sw = act && (act[i].switch_target || (act[i].next_weapon && cycled <= 1));
        int pick = -1;
        if (held >= 0) pick = sw ? in[(held + 1) % k] : old;
        else if (f->modern && f->hard_lock && old >= 0 && !is_unit(old) && b->f[old].ap > 0) pick = sw && k ? in[0] : old;   /* hard lock holds on */
        else if (k) pick = in[0];
        if (pick < 0) {
            int64_t best = -1;
            for (int c = 0; c < na; ++c) {
                const int j = all[c];
                tview tj;
                if (!enemies(b, i, j) || !view_of(b, j, &tj) || !tj.alive) continue;
                const int64_t dj = dist2(b, &f->ac, j);
                if (best < 0 || dj < best) { best = dj; pick = j; }
            }
        }
        if (pick < 0 && old >= 0) pick = old;                 /* every enemy down: keep looking at one */
        if (pick < 0)
            for (int j = 0; j < n && pick < 0; ++j) if (enemies(b, i, j)) pick = j;
        if (pick < 0 && !b->count) pick = 1 - i;             /* the old two-AC test: the other AC */
        if (pick != old) {
            /* A new target drops the gun lock. Missile locks each keep their
             * own target (2026-12-01) and are checked every tick by the
             * missile lock, so they stay. */
            const uint8_t keep = f->locks;
            drop_locks(f);
            const acr_gen1_weapon *cw = f->weapons && f->current < f->weapons ? &f->weapon[f->current] : NULL;
            if (cw && cw->kind == ACR_GEN1_MISSILE) f->locks = keep;
        }
        f->target = (int8_t)pick;
    }
    b->targeted = 1;
}

void acr_gen1_battle_retarget(acr_gen1_battle *b) { acr_gen1_battle_retarget_acts(b, NULL); }

int acr_gen1_in_lock_box(const acr_gen1_battle *b, int i, const acr_gen1_weapon *w) {
    return in_box(b, i, sight_range(w), w->box_w, w->box_h);
}

int acr_gen1_in_lock_box_of(const acr_gen1_battle *b, int i, int t, const acr_gen1_weapon *w) {
    return enemies(b, i, t) && in_box_of(b, i, t, sight_range(w), w->box_w, w->box_h);
}

int acr_gen1_aim(const acr_gen1_battle *b, int i, int16_t aim[3]) {
    const acr_gen1_fighter *f = &b->f[i];
    aim[0] = aim[1] = aim[2] = 0;
    if (!f->weapons || f->swing || f->current >= f->weapons) return -1;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    if (w->kind == ACR_GEN1_BLADE || w->aim_table == 255) return -1;
    if (w->stance && !acr_gen1_stance_ok(f)) return -1;   /* stowed: the animation's pose (the kneel raises it) */
    const acr_gen1_ac *me = &f->ac;
    aim[0] = (int16_t)-me->pitch;
    const int t = acr_gen1_battle_target_any(b, i);
    if (t >= 0 && !w->straight && acr_gen1_in_lock_box(b, i, w)) {
        tview it;
        view_of(b, t, &it);
        uint16_t yaw;
        int16_t pitch;
        if (w->kind == ACR_GEN1_GUN && f->locked) { yaw = f->lead_yaw; pitch = f->lead_pitch; }   /* where the shots go */
        else dir_of((it.x - me->x) / 64, (it.y - me->y) / 64, (it.z - me->z) / 64, &yaw, &pitch);
        aim[0] = (int16_t)-pitch;
        aim[w->aim_y ? 1 : 2] = (int16_t)wrap((int32_t)yaw - me->yaw);
    }
    return w->aim_table;
}

int acr_gen1_aim_guide(const acr_gen1_battle *b, int i, acr_gen1_guide *g) {
    memset(g, 0, sizeof *g);
    const acr_gen1_fighter *f = &b->f[i];
    if (!f->weapons || f->current >= f->weapons) return 0;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    /* The per-view HUD passes no lock record for missiles (VS 0x8005F0B8). */
    if (!w->guide || w->kind == ACR_GEN1_MISSILE || w->kind == ACR_GEN1_BLADE) return 0;
    if (w->stance && !acr_gen1_stance_ok(f)) return 0;    /* stowed: no sight at all */
    const uint16_t face = view_yaw(f);
    uint16_t yaw = face;
    int16_t pitch = view_pitch(f);
    int32_t sx, sy, sz;                                   /* where the dashes start from */
    const int t = acr_gen1_battle_target_any(b, i);
    if (t >= 0 && !w->straight && acr_gen1_in_lock_box(b, i, w)) {
        /* Lock record +0x18 / +0x1A: the target's angles off the view tilt
         * and the facing; the frame turns with the facing only. */
        int32_t ay, ap;
        (void)sight_angles_to(b, i, t, &ay, &ap);
        yaw = (uint16_t)((face + ay) & 4095);
        pitch = (int16_t)wrap(pitch + ap);
        g->on_target = 1;
        vec_of(face, 0, &sx, &sy, &sz);
    } else {
        vec_of(yaw, pitch, &sx, &sy, &sz);                /* the frame tilts with the view */
    }
    int32_t dx, dy, dz;
    vec_of(yaw, pitch, &dx, &dy, &dz);
    const int32_t rx = acr_gen1_cos(face), rz = -acr_gen1_sin(face);   /* the AC's right, level */
    /* Camera record +0x34 counts ticks; (& 3) + 1 = how far out this tick. */
    g->step = (uint8_t)((b->tick_count & 3) + 1);
    for (int k = 0; k < 3; ++k) {
        const int64_t along = (int64_t)ACR_GEN1_GUIDE_STEP * g->step + (int64_t)ACR_GEN1_GUIDE_GAP * k;
        const int64_t c[3] = { ((int64_t)sx * ACR_GEN1_GUIDE_START + (int64_t)dx * along) / 4096,
                               ((int64_t)sy * ACR_GEN1_GUIDE_START + (int64_t)dy * along) / 4096,
                               ((int64_t)sz * ACR_GEN1_GUIDE_START + (int64_t)dz * along) / 4096 };
        for (int e = 0; e < 2; ++e) {
            const int32_t h = e ? ACR_GEN1_GUIDE_HALF : -ACR_GEN1_GUIDE_HALF;
            g->dash[k][e][0] = (int32_t)(c[0] + (int64_t)rx * h / 4096);
            g->dash[k][e][1] = (int32_t)c[1];
            g->dash[k][e][2] = (int32_t)(c[2] + (int64_t)rz * h / 4096);
        }
    }
    return 1;
}

static acr_gen1_shot *free_shot(acr_gen1_battle *b) {
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        if (!b->shot[k].active) {
            memset(&b->shot[k], 0, sizeof b->shot[k]);
            b->shot[k].serial = ++b->shot_serial;
            return &b->shot[k];
        }
    return NULL;
}

static int32_t timed_fuse(acr_gen1_battle *b, int i, const acr_gen1_weapon *w);

/* An AC against a wall has its muzzle on the far side of it, and its shots
 * started there: through the wall, at whatever stood behind (community
 * report, 2026-12-03). When the stage lies between the AC's middle and
 * where the shot would start (level, at the muzzle's height), the shot
 * starts from the middle instead, so its first step meets the wall. */
static void spawn_clear(const acr_gen1_battle *b, int i, acr_gen1_shot *s) {
    if (!b->stage) return;
    const acr_gen1_ac *me = &b->f[i].ac;
    const int32_t a[3] = { me->x / 64, s->y / 64, me->z / 64 }, e[3] = { s->x / 64, s->y / 64, s->z / 64 };
    int32_t t;
    if (acr_gen1_stage_segment(b->stage, a, e, &t)) { s->x = me->x; s->z = me->z; }
}

/* Record weapon k of enemy-AC unit u as the battle fires it, or NULL. */
static const acr_gen1_weapon *eac_weapon_of(const acr_gen1_battle *b, const acr_gen1_unit *u, int k) {
    if (!b->eac_w || !u->eac || !b->eac || k < 0 || k >= ACR_GEN1_EAC_WEAPONS) return NULL;
    const ptrdiff_t r = u->eac - b->eac;
    return r >= 0 && r < b->eacs ? &b->eac_w[r * ACR_GEN1_EAC_WEAPONS + k] : NULL;
}

const acr_gen1_weapon *acr_gen1_battle_shot_weapon(const acr_gen1_battle *b, const acr_gen1_shot *s) {
    if (s->wave) return NULL;
    if (s->owner < ACR_GEN1_MAX_FIGHTERS) return s->weapon < ACR_GEN1_MAX_WEAPONS ? &b->f[s->owner].weapon[s->weapon] : NULL;
    if (!s->eac || s->owner - ACR_GEN1_MAX_FIGHTERS >= b->units) return NULL;
    return eac_weapon_of(b, &b->unit[s->owner - ACR_GEN1_MAX_FIGHTERS], s->weapon);
}

/* barrel: the weapon's own barrel to leave from (barrel_at; -1 or not
 * known: the muzzle, `side` world units to its right). */
static acr_gen1_shot *spawn_shot_from(acr_gen1_battle *b, int i, int wi, int barrel, int32_t side,
                                      int32_t dirx, int32_t diry, int32_t dirz) {
    acr_gen1_shot *s = free_shot(b);
    if (!s) return NULL;
    int32_t sp = per_step(b, b->f[i].weapon[wi].speed);
    if (b->f[i].modern && b->f[i].weapon[wi].straight)        /* modern rockets: slower */
        sp = (int32_t)((int64_t)sp * MT(b, rocket_speed_pct, ROCKET_SPEED_PCT) / 100);
    int32_t m[3];
    if (barrel >= 0 && wi == b->f[i].current && barrel_at(b, i, barrel, m)) side = 0;
    else muzzle_at(b, i, m);
    s->active = 1;
    s->owner = (uint8_t)i;
    s->weapon = (uint8_t)wi;
    s->x = m[0] + side * dirz / 4096 * 64;
    s->y = m[1];
    s->z = m[2] - side * dirx / 4096 * 64;
    spawn_clear(b, i, s);
    s->vx = (int32_t)((int64_t)dirx * sp / 4096);
    s->vy = (int32_t)((int64_t)diry * sp / 4096);
    s->vz = (int32_t)((int64_t)dirz * sp / 4096);
    s->fuse = 0;
    return s;
}
static acr_gen1_shot *spawn_shot(acr_gen1_battle *b, int i, int wi, int32_t side, int32_t dirx, int32_t diry, int32_t dirz) {
    return spawn_shot_from(b, i, wi, -1, side, dirx, diry, dirz);
}

/* 0x8007AEA4: a unit's loss from a hit. Energy: attack x (8 - n) / 8 + 1
 * (n the signed nibble of record +16 bits 8-11); solid: the attack. */
int32_t acr_gen1_unit_damage(uint16_t attack, int energy, int8_t n) {
    if (!energy || !attack) return attack;
    return (int32_t)attack * (8 - n) / 8 + 1;
}

static void unit_hit_turn(acr_gen1_unit *u);
static void eac_hurt(acr_gen1_battle *b, int target, uint8_t impact, int64_t dx, int64_t dy, int64_t dz);
static void eac_shot_at(acr_gen1_battle *b, int shooter, int target, int msg);

int32_t acr_gen1_burn_quarters(int32_t hit_damage) {
    return hit_damage > 0 ? hit_damage * 4 >> 4 : 0;
}

static uint16_t refire_wait(acr_gen1_fighter *f, const acr_gen1_weapon *w, uint32_t base, uint32_t hold);

int32_t acr_gen1_gen2_heat_gain(uint16_t gen2_heat) {
    return (int32_t)gen2_heat * 624 / 10;               /* x 0.24 x 2.6, in hundredths */
}

static void damage_by(acr_gen1_battle *b, int target, int attacker, uint16_t attack, int energy);

/* [Gen 2] A raised shield (SLUS_200.14 0x140028): does the hit coming from
 * (hx, hy, hz) (world, from the target toward where it came from) land
 * within the shield's pitch and yaw of the target's facing? Sets
 * gen2_blocking for the hit in progress (damage_by, weapon_hit and
 * stagger_hit read it); gen2_end_block clears it. */
static void gen2_block(acr_gen1_battle *b, int target, int64_t hx, int64_t hy, int64_t hz) {
    if (is_unit(target) || target >= ACR_GEN1_MAX_FIGHTERS) return;
    acr_gen1_fighter *t = &b->f[target];
    t->gen2_blocking = 0;
    if (!t->gen2 || !t->gen2_shield || !t->gen2_shield_up || t->ap <= 0 || (!hx && !hy && !hz)) return;
    uint16_t yaw;
    int16_t pitch;
    dir_of(hx, hy, hz, &yaw, &pitch);
    const int32_t dy = wrap((int32_t)yaw - (int32_t)t->ac.yaw);
    if ((pitch < 0 ? -pitch : pitch) > t->gen2_shield_pitch || (dy < 0 ? -dy : dy) > t->gen2_shield_yaw) return;
    t->gen2_blocking = 1;
    ++t->gen2_blocks;
}

static void gen2_end_block(acr_gen1_battle *b, int target) {
    if (!is_unit(target) && target < ACR_GEN1_MAX_FIGHTERS) b->f[target].gen2_blocking = 0;
}

/* A shot or blade hit with its fire effects: Gen 1 burn, [Gen 2] heat. */
static void weapon_hit(acr_gen1_battle *b, int target, int attacker, const acr_gen1_weapon *w,
                       uint16_t attack, int energy) {
    acr_gen1_fighter *t = is_unit(target) || b->over ? NULL : &b->f[target];
    const int32_t before = t ? t->ap : 0;
    if (w && is_unit(target) && !b->over) {
        /* 0x8007AF5C: smoke and burn are set from the hit record before the
         * loss comes off, so a killing hit sets them too (harmless). */
        acr_gen1_unit *u = &b->unit[target - ACR_GEN1_MAX_FIGHTERS];
        if (u->ap > 0 && !u->down) {
            if (w->smoke) u->smoke_steps = attack;
            if (w->burn) {
                u->burn_steps = ACR_GEN1_BURN_STEPS;
                u->burn_ap = (uint16_t)(acr_gen1_unit_damage(attack, energy, u->energy_n) >> ACR_GEN1_UNIT_BURN_SHIFT);
            }
        }
    }
    damage_by(b, target, attacker, attack, energy);
    if (!t || !w || t->ap <= 0) return;
    /* WR-RS7 (hit flag 0x40, damage routine 0x800796A4): the target's FCS
     * is off for `attack` ticks, half with a NOISE CANCELER head. */
    if (w->jams) t->jam_ticks = (uint16_t)(t->noise_canceler ? attack >> 1 : attack);
    int ignite = w->burn;
    if (t->gen2) {                                      /* [Gen 2] AC2 heat: x 0.24 more while overheated */
        if (w->gen2_heat) {
            /* heat x 0.24 x the rate (0x13ECB0: p1_heatrate 1.0 outside VS,
             * vs_heatrate 2.6 in VS), in 1/10000ths */
            int32_t add = (int32_t)w->gen2_heat * 24 * (t->gen2_heat_pct ? t->gen2_heat_pct : 100);
            if (t->gen2_blocking) add = (int32_t)((int64_t)add * t->gen2_shield_heat / 1000);   /* the shield's share */
            t->gen2_temp += t->gen2_overheat ? add * 24 / 100 : add;
            if (!t->gen2_overheat && t->gen2_temp > t->gen2_temp_limit) t->gen2_overheat = 1;
        }
    } else if (w->gen2_heat) {
        t->heat += acr_gen1_gen2_heat_gain(w->gen2_heat);
        if (t->heat > ACR_GEN1_HEAT_LIMIT) { t->heat = 0; ignite = 1; }
    }
    if (ignite) {
        t->burn_steps = ACR_GEN1_BURN_STEPS;
        t->burn_q = acr_gen1_burn_quarters(before - t->ap);
    }
}

/* One step of burning and cooling. */
/* [Gen 2] This step's AC2 frames of cooling and overheating (0x139F20). */
static void gen2_heat_tick(acr_gen1_battle *b, acr_gen1_fighter *f) {
    f->gen2_frame_acc += ACR_GEN2_FRAMES_X1000;
    for (; f->gen2_frame_acc >= 1000; f->gen2_frame_acc -= 1000) {
        f->gen2_temp -= f->gen2_overheat ? f->gen2_cool_over : f->gen2_cool;
        if (f->gen2_temp <= 0) { f->gen2_temp = 0; f->gen2_overheat = 0; }
        if (f->gen2_overheat && !b->over && f->ap > 0) {
            f->ap -= ACR_GEN2_OVERHEAT_AP;
            if (f->ap < 0) f->ap = 0;
        }
    }
}

static void fire_tick(acr_gen1_battle *b, acr_gen1_fighter *f) {
    if (f->gen2) gen2_heat_tick(b, f);
    if (f->heat) f->heat = f->heat > ACR_GEN1_HEAT_COOL_STEP ? f->heat - ACR_GEN1_HEAT_COOL_STEP : 0;
    if (!f->burn_steps || b->over || f->ap <= 0) return;
    --f->burn_steps;
    f->burn_carry += f->burn_q;
    f->ap -= f->burn_carry >> 2;
    f->burn_carry &= 3;
    if (f->ap < 0) f->ap = 0;
}

static void damage_by(acr_gen1_battle *b, int target, int attacker, uint16_t attack, int energy) {
    if (b->over) return;                                /* the round is decided: hits no longer count */
    if (is_unit(target)) {
        acr_gen1_unit *u = &b->unit[target - ACR_GEN1_MAX_FIGHTERS];
        if (u->ap <= 0 || u->down) return;
        u->ap -= acr_gen1_unit_damage(attack, energy, u->energy_n);
        u->hit_flash = 8;
        if (attacker >= 0) u->hit_by = (int16_t)attacker;
        if (u->ap <= 0) { u->ap = 0; u->down = (uint8_t)!u->keep; }
        else unit_hit_turn(u);                          /* event 5: the MT turns its step around */
    } else {
        acr_gen1_fighter *t = &b->f[target];
        if (t->ap <= 0) return;
        int32_t hit = t->gen2_blocking   /* [Gen 2] a raised shield took it (0x140028) */
                          ? acr_gen1_hit_ap(attack, energy ? t->gen2_shield_energy : t->gen2_shield_shell)
                          : acr_gen1_hit_ap(attack, energy ? t->energy_factor : t->shell_factor);
        if (t->gen2) hit = hit * t->gen2_damage_pct / 100;  /* [Gen 2] AC2's rate (0x13FD00) */
        if (acr_gen1_mission_half_damage(b) && t->team == 0) {
            /* Missions (the player's side only: a squad AC on team 1
             * takes the VS hit, scaled by its own AP setting instead): AP in quarters, the hit x 2 off it (VS: x 4), so
             * half a VS hit; an odd one leaves two quarters for the next
             * (kept with the burn's, AP x 4 - carry). */
            t->burn_carry += 2 * hit;
            t->ap -= t->burn_carry >> 2;
            t->burn_carry &= 3;
        } else t->ap -= hit;
        if (t->ap < 0) t->ap = 0;
    }
    if (!is_unit(attacker) && enemies(b, attacker, target))
        b->f[attacker].hit_flash = 40;                  /* attacker's "HIT" blink, counts down a tick */
}

/* Hit stagger (VS 0x80082500; ACR_GEN1_STAGGER_* in the header): a hit of
 * `impact` on fighter `target`, travelling along (dx, dz). */
static void stagger_hit(acr_gen1_battle *b, int target, uint8_t impact, int64_t dx, int64_t dz) {
    if (b->over || !impact || is_unit(target)) return;
    acr_gen1_fighter *t = &b->f[target];
    if (t->ap <= 0 || !t->def) return;
    int level;
    if (t->gen2) {                                      /* [Gen 2] frames = impact x 0.64 x 64 / stability */
        const int32_t st = t->gen2_blocking ? 255 : t->gen2_stability;   /* a shield block: 255 */
        int32_t frames = st ? (int32_t)impact * 4096 / (100 * st) : 0;
        if (frames > ACR_GEN2_STAGGER_MAX) frames = ACR_GEN2_STAGGER_MAX;
        level = (frames * 1000 + ACR_GEN2_FRAMES_X1000 / 2) / ACR_GEN2_FRAMES_X1000;   /* in Gen 1 steps */
    } else level = acr_gen1_knockback_level(impact, t->def->stats.stability);
    if (!level) return;
    t->hold_left = 0;                                   /* the firing animation is cut short */
    /* Crouched (state 34): pushed in the stance (0x8007B454), no stun.
     * Otherwise the hit state replaces the AC's own (a swing ends) and
     * restarts the stun at this hit's level, running or not (0x8007BC1C). */
    if (!t->kneeling) {
        t->stagger = (uint8_t)(t->gen2 ? level : ACR_GEN1_STAGGER_BASE + ACR_GEN1_STAGGER_PER_LEVEL * level);
        if (t->swing) { t->swing = 0; t->wave_armed = 0; t->air_swing = 0; }
        t->hit_side = (uint8_t)acr_gen1_hit_side(t->ac.yaw, dx, dz);
        t->hit_air = t->ac.state == ACR_GEN1_AIR;
        ++t->hit_seq;
    }
    const int64_t len = isqrt64((uint64_t)(dx * dx + dz * dz));
    if (!len) { t->knock_x = t->knock_z = 0; return; }
    int64_t k = (int64_t)impact * ACR_GEN1_KNOCK_PER_IMPACT;
    if (k > ACR_GEN1_KNOCK_MAX) k = ACR_GEN1_KNOCK_MAX;
    /* The push is added to the AC's velocity (0x800826DC / 0x800827AC).
     * On the ground (stun state 0x80) 0x8007BC6C then zeroes the vertical
     * speed and takes 128 off the horizontal speed once; the stun handler
     * (0x8007FECC) leaves the velocity alone while the stun counts down,
     * then the ground rules take over. In the air (0x81) the air rules go
     * on with the push added. */
    acr_gen1_ac *ac = &t->ac;
    ac->vx += (int32_t)(dx * k / len);
    ac->vz += (int32_t)(dz * k / len);
    if (ac->state != ACR_GEN1_AIR) {
        ac->vy = 0;
        const int64_t sp = isqrt64((uint64_t)((int64_t)ac->vx * ac->vx + (int64_t)ac->vz * ac->vz));
        if (sp <= 128) ac->vx = ac->vz = 0;
        else {
            ac->vx = (int32_t)(ac->vx * (sp - 128) / sp);
            ac->vz = (int32_t)(ac->vz * (sp - 128) / sp);
        }
    }
    t->knock_x = t->knock_z = 0;
}

/* Blade lunge distance per Gen 1 tick from ACR_GEN1_BLADE_LUNGE_MS (measured: 516 in all). */
const int16_t acr_gen1_blade_lunge[ACR_GEN1_BLADE_STEPS] = { 125, 125, 125, 50, 44, 24, 23 };
/* With forward held the push (facing x 4,096, 64 a tick) is kept for five
 * ticks instead of bleeding out (PP 0x80014DC0 skipped; ACG1PLUS
 * mapping/blade.md 4b: about 695 in all): lunge_table. */

/* The lunge for this AC's legs (ACG1PLUS mapping/blade.md 4b): the root
 * motion of its swing animation (56) up to frame 7 replaces the measured
 * table's first three ticks (default legs 125 x 3 = 375; light legs 390
 * with a hop, reverse joints 187, four legs / caterpillars 281), spread
 * over the frames as the track has it; the push after it (table 3 on) is
 * the same for every body. Frames before 4 (the light legs' hop) land on
 * the first tick. Without the track: the measured table. */
static int32_t root_fwd(const acr_gen1_root_track *t, unsigned frame) {
    int32_t prev_f = 0, prev_z = 0;
    for (unsigned k = 0; k < t->count; ++k) {
        const acr_gen1_root_key *key = &t->keys[k];
        if (key->frame >= frame) {
            const int32_t span = (int32_t)key->frame - prev_f;
            const int32_t z = span > 0 ? prev_z + (key->z - prev_z) * ((int32_t)frame - prev_f) / span : key->z;
            return -z / 4;                        /* 1/4 units, -z forward */
        }
        prev_f = key->frame; prev_z = key->z;
    }
    return -prev_z / 4;
}
static void lunge_table(const acr_gen1_fighter *f, int fwd, int16_t out[ACR_GEN1_BLADE_STEPS + 1]) {
    static const int16_t k_fwd[ACR_GEN1_BLADE_STEPS + 1] = { 125, 125, 125, 64, 64, 64, 64, 64 };
    for (int k = 0; k <= ACR_GEN1_BLADE_STEPS; ++k)
        out[k] = fwd ? k_fwd[k] : k < ACR_GEN1_BLADE_STEPS ? acr_gen1_blade_lunge[k] : 0;
    const acr_gen1_root_track *t = f->def ? f->def->anim[ACR_GEN1_SHOW_SWING] : NULL;
    if (!t || !t->count || !t->keys) return;
    const int32_t total = root_fwd(t, 7);
    if (total <= 0 || total > 1000) return;       /* not a forward lunge: keep the table */
    int32_t a = root_fwd(t, 4), b5 = root_fwd(t, 5), b6 = root_fwd(t, 6);
    out[0] = (int16_t)a + (int16_t)(b5 - a);      /* frames 0-5: the hop and frame 4 */
    out[1] = (int16_t)(b6 - b5);
    out[2] = (int16_t)(total - b6);
    if (out[0] < 0) out[0] = 0;
}

/* Target offset seen from facing `yaw`: how far ahead and to the side. */
static void offset(uint16_t yaw, int64_t dx, int64_t dz, int64_t *ahead, int64_t *side) {
    int32_t fx, fz;
    fwd_vec(yaw, &fx, &fz);
    *ahead = (dx * fx + dz * fz) / 4096;
    *side = (dx * fz - dz * fx) / 4096;
}

static int tick_ms(int k) { return k * 1000 / 22; }
static int kneel_need_ms(const acr_gen1_fighter *f);

/* The blade lunge over the swing's ms [from, to): the measured per-tick
 * distances spread evenly over each tick, stopping at body contact. */
static void lunge_move(acr_gen1_battle *b, int i, int from, int to) {
    acr_gen1_fighter *f = &b->f[i];
    acr_gen1_ac *me = &f->ac;
    const int fwd = f->used.swing_fwd;           /* forward held keeps the push */
    const int steps = fwd ? ACR_GEN1_BLADE_STEPS + 1 : ACR_GEN1_BLADE_STEPS;
    int16_t table[ACR_GEN1_BLADE_STEPS + 1];
    lunge_table(f, fwd, table);
    const int lunge_end = ACR_GEN1_BLADE_LUNGE_MS + tick_ms(steps);
    if (f->lunge_done || to <= ACR_GEN1_BLADE_LUNGE_MS || from >= lunge_end) return;
    /* Along the facing as it is now: the swing keeps turning toward its
     * target (root motion and the push follow the facing). */
    fwd_vec(me->yaw, &f->lunge_x, &f->lunge_z);
    int64_t d = 0;
    for (int ms = from < ACR_GEN1_BLADE_LUNGE_MS ? ACR_GEN1_BLADE_LUNGE_MS : from; ms < to; ++ms) {
        const int k = (ms - ACR_GEN1_BLADE_LUNGE_MS) * 22 / 1000;
        if (k >= steps) break;
        d += table[k];
    }
    d = d * 64 * 22 / 1000;                                         /* 1/64 units */
    const int n = acr_gen1_battle_fighters(b);
    for (int j = 0; j < n; ++j) {                                   /* bodies: any AC in the way */
        if (j == i) continue;
        const acr_gen1_ac *it = &b->f[j].ac;
        int64_t ahead, side;
        offset(me->yaw, (it->x - me->x) / 64, (it->z - me->z) / 64, &ahead, &side);
        const int64_t rr = ac_radius(f) + ac_radius(&b->f[j]), gap = ahead - rr;
        if ((side < 0 ? -side : side) < rr && ahead > 0 && d / 64 >= gap) {
            d = gap > 0 ? gap * 64 : 0;
            f->lunge_done = 1;
        }
    }
    for (int u = 0; u < b->units; ++u) {                            /* and any unit standing there */
        const acr_gen1_unit *un = &b->unit[u];
        if (!un->active || un->down || un->ghost) continue;
        int64_t ahead, side;
        offset(me->yaw, (un->x - me->x) / 64, (un->z - me->z) / 64, &ahead, &side);
        const int64_t reach = (int64_t)un->half + ac_radius(f), gap = ahead - reach;
        if ((side < 0 ? -side : side) < reach && ahead > 0 && d / 64 >= gap) {
            d = gap > 0 ? gap * 64 : 0;
            f->lunge_done = 1;
        }
    }
    /* The AC's own velocity is dropped for a ground swing (sim, in.swing):
     * this is all of its movement. */
    acr_gen1_ac_shift(me, (int32_t)(f->lunge_x * d / 4096), (int32_t)(f->lunge_z * d / 4096));
}

/* How far the blade must reach to touch target t from `me` (flat): its
 * middle for an AC, its near side for a unit (an AC-sized unit, half 75,
 * reads as an AC). Fills ahead / side; 0 when t is gone. */
static int blade_gap(const acr_gen1_battle *b, const acr_gen1_ac *me, int t, int64_t *ahead, int64_t *side, int64_t *dist) {
    tview v;
    if (!view_of(b, t, &v) || !v.alive) return 0;
    if (is_unit(t) && b->unit[t - ACR_GEN1_MAX_FIGHTERS].ghost) return 0;   /* an aim marker: nothing to cut */
    const int64_t dx = (v.x - me->x) / 64, dz = (v.z - me->z) / 64;
    offset(me->yaw, dx, dz, ahead, side);
    *dist = (int64_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    if (is_unit(t)) {
        const int64_t extra = (int64_t)b->unit[t - ACR_GEN1_MAX_FIGHTERS].half - ACR_GEN1_HIT_RADIUS;
        if (extra > 0) *dist = *dist > extra ? *dist - extra : 0;
    }
    return 1;
}

/* The blade's wave type (its MoA blade id), -1 for a blade the disc
 * doesn't list. */
static int wave_type(const acr_gen1_weapon *w) {
    static const char *const ids[5] = { "LS-2001", "LS-200G", "LS-3303", "LS-99-MOONLIGHT", "LS-1000W" };
    for (int k = 0; k < 5; ++k) if (!strcmp(w->name, ids[k])) return k;
    return -1;
}

/* One blade wave shot along yaw `dir` (see ACR_GEN1_WAVE_TICK). */
/* Where fighter i's waves start (1/64 world units): the blade arm's hand
 * (blade_at, the blade line's point A on the disc), else the AC's middle at
 * the stand-in muzzle height. Until 2026-12-07 this was the selected
 * weapon's muzzle, so with a right-hand gun selected the waves flew off to
 * the right of the AC (owner's play-test). */
static void wave_origin(const acr_gen1_battle *b, int i, int32_t m[3]) {
    const acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_ac *me = &f->ac;
    const int32_t r = f->blade_at_ok ? f->blade_at[0] : 0, u = f->blade_at_ok ? f->blade_at[1] : 120,
                  a = f->blade_at_ok ? f->blade_at[2] : 0;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);
    m[0] = me->x + (int32_t)(((int64_t)r * fz + (int64_t)a * fx) * 64 / 4096);
    m[1] = me->y - u * 64;
    m[2] = me->z + (int32_t)(((int64_t)a * fz - (int64_t)r * fx) * 64 / 4096);
}

static void spawn_wave(acr_gen1_battle *b, int i, int blade, uint16_t dir, uint16_t attack, uint8_t impact,
                       int energy, int32_t speed, int32_t range, uint8_t rec) {
    acr_gen1_shot *s = free_shot(b);
    if (!s) return;
    int32_t m[3], fx, fz;
    wave_origin(b, i, m);
    fwd_vec(dir, &fx, &fz);
    const int32_t sp = per_step(b, speed);
    s->active = 1;
    s->owner = (uint8_t)i;
    s->weapon = (uint8_t)blade;
    s->x = m[0]; s->y = m[1]; s->z = m[2];
    s->vx = (int32_t)((int64_t)fx * sp / 4096);
    s->vz = (int32_t)((int64_t)fz * sp / 4096);
    s->wave = 1;
    s->attack = attack;
    s->wave_impact = impact;
    s->wave_energy = (uint8_t)energy;
    s->wave_speed = speed;
    s->wave_range = range;
    s->wave_rec = rec;
}

static void blade_wave(acr_gen1_battle *b, int i, int blade) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = &f->weapon[blade];
    const int type = wave_type(w);
    if (!f->wave_armed) return;
    if (f->blade_wave) {
        /* Rogue Arena's BLADE BEAM: every slash, ground or air; a blade
         * the disc gives no wave sends one of its own attack. */
        f->wave_armed = 0;
        if (type < 0 || type == 4) { spawn_wave(b, i, blade, f->ac.yaw, w->attack, w->impact, w->energy, 360, 3600, 11); return; }
        goto by_type;
    }
    if (type < 0) return;
    if (type != 4 && (!f->human_plus || !f->boost_held)) return;
    /* Human PLUS waves come from ground slashes only (PP's air slash has no
     * wave call: ACG1PLUS mapping/blade.md 5; user, 2026-11-28). The wave
     * still arms with boost held from before the swing, as in MoA. */
    if (type != 4 && f->air_swing) return;
    f->wave_armed = 0;
by_type:;
    const uint16_t yaw = f->ac.yaw;
    switch (type) {
    case 0: spawn_wave(b, i, blade, yaw, 1024, 16, 0, 360, 3600, 7); break;
    case 1: spawn_wave(b, i, blade, yaw, 1792, 16, 0, 360, 3600, 7); break;
    case 2:
        for (int k = -1; k <= 1; ++k) spawn_wave(b, i, blade, (uint16_t)((yaw + k * 128) & 4095), 1024, 16, 0, 360, 3600, 7);
        break;
    case 3: spawn_wave(b, i, blade, yaw, 5120, 32, 0, 600, 10000, 6); break;
    default: spawn_wave(b, i, blade, yaw, w->attack, w->impact, w->energy, 360, 3600, 11); break;
    }
}

/* One Gen 1 tick of an air slash's flight (ACR_GEN1_AIR_SLASH_* in the
 * header; VS 0x8007F264). Sets the swinging AC's facing and velocity; the
 * sim then moves it with no gravity (in.swing_air). */
static void air_slash_tick(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    acr_gen1_ac *me = &f->ac;
    const acr_gen1_motion *m = &f->def->motion;
    tview v, mine;
    view_of(b, i, &mine);
    if (f->swing_target >= 0 && view_of(b, f->swing_target, &v) && v.alive) {
        int64_t tvx = 0, tvy = 0, tvz = 0;
        if (!is_unit(f->swing_target)) {
            const acr_gen1_ac *t = &b->f[f->swing_target].ac;
            tvx = t->vx; tvy = t->vy; tvz = t->vz;
        }
        const int64_t mx = me->x, my = (int64_t)me->y - mine.up, mz = me->z;
        const int64_t sp = m->air_max ? m->air_max : 64;
        int64_t px = v.x, py = (int64_t)v.y - v.up, pz = v.z;
        for (int k = 0; k < 5; ++k) {                    /* 0x800155DC: 5 passes */
            const int64_t dx = px - mx, dy = py - my, dz = pz - mz;
            const int64_t ticks = (int64_t)isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) / sp;
            px = v.x + tvx * ticks; py = (int64_t)v.y - v.up + tvy * ticks; pz = v.z + tvz * ticks;
        }
        const int64_t dx = px - mx, dz = pz - mz;
        int32_t rate = (int32_t)m->turn_max * ACR_GEN1_AIR_SLASH_TURN_X;
        if (f->modern) rate = (int32_t)(rate * (int32_t)MT(b, steer_pct, STEER_PCT) / 100);
        if (rate < 1) rate = 1;
        acr_gen1_ac_set_yaw(me, (uint16_t)(turn_toward(me->yaw, angle_of(dx / 64, dz / 64), rate) & 4095));
        /* Aim short of the point by both hit radii x 1.25. */
        const int64_t len = isqrt64((uint64_t)(dx * dx + dz * dz));
        const int64_t off = (int64_t)(ac_radius(f) + (is_unit(f->swing_target) ? b->unit[f->swing_target - ACR_GEN1_MAX_FIGHTERS].half
                                                                             : ac_radius(&b->f[f->swing_target]))) * 64 * 5 / 4;
        int64_t gx = dx, gz = dz;
        if (len) { gx = dx - dx * off / len; gz = dz - dz * off / len; }
        const int64_t top = m->air_max;
        me->vx = (int32_t)(gx > top ? top : gx < -top ? -top : gx);
        me->vz = (int32_t)(gz > top ? top : gz < -top ? -top : gz);
        const int64_t gy = py - my;                      /* y is down */
        const int32_t climb = 4 * (int32_t)m->rise_accel;
        if (gy <= 256) me->vy = gy < -climb ? me->vy - climb : (int32_t)gy;
        else { me->vy += ACR_GEN1_AIR_SLASH_FALL; if (me->vy > ACR_GEN1_AIR_SLASH_FALL_MAX) me->vy = ACR_GEN1_AIR_SLASH_FALL_MAX; }
        return;
    }
    if (f->boost_held && !me->drained && me->energy > 0) {
        me->vy -= (int32_t)m->rise_accel;                /* the rise's energy cost: not modelled yet */
        return;
    }
    me->vy += ACR_GEN1_AIR_SLASH_FALL;
    if (me->vy > ACR_GEN1_AIR_SLASH_FALL_MAX) me->vy = ACR_GEN1_AIR_SLASH_FALL_MAX;
    if (me->vy < -(int32_t)m->rise_max) me->vy = -(int32_t)m->rise_max;
}

/* Blade: a press starts a swing (see acr_gen1_battle.h). */
static void blade_step(acr_gen1_battle *b, int i, int blade, int pressed) {
    acr_gen1_fighter *f = &b->f[i];
    const int step_ms = b->step_ms ? b->step_ms : 45;
    if (f->recover_ms) f->recover_ms = (uint16_t)(f->recover_ms > step_ms ? f->recover_ms - step_ms : 0);
    if (blade < 0) { f->swing = 0; return; }
    const acr_gen1_weapon *w = &f->weapon[blade];
    acr_gen1_ac *me = &f->ac;
    const int n = acr_gen1_battle_fighters(b);
    const int32_t cost = f->modern ? (int32_t)(w->charge_drain * MT(b, blade_en_pct, BLADE_EN_PCT) / 100u)
                                   : (int32_t)w->charge_drain;
    if (pressed && !f->swing && !f->recover_ms && !f->stagger && w->attack && !me->drained && (me->energy > cost || f->def->no_overdrain)) {
        me->energy = me->energy > cost ? me->energy - cost : 1;
        f->swing = 1;
        f->wave_armed = 1;
        f->swing_hits = 0;
        f->lunge_done = 0;
        f->lunge_x = f->lunge_z = 0;
        f->air_swing = (uint8_t)(me->state == ACR_GEN1_AIR);   /* +0x46 = 0xC0: state 0x21 */
        /* The press wipes every gun and missile lock, on both discs (PP
         * 0x80077E28, MoA 0x8008332C; ACG1PLUS mapping/blade.md 3). */
        drop_locks(f);
        /* 0x80078230: an AC up to 3,000 ahead within +-45 degrees sideways
         * and +-45 up or down around the view tilt, from the AC's middle
         * (PP 0x80070524; enemies only; the nearest). */
        f->swing_target = -1;
        int64_t best = INT64_MAX;
        tview me_v;
        view_of(b, i, &me_v);
        for (int j = 0; j < ACR_GEN1_UNIT(b->units); ++j) {      /* ACs, then the units */
            if (j >= n && j < ACR_GEN1_MAX_FIGHTERS) continue;
            if (!enemies(b, i, j)) continue;
            int64_t ahead, side, dist;
            if (!blade_gap(b, me, j, &ahead, &side, &dist)) continue;
            tview tv;
            if (ahead > 0 && view_of(b, j, &tv)) {               /* up / down: within 45 of the view tilt */
                const int64_t dy = ((int64_t)tv.y - tv.up - ((int64_t)me->y - me_v.up)) / 64;   /* + = below */
                const int32_t climb = (int32_t)wrap(angle_of(-dy, ahead));
                const int32_t off = climb - view_pitch(f);
                if ((off < 0 ? -off : off) > ACR_GEN1_BLADE_SEEK_ANGLE) continue;
            }
            if (ahead > 0 && dist <= ACR_GEN1_BLADE_SEEK && (side < 0 ? -side : side) <= ahead && dist < best) {
                best = dist;
                f->swing_target = (int8_t)j;
            }
        }
    }
    if (!f->swing) return;
    const int t0 = f->swing - 1, t1 = t0 + step_ms;                 /* this step's ms window */
    /* Turn toward the target at the AC's top turn rate on every tick of the
     * swing, through the hit window and the wind-down (PP 0x80076A54:
     * no tick limit; ACG1PLUS mapping/blade.md 4a). */
    tview sv;
    if (!f->air_swing && f->swing_target >= 0 && view_of(b, f->swing_target, &sv) && sv.alive) {
        const int64_t dx = (sv.x - me->x) / 64, dz = (sv.z - me->z) / 64;
        int32_t rate = (int32_t)((int64_t)f->def->motion.turn_max * rate_n(b) / rate_d(b));
        if (f->modern) rate = (int32_t)(rate * (int32_t)MT(b, steer_pct, STEER_PCT) / 100);
        if (rate < 1) rate = 1;
        acr_gen1_ac_set_yaw(me, (uint16_t)(turn_toward(me->yaw, angle_of(dx, dz), rate) & 4095));
    }
    if (t0 < tick_ms(ACR_GEN1_WAVE_TICK + 5) && t1 >= tick_ms(ACR_GEN1_WAVE_TICK)) blade_wave(b, i, blade);
    const int melee = wave_type(w) != 4;          /* LS-1000W: the wave is the whole attack */
    /* Lunge and the two crossings, in time order within the step. */
    const int reach = w->range ? (int)w->range : ACR_GEN1_BLADE_REACH;
    const int air = f->air_swing;
    const int cross[2] = { air ? tick_ms(ACR_GEN1_AIR_SLASH_HIT_TICK) : ACR_GEN1_BLADE_LUNGE_MS + tick_ms(ACR_GEN1_BLADE_HIT_TICK),
                           air ? tick_ms(ACR_GEN1_AIR_SLASH_HIT_TICK + 1) : ACR_GEN1_BLADE_LUNGE_MS + tick_ms(ACR_GEN1_BLADE_HIT_TICK + 1) };
    /* Air slash: the flight toward the target is the lunge (the battle step
     * sets the velocity) and each hit is the blade's attack x 3. */
    const uint32_t a3 = (uint32_t)w->attack * ACR_GEN1_AIR_SLASH_ATTACK_X;
    const uint16_t attack = air ? (uint16_t)(a3 > 65535u ? 65535u : a3) : w->attack;
    int from = t0;
    for (int c = 0; c <= 2; ++c) {
        const int to = c < 2 ? cross[c] : t1;
        if (to <= t0 || to > t1) { if (c == 2 && !air) lunge_move(b, i, from, t1); continue; }
        if (!air) lunge_move(b, i, from, to);
        from = to;
        if (c == 2 || !melee) continue;
        /* The blade's arc hits every AC in it, teammates too. */
        const int r = air ? ACR_GEN1_AIR_SLASH_REACH : c == 0 ? reach : reach - (ACR_GEN1_BLADE_REACH - ACR_GEN1_BLADE_REACH2);
        for (int j = 0; j < n; ++j) {
            if (j == i || b->f[j].ap <= 0) continue;
            acr_gen1_ac *it = &b->f[j].ac;
            int64_t ahead, side;
            const int64_t dx = (it->x - me->x) / 64, dz = (it->z - me->z) / 64;
            offset(me->yaw, dx, dz, &ahead, &side);
            if (ahead <= 0 || (side < 0 ? -side : side) > ahead) continue;
            if (isqrt64((uint64_t)(dx * dx + dz * dz)) > (uint32_t)r) continue;
            if (air) {   /* the air slash: level with us too */
                const int32_t dy = (it->y - me->y) / 64;
                if ((dy < 0 ? -dy : dy) > ACR_GEN1_AIR_SLASH_HIGH) continue;
            }
            gen2_block(b, j, -dx, (me->y - it->y) / 64, -dz);   /* [Gen 2] from the swinging AC */
            damage_by(b, j, i, attack, w->energy);
            ++f->swing_hits;
            ++b->f[j].blade_hit_seq;
            f->lunge_done = 1;
            int32_t kx = f->lunge_x, kz = f->lunge_z;
            if (!kx && !kz) fwd_vec(me->yaw, &kx, &kz);
            stagger_hit(b, j, w->impact, kx, kz);
            gen2_end_block(b, j);
            acr_gen1_ac_shift(it, kx * ACR_GEN1_BLADE_KNOCK * 64 / 4096, kz * ACR_GEN1_BLADE_KNOCK * 64 / 4096);
        }
        {   /* A breakable area within the blade's reach ahead (map 0's generator). */
            int32_t fx, fz;
            fwd_vec(me->yaw, &fx, &fz);
            const int32_t hp[3] = { (int32_t)(-(me->x / 64 + (int64_t)fx * r / 2 / 4096)), me->y / 64 - 100,
                                    (int32_t)(me->z / 64 + (int64_t)fz * r / 2 / 4096) };
            if (acr_gen1_gimmicks_hit(&b->gim, hp, r / 2, attack)) { ++f->swing_hits; f->lunge_done = 1; }
        }
        for (int u = 0; u < b->units; ++u) {         /* units in the arc: hit, not knocked back */
            const int t = ACR_GEN1_UNIT(u);
            int64_t ahead, side, dist;
            if (!blade_gap(b, me, t, &ahead, &side, &dist)) continue;
            if (ahead <= 0 || (side < 0 ? -side : side) > ahead + b->unit[u].half || dist > r) continue;
            damage_by(b, t, i, attack, w->energy);
            ++f->swing_hits;
            f->lunge_done = 1;
            {   /* an enemy AC is knocked back along the swing (its hit routine 0x800A5ECC) */
                int32_t kx = f->lunge_x, kz = f->lunge_z;
                if (!kx && !kz) fwd_vec(me->yaw, &kx, &kz);
                eac_hurt(b, t, w->impact, kx, 0, kz);
            }
        }
    }
    f->swing = (uint16_t)(t1 + 1);
    /* The swing ends once its animation (56) has played out, frame 12 at
     * the earliest (VS 0x8007EFB8: AC +0x76 >= 12 and the animation done);
     * 26 ticks (1.18 s) on most bodies. Without the track: the measured
     * swing-to-swing time. */
    const acr_gen1_root_track *sw = f->def ? f->def->anim[air ? ACR_GEN1_SHOW_AIR_SWING : ACR_GEN1_SHOW_SWING] : NULL;
    const int swing_len = sw && sw->length >= 12 && sw->length <= 64 ? tick_ms(sw->length) : ACR_GEN1_BLADE_SWING_MS;
    if (t1 >= swing_len) {
        f->swing = 0;
        f->air_swing = 0;
        /* Master of Arena drops every lock when the swing ends and the
         * busy bit clears (VS 0x8007EFDC -> 0x80080084), as well as at the
         * press; Phantasma's air slash does too (its ground swing's end is
         * still open: ACG1PLUS mapping/blade.md 9, test 44). */
        drop_locks(f);
        if (f->modern)         /* standing still after the swing: short on a hit, long on a miss */
            f->recover_ms = (uint16_t)(f->swing_hits ? MT(b, recover_hit_ms, RECOVER_HIT_MS)
                                                     : MT(b, recover_miss_ms, RECOVER_MISS_MS));
    }
}

/* ---- missiles ---- */

/* Along tube n of side sd (VS 0x800815A4, 2026-12-02): from the tube's
 * base, heading along the tube plus a quarter of the lock's direction to
 * the target (lock slot +0x18 / +0x1A, off the sight) plus the spread, at
 * 100 plus the launcher's own motion. The tube is taken at the bind pose
 * and turned with the AC's facing (the back units' own aim tilt is left
 * out). Returns 0 when the import has no tubes (the stand-in below). */
static int launch_from_tube(acr_gen1_battle *b, int i, int wi, int sd, int n, int t) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = &f->weapon[wi];
    if (sd < 0 || sd > 1 || n < 0 || n >= w->tubes[sd]) return 0;
    tview it;
    if (!view_of(b, t, &it)) return 1;
    acr_gen1_shot *s = free_shot(b);
    if (!s) return 1;
    const acr_gen1_ac *me = &f->ac;
    const int16_t *tb = w->tube[sd][n];
    s->target = (int8_t)t;
    f->last_missile = (int16_t)(s - b->shot);
    s->active = 1;
    s->missile = 1;
    s->owner = (uint8_t)i;
    s->weapon = (uint8_t)wi;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);
    /* right = (fz, -fx), ahead = (fx, fz), as muzzle_at */
    s->x = me->x + (int32_t)(((int64_t)tb[0] * fz + (int64_t)tb[2] * fx) * 64 / 4096);
    s->y = me->y - tb[1] * 64;
    s->z = me->z + (int32_t)(((int64_t)tb[2] * fz - (int64_t)tb[0] * fx) * 64 / 4096);
    spawn_clear(b, i, s);
    int32_t ry = 0, rp = 0;
    (void)sight_angles_to(b, i, t, &ry, &rp);
    s->yaw = (uint16_t)((me->yaw + tb[4] + ry / 4) & 4095);
    s->pitch = (int16_t)wrap(tb[3] + rp / 4);
    if (tb[3] >= 1000) {
        /* A straight-up tube (WM-SMSS24 raised) has no way of its own to
         * lean: just short of vertical, toward the target. */
        s->yaw = (uint16_t)((me->yaw + ry) & 4095);
        s->pitch = 1024 - 16;
    } else if (s->pitch > 1024 || s->pitch < -1024) {
        /* over the top: the same direction, turned round */
        s->pitch = (int16_t)(s->pitch > 0 ? 2048 - s->pitch : -2048 - s->pitch);
        s->yaw = (uint16_t)((s->yaw + 2048) & 4095);
    }
    if (w->spread_yaw) s->yaw = (uint16_t)((s->yaw + rnd(b) % (w->spread_yaw + 1) - w->spread_yaw / 2) & 4095);
    if (w->spread_pitch) s->pitch = (int16_t)wrap(s->pitch + rnd(b) % (w->spread_pitch + 1) - w->spread_pitch / 2);
    int32_t ux, uy, uz;
    vec_of(s->yaw, s->pitch, &ux, &uy, &uz);
    s->vx = ux * 100 * 64 / 4096 + me->vx;
    s->vy = uy * 100 * 64 / 4096 + me->vy / 4;              /* the AC's rise or fall, a quarter (0x800816F0) */
    s->vz = uz * 100 * 64 / 4096 + me->vz;
    s->flight = w->flight;
    s->ignition = w->ignition;
    s->split = w->flight.kind == 3 ? 6 : 0;
    return 1;
}

static void launch_missile(acr_gen1_battle *b, int i, int wi, int32_t side, int32_t fan, int t) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = &f->weapon[wi];
    tview it;
    if (!view_of(b, t, &it)) return;
    acr_gen1_shot *s = free_shot(b);
    if (!s) return;
    const acr_gen1_ac *me = &f->ac;
    s->target = (int8_t)t;
    f->last_missile = (int16_t)(s - b->shot);
    s->active = 1;
    s->missile = 1;
    s->owner = (uint8_t)i;
    s->weapon = (uint8_t)wi;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);
    s->x = me->x + side * fz / 4096 * 64;
    s->y = me->y - MUZZLE_UP;
    s->z = me->z - side * fx / 4096 * 64;
    spawn_clear(b, i, s);
    /* The stand-in for imports without launch tubes (launch_from_tube).
     * Start: toward the target plus a random spread, at 100 plus the launcher's own motion.
     * The game (0x800815A4) actually points it along the launcher's own
     * joints (0x80078888); for the vertical launcher (flight kind 4,
     * WM-SMSS24) that is straight up. Until the joints are read, kind 4
     * leaves straight up over the AC's facing and the rest at the target. */
    dir_of((it.x - s->x) / 64, (it.y - it.up - s->y) / 64, (it.z - s->z) / 64, &s->yaw, &s->pitch);
    if (w->flight.kind == 4) { s->yaw = me->yaw; s->pitch = 1024 - 16; }
    /* Kind 3 (WM-X201, XCS-9900, the split missiles): the game's start is
     * the tube's own heading plus a quarter of the turn to the target
     * (0x8008171C: lock offset >> 2), so it climbs away up front and the
     * four it breaks into dive onto the target. Until the tube vertices are
     * read the tube is taken as the facing, tilted 30 degrees up. */
    if (w->flight.kind == 3) {
        s->yaw = (uint16_t)((me->yaw + wrap(s->yaw - me->yaw) / 4) & 4095);
        s->pitch = (int16_t)wrap(0x155 + s->pitch / 4);
    }
    s->yaw = (uint16_t)((s->yaw + fan) & 4095);
    if (w->spread_yaw) s->yaw = (uint16_t)((s->yaw + rnd(b) % (w->spread_yaw + 1) - w->spread_yaw / 2) & 4095);
    if (w->spread_pitch) s->pitch = (int16_t)wrap(s->pitch + rnd(b) % (w->spread_pitch + 1) - w->spread_pitch / 2);
    int32_t ux, uy, uz;
    vec_of(s->yaw, s->pitch, &ux, &uy, &uz);
    s->vx = ux * 100 * 64 / 4096 + me->vx;
    s->vy = uy * 100 * 64 / 4096 + me->vy / 4;              /* the AC's rise or fall, a quarter (0x800816F0) */
    s->vz = uz * 100 * 64 / 4096 + me->vz;
    s->flight = w->flight;
    s->ignition = w->ignition;
    s->split = w->flight.kind == 3 ? 6 : 0;
}

/* Where a missile homes (0x80088F60 -> 0x800155DC): the target's middle,
 * moved on by the target's last step times the steps the missile needs to
 * get there at its top speed, worked out flight.lead times over (each pass
 * from the last guess; 0: straight at it). Without it (until 2026-12-11)
 * missiles chased a moving target's present spot and swung past it. */
static void missile_aim(const acr_gen1_shot *s, const tview *t, const acr_gen1_flight *fl, uint16_t *yaw, int16_t *pitch) {
    const int32_t mx = s->x / 64, my = s->y / 64, mz = s->z / 64;
    const int32_t tx = t->x / 64, ty = (t->y - t->up) / 64, tz = t->z / 64;
    const int32_t vx = t->x / 64 - t->px / 64, vy = t->y / 64 - t->py / 64, vz = t->z / 64 - t->pz / 64;
    int32_t ax = tx, ay = ty, az = tz;
    for (int k = 0; k < fl->lead && fl->top; ++k) {
        const int64_t dx = ax - mx, dy = ay - my, dz = az - mz;
        const int32_t steps = (int32_t)(isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) / fl->top);
        ax = tx + vx * steps; ay = ty + vy * steps; az = tz + vz * steps;
    }
    dir_of(ax - mx, ay - my, az - mz, yaw, pitch);
}

/* Unlit or burnt out (0x8008922C): falls 8 faster a tick, to the top speed. */
static void coast_tick(acr_gen1_shot *s, const acr_gen1_flight *fl) {
    s->vy += 8 * 64;
    if (s->vy > (int32_t)fl->top * 64) s->vy = (int32_t)fl->top * 64;
}

/* One Gen 1 tick of a missile's guidance (VS update 0x8008907C). */
static void missile_tick(acr_gen1_battle *b, int k) {
    acr_gen1_shot *s = &b->shot[k];
    const acr_gen1_flight *fl = &s->flight;
    tview t;
    const int alive = s->target != s->owner && view_of(b, s->target, &t) && t.alive;
    ++s->age;
    if (s->age >= fl->life) { s->active = 0; return; }
    uint16_t tyaw = s->yaw;
    int16_t tpitch = s->pitch;
    if (alive) missile_aim(s, &t, fl, &tyaw, &tpitch);
    if (s->age < s->ignition) {
        if (fl->kind == 4) {
            /* The vertical missile (0x80089168 -> 0x8008951C) before
             * ignition: its heading turns toward the target at the flight's
             * rate (yaw and pitch), but nothing pushes it: the move call gets
             * a thrust of 0 on this path, so it keeps the speed and way it
             * was launched with (straight up), neither falling nor gaining
             * speed. At ignition the heading already points at the target and
             * the first thrusts bend it down onto it. Rules 29 held the pitch
             * up instead (an earlier try had turned the speed with the
             * heading, so it "barely rose"), and the missile then had to
             * turn over at full speed after ignition: from close by it
             * overshot, left its cone and flew on across the arena (owner,
             * 2026-12-11). Rules 44; docs/CHANGELOG.md has the way back. */
            if (alive) {
                s->yaw = (uint16_t)(turn_toward(s->yaw, tyaw, fl->turn) & 4095);
                s->pitch = (int16_t)wrap(turn_toward(s->pitch, tpitch, fl->turn));
            }
            return;
        }
        coast_tick(s, fl);                                   /* unlit */
        return;
    }
    if (s->split && s->age == s->ignition + s->split) {    /* kind 3: four kind-0 missiles */
        const acr_gen1_weapon *w = acr_gen1_battle_shot_weapon(b, s);
        if (!w) { s->split = 0; return; }
        const acr_gen1_shot parent = *s;
        s->active = 0;
        for (int c = 0; c < 4; ++c) {
            acr_gen1_shot *n = free_shot(b);
            if (!n) break;
            *n = parent;
            n->serial = ++b->shot_serial;
            n->active = 1;
            n->split = 0;
            n->age = 0;
            n->ignition = 1;                                 /* 0x800893F0: spawned with a delay of 1 */
            n->flags = 0;
            n->flight = w->split;
            n->yaw = (uint16_t)((parent.yaw + ((c & 1) ? 0x1C0 : -0x1C0)) & 4095);
            /* The game's -0x200 (0x8008939C) is up: its pitch counts down
             * positive (burn-out eases the nose to +0x400), ours up. Taken
             * as down until 2026-12-02, half of every split dove 45 degrees
             * into the floor. */
            n->pitch = (int16_t)wrap(parent.pitch + ((c & 2) ? 0x200 : 0));
        }
        return;
    }
    if (s->age >= fl->fuel) {                                /* burnt out: the nose drops */
        s->pitch = (int16_t)turn_toward(s->pitch, -1024, 16);
        coast_tick(s, fl);
        return;
    }
    if (fl->kind == 5 || fl->kind == 11) s->flags &= (uint8_t)~2u;
    /* 0x80089424-0x8008951C: homing, the cone check sets the bits but the
     * heading still turns toward the target on the tick it gives up; with
     * no target (or given up) the aim is the heading itself, 10 % of ticks
     * nudged by -32..31 in pitch and yaw, then turned at the same rate. */
    if (alive && !(s->flags & 2)) {
        const int32_t dy = wrap(tyaw - s->yaw), dp = wrap(tpitch - s->pitch);
        const int inside = (dy < 0 ? -dy : dy) <= fl->cone && (dp < 0 ? -dp : dp) <= fl->cone;
        if (inside) s->flags |= 1;
        else if (s->flags & 1) s->flags |= 2;                /* left the cone: gives up for good */
    } else {
        tyaw = s->yaw;
        tpitch = s->pitch;
        if (rnd(b) < 3277) {
            tpitch = (int16_t)wrap(tpitch + (int32_t)(rnd(b) & 63) - 32);
            tyaw = (uint16_t)((tyaw + (rnd(b) & 63) - 32) & 4095);
        }
    }
    s->yaw = (uint16_t)(turn_toward(s->yaw, tyaw, fl->turn) & 4095);
    s->pitch = (int16_t)wrap(turn_toward(s->pitch, tpitch, fl->turn));
    int32_t ux, uy, uz;
    vec_of(s->yaw, s->pitch, &ux, &uy, &uz);
    if (is_unit(s->owner) && !s->eac) {
        /* Mission units' seeking missiles (engine rows 0x800986BC): fly
         * along their heading, 8 a tick faster up to the row's top speed.
         * Ours: the row's stepper 0x8008A484 isn't read; no drift. */
        int64_t sp = isqrt64((uint64_t)((int64_t)s->vx * s->vx + (int64_t)s->vy * s->vy + (int64_t)s->vz * s->vz)) +
                     (int64_t)fl->thrust * 64;
        if (sp > (int64_t)fl->top * 64) sp = (int64_t)fl->top * 64;
        s->vx = (int32_t)(ux * sp / 4096); s->vy = (int32_t)(uy * sp / 4096); s->vz = (int32_t)(uz * sp / 4096);
        return;
    }
    int64_t vx = s->vx + (int64_t)ux * fl->thrust * 64 / 4096, vy = s->vy + (int64_t)uy * fl->thrust * 64 / 4096,
            vz = s->vz + (int64_t)uz * fl->thrust * 64 / 4096;
    const int64_t top = (int64_t)fl->top * 64;
    const uint32_t len = isqrt64((uint64_t)(vx * vx + vy * vy + vz * vz));
    if (len > top) { vx = vx * top / len; vy = vy * top / len; vz = vz * top / len; }
    s->vx = (int32_t)vx; s->vy = (int32_t)vy; s->vz = (int32_t)vz;
}

/* Missile lock (VS 0x80080638), one tick: the cursor turns toward the
 * target's middle by lock value x 3 / 16; once it sits on it a counter
 * runs, and passing (256 - FCS value) / 8 adds a lock and sends the cursor
 * back to the centre (hidden until it heads out again). A new lock needs
 * the inner box; a lock holds while its target stays in the outer one.
 *
 * Several targets (owner, 2026-12-01; the VS engine only ever had one):
 * each lock keeps its own target. The cursor heads for the enemy in the
 * box with the fewest locks (the main target first on a tie, then the
 * nearest), so with an FCS that takes several locks they spread over the
 * enemies in view; a lone enemy takes them all, as before. */
static int lock_candidate(const acr_gen1_battle *b, int i, int t, const acr_gen1_weapon *w) {
    if (!enemies(b, i, t)) return 0;
    const int32_t r = sight_range(w);
    if (in_box_of(b, i, t, r, w->inner_w ? w->inner_w : w->box_w, w->inner_h ? w->inner_h : w->box_h)) return 1;
    /* already locked: more locks need only the outer box (as before) */
    return acr_gen1_battle_locks_on(b, i, t) > 0 && in_box_of(b, i, t, r, w->box_w, w->box_h);
}

static void missile_lock_tick(acr_gen1_battle *b, int i, const acr_gen1_weapon *w, uint16_t ammo) {
    acr_gen1_fighter *f = &b->f[i];
    /* Jammed (WR-RS7, AC +0x3A): every missile lock is wiped each tick
     * (VS 0x80080084). A volley already leaving keeps going. */
    if (f->jam_ticks && !f->volley_ticks) { drop_locks(f); return; }
    /* The held locks: each stays while its target is alive in the outer box;
     * SP-JAM breaks the locks on a jammer AC 5% a tick (once per target). */
    {
        int8_t keep_t[ACR_GEN1_MAX_LOCKS];
        uint8_t keep_ok[ACR_GEN1_MAX_LOCKS];
        int nk = 0, n = 0;
        for (int k = 0; k < f->locks && k < ACR_GEN1_MAX_LOCKS; ++k) {
            const int t = f->lock_on[k];
            int ok = -1;
            for (int q = 0; q < nk; ++q) if (keep_t[q] == t) ok = keep_ok[q];
            if (ok < 0) {
                tview tv;
                ok = enemies(b, i, t) && in_box_of(b, i, t, sight_range(w), w->box_w, w->box_h);
                if (ok && view_of(b, t, &tv) && tv.jammer && rnd(b) < 1639) ok = 0;
                keep_t[nk] = (int8_t)t; keep_ok[nk++] = (uint8_t)ok;
            }
            if (ok) f->lock_on[n++] = (int8_t)t;
        }
        f->locks = (uint8_t)n;
    }
    unsigned cap = w->max_locks ? w->max_locks : 1;
    if (cap > ammo) cap = ammo;
    if (cap > ACR_GEN1_MAX_LOCKS) cap = ACR_GEN1_MAX_LOCKS;
    if (f->locks >= cap) {   /* every lock taken: no cursor */
        f->seek1 = 0;
        f->lock_count = 0;
        f->cursor_yaw = f->cursor_pitch = 0;
        f->tone_tick = 0;
        return;
    }
    /* Where the cursor goes: the one it's on if still lockable, else a pick. */
    int s = f->seek1 - 1;
    if (s < 0 || !lock_candidate(b, i, s, w)) {
        const int main_t = acr_gen1_battle_target_any(b, i);
        int ids[ACR_GEN1_MAX_FIGHTERS + ACR_GEN1_MAX_UNITS], na = 0;
        if (main_t >= 0) ids[na++] = main_t;
        for (int j = 0; j < acr_gen1_battle_fighters(b); ++j) if (j != main_t) ids[na++] = j;
        for (int u = 0; u < b->units; ++u)
            if (b->unit[u].active && !b->unit[u].ghost && ACR_GEN1_UNIT(u) != main_t) ids[na++] = ACR_GEN1_UNIT(u);
        int best = -1, best_l = 0;
        int64_t best_d = 0;
        for (int c = 0; c < na; ++c) {
            const int t = ids[c];
            if (!lock_candidate(b, i, t, w)) continue;
            const int l = acr_gen1_battle_locks_on(b, i, t);
            const int64_t d = dist2(b, &f->ac, t);
            if (best < 0 || l < best_l || (l == best_l && t != main_t && best != main_t && d < best_d)) {
                best = t; best_l = l; best_d = d;
            }
        }
        if (best != s) f->lock_count = 0;
        s = best;
    }
    if (s < 0) {   /* nothing to lock: the cursor waits in the centre, hidden */
        f->seek1 = 0;
        f->lock_count = 0;
        f->cursor_yaw = f->cursor_pitch = 0;
        f->tone_tick = 0;
        return;
    }
    f->seek1 = (int8_t)(s + 1);
    if (!(f->tone_tick++ & 3)) ++f->tones;                 /* the locking beep, every 4th tick */
    int32_t ry, rp;
    (void)sight_angles_to(b, i, s, &ry, &rp);              /* the target's middle, off the view */
    if (w->gen2_sight) {
        /* [Gen 2] AC2's cursor (SLUS_200.14 0x158638): FCS sight x 0.2 / 256
         * radians a frame, and lock frames count while it is within 0.1
         * radian of the target on both axes, not only exactly on it. */
        const int32_t sp = w->gen2_cursor ? w->gen2_cursor : 1;
        f->cursor_yaw = (int16_t)turn_toward(f->cursor_yaw, ry, sp);
        f->cursor_pitch = (int16_t)turn_toward(f->cursor_pitch, rp, sp);
        const int32_t dy = f->cursor_yaw - ry, dp = f->cursor_pitch - rp;
        if (dy > ACR_GEN2_CURSOR_WINDOW || dy < -ACR_GEN2_CURSOR_WINDOW || dp > ACR_GEN2_CURSOR_WINDOW || dp < -ACR_GEN2_CURSOR_WINDOW) return;
    } else {
        const int32_t sp = w->lock_value * 3 / 16 > 0 ? w->lock_value * 3 / 16 : 1;
        f->cursor_yaw = (int16_t)turn_toward(f->cursor_yaw, ry, sp);
        f->cursor_pitch = (int16_t)turn_toward(f->cursor_pitch, rp, sp);
        if (f->cursor_yaw != ry || f->cursor_pitch != rp) return;
    }
    unsigned need = w->lock_ticks;
    if (f->modern && !w->gen2_sight) { need = need * MT(b, missile_pct, MISSILE_PCT) / 100u; if (need > 254) need = 254; }
    if (++f->lock_count > need) {
        f->lock_on[f->locks++] = (int8_t)s;
        f->lock_count = 0;
        f->cursor_yaw = f->cursor_pitch = 0;
        f->seek1 = 0;                                       /* back to the centre, hidden */
    }
}

/* [Gen 2] Relation missiles (SLUS_200.14 0x142958, called from the missile
 * launch through unit +0xD54): one more missile from each pod at the
 * launch's target, a round each, then the extension reloads (the AC2 body,
 * acr_gen2_ext_fired). They fly as the launch's own missile and hit with
 * the extension's attack. The pods sit on the shoulders. */
static void gen2_relation(acr_gen1_battle *b, int i, int wi, int t) {
    acr_gen1_fighter *f = &b->f[i];
    if (!f->gen2 || f->gen2_ext_kind != ACR_GEN2_EXT_KIND_RELATION || !f->gen2_ext_armed) return;
    const int n = f->gen2_ext_points ? f->gen2_ext_points : 1;
    for (int k = 0; k < n && f->gen2_ext_ammo; ++k) {
        const int32_t side = (k & 1) ? -90 : 90, fan = (k >> 1) * 0x100 * ((k & 1) ? -1 : 1);
        f->last_missile = -1;
        launch_missile(b, i, wi, side, fan, t);
        if (f->last_missile < 0) break;
        acr_gen1_shot *s = &b->shot[f->last_missile];
        s->gen2_rel = 1;
        s->attack = f->gen2_ext_attack;
        --f->gen2_ext_ammo;
    }
    f->gen2_ext_armed = 0;
    f->gen2_ext_fired = 1;
}

/* [Gen 2] An AC2 interceptor extension, this step's AC2 frames (see the
 * fighter's gen2_ext_*). The game keeps a list of the missiles coming at
 * the AC (unit +0x3800); here every enemy missile in the air is looked at,
 * in shot order. */
static void gen2_ext_tick(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    if (!f->gen2 || f->gen2_ext_kind != ACR_GEN2_EXT_KIND_GUARD || !f->gen2_ext_armed || f->ap <= 0 || b->over) { f->gen2_ext_acc = 0; return; }
    const int64_t m = (int64_t)ACR_GEN2_SIM_PER_M;
    const int32_t mid_up = (int32_t)(ACR_GEN2_AC_MID_M * ACR_GEN2_SIM_PER_M);
    f->gen2_ext_acc += ACR_GEN2_FRAMES_X1000;
    for (; f->gen2_ext_acc >= 1000; f->gen2_ext_acc -= 1000) {
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            acr_gen1_shot *s = &b->shot[k];
            if (!s->active || !s->missile || s->owner == i ||
                acr_gen1_battle_team(b, s->owner) == acr_gen1_battle_team(b, i)) continue;
            const int64_t dx = s->x - f->ac.x, dy = s->y - (f->ac.y - mid_up), dz = s->z - f->ac.z;
            /* the game compares the squared distance in metres with w14 (0x1397A4) */
            if (dx > 64 * m || dx < -64 * m || dy > 64 * m || dy < -64 * m || dz > 64 * m || dz < -64 * m) continue;
            if (dx * dx + dy * dy + dz * dz > (int64_t)f->gen2_ext_range * m * m) continue;
            uint16_t yaw;
            int16_t pitch;
            dir_of(dx / 64, dy / 64, dz / 64, &yaw, &pitch);
            const int32_t ry = wrap((int32_t)yaw - f->ac.yaw);
            if ((ry < 0 ? -ry : ry) > f->gen2_ext_angle) continue;
            if (!((int32_t)(rnd(b) % 100) < f->gen2_ext_chance) && !(f->gen2_ext_turn & 1)) continue;
            ++f->gen2_ext_turn;
            /* 0x142AC8 -> 0x147FD0: a round, and an energy shot pays first */
            if (!f->gen2_ext_ammo) continue;
            if (f->gen2_ext_shot_energy) {
                if (!f->gen2_energy_on || f->gen2_charging ||
                    f->gen2_energy - f->gen2_en_spent < (int32_t)f->gen2_ext_shot_energy) continue;
                f->gen2_en_spent += f->gen2_ext_shot_energy;
            }
            --f->gen2_ext_ammo;
            f->gen2_ext_side ^= 1;
            /* the shot leaves the pod on that side's shoulder */
            int32_t fx, fz;
            fwd_vec(f->ac.yaw, &fx, &fz);
            const int32_t sd = (f->gen2_ext_side ? 1 : -1) * (int32_t)(ACR_GEN2_POD_SIDE_M * ACR_GEN2_SIM_PER_M);
            f->intercept_from[0] = f->ac.x + (int32_t)((int64_t)sd * fz / 4096);
            f->intercept_from[1] = f->ac.y - (int32_t)(ACR_GEN2_POD_UP_M * ACR_GEN2_SIM_PER_M);
            f->intercept_from[2] = f->ac.z - (int32_t)((int64_t)sd * fx / 4096);
            ++f->intercept_seq;
            f->intercept_shot = (int16_t)k;
            if ((int32_t)(rnd(b) % 100) < f->gen2_ext_miss) {   /* 0x1399E8: off by a few degrees */
                f->intercept_fired = 2;
                const int32_t oy = (int32_t)(rnd(b) % 10) - 5, op = (int32_t)(rnd(b) % 10) - 5;
                int32_t ux, uy, uz;
                uint16_t ty;
                int16_t tp;
                dir_of((s->x - f->intercept_from[0]) / 64, (s->y - f->intercept_from[1]) / 64,
                       (s->z - f->intercept_from[2]) / 64, &ty, &tp);
                vec_of((uint16_t)((ty + oy * 4096 / 360) & 4095), (int16_t)wrap(tp + op * 4096 / 360), &ux, &uy, &uz);
                const int64_t reach = 2 * m * 16 / 4096;   /* 32 m: as far as the pods look, and some */
                f->intercept_to[0] = f->intercept_from[0] + (int32_t)(ux * reach);
                f->intercept_to[1] = f->intercept_from[1] + (int32_t)(uy * reach);
                f->intercept_to[2] = f->intercept_from[2] + (int32_t)(uz * reach);
                continue;
            }
            f->intercept_fired = 1;
            f->intercept_to[0] = s->x; f->intercept_to[1] = s->y; f->intercept_to[2] = s->z;
            s->active = 0;
            ++f->gen2_ext_downed;
            break;   /* a hit ends this frame's looks (0x139978) */
        }
    }
}

/* Missile firing (VS 0x80081888), one tick: with a lock and fire held (or
 * SP-M/AUTO with every lock taken) a volley run starts: locks x 4 ticks,
 * a volley from both sides every fourth, one lock each. */
static void missile_fire_tick(acr_gen1_battle *b, int i, int wi, int fire) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = &f->weapon[wi];
    if (f->volley_ticks) {
        if (--f->volley_ticks % 4 == 0) {
            /* Side A, then side B (VS 0x80081A40 / 0x80081A68: one launch
             * call per side, each with that side's joints). A one-slot unit
             * fires from its own shoulder; a two-slot unit's A is the left.
             * The game points each missile along its own launcher tube
             * (vertex pairs of the launcher model, 0x80078888); until those
             * are read, several from one side leave fanned out across the
             * facing, 0x100 apart, from tubes 20 apart. */
            const int32_t a_sign = w->back_side == 1 ? 1 : -1;
            /* This volley's lock: its own target (2026-12-01), or the main
             * target if that one is gone. */
            int vt = f->locks ? f->lock_on[f->locks - 1] : -1;
            {
                tview vv;
                if (vt < 0 || !view_of(b, vt, &vv) || !vv.alive) vt = acr_gen1_battle_target_any(b, i);
            }
            /* free_missiles (a Rogue Arena boon): the last of side A cost no round */
            const int paid_a = w->volley_a > w->free_missiles ? w->volley_a - w->free_missiles : 0;
            int fired_any = 0;
            for (int s = 0; s < w->volley_a + w->volley_b && (f->ammo[wi] || (fired_any && s < w->volley_a && s >= paid_a)); ++s) {
                const int on_b = s >= w->volley_a;
                const int n = on_b ? s - w->volley_a : s, cnt = on_b ? w->volley_b : w->volley_a;
                const int32_t sign = on_b ? -a_sign : a_sign;
                const int32_t off2 = 2 * n - (cnt - 1);              /* tube offset x 2 from the middle */
                if (!launch_from_tube(b, i, wi, on_b, n, vt))
                    launch_missile(b, i, wi, sign * 60 + off2 * 10, off2 * 0x80 * sign, vt);
                fired_any = 1;
                if (on_b || s < paid_a) --f->ammo[wi];
            }
            if (fired_any) gen2_relation(b, i, wi, vt);   /* [Gen 2] an AC2 relation missile extension */
            eac_shot_at(b, i, vt, 2);                  /* message 2 after a launch (0x80083338) */
            if (f->locks) --f->locks;
            if (!f->volley_ticks) { f->cooldown = refire_wait(f, w, w->interval + 1u, 0); f->locks = 0; }   /* + 1: as guns (VS 0x800818F0) */
        }
        return;
    }
    missile_lock_tick(b, i, w, f->ammo[wi]);
    unsigned cap = w->max_locks ? w->max_locks : 1;
    if (cap > f->ammo[wi]) cap = f->ammo[wi];
    if (!f->cooldown && f->locks && (fire || (w->auto_launch && f->locks >= cap)))
        f->volley_ticks = (uint8_t)(f->locks * 4);
}

/* Missile interceptor (VS 0x800829E4), one tick for fighter i. The shot
 * leaves from the core: 0x80078888(layout bytes 0 / 1 = joint 1, record
 * 21 / 15 / 23: the core's piece) -> 0x8005A8D4 reads point 1 of the core's
 * point list off the drawn AC. Here measured on the standing model at the
 * match start (intercept_at); without it the old stand-in (launch height
 * over the AC). The cone (0x80082B70): sideways from the facing (AC object
 * +0x12), up / down from the view tilt (player block +0x218), where the
 * core looks. The look skips missiles of its own side. */
static void intercept_tick(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_stats *st = &f->def->stats;
    f->intercept_fired = 0;
    if ((int)(rnd(b) & 127) >= st->intercept_chance && !(f->intercept_burst & 1)) return;
    int64_t ox = f->ac.x / 64, oy = (f->ac.y - MUZZLE_UP) / 64, oz = f->ac.z / 64;
    if (f->intercept_at_ok) {
        int32_t fx, fz;
        fwd_vec(f->ac.yaw, &fx, &fz);
        const int16_t *p = f->intercept_at;   /* right = (fz, -fx), ahead = (fx, fz), as launch_from_tube */
        ox = f->ac.x / 64 + ((int64_t)p[0] * fz + (int64_t)p[2] * fx) / 4096;
        oy = f->ac.y / 64 - p[1];
        oz = f->ac.z / 64 + ((int64_t)p[2] * fz - (int64_t)p[0] * fx) / 4096;
    }
    const int32_t cone = st->intercept_angle * 4;
    int best = -1;
    int64_t best_d = INT32_MAX;
    uint16_t best_yaw = 0;
    int16_t best_pitch = 0;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active || !s->missile || s->owner == i ||
            acr_gen1_battle_team(b, s->owner) == acr_gen1_battle_team(b, i)) continue;
        const int64_t dx = s->x / 64 - ox, dy = s->y / 64 - oy, dz = s->z / 64 - oz;
        if (dx > ACR_GEN1_INTERCEPT_RANGE || dx < -ACR_GEN1_INTERCEPT_RANGE || dy > ACR_GEN1_INTERCEPT_RANGE ||
            dy < -ACR_GEN1_INTERCEPT_RANGE || dz > ACR_GEN1_INTERCEPT_RANGE || dz < -ACR_GEN1_INTERCEPT_RANGE) continue;
        const int64_t d = dx * dx + dz * dz;                  /* level distance squared */
        if (d > (int64_t)ACR_GEN1_INTERCEPT_RANGE * ACR_GEN1_INTERCEPT_RANGE || d >= best_d) continue;
        uint16_t yaw;
        int16_t pitch;
        dir_of((int32_t)dx, (int32_t)dy, (int32_t)dz, &yaw, &pitch);
        const int32_t ry = wrap(yaw - f->ac.yaw);
        const int32_t rp = wrap(pitch - f->ac.pitch);
        if ((ry < 0 ? -ry : ry) > cone || (rp < 0 ? -rp : rp) > cone) continue;
        best = k;
        best_d = d;
        best_yaw = yaw;
        best_pitch = pitch;
    }
    if (best >= 0) {
        ++f->intercept_seq;
        if (!f->intercept_burst) f->intercept_burst = ACR_GEN1_INTERCEPT_BURST;
        f->intercept_shot = (int16_t)best;
        acr_gen1_shot *s = &b->shot[best];
        f->intercept_from[0] = (int32_t)(ox * 64); f->intercept_from[1] = (int32_t)(oy * 64); f->intercept_from[2] = (int32_t)(oz * 64);
        if (rnd(b) < 1024) {                                  /* 1 in 32: down */
            f->intercept_fired = 1;
            f->intercept_to[0] = s->x; f->intercept_to[1] = s->y; f->intercept_to[2] = s->z;
            s->active = 0;
        } else {                                              /* a miss, off by up to 16 each way */
            f->intercept_fired = 2;
            const int16_t p = (int16_t)wrap(best_pitch + 16 - (int32_t)(rnd(b) & 31));
            const uint16_t y = (uint16_t)((best_yaw - 16 + (rnd(b) & 31)) & 4095);
            int32_t ux, uy, uz;
            vec_of(y, p, &ux, &uy, &uz);
            /* the game's v x 625 >> 9 (a 4096-long vector: 5,000) */
            f->intercept_to[0] = (int32_t)((ox + ux * 625 / 512) * 64);
            f->intercept_to[1] = (int32_t)((oy + uy * 625 / 512) * 64);
            f->intercept_to[2] = (int32_t)((oz + uz * 625 / 512) * 64);
        }
    }
    --f->intercept_burst;
}

/* ---- per fighter ---- */

/* The chase camera's swing, one tick (VS 0x8008774C; see the header). */
static void camera_tick(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    const int ti = acr_gen1_battle_target_any(b, i);
    tview tv;
    view_of(b, ti, &tv);
    const tview *it = &tv;
    f->cam_pitch_prev = f->cam_pitch;
    f->cam_yaw_prev = f->cam_yaw;
    int32_t to_pitch = 0, to_yaw = 0, step = 20;
    if (ti >= 0 && tv.alive && f->ap > 0 && f->weapons && f->current < f->weapons) {
        const acr_gen1_weapon *w = &f->weapon[f->current];
        const acr_gen1_ac *me = &f->ac;
        /* 2026-12-03 (owner): the camera is the pilot's. The disc also swung
         * it 3/4 of the way to the target at 64 a tick while the pilot's last
         * missile was flying, wherever the target was (VS 0x8008774C); that is
         * taken out: it only eases toward a target inside the lock box. */
        const int seen = w->kind != ACR_GEN1_BLADE && w->box_w && acr_gen1_in_lock_box(b, i, w);
        if (seen) {
            uint16_t yaw;
            int16_t pitch;
            dir_of((it->x - me->x) / 64, (it->y - me->y) / 64, (it->z - me->z) / 64, &yaw, &pitch);
            const int32_t ry = wrap((int32_t)yaw - me->yaw), rp = wrap((int32_t)pitch - me->pitch);
            /* 2026-11-30 (owner): the up/down swing follows a held lock only;
             * lock broken (target gone above or below the box), the camera
             * eases back to level instead of still following it. */
            to_pitch = f->locked ? rp >> 1 : 0;
            to_yaw = ry >> 1;
        }
    }
    if (f->modern && f->look_init) {
        /* The free camera: its own heading; with hard lock also the target's height. */
        to_yaw = wrap((int32_t)f->look_yaw - f->ac.yaw);
        to_pitch = 0;
        if (f->hard_lock && tv.alive) {
            uint16_t yaw;
            int16_t pitch;
            dir_of((tv.x - f->ac.x) / 64, (tv.y - f->ac.y) / 64, (tv.z - f->ac.z) / 64, &yaw, &pitch);
            to_pitch = wrap((int32_t)pitch - f->ac.pitch);
        }
        f->cam_yaw = (int16_t)to_yaw;
        /* Hard lock pins the target to the middle of the screen. */
        f->cam_pitch = (int16_t)(f->hard_lock && tv.alive ? to_pitch : turn_toward(f->cam_pitch, to_pitch, 64));
        return;
    }
    /* L2 + R2 (back to level) levels the camera too, not just the tilt: the
     * vertical swing is dropped until a new lock is taken (2026-11-30). */
    if (f->used.look == 2) f->cam_level = 1;
    if (f->locked && !f->cam_was_locked) f->cam_level = 0;
    f->cam_was_locked = f->locked;
    if (f->cam_level) f->cam_pitch = (int16_t)turn_toward(f->cam_pitch, 0, 64);
    else f->cam_pitch = (int16_t)turn_toward(f->cam_pitch, to_pitch, step);
    f->cam_yaw = (int16_t)turn_toward(f->cam_yaw, to_yaw, step);
}

/* Modern controls: the FCS sight follows where the facing was a moment
 * ago, no faster than the AC turns (ACR_GEN1_MODERN_SIGHT_LAG), one tick. */
static void sight_tick(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_ac *me = &f->ac;
    if (!f->modern) return;
    for (int k = 3; k > 0; --k) { f->hist_yaw[k] = f->hist_yaw[k - 1]; f->hist_pitch[k] = f->hist_pitch[k - 1]; }
    f->hist_yaw[0] = me->yaw;
    f->hist_pitch[0] = me->pitch;
    if (!f->hist_n) { f->sight_yaw = me->yaw; f->sight_pitch = me->pitch; }
    if (f->hist_n < 4) ++f->hist_n;
    unsigned lag = MT(b, sight_lag, SIGHT_LAG);
    if (lag > 3) lag = 3;
    if (lag > (unsigned)f->hist_n - 1) lag = (unsigned)f->hist_n - 1;
    int32_t rate = f->def ? f->def->motion.turn_max : 32;
    if (rate < 1) rate = 1;
    f->sight_yaw = (uint16_t)(turn_toward(f->sight_yaw, f->hist_yaw[lag], rate) & 4095);
    f->sight_pitch = (int16_t)turn_toward(f->sight_pitch, f->hist_pitch[lag], ACR_GEN1_PITCH_RATE);
}

static void fighter_tick(acr_gen1_battle *b, int i, int fire) {
    acr_gen1_fighter *f = &b->f[i];
    sight_tick(b, i);
    camera_tick(b, i);
    if (f->hit_flash) --f->hit_flash;
    if (f->jam_ticks) --f->jam_ticks;                   /* WR-RS7's jam runs out (0x8007D028) */
    if (f->bloom) {                                     /* modern: the bloom settles */
        const unsigned d = MT(b, bloom_decay, BLOOM_DECAY);
        f->bloom = (uint16_t)(f->bloom > d ? f->bloom - d : 0);
    }
    if (f->def) intercept_tick(b, i);
    gen2_ext_tick(b, i);                                /* [Gen 2] an AC2 interceptor extension */
    if (f->ap <= 0 || !f->weapons) return;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    /* Post-shot hold and refire wait. The VS gun and cannon routines
     * (0x80081020, 0x800823EC) only count the wait down while no firing
     * animation is playing (AC +0x6D = 255), so the wait pauses during the
     * hold for every gun, not just cannons. */
    if (f->hold_left) --f->hold_left;
    else if (f->cooldown) --f->cooldown;
    if (w->kind == ACR_GEN1_MISSILE) missile_fire_tick(b, i, f->current, fire && !f->stagger && acr_gen1_stance_ok(f));
}

/* Gun lock, one tick (VS 0x800800E4; see ACR_GEN1_LEAD_MAX in the header). */
/* Energy per shot (2026-12-01): one shot's cost, if the bar allows it -
 * not locked (forced charging) and strictly above the cost (the blade's
 * rule; no_overdrain opponents go down to 1). Paired weapons (WG-XW11's two
 * sides, multi-shot triggers) pay shot by shot, so with energy for only one
 * the second doesn't come out (owner, 2026-12-01). */
/* [Gen 2] Can an AC2 body pay this shot from its AC2 bar (0x13EC60)? */
static int gen2_can_pay(const acr_gen1_fighter *f, const acr_gen1_weapon *w) {
    return !f->gen2_charging && f->gen2_energy >= (int32_t)w->energy_per_shot;
}

static int pay_shot(acr_gen1_fighter *f, const acr_gen1_weapon *w) {
    const int32_t cost = (int32_t)w->energy_per_shot;
    if (f->gen2_energy_on) {                            /* [Gen 2] from the AC2 bar */
        if (!gen2_can_pay(f, w)) return 0;
        f->gen2_energy -= cost;
        f->gen2_en_spent += cost;
        return 1;
    }
    if (f->ac.drained || (f->ac.energy <= cost && !f->def->no_overdrain)) return 0;
    f->ac.energy = f->ac.energy > cost ? f->ac.energy - cost : 1;
    return 1;
}

static void gun_lock_tick(acr_gen1_battle *b, int i, const acr_gen1_weapon *w) {
    acr_gen1_fighter *f = &b->f[i];
    f->locked = 0;
    if (f->jam_ticks) { f->lock_wait = f->lock_lead = 0; return; }   /* jammed: no gun lock (VS 0x8008012C) */
    if (!w->lock_ms || w->straight ||
        !in_box(b, i, sight_range(w), w->inner_w ? w->inner_w : w->box_w, w->inner_h ? w->inner_h : w->box_h)) {
        f->lock_wait = f->lock_lead = 0;
        return;
    }
    tview tv;                                               /* in the box: a target */
    view_of(b, acr_gen1_battle_target_any(b, i), &tv);
    const tview *t = &tv;
    int32_t m[3];
    muzzle_at(b, i, m);
    /* The target's middle and its movement over the last tick. */
    const int64_t px = t->x / 64, py = (t->y - t->up) / 64, pz = t->z / 64;
    const int64_t vx = (t->x - t->px) / 64, vy = (t->y - t->py) / 64, vz = (t->z - t->pz) / 64;
    const int64_t mx = m[0] / 64, my = m[1] / 64, mz = m[2] / 64;
    const uint32_t speed = isqrt64((uint64_t)(vx * vx + vy * vy + vz * vz));
    const uint32_t dist = isqrt64((uint64_t)((px - mx) * (px - mx) + (py - my) * (py - my) + (pz - mz) * (pz - mz)));
    if (w->gen2_sight) {
        /* [Gen 2] AC2's gun lock (SLUS_200.14 0x157FB8): locked at once in
         * the inner box; the frames there (counted to 0x4000) refine the
         * lead once every FCS sight frames, at most gen2_lead_max times
         * (each: where the target will be when a shot gets there). */
        if (f->lock_lead < 0x4000) ++f->lock_lead;
        const uint32_t frames = (uint32_t)f->lock_lead * ACR_GEN2_FRAMES_X1000 / 1000u;
        uint32_t n = frames / w->gen2_sight;
        if (n > w->gen2_lead_max) n = w->gen2_lead_max;
        const int64_t shot = w->speed > 0 ? w->speed : 700;
        int64_t ax = px, ay = py, az = pz;
        while (n-- > 0) {
            const int64_t d = isqrt64((uint64_t)((ax - mx) * (ax - mx) + (ay - my) * (ay - my) + (az - mz) * (az - mz)));
            const int64_t k = d / shot;
            ax = px + vx * k; ay = py + vy * k; az = pz + vz * k;
        }
        dir_of(ax - mx, ay - my, az - mz, &f->lead_yaw, &f->lead_pitch);
        f->locked = 1;
        return;
    }
    const int32_t need = (int32_t)(((int64_t)(speed * w->lock_value >> 8) * dist) >> 15);
    if ((int16_t)(need - f->lock_wait) > 0) {       /* still waiting */
        ++f->lock_wait;
        f->lock_lead = 0;
        return;
    }
    /* Aim ahead: where the target will be when a shot gets there (0x800155DC). */
    int n = f->lock_lead >> 2;
    if (n > ACR_GEN1_LEAD_MAX) n = ACR_GEN1_LEAD_MAX;
    const int64_t shot = w->speed > 0 ? w->speed : 700;
    int64_t ax = px, ay = py, az = pz;
    for (;;) {
        const int64_t d = isqrt64((uint64_t)((ax - mx) * (ax - mx) + (ay - my) * (ay - my) + (az - mz) * (az - mz)));
        if (--n < 0) break;
        const int64_t k = d / shot;
        ax = px + vx * k; ay = py + vy * k; az = pz + vz * k;
    }
    if (f->modern) {          /* the weaker FCS leads only part of the way */
        const int64_t pct = MT(b, lead_pct, LEAD_PCT);
        ax = px + (ax - px) * pct / 100; ay = py + (ay - py) * pct / 100; az = pz + (az - pz) * pct / 100;
    }
    dir_of(ax - mx, ay - my, az - mz, &f->lead_yaw, &f->lead_pitch);
    f->lock_wait = (uint16_t)(need + 0x20);
    if (f->lock_lead < 0x4000) ++f->lock_lead;
    f->locked = f->lock_lead >= need;
}

static int gimmicks_use(acr_gen1_battle *b, int i);

/* A dispenser's volley (2026-12-03; see acr_gen1_weapon.dispenser). */
static void dispenser_fire(acr_gen1_battle *b, int i) {
    acr_gen1_fighter *f = &b->f[i];
    const acr_gen1_weapon *w = &f->weapon[f->current];
    const int32_t m = w->dispenser_spread, h = m >> 1;
    for (int k = 0; k < w->dispenser; ++k) {
        const uint16_t yaw = (uint16_t)((f->ac.yaw + (int32_t)(rnd(b) & (uint32_t)m) - h) & 4095);
        int32_t dx, dy, dz;
        vec_of(yaw, 0, &dx, &dy, &dz);
        acr_gen1_shot *s = spawn_shot(b, i, f->current, 0, dx, dy, dz);
        if (!s) break;
        s->bomb = 1;
        s->bomb_vy = (int16_t)(f->ac.vy / 4 / 64);
        s->vx += (int32_t)((int64_t)(f->ac.vx / 4) * rate_n(b) / rate_d(b));
        s->vz += (int32_t)((int64_t)(f->ac.vz / 4) * rate_n(b) / rate_d(b));
        s->vy = per_step(b, s->bomb_vy);
    }
}

/* Paired weapons (weapon arms, two-slot back units): the measured muzzle is
 * one side's barrel, so the shots of a trigger alternate left and right,
 * mirrored across the AC's middle (2026-12-03; they all left one point in
 * a sideways row: AW-MG25/2's four in a line, WX-ED2's two from the left).
 * Four shots: two a side, 8 units either side of the barrel (by estimate,
 * the barrels themselves aren't measured). 0: not paired or no muzzle. */
static int32_t paired_muzzle(const acr_gen1_fighter *f, const acr_gen1_weapon *w) {
    if (!(w->mount == ACR_GEN1_MOUNT_ARMS || (w->mount == ACR_GEN1_MOUNT_BACK && w->back_side == 2))) return 0;
    const int16_t *mz = f->muzzle_set ? f->muzzle : w->muzzle_ok ? w->muzzle : NULL;
    return mz ? mz[0] : 0;
}

/* Where shot (s, p) of a trigger leaves (s: which of the trigger's n shots,
 * p: which pellet): the weapon's own barrel, and for an import without
 * barrels the side offset from the one muzzle. Which barrel, as the game
 * picks it (gun fire 0x800810AC, fp the shots of this trigger still to
 * come): side B while fp is odd (an alternating weapon: while its burst
 * counter is), the weapon's second point pair while fp & 2; WG-XW11's
 * second shot (0x800812E8) the same side's second pair. The fire loop and
 * the computer pilots' look ahead (acr_gen1_battle_shot_blocked) both ask
 * here, so the look ahead starts where the shots do. */
static int shot_exit(const acr_gen1_weapon *w, int burst_left, int n, int s, int p, int two_sides, int32_t pair_r,
                     int32_t *side) {
    const int fp = n - 1 - s;
    const int side_b = w->alternate ? burst_left & 1 : fp & 1;
    const int barrel = side_b * 2 + (two_sides ? p : !w->alternate && (fp & 2) ? 1 : 0);
    /* Without the weapon's own barrels (an older import): the old
     * side offsets from the one muzzle. */
    *side = two_sides ? (p ? 20 : -20) : n == 1 ? 0 : (s * 2 - (n - 1)) * 20;
    if (pair_r) {                    /* the mirrored barrel, less where the muzzle already is */
        const int32_t ar = pair_r < 0 ? -pair_r : pair_r;
        const int32_t at = (side_b ? ar : -ar) + (n > 2 ? (s & 2 ? 8 : -8) : 0);
        *side = at - pair_r;
    }
    return barrel;
}

/* ---- for the computer pilots: would a shot fired now meet the stage? ----
 *
 * The hard brain's first wall test (rules 32) was one line, chest to chest.
 * Shots don't fly that line: they leave from the weapon's own barrel (lower
 * than the chest, off to one side, mirrored for paired weapons), a locked
 * gun aims at the lead point (where the target will be, which can be behind
 * the corner it is running for), and missiles leave from the launcher's
 * tubes. So pilots with a clear view of the target still emptied their guns
 * into low cover, pillar edges and the wall just ahead of a moving target
 * (Community Arena reports, 2026-12-04). This walks the shots a press of the
 * trigger would fire, each from where it would start, the way it would fly. */

/* One shot's way: from `m` (1/64 units; as spawn_clear, from the AC's
 * middle when the stage lies between the AC and that point) along `dir`
 * (4096 long) for `len` world units. 1: it meets the stage on the way. */
static int way_blocked(const acr_gen1_battle *b, int i, const int32_t m[3], const int32_t dir[3], int32_t len) {
    const acr_gen1_ac *me = &b->f[i].ac;
    int32_t a[3] = { m[0] / 64, m[1] / 64, m[2] / 64 }, t;
    const int32_t mid[3] = { me->x / 64, m[1] / 64, me->z / 64 };
    if (acr_gen1_stage_segment(b->stage, mid, a, &t)) { a[0] = mid[0]; a[2] = mid[2]; }
    if (len <= 0) return 0;
    const int32_t e[3] = { a[0] + (int32_t)((int64_t)dir[0] * len / 4096), a[1] + (int32_t)((int64_t)dir[1] * len / 4096),
                           a[2] + (int32_t)((int64_t)dir[2] * len / 4096) };
    return acr_gen1_stage_segment(b->stage, a, e, &t);
}

/* The same, straight at the point `to` (1/64 units), stopping `margin`
 * world units short of it (the target's hit cylinder reaches that far out
 * from its middle: a wall right behind the target is not in the way). */
static int way_to_blocked(const acr_gen1_battle *b, int i, const int32_t m[3], const int32_t to[3], int32_t margin) {
    const int64_t dx = (to[0] - m[0]) / 64, dy = (to[1] - m[1]) / 64, dz = (to[2] - m[2]) / 64;
    const int64_t d = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
    if (d <= margin) return 0;
    const int32_t dir[3] = { (int32_t)(dx * 4096 / d), (int32_t)(dy * 4096 / d), (int32_t)(dz * 4096 / d) };
    return way_blocked(b, i, m, dir, (int32_t)(d - margin));
}

int acr_gen1_battle_shot_blocked(const acr_gen1_battle *b, int i) {
    const acr_gen1_fighter *f = &b->f[i];
    if (!b->stage || !f->weapons || f->current >= f->weapons) return 0;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    /* Not judged: the blade, mines and falling bombs (they don't fly at the target). */
    if (w->kind == ACR_GEN1_BLADE || w->mine || w->dispenser) return 0;
    const int ti = acr_gen1_battle_target(b, i);
    tview t;
    if (ti < 0 || !view_of(b, ti, &t) || !t.alive) return 0;
    const int32_t to[3] = { t.x, t.y - t.up, t.z };                  /* the target's middle */
    const int32_t margin = is_unit(ti) ? b->unit[ti - ACR_GEN1_MAX_FIGHTERS].half : ac_radius(&b->f[ti]);
    const acr_gen1_ac *me = &f->ac;
    int32_t fx, fz;
    fwd_vec(me->yaw, &fx, &fz);

    if (w->kind == ACR_GEN1_MISSILE) {
        /* Each missile of a volley, from its own tube (missile_fire_tick),
         * straight at the target: a missile turns toward it from the start,
         * so what stands on that line it meets. A tube that points up (the
         * vertical launcher, WM-SMSS24 raised) is not judged: its missile
         * climbs first and comes down on the target. */
        const int32_t a_sign = w->back_side == 1 ? 1 : -1;
        for (int s = 0; s < w->volley_a + w->volley_b; ++s) {
            const int on_b = s >= w->volley_a;
            const int n = on_b ? s - w->volley_a : s, cnt = on_b ? w->volley_b : w->volley_a;
            int32_t m[3];
            if (n < w->tubes[on_b]) {
                const int16_t *tb = w->tube[on_b][n];
                if (tb[3] >= 1000 || w->flight.kind == 4) continue;
                m[0] = me->x + (int32_t)(((int64_t)tb[0] * fz + (int64_t)tb[2] * fx) * 64 / 4096);
                m[1] = me->y - tb[1] * 64;
                m[2] = me->z + (int32_t)(((int64_t)tb[2] * fz - (int64_t)tb[0] * fx) * 64 / 4096);
            } else {                                                 /* the stand-in (launch_missile) */
                if (w->flight.kind == 4) continue;
                const int32_t side = (on_b ? -a_sign : a_sign) * 60 + (2 * n - (cnt - 1)) * 10;
                m[0] = me->x + side * fz / 4096 * 64;
                m[1] = me->y - MUZZLE_UP;
                m[2] = me->z - side * fx / 4096 * 64;
            }
            if (way_to_blocked(b, i, m, to, margin)) return 1;
        }
        return 0;
    }

    /* Guns: the way the shots of a trigger would leave (the fire code in
     * fighter_step). With a lock: along the lock's aim, at the lead point.
     * Without one, rockets and timed shells: along the facing, tilted with
     * the view. Either way as far as the target is, less its hit cylinder. */
    int32_t dir[3];
    if (f->locked && !w->straight && !w->timed) {
        vec_of(f->lead_yaw, f->lead_pitch, &dir[0], &dir[1], &dir[2]);
    } else {
        const uint16_t p = (uint16_t)(view_pitch(f) & 4095);
        fwd_vec(view_yaw(f), &dir[0], &dir[2]);
        dir[0] = (int32_t)((int64_t)dir[0] * acr_gen1_cos(p) / 4096);
        dir[2] = (int32_t)((int64_t)dir[2] * acr_gen1_cos(p) / 4096);
        dir[1] = -acr_gen1_sin(p);
    }
    const int n = w->shots ? w->shots : 1;
    const int np = w->pellets > 1 ? w->pellets : 1;
    const int two_sides = np == 2 && n == 1;
    const int32_t pair_r = n > 1 || w->alternate ? paired_muzzle(f, w) : 0;
    /* An alternating weapon (AW-R/4) fires from one side, then the other:
     * both are looked at. A barrel or side already walked is skipped
     * (pellets share theirs). */
    int seen_barrel = 0, sides = 0;
    int32_t seen_side[8];
    for (int alt = 0; alt < (w->alternate ? 2 : 1); ++alt)
        for (int s = 0; s < n; ++s)
            for (int p = 0; p < np; ++p) {
                int32_t side, m[3];
                const int barrel = shot_exit(w, w->alternate ? alt : f->burst_left, n, s, p, two_sides, pair_r, &side);
                if (barrel >= 0 && barrel_at(b, i, barrel, m)) {
                    if (seen_barrel >> barrel & 1) continue;
                    seen_barrel |= 1 << barrel;
                } else {
                    int dup = 0;
                    for (int k = 0; k < sides; ++k) dup |= seen_side[k] == side;
                    if (dup) continue;
                    if (sides < 8) seen_side[sides++] = side;
                    muzzle_at(b, i, m);
                    m[0] += side * dir[2] / 4096 * 64;               /* as spawn_shot_from */
                    m[2] -= side * dir[0] / 4096 * 64;
                }
                const int64_t dx = (to[0] - m[0]) / 64, dy = (to[1] - m[1]) / 64, dz = (to[2] - m[2]) / 64;
                const int64_t d = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
                if (way_blocked(b, i, m, dir, d > margin ? (int32_t)(d - margin) : 0)) return 1;
            }
    return 0;
}

static void fighter_step(acr_gen1_battle *b, int i, acr_gen1_actions a, int ticks) {
    acr_gen1_fighter *f = &b->f[i];
    /* The blade button uses what is in reach first (a mission pickup, then
     * a door, a lift or its button); only when nothing was used does the
     * blade swing (0x800849D8). It needs no blade, or any weapon at all.
     * (Until chat 4b doors were only reached by a blade swing's start: an
     * AC without a blade couldn't open one.) Which uses take the press is
     * read for points; for doors it is taken as "whenever one reacted". */
    if (a.blade && (acr_gen1_mspec_use(b, i) || gimmicks_use(b, i))) a.blade = 0;
    if (f->ap <= 0 || !f->weapons) {
        for (int t = 0; t < ticks; ++t) fighter_tick(b, i, 0);
        return;
    }
    /* The blade is not in the cycle: guns and missiles only. */
    int blade = -1, cycled = 0;
    for (int k = 0; k < f->weapons; ++k) {
        if (f->weapon[k].kind == ACR_GEN1_BLADE) blade = k;
        else ++cycled;
    }
    const int blade_current = f->weapon[f->current].kind == ACR_GEN1_BLADE && cycled;
    if (blade_current) a.next_weapon = 1;
    if (a.next_weapon && cycled) {
        /* The next weapon that still has ammo (user, 2026-11-19; the game's
         * pick skips slots with no rounds left, VS 0x80082FB0): an empty
         * one stays selected until the pilot switches away (no automatic
         * swap), and can't be picked again; with nothing else left the
         * switch does nothing. A press counts on from a switch still
         * waiting (+0x11), cuts a missile volley short (+0x47 = 0) and
         * drops the locks (0x80083038). */
        const uint8_t from = f->switch_pending ? f->switch_to : f->current;
        uint8_t next = from;
        for (int k = 1; k <= f->weapons; ++k) {
            const uint8_t c = (uint8_t)((from + k) % f->weapons);
            const acr_gen1_weapon *wc = &f->weapon[c];
            if (wc->kind == ACR_GEN1_BLADE || (wc->ammo && !f->ammo[c])) continue;
            next = c;
            break;
        }
        if (f->weapon[next].kind == ACR_GEN1_BLADE)       /* only the blade was current */
            for (int k = 0; k < f->weapons; ++k) if (f->weapon[k].kind != ACR_GEN1_BLADE) { next = (uint8_t)k; break; }
        f->switch_to = next;
        f->switch_pending = next != f->current;
        f->volley_ticks = 0;
        f->burst_left = 0;
        drop_locks(f);
    }
    /* The pick becomes the weapon once the refire wait is 0 (VS 0x80083044:
     * +0x48 = 0), so switching waits out the reload (and the post-shot
     * hold, during which the wait doesn't count). A kneeling AC stands up
     * (0x800830A8). Leaving the blade (not in the game's cycle) is at once. */
    /* [Gen 2] AC2 switches at once, mid-reload too (0x147e40 sets the
     * weapon in hand on the press), and each weapon keeps its own reload,
     * counted down only while it is in hand (0x14a47c): the one put away
     * keeps what it had left, the one drawn picks up what it kept. */
    if (f->gen2 && f->switch_pending && !blade_current) {
        f->gen2_wait[f->current] = f->cooldown;
        f->cooldown = f->gen2_wait[f->switch_to];
        f->gen2_wait[f->switch_to] = 0;
    }
    if (f->switch_pending && (!f->cooldown || blade_current || f->gen2)) {
        f->current = f->switch_to;
        f->switch_pending = 0;
        drop_locks(f);
        if (f->kneeling) acr_gen1_stand_up(b, f);
    }
    for (int t = 0; t < ticks; ++t) fighter_tick(b, i, a.fire);
    blade_step(b, i, blade, a.blade);
    if (!cycled) return;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    /* A back cannon out of its stance (owner, 2026-12-01): the barrel is
     * stowed and the FCS is off, so no locks of any kind until the AC is
     * ready to fire (two legs: fully knelt; four legs: on the ground). The
     * blade keeps its own tracking (f->target), untouched. */
    if (w->stance && !acr_gen1_stance_ok(f)) { drop_locks(f); return; }
    if (w->kind == ACR_GEN1_MISSILE) { f->locked = f->locks > 0; return; }

    for (int t = 0; t < ticks; ++t) {
        gun_lock_tick(b, i, w);
        /* The build-up beep: in the sight, not locked yet (VS 0x800804A4). */
        if (!f->locked && w->lock_ms && !w->straight && acr_gen1_in_lock_box(b, i, w)) {
            if (!(f->tone_tick++ & 1)) ++f->tones;
        } else f->tone_tick = 0;
    }

    /* A burst under way fires on by itself (gun fire 0x80081068: the
     * trigger or AC +0x47). */
    if ((!a.fire && !f->burst_left) || f->cooldown || f->hold_left) return;
    if (w->ammo && !f->ammo[f->current]) { f->burst_left = 0; return; }
    if (f->modern && w->energy && f->ac.drained) return;   /* modern: no energy weapons until the bar is full */
    /* Energy per shot (2026-12-01; play-test: energy weapons cost nothing
     * and kept firing in forced charging). Like the blade: the bar not
     * locked and energy strictly above the cost; taken shot by shot below. */
    if (w->energy_per_shot && (f->gen2_energy_on ? !gen2_can_pay(f, w)   /* [Gen 2] the AC2 bar */
                               : (f->ac.drained || (f->ac.energy <= (int32_t)w->energy_per_shot && !f->def->no_overdrain))))
        return;
    if (!acr_gen1_stance_ok(f)) return;
    if (f->swing || f->recover_ms || f->stagger) return;
    int32_t ax, ay, az;
    /* Timed shells fly along the barrel whatever the lock (the lead point
     * only sets their fuse; heavy-back-cannons.md 2.7). */
    const int32_t fuse = w->timed ? timed_fuse(b, i, w) : 0;
    /* Along the facing, tilted with the view (+y is down): the no-lock way
     * (VS 0x800811C8, the barrel's own line). Modern: along the FCS sight,
     * which may still be swinging round after a snap. */
    int32_t bx, by, bz;
    {
        const uint16_t p = (uint16_t)(view_pitch(f) & 4095);
        fwd_vec(view_yaw(f), &bx, &bz);
        bx = (int32_t)((int64_t)bx * acr_gen1_cos(p) / 4096);
        bz = (int32_t)((int64_t)bz * acr_gen1_cos(p) / 4096);
        by = -acr_gen1_sin(p);
    }
    if (f->locked && !w->straight && !w->timed) {
        vec_of(f->lead_yaw, f->lead_pitch, &ax, &ay, &az);   /* VS 0x80081150: the lock's aim */
    } else {
        ax = bx; ay = by; az = bz;
    }
    if (w->mine) {                           /* WRR-10: one floating mine a round */
        acr_gen1_shot *sh = spawn_shot_from(b, i, f->current, 0, 0, ax, ay, az);
        if (sh) {
            sh->mine = 1;
            sh->mine_speed = (int16_t)(w->speed > 0 ? w->speed : ACR_GEN1_MINE_SPEED);
            sh->mine_bob = ACR_GEN1_MINE_BOB;
            sh->mine_bob_step = -1;
            dir_of(ax, ay, az, &sh->yaw, &sh->pitch);
        }
        if (w->ammo) --f->ammo[f->current];
        f->cooldown = (uint16_t)(w->interval + 1);
        f->hold_left = w->hold;
        return;
    }
    if (w->dispenser) {                      /* a volley of bombs, one round */
        dispenser_fire(b, i);
        if (w->ammo) --f->ammo[f->current];
        f->cooldown = (uint16_t)(w->interval + 1);
        f->hold_left = w->hold;
        return;
    }
    const int n = w->shots ? w->shots : 1;
    const int32_t pair_r = n > 1 || w->alternate ? paired_muzzle(f, w) : 0;
    /* Modern: spread and bloom (ACR_GEN1_MODERN_SPREAD). */
    uint16_t aim_yaw = 0;
    int16_t aim_pitch = 0;
    const int32_t cone = f->modern ? (int32_t)MT(b, spread, SPREAD) + f->bloom : 0;
    if (cone) dir_of(ax, ay, az, &aim_yaw, &aim_pitch);
    /* Pellets: each its own shot with its own spread (spawners 0x8008AC30
     * and 0x8008DEC0 loop; WG-XW11's second leaves from the other side). */
    const int np = w->pellets > 1 ? w->pellets : 1;
    const int two_sides = np == 2 && n == 1;
    for (int s = 0; s < n; ++s) {
        if (w->ammo && !f->ammo[f->current]) break;
        if (w->energy_per_shot && !two_sides && !pay_shot(f, w)) break;   /* each shot pays (2026-12-01) */
        if (cone) {
            const int32_t oy = rnd(b) % (2 * cone + 1) - cone, op = (rnd(b) % (cone + 1)) - cone / 2;
            vec_of((uint16_t)((aim_yaw + oy) & 4095), (int16_t)(aim_pitch + op), &ax, &ay, &az);
        }
        for (int p = 0; p < np; ++p) {
            if (p && w->pellet_ammo && w->ammo && !f->ammo[f->current]) break;
            if (w->energy_per_shot && two_sides && !pay_shot(f, w)) break;    /* a pair: each side pays */
            int32_t dx = ax, dy = ay, dz = az;
            /* WG-XW11's second shot flies along the barrel even with a
             * lock: after the first (shot 0x42) the gun fire code moves to
             * the second point pair and jumps into the no-lock path
             * (0x800812E8 -> 0x800811C8), which aims along that pair. */
            if (two_sides && p) { dx = bx; dy = by; dz = bz; }
            if (w->spread) {        /* (rnd & mask) - mask / 2 on each axis, not renormalised */
                const int32_t m = w->spread, h = m >> 1;
                dx += (int32_t)(rnd(b) & (uint32_t)m) - h;
                dy += (int32_t)(rnd(b) & (uint32_t)m) - h;
                dz += (int32_t)(rnd(b) & (uint32_t)m) - h;
            }
            /* Which barrel, as the game picks it (gun fire 0x800810AC, fp
             * the shots of this trigger still to come): side B while fp is
             * odd (an alternating weapon: while its burst counter is),
             * the weapon's second point pair while fp & 2; WG-XW11's
             * second shot (0x800812E8) the same side's second pair. */
            int32_t side;
            const int barrel = shot_exit(w, f->burst_left, n, s, p, two_sides, pair_r, &side);
            acr_gen1_shot *sh = spawn_shot_from(b, i, f->current, barrel, side, dx, dy, dz);
            if (sh) sh->fuse = fuse;
            if (p && w->pellet_ammo && w->ammo) --f->ammo[f->current];
        }
        if (w->ammo) --f->ammo[f->current];
    }
    /* The burst counter (0x800814B4): a fresh trigger loads it, each
     * further shot takes one off. */
    if (!f->burst_left) f->burst_left = (uint8_t)(w->alternate ? w->burst * 2 + 1 : w->burst);
    else --f->burst_left;
    if (w->ammo && !f->ammo[f->current]) f->burst_left = 0;
    /* The target is told it was shot at (missions engine 0x80082D54 guns,
     * 0x80083AB4 model shots: message 1 / 3 to the first lock entry). */
    eac_shot_at(b, i, acr_gen1_battle_target_any(b, i), w->stance ? 3 : 1);
    /* Cannon kick (VS 0x80081E80, once a trigger): the AC's motion loses
     * kick world units a tick along the shot; Human PLUS standing on the
     * ground (body frame 3, class 0x10) none. */
    if (w->kick && w->stance && !(f->human_plus && f->ac.state != ACR_GEN1_AIR)) {
        int32_t kx = ax, ky = ay, kz = az;
        const int64_t len = isqrt64((uint64_t)((int64_t)kx * kx + (int64_t)ky * ky + (int64_t)kz * kz));
        if (len > 0) {
            f->ac.vx -= (int32_t)((int64_t)kx * w->kick * 64 / len);
            f->ac.vz -= (int32_t)((int64_t)kz * w->kick * 64 / len);
            if (f->ac.state == ACR_GEN1_AIR) f->ac.vy -= (int32_t)((int64_t)ky * w->kick * 64 / len);
        }
    }
    if (f->modern) {
        const unsigned mx = MT(b, bloom_max, BLOOM_MAX);
        f->bloom = (uint16_t)(f->bloom + MT(b, bloom_shot, BLOOM_SHOT) > mx ? mx : f->bloom + MT(b, bloom_shot, BLOOM_SHOT));
    }
    /* The refire wait (VS 0x80081034): a tick with the wait above 0 counts
     * it down and does nothing else; the gun fires on a tick that starts at
     * 0. So a wait of n fires every n + 1 ticks (WG-MGA1, n = 1: every
     * other tick, 11 a second). Ours counts down before the fire test,
     * hence the + 1. */
    f->cooldown = (uint16_t)((f->burst_left ? w->burst_gap : w->interval) + 1);   /* in a burst: the gap (0x80081538) */
    if (!f->burst_left) f->cooldown = refire_wait(f, w, f->cooldown, w->hold);   /* [Gen 2] AC2 frames */
    if (f->modern && w->straight)                    /* modern rockets: far slower to refire */
        f->cooldown = (uint16_t)(w->interval * MT(b, rocket_rof_pct, ROCKET_ROF_PCT) / 100u + 1);
    f->hold_left = w->hold;
}

/* [Gen 2] The refire wait of an AC2 weapon on an AC2 body, in steps: its
 * reload is AC2 frames (0x149BF0), ACR_GEN2_FRAMES_X1000 / 1000 to a step;
 * the part of a step left over is carried to the next shot, so the shots
 * come at AC2's rate over time (a 3-frame gun: 1, 1, 2 steps ... not 1).
 * hold: the steps the firing pose takes first. Gen 1: base, unchanged. */
static uint16_t refire_wait(acr_gen1_fighter *f, const acr_gen1_weapon *w, uint32_t base, uint32_t hold) {
    if (!f->gen2 || !w->gen2_reload) return (uint16_t)base;
    const int32_t owed = (int32_t)w->gen2_reload * 1000 + f->gen2_reload_carry;
    int32_t steps = owed / ACR_GEN2_FRAMES_X1000;
    f->gen2_reload_carry = owed - steps * ACR_GEN2_FRAMES_X1000;
    steps -= (int32_t)hold;
    return (uint16_t)(steps < 1 ? 1 : steps);
}

/* Does the segment p0 -> p1 pass through the AC's cylinder (feet at fy)?
 * World units; y + is down. */
static int segment_hits_ac(int64_t x0, int64_t y0, int64_t z0, int64_t x1, int64_t y1, int64_t z1,
                           int64_t fx, int64_t fy, int64_t fz, int64_t radius, int64_t height) {
    const int64_t dx = x1 - x0, dz = z1 - z0, dy = y1 - y0;
    const int64_t len2 = dx * dx + dz * dz;
    int64_t t = 1024;
    if (len2 > 0) {
        t = ((fx - x0) * dx + (fz - z0) * dz) * 1024 / len2;
        if (t < 0) t = 0;
        if (t > 1024) t = 1024;
    }
    const int64_t px = x0 + dx * t / 1024 - fx, pz = z0 + dz * t / 1024 - fz, py = y0 + dy * t / 1024;
    if (px * px + pz * pz > radius * radius) return 0;
    return py <= fy && py >= fy - height;
}

/* The same for a unit's box: `half` either side of (fx, fz) on the world
 * axes (as the game's object boxes), `height` up from the feet. The test is
 * at the segment's closest approach to the box's middle line. */
static int segment_hits_box(int64_t x0, int64_t y0, int64_t z0, int64_t x1, int64_t y1, int64_t z1,
                            int64_t fx, int64_t fy, int64_t fz, int64_t half, int64_t height) {
    const int64_t dx = x1 - x0, dz = z1 - z0, dy = y1 - y0;
    const int64_t len2 = dx * dx + dz * dz;
    int64_t t = 1024;
    if (len2 > 0) {
        t = ((fx - x0) * dx + (fz - z0) * dz) * 1024 / len2;
        if (t < 0) t = 0;
        if (t > 1024) t = 1024;
    }
    const int64_t px = x0 + dx * t / 1024 - fx, pz = z0 + dz * t / 1024 - fz, py = y0 + dy * t / 1024;
    if (px < -half || px > half || pz < -half || pz > half) return 0;
    return py <= fy && py >= fy - height;
}

static void units_step(acr_gen1_battle *b, int ticks);
static void bodies_step(acr_gen1_battle *b);

/* ---- splash damage (see acr_gen1_blast) ---- */

/* Explosion records 0, 5 and 18 (PP 0x8008AA50, MoA 0x8009332C: +2 / +4 /
 * +6 / +8, byte 1): start scale, growth, its change a tick, falloff, life. */
static const struct { uint8_t rec; int16_t start, growth, change, falloff; uint8_t life; } k_blast[6] = {
    { 0, 100, 512, -26, 9000, 15 },      /* #0: WG-PB26, AW-DC/2, the timed shells */
    { 5, 100, 400, -40, 4600, 10 },      /* #5: medium model shots; missile flight kinds 2-4 (#11, AW-XC65's, the same) */
    { 18, 200, 1000, -29, 15000, 20 },   /* #18: missile flight kind 5 (WM-AT) */
    { 10, 100, 300, -40, 2200, 5 },      /* #10: WM-X15-EX's bombs (docs/research/gen1-explosions.md) */
    { 17, 100, 400, -40, 4600, 10 },     /* #17: MOONLIGHT's wave (#5's numbers, model 61) */
    { 19, 100, 500, -50, 2250, 5 },      /* #19: WRR-10's mine (MoA 0x800936BC, read 2026-12-03) */
};

/* A mine's blast (mine update 0x8008D354 -> 0x8008C50C): explosion #19
 * with the mine's own hit record whole, as timed shells. It can catch the
 * AC that laid it. */
static void spawn_mine_blast(acr_gen1_battle *b, const acr_gen1_shot *s, const acr_gen1_weapon *w, int32_t x, int32_t y, int32_t z) {
    acr_gen1_blast *bl = NULL;
    for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) if (!b->blast[k].active) { bl = &b->blast[k]; break; }
    if (!bl) return;
    memset(bl, 0, sizeof *bl);
    bl->active = 1;
    bl->owner = s->owner;
    bl->x = x; bl->y = y; bl->z = z;
    bl->scale = k_blast[5].start;
    bl->growth = k_blast[5].growth;
    bl->change = k_blast[5].change;
    bl->falloff = k_blast[5].falloff;
    bl->life = k_blast[5].life;
    bl->energy = w ? w->energy : 0;
    bl->rec = 19;
    bl->burst = 1;
    bl->attack = w ? w->attack : s->attack;
    bl->impact = w ? w->impact : 0;
}

/* A blade wave's blast (header: Blade waves): record 0 for C records 7 and
 * 11, 17 for MOONLIGHT; attack / 8, impact / 4. It can catch the swinging
 * AC too, as the code has it (owner, 2026-12-03). */
static void spawn_wave_blast(acr_gen1_battle *b, const acr_gen1_shot *s, int32_t x, int32_t y, int32_t z) {
    acr_gen1_blast *bl = NULL;
    for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) if (!b->blast[k].active) { bl = &b->blast[k]; break; }
    if (!bl) return;
    const int r = s->wave_rec == 6 ? 4 : 0;
    memset(bl, 0, sizeof *bl);
    bl->active = 1;
    bl->owner = s->owner;
    bl->x = x; bl->y = y; bl->z = z;
    bl->scale = k_blast[r].start;
    bl->growth = k_blast[r].growth;
    bl->change = k_blast[r].change;
    bl->falloff = k_blast[r].falloff;
    bl->life = k_blast[r].life;
    bl->energy = s->wave_energy;
    bl->rec = k_blast[r].rec;
    bl->burst = 1;
    bl->attack = (uint16_t)(s->attack >> 3);
    bl->impact = (uint8_t)(s->wave_impact >> 2);
}

/* A blast where a shot ended. Model shots and timed shells by their
 * weapon's record. Missiles of flight kinds 2-7 (the large, multi,
 * vertical and WM-AT rows) also end in one (MoA missile update
 * 0x8008907C at 0x800896A0 -> 0x8008C50C): record 18 for kind 5, else 5,
 * with attack / 8 and impact / 4 of the missile's hit record; small
 * missiles (kinds 0, 1) and a kind 3's four children (kind 0) don't. */
static void spawn_blast(acr_gen1_battle *b, int owner, const acr_gen1_weapon *w, const acr_gen1_shot *s,
                        int32_t x, int32_t y, int32_t z) {
    if (!w) return;
    int rec;
    if (s && s->missile) {
        if (s->flight.kind < 2 || s->flight.kind > 7) return;
        rec = s->flight.kind == 5 ? 18 : 5;
    } else {
        if (!w->blast_on) return;
        rec = w->blast == 5 || w->blast == 11 || w->blast == 10 ? w->blast : 0;
    }
    acr_gen1_blast *bl = NULL;
    for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) if (!b->blast[k].active) { bl = &b->blast[k]; break; }
    if (!bl) return;
    const int r = rec == 18 ? 2 : rec == 10 ? 3 : rec == 5 || rec == 11 ? 1 : 0;   /* #11 grows as #5 */
    memset(bl, 0, sizeof *bl);
    bl->active = 1;
    bl->owner = (uint8_t)owner;
    bl->x = x; bl->y = y; bl->z = z;
    bl->scale = k_blast[r].start;
    bl->growth = k_blast[r].growth;
    bl->change = k_blast[r].change;
    bl->falloff = k_blast[r].falloff;
    bl->life = k_blast[r].life;
    bl->energy = w->energy;
    bl->smoke = w->smoke; bl->burn = w->burn;          /* the blast keeps the shot's hit record */
    bl->rec = (uint8_t)rec;
    bl->burst = (uint8_t)(!(s && s->missile) && w->timed ? 3 : 1);   /* drawn: a timed shell's three fireballs */
    /* Model shots and missiles feed attack / 8 and impact / 4 (PP
     * 0x80085600, MoA 0x800896D0); timed shells their own record whole
     * (0x80080130). */
    const int whole = w->timed && !(s && s->missile);
    const uint16_t atk = s && s->gen2_rel ? s->attack : w->attack;   /* [Gen 2] a relation missile's own */
    bl->attack = whole ? atk : (uint16_t)(atk >> 3);
    bl->impact = whole ? w->impact : (uint8_t)(w->impact >> 2);
}

/* One Gen 1 tick of every blast: grow, then hit what the shell passed. */
static void blasts_tick(acr_gen1_battle *b) {
    const int n = acr_gen1_battle_fighters(b);
    for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) {
        acr_gen1_blast *bl = &b->blast[k];
        if (!bl->active) continue;
        if (!bl->life) { bl->active = 0; continue; }
        --bl->life;
        bl->scale += bl->growth;
        bl->growth += bl->change;
        const int64_t r_in = bl->prev / 4, r_out = bl->scale / 4;
        bl->prev = bl->scale;
        const int64_t cx = bl->x / 64, cy = bl->y / 64, cz = bl->z / 64, R = bl->falloff / 4;
        for (int t = 0; t < ACR_GEN1_UNIT(b->units); ++t) {
            if (t >= n && t < ACR_GEN1_MAX_FIGHTERS) continue;
            tview v;
            if (!view_of(b, t, &v) || !v.alive) continue;
            const int unit = is_unit(t);
            if (unit && b->unit[t - ACR_GEN1_MAX_FIGHTERS].ghost) continue;   /* aim markers: no body */
            if (unit ? (bl->umask[(t - ACR_GEN1_MAX_FIGHTERS) >> 6] >> ((t - ACR_GEN1_MAX_FIGHTERS) & 63)) & 1 : (bl->fmask >> t) & 1u) continue;
            int64_t up = v.up / 64;
            if (!unit) up = ac_height(&b->f[t]) / 2;
            const int64_t dx = v.x / 64 - cx, dy = v.y / 64 - up - cy, dz = v.z / 64 - cz;
            const int64_t d = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
            if (d < r_in || d >= r_out) continue;
            if (unit) bl->umask[(t - ACR_GEN1_MAX_FIGHTERS) >> 6] |= 1ull << ((t - ACR_GEN1_MAX_FIGHTERS) & 63);
            else bl->fmask |= (uint16_t)(1u << t);
            int64_t f = R > 0 ? 4096 - (d / 2) * 4096 / R : 4096;
            if (f < 0) f = 0;
            const uint16_t attack = (uint16_t)(bl->attack * f / 4096);
            const uint8_t impact = (uint8_t)(bl->impact * f / 4096);
            if (!unit) gen2_block(b, t, -dx, -dy, -dz);   /* [Gen 2] toward the blast's middle */
            if (attack) {
                if (unit && (bl->smoke || bl->burn)) {
                    acr_gen1_weapon fx = { 0 };
                    fx.smoke = bl->smoke; fx.burn = bl->burn;
                    weapon_hit(b, t, bl->owner, &fx, attack, bl->energy);
                } else damage_by(b, t, bl->owner, attack, bl->energy);
            }
            if (!unit && impact) stagger_hit(b, t, impact, dx * 64, dz * 64);
            if (!unit) gen2_end_block(b, t);
            if (unit && impact) eac_hurt(b, t, impact, dx, dy, dz);
        }
    }
}
static void ac_bodies_step(acr_gen1_battle *b, int64_t was[][2]);

/* Notes what a shot ended on, for the effects (acr_gen1_shot_end). */
static void shot_end_note(acr_gen1_battle *b, const acr_gen1_shot *s, int kind, int on, int32_t x, int32_t y, int32_t z) {
    acr_gen1_shot_end *e = &b->shot_end[b->shot_ends++ % ACR_GEN1_SHOT_ENDS];
    e->serial = s->serial;
    e->kind = (uint8_t)kind;
    e->on = (uint8_t)on;
    e->x = x; e->y = y; e->z = z;
}

const acr_gen1_shot_end *acr_gen1_battle_shot_end(const acr_gen1_battle *b, uint32_t serial) {
    if (!serial) return NULL;
    for (int i = 0; i < ACR_GEN1_SHOT_ENDS; ++i)
        if (b->shot_end[i].serial == serial) return &b->shot_end[i];
    return NULL;
}

/* WRR-10's mine, one step (MoA mine update 0x8008D0A4; ACG1PLUS
 * mapping/weapon-effects.md 5). It flies along its heading, 20 slower each
 * tick until it stops, then floats, bobbing. It bursts (explosion #19, the
 * whole hit record as splash; nothing is hit directly) when it meets the
 * stage, touches an AC or unit other than the one that laid it, when any
 * living AC - its own too - is within the trigger radius once the arming
 * delay is over, or when its life runs out. */
static void mine_step(acr_gen1_battle *b, acr_gen1_shot *s, const acr_gen1_weapon *w, int ticks) {
    const int32_t x0 = s->x, y0 = s->y, z0 = s->z;
    /* A tick: the bob's speed changes (it turns round past +-5), the mine
     * moves at the speed it has, then loses 20 of it. */
    const int16_t speed = s->mine_speed;
    for (int t = 0; t < ticks; ++t) {
        ++s->age;
        if (s->mine_bob > ACR_GEN1_MINE_BOB || s->mine_bob < -ACR_GEN1_MINE_BOB) s->mine_bob_step = (int16_t)-s->mine_bob_step;
        s->mine_bob = (int16_t)(s->mine_bob + s->mine_bob_step);
        if (s->mine_speed > 0) {
            s->mine_speed = (int16_t)(s->mine_speed + ACR_GEN1_MINE_SLOW);
            if (s->mine_speed < 0) s->mine_speed = 0;
        }
    }
    int32_t dx, dy, dz;
    vec_of(s->yaw, s->pitch, &dx, &dy, &dz);
    s->vx = (int32_t)((int64_t)dx * per_step(b, speed) / 4096);
    s->vy = (int32_t)((int64_t)dy * per_step(b, speed) / 4096) + per_step(b, s->mine_bob);
    s->vz = (int32_t)((int64_t)dz * per_step(b, speed) / 4096);
    s->x += s->vx; s->y += s->vy; s->z += s->vz;
    int boom = s->age >= ACR_GEN1_MINE_LIFE, wall = 0;
    int32_t wall_t = 0;
    if (b->stage) {
        const int32_t a[3] = { x0 / 64, y0 / 64, z0 / 64 }, e[3] = { s->x / 64, s->y / 64, s->z / 64 };
        wall = acr_gen1_stage_segment(b->stage, a, e, &wall_t);
    } else if (s->y > 0) { s->y = 0; boom = 1; }
    if (wall) {
        s->x = x0 + (int32_t)((int64_t)(s->x - x0) * wall_t / 1024);
        s->y = y0 + (int32_t)((int64_t)(s->y - y0) * wall_t / 1024);
        s->z = z0 + (int32_t)((int64_t)(s->z - z0) * wall_t / 1024);
        boom = 1;
    }
    const int n = acr_gen1_battle_fighters(b);
    const int64_t r = ACR_GEN1_MINE_TRIGGER;
    for (int j = 0; j < n && !boom; ++j) {
        if (b->f[j].ap <= 0) continue;
        const acr_gen1_ac *t = &b->f[j].ac;
        if (j != s->owner && segment_hits_ac(x0 / 64, y0 / 64, z0 / 64, s->x / 64, s->y / 64, s->z / 64, t->x / 64, t->y / 64, t->z / 64,
                                             ac_radius(&b->f[j]), ac_height(&b->f[j]))) boom = 1;
        if (s->age > ACR_GEN1_MINE_ARM) {            /* armed: anyone near, the AC that laid it too */
            const int64_t ddx = t->x / 64 - s->x / 64, ddy = t->y / 64 - s->y / 64, ddz = t->z / 64 - s->z / 64;
            if (ddx * ddx + ddy * ddy + ddz * ddz < r * r) boom = 1;
        }
    }
    for (int u = 0; u < b->units && !boom; ++u) {
        const acr_gen1_unit *un = &b->unit[u];
        if (!un->active || un->down || un->ghost || ACR_GEN1_UNIT(u) == s->owner) continue;
        if (segment_hits_box(x0 / 64, y0 / 64, z0 / 64, s->x / 64, s->y / 64, s->z / 64,
                             un->x / 64, un->y / 64, un->z / 64, un->half, un->height)) boom = 1;
    }
    if (!boom) return;
    spawn_mine_blast(b, s, w, s->x, s->y, s->z);
    s->active = 0;
    shot_end_note(b, s, wall ? ACR_GEN1_END_WALL : ACR_GEN1_END_GONE, 0, s->x, s->y, s->z);
}

#define UNIT_ARM_TICKS 20     /* stand-ins, see shots_step */
#define UNIT_ARM_RANGE 800
static void shots_step(acr_gen1_battle *b, int ticks) {
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        acr_gen1_shot *s = &b->shot[k];
        if (!s->active) continue;
        const int from_unit = is_unit(s->owner);
        const acr_gen1_fighter *owner = &b->f[from_unit ? 0 : s->owner];
        const acr_gen1_weapon *w = acr_gen1_battle_shot_weapon(b, s);
        const int32_t x0 = s->x, y0 = s->y, z0 = s->z;
        if (s->mine) { mine_step(b, s, w, ticks); continue; }
        if (s->missile) {
            for (int t = 0; t < ticks && s->active; ++t) missile_tick(b, k);
            if (!s->active) continue;
            s->x += (int32_t)((int64_t)s->vx * rate_n(b) / rate_d(b));
            s->y += (int32_t)((int64_t)s->vy * rate_n(b) / rate_d(b));
            s->z += (int32_t)((int64_t)s->vz * rate_n(b) / rate_d(b));
        } else {
            if (s->bomb) {                              /* falls faster each tick, to 500 (0x8008DD50) */
                s->bomb_vy = (int16_t)(s->bomb_vy + per_step(b, 8) / 64 > 500 ? 500 : s->bomb_vy + per_step(b, 8) / 64);
                s->vy = per_step(b, s->bomb_vy);
            }
            s->x += s->vx;
            s->y += s->vy;
            s->z += s->vz;
            int32_t sp = per_step(b, w ? w->speed : s->wave || s->wave_speed ? s->wave_speed : ACR_GEN1_UNIT_SHOT);
            if (w && !from_unit && owner->modern && w->straight) sp = (int32_t)((int64_t)sp * MT(b, rocket_speed_pct, ROCKET_SPEED_PCT) / 100);
            s->travelled += sp / 64;                    /* same range at the slower speed */
        }
        /* Any AC but the shooter (friendly fire); the nearest along the way. */
        const int n = acr_gen1_battle_fighters(b);
        int target = -1;
        int64_t target_t = 0;
        const int64_t sdx = s->x / 64 - x0 / 64, sdz = s->z / 64 - z0 / 64, slen2 = sdx * sdx + sdz * sdz;
        for (int j = 0; j < n; ++j) {
            if (j == s->owner || b->f[j].ap <= 0) continue;
            const acr_gen1_ac *t = &b->f[j].ac;
            if (!segment_hits_ac(x0 / 64, y0 / 64, z0 / 64, s->x / 64, s->y / 64, s->z / 64, t->x / 64, t->y / 64, t->z / 64,
                                 ac_radius(&b->f[j]), ac_height(&b->f[j])))
                continue;
            const int64_t tt = slen2 ? ((int64_t)(t->x / 64 - x0 / 64) * sdx + (int64_t)(t->z / 64 - z0 / 64) * sdz) * 1024 / slen2 : 0;
            if (target < 0 || tt < target_t) { target = j; target_t = tt; }
        }
        /* Units: their box. A unit's shots pass its own side's units: ACR's
         * rule (owner decision 2026-12-01). On the disc shots have no sides
         * (sweep 0x8007A310 skips only the shooter; enemy-units.md 2). */
        for (int u = 0; u < b->units; ++u) {
            const acr_gen1_unit *un = &b->unit[u];
            if (!un->active || un->down || un->ghost || ACR_GEN1_UNIT(u) == s->owner) continue;
            if (from_unit && (b->unit[s->owner - ACR_GEN1_MAX_FIGHTERS].team & 1) == (un->team & 1)) continue;
            if (!segment_hits_box(x0 / 64, y0 / 64, z0 / 64, s->x / 64, s->y / 64, s->z / 64,
                                  un->x / 64, un->y / 64, un->z / 64, un->half, un->height))
                continue;
            const int64_t tt = slen2 ? ((int64_t)(un->x / 64 - x0 / 64) * sdx + (int64_t)(un->z / 64 - z0 / 64) * sdz) * 1024 / slen2 : 0;
            if (target < 0 || tt < target_t) { target = ACR_GEN1_UNIT(u); target_t = tt; }
        }
        const int hits_ac = target >= 0;
        /* The arena stops shots (VS 0x80074FA4 tests the stage before the
         * ACs); here the nearer of the two along the way wins. */
        int32_t wall_t = 0;
        int hits_wall = 0;
        /* A spec unit's shots clear the hull they sit on first (the giant
         * tank's guns and pod are inside its collision, their muzzle
         * joints aren't read): no wall for UNIT_ARM_TICKS / UNIT_ARM_RANGE. */
        /* An enemy AC's shots leave from outside its body (eac_muzzle): no arming. */
        const int arming = from_unit && !s->eac && !s->streak && b->unit[s->owner - ACR_GEN1_MAX_FIGHTERS].brain >= ACR_GEN1_BRAIN_MT_SHORT &&
                           (s->missile ? s->age < UNIT_ARM_TICKS : s->travelled < UNIT_ARM_RANGE);
        if (b->stage && !arming) {
            const int32_t a[3] = { x0 / 64, y0 / 64, z0 / 64 }, e[3] = { s->x / 64, s->y / 64, s->z / 64 };
            hits_wall = acr_gen1_stage_segment(b->stage, a, e, &wall_t);
        }
        const uint16_t attack = w && !s->gen2_rel ? w->attack : s->attack;
        const int energy = w ? w->energy : s->wave_energy;
        const uint8_t impact = w ? w->impact : s->wave_impact;
        const int was_active = s->active;
        /* Timed shells (WC-GN230, WC-IR24) do no contact damage: touching an
         * AC turns them into their burst, and the burst's blast carries the
         * whole hit (ACG1PLUS mapping/weapon-effects.md 3). Hitting the AC as
         * well counted the shell twice. */
        const int contact = !(w && w->timed);
        if (hits_ac && hits_wall) {
            /* How far along the way the AC's middle is, against the wall. */
            if (target_t <= wall_t && contact) {
                gen2_block(b, target, -(int64_t)s->vx, -(int64_t)s->vy, -(int64_t)s->vz);   /* [Gen 2] back along the shot */
                weapon_hit(b, target, s->owner, w, attack, energy);
                stagger_hit(b, target, impact, s->vx, s->vz);
                gen2_end_block(b, target);
                eac_hurt(b, target, impact, s->vx, s->vy, s->vz);
            }
            s->active = 0;
        } else if (hits_ac) {
            if (contact) {
                gen2_block(b, target, -(int64_t)s->vx, -(int64_t)s->vy, -(int64_t)s->vz);   /* [Gen 2] back along the shot */
                weapon_hit(b, target, s->owner, w, attack, energy);
                stagger_hit(b, target, impact, s->vx, s->vz);
                gen2_end_block(b, target);
                eac_hurt(b, target, impact, s->vx, s->vy, s->vz);
            }
            s->active = 0;
        } else if (hits_wall) {
            /* A breakable area (map 0's generator) takes the hit where the
             * shot meets the wall (game axes: ACR_GX). */
            const int64_t ex = x0 / 64 + (int64_t)(s->x / 64 - x0 / 64) * wall_t / 1024,
                          ey = y0 / 64 + (int64_t)(s->y / 64 - y0 / 64) * wall_t / 1024,
                          ez = z0 / 64 + (int64_t)(s->z / 64 - z0 / 64) * wall_t / 1024;
            const int32_t hp[3] = { (int32_t)ACR_GX(ex), (int32_t)ey, (int32_t)ez };
            acr_gen1_gimmicks_hit(&b->gim, hp, 100, attack);
            s->active = 0;                              /* into the arena */
        } else if ((!s->missile && s->travelled > (w ? w->range : s->wave || s->wave_range ? s->wave_range : ACR_GEN1_UNIT_RANGE)) ||
                   (w && w->timed && s->fuse && s->travelled >= s->fuse) || (!b->stage && s->y > 0)) {
            /* Into the floor: a blast; out of range: only a timed shell's
             * fuse ends in one (a model shot that meets nothing just goes). */
            if (w && (s->y > 0 || w->timed)) spawn_blast(b, s->owner, w, s, s->x, s->y > 0 ? 0 : s->y, s->z);
            else if (s->wave && s->y > 0) spawn_wave_blast(b, s, s->x, 0, s->z);
            s->active = 0;
        }
        /* AW-XC65's blast (#11) is for walls and the floor only. */
        const int ac_first = hits_ac && !(hits_wall && wall_t < target_t);
        if (was_active && !s->active && (w || s->wave) && (hits_ac || hits_wall) &&
            !(w && ac_first && w->blast == 11 && !s->missile)) {
            int32_t ex = s->x, ey = s->y, ez = s->z;
            if (hits_wall && !(hits_ac && target_t <= wall_t)) {     /* where it met the wall */
                ex = x0 + (int32_t)((int64_t)(s->x - x0) * wall_t / 1024);
                ey = y0 + (int32_t)((int64_t)(s->y - y0) * wall_t / 1024);
                ez = z0 + (int32_t)((int64_t)(s->z - z0) * wall_t / 1024);
            }
            if (w) spawn_blast(b, s->owner, w, s, ex, ey, ez);
            else spawn_wave_blast(b, s, ex, ey, ez);
        }
        if (was_active && !s->active) {
            if (hits_ac && !(hits_wall && wall_t < target_t)) shot_end_note(b, s, ACR_GEN1_END_HIT, target, s->x, s->y, s->z);
            else if (hits_wall)
                shot_end_note(b, s, ACR_GEN1_END_WALL, 0, x0 + (int32_t)((int64_t)(s->x - x0) * wall_t / 1024),
                              y0 + (int32_t)((int64_t)(s->y - y0) * wall_t / 1024), z0 + (int32_t)((int64_t)(s->z - z0) * wall_t / 1024));
            else shot_end_note(b, s, ACR_GEN1_END_GONE, 0, s->x, s->y, s->z);
        }
    }
}

/* A timed shell's fuse (ACG1PLUS mapping/heavy-back-cannons.md 2.7): with a
 * lock, the whole ticks the shell takes to reach where the target will be
 * (lead solve 0x80015C18, 8 rounds of t = distance / speed from the
 * muzzle); the shell itself is not aimed there. Returned as the distance
 * the shell flies first (at least one tick's); 0 = no lock: the range. */
static int32_t timed_fuse(acr_gen1_battle *b, int i, const acr_gen1_weapon *w) {
    const acr_gen1_fighter *f = &b->f[i];
    if (!f->locked || w->speed <= 0) return 0;
    tview t;
    if (!view_of(b, acr_gen1_battle_target_any(b, i), &t) || !t.alive) return 0;
    int32_t m[3];
    muzzle_at(b, i, m);
    const int64_t px = t.x / 64, py = (t.y - t.up) / 64, pz = t.z / 64;
    const int64_t vx = (t.x - t.px) / 64, vy = (t.y - t.py) / 64, vz = (t.z - t.pz) / 64;
    const int64_t mx = m[0] / 64, my = m[1] / 64, mz = m[2] / 64, sp = w->speed;
    int64_t ax = px, ay = py, az = pz, k = 0;
    for (int r = 0; r < 8; ++r) {
        const int64_t d = isqrt64((uint64_t)((ax - mx) * (ax - mx) + (ay - my) * (ay - my) + (az - mz) * (az - mz)));
        k = d / sp;                                     /* whole ticks, rounded down */
        ax = px + vx * k; ay = py + vy * k; az = pz + vz * k;
    }
    if (k < 1) k = 1;
    const int64_t fuse = k * sp;
    return fuse < w->range ? (int32_t)fuse : 0;
}

int acr_gen1_stance_ok(const acr_gen1_fighter *f) {
    if (!f->weapons) return 1;
    const acr_gen1_weapon *w = &f->weapon[f->current];
    if (!w->stance || f->human_plus) return 1;
    switch (f->legs) {
    case ACR_GEN1_LEGS_TRACKS: return 1;
    case ACR_GEN1_LEGS_FOUR: return f->ac.state == ACR_GEN1_GROUND;
    default:
        return f->kneeling && f->kneel_ms >= kneel_need_ms(f);
    }
}

/* Two-legged ACs crouch when told to fire a cannon on the ground (AC state
 * 34; VS 0x80082340: fire held, not in the air or ground boosting); crouched
 * they turn at the crouch rates (legs +0x3C) and slide to a stop (the sim's
 * crouch input: velocity - 1/8 a tick, zero below 512, VS 0x8007E3E0).
 * The kneel plays out in full; once down, moving with the refire wait at 0
 * and not firing stands them up, which takes as long as the kneel took
 * (state 0x23; see ACR_GEN1_KNEEL_MS). */
static int kneel_need_ms(const acr_gen1_fighter *f) {
    const acr_gen1_root_track *k = f->def ? f->def->anim[ACR_GEN1_ANIM_KNEEL] : NULL;
    return k && k->length > 0 && k->length <= 64 ? tick_ms(k->length) : ACR_GEN1_KNEEL_MS;
}

void acr_gen1_stand_up(acr_gen1_battle *b, acr_gen1_fighter *f) {
    (void)b;
    if (!f->kneeling) return;
    const int need = kneel_need_ms(f);
    f->stand_ms = f->kneel_ms < need ? f->kneel_ms : need;
    f->kneeling = 0;
    f->kneel_ms = 0;
}

static acr_gen1_input kneel_input(acr_gen1_battle *b, acr_gen1_fighter *f, acr_gen1_input in, acr_gen1_actions a) {
    if (f->stand_ms > 0) {                          /* standing up: the controls are held */
        f->stand_ms -= b->step_ms;
        if (f->stand_ms < 0) f->stand_ms = 0;
        in.move = in.strafe = 0;
        in.boost = in.boost_tapped = 0;
        in.crouch = 1;
        return in;
    }
    const acr_gen1_weapon *w = f->weapons ? &f->weapon[f->current] : NULL;
    const int wants = w && w->stance && !f->human_plus && f->legs == ACR_GEN1_LEGS_TWO;
    if (!wants) { f->kneeling = 0; return in; }
    const int moving = in.move || in.strafe || in.boost;
    const int firing = a.fire && (!w->ammo || f->ammo[f->current]);
    if (!f->kneeling && a.fire && !in.boost && !f->ac.gb && f->ac.state == ACR_GEN1_GROUND) {   /* not in a ground boost or its slide (class 0xB0) */
        f->kneeling = 1;
        f->kneel_ms = 0;
    } else if (f->kneeling && f->kneel_ms >= kneel_need_ms(f) && moving && !firing && !f->cooldown) {
        acr_gen1_stand_up(b, f);
        in.move = in.strafe = 0;
        in.boost = in.boost_tapped = 0;
        in.crouch = 1;
        return in;
    }
    if (f->kneeling) {
        f->kneel_ms += b->step_ms;
        in.move = in.strafe = 0;
        in.boost = in.boost_tapped = 0;
        in.crouch = 1;
    }
    return in;
}

/* Modern controls' free camera and hard lock (see ACR_GEN1_MODERN_CAM_RATE).
 * Without hard lock the right stick (in.turn) spins the camera and the AC
 * turns toward the camera's heading at its turn rate. R3 hard lock pins the
 * camera on the target at any distance (it drops when the target is down);
 * the AC then turns freely on the right stick and tilts with in.look, and
 * while the pilot fires or swings the blade it turns and tilts toward the
 * target at its legs' turn rate and the normal tilt rate: that is the aim,
 * and the FCS (which follows the facing) still has to bring the target into
 * its box and lock as normal. The left stick is always taken relative to
 * the camera and turned into the AC's own eight directions. */
static acr_gen1_input modern_input(acr_gen1_battle *b, int i, acr_gen1_input in, acr_gen1_actions act, int ticks) {
    acr_gen1_fighter *f = &b->f[i];
    const int t = acr_gen1_battle_target(b, i);       /* co-op / Rogue Arena: the picked enemy */
    const acr_gen1_ac *me = &f->ac, *it = &b->f[t >= 0 ? t : i].ac;
    if (!f->look_init) { f->look_yaw = me->yaw; f->look_init = 1; }
    if (act.hard_lock) {
        f->hard_lock = (uint8_t)!f->hard_lock;
        if (f->hard_lock) {                             /* starting it: close enough (0 = anywhere) */
            const uint32_t start = b->modern.hard_lock_start ? b->modern.hard_lock_start : ACR_GEN1_MODERN_HARD_LOCK_START;
            const int64_t dx = (it->x - me->x) / 64, dz = (it->z - me->z) / 64;
            if (start && isqrt64((uint64_t)(dx * dx + dz * dz)) > start) f->hard_lock = 0;
        }
    }
    if (t < 0 || b->f[t].ap <= 0) f->hard_lock = 0;
    int32_t dead = f->def ? f->def->motion.turn_max : 16;     /* within a tick's turn: stop */
    if (dead < 16) dead = 16;
    const int8_t stick_turn = in.turn;
    if (f->hard_lock) {
        uint16_t yaw;
        int16_t pitch;
        dir_of((it->x - me->x) / 64, (it->y - me->y) / 64, (it->z - me->z) / 64, &yaw, &pitch);
        f->look_yaw = yaw;                              /* the target stays in the middle */
    } else if (in.turn) {
        f->look_yaw = (uint16_t)((f->look_yaw + in.turn * ACR_GEN1_MODERN_CAM_RATE * ticks) & 4095);
    }
    /* The stick, relative to the camera, as one of the AC's eight directions. */
    const int moving = in.move || in.strafe;
    int32_t stick_yaw = f->look_yaw;                    /* the stick's way in the world */
    if (moving) {
        static const int8_t k_move[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, k_strafe[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
        int h = 0;
        for (int k = 0; k < 8; ++k) if (k_move[k] == in.move && k_strafe[k] == in.strafe) h = k;
        stick_yaw = (f->look_yaw + h * 512) & 4095;
        const int32_t rel = (int32_t)((f->look_yaw + h * 512 - me->yaw + 256) & 4095) / 512;
        in.move = k_move[rel];
        in.strafe = k_strafe[rel];
    }
    in.turn = 0;
    if (in.crouch) return in;
    if (f->hard_lock) {
        if (act.fire || act.blade) {
            /* Firing / attacking: the AC snaps to face the target. The FCS
             * sight does not: it swings round from where the AC faced at the
             * legs' turn rate (sight_tick), so the lock has to catch up. */
            uint16_t yaw;
            int16_t pitch;
            dir_of((it->x - me->x) / 64, (it->y - CENTRE_UP - (me->y - MUZZLE_UP)) / 64, (it->z - me->z) / 64, &yaw, &pitch);
            int32_t pf = (int32_t)pitch * 256;
            if (pf > ACR_GEN1_PITCH_MAX * 256) pf = ACR_GEN1_PITCH_MAX * 256;
            if (pf < -ACR_GEN1_PITCH_MAX * 256) pf = -ACR_GEN1_PITCH_MAX * 256;
            acr_gen1_ac_set_yaw(&f->ac, yaw);
            f->ac.pitch_fine = pf;
            f->ac.pitch = (int16_t)(pf / 256);
            in.look = 0;
            if (in.move || in.strafe) {                 /* strafing: re-take the stick for the new facing */
                static const int8_t k_move[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, k_strafe[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                const int32_t rel = (int32_t)((stick_yaw - f->ac.yaw + 256) & 4095) / 512;
                in.move = k_move[rel];
                in.strafe = k_strafe[rel];
            }
        } else if (moving) {                            /* dodging: the AC turns to face its way */
            const int32_t d = wrap(stick_yaw - me->yaw);
            in.turn = (int8_t)(d > dead ? 1 : d < -dead ? -1 : 0);
        } else {
            in.turn = stick_turn;                       /* standing: the right stick turns the AC */
        }
        return in;
    }
    /* No hard lock: the AC turns toward the camera's heading at its own rate. */
    const int32_t d = wrap((int32_t)f->look_yaw - me->yaw);
    in.turn = (int8_t)(d > dead ? 1 : d < -dead ? -1 : 0);
    return in;
}

#define ACR_GEN1_FENCE_FALL 16000
/* Our own missions' fence (acr_gen1_mspec.h) holds the ACs too: one past the
 * square is put back on its edge, its speed that way stopped; the radar
 * draws the edge as the red limit line (main.c). Not the disc's. */
static void fence_axis(int32_t *v, int32_t *p, int32_t *s, int32_t *vel, int32_t lim) {
    if (*v > lim) { *v = lim; if (*vel > 0) *vel = 0; }
    else if (*v < -lim) { *v = -lim; if (*vel < 0) *vel = 0; }
    else return;
    if (*p > lim) *p = lim; else if (*p < -lim) *p = -lim;
    if (*s > lim) *s = lim; else if (*s < -lim) *s = -lim;
}
static void fighters_fence(acr_gen1_battle *b) {
    const int32_t f = b->mission.spec ? b->mission.spec->fence : 0;
    if (f <= 0) return;
    const int32_t lim = f * 64;
    for (int i = 0; i < acr_gen1_battle_fighters(b); ++i) {
        acr_gen1_ac *ac = &b->f[i].ac;
        fence_axis(&ac->x, &ac->px, &ac->sx, &ac->vx, lim);
        fence_axis(&ac->z, &ac->pz, &ac->sz, &ac->vz, lim);
        /* A fall with nothing under it (map 133's roads stand over nothing,
         * 2026-12-08): 16,000 below the map's zero the AC is lost, as if
         * destroyed, so the mission fails instead of falling forever. */
        if (ac->y > ACR_GEN1_FENCE_FALL * 64 && b->f[i].ap > 0) b->f[i].ap = 0;
    }
}

void acr_gen1_battle_step(acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]) {
    const int n = acr_gen1_battle_fighters(b);
    /* Gen 1 ticks that fall in this step, and how far the shown ACs are
     * from the tick before to the latest. */
    int ticks = 1;
    uint32_t num = 1, den = 1;
    if (b->step_rate && b->gen1_rate) {
        b->tick_phase += b->gen1_rate;
        ticks = (int)(b->tick_phase / b->step_rate);
        b->tick_phase %= b->step_rate;
        num = b->tick_phase;
        den = b->step_rate;
    }
    int64_t was[ACR_GEN1_MAX_FIGHTERS][2];   /* where each AC stood before this step (bodies_step) */
    for (int i = 0; i < n && i < ACR_GEN1_MAX_FIGHTERS; ++i) { was[i][0] = b->f[i].ac.x; was[i][1] = b->f[i].ac.z; }
    /* A spec mission's start sequence (and hold_controls) holds the fight:
     * no pilot input, no firing (0x8009105C freezes the whole fight). */
    const int frozen = acr_gen1_mspec_frozen(b);
    static const acr_gen1_actions no_act[ACR_GEN1_MAX_FIGHTERS];
    if (frozen) act = no_act;
    for (int i = 0; i < n; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        if (f->ap <= 0 || frozen) {
            /* Down: no pilot, but the game goes on, so it falls to the ground
             * where it is (it used to hang in the air). */
            const acr_gen1_input still = { 0 };
            f->stagger = 0; f->knock_x = f->knock_z = 0;
            acr_gen1_ac_advance(&f->ac, f->def, still, ticks, num, den);
            continue;
        }
        f->boost_held = (uint8_t)(in[i].boost != 0);
        acr_gen1_input use = kneel_input(b, f, in[i], act[i]);
        if (!f->modern) { use.cruise = use.quick = use.modern = 0; f->hard_lock = 0; }
        else { use = modern_input(b, i, use, act[i], ticks); use.modern = 1; }
        if (f->recover_ms) use.move = use.strafe = use.boost = use.boost_tapped = use.cruise = use.quick = 0;
        if (f->swing) use.quick = use.cruise = 0;
        if (f->swing) {                        /* the swing handler moves the AC (sim: in.swing) */
            const int k = (f->swing - 1) * 22 / 1000;
            use.swing = (uint8_t)(k > 250 ? 251 : k + 1);
            use.swing_fwd = (uint8_t)(use.move > 0);
            use.swing_air = f->air_swing;
            use.swing_boost = (uint8_t)(f->air_swing && in[i].boost);
            if (f->air_swing && f->ac.state == ACR_GEN1_AIR)
                for (int t = 0; t < ticks; ++t) air_slash_tick(b, i);
            use.move = use.strafe = use.boost = use.boost_tapped = 0;
        }
        if (f->stagger) {                      /* hit stagger: the pilot has no say */
            use.stun = 1;
            use.move = use.strafe = use.turn = 0;
            use.boost = use.boost_tapped = use.cruise = use.quick = use.crouch = 0;
        }
        f->used = use;
        acr_gen1_ac_advance(&f->ac, f->def, use, ticks, num, den);
        for (int t = 0; t < ticks; ++t) {      /* the push is in the velocity (stagger_hit) */
            if (f->stagger) --f->stagger;
            fire_tick(b, f);
        }
    }
    acr_gen1_battle_retarget_acts(b, act);
    for (int i = 0; i < n; ++i) fighter_step(b, i, act[i], ticks);
    units_step(b, ticks);
    bodies_step(b);
    ac_bodies_step(b, was);
    fighters_fence(b);
    shots_step(b, ticks);
    for (int t = 0; t < ticks; ++t) blasts_tick(b);
}

int acr_gen1_battle_out_of_area(const acr_gen1_battle *b, int i) {
    if (!b->stage || !acr_gen1_stage_has_area_rule(b->stage)) return 0;
    const acr_gen1_ac *ac = &b->f[i].ac;
    const uint8_t bits = acr_gen1_stage_area_bits(b->stage, ac->x / 64, ac->y / 64, ac->z / 64);
    /* The arena engine's end check (0x800528E4): bits 0-2 exactly 1, i.e.
     * inside box 0 (the whole level) and outside both inner boxes. Outside
     * box 0 too (below the sea, say) is not out of area. */
    if ((bits & 7) == 1) return 2;
    return (bits & 1) && (bits & ACR_GEN1_AREA_INNER) != ACR_GEN1_AREA_INNER ? 1 : 0;
}

int acr_gen1_battle_result(const acr_gen1_battle *b, int time_up) {
    /* Out of area (outside both inner boxes) loses like a knock-out; a team
     * is down when every AC in it is. */
    const int n = acr_gen1_battle_fighters(b);
    /* Armored-CoreR's own missions (acr_gen1_mission.h): the player against
     * fighter 1 only; units (P4's drones) never keep a side standing. */
    if (b->mission.own) {
        /* Co-op on one PC: both players are team 0, the opponent is mission.foe. */
        const int fo = acr_gen1_mission_foe(b);
        int p_down = 1;
        int64_t p_ap = 0;
        for (int i = 0; i < n; ++i)
            if (i != fo && acr_gen1_battle_team(b, i) == 0 && b->f[i].ap > 0 && acr_gen1_battle_out_of_area(b, i) != 2) {
                p_down = 0;
                p_ap += b->f[i].ap;
            }
        const int f_down = b->f[fo].ap <= 0 || acr_gen1_battle_out_of_area(b, fo) == 2;
        if (b->mission.own == ACR_GEN1_OWN_P4_ALTERED && b->mission.phase < 2) {
            if (p_down) return 2;
            if (b->mission.phase || !time_up) return 0;    /* the challenger comes in instead */
        } else {
            if (p_down || f_down) return p_down && f_down ? 3 : p_down ? 2 : 1;
            if (!time_up) return 0;
        }
        return p_ap > b->f[fo].ap ? 1 : b->f[fo].ap > p_ap ? 2 : 3;
    }
    /* Any number of teams (2026-12-12): seen from team 0. */
    const int w = acr_gen1_battle_winner(b, time_up);
    return w == ACR_GEN1_FIGHTING ? 0 : w == ACR_GEN1_DRAW ? 3 : w == 0 ? 1 : 2;
}

int acr_gen1_battle_winner(const acr_gen1_battle *b, int time_up) {
    const int n = acr_gen1_battle_fighters(b);
    if (b->mission.own) {   /* our own missions: two sides (acr_gen1_battle_result) */
        const int r = acr_gen1_battle_result(b, time_up);
        return r == 0 ? ACR_GEN1_FIGHTING : r == 3 ? ACR_GEN1_DRAW : r - 1;
    }
    int standing[ACR_GEN1_MAX_TEAMS] = { 0 }, members[ACR_GEN1_MAX_TEAMS] = { 0 };
    int64_t ap[ACR_GEN1_MAX_TEAMS] = { 0 };
    for (int i = 0; i < n; ++i) {
        const int t = acr_gen1_battle_team(b, i);
        ++members[t];
        if (b->f[i].ap > 0 && acr_gen1_battle_out_of_area(b, i) != 2) { ++standing[t]; ap[t] += b->f[i].ap; }
    }
    /* Missions: a unit in the fight keeps its side standing, so the
     * mission is won when every enemy target is down (ACs and units), and
     * a side of units alone still counts (no AC on it). Dormant units
     * (not active) wait for the script and don't count; a map with a script
     * (acr_gen1_mission.h) is won by its objective instead. Time-up AP stays
     * the ACs' (units keep theirs in other units). */
    for (int u = 0; u < b->units; ++u) {
        const acr_gen1_unit *un = &b->unit[u];
        if (!un->active) continue;
        const int t = un->team & 1;
        if (!t) continue;               /* units on the player's side (map 12's) fight beside it, don't keep it up */
        if (!members[t]) ++members[t];
        if (un->ap > 0 && !un->down) ++standing[t];
    }
    const int down0 = members[0] && !standing[0];
    /* A map with a script: its objective wins it (map 6: the big MT, the
     * tank AC is a bonus), whatever else stands; the player's side down
     * still loses, and so does the script's "failed" (map 12: the friendly
     * units all lost). */
    if (b->mission.map) {
        if (down0) return 1;
        return b->mission.result == ACR_GEN1_MISSION_DONE ? 0 : b->mission.result == ACR_GEN1_MISSION_FAILED ? 1
                                                                                                         : ACR_GEN1_FIGHTING;
    }
    /* Knock-out: the teams with members still standing. One left wins; none
     * left (the last ones down at once) is a draw. */
    int alive = 0, last = -1, sides = 0;
    for (int t = 0; t < ACR_GEN1_MAX_TEAMS; ++t) {
        if (!members[t]) continue;
        ++sides;
        if (standing[t]) { ++alive; last = t; }
    }
    if (sides >= 2 && alive <= 1) return alive ? last : ACR_GEN1_DRAW;
    if (sides == 1 && !alive) {   /* the only side there is down (a mission's units not in yet): it lost */
        for (int t = 0; t < ACR_GEN1_MAX_TEAMS; ++t) if (members[t]) return t ? 0 : 1;
    }
    if (!time_up) return ACR_GEN1_FIGHTING;
    /* Time up: the highest AP among the teams still standing. */
    int best = -1, tie = 0;
    for (int t = 0; t < ACR_GEN1_MAX_TEAMS; ++t) {
        if (!members[t] || !standing[t]) continue;
        if (best < 0 || ap[t] > ap[best]) { best = t; tie = 0; }
        else if (ap[t] == ap[best]) tie = 1;
    }
    return best < 0 || tie ? ACR_GEN1_DRAW : best;
}

/* ---- Units ----
 * Read from mission 6's MT (handler 0x800A3E48; docs/research/gen1-stages.md,
 * "Mission unit behaviour"); the same decision code sits in its big MT's
 * handler, so it is taken as the missions' common MT. Each tick:
 * - Target (0x8007931C): the nearest enemy, measured as 2 x the flat
 *   distance (it halves x and z before the square root and returns x 4).
 * - Decision (event routine 0x800A3A9C), when a step ends: measure > 2,500
 *   -> AHEAD; < 1,000 -> BACK; else a random number below 80 picks AHEAD
 *   (6 in 80), the six diagonals and side steps (2 each), TURN_L / TURN_R
 *   (4 each) or nothing (44): it keeps what it does.
 * - A blocked step (message 5 from the walk routines, engine 0x8007ACC4)
 *   turns the step around: 1-6, 2-8, 3-7, 4-5 (m12 0x800A2304). Ours also
 *   does it on a hit: not found on the disc (a guess; RUNNER.md audit a6).
 * - Turning (states 9 / 10, 0x800A30F4): the turn speed grows by 8 a tick
 *   up to 24 and is added to the facing.
 * - Gun (0x800A38B4 / 0x800A3714): it aims while the target is within
 *   7,000, +-1,024 of the facing and +-256 up or down; the gun turns 16 a
 *   tick (0x800136E0) and is on aim once a tick's turn reaches it. On aim
 *   with no burst running, 2,622 in 32,768 a tick a burst starts (328 of
 *   those skip the line-of-sight test 0x8007DEA4); a burst is 6 ticks, a
 *   shot on each odd one (3 shots), the muzzles taking turns.
 * - Walking (0x800A3430 -> 0x800A32AC): each step state plays a start
 *   animation, then loops its walk; from another state's walk it goes
 *   straight into the new walk; after one of two linking animations it
 *   waits for that to end. The root track moves it (0x80055138, one frame
 *   a tick, the AC's stepper; the direction fixed at each key span):
 *     state   1   2   3   4   5   6   7   8
 *     walk    2   4   6   9  11  13  15  17
 *     start   1   3   5   8  10  12  14  16
 *   Map 6's MT: walk 2 is 646 / 4 forward in 24 frames; the big MT's 2,075.
 * Stand-ins: 0x800A3194 (may it start the step?) taken as yes; it faces its
 * target at UNIT_FACE a tick while walking; a unit without a motion set
 * walks UNIT_WALK a tick (UNIT_SIDE sideways or back); a step that would
 * leave the floor counts as a blocked one. */
#define UNIT_STEP_TICKS 24
#define UNIT_WALK       16
#define UNIT_SIDE       11
#define UNIT_FACE       24
#define UNIT_GUN_TURN   16

static const uint8_t k_unit_swap[11] = { 0, 6, 8, 7, 5, 4, 1, 3, 2, 9, 10 };

static const uint8_t k_unit_walk[9]  = { 0, 2, 4, 6, 9, 11, 13, 15, 17 };
static const uint8_t k_unit_start[9] = { 0, 1, 3, 5, 8, 10, 12, 14, 16 };
static const uint8_t k_unit_link[9][2] = { { 0, 0 }, { 3, 5 }, { 1, 5 }, { 1, 3 }, { 255, 255 },
                                           { 255, 255 }, { 14, 16 }, { 12, 16 }, { 12, 14 } };

static void unit_hit_turn(acr_gen1_unit *u) {
    if (u->brain == ACR_GEN1_BRAIN_MT && u->state < 11) u->state = k_unit_swap[u->state];
}

int acr_gen1_battle_fighter_kills(const acr_gen1_battle *b, int team) {
    int n = 0;
    for (int k = 0; k < b->units; ++k) {
        const acr_gen1_unit *u = &b->unit[k];
        if (!u->down || u->quiet || (u->team & 1) == (team & 1) || u->hit_by < 0 || is_unit(u->hit_by)) continue;
        n += u->hit_by < acr_gen1_battle_fighters(b) && acr_gen1_battle_team(b, u->hit_by) == team;
    }
    return n;
}

void acr_gen1_battle_enemy_tally(const acr_gen1_battle *b, int team, int *total, int *downed) {
    int n = 0, d = 0;
    for (int k = 0; k < b->units; ++k) {
        const acr_gen1_unit *u = &b->unit[k];
        if (u->quiet || (u->team & 1) == (team & 1) || (!u->active && !u->down)) continue;
        ++n;
        d += u->down != 0;
    }
    const int nf = acr_gen1_battle_fighters(b);
    for (int i = 0; i < nf; ++i) {
        if ((acr_gen1_battle_team(b, i) & 1) == (team & 1)) continue;
        ++n;
        d += b->f[i].ap <= 0;
    }
    if (total) *total = n;
    if (downed) *downed = d;
}

int acr_gen1_battle_add_unit(acr_gen1_battle *b, const acr_gen1_unit *u) {
    if (b->units >= ACR_GEN1_MAX_UNITS) return -1;
    acr_gen1_unit *n = &b->unit[b->units];
    *n = *u;
    n->px = n->x; n->py = n->y; n->pz = n->z;
    n->state = ACR_GEN1_UNIT_IDLE;
    n->state_ticks = (uint8_t)(1 + (b->units * 7) % UNIT_STEP_TICKS);   /* +76: not all at once */
    n->burst = n->cooldown = 0;
    n->smoke_steps = n->burn_steps = n->burn_ap = 0;
    n->gun_yaw = n->gun_pitch = 0;
    n->down = 0;
    n->target = -1;
    n->hit_by = -1;
    n->turn = 0;
    n->anim = 0;
    n->anim_frame = n->span_left = 0;
    if (!n->ap_max) n->ap_max = n->ap;
    return b->units++;
}

static void unit_decide(acr_gen1_battle *b, acr_gen1_unit *u, int64_t measure) {
    static const uint8_t k_pick[36] = { 1, 1, 1, 1, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8,
                                        0, 0, 0, 0, 0, 0, 0, 0, 9, 9, 9, 9, 10, 10, 10, 10 };
    int next = -1;
    if (measure > ACR_GEN1_UNIT_FAR) next = ACR_GEN1_UNIT_AHEAD;
    else if (measure < ACR_GEN1_UNIT_NEAR) next = ACR_GEN1_UNIT_BACK;
    else {
        const int r = rnd(b) * 80 / 32768;
        if (r < 36 && k_pick[r]) next = k_pick[r];
    }
    if (next >= 0) u->state = (uint8_t)next;
    if (u->state != ACR_GEN1_UNIT_TURN_L && u->state != ACR_GEN1_UNIT_TURN_R) u->turn = 0;
    u->state_ticks = UNIT_STEP_TICKS;
}

/* Our own missions on open maps (acr_gen1_mspec.h fence): a unit that got
 * past the square is put back on its edge and stops going that way, so an
 * enemy AC knocked or boosting away can't leave the desert. Not the disc's. */
static void unit_fence(const acr_gen1_battle *b, acr_gen1_unit *u) {
    const int32_t f = b->mission.spec ? b->mission.spec->fence : 0;
    if (f <= 0) return;
    const int64_t lim = (int64_t)f * 64;
    if (u->x > lim) { u->x = (int32_t)lim; if (u->fvx > 0) u->fvx = 0; }
    if (u->x < -lim) { u->x = (int32_t)-lim; if (u->fvx < 0) u->fvx = 0; }
    if (u->z > lim) { u->z = (int32_t)lim; if (u->fvz > 0) u->fvz = 0; }
    if (u->z < -lim) { u->z = (int32_t)-lim; if (u->fvz < 0) u->fvz = 0; }
}

/* Moves it (dx, dz) world units: the stage stops it at walls (the game's
 * box move) and it won't step off its floor; either turns an MT's step
 * around (the walk routines' message 5: the move came up short, engine
 * 0x8007ACC4 -> 0x8007AE10, and the light MT's think swaps its command for
 * the opposite one on it, m12 0x800A2304). Returns 1 when it was stopped. */
static int unit_move(acr_gen1_battle *b, acr_gen1_unit *u, int32_t dx, int32_t dz) {
    int32_t step[3] = { dx, 0, dz };
    int stopped = 0;
    if (!step[0] && !step[2]) return 0;
    const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
    if (b->stage) {
        const int32_t want[3] = { step[0], step[1], step[2] };
        acr_gen1_stage_move(b->stage, pos, step, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
        const int32_t to[3] = { pos[0] + step[0], pos[1], pos[2] + step[2] };
        int32_t floor_y = 0;
        const int blocked = step[0] != want[0] || step[2] != want[2];
        const int grounded = acr_gen1_stage_floor_probe(b->stage, to, ACR_GEN1_STAGE_PROBE_HALF, u->height,
                                                        ACR_GEN1_STAGE_AC_MASK, &floor_y) &&
                             floor_y - to[1] < ACR_GEN1_STAGE_GROUNDED && floor_y >= to[1] - 1;
        if (!grounded || (blocked && !step[0] && !step[2])) { unit_hit_turn(u); return 1; }
        if (blocked) unit_hit_turn(u);
        stopped = blocked;
    }
    u->x += step[0] * 64;
    u->z += step[2] * 64;
    unit_fence(b, u);
    return stopped;
}

static void unit_walk(acr_gen1_battle *b, acr_gen1_unit *u, uint16_t way, int32_t speed) {
    unit_move(b, u, acr_gen1_sin(way) * speed / 4096, acr_gen1_cos(way) * speed / 4096);
}

static const acr_gen1_root_track *unit_track(const acr_gen1_unit *u, unsigned a) {
    return u->motion && a < ACR_GEN1_UNIT_ANIMS ? u->motion[a] : NULL;
}

static void unit_set_anim(acr_gen1_unit *u, uint8_t a) {
    u->anim = a;
    u->anim_frame = u->span_left = 0;
}

static int32_t unit_div_round(int32_t a, int32_t b) {
    return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}

/* One tick of a step state by the animations (0x800A32AC, then the root
 * motion of 0x80055138). Returns 0 when the state's walk has no track. */
static int unit_anim_walk(acr_gen1_battle *b, acr_gen1_unit *u) {
    const int st = u->state;
    const uint8_t walk = k_unit_walk[st], start = k_unit_start[st];
    if (!unit_track(u, walk)) return 0;
    const acr_gen1_root_track *cur = unit_track(u, u->anim);
    int cur_is_walk = 0;
    for (int k = 1; k <= 8; ++k) cur_is_walk |= u->anim == k_unit_walk[k];
    if (cur_is_walk) {
        if (u->anim != walk) unit_set_anim(u, walk);            /* walk to walk: straight in */
    } else if (u->anim && (u->anim == start || u->anim == k_unit_link[st][0] || u->anim == k_unit_link[st][1])) {
        if (!cur || u->anim_frame >= cur->length) unit_set_anim(u, walk);
    } else {
        unit_set_anim(u, unit_track(u, start) ? start : walk);
    }
    const acr_gen1_root_track *t = unit_track(u, u->anim);
    if (!t) return 1;
    if (!u->span_left) {
        if (u->anim_frame >= t->length) {
            if (u->anim != walk) return 1;                      /* a start that ran out: walk next tick */
            u->anim_frame = 0;
        }
        int32_t d[3];
        unsigned frames;
        if (!acr_gen1_root_span(t, u->anim_frame, d, &frames)) { ++u->anim_frame; return 1; }
        /* tracks: z negative forward, +x to its left; forward = (sin, cos), right = (cos, -sin) */
        const int32_t s = acr_gen1_sin(u->yaw), c = acr_gen1_cos(u->yaw);
        const int32_t fwd = -d[2], left = d[0];
        const int32_t wx = (int32_t)(((int64_t)fwd * s - (int64_t)left * c) / 4096);
        const int32_t wz = (int32_t)(((int64_t)fwd * c + (int64_t)left * s) / 4096);
        acr_gen1_stepper_init(&u->step[0], (int)frames, unit_div_round(wx, 4));
        acr_gen1_stepper_init(&u->step[1], (int)frames, unit_div_round(wz, 4));
        u->span_left = (uint16_t)frames;
    }
    const int32_t dx = acr_gen1_stepper_next(&u->step[0]), dz = acr_gen1_stepper_next(&u->step[1]);
    ++u->anim_frame;
    --u->span_left;
    unit_move(b, u, dx, dz);
    return 1;
}

static void unit_fire(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    acr_gen1_shot *s = free_shot(b);
    if (!s) return;
    const uint16_t yaw = (uint16_t)((u->yaw + u->gun_yaw) & 4095);
    int32_t dx, dy, dz;
    vec_of(yaw, u->gun_pitch, &dx, &dy, &dz);
    const int32_t side = (u->side & 2 ? 1 : -1) * (int32_t)u->half / 2;
    int32_t fx, fz;
    fwd_vec(u->yaw, &fx, &fz);
    const int32_t sp = per_step(b, ACR_GEN1_UNIT_SHOT);
    s->active = 1;
    s->owner = (uint8_t)ACR_GEN1_UNIT(ui);
    s->attack = u->attack;
    /* The light MT's shot (mt-7000, m12 0x800A2178): solid (hit flags 0x17)
     * when object byte +0x104 is 2, else energy (0x27: the energy defence
     * factor, engine 0x8007AE34). +0x104 is the placement's byte 0x1E
     * (engine 0x8007EC18 copies record +0x22..+0x2B there), 0 on every
     * Master of Arena light MT, so theirs are energy shots. */
    s->wave_energy = (uint8_t)(u->kind == ACR_GEN1_KIND_MT_7000 && (u->arg & 0xFF) != 2);
    s->x = u->x + side * fz / 4096 * 64 + fx * u->half / 4096 * 64;
    s->y = u->y - (int32_t)u->height * 2 / 3 * 64;
    s->z = u->z - side * fx / 4096 * 64 + fz * u->half / 4096 * 64;
    s->vx = (int32_t)((int64_t)dx * sp / 4096);
    s->vy = (int32_t)((int64_t)dy * sp / 4096);
    s->vz = (int32_t)((int64_t)dz * sp / 4096);
    u->side ^= 2;
}

void acr_gen1_battle_streak(acr_gen1_battle *b, int owner, const int32_t from[3], int at,
                            int32_t speed, int32_t reach, uint16_t attack, uint8_t impact) {
    if (owner < 0 || owner >= b->units || at < 0 || at >= acr_gen1_battle_fighters(b)) return;
    acr_gen1_shot *s = free_shot(b);
    if (!s) return;
    const acr_gen1_ac *t = &b->f[at].ac;
    const int32_t x = ACR_GX(from[0]), y = from[1], z = from[2];
    /* The game aims at the player object's position (0x801E7250), its feet
     * (object +0x0A is the feet: m1's win compares it with the floor,
     * 0x800A66A8). Stand-in: ACR aims half the AC's height higher, because
     * its hit test looks at one point only (where the shot passes closest
     * to the AC's middle line), and a shot aimed at the very feet grazes
     * past at that point. */
    uint16_t yaw;
    int16_t pitch;
    dir_of(t->x / 64 - x, t->y / 64 - ac_height(&b->f[at]) / 2 - y, t->z / 64 - z, &yaw, &pitch);
    int32_t dx, dy, dz;
    vec_of(yaw, pitch, &dx, &dy, &dz);
    const int32_t sp = per_step(b, speed);
    s->active = 1;
    s->owner = (uint8_t)ACR_GEN1_UNIT(owner);
    s->streak = 1;
    s->attack = attack;
    s->wave_impact = impact;
    s->wave_energy = 0;                                  /* hit flags 0x17: solid */
    s->wave_speed = speed;
    s->wave_range = reach;
    s->x = x * 64; s->y = y * 64; s->z = z * 64;
    s->vx = (int32_t)((int64_t)dx * sp / 4096);
    s->vy = (int32_t)((int64_t)dy * sp / 4096);
    s->vz = (int32_t)((int64_t)dz * sp / 4096);
}

/* The gun, one tick (0x800A38B4): aim, start a burst, fire its odd ticks. */
static void unit_gun_tick(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    if (u->cooldown) { --u->cooldown; return; }
    int32_t to_yaw = 0, to_pitch = 0, in_cone = 0;
    const int32_t mx = u->x / 64, my = u->y / 64 - u->height * 2 / 3, mz = u->z / 64;
    int32_t tx = 0, ty = 0, tz = 0;
    if (t) {
        tx = t->x / 64; ty = (t->y - t->up) / 64; tz = t->z / 64;
        const int64_t dx = tx - mx, dy = ty - my, dz = tz - mz;
        uint16_t yaw;
        int16_t pitch;
        dir_of(dx, dy, dz, &yaw, &pitch);
        to_yaw = wrap((int32_t)yaw - u->yaw);
        to_pitch = pitch;
        in_cone = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= ACR_GEN1_UNIT_RANGE &&
                  to_yaw >= -1024 && to_yaw <= 1024 && to_pitch >= -256 && to_pitch <= 256;
    }
    if (!in_cone) {                                      /* back to the middle */
        u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, 0, UNIT_GUN_TURN);
        u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, 0, UNIT_GUN_TURN);
        return;
    }
    const int32_t oy = u->gun_yaw, op = u->gun_pitch;
    u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, to_yaw, UNIT_GUN_TURN);
    u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, to_pitch, UNIT_GUN_TURN);
    const int32_t sy = u->gun_yaw - oy, spt = u->gun_pitch - op;
    if (sy >= UNIT_GUN_TURN || sy <= -UNIT_GUN_TURN || spt >= UNIT_GUN_TURN || spt <= -UNIT_GUN_TURN) return;   /* still turning */
    if (!u->attack) return;
    if (!u->burst) {
        if (rnd(b) >= 2622) return;
        if (rnd(b) >= 328 && b->stage) {                 /* line of sight */
            const int32_t a[3] = { mx, my, mz }, e[3] = { tx, ty, tz };
            int32_t hit_t;
            if (acr_gen1_stage_segment(b->stage, a, e, &hit_t)) return;
        }
        u->burst = 6;
        return;
    }
    if (u->burst & 1) unit_fire(b, ui);
    --u->burst;
}

static void kind_tick(acr_gen1_battle *b, int ui);
static int unit_thinks(const acr_gen1_battle *b, int ui);
static int unit_pick(const acr_gen1_battle *b, int ui, int32_t wake);

static void unit_tick(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    u->px = u->x; u->py = u->y; u->pz = u->z;
    if (u->hit_flash) --u->hit_flash;
    if (u->down) {                                       /* destroyed: the explosion, then gone */
        if (++u->down >= ACR_GEN1_UNIT_DOWN_TICKS) u->active = 0;
        return;
    }
    if (u->frozen || (u->keep && u->ap <= 0)) return;   /* its routines cleared ({"freeze"}, kept alive at 0): it stands */
    if (u->age < 0xFFFF) ++u->age;
    /* 0x8007E6A8: smoke counts down (the platform draws a puff a step);
     * a burn takes its AP straight off and goes through the unit's hit
     * routine as a solid hit (0x8007E9A8..0x8007E9F8). */
    if (u->smoke_steps) --u->smoke_steps;
    if (u->burn_steps) {
        --u->burn_steps;
        const int self = ACR_GEN1_MAX_FIGHTERS + ui;
        damage_by(b, self, self, u->burn_ap, 0);
        if (u->down) return;
    }
    if (u->brain == ACR_GEN1_BRAIN_NONE) return;
    if (u->brain >= ACR_GEN1_BRAIN_MT_SHORT) { kind_tick(b, ui); return; }
    /* Target: picked when it thinks (the light MT's think calls the picker
     * first, m12 0x800A22B8) or when it has none left; ACs and units of the
     * other side alike, shared out between team-mates (unit_pick).
     * Stand-in: a fresh pick also when the target is gone (the disc keeps
     * the stale pointer until the next think and its sight test fails). */
    {
        tview cur;
        const int have = u->target >= 0 && view_of(b, u->target, &cur) && cur.alive;
        if (!have || unit_thinks(b, ui)) u->target = (int8_t)unit_pick(b, ui, 0);
    }
    int64_t best = -1;
    {
        tview cur;
        if (u->target >= 0 && view_of(b, u->target, &cur) && cur.alive) {
            const int64_t dx = (cur.x - u->x) / 64 / 2, dz = (cur.z - u->z) / 64 / 2;
            best = (int64_t)isqrt64((uint64_t)(dx * dx + dz * dz)) * 4;
        }
    }
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv)) t = &tv;
    if (u->brain == ACR_GEN1_BRAIN_MT) {
        /* Its decision runs on the think message (event 0, one tick in 16
         * by its slot: enemy-units.md 1) while its +0x4B is 1 (m12
         * 0x800A23BC). The light MT's handler sets +0x4B to 1 when it is
         * made (m12 0x800A2694, m6 0x800A3EA0, m16 0x800A25B8) and neither
         * its own code nor the engine writes it again, so it decides every
         * 16 ticks. (Until 2026-11-30 this also waited for a 24-tick
         * "step" of ours to run out: a guess, and half as often.) */
        if (u->state_ticks) --u->state_ticks;
        if (!u->think_off && unit_thinks(b, ui)) {
            if (t) unit_decide(b, u, best);
            else { u->state = ACR_GEN1_UNIT_IDLE; u->state_ticks = UNIT_STEP_TICKS; }
        }
        static const int16_t k_way[9] = { 0, 0, -512, 512, -1024, 1024, 2048, 2048 + 512, 2048 - 512 };
        if (u->state == ACR_GEN1_UNIT_TURN_L || u->state == ACR_GEN1_UNIT_TURN_R) {
            const int32_t d = u->state == ACR_GEN1_UNIT_TURN_R ? 8 : -8;
            int32_t v = u->turn + d;
            if (v > 24) v = 24;
            if (v < -24) v = -24;
            u->turn = (int16_t)v;
            u->yaw = (uint16_t)((u->yaw + u->turn) & 4095);
            if (u->anim) unit_set_anim(u, 0);
        } else if (u->state != ACR_GEN1_UNIT_IDLE) {
            if (t) {
                uint16_t yaw;
                int16_t pitch;
                dir_of((t->x - u->x) / 64, 0, (t->z - u->z) / 64, &yaw, &pitch);
                u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, UNIT_FACE) & 4095);
            }
            if (!unit_anim_walk(b, u))
                unit_walk(b, u, (uint16_t)((u->yaw + k_way[u->state]) & 4095),
                          u->state == ACR_GEN1_UNIT_AHEAD ? UNIT_WALK : UNIT_SIDE);
        } else if (u->anim) {
            unit_set_anim(u, 0);
        }
    } else if (u->brain == ACR_GEN1_BRAIN_TURRET && t) {
        uint16_t yaw;
        int16_t pitch;
        dir_of((t->x - u->x) / 64, 0, (t->z - u->z) / 64, &yaw, &pitch);
        if (best <= 2 * ACR_GEN1_UNIT_RANGE) u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, UNIT_GUN_TURN) & 4095);
    }
    unit_gun_tick(b, ui, t);
}


/* ---- Unit kinds from mission specs ----
 * Each kind is one of the mission modules' type handlers, read in
 * ACG1PLUS docs/research/missions/moa/enemy-units.md (4a, 4b, 8a; MoA-US).
 * Shared by them all (enemy-units.md 1 and 2):
 * - A unit THINKS once every 16 ticks: the engine hands the think message
 *   to one object slot a tick, in turn (0x8007F5D8). Its target is picked
 *   then; aiming, counting down and firing run every tick. Ours: slot =
 *   the unit's number, against the battle's tick count.
 * - The target picker (0x8007931C) takes a limit that is twice the real
 *   distance and returns twice the flat distance. The numbers below are
 *   real distances (the doubled ones halved).
 * - Aim box: the target's body centre must be within `sight` (3D) and the
 *   angle box off the unit's facing; the gun turns `turn` a tick toward it
 *   (`back` to the middle without one) and is on aim once it reached it
 *   (unit_aim). Game pitch is y-down; up / down here are the game's - / + limits.
 * Shots: speed and range from the type's shot record (+4 / +6). Seeking
 * missiles use the engine's missile row (0x800986BC + 40 x type): seek
 * ticks (+0), life (+2), start speed (+0xC), top speed (+0xE, 8 more a
 * tick), turn (+0x10), cone (+0x12). */
typedef struct kind_rule {
    uint8_t  slot, type;      /* 255 = any mission / type */
    uint8_t  kind, brain;
    uint16_t wake;            /* picks a target within this (flat, real distance; 0 = any distance) */
    uint16_t sight;           /* aim box: 3D range */
    int16_t  up, down, yaw;   /* aim box: angles off the facing (4096 a turn) */
    uint8_t  turn, back;
    uint8_t  shots, gap;      /* a burst: shots, a shot every `gap` ticks */
    uint8_t  wait, wait_rand; /* after a burst: wait + rand(0..wait_rand) ticks */
    uint8_t  wait_mode;       /* WAIT_*: when the wait counts down */
    uint8_t  los_every;       /* sight line checked every n ticks (0: never) */
    uint8_t  first;           /* the wait it is made with */
    uint8_t  missile;         /* seeking missile row (0: a plain shot) */
    uint16_t speed, range;    /* plain shots: world units a tick, how far */
    uint8_t  freeze;          /* nothing runs (gun, wait) while no target is in wake range (object +0x84) */
    uint8_t  preload;         /* made with a full burst counter: the first burst starts at once */
    uint8_t  picker;          /* PICK_*: the target picker it calls */
    uint8_t  los_own;         /* a sight line stopped by the ship it stands on counts as clear (m1's cannon) */
} kind_rule;
/* Target pickers (unit_pick): the engine's (0x8007931C), or mission 1's
 * own copy (0x800A2DC0, also 0x800A34FC and 0x800A18BC; enemy-units.md 8a,
 * "Mission 1's own target picker", checked line by line in chat 4g). */
enum { PICK_ENGINE, PICK_M1 };
/* How a kind's wait (object +0x48) counts down, read per kind:
 * EVERY  one a tick, on aim or not (m5 type 2 0x800A1D40, m15 type 3 0x800A2200);
 * ON_AIM one a tick, only on aim (m2 0x800A1A38, m15 type 1 0x800A1964);
 * BOTH   one a tick, and one more on aim: twice as fast while it aims
 *        (m0 0x800A1AFC + 0x800A1BB0, m5 type 1 0x800A1900 + 0x800A1908). */
enum { WAIT_EVERY, WAIT_ON_AIM, WAIT_BOTH };
static const kind_rule k_kind_rules[] = {
    /* mt-short (m0 type 2, handler 0x800A1EA8; m9 type 1): its think picks
     * the nearest enemy at any distance (0x800A1C60: limit 0x7FFFFFFF).
     * 5 shots one every 2 ticks (counter 10, a shot on even counts), then
     * 11-18 on the wait, which counts twice as fast on aim: 5-9 aimed
     * ticks. Made with wait 10 and a full counter (0x800A1EF0). No sight
     * line, no dice; shot record 0x800A8778 (900, 4,000). Moves itself
     * (kind_mt_short). */
    { 255, 255, ACR_GEN1_KIND_MT_SHORT, ACR_GEN1_BRAIN_MT_SHORT, 0, 4000, 512, 128, 2047, 32, 32,
      5, 2, 11, 7, WAIT_BOTH, 0, 10, 0, 900, 4000, 0, 1, PICK_ENGINE, 0 },
    /* m15 type 1, the giant tank's main guns (0x800A1814): awake within
     * 7,500, sight 20,000, +-512 / +-1,024, turn 32 (16 back); one shot,
     * then 30 ticks (only on aim); made with wait 30 (0x800A1AAC); no
     * sight-line test; the shot (record 0x800A820C: class 0 sub-kind 8) is
     * seeking missile row 5. */
    { 15, 1, ACR_GEN1_KIND_CANNON, ACR_GEN1_BRAIN_CANNON, 7500, 20000, 512, 512, 1024, 32, 16,
      1, 1, 30, 0, WAIT_ON_AIM, 0, 30, 5, 0, 20000, 0, 0, PICK_ENGINE, 0 },
    /* m15 type 3, the heavy guns (0x800A200C): awake within 10,000 (asleep:
     * nothing runs, 0x800A2154), pitch -512..+384; sight line every 10
     * ticks; one shot then 120 ticks (counted every tick, 0x800A2200), made
     * with wait 120. Its shot (class 7, 0x8008C5C8) isn't decoded: a plain
     * shot at the light MT's 700 stands in, range 20,000. */
    { 15, 3, ACR_GEN1_KIND_CANNON, ACR_GEN1_BRAIN_CANNON, 10000, 20000, 512, 384, 1024, 32, 16,
      1, 1, 120, 0, WAIT_EVERY, 10, 120, 0, 700, 20000, 1, 0, PICK_ENGINE, 0 },
    /* m1 type 2 (enemy-units.md 8a): turns 16, sight line every 10 ticks,
     * 1 shot then 60 (counted every tick), wakes within 10,000 through
     * mission 1's own picker. Shot: class 7, stand-in as above. Its sight
     * line also counts as clear when what stopped it is map section 59 or
     * 60, the cruiser it stands on (0x800A31C4-0x800A3200: after a blocked
     * test it reads 0x801DFAC0, where the engine's hit routine leaves the
     * section of the polygon it hit, 0x80076674-0x80076690; read in chat
     * 4i, replacing the `guess` that this was the player's section). */
    { 1, 2, ACR_GEN1_KIND_CANNON, ACR_GEN1_BRAIN_CANNON, 10000, 20000, 512, 256, 2047, 16, 16,
      1, 1, 60, 0, WAIT_EVERY, 10, 0, 0, 700, 20000, 1, 0, PICK_M1, 1 },
    /* m1 type 3 (enemy-units.md 8a, 0x800A3988 / 0x800A3710): the launcher
     * with 6 seeking missiles a volley (muzzle pairs 0-5), one every 8
     * ticks, then 200; the first volley 200 ticks after it appears; a
     * target within 12,500 (mission 1's picker, limit 25,000). Row 4. */
    { 1, 3, ACR_GEN1_KIND_LAUNCHER, ACR_GEN1_BRAIN_LAUNCHER, 12500, 0, 0, 0, 0, 0, 0,
      6, 8, 200, 0, WAIT_EVERY, 0, 200, 4, 0, 0, 0, 0, PICK_M1, 0 },
    /* launcher (m15 type 2, 0x800A1AFC): no sight test; a target within
     * 12,500 -> 4 seeking missiles (row 4) 8 ticks apart, the muzzle pairs
     * taking turns; then 200 ticks; the first volley 200 ticks after it
     * appears. (m1 type 3: 6 a volley, the row above.) */
    { 255, 255, ACR_GEN1_KIND_LAUNCHER, ACR_GEN1_BRAIN_LAUNCHER, 12500, 0, 0, 0, 0, 0, 0,
      4, 8, 200, 0, WAIT_EVERY, 0, 200, 4, 0, 0, 0, 0, PICK_ENGINE, 0 },
    /* mt-short-b (m2 type 1; handler 0x800A1DDC, per tick 0x800A19B8):
     * target at any distance (0x800A1BA4); sight 4,000, +-1,024; 10 shots
     * one every 3 ticks (counter 30, a shot when it divides by 3), then 0-7
     * ticks; wait and burst only run on aim; made with wait 10 and a full
     * counter (0x800A1E24). Shot record 0x800A92B0 (900, 4,000). Moves in
     * kind_mt_short (closes in beyond 2,500, goal offset +-4,000). */
    { 255, 255, ACR_GEN1_KIND_MT_SHORT_B, ACR_GEN1_BRAIN_MT_SHORT, 0, 4000, 512, 128, 1024, 32, 32,
      10, 3, 0, 7, WAIT_ON_AIM, 0, 10, 0, 900, 4000, 0, 1, PICK_ENGINE, 0 },
    /* turret-burst (m5 type 1, 0x800A19D4; per tick 0x800A17D0; think
     * 0x800A1934: awake while a target is within 5,000): sight 10,000,
     * pitch -768..+256, turns 16; 5 shots one every 2 ticks, then wait 2 at
     * double speed on aim: a cycle of 12; made with wait 2 and a full
     * counter; no sight-line test. Shot record 0x800A9B64 (900; range set
     * to 10,000 before each shot). */
    { 255, 255, ACR_GEN1_KIND_TURRET_BURST, ACR_GEN1_BRAIN_CANNON, 5000, 10000, 768, 256, 2047, 16, 16,
      5, 2, 2, 0, WAIT_BOTH, 0, 2, 0, 900, 10000, 1, 1, PICK_ENGINE, 0 },
    /* turret-single (m5 type 2, 0x800A1E18; per tick 0x800A1C18): as above,
     * pitch -512..+256; sight line every 10 ticks; 1 shot, then 60 ticks
     * (counted every tick, aimed or not). Its shot record 0x800A9BA8 is
     * class 7 (0x8008C5C8, not decoded; its speed field is 0): a plain shot
     * at 900 stands in (a guess), range 10,000 as the code sets. */
    { 255, 255, ACR_GEN1_KIND_TURRET_SINGLE, ACR_GEN1_BRAIN_CANNON, 5000, 10000, 512, 256, 2047, 16, 16,
      1, 1, 60, 0, WAIT_EVERY, 10, 0, 0, 900, 10000, 1, 0, PICK_ENGINE, 0 },
    /* turret-b (m8 / m10 type 2, handler 0x800A19F0, per step 0x800A17FC,
     * think 0x800A195C in m8; enemy-units.md 8a, checked again in chat 4r):
     * its think is turret-burst's but for the picker limit, which is object
     * +0x104 = the placement's word 15 (m8 8,000, m10 5,000), so it wakes
     * within half of that (the engine's picker halves its limit, as 10,000
     * -> 5,000 above). Aim (0x800A1658): sight = the same value, pitch
     * -708..+1,024, yaw +-2,048, turning 32 (16 back). Sight line every 10
     * ticks; on aim and a clear line, 1 shot, then 30 ticks, counted every
     * tick; made with wait 20 (0x800A1A40). Shot record 0x800A81B4: word 0
     * = 2 (class 0, sub-kind 0: a plain shot), speed 700; the code writes
     * +0x104 into its range before each shot. wake / sight / range here are
     * placeholders: kind_cannon puts the placement's value in. */
    { 255, 255, ACR_GEN1_KIND_TURRET_B, ACR_GEN1_BRAIN_CANNON, 4000, 8000, 708, 1024, 2048, 32, 16,
      1, 1, 30, 0, WAIT_EVERY, 10, 20, 0, 700, 8000, 1, 0, PICK_ENGINE, 0 },
    /* heli-gun-bomb (m1 type 1, enemy-units.md 8d; per step 0x800A256C,
     * aim 0x800A2314, read in chat 4h): the gun's box is 10,000, pitch
     * 0..+320 (level to below), yaw +-512, turning 32 (and back 32); on aim
     * a shot every tick, 20 to the counter, then 2 aimed ticks; made with
     * the wait at 2 (handler 0x800A2D20). Shot record 0x800ABF50: speed 900,
     * range 10,000. Any distance (the think's picker limit is 0x7FFFFFFF),
     * mission 1's picker. Its flying and its drop: kind_heli. */
    { 1, 1, ACR_GEN1_KIND_HELI, ACR_GEN1_BRAIN_FLYER, 0, 10000, 0, 320, 512, 32, 32,
      20, 1, 2, 0, WAIT_ON_AIM, 0, 2, 0, 900, 10000, 0, 0, PICK_M1, 0 },
    /* flyer-indoor (m10 type 1 = m9 type 2; enemy-units.md 8e, read line by
     * line in chat 4s): the gun's box (0x800A2134) is 10,000, pitch and yaw
     * +-512, turning 32 (and back 32); aimed when both turns were under 32.
     * Gun mode: 5 shots one every 2 ticks, then wait 10, counted once a
     * tick and once more on aim (0x800A2674-0x800A2824); made with the wait
     * at 10. Shot record 0x800A95F0: a plain shot, speed 900, range 10,000.
     * Any distance (the think's picker limit is 0x7FFFFFFF), the engine's
     * picker. Its energy mode, its flying and its fire: kind_flyer_indoor
     * (shots / gap / wait here are the gun mode's, for reference). */
    { 255, 255, ACR_GEN1_KIND_FLYER_INDOOR, ACR_GEN1_BRAIN_FLYER, 0, 10000, 512, 512, 512, 32, 32,
      5, 2, 10, 0, WAIT_BOTH, 0, 10, 0, 900, 10000, 0, 0, PICK_ENGINE, 0 },
    /* hover-gun-shell (m4 type 1; enemy-units.md 8f, read line by line in
     * chat 4u): the gun's box (0x800A1FD4) is 4,000, pitch 0..+512 (level
     * to below), yaw +-1,024, turning 32 (and back 32); on aim a shot every
     * tick, 20 to the counter, then 2 aimed ticks; made with the wait at 2
     * (handler 0x800A294C). Shot record 0x800A96B4: a plain shot, speed 900,
     * range 4,000. Any distance (the think's picker limit is 0x7FFFFFFF),
     * the engine's picker. Its flying and its shell: kind_hover. */
    { 255, 255, ACR_GEN1_KIND_HOVER, ACR_GEN1_BRAIN_FLYER, 0, 4000, 0, 512, 1024, 32, 32,
      20, 1, 2, 0, WAIT_ON_AIM, 0, 2, 0, 900, 4000, 0, 0, PICK_ENGINE, 0 },
    /* enemy-ac (enemy-ac.md): any distance (its think's picker limit is
     * 0x7FFFFFFF, m11 0x800A4230), the engine's picker. Everything else
     * comes from its record (kind_eac); its weapons aren't played yet. */
    { 255, 255, ACR_GEN1_KIND_ENEMY_AC, ACR_GEN1_BRAIN_EAC, 0, 0, 0, 0, 0, 0, 0,
      0, 0, 0, 0, WAIT_EVERY, 0, 0, 0, 0, 0, 0, 0, PICK_ENGINE, 0 },
    /* Any other cannon: mission 15's main guns. */
    { 255, 255, ACR_GEN1_KIND_CANNON, ACR_GEN1_BRAIN_CANNON, 7500, 20000, 512, 512, 1024, 32, 16,
      1, 1, 30, 0, WAIT_ON_AIM, 0, 30, 5, 0, 20000, 0, 0, PICK_ENGINE, 0 },
};
#define KIND_RULES ((int)(sizeof k_kind_rules / sizeof k_kind_rules[0]))

/* Missile rows used (engine table 0x800986BC, MoA-US). */
typedef struct missile_row { uint8_t type; uint16_t seek, life, start, top, turn, cone; } missile_row;
static const missile_row k_missile_rows[] = {
    { 4, 120, 160, 60, 300, 90, 1024 },
    { 5, 180, 200, 30, 100, 50, 1024 },
    { 9, 50, 60, 80, 350, 110, 1024 },
    { 11, 250, 300, 30, 100, 60, 1536 },
};

static void eac_setup(acr_gen1_battle *b, int ui);

static void set_kind_disc(acr_gen1_battle *b, int ui, int slot, int kind);
/* Our mission files (spec ours_ai): every armed unit plays our own enemy AI
 * once its disc kind is set (acr_gen1_unit_set_ours; "our enemy AI"). */
void acr_gen1_unit_set_kind(acr_gen1_battle *b, int ui, int slot, int kind) {
    if (ui >= 0 && ui < b->units && b->unit[ui].acu) {   /* AC units keep their own AI ("AC units") */
        b->unit[ui].kind = (uint8_t)kind;
        acr_gen1_unit_set_acu(b, ui);
        return;
    }
    set_kind_disc(b, ui, slot, kind);
    if (ui >= 0 && ui < b->units && b->mission.spec && b->mission.spec->ours_ai && kind != ACR_GEN1_KIND_AIM_MARKER)
        acr_gen1_unit_set_ours(b, ui);
}

static void set_kind_disc(acr_gen1_battle *b, int ui, int slot, int kind) {
    if (ui < 0 || ui >= b->units) return;
    acr_gen1_unit *u = &b->unit[ui];
    u->kind = (uint8_t)kind;
    u->rule = 255;
    if (kind == ACR_GEN1_KIND_PROP) { u->brain = ACR_GEN1_BRAIN_NONE; return; }
    if (kind == ACR_GEN1_KIND_ENEMY_AC) {
        /* Played only with its record: bipeds (legs class 0, the biped
         * state 0x800A6508 in m11, chat 4o) and four legs (1 / 2, the
         * glider state, enemy-ac.md 12.3, 12.4). Class 3 (Nine-Ball) uses
         * a state routine nobody has matched yet. */
        const acr_gen1_eac *e = acr_gen1_eac_find(b->eac, b->eacs, u->type);
        if (!e || e->legs_class > 2) return;
        u->eac = e;
    }
    for (int r = 0; r < KIND_RULES; ++r) {
        const kind_rule *k = &k_kind_rules[r];
        if (k->kind != kind || (k->slot != 255 && k->slot != slot) || (k->type != 255 && k->type != u->type)) continue;
        u->rule = (uint8_t)r;
        u->brain = k->brain;
        u->timer = k->first;
        u->burst = (uint8_t)(k->preload ? k->shots * k->gap : 0);
        u->cmd = 0;
        u->speed = 0;
        u->turn = (int16_t)u->yaw;
        u->fvx = u->fvy = u->fvz = 0;
        u->goal_y = 0;
        u->shared = 20;                     /* +0x47 = 20 (0x800A2D60) */
        u->drop_on = u->drop_ticks = 0;
        if (kind == ACR_GEN1_KIND_FLYER_INDOOR) {   /* 0x800A2D64-0x800A2D80 */
            u->burst = 10;                          /* +0x47 */
            u->fl_mode = 0;                         /* +0x110: gun */
            u->fl_clock = 100;                      /* +0x114 */
        }
        if (u->eac) eac_setup(b, ui);
        return;
    }
    /* Kinds not played yet keep the brain the platform gave them. */
}

/* The unit thinks this tick (one slot of 16 a tick). */
static int unit_thinks(const acr_gen1_battle *b, int ui) { return ((b->tick_count + (uint32_t)ui) & 15) == 0; }

/* The target picker, as 0x8007931C (enemy-units.md 2): the nearest object
 * of the other side within `wake` (flat; 0 = any), shared out between
 * team-mates. Each candidate's flat half-distance is scaled by (1 +
 * team-mates already aiming at it) / (team-mates, itself included) when it
 * has at least one team-mate (0x80079424 ... 0x80079498), so a squad spreads
 * over the player and the allies. Team-mates here = units of its side that
 * are on the map (the enemy-AC player does not exist yet). The disc has no
 * sides for shots and mission 12's allies pick any object (enemy-units.md
 * 8c-ally); ACR keeps sides (owner decision 2026-12-01). */
/* Mission 1's change (0x800A2F34-0x800A2F60), after the sharing: the
 * player (object slot 0; here every AC on the player's side) counts four
 * times closer (score >> 2), unless their map section (object +0x30) is 59
 * or 60 (the cruiser): then never. */
#define PICK_M1_FAR_A 59
#define PICK_M1_FAR_B 60
/* Unit tactics (2026-12-17, see "Unit tactics" below) play in our mission
 * files unless the file says ai = "classic". */
static int tactics_on(const acr_gen1_battle *b) {
    const acr_gen1_mspec *s = b->mission.spec;
    return s && s->ours_ai && !s->ours_classic;
}
/* Focus fire (unit tactics): a candidate's score (smaller is picked) is
 * scaled down the more hurt it is, to 60% at no AP left, and halved while
 * a team-mate's call for help names it (o_focus). */
#define TAC_HURT_PULL  40
static int64_t tactics_pick_score(const acr_gen1_battle *b, const acr_gen1_unit *u, int id, int64_t score) {
    int32_t ap = 0, ap_max = 0;
    if (is_unit(id)) {
        const acr_gen1_unit *o = &b->unit[id - ACR_GEN1_MAX_FIGHTERS];
        ap = o->ap;
        ap_max = o->ap_max;
    } else {
        ap = b->f[id].ap;
        ap_max = b->f[id].ap_max;
    }
    if (ap_max > 0 && ap >= 0 && ap < ap_max)
        score = score * (100 - TAC_HURT_PULL + (int64_t)TAC_HURT_PULL * ap / ap_max) / 100;
    if (u->o_alert && u->o_focus == id + 1) score /= 2;
    return score;
}
static int unit_pick(const acr_gen1_battle *b, int ui, int32_t wake) {
    const acr_gen1_unit *u = &b->unit[ui];
    const int n = acr_gen1_battle_fighters(b);
    const int m1 = u->rule < KIND_RULES && k_kind_rules[u->rule].picker == PICK_M1;
    if (wake && b->mission.spec && b->mission.spec->foe_reach > 100)   /* our missions' enemy_reach */
        wake = (int32_t)((int64_t)wake * b->mission.spec->foe_reach / 100);
    int mates = 0;
    for (int k = 0; k < b->units; ++k)
        if (b->unit[k].active && (b->unit[k].team & 1) == (u->team & 1)) ++mates;
    int64_t best = -1;
    int pick = -1;
    for (int j = 0; j < n + b->units; ++j) {
        const int id = j < n ? j : ACR_GEN1_UNIT(j - n);
        if (id == ACR_GEN1_UNIT(ui) || team_of(b, id) == (u->team & 1)) continue;
        if (j < n && !b->f[j].def) continue;
        tview v;
        if (!view_of(b, id, &v) || !v.alive) continue;
        const int64_t dx = (v.x - u->x) / 64, dz = (v.z - u->z) / 64, d = dx * dx + dz * dz;
        if (wake && d >= (int64_t)wake * wake) continue;
        int64_t score = (int64_t)isqrt64((uint64_t)((dx / 2) * (dx / 2) + (dz / 2) * (dz / 2)));
        if (mates >= 2) {
            int on = 1;
            for (int k = 0; k < b->units; ++k)
                if (k != ui && b->unit[k].active && (b->unit[k].team & 1) == (u->team & 1) && b->unit[k].target == id) ++on;
            score = score * on / mates;
        }
        if (u->brain == ACR_GEN1_BRAIN_OURS && tactics_on(b)) score = tactics_pick_score(b, u, id, score);
        if (m1 && j < n) {
            /* +0x30 is the section of the floor under the AC (the ground
             * routine 0x8007E238), so "on the cruiser" = its deck under the
             * feet, standing or in the air up to 4,096 above it. */
            int sec = -1;
            acr_gen1_mspec_floor(b, j, NULL, &sec);
            if (sec == PICK_M1_FAR_A || sec == PICK_M1_FAR_B) continue;
            score >>= 2;
        }
        if (best < 0 || score < best) { best = score; pick = id; }
    }
    return pick;
}

/* Where a kind's shots leave (1/64 units): the front of its body, 2/3 up
 * (the muzzle joints aren't read), `side` world units to its right. */
static void unit_muzzle(const acr_gen1_unit *u, int32_t side, int32_t m[3]) {
    int32_t fx, fz;
    fwd_vec(u->yaw, &fx, &fz);
    m[0] = u->x + side * fz / 4096 * 64 + fx * u->half / 4096 * 64;
    m[1] = u->y - (int32_t)u->height * 2 / 3 * 64;
    m[2] = u->z - side * fx / 4096 * 64 + fz * u->half / 4096 * 64;
}

/* A shot or seeking missile from unit ui along its gun (yaw / pitch off
 * world), `side` muzzle offset (world units, to its right). */
static acr_gen1_shot *unit_launch(acr_gen1_battle *b, int ui, const kind_rule *k, uint16_t yaw, int16_t pitch, int32_t side) {
    acr_gen1_unit *u = &b->unit[ui];
    acr_gen1_shot *s = free_shot(b);
    if (!s) return NULL;
    int32_t dx, dy, dz, m[3];
    vec_of(yaw, pitch, &dx, &dy, &dz);
    unit_muzzle(u, side, m);
    s->active = 1;
    s->owner = (uint8_t)ACR_GEN1_UNIT(ui);
    s->attack = u->attack;
    s->wave_impact = u->impact;
    s->x = m[0]; s->y = m[1]; s->z = m[2];
    const missile_row *row = NULL;
    for (size_t r = 0; k->missile && r < sizeof k_missile_rows / sizeof k_missile_rows[0]; ++r)
        if (k_missile_rows[r].type == k->missile) row = &k_missile_rows[r];
    if (row) {
        s->missile = 1;
        s->target = u->target;
        s->yaw = yaw;
        s->pitch = pitch;
        s->flight.fuel = row->seek;
        s->flight.life = row->life;
        s->flight.thrust = 8;
        s->flight.top = row->top;
        s->flight.turn = row->turn;
        s->flight.cone = row->cone;
        s->flight.kind = 11;                 /* never gives up (as the game's rows: cone = a half turn) */
        s->vx = dx * row->start * 64 / 4096;
        s->vy = dy * row->start * 64 / 4096;
        s->vz = dz * row->start * 64 / 4096;
        return s;
    }
    const int32_t sp = per_step(b, k->speed);
    s->wave_speed = k->speed;
    s->wave_range = k->range;
    s->vx = (int32_t)((int64_t)dx * sp / 4096);
    s->vy = (int32_t)((int64_t)dy * sp / 4096);
    s->vz = (int32_t)((int64_t)dz * sp / 4096);
    return s;
}

/* The aim box and the gun's turn (see the top of this part). Returns 1 on
 * aim: the target is in the box and this tick's turn was less than a full
 * turn step on both axes, i.e. the gun reached it (m0 0x800A19E8-0x800A1A40
 * with step 32, m5 0x800A1728-0x800A177C with step 16). */
static int unit_aim(acr_gen1_battle *b, acr_gen1_unit *u, const kind_rule *k, const tview *t) {
    int in_box = 0;
    int32_t to_yaw = 0, to_pitch = 0;
    if (t) {
        int32_t m[3];
        unit_muzzle(u, 0, m);
        const int64_t dx = (t->x - m[0]) / 64, dy = (t->y - t->up - m[1]) / 64, dz = (t->z - m[2]) / 64;
        uint16_t yaw;
        int16_t pitch;
        dir_of(dx, dy, dz, &yaw, &pitch);
        to_yaw = wrap((int32_t)yaw - u->yaw);
        to_pitch = pitch;
        in_box = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= k->sight && to_yaw >= -k->yaw &&
                 to_yaw <= k->yaw && to_pitch >= -k->down && to_pitch <= k->up;
    }
    (void)b;
    if (!in_box) {
        u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, 0, k->back);
        u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, 0, k->back);
        return 0;
    }
    const int32_t oy = u->gun_yaw, op = u->gun_pitch;
    u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, to_yaw, k->turn);
    u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, to_pitch, k->turn);
    const int32_t sy = u->gun_yaw - oy, sp = u->gun_pitch - op;
    return sy > -(int32_t)k->turn && sy < k->turn && sp > -(int32_t)k->turn && sp < k->turn;
}

/* The sight line, from the muzzle (where unit_launch puts its shots: its
 * body's front, 2/3 up) to the target's middle. As the engine's test
 * 0x8007DEA4 (MoA-US FDAT 207, read in chat 4i) it is clear when nothing
 * is hit, and also when what it hits is a map section of type 0x30 (the
 * section record's word +6: the breakable structures; here an area the
 * import lists as breakable, broken or not). So a unit sees a target that
 * stands in or behind one: mission 1's aim markers sit inside the
 * submarine's hull pieces, and that is how its cannons come to fire at the
 * submarine. A kind with los_own also sees through the ship it stands on
 * (mission 1's cannon: map sections 59 and 60). */
static int unit_sees(acr_gen1_battle *b, const acr_gen1_unit *u, const kind_rule *k, const tview *t) {
    if (!b->stage || !t) return 1;
    int32_t m[3];
    unit_muzzle(u, 0, m);
    const int32_t a[3] = { m[0] / 64, m[1] / 64, m[2] / 64 };
    const int32_t e[3] = { t->x / 64, (t->y - t->up) / 64, t->z / 64 };
    int32_t hit_t;
    int area = -1;
    if (!acr_gen1_stage_segment_area(b->stage, a, e, &hit_t, &area)) return 1;
    if (area < 0) return 0;
    for (int i = 0; i < b->gim.breakables; ++i)
        if (b->gim.breakable[i].area == area) return 1;
    if (k->los_own)
        for (int i = 0; i < b->gim.ships; ++i)
            if (b->gim.ship[i].area == area &&
                (b->gim.ship[i].game_area == PICK_M1_FAR_A || b->gim.ship[i].game_area == PICK_M1_FAR_B)) return 1;
    return 0;
}

/* The gun of an mt-short or a cannon, one tick, as the per-tick routines
 * read on the disc (m0 0x800A1A94, m2 0x800A19B8, m5 0x800A17D0 /
 * 0x800A1C18, m15 0x800A1814 / 0x800A200C). Nothing happens off aim except
 * the wait of the EVERY / BOTH kinds: a burst stops while the gun is off
 * its target and goes on when it is back. On aim (and with a clear sight
 * line where the kind tests one): the wait counts; at 0 a single-shot kind
 * fires and waits again; a burst kind loads its counter (shots x gap), then
 * fires whenever the counter divides by gap and takes 1 off it, and at 0
 * sets the wait. */
static void kind_gun_tick(acr_gen1_battle *b, int ui, const kind_rule *k, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    if (k->los_every && t && (!u->los_timer || !--u->los_timer)) {
        u->los = (uint8_t)unit_sees(b, u, k, t);
        u->los_timer = k->los_every;
    }
    if (k->freeze && !t) return;                            /* asleep */
    const int aimed = unit_aim(b, u, k, t) && !(k->los_every && !u->los);
    const uint16_t yaw = (uint16_t)((u->yaw + u->gun_yaw) & 4095);
    if (aimed) {
        int done = 0;                                       /* a shot or a burst ended: the wait starts */
        if (u->timer) {
            if (k->wait_mode != WAIT_EVERY) --u->timer;
        } else if (!u->attack) {
            /* unarmed: aims, never fires */
        } else if (k->shots == 1) {
            unit_launch(b, ui, k, yaw, u->gun_pitch, 0);
            done = 1;
        } else if (!u->burst) {
            u->burst = (uint8_t)(k->shots * k->gap);
        } else {
            if (u->burst % k->gap == 0) unit_launch(b, ui, k, yaw, u->gun_pitch, 0);
            done = !--u->burst;
        }
        if (done) u->timer = (uint16_t)(k->wait + (k->wait_rand ? rnd(b) % (k->wait_rand + 1) : 0));
    }
    if (u->timer && k->wait_mode != WAIT_ON_AIM) --u->timer;
}

/* The small drones' think and movement (mt-short m0 / m9, mt-short-b m2;
 * read on the disc in missions 0 and 2, whose code and tables match):
 * - Think, once every 16 ticks (m0 0x800A1C34, m2 0x800A1B7C): the nearest
 *   enemy at any distance. Farther than `close` (m0 2,000: picker value
 *   under 4,001; m2 2,500: under 5,001) -> command 1. Else a weighted pick
 *   by the current command: weight / command byte tables at module
 *   0x800A8798 (m0) = 0x800A92D0 (m2), chosen through the jump table at
 *   module 0x800A0F30: commands 0-8 -> tables 0, 1, 3, 4, 5, 6, 2, 7, 8 in
 *   file order. Every new command also rolls a new goal offset: +-spread
 *   on x and on z (m0 0x800A1BD4: 2,000; m2 0x800A1B1C: 4,000).
 * - Goal (engine 0x8007B598 / 0x8007BA94): the target's position NOW plus
 *   that offset, so it follows the target.
 * - Movement, every tick (m0 0x800A16E4, m2 0x800A1608): the body turns 32
 *   a tick toward the goal's direction plus the command's angle (2 / 3:
 *   +-512, 4 / 5: +-1,024, 6: 2,048, 7 / 8: +-1,536) and it flies straight
 *   along its facing at 2,000 / 64 a tick; command 0: brakes 1,000 a tick.
 *   Game angles; ours are mirrored with x, which only swaps the left and
 *   right of each pair (their weights are the same).
 * - A blocked move (message 5 from the mover 0x8007CEBC -> 0x8007D128,
 *   sent when a wall stopped it): m0's think has no case for it, so the
 *   whole think runs again at once (0x800A1C34); m2 (0x800A1BB4) half the
 *   time takes command 1 with a new goal offset, else carries on.
 * - m2 only (0x800A19E4): with no floor under it it is removed at once, no
 *   explosion. The floor probe 0x8007E238 (reach 4,096 down, 0x8007ABF0)
 *   writes 0x7FFF to object +0x2C when it finds none; the per-tick routine
 *   removes the object when +0x2C is above 32,000. Removed = destroyed for
 *   the mission (0x8007EE04), so a respawning one is made again.
 * Ours: it doesn't leave its floor (the game's floor-follow 0x8007A3E4
 * isn't read), so the edge of a floor counts as a blocked move, and the
 * removal only happens where the floor itself goes. */
static const uint8_t k_short_w[9][6][2] = {
    { { 15, 1 }, { 10, 2 }, { 10, 4 }, { 10, 5 }, { 10, 3 } },
    { { 20, 1 }, { 5, 2 }, { 5, 3 } },
    { { 10, 2 }, { 15, 1 }, { 5, 4 } },
    { { 15, 1 }, { 5, 5 }, { 10, 3 } },
    { { 10, 2 }, { 5, 4 } },
    { { 10, 3 }, { 5, 5 } },
    { { 5, 6 }, { 10, 7 }, { 10, 8 } },
    { { 5, 6 }, { 10, 4 }, { 5, 7 } },
    { { 5, 6 }, { 10, 5 }, { 5, 8 } },
};
static const int16_t k_short_way[9] = { 0, 0, -512, 512, -1024, 1024, 2048, -1536, 1536 };
#define SHORT_SPEED 2000      /* 1/64 units a tick: 31 a tick */
#define SHORT_BRAKE 1000
#define SHORT_TURN  32
#define SHORT_FLOOR_REACH 4096   /* m2: the floor probe's reach (0x8007E238 -> 0x8007ABF0(obj, 0x1000)) */

static int unit_move(acr_gen1_battle *b, acr_gen1_unit *u, int32_t dx, int32_t dz);

/* A new command and its goal offset (0x800A1BD4 / 0x800A1B1C). */
static void short_command(acr_gen1_battle *b, acr_gen1_unit *u, int cmd, int spread) {
    u->cmd = (uint8_t)cmd;
    u->goal_x = (rnd(b) % (2 * spread) - spread) * 64;
    u->goal_z = (rnd(b) % (2 * spread) - spread) * 64;
}

/* The think message: target, then far -> close in, near -> the weighted pick. */
static void short_think(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    const int bk = k->kind == ACR_GEN1_KIND_MT_SHORT_B;
    const int close = bk ? 2500 : 2000, spread = bk ? 4000 : 2000;
    u->target = (int8_t)unit_pick(b, ui, k->wake);
    tview v;
    if (u->target < 0 || !view_of(b, u->target, &v)) { u->cmd = 0; return; }
    const int64_t dx = (v.x - u->x) / 64, dz = (v.z - u->z) / 64;
    if (dx * dx + dz * dz > (int64_t)close * close) { short_command(b, u, 1, spread); return; }
    const uint8_t (*w)[2] = k_short_w[u->cmd < 9 ? u->cmd : 0];
    int sum = 0;
    for (int j = 0; j < 6; ++j) sum += w[j][0];
    int r = sum ? rnd(b) % sum : 0;
    for (int j = 0; j < 6 && w[j][0]; ++j) {
        if (r < w[j][0]) { short_command(b, u, w[j][1], spread); break; }
        r -= w[j][0];
    }
}

/* Our own missions (acr_gen1_mspec.ours): a flying unit is never left under
 * the ground. The disc's flyers look for their floor only from their top
 * down (the floor probe, 4,096 below the feet), which is enough in the
 * rooms and basins they were made for; on our open maps with hills, river
 * cuts and holes in the map's floor test they flew into a slope, lost the
 * ground above their top and sank on to whatever lay under the map (owner's
 * play-test, 2026-12-09: units "phase through the ground", "stuck below the
 * ground"). Here the column is looked at from 6,000 above the unit, and one
 * that is under the highest floor found there is put back on it, its fall
 * stopped. Not the disc's (a map with a roof over open ground would put it
 * on the roof; our missions' flyers are on open maps). */
#define OURS_LOOK_UP 6000
static void ours_above_ground(const acr_gen1_battle *b, acr_gen1_unit *u) {
    if (!b->stage || !b->mission.spec || !b->mission.spec->ours) return;
    /* The probe counts a floor above where it starts as at its start, so
     * it starts half way up and reaches 1,096 below the feet. */
    const int32_t pos[3] = { u->x / 64, u->y / 64 - OURS_LOOK_UP / 2, u->z / 64 };
    int32_t fy = 0;
    if (!acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, OURS_LOOK_UP / 2, 0, &fy)) return;
    if (fy >= u->y / 64) return;                                /* on or above it */
    u->y = fy * 64;
    if (u->fvy > 0) u->fvy = 0;
}

static void kind_mt_short(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    const int bk = k->kind == ACR_GEN1_KIND_MT_SHORT_B;
    if (bk && b->stage) {                                   /* m2: no floor under it -> gone, no explosion */
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        int32_t fy = 0;
        if (!acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, u->height, ACR_GEN1_STAGE_AC_MASK, &fy) ||
            fy - pos[1] > SHORT_FLOOR_REACH) {
            u->ap = 0;
            u->active = 0;
            u->down = ACR_GEN1_UNIT_DOWN_TICKS;             /* past its explosion ... */
            u->quiet = 1;                                   /* ... and none is shown */
            return;
        }
    }
    if (unit_thinks(b, ui)) short_think(b, ui, k);
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    if (u->cmd) {
        if (t) {                                            /* the body: toward the goal, off by the command's angle */
            uint16_t yaw;
            int16_t pitch;
            dir_of((t->x + u->goal_x - u->x) / 64, 0, (t->z + u->goal_z - u->z) / 64, &yaw, &pitch);
            u->yaw = (uint16_t)(turn_toward(u->yaw, (yaw + k_short_way[u->cmd < 9 ? u->cmd : 0]) & 4095, SHORT_TURN) & 4095);
        }
        u->speed = SHORT_SPEED;
    } else if (u->speed > 0) {
        u->speed -= SHORT_BRAKE;
        if (u->speed < 0) u->speed = 0;
    }
    u->turn = (int16_t)u->yaw;                              /* the way it moves: its facing */
    if (u->speed && unit_move(b, u, acr_gen1_sin(u->yaw) * u->speed / 64 / 4096, acr_gen1_cos(u->yaw) * u->speed / 64 / 4096)) {
        if (!bk) short_think(b, ui, k);                     /* blocked: m0 thinks again */
        else if ((rnd(b) & 31) >= 16) short_command(b, u, 1, 4000);
    }
    kind_gun_tick(b, ui, k, t);
}

static void kind_cannon(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    kind_rule own;
    if (u->kind == ACR_GEN1_KIND_TURRET_B) {
        /* turret-b: object +0x104 (the placement's word 15) is its picker
         * limit, aim range and shot range (m8 0x800A1970, 0x800A18AC). With
         * 0 the game's picker finds nothing: ours would read 0 as "any". */
        if (!u->arg) return;
        own = *k;
        own.wake = (uint16_t)(u->arg / 2 ? u->arg / 2 : 1);
        own.sight = own.range = u->arg;
        k = &own;
    }
    if (unit_thinks(b, ui) || u->target < 0) u->target = (int8_t)unit_pick(b, ui, k->wake);
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    kind_gun_tick(b, ui, k, t);
}

#define LAUNCH_PITCH 768      /* stand-in: 67 degrees up */
static void kind_launcher(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    if (unit_thinks(b, ui)) u->target = (int8_t)unit_pick(b, ui, k->wake);
    tview tv;
    const int has = u->target >= 0 && view_of(b, u->target, &tv) && tv.alive;
    if (u->burst) {
        --u->burst;
        if (u->burst % k->gap == 0 && has) {
            uint16_t yaw;
            int16_t pitch;
            dir_of((tv.x - u->x) / 64, (tv.y - tv.up - u->y) / 64, (tv.z - u->z) / 64, &yaw, &pitch);
            /* Out of the pod's top, nose up: the game launches along its
             * muzzle joints (not read); a pod on a hull has to clear it. */
            const int32_t side = (u->side & 2 ? 1 : -1) * (int32_t)u->half / 2;
            u->side ^= 2;
            (void)pitch;
            unit_launch(b, ui, k, yaw, LAUNCH_PITCH, side);
        }
        if (!u->burst) u->timer = k->wait;
        return;
    }
    if (u->timer) { --u->timer; return; }
    if (has && u->attack) u->burst = (uint8_t)(k->shots * k->gap);
}

/* ---- heli-gun-bomb (mission 1's helicopter; enemy-units.md 8d) ----
 * Read on the disc (module 1, chat 4h): handler 0x800A2D20, state 0x800A20E0,
 * movement 0x800A15D8 with the step 0x800A1DAC, think 0x800A297C, per step
 * 0x800A256C, gun box 0x800A2314, drop box 0x800A24B0.
 * - Think (every 16 ticks, and once when made): mission 1's picker at any
 *   distance. 10,000 or farther: command 2. Else half the time (rand & 0x20)
 *   it keeps its command; else over 2,000 -> 2, under 500 -> 3, between ->
 *   a weighted pick by its command (tables 0x800ABF90..). Every new command
 *   rolls a goal: the target plus x, z -4,000..+3,999 and 0..1,999 above
 *   (0x800A2838).
 * - Commands: 1 hold, 2 ahead, 3 back, 4 / 5 ahead +-512, 6 / 7 +-1,024,
 *   8 / 9 +-1,536 off its heading (0x800A0EF0). Each tick (0x800A1DAC) it
 *   turns toward its goal (0x8007BBAC), adds half a unit vector (2,048
 *   64ths) that way and caps the flat speed at 3,840 (60 a tick); hold and
 *   the rest brake: the flat speed less 128 (0x80014790).
 * - Height: h = the floor under it (or the sea) - its height. h >= 2,500:
 *   it sinks (vy + 256 a tick, to 9,600). Under 2,500 it climbs (vy - 128,
 *   to -2,560), unless its goal is below it and vy is under 1,201: then it
 *   sinks while h >= 1,500. No floor at all: vy 0.
 * - Gun (kind rule above) and drop share +0x47: every shot takes 1, and
 *   every tick the target is in the drop box (4,000; 128..1,024 below;
 *   +-768) takes 1; the box finding it at 0 arms the drop (+0x110), sets
 *   50 ticks (+0x114) and the counter back to 20. Armed: no gun; it faces
 *   the target every tick and commands by distance (5,000 or more 2; under
 *   250 3; else hold); after the 50 ticks the drop: 8 bombs (row 0 of
 *   0x80097EB8), and it is disarmed.
 * Not played: its heavy-hit fall and the crash when it dies (0x800A1ACC;
 * it explodes where it is), walls (it flies through them), the rotor. */
#define HELI_FAR       10000    /* think: farther -> command 2 */
#define HELI_NEAR_OUT   2000    /* over -> 2 */
#define HELI_NEAR_IN     500    /* under -> 3 */
#define HELI_TURN         90    /* turn a tick: its chunk 12 entry's +8 (`guess` on the word: 0x8007BBAC reads object +4 -> +8) */
#define HELI_PUSH       2048    /* 64ths a tick, half of 0x80014AE8's unit vector */
#define HELI_TOP        3840
#define HELI_BRAKE       128
#define HELI_HIGH       2500
#define HELI_LOW        1500
#define HELI_DROP_ARM     50
#define HELI_BOMBS         8    /* row 0 +8 */
#define HELI_BOMB_SPEED   70    /* row 0 +0 */
#define HELI_BOMB_SPREAD 511    /* row 0 +0xA */
static const int16_t k_heli_angle[10] = { 0, 0, 0, 2048, 512, -512, 1024, -1024, 1536, -1536 };
/* Weighted picks by the current command (weights 0x800ABF90.., commands after them). */
typedef struct flyer_pick { uint8_t n, w[6], cmd[6]; } flyer_pick;
static const flyer_pick k_heli_pick[10] = {
    { 6, { 0, 15, 10, 10, 10, 10 }, { 1, 2, 4, 6, 7, 5 } }, { 6, { 0, 15, 10, 10, 10, 10 }, { 1, 2, 4, 6, 7, 5 } },
    { 4, { 0, 20, 5, 5 }, { 1, 2, 4, 5 } },   { 4, { 0, 5, 10, 10 }, { 1, 3, 8, 9 } },
    { 4, { 0, 10, 15, 5 }, { 1, 4, 2, 6 } },  { 4, { 0, 15, 5, 10 }, { 1, 2, 7, 5 } },
    { 3, { 0, 10, 5 }, { 1, 4, 6 } },         { 3, { 0, 10, 5 }, { 1, 5, 7 } },
    { 4, { 0, 5, 10, 5 }, { 1, 3, 6, 8 } },   { 4, { 0, 5, 10, 5 }, { 1, 3, 7, 9 } },
};

/* rand() x n >> 15 (0x80015138). */
static int32_t urand(acr_gen1_battle *b, int32_t n) { return (int32_t)(((int64_t)rnd(b) * n) >> 15); }

static void heli_command(acr_gen1_battle *b, acr_gen1_unit *u, int cmd) {
    u->cmd = (uint8_t)cmd;
    u->goal_x = (urand(b, 8000) - 4000) * 64;
    u->goal_z = (urand(b, 8000) - 4000) * 64;
    u->goal_y = (int16_t)-urand(b, 2000);
}

/* The think of the flying frame (m1 0x800A297C, m10 0x800A297C): far = the
 * distance beyond which it always flies at the target; between near_in and
 * near_out a weighted pick from `pick` by its command. */
static void flyer_think(acr_gen1_battle *b, int ui, int32_t far, int32_t near_out, int32_t near_in, const flyer_pick *pick) {
    acr_gen1_unit *u = &b->unit[ui];
    u->target = (int8_t)unit_pick(b, ui, 0);
    tview tv;
    int64_t d2 = 40000;                                     /* none: the picker's 10,000 x 4 */
    if (u->target >= 0 && view_of(b, u->target, &tv)) {
        const int64_t hx = (tv.x - u->x) / 64 / 2, hz = (tv.z - u->z) / 64 / 2;
        d2 = (int64_t)isqrt64((uint64_t)(hx * hx + hz * hz)) * 4;   /* twice the flat distance */
    }
    if (d2 >= 2 * far) { heli_command(b, u, 2); return; }
    if (!(rnd(b) & 0x20)) return;                           /* half the time: keeps going */
    if (d2 > 2 * near_out) { heli_command(b, u, 2); return; }
    if (d2 < 2 * near_in) { heli_command(b, u, 3); return; }
    const int c = u->cmd < 10 ? u->cmd : 0;
    int total = 0;
    for (int k = 0; k < pick[c].n; ++k) total += pick[c].w[k];
    const int r = (int)(((int64_t)rnd(b) * total) >> 15);
    int sum = 0, at = 0;
    for (int k = 0; k < pick[c].n; ++k) { sum += pick[c].w[k]; if (r < sum) { at = k; break; } }
    heli_command(b, u, pick[c].cmd[at]);
}

static void heli_think(acr_gen1_battle *b, int ui) { flyer_think(b, ui, HELI_FAR, HELI_NEAR_OUT, HELI_NEAR_IN, k_heli_pick); }

/* The drop box (0x800A24B0): the target within 4,000, 128..1,024 below the
 * level, +-768 off its heading. */
static int heli_drop_box(const acr_gen1_unit *u, const tview *t) {
    int32_t m[3];
    unit_muzzle(u, 0, m);
    const int64_t dx = (t->x - m[0]) / 64, dy = (t->y - t->up - m[1]) / 64, dz = (t->z - m[2]) / 64;
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, dy, dz, &yaw, &pitch);
    const int32_t ry = wrap((int32_t)yaw - u->yaw);
    return isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= 4000 && ry >= -768 && ry <= 768 && pitch <= -128 &&
           pitch >= -1024;
}

/* The drop (shot sub-kind 9 -> 0x8008DFD4 with row 0): 8 bombs along its
 * aim, each turned at random within the spread and tilted 256..767 down,
 * plus a quarter of its own movement (0x8008E15C-0x8008E228); attack and
 * impact its placement's second pair. Which way the spread is centred:
 * `guess` (+-255 here). */
static void heli_drop(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    for (int k = 0; k < HELI_BOMBS; ++k) {
        acr_gen1_shot *s = free_shot(b);
        if (!s) return;
        const uint16_t yaw = (uint16_t)((u->yaw + u->gun_yaw + (int32_t)(rnd(b) % (HELI_BOMB_SPREAD + 1)) - HELI_BOMB_SPREAD / 2) & 4095);
        const int16_t pitch = (int16_t)-(256 + rnd(b) % 512);
        int32_t dx, dy, dz, m[3];
        vec_of(yaw, pitch, &dx, &dy, &dz);
        unit_muzzle(u, 0, m);
        m[1] = u->y;                                        /* from its belly */
        s->active = 1;
        s->owner = (uint8_t)ACR_GEN1_UNIT(ui);
        s->attack = u->attack2;
        s->wave_impact = u->impact2;
        s->x = m[0]; s->y = m[1]; s->z = m[2];
        s->bomb = 1;
        s->bomb_vy = (int16_t)(dy * HELI_BOMB_SPEED / 4096 + u->fvy / 4 / 64);
        s->wave_speed = HELI_BOMB_SPEED;
        s->wave_range = 30000;                              /* ends on what it meets */
        s->vx = per_step(b, dx * HELI_BOMB_SPEED / 4096) + (int32_t)((int64_t)(u->fvx / 4) * rate_n(b) / rate_d(b));
        s->vz = per_step(b, dz * HELI_BOMB_SPEED / 4096) + (int32_t)((int64_t)(u->fvz / 4) * rate_n(b) / rate_d(b));
        s->vy = per_step(b, s->bomb_vy);
    }
}

/* The flat part of the flying frame's mover (m1 0x800A1F10-0x800A2094, m10
 * 0x800A1D60-0x800A1EB0, the same numbers): commands 2-9 add half a unit
 * vector (2,048 64ths) along the facing + the command's angle and cap the
 * flat speed at 3,840; anything else brakes by 128. */
static void flyer_push_top(acr_gen1_unit *u, int cmd, int32_t top) {
    if (cmd >= 2 && cmd <= 9) {
        int32_t fx, fz;
        fwd_vec((uint16_t)((u->yaw + k_heli_angle[cmd]) & 4095), &fx, &fz);
        int32_t vx = u->fvx + fx * HELI_PUSH / 4096, vz = u->fvz + fz * HELI_PUSH / 4096;
        const int64_t l2 = (int64_t)vx * vx + (int64_t)vz * vz;
        if (l2 > (int64_t)top * top) {
            const int64_t l = isqrt64((uint64_t)l2);
            vx = (int32_t)(vx * top / l); vz = (int32_t)(vz * top / l);
        }
        u->fvx = (int16_t)vx; u->fvz = (int16_t)vz;
    } else {
        int64_t l = isqrt64((uint64_t)((int64_t)u->fvx * u->fvx + (int64_t)u->fvz * u->fvz));
        int64_t n = (l > top ? top : l) - HELI_BRAKE;
        if (n <= 0 || !l) u->fvx = u->fvz = 0;
        else { u->fvx = (int16_t)(u->fvx * n / l); u->fvz = (int16_t)(u->fvz * n / l); }
    }
}

static void flyer_push(acr_gen1_unit *u, int cmd) { flyer_push_top(u, cmd, HELI_TOP); }

static void kind_heli(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->cmd || unit_thinks(b, ui)) heli_think(b, ui);
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    /* The gun's box first (0x800A257C); it turns the gun either way. */
    const int aimed = unit_aim(b, u, k, t);
    int cmd = u->cmd;
    if (u->drop_on && t) {
        const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
        const int64_t d = (int64_t)isqrt64((uint64_t)(dx * dx + dz * dz));
        cmd = d >= 5001 ? 2 : d < 250 ? 3 : 1;              /* 0x800A2114 */
        uint16_t yaw;
        int16_t pitch;
        dir_of(dx, 0, dz, &yaw, &pitch);
        u->yaw = yaw;                                       /* faces it (0x800A2674) */
    } else if (t) {
        /* turns toward its goal (0x8007BBAC) */
        uint16_t yaw;
        int16_t pitch;
        dir_of((t->x + u->goal_x - u->x) / 64, 0, (t->z + u->goal_z - u->z) / 64, &yaw, &pitch);
        u->yaw = (uint16_t)(turn_toward(u->yaw, wrap((int32_t)yaw - u->yaw) + u->yaw, HELI_TURN) & 4095);
    }
    /* Flat: push that way, or brake (0x800A1F10-0x800A2094). */
    flyer_push(u, cmd);
    /* Height (0x800A1E14-0x800A1F0C): the floor under it, the sea included. */
    int32_t fy = 0;
    int floor = 1;
    if (b->stage) {
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        floor = acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, u->height, 0, &fy);
    }
    if (!floor) u->fvy = 0;
    else {
        const int32_t h = fy - u->y / 64;
        const int below = t && t->y / 64 + u->goal_y > u->y / 64;    /* its goal below it */
        int sink;
        if (h >= HELI_HIGH) sink = 1;
        else sink = below && u->fvy < 1201 && h >= HELI_LOW;
        if (sink) u->fvy = (int16_t)(u->fvy + 256 > 9600 ? 9600 : u->fvy + 256);
        else u->fvy = (int16_t)(u->fvy - 128 < -2560 ? -2560 : u->fvy - 128);
    }
    u->px = u->x; u->py = u->y; u->pz = u->z;
    u->x += u->fvx;
    u->y += u->fvy;
    u->z += u->fvz;
    unit_fence(b, u);
    ours_above_ground(b, u);
    /* Gun and drop (0x800A26AC-0x800A2820). */
    if (u->drop_on) {
        if (!u->drop_ticks) { heli_drop(b, ui); u->drop_on = 0; }
        else --u->drop_ticks;
    } else if (aimed) {
        if (u->timer) --u->timer;
        else if (!u->shared) u->shared = 20;
        else {
            if (u->attack) unit_launch(b, ui, k, (uint16_t)((u->yaw + u->gun_yaw) & 4095), u->gun_pitch, 0);
            if (!--u->shared) u->timer = k->wait;
        }
    }
    if (!u->drop_on && t && heli_drop_box(u, t)) {
        if (!u->shared) { u->drop_on = 1; u->drop_ticks = HELI_DROP_ARM; u->shared = 20; }
        else --u->shared;
    }
}

/* ---- flyer-indoor (mission 10's type 1 = mission 9's type 2) ----
 * ACG1PLUS enemy-units.md 8e, read line by line in module 10 (chat 4s):
 * handler 0x800A2D1C, think 0x800A297C, goal 0x800A2838, mover 0x800A1BA4,
 * per step 0x800A2488, gun aim 0x800A2134, energy aim 0x800A22CC.
 * - Think: the helicopter's frame with its own distances (20,000 / 8,000 /
 *   2,000 in the picker's doubled flat distance: 10,000, 4,000, 1,000) and
 *   its own table from command 2 (tables 0x800A9610..: 2 x10, 4 x5, 5 x5).
 *   Goals and the flat push: the helicopter's (heli_command, flyer_push).
 * - Turn toward the goal: the type entry's word +8 (64 here; `guess` on the
 *   word, as HELI_TURN).
 * - Height (y down): the floor under it, or the player's height with none.
 *   Speed y +256 when its goal is below it, else -128; +256 more above
 *   floor - 384, -128 more below floor - 128; held to -1,280..9,600.
 * - Mode clock +0x114: loses 1 a tick; at 0 it is 100 again and on
 *   rand & 7 < 4 the mode flips and the counter and wait are cleared (a coin
 *   flip every 101 ticks).
 * - Energy mode: faces the player at once (0x800A25E4-0x800A263C); its aim
 *   turns the whole body and the gun's pitch 32 a tick in the same box.
 * - Fire, both modes: on aim, a wait > 0 loses 1; else an empty counter is
 *   refilled (gun 10, energy 6) with no shot; else a shot on even counts,
 *   the counter loses 1 and at 0 the wait is set (gun 10, energy 30). The
 *   wait then loses 1 more every tick. Gun: 5 shots, energy: 3.
 * - The energy shot (record 0x800A0F10) is class 2 sub-kind 6: the player's
 *   B billboard shot, row 6, speed 720, range 10,000. No player part fires
 *   model 26 and which cannon fires B row 6 is open (enemy-ac.md 12.1), so
 *   a plain unit shot at 720 / 10,000 stands in for its look.
 * Order: the per-step part (clock, facing, aim, fire), then the mover (`guess`
 * on which the engine runs first). The swing about the band is the disc's
 * (a few hundred units either way); a floor stops it (stand-in). Not played: the heavy-hit sink and the
 * explosion's fall, the running lights, sound 190, the smoke effect. */
#define FIN_FAR        10000
#define FIN_NEAR_OUT    4000
#define FIN_NEAR_IN     1000
#define FIN_TURN          64    /* type 1's entry word 2 in m10 (`guess` on the word) */
#define FIN_ABOVE_HIGH   384
#define FIN_ABOVE_LOW    128
#define FIN_CLIMB_MAX  -1280    /* 64ths a tick: 20 */
#define FIN_SINK_MAX    9600
#define FIN_CLOCK        100
#define FIN_GUN_COUNT     10
#define FIN_GUN_WAIT      10
#define FIN_EN_COUNT       6
#define FIN_EN_WAIT       30
#define FIN_EN_SPEED     720    /* record 0x800A0F10 +4 */
static const flyer_pick k_findoor_pick[10] = {
    { 6, { 0, 15, 10, 10, 10, 10 }, { 1, 2, 4, 6, 7, 5 } }, { 6, { 0, 15, 10, 10, 10, 10 }, { 1, 2, 4, 6, 7, 5 } },
    { 4, { 0, 10, 5, 5 }, { 1, 2, 4, 5 } },   { 4, { 0, 5, 10, 10 }, { 1, 3, 8, 9 } },
    { 4, { 0, 10, 15, 5 }, { 1, 4, 2, 6 } },  { 4, { 0, 15, 5, 10 }, { 1, 2, 7, 5 } },
    { 3, { 0, 10, 5 }, { 1, 4, 6 } },         { 3, { 0, 10, 5 }, { 1, 5, 7 } },
    { 4, { 0, 5, 10, 5 }, { 1, 3, 6, 8 } },   { 4, { 0, 5, 10, 5 }, { 1, 3, 7, 9 } },
};

/* The energy aim (0x800A22CC): the gun's box; the body's facing and the
 * gun's pitch turn 32 a tick; aimed when both turns were under 32. Out of
 * the box the gun goes back to straight ahead. */
static int findoor_energy_aim(acr_gen1_unit *u, const kind_rule *k, const tview *t) {
    int in_box = 0;
    int32_t to_yaw = 0, to_pitch = 0;
    if (t) {
        int32_t m[3];
        unit_muzzle(u, 0, m);
        const int64_t dx = (t->x - m[0]) / 64, dy = (t->y - t->up - m[1]) / 64, dz = (t->z - m[2]) / 64;
        uint16_t yaw;
        int16_t pitch;
        dir_of(dx, dy, dz, &yaw, &pitch);
        to_yaw = wrap((int32_t)yaw - u->yaw);
        to_pitch = pitch;
        in_box = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= k->sight && to_yaw >= -k->yaw &&
                 to_yaw <= k->yaw && to_pitch >= -k->down && to_pitch <= k->up;
    }
    if (!in_box) {
        u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, 0, k->back);
        u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, 0, k->back);
        return 0;
    }
    const int32_t op = u->gun_pitch;
    const int32_t sy = turn_toward(0, to_yaw, k->turn);
    u->yaw = (uint16_t)((u->yaw + sy) & 4095);
    u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, to_pitch, k->turn);
    const int32_t sp = u->gun_pitch - op;
    return sy > -(int32_t)k->turn && sy < k->turn && sp > -(int32_t)k->turn && sp < k->turn;
}

static void kind_flyer_indoor(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->cmd || unit_thinks(b, ui)) flyer_think(b, ui, FIN_FAR, FIN_NEAR_OUT, FIN_NEAR_IN, k_findoor_pick);
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    /* The mode clock (0x800A257C-0x800A25D0). */
    if (u->fl_clock) --u->fl_clock;
    else {
        u->fl_clock = FIN_CLOCK;
        if ((rnd(b) & 7) < 4) { u->fl_mode ^= 1; u->burst = 0; u->timer = 0; }
    }
    /* Energy mode: it faces the player (object 0) at once. */
    tview pv;
    if (u->fl_mode && view_of(b, 0, &pv) && pv.alive) {
        uint16_t yaw;
        int16_t pitch;
        dir_of((pv.x - u->x) / 64, (pv.y - u->y) / 64, (pv.z - u->z) / 64, &yaw, &pitch);
        u->yaw = yaw;
    }
    /* Aim and fire (0x800A2654-0x800A2824). */
    const int aimed = u->fl_mode ? findoor_energy_aim(u, k, t) : unit_aim(b, u, k, t);
    if (aimed) {
        if (u->timer) --u->timer;
        else if (!u->burst) u->burst = u->fl_mode ? FIN_EN_COUNT : FIN_GUN_COUNT;
        else {
            if (!(u->burst & 1) && u->attack) {
                if (u->fl_mode) {
                    kind_rule e = *k;
                    e.speed = FIN_EN_SPEED;
                    unit_launch(b, ui, &e, u->yaw, u->gun_pitch, 0);
                } else unit_launch(b, ui, k, (uint16_t)((u->yaw + u->gun_yaw) & 4095), u->gun_pitch, 0);
            }
            if (!--u->burst) u->timer = u->fl_mode ? FIN_EN_WAIT : FIN_GUN_WAIT;
        }
    }
    if (u->timer) --u->timer;
    /* The mover (0x800A1BA4): turn toward the goal, the flat push, the height. */
    if (t) {
        uint16_t yaw;
        int16_t pitch;
        dir_of((t->x + u->goal_x - u->x) / 64, 0, (t->z + u->goal_z - u->z) / 64, &yaw, &pitch);
        u->yaw = (uint16_t)(turn_toward(u->yaw, wrap((int32_t)yaw - u->yaw) + u->yaw, FIN_TURN) & 4095);
    }
    flyer_push(u, u->cmd);
    int32_t fy = 0;
    int floor = 0;
    if (b->stage) {
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        floor = acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, u->height, 0, &fy);
    }
    if (!floor) fy = view_of(b, 0, &pv) ? pv.y / 64 : 0;     /* none: the player's height (0x801E7252) */
    const int32_t y = u->y / 64;
    int32_t vy = u->fvy;
    const int below = t && t->y / 64 + u->goal_y > y;        /* its goal below it */
    vy += below ? 256 : -128;
    if (y < fy - FIN_ABOVE_HIGH) vy += 256;
    if (y > fy - FIN_ABOVE_LOW) vy -= 128;
    if (vy > FIN_SINK_MAX) vy = FIN_SINK_MAX;
    if (vy < FIN_CLIMB_MAX) vy = FIN_CLIMB_MAX;
    u->fvy = (int16_t)vy;
    u->x += u->fvx;
    u->y += u->fvy;
    u->z += u->fvz;
    unit_fence(b, u);
    ours_above_ground(b, u);
    /* The engine stops objects on the floor (it sends them message 4, the
     * landing, which this think answers); how it does so was not read: a
     * stand-in puts it back on the floor with no fall speed. */
    if (floor && u->y / 64 > fy) { u->y = fy * 64; if (u->fvy > 0) u->fvy = 0; }
}

/* ---- hover-gun-shell (mission 4's type 1, model 161) ----
 * ACG1PLUS enemy-units.md 8f, read line by line in module 4 (chat 4u):
 * handler 0x800A294C, think 0x800A25B4, mover 0x800A1B8C, per step
 * 0x800A2228, gun box 0x800A1FD4, shell box 0x800A2170. The helicopter's
 * frame (its stepper, death, hit, goal roll and pick tables are the same
 * code) with its own numbers:
 * - Think: the engine's picker at any distance; flat 5,000 or farther ->
 *   command 2; else half the time it keeps its command; over 2,500 -> 2,
 *   under 500 -> 3, between -> the helicopter's weighted pick.
 * - Mover: turns toward its goal (type 1's entry word 2 = 64; `guess` on
 *   the word, as FIN_TURN); the flat push and brake of the frame with a top
 *   speed of 7,680 (120 a tick); height: speed y = floor - y - 200 in 64ths
 *   (it closes 1/64 of the gap to 200 above the floor a tick); no floor: 0.
 * - Gun (kind rule): box 4,000, pitch 0..+512 below level, yaw +-1,024,
 *   turning 32; on aim a wait > 0 loses 1, else an empty counter (+0x47)
 *   is refilled to 20 with no shot, else a shot (speed 900, range 4,000,
 *   the placement's first pair) and at 0 the wait is 2.
 * - Shell: while not armed, every tick its target is in the shell box
 *   (10,000; pitch 0..+512; yaw +-256) takes 1 off the same counter; the
 *   box finding it at 0 arms the shell (+0x110 = 1, +0x114 = 1) and sets
 *   the counter to 20. Armed: no gun; +0x114 counts to 0, then one shell
 *   (a plain shot: speed 900, range 4,000, the placement's second pair; its
 *   own look words not drawn) and disarmed: 2 ticks after arming.
 * Order: aim, move, fire (as kind_heli; `guess` on the engine's order).
 * Not played: the heavy-hit sink and the death fall (the helicopter's
 * routines), the spray under it, sound 188, the gun pause word +0x84. */
#define HOVER_FAR       5000
#define HOVER_NEAR_OUT  2500
#define HOVER_NEAR_IN    500
#define HOVER_TURN        64    /* type 1's entry word 2 in m4 (`guess` on the word) */
#define HOVER_TOP       7680
#define HOVER_ABOVE      200
#define HOVER_SHELL_ARM    1    /* +0x114 */
#define HOVER_SHELL_SIGHT 10000
#define HOVER_SHELL_DOWN   512
#define HOVER_SHELL_YAW    256

/* The shell box (0x800A2170): the target within 10,000, level to 512
 * below, +-256 off its heading. */
static int hover_shell_box(const acr_gen1_unit *u, const tview *t) {
    int32_t m[3];
    unit_muzzle(u, 0, m);
    const int64_t dx = (t->x - m[0]) / 64, dy = (t->y - t->up - m[1]) / 64, dz = (t->z - m[2]) / 64;
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, dy, dz, &yaw, &pitch);
    const int32_t ry = wrap((int32_t)yaw - u->yaw);
    return isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= HOVER_SHELL_SIGHT && ry >= -HOVER_SHELL_YAW &&
           ry <= HOVER_SHELL_YAW && pitch <= 0 && pitch >= -HOVER_SHELL_DOWN;
}

static void kind_hover(acr_gen1_battle *b, int ui, const kind_rule *k) {
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->cmd || unit_thinks(b, ui)) flyer_think(b, ui, HOVER_FAR, HOVER_NEAR_OUT, HOVER_NEAR_IN, k_heli_pick);
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    const int aimed = unit_aim(b, u, k, t);                 /* 0x800A2238 */
    if (t) {                                                /* toward its goal (0x8007BBAC) */
        uint16_t yaw;
        int16_t pitch;
        dir_of((t->x + u->goal_x - u->x) / 64, 0, (t->z + u->goal_z - u->z) / 64, &yaw, &pitch);
        u->yaw = (uint16_t)(turn_toward(u->yaw, wrap((int32_t)yaw - u->yaw) + u->yaw, HOVER_TURN) & 4095);
    }
    flyer_push_top(u, u->cmd, HOVER_TOP);                   /* 0x800A1C3C-0x800A1DC0 */
    /* Height (0x800A1BF0-0x800A1C38): the floor under it (the sea's level
     * first, +0x2E, when there is one). */
    int32_t fy = 0;
    int floor = 1;
    if (b->stage) {
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        floor = acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, u->height, 0, &fy);
    }
    if (!floor) u->fvy = 0;
    else {
        int32_t vy = fy - u->y / 64 - HOVER_ABOVE;
        u->fvy = (int16_t)(vy > 32767 ? 32767 : vy < -32768 ? -32768 : vy);
    }
    u->px = u->x; u->py = u->y; u->pz = u->z;
    u->x += u->fvx;
    u->y += u->fvy;
    u->z += u->fvz;
    unit_fence(b, u);
    ours_above_ground(b, u);
    /* Gun and shell (0x800A22B8-0x800A244C). */
    if (!u->drop_on) {
        if (aimed) {
            if (u->timer) --u->timer;
            else if (!u->shared) u->shared = 20;
            else {
                if (u->attack) unit_launch(b, ui, k, (uint16_t)((u->yaw + u->gun_yaw) & 4095), u->gun_pitch, 0);
                if (!--u->shared) u->timer = k->wait;
            }
        }
    } else if (u->drop_ticks) --u->drop_ticks;
    else {
        if (u->attack2) {                                   /* record 0x800A96D4: the second pair */
            const uint16_t a = u->attack;
            const uint8_t im = u->impact;
            u->attack = u->attack2; u->impact = u->impact2;
            unit_launch(b, ui, k, (uint16_t)((u->yaw + u->gun_yaw) & 4095), u->gun_pitch, 0);
            u->attack = a; u->impact = im;
        }
        u->drop_on = 0;
    }
    if (!u->drop_on && t && hover_shell_box(u, t)) {
        if (!u->shared) { u->drop_on = 1; u->drop_ticks = HOVER_SHELL_ARM; u->shared = 20; }
        else --u->shared;
    }
}

/* ---- enemy-ac: a mission's enemy AC played from its record ----
 * ACG1PLUS docs/research/missions/moa/enemy-ac.md. Addresses are mission
 * 11's library (start 0x800A220C; every module has the same code at its
 * own address, enemy-ac.md 1). Read line by line for this (chats 4k, 4l):
 * the think 0x800A4214, the command issuer 0x800A3FD8 and its helpers
 * 0x800A3ECC / 0x800A3F28 / 0x800A3F80 (engine 0x8007B598 / 0x8007B684:
 * command +0x4A, goal kind +0xF4, goal point +0xFC), the goal offset
 * 0x8007B7B0, the ground mover 0x800A2640, the air mover 0x800A2914, the
 * brake 0x80014790 and the four-legs state routine 0x800A7940 (12.6).
 * - Think (message 0, every 16 ticks by slot): target at any distance,
 *   d = twice the flat distance. The mode is kept while d is under its
 *   stay distance and its time isn't up; else a weighted pick among the
 *   modes whose enter (the current one: stay) distance is above d. Near =
 *   d under the mode's split. The move set is re-picked from the near or
 *   far table once its keep time is up. Then one action by weight
 *   ("nothing" first); an action goes through the issuer. Last, the weapon
 *   wanted is re-picked once its keep time is up (it is swapped in by the
 *   per tick, below).
 * - Landing (message 4): its move set re-picked at once and an action,
 *   from the table it is in (0x800A42B0 -> 0x800A469C).
 * - Clocks are screen refreshes (60 a second, enemy-ac.md 2); ours count
 *   from the battle's ticks at the disc's full speed, 22 ticks a second
 *   (eac_now; `guess` that the game runs at full speed).
 * Four legs here (legs class 1 / 2: the glider state); bipeds (class 0):
 * "enemy-ac bipeds"; waypoints (missions 6, 9, 14, 17): "enemy-ac
 * waypoints". The weapons: below ("enemy-ac weapons"); being hit and shot
 * at (messages 1-3): "enemy-ac hits". Not played yet: message 8 (blocked
 * by a box), the blade, a biped's kneel, dust, flames and sounds. */
#define EAC_GRAVITY      256    /* air mover, falling: speed y + 256 a tick (0x800A29DC) ... */
#define EAC_FALL_MAX    9600    /* ... up to 9,600 (0x800A29EC) */
#define EAC_LEDGE         50    /* the floor this far below the feet: it falls (0x800A7A08) */
#define EAC_GOAL_DOWN 0x7FFF    /* a ground command in the air: height goal far below (0x800A4028) */
#define EAC_GOAL_ABOVE   100    /* height goal = the target's height - 100 (0x800A4168) */
#define EAC_SPREAD       500    /* a walk's goal: the target + rand(500) - 250 on x and z (0x800A403C) */
#define EAC_NEW_GOAL  0x2667    /* an air command in the air: a new height goal when rand() < this (0x800A40EC) */
#define EAC_ANIM_CROUCH 0x16    /* the jump's crouch (12.6) */
#define EAC_ANIM_LIFT   0x19    /* lift-off */
#define EAC_ANIM_FALL   0x18    /* command 0x4B */
/* `guess`: how long the crouch lasts and how hard it pushes off are the
 * crouch animation's own (0x80053FEC after it ends, x 64); with no motion
 * set for the unit, these stand in. */
#define EAC_CROUCH_TICKS   8
static const uint8_t k_eac_walk_anim[9] = { 0, 2, 4, 6, 9, 0xC, 0xF, 0x11, 0x13 };        /* helper 0x800A248C */
static const int16_t k_eac_walk_way[9] = { 0, 0, 0x200, -0x200, 0x400, -0x400, 0x800, 0x600, 0xA00 };   /* 0x800A0EF0 */
static const uint8_t k_eac_air_anim[8] = { 0x1A, 0x20, 0x21, 0x1B, 0x22, 0x23, 0x1C, 0x1D };   /* 0x41..0x48 (12.6) */
static const int16_t k_eac_air_way[8] = { 0, 0x200, -0x200, 0x800, 0x600, 0xA00, 0x400, -0x400 };   /* 0x800A0F10 */
/* Air command <-> ground command of the same way (landing table 0x800A1AD0; off a ledge 0x800A15A0). */
static const uint8_t k_eac_air_to_ground[8] = { 1, 2, 3, 6, 7, 8, 4, 5 };

/* The refresh clock (0x80079508): 60 a second; a tick is 60 / 22 of them. */
static uint16_t eac_now(const acr_gen1_battle *b) { return (uint16_t)((uint64_t)b->tick_count * 60 / 22); }
static int32_t eac_since(const acr_gen1_battle *b, uint16_t t) { return (uint16_t)(eac_now(b) - t); }

/* The weighted pick (0x800151B4): rand x sum >> 15, the first running
 * total above it; -1 when every weight is 0. */
static int eac_pick(acr_gen1_battle *b, const uint8_t *w, int n, int stride) {
    int sum = 0;
    for (int i = 0; i < n; ++i) sum += w[i * stride];
    if (!sum) return -1;
    const int r = (int)(((int64_t)rnd(b) * sum) >> 15);
    int run = 0;
    for (int i = 0; i < n; ++i) {
        run += w[i * stride];
        if (r < run) return i;
    }
    return n - 1;
}

/* The floor under it (world units, y down); 1 when there is one. No stage:
 * the open floor at 0. */
static int eac_floor(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t *fy) {
    *fy = 0;
    if (!b->stage) return 1;
    const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
    return acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, u->height, ACR_GEN1_STAGE_AC_MASK, fy);
}

static void eac_biped_state(acr_gen1_unit *u, int cmd);

/* The state routine starting a command (0x800A7940): its animation. */
static void eac_start(acr_gen1_unit *u, int cmd) {
    u->cmd = (uint8_t)cmd;
    if (u->eac_hit) return;                            /* waits in +0x4A until the hit animation ends (12.9) */
    if (u->eac->legs_class == 0) { eac_biped_state(u, cmd); return; }
    if (cmd >= 1 && cmd <= 8) unit_set_anim(u, k_eac_walk_anim[cmd]);
    else if (cmd >= 0x41 && cmd <= 0x48) unit_set_anim(u, k_eac_air_anim[cmd - 0x41]);
    else if (cmd == 0x4B) unit_set_anim(u, EAC_ANIM_FALL);
    else if (cmd == 0x40) {
        if (u->eac_air) return;                        /* the issuer never sends it in the air */
        unit_set_anim(u, EAC_ANIM_CROUCH);
        const acr_gen1_root_track *tr = unit_track(u, EAC_ANIM_CROUCH);
        u->eac_crouch = (uint8_t)(tr && tr->length ? (tr->length > 255 ? 255 : tr->length) : EAC_CROUCH_TICKS);
        if (u->eac->legs_class == 1) u->eac_crouch = 1;    /* legs class 1 skips the crouch (12.6) */
    } else if (!u->eac_air) unit_set_anim(u, 0);       /* stand and the boosts: no walk */
}

/* ---- enemy-ac bipeds (piece 5, chat 4o) ----
 * Read line by line in module 11 (the same library in every module): the
 * biped state routine 0x800A6508 (+0x42FC), its walk mover 0x800A62A8,
 * the "stop the walk" helper 0x800A63E0, the boost mover 0x800A2BFC
 * (+0x09F0), the walk -> air helper 0x800A23F4, and the engine's
 * 0x8007C290 (walk: animation + mover), 0x8007BCBC (turn toward the goal,
 * then the animation's root motion 0x80055138; at its end the state
 * routine again), 0x8007C134 (stand), 0x8007C104 (+0x46 = the state, the
 * goal +0xF4.. copied to +0xE4..: answers the "who copies" of 12.7) and the
 * landing 0x8007D2A0-0x8007D3A8.
 * - Walks 1-8 are not a glide: the walk animation moves it (its root
 *   track, as the MTs), turning toward its goal by the record's turn step.
 *   Each walk has a start animation S and a loop W (commands 1-8: S 1, 3,
 *   5, 8, 0xB, 0xE, 0x10, 0x12; W = S + 1), table 0x800A10B0 and one per
 *   walk (0x800A12B8 ...): in any loop it changes to the new loop keeping
 *   the frame; in its own start: at the end its loop, else the start again;
 *   in one of the two other starts of its group (forward 1 / 3 / 5, back
 *   0xE / 0x10 / 0x12; the side walks have none) its start, keeping the
 *   frame; else (standing, a stop, anything else) its start from frame 0.
 *   The state routine runs again at each animation end (the movers).
 * - Stand (0x00): 0x800A63E0 plays the walk's stop (7, 0xA, 0xD or 0x14)
 *   and returns 1 on every path, so the stand animation (0) follows at
 *   once; standing it doesn't turn (callback 0x8007BBFC) and the state
 *   routine runs again after two plays of the stand animation.
 * - Boosts 0x30-0x37: animations 0x30, 0x34, 0x35, 0x32, 0x33, 0x31,
 *   0x36, 0x37; the boost mover turns toward the goal and pushes record
 *   +0x1E along facing + the walk's offset (table 0x800A0F30: the same as
 *   the four legs' ground mover), the flat speed held to +0x20, with the
 *   flame and the boost sounds. +0x46 = 0xB0 (boosting).
 * - Boost brake 0x38 (the issuer's walk while boosting, 0x800A3FF8): under
 *   21 a tick on both x and z it stands; else the boost animation of the
 *   way it drifts (0x800A7548: the drift's angle against the facing, in
 *   eighths, table 0x800A1530) and the mover brakes by +0x1E a tick.
 * - Jump 0x40 while boosting: no crouch; it goes up at once as 0x41 with
 *   the air animation of its boost (table 0x800A0FD0) keeping its speed
 *   (0x800A65C4 -> 0x800A23F4). Else the crouch, as the four legs.
 * - Off a ledge (only when the record's lift isn't 0, 0x800A6594): table
 *   0x800A0FD0 turns walk and boost animations into air ones (0x41,
 *   speed: boosting kept; walking the walk animation's own motion x 128,
 *   0x80053FEC); else it falls (0x4B).
 * - Landing (engine 0x8007D310): speed y of 0x1181 or more (70 units a
 *   tick) is a hard landing 0x61, else 0x60; it is then busy (+0x36 bit
 *   0x10) and message 4 goes to the think. Busy, the state routine plays
 *   the landing with the new command as its argument: 0x60 and a walk ->
 *   that walk's loop at once; 0x60 and anything else -> animation 0x17,
 *   speed 0, then stand; 0x61 -> animation 0x24, speed 0, then stand. A
 *   command other than a walk issued meanwhile is not started.
 * - Air 0x41-0x4B, hits 0x80 / 0x81: as the four legs (the same movers).
 * Not played: the kneel for a cannon (0x22 / 0x23, a biped with a cannon
 * fires standing here), the blade (0x20 / 0x21), dust, flames, sounds.
 * `guess`: which side the offsets turn to (as the four legs); a walk
 * animation the import has no track for walks EAC_WALK_STANDIN a tick for
 * EAC_HIT_TICKS ticks; the speed it leaves a ledge with is its walk's
 * step a tick (the disc's 0x80053FEC wasn't read); the ledge check runs
 * every tick (the disc's only when the state routine runs, at each
 * animation end); a frame kept across a change past the new animation's
 * end starts it again. */
#define EAC_BOOSTING_ANIM  0x30
#define EAC_ANIM_LAND      0x17
#define EAC_ANIM_HARD_LAND 0x24
#define EAC_HARD_LANDING   0x1181   /* falling this fast or more: 0x61 (0x8007D318) */
#define EAC_BRAKE_STOP     21       /* the brake stands it under this on x and z (0x800A751C) */
#define EAC_WALK_STANDIN   16       /* `guess`: units a tick, a walk with no track (the MTs' stand-in) */
static const uint8_t k_eac_bwalk[9]  = { 0, 2, 4, 6, 9, 0xC, 0xF, 0x11, 0x13 };
static const uint8_t k_eac_bstart[9] = { 0, 1, 3, 5, 8, 0xB, 0xE, 0x10, 0x12 };
static const uint8_t k_eac_blink[9][2] = { { 0, 0 }, { 3, 5 }, { 1, 5 }, { 1, 3 }, { 0, 0 }, { 0, 0 },
                                            { 0x10, 0x12 }, { 0xE, 0x12 }, { 0xE, 0x10 } };
static const uint8_t k_eac_boost_anim[8] = { 0x30, 0x34, 0x35, 0x32, 0x33, 0x31, 0x36, 0x37 };   /* 0x800A74B4.. */
static const uint8_t k_eac_drift_anim[8] = { 0x31, 0x37, 0x33, 0x35, 0x30, 0x34, 0x32, 0x36 };   /* 0x800A1530 */

static int eac_is_bwalk(int a) {
    for (int k = 1; k <= 8; ++k) if (a == k_eac_bwalk[k]) return 1;
    return 0;
}
static int eac_is_bstep(int a) {                       /* a start or a loop */
    for (int k = 1; k <= 8; ++k) if (a == k_eac_bwalk[k] || a == k_eac_bstart[k]) return 1;
    return 0;
}
/* Walk / boost animation -> the air animation of the same way (0x800A0FD0;
 * 0x2D / 0x2E, the kneel, -> 0x18). 0: none (it falls, 0x4B). */
static uint8_t eac_biped_air_anim(int a) {
    switch (a) {
    case 1: case 2: case 0x30: return 0x1A;
    case 3: case 4: case 0x34: return 0x20;
    case 5: case 6: case 0x35: return 0x21;
    case 0xE: case 0xF: case 0x31: return 0x1B;
    case 0x10: case 0x11: case 0x36: return 0x22;
    case 0x12: case 0x13: case 0x37: return 0x23;
    case 8: case 9: case 0x32: return 0x1C;
    case 0xB: case 0xC: case 0x33: return 0x1D;
    case 0x2D: case 0x2E: return 0x18;
    default: return 0;
    }
}

static uint8_t eac_anim_ticks(const acr_gen1_unit *u, int a);

/* Another animation from its frame 0 (0x80054AC8), or at the frame the
 * current one is at (0x80054BCC); the one already playing just goes on.
 * Animations loop by themselves; "ended" (0x80054C04 / 0x80054D24) is
 * the frame back at 0, as when a mover calls the state routine at the
 * end. */
static void eac_anim(acr_gen1_unit *u, int a, int keep_frame) {
    if (u->anim == a) return;
    const uint16_t f = u->anim_frame;
    unit_set_anim(u, (uint8_t)a);
    if (keep_frame && f < eac_anim_ticks(u, a)) u->anim_frame = f;
}
static int eac_anim_done(const acr_gen1_unit *u) { return u->anim_frame == 0; }

static void eac_biped_stand(acr_gen1_unit *u) {
    eac_anim(u, 0, 0);
    u->eac_boost = 0;
    u->eac_stand_plays = 0;
}

/* The biped state routine (0x800A6508) for a command, standing on the
 * ground (the air commands and the jump are the four legs' code). */
static void eac_biped_state(acr_gen1_unit *u, int cmd) {
    if (u->eac_land) {                                 /* busy landing (+0x45 with +0x36 bit 0x10) */
        if (u->eac_land == 0x60 && cmd >= 1 && cmd <= 8) {   /* 0x800A7208: straight into the walk's loop */
            u->eac_land = 0;
            u->eac_boost = 0;
            u->fvx = u->fvz = 0;
            eac_anim(u, k_eac_bwalk[cmd], 0);
            return;
        }
        const int a = u->eac_land == 0x61 ? EAC_ANIM_HARD_LAND : EAC_ANIM_LAND;
        if (u->anim == a) {
            if (eac_anim_done(u)) { u->eac_land = 0; eac_biped_stand(u); }
            return;
        }
        eac_anim(u, a, 0);
        u->fvx = u->fvz = 0;
        return;
    }
    if (u->eac_air) {                                  /* the four legs' code (eac_start) */
        if (cmd >= 0x41 && cmd <= 0x48) unit_set_anim(u, k_eac_air_anim[cmd - 0x41]);
        else if (cmd == 0x4B) unit_set_anim(u, EAC_ANIM_FALL);
        return;
    }
    if (cmd >= 1 && cmd <= 8) {
        const int w = k_eac_bwalk[cmd], st = k_eac_bstart[cmd], a = u->anim;
        u->eac_boost = 0;
        u->fvx = u->fvz = 0;
        if (eac_is_bwalk(a)) eac_anim(u, w, 1);       /* loop to loop, keeping the frame */
        else if (a == st) eac_anim(u, eac_anim_done(u) ? w : st, 0);
        else if (a && (a == k_eac_blink[cmd][0] || a == k_eac_blink[cmd][1])) eac_anim(u, st, 1);
        else eac_anim(u, st, 0);
        return;
    }
    if (cmd >= 0x30 && cmd <= 0x37) {
        eac_anim(u, k_eac_boost_anim[cmd - 0x30], 0);
        u->eac_boost = 1;
        return;
    }
    if (cmd == 0x38) {
        if (u->fvx > -EAC_BRAKE_STOP && u->fvx < EAC_BRAKE_STOP && u->fvz > -EAC_BRAKE_STOP && u->fvz < EAC_BRAKE_STOP) {
            eac_biped_stand(u);
            return;
        }
        uint16_t way;
        int16_t pitch;
        dir_of(u->fvx, 0, u->fvz, &way, &pitch);
        /* `guess`: 0 = drifting backward, as the table's first entry (0x31) says */
        const int oct = ((wrap((int32_t)way - u->yaw) + 2048 + 0x100) >> 9) & 7;
        eac_anim(u, k_eac_drift_anim[oct], 0);
        u->eac_boost = 1;
        return;
    }
    if (cmd == 0x40) {
        if (u->eac_boost) {                            /* straight up, keeping its speed (0x800A23F4) */
            const uint8_t air = eac_biped_air_anim(u->anim);
            unit_set_anim(u, air ? air : 0x1A);
            u->eac_air = 1;
            u->eac_boost = 0;
            u->cmd = 0x41;
            return;
        }
        unit_set_anim(u, EAC_ANIM_CROUCH);             /* stop the walk (0x800A63E0), then the crouch */
        const acr_gen1_root_track *tr = unit_track(u, EAC_ANIM_CROUCH);
        u->eac_crouch = (uint8_t)(tr && tr->length ? (tr->length > 255 ? 255 : tr->length) : EAC_CROUCH_TICKS);
        return;
    }
    /* Stand, and anything else on the ground (the kneel and the blade aren't played). */
    if (u->anim != 0 || cmd == 0) eac_biped_stand(u);
}

/* The height goal (issuer 0x800A4110-0x800A416C): the target's height,
 * or its own floor with no target or when the handler set +0x107 (m14),
 * less rand(object +0x104) and 100. Neither mission 11 handler sets +0x104
 * or +0x107 (12.6): rand(0) = 0; m14's are 5,000 and 1. The target's
 * height is its object's +0x0A; ours: its feet (`guess`). */
static int32_t eac_height_goal(acr_gen1_battle *b, const acr_gen1_unit *u) {
    tview tv;
    int32_t h;
    if (!u->eac_from_floor && u->target >= 0 && view_of(b, u->target, &tv)) h = tv.y / 64;
    else eac_floor(b, u, &h);
    return h - urand(b, u->eac_fly) - EAC_GOAL_ABOVE;
}

/* A command's goal (the issuer's helpers 0x800A3ECC / 0x800A3F28 /
 * 0x800A3F80): with a waypoint (+0x12E) every command heads for that
 * point instead (kind 6, 0x8007B6FC; the point's x / y / z), else the
 * kind and point the issuer gave. Returns 1 for the waypoint. */
static int eac_goal_wp(const acr_gen1_battle *b, acr_gen1_unit *u) {
    const acr_gen1_sections *ss = b->mission.sections;
    if (u->eac_wp < 0 || !ss || !ss->point[u->eac_wp].used) return 0;
    const acr_gen1_point *pt = &ss->point[u->eac_wp];
    u->eac_goal_kind = 6;
    u->goal_x = ACR_GX((int32_t)pt->pos[0]) * 64;
    u->goal_z = (int32_t)pt->pos[2] * 64;
    u->eac_goal_y = pt->pos[1];
    return 1;
}

/* The command issuer (0x800A3FD8): an action from the dice, bent to its
 * state (enemy-ac.md 5, 12.6). */
static void eac_issue(acr_gen1_battle *b, acr_gen1_unit *u, int cmd) {
    if (cmd <= 8 && u->eac_boost) {                    /* a walk while boosting: the brake (0x800A3FF8, bipeds) */
        u->eac_goal_kind = 0;
        u->goal_x = u->goal_z = 0;
        eac_goal_wp(b, u);
        eac_start(u, 0x38);
        return;
    }
    if (cmd <= 8 || (cmd >= 0x30 && cmd <= 0x37)) {
        if (u->eac_air) {                              /* in the air: down, it lands (0x800A4018) */
            u->eac_goal_kind = 4;
            u->eac_goal_y = EAC_GOAL_DOWN;
            u->goal_x = u->goal_z = 0;
            eac_goal_wp(b, u);                         /* ... or to its waypoint (0x800A3F28) */
            eac_start(u, 0x41);
            return;
        }
        u->eac_goal_kind = 0;
        if (cmd <= 8) {                                /* beside the target (0x800A403C) */
            u->goal_x = (urand(b, EAC_SPREAD) - EAC_SPREAD / 2) * 64;
            u->goal_z = (urand(b, EAC_SPREAD) - EAC_SPREAD / 2) * 64;
        } else u->goal_x = u->goal_z = 0;              /* a boost: no point (0x8003EA48) */
        eac_goal_wp(b, u);
        eac_start(u, cmd);
        return;
    }
    if (u->anim == EAC_ANIM_CROUCH) return;            /* nothing new during the crouch (0x800A40CC) */
    if (u->eac_air && rnd(b) >= EAC_NEW_GOAL && u->eac_goal_kind == 4) { eac_start(u, cmd); return; }
    u->eac_goal_kind = 4;
    u->eac_goal_y = eac_height_goal(b, u);
    u->goal_x = u->goal_z = 0;
    eac_goal_wp(b, u);
    eac_start(u, u->eac_air ? cmd : 0x40);             /* on the ground an air command is a jump first */
}

/* ---- enemy-ac waypoints (piece 5, chat 4o; enemy-ac.md 6) ----
 * Read line by line in module 11: the goal pick 0x800A3B2C (+0x1920), the
 * next waypoint 0x800A3964, "leads to" 0x800A3788 and "hops to"
 * 0x800A3858, the think's message 9 (0x800A43F0-0x800A4520) and the per
 * tick's box test (0x800A5B20-0x800A5C18). Points are the map's 128
 * event points (52 bytes from 0x801E49D8; ACR: sections.txt, b[] = point
 * +0x22..+0x2F): class 0xF8, b[8] (+0x2A) the group, b[6] / b[7]
 * (+0x28 / +0x29) two links (0 = none), b[9] (+0x2B) the mode to use on
 * the way, b[10] (+0x2C) the goal kind, b[11] (+0x2D) 1 = keep it as the
 * goal while a waypoint leads there, b[12] / b[13] (+0x2E / +0x2F) values,
 * b[0..5] the box (pos + signed byte x 256, y from 8 lower).
 * - Each think (message 0 / 9) of an AC with a group: keep the goal if it
 *   is sticky and a waypoint is set; else the best of the group's points
 *   with a goal kind (kind 1: 256 - |AP x 256 / full AP - b[12]|; kind 3:
 *   rand(b[12], plus b[13] if it is the goal already); the first best
 *   wins). None: no goal, the normal mode rules. Inside the goal's box: no
 *   waypoint, the normal mode rules.
 * - Else a new waypoint when the goal changed, there was none, or the
 *   waypoint's map section isn't active from the AC's: among the group's
 *   points that are the goal or lead to it, the nearest (squares of the
 *   distance / 4 on all three axes), 0x40000000 added for one whose
 *   section isn't active. The mode becomes the waypoint's b[9], its clock
 *   now. Following a waypoint, the mode isn't picked.
 * - Every command then heads for the waypoint (eac_goal_wp).
 * - Inside the waypoint's box (every tick): message 9 -> the next point:
 *   its only link, or the one that is the goal, or the one fewer hops
 *   from the goal (link 1 on a tie); mode and clock as above; then the
 *   message 0 think.
 * `guess`: a point's map section is the one its position is in (the disc
 * keeps it at point +0x0E, which the import doesn't carry); with no map
 * sections (an old import) every point counts as seen; goal kinds
 * other than 1 and 3 never win (the disc scores them with a register
 * left over); the link walks stop at 128 hops (the disc's recursion has
 * no limit). */
#define EAC_WP_CLASS 0xF8
#define EAC_WP_NONE  9999                              /* hops: no way there (0x800A388C) */

static const acr_gen1_point *eac_wp_point(const acr_gen1_sections *ss, int i) {
    return ss && i > 0 && i < ACR_GEN1_POINTS && ss->point[i].used && ss->point[i].cls == EAC_WP_CLASS ? &ss->point[i] : NULL;
}

/* 0x800A3788: does point p lead to point g by its links? */
static int eac_wp_leads(const acr_gen1_sections *ss, int p, int g, int depth) {
    const acr_gen1_point *pt = p >= 0 && p < ACR_GEN1_POINTS ? &ss->point[p] : NULL;
    if (!pt || depth > 128) return 0;
    if (pt->b[6] == g || pt->b[7] == g) return 1;
    if (pt->b[6] && eac_wp_leads(ss, pt->b[6], g, depth + 1)) return 1;
    return pt->b[7] && eac_wp_leads(ss, pt->b[7], g, depth + 1);
}

/* 0x800A3858: links from p to g, counted from n. */
static int eac_wp_hops(const acr_gen1_sections *ss, int p, int g, int n) {
    const acr_gen1_point *pt = p >= 0 && p < ACR_GEN1_POINTS ? &ss->point[p] : NULL;
    if (!pt || n > 128 || (!pt->b[6] && !pt->b[7])) return EAC_WP_NONE;
    if (pt->b[6] == g || pt->b[7] == g) return n;
    const int a = pt->b[6] ? eac_wp_hops(ss, pt->b[6], g, n + 1) : EAC_WP_NONE;
    const int c = pt->b[7] ? eac_wp_hops(ss, pt->b[7], g, n + 1) : EAC_WP_NONE;
    return c < a ? c : a;
}

/* Inside a point's box (0x800A3CE4 / 0x800A5B4C): game axes. */
static int eac_wp_inside(const acr_gen1_point *pt, const int32_t gp[3]) {
    for (int k = 0; k < 3; ++k) {
        const int32_t lo = pt->pos[k] + (int8_t)pt->b[k] * 256 - (k == 1 ? 8 : 0);
        const int32_t hi = pt->pos[k] + (int8_t)pt->b[3 + k] * 256;
        if (gp[k] < lo || gp[k] > hi) return 0;
    }
    return 1;
}

static void eac_game_pos(const acr_gen1_unit *u, int32_t gp[3]) {
    gp[0] = ACR_GX(u->x / 64);
    gp[1] = u->y / 64;
    gp[2] = u->z / 64;
}

/* The waypoint's mode (b[9]) and its clock (0x800A3E14 / 0x800A447C). */
static void eac_wp_mode(acr_gen1_battle *b, acr_gen1_unit *u) {
    const acr_gen1_point *pt = eac_wp_point(b->mission.sections, u->eac_wp);
    if (!pt) return;
    u->eac_mode = pt->b[9];
    u->eac_mode_t = eac_now(b);
}

/* 0x800A3964: the nearest point of its group that is the goal or leads to it. */
static void eac_wp_next(acr_gen1_battle *b, acr_gen1_unit *u, const uint32_t *seen) {
    const acr_gen1_sections *ss = b->mission.sections;
    int32_t gp[3];
    eac_game_pos(u, gp);
    int64_t best = 0x7FFFFFFF;
    u->eac_wp = -1;
    for (int i = 0; i < ACR_GEN1_POINTS; ++i) {
        const acr_gen1_point *pt = eac_wp_point(ss, i);
        if (!pt || pt->b[8] != u->eac_wp_group) continue;
        if (i != u->eac_goal_pt && !eac_wp_leads(ss, i, u->eac_goal_pt, 0)) continue;
        int64_t d = 0;
        for (int k = 0; k < 3; ++k) {
            const int64_t a = (pt->pos[k] - gp[k]) >> 2;
            d += a * a;
        }
        if (seen) {
            const int sec = acr_gen1_section_find(ss, -1, (const int32_t[3]){ pt->pos[0], pt->pos[1], pt->pos[2] });
            if (sec >= 0 && !((seen[sec >> 5] >> (sec & 31)) & 1)) d += 0x40000000;
        }
        if (d < best) { best = d; u->eac_wp = (int16_t)i; }
    }
}

/* 0x800A3B2C: the goal and the waypoint. Returns 1 while it follows a waypoint. */
static int eac_wp_pick(acr_gen1_battle *b, acr_gen1_unit *u) {
    const acr_gen1_sections *ss = b->mission.sections;
    const int old = u->eac_goal_pt;
    const acr_gen1_point *goal = eac_wp_point(ss, old);
    if (!(goal && u->eac_wp >= 0 && goal->b[11] == 1)) {
        int best = -1, pick = -1;
        for (int i = 0; i < ACR_GEN1_POINTS; ++i) {
            const acr_gen1_point *pt = eac_wp_point(ss, i);
            if (!pt || pt->b[8] != u->eac_wp_group || !pt->b[10]) continue;
            int score;
            if (pt->b[10] == 1) {
                const int hp = u->ap_max ? (int)((int64_t)u->ap * 256 / u->ap_max) : 0;
                score = 256 - abs(hp - pt->b[12]);
            } else if (pt->b[10] == 3) score = urand(b, pt->b[12] + (i == old ? pt->b[13] : 0));
            else continue;
            if (score > best) { best = score; pick = i; }
        }
        if (pick < 0) { u->eac_goal_pt = -1; return 0; }
        u->eac_goal_pt = (int16_t)pick;
        goal = &ss->point[pick];
    }
    int32_t gp[3];
    eac_game_pos(u, gp);
    if (eac_wp_inside(goal, gp)) { u->eac_wp = -1; return 0; }
    uint32_t seen[ACR_GEN1_SECTIONS / 32];
    const int at = acr_gen1_section_find(ss, -1, gp);
    if (at >= 0) acr_gen1_sections_active(ss, at, seen);
    else memset(seen, 0xFF, sizeof seen);
    int fresh = u->eac_goal_pt != old || u->eac_wp < 0;
    if (!fresh) {
        const acr_gen1_point *w = eac_wp_point(ss, u->eac_wp);
        const int sec = w ? acr_gen1_section_find(ss, -1, (const int32_t[3]){ w->pos[0], w->pos[1], w->pos[2] }) : -1;
        fresh = !w || (sec >= 0 && !((seen[sec >> 5] >> (sec & 31)) & 1));
    }
    if (fresh) {
        eac_wp_next(b, u, seen);
        eac_wp_mode(b, u);
    }
    return 1;
}

/* Message 9 (0x800A43F0): arrived at the waypoint, on to the next point. */
static void eac_wp_arrived(acr_gen1_battle *b, acr_gen1_unit *u) {
    const acr_gen1_sections *ss = b->mission.sections;
    const acr_gen1_point *pt = eac_wp_point(ss, u->eac_wp);
    if (!pt) return;
    const int l1 = pt->b[6], l2 = pt->b[7];
    int next;
    if (!l1) next = l2 ? l2 : -1;
    else if (!l2 || l1 == u->eac_goal_pt) next = l1;
    else if (l2 == u->eac_goal_pt) next = l2;
    else next = eac_wp_hops(ss, l2, u->eac_goal_pt, 0) < eac_wp_hops(ss, l1, u->eac_goal_pt, 0) ? l2 : l1;
    u->eac_wp = (int16_t)next;
    if (next >= 0) eac_wp_mode(b, u);
}

/* The per tick's box test (0x800A5B20): inside its waypoint's box, message 9. */
static void eac_think(acr_gen1_battle *b, int ui, int msg);
static void eac_wp_tick(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    const acr_gen1_point *pt = eac_wp_point(b->mission.sections, u->eac_wp);
    if (!pt) return;
    int32_t gp[3];
    eac_game_pos(u, gp);
    if (eac_wp_inside(pt, gp)) eac_think(b, ui, 9);
}

/* The think (0x800A4214): message 0 every 16 ticks, 4 when it lands,
 * 1-3 when shot at (eac_shot_at: the target is the shooter, kept). */
static void eac_think(acr_gen1_battle *b, int ui, int msg) {
    acr_gen1_unit *u = &b->unit[ui];
    const acr_gen1_eac *e = u->eac;
    const int8_t shooter = u->target;
    u->target = (int8_t)unit_pick(b, ui, 0);
    if (msg >= 1 && msg <= 3) u->target = shooter;     /* +0x50 = the argument (0x800A42E4) */
    int32_t d = -1;                                    /* the picker's return: twice the flat distance */
    tview tv;
    if (u->target >= 0 && view_of(b, u->target, &tv)) {
        const int64_t hx = (tv.x - u->x) / 64 / 2, hz = (tv.z - u->z) / 64 / 2;
        d = (int32_t)isqrt64((uint64_t)(hx * hx + hz * hz)) * 4;
    }
    if (msg == 9) {                                    /* arrived: the next point, then as message 0 */
        eac_wp_arrived(b, u);
        msg = 0;
    }
    const int following = msg == 0 && u->eac_wp_group && b->mission.sections && eac_wp_pick(b, u);
    if (u->eac_mode >= e->modes) u->eac_mode = 0;
    if (msg == 0) {
        const acr_gen1_eac_mode *m = &e->mode[u->eac_mode];
        if (!following && !(d < m->stay && eac_since(b, u->eac_mode_t) <= m->most)) {
            uint8_t w[ACR_GEN1_EAC_MODES];
            for (int k = 0; k < e->modes; ++k)
                w[k] = (k == u->eac_mode ? d < e->mode[k].stay : d < e->mode[k].enter) ? e->mode_w[k] : 0;
            const int pick = eac_pick(b, w, e->modes, 1);
            if (pick >= 0) u->eac_mode = (uint8_t)pick;    /* the disc stores -1 as mode 255: `guess` keep it */
            u->eac_mode_t = eac_now(b);
        }
        u->eac_near = (uint8_t)(d < e->mode[u->eac_mode].split);
    }
    const acr_gen1_eac_mode *m = &e->mode[u->eac_mode];
    const uint8_t *tw = u->eac_near ? m->near_w : m->far_w;
    const uint16_t *keep = u->eac_near ? m->near_keep : m->far_keep;
    if (u->eac_set >= ACR_GEN1_EAC_SETS) u->eac_set = 0;
    if (msg != 0 || eac_since(b, u->eac_set_t) > keep[u->eac_set]) {
        const int pick = eac_pick(b, tw, e->move_sets, 1);
        if (pick >= 0) u->eac_set = (uint8_t)pick;
        u->eac_set_t = eac_now(b);
    }
    const int a = eac_pick(b, e->set[u->eac_set], e->actions + 1, 1);
    if (a > 0) eac_issue(b, u, e->action[a - 1]);
    if (e->weapons && eac_since(b, u->eac_weapon_t) > e->weapon[u->eac_weapon < 3 ? u->eac_weapon : 0].keep_seconds * 60) {
        uint8_t w[ACR_GEN1_EAC_WEAPONS];
        for (int k = 0; k < e->weapons; ++k) w[k] = e->weapon[k].weight;
        const int pick = eac_pick(b, w, e->weapons, 1);
        if (pick >= 0) u->eac_weapon = (uint8_t)pick;
        u->eac_weapon_t = eac_now(b);
    }
}

/* The common set-up (0x800A620C): mode and move set 0, the clocks now,
 * one think and the state routine with the current command. */
static void eac_setup(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    u->brain = ACR_GEN1_BRAIN_EAC;
    u->eac_mode = u->eac_set = u->eac_weapon = 0;
    u->eac_near = u->eac_air = u->eac_crouch = 0;
    u->eac_goal_kind = 0;
    u->eac_goal_y = 0;
    u->goal_x = u->goal_z = 0;
    u->eac_mode_t = u->eac_set_t = u->eac_weapon_t = eac_now(b);
    u->eac_held = 0;
    u->eac_shots = u->eac_wait = u->eac_lock_t = u->eac_locks = u->eac_fire_t = 0;
    u->eac_aim_yaw = u->eac_aim_pitch = 0;
    u->eac_hit = u->eac_hit_t = u->eac_stun = 0;
    u->eac_boost = u->eac_land = 0;
    u->eac_wp_group = u->eac_from_floor = 0;            /* the handler sets them after the set-up */
    u->eac_fly = 0;
    u->eac_goal_pt = u->eac_wp = -1;
    u->fvx = u->fvy = u->fvz = 0;
    eac_start(u, 0);
    eac_think(b, ui, 0);
}

/* Turn toward the goal (0x8007BBAC with the goal offset 0x8007B7B0): the
 * target plus the goal's x / z, by the record's turn step. */
static void eac_turn(const acr_gen1_battle *b, acr_gen1_unit *u) {
    tview tv;
    int64_t dx, dz;
    if (u->eac_goal_kind == 6) { dx = (u->goal_x - u->x) / 64; dz = (u->goal_z - u->z) / 64; }   /* a waypoint */
    else {
        if (u->target < 0 || !view_of(b, u->target, &tv)) return;
        dx = (tv.x + u->goal_x - u->x) / 64;
        dz = (tv.z + u->goal_z - u->z) / 64;
    }
    if (!dx && !dz) return;
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, 0, dz, &yaw, &pitch);
    u->yaw = (uint16_t)(turn_toward(u->yaw, wrap((int32_t)yaw - u->yaw) + u->yaw, u->eac->turn_step) & 4095);
}

/* Push along facing + `way` by `accel`, flat speed held to `top`
 * (0x800A269C-0x800A2778); or brake by `brake` (0x80014790). */
static void eac_push(acr_gen1_unit *u, int way, int32_t accel, int32_t top) {
    int32_t fx, fz;
    fwd_vec((uint16_t)((u->yaw + way) & 4095), &fx, &fz);
    int32_t vx = u->fvx + fx * accel / 4096, vz = u->fvz + fz * accel / 4096;
    const int64_t l = isqrt64((uint64_t)((int64_t)vx * vx + (int64_t)vz * vz));
    if (l > top) { vx = (int32_t)(vx * top / l); vz = (int32_t)(vz * top / l); }
    u->fvx = (int16_t)vx; u->fvz = (int16_t)vz;
}
static void eac_brake(acr_gen1_unit *u, int32_t step, int32_t top) {
    const int64_t l = isqrt64((uint64_t)((int64_t)u->fvx * u->fvx + (int64_t)u->fvz * u->fvz));
    const int64_t n = (l > top ? top : l) - step;
    if (n <= 0 || !l) u->fvx = u->fvz = 0;
    else { u->fvx = (int16_t)(u->fvx * n / l); u->fvz = (int16_t)(u->fvz * n / l); }
}

/* Lands (the engine's landing, then command 0x60 in the state routine and
 * message 4): on as the ground command of the same way, then a new move
 * set and an action. Which comes first on the disc: `guess`. */
static void eac_land(acr_gen1_battle *b, int ui, int32_t fy) {
    acr_gen1_unit *u = &b->unit[ui];
    u->y = fy * 64;
    if (u->eac->legs_class == 0) {
        /* A biped (0x8007D310): busy with a landing, hard when it fell
         * fast; message 4 (its think may issue a command, which the
         * landing takes as its argument); else the landing with the
         * command it has. */
        u->eac_land = (uint8_t)(u->fvy >= EAC_HARD_LANDING ? 0x61 : 0x60);
        u->fvy = 0;
        u->eac_air = 0;
        u->eac_boost = 0;
        u->eac_hit = u->eac_hit_t = u->eac_stun = 0;
        eac_think(b, ui, 4);
        if (u->eac_land && u->anim != EAC_ANIM_LAND && u->anim != EAC_ANIM_HARD_LAND) eac_biped_state(u, u->cmd);
        return;
    }
    u->fvy = 0;
    u->eac_air = 0;
    u->eac_hit = u->eac_hit_t = u->eac_stun = 0;      /* a hit animation in the air: goes on standing (0x60) */
    int cmd = 0;
    for (int k = 0; k < 8; ++k)
        if (u->anim == k_eac_air_anim[k]) cmd = k_eac_air_to_ground[k];
    u->eac_goal_kind = 0;
    u->goal_x = u->goal_z = 0;
    eac_start(u, cmd);
    eac_think(b, ui, 4);
}

/* ---- enemy-ac hits (piece 4; enemy-ac.md 7, 12.9) ----
 * Read line by line in chat 4n: the library's hit routine 0x800A5ECC
 * (+0x3CC0), the engine's push 0x8007B38C, hit level 0x8007B354, the two
 * knock setters 0x8007D50C (ground) / 0x8007D4BC (air), the ground knock's
 * per tick 0x8007C088 and the air mover's hit part (0x800A2940-0x800A2974).
 * - The damage routine takes the AP first, then calls the hit routine
 *   (0x8007B000); a hit with no impact does nothing more.
 * - Push: impact x 0xCCC x 8 >> 12 (6.4 a point of impact) along the
 *   shot's direction (made 4,096 long): flat x / z >> 13 (3.2 world units
 *   a tick a point), up / down >> 12; each part held to the body's size
 *   (object +0x28 flat, +0x2A / 2 up and down); then x 64 (speed units).
 *   The disc leans the direction a sixteenth toward "away from where it
 *   was hit" (0x8007B410-0x8007B43C): left out, `guess` it is small.
 * - Where the hit came from, in quarters round the AC (the push's angle
 *   against its facing, 0x800A5FA0-0x800A5FF0): its hit animation, ground
 *   0x25 / 0x27 / 0x26 / 0x28, air 0x29 / 0x2B / 0x2A / 0x2C (side, back,
 *   other side, front: which side is which is `guess`).
 * - Level (0x8007B354): impact x 256 / object +0x16C, 0..5. +0x16C is the
 *   placement's AP x 4, kept in 16 bits (set-up 0x800A6228; 0x8007EB64),
 *   so an enemy AC's level is almost always 0.
 * - In the air (or a hit pushing it up), if it can fly (record lift not
 *   0): state 0x81, the push added to its speed (up / down halved), the
 *   air mover goes on with the hit animation: while the level counts down
 *   it neither turns nor climbs (falls); sideways it only brakes until
 *   the animation ends. Landing ends it (as any landing).
 * - Else on the ground: state 0x80, speed = its speed + the push, none
 *   up, the flat speed less 128 once; it slides at that speed, turning
 *   toward its goal, until the hit animation ends (0x8007C088; walls stop
 *   it). No ledge check meanwhile (the state routine isn't called).
 * - At the end the command waiting in +0x4A starts (0x8007C0E8 / 0x800A2BD8).
 *   Every hit with impact starts the state again, running or not.
 * - A kneeling biped (command 0x22) is pushed in its kneel instead:
 *   bipeds aren't played yet.
 * Shot at (messages 1-3): the missions engine tells the object on the
 * player's first lock entry (0x80045214) after a gun trigger (1,
 * 0x80082D54), a missile launch (2, 0x80083338) and a model shot (3,
 * 0x80083AB4). The think makes the shooter its target and 30 % of the
 * time picks a new move set and an action at once (0x800A42E4). A homing
 * missile also tells its target every 8 refreshes with its own position
 * (0x8008AC14): not played (`guess`: the same dodge, with a point). */
#define EAC_PUSH_PER_IMPACT 0x6660   /* 0xCCC x 8 (0x800A5F50 -> 0x8007B3B8) */
#define EAC_UP_HIT         (-0x1D)   /* a push this far up (64ths, 16 bits) goes to the air (0x800A6008) */
#define EAC_HIT_TICKS          16    /* `guess`: a hit animation the import has no track for (map 11's ground ones are 16) */
static const uint8_t k_eac_hit_anim[2][4] = { { 0x25, 0x27, 0x26, 0x28 }, { 0x29, 0x2B, 0x2A, 0x2C } };

static uint8_t eac_anim_ticks(const acr_gen1_unit *u, int a) {
    /* One frame a tick, as the crouch (`guess`: the game's animation rate).
     * Length 0 (map 11's air hit animations): over on the next tick. */
    const acr_gen1_root_track *tr = unit_track(u, (unsigned)a);
    if (!tr) return EAC_HIT_TICKS;
    return (uint8_t)(tr->length > 255 ? 255 : tr->length ? tr->length : 1);
}

static int32_t eac_clamp(int32_t v, int32_t lim) { return v > lim ? lim : v < -lim ? -lim : v; }

int acr_gen1_eac_hit_level(uint8_t impact, int32_t ap) {
    const uint16_t full = (uint16_t)(ap * 4);           /* 16 bits, as the disc keeps it */
    if (!full) return 5;
    const int l = impact * 256 / full;
    return l > 5 ? 5 : l;
}

/* The hit routine (0x800A5ECC): a hit of `impact` on unit `target`, the
 * shot travelling along (dx, dy, dz) (y down). */
static void eac_hurt(acr_gen1_battle *b, int target, uint8_t impact, int64_t dx, int64_t dy, int64_t dz) {
    if (!is_unit(target) || !impact || b->over) return;
    acr_gen1_unit *u = &b->unit[target - ACR_GEN1_MAX_FIGHTERS];
    const acr_gen1_eac *e = u->eac;
    if (!e || u->brain != ACR_GEN1_BRAIN_EAC || u->down || u->ap <= 0 || u->frozen) return;   /* frozen: its routines are gone */
    const int64_t len = isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
    if (!len) return;
    const int64_t k = (int64_t)EAC_PUSH_PER_IMPACT * impact >> 12;
    const int32_t px = eac_clamp((int32_t)(dx * 4096 / len * k >> 13), u->half);
    const int32_t py = eac_clamp((int32_t)(dy * 4096 / len * k >> 12), u->height / 2);
    const int32_t pz = eac_clamp((int32_t)(dz * 4096 / len * k >> 13), u->half);
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, 0, dz, &yaw, &pitch);
    const int q = (((int32_t)yaw - u->yaw + 0x800 - 0x200) & 0xFFF) >> 10;
    const int level = acr_gen1_eac_hit_level(impact, u->ap_max);
    const int up = (int16_t)(py * 64) < EAC_UP_HIT;
    u->eac_crouch = 0;
    if ((u->eac_air || up) && e->lift) {
        u->eac_hit = 0x81;
        u->eac_air = 1;
        u->fvx = (int16_t)(u->fvx + px * 64);
        u->fvy = (int16_t)(u->fvy + (int16_t)(py * 64) / 2);
        u->fvz = (int16_t)(u->fvz + pz * 64);
        unit_set_anim(u, k_eac_hit_anim[1][q]);
        u->eac_hit_t = eac_anim_ticks(u, u->anim);
        u->eac_stun = (uint8_t)level;
        return;
    }
    u->eac_hit = 0x80;
    int32_t vx = u->fvx + px * 64, vz = u->fvz + pz * 64;
    const int64_t sp = isqrt64((uint64_t)((int64_t)vx * vx + (int64_t)vz * vz));
    if (sp < 128) vx = vz = 0;                         /* 0x8007D59C */
    else { vx = (int32_t)(vx * (sp - 128) / sp); vz = (int32_t)(vz * (sp - 128) / sp); }
    u->fvx = (int16_t)vx; u->fvy = 0; u->fvz = (int16_t)vz;
    unit_set_anim(u, k_eac_hit_anim[0][q]);
    u->eac_hit_t = eac_anim_ticks(u, u->anim);
    u->eac_stun = (uint8_t)(level < u->eac_hit_t ? level : u->eac_hit_t);
}

/* Messages 1-3 (0x80090808 to the think): `shooter` fired at `target`. */
static void eac_shot_at(acr_gen1_battle *b, int shooter, int target, int msg) {
    if (target < 0 || !is_unit(target) || b->over) return;
    const int ui = target - ACR_GEN1_MAX_FIGHTERS;
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->eac || u->brain != ACR_GEN1_BRAIN_EAC || u->down || u->ap <= 0 || u->frozen) return;   /* frozen: its routines are gone */
    u->target = (int8_t)shooter;
    if (rnd(b) >= EAC_NEW_GOAL) return;                /* 70 %: only the target (0x800A42F0) */
    eac_think(b, ui, msg);
}

/* ---- enemy-ac weapons (piece 3; enemy-ac.md 4, 12.1, 12.2) ----
 * Read line by line in chat 4m, mission 11's library: per tick 0x800A5A70
 * (the swap and the dispatch), aim 0x800A4770, gun 0x800A51D4, launcher
 * 0x800A5578, cannon 0x800A49F8. Each shot is the player weapon's whose
 * model the record names (b->eac_w, acr_gen1_eac_shot_weapon): it flies
 * and hits as that one, with the record's attack, impact and hit flags.
 * - Swap (0x800A5C1C): with no wait running, the weapon the think wants
 *   becomes the held one; the lock counter, locks and burst are cleared.
 * - Aim (every weapon, each tick it runs): the target inside the weapon's
 *   range and box seen from its muzzle (0x80079828); off -> lock counter
 *   and locks cleared. On: the counter counts to "ticks per lock"; there,
 *   a launcher gains a lock (up to its most) and the counter restarts.
 *   With a lead, the aim point is where the target will be (0x800155DC:
 *   `lead` passes of distance / shot speed, the target's movement over
 *   the last tick), as the player's own lock ("aiming ahead").
 * - Gun: the fire animation running -> nothing; a wait -> counts down. No
 *   burst: needs on aim, then (rand & 255) <= the record's byte (fire
 *   chance (byte + 1) / 256), burst = its size. Then one shot a tick (bit
 *   0x10: the whole burst), the muzzle pairs in turn with bit 0x40 (by the
 *   shots left after this one: odd the first pair). A burst once started
 *   goes on off aim (straight ahead). After the last: the fire animation
 *   and the wait.
 * - Launcher: a wait -> counts down. No salvo: aim; with locks (bit 0x20:
 *   all of them) and the dice, salvo = the locks, which are cleared. Then
 *   one missile a tick (bit 0x10: all), each its own random start turn
 *   (rand(n) - n / 2 by the launcher table's +4 / +6; ours: the player
 *   missile's spread_pitch / spread_yaw, the same numbers). Last: the wait.
 * - Cannon: aim (with the cannon table's speed), then with a wait it only
 *   counts down. No burst: on aim and the dice. Each shot: the cannon's
 *   push back (record +0x24 x table +2 >> 8, along the shot), then the
 *   wait = the table's +5, counted down once on the same tick.
 * Stand-ins (`guess`): ACR's enemy ACs have no skeleton, so the muzzles
 * (the record's joint pairs) are points on its body (eac_muzzle) and a
 * shot leaves toward the aim point (the game's leaves along the arm the
 * aim has bent); the box's left / right sign (symmetric in mission 11);
 * the sight test as a straight distance from the muzzle; the aim point is
 * the target's middle; a launcher's fan bit (0x80) spreads the salvo
 * 0x80 apart; the target status bit 8 that halves a launch (0x800A5670) is
 * not modelled; a biped's kneel before a cannon (bipeds aren't played),
 * the blade and the arm poses (+0x84) are not played. */
#define EAC_ARM_SIDE_PCT   75     /* guns: the arms, this much of the half-width out, ... */
#define EAC_ARM_UP_PCT     66     /* ... and up the body */
#define EAC_PACK_UP_PCT   100     /* launchers: on top */
#define EAC_CANNON_SIDE_PCT 40    /* cannons: a shoulder */
#define EAC_LAUNCH_SPEED  100     /* a missile leaves at this plus the AC's own motion (as the player's) */
#define EAC_FAN          0x80

/* Where the shots leave from (1/64 units): `pair` 0 the right side, 1 the left. */
static void eac_muzzle(const acr_gen1_unit *u, int kind, int pair, int32_t m[3]) {
    int32_t side = 0, up = (int32_t)u->height * EAC_ARM_UP_PCT / 100, ahead = u->half / 2;
    if (kind == 1) { up = (int32_t)u->height * EAC_PACK_UP_PCT / 100; ahead = 0; }
    else if (kind == 2) { side = (int32_t)u->half * EAC_CANNON_SIDE_PCT / 100; up = u->height; }
    else side = (int32_t)u->half * EAC_ARM_SIDE_PCT / 100;
    if (pair) side = -side;
    int32_t fx, fz;
    fwd_vec(u->yaw, &fx, &fz);
    /* right = (fz, -fx), ahead = (fx, fz), as muzzle_at */
    m[0] = u->x + (int32_t)(((int64_t)side * fz + (int64_t)ahead * fx) * 64 / 4096);
    m[1] = u->y - up * 64;
    m[2] = u->z + (int32_t)(((int64_t)ahead * fz - (int64_t)side * fx) * 64 / 4096);
}

/* The aim (0x800A4770): 1 on aim, with the direction to fire in. */
static int eac_aim(acr_gen1_battle *b, acr_gen1_unit *u, const acr_gen1_eac_weapon *rw, int32_t speed,
                   const int32_t m[3], uint16_t *yaw, int16_t *pitch) {
    tview t;
    if (u->target >= 0 && view_of(b, u->target, &t) && t.alive) {
        const int64_t mx = m[0] / 64, my = m[1] / 64, mz = m[2] / 64;
        const int64_t px = t.x / 64, py = (t.y - t.up) / 64, pz = t.z / 64;
        const int64_t dx = px - mx, dy = py - my, dz = pz - mz;
        uint16_t ty;
        int16_t tp;
        dir_of(dx, dy, dz, &ty, &tp);
        const int32_t ry = wrap((int32_t)ty - u->yaw);
        if (isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz)) <= (uint32_t)(rw->range > 0 ? rw->range : 0) &&
            tp >= -rw->aim_box[0] && tp <= rw->aim_box[1] && ry >= -rw->aim_box[2] && ry <= rw->aim_box[3]) {
            if (u->eac_lock_t < rw->ticks_per_lock) ++u->eac_lock_t;
            else if (rw->kind == 1) {
                if (u->eac_locks < rw->max_locks) ++u->eac_locks;
                u->eac_lock_t = 0;
            }
            int64_t ax = px, ay = py, az = pz;
            if (rw->lead && speed > 0) {
                const int64_t vx = (t.x - t.px) / 64, vy = (t.y - t.py) / 64, vz = (t.z - t.pz) / 64;
                for (int n = rw->lead; n > 0; --n) {
                    const int64_t d = isqrt64((uint64_t)((ax - mx) * (ax - mx) + (ay - my) * (ay - my) + (az - mz) * (az - mz)));
                    const int64_t k = d / speed;
                    ax = px + vx * k; ay = py + vy * k; az = pz + vz * k;
                }
            }
            dir_of(ax - mx, ay - my, az - mz, yaw, pitch);
            u->eac_aim_yaw = (int16_t)wrap((int32_t)*yaw - u->yaw);
            u->eac_aim_pitch = *pitch;
            return 1;
        }
    }
    u->eac_lock_t = u->eac_locks = 0;
    u->eac_aim_yaw = u->eac_aim_pitch = 0;
    *yaw = u->yaw;                                     /* the arms back to straight ahead */
    *pitch = 0;
    return 0;
}

/* The fire chance: BIOS rand() & 255 at most the record's byte (fire_chance - 1). */
static int eac_dice(acr_gen1_battle *b, const acr_gen1_eac_weapon *rw) {
    return (int32_t)(rnd(b) & 255) < (int32_t)rw->fire_chance;
}

/* One gun or cannon shot (the spawners loop the pellets, each with the
 * shot table's spread, as the player's: fighter_step). */
static void eac_shot(acr_gen1_battle *b, int ui, int slot, const acr_gen1_weapon *w, const int32_t m[3],
                     uint16_t yaw, int16_t pitch) {
    acr_gen1_unit *u = &b->unit[ui];
    int32_t ax, ay, az;
    vec_of(yaw, pitch, &ax, &ay, &az);
    const int np = w->pellets > 1 ? w->pellets : 1;
    const int32_t sp = per_step(b, w->speed);
    for (int p = 0; p < np; ++p) {
        int32_t dx = ax, dy = ay, dz = az;
        if (w->spread) {
            const int32_t mk = w->spread, h = mk >> 1;
            dx += (int32_t)(rnd(b) & (uint32_t)mk) - h;
            dy += (int32_t)(rnd(b) & (uint32_t)mk) - h;
            dz += (int32_t)(rnd(b) & (uint32_t)mk) - h;
        }
        acr_gen1_shot *s = free_shot(b);
        if (!s) return;
        s->active = 1;
        s->owner = (uint8_t)ACR_GEN1_UNIT(ui);
        s->weapon = (uint8_t)slot;
        s->eac = 1;
        s->x = m[0]; s->y = m[1]; s->z = m[2];
        s->vx = (int32_t)((int64_t)dx * sp / 4096);
        s->vy = (int32_t)((int64_t)dy * sp / 4096);
        s->vz = (int32_t)((int64_t)dz * sp / 4096);
    }
    (void)u;
}

/* The fire animation's length (+0x6D runs until it ends), 0 for none. */
static uint8_t eac_fire_ticks(const acr_gen1_unit *u, const acr_gen1_eac_weapon *rw) {
    if (rw->fire_anim == 255) return 0;
    const acr_gen1_root_track *tr = unit_track(u, rw->fire_anim);
    return (uint8_t)(tr && tr->length ? (tr->length > 255 ? 255 : tr->length) : 0);
}

static void eac_gun(acr_gen1_battle *b, int ui, int slot, const acr_gen1_eac_weapon *rw, const acr_gen1_weapon *w) {
    acr_gen1_unit *u = &b->unit[ui];
    int32_t m[3];
    eac_muzzle(u, 0, 0, m);
    uint16_t yaw;
    int16_t pitch;
    const int on = eac_aim(b, u, rw, w->speed, m, &yaw, &pitch);
    if (u->eac_fire_t) return;
    if (u->eac_wait) { --u->eac_wait; return; }
    if (!u->eac_shots) {
        if (!on || !eac_dice(b, rw)) return;
        u->eac_shots = rw->burst ? rw->burst : 1;        /* burst 0: the disc's byte would wrap (none on the disc) */
    }
    for (int n = rw->flags & 0x10 ? u->eac_shots : 1; n > 0 && u->eac_shots; --n) {
        --u->eac_shots;
        const int pair = (rw->flags & 0x40) && !(u->eac_shots & 1);
        eac_muzzle(u, 0, pair, m);
        eac_shot(b, ui, slot, w, m, yaw, pitch);
    }
    if (!u->eac_shots) {
        u->eac_fire_t = eac_fire_ticks(u, rw);
        u->eac_wait = rw->wait_ticks;
    }
}

static void eac_launcher(acr_gen1_battle *b, int ui, int slot, const acr_gen1_eac_weapon *rw, const acr_gen1_weapon *w) {
    acr_gen1_unit *u = &b->unit[ui];
    u->eac_aim_yaw = u->eac_aim_pitch = 0;             /* launchers don't turn the arms (0x800A55A4) */
    if (u->eac_wait) { --u->eac_wait; return; }
    int32_t m[3];
    if (!u->eac_shots) {
        uint16_t yaw;
        int16_t pitch;
        eac_muzzle(u, 1, 0, m);
        eac_aim(b, u, rw, 0, m, &yaw, &pitch);
        if (!u->eac_locks || !eac_dice(b, rw)) return;
        if ((rw->flags & 0x20) && u->eac_locks < rw->max_locks) return;
        u->eac_shots = u->eac_locks;
        u->eac_lock_t = u->eac_locks = 0;
    }
    const int salvo = u->eac_shots;
    tview it;
    const int have = u->target >= 0 && view_of(b, u->target, &it);
    for (int n = rw->flags & 0x10 ? u->eac_shots : 1; n > 0 && u->eac_shots; --n) {
        --u->eac_shots;
        const int pair = (rw->flags & 0x40) && !(u->eac_shots & 1);
        eac_muzzle(u, 1, pair, m);
        acr_gen1_shot *s = free_shot(b);
        if (!s) break;
        s->active = 1;
        s->missile = 1;
        s->eac = 1;
        s->owner = (uint8_t)ACR_GEN1_UNIT(ui);
        s->weapon = (uint8_t)slot;
        s->target = (int8_t)u->target;
        s->x = m[0]; s->y = m[1]; s->z = m[2];
        /* Its start: the player's stand-in (launch_missile): toward the
         * target, the vertical launcher straight up over the facing. */
        if (have) dir_of((it.x - s->x) / 64, (it.y - it.up - s->y) / 64, (it.z - s->z) / 64, &s->yaw, &s->pitch);
        else { s->yaw = u->yaw; s->pitch = 0; }
        if (w->flight.kind == 4) { s->yaw = u->yaw; s->pitch = 1024 - 16; }
        if (rw->flags & 0x80) {                         /* fanned: `guess` 0x80 apart across the salvo */
            const int k = salvo - 1 - u->eac_shots;
            s->yaw = (uint16_t)((s->yaw + (2 * k - (salvo - 1)) * EAC_FAN / 2) & 4095);
        }
        if (w->spread_yaw) s->yaw = (uint16_t)((s->yaw + urand(b, w->spread_yaw) - w->spread_yaw / 2) & 4095);
        if (w->spread_pitch) s->pitch = (int16_t)wrap(s->pitch + urand(b, w->spread_pitch) - w->spread_pitch / 2);
        int32_t ux, uy, uz;
        vec_of(s->yaw, s->pitch, &ux, &uy, &uz);
        s->vx = ux * EAC_LAUNCH_SPEED * 64 / 4096 + u->fvx;
        s->vy = uy * EAC_LAUNCH_SPEED * 64 / 4096 + u->fvy;
        s->vz = uz * EAC_LAUNCH_SPEED * 64 / 4096 + u->fvz;
        s->flight = w->flight;
        s->ignition = w->ignition;
        s->split = w->flight.kind == 3 ? 6 : 0;
    }
    if (!u->eac_shots) u->eac_wait = rw->wait_ticks;
}

static void eac_cannon(acr_gen1_battle *b, int ui, int slot, const acr_gen1_eac_weapon *rw, const acr_gen1_weapon *w) {
    acr_gen1_unit *u = &b->unit[ui];
    int32_t m[3];
    eac_muzzle(u, 2, (rw->flags & 0x40) && !(u->eac_shots & 1), m);
    uint16_t yaw;
    int16_t pitch;
    /* The cannon table's speed; an older import: the shot's own (`guess`). */
    const int on = eac_aim(b, u, rw, rw->cannon_speed > 0 ? rw->cannon_speed : w->speed, m, &yaw, &pitch);
    if (!u->eac_wait) {
        if (!u->eac_shots) {
            if (!on || !eac_dice(b, rw)) return;
            u->eac_shots = rw->burst ? rw->burst : 1;
        }
        eac_muzzle(u, 2, (rw->flags & 0x40) && !(u->eac_shots & 1), m);   /* odd shots left: the first pair */
        /* The push back along the shot (0x800A4C38): recoil x kick >> 8 on
         * the 4,096-long direction, >> 6 into its speed. */
        const int32_t kick = (int32_t)u->eac->recoil * (rw->cannon_kick ? rw->cannon_kick : w->kick_table) >> 8;
        if (kick) {
            int32_t ax, ay, az;
            vec_of(yaw, pitch, &ax, &ay, &az);
            u->fvx = (int16_t)(u->fvx - (ax * kick >> 6));
            u->fvz = (int16_t)(u->fvz - (az * kick >> 6));
            if (u->eac_air) u->fvy = (int16_t)(u->fvy - (ay * kick >> 6));
        }
        eac_shot(b, ui, slot, w, m, yaw, pitch);
        --u->eac_shots;
        u->eac_fire_t = eac_fire_ticks(u, rw);
        u->eac_wait = rw->cannon_reload ? rw->cannon_reload : (uint8_t)(w->interval > 255 ? 255 : w->interval);
    }
    if (u->eac_wait) --u->eac_wait;                    /* 0x800A5194: on the shot's tick too */
}

/* The weapon part of the per tick (0x800A5C1C-0x800A5EB0). */
static void eac_weapons(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    const acr_gen1_eac *e = u->eac;
    if (!e->weapons) return;
    if (!u->eac_wait && u->eac_held != u->eac_weapon) {
        u->eac_held = u->eac_weapon;
        u->eac_lock_t = u->eac_locks = u->eac_shots = 0;
    }
    if (u->eac_fire_t) --u->eac_fire_t;
    const int k = u->eac_held < e->weapons ? u->eac_held : 0;
    const acr_gen1_eac_weapon *rw = &e->weapon[k];
    const acr_gen1_weapon *w = eac_weapon_of(b, u, k);
    if (!w || u->down || b->over) return;              /* no player weapon for it: holds its fire */
    if (rw->kind == 1) eac_launcher(b, ui, k, rw, w);
    else if (rw->kind == 2) eac_cannon(b, ui, k, rw, w);
    else if (rw->kind == 0 || rw->kind == 0x80) eac_gun(b, ui, k, rw, w);
}

void acr_gen1_eac_shot_weapon(const acr_gen1_eac_weapon *rw, const acr_gen1_weapon *part, acr_gen1_weapon *out) {
    *out = *part;
    out->attack = rw->attack;
    out->impact = rw->impact;
    out->energy = (uint8_t)((rw->hit_flags & 0x20) != 0);
    out->smoke = (uint8_t)((rw->hit_flags & 0x40) != 0);
    out->burn = (uint8_t)((rw->hit_flags & 0x80) != 0);
    out->ammo = 0;
    out->energy_per_shot = 0;
    out->gen2_heat = 0;
    out->gen2_reload = 0;
    if (rw->kind == 0 || rw->kind == 0x80) out->range = rw->range + 400;
    else if (rw->kind == 2) out->range = rw->range;
}

/* One tick of a biped's animation on the ground: a walk moves by its root
 * track (0x80055138, as unit_anim_walk; walls stop it), anything else just
 * plays. Returns 1 when the animation has ended (the movers then run the
 * state routine again with the command, +0x4A). */
static int eac_biped_play(acr_gen1_battle *b, acr_gen1_unit *u) {
    const int walking = eac_is_bstep(u->anim);
    const acr_gen1_root_track *t = walking ? unit_track(u, u->anim) : NULL;
    int32_t dx = 0, dz = 0;
    if (walking && !t) {                               /* `guess`: no track, the stand-in */
        int k = 1;
        while (k < 8 && u->anim != k_eac_bwalk[k] && u->anim != k_eac_bstart[k]) ++k;
        int32_t fx, fz;
        fwd_vec((uint16_t)((u->yaw + k_eac_walk_way[k]) & 4095), &fx, &fz);
        dx = fx * EAC_WALK_STANDIN / 4096;
        dz = fz * EAC_WALK_STANDIN / 4096;
        u->step[0].step = (int16_t)dx;
        u->step[1].step = (int16_t)dz;
    } else if (t) {
        int32_t d[3];
        unsigned frames;
        if (!u->span_left && acr_gen1_root_span_at(t, u->anim_frame, d, &frames) && frames) {
            /* tracks: z negative forward, +x to its left (unit_anim_walk) */
            const int32_t sn = acr_gen1_sin(u->yaw), c = acr_gen1_cos(u->yaw);
            const int32_t fwd = -d[2], left = d[0];
            const int32_t wx = (int32_t)(((int64_t)fwd * sn - (int64_t)left * c) / 4096);
            const int32_t wz = (int32_t)(((int64_t)fwd * c + (int64_t)left * sn) / 4096);
            acr_gen1_stepper_init(&u->step[0], (int)frames, unit_div_round(wx, 4));
            acr_gen1_stepper_init(&u->step[1], (int)frames, unit_div_round(wz, 4));
            u->span_left = (uint16_t)frames;
        }
        if (u->span_left) {
            dx = acr_gen1_stepper_next(&u->step[0]);
            dz = acr_gen1_stepper_next(&u->step[1]);
            --u->span_left;
        }
    }
    if (dx || dz) {
        int32_t st[3] = { dx, 0, dz };
        if (b->stage) {
            const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
            acr_gen1_stage_move(b->stage, pos, st, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
        }
        u->x += st[0] * 64;
        u->z += st[2] * 64;
    }
    if (++u->anim_frame < eac_anim_ticks(u, u->anim)) return 0;
    u->anim_frame = 0;                                 /* it loops; the end calls the state routine */
    u->span_left = 0;
    return 1;
}

/* A biped on the ground, one tick (the movers its state installed). */
static void eac_biped_ground(acr_gen1_battle *b, acr_gen1_unit *u) {
    const acr_gen1_eac *e = u->eac;
    if (u->eac_boost) {
        /* The boost mover (0x800A2BFC): turn, then push along facing + the
         * way, or brake (0x38); the animation only plays. */
        eac_turn(b, u);
        int k = -1;
        for (int i = 0; i < 8; ++i) if (u->cmd == 0x30 + i) k = i;
        if (k >= 0) eac_push(u, k_eac_walk_way[k + 1], e->ground_accel, e->ground_max);
        else eac_brake(u, e->ground_accel, e->ground_max);
        if (eac_biped_play(b, u)) eac_biped_state(u, u->cmd);
        return;
    }
    /* Not boosting: no speed of its own (a walk moves by its animation; the
     * landing and the stand set speed 0, 0x8007D310 / 0x800A63E0). A gun's
     * recoil (0x800A4C38) still pushes it, and nothing here took that away:
     * Regulon (rapid fire, m4) slid off the map in his standing pose
     * (owner's play-test 2026-12-07). `guess`: braked as the boost brake
     * does (record +0x1E a tick, 0x80014790). */
    eac_brake(u, e->ground_accel, e->ground_max);
    if (eac_is_bstep(u->anim)) {                       /* walking (0x8007BCBC / 0x800A62A8) */
        eac_turn(b, u);
        if (eac_biped_play(b, u)) eac_biped_state(u, u->cmd);
        return;
    }
    if (u->eac_land) {                                 /* the landing plays, then the state routine */
        if (eac_biped_play(b, u)) eac_biped_state(u, u->cmd);
        return;
    }
    /* Standing (0x8007BBFC): after two plays of the stand animation the
     * state routine runs again with its command. */
    if (eac_biped_play(b, u) && ++u->eac_stand_plays >= 2) {
        u->eac_stand_plays = 0;
        eac_biped_state(u, u->cmd);
    }
}

static void kind_eac(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    const acr_gen1_eac *e = u->eac;
    if (!e) return;
    if (unit_thinks(b, ui)) eac_think(b, ui, 0);
    eac_wp_tick(b, ui);
    if (u->eac_hit == 0x80) {
        /* Knocked back on the ground (0x8007C088): turns toward its goal,
         * slides at the speed the hit gave it. */
        eac_turn(b, u);
        if (u->eac_stun) --u->eac_stun;
    } else if (u->anim == EAC_ANIM_CROUCH) {
        /* Stops first if still sliding (0x800A78B8), then the crouch; when
         * it ends it goes up with the crouch's push (0x800A7998) under the
         * air mover. */
        eac_brake(u, e->ground_accel, e->ground_max);
        if (!u->fvx && !u->fvz && u->eac_crouch && !--u->eac_crouch) {
            int32_t push = 0;
            const acr_gen1_root_track *tr = unit_track(u, EAC_ANIM_CROUCH);
            int32_t dl[3];
            unsigned fr;
            if (tr && tr->length && acr_gen1_root_span(tr, tr->length - 1u, dl, &fr) && fr) push = dl[1] * 64 / (int32_t)fr;
            u->fvy = (int16_t)push;
            u->eac_air = 1;
            u->cmd = 0x40;
            unit_set_anim(u, EAC_ANIM_LIFT);
        }
    } else if (u->eac_air) {
        /* The air mover (0x800A2914). Hit in the air (0x81): while the
         * stun counts down no turn and no climb (0x800A2950). */
        const int stunned = u->eac_hit == 0x81 && u->eac_stun;
        if (stunned) --u->eac_stun;
        else eac_turn(b, u);
        int climb = 0;
        if (u->cmd != 0x4B && !stunned) {
            int32_t off;
            if (u->eac_goal_kind == 4 || u->eac_goal_kind == 6) off = u->eac_goal_y - u->y / 64;
            else {
                tview tv;
                off = u->target >= 0 && view_of(b, u->target, &tv) ? tv.y / 64 - u->y / 64 : 1;
            }
            climb = off <= 0;                          /* the goal at or above it */
        }
        if (climb) u->fvy = (int16_t)(u->fvy - e->lift);
        else u->fvy = (int16_t)(u->fvy + EAC_GRAVITY > EAC_FALL_MAX ? EAC_FALL_MAX : u->fvy + EAC_GRAVITY);
        if (u->fvy < -(int32_t)e->max_climb) u->fvy = (int16_t)-(int32_t)e->max_climb;
        if (!u->eac_hit && u->cmd >= 0x41 && u->cmd <= 0x48) eac_push(u, k_eac_air_way[u->cmd - 0x41], e->air_accel, e->air_max);
        else eac_brake(u, e->air_accel / 4, e->air_max);
    } else if (e->legs_class == 0) {
        eac_biped_ground(b, u);
    } else {
        /* The ground mover (0x800A2640): glide, never a boost. */
        eac_turn(b, u);
        if (u->cmd >= 1 && u->cmd <= 8) eac_push(u, k_eac_walk_way[u->cmd], e->ground_accel, e->ground_max);
        else eac_brake(u, e->ground_accel, e->ground_max);
    }
    /* The engine moves it by its speed (64ths of a unit a tick); walls stop it. */
    int32_t step[3] = { u->fvx / 64, 0, u->fvz / 64 };
    if (b->stage && (step[0] || step[2])) {
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        acr_gen1_stage_move(b->stage, pos, step, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
        if (step[0] != u->fvx / 64) u->fvx = 0;
        if (step[2] != u->fvz / 64) u->fvz = 0;
    }
    u->x += step[0] * 64;
    u->z += step[2] * 64;
    unit_fence(b, u);
    u->y += u->fvy;
    int32_t fy;
    const int floor = eac_floor(b, u, &fy);
    if (u->eac_air) {
        if (floor && u->fvy > 0 && u->y / 64 >= fy) eac_land(b, ui, fy);   /* coming down onto it */
    } else if (u->eac_hit) {
        /* knocked back: no ledge check, the height stays */
    } else if (e->legs_class == 0 && (!e->lift || u->eac_land)) {
        /* A biped that can't fly (lift 0) never leaves its floor; nor while
         * it lands (0x800A6594-0x800A65BC). */
        if (floor) u->y = fy * 64;
    } else if (e->legs_class == 0 && u->anim != EAC_ANIM_CROUCH && (!floor || fy - u->y / 64 >= EAC_LEDGE)) {
        /* A biped off a ledge (0x800A65DC-0x800A674C): a walk or a boost
         * goes on in the air the same way (0x41; a walk at its step a
         * tick, `guess`; a boost keeping its speed), its goal unchanged;
         * else it falls (0x4B, speed (0, 256, 0)). */
        const uint8_t air = eac_biped_air_anim(u->anim);
        u->eac_air = 1;                                /* its goal stays (0x800A23F4 doesn't touch it) */
        if (air) {
            if (!u->eac_boost) {
                u->fvx = (int16_t)(u->step[0].step * 64);
                u->fvz = (int16_t)(u->step[1].step * 64);
            }
            u->eac_boost = 0;
            u->fvy = 0;
            u->cmd = 0x41;
            unit_set_anim(u, air);
        } else {
            u->eac_boost = 0;
            u->cmd = 0x4B;
            unit_set_anim(u, EAC_ANIM_FALL);
            u->fvx = u->fvz = 0;
            u->fvy = EAC_GRAVITY;
        }
    } else if (u->anim != EAC_ANIM_CROUCH && (!floor || fy - u->y / 64 >= EAC_LEDGE)) {
        /* Off a ledge (0x800A79F8-0x800A7A78): a gliding AC goes on in the
         * air the same way, keeping its speed (`guess`: the disc takes the
         * walk animation's own motion x 128, 0x800A23F4), heading down;
         * standing, it falls (0x4B, speed (0, 256, 0)). */
        u->eac_air = 1;
        u->eac_goal_kind = 4;
        u->eac_goal_y = EAC_GOAL_DOWN;
        if (u->cmd >= 1 && u->cmd <= 8) {
            int air = 0x41;
            for (int k = 0; k < 8; ++k) if (k_eac_air_to_ground[k] == u->cmd) air = 0x41 + k;
            eac_start(u, air);
            u->fvy = 0;
        } else {
            eac_start(u, 0x4B);
            u->fvx = u->fvz = 0;
            u->fvy = EAC_GRAVITY;
        }
    } else if (floor) u->y = fy * 64;
    /* The hit animation over: the command waiting in +0x4A starts. */
    if (u->eac_hit && u->eac_hit_t && !--u->eac_hit_t) {
        u->eac_hit = 0;
        u->eac_stun = 0;
        eac_start(u, u->cmd);
    }
    eac_weapons(b, ui);
}

/* ---- Our enemy AI ----
 * Owner, 2026-12-09: "instead of importing the units as is, let's get their
 * animations to display properly but use our own logic for the units.
 * Armored Core in general didn't have the best enemy AI." So in our mission
 * files (acr_gen1_mspec.ours_ai) every unit with a weapon plays this, by its
 * roster row (acr_gen1_roster.h: the class it moves as and the weapon it
 * fires), whichever disc it comes from. Nothing here is the disc's: the
 * numbers are ours, picked to read well against an AC (tune them here).
 * - It picks the nearest enemy (fighters and units of the other side, the
 *   picker the disc kinds share, unit_pick), again every think (16 ticks)
 *   or when its target is gone.
 * - Walkers keep their weapon's range band: forward when farther, back when
 *   nearer, sidestepping in between (heavies sidestep less, creatures only
 *   close in). They face their target and play the walk of the way they go:
 *   the disc's own animation for it, picked from the unit's motion set by
 *   which way its root motion moves (ours_pick_anims), and they move by
 *   that root motion so the feet match the ground. Units with no motion set
 *   but an AC-style body (20+ animations) use the AC walk numbers (2
 *   forward, 15 back, 9 left, 12 right); others play their first animation.
 * - Gliders (the small drones) do the same without a walk, quicker.
 * - Vehicles turn their body to drive and fire ahead.
 * - Flyers keep a height over the ground (hovers low) and circle their
 *   target at their range; they never sink under the map (ours_floor).
 * - Turrets turn as a whole toward a target in reach.
 * - Weapons (k_ours_wpn): bursts on aim with a wait between, a clear sight
 *   line needed (checked every 8 ticks), seeking missiles from the disc's
 *   missile rows. Damage is the placement's attack (the mission's
 *   enemy_damage applied); units whose disc attack is a stand-in (enemy-AC
 *   bodies: 0 or 10) get the weapon's default. */
enum { OURS_IDLE, OURS_FWD, OURS_BACK, OURS_LEFT, OURS_RIGHT };
typedef struct ours_wpn {
    uint8_t  shots, gap, wait, wait_rand;
    uint16_t speed, range;       /* plain shots: world units a tick, reach */
    uint8_t  missile;            /* missile row (k_missile_rows), 0 none */
    uint16_t near_, far_;        /* the range band it keeps */
    uint16_t attack;             /* default attack when the placement's is a stand-in */
} ours_wpn;
static const ours_wpn k_ours_wpn[ACR_GEN1_OWPNS] = {
    [ACR_GEN1_OWPN_NONE]        = { 0, 0, 0, 0, 0, 0, 0, 1500, 4000, 0 },
    [ACR_GEN1_OWPN_GUN]         = { 3, 3, 34, 24, 800, 7000, 0, 1800, 4500, 200 },
    [ACR_GEN1_OWPN_MG]          = { 6, 2, 30, 20, 900, 4500, 0, 1000, 3000, 110 },
    [ACR_GEN1_OWPN_CANNON]      = { 1, 1, 66, 30, 1000, 11000, 0, 3500, 7500, 650 },
    [ACR_GEN1_OWPN_MISSILE]     = { 2, 8, 100, 40, 0, 9000, 4, 3500, 7500, 450 },
    [ACR_GEN1_OWPN_ENERGY]      = { 4, 2, 40, 20, 1000, 7000, 0, 1800, 4500, 220 },
    [ACR_GEN1_OWPN_GUN_MISSILE] = { 3, 3, 34, 24, 800, 7000, 0, 2200, 5500, 200 },
    [ACR_GEN1_OWPN_MELEE]       = { 1, 1, 26, 12, 700, 650, 0, 0, 300, 500 },
};
#define OURS_MISSILE_EVERY 3     /* GUN_MISSILE: a missile pair after every 3rd burst */
#define OURS_LOS_EVERY     8
#define OURS_THINK         16
typedef struct ours_cls {
    uint8_t face;                /* body turn a tick toward its target */
    uint8_t side_pct;            /* chance a decision in the band is a sidestep (else it holds) */
    uint8_t speed;               /* world units a tick with no root motion */
    uint8_t gun_turn;            /* gun turn a tick */
    int16_t gun_yaw;             /* the gun's reach off the facing */
} ours_cls;
static const ours_cls k_ours_cls[ACR_GEN1_OURS_CLASSES] = {
    [ACR_GEN1_OURS_NONE]     = { 0, 0, 0, 0, 0 },
    [ACR_GEN1_OURS_WALKER]   = { 40, 70, 18, 48, 512 },
    [ACR_GEN1_OURS_HEAVY]    = { 20, 35, 12, 32, 512 },
    [ACR_GEN1_OURS_GLIDER]   = { 64, 85, 30, 64, 768 },
    [ACR_GEN1_OURS_VEHICLE]  = { 24, 0, 20, 32, 384 },
    [ACR_GEN1_OURS_FLYER]    = { 40, 0, 42, 48, 640 },
    [ACR_GEN1_OURS_HOVER]    = { 48, 0, 34, 48, 768 },
    [ACR_GEN1_OURS_TURRET]   = { 24, 0, 0, 32, 160 },
    [ACR_GEN1_OURS_CREATURE] = { 56, 0, 22, 64, 512 },
};
#define OURS_FLY_LOW   1400      /* flyers: height over the ground, least and most */
#define OURS_FLY_HIGH  2600
#define OURS_HOVER_LOW  250
#define OURS_HOVER_HIGH 600
#define OURS_FLY_ACCEL 3         /* world units a tick, a tick */
#define OURS_AC_ANIMS  20        /* this many animations and no motion set: the AC walk numbers */

static int32_t ours_dist(const acr_gen1_unit *u, const tview *t) {
    const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
    return (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
}

/* The walk of each way from its motion set: the animation whose root
 * motion goes farthest that way (tracks: z negative forward, +x to its
 * left), so the loops win over their shorter starts. */
static void ours_pick_anims(acr_gen1_unit *u) {
    memset(u->o_anim, 0, sizeof u->o_anim);
    const uint8_t base = k_ours_cls[u->o_cls].speed;
    for (int d = 0; d < 5; ++d) u->o_speed[d] = d ? base : 0;
    int found = 0;
    int32_t best[5] = { 0, 0, 0, 0, 0 };
    for (int a = 1; u->motion && a < ACR_GEN1_UNIT_ANIMS; ++a) {
        const acr_gen1_root_track *t = u->motion[a];
        if (!t || t->length < 3 || !t->count) continue;
        const acr_gen1_root_key *k = &t->keys[t->count - 1];
        const int32_t fwd = -k->z, left = k->x;
        const int32_t way[5] = { 0, fwd, -fwd, left, -left };
        for (int d = 1; d < 5; ++d) {
            const int32_t other = d <= 2 ? (left < 0 ? -left : left) : (fwd < 0 ? -fwd : fwd);
            if (way[d] > best[d] && way[d] > 2 * other) { best[d] = way[d]; u->o_anim[d] = (uint8_t)a; found = 1; }
        }
    }
    if (found) {
        for (int d = 1; d < 5; ++d)
            if (!u->o_anim[d]) u->o_anim[d] = u->o_anim[OURS_FWD];   /* no walk that way: its forward walk, moved by speed */
        return;
    }
    if (u->anims >= OURS_AC_ANIMS && (u->o_cls == ACR_GEN1_OURS_WALKER || u->o_cls == ACR_GEN1_OURS_HEAVY ||
                                      u->o_cls == ACR_GEN1_OURS_CREATURE)) {
        static const uint8_t k_ac[5] = { 0, 2, 15, 9, 12 };   /* the enemy-AC walks (k_eac_bwalk) */
        memcpy(u->o_anim, k_ac, sizeof k_ac);
    }
}

/* A ground unit of ours put in by a mission file whose height was picked
 * on the other side of a mirrored map, or under water, stands inside the
 * ground: ours_move won't climb more than OURS_STEP_UP, so it stayed there
 * (owner, 2026-12-10, Causeway: "spawning a couple units in the ground").
 * At its start, a floor up to OURS_SPAWN_UP above its feet (or the first
 * one below it) is where it stands. Ours, not the disc's; higher than that (a bridge or a roof over
 * it) is left alone. */
#define OURS_SPAWN_UP 600
#define OURS_SPAWN_DOWN 8000
static void ours_spawn_on_ground(const acr_gen1_battle *b, acr_gen1_unit *u) {
    if (!b->stage) return;
    if (u->o_cls == ACR_GEN1_OURS_FLYER || u->o_cls == ACR_GEN1_OURS_HOVER || u->o_cls == ACR_GEN1_OURS_TURRET) return;
    const int32_t pos[3] = { u->x / 64, u->y / 64 - OURS_SPAWN_UP, u->z / 64 };
    int32_t fy = 0;
    /* And one put in the air (owner, 2026-12-10, Canal Works / Oil Rig:
     * "enemies frozen in air and don't move", gliders placed as flyers):
     * down on the first floor under it, up to OURS_SPAWN_DOWN below. */
    if (!acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, OURS_SPAWN_UP + OURS_SPAWN_DOWN,
                                    ACR_GEN1_STAGE_AC_MASK, &fy)) return;
    if (fy == u->y / 64) return;                                /* on it */
    u->y = fy * 64;
}

int acr_gen1_unit_set_ours(acr_gen1_battle *b, int ui) {
    if (ui < 0 || ui >= b->units) return 0;
    acr_gen1_unit *u = &b->unit[ui];
    const acr_gen1_roster_row *r = acr_gen1_roster_find(u->src_map, u->src_type);
    if (!r || r->cls == ACR_GEN1_OURS_NONE || r->weapon == ACR_GEN1_OWPN_NONE || u->ghost) return 0;
    u->brain = ACR_GEN1_BRAIN_OURS;
    u->eac = NULL;
    u->o_cls = r->cls;
    u->o_wpn = r->weapon;
    u->o_move = OURS_IDLE;
    u->o_side = (uint8_t)(rnd(b) & 1);
    u->o_ticks = (uint8_t)(ui & 15);
    u->o_bursts = u->o_volley = 0;
    u->burst = 0;
    u->timer = (uint16_t)(20 + urand(b, 40));
    u->los = 0;
    u->los_timer = 0;
    u->state = ACR_GEN1_UNIT_IDLE;
    u->fvx = u->fvy = u->fvz = 0;
    u->gun_yaw = u->gun_pitch = 0;
    u->o_alt = (int16_t)(u->o_cls == ACR_GEN1_OURS_HOVER ? OURS_HOVER_LOW + urand(b, OURS_HOVER_HIGH - OURS_HOVER_LOW)
                                                         : OURS_FLY_LOW + urand(b, OURS_FLY_HIGH - OURS_FLY_LOW));
    /* a stand-in attack (enemy-AC bodies carry 0 or 10): the weapon's own */
    if (u->attack < 40) {
        const int pct = b->mission.spec && b->mission.spec->foe_damage ? b->mission.spec->foe_damage : 100;
        const int32_t a = (int32_t)k_ours_wpn[u->o_wpn].attack * pct / 100;
        u->attack = (uint16_t)(a > 65535 ? 65535 : a);
    }
    ours_pick_anims(u);
    unit_set_anim(u, u->o_anim[OURS_IDLE]);
    ours_spawn_on_ground(b, u);
    return 1;
}

/* The highest floor under a flyer (from 3,000 above it); 0 none. */
static int ours_floor(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t *fy) {
    if (!b->stage) return 0;
    const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
    return acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, 3000, 0, fy);
}

/* A step of our AI's walkers on the ground: like unit_move, but it follows
 * the floor up a kerb and down a ledge (the disc's MTs only walk where the
 * floor is within 50 of their feet, so one put on a rail or a step froze
 * there; seen headless, 2026-12-09). It won't climb more than OURS_STEP_UP
 * or walk off more than OURS_STEP_DOWN. 1 when stopped. */
#define OURS_STEP_UP   160
#define OURS_STEP_DOWN 600
static int ours_move(acr_gen1_battle *b, acr_gen1_unit *u, int32_t dx, int32_t dz) {
    if (!b->stage) return unit_move(b, u, dx, dz);
    if (!dx && !dz) return 0;
    int32_t step[3] = { dx, 0, dz };
    const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
    acr_gen1_stage_move(b->stage, pos, step, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
    const int blocked = step[0] != dx || step[2] != dz;
    if (blocked && !step[0] && !step[2]) { unit_hit_turn(u); return 1; }
    const int32_t to[3] = { pos[0] + step[0], pos[1], pos[2] + step[2] };
    int32_t fy = 0;   /* y down: a floor above the feet is smaller */
    if (!acr_gen1_stage_floor_probe(b->stage, to, ACR_GEN1_STAGE_PROBE_HALF, OURS_STEP_UP, ACR_GEN1_STAGE_AC_MASK, &fy) ||
        fy < to[1] - OURS_STEP_UP || fy - to[1] > OURS_STEP_DOWN) { unit_hit_turn(u); return 1; }
    if (blocked) unit_hit_turn(u);
    u->x += step[0] * 64;
    u->z += step[2] * 64;
    u->y = fy * 64;
    unit_fence(b, u);
    return blocked;
}

/* One tick of walking way `d` (OURS_*): by the animation's root motion
 * when its motion set has a track, else at its speed. 1 when stopped. */
static int ours_walk(acr_gen1_battle *b, acr_gen1_unit *u, int d) {
    static const int16_t k_way[5] = { 0, 0, 2048, -1024, 1024 };
    const uint8_t a = u->o_anim[d];
    const acr_gen1_root_track *t = a ? unit_track(u, a) : NULL;
    if (u->anim != a) unit_set_anim(u, a);
    if (d == OURS_IDLE) { ++u->anim_frame; return 0; }
    /* a track that goes this way (the forward walk standing in for a missing
     * side walk doesn't): root motion */
    int32_t dir_ok = 0;
    if (t && t->length && t->count) {
        const acr_gen1_root_key *k = &t->keys[t->count - 1];
        const int32_t way[5] = { 0, -k->z, k->z, k->x, -k->x };
        dir_ok = way[d] > 0;
    }
    if (!dir_ok) {
        ++u->anim_frame;
        const int32_t sp = u->o_speed[d] ? u->o_speed[d] : k_ours_cls[u->o_cls].speed;
        int32_t dx = acr_gen1_sin((uint16_t)((u->yaw + k_way[d]) & 4095)) * sp / 4096;
        int32_t dz = acr_gen1_cos((uint16_t)((u->yaw + k_way[d]) & 4095)) * sp / 4096;
        return ours_move(b, u, dx, dz);
    }
    if (!u->span_left) {
        if (u->anim_frame >= t->length) u->anim_frame = 0;
        int32_t dd[3];
        unsigned frames;
        if (!acr_gen1_root_span(t, u->anim_frame, dd, &frames)) { ++u->anim_frame; return 0; }
        const int32_t s = acr_gen1_sin(u->yaw), c = acr_gen1_cos(u->yaw);
        const int32_t fwd = -dd[2], left = dd[0];
        const int32_t wx = (int32_t)(((int64_t)fwd * s - (int64_t)left * c) / 4096);
        const int32_t wz = (int32_t)(((int64_t)fwd * c + (int64_t)left * s) / 4096);
        acr_gen1_stepper_init(&u->step[0], (int)frames, unit_div_round(wx, 4));
        acr_gen1_stepper_init(&u->step[1], (int)frames, unit_div_round(wz, 4));
        u->span_left = (uint16_t)frames;
    }
    const int32_t dx = acr_gen1_stepper_next(&u->step[0]), dz = acr_gen1_stepper_next(&u->step[1]);
    ++u->anim_frame;
    --u->span_left;
    return ours_move(b, u, dx, dz);
}

/* ---- Unit tactics ----
 * Owner, 2026-12-17 (autonomous improvement night): make our own mission
 * AI smarter: units use cover, flank, fall back when hurt, focus fire and
 * call for help, with the difficulty kept fair. All ours, not the disc's,
 * and only in our mission files (tactics_on; `ai = "classic"` or the
 * platform's ACR_AI_CLASSIC=1 plays the AI as before). Nothing here changes
 * damage, AP, reach or fire rates: only where units stand and whom they aim
 * at. Way back: docs/CHANGELOG.md, 2026-12-17 "Unit tactics".
 * - Fall back: a walker, heavy, glider, vehicle, flyer, hover or AC unit
 *   that drops under TAC_FLEE_PCT of its AP backs off for TAC_FLEE_TICKS
 *   (still facing and firing), once a fight. Turrets and creatures don't.
 * - Call for help: a unit hit (at most every TAC_HELP_CD ticks) names its
 *   attacker to its side's units within TAC_HELP_R; for TAC_ALERT ticks
 *   they favour that target (unit_pick halves its score).
 * - Focus fire: a hurt enemy scores up to TAC_HURT_PULL percent nearer in
 *   unit_pick, so a squad finishes what it started (team-mate sharing as
 *   before still spreads them over the player and the allies).
 * - Flank: one walker, glider or vehicle in three keeps circling its
 *   target's side instead of holding (each next one the other way: pincers).
 * - Cover: a walker, heavy or glider in its range band whose gun is
 *   reloading (TAC_DUCK_WAIT ticks or more) steps sideways behind cover
 *   when a step or two that way (TAC_PEEK each) puts the map between it and its
 *   target; reloaded, it steps back out (peeks). One that can't see its
 *   target steps the way that has a line, else comes forward. AC units do
 *   the same round their target (BALANCED, SNIPER, COVER and RESERVE).
 *   Boss ACs keep their own pattern: they only call for help. */
#define TAC_FLEE_PCT    30       /* percent of its AP */
#define TAC_FLEE_TICKS  130      /* about 6 s at 22 ticks a second */
#define TAC_FLEE_FAR    2500     /* this far past its band (AC units: past where it is) */
#define TAC_FLEE_MAX    8000     /* but no farther off its target than this (or where it is) */
#define TAC_HELP_R      7000
#define TAC_HELP_CD     110
#define TAC_ALERT       180
#define TAC_PEEK        520      /* world units sideways a cover spot is looked for */
#define TAC_DUCK_WAIT   28       /* gun wait left worth ducking for (AC units: TAC_ACU_DUCK_WAIT) */
#define TAC_ACU_DUCK_WAIT 25
#define TAC_FLANK_EVERY 3

/* 1 when the map stops a line from `a` to `e` (world units), as unit_sees:
 * breakables don't hide. */
static int tactics_blocked(const acr_gen1_battle *b, const int32_t a[3], const int32_t e[3]) {
    if (!b->stage) return 0;
    int32_t hit_t;
    int area = -1;
    if (!acr_gen1_stage_segment_area(b->stage, a, e, &hit_t, &area)) return 0;
    if (area < 0) return 1;
    for (int i = 0; i < b->gim.breakables; ++i)
        if (b->gim.breakable[i].area == area) return 0;
    return 1;
}

/* Would its target see it `dx`, `dz` world units from where it stands
 * (its chest, 2/3 up)? */
static int tactics_seen_from(const acr_gen1_battle *b, const acr_gen1_unit *u, const tview *t, int32_t dx, int32_t dz) {
    const int32_t e[3] = { t->x / 64, (t->y - t->up) / 64, t->z / 64 };
    const int32_t p[3] = { u->x / 64 + dx, u->y / 64 - (int32_t)u->height * 2 / 3, u->z / 64 + dz };
    return !tactics_blocked(b, e, p);
}

/* Every tick: the clocks. */
static void tactics_tick(acr_gen1_unit *u) {
    if (u->o_flee) --u->o_flee;
    if (u->o_alert && !--u->o_alert) u->o_focus = 0;
    if (u->o_help_cd) --u->o_help_cd;
}

/* Every think: hits since its last look; falling back, calling for help. */
static void tactics_look(acr_gen1_battle *b, int ui, int can_flee) {
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->o_ap_seen) {                             /* its first look */
        u->o_ap_seen = u->ap > 0 ? u->ap : 1;
        if (!u->acu && ui % TAC_FLANK_EVERY == 1 &&
            (u->o_cls == ACR_GEN1_OURS_WALKER || u->o_cls == ACR_GEN1_OURS_GLIDER || u->o_cls == ACR_GEN1_OURS_VEHICLE)) {
            u->o_role = 1;
            u->o_side = (uint8_t)((ui / TAC_FLANK_EVERY) & 1);
        }
        return;
    }
    const int hurt = u->ap < u->o_ap_seen;
    u->o_ap_seen = u->ap > 0 ? u->ap : 1;
    if (!hurt || u->ap <= 0) return;
    if (can_flee && !u->o_fled && u->ap_max > 0 && (int64_t)u->ap * 100 < (int64_t)u->ap_max * TAC_FLEE_PCT) {
        u->o_fled = 1;
        u->o_flee = TAC_FLEE_TICKS;
        u->o_duck = 0;
        ++b->tactics.flee;
    }
    const int by = u->hit_by;
    tview v;
    if (u->o_help_cd || by < 0 || team_of(b, by) == (u->team & 1) || !view_of(b, by, &v) || !v.alive) return;
    u->o_help_cd = TAC_HELP_CD;
    ++b->tactics.help;
    for (int k = 0; k < b->units; ++k) {
        acr_gen1_unit *o = &b->unit[k];
        if (!o->active || o->down || o->ap <= 0 || o->brain != ACR_GEN1_BRAIN_OURS || (o->team & 1) != (u->team & 1)) continue;
        const int64_t dx = (o->x - u->x) / 64, dz = (o->z - u->z) / 64;
        if (dx * dx + dz * dz > (int64_t)TAC_HELP_R * TAC_HELP_R) continue;
        if (k != ui && o->target != by) ++b->tactics.answered;
        o->o_focus = (uint8_t)(by + 1);
        o->o_alert = TAC_ALERT;
    }
}

/* Which way to go this think for a ground unit of ours (walkers, heavies,
 * gliders, vehicles), before the plain range band; 0 = the band decides. */
static int tactics_decide(acr_gen1_battle *b, acr_gen1_unit *u, const tview *t) {
    const int cls = u->o_cls;
    if (!t || cls == ACR_GEN1_OURS_TURRET || cls == ACR_GEN1_OURS_CREATURE || cls == ACR_GEN1_OURS_FLYER ||
        cls == ACR_GEN1_OURS_HOVER)
        return 0;
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    const int32_t d = ours_dist(u, t);
    if (u->o_flee) {                                  /* falling back, still facing it */
        const int32_t to = w->far_ + TAC_FLEE_FAR < TAC_FLEE_MAX ? w->far_ + TAC_FLEE_FAR : TAC_FLEE_MAX;
        if (d >= to) u->o_move = OURS_IDLE;
        else if (cls != ACR_GEN1_OURS_VEHICLE && urand(b, 100) < 25) u->o_move = u->o_side ? OURS_RIGHT : OURS_LEFT;
        else u->o_move = OURS_BACK;
        return 1;
    }
    if (d > w->far_ || d < w->near_) { u->o_duck = 0; return 0; }
    if (cls != ACR_GEN1_OURS_VEHICLE) {
        /* a step either way: right is its facing + 1024 (ours_walk) */
        const int32_t rx = acr_gen1_sin((uint16_t)((u->yaw + 1024) & 4095)) * TAC_PEEK / 4096;
        const int32_t rz = acr_gen1_cos((uint16_t)((u->yaw + 1024) & 4095)) * TAC_PEEK / 4096;
        if (u->los && u->timer >= TAC_DUCK_WAIT && !u->burst) {
            const int first = (int)(urand(b, 2));     /* which side it tries first; a step, then two */
            for (int i = 0; i < 4; ++i) {
                const int right = (first + i) & 1, far = 1 + i / 2;
                if (tactics_seen_from(b, u, t, (right ? rx : -rx) * far, (right ? rz : -rz) * far)) continue;
                u->o_move = right ? OURS_RIGHT : OURS_LEFT;
                u->o_side = (uint8_t)right;
                u->o_duck = 1;
                ++b->tactics.duck;
                return 1;
            }
        } else if (!u->los) {
            if (u->o_duck && u->timer < TAC_DUCK_WAIT / 2) {   /* about reloaded: back out the way it came */
                u->o_side ^= 1;
                u->o_move = u->o_side ? OURS_RIGHT : OURS_LEFT;
                u->o_duck = 0;
                ++b->tactics.peek;
                return 1;
            }
            if (u->o_duck) { u->o_move = OURS_IDLE; return 1; }   /* stays in cover while it reloads */
            for (int right = 0; right < 2; ++right)
                if (tactics_seen_from(b, u, t, right ? rx : -rx, right ? rz : -rz)) {
                    u->o_move = right ? OURS_RIGHT : OURS_LEFT;
                    u->o_side = (uint8_t)right;
                    return 1;
                }
            u->o_move = OURS_FWD;
            return 1;
        }
    }
    u->o_duck = 0;
    if (u->o_role) { u->o_move = u->o_side ? OURS_RIGHT : OURS_LEFT; return 1; }   /* a flanker keeps circling */
    return 0;
}

/* Which way to go, every think: the range band. */
static void ours_decide(acr_gen1_battle *b, acr_gen1_unit *u, const tview *t) {
    if (tactics_on(b) && tactics_decide(b, u, t)) return;
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    if (!t) { u->o_move = OURS_IDLE; return; }
    const int32_t d = ours_dist(u, t);
    if (u->o_cls == ACR_GEN1_OURS_CREATURE) { u->o_move = d > w->far_ ? OURS_FWD : OURS_IDLE; return; }
    if (d > w->far_) u->o_move = OURS_FWD;
    else if (d < w->near_) u->o_move = OURS_BACK;
    else if (urand(b, 100) < k_ours_cls[u->o_cls].side_pct) {
        if (urand(b, 100) < 30) u->o_side ^= 1;          /* now and then the other way */
        u->o_move = u->o_side ? OURS_RIGHT : OURS_LEFT;
    } else u->o_move = urand(b, 100) < 50 ? OURS_IDLE : OURS_FWD;
}

/* A missile pair or the gun's burst, as the weapon is (unit_launch). */
static void ours_launch(acr_gen1_battle *b, int ui, int missile, uint16_t yaw, int16_t pitch) {
    acr_gen1_unit *u = &b->unit[ui];
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    kind_rule k;
    memset(&k, 0, sizeof k);
    k.speed = w->speed ? w->speed : 800;
    k.range = w->range;
    k.missile = (uint8_t)(missile ? 4 : 0);
    const int32_t side = (u->side & 2 ? 1 : -1) * (int32_t)u->half / 2;
    u->side ^= 2;
    unit_launch(b, ui, &k, yaw, missile ? (int16_t)(pitch + 160) : pitch, side);
}

/* Aim and fire, every tick. */
static void ours_gun(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    const ours_cls *c = &k_ours_cls[u->o_cls];
    if (u->timer) --u->timer;
    if (!t || !u->attack) {
        u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, 0, c->gun_turn);
        u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, 0, c->gun_turn);
        u->burst = 0;
        return;
    }
    int32_t m[3];
    unit_muzzle(u, 0, m);
    const int64_t dx = (t->x - m[0]) / 64, dy = (t->y - t->up - m[1]) / 64, dz = (t->z - m[2]) / 64;
    const int32_t dist = (int32_t)isqrt64((uint64_t)(dx * dx + dy * dy + dz * dz));
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, dy, dz, &yaw, &pitch);
    int32_t to_yaw = wrap((int32_t)yaw - u->yaw);
    const int in_reach = dist <= w->range && to_yaw >= -c->gun_yaw && to_yaw <= c->gun_yaw;
    if (to_yaw > c->gun_yaw) to_yaw = c->gun_yaw;
    if (to_yaw < -c->gun_yaw) to_yaw = -c->gun_yaw;
    const int32_t oy = u->gun_yaw, op = u->gun_pitch;
    u->gun_yaw = (int16_t)turn_toward(u->gun_yaw, in_reach ? to_yaw : 0, c->gun_turn);
    u->gun_pitch = (int16_t)turn_toward(u->gun_pitch, in_reach ? pitch : 0, c->gun_turn);
    if (!u->los_timer || !--u->los_timer) {
        static const kind_rule k_los;                 /* no ship of its own to see through */
        u->los = (uint8_t)unit_sees(b, u, &k_los, t);
        u->los_timer = OURS_LOS_EVERY;
    }
    const int on_aim = in_reach && u->los && u->gun_yaw - oy > -(int32_t)c->gun_turn && u->gun_yaw - oy < c->gun_turn &&
                       u->gun_pitch - op > -(int32_t)c->gun_turn && u->gun_pitch - op < c->gun_turn;
    const uint16_t gy = (uint16_t)((u->yaw + u->gun_yaw) & 4095);
    if (u->burst) {                                  /* a burst goes on while it can see */
        if (!u->los) { u->burst = 0; return; }
        if (u->burst % (u->o_volley ? 8 : w->gap) == 0) ours_launch(b, ui, u->o_volley, gy, u->gun_pitch);
        if (!--u->burst) {
            u->timer = (uint16_t)(w->wait + (w->wait_rand ? urand(b, w->wait_rand + 1) : 0));
            u->o_volley = 0;
        }
        return;
    }
    if (u->timer || !on_aim) return;
    const int missile_only = u->o_wpn == ACR_GEN1_OWPN_MISSILE;
    u->o_volley = (uint8_t)(missile_only ||
                            (u->o_wpn == ACR_GEN1_OWPN_GUN_MISSILE && ++u->o_bursts % OURS_MISSILE_EVERY == 0 &&
                             dist > 1500));
    u->burst = (uint8_t)(u->o_volley ? 2 * 8 : w->shots * w->gap);
}

/* Flyers and hovers: a height over the ground, circling the target. */
static void ours_fly(acr_gen1_battle *b, acr_gen1_unit *u, const tview *t) {
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    const ours_cls *c = &k_ours_cls[u->o_cls];
    int32_t want_x = 0, want_z = 0;
    if (t) {
        const int32_t d = ours_dist(u, t);
        int32_t r = (w->near_ + w->far_) / 2;
        if (u->o_flee) r = w->far_ + TAC_FLEE_FAR < TAC_FLEE_MAX ? w->far_ + TAC_FLEE_FAR : r > TAC_FLEE_MAX ? r : TAC_FLEE_MAX;
        const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
        const int32_t len = d > 0 ? d : 1;
        /* around it (its side picks the way), and in or out toward the radius */
        const int32_t tx = (int32_t)(u->o_side ? -dz : dz) * 4096 / len, tz = (int32_t)(u->o_side ? dx : -dx) * 4096 / len;
        const int32_t radial = d > r + 600 ? 4096 : d < r - 600 ? -4096 : (d - r) * 4096 / 600;
        const int32_t rx = (int32_t)(dx * radial / len), rz = (int32_t)(dz * radial / len);
        want_x = (tx + rx) * c->speed / 6000;
        want_z = (tz + rz) * c->speed / 6000;
        uint16_t yaw;
        int16_t pitch;
        dir_of(dx, 0, dz, &yaw, &pitch);
        u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, c->face) & 4095);
    }
    u->fvx = (int16_t)turn_toward(u->fvx, want_x, OURS_FLY_ACCEL);
    u->fvz = (int16_t)turn_toward(u->fvz, want_z, OURS_FLY_ACCEL);
    /* the height: over the ground below it, and not far under its target */
    int32_t fy = 0, goal = u->y / 64;
    if (ours_floor(b, u, &fy)) goal = fy - u->o_alt;
    else if (t) goal = t->y / 64 - u->o_alt;
    if (t && u->o_cls == ACR_GEN1_OURS_FLYER && goal > t->y / 64 - 600) goal = t->y / 64 - 600;
    int32_t vy = (goal - u->y / 64) / 16;
    if (vy > 30) vy = 30;
    if (vy < -30) vy = -30;
    if (b->stage) {
        int32_t step[3] = { u->fvx, 0, u->fvz };
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        acr_gen1_stage_move(b->stage, pos, step, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
        if (step[0] != u->fvx || step[2] != u->fvz) u->o_side ^= 1;   /* met a wall: the other way round */
        u->x += step[0] * 64;
        u->z += step[2] * 64;
    } else {
        u->x += u->fvx * 64;
        u->z += u->fvz * 64;
    }
    u->y += vy * 64;
    if (ours_floor(b, u, &fy) && u->y / 64 > fy - 60) u->y = (fy - 60) * 64;   /* never under the ground */
    unit_fence(b, u);
    ++u->anim_frame;
}

/* Vehicles: turn the body toward where it drives; forward or back. */
static void ours_drive(acr_gen1_battle *b, acr_gen1_unit *u, const tview *t) {
    const ours_cls *c = &k_ours_cls[u->o_cls];
    if (!t || u->o_move == OURS_IDLE) { ++u->anim_frame; return; }
    const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
    uint16_t yaw;
    int16_t pitch;
    dir_of(dx, 0, dz, &yaw, &pitch);
    int32_t aim = yaw;
    if (u->o_move == OURS_LEFT || u->o_move == OURS_RIGHT) aim += u->o_move == OURS_LEFT ? -700 : 700;
    u->yaw = (uint16_t)(turn_toward(u->yaw, aim, c->face) & 4095);
    const int d = u->o_move == OURS_BACK ? OURS_BACK : OURS_FWD;
    if (ours_walk(b, u, d)) u->o_side ^= 1;
}

static void ours_tick(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    const ours_cls *c = &k_ours_cls[u->o_cls];
    const ours_wpn *w = &k_ours_wpn[u->o_wpn];
    {
        tview cur;
        const int have = u->target >= 0 && view_of(b, u->target, &cur) && cur.alive;
        if (!have || unit_thinks(b, ui)) {
            const int32_t wake = u->o_cls == ACR_GEN1_OURS_TURRET ? w->range + w->range / 8 : 0;
            u->target = (int8_t)unit_pick(b, ui, wake);
        }
    }
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    const int tac = tactics_on(b);
    if (tac) tactics_tick(u);
    if (u->o_ticks) --u->o_ticks;
    else {
        if (tac) tactics_look(b, ui, u->o_cls != ACR_GEN1_OURS_TURRET && u->o_cls != ACR_GEN1_OURS_CREATURE);
        ours_decide(b, u, t);
        u->o_ticks = (uint8_t)(OURS_THINK + urand(b, OURS_THINK));
    }
    switch (u->o_cls) {
    case ACR_GEN1_OURS_TURRET:
        if (t) {
            uint16_t yaw;
            int16_t pitch;
            dir_of((t->x - u->x) / 64, 0, (t->z - u->z) / 64, &yaw, &pitch);
            if (ours_dist(u, t) <= w->range + w->range / 8) u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, c->face) & 4095);
        }
        ++u->anim_frame;
        break;
    case ACR_GEN1_OURS_FLYER:
    case ACR_GEN1_OURS_HOVER:
        ours_fly(b, u, t);
        break;
    case ACR_GEN1_OURS_VEHICLE:
        ours_drive(b, u, t);
        break;
    default:                                         /* walkers, heavies, gliders, creatures */
        if (t) {
            uint16_t yaw;
            int16_t pitch;
            dir_of((t->x - u->x) / 64, 0, (t->z - u->z) / 64, &yaw, &pitch);
            u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, c->face) & 4095);
        }
        if (ours_walk(b, u, t ? u->o_move : OURS_IDLE) && u->o_move != OURS_IDLE) {
            /* stopped by a wall or a ledge: the other side, or stand */
            u->o_side ^= 1;
            u->o_move = u->o_move == OURS_LEFT || u->o_move == OURS_RIGHT ? (u->o_side ? OURS_RIGHT : OURS_LEFT) : OURS_IDLE;
        }
        break;
    }
    ours_gun(b, ui, t);
}

/* ---- AC units ----
 * Owner, 2026-12-10: "Let's look into stream lining the process to convert
 * AC's into AC bodied units into single player. accurately depicting an AC
 * isn't as important in a mission format ... If we can have a convincing
 * enough AC-body enemy, it might be good enough", and "I want missions where
 * I can fight several AC groups or pairs with their own strategies built
 * into the gameplay". So a mission file's `ac_unit` line is an AC build
 * played as a unit: lighter than a fighter (no energy gauge, weight, lock
 * build-up or part-exact moves), so a mission can field many, but it walks,
 * ground boosts, hops and fires its own hand and back weapons, and is drawn
 * with the build's own model and paint. Nothing here is the disc's: the
 * numbers are ours, picked to read well (tune them here).
 * - It always faces its target and moves around it: walking when the spot
 *   it heads for is near, ground boosting when it is far, with now and then
 *   a short sideways boost (a dodge), and a hop over what stops it.
 * - Its tactic picks that spot (every think, 16-31 ticks):
 *   BALANCED keeps 1,800-4,500 off and circles; RUSH closes to 500-1,600
 *   and dodges often; SNIPER keeps 4,500-8,000 and hardly moves;
 *   FLANK works round to its target's side (each member of a group takes
 *   the other side from the one before: a pair closes in as a pincer);
 *   COVER keeps behind its group's leader, 3,500-6,500 off the target;
 *   RESERVE (2026-12-14) hangs back 6,000-8,500 off while any AC unit
 *   of its side with another tactic still stands, its hand weapon quiet
 *   and a missile pair now and then (ACU_RESERVE_WAIT), then fights as
 *   BALANCED. Owner: "One group engages while the other 3 sit back and
 *   occasionally fire missiles off until the first group is beat".
 * - A group (`group` > 0) fights its leader's target: the first member of
 *   the group still standing picks, the others follow.
 * - Hand weapon: bursts as our enemy AI's (k_ours_wpn) when it sees its
 *   target in reach, shots led a little; back weapon: missile pairs (or a
 *   cannon shot, standing) on their own clock. Attack and impact are the
 *   build's weapons' (the platform applies the file's squad_damage). */
typedef struct acu_band { int16_t near_, far_; uint8_t drift, dodge, boost_off; } acu_band;
static const acu_band k_acu_band[ACR_GEN1_ACU_TACTICS] = {
    /*                         near   far  drift dodge% boost when this far off (x100) */
    [ACR_GEN1_ACU_BALANCED] = { 1800, 4500, 110, 18, 15 },
    [ACR_GEN1_ACU_RUSH]     = {  500, 1600,  60, 30,  8 },
    [ACR_GEN1_ACU_SNIPER]   = { 4500, 8000,  40,  8, 25 },
    [ACR_GEN1_ACU_FLANK]    = { 1500, 3500, 150, 20, 10 },
    [ACR_GEN1_ACU_COVER]    = { 3500, 6500,  60, 12, 15 },
    [ACR_GEN1_ACU_RESERVE]  = { 6000, 8500,  30,  4, 30 },   /* while held back (acu_held) */
};
static const char *const k_acu_names[ACR_GEN1_ACU_TACTICS] = { "BALANCED", "RUSH", "SNIPER", "FLANK", "COVER", "RESERVE" };
#define ACU_FACE        64     /* body turn a tick toward its target */
#define ACU_ACCEL_WALK  6      /* world units a tick, a tick */
#define ACU_ACCEL_BOOST 10
#define ACU_GRAVITY     4      /* world units a tick, a tick (the ACs' 256 / 64) */
#define ACU_FALL_MAX    150
#define ACU_HOP         62     /* a hop's take-off, world units a tick (about 480 up) */
#define ACU_STEP_UP     160
#define ACU_DODGE_TICKS 18
#define ACU_BACK_WAIT   110    /* ticks between missile pairs (+ up to 60) */
#define ACU_CANNON_WAIT 140
#define ACU_RESERVE_WAIT 260   /* held back: ticks between missile pairs (+ up to 120) */
#define ACU_HOP_PCT     2      /* a hop's chance a think (rushers and flankers x3); 4 / 12 before 2026-12-14 */

static int32_t acu_approach(int32_t cur, int32_t to, int32_t step) {
    return cur < to - step ? cur + step : cur > to + step ? cur - step : to;
}

int acr_gen1_acu_tactic(const char *name) {
    for (int k = 0; name && k < ACR_GEN1_ACU_TACTICS; ++k)
        if (!strcmp(name, k_acu_names[k])) return k;
    return -1;
}
const char *acr_gen1_acu_tactic_name(int tactic) {
    return tactic >= 0 && tactic < ACR_GEN1_ACU_TACTICS ? k_acu_names[tactic] : "?";
}

void acr_gen1_unit_set_acu(acr_gen1_battle *b, int ui) {
    if (ui < 0 || ui >= b->units || !b->unit[ui].acu) return;
    acr_gen1_unit *u = &b->unit[ui];
    u->brain = ACR_GEN1_BRAIN_OURS;
    u->eac = NULL;
    u->o_cls = ACR_GEN1_OURS_NONE;
    if (u->a_tactic >= ACR_GEN1_ACU_TACTICS) u->a_tactic = ACR_GEN1_ACU_BALANCED;
    u->o_side = (uint8_t)(rnd(b) & 1);
    u->a_think = (uint16_t)(ui & 15);
    u->a_vx = u->a_vy = u->a_vz = 0;
    u->a_air = u->a_burst = u->a_volley = u->a_dodge = 0;
    u->a_hand_timer = (uint16_t)(30 + urand(b, 40));
    u->a_back_timer = (uint16_t)(60 + urand(b, 60));
    u->a_goal_x = u->x / 64;
    u->a_goal_z = u->z / 64;
    u->a_pose = ACR_GEN1_ACU_POSE_STAND;
    if (u->a_boss > ACR_GEN1_BOSS_PATTERNS) u->a_boss = 0;
    u->a_phase = 1;
    u->a_move = u->a_move_n = u->a_move_i = 0;
    u->a_calls = 0;
    u->a_move_t = 0;
    u->a_move_cd = (uint16_t)(u->a_boss ? 220 + urand(b, 40) : 0);   /* a boss's first special move: 10-12 s in (after the intro) */
    u->los = 0;
    u->los_timer = 0;
    u->target = -1;
    if (!u->a_walk) u->a_walk = ACR_GEN1_WALK_PACE;
    if (u->a_boost < u->a_walk) u->a_boost = u->a_walk;
}

/* Its group's leader: the first standing unit of its group (itself if
 * none before it, or no group). */
static int acu_leader(const acr_gen1_battle *b, int ui) {
    const acr_gen1_unit *u = &b->unit[ui];
    if (!u->a_group) return ui;
    for (int k = 0; k < ui; ++k) {
        const acr_gen1_unit *o = &b->unit[k];
        if (o->acu && o->a_group == u->a_group && (o->team & 1) == (u->team & 1) && o->active && !o->down && o->ap > 0)
            return k;
    }
    return ui;
}

/* Its place among its group's standing members (0 = the leader). */
static int acu_rank(const acr_gen1_battle *b, int ui) {
    const acr_gen1_unit *u = &b->unit[ui];
    int r = 0;
    for (int k = 0; u->a_group && k < ui; ++k) {
        const acr_gen1_unit *o = &b->unit[k];
        r += o->acu && o->a_group == u->a_group && (o->team & 1) == (u->team & 1) && o->active && !o->down && o->ap > 0;
    }
    return r;
}

/* A RESERVE unit while an AC unit of its side with another tactic still
 * stands: it hangs back (see the top of this part). */
static int acu_held(const acr_gen1_battle *b, const acr_gen1_unit *u) {
    if (u->a_tactic != ACR_GEN1_ACU_RESERVE) return 0;
    for (int k = 0; k < b->units; ++k) {
        const acr_gen1_unit *o = &b->unit[k];
        if (o->acu && o->a_tactic != ACR_GEN1_ACU_RESERVE && (o->team & 1) == (u->team & 1) && o->active && !o->down &&
            o->ap > 0)
            return 1;
    }
    return 0;
}
/* ---- Boss ACs ----
 * Owner, 2026-12-16 ("let's queue up a lot of improvements ... I want to be
 * surprised"), picked from a list: "Boss ACs: a few big story-style
 * showdowns against an AC with unique patterns and its own music". A
 * mission file's `boss` line is an AC unit (as `ac_unit`, see "AC units"
 * below) with a pattern in place of a tactic. Ours, not the disc's:
 * - Three phases: it starts in phase 1; past two thirds of its AP it moves
 *   to phase 2, past one third to phase 3 (one phase a tick, so a big hit
 *   still shows both). Each change: it breaks off (a short boost away from
 *   you, BREAK), raises the mission's flag "boss2" / "boss3" (a file's
 *   `trigger = ["boss", 2, ...]` waits on it: escorts, radio lines) and the
 *   platform shows its pilot's line and may change the song.
 * - Each phase of a pattern has a tactic (how it moves between moves, as
 *   an AC unit's), a speed (percent of its build's walk and boost) and a
 *   set of special moves it picks from in turn, one every `cd` ticks
 *   (+ up to a quarter more). Every special move opens with a tell (it
 *   stops or turns to you; the HUD flashes a warning: acr_gen1_boss_warning)
 *   so it can be read and dodged:
 *   SALVO    plants, then a fan of `salvo` missiles one every 3 ticks
 *            (its back weapon's attack; any back weapon, or its hand's);
 *   CHARGE   a straight boost at where you are (x1.6 its boost), its hand
 *            weapon firing as it closes; it ends short of you or at a wall;
 *   SUPPRESS plants and holds its hand weapon down for 3 s, sliding a
 *            little sideways (its bursts' waits left out);
 *   SKYFALL  boosts straight up (about 1,000), hangs there 1.5 s firing a
 *            missile pair and its hand weapon down at you, then drops
 *            (only where nothing is overhead: indoors it picks another);
 *   BREAK    the phase change's break-off (no tell, no firing).
 * - STORM: a missile artillery AC (SNIPER, then BALANCED, then RUSH; fans
 *   of 4, 6, 8; skyfalls from phase 2, charges in phase 3).
 *   PHANTOM: a fast duelist (FLANK, then RUSH; charges, skyfalls in
 *   phase 2, faster every phase, double charges in phase 3).
 *   BASTION: a heavy gunner (SNIPER, BALANCED, RUSH; suppressing fire,
 *   salvos from phase 2, charges in phase 3).
 * Second set (2026-12-17, coordinator's "add 3-4 more boss showdowns with
 * new patterns", C63-C66), with four more moves:
 *   SNIPE    plants and aims for 1.6 s (the longest tell, `!! SNIPER LOCK
 *            !!`), then one hand shot at 3x attack and 2x impact, led at
 *            where you are going: change direction as it fires;
 *   ORBIT    boosts round you about 2,200 out for 3 s, its hand weapon
 *            firing as it circles (`!! CIRCLING !!`);
 *   CALL     stands 1 s and calls help: raises the mission's flag "call1",
 *            "call2", "call3" in turn (a file's `trigger = ["call", n,
 *            ...]` spawns the escorts); after the third it fires a salvo
 *            instead;
 *   RETREAT  only when you are within 3,500: a boost straight away from
 *            you and a missile pair at the end (no warning: it is no
 *            threat); further off it skips to its next pick.
 *   HAWK: a sniper (SNIPER, SNIPER, BALANCED; snipes, falls back when you
 *   close in, salvos from phase 2, circles and skyfalls in phase 3).
 *   CYCLONE: a circling skirmisher (FLANK, RUSH, RUSH; orbits from the
 *   start, charges and salvos from phase 2, skyfalls in phase 3, fastest).
 *   WARDEN: a commander (COVER, SNIPER, BALANCED; calls its escorts in
 *   three times, suppressing fire and salvos between, snipes from phase
 *   2, charges in phase 3).
 *   REVENANT: a heavy that sheds its weight (BALANCED at 85% speed with
 *   slow salvos and snipes; RUSH with charges and orbits; RUSH at 150%
 *   with a move every 2.7 s). */
typedef struct boss_phase {
    uint8_t  tactic, speed;          /* ACR_GEN1_ACU_*; percent of its walk / boost */
    uint16_t cd;                     /* ticks between special moves (+ up to a quarter) */
    uint8_t  moves[4];               /* picked in turn */
    uint8_t  salvo;                  /* missiles in a SALVO */
} boss_phase;
#define BM_SALVO    ACR_GEN1_BOSS_MOVE_SALVO
#define BM_CHARGE   ACR_GEN1_BOSS_MOVE_CHARGE
#define BM_SUPPRESS ACR_GEN1_BOSS_MOVE_SUPPRESS
#define BM_SKYFALL  ACR_GEN1_BOSS_MOVE_SKYFALL
#define BM_SNIPE    ACR_GEN1_BOSS_MOVE_SNIPE
#define BM_ORBIT    ACR_GEN1_BOSS_MOVE_ORBIT
#define BM_CALL     ACR_GEN1_BOSS_MOVE_CALL
#define BM_RETREAT  ACR_GEN1_BOSS_MOVE_RETREAT
static const boss_phase k_boss[ACR_GEN1_BOSS_PATTERNS][3] = {
    [ACR_GEN1_BOSS_STORM] = {
        { ACR_GEN1_ACU_SNIPER,   100, 176, { BM_SALVO, BM_SALVO, BM_SALVO, BM_SALVO }, 4 },
        { ACR_GEN1_ACU_BALANCED, 110, 143, { BM_SALVO, BM_SKYFALL, BM_SALVO, BM_SALVO }, 6 },
        { ACR_GEN1_ACU_RUSH,     120, 100, { BM_SALVO, BM_SKYFALL, BM_CHARGE, BM_SALVO }, 8 },
    },
    [ACR_GEN1_BOSS_PHANTOM] = {
        { ACR_GEN1_ACU_FLANK,    110, 154, { BM_CHARGE, BM_CHARGE, BM_CHARGE, BM_CHARGE }, 4 },
        { ACR_GEN1_ACU_RUSH,     120, 121, { BM_CHARGE, BM_SKYFALL, BM_CHARGE, BM_SALVO }, 4 },
        { ACR_GEN1_ACU_RUSH,     135,  80, { BM_CHARGE, BM_CHARGE, BM_SKYFALL, BM_SALVO }, 6 },
    },
    [ACR_GEN1_BOSS_BASTION] = {
        { ACR_GEN1_ACU_SNIPER,    90, 176, { BM_SUPPRESS, BM_SUPPRESS, BM_SUPPRESS, BM_SUPPRESS }, 4 },
        { ACR_GEN1_ACU_BALANCED, 100, 132, { BM_SUPPRESS, BM_SALVO, BM_SUPPRESS, BM_SALVO }, 6 },
        { ACR_GEN1_ACU_RUSH,     115,  99, { BM_SUPPRESS, BM_CHARGE, BM_SALVO, BM_CHARGE }, 6 },
    },
    [ACR_GEN1_BOSS_HAWK] = {
        { ACR_GEN1_ACU_SNIPER,   100, 150, { BM_SNIPE, BM_RETREAT, BM_SNIPE, BM_RETREAT }, 4 },
        { ACR_GEN1_ACU_SNIPER,   110, 121, { BM_SNIPE, BM_RETREAT, BM_SALVO, BM_SNIPE }, 4 },
        { ACR_GEN1_ACU_BALANCED, 120,  92, { BM_SNIPE, BM_ORBIT, BM_SNIPE, BM_SKYFALL }, 6 },
    },
    [ACR_GEN1_BOSS_CYCLONE] = {
        { ACR_GEN1_ACU_FLANK,    110, 143, { BM_ORBIT, BM_ORBIT, BM_ORBIT, BM_ORBIT }, 4 },
        { ACR_GEN1_ACU_RUSH,     120, 110, { BM_ORBIT, BM_CHARGE, BM_ORBIT, BM_SALVO }, 4 },
        { ACR_GEN1_ACU_RUSH,     135,  77, { BM_ORBIT, BM_CHARGE, BM_SKYFALL, BM_ORBIT }, 6 },
    },
    [ACR_GEN1_BOSS_WARDEN] = {
        { ACR_GEN1_ACU_COVER,     95, 165, { BM_CALL, BM_SUPPRESS, BM_SALVO, BM_SUPPRESS }, 4 },
        { ACR_GEN1_ACU_SNIPER,   105, 132, { BM_CALL, BM_SNIPE, BM_SALVO, BM_SUPPRESS }, 6 },
        { ACR_GEN1_ACU_BALANCED, 115, 104, { BM_CALL, BM_CHARGE, BM_SUPPRESS, BM_SNIPE }, 6 },
    },
    [ACR_GEN1_BOSS_REVENANT] = {
        { ACR_GEN1_ACU_BALANCED,  85, 187, { BM_SALVO, BM_SNIPE, BM_SALVO, BM_SUPPRESS }, 4 },
        { ACR_GEN1_ACU_RUSH,     115, 110, { BM_CHARGE, BM_ORBIT, BM_SALVO, BM_CHARGE }, 6 },
        { ACR_GEN1_ACU_RUSH,     150,  60, { BM_CHARGE, BM_ORBIT, BM_CHARGE, BM_SKYFALL }, 8 },
    },
};
static const char *const k_boss_names[ACR_GEN1_BOSS_PATTERNS] = { "STORM", "PHANTOM", "BASTION", "HAWK", "CYCLONE",
                                                                   "WARDEN", "REVENANT" };
/* Ticks of each move's tell (it stops, or turns to you), as the HUD's warning. */
static const uint8_t k_boss_tell[ACR_GEN1_BOSS_MOVES] = { 0, 18, 12, 14, 8, 0, 36, 10, 20, 0 };
#define BOSS_CHARGE_TICKS   28     /* a charge's longest dash */
#define BOSS_CHARGE_NEAR    600    /* ... it stops this far short of you */
#define BOSS_SUPPRESS_TICKS 66     /* 3 s of fire */
#define BOSS_RISE_TICKS     14
#define BOSS_RISE_VY        70     /* world units a tick up: about 1,000 in all */
#define BOSS_HANG_TICKS     33
#define BOSS_BREAK_TICKS    24
#define BOSS_RECOVER        10     /* ticks it stands after a salvo, a charge or suppressing fire */
#define BOSS_SNIPE_RECOVER  14     /* ... after a sniper shot */
#define BOSS_ORBIT_TICKS    66     /* 3 s round you */
#define BOSS_ORBIT_R        2200   /* ... this far out */
#define BOSS_ORBIT_FAR      5000   /* further off it charges in instead */
#define BOSS_CALL_HOLD      10     /* it stands this long after a call */
#define BOSS_RETREAT_TICKS  26     /* a fall-back's boost */
#define BOSS_RETREAT_NEAR   3500   /* ... only when you are this close */

int acr_gen1_boss_pattern(const char *name) {
    for (int k = 0; name && k < ACR_GEN1_BOSS_PATTERNS; ++k)
        if (!strcmp(name, k_boss_names[k])) return k;
    return -1;
}
const char *acr_gen1_boss_pattern_name(int pattern) {
    return pattern >= 0 && pattern < ACR_GEN1_BOSS_PATTERNS ? k_boss_names[pattern] : "?";
}
int acr_gen1_boss_warning(const acr_gen1_unit *u) {
    if (!u || !u->a_boss || !u->a_move || u->a_move >= ACR_GEN1_BOSS_MOVES || u->down || !u->active) return 0;
    return u->a_move_t < k_boss_tell[u->a_move] ? u->a_move : 0;
}
static const boss_phase *boss_now(const acr_gen1_unit *u) {
    if (!u->a_boss || u->a_boss > ACR_GEN1_BOSS_PATTERNS) return NULL;
    const int ph = u->a_phase < 1 ? 1 : u->a_phase > 3 ? 3 : u->a_phase;
    return &k_boss[u->a_boss - 1][ph - 1];
}

/* The tactic it plays now: a RESERVE unit no longer held fights BALANCED;
 * a boss its phase's. */
static int acu_tactic_now(const acr_gen1_battle *b, const acr_gen1_unit *u) {
    const boss_phase *bp = boss_now(u);
    if (bp) return bp->tactic;
    return u->a_tactic == ACR_GEN1_ACU_RESERVE && !acu_held(b, u) ? ACR_GEN1_ACU_BALANCED : u->a_tactic;
}

/* The spot at `dist` off the target, `angle` (4096 a turn) round it. */
static void acu_round(const tview *t, uint16_t angle, int32_t dist, int32_t *x, int32_t *z) {
    *x = t->x / 64 + (int32_t)((int64_t)acr_gen1_sin(angle) * dist / 4096);
    *z = t->z / 64 + (int32_t)((int64_t)acr_gen1_cos(angle) * dist / 4096);
}

/* Where to head now (every think), by its tactic. */
static void acu_decide(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    const int tactic = acu_tactic_now(b, u);
    const acu_band *bd = &k_acu_band[tactic];
    if (!t) { u->a_goal_x = u->x / 64; u->a_goal_z = u->z / 64; return; }
    const int64_t dx = u->x / 64 - t->x / 64, dz = u->z / 64 - t->z / 64;
    const int32_t d = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    const uint16_t bearing = angle_of(dx, dz);           /* from the target to it */
    if (urand(b, 100) < 25 && !(u->a_boss && (!u->los || u->a_move))) u->o_side ^= 1;   /* now and then the other way round (a boss looking for a line, or in a special move, keeps its way) */
    const int32_t side = u->o_side ? 1 : -1;
    int32_t want = d < bd->near_ ? bd->near_ + 300 : d > bd->far_ ? (bd->near_ + bd->far_) / 2 : d;
    int32_t angle = bearing + side * bd->drift * (8 + urand(b, 8)) / 8;
    if (u->a_boss && !u->los) {   /* a boss that can't see you works round whatever is between (C52's mound) */
        angle = bearing + side * 700;
        want = d > bd->far_ ? bd->far_ : d < 2500 ? 2500 : d;
    }
    const int lead = acu_leader(b, ui);
    if (tactic == ACR_GEN1_ACU_FLANK) {
        /* the target's side: its facing (a fighter's, else where it came from) +-90 degrees */
        uint16_t face = 0;
        const int tid = u->target;
        if (tid >= 0 && tid < ACR_GEN1_MAX_FIGHTERS) face = b->f[tid].ac.yaw;
        else face = angle_of(t->x - t->px, t->z - t->pz);
        const int32_t s = (acu_rank(b, ui) & 1) ? 1 : -1;          /* a pair: one each side */
        const int32_t goal = face + s * 1100;
        const int32_t off = wrap(goal - (int32_t)bearing);
        angle = bearing + (off > 500 ? 500 : off < -500 ? -500 : off);
        want = (bd->near_ + bd->far_) / 2;
    } else if (tactic == ACR_GEN1_ACU_COVER && lead != ui) {
        /* behind its leader as the target sees it, a little to one side */
        const acr_gen1_unit *l = &b->unit[lead];
        const int64_t lx = l->x / 64 - t->x / 64, lz = l->z / 64 - t->z / 64;
        const int32_t ld = (int32_t)isqrt64((uint64_t)(lx * lx + lz * lz));
        const uint16_t lb = angle_of(lx, lz);
        int32_t back = ld + 1400;
        if (back < bd->near_) back = bd->near_;
        if (back > bd->far_) back = bd->far_;
        angle = lb + (acu_rank(b, ui) & 1 ? 350 : -350);
        want = back;
    }
    acu_round(t, (uint16_t)(angle & 4095), want, &u->a_goal_x, &u->a_goal_z);
    if (u->a_move) return;                                /* a boss in a special move: it has its own steps */
    /* a dodge: a short sideways boost */
    if (!u->a_dodge && !u->a_air && urand(b, 100) < bd->dodge) u->a_dodge = ACU_DODGE_TICKS;
    /* a hop now and then (rushers and flankers more) */
    if (!u->a_air && urand(b, 100) < (tactic == ACR_GEN1_ACU_RUSH || tactic == ACR_GEN1_ACU_FLANK ? 3 * ACU_HOP_PCT : ACU_HOP_PCT)) {
        u->a_vy = -ACU_HOP;
        u->a_air = 1;
    }
}

/* The floor under it (from ACU_STEP_UP above its feet); 0 none. */
static int acu_floor(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t *fy) {
    if (!b->stage) { *fy = 0; return 1; }
    const int32_t pos[3] = { u->x / 64, u->y / 64 - ACU_STEP_UP, u->z / 64 };
    return acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, 1, ACR_GEN1_STAGE_AC_MASK, fy);
}

/* A boss's steps in a special move (see "Boss ACs"): the way it goes
 * (wx, wz, 4096 = 1), how fast (top) and whether at once (snap). */
static void boss_steer(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t *wx, int32_t *wz, int32_t *top,
                       int *boosting, int *snap) {
    (void)b;
    const int tell = k_boss_tell[u->a_move];
    const int t = u->a_move_t;
    *wx = *wz = *top = 0;
    switch (u->a_move) {
    case ACR_GEN1_BOSS_MOVE_CHARGE:
        if (t >= tell && t < tell + BOSS_CHARGE_TICKS) {
            const int32_t sp = u->a_boost * 16 / 10;
            *wx = u->a_move_dx; *wz = u->a_move_dz;
            *top = sp > 120 ? 120 : sp;
            *boosting = *snap = 1;
        }
        break;
    case ACR_GEN1_BOSS_MOVE_SUPPRESS:
        if (t >= tell && t < tell + BOSS_SUPPRESS_TICKS) {   /* a slow slide sideways while it fires */
            const uint16_t yaw = (uint16_t)((u->yaw + (u->o_side ? 1024 : -1024)) & 4095);
            *wx = acr_gen1_sin(yaw); *wz = acr_gen1_cos(yaw);
            *top = u->a_walk / 2 + 2;
        }
        break;
    case ACR_GEN1_BOSS_MOVE_SKYFALL:
        if (t >= tell) {   /* up there: drifts toward its spot at half its walk */
            const int64_t gx = u->a_goal_x - u->x / 64, gz = u->a_goal_z - u->z / 64;
            const int32_t gd = (int32_t)isqrt64((uint64_t)(gx * gx + gz * gz));
            if (gd > 200) { *wx = (int32_t)(gx * 4096 / gd); *wz = (int32_t)(gz * 4096 / gd); *top = u->a_walk / 2 + 2; }
        }
        break;
    case ACR_GEN1_BOSS_MOVE_BREAK:
        *wx = u->a_move_dx; *wz = u->a_move_dz;
        *top = u->a_boost * 13 / 10 > 110 ? 110 : u->a_boost * 13 / 10;
        *boosting = *snap = 1;
        break;
    case ACR_GEN1_BOSS_MOVE_ORBIT:   /* round you: the way boss_tick works out each tick */
        if (t >= tell && t < tell + BOSS_ORBIT_TICKS) {
            *wx = u->a_move_dx; *wz = u->a_move_dz;
            *top = u->a_boost > 90 ? 90 : u->a_boost;
            *boosting = *snap = 1;                        /* at once: a tight circle, not a drift outward */
        }
        break;
    case ACR_GEN1_BOSS_MOVE_RETREAT:
        if (t >= tell && t < tell + BOSS_RETREAT_TICKS) {
            *wx = u->a_move_dx; *wz = u->a_move_dz;
            *top = u->a_boost * 12 / 10 > 110 ? 110 : u->a_boost * 12 / 10;
            *boosting = *snap = 1;
        }
        break;
    default:   /* SALVO, SNIPE, CALL: planted */
        break;
    }
}

/* A tick of moving: toward its goal (or a dodge), walls stop it, the
 * ground holds it (gravity in the air). */
static void acu_move(acr_gen1_battle *b, acr_gen1_unit *u) {
    const int64_t gx = u->a_goal_x - u->x / 64, gz = u->a_goal_z - u->z / 64;
    const int32_t gd = (int32_t)isqrt64((uint64_t)(gx * gx + gz * gz));
    const acu_band *bd = &k_acu_band[acu_tactic_now(b, u)];
    const boss_phase *bp = boss_now(u);
    int32_t wx = 0, wz = 0, top = 0;
    int boosting = 0, snap = 0;
    if (bp && u->a_move) boss_steer(b, u, &wx, &wz, &top, &boosting, &snap);
    else if (u->a_dodge) {
        --u->a_dodge;
        const uint16_t yaw = (uint16_t)((u->yaw + (u->o_side ? 1024 : -1024)) & 4095);
        wx = acr_gen1_sin(yaw);
        wz = acr_gen1_cos(yaw);
        top = u->a_boost;
        boosting = 1;
    } else if (gd > 120) {
        wx = (int32_t)(gx * 4096 / gd);
        wz = (int32_t)(gz * 4096 / gd);
        boosting = gd > bd->boost_off * 100;
        top = boosting ? u->a_boost : u->a_walk;
        if (!boosting && gd < 600) top = top * gd / 600 + 4;   /* eases in */
    }
    if (bp && !snap) top = top * bp->speed / 100;          /* a boss's phase: its pace */
    const int32_t acc = boosting ? ACU_ACCEL_BOOST : ACU_ACCEL_WALK;
    if (snap) {                                           /* a charge or a break-off: at full speed at once */
        u->a_vx = (int16_t)(wx * top / 4096);
        u->a_vz = (int16_t)(wz * top / 4096);
    } else {
        u->a_vx = (int16_t)acu_approach(u->a_vx, wx * top / 4096, u->a_air ? acc / 2 + 1 : acc);
        u->a_vz = (int16_t)acu_approach(u->a_vz, wz * top / 4096, u->a_air ? acc / 2 + 1 : acc);
    }
    int32_t step[3] = { u->a_vx, 0, u->a_vz };
    if (b->stage && (step[0] || step[2])) {
        const int32_t pos[3] = { u->x / 64, u->y / 64, u->z / 64 };
        acr_gen1_stage_move(b->stage, pos, step, u->half, u->height, ACR_GEN1_STAGE_AC_MASK);
        /* met a wall: hop over it, else the other way. Only when it stopped
         * it short (under half its step): a slope or a graze along a wall
         * trims the step a little, and every such hop (until 2026-12-14)
         * made it bounce about (owner: "really jittery") */
        const int64_t want2 = (int64_t)u->a_vx * u->a_vx + (int64_t)u->a_vz * u->a_vz;
        const int64_t got2 = (int64_t)step[0] * step[0] + (int64_t)step[2] * step[2];
        if (got2 * 4 < want2 && !u->a_air) {
            u->a_vy = -ACU_HOP;
            u->a_air = 1;
            u->o_side ^= 1;
        }
    }
    u->x += step[0] * 64;
    u->z += step[2] * 64;
    int32_t fy = 0;
    const int has_floor = acu_floor(b, u, &fy);
    if (u->a_air) {
        u->y += u->a_vy * 64;
        u->a_vy = (int16_t)(u->a_vy + ACU_GRAVITY > ACU_FALL_MAX ? ACU_FALL_MAX : u->a_vy + ACU_GRAVITY);
        if (has_floor && u->a_vy > 0 && u->y / 64 >= fy) { u->y = fy * 64; u->a_vy = 0; u->a_air = 0; }
    } else if (has_floor) {
        if (fy > u->y / 64 + 40) { u->a_air = 1; u->a_vy = 0; }  /* walked off a ledge */
        else u->y = fy * 64;
    }
    unit_fence(b, u);
    /* the look: the way it moves against its facing */
    const int32_t sp2 = u->a_vx * u->a_vx + u->a_vz * u->a_vz;
    if (u->a_air) u->a_pose = ACR_GEN1_ACU_POSE_AIR;
    else if (sp2 < 9) u->a_pose = ACR_GEN1_ACU_POSE_STAND;
    else {
        const int32_t rel = wrap((int32_t)angle_of(u->a_vx, u->a_vz) - u->yaw);
        const int way = rel > -512 && rel < 512 ? 0 : rel >= 512 && rel < 1536 ? 2 : rel <= -512 && rel > -1536 ? 1 : 3;
        static const uint8_t k_walk[4] = { ACR_GEN1_ACU_POSE_WALK_FWD, ACR_GEN1_ACU_POSE_WALK_LEFT,
                                           ACR_GEN1_ACU_POSE_WALK_RIGHT, ACR_GEN1_ACU_POSE_WALK_BACK };
        static const uint8_t k_boost[4] = { ACR_GEN1_ACU_POSE_BOOST_FWD, ACR_GEN1_ACU_POSE_BOOST_LEFT,
                                            ACR_GEN1_ACU_POSE_BOOST_RIGHT, ACR_GEN1_ACU_POSE_BOOST_BACK };
        u->a_pose = boosting && sp2 > (int32_t)u->a_walk * u->a_walk + 16 ? k_boost[way] : k_walk[way];
    }
    ++u->anim_frame;
}

/* Where its hand (back: back weapon) shots leave, 1/64 units: its
 * barrel on the standing model as the platform measured it (a_hand_mz /
 * a_back_mz, right / up / ahead), `side` world units to its right (a
 * missile pair's two tubes); unmeasured: the front of its body, 2/3 up,
 * as before 2026-12-14 (owner: "Bullets fired aren't coming from the
 * barrel of their weapon"). */
static void acu_muzzle(const acr_gen1_unit *u, int back, int32_t side, int32_t m[3]) {
    if (!(u->a_mz_ok >> (back ? 1 : 0) & 1)) { unit_muzzle(u, side, m); return; }
    const int16_t *p = back ? u->a_back_mz : u->a_hand_mz;
    const int32_t r = p[0] + (back ? side / 3 : 0), up = p[1], a = p[2];
    int32_t fx, fz;
    fwd_vec(u->yaw, &fx, &fz);
    /* right = (fz, -fx), as muzzle_at */
    m[0] = u->x + (int32_t)(((int64_t)r * fz + (int64_t)a * fx) * 64 / 4096);
    m[1] = u->y - up * 64;
    m[2] = u->z + (int32_t)(((int64_t)a * fz - (int64_t)r * fx) * 64 / 4096);
}

/* One shot (or a missile) at its target, led by its last step. */
static void acu_fire_off(acr_gen1_battle *b, int ui, const tview *t, uint8_t wpn, uint16_t attack, uint8_t impact,
                         int missile, int32_t side, int32_t yaw_off) {
    acr_gen1_unit *u = &b->unit[ui];
    const ours_wpn *w = &k_ours_wpn[wpn];
    int32_t m[3];
    acu_muzzle(u, missile || wpn == ACR_GEN1_OWPN_CANNON, side, m);
    int64_t tx = t->x, ty = t->y - t->up, tz = t->z;
    if (!missile && w->speed) {                       /* lead: where it will be when the shot gets there */
        const int64_t ddx = (tx - m[0]) / 64, ddy = (ty - m[1]) / 64, ddz = (tz - m[2]) / 64;
        const int64_t dist = (int64_t)isqrt64((uint64_t)(ddx * ddx + ddy * ddy + ddz * ddz));
        const int64_t ticks = dist / w->speed;
        tx += (t->x - t->px) * ticks / 2;               /* half a lead: it doesn't always hit */
        tz += (t->z - t->pz) * ticks / 2;
    }
    uint16_t yaw;
    int16_t pitch;
    dir_of((tx - m[0]) / 64, (ty - m[1]) / 64, (tz - m[2]) / 64, &yaw, &pitch);
    yaw = (uint16_t)((yaw + yaw_off) & 4095);           /* a boss's fan of shots */
    kind_rule k;
    memset(&k, 0, sizeof k);
    k.speed = w->speed ? w->speed : 800;
    k.range = w->range;
    k.missile = (uint8_t)(missile ? 4 : 0);
    const uint16_t keep_a = u->attack;
    const uint8_t keep_i = u->impact;
    u->attack = attack ? attack : w->attack;
    u->impact = impact;
    acr_gen1_shot *s = unit_launch(b, ui, &k, yaw, missile ? (int16_t)(pitch + 200) : pitch, side);
    u->attack = keep_a;
    u->impact = keep_i;
    if (!s) return;
    s->weapon = wpn;   /* its kind (ACR_GEN1_OWPN_*): the platform's fire sound and look */
    s->x = m[0]; s->y = m[1]; s->z = m[2];   /* from its barrel (acu_muzzle) */
}

static void acu_fire(acr_gen1_battle *b, int ui, const tview *t, uint8_t wpn, uint16_t attack, uint8_t impact, int missile,
                     int32_t side) {
    acu_fire_off(b, ui, t, wpn, attack, impact, missile, side, 0);
}

/* A boss's hand weapon in a special move: one shot (a missile hand: one missile). */
static void boss_hand_shot(acr_gen1_battle *b, int ui, const tview *t, int32_t yaw_off) {
    acr_gen1_unit *u = &b->unit[ui];
    if (u->a_hand == ACR_GEN1_OWPN_NONE) return;
    acu_fire_off(b, ui, t, u->a_hand, u->a_hand_attack, u->a_hand_impact, u->a_hand == ACR_GEN1_OWPN_MISSILE,
                 (int32_t)u->half / 2, yaw_off);
}
/* One shot of a salvo: its back weapon's (missiles, else a cannon shell),
 * else its hand weapon's, `yaw_off` off the line to its target. */
static void boss_salvo_shot(acr_gen1_battle *b, int ui, const tview *t, int i, int32_t yaw_off) {
    acr_gen1_unit *u = &b->unit[ui];
    const int32_t side = (i & 1) ? (int32_t)u->half / 2 : -(int32_t)u->half / 2;
    if (u->a_back != ACR_GEN1_OWPN_NONE)
        acu_fire_off(b, ui, t, u->a_back, u->a_back_attack, u->a_back_impact, u->a_back == ACR_GEN1_OWPN_MISSILE, side,
                     yaw_off);
    else boss_hand_shot(b, ui, t, yaw_off);
}

/* Something overhead within `up` (a SKYFALL would go into a ceiling). */
static int boss_roof(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t up) {
    if (!b->stage) return 0;
    const int32_t a[3] = { u->x / 64, u->y / 64 - u->height, u->z / 64 }, e[3] = { a[0], a[1] - up, a[2] };
    int32_t hit_t;
    return acr_gen1_stage_segment(b->stage, a, e, &hit_t);
}

static void boss_end_move(acr_gen1_battle *b, acr_gen1_unit *u, const boss_phase *bp) {
    u->a_move_cd = (uint16_t)(u->a_move == ACR_GEN1_BOSS_MOVE_BREAK ? 33 : bp->cd + urand(b, bp->cd / 4 + 1));
    u->a_move = ACR_GEN1_BOSS_MOVE_NONE;
    u->a_move_t = 0;
    u->a_move_n = 0;
}

/* A boss's tick (before it moves): its phase, then its special move. */
static void boss_tick(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    const boss_phase *bp = boss_now(u);
    if (!bp) return;
    if (u->a_phase < 1) u->a_phase = 1;
    /* its phase: past two thirds, then one third of its AP lost */
    if (u->a_phase < 3 && u->ap > 0 && u->ap_max > 0) {
        const int want = (int64_t)u->ap * 3 <= u->ap_max ? 3 : (int64_t)u->ap * 3 <= (int64_t)u->ap_max * 2 ? 2 : 1;
        if (want > u->a_phase) {
            ++u->a_phase;
            bp = boss_now(u);
            acr_gen1_mspec_set_flag(b, u->a_phase == 2 ? "boss2" : "boss3");
            /* the break-off: a boost away from its target, a little to one side */
            u->a_move = ACR_GEN1_BOSS_MOVE_BREAK;
            u->a_move_t = 0;
            u->a_move_n = 0;
            u->a_dodge = 0;
            uint16_t away = (uint16_t)((u->yaw + 2048) & 4095);
            if (t) away = (uint16_t)(angle_of(u->x / 64 - t->x / 64, u->z / 64 - t->z / 64));
            away = (uint16_t)((away + (u->o_side ? 400 : -400)) & 4095);
            u->a_move_dx = (int16_t)acr_gen1_sin(away);
            u->a_move_dz = (int16_t)acr_gen1_cos(away);
            if (!u->a_air) { u->a_vy = -ACU_HOP; u->a_air = 1; }
            return;
        }
    }
    if (u->a_move_cd) --u->a_move_cd;
    if (!u->a_move) {
        if (!t || u->a_move_cd || u->a_air || u->a_dodge) return;
        const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
        const int32_t d = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
        int mv = bp->moves[u->a_move_i++ & 3];
        if (mv == ACR_GEN1_BOSS_MOVE_SKYFALL && boss_roof(b, u, 1800)) mv = ACR_GEN1_BOSS_MOVE_SALVO;
        if (mv == ACR_GEN1_BOSS_MOVE_CHARGE && d < 1500) {   /* too close for a run-up: tries again in a second */
            --u->a_move_i;
            u->a_move_cd = 22;
            return;
        }
        if (mv == ACR_GEN1_BOSS_MOVE_RETREAT && d > BOSS_RETREAT_NEAR) {   /* you're not close: its next pick, soon */
            u->a_move_cd = 11;
            return;
        }
        if (mv == ACR_GEN1_BOSS_MOVE_CALL && u->a_calls >= ACR_GEN1_BOSS_CALLS) mv = ACR_GEN1_BOSS_MOVE_SALVO;
        if ((mv == ACR_GEN1_BOSS_MOVE_SUPPRESS || mv == ACR_GEN1_BOSS_MOVE_SNIPE || mv == ACR_GEN1_BOSS_MOVE_ORBIT)
            && u->a_hand == ACR_GEN1_OWPN_NONE) mv = mv == ACR_GEN1_BOSS_MOVE_ORBIT ? ACR_GEN1_BOSS_MOVE_CHARGE : ACR_GEN1_BOSS_MOVE_SALVO;
        if (mv == ACR_GEN1_BOSS_MOVE_SNIPE && d > 12000) return;   /* out of reach: closes in first */
        if (mv == ACR_GEN1_BOSS_MOVE_ORBIT && d > BOSS_ORBIT_FAR) mv = d >= 1500 ? ACR_GEN1_BOSS_MOVE_CHARGE : mv;   /* too far to circle: closes in */
        if (mv == ACR_GEN1_BOSS_MOVE_SALVO && u->a_back == ACR_GEN1_OWPN_NONE && u->a_hand == ACR_GEN1_OWPN_NONE) mv = ACR_GEN1_BOSS_MOVE_CHARGE;
        if (mv == ACR_GEN1_BOSS_MOVE_SALVO && d > 12000) return;   /* out of reach: closes in first */
        if (!u->los && mv != ACR_GEN1_BOSS_MOVE_CHARGE && mv != ACR_GEN1_BOSS_MOVE_RETREAT && mv != ACR_GEN1_BOSS_MOVE_CALL
            && mv != ACR_GEN1_BOSS_MOVE_ORBIT) return;              /* it waits for a clear line */
        u->a_move = (uint8_t)mv;
        u->a_move_t = 0;
        u->a_move_n = (uint8_t)(mv == ACR_GEN1_BOSS_MOVE_SALVO ? bp->salvo : 0);
        u->a_burst = 0;
        return;
    }
    const int tell = k_boss_tell[u->a_move];
    const int mt = u->a_move_t;
    const ours_wpn *hw = u->a_hand != ACR_GEN1_OWPN_NONE ? &k_ours_wpn[u->a_hand] : NULL;
    const int gap = hw && hw->gap > 2 ? hw->gap : 3;
    int32_t d = 0;
    if (t) {
        const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
        d = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    }
    switch (u->a_move) {
    case ACR_GEN1_BOSS_MOVE_SALVO:
        if (mt >= tell && u->a_move_n && (mt - tell) % 3 == 0 && t) {
            const int n = k_boss[u->a_boss - 1][u->a_phase - 1].salvo, i = n - u->a_move_n;
            boss_salvo_shot(b, ui, t, i, (int32_t)(2 * i - (n - 1)) * 64);   /* a fan, about 5.6 degrees apart */
            --u->a_move_n;
        }
        if (!u->a_move_n && mt >= tell + 3 * bp->salvo + BOSS_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_CHARGE:
        if (mt == tell) {   /* the way: at you, and where you are heading */
            const int64_t gx = t ? (t->x - u->x) / 64 + (t->x - t->px) / 64 * 8 : acr_gen1_sin(u->yaw);
            const int64_t gz = t ? (t->z - u->z) / 64 + (t->z - t->pz) / 64 * 8 : acr_gen1_cos(u->yaw);
            const int64_t gd = (int64_t)isqrt64((uint64_t)(gx * gx + gz * gz));
            u->a_move_dx = (int16_t)(gd < 1 ? 0 : gx * 4096 / gd);
            u->a_move_dz = (int16_t)(gd < 1 ? 4096 : gz * 4096 / gd);
        }
        if (mt >= tell && mt < tell + BOSS_CHARGE_TICKS) {
            if (t && d < BOSS_CHARGE_NEAR) { u->a_move_t = (uint16_t)(tell + BOSS_CHARGE_TICKS); return; }   /* there */
            if (t && hw && (mt - tell) % gap == 0 && d <= hw->range && u->los) boss_hand_shot(b, ui, t, 0);
        }
        if (mt >= tell + BOSS_CHARGE_TICKS + BOSS_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_SUPPRESS:
        if (mt >= tell && mt < tell + BOSS_SUPPRESS_TICKS && t && u->los && (mt - tell) % gap == 0)
            boss_hand_shot(b, ui, t, urand(b, 121) - 60);
        if (mt >= tell + BOSS_SUPPRESS_TICKS + BOSS_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_SKYFALL:
        if (mt >= tell && mt < tell + BOSS_RISE_TICKS) { u->a_air = 1; u->a_vy = -BOSS_RISE_VY; }
        else if (mt >= tell + BOSS_RISE_TICKS && mt < tell + BOSS_RISE_TICKS + BOSS_HANG_TICKS) {
            u->a_air = 1;
            u->a_vy = 0;                                  /* hangs (gravity starts again when it ends) */
            const int h = mt - tell - BOSS_RISE_TICKS;
            if (t && h == 2) { boss_salvo_shot(b, ui, t, 0, -40); boss_salvo_shot(b, ui, t, 1, 40); }
            else if (t && hw && h > 6 && h % gap == 0 && u->los) boss_hand_shot(b, ui, t, 0);
        }
        if (mt >= tell + BOSS_RISE_TICKS + BOSS_HANG_TICKS) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_BREAK:
        if (mt >= BOSS_BREAK_TICKS) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_SNIPE:
        if (mt == tell) {   /* the shot: 3x its hand's attack, 2x its impact (a missile hand: one missile) */
            if (!t || !u->los || !hw) { boss_end_move(b, u, bp); u->a_move_cd = 22; return; }   /* lost its line: aims again soon */
            const uint32_t at = (uint32_t)u->a_hand_attack * 3, im = (uint32_t)u->a_hand_impact * 2;
            acu_fire_off(b, ui, t, u->a_hand, (uint16_t)(at > 65535 ? 65535 : at), (uint8_t)(im > 255 ? 255 : im),
                         u->a_hand == ACR_GEN1_OWPN_MISSILE, (int32_t)u->half / 2, 0);
        }
        if (mt >= tell + BOSS_SNIPE_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_ORBIT:
        if (mt >= tell && mt < tell + BOSS_ORBIT_TICKS && t) {
            /* the way: round you (its side), pulled in or out toward BOSS_ORBIT_R */
            const int64_t rx = (u->x - t->x) / 64, rz = (u->z - t->z) / 64;
            const int64_t rd = d > 1 ? d : 1;
            const int64_t s_ = u->o_side ? 1 : -1;
            int64_t pull = (int64_t)(BOSS_ORBIT_R - d) * 4096 / BOSS_ORBIT_R;   /* + out, - in */
            if (pull > 3000) pull = 3000;
            if (pull < -3000) pull = -3000;
            const int64_t vx = (-rz * s_ * 4096 + rx * pull) / rd, vz = (rx * s_ * 4096 + rz * pull) / rd;
            const int64_t vd = (int64_t)isqrt64((uint64_t)(vx * vx + vz * vz));
            u->a_move_dx = (int16_t)(vd < 1 ? 0 : vx * 4096 / vd);
            u->a_move_dz = (int16_t)(vd < 1 ? 0 : vz * 4096 / vd);
            if (hw && (mt - tell) % gap == 0 && d <= hw->range && u->los) boss_hand_shot(b, ui, t, 0);
        }
        if (mt >= tell + BOSS_ORBIT_TICKS + BOSS_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_CALL:
        if (mt == tell && u->a_calls < ACR_GEN1_BOSS_CALLS) {
            static const char *const k_call[ACR_GEN1_BOSS_CALLS] = { "call1", "call2", "call3" };
            acr_gen1_mspec_set_flag(b, k_call[u->a_calls++]);
        }
        if (mt >= tell + BOSS_CALL_HOLD) { boss_end_move(b, u, bp); return; }
        break;
    case ACR_GEN1_BOSS_MOVE_RETREAT:
        if (mt == tell) {   /* straight away from you, a little to its side */
            uint16_t away = (uint16_t)((u->yaw + 2048) & 4095);
            if (t) away = angle_of(u->x / 64 - t->x / 64, u->z / 64 - t->z / 64);
            away = (uint16_t)((away + (u->o_side ? 300 : -300)) & 4095);
            u->a_move_dx = (int16_t)acr_gen1_sin(away);
            u->a_move_dz = (int16_t)acr_gen1_cos(away);
        }
        if (mt == tell + BOSS_RETREAT_TICKS && t && u->los) { boss_salvo_shot(b, ui, t, 0, -40); boss_salvo_shot(b, ui, t, 1, 40); }
        if (mt >= tell + BOSS_RETREAT_TICKS + BOSS_RECOVER) { boss_end_move(b, u, bp); return; }
        break;
    default:
        u->a_move = 0;
        return;
    }
    ++u->a_move_t;
}

/* After its step: a charge that a wall stopped ends there. */
static void boss_after_move(acr_gen1_unit *u) {
    if (u->a_move != ACR_GEN1_BOSS_MOVE_CHARGE) return;
    const int tell = k_boss_tell[u->a_move];
    if (u->a_move_t <= tell + 1 || u->a_move_t >= tell + BOSS_CHARGE_TICKS) return;
    const int64_t sx = (u->x - u->px) / 64, sz = (u->z - u->pz) / 64;
    const int64_t want = (int64_t)u->a_vx * u->a_vx + (int64_t)u->a_vz * u->a_vz;
    if ((sx * sx + sz * sz) * 9 < want) u->a_move_t = (uint16_t)(tell + BOSS_CHARGE_TICKS);   /* under a third of its step */
}

static void acu_weapons(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    if (u->a_hand_timer) --u->a_hand_timer;
    if (u->a_back_timer) --u->a_back_timer;
    if (!t) { u->a_burst = 0; return; }
    if (u->a_move) { u->a_burst = 0; return; }           /* a boss's special move fires its own shots */
    if (!u->los_timer || !--u->los_timer) {
        static const kind_rule k_los;
        u->los = (uint8_t)unit_sees(b, u, &k_los, t);
        u->los_timer = OURS_LOS_EVERY;
    }
    const int64_t dx = (t->x - u->x) / 64, dz = (t->z - u->z) / 64;
    const int32_t d = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    const int32_t off = wrap((int32_t)angle_of(dx, dz) - u->yaw);
    const int facing = off > -256 && off < 256;
    const int held = acu_held(b, u);                      /* RESERVE hanging back: missiles only, now and then */
    /* hand weapon */
    if (held) u->a_burst = 0;
    else if (u->a_hand != ACR_GEN1_OWPN_NONE) {
        const ours_wpn *w = &k_ours_wpn[u->a_hand];
        if (u->a_burst) {
            if (!u->los) u->a_burst = 0;
            else {
                if (u->a_burst % w->gap == 0)
                    acu_fire(b, ui, t, u->a_hand, u->a_hand_attack, u->a_hand_impact, 0, (int32_t)u->half / 2);
                if (!--u->a_burst) u->a_hand_timer = (uint16_t)(w->wait + (w->wait_rand ? urand(b, w->wait_rand + 1) : 0));
            }
        } else if (!u->a_hand_timer && u->los && facing && d <= w->range) {
            u->a_burst = (uint8_t)(w->shots * w->gap);
        }
    }
    /* back weapon */
    if (u->a_back != ACR_GEN1_OWPN_NONE && !u->a_back_timer && u->los && facing && d > 1200) {
        const ours_wpn *w = &k_ours_wpn[u->a_back];
        if (d <= w->range) {
            const int missile = u->a_back == ACR_GEN1_OWPN_MISSILE;
            if (missile) {
                acu_fire(b, ui, t, u->a_back, u->a_back_attack, u->a_back_impact, 1, -(int32_t)u->half / 2);
                acu_fire(b, ui, t, u->a_back, u->a_back_attack, u->a_back_impact, 1, (int32_t)u->half / 2);
                u->a_back_timer = (uint16_t)(held ? ACU_RESERVE_WAIT + urand(b, 121) : ACU_BACK_WAIT + urand(b, 61));
            } else if (!u->a_air && !u->a_dodge) {
                acu_fire(b, ui, t, u->a_back, u->a_back_attack, u->a_back_impact, 0, -(int32_t)u->half / 2);
                u->a_back_timer = (uint16_t)(held ? ACU_RESERVE_WAIT + urand(b, 121) : ACU_CANNON_WAIT + urand(b, 61));
                u->a_vx = u->a_vz = 0;                   /* it plants its feet for the shot */
            }
        }
    }
}

/* Unit tactics for an AC unit (see "Unit tactics"), every think after
 * acu_decide: falling back hurt, ducking round its target out of sight
 * while its hand weapon reloads and back out when it is ready. */
static void acu_tactics(acr_gen1_battle *b, int ui, const tview *t) {
    acr_gen1_unit *u = &b->unit[ui];
    tactics_look(b, ui, !u->a_boss);
    if (!t || u->a_boss) return;                     /* a boss keeps its own pattern: it only calls for help */
    const int tactic = acu_tactic_now(b, u);
    const acu_band *bd = &k_acu_band[tactic];
    const int64_t dx = u->x / 64 - t->x / 64, dz = u->z / 64 - t->z / 64;
    const int32_t d = (int32_t)isqrt64((uint64_t)(dx * dx + dz * dz));
    const uint16_t bearing = angle_of(dx, dz);           /* from the target to it */
    if (u->o_flee) {
        const int32_t side = u->o_side ? 1 : -1;
        int32_t to = d + TAC_FLEE_FAR;               /* off, but never far past TAC_FLEE_MAX (the area box) */
        if (to > TAC_FLEE_MAX) to = d > TAC_FLEE_MAX ? d : TAC_FLEE_MAX;
        acu_round(t, (uint16_t)((bearing + side * 120) & 4095), to, &u->a_goal_x, &u->a_goal_z);
        if (!u->a_dodge && !u->a_air && urand(b, 100) < 2 * bd->dodge) u->a_dodge = ACU_DODGE_TICKS;
        return;
    }
    if (tactic == ACR_GEN1_ACU_RUSH || tactic == ACR_GEN1_ACU_FLANK || u->a_hand == ACR_GEN1_OWPN_NONE) return;
    const int ready = u->a_hand_timer < TAC_ACU_DUCK_WAIT && !u->a_burst;
    if (u->los && ready) { u->o_duck = 0; return; }
    if (!u->los && !ready && !u->o_duck) return;     /* out of sight already: acu_decide's way */
    /* a spot as far off, a little round either way: hidden to duck, seen to peek */
    const int first = (int)urand(b, 2);
    for (int i = 0; i < 4; ++i) {
        const int32_t side = (first + i) & 1 ? 1 : -1;
        int32_t gx, gz;
        acu_round(t, (uint16_t)((bearing + side * 300 * (1 + i / 2)) & 4095), d, &gx, &gz);
        const int seen = tactics_seen_from(b, u, t, gx - u->x / 64, gz - u->z / 64);
        if (u->los && !seen) {                       /* reloading in sight: duck */
            u->a_goal_x = gx;
            u->a_goal_z = gz;
            u->o_side = (uint8_t)(side > 0);
            u->o_duck = 1;
            ++b->tactics.duck;
            return;
        }
        if (!u->los && ready && seen) {               /* reloaded out of sight: peek */
            u->a_goal_x = gx;
            u->a_goal_z = gz;
            u->o_duck = 0;
            ++b->tactics.peek;
            return;
        }
    }
    if (!u->los && u->o_duck && !ready) { u->a_goal_x = u->x / 64; u->a_goal_z = u->z / 64; }   /* stays hidden while it reloads */
}

static void acu_tick(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    {   /* target: its group leader's; a leader (or one alone) picks the nearest */
        const int lead = acu_leader(b, ui);
        tview cur;
        if (lead != ui && b->unit[lead].target >= 0) u->target = b->unit[lead].target;
        else if (!(u->target >= 0 && view_of(b, u->target, &cur) && cur.alive) || unit_thinks(b, ui))
            u->target = (int8_t)unit_pick(b, ui, 0);
    }
    tview tv, *t = NULL;
    if (u->target >= 0 && view_of(b, u->target, &tv) && tv.alive) t = &tv;
    if (tactics_on(b)) tactics_tick(u);
    if (u->a_think) --u->a_think;
    else {
        acu_decide(b, ui, t);
        if (tactics_on(b)) acu_tactics(b, ui, t);
        u->a_think = (uint16_t)(OURS_THINK + urand(b, OURS_THINK));
    }
    if (t) {
        uint16_t yaw;
        int16_t pitch;
        dir_of((t->x - u->x) / 64, 0, (t->z - u->z) / 64, &yaw, &pitch);
        u->yaw = (uint16_t)(turn_toward(u->yaw, yaw, ACU_FACE) & 4095);
    }
    boss_tick(b, ui, t);
    acu_move(b, u);
    boss_after_move(u);
    acu_weapons(b, ui, t);
}

static void kind_tick(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    if (u->acu) { acu_tick(b, ui); return; }
    if (u->brain == ACR_GEN1_BRAIN_OURS) { ours_tick(b, ui); return; }
    if (u->rule >= KIND_RULES) return;
    const kind_rule *k = &k_kind_rules[u->rule];
    if (u->brain == ACR_GEN1_BRAIN_MT_SHORT) kind_mt_short(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_CANNON) kind_cannon(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_LAUNCHER) kind_launcher(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_FLYER && u->kind == ACR_GEN1_KIND_FLYER_INDOOR) kind_flyer_indoor(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_FLYER && u->kind == ACR_GEN1_KIND_HOVER) kind_hover(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_FLYER) kind_heli(b, ui, k);
    else if (u->brain == ACR_GEN1_BRAIN_EAC) kind_eac(b, ui);
}

/* The doors (acr_gen1_gimmick.h): the game's per-area tick, near the
 * players (in game axes via ACR_GX; feet y down). Fighter 0 always; since
 * 2026-12-01 also every other standing AC on fighter 0's team in a team
 * fight (split screen / online co-op: player 2 couldn't open MoA's first
 * stage doors, which only ever looked at fighter 0). */
#define GIMMICK_BLADE_REACH 300   /* stand-in: the reach of "use" on a door isn't read (points: 250 ahead, 200 wide) */
/* The blade button against a door: the game's 0x8100 from the player, the
 * way doors that don't open on their own are opened (map 1's hatch, area
 * 57; the gates a gate lock unlocked). Fighter 0 and its standing
 * team-mates, as the doors' tick. Returns 1 when something took the press
 * (the blade then doesn't swing). */
static int gimmicks_use(acr_gen1_battle *b, int i) {
    acr_gen1_gimmicks *g = &b->gim;
    if (i < 0 || i >= acr_gen1_battle_fighters(b) || (i && enemies(b, 0, i)) || b->f[i].ap <= 0 ||
        acr_gen1_mspec_frozen(b) || (g->doors <= 0 && g->lifts <= 0)) return 0;
    const int32_t p[3] = { ACR_GX(b->f[i].ac.x / 64), b->f[i].ac.y / 64, b->f[i].ac.z / 64 };
    acr_gen1_gimmick_events ev = { 0, 0, 0 };
    const int took = acr_gen1_gimmicks_blade(g, p, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, GIMMICK_BLADE_REACH, &ev);
    if (ev.radio) acr_gen1_mspec_radio(b, ev.radio, 0);
    return took;
}

static void gimmicks_tick(acr_gen1_battle *b) {
    acr_gen1_gimmicks *g = &b->gim;
    acr_gen1_mspec_gimmicks(b);    /* the mission's hook first (ship steering), as 0x800525F4 */
    if (g->doors <= 0 && g->breakables <= 0 && g->lifts <= 0 && g->ships <= 0) return;
    int32_t move[ACR_GEN1_MAX_DOORS][3];
    int32_t ps[ACR_GEN1_MAX_FIGHTERS][3];
    int np = 0;
    const int nf = acr_gen1_battle_fighters(b);
    for (int k = 0; k < nf && k < ACR_GEN1_MAX_FIGHTERS; ++k) {
        if (k && (enemies(b, 0, k) || b->f[k].ap <= 0)) continue;   /* team-mates only */
        ps[np][0] = ACR_GX(b->f[k].ac.x / 64); ps[np][1] = b->f[k].ac.y / 64; ps[np][2] = b->f[k].ac.z / 64;
        ++np;
    }
    /* A locked door's radio line goes to a spec mission's radio (its
     * radio_showing conditions: mission 0's gate hint). */
    acr_gen1_gimmick_events ev = { 0, 0, 0 };
    acr_gen1_gimmicks_tick_n(g, (const int32_t (*)[3])ps, np, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, move, &ev);
    if (ev.radio) acr_gen1_mspec_radio(b, ev.radio, 0);
    /* Breakables broken since the last tick: their line ("Gate lock
     * unlocked"), and the mission's hook (map 2's production line). */
    for (int i = 0; i < g->brokes; ++i) {
        if (g->broke[i].line) acr_gen1_mspec_radio(b, g->broke[i].line, 0);
        if (g->broke[i].kind == 9) acr_gen1_mspec_hook(b, g->broke[i].target);
    }
    g->brokes = 0;
    if (b->moving)
        for (int i = 0; i < g->doors; ++i) acr_gen1_stage_place_area(b->moving, g->door[i].area, g->door[i].offset);
    if (b->moving)
        for (int i = 0; i < g->breakables; ++i) {
            acr_gen1_stage_place_area(b->moving, g->breakable[i].area, g->breakable[i].offset);
            if (g->breakable[i].has_wreck)
                acr_gen1_stage_place_area(b->moving, g->breakable[i].wreck_area, g->breakable[i].wreck_offset);
        }
    if (g->ships > 0) {
        /* Ships (map 1): units standing on one when the fight starts ride
         * it (stand-in for the game's link: records 10-15 are on them);
         * fighters on its deck are carried too. */
        if (!g->riders_set) {
            g->riders_set = 1;
            for (int u = 0; u < b->units && u < ACR_GEN1_MAX_UNITS; ++u) {
                const int32_t up[3] = { ACR_GX(b->unit[u].x / 64), b->unit[u].y / 64, b->unit[u].z / 64 };
                for (int i = 0; i < g->ships; ++i)
                    if (acr_gen1_ship_over(&g->ship[i], up, 0)) { g->rider[u] = (int8_t)(i + 1); break; }
            }
        }
        int32_t smove[ACR_GEN1_MAX_SHIPS][3];
        uint8_t on[ACR_GEN1_MAX_FIGHTERS][ACR_GEN1_MAX_SHIPS];
        const int n = acr_gen1_battle_fighters(b);
        for (int k = 0; k < n && k < ACR_GEN1_MAX_FIGHTERS; ++k) {
            const int32_t fp[3] = { ACR_GX(b->f[k].ac.x / 64), b->f[k].ac.y / 64, b->f[k].ac.z / 64 };
            for (int i = 0; i < g->ships; ++i) {
                const acr_gen1_ship *sh = &g->ship[i];
                const int32_t cy = sh->centre[1] + sh->offset[1];
                on[k][i] = (uint8_t)(acr_gen1_ship_over(sh, fp, 0) && fp[1] >= cy - sh->size[1] - 64 && fp[1] <= cy + 64);
            }
        }
        acr_gen1_ships_tick(g, smove);
        for (int i = 0; i < g->ships; ++i) {
            if (b->moving) acr_gen1_stage_place_area(b->moving, g->ship[i].area, g->ship[i].offset);
            for (int k = 0; k < n && k < ACR_GEN1_MAX_FIGHTERS; ++k)
                if (on[k][i] && b->f[k].ap > 0) {
                    b->f[k].ac.x += ACR_GX(smove[i][0] * 64);
                    b->f[k].ac.y += smove[i][1] * 64;
                    b->f[k].ac.z += smove[i][2] * 64;
                }
            for (int u = 0; u < b->units && u < ACR_GEN1_MAX_UNITS; ++u)
                if (g->rider[u] == i + 1) {
                    b->unit[u].x += ACR_GX(smove[i][0] * 64);
                    b->unit[u].y += smove[i][1] * 64;
                    b->unit[u].z += smove[i][2] * 64;
                }
        }
    }
    if (g->lifts > 0) {
        /* Lifts: who stands on one is carried with it (the game's move
         * 0x800785E8 takes what rides on the area along; ours: a fighter's
         * feet on its top, tested before the step). */
        int32_t lmove[ACR_GEN1_MAX_LIFTS][3];
        uint8_t on[ACR_GEN1_MAX_FIGHTERS][ACR_GEN1_MAX_LIFTS];
        const int n = acr_gen1_battle_fighters(b);
        for (int k = 0; k < n && k < ACR_GEN1_MAX_FIGHTERS; ++k) {
            const int32_t fp[3] = { ACR_GX(b->f[k].ac.x / 64), b->f[k].ac.y / 64, b->f[k].ac.z / 64 };
            for (int i = 0; i < g->lifts; ++i) on[k][i] = (uint8_t)acr_gen1_lift_under(&g->lift[i], fp, ACR_GEN1_STAGE_BOX_HALF);
        }
        acr_gen1_lifts_tick_n(g, (const int32_t (*)[3])ps, np, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, lmove);
        for (int i = 0; i < g->lifts; ++i) {
            if (b->moving) acr_gen1_stage_place_area(b->moving, g->lift[i].area, g->lift[i].offset);
            for (int k = 0; k < n && k < ACR_GEN1_MAX_FIGHTERS; ++k)
                if (on[k][i] && b->f[k].ap > 0) {
                    b->f[k].ac.x += ACR_GX(lmove[i][0] * 64);   /* game x -> engine x */
                    b->f[k].ac.y += lmove[i][1] * 64;
                    b->f[k].ac.z += lmove[i][2] * 64;
                }
        }
    }
}

/* Units put inside the map (owner, 2026-12-14: "many enemies are spawning
 * inside of walls or structures and can't be defeated to end missions").
 * Our mission files place units by hand, borrowed from other maps, at
 * heights picked on a probe, and some land inside a wall, a crate stack or
 * a building's solid block: they can't move, shots hit the wall around
 * them, and "destroy all" never ends. Ours, not the disc's (the disc's own
 * placements were made for their maps).
 *

 * SPAWN_LOOK on at least SPAWN_BOXED of 8 ways round it and straight up
 * within SPAWN_LOOK_UP, or when its body box already meets the map. Such a
 * unit is moved to the nearest open spot on rings round where it was (up
 * to SPAWN_RING_MAX away), on the floor there for a ground unit; with none
 * it is taken out of the fight quietly (counts as destroyed) so the mission
 * can still be won. Once per unit, the first tick it exists. */
#define SPAWN_LOOK     2500
#define SPAWN_OPEN_MIN 1
#define SPAWN_RING     500
#define SPAWN_RING_MAX 9000
static int spawn_ground_kind(const acr_gen1_unit *u) {
    if (u->acu) return 1;
    if (u->brain == ACR_GEN1_BRAIN_OURS)
        return u->o_cls != ACR_GEN1_OURS_FLYER && u->o_cls != ACR_GEN1_OURS_HOVER && u->o_cls != ACR_GEN1_OURS_TURRET;
    return u->kind != ACR_GEN1_KIND_HELI && u->kind != ACR_GEN1_KIND_FLYER_INDOOR;
}

/* How many of 17 ways out from the middle of its body (8 level, 8 rising
 * at 45 degrees, straight up) are open for SPAWN_LOOK: 0 = boxed in. */
static int spawn_open(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t x, int32_t y, int32_t z) {
    const int32_t h = u->height > 60 ? u->height : 60;
    const int32_t mid[3] = { x, y - h / 2, z };
    int32_t t;
    int open = 0;
    for (int d = 0; d < 17; ++d) {
        const uint16_t yaw = (uint16_t)((d & 7) * 512);
        const int32_t lv = d < 8 ? SPAWN_LOOK : d < 16 ? SPAWN_LOOK * 2896 / 4096 : 0;
        const int32_t up = d < 8 ? 0 : d < 16 ? SPAWN_LOOK * 2896 / 4096 : SPAWN_LOOK;
        const int32_t e[3] = { mid[0] + acr_gen1_sin(yaw) * lv / 4096, mid[1] - up, mid[2] + acr_gen1_cos(yaw) * lv / 4096 };
        if (!acr_gen1_stage_segment(b->stage, mid, e, &t)) ++open;
    }
    return open;
}
/* Why it is stuck at (x, y, z) (world units, engine axes, feet; y down),
 * 0 = it isn't: SPAWN_SHUT every way out shut, SPAWN_SLAB a floor or
 * ceiling through its body, SPAWN_SOLID under the top of something with no
 * ceiling between (inside a block), SPAWN_WALL a wall through its body. */
#define SPAWN_SHUT  1
#define SPAWN_SLAB  2
#define SPAWN_SOLID 4
#define SPAWN_WALL  8
static int spawn_stuck(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t x, int32_t y, int32_t z) {
    const int32_t h = u->height > 60 ? u->height : 60;
    int why = 0;
    if (!spawn_open(b, u, x, y, z)) why |= SPAWN_SHUT;
    /* a floor through its body: the game's own collision (water and other
     * surfaces a body passes through don't count) */
    const int32_t pos[3] = { x, y, z };
    int32_t fy = 0;
    if (acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, h, ACR_GEN1_STAGE_AC_MASK, &fy) && fy < y - 32)
        why |= SPAWN_SLAB;
    /* the nearest flat thing over it is the top of something (no ceiling
     * between): inside a block, if most ways out are shut too (the top of
     * water faces up as well) */
    int32_t ay = 0;
    int up = 0;
    if (acr_gen1_stage_above(b->stage, x, z, y - h, &ay, &up) && up && spawn_open(b, u, x, y, z) < 5) why |= SPAWN_SOLID;
    int32_t px = x, pz = z;
    const int32_t r = u->half > 40 ? u->half : 40;
    if (acr_gen1_stage_push(b->stage, &px, &pz, y, h, r, 160)) {
        const int64_t dx = px - x, dz = pz - z;
        if (dx * dx + dz * dz > (int64_t)r * r / 4) why |= SPAWN_WALL;
    }
    return why;
}
static int spawn_boxed(const acr_gen1_battle *b, const acr_gen1_unit *u, int32_t x, int32_t y, int32_t z) {
    return spawn_stuck(b, u, x, y, z) != 0;
}

static void spawn_check(acr_gen1_battle *b, int ui) {
    acr_gen1_unit *u = &b->unit[ui];
    if (!u->spawn_fix) u->spawn_fix = 1;
    if (!b->stage || !b->mission.spec || !b->mission.spec->ours || u->down || u->ghost) return;
    if (u->kind == ACR_GEN1_KIND_PROP || u->kind == ACR_GEN1_KIND_AIM_MARKER) return;
    /* the disc's own placements were made for their maps (C6's units in the
     * corridors under the ground, C1's guns high on the hall walls): only
     * the ones a mission file puts in (add, unit, ac_unit: 50 on) */
    if (u->record < 50) return;
    const int32_t x = u->x / 64, y = u->y / 64, z = u->z / 64;
    if (!spawn_boxed(b, u, x, y, z)) return;
    u->spawn_was[0] = x; u->spawn_was[1] = y; u->spawn_was[2] = z;
    const int ground = spawn_ground_kind(u);
    const int32_t f = b->mission.spec->fence;
    for (int32_t r = SPAWN_RING; r <= SPAWN_RING_MAX; r += SPAWN_RING) {
        const int ways = r < 2000 ? 8 : 16;
        for (int a = 0; a < ways; ++a) {
            const uint16_t yaw = (uint16_t)((a * 4096 / ways + ui * 97) & 4095);
            const int32_t cx = x + acr_gen1_sin(yaw) * r / 4096, cz = z + acr_gen1_cos(yaw) * r / 4096;
            if (f > 0 && (cx > f || cx < -f || cz > f || cz < -f)) continue;
            int32_t cy = y;
            if (ground) {   /* the floor near its own height: from 600 above it to about 3,500 below
                               (the probe reaches 4,096 under where it starts; a tall reach finds nothing on
                               maps with the stand-in collision) */
                const int32_t pos[3] = { cx, y - 600, cz };
                int32_t fy = 0;
                if (!acr_gen1_stage_floor_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, 600, ACR_GEN1_STAGE_AC_MASK, &fy))
                    continue;
                cy = fy;
            }
            if (spawn_boxed(b, u, cx, cy, cz)) continue;
            u->x = u->px = u->home_x = cx * 64;
            u->y = u->py = u->home_y = cy * 64;
            u->z = u->pz = u->home_z = cz * 64;
            u->spawn_fix = 2;
            return;
        }
    }
    u->ap = 0;                                       /* nowhere to go: out of the fight, no explosion */
    u->active = 0;
    u->down = ACR_GEN1_UNIT_DOWN_TICKS;
    u->quiet = 1;
    u->spawn_fix = 3;
}

static void units_step(acr_gen1_battle *b, int ticks) {
    for (int u = 0; u < b->units; ++u)
        if (!b->unit[u].spawn_fix) spawn_check(b, u);
    /* and every 2 s or so each one again, one unit a tick: a unit walked,
     * hopped or was knocked into the map later is put back out the same way */
    if (b->units && b->mission.spec && b->mission.spec->ours) {
        const int u = (int)(b->tick_count % 64);
        if (u < b->units && b->unit[u].active && !b->unit[u].down) spawn_check(b, u);
    }
    for (int k = 0; k < ticks; ++k) {
        const int frozen = acr_gen1_mspec_frozen(b);
        for (int u = 0; u < b->units; ++u)
            if (b->unit[u].active && !frozen) unit_tick(b, u);
        if (!frozen) ++b->tick_count;
        gimmicks_tick(b);
        acr_gen1_mission_tick(b);
    }
}

/* AC against AC: two hit cylinders (radius 75, 212 tall) can't overlap.
 * Checked along the whole step, from where each stood before it, so a fast
 * boost or blade lunge can't carry one AC through the other between two
 * steps (user, 2026-11-27: it could). Passing through: the mover is put
 * back at contact on the side it came from; overlapping: both pushed apart
 * evenly. Ours: the game's own AC body test is still to be read. */
static void ac_bodies_step(acr_gen1_battle *b, int64_t was[][2]) {
    const int n = acr_gen1_battle_fighters(b);
    for (int i = 0; i < n && i < ACR_GEN1_MAX_FIGHTERS; ++i)
        for (int j = i + 1; j < n && j < ACR_GEN1_MAX_FIGHTERS; ++j) {
            acr_gen1_ac *a = &b->f[i].ac, *c = &b->f[j].ac;
            if (!b->f[i].def || !b->f[j].def) continue;
            const int64_t R = ac_radius(&b->f[i]) + ac_radius(&b->f[j]);   /* centre to centre, world units */
            /* y is down: each spans [y - height, y] */
            if (a->y / 64 - ac_height(&b->f[i]) >= c->y / 64 || c->y / 64 - ac_height(&b->f[j]) >= a->y / 64) continue;
            /* j as seen from i, before and after the step (world units) */
            const int64_t sx = (was[j][0] - was[i][0]) / 64, sz = (was[j][1] - was[i][1]) / 64;
            const int64_t ex = (c->x - a->x) / 64, ez = (c->z - a->z) / 64;
            const int64_t mx = ex - sx, mz = ez - sz, m2 = mx * mx + mz * mz;
            /* the closest the two came during the step */
            int64_t t_num = m2 ? -(sx * mx + sz * mz) : 0;
            if (t_num < 0) t_num = 0;
            if (t_num > m2) t_num = m2;
            const int64_t cx = m2 ? sx + mx * t_num / m2 : ex, cz = m2 ? sz + mz * t_num / m2 : ez;
            const int64_t e2 = ex * ex + ez * ez, s2 = sx * sx + sz * sz;
            const int crossed = cx * cx + cz * cz < R * R && e2 >= R * R && s2 >= R * R && t_num < m2;
            if (!crossed && e2 >= R * R) continue;
            int64_t nx, nz, need;
            if (crossed) {                                   /* went through: back to contact, on the near side */
                const int64_t sl = (int64_t)isqrt64((uint64_t)s2);
                /* the one that moved more takes the correction */
                const int64_t di = (a->x / 64 - was[i][0] / 64) * (a->x / 64 - was[i][0] / 64) + (a->z / 64 - was[i][1] / 64) * (a->z / 64 - was[i][1] / 64);
                const int64_t dj = (c->x / 64 - was[j][0] / 64) * (c->x / 64 - was[j][0] / 64) + (c->z / 64 - was[j][1] / 64) * (c->z / 64 - was[j][1] / 64);
                if (!sl) continue;
                const int64_t px = sx * (R + 1) / sl, pz = sz * (R + 1) / sl;   /* j from i at contact */
                if (di >= dj) {   /* i moved: put it back in front of j */
                    a->vx = a->vz = 0;
                    acr_gen1_ac_shift(a, (int32_t)((c->x / 64 - px - a->x / 64) * 64), (int32_t)((c->z / 64 - pz - a->z / 64) * 64));
                } else {
                    c->vx = c->vz = 0;
                    acr_gen1_ac_shift(c, (int32_t)((a->x / 64 + px - c->x / 64) * 64), (int32_t)((a->z / 64 + pz - c->z / 64) * 64));
                }
                continue;
            }
            /* overlapping: apart along the line between them, half each */
            const int64_t el = (int64_t)isqrt64((uint64_t)e2);
            if (el) { nx = ex; nz = ez; } else { nx = sx ? sx : 1; nz = sz; }
            const int64_t nl = el ? el : (int64_t)isqrt64((uint64_t)(nx * nx + nz * nz));
            if (!nl) continue;
            need = R + 1 - el;
            const int64_t hx = nx * need / nl / 2 + (nx > 0 ? 1 : nx < 0 ? -1 : 0), hz = nz * need / nl / 2 + (nz > 0 ? 1 : nz < 0 ? -1 : 0);
            acr_gen1_ac_shift(a, (int32_t)(-hx * 64), (int32_t)(-hz * 64));
            acr_gen1_ac_shift(c, (int32_t)(hx * 64), (int32_t)(hz * 64));
        }
}

/* Bodies: an AC can't stand inside a unit. The unit's body is a square,
 * half a side either way of its middle and turned with it, height tall;
 * the AC is its hit cylinder. An overlap pushes the AC out (units are the
 * heavier: an MT walking into an AC shoves it). Ours: the game's own body
 * test (object +0x72 / +0x74 against chunk 12) is still to be read. */
static void bodies_step(acr_gen1_battle *b) {
    const int n = acr_gen1_battle_fighters(b);
    for (int u = 0; u < b->units; ++u) {
        const acr_gen1_unit *un = &b->unit[u];
        if (!un->active || un->down || !un->half) continue;
        for (int i = 0; i < n; ++i) {
            acr_gen1_ac *ac = &b->f[i].ac;
            if (!b->f[i].def) continue;
            /* y is down: the AC spans [y - 212, y], the unit [uy - height, uy] */
            if (ac->y / 64 - ac_height(&b->f[i]) >= un->y / 64 || un->y / 64 - un->height >= ac->y / 64) continue;
            int64_t ahead, side;
            offset(un->yaw, (ac->x - un->x) / 64, (ac->z - un->z) / 64, &ahead, &side);
            const int64_t h = un->half, r = ac_radius(&b->f[i]);
            const int64_t ca = ahead < -h ? -h : ahead > h ? h : ahead;   /* nearest point of the square */
            const int64_t cs = side < -h ? -h : side > h ? h : side;
            int64_t pa = 0, ps = 0;                                      /* push, square's frame */
            if (ca == ahead && cs == side) {                             /* middle inside: shortest way out */
                const int64_t oa = h - (ahead < 0 ? -ahead : ahead), os = h - (side < 0 ? -side : side);
                if (oa < os) pa = (ahead < 0 ? -1 : 1) * (oa + r);
                else ps = (side < 0 ? -1 : 1) * (os + r);
            } else {
                const int64_t ea = ahead - ca, es = side - cs, d2 = ea * ea + es * es;
                if (d2 >= r * r) continue;
                const int64_t d = (int64_t)isqrt64((uint64_t)d2);
                if (!d) continue;
                pa = ea * (r - d) / d + (ea > 0 ? 1 : ea < 0 ? -1 : 0);
                ps = es * (r - d) / d + (es > 0 ? 1 : es < 0 ? -1 : 0);
            }
            int32_t fx, fz;
            fwd_vec(un->yaw, &fx, &fz);
            /* back to world: ahead along (fx, fz), side along (fz, -fx) (see offset) */
            const int64_t wx = (pa * fx + ps * fz) / 4096, wz = (pa * fz - ps * fx) / 4096;
            acr_gen1_ac_shift(ac, (int32_t)(wx * 64), (int32_t)(wz * 64));
        }
    }
}
