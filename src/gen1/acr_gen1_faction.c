#include "acr_gen1_faction.h"

#include <ctype.h>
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
