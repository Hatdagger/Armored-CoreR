/* The enemy unit roster: every mission unit model on the three Gen 1 discs
 * (Master of Arena maps 0-19, Project Phantasma 50-66, Armored Core 101-160),
 * keyed by the (map, object type) it is placed with on its disc, with the
 * class and weapon our own enemy AI plays it as (acr_gen1_battle.c, "our
 * enemy AI"). Owner, 2026-12-09: "instead of importing the units as is,
 * let's get their animations to display properly but use our own logic for
 * the units". The roster page with each unit's picture:
 * https://claude.ai/artifact/7vxq8cxE1jFyLriuBMtFM8 (ids U00-U131 there are
 * the import's units/UNN folders with all three discs imported).
 *
 * No operating-system calls. */
#ifndef ACR_GEN1_ROSTER_H
#define ACR_GEN1_ROSTER_H

#include <stdint.h>

/* How it moves (our enemy AI). */
enum {
    ACR_GEN1_OURS_NONE,       /* unarmed (vehicles, targets, scenery): stands */
    ACR_GEN1_OURS_WALKER,     /* walks on its legs by its animations: keeps its range, sidesteps */
    ACR_GEN1_OURS_HEAVY,      /* a slow, big walker: closes in steadily, fewer sidesteps */
    ACR_GEN1_OURS_GLIDER,     /* moves over the ground with no walk (the small drones): quick, darting */
    ACR_GEN1_OURS_VEHICLE,    /* drives: turns its body, forward and back */
    ACR_GEN1_OURS_FLYER,      /* flies above the ground and circles its target */
    ACR_GEN1_OURS_HOVER,      /* as a flyer, low over the ground */
    ACR_GEN1_OURS_TURRET,     /* fixed: turns as a whole toward its target */
    ACR_GEN1_OURS_CREATURE,   /* walks straight at its target and strikes close up */
    ACR_GEN1_OURS_CLASSES
};

/* What it fires (our enemy AI; acr_gen1_battle.c k_ours_wpn). */
enum {
    ACR_GEN1_OWPN_NONE,
    ACR_GEN1_OWPN_GUN,          /* bursts of 3 */
    ACR_GEN1_OWPN_MG,           /* long bursts, short reach */
    ACR_GEN1_OWPN_CANNON,       /* one slow heavy shot, long reach */
    ACR_GEN1_OWPN_MISSILE,      /* volleys of 2 seeking missiles */
    ACR_GEN1_OWPN_ENERGY,       /* bursts of energy shots */
    ACR_GEN1_OWPN_GUN_MISSILE,  /* the gun, and a missile pair every few bursts */
    ACR_GEN1_OWPN_MELEE,        /* a strike from close up */
    ACR_GEN1_OWPNS
};

typedef struct acr_gen1_roster_row {
    uint8_t     map, type;      /* where its disc places it: map (0-19, 50-66, 101-160), object type */
    uint8_t     unit;           /* its UNN number with all three discs imported (for the roster page) */
    uint8_t     cls, weapon;    /* ACR_GEN1_OURS_*, ACR_GEN1_OWPN_* */
    const char *name;
} acr_gen1_roster_row;

extern const acr_gen1_roster_row acr_gen1_roster_rows[];
extern const int acr_gen1_roster_count;

/* The row for a unit its disc placed on `map` with object type `type`;
 * NULL when the roster has none. */
const acr_gen1_roster_row *acr_gen1_roster_find(int map, int type);

/* 1 when the roster has units placed on `map`. */
int acr_gen1_roster_map_known(int map);

/* Reads a unit id as mission files write it, "50:3" (map:type). 1 on success. */
int acr_gen1_roster_parse_id(const char *s, int *map, int *type);

#endif
