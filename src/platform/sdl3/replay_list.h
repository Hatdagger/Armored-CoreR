/* DATA > REPLAYS: the saved replays (replay_file.h, docs/REPLAYS.md).
 * Every replay is one .acrreplay file in the replays folder beside the
 * saves; the list shows them all (what, length, when). A: WATCH, EXPORT A
 * COPY (to the documents folder, to give to another player), DELETE (A
 * twice). A replay file dropped on the window joins the list. */
#ifndef REPLAY_LIST_H
#define REPLAY_LIST_H

#include "garage.h"
#include "replay_file.h"

#define REPLAY_LIST_MAX 60

typedef enum replay_list_command { RL_NONE, RL_WATCH, RL_BACK } replay_list_command;

typedef struct replay_list_entry {
    char path[1200], file[96];
    rf_info info;
    int ok;              /* a replay file */
    int plays;           /* made by this version of the game: it can be watched */
    long long mtime;
} replay_list_entry;

typedef struct replay_list {
    char dir[1200];      /* the replays folder (ends with a slash) */
    replay_list_entry e[REPLAY_LIST_MAX];
    int n;
    int row, top;
    int menu, menu_row, armed;   /* the A pop-up; DELETE asks again */
    char path[1200];             /* RL_WATCH's file */
    char message[200];
    int message_ms;
} replay_list;

/* The replays folder: ACR_REPLAY_DIR, else the save folder's replays/ (made if missing). */
void replay_list_dir(char *out, size_t size);
void replay_list_open(replay_list *r);
void replay_list_refresh(replay_list *r);
replay_list_command replay_list_input(replay_list *r, garage_action a);
/* A file dropped on the window: copied into the folder if it is a replay. */
void replay_list_import(replay_list *r, const char *file);
void replay_list_say(replay_list *r, const char *text);
void replay_list_draw(replay_list *r, float hud_w, int elapsed_ms);

#endif
