/* The game's folders (pref_path.c, docs/SAVES.md). Free the returned paths
 * with SDL_free, as SDL_GetPrefPath; each ends in a path separator.
 *
 * acr_pref_path: this device's folder: ACR_PREF_DIR when set, the "saves"
 * folder next to the game on a portable Windows install (portable.txt next
 * to the game), else SDL's per-user folder. The ACR Ranker
 * (docs/RANKINGS.md) starts its fight processes with ACR_PREF_DIR pointing
 * at a folder of their own, so several copies of the game running at once
 * never write the player's saves. Settings, controls, mail, the updater and
 * the Android disc import live here.
 *
 * acr_save_path: the player's progress (saves, current-save, Arena,
 * Community Arena record, Rogue Arena, emblems, AI pilot). The same folder,
 * except on Android after SETTINGS > SAVE LOCATION picked another one. */
#ifndef PREF_PATH_H
#define PREF_PATH_H

#include <SDL3/SDL.h>

char *acr_pref_path(void);
char *acr_save_path(void);

/* Writes a file so that a crash, a kill or a dead battery mid-write can't
 * leave it cut short or empty: the bytes go to "<path>.new" first, and only
 * a whole file takes the old one's place (2026-12-17 audit: the save, the
 * Arena and Rogue Arena progress and the settings were written in place, and
 * auto save writes them often). Falls back to writing in place where the
 * swap can't be done. As SDL_SaveFile: true when written. */
bool acr_save_file(const char *path, const void *data, size_t size);
/* For files written piece by piece (SDL_IOprintf): acr_save_begin gives a
 * stream in memory (NULL if out of memory), acr_save_end closes it and hands
 * the bytes to acr_save_file. True when written. */
SDL_IOStream *acr_save_begin(void);
bool acr_save_end(SDL_IOStream *io, const char *path);

/* SAVE LOCATION (Android; save_loc.c). The picked folder, "" = the app's
 * own; picked but not reachable when the game started (the app's own folder
 * is used then). */
const char *acr_save_location(void);
int acr_save_location_missing(void);
/* 1 if the game can write in that folder (made if missing). */
int acr_save_folder_usable(const char *dir);
/* 1 if the folder already holds any of the progress files. */
int acr_save_items_present(const char *dir);
/* Copies the progress files (only those) from one folder to the other,
 * replacing files of the same name; 1 if everything copied. */
int acr_save_items_copy(const char *from, const char *to);
/* Names the folder for the next start ("" = the app's own); 1 if written. */
int acr_save_location_write(const char *dir);

#endif
