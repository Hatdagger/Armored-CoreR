/* [Gen2] MISSION > AC2 MISSIONS: see gen2_missions.h. */
#include "gen2_missions.h"

#include <SDL3/SDL.h>

#include "acr_render.h"
#include "acr_gen2_missions.h"
#include "demo_stage.h"
#include "ui_style.h"

#define PAGES_MAX 16
#define ROWS 14

static char g_import[1024];
static acr_gen2_mission_list g_list;
static int g_loaded;
static char *g_brief_text;                 /* the open briefing (cut into pages) */
static const char *g_page[PAGES_MAX];

void gen2_missions_init(const char *import_dir) {
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
    g_loaded = 0;   /* read again (a re-import) */
}

static int list_load(void) {
    if (g_loaded) return g_list.count > 0;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/missions/missions.toml", g_import);
    char *t = SDL_LoadFile(path, NULL);
    acr_gen2_missions_parse(t, &g_list);
    SDL_free(t);
    g_loaded = 1;
    return g_list.count > 0;
}

int gen2_missions_open(gen2_missions_ui *ui, char *why, int why_size) {
    const int cur = ui->cur, top = ui->top;
    SDL_memset(ui, 0, sizeof *ui);
    if (!g_import[0] || !list_load()) {
        SDL_strlcpy(why, "NO AC2 MISSIONS IN THIS IMPORT: RE-IMPORT THE ARMORED CORE 2 DISC (SYSTEM > RE-IMPORT DISC).",
                    (size_t)why_size);
        return 0;
    }
    if (cur < g_list.count) { ui->cur = cur; ui->top = top; }   /* back where the player left it */
    return 1;
}

static void brief_open(gen2_missions_ui *ui) {
    SDL_free(g_brief_text);
    g_brief_text = NULL;
    ui->pages = 0;
    const acr_gen2_mission *m = &g_list.m[ui->cur];
    if (m->briefing[0]) {
        char path[1200];
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/missions/%s", g_import, m->briefing);
        g_brief_text = SDL_LoadFile(path, NULL);
        if (g_brief_text) ui->pages = acr_gen2_briefing_pages(g_brief_text, g_page, PAGES_MAX);
    }
    if (!ui->pages) { g_page[0] = "(No briefing in this import.)"; ui->pages = 1; }
    ui->page = 0;
    ui->brief = 1;
}

static int stage_there(int map) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/stages/%d/stage.toml", g_import, map);
    return SDL_GetPathInfo(path, NULL);
}

int gen2_missions_input(gen2_missions_ui *ui, garage_action a) {
    if (a == GA_NONE || !g_list.count) return a == GA_CANCEL ? GEN2M_LEAVE : GEN2M_STAY;
    ui->message[0] = '\0';
    if (ui->brief) {
        if (a == GA_CANCEL) { ui->brief = 0; return GEN2M_STAY; }
        if (a == GA_LEFT || a == GA_PREV_TAB || a == GA_UP) { if (ui->page > 0) --ui->page; return GEN2M_STAY; }
        if (a == GA_RIGHT || a == GA_NEXT_TAB || a == GA_DOWN || (a == GA_OK && ui->page + 1 < ui->pages)) {
            if (ui->page + 1 < ui->pages) ++ui->page;
            return GEN2M_STAY;
        }
        if (a == GA_OK || a == GA_START) {
            if (!stage_there(g_list.m[ui->cur].map)) {
                SDL_strlcpy(ui->message, "THIS MAP ISN'T IN THE IMPORT: RE-IMPORT THE AC2 DISC.", sizeof ui->message);
                return GEN2M_STAY;
            }
            ui->brief = 0;
            return GEN2M_FLY;
        }
        return GEN2M_STAY;
    }
    switch (a) {
    case GA_UP: ui->cur = (ui->cur + g_list.count - 1) % g_list.count; break;
    case GA_DOWN: ui->cur = (ui->cur + 1) % g_list.count; break;
    case GA_LEFT: case GA_PREV_TAB: ui->cur = ui->cur >= ROWS ? ui->cur - ROWS : 0; break;
    case GA_RIGHT: case GA_NEXT_TAB: ui->cur = ui->cur + ROWS < g_list.count ? ui->cur + ROWS : g_list.count - 1; break;
    case GA_OK: brief_open(ui); break;
    case GA_CANCEL: return GEN2M_LEAVE;
    default: break;
    }
    if (ui->cur < ui->top) ui->top = ui->cur;
    if (ui->cur >= ui->top + ROWS) ui->top = ui->cur - ROWS + 1;
    return GEN2M_STAY;
}

long gen2_missions_reward(int map) {
    for (int i = 0; i < g_list.count; ++i)
        if (g_list.m[i].map == map) return g_list.m[i].reward;
    return 0;
}

int gen2_missions_fly_stage(const gen2_missions_ui *ui) {
    if (ui->cur < 0 || ui->cur >= g_list.count) return -1;
    return DEMO_STAGE_AC2_BASE + g_list.m[ui->cur].map;
}

/* ---- drawing ---- */

static void credits(long v, char *out, size_t size) {
    char d[24];
    const int n = SDL_snprintf(d, sizeof d, "%ld", v);
    size_t o = 0;
    for (int i = 0; i < n && o + 2 < size; ++i) {
        if (i && (n - i) % 3 == 0) out[o++] = ',';
        out[o++] = d[i];
    }
    out[o] = '\0';
}

static void upper(const char *in, char *out, size_t size) {
    size_t o = 0;
    for (; *in && o + 1 < size; ++in) out[o++] = (*in >= 'a' && *in <= 'z') ? (char)(*in - 32) : *in;
    out[o] = '\0';
}

void gen2_missions_draw(gen2_missions_ui *ui, float hud_w) {
    char line[128], up[64];
    const float w = 600, lx = hud_w * 0.5f - w * 0.5f;
    const float top = UI_TOP + 8, h = UI_BOTTOM - top - 30;
    ui_back(hud_w);
    if (!g_list.count) {
        ui_header(hud_w, "AC2 MISSIONS", NULL, NULL);
        ui_footer(hud_w, "B BACK", "NO AC2 MISSIONS IN THIS IMPORT.");
        return;
    }
    const acr_gen2_mission *m = &g_list.m[ui->cur];
    upper(m->name, up, sizeof up);
    if (ui->brief) {
        SDL_snprintf(line, sizeof line, "PAGE %d / %d", ui->page + 1, ui->pages);
        ui_header(hud_w, "AC2 MISSIONS", up, line);
        ui_panel(lx, top, w, h);
        /* the page, line by line (AC2's own breaks; about 48 letters a line) */
        const char *p = g_page[ui->page < ui->pages ? ui->page : 0];
        float y = top + 16;
        while (p && *p && y < top + h - 20) {
            const char *nl = SDL_strchr(p, '\n');
            size_t len = nl ? (size_t)(nl - p) : SDL_strlen(p);
            if (len >= sizeof line) len = sizeof line - 1;
            SDL_memcpy(line, p, len);
            line[len] = '\0';
            acr_hud_text_size(lx + 24, y, line, 10, UI_WHITE, 255);
            y += 18;
            p = nl ? nl + 1 : NULL;
        }
        const int last = ui->page + 1 >= ui->pages;
        ui_footer(hud_w, last ? "A FLY THE MAP   LEFT PAGE BACK   B LIST" : "A / RIGHT NEXT PAGE   LEFT BACK   B LIST",
                  ui->message[0] ? ui->message
                  : last ? "FOR NOW THE MAP ONLY: THE ENEMIES AND RADIO COME IN THE NEXT UPDATE." : NULL);
        return;
    }
    SDL_snprintf(line, sizeof line, "%d MISSIONS", g_list.count);
    ui_header(hud_w, "AC2 MISSIONS", NULL, line);
    const float lw = 330, rx = lx + lw + 12, rw = w - lw - 12;
    ui_panel(lx, top, lw, h);
    ui_panel(rx, top, rw, h);
    for (int r = 0; r < ROWS && ui->top + r < g_list.count; ++r) {
        const int i = ui->top + r;
        const float y = top + 10 + r * 24.0f;
        SDL_snprintf(line, sizeof line, "%02d", i + 1);
        upper(g_list.m[i].name, up, sizeof up);
        if (i == ui->cur) {
            ui_select(lx + 4, y - 6, lw - 8, 22);
            acr_hud_text_size(lx + 10, y, line, 10, UI_HILITE, 255);
            acr_hud_text_size(lx + 40, y, up, 10, UI_HILITE, 255);
        } else {
            acr_hud_text_size(lx + 10, y, line, 10, UI_DIM, 255);
            acr_hud_text_size(lx + 40, y, up, 10, UI_WHITE, 255);
        }
    }
    float y = top + 12;
    upper(m->name, up, sizeof up);
    acr_hud_text_size(rx + 10, y, up, 10, UI_HILITE, 255);
    y += 28;
    credits(m->advance, line, sizeof line);
    acr_hud_text_size(rx + 10, y, "ADVANCE", 9, UI_DIM, 255);
    acr_hud_text_size(rx + 120, y, line, 9, UI_WHITE, 255);
    y += 20;
    credits(m->reward, line, sizeof line);
    acr_hud_text_size(rx + 10, y, "REWARD", 9, UI_DIM, 255);
    acr_hud_text_size(rx + 120, y, line, 9, UI_WHITE, 255);
    y += 20;
    SDL_snprintf(line, sizeof line, "%d", m->step);
    acr_hud_text_size(rx + 10, y, "STORY STEP", 9, UI_DIM, 255);
    acr_hud_text_size(rx + 120, y, line, 9, UI_WHITE, 255);
    y += 20;
    if (m->fixed) { acr_hud_text_size(rx + 10, y, "A STORY MISSION", 9, UI_GOOD, 255); y += 20; }
    y += 12;
    acr_hud_text_size(rx + 10, y, "THE MAP FLIES NOW. ITS", 8, UI_DIM, 255);
    acr_hud_text_size(rx + 10, y + 14, "ENEMIES, RADIO AND GOALS", 8, UI_DIM, 255);
    acr_hud_text_size(rx + 10, y + 28, "COME IN THE NEXT UPDATES.", 8, UI_DIM, 255);
    ui_footer(hud_w, "A BRIEFING   LEFT/RIGHT PAGE   B BACK", ui->message[0] ? ui->message : NULL);
}
