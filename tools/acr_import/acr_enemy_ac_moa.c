/* Master of Arena mission enemy ACs -> <stages>/MM/enemy-acs.toml.
 *
 * An enemy AC in a mission is an object whose type handler (mission code
 * FDAT 5m, loaded at 0x800A0DD0; handler K at +0x20 + 4K, the `handler` of
 * objects.toml) stores a pointer to a 1,348-byte record in the mission
 * code's own data at object +0x110, then calls the shared AC library's
 * set-up. The record is a table of numbers, not a script: movement, blade,
 * up to 3 weapons, up to 8 distance modes with 12 weighted move sets each,
 * and a list of up to 32 action codes with one weight row per move set.
 * Layout and meaning: ACG1PLUS docs/research/missions/moa/enemy-ac.md
 * (sections 3 and 12); its tool tools/mapping/enemies/enemy_ac_dump.py finds
 * the records the same way. Two types (missions 7 and 17) swap between two
 * records at run time; the second is found as a code constant one record
 * away from the first and written with `second = 1`.
 *
 * Each record weapon fires a player weapon's shot (enemy-ac.md 12.1): its
 * shot code is a player weapon's model id. The file names that player part
 * (`part`, `part_index`: the hand / arms / back part whose weapon detail has
 * the same kind and model id; of several, the one with the record's attack),
 * so the game takes the shot's look, speed and
 * flight from the part and the attack, impact, hit flags and range from the
 * record.
 *
 * Read from the player's own import folder; nothing from the disc is built
 * into this program. */
#include "acr_enemy_ac_moa.h"
#include "acr_moa_region.h"
#include "acr_parts_moa.h"

#include <errno.h>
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

#define MOD_BASE   (acr_moa_info()->mission_base)   /* US 0x800A0DD0, JP 0x800A0DD8 (2026-12-04) */
#define REC        0x544u          /* 1,348 bytes */
#define REC_FIELD  0x110u          /* object +0x110: the record pointer */
#define MAX_RECS   16u

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int16_t s16(const uint8_t *p) { return (int16_t)u16(p); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16; }
static int32_t s32(const uint8_t *p) { return (int32_t)u32(p); }

static void set_err(char *err, size_t n, const char *what, const char *path) {
    if (err && n) snprintf(err, n, "%s%s%s", what, path ? ": " : "", path ? path : "");
}

static uint8_t *read_all(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = n > 0 ? malloc((size_t)n) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    *size = d ? (size_t)n : 0;
    return d;
}

typedef struct found { unsigned type; uint32_t handler, rec; int team; int second; } found;

/* A record that reads as one: counts in range. */
static int sane(const uint8_t *d, size_t n, uint32_t rec) {
    if (rec < MOD_BASE || rec - MOD_BASE + REC > n) return 0;
    const uint8_t *b = d + (rec - MOD_BASE);
    const unsigned modes = u16(b + 0xC8), sets = u16(b + 0xCA), acts = u16(b + 0xCC);
    return modes >= 1 && modes <= 8 && sets >= 1 && sets <= 12 && acts >= 1 && acts <= 32 && u16(b + 0x4C) <= 3;
}

/* Type handlers 1-15 that build an address with lui / addiu (or ori) and
 * store it to object +0x110; the team is what they store to +0x36. */
static unsigned find_records(const uint8_t *d, size_t n, found out[MAX_RECS]) {
    unsigned count = 0;
    for (unsigned t = 1; t < 16 && count < MAX_RECS; ++t) {
        if (0x20 + 4 * t + 4 > n) break;
        const uint32_t h = u32(d + 0x20 + 4 * t);
        if (h < MOD_BASE || h - MOD_BASE >= n) continue;
        uint32_t reg[32] = { 0 }, rec = 0;
        int team = -1;
        for (unsigned k = 0; k < 64 && h - MOD_BASE + 4 * k + 4 <= n; ++k) {
            const uint32_t w = u32(d + (h - MOD_BASE) + 4 * k);
            const unsigned op = w >> 26, rs = (w >> 21) & 31, rt = (w >> 16) & 31, imm = w & 0xFFFF;
            const uint32_t simm = (uint32_t)(int32_t)(int16_t)imm;
            if (op == 0x0F) reg[rt] = (uint32_t)imm << 16;                      /* lui */
            else if (op == 0x09) reg[rt] = (rs ? reg[rs] : 0) + simm;           /* addiu */
            else if (op == 0x0D) reg[rt] = (rs ? reg[rs] : 0) | imm;            /* ori */
            else if (op == 0x2B && imm == REC_FIELD && sane(d, n, reg[rt])) rec = reg[rt];   /* sw rt, 0x110 */
            else if (op == 0x29 && imm == 0x36) team = (int)(reg[rt] & 0xFFFF);  /* sh rt, 0x36 */
            if (rt == 0) reg[0] = 0;
            if (w == 0x03E00008u) break;                                       /* jr ra */
        }
        if (rec) out[count++] = (found){ t, h, rec, team, 0 };
    }
    /* A type that swaps records (missions 7 and 17): a code constant one
     * record before or after its first. */
    const unsigned first = count;
    for (unsigned i = 0; i < first && count < MAX_RECS; ++i) {
        const uint32_t alt[2] = { out[i].rec - REC, out[i].rec + REC };
        for (int a = 0; a < 2 && count < MAX_RECS; ++a) {
            int known = 0;
            for (unsigned j = 0; j < count; ++j) known |= out[j].rec == alt[a];
            if (known || !sane(d, n, alt[a])) continue;
            int used = 0;
            uint32_t reg[32] = { 0 };
            for (size_t o = 0; !used && o + 4 <= n; o += 4) {
                const uint32_t w = u32(d + o);
                const unsigned op = w >> 26, rs = (w >> 21) & 31, rt = (w >> 16) & 31, imm = w & 0xFFFF;
                if (op == 0x0F) reg[rt] = (uint32_t)imm << 16;
                else if (op == 0x09 && rs && reg[rs] && reg[rs] + (uint32_t)(int32_t)(int16_t)imm == alt[a]) used = 1;
            }
            if (used) out[count++] = (found){ out[i].type, out[i].handler, alt[a], out[i].team, 1 };
        }
    }
    return count;
}

static void list_u8(FILE *f, const char *key, const uint8_t *p, unsigned n, const char *note) {
    fprintf(f, "%-18s = [", key);
    for (unsigned k = 0; k < n; ++k) fprintf(f, "%s%u", k ? ", " : "", p[k]);
    fprintf(f, "]%s%s\n", note ? "   # " : "", note ? note : "");
}

static void list_u16(FILE *f, const char *key, const uint8_t *p, unsigned n, const char *note) {
    fprintf(f, "%-18s = [", key);
    for (unsigned k = 0; k < n; ++k) fprintf(f, "%s%u", k ? ", " : "", u16(p + 2 * k));
    fprintf(f, "]%s%s\n", note ? "   # " : "", note ? note : "");
}

/* What a record weapon fires, as a player weapon: kind (0 gun, 1 missile,
 * 2 cannon) and model id, from enemy-ac.md 12.1. -1 = no player model (a
 * gun's timed shell, a launcher's dispenser: none on the disc's records). */
static int weapon_model(unsigned kind, unsigned code, unsigned *player_kind, const char **family) {
    *family = "";
    if (kind == 0 || kind == 0x80) {
        *player_kind = 0;
        const unsigned hi = (code >> 8) & 0xFF, row = hi & 0xF;
        if (hi == 0) { *family = "A bullet streak"; return (int)(code & 0xF); }
        switch (hi >> 4) {
        case 2: *family = "B billboard"; return 20 + (int)row;
        case 4: *family = "C model shot"; return 40 + (int)row;
        case 6: *family = "D energy streak"; return 60 + (int)row;
        case 7: *family = "timed shell"; return -1;
        default: return -1;
        }
    }
    if (kind == 1) {
        *player_kind = 1;
        if ((code & 0xF) < 11) { *family = "seeking missile"; return (int)(code & 0xF); }
        *family = "dispenser";
        return -1;
    }
    if (kind == 2) {
        *player_kind = 2;
        *family = "cannon";
        return (code & 0xF) <= 9 ? (int)(code & 0xF) : -1;
    }
    *player_kind = 0;
    return -1;
}

/* The missions engine (FDAT 207, loaded at 0x80050DD8): its cannon table
 * 0x800968B8, 6 bytes a cannon number (speed, kick, ?, reload at +5). The
 * enemy AC's cannon routine (module 11 0x800A49F8) leads with its +0,
 * pushes itself back by record +0x24 x its +2 >> 8 and then waits its +5
 * (0x800A4A40, 0x800A4C40, 0x800A5140). */
#define ENGINE_BASE  0x80050DD8u
#define CANNON_TABLE 0x800968B8u
static const uint8_t *g_engine;
static size_t g_engine_n;

static void write_weapon(FILE *f, unsigned type, int second, unsigned slot, const uint8_t *w,
                         const uint8_t *menu, size_t menu_n) {
    const unsigned kind = u16(w), code = u16(w + 2);
    unsigned pk = 0;
    const char *family;
    const int model = weapon_model(kind, code, &pk, &family);
    fprintf(f, "\n[[weapon]]\ntype               = %u\n", type);
    if (second) fprintf(f, "second             = 1\n");
    fprintf(f, "slot               = %u\n", slot);
    fprintf(f, "kind               = %u   # 0 / 128 gun (aimed, arm), 1 lock-on launcher, 2 cannon\n", kind);
    fprintf(f, "shot_code          = %u   # 0x%04X\n", code, code);
    fprintf(f, "player_kind        = %u   # the player weapon kind it fires: 0 gun, 1 missile, 2 cannon\n", pk);
    fprintf(f, "model_id           = %d   # %s%s\n", model, family,
            model < 0 ? " (no player model: not on the disc's records)" : "");
    if (kind == 2 && (model == 1 || model == 2))
        fprintf(f, "# cannon %d: the mission code fires B row %d, the VS engine's model %d B row %d (open, enemy-ac.md 12.1)\n",
                model, model == 1 ? 7 : 6, model, model == 1 ? 6 : 7);
    const char *cat = NULL;
    unsigned index = 0;
    char name[24] = "";
    if (model >= 0 && menu && acr_moa_weapon_part(menu, menu_n, pk, (unsigned)model, u16(w + 0x24), &cat, &index, name, sizeof name))
        fprintf(f, "part               = \"%s\"\npart_index         = %u   # %s: its shot's look, speed and flight\n",
                cat, index, name);
    fprintf(f, "flags              = %u   # code bits: 16 whole burst / every lock in one tick, 32 gun along its angles /\n"
               "                         # launcher waits for every lock, 64 muzzle pairs in turn, 128 launcher fan\n",
            code & 0xF0u);
    fprintf(f, "shot_arg           = %u\n", w[4]);
    fprintf(f, "muzzles            = [%u, %u, %u, %u]   # joints: first pair (from, toward), second pair\n", w[5], w[6], w[7], w[8]);
    fprintf(f, "arm_pose           = %d\n", (int)(int8_t)w[0xB]);
    fprintf(f, "fire_anim          = %u   # 255 none\n", w[0xC]);
    fprintf(f, "weight             = %u   # pick weight\n", w[0xD]);
    fprintf(f, "keep_seconds       = %u   # kept at least this long before the next pick\n", w[0xE]);
    fprintf(f, "fire_chance        = %u   # out of 256, each tick it is ready and on aim\n", w[0xF] + 1u);
    fprintf(f, "burst              = %u\n", w[0x10]);
    fprintf(f, "lead               = %u   # aim-ahead passes; 0 aims straight at the target\n", w[0x11]);
    fprintf(f, "range              = %d\n", s16(w + 0x12));
    fprintf(f, "aim_box            = [%u, %d, %u, %d]   # pitch down, pitch up, yaw left, yaw right\n",
            u16(w + 0x14), s16(w + 0x16), u16(w + 0x18), s16(w + 0x1A));
    fprintf(f, "max_locks          = %d\n", s16(w + 0x1C));
    fprintf(f, "ticks_per_lock     = %d\n", s16(w + 0x1E));
    fprintf(f, "wait_ticks         = %u   # after a burst (a cannon waits its shot's reload)\n", w[0x20]);
    fprintf(f, "hit_flags          = %u   # 0x17 solid, 0x27 energy\n", w[0x22]);
    fprintf(f, "attack             = %u\n", u16(w + 0x24));
    fprintf(f, "impact             = %u\n", w[0x26]);
    if (kind == 2 && (code & 0xF) <= 9 && g_engine) {
        const size_t o = acr_moa_off(207, CANNON_TABLE - ENGINE_BASE) + 6u * (code & 0xF);   /* US place, moved for the disc */
        if (o + 6 <= g_engine_n) {
            fprintf(f, "cannon_speed       = %d   # its shot's speed for the aim-ahead (cannon table +0)\n", s16(g_engine + o));
            fprintf(f, "cannon_kick        = %u   # x the AC's recoil_factor >> 8: the push back (table +2)\n", u16(g_engine + o + 2));
            fprintf(f, "cannon_reload      = %u   # ticks it waits after a shot (table +5)\n", g_engine[o + 5]);
        }
    }
}

static void write_record(FILE *f, const found *r, const uint8_t *b, const uint8_t *menu, size_t menu_n) {
    fprintf(f, "\n[[ac]]\ntype               = %u   # the objects' handler (objects.toml), handler code 0x%08X\n",
            r->type, (unsigned)r->handler);
    if (r->second) fprintf(f, "second             = 1   # swapped in by the mission's own code\n");
    fprintf(f, "record             = %u   # 0x%08X (mission code +0x%X)\n", (unsigned)r->rec, (unsigned)r->rec,
            (unsigned)(r->rec - MOD_BASE));
    if (r->team >= 0) fprintf(f, "team               = %u   # team word 0x%04X: 1 yours, 2 enemy\n", (unsigned)r->team & 0xFF, (unsigned)r->team);
    fprintf(f, "legs_class         = %u   # 0 biped (kneels to fire a cannon); 1-3 fire standing; 2 four legs\n", b[0]);
    fprintf(f, "sound_cues         = [");
    for (unsigned k = 0; k < 5; ++k) fprintf(f, "%s%u, %u, %u", k ? ", " : "", b[1 + 4 * k], b[2 + 4 * k], b[3 + 4 * k]);
    fprintf(f, "]   # 5 x (animation frame, sound, volume)\n");
    fprintf(f, "lift               = %u   # 64ths of a unit a tick, per tick; 0 never leaves the ground\n", u16(b + 0x16));
    fprintf(f, "max_climb          = %u\n", u16(b + 0x18));
    fprintf(f, "air_accel          = %u\n", u16(b + 0x1A));
    fprintf(f, "air_max            = %u\n", u16(b + 0x1C));
    fprintf(f, "ground_accel       = %u   # boost (biped) or glide (four legs)\n", u16(b + 0x1E));
    fprintf(f, "ground_max         = %u\n", u16(b + 0x20));
    fprintf(f, "turn_step          = %u   # 4096 a turn, per tick\n", u16(b + 0x22));
    fprintf(f, "recoil_factor      = %u\n", u16(b + 0x24));
    fprintf(f, "dust_pairs         = %u\n", b[0x2F]);
    list_u8(f, "dust_joints", b + 0x30, 8, "joint pairs");
    fprintf(f, "flame_mask         = %u\n", u16(b + 0x38));
    fprintf(f, "boost_sounds       = [%u, %u]   # start, loop\n", b[0x3A], b[0x3B]);
    fprintf(f, "blade_joints       = [%u, %u]\n", b[0x2C], b[0x2D]);
    fprintf(f, "blade_hit_flags    = %u\n", b[0x3C]);
    fprintf(f, "blade_attack       = %u   # 0 no blade\n", u16(b + 0x3E));
    fprintf(f, "blade_impact       = %u\n", b[0x40]);
    fprintf(f, "blade_reach        = %u   # 0 never swings\n", u16(b + 0x42) & 0xFFFu);
    fprintf(f, "blade_area         = %u   # 1 hits anything within reach of the body\n", (u16(b + 0x42) >> 15) & 1u);
    fprintf(f, "blade_wait         = %u   # ticks after a swing\n", u16(b + 0x44));
    fprintf(f, "blade_frames       = [%u, %u, %u, %u]   # ground first, last; air first, last (255 no air swing)\n",
            b[0x46], b[0x47], b[0x48], b[0x49]);
    fprintf(f, "blade_sound        = %u\n", b[0x4A]);
    fprintf(f, "explosion_set      = %u\n", b[0x4B]);
    const unsigned nw = u16(b + 0x4C) > 3 ? 3 : u16(b + 0x4C);
    const unsigned nm = u16(b + 0xC8), ns = u16(b + 0xCA), na = u16(b + 0xCC);
    fprintf(f, "weapons            = %u\n", nw);
    fprintf(f, "obstacle_command   = %u   # issued when a stage box blocks it\n", b[0xCE]);
    fprintf(f, "modes              = %u\n", nm);
    list_u8(f, "mode_weights", b + 0xCF, nm, NULL);
    for (unsigned m = 0; m < nm; ++m) {
        const uint8_t *M = b + 0xD8 + 88 * m;
        char key[32];
        snprintf(key, sizeof key, "mode_%u", m);
        fprintf(f, "%-18s = [%d, %d, %d, %u]   # enter, stay, near distances (twice the world distance;"
                   " 2147483647 any), most refreshes in it\n", key, s32(M), s32(M + 4), s32(M + 8), u16(M + 0xC));
        snprintf(key, sizeof key, "mode_%u_far", m);
        list_u8(f, key, M + 0x0E, ns, "move set weights");
        snprintf(key, sizeof key, "mode_%u_far_keep", m);
        list_u16(f, key, M + 0x1A, ns, "refreshes (60 a second)");
        snprintf(key, sizeof key, "mode_%u_near", m);
        list_u8(f, key, M + 0x32, ns, NULL);
        snprintf(key, sizeof key, "mode_%u_near_keep", m);
        list_u16(f, key, M + 0x3E, ns, NULL);
    }
    fprintf(f, "move_sets          = %u\n", ns);
    fprintf(f, "actions            = %u\n", na);
    list_u8(f, "action_codes", b + 0x398, na, "command codes (enemy-ac.md section 5)");
    for (unsigned s = 0; s < ns; ++s) {
        char key[32];
        snprintf(key, sizeof key, "move_set_%u", s);
        list_u8(f, key, b + 0x3B8 + 33 * s, na + 1, "weight of nothing, then one per action");
    }
    for (unsigned k = 0; k < nw; ++k) write_weapon(f, r->type, r->second, k, b + 0x4E + 40 * k, menu, menu_n);
}

int acr_export_moa_enemy_acs(const char *unpacked_dir, const char *stages_dir, uint32_t *count,
                             char *err, size_t err_size) {
    if (count) *count = 0;
    char path[1400];
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/206.bin", unpacked_dir);
    size_t menu_n = 0;
    uint8_t *menu = read_all(path, &menu_n);   /* for the player weapons; without it no `part` */
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/207.bin", unpacked_dir);
    uint8_t *engine = read_all(path, &g_engine_n);   /* the cannon table; without it no cannon_* */
    g_engine = engine;
    for (unsigned m = 0; m < 20; ++m) {
        snprintf(path, sizeof path, "%s/GG/COM/FDAT/%03u.bin", unpacked_dir, 5 * m);
        size_t n = 0;
        uint8_t *d = read_all(path, &n);
        if (!d) continue;
        found recs[MAX_RECS];
        const unsigned nr = n >= 0x60 ? find_records(d, n, recs) : 0;
        snprintf(path, sizeof path, "%s/%02u", stages_dir, m);
        if (acr_mkdir(path) != 0 && errno != EEXIST) { free(d); free(menu); free(engine); g_engine = NULL; set_err(err, err_size, "cannot make", path); return 0; }
        snprintf(path, sizeof path, "%s/%02u/enemy-acs.toml", stages_dir, m);
        FILE *f = fopen(path, "wb");
        if (!f) { free(d); free(menu); free(engine); g_engine = NULL; set_err(err, err_size, "cannot write", path); return 0; }
        fprintf(f, "# Master of Arena mission %u's enemy ACs, imported from your disc by acr-import\n"
                   "# (mission code FDAT %u: the 1,348-byte records its type handlers give object +0x110).\n"
                   "# [[ac]] = one record (`type` = the objects' handler in objects.toml); [[weapon]] = one of\n"
                   "# its weapons. Meaning: ACG1PLUS docs/research/missions/moa/enemy-ac.md.\n"
                   "# Speeds in 64ths of a world unit a tick; clocks in refreshes (60 a second).\n"
                   "acs = %u\n", m, 5 * m, nr);
        for (unsigned i = 0; i < nr; ++i) write_record(f, &recs[i], d + (recs[i].rec - MOD_BASE), menu, menu_n);
        free(d);
        if (fclose(f) != 0) { free(menu); free(engine); g_engine = NULL; set_err(err, err_size, "cannot write", path); return 0; }
        if (count) *count += nr;
    }
    free(menu);
    free(engine);
    g_engine = NULL;
    return 1;
}
