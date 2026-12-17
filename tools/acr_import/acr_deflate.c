/* [Gen2] zlib compressor for acr-import's Armored Core 2 output (acr_deflate.h). */
#include "acr_deflate.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>


/* ---- bit writer ---- */

typedef struct bw { uint8_t *p; size_t n, cap; uint64_t buf; int count; int error; } bw;

static void bw_byte(bw *w, uint8_t v) {
    if (w->n == w->cap) {
        size_t cap = w->cap ? w->cap * 2 : 4096;
        uint8_t *q = realloc(w->p, cap);
        if (!q) { w->error = 1; return; }
        w->p = q; w->cap = cap;
    }
    w->p[w->n++] = v;
}

/* n bits of v, least significant first (deflate's order) */
static void bw_bits(bw *w, uint32_t v, int n) {
    w->buf |= (uint64_t)v << w->count;
    w->count += n;
    while (w->count >= 8) { bw_byte(w, (uint8_t)w->buf); w->buf >>= 8; w->count -= 8; }
}

static void bw_flush(bw *w) { if (w->count) bw_byte(w, (uint8_t)w->buf); w->buf = 0; w->count = 0; }

/* ---- Huffman code lengths, at most `limit` bits ---- */

/* Lengths for freq[0..n): a Huffman tree built the two-queue way (leaves
 * sorted by count, inner nodes made in rising order); when it is deeper than
 * limit the counts are halved (rounding up, so no used symbol drops out) and
 * it is built again. At least two symbols get a code, so the reader's
 * "complete code" check holds. */
static void huff_lengths(const uint32_t *freq_in, int n, int limit, uint8_t *len) {
    uint32_t freq[320];
    int used = 0;
    for (int i = 0; i < n; ++i) { freq[i] = freq_in[i]; if (freq[i]) ++used; }
    for (int i = 0; used < 2 && i < n; ++i) if (!freq[i]) { freq[i] = 1; ++used; }
    for (;;) {
        int leaf[320], nl = 0;
        for (int i = 0; i < n; ++i) if (freq[i]) leaf[nl++] = i;
        for (int i = 1; i < nl; ++i) {        /* insertion sort by count */
            const int x = leaf[i];
            int j = i;
            while (j > 0 && freq[leaf[j - 1]] > freq[x]) { leaf[j] = leaf[j - 1]; --j; }
            leaf[j] = x;
        }
        uint64_t w[640];
        int parent[640];
        for (int i = 0; i < nl; ++i) { w[i] = freq[leaf[i]]; parent[i] = -1; }
        int nodes = nl, qa = 0, qb = nl;      /* qa: next leaf, qb: next inner node */
        for (int k = 0; k < nl - 1; ++k) {
            int pick[2];
            for (int m = 0; m < 2; ++m) {
                if (qa < nl && (qb >= nodes || w[qa] <= w[qb])) pick[m] = qa++;
                else pick[m] = qb++;
            }
            w[nodes] = w[pick[0]] + w[pick[1]];
            parent[nodes] = -1;
            parent[pick[0]] = parent[pick[1]] = nodes;
            ++nodes;
        }
        int depth[640], deepest = 0;
        for (int i = nodes - 1; i >= 0; --i) depth[i] = parent[i] < 0 ? 0 : depth[parent[i]] + 1;
        memset(len, 0, (size_t)n);
        for (int i = 0; i < nl; ++i) { len[leaf[i]] = (uint8_t)depth[i]; if (depth[i] > deepest) deepest = depth[i]; }
        if (deepest <= limit) return;
        for (int i = 0; i < n; ++i) if (freq[i]) freq[i] = (freq[i] + 1) / 2;
    }
}

/* Canonical codes, bit-reversed for writing least significant bit first. */
static void huff_codes(const uint8_t *len, int n, uint16_t *code) {
    int count[16] = { 0 }, next[16];
    for (int i = 0; i < n; ++i) count[len[i]]++;
    count[0] = 0;
    int c = 0;
    for (int b = 1; b < 16; ++b) { c = (c + count[b - 1]) << 1; next[b] = c; }
    for (int i = 0; i < n; ++i) {
        if (!len[i]) { code[i] = 0; continue; }
        unsigned v = (unsigned)next[len[i]]++, r = 0;
        for (int k = 0; k < len[i]; ++k) { r = (r << 1) | (v & 1); v >>= 1; }
        code[i] = (uint16_t)r;
    }
}

/* ---- LZ77 ---- */

static const uint16_t k_lbase[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
static const uint8_t  k_lext[29]  = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
static const uint16_t k_dbase[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
static const uint8_t  k_dext[30]  = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

/* LAZY_MAX: longer matches are taken as they are, and the positions inside
 * them aren't hashed (zlib's max_lazy / max_insert_length) */
enum { WIN = 32768, HBITS = 15, MAXCHAIN = 32, NICE = 128, LAZY_MAX = 32, BLOCK = 65536 };

static uint8_t g_len_sym[259], g_dist_lo[257], g_dist_hi[256];   /* built by sym_tables */
static void sym_tables(void) {
    if (g_len_sym[4]) return;
    for (int l = 3; l <= 258; ++l) { int s = 28; while (k_lbase[s] > l) --s; g_len_sym[l] = (uint8_t)s; }
    for (int d = 1; d <= 256; ++d) { int s = 29; while (k_dbase[s] > d) --s; g_dist_lo[d] = (uint8_t)s; }
    for (int h = 0; h < 256; ++h) {      /* d > 256: by (d - 1) >> 7 */
        const int d = (h << 7) + 1;
        int s = 29; while (k_dbase[s] > d) --s; g_dist_hi[h] = (uint8_t)s;
    }
}
static int len_sym(int len) { return g_len_sym[len]; }
static int dist_sym(int d) { return d <= 256 ? g_dist_lo[d] : g_dist_hi[(d - 1) >> 7]; }

typedef struct sym { uint16_t len; uint16_t dist; uint8_t lit; } sym;   /* len 0: a literal */

static void write_block(bw *w, const sym *s, int ns, int last) {
    uint32_t lf[286] = { 0 }, df[30] = { 0 };
    for (int i = 0; i < ns; ++i) {
        if (!s[i].len) lf[s[i].lit]++;
        else { lf[257 + len_sym(s[i].len)]++; df[dist_sym(s[i].dist)]++; }
    }
    lf[256] = 1;
    uint8_t ll[286], dl[30];
    huff_lengths(lf, 286, 15, ll);
    huff_lengths(df, 30, 15, dl);
    int nlen = 286, ndist = 30;
    while (nlen > 257 && !ll[nlen - 1]) --nlen;
    while (ndist > 1 && !dl[ndist - 1]) --ndist;
    /* the code lengths, run-length coded (16 repeat, 17/18 zeros) */
    uint8_t all[316], rle[316], extra[316];
    memcpy(all, ll, (size_t)nlen);
    memcpy(all + nlen, dl, (size_t)ndist);
    const int total = nlen + ndist;
    int nr = 0;
    for (int i = 0; i < total; ) {
        int run = 1;
        while (i + run < total && all[i + run] == all[i]) ++run;
        if (!all[i] && run >= 3) {
            const int r = run > 138 ? 138 : run;
            if (r >= 11) { rle[nr] = 18; extra[nr++] = (uint8_t)(r - 11); }
            else { rle[nr] = 17; extra[nr++] = (uint8_t)(r - 3); }
            i += r;
        } else if (all[i] && run >= 4) {
            rle[nr] = all[i]; extra[nr++] = 0;
            int left = run - 1;
            const int r = left > 6 ? 6 : left;
            rle[nr] = 16; extra[nr++] = (uint8_t)(r - 3);
            i += 1 + r;
        } else {
            rle[nr] = all[i]; extra[nr++] = 0;
            ++i;
        }
    }
    uint32_t cf[19] = { 0 };
    for (int i = 0; i < nr; ++i) cf[rle[i]]++;
    uint8_t cl[19];
    huff_lengths(cf, 19, 7, cl);
    static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    int ncode = 19;
    while (ncode > 4 && !cl[order[ncode - 1]]) --ncode;
    uint16_t lc[286], dc[30], cc[19];
    huff_codes(ll, 286, lc);
    huff_codes(dl, 30, dc);
    huff_codes(cl, 19, cc);
    bw_bits(w, last ? 1u : 0u, 1);
    bw_bits(w, 2, 2);
    bw_bits(w, (uint32_t)(nlen - 257), 5);
    bw_bits(w, (uint32_t)(ndist - 1), 5);
    bw_bits(w, (uint32_t)(ncode - 4), 4);
    for (int i = 0; i < ncode; ++i) bw_bits(w, cl[order[i]], 3);
    for (int i = 0; i < nr; ++i) {
        bw_bits(w, cc[rle[i]], cl[rle[i]]);
        if (rle[i] == 16) bw_bits(w, extra[i], 2);
        else if (rle[i] == 17) bw_bits(w, extra[i], 3);
        else if (rle[i] == 18) bw_bits(w, extra[i], 7);
    }
    for (int i = 0; i < ns; ++i) {
        if (!s[i].len) { bw_bits(w, lc[s[i].lit], ll[s[i].lit]); continue; }
        const int ls = len_sym(s[i].len), ds = dist_sym(s[i].dist);
        bw_bits(w, lc[257 + ls], ll[257 + ls]);
        if (k_lext[ls]) bw_bits(w, (uint32_t)(s[i].len - k_lbase[ls]), k_lext[ls]);
        bw_bits(w, dc[ds], dl[ds]);
        if (k_dext[ds]) bw_bits(w, (uint32_t)(s[i].dist - k_dbase[ds]), k_dext[ds]);
    }
    bw_bits(w, lc[256], ll[256]);
}

static uint32_t hash3(const uint8_t *p) {
    return ((uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]) * 2654435761u >> (32 - HBITS);
}

/* longest match at `at` (0 if under 3) */
static int find_match(const uint8_t *in, size_t n, size_t at, const int32_t *head, const int32_t *prev, int *dist) {
    if (at + 3 > n) return 0;
    const size_t max = n - at < 258 ? n - at : 258;
    int best = 0, chain = MAXCHAIN;
    for (int32_t c = head[hash3(in + at)]; c >= 0 && chain-- > 0; c = prev[c & (WIN - 1)]) {
        const size_t d = at - (size_t)c;
        if (d == 0 || d > WIN - 1) break;
        if (in[c + best] != in[at + best]) continue;
        size_t l = 0;
        while (l < max && in[c + l] == in[at + l]) ++l;
        if ((int)l > best) { best = (int)l; *dist = (int)d; if (l >= NICE || l == max) break; }
    }
    return best >= 3 ? best : 0;
}

uint8_t *acr_zlib_compress(const uint8_t *in, size_t n, size_t *out_n) {
    *out_n = 0;
    sym_tables();
    int32_t *head = malloc(sizeof(int32_t) << HBITS), *prev = malloc(sizeof(int32_t) * WIN);
    sym *s = calloc(BLOCK, sizeof *s);
    bw w = { 0 };
    if (!head || !prev || !s) { free(head); free(prev); free(s); return NULL; }
    for (int i = 0; i < 1 << HBITS; ++i) head[i] = -1;
    bw_byte(&w, 0x78); bw_byte(&w, 0x9C);
    int ns = 0;
    size_t at = 0;
    /* adds position p to the hash chains */
#define INSERT(p) do { if ((p) + 3 <= n) { const uint32_t h_ = hash3(in + (p)); prev[(p) & (WIN - 1)] = head[h_]; head[h_] = (int32_t)(p); } } while (0)
    while (at < n) {
        int d = 0, l = find_match(in, n, at, head, prev, &d);
        if (l && l <= LAZY_MAX && at + 1 < n) {   /* one step of lazy matching */
            INSERT(at);
            int d2 = 0;
            const int l2 = find_match(in, n, at + 1, head, prev, &d2);
            if (l2 > l) {                        /* a literal, then the longer match */
                s[ns].len = 0; s[ns].lit = in[at]; ++ns;
                ++at;
                INSERT(at);
                l = l2; d = d2;
            }
            s[ns].len = (uint16_t)l; s[ns].dist = (uint16_t)d; ++ns;
            if (l <= LAZY_MAX) for (size_t k = at + 1; k < at + (size_t)l; ++k) INSERT(k);
            at += (size_t)l;
        } else if (l) {
            s[ns].len = (uint16_t)l; s[ns].dist = (uint16_t)d; ++ns;
            INSERT(at);
            if (l <= LAZY_MAX) for (size_t k = at + 1; k < at + (size_t)l; ++k) INSERT(k);
            at += (size_t)l;
        } else {
            s[ns].len = 0; s[ns].lit = in[at]; ++ns;
            INSERT(at);
            ++at;
        }
        if (ns >= BLOCK - 2) { write_block(&w, s, ns, 0); ns = 0; }
    }
#undef INSERT
    write_block(&w, s, ns, 1);
    bw_flush(&w);
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ) {           /* adler-32, in runs that can't overflow */
        const size_t end = n - i > 5552 ? i + 5552 : n;
        for (; i < end; ++i) { a += in[i]; b += a; }
        a %= 65521u; b %= 65521u;
    }
    const uint32_t ad = b << 16 | a;
    for (int k = 3; k >= 0; --k) bw_byte(&w, (uint8_t)(ad >> (8 * k)));
    free(head); free(prev); free(s);
    if (w.error) { free(w.p); return NULL; }
    *out_n = w.n;
    return w.p;
}

/* ---- PNG ---- */

static void put32be(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v;
}

static uint32_t crc32_of(const uint8_t *d, size_t n) {
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
            table[i] = c;
        }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) c = table[(c ^ d[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}

static uint8_t *chunk(uint8_t *o, const char *type, const uint8_t *data, uint32_t n) {
    put32be(o, n);
    memcpy(o + 4, type, 4);
    if (n) memcpy(o + 8, data, n);
    put32be(o + 8 + n, crc32_of(o + 4, 4 + (size_t)n));
    return o + 12 + n;
}

uint8_t *acr_png8_encode(unsigned w, unsigned h, const uint8_t *pixels, const uint8_t *palette,
                         const uint8_t *alpha, size_t *out_n) {
    *out_n = 0;
    if (!w || !h || w > 4096 || h > 4096 || !pixels || !palette) return NULL;
    const size_t raw_n = (size_t)(w + 1) * h;   /* filter byte 0 per row */
    uint8_t *raw = malloc(raw_n);
    if (!raw) return NULL;
    for (unsigned y = 0; y < h; ++y) {
        raw[(size_t)y * (w + 1)] = 0;
        memcpy(raw + (size_t)y * (w + 1) + 1, pixels + (size_t)y * w, w);
    }
    size_t zn = 0;
    uint8_t *z = acr_zlib_compress(raw, raw_n, &zn);
    free(raw);
    if (!z) return NULL;
    const size_t total = 8 + (12 + 13) + (12 + 768) + (alpha ? 12 + 256 : 0) + (12 + zn) + 12;
    uint8_t *png = malloc(total);
    if (!png) { free(z); return NULL; }
    static const uint8_t sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    memcpy(png, sig, 8);
    uint8_t ihdr[13];
    put32be(ihdr, w); put32be(ihdr + 4, h);
    ihdr[8] = 8; ihdr[9] = 3; ihdr[10] = ihdr[11] = ihdr[12] = 0;
    uint8_t *o = chunk(png + 8, "IHDR", ihdr, 13);
    o = chunk(o, "PLTE", palette, 768);
    if (alpha) o = chunk(o, "tRNS", alpha, 256);
    o = chunk(o, "IDAT", z, (uint32_t)zn);
    o = chunk(o, "IEND", NULL, 0);
    free(z);
    *out_n = (size_t)(o - png);
    return png;
}

int acr_write_png8_packed(const char *path, unsigned w, unsigned h, const uint8_t *pixels,
                          const uint8_t *palette, const uint8_t *alpha) {
    size_t n = 0;
    uint8_t *png = acr_png8_encode(w, h, pixels, palette, alpha, &n);
    if (!png) return 0;
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(png, 1, n, f) == n;
    if (f && fclose(f) != 0) ok = 0;
    free(png);
    return ok;
}
