#include "acr_gen1_community.h"

#include <stdio.h>
#include <stdlib.h>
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
        /* its code line and the build that follows (an AI pilot entry has
         * its ACRARENA part before the build) */
        char code[ACR_GEN1_COMMUNITY_CODE] = "";
        const char *build = NULL, *arena_part = NULL;
        for (const char *l = start; l < stop;) {
            const char *eol = memchr(l, '\n', (size_t)(stop - l));
            const char *le = eol ? eol : stop;
            if (!code[0]) read_code(l, le, code);
            if (!build && !arena_part && !strncmp(l, "ACRARENA", 8)) arena_part = l;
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
        memset(&e->pilot, 0, sizeof e->pilot);
        e->fights = 0;
        e->ai_entry = 0;
        e->nstage = 0;
        memset(e->stage, 0, sizeof e->stage);
        memset(&e->profile, 0, sizeof e->profile);
        e->emblem_pic = 0;
        {   /* the entry's fingerprint: its whole text */
            uint32_t h = 2166136261u;
            for (const char *q = arena_part ? arena_part : build; q < stop; ++q)
                if (*q != '\r') h = (h ^ (uint8_t)*q) * 16777619u;
            e->fp = h;
        }
        if (arena_part) {
            /* the player's trained pilot; one this game can't read (a newer
             * format) flies as the balanced pilot, like an older entry */
            const size_t alen = (size_t)(stop - arena_part);
            if (alen < sizeof chunk) {
                memcpy(chunk, arena_part, alen);
                chunk[alen] = 0;
                static acr_gen1_arena_entry ae;
                if (acr_gen1_arena_entry_read(chunk, &ae)) {
                    e->pilot = ae.pilot;
                    e->fights = ae.fights;
                    e->nstage = ae.nstage;
                    memcpy(e->stage, ae.stage, sizeof e->stage);
                    e->emblem_pic = ae.emblem_pic;
                    /* its written profile: only picks this game's own list
                     * would make for that pilot (else the plain line) */
                    if (ae.phrase_format == ACR_GEN1_PROFILE_FORMAT && acr_gen1_profile_check(&ae.pilot, ae.phrase, ae.phrases)) {
                        e->profile.n = ae.phrases;
                        memcpy(e->profile.phrase, ae.phrase, sizeof e->profile.phrase);
                    }
                }
            }
            e->ai_entry = 1;
        }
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
            char raw[24], raw2[24], code[ACR_GEN1_COMMUNITY_CODE];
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
            } else if (out->nbout < ACR_GEN1_COMMUNITY_BOUTS &&
                       sscanf(line, "#bout %23s %23s %d %d %d", raw, raw2, &w, &lo, &d) == 5 &&
                       w >= 0 && w <= 9 && lo >= 0 && lo <= 9 && d >= 0 && d <= 9) {
                char tmp[32], cb[ACR_GEN1_COMMUNITY_CODE];
                snprintf(tmp, sizeof tmp, "code=%s", raw);
                const int ok_a = read_code(tmp, tmp + strlen(tmp), code);
                snprintf(tmp, sizeof tmp, "code=%s", raw2);
                const int ok_b = read_code(tmp, tmp + strlen(tmp), cb);
                /* both still in the list (a build taken down leaves its fights out) */
                if (ok_a && ok_b && strcmp(code, cb) && acr_gen1_community_find(out, code) >= 0 &&
                    acr_gen1_community_find(out, cb) >= 0) {
                    acr_gen1_community_bout *bt = &out->bout[out->nbout++];
                    memcpy(bt->a, code, sizeof bt->a);
                    memcpy(bt->b, cb, sizeof bt->b);
                    bt->wins_a = (uint8_t)w; bt->wins_b = (uint8_t)lo; bt->draws = (uint8_t)d;
                }
            }
        }
        l = eol ? eol + 1 : l + n;
    }
    return out->count;
}

int acr_gen1_community_find(const acr_gen1_community *s, const char *code) {
    if (!code || !code[0]) return -1;
    for (int i = 0; i < s->count; ++i) if (!strcmp(s->e[i].code, code)) return i;
    return -1;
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
    out->ai.pilot = e->pilot;                 /* an AI pilot entry: the player's own trained pilot (2026-12-03) */
    snprintf(out->pilot, sizeof out->pilot, "%s", e->b.pilot_name);
    snprintf(out->ac, sizeof out->ac, "%s", e->b.ac_name);
    /* No share codes in the arena (owner, 2026-12-03): an AI pilot entry
     * shows its written profile, an older shared build a plain line. */
    if (e->ai_entry && e->profile.n)
        acr_gen1_profile_text(e->profile.phrase, e->profile.n, out->about, sizeof out->about);
    else if (e->ai_entry && e->fights)
        snprintf(out->about, sizeof out->about,
                 "A PLAYER'S OWN AI PILOT, TRAINED ON %u OF THEIR FIGHTS, FLYING THE AC THEY PICKED.", (unsigned)e->fights);
    else if (e->ai_entry)
        snprintf(out->about, sizeof out->about, "A PLAYER'S OWN AI PILOT, FLYING THE AC THEY PICKED.");
    else
        snprintf(out->about, sizeof out->about, "A PLAYER'S AC FROM THE COMMUNITY, FLOWN BY THE HARD AI.");
    out->prize_part = 255;
}

/* ---- the Community Arena entry ---- */

size_t acr_gen1_arena_entry_write(const acr_gen1_arena_entry *e, const char *player, char *buf, size_t size) {
    static char tmp[8192];
    size_t n = 0;
    if (size) buf[0] = 0;
    int w = snprintf(buf, size,
                     "ACRARENA %d\nplayer     = \"%s\"\npilot_format = %d\nphrase_format = %d\nrules = %d\nfights = %u\nphrases = [",
                     ACR_GEN1_ARENA_ENTRY_FORMAT, player ? player : "", ACR_GEN1_PILOT_FORMAT, e->phrase_format, e->rules,
                     (unsigned)e->fights);
    if (w < 0) return 0;
    n = (size_t)w;
    for (int i = 0; i < e->phrases && i < ACR_GEN1_ARENA_PHRASES; ++i) {
        w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, i ? ", %u" : "%u", (unsigned)e->phrase[i]);
        if (w > 0) n += (size_t)w;
    }
    w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, "]\n");
    if (w > 0) n += (size_t)w;
    if (e->nstage) {   /* the stages it has data for (2026-12-05) */
        w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, "stages = [");
        if (w > 0) n += (size_t)w;
        for (int i = 0; i < e->nstage && i < ACR_GEN1_ARENA_STAGES; ++i) {
            w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, i ? ", %u" : "%u", (unsigned)e->stage[i]);
            if (w > 0) n += (size_t)w;
        }
        w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, "]\n");
        if (w > 0) n += (size_t)w;
    }
    if (e->emblem_b64 && e->emblem_b64[0]) {   /* the player's own emblem picture (ghost pilots, 2026-12-16) */
        w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, "emblem_picture = \"%s\"\n", e->emblem_b64);
        if (w > 0) n += (size_t)w;
    }
    w = snprintf(n < size ? buf + n : NULL, n < size ? size - n : 0, "[pilot]\n");
    if (w > 0) n += (size_t)w;
    acr_gen1_pilot pl = e->pilot;
    acr_gen1_pilot_clamp(&pl);
    const size_t pn = acr_gen1_pilot_write(&pl, tmp, sizeof tmp);
    if (pn < sizeof tmp) {
        if (n + pn < size) memcpy(buf + n, tmp, pn + 1);
        n += pn;
    }
    /* the build, as a share file without its player line */
    const size_t bn = acr_gen1_build_share_write(&e->b, NULL, tmp, sizeof tmp);
    if (bn < sizeof tmp)
        for (const char *l = tmp; *l;) {
            const char *eol = strchr(l, '\n');
            const size_t len = eol ? (size_t)(eol - l) + 1 : strlen(l);
            if (strncmp(l, "player", 6)) {
                if (n + len < size) { memcpy(buf + n, l, len); buf[n + len] = 0; }
                n += len;
            }
            l += len;
        }
    if (size && n >= size) buf[size - 1] = 0;
    return n;
}

int acr_gen1_arena_entry_read(const char *text, acr_gen1_arena_entry *out) {
    memset(out, 0, sizeof *out);
    if (!text || strncmp(text, "ACRARENA", 8) || atoi(text + 8) != ACR_GEN1_ARENA_ENTRY_FORMAT) return 0;
    int pilot_format = -1;
    const char *pilot = NULL, *build = NULL;
    for (const char *l = text; *l;) {
        const char *eol = strchr(l, '\n');
        const size_t len = eol ? (size_t)(eol - l) : strlen(l);
        char line[128];
        const size_t m = len < sizeof line ? len : sizeof line - 1;
        memcpy(line, l, m);
        line[m] = 0;
        int v;
        if (!pilot && !build) {
            if (sscanf(line, " pilot_format = %d", &v) == 1) pilot_format = v;
            else if (sscanf(line, " phrase_format = %d", &v) == 1) out->phrase_format = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
            else if (sscanf(line, " rules = %d", &v) == 1) out->rules = v;
            else if (sscanf(line, " fights = %d", &v) == 1) out->fights = (uint16_t)(v < 0 ? 0 : v > 65535 ? 65535 : v);
            else if (!strncmp(line, "emblem_pic ", 11) || !strncmp(line, "emblem_pic=", 11)) {   /* (not emblem_picture) */
                unsigned x = 0;
                if (sscanf(line, " emblem_pic = \"%8x\"", &x) == 1) out->emblem_pic = x;
            }
            else if (!strncmp(line, "stages", 6)) {   /* ids past the limit, or repeated, are skipped */
                const char *c = strchr(line, '[');
                while (c && *c && *c != ']' && out->nstage < ACR_GEN1_ARENA_STAGES) {
                    ++c;
                    char *end;
                    const long n = strtol(c, &end, 10);
                    if (end == c) break;
                    if (n >= 0 && n <= ACR_GEN1_ARENA_STAGE_MAX && !(out->nstage && memchr(out->stage, (int)n, out->nstage)))
                        out->stage[out->nstage++] = (uint8_t)n;
                    c = end;
                    while (*c == ' ') ++c;
                }
            }
            else if (!strncmp(line, "phrases", 7)) {
                const char *c = strchr(line, '[');
                while (c && *c && *c != ']' && out->phrases < ACR_GEN1_ARENA_PHRASES) {
                    ++c;
                    char *end;
                    const long n = strtol(c, &end, 10);
                    if (end == c) break;
                    if (n >= 0 && n <= 65535) out->phrase[out->phrases++] = (uint16_t)n;
                    c = end;
                    while (*c == ' ') ++c;
                }
            }
        }
        if (!pilot && !strncmp(line, "[pilot]", 7)) pilot = eol ? eol + 1 : l + len;
        if (!build && !strncmp(line, "ACRBUILD", 8)) build = l;
        l = eol ? eol + 1 : l + len;
    }
    if (pilot_format != ACR_GEN1_PILOT_FORMAT || !pilot || !build) return 0;
    acr_gen1_pilot base;
    const uint8_t mid[6] = { 50, 50, 50, 50, 50, 50 };
    acr_gen1_pilot_from_sliders(&base, mid, 50);
    if (!acr_gen1_pilot_read(&out->pilot, pilot, &base)) return 0;
    if (!acr_gen1_build_share_read(build, &out->b)) return 0;
    return 1;
}

int acr_gen1_arena_stage_ok(const uint8_t *stage, int nstage, int id) {
    if (nstage <= 0) return 1;
    for (int i = 0; i < nstage; ++i) if (stage[i] == id) return 1;
    return 0;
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
