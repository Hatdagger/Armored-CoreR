/* Live rankings news (owner's ask via the coordinator, 2026-12-16;
 * docs/RANKINGS.md "Live rankings"): what changed in the Community Arena's
 * rankings since this PC last looked, as a COMMUNITY ARENA mail. No OS calls.
 *
 *  - The game keeps the ranks it last saw (a "snapshot": the list's
 *    "#ranked" time and each build's rank) and the codes of this PC's own
 *    entries ("mine": from the relay's answer to a submit, or asked for by
 *    the player id at start-up).
 *  - When a list arrives with ranks that differ from the snapshot, a notice
 *    is written: your entries first ("SALT IN BRUNO'S HOPE TOOK YOUR #3 SPOT"),
 *    then the top 3, the builds on the move, and the ACR Ranker's latest
 *    fights ("#bout" lines). The same ranks again (the ranker ran with
 *    nothing new) write nothing.
 *  - about_you: one of your entries moved or got its first rank (the NEW
 *    MAIL notice pops up; else MAIL only glows). */
#ifndef ACR_GEN1_RANK_NEWS_H
#define ACR_GEN1_RANK_NEWS_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_community.h"

typedef struct acr_gen1_rank_snap {
    char at[32];          /* the list's "#ranked" time; "" = never looked */
    int n;
    char code[ACR_GEN1_COMMUNITY_MAX][ACR_GEN1_COMMUNITY_CODE];
    uint16_t rank[ACR_GEN1_COMMUNITY_MAX];
} acr_gen1_rank_snap;

/* The ranked builds of a list (unranked ones are left out). */
void   acr_gen1_rank_snap_take(acr_gen1_rank_snap *s, const acr_gen1_community *c);
/* The file: the time on the first line, then "CODE RANK" a line. */
size_t acr_gen1_rank_snap_write(const acr_gen1_rank_snap *s, char *buf, size_t size);
void   acr_gen1_rank_snap_read(acr_gen1_rank_snap *s, const char *text);
/* A code's rank in the snapshot, 0 = not there. */
int    acr_gen1_rank_snap_rank(const acr_gen1_rank_snap *s, const char *code);

#define ACR_GEN1_RANK_MINE 8   /* own entries remembered (one per save that submitted) */
typedef struct acr_gen1_rank_mine {
    int n;
    char code[ACR_GEN1_RANK_MINE][ACR_GEN1_COMMUNITY_CODE];
} acr_gen1_rank_mine;
/* Adds a code ("k7qx-m2pd" or "K7QXM2PD" are taken too); 1 = it was new. */
int    acr_gen1_rank_mine_add(acr_gen1_rank_mine *m, const char *code);
int    acr_gen1_rank_mine_has(const acr_gen1_rank_mine *m, const char *code);
size_t acr_gen1_rank_mine_write(const acr_gen1_rank_mine *m, char *buf, size_t size);
void   acr_gen1_rank_mine_read(acr_gen1_rank_mine *m, const char *text);

typedef struct acr_gen1_rank_news {
    int about_you;        /* one of your entries moved, or got its first rank */
    char subject[32];     /* fits after the date on the thread's heading line */
    char body[2000];      /* capitals (the HUD font), '\n' between lines */
} acr_gen1_rank_news;

/* 1 = a notice to post. `old` empty (never looked): "RANKINGS ARE LIVE"
 * with the top 3 and your place. 0 when the list has no ranks, or its
 * ranks are the snapshot's. */
int acr_gen1_rank_news_make(const acr_gen1_rank_snap *old, const acr_gen1_community *now,
                            const acr_gen1_rank_mine *mine, acr_gen1_rank_news *out);

#endif
