/* Master of Arena part tables -> one readable TOML file per part.
 *
 * The tables live in the menu module (GG/COM/FDAT.T entry 206), at fixed
 * offsets in the USA release. Each record: 18-byte name, 18-byte type text
 * ("HUMANOID LEGS", "SNIPER RIFLE"...), then little-endian stats. Field meanings come from the game's own compile routine
 * (docs/research/gen1-movement.md); fields not yet understood are kept in
 * `raw` so nothing is lost. */
#include "acr_gen1_fit.h"
#include "acr_parts_moa.h"
#include "acr_moa_region.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define acr_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define acr_mkdir(p) mkdir((p), 0755)
#endif

typedef struct table {
    const char *category;
    uint32_t offset;   /* in FDAT entry 206 */
    uint32_t stride;   /* bytes per part */
    uint32_t count;    /* parts in the table (the gap to the next table) */
    const char *first; /* name of part 0, to confirm the layout */
} table;

static const table k_tables[] = {
    { "head",      0x7D8B8u, 60, 18, "HD-01-SRVT" },
    { "core",      0x7DCF0u, 56, 11, "XCA-00" },
    { "legs",      0x7DF58u, 72, 40, "LN-1001" },
    { "arms",      0x7EA98u, 52, 24, "AN-101" },
    { "hand",      0x7EF78u, 44, 26, "NO WEAPON" },
    { "back",      0x7F3F0u, 52, 60, "WM-S40/1" },
    { "blade",     0x80020u, 52,  6, "LS-2001" },
    { "booster",   0x80158u, 48, 14, "B-P320" },
    { "fcs",       0x803F8u, 96, 16, "COMDEX-C7" },
    { "generator", 0x809F8u, 48, 15, "GPS-VVA" },
};

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | ((uint32_t)u16(p + 2) << 16); }

static int make_dirs(const char *path) {
    char buf[1024];
    const size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i) {
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char saved = buf[i];
            buf[i] = '\0';
            if (acr_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    }
    return 1;
}

/* A part name as a file-name-safe slug ("WM-S40/1" -> "WM-S40_1"). */
static void slug(const char *name, char *out, size_t size) {
    size_t n = 0;
    for (const char *p = name; *p && n + 1 < size; ++p)
        out[n++] = (isalnum((unsigned char)*p) || *p == '-' || *p == '.') ? *p : '_';
    while (n && out[n - 1] == '_') --n;
    out[n] = '\0';
}

/* An 18-byte text field (the name at +0, the type at +18). */
static int text_of(const uint8_t *p, char *out) {
    int n = 0;
    for (; n < 18 && p[n]; ++n) {
        if (p[n] < 32 || p[n] > 126) return 0;
        out[n] = (char)p[n];
    }
    while (n && out[n - 1] == ' ') --n;   /* a few names carry a trailing space */
    out[n] = '\0';
    return n > 0;
}
static int name_of(const uint8_t *rec, char *out) { return text_of(rec, out); }

/* Sub-folder from the game's own type text, so parts sort the way players
 * think of them (back units: missiles, rockets, radars, cannons and guns). */
static const char *sub_folder(const char *category, const char *type) {
    if (strcmp(category, "arms") == 0) return strcmp(type, "ARM UNIT") == 0 ? "regular" : "weapon";
    if (strcmp(category, "legs") == 0) {
        if (strcmp(type, "HUMANOID LEGS") == 0) return "humanoid";
        if (strcmp(type, "REVERSE JOINT") == 0) return "reverse-joint";
        if (strcmp(type, "FOUR LEGS TYPE") == 0) return "four-legs";
        if (strcmp(type, "CATERPILLAR") == 0) return "caterpillar";
        return "other";
    }
    if (strcmp(category, "back") == 0) {
        if (strstr(type, "RADAR")) return "radar";
        if (strstr(type, "ROCKET")) return "rocket";
        if (strstr(type, "MISSILE")) return "missile";
        if (strstr(type, "CANNON") || strstr(type, "GUN")) return "cannon-gun";
        return "other";
    }
    return NULL;
}

static void field(FILE *f, const char *key, uint32_t value, const char *note) {
    fprintf(f, "%-14s = %u", key, (unsigned)value);
    if (note) fprintf(f, "   # %s", note);
    fputc('\n', f);
}

/* Fitting-rule flags (src/gen1/acr_gen1_fit.h), so mods can opt new parts in. */
static void write_fit(FILE *f, const char *c, uint32_t index) {
    acr_gen1_slot slot;
    if (!strcmp(c, "arms")) slot = ACR_GEN1_SLOT_ARMS;
    else if (!strcmp(c, "legs")) slot = ACR_GEN1_SLOT_LEGS;
    else if (!strcmp(c, "hand")) slot = ACR_GEN1_SLOT_HAND;
    else if (!strcmp(c, "back")) slot = ACR_GEN1_SLOT_BACK_L;
    else return;
    static const struct { uint16_t bit; const char *name; } k[] = {
        { ACR_GEN1_FIT_ARM_WEAPON, "arm-weapon" }, { ACR_GEN1_FIT_CATERPILLAR, "caterpillar" },
        { ACR_GEN1_FIT_RADAR, "radar" }, { ACR_GEN1_FIT_TWO_SLOT, "two-slot" },
        { ACR_GEN1_FIT_HEAVY_HAND, "heavy-hand" }, { ACR_GEN1_FIT_NO_HEAVY_HAND, "no-heavy-hand" },
        { ACR_GEN1_FIT_NO_BACK_WEAPONS, "no-back-weapons" }, { ACR_GEN1_FIT_BACK_WEAPON, "back-weapon" },
    };
    uint16_t flags = acr_gen1_fit_flags_moa(slot, index);
    fprintf(f, "fit            = [");
    int first = 1;
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) {
        if (!(flags & k[i].bit)) continue;
        fprintf(f, "%s\"%s\"", first ? "" : ", ", k[i].name);
        first = 0;
    }
    fprintf(f, "]   # fitting rules, see docs/research/gen1-fitting-rules.md\n");
}

/* Weapon details live in separate 24-byte tables (docs/research/gen1-weapons.md). */
/* US offsets in the menu module; acr_moa_off() moves them for the disc
 * imported (2026-12-04: the Japanese disc's sit 0x1290 lower). */
#define HAND_DETAIL acr_moa_off(206, 0x8118Cu)   /* 0x800D1F64 in the menu module */
#define BACK_DETAIL acr_moa_off(206, 0x813FCu)   /* 0x800D21D4 */
#define ARMS_DETAIL acr_moa_off(206, 0x8100Cu)   /* 0x800D1DE4: weapon arms (arms 12 and up), same layout */
#define TABLE_AT(tb) acr_moa_off(206, (tb)->offset)
static const uint8_t *g_menu;
static size_t g_menu_size;
static uint8_t *g_vs;          /* VS engine (FDAT 209): shot speeds */
static size_t g_vs_size;

/* Shot speed (world units per Gen 1 step) for a gun's model id (detail
 * byte +1): VS engine 0x80080E38 picks the shot table by id range
 * (ACG1PLUS docs/research/weapon-map.md section 2): 0-19 A bullet streak,
 * 20-39 B billboard, 40-59 C model, 60-69 D energy streak, 70-89 E
 * dispenser (0x80092910, 28 bytes, speed +0), 90+ F mine. Before
 * 2026-11-28 ids 70-89 were read from the D table (past its end), which
 * gave the dispensers wrong speeds (WM-X5-AA 100 for 70, WM-X15-EX 30752
 * for 120). */
/* VS addresses below are the US disc's; acr_moa_engine_off() finds them on
 * the disc imported (2026-12-04). */
static int vs_u16(uint32_t addr, uint16_t *out) {
    const uint32_t off = acr_moa_engine_off(209, addr);
    if (!g_vs || off + 2 > g_vs_size) return 0;
    *out = (uint16_t)(g_vs[off] | g_vs[off + 1] << 8);
    return 1;
}
static int vs_u32(uint32_t addr, uint32_t *out) {
    uint16_t lo, hi;
    if (!vs_u16(addr, &lo) || !vs_u16(addr + 2, &hi)) return 0;
    *out = (uint32_t)lo | (uint32_t)hi << 16;
    return 1;
}
static unsigned vs_u8(uint32_t addr) {
    const uint32_t off = acr_moa_engine_off(209, addr);
    return g_vs && off < g_vs_size ? g_vs[off] : 0;
}
static int gun_speed(unsigned id, uint16_t *out) {
    if (id < 20) return vs_u16(0x80091198u + 28 * id + 8, out);
    if (id < 40) return vs_u16(0x80092980u + 40 * (id - 20), out);
    if (id < 60) return vs_u16(0x80092C20u + 36 * (id - 40), out);
    if (id < 70) return vs_u16(0x80092824u + 24 * (id - 60), out);
    if (id < 90) return vs_u16(0x80092910u + 28 * (id - 70), out);
    return vs_u16(0x800928E4u + 22 * (id - 90), out);
}

/* How a shot looks and what it does per trigger, from the same shot
 * tables (ACG1PLUS weapon-map.md section 2; docs/feel/projectiles.md):
 * family, pellets, spread mask, picture (effect atlas 0x80091A28 index or
 * a model id), tint, width, trail steps and the impact flash word. */
static void write_shot_b(FILE *f, uint32_t a) {
    uint16_t v;
    uint32_t w;
    field(f, "shot_family", 1, "B billboard shot");
    field(f, "pellets", vs_u8(a + 14) ? vs_u8(a + 14) : 1, "shots out of one trigger pull (B +14)");
    if (vs_u16(a + 2, &v)) field(f, "shot_spread", v, "random mask added to each axis of the 4096 direction");
    if (vs_u16(a + 6, &v)) field(f, "shot_sprite", v, "effect atlas sprite");
    if (vs_u16(a + 4, &v)) field(f, "shot_width", v, "billboard size");
    if (vs_u32(a + 12, &w) && (w >> 24) & 3) {     /* trailing glow, 0x8008A700 */
        const uint32_t g = 0x80092C00u + 4u * (w >> 26);
        uint16_t gs, gz;
        if (vs_u16(g, &gs) && vs_u16(g + 2, &gz)) {
            field(f, "shot_glow", gs, "trailing glow sprite (0x80092C00)");
            field(f, "shot_glow_size", gz, NULL);
            field(f, "shot_glow_tint", vs_u8(a + 28) << 16 | vs_u8(a + 29) << 8 | vs_u8(a + 30), "RGB, 128 = 1.0");
        }
    }
    if (vs_u8(a + 12) == 1 && vs_u32(a + 32, &w)) field(f, "hit_flash", w, "impact flash word (0x8008B60C)");
    else field(f, "hit_sparks", 1, "spark burst (0x8008B7B8) instead of a flash word");
    if (vs_u32(a + 36, &w)) field(f, "hit_debris", w, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
}
static void write_shot_d(FILE *f, uint32_t a, unsigned id) {
    uint16_t v;
    uint32_t w;
    field(f, "shot_family", 3, "D energy streak");
    field(f, "pellets", id == 66 ? 2 : 1, "WG-XW11 (id 66): a second shot from the other side");
    if (vs_u16(a + 2, &v)) field(f, "shot_spread", v, "random mask added to each axis of the 4096 direction");
    if (vs_u16(a + 6, &v)) field(f, "shot_sprite", v, "effect atlas sprite");
    if (vs_u16(a + 4, &v)) field(f, "shot_width", v, "streak half-width at depth 40");
    field(f, "shot_trail", 3, "tail holds 3 steps (spawner 0x8008D8CC sets +0x28 = 2; update moves it below 0)");
    field(f, "shot_tint", vs_u8(a + 12) << 16 | vs_u8(a + 13) << 8 | vs_u8(a + 14), "RGB, 128 = 1.0");
    if (vs_u32(a + 16, &w)) field(f, "hit_flash", w, "impact flash word (0x8008B60C)");
    if (vs_u32(a + 20, &w)) field(f, "hit_debris", w, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
}
static void write_shot_c(FILE *f, uint32_t a) {
    uint16_t v;
    uint32_t w;
    field(f, "shot_family", 2, "C model shot");
    field(f, "pellets", 1, NULL);
    if (vs_u16(a + 6, &v)) field(f, "shot_model", v, "the shot's effect model (fx/model-NN.txt)");
    if (vs_u16(a + 2, &v)) field(f, "shot_width", v, "model scale");
    if (vs_u32(a + 28, &w)) field(f, "hit_flash", w, "impact flash word (0x8008B60C)");
    if (vs_u32(a + 32, &w)) field(f, "hit_debris", w, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
    /* ACG1PLUS docs/research/mapping/weapon-effects.md 2 (the C records
     * are byte-identical on both discs). */
    if (vs_u32(a + 12, &w) && w) {
        field(f, "shot_light", w > 65535 ? 65535 : w, "light cast in flight (C +0x0C)");
        field(f, "shot_light_tint", vs_u8(a + 16) << 16 | vs_u8(a + 17) << 8 | vs_u8(a + 18), "its colour (C +0x10)");
    }
    field(f, "shot_blast", vs_u8(a + 0x17), "explosion model on impact (C +0x17; 255 none)");
    if (vs_u8(a + 0x17) == 0xFF && vs_u8(a + 0x18)) field(f, "shot_flare", vs_u8(a + 0x18) * 64, "white flare on impact (C +0x18 x 64)");
}
static void write_shot_look(FILE *f, const uint8_t *w) {
    const unsigned kind = w[0], id = w[1];
    uint16_t v;
    uint32_t x;
    if (kind == 0 && id < 20) {
        const uint32_t a = 0x80091198u + 28 * id;
        field(f, "shot_family", 0, "A bullet streak");
        field(f, "pellets", id == 8 ? 5 : 1, "WA-Finger (id 8): 5 bullets, 5 rounds a trigger (spawner 0x8008AC30)");
        if (vs_u16(a + 10, &v)) field(f, "shot_spread", v, "random mask added to each axis of the 4096 direction");
        if (vs_u16(a + 16, &v)) field(f, "shot_sprite", v, "effect atlas sprite");
        if (vs_u16(a + 12, &v)) field(f, "shot_width", v, "streak half-width at depth 40");
        if (vs_u16(a + 14, &v)) field(f, "shot_trail", v, "steps the tail waits at the muzzle (+0x2A)");
        field(f, "shot_tint", vs_u8(a + 24) << 16 | vs_u8(a + 25) << 8 | vs_u8(a + 26), "RGB, 128 = 1.0");
        if (vs_u32(a, &x)) field(f, "hit_flash", x, "impact flash word (0x8008B60C)");
        if (vs_u32(a + 4, &x)) field(f, "hit_debris", x, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
    } else if (kind == 0 && id < 40) write_shot_b(f, 0x80092980u + 40 * (id - 20));
    else if (kind == 0 && id < 60) write_shot_c(f, 0x80092C20u + 36 * (id - 40));
    else if (kind == 0 && id < 70) write_shot_d(f, 0x80092824u + 24 * (id - 60), id);
    else if (kind == 0 && id < 90) {
        const uint32_t a = 0x80092910u + 28 * (id - 70);
        field(f, "shot_family", 4, "E dispenser (a volley of falling bombs)");
        field(f, "dispenser_pellets", vs_u8(a + 8), "bombs a trigger");
        if (vs_u32(a + 20, &x)) field(f, "hit_flash", x, "impact flash word (0x8008B60C)");
        if (vs_u32(a + 24, &x)) field(f, "hit_debris", x, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
    } else if (kind == 0) field(f, "shot_family", 5, "F mine (not modelled)");
    else if (kind == 2) {
        /* Cannons, 0x80081F70: model 0 an A-style streak with constants in
         * code; 1, 2, 4 B #6, #7, #5; 5 D #1; 6 C #3; 3 and 7 timed shells. */
        if (id == 0) {
            field(f, "shot_family", 0, "A-style streak (cannon 0, 0x80081FA0)");
            field(f, "pellets", 1, NULL);
            field(f, "shot_sprite", 7, "effect atlas sprite");
            field(f, "shot_width", 20, NULL);
            field(f, "shot_trail", 3, NULL);
            field(f, "shot_tint", vs_u8(0x800918E0u) << 16 | vs_u8(0x800918E1u) << 8 | vs_u8(0x800918E2u), "RGB, 128 = 1.0");
            if (vs_u32(0x800918E4u, &x)) field(f, "hit_flash", x, "impact flash word (0x8008B60C)");
            if (vs_u32(0x800918E8u, &x)) field(f, "hit_debris", x, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
        } else if (id == 1 || id == 2 || id == 4) write_shot_b(f, 0x80092980u + 40 * (id == 1 ? 6 : id == 2 ? 7 : 5));
        else if (id == 5) write_shot_d(f, 0x80092824u + 24, 61);
        else if (id == 6) write_shot_c(f, 0x80092C20u + 36 * 3);
        else {
            field(f, "shot_family", 2, "timed shell (0x8008B1C0): drawn as a model shot");
            field(f, "shot_model", id == 3 ? 49 : 56, NULL);
            /* Its record (PP 0x8008AA40; ACG1PLUS mapping/weapon-effects.md 3):
             * light 1600 warm white in flight, and the burst of 3 fireballs
             * (explosion 0) 3 ticks apart. */
            field(f, "shot_timed", 1, "burst: three fireballs, three ticks apart");
            field(f, "shot_blast", 0, NULL);
            field(f, "shot_light", 1600, NULL);
            field(f, "shot_light_tint", 0xfac896, NULL);
        }
    } else if (kind == 1) {
        const uint32_t lt = 0x800912B0u + 8u * id;
        if (vs_u32(0x80093114u + 40u * vs_u8(lt) + 0x20, &x)) field(f, "hit_flash", x, "impact flash word (flight +0x20)");
        if (vs_u32(0x80093114u + 40u * vs_u8(lt) + 0x24, &x)) field(f, "hit_debris", x, "debris word: bits 0-9 spread, 10-17 life, 18-22 chips (0x8008C164)");
    }
}

/* ---- Missile launch tubes (2026-12-02) ----
 *
 * The launch (VS 0x800815A4) points each missile along its launcher's own
 * tube: 0x80078888 -> 0x8005A8D4 reads two points of the launcher piece's
 * point list (the piece record's 7th word; the muzzle joints are layout
 * bytes 18-33, e.g. two-legged left back = node 18 / slot 4 = back-left
 * piece 0). Point list entry 2k+1 for k = 2n, 2n+1 (8 bytes each): tube n's
 * base at list + 8 + 32n, its tip at list + 24 + 32n. The start heading is
 * the tube's, plus a quarter of the lock's direction to the target, plus
 * the random spread; launcher model 6 (XCS-9900) also tilts 0xC0 up.
 *
 * Written per shoulder as [count, right, up, ahead, pitch, yaw, ...]:
 * the tube base in world units from the AC's feet (bind pose, two legs:
 * model units / 4) and its heading (one-slot back units raised 45 degrees,
 * as selected) (4096 a turn; pitch up +, yaw right +,
 * from the AC's facing). Model space is x left, y down, z back. */
static char g_unpacked[1100];

static uint8_t *read_set_entry(unsigned entry, size_t *size) {
    if (!g_unpacked[0]) return NULL;
    for (unsigned s = 0; s < 72; ++s) {
        char path[1200];
        snprintf(path, sizeof path, "%s/GG/P%u/PA%02u/%03u.bin", g_unpacked, s / 20, s, entry);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        uint8_t *d = malloc(1u << 18);
        const size_t n = d ? fread(d, 1, 1u << 18, f) : 0;
        fclose(f);
        if (d && n >= 32) { *size = n; return d; }
        free(d);
    }
    return NULL;
}

static int16_t s16at(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

static int angle4096(double s, double c) {
    long a = lround(atan2(s, c) * 2048.0 / 3.14159265358979323846);
    return (int)(((a % 4096) + 4096 + 2048) % 4096 - 2048);
}

/* raise: the selected one-slot launcher's mount turn (aim tables 1 / 2:
 * +512 about x in every set), applied to the tube's heading (the base moves
 * a few units, left out). The game measures the AC's own posed model
 * instead (main.c fighter_tubes); these are for when it can't. */
static void write_tube_list(FILE *f, const char *key, unsigned entry, unsigned piece, unsigned count,
                            int pitch_add, int raise) {
    if (!count || count > 3) return;
    size_t size = 0;
    uint8_t *m = read_set_entry(entry, &size);
    if (!m) return;
    const uint32_t pieces = u32(m + 12);
    const size_t rec = 0x18 + 28 * (size_t)piece;
    int ok = piece < pieces && rec + 28 <= size;
    const size_t list = ok ? 0x18 + (size_t)u32(m + rec + 24) : 0;
    ok = ok && list + 24 + 32 * (size_t)(count - 1) + 6 <= size;
    int v[3][5];
    for (unsigned n = 0; ok && n < count; ++n) {
        const uint8_t *b = m + list + 8 + 32 * n, *t = m + list + 24 + 32 * n;
        const int bx = s16at(b), by = s16at(b + 2), bz = s16at(b + 4);
        double dy = s16at(t + 2) - by, dz = s16at(t + 4) - bz;
        if (raise) {   /* model space: y down, z back; +45 degrees about x */
            const double c = sqrt(0.5), ry = dy * c - dz * c, rz = dy * c + dz * c;
            dy = ry; dz = rz;
        }
        const double r = -(double)(s16at(t) - bx), u = -dy, a = -dz;
        if ((r == 0 && u == 0 && a == 0) || abs(bx) > 2000 || abs(by) > 2000 || abs(bz) > 2000) { ok = 0; break; }
        v[n][0] = (int)lround(-bx / 4.0);
        v[n][1] = (int)lround(-by / 4.0);
        v[n][2] = (int)lround(-bz / 4.0);
        v[n][3] = angle4096(u, sqrt(r * r + a * a)) + pitch_add;
        v[n][4] = angle4096(r, a);
    }
    if (ok) {
        fprintf(f, "%-14s = [%u", key, count);
        for (unsigned n = 0; n < count; ++n)
            fprintf(f, ", %d, %d, %d, %d, %d", v[n][0], v[n][1], v[n][2], v[n][3], v[n][4]);
        fprintf(f, "]   # tubes v2: count, then per tube: right, up, ahead, pitch, yaw (the launcher model's tubes, as selected)\n");
    }
    free(m);
}

/* c / index: the part; model: launcher model id; a / b: missiles per volley. */
static void write_tubes(FILE *f, const char *c, uint32_t index, unsigned model, unsigned a, unsigned b) {
    const int up = model == 6 ? 0xC0 : 0;   /* XCS-9900 (0x80081788) */
    if (!strcmp(c, "back")) {
        /* One-slot units: one set per shoulder (side A is the shoulder worn
         * on). Two-slot units (52 and up): A left, B right. */
        const unsigned right = index >= 52 ? b : a;
        const int raise = index < 52;   /* two-slot units have no aim table */
        write_tube_list(f, "tubes_left", 155 + index, 0, a, up, raise);
        write_tube_list(f, "tubes_right", 215 + index, 0, right, up, raise);
    } else if (!strcmp(c, "arms")) {
        /* Weapon arms (index here counts from arms 12, as write_weapon's):
         * the left forearm (piece 0) is A, the right (piece 4) B. */
        write_tube_list(f, "tubes_left", 127 + 12 + index, 0, a, up, 0);
        write_tube_list(f, "tubes_right", 127 + 12 + index, 4, b, up, 0);
    }
}

static void write_weapon(FILE *f, const char *c, uint32_t index) {
    uint32_t base = !strcmp(c, "hand") ? HAND_DETAIL : !strcmp(c, "back") ? BACK_DETAIL : 0;
    if (!strcmp(c, "arms")) {
        if (index < 12) return;
        base = ARMS_DETAIL;
        index -= 12;
    }
    if (!base || !g_menu || base + 24 * (index + 1) > g_menu_size) return;
    const uint8_t *w = g_menu + base + 24 * index;
    if (w[6] == 0 && u16(w + 0x14) == 0 && u16(w + 8) == 0) return;   /* radars and the like */
    field(f, "attack", u16(w + 0x14), NULL);
    field(f, "ammo", u16(w + 8), NULL);
    field(f, "range", u16(w + 0xE), "the FCS may cap it");
    field(f, "lock_class", w[6], "picks the FCS's range, lock box and lock time; 4 = none");
    field(f, "energy_damage", (w[0x12] & 0x20) ? 1 : 0, "0 = shell damage");
    field(f, "energy_per_shot", u16(w + 0xA), NULL);
    field(f, "ammo_price", u16(w + 0xC), NULL);
    field(f, "salvo", w[0x10], "missiles locked at once");
    field(f, "fire_interval", w[0x11], "the garage shows it as RELOAD TIME");
    field(f, "ammo_flags", w[0x12], "0x10 solid, 0x20 energy; 0x40 stagger (WR-RS7), 0x80 burn (WG-FGI-00)");
    field(f, "impact", w[0x16], NULL);
    field(f, "type_id", w[7], NULL);
    /* Read by the VS engine's fire code (AC1Recomp docs/mapping/parts-tables.md). */
    field(f, "kind", w[0], "0 gun, 1 missile, 2 cannon");
    field(f, "model_id", w[1], "picks the shot / missile tables");
    field(f, "fire_pattern", w[2], "guns: bits 0-1 shots per trigger (0 one, 1 two, 2 four, 3 one a side), "
                                   "bit 2 fixed direction, bit 3 weapon-arm aim; cannons: base recoil");
    field(f, "firing_anim", w[3], "second-layer animation played on firing (255 none); right back slot +1");
    field(f, "post_shot_hold", w[4], "guns and cannons: animation hold after a shot (255 none)");
    field(f, "sight", w[5], "bit 0 lock box, bit 1 aiming guide, bit 2 fires straight ahead (no aiming)");
    /* Back cannons (kind 2) fire only from a steady stance: the VS cannon
     * routine 0x80081B18 makes two-legged bodies crouch (AC state 34). */
    if (w[0] == 2)
        field(f, "stance", 1, "cannon: bipeds crouch, four legs on the ground only, caterpillars free");
    uint16_t v, a;
    if (w[0] != 0) write_shot_look(f, w);
    if (w[0] == 0 && gun_speed(w[1], &v))
        field(f, "shot_speed", v, "world units per Gen 1 step");
    write_shot_look(f, w);
    /* Cannons: VS engine 0x80081B18, table 0x80091310 (6 bytes per model). */
    /* Cannons 1, 2, 4, 5, 6 fire another family's shot (0x80081F70: B #6,
     * #7, #5, D #1, C #3), at that row's speed (ACG1PLUS weapon-map.md:
     * WC-ST120 700, WC-LN350 720, WC-XP4000 840, WC-XC8000 900, WC-01QL
     * 544); 0, 3 and 7 use the cannon table's. Before 2026-11-28 all used
     * the cannon table (500 for most). */
    if (w[0] == 2) {
        static const uint32_t k_redirect[8] = { 0, 0x80092980u + 40 * 6, 0x80092980u + 40 * 7, 0,
                                                0x80092980u + 40 * 5, 0x80092824u + 24, 0x80092C20u + 36 * 3, 0 };
        const uint32_t r = w[1] < 8 ? k_redirect[w[1]] : 0;
        if (r ? vs_u16(r, &v) : vs_u16(0x80091310u + 6 * w[1], &v))
            field(f, "shot_speed", v, "world units per Gen 1 step");
    }
    /* Cannon kick (VS 0x80081E80): the table's +2, times the slot recoil from
     * fire_pattern, legs stability and weight (acr_gen1_cannon_kick). */
    if (w[0] == 2 && vs_u16(0x80091310u + 6 * w[1] + 2, &v))
        field(f, "cannon_kick", v, "cannon table +2: kick on the firing AC (with fire_pattern = base recoil)");
    /* Missiles: the launcher table 0x800912B0 (8 bytes per model id) gives the
     * flight kind, which indexes the flight table 0x80093114 (40 bytes). */
    if (w[0] == 1) {
        const uint32_t lt = acr_moa_engine_off(209, 0x800912B0u) + 8u * w[1];
        if (g_vs && lt + 8 <= g_vs_size) {
            const uint8_t *l = g_vs + lt;
            const unsigned kind = l[0];
            field(f, "flight_kind", kind, "row of the flight table");
            field(f, "ignition_delay", l[1], "steps before the motor lights");
            field(f, "volley_a", l[2], "missiles per volley from side A");
            field(f, "volley_b", l[3], "missiles per volley from side B");
            field(f, "spread_pitch", u16(l + 4), "random start spread, 4096 a turn");
            field(f, "spread_yaw", u16(l + 6), NULL);
            const uint32_t ft = 0x80093114u + 40u * kind;
            uint16_t fuel, life, turn, cone;
            if (vs_u16(ft + 0xE, &v) && vs_u16(ft + 0xC, &a) && vs_u16(ft, &fuel) && vs_u16(ft + 2, &life) &&
                vs_u16(ft + 0x10, &turn) && vs_u16(ft + 0x12, &cone)) {
                field(f, "shot_speed", v, "top speed, world units per Gen 1 step");
                field(f, "homing", a, "thrust added along the heading each step");
                field(f, "fuel", fuel, "steps of thrust, then it drops");
                field(f, "life", life, "steps before it is removed");
                field(f, "turn", turn, "most the heading turns per step, 4096 a turn");
                field(f, "cone", cone, "gives up once the target leaves this +- cone after being in it");
            }
            if (vs_u16(ft + 0x14, &v)) field(f, "lead", v, "aim-ahead passes: homes on where the target will be");
            /* Kind 3 splits into four kind-0 missiles six steps after ignition. */
            if (kind == 3 && vs_u16(0x80093114u + 0xE, &v) && vs_u16(0x80093114u + 0xC, &a) &&
                vs_u16(0x80093114u, &fuel) && vs_u16(0x80093114u + 2, &life) &&
                vs_u16(0x80093114u + 0x10, &turn) && vs_u16(0x80093114u + 0x12, &cone)) {
                field(f, "split_top", v, "the four it splits into: flight kind 0");
                field(f, "split_thrust", a, NULL);
                field(f, "split_fuel", fuel, NULL);
                field(f, "split_life", life, NULL);
                field(f, "split_turn", turn, NULL);
                field(f, "split_cone", cone, NULL);
                if (vs_u16(0x80093114u + 0x14, &v)) field(f, "split_lead", v, NULL);
            }
            write_tubes(f, c, index, w[1], l[2], l[3]);
        }
    }
}

static void write_fcs(FILE *f, const uint8_t *rec) {
    field(f, "max_locks", rec[0x2C], NULL);
    field(f, "lock_area", rec[0x2D], "garage label only: 0 standard, 1 sideway, 2 lengthway, 3 wide, 4 narrow");
    for (int k = 0; k < 4; ++k) {
        const uint8_t *g = rec + 0x2E + 12 * k;
        fprintf(f, "lock_class_%d   = [%u, %u, %u, %u, %u, %u]   # range, box: pitch, yaw, inner pitch, yaw, lock value\n", k,
                (unsigned)u16(g), (unsigned)u16(g + 2), (unsigned)u16(g + 4), (unsigned)u16(g + 6),
                (unsigned)u16(g + 8), (unsigned)u16(g + 10));
    }
}

static int write_part(const char *dir, const table *t, uint32_t index, const uint8_t *rec,
                      const char *name, const char *type) {
    char file_name[64], path[1200];
    slug(name, file_name, sizeof file_name);
    snprintf(path, sizeof path, "%s/%03u-%s.toml", dir, (unsigned)index, file_name);
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    const char *c = t->category;
    fprintf(f, "# Master of Arena part, imported from your disc by acr-import.\n");
    fprintf(f, "name           = \"%s\"\n", name);
    fprintf(f, "category       = \"%s\"\n", c);
    fprintf(f, "type           = \"%s\"\n", type);
    fprintf(f, "generation     = \"gen1\"\n");
    fprintf(f, "game_index     = %u\n", (unsigned)index);
    field(f, "price", u32(rec + 0x24), NULL);
    field(f, "weight", u16(rec + 0x28), NULL);
    if (strcmp(c, "generator") == 0) {
        field(f, "output", u16(rec + 0x2A), "energy supply");
        field(f, "capacity", u16(rec + 0x2C), "energy store");
        field(f, "red_zone", u16(rec + 0x2E), NULL);
    } else if (strcmp(c, "booster") == 0) {
        field(f, "energy_drain", u16(rec + 0x2A), NULL);
        field(f, "power", u16(rec + 0x2C), NULL);
        field(f, "boost_drain", u16(rec + 0x2E), "energy per step while boosting = this / 10");
    } else {
        field(f, "energy_drain", u16(rec + 0x2A),
              strcmp(c, "legs") == 0 ? "while moving" : NULL);
    }
    if (!strcmp(c, "head") || !strcmp(c, "core") || !strcmp(c, "arms") || !strcmp(c, "legs")) {
        field(f, "ap", u16(rec + 0x2C), NULL);
        field(f, "defense_shell", u16(rec + 0x2E), NULL);
        field(f, "defense_energy", u16(rec + 0x30), NULL);
    }
    if (!strcmp(c, "core")) {
        field(f, "arm_load_limit", u16(rec + 0x32), "arms + hand weapon + blade weight (weapon arms: arms alone)");
        field(f, "option_slots", u16(rec + 0x36), NULL);
        field(f, "interceptor_reaction", rec[0x34], "missile interceptor: chance per step / 128");
        field(f, "interceptor_angle", rec[0x35], "missile interceptor: +- this x 4 of the facing (4096 a turn)");
    }
    if (!strcmp(c, "head")) {
        field(f, "computer_type", rec[0x32], "0 standard, 1 detailed, 2 rough");
        field(f, "map_type", rec[0x33], "missions only");
        field(f, "noise_canceler", rec[0x34], "missions only");
        field(f, "bio_sensor", rec[0x35], "missions only");
        field(f, "radar", u16(rec + 0x36), NULL);
        field(f, "radar_range", u16(rec + 0x38), NULL);
    }
    if (!strcmp(c, "legs")) {
        field(f, "carry_limit", u16(rec + 0x32), NULL);
        field(f, "drain_standing", u16(rec + 0x34), NULL);
        field(f, "stability", u16(rec + 0x40), "resistance to impact shock");
        field(f, "boost_drain", u16(rec + 0x44), "used when no booster is fitted");
        field(f, "turn_accel", u16(rec + 0x38), "turn acceleration, divided by carried weight");
        field(f, "turn_speed", rec[0x3A], "top turn speed, divided by carried weight");
        field(f, "back_turn", u16(rec + 0x3C), "turning while crouched with a back weapon selected");
        field(f, "moving_speed", u16(rec + 0x36), "garage MOVING SPEED / 10");
        field(f, "can_boost", u16(rec + 0x42), "0 = no booster (caterpillars)");
        if (acr_gen1_fixed_boost_moa(index))
            field(f, "fixed_boost", acr_gen1_fixed_boost_moa(index), "ground boost set by the game for these legs");
    }
    if (!strcmp(c, "blade")) {
        field(f, "charge_drain", u16(rec + 0x2C), "energy a swing takes (garage CHARGE DRAIN)");
        field(f, "attack", u16(rec + 0x30), NULL);
        field(f, "hit_flags", u16(rec + 0x2E), "0x20 energy hit");
        field(f, "impact", u16(rec + 0x32), "knockback level = impact x 256 / (stability x 25 / 4), 0-5");
    }
    if (!strcmp(c, "back") && u16(rec + 0x2C) == 1) {
        field(f, "radar", 1, NULL);
        field(f, "radar_range", u16(rec + 0x2E), NULL);
        field(f, "radar_flags", rec[0x30], "bit 0 shows missiles");
        field(f, "radar_display", rec[0x31], "radar screen type");
    }
    if (!strcmp(c, "hand") || !strcmp(c, "back") || !strcmp(c, "arms")) write_weapon(f, c, index);
    if (!strcmp(c, "fcs")) write_fcs(f, rec);
    write_fit(f, c, index);
    /* Everything after the type text as 16-bit words, so fields not yet
     * named stay available. */
    fprintf(f, "raw            = [");
    for (uint32_t o = 36; o + 1 < t->stride; o += 2)
        fprintf(f, "%s%u", o == 36 ? "" : ", ", (unsigned)u16(rec + o));
    fprintf(f, "]   # 16-bit words from byte 36 (price is the first two)\n");
    return fclose(f) == 0;
}

/* Optional parts: 44-byte records (code name, full name, u32 price, u16 slot
 * cost) at 0x800D1AA0; bit n of an AC's option mask fits option n. Their
 * descriptions sit in reverse order from 0x80052D58, one per option 11..0;
 * option 12 is a second Balancer the shop never sells. */
#define OPTION_TABLE      acr_moa_off(206, 0x80CC8u)   /* 0x800D1AA0 - load address 0x80050DD8 */
#define OPTION_STRIDE     44u
#define OPTION_COUNT      13u
/* Where the descriptions start: the menu's pointer at 0x800CDEB8 (US
 * 0x80052D58, offset 0x1F80). Read from the disc since 2026-12-04: the
 * Japanese disc's are Shift-JIS, ending in '>', elsewhere. */
#define OPTION_TEXT_PTR   acr_moa_off(206, 0x7D0E0u)

static int export_options(const uint8_t *data, size_t size, const char *out_dir, uint32_t *count) {
    if (OPTION_TABLE + OPTION_COUNT * OPTION_STRIDE > size || OPTION_TEXT_PTR + 4 > size) return 0;
    const uint32_t text_at = u32(data + OPTION_TEXT_PTR) - acr_moa_info()->engine_base;
    if (text_at >= size || text_at + 0x200 > size) return 0;
    /* descriptions: consecutive strings, each padded to a 4-byte boundary */
    char desc[12][200];
    size_t at = text_at;
    for (int i = 11; i >= 0; --i) {
        const char *raw = (const char *)data + at;
        size_t len = 0;
        while (len < 64 && raw[len]) ++len;
        if (len == 0 || len == 64) return 0;
        acr_moa_text((const uint8_t *)raw, len, desc[i], sizeof desc[i]);
        size_t dl = strlen(desc[i]);
        while (dl && (desc[i][dl - 1] == '>' || desc[i][dl - 1] == ' ')) desc[i][--dl] = 0;   /* JP end mark */
        at += (len + 4) & ~(size_t)3;
    }
    char dir[1100];
    snprintf(dir, sizeof dir, "%s/option", out_dir);
    if (!make_dirs(dir)) return 0;
    for (uint32_t i = 0; i < OPTION_COUNT; ++i) {
        const uint8_t *rec = data + OPTION_TABLE + i * OPTION_STRIDE;
        char code[19], full[19], file_name[64], path[1200];
        if (!text_of(rec, code) || !text_of(rec + 18, full)) return 0;
        slug(code, file_name, sizeof file_name);
        snprintf(path, sizeof path, "%s/%02u-%s.toml", dir, (unsigned)i, file_name);
        FILE *f = fopen(path, "wb");
        if (!f) return 0;
        fprintf(f, "# Master of Arena optional part, imported from your disc by acr-import.\n");
        fprintf(f, "name           = \"%s\"\n", code);
        fprintf(f, "full_name      = \"%s\"\n", full);
        fprintf(f, "category       = \"option\"\n");
        fprintf(f, "generation     = \"gen1\"\n");
        fprintf(f, "bit            = %u   # bit in the AC's option mask\n", (unsigned)i);
        fprintf(f, "price          = %u\n", (unsigned)u32(rec + 36));
        fprintf(f, "slots          = %u   # core option slots it uses\n", (unsigned)u16(rec + 40));
        if (i < 12) fprintf(f, "description    = \"%s\"\n", desc[i]);
        else fprintf(f, "description    = \"Decreases Impact shock. (Not sold in the shop.)\"\n");
        if (fclose(f) != 0) return 0;
        ++*count;
    }
    return 1;
}

/* The player weapon (hand, weapon-arm or back table) whose weapon detail
 * has this kind (byte +0: 0 gun, 1 missile, 2 cannon) and model id (byte
 * +1): its category, game index and name. Mission enemy ACs fire these
 * (ACG1PLUS enemy-ac.md section 12.1). Several parts can share a model id
 * (model 40: WG-FGI-00, AW-RF105, AW-RF120, WR-S50, WR-S100; the same shot):
 * the one whose attack is `attack` wins, else the first of weapon arms,
 * hand weapons, back weapons (so a mission AC's arm gun is not named after
 * the flamethrower). */
int acr_moa_weapon_part(const uint8_t *menu, size_t size, unsigned kind, unsigned model_id, unsigned attack,
                        const char **category, unsigned *index, char *name, size_t name_size) {
    int found = 0;
    const struct { int table; uint32_t detail; unsigned from; } k_weapons[] = {
        { 3, ARMS_DETAIL, 12 }, { 4, HAND_DETAIL, 0 }, { 5, BACK_DETAIL, 0 },
    };
    for (size_t k = 0; k < sizeof k_weapons / sizeof k_weapons[0]; ++k) {
        const table *tb = &k_tables[k_weapons[k].table];
        char got[19], type[19] = "";
        if (TABLE_AT(tb) + tb->stride > size || !name_of(menu + TABLE_AT(tb), got) || strcmp(got, tb->first) != 0) continue;
        for (uint32_t i = k_weapons[k].from; i < tb->count && TABLE_AT(tb) + (i + 1) * tb->stride <= size; ++i) {
            const uint32_t d = k_weapons[k].detail + 24u * (i - k_weapons[k].from);
            if (d + 24 > size) break;
            const uint8_t *w = menu + d, *rec = menu + TABLE_AT(tb) + i * tb->stride;
            if (!name_of(rec, got) || !strcmp(got, "DUMMY") || !strcmp(got, "NO WEAPON")) continue;
            text_of(rec + 18, type);
            if (!strcmp(type, "DUMMY PARTS")) continue;
            if (w[6] == 0 && u16(w + 0x14) == 0 && u16(w + 8) == 0) continue;   /* radars and the like */
            if (w[0] != kind || w[1] != model_id) continue;
            const int same = u16(w + 0x14) == attack;
            if (found && !same) continue;
            if (category) *category = tb->category;
            if (index) *index = i;
            if (name && name_size) snprintf(name, name_size, "%s", got);
            found = 1;
            if (same) return 1;
        }
    }
    return found;
}

int acr_export_moa_parts(const char *menu_module, const char *out_dir, uint32_t *count,
                         char *err, size_t err_size) {
    *count = 0;
    FILE *f = fopen(menu_module, "rb");
    if (!f) { snprintf(err, err_size, "cannot open %s", menu_module); return 0; }
    uint8_t *data = malloc(1u << 20);
    if (!data) { fclose(f); snprintf(err, err_size, "out of memory"); return 0; }
    const size_t size = fread(data, 1, 1u << 20, f);
    fclose(f);
    g_menu = data;
    g_menu_size = size;
    {   /* the set archives (launch tubes): .../unpacked from .../unpacked/GG/COM/FDAT/206.bin */
        snprintf(g_unpacked, sizeof g_unpacked, "%s", menu_module);
        char *gg = strstr(g_unpacked, "/GG/COM/FDAT/");
        if (gg) *gg = 0; else g_unpacked[0] = 0;
    }
    {   /* the VS engine sits next to the menu module: .../FDAT/209.bin */
        char vs_path[1200];
        snprintf(vs_path, sizeof vs_path, "%s", menu_module);
        char *slash = strrchr(vs_path, '/');
        if (slash && (size_t)(slash - vs_path) + 9 < sizeof vs_path) {
            strcpy(slash + 1, "209.bin");
            FILE *vf = fopen(vs_path, "rb");
            if (vf) {
                g_vs = malloc(1u << 20);
                if (g_vs) g_vs_size = fread(g_vs, 1, 1u << 20, vf);
                fclose(vf);
            }
        }
    }
    int ok = 1;
    for (size_t t = 0; ok && t < sizeof k_tables / sizeof k_tables[0]; ++t) {
        const table *tb = &k_tables[t];
        char name[19];
        if (TABLE_AT(tb) + tb->stride > size || !name_of(data + TABLE_AT(tb), name) ||
            strcmp(name, tb->first) != 0) {
            snprintf(err, err_size, "the %s table is not where Master of Arena (USA) keeps it",
                     tb->category);
            ok = 0;
            break;
        }
        for (uint32_t i = 0; i < tb->count && TABLE_AT(tb) + (i + 1) * tb->stride <= size; ++i) {
            const uint8_t *rec = data + TABLE_AT(tb) + i * tb->stride;
            char type[19] = "";
            if (!name_of(rec, name)) continue;
            text_of(rec + 18, type);
            /* placeholder slots and "no weapon" are not parts */
            if (strcmp(name, "DUMMY") == 0 || strcmp(type, "DUMMY PARTS") == 0 ||
                strcmp(name, "NO WEAPON") == 0) continue;
            char dir[1100];
            const char *sub = sub_folder(tb->category, type);
            snprintf(dir, sizeof dir, "%s/%s%s%s", out_dir, tb->category, sub ? "/" : "",
                     sub ? sub : "");
            if (!make_dirs(dir) || !write_part(dir, tb, i, rec, name, type)) {
                snprintf(err, err_size, "cannot write parts into %s", dir);
                ok = 0;
                break;
            }
            ++*count;
        }
    }
    if (ok && !export_options(data, size, out_dir, count)) {
        snprintf(err, err_size, "the optional parts table is not where Master of Arena (USA) keeps it");
        ok = 0;
    }
    g_menu = NULL;
    g_unpacked[0] = 0;
    free(g_vs);
    g_vs = NULL;
    g_vs_size = 0;
    free(data);
    return ok;
}
