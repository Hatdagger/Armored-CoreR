/* Community rankings (owner, 2026-12-03; docs/RANKINGS.md): the standings
 * of the Community Arena's builds from AI-against-AI fights. No OS calls.
 *
 *  - Every build fights every other once (a round robin), best of 5, on one
 *    stage (Green Silo), both flown by the community pilot. The game runs
 *    the fights (--rank-fight / --rank-pairs, one RANK line each).
 *  - A fight's result never changes while the rules, the stage and the
 *    rounds stay the same (the fights are deterministic and don't depend on
 *    which way round a pair is listed), so results are kept in a file and
 *    only pairs with no result are fought. A new build needs one fight
 *    against each of the others; changed rules start the file afresh.
 *  - Standings: points (a fight won 2, drawn 1), then rounds won minus
 *    rounds lost, then AP left over all rounds, then the code (so the order
 *    is always the same). Rows that tie on all but the code share a rank. */
#ifndef ACR_GEN1_RANK_H
#define ACR_GEN1_RANK_H

#include <stddef.h>
#include <stdint.h>

#define ACR_GEN1_RANK_CODE    16
#define ACR_GEN1_RANK_BUILDS  100                          /* as the Community Arena list */
#define ACR_GEN1_RANK_RESULTS (ACR_GEN1_RANK_BUILDS * (ACR_GEN1_RANK_BUILDS - 1) / 2)

/* What the results were fought under: a file made under another key is
 * thrown away. */
typedef struct acr_gen1_rank_key {
    int rules;      /* ACR_REPLAY_RULES */
    int stage;      /* 27 = Green Silo */
    int rounds;     /* best of */
    int pick;       /* 0: every fight on `stage`; 1: a stage both pilots know, `stage` first (owner, 2026-12-06) */
} acr_gen1_rank_key;

/* One fight, stored with a before b (codes compared without case). */
typedef struct acr_gen1_rank_result {
    char a[ACR_GEN1_RANK_CODE], b[ACR_GEN1_RANK_CODE];
    uint8_t wins_a, wins_b, draws;
    uint16_t ap_a, ap_b;            /* AP % left, summed over the rounds */
} acr_gen1_rank_result;

typedef struct acr_gen1_rank_cache {
    acr_gen1_rank_key key;
    int count;
    acr_gen1_rank_result r[ACR_GEN1_RANK_RESULTS];
} acr_gen1_rank_cache;

/* A RANK line from the game ("RANK a=X b=Y wins=2:1 draws=0 ap=120:40 ...")
 * into `out`, put in a-before-b order. 1 = read. */
int acr_gen1_rank_parse_line(const char *line, acr_gen1_rank_result *out);

/* Adds a fight (replacing the same pair's). 0: the file is full. */
int acr_gen1_rank_add(acr_gen1_rank_cache *c, const acr_gen1_rank_result *r);

/* The result of x against y (either order), or NULL. */
const acr_gen1_rank_result *acr_gen1_rank_find(const acr_gen1_rank_cache *c, const char *x, const char *y);

/* The file. Reading starts `c` afresh with `key`; lines from a file whose
 * key differs are dropped. Returns the results kept. */
int    acr_gen1_rank_cache_read(acr_gen1_rank_cache *c, const char *text, const acr_gen1_rank_key *key);
size_t acr_gen1_rank_cache_write(const acr_gen1_rank_cache *c, char *buf, size_t size);

/* Keeps only fights between builds still in `codes` (taken-down or dropped
 * builds leave). */
void acr_gen1_rank_prune(acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n);

/* Re-submissions (2026-12-03): an entry can change under the same code (a
 * player's new AI pilot entry replaces the old one and keeps its code).
 * The ranker keeps each code's fingerprint (the entry's text) in a file of
 * "CODE HEX" lines; a code whose fingerprint changed loses its results and
 * is fought again. acr_gen1_rank_changed: 1 if `code` is in `old_list`
 * with another fingerprint (not there: 0). */
void   acr_gen1_rank_forget(acr_gen1_rank_cache *c, const char *code);
int    acr_gen1_rank_changed(const char *old_list, const char *code, uint32_t fp);
size_t acr_gen1_rank_fps_write(const char (*codes)[ACR_GEN1_RANK_CODE], const uint32_t *fps, int n, char *buf, size_t size);

/* The pairs among `codes` with no result yet, a before b, at most `max`.
 * Returns how many. */
int acr_gen1_rank_missing(const acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n,
                          char (*pairs)[2][ACR_GEN1_RANK_CODE], int max);

typedef struct acr_gen1_rank_row {
    int rank;                       /* 1 = the top; ties share */
    char code[ACR_GEN1_RANK_CODE];
    int fights, wins, losses, draws;
    int points;                     /* 2 a win, 1 a draw */
    int round_diff;                 /* rounds won - rounds lost */
    int ap;                         /* AP % left, summed over every round fought */
    int unrated;                    /* 1: some of its fights have no result yet */
} acr_gen1_rank_row;

/* The standings of `codes` (n rows, best first). */
void acr_gen1_rank_table(const acr_gen1_rank_cache *c, const char (*codes)[ACR_GEN1_RANK_CODE], int n,
                         acr_gen1_rank_row *rows);

/* The ranks for the relay / the game: "CODE RANK" a line, best first.
 * Unrated builds are left out (the game shows them as NEW). */
size_t acr_gen1_rank_ranks_write(const acr_gen1_rank_row *rows, int n, char *buf, size_t size);

/* The stage a pair fights on (owner, 2026-12-06): an AI pilot entry lists
 * the stages it has fight data for (`a` / `b`, none = any stage). `deflt`
 * (Green Silo) when both know it; else the lowest stage id both know that
 * `have` says this import has (have NULL: all; ids 0-99); else `deflt`. */
int acr_gen1_rank_pair_stage(const uint8_t *a, int na, const uint8_t *b, int nb, int deflt,
                             const uint8_t *have);

#endif
