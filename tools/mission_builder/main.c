/* ACR Mission Builder (2026-12-10; docs/missions/BUILDER.md).
 *
 * A separate program next to the game (owner: "I would like it to sit next
 * to the PC versions exe as a separate app. It would use what the user
 * already provided with their disc imports. The goal is to be able to share
 * it onto any other platform but the builder would only need to be
 * available for windows").
 *
 * It reads the game's disc import ("import" next to it, or the folder given
 * on the command line), shows a mission map from above as the game draws it,
 * and lets the player put units of the roster (any imported disc's) and
 * their own start on it. It saves a mission file (docs/missions/CUSTOM.md
 * format, `unit` and `start_at` lines) into the game's MY MISSIONS folder
 * (docs/missions/MY-MISSIONS.md), which every version of the game plays. The
 * file holds no disc data: only map and unit numbers and positions.
 *
 * Controls: mouse (left: place / pick / drag, right or middle drag: pan,
 * wheel: zoom) and keys (WASD / arrows pan, Q / E turn the picked unit,
 * Delete removes it, Ctrl+S saves). */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>   /* WinMain on Windows */
#include <math.h>
#include <string.h>

#include "acr_render.h"
#include "demo_stage.h"
#include "pref_path.h"
#include "../../gen1/acr_gen1_custom.h"
#include "../../gen1/acr_gen1_mission.h"
#include "../../gen1/acr_gen1_missions.h"
#include "../../gen1/acr_gen1_roster.h"
#include "../../gen1/acr_gen1_stage.h"

#define WHITE 0xe4, 0xe0, 0xd4
#define DIM 0x8f, 0x8a, 0x80
#define HILITE 0xff, 0xec, 0xc8
#define BAD 0xff, 0x5a, 0x4e
#define GOOD 0x8c, 0xe0, 0x9a
#define GOLD 0xff, 0xd0, 0x60

#define PANEL_W 236.0f          /* the right-hand panel, HUD units (480 high) */
#define MAX_UNITS ACR_GEN1_CUSTOM_ADDS
#define MAX_MAPS 128
#define LIST_ROWS 11
#define BRIEF_MAX 240

/* ---- the mission being made ---- */

typedef struct placed {
    int map, type;              /* the roster's id, "map:type" */
    int32_t x, y, z;            /* engine world (MAP SIDE as on the discs), y down */
    int yaw;                    /* engine facing, 4096 a turn */
} placed;

static struct {
    int map;                    /* -1 none yet */
    placed u[MAX_UNITS];
    int units;
    int start_on;
    int32_t start[4];           /* engine x, y down, z, facing */
    char name[40];
    char brief[BRIEF_MAX];
    int time_s;                 /* 0 = no clock */
    int reward;
    char file[256];             /* the file it was opened from / saved as ("" = new) */
    int dirty;
} M;

/* ---- the program's state ---- */

static const char *g_import = "";
static char g_missions_dir[1100];
static struct { int id; char label[48]; } g_maps[MAX_MAPS];
static int g_map_count, g_map_cur = -1;
static int g_roster_ok[512];    /* roster rows whose map is in this import */
static int g_rows[512], g_row_count, g_row_cur, g_row_top;
static demo_stage g_stage;
static int g_stage_ok;
enum { TOOL_PLACE, TOOL_START, TOOL_SELECT };
static int g_tool = TOOL_PLACE;
static int g_sel = -1;          /* the picked unit, -1 none; -2 the start */
static int g_drag;              /* moving the picked one with the left button */
static int g_pan;               /* panning with the right / middle button */
static float g_cam[3];          /* the point looked at: engine x, world y up, z */
static float g_dist = 20000.0f; /* the eye's height over it */
static char g_status[160];
static Uint64 g_status_ms;
enum { EDIT_NONE, EDIT_NAME, EDIT_BRIEF };
static int g_edit;
static int g_pw = 1280, g_ph = 720;
static float g_hud_w = 853.0f;
static float g_mx, g_my;        /* the mouse, HUD units */
static float g_proj[16], g_view[16], g_inv[16];
static int g_vx, g_vy, g_vw, g_vh;   /* the map view, pixels */
static int g_open_next;         /* OPEN: the next file to try in the folder */

static void say(const char *fmt, ...) SDL_PRINTF_VARARG_FUNC(1);
static void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    SDL_vsnprintf(g_status, sizeof g_status, fmt, ap);
    va_end(ap);
    g_status_ms = SDL_GetTicks();
    SDL_Log("builder: %s", g_status);
}

/* ---- matrices (column major, as acr_render) ---- */

static void mat_mul(float o[16], const float a[16], const float b[16]) {
    float r[16];
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a[k * 4 + rr] * b[c * 4 + k];
            r[c * 4 + rr] = s;
        }
    SDL_memcpy(o, r, sizeof r);
}

static int mat_inv(float o[16], const float m[16]) {
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0) return 0;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) o[i] = inv[i] * det;
    return 1;
}

/* A world point (engine x, y up, z) -> HUD units; 0 when behind the eye. */
static int to_hud(const float w[3], float *hx, float *hy) {
    float pv[16];
    mat_mul(pv, g_proj, g_view);
    const float c[4] = {
        pv[0] * w[0] + pv[4] * w[1] + pv[8] * w[2] + pv[12],
        pv[1] * w[0] + pv[5] * w[1] + pv[9] * w[2] + pv[13],
        pv[2] * w[0] + pv[6] * w[1] + pv[10] * w[2] + pv[14],
        pv[3] * w[0] + pv[7] * w[1] + pv[11] * w[2] + pv[15],
    };
    if (c[3] <= 1e-3f) return 0;
    const float nx = c[0] / c[3], ny = c[1] / c[3];
    const float px = (float)g_vx + (nx * 0.5f + 0.5f) * (float)g_vw, py = (float)g_vy + (0.5f - ny * 0.5f) * (float)g_vh;
    const float s = 480.0f / (float)g_ph;
    *hx = px * s;
    *hy = py * s;
    return 1;
}

/* The map under a HUD point: 1 and the spot (engine x, y down, z). */
static int pick_ground(float hx, float hy, int32_t out[3]) {
    if (!g_stage_ok) return 0;
    const float s = (float)g_ph / 480.0f;
    const float px = hx * s, py = hy * s;
    const float nx = (px - (float)g_vx) / (float)g_vw * 2.0f - 1.0f, ny = 1.0f - (py - (float)g_vy) / (float)g_vh * 2.0f;
    float p[2][3];
    for (int k = 0; k < 2; ++k) {
        const float z = k ? 1.0f : -1.0f;
        const float *m = g_inv;
        const float w = m[3] * nx + m[7] * ny + m[11] * z + m[15];
        for (int i = 0; i < 3; ++i) p[k][i] = (m[i] * nx + m[4 + i] * ny + m[8 + i] * z + m[12 + i]) / w;
    }
    /* collision axes: y down */
    const int32_t a[3] = { (int32_t)p[0][0], (int32_t)-p[0][1], (int32_t)p[0][2] };
    const int32_t b[3] = { (int32_t)p[1][0], (int32_t)-p[1][1], (int32_t)p[1][2] };
    int32_t t;
    if (acr_gen1_stage_segment(&g_stage.collision, a, b, &t)) {
        out[0] = a[0] + (int32_t)((int64_t)(b[0] - a[0]) * t / 1024);
        out[1] = a[1] + (int32_t)((int64_t)(b[1] - a[1]) * t / 1024);
        out[2] = a[2] + (int32_t)((int64_t)(b[2] - a[2]) * t / 1024);
        int32_t fy;
        if (acr_gen1_stage_floor(&g_stage.collision, out[0], out[2], out[1] - 40, &fy)) out[1] = fy;
        return 1;
    }
    /* nothing hit: the level of the look point */
    const float dy = p[1][1] - p[0][1];
    if (dy > -1e-3f && dy < 1e-3f) return 0;
    const float f = (g_cam[1] - p[0][1]) / dy;
    out[0] = (int32_t)(p[0][0] + (p[1][0] - p[0][0]) * f);
    out[1] = (int32_t)-g_cam[1];
    out[2] = (int32_t)(p[0][2] + (p[1][2] - p[0][2]) * f);
    return 1;
}

/* ---- maps and roster in this import ---- */

static int stage_present(int id) {
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/stages/%02d/stage.toml", g_import, id);
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE;
}

static const char *disc_of(int map) {
    return map < 20 ? "MOA" : map < 100 ? "PP" : map < 170 ? "AC1" : "OWN";
}

static void find_maps(void) {
    /* names from the import's mission lists (MoA, PP) and our own missions */
    static acr_gen1_mission_list list;
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/missions/missions.toml", g_import);
    char *t = SDL_LoadFile(path, NULL);
    acr_gen1_missions_build(&list, t);
    SDL_free(t);
    SDL_snprintf(path, sizeof path, "%s/missions/missions-pp.toml", g_import);
    t = SDL_LoadFile(path, NULL);
    if (t) acr_gen1_missions_append(&list, t);
    SDL_free(t);
    g_map_count = 0;
    for (int id = 0; id < 190 && g_map_count < MAX_MAPS; ++id) {
        if (!acr_gen1_mission_own_map_ok(id) || !stage_present(id)) continue;
        const char *name = NULL;
        for (int i = 0; i < list.count && !name; ++i)
            if (list.m[i].map == id && !list.m[i].custom && !list.m[i].own) name = list.m[i].name;
        for (int i = 0; i < list.count && !name; ++i)
            if (list.m[i].map == id) name = list.m[i].name;
        SDL_snprintf(g_maps[g_map_count].label, sizeof g_maps[g_map_count].label, "%s %d%s%s", disc_of(id), id,
                     name ? " " : "", name ? name : "");
        g_maps[g_map_count].id = id;
        ++g_map_count;
    }
    /* the roster's units whose disc is imported */
    g_row_count = 0;
    for (int i = 0; i < acr_gen1_roster_count && i < 512; ++i) {
        const acr_gen1_roster_row *r = &acr_gen1_roster_rows[i];
        g_roster_ok[i] = stage_present(r->map);
        if (g_roster_ok[i] && g_row_count < 512) g_rows[g_row_count++] = i;
    }
    SDL_Log("builder: %d maps, %d units in %s", g_map_count, g_row_count, g_import);
}

static const acr_gen1_roster_row *row_of(int map, int type) { return acr_gen1_roster_find(map, type); }

static void frame_map(void) {
    const acr_gen1_stage *c = &g_stage.collision;
    float cx = ((float)c->lo[0] + (float)c->hi[0]) * 0.5f, cz = ((float)c->lo[2] + (float)c->hi[2]) * 0.5f;
    float ext = SDL_max((float)(c->hi[0] - c->lo[0]), (float)(c->hi[2] - c->lo[2])) * 0.5f;
    /* the mission area box (box 2) when the map has one: the playable part */
    if (g_stage.own_bounds >= 2) {
        const acr_gen1_stage_bound *b = &g_stage.own_bound[1];
        cx = ((float)b->lo[0] + (float)b->hi[0]) * 0.5f;
        cz = ((float)b->lo[2] + (float)b->hi[2]) * 0.5f;
        ext = SDL_max((float)(b->hi[0] - b->lo[0]), (float)(b->hi[2] - b->lo[2])) * 0.5f;
    }
    if (ext < 3000) ext = 3000;
    if (ext > 40000) ext = 40000;
    g_cam[0] = cx;
    g_cam[2] = cz;
    int32_t fy;
    g_cam[1] = acr_gen1_stage_floor(c, (int32_t)cx, (int32_t)cz, c->hi[1], &fy) ? (float)-fy : 0.0f;
    g_dist = ext * 2.6f;
}

static void load_map(int idx) {
    if (idx < 0 || idx >= g_map_count) return;
    if (g_stage_ok) demo_stage_free(&g_stage);
    g_map_cur = idx;
    M.map = g_maps[idx].id;
    g_stage_ok = demo_stage_load(g_import, M.map, &g_stage);
    if (!g_stage_ok) { say("MAP %d WOULD NOT LOAD: RE-IMPORT YOUR DISC", M.map); return; }
    frame_map();
    if (!M.start_on && g_stage.record0_ok) {
        for (int i = 0; i < 4; ++i) M.start[i] = g_stage.record0[i];
        M.start_on = 1;
    }
}

static int map_index(int id) {
    for (int i = 0; i < g_map_count; ++i)
        if (g_maps[i].id == id) return i;
    return -1;
}

static void new_mission(void) {
    SDL_memset(&M, 0, sizeof M);
    M.map = -1;
    SDL_strlcpy(M.name, "NEW MISSION", sizeof M.name);
    M.time_s = 8 * 60;
    M.reward = 20000;
    g_sel = -1;
    if (g_map_count) load_map(g_map_cur >= 0 ? g_map_cur : 0);
}

/* ---- saving ---- */

static void slug(const char *name, char *out, size_t cap) {
    size_t o = 0;
    int dash = 0;
    for (const char *p = name; *p && o + 1 < cap; ++p) {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (dash && o) out[o++] = '-'; out[o++] = c; dash = 0; }
        else dash = 1;
    }
    if (!o) { SDL_strlcpy(out, "mission", cap); return; }
    out[o] = 0;
}

static void put_escaped(char *buf, size_t cap, size_t *n, const char *s) {
    for (; *s && *n + 3 < cap; ++s) {
        if (*s == '"' || *s == '\\') buf[(*n)++] = '\\';
        if (*s == '\n') { buf[(*n)++] = '\\'; buf[(*n)++] = 'n'; continue; }
        buf[(*n)++] = *s;
    }
    buf[*n] = 0;
}

/* Words wrapped at `width` letters (the briefing's pages are about 32 wide). */
static void wrap(const char *in, char *out, size_t cap, int width) {
    size_t o = 0;
    int col = 0;
    const char *p = in;
    while (*p && o + 2 < cap) {
        while (*p == ' ') ++p;
        const char *w = p;
        while (*p && *p != ' ') ++p;
        const int len = (int)(p - w);
        if (!len) break;
        if (col && col + 1 + len > width) { out[o++] = '\n'; col = 0; }
        else if (col) { out[o++] = ' '; ++col; }
        for (int k = 0; k < len && o + 1 < cap; ++k) out[o++] = w[k];
        col += len;
    }
    out[o] = 0;
}

static size_t write_mission(char *buf, size_t cap) {
    size_t n = 0;
#define PUT(...) do { if (n < cap) n += (size_t)SDL_snprintf(buf + n, cap - n, __VA_ARGS__); } while (0)
    PUT("# Made with the ACR Mission Builder (docs/missions/BUILDER.md). Plays in MISSIONS > MY MISSIONS.\n");
    PUT("# Holds no disc data: the player needs the discs of its map and units in their own import.\n\n");
    PUT("name      = \"");
    if (n < cap) put_escaped(buf, cap, &n, M.name);
    PUT("\"\nrequester = \"Player\"\nmap       = %d\nlayout    = \"none\"\n", M.map);
    PUT("reward    = %d\n", M.reward);
    if (M.time_s) PUT("time      = \"%d:%02d\"\n", M.time_s / 60, M.time_s % 60);
    PUT("win       = \"destroy all\"\n");
    if (M.start_on) PUT("start_at  = [%d, %d, %d, %d]\n", (int)M.start[0], (int)M.start[1], (int)M.start[2], M.start[3] & 4095);
    PUT("\n# unit = [\"map:type\", x, y, z, facing]: x and facing as the import's objects.toml writes them\n");
    for (int i = 0; i < M.units; ++i) {
        const placed *u = &M.u[i];
        /* the file's x is the import's (-(engine x) with MAP SIDE as on the
         * discs), its facing the import's too (acr_gen1_stage.h ACR_FX / ACR_FYAW) */
        const int fx = -(int)u->x, ff = (4096 - (u->yaw & 4095)) & 4095;
        const acr_gen1_roster_row *r = row_of(u->map, u->type);
        PUT("unit = [\"%d:%d\", %d, %d, %d, %d]   # %s\n", u->map, u->type, fx, (int)u->y, (int)u->z, ff, r ? r->name : "?");
    }
    /* the briefing: the player's words, then the usual summary page */
    char text[BRIEF_MAX * 2], w[BRIEF_MAX * 2];
    SDL_strlcpy(text, M.brief[0] ? M.brief : "Destroy all enemy units.", sizeof text);
    wrap(text, w, sizeof w, 32);
    PUT("\npages = [\n  \"");
    if (n < cap) put_escaped(buf, cap, &n, w);
    PUT("\",\n  \"Theater of operations: \\n  %s map %d\\nEnemy forces:\\n  Units x%d\\nObjective: Destroy all\\n", disc_of(M.map), M.map, M.units);
    if (M.time_s) PUT("Time limit: %d:%02d", M.time_s / 60, M.time_s % 60);
    else PUT("Time limit: none");
    PUT("\",\n]\n");
#undef PUT
    return n;
}

static void save_mission(void) {
    if (M.map < 0) { say("PICK A MAP FIRST"); return; }
    if (!M.units) { say("PUT AT LEAST ONE UNIT ON THE MAP"); return; }
    static char buf[16384];
    const size_t n = write_mission(buf, sizeof buf);
    /* checked as the game will read it */
    static acr_gen1_custom check;
    char err[200];
    acr_gen1_custom_user_clear();
    if (!acr_gen1_custom_user_add("builder-check.toml", buf, n, err, sizeof err)) { say("NOT SAVED: %s", err); return; }
    acr_gen1_custom_user_clear();
    (void)check;
    char path[1400];
    if (!M.file[0]) {
        char base[64];
        slug(M.name, base, sizeof base);
        for (int k = 1; k < 100; ++k) {
            if (k == 1) SDL_snprintf(M.file, sizeof M.file, "%s.toml", base);
            else SDL_snprintf(M.file, sizeof M.file, "%s-%d.toml", base, k);
            SDL_snprintf(path, sizeof path, "%s/%s", g_missions_dir, M.file);
            SDL_PathInfo info;
            if (!SDL_GetPathInfo(path, &info)) break;
        }
    }
    SDL_snprintf(path, sizeof path, "%s/%s", g_missions_dir, M.file);
    if (!SDL_SaveFile(path, buf, n)) { say("COULD NOT WRITE %s", M.file); M.file[0] = 0; return; }
    M.dirty = 0;
    say("SAVED %s: IN THE GAME, MISSIONS > MY MISSIONS", M.file);
}

/* OPEN: the next mission file in the folder the builder can edit (only
 * `unit` lines and start_at; a file with other enemy lines is skipped). */
static void open_next(void) {
    int n = 0;
    char **names = SDL_GlobDirectory(g_missions_dir, "*.toml", SDL_GLOB_CASEINSENSITIVE, &n);
    if (!names || !n) { SDL_free(names); say("NO MISSION FILES IN THE FOLDER YET"); return; }
    for (int tries = 0; tries < n; ++tries) {
        const int i = (g_open_next++) % n;
        char path[1400];
        SDL_snprintf(path, sizeof path, "%s/%s", g_missions_dir, names[i]);
        size_t len = 0;
        char *t = SDL_LoadFile(path, &len);
        if (!t) continue;
        static acr_gen1_custom c;
        char err[200];
        acr_gen1_custom_user_clear();
        const int ok = acr_gen1_custom_user_add(names[i], t, len, err, sizeof err);
        SDL_free(t);
        if (!ok) continue;
        char id[ACR_GEN1_MISSION_ID];
        acr_gen1_custom_user_id(names[i], id);
        if (!acr_gen1_custom_find(id, &c)) continue;
        int editable = !c.squad && !c.acus && c.waves == 0 && map_index(c.map) >= 0;
        for (int k = 0; k < c.adds && editable; ++k) editable = c.add[k].src == 2;
        if (!editable) continue;
        SDL_memset(&M, 0, sizeof M);
        SDL_strlcpy(M.name, c.name, sizeof M.name);
        SDL_strlcpy(M.file, names[i], sizeof M.file);
        M.reward = c.reward;
        M.time_s = (int)(c.time_ticks / ACR_GEN1_CUSTOM_TICKS_PER_S);
        M.start_on = c.start_on;
        for (int k = 0; k < 4; ++k) M.start[k] = c.start_at[k];
        for (int k = 0; k < c.adds && k < MAX_UNITS; ++k) {
            placed *u = &M.u[M.units++];
            u->map = c.add[k].umap;
            u->type = c.add[k].utype;
            u->x = -c.add[k].x;
            u->y = c.add[k].y;
            u->z = c.add[k].z;
            u->yaw = (4096 - (c.add[k].facing & 4095)) & 4095;
        }
        if (c.pages) {   /* the first page back as one line */
            SDL_strlcpy(M.brief, c.page[0], sizeof M.brief);
            for (char *q = M.brief; *q; ++q) if (*q == '\n') *q = ' ';
        }
        const int keep = M.start_on;
        load_map(map_index(c.map));
        M.start_on = keep || M.start_on;
        g_sel = -1;
        acr_gen1_custom_user_clear();
        SDL_free(names);
        say("OPENED %s", M.file);
        return;
    }
    acr_gen1_custom_user_clear();
    SDL_free(names);
    say("NO FILE HERE THE BUILDER CAN EDIT (HAND-MADE FILES: USE A TEXT EDITOR)");
}

/* ---- editing ---- */

static int unit_at(float hx, float hy) {
    int best = -1;
    float bd = 12.0f * 12.0f;
    for (int i = 0; i < M.units; ++i) {
        const float w[3] = { (float)M.u[i].x, (float)-M.u[i].y, (float)M.u[i].z };
        float sx, sy;
        if (!to_hud(w, &sx, &sy)) continue;
        const float d = (sx - hx) * (sx - hx) + (sy - hy) * (sy - hy);
        if (d < bd) { bd = d; best = i; }
    }
    if (M.start_on) {
        const float w[3] = { (float)M.start[0], (float)-M.start[1], (float)M.start[2] };
        float sx, sy;
        if (to_hud(w, &sx, &sy) && (sx - hx) * (sx - hx) + (sy - hy) * (sy - hy) < bd) best = -2;
    }
    return best;
}

static void place_unit(const int32_t at[3]) {
    if (M.units >= MAX_UNITS) { say("%d UNITS IS THE MOST A MISSION FILE TAKES", MAX_UNITS); return; }
    if (g_row_cur < 0 || g_row_cur >= g_row_count) { say("PICK A UNIT IN THE LIST"); return; }
    const acr_gen1_roster_row *r = &acr_gen1_roster_rows[g_rows[g_row_cur]];
    placed *u = &M.u[M.units];
    u->map = r->map;
    u->type = r->type;
    u->x = at[0];
    u->y = at[1];
    u->z = at[2];
    if (r->cls == ACR_GEN1_OURS_FLYER) u->y -= 1200;   /* flyers start in the air */
    /* facing the start, as a guard would */
    if (M.start_on) {
        const float dx = (float)(M.start[0] - at[0]), dz = (float)(M.start[2] - at[2]);
        u->yaw = ((int)(SDL_atan2f(dx, dz) * 4096.0f / 6.2831853f) + 4096) & 4095;
    }
    g_sel = M.units++;
    M.dirty = 1;
    say("%s PLACED (%d/%d)", r->name, M.units, MAX_UNITS);
}

static void delete_sel(void) {
    if (g_sel < 0 || g_sel >= M.units) return;
    for (int i = g_sel; i + 1 < M.units; ++i) M.u[i] = M.u[i + 1];
    --M.units;
    g_sel = -1;
    M.dirty = 1;
}

static void turn_sel(int by) {
    if (g_sel >= 0 && g_sel < M.units) { M.u[g_sel].yaw = (M.u[g_sel].yaw + by) & 4095; M.dirty = 1; }
    else if (g_sel == -2) { M.start[3] = (M.start[3] + by) & 4095; M.dirty = 1; }
}

/* ---- panel buttons ---- */

typedef struct button { float x, y, w, h; int id; } button;
static button g_btn[64];
static int g_btns;
enum { B_MAP_PREV = 1, B_MAP_NEXT, B_TOOL_PLACE, B_TOOL_START, B_TOOL_SELECT, B_ROW0, B_NAME = 40, B_BRIEF,
       B_TIME_DN, B_TIME_UP, B_PAY_DN, B_PAY_UP, B_SAVE, B_NEW, B_OPEN, B_DELETE, B_LIST_UP, B_LIST_DN };

static void add_btn(float x, float y, float w, float h, int id) {
    if (g_btns < 64) g_btn[g_btns++] = (button){ x, y, w, h, id };
}
static int btn_at(float x, float y) {
    for (int i = 0; i < g_btns; ++i)
        if (x >= g_btn[i].x && x < g_btn[i].x + g_btn[i].w && y >= g_btn[i].y && y < g_btn[i].y + g_btn[i].h) return g_btn[i].id;
    return 0;
}

static void text(float x, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) { acr_hud_text(x, y, t, r, g, b); }

static void button_box(float x, float y, float w, float h, const char *label, int on, int id) {
    const int hover = g_mx >= x && g_mx < x + w && g_my >= y && g_my < y + h;
    acr_hud_rect(x, y, w, h, on ? 0x8a : 0x2a, on ? 0x24 : 0x2e, on ? 0x1c : 0x34, 255, 1);
    acr_hud_rect(x, y, w, h, hover ? 0xff : 0x6a, hover ? 0xec : 0x66, hover ? 0xc8 : 0x5e, 255, 0);
    const float tw = 8.0f * (float)SDL_strlen(label);
    if (on) text(x + (w - tw) * 0.5f, y + (h - 8) * 0.5f, label, HILITE);
    else text(x + (w - tw) * 0.5f, y + (h - 8) * 0.5f, label, WHITE);
    add_btn(x, y, w, h, id);
}

static void clip_copy(char *out, size_t cap, const char *s, int max_chars) {
    const int n = (int)SDL_strlen(s);
    if (n <= max_chars) { SDL_strlcpy(out, s, cap); return; }
    SDL_snprintf(out, cap, "%.*s..", max_chars - 2, s);
}

static void draw_panel(void) {
    g_btns = 0;
    const float x = g_hud_w - PANEL_W, w = PANEL_W - 12, l = x + 6;
    acr_hud_rect(x, 0, PANEL_W, 480, 0x16, 0x19, 0x1e, 255, 1);
    acr_hud_line(x, 0, x, 480, 0x6a, 0x66, 0x5e, 255);
    char line[96], c[64];
    float y = 8;
    text(l, y, "ACR MISSION BUILDER", GOLD);
    y += 16;
    /* map */
    text(l, y, "MAP", DIM);
    y += 11;
    button_box(l, y, 18, 16, "<", 0, B_MAP_PREV);
    button_box(l + w - 18, y, 18, 16, ">", 0, B_MAP_NEXT);
    clip_copy(c, sizeof c, g_map_cur >= 0 ? g_maps[g_map_cur].label : "NO MAPS IN THE IMPORT", (int)((w - 44) / 8));
    text(l + 22, y + 4, c, WHITE);
    y += 22;
    /* tools */
    const float tw = (w - 8) / 3.0f;
    button_box(l, y, tw, 16, "UNIT", g_tool == TOOL_PLACE, B_TOOL_PLACE);
    button_box(l + tw + 4, y, tw, 16, "START", g_tool == TOOL_START, B_TOOL_START);
    button_box(l + 2 * (tw + 4), y, tw, 16, "PICK", g_tool == TOOL_SELECT, B_TOOL_SELECT);
    y += 22;
    /* the unit list */
    SDL_snprintf(line, sizeof line, "UNITS %d/%d", M.units, MAX_UNITS);
    text(l, y, line, DIM);
    button_box(l + w - 40, y - 2, 18, 12, "^", 0, B_LIST_UP);
    button_box(l + w - 18, y - 2, 18, 12, "v", 0, B_LIST_DN);
    y += 12;
    const float ly = y;
    acr_hud_rect(l, y, w, LIST_ROWS * 12 + 4, 0x0e, 0x10, 0x13, 255, 1);
    for (int k = 0; k < LIST_ROWS; ++k) {
        const int i = g_row_top + k;
        if (i >= g_row_count) break;
        const acr_gen1_roster_row *r = &acr_gen1_roster_rows[g_rows[i]];
        const float ry = ly + 2 + 12.0f * (float)k;
        if (i == g_row_cur) acr_hud_rect(l + 1, ry - 1, w - 2, 11, 0x8a, 0x24, 0x1c, 255, 1);
        SDL_snprintf(line, sizeof line, "%s %d:%d %s", disc_of(r->map), r->map, r->type, r->name);
        clip_copy(c, sizeof c, line, (int)((w - 6) / 8));
        if (r->weapon == ACR_GEN1_OWPN_NONE) text(l + 3, ry, c, DIM);
        else if (i == g_row_cur) text(l + 3, ry, c, HILITE);
        else text(l + 3, ry, c, WHITE);
        add_btn(l, ry - 1, w, 12, B_ROW0 + k);
    }
    y = ly + LIST_ROWS * 12 + 10;
    /* the picked one */
    if (g_sel >= 0 && g_sel < M.units) {
        const acr_gen1_roster_row *r = row_of(M.u[g_sel].map, M.u[g_sel].type);
        SDL_snprintf(line, sizeof line, "%d: %s", g_sel + 1, r ? r->name : "?");
        clip_copy(c, sizeof c, line, (int)(w / 8));
        text(l, y, c, GOLD);
        button_box(l + w - 56, y + 10, 56, 14, "DELETE", 0, B_DELETE);
        SDL_snprintf(line, sizeof line, "FACING %d", (M.u[g_sel].yaw & 4095) * 360 / 4096);
        text(l, y + 13, line, DIM);
    } else if (g_sel == -2) {
        text(l, y, "YOUR START", GOLD);
        SDL_snprintf(line, sizeof line, "FACING %d", (M.start[3] & 4095) * 360 / 4096);
        text(l, y + 13, line, DIM);
    } else text(l, y, "NOTHING PICKED", DIM);
    y += 30;
    /* mission */
    text(l, y, "NAME", DIM);
    y += 11;
    acr_hud_rect(l, y, w, 14, 0x0e, 0x10, 0x13, 255, 1);
    acr_hud_rect(l, y, w, 14, g_edit == EDIT_NAME ? 0xff : 0x6a, g_edit == EDIT_NAME ? 0xd0 : 0x66, g_edit == EDIT_NAME ? 0x60 : 0x5e, 255, 0);
    SDL_snprintf(line, sizeof line, "%s%s", M.name, g_edit == EDIT_NAME && (SDL_GetTicks() / 400) % 2 ? "_" : "");
    clip_copy(c, sizeof c, line, (int)((w - 6) / 8));
    text(l + 3, y + 3, c, WHITE);
    add_btn(l, y, w, 14, B_NAME);
    y += 18;
    text(l, y, "BRIEFING", DIM);
    y += 11;
    acr_hud_rect(l, y, w, 34, 0x0e, 0x10, 0x13, 255, 1);
    acr_hud_rect(l, y, w, 34, g_edit == EDIT_BRIEF ? 0xff : 0x6a, g_edit == EDIT_BRIEF ? 0xd0 : 0x66, g_edit == EDIT_BRIEF ? 0x60 : 0x5e, 255, 0);
    {
        char b[BRIEF_MAX + 2], wr[BRIEF_MAX * 2];
        SDL_snprintf(b, sizeof b, "%s%s", M.brief[0] || g_edit == EDIT_BRIEF ? M.brief : "(CLICK TO WRITE)", g_edit == EDIT_BRIEF && (SDL_GetTicks() / 400) % 2 ? "_" : "");
        wrap(b, wr, sizeof wr, (int)((w - 6) / 8));
        /* the last 3 lines */
        const char *lines[64];
        int nl = 0;
        lines[nl++] = wr;
        for (char *q = wr; *q && nl < 64; ++q) if (*q == '\n') { *q = 0; lines[nl++] = q + 1; }
        for (int k = nl > 3 ? nl - 3 : 0, row = 0; k < nl; ++k, ++row) text(l + 3, y + 3 + 10.0f * (float)row, lines[k], M.brief[0] ? 0xe4 : 0x8f, M.brief[0] ? 0xe0 : 0x8a, M.brief[0] ? 0xd4 : 0x80);
    }
    add_btn(l, y, w, 34, B_BRIEF);
    y += 40;
    if (M.time_s) SDL_snprintf(line, sizeof line, "TIME %d:%02d", M.time_s / 60, M.time_s % 60);
    else SDL_snprintf(line, sizeof line, "TIME NONE");
    text(l, y + 3, line, WHITE);
    button_box(l + w - 40, y, 18, 14, "-", 0, B_TIME_DN);
    button_box(l + w - 18, y, 18, 14, "+", 0, B_TIME_UP);
    y += 18;
    SDL_snprintf(line, sizeof line, "REWARD %d C", M.reward);
    text(l, y + 3, line, WHITE);
    button_box(l + w - 40, y, 18, 14, "-", 0, B_PAY_DN);
    button_box(l + w - 18, y, 18, 14, "+", 0, B_PAY_UP);
    y += 18;
    text(l, y + 3, "WIN: DESTROY ALL", DIM);
    y += 18;
    const float bw = (w - 8) / 3.0f;
    button_box(l, y, bw, 18, "NEW", 0, B_NEW);
    button_box(l + bw + 4, y, bw, 18, "OPEN", 0, B_OPEN);
    button_box(l + 2 * (bw + 4), y, bw, 18, M.dirty ? "SAVE*" : "SAVE", M.dirty, B_SAVE);
    y += 24;
    clip_copy(c, sizeof c, M.file[0] ? M.file : "(NOT SAVED YET)", (int)(w / 8));
    text(l, y, c, DIM);
}

static void draw_marker(float sx, float sy, float yaw, int kind, int sel, int num) {
    /* kind 0 enemy unit, 1 still unit, 2 your start */
    const uint8_t r = kind == 2 ? 0x8c : kind == 1 ? 0x9a : 0xff, g = kind == 2 ? 0xe0 : kind == 1 ? 0x9a : 0x5a, b = kind == 2 ? 0x9a : kind == 1 ? 0x9a : 0x4e;
    const float rad = kind == 2 ? 9.0f : 7.0f;
    /* a dark disc under it so it reads on any ground, then the ring */
    acr_hud_rect(sx - rad * 0.7f, sy - rad * 0.7f, rad * 1.4f, rad * 1.4f, 0, 0, 0, 170, 1);
    for (int ring = 0; ring < 2; ++ring) {
        const float rr = rad - (float)ring;
        float px = sx + rr, py = sy;
        for (int k = 1; k <= 20; ++k) {
            const float a = (float)k * 6.2831853f / 20.0f, qx = sx + SDL_cosf(a) * rr, qy = sy + SDL_sinf(a) * rr;
            acr_hud_line(px, py, qx, qy, r, g, b, 255);
            px = qx; py = qy;
        }
    }
    /* facing: engine yaw 0 = +z; the view has +z up and +x to the right */
    const float dx = SDL_sinf(yaw), dy = -SDL_cosf(yaw);
    acr_hud_line_add(sx, sy, sx + dx * rad * 2.2f, sy + dy * rad * 2.2f, r, g, b, 1.5f);
    if (sel) acr_hud_rect(sx - rad - 3, sy - rad - 3, rad * 2 + 6, rad * 2 + 6, GOLD, 255, 0);
    char t[8];
    if (kind == 2) SDL_strlcpy(t, "START", sizeof t);
    else SDL_snprintf(t, sizeof t, "%d", num);
    acr_hud_text(sx + rad + 3, sy - rad - 5, t, 0, 0, 0);
    acr_hud_text(sx + rad + 2, sy - rad - 6, t, r, g, b);
}

static void draw(void) {
    acr_render_begin(g_pw, g_ph, 10, 12, 16);
    const float s = (float)g_ph / 480.0f;
    g_hud_w = (float)g_pw / s;
    g_vx = 0; g_vy = 0; g_vw = (int)((g_hud_w - PANEL_W) * s); g_vh = g_ph;
    if (g_stage_ok && g_vw > 8) {
        const float eye[3] = { g_cam[0], g_cam[1] + g_dist, g_cam[2] };
        /* straight down, +z to the top of the view, +x to the right */
        const float fwd[3] = { 0.0f, -1.0f, 0.0001f }, up[3] = { 0.0f, 0.0f, 1.0f };
        acr_mat_perspective(g_proj, 40.0f * 3.14159265f / 180.0f, (float)g_vw / (float)g_vh, 50.0f, g_dist + 60000.0f);
        acr_mat_look(g_view, eye, fwd, up);
        for (int k = 0; k < 4; ++k) g_view[4 * k] = -g_view[4 * k];   /* as the game's view */
        float pv[16];
        mat_mul(pv, g_proj, g_view);
        mat_inv(g_inv, pv);
        acr_fog fog = { 200000.0f, 300000.0f, 10, 12, 16 };
        acr_render_view3d(g_vx, g_vy, g_vw, g_vh, g_proj, g_view, &fog);
        demo_stage_draw(&g_stage, 0);
        demo_stage_draw(&g_stage, 1);
    }
    acr_render_hud(0, 0, g_pw, g_ph);
    if (g_stage_ok) {
        /* the mission area (box 2: outside it is "Out of area") */
        if (g_stage.own_bounds >= 2) {
            const acr_gen1_stage_bound *bb = &g_stage.own_bound[1];
            const float cy = g_cam[1];
            const float cs[4][3] = { { (float)bb->lo[0], cy, (float)bb->lo[2] }, { (float)bb->hi[0], cy, (float)bb->lo[2] },
                                     { (float)bb->hi[0], cy, (float)bb->hi[2] }, { (float)bb->lo[0], cy, (float)bb->hi[2] } };
            for (int k = 0; k < 4; ++k) {
                float ax, ay, bx, by;
                if (to_hud(cs[k], &ax, &ay) && to_hud(cs[(k + 1) & 3], &bx, &by)) acr_hud_line(ax, ay, bx, by, 0xff, 0xb0, 0x40, 200);
            }
        }
        for (int i = 0; i < M.units; ++i) {
            const placed *u = &M.u[i];
            const float w[3] = { (float)u->x, (float)-u->y, (float)u->z };
            float sx, sy;
            if (!to_hud(w, &sx, &sy)) continue;
            const acr_gen1_roster_row *r = row_of(u->map, u->type);
            draw_marker(sx, sy, (float)u->yaw * 6.2831853f / 4096.0f, r && r->weapon == ACR_GEN1_OWPN_NONE ? 1 : 0, g_sel == i, i + 1);
        }
        if (M.start_on) {
            const float w[3] = { (float)M.start[0], (float)-M.start[1], (float)M.start[2] };
            float sx, sy;
            if (to_hud(w, &sx, &sy)) draw_marker(sx, sy, (float)M.start[3] * 6.2831853f / 4096.0f, 2, g_sel == -2, 0);
        }
        /* the spot under the mouse */
        int32_t at[3];
        if (g_mx < g_hud_w - PANEL_W && pick_ground(g_mx, g_my, at)) {
            char t[64];
            SDL_snprintf(t, sizeof t, "X %d  Z %d  FLOOR %d", (int)at[0], (int)at[2], (int)-at[1]);
            acr_hud_text(8, 8, t, DIM);
        }
    } else {
        acr_hud_text(20, 200, "NO MAP: THE BUILDER NEEDS THE GAME'S DISC IMPORT", BAD);
        acr_hud_text(20, 214, "(THE \"import\" FOLDER NEXT TO THE GAME)", DIM);
    }
    /* hints and the message line */
    acr_hud_rect(0, 452, g_hud_w - PANEL_W, 28, 0x16, 0x19, 0x1e, 230, 1);
    acr_hud_text(8, 456, "L: PLACE/DRAG  R: PAN  WHEEL: ZOOM  Q/E: TURN  DEL", DIM);
    if (g_status[0] && SDL_GetTicks() - g_status_ms < 8000) acr_hud_text(8, 468, g_status, GOOD);
    draw_panel();
}

/* ---- input ---- */

static void press_button(int id) {
    g_edit = EDIT_NONE;
    if (id >= B_ROW0 && id < B_ROW0 + LIST_ROWS) {
        const int i = g_row_top + (id - B_ROW0);
        if (i < g_row_count) { g_row_cur = i; g_tool = TOOL_PLACE; }
        return;
    }
    switch (id) {
    case B_MAP_PREV:
    case B_MAP_NEXT:
        if (!g_map_count) break;
        if (M.units && M.dirty) { say("MAP CHANGED: UNITS KEPT AT THEIR SPOTS, CHECK THEM"); }
        load_map((g_map_cur + (id == B_MAP_NEXT ? 1 : g_map_count - 1)) % g_map_count);
        M.dirty = 1;
        break;
    case B_TOOL_PLACE: g_tool = TOOL_PLACE; break;
    case B_TOOL_START: g_tool = TOOL_START; break;
    case B_TOOL_SELECT: g_tool = TOOL_SELECT; break;
    case B_LIST_UP: g_row_top = SDL_max(0, g_row_top - LIST_ROWS); break;
    case B_LIST_DN: if (g_row_top + LIST_ROWS < g_row_count) g_row_top += LIST_ROWS; break;
    case B_NAME: g_edit = EDIT_NAME; break;
    case B_BRIEF: g_edit = EDIT_BRIEF; break;
    case B_TIME_DN: M.time_s = M.time_s <= 60 ? 0 : M.time_s - 30; M.dirty = 1; break;
    case B_TIME_UP: M.time_s = M.time_s == 0 ? 60 : SDL_min(M.time_s + 30, 30 * 60); M.dirty = 1; break;
    case B_PAY_DN: M.reward = SDL_max(0, M.reward - 1000); M.dirty = 1; break;
    case B_PAY_UP: M.reward = SDL_min(500000, M.reward + 1000); M.dirty = 1; break;
    case B_SAVE: save_mission(); break;
    case B_NEW: new_mission(); say("NEW MISSION"); break;
    case B_OPEN: open_next(); break;
    case B_DELETE: delete_sel(); break;
    }
}

static void mouse_down(int button, float hx, float hy) {
    g_mx = hx; g_my = hy;
    if (hx >= g_hud_w - PANEL_W) {
        if (button == SDL_BUTTON_LEFT) {
            const int id = btn_at(hx, hy);
            if (id) press_button(id);
            else g_edit = EDIT_NONE;
        }
        return;
    }
    g_edit = EDIT_NONE;
    if (button != SDL_BUTTON_LEFT) { g_pan = 1; return; }
    const int hit = unit_at(hx, hy);
    if (hit != -1) { g_sel = hit; g_drag = 1; return; }
    int32_t at[3];
    if (!pick_ground(hx, hy, at)) return;
    if (g_tool == TOOL_PLACE) place_unit(at);
    else if (g_tool == TOOL_START) {
        M.start[0] = at[0]; M.start[1] = at[1]; M.start[2] = at[2];
        M.start_on = 1;
        g_sel = -2;
        M.dirty = 1;
        say("YOUR START SET");
    } else g_sel = -1;
}

static void mouse_move(float hx, float hy, float dxp, float dyp) {
    g_mx = hx; g_my = hy;
    if (g_pan) {
        /* world units per pixel at the look point's level */
        const float per = 2.0f * g_dist * SDL_tanf(20.0f * 3.14159265f / 180.0f) / (float)g_vh;
        g_cam[0] -= dxp * per;
        g_cam[2] += dyp * per;
        return;
    }
    if (g_drag) {
        int32_t at[3];
        if (!pick_ground(hx, hy, at)) return;
        if (g_sel >= 0 && g_sel < M.units) {
            const acr_gen1_roster_row *r = row_of(M.u[g_sel].map, M.u[g_sel].type);
            M.u[g_sel].x = at[0]; M.u[g_sel].z = at[2];
            M.u[g_sel].y = at[1] - (r && r->cls == ACR_GEN1_OURS_FLYER ? 1200 : 0);
            M.dirty = 1;
        } else if (g_sel == -2) {
            M.start[0] = at[0]; M.start[1] = at[1]; M.start[2] = at[2];
            M.dirty = 1;
        }
    }
}

static void key_down(SDL_Keycode k, SDL_Keymod mod) {
    if (g_edit != EDIT_NONE) {
        char *buf = g_edit == EDIT_NAME ? M.name : M.brief;
        if (k == SDLK_BACKSPACE) { const size_t n = SDL_strlen(buf); if (n) buf[n - 1] = 0; M.dirty = 1; }
        else if (k == SDLK_RETURN || k == SDLK_ESCAPE || k == SDLK_TAB) g_edit = EDIT_NONE;
        return;
    }
    if ((mod & SDL_KMOD_CTRL) && k == SDLK_S) { save_mission(); return; }
    switch (k) {
    case SDLK_DELETE: case SDLK_BACKSPACE: delete_sel(); break;
    case SDLK_Q: turn_sel(-512); break;
    case SDLK_E: turn_sel(512); break;
    case SDLK_1: g_tool = TOOL_PLACE; break;
    case SDLK_2: g_tool = TOOL_START; break;
    case SDLK_3: g_tool = TOOL_SELECT; break;
    case SDLK_ESCAPE: g_sel = -1; break;
    case SDLK_PAGEUP: press_button(B_MAP_PREV); break;
    case SDLK_PAGEDOWN: press_button(B_MAP_NEXT); break;
    default: break;
    }
}

static void text_input(const char *t) {
    if (g_edit == EDIT_NONE) return;
    char *buf = g_edit == EDIT_NAME ? M.name : M.brief;
    const size_t cap = g_edit == EDIT_NAME ? sizeof M.name : sizeof M.brief;
    for (; *t; ++t) {
        char c = *t;
        if ((unsigned char)c < 32 || (unsigned char)c > 126 || c == '"' || c == '\\' || c == '@' || c == '%') continue;
        if (g_edit == EDIT_NAME && c >= 'a' && c <= 'z') c = (char)(c - 32);
        const size_t n = SDL_strlen(buf);
        if (n + 1 < cap) { buf[n] = c; buf[n + 1] = 0; M.dirty = 1; }
    }
}

static void pan_keys(float dt) {
    const bool *ks = SDL_GetKeyboardState(NULL);
    if (g_edit != EDIT_NONE) return;
    const float sp = g_dist * 0.8f * dt;
    if (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT]) g_cam[0] -= sp;
    if (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT]) g_cam[0] += sp;
    if (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP]) g_cam[2] += sp;
    if (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]) g_cam[2] -= sp;
}

/* Testing aid (no screen): ACR_BUILDER_SCRIPT="map 4;row 3;click 200 240;
 * tool start;click 100 300;name TEST RAID;save;shot /tmp/b.bmp". */
static void run_script(SDL_Window *w, const char *script) {
    char buf[4096];
    SDL_strlcpy(buf, script, sizeof buf);
    char *save_ctx = NULL;
    for (char *cmd = SDL_strtok_r(buf, ";", &save_ctx); cmd; cmd = SDL_strtok_r(NULL, ";", &save_ctx)) {
        while (*cmd == ' ') ++cmd;
        draw();   /* the matrices for clicks */
        if (!SDL_strncmp(cmd, "map ", 4)) { const int i = map_index(SDL_atoi(cmd + 4)); if (i >= 0) load_map(i); }
        else if (!SDL_strncmp(cmd, "unit ", 5)) {
            int mp = 0, ty = 0;
            if (acr_gen1_roster_parse_id(cmd + 5, &mp, &ty))
                for (int i = 0; i < g_row_count; ++i) {
                    const acr_gen1_roster_row *r = &acr_gen1_roster_rows[g_rows[i]];
                    if (r->map == mp && r->type == ty) { g_row_cur = i; g_row_top = i / LIST_ROWS * LIST_ROWS; }
                }
        }
        else if (!SDL_strncmp(cmd, "click ", 6)) {
            float x = 0, y = 0;
            SDL_sscanf(cmd + 6, "%f %f", &x, &y);
            mouse_down(SDL_BUTTON_LEFT, x, y);
            g_drag = g_pan = 0;
        }
        else if (!SDL_strncmp(cmd, "tool ", 5)) g_tool = !SDL_strcmp(cmd + 5, "start") ? TOOL_START : !SDL_strcmp(cmd + 5, "pick") ? TOOL_SELECT : TOOL_PLACE;
        else if (!SDL_strncmp(cmd, "name ", 5)) SDL_strlcpy(M.name, cmd + 5, sizeof M.name);
        else if (!SDL_strncmp(cmd, "brief ", 6)) SDL_strlcpy(M.brief, cmd + 6, sizeof M.brief);
        else if (!SDL_strncmp(cmd, "turn ", 5)) turn_sel(SDL_atoi(cmd + 5));
        else if (!SDL_strncmp(cmd, "zoom ", 5)) g_dist *= (float)SDL_atof(cmd + 5);
        else if (!SDL_strcmp(cmd, "save")) save_mission();
        else if (!SDL_strcmp(cmd, "open")) open_next();
        else if (!SDL_strcmp(cmd, "new")) new_mission();
        else if (!SDL_strncmp(cmd, "shot ", 5)) {
            draw();
            uint8_t *px = SDL_malloc((size_t)g_pw * (size_t)g_ph * 4);
            if (px) {
                acr_render_read(g_pw, g_ph, px);
                /* GL reads bottom row first */
                for (int y = 0; y < g_ph / 2; ++y)
                    for (int x = 0; x < g_pw * 4; ++x) {
                        uint8_t *a = px + (size_t)y * (size_t)g_pw * 4 + x, *b = px + (size_t)(g_ph - 1 - y) * (size_t)g_pw * 4 + x;
                        const uint8_t t = *a; *a = *b; *b = t;
                    }
                SDL_Surface *sf = SDL_CreateSurfaceFrom(g_pw, g_ph, SDL_PIXELFORMAT_RGBA32, px, g_pw * 4);
                if (sf) { SDL_SaveBMP(sf, cmd + 5); SDL_DestroySurface(sf); }
                SDL_free(px);
            }
            SDL_GL_SwapWindow(w);
        }
    }
}

static void *gl_proc(const char *name) {
    SDL_FunctionPointer f = SDL_GL_GetProcAddress(name);
    void *p;
    memcpy(&p, &f, sizeof p);
    return p;
}

int main(int argc, char **argv) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    char default_dir[1024];
    SDL_snprintf(default_dir, sizeof default_dir, "%simport", SDL_GetBasePath() ? SDL_GetBasePath() : "");
    g_import = default_dir;
    for (int i = 1; i < argc; ++i)
        if (argv[i][0] != '-') g_import = argv[i];
    /* the game's MY MISSIONS folder (missions.c load_user_missions) */
    char *pref = acr_pref_path();
    SDL_snprintf(g_missions_dir, sizeof g_missions_dir, "%smissions", pref ? pref : "");
    SDL_free(pref);
    SDL_CreateDirectory(g_missions_dir);

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    int ww = 1280, wh = 720;
    if (SDL_getenv("ACR_WINDOW")) SDL_sscanf(SDL_getenv("ACR_WINDOW"), "%dx%d", &ww, &wh);
    SDL_Window *win = SDL_CreateWindow("ACR Mission Builder", ww, wh, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    SDL_GLContext gl = win ? SDL_GL_CreateContext(win) : NULL;
    if (!gl || !acr_render_init(gl_proc)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ACR Mission Builder", "This PC's graphics driver does not offer OpenGL 2.1.", win);
        return 1;
    }
    SDL_GL_SetSwapInterval(1);
    find_maps();
    new_mission();
    if (!g_map_count) say("NO MISSION MAPS IN %s", g_import);
    else say("MISSIONS ARE SAVED IN %s", g_missions_dir);
    SDL_StartTextInput(win);

    const char *script = SDL_getenv("ACR_BUILDER_SCRIPT");
    if (script) {
        SDL_GetWindowSizeInPixels(win, &g_pw, &g_ph);
        run_script(win, script);
        return 0;
    }
    Uint64 last = SDL_GetTicks();
    for (int running = 1; running; ) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            const float s = 480.0f / (float)(g_ph ? g_ph : 480);
            float pd = 1.0f;   /* window points -> pixels */
            { int wpx, wpt, h_; SDL_GetWindowSizeInPixels(win, &wpx, &h_); SDL_GetWindowSize(win, &wpt, &h_); if (wpt > 0) pd = (float)wpx / (float)wpt; }
            switch (e.type) {
            case SDL_EVENT_QUIT: running = 0; break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN: mouse_down(e.button.button, e.button.x * pd * s, e.button.y * pd * s); break;
            case SDL_EVENT_MOUSE_BUTTON_UP: g_drag = 0; g_pan = 0; break;
            case SDL_EVENT_MOUSE_MOTION: mouse_move(e.motion.x * pd * s, e.motion.y * pd * s, e.motion.xrel * pd, e.motion.yrel * pd); break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (g_mx >= g_hud_w - PANEL_W) {
                    g_row_top = SDL_clamp(g_row_top - (int)e.wheel.y * 3, 0, SDL_max(0, g_row_count - LIST_ROWS));
                } else {
                    g_dist *= e.wheel.y > 0 ? 0.85f : 1.0f / 0.85f;
                    g_dist = SDL_clamp(g_dist, 1500.0f, 150000.0f);
                }
                break;
            case SDL_EVENT_KEY_DOWN: key_down(e.key.key, e.key.mod); break;
            case SDL_EVENT_TEXT_INPUT: text_input(e.text.text); break;
            default: break;
            }
        }
        const Uint64 now = SDL_GetTicks();
        pan_keys((float)(now - last) / 1000.0f);
        last = now;
        SDL_GetWindowSizeInPixels(win, &g_pw, &g_ph);
        char title[320];
        SDL_snprintf(title, sizeof title, "ACR Mission Builder - %s%s", M.name, M.dirty ? " *" : "");
        SDL_SetWindowTitle(win, title);
        draw();
        SDL_GL_SwapWindow(win);
    }
    if (g_stage_ok) demo_stage_free(&g_stage);
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
