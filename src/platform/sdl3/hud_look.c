#include "hud_look.h"

#include <math.h>

/* Each colour as the hue that pure green (120 degrees) becomes, with the
 * colour's strength and brightness scaled. A shade a little off pure green
 * (the minty radar frame, the olive radar back) stays a little off the new
 * hue, by about a third as much, so the HUD's pieces still differ. Blue,
 * purple and pink are made paler and brighter: at green's own strength
 * they read much darker than green does, too dark for small HUD text on a
 * 240-line screen. No yellow, orange or red: the HUD uses those itself
 * (selected weapon, warnings, locks, low AP). */
#define GREEN_HUE 120.0f
#define OFF_HUE_KEPT 0.35f
typedef struct look_color { const char *name; float hue, strength, bright; } look_color;
static const look_color k_color[HUD_LOOK_COLORS] = {
    { "GREEN",  120.0f, 1.00f, 1.00f },
    { "CYAN",   180.0f, 1.00f, 1.00f },
    { "BLUE",   215.0f, 0.85f, 1.20f },
    { "PURPLE", 270.0f, 0.85f, 1.20f },
    { "PINK",   305.0f, 0.85f, 1.20f },   /* toward magenta: well clear of the red low-AP digits */
    { "WHITE",  120.0f, 0.00f, 1.15f },
};
static const char *const k_sight[HUD_LOOK_SIGHTS] = { "SMALL", "MEDIUM", "LARGE" };

static int g_color = HUD_LOOK_GREEN;

static int color_ok(int c) { return c >= 0 && c < HUD_LOOK_COLORS; }

const char *hud_look_color_name(int color) { return k_color[color_ok(color) ? color : 0].name; }
const char *hud_look_sight_name(int sight) { return k_sight[sight >= 0 && sight < HUD_LOOK_SIGHTS ? sight : 0]; }

void hud_look_set_color(int color) { g_color = color_ok(color) ? color : HUD_LOOK_GREEN; }
int  hud_look_color(void) { return g_color; }

static uint8_t to_byte(float v) {
    const int i = (int)(v * 255.0f + 0.5f);
    return (uint8_t)(i < 0 ? 0 : i > 255 ? 255 : i);
}

void hud_look_tint_as(int color, int r, int g, int b, uint8_t out[3]) {
    out[0] = (uint8_t)(r < 0 ? 0 : r > 255 ? 255 : r);
    out[1] = (uint8_t)(g < 0 ? 0 : g > 255 ? 255 : g);
    out[2] = (uint8_t)(b < 0 ? 0 : b > 255 ? 255 : b);
    if (!color_ok(color) || color == HUD_LOOK_GREEN) return;
    const look_color *c = &k_color[color];
    /* to hue (degrees), strength, brightness */
    const float fr = (float)out[0] / 255.0f, fg = (float)out[1] / 255.0f, fb = (float)out[2] / 255.0f;
    const float mx = fr > fg ? (fr > fb ? fr : fb) : (fg > fb ? fg : fb);
    const float mn = fr < fg ? (fr < fb ? fr : fb) : (fg < fb ? fg : fb);
    const float d = mx - mn;
    float h = 0.0f;
    if (d > 0.0f) {
        if (mx == fr) h = 60.0f * fmodf((fg - fb) / d, 6.0f);
        else if (mx == fg) h = 60.0f * ((fb - fr) / d + 2.0f);
        else h = 60.0f * ((fr - fg) / d + 4.0f);
    }
    float s = mx > 0.0f ? d / mx : 0.0f, v = mx;
    if (h > GREEN_HUE + 180.0f) h -= 360.0f;
    h = fmodf(c->hue + (h - GREEN_HUE) * OFF_HUE_KEPT + 720.0f, 360.0f);
    s *= c->strength;
    v *= c->bright;
    if (s > 1.0f) s = 1.0f;
    if (v > 1.0f) v = 1.0f;
    /* and back */
    const float k = v * s, hp = h / 60.0f;
    const float x = k * (1.0f - fabsf(fmodf(hp, 2.0f) - 1.0f)), m = v - k;
    float rr = 0, gg = 0, bb = 0;
    switch ((int)hp % 6) {
    case 0: rr = k; gg = x; break;
    case 1: rr = x; gg = k; break;
    case 2: gg = k; bb = x; break;
    case 3: gg = x; bb = k; break;
    case 4: rr = x; bb = k; break;
    default: rr = k; bb = x; break;
    }
    out[0] = to_byte(rr + m);
    out[1] = to_byte(gg + m);
    out[2] = to_byte(bb + m);
}

void hud_look_tint(int r, int g, int b, uint8_t out[3]) { hud_look_tint_as(g_color, r, g, b, out); }

float hud_look_sight_width(int sight, float units_per_pixel) {
    if (sight <= HUD_LOOK_SIGHT_SMALL || sight >= HUD_LOOK_SIGHTS) return 0.0f;
    const float want = sight == HUD_LOOK_SIGHT_MEDIUM ? 2.0f : 4.0f;      /* HUD units: 1 / 2 PS1 pixels */
    const float least = want * (units_per_pixel > 0.0f ? units_per_pixel : 0.0f);   /* 2 / 4 real pixels */
    return want > least ? want : least;
}

#define INSET_MAX 16

float hud_look_inset(const float *x, const float *y, int n, float width, float *ix, float *iy) {
    for (int i = 0; i < n && i < INSET_MAX; ++i) { ix[i] = x[i]; iy[i] = y[i]; }
    if (n < 3 || n > INSET_MAX || width <= 0.0f) return 0.0f;
    /* Which way round, and the middle. */
    float area = 0.0f, cx = 0.0f, cy = 0.0f;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        area += x[i] * y[j] - x[j] * y[i];
        cx += x[i]; cy += y[i];
    }
    if (fabsf(area) < 1e-3f) return 0.0f;
    cx /= (float)n; cy /= (float)n;
    const float way = area > 0.0f ? 1.0f : -1.0f;
    /* Each side's inward normal. A side with no length takes the one before. */
    float nx[INSET_MAX], ny[INSET_MAX];
    int have[INSET_MAX], any = 0;
    float shortest = 1e30f, inner = 1e30f;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const float dx = x[j] - x[i], dy = y[j] - y[i];
        const float len = sqrtf(dx * dx + dy * dy);
        have[i] = len > 1e-3f;
        if (!have[i]) continue;
        any = 1;
        nx[i] = -dy / len * way;
        ny[i] = dx / len * way;
        if (len < shortest) shortest = len;
        const float dist = (cx - x[i]) * nx[i] + (cy - y[i]) * ny[i];   /* the middle's distance to this side */
        if (dist < inner) inner = dist;
    }
    if (!any || inner <= 0.0f) return 0.0f;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) {
            if (have[i]) continue;
            const int p = (i + n - 1) % n;
            if (have[p]) { nx[i] = nx[p]; ny[i] = ny[p]; have[i] = 1; }
        }
    for (int i = 0; i < n; ++i) if (!have[i]) return 0.0f;
    /* A small sight: the band takes at most half the way to the middle,
     * and no more than its shortest side (the cut corners). */
    if (width > inner * 0.5f) width = inner * 0.5f;
    if (width > shortest) width = shortest;
    /* Each corner moves to where its two sides, both moved in, cross. */
    for (int i = 0; i < n; ++i) {
        const int p = (i + n - 1) % n;
        float den = 1.0f + nx[p] * nx[i] + ny[p] * ny[i];
        if (den < 0.25f) den = 0.25f;   /* a very sharp corner: not past the middle */
        ix[i] = x[i] + (nx[p] + nx[i]) * width / den;
        iy[i] = y[i] + (ny[p] + ny[i]) * width / den;
    }
    return width;
}
