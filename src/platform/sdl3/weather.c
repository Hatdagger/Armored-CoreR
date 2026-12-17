/* Rain splashes and steam vents (weather.h). World units: an AC stands
 * about 212 tall. All made up here and tuned by eye on headless 640x480
 * pictures: faint enough to never hide an AC or a shot on a 480-line CRT.
 * Cost: at most 96 small squares for the splashes and 88 for the vents,
 * in one draw call. */
#include "weather.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>

#include "../../render/acr_render.h"

/* ---- where ---- */

int weather_rain(int id) {
    static int force = -2;
    if (force == -2) { const char *e = SDL_getenv("ACR_RAIN"); force = e && *e ? atoi(e) != 0 : -1; }
    if (force >= 0) return force;
    switch (id) {
    case 36: case 76: return 1;      /* Night City, Flooded City */
    default: return 0;
    }
}

/* The vents: floor spots (x, z) picked by hand from overhead pictures of
 * each stage, clear of the start places; the height is the floor's own. */
#define MAX_VENTS 8
typedef struct vent_set { int stage, n; int16_t at[MAX_VENTS][2]; } vent_set;
static const vent_set k_vents[] = {
#include "weather_vents.inc"
};

typedef struct vent { float p[3], phase; } vent;
static vent g_vent[MAX_VENTS];
static int g_vents;
static const void *g_for;
static int g_for_id = -1;

static int floor_at(const demo_stage *s, float x, float z, float from_y, float *y) {
    int32_t fy;
    if (!acr_gen1_stage_floor(&s->collision, (int32_t)x, (int32_t)z, (int32_t)-from_y, &fy)) return 0;
    *y = (float)-fy;
    return 1;
}

static void find_vents(const demo_stage *s) {
    g_vents = 0;
    const char *e = SDL_getenv("ACR_VENTS");
    if (e && *e == '0') return;
    int16_t at[MAX_VENTS][2];
    int n = 0;
    const char *force = SDL_getenv("ACR_VENTS_AT");
    if (force && *force) {
        while (n < MAX_VENTS) {
            char *end;
            const long x = strtol(force, &end, 10);
            if (end == force || *end != ',') break;
            force = end + 1;
            const long z = strtol(force, &end, 10);
            if (end == force) break;
            at[n][0] = (int16_t)x; at[n][1] = (int16_t)z; ++n;
            if (*end != ';') break;
            force = end + 1;
        }
    } else {
        for (size_t i = 0; i < SDL_arraysize(k_vents); ++i)
            if (k_vents[i].stage == s->id)
                for (n = 0; n < k_vents[i].n && n < MAX_VENTS; ++n) { at[n][0] = k_vents[i].at[n][0]; at[n][1] = k_vents[i].at[n][1]; }
    }
    for (int i = 0; i < n; ++i) {
        float y;
        /* the lowest floor there: from far below nothing is found, so step down from the top */
        if (!floor_at(s, at[i][0], at[i][1], 30000.0f, &y)) continue;
        for (int k = 0; k < 8; ++k) {            /* under a roof or a walkway: the floor below it */
            float lower;
            if (!floor_at(s, at[i][0], at[i][1], y - 150.0f, &lower)) break;
            y = lower;
        }
        vent *v = &g_vent[g_vents++];
        v->p[0] = at[i][0]; v->p[1] = y; v->p[2] = at[i][1];
        v->phase = (float)((i * 61 + s->id * 17) % 100) / 100.0f;
        if (SDL_getenv("ACR_VENTS_LOG")) SDL_Log("vents: stage %d, vent at %.0f %.0f %.0f", s->id, v->p[0], v->p[1], v->p[2]);
    }
}

/* ---- pictures: one small sheet, a soft dot on the left and a thin ring on the right ---- */

static uint32_t sheet(void) {
    static uint32_t tex;
    if (tex) return tex;
    enum { N = 32 };
    static uint8_t rgba[N * 2 * N * 4];
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N * 2; ++x) {
            const float dx = ((x % N) + 0.5f) / (N * 0.5f) - 1.0f, dy = (y + 0.5f) / (N * 0.5f) - 1.0f;
            const float d = sqrtf(dx * dx + dy * dy);
            float k;
            if (x < N) { k = 1.0f - d; k = k <= 0 ? 0 : k * k * (3.0f - 2.0f * k); }
            else { k = 1.0f - fabsf(d - 0.78f) / 0.16f; k = k <= 0 ? 0 : k; }
            uint8_t *c = rgba + 4 * (y * N * 2 + x);
            c[0] = c[1] = c[2] = 255;
            c[3] = (uint8_t)(255 * k);
        }
    tex = acr_render_texture(rgba, N * 2, N, 0);
    return tex;
}

static float hash01(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float)(x >> 8) / 16777216.0f;
}

static float wrap(float v, float box) {
    v = fmodf(v, box);
    return v < 0 ? v + box : v;
}

#define SPLASHES 48
#define PUFFS    9
#define MAX_QUADS (SPLASHES * 2 + MAX_VENTS * (PUFFS + 2))
static acr_vtx g_v[MAX_QUADS * 6];
static int g_n;

/* One quad: centre p, half-axes a and b; `ring` 0 the soft dot, 1 the ring, 2 a plain square. */
static void quad(const float p[3], const float a[3], const float b[3], int ring, uint8_t r, uint8_t g, uint8_t bl, uint8_t al) {
    static const float k_c[6][2] = { { -1, 1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
    if (g_n + 6 > (int)SDL_arraysize(g_v)) return;
    acr_vtx *v = &g_v[g_n];
    for (int i = 0; i < 6; ++i) {
        v[i].x = p[0] + a[0] * k_c[i][0] + b[0] * k_c[i][1];
        v[i].y = p[1] + a[1] * k_c[i][0] + b[1] * k_c[i][1];
        v[i].z = p[2] + a[2] * k_c[i][0] + b[2] * k_c[i][1];
        v[i].r = r; v[i].g = g; v[i].b = bl; v[i].a = al;
        /* kept a texel inside each half so the two pictures never bleed */
        v[i].u = ring == 2 ? 0.25f : (ring ? 0.5f : 0.0f) + (k_c[i][0] * 0.46f + 0.5f) * 0.5f;   /* 2: the dot's solid middle, a plain square */
        v[i].v = ring == 2 ? 0.5f : 0.5f - k_c[i][1] * 0.46f;
    }
    g_n += 6;
}

/* The floor under a splash, remembered while that splash lives: the floor
 * search walks every polygon of the stage, too dear 48 times a frame. */
typedef struct seen { uint32_t key; float y; int ok; } seen;
static seen g_seen[256];

void weather_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused) {
    if (!s || !s->ok) return;
    if (g_for != (const void *)s->tris || g_for_id != s->id) {
        g_for = s->tris; g_for_id = s->id;
        find_vents(s);
        SDL_memset(g_seen, 0, sizeof g_seen);
    }
    const int rain = weather_rain(s->id);
    if (!rain && !g_vents) return;

    static uint64_t last_ns;
    static double clock_s;
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns && !paused) {
        const double d = (double)(now - last_ns) / 1e9;
        clock_s += d > 0.25 ? 0.25 : d;
    }
    last_ns = now;
    const float t = (float)fmod(clock_s, 3600.0) + 10.0f;

    float f[3] = { fwd[0], fwd[1], fwd[2] }, right[3], up[3];
    float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (l < 1e-6f) return;
    for (int c = 0; c < 3; ++c) f[c] /= l;
    right[0] = -f[2]; right[1] = 0; right[2] = f[0];
    l = sqrtf(right[0] * right[0] + right[2] * right[2]);
    if (l < 1e-6f) { right[0] = 1; right[2] = 0; l = 1; }
    right[0] /= l; right[2] /= l;
    up[0] = right[1] * f[2] - right[2] * f[1];
    up[1] = right[2] * f[0] - right[0] * f[2];
    up[2] = right[0] * f[1] - right[1] * f[0];
    g_n = 0;

    if (rain) {
        /* A square of floor ahead of the camera; each splash lives 0.4 s
         * somewhere in it, then the next one lands somewhere else. */
        const float box = 2600.0f, half = box * 0.5f, life = 0.4f;
        float fl = sqrtf(f[0] * f[0] + f[2] * f[2]);
        const float ax = fl > 1e-3f ? f[0] / fl : 0, az = fl > 1e-3f ? f[2] / fl : 0;
        const float mid[2] = { eye[0] + ax * half * 0.75f, eye[2] + az * half * 0.75f };
        for (int i = 0; i < SPLASHES; ++i) {
            const float at = t / life + hash01((uint32_t)i * 7919u + 11u);
            const uint32_t turn = (uint32_t)at;
            const float u = at - (float)turn;                         /* 0 landed .. 1 gone */
            const uint32_t sd = (uint32_t)i * 2654435761u + turn * 40503u;
            float x = hash01(sd) * box, z = hash01(sd + 1) * box;
            const float wx = wrap(x - (mid[0] - half), box), wz = wrap(z - (mid[1] - half), box);
            x = mid[0] - half + wx; z = mid[1] - half + wz;
            float edge = (half - fabsf(wx - half)) / (half * 0.25f);
            const float e2 = (half - fabsf(wz - half)) / (half * 0.25f);
            if (e2 < edge) edge = e2;
            if (edge > 1) edge = 1;
            if (edge <= 0.02f) continue;
            seen *sn = &g_seen[(sd ^ (sd >> 9)) & 255];
            const uint32_t key = sd ^ ((uint32_t)(int32_t)floorf(x / box) * 73856093u) ^ ((uint32_t)(int32_t)floorf(z / box) * 19349663u) ^ 0x9e3779b9u;
            if (sn->key != key) { sn->key = key; sn->ok = floor_at(s, x, z, 30000.0f, &sn->y); }
            if (!sn->ok) continue;
            const float p[3] = { x, sn->y + 5.0f, z };
            const float to[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] };
            if (to[0] * f[0] + to[1] * f[1] + to[2] * f[2] < 60.0f) continue;
            const float rr = 10.0f + 40.0f * u, al = 165.0f * (1.0f - u) * edge;
            const float a[3] = { rr, 0, 0 }, b[3] = { 0, 0, rr };
            quad(p, a, b, 1, 200, 214, 232, (uint8_t)al);
            if (u < 0.5f) {                                           /* the drop that jumps back up */
                const float h = 30.0f * sinf(u * 2.0f * 3.14159f), q = 6.0f;
                const float pj[3] = { x, p[1] + 4.0f + h, z };
                const float ja[3] = { right[0] * q, right[1] * q, right[2] * q }, jb[3] = { up[0] * q * 1.6f, up[1] * q * 1.6f, up[2] * q * 1.6f };
                quad(pj, ja, jb, 0, 215, 226, 240, (uint8_t)(150.0f * edge));
            }
        }
    }

    for (int i = 0; i < g_vents; ++i) {
        const vent *v = &g_vent[i];
        const float to[3] = { v->p[0] - eye[0], v->p[1] - eye[1], v->p[2] - eye[2] };
        const float dist2 = to[0] * to[0] + to[1] * to[1] + to[2] * to[2];
        if (dist2 > 9000.0f * 9000.0f) continue;
        if (to[0] * f[0] + to[1] * f[1] + to[2] * f[2] < -700.0f) continue;      /* well behind the camera */
        {   /* the grate: a dark square on the floor */
            const float p[3] = { v->p[0], v->p[1] + 3.0f, v->p[2] };
            const float a[3] = { 64, 0, 0 }, b[3] = { 0, 0, 64 }, a2[3] = { 50, 0, 0 }, b2[3] = { 0, 0, 50 };
            const float p2[3] = { p[0], p[1] + 2.0f, p[2] };
            quad(p, a, b, 2, 58, 60, 62, 255);       /* the frame */
            quad(p2, a2, b2, 2, 8, 8, 10, 255);      /* the dark hole */
        }
        /* Breathes 5 s in every 9: a puff shows by how hard the vent blew when it left. */
        const float life = 2.6f, cycle = 9.0f;
        for (int j = 0; j < PUFFS; ++j) {
            const float at = t / life + (float)j / PUFFS + v->phase;
            const uint32_t turn = (uint32_t)at;
            const float u = at - (float)turn;
            const float born = t - u * life;
            const float c = wrap(born / cycle + v->phase, 1.0f);            /* 0..1 through the vent's cycle */
            float blow = c < 0.08f ? c / 0.08f : c < 0.5f ? 1.0f : c < 0.6f ? (0.6f - c) / 0.1f : 0.0f;
            if (blow <= 0.01f) continue;
            const uint32_t sd = (uint32_t)(i * 131 + j * 17) + turn * 7919u;
            const float rise = 430.0f * (1.0f - (1.0f - u) * (1.0f - u));  /* fast out of the grate, slowing */
            const float p[3] = {
                v->p[0] + (hash01(sd) - 0.5f) * 30.0f + u * u * (40.0f + 60.0f * hash01(sd + 1)),
                v->p[1] + 20.0f + rise,
                v->p[2] + (hash01(sd + 2) - 0.5f) * 30.0f + u * u * 50.0f * (hash01(sd + 3) - 0.5f),
            };
            const float h = 22.0f + 78.0f * u;
            const float fade = u < 0.12f ? u / 0.12f : (1.0f - u) * (1.0f - u) / (0.88f * 0.88f);
            const float al = 130.0f * fade * blow;
            if (al < 3.0f) continue;
            const float a[3] = { right[0] * h, right[1] * h, right[2] * h }, b[3] = { up[0] * h, up[1] * h, up[2] * h };
            const uint8_t g = (uint8_t)(214 + 26.0f * hash01(sd + 4));
            quad(p, a, b, 0, g, g, (uint8_t)(g + 6 > 255 ? 255 : g + 6), (uint8_t)al);
        }
    }
    if (g_n) acr_render_mesh(g_v, g_n, sheet(), ACR_MESH_SEMI);
}
