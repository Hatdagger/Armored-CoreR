#include "settings.h"
#include "pref_path.h"
#include "battle_hud.h"
#include "hud_look.h"
#include "ui_style.h"
#include "gen2_ac.h"
#include "aim_assist.h"
#include "../../render/acr_vision.h"

#include <SDL3/SDL.h>

#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
/* The hint line under the rows: the footer's message yellow (2026-12-07:
 * UI_DIM grey could hardly be read on the panel at 480 lines). */
#define HINT 0xff, 0xd2, 0x7a

/* The standard settings, in one place (2026-11-30: the list here was two
 * values short of the struct, so a copy that had never had MAP SIDE changed
 * started on the old mirrored maps while SETTINGS showed "standard" as AS ON
 * DISC; two such copies fell out of step online at the first check). */
/* 2026-12-08: VISUALS UPGRADED (every GRAPHICS look on) is the standard, owner's ask. */
#define SETTINGS_STANDARD { .fullscreen = 0, .window = 1, .hud_wide = 0, .smooth_anim = 1,                       \
    .fx_volume = 7, .menu_volume = 7, .music_volume = 7, .vibration = 7, .world_mirror = 1,                                      \
    .hud_color = HUD_LOOK_GREEN, .lock_sight = HUD_LOOK_SIGHT_SMALL, .autosave = 1, .antialias = 1,              \
    .visuals = 1, .ac_lighting = 1, .flash_lights = 1, .glow = 1, .shadows = 1, .contrails = 1,                  \
    .landing_dust = 1, .boost_dust = 1, .damage_smoke = 1, .splashes = 1, .heat_haze = 1, .fight_intro = 1, .title_screen = 2, .player_emblems = 1, \
    .gen2_pilot = SETTINGS_GEN2_PILOT_GARAGE }
game_settings g_settings = SETTINGS_STANDARD;

static const int k_sizes[SETTINGS_WINDOW_SIZES][2] = {
    { 960, 540 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 },
};

void settings_window_size(int index, int *w, int *h) {
    if (index < 0 || index >= SETTINGS_WINDOW_SIZES) index = 1;
    *w = k_sizes[index][0];
    *h = k_sizes[index][1];
}

static const int k_render_h[SETTINGS_RENDER_SCALES] = { 0, 1080, 720, 480 };
static const int k_cap_fps[SETTINGS_FRAME_CAPS] = { 0, 60, 30 };

int settings_render_height(int render_scale) {
    return render_scale >= 0 && render_scale < SETTINGS_RENDER_SCALES ? k_render_h[render_scale] : 0;
}

int settings_frame_cap_fps(int frame_cap) {
    return frame_cap >= 0 && frame_cap < SETTINGS_FRAME_CAPS ? k_cap_fps[frame_cap] : 0;
}

/* VISUALS (2026-12-08): one row for every look beyond the disc's. To give
 * one of them its own row again (say one turns out costly on some machine),
 * take it out of this list and back into the page (docs/GRAPHICS.md). */
void settings_visuals(void) {
    game_settings *s = &g_settings;
    const int v = s->visuals ? 1 : 0;
    s->ac_lighting = s->flash_lights = s->glow = s->shadows = s->contrails = v;
    s->landing_dust = s->boost_dust = s->damage_smoke = s->splashes = s->heat_haze = v;
}

void settings_defaults(void) {
    const game_settings d = SETTINGS_STANDARD;
    g_settings = d;
}

/* ---- file ---- */

static void file_path(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_SETTINGS");
    if (env && env[0]) { SDL_strlcpy(out, env, size); return; }
    char *pref = acr_pref_path();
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
    /* ai_utility / ai_style are no longer read (2026-12-03, user: the player
     * doesn't need to set the AI): computer pilots always fly the original
     * brain in each opponent's own disc style. A settings.toml that still has
     * those lines is ignored there, so an old ai_utility = 1 can't stick. */
    s->gen2_test = file_value(t, "gen2_test_opponent", s->gen2_test, 0, 2);
    s->gen2_opponent = file_value(t, "gen2_opponent", s->gen2_opponent, 0, 71);   /* ACR_GEN2_ROSTER_MAX - 1 */
    s->gen2_pilot = file_value(t, "gen2_pilot", s->gen2_pilot, 0, SETTINGS_GEN2_PILOT_GARAGE);   /* 0 your AC, roster + 1, 255 garage */
    if (s->gen2_pilot > 72 && s->gen2_pilot != SETTINGS_GEN2_PILOT_GARAGE) s->gen2_pilot = SETTINGS_GEN2_PILOT_GARAGE;
    /* "maps_as_on_disc", not the older "map_side": until 2026-11-30 every visit to
     * SETTINGS wrote map_side = 0 (the short list above), so that line says
     * nothing about what the player chose and is no longer read. */
    s->world_mirror = file_value(t, "maps_as_on_disc", s->world_mirror, 0, 1);
    s->hud_color = file_value(t, "hud_color", s->hud_color, 0, HUD_LOOK_COLORS - 1);
    s->lock_sight = file_value(t, "lock_sight", s->lock_sight, 0, HUD_LOOK_SIGHTS - 1);
    s->autosave = file_value(t, "auto_save", s->autosave, 0, 1);
    s->vibration = file_value(t, "vibration", s->vibration, 0, 10);
    s->render_scale = file_value(t, "render_scale", s->render_scale, 0, SETTINGS_RENDER_SCALES - 1);
    s->antialias = file_value(t, "anti_aliasing", s->antialias, 0, 1);
    s->frame_cap = file_value(t, "frame_rate", s->frame_cap, 0, SETTINGS_FRAME_CAPS - 1);
    /* VISUALS (2026-12-08). The older one-a-look lines (ac_lighting, glow,
     * shadows, ... heat_haze) are no longer read: every visit to SETTINGS
     * wrote them all as 0 while 0 was the standard, so they say nothing about
     * what the player chose, and reading them would keep almost every older
     * copy on the original look. Such a file loads as UPGRADED. */
    s->visuals = file_value(t, "visuals", s->visuals, 0, 1);
    s->fight_intro = file_value(t, "fight_intro", s->fight_intro, 0, 1);
    s->title_screen = file_value(t, "title_screen", s->title_screen, 0, 2);
    s->player_emblems = file_value(t, "player_emblems", s->player_emblems, 0, 1);
    s->color_vision = file_value(t, "color_vision", s->color_vision, 0, ACR_VISION_COUNT - 1);
    s->text_style = file_value(t, "text_style", s->text_style, 0, ACR_TEXT_STYLES - 1);
    s->aim_assist = file_value(t, "aim_assist", s->aim_assist, 0, AIM_ASSIST_LEVELS - 1);
#if !ACR_GEN2
    s->gen2_test = 0;   /* release gate: Gen 2 test AC hidden */
    s->gen2_opponent = 0;
    s->gen2_pilot = 0;
#endif
    SDL_free(t);
    settings_visuals();
}

int settings_save(void) {
    char path[1200], text[4200];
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
        "vibration        = %d   # controller shake on hits: 0 off .. 10\n"
        "gen2_test_opponent = %d # AC TEST opponent: 0 Gen 1, 1 AC2 test AC still, 2 AC2 test AC with AI (Gen 2)\n"
        "maps_as_on_disc  = %d   # 1 maps as on the discs (standard), 0 the old mirrored maps (before 2026-11-29)\n"
        "hud_color        = %d   # fight HUD colour in place of green: 0 green, 1 cyan, 2 blue, 3 purple, 4 pink, 5 white\n"
        "lock_sight       = %d   # FCS lock sight: 0 small (the game's), 1 medium, 2 large (thicker inward, same lock area)\n"
        "auto_save        = %d   # 1 the game saves by itself, 0 only DATA > SAVE writes the save\n"
        "render_scale     = %d   # 3D resolution: 0 full, 1 1080, 2 720, 3 480 lines at most (menus and HUD stay full)\n"
        "anti_aliasing    = %d   # 1 on, 0 off (from the next start)\n"
        "frame_rate       = %d   # 0 the screen's own, 1 60 at most, 2 30 at most\n"
        "visuals          = %d   # 1 upgraded (disc lighting, flash lights, glow, AC shadows, contrails, dust, smoke, splashes, heat haze), 0 original (none of them)\n"
        "fight_intro      = %d   # 1 a skippable intro before READY (Arena, VS), 0 straight to READY\n"
        "title_screen     = %d   # 2 intro movie + title screen (demos when idle), 1 title screen only, 0 straight to the hub\n"
        "player_emblems   = %d   # 1 other players' emblems show on their ACs online (their own pictures too), 0 not\n"
        "gen2_opponent    = %d   # GEN 2 TEST's AC2 opponent: its place in the import's gen2/ac2/acs.toml (0 the test AC)\n"
        "gen2_pilot       = %d   # GEN 2 TEST: what you fly: 0 your own AC, 255 your GEN 2 GARAGE AC, else 1 + the AC2 AC's place in acs.toml (AC2 ARENA: not 0 = your GEN 2 GARAGE AC)\n"
        "color_vision     = %d   # HUD and menu colours: 0 standard, 1 red-green safe, 2 blue-yellow safe\n"
        "text_style       = %d   # 0 standard, 1 bold with a shadow, 2 large (bigger, bold, shadow)\n"
        "aim_assist       = %d   # 0 off, 1 low, 2 medium, 3 high (never online, split-screen versus or AI pilot training)\n",
        g_settings.fullscreen, g_settings.window, w, h, g_settings.hud_wide, g_settings.smooth_anim,
        g_settings.fx_volume, g_settings.menu_volume, g_settings.music_volume, g_settings.vibration, g_settings.gen2_test,
        g_settings.world_mirror, g_settings.hud_color, g_settings.lock_sight, g_settings.autosave,
        g_settings.render_scale, g_settings.antialias, g_settings.frame_cap, g_settings.visuals, g_settings.fight_intro, g_settings.title_screen, g_settings.player_emblems, g_settings.gen2_opponent,
        g_settings.gen2_pilot, g_settings.color_vision, g_settings.text_style, g_settings.aim_assist);
    return n > 0 && n < (int)sizeof text && acr_save_file(path, text, (size_t)n);
}

/* ---- the page ---- */

enum { V_FULLSCREEN, V_WINDOW, V_HUD, V_HUD_COLOR, V_SIGHT, V_ANIM, V_MIRROR, V_SCALE, V_AA, V_FPS, V_COUNT };
enum { A_FIGHT, A_MENU, A_MUSIC, A_VIBRATION, A_COUNT };
/* GRAPHICS (2026-12-07, docs/GRAPHICS.md; one VISUALS row since 2026-12-08) */
enum { G_VISUALS, G_INTRO, G_TITLE, G_EMBLEMS, G_COUNT };
/* ACCESSIBILITY (2026-12-17, docs/ACCESSIBILITY.md) */
enum { X_VISION, X_TEXT, X_AIM, X_COUNT };
#ifndef ACR_GEN2
#define ACR_GEN2 0
#endif
/* Page 2 (SETTINGS_PAGE_AI): AI BRAIN and AI STYLE were taken off
 * (2026-12-03); what's left is TEST OPPONENT (Gen 2 test AC), only with the
 * ACR_GEN2 build option. Gen 1 builds don't list the page at all (garage.c). */
enum { I_GEN2, I_GEN2_AC, I_GEN2_PILOT, I_ALL };   /* [Gen2] TEST OPPONENT, GEN 2 OPPONENT (roadmap step 2), GEN 2 PILOT (B1) */
#define I_COUNT (ACR_GEN2 ? I_ALL : 0)

static int rows(const settings_ui *ui) {
    return (ui->page == SETTINGS_PAGE_ACCESS ? X_COUNT : ui->page == SETTINGS_PAGE_GRAPHICS ? G_COUNT : ui->page == SETTINGS_PAGE_AI ? I_COUNT : ui->page ? A_COUNT : V_COUNT) + 2;   /* + STANDARD, BACK */
}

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
        case V_SCALE: s->render_scale = (s->render_scale + dir + SETTINGS_RENDER_SCALES) % SETTINGS_RENDER_SCALES; break;
        case V_AA: s->antialias = !s->antialias; break;
        case V_FPS: s->frame_cap = (s->frame_cap + dir + SETTINGS_FRAME_CAPS) % SETTINGS_FRAME_CAPS; break;
        default: return;
        }
    } else if (ui->page == SETTINGS_PAGE_AI) {
        if (ui->cur == I_GEN2_AC) {
            const int n = gen2_roster_count() > 0 ? gen2_roster_count() : 1;
            s->gen2_opponent = (s->gen2_opponent + dir + n) % n;
        } else if (ui->cur == I_GEN2_PILOT) {   /* [Gen2] B1: YOUR AC, the GEN 2 GARAGE AC, then each AC2 AC */
            const int n = (gen2_roster_count() > 0 ? gen2_roster_count() : 1) + 2;
            int k = s->gen2_pilot == SETTINGS_GEN2_PILOT_GARAGE ? 1 : s->gen2_pilot > 0 ? s->gen2_pilot + 1 : 0;
            k = (k + dir + n) % n;
            s->gen2_pilot = k == 1 ? SETTINGS_GEN2_PILOT_GARAGE : k > 1 ? k - 1 : 0;
        } else {
            s->gen2_test = (s->gen2_test + dir + 3) % 3;
        }
    } else if (ui->page == SETTINGS_PAGE_ACCESS) {
        switch (ui->cur) {
        case X_VISION: s->color_vision = (s->color_vision + dir + ACR_VISION_COUNT) % ACR_VISION_COUNT; break;
        case X_TEXT: s->text_style = (s->text_style + dir + ACR_TEXT_STYLES) % ACR_TEXT_STYLES; break;
        case X_AIM: s->aim_assist = (s->aim_assist + dir + AIM_ASSIST_LEVELS) % AIM_ASSIST_LEVELS; break;
        default: return;
        }
        /* seen at once on this page (main.c applies it too) */
        acr_hud_set_vision(s->color_vision);
        acr_hud_set_text_style(s->text_style);
    } else if (ui->page == SETTINGS_PAGE_GRAPHICS) {
        switch (ui->cur) {
        case G_VISUALS: s->visuals = !s->visuals; settings_visuals(); break;
        case G_INTRO: s->fight_intro = !s->fight_intro; break;
        case G_TITLE: s->title_screen = (s->title_screen + dir + 3) % 3; break;
        case G_EMBLEMS: s->player_emblems = !s->player_emblems; break;
        default: return;
        }
    } else {
        int *v = ui->cur == A_FIGHT ? &s->fx_volume : ui->cur == A_MENU ? &s->menu_volume : ui->cur == A_MUSIC ? &s->music_volume : &s->vibration;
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
            g_settings.gen2_test = d.gen2_test;
            g_settings.gen2_opponent = d.gen2_opponent;
            g_settings.gen2_pilot = d.gen2_pilot;
        } else if (ui->page == SETTINGS_PAGE_ACCESS) {
            g_settings.color_vision = d.color_vision;
            g_settings.text_style = d.text_style;
            g_settings.aim_assist = d.aim_assist;
            acr_hud_set_vision(d.color_vision);
            acr_hud_set_text_style(d.text_style);
        } else if (ui->page == SETTINGS_PAGE_GRAPHICS) {
            g_settings.visuals = d.visuals;
            settings_visuals();
            g_settings.fight_intro = d.fight_intro;
            g_settings.title_screen = d.title_screen;
            g_settings.player_emblems = d.player_emblems;
        } else if (ui->page == 0) {
            g_settings.fullscreen = d.fullscreen; g_settings.window = d.window;
            g_settings.hud_wide = d.hud_wide; g_settings.smooth_anim = d.smooth_anim;
            g_settings.world_mirror = d.world_mirror;
            g_settings.hud_color = d.hud_color; g_settings.lock_sight = d.lock_sight;
            g_settings.render_scale = d.render_scale; g_settings.antialias = d.antialias;
            g_settings.frame_cap = d.frame_cap;
        } else {
            g_settings.fx_volume = d.fx_volume; g_settings.menu_volume = d.menu_volume; g_settings.music_volume = d.music_volume;
            g_settings.vibration = d.vibration;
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
    ui_header(hud_w, "SYSTEM", ui->page == SETTINGS_PAGE_ACCESS ? "ACCESSIBILITY" : ui->page == SETTINGS_PAGE_GRAPHICS ? "GRAPHICS" : ui->page == SETTINGS_PAGE_AI ? "TEST OPPONENT" : ui->page ? "SOUND" : "DISPLAY", NULL);
    /* DISPLAY has 10 rows (2026-12-07): a little closer together, so the
     * HUD sample still fits above the bottom bezel at 480 lines */
    const float step = ui->page == 0 ? 20.0f : 22.0f;
    ui_panel(lx, 40, w, 50 + n * step);
    static const char *const k_video[V_COUNT] = { "DISPLAY", "WINDOW SIZE", "FIGHT HUD", "HUD COLOR", "LOCK SIGHT", "ANIMATION", "MAP SIDE",
                                                  "3D RESOLUTION", "ANTI-ALIASING", "FRAME RATE" };
    static const char *const k_audio[A_COUNT] = { "FIGHT SOUNDS", "MENU SOUNDS", "MUSIC", "VIBRATION" };
    static const char *const k_ai[I_ALL] = { "TEST OPPONENT", "GEN 2 OPPONENT", "GEN 2 PILOT" };
    static const char *const k_gfx[G_COUNT] = { "VISUALS", "FIGHT INTRO", "TITLE SCREEN", "PLAYERS' EMBLEMS" };
    static const char *const k_acc[X_COUNT] = { "COLOR VISION", "TEXT", "AIM ASSIST" };
    char line[64];
    for (int r = 0; r < n; ++r) {
        const float y = 56 + r * step;
        const int sel = r == ui->cur;
        if (sel) ui_select(lx + 8, y - 4, w - 16, 16);
        const char *label = r < values ? (ui->page == SETTINGS_PAGE_ACCESS ? k_acc[r] : ui->page == SETTINGS_PAGE_GRAPHICS ? k_gfx[r] : ui->page == SETTINGS_PAGE_AI ? k_ai[r] : ui->page ? k_audio[r] : k_video[r])
                                       : r == values ? "STANDARD SETTINGS" : "BACK";
        acr_hud_text(lx + 16, y, label, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        if (r >= values) continue;
        const char *value = line;
        if (ui->page == SETTINGS_PAGE_AI) {
            if (r == I_GEN2_AC) SDL_snprintf(line, sizeof line, "< %s >", gen2_roster_name(g_settings.gen2_opponent));
            else if (r == I_GEN2_PILOT)
                SDL_snprintf(line, sizeof line, "< %s >", g_settings.gen2_pilot == SETTINGS_GEN2_PILOT_GARAGE ? "GEN 2 GARAGE AC"
                                                          : g_settings.gen2_pilot > 0 ? gen2_roster_name(g_settings.gen2_pilot - 1) : "YOUR AC");
            else SDL_snprintf(line, sizeof line, "< %s >", g_settings.gen2_test == 2 ? "GEN 2 TEST AC, AI" : g_settings.gen2_test ? "GEN 2 TEST AC, STILL" : "GEN 1");
            acr_hud_text(lx + 160, y, line, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        if (ui->page == SETTINGS_PAGE_ACCESS) {
            static const char *const k_vision[ACR_VISION_COUNT] = { "< STANDARD >", "< RED-GREEN >", "< BLUE-YELLOW >" };
            static const char *const k_text[ACR_TEXT_STYLES] = { "< STANDARD >", "< BOLD >", "< LARGE >" };
            if (r == X_VISION) value = k_vision[g_settings.color_vision];
            else if (r == X_TEXT) value = k_text[g_settings.text_style];
            else SDL_snprintf(line, sizeof line, "< %s >", aim_assist_name(g_settings.aim_assist));
            acr_hud_text(lx + 220, y, value, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        if (ui->page == SETTINGS_PAGE_GRAPHICS) {
            switch (r) {
            case G_VISUALS: value = g_settings.visuals ? "< UPGRADED >" : "< ORIGINAL >"; break;
            case G_INTRO: value = g_settings.fight_intro ? "< ON >" : "< OFF >"; break;
            case G_TITLE: value = g_settings.title_screen == 2 ? "< MOVIE + TITLE >" : g_settings.title_screen ? "< TITLE ONLY >" : "< OFF >"; break;
            case G_EMBLEMS: value = g_settings.player_emblems ? "< SHOW >" : "< HIDE >"; break;
            default: value = ""; break;
            }
            acr_hud_text(lx + 220, y, value, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        if (ui->page) {
            const int v = r == A_FIGHT ? g_settings.fx_volume : r == A_MENU ? g_settings.menu_volume : r == A_MUSIC ? g_settings.music_volume : g_settings.vibration;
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
        case V_SCALE: {
            const int rh = settings_render_height(g_settings.render_scale);
            if (rh) SDL_snprintf(line, sizeof line, "< %dP >", rh);
            else value = "< FULL >";
            break;
        }
        case V_AA: value = g_settings.antialias ? "< ON >" : "< OFF >"; break;
        case V_FPS: {
            const int f = settings_frame_cap_fps(g_settings.frame_cap);
            if (f) SDL_snprintf(line, sizeof line, "< %d >", f);
            else value = "< SCREEN'S OWN >";
            break;
        }
        default: value = g_settings.smooth_anim ? "< SMOOTH >" : "< STEPPED >"; break;
        }
        acr_hud_text(lx + 220, y, value, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
    }
    const float fy = 56 + n * step + 6;
    ui_footer(hud_w, "UP/DOWN CHOOSE   LEFT/RIGHT CHANGE   B BACK (SAVED)", ui->message_ms > 0 ? ui->message : NULL);
    if (ui->page == SETTINGS_PAGE_AI && ui->cur == I_GEN2_AC && I_COUNT)
        acr_hud_text(lx + 16, fy, gen2_roster_count() > 1 ? "GEN 2 TEST AND THE GEN 2 TEST AC: WHICH AC2 BUILD YOU FIGHT."
                                                          : "ONLY THE TEST AC: RE-IMPORT THE ARMORED CORE 2 DISC FOR MORE.", HINT);
    if (ui->page == SETTINGS_PAGE_AI && ui->cur == I_GEN2_PILOT && I_COUNT)
        acr_hud_text(lx + 16, fy, g_settings.gen2_pilot == SETTINGS_GEN2_PILOT_GARAGE ? "GEN 2 TEST AND AC2 ARENA: YOUR GEN 2 GARAGE AC. R3: OVER BOOST."
                                  : g_settings.gen2_pilot > 0 ? "GEN 2 TEST: THIS AC2 AC. AC2 ARENA: YOUR GEN 2 GARAGE AC."
                                                            : "GEN 2 TEST AND AC2 ARENA: YOUR OWN GEN 1 AC.", HINT);
    if (ui->page == SETTINGS_PAGE_AI && ui->cur == I_GEN2 && I_COUNT)
        acr_hud_text(lx + 16, fy, g_settings.gen2_test == 2 ? "AC TEST: AC2 TEST AC FLOWN BY THE AI, AC2 MOVEMENT."
                                 : g_settings.gen2_test ? "AC TEST: AC2 TEST AC AS A STILL TARGET."
                                                             : "AC TEST: THE USUAL GEN 1 OPPONENT.", HINT);
    if (ui->page == SETTINGS_PAGE_GRAPHICS && ui->cur == G_VISUALS) {
        if (g_settings.visuals) {
            acr_hud_text(lx + 16, fy, "UPGRADED: STAGE LIGHT ON ACS, FLASH LIGHTS, GLOW,", HINT);
            acr_hud_text(lx + 16, fy + 14, "AC SHADOWS, CONTRAILS, DUST, SMOKE, SPLASHES, HAZE.", HINT);
        } else {
            acr_hud_text(lx + 16, fy, "ORIGINAL: NO EXTRA EFFECTS, ROUND SHADOWS, ONE LIGHT.", HINT);
        }
    }
    if (ui->page == SETTINGS_PAGE_GRAPHICS && ui->cur == G_INTRO)
        acr_hud_text(lx + 16, fy, "ARENA AND VS: A SHORT INTRO BEFORE READY. A SKIPS.", HINT);
    if (ui->page == SETTINGS_PAGE_GRAPHICS && ui->cur == G_TITLE)
        acr_hud_text(lx + 16, fy, "AT START: THE MOVIE, THEN THE TITLE (DEMOS WHEN IDLE).", HINT);
    if (ui->page == SETTINGS_PAGE_ACCESS) {
        static const char *const k_hint[X_COUNT][2] = {
            { "COLOR VISION: SAFER HUD AND MENU COLORS. RED-GREEN:", "GREEN TURNS BLUE. BLUE-YELLOW: YELLOW TURNS WHITE." },
            { "TEXT: BOLD ADDS THICKER LETTERS AND A SHADOW,", "LARGE IS A LITTLE BIGGER TOO. EASIER ON A CRT." },
            { "AIM ASSIST: EASES THE SIGHT TOWARD YOUR TARGET.", "NEVER ONLINE, IN VERSUS OR IN AI PILOT TRAINING." },
        };
        if (ui->cur < X_COUNT) {
            acr_hud_text(lx + 16, fy, k_hint[ui->cur][0], HINT);
            acr_hud_text(lx + 16, fy + 14, k_hint[ui->cur][1], HINT);
        }
        hud_sample(hud_w * 0.5f - 125, fy + 36);
        /* the HUD's other colours, as they will look: the selected weapon,
         * a warning, a blip above, low AP */
        const float sx = hud_w * 0.5f - 125, sy = fy + 36 + 76;
        acr_hud_rect(sx, sy, 250, 22, 6, 10, 12, 255, 1);
        acr_hud_text(sx + 10, sy + 7, "WEAPON", 0xff, 0xe0, 0x40);
        acr_hud_text(sx + 72, sy + 7, "WARN", 0xff, 0x90, 0x30);
        acr_hud_text(sx + 120, sy + 7, "ABOVE", 0x40, 0xe0, 0xe8);
        acr_hud_text(sx + 176, sy + 7, "LOW AP", 0xff, 0x3c, 0x32);
    }
    if (ui->page == 0) hud_sample(hud_w * 0.5f - 125, 40 + 50 + n * step + 10);
    if (ui->page == 0 && ui->cur == V_HUD_COLOR)
        acr_hud_text(lx + 16, fy, "HUD COLOR: IN PLACE OF THE HUD'S GREEN. RED STAYS RED.", HINT);
    else if (ui->page == 0 && ui->cur == V_SIGHT)
        acr_hud_text(lx + 16, fy, "LOCK SIGHT: THICKER INWARD. THE LOCK AREA IS THE SAME.", HINT);
    else if (ui->page == 0 && ui->cur == V_SCALE)
        acr_hud_text(lx + 16, fy, "3D RESOLUTION: LOWER IS FASTER. HUD STAYS SHARP.", HINT);
    else if (ui->page == 0 && ui->cur == V_AA)
        acr_hud_text(lx + 16, fy, "ANTI-ALIASING: FROM THE NEXT START. OFF IS FASTER.", HINT);
    else if (ui->page == 0 && ui->cur == V_FPS)
        acr_hud_text(lx + 16, fy, "FRAME RATE: 60 OR 30 SAVES BATTERY. SAME FIGHT SPEED.", HINT);
    else if (ui->page == 0 && ui->cur == V_MIRROR)
        acr_hud_text(lx + 16, fy, "MAP SIDE: FROM THE NEXT FIGHT OR STAGE LOADED.", HINT);
    else if (ui->page == 0 && g_settings.fullscreen)
        acr_hud_text(lx + 16, fy, "WINDOW SIZE APPLIES WHEN IN A WINDOW.", HINT);
}
