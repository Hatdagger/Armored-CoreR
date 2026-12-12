#include "acr_gen1_faction.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_name[ACR_FACTION_COUNT] = { "", "MURAKUMO MILLENNIUM", "CHROME", "RAVEN'S NEST", "INDEPENDENT" };
static const char *const k_short[ACR_FACTION_COUNT] = { "", "MURAKUMO", "CHROME", "NEST", "INDEPENDENT" };
static const char *const k_key[ACR_FACTION_COUNT] = { "", "murakumo", "chrome", "nest", "independent" };

static int ok(int f) { return f > ACR_FACTION_NONE && f < ACR_FACTION_COUNT; }

const char *acr_faction_name(int f) { return ok(f) ? k_name[f] : ""; }
const char *acr_faction_short(int f) { return ok(f) ? k_short[f] : ""; }
const char *acr_faction_key(int f) { return ok(f) ? k_key[f] : ""; }

int acr_faction_from_key(const char *key) {
    if (!key) return ACR_FACTION_NONE;
    for (int f = 1; f < ACR_FACTION_COUNT; ++f) if (!strcmp(key, k_key[f])) return f;
    return ACR_FACTION_NONE;
}

/* `word` (lower case) in `s`, case ignored. */
static int has(const char *s, const char *word) {
    const size_t n = strlen(word);
    for (; *s; ++s) {
        size_t k = 0;
        while (k < n && s[k] && tolower((unsigned char)s[k]) == word[k]) ++k;
        if (k == n) return 1;
    }
    return 0;
}

int acr_faction_of_client(const char *client) {
    if (!client || !*client) return ACR_FACTION_NONE;
    if (has(client, "murakumo")) return ACR_FACTION_MURAKUMO;
    if (has(client, "chrome")) return ACR_FACTION_CHROME;
    if (has(client, "nest") || has(client, "raven")) return ACR_FACTION_NEST;
    return ACR_FACTION_NONE;
}

int acr_faction_against(const char *client, const char *against) {
    if (against && *against) return acr_faction_of_client(against);
    const int c = acr_faction_of_client(client);
    return c == ACR_FACTION_MURAKUMO ? ACR_FACTION_CHROME : c == ACR_FACTION_CHROME ? ACR_FACTION_MURAKUMO : ACR_FACTION_NONE;
}

void acr_faction_colour(int f, uint8_t rgb[3]) {
    static const uint8_t k[ACR_FACTION_COUNT][3] = {
        { 0x8f, 0x8a, 0x80 },   /* none: the menus' dim grey */
        { 0xe0, 0x4a, 0x33 },   /* Murakumo: the roster's #b5321f, brighter */
        { 0x4a, 0xa6, 0xd6 },   /* Chrome: #2a6a8a */
        { 0xb0, 0x7c, 0xe0 },   /* the Nest: the Ravens' #7a4a9a */
        { 0xd8, 0xd0, 0xb8 },   /* Independent: no colours, cream */
    };
    const int i = ok(f) ? f : 0;
    rgb[0] = k[i][0]; rgb[1] = k[i][1]; rgb[2] = k[i][2];
}

int acr_faction_list_order(int side, int client) {
    if (side == ACR_FACTION_INDEPENDENT || !ok(side)) return client == ACR_FACTION_NONE ? 1 : 0;
    if (client == side) return 0;
    if (client != ACR_FACTION_NONE) return 1;
    return 2;
}

/* ---- the war board ---- */

int acr_faction_war_parse(acr_faction_war *w, const char *text) {
    memset(w, 0, sizeof *w);
    int got = 0;
    for (const char *line = text; line && *line; ) {
        const char *nl = strchr(line, '\n');
        char l[96];
        const size_t n = nl ? (size_t)(nl - line) : strlen(line);
        snprintf(l, sizeof l, "%.*s", (int)(n < sizeof l - 1 ? n : sizeof l - 1), line);
        char key[16] = "", a[16] = "", b[16] = "", c[16] = "", d[16] = "";
        const int f = sscanf(l, "%15s %15s %15s %15s %15s", key, a, b, c, d);
        if (f >= 2 && !strcmp(key, "season")) { snprintf(w->season, sizeof w->season, "%s", a); got = 1; }
        else if (f >= 2 && !strcmp(key, "starts")) snprintf(w->starts, sizeof w->starts, "%s", a);
        else if (f >= 2 && !strcmp(key, "ends")) snprintf(w->ends, sizeof w->ends, "%s", a);
        else if (f >= 2 && !strcmp(key, "jobs")) w->jobs = atoi(a);
        else if (f >= 2 && !strcmp(key, "nest_jobs")) w->nest_jobs = atoi(a);
        else if (f >= 5 && !strcmp(key, "side")) {
            const int s = acr_faction_from_key(a);
            if (s == ACR_FACTION_MURAKUMO || s == ACR_FACTION_CHROME) {
                const int bo = atoi(d);
                w->points[s] = atoi(b);
                w->share[s] = atoi(c);
                w->bonus[s] = bo < 0 ? 0 : bo > ACR_FACTION_BONUS_MAX ? ACR_FACTION_BONUS_MAX : bo;
            }
        } else if (f >= 3 && !strcmp(key, "last")) {
            snprintf(w->last_season, sizeof w->last_season, "%s", a);
            w->last_winner = acr_faction_from_key(b);
        }
        line = nl ? nl + 1 : NULL;
    }
    w->ok = got && (w->share[ACR_FACTION_MURAKUMO] || w->share[ACR_FACTION_CHROME]);
    return w->ok;
}

int acr_faction_losing(const acr_faction_war *w) {
    if (!w || !w->ok) return ACR_FACTION_NONE;
    const int m = w->share[ACR_FACTION_MURAKUMO], c = w->share[ACR_FACTION_CHROME];
    return m < c ? ACR_FACTION_MURAKUMO : c < m ? ACR_FACTION_CHROME : ACR_FACTION_NONE;
}

int32_t acr_faction_pay(const acr_faction_war *w, int side, int client, int32_t reward) {
    int bonus = 0;
    if (w && w->ok) {
        if (client == ACR_FACTION_MURAKUMO || client == ACR_FACTION_CHROME) bonus = w->bonus[client];
        else if (client == ACR_FACTION_NEST)
            bonus = w->bonus[ACR_FACTION_MURAKUMO] > w->bonus[ACR_FACTION_CHROME] ? w->bonus[ACR_FACTION_MURAKUMO] : w->bonus[ACR_FACTION_CHROME];
    }
    int64_t r = (int64_t)reward * (100 + bonus) / 100;
    if (side == ACR_FACTION_INDEPENDENT) r = r * ACR_FACTION_INDEPENDENT_PAY / 100;
    return (int32_t)(r > 9999999 ? 9999999 : r);
}

int32_t acr_faction_cost(int side, int32_t cost) {
    if (side != ACR_FACTION_INDEPENDENT) return cost;
    const int64_t c = (int64_t)cost * ACR_FACTION_INDEPENDENT_COST / 100;
    return (int32_t)(c > 9999999 ? 9999999 : c < -9999999 ? -9999999 : c);
}

int acr_faction_war_aid(const acr_faction_war *w, int side, int client) {
    return side == ACR_FACTION_INDEPENDENT && client != ACR_FACTION_NONE && client == acr_faction_losing(w);
}

int acr_faction_list_order_war(const acr_faction_war *w, int side, int client) {
    if (side != ACR_FACTION_INDEPENDENT) return acr_faction_list_order(side, client);
    if (acr_faction_war_aid(w, side, client)) return 0;
    return client == ACR_FACTION_NONE ? 2 : 1;
}
