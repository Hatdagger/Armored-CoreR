/* The folder for saves and settings (docs/SAVES.md).
 *
 * 1. ACR_PREF_DIR when set (the ACR Ranker's fight copies, tests).
 * 2. Windows, portable (2026-12-04): a file portable.txt next to the game
 *    puts everything in the "saves" folder beside it. The first time, the
 *    old per-user folder (%APPDATA%\Hatdagger\Armored-CoreR) is copied in,
 *    so nobody loses a save; the old folder is left as it was. If the
 *    folder can't be made (a read-only install), the per-user folder is used.
 * 3. SDL's per-user folder. */
#include "pref_path.h"

static char *dup_dir(const char *s) {
    const size_t n = SDL_strlen(s);
    char *p = (char *)SDL_malloc(n + 2);
    if (!p) return NULL;
    SDL_memcpy(p, s, n + 1);
    if (n == 0 || (p[n - 1] != '/' && p[n - 1] != '\\')) { p[n] = '/'; p[n + 1] = 0; }
    return p;
}

#ifdef SDL_PLATFORM_WINDOWS
typedef struct { const char *to; } CopyJob;

static SDL_EnumerationResult SDLCALL copy_one(void *ud, const char *dirname, const char *fname) {
    const CopyJob *job = (const CopyJob *)ud;
    /* The updater's staging folder is never worth copying. */
    if (SDL_strcasecmp(fname, "update") == 0) return SDL_ENUM_CONTINUE;
    char from[1024], to[1024];
    SDL_snprintf(from, sizeof from, "%s%s", dirname, fname);
    SDL_snprintf(to, sizeof to, "%s%s", job->to, fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        char from_dir[1024], to_dir[1024];
        SDL_snprintf(from_dir, sizeof from_dir, "%s\\", from);
        SDL_snprintf(to_dir, sizeof to_dir, "%s\\", to);
        SDL_CreateDirectory(to_dir);
        CopyJob sub = { to_dir };
        SDL_EnumerateDirectory(from_dir, copy_one, &sub);
    } else if (info.type == SDL_PATHTYPE_FILE) {
        SDL_CopyFile(from, to);
    }
    return SDL_ENUM_CONTINUE;
}

/* "<game folder>saves\" when portable.txt sits next to the game, else NULL. */
static const char *portable_dir(void) {
    static int done;
    static char dir[1024];
    if (done) return dir[0] ? dir : NULL;
    done = 1;
    const char *base = SDL_GetBasePath();
    if (!base) return NULL;
    char flag[1024];
    SDL_snprintf(flag, sizeof flag, "%sportable.txt", base);
    if (!SDL_GetPathInfo(flag, NULL)) return NULL;
    char d[1024];
    SDL_snprintf(d, sizeof d, "%ssaves\\", base);
    const bool fresh = !SDL_GetPathInfo(d, NULL);
    if (!SDL_CreateDirectory(d)) return NULL;          /* read-only install */
    if (fresh) {
        char *old = SDL_GetPrefPath("Hatdagger", "Armored-CoreR");
        if (old) {
            CopyJob job = { d };
            SDL_EnumerateDirectory(old, copy_one, &job);
            SDL_free(old);
        }
    }
    SDL_strlcpy(dir, d, sizeof dir);
    return dir;
}
#endif

char *acr_pref_path(void) {
    const char *e = SDL_getenv("ACR_PREF_DIR");
    if (e && e[0]) {
        char *p = dup_dir(e);
        if (p) SDL_CreateDirectory(p);
        return p;
    }
#ifdef SDL_PLATFORM_WINDOWS
    const char *pd = portable_dir();
    if (pd) return dup_dir(pd);
#endif
    return SDL_GetPrefPath("Hatdagger", "Armored-CoreR");
}
