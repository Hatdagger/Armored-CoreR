/* Armored Core 2 part models (Gen 2): format notes in docs/research/gen2-models.md
 * and gen2-archive.md. */
#include "acr_models_ac2.h"
#include "acr_sfx_ac2.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define ac2_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define ac2_mkdir(p) mkdir((p), 0755)
#endif

#include "acr_models_moa.h"   /* acr_write_png8 */
#include "acr_deflate.h"       /* [Gen2] compressed PNGs and garage sources */
#include "acr_png.h"          /* acr_inflate_zlib */
#include "acr_stages_ac2.h"   /* [Gen2] the arena stages */
#include "acr_missions_ac2.h" /* [Gen2] the story missions */
#include "acr_arena_ac2.h"    /* [Gen2] the arena's Ravens (roadmap step 3) */
#include "acr_fx_ac2.h"       /* [Gen2] weapon and hit effects */

#define AC2_PATH 1200
#define AC2_TABLE_BYTES 32768u      /* (sector, sectors) pairs; the pair's index is the file id */
#define AC2_MAX_IDS (AC2_TABLE_BYTES / 8)
#define AC2_MAX_MESHES 64
#define AC2_MAX_TEX 16
#define AC2_MAX_TRIS 20000
#define AC2_CACHE_FILES 160
#define AC2_CACHE_BYTES (64u << 20)

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t le64(const uint8_t *p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }
static float lef(const uint8_t *p) { uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return f; }

static void set_err(char *err, size_t n, const char *msg, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

static int make_dirs(const char *path) {
    char buf[AC2_PATH];
    const size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i)
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char saved = buf[i];
            buf[i] = '\0';
            if (ac2_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    return 1;
}

/* ---- one part model ---- */

/* The header: u32 mesh count, u32 bytes, 0xFFFFFFFF, 0, at the file's start. */
static int is_header(const uint8_t *d, size_t bytes) {
    if (bytes < 16) return 0;
    const uint32_t n = le32(d);
    return n > 0 && n < AC2_MAX_MESHES && le32(d + 8) == 0xFFFFFFFFu && le32(d + 12) == 0;
}

/* Per mesh, from its 0x50 block: pos[3] 1, rot[3] (radians) 1, scale[3] 1, ... */
typedef struct mesh_info { float pos[3], rot[3]; } mesh_info;

/* R = Rz Ry Rx (order unconfirmed: only small core pieces rotate). */
static void euler(const float r[3], float R[9]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    R[0] = cz * cy; R[1] = cz * sy * sx - sz * cx; R[2] = cz * sy * cx + sz * sx;
    R[3] = sz * cy; R[4] = sz * sy * sx + cz * cx; R[5] = sz * sy * cx - cz * sx;
    R[6] = -sy;     R[7] = cy * sx;                R[8] = cy * cx;
}

/* Decodes the model. local = 0: vertex = (joint + vertex + offset) x scale,
 * y and z negated (Gen 1 model space). local = 1: the mesh's own space
 * (joint and rotation taken off), y and z negated, AC2 units (glTF nodes). */
static uint32_t decode(const uint8_t *data, size_t bytes, int local, float scale, const float offset[3],
                       acr_ac2_tri *tri, uint32_t max, mesh_info *info, int max_info, int *meshes) {
    if (!is_header(data, bytes)) return 0;
    const uint32_t n = le32(data);
    size_t end_all = le32(data + 4);
    if (end_all > bytes) end_all = bytes;
    const size_t blocks = 16 + 16u * n;
    if (blocks + 0x50u * n > bytes) return 0;
    if (meshes) *meshes = (int)n;
    uint32_t count = 0;
    for (uint32_t m = 0; m < n; ++m) {
        const uint8_t *blk = data + blocks + 0x50u * m;
        float at[3], rot[3], R[9];
        for (int k = 0; k < 3; ++k) {
            at[k] = lef(blk + 4u * k) + (offset ? offset[k] : 0.0f);
            rot[k] = lef(blk + 16 + 4u * k);
            if (!isfinite(rot[k])) rot[k] = 0;
        }
        euler(rot, R);
        if (info && (int)m < max_info) { memcpy(info[m].pos, at, sizeof at); memcpy(info[m].rot, rot, sizeof rot); }
        /* The mesh's DMA chain runs from its start to the next mesh's. */
        size_t o = le32(data + 16 + 16u * m + 4);
        size_t end = m + 1 < n ? le32(data + 16 + 16u * (m + 1) + 4) : end_all;
        if (end > end_all) end = end_all;
        uint64_t tex0 = 0;
        while (o + 4 <= end) {
            const uint32_t w = le32(data + o);
            const uint32_t cmd = (w >> 24) & 0x7F, addr = w & 0x3FF;
            const uint32_t num = ((w >> 16) & 0xFF) ? ((w >> 16) & 0xFF) : 256;
            if (cmd == 0x6C && addr == 256 && o + 4 + 16u * num <= bytes) {
                /* A GIF A+D packet to VU address 256: register 0x06 (TEX0_1)
                 * picks the texture of the strips that follow. */
                for (uint32_t k = 1; k < num; ++k)
                    if (le64(data + o + 4 + 16u * k + 8) == 0x06) tex0 = le64(data + o + 4 + 16u * k);
                o += 4 + 16u * num;
                continue;
            }
            /* VIF UNPACK V4-32: a GIF tag (NLOOP vertices, triangle strip),
             * then per vertex position, normal, UV, colour (one qword each).
             * [Gen2] Another Age (2026-12-17) puts a second GIF tag with the
             * same NLOOP after the first: 2 + 4 x NLOOP qwords. */
            const uint32_t nloop_ = cmd == 0x6C && o + 4 + 32 <= bytes ? le32(data + o + 4) & 0x7FFF : 0;
            const uint32_t tags_ = !nloop_ ? 0 : nloop_ * 4 + 1 == num ? 1
                                 : nloop_ * 4 + 2 == num && (le32(data + o + 4 + 16) & 0x7FFF) == nloop_ ? 2 : 0;
            if (cmd == 0x6C && num >= 5 && tags_ && o + 4 + 16u * num <= bytes) {
                const uint32_t verts = nloop_;
                const uint8_t *v0 = data + o + 4 + 16u * tags_;
                const int marker = tex0 == 0 && verts == 3;
                for (uint32_t k = 0; k + 2 < verts; ++k) {
                    acr_ac2_tri t;
                    memset(&t, 0, sizeof t);
                    t.mesh = (uint8_t)m;
                    t.tex0 = tex0;
                    t.marker = (uint8_t)marker;
                    if (marker) {
                        const float id = lef(v0 + 48);   /* the first vertex's colour, red */
                        t.marker_id = id >= 0.0f && id < 255.5f ? (uint8_t)(id + 0.5f) : 255;
                    }
                    float nsum[3] = { 0, 0, 0 };
                    for (int c = 0; c < 3; ++c) {
                        const uint8_t *v = v0 + 64u * (k + (uint32_t)c);
                        float q[3], nn[3];
                        for (int i = 0; i < 3; ++i) { q[i] = lef(v + 4u * i); nn[i] = lef(v + 16 + 4u * i); }
                        if (local) {        /* R^T: back to the mesh's own space */
                            float a[3], b[3];
                            for (int i = 0; i < 3; ++i) {
                                a[i] = R[i] * q[0] + R[3 + i] * q[1] + R[6 + i] * q[2];
                                b[i] = R[i] * nn[0] + R[3 + i] * nn[1] + R[6 + i] * nn[2];
                            }
                            memcpy(q, a, sizeof q); memcpy(nn, b, sizeof nn);
                        } else {
                            for (int i = 0; i < 3; ++i) q[i] = (q[i] + at[i]) * scale;
                        }
                        /* AC2: y down, facing -z -> y up, facing +z */
                        t.p[c][0] = q[0]; t.p[c][1] = -q[1]; t.p[c][2] = -q[2];
                        t.n[c][0] = nn[0]; t.n[c][1] = -nn[1]; t.n[c][2] = -nn[2];
                        t.uv[c][0] = lef(v + 32);
                        t.uv[c][1] = lef(v + 36);
                        for (int i = 0; i < 3; ++i) nsum[i] += t.n[c][i];
                    }
                    float a[3], b[3];
                    for (int i = 0; i < 3; ++i) { a[i] = t.p[1][i] - t.p[0][i]; b[i] = t.p[2][i] - t.p[0][i]; }
                    const float cr[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
                    const float area = cr[0] * cr[0] + cr[1] * cr[1] + cr[2] * cr[2];
                    const float tiny = local ? 1e-12f : 1e-6f;
                    if (area < tiny) continue;                           /* strip joins */
                    if (cr[0] * nsum[0] + cr[1] * nsum[1] + cr[2] * nsum[2] < 0) {   /* face the normals */
                        acr_ac2_tri s = t;
                        memcpy(t.p[1], s.p[2], sizeof t.p[1]); memcpy(t.p[2], s.p[1], sizeof t.p[2]);
                        memcpy(t.n[1], s.n[2], sizeof t.n[1]); memcpy(t.n[2], s.n[1], sizeof t.n[2]);
                        memcpy(t.uv[1], s.uv[2], sizeof t.uv[1]); memcpy(t.uv[2], s.uv[1], sizeof t.uv[2]);
                    }
                    if (tri && count < max) tri[count] = t;
                    ++count;
                }
                o += 4 + 16u * num;
                continue;
            }
            o += 4;
        }
    }
    return count;
}

uint32_t acr_ac2_model_tris(const uint8_t *data, size_t bytes, const float offset[3], acr_ac2_tri *tri,
                            uint32_t max, float (*pivot)[3], int max_pivots, int *meshes) {
    mesh_info info[AC2_MAX_MESHES];
    const uint32_t n = decode(data, bytes, 0, ACR_AC2_SCALE, offset, tri, max, info, AC2_MAX_MESHES, meshes);
    if (pivot)
        for (int m = 0; m < max_pivots && m < AC2_MAX_MESHES && meshes && m < *meshes; ++m)
            memcpy(pivot[m], info[m].pos, sizeof info[m].pos);
    return n;
}

/* ---- shop package textures ---- */

/* Header 0x20: u32 total, u32 pixel bytes, u32 count, u32 0, u64 TEX0; pixels
 * (linear), then the palette: 16 RGBA (4-bit) or 256 RGBA with the CSM1 row
 * swap (8-bit). Alpha 0x80 = opaque. */
int acr_ac2_package_textures(const uint8_t *pkg, size_t bytes, acr_ac2_tex *out, int max) {
    if (bytes < 0x54 || memcmp(pkg, "JOIN", 4) != 0) return 0;
    int count = 0;
    for (int s = 0; s < 8 && count < max; ++s) {
        const uint32_t size = le32(pkg + 0x14 + 4u * s), at = le32(pkg + 0x34 + 4u * s);
        if (at == 0xFFFFFFFFu || at >= bytes) continue;
        const size_t lim = (size_t)at + size <= bytes ? (size_t)at + size : bytes;
        for (size_t o = at; o + 0x20 <= lim && count < max; o += 16) {
            const uint8_t *h = pkg + o;
            const uint32_t tot = le32(h), pix = le32(h + 4), n = le32(h + 8);
            if (le32(h + 12) || !pix || (pix & (pix - 1)) || n < 1 || n > 4 || !(pix < tot && tot <= pix + 0x1000)) continue;
            const uint64_t t0 = le64(h + 16);
            const unsigned psm = (unsigned)(t0 >> 20) & 0x3F;
            const unsigned w = 1u << ((t0 >> 26) & 0xF), hh = 1u << ((t0 >> 30) & 0xF);
            if (psm != 0x13 && psm != 0x14) continue;
            const unsigned bpp = psm == 0x13 ? 8 : 4;
            const size_t pal_bytes = bpp == 8 ? 1024 : 64;
            if ((size_t)w * hh * bpp / 8 != pix || o + 0x20 + pix + pal_bytes > lim) continue;
            acr_ac2_tex *t = &out[count];
            memset(t, 0, sizeof *t);
            t->tex0 = t0; t->w = w; t->h = hh;
            t->pixels = malloc((size_t)w * hh);
            if (!t->pixels) break;
            const uint8_t *p = h + 0x20;
            for (size_t i = 0; i < (size_t)w * hh; ++i)
                t->pixels[i] = bpp == 8 ? p[i] : (uint8_t)((i & 1) ? p[i / 2] >> 4 : p[i / 2] & 0x0F);
            const uint8_t *pal = p + pix;
            for (unsigned i = 0; i < (bpp == 8 ? 256u : 16u); ++i) {
                const unsigned src = bpp == 8 ? ((i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)) : i;
                memcpy(t->rgb + 3 * i, pal + 4 * src, 3);
                const unsigned a = pal[4 * src + 3] * 2u;
                t->alpha[i] = (uint8_t)(a > 255 ? 255 : a);
            }
            ++count;
            o += 0x20 + pix + pal_bytes - 16;   /* past this texture (the loop adds 16) */
        }
    }
    return count;
}

void acr_ac2_tex_free(acr_ac2_tex *t) {
    free(t->pixels);
    t->pixels = NULL;
}

/* ---- where the files come from: the disc, or a split folder ---- */

typedef struct ac2_src {
    acr_disc *disc;
    uint32_t lba, sectors;
    uint32_t start[AC2_MAX_IDS], len[AC2_MAX_IDS];   /* corrected start and length, sectors (len 0: none) */
    const char *dir;                                 /* split folder, or NULL */
    /* [Gen2] files read lately (src_read): an import read each about 5 times
     * (1 GB for 215 MB of files: file 10 and the motion sets for every AC) */
    struct ac2_cached { uint32_t id; uint8_t *d; size_t n; uint32_t used; } cache[AC2_CACHE_FILES];
    size_t cached_bytes;
    uint32_t clock;
} ac2_src;

static void src_close(ac2_src *a) {
    for (int i = 0; i < AC2_CACHE_FILES; ++i) free(a->cache[i].d);
    free(a);
}

/* [Gen2] Another Age's new parts (2026-12-17). acr-import keeps them beside
 * Armored Core 2's in gen2/ac2/src/G (AC2 has no G block) under ids of their
 * own: shop packages AA_F0.., models AA_B0.., and AA's weapon table (file 10,
 * moved to AC2's layout) as AA_F10. src/aa-parts.txt maps them; while it is
 * loaded (aa_load) every lookup below that goes by an AC2 id also knows them.
 * docs/research/gen2-another-age.md. */
#define AA_F0  4000
#define AA_B0  4048
#define AA_F10 4095
#define AA_MAX 47
typedef struct aa_part {
    uint16_t f, f2;      /* its package; a back unit's left-side (set 2) package, else 0 */
    uint16_t b, b2;      /* its model; a back unit's left-side (second-set) model, else 0 */
    int16_t gen1;        /* its Gen 1 part (hand / back / blade game index), -1 none */
    int8_t legs;         /* legs: the motion set's legs group, else -1 */
    uint8_t blade;       /* a laser blade */
} aa_part;
static aa_part g_aa[AA_MAX];
static int g_naa;
static const aa_part *aa_by_f(uint32_t f) {
    for (int i = 0; f && i < g_naa; ++i) if (g_aa[i].f == f || g_aa[i].f2 == f) return &g_aa[i];
    return NULL;
}
static const aa_part *aa_by_b(uint32_t b) {
    for (int i = 0; b && i < g_naa; ++i) if (g_aa[i].b == b || g_aa[i].b2 == b) return &g_aa[i];
    return NULL;
}
static uint32_t b_of(uint32_t f);   /* the B model of a shop package (below) */
/* Reads <src_dir>/aa-parts.txt (none: no Another Age parts). */
static void aa_load(const char *src_dir) {
    g_naa = 0;
    char path[AC2_PATH];
    snprintf(path, sizeof path, "%s/aa-parts.txt", src_dir);
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256];
    while (g_naa < AA_MAX && fgets(line, sizeof line, f)) {
        unsigned fv, f2, b, b2, blade;
        int gen1, legs;
        if (line[0] == '#' || sscanf(line, "%u %u %u %u %d %d %u", &fv, &f2, &b, &b2, &gen1, &legs, &blade) != 7) continue;
        if (fv < AA_F0 || fv >= AA_B0) continue;
        aa_part *a = &g_aa[g_naa++];
        a->f = (uint16_t)fv; a->f2 = (uint16_t)f2; a->b = (uint16_t)b; a->b2 = (uint16_t)b2;
        a->gen1 = (int16_t)gen1; a->legs = (int8_t)legs; a->blade = (uint8_t)(blade != 0);
    }
    fclose(f);
}

typedef struct find_ctx { const char *want; uint32_t lba, bytes; int found; } find_ctx;
static int find_visit(void *ctx, const char *path, uint32_t lba, uint32_t bytes, int is_dir) {
    find_ctx *f = (find_ctx *)ctx;
    if (is_dir) return 1;
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    size_t i = 0;
    for (; base[i] && f->want[i]; ++i)
        if (toupper((unsigned char)base[i]) != f->want[i]) break;
    if (!base[i] && !f->want[i]) { f->lba = lba; f->bytes = bytes; f->found = 1; return 0; }
    return 1;
}

int acr_disc_is_ac2(acr_disc *disc) {
    find_ctx f = { "SLUS_200.14", 0, 0, 0 };
    acr_iso_walk(disc, find_visit, &f);
    return f.found;
}

/* The F block's categories: a package stores its index within one, which
 * tells it from a neighbour's. */
static const uint16_t k_f_groups[][2] = {
    { 3400, 3411 }, { 3420, 3425 }, { 3430, 3452 }, { 3460, 3490 }, { 3500, 3506 }, { 3520, 3529 },
    { 3540, 3547 }, { 3560, 3567 }, { 3580, 3586 }, { 3600, 3607 }, { 3620, 3651 }, { 3660, 3691 },
    { 3700, 3724 }, { 3730, 3738 }, { 3750, 3765 },
};

/* Whether the sector holds the start of file id (only ids whose start can be told). */
static int looks_like(uint32_t id, const uint8_t *sec) {
    if (id >= 3400) {
        if (memcmp(sec, "JOIN", 4) != 0) return 0;
        for (size_t g = 0; g < sizeof k_f_groups / sizeof k_f_groups[0]; ++g)
            if (id >= k_f_groups[g][0] && id <= k_f_groups[g][1]) return le32(sec + 0x10) == id - k_f_groups[g][0];
        return 1;
    }
    if (id >= 300 && id <= 1699) {
        const uint32_t s = le32(sec + 4);
        return is_header(sec, 16) && s > 0x40 && s < 0x80000;
    }
    return -1;     /* cannot tell */
}

static int cmp_ctx_lt(const ac2_src *a, uint32_t x, uint32_t y) {
    return a->start[x] != a->start[y] ? a->start[x] < a->start[y] : x < y;
}

/* AC2DATA.BIN's table is off by a few sectors for some files (16 for many):
 * each file with a header is checked against it, the rest take the shift most
 * headed files have (tools/gen2/split_bin.py does the same). A file runs to
 * the next one's start. */
static int src_open_disc(ac2_src *a, acr_disc *disc, char *err, size_t err_size) {
    find_ctx f = { "AC2DATA.BIN", 0, 0, 0 };
    acr_iso_walk(disc, find_visit, &f);
    if (!f.found) { set_err(err, err_size, "no AC2DATA.BIN on the Armored Core 2 disc", NULL); return 0; }
    a->disc = disc;
    a->lba = f.lba;
    a->sectors = (uint32_t)(((uint64_t)f.bytes + 2047) / 2048);
    static uint32_t table[AC2_TABLE_BYTES / 4];
    uint8_t sec[2048];
    for (uint32_t s = 0; s < AC2_TABLE_BYTES / 2048; ++s) {
        int form2 = 0;
        if (!acr_disc_read_user(disc, a->lba + s, sec, &form2)) { set_err(err, err_size, "cannot read", "AC2DATA.BIN"); return 0; }
        for (int i = 0; i < 512; ++i) table[s * 512 + i] = le32(sec + 4 * i);
    }
    const uint32_t table_end = table[0] + table[1];
    static const int shifts[] = { 16, 0, 32, -16, -32, 48, 64 };
    enum { NSHIFT = sizeof shifts / sizeof shifts[0] };
    static uint32_t order[AC2_MAX_IDS];
    static int8_t found[AC2_MAX_IDS];      /* index into shifts[], -1: no header to check */
    int votes[NSHIFT] = { 0 };
    uint32_t n = 0, last = 0;
    /* Pass 1: each file with a header says where it really starts. */
    for (uint32_t id = 1; id < AC2_MAX_IDS; ++id) {
        const uint32_t off = table[2 * id], size = table[2 * id + 1];
        found[id] = -1;
        if (!size || off < table_end || off + size > a->sectors || off < last) continue;
        last = off;
        for (int k = 0; k < NSHIFT; ++k) {
            int form2 = 0;
            if ((int64_t)off + shifts[k] < 0 || !acr_disc_read_user(disc, a->lba + off + (uint32_t)(int32_t)shifts[k], sec, &form2)) continue;
            int r = looks_like(id, sec);
            if (id >= 421 && id <= 492) {   /* motion sets: the bank 0x8000 in starts with its count, 77 */
                r = 0;
                if (acr_disc_read_user(disc, a->lba + off + (uint32_t)(int32_t)shifts[k] + 16, sec, &form2))
                    r = le32(sec) == 77;
            }
            if (r < 0) break;        /* no header to check */
            if (r) { found[id] = (int8_t)k; ++votes[k]; break; }
        }
        a->len[id] = size;
        order[n++] = id;
    }
    /* Files without a header (motion sets B 421-492, sounds ...) take the shift
     * most headed files have, as tools/gen2/split_bin.py does ("global shift"; 0 on
     * the USA disc). Taking 16 for them read the motion banks 32 KB late: the test
     * AC came out with no animations. */
    int best = 0;
    for (int k = 1; k < NSHIFT; ++k) if (votes[k] > votes[best]) best = k;
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t id = order[i];
        a->start[id] = table[2 * id] + (uint32_t)(int32_t)shifts[found[id] >= 0 ? found[id] : best];
    }
    /* insertion sort by start (almost sorted already) */
    for (uint32_t i = 1; i < n; ++i) {
        const uint32_t x = order[i];
        uint32_t j = i;
        while (j > 0 && cmp_ctx_lt(a, x, order[j - 1])) { order[j] = order[j - 1]; --j; }
        order[j] = x;
    }
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t id = order[i];
        const uint32_t end = i + 1 < n ? a->start[order[i + 1]] : a->sectors;
        if (end > a->start[id]) a->len[id] = end - a->start[id];
        if (a->start[id] + a->len[id] > a->sectors) a->len[id] = a->sectors - a->start[id];
    }
    return 1;
}

static const char *group_of(uint32_t id) {
    static const struct { uint32_t lo, hi; const char *g; } k[] = {
        { 1, 299, "A" }, { 300, 899, "B" }, { 900, 1699, "C" }, { 1700, 2499, "D" },
        { 2500, 3399, "E_sound" }, { 3400, 3999, "F" }, { 4000, 99999, "G" },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) if (id >= k[i].lo && id <= k[i].hi) return k[i].g;
    return "other";
}

static uint8_t *load_path(const char *path, size_t *bytes) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *d = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long n = ftell(f);
        if (n > 0 && fseek(f, 0, SEEK_SET) == 0 && (d = malloc((size_t)n)) != NULL) {
            if (fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
            else *bytes = (size_t)n;
        }
    }
    fclose(f);
    return d;
}

static uint8_t *src_read_uncached(ac2_src *a, uint32_t id, size_t *bytes);

/* File `id`'s bytes (malloc'd, the caller's to free), NULL if there is none.
 * [Gen2] A copy from the cache when it was read lately; otherwise read and
 * kept, the least lately used files leaving past 64 MB. */
static uint8_t *src_read(ac2_src *a, uint32_t id, size_t *bytes) {
    *bytes = 0;
    if (id >= AC2_MAX_IDS) return NULL;
    ++a->clock;
    for (int i = 0; i < AC2_CACHE_FILES; ++i) {
        struct ac2_cached *c = &a->cache[i];
        if (!c->d || c->id != id) continue;
        uint8_t *d = malloc(c->n ? c->n : 1);
        if (!d) return NULL;
        memcpy(d, c->d, c->n);
        c->used = a->clock;
        *bytes = c->n;
        return d;
    }
    uint8_t *d = src_read_uncached(a, id, bytes);
    if (!d || *bytes > AC2_CACHE_BYTES / 4) return d;
    for (;;) {   /* room: a free slot and the byte budget */
        int lru = -1, free_slot = -1;
        for (int i = 0; i < AC2_CACHE_FILES; ++i) {
            if (!a->cache[i].d) { if (free_slot < 0) free_slot = i; continue; }
            if (lru < 0 || a->cache[i].used < a->cache[lru].used) lru = i;
        }
        if (free_slot >= 0 && a->cached_bytes + *bytes <= AC2_CACHE_BYTES) {
            uint8_t *k = malloc(*bytes ? *bytes : 1);
            if (k) {
                memcpy(k, d, *bytes);
                struct ac2_cached *c = &a->cache[free_slot];
                c->id = id; c->d = k; c->n = *bytes; c->used = a->clock;
                a->cached_bytes += *bytes;
            }
            return d;
        }
        if (lru < 0) return d;
        a->cached_bytes -= a->cache[lru].n;
        free(a->cache[lru].d);
        a->cache[lru].d = NULL;
    }
}

static uint8_t *src_read_uncached(ac2_src *a, uint32_t id, size_t *bytes) {
    *bytes = 0;
    if (a->dir) {
        char path[AC2_PATH];
        snprintf(path, sizeof path, "%s/%s/%05u.bin", a->dir, group_of(id), (unsigned)id);
        uint8_t *d = load_path(path, bytes);
        if (d) return d;
        snprintf(path, sizeof path, "%s/%05u.bin", a->dir, (unsigned)id);
        if ((d = load_path(path, bytes)) != NULL) return d;
        /* [Gen2] the garage's compressed copy (copy_sources): u32 size, then zlib */
        snprintf(path, sizeof path, "%s/%s/%05u.z", a->dir, group_of(id), (unsigned)id);
        size_t zn = 0;
        uint8_t *z = load_path(path, &zn);
        if (!z) return NULL;
        const size_t n = zn >= 4 ? le32(z) : 0;
        d = n && n <= 64u << 20 ? malloc(n) : NULL;
        if (d && acr_inflate_zlib(z + 4, zn - 4, d, n) != (long)n) { free(d); d = NULL; }
        free(z);
        if (d) *bytes = n;
        return d;
    }
    uint32_t n = a->len[id];
    if (!n) return NULL;
    if (n > 4096) n = 4096;           /* 8 MB: more than any part or package */
    uint8_t *d = malloc((size_t)n * 2048u);
    if (!d) return NULL;
    for (uint32_t s = 0; s < n; ++s) {
        int form2 = 0;
        if (!acr_disc_read_user(a->disc, a->lba + a->start[id] + s, d + (size_t)s * 2048u, &form2)) { free(d); return NULL; }
    }
    *bytes = (size_t)n * 2048u;
    return d;
}

/* [Gen2] src_read for acr_missions_ac2.c */
static uint8_t *missions_read(void *ctx, uint32_t id, size_t *bytes) { return src_read((ac2_src *)ctx, id, bytes); }

/* ---- the parts ---- */

/* B block ids and their shop (F block) package, k-th to k-th
 * (docs/research/gen2-archive.md). f = 0: no package found (boosters: their
 * TEX0 is in none of 3500-3506, so they come out untextured). Arms: the F
 * block has 23, 14 arm units (three textures) and 9 weapon arms (two); the B
 * block 22: 352-364 use the arm units' third texture and 365-373 only the two
 * all arms share (2026-12-07), so the 9 weapon arms (F 3444-3452, EAW-S604
 * included) are B 365-373 and the 14 arm units have 13 models: EAN-MHKS (F
 * 3443, the last) is given ZAN-AX/VISE's (364) until the missing one is
 * found (b_of). Before, every weapon arm wore its neighbour's model and
 * EAW-S604 none. */
typedef struct ac2_range { const char *kind; uint16_t first, last, f; } ac2_range;
static const ac2_range k_ranges[] = {
    { "core", 301, 306, 3420 }, { "booster", 310, 325, 0 }, { "head", 332, 342, 3400 }, { "head", 351, 351, 3411 },
    { "arms", 352, 364, 3430 }, { "arms", 365, 373, 3444 }, { "legs", 381, 411, 3460 }, { "weapon-r", 501, 525, 3700 },
    { "weapon-l", 561, 569, 3730 }, { "back", 601, 632, 3620 }, { "back", 681, 712, 3660 },
    { "extension", 761, 768, 3600 },
};

static uint32_t f_of(uint32_t id) {
    for (size_t r = 0; r < sizeof k_ranges / sizeof k_ranges[0]; ++r)
        if (id >= k_ranges[r].first && id <= k_ranges[r].last) return k_ranges[r].f ? k_ranges[r].f + (id - k_ranges[r].first) : 0;
    return 0;
}


/* A part read in: model bytes and the textures of its package. */
typedef struct ac2_part {
    uint32_t id, f;
    const char *kind;
    uint8_t *data;
    size_t bytes;
    acr_ac2_tex tex[AC2_MAX_TEX];
    int ntex;
} ac2_part;

static int part_load(ac2_src *a, uint32_t id, const char *kind, ac2_part *p) {
    memset(p, 0, sizeof *p);
    p->id = id; p->kind = kind; p->f = f_of(id);
    const aa_part *aa = aa_by_b(id);   /* [Gen2] Another Age: its package's textures */
    if (aa) p->f = id == aa->b2 && aa->f2 ? aa->f2 : aa->f;
    if (!p->f && id >= 801 && id <= 808) p->f = 3600 + (id - 801);   /* [Gen2] the left extension pods */
    p->data = src_read(a, id, &p->bytes);
    if (!p->data || !is_header(p->data, p->bytes)) { free(p->data); p->data = NULL; return 0; }
    if (p->f) {
        size_t n = 0;
        uint8_t *pkg = src_read(a, p->f, &n);
        if (pkg) p->ntex = acr_ac2_package_textures(pkg, n, p->tex, AC2_MAX_TEX);
        free(pkg);
    }
    return 1;
}

static void part_free(ac2_part *p) {
    free(p->data);
    for (int i = 0; i < p->ntex; ++i) acr_ac2_tex_free(&p->tex[i]);
    memset(p, 0, sizeof *p);
}

static int tex_index(const ac2_part *p, uint64_t tex0) {
    if (!tex0) return -1;
    for (int i = 0; i < p->ntex; ++i) if (p->tex[i].tex0 == tex0) return i;
    return -1;
}

static int write_tex_png(const char *path, const acr_ac2_tex *t) {
    return acr_write_png8_packed(path, t->w, t->h, t->pixels, t->rgb, t->alpha);
}

/* ---- glTF (binary) ---- */

typedef struct dbuf { char *p; size_t n, cap; } dbuf;
static int db_put(dbuf *b, const void *d, size_t n) {
    if (b->n + n + 1 > b->cap) {
        size_t c = b->cap ? b->cap : 4096;
        while (b->n + n + 1 > c) c *= 2;
        char *q = realloc(b->p, c);
        if (!q) return 0;
        b->p = q; b->cap = c;
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
    b->p[b->n] = 0;
    return 1;
}
static int db_printf(dbuf *b, const char *fmt, ...) {
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    return n >= 0 && (size_t)n < sizeof tmp && db_put(b, tmp, (size_t)n);
}
static int db_align4(dbuf *b, char fill) { while (b->n % 4) if (!db_put(b, &fill, 1)) return 0; return 1; }

#define GLB_MAX_NODES 512
#define GLB_MAX_KIDS 48
typedef struct gnode {
    char name[64];
    float t[3], q[4];
    int mesh, nkids, f_id;
    int kids[GLB_MAX_KIDS];
} gnode;

typedef struct glb {
    dbuf bin, acc, views, meshes, mats, texs, imgs, anims;
    int nanim;
    int nacc, nviews, nmesh, nmat, nimg;
    gnode nodes[GLB_MAX_NODES];
    int nnodes, roots[16], nroots;
    struct { uint32_t f; uint64_t tex0; int mat; } keys[96];
    int nkeys, plain_mat;
    int emblem_mat;                /* [Gen2] the arms' emblem strip's material, -1 none yet */
    int ok;
    /* [Gen2] animation arrays already written, so a clip's channels share
     * identical key times and values (about 3000 arrays an AC, 850 unlike) */
    struct anim_seen { uint32_t hash; size_t at, bytes; int acc; } *seen;
    int nseen, seen_cap;
} glb;

static int g_view(glb *g, const void *d, size_t n, int target) {
    if (!db_align4(&g->bin, 0)) g->ok = 0;
    db_printf(&g->views, "%s{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu", g->nviews ? "," : "", g->bin.n, n);
    if (target) db_printf(&g->views, ",\"target\":%d", target);
    db_put(&g->views, "}", 1);
    if (!db_put(&g->bin, d, n)) g->ok = 0;
    return g->nviews++;
}

static int g_acc(glb *g, const float *d, int count, int comps) {
    const int v = g_view(g, d, sizeof(float) * (size_t)count * (size_t)comps, 34962);
    db_printf(&g->acc, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%d,\"type\":\"VEC%d\"",
              g->nacc ? "," : "", v, count, comps);
    if (comps == 3) {
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };
        for (int i = 0; i < count; ++i)
            for (int c = 0; c < 3; ++c) { const float x = d[3 * i + c]; if (x < lo[c]) lo[c] = x; if (x > hi[c]) hi[c] = x; }
        db_printf(&g->acc, ",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]", lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
    }
    db_put(&g->acc, "}", 1);
    return g->nacc++;
}

/* Animation data: no bufferView target; SCALAR times get min/max (required by glTF). */
static int g_acc_anim(glb *g, const float *d, int count, int comps) {
    const size_t bytes = sizeof(float) * (size_t)count * (size_t)comps;
    uint32_t h = 2166136261u ^ (uint32_t)comps;
    for (size_t i = 0; i < bytes; ++i) h = (h ^ ((const uint8_t *)d)[i]) * 16777619u;
    for (int i = 0; i < g->nseen; ++i) {
        const struct anim_seen *e = &g->seen[i];
        if (e->hash == h && e->bytes == bytes && !memcmp(g->bin.p + e->at, d, bytes)) return e->acc;
    }
    if (!db_align4(&g->bin, 0)) g->ok = 0;
    const size_t at = g->bin.n;
    const int v = g_view(g, d, bytes, 0);
    static const char *const ty[] = { "", "SCALAR", "VEC2", "VEC3", "VEC4" };
    db_printf(&g->acc, "%s{\"bufferView\":%d,\"componentType\":5126,\"count\":%d,\"type\":\"%s\"",
              g->nacc ? "," : "", v, count, ty[comps]);
    if (comps == 1) {
        float lo = 1e30f, hi = -1e30f;
        for (int i = 0; i < count; ++i) { if (d[i] < lo) lo = d[i]; if (d[i] > hi) hi = d[i]; }
        db_printf(&g->acc, ",\"min\":[%.9g],\"max\":[%.9g]", lo, hi);
    }
    db_put(&g->acc, "}", 1);
    if (g->ok && g->nseen == g->seen_cap) {
        const int cap = g->seen_cap ? 2 * g->seen_cap : 256;
        struct anim_seen *q = realloc(g->seen, sizeof *q * (size_t)cap);
        if (q) { g->seen = q; g->seen_cap = cap; }
    }
    if (g->nseen < g->seen_cap) {
        struct anim_seen *e = &g->seen[g->nseen++];
        e->hash = h; e->at = at; e->bytes = bytes; e->acc = g->nacc;
    }
    return g->nacc++;
}

static int g_node(glb *g, int parent, const char *name) {
    if (g->nnodes >= GLB_MAX_NODES) { g->ok = 0; return 0; }
    gnode *n = &g->nodes[g->nnodes];
    memset(n, 0, sizeof *n);
    snprintf(n->name, sizeof n->name, "%s", name);
    n->q[3] = 1;
    n->mesh = -1;
    n->f_id = -1;
    if (parent < 0) { if (g->nroots < 16) g->roots[g->nroots++] = g->nnodes; }
    else if (g->nodes[parent].nkids < GLB_MAX_KIDS) g->nodes[parent].kids[g->nodes[parent].nkids++] = g->nnodes;
    else g->ok = 0;
    return g->nnodes++;
}

/* The material for a part's texture (the PNG read back from where it was written), or the plain one. */
static int g_material(glb *g, uint32_t f, uint64_t tex0, const char *png) {
    if (!png) {
        if (g->plain_mat >= 0) return g->plain_mat;
    } else {
        for (int i = 0; i < g->nkeys; ++i) if (g->keys[i].f == f && g->keys[i].tex0 == tex0) return g->keys[i].mat;
    }
    int img = -1;
    if (png) {
        size_t n = 0;
        uint8_t *d = load_path(png, &n);
        if (d) {
            const int v = g_view(g, d, n, 0);
            free(d);
            db_printf(&g->imgs, "%s{\"bufferView\":%d,\"mimeType\":\"image/png\"}", g->nimg ? "," : "", v);
            db_printf(&g->texs, "%s{\"sampler\":0,\"source\":%d}", g->nimg ? "," : "", g->nimg);
            img = g->nimg++;
        }
    }
    db_printf(&g->mats, "%s{\"name\":\"%s%016llx\",\"doubleSided\":true,\"pbrMetallicRoughness\":"
                        "{\"baseColorFactor\":[0.6,0.63,0.67,1],\"metallicFactor\":0.3,\"roughnessFactor\":0.6",
              g->nmat ? "," : "", img >= 0 ? "tex_" : "untextured_", (unsigned long long)tex0);
    if (img >= 0) db_printf(&g->mats, ",\"baseColorTexture\":{\"index\":%d}", img);
    db_put(&g->mats, "}}", 2);
    const int m = g->nmat++;
    if (!png || img < 0) g->plain_mat = m;
    else if (g->nkeys < 96) { g->keys[g->nkeys].f = f; g->keys[g->nkeys].tex0 = tex0; g->keys[g->nkeys].mat = m; ++g->nkeys; }
    return m;
}

/* [Gen2] The emblem: every arms model (B 351-373) draws one strip with a
 * TEX0 that is in no package, 0x8007af05dd309fd0 (TBP0 0x1fd0, 8-bit,
 * 128 x 128: the emblem's own size, as the arena Ravens' files hold it).
 * It is the picture on the shoulder, so it gets a material of its own named
 * "emblem" (untextured here; the game puts the pilot's emblem on it). */
static int is_emblem_tex0(uint64_t tex0) {
    return (tex0 & 0x3FFFu) == 0x1FD0u && ((tex0 >> 20) & 0x3F) == 0x13 && ((tex0 >> 26) & 0xF) == 7;
}

static int g_emblem_material(glb *g) {
    if (g->emblem_mat >= 0) return g->emblem_mat;
    db_printf(&g->mats, "%s{\"name\":\"emblem\",\"doubleSided\":true,\"pbrMetallicRoughness\":"
                        "{\"baseColorFactor\":[1,1,1,1],\"metallicFactor\":0,\"roughnessFactor\":1}}",
              g->nmat ? "," : "");
    return g->emblem_mat = g->nmat++;
}

static void quat_of(const float R[9], float q[4]) {
    const float tr = R[0] + R[4] + R[8];
    const float w = sqrtf(fmaxf(0.0f, 1.0f + tr)) / 2;
    if (w < 1e-6f) { q[0] = q[1] = q[2] = 0; q[3] = 1; return; }
    q[0] = (R[7] - R[5]) / (4 * w); q[1] = (R[2] - R[6]) / (4 * w); q[2] = (R[3] - R[1]) / (4 * w); q[3] = w;
}

/* Parents (none are stored): arms and legs chain each mesh to the previous
 * one on the same side (x sign), centre pieces hang off mesh 0. */
static int legs_group_of(uint32_t legs_f);
static void parents_of(const char *kind, uint32_t f, const mesh_info *mi, int n, int *par) {
    /* Legs that aren't two-legged humanoids branch: their joints hang where
     * the motion set's nodes do (tools/gen2: nodes 23+ = legs mesh 1+). */
    static const int8_t k_heavy_rj[11] = { -1, 0, 1, 2, 3, 3, 0, 6, 7, 8, 8 };
    static const int8_t k_four[13] = { -1, 0, 1, 2, 0, 4, 5, 0, 7, 8, 0, 10, 11 };
    static const int8_t k_tank[7] = { -1, 0, 0, 0, 0, 0, 0 };
    static const int8_t k_hover[13] = { -1, 0, 1, 1, 0, 4, 0, 0, 7, 7, 0, 10, 0 };
    if (!strcmp(kind, "legs")) {
        const int lg = legs_group_of(f);
        const int8_t *t = lg == 3 ? k_heavy_rj : lg == 5 ? k_four : lg == 6 ? k_tank : lg == 7 ? k_hover : NULL;
        const int tn = lg == 3 ? 11 : lg == 6 ? 7 : 13;
        if (t && n == tn) { for (int i = 0; i < n; ++i) par[i] = t[i]; return; }
    }
    const int limb = !strcmp(kind, "arms") || !strcmp(kind, "legs");
    for (int i = 0; i < n; ++i) {
        par[i] = -1;
        if (!i) continue;
        if (!limb) { par[i] = 0; continue; }
        const float x = roundf(mi[i].pos[0] * 1000.0f);
        const int side = (x > 0) - (x < 0);
        int prev = -1;
        if (side)
            for (int j = 0; j < i; ++j) {
                const float xj = roundf(mi[j].pos[0] * 1000.0f);
                if (((xj > 0) - (xj < 0)) == side) prev = j;
            }
        par[i] = prev >= 0 ? prev : (!strcmp(kind, "arms") ? -1 : 0);
    }
}

/* Adds a part under `parent` (-1: the scene; `root_parent` -2 = under node 0's
 * holder given by caller). png_dir: where its textures were written as
 * <prefix>-K.png. Returns the part's node; hand (may be NULL) gets the right
 * hand's node (arms only: the last mesh on the -x side, Gen 1's right). */
typedef struct part_nodes { int n, node[AC2_MAX_MESHES]; float pos[AC2_MAX_MESHES][3]; } part_nodes;

static int g_part(glb *g, const ac2_part *p, int parent, const char *png_dir, const char *png_prefix, int *hand,
                  part_nodes *out) {
    static acr_ac2_tri tri[AC2_MAX_TRIS];
    mesh_info mi[AC2_MAX_MESHES];
    int meshes = 0;
    uint32_t n = decode(p->data, p->bytes, 1, 1.0f, NULL, tri, AC2_MAX_TRIS, mi, AC2_MAX_MESHES, &meshes);
    if (n > AC2_MAX_TRIS) n = AC2_MAX_TRIS;
    if (meshes > AC2_MAX_MESHES) meshes = AC2_MAX_MESHES;
    char name[64];
    snprintf(name, sizeof name, "%s_%04u", p->kind, (unsigned)p->id);
    const int root = g_node(g, parent, name);
    g->nodes[root].f_id = p->f ? (int)p->f : -1;
    int par[AC2_MAX_MESHES], node[AC2_MAX_MESHES];
    parents_of(p->kind, p->f, mi, meshes, par);
    float *buf = malloc(sizeof(float) * 8 * 3 * (n ? n : 1));
    if (!buf) { g->ok = 0; return root; }
    for (int m = 0; m < meshes; ++m) {
        snprintf(name, sizeof name, "%s_%04u_mesh%d", p->kind, (unsigned)p->id, m);
        node[m] = g_node(g, par[m] >= 0 ? node[par[m]] : root, name);
        gnode *nd = &g->nodes[node[m]];
        const float *pp = par[m] >= 0 ? mi[par[m]].pos : NULL;
        const float d[3] = { mi[m].pos[0] - (pp ? pp[0] : 0), mi[m].pos[1] - (pp ? pp[1] : 0), mi[m].pos[2] - (pp ? pp[2] : 0) };
        nd->t[0] = d[0]; nd->t[1] = -d[1]; nd->t[2] = -d[2];
        float R[9], M[9];
        euler(mi[m].rot, R);
        static const float S[3] = { 1, -1, -1 };     /* S R S */
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) M[3 * r + c] = S[r] * R[3 * r + c] * S[c];
        quat_of(M, nd->q);
        /* a primitive per texture, markers as empty nodes */
        uint64_t seen[AC2_MAX_TEX + 8];
        int nseen = 0, nmark = 0;
        dbuf prims = { 0 };
        for (uint32_t t = 0; t < n; ++t) {
            if (tri[t].mesh != m) continue;
            if (tri[t].marker) {
                snprintf(name, sizeof name, "%s_%04u_mesh%d_marker%d", p->kind, (unsigned)p->id, m, nmark++);
                const int k = g_node(g, node[m], name);
                for (int c = 0; c < 3; ++c) g->nodes[k].t[c] = (tri[t].p[0][c] + tri[t].p[1][c] + tri[t].p[2][c]) / 3;
                continue;
            }
            int s = 0;
            while (s < nseen && seen[s] != tri[t].tex0) ++s;
            if (s < nseen || nseen >= (int)(sizeof seen / sizeof seen[0])) continue;
            seen[nseen++] = tri[t].tex0;
            int cnt = 0;
            for (uint32_t u = t; u < n; ++u) {
                if (tri[u].mesh != m || tri[u].marker || tri[u].tex0 != tri[t].tex0) continue;
                for (int c = 0; c < 3; ++c) {
                    float *v = buf + 8 * (3 * cnt + c);
                    memcpy(v, tri[u].p[c], 12);
                    memcpy(v + 3, tri[u].n[c], 12);
                    const float l = sqrtf(v[3] * v[3] + v[4] * v[4] + v[5] * v[5]);
                    if (l > 0) for (int q = 3; q < 6; ++q) v[q] /= l;
                    memcpy(v + 6, tri[u].uv[c], 8);
                }
                ++cnt;
            }
            /* split into attribute arrays */
            float *P = malloc(sizeof(float) * 9 * (size_t)cnt), *N = malloc(sizeof(float) * 9 * (size_t)cnt),
                  *U = malloc(sizeof(float) * 6 * (size_t)cnt);
            if (!P || !N || !U) { free(P); free(N); free(U); g->ok = 0; continue; }
            for (int i = 0; i < 3 * cnt; ++i) {
                memcpy(P + 3 * i, buf + 8 * i, 12); memcpy(N + 3 * i, buf + 8 * i + 3, 12); memcpy(U + 2 * i, buf + 8 * i + 6, 8);
            }
            const int ap = g_acc(g, P, 3 * cnt, 3), an = g_acc(g, N, 3 * cnt, 3), au = g_acc(g, U, 3 * cnt, 2);
            free(P); free(N); free(U);
            const int ti = tex_index(p, tri[t].tex0);
            char png[AC2_PATH];
            if (ti >= 0) snprintf(png, sizeof png, "%s/%s-%d.png", png_dir, png_prefix, ti);
            const int mat = is_emblem_tex0(tri[t].tex0) ? g_emblem_material(g)
                                                        : g_material(g, p->f, tri[t].tex0, ti >= 0 ? png : NULL);
            db_printf(&prims, "%s{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,\"TEXCOORD_0\":%d},\"material\":%d}",
                      prims.n ? "," : "", ap, an, au, mat);
        }
        if (prims.n) {
            db_printf(&g->meshes, "%s{\"name\":\"%s_%04u_m%d\",\"primitives\":[", g->nmesh ? "," : "", p->kind,
                      (unsigned)p->id, m);
            db_put(&g->meshes, prims.p, prims.n);
            db_put(&g->meshes, "]}", 2);
            g->nodes[node[m]].mesh = g->nmesh++;
        }
        free(prims.p);
    }
    free(buf);
    if (out) {
        out->n = meshes;
        for (int m = 0; m < meshes; ++m) { out->node[m] = node[m]; memcpy(out->pos[m], mi[m].pos, 12); }
    }
    if (hand) {
        *hand = -1;
        for (int m = 0; m < meshes; ++m) if (mi[m].pos[0] < 0) *hand = node[m];
    }
    return root;
}

static int g_save(glb *g, const char *path) {
    dbuf js = { 0 };
    db_printf(&js, "{\"asset\":{\"version\":\"2.0\",\"generator\":\"acr-import (Gen 2, acr_models_ac2.c)\"},"
                   "\"scene\":0,\"scenes\":[{\"nodes\":[");
    for (int i = 0; i < g->nroots; ++i) db_printf(&js, "%s%d", i ? "," : "", g->roots[i]);
    db_printf(&js, "]}],\"nodes\":[");
    for (int i = 0; i < g->nnodes; ++i) {
        const gnode *n = &g->nodes[i];
        db_printf(&js, "%s{\"name\":\"%s\",\"translation\":[%.6g,%.6g,%.6g],\"rotation\":[%.6g,%.6g,%.6g,%.6g]",
                  i ? "," : "", n->name, n->t[0], n->t[1], n->t[2], n->q[0], n->q[1], n->q[2], n->q[3]);
        if (n->mesh >= 0) db_printf(&js, ",\"mesh\":%d", n->mesh);
        if (n->f_id >= 0) db_printf(&js, ",\"extras\":{\"f_id\":%d}", n->f_id);
        if (n->nkids) {
            db_printf(&js, ",\"children\":[");
            for (int k = 0; k < n->nkids; ++k) db_printf(&js, "%s%d", k ? "," : "", n->kids[k]);
            db_put(&js, "]", 1);
        }
        db_put(&js, "}", 1);
    }
    db_align4(&g->bin, 0);
    db_printf(&js, "],\"meshes\":[");       db_put(&js, g->meshes.p ? g->meshes.p : "", g->meshes.n);
    db_printf(&js, "],\"materials\":[");    db_put(&js, g->mats.p ? g->mats.p : "", g->mats.n);
    db_printf(&js, "],\"textures\":[");     db_put(&js, g->texs.p ? g->texs.p : "", g->texs.n);
    db_printf(&js, "],\"images\":[");       db_put(&js, g->imgs.p ? g->imgs.p : "", g->imgs.n);
    db_printf(&js, "],\"samplers\":[{\"magFilter\":9729,\"minFilter\":9987,\"wrapS\":10497,\"wrapT\":10497}]");
    if (g->nanim) { db_printf(&js, ",\"animations\":["); db_put(&js, g->anims.p, g->anims.n); db_put(&js, "]", 1); }
    db_printf(&js, ",\"accessors\":[");     db_put(&js, g->acc.p ? g->acc.p : "", g->acc.n);
    db_printf(&js, "],\"bufferViews\":[");  db_put(&js, g->views.p ? g->views.p : "", g->views.n);
    db_printf(&js, "],\"buffers\":[{\"byteLength\":%zu}]}", g->bin.n);
    db_align4(&js, ' ');
    int ok = g->ok && js.p;
    FILE *f = ok ? fopen(path, "wb") : NULL;
    if (f) {
        uint8_t h[20];
        const uint32_t total = 12 + 8 + (uint32_t)js.n + 8 + (uint32_t)g->bin.n;
        const uint32_t w[5] = { 0x46546C67u, 2, total, (uint32_t)js.n, 0x4E4F534Au };
        for (int i = 0; i < 5; ++i) for (int b = 0; b < 4; ++b) h[4 * i + b] = (uint8_t)(w[i] >> (8 * b));
        uint8_t h2[8];
        const uint32_t w2[2] = { (uint32_t)g->bin.n, 0x004E4942u };
        for (int i = 0; i < 2; ++i) for (int b = 0; b < 4; ++b) h2[4 * i + b] = (uint8_t)(w2[i] >> (8 * b));
        ok = fwrite(h, 1, 20, f) == 20 && fwrite(js.p, 1, js.n, f) == js.n && fwrite(h2, 1, 8, f) == 8 &&
             (g->bin.n == 0 || fwrite(g->bin.p, 1, g->bin.n, f) == g->bin.n);
        ok = fclose(f) == 0 && ok;
    } else {
        ok = 0;
    }
    free(js.p);
    return ok;
}

static void g_free(glb *g) {
    free(g->anims.p);
    free(g->seen);
    free(g->bin.p); free(g->acc.p); free(g->views.p); free(g->meshes.p); free(g->mats.p); free(g->texs.p); free(g->imgs.p);
}

static glb *g_new(void) {
    glb *g = calloc(1, sizeof *g);
    if (g) { g->ok = 1; g->plain_mat = -1; g->emblem_mat = -1; }
    return g;
}

/* ---- export ---- */

/* parts/<kind>/NNNN.glb, its textures inside (for looking at a part on its
 * own; the game doesn't read these). [Gen2] Before 2026-12-17 an NNNN.obj,
 * .mtl and loose PNGs were written beside it; ones an older import left are
 * removed. */
static int export_part(const ac2_part *p, const char *out_dir, acr_ac2_tri *tri) {
    char dir[AC2_PATH], path[AC2_PATH], pre[16];
    snprintf(dir, sizeof dir, "%s/gen2/ac2/parts/%s", out_dir, p->kind);
    if (!make_dirs(dir)) return 0;
    snprintf(pre, sizeof pre, "%04u", (unsigned)p->id);
    uint32_t n = acr_ac2_model_tris(p->data, p->bytes, NULL, tri, AC2_MAX_TRIS, NULL, 0, NULL);
    if (!n) return 1;
    int ok = 1;
    for (int i = 0; ok && i < p->ntex; ++i) {
        snprintf(path, sizeof path, "%s/%s-%d.png", dir, pre, i);
        ok = write_tex_png(path, &p->tex[i]);
    }
    glb *g = ok ? g_new() : NULL;
    if (g) {
        g_part(g, p, -1, dir, pre, NULL, NULL);
        snprintf(path, sizeof path, "%s/%s.glb", dir, pre);
        ok = g_save(g, path);
        g_free(g);
        free(g);
    } else ok = 0;
    for (int i = 0; i < AC2_MAX_TEX; ++i) {
        snprintf(path, sizeof path, "%s/%s-%d.png", dir, pre, i);
        remove(path);
    }
    snprintf(path, sizeof path, "%s/%s.obj", dir, pre);
    remove(path);
    snprintf(path, sizeof path, "%s/%s.mtl", dir, pre);
    remove(path);
    return ok;
}

/* ---- Gen 2 hand weapons in the Gen 1 garage (2026-11-28, Gen 2 project) ----
 * An AC2 right-arm weapon written as a Gen 1 hand part, so a Gen 1 AC can
 * fit and fire it:
 *   <out>/parts/hand/gen2/NNN-<name>.toml   stats, in the Gen 1 part format
 *   <out>/models/hand/NN/                   the model on the hand (AC TEST, fights)
 *   <out>/models/menu/hand/NN/              the same for the garage
 * Rules (Gen 2 Research project, gen2-cross-gen-design.md): attack, ammo,
 * prices, weight, drain and heat stay AC2's numbers (no cross-generation
 * balancing); range, shot speed and refire time are converted so they keep
 * AC2's real distances and rhythm. Firing look, sound, sight and lock come
 * from the type ("RIFLE" = WG-RF35's behaviour) until Gen 2's own are mapped. */

/* Game index in the Gen 1 hand table: past every Gen 1 / Phantasma hand part.
 * Every AC2 right-arm weapon (F 3700-3724, models B 501-525) is written, at
 * 40 + its place in the shop. ZWG-RF/37 (40) goes in parts/hand/gen2, as
 * before: the Gen 2 test app's shop and garage show it. The others are for
 * the Gen 2 AI opponents (roadmap step 2) and go in parts/hand/gen2-ai,
 * which the shop, garage and rosters never list (demo_data.c). */
typedef struct gen2_hand { uint16_t b_id, f_id; uint8_t game_index; } gen2_hand;
#define GEN2_HAND_FIRST_F 3700
#define GEN2_HAND_COUNT   25
#define GEN2_HAND_INDEX0  40

/* How the shots look until Gen 2's own effects are mapped: the Gen 1 hand
 * part of the same kind (its shot_*, hit_* and pellets lines, demo_data.c
 * look_as). By the shop type of the AC2 weapon. */
static const struct { const char *type, *look; } k_gen2_look[] = {
    { "RIFLE", "WG-RF35" }, { "SNIPER RIFLE", "WG-RF/5" }, { "MACHINE GUN", "WG-MGA1" },
    { "HAND GUN", "WG-HG512" }, { "BAZOOKA", "WG-B2120" }, { "SPRED BAZOOKA", "WG-B2120" },
    { "SHOT GUN", "WG-RF35" }, { "PULSE RIFLE", "WG-XP1000" }, { "LASER RIFLE", "WG-1-KARASAWA" },
    { "ENERGY MACHINGUN", "WG-MG500/E" }, { "PLASMA RIFLE", "WG-XC4" }, { "HAND GRENADE", "WG-PB26" },
    { "HAND ROCKET", "WG-B2120" }, { "FLAMETHROWER", "WG-FG99" },
    { "HAND MISSILE", "WG-B2120" },   /* [Gen2] Another Age's EWG-HM-04: a stand-in */
};
static const char *gen2_look_of(const char *type) {
    for (size_t i = 0; i < sizeof k_gen2_look / sizeof k_gen2_look[0]; ++i)
        if (!strcmp(type, k_gen2_look[i].type)) return k_gen2_look[i].look;
    return "WG-RF35";
}

#define AC2_WEAPON_ROWS  0x280b0u   /* file 10: 0x80 bytes per row (tools/gen2/weapons.py) */
#define AC2_BALLISTICS   0x180b0u   /* file 10: 0x100 bytes per projectile */
#define AC2_FPS          60.0       /* AC2 runs at 60 frames a second */
#define GEN1_STEPS       22.003     /* Gen 1 steps a second (docs/research/gen1-timing.md) */
#define AC2_TO_WORLD     (ACR_AC2_SCALE / 4.0)   /* AC2 unit -> Gen 1 world units (model / 4) */

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

/* The name/stats record of a JOIN package (stats.py info()). */
static const uint8_t *join_record(const uint8_t *pkg, size_t n) {
    if (n < 0x54 || memcmp(pkg, "JOIN", 4) != 0) return NULL;
    for (int s = 0; s < 8; ++s) {
        const uint32_t o = le32(pkg + 0x34 + 4u * s);
        if (o == 0xFFFFFFFFu || (size_t)o + 178 > n) continue;
        int ok = 1;
        for (int i = 0; i < 6; ++i) if (pkg[o + i] < 32 || pkg[o + i] > 126) ok = 0;
        if (ok) return pkg + o;
    }
    return NULL;
}

static void rec_text(const uint8_t *p, size_t n, char *out) {
    size_t k = 0;
    for (; k < n && p[k] >= 32 && p[k] < 127; ++k) out[k] = (char)p[k];
    while (k && out[k - 1] == ' ') --k;
    out[k] = 0;
}

static void name_slug(const char *name, char *out, size_t size) {
    size_t n = 0;
    for (const char *q = name; *q && n + 1 < size; ++q)
        out[n++] = (isalnum((unsigned char)*q) || *q == '-' || *q == '.') ? *q : '_';
    while (n && out[n - 1] == '_') --n;
    out[n] = 0;
}

/* The weapon's textures as one atlas (stacked), palettes folded to grey:
 * part textures are greyscale anyway (the game tints them). */
typedef struct atlas { unsigned w, h, y[AC2_MAX_TEX]; uint8_t *pix; } atlas;
static int atlas_make(const ac2_part *p, atlas *a) {
    memset(a, 0, sizeof *a);
    for (int i = 0; i < p->ntex; ++i) {
        a->y[i] = a->h;
        a->h += p->tex[i].h;
        if (p->tex[i].w > a->w) a->w = p->tex[i].w;
    }
    if (!a->w || !a->h || a->h > 4096) return 0;
    a->pix = calloc((size_t)a->w * a->h, 1);
    if (!a->pix) return 0;
    for (int i = 0; i < p->ntex; ++i) {
        const acr_ac2_tex *t = &p->tex[i];
        for (unsigned y = 0; y < t->h; ++y)
            for (unsigned x = 0; x < t->w; ++x) {
                const uint8_t *c = t->rgb + 3 * t->pixels[(size_t)y * t->w + x];
                a->pix[(size_t)(a->y[i] + y) * a->w + x] = (uint8_t)((c[0] * 77 + c[1] * 150 + c[2] * 29) >> 8);
            }
    }
    return 1;
}

/* piece0.obj / object0.obj + part.mtl + texture.png in `dir`. Vertices in
 * Gen 1 model space around the grip (AC2 keeps hand weapons at 0). */
static int write_hand_model(const char *dir, const char *obj_name, const acr_ac2_tri *tri, uint32_t n,
                            const ac2_part *p, const atlas *at) {
    char path[AC2_PATH];
    if (!make_dirs(dir)) return 0;
    if (at->pix) {
        uint8_t pal[256 * 3], alpha[256];
        for (int i = 0; i < 256; ++i) { pal[3 * i] = pal[3 * i + 1] = pal[3 * i + 2] = (uint8_t)i; alpha[i] = 255; }
        snprintf(path, sizeof path, "%s/texture.png", dir);
        if (!acr_write_png8_packed(path, at->w, at->h, at->pix, pal, alpha)) return 0;
    }
    snprintf(path, sizeof path, "%s/part.mtl", dir);
    FILE *m = fopen(path, "w");
    if (!m) return 0;
    fprintf(m, "newmtl hand\nKd 1 1 1\n%s\nnewmtl rgb-555A5C\nKd 0.33 0.34 0.36\n",
            at->pix ? "map_Kd texture.png" : "");
    if (fclose(m) != 0) return 0;
    snprintf(path, sizeof path, "%s/%s", dir, obj_name);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 file %u (shop package %u) as a Gen 1 hand weapon, x%.1f\nmtllib part.mtl\n",
            (unsigned)p->id, (unsigned)p->f, (double)ACR_AC2_SCALE);
    uint32_t nv = 0, nt = 0;
    for (int pass = 0; pass < 2; ++pass) {   /* textured, then flat */
        int first = 1;
        for (uint32_t i = 0; i < n; ++i) {
            if (tri[i].marker) continue;
            const int ti = at->pix ? tex_index(p, tri[i].tex0) : -1;
            if ((ti >= 0) != (pass == 0)) continue;
            if (first) { fprintf(f, "usemtl %s\n", pass == 0 ? "hand" : "rgb-555A5C"); first = 0; }
            for (int c = 0; c < 3; ++c) {
                fprintf(f, "v %.3f %.3f %.3f\nvn %.4f %.4f %.4f\n", tri[i].p[c][0], tri[i].p[c][1], tri[i].p[c][2],
                        tri[i].n[c][0], tri[i].n[c][1], tri[i].n[c][2]);
                if (ti >= 0) {
                    const acr_ac2_tex *t = &p->tex[ti];
                    float u = tri[i].uv[c][0], v = tri[i].uv[c][1];
                    u = u < 0 ? 0 : u > 1 ? 1 : u;
                    v = v < 0 ? 0 : v > 1 ? 1 : v;
                    fprintf(f, "vt %.5f %.5f\n", (double)u * t->w / at->w, 1.0 - (at->y[ti] + (double)v * t->h) / at->h);
                }
            }
            if (ti >= 0)
                fprintf(f, "f %u/%u/%u %u/%u/%u %u/%u/%u\n", nv + 1, nt + 1, nv + 1, nv + 2, nt + 2, nv + 2,
                        nv + 3, nt + 3, nv + 3);
            else
                fprintf(f, "f %u//%u %u//%u %u//%u\n", nv + 1, nv + 1, nv + 2, nv + 2, nv + 3, nv + 3);
            nv += 3;
            if (ti >= 0) nt += 3;
        }
    }
    if (fclose(f) != 0) return 0;
    return 1;
}

/* One weapon: stats from its shop record and file 10, model from the B block. */
static int export_hand_weapon(ac2_src *a, const gen2_hand *h, const uint8_t *f10, size_t f10_n, const char *out_dir,
                              const char *sub, acr_ac2_tri *tri) {
    size_t pn = 0;
    uint8_t *pkg = src_read(a, h->f_id, &pn);
    const uint8_t *r = pkg ? join_record(pkg, pn) : NULL;
    if (!r) { free(pkg); return 1; }   /* not on this disc: skip */
    char name[24], type[24], file_name[40];
    rec_text(r, 18, name);
    rec_text(r + 18, 18, type);
    const uint32_t price = le32(r + 36);
    const unsigned weight = le16(r + 114), drain = le16(r + 116), row = le16(r + 132);
    free(pkg);
    const size_t wo = AC2_WEAPON_ROWS + 0x80u * row;
    if (!name[0] || row > 127 || wo + 0x80 > f10_n) return 1;
    const uint8_t *w = f10 + wo;
    const unsigned proj = le16(w) >> 8, ammo = le16(w + 4), ammo_price = le16(w + 6);
    const unsigned reload = le16(w + 16) & 0xFF, energy = le16(w + 24) == 0x27, attack = le16(w + 26),
                   heat = le16(w + 28), impact = le16(w + 30);
    const size_t bo = AC2_BALLISTICS + 0x100u * proj;
    if (bo + 0x2C > f10_n) return 1;
    const float vel = lef(f10 + bo + 0x24), range = lef(f10 + bo + 0x28);   /* AC2 units a frame; AC2 units */
    const unsigned pellets = le16(f10 + bo + 4) >= 1 && le16(f10 + bo + 4) <= 16 ? le16(f10 + bo + 4) : 1u;

    /* Conversions (same real distance and time). */
    const double per_step = AC2_FPS / GEN1_STEPS;                     /* AC2 frames in one Gen 1 step */
    const long range_w = lround(range * AC2_TO_WORLD);
    const long speed_w = lround(vel * AC2_TO_WORLD * per_step);
    /* Gen 1 gun cadence: post-shot hold (7 + hold) + refire wait + 1 steps.
     * Long refires keep WG-RF35's firing animation; short ones (machine
     * guns) none, as Gen 1's machine guns. */
    long cadence = lround(reload / per_step);
    if (cadence < 1) cadence = 1;
    const int hold = cadence >= 9 ? 0 : 255;
    long wait = hold == 0 ? cadence - 8 : cadence - 1;
    if (wait < 0) wait = 0;

    char dir[AC2_PATH], path[AC2_PATH];
    snprintf(dir, sizeof dir, "%s/parts/hand/%s", out_dir, sub);
    if (!make_dirs(dir)) return 0;
    name_slug(name, file_name, sizeof file_name);
    snprintf(path, sizeof path, "%s/%03u-%s.toml", dir, (unsigned)h->game_index, file_name);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 part as a Gen 1 hand weapon, imported from your disc by acr-import.\n"
               "# AC2's own numbers (no cross-generation balancing); range, shot speed and refire\n"
               "# converted to keep AC2's distances and timing. Gen 2 project.\n"
               "name           = \"%s\"\ncategory       = \"hand\"\ntype           = \"%s\"\n"
               "generation     = \"gen2\"\nsource         = \"Armored Core 2\"\ngame_index     = %u\n",
            name, type, (unsigned)h->game_index);
    fprintf(f, "price          = %u\nweight         = %u\nenergy_drain   = %u\n", (unsigned)price, weight, drain);
    fprintf(f, "attack         = %u\nammo           = %u\n", attack, ammo);
    fprintf(f, "range          = %ld   # AC2 %.0f x %.3f\n", range_w, (double)range, AC2_TO_WORLD);
    fprintf(f, "lock_class     = 0   # aims and locks as WG-RF35\nenergy_damage  = %u\n", energy);
    fprintf(f, "energy_per_shot = %u\nammo_price     = %u\nsalvo          = 1\n", energy ? ammo_price : 0u,
            energy ? 0u : ammo_price);
    fprintf(f, "fire_interval  = %ld   # AC2 reload %u frames = %ld Gen 1 steps a shot\n", wait, reload, cadence);
    fprintf(f, "ammo_flags     = %u\nimpact         = %u   # AC2 w15, same scale as Gen 1 (bazookas 15 / 28 in both)\n",
            energy ? 0x27u : 0x17u, impact);
    fprintf(f, "type_id        = 6   # RIFLE\nkind           = 0\nmodel_id       = 0\nfire_pattern   = 0\n"
               "firing_anim    = 0\npost_shot_hold = %d\nsight          = 1\n", hold);
    /* Shotguns and the spread bazooka: AC2's projectiles a shot (ballistics
     * +4). Written before look_as so the borrowed part's pellets line
     * doesn't win. The spread is not decoded yet: a guess. */
    if (pellets > 1)
        fprintf(f, "pellets        = %u   # AC2 projectiles a shot\nshot_spread    = 96   # not decoded yet: a guess\n",
                pellets);
    /* How the shots look (shot_family ... hit_flash) is not mapped for Gen 2
     * yet: borrow the Gen 1 part's of the same kind (demo_data.c look_as).
     * Without it the shots were FX_FAM_NONE: invisible, no FCS box. */
    fprintf(f, "look_as        = \"%s\"   # shot look from this Gen 1 hand part (AC2 type %s)\n",
            gen2_look_of(type), type);
    fprintf(f, "shot_speed     = %ld   # AC2 velocity %.0f\n", speed_w, (double)vel * 100.0);
    fprintf(f, "\n[gen2]   # AC2's raw numbers, kept for Gen 2 rules (heat, Gen 2 vs Gen 2)\n"
               "gen2_ammo_heat = %u\ngen2_reload    = %u\ngen2_velocity  = %.0f\ngen2_range     = %.0f\n"
               "gen2_weapon_row = %u\ngen2_shop_file = %u\ngen2_model_file = %u\n",
            heat, reload, (double)vel * 100.0, (double)range, row, (unsigned)h->f_id, (unsigned)h->b_id);
    fprintf(f, "gen2_lock_class = %u   # weapon row +8: the FCS class it locks with\n"
               "gen2_max_locks = %u    # row +0xA (0: no lock, as rockets)\ngen2_lock_time = %u    # row +0xB, %% of the class time\n",
            (unsigned)w[8], (unsigned)w[10], (unsigned)w[11]);
    fprintf(f, "gen2_lead_max = %u     # its shell's most lead refinements (ballistics +0x22)\n",
            le16(f10 + bo + 0x22) > 255 ? 255u : (unsigned)le16(f10 + bo + 0x22));
    if (fclose(f) != 0) return 0;

    ac2_part p;
    if (!part_load(a, h->b_id, "weapon-r", &p)) return 1;
    uint32_t n = acr_ac2_model_tris(p.data, p.bytes, NULL, tri, AC2_MAX_TRIS, NULL, 0, NULL);
    if (n > AC2_MAX_TRIS) n = AC2_MAX_TRIS;
    atlas at;
    if (!atlas_make(&p, &at)) at.pix = NULL;
    int ok = n > 0;
    if (ok) {
        snprintf(dir, sizeof dir, "%s/models/hand/%02u", out_dir, (unsigned)h->game_index);
        ok = write_hand_model(dir, "piece0.obj", tri, n, &p, &at);
        if (ok) {
            snprintf(path, sizeof path, "%s/part.toml", dir);
            FILE *t = fopen(path, "wb");
            ok = t != NULL;
            if (ok) {
                /* No joint line (d = 0 in demo_model): with joint = [0, 0, 0]
                 * the hand node's bind position was added a second time and
                 * the rifle sat on the floor between the feet. */
                fprintf(t, "# Armored Core 2 %s as a Gen 1 hand model (Gen 2 project). The grip is at 0\n"
                           "# (AC2 keeps hand weapons there); no joint line, so nothing is added to it.\n"
                           "category   = \"hand\"\ngame_index = %u\ngeneration = \"gen2\"\npieces     = 1\n"
                           "texture    = %s\n\n[[piece]]\nindex = 0\nfile  = \"piece0.obj\"\n",
                        name, (unsigned)h->game_index, at.pix ? "\"texture.png\"" : "\"\"");
                ok = fclose(t) == 0;
            }
        }
        snprintf(dir, sizeof dir, "%s/models/menu/hand/%02u", out_dir, (unsigned)h->game_index);
        if (ok) ok = write_hand_model(dir, "object0.obj", tri, n, &p, &at);
    }
    free(at.pix);
    part_free(&p);
    return ok || n == 0;
}

static int export_hand_weapons(ac2_src *a, const char *out_dir, acr_ac2_tri *tri, uint32_t *count) {
    size_t n = 0;
    uint8_t *f10 = src_read(a, 10, &n);
    if (!f10) return 1;
    int ok = 1;
    for (int i = 0; ok && i < GEN2_HAND_COUNT; ++i) {
        const gen2_hand h = { (uint16_t)(501 + i), (uint16_t)(GEN2_HAND_FIRST_F + i), (uint8_t)(GEN2_HAND_INDEX0 + i) };
        ok = export_hand_weapon(a, &h, f10, n, out_dir, i == 0 ? "gen2" : "gen2-ai", tri);
        if (ok && count) ++*count;
    }
    free(f10);
    return ok;
}

/* ---- back units and blades as Gen 1 parts (Gen 2 AI opponents, roadmap step 2) ----
 * AC2's back weapons (F 3620-3651) and laser blades (F 3730-3734) as hidden
 * Gen 1 parts in parts/back/gen2-ai and parts/blade/gen2-ai, so a Gen 2
 * opponent fires and swings them with the Gen 1 battle code. AC2's own
 * numbers (attack, ammo, reload, range, heat, blade energy); how they fly,
 * lock and look is a Gen 1 part's of the same kind (behave_as: every line of
 * that part the file doesn't set itself, demo_data.c). No Gen 1 model is
 * written: the opponent is drawn as its AC2 model (ac.glb carries them). */
#define AC2_REC_WORDS 32
#define GEN2_BACK_FIRST_F  3620
#define GEN2_BACK_COUNT    32
#define GEN2_BACK_INDEX0   80    /* past Master of Arena's 60 back parts */
#define GEN2_BACK_L_F      3660  /* the left-side model's package: F 3660 + k for F 3620 + k (AC2 slot 11) */
#define GEN2_BLADE_FIRST_F 3730
#define GEN2_BLADE_COUNT   5
#define GEN2_BLADE_INDEX0  10    /* past Master of Arena's 6 blades */

static const struct { const char *type, *as; } k_gen2_back_as[] = {
    { "SMALL MISSILE", "WM-S40/1" }, { "MULTI MISSILE", "WM-X201" }, { "VERTICAL MISSILE", "WM-MVG404" },
    { "MIDDLE MISSILE", "WM-MVG404" }, { "DUAL MISSILE", "WM-P4001" }, { "LARGE MISSILE", "WM-L201" }, { "PURSUIT MISSILE", "WM-MVG404" },
    { "SMALL ROCKET", "WR-S50" }, { "TRIPLE ROCKET", "WR-M50" }, { "LARGE ROCKET", "WR-L24" },
    { "ECM ROCKET", "WR-RS7" }, { "CHAIN GUN", "WC-CN35" }, { "LASER CANNON", "WC-01QL" },
    { "GRENADE LAUNCHER", "WC-GN230" }, { "PLASMA CANNON", "WC-XC8000" }, { "LINEAR GUN", "WC-LN350" },
    { "PULSE CANNON", "WC-XP4000" },
    /* [Gen2] Another Age's new kinds (stand-ins, as the others) */
    { "NAPALM MISSILE", "WM-S40/1" }, { "GROUND TORPEDO", "WM-S40/1" }, { "MIDDLE ROCKET", "WR-M50" },
};

/* The B model of a blade's package: the five blades (F 3730-3734) are
 * B 561-565, k-th to k-th (the shields, F 3735-3738, are 566-569; ELS-2772
 * and ELS-3443 share one model). */
static uint32_t blade_b_of(uint32_t f) {
    const aa_part *aa = aa_by_f(f);
    if (aa) return aa->blade ? aa->b : 0;
    return f >= GEN2_BLADE_FIRST_F && f < GEN2_BLADE_FIRST_F + GEN2_BLADE_COUNT ? 561 + (f - GEN2_BLADE_FIRST_F) : 0;
}

/* 1 if the back unit's shop record (F id) is a cannon: chain gun, laser,
 * grenade, plasma, linear or pulse cannon (F 3632-3637, 3649, 3650). */
static int back_is_cannon(ac2_src *a, uint32_t f_id) {
    static const char *const k[] = { "CHAIN GUN", "LASER CANNON", "GRENADE LAUNCHER", "PLASMA CANNON", "LINEAR GUN",
                                     "PULSE CANNON" };
    size_t pn = 0;
    uint8_t *pkg = f_id ? src_read(a, f_id, &pn) : NULL;
    const uint8_t *r = pkg ? join_record(pkg, pn) : NULL;
    int yes = 0;
    if (r) {
        char type[24];
        rec_text(r + 18, 18, type);
        for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) yes |= !strcmp(type, k[i]);
    }
    free(pkg);
    return yes;
}

static int gen2_back_index(uint32_t f) {
    const aa_part *aa = aa_by_f(f);
    return aa ? aa->gen1 : GEN2_BACK_INDEX0 + (int)(f - GEN2_BACK_FIRST_F);
}
static int gen2_blade_index(uint32_t f) {
    const aa_part *aa = aa_by_f(f);
    return aa ? aa->gen1 : GEN2_BLADE_INDEX0 + (int)(f - GEN2_BLADE_FIRST_F);
}

static FILE *open_gen2_part(const char *out_dir, const char *cat, int index, const char *name) {
    char dir[AC2_PATH], path[AC2_PATH], slug[40];
    snprintf(dir, sizeof dir, "%s/parts/%s/gen2-ai", out_dir, cat);
    if (!make_dirs(dir)) return NULL;
    name_slug(name, slug, sizeof slug);
    snprintf(path, sizeof path, "%s/%03d-%s.toml", dir, index, slug);
    return fopen(path, "wb");
}

/* Weapon arms (F 3444-3452 = B 365-373): their gun is weapon row = record
 * word 21 (+156; rows 127-134). As Gen 1 weapon arms (arms 12 and up are
 * the AC's gun there) at 40 + k in parts/arms/gen2-ai. ZAW-2/SAMURAI is a
 * blade arm (no row): left out, Gen 1 has none. */
#define GEN2_WARMS_FIRST_F 3444
#define GEN2_WARMS_COUNT   9
#define GEN2_WARMS_INDEX0  40
static const struct { const char *name, *as; } k_gen2_warms_as[] = {
    { "EAW-MG-03", "AW-MG25/2" }, { "EAW-BZD", "AW-RF105" }, { "EAW-DC10", "AW-DC/2" },
    { "ZAW-XP/T9", "AW-XC65" }, { "ZAW-SPLASH", "AW-XC65" }, { "ZAW-LC/NPM", "AW-XC5500" },
    { "EAW-H801", "AW-30/3" }, { "EAW-S604", "AW-S60/2" },
};
static int gen2_warms_index(uint32_t f) { return GEN2_WARMS_INDEX0 + (int)(f - GEN2_WARMS_FIRST_F); }

/* One back unit (arm = 0) or weapon arm (arm = 1); 1 when written or not a
 * weapon (skipped), 0 on a write error. */
static int export_back_weapon(ac2_src *a, uint32_t f_id, const uint8_t *f10, size_t f10_n, const char *out_dir,
                              int arm) {
    size_t pn = 0;
    uint8_t *pkg = src_read(a, f_id, &pn);
    const uint8_t *r = pkg ? join_record(pkg, pn) : NULL;
    if (!r) { free(pkg); return 1; }
    char name[24], type[24];
    rec_text(r, 18, name);
    rec_text(r + 18, 18, type);
    const uint32_t price = le32(r + 36);
    const unsigned weight = le16(r + 114), drain = le16(r + 116), row = le16(r + (arm ? 156 : 132));
    free(pkg);
    const char *as = NULL;
    if (arm) {
        for (size_t i = 0; i < sizeof k_gen2_warms_as / sizeof k_gen2_warms_as[0]; ++i)
            if (!strcmp(name, k_gen2_warms_as[i].name)) as = k_gen2_warms_as[i].as;
    } else {
        for (size_t i = 0; i < sizeof k_gen2_back_as / sizeof k_gen2_back_as[0]; ++i)
            if (!strcmp(type, k_gen2_back_as[i].type)) as = k_gen2_back_as[i].as;
    }
    const size_t wo = AC2_WEAPON_ROWS + 0x80u * row;
    if (!as || !name[0] || row == 0 || row > 160 || wo + 0x80 > f10_n) return 1;   /* stealth, orbit: not yet */
    const uint8_t *w = f10 + wo;
    const unsigned proj = le16(w) >> 8, ammo = le16(w + 4), ammo_price = le16(w + 6), locks = le16(w + 10) & 0xFF;
    const unsigned reload = le16(w + 16) & 0xFF, energy = (le16(w + 24) & 0x20) != 0, attack = le16(w + 26),
                   heat = le16(w + 28), impact = le16(w + 30);
    const size_t bo = AC2_BALLISTICS + 0x100u * proj;
    if (bo + 0x2C > f10_n) return 1;
    const unsigned kind = le16(f10 + bo);   /* 1 / 13 homing missile, 2 shell */
    const int missile = kind == 1 || kind == 13;
    const float vel = lef(f10 + bo + 0x24), range = lef(f10 + bo + 0x28);   /* missiles: +0x28 lock range */
    const unsigned pellets = le16(f10 + bo + 4) >= 1 && le16(f10 + bo + 4) <= 16 ? le16(f10 + bo + 4) : 1u;
    const double per_step = AC2_FPS / GEN1_STEPS;
    long cadence = lround(reload / per_step);
    if (cadence < 1) cadence = 1;
    const int index = arm ? gen2_warms_index(f_id) : gen2_back_index(f_id);
    FILE *f = open_gen2_part(out_dir, arm ? "arms" : "back", index, name);
    if (!f) return 0;
    /* Weapon arms: type ARM UNIT, as Gen 1's, so the HUD names the gun by the part. */
    fprintf(f, "# Armored Core 2 %s as a Gen 1 %s part (Gen 2 AI opponents), imported from your\n"
               "# disc by acr-import. AC2's own numbers; how it flies, locks and looks is %s's\n"
               "# (behave_as). Gen 2 project.\n"
               "name           = \"%s\"\ncategory       = \"%s\"\ntype           = \"%s\"\n"
               "generation     = \"gen2\"\nsource         = \"Armored Core 2\"\ngame_index     = %d\n",
            arm ? "weapon arm" : "back unit", arm ? "weapon arms" : "back", as, name, arm ? "arms" : "back",
            arm ? "ARM UNIT" : type, index);
    fprintf(f, "price          = %u\nweight         = %u\nenergy_drain   = %u\n", (unsigned)price, weight, drain);
    fprintf(f, "attack         = %u\nammo           = %u\n", attack, ammo);
    fprintf(f, "range          = %ld   # AC2 %s %.0f x %.3f\n", lround(range * AC2_TO_WORLD),
            missile ? "lock range" : "range", (double)range, AC2_TO_WORLD);
    fprintf(f, "energy_damage  = %u\nenergy_per_shot = %u\nammo_price     = %u\nammo_flags     = %u\n", energy,
            energy ? ammo_price : 0u, energy ? 0u : ammo_price, energy ? 0x27u : 0x17u);
    fprintf(f, "impact         = %u\n", impact);
    if (missile && locks) fprintf(f, "salvo          = %u   # AC2 most locks\n", locks);
    /* The firing animation and its hold don't apply: the opponent is drawn
     * as its AC2 model. Refire = AC2's reload. */
    fprintf(f, "post_shot_hold = 255\nfiring_anim    = 255\n"
               "fire_interval  = %ld   # AC2 reload %u frames = %ld Gen 1 steps a shot\n",
            cadence > 1 ? cadence - 1 : 0, reload, cadence);
    if (!missile) {
        fprintf(f, "shot_speed     = %ld   # AC2 velocity %.0f\n", lround(vel * AC2_TO_WORLD * per_step), (double)vel * 100.0);
        if (pellets > 1)
            fprintf(f, "pellets        = %u   # AC2 projectiles a shot\nshot_spread    = 96   # not decoded yet: a guess\n",
                    pellets);
    }
    fprintf(f, "behave_as      = \"%s\"   # every other line from this Gen 1 part (AC2 %s)\n", as, arm ? name : type);
    fprintf(f, "\n[gen2]\ngen2_ammo_heat = %u\ngen2_reload    = %u\ngen2_weapon_row = %u\ngen2_shop_file = %u\n"
               "gen2_model_file = %u\n",
            heat, reload, row, (unsigned)f_id,
            (unsigned)(arm ? 365 + (f_id - GEN2_WARMS_FIRST_F) : b_of(f_id)));
    fprintf(f, "gen2_lock_class = %u   # weapon row +8: the FCS class it locks with\n"
               "gen2_max_locks = %u    # row +0xA (0: no lock, as rockets)\ngen2_lock_time = %u    # row +0xB, %% of the class time\n",
            (unsigned)w[8], (unsigned)w[10], (unsigned)w[11]);
    fprintf(f, "gen2_lead_max = %u     # its shell's most lead refinements (ballistics +0x22)\n",
            le16(f10 + bo + 0x22) > 255 ? 255u : (unsigned)le16(f10 + bo + 0x22));
    return fclose(f) == 0;
}

/* One laser blade (record words: w8 swing energy, w12 attack). */
static int export_blade(ac2_src *a, uint32_t f_id, const char *out_dir) {
    uint16_t w[AC2_REC_WORDS];
    char name[24], type[24];
    size_t pn = 0;
    uint8_t *pkg = src_read(a, f_id, &pn);
    const uint8_t *r = pkg ? join_record(pkg, pn) : NULL;
    if (!r || (size_t)(r - pkg) + 114 + 2 * AC2_REC_WORDS > pn) { free(pkg); return 1; }
    rec_text(r, 18, name);
    rec_text(r + 18, 18, type);
    const uint32_t price = le32(r + 36);
    for (int i = 0; i < AC2_REC_WORDS; ++i) w[i] = le16(r + 114 + 2 * i);
    free(pkg);
    if (strcmp(type, "LASER BLADE") != 0 || !w[12]) return 1;
    static const struct { const char *name, *as; } k_as[] = {
        { "ELS-2772", "LS-2001" }, { "ELS-3443", "LS-200G" }, { "ZLS-400/SL", "LS-3303" },
        { "ZLS-T/100", "LS-1000W" }, { "LS-MOONLIGHT", "LS-99-MOONLIGHT" },
    };
    const char *as = "LS-2001";
    for (size_t i = 0; i < sizeof k_as / sizeof k_as[0]; ++i) if (!strcmp(name, k_as[i].name)) as = k_as[i].as;
    const int index = gen2_blade_index(f_id);
    FILE *f = open_gen2_part(out_dir, "blade", index, name);
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 laser blade as a Gen 1 blade (Gen 2 AI opponents), imported from your disc\n"
               "# by acr-import. AC2's attack and swing energy; the swing and its look are %s's\n"
               "# (behave_as). Gen 2 project.\n"
               "name           = \"%s\"\ncategory       = \"blade\"\ntype           = \"%s\"\n"
               "generation     = \"gen2\"\nsource         = \"Armored Core 2\"\ngame_index     = %d\n",
            as, name, type, index);
    fprintf(f, "price          = %u\nweight         = %u\nenergy_drain   = %u\n", (unsigned)price, (unsigned)w[0],
            (unsigned)w[1]);
    fprintf(f, "attack         = %u   # record w12\ncharge_drain   = %u   # record w8, energy a swing\nhit_flags      = 32\n",
            (unsigned)w[12], (unsigned)w[8]);
    fprintf(f, "behave_as      = \"%s\"\n\n[gen2]\ngen2_shop_file = %u\ngen2_model_file = %u\n", as, (unsigned)f_id,
            (unsigned)blade_b_of(f_id));
    return fclose(f) == 0;
}

static int export_back_and_blades(ac2_src *a, const char *out_dir) {
    size_t n = 0;
    uint8_t *f10 = src_read(a, 10, &n);
    int ok = 1;
    for (int i = 0; ok && f10 && i < GEN2_BACK_COUNT; ++i) ok = export_back_weapon(a, GEN2_BACK_FIRST_F + i, f10, n, out_dir, 0);
    for (int i = 0; ok && f10 && i < GEN2_WARMS_COUNT; ++i)
        ok = export_back_weapon(a, GEN2_WARMS_FIRST_F + i, f10, n, out_dir, 1);
    free(f10);
    for (int i = 0; ok && i < GEN2_BLADE_COUNT; ++i) ok = export_blade(a, GEN2_BLADE_FIRST_F + i, out_dir);
    return ok;
}

/* ---- motion (Gen 2; docs/research/gen2-archive.md "Motion", tools/gen2/skeleton.py) ----
 * Set file = 421 + 24 x core group + 8 x arms group + legs group (groups by shop F id,
 * tools/gen2/motion_sets.py). The bank starts 0x8000 into the set file and runs into the
 * next files: u32 count, 12 bytes, then 16-byte rows (u32 motion, u32 clip offset); row r
 * holds motion r - 1. Clip: 16-byte header (u16 nodes at +8, u16 frames at +0xc), 0x30 per
 * node (u32 key offset at +4), keys 0x80 bytes: u16 frame, u16 frames to the next key (0xffff last),
 * position at +0x10, rotation (radians xyz) at +0x40. */
static const int8_t k_core_grp[6] = { 1, 1, 2, 2, 0, 0 };                                   /* F 3420- */
static const int8_t k_arms_grp[23] = { 1, 1, 1, 1, 1, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1 }; /* 3430- */
static const int8_t k_legs_grp[31] = { 1, 1, 1, 1, 1, 2, 2, 2, 0, 0, 0, 4, 4, 4, 3, 3, 5, 5, 5, 5, 5,
                                       6, 6, 6, 6, 6, 7, 7, 7, 7, 7 };                     /* 3460- */

static int legs_group_of(uint32_t legs_f) {
    const aa_part *aa = aa_by_f(legs_f);
    if (aa) return aa->legs;
    return legs_f >= 3460 && legs_f <= 3490 ? k_legs_grp[legs_f - 3460] : -1;
}

static int motion_set(uint32_t core_f, uint32_t arms_f, uint32_t legs_f, int *legs_grp) {
    const int lg = legs_group_of(legs_f);   /* [Gen2] Another Age's legs too */
    if (core_f < 3420 || core_f > 3425 || arms_f < 3430 || arms_f > 3452 || lg < 0) return 0;
    *legs_grp = lg;
    return 421 + 24 * k_core_grp[core_f - 3420] + 8 * k_arms_grp[arms_f - 3430] + *legs_grp;
}

static const char *motion_name(int m, char *buf, size_t n) {
    static const char *const fixed[76] = {
        [0] = "rest", [33] = "turn_a", [34] = "turn_b", [35] = "jump_squat", [36] = "jump_takeoff", [37] = "jump",
        [38] = "land", [47] = "idle_loop", [48] = "destroyed", [49] = "blade_ground_a", [50] = "blade_air_a",
        [51] = "land_damaged", [52] = "hit_ground_q0", [53] = "hit_ground_q2", [54] = "hit_ground_q3",
        [55] = "hit_ground_q1", [56] = "kneel_backL", [57] = "kneel_backL_rise", [58] = "kneel_backR",
        [59] = "kneel_backR_rise", [61] = "shield_guard", [63] = "overboost_fwd", [64] = "overboost_left", [65] = "overboost_right", [66] = "blade_ground_b",
        [67] = "blade_air_b", [69] = "air_turn_a", [70] = "air_turn_b", [75] = "kneel_centre",
    };
    static const int8_t boost[8] = { 17, 19, 20, 21, 22, 18, 23, 24 }, jump[8] = { 39, 40, 41, 42, 43, 44, 45, 46 };
    if (m >= 1 && m <= 16) snprintf(buf, n, "%02d_walk_%s_dir%d", m, (m & 1) ? "start" : "loop", (m - 1) / 2);
    else if (m >= 25 && m <= 32) snprintf(buf, n, "%02d_boost_stop_%d", m, m - 25);
    else {
        for (int d = 0; d < 8; ++d) {
            if (boost[d] == m) { snprintf(buf, n, "%02d_boost_start_dir%d", m, d); return buf; }
            if (jump[d] == m) { snprintf(buf, n, "%02d_jump_dir%d", m, d); return buf; }
        }
        snprintf(buf, n, "%02d_%s", m, m < 76 && fixed[m] ? fixed[m] : "unnamed");
    }
    return buf;
}

typedef struct ac2_key { float t, pos[3], rot[3]; } ac2_key;

/* Keys of node `k` of the clip at `o` (count; 0 if the node has none). */
static int clip_keys(const uint8_t *b, size_t n, size_t o, int k, ac2_key *out, int max) {
    if (o + 0x10 + (size_t)(k + 1) * 0x30 > n) return 0;
    const uint32_t off = le32(b + o + 0x10 + (size_t)k * 0x30 + 4);
    if (!off) return 0;
    int c = 0;
    for (size_t q = o + off; q + 0x80 <= n && c < max; q += 0x80) {
        const unsigned fr = b[q] | b[q + 1] << 8, nx = b[q + 2] | b[q + 3] << 8;
        out[c].t = (float)fr / 60.0f;
        for (int i = 0; i < 3; ++i) { out[c].pos[i] = lef(b + q + 0x10 + 4 * i); out[c].rot[i] = lef(b + q + 0x40 + 4 * i); }
        if (c && out[c].t <= out[c - 1].t) break;
        ++c;
        /* u16 +2 is the frames to the next key (0xffff: the last one), not
         * the next key's frame: reading it as a frame stopped every clip
         * after its second key (2026-12-07). */
        if (nx == 0xffff || nx == 0) break;
    }
    return c;
}

/* [Gen2] 2026-12-10: a back unit's own motion bank (B model id + 40: right
 * B 641 + k, left B 721 + k) holds how AC2 deploys and stows it: u32
 * count, then 16-byte rows from +0x10 (row 0 empty, row r = motion r - 1:
 * u32 number, u32 offset); motion 0 is the rest pose, the weapon row's
 * byte 0x12 the deploy clip and 0x13 the stow clip (0x1482E0 / 0x1481D0
 * skip a clip the bank doesn't have). Cannons rest with node 1 (the
 * barrel) at -180 degrees about x (folded back) and deploy it to 0 over
 * 40 frames. 1 when node 1 turns more than a quarter turn between the
 * rest and the deployed pose: its angle (radians, rest - out), the frames the
 * deploy takes, and whether a stow clip folds it again. */
typedef struct ac2_fold { int ok, stow, frames; float angle; } ac2_fold;
static int back_fold_read(ac2_src *a, uint32_t model_b, unsigned deploy, unsigned stow, ac2_fold *out) {
    memset(out, 0, sizeof *out);
    if (!model_b || aa_by_b(model_b)) return 0;   /* [Gen2] Another Age's banks aren't kept: no fold */
    size_t n0 = 0, n1 = 0;
    uint8_t *f0 = src_read(a, model_b + 40, &n0), *f1 = f0 ? src_read(a, model_b + 41, &n1) : NULL;
    if (!f0) return 0;
    uint8_t *b = malloc(n0 + n1 + 1);
    if (!b) { free(f0); free(f1); return 0; }
    memcpy(b, f0, n0);
    if (f1) memcpy(b + n0, f1, n1);   /* a bank can run on into the next file */
    const size_t n = n0 + n1;
    free(f0);
    free(f1);
    const uint32_t count = n >= 4 ? le32(b) : 0;
    ac2_key k0[8], k1[16];
    int ok = 0;
    if (count > deploy + 1 && count < 64 && 0x10 + 16u * count <= n) {
        const uint32_t o0 = le32(b + 0x10 + 16 + 4), o1 = le32(b + 0x10 + 16 * (deploy + 1) + 4);
        const int c0 = o0 && o0 < n ? clip_keys(b, n, o0, 1, k0, 8) : 0;
        const int c1 = o1 && o1 < n ? clip_keys(b, n, o1, 1, k1, 16) : 0;
        if (c0 > 0 && c1 > 0) {
            const float rest = k0[0].rot[0], to = k1[c1 - 1].rot[0];
            int at = c1 - 1;   /* the first key at the deployed angle */
            while (at > 0 && fabsf(k1[at - 1].rot[0] - to) < 1e-3f) --at;
            out->angle = rest - to;
            out->frames = (int)lroundf(k1[at].t * 60.0f);
            out->stow = count > stow + 1;
            /* a fold: half a turn and more (the linear gun only opens its
             * sides 45 degrees, its other nodes: not a fold) */
            ok = fabsf(out->angle) > 1.5708f && out->frames > 0;
        }
    }
    free(b);
    out->ok = ok;
    return ok;
}


/* Biped (legs groups 0-2, 33 nodes): motion node -> test-AC glTF node. Part slots:
 * 0 legs, 1 core; mesh index. Node 1 (centre) moves the legs' and core's first meshes,
 * node 22 (pelvis) turns the legs' first mesh, node 3 (waist) turns the core. */
typedef struct anim_target { int8_t motion_node, slot, mesh, what; } anim_target;   /* what: 0 rot, 1 centre move */
static const anim_target k_biped[] = {
    { 1, 0, 0, 1 }, { 1, 1, 0, 1 }, { 22, 0, 0, 0 }, { 3, 1, 0, 0 },
    { 13, 2, 0, 0 }, { 14, 2, 1, 0 }, { 15, 2, 2, 0 }, { 16, 2, 3, 0 },
    { 17, 2, 4, 0 }, { 18, 2, 5, 0 }, { 19, 2, 6, 0 }, { 20, 2, 7, 0 },
    { 23, 0, 1, 0 }, { 24, 0, 2, 0 }, { 25, 0, 3, 0 }, { 26, 0, 4, 0 },
    { 27, 0, 5, 0 }, { 28, 0, 6, 0 }, { 29, 0, 7, 0 }, { 30, 0, 8, 0 }, { 31, 0, 9, 0 },
};

/* Adds every clip of the set as a glTF animation. pn: part nodes for slots 0 legs, 1 core, 2 arms.
 * Returns the number of animations written. */
/* Rest offset (PS2 axes) of one node in the set's motion 0, e.g. node 12 = the head mount on the
 * waist. Parts don't store where the head sits (the head file's own pivot is wrong), the set does. */
static int set_rest(ac2_src *a, int set, int node, float out[3]) {
    size_t total = 0, sz[4];
    uint8_t *f[4];
    for (int i = 0; i < 4; ++i) { f[i] = src_read(a, (uint32_t)(set + i), &sz[i]); total += f[i] ? sz[i] : 0; }
    uint8_t *b = malloc(total ? total : 1);
    size_t at = 0;
    for (int i = 0; i < 4; ++i) { if (f[i] && b) memcpy(b + at, f[i], sz[i]); at += f[i] ? sz[i] : 0; free(f[i]); }
    int ok = 0;
    if (b && total >= 0x8030) {
        const size_t st = 0x8000, o = st + le32(b + st + 0x10 + 16 + 4);   /* row 1 = motion 0 */
        ac2_key k[2];
        if (le32(b + st) >= 2 && o + 0x10 <= total && clip_keys(b, total, o, node, k, 2)) {
            memcpy(out, k[0].pos, 12); ok = 1;
        }
    }
    free(b);
    return ok;
}

/* What the motion set says about walking (tools/gen2/movement.py walk_table):
 * per clip its frame count (header +0x0C) and how far the root (node 0) moves
 * from the first key to the last. */
typedef struct ac2_gait { uint16_t frames[76]; float dist[76]; } ac2_gait;

static int g_motions(glb *g, ac2_src *a, int set, int lg, const part_nodes *pn, ac2_gait *gait) {
    /* Targets: two-legged humanoids and light reverse joints use k_biped;
     * the other leg kinds share its upper body (centre, pelvis, waist,
     * arms: its first 12 rows) and drive legs mesh m with node 22 + m
     * (heavy reverse joint 34 nodes, four legs 36, caterpillar 30, hover 36). */
    anim_target tg[48];
    int ntg = 0, want_nodes = 0;
    if (lg <= 2 || lg == 4) {
        for (size_t i = 0; i < sizeof k_biped / sizeof k_biped[0]; ++i) tg[ntg++] = k_biped[i];
    } else {
        static const int8_t k_legs_meshes[8] = { 0, 0, 0, 10, 0, 12, 6, 12 }, k_nodes[8] = { 0, 0, 0, 34, 0, 36, 30, 36 };
        if (lg < 0 || lg > 7 || !k_legs_meshes[lg]) return 0;
        want_nodes = k_nodes[lg];
        for (int i = 0; i < 12; ++i) tg[ntg++] = k_biped[i];
        for (int m = 1; m <= k_legs_meshes[lg]; ++m) tg[ntg++] = (anim_target){ (int8_t)(22 + m), 0, (int8_t)m, 0 };
    }
    size_t total = 0, sz[4];
    uint8_t *f[4];
    for (int i = 0; i < 4; ++i) { f[i] = src_read(a, (uint32_t)(set + i), &sz[i]); total += f[i] ? sz[i] : 0; }
    uint8_t *b = malloc(total ? total : 1);
    size_t at = 0;
    for (int i = 0; i < 4; ++i) { if (f[i] && b) memcpy(b + at, f[i], sz[i]); at += f[i] ? sz[i] : 0; free(f[i]); }
    if (!b || total < 0x8010) { free(b); return 0; }
    const size_t st = 0x8000;
    const uint32_t rows = le32(b + st);
    if (rows < 2 || rows > 200) { free(b); return 0; }
    enum { MAXK = 1024 };
    ac2_key *k = malloc(sizeof *k * MAXK);
    float *tt = malloc(sizeof(float) * MAXK), *vv = malloc(sizeof(float) * 4 * MAXK);
    float rest_c[3] = { 0, 0, 0 };
    int made = 0;
    for (uint32_t r = 1; k && tt && vv && r < rows && st + 0x10 + (r + 1) * 16 <= total; ++r) {
        const uint32_t rel = le32(b + st + 0x10 + r * 16 + 4);
        const int m = (int)r - 1;
        const size_t o = st + rel;
        if (!rel || o + 0x10 > total) continue;
        /* [Gen2] Motion 61 is the shield arm's guard pose (0x13DCB0 plays it on the
         * left arm's nodes 13-16 alone, 0x1281A8 channel 8): the sets that aren't
         * bipeds keep it in the bipeds' 33-node layout, so only its arm is read. */
        int arm_only = 0;
        {   /* biped sets only (for now): 33 nodes (heavy humanoid) or 32 (the other humanoids and light
             * reverse joint: the same layout without node 32, and node 31 unused) */
            const int nodes_ = b[o + 8] | b[o + 9] << 8;
            if (want_nodes ? nodes_ != want_nodes : (nodes_ != 33 && nodes_ != 32)) {
                if (m != 61 || nodes_ < 17) continue;
                arm_only = 1;
            }
        }
        if (m == 0) { const int c = clip_keys(b, total, o, 1, k, MAXK); if (c) memcpy(rest_c, k[0].pos, 12); }
        if (gait && m < 76) {
            gait->frames[m] = (uint16_t)(b[o + 0xc] | b[o + 0xd] << 8);
            const int c = clip_keys(b, total, o, 0, k, MAXK);
            if (c) {
                float d2 = 0;
                for (int q = 0; q < 3; ++q) { const float e = k[c - 1].pos[q] - k[0].pos[q]; d2 += e * e; }
                gait->dist[m] = sqrtf(d2);
            }
        }
        dbuf ch = { 0 }, sm = { 0 };
        int nch = 0;
        for (int i = 0; i < ntg; ++i) {
            const anim_target *at2 = &tg[i];
            const part_nodes *P = &pn[at2->slot];
            if (at2->mesh >= P->n) continue;
            if (arm_only && (at2->motion_node < 13 || at2->motion_node > 16)) continue;
            const int c = clip_keys(b, total, o, at2->motion_node, k, MAXK);
            if (!c) continue;
            for (int j = 0; j < c; ++j) {
                tt[j] = k[j].t;
                if (at2->what == 1) {         /* rest translation + the centre's offset from its rest */
                    const float *p0 = P->pos[at2->mesh];
                    float d[3];
                    for (int q = 0; q < 3; ++q) d[q] = p0[q] + k[j].pos[q] - rest_c[q];
                    vv[3 * j] = d[0]; vv[3 * j + 1] = -d[1]; vv[3 * j + 2] = -d[2];
                } else {
                    float R[9], M[9];
                    euler(k[j].rot, R);
                    static const float S[3] = { 1, -1, -1 };
                    for (int rr = 0; rr < 3; ++rr) for (int cc = 0; cc < 3; ++cc) M[3 * rr + cc] = S[rr] * R[3 * rr + cc] * S[cc];
                    quat_of(M, vv + 4 * j);
                    if (j) {                  /* keep neighbouring quaternions on the same side */
                        const float *q0 = vv + 4 * (j - 1); float *q1 = vv + 4 * j;
                        if (q0[0] * q1[0] + q0[1] * q1[1] + q0[2] * q1[2] + q0[3] * q1[3] < 0)
                            for (int q = 0; q < 4; ++q) q1[q] = -q1[q];
                    }
                }
            }
            const int ai = g_acc_anim(g, tt, c, 1), ao = g_acc_anim(g, vv, c, at2->what == 1 ? 3 : 4);
            db_printf(&sm, "%s{\"input\":%d,\"output\":%d,\"interpolation\":\"LINEAR\"}", nch ? "," : "", ai, ao);
            db_printf(&ch, "%s{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}", nch ? "," : "", nch,
                      P->node[at2->mesh], at2->what == 1 ? "translation" : "rotation");
            ++nch;
        }
        if (nch) {
            char nm[48];
            db_printf(&g->anims, "%s{\"name\":\"%s\",\"channels\":[", g->nanim ? "," : "", motion_name(m, nm, sizeof nm));
            db_put(&g->anims, ch.p, ch.n);
            db_printf(&g->anims, "],\"samplers\":[");
            db_put(&g->anims, sm.p, sm.n);
            db_put(&g->anims, "]}", 2);
            ++g->nanim; ++made;
        }
        free(ch.p); free(sm.p);
    }
    free(k); free(tt); free(vv); free(b);
    return made;
}

/* [Gen2] The arena's eight stages (AC2DATA.BIN 150-157) and the VS mode's
 * fourteen (170-183, Phase B step B4) as Gen 1 stage
 * files in <out>/gen2/ac2/stages/<id> (acr_stages_ac2.h). A stage that
 * can't be read is left out; the parts are kept either way. */
static void export_stages(ac2_src *a, const char *out_dir) {
    for (unsigned k_ = 0; k_ < ACR_AC2_ARENA_COUNT + ACR_AC2_VS_COUNT; ++k_) {
        /* [Gen2] B4: then the VS mode's fourteen (170-183) */
        const unsigned id = k_ < ACR_AC2_ARENA_COUNT ? ACR_AC2_ARENA_FIRST + k_ : ACR_AC2_VS_FIRST + k_ - ACR_AC2_ARENA_COUNT;
        size_t n = 0;
        uint8_t *d = src_read(a, id, &n);
        if (!d) continue;
        /* The stage starts 0x8000 into the file as the disc's table (and so
         * a split folder) has it, and runs into the next file there is
         * (157's is 170): the stage is put together from the two. */
        if (n > 0x8020 && le32(d + 0x18) != 0xFF0000u && le32(d + 0x8018) == 0xFF0000u) {
            size_t nn = 0;
            uint8_t *next = NULL;
            for (unsigned k = id + 1; !next && k < id + 40; ++k) next = src_read(a, k, &nn);
            const size_t extra = next ? (nn < 0x8000 ? nn : 0x8000) : 0;
            uint8_t *st = malloc(n - 0x8000 + extra);
            if (st) {
                memcpy(st, d + 0x8000, n - 0x8000);
                if (extra) memcpy(st + n - 0x8000, next, extra);
                free(d);
                d = st;
                n = n - 0x8000 + extra;
            }
            free(next);
        }
        char dir[AC2_PATH], why[256] = "";
        acr_ac2_stage_info info;
        snprintf(dir, sizeof dir, "%s/gen2/ac2/stages/%u", out_dir, id);
        if (!acr_ac2_stage_export(d, n, id, dir, &info, why, sizeof why))
            fprintf(stderr, "Armored Core 2 stage %u left out: %s\n", id, why);
        free(d);
    }
}

/* ---- assembled ACs (Gen 2 AI opponents, roadmap step 2) ----
 * An AC is one part per slot, named by its shop package (F block id); the
 * model comes from the B block (k_ranges), the numbers from the package's
 * record (gen2-archive.md, "Parts record stat fields"). */
typedef struct ac2_build_def {
    const char *folder, *name;
    uint16_t head, core, arms, legs, booster, fcs, generator, radiator, weapon_r;   /* F ids */
    uint16_t weapon_l, back_l, back_r;   /* F ids, 0 = none: a laser blade, back units (F 3620-) */
    /* [Gen2] arena Ravens (roadmap step 3): booster and weapon_r may be 0
     * (none); and parts only counted for their weight and drain (F ids, 0
     * none): inside, extension, a left-arm shield. */
    uint16_t more[3];
    /* [Gen2] B2 (the Gen 2 garage, acr_ac2_assemble): the optional parts
     * fitted (bit n = F 3750 + n), and the folder to write to in place of
     * <out>/gen2/ac2/<folder> (NULL: that one). */
    uint32_t option_mask;
    const char *abs_dir;
} ac2_build_def;

/* The test AC (2026-11-27, PR #64) first: its numbers are the compile and
 * body tests' (acr_gen2_test_build, acr_gen2_test_armour). The others are
 * whole AC2 builds of shop parts on two legs (the leg kinds AC2's biped
 * motion sets animate: humanoid light, mid, heavy and light reverse joint),
 * each with a different right-arm weapon, and (2026-12-07) laser blades and
 * back units, each AC under AC2's weight limit (load without the legs) and
 * energy output. They are not the arena's
 * Ravens (roadmap step 3 reads those off the disc). */
static const ac2_build_def k_builds[] = {
    { "test-ac", "TEST AC", 3400, 3420, 3430, 3469, 3500, 3520, 3544, 3562, 3700, 0, 0, 0, { 0 }, 0, NULL },
    { "acs/01-light-mg", "LIGHT MG", 3409, 3422, 3437, 3465, 3502, 3524, 3542, 3560, 3707, 3730, 3622, 0, { 0 }, 0, NULL },
    { "acs/02-sniper", "SNIPER", 3408, 3423, 3436, 3461, 3503, 3527, 3540, 3562, 3703, 0, 3628, 3628, { 0 }, 0, NULL },
    { "acs/03-heavy-bazooka", "HEAVY BAZOOKA", 3401, 3424, 3439, 3468, 3504, 3521, 3545, 3561, 3713, 0, 0, 3634, { 0 }, 0, NULL },
    { "acs/04-plasma", "PLASMA RIFLE", 3406, 3421, 3432, 3462, 3505, 3526, 3546, 3564, 3721, 3731, 3620, 0, { 0 }, 0, NULL },
    { "acs/05-reverse-joint", "REVERSE JOINT PULSE", 3404, 3420, 3433, 3472, 3501, 3522, 3543, 3563, 3718, 3732, 3626, 3626, { 0 }, 0, NULL },
    { "acs/06-karasawa", "KARASAWA", 3402, 3425, 3440, 3470, 3506, 3523, 3547, 3565, 3719, 3733, 3623, 3620, { 0 }, 0, NULL },
};

/* The B block model of shop package f (k_ranges, k-th to k-th), 0 if none. */
static uint32_t b_of(uint32_t f) {
    const aa_part *aa = aa_by_f(f);   /* [Gen2] Another Age */
    if (aa) return f == aa->f2 && aa->b2 ? aa->b2 : aa->b;
    if (f == 3443) return 364;   /* EAN-MHKS: no model of its own (k_ranges) */
    for (size_t r = 0; r < sizeof k_ranges / sizeof k_ranges[0]; ++r)
        if (k_ranges[r].f && f >= k_ranges[r].f && f - k_ranges[r].f <= (uint32_t)(k_ranges[r].last - k_ranges[r].first))
            return k_ranges[r].first + (f - k_ranges[r].f);
    return 0;
}

/* The booster model of booster package f (F 3500-3506). B 310-325 hold
 * seven different models, some stored more than once (310-314 are one
 * model, then pairs 315/316 ... 323/324, then 325 alone): seven models for
 * the seven boosters. Nothing on the disc names a booster's model, so they
 * are matched in order, the first model (the plainest) to the starting
 * booster EBT-GE (a best guess, docs/research/gen2-models.md). */
/* A back unit's left-side model (F 3660 + k's for F 3620 + k; Another Age's
 * second-set one, or its first if none was found). [Gen2] 2026-12-17: AC2
 * loads the left unit from the second set (SLUS_200.14 0x1B1E64). */
static uint32_t back_l_b_of(uint32_t f) {
    const aa_part *aa = aa_by_f(f);
    if (aa) return aa->b2 ? aa->b2 : aa->b;
    return b_of(f - GEN2_BACK_FIRST_F + GEN2_BACK_L_F);
}

static uint32_t booster_b_of(uint32_t f) {
    static const uint16_t k[7] = { 310, 315, 317, 319, 321, 323, 325 };
    return f >= 3500 && f <= 3506 ? k[f - 3500] : 310;
}

/* The u16 words of package f's record from +114 (w0 = weight, w1 = drain ...). */
#ifndef AC2_REC_WORDS
#define AC2_REC_WORDS 32
#endif
static int rec_words(ac2_src *a, uint32_t f, uint16_t *w, char *name, size_t name_size) {
    size_t n = 0;
    uint8_t *pkg = src_read(a, f, &n);
    const uint8_t *r = pkg ? join_record(pkg, n) : NULL;
    if (!r || (size_t)(r - pkg) + 114 + 2 * AC2_REC_WORDS > n) { free(pkg); return 0; }
    for (int i = 0; i < AC2_REC_WORDS; ++i) w[i] = le16(r + 114 + 2 * i);
    if (name && name_size >= 19) rec_text(r, 18, name);
    free(pkg);
    return 1;
}

/* [Gen2] An FCS's four lock classes (record +0x90 + k x 16: f32 range in
 * metres, then i16 pitch box, yaw box, inner pitch, inner yaw in degrees,
 * then the lock time in frames). docs/research/gen2-fcs.md. */
typedef struct ac2_fcs {
    int ok;
    float range[4];
    int16_t box[4][4];
    int16_t time[4];
} ac2_fcs;
static int fcs_read(ac2_src *a, uint32_t f, ac2_fcs *o) {
    memset(o, 0, sizeof *o);
    size_t n = 0;
    uint8_t *pkg = src_read(a, f, &n);
    const uint8_t *r = pkg ? join_record(pkg, n) : NULL;
    if (r && (size_t)(r - pkg) + 0x90 + 64 <= n) {
        for (int k = 0; k < 4; ++k) {
            const uint8_t *c = r + 0x90 + 16 * k;
            o->range[k] = lef(c);
            for (int j = 0; j < 4; ++j) o->box[k][j] = (int16_t)le16(c + 4 + 2 * j);
            o->time[k] = (int16_t)le16(c + 12);
        }
        o->ok = o->range[0] > 0.0f && o->range[0] < 10000.0f;
    }
    free(pkg);
    return o->ok;
}

/* [Gen2] 2026-12-17: an extension pod's model: B base + k for F 3600 + k
 * (base 761 the right pod, 801 the left), 0 none. */
static uint32_t ext_b_of(uint32_t f, uint32_t base) {
    return f >= 3600 && f <= 3607 ? base + (f - 3600) : 0;
}

/* Where an extension pod sits (Gen 1 model space, like the back mounts):
 * AC2 hangs the pods (unit +0xC58 / +0xC5C) on a node not traced yet, so
 * this is a stand-in: on top of the shoulder, over the core's back mount
 * on that side (side 0 the left, +x), level with the core's middle. Each
 * pod model is built out to its own side of its origin. */
static void ext_mount(const float mount[2][3], const int mount_ok[2], int side, float out[3]) {
    /* [Gen2] 2026-12-17: SLUS_200.14 0x13E3D8 finds the pods' places on the
     * AC as markers 4 (left, +x) and 6 (right) of the whole AC, and those
     * are on the arms (0x13A278 then draws the pod there, 0x123DA0 the
     * lookup); `mount` holds them. Arms without them (none of AC2's
     * shipped arms that carry one lacks them) fall back to a spot beside
     * the back mounts. */
    const float sx = side == 0 ? 1.0f : -1.0f;
    if (mount_ok[side]) {
        memcpy(out, mount[side], 3 * sizeof(float));
    } else {
        out[0] = sx * 1.6f * ACR_AC2_SCALE;
        out[1] = 9.2f * ACR_AC2_SCALE;
        out[2] = 0.0f;
    }
}

/* build.toml: what acr_gen2_acfile_parse (src/gen2/acr_gen2_acfile.c) reads. */
static int write_build_toml(const char *path, const ac2_build_def *d, uint16_t (*w)[AC2_REC_WORDS],
                            char (*names)[24], const uint32_t *b_ids, int nslots, double height, uint32_t drawn,
                            int textured, int anims, uint16_t (*mw)[AC2_REC_WORDS], char (*mnames)[24],
                            const int fold[2], const ac2_fold *fd, const ac2_fcs *fcs, const unsigned extw[5]) {
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    static const char *const slot[] = { "head", "core", "arms", "legs", "booster", "fcs", "generator", "radiator", "arm_r",
                                        "arm_l", "back_l", "back_r" };
    const uint16_t *H = w[0], *C = w[1], *L = w[3], *B = w[4], *G = w[6], *R = w[7];
    fprintf(f, "# Armored Core 2 AC for Armored-CoreR's Gen 2 AI opponents, imported from your disc by\n"
               "# acr-import. Every number is AC2's own, read from the parts' shop records (AC2DATA.BIN\n"
               "# F block, record words from +114); src/gen2/acr_gen2_acfile.c reads them. Gen 2 project.\n"
               "name = \"%s\"\n\n# Parts: shop package (F block id), model (B block id), name\n", d->name);
    for (int i = 0; i < nslots; ++i)
        if ((&d->head)[i])
            fprintf(f, "shop_%-10s= %u   # model %u, %s\n", slot[i], (unsigned)(&d->head)[i], (unsigned)b_ids[i], names[i]);
    fprintf(f, "\n# part_<slot> = [weight, energy drain] (record w0, w1)\n");
    for (int i = 0; i < nslots; ++i)
        if ((&d->head)[i]) fprintf(f, "part_%-10s= [%u, %u]\n", slot[i], (unsigned)w[i][0], (unsigned)w[i][1]);
    /* [Gen2] a Raven's other parts: their weight and drain count (the shield
     * as arm_l: one left-arm part, blade or shield) */
    static const char *const more[3] = { "inside", "extension", "arm_l" };
    for (int i = 0; i < 3; ++i)
        if (d->more[i]) fprintf(f, "part_%-10s= [%u, %u]   # F %u, %s\n", more[i], (unsigned)mw[i][0], (unsigned)mw[i][1],
                                (unsigned)d->more[i], mnames[i]);
    fprintf(f, "\n# Movement and energy (acr_gen2_compile.h)\n"
               "leg_type = %u          # legs w11 low byte: 0 humanoid, 1 reverse joint, 2 four legs, 3 caterpillar, 4 hover\n"
               "jump = %u              # legs w11 high byte\nmax_weight = %u\nmoving_speed = %u\nbraking = %u\n"
               "stationary_drain = %u\nleg_boost_power = %u\nleg_boost_drain = %u\nturn_accel = %u\nturning = %u\n"
               "cano_turn_accel = %u\n",
            (unsigned)(L[11] & 0xFF), (unsigned)(L[11] >> 8), (unsigned)L[12], (unsigned)L[13], (unsigned)L[14],
            (unsigned)L[18], (unsigned)L[19], (unsigned)L[20], (unsigned)L[21], (unsigned)L[22], (unsigned)L[23]);
    fprintf(f, "ob_power = %u\nob_start_drain = %u\nob_drain = %u   # core w14-w16\n"
               "boost_power = %u\nboost_drain = %u   # booster w7, w8\n"
               "energy_output = %u\nmax_charge = %u\nred_zone = %u   # generator w7-w9\n"
               "option_mask = %lu\npilot_kind = 0\n",
            (unsigned)C[14], (unsigned)C[15], (unsigned)C[16], (unsigned)B[7], (unsigned)B[8], (unsigned)G[7],
            (unsigned)G[8], (unsigned)G[9], (unsigned long)d->option_mask);
    fprintf(f, "\n# What a hit does (acr_gen2_body.h): [AP, shell defence, energy defence] (w7-w9)\n");
    static const char *const arm[4] = { "head", "core", "arms", "legs" };
    for (int i = 0; i < 4; ++i)
        fprintf(f, "armour_%s = [%u, %u, %u]\n", arm[i], (unsigned)w[i][7], (unsigned)w[i][8], (unsigned)w[i][9]);
    fprintf(f, "legs_def_stability = %u   # legs w16\nhead_auto_balancer = %u   # head w12\n"
               "core_heat_limit = %u      # core w12\nradiator_cooling = %u\nradiator_forced = %u   # radiator w7, w8\n"
               "generator_calorific = %u  # generator w10\n"
               "head_computer = %u   # [Gen2] head w13 low byte: low nibble computer type (0 rough, 1 standard,\n"
               "                    # 2 detailed), next the voice (1 male): which computer voice speaks\n",
            (unsigned)L[16], (unsigned)H[12], (unsigned)C[12], (unsigned)R[7], (unsigned)R[8], (unsigned)G[10],
            (unsigned)(H[13] & 0xFF));
    if (fcs && fcs->ok) {   /* [Gen2] its FCS: lock range, box and time per weapon lock class */
        fprintf(f, "\n# FCS lock classes (record +0x90): [range m, pitch box, yaw box, inner pitch, inner yaw (degrees),\n"
                   "# lock time (frames)]; class 0 missiles, 1 rifles / hand guns, 2 rockets / cannons, 3 the rest\n");
        for (int k = 0; k < 4; ++k)
            fprintf(f, "fcs_class_%d = [%.0f, %d, %d, %d, %d, %d]\n", k, (double)fcs->range[k], fcs->box[k][0],
                    fcs->box[k][1], fcs->box[k][2], fcs->box[k][3], fcs->time[k]);
        fprintf(f, "fcs_max_locks = %u   # FCS w8 low byte\n", (unsigned)(w[5][8] & 0xFF));
        /* [Gen2] 2026-12-10: AC2's gun lead and missile cursor (SLUS_200.14
         * 0x147670 lock record +0x18 and slot +0x16; docs/research/gen2-fcs.md) */
        fprintf(f, "fcs_sight = %u       # FCS w8 high byte: guns refine the lead every this many frames,\n"
                   "                     # the missile cursor moves sight x 0.2 / 256 radians a frame\n"
                   "fcs_precision = %u   # FCS w9: the most lead refinements\n",
                (unsigned)(w[5][8] >> 8), (unsigned)w[5][9]);
    }
    {   /* [Gen2] AC2's own AI (acr_gen2_ai.h): its special move and extension plan go by these */
        const unsigned left = d->weapon_l ? (unsigned)(w[9][7] & 0xFF) : d->more[2] ? (unsigned)(mw[2][7] & 0xFF) : 255u;
        fprintf(f, "\n# AC2's AI (SLUS_200.14 0x134290, 0x1347B0, 0x146FB8): the parts' kinds, 255 = none\n"
                   "ai_left_kind = %u   # left-arm part w7 low byte: 0 / 1 blades, 2 shields\n"
                   "ai_arms_type = %u   # arms w11 low byte: 0 hands, 1 weapon arms, 2 blade arms\n"
                   "ai_ext_kind = %u    # extension w7 low byte: 0 back booster, 1 dive booster, 2 relation missile, 3+ interceptor\n",
                left, (unsigned)(w[2][11] & 0xFF), d->more[1] ? (unsigned)(mw[1][7] & 0xFF) : 255u);
    }
    if (d->more[1] >= 3600 && d->more[1] <= 3607) {   /* [Gen2] 2026-12-17: its extension */
        const uint16_t *E = mw[1];
        fprintf(f, "\n# Its extension (%s; SLUS_200.14 0x142260, docs/research/gen2-extensions.md):\n"
                   "# [kind (w7 low: 0 back booster, 1 dive booster, 2 relation missile, 3 interceptor), w8 boost power,\n"
                   "# w9 energy a boost, w10 (low: thrust frames, high: end frame), w12 (low: %% a frame to take a missile\n"
                   "# on, high: %% a shot misses), w13 angle (degrees), w14 range (squared metres)]\n"
                   "extension_def = [%u, %u, %u, %u, %u, %u, %u]\n"
                   "# its weapon (file 10 row w11): [ammo, energy a shot, reload frames, attack, the pods' launch points]\n"
                   "extension_weapon = [%u, %u, %u, %u, %u]\n",
                mnames[1], (unsigned)(E[7] & 0xFF), (unsigned)E[8], (unsigned)E[9], (unsigned)E[10], (unsigned)E[12],
                (unsigned)E[13], (unsigned)E[14], extw[0], extw[1], extw[2], extw[3], extw[4]);
    }
    if (d->more[2] >= 3735 && d->more[2] <= 3738) {   /* [Gen2] 2026-12-10: its shield (F 3735-3738) */
        const uint16_t *S = mw[2];
        fprintf(f, "\n# Its shield (%s): [energy w8 (x 0.048 a frame raised), heat defence w17, shell defence w23,\n"
                   "# energy defence w24, pitch w26, yaw w27 (degrees it covers)] (SLUS_200.14 0x13DCB0, 0x140028)\n"
                   "shield = [%u, %u, %u, %u, %u, %u]\n",
                mnames[2], (unsigned)S[8], (unsigned)S[17], (unsigned)S[23], (unsigned)S[24], (unsigned)S[26],
                (unsigned)S[27]);
    }
    fprintf(f, "\n# Its right-arm weapon as a Gen 1 hand part (parts/hand/gen2*, acr-import), -1 none\nhand_part = %d\n",
            !d->weapon_r ? -1 : aa_by_f(d->weapon_r) ? aa_by_f(d->weapon_r)->gen1
                              : (int)(GEN2_HAND_INDEX0 + (d->weapon_r - GEN2_HAND_FIRST_F)));
    fprintf(f, "# Its laser blade and back units as Gen 1 parts (parts/blade|back/gen2-ai); -1 none\n"
               "blade_part = %d\nback_l_part = %d\nback_r_part = %d\n",
            blade_b_of(d->weapon_l) ? gen2_blade_index(d->weapon_l) : -1, d->back_l ? gen2_back_index(d->back_l) : -1,
            d->back_r ? gen2_back_index(d->back_r) : -1);
    /* [Gen2] the blade's timing (arms w15 / w18) and its cost and wait
     * (blade w8 / w10), as the AC setup reads them (SLUS_200.14 0x145780,
     * 0x1458f8; docs/research/gen2-movement.md "The blade") */
    fprintf(f, "# The blade: the ground swing lunges on frame blade_lunge_frame (arms w15), the air slash's\n"
               "# hits start on blade_air_frame (arms w18); a swing costs blade_cost energy (blade w8) and\n"
               "# the next can't start for blade_wait frames after a lunge (blade w10)\n"
               "blade_lunge_frame = %u\nblade_air_frame = %u\nblade_cost = %u\nblade_wait = %u\n",
            (unsigned)w[2][15], (unsigned)w[2][18], blade_b_of(d->weapon_l) ? (unsigned)w[9][8] : 0u,
            blade_b_of(d->weapon_l) ? (unsigned)w[9][10] : 0u);
    /* Weapon arms (EAW-MG-03 ... EAW-S604): the arms are the gun, a Gen 1
     * weapon arms part (parts/arms/gen2-ai); ZAW-2/SAMURAI (a blade arm) has none. */
    fprintf(f, "arms_part = %d   # its weapon arms as a Gen 1 weapon arms part, -1 none\n",
            d->arms > GEN2_WARMS_FIRST_F && d->arms < GEN2_WARMS_FIRST_F + GEN2_WARMS_COUNT ? gen2_warms_index(d->arms) : -1);
    /* Back cannons (record type CHAIN GUN ... PULSE CANNON): their barrel
     * (mesh 1 of the B model) folds up while another weapon is picked
     * (src/platform/sdl3/gen2_ac.c); 0 none. */
    fprintf(f, "fold_back_l = %d   # back cannon models whose barrel folds away (B id), 0 none\nfold_back_r = %d\n",
            fold[0], fold[1]);
    /* [Gen2] 2026-12-10: the fold from the unit's own motion bank (back_fold_read) */
    for (int side = 0; side < 2; ++side)
        if (fold[side] && fd[side].ok)
            fprintf(f, "fold_angle_%c = %.4f   # radians about x, rest - deployed (motion bank B %d)\n"
                       "fold_frames_%c = %d     # frames the deploy clip takes\nfold_stow_%c = %d       # 1: a stow clip folds it again\n",
                    side ? 'r' : 'l', (double)fd[side].angle, fold[side] + 40, side ? 'r' : 'l', fd[side].frames,
                    side ? 'r' : 'l', fd[side].stow);
    fprintf(f, "\nscale = %.1f      # AC2 units (metres) -> Gen 1 model units, the same for every Gen 2 AC\n"
               "height = %.0f     # model units, feet to top (Gen 1 world = a quarter)\n"
               "triangles = %u\ntextures = %d\nanimations = %d   # ac.glb, Gen 2 motion set\n",
            (double)ACR_AC2_SCALE, height, (unsigned)drawn, textured, anims);
    return fclose(f) == 0;
}

/* One assembled AC in gen2/ac2/<d->folder>/: ac.obj (+ mtl, pngs), ac.glb
 * with its motions, gait.toml and build.toml. */
static int export_ac(ac2_src *a, const char *out_dir, const ac2_build_def *d, acr_ac2_tri *tri, ac2_part *p,
                     char *err, size_t err_size) {
    char path[AC2_PATH];
    /* Models: legs, core, head, arms, booster, weapon (the order the skeleton
     * code below expects). Boosters: booster_b_of. */
    struct { uint32_t id; const char *kind, *name; } k_test[] = {
        { b_of(d->legs), "legs", "legs" }, { b_of(d->core), "core", "core" }, { b_of(d->head), "head", "head" },
        { b_of(d->arms), "arms", "arms" }, { d->booster ? booster_b_of(d->booster) : 0u, "booster", "booster" },
        { d->weapon_r ? b_of(d->weapon_r) : 0u, "weapon-r", "weapon-r" },
        /* optional (0 = none): the left-arm blade, the back units. [Gen2] 2026-12-17: AC2 loads
         * the right unit (slot 10, "...rn") from set 1 (B 600 + k + 1) and the left (slot 11,
         * "...ln") from set 2 (B 680 + k + 1): SLUS_200.14 0x1B1D78 / 0x1B1E64. Set 1 reaches
         * to -x, set 2 to +x: both hang outboard of the core's mounts. (Until now the two
         * were swapped and each unit sat inboard, toward the spine.) */
        /* the left arm: a laser blade, or a shield (drawn only: B 566 + k for F 3735 + k) */
        { d->weapon_l ? blade_b_of(d->weapon_l)
                      : d->more[2] >= 3735 && d->more[2] <= 3738 ? 566u + (d->more[2] - 3735u) : 0u, "weapon-l", "weapon-l" },
        { d->back_l ? back_l_b_of(d->back_l) : 0, "back", "back-l" },
        { d->back_r ? b_of(d->back_r) : 0, "back", "back-r" },
        /* [Gen2] 2026-12-17: the extension's two pods (F 3600 + k): the left
         * one (+x) is B 801 + k, the right B 761 + k (ELF names exb01 ... exm04) */
        { ext_b_of(d->more[1], 801), "extension", "ext-l" },
        { ext_b_of(d->more[1], 761), "extension", "ext-r" },
    };
    enum { NT = sizeof k_test / sizeof k_test[0] };
    enum { T_WEAPON_SLOT = 5, T_ARMS_SLOT = 3, T_BLADE_SLOT = 6, T_BACK_L_SLOT = 7, T_BACK_R_SLOT = 8,
           T_EXT_L_SLOT = 9, T_EXT_R_SLOT = 10 };
    /* Stats: head core arms legs booster fcs generator radiator arm_r arm_l back_l back_r */
    enum { NS = 12 };
    uint16_t w[NS][AC2_REC_WORDS];
    char names[NS][24];
    uint32_t b_ids[NS];
    memset(w, 0, sizeof w);
    memset(names, 0, sizeof names);
    /* [Gen2] a Raven's inside, extension and shield: weight and drain only */
    uint16_t mw[3][AC2_REC_WORDS];
    char mnames[3][24];
    memset(mw, 0, sizeof mw);
    memset(mnames, 0, sizeof mnames);
    for (int i = 0; i < 3; ++i)
        if (d->more[i] && !rec_words(a, d->more[i], mw[i], mnames[i], sizeof mnames[i])) {
            snprintf(path, sizeof path, "%s: shop package %u", d->name, (unsigned)d->more[i]);
            set_err(err, err_size, "Armored Core 2 AC: a part's record is missing", path);
            return 0;
        }
    for (int i = 0; i < NS; ++i) {
        const uint32_t f = (&d->head)[i];
        b_ids[i] = i == 4 ? (f ? booster_b_of(f) : 0) : i >= 9 ? k_test[T_BLADE_SLOT + (i - 9)].id : f ? b_of(f) : 0;
        if (!f && (i >= 9 || i == 4 || i == 8)) continue;   /* an empty optional slot (a Raven: booster, arm weapon too) */
        if (!rec_words(a, f, w[i], names[i], sizeof names[i])) {
            snprintf(path, sizeof path, "%s: shop package %u", d->name, (unsigned)f);
            set_err(err, err_size, "Armored Core 2 AC: a part's record is missing", path);
            return 0;
        }
    }
    for (int i = 0; i < NT; ++i)
        if ((i == T_BACK_L_SLOT && !d->back_l) || (i == T_BACK_R_SLOT && !d->back_r) ||
            (i >= T_EXT_L_SLOT && !k_test[i].id) || (i == T_BLADE_SLOT && !k_test[i].id) ||
            (i == 4 && !d->booster) ||
            (i == T_WEAPON_SLOT && !d->weapon_r))
            memset(&p[i], 0, sizeof p[i]);   /* none */
        else if (!k_test[i].id || !part_load(a, k_test[i].id, k_test[i].kind, &p[i])) {
            for (int j = 0; j < i; ++j) part_free(&p[j]);
            snprintf(path, sizeof path, "%s: %s", d->name, k_test[i].name);
            set_err(err, err_size, "Armored Core 2 AC: a part model is missing", path);
            return 0;
        }
    int ok = 1;
    uint32_t start[NT + 1] = { 0 }, used = 0;
    int anims = 0, gait_ok = 0, gset = 0;
    static ac2_gait gait;
    memset(&gait, 0, sizeof gait);
    float hand[AC2_MAX_MESHES][3];
    int arm_meshes = 0;
    acr_ac2_model_tris(p[T_ARMS_SLOT].data, p[T_ARMS_SLOT].bytes, NULL, NULL, 0, hand, AC2_MAX_MESHES, &arm_meshes);
    /* Back units sit at the origin too: they go on the core's two mount
     * markers on its back (core mesh 0's markers off the centre line, +x
     * the left), as they are stored: barrels forward, as AC2 shows them
     * deployed. How AC2 folds them when not in use is not decoded. */
    float mount[2][3];
    int mount_ok[2] = { 0, 0 }, ext_points = 0;
    float emount[2][3];
    int emount_ok[2] = { 0, 0 };   /* [Gen2] the arms' extension markers 4 / 6 (ext_mount) */
    for (int i = 0; i < NT; ++i) {
        start[i] = used;
        if (!p[i].data) continue;   /* an empty optional slot */
        /* Hand weapons sit at the origin: put them on the hands, the arms'
         * last joint on the -x side (Gen 1's right is -x), the blade on +x. */
        float off[3] = { 0, 0, 0 };
        if ((i == T_WEAPON_SLOT || i == T_BLADE_SLOT) && arm_meshes >= 8) {
            const int right = hand[3][0] < 0 ? 3 : 7;
            memcpy(off, hand[i == T_WEAPON_SLOT ? right : 10 - right], sizeof off);
        }
        const uint32_t first = used;
        used += acr_ac2_model_tris(p[i].data, p[i].bytes, off, tri + used, AC2_MAX_TRIS - used, NULL, 0, NULL);
        if (used > AC2_MAX_TRIS) used = AC2_MAX_TRIS;
        if (i == 1)   /* the core: find its back mounts */
            for (uint32_t t = first; t < used; ++t) {
                if (!tri[t].marker || tri[t].mesh != 0) continue;
                float c[3];
                for (int k = 0; k < 3; ++k) c[k] = (tri[t].p[0][k] + tri[t].p[1][k] + tri[t].p[2][k]) / 3;
                const int side = c[0] > 0.5f * ACR_AC2_SCALE ? 0 : c[0] < -0.5f * ACR_AC2_SCALE ? 1 : -1;
                if (side >= 0 && c[2] < 0 && !mount_ok[side]) { memcpy(mount[side], c, sizeof c); mount_ok[side] = 1; }
            }
        if (i == T_ARMS_SLOT)
            for (uint32_t t = first; t < used; ++t) {
                if (!tri[t].marker || (tri[t].marker_id != 4 && tri[t].marker_id != 6)) continue;
                const int side = tri[t].marker_id == 4 ? 0 : 1;
                if (emount_ok[side]) continue;
                for (int k = 0; k < 3; ++k) emount[side][k] = (tri[t].p[0][k] + tri[t].p[1][k] + tri[t].p[2][k]) / 3;
                emount_ok[side] = 1;
            }
        const int s = i - T_BACK_L_SLOT;
        if (s >= 0 && s < 2 && mount_ok[s])
            for (uint32_t t = first; t < used; ++t)
                for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) tri[t].p[c][k] += mount[s][k];
        const int e = i - T_EXT_L_SLOT;   /* [Gen2] an extension pod: on its arms marker (ext_mount) */
        if (e >= 0 && e < 2) {
            float em[3];
            ext_mount(emount, emount_ok, e, em);
            for (uint32_t t = first; t < used; ++t) {
                if (tri[t].marker) ++ext_points;   /* its launch points (0x142350) */
                for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) tri[t].p[c][k] += em[k];
            }
        }
    }
    start[NT] = used;
    /* Parts are stored assembled on two-legged legs (the waist about 7.2 m
     * up). On other legs the waist is the legs' first mesh (four legs 3.1 m,
     * caterpillars 4.5, hover 5.1): everything above the legs comes down
     * (or up) to it. waist_dy: AC2 units, + = down. */
    float waist_dy = 0;
    {
        const int lg = legs_group_of(p[0].f);
        float lp[1][3], cp[1][3];
        int ln = 0, cn = 0;
        if (lg == 3 || lg >= 5) {
            acr_ac2_model_tris(p[0].data, p[0].bytes, NULL, NULL, 0, lp, 1, &ln);
            acr_ac2_model_tris(p[1].data, p[1].bytes, NULL, NULL, 0, cp, 1, &cn);
            if (ln && cn) waist_dy = lp[0][1] - cp[0][1];
        }
        for (uint32_t t = start[1]; t < used; ++t)
            for (int c = 0; c < 3; ++c) tri[t].p[c][1] -= waist_dy * ACR_AC2_SCALE;
    }
    float floor_y = 1e9f, top = -1e9f;
    for (uint32_t t = 0; t < start[1]; ++t)          /* the legs' lowest point stands on 0 */
        if (!tri[t].marker) for (int c = 0; c < 3; ++c) if (tri[t].p[c][1] < floor_y) floor_y = tri[t].p[c][1];
    uint32_t drawn = 0;
    for (uint32_t t = 0; t < used; ++t) {
        if (tri[t].marker) continue;
        ++drawn;
        for (int c = 0; c < 3; ++c) if (tri[t].p[c][1] > top) top = tri[t].p[c][1];
    }
    char dir[AC2_PATH];
    if (d->abs_dir) snprintf(dir, sizeof dir, "%s", d->abs_dir);
    else snprintf(dir, sizeof dir, "%s/gen2/ac2/%s", out_dir, d->folder);
    snprintf(path, sizeof path, "%s", dir);
    ok = make_dirs(dir);
    /* Textures: <part>-K.png, read back into ac.glb (g_part) and removed
     * after it: the game reads only ac.glb (gen2_ac.c). [Gen2] Before
     * 2026-12-17 an ac.obj / ac.mtl copy was written as well (about 0.9 MB an
     * AC, never read); one an older import left is removed. */
    for (int i = 0; ok && i < NT; ++i)
        for (int k = 0; k < p[i].ntex; ++k) {
            snprintf(path, sizeof path, "%s/%s-%d.png", dir, k_test[i].name, k);
            ok = write_tex_png(path, &p[i].tex[k]);
        }
    int textured = 0;    /* build.toml's count: the textures the old MTL held (13 at most) */
    for (int i = 0; i < NT; ++i) textured += p[i].ntex;
    if (textured > 13) textured = 13;
    snprintf(path, sizeof path, "%s/ac.obj", dir);
    remove(path);
    snprintf(path, sizeof path, "%s/ac.mtl", dir);
    remove(path);
    if (ok) {   /* one glTF: the arms' right hand carries the weapon */
        glb *g = g_new();
        ok = g != NULL;
        if (ok) {
            const int ac = g_node(g, -1, "ac2_ac");
            g->nodes[ac].t[1] = -floor_y / ACR_AC2_SCALE;
            /* Skeleton for animation (tools/gen2/skeleton.py): legs and core at the AC's root,
             * head, arms and booster hang off the core's first mesh (the waist), so they follow
             * its twist; the weapon is on the right hand. Parts are stored assembled, so a part
             * under a mesh node is shifted back by that mesh's position. */
            static part_nodes pn[NT];
            memset(pn, 0, sizeof pn);
            int hnode = -1;
            g_part(g, &p[0], ac, dir, k_test[0].name, NULL, &pn[0]);          /* legs */
            /* Legs other than two-legged humanoids: the parts hold them
             * folded (the shop's pose, waist_dy), the motion set's rest pose
             * spreads them with the centre (node 1) higher up (four legs 5.5 m
             * where the part says 3.1). The glTF is the motion set's: legs and
             * waist on the centre, the root on the floor. */
            float glb_dy = waist_dy;
            {
                int lg_ = -1;
                const int set_ = motion_set(p[1].f, p[3].f, p[0].f, &lg_);
                float c_[3], cp_[1][3];
                int cn_ = 0;
                acr_ac2_model_tris(p[1].data, p[1].bytes, NULL, NULL, 0, cp_, 1, &cn_);
                /* Hover legs (7) keep the part's height: the set's centre would float
                 * them 2.9 m up, which AC2 doesn't show (their legs don't spread). */
                if (set_ && (lg_ == 3 || lg_ == 5 || lg_ == 6) && pn[0].n && cn_ && set_rest(a, set_, 1, c_)) {
                    pn[0].pos[0][1] = c_[1];
                    g->nodes[pn[0].node[0]].t[1] = -c_[1];
                    glb_dy = c_[1] - cp_[0][1];
                    g->nodes[ac].t[1] = 0;
                }
            }
            {   /* core, at the legs' waist */
                const int croot = g_part(g, &p[1], ac, dir, k_test[1].name, NULL, &pn[1]);
                g->nodes[croot].t[1] -= glb_dy;
            }
            const int waist = pn[1].n ? pn[1].node[0] : ac;
            for (int i = 2; i < T_WEAPON_SLOT; ++i) {
                if (!p[i].data) continue;   /* [Gen2] no booster */
                const int root = g_part(g, &p[i], waist, dir, k_test[i].name, i == T_ARMS_SLOT ? &hnode : NULL,
                                        &pn[i]);
                if (pn[1].n) { g->nodes[root].t[0] = -pn[1].pos[0][0]; g->nodes[root].t[1] = pn[1].pos[0][1];
                               g->nodes[root].t[2] = pn[1].pos[0][2]; }
            }
            if (p[T_WEAPON_SLOT].data)
                g_part(g, &p[T_WEAPON_SLOT], hnode >= 0 ? hnode : ac, dir, k_test[T_WEAPON_SLOT].name, NULL, NULL);
            if (p[T_BLADE_SLOT].data) {   /* the blade on the left hand: the arms' last mesh on +x */
                int lnode = -1;
                for (int m = 0; m < pn[T_ARMS_SLOT].n; ++m) if (pn[T_ARMS_SLOT].pos[m][0] > 0) lnode = pn[T_ARMS_SLOT].node[m];
                g_part(g, &p[T_BLADE_SLOT], lnode >= 0 ? lnode : ac, dir, k_test[T_BLADE_SLOT].name, NULL, NULL);
            }
            for (int s = 0; s < 2; ++s) {   /* back units on the waist, at the core's mounts */
                ac2_part *bp = &p[T_BACK_L_SLOT + s];
                if (!bp->data) continue;
                part_nodes bn;
                memset(&bn, 0, sizeof bn);
                const int root = g_part(g, bp, waist, dir, k_test[T_BACK_L_SLOT + s].name, NULL, &bn);
                if (!pn[1].n || !bn.n || !mount_ok[s]) continue;
                g->nodes[root].t[0] = -pn[1].pos[0][0]; g->nodes[root].t[1] = pn[1].pos[0][1];
                g->nodes[root].t[2] = pn[1].pos[0][2];
                gnode *m0 = &g->nodes[bn.node[0]];   /* the unit's first mesh is at its origin */
                for (int c = 0; c < 3; ++c) m0->t[c] = mount[s][c] / ACR_AC2_SCALE;   /* same axes as the glTF */
            }
            for (int e = 0; e < 2; ++e) {   /* [Gen2] the extension's pods on the waist, at the arms' markers (ext_mount) */
                ac2_part *ep = &p[T_EXT_L_SLOT + e];
                if (!ep->data) continue;
                part_nodes en;
                memset(&en, 0, sizeof en);
                const int root = g_part(g, ep, waist, dir, k_test[T_EXT_L_SLOT + e].name, NULL, &en);
                if (!pn[1].n || !en.n) continue;
                g->nodes[root].t[0] = -pn[1].pos[0][0]; g->nodes[root].t[1] = pn[1].pos[0][1];
                g->nodes[root].t[2] = pn[1].pos[0][2];
                float em[3];
                ext_mount(emount, emount_ok, e, em);
                gnode *m0 = &g->nodes[en.node[0]];
                for (int c = 0; c < 3; ++c) m0->t[c] += em[c] / ACR_AC2_SCALE;
            }
            int lg = -1;
            const int set = gset = motion_set(p[1].f, p[3].f, p[0].f, &lg);
            float hm[3];   /* head on the set's head mount (node 12), not the head file's pivot */
            if (set && pn[2].n && pn[1].n && set_rest(a, set, 12, hm)) {
                float *t = g->nodes[pn[2].node[0]].t;
                t[0] = pn[1].pos[0][0] + hm[0]; t[1] = -(pn[1].pos[0][1] + hm[1]); t[2] = -(pn[1].pos[0][2] + hm[2]);
            }
            /* Every leg kind: humanoid (legs groups 0-2) and light reverse
             * joint (4) by the biped node map (33 or 32 nodes), heavy reverse
             * joint (3), four legs (5), caterpillar (6) and hover (7) by their
             * own (g_motions). */
            if (set) {
                const part_nodes slots[3] = { pn[0], pn[1], pn[3] };
                anims = g_motions(g, a, set, lg, slots, &gait);
                gait_ok = anims > 0;
            }
            snprintf(path, sizeof path, "%s/ac.glb", dir);
            ok = g_save(g, path);
            g_free(g);
            free(g);
        }
    }
    {   /* the loose textures are in ac.glb now */
        char png[AC2_PATH];
        for (int i = 0; i < NT; ++i)
            for (int k = 0; k < AC2_MAX_TEX; ++k) {
                snprintf(png, sizeof png, "%s/%s-%d.png", dir, k_test[i].name, k);
                remove(png);
            }
    }
    if (ok && gait_ok) {   /* the walk numbers the movement code reads (gen2_ac.c gen2_ac_gait) */
        snprintf(path, sizeof path, "%s/gait.toml", dir);
        FILE *gf = fopen(path, "w");
        ok = gf != NULL;
        if (ok) {
            fprintf(gf, "# Armored Core 2 AC's gait (%s), from motion set B %d (Gen 2 project).\n"
                        "# Per direction 0-7: walk start 1 + 2d, walk loop 2 + 2d; frames and how far\n"
                        "# the root moves over the clip (AC2 units, 1 = 1 m). Speed = loop_dist / loop_frames.\n"
                        "motion_set = %d\n", d->name, gset, gset);
            const char *const keys[4] = { "start_frames", "start_dist", "loop_frames", "loop_dist" };
            for (int q = 0; q < 4; ++q) {
                fprintf(gf, "%-13s= [", keys[q]);
                for (int d = 0; d < 8; ++d) {
                    const int m = (q < 2 ? 1 : 2) + 2 * d;
                    if (q & 1) fprintf(gf, "%s%.3f", d ? ", " : "", (double)gait.dist[m]);
                    else fprintf(gf, "%s%u", d ? ", " : "", (unsigned)gait.frames[m]);
                }
                fprintf(gf, "]\n");
            }
            fprintf(gf, "crouch_frames = %u   # motion 35, jump squat\nland_frames   = %u   # motion 38\n"
                        "hard_land_frames = %u   # motion 51\n",
                    (unsigned)gait.frames[35], (unsigned)gait.frames[38], (unsigned)gait.frames[51]);
            ok = fclose(gf) == 0;
        }
    }
    if (ok) {
        snprintf(path, sizeof path, "%s/build.toml", dir);
        /* [Gen2] 2026-12-10: only a unit whose own motion bank folds it
         * (laser, grenade, plasma and pulse cannons; the chain gun has no
         * motions and the linear gun only opens its sides) */
        ac2_fold fd[2];
        int fold[2] = { 0, 0 };
        {
            size_t n10ac2 = 0, n10aa = 0;
            uint8_t *f10ac2 = src_read(a, 10, &n10ac2), *f10aa = g_naa ? src_read(a, AA_F10, &n10aa) : NULL;
            const uint32_t back[2] = { d->back_l, d->back_r };
            for (int side = 0; side < 2; ++side) {
                memset(&fd[side], 0, sizeof fd[side]);
                if (!back_is_cannon(a, back[side])) continue;
                /* [Gen2] Another Age's units: its own weapon table */
                const uint8_t *f10 = aa_by_f(back[side]) ? f10aa : f10ac2;
                const size_t n10 = aa_by_f(back[side]) ? n10aa : n10ac2;
                const size_t wo = AC2_WEAPON_ROWS + 0x80u * w[10 + side][9];
                const unsigned dep = f10 && wo + 0x80 <= n10 ? f10[wo + 0x12] : 1u, st = f10 && wo + 0x80 <= n10 ? f10[wo + 0x13] : 2u;
                if (back_fold_read(a, b_ids[10 + side], dep, st, &fd[side])) fold[side] = (int)b_ids[10 + side];
            }
            free(f10ac2);
            free(f10aa);
        }
        ac2_fcs fcs;
        if (d->fcs) fcs_read(a, d->fcs, &fcs); else memset(&fcs, 0, sizeof fcs);
        /* [Gen2] the extension's weapon row (w11, kinds 2 and 3: file 10) */
        unsigned extw[5] = { 0, 0, 0, 0, (unsigned)ext_points };
        if (d->more[1] && ((mw[1][7] & 0xFF) == 2 || (mw[1][7] & 0xFF) == 3)) {
            size_t n10 = 0;
            uint8_t *f10 = src_read(a, 10, &n10);
            const size_t wo = AC2_WEAPON_ROWS + 0x80u * mw[1][11];
            if (f10 && mw[1][11] < 128 && wo + 0x80 <= n10) {
                const int energy = le16(f10 + wo + 24) == 0x27;
                extw[0] = le16(f10 + wo + 4);                    /* ammo w2 */
                extw[1] = energy ? le16(f10 + wo + 6) : 0u;     /* energy a shot w3 (energy rows only) */
                extw[2] = le16(f10 + wo + 16) & 0xFF;            /* reload: w8 low byte */
                extw[3] = le16(f10 + wo + 26);                   /* attack w13 */
            }
            free(f10);
        }
        ok = write_build_toml(path, d, w, names, b_ids, NS, (double)(top - floor_y), drawn, textured, anims, mw, mnames, fold,
                              fd, &fcs, extw);
    }
    for (int i = 0; i < NT; ++i) part_free(&p[i]);
    if (!ok && err && !err[0]) set_err(err, err_size, "cannot write", path);
    return ok;
}


/* [Gen2] The arena's Ravens (roadmap step 3): the rank table (file 2200) and
 * each Raven's record (2200 + k, acr_arena_ac2.h), assembled like the ACs
 * above in gen2/ac2/arena/RR-<pilot>/, with raven.toml, ai.toml (ACR's AI
 * builder), ac2-ai.toml and emblem.png beside. A Raven whose parts can't all
 * be built is left out (logged), the others still are. Returns how many. */
typedef struct ac2_raven_entry { char folder[48], name[48]; } ac2_raven_entry;
static int export_ravens(ac2_src *a, const char *out_dir, acr_ac2_tri *tri, ac2_part *p, ac2_raven_entry *list,
                         int max) {
    size_t n = 0;
    uint8_t *table = src_read(a, ACR_AC2_RANK_FILE, &n);
    static int start[ACR_AC2_RAVENS_MAX];
    static char pilot[ACR_AC2_RAVENS_MAX][48];
    int player = 0;
    const int top = acr_ac2_rank_table(table, n, start, pilot, &player);
    free(table);
    static acr_ac2_raven r;
    int count = 0;
    /* By starting rank: row k of the table is Raven k (its name, file 2200 + k)
     * and gives the rank it starts at (acr_arena_ac2.h). */
    for (int rank = 1; rank <= top && count < max; ++rank) {
        const int raven = acr_ac2_raven_at(start, top, rank);
        if (!raven) continue;   /* the player's starting place */
        size_t bytes = 0;
        uint8_t *d = src_read(a, ACR_AC2_RANK_FILE + (uint32_t)raven, &bytes);
        const int ok = d && bytes > ACR_AC2_RAVEN_REC &&
                       acr_ac2_raven_parse(d + ACR_AC2_RAVEN_REC, bytes - ACR_AC2_RAVEN_REC, &r);
        free(d);
        if (!ok) { fprintf(stderr, "acr-import: AC2 arena rank %d: no Raven record\n", rank); continue; }
        snprintf(r.pilot, sizeof r.pilot, "%s", pilot[raven]);
        r.number = raven;
        r.rank = rank;
        char slug[24];
        size_t k = 0;
        for (const char *c = r.pilot; *c && k + 1 < sizeof slug; ++c)
            if (isalnum((unsigned char)*c)) slug[k++] = (char)tolower((unsigned char)*c);
            else if (k && slug[k - 1] != '-') slug[k++] = '-';
        while (k && slug[k - 1] == '-') --k;
        slug[k] = 0;
        ac2_raven_entry *e = &list[count];
        snprintf(e->folder, sizeof e->folder, "arena/%02d-%s", rank, slug);
        snprintf(e->name, sizeof e->name, "%d. %.24s - %.16s", rank, r.pilot, r.ac);
        for (char *c = e->name; *c; ++c) *c = (char)toupper((unsigned char)*c);
        /* The left arm: a laser blade is fitted (F 3730-3734), a shield only
         * counts for its weight. Back units by their set-1 package (F 3620 + k),
         * as the step 2 builds name them; the record's slot 10 (game numbers
         * 1000 + k, model codes "...rn") is the right one, 11 (1100 + k) the left. */
        const uint32_t left = r.shop[ACR_AC2_SLOT_ARM_L];
        const int blade = left >= GEN2_BLADE_FIRST_F && left < GEN2_BLADE_FIRST_F + GEN2_BLADE_COUNT;
        const uint16_t pr = r.part[ACR_AC2_SLOT_BACK_R], pl = r.part[ACR_AC2_SLOT_BACK_L];
        const ac2_build_def def = {
            e->folder, e->name,
            (uint16_t)r.shop[ACR_AC2_SLOT_HEAD], (uint16_t)r.shop[ACR_AC2_SLOT_CORE], (uint16_t)r.shop[ACR_AC2_SLOT_ARMS],
            (uint16_t)r.shop[ACR_AC2_SLOT_LEGS], (uint16_t)r.shop[ACR_AC2_SLOT_BOOSTER], (uint16_t)r.shop[ACR_AC2_SLOT_FCS],
            (uint16_t)r.shop[ACR_AC2_SLOT_GENERATOR], (uint16_t)r.shop[ACR_AC2_SLOT_RADIATOR],
            (uint16_t)r.shop[ACR_AC2_SLOT_ARM_R],
            (uint16_t)(blade ? left : 0),
            (uint16_t)(pl == 0xFFFF ? 0 : GEN2_BACK_FIRST_F + (pl - 1100)),
            (uint16_t)(pr == 0xFFFF ? 0 : GEN2_BACK_FIRST_F + (pr - 1000)),
            { (uint16_t)r.shop[ACR_AC2_SLOT_INSIDE], (uint16_t)r.shop[ACR_AC2_SLOT_EXTENSION], (uint16_t)(blade ? 0 : left) },
            0, NULL,
        };
        char err[300] = { 0 }, dir[AC2_PATH];
        if (!export_ac(a, out_dir, &def, tri, p, err, sizeof err)) {
            fprintf(stderr, "acr-import: AC2 arena rank %d (%s) left out: %s\n", rank, r.pilot, err);
            continue;
        }
        snprintf(dir, sizeof dir, "%s/gen2/ac2/%s", out_dir, e->folder);
        if (!acr_ac2_raven_write(&r, top, dir)) {
            fprintf(stderr, "acr-import: AC2 arena rank %d: cannot write in %s\n", rank, dir);
            continue;
        }
        ++count;
    }
    return count;
}

/* [Gen2] B2, the Gen 2 garage and shop (2026-12-14): every shop part of
 * the F block (3400-3765; the back units' second set 3660-3691 is the
 * first's left-side copy and is left out) with its record, as
 * gen2/ac2/shop.toml (src/gen2/acr_gen2_garage.h reads it). Per part:
 * f, cat, name, type, price, maker, the record's u16 words from +114 and,
 * for a weapon, its file 10 row [attack w13, ammo w2, ammo price or
 * energy a shot w3, reload w8]. */
static const struct { uint16_t lo, hi; const char *cat; } k_shop_cats[] = {
    { 3400, 3411, "head" }, { 3420, 3425, "core" }, { 3430, 3452, "arms" }, { 3460, 3490, "legs" },
    { 3500, 3506, "booster" }, { 3520, 3529, "fcs" }, { 3540, 3547, "generator" }, { 3560, 3567, "radiator" },
    { 3580, 3586, "inside" }, { 3600, 3607, "extension" }, { 3620, 3651, "back" }, { 3700, 3724, "arm_r" },
    { 3730, 3738, "arm_l" }, { 3750, 3765, "option" },
};

static int export_shop(ac2_src *a, const char *out_dir) {
    char path[AC2_PATH];
    snprintf(path, sizeof path, "%s/gen2/ac2/shop.toml", out_dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    size_t n10 = 0;
    uint8_t *f10 = src_read(a, 10, &n10);
    fprintf(f, "# Armored Core 2's shop: every part, read from your disc by acr-import (AC2DATA.BIN F block,\n"
               "# docs/research/gen2-archive.md). w = the record's u16 words from +114 (w0 weight, w1 energy\n"
               "# drain ...); weapon = its file 10 row [attack, ammo, ammo price or energy a shot, reload].\n"
               "# The Gen 2 garage reads it (src/gen2/acr_gen2_garage.c). Gen 2 project.\n");
    int count = 0;
    for (size_t c = 0; c < sizeof k_shop_cats / sizeof k_shop_cats[0]; ++c)
        for (uint32_t id = k_shop_cats[c].lo; id <= k_shop_cats[c].hi; ++id) {
            size_t n = 0;
            uint8_t *pkg = src_read(a, id, &n);
            const uint8_t *r = pkg ? join_record(pkg, n) : NULL;
            if (!r || (size_t)(r - pkg) + 114 + 2 * AC2_REC_WORDS > n) { free(pkg); continue; }
            char name[20], type[20];
            rec_text(r, 18, name);
            rec_text(r + 18, 18, type);
            for (char *q = name; *q; ++q) if (*q == '"' || *q == '\\') *q = ' ';
            for (char *q = type; *q; ++q) if (*q == '"' || *q == '\\') *q = ' ';
            uint16_t w[AC2_REC_WORDS];
            for (int i = 0; i < AC2_REC_WORDS; ++i) w[i] = le16(r + 114 + 2 * i);
            fprintf(f, "\n[[part]]\nf = %u\ncat = \"%s\"\nname = \"%s\"\ntype = \"%s\"\nprice = %lu\nmaker = %u\nw = [",
                    (unsigned)id, k_shop_cats[c].cat, name, type, (unsigned long)le32(r + 36), (unsigned)r[40]);
            for (int i = 0; i < AC2_REC_WORDS; ++i) fprintf(f, "%s%u", i ? ", " : "", (unsigned)w[i]);
            fprintf(f, "]\n");
            /* the weapon row: right-arm guns and back weapons w9, extensions w11,
             * inside w9, weapon arms w21 (gen2-archive.md) */
            const char *cat = k_shop_cats[c].cat;
            unsigned row = 0;
            if (!strcmp(cat, "arm_r") || !strcmp(cat, "inside") || (!strcmp(cat, "back") && w[9])) row = w[9];
            else if (!strcmp(cat, "extension") && (w[7] == 2 || w[7] == 3)) row = w[11];
            else if (!strcmp(cat, "arms") && id >= 3445) row = w[21];
            const size_t wo = AC2_WEAPON_ROWS + 0x80u * row;
            if (row && f10 && wo + 0x80 <= n10)
                fprintf(f, "weapon = [%u, %u, %u, %u]\n", (unsigned)le16(f10 + wo + 26), (unsigned)le16(f10 + wo + 4),
                        (unsigned)le16(f10 + wo + 6), (unsigned)le16(f10 + wo + 16));
            free(pkg);
            ++count;
        }
    free(f10);
    return fclose(f) == 0 && count > 0;
}

/* [Gen2] B2: the disc files the garage's AC builder needs (acr_ac2_assemble),
 * as a split folder, gen2/ac2/src/<group>/NNNNN.z: file 10 (the weapon
 * rows), the B block (part models, motion sets, motion banks) and the F block
 * (shop packages: textures and records). Each is compressed (u32 size, then
 * a zlib stream; src_read inflates it): 110 MB as plain copies, about 18 MB
 * so. A plain NNNNN.bin an older import left is removed (same bytes). */
static int copy_sources(ac2_src *a, const char *out_dir) {
    static const struct { uint32_t lo, hi; } k[] = { { 10, 10 }, { 300, 899 }, { 3400, 3801 } };
    char path[AC2_PATH];
    int copied = 0;
    for (size_t r = 0; r < sizeof k / sizeof k[0]; ++r)
        for (uint32_t id = k[r].lo; id <= k[r].hi; ++id) {
            size_t n = 0;
            uint8_t *d = src_read(a, id, &n);
            if (!d) continue;
            snprintf(path, sizeof path, "%s/gen2/ac2/src/%s", out_dir, group_of(id));
            int ok = make_dirs(path);
            size_t zn = 0;
            uint8_t *z = ok ? acr_zlib_compress(d, n, &zn) : NULL;
            free(d);
            ok = z != NULL;
            if (ok) {
                snprintf(path, sizeof path, "%s/gen2/ac2/src/%s/%05u.z", out_dir, group_of(id), (unsigned)id);
                const uint8_t size[4] = { (uint8_t)n, (uint8_t)(n >> 8), (uint8_t)(n >> 16), (uint8_t)(n >> 24) };
                FILE *f = fopen(path, "wb");
                ok = f && fwrite(size, 1, 4, f) == 4 && fwrite(z, 1, zn, f) == zn;
                if (f && fclose(f) != 0) ok = 0;
            }
            free(z);
            if (!ok) return 0;
            snprintf(path, sizeof path, "%s/gen2/ac2/src/%s/%05u.bin", out_dir, group_of(id), (unsigned)id);
            remove(path);
            ++copied;
        }
    return copied > 0;
}

int acr_ac2_assemble(const char *src_dir, const char *folder, const acr_ac2_custom *c, char *err, size_t err_size) {
    if (err && err_size) err[0] = 0;
    if (!src_dir || !folder || !c) { set_err(err, err_size, "nothing to build", NULL); return 0; }
    ac2_src *a = calloc(1, sizeof *a);
    acr_ac2_tri *tri = malloc(sizeof *tri * AC2_MAX_TRIS);
    ac2_part *p = calloc(12, sizeof *p);
    if (!a || !tri || !p) { free(a); free(tri); free(p); set_err(err, err_size, "out of memory", NULL); return 0; }
    a->dir = src_dir;
    aa_load(src_dir);   /* [Gen2] Another Age's parts, if imported */
    /* The left arm: a laser blade is fitted as one, a shield is drawn and
     * counted (as the arena Ravens: export_ravens). */
    const int blade = (c->arm_l >= GEN2_BLADE_FIRST_F && c->arm_l < GEN2_BLADE_FIRST_F + GEN2_BLADE_COUNT) ||
                      (aa_by_f(c->arm_l) && aa_by_f(c->arm_l)->blade);
    const ac2_build_def def = {
        "garage", c->name ? c->name : "GEN 2 GARAGE AC",
        c->head, c->core, c->arms, c->legs, c->booster, c->fcs, c->generator, c->radiator, c->arm_r,
        (uint16_t)(blade ? c->arm_l : 0), c->back_l, c->back_r,
        { c->inside, c->extension, (uint16_t)(blade ? 0 : c->arm_l) },
        c->option_mask, folder,
    };
    const int ok = make_dirs(folder) && export_ac(a, NULL, &def, tri, p, err, err_size);
    if (!ok && err && !err[0]) set_err(err, err_size, "cannot write", folder);
    free(p);
    free(tri);
    src_close(a);
    return ok;
}

/* ---- [Gen2] the battle HUD's pictures (docs/research/gen2-hud.md) ---- */

/* File 10 holds AC2's HUD textures, each a record: u32 record bytes, u32
 * pixel bytes, u32 1, 0, the GS TEX0 it is loaded with, then the pixels
 * (linear) and the palette (RGBA, PS2 alpha 0-128). The game's TEX0 copies
 * (0x3C2988..) name the six the battle HUD draws with: four 256 x 256
 * 4-bit sheets (A-D), the 8-bit radar scope sheet (E, 256 x 128) and the
 * speed dial (F, 128 x 128: its alpha runs round the ring, read by the
 * GS alpha test as the speed climbs). Three 64 x 64 4-bit sheets hold the
 * lock-on markers (0x159080's sprite tables at 0x3C9710, tools/gen2/hud_sight.py):
 * the leader line, LOCK, digits and the missile lock boxes (sight-a), arcs
 * (sight-b) and the brackets (sight-c). */
static const struct { uint64_t tex0; const char *name; } k_hud_tex[] = {
    { 0x8007ec0622411180ull, "hud-a" },   /* AP, energy, fonts, labels */
    { 0x8007ec0622c11180ull, "hud-b" },   /* weapon slot names, panels */
    { 0x8007ec0622411580ull, "hud-c" },   /* weapon pictures, messages */
    { 0x8007ec0622c11580ull, "hud-d" },   /* frames, radar ring */
    { 0x8007e085e13139c0ull, "hud-e" },   /* radar scopes */
    { 0x8007ed05dd30b980ull, "hud-f" },   /* the speed dial's ring */
    { 0x8007ed859a405980ull, "sight-a" }, /* lock markers: LOCK, digits, boxes */
    { 0x8007eda59a4059c0ull, "sight-b" }, /* arcs */
    { 0x8007edc59a405a00ull, "sight-c" }, /* lock markers: brackets */
};

/* The texel colours are doubled here and the PNG's alpha too (PS2 128 =
 * full), but a grey is only brought up to 255 at 160: ACR tints with
 * colour x 160 / 128 to match the PS2's texture x colour / 128
 * (battle_hud_gen2.c). */
static int write_hud_tex(const uint8_t *rec, size_t room, const char *path) {
    const uint32_t total = le32(rec), pix = le32(rec + 4);
    const uint64_t t0 = le64(rec + 16);
    const unsigned psm = (unsigned)(t0 >> 20) & 63, w = 1u << ((t0 >> 26) & 15), h = 1u << ((t0 >> 30) & 15);
    const int four = psm == 0x14 || psm == 0x24 || psm == 0x2c;
    const unsigned ncol = four ? 16 : 256;
    if (total > room || 0x20u + pix + ncol * 4 > total || pix < (four ? w * h / 2 : w * h)) return 0;
    uint8_t *px = malloc((size_t)w * h);
    if (!px) return 0;
    const uint8_t *src = rec + 0x20, *pal = rec + 0x20 + pix;
    for (unsigned i = 0; i < w * h; ++i) px[i] = four ? (uint8_t)(i & 1 ? src[i >> 1] >> 4 : src[i >> 1] & 15) : src[i];
    uint8_t rgb[768] = { 0 }, alpha[256] = { 0 };
    for (unsigned i = 0; i < ncol; ++i) {
        /* 8-bit palettes are stored in the GS's CSM1 order: swap bits 3 and 4 */
        const unsigned j = four ? i : ((i & 0xe7u) | ((i & 8u) << 1) | ((i & 16u) >> 1));
        for (int c = 0; c < 3; ++c) {
            const unsigned v = pal[4 * j + (unsigned)c] * 255u / 160u;
            rgb[3 * i + (unsigned)c] = (uint8_t)(v > 255 ? 255 : v);
        }
        const unsigned a = pal[4 * j + 3] * 2u;
        alpha[i] = (uint8_t)(a > 255 ? 255 : a);
    }
    const int ok = acr_write_png8(path, w, h, px, rgb, alpha);
    free(px);
    return ok;
}

static void export_hud(ac2_src *a, const char *out_dir) {
    size_t n = 0;
    uint8_t *d = src_read(a, 10, &n);
    if (!d) return;
    char dir[AC2_PATH], path[AC2_PATH];
    snprintf(dir, sizeof dir, "%s/gen2/ac2/hud", out_dir);
    if (make_dirs(dir))
        for (size_t t = 0; t < sizeof k_hud_tex / sizeof k_hud_tex[0]; ++t)
            for (size_t o = 0; o + 0x20 <= n; o += 0x20)   /* the first record with that TEX0 */
                if (le32(d + o + 8) == 1 && le32(d + o + 12) == 0 && le64(d + o + 16) == k_hud_tex[t].tex0) {
                    snprintf(path, sizeof path, "%s/%s.png", dir, k_hud_tex[t].name);
                    if (write_hud_tex(d + o, n - o, path)) break;
                }
    free(d);
}
/* [Gen2] acr_sfx_ac2's reader: a file as src_read gives it. */
static uint8_t *sfx_read(void *ctx, uint32_t id, size_t *bytes) { return src_read((ac2_src *)ctx, id, bytes); }

/* [Gen2] AC2's weapon, hit and boost effects (disc files 1, 2, 3 and 10) into
 * gen2/ac2/fx. Missing files only leave the effects out: Gen 2 ACs then keep
 * Gen 1's effects. */
static void export_fx(ac2_src *a, const char *out_dir) {
    size_t n[4] = {0};
    static const uint32_t ids[4] = {1, 2, 3, 10};
    uint8_t *d[4];
    for (int i = 0; i < 4; ++i) d[i] = src_read(a, ids[i], &n[i]);
    char err[256] = "";
    if (d[0] && d[1] && d[3] && acr_export_ac2_fx(d[0], n[0], d[1], n[1], d[2], n[2], d[3], n[3], out_dir, err, sizeof err) <= 0)
        fprintf(stderr, "acr-import: AC2 effects left out: %s\n", err[0] ? err : "no effects found");
    for (int i = 0; i < 4; ++i) free(d[i]);
}

/* [Gen2] AC2's preset emblems: F 3800 (a JOIN package) holds the 40 that
 * the garage's EMBLEM screen offers, each a 128 x 128 8-bit texture (the
 * 0x20 header, pixels, 256 RGBA with the CSM1 row swap; alpha 0x80 =
 * opaque), in the game's order. Written as gen2/ac2/emblems/NN.png (00-39)
 * for the Gen 2 garage's emblem picker. Returns how many (0: none on this
 * disc, not an error). */
int acr_ac2_preset_emblems(const uint8_t *pkg, size_t bytes, uint8_t (*pix)[128 * 128], uint8_t (*rgb)[256 * 3],
                           uint8_t (*alpha)[256], int max) {
    int n = 0;
    for (size_t o = 0; o + 0x20 + 0x4000 + 0x400 <= bytes && n < max; o += 16) {
        const uint8_t *h = pkg + o;
        if (le32(h) != 0x4420u || le32(h + 4) != 0x4000u) continue;
        const uint64_t t0 = le64(h + 16);
        if (((t0 >> 20) & 0x3F) != 0x13 || ((t0 >> 26) & 0xF) != 7 || ((t0 >> 30) & 0xF) != 7) continue;
        memcpy(pix[n], h + 0x20, 128 * 128);
        const uint8_t *pal = h + 0x20 + 0x4000;
        for (unsigned i = 0; i < 256; ++i) {
            const unsigned src = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1);
            memcpy(rgb[n] + 3 * i, pal + 4 * src, 3);
            const unsigned a = pal[4 * src + 3] * 2u;
            alpha[n][i] = (uint8_t)(a > 255 ? 255 : a);
        }
        ++n;
        o += 0x20 + 0x4000 + 0x400 - 16;
    }
    return n;
}

static int export_emblems(ac2_src *a, const char *out_dir) {
    size_t n = 0;
    uint8_t *pkg = src_read(a, 3800, &n);
    if (!pkg) return 1;
    static uint8_t pix[ACR_AC2_EMBLEMS][128 * 128], rgb[ACR_AC2_EMBLEMS][256 * 3], alpha[ACR_AC2_EMBLEMS][256];
    const int count = acr_ac2_preset_emblems(pkg, n, pix, rgb, alpha, ACR_AC2_EMBLEMS);
    free(pkg);
    char dir[AC2_PATH], path[AC2_PATH];
    snprintf(dir, sizeof dir, "%s/gen2/ac2/emblems", out_dir);
    if (count && !make_dirs(dir)) return 0;
    for (int i = 0; i < count; ++i) {
        snprintf(path, sizeof path, "%s/%02d.png", dir, i);
        if (!acr_write_png8(path, 128, 128, pix[i], rgb[i], alpha[i])) return 0;
    }
    return 1;
}

static int export_all(ac2_src *a, const char *out_dir, uint32_t *parts, char *err, size_t err_size) {
    if (parts) *parts = 0;
    g_naa = 0;   /* AC2's own ids only */
    acr_ac2_tri *tri = malloc(sizeof *tri * AC2_MAX_TRIS);
    ac2_part *p = calloc(12, sizeof *p);
    if (!tri || !p) { free(tri); free(p); set_err(err, err_size, "out of memory", NULL); return 0; }
    char path[AC2_PATH];
    int ok = 1;
    for (size_t r = 0; ok && r < sizeof k_ranges / sizeof k_ranges[0]; ++r)
        for (uint32_t id = k_ranges[r].first; ok && id <= k_ranges[r].last; ++id) {
            if (!part_load(a, id, k_ranges[r].kind, &p[0])) continue;
            ok = export_part(&p[0], out_dir, tri);
            if (!ok) snprintf(path, sizeof path, "%s/gen2/ac2/parts/%s/%04u", out_dir, k_ranges[r].kind, (unsigned)id);
            else if (parts) ++*parts;
            part_free(&p[0]);
        }
    if (!ok) { free(tri); free(p); set_err(err, err_size, "cannot write", path); return 0; }

    /* Gen 2 hand weapons for the Gen 1 garage (parts/hand/gen2, models/hand),
     * back units and blades for the AI opponents (parts/back|blade/gen2-ai). */
    if (!export_hand_weapons(a, out_dir, tri, NULL) || !export_back_and_blades(a, out_dir)) {
        free(tri); free(p);
        set_err(err, err_size, "cannot write the Gen 2 hand weapons in", out_dir);
        return 0;
    }
    /* [Gen2] B2: the shop's parts and the garage's AC builder's sources */
    if (!export_shop(a, out_dir) || !copy_sources(a, out_dir) || !export_emblems(a, out_dir)) {
        free(tri); free(p);
        set_err(err, err_size, "cannot write the Gen 2 shop and garage files in", out_dir);
        return 0;
    }

    /* The assembled ACs: the test AC, then the Gen 2 AI opponents, and the
     * list GEN 2 TEST reads (gen2/ac2/acs.toml). */
    for (size_t i = 0; ok && i < sizeof k_builds / sizeof k_builds[0]; ++i)
        ok = export_ac(a, out_dir, &k_builds[i], tri, p, err, err_size);
    static ac2_raven_entry ravens[ACR_AC2_RAVENS_MAX];
    const int nravens = ok ? export_ravens(a, out_dir, tri, p, ravens, ACR_AC2_RAVENS_MAX) : 0;   /* [Gen2] step 3 */
    if (ok) {
        snprintf(path, sizeof path, "%s/gen2/ac2/acs.toml", out_dir);
        FILE *f = fopen(path, "w");
        ok = f != NULL;
        if (ok) {
            fprintf(f, "# Armored Core 2 ACs for GEN 2 TEST, in the order it lists them (acr-import, Gen 2 project).\n"
                       "# ac = a folder under gen2/ac2/ (ac.glb, gait.toml, build.toml).\n");
            for (size_t i = 0; i < sizeof k_builds / sizeof k_builds[0]; ++i)
                fprintf(f, "ac = \"%s\"\nname = \"%s\"\n", k_builds[i].folder, k_builds[i].name);
            if (nravens) fprintf(f, "\n# The arena's Ravens, top rank first (gen2/ac2/arena, roadmap step 3)\n");
            for (int i = 0; i < nravens; ++i)
                fprintf(f, "ac = \"%s\"\nname = \"%s\"\n", ravens[i].folder, ravens[i].name);
            ok = fclose(f) == 0;
        }
        if (!ok) set_err(err, err_size, "cannot write", path);
    }
    free(tri);
    free(p);
    if (ok) export_stages(a, out_dir);   /* [Gen2] the arena's stages (roadmap step 1) */
    if (ok) export_hud(a, out_dir);      /* [Gen2] the battle HUD's pictures */
    if (ok) {   /* [Gen2] the fight's sounds and the computer voices (acr_sfx_ac2.h) */
        char why[256] = "";
        if (!acr_ac2_sfx_export(sfx_read, a, out_dir, why, sizeof why))
            fprintf(stderr, "Armored Core 2 sounds left out: %s\n", why);
    }
    if (ok) export_fx(a, out_dir);       /* [Gen2] weapon and hit effects */
    if (ok) {   /* [Gen2] the story missions: list, briefings, mission maps, their units and radio */
        char why[256] = "";
        if (!acr_ac2_missions_export(missions_read, a, out_dir, why, sizeof why))
            fprintf(stderr, "Armored Core 2 missions left out: %s\n", why);
    }
    return ok;
}

/* ==== [Gen2] Another Age's new parts (2026-12-17) ====
 * Armored Core 2: Another Age (USA, SLUS_202.49, AC25DATA.BIN) sells 26 parts
 * Armored Core 2 doesn't (docs/research/gen2-aa-diff.md). AC2 stays the Gen 2
 * base (the project's rule): only those new parts are taken, with Another
 * Age's own records, models and weapon rows, and added to the Gen 2 shop.
 * Another Age's file ids drift from its table and its parts sit at other ids
 * than AC2's, so nothing here goes by id: shop packages are found as JOIN
 * headers and models as model headers in the F and B blocks' byte streams,
 * and each new part's model is placed by its neighbours in the shop order,
 * whose models are AC2's own (the same geometry, matched by a signature).
 * Needs the AC2 import first (gen2/ac2/shop.toml and src/). Writes into
 * gen2/ac2/src/G (aa-parts.txt maps it), gen2/ac2/shop-aa.toml, and the Gen 1
 * weapon parts the fights use (parts/hand|back|blade/gen2-ai).
 * docs/research/gen2-another-age.md. */

#define AA_HAND_INDEX0  70    /* past AC2's hand weapons (40-64) */
#define AA_BACK_INDEX0  120   /* past AC2's back units (80-111) */
#define AA_BLADE_INDEX0 20    /* past AC2's blades (10-14) */
#define AA_MAX_PKG 400
#define AA_AC2_SHOP_MAX 300
#define AA_MAX_MODELS 1024
/* The F block's and B block's ids (the streams run from the first to the
 * last of them, with some sectors' margin on the disc). */
#define AA_B_LO 300
#define AA_B_HI 899
#define AA_F_LO 3400
#define AA_F_HI 3801

int acr_disc_is_aa(acr_disc *disc) {
    find_ctx f = { "SLUS_202.49", 0, 0, 0 };
    acr_iso_walk(disc, find_visit, &f);
    return f.found;
}

/* One block (B or F) of AC25DATA.BIN as a byte stream: sectors [lo, hi) of
 * the file on the disc, or a split folder's files one after another. */
typedef struct aa_stream {
    acr_disc *disc;
    uint32_t lba, lo, hi;
    char (*path)[AC2_PATH];
    uint64_t *start;
    int nfiles;
    uint64_t total;
    FILE *fp;
    int fp_at;
    uint32_t cached;
    uint8_t sec[2048];
    /* [Gen2] the AC2 import's compressed copies (copy_sources): files whose
     * path ends .z are inflated whole when first read, one at a time */
    uint8_t *mem;
    int mem_at;
} aa_stream;

static void aa_stream_close(aa_stream *s) {
    if (s->fp) fclose(s->fp);
    free(s->mem);
    free(s->path);
    free(s->start);
    memset(s, 0, sizeof *s);
}

static int aa_stream_split(aa_stream *s, const char *dir, uint32_t lo, uint32_t hi) {
    memset(s, 0, sizeof *s);
    s->path = calloc(hi - lo + 1, sizeof *s->path);
    s->start = calloc(hi - lo + 1, sizeof *s->start);
    s->fp_at = s->mem_at = -1;
    if (!s->path || !s->start) return 0;
    for (uint32_t id = lo; id <= hi; ++id) {
        char p[AC2_PATH];
        snprintf(p, sizeof p, "%s/%s/%05u.bin", dir, group_of(id), (unsigned)id);
        FILE *f = fopen(p, "rb");
        if (!f) { snprintf(p, sizeof p, "%s/%05u.bin", dir, (unsigned)id); f = fopen(p, "rb"); }
        long n = -1;
        if (!f) {   /* [Gen2] a compressed copy: its size is its first 4 bytes */
            snprintf(p, sizeof p, "%s/%s/%05u.z", dir, group_of(id), (unsigned)id);
            f = fopen(p, "rb");
            uint8_t h[4];
            if (f && fread(h, 1, 4, f) == 4) n = (long)le32(h);
        } else {
            n = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
        }
        if (!f) continue;
        fclose(f);
        if (n <= 0) continue;
        memcpy(s->path[s->nfiles], p, sizeof p);
        s->start[s->nfiles++] = s->total;
        s->total += (uint64_t)n;
    }
    return s->nfiles > 0;
}

static int aa_read(aa_stream *s, uint64_t off, uint8_t *out, size_t n) {
    if (off + n > s->total) return 0;
    while (n) {
        size_t got;
        if (s->disc) {
            const uint32_t sec = (uint32_t)(off / 2048), in = (uint32_t)(off % 2048);
            if (s->cached != sec + 1) {
                int form2 = 0;
                if (!acr_disc_read_user(s->disc, s->lba + s->lo + sec, s->sec, &form2)) return 0;
                s->cached = sec + 1;
            }
            got = 2048 - in < n ? 2048 - in : n;
            memcpy(out, s->sec + in, got);
        } else {
            int k = s->fp_at >= 0 && off >= s->start[s->fp_at] ? s->fp_at : 0;
            while (k + 1 < s->nfiles && s->start[k + 1] <= off) ++k;
            const size_t pl = strlen(s->path[k]);
            if (pl > 2 && !strcmp(s->path[k] + pl - 2, ".z")) {   /* [Gen2] compressed copy */
                const uint64_t end = k + 1 < s->nfiles ? s->start[k + 1] : s->total;
                if (s->mem_at != k) {
                    free(s->mem);
                    s->mem = NULL;
                    s->mem_at = -1;
                    size_t zn = 0;
                    uint8_t *z = load_path(s->path[k], &zn);
                    const size_t len = (size_t)(end - s->start[k]);
                    s->mem = z && zn > 4 ? malloc(len ? len : 1) : NULL;
                    if (s->mem && acr_inflate_zlib(z + 4, zn - 4, s->mem, len) != (long)len) { free(s->mem); s->mem = NULL; }
                    free(z);
                    if (!s->mem) return 0;
                    s->mem_at = k;
                }
                got = end - off < n ? (size_t)(end - off) : n;
                memcpy(out, s->mem + (off - s->start[k]), got);
                off += got; out += got; n -= got;
                continue;
            }
            if (k != s->fp_at) {
                if (s->fp) fclose(s->fp);
                s->fp = fopen(s->path[k], "rb");
                s->fp_at = s->fp ? k : -1;
                if (!s->fp) return 0;
            }
            const uint64_t end = k + 1 < s->nfiles ? s->start[k + 1] : s->total;
            got = end - off < n ? (size_t)(end - off) : n;
            if (fseek(s->fp, (long)(off - s->start[k]), SEEK_SET) != 0 || fread(out, 1, got, s->fp) != got) return 0;
        }
        off += got; out += got; n -= got;
    }
    return 1;
}

static uint8_t *aa_read_alloc(aa_stream *s, uint64_t off, size_t n) {
    uint8_t *d = malloc(n ? n : 1);
    if (d && !aa_read(s, off, d, n)) { free(d); d = NULL; }
    return d;
}

/* A model's signature: meshes, drawn triangles and where they are (sums,
 * rounded): the same part in AC2 and Another Age has the same one. */
typedef struct aa_sig { int meshes; uint32_t tris; long sx, sy, sz; uint64_t tex0[4]; int ntex; } aa_sig;
static int aa_sig_of(const uint8_t *d, size_t n, acr_ac2_tri *tri, aa_sig *g) {
    memset(g, 0, sizeof *g);
    const uint32_t m = acr_ac2_model_tris(d, n, NULL, tri, AC2_MAX_TRIS, NULL, 0, &g->meshes);
    double s[3] = { 0, 0, 0 };
    for (uint32_t t = 0; t < m && t < AC2_MAX_TRIS; ++t) {
        if (tri[t].tex0) {
            int seen = 0;
            for (int k = 0; k < g->ntex; ++k) seen |= g->tex0[k] == tri[t].tex0;
            if (!seen && g->ntex < 4) g->tex0[g->ntex++] = tri[t].tex0;
        }
        if (tri[t].marker) continue;
        ++g->tris;
        for (int c = 0; c < 3; ++c) for (int k = 0; k < 3; ++k) s[k] += tri[t].p[c][k];
    }
    if (!isfinite(s[0]) || !isfinite(s[1]) || !isfinite(s[2])) return 0;
    g->sx = lround(s[0]); g->sy = lround(s[1]); g->sz = lround(s[2]);
    return g->tris > 0;
}
static int aa_sig_eq(const aa_sig *a, const aa_sig *b) {
    return a->meshes == b->meshes && a->tris == b->tris && a->sx == b->sx && a->sy == b->sy && a->sz == b->sz;
}

/* The shop category (shop.toml's name) of a part, by its name and type. */
static const char *aa_cat_of(const char *name, const char *type) {
    if (!strcmp(type, "HEAD UNIT")) return "head";
    if (!strcmp(type, "CORE UNIT")) return "core";
    if (!strcmp(type, "ARM UNIT") || !strcmp(type, "WEAPON ARMS")) return "arms";
    if (strstr(type, "LEGS") || !strcmp(type, "CATERPILLAR")) return "legs";
    if (!strcmp(type, "BOOST UNIT")) return "booster";
    if (!strcmp(type, "FCS")) return "fcs";
    if (strstr(type, "GENERATOR")) return "generator";
    if (!strcmp(type, "RADIATOR")) return "radiator";
    if (!strcmp(type, "LASER BLADE") || !strcmp(type, "SHIELD")) return "arm_l";
    if (!strncmp(name, "INW-", 4)) return "inside";
    if (!strncmp(name, "BEX-", 4) || !strncmp(name, "EEX-", 4) || !strncmp(name, "ZEX-", 4)) return "extension";
    if (!strncmp(name, "SP-", 3)) return "option";
    if (!strncmp(name, "KARASAWA", 8) || ((name[0] == 'E' || name[0] == 'Z') && name[1] == 'W' && (name[2] == 'G' || name[2] == 'F')))
        return "arm_r";
    if ((name[0] == 'E' || name[0] == 'Z') && name[1] == 'W' && strchr("MRCX", name[2])) return "back";
    if (strstr(type, "RADAR") || strstr(type, "MAGAZINE") || strstr(type, "STEALTH")) return "back";
    static const char *const k_back[] = { "EM-", "EXM-", "ERM-", "ZRL-", "ZRS-", "BRLT-", "BRS-", "ZXR-" };
    for (size_t i = 0; i < sizeof k_back / sizeof k_back[0]; ++i) if (!strncmp(name, k_back[i], strlen(k_back[i]))) return "back";
    return NULL;
}

/* The legs group of the motion sets (motion_set) by AC2's own rule as its 31
 * legs show it: humanoids by speed class (w13 under 200, 350, more: groups
 * 0, 1, 2), reverse joints (heavy 3 under 270, light 4), four legs 5,
 * caterpillars 6, hover 7. Another Age puts each new humanoid at the end of
 * its class in the shop, which agrees. */
static int aa_legs_group(const uint16_t *w) {
    const unsigned type = w[11] & 0xFF, speed = w[13];
    switch (type) {
    case 0: return speed < 200 ? 0 : speed < 350 ? 1 : 2;
    case 1: return speed < 270 ? 3 : 4;
    case 2: return 5;
    case 3: return 6;
    case 4: return 7;
    default: return -1;
    }
}

typedef struct aa_pkg {
    uint64_t off;
    uint32_t bytes;
    char name[20], type[20], cat[12];
    uint32_t idx;
    uint16_t ac2_f;      /* the same part in AC2's shop, 0 = Another Age's own */
    int set2;            /* the second back-unit set (left-side packages) */
    int model;           /* its model in the B stream (aa_mdl), -1 none */
    uint64_t tex[8];     /* its texture slots (TEX0s), sorted */
    int ntex;
} aa_pkg;
typedef struct aa_mdl { uint64_t off; uint32_t bytes; aa_sig sig; int anchor; } aa_mdl;

typedef struct aa_ac2_shop { int n; struct { uint16_t f; char name[20], cat[12]; } p[AA_AC2_SHOP_MAX]; } aa_ac2_shop;


/* A package's texture slots, sorted. */
static void aa_pkg_tex(aa_pkg *p, const uint8_t *d, size_t n) {
    acr_ac2_tex t[AC2_MAX_TEX];
    const int k = acr_ac2_package_textures(d, n, t, AC2_MAX_TEX);
    p->ntex = 0;
    for (int i = 0; i < k; ++i) {
        int seen = 0;
        for (int j = 0; j < p->ntex; ++j) seen |= p->tex[j] == t[i].tex0;
        if (!seen && p->ntex < 8) p->tex[p->ntex++] = t[i].tex0;
        acr_ac2_tex_free(&t[i]);
    }
    for (int i = 1; i < p->ntex; ++i)
        for (int j = i; j > 0 && p->tex[j] < p->tex[j - 1]; --j) { const uint64_t x = p->tex[j]; p->tex[j] = p->tex[j - 1]; p->tex[j - 1] = x; }
}
static int aa_same_tex(const aa_pkg *a, const aa_pkg *b) {
    if (a->ntex != b->ntex || !a->ntex) return 0;
    for (int i = 0; i < a->ntex; ++i) if (a->tex[i] != b->tex[i]) return 0;
    return 1;
}
static int aa_mdl_in(const aa_mdl *m, const aa_pkg *p) {   /* draws with one of the group's slots */
    for (int i = 0; i < m->sig.ntex; ++i) for (int j = 0; j < p->ntex; ++j) if (m->sig.tex0[i] == p->tex[j]) return 1;
    return 0;
}

/* Every JOIN package in the stream with a name and a category, in order (a
 * split folder's back-to-back doubles once). */
static int aa_scan_packages(aa_stream *fs, aa_pkg *pk, int max) {
    int np = 0;
    uint8_t head[4];
    uint64_t *at = malloc(sizeof *at * (size_t)max * 2);
    if (!at) return 0;
    int na = 0;
    for (uint64_t o = 0; o + 4 <= fs->total && na < max * 2; o += 2048)
        if (aa_read(fs, o, head, 4) && !memcmp(head, "JOIN", 4)) at[na++] = o;
    for (int i = 0; i < na && np < max; ++i) {
        uint64_t end = i + 1 < na ? at[i + 1] : fs->total;
        if (end - at[i] > (1u << 20)) end = at[i] + (1u << 20);
        aa_pkg p;
        memset(&p, 0, sizeof p);
        p.off = at[i];
        p.bytes = (uint32_t)(end - at[i]);
        p.model = -1;
        uint8_t *d = aa_read_alloc(fs, p.off, p.bytes);
        const uint8_t *r = d ? join_record(d, p.bytes) : NULL;
        if (r && (size_t)(r - d) + 114 + 2 * AC2_REC_WORDS <= p.bytes) {
            rec_text(r, 18, p.name);
            rec_text(r + 18, 18, p.type);
            p.idx = le32(d + 0x10);
            const char *cat = aa_cat_of(p.name, p.type);
            const int dup = np && !strcmp(pk[np - 1].name, p.name) && pk[np - 1].idx == p.idx;
            if (cat && p.name[0] && !dup) {
                snprintf(p.cat, sizeof p.cat, "%s", cat);
                aa_pkg_tex(&p, d, p.bytes);
                pk[np++] = p;
            }
        }
        free(d);
    }
    free(at);
    return np;
}

/* Every part model in the stream, in order (a split folder's doubles once). */
static int aa_scan_models(aa_stream *bs, aa_mdl *md, int max, acr_ac2_tri *tri) {
    int nm = 0;
    uint64_t prev_end = 0;
    uint8_t h16[16];
    for (uint64_t o = 0; o + 16 <= bs->total && nm < max; o += 2048) {
        if (o < prev_end || !aa_read(bs, o, h16, 16) || !is_header(h16, 16)) continue;
        const uint32_t sz = le32(h16 + 4);
        if (sz < 64 || sz > (4u << 20) || o + sz > bs->total) continue;
        uint8_t *d = aa_read_alloc(bs, o, sz);
        if (!d) continue;
        aa_mdl m;
        memset(&m, 0, sizeof m);
        m.off = o; m.bytes = sz;
        const int good = aa_sig_of(d, sz, tri, &m.sig);
        free(d);
        prev_end = o + sz;
        if (!good) continue;
        if (nm && aa_sig_eq(&md[nm - 1].sig, &m.sig) && md[nm - 1].bytes == m.bytes) continue;
        md[nm++] = m;
    }
    return nm;
}

/* AC2's shop.toml: f, cat and name of each part. */
static int aa_read_ac2_shop(const char *path, aa_ac2_shop *out) {
    out->n = 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        unsigned v;
        char q[64];
        if (!strncmp(line, "[[part]]", 8)) { if (out->n < AA_AC2_SHOP_MAX) { memset(&out->p[out->n], 0, sizeof out->p[0]); ++out->n; } }
        else if (out->n && sscanf(line, "f = %u", &v) == 1) out->p[out->n - 1].f = (uint16_t)v;
        else if (out->n && sscanf(line, "cat = \"%11[^\"]\"", q) == 1) snprintf(out->p[out->n - 1].cat, 12, "%.11s", q);
        else if (out->n && sscanf(line, "name = \"%19[^\"]\"", q) == 1) snprintf(out->p[out->n - 1].name, 20, "%.19s", q);
    }
    fclose(f);
    return out->n;
}

static int aa_write_file(const char *src, uint32_t id, const uint8_t *d, size_t n) {
    char path[AC2_PATH];
    snprintf(path, sizeof path, "%s/%s", src, group_of(id));
    if (!make_dirs(path)) return 0;
    snprintf(path, sizeof path, "%s/%s/%05u.bin", src, group_of(id), (unsigned)id);
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(d, 1, n, f) == n;
    if (f && fclose(f) != 0) ok = 0;
    return ok;
}

/* Another Age's file 10 has AC2's weapon rows and shell table at other
 * offsets: both are found by AC2's own first entries (rows and shells AA
 * didn't change) and copied to where AC2 keeps them. */
static uint8_t *aa_f10_convert(const uint8_t *aa, size_t aa_n, const uint8_t *ac2, size_t ac2_n, size_t *out_n) {
    if (ac2_n < AC2_WEAPON_ROWS + 0x80u * 2 || aa_n < 0x1000) return NULL;
    long rows = -1, shells = -1;
    for (size_t o = 0; o + 48 <= aa_n && (rows < 0 || shells < 0); o += 16) {
        if (rows < 0 && o >= 16 && !memcmp(aa + o, ac2 + AC2_WEAPON_ROWS + 16, 32)) rows = (long)o - 16;
        if (shells < 0 && !memcmp(aa + o, ac2 + AC2_BALLISTICS, 48)) shells = (long)o;
    }
    if (rows < 0 || shells < 0 || shells >= rows) return NULL;
    const size_t rows_n = aa_n - (size_t)rows, shells_n = (size_t)(rows - shells) < AC2_WEAPON_ROWS - AC2_BALLISTICS
                                                                ? (size_t)(rows - shells) : AC2_WEAPON_ROWS - AC2_BALLISTICS;
    *out_n = AC2_WEAPON_ROWS + rows_n;
    uint8_t *d = calloc(1, *out_n);
    if (!d) return NULL;
    memcpy(d + AC2_BALLISTICS, aa + shells, shells_n);
    memcpy(d + AC2_WEAPON_ROWS, aa + rows, rows_n);
    return d;
}

/* The work, once the two streams and file 10 are open. */
static int aa_import(aa_stream *fs, aa_stream *bs, const uint8_t *f10_raw, size_t f10_raw_n, const char *out_dir,
                     uint32_t *count, char *err, size_t err_size) {
    if (count) *count = 0;
    g_naa = 0;
    char src[AC2_PATH], path[AC2_PATH];
    snprintf(src, sizeof src, "%s/gen2/ac2/src", out_dir);
    snprintf(path, sizeof path, "%s/gen2/ac2/shop.toml", out_dir);
    static aa_ac2_shop shop;
    if (!aa_read_ac2_shop(path, &shop)) {
        set_err(err, err_size, "Another Age adds to the Armored Core 2 import: import the Armored Core 2 disc first", NULL);
        return 0;
    }
    ac2_src *ac2 = calloc(1, sizeof *ac2);
    acr_ac2_tri *tri = malloc(sizeof *tri * AC2_MAX_TRIS);
    aa_pkg *pk = calloc(AA_MAX_PKG, sizeof *pk);
    aa_mdl *md = calloc(AA_MAX_MODELS, sizeof *md);
    int ok = ac2 && tri && pk && md;
    if (!ok) set_err(err, err_size, "out of memory", NULL);
    if (ok) ac2->dir = src;
    size_t n10 = 0, f10ac2_n = 0;
    uint8_t *f10ac2 = ok ? src_read(ac2, 10, &f10ac2_n) : NULL;
    uint8_t *f10 = f10ac2 && f10_raw ? aa_f10_convert(f10_raw, f10_raw_n, f10ac2, f10ac2_n, &n10) : NULL;
    if (ok && !f10) { set_err(err, err_size, "Another Age's weapon table (file 10) was not found", NULL); ok = 0; }

    /* 1. Another Age's shop packages and models, in order; AC2's the same way
     * from the AC2 import's copy (src/), for the anchors below. */
    int np = 0, nm = 0, np2 = 0, nm2 = 0;
    aa_pkg *pk2 = ok ? calloc(AA_MAX_PKG, sizeof *pk2) : NULL;
    aa_mdl *md2 = ok ? calloc(AA_MAX_MODELS, sizeof *md2) : NULL;
    aa_stream f2s, b2s;
    memset(&f2s, 0, sizeof f2s);
    memset(&b2s, 0, sizeof b2s);
    if (ok && (!pk2 || !md2)) { set_err(err, err_size, "out of memory", NULL); ok = 0; }
    if (ok) {
        np = aa_scan_packages(fs, pk, AA_MAX_PKG);
        nm = aa_scan_models(bs, md, AA_MAX_MODELS, tri);
        if (aa_stream_split(&f2s, src, AA_F_LO, AA_F_HI) && aa_stream_split(&b2s, src, AA_B_LO, AA_B_HI)) {
            np2 = aa_scan_packages(&f2s, pk2, AA_MAX_PKG);
            nm2 = aa_scan_models(&b2s, md2, AA_MAX_MODELS, tri);
        }
        aa_stream_close(&f2s);
        aa_stream_close(&b2s);
    }
    for (int i = 0; i < np; ++i) {
        for (int k = 0; k < shop.n; ++k) if (!strcmp(shop.p[k].name, pk[i].name)) pk[i].ac2_f = shop.p[k].f;
        if (!strcmp(pk[i].cat, "back"))   /* the second time a unit's name comes: its left-side set */
            for (int k = 0; k < i; ++k) if (!strcmp(pk[k].name, pk[i].name) && !pk[k].set2) pk[i].set2 = 1;
    }

    /* 2. Packages that share one set of texture slots (TEX0s) are a group:
     * the shop's heads, legs, right-arm weapons, left-arm parts, back units
     * (left and right sets apart). A group's models are the ones that draw
     * with those slots, in the same order as its packages: k-th to k-th, as
     * AC2's k_ranges, when the counts agree (they do for every AC2 group).
     * Another Age's back units and left-arm parts have one model more than
     * packages: there each AC2 part's own model (its signature) anchors its
     * package, and the parts between two anchors get the models between them
     * when the counts agree; any other new part is left out (logged). */
    for (int i = 0; ok && i < np; ++i) {
        aa_pkg *p = &pk[i];
        if (p->ac2_f || p->set2 || p->model >= 0 || p->ntex == 0) continue;   /* only groups with a new part */
        if (!strcmp(p->cat, "inside") || !strcmp(p->cat, "extension")) continue;   /* no models / not taken */
        int gi[AA_MAX_PKG], gm[AA_MAX_MODELS], n = 0, m = 0;
        for (int k = 0; k < np; ++k) if (aa_same_tex(&pk[k], p)) gi[n++] = k;
        for (int k = 0; k < nm; ++k) if (aa_mdl_in(&md[k], p)) gm[m++] = k;
        if (n == m) { for (int k = 0; k < n; ++k) pk[gi[k]].model = gm[k]; continue; }
        /* AC2's same group: its parts' models by signature */
        int hi2[AA_MAX_PKG], hm2[AA_MAX_MODELS], n2 = 0, m2 = 0;
        for (int k = 0; k < np2; ++k) if (aa_same_tex(&pk2[k], p)) hi2[n2++] = k;
        for (int k = 0; k < nm2; ++k) if (aa_mdl_in(&md2[k], p)) hm2[m2++] = k;
        int anchor[AA_MAX_PKG];
        for (int k = 0; k < n; ++k) anchor[k] = -1;
        if (n2 == m2) {
            int last = -1;
            for (int k = 0; k < n; ++k) {
                const aa_pkg *q = &pk[gi[k]];
                int j2 = -1;
                for (int j = 0; j < n2 && j2 < 0; ++j) if (!strcmp(pk2[hi2[j]].name, q->name)) j2 = j;
                if (j2 < 0) continue;
                for (int j = last + 1; j < m; ++j)
                    if (aa_sig_eq(&md[gm[j]].sig, &md2[hm2[j2]].sig)) { anchor[k] = j; last = j; break; }
            }
        }
        for (int s0 = 0; s0 < n; ) {
            if (anchor[s0] >= 0) { pk[gi[s0]].model = gm[anchor[s0]]; ++s0; continue; }
            int e = s0;
            while (e < n && anchor[e] < 0) ++e;
            const int lo = s0 > 0 ? anchor[s0 - 1] + 1 : 0, hi = e < n ? anchor[e] - 1 : m - 1;
            if (hi - lo + 1 == e - s0) {
                for (int k = s0; k < e; ++k) pk[gi[k]].model = gm[lo + (k - s0)];
            } else {
                for (int k = s0; k < e; ++k)
                    if (!pk[gi[k]].ac2_f && !pk[gi[k]].set2)
                        fprintf(stderr, "Another Age: %s: %d models for %d parts between its neighbours, left out\n",
                                pk[gi[k]].name, hi - lo + 1, e - s0);
            }
            s0 = e;
        }
        if (getenv("ACR_AA_DEBUG")) {   /* how each group was matched */
            fprintf(stderr, "group of %s: %d parts, %d models (AC2 %d, %d)\n  AA:", p->name, n, m, n2, m2);
            for (int k = 0; k < n; ++k) fprintf(stderr, " %s%s", pk[gi[k]].name, anchor[k] >= 0 ? "*" : "");
            fprintf(stderr, "\n  AC2:");
            for (int k = 0; k < n2; ++k) fprintf(stderr, " %s", pk2[hi2[k]].name);
            fprintf(stderr, "\n");
        }
    }
    /* a left-side package's group (it has its own slots) */
    for (int i = 0; ok && i < np; ++i) {
        aa_pkg *p = &pk[i];
        if (!p->set2 || p->ac2_f || p->model >= 0) continue;
        int gi[AA_MAX_PKG], gm[AA_MAX_MODELS], n = 0, m = 0;
        for (int k = 0; k < np; ++k) if (aa_same_tex(&pk[k], p)) gi[n++] = k;
        for (int k = 0; k < nm; ++k) if (aa_mdl_in(&md[k], p)) gm[m++] = k;
        int hi2[AA_MAX_PKG], hm2[AA_MAX_MODELS], n2 = 0, m2 = 0;
        for (int k = 0; k < np2; ++k) if (aa_same_tex(&pk2[k], p)) hi2[n2++] = k;
        for (int k = 0; k < nm2; ++k) if (aa_mdl_in(&md2[k], p)) hm2[m2++] = k;
        if (n == m) { for (int k = 0; k < n; ++k) if (pk[gi[k]].model < 0) pk[gi[k]].model = gm[k]; continue; }
        int anchor[AA_MAX_PKG], last = -1;
        for (int k = 0; k < n; ++k) {
            anchor[k] = -1;
            int j2 = -1;
            /* the AC2 package of the same name and set (its n-th with that name) */
            int seen = 0, want = 0;
            for (int j = 0; j < k; ++j) want += !strcmp(pk[gi[j]].name, pk[gi[k]].name);
            for (int j = 0; j < n2 && j2 < 0; ++j) if (!strcmp(pk2[hi2[j]].name, pk[gi[k]].name) && seen++ == want) j2 = j;
            if (j2 < 0 || n2 != m2) continue;
            for (int j = last + 1; j < m; ++j)
                if (aa_sig_eq(&md[gm[j]].sig, &md2[hm2[j2]].sig)) { anchor[k] = j; last = j; break; }
        }
        for (int s0 = 0; s0 < n; ) {
            if (anchor[s0] >= 0) { if (pk[gi[s0]].model < 0) pk[gi[s0]].model = gm[anchor[s0]]; ++s0; continue; }
            int e = s0;
            while (e < n && anchor[e] < 0) ++e;
            const int lo = s0 > 0 ? anchor[s0 - 1] + 1 : 0, hi = e < n ? anchor[e] - 1 : m - 1;
            if (hi - lo + 1 == e - s0)
                for (int k = s0; k < e; ++k) if (pk[gi[k]].model < 0) pk[gi[k]].model = gm[lo + (k - s0)];
            s0 = e;
        }
    }
    free(pk2);
    free(md2);

    /* 5. The new parts: files, the map, the shop list. */
    FILE *map = NULL, *shop_f = NULL;
    if (ok) {
        ok = make_dirs(src);
        snprintf(path, sizeof path, "%s/aa-parts.txt", src);
        map = ok ? fopen(path, "w") : NULL;
        snprintf(path, sizeof path, "%s/gen2/ac2/shop-aa.toml", out_dir);
        shop_f = map ? fopen(path, "w") : NULL;
        ok = map && shop_f && aa_write_file(src, AA_F10, f10, n10);
        if (!ok) set_err(err, err_size, "cannot write", path);
    }
    if (ok) {
        fprintf(map, "# [Gen2] Another Age's new parts in this folder (acr-import, Gen 2 project):\n"
                     "# package, left-side package, model, left-side model, Gen 1 part, legs group, blade\n");
        fprintf(shop_f, "# Armored Core 2: Another Age's new parts, read from your disc by acr-import (Gen 2 project).\n"
                        "# Their own records and weapon rows; packages under gen2/ac2/src/G (aa-parts.txt).\n"
                        "# The Gen 2 garage lists them after AC2's own (src/gen2/acr_gen2_garage.c).\n");
    }
    int nf = 0, nb = 0, nhand = 0, nback = 0, nblade = 0, made = 0;
    for (int i = 0; ok && i < np; ++i) {
        aa_pkg *p = &pk[i];
        if (p->ac2_f || p->set2 || !strcmp(p->cat, "extension")) continue;   /* extensions: their kinds are new, not yet */
        const int needs_model = strcmp(p->cat, "inside") != 0;
        const int blade = !strcmp(p->type, "LASER BLADE");
        if (!strcmp(p->cat, "arm_l") && !blade) continue;
        if (needs_model && p->model < 0) { fprintf(stderr, "Another Age: no model found for %s, left out\n", p->name); continue; }
        aa_pkg *right = NULL;
        for (int k = i + 1; k < np; ++k) if (pk[k].set2 && !strcmp(pk[k].name, p->name)) right = &pk[k];
        if (right && right->model >= 0) {   /* a unit's right model is its left one mirrored: else a wrong pick */
            const aa_sig *L = &md[p->model].sig, *R = &md[right->model].sig;
            if (L->meshes != R->meshes || L->tris != R->tris || labs(L->sx + R->sx) > 2 || labs(L->sy - R->sy) > 64 ||
                labs(L->sz - R->sz) > 64) {
                fprintf(stderr, "Another Age: %s's left and right models don't agree, left out\n", p->name);
                continue;
            }
        }
        if (g_naa >= AA_MAX || nf + 2 > AA_B0 - AA_F0 || nb + 2 > AA_F10 - AA_B0) break;
        aa_part a = { 0 };
        a.f = (uint16_t)(AA_F0 + nf++);
        a.gen1 = -1; a.legs = -1; a.blade = (uint8_t)blade;
        uint8_t *d = aa_read_alloc(fs, p->off, p->bytes);
        ok = d && aa_write_file(src, a.f, d, p->bytes);
        const uint8_t *r = d ? join_record(d, p->bytes) : NULL;
        uint16_t w[AC2_REC_WORDS];
        for (int k = 0; k < AC2_REC_WORDS; ++k) w[k] = r ? le16(r + 114 + 2 * k) : 0;
        if (ok && r) {
            for (char *q = p->name; *q; ++q) if (*q == '"' || *q == '\\') *q = ' ';
            for (char *q = p->type; *q; ++q) if (*q == '"' || *q == '\\') *q = ' ';
            fprintf(shop_f, "\n[[part]]\nf = %u\ncat = \"%s\"\nname = \"%s\"\ntype = \"%s\"\nprice = %lu\nmaker = %u\naa = 1\nw = [",
                    (unsigned)a.f, p->cat, p->name, p->type, (unsigned long)le32(r + 36), (unsigned)r[40]);
            for (int k = 0; k < AC2_REC_WORDS; ++k) fprintf(shop_f, "%s%u", k ? ", " : "", (unsigned)w[k]);
            fprintf(shop_f, "]\n");
            const unsigned row = !strcmp(p->cat, "arm_r") || !strcmp(p->cat, "inside") || (!strcmp(p->cat, "back") && w[9]) ? w[9] : 0;
            const size_t wo = AC2_WEAPON_ROWS + 0x80u * row;
            if (row && wo + 0x80 <= n10)
                fprintf(shop_f, "weapon = [%u, %u, %u, %u]\n", (unsigned)le16(f10 + wo + 26), (unsigned)le16(f10 + wo + 4),
                        (unsigned)le16(f10 + wo + 6), (unsigned)le16(f10 + wo + 16));
        }
        free(d);
        if (ok && right) {   /* the left-side package (its textures for the left model) */
            a.f2 = (uint16_t)(AA_F0 + nf++);
            d = aa_read_alloc(fs, right->off, right->bytes);
            ok = d && aa_write_file(src, a.f2, d, right->bytes);
            free(d);
        }
        for (int side = 0; ok && side < 2 && needs_model; ++side) {
            const aa_pkg *q = side ? right : p;
            if (!q || q->model < 0) continue;
            const uint16_t id = (uint16_t)(AA_B0 + nb++);
            d = aa_read_alloc(bs, md[q->model].off, md[q->model].bytes);
            ok = d && aa_write_file(src, id, d, md[q->model].bytes);
            free(d);
            if (side) a.b2 = id; else a.b = id;
        }
        if (!strcmp(p->cat, "legs")) a.legs = (int8_t)aa_legs_group(w);
        if (!strcmp(p->cat, "arm_r")) a.gen1 = (int16_t)(AA_HAND_INDEX0 + nhand++);
        if (!strcmp(p->cat, "back")) a.gen1 = (int16_t)(AA_BACK_INDEX0 + nback++);
        if (blade) a.gen1 = (int16_t)(AA_BLADE_INDEX0 + nblade++);
        if (!ok) { set_err(err, err_size, "cannot write Another Age's parts in", src); break; }
        fprintf(map, "%u %u %u %u %d %d %u   # %s, %s\n", (unsigned)a.f, (unsigned)a.f2, (unsigned)a.b, (unsigned)a.b2,
                (int)a.gen1, (int)a.legs, (unsigned)a.blade, p->name, p->cat);
        g_aa[g_naa++] = a;
        ++made;
    }
    if (map && fclose(map) != 0) ok = 0;
    if (shop_f && fclose(shop_f) != 0) ok = 0;

    /* 6. Their Gen 1 weapon parts (the fights fire them as AC2's are). */
    for (int i = 0; ok && i < g_naa; ++i) {
        const aa_part *a = &g_aa[i];
        if (a->gen1 < 0) continue;
        if (a->gen1 >= AA_HAND_INDEX0 && a->gen1 < AA_BACK_INDEX0) {
            const gen2_hand h = { a->b, a->f, (uint8_t)a->gen1 };
            ok = export_hand_weapon(ac2, &h, f10, n10, out_dir, "gen2-ai", tri);
        } else if (a->gen1 >= AA_BACK_INDEX0) ok = export_back_weapon(ac2, a->f, f10, n10, out_dir, 0);
        else ok = export_blade(ac2, a->f, out_dir);
        if (!ok) set_err(err, err_size, "cannot write Another Age's weapon parts in", out_dir);
    }
    if (ok && !made) { set_err(err, err_size, "no Another Age parts were found on the disc", NULL); ok = 0; }
    if (count) *count = (uint32_t)made;
    free(f10);
    free(f10ac2);
    free(md);
    free(pk);
    free(tri);
    free(ac2);
    g_naa = 0;
    return ok;
}


int acr_export_aa_parts(acr_disc *disc, const char *out_dir, uint32_t *parts, char *err, size_t err_size) {
    find_ctx f = { "AC25DATA.BIN", 0, 0, 0 };
    acr_iso_walk(disc, find_visit, &f);
    if (!f.found) { set_err(err, err_size, "no AC25DATA.BIN on the Another Age disc", NULL); return 0; }
    const uint32_t sectors = (uint32_t)(((uint64_t)f.bytes + 2047) / 2048);
    static uint32_t table[AC2_TABLE_BYTES / 4];
    uint8_t sec[2048];
    for (uint32_t s = 0; s < AC2_TABLE_BYTES / 2048; ++s) {
        int form2 = 0;
        if (!acr_disc_read_user(disc, f.lba + s, sec, &form2)) { set_err(err, err_size, "cannot read", "AC25DATA.BIN"); return 0; }
        for (int i = 0; i < 512; ++i) table[s * 512 + i] = le32(sec + 4 * i);
    }
    aa_stream fs, bs;
    memset(&fs, 0, sizeof fs);
    memset(&bs, 0, sizeof bs);
    const uint32_t ranges[3][2] = { { AA_F_LO, AA_F_HI }, { AA_B_LO, AA_B_HI }, { 10, 10 } };
    uint32_t lo[3], hi[3];
    for (int r = 0; r < 3; ++r) {
        lo[r] = 0xFFFFFFFFu; hi[r] = 0;
        for (uint32_t id = ranges[r][0]; id <= ranges[r][1]; ++id) {
            const uint32_t off = table[2 * id], size = table[2 * id + 1];
            if (!size || off >= sectors) continue;
            if (off < lo[r]) lo[r] = off;
            if (off + size > hi[r]) hi[r] = off + size;
        }
        if (lo[r] == 0xFFFFFFFFu) { set_err(err, err_size, "AC25DATA.BIN's table is not as expected", NULL); return 0; }
        lo[r] = lo[r] > 64 ? lo[r] - 64 : 0;   /* the files start up to 32 sectors from where the table says */
        hi[r] = hi[r] + 64 < sectors ? hi[r] + 64 : sectors;
    }
    fs.disc = bs.disc = disc;
    fs.lba = bs.lba = f.lba;
    fs.lo = lo[0]; fs.hi = hi[0]; fs.total = (uint64_t)(hi[0] - lo[0]) * 2048u;
    bs.lo = lo[1]; bs.hi = hi[1]; bs.total = (uint64_t)(hi[1] - lo[1]) * 2048u;
    aa_stream ts;
    memset(&ts, 0, sizeof ts);
    ts.disc = disc; ts.lba = f.lba; ts.lo = lo[2]; ts.hi = hi[2]; ts.total = (uint64_t)(hi[2] - lo[2]) * 2048u;
    uint8_t *f10 = ts.total < (64u << 20) ? aa_read_alloc(&ts, 0, (size_t)ts.total) : NULL;
    const int ok = aa_import(&fs, &bs, f10, f10 ? (size_t)ts.total : 0, out_dir, parts, err, err_size);
    free(f10);
    return ok;
}

int acr_export_aa_parts_split(const char *split_dir, const char *out_dir, uint32_t *parts, char *err, size_t err_size) {
    aa_stream fs, bs;
    if (!aa_stream_split(&fs, split_dir, AA_F_LO, AA_F_HI) || !aa_stream_split(&bs, split_dir, AA_B_LO, AA_B_HI)) {
        aa_stream_close(&fs);
        aa_stream_close(&bs);
        set_err(err, err_size, "no B and F block files in", split_dir);
        return 0;
    }
    char p[AC2_PATH];
    snprintf(p, sizeof p, "%s/A/00010.bin", split_dir);
    size_t n10 = 0;
    uint8_t *f10 = load_path(p, &n10);
    if (!f10) { snprintf(p, sizeof p, "%s/00010.bin", split_dir); f10 = load_path(p, &n10); }
    const int ok = aa_import(&fs, &bs, f10, n10, out_dir, parts, err, err_size);
    free(f10);
    aa_stream_close(&fs);
    aa_stream_close(&bs);
    return ok;
}

int acr_export_ac2_models(acr_disc *disc, const char *out_dir, uint32_t *parts, char *err, size_t err_size) {
    ac2_src *a = calloc(1, sizeof *a);
    if (!a) { set_err(err, err_size, "out of memory", NULL); return 0; }
    int ok = src_open_disc(a, disc, err, err_size) && export_all(a, out_dir, parts, err, err_size);
    src_close(a);
    return ok;
}

int acr_export_ac2_models_split(const char *split_dir, const char *out_dir, uint32_t *parts, char *err,
                                size_t err_size) {
    ac2_src *a = calloc(1, sizeof *a);
    if (!a) { set_err(err, err_size, "out of memory", NULL); return 0; }
    a->dir = split_dir;
    const int ok = export_all(a, out_dir, parts, err, err_size);
    src_close(a);
    return ok;
}
