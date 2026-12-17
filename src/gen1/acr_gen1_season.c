/* Arena seasons: see acr_gen1_season.h and docs/SEASONS.md. */
#include "acr_gen1_season.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_arena.h"

static const char *const k_month[12] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                         "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };

uint32_t acr_gen1_season_key(int year, int month) {
    if (year < 2000 || year > 9999 || month < 1 || month > 12) return 0;
    return (uint32_t)(year * 100 + month);
}

void acr_gen1_season_name(uint32_t key, char *out, size_t size) {
    if (!out || !size) return;
    const int m = (int)(key % 100u);
    if (m < 1 || m > 12) { snprintf(out, size, "SEASON"); return; }
    snprintf(out, size, "%s %u", k_month[m - 1], (unsigned)(key / 100u));
}

const char *acr_gen1_season_arena_name(int arena) {
    switch (arena) {
    case ACR_GEN1_SEASON_COMM: return "COMMUNITY ARENA";
    case ACR_GEN1_SEASON_ACR:  return "ACR ARENA";
    case ACR_GEN1_SEASON_DEEP: return "DEEP LEAGUE";
    case ACR_GEN1_SEASON_TOP:  return "TOP RAVEN";
    }
    return "";
}

int acr_gen1_season_ladder(int arena) {
    return arena == ACR_GEN1_SEASON_ACR ? ACR_GEN1_ARENA_ACR : arena == ACR_GEN1_SEASON_DEEP ? ACR_GEN1_ARENA_ACR2 : -1;
}

/* ---- tiers and prizes ----
 * ACR ARENA / DEEP LEAGUE go by the season's best rank, the classes of seven
 * (docs/ACR-ARENA.md): #1 CHAMPION, #2-7 CLASS A, #8-14 CLASS B, #15-21
 * CLASS C, any win or climb CONTENDER. The Community Arena by distinct
 * builds beaten: 1 / 3 / 6 / 10 / 15. */
static const int k_comm_need[ACR_GEN1_SEASON_TIERS] = { 0, 1, 3, 6, 10, 15 };
static const int k_rank_need[ACR_GEN1_SEASON_TIERS] = { 0, 0, 21, 14, 7, 1 };

int acr_gen1_season_tier(const acr_gen1_season *s, int arena) {
    if (!s) return 0;
    if (arena == ACR_GEN1_SEASON_COMM) {
        for (int t = ACR_GEN1_SEASON_TIERS - 1; t > 0; --t) if (s->ncomm >= k_comm_need[t]) return t;
        return 0;
    }
    if (arena != ACR_GEN1_SEASON_ACR && arena != ACR_GEN1_SEASON_DEEP) return 0;
    const int b = s->best[arena];
    if (!b) return s->wins[arena] ? 1 : 0;
    for (int t = ACR_GEN1_SEASON_TIERS - 1; t >= 2; --t) if (b <= k_rank_need[t]) return t;
    return 1;
}

const char *acr_gen1_season_tier_name(int arena, int tier) {
    static const char *const k_rank[ACR_GEN1_SEASON_TIERS] = { "", "CONTENDER", "CLASS C", "CLASS B", "CLASS A", "CHAMPION" };
    static const char *const k_comm[ACR_GEN1_SEASON_TIERS] = { "", "CONTENDER", "BRONZE", "SILVER", "GOLD", "LEGEND" };
    if (tier < 0 || tier >= ACR_GEN1_SEASON_TIERS) return "";
    if (arena == ACR_GEN1_SEASON_TOP) return tier >= 5 ? "#1" : tier >= 3 ? "TOP 3" : "";
    return arena == ACR_GEN1_SEASON_COMM ? k_comm[tier] : k_rank[tier];
}

uint32_t acr_gen1_season_prize(int arena, int tier) {
    /* against the leagues' own purses (ACR ARENA 1,600-300,000, DEEP LEAGUE 7,000-750,000 a first win) */
    static const uint32_t k_acr[ACR_GEN1_SEASON_TIERS]  = { 0, 10000, 30000, 80000, 180000, 400000 };
    static const uint32_t k_deep[ACR_GEN1_SEASON_TIERS] = { 0, 20000, 60000, 150000, 350000, 800000 };
    static const uint32_t k_comm[ACR_GEN1_SEASON_TIERS] = { 0, 10000, 25000, 50000, 100000, 200000 };
    if (tier <= 0 || tier >= ACR_GEN1_SEASON_TIERS) return 0;
    switch (arena) {
    case ACR_GEN1_SEASON_COMM: return k_comm[tier];
    case ACR_GEN1_SEASON_ACR:  return k_acr[tier];
    case ACR_GEN1_SEASON_DEEP: return k_deep[tier];
    case ACR_GEN1_SEASON_TOP:  return tier >= 5 ? 150000u : tier >= 3 ? 60000u : 0u;
    }
    return 0;
}

void acr_gen1_season_next(const acr_gen1_season *s, int arena, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = 0;
    const int t = acr_gen1_season_tier(s, arena);
    if (t >= ACR_GEN1_SEASON_TIERS - 1) return;
    if (arena == ACR_GEN1_SEASON_COMM) {
        const int need = k_comm_need[t + 1] - (s ? s->ncomm : 0);
        snprintf(out, size, "BEAT %d MORE BUILD%s", need, need == 1 ? "" : "S");
    } else if (arena == ACR_GEN1_SEASON_ACR || arena == ACR_GEN1_SEASON_DEEP) {
        if (t == 0) snprintf(out, size, "WIN A FIGHT");
        else snprintf(out, size, "REACH RANK %d", k_rank_need[t + 1]);
    }
}

void acr_gen1_season_title(const acr_gen1_season_award *a, char *out, size_t size) {
    if (!out || !size) return;
    out[0] = 0;
    if (!a || a->tier < 2) return;
    char when[16];
    acr_gen1_season_name(a->key, when, sizeof when);
    if (a->arena == ACR_GEN1_SEASON_TOP) {
        if (a->place >= 1) snprintf(out, size, "%s TOP RAVEN #%d", when, a->place);
        return;
    }
    snprintf(out, size, "%s %s %s", when, acr_gen1_season_arena_name(a->arena), acr_gen1_season_tier_name(a->arena, a->tier));
}

int acr_gen1_season_emblem_id(const acr_gen1_season_award *a, char *out, size_t size) {
    if (out && size) out[0] = 0;
    if (!a || a->tier < 3 || a->arena > ACR_GEN1_SEASON_TOP) return 0;
    if (out && size) snprintf(out, size, "z:%u:%u:%u", (unsigned)a->key, (unsigned)a->arena, (unsigned)a->tier);
    return 1;
}

int acr_gen1_season_emblem_spec(const char *id, char *out, size_t size) {
    if (!id || id[0] != 'z' || id[1] != ':' || !out || !size) return 0;
    unsigned key = 0, arena = 0, tier = 0;
    if (sscanf(id + 2, "%u:%u:%u", &key, &arena, &tier) != 3) return 0;
    const int m = (int)(key % 100u);
    if (m < 1 || m > 12 || arena > ACR_GEN1_SEASON_TOP || tier < 3 || tier > 5) return 0;
    static const char *const k_frame[] = { "diamond", "shield", "hex", "circle" };
    static const char *const k_pat[] = { "ring", "chevron", "quarter" };
    static const char *const k_pic[4][3] = {
        { "coin", "medal", "crown" },      /* COMMUNITY: SILVER, GOLD, LEGEND */
        { "keystone", "medal", "crown" },  /* ACR ARENA: CLASS B, CLASS A, CHAMPION */
        { "keystone", "medal", "crown" },  /* DEEP LEAGUE */
        { "kestrel", "kestrel", "bird" },  /* TOP RAVEN: top 3, #1 */
    };
    static const char *const k_rim[3] = { "26,16,8", "26,27,29", "31,26,8" };        /* bronze, silver, gold */
    static const char *const k_rim_comm[3] = { "26,27,29", "31,26,8", "28,31,31" };   /* SILVER, GOLD, LEGEND (platinum) */
    /* the field: one colour a month, dark enough for the rim and picture */
    static const char *const k_field[12] = {
        "4,8,16", "10,4,14", "4,12,8", "12,10,4", "4,10,12", "12,4,6",
        "6,6,14", "12,6,2", "8,10,4", "12,6,4", "6,8,10", "4,6,12",
    };
    static const char *const k_accent[12] = {
        "8,14,24", "16,8,22", "8,20,14", "20,16,6", "8,18,20", "20,8,10",
        "10,10,22", "20,10,4", "14,16,8", "20,10,8", "10,14,18", "8,10,20",
    };
    snprintf(out, size, "%s %s %s %s %s %s", k_frame[arena], k_pat[tier - 3], k_pic[arena][tier - 3],
             arena == ACR_GEN1_SEASON_COMM ? k_rim_comm[tier - 3] : k_rim[tier - 3],
             k_field[m - 1], k_accent[m - 1]);
    return 1;
}

/* ---- during the season ---- */

static uint32_t code_hash(const char *code) {
    uint32_t h = 2166136261u;
    for (; code && *code; ++code) { h ^= (uint8_t)*code; h *= 16777619u; }
    return h ? h : 1u;
}

uint32_t acr_gen1_season_win(acr_gen1_season *s, int arena, int disc_rank, int new_rank, uint32_t prize,
                             uint32_t paid) {
    if (!s || (arena != ACR_GEN1_SEASON_ACR && arena != ACR_GEN1_SEASON_DEEP)) return 0;
    if (s->wins[arena] < 0xFFFFu) ++s->wins[arena];
    if (new_rank >= 1 && new_rank <= 255 && (!s->best[arena] || new_rank < s->best[arena])) s->best[arena] = (uint8_t)new_rank;
    if (disc_rank < 1 || disc_rank > ACR_GEN1_SEASON_PLACES || s->first[arena][disc_rank - 1]) return 0;
    s->first[arena][disc_rank - 1] = 1;
    if (paid) return 0;   /* the first win ever paid the whole prize */
    return (uint32_t)((uint64_t)prize * ACR_GEN1_SEASON_PURSE_PCT / 100u);
}

int acr_gen1_season_comm_win(acr_gen1_season *s, const char *code) {
    if (!s || !code || !code[0]) return 0;
    if (s->wins[ACR_GEN1_SEASON_COMM] < 0xFFFFu) ++s->wins[ACR_GEN1_SEASON_COMM];
    const uint32_t h = code_hash(code);
    for (int i = 0; i < s->ncomm; ++i) if (s->comm[i] == h) return 0;
    if (s->ncomm >= ACR_GEN1_SEASON_COMM_MAX) return 0;
    s->comm[s->ncomm++] = h;
    return 1;
}

/* ---- the close ---- */

/* A ladder back to its first order: the ACs by disc rank, you at the bottom.
 * Beaten marks, prize parts, hidden, the all-time best and the record stay.
 * 1 = it had moved. */
static int ladder_restart(acr_gen1_arena_ladder *l) {
    if (l->places < 2) return 0;
    int moved = l->holder[l->places - 1] != ACR_GEN1_ARENA_YOU;
    for (int r = 1; r < l->places; ++r) {
        if (l->holder[r - 1] != (uint8_t)r) moved = 1;
        l->holder[r - 1] = (uint8_t)r;
    }
    l->holder[l->places - 1] = ACR_GEN1_ARENA_YOU;
    return moved;
}

static void log_add(acr_gen1_season *s, const acr_gen1_season_award *a) {
    if (s->nlog >= ACR_GEN1_SEASON_LOG) {
        memmove(&s->log[0], &s->log[1], sizeof s->log[0] * (ACR_GEN1_SEASON_LOG - 1));
        s->nlog = ACR_GEN1_SEASON_LOG - 1;
    }
    s->log[s->nlog++] = *a;
}

int acr_gen1_season_roll(struct acr_gen1_arena *a, uint32_t now, int my_comm_rank, acr_gen1_season_close *out) {
    if (out) memset(out, 0, sizeof *out);
    if (!a || !now) return 0;
    acr_gen1_season *s = &a->season;
    if (s->key == now) return 0;
    if (!s->key || s->key > now) {   /* the first time (or a clock set back): start counting, no close */
        const uint32_t keep_n = s->nlog;
        acr_gen1_season_award keep[ACR_GEN1_SEASON_LOG];
        memcpy(keep, s->log, sizeof keep);
        memset(s, 0, sizeof *s);
        memcpy(s->log, keep, sizeof keep);
        s->nlog = (uint8_t)keep_n;
        s->key = now;
        for (int k = ACR_GEN1_SEASON_ACR; k <= ACR_GEN1_SEASON_DEEP; ++k) {
            const int ar = acr_gen1_season_ladder(k);
            const int me = acr_gen1_arena_rank(a, ar);
            if (me && me < a->a[ar].places) s->best[k] = (uint8_t)me;   /* where you are counts already */
        }
        return 0;
    }
    acr_gen1_season_close c;
    memset(&c, 0, sizeof c);
    c.old_key = s->key;
    c.new_key = now;
    for (int k = 0; k < ACR_GEN1_SEASON_ARENAS; ++k) {
        c.wins[k] = s->wins[k];
        c.best[k] = k == ACR_GEN1_SEASON_COMM ? s->ncomm : s->best[k];
        const int t = acr_gen1_season_tier(s, k);
        if (!t) continue;
        acr_gen1_season_award *w = &c.award[c.awards++];
        w->key = s->key;
        w->arena = (uint8_t)k;
        w->tier = (uint8_t)t;
        w->place = c.best[k];
        c.credits += acr_gen1_season_prize(k, t);
    }
    if (my_comm_rank >= 1 && my_comm_rank <= 3) {
        acr_gen1_season_award *w = &c.award[c.awards++];
        w->key = s->key;
        w->arena = ACR_GEN1_SEASON_TOP;
        w->tier = (uint8_t)(my_comm_rank == 1 ? 5 : 3);
        w->place = (uint8_t)my_comm_rank;
        c.credits += acr_gen1_season_prize(ACR_GEN1_SEASON_TOP, w->tier);
    }
    for (int i = 0; i < c.awards; ++i) log_add(s, &c.award[i]);
    for (int k = ACR_GEN1_SEASON_ACR; k <= ACR_GEN1_SEASON_DEEP; ++k)
        if (ladder_restart(&a->a[acr_gen1_season_ladder(k)])) c.reset_mask |= 1 << k;
    /* the new season: an empty record, the awards kept */
    memset(s->best, 0, sizeof s->best);
    memset(s->wins, 0, sizeof s->wins);
    memset(s->first, 0, sizeof s->first);
    memset(s->comm, 0, sizeof s->comm);
    s->ncomm = 0;
    s->key = now;
    if (out) *out = c;
    return 1;
}

/* ---- save text ---- */

typedef struct sbuf { char *p; size_t size, len; } sbuf;

static void sput(sbuf *o, const char *fmt, ...) {
    char t[256];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(t, sizeof t, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    for (int i = 0; i < n && i < (int)sizeof t - 1; ++i, ++o->len)
        if (o->len + 1 < o->size) o->p[o->len] = t[i];
    if (o->size) o->p[o->len < o->size ? o->len : o->size - 1] = 0;
}

static void sput_bytes(sbuf *o, const char *key, const uint8_t *v, int n) {
    sput(o, "%s = [", key);
    for (int i = 0; i < n; ++i) sput(o, i ? ", %u" : "%u", (unsigned)v[i]);
    sput(o, "]\n");
}

size_t acr_gen1_season_write(const acr_gen1_season *s, char *buf, size_t size) {
    sbuf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    if (!s || !s->key) return 0;
    sput(&o, "# arena season (docs/SEASONS.md): YYYYMM, per arena community / acr / deep\n");
    sput(&o, "season = %u\n", (unsigned)s->key);
    sput_bytes(&o, "season_best", s->best, ACR_GEN1_SEASON_ARENAS);
    sput(&o, "season_wins = [%u, %u, %u]\n", (unsigned)s->wins[0], (unsigned)s->wins[1], (unsigned)s->wins[2]);
    sput_bytes(&o, "season_first_acr", s->first[ACR_GEN1_SEASON_ACR], ACR_GEN1_SEASON_PLACES);
    sput_bytes(&o, "season_first_deep", s->first[ACR_GEN1_SEASON_DEEP], ACR_GEN1_SEASON_PLACES);
    sput(&o, "season_comm =");
    for (int i = 0; i < s->ncomm; ++i) sput(&o, " %u", (unsigned)s->comm[i]);
    sput(&o, "\n# awards: season:arena:tier:place (arena 0 community, 1 acr, 2 deep, 3 top raven)\n");
    sput(&o, "season_log =");
    for (int i = 0; i < s->nlog; ++i)
        sput(&o, " %u:%u:%u:%u", (unsigned)s->log[i].key, (unsigned)s->log[i].arena, (unsigned)s->log[i].tier,
             (unsigned)s->log[i].place);
    sput(&o, "\n");
    return o.len;
}

/* The value after "key =" on its own line in [p, end), or NULL. */
static const char *value_of(const char *p, const char *end, const char *key) {
    const size_t n = strlen(key);
    while (p < end) {
        const char *e = memchr(p, '\n', (size_t)(end - p));
        if (!e) e = end;
        const char *q = p;
        while (q < e && (*q == ' ' || *q == '\t')) ++q;
        if ((size_t)(e - q) >= n && !strncmp(q, key, n) && (q + n == e || q[n] == ' ' || q[n] == '=' || q[n] == '\t')) {
            q += n;
            while (q < e && (*q == ' ' || *q == '\t' || *q == '=')) ++q;
            return q;
        }
        p = e < end ? e + 1 : end;
    }
    return NULL;
}

/* Numbers on the value's line (any separators), at most max; returns how many. */
static int numbers(const char *v, const char *end, unsigned long *out, int max) {
    if (!v) return 0;
    int n = 0;
    while (v < end && *v != '\n' && n < max) {
        if (*v >= '0' && *v <= '9') {
            unsigned long x = 0;
            while (v < end && *v >= '0' && *v <= '9') { if (x < 4294967295ul / 10) x = x * 10 + (unsigned long)(*v - '0'); ++v; }
            out[n++] = x;
        } else ++v;
    }
    return n;
}

void acr_gen1_season_read(acr_gen1_season *s, const char *text, const char *end) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    if (!text) return;
    if (!end) end = text + strlen(text);
    unsigned long v[4 * ACR_GEN1_SEASON_LOG + ACR_GEN1_SEASON_COMM_MAX];
    if (numbers(value_of(text, end, "season"), end, v, 1) != 1) return;
    const unsigned long key = v[0];
    if (key / 100 < 2000 || key / 100 > 9999 || key % 100 < 1 || key % 100 > 12) return;
    s->key = (uint32_t)key;
    int n = numbers(value_of(text, end, "season_best"), end, v, ACR_GEN1_SEASON_ARENAS);
    for (int i = 0; i < n; ++i) s->best[i] = (uint8_t)(v[i] > 255 ? 255 : v[i]);
    n = numbers(value_of(text, end, "season_wins"), end, v, ACR_GEN1_SEASON_ARENAS);
    for (int i = 0; i < n; ++i) s->wins[i] = (uint16_t)(v[i] > 0xFFFF ? 0xFFFF : v[i]);
    n = numbers(value_of(text, end, "season_first_acr"), end, v, ACR_GEN1_SEASON_PLACES);
    for (int i = 0; i < n; ++i) s->first[ACR_GEN1_SEASON_ACR][i] = v[i] != 0;
    n = numbers(value_of(text, end, "season_first_deep"), end, v, ACR_GEN1_SEASON_PLACES);
    for (int i = 0; i < n; ++i) s->first[ACR_GEN1_SEASON_DEEP][i] = v[i] != 0;
    n = numbers(value_of(text, end, "season_comm"), end, v, ACR_GEN1_SEASON_COMM_MAX);
    for (int i = 0; i < n; ++i) if (v[i]) s->comm[s->ncomm++] = (uint32_t)v[i];
    n = numbers(value_of(text, end, "season_log"), end, v, 4 * ACR_GEN1_SEASON_LOG);
    for (int i = 0; i + 3 < n; i += 4) {
        if (v[i + 1] > ACR_GEN1_SEASON_TOP || v[i + 2] < 1 || v[i + 2] >= ACR_GEN1_SEASON_TIERS) continue;
        acr_gen1_season_award *w = &s->log[s->nlog++];
        w->key = (uint32_t)v[i];
        w->arena = (uint8_t)v[i + 1];
        w->tier = (uint8_t)v[i + 2];
        w->place = (uint8_t)(v[i + 3] > 255 ? 255 : v[i + 3]);
    }
}
