#include "ui_style.h"

#include <SDL3/SDL.h>

#include "../../render/acr_render.h"
#include "hangar_scene.h"

void ui_back(float hud_w) {
    acr_hud_rect(0, 0, hud_w, 480, 0x1e, 0x1f, 0x23, 255, 1);
    const uint8_t t0[4] = { 160, 175, 190, 36 }, t1[4] = { 40, 50, 60, 128 };
    hs_quad(0, 0, hud_w, 480, t0, t1);
}

void ui_header(float hud_w, const char *root, const char *page, const char *right) {
    const uint8_t bz0[4] = { 0x4a, 0x47, 0x44, 255 }, bz1[4] = { 0x2b, 0x2a, 0x29, 255 };
    hs_quad(0, 0, hud_w, 30, bz0, bz1);
    acr_hud_line(0, 30, hud_w, 30, 0x11, 0x11, 0x11, 255);
    acr_hud_line(0, 31, hud_w, 31, 0x11, 0x11, 0x11, 255);
    float x = 19;
    if (root && root[0]) {
        acr_hud_text_size(x, 9, root, 12, 0xf1, 0xe6, 0xc8, 255);
        x += (float)SDL_strlen(root) * 12 + 8;
    }
    if (page && page[0]) {
        if (root && root[0]) { acr_hud_text_size(x, 9, ">", 12, 0x8f, 0x8a, 0x80, 255); x += 20; }
        acr_hud_text_size(x, 9, page, 12, 0xd8, 0x32, 0x2a, 255);
    }
    if (right && right[0])
        acr_hud_text_size(hud_w - 19 - (float)SDL_strlen(right) * 7.5f, 11, right, 7.5f, 0xc9, 0xc2, 0xb2, 255);
}

void ui_footer(float hud_w, const char *hint, const char *message) {
    hs_quad(0, UI_BOTTOM, hud_w, 480 - UI_BOTTOM, (const uint8_t[4]){ 0x3b, 0x39, 0x36, 255 },
            (const uint8_t[4]){ 0x23, 0x22, 0x21, 255 });
    acr_hud_line(0, UI_BOTTOM, hud_w, UI_BOTTOM, 0x11, 0x11, 0x11, 255);
    acr_hud_line(0, UI_BOTTOM + 1, hud_w, UI_BOTTOM + 1, 0x11, 0x11, 0x11, 255);
    if (message && message[0])
        acr_hud_text_size(hud_w * 0.5f - (float)SDL_strlen(message) * 4, 446, message, 8, 0xff, 0xd2, 0x7a, 255);
    if (hint && hint[0])
        acr_hud_text_size(hud_w * 0.5f - (float)SDL_strlen(hint) * 3.5f, 462, hint, 7, 0xc9, 0xc2, 0xb2, 255);
}

void ui_panel(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 170, 185, 195, 40, 1);
    acr_hud_rect(x, y, w, h, 0x8d, 0x9a, 0xa3, 255, 0);
}

void ui_popup(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 0x16, 0x18, 0x1c, 240, 1);
    acr_hud_rect(x, y, w, h, 0x8d, 0x9a, 0xa3, 255, 0);
}

void ui_select(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 0xd8, 0x32, 0x2a, 110, 1);
    acr_hud_rect(x, y, w, h, 0xff, 0x5a, 0x4e, 255, 0);
}

/* ---- screen changes ---- */

#define FADE_MS 220      /* menus: from black */
#define HOLD_MS 700          /* the debrief card back to the hub, fully up */
#define SORTIE_BUFFER_MS 1000 /* the loading card into a fight stays up until the loading is done, then this
                              * long more (owner, 2026-11-30: "the actual time it takes plus another second";
                              * was a fixed 2 s, before that 4 s) */
#define SLOW_FRAME_MS 100    /* a frame this slow under the card was loading (models, textures, units) */
#define CARD_OUT_MS 300      /* the card fading off the screen */
#define HUB_OPEN_MS 1100   /* the hub's opening after a mission (owner, 2026-12-08) */
#define HOLD_FRAMES 8    /* and at least this many frames drawn under it: the
                          * first frames can be slow (models, textures), and
                          * the time alone could run out on them */

static uint64_t g_start_ms;
static int g_fight, g_on, g_frames;
static uint64_t g_hold_ms;        /* into a fight: the last load (from the card's start) + SORTIE_BUFFER_MS */
static uint64_t g_last_draw_ms;   /* the card's last frame, to see slow (loading) frames */
static float g_fill;              /* the bar, never going back when the hold grows */

void ui_transition_start(int to_fight, uint64_t now_ms) {
    g_start_ms = now_ms;
    g_fight = to_fight;   /* 0 a menu fade, 1 into a fight, 2 out of one (back to the hub) */
    g_on = 1;
    g_frames = 0;
    g_hold_ms = SORTIE_BUFFER_MS;
    g_last_draw_ms = now_ms;
    g_fill = 0;
}

void ui_transition_busy(uint64_t now_ms) {
    if (!g_on || g_fight != 1 || now_ms < g_start_ms) return;
    {   /* Testing aid: ACR_FAST_CARD=1, slow frames don't hold the card (software GL is always slow) */
        static int fast = -1;
        if (fast < 0) fast = SDL_getenv("ACR_FAST_CARD") != NULL;
        if (fast) return;
    }
    const uint64_t t = now_ms - g_start_ms;
    if (t > g_hold_ms) return;   /* already fading off: a late hitch doesn't bring the card back */
    if (t + SORTIE_BUFFER_MS > g_hold_ms) g_hold_ms = t + SORTIE_BUFFER_MS;
}

/* The bar's fill for time `x` (0..1): it stutters like a real load, in
 * bursts with stalls between, a different pattern each sortie (`seed`),
 * always full at the end. */
static float stutter_fill(float x, uint32_t seed) {
    enum { N = 6 };
    float at[N + 1], to[N + 1];
    uint32_t r = seed * 2654435761u + 1u;
    float ta = 0, fa = 0;
    for (int i = 0; i < N; ++i) {   /* random segment lengths and fill amounts */
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        at[i + 1] = 0.5f + (float)(r & 255) / 255.0f;
        to[i + 1] = 0.3f + (float)((r >> 8) & 255) / 255.0f;
        ta += at[i + 1]; fa += to[i + 1];
    }
    at[0] = to[0] = 0;
    for (int i = 1; i <= N; ++i) { at[i] = at[i - 1] + at[i] / ta; to[i] = to[i - 1] + to[i] / fa; }
    for (int i = 0; i < N; ++i) {
        if (x > at[i + 1] && i < N - 1) continue;
        const float u = (x - at[i]) / (at[i + 1] - at[i]);
        const float burst = u < 0.25f ? u / 0.25f : 1.0f;   /* jumps in the first quarter, then stalls */
        const float f = to[i] + (to[i + 1] - to[i]) * burst;
        return f > 1.0f ? 1.0f : f;
    }
    return 1.0f;
}

/* how long the card stays fully up: the sortie card into a fight, the debrief back */
static uint64_t card_hold(void) { return g_fight == 1 ? g_hold_ms : HOLD_MS; }

int ui_transition_holding(uint64_t now_ms) {
    return g_on && g_fight == 1 && (now_ms - g_start_ms < g_hold_ms || g_frames < HOLD_FRAMES);
}

int ui_transition_input_blocked(uint64_t now_ms) {
    if (!g_on || !g_fight) return 0;
    if (g_fight == 3) return now_ms - g_start_ms < HUB_OPEN_MS;
    return g_frames < HOLD_FRAMES || now_ms - g_start_ms < card_hold() + CARD_OUT_MS;
}

/* The hub's opening after a mission (owner, 2026-12-08: "completing a mission
 * should take the player back to the main hub menu ... there should be some hub
 * opening transition"). Made up, in the garage's CRT look: the monitor
 * powers on. A thin bright line grows out from the middle (0-250 ms), the
 * picture opens up and down from it (250-650), a RAVEN NET // HUB plate
 * holds in the middle while it opens, then the tint and scanlines fade off
 * (to 1,100). Drawn over the hub, which is already running underneath. */
static void hub_open_draw(float hud_w, uint64_t t) {
    if (t >= HUB_OPEN_MS) { g_on = 0; return; }
    const float cy = 240.0f;
    float open = t < 250 ? 0.0f : t < 650 ? (float)(t - 250) / 400.0f : 1.0f;
    open = open * open * (3.0f - 2.0f * open);              /* ease in and out */
    const float half = 240.0f * open;                       /* how far the picture reaches from the middle */
    if (half < 240.0f) {                                    /* the dark tube above and below */
        acr_hud_rect(0, 0, hud_w, cy - half, 0, 0, 0, 255, 1);
        acr_hud_rect(0, cy + half, hud_w, 480 - (cy + half), 0, 0, 0, 255, 1);
    }
    /* the line: grows from a dot to the full width, then rides the opening edges */
    const float lw = t < 250 ? hud_w * (float)t / 250.0f : hud_w;
    const uint8_t la = t < 650 ? 255 : t < 900 ? (uint8_t)(255 - 255 * (t - 650) / 250) : 0;
    if (la) {
        if (half < 1.0f) acr_hud_rect(hud_w * 0.5f - lw * 0.5f, cy - 1, lw, 3, 0xf1, 0xe6, 0xc8, la, 1);
        else {
            acr_hud_rect(0, cy - half - 1, hud_w, 2, 0xf1, 0xe6, 0xc8, la, 1);
            acr_hud_rect(0, cy + half - 1, hud_w, 2, 0xf1, 0xe6, 0xc8, la, 1);
        }
    }
    /* the picture's cold tint and scanlines while it warms up */
    const uint8_t ta = t < 650 ? 110 : (uint8_t)(110 - 110 * (t - 650) / (HUB_OPEN_MS - 650));
    if (ta && half >= 1.0f) {
        acr_hud_rect(0, cy - half, hud_w, half * 2, 0x10, 0x18, 0x20, ta, 1);
        for (float y = cy - half; y < cy + half; y += 4) acr_hud_rect(0, y, hud_w, 1, 0, 0, 0, (uint8_t)(ta / 2), 1);
    }
    /* the plate (240..900 ms) */
    if (t >= 240 && t < 900) {
        const uint8_t a = t < 340 ? (uint8_t)(255 * (t - 240) / 100) : t < 780 ? 255 : (uint8_t)(255 - 255 * (t - 780) / 120);
        const float cw = 220, ch = 34, cx = hud_w * 0.5f - cw * 0.5f, py = cy - ch * 0.5f;
        acr_hud_rect(cx, py, cw, ch, 0x16, 0x18, 0x1c, a, 1);
        acr_hud_rect(cx, py, cw, ch, 0x8d, 0x9a, 0xa3, a, 0);
        acr_hud_rect(cx, py, 4, ch, 0xd8, 0x32, 0x2a, a, 1);
        acr_hud_text_size(cx + 18, py + 11, "RAVEN NET // HUB", 12, 0xf1, 0xe6, 0xc8, a);
    }
}

void ui_transition_draw(float hud_w, uint64_t now_ms) {
    if (!g_on) return;
    uint64_t t = now_ms - g_start_ms;
    if (g_fight == 3) { hub_open_draw(hud_w, t); return; }
    if (!g_fight) {
        if (t >= FADE_MS) { g_on = 0; return; }
        acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, (uint8_t)(255 - 255 * t / FADE_MS), 1);
        return;
    }
    if (g_fight == 1) {   /* a slow frame under the card was loading: hold a second past it */
        if (now_ms - g_last_draw_ms > SLOW_FRAME_MS) ui_transition_busy(now_ms);
        g_last_draw_ms = now_ms;
    }
    const uint64_t hold = card_hold();
    if (g_frames < HOLD_FRAMES) {   /* still holding: the fade starts from the last held frame */
        ++g_frames;
        if (t > hold) { g_start_ms = now_ms - hold; t = hold; }
    }
    if (t >= hold + CARD_OUT_MS) { g_on = 0; return; }
    const uint8_t a = t <= hold ? 255 : (uint8_t)(255 - 255 * (t - hold) / CARD_OUT_MS);
    acr_hud_rect(0, 0, hud_w, 480, 0x14, 0x15, 0x18, a, 1);
    const uint8_t t0[4] = { 160, 175, 190, (uint8_t)(36 * a / 255) }, t1[4] = { 40, 50, 60, (uint8_t)(128 * a / 255) };
    hs_quad(0, 0, hud_w, 480, t0, t1);
    /* the card: RAVEN NET // SORTIE, a bar filling over the hold */
    const float cw = 300, ch = 74, cx = hud_w * 0.5f - cw * 0.5f, cy = 196;
    acr_hud_rect(cx, cy, cw, ch, 0x16, 0x18, 0x1c, a, 1);
    acr_hud_rect(cx, cy, cw, ch, 0x8d, 0x9a, 0xa3, a, 0);
    acr_hud_rect(cx, cy, 4, ch, 0xd8, 0x32, 0x2a, a, 1);
    const int back = g_fight == 2;
    acr_hud_text_size(cx + 18, cy + 12, back ? "RAVEN NET // DEBRIEF" : "RAVEN NET // SORTIE", 7.5f, 0xc9, 0xc2, 0xb2, a);
    static const char *const k_dots[] = { "PREPARING AC", "PREPARING AC.", "PREPARING AC..", "PREPARING AC..." };
    static const char *const k_back[] = { "RETURNING", "RETURNING.", "RETURNING..", "RETURNING..." };
    acr_hud_text_size(cx + 18, cy + 28, (back ? k_back : k_dots)[(t / 180) % 4], 12, 0xf1, 0xe6, 0xc8, a);
    float p = stutter_fill(t < hold ? (float)t / (float)hold : 1.0f, (uint32_t)g_start_ms);
    if (p < g_fill) p = g_fill;   /* the hold grew: the bar waits rather than going back */
    g_fill = p;
    acr_hud_rect(cx + 18, cy + 54, cw - 36, 6, 0x3b, 0x39, 0x36, a, 1);
    acr_hud_rect(cx + 18, cy + 54, (cw - 36) * p, 6, 0xd8, 0x32, 0x2a, a, 1);
}
