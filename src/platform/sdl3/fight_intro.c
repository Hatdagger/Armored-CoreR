/* The pre-fight intro's cameras and overlay (fight_intro.h). */
#include "fight_intro.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../../gen1/acr_gen1_match.h"
#include "../../render/acr_render.h"
#include "hud_look.h"

float fight_intro_ease(float k) {
    if (k <= 0.0f) return 0.0f;
    if (k >= 1.0f) return 1.0f;
    return k * k * (3.0f - 2.0f * k);
}

static float lerp(float a, float b, float k) { return a + (b - a) * k; }

/* A point `dist` out from p at `ang` radians round from the facing `yaw`, `up` high. */
static void around(const float p[3], float yaw, float ang, float dist, float up, float out[3]) {
    out[0] = p[0] + sinf(yaw + ang) * dist;
    out[1] = p[1] + up;
    out[2] = p[2] + cosf(yaw + ang) * dist;
}

/* The fly-over: a slow glide along the ground between the two ACs, off to
 * one side and above them, from the own AC's end toward the other's,
 * looking at the AC across the field. It stays over
 * the ground the two starts span, inside the arena (a high orbit left
 * through the cliffs and roofs of walled stages). */
static void fly(const fight_intro_scene *s, float k, float eye[3], float look[3]) {
    float dx = s->foe[0] - s->own[0], dz = s->foe[2] - s->own[2];
    const float apart = sqrtf(dx * dx + dz * dz);
    if (apart > 1.0f) { dx /= apart; dz /= apart; } else { dx = 0; dz = 1; }
    float off = apart * 0.22f;
    if (off < 500.0f) off = 500.0f;
    if (off > 1400.0f) off = 1400.0f;
    off *= (s->fly_r > 0.0f ? s->fly_r : 1.0f) * (s->fly_side < 0 ? -1.0f : 1.0f);
    /* On a big field the glide ends a set way short of the AC across it, so
     * that AC is big enough to see (Ocean Platform: 19000 apart). */
    float span = apart * 0.47f, end = apart - (apart * 0.45f < 2400.0f ? apart * 0.45f : 2400.0f);
    if (span > 3000.0f) span = 3000.0f;
    const float along = lerp(end - span, end, k), ahead = apart * lerp(0.85f, 1.0f, k);
    eye[0] = s->own[0] + dx * along + dz * off;
    eye[1] = lerp(s->own[1], s->foe[1], 0.3f) + lerp(560.0f, 360.0f, k) * (s->fly_h > 0.0f ? s->fly_h : 1.0f);
    eye[2] = s->own[2] + dz * along - dx * off;
    look[0] = s->own[0] + dx * ahead;
    look[1] = s->foe[1] + 130.0f;   /* on the AC across the field (a point on the ground between could sit under a deck) */
    look[2] = s->own[2] + dz * ahead;
    /* aim a little above it, so the AC sits a little low in the picture, below the match card */
    const float hx = look[0] - eye[0], hz = look[2] - eye[2];
    look[1] += 0.06f * sqrtf(hx * hx + hz * hz);
}

void fight_intro_camera(const fight_intro_scene *s, float t, float eye[3], float look[3], float follow[3]) {
    const float mid[3] = { (s->own[0] + s->foe[0]) * 0.5f, (s->own[1] + s->foe[1]) * 0.5f, (s->own[2] + s->foe[2]) * 0.5f };
    if (t < FIGHT_INTRO_SHOT_FOE) {
        /* The glide over the field (fly). */
        fly(s, t / FIGHT_INTRO_SHOT_FOE, eye, look);
        for (int c = 0; c < 3; ++c) follow[c] = look[c];   /* a wall in the way: closer along the sight line */
        return;
    }
    if (t < FIGHT_INTRO_SHOT_WIDE) {
        /* A close-up: low in front of the AC, looking up at its chest, the
         * eye drifting a little round it and rising. */
        const int own = t >= FIGHT_INTRO_SHOT_OWN;   /* the opponent first, then the own AC */
        const float k = own ? (t - FIGHT_INTRO_SHOT_OWN) / (FIGHT_INTRO_SHOT_WIDE - FIGHT_INTRO_SHOT_OWN)
                            : (t - FIGHT_INTRO_SHOT_FOE) / (FIGHT_INTRO_SHOT_OWN - FIGHT_INTRO_SHOT_FOE);
        const float *p = own ? (s->own_r > 0.0f ? s->own_team : s->own) : s->foe;
        const float yaw = own ? s->own_yaw : s->foe_yaw, side = own ? -1.0f : 1.0f;
        const float r = own ? s->own_r : s->foe_r;   /* a team: back and up far enough for the whole group */
        around(p, yaw, side * lerp(0.55f, 0.25f, k) * (r > 0.0f ? 0.6f : 1.0f), lerp(560.0f, 480.0f, k) + r * 1.5f,
               lerp(40.0f, 100.0f, k) + r * 0.35f, eye);
        look[0] = p[0]; look[1] = p[1] + lerp(125.0f, 145.0f, k); look[2] = p[2];
        follow[0] = p[0]; follow[1] = p[1] + 150.0f; follow[2] = p[2];
        return;
    }
    /* Wide from high behind the own AC, looking past it at the other,
     * sinking toward where the fight camera sits (325 back, 227 up). */
    float k = (t - FIGHT_INTRO_SHOT_WIDE) / ((float)ACR_GEN1_INTRO_MS - FIGHT_INTRO_SHOT_WIDE);
    if (k > 1.0f) k = 1.0f;
    const float e = fight_intro_ease(k) * 0.6f;
    around(s->own, s->own_yaw, 3.14159265f + s->wide_ang * (1.0f - e), lerp(1100.0f, 325.0f, e),
           lerp(760.0f * (s->wide_h > 0.0f ? s->wide_h : 1.0f), 227.0f, e), eye);
    /* looking past the own AC toward the other (a little way, so the own AC stays in the picture) */
    float tx = mid[0] - s->own[0], tz = mid[2] - s->own[2];
    const float tl = sqrtf(tx * tx + tz * tz), reach = tl < 900.0f ? tl : 900.0f;
    if (tl > 1.0f) { tx *= reach / tl; tz *= reach / tl; }
    look[0] = lerp(s->own[0] + tx, s->own[0] + sinf(s->own_yaw) * 82.0f, e);
    look[1] = lerp(s->own[1] + 60.0f, s->own[1] + 186.0f, e);
    look[2] = lerp(s->own[2] + tz, s->own[2] + cosf(s->own_yaw) * 82.0f, e);
    follow[0] = s->own[0]; follow[1] = s->own[1] + 186.0f; follow[2] = s->own[2];
}

void fight_intro_blend(const float centre[3], const float from_eye[3], const float from_look[3], const float to_eye[3],
                       const float to_look[3], float k, float eye[3], float look[3]) {
    const float e = fight_intro_ease(k);
    const float fx = from_eye[0] - centre[0], fz = from_eye[2] - centre[2], tx = to_eye[0] - centre[0], tz = to_eye[2] - centre[2];
    const float fr = sqrtf(fx * fx + fz * fz), tr = sqrtf(tx * tx + tz * tz);
    const float fa = atan2f(fx, fz), ta = atan2f(tx, tz);
    float d = ta - fa;
    while (d > 3.14159265f) d -= 6.2831853f;
    while (d < -3.14159265f) d += 6.2831853f;
    const float ang = fa + d * e, r = lerp(fr, tr, e);
    eye[0] = centre[0] + sinf(ang) * r;
    eye[1] = lerp(from_eye[1], to_eye[1], e);
    eye[2] = centre[2] + cosf(ang) * r;
    for (int c = 0; c < 3; ++c) look[c] = lerp(from_look[c], to_look[c], e);
}

/* ---- the overlay ---- */

/* Text `size` units a letter, shrunk to fit `room` across. */
static float fit(const char *t, float size, float room) {
    const float n = (float)strlen(t);
    if (n > 0 && n * size > room) size = room / n;
    return size < 8.0f ? 8.0f : size;
}

/* (whole HUD units: a glyph between two texels picks up its neighbour's edge) */
static void text_c(float cx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size = floorf(size);
    const float w = size * (float)strlen(t);
    cx = floorf(cx - w * 0.5f) + w * 0.5f;
    y = floorf(y);
    acr_hud_text_size(cx - w * 0.5f + 2.0f, y + 2.0f, t, size, 0, 0, 0, (uint8_t)(a * 3 / 4));   /* shadow */
    acr_hud_text_size(cx - w * 0.5f, y, t, size, r, g, b, a);
}

static void text_l(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size = floorf(size); x = floorf(x); y = floorf(y);
    acr_hud_text_size(x + 2.0f, y + 2.0f, t, size, 0, 0, 0, (uint8_t)(a * 3 / 4));
    acr_hud_text_size(x, y, t, size, r, g, b, a);
}

/* 0..1: in over `in` ms from `a`, out over `out` ms before `b`. */
static float window_alpha(float t, float a, float b, float in, float out) {
    if (t < a || t > b) return 0.0f;
    float k = 1.0f;
    if (t < a + in) k = (t - a) / in;
    if (t > b - out) { const float o = (b - t) / out; if (o < k) k = o; }
    return k;
}

static void plate(float hud_w, float t, float a, float b, const char *ac, const char *pilot, int foe, int team) {
    const float al = window_alpha(t, a, b, 350.0f, 300.0f);
    if (al <= 0.0f) return;
    /* A band low on the screen: a colour tab (the HUD's colour for your
     * side, amber for the other), the AC's name big, the pilot under it. */
    const float y = 372.0f, h = 70.0f, x = hud_w * 0.06f, w = hud_w * 0.88f;
    float in = (t - a) / 350.0f;
    if (in > 1.0f) in = 1.0f;
    const float slide = (1.0f - fight_intro_ease(in)) * 40.0f;   /* slides in from the left */
    uint8_t tab[3] = { 230, 150, 40 };
    if (!foe) hud_look_tint(70, 200, 90, tab);
    const uint8_t A = (uint8_t)(al * 255.0f);
    acr_hud_rect(x - slide, y, w, h, 0, 0, 0, (uint8_t)(al * 150.0f), 1);
    acr_hud_rect(x - slide, y, 8, h, tab[0], tab[1], tab[2], A, 1);
    acr_hud_rect(x - slide, y + h - 2, w, 2, tab[0], tab[1], tab[2], A, 1);
    const float room = w - 36.0f;
    const char *big = ac && ac[0] ? ac : pilot && pilot[0] ? pilot : (foe ? "OPPONENT" : "YOU");
    const char *small = ac && ac[0] && pilot && pilot[0] ? pilot : "";
    text_l(x - slide + 22.0f, y + 12.0f, big, fit(big, 24.0f, room), 240, 236, 220, A);
    if (small[0]) {
        char line[96];
        if (team) SDL_strlcpy(line, small, sizeof line);   /* the team's pilots */
        else SDL_snprintf(line, sizeof line, "PILOT  %s", small);
        text_l(x - slide + 22.0f, y + 44.0f, line, fit(line, 14.0f, room), 200, 196, 180, A);
    }
}

void fight_intro_draw(float hud_w, float t, const fight_intro_card *c) {
    const float total = (float)ACR_GEN1_INTRO_MS;
    /* Bars top and bottom (the shot is a picture, not the fight yet); they
     * slide away over the last second. */
    {
        const float k = t > total - 1000.0f ? (total - t) / 1000.0f : 1.0f;
        const float bh = 34.0f * (k < 0 ? 0 : k);
        if (bh > 0.5f) {
            acr_hud_rect(0, 0, hud_w, bh, 0, 0, 0, 255, 1);
            acr_hud_rect(0, 480.0f - bh, hud_w, bh, 0, 0, 0, 255, 1);
        }
    }
    /* The match card over the fly-over, in the upper part of the picture so
     * the AC the glide looks at (mid-screen, a little low) stays in view. */
    const float ca = window_alpha(t, 1200.0f, FIGHT_INTRO_SHOT_FOE - 150.0f, 450.0f, 450.0f);
    if (ca > 0.0f) {
        const uint8_t A = (uint8_t)(ca * 255.0f);
        const float cx = hud_w * 0.5f, room = hud_w - 40.0f;
        const float w = room < 520.0f ? room : 520.0f;
        acr_hud_rect(cx - w * 0.5f, 50.0f, w, 170.0f, 0, 0, 0, (uint8_t)(ca * 140.0f), 1);
        acr_hud_rect(cx - w * 0.5f, 50.0f, w, 2.0f, 230, 150, 40, A, 1);
        acr_hud_rect(cx - w * 0.5f, 218.0f, w, 2.0f, 230, 150, 40, A, 1);
        const char *mode = c->mode && c->mode[0] ? c->mode : "MATCH";
        text_c(cx, 64.0f, mode, fit(mode, 20.0f, w - 20.0f), 230, 150, 40, A);
        const char *l = c->ac[0] && c->ac[0][0] ? c->ac[0] : c->pilot[0] && c->pilot[0][0] ? c->pilot[0] : "YOU";
        const char *r = c->ac[1] && c->ac[1][0] ? c->ac[1] : c->pilot[1] && c->pilot[1][0] ? c->pilot[1] : "OPPONENT";
        /* the two names on their own lines, VS between: long names still fit a narrow view */
        if (c->card_line && c->card_line[0]) text_c(cx, 132.0f, c->card_line, fit(c->card_line, 24.0f, w - 20.0f), 240, 236, 220, A);
        else {
            text_c(cx, 100.0f, l, fit(l, 24.0f, w - 20.0f), 240, 236, 220, A);
            text_c(cx, 132.0f, "VS", 20.0f, 230, 150, 40, A);
            text_c(cx, 160.0f, r, fit(r, 24.0f, w - 20.0f), 240, 236, 220, A);
        }
        if (c->stage && c->stage[0]) {
            char line[64];
            SDL_snprintf(line, sizeof line, "STAGE  %s", c->stage);
            text_c(cx, 194.0f, line, fit(line, 14.0f, w - 20.0f), 200, 196, 180, A);
        }
    }
    plate(hud_w, t, FIGHT_INTRO_SHOT_FOE, FIGHT_INTRO_SHOT_OWN, c->ac[1], c->pilot[1], 1, c->teams);
    plate(hud_w, t, FIGHT_INTRO_SHOT_OWN, FIGHT_INTRO_SHOT_WIDE, c->ac[0], c->pilot[0], 0, c->teams);
    /* The skip line, in the top bar. */
    if (t >= (float)ACR_GEN1_INTRO_SKIP_MS && t < total - 1000.0f) {
        const char *s = c->online ? "A: SKIP (EITHER PLAYER)" : "A: SKIP";
        const float size = 12.0f;
        text_l(hud_w - 14.0f - size * (float)strlen(s), 11.0f, s, size, 200, 196, 180, 220);
    }
}
