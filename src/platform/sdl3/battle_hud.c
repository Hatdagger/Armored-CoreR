/* Master of Arena's battle HUD (docs/research/gen1-hud.md). Positions are
 * the PS1's 320 x 240 screen, measured against the game; pictures are the
 * game's own HUD sheet (RTIM 61, VRAM 896,256: four one-colour layers) and
 * text sheet (VRAM 832,256). */
#include "battle_hud.h"
#include "battle_warn.h"
#include "hud_look.h"

#include <SDL3/SDL.h>

#include "../../model/acr_png.h"
#include "../../render/acr_render.h"

static uint32_t g_layer[4], g_font;
static int g_ready;
static char g_import[1024];   /* [Gen2] for AC2's HUD pictures (battle_hud_gen2.c) */

static uint32_t load_png(const char *path) {
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return 0;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return 0;
    uint32_t tex = 0;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        if (img.indexed) for (int i = 0; i < img.w * img.h; ++i) SDL_memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        else SDL_memcpy(rgba, img.pixels, (size_t)img.w * img.h * 4);
        tex = acr_render_texture(rgba, img.w, img.h, 1);
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return tex;
}

int battle_hud_load(const char *import_dir) {
    char path[1024];
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
    g_ready = 1;
    for (int i = 0; i < 4; ++i) {
        SDL_snprintf(path, sizeof path, "%s/hud/hud-%d.png", import_dir, i);
        if (!g_layer[i]) g_layer[i] = load_png(path);
        if (!g_layer[i]) g_ready = 0;
    }
    SDL_snprintf(path, sizeof path, "%s/hud/font.png", import_dir);
    if (!g_font) g_font = load_png(path);
    if (!g_font) g_ready = 0;
    return g_ready;
}

int battle_hud_ready(void) { return g_ready; }

/* ---- layout transform ---------------------------------------------------- */

static float g_s, g_ox[3];

static void set_frame(float hud_w, int frame) {
    g_s = hud_w >= 640.0f ? 2.0f : hud_w / 320.0f;    /* PS1 pixel -> HUD grid */
    const float w = 320.0f * g_s;
    g_ox[1] = (hud_w - w) * 0.5f;
    g_ox[0] = frame == BATTLE_HUD_FRAME_WIDE ? 0.0f : g_ox[1];
    g_ox[2] = frame == BATTLE_HUD_FRAME_WIDE ? hud_w - w : g_ox[1];
}

void battle_hud_point(float hud_w, int frame, int anchor, float x, float y, float *hx, float *hy) {
    set_frame(hud_w, frame);
    *hx = g_ox[anchor + 1] + x * g_s;
    *hy = y * g_s;
}

/* A piece of a 256 x 256 sheet at a PS1 screen position. */
static void spr(int anchor, uint32_t tex, int u, int v, int w, int h, float x, float y,
                uint8_t r, uint8_t g, uint8_t b, uint8_t a, int blend) {
    acr_hud_sprite(tex, 256, 256, (float)u, (float)v, (float)w, (float)h, g_ox[anchor + 1] + x * g_s, y * g_s,
                   (float)w * g_s, (float)h * g_s, r, g, b, a, blend);
}

static void box(int anchor, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int blend) {
    acr_hud_sprite(0, 0, 0, 0, 0, 0, 0, g_ox[anchor + 1] + x * g_s, y * g_s, w * g_s, h * g_s, r, g, b, a, blend);
}

/* ---- text ------------------------------------------------------------------ */

/* Both small fonts share this order on their first row; letters A-Z are on
 * the next row (6 x 7 font: v 0 / 8, 4 x 5 font: v 24 / 30). */
static const char k_symbols[] = "0123456789+-*/.,?!#%()_|:;<>";

static int glyph(int big, char c, int *u, int *v) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    const char *p = c ? SDL_strchr(k_symbols, c) : NULL;
    const int adv = big ? 6 : 4;
    if (p) { *u = (int)(p - k_symbols) * adv; *v = big ? 0 : 24; return 1; }
    if (c >= 'A' && c <= 'Z') { *u = (c - 'A') * adv; *v = big ? 8 : 30; return 1; }
    return 0;
}

static void text(int anchor, float x, float y, const char *s, int big, uint8_t r, uint8_t g, uint8_t b) {
    const int adv = big ? 6 : 4, h = big ? 7 : 5;
    if (!g_ready) {   /* no HUD pictures: the engine's own font, at the same spot */
        acr_hud_text(g_ox[anchor + 1] + x * g_s, y * g_s, s, r, g, b);
        return;
    }
    for (; *s; ++s, x += (float)adv) {
        int u, v;
        if (glyph(big, *s, &u, &v)) spr(anchor, g_layer[0], u, v, adv, h, x, y, r, g, b, 255, ACR_HUD_ALPHA);
    }
}

/* Right-aligned: the text ends at x. */
static void text_r(int anchor, float x, float y, const char *s, int big, uint8_t r, uint8_t g, uint8_t b) {
    text(anchor, x - (float)SDL_strlen(s) * (big ? 6 : 4), y, s, big, r, g, b);
}

void battle_hud_text(float hud_w, int frame, int anchor, float x, float y, const char *s, int big,
                     uint8_t r, uint8_t g, uint8_t b) {
    set_frame(hud_w, frame);
    text(anchor, x, y, s, big, r, g, b);
}

/* The text sheet (font.png): letters 6 wide, 10 tall; A-Z then a-p on the
 * row at v 14, q-z at v 27, digits and signs at v 0. */
static void name_text(int anchor, float x, float y, const char *s, float spacing, uint8_t r, uint8_t g, uint8_t b,
                      uint8_t a) {
    for (; *s; ++s, x += spacing) {
        const char c = *s;
        int u, v;
        const char *p = c ? SDL_strchr(k_symbols, c) : NULL;
        if (c >= 'A' && c <= 'Z') { u = (c - 'A') * 6; v = 14; }
        else if (c >= 'a' && c <= 'p') { u = 156 + (c - 'a') * 6; v = 14; }
        else if (c >= 'q' && c <= 'z') { u = (c - 'q') * 6; v = 27; }
        else if (p) { u = (int)(p - k_symbols) * 6; v = 0; }
        else continue;
        spr(anchor, g_font, u, v, 6, 12, x, y, r, g, b, a, ACR_HUD_ALPHA);
    }
}

/* ---- the HUD --------------------------------------------------------------- */

#define L (-1)
#define M 0
#define R 1
/* A green of the game's HUD, in the player's HUD COLOR (hud_look.h; the
 * standard is green as it is). Reds, yellows and oranges don't go through
 * this: they stay as the game has them. */
static const uint8_t *hud_c(int r, int g, int b) {
    static uint8_t c[3];
    hud_look_tint(r, g, b, c);
    return c;
}
#define HUD(r, g, b) hud_c(r, g, b)[0], hud_c(r, g, b)[1], hud_c(r, g, b)[2]
#define GREEN HUD(58, 214, 58)

/* Radar position (pixels from the centre) of an offset from the AC:
 * forward is up, the facing's (sin, cos). */
static void radar_xy(int dx, int dz, float sn, float cs, float k, float *x, float *y) {
    const float fwd = (float)dx * sn + (float)dz * cs;
    const float rgt = (float)dx * cs - (float)dz * sn;
    *x = rgt * k;
    *y = -fwd * k;
}

/* A boundary line, clipped to the circle of 22 pixels (0x8004E344), as
 * one-pixel dots along it. */
static void radar_line(float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b) {
    const float dx = x1 - x0, dy = y1 - y0, rr = 22.0f * 22.0f;
    const float A = dx * dx + dy * dy, B = 2 * (x0 * dx + y0 * dy), C = x0 * x0 + y0 * y0 - rr;
    if (A <= 0) return;
    const float disc = B * B - 4 * A * C;
    if (disc <= 0) return;
    const float sq = SDL_sqrtf(disc);
    float t0 = (-B - sq) / (2 * A), t1 = (-B + sq) / (2 * A);
    if (t0 < 0) t0 = 0;
    if (t1 > 1) t1 = 1;
    if (t0 >= t1) return;
    const float len = SDL_sqrtf(A) * (t1 - t0);
    const int n = (int)len + 1;
    for (int i = 0; i <= n; ++i) {
        const float t = t0 + (t1 - t0) * (float)i / (float)n;
        box(R, SDL_floorf(284 + x0 + dx * t), SDL_floorf(80 + y0 + dy * t), 1, 1, r, g, b, 255, ACR_HUD_ALPHA);
    }
}

/* An enemy blip (0x8004E9B0): red level with the AC, blending linearly to
 * cyan 4,096 above or yellow 4,096 below; a 5 x 3 up-arrow above or level,
 * a down-arrow below. */
static void blip(float bx, float by, int up) {
    const int h = up > 4096 ? 4096 : up < -4096 ? -4096 : up;
    const int m = h < 0 ? -h : h;
    uint8_t c[3];
    if (h >= 0) { c[0] = (uint8_t)(255 * (4096 - m) >> 12); c[1] = c[2] = (uint8_t)(255 * m >> 12); }
    else { c[0] = 255; c[1] = (uint8_t)(255 * m >> 12); c[2] = 0; }
    const float x = SDL_floorf(284 + bx), y = SDL_floorf(80 + by);
    for (int row = 0; row < 3; ++row) {
        const int w = 1 + 2 * (h >= 0 ? row : 2 - row);   /* 1, 3, 5 wide */
        box(R, x - (float)(w / 2), y - 1 + (float)row, (float)w, 1, c[0], c[1], c[2], 255, ACR_HUD_ALPHA);
    }
}

/* [Gen2] B1: the AC2-style gauges (battle_hud.h, gen2). PS1 grid as the
 * rest; middle column, so they stay centred in WIDE. */
static void gen2_gauges(const battle_hud_state *s) {
    char line[64];
    const Uint64 ms = SDL_GetTicks();
    const int blink = (ms / 250) & 1;
    /* AP: "AP" and the big digits, top centre, a bar under them */
    {
        const int ap = s->ap < 0 ? 0 : s->ap;
        SDL_snprintf(line, sizeof line, "%d", ap);
        const int n = (int)SDL_strlen(line);
        const int low = battle_warn_ap_low(ap, s->ap_max);
        uint8_t c[3] = { 230, 48, 40 };
        if (!low) hud_look_tint(58, 214, 58, c);
        const float right = 160.0f + 8.0f * (float)n;
        text(M, right - 16.0f * (float)n - 14.0f, 22, "AP", 0, c[0], c[1], c[2]);
        for (int i = 0; i < n; ++i) {
            const float x = right - 16.0f * (float)(n - i);
            if (g_ready) spr(M, g_layer[0], 24 + 16 * (line[i] - '0'), 113, 16, 22, x, 14, c[0], c[1], c[2], 255, ACR_HUD_ALPHA);
        }
        if (!g_ready) text_r(M, right, 20, line, 1, c[0], c[1], c[2]);
        const float bx = 100, bw = 120, by = 38;
        const long long mx = s->ap_max > 0 ? s->ap_max : 1;
        long long f = (long long)ap * (long long)bw / mx;
        if (f > (long long)bw) f = (long long)bw;
        box(M, bx - 1, by - 1, bw + 2, 4, 0, 0, 0, 160, ACR_HUD_ALPHA);
        box(M, bx, by, (float)f, 2, c[0], c[1], c[2], 255, ACR_HUD_ALPHA);
        if (s->enemy_ap >= 0) {
            SDL_snprintf(line, sizeof line, "ENEMY AP %d", s->enemy_ap);
            text(M, 160.0f - 2.0f * (float)SDL_strlen(line), 44, line, 0, GREEN);
        }
    }
    /* Heat over energy, bottom centre */
    const float bx = 100, bw = 120;
    {
        const float y = 204;
        const long long lim = s->gen2.heat_limit > 0 ? s->gen2.heat_limit : 1;
        long long f = (long long)(s->gen2.heat < 0 ? 0 : s->gen2.heat) * (long long)bw / lim;
        if (f > (long long)bw) f = (long long)bw;
        box(M, bx - 1, y - 1, bw + 2, 5, 0, 0, 0, 160, ACR_HUD_ALPHA);
        if (s->gen2.overheat) box(M, bx, y, (float)f, 3, 230, 48, 40, 255, ACR_HUD_ALPHA);
        else box(M, bx, y, (float)f, 3, 240, 150, 40, 255, ACR_HUD_ALPHA);
        text(M, bx - 20, y - 1, "HEAT", 0, 240, 150, 40);
        if (s->gen2.overheat && blink) text(M, bx + bw + 4, y - 1, "OVERHEAT", 0, 230, 48, 40);
    }
    {
        const float y = 212;
        const long long cap = s->gen2.energy_max > 0 ? s->gen2.energy_max : 1;
        long long f = (long long)(s->gen2.energy < 0 ? 0 : s->gen2.energy) * (long long)bw / cap;
        long long red = (long long)s->gen2.red_zone * (long long)bw / cap;
        if (f > (long long)bw) f = (long long)bw;
        if (red > (long long)bw) red = (long long)bw;
        box(M, bx - 1, y - 1, bw + 2, 7, 0, 0, 0, 160, ACR_HUD_ALPHA);
        box(M, bx + (float)red, y - 1, 1, 7, 200, 60, 40, 255, ACR_HUD_ALPHA);   /* where the red zone ends */
        if (s->gen2.charging) box(M, bx, y, (float)f, 5, 160, 80, 48, 255, ACR_HUD_ALPHA);
        else {
            const long long r = red < f ? red : f;
            box(M, bx, y, (float)r, 5, 200, 60, 40, 255, ACR_HUD_ALPHA);
            box(M, bx + (float)r, y, (float)(f - r), 5, HUD(64, 200, 56), 255, ACR_HUD_ALPHA);
        }
        text(M, bx - 20, y, "EN", 0, GREEN);
        if (s->gen2.ob == 2 || (s->gen2.ob == 1 && blink))
            text(M, 160.0f - 2.0f * 10.0f, 196, "OVER BOOST", 0, 120, 200, 255);
    }
    /* Speed, bottom left: AC2's "%3d." and one more digit, then KM/H */
    {
        const int v = s->gen2.kmh_x10 < 0 ? 0 : s->gen2.kmh_x10;
        SDL_snprintf(line, sizeof line, "%3d.%d", v / 10 % 1000, v % 10);
        text(L, 16, 210, line, 1, GREEN);
        text(L, 16 + 6 * 5 + 4, 212, "KM/H", 0, GREEN);
    }
    /* Its extension, bottom right: what it is, on or off, its shots left */
    if (s->gen2.ext_type) {
        if (s->gen2.ext_ammo >= 0) SDL_snprintf(line, sizeof line, "%s %3d", s->gen2.ext_type, s->gen2.ext_ammo);
        else SDL_snprintf(line, sizeof line, "%s", s->gen2.ext_type);
        text_r(R, 308, 204, line, 0, GREEN);
        const char *st = s->gen2.ext_state ? s->gen2.ext_state : "";
        if (s->gen2.ext_on) text_r(R, 308, 212, st, 0, 120, 200, 255);
        else text_r(R, 308, 212, st, 0, GREEN);
    }
}

void battle_hud_draw(const battle_hud_state *s, float hud_w, int frame) {
    /* [Gen2] AC2's own HUD for an AC2 AC once the import has its pictures;
     * before that, the first-guess gauges over the Gen 1 HUD. */
    if (s->gen2.on && battle_hud_gen2_ready(g_import[0] ? g_import : NULL)) {
        battle_hud_gen2_draw(s, hud_w, frame);
        return;
    }
    set_frame(hud_w, frame);
    char line[64];
    if (s->gen2.on) gen2_gauges(s);

    /* Energy: the bar (green above the red zone, brown below it; all brown
     * while drained), the gauge frame with F / M / E over it, "ENERGY".
     * The game (arena 0x80057020) draws it in whole pixels, 157 to the full
     * bar, straight from the energy each frame: no easing, so it moves in
     * steps of capacity / 157 at the game's 22 frames a second (the
     * energy only changes on its ticks). */
    if (!s->gen2.on) {
        const int top = 37, height = BATTLE_HUD_BAR;
        const long long cap = s->energy_max > 0 ? s->energy_max : 1;
        long long fill = (long long)(s->energy < 0 ? 0 : s->energy) * height / cap;
        long long red = (long long)s->red_zone * height / cap;
        if (fill > height) fill = height;
        if (red > fill) red = fill;
        const int bottom = top + height;
        if (s->drained) box(L, 8, (float)(bottom - fill), 8, (float)fill, 160, 80, 48, 255, ACR_HUD_ALPHA);
        else {
            box(L, 8, (float)(bottom - fill), 8, (float)(fill - red), HUD(64, 144, 56), 255, ACR_HUD_ALPHA);
            box(L, 8, (float)(bottom - red), 8, (float)red, 160, 80, 48, 255, ACR_HUD_ALPHA);
        }
        if (g_ready) spr(L, g_layer[0], 4, 72, 16, 168, 12, 36, GREEN, 255, ACR_HUD_ALPHA);
        text(L, 8, 28, "ENERGY", 0, GREEN);
    }

    /* AP: the big digits (16 apart, ending at x 96), and the enemy's AP
     * under them. */
    if (!s->gen2.on) {
        int ap = s->ap < 0 ? 0 : s->ap;
        SDL_snprintf(line, sizeof line, "%d", ap);
        const int n = (int)SDL_strlen(line);
        /* The digits are the AP as it is (arena 0x800572A4: (AP x 4 + 3)
         * / 4 each frame, no counting down). They turn red at a tenth of
         * the AC's AP or below, as the game (arena 0x80057280, the same
         * test as ARMOR LOW). */
        const int low = battle_warn_ap_low(ap, s->ap_max);
        uint8_t apc[3] = { 230, 48, 40 };
        if (!low) hud_look_tint(58, 214, 58, apc);
        const uint8_t ar = apc[0], ag = apc[1], ab = apc[2];
        for (int i = 0; i < n; ++i) {
            const float x = 96.0f - 16.0f * (float)(n - i);
            if (g_ready) spr(L, g_layer[0], 24 + 16 * (line[i] - '0'), 113, 16, 22, x, 23, ar, ag, ab, 255, ACR_HUD_ALPHA);
        }
        if (!g_ready) text(L, 32, 30, line, 1, ar, ag, ab);
        if (s->enemy_ap >= 0) {
            text(L, 40, 50, "ENEMY LIMIT", 0, GREEN);
            SDL_snprintf(line, sizeof line, "%d", s->enemy_ap);
            text_r(L, 96, 56, line, 1, GREEN);
        }
    }

    /* Compass: a darker band, and the strip (256 texels a turn: S W N E)
     * scrolled so the facing sits in the middle. */
    if (!s->gen2.on) {
        const float x0 = 97, x1 = 225, cx = 161;
        box(M, 96, 16, 129, 14, 0, 0, 0, 30, ACR_HUD_ALPHA);
        if (g_ready) {
            const int centre = (128 + s->heading / 16) & 255;
            float x = x0;
            int u = (int)((float)centre - (cx - x0)) & 255;
            while (x < x1) {
                const float w = SDL_min(x1 - x, (float)(256 - u));
                spr(M, g_layer[0], u, 244, (int)w, 4, x, 17, HUD(48, 128, 40), 255, ACR_HUD_ALPHA);    /* ticks */
                spr(M, g_layer[0], u, 250, (int)w, 5, x, 23, HUD(42, 198, 42), 255, ACR_HUD_ALPHA);    /* S W N E */
                x += w;
                u = 0;
            }
        }
    }

    /* Uplink Hack (ours, 2026-12-13): UPLINK and the hack's bar under the
     * compass, its width; green while it climbs, amber when contested,
     * grey when nobody holds the zone. Sized for 4:3 at 480p (PS1 pixels x 2). */
    if (s->uplink_on) {
        const int pm = s->uplink_permille < 0 ? 0 : s->uplink_permille > 1000 ? 1000 : s->uplink_permille;
        const float x0 = 97, w = 128, y = 34;
        uint8_t c[3] = { 58, 214, 58 };
        const char *st = "HACKING";
        if (s->uplink_attacker) {   /* the attacking side: stop it */
            if (s->uplink_state == 2) { st = "STALLED"; hud_look_tint(58, 214, 58, c); }
            else if (s->uplink_state == 0) { c[0] = 150; c[1] = 150; c[2] = 150; st = "STALLED"; }
            else if (s->uplink_state == 3) { c[0] = 230; c[1] = 48; c[2] = 40; st = "COMPLETE"; }
            else { c[0] = 230; c[1] = 48; c[2] = 40; st = "STOP THE HACK"; }
        }
        else if (s->uplink_state == 2) { c[0] = 240; c[1] = 170; c[2] = 40; st = "CONTESTED"; }
        else if (s->uplink_state == 0) { c[0] = 150; c[1] = 150; c[2] = 150; st = "HOLD THE ZONE"; }
        else if (s->uplink_state == 3) st = "COMPLETE";
        else hud_look_tint(58, 214, 58, c);
        box(M, x0 - 1, y - 1, w + 2, 6, 0, 0, 0, 170, ACR_HUD_ALPHA);
        box(M, x0, y, w * (float)pm / 1000.0f, 4, c[0], c[1], c[2], 255, ACR_HUD_ALPHA);
        SDL_snprintf(line, sizeof line, "UPLINK %d%%", pm / 10);
        text(M, x0, y + 7, line, 0, c[0], c[1], c[2]);
        text_r(M, x0 + w, y + 7, st, 0, c[0], c[1], c[2]);
    }

    /* A boss AC (ours, 2026-12-17): its name and phase over a bar of its
     * AP under the compass, notched where its phases change, and a red
     * warning under it while it winds up a special move. Big letters for
     * the name and the warning: read on a 4:3 CRT at 480p. */
    if (s->boss_on) {
        const int pm = s->boss_permille < 0 ? 0 : s->boss_permille > 1000 ? 1000 : s->boss_permille;
        const float x0 = 81, w = 160, y = 42;
        const uint8_t r = 240, g = s->boss_phase >= 3 ? 60 : s->boss_phase == 2 ? 140 : 190,
                      bl = s->boss_phase >= 3 ? 40 : 50;
        text(M, x0, 33, s->boss_name ? s->boss_name : "BOSS", 1, 240, 236, 220);
        SDL_snprintf(line, sizeof line, "PHASE %d", s->boss_phase < 1 ? 1 : s->boss_phase > 3 ? 3 : s->boss_phase);
        text_r(M, x0 + w, 35, line, 0, r, g, bl);
        box(M, x0 - 1, y - 1, w + 2, 7, 0, 0, 0, 170, ACR_HUD_ALPHA);
        box(M, x0, y, w * (float)pm / 1000.0f, 5, r, g, bl, 255, ACR_HUD_ALPHA);
        box(M, x0 + w / 3.0f, y - 1, 1, 7, 255, 255, 255, 200, ACR_HUD_ALPHA);        /* the phase marks */
        box(M, x0 + w * 2.0f / 3.0f, y - 1, 1, 7, 255, 255, 255, 200, ACR_HUD_ALPHA);
        static const char *const k_warn[] = { NULL, "!! MISSILE STORM !!", "!! CHARGE !!", "!! SUPPRESSING FIRE !!",
                                              "!! AIRBORNE !!", NULL, "!! SNIPER LOCK !!", "!! CIRCLING !!",
                                              "!! REINFORCEMENTS !!", NULL };
        const char *wt = s->boss_warn > 0 && s->boss_warn < (int)(sizeof k_warn / sizeof k_warn[0]) ? k_warn[s->boss_warn] : NULL;
        if (wt && (SDL_GetTicks() / 180) % 2 == 0) {
            const float tw = (float)SDL_strlen(wt) * 6.0f;
            text(M, 160.0f - tw / 2.0f, 51, wt, 1, 255, 70, 50);
        }
    }

    /* REC and the line under it (top right), only while a replay is being
     * recorded (arena and VS fights). The game has it at y 20, where the
     * round clock now sits (above the radar, the user's layout), so it
     * moves up 12 lines to clear it. */
    if (s->recording) {
        if (g_ready) spr(R, g_layer[1], 50, 72, 78, 8, 228, 8, HUD(80, 255, 170), 255, ACR_HUD_ALPHA);
        else text(R, 232, 8, "REC", 1, HUD(80, 255, 170));
        box(R, 229, 16, 80, 1, 120, 16, 16, 255, ACR_HUD_ALPHA);
    }

    /* Round clock: above the radar, in the AP's big digits (MM:SS, the
     * colon an 8-wide cell), right-aligned with the radar frame. */
    if (s->time_ms >= 0) {
        const int secs = (s->time_ms + 999) / 1000;
        SDL_snprintf(line, sizeof line, "%02d:%02d", secs / 60 % 100, secs % 60);
        float x = 308;
        for (int i = (int)SDL_strlen(line) - 1; i >= 0; --i) {
            const int colon = line[i] == ':';
            x -= colon ? 8 : 16;
            if (g_ready) spr(R, g_layer[0], colon ? 184 : 24 + 16 * (line[i] - '0'), 113, colon ? 8 : 16, 22, x, 23, GREEN, 255,
                             ACR_HUD_ALPHA);
        }
        if (!g_ready) text_r(R, 308, 30, line, 1, GREEN);
    }

    /* Radar (ACG1PLUS radar.md, Phantasma's VS HUD 0x8004F504): it turns
     * with the AC, its edge (23 pixels) is the radar range. With a radar:
     * the grey scale square (not turned), the enemy blips, coloured by
     * height (red level, blending to cyan 4,096 above / yellow 4,096 below;
     * shape up or down), and the stage's boundary boxes (inner yellow, the
     * red limit) clipped to the circle. No radar: the game's no-radar
     * screen (a square frame, a dot in the middle), no blips or square, and
     * the boundary lines at a fixed 5,000 to the edge. Teammates keep their own
     * light blue (co-op, ours). */
    {
        const float fx0 = 261, fy0 = 58, fx1 = 307, fy1 = 101;
        if (s->radar_range > 0) {   /* no radar: the game's no-radar screen is the frame */
        box(R, fx0, fy0, fx1 - fx0, 1, HUD(100, 255, 170), 220, ACR_HUD_ALPHA);
        box(R, fx0, fy1, fx1 - fx0 + 1, 1, HUD(100, 255, 170), 220, ACR_HUD_ALPHA);
        box(R, fx0, fy0, 1, fy1 - fy0, HUD(100, 255, 170), 220, ACR_HUD_ALPHA);
        box(R, fx1, fy0, 1, fy1 - fy0, HUD(100, 255, 170), 220, ACR_HUD_ALPHA);
        }
        /* Ours: a dark backing under the additive radar screen. Over a bright
         * sky (map 15's sand haze) the screen added up to pale yellow and its
         * lines and blips were lost (owner, 2026-12-08: perimeter "still not
         * showing on radar"). Over a dark sky it changes nothing. */
        box(R, 260, 56, 48, 48, 0, 0, 0, 170, ACR_HUD_ALPHA);
        if (s->radar_range > 0) {   /* no radar: the no-radar screen below instead */
            if (g_ready) spr(R, g_layer[0], 160, 16, 48, 48, 260, 56, HUD(64, 120, 24), 255, ACR_HUD_ADD);
            else box(R, 260, 56, 48, 48, HUD(64, 120, 24), 255, ACR_HUD_ADD);
        }
    }
    {
        const int has_radar = s->radar_range > 0;
        const float range = has_radar ? (float)s->radar_range : 5000.0f;
        const float a = (float)s->heading * (6.2831853f / 4096.0f);
        const float sn = SDL_sinf(a), cs = SDL_cosf(a);
        const float k = 23.0f / range;
        if (has_radar) {   /* the scale square: 80,000 / range pixels half-size, grey, not turned */
            const float h = 80000.0f / range;
            if (h < 23.0f) {
                box(R, 284 - h, 80 - h, 2 * h, 1, 150, 150, 150, 255, ACR_HUD_ALPHA);
                box(R, 284 - h, 80 + h, 2 * h + 1, 1, 150, 150, 150, 255, ACR_HUD_ALPHA);
                box(R, 284 - h, 80 - h, 1, 2 * h, 150, 150, 150, 255, ACR_HUD_ALPHA);
                box(R, 284 + h, 80 - h, 1, 2 * h, 150, 150, 150, 255, ACR_HUD_ALPHA);
            }
        }
        if (s->area_lines) {
            static const uint8_t k_line[2][3] = { { 160, 160, 0 }, { 200, 0, 0 } };
            for (int bi = 0; bi < 2; ++bi) {
                if (!s->area_box[bi].on) continue;
                const int cx[4] = { s->area_box[bi].x0, s->area_box[bi].x1, s->area_box[bi].x1, s->area_box[bi].x0 };
                const int cz[4] = { s->area_box[bi].z0, s->area_box[bi].z0, s->area_box[bi].z1, s->area_box[bi].z1 };
                float px[4], py[4];
                for (int c = 0; c < 4; ++c) radar_xy(cx[c], cz[c], sn, cs, k, &px[c], &py[c]);
                for (int c = 0; c < 4; ++c)
                    radar_line(px[c], py[c], px[(c + 1) & 3], py[(c + 1) & 3], k_line[bi][0], k_line[bi][1], k_line[bi][2]);
            }
        }
        if (s->area_far && s->area_lines && s->area_box[1].on) {
            /* Each fence side out of range: a 36-degree arc on the rim (radius
             * 22) toward it, dim yellow, full yellow within twice the range. */
            const int d[4] = { -s->area_box[1].x0, s->area_box[1].x1, -s->area_box[1].z0, s->area_box[1].z1 };
            const int dir[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
            for (int side = 0; side < 4; ++side) {
                if ((float)d[side] <= range * 0.97f) continue;   /* the line itself is on the radar */
                float bx, by;
                radar_xy(dir[side][0] * 1000, dir[side][1] * 1000, sn, cs, 1.0f, &bx, &by);
                const float c0 = SDL_atan2f(by, bx);
                const uint8_t lit = (float)d[side] < range * 2.0f ? 200 : 110;
                for (int i = -6; i <= 6; ++i) {
                    const float t = c0 + (float)i * (3.0f * 3.14159265f / 180.0f);
                    box(R, SDL_floorf(284 + 22.0f * SDL_cosf(t)), SDL_floorf(80 + 22.0f * SDL_sinf(t)), 1, 1, lit, lit, 0, 255, ACR_HUD_ALPHA);
                }
            }
        }
        if (s->uplink_on) {
            /* The uplink zone (ours): its circle in dots, clipped to the radar;
             * out of range, a short cyan arc on the rim toward it. */
            float cx, cy;
            radar_xy(s->uplink_dx, s->uplink_dz, sn, cs, k, &cx, &cy);
            const float rr = (float)s->uplink_r * k;
            const uint8_t ur = s->uplink_state == 2 ? 240 : 90, ug = s->uplink_state == 2 ? 170 : 230, ub = s->uplink_state == 2 ? 40 : 255;
            int drawn = 0;
            for (int i = 0; i < 40; ++i) {
                const float t = (float)i * (6.2831853f / 40.0f);
                const float px = cx + rr * SDL_cosf(t), py = cy + rr * SDL_sinf(t);
                if (px * px + py * py > 22.0f * 22.0f) continue;
                box(R, SDL_floorf(284 + px), SDL_floorf(80 + py), 1, 1, ur, ug, ub, 255, ACR_HUD_ALPHA);
                ++drawn;
            }
            if (cx * cx + cy * cy <= 22.0f * 22.0f) box(R, SDL_floorf(284 + cx) - 1, SDL_floorf(80 + cy) - 1, 3, 3, ur, ug, ub, 255, ACR_HUD_ALPHA);
            else if (!drawn) {
                const float c0 = SDL_atan2f(cy, cx);
                for (int i = -4; i <= 4; ++i) {
                    const float t = c0 + (float)i * (3.0f * 3.14159265f / 180.0f);
                    box(R, SDL_floorf(284 + 22.0f * SDL_cosf(t)), SDL_floorf(80 + 22.0f * SDL_sinf(t)), 1, 1, ur, ug, ub, 255, ACR_HUD_ALPHA);
                }
            }
        }
        if (!has_radar) {
            /* The game's no-radar screen (PP 0x80087534, ACG1PLUS radar.md
             * §5b): a plain square frame, 47 x 48, with one dot in the
             * middle; HUD sheet (1, 73), palette row 501 = layer 1; drawn
             * where the radar screen goes, with the same tint and blend. */
            if (g_ready) spr(R, g_layer[1], 1, 73, 47, 48, 260, 56, HUD(64, 120, 24), 255, ACR_HUD_ADD);
            else {
                box(R, 261, 56, 46, 1, HUD(64, 120, 24), 255, ACR_HUD_ADD);
                box(R, 261, 103, 46, 1, HUD(64, 120, 24), 255, ACR_HUD_ADD);
                box(R, 261, 56, 1, 48, HUD(64, 120, 24), 255, ACR_HUD_ADD);
                box(R, 306, 56, 1, 48, HUD(64, 120, 24), 255, ACR_HUD_ADD);
                box(R, 283, 79, 2, 2, HUD(64, 120, 24), 255, ACR_HUD_ADD);
            }
        } else {
            for (int i = 0; i < s->others && i < BATTLE_HUD_MAX_OTHERS; ++i) {   /* co-op: the others first */
                float bx, by;
                radar_xy(s->other[i].dx, s->other[i].dz, sn, cs, k, &bx, &by);
                if (bx * bx + by * by > 23.0f * 23.0f) continue;
                if (s->other[i].ally) box(R, 284 + bx - 1, 80 + by - 1, 2, 2, 90, 230, 255, 255, ACR_HUD_ALPHA);
                else blip(bx, by, s->other[i].up);
            }
            if (s->enemy_on_radar) {
                float bx, by;
                radar_xy(s->enemy_dx, s->enemy_dz, sn, cs, k, &bx, &by);
                if (bx * bx + by * by <= 23.0f * 23.0f) blip(bx, by, s->enemy_up);
            }
        }
    }

    /* Weapons: the selected one in yellow with its ammo, the others in
     * green underneath, right-aligned under the radar. A weapon out of
     * ammo shows its name and count in red (VS 0x80056D98: colour 1 when
     * slot +0x10, the ammo, is 0, for the selected weapon and the rest). */
    if (s->weapons > 0 && s->current < s->weapons) {
        const battle_hud_weapon *w = &s->weapon[s->current];
        const int empty = w->ammo_max > 0 && w->ammo <= 0;
        const uint8_t cr = 255, cg = empty ? 48 : 255, cb = empty ? 40 : 0;
        text_r(R, 312, 112, w->name ? w->name : "", 1, cr, cg, cb);
        if (w->ammo_max > 0) {
            SDL_snprintf(line, sizeof line, "%3d/%4d", w->ammo, w->ammo_max);
            text_r(R, 312, 120, line, 1, cr, cg, cb);
        }
        float y = 130;
        for (int i = 0; i < s->weapons; ++i) {
            if (i == s->current) continue;
            const battle_hud_weapon *o = &s->weapon[i];
            if (o->ammo_max > 0) SDL_snprintf(line, sizeof line, "%s %5d", o->name ? o->name : "", o->ammo);
            else SDL_snprintf(line, sizeof line, "%s", o->name ? o->name : "");
            if (o->ammo_max > 0 && o->ammo <= 0) text_r(R, 311, y, line, 0, 230, 48, 40);
            else text_r(R, 311, y, line, 0, GREEN);
            y += 7;
        }
    }

    /* Warning boxes, stacked bottom right (HIT green, the rest orange). */
    {
        float y = 184;
        for (int k = 0; k < 6; ++k) {
            if (!(s->messages & (1u << k))) continue;
            uint8_t wc[3] = { 240, 130, 70 };
            if (k == 0) hud_look_tint(90, 230, 90, wc);   /* HIT: the HUD's colour */
            if (g_ready) spr(R, g_layer[0], 72, 40 + 8 * k, 72, 7, 240, y, wc[0], wc[1], wc[2], 255, ACR_HUD_ALPHA);
            else {
                static const char *const k_msg[6] = { "HIT", "DAMAGED", "LEAVING AREA", "ARMOR LOW", "CHARGING", "SYSTEM ERROR" };
                text(R, 244, y, k_msg[k], 1, wc[0], wc[1], wc[2]);
            }
            y += 8;
        }
    }

    /* The AC's name, bottom left, letters spread wide. */
    if (s->ac_name && s->ac_name[0]) {
        if (g_ready) name_text(L, 13, 214, s->ac_name, 16, 170, 210, 215, 200);
        else text(L, 13, 216, s->ac_name, 1, 170, 210, 215);
    }
}

void battle_hud_word(float hud_w, int frame, int word, float y, uint8_t r, uint8_t g, uint8_t b) {
    static const int k_w[4] = { 120, 158, 184, 254 };
    static const char *const k_text[4] = { "WIN", "LOSE", "DRAW", "TIME UP" };
    if (word < 0 || word > 3) return;
    set_frame(hud_w, frame);
    if (g_ready) spr(M, g_layer[2], 0, 1 + 64 * word, k_w[word], 62, 160.0f - (float)k_w[word] * 0.5f, y, r, g, b, 255,
                     ACR_HUD_ALPHA);
    else acr_hud_text(g_ox[1] + (160.0f - 4.0f * (float)SDL_strlen(k_text[word])) * g_s, (y + 27) * g_s, k_text[word], r, g, b);
}

static uint8_t g_banner_shade = 150;
void battle_hud_end_banner_shade(int alpha) { g_banner_shade = (uint8_t)SDL_clamp(alpha, 0, 255); }

void battle_hud_end_banner(float hud_w, float y, float h, const char *text, int t_ms, uint8_t r, uint8_t g, uint8_t b) {
    static int off = -1;
    if (off < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); off = e && *e && *e != '0'; }
    if (off || t_ms < 0) return;
    const float open = SDL_min(1.0f, (float)t_ms / 220.0f), bh = h * (1.0f - (1.0f - open) * (1.0f - open));
    const float top = y + (h - bh) * 0.5f;
    acr_hud_rect(0, top, hud_w, bh, 0, 0, 0, g_banner_shade, 1);
    /* the lines: top from the left, bottom from the right */
    const float run = SDL_clamp((float)(t_ms - 100) / 350.0f, 0.0f, 1.0f), rw = hud_w * (1.0f - (1.0f - run) * (1.0f - run));
    if (rw > 0) {
        acr_hud_rect(0, top - 3, rw, 2, r, g, b, 255, 1);
        acr_hud_rect(hud_w - rw, top + bh + 1, rw, 2, r, g, b, 255, 1);
        /* a bright head on each while it runs */
        if (run < 1.0f) {
            acr_hud_rect(rw - 12, top - 4, 12, 4, 255, 255, 255, 255, 1);
            acr_hud_rect(hud_w - rw, top + bh, 12, 4, 255, 255, 255, 255, 1);
        }
    }
    if (t_ms >= 200 && t_ms < 420) acr_hud_rect(0, top, hud_w, bh, 255, 255, 255, (uint8_t)(110 - (t_ms - 200) / 2), 1);
    if (text && t_ms >= 200) {
        const float in = SDL_min(1.0f, (float)(t_ms - 200) / 450.0f), e = 1.0f - (1.0f - in) * (1.0f - in);
        const int n = (int)SDL_strlen(text);
        const float size = SDL_min(20.0f, (hud_w - 40.0f) / (float)(n > 0 ? n : 1));
        const float step = size * (2.4f - 1.4f * e);   /* wide apart, closing in */
        float x = hud_w * 0.5f - step * (float)(n - 1) * 0.5f - size * 0.5f;
        const float ty = y + h * 0.5f - size * 0.5f;
        char c[2] = { 0, 0 };
        for (int i = 0; i < n; ++i, x += step) {
            c[0] = text[i];
            if (c[0] != ' ') acr_hud_text_size(x, ty, c, size, r, g, b, (uint8_t)(255.0f * e));
        }
        /* small ticks left and right of the words once they have settled */
        if (in >= 1.0f) {
            const float half = size * (float)n * 0.5f + 14.0f, cx = hud_w * 0.5f, cy = y + h * 0.5f;
            const float p = 4.0f + 3.0f * SDL_sinf((float)t_ms * 0.006f);
            acr_hud_rect(cx - half - p - 10, cy - 1, 10, 2, r, g, b, 255, 1);
            acr_hud_rect(cx + half + p, cy - 1, 10, 2, r, g, b, 255, 1);
        }
    }
}

/* ---- lock-on markers (VS 0x80057B8C guns, 0x80057E8C missiles, 0x800580EC cursor) ---- */

/* HUD icons, from the VS engine's icon table (0x80091A28, 12 bytes each:
 * clut, page, u, v, w, h). All of these are layer 0 of the HUD sheet. */
typedef struct hud_icon { uint8_t u, v, w, h; } hud_icon;
static const hud_icon k_icon_bracket = { 1, 36, 12, 8 };     /* 50: gun marker, sides */
static const hud_icon k_icon_tick    = { 14, 36, 7, 2 };     /* 51: gun marker, top and bottom */
static const hud_icon k_icon_bar     = { 22, 36, 3, 8 };     /* 52: missile marker, the four sides */
static const hud_icon k_icon_pip     = { 41, 36, 7, 9 };     /* 54: a missile lock's box */
static const hud_icon k_icon_cursor  = { 1, 46, 16, 16 };    /* 55: the missile lock cursor */

/* The game's colour table (0x8008FDC8), PS1 values: textured pieces are
 * tinted at 128 = as drawn, so they are doubled here. */
#define C_GREEN_DARK  HUD(10, 80, 10)     /* 11: marker, no lock (the HUD's colour) */
#define C_RED_DARK    80, 10, 10      /* 12: marker, locked */
#define C_GREEN_LINE  HUD(20, 120, 20)    /* 13: leader line, no lock (the HUD's colour) */
#define C_RED_LINE    120, 20, 20     /* 14: leader line, locked */
#define C_CURSOR      120, 40, 20     /* 1: missile cursor */

static uint8_t tint(int c) { return (uint8_t)(c * 2 > 255 ? 255 : c * 2); }

/* One icon `turns` quarter turns round (VS 0x80065494 modes 0-3), its top-left
 * dx, dy PS1 pixels from (hx, hy) in HUD units, drawn added to the screen. */
static void icon(const hud_icon *ic, int turns, float hx, float hy, int dx, int dy, int r, int g, int b) {
    const float w = (float)(turns & 1 ? ic->h : ic->w), h = (float)(turns & 1 ? ic->w : ic->h);
    acr_hud_sprite_turned(g_layer[0], 256, 256, ic->u, ic->v, ic->w, ic->h, hx + (float)dx * g_s, hy + (float)dy * g_s,
                          w * g_s, h * g_s, tint(r), tint(g), tint(b), 255, ACR_HUD_ADD, turns);
}

/* The leader line from the marker to its label (VS 0x80057634): three
 * points, PS1 offsets from the marker. */
static void leader(float hx, float hy, const int p[6], int r, int g, int b) {
    for (int k = 0; k < 2; ++k)
        acr_hud_line(hx + (float)p[2 * k] * g_s, hy + (float)p[2 * k + 1] * g_s,
                     hx + (float)p[2 * k + 2] * g_s, hy + (float)p[2 * k + 3] * g_s,
                     (uint8_t)r, (uint8_t)g, (uint8_t)b, 255);
}

/* Small (4 x 5) text with its top-left at PS1 offset dx, dy from (hx, hy). */
static void label(float hx, float hy, int dx, int dy, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    for (int i = 0; t[i]; ++i) {
        int u, v;
        if (g_ready && glyph(0, t[i], &u, &v))
            acr_hud_sprite(g_layer[0], 256, 256, (float)u, (float)v, 4, 5, hx + (float)(dx + 4 * i) * g_s,
                           hy + (float)dy * g_s, 4 * g_s, 5 * g_s, r, g, b, 255, ACR_HUD_ALPHA);
    }
}

void battle_hud_lock_marker(float hud_w, int frame, float hx, float hy, int missile, int locked, int distance, int locks) {
    set_frame(hud_w, frame);
    if (!g_ready) return;
    char num[12];
    SDL_snprintf(num, sizeof num, "%d", distance < 0 ? 0 : distance);
    const char *t = locked ? "LOCK" : num;
    const int tw = 4 * (int)SDL_strlen(t);
    /* No lock: the HUD's colour (green in the game). Locked: red, always. */
    uint8_t mc[3] = { 80, 10, 10 }, lc[3] = { 255, 60, 50 };
    if (!locked) { hud_look_tint(10, 80, 10, mc); hud_look_tint(58, 214, 58, lc); }
    if (!missile) {
        /* Guns: brackets either side, ticks above and below (template 0x8008FE68). */
        const int r = mc[0], g = mc[1], b = mc[2];
        icon(&k_icon_bracket, 0, hx, hy, -20, -4, r, g, b);
        icon(&k_icon_bracket, 2, hx, hy, 8, -4, r, g, b);
        icon(&k_icon_tick, 0, hx, hy, -3, -11, r, g, b);
        icon(&k_icon_tick, 2, hx, hy, -3, 11, r, g, b);
        /* The label up and to the right: LOCK once locked, else the distance. */
        const int line[6] = { 8, -6, 14, -10, 14 + tw, -10 };
        if (locked) leader(hx, hy, line, C_RED_LINE); else leader(hx, hy, line, C_GREEN_LINE);
        label(hx, hy, locked ? 14 : 15, -15 - 1, t, lc[0], lc[1], lc[2]);
        return;
    }
    /* Missiles: four bars round the target (template 0x8008FE90), the label
     * down and to the right, and a numbered box per missile locked on it. */
    const int r = mc[0], g = mc[1], b = mc[2];
    icon(&k_icon_bar, 0, hx, hy, -15, -4, r, g, b);
    icon(&k_icon_bar, 1, hx, hy, -4, 11, r, g, b);
    icon(&k_icon_bar, 2, hx, hy, 13, -4, r, g, b);
    icon(&k_icon_bar, 3, hx, hy, -4, -11, r, g, b);
    const int line[6] = { 16, 4, 22, 12, 22 + tw, 12 };
    if (locked) leader(hx, hy, line, C_RED_LINE); else leader(hx, hy, line, C_GREEN_LINE);
    label(hx, hy, locked ? 22 : 23, 7, t, lc[0], lc[1], lc[2]);
    /* Lock boxes (template 0x8008FEB8): 1-3 above the marker, 4 below. */
    static const int8_t at[4][2] = { { -12, -21 }, { -3, -21 }, { 6, -21 }, { -12, 15 } };
    if (locks > 4) locks = 4;
    for (int k = 0; k < locks; ++k) {
        icon(&k_icon_pip, 0, hx, hy, at[k][0], at[k][1], C_RED_DARK);
        int u, v;
        if (glyph(0, (char)('1' + k), &u, &v)) {   /* icons 57-60: the 4 x 5 digits, 3 wide */
            const hud_icon dg = { (uint8_t)u, (uint8_t)v, 3, 5 };
            icon(&dg, 0, hx, hy, at[k][0] + 2, at[k][1] + 2, C_GREEN_DARK);
        }
    }
}

void battle_hud_missile_cursor(float hud_w, int frame, float hx, float hy) {
    set_frame(hud_w, frame);
    if (g_ready) icon(&k_icon_cursor, 0, hx, hy, -8, -8, C_CURSOR);
}

void battle_hud_start_word(float hud_w, int frame, int ready) {
    /* Big blocky green as the original's, centred; drawn in the shell's font
     * until the disc's own READY / GO picture is mapped (ACG1PLUS). */
    set_frame(hud_w, frame);
    const char *w = ready ? "READY" : "GO";
    const float size = 26.0f * g_s;   /* 26 PS1 lines a letter: READY spans ~130 of 320, readable at 240p */
    const float tw = size * (float)SDL_strlen(w);
    float cx, cy;
    battle_hud_point(hud_w, frame, 0, 160, 100, &cx, &cy);
    acr_hud_text_size(cx - tw * 0.5f + 3, cy - size * 0.5f + 3, w, size, HUD(0, 40, 0), 200);   /* shadow */
    acr_hud_text_size(cx - tw * 0.5f, cy - size * 0.5f, w, size, HUD(60, 255, 40), 255);
}

/* ---- the FCS lock sight ---- */

void battle_hud_sight(const float hx[8], const float hy[8], float width, int locked) {
    /* (VS 0x800576E0: colours 9 and 10 of 0x8008FDC8) */
    uint8_t c[3] = { 160, 80, 50 };
    if (!locked) hud_look_tint(70, 150, 60, c);
    float ix[8], iy[8];
    if (hud_look_inset(hx, hy, 8, width, ix, iy) > 0.0f) {
        /* The band: between the sight's own outline and the same outline
         * moved inward, one four-sided piece a side. */
        acr_vtx q[48];
        int n = 0;
        for (int k = 0; k < 8; ++k) {
            const int j = (k + 1) & 7;
            const acr_vtx a = { hx[k], hy[k], 0, c[0], c[1], c[2], 255, 0, 0 }, b = { hx[j], hy[j], 0, c[0], c[1], c[2], 255, 0, 0 };
            const acr_vtx d = { ix[k], iy[k], 0, c[0], c[1], c[2], 255, 0, 0 }, e = { ix[j], iy[j], 0, c[0], c[1], c[2], 255, 0, 0 };
            q[n++] = a; q[n++] = b; q[n++] = e;
            q[n++] = a; q[n++] = e; q[n++] = d;
        }
        acr_render_tris(q, n, 0);
    }
    /* The sight's own line, as it always was (SMALL is only this). */
    for (int k = 0; k < 8; ++k)
        acr_hud_line(hx[k], hy[k], hx[(k + 1) & 7], hy[(k + 1) & 7], c[0], c[1], c[2], 255);
}
