/* Sky life (skylife.h). Everything sits on a ball of SKY_R round the eye;
 * sizes are in its units (about 0.7 pixel each at 640x480), tuned on
 * headless 640x480 pictures so each thing is a few pixels: seen on a
 * 480-line CRT, never mistaken for an AC or a shot. All made up here. */
#include "skylife.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>

#define SKY_R   900.0f
#define TAU     6.2831853f
#define DEG     (TAU / 360.0f)
#define MAX_Q   700

static acr_vtx g_add[MAX_Q * 6], g_semi[MAX_Q * 6];
static int g_nadd, g_nsemi;

static float hash01(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float)(x >> 8) / 16777216.0f;
}

/* A soft round dot: white, fading to nothing at the edge. */
static uint32_t dot_texture(void) {
    static uint32_t tex;
    if (tex) return tex;
    enum { N = 16 };
    static uint8_t rgba[N * N * 4];
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float dx = (x + 0.5f) / (N * 0.5f) - 1.0f, dy = (y + 0.5f) / (N * 0.5f) - 1.0f;
            float k = 1.0f - sqrtf(dx * dx + dy * dy);
            k = k <= 0 ? 0 : k > 1 ? 1 : k;
            k = k * k * (3.0f - 2.0f * k);
            uint8_t *c = rgba + 4 * (y * N + x);
            c[0] = c[1] = c[2] = 255;
            c[3] = (uint8_t)(255 * k);
        }
    tex = acr_render_texture(rgba, N, N, 0);
    return tex;
}

/* The way to a spot of the sky: `az` round the horizon, `el` up from it. */
static void dir(float az, float el, float d[3]) {
    d[0] = cosf(el) * cosf(az);
    d[1] = sinf(el);
    d[2] = cosf(el) * sinf(az);
}
/* The sky's own sideways (az growing) and upward at a spot. */
static void frame(float az, float el, float side[3], float up[3]) {
    side[0] = -sinf(az); side[1] = 0; side[2] = cosf(az);
    up[0] = -sinf(el) * cosf(az); up[1] = cosf(el); up[2] = -sinf(el) * sinf(az);
}

static const float *g_eye;
static int g_ahead;        /* test aid: 1 puts each crossing in front of the camera */
static float g_ahead_az;
/* Where a crossing starts round the horizon: by chance, or (test aid) so its middle is dead ahead. */
static float start_az(uint32_t s, float way, float half_span) {
    return g_ahead ? g_ahead_az - way * half_span : hash01(s) * TAU;
}

/* Four corners (sky units from the eye) with a colour each; flat = the
 * dot's solid middle (a plain shape), else the soft dot. */
static void quad(int add, const float c[4][3], const uint8_t rgba[4][4], int flat) {
    static const int k_order[6] = { 0, 1, 2, 0, 2, 3 };
    static const float k_uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    int *n = add ? &g_nadd : &g_nsemi;
    if (*n + 6 > MAX_Q * 6) return;
    acr_vtx *v = (add ? g_add : g_semi) + *n;
    for (int i = 0; i < 6; ++i) {
        const int j = k_order[i];
        v[i].x = g_eye[0] + c[j][0]; v[i].y = g_eye[1] + c[j][1]; v[i].z = g_eye[2] + c[j][2];
        v[i].r = rgba[j][0]; v[i].g = rgba[j][1]; v[i].b = rgba[j][2]; v[i].a = rgba[j][3];
        v[i].u = flat ? 0.5f : k_uv[j][0];
        v[i].v = flat ? 0.5f : k_uv[j][1];
    }
    *n += 6;
}

static uint8_t u8(float v) { return (uint8_t)(v <= 0 ? 0 : v >= 255 ? 255 : v); }

/* A soft dot `size` across at a spot of the sky. */
static void dot(int add, float az, float el, float size, float r, float g, float b, float a) {
    if (a < 3.0f) return;
    float d[3], s[3], u[3], c[4][3];
    dir(az, el, d);
    frame(az, el, s, u);
    const float h = size * 0.5f;
    for (int k = 0; k < 3; ++k) {
        const float p = d[k] * SKY_R;
        c[0][k] = p - s[k] * h + u[k] * h;
        c[1][k] = p + s[k] * h + u[k] * h;
        c[2][k] = p + s[k] * h - u[k] * h;
        c[3][k] = p - s[k] * h - u[k] * h;
    }
    const uint8_t col[4] = { u8(r), u8(g), u8(b), u8(a) };
    const uint8_t rgba[4][4] = { { col[0], col[1], col[2], col[3] }, { col[0], col[1], col[2], col[3] },
                                 { col[0], col[1], col[2], col[3] }, { col[0], col[1], col[2], col[3] } };
    quad(add, c, rgba, 0);
}

/* A line between two spots of the sky, `w` wide, its colour's strength a0
 * at the first and a1 at the second (a trail fading out). */
static void streak(int add, float az0, float el0, float az1, float el1, float w, float r, float g, float b, float a0, float a1) {
    float d0[3], d1[3], s[3], u[3], c[4][3];
    dir(az0, el0, d0);
    dir(az1, el1, d1);
    /* across the line: its direction x the way to it */
    float l[3] = { d1[0] - d0[0], d1[1] - d0[1], d1[2] - d0[2] };
    s[0] = l[1] * d0[2] - l[2] * d0[1];
    s[1] = l[2] * d0[0] - l[0] * d0[2];
    s[2] = l[0] * d0[1] - l[1] * d0[0];
    const float sl = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    if (sl < 1e-6f) return;
    (void)u;
    for (int k = 0; k < 3; ++k) {
        const float h = s[k] / sl * w * 0.5f;
        c[0][k] = d0[k] * SKY_R - h;
        c[1][k] = d0[k] * SKY_R + h;
        c[2][k] = d1[k] * SKY_R + h;
        c[3][k] = d1[k] * SKY_R - h;
    }
    const uint8_t rgba[4][4] = { { u8(r), u8(g), u8(b), u8(a0) }, { u8(r), u8(g), u8(b), u8(a0) },
                                 { u8(r), u8(g), u8(b), u8(a1) }, { u8(r), u8(g), u8(b), u8(a1) } };
    quad(add, c, rgba, 1);
}

/* ---- stars, shooting stars, a satellite ---- */

/* `low`: the lowest stars, as a sine of their height; `strength` 0..1. */
static void stars(float t, int count, float low, float strength) {
    for (int i = 0; i < count; ++i) {
        const uint32_t s = (uint32_t)i * 2654435761u + 77u;
        const float az = hash01(s) * TAU, el = asinf(low + (0.99f - low) * hash01(s + 1));
        const float big = hash01(s + 2);
        const float tw = 0.72f + 0.28f * sinf(t * (1.2f + 2.6f * hash01(s + 3)) + hash01(s + 4) * TAU);
        const float warm = hash01(s + 5);
        /* dimmer near the lowest line, so they fade into the horizon's glow */
        float k = (sinf(el) - low) / 0.18f;
        k = k > 1 ? 1 : k;
        dot(1, az, el, 4.0f + 4.5f * big * big, 215 + 40 * warm, 225, 255 - 50 * warm, (120 + 135 * big) * tw * k * strength);
    }
}

static void shooting_star(float t, float low) {
    const float period = 9.0f;
    const uint32_t n = (uint32_t)(t / period);
    const float ph = t - n * period, life = 0.7f;
    const uint32_t s = n * 9781u + 5u;
    if (ph > life || hash01(s) < 0.3f) return;
    const float az = hash01(s + 1) * TAU, el = asinf(low + 0.1f + (0.75f - low) * hash01(s + 2));
    const float way = hash01(s + 3) < 0.5f ? -1.0f : 1.0f, k = ph / life;
    const float head_az = az + way * 0.30f * k, head_el = el - 0.16f * k;
    const float tail_az = head_az - way * 0.085f, tail_el = head_el + 0.045f;
    const float a = 255 * sinf(k * 3.1416f);
    streak(1, head_az, head_el, tail_az, tail_el, 2.6f, 235, 240, 255, a, 0);
    dot(1, head_az, head_el, 7, 255, 255, 255, a);
}

/* A steady point crossing high up in about a minute and a half, glinting. */
static void satellite(float t) {
    const float period = 95.0f;
    const uint32_t n = (uint32_t)(t / period);
    const float k = (t - n * period) / period;
    const float az0 = hash01(n * 31u + 9u) * TAU;
    const float az = az0 + k * 2.2f, el = (28.0f + 40.0f * sinf(k * 3.1416f)) * DEG;
    const float edge = sinf(k * 3.1416f);
    const float glint = powf(0.5f + 0.5f * sinf(t * 1.9f), 6.0f);
    dot(1, az, el, 5 + 5 * glint, 255, 250, 235, (130 + 125 * glint) * (edge > 0.2f ? 1 : edge * 5));
}

/* ---- birds ---- */

/* A flock in a V crossing low over the horizon; each bird two wings that
 * beat. One crossing of 30 s in every 38. */
static void birds(float t, uint32_t seed) {
    const float period = 38.0f, life = 30.0f;
    const uint32_t n = (uint32_t)(t / period);
    const float ph = t - n * period;
    if (ph > life) return;
    const uint32_t s = n * 7477u + seed;
    const float way = hash01(s) < 0.5f ? -1.0f : 1.0f;
    const float az0 = start_az(s + 1, way, 0.75f), el0 = (11.0f + 12.0f * hash01(s + 2)) * DEG;
    const float k = ph / life;
    const int count = 5 + (int)(hash01(s + 3) * 5.0f);
    float fade = k < 0.08f ? k / 0.08f : k > 0.92f ? (1 - k) / 0.08f : 1.0f;
    for (int i = 0; i < count; ++i) {
        /* the V: the leader first, the others in turn on either arm behind it */
        const int rank = (i + 1) / 2, arm = (i & 1) ? 1 : -1;
        const float bs = hash01(s + 10u + (uint32_t)i);
        const float az = az0 + way * (1.5f * k - rank * 0.022f) + 0.004f * sinf(t * 0.7f + bs * 9);
        const float el = el0 + 0.05f * sinf(k * 3.1416f) + arm * rank * 0.011f + 0.003f * sinf(t * 1.1f + bs * 7);
        float d[3], sd[3], up[3];
        dir(az, el, d);
        frame(az, el, sd, up);
        const float w = 7.5f, th = 1.3f;
        /* glide now and then: the beat held flat for a moment */
        float beat = sinf(t * 8.5f + bs * TAU);
        if (sinf(t * 0.9f + bs * 20) > 0.75f) beat = 0.25f;
        for (int side = -1; side <= 1; side += 2) {
            float c[4][3];
            for (int q = 0; q < 3; ++q) {
                const float p = d[q] * SKY_R;
                c[0][q] = p - up[q] * th;
                c[1][q] = p + up[q] * th;
                c[2][q] = p + sd[q] * side * w + up[q] * (beat * w * 0.6f + th * 0.4f);
                c[3][q] = p + sd[q] * side * w + up[q] * (beat * w * 0.6f - th * 0.4f);
            }
            const uint8_t a = u8(235 * fade);
            const uint8_t rgba[4][4] = { { 28, 30, 36, a }, { 28, 30, 36, a }, { 28, 30, 36, a }, { 28, 30, 36, a } };
            quad(0, c, rgba, 1);
        }
    }
}

/* ---- a high aircraft ---- */

/* One crossing of 44 s in every 70, starting 30 s in. By day a small dark
 * shape drawing a white trail; at night only its lights: red and green
 * wing tips and a white flash. */
static void aircraft(float t, uint32_t seed, int night) {
    const float period = 70.0f, life = 44.0f;
    if (t < 30.0f) return;
    t -= 30.0f;
    const uint32_t n = (uint32_t)(t / period);
    const float ph = t - n * period;
    if (ph > life) return;
    const uint32_t s = n * 3331u + seed * 3u;
    const float way = hash01(s) < 0.5f ? -1.0f : 1.0f;
    const float az0 = start_az(s + 1, way, 0.95f), top = (30.0f + 22.0f * hash01(s + 2)) * DEG;
    const float k = ph / life, span = 1.9f;
    const float az = az0 + way * span * k, el = 9.0f * DEG + (top - 9.0f * DEG) * sinf(k * 3.1416f);
    const float fade = k < 0.06f ? k / 0.06f : k > 0.94f ? (1 - k) / 0.06f : 1.0f;
    /* a moment behind it on the same path, for the trail and the body's line */
    const float kb = k - 0.012f, azb = az0 + way * span * kb, elb = 9.0f * DEG + (top - 9.0f * DEG) * sinf(kb * 3.1416f);
    if (night) {
        const float blink = fmodf(t, 1.3f) < 0.09f ? 1.0f : 0.0f;
        dot(1, az, el + 0.004f, 5, 255, 60, 50, 230 * fade);
        dot(1, az, el - 0.004f, 5, 60, 255, 90, 230 * fade);
        dot(1, azb, elb, 12, 255, 255, 255, 255 * blink * fade);
        return;
    }
    const float kt = k - 0.11f, azt = az0 + way * span * kt, elt = 9.0f * DEG + (top - 9.0f * DEG) * sinf(kt * 3.1416f);
    const float km = k - 0.05f, azm = az0 + way * span * km, elm = 9.0f * DEG + (top - 9.0f * DEG) * sinf(km * 3.1416f);
    streak(0, azb, elb, azm, elm, 2.4f, 250, 250, 252, 200 * fade, 110 * fade);
    streak(0, azm, elm, azt, elt, 3.4f, 250, 250, 252, 110 * fade, 0);
    streak(0, az, el, azb, elb, 3.2f, 40, 44, 52, 240 * fade, 240 * fade);
    /* a glint off it now and then */
    const float glint = powf(0.5f + 0.5f * sinf(t * 0.8f + (float)n), 24.0f);
    dot(1, az, el, 9, 255, 250, 230, 220 * glint * fade);
}

/* ---- a battle on the horizon ---- */

/* Three fronts round the horizon, each with shell bursts lighting the haze
 * and strings of tracer climbing from it. */
static void far_battle(float t, uint32_t seed) {
    for (int f = 0; f < 3; ++f) {
        const uint32_t fs = seed * 101u + (uint32_t)f * 977u;
        const float front = g_ahead && !f ? g_ahead_az : hash01(fs) * TAU;
        /* the front's fighting comes and goes over a minute or so */
        float heat = 0.55f + 0.45f * sinf(t * (0.05f + 0.04f * hash01(fs + 1)) + hash01(fs + 2) * TAU);
        /* bursts: a new chance every quarter second */
        for (int back = 0; back < 3; ++back) {
            const uint32_t slot = (uint32_t)(t * 4.0f) - (uint32_t)back;
            const uint32_t bs = fs + slot * 2246822519u;
            if (hash01(bs) > 0.34f * heat) continue;
            const float age = t - (float)slot * 0.25f, life = 0.35f + 0.3f * hash01(bs + 1);
            if (age < 0 || age > life) continue;
            const float az = front + (hash01(bs + 2) - 0.5f) * 0.42f, el = (1.0f + 4.5f * hash01(bs + 3)) * DEG;
            const float k = age / life, a = (1 - k) * (1 - k);
            const float size = (34 + 56 * hash01(bs + 4)) * (0.6f + 0.6f * k);
            dot(1, az, el, size * 2.6f, 255, 120, 40, 90 * a);          /* the haze lit round it */
            dot(1, az, el, size, 255, 190 + 60 * (1 - k), 110 + 120 * (1 - k), 235 * a);
        }
        /* tracer: a string of five climbing and bending over, every few seconds */
        const float period = 3.4f + 2.0f * hash01(fs + 5);
        const uint32_t n = (uint32_t)(t / period);
        const uint32_t ts = fs + n * 40503u;
        if (hash01(ts) < 0.75f * heat) {
            const float ph = t - n * period;
            const float az0 = front + (hash01(ts + 1) - 0.5f) * 0.36f, lean = (hash01(ts + 2) - 0.5f) * 0.20f;
            const int red = hash01(ts + 3) < 0.6f;
            for (int i = 0; i < 5; ++i) {
                const float age = ph - 0.09f * i, life = 1.5f;
                if (age < 0 || age > life) continue;
                const float k = age / life;
                const float el = (1.0f + 30.0f * (k - 0.42f * k * k)) * DEG, az = az0 + lean * k;
                dot(1, az, el, 8.0f, 255, red ? 90 : 230, red ? 50 : 120, 250 * (1 - k * k));
            }
        }
    }
}

/* ---- shafts of light under water ---- */

static void light_shafts(float t, const uint8_t rgb[3]) {
    for (int i = 0; i < 9; ++i) {
        const uint32_t s = (uint32_t)i * 6007u + 3u;
        const float az = hash01(s) * TAU + 0.06f * sinf(t * (0.12f + 0.1f * hash01(s + 1)) + hash01(s + 2) * TAU);
        const float w = 0.05f + 0.08f * hash01(s + 3);
        const float tilt = 0.10f + 0.08f * hash01(s + 4);
        const float pulse = 0.55f + 0.45f * sinf(t * (0.35f + 0.4f * hash01(s + 5)) + hash01(s + 6) * TAU);
        float d[4][3], c[4][3];
        dir(az - w, 62.0f * DEG, d[0]);
        dir(az + w, 62.0f * DEG, d[1]);
        dir(az + w * 1.5f + tilt, 2.0f * DEG, d[2]);
        dir(az - w * 1.5f + tilt, 2.0f * DEG, d[3]);
        for (int j = 0; j < 4; ++j)
            for (int q = 0; q < 3; ++q) c[j][q] = d[j][q] * SKY_R;
        const uint8_t a = u8(120 * pulse);
        const uint8_t r = u8(rgb[0] + 70), g = u8(rgb[1] + 90), b = u8(rgb[2] + 80);
        const uint8_t rgba[4][4] = { { r, g, b, a }, { r, g, b, a }, { r, g, b, 0 }, { r, g, b, 0 } };
        quad(1, c, rgba, 1);
    }
}

void skylife_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused) {
    if (!s || !s->ok) return;
    const int water = s->id == 29 || s->id == 76;   /* Seabed (the disc's own sky), Flooded City */
    if (!s->backdrop && !water) return;
    static int off = -1;
    static float t0;
    if (off < 0) {
        const char *e = SDL_getenv("ACR_SKYLIFE"), *et = SDL_getenv("ACR_SKYLIFE_T");
        off = e && *e == '0';
        t0 = et ? (float)atof(et) : 0.0f;
        e = SDL_getenv("ACR_SKYLIFE_AHEAD");
        g_ahead = e && *e == '1';
    }
    g_ahead_az = atan2f(fwd[2], fwd[0]);
    if (off) return;

    /* A clock that stands still while the fight is paused. */
    static uint64_t last_ns;
    static double clock_s;
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns && !paused) {
        const double d = (double)(now - last_ns) / 1e9;
        clock_s += d > 0.25 ? 0.25 : d;
    }
    last_ns = now;
    const float t = t0 + (float)fmod(clock_s, 7200.0);

    g_eye = eye;
    g_nadd = g_nsemi = 0;
    const int id = s->id;
    const uint32_t seed = (uint32_t)id * 131u + 7u;
    const int space = id == 20 || id == 21;
    const int dark = s->zenith[0] + s->zenith[1] + s->zenith[2] < 60;   /* Night City, Sundown Desert, space */
    const int dusk = id == 28;                                          /* Red Dusk Town: a few early stars */

    if (water) {
        light_shafts(t, s->zenith);
    } else {
        if (space) { stars(t, 230, 0.03f, 1.0f); shooting_star(t, 0.1f); satellite(t); }
        else if (dark) { stars(t, 150, id == 81 ? 0.45f : 0.22f, 0.9f); shooting_star(t, 0.4f); }
        else if (dusk) stars(t, 60, 0.6f, 0.7f);
        if (demo_stage_blue_sky(s)) birds(t, seed);
        if (!space && (demo_stage_blue_sky(s) || id == 36 || dusk)) aircraft(t, seed, id == 36);
        /* the war-torn skies: Red Dusk Town, Sundown Desert, Scaffold Yard, Night
         * City, and our missions' desert, canal and dune maps */
        if (id == 28 || id == 81 || id == 24 || id == 36 || id == 15 || id == 106 || id == 136) far_battle(t, seed);
    }
    if (g_nsemi) acr_render_mesh(g_semi, g_nsemi, dot_texture(), ACR_MESH_SEMI);
    if (g_nadd) acr_render_mesh(g_add, g_nadd, dot_texture(), ACR_MESH_ADD);
}
