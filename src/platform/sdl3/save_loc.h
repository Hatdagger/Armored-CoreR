/* SYSTEM > SETTINGS > SAVE LOCATION (Android, docs/SAVES.md): keep the
 * progress in a folder the player picks, e.g. one Syncthing syncs between
 * devices. Settings, controls and the disc import stay on each device. */
#ifndef SAVE_LOC_H
#define SAVE_LOC_H

#include "garage.h"

/* 1 where the page exists (Android). */
int  save_loc_supported(void);

typedef struct save_loc_ui {
    int cur;
    int view;          /* 0 the page, 1 the folder already has saves, 2 done: close the game */
    int asked;         /* "All files access" asked for */
    char picked[1024];
    char msg[160];
    int msg_bad;
} save_loc_ui;

enum { SAVE_LOC_STAY, SAVE_LOC_LEAVE, SAVE_LOC_QUIT };

void save_loc_open(save_loc_ui *ui);
/* SAVE_LOC_LEAVE when the page is left, SAVE_LOC_QUIT to close the game
 * (the new folder is used from the next start). */
int  save_loc_input(save_loc_ui *ui, garage_action a);
void save_loc_draw(save_loc_ui *ui, float hud_w);

#endif
