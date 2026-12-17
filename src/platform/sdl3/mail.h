#ifndef ACR_MAIL_H
#define ACR_MAIL_H
/* MAIL: the hub's inbox (user, 2026-11-30).
 *
 * After an update is applied, the first start of the new build compares the
 * changelog built into it (docs/CHANGELOG.md headings, newest first) with the
 * newest entry the last build had; the entries in between go into a new mail
 * "SYSTEM UPDATE". Update mails get no NEW MAIL notice (owner, 2026-12-03):
 * the hub's MAIL entry glows while one is unread. The first start ever
 * only remembers where it is.
 *
 * Kept in the pref folder as mail.txt, so saves, loads and new games don't
 * touch it. */
#include "garage.h"

/* Once at start-up: load the inbox and add the update mail if this build is new. */
void mail_startup(int build_number);

/* After start-up: the disc import was brought up to date for this build
 * (bits from acr_import_refresh_notify); a mail says what (no notice: MAIL glows). */
void mail_disc_update(int bits);

/* MAIL's top level (user, 2026-12-03): SYSTEM UPDATES (every RAVEN NET
 * notice in one mail, a thread with the newest at the bottom), then one
 * folder per game holding that game's own mail. */
enum { MAIL_FOLDER_AC1, MAIL_FOLDER_PP, MAIL_FOLDER_MOA, MAIL_FOLDER_ACR, MAIL_FOLDERS };   /* ACR: the Calder City story's mail (missions_story.inc) */

/* A game's own mail kept in the player's save (Master of Arena's, from the
 * missions screens): shown in its folder, newest first. */
typedef struct mail_game {
    int  (*count)(void);
    void (*get)(int i, const char **from, const char **subject, const char **body, int *read);
    void (*mark_read)(int i);
    /* the mail's picture inside the box, or NULL / returns 0: none; returns the height used */
    float (*picture)(int i, float x, float y, float w, float h);
} mail_game;
void mail_set_game(int folder, const mail_game *g);
/* New game mail arrived: the NEW MAIL notice, "FROM <from>." */
void mail_game_arrived(const char *from);

/* The Community Arena's builds (arena.c), for its thank-you thread: newest
 * first; picture draws the build if it is still in the list (1) or not (0). */
typedef struct mail_community {
    int  (*count)(void);
    void (*get)(int i, const char **code, const char **pilot, const char **ac);
    int  (*picture)(const char *code, float x, float y, float w, float h);
} mail_community;
/* Once a day (the first start of the day): the builds not announced yet go
 * into a new COMMUNITY ARENA notice, with NEW MAIL; the first one lists all.
 * ACR_COMM_MAIL_NOW=1 looks again on the same day (testing). */
void mail_community_check(const mail_community *c);

/* Live rankings (2026-12-16, docs/RANKINGS.md): a rankings notice into the
 * COMMUNITY ARENA thread (text: capitals, '\n' lines). notice 1: the NEW MAIL
 * pop-up (one of your ACs moved); 0: MAIL only glows. */
void mail_community_news(const char *subject, const char *body, int notice);

/* A RAVEN NET notice from the game itself (AI pilot training's "AI PILOT
 * READY", 2026-12-03): into the system thread, no NEW MAIL notice (MAIL
 * glows while it is unread, as the update mails). */
void mail_system(const char *subject, const char *body);

/* RAVEN NEWS (raven_news.c): the daily digest, rivals' taunts and
 * challenges, into their own thread; notice: the NEW MAIL box, "FROM <from>". */
void mail_news(const char *from, const char *subject, const char *body, int notice);

int  mail_unread(void);          /* how many unread */
int  mail_notice_pending(void);  /* the NEW MAIL notice is waiting to be acknowledged */

/* The notice over the hub: 1 when the input was used up by it. */
int  mail_notice_input(garage_action a);
void mail_notice_draw(float hud_w, uint64_t now_ms);

/* The inbox screen (the hub's MAIL). */
/* level: top list, a folder, a game mail, the update thread; top / cur: the
 * chosen row there; folder: the open one. */
typedef struct mail_ui { int level, top, folder, thread, cur, scroll, rows; } mail_ui;
void mail_open(mail_ui *ui);
int  mail_input(mail_ui *ui, garage_action a);   /* 1: leave */
void mail_draw(mail_ui *ui, float hud_w);

#endif
