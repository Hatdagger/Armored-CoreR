/* DATA > REPLAYS (replay_list.h). */
#include "replay_list.h"
#include "pref_path.h"
#include "ui_style.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define BAD UI_BAD
#define GOOD UI_GOOD
#define PANEL_W 620
#define ROWS_SHOWN 12

void replay_list_dir(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_REPLAY_DIR");
    if (env && env[0]) SDL_snprintf(out, size, "%s%s", env, env[SDL_strlen(env) - 1] == '/' ? "" : "/");
    else {
        char *pref = acr_save_path();
        SDL_snprintf(out, size, "%sreplays/", pref ? pref : "");
        SDL_free(pref);
    }
    SDL_CreateDirectory(out);
}

void replay_list_say(replay_list *r, const char *text) {
    SDL_strlcpy(r->message, text, sizeof r->message);
    r->message_ms = 5000;
}

static int newest_first(const void *a, const void *b) {
    const replay_list_entry *x = a, *y = b;
    if (x->mtime != y->mtime) return x->mtime < y->mtime ? 1 : -1;
    return SDL_strcmp(x->file, y->file);
}

static int read_entry(replay_list_entry *e, const char *path) {
    SDL_zerop(e);
    SDL_strlcpy(e->path, path, sizeof e->path);
    const char *slash = SDL_strrchr(path, '/');
    SDL_strlcpy(e->file, slash ? slash + 1 : path, sizeof e->file);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(path, &info)) e->mtime = (long long)info.modify_time;
    e->ok = rf_read_info(path, &e->info);
    e->plays = e->ok && e->info.version >= 1 && e->info.version <= RF_VERSION && e->info.layout == rf_layout();
    return e->ok;
}

void replay_list_refresh(replay_list *r) {
    r->n = 0;
    int count = 0;
    char **files = SDL_GlobDirectory(r->dir, "*.acrreplay", 0, &count);
    for (int i = 0; files && i < count && r->n < REPLAY_LIST_MAX; ++i) {
        char path[1300];
        SDL_snprintf(path, sizeof path, "%s%s", r->dir, files[i]);
        read_entry(&r->e[r->n++], path);
    }
    SDL_free(files);
    SDL_qsort(r->e, (size_t)r->n, sizeof r->e[0], newest_first);
    const int rows = r->n + 1;
    if (r->row >= rows) r->row = rows - 1;
    if (r->row < 0) r->row = 0;
}

void replay_list_open(replay_list *r) {
    replay_list_dir(r->dir, sizeof r->dir);
    r->menu = 0;
    r->armed = 0;
    r->message_ms = 0;
    replay_list_refresh(r);
    r->row = 0;
    r->top = 0;
}

/* EXPORT A COPY: into the documents folder (Armored-CoreR Replays). */
static void export_one(replay_list *r, const replay_list_entry *e) {
    const char *docs = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    char dir[1200], out[1400];
    if (docs) SDL_snprintf(dir, sizeof dir, "%sArmored-CoreR Replays/", docs);
    else SDL_snprintf(dir, sizeof dir, "%sexport/", r->dir);
    SDL_CreateDirectory(dir);
    SDL_snprintf(out, sizeof out, "%s%s", dir, e->file);
    size_t n = 0;
    void *data = SDL_LoadFile(e->path, &n);
    const int ok = data && acr_save_file(out, data, n);
    SDL_free(data);
    char msg[1500];
    SDL_snprintf(msg, sizeof msg, ok ? "EXPORTED TO %s" : "COULD NOT EXPORT TO %s", out);
    replay_list_say(r, msg);
    SDL_Log("replays: %s", msg);
}

void replay_list_import(replay_list *r, const char *file) {
    replay_list_entry e;
    if (!read_entry(&e, file)) { replay_list_say(r, "THAT FILE IS NOT AN ARMORED-CORER REPLAY."); return; }
    char out[1400];
    SDL_snprintf(out, sizeof out, "%s%s", r->dir, e.file);
    const char *dot = SDL_strrchr(out, '.');
    SDL_PathInfo info;
    if (!dot || SDL_strcmp(dot, ".acrreplay")) SDL_strlcat(out, ".acrreplay", sizeof out);
    for (int k = 2; SDL_GetPathInfo(out, &info) && k < 100; ++k) {   /* a free name */
        char base[1300];
        SDL_strlcpy(base, e.file, sizeof base);
        char *d = SDL_strrchr(base, '.');
        if (d) *d = 0;
        SDL_snprintf(out, sizeof out, "%s%s-%d.acrreplay", r->dir, base, k);
    }
    size_t n = 0;
    void *data = SDL_LoadFile(file, &n);
    const int ok = data && acr_save_file(out, data, n);
    SDL_free(data);
    replay_list_refresh(r);
    for (int i = 0; i < r->n; ++i) if (!SDL_strcmp(r->e[i].path, out)) r->row = i;
    char msg[200];
    SDL_snprintf(msg, sizeof msg, ok ? "IMPORTED: %s." : "COULD NOT IMPORT %s.", e.info.title);
    replay_list_say(r, msg);
    SDL_Log("replays: %s", msg);
}

enum { MENU_WATCH, MENU_EXPORT, MENU_DELETE, MENU_CANCEL, MENU_N };
static const char *const k_menu[MENU_N] = { "WATCH", "EXPORT A COPY", "DELETE", "CANCEL" };

replay_list_command replay_list_input(replay_list *r, garage_action a) {
    const int rows = r->n + 1;           /* the replays, then BACK */
    if (r->menu) {
        if (a == GA_UP || a == GA_DOWN) {
            r->menu_row = (r->menu_row + (a == GA_UP ? -1 : 1) + MENU_N) % MENU_N;
            r->armed = 0;
            return RL_NONE;
        }
        if (a == GA_CANCEL) { r->menu = 0; r->armed = 0; return RL_NONE; }
        if (a != GA_OK) return RL_NONE;
        const replay_list_entry *e = &r->e[r->row];
        if (r->menu_row == MENU_DELETE) {
            if (!r->armed) { r->armed = 1; replay_list_say(r, "PRESS A AGAIN TO DELETE THIS REPLAY."); return RL_NONE; }
            const int ok = SDL_RemovePath(e->path);
            replay_list_say(r, ok ? "REPLAY DELETED." : "COULD NOT DELETE THE REPLAY.");
            SDL_Log("replays: %s %s", ok ? "deleted" : "couldn't delete", e->path);
            r->menu = 0;
            r->armed = 0;
            replay_list_refresh(r);
            return RL_NONE;
        }
        r->menu = 0;
        r->armed = 0;
        if (r->menu_row == MENU_EXPORT) { export_one(r, e); return RL_NONE; }
        if (r->menu_row == MENU_CANCEL) return RL_NONE;
        if (!e->ok) { replay_list_say(r, "THIS FILE CAN'T BE READ."); return RL_NONE; }
        if (!e->plays) { replay_list_say(r, "MADE BY ANOTHER VERSION OF THE GAME: CAN'T BE WATCHED HERE."); return RL_NONE; }
        SDL_strlcpy(r->path, e->path, sizeof r->path);
        return RL_WATCH;
    }
    if (a == GA_UP) { r->row = (r->row + rows - 1) % rows; return RL_NONE; }
    if (a == GA_DOWN) { r->row = (r->row + 1) % rows; return RL_NONE; }
    if (a == GA_CANCEL) return RL_BACK;
    if (a != GA_OK) return RL_NONE;
    if (r->row == r->n) return RL_BACK;
    r->menu = 1;
    r->menu_row = MENU_WATCH;
    r->armed = 0;
    return RL_NONE;
}

static void row_bar(float x, float y, float w) { ui_select(x - 8, y - 3, w, 14); }

void replay_list_draw(replay_list *r, float hud_w, int elapsed_ms) {
    char line[200];
    const float px = hud_w / 2 - PANEL_W / 2, x = px + 12;
    ui_back(hud_w);
    ui_header(hud_w, "DATA", "REPLAYS", NULL);
    ui_panel(px, 40, PANEL_W, 324);
    acr_hud_text(x, 48, "FIGHT                                        LENGTH  SAVED", DIM);
    const int rows = r->n + 1;
    if (r->row < r->top) r->top = r->row;
    if (r->row >= r->top + ROWS_SHOWN) r->top = r->row - ROWS_SHOWN + 1;
    float y = 64;
    for (int i = r->top; i < rows && i < r->top + ROWS_SHOWN; ++i, y += 18) {
        const int sel = i == r->row;
        if (sel) row_bar(x, y, PANEL_W - 8);
        if (i == r->n) {
            acr_hud_text(x, y, "BACK", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        const replay_list_entry *e = &r->e[i];
        if (!e->ok) {
            SDL_snprintf(line, sizeof line, "%-44.44s (CAN'T BE READ)", e->file);
        } else {
            const int ms = e->info.step_ms > 0 ? e->info.step_ms : 16;
            const int s = (int)((long long)e->info.steps * ms / 1000);
            SDL_snprintf(line, sizeof line, "%-44.44s %3d:%02d  %s%s", e->info.title, s / 60, s % 60,
                         e->info.when, e->plays ? "" : "  OLD");
        }
        if (sel) acr_hud_text(x, y, line, HILITE);
        else if (!e->plays) acr_hud_text(x, y, line, BAD);
        else acr_hud_text(x, y, line, WHITE);
    }
    if (!r->n) {
        acr_hud_text(x, y + 6, "NO REPLAYS YET. AFTER A FIGHT: Y (TAB) WATCHES IT,", DIM);
        acr_hud_text(x, y + 22, "THEN START (F5) SAVES IT HERE.", DIM);
    }
    if (r->menu && r->row < r->n) {
        const float mx = px + 140, my = 64 + (float)(r->row - r->top + 1) * 18;
        ui_popup(mx, my, 220, 14 + MENU_N * 16);
        for (int i = 0; i < MENU_N; ++i) {
            const float iy = my + 8 + i * 16;
            const char *t = i == MENU_DELETE && r->armed ? "DELETE: SURE? (A)" : k_menu[i];
            if (i == r->menu_row) { ui_select(mx + 4, iy - 3, 212, 14); acr_hud_text(mx + 12, iy, t, HILITE); }
            else acr_hud_text(mx + 12, iy, t, WHITE);
        }
    } else if (r->row < r->n && r->e[r->row].ok) {   /* who flew */
        const rf_info *in = &r->e[r->row].info;
        char who[200] = "ACS: ";
        for (int k = 0; k < in->fighters && k < 4; ++k) {
            char one[72];
            SDL_snprintf(one, sizeof one, k ? ", %s" : "%s", in->f[k].name[0] ? in->f[k].name : "AC");
            SDL_strlcat(who, one, sizeof who);
            if (in->f[k].pilot[0]) { SDL_snprintf(one, sizeof one, " (%s)", in->f[k].pilot); SDL_strlcat(who, one, sizeof who); }
        }
        if (in->fighters > 4) SDL_strlcat(who, " ...", sizeof who);
        acr_hud_text(x, 344, who, WHITE);
    }
    acr_hud_text(px, 372, "REPLAYS FOLDER (COPY REPLAY FILES IN OR OUT HERE):", DIM);
    acr_hud_text_size(px, 386, r->dir, 6.5f, WHITE, 255);
    acr_hud_text(px, 402, "SHARE: EXPORT A COPY AND SEND IT. DROP A .ACRREPLAY ON THE WINDOW.", DIM);
    if (r->message_ms > 0) r->message_ms -= elapsed_ms;
    ui_footer(hud_w, "UP/DOWN CHOOSE   A SELECT   B BACK", r->message_ms > 0 ? r->message : NULL);
}
