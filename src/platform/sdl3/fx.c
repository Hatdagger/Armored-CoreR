/* Weapon effects (fx.h). The pictures are Master of Arena's own (RTIM 61,
 * docs/research/gen1-effects.md); how they are timed, sized and combined
 * here is matched by eye to the original for now, not mapped from its code
 * yet. Sizes are world units (an AC stands about 212 tall), times ms. */
#include "acr_gen1_roster.h"
#include "fx.h"
#include "../../gen1/acr_gen1_stage.h"
#include "acr_gen1_eac.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#include "../../model/acr_png.h"
#include "../../render/acr_render.h"
#include "fx_gen2.h"   /* [Gen2] AC2's own weapon effects for Gen 2 ACs */

#ifndef ACR_GEN2
#define ACR_GEN2 0   /* release gate (CMake ACR_GEN2) */
#endif

/* ---- the pictures: fx-NN.png, NN their place in RTIM 61 ---- */

enum {
    SH_FLASH,      /* 00: hot glow, 4 frames growing: muzzle and hit flash */
    SH_BALL_GROW,  /* 03: fireball, 4 frames growing */
    SH_BALL_FADE,  /* 04: fireball breaking up, 4 frames */
    SH_DEBRIS,     /* 05: smoke and debris thinning out, 4 frames */
    SH_FIRE,       /* 06: flames, 4 frames (loop) */
    SH_SPARKS,     /* 08: spark spray, 2 frames */
    SH_FLARE,      /* 11: lens flare */
    SH_SMOKE,      /* 12: smoke cloud */
    SH_SHOTS,      /* 15: shot sprites (grey, tinted when drawn) */
    SH_GLOW,       /* 24: round glow (energy) */
    SH_PUFF,       /* not on the disc: a soft round cloud made here (LANDING / BOOST DUST) */
    SH_COUNT
};
static const uint8_t k_sheet_file[SH_COUNT] = { 0, 3, 4, 5, 6, 8, 11, 12, 15, 24, 255 };
static uint32_t g_tex[SH_COUNT];
static int g_tex_w[SH_COUNT], g_tex_h[SH_COUNT];

/* Pieces of the shot sheet (fx-15, 256 x 64), in texels. */
typedef struct { float u, v, w, h; } rect;
static const rect k_tracer = { 0, 0, 32, 64 };      /* glowing capsule, long axis down */
static const rect k_head = { 32, 0, 16, 36 };       /* small bright blob */
static const rect k_plume = { 128, 0, 32, 62 };     /* rocket flame, nozzle at the top */
static const rect k_beam = { 160, 0, 32, 64 };      /* wide capsule: energy shots */

/* Glows are added to the screen; their faint dithered halo (a few levels
 * of red at the cell's edges) only shows as a square on dark backgrounds,
 * so those texels are dropped. Smoke and debris keep every texel. */
static int g_trim_dark;

/* How a weapon's shots look, by its type (the HUD name). Rifles fire a
 * round-fronted blob with a narrower tail; machine guns a thin streak.
 * The game picks these per weapon from tables not mapped yet (the part's
 * model_id); these are matched by eye until they are. */
enum { LOOK_STREAK, LOOK_BLOB, LOOK_ENERGY, LOOK_ROCKET };
typedef struct look {
    const char *type;
    uint8_t look, r, g, b;
    float width, length;
} look;
static const look k_looks[] = {
    { "RIFLE",            LOOK_BLOB,   200, 130, 255, 46, 80 },
    { "SNIPER RIFLE",     LOOK_BLOB,   210, 150, 255, 30, 90 },
    { "HAND GUN",         LOOK_BLOB,   210, 140, 255, 40, 60 },
    { "MACHINE GUN",      LOOK_STREAK, 255, 205, 120, 16, 0 },
    { "CHAIN GUN",        LOOK_STREAK, 255, 205, 120, 20, 0 },
    { "BAZOOKA",          LOOK_ROCKET, 255, 170,  90, 30, 70 },
    { "ROCKET",           LOOK_ROCKET, 255, 170,  90, 30, 70 },
    { "SMALL ROCKET",     LOOK_ROCKET, 255, 170,  90, 26, 60 },
    { "LARGE ROCKET",     LOOK_ROCKET, 255, 170,  90, 38, 90 },
    { "SPECIAL ROCKET",   LOOK_ROCKET, 255, 170,  90, 30, 70 },
    { "GRENADE LAUNCHER", LOOK_ROCKET, 255, 170,  90, 34, 60 },
};
static const look k_look_shell = { "", LOOK_STREAK, 255, 205, 120, 16, 0 };
static const look k_look_energy = { "", LOOK_ENERGY, 120, 190, 255, 26, 0 };

static const char (*g_types[ACR_GEN1_MAX_FIGHTERS])[24];
static int g_type_count[ACR_GEN1_MAX_FIGHTERS];

void fx_set_weapons(int fighter, const char (*types)[24], int count) {
    if (fighter < 0 || fighter >= ACR_GEN1_MAX_FIGHTERS) return;
    g_types[fighter] = types;
    g_type_count[fighter] = count;
}

static const look *look_of(int owner, int slot, int energy) {
    if (energy) return &k_look_energy;
    if (owner >= 0 && owner < ACR_GEN1_MAX_FIGHTERS && g_types[owner] && slot < g_type_count[owner])
        for (size_t i = 0; i < sizeof k_looks / sizeof k_looks[0]; ++i)
            if (!SDL_strcmp(k_looks[i].type, g_types[owner][slot])) return &k_looks[i];
    return &k_look_shell;
}

/* ---- the disc's own shot looks (fx_look, from acr-import) ---- */

static const fx_look *g_looks[ACR_GEN1_MAX_FIGHTERS];
static int g_look_count[ACR_GEN1_MAX_FIGHTERS];

void fx_set_looks(int fighter, const fx_look *looks, int count) {
    if (fighter < 0 || fighter >= ACR_GEN1_MAX_FIGHTERS) return;
    g_looks[fighter] = looks;
    g_look_count[fighter] = looks ? count : 0;
}

static const fx_look *g_eac_looks;
static int g_eac_look_count;
void fx_set_eac_looks(const fx_look *looks, int count) {
    g_eac_looks = looks;
    g_eac_look_count = looks ? count : 0;
}
/* An enemy AC's shot: its record weapon's look, else NULL. */
static const fx_look *eac_look(const acr_gen1_battle *b, const acr_gen1_shot *s) {
    if (!s->eac || !g_eac_looks || !b->eac || s->owner < ACR_GEN1_MAX_FIGHTERS) return NULL;
    const acr_gen1_unit *u = &b->unit[s->owner - ACR_GEN1_MAX_FIGHTERS];
    if (!u->eac) return NULL;
    const int i = (int)(u->eac - b->eac) * 3 + s->weapon;
    if (i < 0 || i >= g_eac_look_count) return NULL;
    const fx_look *l = &g_eac_looks[i];
    return l->family >= 0 || l->hit_flash ? l : NULL;
}

/* The weapon's look when the import has one (any family, or a hit flash
 * word: missiles have only that), else NULL. */
static const fx_look *disc_look(int owner, int slot) {
    if (owner < 0 || owner >= ACR_GEN1_MAX_FIGHTERS || !g_looks[owner] || slot < 0 || slot >= g_look_count[owner]) return NULL;
    const fx_look *l = &g_looks[owner][slot];
    return l->family >= 0 || l->hit_flash ? l : NULL;
}

/* Blade waves' looks (VS 0x8007EB48 -> C spawner 0x8008E664): records 7
 * (LS-2001, LS-200G, LS-3303), 11 (LS-1000W) and 6 (MOONLIGHT), all model
 * 60 drawn rigid; built from shots.txt (light, flash and flare from "c v2"
 * lines; older lines give the model alone). */
static fx_look g_wave_look[3];
static uint8_t g_wave_ok[3];

/* Each blade's colour (MoA VS 0x80051DF4, 4 bytes a row, 128 = 1.0): the
 * blade wave call 0x8007EB48 puts the row in the wave's turn (+6) and the
 * C spawner 0x8008E664 copies it to the rigid model's colour (pool +0xD0),
 * which the C update 0x8008E1B0 lowers by 4 a tick (0x8008E190, not below
 * 0). Rows: 0 LS-2001, 1 LS-200G, 2 LS-3303 (all three waves), 3
 * LS-99-MOONLIGHT, 4 LS-1000W (5 is unused). Read 2026-12-03. */
static const uint8_t k_wave_rgb[5][3] = {
    { 128, 64, 128 }, { 64, 128, 64 }, { 128, 128, 64 }, { 64, 64, 128 }, { 128, 64, 64 },
};
/* A blade's row in k_wave_rgb by its name, -1 for none. */
static int blade_row(const char *name) {
    static const char *const ids[5] = { "LS-2001", "LS-200G", "LS-3303", "LS-99-MOONLIGHT", "LS-1000W" };
    if (!name) return -1;
    for (int k = 0; k < 5; ++k) if (!SDL_strcmp(name, ids[k])) return k;
    return -1;
}
/* A blade wave's look by its C record (7; 11 LS-1000W; 6 MOONLIGHT), or
 * NULL before an import. */
static const fx_look *wave_look(const acr_gen1_shot *s) {
    const int w = s->wave_rec == 11 ? 1 : s->wave_rec == 6 ? 2 : 0;
    return g_wave_ok[w] ? &g_wave_look[w] : NULL;
}

/* PS1 colours: 128 is 1.0, so a vertex colour is twice the byte, capped. */
static uint8_t ps1(uint8_t c) { return (uint8_t)(c >= 128 ? 255 : c * 2); }

/* The effect atlas (VS 0x80091A28), as acr-import wrote it to
 * fx/sprites.txt: each sprite's picture, rectangle and colour. */
#define FX_ATLAS 297
#define FX_TEXC 48
typedef struct { uint8_t ok, tex; float u, v, w, h; uint8_t r, g, b; } atlas_ent;
static atlas_ent g_atlas[FX_ATLAS];
static struct { char file[24]; uint32_t tex; int w, h; } g_tc[FX_TEXC];
static int g_ntc;
static int g_atlas_ok;

static uint32_t load_png(const char *path, int *w, int *h);
/* The explosion spheres (below, before fx_draw). */
static int g_dome_tris;
static void dome_load(const char *dir);
static void domes_reset(void);
static void domes_watch(const acr_gen1_battle *b);
static void domes_age(float dt);
/* Missiles' and model shots' models (below, before fx_draw). */
static void shots_load(const char *dir);
static int  missile_flare(const acr_gen1_shot *s, uint16_t *sprite, uint16_t *size);
static int  missile_burning(const acr_gen1_shot *s);
static uint32_t atlas_tex(int sprite);


/* A picture's slot, loaded once. `solid`: every texel kept (the solid
 * faces of a missile's or shot's model), kept apart from the same picture
 * loaded for glows. */
static int tex_slot_ex(const char *dir, const char *file, int solid) {
    char key[24];
    SDL_snprintf(key, sizeof key, "%s%s", file, solid ? "*" : "");
    for (int i = 0; i < g_ntc; ++i) if (!SDL_strcmp(g_tc[i].file, key)) return i;
    if (g_ntc >= FX_TEXC) return -1;
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/fx/%s", dir, file);
    /* smoke and debris keep every texel; the glows drop their dark halo */
    g_trim_dark = !solid && !(SDL_strstr(file, "fx-12") || SDL_strstr(file, "fx-05") || SDL_strstr(file, "fx-29"));
    int w = 1, h = 1;
    const uint32_t t = load_png(path, &w, &h);
    if (!t) return -1;
    SDL_strlcpy(g_tc[g_ntc].file, key, sizeof g_tc[g_ntc].file);
    g_tc[g_ntc].tex = t; g_tc[g_ntc].w = w; g_tc[g_ntc].h = h;
    return g_ntc++;
}
static int tex_slot(const char *dir, const char *file) { return tex_slot_ex(dir, file, 0); }

static void atlas_load(const char *dir) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/fx/sprites.txt", dir);
    size_t size = 0;
    char *txt = SDL_LoadFile(path, &size);
    if (!txt) return;
    for (char *line = txt; line && *line;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        unsigned i, u, v, w, h, r, g, b;
        char file[24];
        if (line[0] != '#' && SDL_sscanf(line, "%u %23s %u %u %u %u %u %u %u", &i, file, &u, &v, &w, &h, &r, &g, &b) == 9 && i < FX_ATLAS) {
            const int t = tex_slot(dir, file);
            if (t >= 0) {
                atlas_ent *a = &g_atlas[i];
                a->ok = 1; a->tex = (uint8_t)t;
                a->u = (float)u; a->v = (float)v; a->w = (float)w; a->h = (float)h;
                a->r = (uint8_t)r; a->g = (uint8_t)g; a->b = (uint8_t)b;
                g_atlas_ok = 1;
            }
        }
        line = next;
    }
    SDL_free(txt);
}

static uint32_t load_png(const char *path, int *w, int *h) {
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return 0;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return 0;
    uint32_t tex = 0;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        if (img.indexed) for (int i = 0; i < img.w * img.h; ++i) SDL_memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        else SDL_memcpy(rgba, img.pixels, (size_t)img.w * img.h * 4);
        if (g_trim_dark)
            for (int i = 0; i < img.w * img.h; ++i) {
                const uint8_t *c = rgba + 4 * i;
                const int m = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
                if (m < 72) rgba[4 * i + 3] = 0;
            }
        tex = acr_render_texture(rgba, img.w, img.h, 1);
        *w = img.w;
        *h = img.h;
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return tex;
}

/* SH_PUFF: white, opaque in the middle and fading to nothing at the
 * edge, a little lumpy. The disc's smoke picture (fx-12) is a tall band
 * meant for columns, and its squares show when it is used as a puff. */
static uint32_t puff_texture(int *w, int *h) {
    enum { N = 64 };
    static uint8_t rgba[N * N * 4];
    uint32_t seed = 0x1234567u;
    float bump[8];
    for (int i = 0; i < 8; ++i) { seed = seed * 1664525u + 1013904223u; bump[i] = (float)(seed >> 8) / 16777216.0f; }
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float dx = (x + 0.5f) / (N * 0.5f) - 1.0f, dy = (y + 0.5f) / (N * 0.5f) - 1.0f;
            const float a = atan2f(dy, dx), d = sqrtf(dx * dx + dy * dy);
            const float edge = 0.82f + 0.12f * (bump[(int)((a + 3.1416f) / 6.2832f * 8.0f) & 7] - 0.5f) * 2.0f * 0.5f
                               + 0.05f * sinf(a * 5.0f + bump[0] * 6.0f);
            float k = 1.0f - d / edge;
            k = k <= 0 ? 0 : k > 1 ? 1 : k;
            k = k * k * (3.0f - 2.0f * k);
            uint8_t *c = rgba + 4 * (y * N + x);
            c[0] = c[1] = c[2] = (uint8_t)(225 + 30 * k);
            c[3] = (uint8_t)(255 * k);
        }
    *w = *h = N;
    return acr_render_texture(rgba, N, N, 0);
}

int fx_load(const char *import_dir) {
    int found = 1;
    for (int i = 0; i < SH_COUNT; ++i) {
        if (g_tex[i]) continue;
        if (k_sheet_file[i] == 255) { g_tex[i] = puff_texture(&g_tex_w[i], &g_tex_h[i]); continue; }
        char path[1024];
        SDL_snprintf(path, sizeof path, "%s/fx/fx-%02u.png", import_dir, (unsigned)k_sheet_file[i]);
        g_trim_dark = i != SH_DEBRIS && i != SH_SMOKE;
        g_tex[i] = load_png(path, &g_tex_w[i], &g_tex_h[i]);
        if (!g_tex[i]) { g_tex_w[i] = g_tex_h[i] = 1; found = 0; }
    }
    if (!g_atlas_ok) atlas_load(import_dir);
    if (!g_dome_tris) dome_load(import_dir);
    shots_load(import_dir);
#if ACR_GEN2
    fx_gen2_load(import_dir);   /* [Gen2] AC2's effects, when AC2 is imported */
#endif
    return found;
}

/* ---- effects in flight ---- */

enum { B_ADD, B_SEMI };

typedef struct part {
    uint8_t on, sheet, frames, blend, ground;   /* ground: the picture stands on p (fire) */
    uint8_t r, g, b, a;
    float p[3], v[3];
    float age, life;      /* age < 0: waiting to start */
    float s0, s1;         /* size at the start and the end */
    float loop_ms;        /* > 0: frames cycle this fast instead of playing once */
    float spin;           /* turn of the picture (smoke, fireballs) */
    float rise;           /* units a ms upward (smoke) */
    float grav;           /* units a ms, a ms, downward (water drops, skid sparks) */
    uint16_t atlas_first; /* atlas parts (sheet SH_COUNT): their frames are */
    uint8_t  atlas_count; /* atlas sprites first .. first + count - 1 */
    uint8_t  follow;      /* > 0: rides along with fighter follow - 1 (its death blast) */
    uint8_t  hold;        /* shown whole for its life, no fade (a one-tick billboard) */
} part;

#define FX_PARTS 1536   /* missiles' white trails are many small dots */
static part g_part[FX_PARTS];
static int g_next;

static struct {
    uint8_t on, missile, energy, owner;
    const look *look;
    int32_t travelled, range, speed;
    uint16_t age;
    float p[3], step[3];       /* where it is, and how far it goes a step */
    float trail[3];            /* where the missile's last smoke puff went */
    const fx_look *fl;         /* the disc's look for it (NULL: by type) */
    float tick_speed;          /* world units a Gen 1 tick (streak length = trail x this) */
    float dir[3];              /* the way it flies */
    float glow_ms;             /* B shots: time since the last trailing glow */
    uint8_t wave;              /* a blade wave (20 chips on a hit) */
    uint8_t wave_rgb[3];       /* its blade's colour (k_wave_rgb), 128 = 1.0 */
    uint8_t wave_rec;          /* its C record (6: MOONLIGHT, sparks and a smoke trail) */
    uint32_t serial;           /* the shot's serial when last seen */
    int16_t ribbon;            /* its last exhaust segment (-1: none) */
    uint8_t g2;                /* [Gen2] a Gen 2 AC's shot: drawn with AC2's effects (fx_gen2.c) */
    uint8_t g2m;               /* [Gen2] a Gen 2 AC's missile: AC2's own body (its shot record's model),
                                * Gen 1's exhaust and blast kept (AC2's not traced yet) */
    fx_gen2_weapon g2w;
} g_seen[ACR_GEN1_MAX_SHOTS];

/* [Gen2] Whether shot slot k is drawn by fx_gen2.c instead of the Gen 1 looks. */
static int g2_shot(int k) { return ACR_GEN2 && g_seen[k].on && g_seen[k].g2; }
/* [Gen2] Whether shot slot k is a missile whose body fx_gen2.c draws. */
static int g2_missile(int k) { return ACR_GEN2 && g_seen[k].on && g_seen[k].g2m; }
static int g_seen_primed;      /* serials learnt since fx_reset */

/* Missiles' exhaust ribbon (MoA missile update 0x8008907C -> 0x80088E4C ->
 * segment spawner 0x8008B4BC, update 0x80089F6C; read 2026-12-02): every
 * other tick the motor burns, a segment from the last one's spot to the
 * missile, drawn with sprite 34 (the smoke cloud, flight +4), `size` wide
 * (flight +6: 30 for the small missiles, 60 middle, 80 large), added onto the
 * picture in grey 0x50 that loses 4 a tick (flight +0x18 / +0x1C), so it
 * fades out over 20 ticks. Both ends drift backward every tick: the head
 * (the missile's spot when laid) by the missile's step that tick, negated
 * (the collision sweep 0x80088BF8 leaves the step in the vector 0x80088E4C
 * negates), the tail (the last segment's head, one drift on) by that
 * segment's drift, so the trail streams out behind the missile. */
#define FX_RIBBONS 768
#define RIBBON_SPRITE 34
static struct { uint8_t on; uint32_t serial; float a[3], b[3], va[3], vb[3], age, width; } g_ribbon[FX_RIBBONS];
static int g_ribbon_next;
static float ribbon_width(int kind) {
    /* flight table 0x80093114, +6 of each 40-byte row */
    static const uint8_t w[13] = { 30, 60, 80, 60, 80, 80, 0, 0, 80, 30, 60, 30, 60 };
    return kind >= 0 && kind < 13 && w[kind] ? (float)w[kind] : 30.0f;
}
/* A segment from `a` (or the shot's last segment's head, one drift on) to
 * the missile at `b`, its head drifting by -step a tick. Returns its slot. */
static int ribbon_add(int last, uint32_t serial, const float a[3], const float b[3], const float step[3], float width) {
    float t[3], vt[3] = { 0, 0, 0 };
    memcpy(t, a, sizeof t);
    if (last >= 0 && last < FX_RIBBONS && g_ribbon[last].on && g_ribbon[last].serial == serial) {
        for (int c = 0; c < 3; ++c) { vt[c] = g_ribbon[last].vb[c]; t[c] = g_ribbon[last].b[c] + vt[c]; }
    }
    for (int n = 0; n < FX_RIBBONS; ++n) {
        const int i = (g_ribbon_next + n) % FX_RIBBONS;
        if (g_ribbon[i].on) continue;
        g_ribbon[i].on = 1;
        g_ribbon[i].serial = serial;
        memcpy(g_ribbon[i].a, t, sizeof t);
        memcpy(g_ribbon[i].b, b, sizeof g_ribbon[i].b);
        memcpy(g_ribbon[i].va, vt, sizeof vt);
        for (int c = 0; c < 3; ++c) g_ribbon[i].vb[c] = -step[c];
        g_ribbon[i].age = 0;
        g_ribbon[i].width = width;
        g_ribbon_next = (i + 1) % FX_RIBBONS;
        return i;
    }
    return -1;
}
static void ribbons_age(float dt) {
    const float k = dt / (1000.0f / 22.0f);   /* ticks this frame */
    for (int i = 0; i < FX_RIBBONS; ++i) {
        if (!g_ribbon[i].on) continue;
        if ((g_ribbon[i].age += dt) >= 20.0f * (1000.0f / 22.0f)) { g_ribbon[i].on = 0; continue; }
        for (int c = 0; c < 3; ++c) { g_ribbon[i].a[c] += g_ribbon[i].va[c] * k; g_ribbon[i].b[c] += g_ribbon[i].vb[c] * k; }
    }
}

/* Debris chips (PP 0x80083BE0 -> spawner 0x80083874; ACG1PLUS
 * mapping/weapon-effects.md 7): a hit cuts `count` small triangles off
 * the AC it hits, in its own paint; each starts at the hit point (within
 * the word's spread), flies off with a random push (sideways +-25, up
 * 15-35 a tick) and spin, and lives `life` to 1.25 x `life` ticks. The
 * game takes a random triangle of the target's model; here a random
 * triangle 12-30 across in one of its paint colours. The fall (3 a tick
 * more each tick) is a guess. */
#define FX_CHIPS 256
static struct {
    uint8_t on, rgb[3];
    float p[3], v[3], tri[3][3], axis[3], ang, spin, age, life;
} g_chip[FX_CHIPS];
static int g_chip_next;
static uint8_t g_chip_rgb[ACR_GEN1_MAX_FIGHTERS][4][3];
static int g_chip_n[ACR_GEN1_MAX_FIGHTERS];

void fx_set_chip_colours(int fighter, const uint8_t rgb[][3], int n) {
    if (fighter < 0 || fighter >= ACR_GEN1_MAX_FIGHTERS) return;
    if (n > 4) n = 4;
    g_chip_n[fighter] = n < 0 ? 0 : n;
    for (int i = 0; i < g_chip_n[fighter]; ++i) memcpy(g_chip_rgb[fighter][i], rgb[i], 3);
}

/* A streak whose shot has ended: its head stays where it stopped and the
 * tail catches up (A update 0x80088674, the life < 2 branch: the tail keeps
 * moving for the steps it waited). */
#define FX_GHOSTS 64
static struct {
    uint8_t on, rgb[3];
    uint16_t sprite;
    float head[3], dir[3], len, shrink, width;   /* shrink: units a ms */
} g_ghost[FX_GHOSTS];
static int32_t g_ap[ACR_GEN1_MAX_FIGHTERS];
static uint8_t g_bhit[ACR_GEN1_MAX_FIGHTERS];   /* last blade_hit_seq seen */
/* The missile interceptor's red line (VS 0x80082C80 / 0x80082D74 ->
 * 0x8008A7C0): a line from the interceptor to the missile it brings down, or
 * 5,000 long toward it on a miss, colour FA3200, shown for its tick only. */
#define FX_ILINES 16
static struct { uint8_t on; float a[3], b[3], ms; } g_iline[FX_ILINES];
static uint8_t g_iseq[ACR_GEN1_MAX_FIGHTERS];
static int g_iseq_ok;
static int g_ap_ok;
static fx_rig g_rig[ACR_GEN1_MAX_FIGHTERS];
static uint8_t g_rig_ok[ACR_GEN1_MAX_FIGHTERS];
static uint8_t g_boosting[ACR_GEN1_MAX_FIGHTERS];
static uint8_t g_ext_flame[ACR_GEN1_MAX_FIGHTERS];   /* [Gen2] fx_set_ext_flame */
void fx_set_ext_flame(int fighter, int kind) {
    if (fighter >= 0 && fighter < ACR_GEN1_MAX_FIGHTERS) g_ext_flame[fighter] = (uint8_t)kind;
}
/* HEAT HAZE: how hot the air behind each AC's booster is (0..1): up over
 * 0.15 s as it lights, down over 0.5 s once it stops. */
static float g_heat[ACR_GEN1_MAX_FIGHTERS];
/* HEAT HAZE at the barrels: hot air left where an energy weapon fired,
 * riding along with the AC that fired it (offset from its feet). */
#define FX_HEAT_PUFFS 16
static struct { uint8_t on; uint8_t owner; float off[3], age, seed; } g_heat_puff[FX_HEAT_PUFFS];
static float g_boost_ms[ACR_GEN1_MAX_FIGHTERS];   /* how long the boost has burned (ignition flare) */
/* The blade's slash trail: the beam's last few spots, newest first. */
#define FX_TRAIL 10
static struct { int n; float t[FX_TRAIL]; float base[FX_TRAIL][3], end[FX_TRAIL][3]; } g_trail[ACR_GEN1_MAX_FIGHTERS];
/* CONTRAILS: per fighter, the floor it last stood on, each nozzle's last puff (contrail). */
#define CON_PTS 40
static struct {
    float ground;                 /* the floor it last stood on */
    int on_ms;                    /* how long the line has been laid (fade in) */
    int n[4];                     /* per nozzle: points, newest first */
    float p[4][CON_PTS][3], age[4][CON_PTS];
    uint8_t cut[4][CON_PTS];      /* 1: no line from this point to the older one */
} g_con[ACR_GEN1_MAX_FIGHTERS];
/* LANDING DUST / BOOST DUST: per fighter, in the air last frame, and the
 * time toward the next dust puff and skid spark. */
static struct {
    uint8_t ok, was_air;
    float dust_ms, skid_ms;
    float walked;                 /* WATER SPLASHES: units walked in water since the last step */
    uint8_t foot;                 /* which foot splashes next */
    float smoke_ms;               /* DAMAGE SMOKE: time toward the next puff */
} g_ground[ACR_GEN1_MAX_FIGHTERS];
static int g_dmg_smoke, g_splashes;
void fx_set_damage_smoke(int on) { g_dmg_smoke = on; }
void fx_set_water_splashes(int on) { g_splashes = on; }
static uint8_t g_unit_down[ACR_GEN1_MAX_UNITS];   /* each unit's down counter last seen */
static uint64_t g_last_ns;
/* Parts spawned while this is set (fighter + 1) move with that AC, so its
 * death blast and fire stay on the wreck as it falls (user, 2026-11-30:
 * they were left hanging where the AC was destroyed). */
static uint8_t g_follow;
static float g_feet_was[ACR_GEN1_MAX_FIGHTERS][3];
static uint8_t g_feet_ok[ACR_GEN1_MAX_FIGHTERS];
static float g_now_ms;          /* a running clock for flicker */
static uint32_t g_rng = 0x9E3779B9u;

static float rnd(void) {          /* 0..1, presentation only (not the fight's) */
    g_rng ^= g_rng << 13; g_rng ^= g_rng >> 17; g_rng ^= g_rng << 5;
    return (float)(g_rng >> 8) / 16777216.0f;
}

static part *spawn(int sheet, int frames, int blend, const float p[3], float life, float s0, float s1,
                   uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    part *q = NULL;
    for (int i = 0; i < FX_PARTS && !q; ++i) {
        part *c = &g_part[(g_next + i) % FX_PARTS];
        if (!c->on) { q = c; g_next = (g_next + i + 1) % FX_PARTS; }
    }
    if (!q) { q = &g_part[g_next]; g_next = (g_next + 1) % FX_PARTS; }   /* full: reuse the oldest slot */
    memset(q, 0, sizeof *q);
    q->on = 1; q->sheet = (uint8_t)sheet; q->frames = (uint8_t)frames; q->blend = (uint8_t)blend;
    memcpy(q->p, p, sizeof q->p);
    q->life = life; q->s0 = s0; q->s1 = s1;
    q->r = r; q->g = g; q->b = b; q->a = a;
    q->follow = g_follow;
    return q;
}

void fx_set_rig(int fighter, const fx_rig *rig) {
    if (fighter < 0 || fighter >= ACR_GEN1_MAX_FIGHTERS || !rig) return;
    g_rig[fighter] = *rig;
    g_rig_ok[fighter] = 1;
}

static struct { int lit, out, have, at; float lat; } g_slash[ACR_GEN1_MAX_FIGHTERS];

static void more_reset(void);
void fx_reset(void) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) { g_slash[k].lit = g_slash[k].out = -1; g_slash[k].have = 0; }
    memset(g_part, 0, sizeof g_part);
    memset(g_chip, 0, sizeof g_chip);
    memset(g_boosting, 0, sizeof g_boosting);
    memset(g_heat, 0, sizeof g_heat);
    memset(g_heat_puff, 0, sizeof g_heat_puff);
    memset(g_trail, 0, sizeof g_trail);
    memset(g_con, 0, sizeof g_con);
    memset(g_ground, 0, sizeof g_ground);
    memset(g_ribbon, 0, sizeof g_ribbon);
    memset(g_iline, 0, sizeof g_iline);
    g_iseq_ok = 0;
    memset(g_rig_ok, 0, sizeof g_rig_ok);
    memset(g_feet_ok, 0, sizeof g_feet_ok);
    memset(g_seen, 0, sizeof g_seen);
    g_seen_primed = 0;
    domes_reset();
#if ACR_GEN2
    fx_gen2_reset();
#endif
    memset(g_ghost, 0, sizeof g_ghost);
    memset(g_unit_down, 0, sizeof g_unit_down);
    g_ap_ok = 0;
    more_reset();
}

/* ---- MORE EFFECTS (2026-12-17; docs/GRAPHICS.md "MORE FIGHT EFFECTS") ----
 * Owner: "give users more eye candy all around ... make looking at things
 * feel interesting". Not on the disc: our own, on with GRAPHICS > VISUALS
 * (UPGRADED), all off with ORIGINAL. Looks only, like everything here.
 *  - embers thrown out of every fireball, arcing and falling;
 *  - sparks bouncing back off an AC or a wall where a solid round lands
 *    (blue motes for energy), and a puff of grit off the wall;
 *  - a wisp of gun smoke at the barrel of solid-round weapons;
 *  - an AC's end: a shock ring racing out over the ground, its plating
 *    thrown clear, dust kicked up, then the wreck burns (flames, black
 *    smoke, embers) for a while and smoulders after;
 *  - a destroyed mission unit throws grey wreckage and leaves dark smoke.
 * Scorch marks and shell casings stay out (owner skipped both, 2026-12-07). */
static int g_more;
void fx_set_more(int on) { g_more = on; }

static void chips_sized(int target, const float p[3], uint32_t word, float scale);
static void landing_fx(const float feet[3], float hard, int water, float surface);
static int in_water(const acr_gen1_battle *b, int k, float *surface);

/* A glowing speck thrown from p: `out` sideways and `up` upward (units a
 * ms, each scattered), falling back; `delay` ms before it shows. */
static void ember(const float p[3], float out, float up, float size, float life, float delay,
                  uint8_t r, uint8_t g, uint8_t b) {
    const float a = rnd() * 6.283f, sp = out * (0.25f + rnd() * 0.75f);
    part *e = spawn(SH_GLOW, 1, B_ADD, p, life * (0.6f + rnd() * 0.6f), size, size * 0.3f, r, g, b, 255);
    e->v[0] = cosf(a) * sp; e->v[1] = up * (0.3f + rnd() * 0.9f); e->v[2] = sinf(a) * sp;
    e->grav = 0.0014f;
    e->age = -delay;
}
static void embers(const float p[3], int n, float scale, float delay) {
    for (int i = 0; i < n; ++i)
        ember(p, 0.30f * scale, 0.55f * scale, (14.0f + rnd() * 10.0f) * (0.7f + 0.3f * scale), 900.0f, delay,
              255, (uint8_t)(150 + rnd() * 70), (uint8_t)(50 + rnd() * 40));
}

/* Where a round lands (an AC or a wall): what flies back off it. `dir`
 * the way the shot flew (may be zero). */
static void more_hit(const float p[3], const float dir[3], int energy, int blast, int wall) {
    if (!g_more) return;
    if (blast) { embers(p, 4, 1.0f, 0); return; }
    const int n = energy ? 3 : (wall ? 4 : 5);
    for (int i = 0; i < n; ++i) {
        part *e = spawn(SH_GLOW, 1, B_ADD, p, energy ? 320.0f + rnd() * 200.0f : 260.0f + rnd() * 260.0f,
                        energy ? 16.0f : 11.0f, energy ? 3.0f : 4.0f,
                        energy ? 150 : 255, energy ? 205 : (uint8_t)(205 + rnd() * 40), energy ? 255 : (uint8_t)(120 + rnd() * 60), 255);
        const float a = rnd() * 6.283f, sp = 0.10f + rnd() * 0.22f;
        e->v[0] = cosf(a) * sp - dir[0] * 0.18f;
        e->v[1] = (energy ? 0.05f : 0.12f) + rnd() * 0.25f - dir[1] * 0.10f;
        e->v[2] = sinf(a) * sp - dir[2] * 0.18f;
        e->grav = energy ? 0.0003f : 0.0016f;
    }
    if (wall && !energy) {   /* grit knocked off the wall */
        const float v[3] = { -dir[0] * 0.05f, 0.02f, -dir[2] * 0.05f };
        part *d = spawn(SH_PUFF, 1, B_SEMI, p, 520, 18, 85, 150, 144, 132, 120);
        d->spin = rnd() * 6.283f; d->rise = 0.02f;
        memcpy(d->v, v, sizeof d->v);
    }
}

/* Shock rings: flat on the ground, racing outward and fading. */
#define FX_RINGS 8
static struct { uint8_t on; float p[3], age, life, r0, r1; uint8_t rgb[3]; } g_ring[FX_RINGS];
static void ring_add(const float p[3], float r0, float r1, float life, uint8_t r, uint8_t g, uint8_t b) {
    int i = 0;
    for (int t = 0; t < FX_RINGS; ++t) {
        if (!g_ring[t].on) { i = t; break; }
        if (g_ring[t].age / g_ring[t].life > g_ring[i].age / g_ring[i].life) i = t;   /* full: the most faded goes */
    }
    g_ring[i].on = 1;
    memcpy(g_ring[i].p, p, sizeof g_ring[i].p);
    g_ring[i].age = 0; g_ring[i].life = life; g_ring[i].r0 = r0; g_ring[i].r1 = r1;
    g_ring[i].rgb[0] = r; g_ring[i].rgb[1] = g; g_ring[i].rgb[2] = b;
}
static uint32_t ring_tex(void) {
    static uint32_t tex;
    if (tex) return tex;
    enum { N = 64 };
    static uint8_t px[N * N * 4];
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float dx = (x + 0.5f - N * 0.5f) / (N * 0.5f), dy = (y + 0.5f - N * 0.5f) / (N * 0.5f);
            const float d = sqrtf(dx * dx + dy * dy);
            /* a bright rim at 0.86 of the radius, a soft glow inside it */
            float rim = 1.0f - fabsf(d - 0.86f) / 0.12f;
            rim = rim < 0 ? 0 : rim * rim;
            float in = d < 0.86f ? d / 0.86f : 0.0f;
            in = in * in * 0.22f;
            float a = rim + in;
            if (a > 1) a = 1;
            uint8_t *o = &px[(y * N + x) * 4];
            o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)(255.0f * a);
        }
    tex = acr_render_texture(px, N, N, 0);
    return tex;
}

/* Burning wrecks: ms since each AC went down (< 0: standing). */
#define PYRE_BURN_MS 16000.0f
static float g_pyre_ms[ACR_GEN1_MAX_FIGHTERS];
static float g_pyre_fire[ACR_GEN1_MAX_FIGHTERS], g_pyre_smoke[ACR_GEN1_MAX_FIGHTERS], g_pyre_ember[ACR_GEN1_MAX_FIGHTERS];
static unsigned g_down_smoke;
/* One wreck's fire for this frame; `wrecks` how many are burning (the
 * more, the thinner each one's smoke: a 30-AC battle stays in budget). */
static void pyre(int k, const float feet[3], float dt, int wrecks) {
    g_pyre_ms[k] += dt;
    const float t = g_pyre_ms[k];
    if (t < 900.0f) return;                           /* the blasts first */
    const float thin = wrecks > 3 ? (float)wrecks / 3.0f : 1.0f;
    const int burning = t < PYRE_BURN_MS;
    const float left = burning ? 1.0f - t / PYRE_BURN_MS : 0.0f;   /* 1 .. 0 as it burns down */
    if (burning) {
        g_pyre_fire[k] += dt;
        const float every = 420.0f * thin;
        while (g_pyre_fire[k] >= every) {
            g_pyre_fire[k] -= every;
            const float low[3] = { feet[0] + (rnd() - 0.5f) * 110, feet[1], feet[2] + (rnd() - 0.5f) * 110 };
            part *f = spawn(SH_FIRE, 4, B_ADD, low, 950, 120 + 90 * left, 90 + 50 * left, 255, 255, 255, 255);
            f->loop_ms = 70; f->ground = 1;
            if (rnd() < 0.6f) {                       /* and one licking out of the body */
                const float q[3] = { feet[0] + (rnd() - 0.5f) * 60, feet[1] + 70 + rnd() * 90, feet[2] + (rnd() - 0.5f) * 60 };
                part *h = spawn(SH_FIRE, 4, B_ADD, q, 700, 70 + 50 * left, 50, 255, 255, 255, 230);
                h->loop_ms = 60; h->ground = 1; h->rise = 0.03f;
            }
        }
        g_pyre_ember[k] += dt;
        const float eevery = (260.0f + 500.0f * (1.0f - left)) * thin;
        while (g_pyre_ember[k] >= eevery) {
            g_pyre_ember[k] -= eevery;
            const float q[3] = { feet[0] + (rnd() - 0.5f) * 70, feet[1] + 60 + rnd() * 110, feet[2] + (rnd() - 0.5f) * 70 };
            ember(q, 0.10f, 0.50f, 12.0f + rnd() * 8.0f, 1300.0f, 0, 255, (uint8_t)(150 + rnd() * 70), 60);
        }
    }
    if (!burning && ((g_down_smoke >> k) & 1u)) return;   /* a downed squad AC already smoulders (damage_smoke) */
    g_pyre_smoke[k] += dt;
    const float every = (burning ? 130.0f + 90.0f * (1.0f - left) : 380.0f) * thin;
    while (g_pyre_smoke[k] >= every) {
        g_pyre_smoke[k] -= every;
        const float q[3] = { feet[0] + (rnd() - 0.5f) * 60, feet[1] + 120 + rnd() * 80, feet[2] + (rnd() - 0.5f) * 60 };
        const uint8_t grey = (uint8_t)(burning ? 28 + 18 * (1.0f - left) : 70);
        part *m = spawn(SH_PUFF, 1, B_SEMI, q, burning ? 2600 : 1900, 60, burning ? 260 + 60 * left : 170, grey, (uint8_t)(grey - 3),
                        (uint8_t)(grey - 6), (uint8_t)(burning ? 215 : 130));
        m->spin = rnd() * 6.283f; m->rise = burning ? 0.12f : 0.07f;
        m->v[0] = 0.012f; m->v[2] = 0.006f;           /* a little wind: the column leans */
    }
}

static void more_reset(void) {
    memset(g_ring, 0, sizeof g_ring);
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) g_pyre_ms[k] = -1.0f;
    memset(g_pyre_fire, 0, sizeof g_pyre_fire);
    memset(g_pyre_smoke, 0, sizeof g_pyre_smoke);
    memset(g_pyre_ember, 0, sizeof g_pyre_ember);
}

/* What an AC's end adds to the disc's chain of blasts. */
static void ac_blast_more(const acr_gen1_battle *b, int k, const float feet[3]) {
    if (!g_more) return;
    const float c[3] = { feet[0], feet[1] + 110, feet[2] };
    /* The floor under it: the ring and the dust belong there, not in the
     * air under an AC shot down in flight (none when it is high up). */
    float ground = feet[1];
    int32_t fy;
    if (b->stage) {
        if (acr_gen1_stage_floor(b->stage, (int32_t)feet[0], (int32_t)feet[2], (int32_t)-feet[1] - 8, &fy)) ground = (float)-fy;
        else ground = feet[1] - 1e6f;
    }
    const float high = feet[1] - ground;
    if (high < 700.0f) {
        const float low[3] = { feet[0], ground + 8, feet[2] };
        ring_add(low, 60, 1100, 620, 255, 215, 160);
        ring_add(low, 40, 620, 900, 255, 150, 80);
    }
    embers(c, 14, 1.7f, 0);
    embers(c, 12, 1.4f, 450);
    chips_sized(k, c, 24u << 18 | 34u << 10 | 120u, 1.3f);     /* its plating, in its own paint */
    chips_sized(-1, c, 14u << 18 | 30u << 10 | 100u, 1.1f);    /* and bare metal */
    float surface = 0;
    const int water = in_water(b, k, &surface);
    if (high < 120.0f || water) landing_fx(feet, 1.6f, water, surface);   /* dust kicked up (a splash in water) */
}

/* A mission unit destroyed: wreckage and dark smoke, sized to its body. */
static void unit_blast_more(const float c[3], float sz) {
    if (!g_more) return;
    const int n = sz < 1.0f ? 8 : sz < 2.0f ? 14 : 20;
    static const uint32_t k_spread = 80u;
    chips_sized(-1, c, (uint32_t)n << 18 | 28u << 10 | k_spread, 0.8f + 0.5f * sz);
    for (int i = 0; i < 3; ++i) {
        const float q[3] = { c[0] + (rnd() - 0.5f) * 60 * sz, c[1] + rnd() * 40 * sz, c[2] + (rnd() - 0.5f) * 60 * sz };
        part *m = spawn(SH_PUFF, 1, B_SEMI, q, 2200 + 500.0f * (float)i, 70 * sz, 230 * sz, 46, 43, 40, 200);
        m->age = -300.0f - 260.0f * (float)i; m->spin = rnd() * 6.283f; m->rise = 0.09f;
    }
    if (sz >= 1.5f) {
        const float low[3] = { c[0], c[1] - 60.0f * sz, c[2] };
        ring_add(low, 40, 420 * sz, 520, 255, 200, 140);
    }
}

/* ---- what each event looks like ---- */

static void muzzle(const float p[3], int energy, int missile) {
    if (missile) {
        spawn(SH_FLASH, 4, B_ADD, p, 120, 45, 90, 255, 200, 140, 255);
        part *s = spawn(SH_SMOKE, 1, B_SEMI, p, 700, 40, 110, 170, 170, 170, 120);
        s->spin = rnd() * 6.283f; s->rise = 0.04f;
    } else if (energy) {
        spawn(SH_GLOW, 1, B_ADD, p, 110, 80, 40, 140, 200, 255, 255);
    } else {
        part *f = spawn(SH_FLASH, 4, B_ADD, p, 70, 30, 45, 255, 225, 170, 255);
        f->spin = rnd() * 6.283f;
        if (g_more && rnd() < 0.4f) {   /* a wisp of gun smoke (not every round: machine guns) */
            part *w = spawn(SH_PUFF, 1, B_SEMI, p, 650, 14, 60, 175, 172, 165, 85);
            w->spin = rnd() * 6.283f; w->rise = 0.05f;
        }
    }
}

static void hit_ac(const float p[3], int energy) {
    if (energy) {
        spawn(SH_GLOW, 1, B_ADD, p, 200, 50, 150, 130, 190, 255, 255);
        spawn(SH_FLARE, 1, B_ADD, p, 140, 140, 90, 150, 190, 255, 200);
    } else {
        part *s = spawn(SH_SPARKS, 2, B_ADD, p, 120, 90, 110, 255, 235, 190, 255);
        s->spin = rnd() * 6.283f;
        spawn(SH_FLASH, 4, B_ADD, p, 90, 50, 80, 255, 220, 160, 255);
    }
}

static void hit_wall(const float p[3], int energy) {
    if (energy) {
        spawn(SH_GLOW, 1, B_ADD, p, 140, 30, 90, 130, 190, 255, 220);
        return;
    }
    part *s = spawn(SH_SPARKS, 2, B_ADD, p, 100, 50, 60, 255, 220, 160, 255);
    s->spin = rnd() * 6.283f;
    part *d = spawn(SH_SMOKE, 1, B_SEMI, p, 380, 20, 60, 150, 145, 135, 110);
    d->spin = rnd() * 6.283f; d->rise = 0.03f;
}

/* A fireball: grow, break up, thin out to smoke. `scale` 1 = a missile. */
static void explosion(const float p[3], float scale, float delay) {
    part *q = spawn(SH_BALL_GROW, 4, B_ADD, p, 110, 90 * scale, 150 * scale, 255, 255, 255, 255);
    q->age = -delay; q->spin = rnd() * 6.283f;
    q = spawn(SH_BALL_FADE, 4, B_ADD, p, 240, 160 * scale, 190 * scale, 255, 255, 255, 255);
    q->age = -delay - 100; q->spin = rnd() * 6.283f;
    q = spawn(SH_DEBRIS, 4, B_SEMI, p, 450, 170 * scale, 200 * scale, 255, 255, 255, 220);
    q->age = -delay - 260; q->spin = rnd() * 6.283f; q->rise = 0.02f;
    q = spawn(SH_SMOKE, 1, B_SEMI, p, 1100, 80 * scale, 220 * scale, 120, 115, 110, 100);
    q->age = -delay - 200; q->spin = rnd() * 6.283f; q->rise = 0.05f;
    if (g_more) embers(p, scale >= 1.5f ? 5 : 3, scale > 2.0f ? 2.0f : scale, delay + 40);
}

/* The impact flash word (VS 0x8008B60C; ACG1PLUS weapon-map.md section 3):
 * bits 0-2 the kind (7 none), 3-4 frames a tick, 17-26 the size. The kinds'
 * sprites (table 0x800930DC): fireball 8-19, hot glow 20-31, spark spray
 * 32-33, flames 42-49, blue / magenta / orange lens flare 37 / 38 / 36.
 * The size is taken as the sprite's width in world units (a guess: the
 * billboard draw's scale is not traced). The light colour (bits 10-12,
 * the stage's per-area light) and the hit sound are not drawn here.
 * 1 when a flash was made. */
static const struct { uint16_t first; uint8_t count; } k_flash_kind[7] = {
    { 8, 12 }, { 20, 12 }, { 32, 2 }, { 42, 8 }, { 37, 1 }, { 38, 1 }, { 36, 1 },
};
#define FX_TICK_MS (1000.0f / 22.0f)
static int flash_word(const float p[3], uint32_t w) {
    const unsigned kind = w & 7;
    if (kind == 7 || !g_atlas_ok) return 0;
    const unsigned step = ((w >> 3) & 3) ? ((w >> 3) & 3) : 1, size = (w >> 17) & 0x3FF;
    const unsigned first = k_flash_kind[kind].first, count = k_flash_kind[kind].count;
    if (!g_atlas[first].ok) return 0;
    float ticks = (float)count / (float)step;
    if (count == 1) { ticks = (float)((w >> 5) & 31); if (ticks < 4) ticks = 4; }   /* a flare: its length field */
    part *q = spawn(SH_COUNT, (int)count, B_ADD, p, ticks * FX_TICK_MS, (float)size, (float)size, 255, 255, 255, 255);
    q->atlas_first = (uint16_t)first;
    q->atlas_count = (uint8_t)count;
    q->spin = kind >= 4 ? 0.0f : rnd() * 6.283f;
    return 1;
}
/* B shots' spark burst (0x8008B7B8, instead of a flash word): the spark
 * spray, matched by eye. */
static int spark_burst(const float p[3]) {
    if (!g_atlas_ok || !g_atlas[32].ok) return 0;
    part *q = spawn(SH_COUNT, 2, B_ADD, p, 2 * FX_TICK_MS, 150, 170, 255, 255, 255, 255);
    q->atlas_first = 32;
    q->atlas_count = 2;
    q->spin = rnd() * 6.283f;
    return 1;
}
/* MOONLIGHT's wave ending on an AC or a surface (C update 0x8008E1B0,
 * record 6 only -> 0x8008F250 fifteen times): pool kind 6 billboards of
 * atlas sprite 282, size 80 growing 2 a tick, colour (48, 128, 128) losing
 * (2, 4, 4) a tick, 20 ticks, each flying its own random way: -32..31
 * across, 1..40 up a tick (update 0x8008F1A4: no gravity, no drag). */
static void wave_sparks(const float p[3]) {
    if (!g_atlas_ok || !g_atlas[282].ok) return;
    for (int n = 0; n < 15; ++n) {
        part *q = spawn(SH_COUNT, 1, B_ADD, p, 20 * FX_TICK_MS, 80, 120, ps1(48), ps1(128), ps1(128), 255);
        q->atlas_first = 282;
        q->atlas_count = 1;
        q->v[0] = (rnd() * 64.0f - 32.0f) / FX_TICK_MS;
        q->v[1] = (1.0f + rnd() * 39.0f) / FX_TICK_MS;   /* the game's -40..-1, y down */
        q->v[2] = (rnd() * 64.0f - 32.0f) / FX_TICK_MS;
    }
}
/* A model shot's or timed shell's end (ACG1PLUS mapping/weapon-effects.md
 * 2b, 3): explosion model 0 (15 ticks, the big one: WG-PB26, AW-DC/2, the
 * timed shells) or 5 (10 ticks: WG-B2180, WR-L24, AW-XC5500, WC-01QL) as
 * a growing fireball; a timed shell bursts into three of them three ticks
 * apart; without a model, the white flare. Sizes matched to the records'
 * growth by eye. */
static void model_blast(int k, const float p[3]) {
    const fx_look *l = g_seen[k].fl;
    if (!l || l->family != FX_FAM_MODEL) return;
    if (g_dome_tris && (l->timed || l->blast == 0 || l->blast == 5 || l->blast == 17)) return;   /* the fight's blast draws the sphere */
    if (l->timed) {
        for (int n = 0; n < 3; ++n) explosion(p, 1.9f, n * 3 * FX_TICK_MS);
        return;
    }
    if (l->blast == 0) explosion(p, 1.9f, 0);
    else if (l->blast != 255) explosion(p, l->blast == 5 ? 1.4f : 1.2f, 0);
    else if (l->flare) spawn(SH_FLARE, 1, B_ADD, p, 4 * FX_TICK_MS, (float)l->flare * 0.25f, (float)l->flare * 0.4f, 255, 255, 255, 230);
}

/* A blade hit (PP 0x80083234 from the line test 0x80076738; ACG1PLUS
 * mapping/blade.md 6): a spark burst of 1 + 6 spark-spray flashes, size
 * 300, scattered around the hit point, with no light. The scatter (+-500
 * in the game's numbers) is drawn at a quarter of that: a guess. */
static void blade_sparks(const float p[3]) {
    if (!g_atlas_ok || !g_atlas[32].ok) { hit_ac(p, 1); return; }
    for (int n = 0; n < 7; ++n) {
        float q[3] = { p[0], p[1], p[2] };
        if (n) for (int c = 0; c < 3; ++c) q[c] += (rnd() - 0.5f) * 250.0f;
        part *s = spawn(SH_COUNT, 2, B_ADD, q, 2 * FX_TICK_MS, n ? 180 : 300, n ? 220 : 340, 255, 255, 255, 255);
        s->atlas_first = 32;
        s->atlas_count = 2;
        s->spin = rnd() * 6.283f;
        s->age = -(float)(n / 2) * FX_TICK_MS * 0.5f;
    }
}

static void chips_sized(int target, const float p[3], uint32_t word, float scale) {
    const int count = (int)((word >> 18) & 31);
    const float life = (float)((word >> 10) & 255), spread = (float)(word & 1023);
    for (int n = 0; n < count; ++n) {
        int i = -1;
        for (int t = 0; t < FX_CHIPS; ++t) {
            const int j = (g_chip_next + t) % FX_CHIPS;
            if (!g_chip[j].on) { i = j; break; }
        }
        if (i < 0) i = g_chip_next;                  /* full: the oldest goes */
        g_chip_next = (i + 1) % FX_CHIPS;
        g_chip[i].on = 1;
        for (int c = 0; c < 3; ++c) g_chip[i].p[c] = p[c] + (rnd() - 0.5f) * spread;
        g_chip[i].v[0] = (rnd() - 0.5f) * 50.0f / FX_TICK_MS;
        g_chip[i].v[2] = (rnd() - 0.5f) * 50.0f / FX_TICK_MS;
        g_chip[i].v[1] = (15.0f + rnd() * 20.0f) / FX_TICK_MS;
        const float size = (12.0f + rnd() * 18.0f) * scale;
        for (int v = 0; v < 3; ++v) {
            const float a = (float)v * 2.094f + (rnd() - 0.5f) * 1.2f, r = size * (0.4f + rnd() * 0.6f);
            g_chip[i].tri[v][0] = cosf(a) * r; g_chip[i].tri[v][1] = sinf(a) * r; g_chip[i].tri[v][2] = (rnd() - 0.5f) * size * 0.3f;
        }
        float ax[3] = { rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f };
        const float l = sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]);
        for (int c = 0; c < 3; ++c) g_chip[i].axis[c] = l > 1e-4f ? ax[c] / l : (c == 1);
        g_chip[i].ang = rnd() * 6.283f;
        g_chip[i].spin = (0.3f + rnd() * 0.5f) / FX_TICK_MS * (rnd() < 0.5f ? -1.0f : 1.0f);
        g_chip[i].age = 0;
        g_chip[i].life = (life + rnd() * life * 0.25f) * FX_TICK_MS;
        const int pn = target >= 0 && target < ACR_GEN1_MAX_FIGHTERS ? g_chip_n[target] : 0;
        static const uint8_t grey[3] = { 150, 150, 145 };
        const uint8_t *c = pn ? g_chip_rgb[target][(int)(rnd() * pn) % pn] : grey;
        memcpy(g_chip[i].rgb, c, 3);
    }
}

static void chips(int target, const float p[3], uint32_t word) { chips_sized(target, p, word, 1.0f); }

/* Hits whose weapon has no debris word on the disc (most guns) still knock
 * chips off: fewer and smaller the lighter the round, by the weapon's
 * attack (ACR addition, not from the disc: user, 2026-11-28). A rifle's
 * ~300 gives 3-4 chips at about half size; 1,000+ the full 8 at full size. */
static void small_chips(const acr_gen1_battle *b, int k, int target, const float p[3]) {
    const int owner = g_seen[k].owner;
    int atk = 0;
    if (owner < ACR_GEN1_MAX_FIGHTERS) {
        const acr_gen1_fighter *o = &b->f[owner];
        if (b->shot[k].weapon < o->weapons) atk = o->weapon[b->shot[k].weapon].attack;
    } else atk = b->shot[k].attack;
    float t = atk > 0 ? (float)atk / 1000.0f : 0.3f;
    if (t < 0.15f) t = 0.15f;
    if (t > 1.0f) t = 1.0f;
    const int n = 2 + (int)(t * 6.0f + 0.5f);
    chips_sized(target, p, (uint32_t)n << 18 | 14u << 10 | 30u, 0.35f + 0.65f * t);
}

static int disc_hit(int k, const float p[3]) {
    const fx_look *l = g_seen[k].fl;
    if (!l) return 0;
    if (l->hit_sparks) return spark_burst(p);
    return l->hit_flash ? flash_word(p, l->hit_flash) : 0;
}

/* A streak that ended: its tail catches up with where it stopped. */
static void ghost_add(int k, const float head[3]) {
    const fx_look *l = g_seen[k].fl;
    if (!l || (l->family != FX_FAM_STREAK && l->family != FX_FAM_ENERGY)) return;
    float len = (float)(l->trail ? l->trail : 1) * g_seen[k].tick_speed;
    if ((float)g_seen[k].travelled < len) len = (float)g_seen[k].travelled;
    if (len <= 1.0f) return;
    for (int i = 0; i < FX_GHOSTS; ++i) {
        if (g_ghost[i].on) continue;
        g_ghost[i].on = 1;
        memcpy(g_ghost[i].head, head, sizeof g_ghost[i].head);
        memcpy(g_ghost[i].dir, g_seen[k].dir, sizeof g_ghost[i].dir);
        g_ghost[i].len = len;
        g_ghost[i].shrink = g_seen[k].tick_speed / FX_TICK_MS;
        g_ghost[i].width = (float)l->width * 2.0f;
        g_ghost[i].sprite = l->sprite;
        for (int c = 0; c < 3; ++c) g_ghost[i].rgb[c] = ps1(l->tint[c]);
        return;
    }
}

/* An AC's AP reaching zero: a flare, a chain of blasts over its body, then
 * flames where it stands. */
static void ac_blast(const float feet[3]) {
    float c[3] = { feet[0], feet[1] + 110, feet[2] };
    spawn(SH_FLARE, 1, B_ADD, c, 380, 300, 700, 255, 230, 200, 255);
    for (int i = 0; i < 7; ++i) {
        const float a = rnd() * 6.283f, r = rnd() * 90;
        const float q[3] = { feet[0] + cosf(a) * r, feet[1] + 30 + rnd() * 180, feet[2] + sinf(a) * r };
        explosion(q, 1.6f + rnd() * 0.9f, i * 140.0f + rnd() * 80);
    }
    for (int i = 0; i < 2; ++i) {
        const float q[3] = { feet[0] + (rnd() - 0.5f) * 80, feet[1], feet[2] + (rnd() - 0.5f) * 80 };
        part *f = spawn(SH_FIRE, 4, B_ADD, q, 3200, 200, 160, 255, 255, 255, 255);
        f->age = -500 - i * 150.0f; f->loop_ms = 70; f->ground = 1;
    }
}


/* ---- boosting and the blade (matched by eye, like the rest) ---- */

/* Burning the booster this step: the button (or the modern toggle with a
 * direction, or a quick-boost burst) with energy to spend. */
static int boosting(const acr_gen1_fighter *f) {
    const acr_gen1_ac *ac = &f->ac;
    if (f->ap <= 0) return 0;
    if (ac->quick_ticks) return 1;
    if (ac->drained || ac->energy <= 0 || ac->state == ACR_GEN1_LANDING || f->used.crouch) return 0;
    return f->used.boost || (f->used.cruise && (f->used.move || f->used.strafe));
}

/* The rig as drawn, or a stand-in spot from the AC's place and facing. */
static void rig_of(const acr_gen1_battle *b, int k, fx_rig *r) {
    if (g_rig_ok[k]) { *r = g_rig[k]; return; }
    const acr_gen1_ac *ac = &b->f[k].ac;
    const float yaw = (float)ac->syaw * (6.2831853f / 4096.0f), fx = sinf(yaw), fz = cosf(yaw);
    const float rx = cosf(yaw), rz = -sinf(yaw);
    const float x = (float)ac->sx / 64.0f, y = -(float)ac->sy / 64.0f, z = (float)ac->sz / 64.0f;
    memset(r, 0, sizeof *r);
    r->nozzles = 1;
    r->nozzle[0][0] = x - fx * 45; r->nozzle[0][1] = y + 140; r->nozzle[0][2] = z - fz * 45;
    r->back[0] = -fx; r->back[2] = -fz;
    r->blade_ok = 1;
    r->blade_root[0] = x - rx * 55; r->blade_root[1] = y + 150; r->blade_root[2] = z - rz * 55;
    r->blade_tip[0] = x - rx * 55 + fx * 70; r->blade_tip[1] = y + 110; r->blade_tip[2] = z - rz * 55 + fz * 70;
}

/* A boost lighting: a hot flash at each nozzle, and dust off the floor
 * when it starts on the ground. */
/* `fighter`: the hot flash at the nozzles rides along with that AC (user,
 * 2026-12-07: it stayed where the boost lit while the AC shot away); the
 * dust stays on the ground where it was kicked up. */
static void boost_ignite(const fx_rig *r, int on_ground, const float feet[3], int fighter) {
    g_follow = (uint8_t)(fighter + 1);
    for (int n = 0; n < r->nozzles; ++n) {
        part *f = spawn(SH_FLASH, 4, B_ADD, r->nozzle[n], 120, 30, 75, 255, 215, 150, 255);
        f->spin = rnd() * 6.283f;
    }
    g_follow = 0;
    if (on_ground)
        for (int i = 0; i < 2; ++i) {
            const float q[3] = { feet[0] + r->back[0] * (40 + i * 40) + (rnd() - 0.5f) * 30, feet[1] + 15,
                                 feet[2] + r->back[2] * (40 + i * 40) + (rnd() - 0.5f) * 30 };
            part *d = spawn(SH_SMOKE, 1, B_SEMI, q, 520, 40, 120, 165, 160, 150, 90);
            d->spin = rnd() * 6.283f; d->rise = 0.03f;
        }
}

/* The beam follows the arm (user, 2026-11-27), measured on the posed
 * model, shoulder to hand: it lights on the slash itself, once the arm
 * points more ahead than up or down and is sweeping left (10+ across in
 * 30 ms), not during
 * the wind-up with the arm raised; it goes out once the arm drops after the
 * slash (up < -40), fading over 150 ms. The air slash is shorter (16 ticks
 * against 26) and is followed the same way. lit / out: the swing's ms it
 * lit / started to go out at, -1 not yet; lat: the hand's last spot across
 * the AC (+ right). */
/* (g_slash: declared above fx_reset) */

/* How strongly the blade's beam shows `ms` into a swing, 0..1: lights over
 * 60 ms from `lit`, goes out over 150 ms from `out`, gone by 1,150 ms. */
static float blade_glow_from(int ms, int lit, int out) {
    if (ms <= 0 || lit < 0 || ms < lit || ms >= 1150) return 0.0f;
    float g = ms - lit < 60 ? (float)(ms - lit) / 60.0f : 1.0f;
    if (out >= 0) { const float f = 1.0f - (float)(ms - out) / 150.0f; g *= f > 0 ? f : 0; }
    if (ms > 900) g *= (float)(1150 - ms) / 250.0f;
    return g;
}
static float blade_glow_k(int k, int ms) { return blade_glow_from(ms, g_slash[k].lit, g_slash[k].out); }

/* The beam is an arms-model mesh the game shows and hides every tick while
 * the swing runs (PP 0x800764C0: ground ticks 0-20, air slash 0-10; ACG1PLUS
 * mapping/blade.md 4a, 8), so it strobes at half the tick rate. Drawn on
 * the even ticks of the lit window; past it, off. */
static float beam_strobe(const acr_gen1_fighter *f) {
    const int tick = f->swing > 0 ? (f->swing - 1) * 22 / 1000 : 0;
    /* The air slash (disc: ticks 0-10) was hard to see (owner, 2026-11-30):
     * shown through tick 20 like the ground slash, and on two ticks of three. */
    if (f->air_swing) return tick > 20 ? 0.0f : (tick % 3 == 2) ? 0.0f : 1.0f;
    if (tick > 20) return 0.0f;
    return (tick & 1) ? 0.0f : 1.0f;
}

/* The beam's reach as drawn, from the blade's reach in the fight. */
static float blade_len(const acr_gen1_fighter *f) {
    float r = 205.0f;
    for (int k = 0; k < f->weapons; ++k)
        if (f->weapon[k].kind == ACR_GEN1_BLADE) r = (float)f->weapon[k].range;
    r *= 0.75f;
    return r < 120.0f ? 120.0f : r > 280.0f ? 280.0f : r;
}

static int has_blade(const acr_gen1_fighter *f) {
    for (int k = 0; k < f->weapons; ++k)
        if (f->weapon[k].kind == ACR_GEN1_BLADE) return 1;
    return 0;
}

static void blade_line(const acr_gen1_battle *b, int k, const fx_rig *r, float base[3], float end[3]) {
    float d[3] = { r->blade_tip[0] - r->blade_root[0], r->blade_tip[1] - r->blade_root[1], r->blade_tip[2] - r->blade_root[2] };
    const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (l > 1e-3f) for (int i = 0; i < 3; ++i) d[i] /= l;
    const float len = blade_len(&b->f[k]);
    for (int i = 0; i < 3; ++i) { base[i] = r->blade_tip[i]; end[i] = r->blade_tip[i] + d[i] * len; }
}

/* ---- watching the fight ---- */

static void shot_pos(const acr_gen1_shot *s, float p[3]) {
    p[0] = (float)s->x / 64.0f; p[1] = -(float)s->y / 64.0f; p[2] = (float)s->z / 64.0f;
}

static void ac_feet(const acr_gen1_battle *b, int k, float p[3]) {
    const acr_gen1_ac *ac = &b->f[k].ac;
    p[0] = (float)ac->sx / 64.0f; p[1] = -(float)ac->sy / 64.0f; p[2] = (float)ac->sz / 64.0f;
}

/* Where a shot that just ended stopped, and on what. The fight says which
 * (acr_gen1_battle_shot_end): this used to guess, from how near an AC the
 * shot was last drawn, and flashed and chipped an AC standing beside the
 * wall that had stopped the shot (user report, 2026-12-02). A shot the
 * fight has no note for (shot down, burnt out, split) is never a hit. */
static void shot_water(const acr_gen1_battle *b, const float at[3]);
static void shot_ended(const acr_gen1_battle *b, int k) {
    const float *p = g_seen[k].p, *st = g_seen[k].step;
    const acr_gen1_shot_end *e = acr_gen1_battle_shot_end(b, g_seen[k].serial);
    /* [Gen2] AC2's hit effect where it hit an AC, a unit or a wall; out of
     * range it is just gone, as the Gen 1 looks do. */
    const int g2 = g2_shot(k);
    float at[3] = { p[0], p[1], p[2] };                 /* where the fight ended it */
    if (e) { at[0] = (float)e->x / 64.0f; at[1] = -(float)e->y / 64.0f; at[2] = (float)e->z / 64.0f; }
    if (e && e->kind == ACR_GEN1_END_HIT) {
        const int t = e->on, fighter = t < ACR_GEN1_MAX_FIGHTERS;
        float c[3], skin = 60.0f;
        if (fighter) {
            ac_feet(b, t, c);
            c[1] += 106;                                /* the middle of the hit cylinder */
        } else {
            const acr_gen1_unit *un = &b->unit[t - ACR_GEN1_MAX_FIGHTERS];
            c[0] = (float)un->x / 64.0f; c[1] = -(float)un->y / 64.0f + (float)un->height * 0.5f; c[2] = (float)un->z / 64.0f;
            skin = (float)un->half * 0.8f;
        }
        /* The point of the last stretch flown nearest the target's middle,
         * pulled out to its skin facing the shot (not inside it). */
        float a[3], d[3], q[3];
        for (int i = 0; i < 3; ++i) { a[i] = p[i] - st[i] * 0.5f; d[i] = at[i] - a[i]; }
        const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        float u = dd > 0 ? ((c[0] - a[0]) * d[0] + (c[1] - a[1]) * d[1] + (c[2] - a[2]) * d[2]) / dd : 0;
        if (u < 0) u = 0;
        if (u > 1) u = 1;
        for (int i = 0; i < 3; ++i) q[i] = a[i] + d[i] * u;
        const float hx = q[0] - c[0], hz = q[2] - c[2];
        const float l = sqrtf(hx * hx + hz * hz);
        if (l > skin) { q[0] = c[0] + hx * skin / l; q[2] = c[2] + hz * skin / l; }
        if (g2) {
            const float back[3] = { -st[0], -st[1], -st[2] };
            fx_gen2_spawn(fx_gen2_hit_of(&g_seen[k].g2w), q, back);
            return;
        }
        ghost_add(k, q);
        model_blast(k, q);
        if (g_seen[k].wave && g_seen[k].wave_rec == 6) wave_sparks(q);
        if (fighter) {
            if (g_seen[k].wave) chips(t, q, 0x00505014u);          /* waves: 20 chips (0x800858EC) */
            else if (g_seen[k].fl && g_seen[k].fl->debris) chips(t, q, g_seen[k].fl->debris);
            else small_chips(b, k, t, q);                          /* every other hit: a few small ones */
        }
        {
            const int blast_ = g_seen[k].missile || (g_seen[k].look && g_seen[k].look->look == LOOK_ROCKET);
            if (!g_seen[k].wave) more_hit(q, g_seen[k].dir, g_seen[k].energy, blast_, 0);
        }
        if (disc_hit(k, q)) return;
        if (g_seen[k].missile || (g_seen[k].look && g_seen[k].look->look == LOOK_ROCKET)) explosion(q, 1.0f, 0);
        else hit_ac(q, g_seen[k].energy);
        return;
    }
    const int wall = e && e->kind == ACR_GEN1_END_WALL;
    const int blast = g_seen[k].missile || (g_seen[k].look && g_seen[k].look->look == LOOK_ROCKET);
    const int out = !wall && !g_seen[k].missile && g_seen[k].travelled + g_seen[k].speed >= g_seen[k].range;
    float q[3];
    for (int i = 0; i < 3; ++i) q[i] = wall ? at[i] : p[i] + st[i] * 0.5f;
    if (wall) p = q;                                    /* on the wall, not short of it or past it */
    if (wall && g_splashes) shot_water(b, q);           /* GRAPHICS > WATER SPLASHES */
    if (g2) {
        const float back[3] = { -st[0], -st[1], -st[2] };
        if (!out) fx_gen2_spawn(fx_gen2_hit_of(&g_seen[k].g2w), q, back);
        return;
    }
    ghost_add(k, out ? p : q);
    if (g_seen[k].fl && g_seen[k].fl->timed && out) { model_blast(k, p); return; }   /* the fuse ran out */
    if (g_seen[k].fl && g_seen[k].fl->family >= 0 && out) return;     /* out of range: just gone */
    model_blast(k, blast ? p : q);
    if (g_seen[k].wave && g_seen[k].wave_rec == 6) wave_sparks(q);
    if (!out && !g_seen[k].wave) more_hit(blast ? p : q, g_seen[k].dir, g_seen[k].energy, blast, wall);
    if (disc_hit(k, blast ? p : q)) return;                           /* a wall, the floor, shot down */
    if (blast) { explosion(p, 0.8f, 0); return; }
    if (out) return;
    hit_wall(q, g_seen[k].energy);
}

/* Desert stages (owner, 2026-12-08: "On desert maps can we make the
 * trails black and smokey instead of white"): missile and rocket trails,
 * and CONTRAILS, become dark smoke puffs. Not on the disc. main.c passes
 * demo_stage_desert each frame. */
static int g_desert;
void fx_set_desert(int on) { g_desert = on; }

/* Behind a missile: a thin, clear white line (user, 2026-11-26: not
 * smoke), dots of glow close together that thin out and fade where they
 * are. Rockets keep their smoke puffs. */
static void missile_trail(int k, float dt, int smoke) {
    (void)dt;
    float *t = g_seen[k].trail, *p = g_seen[k].p;
    const float dx = p[0] - t[0], dy = p[1] - t[1], dz = p[2] - t[2];
    const float len = sqrtf(dx * dx + dy * dy + dz * dz);
    const float gap = smoke || g_desert ? 45.0f : 20.0f;
    int n = (int)(len / gap);
    if (n > (smoke || g_desert ? 8 : 24)) n = smoke || g_desert ? 8 : 24;
    for (int i = 1; i <= n; ++i) {
        const float u = (float)i / (float)(n);
        const float q[3] = { t[0] + dx * u, t[1] + dy * u, t[2] + dz * u };
        if (g_desert) {   /* desert: black smoke, missiles and rockets alike */
            part *s = spawn(SH_PUFF, 1, B_SEMI, q, 900 + rnd() * 400, 35, 170 + rnd() * 50, 26, 24, 22, 215);
            s->spin = rnd() * 6.283f; s->rise = 0.03f;
        } else if (smoke) {
            part *s = spawn(SH_SMOKE, 1, B_SEMI, q, 650 + rnd() * 200, 22, 75, 185, 185, 185, 130);
            s->spin = rnd() * 6.283f; s->rise = 0.035f;
        } else {
            spawn(SH_GLOW, 1, B_ADD, q, 300, 26, 8, 255, 255, 255, 210);
        }
    }
    if (n) memcpy(t, p, sizeof g_seen[k].trail);
}

/* CONTRAILS (SETTINGS > GRAPHICS, 2026-12-07; docs/GRAPHICS.md): not on
 * the disc. On stages with an open blue sky (demo_stage_blue_sky), an AC
 * boosting in the air high and fast enough leaves thin white lines from its
 * nozzles, like a plane's, that widen and fade. The owner's picture: only
 * while the boosters run, above a height and a speed. */
static int g_contrails;
void fx_set_contrails(int on) { g_contrails = on; }
#define CONTRAIL_SMOKE_GAP 60.0f  /* smoke: a puff every 60 units (fewer, bigger than the white points) */
#define CONTRAIL_HEIGHT 400.0f    /* above where the AC last stood: about two thirds of an AC's height */
#define CONTRAIL_SPEED  40.0f     /* world units a tick (about 880 a second): an air boost flies 50-60 */
#define CONTRAIL_GAP    40.0f     /* a new point every 40 units of flight */
#define CONTRAIL_LIFE   1400.0f   /* ms a point lasts: the line is about 1.4 s of flight long */
static void contrail(const acr_gen1_battle *b, int k, float dt, int on) {
    float feet[3];
    ac_feet(b, k, feet);
    const acr_gen1_ac *ac = &b->f[k].ac;
    if (ac->state != ACR_GEN1_AIR) g_con[k].ground = feet[1];
    /* world units a tick, any direction (the fight's own velocity) */
    const float speed = sqrtf((float)ac->vx * (float)ac->vx + (float)ac->vy * (float)ac->vy + (float)ac->vz * (float)ac->vz) / 64.0f;
    for (int q = 0; q < 4; ++q) {   /* age the line; old points drop off */
        for (int i = 0; i < g_con[k].n[q]; ++i) g_con[k].age[q][i] += dt;
        while (g_con[k].n[q] && g_con[k].age[q][g_con[k].n[q] - 1] > CONTRAIL_LIFE) --g_con[k].n[q];
    }
    const int want = g_contrails && on && g_ap_ok && ac->state == ACR_GEN1_AIR &&
                     feet[1] - g_con[k].ground >= CONTRAIL_HEIGHT && speed >= CONTRAIL_SPEED;
    if (!want) { g_con[k].on_ms = 0; return; }
    fx_rig r;
    rig_of(b, k, &r);
    const int nn = r.nozzles < 4 ? r.nozzles : 4;
    for (int q = 0; q < nn; ++q) {
        const float *p = r.nozzle[q];
        int *n = &g_con[k].n[q];
        const int fresh = !g_con[k].on_ms || !*n;
        if (!fresh) {
            const float *t = g_con[k].p[q][0];
            const float dx = p[0] - t[0], dy = p[1] - t[1], dz = p[2] - t[2];
            const float gap = g_desert ? CONTRAIL_SMOKE_GAP : CONTRAIL_GAP;
            if (dx * dx + dy * dy + dz * dz < gap * gap) continue;
        }
        if (g_desert) {   /* desert: dark puffs from the last point to here (filled in on slow frames), no white line */
            const float *t = fresh ? p : g_con[k].p[q][0];
            const float d[3] = { p[0] - t[0], p[1] - t[1], p[2] - t[2] };
            int m_n = (int)(sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / CONTRAIL_SMOKE_GAP);
            if (m_n < 1) m_n = 1;
            if (m_n > 12) m_n = 12;
            for (int j = 1; j <= m_n; ++j) {
                const float u = (float)j / (float)m_n;
                const float c[3] = { t[0] + d[0] * u, t[1] + d[1] * u, t[2] + d[2] * u };
                part *m = spawn(SH_PUFF, 1, B_SEMI, c, CONTRAIL_LIFE + rnd() * 600.0f, 60.0f, 480.0f + rnd() * 120.0f,
                                14, 13, 12, 205);
                m->spin = rnd() * 6.283f; m->rise = 0.03f;
            }
        }
        if (*n == CON_PTS) --*n;
        memmove(g_con[k].p[q][1], g_con[k].p[q][0], sizeof g_con[k].p[q][0] * (size_t)*n);
        memmove(&g_con[k].age[q][1], &g_con[k].age[q][0], sizeof g_con[k].age[q][0] * (size_t)*n);
        memmove(&g_con[k].cut[q][1], &g_con[k].cut[q][0], sizeof g_con[k].cut[q][0] * (size_t)*n);
        memcpy(g_con[k].p[q][0], p, sizeof g_con[k].p[q][0]);
        g_con[k].age[q][0] = 0.0f;
        g_con[k].cut[q][0] = 0;
        if (fresh && *n) g_con[k].cut[q][0] = 1;   /* a new line: not joined to the last one */
        ++*n;
    }
    g_con[k].on_ms += (int)dt + 1;
}
static void streak(const float tail[3], const float head[3], float width, const float eye[3],
                   int sheet, rect r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca);
/* The lines, as thin white ribbons that widen and fade with age, added
 * faintly so they whiten the sky behind them. */
static void draw_contrails(const float eye[3]) {
    if (g_desert) return;   /* desert: the puffs are ordinary particles */
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k)
        for (int q = 0; q < 4; ++q)
            for (int i = 0; i + 1 < g_con[k].n[q]; ++i) {
                if (g_con[k].cut[q][i]) continue;
                const float age = g_con[k].age[q][i + 1];
                const float fade = 1.0f - age / CONTRAIL_LIFE;
                if (fade <= 0.0f) continue;
                /* condensing: nothing at the nozzle, full a tenth of a second
                 * back, so the line forms behind the AC, not on it */
                const float form = SDL_clamp((g_con[k].age[q][i] - 20.0f) / 100.0f, 0.0f, 1.0f);
                const uint8_t c = (uint8_t)(120.0f * fade * form);
                if (!c) continue;
                static const rect k_mid = { 160, 20, 32, 24 };   /* the capsule's straight middle: no round ends */
                streak(g_con[k].p[q][i + 1], g_con[k].p[q][i], 30.0f + age * 0.035f, eye, SH_SHOTS, k_mid, c, c,
                       (uint8_t)SDL_min(255, c + 6), 255);
            }
}

/* LANDING DUST and BOOST DUST (SETTINGS > GRAPHICS, 2026-12-07;
 * docs/GRAPHICS.md): not on the disc, matched by eye. The disc's only
 * ground dust is the two puffs when a boost lights on the ground
 * (boost_ignite), which stay as they were. Water is the stage's own: the
 * "flag 1" surfaces ACs pass through (acr_gen1_stage_water_probe; ACG1PLUS
 * mapping/ambient-sound.md 3). */
static int g_land_dust, g_boost_dust;
void fx_set_landing_dust(int on) { g_land_dust = on; }
void fx_set_boost_dust(int on) { g_boost_dust = on; }

/* The water surface the AC stands in (world, y up), or 0 when it is on dry
 * ground: water between its feet and the top of its body (212 high). */
static int in_water(const acr_gen1_battle *b, int k, float *surface) {
    if (!b->stage) return 0;
    const acr_gen1_ac *ac = &b->f[k].ac;
    const int32_t pos[3] = { ac->x / 64, ac->y / 64, ac->z / 64 };
    int32_t wy;
    if (!acr_gen1_stage_water_probe(b->stage, pos, ACR_GEN1_STAGE_PROBE_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, &wy)) return 0;
    if (wy > pos[1] + 8 || wy < pos[1] - ACR_GEN1_STAGE_BOX_HEIGHT) return 0;
    *surface = -(float)wy;
    return 1;
}

/* One dust cloud on the ground at p, drifting along v (units a ms). */
static void dust_puff(const float p[3], const float v[3], float life, float s0, float s1, uint8_t a) {
    part *d = spawn(SH_PUFF, 1, B_SEMI, p, life, s0, s1, 165, 158, 145, a);
    d->spin = rnd() * 6.283f; d->rise = 0.02f;
    if (v) memcpy(d->v, v, sizeof d->v);
}

/* White water thrown up at p: a drop that arcs and falls back. */
static void water_drop(const float p[3], float up, float out, float ang, float size) {
    part *w = spawn(SH_GLOW, 1, B_ADD, p, 520 + rnd() * 260, size, size * 0.5f, 170, 205, 235, 190);
    w->v[0] = cosf(ang) * out; w->v[1] = up; w->v[2] = sinf(ang) * out;
    w->grav = 0.0016f;
}

/* Spray / mist on the water's surface at p, drifting along v. */
static void water_mist(const float p[3], const float v[3], float life, float s0, float s1, uint8_t a) {
    part *m = spawn(SH_PUFF, 1, B_SEMI, p, life, s0, s1, 215, 232, 245, a);
    m->spin = rnd() * 6.283f; m->rise = 0.04f;
    if (v) memcpy(m->v, v, sizeof m->v);
}

/* A touchdown: `hard` 0.3 (a hop) .. 1.6 (a long fall), 1 the game's hard
 * landing (ACR_GEN1_LAND_HARD_VY). */
static void landing_fx(const float feet[3], float hard, int water, float surface) {
    const int n = 6 + (int)(hard * 6.0f);
    const float a0 = rnd() * 6.283f;
    for (int i = 0; i < n; ++i) {
        const float a = a0 + (float)i * 6.283f / (float)n + (rnd() - 0.5f) * 0.3f;
        const float sp = (0.10f + 0.10f * hard) * (0.8f + rnd() * 0.4f);
        const float v[3] = { cosf(a) * sp, 0.0f, sinf(a) * sp };
        if (water) {
            const float q[3] = { feet[0] + cosf(a) * 40, surface + 30 + 15 * hard, feet[2] + sinf(a) * 40 };
            water_mist(q, v, 700 + 250 * hard, 50, 110 + 50 * hard, (uint8_t)(140 + 60 * SDL_min(hard, 1.0f)));
        } else {
            const float q[3] = { feet[0] + cosf(a) * 35, feet[1] + 30 + 15 * hard, feet[2] + sinf(a) * 35 };
            dust_puff(q, v, 700 + 250 * hard, 50, 110 + 50 * hard, (uint8_t)(120 + 60 * SDL_min(hard, 1.0f)));
        }
    }
    if (!water) return;
    /* the splash: a crown of drops round the feet and a white burst */
    const int drops = 10 + (int)(hard * 10.0f);
    for (int i = 0; i < drops; ++i) {
        const float a = rnd() * 6.283f, r = 30 + rnd() * 40;
        const float q[3] = { feet[0] + cosf(a) * r, surface + 4, feet[2] + sinf(a) * r };
        water_drop(q, (0.40f + rnd() * 0.30f) * (0.7f + 0.3f * hard), 0.06f + rnd() * 0.08f, a, 14 + rnd() * 8);
    }
    const float c[3] = { feet[0], surface + 70, feet[2] };
    part *w = spawn(SH_PUFF, 1, B_SEMI, c, 480, 70, 170 + 50 * hard, 235, 245, 255, 200);
    w->spin = rnd() * 6.283f; w->rise = 0.12f;
}

static void ground_fx(const acr_gen1_battle *b, int k, float dt, int boosting_now) {
    const acr_gen1_fighter *f = &b->f[k];
    const acr_gen1_ac *ac = &f->ac;
    const int air = ac->state == ACR_GEN1_AIR;
    float feet[3], surface = 0.0f;
    ac_feet(b, k, feet);
    if (g_land_dust && g_ground[k].ok && g_ground[k].was_air && !air && g_ap_ok && f->ap > 0) {
        const float hard = SDL_clamp((float)ac->vy_at_touchdown / (float)ACR_GEN1_LAND_HARD_VY, 0.3f, 1.6f);
        const int water = in_water(b, k, &surface);
        landing_fx(feet, hard, water, surface);
    }
    g_ground[k].was_air = (uint8_t)air;
    g_ground[k].ok = 1;
    if (!g_boost_dust || air || f->ap <= 0 || !g_ap_ok) { g_ground[k].dust_ms = g_ground[k].skid_ms = 0; return; }
    /* world units a tick along the ground */
    const float speed = sqrtf((float)ac->vx * (float)ac->vx + (float)ac->vz * (float)ac->vz) / 64.0f;
    const float dir[2] = { speed > 0.01f ? (float)ac->vx / 64.0f / speed : 0.0f, speed > 0.01f ? (float)ac->vz / 64.0f / speed : 0.0f };
    const int skid = ac->gb == ACR_GEN1_GB_SLIDE && speed >= 6.0f;
    const int dusting = (boosting_now && speed >= 12.0f) || skid;
    if (!dusting) { g_ground[k].dust_ms = g_ground[k].skid_ms = 0; return; }
    const int water = in_water(b, k, &surface);
    g_ground[k].dust_ms += dt;
    while (g_ground[k].dust_ms >= 45.0f) {   /* about a Gen 1 tick */
        g_ground[k].dust_ms -= 45.0f;
        for (int i = 0; i < 2; ++i) {
            const float side = (rnd() - 0.5f) * 70.0f, lift = 18.0f + rnd() * 26.0f;
            const float q[3] = { feet[0] - dir[0] * (30 + rnd() * 40) - dir[1] * side, (water ? surface : feet[1]) + lift,
                                 feet[2] - dir[1] * (30 + rnd() * 30) + dir[0] * side };
            /* kicked back a little against the way it goes, then left behind */
            const float v[3] = { -dir[0] * 0.05f + (rnd() - 0.5f) * 0.04f, 0.0f, -dir[1] * 0.05f + (rnd() - 0.5f) * 0.04f };
            const float grow = 100.0f + rnd() * 60.0f;
            if (water) water_mist(q, v, 800, 40, grow, 130);
            else dust_puff(q, v, 800, 40, grow, skid ? 130 : 110);
        }
        if (water && rnd() < 0.6f) {
            const float q[3] = { feet[0] - dir[0] * 40, surface + 4, feet[2] - dir[1] * 40 };
            water_drop(q, 0.20f + rnd() * 0.15f, 0.04f + rnd() * 0.05f, atan2f(-dir[1], -dir[0]) + (rnd() - 0.5f) * 1.4f, 14);
        }
    }
    if (!skid || water) { g_ground[k].skid_ms = 0; return; }
    /* skidding to a stop: sparks off both feet, thrown forward and up */
    g_ground[k].skid_ms += dt;
    while (g_ground[k].skid_ms >= 30.0f) {
        g_ground[k].skid_ms -= 30.0f;
        for (int s2 = -1; s2 <= 1; s2 += 2) {
            const float q[3] = { feet[0] - dir[1] * 30.0f * (float)s2 + dir[0] * 10, feet[1] + 6,
                                 feet[2] + dir[0] * 30.0f * (float)s2 + dir[1] * 10 };
            part *c = spawn(SH_SPARKS, 2, B_ADD, q, 160, 40, 60, 255, 215, 150, 255);
            c->spin = rnd() * 6.283f;
            const float out = 0.25f + rnd() * 0.2f;
            c->v[0] = dir[0] * out + (rnd() - 0.5f) * 0.12f;
            c->v[1] = 0.10f + rnd() * 0.15f;
            c->v[2] = dir[1] * out + (rnd() - 0.5f) * 0.12f;
            c->grav = 0.0015f;
        }
    }
}

/* WATER SPLASHES (SETTINGS > GRAPHICS, 2026-12-07; docs/GRAPHICS.md). The
 * disc splashes each footstep of an AC standing in water (effect 40 and
 * stage sound 65 at the foot, at water level: VS 0x80075D5C, MoA
 * 0x8007DE50) and puts a ring where a shot lands on water (ACG1PLUS
 * mapping/ambient-sound.md 3, weapon-effects.md). Effect 40's picture and
 * the ring are not mapped: drawn here like the landing splash, smaller.
 * Steps are counted by distance walked (one every 85 units, feet in turn),
 * not on the walk animation's frames as the disc does. No sound yet. */
static void small_splash(const float at[3], float surface, float scale) {
    const int drops = 8 + (int)(6.0f * scale);
    for (int i = 0; i < drops; ++i) {
        const float a = rnd() * 6.283f, r = rnd() * 20.0f * scale;
        const float q[3] = { at[0] + cosf(a) * r, surface + 4, at[2] + sinf(a) * r };
        water_drop(q, (0.30f + rnd() * 0.25f) * (0.6f + 0.4f * scale), 0.03f + rnd() * 0.06f, a, 12 + rnd() * 8);
    }
    for (int i = 0; i < 3; ++i) {
        const float a = rnd() * 6.283f;
        const float q[3] = { at[0] + cosf(a) * 15.0f, surface + 25, at[2] + sinf(a) * 15.0f };
        const float v[3] = { cosf(a) * 0.08f * scale, 0.0f, sinf(a) * 0.08f * scale };
        water_mist(q, v, 600, 40 * scale, 110 * scale, 160);
    }
    const float c[3] = { at[0], surface + 40 * scale, at[2] };
    part *w = spawn(SH_PUFF, 1, B_SEMI, c, 380, 40 * scale, 100 * scale, 235, 245, 255, 180);
    w->spin = rnd() * 6.283f; w->rise = 0.10f;
}

static void shot_water(const acr_gen1_battle *b, const float at[3]) {
    if (!b->stage) return;
    /* the water over (or at) where the shot met the stage, at most 400 down */
    const int32_t pos[3] = { (int32_t)at[0], (int32_t)-at[1], (int32_t)at[2] };
    int32_t wy;
    if (!acr_gen1_stage_water_probe(b->stage, pos, 4, 400, &wy)) return;
    const float surface = -(float)wy;
    if (at[1] > surface + 12.0f || at[1] < surface - 400.0f) return;
    small_splash(at, surface, 1.2f);
}

static void water_steps(const acr_gen1_battle *b, int k, int boosting_now, float dt) {
    const acr_gen1_fighter *f = &b->f[k];
    const acr_gen1_ac *ac = &f->ac;
    float feet[3], surface;
    const int walking = g_splashes && g_ap_ok && f->ap > 0 && !boosting_now &&
                        (ac->state == ACR_GEN1_GROUND || ac->state == ACR_GEN1_CROUCH);
    if (!walking || !in_water(b, k, &surface)) { g_ground[k].walked = 0; return; }
    /* world units a tick along the ground, walked over dt */
    const float speed = sqrtf((float)ac->vx * (float)ac->vx + (float)ac->vz * (float)ac->vz) / 64.0f;
    if (speed < 1.0f) return;
    g_ground[k].walked += speed * dt / FX_TICK_MS;
    if (g_ground[k].walked < 85.0f) return;
    g_ground[k].walked = 0;
    fx_rig r;
    rig_of(b, k, &r);
    ac_feet(b, k, feet);
    const float side = g_ground[k].foot ? 35.0f : -35.0f;   /* across: the back vector turned a quarter */
    g_ground[k].foot ^= 1;
    const float q[3] = { feet[0] - r.back[2] * side - r.back[0] * 20.0f, surface, feet[2] + r.back[0] * side - r.back[2] * 20.0f };
    small_splash(q, surface, 0.8f);
}

#define FX_WRECKS 16
static float g_wreck_pt[FX_WRECKS][4], g_wreck_ms[FX_WRECKS];
static int g_wrecks;
void fx_set_wreck_points(const float (*pts)[4], int n) {
    g_wrecks = n < 0 ? 0 : n > FX_WRECKS ? FX_WRECKS : n;
    for (int i = 0; i < g_wrecks; ++i) {
        for (int c = 0; c < 4; ++c) g_wreck_pt[i][c] = pts[i][c];
        g_wreck_ms[i] = (float)i * 37.0f;   /* not all puffing on the same frame */
    }
}
/* As damage_smoke at no AP left: a dark puff every 60-90 ms, sparks now and
 * then, but sized to the wreck (pts[i][3], its body height): an AC-sized
 * puff on a 300-tall gun dome of the map 15 tank was a wisp you could not
 * see from the fight. */
static void wreck_smoke(float dt) {
    for (int i = 0; i < g_wrecks; ++i) {
        g_wreck_ms[i] += dt;
        const float every = 60.0f + 30.0f * (float)(i & 1);
        while (g_wreck_ms[i] >= every) {
            g_wreck_ms[i] -= every;
            const float h = g_wreck_pt[i][3] < 150.0f ? 150.0f : g_wreck_pt[i][3];
            const float q[3] = { g_wreck_pt[i][0] + (rnd() - 0.5f) * h * 0.3f, g_wreck_pt[i][1] + rnd() * h * 0.15f,
                                 g_wreck_pt[i][2] + (rnd() - 0.5f) * h * 0.3f };
            part *m = spawn(SH_PUFF, 1, B_SEMI, q, 2400, h * 0.4f, h * 2.2f, 50, 47, 44, 220);
            m->spin = rnd() * 6.283f; m->rise = 0.09f * h / 150.0f;
            if (rnd() < 0.25f) {
                part *c = spawn(SH_SPARKS, 2, B_ADD, q, 160, h * 0.25f, h * 0.4f, 255, 210, 140, 255);
                c->spin = rnd() * 6.283f;
            }
        }
    }
}

/* Our own missions' blowing sand (mission file `dust = true`; made up, not
 * from the disc): wide, faint sand-coloured clouds low over the ground all
 * round the player, drifting with one wind, thickest far out so the
 * distance melts into haze. Puffs sit at the player's feet height: it is
 * meant for flat open maps (map 15's desert). */
static int g_dust_on;
static uint8_t g_dust_rgb[3];
static float g_dust_ms;
void fx_set_wind_dust(int on, const uint8_t rgb[3]) {
    g_dust_on = on;
    if (on && rgb) memcpy(g_dust_rgb, rgb, 3);
}
#define DUST_EVERY_MS 45.0f
static void wind_dust(const acr_gen1_battle *b, float dt) {
    if (!g_dust_on || acr_gen1_battle_fighters(b) < 1) { g_dust_ms = 0; return; }
    g_dust_ms += dt;
    float feet[3];
    ac_feet(b, 0, feet);
    while (g_dust_ms >= DUST_EVERY_MS) {
        g_dust_ms -= DUST_EVERY_MS;
        const float a = rnd() * 6.2831853f, r = 700.0f + rnd() * rnd() * 10000.0f;
        const float far = r / 10700.0f;                        /* 0 near .. 1 far: bigger, thicker */
        const float q[3] = { feet[0] + SDL_cosf(a) * r, feet[1] + 20.0f + rnd() * 90.0f, feet[2] + SDL_sinf(a) * r };
        /* halfway between the haze and sand (210, 165, 100), so a cloud shows against both */
        part *d = spawn(SH_PUFF, 1, B_SEMI, q, 5200.0f, 300.0f + 600.0f * far, 1200.0f + 2600.0f * far,
                        (uint8_t)((g_dust_rgb[0] + 210) / 2), (uint8_t)((g_dust_rgb[1] + 165) / 2), (uint8_t)((g_dust_rgb[2] + 100) / 2),
                        (uint8_t)(70 + 60 * far));
        d->spin = rnd() * 6.283f;
        d->v[0] = 0.55f + rnd() * 0.2f; d->v[2] = 0.18f + rnd() * 0.1f;   /* the wind, units a ms */
        d->rise = 0.01f;
    }
}

/* Fighters whose wreck keeps smoking once down (bit k; our missions' squad,
 * owner 2026-12-08: "when Salvage Squad are downed let's keep the smoke and
 * sparks running on downed units"). */
static unsigned g_down_smoke;
void fx_set_down_smoke(unsigned fighter_bits) { g_down_smoke = fighter_bits; }

static void damage_smoke(const acr_gen1_battle *b, int k, float dt) {
    const acr_gen1_fighter *f = &b->f[k];
    const int wreck = f->ap <= 0 && ((g_down_smoke >> k) & 1u);   /* a downed squad AC: as at no AP left, for good (DAMAGE SMOKE on or off, as the tank's wrecks) */
    if ((!g_dmg_smoke && !wreck) || !g_ap_ok || (f->ap <= 0 && !wreck) || f->ap_max <= 0 || 2 * f->ap >= f->ap_max) { g_ground[k].smoke_ms = 0; return; }
    const float frac = f->ap > 0 ? (float)f->ap / (float)f->ap_max : 0.0f;   /* 0 .. 0.5 */
    const float hurt = 1.0f - frac * 2.0f;                 /* 0 at half AP .. 1 at none */
    const float every = 220.0f - 160.0f * hurt;            /* ms between puffs */
    g_ground[k].smoke_ms += dt;
    while (g_ground[k].smoke_ms >= every) {
        g_ground[k].smoke_ms -= every;
        fx_rig r;
        rig_of(b, k, &r);
        float feet[3];
        ac_feet(b, k, feet);
        const float body = f->legs == ACR_GEN1_LEGS_TWO ? 150.0f : 110.0f;
        const float q[3] = { feet[0] + r.back[0] * 25 + (rnd() - 0.5f) * 40, feet[1] + body + rnd() * 40,
                             feet[2] + r.back[2] * 25 + (rnd() - 0.5f) * 40 };
        const uint8_t grey = (uint8_t)(100 - 50 * hurt);
        part *m = spawn(SH_PUFF, 1, B_SEMI, q, 1200 + 600 * hurt, 40, 150 + 90 * hurt, grey, (uint8_t)(grey - 3), (uint8_t)(grey - 6),
                        (uint8_t)(150 + 60 * hurt));
        m->spin = rnd() * 6.283f; m->rise = 0.06f + 0.03f * hurt;
        if (hurt > 0.6f && rnd() < (wreck ? 0.3f : 0.15f)) {
            part *c = spawn(SH_SPARKS, 2, B_ADD, q, 140, 35, 55, 255, 210, 140, 255);
            c->spin = rnd() * 6.283f;
        }
    }
}

/* HEAT HAZE: hot air at a barrel that just fired an energy shot. A weapon
 * firing fast (pulse guns) keeps one puff going rather than piling them up. */
#define HEAT_PUFF_MS 450.0f
static void heat_puff(const acr_gen1_battle *b, int owner, const float at[3]) {
    float feet[3];
    ac_feet(b, owner, feet);
    const float off[3] = { at[0] - feet[0], at[1] - feet[1], at[2] - feet[2] };
    int slot = -1;
    for (int i = 0; i < FX_HEAT_PUFFS; ++i) {
        if (!g_heat_puff[i].on) { if (slot < 0) slot = i; continue; }
        const float *o = g_heat_puff[i].off;
        const float d2 = (o[0] - off[0]) * (o[0] - off[0]) + (o[1] - off[1]) * (o[1] - off[1]) + (o[2] - off[2]) * (o[2] - off[2]);
        if (g_heat_puff[i].owner == owner && d2 < 60.0f * 60.0f && g_heat_puff[i].age < 200.0f) {
            memcpy(g_heat_puff[i].off, off, sizeof off);
            g_heat_puff[i].age = 0.0f;
            return;
        }
    }
    if (slot < 0) {   /* full: take the oldest */
        slot = 0;
        for (int i = 1; i < FX_HEAT_PUFFS; ++i) if (g_heat_puff[i].age > g_heat_puff[slot].age) slot = i;
    }
    g_heat_puff[slot].on = 1;
    g_heat_puff[slot].owner = (uint8_t)owner;
    memcpy(g_heat_puff[slot].off, off, sizeof off);
    g_heat_puff[slot].age = 0.0f;
    g_heat_puff[slot].seed = rnd() * 6.283f;
}

void fx_update(const acr_gen1_battle *b, uint64_t now_ns) {
    float dt = g_last_ns ? (float)(now_ns - g_last_ns) / 1e6f : 0.0f;
    if (dt > 100.0f) dt = 100.0f;
    g_last_ns = now_ns;
    g_now_ms += dt;
    domes_age(dt);
    ribbons_age(dt);
#if ACR_GEN2
    fx_gen2_age(dt);
#endif
    for (int i = 0; i < FX_ILINES; ++i) if (g_iline[i].on && (g_iline[i].ms -= dt) <= 0) g_iline[i].on = 0;
    wreck_smoke(dt);   /* our own missions' wrecks */
    for (int i = 0; i < FX_HEAT_PUFFS; ++i)   /* HEAT HAZE at the barrels: rises and fades */
        if (g_heat_puff[i].on) {
            g_heat_puff[i].age += dt;
            g_heat_puff[i].off[1] += dt * 0.12f;
            if (g_heat_puff[i].age >= HEAT_PUFF_MS) g_heat_puff[i].on = 0;
        }
    wind_dust(b, dt);  /* and their blowing sand */
    for (int k = 0; k < acr_gen1_battle_fighters(b) && k < ACR_GEN1_MAX_FIGHTERS; ++k) {
        const acr_gen1_fighter *f = &b->f[k];
        if (g_iseq_ok && f->intercept_seq != g_iseq[k] && f->intercept_fired) {
            for (int i = 0; i < FX_ILINES; ++i) {
                if (g_iline[i].on) continue;
                g_iline[i].on = 1;
                g_iline[i].ms = 1000.0f / 22.0f;
                for (int c = 0; c < 3; ++c) {
                    const float sg = c == 1 ? -1.0f : 1.0f;   /* the sim's y counts down */
                    g_iline[i].a[c] = sg * (float)f->intercept_from[c] / 64.0f;
                    g_iline[i].b[c] = sg * (float)f->intercept_to[c] / 64.0f;
                }
                break;
            }
        }
        g_iseq[k] = f->intercept_seq;
    }
    g_iseq_ok = 1;
    domes_watch(b);

    /* Wrecks that keep smoking (a mission spec's smoke_emitter; mission 15's
     * point handler 0x800A2364): every 8th tick while the player is within
     * 12,000, a smoke puff (0x8008CA14: life 5, size 400) and sprite 41
     * (life 6-9, size 80). The puff here is matched by eye. */
    {
        static float smoke_ms[ACR_GEN1_MAX_UNITS];
        for (int u = 0; u < b->units && u < ACR_GEN1_MAX_UNITS; ++u) {
            const acr_gen1_unit *un = &b->unit[u];
            if (!un->smoke) { smoke_ms[u] = 0; continue; }
            const float dx = (float)(un->x - b->f[0].ac.x) / 64.0f, dz = (float)(un->z - b->f[0].ac.z) / 64.0f;
            if (dx * dx + dz * dz > 12000.0f * 12000.0f) continue;
            smoke_ms[u] += dt;
            if (smoke_ms[u] < 8.0f * FX_TICK_MS) continue;
            smoke_ms[u] -= 8.0f * FX_TICK_MS;
            const float p[3] = { (float)un->x / 64.0f + (rnd() - 0.5f) * 60.0f,
                                 -(float)un->y / 64.0f + (float)un->height * 0.5f, (float)un->z / 64.0f + (rnd() - 0.5f) * 60.0f };
            part *q = spawn(SH_SMOKE, 1, B_SEMI, p, 1800, 120, 400, 70, 66, 62, 140);
            q->spin = rnd() * 6.283f; q->rise = 0.12f;
        }
    }

    /* A mission's hull pieces that broke (a spec's "hull_smoke"; mission 1's
     * hook, 0x8008CBC0 / 0x8008D56C and the smoke of table 0x800AC0D0): small
     * explosions, one every `small_every`th tick within `small_reach` of the
     * piece's first point, for `small_ticks` ticks; then a large one; from
     * then on a smoke puff from each of its points every `smoke_every`
     * ticks. The piece itself stays (acr_gen1_breakable.stays). Sizes are
     * matched by eye; the large one's blast isn't played. */
    {
        static uint32_t hull_tick;
        const acr_gen1_mspec *sp = b->mission.run.on ? b->mission.spec : NULL;
        const acr_gen1_mspec_run *run = &b->mission.run;
        const acr_gen1_sections *ss = b->mission.sections;
        if (!sp || !sp->hull.pieces || !ss) hull_tick = 0;
        else {
            if (run->tick < hull_tick) hull_tick = run->tick;                 /* a new mission */
            if (run->tick - hull_tick > 44) hull_tick = run->tick - 44;       /* nothing drawn for a while: not all at once */
            for (uint32_t t = hull_tick + 1; t <= run->tick; ++t)
                for (int k = 0; k < sp->hull.pieces && k < ACR_GEN1_MSPEC_HULL; ++k) {
                    if (!run->hull_broke[k] || t + 1 < run->hull_broke[k] || !sp->hull.piece[k].points) continue;
                    const uint32_t age = t + 1 - run->hull_broke[k];          /* ticks since it broke */
                    const acr_gen1_point *first = &ss->point[sp->hull.piece[k].point[0]];
                    if (!first->used) continue;
                    const float c[3] = { (float)ACR_GX(first->pos[0]), -(float)first->pos[1], (float)first->pos[2] };
                    if (age < sp->hull.small_ticks) {
                        if (age % sp->hull.small_every) continue;
                        const float reach = (float)sp->hull.small_reach;
                        const float q[3] = { c[0] + (rnd() * 2 - 1) * reach, c[1] + rnd() * reach * 0.3f,
                                             c[2] + (rnd() * 2 - 1) * reach };
                        explosion(q, 1.2f + rnd() * 0.5f, 0);
                    } else if (age == sp->hull.small_ticks) {
                        explosion(c, 4.5f, 0);
                        for (int n = 0; n < 4; ++n) {
                            const float q[3] = { c[0] + (rnd() * 2 - 1) * 350, c[1] + rnd() * 200, c[2] + (rnd() * 2 - 1) * 350 };
                            explosion(q, 2.4f + rnd(), (float)(n + 1) * 90.0f);
                        }
                    } else if (age % sp->hull.smoke_every == 0) {
                        for (int n = 0; n < sp->hull.piece[k].points; ++n) {
                            const acr_gen1_point *pt = &ss->point[sp->hull.piece[k].point[n]];
                            if (!pt->used) continue;
                            const float q[3] = { (float)ACR_GX(pt->pos[0]) + (rnd() - 0.5f) * 60.0f, -(float)pt->pos[1],
                                                 (float)pt->pos[2] + (rnd() - 0.5f) * 60.0f };
                            part *m = spawn(SH_SMOKE, 1, B_SEMI, q, 1800, 120, 400, 70, 66, 62, 140);
                            m->spin = rnd() * 6.283f; m->rise = 0.12f;
                        }
                    }
                }
            hull_tick = run->tick;
        }
    }

    /* Smoke and burn from hits (WR-RS7, WG-FGI-00; acr_gen1_battle.h,
     * ACR_GEN1_UNIT_BURN_SHIFT). Per step 0x8007E6A8: while smoking, one smoke
     * sprite (0x11C + rand & 3) the size of the smaller of the unit's width
     * and height, at its middle with +-16 jitter; while burning, one flame
     * sprite (0x128, 0x8007E938) the same way. Looks matched by eye. */
    {
        static float hit_fx_ms[ACR_GEN1_MAX_UNITS];
        for (int u = 0; u < b->units && u < ACR_GEN1_MAX_UNITS; ++u) {
            const acr_gen1_unit *un = &b->unit[u];
            if (!un->active || un->down || (!un->smoke_steps && !un->burn_steps)) { hit_fx_ms[u] = 0; continue; }
            hit_fx_ms[u] += dt;
            while (hit_fx_ms[u] >= FX_TICK_MS) {
                hit_fx_ms[u] -= FX_TICK_MS;
                const float w = (float)un->half * 2.0f, h = (float)un->height;
                const float size = w < h ? w : h;
                const float p[3] = { (float)un->x / 64.0f + (rnd() - 0.5f) * 32.0f,
                                     -(float)un->y / 64.0f + h * 0.5f + (rnd() - 0.5f) * 32.0f,
                                     (float)un->z / 64.0f + (rnd() - 0.5f) * 32.0f };
                if (un->smoke_steps) {
                    part *q = spawn(SH_SMOKE, 1, B_SEMI, p, 900, size * 0.4f, size, 90, 88, 84, 150);
                    q->spin = rnd() * 6.283f; q->rise = 0.10f;
                }
                if (un->burn_steps) {
                    part *q = spawn(SH_FIRE, 4, B_ADD, p, 300, size * 0.3f, size * 0.6f, 255, 170, 90, 230);
                    q->rise = 0.08f;
                }
            }
        }
    }

    /* Testing aid (ACR_SHOW_POINTS=1): a glow at every point the player can
     * still use (a mission's hidden part; the part itself is drawn by
     * main.c's draw_pickups). */
    {
        static int show = -1;
        static float point_ms;
        if (show < 0) { const char *e = SDL_getenv("ACR_SHOW_POINTS"); show = e && *e && *e != '0'; }
        point_ms += dt;
        if (show && point_ms >= 8.0f * FX_TICK_MS) {
            point_ms = 0;
            int16_t pos[8][3];
            const int n = acr_gen1_mspec_usable_points(b, pos, 8);
            for (int k = 0; k < n; ++k) {
                const float p[3] = { (float)ACR_GX(pos[k][0]), -(float)pos[k][1] + 30.0f, (float)pos[k][2] };
                spawn(SH_GLOW, 1, B_ADD, p, 8.0f * FX_TICK_MS, 90, 140, 120, 255, 160, 255);
            }
        }
    }

    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        const int fresh = s->serial != g_seen[k].serial;
        const int restarted = g_seen[k].on && s->active &&
            (fresh || s->missile != g_seen[k].missile || s->travelled < g_seen[k].travelled ||
             (s->missile && s->age < g_seen[k].age));
        if (g_seen[k].on && (!s->active || restarted || fresh)) {
            shot_ended(b, k);
            g_seen[k].on = 0;
        }
        if (!g_seen_primed) g_seen[k].serial = s->serial;    /* first look: learn, don't replay */
        /* Point blank: fired and ended between two frames. Set it up as
         * if seen where it stopped, flash its muzzle, and end it now, so
         * the hit still flashes and chips. */
        const int unseen = !s->active && g_seen_primed && fresh && s->serial;
        if (!s->active && !unseen) continue;
        float p[3];
        shot_pos(s, p);
        const acr_gen1_fighter *o = &b->f[s->owner < ACR_GEN1_MAX_FIGHTERS ? s->owner : 0];
        /* A unit's shot: its own weapon or none (it used to borrow fighter 0's). */
        const acr_gen1_weapon *w = s->owner < ACR_GEN1_MAX_FIGHTERS ? (s->weapon < o->weapons ? &o->weapon[s->weapon] : NULL)
                                                                   : acr_gen1_battle_shot_weapon(b, s);
        float st[3] = { (float)s->vx / 64.0f, -(float)s->vy / 64.0f, (float)s->vz / 64.0f };
        int new_shot = 0;
        if (!g_seen[k].on) {
            new_shot = 1;
            g_seen[k].on = 1;
            g_seen[k].serial = s->serial;
            g_seen[k].missile = s->missile;
            g_seen[k].energy = (uint8_t)((w && w->energy) ||   /* an AC unit's energy weapon (its shot's kind) */
                                         (s->owner >= ACR_GEN1_MAX_FIGHTERS && s->owner - ACR_GEN1_MAX_FIGHTERS < b->units &&
                                          b->unit[s->owner - ACR_GEN1_MAX_FIGHTERS].acu && !s->missile &&
                                          s->weapon == ACR_GEN1_OWPN_ENERGY));
            g_seen[k].owner = s->owner;
            g_seen[k].look = look_of(s->owner, s->weapon, g_seen[k].energy);
            g_seen[k].range = w ? w->range : 0;
            g_seen[k].fl = s->wave ? wave_look(s) : s->eac ? eac_look(b, s) : disc_look(s->owner, s->weapon);
            g_seen[k].wave = s->wave;
            g_seen[k].wave_rec = s->wave ? s->wave_rec : 0;
            if (s->wave) {
                const int row = s->owner < ACR_GEN1_MAX_FIGHTERS && w ? blade_row(w->name) : -1;
                SDL_memcpy(g_seen[k].wave_rgb, k_wave_rgb[row < 0 ? 3 : row], 3);
            }
            g_seen[k].tick_speed = (float)(w && w->speed > 0 ? w->speed : ACR_GEN1_UNIT_SHOT);
            g_seen[k].glow_ms = 0;
            g_seen[k].ribbon = -1;
            g_seen[k].speed = (int32_t)sqrtf(st[0] * st[0] + st[1] * st[1] + st[2] * st[2]);
            /* It has usually moved a step already: the flash goes where it left. */
            float m[3];
            const float back = s->missile ? 0.0f : 1.0f;
            for (int i = 0; i < 3; ++i) m[i] = p[i] - st[i] * back;
            /* [Gen2] A Gen 2 AC's gun, bolt or rocket (not its missiles,
             * which keep Gen 1's looks for now): AC2's own muzzle effects,
             * shot and hit (fx_gen2.c), none of Gen 1's. */
            g_seen[k].g2 = (uint8_t)(ACR_GEN2 && w && w->gen2_row && !s->missile && !s->wave &&
                                     s->owner < ACR_GEN1_MAX_FIGHTERS && o->gen2 &&
                                     fx_gen2_weapon_of(w->gen2_row, &g_seen[k].g2w));
            /* [Gen2] A Gen 2 AC's missile: AC2's body from its row's shot
             * record (types 15 / 16 / 29: model 1, a 0.6 x 1.5 AC2-unit dart,
             * or model 160, the large one); Gen 1's flare, trail and blast. */
            g_seen[k].g2m = 0;
            if (ACR_GEN2 && !g_seen[k].g2 && w && w->gen2_row && s->missile && s->owner < ACR_GEN1_MAX_FIGHTERS &&
                o->gen2 && fx_gen2_weapon_of(w->gen2_row, &g_seen[k].g2w) && g_seen[k].g2w.shot)
                g_seen[k].g2m = 1;
            if (g_seen[k].g2) {
                for (int i = 0; i < 2; ++i) fx_gen2_spawn(g_seen[k].g2w.muzzle[i], m, st);
            } else
                muzzle(m, g_seen[k].energy, s->missile);
            if (g_seen[k].energy && !s->missile && !s->wave && s->owner < acr_gen1_battle_fighters(b)) {
                /* HEAT HAZE at the barrel: back down the shot's path by all
                 * it has flown (a fast bolt can be a few steps out already
                 * when first drawn) */
                const float sl = sqrtf(st[0] * st[0] + st[1] * st[1] + st[2] * st[2]);
                float o[3];
                for (int i = 0; i < 3; ++i) o[i] = sl > 1e-4f ? p[i] - st[i] / sl * (float)s->travelled : m[i];
                heat_puff(b, s->owner, o);
            }
            memcpy(g_seen[k].trail, p, sizeof g_seen[k].trail);
            if (unseen) {
                g_seen[k].travelled = s->travelled;
                g_seen[k].age = s->age;
                memcpy(g_seen[k].p, p, sizeof g_seen[k].p);
                memcpy(g_seen[k].step, st, sizeof g_seen[k].step);
                const float l = sqrtf(st[0] * st[0] + st[1] * st[1] + st[2] * st[2]);
                if (l > 1e-4f) for (int i = 0; i < 3; ++i) g_seen[k].dir[i] = st[i] / l;
                shot_ended(b, k);
                g_seen[k].on = 0;
                continue;
            }
        }
        const int prev_age = new_shot ? (int)s->age - 1 : (int)g_seen[k].age;
        g_seen[k].travelled = s->travelled;
        g_seen[k].age = s->age;
        memcpy(g_seen[k].p, p, sizeof g_seen[k].p);
        /* MOONLIGHT's smoke trail (C update 0x8008E1B0 -> 0x8008C7FC each
         * tick, C record 6 +0x19 / +0x1A / +0x1B): a puff of atlas sprite
         * 295 where the wave is, size 160 growing 32 a tick, colour 72 losing
         * 8 a tick, 4 ticks (update 0x8008C7B8). Records 7 and 11 call it
         * with size 0 and life 0: no trail. */
        if (s->wave && g_seen[k].wave_rec == 6 && (int)s->age != prev_age && g_atlas_ok && g_atlas[295].ok) {
            part *q = spawn(SH_COUNT, 1, B_ADD, p, 4 * FX_TICK_MS, 160, 288, ps1(72), ps1(72), ps1(72), 255);
            q->atlas_first = 295;
            q->atlas_count = 1;
        }
        if (!s->missile && !g_seen[k].g2 && g_seen[k].look && g_seen[k].look->look == LOOK_ROCKET &&
            !(g_seen[k].fl && g_seen[k].fl->timed)) missile_trail(k, dt, 1);   /* timed shells: their flare, no smoke */
        if (s->missile) {
            /* missiles: the heading's step for the hit test */
            const float len = sqrtf(st[0] * st[0] + st[1] * st[1] + st[2] * st[2]);
            if (len > 0) for (int i = 0; i < 3; ++i) st[i] = st[i] / len * 60.0f;
            /* The white line and the exhaust flares only while the motor
             * burns (MoA missile update 0x8008907C: both hang off the same
             * branch, not taken while coasting before ignition or after
             * the fuel runs out, nor ever for WM-AT, flight kind 5). */
            if (!missile_burning(s) || s->flight.kind == 5) memcpy(g_seen[k].trail, p, sizeof g_seen[k].trail);
            else if (g_desert || !atlas_tex(RIBBON_SPRITE)) missile_trail(k, dt, 0);   /* desert: black smoke; no atlas: the old dot line */
            else if ((s->age & 1) == 0 && (int)s->age != prev_age) {
                const float step[3] = { (float)s->vx / 64.0f, -(float)s->vy / 64.0f, (float)s->vz / 64.0f };
                g_seen[k].ribbon = (int16_t)ribbon_add(g_seen[k].ribbon, s->serial, g_seen[k].trail, p, step,
                                                       ribbon_width(s->flight.kind));
                memcpy(g_seen[k].trail, p, sizeof g_seen[k].trail);
            }
            uint16_t sprite, size;
            if (missile_flare(s, &sprite, &size) && g_atlas_ok && sprite < FX_ATLAS && g_atlas[sprite].ok) {
                /* each tick the motor burns, the flight table's flare
                 * (billboard, pool kind 2) on the missile for that tick only;
                 * the billboard draw (0x80064C68) puts its corners `size`
                 * either side (size x 40 / (depth / 4) pixels at H = 160),
                 * so it is twice `size` across */
                int n = (int)s->age - prev_age;
                if (n > 4) n = 4;
                const float v[3] = { (float)s->vx / 64.0f, -(float)s->vy / 64.0f, (float)s->vz / 64.0f };
                for (int j = 0; j < n; ++j) {
                    const float q[3] = { p[0] - v[0] * (float)j, p[1] - v[1] * (float)j, p[2] - v[2] * (float)j };
                    part *f = spawn(SH_COUNT, 1, B_ADD, q, FX_TICK_MS, 2.0f * size, 2.0f * size, 255, 255, 255, 255);
                    f->atlas_first = sprite;
                    f->atlas_count = 1;
                    f->hold = 1;
                }
            }
        }
        memcpy(g_seen[k].step, st, sizeof g_seen[k].step);
        {
            const float l = sqrtf(st[0] * st[0] + st[1] * st[1] + st[2] * st[2]);
            if (l > 1e-4f) for (int i = 0; i < 3; ++i) g_seen[k].dir[i] = st[i] / l;
        }
        /* B shots' trailing glow (u32 +12 bits 24-25, 0x8008A700: a glow
         * left where the shot was, every tick; how long each lasts is not
         * traced: 4 ticks here). */
        const fx_look *fl = g_seen[k].fl;
        if (fl && fl->family == FX_FAM_BILLBOARD && fl->glow && fl->glow < FX_ATLAS && g_atlas[fl->glow].ok) {
            g_seen[k].glow_ms += dt;
            if (g_seen[k].glow_ms >= FX_TICK_MS) {
                g_seen[k].glow_ms = 0;
                part *q = spawn(SH_COUNT, 1, B_ADD, p, 4 * FX_TICK_MS, (float)fl->glow_size, (float)fl->glow_size * 0.5f,
                                ps1(fl->glow_tint[0]), ps1(fl->glow_tint[1]), ps1(fl->glow_tint[2]), 255);
                q->atlas_first = fl->glow;
                q->atlas_count = 1;
            }
        }
    }
    g_seen_primed = 1;
    for (int i = 0; i < FX_GHOSTS; ++i)
        if (g_ghost[i].on && (g_ghost[i].len -= g_ghost[i].shrink * dt) <= 0) g_ghost[i].on = 0;

    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        if (g_ap_ok && g_ap[k] > 0 && b->f[k].ap <= 0) {
            float feet[3];
            ac_feet(b, k, feet);
            g_follow = (uint8_t)(k + 1);
            ac_blast(feet);
            g_follow = 0;
            ac_blast_more(b, k, feet);
            g_pyre_ms[k] = 0;
        }
        if (g_more && b->f[k].ap <= 0 && g_pyre_ms[k] >= 0) {   /* the wreck burns, then smoulders */
            float feet[3];
            int wrecks = 0;
            for (int j = 0; j < acr_gen1_battle_fighters(b); ++j) wrecks += b->f[j].ap <= 0 && g_pyre_ms[j] >= 0;
            ac_feet(b, k, feet);
            pyre(k, feet, dt, wrecks);
        }
        {   /* how far the AC moved since last frame: its attached parts move as much */
            float feet[3], d[3] = { 0, 0, 0 };
            ac_feet(b, k, feet);
            if (g_feet_ok[k]) for (int c = 0; c < 3; ++c) d[c] = feet[c] - g_feet_was[k][c];
            if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 2000.0f * 2000.0f) d[0] = d[1] = d[2] = 0;   /* a reset, not movement */
            for (int i = 0; i < FX_PARTS; ++i)
                if (g_part[i].on && g_part[i].follow == k + 1)
                    for (int c = 0; c < 3; ++c) g_part[i].p[c] += d[c];
            for (int c = 0; c < 3; ++c) g_feet_was[k][c] = feet[c];
            g_feet_ok[k] = 1;
        }
        /* A blade hit: the spark burst at the AC's middle (blade_sparks). */
        if (g_ap_ok && b->f[k].blade_hit_seq != g_bhit[k] && b->f[k].ap > 0) {
            float mid[3];
            ac_feet(b, k, mid);
            mid[1] += 106.0f;                               /* half the hit cylinder (212) */
            blade_sparks(mid);
            chips(k, mid, 10u << 18 | 20u << 10 | 20u);     /* the line test's 10 chips (0x80076738) */
        }
        g_bhit[k] = b->f[k].blade_hit_seq;
        g_ap[k] = b->f[k].ap;
        {   /* Burning (Gen 1 burn, VS 0x8007D038 spawns flames and chips on the
             * AC every step it burns): short flames over the body, a few
             * sparks, the odd wisp of smoke. Matched by eye. */
            static float burn_ms[ACR_GEN1_MAX_FIGHTERS];
            if (b->f[k].burn_steps && b->f[k].ap > 0 && !b->over) {
                burn_ms[k] += dt;
                while (burn_ms[k] >= 45.0f) {              /* about one Gen 1 step */
                    burn_ms[k] -= 45.0f;
                    float feet[3];
                    ac_feet(b, k, feet);
                    const float a = rnd() * 6.283f, r = 20 + rnd() * 50;
                    const float q[3] = { feet[0] + cosf(a) * r, feet[1] + 20 + rnd() * 190, feet[2] + sinf(a) * r };
                    part *f = spawn(SH_FIRE, 4, B_ADD, q, 360, 70 + rnd() * 40, 40, 255, 220, 170, 255);
                    f->loop_ms = 70; f->rise = 0.12f;
                    if (rnd() < 0.35f) {
                        part *c = spawn(SH_SPARKS, 2, B_ADD, q, 160, 40, 60, 255, 200, 120, 255);
                        c->spin = rnd() * 6.283f;
                    }
                    if (rnd() < 0.15f) {
                        part *m = spawn(SH_SMOKE, 1, B_SEMI, q, 800, 40, 130, 90, 85, 80, 90);
                        m->spin = rnd() * 6.283f; m->rise = 0.08f;
                    }
                }
            } else burn_ms[k] = 0.0f;
        }
        {   /* Jammed by WR-RS7 (AC +0x3A, VS 0x8007CF28): every tick the jam
             * lasts, one of the four purple pictures (atlas 284-287) for a
             * tick over the AC's middle, up to 16 off on each axis, as big
             * as the body (the smaller of its hit width and height). */
            static float jam_ms[ACR_GEN1_MAX_FIGHTERS];
            if (b->f[k].jam_ticks && b->f[k].ap > 0 && g_atlas_ok && g_atlas[284].ok) {
                jam_ms[k] += dt;
                while (jam_ms[k] >= FX_TICK_MS) {
                    jam_ms[k] -= FX_TICK_MS;
                    float feet[3];
                    ac_feet(b, k, feet);
                    const float body = b->f[k].legs == ACR_GEN1_LEGS_TWO ? 200.0f : 150.0f;
                    const float q[3] = { feet[0] + rnd() * 32.0f - 16.0f, feet[1] + (b->f[k].legs == ACR_GEN1_LEGS_TWO ? 112.0f : 75.0f) + rnd() * 32.0f - 16.0f,
                                         feet[2] + rnd() * 32.0f - 16.0f };
                    part *j = spawn(SH_COUNT, 1, B_ADD, q, FX_TICK_MS, body, body, 255, 255, 255, 255);
                    j->atlas_first = (uint16_t)(284 + (int)(rnd() * 3.999f));
                    j->atlas_count = 1;
                    j->hold = 1;
                }
            } else jam_ms[k] = 0.0f;
        }
        {   /* the booster lighting */
            const int on = boosting(&b->f[k]);
            if (on && !g_boosting[k] && g_ap_ok) {
                fx_rig r;
                float feet[3];
                rig_of(b, k, &r);
                ac_feet(b, k, feet);
                boost_ignite(&r, b->f[k].ac.state != ACR_GEN1_AIR, feet, k);
            }
            g_boost_ms[k] = on ? (g_boosting[k] ? g_boost_ms[k] + dt : 0.0f) : 0.0f;
            g_heat[k] = on ? SDL_min(1.0f, g_heat[k] + dt / 150.0f) : SDL_max(0.0f, g_heat[k] - dt / 500.0f);
            g_boosting[k] = (uint8_t)on;
            contrail(b, k, dt, on);   /* GRAPHICS > CONTRAILS */
            ground_fx(b, k, dt, on);  /* GRAPHICS > LANDING DUST, BOOST DUST */
            water_steps(b, k, on, dt);   /* GRAPHICS > WATER SPLASHES */
            damage_smoke(b, k, dt);   /* GRAPHICS > DAMAGE SMOKE */
        }
        {   /* the beam follows the arm: lit on the slash, out once it drops */
            const int ms = b->f[k].swing;
            if (!ms) { g_slash[k].lit = g_slash[k].out = -1; g_slash[k].have = 0; }
            else if (g_slash[k].out < 0) {
                fx_rig r;
                rig_of(b, k, &r);
                if (!r.blade_ok) { if (g_slash[k].lit < 0) g_slash[k].lit = ms; }   /* no model to follow: as before */
                else {
                    const float right[2] = { -r.back[2], r.back[0] };
                    const float dx = r.blade_tip[0] - r.blade_root[0], dz = r.blade_tip[2] - r.blade_root[2];
                    const float lat = dx * right[0] + dz * right[1], ahead = -(dx * r.back[0] + dz * r.back[2]);
                    const float up = r.blade_tip[1] - r.blade_root[1];
                    /* sweeping: the hand moved left since the last sample,
                     * 30 ms or more ago (frame to frame is too little to see) */
                    const int due = !g_slash[k].have || ms - g_slash[k].at >= 30;
                    if (g_slash[k].lit < 0) {
                        const int sweeping = g_slash[k].have && due && lat < g_slash[k].lat - 10.0f;
                        if ((sweeping && ahead > fabsf(up)) || ms >= 700) g_slash[k].lit = ms;   /* 700: never seen: don't lose it */
                    } else if (up < -40.0f && ms - g_slash[k].lit >= 60) g_slash[k].out = ms;
                    if (due) { g_slash[k].lat = lat; g_slash[k].at = ms; g_slash[k].have = 1; }
                }
            }
        }
        {   /* the blade's trail: where the beam was, a spot every 12 ms */
            const int ms = g_slash[k].lit >= 0 && blade_glow_k(k, b->f[k].swing) > 0 ? b->f[k].swing : 0;
            if (!ms || !has_blade(&b->f[k]) || b->f[k].ap <= 0) g_trail[k].n = 0;
            else {
                for (int i = 0; i < g_trail[k].n; ++i) g_trail[k].t[i] += dt;
                /* only while the beam is shown (it strobes, beam_strobe): the
                 * trail drawn through the hidden ticks hid the flicker */
                if ((!g_trail[k].n || g_trail[k].t[0] >= 12.0f) && beam_strobe(&b->f[k]) > 0.0f) {
                    fx_rig r;
                    rig_of(b, k, &r);
                    if (r.blade_ok) {
                        if (g_trail[k].n < FX_TRAIL) g_trail[k].n++;
                        memmove(&g_trail[k].t[1], &g_trail[k].t[0], sizeof(float) * (FX_TRAIL - 1));
                        memmove(&g_trail[k].base[1], &g_trail[k].base[0], sizeof(float) * 3 * (FX_TRAIL - 1));
                        memmove(&g_trail[k].end[1], &g_trail[k].end[0], sizeof(float) * 3 * (FX_TRAIL - 1));
                        g_trail[k].t[0] = 0.0f;
                        blade_line(b, k, &r, g_trail[k].base[0], g_trail[k].end[0]);
                    }
                }
                while (g_trail[k].n && g_trail[k].t[g_trail[k].n - 1] > 110.0f) g_trail[k].n--;
            }
        }
    }
    /* Mission units: a blast sized to the body the tick one is destroyed. */
    for (int u = 0; u < b->units; ++u) {
        const acr_gen1_unit *un = &b->unit[u];
        if (un->down && !g_unit_down[u] && g_ap_ok && !un->quiet) {
            const float c[3] = { (float)un->x / 64.0f, -(float)un->y / 64.0f + un->height * 0.5f, (float)un->z / 64.0f };
            const float sz = (float)(un->half > un->height ? un->half : un->height) / 150.0f;
            explosion(c, sz < 0.6f ? 0.6f : sz > 3.0f ? 3.0f : sz, 0);
            explosion(c, sz * 0.6f < 0.5f ? 0.5f : sz * 0.6f, 0.15f);
            unit_blast_more(c, sz < 0.6f ? 0.6f : sz > 3.0f ? 3.0f : sz);
        }
        g_unit_down[u] = un->down;
    }
    g_ap_ok = 1;

    for (int i = 0; i < FX_RINGS; ++i)
        if (g_ring[i].on && (g_ring[i].age += dt) >= g_ring[i].life) g_ring[i].on = 0;
    for (int i = 0; i < FX_CHIPS; ++i) {
        if (!g_chip[i].on) continue;
        g_chip[i].age += dt;
        if (g_chip[i].age >= g_chip[i].life) { g_chip[i].on = 0; continue; }
        g_chip[i].v[1] -= 3.0f / (FX_TICK_MS * FX_TICK_MS) * dt;
        for (int c = 0; c < 3; ++c) g_chip[i].p[c] += g_chip[i].v[c] * dt;
        g_chip[i].ang += g_chip[i].spin * dt;
    }
    for (int i = 0; i < FX_PARTS; ++i) {
        part *q = &g_part[i];
        if (!q->on) continue;
        q->age += dt;
        if (q->age >= q->life) { q->on = 0; continue; }
        if (q->age < 0) continue;
        q->v[1] -= q->grav * dt;
        for (int c = 0; c < 3; ++c) q->p[c] += q->v[c] * dt;
        q->p[1] += q->rise * dt;
    }
}

/* ---- drawing ---- */

#define FX_VERTS ((FX_PARTS + ACR_GEN1_MAX_SHOTS * 3) * 6)
static acr_vtx g_v[FX_VERTS];
static int g_n;

static void quad(const float c[4][3], float u0, float v0, float u1, float v1,
                 uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (g_n + 6 > FX_VERTS) return;
    const float uv[4][2] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    static const int k_order[6] = { 0, 1, 2, 0, 2, 3 };
    for (int i = 0; i < 6; ++i) {
        const int j = k_order[i];
        acr_vtx *v = &g_v[g_n++];
        v->x = c[j][0]; v->y = c[j][1]; v->z = c[j][2];
        v->r = r; v->g = g; v->b = b; v->a = a;
        v->u = uv[j][0]; v->v = uv[j][1];
    }
}

static void flush(int sheet, int blend) {
    if (!g_n) return;
    acr_render_mesh(g_v, g_n, g_tex[sheet], blend == B_ADD ? ACR_MESH_ADD : ACR_MESH_SEMI);
    g_n = 0;
}

static void norm(float v[3]) {
    const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (l > 1e-6f) { v[0] /= l; v[1] /= l; v[2] /= l; }
}

static void cross(const float a[3], const float b[3], float o[3]) {
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

/* A picture facing the camera, turned by `spin`. */
static void billboard(const float p[3], float size, float spin, const float right[3], const float up[3],
                      int sheet, rect r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    const float h = size * 0.5f, cs = cosf(spin) * h, sn = sinf(spin) * h;
    float ax[3], ay[3];
    for (int i = 0; i < 3; ++i) { ax[i] = right[i] * cs + up[i] * sn; ay[i] = up[i] * cs - right[i] * sn; }
    const float c[4][3] = {
        { p[0] - ax[0] + ay[0], p[1] - ax[1] + ay[1], p[2] - ax[2] + ay[2] },
        { p[0] + ax[0] + ay[0], p[1] + ax[1] + ay[1], p[2] + ax[2] + ay[2] },
        { p[0] + ax[0] - ay[0], p[1] + ax[1] - ay[1], p[2] + ax[2] - ay[2] },
        { p[0] - ax[0] - ay[0], p[1] - ax[1] - ay[1], p[2] - ax[2] - ay[2] },
    };
    const float tw = (float)g_tex_w[sheet], th = (float)g_tex_h[sheet];
    quad(c, r.u / tw, r.v / th, (r.u + r.w) / tw, (r.v + r.h) / th, cr, cg, cb, ca);
}

/* A picture stretched from `tail` to `head`, turned to face the eye; the
 * picture's top goes at the head. */
static void streak(const float tail[3], const float head[3], float width, const float eye[3],
                   int sheet, rect r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    float d[3] = { head[0] - tail[0], head[1] - tail[1], head[2] - tail[2] };
    const float mid[3] = { (head[0] + tail[0]) * 0.5f, (head[1] + tail[1]) * 0.5f, (head[2] + tail[2]) * 0.5f };
    float e[3] = { eye[0] - mid[0], eye[1] - mid[1], eye[2] - mid[2] }, s[3];
    norm(d);
    norm(e);
    cross(d, e, s);
    norm(s);
    const float h = width * 0.5f;
    const float c[4][3] = {
        { head[0] - s[0] * h, head[1] - s[1] * h, head[2] - s[2] * h },
        { head[0] + s[0] * h, head[1] + s[1] * h, head[2] + s[2] * h },
        { tail[0] + s[0] * h, tail[1] + s[1] * h, tail[2] + s[2] * h },
        { tail[0] - s[0] * h, tail[1] - s[1] * h, tail[2] - s[2] * h },
    };
    const float tw = (float)g_tex_w[sheet], th = (float)g_tex_h[sheet];
    quad(c, r.u / tw, r.v / th, (r.u + r.w) / tw, (r.v + r.h) / th, cr, cg, cb, ca);
}

/* The same two with an atlas sprite (its own picture); 0 when the sprite
 * isn't in the import. Each drawn into the batch of its picture, which the
 * caller flushes with flush_tex. */
static int atlas_uv(int sprite, float uv[4], uint32_t *tex) {
    if (sprite < 0 || sprite >= FX_ATLAS || !g_atlas[sprite].ok) return 0;
    const atlas_ent *a = &g_atlas[sprite];
    const float tw = (float)g_tc[a->tex].w, th = (float)g_tc[a->tex].h;
    uv[0] = a->u / tw; uv[1] = a->v / th; uv[2] = (a->u + a->w) / tw; uv[3] = (a->v + a->h) / th;
    *tex = g_tc[a->tex].tex;
    return 1;
}
static void flush_tex(uint32_t tex, int blend) {
    if (!g_n) return;
    acr_render_mesh(g_v, g_n, tex, blend == B_ADD ? ACR_MESH_ADD : ACR_MESH_SEMI);
    g_n = 0;
}
static void billboard_atlas(const float p[3], float size, float spin, const float right[3], const float up[3],
                            int sprite, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    float uv[4];
    uint32_t tex;
    if (!atlas_uv(sprite, uv, &tex)) return;
    const float h = size * 0.5f, cs = cosf(spin) * h, sn = sinf(spin) * h;
    float ax[3], ay[3];
    for (int i = 0; i < 3; ++i) { ax[i] = right[i] * cs + up[i] * sn; ay[i] = up[i] * cs - right[i] * sn; }
    const float c[4][3] = {
        { p[0] - ax[0] + ay[0], p[1] - ax[1] + ay[1], p[2] - ax[2] + ay[2] },
        { p[0] + ax[0] + ay[0], p[1] + ax[1] + ay[1], p[2] + ax[2] + ay[2] },
        { p[0] + ax[0] - ay[0], p[1] + ax[1] - ay[1], p[2] + ax[2] - ay[2] },
        { p[0] - ax[0] - ay[0], p[1] - ax[1] - ay[1], p[2] - ax[2] - ay[2] },
    };
    quad(c, uv[0], uv[1], uv[2], uv[3], cr, cg, cb, ca);
}
static void streak_atlas(const float tail[3], const float head[3], float width, const float eye[3],
                         int sprite, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    float uv[4];
    uint32_t tex;
    if (!atlas_uv(sprite, uv, &tex)) return;
    float d[3] = { head[0] - tail[0], head[1] - tail[1], head[2] - tail[2] };
    const float mid[3] = { (head[0] + tail[0]) * 0.5f, (head[1] + tail[1]) * 0.5f, (head[2] + tail[2]) * 0.5f };
    float e[3] = { eye[0] - mid[0], eye[1] - mid[1], eye[2] - mid[2] }, sd[3];
    norm(d);
    norm(e);
    cross(d, e, sd);
    norm(sd);
    const float h = width * 0.5f;
    const float c[4][3] = {
        { head[0] - sd[0] * h, head[1] - sd[1] * h, head[2] - sd[2] * h },
        { head[0] + sd[0] * h, head[1] + sd[1] * h, head[2] + sd[2] * h },
        { tail[0] + sd[0] * h, tail[1] + sd[1] * h, tail[2] + sd[2] * h },
        { tail[0] - sd[0] * h, tail[1] - sd[1] * h, tail[2] - sd[2] * h },
    };
    quad(c, uv[0], uv[1], uv[2], uv[3], cr, cg, cb, ca);
}
static uint32_t atlas_tex(int sprite) {
    return sprite >= 0 && sprite < FX_ATLAS && g_atlas[sprite].ok ? g_tc[g_atlas[sprite].tex].tex : 0;
}

/* Atlas parts (hit flashes, trailing glows), one picture at a time. */
static void draw_atlas_parts(const float right[3], const float up[3]) {
    for (int t = 0; t < g_ntc; ++t) {
        for (int i = 0; i < FX_PARTS; ++i) {
            const part *q = &g_part[i];
            if (!q->on || q->sheet != SH_COUNT || q->age < 0) continue;
            const float tt = q->age / q->life;
            int frame = (int)(tt * q->atlas_count);
            if (frame >= q->atlas_count) frame = q->atlas_count - 1;
            const int sp = q->atlas_first + frame;
            if (sp >= FX_ATLAS || !g_atlas[sp].ok || g_atlas[sp].tex != t) continue;
            /* the atlas colour (128 = 1.0) times the part's own */
            const atlas_ent *a = &g_atlas[sp];
            const float k = q->atlas_count > 1 || q->hold ? 1.0f : (tt > 0.6f ? (1.0f - tt) / 0.4f : 1.0f);
            billboard_atlas(q->p, q->s0 + (q->s1 - q->s0) * tt, q->spin, right, up, sp,
                            (uint8_t)(ps1(a->r) * q->r / 255), (uint8_t)(ps1(a->g) * q->g / 255),
                            (uint8_t)(ps1(a->b) * q->b / 255), (uint8_t)(q->a * k));
        }
        flush_tex(g_tc[t].tex, B_ADD);
    }
}

static void draw_parts(int sheet, int blend, const float right[3], const float up[3]) {
    for (int i = 0; i < FX_PARTS; ++i) {
        const part *q = &g_part[i];
        if (!q->on || q->sheet != sheet || q->blend != blend || q->age < 0) continue;
        const float t = q->age / q->life;
        int frame = q->loop_ms > 0 ? (int)(q->age / q->loop_ms) % q->frames : (int)(t * q->frames);
        if (frame >= q->frames) frame = q->frames - 1;
        const float cell = (float)g_tex_w[sheet] / (float)q->frames;
        const rect r = { cell * (float)frame, 0, cell, (float)g_tex_h[sheet] };
        const float size = q->s0 + (q->s1 - q->s0) * t;
        /* fade over the last part of the life (smoke over all of it) */
        float k = blend == B_SEMI ? 1.0f - t : (t > 0.7f ? (1.0f - t) / 0.3f : 1.0f);
        if (q->loop_ms > 0 && t < 0.1f) k = t / 0.1f;
        float p[3] = { q->p[0], q->p[1], q->p[2] };
        if (q->ground) p[1] += size * 0.45f;
        billboard(p, size, q->spin, right, up, sheet, r, q->r, q->g, q->b, (uint8_t)(q->a * k));
    }
    flush(sheet, blend);
}

/* Placeholder colours (see fx.h). Matched by a piece of the name, first
 * match wins. */
typedef struct { const char *key; uint8_t rgb[3]; } fx_colour;
static const fx_colour k_flame_colours[] = {
    { "B-VR", { 120, 170, 255 } },     /* guess: the high-thrust boosters burn blue */
    { "B-T2", { 255, 110, 70 } },
    { "B-T0", { 255, 200, 90 } },
    { "B-P35", { 255, 140, 60 } },
    { "B-P32", { 255, 165, 80 } },
};
/* Beams: each blade's wave colour (k_wave_rgb, the disc's), x 2 for 0..255.
 * The beam and its waves are the same colour (owner, 2026-12-03). */
static const fx_colour k_beam_colours[] = {
    { "MOONLIGHT", { 128, 128, 255 } },  /* blue */
    { "3303", { 255, 255, 128 } },       /* yellow */
    { "200G", { 128, 255, 128 } },       /* green */
    { "1000W", { 255, 128, 128 } },      /* red */
    { "2001", { 255, 128, 255 } },       /* purple-pink */
};
static int colour_of(const fx_colour *t, int n, const char *name, uint8_t out[3]) {
    if (!name || !name[0]) return 0;
    for (int i = 0; i < n; ++i)
        if (SDL_strcasestr(name, t[i].key)) { SDL_memcpy(out, t[i].rgb, 3); return 1; }
    return 0;
}
void fx_part_colour(const char *booster, const char *blade, uint8_t flame[3], uint8_t beam[3]) {
    static const uint8_t k_flame[3] = { 255, 165, 80 }, k_beam[3] = { 130, 195, 255 };
    if (!colour_of(k_flame_colours, (int)SDL_arraysize(k_flame_colours), booster, flame)) SDL_memcpy(flame, k_flame, 3);
    if (!colour_of(k_beam_colours, (int)SDL_arraysize(k_beam_colours), blade, beam)) SDL_memcpy(beam, k_beam, 3);
}
/* An unset rig colour (all 0) is the default. */
static void rig_colour(const uint8_t c[3], uint8_t r, uint8_t g, uint8_t b, uint8_t out[3]) {
    if (c[0] | c[1] | c[2]) SDL_memcpy(out, c, 3); else { out[0] = r; out[1] = g; out[2] = b; }
}
/* The hot core: the colour washed most of the way to white. */
static void whiter(const uint8_t c[3], float k, uint8_t out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = (uint8_t)(c[i] + (255 - c[i]) * k);
}

/* A dark blob on the floor right under each AC, as the games draw: an AC
 * high in the air is easy to place by its shadow (user, 2026-11-29). The
 * floor is the stage's under the AC (open floor: 0); the blob shrinks and
 * fades as the AC climbs and is gone past ~2,500 units up. */
static uint32_t g_shadow_tex;
/* 32 x 32 black disc, soft edge (alpha 255 in the middle to 0 at the rim). */
static uint32_t shadow_tex(void) {
    if (g_shadow_tex) return g_shadow_tex;
    static uint8_t px[32 * 32 * 4];
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            const float dx = (x + 0.5f - 16.0f) / 16.0f, dy = (y + 0.5f - 16.0f) / 16.0f;
            float d = sqrtf(dx * dx + dy * dy), a = d < 0.6f ? 1.0f : d < 1.0f ? (1.0f - d) / 0.4f : 0.0f;
            uint8_t *o = &px[(y * 32 + x) * 4];
            o[0] = o[1] = o[2] = 0; o[3] = (uint8_t)(255.0f * a);
        }
    g_shadow_tex = acr_render_texture(px, 32, 32, 0);
    return g_shadow_tex;
}
static int g_ac_shadows;   /* SHADOWS: AC SHAPE: main.c draws them with the models (demo_model_shadow_next) */
void fx_set_ac_shadows(int on) { g_ac_shadows = on; }
static void draw_shadows(const acr_gen1_battle *b) {
    for (int k = 0; k < acr_gen1_battle_fighters(b) && !g_ac_shadows; ++k) {
        const acr_gen1_fighter *fi = &b->f[k];
        const acr_gen1_ac *ac = &fi->ac;
        const int32_t gx = ac->sx / 64, gz = ac->sz / 64, feet = ac->sy / 64;
        int32_t fy = 0;                                  /* game y, down */
        if (b->stage && !acr_gen1_stage_floor(b->stage, gx, gz, feet - 8, &fy)) continue;
        const float h = (float)(fy - feet);              /* height above the floor */
        if (h < -8.0f || h > 2500.0f) continue;
        const float t = h < 0 ? 0.0f : h / 2500.0f;
        const float rad = 130.0f * (1.0f - 0.45f * t);
        const uint8_t a = (uint8_t)(200.0f * (1.0f - t));
        const float x = (float)ac->sx / 64.0f, z = (float)ac->sz / 64.0f, y = -(float)fy + 3.0f;
        const float c[4][3] = { { x - rad, y, z - rad }, { x + rad, y, z - rad },
                                { x + rad, y, z + rad }, { x - rad, y, z + rad } };
        quad(c, 0, 0, 1, 1, 0, 0, 0, a);
    }
    if (g_n) { acr_render_mesh(g_v, g_n, shadow_tex(), ACR_MESH_SEMI); g_n = 0; }
}

/* The explosion sphere (MoA explosion table 0x8009332C, spawner 0x8008C50C,
 * update 0x8008A33C): effect model 50 (FDAT 205), a unit sphere 4,096
 * across textured with the fire picture, drawn additive (pool kind 4, a
 * rigid model at a random turn). Each tick its scale grows by `growth`,
 * which changes by `change`; its colour starts at 240 and changes by
 * `dcol` a tick (bytes +0x22 / +0x26). The splash it carries reaches
 * scale / 4 (the fight's acr_gen1_blast), and the sphere is drawn that
 * size here: the draw scales the 4,096 sphere by scale / 4,096, which
 * taken literally would be 4 x the splash; to check against the game.
 * Records: 0 big (grenades, timed shells), 5 medium (model shots,
 * missile flight kinds 2-4), 18 WM-AT. A timed shell's burst is three of
 * them, three ticks apart (0x80080130); only the first hurts. */
#define FX_DOMES 24
#define FX_DOME_TRIS 96
typedef struct { uint8_t tex; float p[3][3], uv[3][2]; uint8_t rgb[3]; } dome_tri;
static dome_tri g_dome_tri[FX_DOME_TRIS];
typedef struct { uint8_t rec; float start, growth, change, life, dcol; } dome_rec;
static const dome_rec k_dome[4] = {
    { 0, 100, 512, -26, 15, -15 }, { 5, 100, 400, -40, 10, -22 }, { 18, 200, 1000, -29, 20, -11 },
    { 17, 100, 400, -40, 10, -22 },     /* MOONLIGHT's wave: #5's numbers, model 61 (blue) */
};
static struct { uint8_t on, kind; float p[3], age, m[9]; } g_dome[FX_DOMES];
/* Explosion model 61 (record 17, MOONLIGHT's wave): model 50's sphere
 * with the blue fire picture (its own palette, fx-23); -1 none. */
static int g_dome_blue = -1;
static struct { uint8_t active, life; } g_blast_seen[ACR_GEN1_MAX_BLASTS];

static void dome_load(const char *dir) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/fx/model-50.txt", dir);
    size_t size = 0;
    char *txt = SDL_LoadFile(path, &size);
    if (!txt) return;
    g_dome_tris = 0;
    for (char *line = txt; line && *line && g_dome_tris < FX_DOME_TRIS;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        char file[24];
        int c[15];
        unsigned r, g, b, semi;
        if (line[0] == 't' &&
            SDL_sscanf(line, "t %23s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %u %u %u", file,
                       &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6], &c[7], &c[8], &c[9],
                       &c[10], &c[11], &c[12], &c[13], &c[14], &r, &g, &b, &semi) == 20) {
            const int t = tex_slot(dir, file);
            if (t >= 0) {
                dome_tri *d = &g_dome_tri[g_dome_tris++];
                d->tex = (uint8_t)t;
                for (int j = 0; j < 3; ++j) {
                    const int *v = c + 5 * j;
                    d->p[j][0] = (float)v[0] / 4096.0f; d->p[j][1] = -(float)v[1] / 4096.0f; d->p[j][2] = (float)v[2] / 4096.0f;
                    d->uv[j][0] = ((float)v[3] + 0.5f) / (float)g_tc[t].w;
                    d->uv[j][1] = ((float)v[4] + 0.5f) / (float)g_tc[t].h;
                }
                d->rgb[0] = (uint8_t)r; d->rgb[1] = (uint8_t)g; d->rgb[2] = (uint8_t)b;
            }
        }
        line = next;
    }
    SDL_free(txt);
    g_dome_blue = -1;
    SDL_snprintf(path, sizeof path, "%s/fx/model-61.txt", dir);
    txt = SDL_LoadFile(path, &size);
    for (char *line = txt; line && *line;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        char file[24];
        if (line[0] == 't' && SDL_sscanf(line, "t %23s", file) == 1) { g_dome_blue = tex_slot(dir, file); break; }
        line = next;
    }
    SDL_free(txt);
}

static void dome_spawn(const float p[3], int rec, float delay_ms) {
    if (!g_dome_tris) return;
    int i = 0;
    while (i < FX_DOMES && g_dome[i].on) ++i;
    if (i == FX_DOMES) return;
    g_dome[i].on = 1;
    g_dome[i].kind = (uint8_t)(rec == 18 ? 2 : rec == 17 ? 3 : rec == 5 || rec == 11 || rec == 10 || rec == 19 ? 1 : 0);   /* #19 (the mine): drawn as the medium one */
    memcpy(g_dome[i].p, p, sizeof g_dome[i].p);
    g_dome[i].age = -delay_ms;
    /* a random turn on all three axes, as the spawner sets */
    const float a = rnd() * 6.2832f, b = rnd() * 6.2832f, c = rnd() * 6.2832f;
    const float ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b), cc = cosf(c), sc = sinf(c);
    const float m[9] = { cb * cc, -cb * sc, sb, sa * sb * cc + ca * sc, -sa * sb * sc + ca * cc, -sa * cb,
                         -ca * sb * cc + sa * sc, ca * sb * sc + sa * cc, ca * cb };
    memcpy(g_dome[i].m, m, sizeof m);
}

/* New blasts in the fight become spheres where they are. */
static void domes_watch(const acr_gen1_battle *b) {
    for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) {
        const acr_gen1_blast *bl = &b->blast[k];
        const int fresh = bl->active && (!g_blast_seen[k].active || bl->life > g_blast_seen[k].life);
        g_blast_seen[k].active = bl->active;
        g_blast_seen[k].life = bl->life;
        if (!fresh) continue;
        const float p[3] = { (float)bl->x / 64.0f, -(float)bl->y / 64.0f, (float)bl->z / 64.0f };
        const int n = bl->burst ? bl->burst : 1;
        for (int j = 0; j < n; ++j) dome_spawn(p, bl->rec, (float)(3 * j) * FX_TICK_MS);
    }
}

static void domes_draw(void) {
    for (int i = 0; i < FX_DOMES; ++i) {
        if (!g_dome[i].on || g_dome[i].age < 0) continue;
        const dome_rec *r = &k_dome[g_dome[i].kind];
        const float t = g_dome[i].age / FX_TICK_MS;
        if (t >= r->life) { g_dome[i].on = 0; continue; }
        const float scale = r->start + r->growth * t + r->change * t * (t - 1.0f) * 0.5f;
        const float rad = scale * 0.25f;
        float col = 240.0f + r->dcol * t;
        if (col < 0) col = 0;
        const float *m = g_dome[i].m, *c = g_dome[i].p;
        const int blue = g_dome[i].kind == 3 && g_dome_blue >= 0;
        for (int k = 0; k < g_dome_tris; ++k) {
            const dome_tri *d = &g_dome_tri[k];
            if (g_n + 3 > FX_VERTS) break;
            for (int j = 0; j < 3; ++j) {
                const float *q = d->p[j];
                acr_vtx *v = &g_v[g_n++];
                v->x = c[0] + (m[0] * q[0] + m[1] * q[1] + m[2] * q[2]) * rad;
                v->y = c[1] + (m[3] * q[0] + m[4] * q[1] + m[5] * q[2]) * rad;
                v->z = c[2] + (m[6] * q[0] + m[7] * q[1] + m[8] * q[2]) * rad;
                const uint8_t lv = ps1((uint8_t)(col * d->rgb[0] / 128.0f > 255 ? 255 : col * d->rgb[0] / 128.0f));
                v->r = v->g = v->b = lv; v->a = 255;
                v->u = d->uv[j][0]; v->v = d->uv[j][1];
            }
            if (k + 1 == g_dome_tris || g_dome_tri[k + 1].tex != d->tex) flush_tex(g_tc[blue ? g_dome_blue : d->tex].tex, B_ADD);
        }
    }
}

static void domes_age(float dt) {
    for (int i = 0; i < FX_DOMES; ++i) if (g_dome[i].on) g_dome[i].age += dt;
}

/* FLASH LIGHTS (SETTINGS > GRAPHICS, 2026-12-07; docs/GRAPHICS.md): the
 * effects that light their surroundings on the disc, as points of light.
 * The disc keeps up to 16 area lights a frame (0x8005B96C, list
 * 0x801ADC70): muzzle lights (unit +0x150), the impact flash word's light
 * colour (bits 10-12), timed shells in flight (strength +4, colour +9); its
 * falloff and the lamp table (0x800A40A8) are not traced, so the reach and
 * strength here are matched by eye from the flash's own size and colour.
 * Taken from what is being drawn: hot glows, fireballs, flares, energy
 * glows, fire and the explosion spheres. */
static float light_base(const part *q, float rgb[3]) {
    static const float warm[3] = { 1.0f, 0.75f, 0.5f }, fire[3] = { 1.0f, 0.6f, 0.3f };
    const float *b = NULL;
    switch (q->sheet) {
    case SH_FLASH: b = warm; break;
    case SH_BALL_GROW: case SH_BALL_FADE: case SH_FIRE: b = fire; break;
    case SH_FLARE: case SH_GLOW: case SH_SPARKS: b = warm; break;
    case SH_COUNT: {   /* atlas: the flash word's kinds (k_flash_kind) and the flares */
        const int a = q->atlas_first;
        if (a >= 8 && a <= 19) b = fire;
        else if ((a >= 20 && a <= 31) || a == 35 || a == 36) b = warm;
        else if (a == 37) { static const float blue[3] = { 0.45f, 0.6f, 1.0f }; b = blue; }
        else if (a == 38) { static const float mag[3] = { 1.0f, 0.45f, 1.0f }; b = mag; }
        break;
    }
    default: break;
    }
    if (!b) return 0;
    for (int c = 0; c < 3; ++c) rgb[c] = b[c];
    return 1;
}

int fx_lights(fx_light *out, int max) {
    int n = 0;
    float score[FX_LIGHTS_MAX];
    if (max > FX_LIGHTS_MAX) max = FX_LIGHTS_MAX;
    #define FX_PUT(L, S) do { \
        int at_ = n < max ? n++ : -1; \
        if (at_ < 0) { int lo_ = 0; for (int j_ = 1; j_ < max; ++j_) if (score[j_] < score[lo_]) lo_ = j_; \
                       if (score[lo_] < (S)) at_ = lo_; } \
        if (at_ >= 0) { out[at_] = (L); score[at_] = (S); } \
    } while (0)
    for (int i = 0; i < FX_PARTS; ++i) {
        const part *q = &g_part[i];
        if (!q->on || q->age < 0 || q->blend != B_ADD) continue;
        float base[3];
        if (!light_base(q, base)) continue;
        const float t = q->life > 0 ? q->age / q->life : 1.0f;
        const float k = q->hold ? 1.0f : 1.0f - t;
        const float size = q->s0 + (q->s1 - q->s0) * t;
        if (k <= 0.02f || size < 20.0f) continue;
        float tint[3] = { q->r / 255.0f, q->g / 255.0f, q->b / 255.0f };
        if (q->sheet == SH_COUNT && q->atlas_first < FX_ATLAS && g_atlas[q->atlas_first].ok) {
            const atlas_ent *a = &g_atlas[q->atlas_first];
            tint[0] *= ps1(a->r) / 255.0f; tint[1] *= ps1(a->g) / 255.0f; tint[2] *= ps1(a->b) / 255.0f;
        }
        fx_light l;
        memcpy(l.p, q->p, sizeof l.p);
        l.radius = SDL_clamp(size * 5.0f, 300.0f, 4000.0f);
        const float s = k * q->a / 255.0f;
        for (int c = 0; c < 3; ++c) l.rgb[c] = base[c] * (0.35f + 0.65f * tint[c]) * s;
        FX_PUT(l, s * l.radius);
    }
    for (int i = 0; i < FX_DOMES; ++i) {
        if (!g_dome[i].on || g_dome[i].age < 0) continue;
        const dome_rec *r = &k_dome[g_dome[i].kind];
        const float t = g_dome[i].age / FX_TICK_MS;
        if (t >= r->life) continue;
        const float rad = (r->start + r->growth * t + r->change * t * (t - 1.0f) * 0.5f) * 0.25f;
        const float k = 1.0f - t / r->life;
        fx_light l;
        memcpy(l.p, g_dome[i].p, sizeof l.p);
        l.radius = SDL_clamp(rad * 6.0f, 600.0f, 6000.0f);
        if (g_dome[i].kind == 3) { l.rgb[0] = 0.45f * k; l.rgb[1] = 0.6f * k; l.rgb[2] = 1.0f * k; }
        else { l.rgb[0] = 1.0f * k; l.rgb[1] = 0.6f * k; l.rgb[2] = 0.3f * k; }
        FX_PUT(l, 2.0f * k * l.radius);
    }
    #undef FX_PUT
    return n;
}

void fx_light_ac(acr_lighting *l, const float at[3], const fx_light *lights, int n) {
    if (!l || n <= 0 || l->count >= ACR_LIGHTS_MAX) return;
    float sum[3] = { 0, 0, 0 }, dir[3] = { 0, 0, 0 };
    for (int i = 0; i < n; ++i) {
        const fx_light *f = &lights[i];
        const float d[3] = { at[0] - f->p[0], at[1] - f->p[1], at[2] - f->p[2] };
        const float dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dist >= f->radius) continue;
        float w = 1.0f - dist / f->radius;
        w *= w;
        for (int c = 0; c < 3; ++c) sum[c] += f->rgb[c] * w;
        const float s = w * (f->rgb[0] + f->rgb[1] + f->rgb[2]) / (dist > 1.0f ? dist : 1.0f);
        for (int c = 0; c < 3; ++c) dir[c] += d[c] * s;   /* the way the light travels, to the AC */
    }
    if (sum[0] + sum[1] + sum[2] <= 0.01f) return;
    const float len = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    acr_light_dir *o = &l->light[l->count++];
    if (len > 0.0001f) {
        o->dx = (int16_t)(dir[0] / len * 4096.0f); o->dy = (int16_t)(dir[1] / len * 4096.0f); o->dz = (int16_t)(dir[2] / len * 4096.0f);
    } else {   /* inside the flash: from above */
        o->dx = 0; o->dy = -4096; o->dz = 0;
    }
    /* 128 = full strength on a face turned to it (120: matched by eye, 2026-12-07, so a
     * green AC turns warm but keeps its colour); a little wraps round as ambient */
    const int ch[3] = { (int)(sum[0] * 120.0f), (int)(sum[1] * 120.0f), (int)(sum[2] * 120.0f) };
    o->r = (uint8_t)SDL_clamp(ch[0], 0, 255); o->g = (uint8_t)SDL_clamp(ch[1], 0, 255); o->b = (uint8_t)SDL_clamp(ch[2], 0, 255);
    l->ambient_r = (uint8_t)SDL_min(255, l->ambient_r + ch[0] / 5);
    l->ambient_g = (uint8_t)SDL_min(255, l->ambient_g + ch[1] / 5);
    l->ambient_b = (uint8_t)SDL_min(255, l->ambient_b + ch[2] / 5);
}

static void domes_reset(void) {
    memset(g_dome, 0, sizeof g_dome);
    memset(g_blast_seen, 0, sizeof g_blast_seen);
}

/* ---- missiles' and model shots' models ----
 *
 * Master of Arena draws a missile as effect model 48 (FDAT 205; the flight
 * table 0x80093114 +0x17 names it for every flight kind) and a C model
 * shot or a timed shell as its own model (49 grenades, 53 / 54 rockets and
 * bazookas, 56 laser cannons, 60 / 65 the two-slot energy cannons). Both
 * kinds of draw go through the near view matrix, the view turned and
 * scaled by a quarter (0x801A9AF0; the AC draw's near case, VS 0x80062294
 * and 0x80062968), so a model unit is a quarter of a world unit as for the
 * ACs: the missile body is 50 x 100 in the world. Posed models (pool kind
 * 0: missiles, timed shells and most C shots) have no scale of their own;
 * C records 6, 7, 11 and 12 are rigid models (kind 4) scaled by C +2 / 4,096
 * (spawner 0x8008E6F8). A model points along its -z: the solid body at the
 * front, the see-through flame or glow behind. Faces: solid ones lit (here
 * a fixed light, matched by eye: the stage's own light isn't applied), the
 * see-through ones added (semi 2), at a quarter (4) or halved (1). */
typedef struct { uint8_t tex, semi; float p[3][3], uv[3][2]; } mesh_tri;
#define FX_MESH_FIRST 40
#define FX_MESH_COUNT 32
static struct { uint8_t tried; int n; mesh_tri *t; } g_mesh[FX_MESH_COUNT];
static char g_fx_dir[1024];
static struct { uint8_t ok, model; uint16_t sprite, size; } g_mflight[16];
static struct { uint8_t ok, rigid; uint16_t model, scale; } g_crec[20];

static void shots_load(const char *dir) {
    SDL_strlcpy(g_fx_dir, dir, sizeof g_fx_dir);
    for (int i = 0; i < FX_MESH_COUNT; ++i) {          /* a new import: read again */
        SDL_free(g_mesh[i].t);
        g_mesh[i].t = NULL; g_mesh[i].n = 0; g_mesh[i].tried = 0;
    }
    memset(g_mflight, 0, sizeof g_mflight);
    memset(g_crec, 0, sizeof g_crec);
    memset(g_wave_look, 0, sizeof g_wave_look);
    memset(g_wave_ok, 0, sizeof g_wave_ok);
    char path[1100];
    SDL_snprintf(path, sizeof path, "%s/fx/shots.txt", dir);
    size_t size = 0;
    char *txt = SDL_LoadFile(path, &size);
    if (!txt) return;
    for (char *line = txt; line && *line;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        unsigned a, b, c, d;
        if (SDL_sscanf(line, "m %u %u %u %u", &a, &b, &c, &d) == 4 && a < 16) {
            g_mflight[a].ok = 1; g_mflight[a].model = (uint8_t)b;
            g_mflight[a].sprite = (uint16_t)c; g_mflight[a].size = (uint16_t)d;
        } else if (line[0] == 'c') {
            unsigned light = 0, rgb = 0, flash = 0, blast = 255, flare = 0;
            const int got = SDL_sscanf(line, "c %u %u %u %u %u %u %u %u %u", &a, &b, &c, &d, &light, &rgb, &flash, &blast, &flare);
            if (got >= 4 && a < 20) {
                g_crec[a].ok = 1; g_crec[a].model = (uint16_t)b; g_crec[a].scale = (uint16_t)c; g_crec[a].rigid = (uint8_t)(d != 0);
                const int w = a == 7 ? 0 : a == 11 ? 1 : a == 6 ? 2 : -1;
                if (w >= 0 && b) {
                    fx_look *l = &g_wave_look[w];
                    l->family = FX_FAM_MODEL;
                    l->model = (uint16_t)b;
                    l->width = (uint16_t)c;
                    if (got == 9) {
                        l->light = (uint16_t)(light > 65535 ? 65535 : light);
                        l->light_tint[0] = (uint8_t)(rgb >> 16); l->light_tint[1] = (uint8_t)(rgb >> 8); l->light_tint[2] = (uint8_t)rgb;
                        l->hit_flash = flash;
                        l->flare = (uint16_t)flare;
                    }
                    /* The fight's own blast (acr_gen1_battle.h Blade waves)
                     * draws the explosion: record 0, or 17 for MOONLIGHT. */
                    l->blast = (uint8_t)(got == 9 ? blast : a == 6 ? 17 : 0);
                    g_wave_ok[w] = 1;
                }
            }
        }
        line = next;
    }
    SDL_free(txt);
}

/* Effect model `slot` (fx/model-NN.txt), read on first use; NULL if the
 * import hasn't got it. */
static const mesh_tri *mesh_of(int slot, int *count) {
    if (slot < FX_MESH_FIRST || slot >= FX_MESH_FIRST + FX_MESH_COUNT || !g_fx_dir[0]) return NULL;
    const int i = slot - FX_MESH_FIRST;
    if (!g_mesh[i].tried) {
        g_mesh[i].tried = 1;
        char path[1100];
        SDL_snprintf(path, sizeof path, "%s/fx/model-%02d.txt", g_fx_dir, slot);
        size_t size = 0;
        char *txt = SDL_LoadFile(path, &size);
        int cap = 0;
        for (char *line = txt; line && *line;) {
            char *next = SDL_strchr(line, '\n');
            if (next) *next++ = 0;
            char file[24];
            int c[15];
            unsigned r, g, b, semi;
            if (line[0] == 't' &&
                SDL_sscanf(line, "t %23s %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %u %u %u", file,
                           &c[0], &c[1], &c[2], &c[3], &c[4], &c[5], &c[6], &c[7], &c[8], &c[9],
                           &c[10], &c[11], &c[12], &c[13], &c[14], &r, &g, &b, &semi) == 20) {
                const int t = tex_slot_ex(g_fx_dir, file, semi == 0);
                if (t >= 0) {
                    if (g_mesh[i].n == cap) {
                        cap = cap ? cap * 2 : 64;
                        mesh_tri *grown = SDL_realloc(g_mesh[i].t, (size_t)cap * sizeof *grown);
                        if (!grown) break;
                        g_mesh[i].t = grown;
                    }
                    mesh_tri *d = &g_mesh[i].t[g_mesh[i].n++];
                    d->tex = (uint8_t)t;
                    d->semi = (uint8_t)semi;
                    for (int j = 0; j < 3; ++j) {
                        const int *v = c + 5 * j;
                        d->p[j][0] = (float)v[0]; d->p[j][1] = (float)v[1]; d->p[j][2] = (float)v[2];
                        d->uv[j][0] = ((float)v[3] + 0.5f) / (float)g_tc[t].w;
                        d->uv[j][1] = ((float)v[4] + 0.5f) / (float)g_tc[t].h;
                    }
                }
            }
            line = next;
        }
        SDL_free(txt);
    }
    *count = g_mesh[i].n;
    return g_mesh[i].n ? g_mesh[i].t : NULL;
}

/* A missile's flight row, by its flight kind (fighters' and enemy ACs'
 * missiles: the player's own rows; other units' seeking missiles fly by
 * other rows and draw the common body). */
static int missile_kind(const acr_gen1_shot *s) {
    return (s->owner < ACR_GEN1_MAX_FIGHTERS || s->eac) && s->flight.kind < 16 ? s->flight.kind : -1;
}

/* The motor burns (MoA 0x8008907C): from ignition until the fuel runs out;
 * the vertical missile (kind 4) from launch. */
static int missile_burning(const acr_gen1_shot *s) {
    if (!s->missile || s->age >= s->flight.fuel) return 0;
    return s->age >= s->ignition || s->flight.kind == 4;
}

/* The exhaust flare it leaves each tick the motor burns: the flight table's
 * sprite (+0x08) and size (+0x0A). WM-AT (flight kind 5) leaves none: its
 * update skips the flare (s7 = 2 at 0x800890BC). */
static int missile_flare(const acr_gen1_shot *s, uint16_t *sprite, uint16_t *size) {
    const int kind = missile_kind(s);
    if (kind < 0 || kind == 5 || !g_mflight[kind].ok || !g_mflight[kind].size || !missile_burning(s)) return 0;
    *sprite = g_mflight[kind].sprite;
    *size = g_mflight[kind].size;
    return 1;
}

/* What model a shot draws as and its scale (world units a model unit);
 * 0 for none. */
static int shot_model(int k, const acr_gen1_shot *s, float *scale) {
    *scale = ACR_GEN1_MODEL_SCALE;
    if (s->missile) {
        const int kind = missile_kind(s);
        return kind >= 0 && g_mflight[kind].ok ? g_mflight[kind].model : 48;
    }
    const fx_look *l = g_seen[k].on ? g_seen[k].fl : NULL;
    /* WRR-10's mine (spawner 0x8008D38C): effect model 63, rigid, scaled
     * by its record's 0x500 / 4,096 on all three axes. */
    if (s->mine) { *scale = ACR_GEN1_MODEL_SCALE * 1280.0f / 4096.0f; return 63; }
    if (!l || l->family != FX_FAM_MODEL || !l->model) return 0;
    for (int r = 0; r < 20; ++r)
        if (g_crec[r].ok && g_crec[r].rigid && g_crec[r].model == l->model && g_crec[r].scale == l->width) {
            *scale = ACR_GEN1_MODEL_SCALE * (float)l->width / 4096.0f;
            break;
        }
    return l->model;
}

/* The way a shot points, in the game's space (y down). */
static void shot_ahead(int k, const acr_gen1_shot *s, float f[3]) {
    /* The vertical missile before ignition turns its heading toward the
     * target while still rising as launched: drawn along its way up. */
    if (s->missile && !(s->flight.kind == 4 && s->age < s->ignition)) {
        const float yaw = (float)s->yaw * (6.2831853f / 4096.0f), pitch = (float)s->pitch * (6.2831853f / 4096.0f);
        f[0] = sinf(yaw) * cosf(pitch); f[1] = -sinf(pitch); f[2] = cosf(yaw) * cosf(pitch);
        return;
    }
    float d[3] = { (float)s->vx, (float)s->vy, (float)s->vz };
    if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 1e-6f) { d[0] = g_seen[k].dir[0]; d[1] = -g_seen[k].dir[1]; d[2] = g_seen[k].dir[2]; }
    norm(d);
    memcpy(f, d, sizeof d);
}

/* Draws every shot model's faces of one kind: solid (pass 0) or
 * see-through (pass 1). */
static void shot_models_draw(const acr_gen1_battle *b, int pass) {
    static const float k_light[3] = { 0.39f, 0.83f, 0.39f };   /* matched by eye */
    for (int t = 0; t < g_ntc; ++t) {
        for (int blend = 0; blend < (pass ? 2 : 1); ++blend) {
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                if (g2_shot(k) || g2_missile(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
                const acr_gen1_shot *s = &b->shot[k];
                if (!s->active || !g_seen[k].on) continue;
                float scale;
                int n = 0;
                const mesh_tri *m = mesh_of(shot_model(k, s, &scale), &n);
                if (!m) continue;
                float F[3], R[3], D[3];
                shot_ahead(k, s, F);
                R[0] = F[2]; R[1] = 0; R[2] = -F[0];
                if (R[0] * R[0] + R[2] * R[2] < 1e-6f) { R[0] = 1; R[2] = 0; }
                norm(R);
                cross(F, R, D);
                const float c[3] = { (float)s->x / 64.0f, (float)s->y / 64.0f, (float)s->z / 64.0f };   /* game space */
                for (int i = 0; i < n; ++i) {
                    const mesh_tri *d = &m[i];
                    if (d->tex != t) continue;
                    if (pass == 0 ? d->semi != 0 : d->semi == 0 || (blend == 0) == (d->semi == 1)) continue;
                    if (g_n + 3 > FX_VERTS) {       /* full: draw what there is */
                        if (pass == 0) acr_render_mesh(g_v, g_n, g_tc[t].tex, ACR_MESH_PS1_TEXEL);
                        else acr_render_mesh(g_v, g_n, g_tc[t].tex, blend ? ACR_MESH_SEMI : ACR_MESH_ADD);
                        g_n = 0;
                    }
                    float w[3][3];
                    for (int j = 0; j < 3; ++j) {
                        const float *q = d->p[j];
                        for (int a = 0; a < 3; ++a) w[j][a] = c[a] + (q[0] * R[a] + q[1] * D[a] - q[2] * F[a]) * scale;
                        w[j][1] = -w[j][1];                    /* the drawn world: y up */
                    }
                    uint8_t lv = 255, al = 255;
                    uint8_t tint[3] = { 255, 255, 255 };
                    if (s->wave && g_seen[k].wave) {   /* the blade's colour, 4 down a tick */
                        for (int c = 0; c < 3; ++c) {
                            const int v = (int)g_seen[k].wave_rgb[c] - 4 * (int)s->age;
                            tint[c] = ps1((uint8_t)(v > 0 ? v : 0));
                        }
                    }
                    if (d->semi == 0) {
                        const float e1[3] = { w[1][0] - w[0][0], w[1][1] - w[0][1], w[1][2] - w[0][2] };
                        const float e2[3] = { w[2][0] - w[0][0], w[2][1] - w[0][1], w[2][2] - w[0][2] };
                        float nr[3];
                        cross(e1, e2, nr);
                        norm(nr);
                        const float sh = 0.45f + 0.55f * fabsf(nr[0] * k_light[0] + nr[1] * k_light[1] + nr[2] * k_light[2]);
                        lv = (uint8_t)(128.0f * sh);           /* 128: the texel as it is */
                    } else if (d->semi == 4) lv = 64;          /* screen + a quarter */
                    else if (d->semi == 1) al = 128;           /* half and half */
                    for (int j = 0; j < 3; ++j) {
                        acr_vtx *v = &g_v[g_n++];
                        v->x = w[j][0]; v->y = w[j][1]; v->z = w[j][2];
                        v->r = (uint8_t)(lv * tint[0] / 255); v->g = (uint8_t)(lv * tint[1] / 255);
                        v->b = (uint8_t)(lv * tint[2] / 255); v->a = al;
                        v->u = d->uv[j][0]; v->v = d->uv[j][1];
                    }
                }
            }
            if (!g_n) continue;
            if (pass == 0) acr_render_mesh(g_v, g_n, g_tc[t].tex, ACR_MESH_PS1_TEXEL);
            else acr_render_mesh(g_v, g_n, g_tc[t].tex, blend ? ACR_MESH_SEMI : ACR_MESH_ADD);
            g_n = 0;
        }
    }
}

/* 1 when shot k draws as its model (the stand-in streaks then stay off). */
static int shot_has_model(int k, const acr_gen1_shot *s) {
    float scale;
    int n = 0;
    if (g2_missile(k)) return 1;   /* [Gen2] AC2's body (fx_gen2.c) */
    return mesh_of(shot_model(k, s, &scale), &n) != NULL;
}

/* GLOW (SETTINGS > GRAPHICS, 2026-12-07; docs/GRAPHICS.md): a soft halo
 * added round each glowing effect, not on the disc. One white falloff
 * texture of our own, tinted per halo, so it never depends on the
 * disc's pictures; drawn last of the glows, one batch. Kept faint (at most
 * about 40 % of the effect's colour) so shots and ACs stay easy to read. */
static int g_glow;
static uint32_t g_halo_tex;
void fx_set_glow(int on) { g_glow = on; }
static uint32_t halo_tex(void) {
    if (g_halo_tex) return g_halo_tex;
    static uint8_t px[64 * 64 * 4];
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) {
            const float dx = (x + 0.5f - 32.0f) / 32.0f, dy = (y + 0.5f - 32.0f) / 32.0f;
            float a = 1.0f - sqrtf(dx * dx + dy * dy);
            a = a < 0.0f ? 0.0f : a * a;
            uint8_t *o = &px[(y * 64 + x) * 4];
            o[0] = o[1] = o[2] = 255; o[3] = (uint8_t)(255.0f * a);
        }
    g_halo_tex = acr_render_texture(px, 64, 64, 0);
    return g_halo_tex;
}
static void halo(const float p[3], float size, const float right[3], const float up[3], float r, float g, float b) {
    const float h = size * 0.5f;
    const float c[4][3] = {
        { p[0] - right[0] * h + up[0] * h, p[1] - right[1] * h + up[1] * h, p[2] - right[2] * h + up[2] * h },
        { p[0] + right[0] * h + up[0] * h, p[1] + right[1] * h + up[1] * h, p[2] + right[2] * h + up[2] * h },
        { p[0] + right[0] * h - up[0] * h, p[1] + right[1] * h - up[1] * h, p[2] + right[2] * h - up[2] * h },
        { p[0] - right[0] * h - up[0] * h, p[1] - right[1] * h - up[1] * h, p[2] - right[2] * h - up[2] * h },
    };
    const float m = 255.0f;
    quad(c, 0, 0, 1, 1, (uint8_t)SDL_clamp(r * m, 0, 255), (uint8_t)SDL_clamp(g * m, 0, 255),
         (uint8_t)SDL_clamp(b * m, 0, 255), 255);
}
static void draw_halos(const acr_gen1_battle *b, const float right[3], const float up[3]) {
    if (!g_glow) return;
    const uint32_t tex = halo_tex();
    g_n = 0;
    fx_light l[FX_LIGHTS_MAX];
    const int n = fx_lights(l, FX_LIGHTS_MAX);
    for (int i = 0; i < n; ++i)   /* flashes, fireballs, flares, explosions */
        halo(l[i].p, l[i].radius * 0.4f, right, up, l[i].rgb[0] * 0.4f, l[i].rgb[1] * 0.4f, l[i].rgb[2] * 0.4f);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {   /* shots in flight: energy shots and glowing blobs */
        if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
        const acr_gen1_shot *sh = &b->shot[k];
        if (!sh->active || sh->missile || !g_seen[k].on) continue;
        const fx_look *fl = g_seen[k].fl;
        const look *lk = g_seen[k].look;
        float rgb[3], w;
        if (fl && fl->family >= 0) {   /* the disc's look: energy streaks and billboards */
            if (fl->family != FX_FAM_ENERGY && fl->family != FX_FAM_BILLBOARD) continue;
            const int tinted = fl->tint[0] | fl->tint[1] | fl->tint[2];
            const atlas_ent *a = fl->sprite < FX_ATLAS ? &g_atlas[fl->sprite] : NULL;
            for (int c = 0; c < 3; ++c) rgb[c] = (tinted ? ps1(fl->tint[c]) : a && a->ok ? ps1((&a->r)[c]) : 200) / 255.0f;
            w = fl->width > 0 ? (float)fl->width : 26.0f;
        } else if (lk && (g_seen[k].energy || lk->look == LOOK_ENERGY || lk->look == LOOK_BLOB)) {
            rgb[0] = lk->r / 255.0f; rgb[1] = lk->g / 255.0f; rgb[2] = lk->b / 255.0f;
            w = lk->width > 0 ? lk->width : 26.0f;
        } else continue;
        float p[3];
        shot_pos(sh, p);
        const float size = SDL_clamp(w * 7.0f, 120.0f, 600.0f);
        halo(p, size, right, up, rgb[0] * 0.3f, rgb[1] * 0.3f, rgb[2] * 0.3f);
        /* Laser and beam bolts (energy streaks, 2026-12-07): the glow runs
         * down the streak too, smaller and fainter toward its tail. */
        if (fl && fl->family == FX_FAM_ENERGY) {
            float len = (float)(fl->trail ? fl->trail : 1) * g_seen[k].tick_speed;
            if ((float)sh->travelled < len) len = (float)sh->travelled;
            const float *d = g_seen[k].dir;
            for (int i = 1; i <= 3 && len > size * 0.25f; ++i) {
                const float t = (float)i / 3.0f, q[3] = { p[0] - d[0] * len * t, p[1] - d[1] * len * t, p[2] - d[2] * len * t };
                const float c = 0.24f * (1.0f - t * 0.6f);
                halo(q, size * (1.0f - t * 0.35f), right, up, rgb[0] * c, rgb[1] * c, rgb[2] * c);
            }
        }
    }
    /* Laser blades (2026-12-07): a steady glow along the lit beam, in the
     * blade's colour. Not strobed with the beam, so it reads as one soft
     * light on a CRT rather than a flicker. */
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        const acr_gen1_fighter *f = &b->f[k];
        const float g = f->ap > 0 && has_blade(f) ? blade_glow_k(k, f->swing) : 0.0f;
        if (g <= 0.0f) continue;
        fx_rig r;
        rig_of(b, k, &r);
        if (!r.blade_ok) continue;
        float base[3], end[3];
        blade_line(b, k, &r, base, end);
        uint8_t bc[3];
        rig_colour(r.beam, 130, 195, 255, bc);
        const float c = 0.22f * g / 255.0f;
        for (int i = 0; i <= 4; ++i) {
            const float t = (float)i / 4.0f, q[3] = { base[0] + (end[0] - base[0]) * t, base[1] + (end[1] - base[1]) * t,
                                                     base[2] + (end[2] - base[2]) * t };
            halo(q, 150.0f, right, up, bc[0] * c, bc[1] * c, bc[2] * c);
        }
    }
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) {   /* boost flames */
        if (!g_boosting[k] || !g_rig_ok[k]) continue;
        const fx_rig *r = &g_rig[k];
        for (int q = 0; q < r->nozzles && q < 4; ++q)
            halo(r->nozzle[q], 130.0f, right, up, r->flame[0] / 255.0f * 0.16f, r->flame[1] / 255.0f * 0.16f,
                 r->flame[2] / 255.0f * 0.16f);
    }
    flush_tex(tex, B_ADD);
}

void fx_draw(const acr_gen1_battle *b, const float eye[3], const float fwd[3]) {
    draw_shadows(b);
    float f[3] = { fwd[0], fwd[1], fwd[2] }, right[3], up[3];
    const float world_up[3] = { 0, 1, 0 };
    norm(f);
    cross(f, world_up, right);
    norm(right);
    cross(right, f, up);
    norm(up);
    g_n = 0;
    shot_models_draw(b, 0);             /* missiles' and model shots' solid faces */

    /* Debris chips: solid triangles, lit from above by their facing (one
     * plain texel of the glow sheet's middle). */
    {
        const float tu = 0.5f, tv = 0.5f;
        for (int i = 0; i < FX_CHIPS; ++i) {
            if (!g_chip[i].on) continue;
            const float *ax = g_chip[i].axis, cs = cosf(g_chip[i].ang), sn = sinf(g_chip[i].ang);
            float w[3][3];
            for (int v = 0; v < 3; ++v) {            /* Rodrigues: turn the corner about the axis */
                const float *o = g_chip[i].tri[v];
                const float d = ax[0] * o[0] + ax[1] * o[1] + ax[2] * o[2];
                float cr[3];
                cross(ax, o, cr);
                for (int c = 0; c < 3; ++c) w[v][c] = g_chip[i].p[c] + o[c] * cs + cr[c] * sn + ax[c] * d * (1.0f - cs);
            }
            const float e1[3] = { w[1][0] - w[0][0], w[1][1] - w[0][1], w[1][2] - w[0][2] };
            const float e2[3] = { w[2][0] - w[0][0], w[2][1] - w[0][1], w[2][2] - w[0][2] };
            float nrm[3];
            cross(e1, e2, nrm);
            norm(nrm);
            const float shade = 0.45f + 0.55f * fabsf(nrm[1]);
            const float left = 1.0f - g_chip[i].age / g_chip[i].life;
            const uint8_t a = (uint8_t)(255 * (left < 0.25f ? left * 4.0f : 1.0f));
            const float c4[4][3] = { { w[0][0], w[0][1], w[0][2] }, { w[1][0], w[1][1], w[1][2] },
                                     { w[2][0], w[2][1], w[2][2] }, { w[2][0], w[2][1], w[2][2] } };
            quad(c4, tu, tv, tu, tv, (uint8_t)(g_chip[i].rgb[0] * shade), (uint8_t)(g_chip[i].rgb[1] * shade),
                 (uint8_t)(g_chip[i].rgb[2] * shade), a);
        }
        flush(SH_GLOW, B_SEMI);
    }

    /* MORE EFFECTS: shock rings, flat on the ground (under the smoke). */
    for (int i = 0; i < FX_RINGS; ++i) {
        if (!g_ring[i].on) continue;
        const float t = g_ring[i].age / g_ring[i].life, e = 1.0f - (1.0f - t) * (1.0f - t);   /* fast, then slowing */
        const float r = g_ring[i].r0 + (g_ring[i].r1 - g_ring[i].r0) * e, *p = g_ring[i].p;
        const float k = (1.0f - t) * (1.0f - t);
        const float c4[4][3] = { { p[0] - r, p[1], p[2] - r }, { p[0] + r, p[1], p[2] - r },
                                 { p[0] + r, p[1], p[2] + r }, { p[0] - r, p[1], p[2] + r } };
        quad(c4, 0, 0, 1, 1, g_ring[i].rgb[0], g_ring[i].rgb[1], g_ring[i].rgb[2], (uint8_t)(230.0f * k));
    }
    if (g_n) { acr_render_mesh(g_v, g_n, ring_tex(), ACR_MESH_ADD); g_n = 0; }

    /* Smoke first (see-through, drawn over by the glows), then the glows. */
    for (int s = 0; s < SH_COUNT; ++s) draw_parts(s, B_SEMI, right, up);
    for (int s = 0; s < SH_COUNT; ++s) draw_parts(s, B_ADD, right, up);
    draw_atlas_parts(right, up);

    /* The disc's shot looks (fx_look): A bullet and D energy streaks from
     * the head back to a tail that waits `trail` ticks at the muzzle, so
     * they grow to trail x speed and then slide (A update 0x80088674, D
     * 0x8008D584); drawn as a quad of constant screen width, half-width =
     * width x 40 / (depth / 4) pixels at the VS projection (H = 160), which
     * is `width` world units (streak draw 0x800645D8); colour = the table's
     * tint (128 = 1.0), added. B shots: the atlas sprite as a billboard at
     * the head, `width` either side (a guess, the billboard draw 0x80064C68
     * is not traced). Ended streaks shrink into where they stopped. */
    for (int t = 0; t < g_ntc; ++t) {
        const uint32_t tex = g_tc[t].tex;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
            const acr_gen1_shot *s = &b->shot[k];
            const fx_look *l = s->active && !s->missile && g_seen[k].on ? g_seen[k].fl : NULL;
            if (!l || l->family < 0 || atlas_tex(l->sprite) != tex) continue;
            float p[3];
            shot_pos(s, p);
            const float *d = g_seen[k].dir;
            if (l->family == FX_FAM_STREAK || l->family == FX_FAM_ENERGY) {
                float len = (float)(l->trail ? l->trail : 1) * g_seen[k].tick_speed;
                if ((float)s->travelled < len) len = (float)s->travelled;
                if (len < 1.0f) len = 1.0f;
                const float tail[3] = { p[0] - d[0] * len, p[1] - d[1] * len, p[2] - d[2] * len };
                streak_atlas(tail, p, (float)l->width * 2.0f, eye, l->sprite, ps1(l->tint[0]), ps1(l->tint[1]), ps1(l->tint[2]), 255);
            } else if (l->family == FX_FAM_BILLBOARD || l->family == FX_FAM_DISPENSER) {   /* a bomb: its glow */
                /* The flamethrower's shot is the fireball (sprites 8-19, the
                 * flash table's kind 0) played over its flight, a frame a
                 * step; drawn as frame 8 alone it was a small square
                 * (community report, 2026-12-03). */
                unsigned spr = l->sprite;
                if (l->family == FX_FAM_BILLBOARD && spr == 8 && g_seen[k].tick_speed > 0.0f) {
                    unsigned fr = (unsigned)((float)s->travelled / g_seen[k].tick_speed);
                    if (fr > 11) fr = 11;
                    if (g_atlas[8 + fr].ok && atlas_tex(8 + fr) == tex) spr = 8 + fr;
                }
                const atlas_ent *a = &g_atlas[spr];
                const int own = l->family == FX_FAM_DISPENSER && (l->tint[0] | l->tint[1] | l->tint[2]);   /* X15-EX's tint */
                billboard_atlas(p, (float)l->width * 2.0f, 0, right, up, spr, ps1(own ? l->tint[0] : a->r),
                                ps1(own ? l->tint[1] : a->g), ps1(own ? l->tint[2] : a->b), 255);
            }
        }
        for (int i = 0; i < FX_GHOSTS; ++i) {
            if (!g_ghost[i].on || atlas_tex(g_ghost[i].sprite) != tex) continue;
            const float *h = g_ghost[i].head, *d = g_ghost[i].dir, len = g_ghost[i].len;
            const float tail[3] = { h[0] - d[0] * len, h[1] - d[1] * len, h[2] - d[2] * len };
            streak_atlas(tail, h, g_ghost[i].width, eye, g_ghost[i].sprite, g_ghost[i].rgb[0], g_ghost[i].rgb[1], g_ghost[i].rgb[2], 255);
        }
        flush_tex(tex, B_ADD);
    }

    /* The interceptor's red lines: plain colour (one texel of the glow sheet). */
    {
        int any = 0;
        for (int i = 0; i < FX_ILINES; ++i) {
            if (!g_iline[i].on) continue;
            any = 1;
            const rect solid = { (float)g_tex_w[SH_GLOW] * 0.5f, (float)g_tex_h[SH_GLOW] * 0.5f, 0.0f, 0.0f };
            streak(g_iline[i].a, g_iline[i].b, 6.0f, eye, SH_GLOW, solid, 250, 50, 0, 255);
        }
        if (any) flush(SH_GLOW, B_SEMI);
    }

    /* Missiles' exhaust ribbons: sprite 34 stretched along each segment,
     * added in grey that fades over 20 ticks (see ribbon_add). */
    {
        const uint32_t tex = atlas_tex(RIBBON_SPRITE);
        if (tex) {
            for (int i = 0; i < FX_RIBBONS; ++i) {
                if (!g_ribbon[i].on) continue;
                const float c = 80.0f - 4.0f * g_ribbon[i].age / (1000.0f / 22.0f);
                if (c <= 0.0f) continue;
                const uint8_t g = ps1((uint8_t)c);
                streak_atlas(g_ribbon[i].a, g_ribbon[i].b, g_ribbon[i].width * 2.0f, eye, RIBBON_SPRITE, g, g, g, 255);
            }
            flush_tex(tex, B_ADD);
        }
    }

    /* The shots themselves. */
    const float flick = 0.85f + 0.15f * sinf(g_now_ms * 0.09f);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active) continue;
        float p[3];
        shot_pos(s, p);
        float d[3] = { (float)s->vx, -(float)s->vy, (float)s->vz };
        const float speed = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / 64.0f;
        norm(d);
        if (shot_has_model(k, s)) continue;   /* drawn as its model */
        if (s->missile) {
            /* the rocket flame behind, nozzle at the missile */
            const float len = 70.0f * flick;
            const float tail[3] = { p[0] - d[0] * len, p[1] - d[1] * len, p[2] - d[2] * len };
            streak(tail, p, 30.0f, eye, SH_SHOTS, k_plume, 255, 170, 90, 255);
        } else {
            const fx_look *dl = g_seen[k].on ? g_seen[k].fl : NULL;
            if (dl && (dl->family == FX_FAM_STREAK || dl->family == FX_FAM_ENERGY || dl->family == FX_FAM_BILLBOARD) &&
                atlas_tex(dl->sprite)) continue;        /* drawn above, from the disc */
            const look *lk = g_seen[k].on && g_seen[k].look ? g_seen[k].look : &k_look_shell;
            if (lk->look == LOOK_BLOB || lk->look == LOOK_ROCKET) {
                /* round front at the shot, tail narrowing behind it */
                float len = lk->length;
                if ((float)s->travelled < len) len = (float)s->travelled > 25.0f ? (float)s->travelled : 25.0f;
                const float tail[3] = { p[0] - d[0] * len, p[1] - d[1] * len, p[2] - d[2] * len };
                const float head[3] = { p[0] + d[0] * lk->width * 0.3f, p[1] + d[1] * lk->width * 0.3f, p[2] + d[2] * lk->width * 0.3f };
                streak(tail, head, lk->width, eye, SH_SHOTS, k_plume, lk->r, lk->g, lk->b, 255);
                continue;
            }
            float len = speed * 1.6f;
            if (len < 60.0f) len = 60.0f;
            if (len > 280.0f) len = 280.0f;
            if ((float)s->travelled < len) len = (float)s->travelled > 20.0f ? (float)s->travelled : 20.0f;
            const float tail[3] = { p[0] - d[0] * len, p[1] - d[1] * len, p[2] - d[2] * len };
            if (lk->look == LOOK_ENERGY) streak(tail, p, lk->width, eye, SH_SHOTS, k_beam, lk->r, lk->g, lk->b, 255);
            else streak(tail, p, lk->width, eye, SH_SHOTS, k_tracer, lk->r, lk->g, lk->b, 255);
        }
    }
    flush(SH_SHOTS, B_ADD);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active) continue;
        float p[3];
        shot_pos(s, p);
        if (s->missile && !shot_has_model(k, s)) billboard(p, 26.0f * flick, 0, right, up, SH_SHOTS, k_head, 255, 240, 200, 255);
    }
    flush(SH_SHOTS, B_ADD);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active || s->missile || !(g_seen[k].on && g_seen[k].energy)) continue;
        if (g_seen[k].fl && g_seen[k].fl->family >= 0 && atlas_tex(g_seen[k].fl->sprite)) continue;   /* the disc's look has its own glow */
        float p[3];
        shot_pos(s, p);
        const rect all = { 0, 0, (float)g_tex_w[SH_GLOW], (float)g_tex_h[SH_GLOW] };
        billboard(p, 50.0f * flick, 0, right, up, SH_GLOW, all, 140, 200, 255, 255);
    }
    flush(SH_GLOW, B_ADD);

        /* Booster flames: a flickering plume out of each nozzle, backward and
     * a little down, longer for a moment as it lights; a hot glow on the
     * nozzle. */
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        if (!g_boosting[k]) continue;
        fx_rig r;
        rig_of(b, k, &r);
        const float fl = 0.8f + 0.2f * sinf(g_now_ms * 0.11f + k * 1.7f) + 0.08f * (rnd() - 0.5f);
        const float lit = g_boost_ms[k] < 120.0f ? 1.0f + 0.6f * (1.0f - g_boost_ms[k] / 120.0f) : 1.0f;
        float d[3] = { r.back[0], -0.35f, r.back[2] };
        norm(d);
        for (int n = 0; n < r.nozzles; ++n) {
            const float *p = r.nozzle[n];
            const float len = 62.0f * fl * lit, core = 30.0f * fl * lit;
            const float tail[3] = { p[0] + d[0] * len, p[1] + d[1] * len, p[2] + d[2] * len };
            const float tail2[3] = { p[0] + d[0] * core, p[1] + d[1] * core, p[2] + d[2] * core };
            uint8_t c[3], w[3];
            rig_colour(r.flame, 255, 165, 80, c);
            whiter(c, 0.75f, w);
            streak(tail, p, 30.0f, eye, SH_SHOTS, k_plume, c[0], c[1], c[2], 230);
            streak(tail2, p, 16.0f, eye, SH_SHOTS, k_plume, w[0], w[1], w[2], 255);
        }
    }
    /* [Gen2] an AC2 extension booster: a plume out of each shoulder pod */
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        if (!g_ext_flame[k] || b->f[k].ap <= 0) continue;
        const acr_gen1_ac *ac = &b->f[k].ac;
        const float yaw = (float)ac->syaw * (6.2831853f / 4096.0f), fx = sinf(yaw), fz = cosf(yaw);
        const float rx = cosf(yaw), rz = -sinf(yaw);
        const float x = (float)ac->sx / 64.0f, y = -(float)ac->sy / 64.0f, z = (float)ac->sz / 64.0f;
        const float side = 2.9f * 20.875f, up = 9.0f * 20.875f;
        const float fl = 0.8f + 0.2f * sinf(g_now_ms * 0.13f + k * 2.3f) + 0.08f * (rnd() - 0.5f);
        float d[3] = { fx, 0.15f, fz };   /* the back booster blows forward */
        if (g_ext_flame[k] == 2) { d[0] = 0.0f; d[1] = 1.0f; d[2] = 0.0f; }   /* the dive booster up */
        norm(d);
        for (int n = 0; n < 2; ++n) {
            const float sg = n ? 1.0f : -1.0f;
            const float p[3] = { x + rx * side * sg, y + up, z + rz * side * sg };
            const float len = 52.0f * fl, core = 24.0f * fl;
            const float tail[3] = { p[0] + d[0] * len, p[1] + d[1] * len, p[2] + d[2] * len };
            const float tail2[3] = { p[0] + d[0] * core, p[1] + d[1] * core, p[2] + d[2] * core };
            streak(tail, p, 24.0f, eye, SH_SHOTS, k_plume, 255, 165, 80, 230);
            streak(tail2, p, 12.0f, eye, SH_SHOTS, k_plume, 255, 235, 200, 255);
        }
    }
    flush(SH_SHOTS, B_ADD);
    shot_models_draw(b, 1);             /* their flames and glows */
    domes_draw();                       /* explosion spheres */
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        if (!g_boosting[k]) continue;
        fx_rig r;
        rig_of(b, k, &r);
        const rect all = { 0, 0, (float)g_tex_w[SH_GLOW], (float)g_tex_h[SH_GLOW] };
        uint8_t c[3], w[3];
        rig_colour(r.flame, 255, 165, 80, c);
        whiter(c, 0.35f, w);
        for (int n = 0; n < r.nozzles; ++n)
            billboard(r.nozzle[n], 34.0f * flick, 0, right, up, SH_GLOW, all, w[0], w[1], w[2], 220);
    }
    /* Lit shots (model shots with a light, timed shells): the light they
     * cast in flight, as a soft glow round them (C +0x0C / +0x10). */
    {
        const rect all = { 0, 0, (float)g_tex_w[SH_GLOW], (float)g_tex_h[SH_GLOW] };
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
            const fx_look *fl = g_seen[k].on && b->shot[k].active ? g_seen[k].fl : NULL;
            if (!fl || !fl->light) continue;
            float p[3];
            shot_pos(&b->shot[k], p);
            const float sz = (float)fl->light * 0.18f * flick;
            billboard(p, sz, 0, right, up, SH_GLOW, all, ps1(fl->light_tint[0]), ps1(fl->light_tint[1]),
                      ps1(fl->light_tint[2]), 110);
        }
    }
    flush(SH_GLOW, B_ADD);
    /* Timed shells (WC-GN230, WC-IR24) in flight: each tick the shell update
     * (MoA 0x80089C70 -> 0x8008A660) puts the white lens flare (sprite 35)
     * on the shell, size 500, for that tick only, and lights the area warm
     * white (0x8005B96C, fac896, 1600: the glow above). */
    if (g_atlas_ok && g_atlas[35].ok) {
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            if (g2_shot(k)) continue;   /* [Gen2] drawn by fx_gen2.c */
            const fx_look *fl = g_seen[k].on && b->shot[k].active ? g_seen[k].fl : NULL;
            if (!fl || !fl->timed) continue;
            float p[3];
            shot_pos(&b->shot[k], p);
            const atlas_ent *a = &g_atlas[35];
            billboard_atlas(p, 500.0f * flick, 0, right, up, 35, ps1(a->r), ps1(a->g), ps1(a->b), 255);
        }
        flush_tex(g_tc[g_atlas[35].tex].tex, B_ADD);
    }

    draw_contrails(eye);   /* GRAPHICS > CONTRAILS (same sheet and blend as the beam below) */
    /* The blade: a light beam out of the hand along the forearm, its core
     * white, with a fading sheet over the last ~0.1 s of the slash. */
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        const acr_gen1_fighter *f = &b->f[k];
        const float g = f->ap > 0 && has_blade(f) ? blade_glow_k(k, f->swing) * beam_strobe(f) : 0.0f;
        if (g <= 0.0f) continue;
        fx_rig r;
        rig_of(b, k, &r);
        if (!r.blade_ok) continue;
        float base[3], end[3];
        blade_line(b, k, &r, base, end);
        uint8_t bc[3], bw[3];
        rig_colour(r.beam, 130, 195, 255, bc);
        whiter(bc, 0.8f, bw);
        const uint8_t a = (uint8_t)(255 * g);
        /* the trail: quads between the beam's past spots */
        const float tw = (float)g_tex_w[SH_SHOTS], th = (float)g_tex_h[SH_SHOTS];
        const float u0 = (k_beam.u + k_beam.w * 0.3f) / tw, u1 = (k_beam.u + k_beam.w * 0.7f) / tw;
        for (int i = 0; i + 1 < g_trail[k].n; ++i) {
            const float fade = 1.0f - g_trail[k].t[i + 1] / 110.0f;
            if (fade <= 0) continue;
            const float c[4][3] = {
                { g_trail[k].end[i][0], g_trail[k].end[i][1], g_trail[k].end[i][2] },
                { g_trail[k].end[i + 1][0], g_trail[k].end[i + 1][1], g_trail[k].end[i + 1][2] },
                { g_trail[k].base[i + 1][0], g_trail[k].base[i + 1][1], g_trail[k].base[i + 1][2] },
                { g_trail[k].base[i][0], g_trail[k].base[i][1], g_trail[k].base[i][2] },
            };
            quad(c, u0, 0, u1, k_beam.h / th, bc[0], bc[1], bc[2], (uint8_t)(150 * fade * g));
        }
        const float fl = 0.9f + 0.1f * sinf(g_now_ms * 0.15f + k);
        streak(base, end, 30.0f * fl, eye, SH_SHOTS, k_beam, bc[0], bc[1], bc[2], a);
        streak(base, end, 12.0f, eye, SH_SHOTS, k_beam, bw[0], bw[1], bw[2], a);
    }
    flush(SH_SHOTS, B_ADD);
    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        const acr_gen1_fighter *f = &b->f[k];
        const float g = f->ap > 0 && has_blade(f) ? blade_glow_k(k, f->swing) * beam_strobe(f) : 0.0f;
        if (g <= 0.0f) continue;
        fx_rig r;
        rig_of(b, k, &r);
        if (!r.blade_ok) continue;
        const rect all = { 0, 0, (float)g_tex_w[SH_GLOW], (float)g_tex_h[SH_GLOW] };
        uint8_t bc[3], bw[3];
        rig_colour(r.beam, 130, 195, 255, bc);
        whiter(bc, 0.15f, bw);
        billboard(r.blade_tip, 46.0f * flick, 0, right, up, SH_GLOW, all, bw[0], bw[1], bw[2], (uint8_t)(230 * g));
    }
    flush(SH_GLOW, B_ADD);
#if ACR_GEN2
    /* [Gen2] Gen 2 ACs' shots in flight and AC2's flashes, bursts and sparks */
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        if (!s->active || (!g2_shot(k) && !g2_missile(k))) continue;
        float p[3];
        shot_pos(s, p);
        float d[3] = { (float)s->vx, -(float)s->vy, (float)s->vz };
        if (g2_missile(k)) {   /* the way it points (its heading), not its drift */
            float f[3];
            shot_ahead(k, s, f);
            d[0] = f[0]; d[1] = -f[1]; d[2] = f[2];
        }
        fx_gen2_shot(g_seen[k].g2w.shot, p, d, (float)s->age * FX_TICK_MS);
    }
    fx_gen2_draw(eye);
#endif
    draw_halos(b, right, up);   /* GLOW: ON */
}

/* HEAT HAZE (SETTINGS > GRAPHICS, 2026-12-08; docs/GRAPHICS.md). Not on
 * the disc. Per AC boosting: a spot just behind each nozzle, in the
 * plume's way (back and a little down, as the flames go), and one larger,
 * fainter spot further back where the nozzles' air meets. Per energy shot
 * fired: a spot at the barrel that grows, rises and fades. */
int fx_haze(const acr_gen1_battle *b, acr_haze *out, int max) {
    int n = 0;
    const int nf = acr_gen1_battle_fighters(b);
    for (int k = 0; k < nf && k < ACR_GEN1_MAX_FIGHTERS && n < max; ++k) {
        const float heat = g_heat[k];
        if (heat <= 0.0f || !g_rig_ok[k]) continue;
        const fx_rig *r = &g_rig[k];
        if (r->nozzles <= 0) continue;
        float d[3] = { r->back[0], -0.35f, r->back[2] };
        norm(d);
        const float lit = g_boosting[k] && g_boost_ms[k] < 120.0f ? 1.0f + 0.4f * (1.0f - g_boost_ms[k] / 120.0f) : 1.0f;
        float mid[3] = { 0, 0, 0 };
        for (int q = 0; q < r->nozzles && q < 4; ++q) {
            for (int c = 0; c < 3; ++c) mid[c] += r->nozzle[q][c] / (float)SDL_min(r->nozzles, 4);
            if (n >= max) break;
            acr_haze *h = &out[n++];
            for (int c = 0; c < 3; ++c) h->p[c] = r->nozzle[q][c] + d[c] * 55.0f;
            h->radius = 70.0f * lit;
            h->strength = heat;
            h->seed = (float)(k * 4 + q) * 1.37f;
        }
        if (n < max) {
            acr_haze *h = &out[n++];
            for (int c = 0; c < 3; ++c) h->p[c] = mid[c] + d[c] * 150.0f;
            h->radius = 100.0f;
            h->strength = heat * 0.45f;
            h->seed = (float)k * 2.9f + 0.7f;
        }
    }
    for (int i = 0; i < FX_HEAT_PUFFS && n < max; ++i) {
        if (!g_heat_puff[i].on || g_heat_puff[i].owner >= nf) continue;
        const float t = g_heat_puff[i].age / HEAT_PUFF_MS;
        float feet[3];
        ac_feet(b, g_heat_puff[i].owner, feet);
        acr_haze *h = &out[n++];
        for (int c = 0; c < 3; ++c) h->p[c] = feet[c] + g_heat_puff[i].off[c];
        h->radius = 40.0f + 35.0f * t;
        h->strength = (1.0f - t) * (1.0f - t);
        h->seed = g_heat_puff[i].seed;
    }
    return n;
}
