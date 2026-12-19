/* AC1 workbench (owner, 2026-12-04; docs/AC1-WORKBENCH.md): the owner's
 * private tool to make Armored Core (AC1)'s 15 ranked Ravens playable. He
 * builds each Raven's AC and pilots it; his piloting becomes that Raven's
 * AI (the AI pilot recorder and analyzer, ai_pilot.h). Everything is then
 * exported as one file that ships with the game later.
 *
 * Hidden: the normal game carries it, but it is on only when a file
 * ac1-workbench.txt holds the owner's password: next to the game, or in the
 * save folder or its ac1-workbench folder (Android, 2026-12-04). Only its
 * SHA-256 is in the code (the repository is public); without the file
 * nothing of it shows (hub ARENA > ARMORED CORE stays crossed out).
 *
 * With it on:
 *  - hub ARENA > ARMORED CORE opens the WORKBENCH: the 15 Ravens (from the
 *    AC1 disc's ranking, acr-import's ac1/ranking.toml; names only without
 *    the disc), and per Raven FLY AS, SAVE CURRENT AC, TEST FIGHT, NOTES,
 *    RESET RECORDINGS; then EXPORT ALL.
 *  - FLY AS a Raven: every part unlocked, the Raven's AC in the garage, and
 *    player 1's VS, Arena and AC TEST fights recorded for that Raven (not
 *    for their own AI pilot). STOP FLYING gives the garage back as it was.
 *    The save on disk keeps the player's own garage the whole time.
 *  - UNLIMITED EN and HUMAN PLUS (workbench toggles, on to start): player
 *    1's AC in offline fights, but never in a fight that is recorded (a
 *    Raven's, or the player's own AI pilot's), so no AI learns that energy
 *    never runs out (owner's choice, 2026-12-04).
 *
 * Kept in the save folder (acr_save_path): ac1-workbench/raven-NN.toml
 * (the Raven's AC, pilot and fights, ai_pilot.c), raven-NN-notes.txt,
 * settings.txt, and EXPORT ALL's AC1-RAVENS-EXPORT.txt. */
#ifndef AC1_WORKBENCH_H
#define AC1_WORKBENCH_H

#include <stddef.h>
#include <stdint.h>

#include "garage.h"
#include "../../gen1/acr_gen1_garage.h"

#define AC1WB_RAVENS 15
#define AC1WB_SWITCH_FILE "ac1-workbench.txt"

/* Once at start: reads the switch file (next to the game) and the AC1
 * ranking from the import. */
void ac1wb_init(const char *import_dir);
int  ac1wb_on(void);
/* The AC1 disc was just imported: read its ranking again. */
void ac1wb_reload(void);
/* 1: a password checks out (the switch file's text, trimmed; quotes around
 * it are allowed). For the test. */
int  ac1wb_password_ok(const char *text, size_t len);
int  ac1wb_sha256_file(const char *path, char hex[65]);   /* 1 = done */

/* Player 1's garage and the catalogue (FLY AS changes the garage). */
void ac1wb_bind(acr_gen1_hangar *h, const acr_gen1_catalog *cat);
/* The import's part names (the listed builds are found by name). */
void ac1wb_set_names(char (*names)[ACR_GEN1_PART_MAX][24]);
/* The Raven flown now (0..14), or -1. */
int  ac1wb_flying(void);
/* Flying: the garage the save file should hold (the player's own, with the
 * credits won meanwhile); NULL when not flying. */
const acr_gen1_hangar *ac1wb_real_hangar(void);
/* LOAD / NEW GAME replaced the garage: stop flying without giving the old
 * one back. */
void ac1wb_forget(void);

/* The extras for player 1's AC in this fight (the workbench is on, the
 * toggle is on and no Raven is flown). main.c adds "not recorded". */
int  ac1wb_unlimited_en(void);
int  ac1wb_human_plus(void);

/* ---- the WORKBENCH screen ---- */
typedef struct ac1wb_ui {
    int page;        /* AC1WB_PAGE_* */
    int row;         /* the list's row */
    int raven;       /* the open Raven (0..14) */
    int sub;         /* the Raven page's row */
    int stage;       /* TEST FIGHT's stage (position among the import's fight stages) */
    int confirm;     /* RESET: the YES / NO box (0 closed, 1 NO, 2 YES) */
    int editing;     /* NOTES: typing */
    char msg[96];
} ac1wb_ui;
enum { AC1WB_PAGE_LIST, AC1WB_PAGE_RAVEN, AC1WB_PAGE_NOTES };
enum {
    AC1WB_STAY = 0,
    AC1WB_LEAVE,        /* back to the hub */
    AC1WB_CHANGED,      /* the garage changed (FLY AS, STOP): reload the AC, save */
    AC1WB_TEST_GO,      /* TEST FIGHT: the SPAR fight is set up (ai_pilot_spar_fight) */
    AC1WB_IMPORT        /* open the disc picker for the AC1 disc */
};
void ac1wb_open(ac1wb_ui *ui);
int  ac1wb_input(ac1wb_ui *ui, garage_action a);
/* NOTES typing: text and the keys that edit it. 1: the key was used. */
void ac1wb_text(ac1wb_ui *ui, const char *utf8);
int  ac1wb_key(ac1wb_ui *ui, int scancode);
void ac1wb_draw(ac1wb_ui *ui, float hud_w);
void ac1wb_say(ac1wb_ui *ui, const char *t);
/* The Raven the last TEST FIGHT was set up against (0..14), -1 none. */
int  ac1wb_test_raven(void);
/* TEST FIGHT over (1 you won, 2 the Raven won, 3 a draw). */
void ac1wb_test_over(ac1wb_ui *ui, int result);

#endif
