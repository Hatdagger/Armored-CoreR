#include "acr_gen1_rank_news.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the snapshot ---- */

void acr_gen1_rank_snap_take(acr_gen1_rank_snap *s, const acr_gen1_community *c) {
    memset(s, 0, sizeof *s);
    snprintf(s->at, sizeof s->at, "%s", c->ranked_at);
    for (int i = 0; i < c->count && s->n < ACR_GEN1_COMMUNITY_MAX; ++i) {
        if (!c->e[i].rank) continue;
        memcpy(s->code[s->n], c->e[i].code, sizeof s->code[0]);
        s->rank[s->n++] = c->e[i].rank;
    }
}

size_t acr_gen1_rank_snap_write(const acr_gen1_rank_snap *s, char *buf, size_t size) {
    size_t at = (size_t)snprintf(buf, size, "%s\n", s->at[0] ? s->at : "-");
    for (int i = 0; i < s->n && at < size; ++i)
        at += (size_t)snprintf(buf + at, size - at, "%s %d\n", s->code[i], s->rank[i]);
    return at;
}

/* "k7qx-m2pd" / "K7QXM2PD" -> "K7QX-M2PD"; 0 if it isn't one. */
static int clean_code(const char *in, char out[ACR_GEN1_COMMUNITY_CODE]) {
    char raw[8];
    int n = 0;
    for (; in && *in && n <= 8; ++in) {
        int ch = (unsigned char)*in;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch == '-') continue;
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))) break;
        if (n == 8) return 0;
        raw[n++] = (char)ch;
    }
    if (n != 8) return 0;
    memcpy(out, raw, 4);
    out[4] = '-';
    memcpy(out + 5, raw + 4, 4);
    out[9] = 0;
    return 1;
}

void acr_gen1_rank_snap_read(acr_gen1_rank_snap *s, const char *text) {
    memset(s, 0, sizeof *s);
    if (!text) return;
    int first = 1;
    for (const char *l = text; *l;) {
        const char *eol = strchr(l, '\n');
        const size_t n = eol ? (size_t)(eol - l) : strlen(l);
        char line[64];
        if (n < sizeof line) {
            memcpy(line, l, n);
            line[n] = 0;
            if (n && line[n - 1] == '\r') line[n - 1] = 0;
            if (first) { if (strcmp(line, "-")) snprintf(s->at, sizeof s->at, "%.31s", line); }
            else {
                char raw[24], code[ACR_GEN1_COMMUNITY_CODE];
                int rank;
                if (s->n < ACR_GEN1_COMMUNITY_MAX && sscanf(line, "%23s %d", raw, &rank) == 2 && rank > 0 && rank <= 9999 &&
                    clean_code(raw, code)) {
                    memcpy(s->code[s->n], code, sizeof code);
                    s->rank[s->n++] = (uint16_t)rank;
                }
            }
        }
        first = 0;
        l = eol ? eol + 1 : l + n;
    }
}

int acr_gen1_rank_snap_rank(const acr_gen1_rank_snap *s, const char *code) {
    for (int i = 0; i < s->n; ++i) if (!strcmp(s->code[i], code)) return s->rank[i];
    return 0;
}

/* ---- your entries ---- */

int acr_gen1_rank_mine_has(const acr_gen1_rank_mine *m, const char *code) {
    char c[ACR_GEN1_COMMUNITY_CODE];
    if (!clean_code(code, c)) return 0;
    for (int i = 0; i < m->n; ++i) if (!strcmp(m->code[i], c)) return 1;
    return 0;
}

int acr_gen1_rank_mine_add(acr_gen1_rank_mine *m, const char *code) {
    char c[ACR_GEN1_COMMUNITY_CODE];
    if (!clean_code(code, c) || acr_gen1_rank_mine_has(m, c)) return 0;
    if (m->n == ACR_GEN1_RANK_MINE) {   /* full: the oldest goes */
        memmove(m->code[0], m->code[1], sizeof m->code[0] * (ACR_GEN1_RANK_MINE - 1));
        --m->n;
    }
    memcpy(m->code[m->n++], c, sizeof c);
    return 1;
}

size_t acr_gen1_rank_mine_write(const acr_gen1_rank_mine *m, char *buf, size_t size) {
    size_t at = 0;
    if (size) buf[0] = 0;
    for (int i = 0; i < m->n && at < size; ++i) at += (size_t)snprintf(buf + at, size - at, "%s\n", m->code[i]);
    return at;
}

void acr_gen1_rank_mine_read(acr_gen1_rank_mine *m, const char *text) {
    memset(m, 0, sizeof *m);
    for (const char *l = text; l && *l;) {
        const char *eol = strchr(l, '\n');
        const size_t n = eol ? (size_t)(eol - l) : strlen(l);
        char line[32];
        if (n < sizeof line) {
            memcpy(line, l, n);
            line[n] = 0;
            acr_gen1_rank_mine_add(m, line);
        }
        l = eol ? eol + 1 : l + n;
    }
}

/* ---- the notice ---- */

static void put(acr_gen1_rank_news *o, const char *fmt, ...) {
    const size_t at = strlen(o->body);
    if (at + 1 >= sizeof o->body) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(o->body + at, sizeof o->body - at, fmt, ap);
    va_end(ap);
}

static const char *ac_of(const acr_gen1_community_entry *e) { return e->b.ac_name[0] ? e->b.ac_name : "UNNAMED"; }
static const char *pilot_of(const acr_gen1_community_entry *e) { return e->b.pilot_name[0] ? e->b.pilot_name : "RAVEN"; }

/* The entry at a rank now (the first, if a tie shares it), or NULL. */
static const acr_gen1_community_entry *at_rank(const acr_gen1_community *c, int rank) {
    for (int i = 0; i < c->count; ++i) if (c->e[i].rank == rank) return &c->e[i];
    return NULL;
}

typedef struct mover { int i, from, to; } mover;
static int by_size(const void *x, const void *y) {
    const mover *a = (const mover *)x, *b = (const mover *)y;
    const int da = abs(a->from - a->to), db = abs(b->from - b->to);
    if (da != db) return db - da;   /* the biggest moves first */
    return a->to - b->to;           /* then the higher place */
}

int acr_gen1_rank_news_make(const acr_gen1_rank_snap *old, const acr_gen1_community *now,
                            const acr_gen1_rank_mine *mine, acr_gen1_rank_news *out) {
    memset(out, 0, sizeof *out);
    if (!now->ranked || !now->ranked_at[0]) return 0;
    const int first = !old->at[0];
    /* anything new? (the ranker re-sending the same ranks writes nothing) */
    int changed = first;
    for (int i = 0; i < now->count && !changed; ++i)
        if (now->e[i].rank && acr_gen1_rank_snap_rank(old, now->e[i].code) != now->e[i].rank) changed = 1;
    if (!changed) return 0;

    /* your entries */
    int lost = 0, climbed = 0, best_lost = 0, best_up = 0;
    for (int i = 0; i < now->count; ++i) {
        const acr_gen1_community_entry *e = &now->e[i];
        if (!e->rank || !acr_gen1_rank_mine_has(mine, e->code)) continue;
        const int was = acr_gen1_rank_snap_rank(old, e->code), is = e->rank;
        if (first || !was) {
            put(out, "YOUR %s %s #%d (%d-%d-%d).\n", ac_of(e), first ? "STANDS AT" : "HAS ITS FIRST RANK:",
                is, e->wins, e->losses, e->draws);
            if (!first) out->about_you = 1;
        } else if (is > was) {
            const acr_gen1_community_entry *t = at_rank(now, was);
            if (t && t != e && !acr_gen1_rank_mine_has(mine, t->code))
                put(out, "%s IN %s TOOK YOUR #%d SPOT. YOUR %s IS NOW #%d (%d-%d-%d).\n", pilot_of(t), ac_of(t), was,
                    ac_of(e), is, e->wins, e->losses, e->draws);
            else put(out, "YOUR %s SLIPPED FROM #%d TO #%d (%d-%d-%d).\n", ac_of(e), was, is, e->wins, e->losses, e->draws);
            if (!lost || was < best_lost) best_lost = was;
            ++lost;
            out->about_you = 1;
        } else if (is < was) {
            put(out, "YOUR %s CLIMBED FROM #%d TO #%d (%d-%d-%d).\n", ac_of(e), was, is, e->wins, e->losses, e->draws);
            if (!climbed || is < best_up) best_up = is;
            ++climbed;
            out->about_you = 1;
        } else put(out, "YOUR %s HOLDS #%d (%d-%d-%d).\n", ac_of(e), is, e->wins, e->losses, e->draws);
    }
    if (out->body[0]) put(out, "\n");

    if (first) snprintf(out->subject, sizeof out->subject, "RANKINGS ARE LIVE");
    else if (lost) snprintf(out->subject, sizeof out->subject, "RANKINGS: YOU LOST #%d", best_lost);
    else if (climbed) snprintf(out->subject, sizeof out->subject, "RANKINGS: YOU'RE UP TO #%d", best_up);
    else snprintf(out->subject, sizeof out->subject, "RANKINGS UPDATE");

    if (first)
        put(out, "THE ACR RANKER FIGHTS EVERY COMMUNITY AC AGAINST EVERY OTHER, AI AGAINST AI. "
                 "EACH TIME NEW ACS ARRIVE, THE TABLE SHIFTS AND A NOTICE COMES HERE.\n\n");

    /* the top 3 */
    put(out, "TOP 3\n");
    for (int r = 1; r <= 3; ++r) {
        const acr_gen1_community_entry *e = at_rank(now, r);
        if (!e) continue;
        const int was = acr_gen1_rank_snap_rank(old, e->code);
        put(out, " #%d %s (%s)%s\n", r, ac_of(e), pilot_of(e), first || was == r ? "" : !was ? "  NEW" : was > r ? "  UP" : "  DOWN");
    }

    /* on the move: the biggest moves and the new arrivals, a few of each */
    if (!first) {
        static mover mv[ACR_GEN1_COMMUNITY_MAX];
        int nm = 0, nn = 0;
        int fresh[4];
        for (int i = 0; i < now->count; ++i) {
            const acr_gen1_community_entry *e = &now->e[i];
            if (!e->rank) continue;
            const int was = acr_gen1_rank_snap_rank(old, e->code);
            if (!was) { if (nn < 4) fresh[nn++] = i; continue; }
            if (was != e->rank) { mv[nm].i = i; mv[nm].from = was; mv[nm].to = e->rank; ++nm; }
        }
        qsort(mv, (size_t)nm, sizeof mv[0], by_size);
        if (nm || nn) put(out, "\nON THE MOVE\n");
        for (int k = 0; k < nn; ++k) {
            const acr_gen1_community_entry *e = &now->e[fresh[k]];
            put(out, " NEW: %s PLACED #%d\n", ac_of(e), e->rank);
        }
        for (int k = 0; k < nm && k < 5; ++k) {
            const acr_gen1_community_entry *e = &now->e[mv[k].i];
            const int d = mv[k].from - mv[k].to;
            put(out, " %s %s %d TO #%d\n", ac_of(e), d > 0 ? "UP" : "DOWN", d > 0 ? d : -d, mv[k].to);
        }
    }

    /* the ranker's latest fights */
    if (now->nbout) {
        put(out, "\nLATEST BOUTS\n");
        for (int k = 0; k < now->nbout && k < 6; ++k) {
            const acr_gen1_community_bout *b = &now->bout[k];
            const int ia = acr_gen1_community_find(now, b->a), ib = acr_gen1_community_find(now, b->b);
            if (ia < 0 || ib < 0) continue;
            const acr_gen1_community_entry *a = &now->e[ia], *bb = &now->e[ib];
            if (b->wins_a == b->wins_b) put(out, " %s AND %s DREW %d-%d\n", ac_of(a), ac_of(bb), b->wins_a, b->wins_b);
            else if (b->wins_a > b->wins_b) put(out, " %s BEAT %s %d-%d\n", ac_of(a), ac_of(bb), b->wins_a, b->wins_b);
            else put(out, " %s BEAT %s %d-%d\n", ac_of(bb), ac_of(a), b->wins_b, b->wins_a);
        }
    }
    put(out, "\nSEE THE TABLE IN ARENA > COMMUNITY.");
    /* the HUD font is capitals */
    for (char *c = out->body; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    return 1;
}
