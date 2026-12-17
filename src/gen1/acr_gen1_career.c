/* The pilot career (acr_gen1_career.h, docs/CAREER.md). */
#include "acr_gen1_career.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void acr_career_new(acr_career *c) {
    memset(c, 0, sizeof *c);
    c->worn = -1;
    c->latest = -1;
}

/* ---- titles: numbers are forever (new ones on the end) ---- */

enum {
    S_ALWAYS, S_MISSION_WINS, S_DESERT, S_KILLS, S_BEST_KILLS, S_FLAWLESS, S_CLUTCH, S_FAST,
    S_STREAK, S_ARENA_WINS, S_TOP_RANK, S_ROGUE_WINS, S_COOP_WINS, S_S_GRADES, S_HOURS, S_AC_KILLS,
    S_BONUS, S_SORTIES
};
typedef struct title_def { const char *name, *about; int stat; uint32_t need; } title_def;
static const title_def k_titles[] = {
    { "ROOKIE RAVEN",    "EVERY PILOT STARTS HERE.",           S_ALWAYS,        0 },
    { "CONTRACTOR",      "WIN 10 MISSIONS.",                   S_MISSION_WINS, 10 },
    { "VETERAN MERC",    "WIN 50 MISSIONS.",                   S_MISSION_WINS, 50 },
    { "DESERT FOX",      "WIN 3 MISSIONS IN THE SAND.",        S_DESERT,        3 },
    { "HUNTER",          "DOWN 100 ENEMIES.",                  S_KILLS,       100 },
    { "EXTERMINATOR",    "DOWN 500 ENEMIES.",                  S_KILLS,       500 },
    { "ONE-MAN ARMY",    "DOWN 20 ENEMIES IN ONE SORTIE.",     S_BEST_KILLS,   20 },
    { "UNTOUCHABLE",     "WIN 3 TIMES WITH 95% AP LEFT.",      S_FLAWLESS,      3 },
    { "LAST STAND",      "WIN WITH UNDER 10% AP LEFT.",        S_CLUTCH,        1 },
    { "SPEED DEMON",     "WIN A MISSION IN UNDER 90 SECONDS.", S_FAST,          1 },
    { "IRON WILL",       "WIN 10 SORTIES IN A ROW.",           S_STREAK,       10 },
    { "ARENA CONTENDER", "WIN 10 ARENA FIGHTS.",               S_ARENA_WINS,   10 },
    { "ARENA KING",      "BEAT AN ARENA'S NUMBER 1.",          S_TOP_RANK,      1 },
    { "GAUNTLET RUNNER", "WIN 25 ROGUE ARENA FIGHTS.",         S_ROGUE_WINS,   25 },
    { "SQUAD LEADER",    "WIN 10 SORTIES WITH A PARTNER.",     S_COOP_WINS,    10 },
    { "PERFECTIONIST",   "EARN 5 S GRADES ON MISSIONS.",       S_S_GRADES,      5 },
    { "LIFER",           "FLY 10 HOURS OF MISSIONS.",           S_HOURS,        10 },
    { "RAVEN SLAYER",    "DOWN 50 ACS.",                       S_AC_KILLS,     50 },
    { "OVERACHIEVER",    "EARN 10 MISSION BONUSES.",           S_BONUS,        10 },
    { "WORKHORSE",       "FLY 100 SORTIES.",                   S_SORTIES,     100 },
};
#define TITLES ((int)(sizeof k_titles / sizeof k_titles[0]))

int acr_career_titles(void) { return TITLES; }
const char *acr_career_title_name(int t) { return t >= 0 && t < TITLES ? k_titles[t].name : ""; }
const char *acr_career_title_about(int t) { return t >= 0 && t < TITLES ? k_titles[t].about : ""; }

static uint32_t stat_of(const acr_career *c, int s) {
    switch (s) {
    case S_MISSION_WINS: return c->wins[ACR_CAREER_MISSION];
    case S_DESERT: return c->desert_wins;
    case S_KILLS: return c->kills;
    case S_BEST_KILLS: return c->best_kills;
    case S_FLAWLESS: return c->flawless;
    case S_CLUTCH: return c->clutch;
    case S_FAST: return c->fastest_ms && c->fastest_ms < 90000 ? 1 : 0;
    case S_STREAK: return c->best_streak;
    case S_ARENA_WINS: return c->wins[ACR_CAREER_ARENA];
    case S_TOP_RANK: return c->top_rank_wins;
    case S_ROGUE_WINS: return c->wins[ACR_CAREER_ROGUE];
    case S_COOP_WINS: return c->coop_wins;
    case S_S_GRADES: return c->s_grades;
    case S_HOURS: return (uint32_t)(c->flown_ms / 3600000u);
    case S_AC_KILLS: return c->ac_kills;
    case S_BONUS: return c->bonus_wins;
    case S_SORTIES: return c->sorties[0] + c->sorties[1] + c->sorties[2];
    default: return 0;
    }
}

void acr_career_title_progress(const acr_career *c, int t, uint32_t *have, uint32_t *need) {
    if (t < 0 || t >= TITLES) { *have = *need = 0; return; }
    const uint32_t h = stat_of(c, k_titles[t].stat), n = k_titles[t].need;
    *need = n;
    *have = h > n ? n : h;
}

uint32_t acr_career_earned(const acr_career *c) {
    uint32_t bits = 0;
    for (int t = 0; t < TITLES && t < 32; ++t)
        if (stat_of(c, k_titles[t].stat) >= k_titles[t].need) bits |= 1u << t;
    return bits;
}

int acr_career_shown_title(const acr_career *c) {
    const uint32_t e = acr_career_earned(c);
    if (c->worn >= 0 && c->worn < TITLES && (e >> c->worn & 1u)) return c->worn;
    if (c->latest >= 0 && c->latest < TITLES && (e >> c->latest & 1u)) return c->latest;
    return 0;
}

/* ---- booking ---- */

uint32_t acr_career_add(acr_career *c, const acr_career_entry *e, unsigned flags) {
    const uint32_t before = acr_career_earned(c);
    const int k = e->kind < ACR_CAREER_KINDS ? e->kind : ACR_CAREER_MISSION;
    ++c->sorties[k];
    c->kills += e->kills;
    if (e->kills > c->best_kills) c->best_kills = e->kills;
    if (e->time_ms > 0) c->flown_ms += (uint64_t)e->time_ms;
    if (e->date && !c->first_date) c->first_date = e->date;
    if (e->won) {
        ++c->wins[k];
        if (k != ACR_CAREER_MISSION) ++c->ac_kills;
        if (e->coop) ++c->coop_wins;
        if (flags & ACR_CAREER_F_DESERT) ++c->desert_wins;
        if (flags & ACR_CAREER_F_TOP_RANK) ++c->top_rank_wins;
        if (flags & ACR_CAREER_F_BONUS) ++c->bonus_wins;
        if (e->ap_pct <= 100 && e->ap_pct >= 95) ++c->flawless;
        if (e->ap_pct < 10) ++c->clutch;
        if (k == ACR_CAREER_MISSION && e->time_ms > 0 && (!c->fastest_ms || (uint32_t)e->time_ms < c->fastest_ms))
            c->fastest_ms = (uint32_t)e->time_ms;
        if (++c->streak > c->best_streak) c->best_streak = c->streak;
    } else c->streak = 0;
    if (e->grade == 'S') ++c->s_grades;
    memmove(&c->log[1], &c->log[0], sizeof c->log[0] * (ACR_CAREER_LOG - 1));
    c->log[0] = *e;
    c->log[0].what[ACR_CAREER_WHAT - 1] = 0;
    c->log[0].where[ACR_CAREER_WHERE - 1] = 0;
    if (c->n < ACR_CAREER_LOG) ++c->n;
    const uint32_t fresh = acr_career_earned(c) & ~before & ~c->announced & ~1u;
    for (int t = TITLES - 1; t >= 0; --t)
        if (fresh >> t & 1u) { c->latest = t; break; }
    return fresh;
}

void acr_career_grade(acr_career *c, const char *where, char grade) {
    for (int i = 0; i < c->n; ++i) {
        acr_career_entry *e = &c->log[i];
        if (e->kind != ACR_CAREER_MISSION || strcmp(e->where, where)) continue;
        if (e->grade == 'S') --c->s_grades;
        e->grade = grade;
        if (grade == 'S') ++c->s_grades;
        return;
    }
}

void acr_career_announced(acr_career *c, uint32_t bits) { c->announced |= bits; }

/* ---- the file ---- */

static void clean(char *dst, const char *src, size_t size) {   /* no tabs or line ends in a name */
    size_t i = 0;
    for (; src[i] && i + 1 < size; ++i) dst[i] = (src[i] == '\t' || src[i] == '\n' || src[i] == '\r') ? ' ' : src[i];
    dst[i] = 0;
}

size_t acr_career_write(const acr_career *c, char *buf, size_t size) {
    size_t n = 0;
#define PUT(...) do { if (n < size) { const int w_ = snprintf(buf + n, size - n, __VA_ARGS__); if (w_ > 0) n += (size_t)w_; } } while (0)
    PUT("career 1\n");
    PUT("sorties %u %u %u\n", c->sorties[0], c->sorties[1], c->sorties[2]);
    PUT("wins %u %u %u\n", c->wins[0], c->wins[1], c->wins[2]);
    PUT("kills %u %u %u\n", c->kills, c->ac_kills, c->best_kills);
    PUT("feats %u %u %u %u %u %u %u\n", c->coop_wins, c->desert_wins, c->top_rank_wins, c->bonus_wins,
        c->flawless, c->clutch, c->s_grades);
    PUT("streak %u %u\n", c->streak, c->best_streak);
    PUT("time %llu %u %u\n", (unsigned long long)c->flown_ms, c->fastest_ms, c->first_date);
    PUT("title %d %d %u\n", c->worn, c->latest, c->announced);
    for (int i = c->n - 1; i >= 0; --i) {   /* oldest first: reading adds them in order */
        const acr_career_entry *e = &c->log[i];
        char what[ACR_CAREER_WHAT], where[ACR_CAREER_WHERE];
        clean(what, e->what, sizeof what);
        clean(where, e->where, sizeof where);
        PUT("log\t%u\t%u\t%u\t%u\t%c\t%u\t%u\t%d\t%s\t%s\n", e->date, e->kind, e->won, e->coop,
            e->grade ? e->grade : '-', e->ap_pct, e->kills, (int)e->time_ms, where, what);
    }
#undef PUT
    if (size) buf[n < size ? n : size - 1] = 0;
    return n < size ? n : size - 1;
}

static const char *field(const char *p, char *out, size_t size) {   /* up to a tab or line end */
    size_t i = 0;
    while (*p && *p != '\t' && *p != '\n' && *p != '\r') {
        if (i + 1 < size) out[i++] = *p;
        ++p;
    }
    out[i] = 0;
    return *p == '\t' ? p + 1 : p;
}

int acr_career_read(acr_career *c, const char *text) {
    acr_career_new(c);
    if (!text || strncmp(text, "career ", 7)) return 0;
    for (const char *p = text; *p;) {
        const char *end = strchr(p, '\n');
        char line[256];
        const size_t len = end ? (size_t)(end - p) : strlen(p);
        const size_t m = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, m);
        line[m] = 0;
        p = end ? end + 1 : p + len;
        unsigned a, b, cc, d, e, f, g;
        unsigned long long ll;
        int i1, i2;
        if (sscanf(line, "sorties %u %u %u", &a, &b, &cc) == 3) { c->sorties[0] = a; c->sorties[1] = b; c->sorties[2] = cc; }
        else if (sscanf(line, "wins %u %u %u", &a, &b, &cc) == 3) { c->wins[0] = a; c->wins[1] = b; c->wins[2] = cc; }
        else if (sscanf(line, "kills %u %u %u", &a, &b, &cc) == 3) { c->kills = a; c->ac_kills = b; c->best_kills = cc; }
        else if (sscanf(line, "feats %u %u %u %u %u %u %u", &a, &b, &cc, &d, &e, &f, &g) == 7) {
            c->coop_wins = a; c->desert_wins = b; c->top_rank_wins = cc; c->bonus_wins = d;
            c->flawless = e; c->clutch = f; c->s_grades = g;
        }
        else if (sscanf(line, "streak %u %u", &a, &b) == 2) { c->streak = a; c->best_streak = b; }
        else if (sscanf(line, "time %llu %u %u", &ll, &a, &b) == 3) { c->flown_ms = ll; c->fastest_ms = a; c->first_date = b; }
        else if (sscanf(line, "title %d %d %u", &i1, &i2, &a) == 3) { c->worn = i1; c->latest = i2; c->announced = a; }
        else if (!strncmp(line, "log\t", 4)) {
            acr_career_entry en;
            memset(&en, 0, sizeof en);
            char v[10][32];
            const char *q = line + 4;
            for (int k = 0; k < 8; ++k) q = field(q, v[k], sizeof v[k]);
            q = field(q, en.where, sizeof en.where);
            field(q, en.what, sizeof en.what);
            en.date = (uint32_t)strtoul(v[0], NULL, 10);
            en.kind = (uint8_t)(atoi(v[1]) % ACR_CAREER_KINDS);
            en.won = (uint8_t)(atoi(v[2]) != 0);
            en.coop = (uint8_t)(atoi(v[3]) != 0);
            en.grade = v[4][0] == '-' ? 0 : v[4][0];
            en.ap_pct = (uint8_t)atoi(v[5]);
            en.kills = (uint16_t)atoi(v[6]);
            en.time_ms = atoi(v[7]);
            memmove(&c->log[1], &c->log[0], sizeof c->log[0] * (ACR_CAREER_LOG - 1));
            c->log[0] = en;
            if (c->n < ACR_CAREER_LOG) ++c->n;
        }
    }
    if (c->worn >= TITLES) c->worn = -1;
    if (c->latest >= TITLES) c->latest = -1;
    return 1;
}
