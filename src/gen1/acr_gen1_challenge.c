/* Daily and weekly challenges (docs/CHALLENGES.md). */
#include "acr_gen1_challenge.h"
#include "acr_gen1_custom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_name[ACR_GEN1_TW_COUNT] = {
    "HEAVY FIRE", "HARDENED", "BEAT THE CLOCK", "LOW VISIBILITY", "ON ALERT",
};
static const char *const k_line[ACR_GEN1_TW_COUNT] = {
    "ENEMIES HIT TWICE AS HARD.",
    "ENEMY ACS HAVE DOUBLE AP.",
    "A CLOCK RUNS: CLEAR IT IN TIME.",
    "THICK HAZE: YOU SEE LITTLE.",
    "ENEMIES SPOT YOU FROM TWICE AS FAR.",
};
const char *acr_gen1_challenge_twist_name(int i) { return i >= 0 && i < ACR_GEN1_TW_COUNT ? k_name[i] : ""; }
const char *acr_gen1_challenge_twist_line(int i) { return i >= 0 && i < ACR_GEN1_TW_COUNT ? k_line[i] : ""; }

/* ---- dates (Howard Hinnant's days_from_civil) ---- */
int32_t acr_gen1_challenge_days(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = (unsigned)(y - era * 400);
    const unsigned doy = (unsigned)((153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (int32_t)doe - 719468;
}
void acr_gen1_challenge_date(int32_t z, int *year, int *month, int *day) {
    z += 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = (unsigned)(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int y = (int)yoe + era * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1;
    const unsigned m = mp < 10 ? mp + 3 : mp - 9;
    *year = y + (m <= 2);
    *month = (int)m;
    *day = (int)d;
}

void acr_gen1_challenge_key(acr_gen1_chal_kind kind, int year, int month, int day, char out[ACR_GEN1_CHAL_KEY]) {
    if (kind == ACR_GEN1_CHAL_WEEKLY) {
        const int32_t z = acr_gen1_challenge_days(year, month, day);
        const int wd = (int)(((z % 7) + 7 + 3) % 7);   /* 1970-01-01 was a Thursday: 0 = Monday */
        acr_gen1_challenge_date(z - wd, &year, &month, &day);
    }
    snprintf(out, ACR_GEN1_CHAL_KEY, "%c%04d%02d%02d", kind == ACR_GEN1_CHAL_WEEKLY ? 'W' : 'D', year, month, day);
}

/* ---- the pool ---- */
int acr_gen1_challenge_eligible(const acr_gen1_custom *c) {
    if (c->id[0] != 'C' || c->id[1] < '0' || c->id[1] > '9') return 0;
    if (c->training || c->needs || c->uplink_on || c->win == ACR_GEN1_CUSTOM_WIN_UPLINK) return 0;
    if (c->map < 0) return 0;   /* (a mission on another disc's map flies with that disc imported: the screen says so) */
    return 1;
}

unsigned acr_gen1_challenge_twists_for(const acr_gen1_custom *c) {
    unsigned t = ACR_GEN1_TW_HEAVY | ACR_GEN1_TW_HAZE | ACR_GEN1_TW_ALERT;
    if (c->squad || c->acus) t |= ACR_GEN1_TW_HARD;
    int timed = 0;   /* a trigger on the clock (a survival) would fight with ours */
    for (int i = 0; i < c->trigs; ++i)
        if (c->trig[i].when == ACR_GEN1_TRIG_TIME) timed = 1;
    if (!timed) t |= ACR_GEN1_TW_CLOCK;
    return t;
}

int acr_gen1_challenge_clock_s(const acr_gen1_custom *c) {
    if (c->time_ticks) {
        int s = (int)(c->time_ticks / ACR_GEN1_CUSTOM_TICKS_PER_S) * 3 / 4;
        return s < 180 ? 180 : s;
    }
    const int foes = c->adds + c->squad;
    int s = (foes ? 240 + 15 * foes : 300) + 60 * c->waves;
    return s > 600 ? 600 : s;
}

void acr_gen1_challenge_apply(acr_gen1_custom *c, unsigned t) {
    if (t & ACR_GEN1_TW_HEAVY) {
        const int d = c->enemy_damage * 2, s = c->squad_damage * 3 / 2;
        c->enemy_damage = (uint8_t)(d > 200 ? 200 : d);
        c->squad_damage = (uint8_t)(s > 200 ? 200 : s);
    }
    if (t & ACR_GEN1_TW_HARD) {
        const int a = c->squad_ap * 2;
        c->squad_ap = (uint8_t)(a > 200 ? 200 : a);
    }
    if (t & ACR_GEN1_TW_CLOCK)
        c->time_ticks = (uint32_t)acr_gen1_challenge_clock_s(c) * ACR_GEN1_CUSTOM_TICKS_PER_S;
    if (t & ACR_GEN1_TW_HAZE) {
        c->fog_start = 1200;
        c->fog_end = 7000;
    }
    if (t & ACR_GEN1_TW_ALERT) c->enemy_reach = 200;
}

/* ---- the pick ---- */
static uint32_t fnv(const char *s, uint32_t h) {
    for (; *s; ++s) { h ^= (uint8_t)*s; h *= 16777619u; }
    h ^= h >> 15; h *= 0x2c1b3c6dU; h ^= h >> 12;
    return h;
}
static int nth_bit(unsigned mask, uint32_t r, unsigned except) {
    mask &= ~except;
    int n = 0;
    for (int i = 0; i < ACR_GEN1_TW_COUNT; ++i) n += (mask >> i) & 1;
    if (!n) return -1;
    int k = (int)(r % (uint32_t)n);
    for (int i = 0; i < ACR_GEN1_TW_COUNT; ++i)
        if ((mask >> i) & 1 && k-- == 0) return i;
    return -1;
}

int acr_gen1_challenge_pick_from(acr_gen1_chal_kind kind, const char *key, const char *avoid,
                                 const char ids[][8], const unsigned *twists, int n, acr_gen1_challenge *out) {
    memset(out, 0, sizeof *out);
    if (n <= 0) return 0;
    const uint32_t h = fnv(key, 2166136261u);
    int k = (int)(h % (uint32_t)n);
    if (avoid && n > 1 && !strcmp(ids[k], avoid)) k = (k + 1 + (int)((h >> 8) % (uint32_t)(n - 1))) % n;
    out->kind = kind;
    snprintf(out->key, sizeof out->key, "%s", key);
    snprintf(out->mission, sizeof out->mission, "%s", ids[k]);
    const int a = nth_bit(twists[k], fnv(key, 0x9e3779b9u), 0);
    if (a >= 0) out->twists |= 1u << a;
    if (kind == ACR_GEN1_CHAL_WEEKLY) {   /* the week: two twists */
        const int b = nth_bit(twists[k], fnv(key, 0x85ebca6bu), out->twists);
        if (b >= 0) out->twists |= 1u << b;
    }
    out->bonus = kind == ACR_GEN1_CHAL_WEEKLY ? 60000 : 15000;
    snprintf(out->board, sizeof out->board, "%s-%s-%u", out->key, out->mission, out->twists);
    return 1;
}

static int atoi_id(const char *id) { return atoi(id + 1); }   /* "C12" -> 12 */

int acr_gen1_challenge_pick(acr_gen1_chal_kind kind, const char *key, const char *avoid, acr_gen1_challenge *out) {
    static char ids[ACR_GEN1_CHAL_POOL][8];
    static unsigned tw[ACR_GEN1_CHAL_POOL];
    static acr_gen1_custom c;   /* big: not on the stack */
    int n = 0;
    const int count = acr_gen1_custom_count();
    for (int i = 0; i < count && n < ACR_GEN1_CHAL_POOL; ++i) {
        if (!acr_gen1_custom_get(i, &c) || !acr_gen1_challenge_eligible(&c)) continue;
        snprintf(ids[n], sizeof ids[n], "%.7s", c.id);
        tw[n++] = acr_gen1_challenge_twists_for(&c);
    }
    /* By id (C1, C2, ... C10): the same order whatever order the files were built in. */
    for (int i = 1; i < n; ++i)
        for (int j = i; j > 0; --j) {
            const int a = atoi_id(ids[j - 1]), b = atoi_id(ids[j]);
            if (a <= b) break;
            char t[8]; memcpy(t, ids[j], 8); memcpy(ids[j], ids[j - 1], 8); memcpy(ids[j - 1], t, 8);
            const unsigned u = tw[j]; tw[j] = tw[j - 1]; tw[j - 1] = u;
        }
    return acr_gen1_challenge_pick_from(kind, key, avoid, (const char (*)[8])ids, tw, n, out);
}

/* ---- armed ---- */
static char g_armed_id[16];
static unsigned g_armed;
void acr_gen1_challenge_arm(const char *id, unsigned twists) {
    if (!id || !twists) { g_armed_id[0] = 0; g_armed = 0; return; }
    snprintf(g_armed_id, sizeof g_armed_id, "%s", id);
    g_armed = twists;
}
unsigned acr_gen1_challenge_armed(const char *id) {
    return g_armed && id && !strcmp(id, g_armed_id) ? g_armed : 0;
}
