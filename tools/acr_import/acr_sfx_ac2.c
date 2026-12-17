/* [Gen2] Armored Core 2's fight sounds and computer voices (acr_sfx_ac2.h).
 * Gen 2 project; notes in docs/research/gen2-sound.md. */
#include "acr_sfx_ac2.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

#define AC2_BATTLE_BANK  2500u   /* the fight's sounds (SE bank 4 in the game) */
#define AC2_CODE_TABLE   2502u   /* sound code -> program, u16 + 1 (0 = none) */
#define AC2_VOICE_EN     2906u   /* English voices 2906-2911 (Japanese 2900-2905) */
#define AC2_VOICES       6
#define AC2_VOICE_LINES  16
#define AC2_SPLIT_SHIFT  0x8000u /* a split file's data starts this far in */
#define AC2_BALLISTICS   0x180b0u
#define AC2_WEAPON_ROWS  0x280b0u
#define AC2_ROWS         128
#define AC2_CODES        1000    /* codes 0-999 are the battle bank's */

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static float lef(const uint8_t *p) { const uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return f; }

static void set_err(char *err, size_t n, const char *what, const char *where) {
    if (err && n) snprintf(err, n, "%s%s%s", what, where ? ": " : "", where ? where : "");
}

size_t acr_ac2_adpcm_decode(const uint8_t *data, size_t bytes, int16_t *out, size_t max, long *loop_start) {
    static const int f0[5] = { 0, 60, 115, 98, 122 }, f1[5] = { 0, 0, -52, -55, -60 };
    int s1 = 0, s2 = 0;
    size_t n = 0;
    long loop = -1;
    for (size_t b = 0; b + 16 <= bytes; b += 16) {
        const int shift = data[b] & 15, flags = data[b + 1];
        int filter = data[b] >> 4;
        if (filter > 4) filter = 0;
        if ((flags & 4) && b > 0 && loop < 0) loop = (long)n;
        for (int j = 0; j < 28 && n < max; ++j) {
            int nib = (data[b + 2 + j / 2] >> ((j & 1) * 4)) & 15;
            if (nib >= 8) nib -= 16;
            int x = shift <= 12 ? (nib * 4096) >> shift : 0;
            x += (s1 * f0[filter] + s2 * f1[filter] + 32) >> 6;
            if (x > 32767) x = 32767;
            if (x < -32768) x = -32768;
            out[n++] = (int16_t)x;
            s2 = s1;
            s1 = x;
        }
        if ((flags & 1) && b > 0) break;
    }
    if (loop_start) *loop_start = loop < 0 ? 0 : loop;
    return n;
}

static int write_wav(const char *path, const int16_t *pcm, size_t frames, uint32_t rate) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const uint32_t data = (uint32_t)(frames * 2);
    uint8_t h[44];
    const uint32_t v[] = { 36 + data, 16, rate, rate * 2, data };
    memcpy(h, "RIFF", 4);
    for (int i = 0; i < 4; ++i) h[4 + i] = (uint8_t)(v[0] >> (8 * i));
    memcpy(h + 8, "WAVEfmt ", 8);
    for (int i = 0; i < 4; ++i) h[16 + i] = (uint8_t)(v[1] >> (8 * i));
    h[20] = 1; h[21] = 0; h[22] = 1; h[23] = 0;   /* PCM, mono */
    for (int i = 0; i < 4; ++i) h[24 + i] = (uint8_t)(v[2] >> (8 * i));
    for (int i = 0; i < 4; ++i) h[28 + i] = (uint8_t)(v[3] >> (8 * i));
    h[32] = 2; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    for (int i = 0; i < 4; ++i) h[40 + i] = (uint8_t)(v[4] >> (8 * i));
    int ok = fwrite(h, 1, 44, f) == 44;
    for (size_t i = 0; i < frames && ok; ++i) {
        const uint8_t s[2] = { (uint8_t)(pcm[i] & 255), (uint8_t)((uint16_t)pcm[i] >> 8) };
        ok = fwrite(s, 1, 2, f) == 2;
    }
    return fclose(f) == 0 && ok;
}

/* ---- the files as the game has them ---- */

/* File `id` as the game loads it. A split folder (and the disc's table)
 * has a file start 0x8000 early: its own data runs from 0x8000 to the end
 * and then 0x8000 into the next file there is. shifted: which layout this
 * import has (the battle bank's header tells). */
static uint8_t *load_file(acr_ac2_read_fn read, void *ctx, uint32_t id, int shifted, size_t *bytes) {
    size_t n = 0;
    uint8_t *d = read(ctx, id, &n);
    *bytes = 0;
    if (!d) return NULL;
    if (!shifted) { *bytes = n; return d; }
    if (n < AC2_SPLIT_SHIFT) { free(d); return NULL; }
    size_t nn = 0;
    uint8_t *next = NULL;
    for (uint32_t k = id + 1; !next && k < id + 200; ++k) next = read(ctx, k, &nn);
    const size_t extra = next ? (nn < AC2_SPLIT_SHIFT ? nn : AC2_SPLIT_SHIFT) : 0;
    uint8_t *o = malloc(n - AC2_SPLIT_SHIFT + extra + 1);
    if (o) {
        memcpy(o, d + AC2_SPLIT_SHIFT, n - AC2_SPLIT_SHIFT);
        if (extra) memcpy(o + n - AC2_SPLIT_SHIFT, next, extra);
        *bytes = n - AC2_SPLIT_SHIFT + extra;
    }
    free(d);
    free(next);
    return o;
}

/* ---- the SCEI bank ---- */

typedef struct vag { uint32_t off; uint16_t rate; uint8_t loop; } vag;
typedef struct bank {
    const uint8_t *d;
    size_t n;
    size_t hd, bd;           /* the header ("IECSsreV") and the sample data */
    uint32_t bd_bytes;
    uint32_t prog, smpl, sset;   /* chunk offsets from hd */
    vag v[128];
    int nv;
} bank;

static int chunk_count(const bank *b, uint32_t at) { return (int)le32(b->d + b->hd + at + 12) + 1; }
static size_t chunk_item(const bank *b, uint32_t at, int i) {
    const uint32_t o = le32(b->d + b->hd + at + 16 + 4u * (uint32_t)i);
    return o == 0xFFFFFFFFu ? 0 : b->hd + at + o;
}

/* The container's first 0x80 bytes: chunk offsets at +8 (header, data,
 * ...) and their sizes at +0x28. */
static int bank_open(bank *b, const uint8_t *d, size_t n) {
    memset(b, 0, sizeof *b);
    b->d = d; b->n = n;
    if (n < 0x200) return 0;
    b->hd = le32(d + 8);
    b->bd = le32(d + 12);
    if (b->hd + 0x60 > n || memcmp(d + b->hd, "IECSsreV", 8) || memcmp(d + b->hd + 16, "IECSdaeH", 8)) return 0;
    const uint8_t *h = d + b->hd + 16;
    b->bd_bytes = le32(h + 16);
    b->prog = le32(h + 20); b->sset = le32(h + 24); b->smpl = le32(h + 28);
    const uint32_t vagi = le32(h + 32);
    if (b->hd + vagi + 16 > n || memcmp(d + b->hd + vagi, "IECSigaV", 8)) return 0;
    if (b->hd + b->prog + 16 > n || memcmp(d + b->hd + b->prog, "IECSgorP", 8)) return 0;
    if (b->hd + b->smpl + 16 > n || memcmp(d + b->hd + b->smpl, "IECSlpmS", 8)) return 0;
    if (b->hd + b->sset + 16 > n || memcmp(d + b->hd + b->sset, "IECStesS", 8)) return 0;
    const int nv = chunk_count(b, vagi);
    if (nv <= 0 || nv > 128) return 0;
    for (int i = 0; i < nv; ++i) {
        const size_t e = chunk_item(b, vagi, i);
        if (!e || e + 8 > n) return 0;
        b->v[i].off = le32(d + e);
        b->v[i].rate = le16(d + e + 4);
        b->v[i].loop = d[e + 6];
    }
    b->nv = nv;
    return b->bd < n;
}

/* Sample i's PCM (malloc'd). */
static int16_t *bank_pcm(const bank *b, int i, size_t *frames, long *loop_start) {
    const uint32_t end = i + 1 < b->nv ? b->v[i + 1].off : b->bd_bytes;
    size_t from = b->bd + b->v[i].off, to = b->bd + end;
    if (to > b->n) to = b->n;
    if (from >= to) return NULL;
    const size_t max = (to - from) / 16 * 28 + 28;
    int16_t *pcm = malloc(max * sizeof *pcm);
    if (!pcm) return NULL;
    *frames = acr_ac2_adpcm_decode(b->d + from, to - from, pcm, max, loop_start);
    if (!b->v[i].loop) *loop_start = -1;
    return pcm;
}

/* A program's first split: its sample, pitch and level. The game plays
 * note 60 unless told otherwise (0x198770: +0x38 = 60), so the pitch is
 * 60 + the program's and split's transpose - the sample's base note, in
 * sixteenths of a semitone (ACR's sfx pitch unit), detunes (1/128 of a
 * semitone) included; level = program x split x sample volume. */
typedef struct prog_sound { int vag; int sixteenths; float gain; } prog_sound;
static int bank_prog(const bank *b, int p, prog_sound *out) {
    if (p < 0 || p >= chunk_count(b, b->prog)) return 0;
    const size_t o = chunk_item(b, b->prog, p);
    if (!o || o + 16 > b->n) return 0;
    const uint8_t *P = b->d + o;
    const uint32_t split_at = le32(P);
    const int nsplit = P[4], ssize = P[5];
    if (!nsplit || ssize < 20 || o + split_at + (size_t)ssize > b->n) return 0;
    const uint8_t *S = P + split_at;
    const int sset = le16(S);
    if (sset >= chunk_count(b, b->sset)) return 0;
    const size_t so = chunk_item(b, b->sset, sset);
    if (!so || so + 6 > b->n || !b->d[so + 3]) return 0;
    const int smpl = le16(b->d + so + 4);
    if (smpl >= chunk_count(b, b->smpl)) return 0;
    const size_t mo = chunk_item(b, b->smpl, smpl);
    if (!mo || mo + 18 > b->n) return 0;
    const uint8_t *M = b->d + mo;
    out->vag = le16(M);
    if (out->vag >= b->nv) return 0;
    const int semis = 60 + (int8_t)P[8] + (int8_t)S[ssize - 2] - M[11];
    const int detune = (int8_t)P[9] + (int8_t)S[ssize - 1] + (int8_t)M[12];
    out->sixteenths = semis * 16 + detune * 16 / 128;
    out->gain = (float)P[6] / 127.0f * (float)S[ssize - 4] / 127.0f * (float)M[16] / 127.0f;
    return 1;
}

/* ---- writing ---- */

static int make_dir(const char *p) {
    MKDIR(p);
    FILE *t;
    char probe[1100];
    snprintf(probe, sizeof probe, "%s/.probe", p);
    if ((t = fopen(probe, "w")) == NULL) return 0;
    fclose(t);
    remove(probe);
    return 1;
}

static int export_battle(const bank *b, const uint8_t *table, size_t tn, const char *dir) {
    char path[1100];
    int ok = 1;
    int wrote[128] = { 0 };
    long loops[128];
    for (int i = 0; ok && i < b->nv; ++i) {
        size_t frames = 0;
        long loop = -1;
        int16_t *pcm = bank_pcm(b, i, &frames, &loop);
        if (!pcm) continue;
        snprintf(path, sizeof path, "%s/%02d.wav", dir, i);
        ok = write_wav(path, pcm, frames, b->v[i].rate ? b->v[i].rate : 22050);
        free(pcm);
        wrote[i] = ok;
        loops[i] = loop;
    }
    snprintf(path, sizeof path, "%s/sounds.toml", dir);
    FILE *f = ok ? fopen(path, "w") : NULL;
    if (!f) return 0;
    fprintf(f, "# Armored Core 2's battle sounds (AC2DATA.BIN 2500), by the code the game plays them with\n"
               "# (2502: code -> program). acr-import, Gen 2 project; docs/research/gen2-sound.md.\n"
               "# pitch: sixteenths of a semitone at note 60; gain: program x split x sample volume.\n");
    for (int code = 1; code < AC2_CODES && (size_t)code * 2 + 2 <= tn; ++code) {
        const int p = le16(table + 2 * code) - 1;
        prog_sound s;
        if (p < 0 || !bank_prog(b, p, &s) || !wrote[s.vag]) continue;
        fprintf(f, "\ncode = %d\nfile = \"%02d.wav\"\nrate = %u\nloop_start = %ld\npitch = %d\ngain = %.3f\n", code,
                s.vag, (unsigned)b->v[s.vag].rate, loops[s.vag], s.sixteenths, (double)s.gain);
    }
    return fclose(f) == 0;
}

/* Each weapon row's projectile (row w0 high byte) and its ballistics
 * record: +0x70 the sound its spawn plays (0x1a1d90: code, +0x74 volume,
 * +0x78 range), +0x50 a missile's flight sound (code, volume). */
static int export_weapons(const uint8_t *f10, size_t n, const char *dir) {
    char path[1100];
    snprintf(path, sizeof path, "%s/weapons.toml", dir);
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    fprintf(f, "# Armored Core 2 weapon rows (file 10) and the sounds their shots make, from each row's\n"
               "# projectile record (ballistics +0x70 fire: code, volume, range in m; +0x50 a missile's\n"
               "# flight loop). acr-import, Gen 2 project; docs/research/gen2-sound.md.\n");
    for (int row = 0; row < AC2_ROWS; ++row) {
        const size_t r = AC2_WEAPON_ROWS + 0x80u * (size_t)row;
        if (r + 2 > n) break;
        const int proj = f10[r + 1];
        const size_t p = AC2_BALLISTICS + 0x100u * (size_t)proj;
        if (!le16(f10 + r) || p + 0x80 > n) continue;
        const uint32_t code = le32(f10 + p + 0x70), vol = le32(f10 + p + 0x74);
        const float range = lef(f10 + p + 0x78);
        if (!code || code >= AC2_CODES) continue;
        fprintf(f, "\nrow = %d\nprojectile = %d\nfire = %u\nfire_vol = %u\nfire_range = %.0f\n", row, proj, (unsigned)code,
                (unsigned)(vol & 0xFFFF), (double)range);
        const uint32_t kind = le16(f10 + p), lcode = le32(f10 + p + 0x50), lvol = le32(f10 + p + 0x54);
        if ((kind == 1 || kind == 13) && lcode && lcode < AC2_CODES)
            fprintf(f, "loop = %u\nloop_vol = %u\n", (unsigned)lcode, (unsigned)(lvol & 0xFFFF));
    }
    return fclose(f) == 0;
}

static int export_voice(const bank *b, const char *dir) {
    char path[1100];
    int ok = make_dir(dir);
    for (int i = 0; ok && i < b->nv && i < AC2_VOICE_LINES; ++i) {
        size_t frames = 0;
        long loop = -1;
        int16_t *pcm = bank_pcm(b, i, &frames, &loop);
        if (!pcm) continue;
        snprintf(path, sizeof path, "%s/%02d.wav", dir, i);
        ok = write_wav(path, pcm, frames, b->v[i].rate ? b->v[i].rate : 22050);
        free(pcm);
    }
    return ok;
}

int acr_ac2_sfx_export(acr_ac2_read_fn read, void *ctx, const char *out_dir, char *err, size_t err_size) {
    char dir[1024];
    size_t n = 0;
    /* which layout: the battle bank's header is at 0x80, or 0x8080 in a split file */
    uint8_t *raw = read(ctx, AC2_BATTLE_BANK, &n);
    if (!raw) { set_err(err, err_size, "no sound bank (AC2DATA.BIN 2500)", NULL); return 0; }
    const int shifted = n > AC2_SPLIT_SHIFT + 0x90 && !memcmp(raw + AC2_SPLIT_SHIFT + 0x80, "IECSsreV", 8);
    free(raw);
    uint8_t *d = load_file(read, ctx, AC2_BATTLE_BANK, shifted, &n);
    size_t tn = 0;
    uint8_t *table = load_file(read, ctx, AC2_CODE_TABLE, shifted, &tn);
    size_t n10 = 0;
    uint8_t *f10 = read(ctx, 10, &n10);
    bank b;
    int ok = d && table && bank_open(&b, d, n);
    if (!ok) set_err(err, err_size, "the battle sound bank could not be read", "AC2DATA.BIN 2500 / 2502");
    snprintf(dir, sizeof dir, "%s/gen2/ac2/sfx", out_dir);
    if (ok && !make_dir(dir)) { ok = 0; set_err(err, err_size, "cannot write", dir); }
    if (ok && !export_battle(&b, table, tn, dir)) { ok = 0; set_err(err, err_size, "cannot write", dir); }
    if (ok && f10 && !export_weapons(f10, n10, dir)) { ok = 0; set_err(err, err_size, "cannot write", dir); }
    free(d); free(table); free(f10);
    if (!ok) return 0;
    snprintf(dir, sizeof dir, "%s/gen2/ac2/voice", out_dir);
    if (!make_dir(dir)) { set_err(err, err_size, "cannot write", dir); return 0; }
    for (int v = 0; v < AC2_VOICES; ++v) {
        uint8_t *vd = load_file(read, ctx, AC2_VOICE_EN + (uint32_t)v, shifted, &n);
        bank vb;
        char vdir[1100];
        snprintf(vdir, sizeof vdir, "%s/%d", dir, v);
        if (vd && bank_open(&vb, vd, n) && !export_voice(&vb, vdir)) { free(vd); set_err(err, err_size, "cannot write", vdir); return 0; }
        free(vd);
    }
    return 1;
}
