/* [Gen2] Armored Core 2's own weapon effects (fx_gen2.h). How AC2 builds
 * and runs an effect, from SLUS_200.14 (docs/research/gen2-effects.md):
 *
 *   effect spawn 0x18ad38 -> create 0x18ab90: the effect table's record
 *   (file 10's 4th block, 512 x 0x100 bytes) picks a type (byte 1, init
 *   table 0x3cc480), a model (an effect model, file 2) or a flipbook of
 *   `count` models, a life in frames (60 a second), and colour and scale
 *   that run along a three-key curve (0x194a50) over that life.
 *
 * Drawn here as AC2 does in outline: the model at the effect's spot, its
 * forward (+z) along the shot, coloured and scaled by the curves, added on
 * (draw flags bit 0x08) or blended. What each of AC2's 38 types does on top
 * of that (sub-effects, trails, lights) is not traced: types are not told
 * apart here except where noted. */
#include "fx_gen2.h"

#include <math.h>
#include <string.h>

int fx_gen2_picture(int count, int frame, int life) {
    if (count <= 1) return 0;
    if (life < 1) life = 1;
    if (frame < 0) frame = 0;
    const int i = frame * count / life;
    return i >= count ? count - 1 : i;
}

float fx_gen2_curve(float a, float k, float e, int kf, int frame, int life) {
    if (life <= 1 || frame <= 0) return a;
    const int last = life - 1;
    if (frame > last) frame = last;
    if (kf <= 0) return a + (e - a) * (float)frame / (float)last;   /* no key: start to end */
    if (frame <= kf) return a + (k - a) * (float)frame / (float)kf;
    if (kf >= last) return k;
    return k + (e - k) * (float)(frame - kf) / (float)(last - kf);
}

#ifndef FX_GEN2_PURE

#include <SDL3/SDL.h>

#include "../../model/acr_png.h"
#include "../../render/acr_render.h"

#define G2_RECORDS 512
#define G2_MODELS 1024
#define G2_TEX 256
#define G2_ROWS 256
#define G2_LIVE 256
#define G2_SHOTS 128
#define G2_WORLD 20.875f      /* Gen 1 world units in one AC2 unit (ACR_GEN2_WORLD_PER_UNIT) */
#define G2_FPS 60.0f
#define G2_SHORT_LIFE 8       /* frames a one-frame burst stays up when spawned on its own */

typedef struct g2rec {
    uint8_t  on, type, draw;
    uint16_t life, model, count, sub;
    uint16_t ck[4], sk[3];
    float    col[3][4], scl[3][3], spin[3];
} g2rec;

typedef struct g2tri {
    int16_t tex;
    float   p[3][3], uv[3][2];
    uint8_t c[3][4];
} g2tri;

/* How a model is turned to face its effect: along its forward, or (a flat
 * picture in x-y) at the camera. */
enum { FACE_FORWARD, FACE_CAMERA };
typedef struct g2model { int first, count; uint8_t face; } g2model;

static g2rec   *g_rec;
static g2tri   *g_tri;
static int      g_ntri;
static g2model  g_model[G2_MODELS];
static fx_gen2_weapon g_row[G2_ROWS];
static uint8_t  g_row_ok[G2_ROWS];
static uint32_t g_tex[G2_TEX];
static uint8_t  g_tex_tried[G2_TEX];
static char     g_dir[1024];
static int      g_tried, g_ready;

typedef struct g2live { uint8_t on; uint16_t id; float p[3], dir[3], age_ms; } g2live;
static g2live g_live[G2_LIVE];
static int    g_live_next;
static g2live g_shot[G2_SHOTS];
static int    g_nshot;

int fx_gen2_ready(void) { return g_ready; }

static char *next_line(char **s) {
    char *l = *s;
    if (!l || !*l) return NULL;
    char *n = SDL_strchr(l, '\n');
    if (n) *n++ = 0;
    *s = n;
    return l;
}

/* Reads one number off *s; 0 when none is left. */
static int num(char **s, float *out) {
    char *e;
    const double v = SDL_strtod(*s, &e);
    if (e == *s) return 0;
    *out = (float)v;
    *s = e;
    return 1;
}

static void parse(char *txt) {
    int cur = -1, cap = 0;
    for (char *s = txt, *l; (l = next_line(&s)) != NULL;) {
        if (l[0] == 'm' && !SDL_strncmp(l, "model ", 6)) {
            const int id = SDL_atoi(l + 6);
            cur = id >= 0 && id < G2_MODELS ? id : -1;
            if (cur >= 0) { g_model[cur].first = g_ntri; g_model[cur].count = 0; }
        } else if (l[0] == 't' && l[1] == ' ' && cur >= 0) {
            char *p = l + 2;
            float v[28];
            int n = 0;
            while (n < 28 && num(&p, &v[n])) ++n;
            if (n != 28) continue;
            if (g_ntri >= cap) {
                const int nc = cap ? cap * 2 : 4096;
                g2tri *t = SDL_realloc(g_tri, sizeof *t * (size_t)nc);
                if (!t) return;
                g_tri = t;
                cap = nc;
            }
            g2tri *t = &g_tri[g_ntri++];
            t->tex = (int16_t)v[0];
            for (int c = 0; c < 3; ++c) {
                const float *q = v + 1 + c * 9;
                t->p[c][0] = q[0]; t->p[c][1] = q[1]; t->p[c][2] = q[2];
                t->uv[c][0] = q[3]; t->uv[c][1] = q[4];
                for (int i = 0; i < 4; ++i) t->c[c][i] = (uint8_t)(q[5 + i] < 0 ? 0 : q[5 + i] > 255 ? 255 : q[5 + i]);
            }
            ++g_model[cur].count;
        } else if (l[0] == 'f' && l[1] == 'x' && l[2] == ' ') {
            char *p = l + 3;
            float v[42];
            int n = 0;
            while (n < 42 && num(&p, &v[n])) ++n;
            const int id = (int)v[0];
            if (n != 42 || id < 0 || id >= G2_RECORDS) continue;
            g2rec *r = &g_rec[id];
            r->on = 1;
            r->type = (uint8_t)v[1];
            r->draw = (uint8_t)v[3];
            r->life = (uint16_t)v[4];
            r->model = (uint16_t)v[6];
            r->count = (uint16_t)v[7];
            r->sub = (uint16_t)v[8];
            for (int i = 0; i < 4; ++i) r->ck[i] = (uint16_t)v[11 + i];
            for (int k = 0; k < 3; ++k)
                for (int i = 0; i < 4; ++i) r->col[k][i] = v[15 + k * 4 + i];
            for (int i = 0; i < 3; ++i) r->sk[i] = (uint16_t)v[27 + i];
            for (int k = 0; k < 3; ++k)
                for (int i = 0; i < 3; ++i) r->scl[k][i] = v[30 + k * 3 + i];
            for (int i = 0; i < 3; ++i) r->spin[i] = v[39 + i];
        } else if (l[0] == 'w' && !SDL_strncmp(l, "weapon ", 7)) {
            char *p = l + 7;
            float v[8];
            int n = 0;
            while (n < 8 && num(&p, &v[n])) ++n;
            const int row = (int)v[0];
            if (n != 8 || row < 0 || row >= G2_ROWS) continue;
            fx_gen2_weapon *w = &g_row[row];
            w->kind = (uint8_t)v[2];
            w->shot = (uint16_t)v[3];
            w->hit = (uint16_t)v[5];
            w->muzzle[0] = (uint16_t)v[6];
            w->muzzle[1] = (uint16_t)v[7];
            g_row_ok[row] = 1;
        }
    }
    /* A flat picture in x-y (explosion and spark flipbooks) faces the
     * camera; anything with depth keeps its forward along the shot. */
    for (int m = 0; m < G2_MODELS; ++m) {
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
        for (int i = 0; i < g_model[m].count; ++i)
            for (int c = 0; c < 3; ++c)
                for (int a = 0; a < 3; ++a) {
                    const float v = g_tri[g_model[m].first + i].p[c][a];
                    if (v < lo[a]) lo[a] = v;
                    if (v > hi[a]) hi[a] = v;
                }
        const float dx = hi[0] - lo[0], dy = hi[1] - lo[1], dz = hi[2] - lo[2];
        g_model[m].face = g_model[m].count && dz < 0.02f * (dx > dy ? dx : dy) ? FACE_CAMERA : FACE_FORWARD;
    }
}

int fx_gen2_load(const char *import_dir) {
    if (g_tried) return g_ready;
    g_tried = 1;
    if (!import_dir) return 0;
    SDL_strlcpy(g_dir, import_dir, sizeof g_dir);
    char path[1100];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/fx/fx.txt", import_dir);
    size_t size = 0;
    char *txt = SDL_LoadFile(path, &size);
    if (!txt) return 0;
    g_rec = SDL_calloc(G2_RECORDS, sizeof *g_rec);
    if (g_rec) parse(txt);
    SDL_free(txt);
    g_ready = g_rec && g_ntri > 0;
    if (g_ready) SDL_Log("[Gen2] AC2 effects: %d triangles from %s", g_ntri, path);
    return g_ready;
}

int fx_gen2_weapon_of(int row, fx_gen2_weapon *out) {
    if (!g_ready || row <= 0 || row >= G2_ROWS || !g_row_ok[row]) return 0;
    const fx_gen2_weapon *w = &g_row[row];
    if (!w->shot || w->shot >= G2_RECORDS || !g_rec[w->shot].on) return 0;
    if (out) *out = *w;
    return 1;
}

static const g2rec *rec(int id) { return g_ready && id > 0 && id < G2_RECORDS && g_rec[id].on ? &g_rec[id] : NULL; }

int fx_gen2_hit_of(const fx_gen2_weapon *w) {
    const g2rec *r = w ? rec(w->hit) : NULL;
    /* Types 10 and 11 are AC2's streak effects (the bullets' tracers use
     * them too): on a bullet's hit record they are not a flash. */
    if (r && r->type != 10 && r->type != 11) return w->hit;
    return rec(FX_GEN2_SPARKS) ? FX_GEN2_SPARKS : 0;
}

void fx_gen2_reset(void) {
    memset(g_live, 0, sizeof g_live);
    g_nshot = 0;
}

static int life_of(const g2rec *r) { return r->life > 1 ? r->life : G2_SHORT_LIFE; }

void fx_gen2_spawn(int id, const float p[3], const float dir[3]) {
    if (!rec(id)) return;
    g2live *l = NULL;
    for (int i = 0; i < G2_LIVE && !l; ++i) {
        g2live *c = &g_live[(g_live_next + i) % G2_LIVE];
        if (!c->on) { l = c; g_live_next = (g_live_next + i + 1) % G2_LIVE; }
    }
    if (!l) { l = &g_live[g_live_next]; g_live_next = (g_live_next + 1) % G2_LIVE; }
    l->on = 1;
    l->id = (uint16_t)id;
    l->age_ms = 0;
    for (int i = 0; i < 3; ++i) { l->p[i] = p[i]; l->dir[i] = dir ? dir[i] : 0.0f; }
}

void fx_gen2_age(float dt_ms) {
    for (int i = 0; i < G2_LIVE; ++i) {
        g2live *l = &g_live[i];
        if (!l->on) continue;
        l->age_ms += dt_ms;
        const g2rec *r = rec(l->id);
        if (!r || l->age_ms * (G2_FPS / 1000.0f) >= (float)life_of(r)) l->on = 0;
    }
}

void fx_gen2_shot(int id, const float p[3], const float dir[3], float age_ms) {
    if (!rec(id) || g_nshot >= G2_SHOTS) return;
    g2live *l = &g_shot[g_nshot++];
    l->on = 1;
    l->id = (uint16_t)id;
    l->age_ms = age_ms;
    for (int i = 0; i < 3; ++i) { l->p[i] = p[i]; l->dir[i] = dir[i]; }
}

/* ---- drawing ---- */

static uint32_t tex_of(int t) {
    if (t < 0 || t >= G2_TEX) return 0;
    if (g_tex_tried[t]) return g_tex[t];
    g_tex_tried[t] = 1;
    char path[1100];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/fx/tex-%03d.png", g_dir, t);
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return 0;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return 0;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        if (img.indexed) for (int i = 0; i < img.w * img.h; ++i) SDL_memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        else SDL_memcpy(rgba, img.pixels, (size_t)img.w * img.h * 4);
        g_tex[t] = acr_render_texture(rgba, img.w, img.h, 0);
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return g_tex[t];
}

#define G2_BATCH 3072
static acr_vtx g_v[G2_BATCH];
static int     g_nv, g_batch_tex = -2, g_batch_flags;

static void flush(void) {
    if (g_nv) acr_render_mesh(g_v, g_nv, g_batch_tex >= 0 ? tex_of(g_batch_tex) : 0, g_batch_flags);
    g_nv = 0;
}

static void vnorm(float v[3]) {
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}
static void vcross(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

/* Right, up and forward for a model at p: forward along dir, or at the eye. */
static void basis(int face, const float p[3], const float dir[3], const float eye[3], float R[3], float U[3], float F[3]) {
    const float l = dir ? sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]) : 0.0f;
    if (face == FACE_CAMERA || l < 1e-4f) {
        F[0] = eye[0] - p[0]; F[1] = eye[1] - p[1]; F[2] = eye[2] - p[2];
    } else {
        F[0] = dir[0]; F[1] = dir[1]; F[2] = dir[2];
    }
    vnorm(F);
    float up[3] = { 0, 1, 0 };
    if (fabsf(F[1]) > 0.98f) { up[0] = 1; up[1] = 0; }
    vcross(up, F, R);
    vnorm(R);
    vcross(F, R, U);
}

/* Effect `r` at `frame` of its life, at p along dir. */
static void draw_one(const g2rec *r, int frame, const float p[3], const float dir[3], const float eye[3]) {
    const int life = r->life > 1 ? r->life : 1;
    if (frame >= life) frame = life > 1 ? life - 1 : 0;
    const int m = r->model + fx_gen2_picture(r->count, frame, life);
    if (m < 0 || m >= G2_MODELS || !g_model[m].count) return;
    float col[4], s[3];
    for (int i = 0; i < 4; ++i) col[i] = fx_gen2_curve(r->col[0][i], r->col[1][i], r->col[2][i], r->ck[i], frame, life);
    for (int i = 0; i < 3; ++i) s[i] = fx_gen2_curve(r->scl[0][i], r->scl[1][i], r->scl[2][i], r->sk[i], frame, life) * G2_WORLD;
    if (col[3] <= 0.5f || (s[0] == 0 && s[1] == 0 && s[2] == 0)) return;
    float R[3], U[3], F[3];
    basis(g_model[m].face, p, dir, eye, R, U, F);
    const float roll = r->spin[2] * (float)frame, cr = cosf(roll), sr = sinf(roll);
    const int flags = ACR_MESH_PS1_TEXEL | ((r->draw & 0x08) ? ACR_MESH_ADD : ACR_MESH_SEMI);
    for (int i = 0; i < g_model[m].count; ++i) {
        const g2tri *t = &g_tri[g_model[m].first + i];
        if (t->tex != g_batch_tex || flags != g_batch_flags || g_nv + 3 > G2_BATCH) {
            flush();
            g_batch_tex = t->tex;
            g_batch_flags = flags;
        }
        for (int c = 0; c < 3; ++c) {
            const float x0 = t->p[c][0] * s[0], y0 = t->p[c][1] * s[1], z = t->p[c][2] * s[2];
            const float x = x0 * cr - y0 * sr, y = x0 * sr + y0 * cr;
            acr_vtx *v = &g_v[g_nv++];
            v->x = p[0] + R[0] * x + U[0] * y + F[0] * z;
            v->y = p[1] + R[1] * x + U[1] * y + F[1] * z;
            v->z = p[2] + R[2] * x + U[2] * y + F[2] * z;
            v->u = t->uv[c][0];
            v->v = t->uv[c][1];
            /* model colour 255 = 1.0, the effect's 128 = 1.0; the vertex
             * colour here is 128 = 1.0 (ACR_MESH_PS1_TEXEL) */
            uint8_t o[4];
            for (int k = 0; k < 4; ++k) {
                const float q = (float)t->c[c][k] * col[k] / (k < 3 ? 255.0f : 128.0f);
                o[k] = (uint8_t)(q > 255.0f ? 255.0f : q < 0 ? 0 : q);
            }
            v->r = o[0]; v->g = o[1]; v->b = o[2]; v->a = o[3];
        }
    }
}

void fx_gen2_draw(const float eye[3]) {
    if (!g_ready) { g_nshot = 0; return; }
    g_nv = 0;
    g_batch_tex = -2;
    for (int i = 0; i < g_nshot; ++i) {
        const g2live *l = &g_shot[i];
        const g2rec *r = rec(l->id);
        if (!r) continue;
        /* a shot's effect lives as long as the shot: looped over its own
         * life (flames), or held at its first frame (tracers, bolts) */
        const int frames = (int)(l->age_ms * (G2_FPS / 1000.0f));
        /* Types 10 and 11 are streaks (bullet tracers, laser bolts): their
         * models run along +z from the shot, so they are turned to trail
         * behind it; a rocket's body (type 13) is modelled behind its nose. */
        const float back[3] = { -l->dir[0], -l->dir[1], -l->dir[2] };
        const float *d = r->type == 10 || r->type == 11 ? back : l->dir;
        draw_one(r, r->life > 1 ? frames % r->life : 0, l->p, d, eye);
        const g2rec *sub = rec(r->sub);   /* a rocket's flame, a bolt's glow */
        if (sub && sub->life <= 1) draw_one(sub, 0, l->p, sub->type == 10 || sub->type == 11 ? back : l->dir, eye);
    }
    g_nshot = 0;
    for (int i = 0; i < G2_LIVE; ++i) {
        const g2live *l = &g_live[i];
        const g2rec *r = l->on ? rec(l->id) : NULL;
        if (!r) continue;
        const int frame = (int)(l->age_ms * (G2_FPS / 1000.0f));
        if (r->life > 1) draw_one(r, frame, l->p, l->dir, eye);
        else {
            /* a one-frame record spawned on its own (a hit): shown whole,
             * then gone, for a few frames */
            draw_one(r, 0, l->p, l->dir, eye);
        }
    }
    flush();
}

#endif /* FX_GEN2_PURE */
