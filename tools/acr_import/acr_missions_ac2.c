/* [Gen2] Armored Core 2's story missions (acr_missions_ac2.h). Format notes:
 * docs/research/gen2-missions.md; research tool tools/gen2/mission_script.py. */
#include "acr_missions_ac2.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define ms2_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define ms2_mkdir(p) mkdir((p), 0755)
#endif

#include "acr_models_ac2.h"   /* ACR_AC2_SCALE */
#include "acr_stages_ac2.h"

/* AC2 units -> Gen 1 world units, as the stages (acr_stages_ac2.c). */
#define WORLD (ACR_AC2_SCALE / 4.0f)
#define MS2_PATH 1300
#define DATA_AT 0x8000u          /* a file's data starts this far in */
#define BRIEFING_TEXT 0x190u
#define BRIEFING_MAX 0x2000u
#define RADIO_AT 0x76D90u
#define RADIO_LINE 0x80u
#define RADIO_MAX 64
#define PLACE_AT 0x40290u
#define PLACE_SIZE 0x80u
#define KIND_SIZE 0x200u
#define KINDS 128u

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static float lef(const uint8_t *p) { uint32_t u = le32(p); float f; memcpy(&f, &u, 4); return f; }

static void set_err(char *err, size_t n, const char *msg, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", msg, detail ? ": " : "", detail ? detail : "");
}

static int make_dirs(const char *path) {
    char buf[MS2_PATH];
    const size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i)
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char saved = buf[i];
            buf[i] = '\0';
            if (ms2_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    return 1;
}

/* ---- reading ---- */

int acr_ac2_mission_list(const uint8_t *data, size_t bytes, acr_ac2_mission *out, int max) {
    int n = 0;
    for (; n < max && (size_t)(n + 1) * 0x40u <= bytes; ++n) {
        const uint8_t *r = data + (size_t)n * 0x40u;
        if (!r[0]) break;
        int len = 0;
        while (len < 0x20 && r[len]) {
            if (r[len] < 32 || r[len] > 126) return n;   /* past the list */
            ++len;
        }
        acr_ac2_mission *m = &out[n];
        memset(m, 0, sizeof *m);
        memcpy(m->name, r, (size_t)len);
        m->step = r[0x20];
        m->b21 = r[0x21];
        m->map = (uint16_t)(100u + r[0x22]);
        m->fixed = r[0x23];
        m->advance = le32(r + 0x24);
        m->reward = le32(r + 0x28);
    }
    return n;
}

/* "27000" -> "27,000" */
static void credits(uint32_t v, char *out, size_t size) {
    char d[16];
    const int n = snprintf(d, sizeof d, "%u", (unsigned)v);
    size_t o = 0;
    for (int i = 0; i < n && o + 1 < size; ++i) {
        if (i && (n - i) % 3 == 0 && o + 1 < size) out[o++] = ',';
        if (o + 1 < size) out[o++] = d[i];
    }
    out[o] = '\0';
}

size_t acr_ac2_briefing_text(const char *src, size_t src_len, uint32_t advance, uint32_t reward, char *out,
                             size_t out_size) {
    size_t o = 0;
    if (!out_size) return 0;
#define PUT(c_) do { if (o + 1 < out_size) out[o++] = (c_); } while (0)
    for (size_t i = 0; i < src_len && src[i]; ++i) {
        const char c = src[i];
        if (c == '\r' || c == '\n') continue;   /* the game breaks lines at @/ only */
        if (c == '@' && i + 1 < src_len) {
            const char k = src[i + 1];
            if (k == '/') { PUT('\n'); ++i; continue; }
            if (k == '*') {   /* a new page */
                while (o && out[o - 1] == '\n') --o;
                const char *pg = "\n@PAGE\n";
                for (const char *q = pg; *q; ++q) PUT(*q);
                ++i;
                continue;
            }
            if ((k == 'x' || k == 'g' || k == 'w' || k == 'c') && i + 2 < src_len) {
                if (k == 'x') {
                    char v[24];
                    credits(src[i + 2] == '0' ? advance : reward, v, sizeof v);
                    for (const char *q = v; *q; ++q) PUT(*q);
                }
                i += 2;
                while (k == 'w' && i + 1 < src_len && src[i + 1] >= '0' && src[i + 1] <= '9') ++i;
                continue;
            }
        }
        PUT(c);
    }
#undef PUT
    while (o && (out[o - 1] == '\n' || out[o - 1] == ' ')) --o;
    out[o] = '\0';
    return o;
}

int acr_ac2_placements(const uint8_t *map, size_t bytes, const uint8_t *kinds, size_t kinds_bytes,
                       acr_ac2_placement *out, int max) {
    if (bytes < 0x18) return 0;
    const uint32_t count = le32(map + 0x14);
    int n = 0;
    for (uint32_t k = 0; k < count && n < max; ++k) {
        const size_t a = PLACE_AT + (size_t)k * PLACE_SIZE;
        if (a + PLACE_SIZE > bytes) break;
        acr_ac2_placement *p = &out[n++];
        memset(p, 0, sizeof *p);
        for (int i = 0; i < 3; ++i) p->pos[i] = lef(map + a + 4u * (unsigned)i);
        p->yaw = lef(map + a + 0x14);
        p->scale = lef(map + a + 0x20);
        p->type = le32(map + a + 0x30);
        p->kind = le32(map + a + 0x48);
        if (kinds && p->kind && p->kind < KINDS && (size_t)(p->kind + 1) * KIND_SIZE <= kinds_bytes) {
            const uint8_t *r = kinds + (size_t)p->kind * KIND_SIZE;
            p->ap = le32(r + 4);
            for (int w = 0; w < 4; ++w) p->weapon[w] = (uint16_t)(le32(r + 0xB0 + 0x10 * w) & 0xFFFFu);
        }
    }
    return n;
}

int acr_ac2_radio_line(const uint8_t *map, size_t bytes, int n, char *out, size_t out_size) {
    if (!out_size) return 0;
    out[0] = '\0';
    const size_t a = RADIO_AT + (size_t)n * RADIO_LINE;
    if (n < 0 || a + RADIO_LINE > bytes || !map[a]) return 0;
    size_t o = 0;
    for (size_t i = 0; i < RADIO_LINE && map[a + i] && o + 1 < out_size; ++i) {
        const uint8_t c = map[a + i];
        if (c == '\n') {   /* the game's line break: " / " */
            if (o + 4 > out_size) break;
            out[o++] = ' '; out[o++] = '/'; out[o++] = ' ';
        } else out[o++] = c >= 32 && c < 127 ? (char)c : ' ';
    }
    out[o] = '\0';
    return 1;
}

/* ---- export ---- */

/* File id's data: 0x8000 in, run on into the next file there is (stitch). */
static uint8_t *data_of(acr_ac2_read_fn read, void *ctx, uint32_t id, int stitch, size_t *bytes) {
    *bytes = 0;
    size_t n = 0, nn = 0;
    uint8_t *d = read(ctx, id, &n);
    if (!d) return NULL;
    uint8_t *next = NULL;
    for (uint32_t k = id + 1; stitch && !next && k < id + 40; ++k) next = read(ctx, k, &nn);
    const size_t body = n > DATA_AT ? n - DATA_AT : 0, extra = next ? (nn < DATA_AT ? nn : DATA_AT) : 0;
    uint8_t *out = (body + extra) ? malloc(body + extra) : NULL;
    if (out) {
        if (body) memcpy(out, d + DATA_AT, body);
        if (extra) memcpy(out + body, next, extra);
        *bytes = body + extra;
    }
    free(d);
    free(next);
    return out;
}

/* A string for a TOML "..." (quotes and backslashes escaped). */
static void toml_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

/* AC2's yaw t faces (-sin t, -cos t); the import's facing f (4,096 a turn)
 * faces (sin f, cos f) in its mirrored x: f = half a turn - t (as the stages' starts). */
static long facing(float yaw) {
    long f4 = lroundf(2048.0f - yaw * (4096.0f / 6.2831853f));
    return ((f4 % 4096) + 4096) % 4096;
}

/* The map's stage.toml: a mission map's name, and start 2 (the second
 * fighter's place: AC TEST's target) on the first enemy, the map's own
 * second start being empty on most maps. */
static void fix_stage_toml(const char *path, const char *name, const acr_ac2_placement *enemy) {
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char *buf = malloc(1 << 16);
    const size_t n = buf ? fread(buf, 1, (1 << 16) - 1, f) : 0;
    fclose(f);
    if (!buf) return;
    buf[n] = '\0';
    f = fopen(path, "wb");
    if (!f) { free(buf); return; }
    for (char *line = buf; *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        if (!strncmp(line, "# Armored Core 2 arena stage", 28)) fputs("# Armored Core 2 mission map", f), fputs(line + 28, f);
        else if (!strncmp(line, "name = ", 7)) fputs("name = ", f), toml_str(f, name);
        else if (!strncmp(line, "kind = ", 7)) fputs("kind = \"mission\"", f);
        else if (enemy && !strncmp(line, "start_2 = ", 10))
            fprintf(f, "start_2 = [%ld, %ld, %ld, %ld]", lroundf(-enemy->pos[0] * WORLD), lroundf(enemy->pos[1] * WORLD),
                    lroundf(enemy->pos[2] * WORLD), facing(enemy->yaw));
        else fputs(line, f);
        fputc('\n', f);
        if (!end) break;
        line = end + 1;
    }
    fclose(f);
    free(buf);
}

static void upper(const char *s, char *out, size_t size) {
    size_t o = 0;
    for (; *s && o + 1 < size; ++s) out[o++] = (*s >= 'a' && *s <= 'z') ? (char)(*s - 32) : *s;
    out[o] = '\0';
}

/* The map's unit models (acr_ac2_stage_units: one per placement type, in
 * the order the placements first use them) as Gen 1 mission units
 * <out>/units/A<map>_<type hex> (A137_1F), drawn by the game in place of its
 * stand-in bodies (main.c gen2_mission_*). Types whose model has fewer than
 * 4 meshes (props, markers, and map 118 whose MT is not found) get none. */
static void export_units(const uint8_t *d, size_t n, const char *out_dir, unsigned id, const acr_ac2_placement *pl,
                         int np) {
    uint32_t types[32];
    float scale[32];
    int nt = 0;
    for (int i = 0; i < np; ++i) {
        int have = 0;
        for (int k = 0; k < nt; ++k) have |= types[k] == pl[i].type;
        if (!have && nt < 32) { types[nt] = pl[i].type; scale[nt] = pl[i].scale; ++nt; }
    }
    if (!nt) return;
    char dirs[32][MS2_PATH];
    const char *dp[32];
    for (int k = 0; k < nt; ++k) {
        snprintf(dirs[k], sizeof dirs[k], "%s/units/A%03u_%02X", out_dir, id % 1000u, (unsigned)(types[k] & 0xFF));
        dp[k] = dirs[k];
    }
    char why[200] = "";
    acr_ac2_stage_units(d, n, id, nt, dp, scale, NULL, why, sizeof why);
    if (why[0]) fprintf(stderr, "Armored Core 2 mission map %u: %s\n", id, why);
}

static void export_map(acr_ac2_read_fn read, void *ctx, const char *out_dir, unsigned id, const char *title,
                       const uint8_t *kinds, size_t kinds_bytes) {
    size_t n = 0;
    uint8_t *d = data_of(read, ctx, id, 1, &n);
    if (!d) return;
    static acr_ac2_placement pl[ACR_AC2_PLACEMENTS_MAX];
    const int np = acr_ac2_placements(d, n, kinds, kinds_bytes, pl, ACR_AC2_PLACEMENTS_MAX);
    /* The enemy: the first of the unit kind placed most (Raven Test's unit 1,
     * a lone AC-like kind with 14,600 AP, is Strung, who only watches). */
    const acr_ac2_placement *enemy = NULL;
    int best = 0;
    for (int i = 0; i < np; ++i) {
        if (!pl[i].ap) continue;
        int c = 0;
        for (int j = 0; j < np; ++j) c += pl[j].kind == pl[i].kind;
        if (c > best) { best = c; enemy = &pl[i]; }
    }

    char dir[MS2_PATH], path[MS2_PATH + 32], why[256] = "";
    acr_ac2_stage_info info;
    snprintf(dir, sizeof dir, "%s/gen2/ac2/stages/%u", out_dir, id);
    if (!acr_ac2_stage_export(d, n, id, dir, &info, why, sizeof why))
        fprintf(stderr, "Armored Core 2 mission map %u left out: %s\n", id, why);
    else {
        char name[64], up[48];
        upper(title ? title : "", up, sizeof up);
        if (title) snprintf(name, sizeof name, "AC2 %s", up);
        else snprintf(name, sizeof name, "AC2 MAP %u", id);
        snprintf(path, sizeof path, "%s/stage.toml", dir);
        fix_stage_toml(path, name, enemy);
    }

    snprintf(dir, sizeof dir, "%s/gen2/ac2/missions/%u", out_dir, id);
    if (!make_dirs(dir)) { free(d); return; }
    snprintf(path, sizeof path, "%s/radio.txt", dir);
    FILE *f = fopen(path, "w");
    if (f) {
        fprintf(f, "# Armored Core 2 mission map %u: its radio lines (+0x76D90), the line's number then its text;\n"
                   "# \" / \" breaks the line on screen (acr-import, Gen 2 project).\n", id);
        char line[RADIO_LINE + 1];
        for (int k = 0; k < RADIO_MAX; ++k)
            if (acr_ac2_radio_line(d, n, k, line, sizeof line)) fprintf(f, "%d %s\n", k, line);
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/units.toml", dir);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "# Armored Core 2 mission map %u: its placements, in the stage's units and frame (as stage.toml:\n"
                   "# x mirrored, y down; facing 4,096 a turn). unit = the placement's number (the mission\n"
                   "# script's unit index), type = its +0x30, kind = its unit-kind row (file 10; 0: a prop or\n"
                   "# marker), ap and weapons = the kind's (acr-import, Gen 2 project).\n", id);
        for (int i = 0; i < np; ++i) {
            const acr_ac2_placement *p = &pl[i];
            fprintf(f, "unit = %d\ntype = %u\nkind = %u\nat = [%ld, %ld, %ld, %ld]\nscale = %.3f\nap = %u\n"
                       "weapons = [%u, %u, %u, %u]\n",
                    i, (unsigned)p->type, (unsigned)p->kind, lroundf(-p->pos[0] * WORLD), lroundf(p->pos[1] * WORLD),
                    lroundf(p->pos[2] * WORLD), facing(p->yaw), (double)p->scale, (unsigned)p->ap, p->weapon[0],
                    p->weapon[1], p->weapon[2], p->weapon[3]);
        }
        fclose(f);
    }
    export_units(d, n, out_dir, id, pl, np);
    free(d);
}

int acr_ac2_missions_export(acr_ac2_read_fn read, void *ctx, const char *out_dir, char *err, size_t err_size) {
    size_t n = 0;
    uint8_t *d = data_of(read, ctx, ACR_AC2_MISSION_LIST, 1, &n);
    static acr_ac2_mission ms[ACR_AC2_MISSIONS_MAX];
    const int nm = d ? acr_ac2_mission_list(d, n < 0x8000 ? n : 0x8000, ms, ACR_AC2_MISSIONS_MAX) : 0;
    free(d);
    if (nm <= 0) { set_err(err, err_size, "no mission list in AC2DATA.BIN file", "2100"); return 0; }

    char dir[MS2_PATH], path[MS2_PATH + 32];
    snprintf(dir, sizeof dir, "%s/gen2/ac2/missions", out_dir);
    if (!make_dirs(dir)) { set_err(err, err_size, "cannot make", dir); return 0; }

    /* The briefings */
    char *text = malloc(BRIEFING_MAX + 256);
    int have_brief[ACR_AC2_MISSIONS_MAX] = { 0 };
    for (int k = 0; text && k < nm; ++k) {
        uint8_t *b = data_of(read, ctx, ACR_AC2_BRIEFING_FIRST + (unsigned)k, 0, &n);
        if (b && n > BRIEFING_TEXT) {
            size_t len = n - BRIEFING_TEXT;
            if (len > BRIEFING_MAX) len = BRIEFING_MAX;
            acr_ac2_briefing_text((const char *)b + BRIEFING_TEXT, len, ms[k].advance, ms[k].reward, text,
                                  BRIEFING_MAX + 256);
            snprintf(path, sizeof path, "%s/briefing-%02d.txt", dir, k);
            FILE *f = fopen(path, "w");
            if (f) {
                fputs(text, f);
                fputc('\n', f);
                have_brief[k] = fclose(f) == 0;
            }
        }
        free(b);
    }
    free(text);

    /* The list */
    snprintf(path, sizeof path, "%s/missions.toml", dir);
    FILE *f = fopen(path, "w");
    if (!f) { set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# Armored Core 2's story missions in the disc's order (AC2DATA.BIN file 2100; acr-import, Gen 2\n"
               "# project). mission = its number (starts a mission); map = the AC2DATA file of its map (the\n"
               "# stage gen2/ac2/stages/<map>, its units and radio in <map>/); step = the story step it is\n"
               "# offered from; fixed = 1 for the story's fixed missions; advance and reward in credits;\n"
               "# briefing = the file of its briefing (\"@PAGE\" lines break the pages).\n");
    for (int k = 0; k < nm; ++k) {
        fprintf(f, "\nmission = %d\nname = ", k);
        toml_str(f, ms[k].name);
        fprintf(f, "\nmap = %u\nstep = %u\nfixed = %u\nadvance = %u\nreward = %u\n", ms[k].map, ms[k].step,
                ms[k].fixed, (unsigned)ms[k].advance, (unsigned)ms[k].reward);
        if (have_brief[k]) fprintf(f, "briefing = \"briefing-%02d.txt\"\n", k);
    }
    if (fclose(f) != 0) { set_err(err, err_size, "cannot write", path); return 0; }

    /* The maps */
    size_t kn = 0;
    uint8_t *kf = data_of(read, ctx, ACR_AC2_UNIT_KINDS, 0, &kn);
    const uint8_t *kinds = NULL;
    size_t kinds_bytes = 0;
    if (kf && kn >= 0x18) {
        const uint32_t at = le32(kf + 0x14);
        if (at < kn) { kinds = kf + at; kinds_bytes = kn - at; }
    }
    for (unsigned id = ACR_AC2_MAP_FIRST; id <= ACR_AC2_MAP_LAST; ++id) {
        const char *title = NULL;
        for (int k = 0; k < nm && !title; ++k) if (ms[k].map == id) title = ms[k].name;
        export_map(read, ctx, out_dir, id, title, kinds, kinds_bytes);
    }
    free(kf);
    return 1;
}
