/* The folders for saves and settings (docs/SAVES.md).
 *
 * acr_pref_path(): this device's folder (settings, controls, mail, the
 * updater, the Android disc import):
 * 1. ACR_PREF_DIR when set (the ACR Ranker's fight copies, tests).
 * 2. Windows, portable (2026-12-04): a file portable.txt next to the game
 *    puts everything in the "saves" folder beside it. The first time, the
 *    old per-user folder (%APPDATA%\Hatdagger\Armored-CoreR) is copied in,
 *    so nobody loses a save; the old folder is left as it was. If the
 *    folder can't be made (a read-only install), the per-user folder is used.
 * 3. SDL's per-user folder.
 *
 * acr_save_path(): the player's progress (saves, Arena, Rogue Arena,
 * emblems, AI pilot). The same folder, except on Android when SYSTEM >
 * SETTINGS > SAVE LOCATION picked another one (2026-12-04, for syncing
 * one save between devices with Syncthing): that folder is named in
 * save-location.txt in the app's own folder. */
#include "pref_path.h"

#ifdef SDL_PLATFORM_WINDOWS
#define SEP "\\"
#else
#define SEP "/"
#endif

static char *dup_dir(const char *s) {
    const size_t n = SDL_strlen(s);
    char *p = (char *)SDL_malloc(n + 2);
    if (!p) return NULL;
    SDL_memcpy(p, s, n + 1);
    if (n == 0 || (p[n - 1] != '/' && p[n - 1] != '\\')) { p[n] = SEP[0]; p[n + 1] = 0; }
    return p;
}

/* ---- copying a folder ---- */

typedef struct { const char *to; int top; int ok; } CopyJob;

/* The entries that are the player's progress (acr_save_path's files). */
static int is_save_item(const char *name) {
    return SDL_strcmp(name, "saves") == 0 || SDL_strcmp(name, "arena.toml") == 0 ||
           SDL_strcmp(name, "community.toml") == 0 || SDL_strcmp(name, "emblems") == 0 ||
           SDL_strcmp(name, "ai-pilot") == 0 || SDL_strncmp(name, "current-save", 12) == 0 ||
           SDL_strncmp(name, "rogue-", 6) == 0 ||
           SDL_strcmp(name, "gen2-garage.toml") == 0;   /* [Gen2] B2: the Gen 2 garage (gen2_garage.c) */
}

static SDL_EnumerationResult SDLCALL copy_one(void *ud, const char *dirname, const char *fname) {
    CopyJob *job = (CopyJob *)ud;
    if (job->top == 1 && SDL_strcasecmp(fname, "update") == 0) return SDL_ENUM_CONTINUE;   /* the updater's staging */
    if (job->top == 2 && !is_save_item(fname)) return SDL_ENUM_CONTINUE;
    char from[1024], to[1024];
    SDL_snprintf(from, sizeof from, "%s%s", dirname, fname);
    SDL_snprintf(to, sizeof to, "%s%s", job->to, fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(from, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        char from_dir[1024], to_dir[1024];
        SDL_snprintf(from_dir, sizeof from_dir, "%s" SEP, from);
        SDL_snprintf(to_dir, sizeof to_dir, "%s" SEP, to);
        if (!SDL_CreateDirectory(to_dir)) job->ok = 0;
        CopyJob sub = { to_dir, 0, 1 };
        SDL_EnumerateDirectory(from_dir, copy_one, &sub);
        if (!sub.ok) job->ok = 0;
    } else if (info.type == SDL_PATHTYPE_FILE) {
        if (!SDL_CopyFile(from, to)) job->ok = 0;
    }
    return SDL_ENUM_CONTINUE;
}

static int copy_tree(const char *from, const char *to, int top) {
    CopyJob job = { to, top, 1 };
    if (!SDL_CreateDirectory(to)) return 0;
    SDL_EnumerateDirectory(from, copy_one, &job);
    return job.ok;
}

#ifdef SDL_PLATFORM_WINDOWS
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
            copy_tree(old, d, 1);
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

/* ---- the save location (Android) ---- */

static int g_loc_read;
static char g_loc[1024];     /* the picked folder ("/storage/..../"), "" = the app's own */
static int g_loc_missing;    /* picked, but not reachable at start: the app's own folder is used */

static void loc_file(char *out, size_t size) {
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%ssave-location.txt", pref ? pref : "");
    SDL_free(pref);
}

/* A folder this app can write in (a probe file made and removed). */
static int writable(const char *dir) {
    if (!SDL_CreateDirectory(dir)) return 0;
    char probe[1100];
    SDL_snprintf(probe, sizeof probe, "%s.acr-write-test", dir);
    SDL_IOStream *io = SDL_IOFromFile(probe, "wb");
    if (!io) return 0;
    const int ok = SDL_WriteIO(io, "ok", 2) == 2;
    SDL_CloseIO(io);
    SDL_RemovePath(probe);
    return ok;
}

static void loc_read(void) {
    if (g_loc_read) return;
    g_loc_read = 1;
#ifdef SDL_PLATFORM_ANDROID
    char path[1100];
    loc_file(path, sizeof path);
    size_t n = 0;
    char *t = (char *)SDL_LoadFile(path, &n);
    if (!t) return;
    char *nl = SDL_strpbrk(t, "\r\n");
    if (nl) *nl = 0;
    if (t[0]) {
        char *d = dup_dir(t);
        if (d) {
            if (writable(d)) SDL_strlcpy(g_loc, d, sizeof g_loc);
            else g_loc_missing = 1;
            SDL_free(d);
        }
    }
    SDL_free(t);
#endif
}

char *acr_save_path(void) {
    const char *e = SDL_getenv("ACR_PREF_DIR");
    if (!(e && e[0])) {
        loc_read();
        if (g_loc[0]) return dup_dir(g_loc);
    }
    return acr_pref_path();
}

const char *acr_save_location(void) { loc_read(); return g_loc; }
int acr_save_location_missing(void) { loc_read(); return g_loc_missing; }

int acr_save_folder_usable(const char *dir) {
    char *d = dup_dir(dir);
    const int ok = d && writable(d);
    SDL_free(d);
    return ok;
}

static SDL_EnumerationResult SDLCALL find_item(void *ud, const char *dirname, const char *fname) {
    (void)dirname;
    if (is_save_item(fname)) { *(int *)ud = 1; return SDL_ENUM_SUCCESS; }
    return SDL_ENUM_CONTINUE;
}

int acr_save_items_present(const char *dir) {
    char *d = dup_dir(dir);
    int found = 0;
    if (d) SDL_EnumerateDirectory(d, find_item, &found);
    SDL_free(d);
    return found;
}

int acr_save_items_copy(const char *from, const char *to) {
    char *f = dup_dir(from), *t = dup_dir(to);
    const int ok = f && t && copy_tree(f, t, 2);
    SDL_free(f);
    SDL_free(t);
    return ok;
}

int acr_save_location_write(const char *dir) {
    char path[1100];
    loc_file(path, sizeof path);
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) return 0;
    const size_t n = SDL_strlen(dir);
    const int ok = SDL_WriteIO(io, dir, n) == n && SDL_WriteIO(io, "\n", 1) == 1;
    return SDL_CloseIO(io) && ok;
}

bool acr_save_file(const char *path, const void *data, size_t size) {
    const size_t n = SDL_strlen(path) + 5;
    char *tmp = (char *)SDL_malloc(n);
    if (tmp) {
        SDL_snprintf(tmp, n, "%s.new", path);
        const bool ok = SDL_SaveFile(tmp, data, size) && SDL_RenamePath(tmp, path);
        if (!ok) SDL_RemovePath(tmp);
        SDL_free(tmp);
        if (ok) return true;
    }
    return SDL_SaveFile(path, data, size);   /* (a folder that won't take the second file, or a rename it refuses) */
}

SDL_IOStream *acr_save_begin(void) { return SDL_IOFromDynamicMem(); }

bool acr_save_end(SDL_IOStream *io, const char *path) {
    if (!io) return false;
    const Sint64 n = SDL_TellIO(io);
    const void *p = SDL_GetPointerProperty(SDL_GetIOProperties(io), SDL_PROP_IOSTREAM_DYNAMIC_MEMORY_POINTER, NULL);
    const bool ok = n >= 0 && (n == 0 || p) && acr_save_file(path, n ? p : "", (size_t)n);
    SDL_CloseIO(io);
    return ok;
}
