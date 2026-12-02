#ifndef ACR_MAIL_H
#define ACR_MAIL_H
/* MAIL: the hub's inbox (user, 2026-11-30).
 *
 * After an update is applied, the first start of the new build compares the
 * changelog built into it (docs/CHANGELOG.md headings, newest first) with the
 * newest entry the last build had; the entries in between go into a new mail
 * "SYSTEM UPDATE", and a NEW MAIL notice (with a sound) waits on the hub until
 * the player presses A. The first start ever only remembers where it is.
 *
 * Kept in the pref folder as mail.txt, so saves, loads and new games don't
 * touch it. */
#include "garage.h"

/* Once at start-up: load the inbox and add the update mail if this build is new. */
void mail_startup(int build_number);

/* After start-up: the disc import was brought up to date for this build
 * (bits from acr_import_refresh_notify); a mail says what, with NEW MAIL. */
void mail_disc_update(int bits);

/* A game's own mail kept in the player's save (Master of Arena's, from the
 * missions screens): listed above the update mails, newest first. */
typedef struct mail_game {
    int  (*count)(void);
    void (*get)(int i, const char **from, const char **subject, const char **body, int *read);
    void (*mark_read)(int i);
    /* the mail's picture inside the box, or NULL / returns 0: none; returns the height used */
    float (*picture)(int i, float x, float y, float w, float h);
} mail_game;
void mail_set_game(const mail_game *g);
/* New game mail arrived: the NEW MAIL notice, "FROM <from>." */
void mail_game_arrived(const char *from);

int  mail_unread(void);          /* how many unread */
int  mail_notice_pending(void);  /* the NEW MAIL notice is waiting to be acknowledged */

/* The notice over the hub: 1 when the input was used up by it. */
int  mail_notice_input(garage_action a);
void mail_notice_draw(float hud_w, uint64_t now_ms);

/* The inbox screen (the hub's MAIL). */
typedef struct mail_ui { int cur, reading, scroll, rows; } mail_ui;
void mail_open(mail_ui *ui);
int  mail_input(mail_ui *ui, garage_action a);   /* 1: leave */
void mail_draw(mail_ui *ui, float hud_w);

#endif
