#include "settings.h"
#include "battle_hud.h"
#include "hud_look.h"
#include "ui_style.h"

#include <SDL3/SDL.h>

#include <string.h>

#include "../../render/acr_render.h"
#include "../../gen1/acr_gen1_ai.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE

/* The standard settings, in one place (2026-11-30: the list here was two
 * values short of the struct, so a copy that had never had MAP SIDE changed
 * started on the old mirrored maps while SETTINGS showed "standard" as AS ON
 * DISC; two such copies fell out of step online at the first check). */
#define SETTINGS_STANDARD { 0, 1, 0, 1, 7, 7, 7, 0, 0, 0, 1, HUD_LOOK_GREEN, HUD_LOOK_SIGHT_SMALL, 1 }
game_settings g_settings = SETTINGS_STANDARD;

static const int k_sizes[SETTINGS_WINDOW_SIZES][2] = {
    { 960, 540 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 },
};

void settings_window_size(int index, int *w, int *h) {
    if (index < 0 || index >= SETTINGS_WINDOW_SIZES) index = 1;
    *w = k_sizes[index][0];
    *h = k_sizes[index][1];
}

void settings_defaults(void) {
    const game_settings d = SETTINGS_STANDARD;
    g_settings = d;
}

/* ---- file ---- */

static void file_path(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_SETTINGS");
    if (env && env[0]) { SDL_strlcpy(out, env, size); return; }
    char *pref = SDL_GetPrefPath("Hatdagger", "Armored-CoreR");
    SDL_snprintf(out, size, "%ssettings.toml", pref ? pref : "");
    SDL_free(pref);
}

static int file_value(const char *t, const char *key, int fallback, int lo, int hi) {
    const size_t n = SDL_strlen(key);
    for (const char *p = t; p && *p; ) {
        if (!SDL_strncmp(p, key, n) && (p[n] == ' ' || p[n] == '=')) {
            const char *v = p + n;
            while (*v == ' ' || *v == '=') ++v;
            const int x = SDL_atoi(v);
            return x >= lo && x <= hi ? x : fallback;
        }
        p = SDL_strchr(p, '\n');
        if (p) ++p;
    }
    return fallback;
}

void settings_load(void) {
    char path[1200];
    file_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    if (!t) return;
    game_settings *s = &g_settings;
    s->fullscreen = file_value(t, "fullscreen", s->fullscreen, 0, 1);
    s->window = file_value(t, "window_size", s->window, 0, SETTINGS_WINDOW_SIZES - 1);
    s->hud_wide = file_value(t, "hud_wide", s->hud_wide, 0, 1);
    s->smooth_anim = file_value(t, "smooth_animation", s->smooth_anim, 0, 1);
    s->fx_volume = file_value(t, "fight_volume", s->fx_volume, 0, 10);
    s->menu_volume = file_value(t, "menu_volume", s->menu_volume, 0, 10);
    s->music_volume = file_value(t, "music_volume", s->music_volume, 0, 10);
    s->ai_utility = file_value(t, "ai_utility", s->ai_utility, 0, 1);
    s->ai_style = file_value(t, "ai_style", s->ai_style, 0, 2);
    s->gen2_test = file_value(t, "gen2_test_opponent", s->gen2_test, 0, 2);
    /* "maps_as_on_disc", not the older "map_side": until 2026-11-30 every visit to
     * SETTINGS wrote map_side = 0 (the short list above), so that line says
     * nothing about what the player chose and is no longer read. */
    s->world_mirror = file_value(t, "maps_as_on_disc", s->world_mirror, 0, 1);
    s->hud_color = file_value(t, "hud_color", s->hud_color, 0, HUD_LOOK_COLORS - 1);
    s->lock_sight = file_value(t, "lock_sight", s->lock_sight, 0, HUD_LOOK_SIGHTS - 1);
    s->autosave = file_value(t, "auto_save", s->autosave, 0, 1);
#if !ACR_GEN2
    s->gen2_test = 0;   /* release gate: Gen 2 test AC hidden */
#endif
    SDL_free(t);
}

int settings_save(void) {
    char path[1200], text[1800];
    file_path(path, sizeof path);
    int w, h;
    settings_window_size(g_settings.window, &w, &h);
    const int n = SDL_snprintf(text, sizeof text,
        "# Armored-CoreR settings (SYSTEM > SETTINGS writes this).\n"
        "fullscreen       = %d   # 0 window, 1 fullscreen\n"
        "window_size      = %d   # %dx%d\n"
        "hud_wide         = %d   # fight HUD: 0 4:3, 1 wide\n"
        "smooth_animation = %d   # 1 smooth, 0 stepped\n"
        "fight_volume     = %d   # 0..10\n"
        "menu_volume      = %d   # 0..10\n"
        "music_volume     = %d   # 0..10\n"
        "ai_utility       = %d   # 0 original arena AI, 1 ACR utility brain (hard) everywhere\n"
        "ai_style         = %d   # original AI: 0 each opponent's own disc, 1 Phantasma, 2 Master of Arena\n"
        "gen2_test_opponent = %d # AC TEST opponent: 0 Gen 1, 1 AC2 test AC still, 2 AC2 test AC with AI (Gen 2)\n"
        "maps_as_on_disc  = %d   # 1 maps as on the discs (standard), 0 the old mirrored maps (before 2026-11-29)\n"
        "hud_color        = %d   # fight HUD colour in place of green: 0 green, 1 cyan, 2 blue, 3 purple, 4 pink, 5 white\n"
        "lock_sight       = %d   # FCS lock sight: 0 small (the game's), 1 medium, 2 large (thicker inward, same lock area)\n"
        "auto_save        = %d   # 1 the game saves by itself, 0 only DATA > SAVE writes the save\n",
        g_settings.fullscreen, g_settings.window, w, h, g_settings.hud_wide, g_settings.smooth_anim,
        g_settings.fx_volume, g_settings.menu_volume, g_settings.music_volume, g_settings.ai_utility, g_settings.ai_style, g_settings.gen2_test,
        g_settings.world_mirror, g_settings.hud_color, g_settings.lock_sight, g_settings.autosave);
    return n > 0 && n < (int)sizeof text && SDL_SaveFile(path, text, (size_t)n);
}

/* ---- the page ---- */

enum { V_FULLSCREEN, V_WINDOW, V_HUD, V_HUD_COLOR, V_SIGHT, V_ANIM, V_MIRROR, V_COUNT };
enum { A_FIGHT, A_MENU, A_MUSIC, A_COUNT };
#ifndef ACR_GEN2
#define ACR_GEN2 0
#endif
/* TEST OPPONENT (Gen 2 test AC) only with the ACR_GEN2 build option. */
enum { I_BRAIN, I_STYLE, I_GEN2, I_ALL };
#define I_COUNT (ACR_GEN2 ? I_ALL : I_GEN2)

static int rows(const settings_ui *ui) {
    return (ui->page == SETTINGS_PAGE_AI ? I_COUNT : ui->page ? A_COUNT : V_COUNT) + 2;   /* + STANDARD, BACK */
}   /* + STANDARD, BACK */

void settings_open(settings_ui *ui, int page) {
    memset(ui, 0, sizeof *ui);
    ui->page = page;
}

static void say(settings_ui *ui, const char *t) {
    SDL_strlcpy(ui->message, t, sizeof ui->message);
    ui->message_ms = 2500;
}

/* Left / right (or OK) changes the row's value. */
static void change(settings_ui *ui, int dir) {
    game_settings *s = &g_settings;
    if (ui->page == 0) {
        switch (ui->cur) {
        case V_FULLSCREEN: s->fullscreen = !s->fullscreen; break;
        case V_WINDOW: s->window = (s->window + dir + SETTINGS_WINDOW_SIZES) % SETTINGS_WINDOW_SIZES; break;
        case V_HUD: s->hud_wide = !s->hud_wide; break;
        case V_HUD_COLOR: s->hud_color = (s->hud_color + dir + HUD_LOOK_COLORS) % HUD_LOOK_COLORS; break;
        case V_SIGHT: s->lock_sight = (s->lock_sight + dir + HUD_LOOK_SIGHTS) % HUD_LOOK_SIGHTS; break;
        case V_ANIM: s->smooth_anim = !s->smooth_anim; break;
        case V_MIRROR: s->world_mirror = !s->world_mirror; break;
        default: return;
        }
    } else if (ui->page == SETTINGS_PAGE_AI) {
        if (ui->cur == I_BRAIN) s->ai_utility = !s->ai_utility;
        else if (ui->cur == I_STYLE) s->ai_style = (s->ai_style + dir + 3) % 3;
        else s->gen2_test = (s->gen2_test + dir + 3) % 3;
    } else {
        int *v = ui->cur == A_FIGHT ? &s->fx_volume : ui->cur == A_MENU ? &s->menu_volume : &s->music_volume;
        *v = SDL_clamp(*v + dir, 0, 10);
    }
    ui->apply = 1;
    settings_save();
}

int settings_input(settings_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    const int n = rows(ui), values = n - 2;
    if (a == GA_UP) ui->cur = (ui->cur + n - 1) % n;
    if (a == GA_DOWN) ui->cur = (ui->cur + 1) % n;
    if (a == GA_CANCEL) { settings_save(); return 1; }
    if (ui->cur < values) {
        if (a == GA_LEFT) change(ui, -1);
        if (a == GA_RIGHT || a == GA_OK) change(ui, 1);
        return 0;
    }
    if (a != GA_OK) return 0;
    if (ui->cur == values) {   /* STANDARD: this page's defaults */
        const game_settings d = SETTINGS_STANDARD;
        if (ui->page == SETTINGS_PAGE_AI) {
            g_settings.ai_utility = d.ai_utility; g_settings.ai_style = d.ai_style; g_settings.gen2_test = d.gen2_test;
        } else if (ui->page == 0) {
            g_settings.fullscreen = d.fullscreen; g_settings.window = d.window;
            g_settings.hud_wide = d.hud_wide; g_settings.smooth_anim = d.smooth_anim;
            g_settings.world_mirror = d.world_mirror;
            g_settings.hud_color = d.hud_color; g_settings.lock_sight = d.lock_sight;
        } else {
            g_settings.fx_volume = d.fx_volume; g_settings.menu_volume = d.menu_volume; g_settings.music_volume = d.music_volume;
        }
        ui->apply = 1;
        settings_save();
        say(ui, "BACK TO THE STANDARD SETTINGS.");
        return 0;
    }
    settings_save();
    return 1;
}

static void bar(float x, float y, int v, int sel) {
    for (int i = 0; i < 10; ++i) {
        const int on = i < v;
        acr_hud_rect(x + i * 12.0f, y, 9, 9, on ? (sel ? 255 : 200) : 50, on ? (sel ? 220 : 210) : 60,
                     on ? (sel ? 120 : 220) : 70, 255, 1);
    }
}

/* DISPLAY: a sample of the fight HUD under the page, as set: the lock
 * sight (its real line and band) with no lock, in the HUD's colour with
 * AP digits inside, and locked, in red (red is never changed). */
static void hud_sample(float x, float y) {
    const float w = 250, h = 76;
    acr_hud_rect(x, y, w, h, 6, 10, 12, 255, 1);
    const int was = hud_look_color();
    hud_look_set_color(g_settings.hud_color);
    for (int k = 0; k < 2; ++k) {
        const float cx = x + w * (k ? 0.75f : 0.25f), cy = y + h * 0.5f, sw = 50, sh = 28, cut = 10;
        const float hx[8] = { cx - sw + cut, cx + sw - cut, cx + sw, cx + sw, cx + sw - cut, cx - sw + cut, cx - sw, cx - sw };
        const float hy[8] = { cy + sh, cy + sh, cy + sh - cut, cy - sh + cut, cy - sh, cy - sh, cy - sh + cut, cy + sh - cut };
        battle_hud_sight(hx, hy, hud_look_sight_width(g_settings.lock_sight, 1.0f), k);
        uint8_t c[3] = { 255, 60, 50 };
        if (!k) hud_look_tint(58, 214, 58, c);
        const char *t = k ? "LOCK" : "8000";
        acr_hud_text_size(cx - 24, cy - 6, t, 12, c[0], c[1], c[2], 255);
    }
    hud_look_set_color(was);
}

void settings_draw(settings_ui *ui, float hud_w, int elapsed_ms) {
    if (ui->message_ms > 0) ui->message_ms -= elapsed_ms;
    const float w = 460, lx = hud_w * 0.5f - w * 0.5f;
    const int n = rows(ui), values = n - 2;
    ui_back(hud_w);
    ui_header(hud_w, "SYSTEM", ui->page == SETTINGS_PAGE_AI ? "AI PILOTS" : ui->page ? "SOUND" : "DISPLAY", NULL);
    ui_panel(lx, 40, w, 50 + n * 22.0f);
    static const char *const k_video[V_COUNT] = { "DISPLAY", "WINDOW SIZE", "FIGHT HUD", "HUD COLOR", "LOCK SIGHT", "ANIMATION", "MAP SIDE" };
    static const char *const k_audio[A_COUNT] = { "FIGHT SOUNDS", "MENU SOUNDS", "MUSIC" };
    static const char *const k_ai[I_ALL] = { "AI BRAIN", "AI STYLE", "TEST OPPONENT" };
    char line[64];
    for (int r = 0; r < n; ++r) {
        const float y = 56 + r * 22.0f;
        const int sel = r == ui->cur;
        if (sel) ui_select(lx + 8, y - 4, w - 16, 16);
        const char *label = r < values ? (ui->page == SETTINGS_PAGE_AI ? k_ai[r] : ui->page ? k_audio[r] : k_video[r])
                                       : r == values ? "STANDARD SETTINGS" : "BACK";
        acr_hud_text(lx + 16, y, label, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        if (r >= values) continue;
        const char *value = line;
        if (ui->page == SETTINGS_PAGE_AI) {
            if (r == I_BRAIN) SDL_snprintf(line, sizeof line, "< %s >", acr_gen1_ai_brain_name(g_settings.ai_utility ? ACR_GEN1_BRAIN_UTILITY : ACR_GEN1_BRAIN_ORIGINAL));
            else if (r == I_STYLE) SDL_snprintf(line, sizeof line, "< %s >", acr_gen1_ai_style_name(g_settings.ai_style));
            else SDL_snprintf(line, sizeof line, "< %s >", g_settings.gen2_test == 2 ? "GEN 2 TEST AC, AI" : g_settings.gen2_test ? "GEN 2 TEST AC, STILL" : "GEN 1");
            acr_hud_text(lx + 160, y, line, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        if (ui->page) {
            const int v = r == A_FIGHT ? g_settings.fx_volume : r == A_MENU ? g_settings.menu_volume : g_settings.music_volume;
            bar(lx + 220, y - 1, v, sel);
            SDL_snprintf(line, sizeof line, "%2d", v);
            acr_hud_text(lx + 352, y, line, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        switch (r) {
        case V_FULLSCREEN: value = g_settings.fullscreen ? "< FULLSCREEN >" : "< WINDOW >"; break;
        case V_WINDOW: {
            int ww, hh;
            settings_window_size(g_settings.window, &ww, &hh);
            SDL_snprintf(line, sizeof line, "< %d X %d >", ww, hh);
            break;
        }
        case V_HUD: value = g_settings.hud_wide ? "< WIDE >" : "< 4:3 >"; break;
        case V_HUD_COLOR: SDL_snprintf(line, sizeof line, "< %s >", hud_look_color_name(g_settings.hud_color)); break;
        case V_SIGHT: SDL_snprintf(line, sizeof line, "< %s >", hud_look_sight_name(g_settings.lock_sight)); break;
        case V_MIRROR: value = g_settings.world_mirror ? "< AS ON DISC >" : "< OLD MIRROR >"; break;
        default: value = g_settings.smooth_anim ? "< SMOOTH >" : "< STEPPED >"; break;
        }
        acr_hud_text(lx + 220, y, value, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
    }
    const float fy = 56 + n * 22.0f + 6;
    ui_footer(hud_w, "UP/DOWN CHOOSE   LEFT/RIGHT CHANGE   B BACK (SAVED)", ui->message_ms > 0 ? ui->message : NULL);
    if (ui->page == SETTINGS_PAGE_AI) {
        /* what the choice means, in two short lines */
        if (ui->cur == I_GEN2)
            acr_hud_text(lx + 16, fy, g_settings.gen2_test == 2 ? "AC TEST: AC2 TEST AC FLOWN BY THE AI, AC2 MOVEMENT."
                                     : g_settings.gen2_test ? "AC TEST: AC2 TEST AC AS A STILL TARGET."
                                                                 : "AC TEST: THE USUAL GEN 1 OPPONENT.", DIM);
        else if (g_settings.ai_utility)
            acr_hud_text(lx + 16, fy, "UTILITY: THIS PROJECT'S OWN BRAIN, MUCH HARDER.", DIM);
        else
            acr_hud_text(lx + 16, fy, acr_gen1_ai_style_note(g_settings.ai_style), DIM);
    }
    if (ui->page == 0) hud_sample(hud_w * 0.5f - 125, 40 + 50 + n * 22.0f + 10);
    if (ui->page == 0 && ui->cur == V_HUD_COLOR)
        acr_hud_text(lx + 16, fy, "HUD COLOR: IN PLACE OF THE HUD'S GREEN. RED STAYS RED.", DIM);
    else if (ui->page == 0 && ui->cur == V_SIGHT)
        acr_hud_text(lx + 16, fy, "LOCK SIGHT: THICKER INWARD. THE LOCK AREA IS THE SAME.", DIM);
    else if (ui->page == 0 && ui->cur == V_MIRROR)
        acr_hud_text(lx + 16, fy, "MAP SIDE: FROM THE NEXT FIGHT OR STAGE LOADED.", DIM);
    else if (ui->page == 0 && g_settings.fullscreen)
        acr_hud_text(lx + 16, fy, "WINDOW SIZE APPLIES WHEN IN A WINDOW.", DIM);
}
