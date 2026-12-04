/* The folder for saves and settings: ACR_PREF_DIR when set, the "saves"
 * folder next to the game on a portable Windows install (portable.txt next
 * to the game), else SDL's per-user folder. The ACR Ranker (docs/RANKINGS.md)
 * starts its fight processes with ACR_PREF_DIR pointing at a folder of their
 * own, so several copies of the game running at once never write the
 * player's saves. Details: docs/SAVES.md (pref_path.c). Free with SDL_free,
 * as SDL_GetPrefPath. */
#ifndef PREF_PATH_H
#define PREF_PATH_H

#include <SDL3/SDL.h>

char *acr_pref_path(void);

#endif
