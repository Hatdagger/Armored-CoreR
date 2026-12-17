/* The Community Arena (owner, 2026-12-01; docs/BUILDS.md): players' shared
 * builds as arena opponents. No OS calls.
 *
 *  - The list is the relay's newest uploads. Each update ships one (fetched
 *    when it is built), and opening COMMUNITY ARENA fetches the current one
 *    (GET /v1/community, kept on the PC: src/platform/sdl3/arena.c), so the
 *    owner's take-downs reach every game (docs/MODERATION.md). Since step 4
 *    of AI pilot training (2026-12-03) only AI pilot entries come in (one
 *    per player, submitted from GARAGE > AI PILOT); shared builds already in
 *    the list stay until their player submits an entry or re-uploads that
 *    build, or the owner takes them down. Newest first, at most 100.
 *  - Sub-arena style: unranked, any entry in any order, rematches any time.
 *  - Checks: every part must be in this import's part tables and the build
 *    must pass the VS START check; entries that fail are left out (an update
 *    from a newer build of the game may name parts an older disc import
 *    lacks). Names are cleaned as the save's are (acr_gen1_builds_read).
 *  - The pilot: the older hard AI (ACR UTILITY, owner 2026-12-01) with the
 *    balanced sliders, flying the uploaded parts, whatever SETTINGS > AI
 *    picks for the disc opponents. An AI pilot entry (ACRARENA, below) is
 *    flown by the player's own trained pilot instead (2026-12-03).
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
 *     #rank K7QX-M2PD 1 5 0 1        (code, rank, wins, losses, draws)
 *     #bout K7QX-M2PD Q2WE-RT45 3 1 0  (live rankings, 2026-12-16: a fight the
 *                                       ACR Ranker fought lately, newest first:
 *                                       code a, code b, rounds a won, b won, drawn) */
#ifndef ACR_GEN1_COMMUNITY_H
#define ACR_GEN1_COMMUNITY_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_garage.h"
#include "acr_gen1_pilot.h"
#include "acr_gen1_profile.h"
#include "acr_gen1_rogue.h"

#define ACR_GEN1_COMMUNITY_MAX  100
#define ACR_GEN1_COMMUNITY_CODE 10     /* "K7QX-M2PD" + 0 */
#define ACR_GEN1_ARENA_STAGES 32       /* an AI pilot entry's stage ids listed at most (the relay refuses more) */
#define ACR_GEN1_ARENA_STAGE_MAX 99    /* the highest stage id taken */

typedef struct acr_gen1_community_entry {
    char code[ACR_GEN1_COMMUNITY_CODE];
    acr_gen1_saved_build b;
    /* An AI pilot entry (ACRARENA, below): the player's trained pilot and
     * how many fights it was trained on. pilot.present 0: an older shared
     * build, flown by the balanced pilot as before. */
    acr_gen1_pilot pilot;
    uint16_t fights;
    uint8_t  ai_entry;          /* 1: came as an ACRARENA entry (no share code to show) */
    /* Its written profile (step 4): the picked phrase numbers, checked
     * against the pilot when read (acr_gen1_profile_check); n 0: none (an
     * entry from before the phrase lists, or picks this game doesn't take). */
    acr_gen1_profile_pick profile;
    /* The stages its pilot has fight data for (2026-12-05): a challenge
     * offers only these. nstage 0: any stage (an older entry, or a pilot
     * trained before stages were recorded). */
    uint8_t nstage;
    uint8_t stage[ACR_GEN1_ARENA_STAGES];
    /* A fingerprint of the entry's text: the ranker re-fights a build whose
     * entry changed under the same code (a re-submission). */
    uint32_t fp;
    /* Its place in the community rankings (docs/RANKINGS.md), from the
     * list's "#rank CODE RANK WINS LOSSES DRAWS" lines; rank 0 = not ranked
     * yet (NEW). */
    uint16_t rank, wins, losses, draws;
    /* Ghost pilots (2026-12-16): the player's own emblem picture, when the
     * entry came with one: the relay lists its check (acr_emblem_wire_check
     * of the packed bytes, never 0) and serves the picture by the entry's
     * code (GET /v1/emblems/<code>). 0: none (the emblem goes by name, as
     * b.emblem). */
    uint32_t emblem_pic;
} acr_gen1_community_entry;

/* A fight the ACR Ranker fought lately (live rankings, 2026-12-16;
 * docs/RANKINGS.md): both builds are in the list. */
#define ACR_GEN1_COMMUNITY_BOUTS 12
typedef struct acr_gen1_community_bout {
    char a[ACR_GEN1_COMMUNITY_CODE], b[ACR_GEN1_COMMUNITY_CODE];
    uint8_t wins_a, wins_b, draws;
} acr_gen1_community_bout;

typedef struct acr_gen1_community {
    int count;
    int dropped;    /* entries read but left out (failed the checks, or past 100) */
    int ranked;     /* entries with a rank */
    char ranked_at[32];   /* when the ranks were made ("#ranked <ISO time>"), "" none */
    int nbout;            /* the latest fights ("#bout" lines), newest first */
    acr_gen1_community_bout bout[ACR_GEN1_COMMUNITY_BOUTS];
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
/* The entry with this code, or -1. */
int acr_gen1_community_find(const acr_gen1_community *s, const char *code);

/* Entry i as an arena opponent: parts, options (SP-MODERN off: the AI
 * flies original controls), the core's paint as its 4 colours, names, the
 * hard (utility) brain. `about`: an AI pilot entry's written profile
 * (acr_gen1_profile.h), else a plain line. No share codes in the arena
 * (owner, 2026-12-03): a build's code is the player's to give out. */
void acr_gen1_community_foe(const acr_gen1_community *s, int i, acr_gen1_rogue_foe *out);

/* ---- the Community Arena entry (AI pilot training, 2026-12-03) ----
 *
 * What GARAGE > AI PILOT > SUBMIT sends (docs/AI-PILOT.md): a build, the
 * player's trained pilot, the picked lines of its written profile (phrase
 * numbers, acr_gen1_profile.h) and how many fights trained it. One per
 * player on the relay; a new one replaces the old. Separate from a build's
 * share code (ACRBUILD), which no longer puts anything in the arena
 * (step 4, 2026-12-03).
 *
 *     ACRARENA 1
 *     player = "<16 hex>"
 *     pilot_format = 1        (ACR_GEN1_PILOT_FORMAT)
 *     phrase_format = 1       (ACR_GEN1_PROFILE_FORMAT; 0: from before the lists)
 *     rules = 35              (ACR_REPLAY_RULES of the game that made it)
 *     fights = 12             (the relay refuses under 10)
 *     phrases = [4, 25, 46]   (picked phrase numbers, the style line first)
 *     stages = [27, 74]       (2026-12-05, optional: the stage ids the pilot has
 *                              fight data for; a challenge offers only these.
 *                              Missing or empty: any stage. Older games skip it.)
 *     emblem_picture = "RVcB..."   (2026-12-16, optional, upload only: the
 *                              player's own emblem picture, packed as
 *                              src/net/acr_emblem_wire.h, base64. The relay
 *                              keeps it apart and lists the entry with
 *                              emblem_pic = "1a2b3c4d" (its check) in its
 *                              place. Never a disc emblem: those go by name.)
 *     [pilot]
 *     format = 1
 *     react_ms = ...          (acr_gen1_pilot_write)
 *     ACRBUILD 1
 *     [build]
 *     ...                     (acr_gen1_build_share_write, no player line)
 *
 * Games from before AI pilots read only the ACRBUILD part, so they still
 * show the entry, flown by the balanced pilot. */
#define ACR_GEN1_ARENA_ENTRY_FORMAT 1
#define ACR_GEN1_ARENA_PHRASE_FORMAT ACR_GEN1_PROFILE_FORMAT
#define ACR_GEN1_ARENA_PHRASES ACR_GEN1_PROFILE_MAX
#define ACR_GEN1_ARENA_MIN_FIGHTS 10

typedef struct acr_gen1_arena_entry {
    acr_gen1_saved_build b;
    acr_gen1_pilot pilot;
    uint16_t fights;
    int      rules;
    uint8_t  phrase_format;
    uint8_t  phrases;                          /* picked lines (acr_gen1_profile_samples) */
    uint16_t phrase[ACR_GEN1_ARENA_PHRASES];
    uint8_t  nstage;                           /* 0: any stage */
    uint8_t  stage[ACR_GEN1_ARENA_STAGES];
    /* Ghost pilots (2026-12-16): written as emblem_picture (base64 of the
     * packed picture, NULL / "" none); read back from a list's
     * emblem_pic = "<8 hex>" (0 none). */
    const char *emblem_b64;
    uint32_t emblem_pic;
} acr_gen1_arena_entry;

/* 1 when an entry with this stage list may be fought on stage `id`
 * (an empty list allows any). */
int acr_gen1_arena_stage_ok(const uint8_t *stage, int nstage, int id);

size_t acr_gen1_arena_entry_write(const acr_gen1_arena_entry *e, const char *player, char *buf, size_t size);
/* 1 = read: an ACRARENA 1 file with a pilot of a format this game knows
 * and a build. */
int    acr_gen1_arena_entry_read(const char *text, acr_gen1_arena_entry *out);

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
