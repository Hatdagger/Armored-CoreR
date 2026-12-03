/* The folder for saves and settings: SDL's per-user folder, or ACR_PREF_DIR
 * when set. The ACR Ranker (docs/RANKINGS.md) starts its fight processes
 * with ACR_PREF_DIR pointing at a folder of their own, so several copies of
 * the game running at once never write the player's saves. Free with
 * SDL_free, as SDL_GetPrefPath. */
#ifndef PREF_PATH_H
#define PREF_PATH_H

#include <SDL3/SDL.h>

static inline char *acr_pref_path(void) {
    const char *e = SDL_getenv("ACR_PREF_DIR");
    if (!e || !e[0]) return SDL_GetPrefPath("Hatdagger", "Armored-CoreR");
    const size_t n = SDL_strlen(e);
    char *p = (char *)SDL_malloc(n + 2);
    if (!p) return NULL;
    SDL_memcpy(p, e, n + 1);
    if (p[n - 1] != '/' && p[n - 1] != '\\') { p[n] = '/'; p[n + 1] = 0; }
    SDL_CreateDirectory(p);
    return p;
}

#endif
