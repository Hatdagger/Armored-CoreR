/* The title screen, the intro movie and the attract demo (title.h,
 * docs/TITLE.md). */
#include "title.h"

#include <math.h>
#include <string.h>

#include <SDL3/SDL.h>

#include "../../render/acr_render.h"
#include "stage_list.h"
#include "stage_preview.h"
#include "update.h"

static const char *s_dir;
static int s_fights_ok;
static uint64_t s_open_ms, s_idle_ms;
static int s_logo_up;
static int s_stage = -1;
static int s_next_film;   /* 0 the demo next, 1 the movie */

void title_set_dir(const char *import_dir) { s_dir = import_dir; }
void title_set_fights_ok(int ok) { s_fights_ok = ok; }

/* A stage the import has for the background, a different one each time. */
static int pick_stage(void) {
    int have[STAGE_LIST_FIGHT_N], n = 0;
    for (int i = 0; i < STAGE_LIST_FIGHT_N; ++i)
        if (stage_list_fight[i] > 0 && s_dir && stage_list_have(s_dir, stage_list_fight[i])) have[n++] = stage_list_fight[i];
    if (!n) return 0;
    int i = SDL_rand(n);
    if (n > 1 && have[i] == s_stage) i = (i + 1 + SDL_rand(n - 1)) % n;   /* not the same one twice running */
    return have[i];
}

void title_open(uint64_t now_ms, int logo_up) {
    s_open_ms = s_idle_ms = now_ms;
    s_logo_up = logo_up;
    s_stage = pick_stage();
}

title_command title_press(uint64_t now_ms) {
    s_idle_ms = now_ms;
    /* the first moment: a button still held from before doesn't count */
    if (now_ms - s_open_ms < 250) return TITLE_STAY;
    return TITLE_GO_HUB;
}

void title_poke(uint64_t now_ms) { s_idle_ms = now_ms; }

title_command title_tick(uint64_t now_ms) {
    if (!s_fights_ok || now_ms - s_idle_ms < TITLE_IDLE_MS) return TITLE_STAY;
    s_idle_ms = now_ms;
    const int film = s_next_film;
    s_next_film ^= 1;
    return film ? TITLE_GO_MOVIE : TITLE_GO_DEMO;
}

/* ---- drawing helpers (whole HUD units: a glyph between two texels picks up its neighbour's edge) ---- */

static float clamp01(float k) { return k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k; }
static float ease(float k) { k = clamp01(k); return k * k * (3.0f - 2.0f * k); }
static float lerp(float a, float b, float k) { return a + (b - a) * k; }
static uint8_t A8(float a) { return (uint8_t)(clamp01(a) * 255.0f); }

static float fit(const char *t, float size, float room) {
    const float n = (float)strlen(t);
    if (n > 0 && n * size > room) size = room / n;
    return floorf(size < 12.0f ? 12.0f : size);   /* 12 at least: a CRT at 480 lines */
}

static void text_c(float cx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b, float a) {
    if (a <= 0.0f || !t || !*t) return;
    size = floorf(size);
    const float w = size * (float)strlen(t);
    const float x = floorf(cx - w * 0.5f);
    y = floorf(y);
    acr_hud_text_size(x + 2.0f, y + 2.0f, t, size, 0, 0, 0, A8(a * 0.75f));   /* shadow */
    acr_hud_text_size(x, y, t, size, r, g, b, A8(a));
}

static void text_l(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b, float a) {
    if (a <= 0.0f || !t || !*t) return;
    size = floorf(size); x = floorf(x); y = floorf(y);
    acr_hud_text_size(x + 2.0f, y + 2.0f, t, size, 0, 0, 0, A8(a * 0.75f));
    acr_hud_text_size(x, y, t, size, r, g, b, A8(a));
}

/* 0..1: in over `in` ms from `from`, out over `out` ms before `to`. */
static float window_alpha(float t, float from, float to, float in, float out) {
    if (t < from || t > to) return 0.0f;
    float k = 1.0f;
    if (in > 0 && t < from + in) k = (t - from) / in;
    if (out > 0 && t > to - out) { const float o = (to - t) / out; if (o < k) k = o; }
    return clamp01(k);
}

/* ---- the logo ---- */

#define AMBER 230, 150, 40
#define CREAM 240, 236, 224

void title_logo(float hud_w, float cy, float build, float a) {
    if (a <= 0.0f) return;
    static const char word[] = "ARMORED CORE";
    const int n = (int)sizeof word - 1;
    float size = floorf((hud_w - 72.0f) / (float)n);
    if (size > 44.0f) size = 44.0f;
    const float w = size * (float)n, x0 = floorf(hud_w * 0.5f - w * 0.5f);
    const float top = floorf(cy - 54.0f);
    /* the letters wipe in from the left, each fading up as the edge passes it */
    const float edge = build * (float)(n + 3);
    for (int i = 0; i < n; ++i) {
        const float la = clamp01(edge - (float)i) * a;
        if (la <= 0.0f || word[i] == ' ') continue;
        const char ch[2] = { word[i], 0 };
        const float x = x0 + size * (float)i;
        acr_hud_text_size(x + 3.0f, top + 3.0f, ch, size, 0, 0, 0, A8(la * 0.8f));
        /* a cold sheen on the steel: a lighter copy a hair above */
        acr_hud_text_size(x, top, ch, size, 150, 170, 186, A8(la));
        acr_hud_text_size(x, top - 1.0f, ch, size, CREAM, A8(la * 0.92f));
    }
    /* the rule under the word: drawn out from the middle, ticks at its ends */
    const float rk = ease((build - 0.35f) / 0.5f);
    const float ry = top + size + 10.0f, rw = w * rk;
    if (rk > 0.0f) {
        acr_hud_rect(floorf(hud_w * 0.5f - rw * 0.5f), ry, floorf(rw), 2.0f, AMBER, A8(a), 1);
        if (rk >= 1.0f) {
            acr_hud_rect(x0, ry - 5.0f, 2.0f, 12.0f, AMBER, A8(a), 1);
            acr_hud_rect(x0 + w - 2.0f, ry - 5.0f, 2.0f, 12.0f, AMBER, A8(a), 1);
        }
    }
    /* [R] stamped in last */
    const float sk = clamp01((build - 0.75f) / 0.25f);
    if (sk > 0.0f) {
        const float rs = floorf(lerp(52.0f, 36.0f, ease(sk)));
        text_c(hud_w * 0.5f, ry + 14.0f + (36.0f - rs) * 0.5f, "[R]", rs, AMBER, a * sk);
        /* thin lines either side of it */
        const float lw = floorf(w * 0.28f), ly = ry + 32.0f;
        acr_hud_rect(x0 + 6.0f, ly, lw, 1.0f, 150, 170, 186, A8(a * sk * 0.8f), 1);
        acr_hud_rect(x0 + w - 6.0f - lw, ly, lw, 1.0f, 150, 170, 186, A8(a * sk * 0.8f), 1);
    }
}

/* ---- the title screen ---- */

void title_draw(float hud_w, int pixel_w, int pixel_h, uint64_t now_ms) {
    const float t = (float)(now_ms - s_open_ms);
    /* the stage, seen from a slow, high camera circling it (the stage pickers' preview, the whole screen) */
    stage_preview_set_screen(pixel_w, pixel_h);
    if (s_stage > 0) stage_preview_draw(s_stage, 0.0f, 0.0f, hud_w, 480.0f);
    (void)acr_render_hud(0, 0, pixel_w, pixel_h);
    /* dimmed, darker at the top and bottom, so the words read */
    const float fade_in = s_logo_up ? 1.0f : clamp01(t / 700.0f);
    acr_hud_rect(0, 0, hud_w, 480.0f, 0, 0, 0, A8(1.0f - 0.55f * fade_in), 1);
    for (int i = 0; i < 6; ++i) {
        const float h = 14.0f;
        acr_hud_rect(0, (float)i * h, hud_w, h, 0, 0, 0, A8(0.55f - 0.09f * (float)i), 1);
        acr_hud_rect(0, 480.0f - (float)(i + 1) * h, hud_w, h, 0, 0, 0, A8(0.6f - 0.1f * (float)i), 1);
    }
    /* scan lines across the picture, faint (a monitor in the hangar) */
    for (float y = 0.0f; y < 480.0f; y += 4.0f) acr_hud_rect(0, y, hud_w, 1.0f, 0, 0, 0, 40, 1);

    const float build = s_logo_up ? 1.0f : clamp01((t - 300.0f) / 1500.0f);
    title_logo(hud_w, 168.0f, build, 1.0f);

    /* PRESS START, slowly pulsing, once the logo is in */
    const float pa = s_logo_up ? 1.0f : clamp01((t - 1900.0f) / 500.0f);
    if (pa > 0.0f) {
        const float pulse = 0.6f + 0.4f * sinf((float)(now_ms % 100000) * 0.0042f);
        text_c(hud_w * 0.5f, 312.0f, "PRESS START", 20.0f, CREAM, pa * pulse);
        text_c(hud_w * 0.5f, 342.0f, "A / ENTER / CLICK", 12.0f, 160, 156, 146, pa * 0.9f);
    }
    /* the foot: what this is, and the build */
    text_c(hud_w * 0.5f, 444.0f, "A FAN PROJECT. IT PLAYS FROM YOUR OWN DISCS.", fit("A FAN PROJECT. IT PLAYS FROM YOUR OWN DISCS.", 12.0f, hud_w - 24.0f),
           150, 146, 136, 0.9f);
    {
        char line[48];
        const int build_no = update_build_number();
        if (build_no > 0) SDL_snprintf(line, sizeof line, "BUILD %d", build_no);
        else SDL_snprintf(line, sizeof line, "DEV BUILD");
        text_l(hud_w - 16.0f - 12.0f * (float)strlen(line), 14.0f, line, 12.0f, 150, 146, 136, 0.9f);
    }
}

/* ---- the films ---- */

enum { S_CHASE, S_CRANE, S_TRACK, S_ORBIT_A, S_SHOULDER_B, S_FACE_B, S_BEHIND_A, S_RISE };
typedef struct shot { float at; int kind; } shot;

/* The movie's shots (ms) and the demo's. */
static const shot k_movie[] = {
    { 0.0f, S_CRANE }, { 9500.0f, S_TRACK }, { 14000.0f, S_ORBIT_A }, { 18500.0f, S_SHOULDER_B },
    { 23000.0f, S_FACE_B }, { 27500.0f, S_BEHIND_A }, { 32000.0f, S_RISE }, { (float)TITLE_MOVIE_MS, S_RISE },
};
static const shot k_demo[] = {
    { 0.0f, S_CHASE }, { 9000.0f, S_TRACK }, { 14000.0f, S_CHASE }, { 23000.0f, S_ORBIT_A }, { 28000.0f, S_CHASE },
    { 36000.0f, S_SHOULDER_B }, { 41000.0f, S_CHASE }, { (float)TITLE_DEMO_MS, S_CHASE },
};
#define MOVIE_SHOTS ((int)(sizeof k_movie / sizeof k_movie[0]) - 1)
#define DEMO_SHOTS ((int)(sizeof k_demo / sizeof k_demo[0]) - 1)

/* Which shot is on at t, and how far through it (0..1). */
static int shot_at(float t, int movie, float *k, float *from) {
    const shot *s = movie ? k_movie : k_demo;
    const int n = movie ? MOVIE_SHOTS : DEMO_SHOTS;
    int i = 0;
    while (i + 1 < n && t >= s[i + 1].at) ++i;
    *from = s[i].at;
    *k = clamp01((t - s[i].at) / (s[i + 1].at - s[i].at));
    return i;
}

/* A point `dist` out from p at `ang` radians round from the facing `yaw`, `up` high. */
static void around(const float p[3], float yaw, float ang, float dist, float up, float out[3]) {
    out[0] = p[0] + sinf(yaw + ang) * dist;
    out[1] = p[1] + up;
    out[2] = p[2] + cosf(yaw + ang) * dist;
}

/* Every set shot is about one AC (its subject, returned in `subj` for the
 * stage clip: a wall between pulls the eye in toward that AC, never away
 * from it); the other one is in the picture only where it is near enough.
 * On a big field (Ocean Platform, 19000 apart) a shot never frames the
 * empty middle. */
static void shot_camera(const title_cine_scene *s, int kind, float k, float eye[3], float look[3], float subj[3]) {
    float dx = s->b[0] - s->a[0], dz = s->b[2] - s->a[2];
    const float apart = sqrtf(dx * dx + dz * dz);
    if (apart > 1.0f) { dx /= apart; dz /= apart; } else { dx = 0.0f; dz = 1.0f; }
    const float sd = s->side < 0.0f ? -1.0f : 1.0f;
    const float px = dz * sd, pz = -dx * sd;   /* across the line between them, on the chosen side */
    const float lead = apart * 0.3f < 500.0f ? apart * 0.3f : 500.0f;   /* toward the other AC, a little */
    const float *p = s->a;
    switch (kind) {
    case S_CRANE: {
        /* high off fighter 0's side, coming down and round toward it */
        const float ang = lerp(-0.55f, 0.15f, ease(k)), ca = cosf(ang), sa = sinf(ang);
        const float ox = px * ca - dx * sa, oz = pz * ca - dz * sa;
        const float r = lerp(2100.0f, 1300.0f, ease(k)), h = lerp(1050.0f, 380.0f, ease(k));
        eye[0] = p[0] + ox * r; eye[1] = p[1] + h; eye[2] = p[2] + oz * r;
        look[0] = p[0] + dx * lead; look[1] = p[1] + 150.0f; look[2] = p[2] + dz * lead;
        break;
    }
    case S_RISE: {
        /* up and away from the two (or from fighter 0, when they are far apart) */
        float m[3] = { (s->a[0] + s->b[0]) * 0.5f, (s->a[1] + s->b[1]) * 0.5f, (s->a[2] + s->b[2]) * 0.5f };
        if (apart > 3000.0f) memcpy(m, s->a, sizeof m);
        p = m;
        const float ang = lerp(0.2f, 0.7f, k), ca = cosf(ang), sa = sinf(ang);
        const float ox = px * ca - dx * sa, oz = pz * ca - dz * sa;
        const float r = lerp(900.0f, 2000.0f, ease(k)), h = lerp(300.0f, 2200.0f, ease(k));
        eye[0] = p[0] + ox * r; eye[1] = p[1] + h; eye[2] = p[2] + oz * r;
        look[0] = p[0]; look[1] = p[1] + 120.0f; look[2] = p[2];
        memcpy(subj, m, sizeof m);
        subj[1] += 150.0f;
        return;
    }
    case S_TRACK:
        /* low beside fighter 0, running with it, the other one beyond */
        eye[0] = p[0] - px * 650.0f - dx * lerp(320.0f, 120.0f, k);
        eye[1] = p[1] + 70.0f;
        eye[2] = p[2] - pz * 650.0f - dz * lerp(320.0f, 120.0f, k);
        look[0] = p[0] + dx * 350.0f; look[1] = p[1] + 170.0f; look[2] = p[2] + dz * 350.0f;
        break;
    case S_BEHIND_A:
        /* high behind fighter 0 and a little to its side, the fight ahead of it */
        eye[0] = p[0] - dx * lerp(950.0f, 750.0f, k) + px * 240.0f;
        eye[1] = p[1] + lerp(500.0f, 360.0f, k);
        eye[2] = p[2] - dz * lerp(950.0f, 750.0f, k) + pz * 240.0f;
        look[0] = p[0] + dx * lead * 1.6f; look[1] = p[1] + 150.0f; look[2] = p[2] + dz * lead * 1.6f;
        break;
    case S_ORBIT_A:
        around(p, s->a_yaw, lerp(0.7f, 2.1f, ease(k)), 640.0f, lerp(110.0f, 220.0f, k), eye);
        look[0] = p[0]; look[1] = p[1] + 150.0f; look[2] = p[2];
        break;
    case S_SHOULDER_B: {
        /* behind fighter 1, past its shoulder, toward fighter 0 */
        p = s->b;
        eye[0] = p[0] + dx * 400.0f + px * 180.0f;
        eye[1] = p[1] + 260.0f;
        eye[2] = p[2] + dz * 400.0f + pz * 180.0f;
        const float reach = apart < 4000.0f ? apart : 4000.0f;
        look[0] = p[0] - dx * reach; look[1] = (apart < 4000.0f ? s->a[1] : p[1]) + 140.0f; look[2] = p[2] - dz * reach;
        break;
    }
    case S_FACE_B:
    default:
        /* low in front of fighter 1, looking up at it, drifting round */
        p = s->b;
        around(p, s->b_yaw, lerp(0.45f, 0.12f, k), lerp(580.0f, 470.0f, k), lerp(40.0f, 95.0f, k), eye);
        look[0] = p[0]; look[1] = p[1] + lerp(125.0f, 150.0f, k); look[2] = p[2];
        break;
    }
    subj[0] = p[0]; subj[1] = p[1] + 150.0f; subj[2] = p[2];
}

int title_cine_shot(float t, int movie) {
    float k, from;
    return shot_at(t, movie, &k, &from);
}

int title_cine_raw(const title_cine_scene *s, float t, int movie, float eye[3], float look[3], float subj[3]) {
    float k, from;
    const int i = shot_at(t, movie, &k, &from);
    const int kind = (movie ? k_movie : k_demo)[i].kind;
    if (kind == S_CHASE) return 0;
    shot_camera(s, kind, k, eye, look, subj);
    return 1;
}

int title_cine_on(float t, int movie) {
    float k, from;
    const int i = shot_at(t, movie, &k, &from);
    return (movie ? k_movie : k_demo)[i].kind != S_CHASE;
}

int title_cine_camera(const title_cine_scene *s, float t, int movie, float dt_ms, float eye[3], float look[3], float subj[3]) {
    static int last = -1, last_movie = -1;
    static float se[3], sl[3];
    float k, from;
    const int i = shot_at(t, movie, &k, &from);
    const int kind = (movie ? k_movie : k_demo)[i].kind;
    if (kind == S_CHASE) { last = -1; return 0; }
    float e[3], l[3];
    shot_camera(s, kind, k, e, l, subj);
    if (i != last || movie != last_movie || dt_ms <= 0.0f) {   /* a new shot: straight there */
        memcpy(se, e, sizeof se);
        memcpy(sl, l, sizeof sl);
    } else {   /* the ACs move: the eye follows them, smoothly */
        const float f = 1.0f - expf(-dt_ms / 220.0f), fl = 1.0f - expf(-dt_ms / 120.0f);
        for (int c = 0; c < 3; ++c) { se[c] += (e[c] - se[c]) * f; sl[c] += (l[c] - sl[c]) * fl; }
    }
    last = i; last_movie = movie;
    memcpy(eye, se, sizeof se);
    memcpy(look, sl, sizeof sl);
    return 1;
}

/* The story, our own words (owner's project; nothing from the discs' text). */
typedef struct line { float from, to; const char *text; } line;
static const line k_story[] = {
    { 5200.0f, 9000.0f, "THE CORPORATIONS RULE WHAT IS LEFT." },
    { 9900.0f, 13600.0f, "THEY FIGHT THEIR WARS BY CONTRACT," },
    { 14400.0f, 18100.0f, "WITH HIRED PILOTS IN ARMORED CORES." },
    { 18900.0f, 22600.0f, "NO FLAGS. NO SIDES. ONLY THE PAY." },
    { 23400.0f, 27100.0f, "THEY ARE CALLED RAVENS." },
    { 32300.0f, 35300.0f, "THE ARENA IS WAITING." },
};
#define MOVIE_LOGO_AT 36400.0f

void title_movie_draw(float hud_w, float t, const char *ac_a, const char *ac_b, const char *stage) {
    /* the opening, on black: two lines, then the picture fades up */
    {
        const float black = t < 4000.0f ? 1.0f : 1.0f - clamp01((t - 4000.0f) / 900.0f);
        if (black > 0.0f) acr_hud_rect(0, 0, hud_w, 480.0f, 0, 0, 0, A8(black), 1);
        text_c(hud_w * 0.5f, 200.0f, "THE SURFACE WAS LOST LONG AGO.", fit("THE SURFACE WAS LOST LONG AGO.", 18.0f, hud_w - 40.0f), CREAM,
               window_alpha(t, 500.0f, 3700.0f, 600.0f, 500.0f));
        text_c(hud_w * 0.5f, 240.0f, "WHAT REMAINS LIVES UNDERGROUND.", fit("WHAT REMAINS LIVES UNDERGROUND.", 18.0f, hud_w - 40.0f), CREAM,
               window_alpha(t, 1700.0f, 3700.0f, 600.0f, 500.0f));
    }
    /* a quick dip to black at each cut */
    for (int i = 1; i < MOVIE_SHOTS; ++i) {
        const float d = fabsf(t - k_movie[i].at);
        if (d < 160.0f && k_movie[i].at < MOVIE_LOGO_AT) acr_hud_rect(0, 0, hud_w, 480.0f, 0, 0, 0, A8(1.0f - d / 160.0f), 1);
    }
    /* the end: to black, the logo builds itself, holds */
    if (t > MOVIE_LOGO_AT - 900.0f) {
        acr_hud_rect(0, 0, hud_w, 480.0f, 0, 0, 0, A8((t - (MOVIE_LOGO_AT - 900.0f)) / 900.0f), 1);
        if (t > MOVIE_LOGO_AT) title_logo(hud_w, 168.0f, clamp01((t - MOVIE_LOGO_AT - 200.0f) / 1600.0f), 1.0f);
    }
    /* the bars, top and bottom: a film, not the fight */
    const float bh = 48.0f;
    acr_hud_rect(0, 0, hud_w, bh, 0, 0, 0, 255, 1);
    acr_hud_rect(0, 480.0f - bh, hud_w, bh, 0, 0, 0, 255, 1);
    /* the story, in the lower bar's edge */
    for (int i = 0; i < (int)(sizeof k_story / sizeof k_story[0]); ++i) {
        const float a = window_alpha(t, k_story[i].from, k_story[i].to, 500.0f, 500.0f);
        if (a > 0.0f) text_c(hud_w * 0.5f, 480.0f - bh + 15.0f, k_story[i].text, fit(k_story[i].text, 18.0f, hud_w - 40.0f), CREAM, a);
    }
    /* who is who: a plate on fighter 0's orbit and on the look past fighter 1 at it, the other on its close-up */
    {
        const float pa = window_alpha(t, 14300.0f, 18300.0f, 400.0f, 400.0f), pb = window_alpha(t, 23200.0f, 27300.0f, 400.0f, 400.0f);
        if (pa > 0.0f && ac_a && *ac_a) {
            acr_hud_rect(24.0f, bh + 20.0f, 4.0f, 18.0f, AMBER, A8(pa), 1);
            text_l(36.0f, bh + 22.0f, ac_a, fit(ac_a, 14.0f, hud_w * 0.6f), CREAM, pa);
        }
        if (pb > 0.0f && ac_b && *ac_b) {
            const float sz = fit(ac_b, 14.0f, hud_w * 0.6f), w = sz * (float)strlen(ac_b);
            acr_hud_rect(hud_w - 28.0f, bh + 20.0f, 4.0f, 18.0f, 200, 80, 60, A8(pb), 1);
            text_l(hud_w - 36.0f - w, bh + 22.0f, ac_b, sz, CREAM, pb);
        }
        const float sa = window_alpha(t, 27800.0f, 31700.0f, 400.0f, 400.0f);
        if (sa > 0.0f && stage && *stage) {
            char ln[64];
            SDL_snprintf(ln, sizeof ln, "%s", stage);
            text_l(24.0f, bh + 22.0f, ln, fit(ln, 12.0f, hud_w * 0.6f), 200, 196, 180, sa);
        }
    }
    /* how to leave */
    if (t > 600.0f && t < (float)TITLE_MOVIE_MS - 600.0f) text_l(hud_w - 16.0f - 12.0f * 11.0f, 18.0f, "START: SKIP", 12.0f, 170, 166, 156, 0.85f);
}

void title_demo_draw(float hud_w, float t, const char *ac_a, const char *ac_b, const char *stage) {
    /* the match card at the start, as the fight intro's */
    const float ca = window_alpha(t, 2400.0f, 7400.0f, 400.0f, 400.0f);   /* after READY / GO */
    if (ca > 0.0f) {
        const float cx = hud_w * 0.5f, room = hud_w - 40.0f, w = room < 500.0f ? room : 500.0f;
        acr_hud_rect(cx - w * 0.5f, 96.0f, w, 132.0f, 0, 0, 0, A8(ca * 0.75f), 1);
        acr_hud_rect(cx - w * 0.5f, 96.0f, w, 2.0f, AMBER, A8(ca), 1);
        acr_hud_rect(cx - w * 0.5f, 226.0f, w, 2.0f, AMBER, A8(ca), 1);
        const char *l = ac_a && *ac_a ? ac_a : "AC", *r = ac_b && *ac_b ? ac_b : "AC";
        text_c(cx, 110.0f, l, fit(l, 20.0f, w - 20.0f), CREAM, ca);
        text_c(cx, 138.0f, "VS", 18.0f, AMBER, ca);
        text_c(cx, 164.0f, r, fit(r, 20.0f, w - 20.0f), CREAM, ca);
        if (stage && *stage) text_c(cx, 200.0f, stage, fit(stage, 14.0f, w - 20.0f), 200, 196, 180, ca);
    }
    /* DEMO, and how to leave, in a band across the lower middle */
    const float pulse = 0.65f + 0.35f * sinf(t * 0.004f);
    acr_hud_rect(0, 352.0f, hud_w, 44.0f, 0, 0, 0, 110, 1);
    text_c(hud_w * 0.5f, 357.0f, "DEMO PLAY", 16.0f, AMBER, pulse);
    text_c(hud_w * 0.5f, 378.0f, "PRESS START", 12.0f, CREAM, 0.9f);
}
