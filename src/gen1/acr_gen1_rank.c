/* Community rankings (docs/RANKINGS.md). */
#include "acr_gen1_rank.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int code_cmp(const char *x, const char *y) {
    for (;; ++x, ++y) {
        const int a = toupper((unsigned char)*x), b = toupper((unsigned char)*y);
        if (a != b || !a) return a - b;
    }
}

static void code_copy(char out[ACR_GEN1_RANK_CODE], const char *in) {
    size_t i = 0;
    for (; in[i] && i + 1 < ACR_GEN1_RANK_CODE; ++i) out[i] = (char)toupper((unsigned char)in[i]);
    out[i] = 0;
}

/* Puts a before b, swapping the a / b numbers with them. */
static void order(acr_gen1_rank_result *r) {
    if (code_cmp(r->a, r->b) <= 0) return;
    char t[ACR_GEN1_RANK_CODE];
    memcpy(t, r->a, sizeof t); memcpy(r->a, r->b, sizeof t); memcpy(r->b, t, sizeof t);
    const uint8_t w = r->wins_a; r->wins_a = r->wins_b; r->wins_b = w;
    const uint16_t p = r->ap_a; r->ap_a = r->ap_b; r->ap_b = p;
}

/* "name=" in `line`: the text after it, or NULL. */
static const char *field(const char *line, const char *name) {
    const size_t n = strlen(name);
    for (const char *p = line; (p = strstr(p, name)) != NULL; p += n)
        if ((p == line || p[-1] == ' ') && p[n] == '=') return p + n + 1;
    return NULL;
}

int acr_gen1_rank_parse_line(const char *line, acr_gen1_rank_result *out) {
    if (!line || strncmp(line, "RANK ", 5)) return 0;
    const char *a = field(line, "a"), *b = field(line, "b"), *w = field(line, "wins");
    const char *d = field(line, "draws"), *ap = field(line, "ap");
    if (!a || !b || !w) return 0;
    acr_gen1_rank_result r;
    memset(&r, 0, sizeof r);
    char ca[ACR_GEN1_RANK_CODE], cb[ACR_GEN1_RANK_CODE];
    if (sscanf(a, "%15s", ca) != 1 || sscanf(b, "%15s", cb) != 1) return 0;
    code_copy(r.a, ca);
    code_copy(r.b, cb);
    int wa, wb, dr = 0, pa = 0, pb = 0;
    if (sscanf(w, "%d:%d", &wa, &wb) != 2 || wa < 0 || wb < 0 || wa > 255 || wb > 255) return 0;
    if (d && (sscanf(d, "%d", &dr) != 1 || dr < 0 || dr > 255)) return 0;
    if (ap && (sscanf(ap, "%d:%d", &pa, &pb) != 2 || pa < 0 || pb < 0 || pa > 65535 || pb > 65535)) return 0;
    if (!code_cmp(r.a, r.b)) return 0;
    r.wins_a = (uint8_t)wa; r.wins_b = (uint8_t)wb; r.draws = (uint8_t)dr;
    r.ap_a = (uint16_t)pa; r.ap_b = (uint16_t)pb;
    order(&r);
    *out = r;
    return 1;
}

static int find_index(const acr_gen1_rank_cache *c, const char *x, const char *y) {
    const char *lo = code_cmp(x, y) <= 0 ? x : y, *hi = lo == x ? y : x;
    for (int i = 0; i < c->count; ++i)
        if (!code_cmp(c->r[i].a, lo) && !code_cmp(c->r[i].b, hi)) return i;
    return -1;
}

const acr_gen1_rank_result *acr_gen1_rank_find(const acr_gen1_rank_cache *c, const char *x, const char *y) {
    const int i = find_index(c, x, y);
    return i < 0 ? NULL : &c->r[i];
}

int acr_gen1_rank_add(acr_gen1_rank_cache *c, const acr_gen1_rank_result *in) {
    acr_gen1_rank_result r = *in;
    order(&r);
    const int i = find_index(c, r.a, r.b);
    if (i >= 0) { c->r[i] = r; return 1; }
    if (c->count >= ACR_GEN1_RANK_RESULTS) return 0;
    c->r[c->count++] = r;
    return 1;
}

int acr_gen1_rank_cache_read(acr_gen1_rank_cache *c, const char *text, const acr_gen1_rank_key *key) {
    c->key = *key;
    c->count = 0;
    if (!text) return 0;
    acr_gen1_rank_key got = { -1, -1, -1, 0 };
    int checked = 0, ok = 0;
    for (const char *p = text; *p;) {
        const char *end = strchr(p, '\n');
        const size_t n = end ? (size_t)(end - p) : strlen(p);
        char line[160];
        if (n < sizeof line) {
            memcpy(line, p, n);
            line[n] = 0;
            int v;
            if (line[0] == '#' || !line[0]) { /* a comment */ }
            else if (sscanf(line, "rules = %d", &v) == 1) got.rules = v;
            else if (sscanf(line, "stage = %d", &v) == 1) got.stage = v;
            else if (sscanf(line, "rounds = %d", &v) == 1) got.rounds = v;
            else if (sscanf(line, "pick = %d", &v) == 1) got.pick = v;
            else {
                if (!checked) {
                    checked = 1;
                    ok = got.rules == key->rules && got.stage == key->stage && got.rounds == key->rounds && got.pick == key->pick;
                }
                char a[32], b[32];
                int wa, wb, dr, pa, pb;
                if (ok && sscanf(line, "%31s %31s %d %d %d %d %d", a, b, &wa, &wb, &dr, &pa, &pb) == 7 &&
                    strlen(a) < ACR_GEN1_RANK_CODE && strlen(b) < ACR_GEN1_RANK_CODE && code_cmp(a, b) &&
                    wa >= 0 && wa <= 255 && wb >= 0 && wb <= 255 && dr >= 0 && dr <= 255 &&
                    pa >= 0 && pa <= 65535 && pb >= 0 && pb <= 65535) {
                    acr_gen1_rank_result r;
                    memset(&r, 0, sizeof r);
                    code_copy(r.a, a);
                    code_copy(r.b, b);
                    r.wins_a = (uint8_t)wa; r.wins_b = (uint8_t)wb; r.draws = (uint8_t)dr;
                    r.ap_a = (uint16_t)pa; r.ap_b = (uint16_t)pb;
                    acr_gen1_rank_add(c, &r);
                }
            }
        }
        p = end ? end + 1 : p + n;
    }
    return c->count;
}

size_t acr_gen1_rank_cache_write(const acr_gen1_rank_cache *c, char *buf, size_t size) {
    size_t at = 0;
#define PUT(...) do { const int k_ = snprintf(buf ? buf + (at < size ? at : size) : NULL, \
                                              buf && at < size ? size - at : 0, __VA_ARGS__); \
                      if (k_ > 0) at += (size_t)k_; } while (0)
    PUT("# Armored-CoreR community rankings: fight results (docs/RANKINGS.md).\n");
    PUT("# a b wins_a wins_b draws ap_a ap_b (AP %% left summed over the rounds)\n");
    PUT("rules = %d\nstage = %d\nrounds = %d\n", c->key.rules, c->key.stage, c->key.rounds);
    if (c->key.pick) PUT("pick = %d\n", c->key.pick);
    for (int i = 0; i < c->count; ++i) {
        const acr_gen1_rank_result *r = &c->r[i];
        PUT("%s %s %d %d %d %d %d\n", r->a, r->b, r->wins_a, r->wins_b, r->draws, r->ap_a, r->ap_b);
    }
#undef PUT
    return at;
}

static int in_list(const char (*codes)[ACR_GEN1_RANK_CODE], int n, const char *code) {
    for (int i = 0; i < n; ++i) if (!code_cmp(codes[i], code)) return 1;
    return 0;
}

void acr_gen1_rank_prune(acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n) {
    int keep = 0;
    for (int i = 0; i < c->count; ++i)
        if (in_list(codes, n, c->r[i].a) && in_list(codes, n, c->r[i].b)) c->r[keep++] = c->r[i];
    c->count = keep;
}

void acr_gen1_rank_forget(acr_gen1_rank_cache *c, const char *code) {
    int keep = 0;
    for (int i = 0; i < c->count; ++i)
        if (code_cmp(c->r[i].a, code) && code_cmp(c->r[i].b, code)) c->r[keep++] = c->r[i];
    c->count = keep;
}

int acr_gen1_rank_changed(const char *old_list, const char *code, uint32_t fp) {
    char want[ACR_GEN1_RANK_CODE];
    code_copy(want, code);
    for (const char *p = old_list ? old_list : ""; *p;) {
        const char *end = strchr(p, '\n');
        char a[32];
        unsigned long v;
        if (sscanf(p, "%31s %lx", a, &v) == 2 && !code_cmp(a, want)) return (uint32_t)v != fp;
        if (!end) break;
        p = end + 1;
    }
    return 0;   /* not seen before: nothing to throw away */
}

size_t acr_gen1_rank_fps_write(const char (*codes)[ACR_GEN1_RANK_CODE], const uint32_t *fps, int n, char *buf, size_t size) {
    size_t at = 0;
    if (size) buf[0] = 0;
    for (int i = 0; i < n; ++i) {
        const int w = snprintf(at < size ? buf + at : NULL, at < size ? size - at : 0, "%s %08lx\n", codes[i], (unsigned long)fps[i]);
        if (w > 0) at += (size_t)w;
    }
    return at;
}

int acr_gen1_rank_missing(const acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n,
                          char (*pairs)[2][ACR_GEN1_RANK_CODE], int max) {
    int out = 0;
    for (int i = 0; i < n; ++i)
        for (int j = i + 1; j < n; ++j) {
            if (!code_cmp(codes[i], codes[j]) || find_index(c, codes[i], codes[j]) >= 0) continue;
            if (out >= max) return out;
            const int lo = code_cmp(codes[i], codes[j]) < 0 ? i : j, hi = lo == i ? j : i;
            code_copy(pairs[out][0], codes[lo]);
            code_copy(pairs[out][1], codes[hi]);
            ++out;
        }
    return out;
}

static int row_cmp(const void *x, const void *y) {
    const acr_gen1_rank_row *a = x, *b = y;
    if (a->unrated != b->unrated) return a->unrated - b->unrated;   /* unrated last */
    if (a->points != b->points) return b->points - a->points;
    if (a->round_diff != b->round_diff) return b->round_diff - a->round_diff;
    if (a->ap != b->ap) return b->ap - a->ap;
    return code_cmp(a->code, b->code);
}

void acr_gen1_rank_table(const acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n,
                         acr_gen1_rank_row *rows) {
    for (int i = 0; i < n; ++i) {
        acr_gen1_rank_row *w = &rows[i];
        memset(w, 0, sizeof *w);
        code_copy(w->code, codes[i]);
        for (int j = 0; j < n; ++j) {
            if (j == i || !code_cmp(codes[i], codes[j])) continue;
            const acr_gen1_rank_result *r = acr_gen1_rank_find(c, codes[i], codes[j]);
            if (!r) { w->unrated = 1; continue; }
            const int me_a = !code_cmp(r->a, w->code);
            const int mine = me_a ? r->wins_a : r->wins_b, theirs = me_a ? r->wins_b : r->wins_a;
            ++w->fights;
            if (mine > theirs) ++w->wins, w->points += 2;
            else if (mine < theirs) ++w->losses;
            else ++w->draws, w->points += 1;
            w->round_diff += mine - theirs;
            w->ap += me_a ? r->ap_a : r->ap_b;
        }
    }
    qsort(rows, (size_t)n, sizeof *rows, row_cmp);
    for (int i = 0; i < n; ++i) {
        const acr_gen1_rank_row *p = i ? &rows[i - 1] : NULL;
        rows[i].rank = p && !p->unrated && !rows[i].unrated && p->points == rows[i].points &&
                       p->round_diff == rows[i].round_diff && p->ap == rows[i].ap
                       ? p->rank : i + 1;
    }
}

size_t acr_gen1_rank_ranks_write(const acr_gen1_rank_row *rows, int n, char *buf, size_t size) {
    size_t at = 0;
    for (int i = 0; i < n; ++i) {
        if (rows[i].unrated) continue;
        const int k = snprintf(buf ? buf + (at < size ? at : size) : NULL, buf && at < size ? size - at : 0,
                               "%s %d\n", rows[i].code, rows[i].rank);
        if (k > 0) at += (size_t)k;
    }
    if (buf && size) buf[at < size ? at : size - 1] = 0;
    return at;
}

static int knows(const uint8_t *s, int n, int id) {
    if (n <= 0) return 1;
    for (int i = 0; i < n; ++i) if (s[i] == id) return 1;
    return 0;
}

int acr_gen1_rank_pair_stage(const uint8_t *a, int na, const uint8_t *b, int nb, int deflt,
                             const uint8_t *have) {
    if (knows(a, na, deflt) && knows(b, nb, deflt)) return deflt;
    for (int id = 0; id < 100; ++id)
        if (id != deflt && (!have || have[id]) && knows(a, na, id) && knows(b, nb, id)) return id;
    return deflt;
}
