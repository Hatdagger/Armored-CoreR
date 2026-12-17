/* The Calder City story (2026-12-17, docs/CAMPAIGN.md): a light campaign
 * that chains ten of our own mission files into an ordered run with its own
 * briefings, a mail after each chapter, and an ending.
 *
 * - The chapters are flown from MISSIONS > CALDER CITY STORY, one at a
 *   time: the next chapter opens when the one before it is won from that
 *   folder. Cleared chapters stay to fly again (they don't move the story).
 * - A chapter is one of our mission files (data/missions/acr) flown as it
 *   always is; the story only adds pages in front of its briefing. If its
 *   mission isn't in the list or can't be flown with this import, `alt`
 *   (another mission id) is used instead.
 * - No parts, no factions: the story pays a bonus once, at the ending.
 *
 * The progress is part of the mission record (acr_gen1_missions.h), so it
 * is each pilot's own and is kept in the save's [missions] section as
 * story_cleared / story_done / story_read. No operating-system calls. */
#ifndef ACR_GEN1_STORY_H
#define ACR_GEN1_STORY_H

#include <stdint.h>

#define ACR_GEN1_STORY_PAGES 3       /* story pages put in front of a chapter's briefing */
#define ACR_GEN1_STORY_ENDING_PAGES 5
#define ACR_GEN1_STORY_BONUS 100000  /* credits paid once, when the ending is reached */

typedef struct acr_gen1_story_mail {
    const char *from, *subject, *body;   /* body: plain text, the inbox wraps it */
} acr_gen1_story_mail;

typedef struct acr_gen1_story_chapter {
    const char *title;                          /* "FIRST LIGHT" (capitals: the list shows it as is) */
    const char *mission, *alt;                  /* our mission file's id ("C3"); alt: used when it can't be flown, NULL none */
    const char *sender;                         /* the briefing's Sender line */
    const char *page[ACR_GEN1_STORY_PAGES];     /* briefing pages, the disc's markup ("@1".."@0" highlight), NULL ends */
    acr_gen1_story_mail mail;                   /* arrives when the chapter is first won */
} acr_gen1_story_chapter;

extern const acr_gen1_story_chapter acr_gen1_story_chapters[];
extern const int acr_gen1_story_count;
extern const acr_gen1_story_mail acr_gen1_story_prologue;   /* in the inbox from the start */
extern const acr_gen1_story_mail acr_gen1_story_epilogue;   /* after the ending */
extern const char *const acr_gen1_story_ending[ACR_GEN1_STORY_ENDING_PAGES];   /* the ending's pages, NULL ends */

/* One pilot's progress. */
typedef struct acr_gen1_story_progress {
    uint8_t  cleared;    /* chapters won from the story folder, in order (0..acr_gen1_story_count) */
    uint8_t  finished;   /* the ending was seen (and its bonus paid) */
    uint32_t read;       /* mail read: bit 0 the prologue, bit 1 + c chapter c's mail, bit 31 the epilogue */
} acr_gen1_story_progress;

/* The chapter that is open now, or -1 when every chapter is cleared. */
int acr_gen1_story_current(const acr_gen1_story_progress *p);
/* How many chapters the folder lists: the cleared ones and the open one. */
int acr_gen1_story_reached(const acr_gen1_story_progress *p);
/* Chapter `c` was won from the story folder. Returns 1 when the story moved
 * (c was the open chapter), 2 when that was the last chapter (the ending is
 * due), 0 otherwise (a replay). */
int acr_gen1_story_won(acr_gen1_story_progress *p, int c);
/* The ending was shown: returns the bonus to pay (0 if it was paid before). */
int32_t acr_gen1_story_finish(acr_gen1_story_progress *p);

/* The inbox (newest first): the epilogue once finished, each cleared
 * chapter's mail, then the prologue. */
int acr_gen1_story_mail_count(const acr_gen1_story_progress *p);
/* Row i of the inbox: its mail and its read bit (both NULL / 0 when out of range). */
const acr_gen1_story_mail *acr_gen1_story_mail_at(const acr_gen1_story_progress *p, int i, uint32_t *bit);
int acr_gen1_story_unread(const acr_gen1_story_progress *p);

#endif
