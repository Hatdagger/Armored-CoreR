/* The enemy unit roster: lookups (rows in acr_gen1_roster_data.c). */
#include "acr_gen1_roster.h"

#include <stdlib.h>

const acr_gen1_roster_row *acr_gen1_roster_find(int map, int type) {
    for (int i = 0; i < acr_gen1_roster_count; ++i)
        if (acr_gen1_roster_rows[i].map == map && acr_gen1_roster_rows[i].type == type) return &acr_gen1_roster_rows[i];
    return NULL;
}

int acr_gen1_roster_map_known(int map) {
    for (int i = 0; i < acr_gen1_roster_count; ++i)
        if (acr_gen1_roster_rows[i].map == map) return 1;
    return 0;
}

int acr_gen1_roster_parse_id(const char *s, int *map, int *type) {
    if (!s) return 0;
    char *e;
    const long m = strtol(s, &e, 10);
    if (e == s || *e != ':') return 0;
    const char *t = e + 1;
    const long ty = strtol(t, &e, 10);
    if (e == t || *e) return 0;
    if (m < 0 || m > 255 || ty < 1 || ty > 63) return 0;
    *map = (int)m;
    *type = (int)ty;
    return 1;
}
