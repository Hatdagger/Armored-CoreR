/* A mission file's squad intro: cameras and overlay (mission_intro.h). */
#include "mission_intro.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../../gen1/acr_gen1_match.h"
#include "../../render/acr_render.h"
#include "fight_intro.h"

static float lerp(float a, float b, float k) { return a + (b - a) * k; }

void mission_intro_camera(const mission_intro_scene *s, float t, float eye[3], float look[3]) {
    const float fx = sinf(s->yaw), fz = cosf(s->yaw);   /* the squad's forward */
    const float rx = fz, rz = -fx;                      /* ... and its right */
    float c[3] = { 0, 0, 0 };
    const int n = s->squad > 0 ? s->squad : 1;
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < 3; ++j) c[j] += s->ac[k][j] / (float)n;
    if (t < MISSION_INTRO_ARRIVE_MS) {
        /* Ahead of the formation and off to its right, keeping pace, swinging
         * slowly from the side round toward the front. The squad comes in
         * line abreast (about 5,000 across on map 15), so the camera sits
         * well off to one flank: the line runs away from it in depth, the
         * nearest AC big, the far one still in the picture. */
        const float k = fight_intro_ease(t / MISSION_INTRO_ARRIVE_MS);
        const float ahead = lerp(900.0f, 1700.0f, k), side = lerp(4000.0f, 3400.0f, k);
        eye[0] = c[0] + fx * ahead + rx * side;
        eye[1] = c[1] + lerp(420.0f, 240.0f, k);
        eye[2] = c[2] + fz * ahead + rz * side;
        look[0] = c[0] - rx * 600.0f; look[1] = c[1] + 150.0f; look[2] = c[2] - rz * 600.0f;
    } else if (t < MISSION_INTRO_DROP_MS) {
        /* Low, ahead of their stopping place and off to the right flank (the
         * side away from map 15's tank): they come in at the camera and
         * brake, the line seen slantwise so all of it fits. */
        const float k = (t - MISSION_INTRO_ARRIVE_MS) / (MISSION_INTRO_DROP_MS - MISSION_INTRO_ARRIVE_MS);
        const float ahead = 2600.0f + 200.0f * k, side = 1800.0f;
        eye[0] = s->stop[0] + fx * ahead + rx * side;
        eye[1] = s->stop[1] + 140.0f;
        eye[2] = s->stop[2] + fz * ahead + rz * side;
        look[0] = s->stop[0] + rx * 700.0f; look[1] = s->stop[1] + 210.0f; look[2] = s->stop[2] + rz * 700.0f;
    } else {
        /* The player's drop: low in front of the landing spot, looking up at
         * the AC coming down and following it to the ground. */
        const float ox = sinf(s->own_yaw), oz = cosf(s->own_yaw);
        const float k = fight_intro_ease((t - MISSION_INTRO_DROP_MS) / ((float)MISSION_INTRO_MS - MISSION_INTRO_DROP_MS));
        const float ahead = lerp(1300.0f, 1000.0f, k), side = 450.0f;
        eye[0] = s->own_ground[0] + ox * ahead + oz * side;
        eye[1] = s->own_ground[1] + 110.0f;
        eye[2] = s->own_ground[2] + oz * ahead - ox * side;
        look[0] = s->own[0]; look[1] = s->own[1] + 170.0f; look[2] = s->own[2];
    }
}

static float fit(const char *t, float size, float room) {
    const float w = size * (float)strlen(t);
    if (w > room && w > 0.0f) size = floorf(size * room / w);
    return size < 12.0f ? 12.0f : size;
}

static void text_l(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    size = floorf(size); x = floorf(x); y = floorf(y);
    acr_hud_text_size(x + 2.0f, y + 2.0f, t, size, 0, 0, 0, (uint8_t)(a * 3 / 4));
    acr_hud_text_size(x, y, t, size, r, g, b, a);
}

static float window_alpha(float t, float a, float b, float in, float out) {
    if (t < a || t > b) return 0.0f;
    float k = 1.0f;
    if (t < a + in) k = (t - a) / in;
    if (t > b - out) { const float o = (b - t) / out; if (o < k) k = o; }
    return k;
}

void mission_intro_draw(float hud_w, float t, const char *mission, const char *const names[3], int squad) {
    const float total = (float)MISSION_INTRO_MS;
    {   /* bars top and bottom, sliding away over the last second */
        const float k = t > total - 1000.0f ? (total - t) / 1000.0f : 1.0f;
        const float bh = 34.0f * (k < 0 ? 0 : k);
        if (bh > 0.5f) {
            acr_hud_rect(0, 0, hud_w, bh, 0, 0, 0, 255, 1);
            acr_hud_rect(0, 480.0f - bh, hud_w, bh, 0, 0, 0, 255, 1);
        }
    }
    /* The mission's name, low on the screen, over the first shot. */
    float al = window_alpha(t, 500.0f, MISSION_INTRO_ARRIVE_MS - 100.0f, 400.0f, 400.0f);
    if (al > 0.0f && mission && mission[0]) {
        const uint8_t A = (uint8_t)(al * 255.0f);
        const float x = hud_w * 0.06f, room = hud_w * 0.88f;
        text_l(x, 380.0f, "MISSION", 14.0f, 230, 150, 40, A);
        text_l(x, 400.0f, mission, fit(mission, 24.0f, room), 240, 236, 220, A);
    }
    /* The squad's names on a plate while they come in. */
    al = window_alpha(t, MISSION_INTRO_ARRIVE_MS + 300.0f, MISSION_INTRO_DROP_MS - 100.0f, 350.0f, 300.0f);
    if (al > 0.0f && squad > 0) {
        const uint8_t A = (uint8_t)(al * 255.0f);
        const float x = hud_w * 0.06f, w = hud_w * 0.88f, h = 34.0f + 26.0f * (float)squad, y = 444.0f - h;
        acr_hud_rect(x, y, w, h, 0, 0, 0, (uint8_t)(al * 150.0f), 1);
        acr_hud_rect(x, y, 8, h, 230, 150, 40, A, 1);
        text_l(x + 22.0f, y + 8.0f, "ENEMY SQUAD", 14.0f, 230, 150, 40, A);
        for (int k = 0; k < squad && k < 3; ++k)
            if (names[k] && names[k][0])
                text_l(x + 22.0f, y + 30.0f + 26.0f * (float)k, names[k], fit(names[k], 18.0f, w - 36.0f), 240, 236, 220, A);
    }
    if (t >= (float)ACR_GEN1_INTRO_SKIP_MS && t < total - 1000.0f) {
        const char *s = "A: SKIP";
        text_l(hud_w - 14.0f - 12.0f * (float)strlen(s), 11.0f, s, 12.0f, 200, 196, 180, 220);
    }
}
