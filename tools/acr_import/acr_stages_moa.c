/* Master of Arena stages (0-19 mission maps, 20-40 arenas) as readable files. Format notes:
 * docs/research/gen1-stages.md. Everything is read from the user's own
 * import folder; nothing from the disc is built into this program. */
#include "acr_stages_moa.h"
#include "acr_moa_region.h"
#include "acr_models_moa.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#ifdef _WIN32
#include <direct.h>
#define acr_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define acr_mkdir(p) mkdir((p), 0755)
#endif

#define STAGE_FIRST 0u
#define STAGE_LAST  40u
#define CHUNKS      14u
#define AREAS       512u
#define AREA_SIZE   52u
#define POINT_SIZE  40u
#define MAX_MATS    16u

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int16_t s16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16; }

static const struct { uint8_t id; const char *name; } k_names[] = {
    { 20, "LUNAR BASE" }, { 22, "PILLAR HALL" }, { 24, "SCAFFOLD YARD" }, { 25, "GARDEN PLAZA" },
    { 27, "GREEN SILO" }, { 29, "SEABED" },      { 33, "FOREST" },        { 36, "NIGHT CITY" },
    { 39, "OCEAN PLATFORM" }, { 26, "DARK WAREHOUSE" }, { 32, "SNOW BUNKERS" },   /* 26, 32: the owner's names */
    { 21, "SPACE ICE FLOES" }, { 28, "RED DUSK TOWN" },   /* working names (2026-12-03) */
    /* Project Phantasma's fight stages (ACR id = PP stage + 50), the owner's names (2026-12-03). */
    { 75, "DARK CAVERN" },   { 76, "FLOODED CITY" },   { 77, "CASTLE TOWERS" }, { 78, "RIVER PLAINS" },
    { 79, "FLOATING ISLANDS" }, { 81, "SUNDOWN DESERT" }, { 82, "ABANDONED FACTORY" },
    { 84, "CHROME TEST LAB" }, { 85, "SNOW TOWN" },
};

const char *acr_moa_stage_name(unsigned stage) {
    for (size_t i = 0; i < sizeof k_names / sizeof k_names[0]; ++i)
        if (k_names[i].id == stage) return k_names[i].name;
    return NULL;
}

static void set_err(char *err, size_t n, const char *what, const char *path) {
    if (err && n) snprintf(err, n, "%s%s%s", what, path ? ": " : "", path ? path : "");
}

static uint8_t *read_all(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *buf = NULL;
    size_t cap = 0, n = 0;
    for (;;) {
        if (n == cap) {
            cap = cap ? cap * 2 : 262144;
            uint8_t *nb = realloc(buf, cap);
            if (!nb) { free(buf); fclose(f); return NULL; }
            buf = nb;
        }
        const size_t got = fread(buf + n, 1, cap - n, f);
        n += got;
        if (got == 0) break;
    }
    fclose(f);
    *size = n;
    return buf;
}

static int make_dir(const char *path) {
    char buf[1200];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; ; ++p) {
        if (*p == '/' || *p == '\\' || *p == 0) {
            const char c = *p;
            *p = 0;
            if (acr_mkdir(buf) != 0 && errno != EEXIST) return 0;
            if (!c) break;
            *p = c;
        }
    }
    return 1;
}

typedef struct chunk { const uint8_t *p; uint32_t n; } chunk;

/* The stage file is a run of [u32 size][data] chunks, read in this order by
 * the arena engine's loader (FDAT 210, 0x80056338-0x800564A8). */
static int split(const uint8_t *d, size_t size, chunk out[CHUNKS]) {
    size_t o = 0;
    for (unsigned i = 0; i < CHUNKS; ++i) {
        if (o + 4 > size) return 0;
        const uint32_t n = u32(d + o);
        if (n > size - o - 4) return 0;
        out[i].p = d + o + 4;
        out[i].n = n;
        o += 4 + n;
    }
    return 1;
}

/* An area record (chunk 8, 52 bytes; 64 in RAM): min x/y/z +0, max +8,
 * centre +0x10, turn +0x16 (quarter turns in bits 10-11), model +0x1E,
 * light set +0x28 byte 0 (+0x30 in RAM). */
typedef struct area { int16_t min[3], max[3], centre[3]; uint8_t quarter, light, edge; int16_t model; } area;

static unsigned read_areas(const chunk *c, area *out) {
    if (c->n < AREAS * AREA_SIZE) return 0;
    unsigned n = 0;
    for (unsigned i = 0; i < AREAS; ++i) {
        const uint8_t *r = c->p + i * AREA_SIZE;
        area a;
        for (int k = 0; k < 3; ++k) {
            a.min[k] = s16(r + 2 * k);
            a.max[k] = s16(r + 8 + 2 * k);
            a.centre[k] = s16(r + 0x10 + 2 * k);
        }
        if (!a.min[0] && !a.min[1] && !a.min[2] && !a.max[0] && !a.max[1] && !a.max[2]) continue;
        a.quarter = (uint8_t)((u16(r + 0x16) >> 10) & 3);
        a.model = s16(r + 0x1E);
        a.light = r[0x28];
        a.edge = r[0x29] == 0x8A;   /* see placeholder_face */
        out[n++] = a;
    }
    return n;
}

/* Model point (game space, 4 model units a world unit) -> engine world:
 * turned by the area's quarter turns (collision 0x80074400 turns the other
 * way to go into the model), moved to its centre, then mirrored. */
static void place(const area *a, int x, int y, int z, double out[3]) {
    const double lx = x / 4.0, ly = y / 4.0, lz = z / 4.0;
    double wx = lx, wz = lz;
    switch (a->quarter) {
    case 1: wx = -lz; wz = lx; break;
    case 2: wx = -lx; wz = -lz; break;
    case 3: wx = lz; wz = -lx; break;
    default: break;
    }
    out[0] = -(a->centre[0] + wx);
    out[1] = -(a->centre[1] + ly);
    out[2] = a->centre[2] + wz;
}

/* ---- the visual models: a PlayStation TMD (chunk 4) ---- */

typedef struct mat { uint8_t r, g, b, semi; } mat;

static int find_mat(mat *m, unsigned *n, mat want) {
    for (unsigned i = 0; i < *n; ++i)
        if (m[i].r == want.r && m[i].g == want.g && m[i].b == want.b && m[i].semi == want.semi) return (int)i;
    if (*n >= MAX_MATS) return 0;
    m[*n] = want;
    return (int)(*n)++;
}

static void mat_name(const mat *m, char *out, size_t n) {
    snprintf(out, n, "c%02x%02x%02x%s", m->r, m->g, m->b, m->semi ? "-semi" : "");
}

/* One primitive's vertex indices and colour (standard TMD packets). */
static int prim(const uint8_t *p, const uint8_t *end, unsigned *nv, unsigned v[4], mat *col, unsigned *len) {
    if (p + 4 > end) return 0;
    const unsigned ilen = p[1], flag = p[2], mode = p[3];
    *len = 4 + ilen * 4;
    if (p + *len > end) return 0;
    const uint8_t *w = p + 4;
    const unsigned n = (mode & 8) ? 4 : 3, tex = mode & 4, gour = mode & 0x10;
    (void)flag;
    /* Master of Arena's packets always have the lit layout (a normal, then
     * the corners), whatever the flag's light bit says (Green Silo's arches
     * use flag 0x11); read as unlit, the padding became a corner at vertex
     * 0, the dome's top, and stretched faces up into the roof. The AC
     * importer reads them the same way. */
    unsigned i0 = tex ? 2 * n : 0;
    col->r = col->g = col->b = 128;
    col->semi = (uint8_t)((mode & 2) != 0);
    if (!tex) { col->r = w[0]; col->g = w[1]; col->b = w[2]; i0 = 2; }
    /* The one unlit layout seen: a flat textured triangle with a colour
     * instead of a normal (six words, the lit one is five): Green Silo's
     * sky (chunk 3, flag 1, mode 0xA4). */
    else if (!gour && n == 3 && ilen == 6) { col->r = w[i0 * 2]; col->g = w[i0 * 2 + 1]; col->b = w[i0 * 2 + 2]; i0 += 1; }
    if ((i0 + (gour ? 2 * n : 1 + n)) * 2 > ilen * 4) return 0;
    if (gour) for (unsigned j = 0; j < n; ++j) v[j] = u16(w + (i0 + 2 * j + 1) * 2);
    else for (unsigned j = 0; j < n; ++j) v[j] = u16(w + (i0 + 1 + j) * 2);
    *nv = n;
    return 1;
}

typedef struct tmd_obj { const uint8_t *vert, *prim; uint32_t nv, np; } tmd_obj;

static unsigned tmd_objects(const chunk *c, tmd_obj *out, unsigned max) {
    if (c->n < 12) return 0;
    const uint32_t nobj = u32(c->p + 8);
    const uint8_t *base = c->p + 12, *end = c->p + c->n;
    unsigned n = 0;
    for (uint32_t i = 0; i < nobj && n < max; ++i) {
        const uint8_t *o = base + i * 28;
        if (o + 28 > end) break;
        tmd_obj t = { base + u32(o), base + u32(o + 16), u32(o + 4) & 0xFFFF, u32(o + 20) & 0xFFFF };
        if (t.vert > end || t.prim > end || t.vert + t.nv * 8 > end) t.nv = t.np = 0;
        out[n++] = t;
    }
    return n;
}

/* A model that is one flat face and nothing else: the placeholder Project
 * Phantasma puts on its invisible edge-wall areas (map 1 model 44, map 10
 * model 14; area flag byte +0x29 = 0x8A). The game doesn't show them; drawn,
 * they floated as triangles 3,750 up (user play-test, 2026-11-29). Collision
 * never had them. Skipped from the drawn models only, and only on an area
 * flagged 0x8A (one-face models are common: plain floor tiles). */
static int placeholder_face(const tmd_obj *o) {
    if (o->np != 1 || !o->nv || o->nv > 4) return 0;
    for (uint32_t k = 1; k < o->nv; ++k) if (s16(o->vert + k * 8 + 2) != s16(o->vert + 2)) return 0;
    return 1;
}

static int write_visual(const char *dir, const chunk *tmd, const area *ar, unsigned areas, uint32_t *faces) {
    tmd_obj obj[256];
    const unsigned nobj = tmd_objects(tmd, obj, 256);
    mat mats[MAX_MATS];
    unsigned nm = 0;
    char path[1200];
    snprintf(path, sizeof path, "%s/simple.obj", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Master of Arena stage models, flat version (FDAT 5s+4 chunk 4), placed by the\n"
               "# area records. Engine world: x = -(game x), y up = -(game y), z = game z.\n"
               "mtllib simple.mtl\n");
    uint32_t base = 1, nf = 0;
    const uint8_t *end = tmd->p + tmd->n;
    for (unsigned a = 0; a < areas; ++a) {
        if (ar[a].model < 0 || (unsigned)ar[a].model >= nobj) continue;
        const tmd_obj *o = &obj[ar[a].model];
        if (!o->nv || (ar[a].edge && placeholder_face(o))) continue;
        fprintf(f, "o area%u-model%d\n", a, ar[a].model);
        for (uint32_t k = 0; k < o->nv; ++k) {
            double w[3];
            const uint8_t *v = o->vert + k * 8;
            place(&ar[a], s16(v), s16(v + 2), s16(v + 4), w);
            fprintf(f, "v %.2f %.2f %.2f\n", w[0], w[1], w[2]);
        }
        const uint8_t *p = o->prim;
        int cur = -1;
        for (uint32_t k = 0; k < o->np; ++k) {
            unsigned n, v[4], len;
            mat m;
            if (!prim(p, end, &n, v, &m, &len)) break;
            p += len;
            int ok = 1;
            for (unsigned j = 0; j < n; ++j) if (v[j] >= o->nv) ok = 0;
            if (!ok) continue;
            const int mi = find_mat(mats, &nm, m);
            if (mi != cur) {
                char name[32];
                mat_name(&mats[mi], name, sizeof name);
                fprintf(f, "usemtl %s\n", name);
                cur = mi;
            }
            /* TMD quads are in strip order (0 1 2 3 = 0 1 3 2 around). */
            if (n == 4) fprintf(f, "f %u %u %u %u\n", base + v[0], base + v[1], base + v[3], base + v[2]);
            else fprintf(f, "f %u %u %u\n", base + v[0], base + v[1], base + v[2]);
            ++nf;
        }
        base += o->nv;
    }
    fclose(f);
    snprintf(path, sizeof path, "%s/simple.mtl", dir);
    f = fopen(path, "w");
    if (!f) return 0;
    for (unsigned i = 0; i < nm; ++i) {
        char name[32];
        mat_name(&mats[i], name, sizeof name);
        fprintf(f, "newmtl %s\nKd %.4f %.4f %.4f\n", name, mats[i].r / 255.0, mats[i].g / 255.0, mats[i].b / 255.0);
        if (mats[i].semi) fprintf(f, "d 0.5\n");
    }
    fclose(f);
    *faces = nf;
    return 1;
}

/* ---- stage lights (docs/research/gen1-stages.md, "Stage lights") ----
 * 32 light sets of 44 bytes in FDAT 205 chunk 7: light matrix +0x00 (three
 * light directions, 4096 = 1), colour matrix +0x14, back colour +0x26 (r, g,
 * b), fog +0x2A. The arena engine's area draw (FDAT 210 0x80063844) sets the
 * area's set (+0x28 byte 0) with SetColorMatrix, SetBackColor and
 * SetLightMatrix; the light matrix is the set's own turned by the area's
 * quarter turns the other way (0x8005DAE4 / 0x800139F8), so the model's own
 * normals can be used. The stage draws (0x8006E77C, 0x8006F57C) light every
 * textured face once with NCCS: the face normal and the colour 0x404040.
 * GPU codes with bit 0 (TMD modes 0x25 / 0x2D) draw the texture as it is, so
 * those faces keep 128 (= the texel). No depth cue: the fog value is not
 * used by these draws. */
#define LIGHT_SETS     32u
#define LIGHT_SET_SIZE 44u

typedef struct light_set { int16_t llm[9], lcm[9]; uint8_t bk[3]; uint16_t fog; } light_set;

/* FDAT 205's chunk 7 (Master of Arena; Project Phantasma's common block is
 * its FDAT 200, same layout, its own sets); 0 if it can't be read (stages
 * then go without). */
static unsigned read_light_sets_in(const char *unpacked_dir, unsigned fdat, light_set *out) {
    char path[1200];
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, fdat);
    size_t n = 0;
    uint8_t *d = read_all(path, &n);
    if (!d) return 0;
    size_t o = 0;
    unsigned got = 0;
    for (unsigned c = 0; c <= 7 && o + 4 <= n; ++c) {
        const uint32_t len = u32(d + o);
        if (len > n - o - 4) break;
        if (c == 7 && len >= LIGHT_SETS * LIGHT_SET_SIZE) {
            for (unsigned i = 0; i < LIGHT_SETS; ++i) {
                const uint8_t *r = d + o + 4 + i * LIGHT_SET_SIZE;
                for (int k = 0; k < 9; ++k) { out[i].llm[k] = s16(r + 2 * k); out[i].lcm[k] = s16(r + 0x14 + 2 * k); }
                for (int k = 0; k < 3; ++k) out[i].bk[k] = r[0x26 + k];
                out[i].fog = u16(r + 0x2A);
            }
            got = LIGHT_SETS;
        }
        o += 4 + len;
    }
    free(d);
    return got;
}

static unsigned read_light_sets(const char *unpacked_dir, light_set *out) {
    return read_light_sets_in(unpacked_dir, 205, out);
}

static int32_t gte_lim(int64_t v) { return v < 0 ? 0 : v > 0x7FFF ? 0x7FFF : (int32_t)v; }

static void light_face(const light_set *ls, unsigned quarter, const int16_t n[3], uint8_t out[3]) {
    acr_moa_light_face(ls->llm, ls->lcm, ls->bk, quarter, n, out);
}

void acr_moa_light_face(const int16_t llm[9], const int16_t lcm[9], const uint8_t bk[3], unsigned quarter,
                        const int16_t n[3], uint8_t out[3]) {
    /* 0x800139F8: each light (x, y, z) turned k quarters: (-z, y, x),
     * (-x, y, -z), (z, y, -x). The area draw uses k = -quarter. */
    const unsigned k = (4u - (quarter & 3u)) & 3u;
    int32_t ir[3];
    for (int i = 0; i < 3; ++i) {
        const int32_t x = llm[i * 3], y = llm[i * 3 + 1], z = llm[i * 3 + 2];
        int32_t l[3] = { x, y, z };
        if (k == 1) { l[0] = -z; l[2] = x; }
        else if (k == 2) { l[0] = -x; l[2] = -z; }
        else if (k == 3) { l[0] = z; l[2] = -x; }
        ir[i] = gte_lim(((int64_t)l[0] * n[0] + (int64_t)l[1] * n[1] + (int64_t)l[2] * n[2]) >> 12);
    }
    for (int c = 0; c < 3; ++c) {
        const int64_t mac = ((int64_t)(bk[c] << 4) << 12) + (int64_t)lcm[c * 3] * ir[0] +
                            (int64_t)lcm[c * 3 + 1] * ir[1] + (int64_t)lcm[c * 3 + 2] * ir[2];
        const int32_t i = gte_lim(mac >> 12);
        const int32_t v = (int32_t)((((int64_t)0x40 << 4) * i >> 12) >> 4);
        out[c] = (uint8_t)(v > 255 ? 255 : v);
    }
}

/* lights.txt (imports from 2026-12-07 on): the light sets the stage's areas
 * use, for the models standing in them. The AC draw (0x80062C00) lights an
 * AC with its area's set (SetColorMatrix, SetBackColor, light matrix = the
 * set's own x the AC's rotation; ACG1PLUS renderer.md), so the engine can
 * light an AC as the stage around it is lit (SETTINGS > GRAPHICS > AC
 * LIGHTING). Game axes (x not mirrored, y down), world units:
 *
 *   set <n> <light matrix: 9, a light a row, 4096 = 1> <colour matrix: 9> <back r g b> <fog>
 *   area <minx> <miny> <minz> <maxx> <maxy> <maxz> <set>                     */
static int write_lights(const char *dir, const area *ar, unsigned areas, const light_set *lights) {
    char path[1200];
    snprintf(path, sizeof path, "%s/lights.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Master of Arena stage light sets (FDAT 205 chunk 7) and the set each area uses\n"
               "# (area record +0x28). Game axes (x not mirrored, y down), world units.\n"
               "# set: light matrix (a light a row, 4096 = 1), colour matrix, back colour, fog value.\n");
    uint8_t used[LIGHT_SETS] = { 0 };
    for (unsigned a = 0; a < areas; ++a)
        if (ar[a].light < LIGHT_SETS) used[ar[a].light] = 1;
    for (unsigned i = 0; i < LIGHT_SETS; ++i) {
        if (!used[i]) continue;
        const light_set *l = &lights[i];
        fprintf(f, "set %u", i);
        for (int k = 0; k < 9; ++k) fprintf(f, " %d", l->llm[k]);
        for (int k = 0; k < 9; ++k) fprintf(f, " %d", l->lcm[k]);
        fprintf(f, " %u %u %u %u\n", l->bk[0], l->bk[1], l->bk[2], l->fog);
    }
    for (unsigned a = 0; a < areas; ++a)
        if (ar[a].light < LIGHT_SETS)
            fprintf(f, "area %d %d %d %d %d %d %u\n", ar[a].min[0], ar[a].min[1], ar[a].min[2], ar[a].max[0],
                    ar[a].max[1], ar[a].max[2], ar[a].light);
    return fclose(f) == 0;
}

/* ---- the textured models (chunk 1) and their textures (RTIM <stage>) ----
 * Chunk 1 is a model set (u16 count, then [u32 size][model] entries, size
 * < 5 = empty) holding, at entry k, the textured version of model k: a TMD
 * at +0xC. The arena engine loads RTIM entry <stage> (0x80056230) before
 * the stage: 8-bit TIMs straight into VRAM, where the faces' texture pages
 * (TMD tsb) and palettes (cba) find them. */

#define VRAM_W 1024
#define VRAM_H 512
#define MAX_TEX 24

struct acr_moa_vram { uint16_t px[VRAM_H][VRAM_W]; uint8_t set[VRAM_H][VRAM_W / 64]; };
typedef struct acr_moa_vram vram;

static int load_tims(const uint8_t *d, size_t n, vram *v) {
    size_t o = 0;
    int count = 0;
    while (o + 8 <= n && u32(d + o) == 0x10) {
        const uint32_t flags = u32(d + o + 4);
        o += 8;
        for (int part = (flags & 8) ? 0 : 1; part < 2; ++part) {
            if (o + 12 > n) return count;
            const uint32_t len = u32(d + o);
            const unsigned x = u16(d + o + 4), y = u16(d + o + 6), w = u16(d + o + 8), h = u16(d + o + 10);
            if (len < 12 || o + len > n) return count;
            for (unsigned r = 0; r < h; ++r)
                for (unsigned c = 0; c < w; ++c) {
                    const size_t at = o + 12 + ((size_t)r * w + c) * 2;
                    if (at + 2 > o + len || y + r >= VRAM_H || x + c >= VRAM_W) continue;
                    v->px[y + r][x + c] = u16(d + at);
                    v->set[y + r][(x + c) / 64] = 1;
                }
            o += len;
        }
        ++count;
    }
    return count;
}

/* A texture page + palette, and whether its faces blend: on the PS1 a
 * textured face with the semi-transparency bit (mode bit 1) blends only
 * where the texel's colour has bit 15 set. Here a palette with any such
 * colour makes the whole material see-through (Green Silo's glass: every
 * colour of palette 481 has it, none of 480's). */
typedef struct tex_key { uint16_t tpage, clut; uint8_t semi; } tex_key;

static int clut_has_stp(const vram *v, uint16_t clut, unsigned colours) {
    const unsigned cx = (clut & 63) * 16, cy = clut >> 6;
    for (unsigned i = 0; i < colours && cx + i < VRAM_W && cy < VRAM_H; ++i)
        if (v->px[cy][cx + i] & 0x8000) return 1;
    return 0;
}

/* Texture page as an indexed PNG with its palette (256 x 256 texels). */
static int write_page(const char *path, const vram *v, tex_key k) {
    const unsigned px = (k.tpage & 15) * 64, py = ((k.tpage >> 4) & 1) * 256, depth = (k.tpage >> 7) & 3;
    const unsigned cx = (k.clut & 63) * 16, cy = k.clut >> 6;
    static uint8_t pixels[256 * 256];
    uint8_t pal[768], alpha[256];
    memset(pal, 0, sizeof pal);
    memset(alpha, 0, sizeof alpha);
    const unsigned colours = depth == 0 ? 16 : 256;
    for (unsigned i = 0; i < colours && cx + i < VRAM_W && cy < VRAM_H; ++i) {
        const unsigned c = v->px[cy][cx + i];
        const unsigned r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        pal[3 * i] = (uint8_t)(r << 3 | r >> 2);
        pal[3 * i + 1] = (uint8_t)(g << 3 | g >> 2);
        pal[3 * i + 2] = (uint8_t)(b << 3 | b >> 2);
        alpha[i] = c == 0 ? 0 : 255;          /* 0x0000 is see-through on the PS1 */
    }
    for (unsigned t = 0; t < 256; ++t)
        for (unsigned u = 0; u < 256; ++u) {
            unsigned idx = 0;
            const unsigned row = py + t;
            if (depth == 0) {
                const unsigned w = px + u / 4;
                if (row < VRAM_H && w < VRAM_W) idx = (v->px[row][w] >> ((u & 3) * 4)) & 15;
            } else {
                const unsigned w = px + u / 2;
                if (row < VRAM_H && w < VRAM_W) idx = (v->px[row][w] >> ((u & 1) * 8)) & 255;
            }
            pixels[t * 256 + u] = (uint8_t)idx;
        }
    return acr_write_png8(path, 256, 256, pixels, pal, alpha);
}

/* Is the page's data there (some VRAM written under it)? */
static int page_loaded(const vram *v, unsigned tpage) {
    const unsigned px = (tpage & 15) * 64, py = ((tpage >> 4) & 1) * 256;
    return v->set[py][px / 64] || v->set[py + 128][px / 64];
}

/* `lights` (NULL: none) gives every face the colour the game lights it with,
 * written on its own copies of the face's points ("v x y z r g b", 0-1 =
 * 0-255; 128 = the texel as it is). */
static int write_textured(const char *dir, const char *name, const char *unpacked, unsigned stage, const chunk *set,
                          const area *ar, unsigned areas, const light_set *lights, uint32_t *faces,
                          uint32_t *textures) {
    *faces = *textures = 0;
    /* The models, by number. */
    const uint8_t *model[256];
    uint32_t model_n[256];
    unsigned nmodels = 0;
    if (set->n < 4) return 1;
    {
        const unsigned count = u16(set->p);
        size_t o = 4;
        for (unsigned k = 0; k < count && k < 256; ++k) {
            if (o + 4 > set->n) break;
            const uint32_t n = u32(set->p + o);
            if (n < 4 || o + n > set->n) break;
            model[k] = n >= 5 ? set->p + o : NULL;
            model_n[k] = n;
            nmodels = k + 1;
            o += n;
        }
    }
    if (!nmodels) return 1;
    static vram v;
    memset(&v, 0, sizeof v);
    {
        char path[1200];
        snprintf(path, sizeof path, "%s/GG/COM/RTIM/%03u.bin", unpacked, stage);
        size_t n = 0;
        uint8_t *d = read_all(path, &n);
        if (d) { load_tims(d, n, &v); free(d); }
    }
    tex_key keys[MAX_TEX];
    unsigned nkeys = 0;
    mat flat[MAX_MATS];
    unsigned nflat = 0;
    char path[1200];
    snprintf(path, sizeof path, "%s/%s.obj", dir, name);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Master of Arena stage models (FDAT 5s+4 chunk %s, textures from RTIM %u),\n"
               "# placed by the area records. Engine world: x = -(game x), y up = -(game y),\n"
               "# z = game z; world units. Materials tNN = texture NN, cRRGGBB = flat colour.\n"
               "# Edge-wall placeholder faces (area flag 0x8A, one flat face) are left out.\n"
               "%s"
               "mtllib %s.mtl\n", !strcmp(name, "sky") ? "3, the sky, around the origin" : !strcmp(name, "far") ? "3, the far plane, around the origin" : "1", stage,
            lights ? "# Lit by the stage's light sets (FDAT 205 chunk 7): each face has its own points,\n"
                     "# coloured as the game lights it (r g b x 255 = the PS1 colour, 128 = texel as is).\n" : "",
            name);
    uint32_t base_v = 1, base_t = 1, nf = 0;
    for (unsigned a = 0; a < areas; ++a) {
        const int m = ar[a].model;
        if (m < 0 || (unsigned)m >= nmodels || !model[m] || model_n[m] < 0x20) continue;
        const chunk mc = { model[m] + 0xC, model_n[m] - 0xC };
        tmd_obj obj[8];
        const unsigned nobj = tmd_objects(&mc, obj, 8);
        const uint8_t *end = mc.p + mc.n;
        for (unsigned oi = 0; oi < nobj; ++oi) {
            const tmd_obj *o = &obj[oi];
            if (!o->nv || (ar[a].edge && placeholder_face(o))) continue;
            fprintf(f, "o area%u-model%d-%u\n", a, m, oi);
            const light_set *ls = lights && ar[a].light < LIGHT_SETS ? &lights[ar[a].light] : NULL;
            if (!ls)
                for (uint32_t k = 0; k < o->nv; ++k) {
                    double w[3];
                    const uint8_t *vv = o->vert + k * 8;
                    place(&ar[a], s16(vv), s16(vv + 2), s16(vv + 4), w);
                    fprintf(f, "v %.2f %.2f %.2f\n", w[0], w[1], w[2]);
                }
            /* The object's normals (8 bytes: x, y, z, pad; 4096 = 1). */
            const uint8_t *nrm = mc.p + 12 + u32(mc.p + 12 + oi * 28 + 8);
            const uint32_t nn = u32(mc.p + 12 + oi * 28 + 12) & 0xFFFF;
            const uint8_t *p = o->prim;
            char cur[32] = "";
            for (uint32_t k = 0; k < o->np; ++k) {
                unsigned n, vi[4], len;
                mat col;
                if (!prim(p, end, &n, vi, &col, &len)) break;
                const uint8_t mode = p[3];
                const uint8_t *w = p + 4;
                p += len;
                int ok = 1;
                for (unsigned j = 0; j < n; ++j) if (vi[j] >= o->nv) ok = 0;
                if (!ok) continue;
                char mname[32];
                int textured = 0;
                if (mode & 4) {
                    tex_key key = { (uint16_t)(u16(w + 6) & 0x1FF), u16(w + 2), 0 };
                    key.semi = (uint8_t)((mode & 2) && clut_has_stp(&v, key.clut, ((key.tpage >> 7) & 3) ? 256 : 16));
                    if (page_loaded(&v, key.tpage)) {
                        unsigned t = 0;
                        while (t < nkeys && (keys[t].tpage != key.tpage || keys[t].clut != key.clut ||
                                             keys[t].semi != key.semi)) ++t;
                        if (t == nkeys && nkeys < MAX_TEX) keys[nkeys++] = key;
                        if (t < nkeys) {
                            snprintf(mname, sizeof mname, "t%02u%s", t, keys[t].semi ? "-semi" : "");
                            textured = 1;
                            for (unsigned j = 0; j < n; ++j)
                                fprintf(f, "vt %.5f %.5f\n", (w[j * 4] + 0.5) / 256.0, 1.0 - (w[j * 4 + 1] + 0.5) / 256.0);
                        }
                    }
                    col.semi = 0;
                }
                if (!textured) {
                    if (mode & 4) { col.r = col.g = col.b = 96; }    /* page not loaded: grey */
                    find_mat(flat, &nflat, col);
                    mat_name(&col, mname, sizeof mname);
                }
                if (strcmp(mname, cur)) { fprintf(f, "usemtl %s\n", mname); snprintf(cur, sizeof cur, "%s", mname); }
                /* TMD quads are in strip order (0 1 2 3 = 0 1 3 2 around). */
                const unsigned order4[4] = { 0, 1, 3, 2 }, order3[3] = { 0, 1, 2 };
                const unsigned *ord = n == 4 ? order4 : order3;
                if (ls) {
                    /* The face normal follows the texture words (lit layout). */
                    uint8_t c[3] = { 128, 128, 128 };
                    const unsigned ni = u16(w + ((mode & 4) ? n : 1) * 4);   /* gouraud: corner 0's */
                    if (!(mode & 1) && ni < nn && nrm + ni * 8 + 6 <= end) {
                        const int16_t nv3[3] = { s16(nrm + ni * 8), s16(nrm + ni * 8 + 2), s16(nrm + ni * 8 + 4) };
                        light_face(ls, ar[a].quarter, nv3, c);
                    }
                    for (unsigned j = 0; j < n; ++j) {
                        double wp[3];
                        const uint8_t *vv = o->vert + vi[ord[j]] * 8;
                        place(&ar[a], s16(vv), s16(vv + 2), s16(vv + 4), wp);
                        fprintf(f, "v %.2f %.2f %.2f %.4f %.4f %.4f\n", wp[0], wp[1], wp[2], c[0] / 255.0, c[1] / 255.0,
                                c[2] / 255.0);
                    }
                }
                fprintf(f, "f");
                for (unsigned j = 0; j < n; ++j) {
                    const unsigned pv = ls ? base_v + j : base_v + vi[ord[j]];
                    if (textured) fprintf(f, " %u/%u", pv, base_t + ord[j]);
                    else fprintf(f, " %u", pv);
                }
                fprintf(f, "\n");
                if (ls) base_v += n;
                if (textured) base_t += n;
                ++nf;
            }
            if (!ls) base_v += o->nv;
        }
    }
    fclose(f);
    snprintf(path, sizeof path, "%s/%s.mtl", dir, name);
    f = fopen(path, "w");
    if (!f) return 0;
    const char *png_name = strcmp(name, "visual") ? name : "texture";   /* visual: texture-NN.png, as before */
    for (unsigned t = 0; t < nkeys; ++t) {
        char png[1200];
        snprintf(png, sizeof png, "%s/%s-%02u.png", dir, png_name, t);
        if (!write_page(png, &v, keys[t])) { fclose(f); return 0; }
        /* Pages shared by a solid and a see-through material are written once each (same picture). */
        fprintf(f, "newmtl t%02u%s\nmap_Kd %s-%02u.png\n", t, keys[t].semi ? "-semi" : "", png_name, t);
    }
    for (unsigned i = 0; i < nflat; ++i) {
        char name[32];
        mat_name(&flat[i], name, sizeof name);
        fprintf(f, "newmtl %s\nKd %.4f %.4f %.4f\n", name, flat[i].r / 255.0, flat[i].g / 255.0, flat[i].b / 255.0);
        if (flat[i].semi) fprintf(f, "d 0.5\n");
    }
    fclose(f);
    *faces = nf;
    *textures = nkeys;
    return 1;
}

/* ---- collision (chunk 7) ----
 * 1,024 pairs of offsets (from the chunk's start), one per model number:
 * vertices (s16 x, y, z, pad) and polygons. Polygons: u16 count, three
 * 32-byte bit tables (x, y, z slices, for the search), then from +0x64
 * 20-byte records: u16 flags (bit 0 = four corners), s16 normal x, y, z
 * (4096 = 1), s32 plane distance (normal . point + d = 0, model units x
 * 4096), u16 corner[4] (byte offset into the vertices in bits 3-14; four
 * corners in strip order). */
static int write_collision(const char *dir, const chunk *c, const area *ar, unsigned areas, uint32_t *polys) {
    char path[1200];
    snprintf(path, sizeof path, "%s/collision.obj", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Master of Arena stage collision (FDAT 5s+4 chunk 7) placed by the area records.\n"
               "# Engine world: x = -(game x), y up = -(game y), z = game z; world units.\n");
    uint32_t base = 1, n_out = 0;
    for (unsigned a = 0; a < areas; ++a) {
        const int m = ar[a].model;
        if (m < 0 || m >= 1024 || c->n < 0x2000) continue;
        const uint32_t va = u32(c->p + m * 8), pb = u32(c->p + m * 8 + 4);
        if (!va || !pb || pb + 0x64 > c->n || va >= c->n) continue;
        const unsigned np = u16(c->p + pb);
        if (pb + 0x64 + np * 20 > c->n) continue;
        /* Corners used, so only those vertices are written. */
        unsigned max_v = 0;
        for (unsigned k = 0; k < np; ++k) {
            const uint8_t *r = c->p + pb + 0x64 + k * 20;
            const unsigned corners = (u16(r) & 1) ? 4 : 3;
            for (unsigned j = 0; j < corners; ++j) {
                const unsigned vi = (u16(r + 12 + 2 * j) & 0x7FF8) / 8;
                if (vi + 1 > max_v) max_v = vi + 1;
            }
        }
        if (va + max_v * 8 > c->n) continue;
        fprintf(f, "o area%u-model%d\n", a, m);
        for (unsigned k = 0; k < max_v; ++k) {
            double w[3];
            const uint8_t *v = c->p + va + k * 8;
            place(&ar[a], s16(v), s16(v + 2), s16(v + 4), w);
            fprintf(f, "v %.2f %.2f %.2f\n", w[0], w[1], w[2]);
        }
        for (unsigned k = 0; k < np; ++k) {
            const uint8_t *r = c->p + pb + 0x64 + k * 20;
            const unsigned corners = (u16(r) & 1) ? 4 : 3;
            unsigned v[4];
            for (unsigned j = 0; j < corners; ++j) v[j] = (u16(r + 12 + 2 * j) & 0x7FF8) / 8;
            /* Four corners are in strip order, as in the TMD (0 1 3 2 around). */
            if (corners == 4) fprintf(f, "f %u %u %u %u\n", base + v[0], base + v[1], base + v[3], base + v[2]);
            else fprintf(f, "f %u %u %u\n", base + v[0], base + v[1], base + v[2]);
            ++n_out;
        }
        base += max_v;
    }
    fclose(f);
    *polys = n_out;
    return 1;
}

/* The same collision as the game keeps it, for the engine's port of the
 * game's own box sweep (docs/research/gen1-stages.md, "Walls and floors"):
 * game axes (x not mirrored, y down), model units, every polygon's raw
 * fields (flags, normal, plane distance, the four corner words with their
 * low flag bits), and the areas that place each model.
 *
 *   area <minx> <miny> <minz> <maxx> <maxy> <maxz> <cx> <cy> <cz> <quarter> <model>
 *   model <number> <vertices> <polygons>
 *   v <x> <y> <z>
 *   p <flags> <nx> <ny> <nz> <d> <c0> <c1> <c2> <c3>                          */
static int write_collision_game(const char *dir, const chunk *c, const area *ar, unsigned areas) {
    char path[1200];
    snprintf(path, sizeof path, "%s/collision.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Master of Arena stage collision as the game keeps it (FDAT 5s+4 chunks 7 and 8).\n"
               "# Game axes (x not mirrored, y down). area: box (world units), centre, quarter\n"
               "# turns, model. model: its vertices (model units, 4 a world unit) and polygons\n"
               "# (flags, normal x 4096, plane distance, the four raw corner words).\n");
    static uint8_t used[1024];
    memset(used, 0, sizeof used);
    for (unsigned a = 0; a < areas; ++a) {
        fprintf(f, "area %d %d %d %d %d %d %d %d %d %u %d\n", ar[a].min[0], ar[a].min[1], ar[a].min[2],
                ar[a].max[0], ar[a].max[1], ar[a].max[2], ar[a].centre[0], ar[a].centre[1], ar[a].centre[2],
                ar[a].quarter, ar[a].model);
        if (ar[a].model >= 0 && ar[a].model < 1024) used[ar[a].model] = 1;
    }
    for (unsigned m = 0; m < 1024 && c->n >= 0x2000; ++m) {
        if (!used[m]) continue;
        const uint32_t va = u32(c->p + m * 8), pb = u32(c->p + m * 8 + 4);
        if (!va || !pb || pb + 0x64 > c->n || va >= c->n) continue;
        const unsigned np = u16(c->p + pb);
        if (pb + 0x64 + np * 20 > c->n) continue;
        unsigned max_v = 0;
        for (unsigned k = 0; k < np; ++k) {
            const uint8_t *r = c->p + pb + 0x64 + k * 20;
            const unsigned corners = (u16(r) & 1) ? 4 : 3;
            for (unsigned j = 0; j < corners; ++j) {
                const unsigned vi = (u16(r + 12 + 2 * j) & 0x7FF8) / 8;
                if (vi + 1 > max_v) max_v = vi + 1;
            }
        }
        if (va + max_v * 8 > c->n) continue;
        fprintf(f, "model %u %u %u\n", m, max_v, np);
        for (unsigned k = 0; k < max_v; ++k) {
            const uint8_t *v = c->p + va + k * 8;
            fprintf(f, "v %d %d %d\n", s16(v), s16(v + 2), s16(v + 4));
        }
        for (unsigned k = 0; k < np; ++k) {
            const uint8_t *r = c->p + pb + 0x64 + k * 20;
            fprintf(f, "p %u %d %d %d %ld %u %u %u %u\n", u16(r), s16(r + 2), s16(r + 4), s16(r + 6),
                    (long)(int32_t)u32(r + 8), u16(r + 12), u16(r + 14), u16(r + 16), u16(r + 18));
        }
    }
    fclose(f);
    return 1;
}

/* ---- out-of-area boxes (stage objects, chunk 10, and the stage code) ----
 * Chunk 10 holds the stage objects the arena engine sets up at load
 * (0x80079798): records of 32 bytes, s16 x, y, z, s16 kind at +6 (-1 =
 * none), and 16 bytes at +0x10 that land at the object's +0x22 in RAM. A
 * kind k calls the stage code's creator (FDAT 5s+2, loaded at 0x8009EFE8;
 * word 40 + k of its table). On Garden Plaza, Night City and Ocean Platform
 * one kind's creator starts the box handler (0x8009F364 / 0x8009F490): the
 * box is the object's position plus signed bytes x 256 at +0x22..+0x24
 * (min) and +0x25..+0x27 (max), worked out in 16 bits, and the byte at
 * +0x28 is the bit an AC inside it sets in its player block +0x08 (ends
 * included). The engine's end check (0x800528E4) takes "+0x08 & 7 == 1" as
 * out of area: inside box 0, outside boxes 1 and 2. Green Silo's code has no
 * box handler (enclosed: nothing to leave). The handler is found by its
 * code: the six box bytes and the bit read from the object, then both
 * player blocks (0x80045198).
 *
 * Link-only stages (no arena code: 26, 30-32, 34, 35, 38) are read from
 * their link code instead (FDAT 5s+0, loaded at 0x80098E40, the same table
 * and creators 0x61A8 lower). Its handler is the same routine with the
 * object in s0 and the two players taken from the link's pointers
 * (lw a0, -0x155C / -0x1558 at 0x80040000). Snow Bunkers' (32) link code is
 * Garden Plaza's word for word but for the table, so it has the same boxes
 * (read 2026-12-02). */

#define CODE_BASE    (acr_moa_info()->stage_code_base)   /* US 0x8009EFE8, JP 0x8009F008 (2026-12-04) */
#define PP_CODE_BASE 0x800956F0u   /* Project Phantasma's arena engine loads stage code here, */
#define PP_VS_BASE   0x8008F5D0u   /* its VS engine here */
#define PP_LINK_BASE 0x800904B0u   /* and its link engine here */
#define LINK_BASE    (acr_moa_info()->link_base)         /* US 0x80098E40, JP 0x80098E50 */
#define MISSION_BASE (acr_moa_info()->mission_base)      /* a mission's code (FDAT 5m): US 0x800A0DD0, JP 0x800A0DD8 */
#define OBJ_RECORDS  128u
#define OBJ_SIZE     32u

typedef struct oa_box { int lo[3], hi[3]; unsigned bit; } oa_box;

static int is_box_handler(const uint8_t *code, size_t n, uint32_t base, uint32_t addr) {
    if (addr < base || addr - base >= n) return 0;
    unsigned seen = 0;
    for (size_t o = addr - base; o + 4 <= n && o < addr - base + 0x200; o += 4) {
        const uint32_t w = u32(code + o);
        if (w >= 0x92220022u && w <= 0x92220027u) seen |= 1u << (w - 0x92220022u);   /* lbu v0, 0x22..0x27(s1) */
        if (w >= 0x92020022u && w <= 0x92020027u) seen |= 1u << (w - 0x92020022u);   /* link: (s0) */
        if (w == 0x92260028u || w == 0x92060028u) seen |= 0x40;                         /* lbu a2, 0x28(s1 / s0) */
        if (w == 0x26105198u || w == 0x8C44EAA4u) seen |= 0x80;                         /* addiu s0, s0, 0x5198; link: lw a0, -0x155C(v0) */
        if (w == acr_moa_info()->box_add || w == acr_moa_info()->box_link_lw) seen |= 0x80;   /* the same on the Japanese disc (0x51B8, -0x153C) */
        if (w == 0x261024E8u || w == 0x261019B0u || w == 0x8C44BD04u) seen |= 0x80;                       /* Project Phantasma: addiu s0, s0, 0x24E8 (0x19B0: the older code left on its non-arena stages; link: lw a0, -0x42FC(v0)) */
        if (w == 0x03E00008u) break;                                                    /* jr ra */
    }
    return seen == 0xFF;
}

/* The task a creator starts: lui v1, 0x800A (Project Phantasma: 0x8009)
 * then addiu v1, v1, imm. */
static uint32_t creator_task(const uint8_t *code, size_t n, uint32_t base, uint32_t addr) {
    if (addr < base || addr - base >= n) return 0;
    for (size_t o = addr - base; o + 8 <= n && o < addr - base + 0x40; o += 4) {
        const uint32_t hi = u32(code + o);
        if ((hi == 0x3C03800Au || hi == 0x3C038009u) && (u32(code + o + 4) & 0xFFFF0000u) == 0x24630000u)
            return ((hi & 0xFFFFu) << 16) + (uint32_t)(int32_t)(int16_t)(u32(code + o + 4) & 0xFFFF);
    }
    return 0;
}

static unsigned read_out_of_area(const uint8_t *code, size_t code_n, uint32_t base, const chunk *objs, oa_box *out,
                                 unsigned max) {
    if (!code || code_n < 0x200 || objs->n < OBJ_RECORDS * OBJ_SIZE) return 0;
    unsigned n = 0;
    for (unsigned r = 0; r < OBJ_RECORDS && n < max; ++r) {
        const uint8_t *p = objs->p + r * OBJ_SIZE;
        const int kind = s16(p + 6);
        if (kind < 0 || 40u + (unsigned)kind >= 64u) continue;
        const uint32_t creator = u32(code + (40u + (unsigned)kind) * 4u);
        if (!creator || !is_box_handler(code, code_n, base, creator_task(code, code_n, base, creator))) continue;
        int lo[3], hi[3];
        for (int k = 0; k < 3; ++k) {
            const uint16_t c = u16(p + 2 * k);
            lo[k] = (int16_t)(uint16_t)(c + (int8_t)p[16 + k] * 256);
            hi[k] = (int16_t)(uint16_t)(c + (int8_t)p[19 + k] * 256);
        }
        /* Engine axes: x mirrored. */
        oa_box b = { { -hi[0], lo[1], lo[2] }, { -lo[0], hi[1], hi[2] }, p[22] };
        out[n++] = b;
    }
    return n;
}

/* ---- points (chunk 13): 40-byte records; 1 and 2 are the two starts ---- */

static int write_toml(const char *dir, unsigned stage, const chunk *pts, const area *ar, unsigned areas,
                      uint32_t faces, uint32_t polys, const oa_box *oa, unsigned noa) {
    char path[1200];
    snprintf(path, sizeof path, "%s/stage.toml", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    const char *name = acr_moa_stage_name(stage);
    if (stage >= ACR_PP_FIGHT_FIRST)
        fprintf(f, "# Project Phantasma fight stage %u (its FDAT %u). Engine world units; y is down as in\n"
                   "# the game, x mirrored (x = -(game x)).\n", stage - ACR_PP_STAGE_BASE, (stage - ACR_PP_STAGE_BASE) * 5 + 4);
    else if (stage >= ACR_PP_STAGE_BASE)
        fprintf(f, "# Project Phantasma mission map %u (its FDAT %u). Engine world units; y is down as in\n"
                   "# the game, x mirrored (x = -(game x)).\n", stage - ACR_PP_STAGE_BASE, (stage - ACR_PP_STAGE_BASE) * 5 + 4);
    else
    fprintf(f, "# Master of Arena stage %u (FDAT %u). Engine world units; y is down as in the\n"
               "# game (the floor of Green Silo is at -662), x mirrored (x = -(game x)).\n",
            stage, stage * 5 + 4);
    const int mission_ = stage < 20 || (stage >= ACR_PP_STAGE_BASE && stage < ACR_PP_STAGE_BASE + ACR_PP_STAGE_MAPS);
    if (mission_)
        fprintf(f, "# A mission map. Its two start records are the arena's; missions don't use\n"
                   "# them as drops (some sit side by side or off the floor).\n");
    fprintf(f, "id = %u\nname = \"%s\"\nkind = \"%s\"\n", stage, name ? name : "", mission_ ? "mission" : "arena");
    fprintf(f, "visual_faces = %u\ncollision_polygons = %u\nareas = %u\n", (unsigned)faces, (unsigned)polys, areas);
    /* Starts: x, y, z, facing (4096 a turn; the engine's facing, which the
     * mirror leaves as it is). */
    for (unsigned k = 1; k <= 2; ++k) {
        if (pts->n < (k + 1) * POINT_SIZE) break;
        const uint8_t *r = pts->p + k * POINT_SIZE;
        fprintf(f, "start_%u = [%d, %d, %d, %u]\n", k, -s16(r), s16(r + 2), s16(r + 4), (unsigned)(u16(r + 10) & 4095));
    }
    /* Area boxes (engine x): min x, y, z, max x, y, z, model, quarter turns. */
    fprintf(f, "area_boxes = [\n");
    for (unsigned a = 0; a < areas; ++a)
        fprintf(f, "  [%d, %d, %d, %d, %d, %d, %d, %u],\n", -ar[a].max[0], ar[a].min[1], ar[a].min[2],
                -ar[a].min[0], ar[a].max[1], ar[a].max[2], ar[a].model, ar[a].quarter);
    fprintf(f, "]\n");
    /* Out-of-area boxes (engine x): min x, y, z, max x, y, z, bit. Out of
     * area = inside the bit 0 box and outside the bit 1 and bit 2 boxes. */
    if (noa) {
        fprintf(f, "out_of_area = [\n");
        for (unsigned i = 0; i < noa; ++i)
            fprintf(f, "  [%d, %d, %d, %d, %d, %d, %u],\n", oa[i].lo[0], oa[i].lo[1], oa[i].lo[2],
                    oa[i].hi[0], oa[i].hi[1], oa[i].hi[2], oa[i].bit);
        fprintf(f, "]\n");
    }
    fclose(f);
    return 1;
}

/* ---- the sky (chunk 3) ----
 * Chunk 3 is a model set loaded at model slot 0xA0, drawn by the arena
 * engine's stage-object routine (0x800932B4: slot 0xA0 + the object's
 * +6). Green Silo's entry 1 is a textured, unlit sphere of radius 4,096
 * around its origin (42 points, 80 faces, page (640, 0), palette row
 * 485): the sky. Ocean Platform's are a small object and a flat sea, not
 * spheres. Written as sky.obj around the origin; the engine draws it
 * around the eye, behind everything (how the game places it is not read
 * yet). Only models that are spheres around their origin count. */
/* want_plane 0: spheres around their origin (skies); 1: flat planes over
 * 20,000 model units across at the origin's height: Ocean Platform's sea
 * and Garden Plaza's grass, 11,750 world units square, see-through (mode
 * 0x2E). How the game places them isn't read; the engine tiles them out
 * to the horizon under the stage. Written as far.obj. */
static unsigned chunk3_areas(const chunk *set, area *out, unsigned max, int want_plane) {
    if (set->n < 4) return 0;
    const unsigned count = u16(set->p);
    size_t o = 4;
    unsigned n = 0;
    for (unsigned k = 0; k < count && n < max; ++k) {
        if (o + 4 > set->n) break;
        const uint32_t sz = u32(set->p + o);
        if (sz < 4 || o + sz > set->n) break;
        if (sz >= 0x20) {
            const chunk mc = { set->p + o + 0xC, sz - 0xC };
            tmd_obj obj[1];
            if (tmd_objects(&mc, obj, 1) == 1 && obj[0].nv >= 12) {
                double lo = 1e18, hi = 0, c[3] = { 0, 0, 0 };
                for (uint32_t i = 0; i < obj[0].nv; ++i) {
                    const uint8_t *vv = obj[0].vert + i * 8;
                    const double x = s16(vv), y = s16(vv + 2), z = s16(vv + 4), r = sqrt(x * x + y * y + z * z);
                    if (r < lo) lo = r;
                    if (r > hi) hi = r;
                    c[0] += x; c[1] += y; c[2] += z;
                }
                const double off = sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]) / obj[0].nv;
                int ylo = 32767, yhi = -32768, xlo = 32767, xhi = -32768;
                for (uint32_t i = 0; i < obj[0].nv; ++i) {
                    const int x = s16(obj[0].vert + i * 8), y = s16(obj[0].vert + i * 8 + 2);
                    if (y < ylo) ylo = y;
                    if (y > yhi) yhi = y;
                    if (x < xlo) xlo = x;
                    if (x > xhi) xhi = x;
                }
                const int plane = ylo == 0 && yhi == 0 && xhi - xlo > 20000;
                if (want_plane ? plane : (hi > 0 && lo > hi * 0.9 && off < hi * 0.05)) {
                    area a;
                    memset(&a, 0, sizeof a);
                    a.model = (int16_t)k;
                    out[n++] = a;
                }
            }
        }
        o += sz;
    }
    return n;
}

/* ---- map sections (for mission specs: who exists where) ----
 *
 * Every used record of chunk 8 (a record whose +0x06 and +0x1E aren't -1,
 * as the area loader 0x80077A00 reads them), with the box the missions
 * engine tests the player against (0x80074040: +0x00..+0x0C, game axes),
 * its centre (+0x10), its flags (file +0x28; RAM +0x30: bit 9 never the
 * player's section, bit 14 weak) and its link list (the first +0x26 words
 * of its list in the tail; bit 15 = also that section's links, bits 0-8 the
 * section). Game section numbers (not the importer's area numbers).
 *
 *   section <n> <flags> <lo x y z> <hi x y z> <centre x y z> <links> <link...> */
static int write_sections(const char *dir, const chunk *c8) {
    char path[1200];
    snprintf(path, sizeof path, "%s/sections.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Map sections (FDAT 5s+4 chunk 8): section <n> <flags> <lo x y z> <hi x y z> <centre x y z>\n"
               "#   <links> <link...>  (game axes, y down; links: bits 0-8 a section, bit 15 its links too)\n");
    if (c8->n < AREAS * AREA_SIZE) { fclose(f); return 1; }
    const uint8_t *tail = c8->p + AREAS * AREA_SIZE;
    const size_t tail_n = c8->n - AREAS * AREA_SIZE;
    size_t p = 0;
    for (unsigned i = 0; i < AREAS; ++i) {
        const uint8_t *r = c8->p + i * AREA_SIZE;
        if (s16(r + 6) == -1 || s16(r + 0x1E) == -1) continue;
        const unsigned links = (unsigned)(s16(r + 0x26) + s16(r + 0x0E)), words = r[0x30];
        if (p + 2u * (links + words) > tail_n) break;
        const uint8_t *link = tail + p;
        p += 2u * (links + words);
        const int own = s16(r + 0x26) > 0 ? s16(r + 0x26) : 0;
        fprintf(f, "section %u %u %d %d %d %d %d %d %d %d %d %d", i, u32(r + 0x28), s16(r), s16(r + 2), s16(r + 4),
                s16(r + 8), s16(r + 10), s16(r + 12), s16(r + 0x10), s16(r + 0x12), s16(r + 0x14), own);
        for (int k = 0; k < own; ++k) fprintf(f, " %u", u16(link + 2 * k));
        fprintf(f, "\n");
    }
    return fclose(f) == 0;
}

/* ---- event points (map block 9 = file chunk 10, classes = block 8 = chunk 9) ----
 *
 * 128 records of 32 bytes: s16 x y z, s16 type at +6 (-1 = none), 8 bytes
 * unread, then +16..+29 the point's two events (or, for zones and exit
 * boxes, signed box limits in +16..+21). The type indexes the map's own
 * class table (chunk 9: u32 count, 24-byte records: u16 flags, radius,
 * height, class). Appended to sections.txt:
 *
 *   point <n> <type> <class> <flags> <radius> <height> <x y z> <14 bytes from +16>
 *
 * Game axes. Missions use them as exit boxes, pickups, route points and
 * watchers (mission-spec.md 3.2, missions.md "Event points"). */
static int write_points(const char *dir, const chunk *cls, const chunk *pts) {
    char path[1200];
    snprintf(path, sizeof path, "%s/sections.txt", dir);
    FILE *f = fopen(path, "a");
    if (!f) return 0;
    if (pts->n >= OBJ_RECORDS * OBJ_SIZE) {
        const unsigned ncls = cls->n >= 4 ? u32(cls->p) : 0;
        for (unsigned i = 0; i < OBJ_RECORDS; ++i) {
            const uint8_t *r = pts->p + i * OBJ_SIZE;
            const int type = s16(r + 6);
            if (type < 0) continue;
            unsigned fl = 0, rad = 0, hei = 0, kl = 0;
            if ((unsigned)type < ncls && 4 + 24u * ((unsigned)type + 1) <= cls->n) {
                const uint8_t *c = cls->p + 4 + 24u * (unsigned)type;
                fl = u16(c); rad = u16(c + 2); hei = u16(c + 4); kl = u16(c + 6);
            }
            fprintf(f, "point %u %d %u %u %u %u %d %d %d", i, type, kl, fl, rad, hei, s16(r), s16(r + 2), s16(r + 4));
            for (int k = 16; k < 30; ++k) fprintf(f, " %u", r[k]);
            fprintf(f, "\n");
        }
    }
    return fclose(f) == 0;
}

/* ---- moving map parts (doors) ----
 *
 * The mission engine's area loader (FDAT 207 0x80077A9C-0x80077CFC) copies
 * the 52-byte records into 64-byte slots, then walks chunk 8's tail (after
 * the 512 records) record by record, skipping records whose +0x06 or model
 * (+0x1E) is -1: each takes (+0x26 + +0x0E) u16 area numbers (its link
 * list) and then (byte +0x30) u16 words of gimmick data. Byte +0x31, if not
 * 255, picks a set-up function from the map code's table (FDAT 5s+0 +96,
 * loaded at 0x800A0DD0). The one most maps share (map 0: 0x800A2600) makes
 * a 26-byte controller (`li a0, 26` before 0x80077D28): a door. Its data:
 * u16 speed, u16 distance, then bytes +6 radio line while locked, +7 axis
 * (0-3 a quarter turn added to the area's, 4 up), +8 / +9 open / close
 * sounds, +10 stays open, +11 opens when the player comes near. Area
 * numbers in the file are the importer's (records with an all-zero box
 * left out); the game's own number is kept too.
 *
 *   door <area> <game area> <quarter> <cx> <cy> <cz> <size xz> <size y>
 *        <speed> <distance> <b6> <b7> <b8> <b9> <b10> <b11> <partners> <area>...
 *
 * Game axes (x not mirrored, y down), world units. */
static int write_gimmicks(const char *dir, const chunk *c8, const uint8_t *code, size_t code_n, unsigned base_areas,
                          area *wreck, unsigned *nwreck, unsigned max_wreck) {
    *nwreck = 0;
    char path[1200];
    snprintf(path, sizeof path, "%s/gimmicks.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Moving map parts (FDAT 5s+4 chunk 8 and its tail; the map code's set-up table).\n"
               "# door <area> <game area> <quarter> <cx> <cy> <cz> <size xz> <size y> <speed> <distance>\n"
               "#      <locked radio> <axis> <open sound> <close sound> <stays open> <opens near>\n"
               "#      <partners> <partner areas...>  (game axes, y down)\n"
               "# breakable <area> <game area> <cx> <cy> <cz> <size xz> <size y> <hp> <event kind> <event a> <event b>\n"
               "#      <box top y> <box bottom y> <event c> <event d> <wreck area>\n"
               "#      (wreck area: the area that takes its place when it breaks, -1 none or a wreck of the same\n"
               "#      model; the importer adds it after the map's own areas, kept out of sight until then)\n"
               "#      (its stored event, run when it breaks: kind 1 unlocks a doors from game area b and shows\n"
               "#      line c; 9 calls the mission's hook with b; 10 shows c and sends command d to a areas from b)\n"
               "# lift <area> <game area> <cx> <cy> <cz> <size xz> <size y> <speed> <y a> <y b> <way> <x a> <z a>\n"
               "#      <x b> <z b> <move sound> <stop sound> <flip sound>\n"
               "# button <area> <game area> <cx> <cy> <cz> <size xz> <size y> <lift game area> <sound>\n"
               "# ship <area> <game area> <cx> <cy> <cz> <size x> <size y> <size z> <lo x y z> <hi x y z>\n"
               "#      <top speed x y z> <speed up x y z>\n");
    if (c8->n < AREAS * AREA_SIZE || !code || code_n < 128) { fclose(f); return 1; }
    int16_t compact[AREAS];
    for (unsigned i = 0, n = 0; i < AREAS; ++i) {
        const uint8_t *r = c8->p + i * AREA_SIZE;
        int zero = 1;
        for (int k = 0; k < 3; ++k) if (s16(r + 2 * k) || s16(r + 8 + 2 * k)) zero = 0;
        compact[i] = zero ? -1 : (int16_t)n++;
    }
    const uint8_t *tail = c8->p + AREAS * AREA_SIZE;
    const size_t tail_n = c8->n - AREAS * AREA_SIZE;
    size_t p = 0;
    for (unsigned i = 0; i < AREAS; ++i) {
        const uint8_t *r = c8->p + i * AREA_SIZE;
        if (s16(r + 6) == -1 || s16(r + 0x1E) == -1) continue;
        const unsigned links = (unsigned)(s16(r + 0x26) + s16(r + 0x0E)), words = r[0x30];
        if (p + 2u * (links + words) > tail_n) break;
        const uint8_t *link = tail + p, *g = tail + p + 2u * links;
        p += 2u * (links + words);
        const unsigned h = r[0x31];
        if (h == 255 || compact[i] < 0 || words < 1) continue;
        const uint32_t fn = u32(code + 96 + 4 * (h & 7));
        if (fn < MISSION_BASE || fn - MISSION_BASE + 24 > code_n) continue;
        const int sx0 = s16(r + 0x20) - s16(r + 0x18), sy0 = s16(r + 0x22) - s16(r + 0x1A),
                  sz0 = s16(r + 0x24) - s16(r + 0x1C);
        if (u32(code + (fn - MISSION_BASE) + 20) == 0x00002021u && u32(code + (fn - MISSION_BASE) + 16) == acr_moa_info()->jal_object &&
            fn - MISSION_BASE + 32 <= code_n) {
            /* No controller (li a0, 0): map 0's generator kind (set-up
             * 0x800A2A14, handler 0x800A2804). Its handler takes message
             * 0x8000 (damage), counts data +0 down and, at 0, breaks the
             * area and sends (+6, +7) to game area +8 (0x80090934). */
            const uint32_t hi = u32(code + (fn - MISSION_BASE) + 24), lo = u32(code + (fn - MISSION_BASE) + 28);
            if ((hi >> 16) == 0x3C03u && (lo >> 16) == 0x2463u) {
                const uint32_t hfn = ((hi & 0xFFFFu) << 16) + (uint32_t)(int32_t)(int16_t)(lo & 0xFFFFu);
                /* A lift's call button (map 18 set-up 0x800A2248, handler
                 * 0x800A1ECC): 0x8100 from the player flips the lift on
                 * its link [0]; sound data +0 (byte). */
                if (hfn >= MISSION_BASE && hfn - MISSION_BASE + 0x40 <= code_n &&
                    u32(code + (hfn - MISSION_BASE) + 16) == 0x34028100u &&
                    u32(code + (hfn - MISSION_BASE) + 0x40) == 0x8CE20028u && links >= 1) {
                    fprintf(f, "button %d %u %d %d %d %d %d %u %u\n", compact[i], i, s16(r + 0x10), s16(r + 0x12),
                            s16(r + 0x14), sz0 > sx0 ? sz0 : sx0, sy0, u16(link), g[0]);
                    continue;
                }
                if (hfn >= MISSION_BASE && hfn - MISSION_BASE + 0x200 <= code_n &&
                    u32(code + (hfn - MISSION_BASE) + 20) == 0x34028000u) {
                    int sends = 0;
                    for (unsigned k = 0; k < 0x200; k += 4)
                        if (u32(code + (hfn - MISSION_BASE) + k) == acr_moa_info()->jal_send) sends = 1;
                    /* Its stored event (data +6: kind, a, u16 b, c, d), run
                     * through the dispatcher 0x80090934 when it breaks: 1
                     * unlocks a doors from b and shows line c (map 0's
                     * generator, map 2's gate locks), 9 calls the mission's
                     * hook with b (map 2's production line, area 143), 10
                     * shows c and sends command d to a areas from b; kind 0
                     * just breaks (map 1's submarine hull, 54-56). 0xFFFF
                     * HP: can't break. */
                    const unsigned kind = g[6];
                    const int known = kind <= 1 || kind == 9 || kind == 10;
                    const int areas = kind == 1 || kind == 10;
                    if (sends && words >= 5 && known && u16(g) != 0xFFFFu && (!areas || u16(g + 8) < AREAS)) {
                        /* Its wreck (the breaking routine 0x800A2A30, m4 / m11 / m1): data +0x10, if
                         * not 0, is the model the area becomes, in the box data +0x14..+0x23 (min x y z,
                         * pad, max x y z, pad, as the record's own +0 / +8); its centre and turn stay. */
                        int wa = -1;
                        /* Map 1's hull pieces become the same model in the same box: nothing to swap
                         * (and the hull rides its ship), so only a different model gets a wreck area. */
                        if (words >= 18 && s16(g + 0x10) > 0 && s16(g + 0x10) != s16(r + 0x1E) && *nwreck < max_wreck) {
                            area *w = &wreck[*nwreck];
                            for (int k = 0; k < 3; ++k) {
                                w->min[k] = s16(g + 0x14 + 2 * k);
                                w->max[k] = s16(g + 0x1C + 2 * k);
                                w->centre[k] = s16(r + 0x10 + 2 * k);
                            }
                            w->quarter = (uint8_t)((u16(r + 0x16) >> 10) & 3);
                            w->model = s16(g + 0x10);
                            w->light = r[0x28];
                            w->edge = 0;
                            wa = (int)(base_areas + (*nwreck)++);
                        }
                        fprintf(f, "breakable %d %u %d %d %d %d %d %u %u %u %u %d %d %u %u %d\n", compact[i], i, s16(r + 0x10),
                                s16(r + 0x12), s16(r + 0x14), sz0 > sx0 ? sz0 : sx0, sy0, u16(g), kind, g[7],
                                kind ? u16(g + 8) : 0u, s16(r + 0x1A), s16(r + 0x22), words >= 6 ? g[10] : 0u,
                                words >= 6 ? g[11] : 0u, wa);
                    }
                }
            }
            continue;
        }
        /* li a0, 12 with data +7 -> state, data +0 << 5 -> top speed: a
         * lift (map 18 set-up 0x800A21B0, tick 0x800A1F44, messages
         * 0x800A1E54; the same code on maps 1, 5, 7, 9, 16, 18, 19). Data:
         * u16 speed, s16 y a / y b (the centre's y at either end), byte +7
         * way (0 toward a, 1 toward b), +8 / +9 / +10 move / stop / flip
         * sounds, s16 +12 / +14 x / z at a, +16 / +18 at b. */
        if (u32(code + (fn - MISSION_BASE) + 20) == 0x2404000Cu && fn - MISSION_BASE + 0x5C <= code_n &&
            u32(code + (fn - MISSION_BASE) + 0x3C) == 0x90630007u && u32(code + (fn - MISSION_BASE) + 0x58) == 0x00031940u) {
            if (words >= 10)
                fprintf(f, "lift %d %u %d %d %d %d %d %u %d %d %u %d %d %d %d %u %u %u\n", compact[i], i, s16(r + 0x10),
                        s16(r + 0x12), s16(r + 0x14), sz0 > sx0 ? sz0 : sx0, sy0, u16(g), s16(g + 2), s16(g + 4), g[7],
                        s16(g + 12), s16(g + 14), s16(g + 16), s16(g + 18), g[8], g[9], g[10]);
            continue;
        }
        /* li a0, 28 with the abs() of data +0: a ship (map 1 set-up
         * 0x800A4F34, tick 0x800A499C; map 6 too). Per axis: speed += data
         * +6.. (speed up), held within data +0.. (top speed), moved by it;
         * the speed-up turns round once the centre passes the record's
         * +0 / +8 box (low / high). */
        if (u32(code + (fn - MISSION_BASE) + 20) == 0x2404001Cu && fn - MISSION_BASE + 0x50 <= code_n &&
            u32(code + (fn - MISSION_BASE) + 0x4C) == 0x04610002u) {
            if (words >= 6) {
                fprintf(f, "ship %d %u %d %d %d %d %d %d %d %d %d %d %d %d", compact[i], i, s16(r + 0x10), s16(r + 0x12),
                        s16(r + 0x14), sx0, sy0, sz0, s16(r), s16(r + 2), s16(r + 4), s16(r + 8), s16(r + 10), s16(r + 12));
                for (int k = 0; k < 6; ++k) fprintf(f, " %d", s16(g + 2 * k));
                fputc('\n', f);
            }
            continue;
        }
        if (words < 6 || u32(code + (fn - MISSION_BASE) + 20) != 0x2404001Au) continue;   /* li a0, 26: a door */
        const int sx = s16(r + 0x20) - s16(r + 0x18), sy = s16(r + 0x22) - s16(r + 0x1A),
                  sz = s16(r + 0x24) - s16(r + 0x1C);
        const unsigned partners = (unsigned)s16(r + 0x26);
        fprintf(f, "door %d %u %u %d %d %d %d %d %u %d %u %u %u %u %u %u %u", compact[i], i,
                (unsigned)((u16(r + 0x16) >> 10) & 3), s16(r + 0x10), s16(r + 0x12), s16(r + 0x14),
                sz > sx ? sz : sx, sy, u16(g), s16(g + 2), g[6], g[7], g[8], g[9], g[10], g[11],
                partners > 1 ? partners - 1 : 0);
        /* The link list: [0] the area behind the door (hidden while it is
         * shut), [1..] the door's other pieces, moved with it. */
        for (unsigned k = 1; k < partners && k < links; ++k) {
            const unsigned a = u16(link + 2 * k);
            fprintf(f, " %d", a < AREAS ? compact[a] : -1);
        }
        fputc('\n', f);
    }
    fclose(f);
    return 1;
}

/* One stage: FDAT 5s+4 (with its code, 5s+2, for the out-of-area boxes)
 * and RTIM s from `unpacked_dir`, written as <out_dir>/<id>. Project
 * Phantasma's mission maps lack Master of Arena's first chunk (an 80-byte
 * header): `pp` adds an empty one so the chunks line up (2026-11-27).
 * Returns 1 written, 0 failed (err set), -1 not there. */
/* pp: 0 Master of Arena, 1 Project Phantasma, 2 Armored Core (AC1, 2026-12-08: its mission
 * maps are FDAT 2s+1 in Phantasma's layout, textures RTIM s; no arena code, so no
 * out-of-area boxes are read for them). */
static int export_one(const char *unpacked_dir, unsigned s, unsigned id, int pp, const char *out_dir,
                      const light_set *lights, unsigned nlights, char *err, size_t err_size) {
    static area ar[AREAS];
    char path[1200];
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, pp == 2 ? s * 2 + 1 : s * 5 + 4);
    size_t size = 0;
    uint8_t *d = read_all(path, &size);
    if (!d) return -1;
    if (pp) {
        uint8_t *e = malloc(size + 4);
        if (!e) { free(d); return -1; }
        memset(e, 0, 4);
        memcpy(e + 4, d, size);
        free(d);
        d = e;
        size += 4;
    }
    chunk ch[CHUNKS];
    if (!split(d, size, ch)) { free(d); return -1; }
    const unsigned areas = read_areas(&ch[8], ar);
    if (!areas) { free(d); return -1; }
    char dir[1200];
    snprintf(dir, sizeof dir, "%s/%02u", out_dir, id);
    uint32_t faces = 0, polys = 0, tfaces = 0, textures = 0;
    oa_box oa[8];
    unsigned noa = 0;
    if (pp != 2) {
        char cpath[1200];
        snprintf(cpath, sizeof cpath, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, s * 5 + 2);
        size_t cn = 0;
        uint8_t *code = read_all(cpath, &cn);
        noa = read_out_of_area(code, cn, pp ? PP_CODE_BASE : CODE_BASE, &ch[10], oa, 8);
        free(code);
        /* Project Phantasma's stages outside its arena list (22, 26, 27, 31, ...) carry an
         * older arena file with a stale table: their VS code, else their link code, has
         * the boxes (2026-12-03). */
        for (unsigned k = 1; pp && s >= 20 && !noa && k <= 2; ++k) {
            snprintf(cpath, sizeof cpath, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, s * 5 + (k == 1 ? 1u : 0u));
            code = read_all(cpath, &cn);
            noa = read_out_of_area(code, cn, k == 1 ? PP_VS_BASE : PP_LINK_BASE, &ch[10], oa, 8);
            free(code);
        }
        if (!cn && s >= 20 && !pp) {   /* no arena code: a link-only stage, read its link code */
            snprintf(cpath, sizeof cpath, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, s * 5);
            code = read_all(cpath, &cn);
            noa = read_out_of_area(code, cn, LINK_BASE, &ch[10], oa, 8);
            free(code);
        }
    }
    /* Mission maps: the moving parts first, so the breakables' wrecks join the areas
     * (after the map's own, which keep their numbers) and get drawn and solid. */
    unsigned all = areas;
    if (s < 20 && !pp) {
        char cpath[1200];
        snprintf(cpath, sizeof cpath, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, s * 5);
        size_t cn = 0;
        uint8_t *code = read_all(cpath, &cn);
        unsigned nw = 0;
        const int ok = make_dir(dir) && write_gimmicks(dir, &ch[8], code, cn, areas, ar + areas, &nw, AREAS - areas);
        free(code);
        if (!ok) {
            free(d);
            set_err(err, err_size, "cannot write the stage files in", dir);
            return 0;
        }
        all = areas + nw;
    }
    if (!make_dir(dir) || !write_visual(dir, &ch[4], ar, all, &faces) ||
        !write_textured(dir, "visual", unpacked_dir, s, &ch[1], ar, all, nlights ? lights : NULL, &tfaces,
                        &textures) ||
        !write_collision(dir, &ch[7], ar, all, &polys) ||
        !write_collision_game(dir, &ch[7], ar, all) ||
        (nlights && !write_lights(dir, ar, areas, lights)) ||
        !write_toml(dir, id, &ch[13], ar, areas, tfaces ? tfaces : faces, polys, oa, noa)) {
        free(d);
        set_err(err, err_size, "cannot write the stage files in", dir);
        return 0;
    }
    if (s < 20 && !pp) {
        /* MoA's extra chunk (in front): models for model-table slots 72 + n, the
         * mission's own effects (m4: the meteorite 72 and its debris 73 / 75, which
         * only the intro film draws; m2: 72-74). Each model at the origin, unturned:
         * "o areaN-..." is slot 72 + N. Maps without any get no extra.obj. */
        area ex[32];
        unsigned nex = 0;
        if (ch[0].n >= 8) {
            const unsigned count = u16(ch[0].p);
            size_t o = 4;
            for (unsigned k = 0; k < count && k < 32; ++k) {
                if (o + 4 > ch[0].n) break;
                const uint32_t n = u32(ch[0].p + o);
                if (n < 4 || o + n > ch[0].n) break;
                memset(&ex[k], 0, sizeof ex[k]);
                ex[k].model = (int16_t)k;
                nex = k + 1;
                o += n;
            }
        }
        uint32_t ef = 0, et = 0;
        char path2[1300];
        snprintf(path2, sizeof path2, "%s/extra.obj", dir);
        remove(path2);
        if (!nex) {
            snprintf(path2, sizeof path2, "%s/extra.mtl", dir);
            remove(path2);
            snprintf(path2, sizeof path2, "%s/extra.obj", dir);
        }
        if (nex && !write_textured(dir, "extra", unpacked_dir, s, &ch[0], ex, nex, NULL, &ef, &et)) {
            free(d);
            set_err(err, err_size, "cannot write the extra models in", dir);
            return 0;
        }
        if (!ef) {                             /* none drawn: no extra.obj / extra.mtl left behind */
            remove(path2);
            snprintf(path2, sizeof path2, "%s/extra.mtl", dir);
            remove(path2);
        }
    }
    if (s < 20 && !pp) {   /* mission maps: their code is FDAT 5s+0 */
        char cpath[1200];
        snprintf(cpath, sizeof cpath, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, s * 5);
        size_t cn = 0;
        uint8_t *code = read_all(cpath, &cn);
        const int ok = write_sections(dir, &ch[8]) && write_points(dir, &ch[9], &ch[10]);
        free(code);
        if (!ok) {
            free(d);
            set_err(err, err_size, "cannot write the stage files in", dir);
            return 0;
        }
    }
    {
        area sky[4];
        const unsigned nsky = chunk3_areas(&ch[3], sky, 4, 0);
        uint32_t sf = 0, st = 0;
        char path2[1300];
        snprintf(path2, sizeof path2, "%s/sky.obj", dir);
        remove(path2);   /* a stage without a sky keeps none from an older import */
        if (nsky && !write_textured(dir, "sky", unpacked_dir, s, &ch[3], sky, nsky, NULL, &sf, &st)) {
            free(d);
            set_err(err, err_size, "cannot write the sky in", dir);
            return 0;
        }
        area far[4];
        const unsigned nfar = chunk3_areas(&ch[3], far, 4, 1);
        snprintf(path2, sizeof path2, "%s/far.obj", dir);
        remove(path2);
        /* Lit like an area on set 0 (the stages' floors around it). */
        if (nfar && !write_textured(dir, "far", unpacked_dir, s, &ch[3], far, nfar, nlights ? lights : NULL, &sf, &st)) {
            free(d);
            set_err(err, err_size, "cannot write the far plane in", dir);
            return 0;
        }
    }
    free(d);
    return 1;
}

int acr_export_moa_stages(const char *unpacked_dir, const char *out_dir, uint32_t *stages,
                          char *err, size_t err_size) {
    *stages = 0;
    static light_set lights[LIGHT_SETS];
    const unsigned nlights = read_light_sets(unpacked_dir, lights);
    for (unsigned s = STAGE_FIRST; s <= STAGE_LAST; ++s) {
        const int r = export_one(unpacked_dir, s, s, 0, out_dir, lights, nlights, err, err_size);
        if (!r) return 0;
        if (r > 0) ++*stages;
    }
    return 1;
}

int acr_export_pp_mission_stages(const char *pp_unpacked_dir, const char *moa_unpacked_dir, const char *out_dir,
                                 uint32_t *stages, char *err, size_t err_size) {
    *stages = 0;
    static light_set lights[LIGHT_SETS];
    /* The light sets are Master of Arena's (its FDAT 205, the common block
     * the Phantasma mission port runs on too). */
    const unsigned nlights = read_light_sets(moa_unpacked_dir, lights);
    for (unsigned m = 0; m < ACR_PP_STAGE_MAPS; ++m) {
        const int r = export_one(pp_unpacked_dir, m, ACR_PP_STAGE_BASE + m, 1, out_dir, lights, nlights, err, err_size);
        if (!r) return 0;
        if (r > 0) ++*stages;
    }
    return 1;
}

/* ---- VRAM for other exporters (mission units, acr_units_moa.c) ---- */

acr_moa_vram *acr_moa_vram_load(const char *unpacked_dir, unsigned stage) {
    char path[1200];
    snprintf(path, sizeof path, "%s/GG/COM/RTIM/%03u.bin", unpacked_dir, stage);
    size_t n = 0;
    uint8_t *d = read_all(path, &n);
    if (!d) return NULL;
    vram *v = calloc(1, sizeof *v);
    if (v && !load_tims(d, n, v)) { free(v); v = NULL; }
    free(d);
    return v;
}

void acr_moa_vram_free(acr_moa_vram *v) { free(v); }

int acr_moa_vram_has_page(const acr_moa_vram *v, unsigned tpage) { return page_loaded(v, tpage); }

int acr_moa_vram_semi(const acr_moa_vram *v, unsigned tpage, unsigned clut) {
    return clut_has_stp(v, (uint16_t)clut, ((tpage >> 7) & 3) ? 256 : 16);
}

unsigned acr_moa_vram_texel(const acr_moa_vram *v, unsigned tpage, unsigned clut, unsigned u, unsigned t) {
    const unsigned px = (tpage & 15) * 64, py = ((tpage >> 4) & 1) * 256 + (t & 255), depth = (tpage >> 7) & 3;
    unsigned idx;
    if (depth == 0) idx = (v->px[py][px + (u & 255) / 4] >> ((u & 3) * 4)) & 15;
    else if (depth == 1) idx = (v->px[py][px + (u & 255) / 2] >> ((u & 1) * 8)) & 255;
    else return v->px[py][(px + (u & 255)) % VRAM_W];
    const unsigned cx = (clut & 63) * 16 + idx, cy = clut >> 6;
    return cy < VRAM_H && cx < VRAM_W ? v->px[cy][cx] : 0;
}

int acr_moa_vram_write_page(const char *path, const acr_moa_vram *v, unsigned tpage, unsigned clut) {
    const tex_key k = { (uint16_t)(tpage & 0x1FF), (uint16_t)clut, 0 };
    return write_page(path, v, k);
}

int acr_export_ac1_mission_stages(const char *ac1_unpacked_dir, const char *moa_unpacked_dir, const char *out_dir,
                                  uint32_t *stages, char *err, size_t err_size) {
    *stages = 0;
    static light_set lights[LIGHT_SETS];
    const unsigned nlights = read_light_sets(moa_unpacked_dir, lights);   /* as Phantasma's mission maps */
    for (unsigned m = 1; m <= ACR_AC1_STAGE_LAST_SLOT; ++m) {
        if (!acr_ac1_slot_has_map(m)) continue;
        const int r = export_one(ac1_unpacked_dir, m, ACR_AC1_STAGE_BASE + m, 2, out_dir, lights, nlights, err, err_size);
        if (!r) return 0;
        if (r > 0) ++*stages;
    }
    return 1;
}

int acr_export_pp_fight_stages(const char *pp_unpacked_dir, const char *out_dir, uint32_t *stages,
                               char *err, size_t err_size) {
    *stages = 0;
    static light_set lights[LIGHT_SETS];
    const unsigned nlights = read_light_sets_in(pp_unpacked_dir, 200, lights);
    for (unsigned s = 20; s <= 39; ++s) {
        const int r = export_one(pp_unpacked_dir, s, ACR_PP_STAGE_BASE + s, 1, out_dir, lights, nlights, err, err_size);
        if (!r) return 0;
        if (r > 0) ++*stages;
    }
    return 1;
}
