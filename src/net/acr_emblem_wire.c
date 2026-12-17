/* Emblems over the network: see acr_emblem_wire.h. */
#include "acr_emblem_wire.h"

#include <stdlib.h>
#include <string.h>

#define HEAD 6

/* Fully see-through pixels are all one colour: 0, 0, 0, 0. */
static uint32_t px_key(const uint8_t *p) {
    if (!p[3]) return 0;
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* 256 x 256 -> 128 x 128: each 2 x 2 block, colour weighted by alpha. */
static void halve(const uint8_t *in, int w, uint8_t *out) {
    const int o = w / 2;
    for (int y = 0; y < o; ++y)
        for (int x = 0; x < o; ++x) {
            unsigned c[3] = { 0, 0, 0 }, a = 0;
            for (int k = 0; k < 4; ++k) {
                const uint8_t *p = in + 4 * ((2 * y + k / 2) * w + 2 * x + k % 2);
                for (int i = 0; i < 3; ++i) c[i] += (unsigned)p[i] * p[3];
                a += p[3];
            }
            uint8_t *d = out + 4 * (y * o + x);
            if (!a) { memset(d, 0, 4); continue; }
            for (int i = 0; i < 3; ++i) d[i] = (uint8_t)((c[i] + a / 2) / a);
            d[3] = (uint8_t)((a + 2) / 4);
        }
}

typedef struct bin { uint32_t n, s[4]; } bin;

static int by_count(const void *a, const void *b) {
    const bin *x = *(const bin *const *)a, *y = *(const bin *const *)b;
    return x->n < y->n ? 1 : x->n > y->n ? -1 : 0;
}

/* The palette and indexes for n pixels. Exact when there are 256 colours or
 * fewer; otherwise the 256 busiest colour boxes (4 bits a channel, 2 of
 * alpha), each pixel then taking the nearest. Returns the colour count, 0
 * if out of memory. */
static int palette(const uint8_t *px, int n, uint8_t pal[256][4], uint8_t *idx) {
    uint32_t keys[256];
    int count = 0, exact = 1;
    for (int i = 0; i < n && exact; ++i) {
        const uint32_t k = px_key(px + 4 * i);
        int j = 0;
        while (j < count && keys[j] != k) ++j;
        if (j == count) {
            if (count == 256) { exact = 0; break; }
            keys[count++] = k;
        }
        idx[i] = (uint8_t)j;
    }
    if (exact) {
        for (int j = 0; j < count; ++j)
            for (int c = 0; c < 4; ++c) pal[j][c] = (uint8_t)(keys[j] >> (8 * c));
        return count;
    }
    enum { BINS = 1 + 16 * 16 * 16 * 4 };   /* 0: see-through */
    bin *bins = calloc(BINS, sizeof *bins);
    bin **order = malloc(BINS * sizeof *order);
    if (!bins || !order) { free(bins); free(order); return 0; }
    for (int i = 0; i < n; ++i) {
        const uint8_t *p = px + 4 * i;
        const int b = p[3] ? 1 + ((p[0] >> 4) | (p[1] >> 4) << 4 | (p[2] >> 4) << 8 | (p[3] >> 6) << 12) : 0;
        bins[b].n++;
        if (p[3]) for (int c = 0; c < 4; ++c) bins[b].s[c] += p[c];
    }
    for (int b = 0; b < BINS; ++b) order[b] = &bins[b];
    qsort(order, BINS, sizeof *order, by_count);
    count = 0;
    for (int b = 0; b < BINS && count < 256 && order[b]->n; ++b, ++count)
        for (int c = 0; c < 4; ++c) pal[count][c] = order[b] == &bins[0] ? 0 : (uint8_t)(order[b]->s[c] / order[b]->n);
    free(bins);
    free(order);
    for (int i = 0; i < n; ++i) {
        const uint8_t *p = px + 4 * i;
        int best = 0;
        long best_d = -1;
        for (int j = 0; j < count; ++j) {
            if (!p[3] != !pal[j][3]) continue;   /* see-through stays see-through, solid stays solid */
            long d = 0;
            for (int c = 0; c < 4; ++c) { const long e = (long)p[c] - pal[j][c]; d += e * e; }
            if (best_d < 0 || d < best_d) { best_d = d; best = j; }
        }
        idx[i] = (uint8_t)best;
    }
    return count;
}

int acr_emblem_wire_pack(const uint8_t *rgba, int w, int smooth, uint8_t *out, int cap) {
    if (!rgba || !out || (w != 64 && w != 128 && w != 256) || cap < HEAD) return 0;
    static uint8_t half[128 * 128 * 4], idx[128 * 128];
    const uint8_t *px = rgba;
    if (w == 256) { halve(rgba, 256, half); px = half; w = 128; }
    const int n = w * w;
    uint8_t pal[256][4];
    const int colours = palette(px, n, pal, idx);
    if (!colours || HEAD + colours * 4 > cap) return 0;
    int o = 0;
    out[o++] = 'E'; out[o++] = 'W'; out[o++] = 1;
    out[o++] = (uint8_t)(w == 128);
    out[o++] = (uint8_t)(smooth != 0);
    out[o++] = (uint8_t)(colours - 1);
    memcpy(out + o, pal, (size_t)colours * 4);
    o += colours * 4;
    for (int i = 0; i < n;) {
        int run = 1;
        while (i + run < n && run < 128 && idx[i + run] == idx[i]) ++run;
        if (run >= 3) {
            if (o + 2 > cap) return 0;
            out[o++] = (uint8_t)(run - 1);
            out[o++] = idx[i];
            i += run;
            continue;
        }
        /* singles until the next run of 3 */
        int lit = 0;
        while (i + lit < n && lit < 128 &&
               !(i + lit + 2 < n && idx[i + lit] == idx[i + lit + 1] && idx[i + lit] == idx[i + lit + 2]))
            ++lit;
        if (!lit) lit = 1;
        if (o + 1 + lit > cap) return 0;
        out[o++] = (uint8_t)(127 + lit);
        memcpy(out + o, idx + i, (size_t)lit);
        o += lit;
        i += lit;
    }
    return o;
}

int acr_emblem_wire_unpack(const uint8_t *in, int len, uint8_t *rgba, int *smooth) {
    if (!in || !rgba || len < HEAD || in[0] != 'E' || in[1] != 'W' || in[2] != 1 || in[3] > 1 || in[4] > 1) return 0;
    const int side = in[3] ? 128 : 64, colours = in[5] + 1, n = side * side;
    if (HEAD + colours * 4 > len) return 0;
    const uint8_t *pal = in + HEAD;
    int at = HEAD + colours * 4, i = 0;
    while (i < n) {
        if (at >= len) return 0;
        const int c = in[at++];
        if (c < 128) {
            const int run = c + 1;
            if (at >= len || i + run > n || in[at] >= colours) return 0;
            for (int k = 0; k < run; ++k) memcpy(rgba + 4 * (i + k), pal + 4 * in[at], 4);
            ++at;
            i += run;
        } else {
            const int lit = c - 127;
            if (at + lit > len || i + lit > n) return 0;
            for (int k = 0; k < lit; ++k) {
                if (in[at + k] >= colours) return 0;
                memcpy(rgba + 4 * (i + k), pal + 4 * in[at + k], 4);
            }
            at += lit;
            i += lit;
        }
    }
    if (at != len) return 0;
    if (smooth) *smooth = in[4];
    return side;
}

uint32_t acr_emblem_wire_check(const uint8_t *data, int len) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < len; ++i) { h ^= data[i]; h *= 16777619u; }
    return h ? h : 1;
}

/* ---- base64 (ghost pilots' emblem pictures, 2026-12-16) ---- */

static const char k_b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

int acr_emblem_wire_b64_encode(const uint8_t *data, int len, char *out, int cap) {
    if (!data || len < 0 || !out) return 0;
    const int need = ((len + 2) / 3) * 4;
    if (cap < need + 1) return 0;
    int o = 0;
    for (int i = 0; i < len; i += 3) {
        const uint32_t v = (uint32_t)data[i] << 16 | (i + 1 < len ? (uint32_t)data[i + 1] << 8 : 0) | (i + 2 < len ? data[i + 2] : 0);
        out[o++] = k_b64[v >> 18 & 63];
        out[o++] = k_b64[v >> 12 & 63];
        out[o++] = i + 1 < len ? k_b64[v >> 6 & 63] : '=';
        out[o++] = i + 2 < len ? k_b64[v & 63] : '=';
    }
    out[o] = 0;
    return o;
}

static int b64_val(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

int acr_emblem_wire_b64_decode(const char *in, int len, uint8_t *out, int cap) {
    if (!in || !out || len <= 0 || len % 4) return 0;
    int o = 0;
    for (int i = 0; i < len; i += 4) {
        int v[4], pad = 0;
        for (int k = 0; k < 4; ++k) {
            if (in[i + k] == '=' && i + 4 == len && k >= 2) { v[k] = 0; ++pad; continue; }
            if (pad) return 0;   /* data after padding */
            v[k] = b64_val(in[i + k]);
            if (v[k] < 0) return 0;
        }
        const uint32_t x = (uint32_t)v[0] << 18 | (uint32_t)v[1] << 12 | (uint32_t)v[2] << 6 | (uint32_t)v[3];
        const int n = 3 - pad;
        if (o + n > cap) return 0;
        out[o++] = (uint8_t)(x >> 16);
        if (n > 1) out[o++] = (uint8_t)(x >> 8);
        if (n > 2) out[o++] = (uint8_t)x;
    }
    return o;
}
