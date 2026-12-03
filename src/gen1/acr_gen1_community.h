/* The Community Arena (owner, 2026-12-01; docs/BUILDS.md): players' shared
 * builds as arena opponents. No OS calls.
 *
 *  - The list is the relay's newest uploads. Each update ships one (fetched
 *    when it is built), and opening COMMUNITY ARENA fetches the current one
 *    (GET /v1/community, kept on the PC: src/platform/sdl3/arena.c), so the
 *    owner's take-downs reach every game (docs/MODERATION.md). The relay already applies the
 *    duplicate rule (same player + same build id: the newer upload replaces
 *    the older one), so the list is one entry per player + build, newest
 *    first, at most 100: when a new one comes in the oldest drops off.
 *  - Sub-arena style: unranked, any entry in any order, rematches any time.
 *  - Checks: every part must be in this import's part tables and the build
 *    must pass the VS START check; entries that fail are left out (an update
 *    from a newer build of the game may name parts an older disc import
 *    lacks). Names are cleaned as the save's are (acr_gen1_builds_read).
 *  - The pilot: the older hard AI (ACR UTILITY, owner 2026-12-01) with the
 *    balanced sliders, flying the uploaded parts, whatever SETTINGS > AI
 *    picks for the disc opponents.
 *  - Netplay: nothing new. Entries are part numbers and names only, never
 *    disc data (rule of 2026-11-30).
 *  - Prizes: none (no money, no parts). Wins are kept per entry (by its
 *    share code) so the list can show which ones you've beaten.
 *
 * List text (the relay's answer; the update build drops the player lines):
 *     code=K7QX-M2PD
 *     ACRBUILD 1
 *     [build]
 *     id = ...
 *     ...
 *     %%
 *     code=...
 * Lines starting with '#' before the first entry are comments, except the
 * rankings' (docs/RANKINGS.md), which the relay puts first:
 *     #ranked 2026-12-03T17:40:00.000Z
 *     #rank K7QX-M2PD 1 5 0 1        (code, rank, wins, losses, draws) */
#ifndef ACR_GEN1_COMMUNITY_H
#define ACR_GEN1_COMMUNITY_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_garage.h"
#include "acr_gen1_rogue.h"

#define ACR_GEN1_COMMUNITY_MAX  100
#define ACR_GEN1_COMMUNITY_CODE 10     /* "K7QX-M2PD" + 0 */

typedef struct acr_gen1_community_entry {
    char code[ACR_GEN1_COMMUNITY_CODE];
    acr_gen1_saved_build b;
    /* Its place in the community rankings (docs/RANKINGS.md), from the
     * list's "#rank CODE RANK WINS LOSSES DRAWS" lines; rank 0 = not ranked
     * yet (NEW). */
    uint16_t rank, wins, losses, draws;
} acr_gen1_community_entry;

typedef struct acr_gen1_community {
    int count;
    int dropped;    /* entries read but left out (failed the checks, or past 100) */
    int ranked;     /* entries with a rank */
    char ranked_at[32];   /* when the ranks were made ("#ranked <ISO time>"), "" none */
    acr_gen1_community_entry e[ACR_GEN1_COMMUNITY_MAX];
    /* The first few left out, for the log: code and why (ACR_GEN1_COMMUNITY_*;
     * 8 = unreadable, 16 = past 100). */
#define ACR_GEN1_COMMUNITY_LOG 16
    int logged;
    char log_code[ACR_GEN1_COMMUNITY_LOG][ACR_GEN1_COMMUNITY_CODE];
    unsigned log_why[ACR_GEN1_COMMUNITY_LOG];
} acr_gen1_community;

/* Why an entry is left out (0 = fine). */
enum {
    ACR_GEN1_COMMUNITY_OK = 0,
    ACR_GEN1_COMMUNITY_NO_PART = 1,     /* a part this import doesn't have */
    ACR_GEN1_COMMUNITY_ILLEGAL = 2,     /* fails the VS START check */
    ACR_GEN1_COMMUNITY_OPTIONS = 4,     /* options it can't fit (unknown, or more than the core's slots) */
    ACR_GEN1_COMMUNITY_UNREADABLE = 8,  /* not a build file, or too big */
    ACR_GEN1_COMMUNITY_FULL = 16        /* past the first 100 */
};
unsigned acr_gen1_community_check(const acr_gen1_saved_build *b, const acr_gen1_catalog *c);

/* Reads the list. `c` (may be NULL: no checks) is this import's catalogue.
 * Entries with a repeated code are read once. Returns the count kept. */
int acr_gen1_community_read(acr_gen1_community *out, const char *text, const acr_gen1_catalog *c);

/* Entry i as an arena opponent: parts, options (SP-MODERN off: the AI
 * flies original controls), the core's paint as its 4 colours, names, the
 * hard (utility) brain. `about` gets a line with its share code. */
void acr_gen1_community_foe(const acr_gen1_community *s, int i, acr_gen1_rogue_foe *out);

/* ---- your record (community.toml) ---- */
#define ACR_GEN1_COMMUNITY_BEATEN 200
typedef struct acr_gen1_community_record {
    uint16_t challenges, wins, losses;
    int beaten;                               /* codes in `code` */
    char code[ACR_GEN1_COMMUNITY_BEATEN][ACR_GEN1_COMMUNITY_CODE];
} acr_gen1_community_record;

int  acr_gen1_community_beaten(const acr_gen1_community_record *r, const char *code);
/* Books a fight against `code`: won = 1 or 0 (a draw is a loss). */
void acr_gen1_community_book(acr_gen1_community_record *r, const char *code, int won);
/* Keeps only the codes still in the list (so the file stays small). */
void acr_gen1_community_prune(acr_gen1_community_record *r, const acr_gen1_community *s);
size_t acr_gen1_community_write(const acr_gen1_community_record *r, char *buf, size_t size);
/* 1 = read (a missing or empty file is a fresh record: 0, r zeroed). */
int  acr_gen1_community_record_read(acr_gen1_community_record *r, const char *text);

#endif
