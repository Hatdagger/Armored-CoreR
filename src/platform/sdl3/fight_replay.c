/* Fight replays: recording and watching (fight_replay.h). */
#include "fight_replay.h"

#include <stdlib.h>
#include <string.h>

#define FR_IN_BYTES (ACR_GEN1_MAX_FIGHTERS * (sizeof(acr_gen1_input) + sizeof(acr_gen1_actions)))
#define FR_CHECK_EVERY 30

static void step_default(acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]) {
    acr_gen1_battle_step(b, in, act);
}
static fr_step_fn g_step = step_default;
void fr_set_step(fr_step_fn fn) { g_step = fn ? fn : step_default; }

typedef struct fr_chunk {
    uint8_t *d;
    size_t n, cap;
    int first;   /* its first step */
    int steps;   /* steps in it */
} fr_chunk;

static fr_chunk g_ring[FR_MAX_CHUNKS];
static int g_head, g_count;            /* oldest chunk, chunks kept */
static int g_total;                    /* steps recorded */
static acr_gen1_battle *g_post;        /* the battle after the last step recorded */
static int g_have_post;
static uint8_t g_prev_in[FR_IN_BYTES]; /* the last step's controls (the next ones are kept as changes) */
static uint8_t *g_scratch;             /* fr_rle_bound(sizeof battle) */

static uint32_t fnv(const void *p, size_t n) {
    const uint8_t *b = p;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* File mode (fr_import): bases against this template, pointers put back. */
static int g_file;
static acr_gen1_battle *g_tmpl;
static fr_link_fn g_link;

/* A mission's pointers become FR_PTR_SET (or stay NULL), so a file still
 * says which ones were set and the watching PC puts its own back there
 * (fr_link_fn); the fighters' figures and the stage are always put back. */
#define FR_PTR_SET(p) ((p) ? (void *)(uintptr_t)1 : NULL)
void fr_sanitize(acr_gen1_battle *b) {
    for (int f = 0; f < ACR_GEN1_MAX_FIGHTERS; ++f) b->f[f].def = NULL;
    for (int u = 0; u < ACR_GEN1_MAX_UNITS; ++u) {
        b->unit[u].motion = FR_PTR_SET(b->unit[u].motion);
        b->unit[u].eac = FR_PTR_SET(b->unit[u].eac);
    }
    b->stage = NULL;
    b->moving = NULL;
    b->eac = FR_PTR_SET(b->eac);
    b->eac_w = FR_PTR_SET(b->eac_w);
    b->mission.spec = FR_PTR_SET(b->mission.spec);
    b->mission.sections = FR_PTR_SET(b->mission.sections);
}

/* The check every 30 steps: the battle without its pointers. */
static uint32_t check_of(const acr_gen1_battle *b) {
    static acr_gen1_battle *tmp;
    if (!tmp) tmp = malloc(sizeof *tmp);
    if (!tmp) return fnv(b, sizeof *b);
    memcpy(tmp, b, sizeof *tmp);
    fr_sanitize(tmp);
    return fnv(tmp, sizeof *tmp);
}

/* ---- codec ---- */

static size_t put_var(uint8_t *o, size_t v) {
    size_t k = 0;
    while (v >= 0x80) { o[k++] = (uint8_t)(v | 0x80); v >>= 7; }
    o[k++] = (uint8_t)v;
    return k;
}
static int get_var(const uint8_t *in, size_t len, size_t *pos, size_t *v) {
    size_t r = 0;
    for (int sh = 0; sh < 63; sh += 7) {
        if (*pos >= len) return 0;
        const uint8_t c = in[(*pos)++];
        r |= (size_t)(c & 0x7f) << sh;
        if (!(c & 0x80)) { *v = r; return 1; }
    }
    return 0;
}

size_t fr_rle_bound(size_t n) { return n + (n / 8 + 2) * 20 + 32; }

size_t fr_rle_xor(const uint8_t *a, const uint8_t *b, size_t n, uint8_t *out) {
    size_t i = 0, o = 0;
    while (i < n) {
        size_t z = i;
        while (z < n && a[z] == (b ? b[z] : 0)) ++z;
        /* literals run until 8 zeros in a row (a shorter gap is cheaper kept) */
        size_t e = z, quiet = 0;
        while (e < n && quiet < 8) {
            if (a[e] == (b ? b[e] : 0)) ++quiet; else quiet = 0;
            ++e;
        }
        if (quiet) e -= quiet;
        o += put_var(out + o, z - i);
        o += put_var(out + o, e - z);
        for (size_t k = z; k < e; ++k) out[o++] = (uint8_t)(a[k] ^ (b ? b[k] : 0));
        i = e;
    }
    return o;
}

size_t fr_rle_apply(const uint8_t *in, size_t in_len, uint8_t *dst, size_t n) {
    size_t pos = 0, i = 0;
    while (i < n) {
        size_t z, l;
        if (!get_var(in, in_len, &pos, &z) || !get_var(in, in_len, &pos, &l)) return 0;
        if (z > n - i || l > n - i - z || l > in_len - pos) return 0;
        i += z;
        for (size_t k = 0; k < l; ++k) dst[i + k] ^= in[pos + k];
        i += l;
        pos += l;
    }
    return pos ? pos : 0;
}

/* ---- recording ---- */

static int chunk_put(fr_chunk *c, const void *p, size_t n) {
    if (c->n + n > c->cap) {
        size_t cap = c->cap ? c->cap : 64 * 1024;
        while (c->n + n > cap) cap *= 2;
        uint8_t *d = realloc(c->d, cap);
        if (!d) return 0;
        c->d = d;
        c->cap = cap;
    }
    memcpy(c->d + c->n, p, n);
    c->n += n;
    return 1;
}

static void pack_in(uint8_t *o, const acr_gen1_input in[], const acr_gen1_actions act[]) {
    memcpy(o, in, ACR_GEN1_MAX_FIGHTERS * sizeof(acr_gen1_input));
    memcpy(o + ACR_GEN1_MAX_FIGHTERS * sizeof(acr_gen1_input), act, ACR_GEN1_MAX_FIGHTERS * sizeof(acr_gen1_actions));
}

void fr_reset(void) {
    for (int i = 0; i < FR_MAX_CHUNKS; ++i) { g_ring[i].n = 0; g_ring[i].steps = 0; }
    g_head = g_count = g_total = 0;
    g_have_post = 0;
    g_file = 0;
    fr_play_close();
}

static fr_chunk *chunk_last(void) { return g_count ? &g_ring[(g_head + g_count - 1) % FR_MAX_CHUNKS] : NULL; }

void fr_before_step(const acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]) {
    if (!g_post) g_post = malloc(sizeof *g_post);
    if (!g_scratch) g_scratch = malloc(fr_rle_bound(sizeof *b));
    if (!g_post || !g_scratch || fr_playing() || g_file) return;
    uint8_t cur[FR_IN_BYTES];
    memset(cur, 0, sizeof cur);
    pack_in(cur, in, act);
    fr_chunk *c = chunk_last();
    uint8_t flags = 0;
    if (!c || c->steps >= FR_CHUNK_STEPS) {   /* a new base */
        if (g_count == FR_MAX_CHUNKS) { g_ring[g_head].n = 0; g_ring[g_head].steps = 0; g_head = (g_head + 1) % FR_MAX_CHUNKS; --g_count; }
        c = &g_ring[(g_head + g_count) % FR_MAX_CHUNKS];
        ++g_count;
        c->n = 0;
        c->steps = 0;
        c->first = g_total;
        const size_t bn = fr_rle_xor((const uint8_t *)b, NULL, sizeof *b, g_scratch);
        if (!chunk_put(c, g_scratch, bn)) { fr_reset(); return; }
        memset(g_prev_in, 0, sizeof g_prev_in);
    } else if (g_have_post && memcmp(b, g_post, sizeof *b) != 0) flags |= 1;   /* the game changed it between steps */
    if (!chunk_put(c, &flags, 1)) { fr_reset(); return; }
    size_t n = fr_rle_xor(cur, g_prev_in, sizeof cur, g_scratch);
    if (!chunk_put(c, g_scratch, n)) { fr_reset(); return; }
    if (flags & 1) {
        n = fr_rle_xor((const uint8_t *)b, (const uint8_t *)g_post, sizeof *b, g_scratch);
        if (!chunk_put(c, g_scratch, n)) { fr_reset(); return; }
    }
    memcpy(g_prev_in, cur, sizeof cur);
}

void fr_after_step(const acr_gen1_battle *b) {
    fr_chunk *c = chunk_last();
    if (!c || !g_post || fr_playing() || g_file) return;
    memcpy(g_post, b, sizeof *b);
    g_have_post = 1;
    ++c->steps;
    ++g_total;
    if (c->steps % FR_CHECK_EVERY == 0) {
        const uint32_t h = check_of(b);
        if (!chunk_put(c, &h, 4)) fr_reset();
    }
}

int fr_steps(void) { return g_total; }
int fr_first(void) { return g_count ? g_ring[g_head].first : 0; }
size_t fr_bytes(void) {
    size_t s = 0;
    for (int i = 0; i < g_count; ++i) s += g_ring[(g_head + i) % FR_MAX_CHUNKS].n;
    return s;
}

/* ---- watching ---- */

static struct {
    int on;
    acr_gen1_battle *b;
    acr_gen1_ac prev[ACR_GEN1_MAX_FIGHTERS];
    int pos;          /* steps run (the battle is after step pos - 1) */
    int chunk;        /* index from the oldest kept */
    size_t off;       /* the next record in it */
    int k;            /* steps of it run */
    uint8_t in[FR_IN_BYTES];
    int bad;
} P;

static int load_base(int ci) {
    const fr_chunk *c = &g_ring[(g_head + ci) % FR_MAX_CHUNKS];
    if (g_file) memcpy(P.b, g_tmpl, sizeof *P.b);
    else memset(P.b, 0, sizeof *P.b);
    const size_t used = fr_rle_apply(c->d, c->n, (uint8_t *)P.b, sizeof *P.b);
    if (!used) return 0;
    if (g_file && g_link) g_link(P.b);
    P.chunk = ci;
    P.off = used;
    P.k = 0;
    P.pos = c->first;
    memset(P.in, 0, sizeof P.in);
    for (int f = 0; f < ACR_GEN1_MAX_FIGHTERS; ++f) P.prev[f] = P.b->f[f].ac;
    return 1;
}

int fr_play_open(void) {
    if (!g_count || !g_total) return 0;
    if (!P.b) P.b = malloc(sizeof *P.b);
    if (!P.b) return 0;
    P.on = 1;
    P.bad = 0;
    if (!load_base(0)) { P.on = 0; return 0; }
    return 1;
}
void fr_play_close(void) { P.on = 0; }
int fr_playing(void) { return P.on; }
const acr_gen1_battle *fr_play_battle(void) { return P.on ? P.b : NULL; }
const acr_gen1_ac *fr_play_prev(int f) { return P.on && f >= 0 && f < ACR_GEN1_MAX_FIGHTERS ? &P.prev[f] : NULL; }
int fr_play_pos(void) { return P.pos; }
int fr_play_mismatches(void) { return P.bad; }

static int step_one(void) {
    if (!P.on || P.pos >= g_total) return 0;
    const fr_chunk *c = &g_ring[(g_head + P.chunk) % FR_MAX_CHUNKS];
    if (P.k >= c->steps) {   /* on to the next chunk: its base is where this one ends */
        if (P.chunk + 1 >= g_count) return 0;
        acr_gen1_ac keep[ACR_GEN1_MAX_FIGHTERS];
        for (int f = 0; f < ACR_GEN1_MAX_FIGHTERS; ++f) keep[f] = P.b->f[f].ac;
        if (!load_base(P.chunk + 1)) return 0;
        for (int f = 0; f < ACR_GEN1_MAX_FIGHTERS; ++f) P.prev[f] = keep[f];
        c = &g_ring[(g_head + P.chunk) % FR_MAX_CHUNKS];
    }
    if (P.off >= c->n) return 0;
    const uint8_t flags = c->d[P.off++];
    size_t used = fr_rle_apply(c->d + P.off, c->n - P.off, P.in, sizeof P.in);
    if (!used) return 0;
    P.off += used;
    if (flags & 1) {
        if (g_file) fr_sanitize(P.b);   /* (a file's changes are between battles without pointers) */
        used = fr_rle_apply(c->d + P.off, c->n - P.off, (uint8_t *)P.b, sizeof *P.b);
        if (!used) return 0;
        P.off += used;
        if (g_file && g_link) g_link(P.b);
    }
    acr_gen1_input in[ACR_GEN1_MAX_FIGHTERS];
    acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS];
    memcpy(in, P.in, sizeof in);
    memcpy(act, P.in + sizeof in, sizeof act);
    for (int f = 0; f < ACR_GEN1_MAX_FIGHTERS; ++f) P.prev[f] = P.b->f[f].ac;
    g_step(P.b, in, act);
    ++P.k;
    ++P.pos;
    if (P.k % FR_CHECK_EVERY == 0) {
        if (P.off + 4 > c->n) return 0;
        uint32_t h;
        memcpy(&h, c->d + P.off, 4);
        P.off += 4;
        if (h != check_of(P.b)) ++P.bad;
    }
    return 1;
}

int fr_play_advance(int n) {
    int ran = 0;
    while (ran < n && step_one()) ++ran;
    return ran;
}

int fr_play_seek(int pos) {
    if (!P.on) return 0;
    const int lo = fr_first();
    if (pos < lo) pos = lo;
    if (pos > g_total) pos = g_total;
    if (pos == P.pos) return 0;
    if (pos < P.pos || pos >= g_ring[(g_head + P.chunk) % FR_MAX_CHUNKS].first + FR_CHUNK_STEPS) {
        int ci = g_count - 1;   /* the last chunk starting at or before pos */
        while (ci > 0 && g_ring[(g_head + ci) % FR_MAX_CHUNKS].first > pos) --ci;
        if (!load_base(ci)) { P.on = 0; return 0; }
    }
    fr_play_advance(pos - P.pos);
    return 1;
}

/* ---- files ---- */

typedef struct fr_buf { uint8_t *d; size_t n, cap; int bad; } fr_buf;

static void buf_put(fr_buf *o, const void *p, size_t n) {
    if (o->bad) return;
    if (o->n + n > o->cap) {
        size_t cap = o->cap ? o->cap : 256 * 1024;
        while (o->n + n > cap) cap *= 2;
        uint8_t *d = realloc(o->d, cap);
        if (!d) { o->bad = 1; return; }
        o->d = d;
        o->cap = cap;
    }
    memcpy(o->d + o->n, p, n);
    o->n += n;
}
static void buf_u32(fr_buf *o, uint32_t v) {
    const uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    buf_put(o, b, 4);
}
static int get_u32(const uint8_t *in, size_t n, size_t *pos, uint32_t *v) {
    if (*pos + 4 > n) return 0;
    const uint8_t *b = in + *pos;
    *v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    *pos += 4;
    return 1;
}

static int g_export_bad;
int fr_export_mismatches(void) { return g_export_bad; }

size_t fr_export(const acr_gen1_battle *tmpl, uint8_t **out) {
    *out = NULL;
    g_export_bad = 0;
    if (!g_count || !g_total || g_file) return 0;
    acr_gen1_battle *B = malloc(sizeof *B), *S = malloc(sizeof *S), *S0 = malloc(sizeof *S0);
    uint8_t *scr = malloc(fr_rle_bound(sizeof *B));
    fr_buf o = { 0 };
    int ok = B && S && S0 && scr;
    buf_u32(&o, (uint32_t)g_count);
    for (int ci = 0; ok && ci < g_count; ++ci) {
        const fr_chunk *c = &g_ring[(g_head + ci) % FR_MAX_CHUNKS];
        fr_buf ch = { 0 };
        memset(B, 0, sizeof *B);
        size_t off = fr_rle_apply(c->d, c->n, (uint8_t *)B, sizeof *B);
        if (!off) { ok = 0; break; }
        memcpy(S, B, sizeof *S);
        fr_sanitize(S);
        buf_put(&ch, scr, fr_rle_xor((const uint8_t *)S, (const uint8_t *)tmpl, sizeof *S, scr));
        uint8_t in[FR_IN_BYTES];
        memset(in, 0, sizeof in);
        for (int k = 0; ok && k < c->steps; ++k) {
            if (off >= c->n) { ok = 0; break; }
            const uint8_t flags = c->d[off++];
            const size_t used = fr_rle_apply(c->d + off, c->n - off, in, sizeof in);
            if (!used) { ok = 0; break; }
            buf_put(&ch, &flags, 1);
            buf_put(&ch, c->d + off, used);   /* (controls: as recorded) */
            off += used;
            if (flags & 1) {   /* the game's change between steps, pointers left out */
                memcpy(S0, B, sizeof *S0);
                fr_sanitize(S0);
                const size_t u2 = fr_rle_apply(c->d + off, c->n - off, (uint8_t *)B, sizeof *B);
                if (!u2) { ok = 0; break; }
                off += u2;
                memcpy(S, B, sizeof *S);
                fr_sanitize(S);
                buf_put(&ch, scr, fr_rle_xor((const uint8_t *)S, (const uint8_t *)S0, sizeof *S, scr));
            }
            acr_gen1_input ins[ACR_GEN1_MAX_FIGHTERS];
            acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS];
            memcpy(ins, in, sizeof ins);
            memcpy(act, in + sizeof ins, sizeof act);
            g_step(B, ins, act);
            if ((k + 1) % FR_CHECK_EVERY == 0) {
                uint32_t was = 0;
                if (off + 4 <= c->n) memcpy(&was, c->d + off, 4);
                off += 4;
                const uint32_t h = check_of(B);
                if (h != was) ++g_export_bad;
                buf_put(&ch, &h, 4);
            }
        }
        buf_u32(&o, (uint32_t)c->first);
        buf_u32(&o, (uint32_t)c->steps);
        buf_u32(&o, (uint32_t)ch.n);
        buf_put(&o, ch.d, ch.n);
        if (ch.bad) ok = 0;
        free(ch.d);
    }
    free(B); free(S); free(S0); free(scr);
    if (!ok || o.bad) { free(o.d); return 0; }
    *out = o.d;
    return o.n;
}

int fr_import(const uint8_t *in, size_t n, const acr_gen1_battle *tmpl, fr_link_fn link) {
    fr_reset();
    if (!g_tmpl) g_tmpl = malloc(sizeof *g_tmpl);
    if (!g_tmpl || !tmpl) return 0;
    memcpy(g_tmpl, tmpl, sizeof *g_tmpl);
    g_link = link;
    size_t pos = 0;
    uint32_t chunks;
    if (!get_u32(in, n, &pos, &chunks) || chunks == 0 || chunks > FR_MAX_CHUNKS) return 0;
    for (uint32_t i = 0; i < chunks; ++i) {
        uint32_t first, steps, len;
        if (!get_u32(in, n, &pos, &first) || !get_u32(in, n, &pos, &steps) || !get_u32(in, n, &pos, &len) ||
            len > n - pos || steps > FR_CHUNK_STEPS || (i && first != (uint32_t)g_total)) { fr_reset(); return 0; }
        fr_chunk *c = &g_ring[i];
        c->n = 0;
        if (!chunk_put(c, in + pos, len)) { fr_reset(); return 0; }
        c->first = (int)first;
        c->steps = (int)steps;
        if (i == 0) g_total = (int)first;
        g_total += (int)steps;
        pos += len;
        ++g_count;
    }
    g_head = 0;
    g_file = 1;
    return 1;
}

int fr_from_file(void) { return g_file; }
