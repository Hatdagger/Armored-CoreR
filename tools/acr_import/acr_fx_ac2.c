/* [Gen2] Armored Core 2's effects: pictures, models, effect records
 * (acr_fx_ac2.h; formats in docs/research/gen2-effects.md). */
#include "acr_fx_ac2.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_models_moa.h"   /* acr_write_png8 */

#ifdef _WIN32
#include <direct.h>
#define fx_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define fx_mkdir(p) mkdir(p, 0755)
#endif

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint64_t le64(const uint8_t *p) { return (uint64_t)le32(p) | (uint64_t)le32(p + 4) << 32; }
static float lef(const uint8_t *p) { uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return isfinite(f) ? f : 0.0f; }

static void set_err(char *err, size_t n, const char *msg, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

static int make_dirs(const char *path) {
    char buf[1024];
    const size_t n = strlen(path);
    if (n >= sizeof buf) return 0;
    memcpy(buf, path, n + 1);
    for (size_t i = 1; i <= n; ++i)
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == 0) {
            const char c = buf[i];
            buf[i] = 0;
            fx_mkdir(buf);
            buf[i] = c;
        }
    return 1;
}

/* ---- pictures ---- */

#define FX_MAX_TEX 256
typedef struct fx_tex { uint64_t tex0; int index; } fx_tex;

/* One texture record (u32 total, u32 pixel bytes, u32 1, 0, TEX0, pixels,
 * palette) at s + o, written as tex-NNN.png. 1 if it was one. */
static int write_texture(const uint8_t *s, size_t n, size_t o, const char *dir, int index, uint64_t *tex0_out) {
    if (o + 0x20 > n) return 0;
    const uint8_t *h = s + o;
    const uint32_t pix = le32(h + 4);
    if (le32(h + 8) < 1 || le32(h + 12) != 0 || !pix) return 0;
    const uint64_t t0 = le64(h + 16);
    const unsigned psm = (unsigned)(t0 >> 20) & 0x3F;
    const unsigned w = 1u << ((t0 >> 26) & 0xF), hh = 1u << ((t0 >> 30) & 0xF);
    if (psm != 0x13 && psm != 0x14) return 0;
    const unsigned bpp = psm == 0x13 ? 8 : 4;
    const size_t pal_bytes = bpp == 8 ? 1024 : 64;
    if ((size_t)w * hh * bpp / 8 != pix || o + 0x20 + pix + pal_bytes > n) return 0;
    uint8_t *px = malloc((size_t)w * hh);
    if (!px) return 0;
    const uint8_t *p = h + 0x20;
    for (size_t i = 0; i < (size_t)w * hh; ++i)
        px[i] = bpp == 8 ? p[i] : (uint8_t)((i & 1) ? p[i / 2] >> 4 : p[i / 2] & 0x0F);
    uint8_t rgb[256 * 3], alpha[256];
    memset(rgb, 0, sizeof rgb);
    memset(alpha, 0, sizeof alpha);
    const uint8_t *pal = p + pix;
    for (unsigned i = 0; i < (bpp == 8 ? 256u : 16u); ++i) {
        /* 8-bit palettes are in the PS2's CSM1 order (bits 3 and 4 swapped) */
        const unsigned src = bpp == 8 ? ((i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)) : i;
        memcpy(rgb + 3 * i, pal + 4 * src, 3);
        const unsigned a = pal[4 * src + 3] * 2u;
        alpha[i] = (uint8_t)(a > 255 ? 255 : a);
    }
    char path[1200];
    snprintf(path, sizeof path, "%s/tex-%03d.png", dir, index);
    const int ok = acr_write_png8(path, w, hh, px, rgb, alpha);
    free(px);
    if (ok && tex0_out) *tex0_out = t0;
    return ok;
}

/* A texture pack at s + base: u32 total, u32 count, then 16-byte entries
 * whose first word is the texture's offset from base. */
static int write_pack(const uint8_t *s, size_t n, size_t base, const char *dir, int first, fx_tex *tex, int *ntex) {
    if (base + 16 > n) return 0;
    const uint32_t count = le32(s + base + 4);
    if (count == 0 || count > 200 || base + 16 + 16u * count > n) return 0;
    int made = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t t0 = 0;
        if (!write_texture(s, n, base + le32(s + base + 16 + 16u * i), dir, first + (int)i, &t0)) continue;
        if (*ntex < FX_MAX_TEX) { tex[*ntex].tex0 = t0; tex[*ntex].index = first + (int)i; ++*ntex; }
        ++made;
    }
    return made;
}

/* The picture a strip's TEX0 loads: the same TEX0, else the same place,
 * format and size in video memory (its low 34 bits; the palette fields can
 * differ). Models of kind 3 use file 1's pictures, the rest file 2's: those
 * are looked at first. -1: none (drawn untextured). */
static int tex_of(const fx_tex *tex, int ntex, uint64_t t0, int kind) {
    if (!t0) return -1;
    const int pack1_first = kind == 3;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < ntex; ++i) {
            const int in1 = tex[i].index < ACR_AC2_FX_PACK2_TEX;
            if ((pass == 0) != (in1 == pack1_first)) continue;
            if (tex[i].tex0 == t0) return tex[i].index;
        }
    const uint64_t m = 0x3FFFFFFFFull;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < ntex; ++i) {
            const int in1 = tex[i].index < ACR_AC2_FX_PACK2_TEX;
            if ((pass == 0) != (in1 == pack1_first)) continue;
            if ((tex[i].tex0 & m) == (t0 & m)) return tex[i].index;
        }
    return -1;
}

/* ---- models ---- */

/* R = Rz Ry Rx, as the part models (acr_models_ac2.c euler). */
static void euler(const float r[3], float R[9]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    R[0] = cz * cy; R[1] = cz * sy * sx - sz * cx; R[2] = cz * sy * cx + sz * sx;
    R[3] = sz * cy; R[4] = sz * sy * sx + cz * cx; R[5] = sz * sy * cx - cz * sx;
    R[6] = -sy;     R[7] = cy * sx;                R[8] = cy * cx;
}

static unsigned clamp255(float v) { return v <= 0 ? 0u : v >= 255 ? 255u : (unsigned)(v + 0.5f); }

/* One effect model at s + o (bytes up to end), its triangles printed to f:
 *   model <id> <kind> <flags> <triangles>
 *   t <tex> then x y z u v r g b a for each corner
 * Header: u32 flags, 0, u32 mesh count, 0; per mesh 0x50 bytes: pos[3] 1,
 * rot[3] 1, scale[3] 1, u32 strips, strip offset, vertex count, position
 * offset, 0, end, 0, -1. Mesh m's offsets run ahead of where its data is by
 * 16 bytes per vertex of the meshes before it. A strip: u16 corners, u16,
 * u32, TEX0, 16 bytes, then per corner u16 position, u16, u32, u v (floats),
 * colour (4 floats, 128 = 1.0). Positions are xyz1 floats. */
static int write_model(FILE *f, const uint8_t *s, size_t o, size_t end, unsigned id, unsigned kind, const fx_tex *tex,
                       int ntex) {
    if (o + 16 > end) return 0;
    const uint32_t flags = le32(s + o), meshes = le32(s + o + 8);
    if (meshes == 0 || meshes > 8 || o + 16 + 0x50u * meshes > end) return 0;
    /* count first */
    char *buf = NULL;
    size_t cap = 0, len = 0;
    int tris = 0;
    uint32_t shift = 0;
    for (uint32_t m = 0; m < meshes; ++m) {
        const uint8_t *mb = s + o + 16 + 0x50u * m;
        float pos[3], rot[3], sc[3], R[9];
        for (int k = 0; k < 3; ++k) { pos[k] = lef(mb + 4u * k); rot[k] = lef(mb + 16 + 4u * k); sc[k] = lef(mb + 32 + 4u * k); }
        euler(rot, R);
        const uint32_t ns = le32(mb + 48), nv = le32(mb + 56);
        const uint32_t so = le32(mb + 52) - shift, po = le32(mb + 60) - shift;
        shift += nv * 16u;
        if (ns > 256 || nv > 4096 || o + po + 16u * nv > end) continue;
        size_t p = o + so;
        for (uint32_t st = 0; st < ns; ++st) {
            if (p + 32 > end) break;
            const unsigned corners = le16(s + p);
            const uint64_t t0 = le64(s + p + 8);
            if (corners > 512 || p + 32 + 32u * corners > end) break;
            const int ti = tex_of(tex, ntex, t0, (int)kind);
            for (unsigned k = 0; k + 2 < corners; ++k) {
                char line[600];
                int w = snprintf(line, sizeof line, "t %d", ti);
                int bad = 0;
                for (unsigned c = 0; c < 3; ++c) {
                    /* strip order flips every other triangle */
                    const unsigned j = k + ((k & 1) ? (c == 1 ? 2u : c == 2 ? 1u : 0u) : c);
                    const uint8_t *v = s + p + 32 + 32u * j;
                    const unsigned pi = le16(v);
                    if (pi >= nv) { bad = 1; break; }
                    const uint8_t *pp = s + o + po + 16u * pi;
                    const float q[3] = { lef(pp) * sc[0], lef(pp + 4) * sc[1], lef(pp + 8) * sc[2] };
                    float r[3];
                    for (int i = 0; i < 3; ++i) r[i] = R[3 * i] * q[0] + R[3 * i + 1] * q[1] + R[3 * i + 2] * q[2] + pos[i];
                    /* AC2: y down, facing -z -> y up, facing +z */
                    w += snprintf(line + w, sizeof line - (size_t)w, "  %.4g %.4g %.4g %.4g %.4g %u %u %u %u", r[0], -r[1], -r[2],
                                  lef(v + 8), lef(v + 12), clamp255(lef(v + 16) * 2), clamp255(lef(v + 20) * 2),
                                  clamp255(lef(v + 24) * 2), clamp255(lef(v + 28) * 2));
                    if (w >= (int)sizeof line) { bad = 1; break; }
                }
                if (bad) continue;
                const size_t need = len + (size_t)w + 2;
                if (need > cap) {
                    size_t nc = cap ? cap * 2 : 4096;
                    while (nc < need) nc *= 2;
                    char *nb = realloc(buf, nc);
                    if (!nb) { free(buf); return 0; }
                    buf = nb;
                    cap = nc;
                }
                memcpy(buf + len, line, (size_t)w);
                len += (size_t)w;
                buf[len++] = '\n';
                ++tris;
            }
            p += 32 + 32u * corners;
        }
    }
    fprintf(f, "model %u %u %u %d\n", id, kind, (unsigned)flags, tris);
    if (len) fwrite(buf, 1, len, f);
    free(buf);
    return tris > 0;
}

/* ---- effect records ---- */

/* Record (0x100 bytes; gen2-effects.md): +0 u8 flags, +1 type, +2 draw
 * flags, +3; +8 u16 life (frames), +0xA u16 frames per picture; +0xC u16
 * model, +0xE u16 model count (a flipbook); +0x10 u16[4] colour key frames,
 * +0x18 u16[3] scale key frames, +0x1E u16 effect started with it;
 * +0x20/+0x30/+0x40 colour (RGBA, 128 = 1.0) at the start, the key and the
 * end; +0x50/+0x60/+0x70 scale (xyz); +0x80 spin; +0x90 light radius. */
static void write_record(FILE *f, unsigned id, const uint8_t *r) {
    fprintf(f, "fx %u %u %u %u %u %u %u %u %u %u %.4g", id, r[1], r[0], r[2], le16(r + 8), le16(r + 10), le16(r + 12),
            le16(r + 14), le16(r + 0x1E), r[3], lef(r + 0x90));
    for (int k = 0; k < 4; ++k) fprintf(f, " %u", le16(r + 0x10 + 2 * k));
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 4; ++k) fprintf(f, " %.4g", lef(r + 0x20 + 16 * c + 4 * k));
    for (int k = 0; k < 3; ++k) fprintf(f, " %u", le16(r + 0x18 + 2 * k));
    for (int c = 0; c < 3; ++c)
        for (int k = 0; k < 3; ++k) fprintf(f, " %.4g", lef(r + 0x50 + 16 * c + 4 * k));
    for (int k = 0; k < 3; ++k) fprintf(f, " %.4g", lef(r + 0x80 + 4 * k));
    fputc('\n', f);
}

int acr_export_ac2_fx(const uint8_t *f1, size_t n1, const uint8_t *f2, size_t n2, const uint8_t *f3, size_t n3,
                      const uint8_t *f10, size_t n10, const char *out_dir, char *err, size_t err_size) {
    if (!f1 || !f2 || !f10 || n1 < 0x8010 || n2 < 0x8010 || n10 < ACR_AC2_FX_TABLE + 0x100u * ACR_AC2_FX_RECORDS) {
        set_err(err, err_size, "Armored Core 2 effects: files 1, 2 and 10 are needed", NULL);
        return 0;
    }
    /* Files 1-3 back to back: each runs into the next */
    const size_t n = n1 + n2 + (f3 ? n3 : 0);
    uint8_t *s = malloc(n);
    if (!s) { set_err(err, err_size, "out of memory", NULL); return 0; }
    memcpy(s, f1, n1);
    memcpy(s + n1, f2, n2);
    if (f3) memcpy(s + n1 + n2, f3, n3);

    char dir[1100];
    snprintf(dir, sizeof dir, "%s/gen2/ac2/fx", out_dir);
    make_dirs(dir);
    static fx_tex tex[FX_MAX_TEX];
    int ntex = 0;
    const size_t models = n1 + 0x8000;
    const uint32_t mcount = le32(s + models), mtotal = le32(s + models + 4), mtex = le32(s + models + 8);
    int pics = write_pack(s, n, 0x8000, dir, 0, tex, &ntex);
    if (mcount && mcount < 1024 && mtex && models + mtex < n)
        pics += write_pack(s, n, models + mtex, dir, ACR_AC2_FX_PACK2_TEX, tex, &ntex);

    char path[1200];
    snprintf(path, sizeof path, "%s/fx.txt", dir);
    FILE *f = fopen(path, "w");
    if (!f) { free(s); set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# Armored Core 2's effects (acr-import, Gen 2 project; docs/research/gen2-effects.md).\n"
               "# model <id> <kind> <flags> <triangles>, then per triangle: t <tex> and x y z u v r g b a per corner\n"
               "#   (AC2 units, y up, facing +z; tex = tex-NNN.png, -1 none; colours 0-255)\n"
               "# fx <id> <type> <flags> <draw> <life> <frames per picture> <model> <models> <with> <b3> <light>\n"
               "#   <colour keys x4> <colour start, key, end: rgba x3> <scale keys x3> <scale start, key, end: xyz x3> <spin xyz>\n"
               "# weapon <row> <projectile> <kind> <shot fx> <shots> <hit fx> <muzzle fx> <muzzle fx 2>\n");
    int nmodels = 0;
    if (mcount && mcount < 1024 && models + 16 + 16u * mcount <= n) {
        for (uint32_t i = 0; i < mcount; ++i) {
            const uint8_t *e = s + models + 16 + 16u * i;
            const unsigned id = le16(e), kind = le16(e + 2);
            const size_t o = models + le32(e + 4);
            size_t end = i + 1 < mcount ? models + le32(e + 16 + 4) : models + mtotal;
            if (end > n) end = n;
            if (o >= end) continue;
            nmodels += write_model(f, s, o, end, id, kind, tex, ntex);
        }
    }
    int nfx = 0;
    for (unsigned i = 1; i < ACR_AC2_FX_RECORDS; ++i) {
        const uint8_t *r = f10 + ACR_AC2_FX_TABLE + 0x100u * i;
        if (!le16(r + 12) && !le16(r + 14)) continue;   /* no model: nothing to draw */
        write_record(f, i, r);
        ++nfx;
    }
    for (unsigned row = 0; row < 256 && ACR_AC2_FX_WEAPONS + 0x80u * (row + 1) <= n10; ++row) {
        const unsigned proj = f10[ACR_AC2_FX_WEAPONS + 0x80u * row + 1];
        if (!proj || proj >= 128) continue;
        const uint8_t *b = f10 + ACR_AC2_FX_BALLISTICS + 0x100u * proj;
        if (!le16(b)) continue;
        fprintf(f, "weapon %u %u %u %u %u %u %u %u\n", row, proj, le16(b), le16(b + 2), le16(b + 4), le16(b + 6),
                le16(b + 8), le16(b + 10));
    }
    const int ok = fclose(f) == 0;
    free(s);
    if (!ok) { set_err(err, err_size, "cannot write", path); return 0; }
    if (!pics || !nmodels) { set_err(err, err_size, "Armored Core 2 effects: no pictures or models found", NULL); return 0; }
    return nfx;
}
