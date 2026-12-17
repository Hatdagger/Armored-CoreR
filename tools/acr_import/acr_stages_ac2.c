/* [Gen2] Armored Core 2 arena stages (roadmap step 1). Format notes:
 * docs/research/gen2-stages.md; research script tools/gen2/stage.py. */
#include "../../src/gen2/acr_gen2_stage_names.h"   /* [Gen2] AC2's own stage names */
#include "acr_stages_ac2.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define st2_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define st2_mkdir(p) mkdir((p), 0755)
#endif

#include "acr_models_ac2.h"   /* ACR_AC2_SCALE */
#include "acr_models_moa.h"   /* acr_write_png8 */
#include "acr_deflate.h"       /* [Gen2] acr_write_png8_packed */

/* AC2 units -> Gen 1 world units (a model unit is a quarter of a world unit). */
#define WORLD (ACR_AC2_SCALE / 4.0f)
#define ST2_PATH 1300
#define MAX_NODES 4096
#define MAX_OBJECTS 1024
#define MAX_TEX 256
#define MAX_MESHES 64
/* Materials a visual file holds: the engine reads 16 a file (ACR_MTL_MAX),
 * the first file's first one being the untextured faces' "flat". */
#define TEX_PER_FILE 15
#define MAX_UNIT_MODELS 8   /* [Gen2] a mission map's own unit models (unit-K.obj) */
#define UNIT_MIN_MESHES 4   /* [Gen2] fewer: a prop (map 125's 3-mesh gate), not a unit */
/* An object this big (AC2 units, its box's half diagonal) is a sky dome or
 * cloud layer: drawn around the eye, as Gen 1 stages' skies are. */
#define SKY_RADIUS 8000.0f
/* The sky's size once scaled to fit inside the engine's far plane (40,000). */
#define SKY_FIT 30000.0f

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }
static float lef(const uint8_t *p) { uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return f; }

static void set_err(char *err, size_t n, const char *msg, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

static int make_dirs(const char *path) {
    char buf[ST2_PATH];
    const size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i)
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char saved = buf[i];
            buf[i] = '\0';
            if (st2_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    return 1;
}

/* ---- the file ---- */

/* A placement (header +0x210, 0x80 each): pos, rot (radians, x y z), scale,
 * each x y z 1; then the object id at +0x30. Node 0 is always empty. */
typedef struct node {
    float pos[3], rot[3], scl[3], R[9];
    uint32_t id;
    int obj;                  /* index into the objects, -1 none */
    int light_map, light_unit; /* light set offsets (A: the map's, B: probably the units'), -1 none */
    int fog;                   /* its fog (record +0x1c, + 0x10): u32 r, g, b, 128, 0, 0, then f32 a, b; -1 none */
} node;

/* An object: a part-style model, its collision block, then a tail block. */
typedef struct object {
    uint32_t model, size, coll;   /* offsets in the file (coll 0: none) */
    float radius;                 /* its box's half diagonal, AC2 units */
    uint32_t tris; int textured;   /* triangle count and whether any strip is textured */
} object;

typedef struct tex {
    uint64_t tex0;
    unsigned w, h;
    const uint8_t *pix, *pal;
    unsigned bpp, semi, used;
    int out;                      /* its number in the output (texture-NN.png), -1 unused */
} tex;

typedef struct stage2 {
    const uint8_t *d;
    size_t n;
    unsigned id;
    uint32_t nodes;
    node *node;
    object *obj;
    int objs;
    tex *tex;
    int texs;
} stage2;

/* R = Rz Ry Rx, as the part models' meshes (acr_models_ac2.c euler). */
static void euler(const float r[3], float R[9]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    R[0] = cz * cy; R[1] = cz * sy * sx - sz * cx; R[2] = cz * sy * cx + sz * sx;
    R[3] = sz * cy; R[4] = sz * sy * sx + cz * cx; R[5] = sz * sy * cx - cz * sx;
    R[6] = -sy;     R[7] = cy * sx;                R[8] = cy * cx;
}

static int is_model(const stage2 *s, size_t o, uint32_t limit) {
    if (o + 16 > s->n || o + 16 > limit) return 0;
    const uint32_t cnt = le32(s->d + o), size = le32(s->d + o + 4);
    return cnt > 0 && cnt < MAX_MESHES && le32(s->d + o + 8) == 0xFFFFFFFFu && le32(s->d + o + 12) == 0 &&
           size >= 0x40 && size < 0x200000 && o + size <= limit;
}

/* ---- strips ---- */

typedef struct tri {
    float p[3][3], n[3][3], uv[3][2], c[3][3];
    uint64_t tex0;            /* 0: untextured */
} tri;

/* Every triangle of a model, in its own space (AC2 units, y down), each
 * mesh at its place. Returns the count (all of them; at most `max` kept). */
static uint32_t model_tris_sel(const stage2 *s, const object *ob, int only, tri *out, uint32_t max);
static uint32_t model_tris(const stage2 *s, const object *ob, tri *out, uint32_t max) {
    return model_tris_sel(s, ob, -1, out, max);
}

/* As model_tris, only mesh `only` (-1: all). */
static uint32_t model_tris_sel(const stage2 *s, const object *ob, int only, tri *out, uint32_t max) {
    const uint8_t *m = s->d + ob->model;
    const uint32_t cnt = le32(m), size = ob->size;
    const size_t blocks = 16u + 16u * cnt;
    if (blocks + 0x50u * cnt > size) return 0;
    uint32_t count = 0;
    for (uint32_t k = 0; k < cnt; ++k) {
        if (only >= 0 && k != (uint32_t)only) continue;
        float at[3];
        for (int i = 0; i < 3; ++i) at[i] = lef(m + blocks + 0x50u * k + 4u * i);
        size_t o = le32(m + 16 + 16u * k + 4);
        size_t end = k + 1 < cnt ? le32(m + 16 + 16u * (k + 1) + 4) : size;
        if (end > size) end = size;
        uint64_t tex0 = 0;
        while (o + 4 <= end) {
            const uint32_t w = le32(m + o);
            const uint32_t cmd = (w >> 24) & 0x7F, addr = w & 0x3FF;
            const uint32_t num = ((w >> 16) & 0xFF) ? ((w >> 16) & 0xFF) : 256;
            if (cmd != 0x6C || o + 4 + 16u * num > size) { o += 4; continue; }
            const uint8_t *q = m + o + 4;
            if (addr == 256) {   /* GIF A+D: register 0x06 (TEX0_1) picks the strips' texture */
                for (uint32_t i = 1; i < num; ++i)
                    if (le64(q + 16u * i + 8) == 0x06) tex0 = le64(q + 16u * i);
                o += 4 + 16u * num;
                continue;
            }
            const uint64_t tag = le64(q);
            const uint32_t nloop = (uint32_t)(tag & 0x7FFF), prim = (uint32_t)(tag >> 47) & 0x7FF;
            if (num < 5 || !nloop || (num - 1) % nloop || (num - 1) / nloop < 4) { o += 4 + 16u * num; continue; }
            const uint32_t stride = (num - 1) / nloop, type = prim & 7;
            const uint64_t t0 = (prim & 0x10) ? tex0 : 0;    /* TME off: untextured */
            const uint8_t *v0 = q + 16;
            const uint32_t step = type == 3 ? 3 : 1;
            for (uint32_t i = 0; i + 2 < nloop; i += step) {
                uint32_t c3[3] = { i, i + 1, i + 2 };
                if (type == 5) { c3[0] = 0; }                       /* fan */
                else if (type == 4 && (i & 1)) { c3[0] = i + 1; c3[1] = i; }
                else if (type != 3 && type != 4) continue;          /* points / lines */
                tri t;
                memset(&t, 0, sizeof t);
                t.tex0 = t0;
                for (int c = 0; c < 3; ++c) {
                    const uint8_t *v = v0 + 16u * stride * c3[c];
                    for (int j = 0; j < 3; ++j) {
                        t.p[c][j] = lef(v + 4u * j) + at[j];
                        t.n[c][j] = lef(v + 16 + 4u * j);
                        t.c[c][j] = lef(v + 48 + 4u * j);
                    }
                    t.uv[c][0] = lef(v + 32);
                    t.uv[c][1] = lef(v + 36);
                }
                if (out && count < max) out[count] = t;
                ++count;
            }
            o += 4 + 16u * num;
        }
    }
    return count;
}

/* ---- light sets ----
 * 0x70 bytes (at a record's pointer + 0x10): three qwords whose columns are
 * the three lights' directions (toward the light, AC2 axes), three qwords of
 * light colours (one a light), the ambient colour. Lit colour = vertex
 * colour x (ambient + sum(colour x max(0, n . L))), 128 = the texel as is. */
typedef struct lightset { float L[3][3], C[3][3], amb[3]; } lightset;

static int read_light(const stage2 *s, int off, lightset *l) {
    if (off < 0 || (size_t)off + 0x70 > s->n) return 0;
    const uint8_t *p = s->d + off;
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 3; ++j) l->L[j][k] = lef(p + 16 * k + 4 * j);
    for (int j = 0; j < 3; ++j)
        for (int c = 0; c < 3; ++c) l->C[j][c] = lef(p + 48 + 16 * j + 4 * c);
    for (int c = 0; c < 3; ++c) l->amb[c] = lef(p + 96 + 4 * c);
    for (int k = 0; k < 3; ++k)
        for (int j = 0; j < 3; ++j)
            if (!isfinite(l->L[j][k]) || !isfinite(l->C[j][k]) || fabsf(l->C[j][k]) > 16) return 0;
    return 1;
}

static const lightset k_default_light = {
    { { 0.0f, -0.707f, -0.707f }, { 0, 0, 0 }, { 0, 0, 0 } },
    { { 1, 1, 1 }, { 0, 0, 0 }, { 0, 0, 0 } },
    { 0.35f, 0.35f, 0.35f },
};

static void light_vertex(const lightset *l, const float n[3], const float vc[3], float out[3]) {
    float in[3];
    for (int j = 0; j < 3; ++j) {
        const float d = n[0] * l->L[j][0] + n[1] * l->L[j][1] + n[2] * l->L[j][2];
        in[j] = d > 0 ? d : 0;
    }
    for (int c = 0; c < 3; ++c) {
        float v = l->amb[c];
        for (int j = 0; j < 3; ++j) v += l->C[j][c] * in[j];
        if (v < 0) v = 0;
        v *= vc[c];
        out[c] = v > 255 ? 255 : v;
    }
}

/* The per-node records (0x40 each): the node's bounding sphere, its fog
 * pointer at +0x1c, light set pointers at +0x20 (A) and +0x28 (B), then
 * 0 0 0 1.0. Found by that pattern; pointers + 0x10 = file offsets. */
static void find_lights(stage2 *s, uint32_t from, uint32_t to) {
    for (uint32_t i = 0; i < s->nodes; ++i) s->node[i].light_map = s->node[i].light_unit = s->node[i].fog = -1;
    if (s->nodes < 2) return;
    const uint32_t check = s->nodes - 1 < 3 ? s->nodes - 1 : 3;
    for (size_t base = from; base + 0x40u * s->nodes <= to && base + 0x40u * s->nodes <= s->n; base += 16) {
        int ok = 1;
        for (uint32_t j = 1; j <= check && ok; ++j) {
            const uint8_t *r = s->d + base + 0x40u * j;
            const uint32_t a = le32(r + 0x20), b = le32(r + 0x28);
            ok = a && b && !(a & 15) && !(b & 15) && a + 0x80u <= s->n && b + 0x80u <= s->n && !le32(r + 0x2C) &&
                 !le32(r + 0x30) && !le32(r + 0x34) && !le32(r + 0x38) && le32(r + 0x3C) == 0x3F800000u;
        }
        if (!ok) continue;
        for (uint32_t j = 1; j < s->nodes; ++j) {
            const uint8_t *r = s->d + base + 0x40u * j;
            const uint32_t a = le32(r + 0x20), b = le32(r + 0x28);
            if (a && a + 0x80u <= s->n) s->node[j].light_map = (int)(a + 0x10);
            if (b && b + 0x80u <= s->n) s->node[j].light_unit = (int)(b + 0x10);
            const uint32_t fg = le32(r + 0x1C);
            if (fg && !(fg & 15) && fg + 0x30u <= s->n) s->node[j].fog = (int)(fg + 0x10);
        }
        return;
    }
}

/* ---- textures (the directory at header +8: u32 size, u32 count, offsets at +0x10, 16 apart) ---- */

static void read_textures(stage2 *s, uint32_t dir) {
    s->texs = 0;
    if ((size_t)dir + 16 > s->n) return;
    const uint32_t count = le32(s->d + dir + 4);
    for (uint32_t k = 0; k < count && s->texs < MAX_TEX; ++k) {
        if ((size_t)dir + 0x10 + 16u * k + 4 > s->n) break;
        const size_t o = (size_t)dir + le32(s->d + dir + 0x10 + 16u * k);
        if (o + 0x20 > s->n) continue;
        const uint8_t *h = s->d + o;
        const uint32_t tot = le32(h), pix = le32(h + 4);
        if (le32(h + 12) || !pix || (pix & (pix - 1)) || !(pix < tot && tot <= pix + 0x1000)) continue;
        const uint64_t t0 = le64(h + 16);
        const unsigned psm = (unsigned)(t0 >> 20) & 0x3F;
        const unsigned w = 1u << ((t0 >> 26) & 0xF), hh = 1u << ((t0 >> 30) & 0xF);
        if (psm != 0x13 && psm != 0x14) continue;
        const unsigned bpp = psm == 0x13 ? 8 : 4;
        const size_t pal_bytes = bpp == 8 ? 1024 : 64;
        if ((size_t)w * hh * bpp / 8 != pix || o + 0x20 + pix + pal_bytes > s->n) continue;
        tex *t = &s->tex[s->texs++];
        memset(t, 0, sizeof *t);
        t->tex0 = t0; t->w = w; t->h = hh; t->bpp = bpp;
        t->pix = h + 0x20; t->pal = h + 0x20 + pix;
        t->out = -1;
        /* See-through when some alpha is neither 0 nor full (glows, glass):
         * drawn 50/50 by the engine; 0 / full only is a cut-out. */
        for (unsigned i = 0; i < (bpp == 8 ? 256u : 16u); ++i) {
            const unsigned a = t->pal[4 * i + 3];
            if (a > 0 && a < 0x80) t->semi = 1;
        }
    }
}

static int tex_of(const stage2 *s, uint64_t tex0) {
    if (!tex0) return -1;
    for (int i = 0; i < s->texs; ++i) if (s->tex[i].tex0 == tex0) return i;
    return -1;
}

static int write_tex(const char *path, const tex *t) {
    uint8_t rgb[256 * 3], alpha[256];
    memset(rgb, 0, sizeof rgb);
    memset(alpha, 255, sizeof alpha);
    const unsigned colours = t->bpp == 8 ? 256u : 16u;
    for (unsigned i = 0; i < colours; ++i) {
        /* 8-bit palettes: the PS2's CSM1 row swap (index bits 3 and 4) */
        const unsigned src = t->bpp == 8 ? ((i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)) : i;
        memcpy(rgb + 3 * i, t->pal + 4 * src, 3);
        const unsigned a = t->pal[4 * src + 3] * 2u;
        alpha[i] = (uint8_t)(a > 255 ? 255 : a);
    }
    uint8_t *idx = malloc((size_t)t->w * t->h);
    if (!idx) return 0;
    for (size_t i = 0; i < (size_t)t->w * t->h; ++i)
        idx[i] = t->bpp == 8 ? t->pix[i] : (uint8_t)((i & 1) ? t->pix[i / 2] >> 4 : t->pix[i / 2] & 0x0F);
    const int ok = acr_write_png8_packed(path, t->w, t->h, idx, rgb, alpha);
    free(idx);
    return ok;
}

/* ---- output ---- */

/* AC2 world (y down) -> the import's OBJ space: x = -(game x), y up, z = game z. */
static void to_obj(const float a[3], float k, float o[3]) {
    o[0] = -a[0] * WORLD * k;
    o[1] = -a[1] * WORLD * k;
    o[2] = a[2] * WORLD * k;
}

static void place(const node *nd, const float v[3], float out[3]) {
    const float s[3] = { v[0] * nd->scl[0], v[1] * nd->scl[1], v[2] * nd->scl[2] };
    for (int i = 0; i < 3; ++i) out[i] = nd->R[3 * i] * s[0] + nd->R[3 * i + 1] * s[1] + nd->R[3 * i + 2] * s[2] + nd->pos[i];
}

static void turn(const node *nd, const float v[3], float out[3]) {
    float len = 0;
    for (int i = 0; i < 3; ++i) {
        out[i] = nd->R[3 * i] * v[0] + nd->R[3 * i + 1] * v[1] + nd->R[3 * i + 2] * v[2];
        len += out[i] * out[i];
    }
    len = sqrtf(len);
    if (len > 1e-6f) for (int i = 0; i < 3; ++i) out[i] /= len;
}

static int is_sky(const stage2 *s, const node *nd) {
    if (nd->obj < 0) return 0;
    float sc = fabsf(nd->scl[0]);
    if (fabsf(nd->scl[1]) > sc) sc = fabsf(nd->scl[1]);
    if (fabsf(nd->scl[2]) > sc) sc = fabsf(nd->scl[2]);
    return s->obj[nd->obj].radius * sc >= SKY_RADIUS;
}

static int drawn(const stage2 *s, const node *nd) {
    if (nd->obj < 0 || !nd->id) return 0;
    if (nd->scl[0] == 0 && nd->scl[1] == 0 && nd->scl[2] == 0) return 0;
    const object *ob = &s->obj[nd->obj];
    return !(ob->tris <= 1 && !ob->textured);     /* one untextured triangle: a locator */
}

typedef struct vis_out {
    FILE *f;
    uint32_t v, faces;
    char cur[16];
} vis_out;

/* One triangle: its own three points, each with the colour the stage's
 * light gives it, then its texture corners. */
static void put_tri(vis_out *o, const float p[3][3], const float col[3][3], const float uv[3][2], const char *mtl) {
    if (strcmp(o->cur, mtl)) { fprintf(o->f, "usemtl %s\n", mtl); snprintf(o->cur, sizeof o->cur, "%s", mtl); }
    for (int c = 0; c < 3; ++c)
        fprintf(o->f, "v %.2f %.2f %.2f %.4f %.4f %.4f\n", p[c][0], p[c][1], p[c][2], col[c][0] / 255.0f, col[c][1] / 255.0f,
                col[c][2] / 255.0f);
    for (int c = 0; c < 3; ++c) fprintf(o->f, "vt %.5f %.5f\n", uv[c][0], 1.0f - uv[c][1]);
    fprintf(o->f, "f %u/%u %u/%u %u/%u\n", o->v + 1, o->v + 1, o->v + 2, o->v + 2, o->v + 3, o->v + 3);
    o->v += 3;
    ++o->faces;
}

/* The faces of node `nd` whose texture goes in file `file` (sky, file -1:
 * the sky file, scaled by k, in its own colours). Flat objects (decals) are lifted a little off what
 * they lie on. */
static void put_node(const stage2 *s, const node *nd, tri *t, uint32_t nt, int file, float k, vis_out *o) {
    lightset ls;
    if (!read_light(s, nd->light_map, &ls)) ls = k_default_light;
    const object *ob = &s->obj[nd->obj];
    /* decals: an object with no thickness, raised 0.05 (a world unit) */
    float lo = 1e30f, hi = -1e30f;
    for (uint32_t i = 0; i < nt; ++i) for (int c = 0; c < 3; ++c) { lo = fminf(lo, t[i].p[c][1]); hi = fmaxf(hi, t[i].p[c][1]); }
    const float lift = nt && hi - lo < 0.01f && ob->radius < 200.0f ? -0.05f : 0.0f;
    for (uint32_t i = 0; i < nt; ++i) {
        const int ti = tex_of(s, t[i].tex0);
        const int want = ti < 0 ? 0 : s->tex[ti].out / TEX_PER_FILE;
        if (file >= 0 && want != file) continue;
        char mtl[16];
        if (ti < 0) snprintf(mtl, sizeof mtl, "flat");
        else snprintf(mtl, sizeof mtl, "t%02d%s", s->tex[ti].out, s->tex[ti].semi ? "-semi" : "");
        float p[3][3], col[3][3], w[3], n[3];
        float nsum[3] = { 0, 0, 0 };
        for (int c = 0; c < 3; ++c) {
            float v[3] = { t[i].p[c][0], t[i].p[c][1] + lift, t[i].p[c][2] };
            place(nd, v, w);
            to_obj(w, k, p[c]);
            turn(nd, t[i].n[c], n);
            if (file < 0) memcpy(col[c], t[i].c[c], sizeof col[c]);   /* the sky: its own colours, unlit */
            else light_vertex(&ls, n, t[i].c[c], col[c]);
            nsum[0] -= n[0]; nsum[1] -= n[1]; nsum[2] += n[2];     /* the normal in OBJ space */
        }
        /* Wound to face the way its normals point (counter-clockwise from the front). */
        const float a[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
        const float b[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
        const float cr[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        const float area = cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2];
        if (area < 1e-6f) continue;                                 /* strip joins */
        float uv[3][2];
        memcpy(uv, t[i].uv, sizeof uv);
        if (cr[0] * nsum[0] + cr[1] * nsum[1] + cr[2] * nsum[2] < 0) {
            float tp[3], tc[3], tu[2];
            memcpy(tp, p[1], sizeof tp); memcpy(p[1], p[2], sizeof tp); memcpy(p[2], tp, sizeof tp);
            memcpy(tc, col[1], sizeof tc); memcpy(col[1], col[2], sizeof tc); memcpy(col[2], tc, sizeof tc);
            memcpy(tu, uv[1], sizeof tu); memcpy(uv[1], uv[2], sizeof tu); memcpy(uv[2], tu, sizeof tu);
        }
        put_tri(o, (const float (*)[3])p, (const float (*)[3])col, (const float (*)[2])uv, mtl);
    }
}

static int write_mtl(const char *path, const stage2 *s, int file, int sky, const uint8_t *used_sky) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 stage %u: texture-NN.png from the stage's own textures.\n", s->id);
    if (file == 0 || sky) fprintf(f, "newmtl flat\nKd 0.5020 0.5020 0.5020\n");
    for (int i = 0; i < s->texs; ++i) {
        const tex *t = &s->tex[i];
        if (t->out < 0) continue;
        if (sky ? !used_sky[i] : t->out / TEX_PER_FILE != file) continue;
        fprintf(f, "newmtl t%02d%s\nmap_Kd texture-%02d.png\n", t->out, t->semi ? "-semi" : "", t->out);
        if (t->semi) fprintf(f, "d 0.5\n");
    }
    return fclose(f) == 0;
}

int acr_ac2_stage_export(const uint8_t *data, size_t bytes, unsigned file_id, const char *dir,
                         acr_ac2_stage_info *info, char *err, size_t err_size) {
    acr_ac2_stage_info dummy;
    if (!info) info = &dummy;
    memset(info, 0, sizeof *info);
    if (!data || bytes < 0x400) { set_err(err, err_size, "Armored Core 2 stage file too short", NULL); return 0; }
    stage2 s;
    memset(&s, 0, sizeof s);
    s.d = data;
    s.id = file_id;
    s.n = bytes;
    const uint32_t total = le32(data), tdir = le32(data + 8), nodes = le32(data + 0x10);
    if (total > 0x400 && total < s.n) s.n = total;
    if (le32(data + 0x18) != 0xFF0000u || !nodes || nodes > MAX_NODES || 0x210u + 0x80u * nodes > s.n || tdir >= s.n) {
        set_err(err, err_size, "not an Armored Core 2 stage file", NULL);
        return 0;
    }
    s.nodes = nodes;
    s.node = calloc(nodes, sizeof *s.node);
    s.obj = calloc(MAX_OBJECTS, sizeof *s.obj);
    s.tex = calloc(MAX_TEX, sizeof *s.tex);
    tri *t = malloc(sizeof *t * 65536);
    if (!s.node || !s.obj || !s.tex || !t) {
        free(s.node); free(s.obj); free(s.tex); free(t);
        set_err(err, err_size, "out of memory", NULL);
        return 0;
    }
    int ok = 1;
    char path[ST2_PATH];

    /* Nodes. */
    for (uint32_t i = 0; i < nodes; ++i) {
        const uint8_t *r = data + 0x210 + 0x80u * i;
        node *nd = &s.node[i];
        for (int k = 0; k < 3; ++k) {
            nd->pos[k] = lef(r + 4 * k);
            nd->rot[k] = lef(r + 16 + 4 * k);
            nd->scl[k] = lef(r + 32 + 4 * k);
            if (!isfinite(nd->pos[k])) nd->pos[k] = 0;
            if (!isfinite(nd->rot[k])) nd->rot[k] = 0;
            if (!isfinite(nd->scl[k])) nd->scl[k] = 0;
        }
        nd->id = le32(r + 0x30);
        nd->obj = -1;
        euler(nd->rot, nd->R);
    }

    /* Objects: from the first model after the nodes, one after another. */
    const uint32_t table_end = 0x210u + 0x80u * nodes;
    size_t o = table_end;
    while (o + 16 <= tdir && !is_model(&s, o, tdir)) o += 16;
    const uint32_t first_obj = (uint32_t)o;
    while (o + 16 <= tdir && s.objs < MAX_OBJECTS && is_model(&s, o, tdir)) {
        object *ob = &s.obj[s.objs++];
        ob->model = (uint32_t)o;
        ob->size = le32(data + o + 4);
        size_t e = o + ob->size;
        if (e + 24 <= tdir && le32(data + e + 4) == 0x20 && le32(data + e) < 10000) {
            const uint32_t vo = le32(data + e + 8), vn = le32(data + e + 12) & 0xFFFF;
            const uint32_t no = le32(data + e + 16), nn = le32(data + e + 20) & 0xFFFF;
            const size_t ce = e + (vo + 16u * vn > no + 16u * nn ? vo + 16u * vn : no + 16u * nn);
            if (ce <= tdir) { ob->coll = (uint32_t)e; e = ce; }
        }
        if (e + 8 <= tdir && le32(data + e + 4) == ob->size && le32(data + e) > 0 && le32(data + e) < 0x100000)
            e += le32(data + e);                                    /* the tail block */
        while (e + 16 <= tdir && !le32(data + e) && !le32(data + e + 4) && !le32(data + e + 8) && !le32(data + e + 12)) e += 16;
        /* its size and whether it is drawn */
        const uint32_t nt = model_tris(&s, ob, t, 65536);
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (uint32_t i = 0; i < nt && i < 65536; ++i) {
            if (t[i].tex0) ob->textured = 1;
            for (int c = 0; c < 3; ++c)
                for (int k = 0; k < 3; ++k) { lo[k] = fminf(lo[k], t[i].p[c][k]); hi[k] = fmaxf(hi[k], t[i].p[c][k]); }
        }
        ob->tris = nt;
        if (nt) ob->radius = 0.5f * sqrtf((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) +
                                          (hi[2] - lo[2]) * (hi[2] - lo[2]));
        o = e;
    }
    if (!s.objs) { ok = 0; set_err(err, err_size, "no models in the Armored Core 2 stage file", NULL); }

    /* [Gen2] 2026-12-17: a mission map's own units (MTs, helicopters, an AC):
     * models of 4+ meshes stored after the stage's objects, each followed by
     * its motion block (u32 node count, then 0x0011C200, 0x52, 0x00F6CACD ...),
     * before the texture directory. Arena stages have none. They take object
     * slots after the stage's (no node places them). */
    const int stage_objs = s.objs;
    int unit_obj[MAX_UNIT_MODELS], units = 0;
    for (size_t u = o; ok && u + 16 <= tdir && units < MAX_UNIT_MODELS && s.objs < MAX_OBJECTS; u += 16) {
        if (!is_model(&s, u, tdir) || le32(data + u) < UNIT_MIN_MESHES) continue;
        object *ob = &s.obj[s.objs];
        memset(ob, 0, sizeof *ob);
        ob->model = (uint32_t)u;
        ob->size = le32(data + u + 4);
        ob->tris = model_tris(&s, ob, t, 65536);
        if (ob->tris < 16) continue;                               /* not a body */
        unit_obj[units++] = s.objs++;
        u += ob->size - 16;
    }
    info->unit_models = (uint32_t)units;

    /* Object k = the k-th distinct node id (not 0) in the order the nodes
     * first use them; a stage can hold one more object, never placed. */
    if (ok) {
        int next = 0;
        for (uint32_t i = 1; i < nodes; ++i) {
            node *nd = &s.node[i];
            if (!nd->id) continue;
            int found = -1;
            for (uint32_t j = 1; j < i && found < 0; ++j) if (s.node[j].id == nd->id) found = s.node[j].obj;
            if (found < 0 && next < stage_objs) found = next++;
            nd->obj = found;
        }
        /* [Gen2] a unit model stored among the stage's objects (maps 137, 108):
         * one of 4+ meshes no node places. */
        for (int k = 0; k < stage_objs && units < MAX_UNIT_MODELS; ++k) {
            if (le32(data + s.obj[k].model) < UNIT_MIN_MESHES || s.obj[k].tris < 16) continue;
            int placed = 0;
            for (uint32_t i = 1; i < nodes && !placed; ++i) placed = s.node[i].obj == k && s.node[i].id;
            if (!placed) unit_obj[units++] = k;
        }
        info->unit_models = (uint32_t)units;
        find_lights(&s, table_end, first_obj);
        read_textures(&s, tdir);
        info->nodes = nodes; info->objects = (uint32_t)stage_objs; info->textures = (uint32_t)s.texs;
    }

    /* Textures the drawn faces use, numbered in that order; the sky's too. */
    static uint8_t used_sky[MAX_TEX];
    memset(used_sky, 0, sizeof used_sky);
    int outs = 0;
    float sky_reach = 0;
    if (ok) {
        if (!make_dirs(dir)) { ok = 0; set_err(err, err_size, "cannot make", dir); }
        for (uint32_t i = 1; ok && i < nodes; ++i) {
            const node *nd = &s.node[i];
            if (!drawn(&s, nd)) continue;
            const int sky = is_sky(&s, nd);
            if (sky) {
                float sc = fmaxf(fabsf(nd->scl[0]), fmaxf(fabsf(nd->scl[1]), fabsf(nd->scl[2])));
                const float r = sqrtf(nd->pos[0] * nd->pos[0] + nd->pos[1] * nd->pos[1] + nd->pos[2] * nd->pos[2]) +
                                s.obj[nd->obj].radius * sc;
                if (r > sky_reach) sky_reach = r;
            }
            const uint32_t nt = model_tris(&s, &s.obj[nd->obj], t, 65536);
            for (uint32_t k = 0; k < nt && k < 65536; ++k) {
                const int ti = tex_of(&s, t[k].tex0);
                if (ti < 0) continue;
                if (s.tex[ti].out < 0) s.tex[ti].out = outs++;
                if (sky) used_sky[ti] = 1;
            }
        }
        for (int u = 0; ok && u < units; ++u) {   /* [Gen2] the map's own units */
            const uint32_t nt = model_tris(&s, &s.obj[unit_obj[u]], t, 65536);
            for (uint32_t k = 0; k < nt && k < 65536; ++k) {
                const int ti = tex_of(&s, t[k].tex0);
                if (ti >= 0 && s.tex[ti].out < 0) s.tex[ti].out = outs++;
            }
        }
        for (int i = 0; ok && i < s.texs; ++i) {
            if (s.tex[i].out < 0) continue;
            snprintf(path, sizeof path, "%s/texture-%02d.png", dir, s.tex[i].out);
            if (!write_tex(path, &s.tex[i])) { ok = 0; set_err(err, err_size, "cannot write", path); }
        }
    }

    /* visual.obj (textures 0-14 and the untextured faces), visual-1.obj
     * (15-29)... : the engine reads 16 materials a file. */
    const int files = outs ? (outs + TEX_PER_FILE - 1) / TEX_PER_FILE : 1;
    for (int file = 0; ok && file < files; ++file) {
        char base[32];
        if (file) snprintf(base, sizeof base, "visual-%d", file);
        else snprintf(base, sizeof base, "visual");
        snprintf(path, sizeof path, "%s/%s.mtl", dir, base);
        if (!write_mtl(path, &s, file, 0, used_sky)) { ok = 0; set_err(err, err_size, "cannot write", path); break; }
        snprintf(path, sizeof path, "%s/%s.obj", dir, base);
        vis_out vo;
        memset(&vo, 0, sizeof vo);
        if (!(vo.f = fopen(path, "w"))) { ok = 0; set_err(err, err_size, "cannot write", path); break; }
        fprintf(vo.f, "# Armored Core 2 arena stage (AC2DATA.BIN file %u), its models placed by the\n"
                      "# stage's nodes (file +0x210). Engine world: x = -(game x), y up = -(game y),\n"
                      "# z = game z; world units (%.4f a unit of AC2's). Each face has its own points,\n"
                      "# coloured as the stage's light sets light it (r g b x 255, 128 = the texel as is).\n"
                      "mtllib %s.mtl\n", s.id, (double)WORLD, base);
        for (uint32_t i = 1; i < nodes; ++i) {
            const node *nd = &s.node[i];
            if (!drawn(&s, nd) || is_sky(&s, nd)) continue;
            const uint32_t nt = model_tris(&s, &s.obj[nd->obj], t, 65536);
            fprintf(vo.f, "o node%u-object%d\n", (unsigned)i, nd->obj);
            put_node(&s, nd, t, nt < 65536 ? nt : 65536, file, 1.0f, &vo);
        }
        info->faces += vo.faces;
        if (fclose(vo.f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
    }
    for (int file = files; ok && file < files + 8; ++file) {   /* an older import's extra files */
        snprintf(path, sizeof path, "%s/visual-%d.obj", dir, file);
        remove(path);
    }

    /* sky.obj: the domes and cloud layers, scaled to fit the far plane. */
    if (ok) {
        snprintf(path, sizeof path, "%s/sky.obj", dir);
        remove(path);
        if (sky_reach > 0) {
            const float k = SKY_FIT / (sky_reach * WORLD);
            snprintf(path, sizeof path, "%s/sky.mtl", dir);
            if (!write_mtl(path, &s, 0, 1, used_sky)) { ok = 0; set_err(err, err_size, "cannot write", path); }
            snprintf(path, sizeof path, "%s/sky.obj", dir);
            vis_out vo;
            memset(&vo, 0, sizeof vo);
            if (ok && !(vo.f = fopen(path, "w"))) { ok = 0; set_err(err, err_size, "cannot write", path); }
            if (ok) {
                fprintf(vo.f, "# Armored Core 2 stage %u: its sky domes and cloud layers, around the origin,\n"
                              "# scaled by %.6f to fit the engine's far plane (drawn around the eye).\n"
                              "mtllib sky.mtl\n", s.id, (double)k);
                for (uint32_t i = 1; i < nodes; ++i) {
                    const node *nd = &s.node[i];
                    if (!drawn(&s, nd) || !is_sky(&s, nd)) continue;
                    const uint32_t nt = model_tris(&s, &s.obj[nd->obj], t, 65536);
                    fprintf(vo.f, "o node%u-object%d\n", (unsigned)i, nd->obj);
                    put_node(&s, nd, t, nt < 65536 ? nt : 65536, -1, k, &vo);
                }
                info->sky_faces = vo.faces;
                if (fclose(vo.f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
            }
        }
    }

    /* [Gen2] unit-K.obj: the map's own unit models (K: those after the objects, then unplaced ones among them),
     * around their own origin (feet at y 0 as stored), at the stage's scale,
     * in their stored colours; their textures are the stage's texture-NN.png.
     * Older imports' extra files go. */
    for (int u = 0; ok && u < MAX_UNIT_MODELS; ++u) {
        char base[32];
        snprintf(base, sizeof base, "unit-%d", u);
        if (u >= units) {
            snprintf(path, sizeof path, "%s/%s.obj", dir, base); remove(path);
            snprintf(path, sizeof path, "%s/%s.mtl", dir, base); remove(path);
            continue;
        }
        const object *ob = &s.obj[unit_obj[u]];
        const uint32_t nt = model_tris(&s, ob, t, 65536);
        static uint8_t used[MAX_TEX];
        memset(used, 0, sizeof used);
        for (uint32_t k = 0; k < nt && k < 65536; ++k) { const int ti = tex_of(&s, t[k].tex0); if (ti >= 0) used[ti] = 1; }
        snprintf(path, sizeof path, "%s/%s.mtl", dir, base);
        if (!write_mtl(path, &s, 0, 1, used)) { ok = 0; set_err(err, err_size, "cannot write", path); break; }
        snprintf(path, sizeof path, "%s/%s.obj", dir, base);
        vis_out vo;
        memset(&vo, 0, sizeof vo);
        if (!(vo.f = fopen(path, "w"))) { ok = 0; set_err(err, err_size, "cannot write", path); break; }
        fprintf(vo.f, "# Armored Core 2 mission map %u: its own unit model %d (%u meshes, file +0x%X), at rest,\n"
                      "# around its own origin. Engine axes and world units as visual.obj.\n"
                      "mtllib %s.mtl\no %s\n", s.id, u, (unsigned)le32(data + ob->model), (unsigned)ob->model, base, base);
        node id0;
        memset(&id0, 0, sizeof id0);
        id0.scl[0] = id0.scl[1] = id0.scl[2] = 1.0f;
        id0.R[0] = id0.R[4] = id0.R[8] = 1.0f;
        id0.obj = unit_obj[u];
        id0.light_map = id0.light_unit = id0.fog = -1;
        put_node(&s, &id0, t, nt < 65536 ? nt : 65536, -1, 1.0f, &vo);
        if (fclose(vo.f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
    }

    /* collision.obj: each object's collision polygons, placed by its nodes,
     * corners put in order round the edge. Polygons of five or six corners are cut into a fan of triangles; each
     * is wound to face the way the game's normal for it points. */
    if (ok) {
        snprintf(path, sizeof path, "%s/collision.obj", dir);
        FILE *f = fopen(path, "w");
        if (!f) { ok = 0; set_err(err, err_size, "cannot write", path); }
        uint32_t base = 1, polys = 0;
        if (f) {
            fprintf(f, "# Armored Core 2 arena stage (AC2DATA.BIN file %u) collision: every object's\n"
                       "# collision block placed by the stage's nodes. Engine world: x = -(game x),\n"
                       "# y up = -(game y), z = game z; world units.\n", s.id);
            for (uint32_t i = 1; i < nodes; ++i) {
                const node *nd = &s.node[i];
                if (nd->obj < 0 || !nd->id || is_sky(&s, nd)) continue;
                if (nd->scl[0] == 0 && nd->scl[1] == 0 && nd->scl[2] == 0) continue;
                const object *ob = &s.obj[nd->obj];
                if (!ob->coll) continue;
                const uint8_t *c = data + ob->coll;
                const uint32_t np = le32(c), vo = le32(c + 8), vn = le32(c + 12) & 0xFFFF;
                const uint32_t no = le32(c + 16), nn = le32(c + 20) & 0xFFFF;
                fprintf(f, "o area%u-model%d\n", (unsigned)i, nd->obj);
                for (uint32_t v = 0; v < vn; ++v) {
                    float a[3], w[3], q[3];
                    for (int k = 0; k < 3; ++k) a[k] = lef(c + vo + 16u * v + 4u * k);
                    place(nd, a, w);
                    to_obj(w, 1.0f, q);
                    fprintf(f, "v %.2f %.2f %.2f\n", q[0], q[1], q[2]);
                }
                char last_class[32] = "";
                size_t pr = 0x20;
                for (uint32_t p = 0; p < np; ++p) {
                    if (ob->coll + pr + 0x20 > tdir) break;
                    const uint32_t corners = le32(c + pr) & 0xFFFF;
                    if (corners < 3 || corners > 16 || ob->coll + pr + 0x20 + 16u * corners > tdir) break;
                    uint32_t vi[16], ni = 0;
                    int bad = 0;
                    for (uint32_t k = 0; k < corners; ++k) {
                        vi[k] = le32(c + pr + 0x20 + 16u * k);
                        if (vi[k] >= vn) bad = 1;
                        if (!k) ni = le32(c + pr + 0x20 + 4);
                    }
                    /* The game's class for it, from its first corner's words +8 / +0xa / +0xc
                     * (docs/research/gen2-stages.md, "Collision classes"). */
                    char cls[32];
                    {
                        const uint8_t *k0 = c + pr + 0x20;
                        const int wall = (k0[8] | k0[9] << 8) == 0xFF, floor = (k0[10] | k0[11] << 8) == 0xFF;
                        const unsigned surf = k0[12] | k0[13] << 8;
                        if (floor && (surf & 1)) snprintf(cls, sizeof cls, "ac2-water%s-t%u", wall ? "-wall" : "", surf & 0xFF);
                        else if (floor) snprintf(cls, sizeof cls, "ac2-floor%s-t%u", wall ? "-wall" : "", surf & 0xFF);
                        else snprintf(cls, sizeof cls, "ac2-%s", wall ? "wall" : "none");
                    }
                    pr += 0x20 + 16u * corners;
                    if (bad) continue;
                    if (strcmp(cls, last_class)) {
                        fprintf(f, "g %s\n", cls);
                        memcpy(last_class, cls, sizeof cls);
                    }
                    {   /* The disc lists the corners in strip order (0 1 3 2 round a
                         * quad): round the edge it's 0 2 4 ... then ... 5 3 1. */
                        uint32_t lp[16], m = 0;
                        for (uint32_t k = 0; k < corners; k += 2) lp[m++] = vi[k];
                        for (uint32_t k = (corners - 1) | 1u; k >= 1 && k < corners + 1; k -= 2)
                            if (k < corners) lp[m++] = vi[k];
                        memcpy(vi, lp, sizeof(uint32_t) * corners);
                    }
                    /* The game's normal for it, in OBJ space; the corners' own winding there. */
                    float gn[3] = { 0, 0, 0 }, on[3] = { 0, 0, 0 };
                    if (ni < nn) {
                        float a[3], w[3];
                        for (int k = 0; k < 3; ++k) a[k] = lef(c + no + 16u * ni + 4u * k);
                        turn(nd, a, w);
                        gn[0] = -w[0]; gn[1] = -w[1]; gn[2] = w[2];
                    }
                    float P[16][3];
                    for (uint32_t k = 0; k < corners; ++k) {
                        float a[3], w[3];
                        for (int j = 0; j < 3; ++j) a[j] = lef(c + vo + 16u * vi[k] + 4u * j);
                        place(nd, a, w);
                        to_obj(w, 1.0f, P[k]);
                    }
                    for (uint32_t k = 0; k < corners; ++k) {   /* Newell */
                        const float *a = P[k], *b = P[(k + 1) % corners];
                        on[0] += (a[1] - b[1]) * (a[2] + b[2]);
                        on[1] += (a[2] - b[2]) * (a[0] + b[0]);
                        on[2] += (a[0] - b[0]) * (a[1] + b[1]);
                    }
                    const int flip = gn[0] * on[0] + gn[1] * on[1] + gn[2] * on[2] < 0;
                    uint32_t ord[16];
                    for (uint32_t k = 0; k < corners; ++k) ord[k] = flip ? vi[corners - 1 - k] : vi[k];
                    if (corners <= 4) {
                        fprintf(f, "f");
                        for (uint32_t k = 0; k < corners; ++k) fprintf(f, " %u", base + ord[k]);
                        fprintf(f, "\n");
                        ++polys;
                    } else
                        for (uint32_t k = 1; k + 1 < corners; ++k) {
                            fprintf(f, "f %u %u %u\n", base + ord[0], base + ord[k], base + ord[k + 1]);
                            ++polys;
                        }
                }
                base += vn;
            }
            info->collision_polygons = polys;
            if (fclose(f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
        }
    }

    /* stage.toml: the two start points and the out-of-area boxes (header +0x180). */
    if (ok) {
        float b[4][3], st[2][3], yaw[2];
        for (int i = 0; i < 4; ++i) for (int k = 0; k < 3; ++k) b[i][k] = lef(data + 0x180 + 16 * i + 4 * k);
        for (int i = 0; i < 2; ++i) for (int k = 0; k < 3; ++k) st[i][k] = lef(data + 0x1C0 + 16 * i + 4 * k);
        yaw[0] = lef(data + 0x1E0);
        yaw[1] = lef(data + 0x1E4);
        snprintf(path, sizeof path, "%s/stage.toml", dir);
        FILE *f = fopen(path, "w");
        if (!f) { ok = 0; set_err(err, err_size, "cannot write", path); }
        else {
            const unsigned arena = file_id >= ACR_AC2_ARENA_FIRST && file_id < ACR_AC2_ARENA_FIRST + ACR_AC2_ARENA_COUNT
                                       ? file_id - ACR_AC2_ARENA_FIRST + 1 : 0;
            fprintf(f, "# Armored Core 2 arena stage (AC2DATA.BIN file %u). Engine world units\n"
                       "# (%.4f a unit of AC2's); y is down as in the game, x mirrored (x = -(game x)).\n",
                    file_id, (double)WORLD);
            /* [Gen2] B4: the VS mode's: 176-183 the arenas again (their bounds),
             * 170-175 six mission maps (VS MAP 1-6) */
            const unsigned vs = file_id >= ACR_AC2_VS_FIRST && file_id < ACR_AC2_VS_FIRST + ACR_AC2_VS_COUNT
                                    ? file_id - ACR_AC2_VS_FIRST + 1 : 0;
            /* AC2's own names (src/gen2/acr_gen2_stage_names.h); the old numbered ones otherwise */
            const char *own = acr_gen2_stage_name(file_id);
            if (own) fprintf(f, "id = %u\nname = \"%s\"\nkind = \"%s\"\ngeneration = 2\n", file_id, own, vs ? "versus" : "arena");
            else if (vs > 6) fprintf(f, "id = %u\nname = \"AC2 VS ARENA %u\"\nkind = \"versus\"\ngeneration = 2\n", file_id, vs - 6);
            else if (vs) fprintf(f, "id = %u\nname = \"AC2 VS MAP %u\"\nkind = \"versus\"\ngeneration = 2\n", file_id, vs);
            else fprintf(f, "id = %u\nname = \"AC2 ARENA %u\"\nkind = \"arena\"\ngeneration = 2\n", file_id, arena);
            fprintf(f, "visual_faces = %u\nsky_faces = %u\ncollision_polygons = %u\nnodes = %u\nobjects = %u\n",
                    info->faces, info->sky_faces, info->collision_polygons, nodes, (unsigned)s.objs);
            /* Starts: x, y, z, facing (4,096 a turn). AC2's yaw t faces
             * (-sin t, -cos t) in x, z; the import's facing f faces
             * (sin f, cos f) in its mirrored x: f = half a turn - t. */
            for (int i = 0; i < 2; ++i) {
                long f4 = lroundf(2048.0f - yaw[i] * (4096.0f / 6.2831853f));
                f4 = ((f4 % 4096) + 4096) % 4096;
                fprintf(f, "start_%d = [%ld, %ld, %ld, %ld]\n", i + 1, lroundf(-st[i][0] * WORLD), lroundf(st[i][1] * WORLD),
                        lroundf(st[i][2] * WORLD), f4);
            }
            /* Out of area (as Gen 1's: inside box 0 and outside boxes 1 and
             * 2): box 0 everywhere, box 1 the inner bound (past it, a
             * warning), box 2 the outer one (past it, out). Import x. */
            fprintf(f, "out_of_area = [\n  [-2000000, -2000000, -2000000, 2000000, 2000000, 2000000, 0],\n");
            for (int i = 0; i < 2; ++i) {
                const float *hi = b[2 * i], *lo = b[2 * i + 1];
                fprintf(f, "  [%ld, %ld, %ld, %ld, %ld, %ld, %d],\n", lroundf(-hi[0] * WORLD), lroundf(lo[1] * WORLD),
                        lroundf(lo[2] * WORLD), lroundf(-lo[0] * WORLD), lroundf(hi[1] * WORLD), lroundf(hi[2] * WORLD), i + 1);
            }
            fprintf(f, "]\n");
            /* The fog most of the nodes use: its colour (the PS2's FOGCOL, also
             * the colour behind the stage where it has no sky) and its
             * distances. The fog value is a + b / depth (255 = none, 0 = all
             * fog): a = -255 N / (F - N) and b = 255 N F / (F - N) for a fog
             * from N (none) to F (all), in AC2 units (157: 300 to 600 gives
             * exactly its -255, 153,000). The engine's fog is a straight line
             * from fog_start to fog_end: N to F; where a >= 0 the fog never
             * gets full (152, 155), so the line is drawn out to reach the
             * game's amount at the far corner of the outer bound. */
            int best = -1, best_n = 0;
            for (uint32_t i = 1; i < nodes; ++i) {
                int n = 0;
                for (uint32_t j = 1; j < nodes; ++j) n += s.node[j].fog == s.node[i].fog;
                if (s.node[i].fog >= 0 && n > best_n) { best = s.node[i].fog; best_n = n; }
            }
            if (best >= 0) {
                const uint8_t *g = data + best;
                const float fa = lef(g + 24), fb = lef(g + 28);
                if (fa < 255.0f && fb > 0.0f) {
                    const float near = fb / (255.0f - fa);
                    float far;
                    if (fa < 0) far = fb / -fa;
                    else {
                        const float *hi = b[2], *lo = b[3];
                        const float dx = hi[0] - lo[0], dy = hi[1] - lo[1], dz = hi[2] - lo[2];
                        const float reach = sqrtf(dx * dx + dy * dy + dz * dz);
                        const float amount = reach > near ? 1.0f - (fa + fb / reach) / 255.0f : 0.0f;
                        far = amount > 0.01f ? near + (reach - near) / amount : near * 100.0f;
                    }
                    fprintf(f, "# fog: colour r g b, then none up to / all from (world units); the disc's a, b\n"
                               "fog = [%u, %u, %u, %ld, %ld]\nfog_ab = [%.4f, %.4f]\n", le32(g) & 255, le32(g + 4) & 255,
                            le32(g + 8) & 255, lroundf(near * WORLD), lroundf(far * WORLD), (double)fa, (double)fb);
                }
            }
            if (fclose(f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
        }
    }

    /* lights.txt: the set the units are lit with (node 1's B), over the
     * whole stage. Gen 1's numbers: a light a row (toward it, 4,096 = 1),
     * colours (8,192 = the texel as is), back colour (512 = 1, at most 255). */
    if (ok) {
        lightset ls;
        int from = -1;
        for (uint32_t i = 1; i < nodes && from < 0; ++i) if (s.node[i].light_unit >= 0) from = s.node[i].light_unit;
        snprintf(path, sizeof path, "%s/lights.txt", dir);
        remove(path);
        if (from >= 0 && read_light(&s, from, &ls)) {
            FILE *f = fopen(path, "w");
            if (!f) { ok = 0; set_err(err, err_size, "cannot write", path); }
            else {
                fprintf(f, "# Armored Core 2 stage %u: the light set its nodes give units (record +0x28),\n"
                           "# in Gen 1's numbers. Game axes (x not mirrored, y down), world units.\n", s.id);
                fprintf(f, "set 0");
                for (int j = 0; j < 3; ++j)
                    for (int k = 0; k < 3; ++k) fprintf(f, " %ld", lroundf(ls.L[j][k] * 4096.0f));
                for (int c = 0; c < 3; ++c)
                    for (int j = 0; j < 3; ++j) {
                        long v = lroundf(ls.C[j][c] * 8192.0f);
                        fprintf(f, " %ld", v > 32767 ? 32767L : v < 0 ? 0L : v);
                    }
                for (int c = 0; c < 3; ++c) {
                    long v = lroundf(ls.amb[c] * 512.0f);
                    fprintf(f, " %ld", v > 255 ? 255L : v < 0 ? 0L : v);
                }
                fprintf(f, " 0\n");
                float ob[2][3];
                for (int i = 0; i < 2; ++i) for (int k = 0; k < 3; ++k) ob[i][k] = lef(data + 0x1A0 + 16 * i + 4 * k);
                fprintf(f, "area %ld %ld %ld %ld %ld %ld 0\n", lroundf(ob[1][0] * WORLD), lroundf(ob[1][1] * WORLD),
                        lroundf(ob[1][2] * WORLD), lroundf(ob[0][0] * WORLD), lroundf(ob[0][1] * WORLD),
                        lroundf(ob[0][2] * WORLD));
                if (fclose(f) != 0) { ok = 0; set_err(err, err_size, "cannot write", path); }
            }
        }
    }

    free(s.node); free(s.obj); free(s.tex); free(t);
    return ok;
}

/* ---- [Gen2] mission maps' unit models (acr_stages_ac2.h) ---- */

#define MU (4.0f * WORLD)   /* Gen 1 model units (demo_units.c UNIT_SCALE: 4 a world unit) a unit of AC2's */

/* A unit model's skeleton and motions: the motion bank right after the
 * model (u32 rows, then 0x0011C200 / 0 / 0x400 ...; row 1 a dummy, row m + 2 = motion m at
 * its u32 offset from the bank), each motion a clip as the ACs' (header:
 * u16 nodes at +8, u16 frames at +0xC; 0x30 a node: +4 keys, +8 first
 * child, +0xC next sibling, offsets from the clip; keys 0x80: u16 frame,
 * u16 frames to the next key (0xFFFF last), position at +0x10, rotation at
 * +0x40, radians). Mesh k hangs on node k + 2 (checked: every mesh's place
 * is that node's, motion 0 lifted onto it). */
#define RIG_NODES 64
#define RIG_MOTIONS 64
typedef struct rig {
    int nodes, motions;
    int parent[RIG_NODES];
    float bind[RIG_NODES][3];              /* local, AC2 units (motion 0, node 1 lifted) */
    float lift[3];                         /* node 1's lift onto the meshes */
    size_t clip[RIG_MOTIONS];              /* 0: none */
} rig;

static int rig_key(const stage2 *s, size_t c, int node, float t, float pos[3], float rot[3]) {
    size_t k = c + le32(s->d + c + 16 + 0x30u * (size_t)node + 4);
    for (int guard = 0; guard < 2000; ++guard) {
        if (k + 0x80 > s->n) return 0;
        const unsigned fa = s->d[k] | s->d[k + 1] << 8, step = s->d[k + 2] | s->d[k + 3] << 8;
        const unsigned fb = step == 0xFFFF ? 0xFFFF : fa + step;   /* the 2nd u16: frames to the next key */
        if (fb == 0xFFFF || t < (float)fb || k + 0x100 > s->n) {
            float w = 0;
            if (fb != 0xFFFF && fb > fa && k + 0x100 <= s->n) w = (t - (float)fa) / (float)(fb - fa);
            if (w < 0) w = 0;
            if (w > 1) w = 1;
            for (int i = 0; i < 3; ++i) {
                const float p0 = lef(s->d + k + 0x10 + 4 * i), r0 = lef(s->d + k + 0x40 + 4 * i);
                const float p1 = w > 0 ? lef(s->d + k + 0x90 + 4 * i) : p0, r1 = w > 0 ? lef(s->d + k + 0xC0 + 4 * i) : r0;
                pos[i] = p0 + (p1 - p0) * w;
                rot[i] = r0 + (r1 - r0) * w;
                if (!isfinite(pos[i])) pos[i] = 0;
                if (!isfinite(rot[i])) rot[i] = 0;
            }
            return 1;
        }
        k += 0x80;
    }
    return 0;
}

static int read_rig(const stage2 *s, const object *ob, rig *r) {
    memset(r, 0, sizeof *r);
    const size_t bank = (size_t)ob->model + ob->size;
    if (bank + 0x40 > s->n) return 0;
    const uint32_t rows = le32(s->d + bank);
    if (rows < 3 || rows > 200 || bank + 16u * rows > s->n) return 0;
    const int meshes = (int)le32(s->d + ob->model);
    for (uint32_t m = 0; m + 2 < rows && m < RIG_MOTIONS; ++m) {
        const size_t c = bank + le32(s->d + bank + 16u * (m + 2) + 4);
        if (c == bank || c + 16 > s->n || (s->d[c + 4] | s->d[c + 5] << 8) != 0x100) continue;
        const int nn = s->d[c + 8] | s->d[c + 9] << 8;
        if (!r->nodes) {
            if (nn < meshes + 2 || nn > RIG_NODES || c + 16 + 0x30u * (size_t)nn > s->n) return 0;
            r->nodes = nn;
        }
        if (nn != r->nodes) continue;
        r->clip[m] = c;
        r->motions = (int)m + 1;
    }
    if (!r->clip[0]) return 0;
    /* parents from the child / sibling links of motion 0 */
    const size_t c = r->clip[0];
    int child[RIG_NODES], sib[RIG_NODES];
    for (int i = 0; i < r->nodes; ++i) {
        const uint32_t a = le32(s->d + c + 16 + 0x30u * (size_t)i + 8), b = le32(s->d + c + 16 + 0x30u * (size_t)i + 12);
        child[i] = a ? (int)((a - 16) / 0x30) : -1;
        sib[i] = b ? (int)((b - 16) / 0x30) : -1;
        if (child[i] >= r->nodes || sib[i] >= r->nodes) return 0;
        r->parent[i] = -2;
    }
    int stack[RIG_NODES * 2], sp = 0, seen = 0;
    stack[sp++] = 0; stack[sp++] = -1;
    while (sp) {
        int par = stack[--sp], i = stack[--sp];
        for (; i >= 0; i = sib[i]) {
            if (r->parent[i] != -2 || ++seen > r->nodes) return 0;
            r->parent[i] = par;
            if (child[i] >= 0 && sp + 2 <= RIG_NODES * 2) { stack[sp++] = child[i]; stack[sp++] = i; }
        }
    }
    for (int i = 0; i < r->nodes; ++i) {
        if (r->parent[i] == -2 || r->parent[i] >= i) return 0;   /* parents before children */
        float rot[3];
        if (!rig_key(s, c, i, 0, r->bind[i], rot)) return 0;
    }
    memset(r->bind[0], 0, sizeof r->bind[0]);
    /* the meshes' places: node k + 2's, motion 0 lifted by one offset */
    float acc[RIG_NODES][3];
    for (int i = 0; i < r->nodes; ++i)
        for (int j = 0; j < 3; ++j) acc[i][j] = r->bind[i][j] + (r->parent[i] >= 0 ? acc[r->parent[i]][j] : 0);
    const uint8_t *blk = s->d + ob->model + 16 + 16u * (size_t)meshes;
    for (int j = 0; j < 3; ++j) r->lift[j] = lef(blk + 4 * j) - acc[2][j];
    for (int k = 0; k < meshes; ++k)
        for (int j = 0; j < 3; ++j)
            if (fabsf(lef(blk + 0x50u * (size_t)k + 4 * j) - acc[k + 2][j] - r->lift[j]) > 0.05f) return 0;
    if (r->nodes > 1) for (int j = 0; j < 3; ++j) r->bind[1][j] += r->lift[j];
    return 1;
}

/* AC2 (x, y down, z; Rz Ry Rx) -> Gen 1 game space (x, y down, z negated:
 * the unit drawer's model space is it with y and z negated), angles 4,096 a
 * turn for Rx Ry Rz (acr_model.h). */
static void rig_angles(const float r[3], int out[3]) {
    float R[9], M[9];
    euler(r, R);
    static const float S[3] = { 1, 1, -1 };
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) M[3 * i + j] = S[i] * R[3 * i + j] * S[j];
    float sb = M[2];
    if (sb > 1) sb = 1;
    if (sb < -1) sb = -1;
    const float b = asinf(sb), a = atan2f(-M[5], M[8]), c = atan2f(-M[1], M[0]);
    const float k = 4096.0f / 6.2831853f;
    out[0] = (int)lroundf(a * k); out[1] = (int)lroundf(b * k); out[2] = (int)lroundf(c * k);
}

static void rig_pos(const float p[3], float sc, int out[3]) {
    out[0] = (int)lroundf(p[0] * MU * sc); out[1] = (int)lroundf(p[1] * MU * sc); out[2] = (int)lroundf(-p[2] * MU * sc);
}

/* anims.txt: motion m as anim m, sampled once a Gen 1 tick (AC2 runs 60
 * frames a second); node 0's walk (the unit's own move) left out. */
static int write_rig_anims(const stage2 *s, const rig *r, float sc, const char *path, unsigned file_id) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 mission map %u: a unit's motions (AC2 motion m = anim m), imported from your\n"
               "# disc by acr-import. Frame 0 sets values, later frames add steps; hold = ticks a frame shows.\n",
            file_id);
    const float tick_frames = 60.0f * 0.0454489f;   /* AC2 frames a Gen 1 tick */
    for (int m = 0; m < r->motions; ++m) {
        const size_t c = r->clip[m];
        if (!c) continue;
        const int frames = s->d[c + 12] | s->d[c + 13] << 8;
        int n = (int)lroundf((float)frames / tick_frames);
        if (n < 1) n = 1;
        if (n > 200) n = 200;
        fprintf(f, "\nanim %d\nframes %d\nhold", m, n);
        for (int i = 0; i + 1 < n; ++i) fprintf(f, " 1");
        fputc('\n', f);
        int prev_r[RIG_NODES][3], prev_p[3] = { 0, 0, 0 };
        for (int j = 0; j < n; ++j) {
            const float t = n > 1 ? (float)j * (float)frames / (float)n : 0.0f;
            fprintf(f, "frame %d\n", j);
            for (int i = 0; i < r->nodes; ++i) {
                float pos[3], rot[3];
                if (!rig_key(s, c, i, t, pos, rot)) continue;
                int a[3];
                rig_angles(rot, a);
                if (i == 1) {   /* the clip's own height (the bind is lifted onto the straight-legged meshes) */
                    int pp[3];
                    rig_pos(pos, sc, pp);
                    if (!j) fprintf(f, "  node %d rot %d %d %d pos %d %d %d\n", i, a[0], a[1], a[2], pp[0], pp[1], pp[2]);
                    else
                        fprintf(f, "  node %d rot %d %d %d pos %d %d %d\n", i, ((a[0] - prev_r[i][0]) % 4096 + 6144) % 4096 - 2048,
                                ((a[1] - prev_r[i][1]) % 4096 + 6144) % 4096 - 2048,
                                ((a[2] - prev_r[i][2]) % 4096 + 6144) % 4096 - 2048, pp[0] - prev_p[0], pp[1] - prev_p[1],
                                pp[2] - prev_p[2]);
                    memcpy(prev_p, pp, sizeof pp);
                } else if (!j) {
                    fprintf(f, "  node %d rot %d %d %d\n", i, a[0], a[1], a[2]);
                } else {
                    fprintf(f, "  node %d rot %d %d %d\n", i, ((a[0] - prev_r[i][0]) % 4096 + 6144) % 4096 - 2048,
                            ((a[1] - prev_r[i][1]) % 4096 + 6144) % 4096 - 2048,
                            ((a[2] - prev_r[i][2]) % 4096 + 6144) % 4096 - 2048);
                }
                /* the steps add up to exactly the wrapped angle */
                for (int q = 0; q < 3; ++q) prev_r[i][q] = a[q];
            }
        }
    }
    return fclose(f) == 0;
}

/* One piece (all of a model's triangles, or one mesh's moved by `off`, AC2
 * units) in the unit drawer's model space. Returns the vertices written. */
static uint32_t put_piece(FILE *f, const stage2 *s, const tri *t, uint32_t nt, float sc, const float off[3], float lo[3],
                          float hi[3]) {
    uint32_t v = 0;
    char cur[16] = "";
    for (uint32_t i = 0; i < nt && i < 65536; ++i) {
        float p[3][3], n[3][3];
        for (int c = 0; c < 3; ++c) {
            const float x = t[i].p[c][0] + off[0], y = t[i].p[c][1] + off[1], z = t[i].p[c][2] + off[2];
            p[c][0] = x * MU * sc; p[c][1] = -y * MU * sc; p[c][2] = z * MU * sc;
            n[c][0] = t[i].n[c][0]; n[c][1] = -t[i].n[c][1]; n[c][2] = t[i].n[c][2];
        }
        const float a[3] = { p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2] };
        const float b[3] = { p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2] };
        const float cr[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
        if (cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2] < 1e-6f) continue;   /* strip joins */
        int ord[3] = { 0, 1, 2 };
        const float ns[3] = { n[0][0] + n[1][0] + n[2][0], n[0][1] + n[1][1] + n[2][1], n[0][2] + n[1][2] + n[2][2] };
        if (cr[0] * ns[0] + cr[1] * ns[1] + cr[2] * ns[2] < 0) { ord[1] = 2; ord[2] = 1; }
        const int ti = tex_of(s, t[i].tex0);
        char mtl[16];
        if (ti < 0 || s->tex[ti].out < 0) snprintf(mtl, sizeof mtl, "flat");
        else snprintf(mtl, sizeof mtl, "t%02d%s", s->tex[ti].out, s->tex[ti].semi ? "-semi" : "");
        if (strcmp(cur, mtl)) { fprintf(f, "usemtl %s\n", mtl); snprintf(cur, sizeof cur, "%s", mtl); }
        for (int c = 0; c < 3; ++c) {
            const int q = ord[c];
            fprintf(f, "v %.2f %.2f %.2f\n", p[q][0], p[q][1], p[q][2]);
            for (int j = 0; j < 3; ++j) { lo[j] = fminf(lo[j], p[q][j]); hi[j] = fmaxf(hi[j], p[q][j]); }
        }
        for (int c = 0; c < 3; ++c) fprintf(f, "vt %.5f %.5f\n", t[i].uv[ord[c]][0], 1.0f - t[i].uv[ord[c]][1]);
        fprintf(f, "f %u/%u %u/%u %u/%u\n", v + 1, v + 1, v + 2, v + 2, v + 3, v + 3);
        v += 3;
    }
    return v;
}

int acr_ac2_stage_units(const uint8_t *data, size_t bytes, unsigned file_id, int count, const char *const *dirs,
                        const float *scale, int (*sizes)[2], char *err, size_t err_size) {
    if (!data || bytes < 0x400 || count <= 0) return 0;
    stage2 s;
    memset(&s, 0, sizeof s);
    s.d = data;
    s.id = file_id;
    s.n = bytes;
    const uint32_t total = le32(data), tdir = le32(data + 8), nodes = le32(data + 0x10);
    if (total > 0x400 && total < s.n) s.n = total;
    if (le32(data + 0x18) != 0xFF0000u || !nodes || nodes > MAX_NODES || 0x210u + 0x80u * nodes > s.n || tdir >= s.n) {
        set_err(err, err_size, "not an Armored Core 2 stage file", NULL);
        return 0;
    }
    /* how many objects the stage's nodes place (the distinct non-zero ids) */
    int placed = 0;
    for (uint32_t i = 1; i < nodes; ++i) {
        const uint32_t id = le32(data + 0x210 + 0x80u * i + 0x30);
        int seen = !id;
        for (uint32_t j = 1; j < i && !seen; ++j) seen = le32(data + 0x210 + 0x80u * j + 0x30) == id;
        placed += !seen;
    }
    s.obj = calloc(MAX_OBJECTS, sizeof *s.obj);
    s.tex = calloc(MAX_TEX, sizeof *s.tex);
    tri *t = malloc(sizeof *t * 65536);
    if (!s.obj || !s.tex || !t) {
        free(s.obj); free(s.tex); free(t);
        set_err(err, err_size, "out of memory", NULL);
        return 0;
    }
    /* the stage's objects, as acr_ac2_stage_export walks them; then any
     * model further on (the unit models with their motion banks between) */
    size_t o = 0x210u + 0x80u * nodes;
    while (o + 16 <= tdir && !is_model(&s, o, tdir)) o += 16;
    while (o + 16 <= tdir && s.objs < MAX_OBJECTS && is_model(&s, o, tdir)) {
        object *ob = &s.obj[s.objs++];
        ob->model = (uint32_t)o;
        ob->size = le32(data + o + 4);
        size_t e = o + ob->size;
        if (e + 24 <= tdir && le32(data + e + 4) == 0x20 && le32(data + e) < 10000) {
            const uint32_t vo = le32(data + e + 8), vn = le32(data + e + 12) & 0xFFFF;
            const uint32_t no = le32(data + e + 16), nn = le32(data + e + 20) & 0xFFFF;
            const size_t ce = e + (vo + 16u * vn > no + 16u * nn ? vo + 16u * vn : no + 16u * nn);
            if (ce <= tdir) { ob->coll = (uint32_t)e; e = ce; }
        }
        if (e + 8 <= tdir && le32(data + e + 4) == ob->size && le32(data + e) > 0 && le32(data + e) < 0x100000)
            e += le32(data + e);
        while (e + 16 <= tdir && !le32(data + e) && !le32(data + e + 4) && !le32(data + e + 8) && !le32(data + e + 12)) e += 16;
        o = e;
    }
    while (o + 16 <= tdir && s.objs < MAX_OBJECTS) {
        if (is_model(&s, o, tdir)) {
            object *ob = &s.obj[s.objs++];
            ob->model = (uint32_t)o;
            ob->size = le32(data + o + 4);
            o += ob->size;
        } else
            o += 16;
    }
    const int extra = s.objs - placed;
    int made = 0;
    if (extra < count) {
        set_err(err, err_size, "fewer unit models than unit types in the Armored Core 2 mission map", NULL);
        count = extra > 0 ? extra : 0;
    }
    read_textures(&s, tdir);
    char path[ST2_PATH];
    for (int k = 0; k < count; ++k) {
        const object *ob = &s.obj[s.objs - count + k];
        const char *dir = dirs[k];
        if (le32(data + ob->model) < UNIT_MIN_MESHES) continue;   /* a prop or marker, not a unit body */
        if (!dir || !make_dirs(dir)) continue;
        const uint32_t nt = model_tris(&s, ob, t, 65536);
        const float sc = scale && scale[k] > 0 ? scale[k] : 1.0f;
        for (int i = 0; i < s.texs; ++i) s.tex[i].out = -1;
        int outs = 0;
        for (uint32_t i = 0; i < nt && i < 65536; ++i) {
            const int ti = tex_of(&s, t[i].tex0);
            if (ti >= 0 && s.tex[ti].out < 0 && outs < TEX_PER_FILE) s.tex[ti].out = outs++;
        }
        int ok = 1;
        for (int i = 0; ok && i < s.texs; ++i) {
            if (s.tex[i].out < 0) continue;
            snprintf(path, sizeof path, "%s/texture-%02d.png", dir, s.tex[i].out);
            ok = write_tex(path, &s.tex[i]);
        }
        snprintf(path, sizeof path, "%s/unit.mtl", dir);
        FILE *f = ok ? fopen(path, "w") : NULL;
        if (f) {
            fprintf(f, "# Armored Core 2 mission map %u: a unit's materials (texture-NN.png).\nnewmtl flat\nKd 0.5020 0.5020 0.5020\n",
                    file_id);
            for (int i = 0; i < s.texs; ++i)
                if (s.tex[i].out >= 0)
                    fprintf(f, "newmtl t%02d%s\nmap_Kd texture-%02d.png\n%s", s.tex[i].out, s.tex[i].semi ? "-semi" : "",
                            s.tex[i].out, s.tex[i].semi ? "d 0.5\n" : "");
            ok = fclose(f) == 0;
        } else ok = 0;
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        static rig rg;
        const int rigged = ok && read_rig(&s, ob, &rg);
        const int meshes = (int)le32(data + ob->model);
        const int pieces = rigged ? meshes : 1;
        for (int pc = 0; ok && pc < pieces; ++pc) {
            snprintf(path, sizeof path, "%s/piece%d.obj", dir, pc);
            f = fopen(path, "w");
            if (!f) { ok = 0; break; }
            fprintf(f, "# Armored Core 2 mission map %u: a unit's %s, imported from your disc by acr-import.\n"
                       "# Gen 1 model units (4 a world unit; %.4f a unit of AC2's, x %.2f): the game's x, -y, z (the\n"
                       "# unit drawer mirrors x, giving visual.obj's frame).\nmtllib unit.mtl\no piece%d\n",
                    file_id, rigged ? "mesh, around its parent node (skeleton.toml)" : "model in its rest pose", (double)MU,
                    (double)sc, pc);
            float off[3] = { 0, 0, 0 };
            uint32_t n2 = nt;
            if (rigged) {
                n2 = model_tris_sel(&s, ob, pc, t, 65536);
                const uint8_t *blk = data + ob->model + 16 + 16u * (size_t)meshes + 0x50u * (size_t)pc;
                for (int j = 0; j < 3; ++j) off[j] = rg.bind[pc + 2][j] - lef(blk + 4 * j);
            }
            const uint32_t v = put_piece(f, &s, t, n2, sc, off, lo, hi);
            ok = fclose(f) == 0 && (v > 0 || rigged);
        }
        for (int pc = pieces; pc < 32; ++pc) { snprintf(path, sizeof path, "%s/piece%d.obj", dir, pc); remove(path); }
        snprintf(path, sizeof path, "%s/skeleton.toml", dir);
        f = ok ? fopen(path, "w") : NULL;
        if (f && rigged) {
            fprintf(f, "# Armored Core 2 mission map %u: a unit's skeleton from its motion 0 (Gen 1 unit layout,\n"
                       "# acr_units_moa.h: game space x, y down, z, model units); node k + 2 draws mesh k.\n", file_id);
            for (int i = 0; i < rg.nodes; ++i) {
                int pp[3];
                rig_pos(rg.bind[i], sc, pp);
                fprintf(f, "\n[[node]]\nid       = %d\nparent   = %d\n", i, rg.parent[i]);
                if (i >= 2 && i - 2 < meshes) fprintf(f, "slot     = %d\ndraws    = \"unit %d\"\n", i - 2, i - 2);
                fprintf(f, "position = [%d, %d, %d]\nrotation = [0, 0, 0]\n", pp[0], pp[1], pp[2]);
            }
            ok = fclose(f) == 0;
        } else if (f) {
            fprintf(f, "# Armored Core 2 mission map %u: a unit's skeleton (one node, its rest pose: no motion\n"
                       "# bank read). Gen 1 unit layout (acr_units_moa.h).\n"
                       "\n[[node]]\nid       = 0\nparent   = -1\nslot     = 0\ndraws    = \"unit 0\"\n", file_id);
            ok = fclose(f) == 0;
        } else ok = 0;
        snprintf(path, sizeof path, "%s/anims.txt", dir);
        if (ok && rigged) ok = write_rig_anims(&s, &rg, sc, path, file_id);
        else remove(path);
        if (ok && sizes) {
            const float hw = fmaxf(fmaxf(fabsf(lo[0]), fabsf(hi[0])), fmaxf(fabsf(lo[2]), fabsf(hi[2]))) / 4.0f;   /* world units */
            sizes[k][0] = (int)lroundf(hw > 30.0f ? hw : 30.0f);
            sizes[k][1] = (int)lroundf((hi[1] - lo[1]) / 4.0f > 30.0f ? (hi[1] - lo[1]) / 4.0f : 30.0f);
        }
        made += ok;
    }
    free(s.obj); free(s.tex); free(t);
    return made;
}
