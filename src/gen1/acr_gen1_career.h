/* The pilot career (2026-12-17, docs/CAREER.md): the player's lifetime
 * record across missions, the Arena and the Rogue Arena, a log of the
 * latest sorties, and TITLES earned from that record ("DESERT FOX").
 *
 * No OS calls here: the hub page and its file are
 * src/platform/sdl3/career.c. The record is kept as text (career.txt in the
 * progress folder), so NEW GAME, SAVE and LOAD don't touch it: it is the
 * pilot's whole life on this device, not one save's.
 *
 * Titles are only for show (no parts, no pay, no unlocks). Their numbers are
 * kept in the file (the worn title, the ones already announced), so a title
 * is never renumbered: new ones go on the end of the table. */
#ifndef ACR_GEN1_CAREER_H
#define ACR_GEN1_CAREER_H

#include <stddef.h>
#include <stdint.h>

#define ACR_CAREER_LOG    40   /* sorties kept in the log (oldest drop off) */
#define ACR_CAREER_WHAT   28   /* a log line's mission or opponent name */
#define ACR_CAREER_WHERE  20   /* ... and its mission id or arena */

enum { ACR_CAREER_MISSION, ACR_CAREER_ARENA, ACR_CAREER_ROGUE, ACR_CAREER_KINDS };

/* One sortie as the log keeps it. */
typedef struct acr_career_entry {
    uint32_t date;          /* YYYYMMDD, local (0 unknown) */
    uint8_t  kind;          /* ACR_CAREER_* */
    uint8_t  won;
    uint8_t  coop;          /* flown together (split screen or online) */
    char     grade;         /* mission grade 'S'..'D' when the grades are in, 0 none */
    uint8_t  ap_pct;        /* AP left, percent (101 unknown) */
    uint16_t kills;         /* units and ACs downed by the player */
    int32_t  time_ms;       /* how long it took (0 unknown) */
    char     what[ACR_CAREER_WHAT];
    char     where[ACR_CAREER_WHERE];
} acr_career_entry;

/* Extra facts about a sortie that only count towards titles. */
enum {
    ACR_CAREER_F_DESERT   = 1,   /* a mission in sand (dust blowing, the dunes) */
    ACR_CAREER_F_TOP_RANK = 2,   /* an arena win over rank 1 */
    ACR_CAREER_F_BONUS    = 4    /* a mission's bonus earned */
};

typedef struct acr_career {
    uint32_t sorties[ACR_CAREER_KINDS], wins[ACR_CAREER_KINDS];
    uint32_t kills;               /* all kinds */
    uint32_t ac_kills;            /* arena and Rogue Arena wins: an AC downed */
    uint32_t best_kills;          /* most in one sortie */
    uint32_t coop_wins;
    uint32_t desert_wins, top_rank_wins, bonus_wins;
    uint32_t flawless;            /* wins with 95% AP or more left */
    uint32_t clutch;              /* wins with under 10% AP left */
    uint32_t streak, best_streak; /* wins in a row (any kind) */
    uint32_t s_grades;            /* missions graded S */
    uint32_t fastest_ms;          /* fastest mission win (0 none) */
    uint64_t flown_ms;            /* time in sorties */
    uint32_t first_date;          /* the first sortie, YYYYMMDD */
    int      worn;                /* the title shown, -1 = the latest earned */
    int      latest;              /* the latest title earned (-1 none) */
    uint32_t announced;           /* title bits already announced */
    int      n;                   /* log entries, newest is log[0] */
    acr_career_entry log[ACR_CAREER_LOG];
} acr_career;

void acr_career_new(acr_career *c);

/* Book one sortie (newest first in the log). Returns the bits of titles
 * earned by it (not yet announced); the caller announces them and calls
 * acr_career_announced. */
uint32_t acr_career_add(acr_career *c, const acr_career_entry *e, unsigned flags);
/* The newest log entry of mission `where` (just booked) gets its grade. */
void acr_career_grade(acr_career *c, const char *where, char grade);
void acr_career_announced(acr_career *c, uint32_t bits);

/* ---- titles ---- */
int         acr_career_titles(void);
const char *acr_career_title_name(int t);
const char *acr_career_title_about(int t);   /* how it is earned, caps, <= 40 chars */
/* progress: have / need (have capped at need). */
void        acr_career_title_progress(const acr_career *c, int t, uint32_t *have, uint32_t *need);
uint32_t    acr_career_earned(const acr_career *c);      /* bit t: title t earned */
int         acr_career_shown_title(const acr_career *c); /* worn if earned, else the latest, else 0 */

/* ---- the file ---- */
/* Text, one fact a line. Returns the length written (truncated to size). */
size_t acr_career_write(const acr_career *c, char *buf, size_t size);
/* Reads what acr_career_write wrote; unknown lines are skipped. 1 ok. */
int    acr_career_read(acr_career *c, const char *text);

#endif
