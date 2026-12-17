/* Stage atmosphere (atmos.h). Sizes are world units (an AC stands about
 * 212 tall), speeds units a second. All made up here, tuned by eye on
 * headless 640x480 pictures: small and faint enough to never hide an AC
 * or a shot on a 480-line CRT. */
#include "atmos.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdlib.h>

#include "../../render/acr_render.h"
#include "weather.h"

enum { SHAPE_DOT, SHAPE_STREAK, SHAPE_FLAKE };   /* soft dot, a dash along its flight, a small flat tumbling chip */

typedef struct kind {
    int count;
    float box;                 /* the travelling box's side */
    float size0, size1;        /* smallest and biggest */
    float vel[3];              /* the wind / fall */
    float vary;                /* each speck's own speed, as a share of vel (0..1) */
    float sway, sway_hz;       /* sideways wander: units and turns a second */
    uint8_t rgb[3], alpha;
    uint8_t add;               /* 1 added to the picture (glows), 0 see-through */
    uint8_t shape;
    float twinkle;             /* 0 steady .. 1 blinks right out */
    float streak;              /* SHAPE_STREAK: seconds of flight the dash covers */
} kind;

static const kind k_kind[ATMOS_KINDS] = {
    [ATMOS_SNOW]    = { 320, 2200, 7, 14,  { 60, -150, 25 }, 0.35f, 30, 0.35f, { 240, 244, 250 }, 215, 0, SHAPE_DOT, 0, 0 },
    [ATMOS_SAND]    = { 150, 3000, 4, 7,   { 900, -8, 260 }, 0.45f, 14, 0.8f,  { 226, 190, 132 }, 120, 0, SHAPE_STREAK, 0, 0.05f },
    [ATMOS_BUBBLES] = { 130, 2400, 5, 12,  { 6, 110, 4 },    0.5f,  18, 0.7f,  { 150, 205, 235 }, 110, 1, SHAPE_DOT, 0.25f, 0 },
    [ATMOS_MOTES]   = { 150, 2000, 4, 7,   { 14, -6, 9 },    0.8f,  22, 0.12f, { 215, 205, 180 }, 80,  1, SHAPE_DOT, 0.5f, 0 },
    [ATMOS_EMBERS]  = { 90,  2400, 4, 8,   { 70, 85, 20 },   0.6f,  40, 0.4f,  { 255, 150, 60 },  200, 1, SHAPE_DOT, 0.7f, 0 },
    [ATMOS_LEAVES]  = { 60,  2600, 7, 11,  { 110, -70, 40 }, 0.5f,  60, 0.3f,  { 104, 132, 60 },  255, 0, SHAPE_FLAKE, 0, 0 },
    [ATMOS_POLLEN]  = { 110, 2200, 4, 6,   { 40, 5, 18 },    0.7f,  30, 0.2f,  { 250, 245, 205 }, 120, 1, SHAPE_DOT, 0.4f, 0 },
    [ATMOS_GLINTS]  = { 90,  3200, 4, 7,   { 10, -4, 6 },    0.9f,  8,  0.1f,  { 190, 220, 255 }, 190, 1, SHAPE_DOT, 0.95f, 0 },
    [ATMOS_SPRAY]   = { 110, 2600, 4, 7,   { 260, 20, 90 },  0.5f,  25, 0.5f,  { 235, 242, 248 }, 110, 0, SHAPE_DOT, 0.3f, 0 },
    [ATMOS_ASH]     = { 130, 2400, 5, 9,   { 45, -45, 15 },  0.5f,  45, 0.3f,  { 70, 64, 60 },    200, 0, SHAPE_FLAKE, 0, 0 },
    /* rain (weather.h has its splashes): thin dashes falling fast on a slight wind */
    [ATMOS_RAIN]    = { 460, 2400, 4, 6,   { 130, -1700, 50 }, 0.2f, 0, 0,     { 196, 210, 232 }, 125, 0, SHAPE_STREAK, 0, 0.035f },
};

int atmos_kind(int id) {
    const char *force = SDL_getenv("ACR_ATMOS");
    if (force && *force) {
        const int k = atoi(force);
        return k > 0 && k < ATMOS_KINDS ? k : ATMOS_NONE;
    }
    if (weather_rain(id)) return ATMOS_RAIN;                   /* Night City, Flooded City: rain in place of ash / spray */
    switch (id) {
    case 32: case 85: return ATMOS_SNOW;                       /* Snow Bunkers, Snow Town */
    case 15: case 81: return ATMOS_SAND;                       /* the mission desert, Sundown Desert */
    case 29: return ATMOS_BUBBLES;                             /* Seabed */
    case 22: case 26: case 27: case 75: case 82: case 84:      /* Pillar Hall, Dark Warehouse, Green Silo, */
        return ATMOS_MOTES;                                    /* Dark Cavern, Abandoned Factory, Chrome Test Lab */
    case 28: return ATMOS_EMBERS;                              /* Red Dusk Town */
    case 33: case 78: return ATMOS_LEAVES;                     /* Forest, River Plains */
    case 25: case 77: return ATMOS_POLLEN;                     /* Garden Plaza, Castle Towers */
    case 20: case 21: return ATMOS_GLINTS;                     /* Lunar Base, Space Ice Floes */
    case 39: case 76: case 79: return ATMOS_SPRAY;             /* Ocean Platform, Flooded City, Floating Islands */
    case 24: case 36: return ATMOS_ASH;                        /* Scaffold Yard, Night City */
    default: return ATMOS_NONE;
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

static float hash01(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return (float)(x >> 8) / 16777216.0f;
}

static float wrap(float v, float box) {
    v = fmodf(v, box);
    return v < 0 ? v + box : v;
}

#define ATMOS_MAX 480
static acr_vtx g_v[ATMOS_MAX * 6];

static void put(acr_vtx *v, const float c[4][3], int flat, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    static const int k_order[6] = { 0, 1, 2, 0, 2, 3 };
    static const float k_uv[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
    for (int i = 0; i < 6; ++i) {
        const int j = k_order[i];
        v[i].x = c[j][0]; v[i].y = c[j][1]; v[i].z = c[j][2];
        v[i].r = r; v[i].g = g; v[i].b = b; v[i].a = a;
        v[i].u = flat ? 0.5f : k_uv[j][0];     /* flat: the dot's solid middle texel */
        v[i].v = flat ? 0.5f : k_uv[j][1];
    }
}

void atmos_draw(int kind_id, const float eye[3], const float fwd[3], int paused) {
    if (kind_id <= ATMOS_NONE || kind_id >= ATMOS_KINDS) return;
    const kind *k = &k_kind[kind_id];
    if (!k->count) return;

    /* A clock that stands still while the fight is paused. */
    static uint64_t last_ns;
    static double clock_s;
    const uint64_t now = SDL_GetTicksNS();
    if (last_ns && !paused) {
        const double d = (double)(now - last_ns) / 1e9;
        clock_s += d > 0.25 ? 0.25 : d;
    }
    last_ns = now;
    const float t = (float)fmod(clock_s, 3600.0);

    float f[3] = { fwd[0], fwd[1], fwd[2] }, right[3], up[3];
    float l = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (l < 1e-6f) return;
    for (int c = 0; c < 3; ++c) f[c] /= l;
    right[0] = -f[2]; right[1] = 0; right[2] = f[0];               /* f x world up */
    l = sqrtf(right[0] * right[0] + right[2] * right[2]);
    if (l < 1e-6f) { right[0] = 1; right[2] = 0; l = 1; }
    right[0] /= l; right[2] /= l;
    up[0] = right[1] * f[2] - right[2] * f[1];
    up[1] = right[2] * f[0] - right[0] * f[2];
    up[2] = right[0] * f[1] - right[1] * f[0];

    /* The box sits ahead of the eye so most of it is in view. */
    const float box = k->box, half = box * 0.5f;
    const float mid[3] = { eye[0] + f[0] * half * 0.8f, eye[1] + f[1] * half * 0.8f, eye[2] + f[2] * half * 0.8f };
    const int count = k->count > ATMOS_MAX ? ATMOS_MAX : k->count;
    int n = 0;
    for (int i = 0; i < count; ++i) {
        const uint32_t s = (uint32_t)(i * 7919 + kind_id * 104729);
        const float own = 1.0f + (hash01(s + 3) - 0.5f) * 2.0f * k->vary;
        const float ph = hash01(s + 4) * 6.2832f, hz = k->sway_hz * (0.6f + 0.8f * hash01(s + 5)) * 6.2832f;
        float p[3], vel[3];
        for (int c = 0; c < 3; ++c) {
            vel[c] = k->vel[c] * own;
            p[c] = hash01(s + (uint32_t)c) * box + vel[c] * t;
        }
        p[0] += sinf(t * hz + ph) * k->sway;
        p[2] += cosf(t * hz * 0.83f + ph * 1.7f) * k->sway;
        if (k->shape != SHAPE_STREAK) p[1] += sinf(t * hz * 0.61f + ph * 2.3f) * k->sway * 0.3f;
        float edge = 1.0f;                       /* fades out toward the box's faces: no popping */
        for (int c = 0; c < 3; ++c) {
            const float d = wrap(p[c] - (mid[c] - half), box);
            p[c] = mid[c] - half + d;
            const float e = (half - fabsf(d - half)) / (half * 0.25f);
            if (e < edge) edge = e;
        }
        const float to[3] = { p[0] - eye[0], p[1] - eye[1], p[2] - eye[2] };
        const float depth = to[0] * f[0] + to[1] * f[1] + to[2] * f[2];
        if (depth < 60.0f) continue;             /* behind the eye, or about to fill the screen */
        if (depth < 260.0f) edge *= (depth - 60.0f) / 200.0f;
        float tw = 1.0f;
        if (k->twinkle > 0) {
            const float w = 0.5f + 0.5f * sinf(t * (1.5f + 3.0f * hash01(s + 6)) + ph * 3.0f);
            tw = 1.0f - k->twinkle * (1.0f - w * w);
        }
        const float av = (float)k->alpha * edge * tw;
        if (av < 4.0f) continue;
        const uint8_t a = (uint8_t)(av > 255 ? 255 : av);
        const float size = k->size0 + (k->size1 - k->size0) * hash01(s + 7), h = size * 0.5f;
        float c4[4][3];
        if (k->shape == SHAPE_STREAK) {          /* a dash along the wind, turned to face the eye */
            float d[3] = { vel[0], vel[1], vel[2] }, sd[3];
            const float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            if (dl < 1e-3f) continue;
            const float len = dl * k->streak * 0.5f;
            for (int c = 0; c < 3; ++c) d[c] /= dl;
            sd[0] = d[1] * to[2] - d[2] * to[1];
            sd[1] = d[2] * to[0] - d[0] * to[2];
            sd[2] = d[0] * to[1] - d[1] * to[0];
            const float sl = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
            if (sl < 1e-3f) continue;
            for (int c = 0; c < 3; ++c) {
                sd[c] *= h / sl;
                c4[0][c] = p[c] + d[c] * len - sd[c];
                c4[1][c] = p[c] + d[c] * len + sd[c];
                c4[2][c] = p[c] - d[c] * len + sd[c];
                c4[3][c] = p[c] - d[c] * len - sd[c];
            }
        } else if (k->shape == SHAPE_FLAKE) {    /* a flat chip tumbling about two axes */
            const float a1 = t * (1.5f + 2.5f * hash01(s + 8)) + ph, a2 = t * (1.0f + 2.0f * hash01(s + 9)) + ph * 2.0f;
            const float ax[3] = { cosf(a1) * h, sinf(a1) * sinf(a2) * h, sinf(a1) * cosf(a2) * h };
            const float ay[3] = { 0, cosf(a2) * h * 0.6f, -sinf(a2) * h * 0.6f };
            for (int c = 0; c < 3; ++c) {
                c4[0][c] = p[c] - ax[c] + ay[c];
                c4[1][c] = p[c] + ax[c] + ay[c];
                c4[2][c] = p[c] + ax[c] - ay[c];
                c4[3][c] = p[c] - ax[c] - ay[c];
            }
        } else {
            for (int c = 0; c < 3; ++c) {
                c4[0][c] = p[c] - right[c] * h + up[c] * h;
                c4[1][c] = p[c] + right[c] * h + up[c] * h;
                c4[2][c] = p[c] + right[c] * h - up[c] * h;
                c4[3][c] = p[c] - right[c] * h - up[c] * h;
            }
        }
        uint8_t r = k->rgb[0], g = k->rgb[1], b = k->rgb[2];
        if (k->shape == SHAPE_FLAKE) {           /* each chip its own shade (leaves from green to brown) */
            const float sh = 0.7f + 0.6f * hash01(s + 10);
            const float rr = r * sh * (kind_id == ATMOS_LEAVES ? 0.8f + 0.9f * hash01(s + 11) : 1.0f), gg = g * sh, bb = b * sh;
            r = (uint8_t)(rr > 255 ? 255 : rr); g = (uint8_t)(gg > 255 ? 255 : gg); b = (uint8_t)(bb > 255 ? 255 : bb);
        }
        put(&g_v[n], c4, k->shape == SHAPE_FLAKE, r, g, b, a);
        n += 6;
    }
    if (n) acr_render_mesh(g_v, n, dot_texture(), k->add ? ACR_MESH_ADD : ACR_MESH_SEMI);
}
