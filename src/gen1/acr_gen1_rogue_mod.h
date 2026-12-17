/* Rogue Arena variety (2026-12-16): fight conditions, elite and champion
 * rivals, the run summary and personal bests. No OS calls.
 *
 * Fight conditions: from the 6th fight on, about one fight in three has a
 * condition that holds for both sides (LOW GRAVITY, DENSE FOG, AMMO
 * SHORTAGE, OVERCHARGE, HEAVY ARMOR, GLASS ARMOR). Drawn from the run's
 * seed and the rung, so a ladder always has the same ones (a Retry meets
 * them again, the LADDER screen can show them). Elite and champion rungs
 * never have one.
 *
 * Elite rivals: the rungs at ranks 45, 35, 25, 15 and 5 (a ladder of 50;
 * every slots / 5 ranks, half-way between the bonus rounds). The rival
 * gets more AP, Human PLUS and a sharper pilot; beating one pays
 * ACR_GEN1_ROGUE_ELITE_P extra P. The rank 1 rival is the CHAMPION:
 * the most AP, full Human PLUS.
 *
 * Solo runs only (co-op ladders keep the plain rules). */
#ifndef ACR_GEN1_ROGUE_MOD_H
#define ACR_GEN1_ROGUE_MOD_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_sim.h"

enum {
    ACR_GEN1_COND_NONE = 0,
    ACR_GEN1_COND_LOW_GRAVITY,    /* gravity and fall speed 45%: long, floaty jumps */
    ACR_GEN1_COND_FOG,            /* dense fog: rivals fade out at range (drawing only) */
    ACR_GEN1_COND_AMMO,           /* ammunition halved (at least 1), blades untouched */
    ACR_GEN1_COND_OVERCHARGE,     /* energy recharge +60% */
    ACR_GEN1_COND_HEAVY_ARMOR,    /* AP +60%: a long fight */
    ACR_GEN1_COND_GLASS,          /* AP -40%: a short, sharp fight */
    ACR_GEN1_COND_COUNT
};

const char *acr_gen1_rogue_cond_name(int cond);
const char *acr_gen1_rogue_cond_about(int cond);

/* The fight number (1-based) from which conditions can come. */
#define ACR_GEN1_ROGUE_COND_FROM 6
/* The condition of the fight on rung `rung` (1 = the first opponent) of a
 * solo ladder of `slots` drawn from `seed`; NONE for most. */
int acr_gen1_rogue_cond_at(uint64_t seed, int slots, int rung);

/* Elite and champion rungs. */
enum { ACR_GEN1_RIVAL_PLAIN = 0, ACR_GEN1_RIVAL_ELITE, ACR_GEN1_RIVAL_CHAMPION };
#define ACR_GEN1_ROGUE_ELITE_P 2
int acr_gen1_rogue_rival_at(int slots, int rung);
const char *acr_gen1_rogue_rival_name(int rival);   /* "", "ELITE", "CHAMPION" */

/* Before the fight, on freshly loaded data (as acr_gen1_boon_def /
 * _weapon): every AC's def and weapons under the condition. */
void acr_gen1_rogue_cond_def(acr_gen1_ac_def *def, int cond);
void acr_gen1_rogue_cond_weapon(acr_gen1_weapon *w, int cond);
/* AP as % of the AC's own: the condition's (both sides), and for the
 * opponent the elite / champion boost on top. */
int acr_gen1_rogue_ap_pct(int cond, int rival, int is_rival);
/* The rival's Human PLUS level and pilot skill after the boost. */
uint8_t acr_gen1_rogue_rival_plus(int rival, uint8_t plus);
uint8_t acr_gen1_rogue_rival_skill(int rival, uint8_t skill);

/* ---- personal bests (one file per save, beside its run) ---- */
typedef struct acr_gen1_rogue_bests {
    uint16_t runs;            /* attempts that ended (lost or cleared) */
    uint16_t clears;          /* arenas cleared */
    uint8_t  best_rank;       /* the highest rank reached (1 = the top), 0 = none yet */
    uint16_t total_wins;      /* ladder wins over every attempt */
    uint16_t most_p;          /* P earned in one attempt */
    uint16_t elites;          /* elite and champion rivals beaten, all attempts */
    uint16_t cond_wins;       /* fights won under a condition, all attempts */
    uint8_t  most_upgrades;   /* bonus round upgrades held at once in one attempt */
    uint8_t  fewest_attempts; /* attempts a clear took (1 = first try), 0 = none */
} acr_gen1_rogue_bests;

/* What an attempt did, for the summary and the bests. */
typedef struct acr_gen1_rogue_tally {
    int slots;                /* the ladder's size */
    int wins;                 /* ladder wins this attempt */
    int cleared;
    int attempt;              /* 0 = the first of this arena */
    int points, spent;        /* P earned / spent */
    int elites;               /* elite / champion rivals beaten */
    int cond_wins;            /* fights won under a condition */
    int upgrades;             /* bonus round upgrades held */
} acr_gen1_rogue_tally;

/* Records broken, as bits. */
enum {
    ACR_GEN1_BEST_RANK = 0x01, ACR_GEN1_BEST_P = 0x02, ACR_GEN1_BEST_UPGRADES = 0x04,
    ACR_GEN1_BEST_FIRST_CLEAR = 0x08, ACR_GEN1_BEST_FEWEST = 0x10
};
/* An attempt ended: adds it in and returns the records it broke. */
unsigned acr_gen1_rogue_bests_add(acr_gen1_rogue_bests *b, const acr_gen1_rogue_tally *t);
size_t acr_gen1_rogue_bests_write(const acr_gen1_rogue_bests *b, char *buf, size_t size);
/* Missing keys stay 0. 1 = it looked like a bests file. */
int acr_gen1_rogue_bests_read(acr_gen1_rogue_bests *b, const char *text);

#endif
