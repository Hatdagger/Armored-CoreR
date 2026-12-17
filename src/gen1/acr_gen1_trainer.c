/* AI pilot training, step 2: the analyzer. See acr_gen1_trainer.h and
 * docs/AI-PILOT.md ("The analyzer"). Integer maths only. */
#include "acr_gen1_trainer.h"

#include <stddef.h>
#include <string.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_community.h"

/* ---- weights ------------------------------------------------------------- */

/* 1024 x 2^(-k/10), k = 0..9: a fight's weight halves every 10 newer ones. */
static const uint16_t k_decay[ACR_GEN1_TRAIN_HALF] = { 1024, 955, 891, 832, 776, 724, 676, 630, 588, 549 };
static int32_t age_weight(int age) {
    if (age < 0) age = 0;
    const int halves = age / ACR_GEN1_TRAIN_HALF;
    return halves > 20 ? 0 : (int32_t)k_decay[age % ACR_GEN1_TRAIN_HALF] >> halves;
}

/* The fights to read, newest first (by seq; ties keep the given order,
 * later ones newer), at most ACR_GEN1_TRAIN_MAX, and each one's weight. */
static int order(const acr_gen1_rec_summary *s, int n, const uint8_t *fitted, int idx[ACR_GEN1_TRAIN_MAX],
                 int32_t wt[ACR_GEN1_TRAIN_MAX], int *legs_out, int *same_out) {
    int m = 0;
    static int all[1024];
    if (n > 1024) { s += n - 1024; n = 1024; }
    for (int i = 0; i < n; ++i) if (s[i].format == ACR_GEN1_REC_FORMAT && s[i].live_ms) all[m++] = i;
    /* newest first: insertion sort on (seq, position), descending */
    for (int i = 1; i < m; ++i) {
        const int v = all[i];
        int j = i - 1;
        while (j >= 0 && (s[all[j]].seq < s[v].seq || (s[all[j]].seq == s[v].seq && all[j] < v))) { all[j + 1] = all[j]; --j; }
        all[j + 1] = v;
    }
    if (m > ACR_GEN1_TRAIN_MAX) m = ACR_GEN1_TRAIN_MAX;
    /* the AC's leg type: from its legs part when it was fought with, else
     * the legs of the newest fight */
    int legs = 255;
    if (fitted && fitted[ACR_GEN1_SLOT_LEGS] != ACR_GEN1_NO_PART)
        for (int i = 0; i < m && legs == 255; ++i)
            if (s[all[i]].parts[ACR_GEN1_SLOT_LEGS] == fitted[ACR_GEN1_SLOT_LEGS]) legs = (int)s[all[i]].legs;
    if (legs == 255 && fitted && m) legs = (int)s[all[0]].legs;
    int same = 0;
    for (int i = 0; i < m; ++i) {
        idx[i] = all[i];
        wt[i] = age_weight(i);
        if (legs != 255 && (int)s[all[i]].legs == legs) { wt[i] *= ACR_GEN1_TRAIN_LEGS; ++same; }
    }
    *legs_out = legs;
    *same_out = same;
    return m;
}

/* ---- small helpers ------------------------------------------------------- */

static int64_t div0(int64_t a, int64_t b) { return b > 0 ? a / b : 0; }
static uint16_t permille(int64_t part, int64_t whole) {
    const int64_t v = div0(part * 1000, whole);
    return (uint16_t)(v < 0 ? 0 : v > 1000 ? 1000 : v);
}
static uint16_t u16(int64_t v) { return (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v); }
static uint32_t u32(int64_t v) { return (uint32_t)(v < 0 ? 0 : v > 0x7FFFFFFF ? 0x7FFFFFFF : v); }

static const int32_t k_rlo[ACR_GEN1_REC_RANGES] = { 0, 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000 };
static const int32_t k_rhi[ACR_GEN1_REC_RANGES] = { 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000, 9000 };

/* The value below which `pm` permille of a binned histogram lies, read
 * straight through each bin. -1: empty. */
static int32_t quantile(const int64_t *h, int nb, const int32_t *lo, const int32_t *hi, int pm) {
    int64_t total = 0;
    for (int k = 0; k < nb; ++k) total += h[k];
    if (total <= 0) return -1;
    const int64_t want = total * pm / 1000;
    int64_t run = 0;
    for (int k = 0; k < nb; ++k) {
        if (h[k] > 0 && run + h[k] >= want) return lo[k] + (int32_t)div0((int64_t)(hi[k] - lo[k]) * (want - run), h[k]);
        run += h[k];
    }
    return hi[nb - 1];
}
static int32_t range_q(const int64_t *h, int pm) { return quantile(h, ACR_GEN1_REC_RANGES, k_rlo, k_rhi, pm); }
static int32_t energy_q(const int64_t *h, int pm) {
    static const int32_t lo[ACR_GEN1_REC_ENERGY] = { 0, 10, 20, 30, 40, 50, 60, 70, 80, 90 };
    static const int32_t hi[ACR_GEN1_REC_ENERGY] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100 };
    return quantile(h, ACR_GEN1_REC_ENERGY, lo, hi, pm);
}

/* The distance a player fights for, from where they held forward and back
 * at each distance (r: time there, f / b: forward / back held). Closer than
 * it they mostly back off, past it they mostly close in: the point that
 * disagrees with the least time. A run of bins where they did neither
 * much is the dead band: its middle is the distance and half its width
 * goes to *zone (else *zone = 250). -1: no data. Measured with AI pilots of
 * known distances (tests/test_gen1_trainer.c): within about 450 units. */
static int32_t push_point(const int64_t *r, const int64_t *f, const int64_t *b, int32_t *zone) {
    int64_t total = 0;
    for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) total += r[k];
    *zone = -1;
    if (total <= 0) return -1;
    int bins[ACR_GEN1_REC_RANGES], nb = 0;
    int32_t net[ACR_GEN1_REC_RANGES], mid[ACR_GEN1_REC_RANGES];
    for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) {
        mid[k] = k == ACR_GEN1_REC_RANGES - 1 ? 8000 : (k_rlo[k] + k_rhi[k]) / 2;
        if (r[k] * 100 >= total && r[k] > 0) { bins[nb++] = k; net[k] = (int32_t)div0((f[k] - b[k]) * 1000, r[k]); }
    }
    if (!nb) return -1;
    /* candidates: every crossing, and both ends */
    int32_t cand[ACR_GEN1_REC_RANGES + 2];
    int nc = 0;
    cand[nc++] = k_rlo[bins[0]];
    cand[nc++] = k_rhi[bins[nb - 1]];
    for (int i = 0; i + 1 < nb; ++i) {
        const int a = bins[i], c = bins[i + 1];
        if (net[a] <= 0 && net[c] > 0) cand[nc++] = mid[a] + (int32_t)div0((int64_t)(mid[c] - mid[a]) * -net[a], net[c] - net[a]);
    }
    int32_t best = cand[0];
    int64_t best_cost = -1;
    for (int i = 0; i < nc; ++i) {
        int64_t cost = 0;
        for (int j = 0; j < nb; ++j) {
            const int k = bins[j];
            if (mid[k] < cand[i]) { if (net[k] > 0) cost += r[k] * net[k]; }
            else if (net[k] < 0) cost -= r[k] * net[k];
        }
        if (best_cost < 0 || cost < best_cost) { best_cost = cost; best = cand[i]; }
    }
    /* the dead band around it: bins where it neither closed in nor backed off much */
    int at = 0;
    for (int j = 0; j < nb; ++j) if (k_rlo[bins[j]] <= best) at = j;
    for (int j = 0; j < nb;) {
        if (net[bins[j]] <= -250 || net[bins[j]] >= 250) { ++j; continue; }
        int e = j;   /* a run of neighbouring bins, all quiet */
        while (e + 1 < nb && bins[e + 1] == bins[e] + 1 && net[bins[e + 1]] > -250 && net[bins[e + 1]] < 250) ++e;
        if (e > j && at + 1 >= j && at <= e + 1) {
            const int32_t zlo = k_rlo[bins[j]], zhi = k_rhi[bins[e]];
            *zone = (zhi - zlo) / 2;
            return (zlo + zhi) / 2;
        }
        j = e + 1;
    }
    *zone = 250;
    return best + 150;   /* the bins' middles sit a little closer than the AC's want (measured) */
}

/* ---- 1. stats ------------------------------------------------------------- */

/* The summary as weighted sums, word for word (every field is a uint32). */
#define SW (sizeof(acr_gen1_rec_summary) / sizeof(uint32_t))
#define WW (sizeof(acr_gen1_rec_weapon) / sizeof(uint32_t))
#define A(f)  acc[offsetof(acr_gen1_rec_summary, f) / sizeof(uint32_t)]
#define AV(f) (&acc[offsetof(acr_gen1_rec_summary, f) / sizeof(uint32_t)])
#define WA(x, f)  (x)[offsetof(acr_gen1_rec_weapon, f) / sizeof(uint32_t)]
#define WAV(x, f) (&(x)[offsetof(acr_gen1_rec_weapon, f) / sizeof(uint32_t)])

typedef struct wacc {
    uint8_t slot, part, kind, straight, stance;
    uint16_t fights;
    int64_t fitted_ms;   /* weighted live time it was fitted */
    int64_t a[WW];
} wacc;

void acr_gen1_trainer_stats(const acr_gen1_rec_summary *s, int n, const uint8_t *fitted, acr_gen1_pilot_stats *out) {
    memset(out, 0, sizeof *out);
    out->legs = 255;
    if (!s || n <= 0) return;
    static int idx[ACR_GEN1_TRAIN_MAX];
    static int32_t wt[ACR_GEN1_TRAIN_MAX];
    int legs = 255, same = 0;
    const int m = order(s, n, fitted, idx, wt, &legs, &same);
    out->legs = (uint8_t)legs;
    out->same_legs = (uint16_t)same;
    if (!m) return;

    static int64_t acc[SW];
    static wacc wa[ACR_GEN1_TRAIN_WEAPONS];
    int nw = 0;
    memset(acc, 0, sizeof acc);
    memset(wa, 0, sizeof wa);
    int64_t blade_h[ACR_GEN1_REC_RANGES], noblade_h[ACR_GEN1_REC_RANGES];
    int64_t blade_f[ACR_GEN1_REC_RANGES], noblade_f[ACR_GEN1_REC_RANGES];
    int64_t blade_b[ACR_GEN1_REC_RANGES], noblade_b[ACR_GEN1_REC_RANGES];
    memset(blade_h, 0, sizeof blade_h);
    memset(noblade_h, 0, sizeof noblade_h);
    memset(blade_f, 0, sizeof blade_f);
    memset(noblade_f, 0, sizeof noblade_f);
    memset(blade_b, 0, sizeof blade_b);
    memset(noblade_b, 0, sizeof noblade_b);
    int64_t blade_ms = 0, noblade_ms = 0;
    /* the opening: what each fight did most in its first 5 s */
    int64_t open_w = 0, open_mv[3] = { 0, 0, 0 }, open_st[3] = { 0, 0, 0 };
    int open_mv_of[ACR_GEN1_TRAIN_MAX], open_st_of[ACR_GEN1_TRAIN_MAX];
    int64_t gun_react = 0, gun_reacts = 0, gun_pr = 0, mis_pr = 0;

    for (int i = 0; i < m; ++i) {
        const acr_gen1_rec_summary *f = &s[idx[i]];
        const int64_t w = wt[i];
        ++out->fights;
        if (f->result == ACR_GEN1_REC_WIN) ++out->wins;
        if (f->result == ACR_GEN1_REC_LOSS) ++out->losses;
        out->live_ms += f->live_ms;
        const uint32_t *u = (const uint32_t *)f;
        for (size_t k = 0; k < SW; ++k) acc[k] += (int64_t)u[k] * w;
        const int has_blade = f->parts[ACR_GEN1_SLOT_BLADE] != ACR_GEN1_NO_PART;
        for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) {
            (has_blade ? blade_h : noblade_h)[k] += (int64_t)f->range_ms[k] * w;
            (has_blade ? blade_f : noblade_f)[k] += (int64_t)f->fwd_ms[k] * w;
            (has_blade ? blade_b : noblade_b)[k] += (int64_t)f->back_ms[k] * w;
        }
        *(has_blade ? &blade_ms : &noblade_ms) += (int64_t)f->live_ms * w;
        /* the opening */
        {
            const uint32_t open = f->live_ms < ACR_GEN1_REC_OPEN_MS ? f->live_ms : ACR_GEN1_REC_OPEN_MS;
            const int mv = f->open_fwd_ms * 2 > open ? 2 : f->open_back_ms * 2 > open ? 0 : 1;
            const int st = f->open_r_ms * 2 > open ? 2 : f->open_l_ms * 2 > open ? 0 : 1;
            open_mv[mv] += w;
            open_st[st] += w;
            open_w += w;
            open_mv_of[i] = mv;
            open_st_of[i] = st;
        }
        /* fights fought mostly with guns: their box reaction isn't a wait for missile locks */
        {
            uint32_t g = 0, mi = 0;
            for (uint32_t k = 0; k < f->weapons && k < ACR_GEN1_REC_WEAPONS; ++k) {
                if (f->w[k].kind == ACR_GEN1_MISSILE) mi += f->w[k].presses;
                else if (f->w[k].kind == ACR_GEN1_GUN) g += f->w[k].presses;
            }
            gun_pr += (int64_t)g * w;
            mis_pr += (int64_t)mi * w;
            if (g + mi > 0 && mi * 5 <= g + mi) { gun_react += (int64_t)f->react_ms * w; gun_reacts += (int64_t)f->reacts * w; }
        }
        /* weapons, by slot and part */
        for (uint32_t k = 0; k < f->weapons && k < ACR_GEN1_REC_WEAPONS; ++k) {
            const acr_gen1_rec_weapon *x = &f->w[k];
            int j = 0;
            while (j < nw && !(wa[j].slot == x->slot && wa[j].part == x->part)) ++j;
            if (j == nw) {
                if (nw >= ACR_GEN1_TRAIN_WEAPONS) continue;
                ++nw;
                wa[j].slot = (uint8_t)x->slot;
                wa[j].part = (uint8_t)x->part;
                wa[j].kind = (uint8_t)x->kind;
                wa[j].straight = (uint8_t)x->straight;
                wa[j].stance = (uint8_t)x->stance;
            }
            ++wa[j].fights;
            wa[j].fitted_ms += (int64_t)f->live_ms * w;
            const uint32_t *xu = (const uint32_t *)x;
            for (size_t q = 0; q < WW; ++q) wa[j].a[q] += (int64_t)xu[q] * w;
        }
    }

    const int64_t T = A(live_ms);
    if (T <= 0) return;
    /* "a minute, x10": count * 600000 / ms */
/* (the count is kept under 2^43 so the product fits 64 bits: a damaged
 * record's nonsense counts overflowed it; 2026-12-17 audit) */
#define PER_MIN10(c, ms) u16(div0(((int64_t)(c) > ((int64_t)1 << 43) ? ((int64_t)1 << 43) : (int64_t)(c)) * 600000, (ms)))

    /* distance */
    for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) out->range[k] = permille(A(range_ms[k]), T);
    out->dist_q25 = range_q(AV(range_ms), 250);
    out->dist = range_q(AV(range_ms), 500);
    out->dist_q75 = range_q(AV(range_ms), 750);
    out->dist_blade = blade_ms ? range_q(blade_h, 500) : 0;
    out->dist_noblade = noblade_ms ? range_q(noblade_h, 500) : 0;
    if (out->dist_blade < 0) out->dist_blade = 0;
    if (out->dist_noblade < 0) out->dist_noblade = 0;
    {
        int32_t z1, z2, z3;
        out->push_dist = push_point(AV(range_ms), AV(fwd_ms), AV(back_ms), &z1);
        out->push_blade = push_point(blade_h, blade_f, blade_b, &z2);
        out->push_noblade = push_point(noblade_h, noblade_f, noblade_b, &z3);
        out->push_zone = z1;
    }
    out->blade_ms = u32(blade_ms / 1024);
    out->noblade_ms = u32(noblade_ms / 1024);
    {
        const int mb = out->dist >= 0 ? acr_gen1_rec_range_bin(out->dist) : 0;
        out->still_near = permille(A(fwd_ms[mb]) + A(back_ms[mb]), A(range_ms[mb]));
        int64_t fwd = 0, back = 0;
        for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) { fwd += A(fwd_ms[k]); back += A(back_ms[k]); }
        out->fwd = permille(fwd, T);
        out->back = permille(back, T);
    }
    /* height */
    out->air = permille(A(air_ms), T);
    out->above = permille(A(above_ms), T);
    out->below = permille(A(below_ms), T);
    /* side to side */
    out->strafe_l = permille(A(strafe_l_ms), T);
    out->strafe_r = permille(A(strafe_r_ms), T);
    out->strafe_none = permille(A(strafe_none_ms), T);
    if (A(strafe_flips)) out->strafe_hold_ms = u32(div0(A(strafe_l_ms) + A(strafe_r_ms), A(strafe_flips)));
    else out->strafe_hold_ms = u32(div0(A(strafe_l_ms) + A(strafe_r_ms), 1024));   /* never changed side */
    /* booster */
    out->boost = permille(A(boost_ms), T);
    out->boosts_min = PER_MIN10(A(boosts), T);
    out->hops_min = PER_MIN10(A(hops), T);
    out->dashes_min = PER_MIN10(A(dashes), T);
    out->burst_ms = u32(div0(A(boost_ms), A(boosts)));
    {
        int64_t far_ = 0;
        for (int k = 6; k < ACR_GEN1_REC_RANGES; ++k) far_ += A(range_ms[k]);   /* 3000 and past */
        out->far_ms = permille(far_, T);
    }
    {
        const int32_t a = energy_q(AV(boost_start_e), 100), b = energy_q(AV(boost_start_e), 500);
        const int32_t c = energy_q(AV(boost_end_e), 100), d = energy_q(AV(boost_end_e), 500);
        const int32_t e = energy_q(AV(land_e), 500);
        out->start_e10 = u16(a); out->start_e50 = u16(b);
        out->end_e10 = u16(c); out->end_e50 = u16(d);
        out->land_e50 = u16(e);
    }
    out->drains = permille(A(drains), A(boosts));
    /* threats */
    out->threat = permille(A(threat_ms), T);
    out->threat_boosts_min = PER_MIN10(A(threat_boosts), A(threat_ms));
    out->missiles = u32(A(missiles_seen) / 1024);
    out->missile_react = permille(A(missile_reacts), A(missiles_seen));
    out->missile_react_ms = u32(div0(A(missile_react_ms), A(missile_reacts)));
    /* weapons */
    out->switches_min = PER_MIN10(A(switches), T);
    out->box_react_ms = u32(div0(A(react_ms), A(reacts)));
    out->box_react_gun_ms = gun_reacts >= 5 * 1024 ? u32(div0(gun_react, gun_reacts)) : 0;
    out->missile_presses = permille(mis_pr, gun_pr + mis_pr);
    out->lock_wait_ms = u32(div0(A(lock_wait_ms), A(locks)));
    out->locks_lost = permille(A(locks_lost), A(locks));
    out->box = permille(A(box_ms), T);
    /* AP standing */
    for (int k = 0; k < ACR_GEN1_REC_STANDINGS; ++k) {
        out->stand[k] = permille(A(stand_ms[k]), T);
        out->stand_dist[k] = (int32_t)div0(A(stand_dist[k]) * 1000, A(stand_ms[k]));
        out->stand_fwd[k] = permille(A(stand_fwd_ms[k]), A(stand_ms[k]));
        out->stand_back[k] = permille(A(stand_back_ms[k]), A(stand_ms[k]));
    }
    /* low AP */
    out->low_ms = u32(A(low_ms) / 1024);
    out->low_back = permille(A(low_back_ms), A(low_ms));
    out->low_blocked = permille(A(low_blocked_ms), A(low_ms));
    out->blocked = permille(A(blocked_ms), T);
    /* the opening */
    {
        int64_t open_t = 0;
        for (int i = 0; i < m; ++i) {
            const uint32_t lm = s[idx[i]].live_ms;
            open_t += (int64_t)(lm < ACR_GEN1_REC_OPEN_MS ? lm : ACR_GEN1_REC_OPEN_MS) * wt[i];
        }
        out->open_fwd = permille(A(open_fwd_ms), open_t);
        out->open_back = permille(A(open_back_ms), open_t);
        out->open_l = permille(A(open_l_ms), open_t);
        out->open_r = permille(A(open_r_ms), open_t);
        out->open_boost = permille(A(open_boost_ms), open_t);
        out->open_air = permille(A(open_air_ms), open_t);
        const int mv = open_mv[2] >= open_mv[1] && open_mv[2] >= open_mv[0] ? 2 : open_mv[0] > open_mv[1] ? 0 : 1;
        const int st = open_st[2] >= open_st[1] && open_st[2] >= open_st[0] ? 2 : open_st[0] > open_st[1] ? 0 : 1;
        out->open_move = (int16_t)(mv - 1);
        out->open_strafe = (int16_t)(st - 1);
        int64_t agree = 0;
        for (int i = 0; i < m; ++i) if (open_mv_of[i] == mv && open_st_of[i] == st) agree += wt[i];
        out->open_agree = permille(agree, open_w);
    }
    /* weapons by part */
    {
        int64_t gun_held = 0;
        for (int j = 0; j < nw; ++j)
            if (wa[j].kind != ACR_GEN1_BLADE) for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) gun_held += WA(wa[j].a, held_ms[k]);
        for (int j = 0; j < nw; ++j) {
            const wacc *x = &wa[j];
            acr_gen1_train_weapon *o = &out->w[out->weapons++];
            o->slot = x->slot; o->part = x->part; o->kind = x->kind;
            o->straight = x->straight; o->stance = x->stance;
            o->fights = x->fights;
            int64_t held = 0;
            for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) held += WA(x->a, held_ms[k]);
            const int blade = x->kind == ACR_GEN1_BLADE;
            const int64_t in_hand = blade ? x->fitted_ms : held;
            o->held_ms = u32(in_hand / 1024);
            o->share = blade ? 0 : permille(held, gun_held);
            o->dist = blade ? 0 : range_q(WAV(x->a, held_ms), 500);
            for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) o->held_bin[k] = u32(WA(x->a, held_ms[k]) / 1024);
            if (o->dist < 0) o->dist = 0;
            const int64_t pr = WA(x->a, presses);
            o->presses = u32(pr / 1024);
            o->press_dist = (int32_t)div0(WA(x->a, press_dist), pr);
            o->press_aim = u16(div0(WA(x->a, press_aim), pr));
            o->presses_min = PER_MIN10(pr, in_hand);
            o->out_of_reach = permille(WA(x->a, out_of_reach), pr);
            o->unlocked = permille(WA(x->a, unlocked), pr);
            o->hit = permille(WA(x->a, hits), pr);
            o->whiff = blade ? permille(WA(x->a, whiffs), pr) : 0;
            if (x->kind == ACR_GEN1_MISSILE) {
                int64_t vol = 0, sum = 0;
                for (int k = 0; k < ACR_GEN1_REC_LOCKS; ++k) {
                    const int64_t c = WA(x->a, locks_at_fire[k]);
                    vol += c;
                    sum += c * (k + 1);
                    if (c > 0) o->max_locks = (uint16_t)(k + 1);
                }
                o->locks = u16(div0(sum * 10, vol));
            }
        }
    }
#undef PER_MIN10
}

/* ---- 2. the pilot ----------------------------------------------------------- */

/* Straight-line reading of a measured table (xs rising), held at the ends. */
static int32_t interp(int32_t x, const int32_t *xs, const int32_t *ys, int n) {
    if (x <= xs[0]) return ys[0];
    for (int i = 1; i < n; ++i)
        if (x <= xs[i]) return ys[i - 1] + (int32_t)div0((int64_t)(ys[i] - ys[i - 1]) * (x - xs[i - 1]), xs[i] - xs[i - 1]);
    return ys[n - 1];
}
#define TABLE(x, xs, ys) interp((x), (xs), (ys), (int)(sizeof(xs) / sizeof((xs)[0])))
static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* The tables: what the hard brain's numbers come out as in the stats,
 * measured by flying AI pilots with known numbers through the recorder
 * (the balanced pilot with one number changed, ten fights of 60 s against
 * the balanced pilot; tests/test_gen1_trainer.c keeps the round trip
 * honest). Read backwards: stat in, number out. */
/* threat boosts a minute while threatened (x10) -> dodge % */
static const int32_t k_tbm[] = { 94, 166, 256, 361, 456 }, k_dodge[] = { 0, 20, 35, 60, 100 };
/* hops a minute (x10) -> hop % */
static const int32_t k_hpm[] = { 117, 142, 192, 245, 300 }, k_hop[] = { 0, 4, 15, 40, 70 };
/* average boost length -> dodge_ms (the other burst lengths scale with it) */
static const int32_t k_burst[] = { 372, 540, 962, 1320 }, k_dodge_ms[] = { 100, 300, 800, 1500 };
/* energy at a boost start, 10th percentile -> reserve % */
static const int32_t k_se10[] = { 34, 55, 73, 90 }, k_reserve[] = { 0, 27, 50, 80 };
/* target in the box to the first press -> react_ms (past the end: sight_ms) */
static const int32_t k_boxr[] = { 100, 170, 348, 561 }, k_react[] = { 60, 120, 220, 400 };
/* react_ms -> gun presses a minute in hand (x10) at the balanced keenness */
static const int32_t k_react2[] = { 60, 120, 220, 400, 700 }, k_ppm[] = { 1268, 784, 532, 310, 182 };
/* gun presses against that, permille -> fire_gun % */
static const int32_t k_gratio[] = { 380, 860, 1000, 1400 }, k_gfire[] = { 10, 30, 65, 90 };
/* missile volleys against theirs, permille -> fire_missile % */
static const int32_t k_mratio[] = { 440, 920, 1000 }, k_mfire[] = { 10, 40, 70 };
/* average |bearing| at a gun press -> aim_err */
static const int32_t k_aim[] = { 30, 38, 55, 93, 115 }, k_aimerr[] = { 0, 30, 60, 150, 300 };
/* target in the lock box, permille of the time -> aim_err (any weapon) */
static const int32_t k_box[] = { 750, 944, 967, 975 }, k_boxaim[] = { 280, 150, 60, 0 };
/* blade swings a minute spent close (x10) -> blade % */
static const int32_t k_brate[] = { 46, 213, 285, 423 }, k_blade[] = { 5, 21, 50, 100 };
#define BOXR_GUNS     348   /* box to first press, balanced pilot, guns only */
#define BOXR_MISSILES 2025  /* ... with nine of ten presses missile volleys */
#define MISSILE_PPM 222   /* missile volleys a minute in hand (x10), balanced pilot */
#define BURST_BASE  300   /* the balanced dodge_ms the burst table is measured against */
#define DASH_RATE   217   /* dashes a minute spent past 3000 (x10), balanced pilot (dash 46) */

/* Missile volleys a minute in hand (x10) the balanced keenness gives with
 * this reaction and this wait for a lock (a pilot whose aim keeps the
 * target out of the box locks slowly and fires less, keen or not;
 * measured: 222 at a 209 ms wait, 55 at 1028). */
static int32_t missile_expect(int react, uint32_t lock_wait_ms) {
    const int32_t by_react = MISSILE_PPM * TABLE(react, k_react2, k_ppm) / k_ppm[2];
    return (int32_t)div0((int64_t)by_react * (209 + 61), (int64_t)(lock_wait_ms ? lock_wait_ms : 209) + 61);
}

static const acr_gen1_train_weapon *weapon_of(const acr_gen1_pilot_stats *st, int slot, int part) {
    for (int k = 0; k < st->weapons; ++k)
        if (st->w[k].slot == slot && st->w[k].part == part) return &st->w[k];
    return NULL;
}

/* How keen to fire guns, from presses a minute in hand against what the
 * pilot's reaction gives at the balanced keenness. Few presses with many
 * of them unlocked: a player who holds the trigger down (100 %). */
static int gun_keenness(int32_t ppm, int unlocked, int react, int box) {
    const int32_t expect = TABLE(react, k_react2, k_ppm);
    const int32_t ratio = (int32_t)div0((int64_t)ppm * 1000, expect);
    if (ratio < 400 && unlocked > 150 && box >= 900) return 100;   /* (a poor aim fires unlocked too) */
    return TABLE(ratio, k_gratio, k_gfire);
}

/* Per-weapon choice: biases that make the brain hold, at each distance,
 * the weapon the player held there most (its own scoring, the AI's
 * choose_weapon, with the pilot's general biases at 0). */
static void choice_biases(const acr_gen1_train_weapon *const *w, int n, int legs, int cannon_bias, int16_t *bias) {
    for (int i = 0; i < n; ++i) bias[i] = 0;
    if (n < 2) return;
    if (n > 4) n = 4;
    int32_t base[4][ACR_GEN1_REC_RANGES];
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < ACR_GEN1_REC_RANGES; ++j) {
            const int32_t mid = j == ACR_GEN1_REC_RANGES - 1 ? 8000 : (k_rlo[j] + k_rhi[j]) / 2;
            int32_t sc = 50;
            if (w[i]->kind == ACR_GEN1_MISSILE) sc += mid > 1500 ? 20 : -20;
            else if (w[i]->straight) sc -= mid > 5000 ? 30 : 10;
            if (w[i]->stance && legs != ACR_GEN1_LEGS_TRACKS) sc += (mid > 2500 ? 15 : -30) + cannon_bias;
            base[i][j] = sc;
        }
    int64_t best = -1;
    int best_abs = 0;
    int b[4] = { -50, -50, -50, -50 };
    for (;;) {
        int64_t got = 0;
        for (int j = 0; j < ACR_GEN1_REC_RANGES; ++j) {
            int pick = 0;
            for (int i = 1; i < n; ++i) if (base[i][j] + b[i] > base[pick][j] + b[pick]) pick = i;
            got += w[pick]->held_bin[j];
        }
        int ab = 0;
        for (int i = 0; i < n; ++i) ab += b[i] < 0 ? -b[i] : b[i];
        if (got > best || (got == best && ab < best_abs)) {
            best = got;
            best_abs = ab;
            for (int i = 0; i < n; ++i) bias[i] = (int16_t)b[i];
        }
        int i = 0;   /* next combination, steps of 5 */
        while (i < n && b[i] == 50) b[i++] = -50;
        if (i == n) break;
        b[i] += 5;
    }
}

void acr_gen1_trainer_pilot(const acr_gen1_pilot_stats *st, const uint8_t *fitted, acr_gen1_pilot *out) {
    static const uint8_t k_mid[6] = { 50, 50, 50, 50, 50, 50 };
    acr_gen1_pilot_from_sliders(out, k_mid, 50);   /* the balanced pilot: where every number starts */
    acr_gen1_pilot *p = out;
    if (!st || !st->fights || st->live_ms < 15000) return;
    const int enough = st->live_ms >= 30000;

    /* distance */
    const int build_blade = fitted ? fitted[ACR_GEN1_SLOT_BLADE] != ACR_GEN1_NO_PART : st->blade_ms > st->noblade_ms;
    if (enough && st->push_dist >= 0) {
        const int32_t all = st->push_dist;
        const int32_t with = st->push_blade >= 0 && st->blade_ms >= 20000 ? st->push_blade : all;
        const int32_t without = st->push_noblade >= 0 && st->noblade_ms >= 20000 ? st->push_noblade : all;
        p->dist = (int16_t)clampi(without, 300, 9000);
        p->dist_blade = (int16_t)clampi(with, 300, 9000);
        if (st->push_zone > 250) p->band = (int16_t)clampi(st->push_zone * 9 / 10, 50, 2000);
        else if (st->push_zone >= 0) p->band = 350;
    }

    /* side to side: how long a side is held, and a favourite side */
    if (enough && st->strafe_l + st->strafe_r > 100) {
        const int32_t r = (int32_t)div0((int64_t)st->strafe_r * 1000, st->strafe_l + st->strafe_r);
        int32_t m = 1000;
        if (r < 420 || r > 580) { p->strafe_right = (int16_t)clampi(r / 10, 0, 100); m = 2 * r * (1000 - r) / 1000; }
        if (m < 20) m = 20;
        const int64_t H = st->strafe_hold_ms;
        int32_t flip = 51;
        int64_t sm = H * flip * m / 100000 - 480;
        if (sm < 200) { flip = 100; sm = H * m / 1000 - 480; }
        if (sm < 200) sm = 200;
        if (sm > 4000) { sm = 4000; flip = (int32_t)clampi((int32_t)div0((int64_t)4480 * 100000, H * m), 1, 100); }
        p->strafe_flip = (int16_t)flip;
        p->strafe_ms = (int16_t)sm;
    }

    /* booster */
    if (enough) {
        p->dodge = (int16_t)TABLE(st->threat_boosts_min, k_tbm, k_dodge);
        p->hop = (int16_t)TABLE(st->hops_min, k_hpm, k_hop);
        p->chase_hop = (int16_t)clampi(p->hop * 3, 0, 100);
        if (st->burst_ms) {
            const int32_t dm = TABLE((int32_t)st->burst_ms, k_burst, k_dodge_ms);
            p->dodge_ms = (int16_t)clampi(dm, 50, 2000);
            p->dodge_spread = (int16_t)clampi(400 * dm / BURST_BASE, 0, 2000);
            p->dash_ms = (int16_t)clampi(500 * dm / BURST_BASE, 50, 3000);
            p->dash_spread = (int16_t)clampi(600 * dm / BURST_BASE, 0, 3000);
            p->hop_ms = (int16_t)clampi(700 * dm / BURST_BASE, 50, 3000);
            p->chase_ms = (int16_t)clampi(600 * dm / BURST_BASE, 50, 3000);
        }
        if (st->boosts_min >= 100) {   /* (a pilot that hardly boosts starts them full anyway) */
            p->reserve = (int16_t)clampi(TABLE(st->start_e10, k_se10, k_reserve), 0, 60);
            /* let-go energy: low means it rides the booster down (the floor
             * is that low); high means it lets go early */
            const int e = st->end_e10;
            p->boost_floor = (int16_t)(e <= 20 ? e : e <= 45 ? 20 : clampi(20 + (e - 45) * 26 / 10, 0, 40));
            if (p->boost_floor > p->reserve + 10) p->boost_floor = (int16_t)(p->reserve + 10);
            p->overdrain = (int16_t)clampi(st->drains * 100 / 300, 0, 100);
        }
        if (st->far_ms >= 100) {
            const int32_t rate = (int32_t)div0((int64_t)st->dashes_min * 1000, st->far_ms);
            p->dash = (int16_t)clampi(46 * rate / DASH_RATE, 0, 100);
        }
    }

    /* reactions and aim (mistakes included: slow, off target, unlocked) */
    {
        int64_t g_pr = 0, g_aim = 0, g_unl = 0, g_ms = 0, g_oor = 0, a_pr = 0;
        int64_t m_pr = 0, m_ms = 0, m_lk = 0, m_max = 0;
        for (int k = 0; k < st->weapons; ++k) {
            const acr_gen1_train_weapon *w = &st->w[k];
            if (w->kind == ACR_GEN1_GUN && !w->straight) {
                g_pr += w->presses; g_aim += (int64_t)w->press_aim * w->presses;
                g_unl += (int64_t)w->unlocked * w->presses; g_ms += w->held_ms;
            }
            if (w->kind != ACR_GEN1_BLADE) { g_oor += (int64_t)w->out_of_reach * w->presses; a_pr += w->presses; }
            if (w->kind == ACR_GEN1_MISSILE) {
                m_pr += w->presses; m_ms += w->held_ms; m_lk += (int64_t)w->locks * w->presses;
                if (w->max_locks > m_max) m_max = w->max_locks;
            }
        }
        if (st->box_react_ms && g_pr + m_pr >= 5) {
            /* box to first press: straight from gun fights; with missiles
             * in the mix, against what the balanced pilot shows with the
             * same share of missile volleys (they wait for locks: 348 ms
             * with guns, about 2000 with nine volleys in ten) */
            int32_t bx = (int32_t)st->box_react_gun_ms;
            if (!bx) {
                const int32_t expect = BOXR_GUNS + (BOXR_MISSILES - BOXR_GUNS) * st->missile_presses / 1000 * 5 / 4;
                bx = (int32_t)div0((int64_t)st->box_react_ms * BOXR_GUNS, expect);
            }
            p->react_ms = (int16_t)TABLE(bx, k_boxr, k_react);
            if (bx > k_boxr[3]) p->sight_ms = (int16_t)clampi(bx - k_boxr[3], 0, 3000);
        }
        if (st->box && g_pr + m_pr >= 5) {
            /* aim: how much of the time the target sat in the lock box (any
             * weapon), and with guns also how far off it was at a press */
            int32_t aim = TABLE(st->box, k_box, k_boxaim);
            if (g_pr >= 20) aim = (aim + TABLE((int32_t)div0(g_aim, g_pr), k_aim, k_aimerr)) / 2;
            p->aim_err = (int16_t)aim;
        }
        if (g_pr >= 5) {
            const int32_t unl = (int32_t)div0(g_unl, g_pr);
            /* the brain locks fast, so a lock-waiting pilot still fires a few
             * unlocked: only many unlocked presses move it (a sprayer) */
            p->lock_wait = (int16_t)(unl <= 10 ? 100 : unl <= 150 ? 50 : clampi(50 - (unl - 150) / 5, 0, 50));
            p->fire_gun = (int16_t)gun_keenness((int32_t)div0(g_pr * 600000, g_ms), unl, p->react_ms, st->box);
        }
        if (a_pr >= 5) p->waste = (int16_t)clampi((int32_t)div0(g_oor, a_pr) / 5, 0, 100);
        if (m_pr >= 3) {
            const int32_t avg = (int32_t)div0(m_lk, m_pr);   /* x10 */
            p->missile_locks = (int16_t)(m_max > 1 ? clampi((avg - 10) * 100 / (int32_t)((m_max - 1) * 10), 0, 100) : 0);
            const int32_t expect = missile_expect(p->react_ms, st->lock_wait_ms);
            const int32_t ratio = (int32_t)div0(div0(m_pr * 600000, m_ms) * 1000, expect);
            p->fire_missile = (int16_t)TABLE(ratio, k_mratio, k_mfire);
        }
        if (st->missiles >= 5 && st->missile_react_ms)
            p->missile_react_ms = (int16_t)clampi(((int32_t)st->missile_react_ms - 550) * 2, 0, 3000);
    }

    /* the blade: how often close in, and the reach it swings from */
    {
        const acr_gen1_train_weapon *bw = NULL;
        for (int k = 0; k < st->weapons; ++k)
            if (st->w[k].kind == ACR_GEN1_BLADE && (!bw || st->w[k].held_ms > bw->held_ms)) bw = &st->w[k];
        if (bw && bw->held_ms >= 20000) {
            const int32_t near_ = st->range[0] + st->range[1] / 2;   /* permille of the time close */
            if (near_ >= 10) {
                const int32_t rate = (int32_t)div0((int64_t)bw->presses_min * 1000, near_);
                p->blade = (int16_t)TABLE(rate, k_brate, k_blade);
            }
            if (bw->presses >= 3 && bw->press_dist > 0) p->blade_reach = (int16_t)clampi(bw->press_dist * 14 / 10, 200, 1500);
        }
    }

    /* per weapon: the parts of this AC's weapon slots the player has fought with */
    if (fitted) {
        static const uint8_t k_slot[ACR_GEN1_PILOT_WEAPONS] = {
            ACR_GEN1_SLOT_ARMS, ACR_GEN1_SLOT_HAND, ACR_GEN1_SLOT_BACK_L, ACR_GEN1_SLOT_BACK_R, ACR_GEN1_SLOT_BLADE
        };
        const acr_gen1_train_weapon *gw[ACR_GEN1_PILOT_WEAPONS];
        int gws[ACR_GEN1_PILOT_WEAPONS], ng = 0;
        const int32_t base_d = build_blade ? p->dist_blade : p->dist;
        for (int ws = 0; ws < ACR_GEN1_PILOT_WEAPONS; ++ws) {
            const int part = fitted[k_slot[ws]];
            if (part == ACR_GEN1_NO_PART) continue;
            const acr_gen1_train_weapon *w = weapon_of(st, k_slot[ws], part);
            if (!w) continue;
            acr_gen1_pilot_weapon *h = &p->weapon[ws];
            /* fitted and hardly used is a habit too: it gets a choice bias */
            const int used = w->presses >= 3 || w->held_ms >= 20000;
            if (!used && (w->kind == ACR_GEN1_BLADE || w->fights < 2)) continue;
            h->on = 1;
            h->part = (int16_t)part;
            if (w->kind == ACR_GEN1_BLADE) {
                h->fire = p->blade;
                continue;
            }
            if (w->share >= 150 && w->held_ms >= 20000 && st->dist > 0 && w->dist > 0)
                h->dist = (int16_t)clampi(base_d + w->dist - st->dist, 300, 9000);
            if (w->presses >= 5 && w->held_ms >= 10000) {
                const int32_t ppm = (int32_t)div0((int64_t)w->presses * 600000, w->held_ms);
                if (w->kind == ACR_GEN1_MISSILE) {
                    const int32_t expect = missile_expect(p->react_ms, st->lock_wait_ms);
                    h->fire = (int16_t)TABLE((int32_t)div0((int64_t)ppm * 1000, expect), k_mratio, k_mfire);
                } else h->fire = (int16_t)gun_keenness(ppm, w->unlocked, p->react_ms, st->box);
            }
            gw[ng] = w;
            gws[ng++] = ws;
        }
        if (ng >= 2) {   /* which one it holds where: the choice goes to the weapons' own biases */
            int16_t b[ACR_GEN1_PILOT_WEAPONS];
            choice_biases(gw, ng, st->legs == 255 ? ACR_GEN1_LEGS_TWO : st->legs, p->cannon_bias, b);
            for (int i = 0; i < ng && i < 4; ++i) p->weapon[gws[i]].bias = b[i];
            p->missile_bias = p->gun_bias = 0;
        }
    }

    /* AP standing: closer or further when ahead / behind */
    if (enough && st->stand[ACR_GEN1_REC_EVEN] >= 100) {
        const int32_t even = st->stand_dist[ACR_GEN1_REC_EVEN];
        if (st->stand[ACR_GEN1_REC_AHEAD] >= 100) {
            const int32_t d = st->stand_dist[ACR_GEN1_REC_AHEAD] - even;
            p->ahead_push = (int16_t)(d > 300 || d < -300 ? clampi(d, -3000, 3000) : 0);
        }
        if (st->stand[ACR_GEN1_REC_BEHIND] >= 100) {
            const int32_t d = st->stand_dist[ACR_GEN1_REC_BEHIND] - even;
            p->behind_push = (int16_t)(d > 300 || d < -300 ? clampi(d, -3000, 3000) : 0);
        }
    }
    /* low on AP: backing off, staying behind cover */
    if (st->low_ms >= 8000 && st->low_back >= st->back + 150) {
        p->retreat_ap = 30;
        p->retreat_dist = (int16_t)clampi((st->low_back - st->back) * 6, 0, 5000);
        if (st->low_blocked >= st->blocked + 100) p->cover = (int16_t)clampi((st->low_blocked - st->blocked) / 5, 0, 100);
    }
    /* the opening: only a routine most fights share */
    if (st->fights >= 3 && st->open_agree >= 700) {
        const int mv = st->open_move > 0 ? st->open_fwd : st->open_move < 0 ? st->open_back : 0;
        const int sd = st->open_strafe > 0 ? st->open_r : st->open_strafe < 0 ? st->open_l : 0;
        const int act = mv > sd ? mv : sd;
        if (act >= 500 || st->open_boost >= 500) {
            p->open_ms = (int16_t)clampi((act > st->open_boost ? act : st->open_boost) * 5, 0, 5000);
            p->open_move = (int16_t)(mv >= 500 ? st->open_move : 0);
            p->open_strafe = (int16_t)(sd >= 500 ? st->open_strafe : 0);
            p->open_boost = (int16_t)(st->open_boost >= 500);
            p->open_hop = (int16_t)(st->open_air >= 500);
        }
    }
    p->present = 1;
    acr_gen1_pilot_clamp(p);
}

void acr_gen1_trainer_fit(const acr_gen1_rec_summary *s, int n, const uint8_t *fitted, acr_gen1_pilot *out) {
    static acr_gen1_pilot_stats st;
    acr_gen1_trainer_stats(s, n, fitted, &st);
    acr_gen1_trainer_pilot(&st, fitted, out);
}

/* ---- parts with data, BEST FIT ---------------------------------------------- */

void acr_gen1_trainer_parts(const acr_gen1_rec_summary *s, int n, acr_gen1_train_parts *out) {
    memset(out, 0, sizeof *out);
    static int idx[ACR_GEN1_TRAIN_MAX];
    static int32_t wt[ACR_GEN1_TRAIN_MAX];
    int legs, same;
    const int m = order(s, n, NULL, idx, wt, &legs, &same);
    for (int i = 0; i < m; ++i) {
        const acr_gen1_rec_summary *f = &s[idx[i]];
        const uint32_t ms = (uint32_t)((int64_t)f->live_ms * wt[i] / 1024);
        out->total_ms += ms;
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) {
            const uint32_t part = f->parts[k];
            if (part >= ACR_GEN1_PART_MAX) continue;
            out->ms[k][part] += ms;
            if (out->fights[k][part] < 65535) ++out->fights[k][part];
        }
        for (int b = 0; b < ACR_GEN1_OPTION_MAX; ++b) if (f->options & (1u << b)) out->option_ms[b] += ms;
    }
}

int acr_gen1_trainer_stages(const acr_gen1_rec_summary *s, int n, uint8_t *out, int max) {
    uint8_t seen[256];
    memset(seen, 0, sizeof seen);
    for (int i = 0; i < n; ++i)
        if (s[i].format == ACR_GEN1_REC_FORMAT && s[i].stage >= 1 && s[i].stage <= 256) seen[s[i].stage - 1] = 1;
    int m = 0;
    for (int id = 0; id < 256 && m < max; ++id) if (seen[id]) out[m++] = (uint8_t)id;
    return m;
}

int acr_gen1_trainer_confidence(const acr_gen1_train_parts *p, int slot, int part) {
    if (slot < 0 || slot >= ACR_GEN1_SLOT_COUNT || part < 0 || part >= ACR_GEN1_PART_MAX || !p->fights[slot][part]) return 0;
    return p->fights[slot][part] >= 3 && p->ms[slot][part] >= 60000 ? 2 : 1;
}

int acr_gen1_trainer_best_fit(const acr_gen1_rec_summary *s, int n, const acr_gen1_catalog *c,
                              const acr_gen1_saved_build *look, acr_gen1_saved_build *out) {
    static int idx[ACR_GEN1_TRAIN_MAX];
    static int32_t wt[ACR_GEN1_TRAIN_MAX];
    int legs, same;
    const int m = order(s, n, NULL, idx, wt, &legs, &same);
    if (!m) return 0;
    static acr_gen1_train_parts use;
    acr_gen1_trainer_parts(s, n, &use);
    /* the whole ACs fought with, by weighted time */
    static int64_t whole[ACR_GEN1_TRAIN_MAX];
    static int first[ACR_GEN1_TRAIN_MAX];
    int nwh = 0;
    for (int i = 0; i < m; ++i) {
        const acr_gen1_rec_summary *f = &s[idx[i]];
        int j = 0;
        for (; j < nwh; ++j) {
            const acr_gen1_rec_summary *g = &s[idx[first[j]]];
            if (!memcmp(g->parts, f->parts, sizeof f->parts) && g->options == f->options) break;
        }
        if (j == nwh) { first[nwh] = i; whole[nwh++] = 0; }
        whole[j] += (int64_t)f->live_ms * wt[i];
    }
    acr_gen1_saved_build b;
    if (look) b = *look; else memset(&b, 0, sizeof b);
    int found = 0;
    static uint8_t tried[ACR_GEN1_TRAIN_MAX];
    memset(tried, 0, sizeof tried);
    for (int round = 0; round < nwh && !found; ++round) {
        int best = -1;
        for (int j = 0; j < nwh; ++j) if (!tried[j] && (best < 0 || whole[j] > whole[best])) best = j;
        tried[best] = 1;
        const acr_gen1_rec_summary *g = &s[idx[first[best]]];
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) b.fitted[k] = (uint8_t)(g->parts[k] < ACR_GEN1_PART_MAX ? g->parts[k] : ACR_GEN1_NO_PART);
        b.options = (uint16_t)g->options;
        found = !acr_gen1_community_check(&b, c);
    }
    if (!found) return 0;
    /* then each slot's most used part, where the AC still passes */
    static const uint8_t k_order[ACR_GEN1_SLOT_COUNT] = {
        ACR_GEN1_SLOT_LEGS, ACR_GEN1_SLOT_CORE, ACR_GEN1_SLOT_ARMS, ACR_GEN1_SLOT_HAND, ACR_GEN1_SLOT_BLADE,
        ACR_GEN1_SLOT_BACK_L, ACR_GEN1_SLOT_BACK_R, ACR_GEN1_SLOT_HEAD, ACR_GEN1_SLOT_BOOSTER,
        ACR_GEN1_SLOT_GENERATOR, ACR_GEN1_SLOT_FCS
    };
    for (int o = 0; o < ACR_GEN1_SLOT_COUNT; ++o) {
        const int k = k_order[o];
        int top = -1;
        for (int part = 0; part < ACR_GEN1_PART_MAX; ++part)
            if (use.ms[k][part] && (top < 0 || use.ms[k][part] > use.ms[k][top])) top = part;
        const int now = b.fitted[k];
        uint32_t now_ms = 0;   /* the slot left empty counts as a choice too */
        if (now < ACR_GEN1_PART_MAX) now_ms = use.ms[k][now];
        else {
            uint32_t fitted_ms = 0;
            for (int part = 0; part < ACR_GEN1_PART_MAX; ++part) fitted_ms += use.ms[k][part];
            now_ms = use.total_ms > fitted_ms ? use.total_ms - fitted_ms : 0;
        }
        if (top < 0 || top == now || use.ms[k][top] <= now_ms) continue;
        b.fitted[k] = (uint8_t)top;
        if (acr_gen1_community_check(&b, c)) b.fitted[k] = (uint8_t)now;   /* doesn't fit with the rest: keep */
    }
    *out = b;
    return 1;
}
