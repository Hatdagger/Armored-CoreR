/* The fight HUD's colour and lock sight options (src/platform/sdl3/hud_look.c):
 * the standard look is untouched, the other colours are not green, not red
 * and bright enough to read, and a thicker sight never reaches outside the
 * sight's own outline. */
#include <math.h>
#include <stdio.h>

#include "../src/platform/sdl3/hud_look.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

/* Inside (or on) a convex outline, either way round. */
static int inside(const float *x, const float *y, int n, float px, float py) {
    int pos = 0, neg = 0;
    for (int i = 0; i < n; ++i) {
        const int j = (i + 1) % n;
        const float c = (x[j] - x[i]) * (py - y[i]) - (y[j] - y[i]) * (px - x[i]);
        if (c > 0.01f) ++pos;
        if (c < -0.01f) ++neg;
    }
    return !(pos && neg);
}

static float side_distance(const float *x, const float *y, int i, int n, float px, float py) {
    const int j = (i + 1) % n;
    const float dx = x[j] - x[i], dy = y[j] - y[i];
    return fabsf(dx * (py - y[i]) - dy * (px - x[i])) / sqrtf(dx * dx + dy * dy);
}

int main(void) {
    /* The HUD's greens, as battle_hud.c and main.c draw them. */
    static const int k_green[][3] = { { 58, 214, 58 }, { 64, 144, 56 }, { 48, 128, 40 }, { 42, 198, 42 },
                                      { 100, 255, 170 }, { 10, 80, 10 }, { 20, 120, 20 }, { 70, 150, 60 },
                                      { 60, 255, 40 }, { 90, 230, 90 } };
    const int greens = (int)(sizeof k_green / sizeof k_green[0]);
    uint8_t c[3];

    /* GREEN: every shade exactly as it was. */
    for (int i = 0; i < greens; ++i) {
        hud_look_tint_as(HUD_LOOK_GREEN, k_green[i][0], k_green[i][1], k_green[i][2], c);
        CHECK(c[0] == k_green[i][0] && c[1] == k_green[i][1] && c[2] == k_green[i][2]);
    }
    /* The other colours: no longer green-led (white: grey), never red-led
     * (red stays the lock / low AP / empty colour), and no darker than the
     * green they replace. */
    for (int col = 1; col < HUD_LOOK_COLORS; ++col)
        for (int i = 0; i < greens; ++i) {
            hud_look_tint_as(col, k_green[i][0], k_green[i][1], k_green[i][2], c);
            const int mx = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
            CHECK(mx >= k_green[i][1]);
            if (col == HUD_LOOK_WHITE) { CHECK(c[0] == c[1] && c[1] == c[2]); continue; }
            CHECK(c[2] > c[1] - 16);                        /* not green: blue as strong (cyan) or stronger */
            CHECK(c[2] > c[0] - 80);                        /* not red: pink keeps a lot of blue */
            if (col != HUD_LOOK_CYAN) CHECK(c[2] > c[1]);
        }
    /* The main text green in each colour is bright enough to read. */
    for (int col = 0; col < HUD_LOOK_COLORS; ++col) {
        hud_look_tint_as(col, 58, 214, 58, c);
        const float luma = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
        CHECK(luma >= 110.0f);
        CHECK(hud_look_color_name(col)[0]);
    }
    /* The set colour is the one used; a bad number is green. */
    hud_look_set_color(HUD_LOOK_CYAN);
    hud_look_tint(58, 214, 58, c);
    CHECK(c[0] == 58 && c[1] == 214 && c[2] == 214);
    hud_look_set_color(99);
    CHECK(hud_look_color() == HUD_LOOK_GREEN);
    hud_look_tint(58, 214, 58, c);
    CHECK(c[0] == 58 && c[1] == 214 && c[2] == 58);

    /* Sight widths: SMALL none; each step thicker, also in real pixels on
     * a 240-line screen (2 units a pixel) and a 1080-line one. */
    CHECK(hud_look_sight_width(HUD_LOOK_SIGHT_SMALL, 1.0f) == 0.0f);
    for (int k = 0; k < 3; ++k) {
        const float upp = k == 0 ? 2.0f : k == 1 ? 1.0f : 480.0f / 1080.0f;
        const float m = hud_look_sight_width(HUD_LOOK_SIGHT_MEDIUM, upp), l = hud_look_sight_width(HUD_LOOK_SIGHT_LARGE, upp);
        CHECK(m >= 2.0f && l >= 4.0f && l > m);
        CHECK(m / upp >= 1.999f && l / upp >= 3.999f);
    }

    /* The band: a sight like the game's (an octagon with cut corners), both
     * ways round. Every inner corner is inside the outline and exactly the
     * width from the two sides it sits between. */
    for (int rev = 0; rev < 2; ++rev) {
        const float sw = 90, sh = 60, cut = 14, ox = 320, oy = 200;
        const float o[8][2] = { { -sw + cut, sh }, { sw - cut, sh }, { sw, sh - cut }, { sw, -sh + cut },
                                { sw - cut, -sh }, { -sw + cut, -sh }, { -sw, -sh + cut }, { -sw, sh - cut } };
        float x[8], y[8], ix[8], iy[8];
        for (int i = 0; i < 8; ++i) { const int s = rev ? 7 - i : i; x[i] = ox + o[s][0]; y[i] = oy + o[s][1]; }
        for (int w = 2; w <= 8; w += 2) {
            const float used = hud_look_inset(x, y, 8, (float)w, ix, iy);
            CHECK(fabsf(used - (float)w) < 1e-4f);
            for (int i = 0; i < 8; ++i) {
                CHECK(inside(x, y, 8, ix[i], iy[i]));
                CHECK(fabsf(side_distance(x, y, i, 8, ix[i], iy[i]) - used) < 0.01f);
                CHECK(fabsf(side_distance(x, y, (i + 7) % 8, 8, ix[i], iy[i]) - used) < 0.01f);
                CHECK(inside(ix, iy, 8, ox, oy));
            }
        }
        /* The outer extent never grows: the inner box is strictly smaller. */
        float x0 = 1e9f, x1 = -1e9f;
        hud_look_inset(x, y, 8, 4, ix, iy);
        for (int i = 0; i < 8; ++i) { if (ix[i] < x0) x0 = ix[i]; if (ix[i] > x1) x1 = ix[i]; }
        CHECK(x0 >= ox - sw + 3.99f && x1 <= ox + sw - 3.99f);
        /* A tiny sight: the band is made thinner, still inside. */
        float tx[8], ty[8];
        for (int i = 0; i < 8; ++i) { tx[i] = ox + (x[i] - ox) * 0.05f; ty[i] = oy + (y[i] - oy) * 0.05f; }
        const float used = hud_look_inset(tx, ty, 8, 8, ix, iy);
        CHECK(used > 0.0f && used < 8.0f);
        for (int i = 0; i < 8; ++i) CHECK(inside(tx, ty, 8, ix[i], iy[i]));
    }
    /* No width, or no shape: the outline comes back as it is. */
    {
        const float x[4] = { 0, 10, 10, 0 }, y[4] = { 0, 0, 10, 10 };
        float ix[4], iy[4];
        CHECK(hud_look_inset(x, y, 4, 0, ix, iy) == 0.0f);
        CHECK(ix[2] == 10 && iy[2] == 10);
        const float fx[4] = { 5, 5, 5, 5 }, fy[4] = { 5, 5, 5, 5 };
        CHECK(hud_look_inset(fx, fy, 4, 2, ix, iy) == 0.0f);
    }

    if (g_fail) { printf("%d FAILED\n", g_fail); return 1; }
    printf("hud_look: ok\n");
    return 0;
}
