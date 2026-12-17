/* [Gen2] Armored Core 2's battle HUD, as the game draws it
 * (docs/research/gen2-hud.md). SLUS_200.14 draws it as 34 pieces from a
 * table at 0x3C2AA0 (dispatcher 0x115078); the ones a one-player fight
 * shows are drawn here at their own places on the PS2's 640 x 448 screen,
 * with the game's own pictures (file 10's HUD sheets, written by acr-import
 * to <import>/gen2/ac2/hud) and its colours. The fixed pictures of each
 * piece came out of the game's own draw code, run in an emulator
 * (tools/gen2/hud_emu.py); the moving parts (digits, bars, the radar, the
 * tapes) are the game's rules, written out below with the addresses.
 *
 * The head's maker picks the design (0x115078 reads the head's maker byte):
 * Zio heads get the rounded frames (sheets C, D), the rest the angular
 * ones (sheet A). Colours: the HUD's colour from the player's HUD COLOR
 * (AC2's own table 0x3C2A20, orange the standard), and the game's fixed
 * colours for the weapons, warnings and messages. */
#include "battle_hud.h"
#include "battle_warn.h"
#include "hud_look.h"

#include <SDL3/SDL.h>

#include "../../model/acr_png.h"
#include "../../render/acr_render.h"

typedef struct g2_spr { uint8_t sheet; uint8_t u, v, tw, th; int16_t x, y; uint8_t w, h; } g2_spr;

/* Generated from SLUS_200.14 by tools/gen2/hud_emu.py --table (docs/research/gen2-hud.md):
 * the fixed pictures of each AC2 HUD element, for Zio heads [0] and the others [1].
 * sheet (0-3 = hud-a..d), u, v, texels w, h, then screen x, y, w, h (640 x 448). */
static const g2_spr k_spr[] = {
    { 3, 144, 52, 112, 112, 512, 16, 112, 112 },
    { 3, 104, 104, 40, 40, 510, 16, 40, 40 },
    { 3, 104, 52, 36, 52, 446, 50, 36, 52 },
    { 3, 116, 52, 28, 52, 482, 50, 28, 52 },
    { 3, 24, 52, 20, 48, 16, 16, 20, 48 },
    { 3, 32, 52, 64, 48, 36, 16, 64, 48 },
    { 3, 60, 52, 32, 40, 100, 16, 32, 40 },
    { 3, 60, 52, 44, 40, 132, 16, 44, 40 },
    { 0, 184, 238, 24, 8, 24, 51, 24, 8 },
    { 0, 184, 238, 24, 8, 24, 51, 24, 8 },
    { 3, 112, 158, 32, 14, 16, 64, 32, 14 },
    { 3, 120, 158, 24, 14, 48, 64, 24, 14 },
    { 3, 120, 158, 24, 14, 72, 64, 24, 14 },
    { 3, 120, 158, 12, 14, 96, 64, 12, 14 },
    { 3, 0, 132, 40, 24, 108, 54, 40, 24 },
    { 3, 20, 132, 28, 24, 148, 54, 28, 24 },
    { 0, 120, 238, 88, 8, 21, 68, 88, 8 },
    { 2, 232, 140, 20, 84, 16, 100, 20, 84 },
    { 2, 232, 156, 20, 64, 16, 184, 20, 64 },
    { 2, 232, 156, 20, 64, 16, 248, 20, 64 },
    { 2, 232, 156, 24, 60, 16, 312, 24, 60 },
    { 2, 232, 192, 24, 32, 16, 372, 24, 32 },
    { 2, 232, 212, 24, 28, 16, 404, 24, 28 },
    { 1, 128, 104, 108, 12, 462, 420, 108, 12 },
    { 0, 252, 232, 4, 4, 620, 421, 4, 4 },
    { 0, 232, 248, 8, 8, 572, 422, 8, 8 },
    { 0, 224, 248, 8, 8, 452, 422, 8, 8 },
    { 1, 88, 168, 88, 88, 44, 338, 88, 88 },
    { 1, 56, 142, 60, 26, 96, 406, 60, 26 },
    { 1, 84, 142, 44, 26, 156, 406, 44, 26 },
    { 0, 220, 228, 32, 8, 159, 418, 32, 8 },
    { 2, 232, 156, 4, 68, 224, 0, 4, 68 },
    { 2, 232, 156, 4, 68, 224, 68, 4, 68 },
    { 2, 244, 244, 12, 12, 224, 136, 12, 12 },
    { 2, 248, 156, 4, 60, 232, 148, 4, 60 },
    { 2, 248, 156, 4, 60, 232, 208, 4, 60 },
    { 2, 232, 244, 12, 12, 224, 268, 12, 12 },
    { 2, 232, 156, 4, 68, 224, 280, 4, 68 },
    { 2, 232, 156, 4, 68, 224, 348, 4, 68 },
    { 2, 232, 156, 4, 32, 224, 416, 4, 32 },
    { 2, 248, 156, 4, 68, 412, 0, 4, 68 },
    { 2, 248, 156, 4, 68, 412, 68, 4, 68 },
    { 2, 232, 244, 12, 12, 404, 136, 12, 12 },
    { 2, 232, 156, 4, 60, 404, 148, 4, 60 },
    { 2, 232, 156, 4, 60, 404, 208, 4, 60 },
    { 2, 244, 244, 12, 12, 404, 268, 12, 12 },
    { 2, 248, 156, 4, 68, 412, 280, 4, 68 },
    { 2, 248, 156, 4, 68, 412, 348, 4, 68 },
    { 2, 248, 156, 4, 32, 412, 416, 4, 32 },
    { 0, 64, 0, 112, 112, 512, 16, 112, 112 },
    { 0, 4, 0, 60, 52, 448, 52, 60, 52 },
    { 0, 216, 64, 32, 44, 16, 16, 32, 44 },
    { 0, 220, 64, 32, 44, 48, 16, 32, 44 },
    { 0, 220, 64, 32, 44, 80, 16, 32, 44 },
    { 0, 220, 64, 32, 44, 112, 16, 32, 44 },
    { 0, 224, 64, 32, 44, 144, 16, 32, 44 },
    { 0, 184, 238, 24, 8, 21, 18, 24, 8 },
    { 0, 232, 108, 8, 20, 16, 60, 8, 20 },
    { 0, 140, 144, 64, 4, 24, 76, 64, 4 },
    { 0, 140, 144, 20, 4, 88, 76, 20, 4 },
    { 0, 240, 124, 8, 8, 108, 76, 8, 8 },
    { 0, 140, 144, 52, 4, 116, 80, 52, 4 },
    { 0, 248, 108, 8, 24, 168, 60, 8, 24 },
    { 0, 120, 238, 88, 8, 27, 64, 88, 8 },
    { 0, 176, 0, 24, 60, 16, 100, 24, 60 },
    { 0, 176, 20, 24, 40, 16, 160, 24, 40 },
    { 0, 176, 20, 24, 40, 16, 200, 24, 40 },
    { 0, 176, 60, 28, 36, 16, 240, 28, 36 },
    { 0, 176, 76, 28, 20, 16, 276, 28, 20 },
    { 0, 176, 76, 28, 20, 16, 296, 28, 20 },
    { 0, 176, 76, 28, 20, 16, 316, 28, 20 },
    { 0, 176, 76, 28, 20, 16, 336, 28, 20 },
    { 0, 176, 76, 28, 20, 16, 356, 28, 20 },
    { 0, 176, 76, 28, 20, 16, 376, 28, 20 },
    { 0, 176, 76, 28, 36, 16, 396, 28, 36 },
    { 1, 128, 116, 108, 12, 461, 420, 108, 12 },
    { 0, 252, 232, 4, 4, 620, 421, 4, 4 },
    { 0, 232, 248, 8, 8, 572, 422, 8, 8 },
    { 0, 224, 248, 8, 8, 452, 422, 8, 8 },
    { 1, 0, 168, 88, 88, 48, 344, 88, 88 },
    { 1, 200, 148, 56, 28, 136, 404, 56, 28 },
    { 0, 220, 228, 32, 8, 152, 418, 32, 8 },
    { 2, 168, 244, 24, 4, 212, 84, 24, 4 },
    { 2, 168, 244, 24, 4, 404, 84, 24, 4 },
    { 2, 168, 252, 24, 4, 212, 344, 24, 4 },
    { 2, 168, 252, 24, 4, 404, 344, 24, 4 },
};
enum { G2E_0, G2E_1, G2E_2, G2E_3, G2E_8, G2E_18, G2E_33 };
static const struct { uint16_t first, count; } k_el[2][7] = {
    { { 0, 4 }, { 4, 6 }, { 10, 7 }, { 17, 6 }, { 23, 4 }, { 27, 4 }, { 31, 18 } },
    { { 49, 2 }, { 51, 6 }, { 57, 7 }, { 64, 11 }, { 75, 4 }, { 79, 3 }, { 82, 4 } },
};

enum { SH_A, SH_B, SH_C, SH_D, SH_E, SH_F, SHEETS };
static uint32_t g_tex[SHEETS];
static int g_tex_w[SHEETS], g_tex_h[SHEETS];
static int g_ok, g_tried;
static uint64_t g_tried_ms;

static uint32_t load_png(const char *path, int *w, int *h) {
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
        *w = img.w;
        *h = img.h;
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return tex;
}

int battle_hud_gen2_ready(const char *import_dir) {
    if (g_ok || !import_dir) return g_ok;
    /* An import may arrive while the game runs (RE-IMPORT DISC): look again
     * now and then, not every frame. */
    const uint64_t now = SDL_GetTicks();
    if (g_tried && now - g_tried_ms < 5000) return 0;
    g_tried = 1;
    g_tried_ms = now;
    static const char *const k_name[SHEETS] = { "hud-a", "hud-b", "hud-c", "hud-d", "hud-e", "hud-f" };
    int ok = 1;
    for (int i = 0; i < SHEETS; ++i) {
        char path[1024];
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/hud/%s.png", import_dir, k_name[i]);
        if (!g_tex[i]) g_tex[i] = load_png(path, &g_tex_w[i], &g_tex_h[i]);
        if (!g_tex[i]) ok = 0;
    }
    g_ok = ok;
    return g_ok;
}

/* ---- the PS2 screen on the HUD grid ---- */

/* 640 x 448 PS2 pixels over the 4:3 frame battle_hud.c uses (its PS1
 * 320 x 240 times two across, 480 / 448 down), so the two HUDs line up.
 * Anchors as battle_hud.c: the left and right columns move out in WIDE. */
static float g_sx, g_sy, g_ox[3];

static void set_frame(float hud_w, int frame) {
    const float s = hud_w >= 640.0f ? 2.0f : hud_w / 320.0f;
    const float w = 320.0f * s;
    g_ox[1] = (hud_w - w) * 0.5f;
    g_ox[0] = frame == BATTLE_HUD_FRAME_WIDE ? 0.0f : g_ox[1];
    g_ox[2] = frame == BATTLE_HUD_FRAME_WIDE ? hud_w - w : g_ox[1];
    g_sx = s * 0.5f;
    g_sy = s * 0.5f * 480.0f / 448.0f;
}

#define L (-1)
#define M 0
#define R 1

typedef struct col { int r, g, b, a; } col;   /* PS2 values: 128 = as the texture is */

/* The PS2 tints a texel by colour / 128 (and alpha 128 = solid); the PNGs
 * carry the greys up to 255 at 160 (acr-import), so the tint is colour x
 * 160 / 128 here, and the alpha doubled. */
static uint8_t tint(int c) { const int v = c * 160 / 128; return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }
static uint8_t alpha(int a) { const int v = a * 2; return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void spr(int an, int sheet, float u, float v, float tw, float th, float x, float y, float w, float h, col c) {
    if (!g_tex[sheet]) return;
    acr_hud_sprite(g_tex[sheet], g_tex_w[sheet], g_tex_h[sheet], u, v, tw, th, g_ox[an + 1] + x * g_sx, y * g_sy,
                   w * g_sx, h * g_sy, tint(c.r), tint(c.g), tint(c.b), alpha(c.a), ACR_HUD_ALPHA);
}

/* AC2's lit / dim labels and its messages: the picture taken off the
 * screen (GS ALPHA 2,0,0,1 in grey) then added in its colour (0,2,0,1).
 * Subtracting is a darkening here, then the colour is added. */
static void spr_lit(int an, int sheet, float u, float v, float tw, float th, float x, float y, col c, int shade) {
    if (!g_tex[sheet]) return;
    const float hx = g_ox[an + 1] + x * g_sx, hy = y * g_sy;
    acr_hud_sprite(g_tex[sheet], g_tex_w[sheet], g_tex_h[sheet], u, v, tw, th, hx, hy, tw * g_sx, th * g_sy, 0, 0, 0,
                   alpha(shade), ACR_HUD_ALPHA);
    const int k = c.a > 128 ? 128 : c.a < 0 ? 0 : c.a;
    acr_hud_sprite(g_tex[sheet], g_tex_w[sheet], g_tex_h[sheet], u, v, tw, th, hx, hy, tw * g_sx, th * g_sy,
                   (uint8_t)(tint(c.r) * k / 128), (uint8_t)(tint(c.g) * k / 128), (uint8_t)(tint(c.b) * k / 128), 255,
                   ACR_HUD_ADD);
}

static void box(int an, float x, float y, float w, float h, col c) {
    /* the game's bars are a solid texel of sheet A (240,132)-(255,144) */
    spr(an, SH_A, 241, 133, 1, 1, x, y, w, h, c);
}

/* A piece's fixed pictures (the table above). */
static void fixed(int an, int maker, int el, col c) {
    const int first = k_el[maker][el].first, n = k_el[maker][el].count;
    for (int i = first; i < first + n; ++i) {
        const g2_spr *p = &k_spr[i];
        spr(an, p->sheet, p->u, p->v, p->tw, p->th, p->x, p->y, p->w, p->h, c);
    }
}

/* ---- the game's fonts (0x3C2968, all sheet A) ---- */

enum { F_BIG, F_MID, F_12X14, F_12X8, F_8X8 };

/* One string; returns the x after it. Only the characters each font has. */
static float text(int an, int font, float x, float y, const char *s, col c) {
    for (; *s; ++s) {
        const char ch = *s;
        const int d = ch >= '0' && ch <= '9' ? ch - '0' : -1;
        switch (font) {
        case F_BIG:     /* 0x112ED8: 36 x 28, 38 apart */
            if (d >= 0) spr(an, SH_A, d < 4 ? d * 36 : (d - 4) * 36, d < 4 ? 168 : 196, 36, 28, x, y, 36, 28, c);
            x += 38;
            break;
        case F_MID:     /* 0x112FE8: 26 x 20, 28 apart */
            if (d >= 0) spr(an, SH_A, (d % 5) * 26, 128 + (d / 5) * 20, 26, 20, x, y, 26, 20, c);
            x += 28;
            break;
        case F_12X14:   /* 0x113120: 12 x 14 ("0123456789cSW"), '.' 4 wide */
            if (d >= 0) spr(an, SH_A, d * 12, 224, 12, 14, x, y, 12, 14, c);
            else if (ch == 'c') spr(an, SH_A, 120, 224, 12, 14, x, y, 12, 14, c);
            else if (ch == '.') { spr(an, SH_A, 252, 232, 4, 4, x, y + 10, 4, 4, c); x += 4; break; }
            else if (ch == '%') spr(an, SH_A, 232, 238, 12, 8, x, y + 5, 12, 8, c);
            else if (ch == '-') spr(an, SH_A, 244, 206, 12, 4, x, y + 2, 12, 4, c);
            x += 12;
            break;
        case F_12X8:    /* 0x113300: 12 x 8 */
            if (d >= 0) spr(an, SH_A, d * 12, 238, 12, 8, x, y, 12, 8, c);
            else if (ch == '/') spr(an, SH_A, 220, 238, 12, 8, x, y, 12, 8, c);
            else if (ch == '-') spr(an, SH_A, 244, 207, 12, 4, x, y + 2, 12, 4, c);
            x += 12;
            break;
        default:        /* 0x113450: 8 x 8 */
            if (d >= 0) spr(an, SH_A, d * 8, 248, 8, 8, x, y, 8, 8, c);
            else if (ch == '/') spr(an, SH_A, 236, 228, 8, 4, x, y + 2, 8, 4, c);
            else if (ch == '-') spr(an, SH_A, 244, 238, 8, 4, x, y + 2, 8, 4, c);
            x += 8;
            break;
        }
    }
    return x;
}

/* ---- colours ---- */

/* AC2's HUD colours (0x3C2A20, by the player's choice): orange is its
 * standard, as green is Master of Arena's; HUD COLOR's other picks go to
 * AC2's nearest. */
static col hud_colour(void) {
    switch (hud_look_color()) {
    case HUD_LOOK_CYAN:   return (col){ 50, 175, 148, 128 };
    case HUD_LOOK_BLUE:   return (col){ 50, 114, 201, 128 };
    case HUD_LOOK_PURPLE: return (col){ 141, 67, 196, 128 };
    case HUD_LOOK_PINK:   return (col){ 170, 77, 118, 128 };
    case HUD_LOOK_WHITE:  return (col){ 190, 190, 190, 128 };
    default:              return (col){ 205, 115, 30, 128 };
    }
}
static const col k_red = { 255, 70, 60, 128 };        /* 0x3C2910 */
static const col k_green = { 15, 215, 65, 128 };      /* 0x3C2920: the weapon in hand */
static const col k_msg = { 180, 90, 50, 128 };        /* 0x3C2930: the messages */
static const col k_bar_red = { 255, 0, 0, 128 };      /* 0x3C2940: the energy bar's red zone */
static const col k_other = { 208, 143, 24, 128 };     /* 0x3C2950: the other weapons */

/* ---- the pieces ---- */

/* Piece 0 (0x115CA8): the radar. Its screen (sheet E, one of four
 * pictures, the left half drawn and mirrored) added in the HUD colour, the
 * frame, the compass letters going round it (N E S W at 56 from the
 * middle, turned with the AC), and the other ACs. */
static void radar(const battle_hud_state *s, int maker, col c) {
    const int sc = s->gen2.scope < 0 || s->gen2.scope > 3 ? 1 : s->gen2.scope;
    if (g_tex[SH_E]) {
        const float hx = g_ox[2], k = (float)c.a / 128.0f;
        acr_hud_sprite(g_tex[SH_E], g_tex_w[SH_E], g_tex_h[SH_E], (float)(sc * 44), 0, 44, 88, hx + 523 * g_sx, 28 * g_sy,
                       44 * g_sx, 88 * g_sy, (uint8_t)(tint(c.r) * k), (uint8_t)(tint(c.g) * k), (uint8_t)(tint(c.b) * k), 255,
                       ACR_HUD_ADD);
        acr_hud_sprite(g_tex[SH_E], g_tex_w[SH_E], g_tex_h[SH_E], (float)(sc * 44 + 44), 0, -44, 88, hx + 567 * g_sx,
                       28 * g_sy, 44 * g_sx, 88 * g_sy, (uint8_t)(tint(c.r) * k), (uint8_t)(tint(c.g) * k),
                       (uint8_t)(tint(c.b) * k), 255, ACR_HUD_ADD);
    }
    fixed(R, maker, G2E_0, c);
    const float a = (float)s->heading * (6.2831853f / 4096.0f);
    /* N E S W: sheet A's 12 x 8 letters, top-left at (564, 69) + the point */
    static const struct { int u, v; } k_letter[4] = { { 132, 238 }, { 144, 238 }, { 132, 228 }, { 144, 228 } };
    for (int i = 0; i < 4; ++i) {
        const float t = (float)i * 1.5707963f - a;
        spr(R, SH_A, (float)k_letter[i].u, (float)k_letter[i].v, 12, 8, 564 + 56 * SDL_sinf(t), 69 - 56 * SDL_cosf(t), 12, 8, c);
    }
    /* The other ACs (ours: AC2's blips are not yet read from the game):
     * dots inside the screen's circle, the radar's range to its edge. */
    const float range = s->radar_range > 0 ? (float)s->radar_range : 5000.0f, kk = 42.0f / range;
    const float sn = SDL_sinf(a), cs = SDL_cosf(a);
    for (int i = -1; i < s->others && i < BATTLE_HUD_MAX_OTHERS; ++i) {
        int dx, dz, ally;
        if (i < 0) { if (!s->enemy_on_radar) continue; dx = s->enemy_dx; dz = s->enemy_dz; ally = 0; }
        else { dx = s->other[i].dx; dz = s->other[i].dz; ally = s->other[i].ally; }
        const float fwd = (float)dx * sn + (float)dz * cs, rgt = (float)dx * cs - (float)dz * sn;
        const float bx = rgt * kk, by = -fwd * kk;
        if (bx * bx + by * by > 42.0f * 42.0f) continue;
        const col bc = ally ? (col){ 70, 180, 200, 128 } : k_red;
        box(R, 567 + bx - 2, 72 + by - 2, 4, 4, bc);
    }
    box(R, 566, 71, 2, 2, c);   /* the AC itself */
}

/* Piece 1 (0x1160E0): AP, four big digits ("%04d"), red when low. */
static void ap(const battle_hud_state *s, int maker, col c) {
    fixed(L, maker, G2E_1, c);
    char line[16];
    const int v = s->ap < 0 ? 0 : s->ap > 9999 ? 9999 : s->ap;
    SDL_snprintf(line, sizeof line, "%04d", v);
    text(L, F_BIG, 21, maker ? 28 : 20, line, battle_warn_ap_low(s->ap, s->ap_max) ? k_red : c);
}

/* Piece 2 (0x1164E0): the enemy's AP. */
static void enemy_ap(const battle_hud_state *s, int maker, col c) {
    fixed(L, maker, G2E_2, c);
    char line[16];
    SDL_snprintf(line, sizeof line, "%04d", s->enemy_ap > 9999 ? 9999 : s->enemy_ap);
    text(L, F_12X14, maker ? 120 : 122, maker ? 64 : 60, line, c);
}

/* Piece 3 (0x116908): the energy bar, 300 lines up from y 416, x 20-32:
 * the energy in the HUD colour, red up to the red zone (all of it while it
 * charges). */
static void energy(const battle_hud_state *s, int maker, col c) {
    fixed(L, maker, G2E_3, c);
    const long long cap = s->gen2.energy_max > 0 ? s->gen2.energy_max : 1;
    const long long e = s->gen2.energy < 0 ? 0 : s->gen2.energy > cap ? cap : s->gen2.energy;
    const long long red_e = s->gen2.charging ? cap : s->gen2.red_zone;
    const float fill = (float)(e * 300 / cap), red = (float)((red_e < e ? red_e : e) * 300 / cap);
    if (fill > red) box(L, 20, 416 - fill, 12, fill - red, c);
    if (red > 0) box(L, 20, 416 - red, 12, red, k_bar_red);
}

/* Piece 4 (0x116E30): the weapons. The one in hand: its slot's name (sheet
 * B, v 8 x slot), picture (sheet C, v 32 x slot) and label (sheet A),
 * ammo "%4d/%4d"; the others listed under it, smaller. Green in hand, the
 * rest amber, red with no ammo left. */
static void weapons(const battle_hud_state *s) {
    if (s->weapons <= 0 || s->current >= s->weapons) return;
    char line[24];
    const battle_hud_weapon *w = &s->weapon[s->current];
    int slot = s->gen2.slot[s->current];
    if (slot < 0 || slot > 3) slot = 0;
    const col cw = w->ammo_max > 0 && w->ammo <= 0 ? k_red : k_green;
    spr(R, SH_B, 0, (float)(8 * slot), 188, 8, 436, 136, 188, 8, cw);
    spr(R, SH_C, 0, (float)(32 * slot), 108, 32, 516, 148, 108, 32, cw);
    spr(R, SH_A, 148, (float)(148 + 12 * slot), 72, 12, 516, 180, 72, 12, cw);
    spr(R, SH_A, 220, 184, 36, 12, 588, 180, 36, 12, cw);
    if (w->ammo_max > 0) {
        SDL_snprintf(line, sizeof line, "%4d/%4d", w->ammo < 0 ? 0 : w->ammo % 10000, w->ammo_max % 10000);
        text(R, F_12X8, 516, 196, line, cw);
    }
    int k = 0;
    for (int i = 0; i < s->weapons && k < 3; ++i) {
        if (i == s->current) continue;
        const battle_hud_weapon *o = &s->weapon[i];
        int os = s->gen2.slot[i];
        if (os < 0 || os > 3) os = 0;
        const col co = o->ammo_max > 0 && o->ammo <= 0 ? k_red : k_other;
        spr(R, SH_B, 0, (float)(64 + 8 * os), 128, 8, 496, (float)(212 + 24 * k), 128, 8, co);
        if (o->ammo_max > 0) {
            SDL_snprintf(line, sizeof line, "%4d/%4d", o->ammo < 0 ? 0 : o->ammo % 10000, o->ammo_max % 10000);
            text(R, F_8X8, 552, (float)(222 + 24 * k), line, co);
        }
        ++k;
    }
}

/* Pieces 5 and 6 (0x117258, 0x1173E0): the message lists. Left: the
 * system's (sheet C, u 0, v 144 + 10 x id: SYSTEM ERROR, OPTIMIZING,
 * RADAR ERROR, FCS ERROR, DANGER HEAT, ...), from (44, 91), 12 apart.
 * Right: the fight's (u 144, v 80 + 10 x id: HIT, DAMAGE, CHARGING,
 * ARMOR LOW, DESTROY, GUARD), from (512, 287). */
enum { MSG_SYSTEM_ERROR = 0, MSG_DANGER_HEAT = 4, MSG_ENERGY_DOWN = 9 };
enum { MSG_HIT = 0, MSG_DAMAGE = 1, MSG_CHARGING = 2, MSG_ARMOR_LOW = 3 };
static void messages(const battle_hud_state *s) {
    int left[4], nl = 0, right[4], nr = 0;
    if (s->messages & BATTLE_HUD_MSG_SYSTEM_ERROR) left[nl++] = MSG_SYSTEM_ERROR;
    if (s->gen2.overheat) left[nl++] = MSG_DANGER_HEAT;
    if (s->messages & BATTLE_HUD_MSG_HIT) right[nr++] = MSG_HIT;
    if (s->messages & BATTLE_HUD_MSG_DAMAGED) right[nr++] = MSG_DAMAGE;
    if (s->messages & BATTLE_HUD_MSG_CHARGING) right[nr++] = MSG_CHARGING;
    if (s->messages & BATTLE_HUD_MSG_ARMOR_LOW) right[nr++] = MSG_ARMOR_LOW;
    for (int k = 0; k < nl; ++k)
        spr_lit(L, SH_C, 0, (float)(144 + 10 * left[k]), 168, 10, 44, (float)(91 + 12 * k), k_msg, 128);
    for (int k = 0; k < nr; ++k)
        spr_lit(R, SH_C, 144, (float)(80 + 10 * right[k]), 112, 10, 512, (float)(287 + 12 * k), k_msg, 128);
}

/* Piece 7 (0x117D80): MISSION TIME, MM:SS in the middle digits. */
static void mission_clock(const battle_hud_state *s, col c) {
    const int secs = (s->time_ms + 999) / 1000;
    char line[8];
    SDL_snprintf(line, sizeof line, "%02d", secs / 60 % 100);
    text(M, F_MID, 262, 40, line, c);
    SDL_snprintf(line, sizeof line, "%02d", secs % 60);
    text(M, F_MID, 324, 40, line, c);
    spr(M, SH_A, 252, 236, 4, 20, 318, 40, 4, 20, c);
    spr(M, SH_A, 80, 248, 80, 8, 280, 63, 80, 8, c);
    spr(M, SH_B, 236, 60, 20, 8, 260, 62, 20, 8, c);
    spr(M, SH_B, 236, 52, 20, 8, 360, 62, 20, 8, c);
}

/* Piece 8 (0x118050): the AC's temperature, a bar x 463-563 (999 to the
 * full bar) and "%3d"; red when it overheats. */
static void heat(const battle_hud_state *s, int maker, col c) {
    fixed(R, maker, G2E_8, c);
    const long long lim = s->gen2.heat_limit > 0 ? s->gen2.heat_limit : 999;
    long long t = s->gen2.heat < 0 ? 0 : s->gen2.heat;
    if (lim != 999) t = t * 999 / lim;   /* the link's own scale to AC2's 0-999 */
    if (t > 999) t = 999;
    const col tc = s->gen2.overheat ? k_red : c;
    if (t > 0) box(R, 463, 422, (float)t * 100.0f / 999.0f, 8, tc);
    char line[8];
    SDL_snprintf(line, sizeof line, "%3d", (int)t);
    text(R, F_12X8, 584, 422, line, tc);
}

/* Piece 18 (0x11B160): the speed, "%3d." and its tenth, and the dial
 * (sheet F): its texels' alpha runs 216 to 0 round the ring and the game
 * draws those at or over 216 - km/h x 216 / 1000 (GS alpha test), so the
 * ring fills from the bottom up the left and over as the speed climbs.
 * Here the same part of the ring is drawn as a fan. */
static void speed(const battle_hud_state *s, int maker, col c) {
    fixed(L, maker, G2E_18, c);
    const int v = s->gen2.kmh_x10 < 0 ? 0 : s->gen2.kmh_x10 > 9999 ? 9999 : s->gen2.kmh_x10;
    char line[8];
    SDL_snprintf(line, sizeof line, "%3d.", v / 10);
    text(L, F_12X14, maker ? 100 : 107, 412, line, c);
    SDL_snprintf(line, sizeof line, "%d", v % 10);
    text(L, F_12X8, maker ? 140 : 147, 417, line, c);
    if (!g_tex[SH_F]) return;
    /* ref = 216 - speed x 216 / 10000 (tenths), 1..216; texel alpha a sits
     * at angle 180 + (147 - a) x 90 / 64 degrees (y down) round (40, 40). */
    float ref = 216.0f - (float)v * 216.0f / 10000.0f;
    if (ref < 1) ref = 1;
    if (ref > 216) ref = 216;
    const float a0 = (180.0f + (147.0f - 216.5f) * 90.0f / 64.0f) * 0.0174533f;
    const float a1 = (180.0f + (147.0f - ref + 0.5f) * 90.0f / 64.0f) * 0.0174533f;
    if (a1 <= a0) return;
    const float x0 = maker ? 52.0f : 48.0f, y0 = maker ? 348.0f : 342.0f;   /* 0x11B484 / 0x11B4B0 */
    const float tw = (float)g_tex_w[SH_F], th = (float)g_tex_h[SH_F];
    const float ox = g_ox[0];
    const uint8_t r = tint(c.r), g = tint(c.g), b = tint(c.b);
    acr_vtx q[3 * 48];
    int n = 0;
    for (int i = 0; i < 48; ++i) {
        /* the ring lies inside the circle of 40 round (40, 40): a fan a
         * shade wider covers it and stays on the picture */
        const float t0 = a0 + (a1 - a0) * (float)i / 48.0f, t1 = a0 + (a1 - a0) * (float)(i + 1) / 48.0f;
        const float px[3] = { 40, 40 + 40.5f * SDL_cosf(t0), 40 + 40.5f * SDL_cosf(t1) };
        const float py[3] = { 40, 40 + 40.5f * SDL_sinf(t0), 40 + 40.5f * SDL_sinf(t1) };
        for (int j = 0; j < 3; ++j) {
            const float ex = px[j] < 0 ? 0 : px[j] > 80 ? 80 : px[j], ey = py[j] < 0 ? 0 : py[j] > 80 ? 80 : py[j];
            q[n++] = (acr_vtx){ ox + (x0 + ex) * g_sx, (y0 + ey) * g_sy, 0, r, g, b, 255, ex / tw, ey / th };
        }
    }
    acr_render_tris(q, n, g_tex[SH_F]);
}

/* Piece 19 (0x11B5C0): OVER BOOST, dim until it burns, then red and
 * pulsing (a sine, 64 frames). */
static void over_boost(const battle_hud_state *s, int frame) {
    col c = { 80, 80, 80, 80 };
    if (s->gen2.ob == 2) {
        const float p = 0.5f + 0.5f * SDL_sinf((float)frame * (6.2831853f / 64.0f));
        c = (col){ 255, 70, 60, 64 + (int)(64.0f * p) };
    }
    spr_lit(L, SH_C, 169, 216, 52, 28, 64, 369, c, 80);
}

/* Pieces 20-22 (0x117B30, 0x117550, 0x117938): EXTENSION OPERATING,
 * LEAVING AREA, LOCKED; grey until lit, then (255, 80, 80). */
static void lamps(const battle_hud_state *s) {
    const col dim = { 80, 80, 80, 80 }, lit = { 255, 80, 80, 128 };
    spr_lit(R, SH_C, 168, 140, 64, 36, 448, 16, dim, 80);
    spr_lit(R, SH_C, 120, 128, 20, 10, 489, 41, dim, 80);
    spr_lit(R, SH_C, 168, 176, 50, 22, 458, 58, s->messages & BATTLE_HUD_MSG_LEAVING_AREA ? lit : dim, 80);
    spr_lit(R, SH_C, 168, 200, 50, 16, 458, 86, s->gen2.locked ? lit : dim, 80);
}

/* Piece 33 (0x11B7D0): the altitude tapes either side of the sight, x 224
 * and 408, y 84-344: a tick picture (sheet C (124, 68), 8 x 40) every 50
 * units (0.8 lines a unit) scrolling with the height, the right one
 * labelled ("%d", 8 x 8 digits at x 418, the minus before them) where the
 * label fits between y 84 and 336. */
static void altitude(const battle_hud_state *s, int maker, col c) {
    fixed(M, maker, G2E_33, c);
    const float alt = s->gen2.alt;
    const float base = 204.0f + 0.8f * alt;   /* the y of height 0 */
    for (int side = 0; side < 2; ++side) {
        const float x = side ? 408.0f : 224.0f;
        float y = 84;
        while (y < 344) {
            float ph = SDL_fmodf(y - base, 40.0f);
            if (ph < 0) ph += 40.0f;
            float h = 40.0f - ph;
            if (y + h > 344) h = 344 - y;
            spr(M, SH_C, 124, 68 + ph, 8, h, x, y, 8, h, c);
            y += h;
        }
    }
    const int top = (int)SDL_floorf((alt + 150.0f) / 50.0f) + 1;
    for (int k = top; k > top - 8; --k) {
        const int lv = k * 50;
        const float y = base - 0.8f * (float)lv;
        if (y < 84 || y > 336) continue;
        char line[12];
        SDL_snprintf(line, sizeof line, "%d", lv);
        text(M, F_8X8, 418, y, line, c);
    }
}

void battle_hud_gen2_draw(const battle_hud_state *s, float hud_w, int frame) {
    set_frame(hud_w, frame);
    const int maker = s->gen2.maker ? 1 : 0;
    const col c = hud_colour();
    altitude(s, maker, c);
    radar(s, maker, c);
    ap(s, maker, c);
    if (s->enemy_ap >= 0) enemy_ap(s, maker, c);
    energy(s, maker, c);
    weapons(s);
    messages(s);
    if (s->time_ms >= 0) mission_clock(s, c);
    heat(s, maker, c);
    speed(s, maker, c);
    over_boost(s, frame);
    lamps(s);
}
