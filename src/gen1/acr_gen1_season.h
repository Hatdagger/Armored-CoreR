/* Arena seasons (2026-12-17; docs/SEASONS.md): every calendar month (UTC) is
 * a season of the Community Arena, ACR ARENA and ACR DEEP LEAGUE.
 *
 *  - During a season the game keeps your season record per arena: ACR ARENA's
 *    and DEEP LEAGUE's best rank reached and wins, the Community Arena's
 *    distinct builds beaten.
 *  - The first win of a season over an ACR ARENA / DEEP LEAGUE AC that was
 *    already beaten (its prize paid in an earlier season) pays a season
 *    purse: a quarter of its prize.
 *  - When a new month starts, the last season closes: each arena's finish is
 *    a tier (CONTENDER .. CHAMPION / LEGEND) with a credit prize; CLASS C /
 *    BRONZE and up also give a title, CLASS B / SILVER and up a season
 *    emblem too. One of your ACs at #1-#3 of the Community Arena rankings
 *    at the close adds TOP RAVEN. Then ACR ARENA and DEEP LEAGUE start
 *    again: you back at the bottom, the ACs in their roster order (their
 *    DEFEATED marks, won emblems and your all-time best stay).
 *  - Master of Arena's, Project Phantasma's and AC2's ladders are never
 *    touched (story ladders).
 *
 * No OS calls: the platform passes the date (season key YYYYMM) and pays
 * the credits. The state lives in the arena save (acr_gen1_arena.season),
 * written into its head as season_* keys, which older builds ignore. */
#ifndef ACR_GEN1_SEASON_H
#define ACR_GEN1_SEASON_H

#include <stddef.h>
#include <stdint.h>

struct acr_gen1_arena;

/* The season arenas (index into the season record), and TOP RAVEN (an award only). */
enum { ACR_GEN1_SEASON_COMM = 0, ACR_GEN1_SEASON_ACR, ACR_GEN1_SEASON_DEEP, ACR_GEN1_SEASON_ARENAS,
       ACR_GEN1_SEASON_TOP = ACR_GEN1_SEASON_ARENAS };
#define ACR_GEN1_SEASON_PLACES   50
#define ACR_GEN1_SEASON_COMM_MAX 128   /* distinct Community Arena builds beaten in a season */
#define ACR_GEN1_SEASON_LOG      24    /* awards kept (the oldest goes) */
#define ACR_GEN1_SEASON_TIERS    6     /* 0 none, 1 CONTENDER .. 5 CHAMPION / LEGEND */
#define ACR_GEN1_SEASON_PURSE_PCT 25   /* season purse: % of an already-paid AC's prize */

typedef struct acr_gen1_season_award {
    uint32_t key;     /* YYYYMM of the season */
    uint8_t  arena;   /* ACR_GEN1_SEASON_COMM / ACR / DEEP / TOP */
    uint8_t  tier;    /* 1..5 */
    uint8_t  place;   /* best rank (ACR, DEEP, TOP) or builds beaten (COMM, capped 255) */
} acr_gen1_season_award;

typedef struct acr_gen1_season {
    uint32_t key;                                            /* YYYYMM; 0 = not started yet */
    uint8_t  best[ACR_GEN1_SEASON_ARENAS];                   /* ACR / DEEP: best rank this season, 0 none */
    uint16_t wins[ACR_GEN1_SEASON_ARENAS];                   /* wins this season */
    uint8_t  first[ACR_GEN1_SEASON_ARENAS][ACR_GEN1_SEASON_PLACES];   /* ACR / DEEP: disc rank beaten this season */
    uint32_t comm[ACR_GEN1_SEASON_COMM_MAX];                 /* COMM: hashes of the builds beaten this season */
    uint8_t  ncomm;
    acr_gen1_season_award log[ACR_GEN1_SEASON_LOG];          /* oldest first */
    uint8_t  nlog;
} acr_gen1_season;

/* What a season's close gave (acr_gen1_season_roll). */
typedef struct acr_gen1_season_close {
    uint32_t old_key, new_key;
    acr_gen1_season_award award[ACR_GEN1_SEASON_ARENAS + 1];
    int      awards;
    uint32_t credits;          /* all prizes together */
    int      reset_mask;       /* 1 << ACR / DEEP: that ladder started again */
    uint16_t wins[ACR_GEN1_SEASON_ARENAS];
    uint8_t  best[ACR_GEN1_SEASON_ARENAS];
} acr_gen1_season_close;

uint32_t acr_gen1_season_key(int year, int month);
/* "DEC 2026" */
void acr_gen1_season_name(uint32_t key, char *out, size_t size);
/* The arena's name in season texts: COMMUNITY ARENA, ACR ARENA, DEEP LEAGUE, TOP RAVEN. */
const char *acr_gen1_season_arena_name(int arena);
/* The game's arena number (ACR_GEN1_ARENA_ACR / ACR2) for a season arena, -1 for COMM / TOP. */
int acr_gen1_season_ladder(int arena);

/* The tier the record earns now (0 none). */
int acr_gen1_season_tier(const acr_gen1_season *s, int arena);
/* The tier's name (CONTENDER, CLASS C, ..., CHAMPION; BRONZE .. LEGEND in the Community Arena). */
const char *acr_gen1_season_tier_name(int arena, int tier);
/* What it pays at the close, credits. TOP: tier 5 = #1, 3 = #2-3. */
uint32_t acr_gen1_season_prize(int arena, int tier);
/* The next tier's need in words ("REACH RANK 14", "BEAT 6 BUILDS"), "" at the top. */
void acr_gen1_season_next(const acr_gen1_season *s, int arena, char *out, size_t size);
/* An award's title ("DEC 2026 ACR ARENA CHAMPION"), "" when the tier gives none (below 2). */
void acr_gen1_season_title(const acr_gen1_season_award *a, char *out, size_t size);
/* An award's emblem: 1 when it gives one (tier 3+). id: "z:YYYYMM:A:T" (EMBLEM_ID_MAX fits). */
int acr_gen1_season_emblem_id(const acr_gen1_season_award *a, char *out, size_t size);
/* An emblem id's picture spec for emblem.c's drawn emblems ("shield chevron crown R,G,B ..."), 0 if not one. */
int acr_gen1_season_emblem_spec(const char *id, char *out, size_t size);

/* A won ACR ARENA / DEEP LEAGUE fight, booked after acr_gen1_arena_result:
 * arena ACR / DEEP, the beaten AC's disc rank, your rank now, its prize and
 * the money that fight paid already (first win ever). Returns the season
 * purse to pay on top (0 none). */
uint32_t acr_gen1_season_win(acr_gen1_season *s, int arena, int disc_rank, int new_rank, uint32_t prize,
                             uint32_t paid);
/* A won Community Arena fight against build `code`: 1 = a new build this season. */
int acr_gen1_season_comm_win(acr_gen1_season *s, const char *code);

/* The season check, at start, after a load and now and then: `now` is this
 * month's key. First time (key 0): starts the season (your ranks now count
 * as this season's best), 0. Same month: 0. A new month: closes the old
 * season (awards into the log, *out filled), resets ACR ARENA and DEEP
 * LEAGUE, starts the new one, 1. my_comm_rank: your best AC's place in the
 * Community Arena rankings now (0 none) for TOP RAVEN. The caller pays
 * out->credits, saves and tells the player. */
int acr_gen1_season_roll(struct acr_gen1_arena *a, uint32_t now, int my_comm_rank, acr_gen1_season_close *out);

/* Save text (the arena file's head): season_* lines. Read takes [text, end). */
size_t acr_gen1_season_write(const acr_gen1_season *s, char *buf, size_t size);
void acr_gen1_season_read(acr_gen1_season *s, const char *text, const char *end);

#endif
