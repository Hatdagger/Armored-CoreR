#include "acr_gen1_community.h"

#include <stdio.h>
#include <string.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_compile.h"

/* ---- checks ---- */

unsigned acr_gen1_community_check(const acr_gen1_saved_build *b, const acr_gen1_catalog *c) {
    if (!c) return 0;
    unsigned why = 0;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        const int p = b->fitted[s];
        if (p == ACR_GEN1_NO_PART) continue;
        const acr_gen1_category cat = acr_gen1_slot_category((acr_gen1_slot)s);
        if (p >= ACR_GEN1_PART_MAX || !c->part[cat][p].present) why |= ACR_GEN1_COMMUNITY_NO_PART;
    }
    /* Options: each one known, and together no more than the core's slots
     * (SP-MODERN is dropped for the AI, so it isn't counted). */
    const int core = b->fitted[ACR_GEN1_SLOT_CORE];
    unsigned used = 0;
    for (unsigned bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
        if (!(b->options & (1u << bit)) || bit == ACR_GEN1_OPTION_MODERN_BIT) continue;
        if (!c->part[ACR_GEN1_CAT_OPTION][bit].present) { why |= ACR_GEN1_COMMUNITY_OPTIONS; continue; }
        used += c->part[ACR_GEN1_CAT_OPTION][bit].slots;
    }
    if (core < ACR_GEN1_PART_MAX && used > c->part[ACR_GEN1_CAT_CORE][core].slots) why |= ACR_GEN1_COMMUNITY_OPTIONS;
    if (!(why & ACR_GEN1_COMMUNITY_NO_PART)) {
        static acr_gen1_hangar h;   /* big: not on the stack */
        memset(&h, 0, sizeof h);
        memcpy(h.fitted, b->fitted, sizeof h.fitted);
        h.options = (uint16_t)(b->options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
        if (acr_gen1_garage_check(&h, c, NULL)) why |= ACR_GEN1_COMMUNITY_ILLEGAL;
    }
    return why;
}

/* ---- the list ---- */

static int code_char(int ch) { return (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'); }

/* "code=k7qx-m2pd" -> "K7QX-M2PD"; 0 if it isn't one. */
static int read_code(const char *s, const char *end, char out[ACR_GEN1_COMMUNITY_CODE]) {
    while (s < end && (*s == ' ' || *s == '\t')) ++s;
    if (end - s < 5 || strncmp(s, "code=", 5) != 0) return 0;
    s += 5;
    char raw[8];
    int n = 0;
    for (; s < end && n < 8; ++s) {
        int ch = (unsigned char)*s;
        if (ch >= 'a' && ch <= 'z') ch -= 32;
        if (ch == '-' || ch == ' ' || ch == '\r') continue;
        if (!code_char(ch)) return 0;
        raw[n++] = (char)ch;
    }
    if (n != 8) return 0;
    memcpy(out, raw, 4);
    out[4] = '-';
    memcpy(out + 5, raw + 4, 4);
    out[9] = 0;
    return 1;
}

static void left_out(acr_gen1_community *out, const char *code, unsigned why) {
    ++out->dropped;
    if (out->logged >= ACR_GEN1_COMMUNITY_LOG) return;
    snprintf(out->log_code[out->logged], ACR_GEN1_COMMUNITY_CODE, "%s", code);
    out->log_why[out->logged++] = why;
}

int acr_gen1_community_read(acr_gen1_community *out, const char *text, const acr_gen1_catalog *c) {
    memset(out, 0, sizeof *out);
    if (!text) return 0;
    static char chunk[8192];
    const char *p = text;
    while (*p) {
        /* one entry: up to a "%%" line or the end */
        const char *start = p, *stop = p;
        for (;;) {
            const char *eol = strchr(stop, '\n');
            const char *next = eol ? eol + 1 : stop + strlen(stop);
            if (!strncmp(stop, "%%", 2)) { p = next; break; }
            stop = next;
            if (!*stop) { p = stop; break; }
        }
        /* its code line and the build that follows */
        char code[ACR_GEN1_COMMUNITY_CODE] = "";
        const char *build = NULL;
        for (const char *l = start; l < stop;) {
            const char *eol = memchr(l, '\n', (size_t)(stop - l));
            const char *le = eol ? eol : stop;
            if (!code[0]) read_code(l, le, code);
            if (!build && !strncmp(l, "ACRBUILD", 8)) build = l;
            l = eol ? eol + 1 : stop;
        }
        if (!code[0] || !build) continue;
        const size_t len = (size_t)(stop - build);
        if (len >= sizeof chunk) { left_out(out, code, ACR_GEN1_COMMUNITY_UNREADABLE); continue; }
        memcpy(chunk, build, len);
        chunk[len] = 0;
        acr_gen1_saved_build b;
        if (!acr_gen1_build_share_read(chunk, &b)) { left_out(out, code, ACR_GEN1_COMMUNITY_UNREADABLE); continue; }
        int seen = 0;
        for (int i = 0; i < out->count && !seen; ++i) seen = !strcmp(out->e[i].code, code);
        if (seen) continue;
        if (out->count >= ACR_GEN1_COMMUNITY_MAX) { left_out(out, code, ACR_GEN1_COMMUNITY_FULL); continue; }
        const unsigned why = acr_gen1_community_check(&b, c);
        if (why) { left_out(out, code, why); continue; }
        acr_gen1_community_entry *e = &out->e[out->count++];
        memcpy(e->code, code, sizeof e->code);
        e->b = b;
        if (!e->b.ac_name[0]) strcpy(e->b.ac_name, "UNNAMED");
        if (!e->b.pilot_name[0]) strcpy(e->b.pilot_name, "RAVEN");
    }
    /* the rankings' lines (anywhere in the text: the relay puts them first) */
    for (const char *l = text; *l;) {
        const char *eol = strchr(l, '\n');
        const size_t n = eol ? (size_t)(eol - l) : strlen(l);
        char line[96];
        if (n < sizeof line && l[0] == '#') {
            memcpy(line, l, n);
            line[n] = 0;
            char raw[24], code[ACR_GEN1_COMMUNITY_CODE];
            int rank, w, lo, d;
            if (sscanf(line, "#ranked %31s", out->ranked_at) == 1) { /* the time */ }
            else if (sscanf(line, "#rank %23s %d %d %d %d", raw, &rank, &w, &lo, &d) == 5 &&
                     rank > 0 && rank <= 9999 && w >= 0 && w <= 9999 && lo >= 0 && lo <= 9999 && d >= 0 && d <= 9999) {
                char tmp[32];
                snprintf(tmp, sizeof tmp, "code=%s", raw);
                if (read_code(tmp, tmp + strlen(tmp), code))
                    for (int i = 0; i < out->count; ++i) {
                        acr_gen1_community_entry *e = &out->e[i];
                        if (strcmp(e->code, code)) continue;
                        if (!e->rank) ++out->ranked;
                        e->rank = (uint16_t)rank; e->wins = (uint16_t)w; e->losses = (uint16_t)lo; e->draws = (uint16_t)d;
                    }
            }
        }
        l = eol ? eol + 1 : l + n;
    }
    return out->count;
}

void acr_gen1_community_foe(const acr_gen1_community *s, int i, acr_gen1_rogue_foe *out) {
    memset(out, 0, sizeof *out);
    if (i < 0 || i >= s->count) return;
    const acr_gen1_community_entry *e = &s->e[i];
    out->arena = 255;   /* no disc arena (so no disc-opponent rule, Nine-Ball's say, can match it) */
    out->rank = (uint8_t)(i + 1 > 255 ? 255 : i + 1);
    out->entries = (uint8_t)(s->count + 1 > 255 ? 255 : s->count + 1);
    memcpy(out->parts, e->b.fitted, sizeof out->parts);
    out->options = (uint16_t)(e->b.options & ~(1u << ACR_GEN1_OPTION_MODERN_BIT));
    for (int k = 0; k < 4; ++k)
        for (int ch = 0; ch < 3; ++ch) {
            const int v = e->b.paint[ACR_GEN1_PAINT_CORE][k][ch];
            out->colours[k][ch] = (uint8_t)(v > 63 ? 63 : v);
        }
    acr_gen1_ai_preset(&out->ai, ACR_GEN1_AI_BALANCED);
    out->ai.brain = ACR_GEN1_BRAIN_UTILITY;   /* the older hard AI (owner, 2026-12-01), always: Community Arena and any made-up arenas we add fly our own AI */
    snprintf(out->pilot, sizeof out->pilot, "%s", e->b.pilot_name);
    snprintf(out->ac, sizeof out->ac, "%s", e->b.ac_name);
    snprintf(out->about, sizeof out->about,
             "A PLAYER'S AC FROM THE COMMUNITY, FLOWN BY THE HARD AI. SHARE CODE %s: GARAGE > ASSEMBLY > BUILDS > IMPORT TO TRY IT YOURSELF.",
             e->code);
    out->prize_part = 255;
}

/* ---- your record ---- */

int acr_gen1_community_beaten(const acr_gen1_community_record *r, const char *code) {
    for (int i = 0; i < r->beaten; ++i)
        if (!strcmp(r->code[i], code)) return 1;
    return 0;
}

void acr_gen1_community_book(acr_gen1_community_record *r, const char *code, int won) {
    if (r->challenges < 0xFFFFu) ++r->challenges;
    if (!won) { if (r->losses < 0xFFFFu) ++r->losses; return; }
    if (r->wins < 0xFFFFu) ++r->wins;
    if (!code || !code[0] || acr_gen1_community_beaten(r, code)) return;
    if (r->beaten >= ACR_GEN1_COMMUNITY_BEATEN) {   /* full: the oldest goes */
        memmove(r->code[0], r->code[1], sizeof r->code[0] * (ACR_GEN1_COMMUNITY_BEATEN - 1));
        --r->beaten;
    }
    snprintf(r->code[r->beaten++], ACR_GEN1_COMMUNITY_CODE, "%s", code);
}

void acr_gen1_community_prune(acr_gen1_community_record *r, const acr_gen1_community *s) {
    int n = 0;
    for (int i = 0; i < r->beaten; ++i) {
        int in = 0;
        for (int k = 0; k < s->count && !in; ++k) in = !strcmp(s->e[k].code, r->code[i]);
        if (in) { if (n != i) memcpy(r->code[n], r->code[i], ACR_GEN1_COMMUNITY_CODE); ++n; }
    }
    r->beaten = n;
}

size_t acr_gen1_community_write(const acr_gen1_community_record *r, char *buf, size_t size) {
    size_t n = 0;
    int w = snprintf(buf, size, "# Armored-CoreR: your Community Arena record\nchallenges = %u\nwins       = %u\nlosses     = %u\n",
                     r->challenges, r->wins, r->losses);
    if (w < 0) return 0;
    n = (size_t)w;
    for (int i = 0; i < r->beaten && n < size; ++i) {
        w = snprintf(buf + n, size - n, "beaten     = \"%s\"\n", r->code[i]);
        if (w < 0) return n;
        n += (size_t)w;
    }
    return n;
}

int acr_gen1_community_record_read(acr_gen1_community_record *r, const char *text) {
    memset(r, 0, sizeof *r);
    if (!text || !*text) return 0;
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        const char *le = eol ? eol : p + strlen(p);
        char line[128];
        size_t len = (size_t)(le - p);
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        unsigned v;
        char code[32];
        if (sscanf(line, " challenges = %u", &v) == 1) r->challenges = (uint16_t)(v > 0xFFFFu ? 0xFFFFu : v);
        else if (sscanf(line, " wins = %u", &v) == 1) r->wins = (uint16_t)(v > 0xFFFFu ? 0xFFFFu : v);
        else if (sscanf(line, " losses = %u", &v) == 1) r->losses = (uint16_t)(v > 0xFFFFu ? 0xFFFFu : v);
        else if (sscanf(line, " beaten = \"%31[^\"]\"", code) == 1) {
            char norm[ACR_GEN1_COMMUNITY_CODE];
            char tmp[48];
            snprintf(tmp, sizeof tmp, "code=%s", code);
            if (read_code(tmp, tmp + strlen(tmp), norm) && !acr_gen1_community_beaten(r, norm) &&
                r->beaten < ACR_GEN1_COMMUNITY_BEATEN)
                memcpy(r->code[r->beaten++], norm, sizeof norm);
        }
        p = eol ? eol + 1 : le;
    }
    return 1;
}
