#include "acr_gen1_faction.h"

#include <ctype.h>
#include <string.h>

static const char *const k_name[ACR_FACTION_COUNT] = { "", "MURAKUMO MILLENNIUM", "CHROME", "RAVEN'S NEST" };
static const char *const k_short[ACR_FACTION_COUNT] = { "", "MURAKUMO", "CHROME", "NEST" };

static int ok(int f) { return f > ACR_FACTION_NONE && f < ACR_FACTION_COUNT; }

const char *acr_faction_name(int f) { return ok(f) ? k_name[f] : ""; }
const char *acr_faction_short(int f) { return ok(f) ? k_short[f] : ""; }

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

void acr_faction_colour(int f, uint8_t rgb[3]) {
    static const uint8_t k[ACR_FACTION_COUNT][3] = {
        { 0x8f, 0x8a, 0x80 },   /* none: the menus' dim grey */
        { 0xe0, 0x4a, 0x33 },   /* Murakumo: the roster's #b5321f, brighter */
        { 0x4a, 0xa6, 0xd6 },   /* Chrome: #2a6a8a */
        { 0xb0, 0x7c, 0xe0 },   /* the Nest: the Ravens' #7a4a9a */
    };
    const int i = ok(f) ? f : 0;
    rgb[0] = k[i][0]; rgb[1] = k[i][1]; rgb[2] = k[i][2];
}
