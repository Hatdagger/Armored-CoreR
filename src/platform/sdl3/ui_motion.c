/* Screen motion for the information screens: see ui_motion.h. */
#include "ui_motion.h"
#include "settings.h"
#include "../../render/acr_render.h"

#include <SDL3/SDL.h>

#define OFF_MS 1000000

int ui_motion_on(void) {
    static int no = -1;
    if (no < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); no = e && *e && *e != '0'; }
    return !no && g_settings.visuals;
}

int ui_motion_ms(ui_motion *m, int key) {
    const uint64_t now = SDL_GetTicks();
    /* away for a moment (another screen was up): the screen opens again */
    if (!m->set || m->key != key || now - m->last > 700) { m->set = 1; m->key = key; m->t0 = now; }
    m->last = now;
    if (!ui_motion_on()) return OFF_MS;
    const uint64_t d = now - m->t0;
    return d > OFF_MS ? OFF_MS : (int)d;
}

float ui_motion_ease(float f) {
    if (!ui_motion_on() || f >= 1.0f) return 1.0f;
    if (f <= 0.0f) return 0.0f;
    const float u = 1.0f - f;
    return 1.0f - u * u * u;
}

float ui_motion_row(int ms, int row) { return ui_motion_ease((float)(ms - 45 * row) / 260.0f); }

long ui_motion_count(long v, int ms, int delay, int dur) {
    if (dur <= 0) return v;
    return (long)((float)v * ui_motion_ease((float)(ms - delay) / (float)dur) + 0.5f);
}

int ui_motion_text(float x, float y, const char *s, float size, uint8_t r, uint8_t g, uint8_t b, int ms, int cps) {
    const int n = (int)SDL_strlen(s);
    if (ms < 0) return n;
    const int got = ms >= OFF_MS ? n : (int)((long)ms * cps / 1000);
    if (got >= n) { acr_hud_text_size(x, y, s, size, r, g, b, 255); return 0; }
    char buf[160];
    const int cap = (int)sizeof buf - 1;
    int k = 0;
    for (; k < got && k < cap; ++k) buf[k] = s[k];
    /* the two newest letters have not settled yet */
    static const char k_noise[] = "#%$&@0123456789XZKV";
    const unsigned seed = (unsigned)(ms / 40);
    for (int j = 0; j < 2 && k < n && k < cap; ++j, ++k)
        buf[k] = s[k] == ' ' ? ' ' : k_noise[(seed * 7u + (unsigned)k * 13u) % (sizeof k_noise - 1)];
    buf[k] = 0;
    acr_hud_text_size(x, y, buf, size, r, g, b, 255);
    acr_hud_rect(x + (float)k * size + 1, y, size * 0.6f, size, r, g, b, 200, 1);
    return n - got;
}

void ui_motion_sweep(float x, float y, float w, float h, int ms) {
    if (ms < 0 || ms >= 320) return;
    const float f = (float)ms / 320.0f, ly = y + h * f;
    const uint8_t a = (uint8_t)(170.0f * (1.0f - f));
    acr_hud_rect(x, ly, w, 2, 0xff, 0xec, 0xc8, a, 1);
    acr_hud_rect(x, ly - 10 > y ? ly - 10 : y, w, ly - 10 > y ? 10 : ly - y, 0xff, 0xec, 0xc8, (uint8_t)(a / 8), 1);
}

void ui_motion_scan(float x, float y, float w, float h, int ms, int dur) {
    if (ms < 0 || ms >= dur + 400) return;
    const float f = ms >= dur ? 1.0f : (float)ms / (float)dur, sy = y + h * f;
    if (f < 1.0f) {
        acr_hud_rect(x, sy, w, y + h - sy, 8, 12, 12, 235, 1);          /* not received yet */
        acr_hud_rect(x, sy - 1, w, 2, 0xc8, 0xff, 0xd0, 220, 1);         /* the scan line */
        for (float ty = sy + 6; ty < y + h; ty += 6)                     /* the raster waiting below it */
            acr_hud_rect(x + 2, ty, w - 4, 1, 0x2f, 0x6b, 0x54, 90, 1);
    }
    /* corner marks, fading once the picture is whole */
    const uint8_t a = (uint8_t)(ms >= dur ? 220 * (dur + 400 - ms) / 400 : 220);
    const float c = 8;
    for (int k = 0; k < 4; ++k) {
        const float px = k & 1 ? x + w : x, py = k & 2 ? y + h : y, dx = k & 1 ? -c : c, dy = k & 2 ? -c : c;
        acr_hud_line(px, py, px + dx, py, 0x8f, 0xff, 0xa8, a);
        acr_hud_line(px, py, px, py + dy, 0x8f, 0xff, 0xa8, a);
    }
}

void ui_motion_signal(float x, float y, uint64_t now_ms, uint8_t r, uint8_t g, uint8_t b) {
    const float t = (float)(now_ms % 100000u) / 1000.0f;
    for (int i = 0; i < 4; ++i) {
        const float lvl = 0.55f + 0.45f * SDL_sinf(t * (5.0f + 1.7f * (float)i) + (float)i * 1.3f);
        const float full = 3.0f + 2.3f * (float)i, hgt = 2.0f + (full - 2.0f) * lvl;
        acr_hud_rect(x + 4.0f * (float)i, y + 10 - full, 3, full, r, g, b, 60, 1);
        acr_hud_rect(x + 4.0f * (float)i, y + 10 - hgt, 3, hgt, r, g, b, 255, 1);
    }
}

void ui_motion_corners(float x, float y, float w, float h, uint64_t now_ms, uint8_t r, uint8_t g, uint8_t b) {
    const float t = (float)(now_ms % 100000u) / 1000.0f, c = 9;
    const uint8_t a = (uint8_t)(150 + 90 * SDL_sinf(t * 2.4f));
    for (int k = 0; k < 4; ++k) {
        const float px = k & 1 ? x + w : x, py = k & 2 ? y + h : y, dx = k & 1 ? -c : c, dy = k & 2 ? -c : c;
        acr_hud_line(px, py, px + dx, py, r, g, b, a);
        acr_hud_line(px, py, px, py + dy, r, g, b, a);
    }
}
