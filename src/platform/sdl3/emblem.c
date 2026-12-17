/* Emblems: see emblem.h. */
#include "emblem.h"
#include "pref_path.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../model/acr_png.h"
#include "../../net/acr_emblem_wire.h"
#include "../../render/acr_render.h"
#include "../../gen1/acr_gen1_arena.h"
#include "arena.h"
#include "gen2_ac.h"

static char g_import[1024];

void emblem_init(const char *import_dir) {
    SDL_strlcpy(g_import, import_dir ? import_dir : "", sizeof g_import);
}

/* ---- Scale2x ---- */

static int same(const uint8_t *a, const uint8_t *b) {
    return a[3] == 0 && b[3] == 0 ? 1 : !memcmp(a, b, 4);
}

void emblem_scale2x(const uint8_t *in, int w, int h, uint8_t *out) {
    const int ow = w * 2;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint8_t *P = in + 4 * (y * w + x);
            const uint8_t *A = in + 4 * ((y > 0 ? y - 1 : y) * w + x);
            const uint8_t *D = in + 4 * ((y < h - 1 ? y + 1 : y) * w + x);
            const uint8_t *C = in + 4 * (y * w + (x > 0 ? x - 1 : x));
            const uint8_t *B = in + 4 * (y * w + (x < w - 1 ? x + 1 : x));
            const uint8_t *e0 = P, *e1 = P, *e2 = P, *e3 = P;
            if (!same(C, B) && !same(A, D)) {
                if (same(C, A)) e0 = A;
                if (same(A, B)) e1 = B;
                if (same(D, C)) e2 = C;
                if (same(B, D)) e3 = D;
            }
            memcpy(out + 4 * ((2 * y) * ow + 2 * x), e0, 4);
            memcpy(out + 4 * ((2 * y) * ow + 2 * x + 1), e1, 4);
            memcpy(out + 4 * ((2 * y + 1) * ow + 2 * x), e2, 4);
            memcpy(out + 4 * ((2 * y + 1) * ow + 2 * x + 1), e3, 4);
        }
}

/* 64 x 64 -> 256 x 256 (Scale2x twice) and a texture. */
static uint32_t upload_64(const uint8_t *px64) {
    static uint8_t mid[128 * 128 * 4], big[EMBLEM_SIZE * EMBLEM_SIZE * 4];
    emblem_scale2x(px64, 64, 64, mid);
    emblem_scale2x(mid, 128, 128, big);
    return acr_render_texture(big, EMBLEM_SIZE, EMBLEM_SIZE, 1);
}

static void c15(unsigned v, uint8_t o[4]) {
    const unsigned r = (v & 31u) << 3, g = ((v >> 5) & 31u) << 3, b = ((v >> 10) & 31u) << 3;
    o[0] = (uint8_t)(r | r >> 5); o[1] = (uint8_t)(g | g >> 5); o[2] = (uint8_t)(b | b >> 5);
    o[3] = v ? 255 : 0;   /* the PS1's see-through colour */
}

#define RD32(d, o) ((uint32_t)(d)[o] | (uint32_t)(d)[(o) + 1] << 8 | (uint32_t)(d)[(o) + 2] << 16 | (uint32_t)(d)[(o) + 3] << 24)
#define RD16(d, o) ((uint32_t)(d)[o] | (uint32_t)(d)[(o) + 1] << 8)

/* A 4-bit TIM: the 64 x 64 block at (bx, by) in its picture, with CLUT row
 * `row`. 1 on success. */
static int tim_block(const uint8_t *d, size_t n, int bx, int by, int row, uint8_t px[64 * 64 * 4]) {
    if (n < 20 || RD32(d, 0) != 0x10u || (RD32(d, 4) & 3u) != 0 || !(RD32(d, 4) & 8u)) return 0;
    const uint32_t clen = RD32(d, 8), cw = RD16(d, 16), ch = RD16(d, 18);
    if (row >= (int)ch || cw < 16 || 8u + clen > n) return 0;
    uint8_t pal[16][4];
    for (int i = 0; i < 16; ++i) c15(RD16(d, 20u + 2u * ((uint32_t)row * cw + (uint32_t)i)), pal[i]);
    const uint32_t off = 8u + clen;
    if (off + 12u > n) return 0;
    const uint32_t stride = RD16(d, off + 8u) * 2u, hgt = RD16(d, off + 10u);
    if ((uint32_t)(bx + 64) > stride * 2u || (uint32_t)(by + 64) > hgt || off + 12u + stride * hgt > n) return 0;
    const uint8_t *pix = d + off + 12u;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const int X = bx + x;
            const uint8_t b = pix[(uint32_t)(by + y) * stride + (uint32_t)X / 2u];
            memcpy(px + 4 * (y * 64 + x), pal[(X & 1) ? b >> 4 : b & 15], 4);
        }
    return 1;
}

static int read_tim_block(const char *path, int bx, int by, int row, uint8_t px[64 * 64 * 4]) {
    size_t n = 0;
    uint8_t *d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    const int ok = tim_block(d, n, bx, by, row, px);
    SDL_free(d);
    return ok;
}

static uint32_t load_tim_block(const char *path, int bx, int by, int row) {
    static uint8_t px[64 * 64 * 4];
    return read_tim_block(path, bx, by, row, px) ? upload_64(px) : 0;
}

/* ---- the disc's samples ---- */

static void sample_path(int n, char *path, size_t size) {
    SDL_snprintf(path, size, "%s/unpacked/GG/MS/MENU_TIM/%03d.bin", g_import, 8 + n / 16);
}

/* Other discs' emblem sheets, the same 4 x 4 grids (AC1 workbench,
 * 2026-12-04): "c:N" AC1's MENU_TIM 8-10 (32-45 the ranked Ravens'),
 * "p:N" Project Phantasma's (0 the Ravens' Nest "RN"). 0..47. */
static int sheet_path(char kind, int n, char *path, size_t size) {
    if (n < 0 || n >= 48) return 0;
    SDL_snprintf(path, size, "%s/%s/unpacked/GG/MS/MENU_TIM/%03d.bin", g_import, kind == 'c' ? "ac1" : "pp", 8 + n / 16);
    return 1;
}
static uint32_t sheet_load(char kind, int n) {
    char path[1200];
    if (!sheet_path(kind, n, path, sizeof path)) return 0;
    const int s = n % 16;
    return load_tim_block(path, (s % 4) * 64, (s / 4) * 64, s);
}

static uint32_t sample_load(int n) {
    char path[1200];
    sample_path(n, path, sizeof path);
    const int s = n % 16;
    return load_tim_block(path, (s % 4) * 64, (s / 4) * 64, s);
}

/* ---- arena opponents ---- */

typedef struct find_dir { int arena; char dir[1100]; } find_dir;
static SDL_EnumerationResult SDLCALL dir_cb(void *user, const char *dirname, const char *fname) {
    find_dir *f = user;
    if (fname[0] >= '0' && fname[0] <= '9' && fname[2] == '-' && SDL_atoi(fname) == f->arena) {
        const size_t n = SDL_strlen(dirname);
        SDL_snprintf(f->dir, sizeof f->dir, "%s%s%s", dirname,
                     n && (dirname[n - 1] == '/' || dirname[n - 1] == '\\') ? "" : "/", fname);
        return SDL_ENUM_SUCCESS;
    }
    return SDL_ENUM_CONTINUE;
}

static int arena_path(int arena, int rank, char *path, size_t size) {
    find_dir f = { arena, "" };
    SDL_snprintf(path, size, "%s/arena", g_import);
    SDL_EnumerateDirectory(path, dir_cb, &f);
    if (!f.dir[0]) return 0;
    SDL_snprintf(path, size, "%s/%02d-emblem.tim", f.dir, rank);
    return 1;
}

/* [Gen2] An AC2 ARENA Raven's emblem: the 128 x 128 emblem.png acr-import
 * wrote in gen2/ac2/arena/RR-<pilot>/ (RR = his starting rank, the arena's
 * disc rank), as 64 x 64 RGBA (each 2 x 2 block averaged). 1 on success.
 * (gen2_roster_load has run: the arena reads the roster first.) */
static int ac2_emblem_64(int rank, uint8_t px[64 * 64 * 4]) {
    /* the folder acs.toml lists for that rank (a re-import may leave an older
     * import's folder of the same number beside it) */
    char want[16], path[1400];
    SDL_snprintf(want, sizeof want, "arena/%02d-", rank);
    const char *dir = NULL;
    for (int i = 0; i < gen2_roster_count() && !dir; ++i) {
        const char *d_ = gen2_roster_dir(i);
        if (d_ && !SDL_strncmp(d_, want, SDL_strlen(want))) dir = d_;
    }
    if (!dir) return 0;
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/%s/emblem.png", g_import, dir);
    size_t n = 0;
    uint8_t *d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    acr_image img;
    const int ok = acr_png_decode(d, n, &img) && img.w == 128 && img.h == 128;
    SDL_free(d);
    if (!ok) { if (img.pixels) acr_image_free(&img); return 0; }
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int k = 0; k < 4; ++k) {
                    const int i = (2 * y + k / 2) * 128 + 2 * x + k % 2;
                    sum += img.indexed ? img.palette[img.pixels[i]][c] : img.pixels[4 * i + c];
                }
                px[4 * (y * 64 + x) + c] = (uint8_t)(sum / 4);
            }
    acr_image_free(&img);
    return 1;
}

static uint32_t arena_load(int arena, int rank) {
    char path[1400];
    if (arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] */
        static uint8_t px[64 * 64 * 4];
        return ac2_emblem_64(rank, px) ? upload_64(px) : 0;
    }
    return arena_path(arena, rank, path, sizeof path) ? load_tim_block(path, 0, 0, 0) : 0;
}

/* [Gen2] One of AC2's 40 preset emblems (acr-import's gen2/ac2/emblems/NN.png,
 * 128 x 128 from F 3800) as 256 x 256 RGBA (Scale2x once). 1 on success. */
static int ac2_preset_read(int n, uint8_t *px) {
    if (n < 0 || n >= EMBLEM_AC2) return 0;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/emblems/%02d.png", g_import, n);
    size_t len = 0;
    uint8_t *d = SDL_LoadFile(path, &len);
    if (!d) return 0;
    acr_image img;
    int ok = acr_png_decode(d, len, &img);
    SDL_free(d);
    if (!ok) return 0;
    ok = img.w == 128 && img.h == 128;
    if (ok) {
        static uint8_t mid[128 * 128 * 4];
        for (int i = 0; i < 128 * 128; ++i)
            memcpy(mid + 4 * i, img.indexed ? img.palette[img.pixels[i]] : img.pixels + 4 * i, 4);
        emblem_scale2x(mid, 128, 128, px);
    }
    acr_image_free(&img);
    return ok;
}

int emblem_ac2_count(void) {
    char path[1200];
    int n = 0;
    while (n < EMBLEM_AC2) {
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/emblems/%02d.png", g_import, n);
        if (!SDL_GetPathInfo(path, NULL)) break;
        ++n;
    }
    return n;
}

/* ---- the player's own ---- */

static void user_dir(char *out, size_t size) {
    char *pref = acr_save_path();
    SDL_snprintf(out, size, "%semblems", pref ? pref : "");
    SDL_free(pref);
}

static int safe_name(const char *s) {
    if (!s[0] || strlen(s) > 30) return 0;
    for (; *s; ++s)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_')) return 0;
    return 1;
}

/* The player's picture as 256 x 256 RGBA into px; 1 on success. */
static int user_read(const char *name, uint8_t *px) {
    if (!safe_name(name)) return 0;
    char dir[1100], path[1200];
    user_dir(dir, sizeof dir);
    SDL_snprintf(path, sizeof path, "%s/%s.png", dir, name);
    size_t n = 0;
    uint8_t *d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    acr_image img;
    int ok = 0;
    if (acr_png_decode(d, n, &img)) {
        if (!img.indexed && img.w == EMBLEM_SIZE && img.h == EMBLEM_SIZE) {
            memcpy(px, img.pixels, (size_t)EMBLEM_SIZE * EMBLEM_SIZE * 4);
            ok = 1;
        }
        acr_image_free(&img);
    }
    SDL_free(d);
    return ok;
}

static uint32_t user_load(const char *name) {
    static uint8_t px[EMBLEM_SIZE * EMBLEM_SIZE * 4];
    return user_read(name, px) ? acr_render_texture(px, EMBLEM_SIZE, EMBLEM_SIZE, 0) : 0;
}

/* ---- cache ---- */

#define CACHE 96
static struct { char id[EMBLEM_ID_MAX]; uint32_t tex; } g_cache[CACHE];
static int g_cache_n;

/* ---- ACR ARENA's and ACR DEEP LEAGUE's emblems (2026-12-15; data/arena/acr-arena.txt) ----
 * "a:11:R" / "a:12:R" are drawn here, not read from a disc, from the AC's
 * "emblem = <frame> <pattern> <picture> <R,G,B> <R,G,B> <R,G,B>" line
 * (colours 0..31): acr_emblem_64 below. */
static const struct { const char *name; const char *px[8]; } k_acr_shape[] = {
    { "crown",     { "........", "#..##..#", "#..##..#", "##.##.##", "########", "########", ".######.", "........" } },
    { "moth",      { "........", "##....##", "###..###", ".######.", "..####..", ".######.", "##.##.##", "#......#" } },
    { "shield",    { "########", "#......#", "#.####.#", "#.####.#", "#.####.#", ".#.##.#.", "..#..#..", "...##..." } },
    { "twin",      { "........", ".##..##.", "#..##..#", "#..##..#", "#..##..#", "#..##..#", ".##..##.", "........" } },
    { "coin",      { "..####..", ".#....#.", "#..##..#", "#.#..#.#", "#.#....#", "#..##..#", ".#....#.", "..####.." } },
    { "halo",      { "..####..", ".#....#.", ".#....#.", "..####..", "...##...", "..####..", ".######.", ".##..##." } },
    { "cross",     { "...##...", "...##...", "########", "########", "...##...", "...##...", "...##...", "...##..." } },
    { "quill",     { "......##", ".....###", "....###.", "...###..", "..###...", ".###....", ".#......", "#......." } },
    { "chain",     { "........", ".###....", "#...#...", "#..###..", ".###..#.", "...#..#.", "....###.", "........" } },
    { "column",    { "########", ".######.", "..#..#..", "..#..#..", "..#..#..", "..#..#..", ".######.", "########" } },
    { "bell",      { "...##...", "..####..", ".######.", ".######.", ".######.", "########", "........", "...##..." } },
    { "wave",      { "........", "..##....", ".#..#...", "#....#..", ".....#.#", "......#.", "#.#.#.#.", ".#.#.#.#" } },
    { "gull",      { "........", "........", "##....##", "..#..#..", "...##...", "........", "........", "........" } },
    { "anchor",    { "...##...", "..#..#..", "...##...", "...##...", "#..##..#", "##.##.##", ".######.", "...##..." } },
    { "bird",      { "........", "....##..", "...####.", "######..", ".####...", "..##....", ".#......", "........" } },
    { "shard",     { "...#....", "..##....", "..###...", ".####...", ".#####..", "..#####.", "...###..", "....#..." } },
    { "wolf",      { "#......#", "##....##", "########", "#.####.#", "########", ".######.", "..####..", "...##..." } },
    { "ballot",    { "........", "########", "#......#", "#.#..#.#", "#..##..#", "#......#", "########", "........" } },
    { "cat",       { "#.....#.", "##...##.", "#######.", "#.#.#.#.", "#######.", ".#####..", "..#.#...", "........" } },
    { "lamp",      { "...##...", "..####..", ".######.", "..####..", "...##...", "...##...", "...##...", "..####.." } },
    { "neon",      { "#......#", "##.....#", "#.#....#", "#..#...#", "#...#..#", "#....#.#", "#.....##", "#......#" } },
    { "snowflake", { "...#....", "#..#..#.", ".#.#.#..", "..###...", "#######.", "..###...", ".#.#.#..", "#..#..#." } },
    { "pot",       { "........", ".#.#.#..", "........", "########", ".######.", ".######.", "..####..", "........" } },
    { "peak",      { "........", "...#....", "..###...", "..#.#...", ".#...##.", ".#....##", "#.......", "########" } },
    { "blank",     { "........", "........", "........", "........", "........", "........", "........", "........" } },
    { "spade",     { "...##...", "..####..", ".######.", "########", "########", "...##...", "..####..", "........" } },
    { "kestrel",   { "........", "#......#", "##....##", ".##..##.", "..####..", "...##...", "...##...", "..#..#.." } },
    { "stripe",    { "##..##..", "#..##..#", "..##..##", ".##..##.", "##..##..", "#..##..#", "..##..##", ".##..##." } },
    { "crane",     { "########", "#.....#.", "#....#..", "#...#...", "#.......", "#.......", "#.......", "###....." } },
    { "level",     { "........", "........", "########", "#..##..#", "#.#..#.#", "#..##..#", "########", "........" } },
    { "ball",      { "...#....", "...#....", "...#....", "..###...", ".#####..", ".#####..", ".#####..", "..###..." } },
    { "feather",   { ".....##.", "....###.", "...####.", "..####..", ".####...", ".###....", "#.......", "........" } },
    { "fist",      { "........", ".####...", "#.#.##..", "#.#.#.#.", "#######.", "#######.", ".#####..", "..###..." } },
    { "patch",     { "#.#.#.#.", ".######.", "##....##", ".#.##.#.", ".#.##.#.", "##....##", ".######.", "#.#.#.#." } },
    { "eye",       { "........", "..####..", ".#....#.", "#..##..#", "#..##..#", ".#....#.", "..####..", "........" } },
    { "bee",       { "..#..#..", "...##...", ".#.##.#.", "#.####.#", ".######.", "..#..#..", "..####..", "...##..." } },
    { "blade",     { "........", "#......#", ".#....#.", "..#..#..", "...##...", "..#..#..", ".#....#.", "#......#" } },
    { "bottle",    { "...##...", "...##...", "..#..#..", ".#....#.", ".#.##.#.", ".#.##.#.", ".#....#.", "..####.." } },
    { "bubble",    { ".....##.", "....#..#", ".....##.", ".##.....", "#..#....", "#..#.##.", ".##.#..#", ".....##." } },
    { "coral",     { "#..#..#.", "#..#..#.", ".#.#.#..", "..###...", "#..#..#.", ".#.#.#..", "..###...", "...#...." } },
    { "crash",     { "########", "#..##..#", "#..##..#", "########", "########", "#..##..#", "#..##..#", "########" } },
    { "drop",      { "...#....", "...#....", "..###...", ".#####..", "#######.", "#######.", ".#####..", "..###..." } },
    { "gauge",     { "..####..", ".#....#.", "#.....##", "#....#.#", "#...#..#", "#..##..#", ".#....#.", "..####.." } },
    { "hat",       { "........", "........", "..####..", "..####..", "..####..", "########", ".######.", "........" } },
    { "keystone",  { "########", "########", ".######.", ".######.", "..####..", "..####..", "..####..", "..####.." } },
    { "kite",      { "...#....", "..###...", ".#####..", "#######.", ".#####..", "..###...", "...#....", "....#.#." } },
    { "lazarus",   { "..###...", ".#...#..", ".#...#..", "..###...", "#######.", "...#....", "...#....", "...#...." } },
    { "medal",     { "##...##.", ".##.##..", "..###...", "..###...", ".#####..", "##.#.##.", ".#####..", "..###..." } },
    { "mask",      { ".######.", "########", "#..##..#", "#..##..#", "########", "##....##", ".#.##.#.", "..####.." } },
    { "note",      { "...####.", "...#..#.", "...#..#.", "...#..#.", "...#..#.", ".###.##.", "####.##.", ".##....." } },
    { "nugget",    { "........", "..##....", ".####...", "######..", "#######.", ".######.", "..####..", "........" } },
    { "orchid",    { "...#....", "..###...", "#.###.#.", "##.#.##.", ".##.##..", "..###...", ".#.#.#..", "...#...." } },
    { "peacock",   { "#.#.#.#.", ".#####..", "#######.", ".#####..", "..###...", "...#....", "...#....", "..###..." } },
    { "pick",      { ".#####..", "#.....#.", "...#...#", "...#....", "...#....", "...#....", "...#....", "...#...." } },
    { "prism",     { "...#....", "..#.#...", "..#.#...", ".#...#..", ".#...##.", "#....#.#", "#######.", "........" } },
    { "rat",       { "........", ".##.....", "#####...", "######..", ".######.", "..#..#.#", "........", "......##" } },
    { "rose",      { "..###...", ".#.#.#..", ".##.##..", "..###...", "...#..#.", ".#.#.##.", "..##....", "...#...." } },
    { "shell",     { "...##...", "..####..", ".#.##.#.", "#.#..#.#", "#.#..#.#", "########", ".######.", "...##..." } },
    { "skull",     { ".######.", "########", "#..##..#", "#..##..#", "########", ".##..##.", ".######.", ".#.##.#." } },
    { "sonar",     { "#.......", "#.#.....", "#.#.#...", "#.#.#.#.", "#.#.#.#.", "#.#.#...", "#.#.....", "#......." } },
    { "stalactite",{ "########", ".######.", ".##.###.", "..#..##.", "..#..#..", "........", "..#.....", "........" } },
    { "star",      { "...#....", "...#....", "#######.", ".#####..", "..###...", ".##.##..", "#.....#.", "........" } },
    { "sun",       { "#..#..#.", ".#.#.#..", "..###...", "#######.", "..###...", ".#.#.#..", "#..#..#.", "........" } },
    { "tent",      { "...#....", "..###...", ".#####..", "#######.", "#.#.#.#.", "#.#.#.#.", "#.###.#.", "#######." } },
    { "vulture",   { "...##...", "..####..", "#.#..#.#", "##.##.##", "########", "#.####.#", "..#..#..", ".##..##." } },
    { "wheat",     { ".#.#.#..", "..###...", ".#.#.#..", "..###...", ".#.#.#..", "...#....", "...#....", "...#...." } },
    { "wisp",      { "...#....", "..##....", "..###...", ".####...", ".#####..", ".##.##..", "..###...", "........" } },
    { "wreck",     { "........", "....#...", "...##...", "..#.#...", ".#..#...", "########", ".######.", "..####.." } },
};

static void acr_colour(const char **s, uint8_t o[4]) {
    for (int c = 0; c < 3; ++c) {
        long v = SDL_strtol(*s, (char **)s, 10);
        v = v < 0 ? 0 : v > 31 ? 31 : v;
        o[c] = (uint8_t)(v << 3 | v >> 2);
        if (**s == ',') ++*s;
    }
    o[3] = 255;
}

/* The frame's outline at size s (x, y from -1 to 1, y down). */
static int acr_in_frame(int frame, float x, float y, float s) {
    const float ax = SDL_fabsf(x), ay = SDL_fabsf(y);
    switch (frame) {
    case 1:   /* shield: square top, round point */
        if (y < 0) return ax <= 0.88f * s && y >= -0.9f * s;
        return (x * x) / (0.7744f * s * s) + (y * y) / (s * s) <= 1.0f;
    case 2: return ax + ay <= s;                                          /* diamond */
    case 3: return ay <= 0.87f * s && ax * 0.866f + ay * 0.5f <= 0.87f * s;   /* hex */
    case 4: return ax <= 0.9f * s && ay <= 0.9f * s;                      /* square */
    default: return x * x + y * y <= s * s;                               /* circle */
    }
}

static int acr_word(const char **s, char *out, int size) {
    while (**s == ' ') ++*s;
    int k = 0;
    while (**s && **s != ' ' && k < size - 1) out[k++] = *(*s)++;
    out[k] = 0;
    return k;
}

/* "frame pattern picture R,G,B R,G,B R,G,B" (picture, field, accent) ->
 * 64 x 64 RGBA. A frame in the picture's colour, the field patterned in
 * the field and accent colours, the picture (8 x 8, smoothed to 16 x 16 by
 * Scale2x) outlined in dark. An older "picture R,G,B R,G,B" is a plain
 * circle. 0 when there is no spec. */
static int acr_emblem_64(const char *spec, uint8_t *rgba) {
    if (!spec || !spec[0]) return 0;
    if (spec[0] == 'r' && spec[1] == ':') spec += 2;
    static const char *const k_frame[] = { "circle", "shield", "diamond", "hex", "square" };
    static const char *const k_pat[] = { "plain", "split", "quarter", "stripe", "ring", "chevron" };
    const char *s = spec;
    char w[16];
    int frame = 0, pat = 0;
    acr_word(&s, w, sizeof w);
    int f_ = -1;
    for (int i = 0; i < (int)SDL_arraysize(k_frame); ++i) if (!SDL_strcmp(w, k_frame[i])) f_ = i;
    if (f_ >= 0) {
        frame = f_;
        acr_word(&s, w, sizeof w);
        for (int i = 0; i < (int)SDL_arraysize(k_pat); ++i) if (!SDL_strcmp(w, k_pat[i])) pat = i;
        acr_word(&s, w, sizeof w);
    }
    int shape = -1;
    for (int i = 0; i < (int)SDL_arraysize(k_acr_shape); ++i) if (!SDL_strcmp(k_acr_shape[i].name, w)) shape = i;
    uint8_t fg[4], bg[4], ac[4];
    while (*s == ' ') ++s;
    acr_colour(&s, fg);
    while (*s == ' ') ++s;
    acr_colour(&s, bg);
    while (*s == ' ') ++s;
    if (*s) acr_colour(&s, ac);
    else for (int c = 0; c < 4; ++c) ac[c] = c == 3 ? 255 : (uint8_t)(bg[c] / 2);
    /* the picture: 8 x 8 -> 16 x 16 (Scale2x keeps the corners clean), then
     * a 64 x 64 mask (2.5 px a cell, 40 px across the middle) */
    uint8_t p8[8 * 8 * 4], p16[16 * 16 * 4], mask[64 * 64];
    memset(p8, 0, sizeof p8);
    memset(mask, 0, sizeof mask);
    if (shape >= 0) {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                if (k_acr_shape[shape].px[y][x] == '#') memset(p8 + 4 * (y * 8 + x), 255, 4);
        emblem_scale2x(p8, 8, 8, p16);
        for (int y = 12; y < 52; ++y)
            for (int x = 12; x < 52; ++x)
                mask[y * 64 + x] = p16[4 * (((y - 12) * 16 / 40) * 16 + (x - 12) * 16 / 40) + 3] ? 1 : 0;
    }
    uint8_t dark[4];
    for (int c = 0; c < 3; ++c) dark[c] = (uint8_t)((bg[c] < ac[c] ? bg[c] : ac[c]) / 3);
    dark[3] = 255;
    memset(rgba, 0, 64 * 64 * 4);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const float fx = ((float)x - 31.5f) / 31.0f, fy = ((float)y - 31.5f) / 31.0f;
            if (!acr_in_frame(frame, fx, fy, 1.0f)) continue;
            uint8_t *o = rgba + 4 * (y * 64 + x);
            if (!acr_in_frame(frame, fx, fy, 0.86f)) {   /* the rim, lit from the top */
                const float l = 1.05f - 0.25f * (fy + 1.0f) * 0.5f;
                for (int c = 0; c < 3; ++c) o[c] = (uint8_t)SDL_min(255.0f, (float)fg[c] * l);
                o[3] = 255;
                continue;
            }
            int accent = 0;
            switch (pat) {
            case 1: accent = fx >= 0; break;
            case 2: accent = (fx < 0) != (fy < 0); break;
            case 3: accent = ((int)SDL_floorf((fx + fy + 4.0f) * 2.5f)) & 1; break;
            case 4: { const float r = SDL_sqrtf(fx * fx + fy * fy); accent = r > 0.58f && r < 0.7f; } break;
            case 5: { const float v = fy - SDL_fabsf(fx) * 0.9f; accent = v > 0.2f && v < 0.48f; } break;
            default: break;
            }
            const uint8_t *col = accent ? ac : bg;
            const float shade = 1.0f - 0.18f * (fy + 1.0f) * 0.5f;   /* a little darker at the bottom */
            for (int c = 0; c < 3; ++c) o[c] = (uint8_t)((float)col[c] * shade);
            o[3] = 255;
            if (mask[y * 64 + x]) { memcpy(o, fg, 4); continue; }
            int edge = 0;   /* a dark outline round the picture */
            for (int dy = -1; dy <= 1 && !edge; ++dy)
                for (int dx = -1; dx <= 1 && !edge; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx >= 0 && ny >= 0 && nx < 64 && ny < 64 && mask[ny * 64 + nx]) edge = 1;
                }
            if (edge) memcpy(o, dark, 4);
        }
    return 1;
}

uint32_t emblem_texture(const char *id) {
    if (!id || !id[0]) return 0;
    for (int i = 0; i < g_cache_n; ++i)
        if (!strcmp(g_cache[i].id, id)) return g_cache[i].tex;
    uint32_t tex = 0;
    int a, r;
    if (id[0] == 's' && id[1] == ':') {
        const int n = SDL_atoi(id + 2);
        if (n >= 0 && n < EMBLEM_SAMPLES) tex = sample_load(n);
    } else if (id[0] == 'a' && id[1] == ':' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2 && (a == ACR_GEN1_ARENA_ACR || a == ACR_GEN1_ARENA_ACR2)) {
        static uint8_t px[64 * 64 * 4];
        if (acr_emblem_64(arena_acr_emblem(a, r), px)) tex = upload_64(px);   /* ACR ARENA: drawn, not read */
    } else if (id[0] == 'a' && id[1] == ':' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2) {
        tex = arena_load(a, r);
    } else if (id[0] == 'z' && id[1] == ':') {   /* an arena season's emblem (docs/SEASONS.md): drawn */
        static uint8_t px[64 * 64 * 4];
        char spec[160];
        if (acr_gen1_season_emblem_spec(id, spec, sizeof spec) && acr_emblem_64(spec, px)) tex = upload_64(px);
    } else if (id[0] == 'u' && id[1] == ':') {
        tex = user_load(id + 2);
    } else if ((id[0] == 'c' || id[0] == 'p') && id[1] == ':') {
        tex = sheet_load(id[0], SDL_atoi(id + 2));
    } else if (id[0] == 'g' && id[1] == ':') {   /* [Gen2] */
        static uint8_t px[EMBLEM_SIZE * EMBLEM_SIZE * 4];
        if (ac2_preset_read(SDL_atoi(id + 2), px)) tex = acr_render_texture(px, EMBLEM_SIZE, EMBLEM_SIZE, 0);
    }
    if (g_cache_n == CACHE) g_cache_n = 0;   /* full: start over (textures stay; rare) */
    SDL_strlcpy(g_cache[g_cache_n].id, id, EMBLEM_ID_MAX);
    g_cache[g_cache_n++].tex = tex;
    return tex;
}

int emblem_pixels(const char *id, uint8_t *rgba) {
    if (!id || !id[0] || !rgba) return 0;
    char path[1400];
    int a, r;
    if (id[0] == 's' && id[1] == ':') {
        const int n = SDL_atoi(id + 2);
        if (n < 0 || n >= EMBLEM_SAMPLES) return 0;
        sample_path(n, path, sizeof path);
        const int s = n % 16;
        return read_tim_block(path, (s % 4) * 64, (s / 4) * 64, s, rgba) ? 64 * 64 : 0;
    }
    if (id[0] == 'a' && id[1] == ':' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2 && (a == ACR_GEN1_ARENA_ACR || a == ACR_GEN1_ARENA_ACR2))
        return acr_emblem_64(arena_acr_emblem(a, r), rgba) ? 64 * 64 : 0;   /* ACR ARENA */
    if (id[0] == 'a' && id[1] == ':' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2 && a == ACR_GEN1_ARENA_AC2)
        return ac2_emblem_64(r, rgba) ? 64 * 64 : 0;   /* [Gen2] */
    if (id[0] == 'a' && id[1] == ':' && SDL_sscanf(id + 2, "%d:%d", &a, &r) == 2)
        return arena_path(a, r, path, sizeof path) && read_tim_block(path, 0, 0, 0, rgba) ? 64 * 64 : 0;
    if (id[0] == 'z' && id[1] == ':') {   /* an arena season's emblem */
        char spec[160];
        return acr_gen1_season_emblem_spec(id, spec, sizeof spec) && acr_emblem_64(spec, rgba) ? 64 * 64 : 0;
    }
    if (id[0] == 'u' && id[1] == ':') return user_read(id + 2, rgba) ? EMBLEM_SIZE * EMBLEM_SIZE : 0;
    if (id[0] == 'g' && id[1] == ':') return ac2_preset_read(SDL_atoi(id + 2), rgba) ? EMBLEM_SIZE * EMBLEM_SIZE : 0;   /* [Gen2] */
    if ((id[0] == 'c' || id[0] == 'p') && id[1] == ':') {
        const int n = SDL_atoi(id + 2), s = n % 16;
        return sheet_path(id[0], n, path, sizeof path) && read_tim_block(path, (s % 4) * 64, (s / 4) * 64, s, rgba) ? 64 * 64 : 0;
    }
    return 0;
}

uint32_t emblem_arena(int arena, int disc_rank) {
    if (arena < 0 || disc_rank < 1) return 0;
    char id[EMBLEM_ID_MAX];
    SDL_snprintf(id, sizeof id, "a:%d:%d", arena, disc_rank);
    return emblem_texture(id);
}

/* ---- over the network ---- */

int emblem_wire_of(const char *id, uint8_t *out, int cap) {
    static uint8_t px[EMBLEM_SIZE * EMBLEM_SIZE * 4];
    const int n = emblem_pixels(id, px);
    if (n == 64 * 64) return acr_emblem_wire_pack(px, 64, 0, out, cap);                       /* the disc's: as they are */
    if (n == EMBLEM_SIZE * EMBLEM_SIZE) return acr_emblem_wire_pack(px, EMBLEM_SIZE, 1, out, cap);   /* the player's own */
    return 0;
}

#define WIRE_CACHE 32
static struct { uint32_t check; int len; uint32_t tex; } g_wire[WIRE_CACHE];
static int g_wire_n, g_wire_next;

uint32_t emblem_wire_texture(const uint8_t *data, int len) {
    if (!data || len <= 0) return 0;
    const uint32_t check = acr_emblem_wire_check(data, len);
    for (int i = 0; i < g_wire_n; ++i)
        if (g_wire[i].check == check && g_wire[i].len == len) return g_wire[i].tex;
    static uint8_t px[ACR_EMBLEM_WIRE_SIDE * ACR_EMBLEM_WIRE_SIDE * 4], big[EMBLEM_SIZE * EMBLEM_SIZE * 4];
    int smooth = 0;
    const int side = acr_emblem_wire_unpack(data, len, px, &smooth);
    uint32_t tex = 0;
    if (side == 64) tex = upload_64(px);
    else if (side == 128 && smooth) {   /* each pixel doubled, drawn smooth: 256 x 256 as every emblem texture is */
        for (int y = 0; y < EMBLEM_SIZE; ++y)
            for (int x = 0; x < EMBLEM_SIZE; ++x) memcpy(big + 4 * (y * EMBLEM_SIZE + x), px + 4 * ((y / 2) * 128 + x / 2), 4);
        tex = acr_render_texture(big, EMBLEM_SIZE, EMBLEM_SIZE, 0);
    } else if (side == 128) { emblem_scale2x(px, 128, 128, big); tex = acr_render_texture(big, EMBLEM_SIZE, EMBLEM_SIZE, 1); }
    if (!tex) return 0;   /* not cached: bad bytes stay bad, and cost only the check */
    const int slot = g_wire_n < WIRE_CACHE ? g_wire_n++ : g_wire_next++ % WIRE_CACHE;   /* full: the oldest goes (textures stay; rare) */
    g_wire[slot].check = check;
    g_wire[slot].len = len;
    g_wire[slot].tex = tex;
    return tex;
}

/* ---- PNG out (stored deflate) ---- */

static uint32_t crc_table[256];
static uint32_t crc(const uint8_t *p, size_t n, uint32_t c) {
    if (!crc_table[1])
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int k = 0; k < 8; ++k) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            crc_table[i] = v;
        }
    c = ~c;
    for (size_t i = 0; i < n; ++i) c = crc_table[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void be32(uint8_t *o, uint32_t v) { o[0] = (uint8_t)(v >> 24); o[1] = (uint8_t)(v >> 16); o[2] = (uint8_t)(v >> 8); o[3] = (uint8_t)v; }

size_t emblem_png_encode(const uint8_t *rgba, int w, int h, uint8_t *out, size_t cap) {
    const size_t raw = (size_t)h * (1 + 4 * (size_t)w);
    const size_t blocks = (raw + 65534) / 65535;
    const size_t zlen = 2 + raw + blocks * 5 + 4;
    const size_t total = 8 + 25 + 12 + zlen + 12;
    if (total > cap) return 0;
    static const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    size_t o = 0;
    memcpy(out, sig, 8); o = 8;
    be32(out + o, 13); memcpy(out + o + 4, "IHDR", 4);
    be32(out + o + 8, (uint32_t)w); be32(out + o + 12, (uint32_t)h);
    out[o + 16] = 8; out[o + 17] = 6; out[o + 18] = 0; out[o + 19] = 0; out[o + 20] = 0;
    be32(out + o + 21, crc(out + o + 4, 17, 0)); o += 25;
    be32(out + o, (uint32_t)zlen); memcpy(out + o + 4, "IDAT", 4);
    const size_t data = o + 4;
    o += 8;
    out[o++] = 0x78; out[o++] = 0x01;
    uint32_t s1 = 1, s2 = 0;
    size_t left = raw, pos = 0;   /* pos: byte of the filtered picture */
    while (left) {
        const size_t len = left > 65535 ? 65535 : left;
        out[o++] = left == len;
        out[o++] = (uint8_t)len; out[o++] = (uint8_t)(len >> 8);
        out[o++] = (uint8_t)~len; out[o++] = (uint8_t)(~len >> 8);
        for (size_t i = 0; i < len; ++i, ++pos) {
            const size_t row = pos / (1 + 4 * (size_t)w), col = pos % (1 + 4 * (size_t)w);
            const uint8_t b = col == 0 ? 0 : rgba[row * 4 * (size_t)w + col - 1];
            out[o++] = b;
            s1 = (s1 + b) % 65521u; s2 = (s2 + s1) % 65521u;
        }
        left -= len;
    }
    be32(out + o, s2 << 16 | s1); o += 4;
    be32(out + o, crc(out + data, o - data, 0)); o += 4;
    be32(out + o, 0); memcpy(out + o + 4, "IEND", 4); be32(out + o + 8, crc(out + o + 4, 4, 0)); o += 12;
    return o;
}

/* ---- import ---- */

/* The middle square of `img` (RGBA) resized to EMBLEM_SIZE: area average
 * going down, bilinear going up, with alpha premultiplied so see-through
 * edges don't darken. */
static void square_resize(const acr_image *img, uint8_t *out) {
    const int side = img->w < img->h ? img->w : img->h;
    const int ox = (img->w - side) / 2, oy = (img->h - side) / 2;
    const float k = (float)side / EMBLEM_SIZE;
    for (int y = 0; y < EMBLEM_SIZE; ++y)
        for (int x = 0; x < EMBLEM_SIZE; ++x) {
            float acc[4] = { 0, 0, 0, 0 }, wsum = 0;
            if (k > 1.0f) {
                const int x0 = (int)(x * k), x1 = SDL_max(x0 + 1, (int)((x + 1) * k));
                const int y0 = (int)(y * k), y1 = SDL_max(y0 + 1, (int)((y + 1) * k));
                for (int sy = y0; sy < y1 && sy < side; ++sy)
                    for (int sx = x0; sx < x1 && sx < side; ++sx) {
                        const uint8_t *p = img->pixels + 4 * ((size_t)(oy + sy) * img->w + ox + sx);
                        const float a = p[3] / 255.0f;
                        acc[0] += p[0] * a; acc[1] += p[1] * a; acc[2] += p[2] * a; acc[3] += p[3];
                        wsum += 1;
                    }
            } else {
                const float fx = (x + 0.5f) * k - 0.5f, fy = (y + 0.5f) * k - 0.5f;
                const int ix = (int)SDL_floorf(fx), iy = (int)SDL_floorf(fy);
                const float tx = fx - ix, ty = fy - iy;
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const int sx = SDL_clamp(ix + i, 0, side - 1), sy = SDL_clamp(iy + j, 0, side - 1);
                        const float wt = (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
                        const uint8_t *p = img->pixels + 4 * ((size_t)(oy + sy) * img->w + ox + sx);
                        const float a = p[3] / 255.0f;
                        acc[0] += p[0] * a * wt; acc[1] += p[1] * a * wt; acc[2] += p[2] * a * wt; acc[3] += p[3] * wt;
                        wsum += wt;
                    }
            }
            uint8_t *o = out + 4 * (y * EMBLEM_SIZE + x);
            const float a = wsum > 0 ? acc[3] / wsum : 0;
            for (int c = 0; c < 3; ++c) o[c] = (uint8_t)(a > 0.5f ? SDL_min(255.0f, acc[c] / wsum * 255.0f / a + 0.5f) : 0);
            o[3] = (uint8_t)(a + 0.5f);
        }
}

int emblem_import(const char *path, char *id_out, size_t id_size, char *err, size_t err_size) {
    size_t n = 0;
    uint8_t *d = SDL_LoadFile(path, &n);
    if (!d) { SDL_snprintf(err, err_size, "CAN'T READ THAT FILE."); return 0; }
    acr_image img;
    const int ok = acr_png_decode(d, n, &img);
    SDL_free(d);
    if (!ok) { SDL_snprintf(err, err_size, "NOT A PNG IT CAN READ (8-BIT, NOT INTERLACED)."); return 0; }
    if (img.indexed) {   /* to RGBA */
        uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
        if (!rgba) { acr_image_free(&img); SDL_snprintf(err, err_size, "OUT OF MEMORY."); return 0; }
        for (size_t i = 0; i < (size_t)img.w * img.h; ++i) memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        SDL_free(img.pixels);
        img.pixels = rgba;
        img.indexed = 0;
    }
    static uint8_t px[EMBLEM_SIZE * EMBLEM_SIZE * 4];
    square_resize(&img, px);
    acr_image_free(&img);
    static uint8_t png[EMBLEM_SIZE * EMBLEM_SIZE * 4 + EMBLEM_SIZE + 4096];
    const size_t len = emblem_png_encode(px, EMBLEM_SIZE, EMBLEM_SIZE, png, sizeof png);
    char dir[1100], file[1200], name[32];
    user_dir(dir, sizeof dir);
    SDL_CreateDirectory(dir);
    int k = 1;
    for (; k < 1000; ++k) {   /* the first free user-NNN */
        SDL_snprintf(name, sizeof name, "user-%03d", k);
        SDL_snprintf(file, sizeof file, "%s/%s.png", dir, name);
        if (!SDL_GetPathInfo(file, NULL)) break;
    }
    if (k == 1000 || !len || !SDL_SaveFile(file, png, len)) {
        SDL_snprintf(err, err_size, "COULDN'T SAVE THE EMBLEM.");
        return 0;
    }
    SDL_snprintf(id_out, id_size, "u:%s", name);
    return 1;
}

typedef struct list_ctx { char (*out)[EMBLEM_ID_MAX]; int max, n; } list_ctx;
static SDL_EnumerationResult SDLCALL list_cb(void *user, const char *dirname, const char *fname) {
    (void)dirname;
    list_ctx *c = user;
    const size_t len = strlen(fname);
    if (len > 4 && !SDL_strcasecmp(fname + len - 4, ".png") && c->n < c->max) {
        char name[EMBLEM_ID_MAX];
        SDL_strlcpy(name, fname, SDL_min(sizeof name, len - 3));
        if (safe_name(name)) SDL_snprintf(c->out[c->n++], EMBLEM_ID_MAX, "u:%s", name);
    }
    return SDL_ENUM_CONTINUE;
}
static int cmp_desc(const void *a, const void *b) { return strcmp((const char *)b, (const char *)a); }

int emblem_user_list(char out[][EMBLEM_ID_MAX], int max) {
    char dir[1100];
    user_dir(dir, sizeof dir);
    list_ctx c = { out, max, 0 };
    SDL_EnumerateDirectory(dir, list_cb, &c);
    SDL_qsort(out, (size_t)c.n, EMBLEM_ID_MAX, cmp_desc);
    return c.n;
}

void emblem_user_delete(const char *id) {
    if (!id || id[0] != 'u' || id[1] != ':' || !safe_name(id + 2)) return;
    char dir[1100], file[1200];
    user_dir(dir, sizeof dir);
    SDL_snprintf(file, sizeof file, "%s/%s.png", dir, id + 2);
    SDL_RemovePath(file);
    for (int i = 0; i < g_cache_n; ++i)
        if (!strcmp(g_cache[i].id, id)) g_cache[i].id[0] = 0;
}
