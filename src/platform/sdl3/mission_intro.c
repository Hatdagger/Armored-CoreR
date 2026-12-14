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
    const float fx = sinf(s->yaw), fz = cosf(s->yaw);   /* the run's forward */
    const float rx = fz, rz = -fx;                      /* ... and its right */
    float c[3] = { 0, 0, 0 };
    const int n = s->squad > 0 ? s->squad : 1;
    for (int k = 0; k < n; ++k)
        for (int j = 0; j < 3; ++j) c[j] += s->ac[k][j] / (float)n;
    if (t < MISSION_INTRO_PASS_MS) {
        /* Ahead of the formation and off to its right, keeping pace, swinging
         * slowly from the side round toward the front. The squad comes in
         * line abreast (about 5,000 across on map 15), so the camera sits
         * well off to one flank: the line runs away from it in depth. */
        const float k = fight_intro_ease(t / MISSION_INTRO_PASS_MS);
        const float ahead = lerp(900.0f, 1700.0f, k), side = lerp(4000.0f, 3400.0f, k);
        eye[0] = c[0] + fx * ahead + rx * side;
        eye[1] = c[1] + lerp(420.0f, 240.0f, k);
        eye[2] = c[2] + fz * ahead + rz * side;
        look[0] = c[0] - rx * 600.0f; look[1] = c[1] + 150.0f; look[2] = c[2] - rz * 600.0f;
    } else if (t < MISSION_INTRO_DROP_MS) {
        /* Planted low beside their path, past the right flank, a little
         * short of where they pass (they reach it about 4 s in): they boost at it and by, the camera
         * turning to follow them. */
        eye[0] = s->stop[0] - fx * 800.0f + rx * 4300.0f;
        eye[1] = s->stop[1] + 150.0f;
        eye[2] = s->stop[2] - fz * 800.0f + rz * 4300.0f;
        look[0] = c[0]; look[1] = c[1] + 200.0f; look[2] = c[2];
    } else if (t < MISSION_INTRO_WATCH_MS) {
        /* The player's drop: low in front of the landing spot, looking up at
         * the AC coming down and following it to the ground. */
        const float ox = sinf(s->own_yaw), oz = cosf(s->own_yaw);
        const float k = fight_intro_ease((t - MISSION_INTRO_DROP_MS) / (MISSION_INTRO_WATCH_MS - MISSION_INTRO_DROP_MS));
        const float ahead = lerp(1300.0f, 1000.0f, k), side = 450.0f;
        eye[0] = s->own_ground[0] + ox * ahead + oz * side;
        eye[1] = s->own_ground[1] + 110.0f;
        eye[2] = s->own_ground[2] + oz * ahead - ox * side;
        look[0] = s->own[0]; look[1] = s->own[1] + 170.0f; look[2] = s->own[2];
    } else {
        /* Over the player's shoulder toward the squad closing in from far
         * out, creeping in; then straight into the fight camera (no swing). */
        float tx = c[0] - s->own[0], tz = c[2] - s->own[2];
        const float d = sqrtf(tx * tx + tz * tz);
        if (d > 1.0f) { tx /= d; tz /= d; } else { tx = sinf(s->own_yaw); tz = cosf(s->own_yaw); }
        const float k = fight_intro_ease((t - MISSION_INTRO_WATCH_MS) / ((float)MISSION_INTRO_MS - MISSION_INTRO_WATCH_MS));
        const float back = lerp(1100.0f, 850.0f, k);
        eye[0] = s->own[0] - tx * back + tz * 260.0f;
        eye[1] = s->own[1] + 420.0f;
        eye[2] = s->own[2] - tz * back - tx * 260.0f;
        const float reach = d < 3500.0f ? d : 3500.0f;   /* look out toward them, the player in the picture */
        look[0] = s->own[0] + tx * reach; look[1] = s->own[1] + 260.0f; look[2] = s->own[2] + tz * reach;
        const float h0 = (float)MISSION_INTRO_MS - MISSION_INTRO_HAND_MS;
        if (t > h0) {
            const float e = fight_intro_ease((t - h0) / MISSION_INTRO_HAND_MS);
            for (int j = 0; j < 3; ++j) {
                eye[j] = lerp(eye[j], s->fight_eye[j], e);
                look[j] = lerp(look[j], s->fight_look[j], e);
            }
        }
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
    if (t < MISSION_INTRO_BLACK_MS + 400.0f) {   /* the opening: black, then fading in on the run */
        const float k = t < MISSION_INTRO_BLACK_MS ? 1.0f : 1.0f - (t - MISSION_INTRO_BLACK_MS) / 400.0f;
        acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, (uint8_t)(255.0f * k), 1);
    }
    {   /* bars top and bottom, sliding away over the last second */
        const float k = t > total - 1000.0f ? (total - t) / 1000.0f : 1.0f;
        const float bh = 34.0f * (k < 0 ? 0 : k);
        if (bh > 0.5f) {
            acr_hud_rect(0, 0, hud_w, bh, 0, 0, 0, 255, 1);
            acr_hud_rect(0, 480.0f - bh, hud_w, bh, 0, 0, 0, 255, 1);
        }
    }
    /* The mission's name, low on the screen, over the first shot. */
    float al = window_alpha(t, 700.0f, MISSION_INTRO_PASS_MS - 100.0f, 400.0f, 400.0f);
    if (al > 0.0f && mission && mission[0]) {
        const uint8_t A = (uint8_t)(al * 255.0f);
        const float x = hud_w * 0.06f, room = hud_w * 0.88f;
        text_l(x, 380.0f, "MISSION", 14.0f, 230, 150, 40, A);
        text_l(x, 400.0f, mission, fit(mission, 24.0f, room), 240, 236, 220, A);
    }
    /* The squad's names on a plate while they come in. */
    al = window_alpha(t, MISSION_INTRO_PASS_MS + 300.0f, MISSION_INTRO_DROP_MS - 100.0f, 350.0f, 300.0f);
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

/* ---- The battle intro (`intro = "battle"`, mission_intro.h) ---- */

void battle_intro_camera(const battle_intro_scene *s, float t, float eye[3], float look[3]) {
    float fx = s->foe[0] - s->own_side[0], fz = s->foe[2] - s->own_side[2];
    float gap = sqrtf(fx * fx + fz * fz);
    if (gap > 1.0f) { fx /= gap; fz /= gap; } else { fx = sinf(s->own_yaw); fz = cosf(s->own_yaw); gap = 8000.0f; }
    const float rx = fz, rz = -fx;                     /* the right of the way from your side to theirs */
    float mid[3];
    for (int j = 0; j < 3; ++j) mid[j] = (s->foe[j] + s->own_side[j]) * 0.5f;
    if (t < BATTLE_INTRO_HIGH_MS) {
        /* Up off to the side of the gap between the forces, sliding along it
         * from your side toward theirs: both lines in the picture (close
         * enough that a mission's haze doesn't hide them). */
        const float k = fight_intro_ease(t / BATTLE_INTRO_HIGH_MS);
        float side = gap * 0.45f;
        if (side < 4000.0f) side = 4000.0f;
        if (side > 6500.0f) side = 6500.0f;
        const float along = lerp(-0.4f, 0.1f, k) * gap;
        eye[0] = mid[0] + rx * side * lerp(1.0f, 0.8f, k) + fx * along;
        eye[1] = mid[1] + lerp(1900.0f, 1300.0f, k);
        eye[2] = mid[2] + rz * side * lerp(1.0f, 0.8f, k) + fz * along;
        const float la = lerp(-0.15f, 0.2f, k) * gap;
        look[0] = mid[0] + fx * la; look[1] = mid[1] + 300.0f; look[2] = mid[2] + fz * la;
    } else if (t < BATTLE_INTRO_FOE_MS) {
        /* Low on the sand in front of the enemy force, a little off its middle,
         * as it comes on toward the camera. */
        const float k = fight_intro_ease((t - BATTLE_INTRO_HIGH_MS) / (BATTLE_INTRO_FOE_MS - BATTLE_INTRO_HIGH_MS));
        const float back = lerp(2900.0f, 2300.0f, k), off = lerp(1200.0f, 800.0f, k);
        /* (planted by where they started, looking at where they are now: a
         * camera that moved with them got overrun and pulled into the sand) */
        eye[0] = s->foe[0] - fx * back - rx * off;
        eye[1] = s->foe[1] + 450.0f;
        eye[2] = s->foe[2] - fz * back - rz * off;
        look[0] = s->foe_now[0]; look[1] = s->foe_now[1] + 150.0f; look[2] = s->foe_now[2];   /* them high enough to clear the plate */
    } else if (t < BATTLE_INTRO_OWN_MS) {
        /* Behind your side's line, looking past it at the enemy. */
        const float k = fight_intro_ease((t - BATTLE_INTRO_FOE_MS) / (BATTLE_INTRO_OWN_MS - BATTLE_INTRO_FOE_MS));
        const float back = lerp(3400.0f, 2800.0f, k);
        eye[0] = s->own_now[0] - fx * back + rx * 1200.0f;
        eye[1] = s->own_now[1] + lerp(750.0f, 600.0f, k);
        eye[2] = s->own_now[2] - fz * back + rz * 1200.0f;
        look[0] = s->own_now[0] + fx * 5000.0f; look[1] = s->own_now[1] + 200.0f; look[2] = s->own_now[2] + fz * 5000.0f;
    } else {
        /* Your AC boosting in from behind the line: low behind it and off to
         * one side, swinging in behind it; then straight into the fight camera. */
        const float ox = sinf(s->own_yaw), oz = cosf(s->own_yaw);
        const float k = fight_intro_ease((t - BATTLE_INTRO_OWN_MS) / ((float)BATTLE_INTRO_MS - BATTLE_INTRO_OWN_MS));
        const float back = lerp(1300.0f, 1000.0f, k), side = lerp(550.0f, 150.0f, k);
        eye[0] = s->own[0] - ox * back + oz * side;
        eye[1] = s->own[1] + lerp(220.0f, 420.0f, k);
        eye[2] = s->own[2] - oz * back - ox * side;
        look[0] = s->own[0] + ox * 2000.0f; look[1] = s->own[1] + 200.0f; look[2] = s->own[2] + oz * 2000.0f;
        const float h0 = (float)BATTLE_INTRO_MS - MISSION_INTRO_HAND_MS;
        if (t > h0) {
            const float e = fight_intro_ease((t - h0) / MISSION_INTRO_HAND_MS);
            for (int j = 0; j < 3; ++j) {
                eye[j] = lerp(eye[j], s->fight_eye[j], e);
                look[j] = lerp(look[j], s->fight_look[j], e);
            }
        }
    }
}

/* One plate: a title over up to 3 lines, low on the screen. */
static void battle_plate(float hud_w, float al, const char *title, uint8_t r, uint8_t g, uint8_t b,
                         const char *const line[3], int lines) {
    if (al <= 0.0f || lines <= 0) return;
    const uint8_t A = (uint8_t)(al * 255.0f);
    const float x = hud_w * 0.06f, w = hud_w * 0.88f, h = 34.0f + 26.0f * (float)lines, y = 444.0f - h;
    acr_hud_rect(x, y, w, h, 0, 0, 0, (uint8_t)(al * 150.0f), 1);
    acr_hud_rect(x, y, 8, h, r, g, b, A, 1);
    text_l(x + 22.0f, y + 8.0f, title, 14.0f, r, g, b, A);
    for (int k = 0; k < lines; ++k)
        text_l(x + 22.0f, y + 30.0f + 26.0f * (float)k, line[k], fit(line[k], 18.0f, w - 36.0f), 240, 236, 220, A);
}

void battle_intro_draw(float hud_w, float t, const char *mission, const battle_intro_counts *n) {
    const float total = (float)BATTLE_INTRO_MS;
    if (t < MISSION_INTRO_BLACK_MS + 400.0f) {
        const float k = t < MISSION_INTRO_BLACK_MS ? 1.0f : 1.0f - (t - MISSION_INTRO_BLACK_MS) / 400.0f;
        acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, (uint8_t)(255.0f * k), 1);
    }
    {   /* bars top and bottom, sliding away over the last second */
        const float k = t > total - 1000.0f ? (total - t) / 1000.0f : 1.0f;
        const float bh = 34.0f * (k < 0 ? 0 : k);
        if (bh > 0.5f) {
            acr_hud_rect(0, 0, hud_w, bh, 0, 0, 0, 255, 1);
            acr_hud_rect(0, 480.0f - bh, hud_w, bh, 0, 0, 0, 255, 1);
        }
    }
    float al = window_alpha(t, 700.0f, BATTLE_INTRO_HIGH_MS - 100.0f, 400.0f, 400.0f);
    if (al > 0.0f && mission && mission[0]) {
        const uint8_t A = (uint8_t)(al * 255.0f);
        const float x = hud_w * 0.06f, room = hud_w * 0.88f;
        text_l(x, 380.0f, "MISSION", 14.0f, 230, 150, 40, A);
        text_l(x, 400.0f, mission, fit(mission, 24.0f, room), 240, 236, 220, A);
    }
    if (!n) return;
    char buf[3][40];
    const char *ln[3];
    int k = 0;
    al = window_alpha(t, BATTLE_INTRO_HIGH_MS + 300.0f, BATTLE_INTRO_FOE_MS - 100.0f, 350.0f, 300.0f);
    if (al > 0.0f) {
        if (n->foe_ac) { SDL_snprintf(buf[k], sizeof buf[k], "AC  x%d", n->foe_ac); ln[k] = buf[k]; ++k; }
        if (n->foe_mt || n->foe_air) {
            if (n->foe_mt && n->foe_air) SDL_snprintf(buf[k], sizeof buf[k], "MT  x%d    AIR  x%d", n->foe_mt, n->foe_air);
            else if (n->foe_mt) SDL_snprintf(buf[k], sizeof buf[k], "MT  x%d", n->foe_mt);
            else SDL_snprintf(buf[k], sizeof buf[k], "AIR  x%d", n->foe_air);
            ln[k] = buf[k]; ++k;
        }
        if (n->foe_later) { SDL_snprintf(buf[k], sizeof buf[k], "MORE INBOUND  x%d", n->foe_later); ln[k] = buf[k]; ++k; }
        battle_plate(hud_w, al, "ENEMY FORCES", 230, 90, 60, ln, k);
    }
    k = 0;
    al = window_alpha(t, BATTLE_INTRO_FOE_MS + 300.0f, BATTLE_INTRO_OWN_MS - 100.0f, 350.0f, 300.0f);
    if (al > 0.0f) {
        SDL_snprintf(buf[k], sizeof buf[k], n->own_ac ? "YOU  +  AC  x%d" : "YOU", n->own_ac); ln[k] = buf[k]; ++k;
        if (n->own_mt || n->own_air) {
            if (n->own_mt && n->own_air) SDL_snprintf(buf[k], sizeof buf[k], "MT  x%d    AIR  x%d", n->own_mt, n->own_air);
            else if (n->own_mt) SDL_snprintf(buf[k], sizeof buf[k], "MT  x%d", n->own_mt);
            else SDL_snprintf(buf[k], sizeof buf[k], "AIR  x%d", n->own_air);
            ln[k] = buf[k]; ++k;
        }
        battle_plate(hud_w, al, "ALLIED FORCES", 90, 170, 230, ln, k);
    }
    if (t >= (float)ACR_GEN1_INTRO_SKIP_MS && t < total - 1000.0f) {
        const char *s = "A: SKIP";
        text_l(hud_w - 14.0f - 12.0f * (float)strlen(s), 11.0f, s, 12.0f, 200, 196, 180, 220);
    }
}
