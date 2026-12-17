/* Host-run netplay for big matches: see acr_hostrun.h. */
#include "acr_hostrun.h"

#include <string.h>

#define MAGIC0 'H'
#define MAGIC1 'R'
#define VERSION 1
enum { T_STEPS = 1, T_GUEST = 2, T_BYE = 3 };
#define HOST_HEADER 31

/* ---------------- bytes ---------------- */

static void put16(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *b, uint32_t v) { put16(b, v); put16(b + 2, v >> 16); }
static uint32_t get16(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8; }
static uint32_t get32(const uint8_t *b) { return get16(b) | get16(b + 2) << 16; }

static int popcount16(uint32_t v) { int n = 0; for (; v; v &= v - 1) ++n; return n; }

/* ---------------- the match, one step ---------------- */

/* Step f with these pads and AI mask. Players the AI takes over from this
 * step get a fresh pilot, seeded from the step (the same on every machine). */
static void run_step(acr_gen1_match *m, acr_gen1_match_rules *r, const acr_gen1_battle *start, uint32_t f,
                     const acr_rb_pad pads[ACR_HR_PLAYERS], uint16_t ai_mask) {
    const uint16_t fresh = (uint16_t)(ai_mask & ~r->ai_mask);
    for (int k = 0; k < ACR_HR_PLAYERS; ++k)
        if (fresh >> k & 1)
            acr_gen1_ai_init(&m->ai[k], &r->ai[k], r->ai_seed ^ (f * 2654435761u) ^ (0x9E37u * (uint32_t)(k + 1)));
    r->ai_mask = ai_mask;
    r->human_mask = (uint16_t)(r->human_mask & ~ai_mask);
    acr_gen1_input in[ACR_HR_PLAYERS];
    acr_gen1_actions act[ACR_HR_PLAYERS];
    for (int k = 0; k < ACR_HR_PLAYERS; ++k) acr_rb_unpack(pads[k], &in[k], &act[k]);
    acr_gen1_match_step(m, start, r, in, act);
}

static int has_step(const acr_hr *hr, uint32_t f) { return hr->step_for[f % ACR_HR_RING] == f + 1; }

/* ---------------- session ---------------- */

void acr_hr_init(acr_hr *hr, int players, int local, const acr_gen1_battle *start, const acr_gen1_match_rules *rules) {
    memset(hr, 0, sizeof *hr);
    if (players < 2) players = 2;
    if (players > ACR_HR_PLAYERS) players = ACR_HR_PLAYERS;
    hr->players = players;
    hr->local = local < 0 ? 0 : local >= players ? players - 1 : local;
    hr->start = start;
    hr->rules = *rules;
    /* Every seat without the AI is a person's: their controls are used,
     * fighters 2 and up included. */
    hr->rules.human_mask = (uint16_t)(((1u << players) - 1) & ~rules->ai_mask);
    hr->ai_mask = hr->rules.ai_mask;
    acr_gen1_match_init(&hr->cur, start, &hr->rules);
    hr->conf = hr->cur;
    hr->conf_rules = hr->rules;
    for (int p = 0; p < ACR_HR_PLAYERS; ++p) hr->slack256[p] = ACR_HR_LEAD * 256;
    hr->my_slack256 = ACR_HR_LEAD * 256;
    hr->target256 = ACR_HR_LEAD * 256;
}

void acr_hr_drop(acr_hr *hr, int p) {
    if (hr->local || p <= 0 || p >= hr->players) return;
    hr->gone |= (uint16_t)(1u << p);
    hr->ai_mask |= (uint16_t)(1u << p);
}

/* Host: the pad player p's step f runs with. */
static acr_rb_pad host_pad(acr_hr *hr, int p, uint32_t f) {
    if (hr->gone >> p & 1) return 0;
    acr_rb_pad pad;
    const int exact = hr->in_for[p][f % ACR_HR_RING] == f + 1;
    hr->late256[p] += ((exact ? 0 : 100 * 256) - hr->late256[p]) / 64;
    if (exact) {
        pad = hr->in_pad[p][f % ACR_HR_RING];
        hr->late_new[p] = 0;
    } else if (hr->late_new[p]) {   /* came after its step: its presses now */
        pad = hr->late_pad[p];
        hr->late_new[p] = 0;
        ++hr->late;
    } else {
        pad = acr_rb_held(hr->last_used[p]);
        ++hr->late;
    }
    hr->last_used[p] = pad;
    return pad;
}

static void keep_hash(acr_hr *hr, uint32_t at, uint32_t h) {
    const int i = (int)((at / ACR_HR_HASH_EVERY) % ACR_HR_HASHES);
    hr->hash_at[i] = at;
    hr->hash_val[i] = h;
    hr->hash_have[i] = 1;
}

static int find_hash(const acr_hr *hr, uint32_t at, uint32_t *h) {
    const int i = (int)((at / ACR_HR_HASH_EVERY) % ACR_HR_HASHES);
    if (!hr->hash_have[i] || hr->hash_at[i] != at) return 0;
    *h = hr->hash_val[i];
    return 1;
}

/* Guest: the host's hash against ours, once we have both. */
static void check_hash(acr_hr *hr) {
    if (!hr->host_hash_frame) return;
    uint32_t mine;
    if (!find_hash(hr, hr->host_hash_frame, &mine)) return;
    hr->checked_at = hr->host_hash_frame;
    if (mine == hr->host_hash) ++hr->checks_ok;
    else if (!hr->desync_frame) hr->desync_frame = hr->host_hash_frame;
    hr->host_hash_frame = 0;
}

/* Guest: run the confirmed match through every step we have the host's pads for. */
static void advance_conf(acr_hr *hr) {
    while (hr->conf_frame < hr->have_next) {
        const uint32_t f = hr->conf_frame;
        if (!has_step(hr, f)) break;   /* (can't happen: have_next only covers held steps) */
        run_step(&hr->conf, &hr->conf_rules, hr->start, f, hr->step_pad[f % ACR_HR_RING], hr->step_ai[f % ACR_HR_RING]);
        hr->conf_frame = f + 1;
        if (hr->conf_frame % ACR_HR_HASH_EVERY == 0) keep_hash(hr, hr->conf_frame, acr_gen1_match_hash(&hr->conf));
    }
    check_hash(hr);
}

int acr_hr_tick(acr_hr *hr, acr_rb_pad local_pad) {
    const uint32_t f = hr->frame;
    if (!hr->local) {
        /* The host: every player's pad for this step, then the step. */
        acr_rb_pad *pads = hr->step_pad[f % ACR_HR_RING];
        pads[0] = local_pad;
        hr->last_used[0] = local_pad;
        for (int p = 1; p < ACR_HR_PLAYERS; ++p) pads[p] = p < hr->players ? host_pad(hr, p, f) : 0;
        hr->step_ai[f % ACR_HR_RING] = hr->ai_mask;
        hr->step_for[f % ACR_HR_RING] = f + 1;
        run_step(&hr->cur, &hr->rules, hr->start, f, pads, hr->ai_mask);
        hr->frame = f + 1;
        if (hr->frame % ACR_HR_HASH_EVERY == 0) keep_hash(hr, hr->frame, acr_gen1_match_hash(&hr->cur));
        return 1;
    }
    /* A guest: not too far past the host's pads. */
    if (f >= hr->have_next + ACR_HR_WINDOW) { ++hr->waits; return 0; }
    hr->own[f % ACR_HR_RING] = local_pad;
    hr->own_for[f % ACR_HR_RING] = f + 1;
    advance_conf(hr);
    /* What we show: the host's match so far, then our guess up to now. */
    hr->cur = hr->conf;
    acr_gen1_match_rules r = hr->conf_rules;
    acr_rb_pad guess[ACR_HR_PLAYERS] = { 0 };
    if (hr->have_next > 0 && has_step(hr, hr->have_next - 1))
        for (int p = 0; p < ACR_HR_PLAYERS; ++p) guess[p] = acr_rb_held(hr->step_pad[(hr->have_next - 1) % ACR_HR_RING][p]);
    for (uint32_t g = hr->conf_frame; g <= f; ++g) {
        guess[hr->local] = hr->own_for[g % ACR_HR_RING] == g + 1 ? hr->own[g % ACR_HR_RING] : 0;
        run_step(&hr->cur, &r, hr->start, g, guess, r.ai_mask);
        ++hr->resims;
    }
    hr->frame = f + 1;
    return 1;
}

int acr_hr_adjust(const acr_hr *hr) {
    if (!hr->local) return 0;
    if (hr->my_slack256 < hr->target256 - 160 && hr->frame + 1 < hr->have_next + ACR_HR_WINDOW) return 1;
    if (hr->my_slack256 > hr->target256 + 3 * 256) return -1;
    return 0;
}

/* ---------------- packets ---------------- */

int acr_hr_write(acr_hr *hr, int to, uint8_t *buf, int cap) {
    if (hr->local) {
        /* A guest: our pads since the host's last ack, to the host. */
        if (to != 0 || cap < ACR_HR_GUEST_PACKET_MAX) return 0;
        uint32_t first = hr->pad_ack;
        if (hr->frame > ACR_HR_PADS_MAX && first < hr->frame - ACR_HR_PADS_MAX) first = hr->frame - ACR_HR_PADS_MAX;
        int n = 0;
        uint8_t *o = buf + 18;
        for (uint32_t s = first; s < hr->frame && n < ACR_HR_PADS_MAX; ++s, ++n, o += ACR_RB_PAD_BYTES)
            acr_rb_pad_put(o, hr->own_for[s % ACR_HR_RING] == s + 1 ? hr->own[s % ACR_HR_RING] : 0);
        buf[0] = MAGIC0; buf[1] = MAGIC1; buf[2] = VERSION; buf[3] = T_GUEST;
        buf[4] = (uint8_t)hr->local;
        put32(buf + 5, hr->have_next);
        put32(buf + 9, hr->desync_frame);
        put32(buf + 13, first);
        buf[17] = (uint8_t)n;
        return 18 + n * ACR_RB_PAD_BYTES;
    }
    /* The host: the steps guest `to` lacks, as many as fit. */
    if (to <= 0 || to >= hr->players || (hr->gone >> to & 1) || cap < HOST_HEADER) return 0;
    if (cap > ACR_HR_PACKET_MAX) cap = ACR_HR_PACKET_MAX;
    uint32_t first = hr->acked[to];
    if (hr->frame >= ACR_HR_RING && first < hr->frame - ACR_HR_RING + 1) first = hr->frame - ACR_HR_RING + 1;
    const acr_rb_pad zero[ACR_HR_PLAYERS] = { 0 };
    const acr_rb_pad *prev = first > 0 && has_step(hr, first - 1) ? hr->step_pad[(first - 1) % ACR_HR_RING] : zero;
    int o = HOST_HEADER, n = 0;
    for (uint32_t s = first; s < hr->frame && n < 255; ++s) {
        const acr_rb_pad *pads = hr->step_pad[s % ACR_HR_RING];
        uint32_t changed = 0;
        for (int p = 0; p < hr->players; ++p) if (pads[p] != prev[p]) changed |= 1u << p;
        const int need = 4 + popcount16(changed) * ACR_RB_PAD_BYTES;
        if (o + need > cap) break;
        put16(buf + o, hr->step_ai[s % ACR_HR_RING]);
        put16(buf + o + 2, changed);
        o += 4;
        for (int p = 0; p < hr->players; ++p)
            if (changed >> p & 1) { acr_rb_pad_put(buf + o, pads[p]); o += ACR_RB_PAD_BYTES; }
        prev = pads;
        ++n;
    }
    /* the latest hash we have */
    uint32_t hf = 0, hv = 0;
    for (int i = 0; i < ACR_HR_HASHES; ++i)
        if (hr->hash_have[i] && hr->hash_at[i] > hf) { hf = hr->hash_at[i]; hv = hr->hash_val[i]; }
    buf[0] = MAGIC0; buf[1] = MAGIC1; buf[2] = VERSION; buf[3] = T_STEPS;
    put32(buf + 4, hr->frame);
    put32(buf + 8, first);
    buf[12] = (uint8_t)n;
    buf[13] = (uint8_t)hr->players;
    /* How early their newest pad is now (steps before we run it; a guest
     * that holds back sees this fall as we go on, so it comes back). */
    int32_t sl = hr->in_next[to] ? adv_clamp((int64_t)hr->in_next[to] - 1 - (int64_t)hr->frame) * 256 : ACR_HR_LEAD * 256;
    sl = sl < -32768 ? -32768 : sl > 32767 ? 32767 : sl;
    put16(buf + 14, (uint32_t)(uint16_t)(int16_t)sl);
    put32(buf + 16, hr->in_next[to]);
    put32(buf + 20, hf);
    put32(buf + 24, hv);
    put16(buf + 28, hr->gone);
    buf[30] = (uint8_t)(hr->late256[to] / 256);
    return o;
}

int acr_hr_write_bye(const acr_hr *hr, uint8_t *buf, int cap) {
    if (cap < 5) return 0;
    buf[0] = MAGIC0; buf[1] = MAGIC1; buf[2] = VERSION; buf[3] = T_BYE;
    buf[4] = (uint8_t)hr->local;
    return 5;
}

static int read_guest(acr_hr *hr, const uint8_t *buf, int len) {
    if (len < 18) return 0;
    const int p = buf[4];
    const int n = buf[17];
    if (p <= 0 || p >= hr->players || n > ACR_HR_PADS_MAX || len < 18 + n * ACR_RB_PAD_BYTES) return 0;
    hr->seen_at[p] = hr->frame;
    const uint32_t ack = get32(buf + 5), desync = get32(buf + 9), first = get32(buf + 13);
    if (ack > hr->acked[p] && ack <= hr->frame) hr->acked[p] = ack;
    if (desync) {
        hr->desync_from |= (uint16_t)(1u << p);
        if (!hr->desync_frame || desync < hr->desync_frame) hr->desync_frame = desync;
    }
    if (hr->gone >> p & 1) return 1;
    for (int i = 0; i < n; ++i) {
        const uint32_t s = first + (uint32_t)i;
        if (s < hr->in_next[p]) continue;   /* had it */
        const acr_rb_pad pad = acr_rb_pad_get(buf + 18 + i * ACR_RB_PAD_BYTES);
        hr->in_next[p] = s + 1;
        const int32_t early = adv_clamp((int64_t)s - (int64_t)hr->frame);   /* steps before the host runs it (negative: late) */
        hr->slack256[p] += (early * 256 - hr->slack256[p]) / 8;
        if (s >= hr->frame) {
            if (s - hr->frame < ACR_HR_RING) {
                hr->in_pad[p][s % ACR_HR_RING] = pad;
                hr->in_for[p][s % ACR_HR_RING] = s + 1;
            }
        } else {
            hr->late_pad[p] = pad;
            hr->late_new[p] = 1;
        }
    }
    return 1;
}

static int read_host(acr_hr *hr, const uint8_t *buf, int len) {
    if (len < HOST_HEADER) return 0;
    const uint32_t host_frame = get32(buf + 4), first = get32(buf + 8);
    const int n = buf[12], players = buf[13];
    if (players != hr->players) return 0;
    if (host_frame > hr->host_frame) hr->host_frame = host_frame;
    hr->my_slack256 = (int16_t)get16(buf + 14);
    const uint32_t pad_ack = get32(buf + 16);
    if (pad_ack > hr->pad_ack) hr->pad_ack = pad_ack;
    /* The host says how often our pads came too late: aim earlier for a
     * while (a jittery or lossy link), back towards ACR_HR_LEAD when not. */
    const int late_pct = buf[30];
    if (late_pct > 2 && hr->target256 < ACR_HR_LEAD_MAX * 256) hr->target256 += 24;
    else if (!late_pct && hr->target256 > ACR_HR_LEAD * 256) hr->target256 -= 2;
    const uint32_t hf = get32(buf + 20), hv = get32(buf + 24);
    if (hf && hf > hr->checked_at && (!hr->host_hash_frame || hf > hr->host_hash_frame)) {
        uint32_t mine;
        if (find_hash(hr, hf, &mine)) {   /* we are past it already */
            hr->checked_at = hf;
            if (mine == hv) ++hr->checks_ok;
            else if (!hr->desync_frame) hr->desync_frame = hf;
        } else if (hf > hr->conf_frame) {
            hr->host_hash_frame = hf;
            hr->host_hash = hv;
        }
    }
    /* The steps: only if they join on to what we have (the first one is
     * written against the step before it, which we must hold). */
    if (first > hr->have_next) return 1;
    if (first > 0 && !has_step(hr, first - 1)) return 1;
    acr_rb_pad prev[ACR_HR_PLAYERS] = { 0 };
    if (first > 0) memcpy(prev, hr->step_pad[(first - 1) % ACR_HR_RING], sizeof prev);
    int o = HOST_HEADER;
    for (int i = 0; i < n; ++i) {
        if (o + 4 > len) return 0;
        const uint32_t s = first + (uint32_t)i;
        const uint16_t ai = (uint16_t)get16(buf + o), changed = (uint16_t)get16(buf + o + 2);
        o += 4;
        if (o + popcount16(changed) * ACR_RB_PAD_BYTES > len) return 0;
        for (int p = 0; p < ACR_HR_PLAYERS; ++p)
            if (changed >> p & 1) { prev[p] = acr_rb_pad_get(buf + o); o += ACR_RB_PAD_BYTES; }
        if (s < hr->have_next) continue;   /* had it */
        if (s >= hr->conf_frame + ACR_HR_RING) break;
        memcpy(hr->step_pad[s % ACR_HR_RING], prev, sizeof prev);
        hr->step_ai[s % ACR_HR_RING] = ai;
        hr->step_for[s % ACR_HR_RING] = s + 1;
        hr->have_next = s + 1;
    }
    hr->gone = (uint16_t)get16(buf + 28);
    return 1;
}

int acr_hr_read(acr_hr *hr, const uint8_t *buf, int len) {
    if (!buf || len < 5 || buf[0] != MAGIC0 || buf[1] != MAGIC1 || buf[2] != VERSION) { ++hr->packets_bad; return 0; }
    if (buf[3] == T_BYE) {
        if (!hr->local) acr_hr_drop(hr, buf[4]);
        else if (buf[4] == 0) hr->gone |= 1;
        return 2;
    }
    int ok = 0;
    if (!hr->local && buf[3] == T_GUEST) ok = read_guest(hr, buf, len);
    else if (hr->local && buf[3] == T_STEPS) ok = read_host(hr, buf, len);
    if (ok) ++hr->packets_in; else ++hr->packets_bad;
    return ok;
}

int acr_hr_pads(const acr_hr *hr, uint32_t f, acr_rb_pad pads[ACR_HR_PLAYERS], uint16_t *ai_mask) {
    const uint32_t lim = hr->local ? hr->have_next : hr->frame;
    if (f >= lim || !has_step(hr, f)) return 0;
    memcpy(pads, hr->step_pad[f % ACR_HR_RING], sizeof(acr_rb_pad) * ACR_HR_PLAYERS);
    if (ai_mask) *ai_mask = hr->step_ai[f % ACR_HR_RING];
    return 1;
}
