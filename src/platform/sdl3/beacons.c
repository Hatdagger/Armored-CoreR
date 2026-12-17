/* Warning lights (beacons.h). World units: an AC stands about 212 tall. */
#include "beacons.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>

#define CELL      1200.0f
#define GRID      96            /* cells each way: stages are within +-32767 */
#define MAX_B     14
#define MIN_RISE  500.0f        /* a top must stand this far above the stage's ground */
#define CLEAR     180.0f        /* and this far above 7 of its 8 neighbours */

typedef struct beacon { float p[3], phase; } beacon;
static beacon g_b[MAX_B];
static int g_n;
static const void *g_for;       /* the stage these were found on (its faces' address and id) */
static int g_for_id = -1, g_for_count;

static float g_top[GRID][GRID], g_at[GRID][GRID][2];

static void note(const acr_vtx *v, int count) {
    for (int i = 0; i < count; ++i) {
        const int cx = (int)floorf(v[i].x / CELL) + GRID / 2, cz = (int)floorf(v[i].z / CELL) + GRID / 2;
        if (cx < 0 || cz < 0 || cx >= GRID || cz >= GRID) continue;
        if (v[i].y > g_top[cx][cz]) { g_top[cx][cz] = v[i].y; g_at[cx][cz][0] = v[i].x; g_at[cx][cz][1] = v[i].z; }
    }
}

static int by_height(const void *a, const void *b) {
    const float d = ((const beacon *)b)->p[1] - ((const beacon *)a)->p[1];
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}
static int by_float(const void *a, const void *b) {
    const float d = *(const float *)a - *(const float *)b;
    return d > 0 ? 1 : d < 0 ? -1 : 0;
}

static void find(const demo_stage *s) {
    g_n = 0;
    for (int x = 0; x < GRID; ++x)
        for (int z = 0; z < GRID; ++z) g_top[x][z] = -1e9f;
    note(s->tris, s->tri_count);
    for (int i = 0; i < s->batches; ++i)
        if (!s->batch[i].semi) note(s->batch[i].v, s->batch[i].count);
    /* the ground: the height a quarter of the way up the filled squares */
    static float all[GRID * GRID];
    int filled = 0;
    for (int x = 0; x < GRID; ++x)
        for (int z = 0; z < GRID; ++z)
            if (g_top[x][z] > -1e8f) all[filled++] = g_top[x][z];
    if (filled < 9) return;
    qsort(all, (size_t)filled, sizeof all[0], by_float);
    const float ground = all[filled / 4];
    static beacon found[GRID * GRID / 4];
    int n = 0;
    for (int x = 1; x < GRID - 1; ++x)
        for (int z = 1; z < GRID - 1; ++z) {
            const float h = g_top[x][z];
            if (h < ground + MIN_RISE) continue;
            int lower = 0, higher = 0;
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz) {
                    if (!dx && !dz) continue;
                    const float o = g_top[x + dx][z + dz];
                    if (o > h) higher = 1;
                    else if (o < h - CLEAR) ++lower;
                }
            if (higher || lower < 7 || n >= (int)SDL_arraysize(found)) continue;
            found[n].p[0] = g_at[x][z][0]; found[n].p[1] = h + 26.0f; found[n].p[2] = g_at[x][z][1];
            found[n].phase = (float)((x * 37 + z * 91) % 100) / 100.0f;
            ++n;
        }
    qsort(found, (size_t)n, sizeof found[0], by_height);
    for (int i = 0; i < n && g_n < MAX_B; ++i) {      /* one to a top: none within 900 of a taller one's */
        int near = 0;
        for (int k = 0; k < g_n; ++k) {
            const float dx = found[i].p[0] - g_b[k].p[0], dz = found[i].p[2] - g_b[k].p[2];
            if (dx * dx + dz * dz < 900.0f * 900.0f) near = 1;
        }
        if (!near) g_b[g_n++] = found[i];
    }
    if (SDL_getenv("ACR_BEACONS_LOG")) {
        SDL_Log("beacons: stage %d, ground %.0f, %d tops, %d lit", s->id, ground, n, g_n);
        for (int i = 0; i < g_n; ++i) SDL_Log("beacons:  %.0f %.0f %.0f", g_b[i].p[0], g_b[i].p[1], g_b[i].p[2]);
    }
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

static void put(acr_vtx *v, const float p[3], const float right[3], const float up[3], float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    static const float k_c[6][2] = { { -1, 1 }, { 1, 1 }, { 1, -1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
    for (int i = 0; i < 6; ++i) {
        v[i].x = p[0] + (right[0] * k_c[i][0] + up[0] * k_c[i][1]) * h;
        v[i].y = p[1] + (right[1] * k_c[i][0] + up[1] * k_c[i][1]) * h;
        v[i].z = p[2] + (right[2] * k_c[i][0] + up[2] * k_c[i][1]) * h;
        v[i].r = r; v[i].g = g; v[i].b = b; v[i].a = a;
        v[i].u = k_c[i][0] * 0.5f + 0.5f;
        v[i].v = 0.5f - k_c[i][1] * 0.5f;
    }
}

void beacons_draw(const demo_stage *s, const float eye[3], const float fwd[3], int paused) {
    if (!s || !s->ok || !s->backdrop) return;       /* open-air stages only: indoors the tops are the ceiling */
    static int off = -1;
    if (off < 0) { const char *e = SDL_getenv("ACR_BEACONS"); off = e && *e == '0'; }
    if (off) return;
    if (g_for != (const void *)s->tris || g_for_id != s->id || g_for_count != s->batches) {
        g_for = s->tris; g_for_id = s->id; g_for_count = s->batches;
        find(s);
    }
    if (!g_n) return;

    static uint64_t last_ns;
    static double clock_s;
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns && !paused) {
        const double d = (double)(now - last_ns) / 1e9;
        clock_s += d > 0.25 ? 0.25 : d;
    }
    last_ns = now;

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

    static acr_vtx core[MAX_B * 6], glow[MAX_B * 6];
    int nc = 0, ng = 0;
    for (int i = 0; i < g_n; ++i) {
        /* two seconds a turn: swelling and fading for half of it, dark for the rest */
        const float ph = (float)fmod(clock_s * 0.5 + g_b[i].phase, 1.0);
        const float on = ph < 0.5f ? sinf(ph / 0.5f * 3.1416f) : 0.0f;
        const float to[3] = { g_b[i].p[0] - eye[0], g_b[i].p[1] - eye[1], g_b[i].p[2] - eye[2] };
        const float depth = to[0] * f[0] + to[1] * f[1] + to[2] * f[2];
        if (depth < 100.0f) continue;
        /* never smaller than about 5 pixels at 480 lines, however far off */
        float size = 40.0f;
        if (size < depth * 0.011f) size = depth * 0.011f;
        /* the lamp itself: dark red when out, bright when lit (see-through, so it shows on a pale sky too) */
        put(&core[nc], g_b[i].p, right, up, size * 0.5f, (uint8_t)(110 + 145 * on), (uint8_t)(14 + 50 * on), (uint8_t)(10 + 30 * on), 255);
        nc += 6;
        if (on > 0.02f) {
            put(&glow[ng], g_b[i].p, right, up, size * 1.9f, 255, 46, 30, (uint8_t)(150 * on));
            ng += 6;
        }
    }
    if (nc) acr_render_mesh(core, nc, dot_texture(), ACR_MESH_SEMI);
    if (ng) acr_render_mesh(glow, ng, dot_texture(), ACR_MESH_ADD);
}
