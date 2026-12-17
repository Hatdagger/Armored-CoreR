/* SYSTEM > SETTINGS > UPDATES. Android (docs/ANDROID.md): checks the
 * "android-stable" GitHub release, work done by Updater.java over JNI.
 * Windows / Linux (docs/UPDATES.md): checks "desktop-stable" with curl,
 * unpacks with tar, and a small script swaps the files in on restart.
 * UPDATE CHANNEL > TEST reads "android-latest" / "desktop-latest" (every
 * push to main) instead. */
#ifndef UPDATE_H
#define UPDATE_H

#include "garage.h"

/* Keep in step with Updater.java. */
enum {
    UPDATE_IDLE, UPDATE_CHECKING, UPDATE_UP_TO_DATE, UPDATE_AVAILABLE, UPDATE_DOWNLOADING,
    UPDATE_CONFIRM, UPDATE_FAILED, UPDATE_NEEDS_PERMISSION, UPDATE_NEWER_HERE
};

/* 1 where the page exists (Android, Windows, Linux). */
int  update_supported(void);

typedef struct update_ui {
    int cur;
} update_ui;

/* Opening the page checks for an update straight away. */
void update_open(update_ui *ui);
/* Returns 1 when the page is left. */
int  update_input(update_ui *ui, garage_action a);
void update_draw(update_ui *ui, float hud_w);
/* `--update-selftest [report.txt]` (Windows / Linux): the check, download
 * and unpack with no window; 0 = all worked. See update.c. */
int  update_selftest(const char *report);
/* This build's number, 0 if unknown (MAIL's update mail). */
int  update_build_number(void);

#endif
