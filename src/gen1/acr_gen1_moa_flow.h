/* Master of Arena's story flow: which missions the MISSIONS list offers,
 * how chapters move on, its mail, and the end of the game. Read from the
 * player's MoA disc (USA, SLUS-01030), menu module FDAT 206 at 0x80050DD8,
 * missions engine FDAT 207 and the exe; 2026-12-02.
 *
 * - The list (0x800942BC): in story mode a mission is offered when the
 *   chapter T+2 lies in its window (MIS.T 0 copied to T+0x50: first, last)
 *   and it isn't completed yet (a failed one stays). At chapter 8 only a
 *   mission whose window is exactly 8-8 is offered (Assist Marine Lab). A
 *   window of 255 (Final Mission, the dummies) is never offered.
 * - After a mission (0x80093CD8): a story success adds 1 to the chapter and
 *   4 to the points T+5; arriving at chapter 5 or 14 that way also pays
 *   50,000 credits and gives one part (owned index 247 at 5, 241 at 14).
 *   Then at most one jump: chapters 5-7 with 32 points or more -> 8;
 *   chapters 9-12 with 54 or more -> 13; chapter 14 / 16 / 18 / 20 -> 15 /
 *   17 / 19 / 21 when the main-arena rank byte 0x8004B67D is 10 / 7 / 4 /
 *   2. After an arena fight the menu runs the same checks (0x800BC830).
 * - Arena points (0x800BBFC8): a win in the main arena (ranked list or sub
 *   arena) over an opponent never beaten before adds 2 points, while the
 *   game isn't finished. With the 4 a mission win gives, that is how the
 *   32 and 54 point jumps are reached (chapters 5-7 offer only two
 *   missions).
 *   ACR's arena has no climbing lock (the disc's 0x8004B686), so a rank
 *   that good or better counts (owner, 2026-12-02).
 * - Mission 18 won -> mission 19 at once: the engine's exit (FDAT 207
 *   0x800528B8) puts 19 in the mission number and runs again. No income
 *   and expense report for 18 or 19 (0x80052858: only below 18). The menu
 *   then books the result of 19 on mission 18 (T+0 is still 18).
 * - The end (menu entry 0x800A6F4C): mission 18 completed in story mode
 *   while the game isn't finished -> the ending screen 0x800ABE38 (two
 *   pictures, 600 menu frames), then 0x800571D0: game finished
 *   (0x8003EAC9 = 1), the arena changes (acr_gen1_arena_game_end), and mail
 *   is delivered (0x800A24FC).
 * - After the end the disc offers nothing more (chapter 22, no window).
 *   ACR offers every mission, the Final Mission too (owner, 2026-12-02).
 * - Mail (0x800A24FC, story mode): kind 0 arrives when the chapter is the
 *   value or later, kind 1 when mission `value` is completed, kind 2 when
 *   it is completed or failed; others never. Each gets an arrival number.
 *
 * Not taken over: the arena rank set to 30 at chapter 5 and 15 at chapter
 * 14 (0x80093F84-0x80093FEC), the arena lock, the guest arena opening at
 * 19 missions completed (0x80094088), the main-arena rank set to 1 at the
 * end (0x80057284). */
#ifndef ACR_GEN1_MOA_FLOW_H
#define ACR_GEN1_MOA_FLOW_H

#include <stdint.h>

#define ACR_GEN1_MOA_SLOTS 20
#define ACR_GEN1_MOA_MAILS 32
#define ACR_GEN1_MOA_FINAL 19      /* the Final Mission */
#define ACR_GEN1_MOA_FACTORY 18    /* Enter Factory: winning it starts the Final Mission */
#define ACR_GEN1_MOA_GIFT_CREDITS 50000

/* What the disc's tables say (from the import). */
typedef struct acr_gen1_moa_tables {
    int8_t  window[ACR_GEN1_MOA_SLOTS][2];   /* first, last chapter; -1 = never offered */
    uint8_t mail_kind[ACR_GEN1_MOA_MAILS];   /* 0 chapter, 1 completed, 2 played; 255 unused */
    uint8_t mail_value[ACR_GEN1_MOA_MAILS];
} acr_gen1_moa_tables;

/* The player's progress (kept in the save's [missions] section). */
typedef struct acr_gen1_moa_story {
    int8_t  chapter;                          /* T+2 */
    uint8_t points;                           /* T+5 */
    uint8_t finished;                         /* 0x8003EAC9 */
    uint8_t mails;                            /* how many arrived (S+0x60) */
    uint8_t mail[ACR_GEN1_MOA_MAILS];         /* bit 0 arrived, bit 1 read, bits 2-7 arrival number */
} acr_gen1_moa_story;

/* Per mission, as the game's T+20: ACR_GEN1_MISSION_DONE_BIT (2) completed,
 * ACR_GEN1_MISSION_FAILED_BIT (4) failed. */
typedef uint8_t acr_gen1_moa_marks[ACR_GEN1_MOA_SLOTS];

void acr_gen1_moa_story_new(acr_gen1_moa_story *s);

/* The list: 1 when mission `slot` is offered. Once the game is finished
 * every mission is (ACR's rule). */
int acr_gen1_moa_offered(const acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m, int slot);

/* What the disc gives for a chapter reached. */
typedef struct acr_gen1_moa_gift { int32_t credits; int owned_part; /* -1 none */ } acr_gen1_moa_gift;

/* A mission was booked (`slot` = the one on the record, 18 for the Final
 * Mission's result) and the player's main-arena rank is `rank` (1 best, 0
 * not on the ladder). Moves the chapter; fills `gift`. Does nothing once
 * the game is finished. */
void acr_gen1_moa_after_mission(acr_gen1_moa_story *s, int success, int rank, acr_gen1_moa_gift *gift);
/* After an arena fight: `first_win` = the player beat a main-arena opponent
 * for the first time (+2 points); then the jumps. Returns 1 if the chapter
 * moved. */
int acr_gen1_moa_after_arena(acr_gen1_moa_story *s, int rank, int first_win);

/* The mission to start at once after `slot` ended (19 after 18 won), else -1. */
int acr_gen1_moa_chain(int slot, int success);
/* The income and expense report is shown after mission `slot`. */
int acr_gen1_moa_has_report(int slot);
/* The ending is due: mission 18 is completed and the game isn't finished. */
int acr_gen1_moa_ending_due(const acr_gen1_moa_story *s, const acr_gen1_moa_marks m);
void acr_gen1_moa_finish(acr_gen1_moa_story *s);

/* Delivers the mail that is due; writes the new ones' indices to `out`
 * (oldest first) and returns how many. */
int acr_gen1_moa_mail_deliver(acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m,
                              int *out, int max);
/* The arrived mails, newest first; returns how many. */
int acr_gen1_moa_mail_list(const acr_gen1_moa_story *s, int *out, int max);

#endif
