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
#include "../../gen1/acr_gen1_gimmick.h"
#include "../../gen1/acr_gen1_mission.h"
#include "../../gen1/acr_gen1_missions.h"
#include "../../gen1/acr_gen1_roster.h"
#include "../../gen1/acr_gen1_stage.h"
#include "acr_kitbash.h"
#include "net_relay.h"
#include "../../gen1/acr_gen1_mspec.h"

#define WHITE 0xe4, 0xe0, 0xd4
#define DIM 0x8f, 0x8a, 0x80
#define HILITE 0xff, 0xec, 0xc8
#define BAD 0xff, 0x5a, 0x4e
#define GOOD 0x8c, 0xe0, 0x9a
#define GOLD 0xff, 0xd0, 0x60

#define PANEL_W 236.0f          /* the right-hand panel, HUD units (480 high) */
#define MAX_UNITS ACR_GEN1_CUSTOM_ADDS
#define MAX_MAPS 128
#define LIST_ROWS 10
#define BRIEF_MAX 240

/* ---- the mission being made ---- */

typedef struct placed {
    int map, type;              /* the roster's id, "map:type" */
    int32_t x, y, z;            /* engine world (MAP SIDE as on the discs), y down */
    int yaw;                    /* engine facing, 4096 a turn */
    int role;                   /* ROLE_*: what it is in the mission */
} placed;
/* A unit's part in the mission (written as allies / defend / targets / wave
 * lines naming its placement, 50 + its place in the file). */
enum { ROLE_ENEMY, ROLE_ALLY, ROLE_PROTECT, ROLE_TARGET, ROLE_WAVE1, ROLE_WAVE2, ROLE_WAVE3, ROLE_WAVE4,
       ROLE_HELD1, ROLE_HELD2, ROLE_HELD3, ROLE_HELD4, ROLE_COUNT };
static const char *const k_role_name[ROLE_COUNT] = { "ENEMY", "ALLY", "PROTECT", "TARGET", "WAVE 1", "WAVE 2", "WAVE 3", "WAVE 4",
                                                     "ON TRIG 1", "ON TRIG 2", "ON TRIG 3", "ON TRIG 4" };
/* Triggers (acr_gen1_custom.h ACR_GEN1_TRIG_*): when, then what. */
#define MAX_TRIGS ACR_GEN1_CUSTOM_TRIGGERS
enum { TW_AREA, TW_TIME, TW_CLEAR, TW_AFTER, TW_DESTROYED, TW_KEY, TW_COUNT };
enum { TD_SAY, TD_SPAWN, TD_WIN, TD_FAIL, TD_OPEN, TD_COUNT };
static const char *const k_when_name[TW_COUNT] = { "ENTER AREA", "TIME", "FIELD CLEAR", "AFTER", "DESTROYED", "KEY PICKED UP" };
static const char *const k_do_name[TD_COUNT] = { "SAY", "BRING IN", "WIN", "FAIL", "OPEN DOORS" };
/* key: TW_KEY's key (0-3); door: TD_OPEN's doors (0 every locked one, n the n-th lock) */
typedef struct trig_t { int when, act; int32_t box[4]; int secs, after, unit, key, door; char text[ACR_GEN1_CUSTOM_SAY]; } trig_t;
#define MAX_KEYS  ACR_GEN1_CUSTOM_KEYS
#define MAX_LOCKS ACR_GEN1_CUSTOM_LOCKS

typedef struct mission_t {
    int map;                    /* -1 none yet */
    placed u[MAX_UNITS];
    int units;
    int start_on;
    int32_t start[4];           /* engine x, y down, z, facing */
    char name[40];
    char brief[BRIEF_MAX];
    int time_s;                 /* 0 = no clock */
    int reward;
    int perims;                 /* `perimeter` boxes: x0, z0, x1, z1, top, bottom (engine, y down) */
    int32_t perim[ACR_GEN1_MISSION_PERIMS][6];
    int drop_in;                /* intro = "drop": you fall in from the sky onto your start */
    int trigs;
    trig_t trig[MAX_TRIGS];
    int keys;                   /* `key` lines: engine x, y down, z */
    int32_t key[MAX_KEYS][3];
    int locks;                  /* `lock`: door game areas locked at the start */
    int lock[MAX_LOCKS];
    char file[256];             /* the file it was opened from / saved as ("" = new) */
    int dirty;
} mission_t;
static mission_t M;

static int own_map(void) { return M.map == ACR_KITBASH_BUILDER_ID; }

/* ---- the program's state ---- */

static const char *g_import = "";
static char g_missions_dir[1100];
static char g_pref[1100];           /* the game's own folder (the builder's player id is kept there) */
static relay_req *g_share;          /* SHARE's upload while it runs */
static char g_share_code[16];       /* the code it got */
static char g_share_file[256];       /* ... for this file */
static int g_share_listed;           /* the upload running is PUBLISH (listed in the game's MISSION HUB) */
static int g_share_was_listed;       /* the code shown was published */
static struct { int id; char label[48]; } g_maps[MAX_MAPS];
static int g_map_count, g_map_cur = -1;
static int g_roster_ok[512];    /* roster rows whose map is in this import */
static int g_rows[512], g_row_count, g_row_cur, g_row_top;
static demo_stage g_stage;     /* the mission's map (your own map: stage ACR_KITBASH_BUILDER_ID) */
static int g_stage_ok;
static demo_stage g_src;       /* MAP mode: the disc map pieces are copied from */
static int g_src_ok, g_src_cur = -1;
enum { MODE_MISSION, MODE_MAP };
static int g_mode = MODE_MISSION;
static int g_view_src;          /* MAP mode: looking at the source map (1) or yours (0) */
static float g_saved_cam[2][4]; /* each view's camera: x, y, z, distance */
/* Your own map (docs/missions/BUILDER.md "Your own map"): pieces of disc
 * maps, each a kitbash `copy` (docs/maps/KITBASH.md). */
#define MAX_PIECES 48
typedef struct piece { int src; int32_t box[4]; int32_t to[2]; int turns, dy; int left_out[8], left_outs; } piece;
static piece g_pieces[MAX_PIECES];
static int g_piece_count;
static piece g_clip;            /* the copied section, ready to paste */
static int g_clip_on;
static int g_clip_grid = 2500;  /* its tiles' size: pastes snap to it */
static int g_sel_drag;          /* drawing the copy box on the source map */
static int32_t g_sel_a[3], g_sel_b[3];
static int g_area_drag;         /* drawing a perimeter box (AREA tool) */
enum { TOOL_PLACE, TOOL_START, TOOL_SELECT, TOOL_AREA, TOOL_TRIG, TOOL_DOOR };
static int g_tool = TOOL_PLACE;
static int g_sel = -1;          /* the picked unit, -1 none; -2 the start */
static int g_drag;              /* moving the picked one with the left button */
static int g_pan;               /* panning with the right button (2: turning the view, the middle button) */
/* The view (owner, 2026-12-11: "map builder is hard to navigate and see the
 * depth"): a plan (straight down, no perspective) or 3D (tilted, with
 * perspective), turned by g_yaw (0: +z up the screen) in both; floors
 * shaded by height (lower is darker) when g_shade. */
static int g_3d;
static float g_yaw, g_tilt = 0.85f;   /* radians; tilt: 3D's look down from level */
static int g_shade = 1;
static float g_cam[3];          /* the point looked at: engine x, world y up, z */
static float g_dist = 20000.0f; /* zoom: the view shows 2 x tan 20 degrees x this, top to bottom */
static float g_cut[2];          /* per view (yours/mission, disc map): the cut height (world y up), 0 = above everything; below 0 for levels under the ground */
static char g_status[160];
static Uint64 g_status_ms;
enum { EDIT_NONE, EDIT_NAME, EDIT_BRIEF, EDIT_SAY };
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
    const demo_stage *st = g_mode == MODE_MAP && g_view_src ? &g_src : &g_stage;
    const int ok = g_mode == MODE_MAP && g_view_src ? g_src_ok : g_mode == MODE_MAP ? g_stage_ok && own_map() : g_stage_ok;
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
    /* the view cut under a roof: the ray starts at the cut, so a click lands
     * on the floor drawn there, not on the roof above it (2026-12-10: units
     * put in map 2's halls stood on their roof, 1,250 up) */
    const float cut = g_cut[g_mode == MODE_MAP && g_view_src ? 1 : 0];
    if (cut != 0 && p[0][1] > cut && p[1][1] < cut) {
        const float f = (cut - p[0][1]) / (p[1][1] - p[0][1]);
        for (int i = 0; i < 3; ++i) p[0][i] += (p[1][i] - p[0][i]) * f;
    }
    /* collision axes: y down */
    const int32_t a[3] = { (int32_t)p[0][0], (int32_t)-p[0][1], (int32_t)p[0][2] };
    const int32_t b[3] = { (int32_t)p[1][0], (int32_t)-p[1][1], (int32_t)p[1][2] };
    int32_t t;
    if (ok && acr_gen1_stage_segment(&st->collision, a, b, &t)) {
        out[0] = a[0] + (int32_t)((int64_t)(b[0] - a[0]) * t / 1024);
        out[1] = a[1] + (int32_t)((int64_t)(b[1] - a[1]) * t / 1024);
        out[2] = a[2] + (int32_t)((int64_t)(b[2] - a[2]) * t / 1024);
        int32_t fy;
        if (acr_gen1_stage_floor(&st->collision, out[0], out[2], out[1] - 40, &fy)) out[1] = fy;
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

static void frame_stage(const demo_stage *st) {
    const acr_gen1_stage *c = &st->collision;
    float cx = ((float)c->lo[0] + (float)c->hi[0]) * 0.5f, cz = ((float)c->lo[2] + (float)c->hi[2]) * 0.5f;
    float ext = SDL_max((float)(c->hi[0] - c->lo[0]), (float)(c->hi[2] - c->lo[2])) * 0.5f;
    /* the mission area box (box 2) when the map has one: the playable part */
    if (st->own_bounds >= 2) {
        const acr_gen1_stage_bound *b = &st->own_bound[1];
        cx = ((float)b->lo[0] + (float)b->hi[0]) * 0.5f;
        cz = ((float)b->lo[2] + (float)b->hi[2]) * 0.5f;
        ext = SDL_max((float)(b->hi[0] - b->lo[0]), (float)(b->hi[2] - b->lo[2])) * 0.5f;
    }
    if (ext < 6000) ext = 6000;
    if (ext > 40000) ext = 40000;
    g_cam[0] = cx;
    g_cam[2] = cz;
    int32_t fy;
    g_cam[1] = acr_gen1_stage_floor(c, (int32_t)cx, (int32_t)cz, c->hi[1], &fy) ? (float)-fy : 0.0f;
    g_dist = ext * 2.6f;
    /* indoors (a ceiling over most of the middle): cut just under it */
    int found = 0;
    float roof = 0;
    for (int i = 0; i < 5; ++i) {
        const float a = (float)i * 1.5707963f, rr = i ? ext * 0.4f : 0.0f;
        int32_t cy, fy2;
        const int32_t x = (int32_t)(cx + SDL_sinf(a) * rr), z = (int32_t)(cz + SDL_cosf(a) * rr);
        if (!acr_gen1_stage_floor(c, x, z, c->hi[1], &fy2)) continue;
        if (acr_gen1_stage_ceiling(c, x, z, fy2 - 300, &cy)) { ++found; if (!roof || (float)-cy < roof) roof = (float)-cy; }
    }
    const int v = st == &g_src ? 1 : 0;
    g_cut[v] = found >= 3 ? roof - 100.0f : 0.0f;
    /* a roof over the player's start (map 2's halls: roof 1,250 over the
     * floor): cut under it, so what you see and click is the start's level */
    if (st->record0_ok) {
        int32_t fy, cy;
        if (acr_gen1_stage_floor(c, st->record0[0], st->record0[2], st->record0[1] - 200, &fy) &&
            acr_gen1_stage_ceiling(c, st->record0[0], st->record0[2], fy - 300, &cy) && (float)-cy - 100.0f > (float)-fy)
            g_cut[v] = (float)-cy - 100.0f;
    }
}

static acr_gen1_sections g_area_pts;   /* the mission map's event points (its area boxes) */
static void load_area_points(int map) {
    SDL_memset(&g_area_pts, 0, sizeof g_area_pts);
    if (map < 0 || map >= ACR_GEN1_OWN_MAP_FIRST) return;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/stages/%02d/sections.txt", g_import, map);
    char *t = SDL_LoadFile(path, NULL);
    if (t) acr_gen1_sections_parse(t, &g_area_pts);
    SDL_free(t);
}

/* 1 when a spot is outside the play area: your drawn areas if any, else
 * the map's own out-of-area boxes (in the game a fighter there loses at
 * once: "Out of area. Combat halted."). Heights are left to the game. */
static int outside_area(int32_t x, int32_t y, int32_t z) {
    if (M.perims) {
        for (int k = 0; k < M.perims; ++k)
            if (x >= M.perim[k][0] && x <= M.perim[k][2] && z >= M.perim[k][1] && z <= M.perim[k][3]) return 0;
        return 1;
    }
    if (!g_stage_ok) return 0;
    if (g_stage.collision.bounds && (acr_gen1_stage_area_bits(&g_stage.collision, x, y, z) & 7) == 1) return 1;
    /* the map's mission area boxes (sections.txt class 249 points): a
     * mission there fails "Out of area" past box 2 (acr_gen1_mspec.c) */
    int bits = 0, any = 0;
    for (int i = 0; i < ACR_GEN1_POINTS; ++i) {
        const acr_gen1_point *pt = &g_area_pts.point[i];
        if (!pt->used || pt->cls != ACR_GEN1_POINT_AREA || pt->b[6] > 7) continue;
        const int32_t p[3] = { x, y, z };
        int in = 1;
        any = 1;
        for (int a = 0; a < 3 && in; ++a) {
            const int16_t lo = (int16_t)(uint16_t)(pt->pos[a] + (int8_t)pt->b[a] * 256);
            const int16_t hi = (int16_t)(uint16_t)(pt->pos[a] + (int8_t)pt->b[a + 3] * 256);
            in = p[a] >= lo && p[a] <= hi;
        }
        if (in) bits |= 1 << pt->b[6];
    }
    return any && (bits & 7) == 1;
}

/* The map's doors (stages/NN/gimmicks.txt, as the game reads them). */
static acr_gen1_gimmicks g_gim;
static void load_doors(int map) {
    SDL_memset(&g_gim, 0, sizeof g_gim);
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/stages/%02d/gimmicks.txt", g_import, map);
    char *t = SDL_LoadFile(path, NULL);
    if (t) acr_gen1_gimmicks_parse(t, &g_gim);
    SDL_free(t);
}
/* The `lock` entry that covers door d (its own area or one it moves with), or -1. */
/* A door that moves (the map's lists also hold still pieces that only pass messages on). */
static int door_moves(int d) { return d >= 0 && d < g_gim.doors && g_gim.door[d].speed && g_gim.door[d].distance; }
static int lock_of(int d) {
    if (d < 0 || d >= g_gim.doors) return -1;
    for (int k = 0; k < M.locks; ++k) {
        if (M.lock[k] == g_gim.door[d].game_area) return k;
        const int o = acr_gen1_door_find(&g_gim, M.lock[k]);
        for (int j = 0; o >= 0 && j < g_gim.door[o].partners; ++j)
            if (g_gim.door[o].partner[j] == g_gim.door[d].area) return k;
    }
    return -1;
}

static void load_map_keep(int idx, int keep_start);
static void load_map(int idx) { load_map_keep(idx, 0); }
static void load_map_keep(int idx, int keep_start) {
    if (idx < 0 || idx >= g_map_count) return;
    if (g_stage_ok) demo_stage_free(&g_stage);
    g_map_cur = idx;
    M.map = g_maps[idx].id;
    g_stage_ok = demo_stage_load(g_import, M.map, &g_stage);
    load_area_points(M.map);
    load_doors(M.map);
    if (!keep_start) M.locks = 0;   /* another map's doors */
    if (!g_stage_ok) { say("MAP %d WOULD NOT LOAD: RE-IMPORT YOUR DISC", M.map); return; }
    frame_stage(&g_stage);
    if (!keep_start) M.start_on = 0;   /* another map's start means nothing here */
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
    g_piece_count = 0;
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


/* ---- your own map (MAP mode) ---- */


/* A piece's box once pasted (x0, z0, x1, z1): turned about its middle, the
 * middle moved to `to` (kitbash `copy`). */
static void piece_out_box(const piece *pc, float out[4]) {
    const float w = (float)(pc->box[2] - pc->box[0]), d = (float)(pc->box[3] - pc->box[1]);
    const float hw = (pc->turns & 1 ? d : w) * 0.5f, hd = (pc->turns & 1 ? w : d) * 0.5f;
    out[0] = (float)pc->to[0] - hw; out[1] = (float)pc->to[1] - hd;
    out[2] = (float)pc->to[0] + hw; out[3] = (float)pc->to[1] + hd;
}

/* The recipe lines, each after `prefix` ("kit_" in a mission file). */
static size_t kit_lines(char *buf, size_t cap, const char *prefix) {
    size_t n = 0;
#define KPUT(...) do { if (n < cap) n += (size_t)SDL_snprintf(buf + n, cap - n, __VA_ARGS__); } while (0)
    KPUT("%sname = \"", prefix);
    if (n < cap) put_escaped(buf, cap, &n, M.name[0] ? M.name : "Player map");
    KPUT("\"\n");
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    for (int i = 0; i < g_piece_count; ++i) {
        const piece *pc = &g_pieces[i];
        KPUT("%scopy = [%d, %d, %d, %d, %d, %d, %d, %d, %d", prefix, pc->src, (int)pc->box[0], (int)pc->box[1], (int)pc->box[2],
             (int)pc->box[3], (int)pc->to[0], (int)pc->to[1], pc->turns & 3, pc->dy);
        for (int k = 0; k < pc->left_outs; ++k) KPUT(", %d", pc->left_out[k]);
        KPUT("]\n");
        float b[4];
        piece_out_box(pc, b);
        if (b[0] < lo[0]) lo[0] = b[0];
        if (b[1] < lo[1]) lo[1] = b[1];
        if (b[2] > hi[0]) hi[0] = b[2];
        if (b[3] > hi[1]) hi[1] = b[3];
    }
    int32_t d[4] = { 0, 0, 0, 0 };
    if (M.start_on) for (int k = 0; k < 4; ++k) d[k] = M.start[k];
    else if (g_piece_count) { d[0] = g_pieces[0].to[0]; d[2] = g_pieces[0].to[1]; }
    KPUT("%sdrop = [%d, %d, %d, %d]\n", prefix, (int)d[0], (int)d[1], (int)d[2], (int)(d[3] & 4095));
    if (g_piece_count) KPUT("%sarea = [%d, %d, %d, %d]\n", prefix, (int)lo[0], (int)lo[1], (int)hi[0], (int)hi[1]);
#undef KPUT
    return n;
}

/* Builds your map into the builder's stage and shows it (camera kept).
 * 0 with the reason said when the recipe can't be built. */
static int rebuild_own_map(int reframe) {
    static int version;
    char text[16384];
    int n = SDL_snprintf(text, sizeof text, "id = %d\nversion = %d\n", ACR_KITBASH_BUILDER_ID, ++version);
    n += (int)kit_lines(text + n, sizeof text - (size_t)n, "");
    char stages[1200], err[256];
    SDL_snprintf(stages, sizeof stages, "%s/stages", g_import);
    const int got = acr_kitbash_build(text, (size_t)n, stages, err, sizeof err);
    if (got != 1) { say("MAP NOT BUILT: %s", got == -1 ? "A SOURCE MAP IS MISSING" : err); return 0; }
    if (g_stage_ok) demo_stage_free(&g_stage);
    M.map = ACR_KITBASH_BUILDER_ID;
    g_map_cur = -1;
    load_area_points(-1);
    g_stage_ok = demo_stage_load(g_import, M.map, &g_stage);
    if (!g_stage_ok) { say("YOUR MAP WOULD NOT LOAD"); return 0; }
    if (reframe) frame_stage(&g_stage);
    return 1;
}

static void load_source(int idx, int dir) {
    /* disc maps only (our own and players' are made of them) */
    if (g_map_count <= 0) return;
    if (dir == 0) dir = 1;
    for (int tries = 0; tries < g_map_count; ++tries) {
        idx = (idx % g_map_count + g_map_count) % g_map_count;
        if (g_maps[idx].id < ACR_GEN1_OWN_MAP_FIRST) break;
        idx += dir;
    }
    if (g_maps[idx].id >= ACR_GEN1_OWN_MAP_FIRST) return;
    if (g_src_ok) demo_stage_free(&g_src);
    g_src_cur = idx;
    g_src_ok = demo_stage_load(g_import, g_maps[idx].id, &g_src);
    if (!g_src_ok) { say("MAP %d WOULD NOT LOAD", g_maps[idx].id); return; }
    if (g_view_src) frame_stage(&g_src);
    else {   /* framed for when it is looked at */
        const float c0 = g_cam[0], c1 = g_cam[1], c2 = g_cam[2], d = g_dist;
        frame_stage(&g_src);
        g_saved_cam[1][0] = g_cam[0]; g_saved_cam[1][1] = g_cam[1]; g_saved_cam[1][2] = g_cam[2]; g_saved_cam[1][3] = g_dist;
        g_cam[0] = c0; g_cam[1] = c1; g_cam[2] = c2; g_dist = d;
    }
}

static void set_view(int src) {
    if (src == g_view_src) return;
    float *mine = g_saved_cam[g_view_src], *other = g_saved_cam[src];
    mine[0] = g_cam[0]; mine[1] = g_cam[1]; mine[2] = g_cam[2]; mine[3] = g_dist;
    g_view_src = src;
    if (other[3] > 0) { g_cam[0] = other[0]; g_cam[1] = other[1]; g_cam[2] = other[2]; g_dist = other[3]; }
    else if (src && g_src_ok) frame_stage(&g_src);
}

static void set_mode(int mode) {
    if (mode == g_mode) return;
    if (mode == MODE_MISSION) set_view(0);
    g_mode = mode;
    g_sel = -1;
    if (mode == MODE_MAP && !g_src_ok) load_source(g_map_cur >= 0 ? g_map_cur : 0, 1);
    if (mode == MODE_MAP && g_piece_count && !own_map()) rebuild_own_map(1);   /* back to your map */
    if (mode == MODE_MAP && !g_piece_count) set_view(1);
}

/* The source map's areas whose centre is in the drawn box: the clipboard.
 * The box becomes their outline; an area much bigger than the drawn box
 * (a whole-map ground) is left out by its model, unless a picked area
 * shares the model. */
static void take_selection(void) {
    const int32_t x0 = SDL_min(g_sel_a[0], g_sel_b[0]), x1 = SDL_max(g_sel_a[0], g_sel_b[0]);
    const int32_t z0 = SDL_min(g_sel_a[2], g_sel_b[2]), z1 = SDL_max(g_sel_a[2], g_sel_b[2]);
    if (!g_src_ok || x1 - x0 < 100 || z1 - z0 < 100) return;
    const acr_gen1_stage *c = &g_src.collision;
    piece pc;
    SDL_memset(&pc, 0, sizeof pc);
    pc.src = g_maps[g_src_cur].id;
    int32_t lo[2] = { INT32_MAX, INT32_MAX }, hi[2] = { INT32_MIN, INT32_MIN };
    int taken = 0, grid = 0;
    static uint8_t big_model[4096], small_model[4096];
    SDL_memset(big_model, 0, sizeof big_model);
    SDL_memset(small_model, 0, sizeof small_model);
    for (uint32_t i = 0; i < c->areas; ++i) {
        const acr_gen1_stage_area *a = &c->area[i];
        if (a->centre[0] < x0 || a->centre[0] > x1 || a->centre[2] < z0 || a->centre[2] > z1) continue;
        const int32_t w = a->hi[0] - a->lo[0], d = a->hi[2] - a->lo[2];
        const int m = a->model >= 0 && a->model < 4096 ? a->model : -1;
        if (w > (x1 - x0) * 2 && d > (z1 - z0) * 2) { if (m >= 0) big_model[m] = 1; continue; }
        if (m >= 0) small_model[m] = 1;
        lo[0] = SDL_min(lo[0], a->lo[0]); lo[1] = SDL_min(lo[1], a->lo[2]);
        hi[0] = SDL_max(hi[0], a->hi[0]); hi[1] = SDL_max(hi[1], a->hi[2]);
        const int g = (int)SDL_min(w, d);
        if (g >= 500 && (!grid || g < grid)) grid = g;
        ++taken;
    }
    if (!taken) { say("NO MAP TILES IN THAT BOX: DRAW IT OVER THE TILES' MIDDLES"); return; }
    for (int m = 0; m < 4096 && pc.left_outs < 8; ++m)
        if (big_model[m] && !small_model[m]) pc.left_out[pc.left_outs++] = m;
    /* the box: the taken tiles' outline */
    pc.box[0] = lo[0]; pc.box[1] = lo[1]; pc.box[2] = hi[0]; pc.box[3] = hi[1];
    g_clip = pc;
    g_clip_on = 1;
    g_clip_grid = grid ? (grid + 125) / 250 * 250 : 2500;
    say("COPIED %d TILES (%d x %d). R TURNS IT. CLICK ON YOUR MAP TO PASTE", taken, (int)(hi[0] - lo[0]), (int)(hi[1] - lo[1]));
    set_view(0);
}

/* Where the clipboard lands for a spot on your map: its corner snapped to
 * its tile grid, so pieces fit together like blocks. */
static void clip_target(const int32_t at[3], int32_t to[2]) {
    piece t = g_clip;
    t.to[0] = at[0]; t.to[1] = at[2];
    float b[4];
    piece_out_box(&t, b);
    const float g = (float)g_clip_grid;
    const float sx = SDL_floorf(b[0] / g + 0.5f) * g - b[0], sz = SDL_floorf(b[1] / g + 0.5f) * g - b[1];
    to[0] = (int32_t)((float)at[0] + sx);
    to[1] = (int32_t)((float)at[2] + sz);
}

static void paste_at(const int32_t at[3]) {
    if (!g_clip_on) { say("COPY A SECTION FROM A DISC MAP FIRST (SOURCE VIEW)"); return; }
    if (g_piece_count >= MAX_PIECES) { say("%d PIECES IS THE MOST", MAX_PIECES); return; }
    piece pc = g_clip;
    clip_target(at, pc.to);
    const int first = !g_piece_count;
    g_pieces[g_piece_count++] = pc;
    if (first) {   /* your start on the first piece (a disc map's start means nothing here) */
        M.start[0] = pc.to[0]; M.start[1] = 0; M.start[2] = pc.to[1]; M.start[3] = 0;
        M.start_on = 1;
    }
    if (!rebuild_own_map(first)) { --g_piece_count; if (g_piece_count) rebuild_own_map(0); return; }
    if (first) {   /* the start onto the floor that is there now */
        int32_t fy;
        if (acr_gen1_stage_floor(&g_stage.collision, M.start[0], M.start[2], -1500, &fy)) M.start[1] = fy;   /* the ground, not a roof */
    }
    M.dirty = 1;
    /* overlapping floors flicker in the game: say so */
    float nb[4];
    piece_out_box(&pc, nb);
    for (int i = 0; i + 1 < g_piece_count; ++i) {
        float ob[4];
        piece_out_box(&g_pieces[i], ob);
        const float ox = SDL_min(nb[2], ob[2]) - SDL_max(nb[0], ob[0]), oz = SDL_min(nb[3], ob[3]) - SDL_max(nb[1], ob[1]);
        if (ox > 100 && oz > 100) { say("PIECE %d OVERLAPS PIECE %d: FLOORS THERE WILL FLICKER (CTRL+Z TAKES IT OFF)", g_piece_count, i + 1); return; }
    }
    say("PIECE %d PASTED", g_piece_count);
}

static void undo_piece(void) {
    if (!g_piece_count) return;
    --g_piece_count;
    M.dirty = 1;
    if (g_piece_count) rebuild_own_map(0);
    else { if (g_stage_ok) demo_stage_free(&g_stage); g_stage_ok = 0; say("YOUR MAP IS EMPTY"); }
}

/* ---- undo / redo (Ctrl+Z, Ctrl+Y): every change to the mission or your
 * map is a step. The state is compared after each input; a change pushes
 * the state before it (drags count once, when let go). ---- */
#define HISTORY 64
typedef struct snap { mission_t m; piece pieces[MAX_PIECES]; int pieces_n; } snap;
static snap g_undo[HISTORY], g_redo[HISTORY], g_now;
static int g_undos, g_redos, g_history_on;
static void snap_take(snap *o) {
    SDL_memset(o, 0, sizeof *o);
    o->m = M;
    o->m.dirty = 0;
    SDL_memset(o->m.file, 0, sizeof o->m.file);   /* (the file name isn't an edit) */
    o->pieces_n = g_piece_count;
    SDL_memcpy(o->pieces, g_pieces, sizeof g_pieces[0] * (size_t)g_piece_count);
}
static void history_reset(void) { g_undos = g_redos = 0; snap_take(&g_now); g_history_on = 1; }
/* After each input: a change becomes an undo step. */
static void history_note(void) {
    if (!g_history_on) return;
    static snap cur;
    snap_take(&cur);
    if (!SDL_memcmp(&cur, &g_now, sizeof cur)) return;
    if (g_undos == HISTORY) { SDL_memmove(g_undo, g_undo + 1, sizeof g_undo[0] * (HISTORY - 1)); --g_undos; }
    g_undo[g_undos++] = g_now;
    g_now = cur;
    g_redos = 0;
}
static int rebuild_own_map(int reframe);
static void load_map_keep(int idx, int keep_start);
static int map_index(int id);
static void snap_put(const snap *o) {
    const int map_was = M.map, pieces_changed = o->pieces_n != g_piece_count ||
        SDL_memcmp(o->pieces, g_pieces, sizeof g_pieces[0] * (size_t)g_piece_count);
    char file[sizeof M.file];
    SDL_strlcpy(file, M.file, sizeof file);
    M = o->m;
    SDL_strlcpy(M.file, file, sizeof M.file);
    g_piece_count = o->pieces_n;
    SDL_memcpy(g_pieces, o->pieces, sizeof g_pieces[0] * (size_t)g_piece_count);
    if (M.map == ACR_KITBASH_BUILDER_ID) {
        if (pieces_changed || map_was != M.map) {
            if (g_piece_count) rebuild_own_map(0);
            else { if (g_stage_ok) demo_stage_free(&g_stage); g_stage_ok = 0; }
        }
    } else if (map_was != M.map && M.map >= 0) {
        load_map_keep(map_index(M.map), 1);
        M = o->m;   /* (loading may move the start) */
        SDL_strlcpy(M.file, file, sizeof M.file);
    }
    M.dirty = 1;
    g_sel = -1;
}
static void history_undo(void) {
    if (!g_undos) { say("NOTHING TO UNDO"); return; }
    if (g_redos < HISTORY) g_redo[g_redos++] = g_now;
    g_now = g_undo[--g_undos];
    snap_put(&g_now);
    say("UNDONE (%d MORE)", g_undos);
}
static void history_redo(void) {
    if (!g_redos) { say("NOTHING TO REDO"); return; }
    if (g_undos < HISTORY) g_undo[g_undos++] = g_now;
    g_now = g_redo[--g_redos];
    snap_put(&g_now);
    say("REDONE");
}

/* NEW / OPEN / closing with changes not saved: the first press warns, a
 * second within 4 s goes ahead. 1 = go ahead. */
static int sure_to_drop(const char *what) {
    static Uint64 warned;
    static const char *warned_for;
    if (!M.dirty || !M.units) return 1;
    if (warned_for == what && SDL_GetTicks() - warned < 4000) { warned_for = NULL; return 1; }
    warned = SDL_GetTicks();
    warned_for = what;
    say("NOT SAVED! PRESS %s AGAIN TO DROP YOUR CHANGES (OR SAVE FIRST)", what);
    return 0;
}

static size_t write_mission(char *buf, size_t cap) {
    size_t n = 0;
#define PUT(...) do { if (n < cap) n += (size_t)SDL_snprintf(buf + n, cap - n, __VA_ARGS__); } while (0)
    PUT("# Made with the ACR Mission Builder (docs/missions/BUILDER.md). Plays in MISSIONS > MY MISSIONS.\n");
    PUT("# Holds no disc data: the player needs the discs of its map and units in their own import.\n\n");
    PUT("name      = \"");
    if (n < cap) put_escaped(buf, cap, &n, M.name);
    PUT("\"\nrequester = \"Player\"\nmap       = %d\nlayout    = \"none\"\n", own_map() ? ACR_KITBASH_PLAYER_FIRST : M.map);
    PUT("reward    = %d\n", M.reward);
    if (M.time_s) PUT("time      = \"%d:%02d\"\n", M.time_s / 60, M.time_s % 60);
    int targets = 0;
    for (int i = 0; i < M.units; ++i) targets += M.u[i].role == ROLE_TARGET;
    PUT("win       = \"%s\"\n", targets ? "destroy targets" : "destroy all");
    if (M.drop_in) PUT("intro     = \"drop\"\n");
    if (M.start_on) PUT("start_at  = [%d, %d, %d, %d]\n", (int)M.start[0], (int)M.start[1], (int)M.start[2], M.start[3] & 4095);
    for (int k = 0; k < M.perims; ++k)
        PUT("perimeter = [%d, %d, %d, %d, %d, %d]\n", (int)M.perim[k][0], (int)M.perim[k][1], (int)M.perim[k][2], (int)M.perim[k][3],
            (int)M.perim[k][4], (int)M.perim[k][5]);
    if (own_map() && g_piece_count) {
        PUT("\n# Your own map: pieces of disc maps (kitbash recipe lines, docs/maps/KITBASH.md). The game builds\n"
            "# it from the player's own import; `map` above is only a place holder.\n");
        if (n < cap) n += kit_lines(buf + n, cap - n, "kit_");
    }
    PUT("\n# unit = [\"map:type\", x, y, z, facing]: x and facing as the import's objects.toml writes them\n");
    for (int i = 0; i < M.units; ++i) {
        const placed *u = &M.u[i];
        /* the file's x is the import's (-(engine x) with MAP SIDE as on the
         * discs), its facing the import's too (acr_gen1_stage.h ACR_FX / ACR_FYAW) */
        const int fx = -(int)u->x, ff = (4096 - (u->yaw & 4095)) & 4095;
        const acr_gen1_roster_row *r = row_of(u->map, u->type);
        PUT("unit = [\"%d:%d\", %d, %d, %d, %d]   # %d %s, %s\n", u->map, u->type, fx, (int)u->y, (int)u->z, ff,
            50 + i, r ? r->name : "?", k_role_name[u->role]);
    }
    /* their parts: each list names placements (50 + the unit's place above) */
    {
        static const struct { const char *key; int lo, hi; } k_lists[] = {
            { "allies", ROLE_ALLY, ROLE_PROTECT }, { "defend", ROLE_PROTECT, ROLE_PROTECT }, { "targets", ROLE_TARGET, ROLE_TARGET },
            { "wave", ROLE_WAVE1, ROLE_WAVE1 }, { "wave", ROLE_WAVE2, ROLE_WAVE2 }, { "wave", ROLE_WAVE3, ROLE_WAVE3 }, { "wave", ROLE_WAVE4, ROLE_WAVE4 },
        };
        int said = 0;
        for (size_t k = 0; k < sizeof k_lists / sizeof k_lists[0]; ++k) {
            int any = 0;
            for (int i = 0; i < M.units; ++i) {
                if (M.u[i].role < k_lists[k].lo || M.u[i].role > k_lists[k].hi) continue;
                if (!said++) PUT("\n# allies / defend (lost = mission failed) / targets / waves (each once the field is clear)\n");
                if (any++) PUT(", %d", 50 + i);
                else PUT("%s = [%d", k_lists[k].key, 50 + i);
            }
            if (any) PUT("]\n");
        }
        /* units held for a trigger */
        int any = 0;
        for (int i = 0; i < M.units; ++i)
            if (M.u[i].role >= ROLE_HELD1) { if (any++) PUT(", %d", 50 + i); else PUT("later = [%d", 50 + i); }
        if (any) PUT("]\n");
    }
    /* keys to pick up, doors locked at the start */
    if (M.keys || M.locks) PUT("\n# keys (fly into one to pick it up) and doors locked at the start (door areas)\n");
    for (int k = 0; k < M.keys; ++k) PUT("key = [%d, %d, %d]\n", (int)M.key[k][0], (int)M.key[k][1], (int)M.key[k][2]);
    for (int k = 0; k < M.locks; ++k) PUT(k ? ", %d" : "lock = [%d", M.lock[k]);
    if (M.locks) PUT("]\n");
    /* triggers: ["WHEN", a, b, c, d, "DO", ...] (acr_gen1_custom.h) */
    if (M.trigs) PUT("\n# triggers: [\"when\", a, b, c, d, \"do\", ...], each fires once\n");
    for (int t = 0; t < M.trigs; ++t) {
        const trig_t *g = &M.trig[t];
        static const char *const k_w[TW_COUNT] = { "area", "time", "clear", "after", "destroyed", "key" };
        int32_t v[4] = { 0, 0, 0, 0 };
        if (g->when == TW_AREA) SDL_memcpy(v, g->box, sizeof v);
        else if (g->when == TW_TIME) v[0] = g->secs;
        else if (g->when == TW_AFTER) { v[0] = g->secs; v[1] = g->after; }
        else if (g->when == TW_DESTROYED) v[0] = 50 + g->unit;
        else if (g->when == TW_KEY) v[0] = g->key + 1;
        PUT("trigger = [\"%s\", %d, %d, %d, %d, ", k_w[g->when], (int)v[0], (int)v[1], (int)v[2], (int)v[3]);
        if (g->act == TD_SAY) {
            PUT("\"say\", \"");
            if (n < cap) put_escaped(buf, cap, &n, g->text[0] ? g->text : "...");
            PUT("\"]\n");
        } else if (g->act == TD_SPAWN) {
            PUT("\"spawn\"");
            for (int i = 0; i < M.units; ++i) if (t < 4 && M.u[i].role == ROLE_HELD1 + t) PUT(", %d", 50 + i);
            PUT("]\n");
        } else if (g->act == TD_OPEN) {
            PUT("\"open\"");
            for (int k = 0; k < M.locks; ++k) if (!g->door || g->door == k + 1) PUT(", %d", M.lock[k]);
            PUT("]\n");
        } else PUT("\"%s\"]\n", g->act == TD_WIN ? "win" : "fail");
    }
    /* the briefing: the player's words, then the usual summary page */
    char theater[64];
    if (own_map()) SDL_strlcpy(theater, "Player-made map", sizeof theater);
    else SDL_snprintf(theater, sizeof theater, "%s map %d", disc_of(M.map), M.map);
    char text[BRIEF_MAX * 2], w[BRIEF_MAX * 2];
    SDL_strlcpy(text, M.brief[0] ? M.brief : targets ? "Destroy the targets." : "Destroy all enemy units.", sizeof text);
    wrap(text, w, sizeof w, 32);
    PUT("\npages = [\n  \"");
    if (n < cap) put_escaped(buf, cap, &n, w);
    int foes = 0, friends = 0, protect = 0;
    for (int i = 0; i < M.units; ++i) {
        foes += M.u[i].role == ROLE_ENEMY || M.u[i].role == ROLE_TARGET || M.u[i].role >= ROLE_WAVE1;
        friends += M.u[i].role == ROLE_ALLY || M.u[i].role == ROLE_PROTECT;
        protect += M.u[i].role == ROLE_PROTECT;
    }
    PUT("\",\n  \"Theater of operations: \\n  %s\\nEnemy forces:\\n  Units x%d\\n", theater, foes);
    if (friends) PUT("Friendly forces:\\n  Units x%d\\n", friends);
    PUT("Objective: %s\\n", targets ? "Destroy the targets" : "Destroy all");
    if (protect) PUT("  Protect: %d unit%s\\n", protect, protect > 1 ? "s" : "");
    if (M.time_s) PUT("Time limit: %d:%02d", M.time_s / 60, M.time_s % 60);
    else PUT("Time limit: none");
    PUT("\",\n]\n");
#undef PUT
    return n;
}

static void save_mission(void) {
    if (M.map < 0) { say("PICK A MAP FIRST"); return; }
    if (!M.units) { say("PUT AT LEAST ONE UNIT ON THE MAP"); return; }
    for (int t = 0; t < M.trigs; ++t) {
        int held = 0;
        for (int i = 0; i < M.units; ++i) held += t < 4 && M.u[i].role == ROLE_HELD1 + t;
        if (M.trig[t].act == TD_SPAWN && t >= 4) { say("NOT SAVED: ONLY TRIGGERS 1-4 CAN BRING IN UNITS (T%d)", t + 1); return; }
        if (M.trig[t].act == TD_SPAWN && !held) { say("NOT SAVED: T%d BRINGS IN NOBODY. MAKE SOME UNITS \"ON TRIG %d\"", t + 1, t + 1); return; }
        if (M.trig[t].when == TW_AFTER && (M.trig[t].after < 1 || M.trig[t].after > t)) { say("NOT SAVED: T%d MUST COME AFTER AN EARLIER TRIGGER", t + 1); return; }
        if (M.trig[t].when == TW_DESTROYED && M.trig[t].unit >= M.units) { say("NOT SAVED: T%d WAITS FOR A UNIT THAT ISN'T THERE", t + 1); return; }
        if (M.trig[t].when == TW_KEY && M.trig[t].key >= M.keys) { say("NOT SAVED: T%d WAITS FOR KEY %d, WHICH ISN'T THERE", t + 1, M.trig[t].key + 1); return; }
        if (M.trig[t].act == TD_OPEN && (!M.locks || M.trig[t].door > M.locks)) { say("NOT SAVED: T%d OPENS NO LOCKED DOOR. LOCK ONE (DOOR TOOL)", t + 1); return; }
    }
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
    /* written whole beside it first, then put in its place: a crash or a full
     * disk while saving never leaves half a file (the old one stays) */
    char tmp[1420];
    SDL_snprintf(tmp, sizeof tmp, "%s.saving", path);
    if (!SDL_SaveFile(tmp, buf, n)) { SDL_RemovePath(tmp); say("COULD NOT WRITE %s (DISK FULL?)", M.file); return; }
    if (!SDL_RenamePath(tmp, path)) {
        if (!SDL_SaveFile(path, buf, n)) { say("COULD NOT WRITE %s", M.file); return; }
        SDL_RemovePath(tmp);
    }
    M.dirty = 0;
    int out = 0;
    for (int i = 0; i < M.units; ++i) out += M.u[i].role <= ROLE_PROTECT && outside_area(M.u[i].x, M.u[i].y, M.u[i].z);
    if (M.start_on && outside_area(M.start[0], M.start[1], M.start[2]))
        say("SAVED %s, BUT YOUR START IS OUT OF THE PLAY AREA: YOU WOULD LOSE AT ONCE", M.file);
    else if (out) say("SAVED %s. %d UNIT%s OUTSIDE THE PLAY AREA (MARKED OUT!)", M.file, out, out > 1 ? "S" : "");
    else say("SAVED %s: IN THE GAME, MISSIONS > MY MISSIONS", M.file);
}

/* SHARE (mission builder stage 4, docs/missions/SHARING.md): the saved
 * file goes to the relay, which answers with a code anyone types in the
 * game (MISSIONS > MY MISSIONS > X). The same file shared again keeps its
 * code. Only the file goes: names, positions, map recipes; no disc data. */
static void share_player(char out[17]) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%sbuilder-player.txt", g_pref);
    size_t n = 0;
    char *t = SDL_LoadFile(path, &n);
    out[0] = 0;
    if (t && n >= 16) SDL_strlcpy(out, t, 17);
    SDL_free(t);
    for (int i = 0; i < 16; ++i)
        if (!SDL_isxdigit((unsigned char)out[i])) { out[0] = 0; break; }
    if (out[0]) return;
    SDL_snprintf(out, 17, "%08x%08x", (unsigned)SDL_rand_bits(), (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicksNS()));
    SDL_SaveFile(path, out, 16);
}
/* PUBLISH (2026-12-17): the same upload with `listed = 1`, so the mission is
 * also listed in the game's MISSION HUB (MY MISSIONS > X) for anyone to
 * browse, rate and get. SHARE again takes it off the hub (the code stays). */
static void share_upload(int listed);
static void share_mission(void) { share_upload(0); }
static void publish_mission(void) { share_upload(1); }
static void share_upload(int listed) {
    if (g_share) { say("STILL SHARING..."); return; }
    if (M.dirty || !M.file[0]) save_mission();
    if (M.dirty || !M.file[0]) return;   /* (save said why) */
    if (!relay_url()[0]) { say("THIS BUILD HAS NO SHARING SERVER"); return; }
    char path[1400];
    SDL_snprintf(path, sizeof path, "%s/%s", g_missions_dir, M.file);
    size_t len = 0;
    char *t = SDL_LoadFile(path, &len);
    if (!t) { say("COULD NOT READ %s", M.file); return; }
    char player[17];
    share_player(player);
    static char body[ACR_GEN1_CUSTOM_SHARE_MAX + 128];
    const size_t n = acr_gen1_custom_share_write_listed(player, M.file, t, len, listed, body, sizeof body);
    SDL_free(t);
    if (!n) { say("TOO BIG TO SHARE (32 KB AT MOST)"); return; }
    g_share = relay_start("POST", "/v1/missions", body, NULL);
    g_share_code[0] = 0;
    g_share_listed = listed;
    say(g_share ? (listed ? "PUBLISHING %s..." : "SHARING %s...") : "COULD NOT START THE CONNECTION", M.file);
}
/* Each frame: the relay's answer. */
static void share_poll(void) {
    int status;
    const char *body;
    if (!g_share || !relay_done(g_share, &status, &body)) return;
    char code[16] = "", why[64] = "", again[4] = "";
    relay_value(body, "code", code, sizeof code);
    relay_value(body, "error", why, sizeof why);
    relay_value(body, "replaced", again, sizeof again);
    for (char *c = why; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
    if (status == 200 && code[0]) {
        SDL_strlcpy(g_share_code, code, sizeof g_share_code);
        SDL_SetClipboardText(code);
        SDL_strlcpy(g_share_file, M.file, sizeof g_share_file);
        g_share_was_listed = g_share_listed;
        if (g_share_listed) say("IN THE MISSION HUB. CODE %s COPIED%s", code, again[0] == '1' ? " (SAME AS BEFORE)" : "");
        else say("CODE %s COPIED%s. GAME: MY MISSIONS > X", code, again[0] == '1' ? " (SAME AS BEFORE)" : "");
    } else if (status == 0) say("COULD NOT REACH THE SHARING SERVER");
    else if (status == 429) say("TOO MANY UPLOADS TODAY. TRY TOMORROW");
    else if (status == 403 && SDL_strstr(why, "NAME NOT ALLOWED")) say("A WORD IN THE MISSION ISN'T ALLOWED: CHANGE ITS NAME OR TEXT");
    else if (status == 403) say("SHARING FROM THIS PC IS BLOCKED");
    else say("THE SERVER REFUSED IT (%d%s%s)", status, why[0] ? ": " : "", why);
    relay_free(g_share);
    g_share = NULL;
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
        /* its own map's pieces (kit_copy lines) */
        static piece found[MAX_PIECES];
        int found_n = 0;
        for (const char *q = t; q && *q; ) {
            while (*q == ' ' || *q == '\t') ++q;
            if (!SDL_strncmp(q, "kit_copy", 8) && found_n < MAX_PIECES) {
                const char *b = SDL_strchr(q, '[');
                const char *nl = SDL_strchr(q, '\n');
                if (b && (!nl || b < nl)) {
                    long v[18];
                    int nv = 0;
                    char *e = (char *)b + 1;
                    while (nv < 18) {
                        const long x = SDL_strtol(e, &e, 10);
                        v[nv++] = x;
                        while (*e == ' ') ++e;
                        if (*e != ',') break;
                        ++e;
                    }
                    if (nv >= 8) {
                        piece *pc = &found[found_n++];
                        SDL_memset(pc, 0, sizeof *pc);
                        pc->src = (int)v[0];
                        for (int k = 0; k < 4; ++k) pc->box[k] = (int32_t)v[1 + k];
                        pc->to[0] = (int32_t)v[5]; pc->to[1] = (int32_t)v[6];
                        pc->turns = (int)v[7] & 3;
                        pc->dy = nv > 8 ? (int)v[8] : 0;
                        for (int k = 9; k < nv && pc->left_outs < 8; ++k) pc->left_out[pc->left_outs++] = (int)v[k];
                    }
                }
            }
            q = SDL_strchr(q, '\n');
            if (q) ++q;
        }
        static acr_gen1_custom c;
        char err[200];
        acr_gen1_custom_user_clear();
        const int ok = acr_gen1_custom_user_add(names[i], t, len, err, sizeof err);
        SDL_free(t);
        if (!ok) continue;
        char id[ACR_GEN1_MISSION_ID];
        acr_gen1_custom_user_id(names[i], id);
        if (!acr_gen1_custom_find(id, &c)) continue;
        int editable = !c.squad && !c.acus && (map_index(c.map) >= 0 || found_n);
        for (int k = 0; k < c.adds && editable; ++k) editable = c.add[k].src == 2;
        if (!editable) continue;
        SDL_memset(&M, 0, sizeof M);
        SDL_strlcpy(M.name, c.name, sizeof M.name);
        SDL_strlcpy(M.file, names[i], sizeof M.file);
        M.reward = c.reward;
        M.time_s = (int)(c.time_ticks / ACR_GEN1_CUSTOM_TICKS_PER_S);
        M.start_on = c.start_on;
        M.perims = c.perims;
        SDL_memcpy(M.perim, c.perim, sizeof M.perim);
        for (int k = 0; k < 4; ++k) M.start[k] = c.start_at[k];
        for (int k = 0; k < c.adds && k < MAX_UNITS; ++k) {
            placed *u = &M.u[M.units++];
            u->map = c.add[k].umap;
            u->type = c.add[k].utype;
            u->x = -c.add[k].x;
            u->y = c.add[k].y;
            u->z = c.add[k].z;
            u->yaw = (4096 - (c.add[k].facing & 4095)) & 4095;
            const int bit = 50 + k;
            u->role = ROLE_ENEMY;
            for (int w = 0; w < c.waves && w < 4; ++w) if (acr_gen1_pset_has(&c.wave[w], bit)) u->role = ROLE_WAVE1 + w;
            if (acr_gen1_pset_has(&c.later, bit)) {   /* held for a trigger: the first spawn trigger naming it */
                u->role = ROLE_HELD1;
                for (int t = c.trigs - 1; t >= 0; --t)
                    for (int j = 0; j < c.trig[t].n; ++j)
                        if (c.trig[t].act == ACR_GEN1_TRIG_SPAWN && c.trig[t].list[j] == 50 + k && t < 4) u->role = ROLE_HELD1 + t;
            }
            if (acr_gen1_pset_has(&c.allies, bit)) u->role = ROLE_ALLY;
            if (acr_gen1_pset_has(&c.defend, bit)) u->role = ROLE_PROTECT;
            for (int t = 0; t < c.targets; ++t) if (c.target[t] == 50 + k && c.win == ACR_GEN1_CUSTOM_WIN_TARGETS) u->role = ROLE_TARGET;
        }
        M.drop_in = c.drop_intro;
        M.keys = SDL_min((int)c.keys, MAX_KEYS);
        for (int k = 0; k < M.keys; ++k) for (int i = 0; i < 3; ++i) M.key[k][i] = c.key[k][i];
        M.locks = SDL_min((int)c.locks, MAX_LOCKS);
        for (int k = 0; k < M.locks; ++k) M.lock[k] = c.lock[k];
        M.trigs = SDL_min((int)c.trigs, MAX_TRIGS);
        for (int t = 0; t < M.trigs; ++t) {
            trig_t *g = &M.trig[t];
            const int32_t *v = c.trig[t].v;
            g->when = c.trig[t].when;   /* (same order as TW_*) */
            g->act = c.trig[t].act == ACR_GEN1_TRIG_SAY ? TD_SAY : c.trig[t].act == ACR_GEN1_TRIG_SPAWN ? TD_SPAWN
                   : c.trig[t].act == ACR_GEN1_TRIG_WIN ? TD_WIN : c.trig[t].act == ACR_GEN1_TRIG_OPEN ? TD_OPEN : TD_FAIL;
            if (g->when == TW_KEY) g->key = SDL_max(0, (int)v[0] - 1);
            if (g->act == TD_OPEN && c.trig[t].n && c.trig[t].n < c.locks)   /* not every lock: the one it names */
                for (int k = 0; k < c.locks; ++k) if (c.lock[k] == c.trig[t].list[0]) g->door = k + 1;
            if (g->when == TW_AREA) SDL_memcpy(g->box, v, sizeof g->box);
            if (g->when == TW_TIME || g->when == TW_AFTER) g->secs = (int)v[0];
            if (g->when == TW_AFTER) g->after = (int)v[1];
            if (g->when == TW_DESTROYED) g->unit = SDL_max(0, (int)v[0] - 50);
            SDL_strlcpy(g->text, c.trig[t].say, sizeof g->text);
        }
        if (c.pages) {   /* the first page back as one line */
            SDL_strlcpy(M.brief, c.page[0], sizeof M.brief);
            for (char *q = M.brief; *q; ++q) if (*q == '\n') *q = ' ';
        }
        const int keep = M.start_on;
        g_piece_count = found_n;
        SDL_memcpy(g_pieces, found, sizeof found[0] * (size_t)found_n);
        if (found_n) rebuild_own_map(1);
        else load_map_keep(map_index(c.map), 1);
        M.start_on = keep || M.start_on;
        g_sel = -1;
        acr_gen1_custom_user_clear();
        SDL_free(names);
        history_reset();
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

/* Keys and doors (DOOR tool): the one under the mouse, -1 none. */
static int near_hud(const float w[3], float hx, float hy, float *bd) {
    float sx, sy;
    if (!to_hud(w, &sx, &sy)) return 0;
    const float d = (sx - hx) * (sx - hx) + (sy - hy) * (sy - hy);
    if (d >= *bd) return 0;
    *bd = d;
    return 1;
}
static int key_at(float hx, float hy) {
    int best = -1;
    float bd = 12.0f * 12.0f;
    for (int k = 0; k < M.keys; ++k) {
        const float w[3] = { (float)M.key[k][0], (float)-M.key[k][1], (float)M.key[k][2] };
        if (near_hud(w, hx, hy, &bd)) best = k;
    }
    return best;
}
static int door_at(float hx, float hy) {
    int best = -1;
    float bd = 12.0f * 12.0f;
    for (int d = 0; d < g_gim.doors; ++d) {
        const float w[3] = { (float)g_gim.door[d].centre[0], (float)-g_gim.door[d].centre[1], (float)g_gim.door[d].centre[2] };
        if (door_moves(d) && near_hud(w, hx, hy, &bd)) best = d;
    }
    return best;
}
static void toggle_lock(int d) {
    if (d < 0 || d >= g_gim.doors) return;
    const int k = lock_of(d);
    if (k >= 0) {
        for (int i = k; i + 1 < M.locks; ++i) M.lock[i] = M.lock[i + 1];
        --M.locks;
        for (int t = 0; t < M.trigs; ++t)   /* "open lock n" follows its lock */
            if (M.trig[t].act == TD_OPEN && M.trig[t].door > k + 1) --M.trig[t].door;
            else if (M.trig[t].act == TD_OPEN && M.trig[t].door == k + 1) M.trig[t].door = 0;
        say("DOOR UNLOCKED: IT OPENS AS THE MAP'S DOORS DO");
    } else {
        if (M.locks >= MAX_LOCKS) { say("%d LOCKED DOORS IS THE MOST", MAX_LOCKS); return; }
        M.lock[M.locks++] = g_gim.door[d].game_area;
        say(M.keys ? "DOOR LOCKED (LOCK %d). A \"KEY PICKED UP\" TRIGGER CAN OPEN IT" : "DOOR LOCKED (LOCK %d). NOW CLICK THE GROUND TO DROP A KEY", M.locks);
    }
    M.dirty = 1;
}
static void place_key(const int32_t at[3]) {
    if (M.keys >= MAX_KEYS) { say("%d KEYS IS THE MOST", MAX_KEYS); return; }
    const int k = M.keys++;
    for (int i = 0; i < 3; ++i) M.key[k][i] = at[i];
    g_sel = -30 - k;
    M.dirty = 1;
    /* the usual use: picking it up opens the locked doors */
    if (M.locks && M.trigs < MAX_TRIGS) {
        trig_t *g = &M.trig[M.trigs++];
        SDL_memset(g, 0, sizeof *g);
        g->when = TW_KEY;
        g->key = k;
        g->act = TD_OPEN;
        say("KEY %d PLACED. TRIGGER %d ADDED: WHEN IT IS PICKED UP, THE LOCKED DOORS OPEN", k + 1, M.trigs);
    } else say("KEY %d PLACED. LOCK A DOOR (CLICK IT) AND ADD A \"KEY PICKED UP\" TRIGGER", k + 1);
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

/* The picked unit's part: ENEMY, ALLY, PROTECT, TARGET, WAVE 1-4 in turn. */
static void cycle_role(int by) {
    if (g_sel < 0 || g_sel >= M.units) { say("PICK A UNIT FIRST"); return; }
    placed *u = &M.u[g_sel];
    u->role = (u->role + by + ROLE_COUNT) % ROLE_COUNT;
    M.dirty = 1;
    static const char *const k_says[ROLE_COUNT] = {
        "ENEMY: FIGHTS YOU; DESTROY ALL OF THEM", "ALLY: FIGHTS ON YOUR SIDE", "PROTECT: AN ALLY; IF IT IS DESTROYED THE MISSION FAILS",
        "TARGET: DESTROY THE TARGETS TO WIN (OTHERS NEEDN'T BE)", "WAVE 1: COMES IN ONCE THE FIELD IS CLEAR", "WAVE 2: COMES IN AFTER WAVE 1",
        "WAVE 3: COMES IN AFTER WAVE 2", "WAVE 4: COMES IN AFTER WAVE 3",
        "ON TRIG 1: WAITS UNSEEN UNTIL TRIGGER 1 BRINGS IT IN", "ON TRIG 2: WAITS FOR TRIGGER 2", "ON TRIG 3: WAITS FOR TRIGGER 3",
        "ON TRIG 4: WAITS FOR TRIGGER 4" };
    say("%d %s", g_sel + 1, k_says[u->role]);
}

static void delete_sel(void) {
    if (g_sel <= -30 && g_sel > -30 - M.keys) {   /* a key: later keys move up */
        const int k = -30 - g_sel;
        for (int i = k; i + 1 < M.keys; ++i) SDL_memcpy(M.key[i], M.key[i + 1], sizeof M.key[i]);
        --M.keys;
        for (int t = 0; t < M.trigs; ++t)
            if (M.trig[t].when == TW_KEY && M.trig[t].key > k) --M.trig[t].key;
        g_sel = -1;
        M.dirty = 1;
        return;
    }
    if (g_sel <= -40) { toggle_lock(-40 - g_sel); return; }
    if (g_sel <= -20 && -20 - g_sel < M.trigs) {   /* a trigger: the later ones move up */
        const int t = -20 - g_sel;
        for (int i = t; i + 1 < M.trigs; ++i) M.trig[i] = M.trig[i + 1];
        --M.trigs;
        for (int i = 0; i < M.trigs; ++i)
            if (M.trig[i].when == TW_AFTER && M.trig[i].after > t) --M.trig[i].after;
        for (int i = 0; i < M.units; ++i) {   /* units held for it wait for none now; later ones follow their trigger */
            if (t < 4 && M.u[i].role == ROLE_HELD1 + t) M.u[i].role = ROLE_ENEMY;
            else if (M.u[i].role > ROLE_HELD1 + t && M.u[i].role >= ROLE_HELD1) --M.u[i].role;
        }
        g_sel = -1;
        M.dirty = 1;
        return;
    }
    if (g_sel <= -10 && -10 - g_sel < M.perims) {
        for (int i = -10 - g_sel; i + 1 < M.perims; ++i) SDL_memcpy(M.perim[i], M.perim[i + 1], sizeof M.perim[i]);
        --M.perims;
        g_sel = -1;
        M.dirty = 1;
        return;
    }
    if (g_sel < 0 || g_sel >= M.units) return;
    for (int i = g_sel; i + 1 < M.units; ++i) M.u[i] = M.u[i + 1];
    --M.units;
    for (int t = 0; t < M.trigs; ++t)   /* "unit N is down" follows its unit */
        if (M.trig[t].when == TW_DESTROYED && M.trig[t].unit > g_sel) --M.trig[t].unit;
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
       B_TIME_DN, B_TIME_UP, B_PAY_DN, B_PAY_UP, B_SAVE, B_NEW, B_OPEN, B_DELETE, B_LIST_UP, B_LIST_DN,
       B_MODE_MISSION, B_MODE_MAP, B_SRC_PREV, B_SRC_NEXT, B_VIEW_SRC, B_VIEW_YOURS, B_CLIP_TURN, B_CLIP_DN, B_CLIP_UP,
       B_UNDO, B_CLEAR, B_TOOL_AREA, B_PTOP_DN, B_PTOP_UP, B_PLOW_DN, B_PLOW_UP, B_SHARE, B_PUBLISH, B_ROLE, B_DROP, B_REDO,
       B_TOOL_TRIG, B_TRIG_NEW, B_TW, B_TD, B_TV_DN, B_TV_UP, B_TV2_DN, B_TV2_UP, B_TSAY, B_TOOL_DOOR, B_TO_DN, B_TO_UP, B_LOCK,
       B_V3D, B_VTURN_L, B_VTURN_R, B_VRESET, B_LVL_DN, B_LVL_UP, B_SHADE };

/* A new trigger (box: ENTER AREA; none: TIME, 10 s), picked. */
static void new_trigger(const int32_t *box) {
    if (M.trigs >= MAX_TRIGS) { say("%d TRIGGERS IS THE MOST", MAX_TRIGS); return; }
    trig_t *g = &M.trig[M.trigs];
    SDL_memset(g, 0, sizeof *g);
    if (box) { g->when = TW_AREA; SDL_memcpy(g->box, box, sizeof g->box); }
    else { g->when = TW_TIME; g->secs = 10; }
    g->act = TD_SAY;
    g->after = M.trigs;   /* (the one before, if it comes to AFTER) */
    g_sel = -20 - M.trigs++;
    M.dirty = 1;
    say("TRIGGER %d: SET WHEN AND THEN IN THE PANEL", M.trigs);
}
static void take_trigger_box(void) {
    g_area_drag = 0;
    const int32_t x0 = SDL_min(g_sel_a[0], g_sel_b[0]), x1 = SDL_max(g_sel_a[0], g_sel_b[0]);
    const int32_t z0 = SDL_min(g_sel_a[2], g_sel_b[2]), z1 = SDL_max(g_sel_a[2], g_sel_b[2]);
    if (x1 - x0 < 500 || z1 - z0 < 500) { say("DRAG A BIGGER BOX FOR THE TRIGGER"); return; }
    const int32_t b[4] = { x0 / 100 * 100, z0 / 100 * 100, x1 / 100 * 100, z1 / 100 * 100 };
    new_trigger(b);
}
/* The picked trigger's settings, from the panel's buttons. */
static void trig_button(int id) {
    const int t = -20 - g_sel;
    if (t < 0 || t >= M.trigs) return;
    trig_t *g = &M.trig[t];
    switch (id) {
    case B_TW:
        g->when = (g->when + 1) % TW_COUNT;
        if (g->when == TW_AREA && g->box[2] <= g->box[0]) g->when = TW_TIME;   /* (a box comes from dragging one) */
        if (g->when == TW_AFTER && t == 0) g->when = TW_DESTROYED;            /* (nothing before the first) */
        if (g->when == TW_AFTER) g->after = SDL_clamp(g->after, 1, t);
        break;
    case B_TD: g->act = (g->act + 1) % TD_COUNT; break;
    case B_TV_DN: case B_TV_UP: {
        const int by = id == B_TV_UP ? 1 : -1;
        if (g->when == TW_DESTROYED) g->unit = SDL_clamp(g->unit + by, 0, SDL_max(0, M.units - 1));
        else if (g->when == TW_KEY) g->key = SDL_clamp(g->key + by, 0, SDL_max(0, M.keys - 1));
        else g->secs = SDL_clamp(g->secs + by * 5, 0, 900);
        break;
    }
    case B_TV2_DN: g->after = SDL_max(1, g->after - 1); break;
    case B_TV2_UP: g->after = SDL_min(t, g->after + 1); break;
    case B_TSAY: g_edit = EDIT_SAY; return;
    case B_TO_DN: g->door = SDL_max(0, g->door - 1); break;
    case B_TO_UP: g->door = SDL_min(M.locks, g->door + 1); break;
    default: return;
    }
    M.dirty = 1;
}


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

static void draw_map_panel(float l, float y, float w);
static void draw_bottom(float l, float y, float w);
static void draw_trig_panel(float l, float y, float w, int t);

static void draw_panel(void) {
    g_btns = 0;
    const float x = g_hud_w - PANEL_W, w = PANEL_W - 12, l = x + 6;
    acr_hud_rect(x, 0, PANEL_W, 480, 0x16, 0x19, 0x1e, 255, 1);
    acr_hud_line(x, 0, x, 480, 0x6a, 0x66, 0x5e, 255);
    char line[96], c[64];
    float y = 8;
    text(l, y, "ACR MISSION BUILDER", GOLD);
    y += 14;
    button_box(l, y, (w - 4) / 2, 16, "MISSION", g_mode == MODE_MISSION, B_MODE_MISSION);
    button_box(l + (w - 4) / 2 + 4, y, (w - 4) / 2, 16, "MAP", g_mode == MODE_MAP, B_MODE_MAP);
    y += 22;
    if (g_mode == MODE_MAP) { draw_map_panel(l, y, w); return; }
    /* map */
    text(l, y, "MAP", DIM);
    y += 11;
    button_box(l, y, 18, 16, "<", 0, B_MAP_PREV);
    button_box(l + w - 18, y, 18, 16, ">", 0, B_MAP_NEXT);
    SDL_snprintf(line, sizeof line, "YOUR MAP (%d PIECES)", g_piece_count);
    clip_copy(c, sizeof c, own_map() ? line : g_map_cur >= 0 ? g_maps[g_map_cur].label : "NO MAPS IN THE IMPORT", (int)((w - 44) / 8));
    text(l + 22, y + 4, c, WHITE);
    y += 22;
    /* tools */
    {   /* six tools: each as wide as its name, the room left shared out */
        static const char *const k_tools[6] = { "UNIT", "START", "AREA", "TRIG", "DOOR", "PICK" };
        static const int k_tool_id[6] = { TOOL_PLACE, TOOL_START, TOOL_AREA, TOOL_TRIG, TOOL_DOOR, TOOL_SELECT };
        static const int k_tool_btn[6] = { B_TOOL_PLACE, B_TOOL_START, B_TOOL_AREA, B_TOOL_TRIG, B_TOOL_DOOR, B_TOOL_SELECT };
        float names = 0;
        for (int k = 0; k < 6; ++k) names += 8.0f * (float)SDL_strlen(k_tools[k]);
        const float pad = (w - 10 - names) / 6.0f;
        float tx = l;
        for (int k = 0; k < 6; ++k) {
            const float bw = 8.0f * (float)SDL_strlen(k_tools[k]) + pad;
            button_box(tx, y, bw, 16, k_tools[k], g_tool == k_tool_id[k], k_tool_btn[k]);
            tx += bw + 2;
        }
    }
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
        clip_copy(c, sizeof c, line, (int)((w - 60) / 8));
        text(l, y, c, GOLD);
        button_box(l + w - 56, y - 2, 56, 12, "DELETE", 0, B_DELETE);
        SDL_snprintf(line, sizeof line, "FACING %d", (M.u[g_sel].yaw & 4095) * 360 / 4096);
        text(l, y + 15, line, DIM);
        text(l + w - 132, y + 15, "IS", DIM);
        button_box(l + w - 112, y + 12, 112, 14, k_role_name[M.u[g_sel].role], M.u[g_sel].role != ROLE_ENEMY, B_ROLE);
    } else if (g_sel == -2) {
        text(l, y, "YOUR START", GOLD);
        SDL_snprintf(line, sizeof line, "FACING %d", (M.start[3] & 4095) * 360 / 4096);
        text(l, y + 13, line, DIM);
    } else if (g_sel <= -10 && -10 - g_sel < M.perims) {
        const int k = -10 - g_sel;
        const int32_t *q = M.perim[k];
        SDL_snprintf(line, sizeof line, "AREA %d (OUT OF AREA PAST IT)", k + 1);
        clip_copy(c, sizeof c, line, (int)((w - 60) / 8));
        text(l, y, c, GOLD);
        button_box(l + w - 56, y - 2, 56, 12, "DELETE", 0, B_DELETE);
        char tv[16], lv[16];
        if (q[4] <= -32000) SDL_strlcpy(tv, "ANY", sizeof tv); else SDL_snprintf(tv, sizeof tv, "%d", (int)-q[4]);
        if (q[5] >= 32000) SDL_strlcpy(lv, "ANY", sizeof lv); else SDL_snprintf(lv, sizeof lv, "%d", (int)-q[5]);
        SDL_snprintf(line, sizeof line, "TOP %s", tv);
        text(l, y + 14, line, DIM);
        button_box(l + w / 2 - 40, y + 12, 18, 12, "-", 0, B_PTOP_DN);
        button_box(l + w / 2 - 20, y + 12, 18, 12, "+", 0, B_PTOP_UP);
        SDL_snprintf(line, sizeof line, "LOW %s", lv);
        text(l + w / 2 + 2, y + 14, line, DIM);
        button_box(l + w - 38, y + 12, 18, 12, "-", 0, B_PLOW_DN);
        button_box(l + w - 18, y + 12, 18, 12, "+", 0, B_PLOW_UP);
    } else if (g_sel <= -20 && -20 - g_sel < M.trigs) {
        SDL_snprintf(line, sizeof line, "TRIGGER %d", -20 - g_sel + 1);
        text(l, y, line, GOLD);
        button_box(l + w - 56, y - 2, 56, 12, "DELETE", 0, B_DELETE);
        text(l, y + 15, "FIRES ONCE. EDIT IT BELOW", DIM);
    } else if (g_sel <= -30 && g_sel > -30 - M.keys) {
        SDL_snprintf(line, sizeof line, "KEY %d", -30 - g_sel + 1);
        text(l, y, line, GOLD);
        button_box(l + w - 56, y - 2, 56, 12, "DELETE", 0, B_DELETE);
        text(l, y + 15, "FLY INTO IT TO PICK IT UP", DIM);
    } else if (g_sel <= -40 && -40 - g_sel < g_gim.doors) {
        const int d = -40 - g_sel, k = lock_of(d);
        SDL_snprintf(line, sizeof line, "DOOR (AREA %d)", g_gim.door[d].game_area);
        text(l, y, line, GOLD);
        if (k >= 0) SDL_snprintf(line, sizeof line, "LOCKED (LOCK %d)", k + 1);
        button_box(l + w - 96, y + 11, 96, 14, k >= 0 ? "UNLOCK" : "LOCK", k >= 0, B_LOCK);
        text(l, y + 14, k >= 0 ? line : g_gim.door[d].radio ? "LOCKED ON THE DISC" : "OPENS AS USUAL", DIM);
    } else if (g_tool == TOOL_DOOR) {
        text(l, y, "CLICK A DOOR: LOCK / UNLOCK IT", WHITE);
        SDL_snprintf(line, sizeof line, "GROUND: A KEY (%d/%d)", M.keys, MAX_KEYS);
        text(l, y + 12, line, DIM);
    } else if (g_tool == TOOL_TRIG) {
        text(l, y, "DRAG A BOX: WHEN YOU GET THERE", WHITE);
        SDL_snprintf(line, sizeof line, "%d/%d", M.trigs, MAX_TRIGS);
        text(l, y + 14, line, DIM);
        button_box(l + w - 96, y + 11, 96, 14, "+ OTHER KIND", 0, B_TRIG_NEW);
    } else if (g_tool == TOOL_AREA) {
        text(l, y, "DRAG A BOX: THE PLAY AREA", WHITE);
        SDL_snprintf(line, sizeof line, "%d/%d. NONE: THE MAP'S OWN", M.perims, ACR_GEN1_MISSION_PERIMS);
        text(l, y + 12, line, DIM);
    } else text(l, y, "NOTHING PICKED", DIM);
    y += 30;
    if (g_sel <= -20 && -20 - g_sel < M.trigs) { draw_trig_panel(l, y, w, -20 - g_sel); return; }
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
    {
        int targets = 0;
        for (int i = 0; i < M.units; ++i) targets += M.u[i].role == ROLE_TARGET;
        text(l, y + 3, targets ? "WIN: TARGETS" : "WIN: DESTROY ALL", DIM);
        button_box(l + w - 64, y, 64, 14, "DROP IN", M.drop_in, B_DROP);
    }
    y += 18;
    draw_bottom(l, y, w);
}

/* The picked trigger, in place of the mission's name and briefing. */
static void draw_trig_panel(float l, float y, float w, int t) {
    trig_t *g = &M.trig[t];
    char line[96], c[64];
    text(l, y + 3, "WHEN", DIM);
    button_box(l + 44, y, w - 44, 14, k_when_name[g->when], 1, B_TW);
    y += 18;
    if (g->when == TW_TIME) SDL_snprintf(line, sizeof line, "%d S AFTER THE START", g->secs);
    else if (g->when == TW_AFTER) SDL_snprintf(line, sizeof line, "T%d, THEN %d S", g->after, g->secs);
    else if (g->when == TW_DESTROYED) SDL_snprintf(line, sizeof line, "UNIT %d IS DOWN", g->unit + 1);
    else if (g->when == TW_AREA) SDL_strlcpy(line, "YOU ENTER ITS BOX (MAP)", sizeof line);
    else if (g->when == TW_KEY) SDL_snprintf(line, sizeof line, M.keys ? "KEY %d" : "PLACE A KEY (DOOR TOOL)", g->key + 1);
    else SDL_strlcpy(line, "NO ENEMY LEFT", sizeof line);
    text(l, y + 3, line, WHITE);
    if (g->when == TW_TIME || g->when == TW_AFTER || g->when == TW_DESTROYED || g->when == TW_KEY) {
        button_box(l + w - 40, y, 18, 14, "-", 0, B_TV_DN);
        button_box(l + w - 18, y, 18, 14, "+", 0, B_TV_UP);
    }
    if (g->when == TW_AFTER) {
        y += 18;
        text(l, y + 3, "WHICH TRIGGER", DIM);
        button_box(l + w - 40, y, 18, 14, "-", 0, B_TV2_DN);
        button_box(l + w - 18, y, 18, 14, "+", 0, B_TV2_UP);
    }
    y += 22;
    text(l, y + 3, "THEN", DIM);
    button_box(l + 44, y, w - 44, 14, k_do_name[g->act], 1, B_TD);
    y += 18;
    if (g->act == TD_SAY) {
        text(l, y, "RADIO LINE (CLICK, TYPE)", DIM);
        y += 11;
        acr_hud_rect(l, y, w, 34, 0x0e, 0x10, 0x13, 255, 1);
        acr_hud_rect(l, y, w, 34, g_edit == EDIT_SAY ? 0xff : 0x6a, g_edit == EDIT_SAY ? 0xd0 : 0x66, g_edit == EDIT_SAY ? 0x60 : 0x5e, 255, 0);
        char b[ACR_GEN1_CUSTOM_SAY + 2], wr[ACR_GEN1_CUSTOM_SAY * 2];
        SDL_snprintf(b, sizeof b, "%s%s", g->text, g_edit == EDIT_SAY && (SDL_GetTicks() / 400) % 2 ? "_" : "");
        wrap(b, wr, sizeof wr, (int)((w - 6) / 8));
        const char *lines[16];
        int nl = 0;
        lines[nl++] = wr;
        for (char *q = wr; *q && nl < 16; ++q) if (*q == '\n') { *q = 0; lines[nl++] = q + 1; }
        for (int k = nl > 3 ? nl - 3 : 0, row = 0; k < nl; ++k, ++row) text(l + 3, y + 3 + 10.0f * (float)row, lines[k], WHITE);
        add_btn(l, y, w, 34, B_TSAY);
    } else if (g->act == TD_SPAWN) {
        int held = 0;
        for (int i = 0; i < M.units; ++i) held += t < 4 && M.u[i].role == ROLE_HELD1 + t;
        if (t >= 4) SDL_strlcpy(line, "ONLY TRIGGERS 1-4 CAN", sizeof line);
        else if (held) SDL_snprintf(line, sizeof line, "%d UNIT%s MARKED ON TRIG %d", held, held > 1 ? "S" : "", t + 1);
        else SDL_snprintf(line, sizeof line, "MAKE UNITS \"ON TRIG %d\" FIRST", t + 1);
        clip_copy(c, sizeof c, line, (int)(w / 8));
        if (held && t < 4) text(l, y, c, WHITE); else text(l, y, c, BAD);
        text(l, y + 12, "(THEY WAIT UNSEEN UNTIL THEN)", DIM);
    } else if (g->act == TD_OPEN) {
        if (!M.locks) SDL_strlcpy(line, "LOCK A DOOR FIRST (DOOR TOOL)", sizeof line);
        else if (!g->door) SDL_snprintf(line, sizeof line, "ALL %d LOCKED DOOR%s", M.locks, M.locks > 1 ? "S" : "");
        else SDL_snprintf(line, sizeof line, "LOCK %d ONLY", g->door);
        clip_copy(c, sizeof c, line, (int)((w - 44) / 8));
        if (M.locks && g->door <= M.locks) text(l, y + 3, c, WHITE); else text(l, y + 3, c, BAD);
        button_box(l + w - 40, y, 18, 14, "-", 0, B_TO_DN);
        button_box(l + w - 18, y, 18, 14, "+", 0, B_TO_UP);
        text(l, y + 18, "(THEY OPEN WHEN RUN INTO)", DIM);
    } else text(l, y, g->act == TD_WIN ? "MISSION ACCOMPLISHED" : "MISSION FAILED", WHITE);
    text(l, 440, "ESC: BACK TO THE MISSION", DIM);
}

static void draw_bottom(float l, float y, float w) {
    char c[64];
    const float bw = (w - 8) / 3.0f;
    button_box(l, y, bw, 18, "NEW", 0, B_NEW);
    button_box(l + bw + 4, y, bw, 18, "OPEN", 0, B_OPEN);
    button_box(l + 2 * (bw + 4), y, bw, 18, M.dirty ? "SAVE*" : "SAVE", M.dirty, B_SAVE);
    y += 22;
    button_box(l, y, bw, 18, g_share && !g_share_listed ? "..." : "SHARE", 0, B_SHARE);
    button_box(l + bw + 4, y, bw, 18, g_share && g_share_listed ? "..." : "PUBLISH", g_share_was_listed && g_share_code[0] && !SDL_strcmp(g_share_file, M.file), B_PUBLISH);
    if (g_share_code[0] && !SDL_strcmp(g_share_file, M.file))
        text(l + 2 * (bw + 4) + 2, y + 5, g_share_code, GOOD);
    y += 24;
    clip_copy(c, sizeof c, M.file[0] ? M.file : "(NOT SAVED YET)", (int)(w / 8));
    text(l, y, c, DIM);
}

/* MAP mode: copy sections of disc maps and paste them into your own. */
static void draw_map_panel(float l, float y, float w) {
    char line[96], c[64];
    text(l, y, "COPY FROM", DIM);
    y += 11;
    button_box(l, y, 18, 16, "<", 0, B_SRC_PREV);
    button_box(l + w - 18, y, 18, 16, ">", 0, B_SRC_NEXT);
    clip_copy(c, sizeof c, g_src_cur >= 0 ? g_maps[g_src_cur].label : "-", (int)((w - 44) / 8));
    text(l + 22, y + 4, c, WHITE);
    y += 22;
    button_box(l, y, (w - 4) / 2, 16, "DISC MAP", g_view_src, B_VIEW_SRC);
    button_box(l + (w - 4) / 2 + 4, y, (w - 4) / 2, 16, "YOUR MAP", !g_view_src, B_VIEW_YOURS);
    y += 24;
    if (g_view_src) {
        text(l, y, "DRAG A BOX OVER THE TILES", WHITE);
        text(l, y + 11, "TO COPY. A TILE IS TAKEN", DIM);
        text(l, y + 22, "WHEN ITS MIDDLE IS IN THE", DIM);
        text(l, y + 33, "BOX. TAB: SWITCH VIEW", DIM);
    } else {
        text(l, y, "CLICK TO PASTE THE COPY.", WHITE);
        text(l, y + 11, "IT SNAPS TO ITS TILE GRID", DIM);
        text(l, y + 22, "R: TURN  [ ]: HEIGHT", DIM);
        text(l, y + 33, "CTRL+Z: TAKE THE LAST OFF", DIM);
    }
    y += 50;
    text(l, y, "COPIED", DIM);
    y += 11;
    if (g_clip_on) {
        SDL_snprintf(line, sizeof line, "%s %d: %d x %d", disc_of(g_clip.src), g_clip.src, (int)(g_clip.box[2] - g_clip.box[0]),
                     (int)(g_clip.box[3] - g_clip.box[1]));
        text(l, y, line, WHITE);
        SDL_snprintf(line, sizeof line, "TURN %d  HEIGHT %d", (g_clip.turns & 3) * 90, -g_clip.dy);
        text(l, y + 11, line, DIM);
        button_box(l + w - 60, y + 22, 18, 14, "R", 0, B_CLIP_TURN);
        button_box(l + w - 40, y + 22, 18, 14, "-", 0, B_CLIP_DN);
        button_box(l + w - 18, y + 22, 18, 14, "+", 0, B_CLIP_UP);
        SDL_snprintf(line, sizeof line, "GRID %d", g_clip_grid);
        text(l, y + 25, line, DIM);
    } else text(l, y, "NOTHING YET", DIM);
    y += 44;
    SDL_snprintf(line, sizeof line, "YOUR MAP: %d PIECES", g_piece_count);
    text(l, y, line, WHITE);
    y += 12;
    for (int k = SDL_max(0, g_piece_count - 6); k < g_piece_count; ++k) {
        const piece *pc = &g_pieces[k];
        SDL_snprintf(line, sizeof line, "%d %s %d AT %d,%d T%d", k + 1, disc_of(pc->src), pc->src, (int)pc->to[0], (int)pc->to[1], pc->turns & 3);
        clip_copy(c, sizeof c, line, (int)(w / 8));
        text(l, y, c, DIM);
        y += 10;
    }
    y = SDL_max(y + 4, 372.0f);
    button_box(l, y, (w - 4) / 2, 16, "UNDO", 0, B_UNDO);
    button_box(l + (w - 4) / 2 + 4, y, (w - 4) / 2, 16, "CLEAR", 0, B_CLEAR);
    y += 26;
    draw_bottom(l, y, w);
}

static void draw_marker(float sx, float sy, float yaw, int kind, int sel, const char *label) {
    /* kind 0 enemy unit, 1 still unit, 2 your start, 3 ally, 4 target, 5 wave */
    static const uint8_t k_col[6][3] = { { 0xff, 0x5a, 0x4e }, { 0x9a, 0x9a, 0x9a }, { 0x8c, 0xe0, 0x9a },
                                         { 0x6a, 0xb4, 0xff }, { 0xff, 0xd0, 0x60 }, { 0xd2, 0x8c, 0xff } };
    const uint8_t r = k_col[kind][0], g = k_col[kind][1], b = k_col[kind][2];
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
    char t[24];
    SDL_strlcpy(t, label, sizeof t);
    acr_hud_text(sx + rad + 3, sy - rad - 5, t, 0, 0, 0);
    acr_hud_text(sx + rad + 2, sy - rad - 6, t, r, g, b);
}

static void world_line(float ax, float az, float bx, float bz, float y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    const float p[3] = { ax, y, az }, q[3] = { bx, y, bz };
    float sx, sy, tx, ty;
    if (to_hud(p, &sx, &sy) && to_hud(q, &tx, &ty)) acr_hud_line(sx, sy, tx, ty, r, g, b, a);
}
static void world_box(float x0, float z0, float x1, float z1, float y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    world_line(x0, z0, x1, z0, y, r, g, b, a);
    world_line(x1, z0, x1, z1, y, r, g, b, a);
    world_line(x1, z1, x0, z1, y, r, g, b, a);
    world_line(x0, z1, x0, z0, y, r, g, b, a);
}

/* The disc map's tiles (its areas) as outlines; the ones the drawn box
 * takes in gold; the box itself. */
static void draw_source_overlay(void) {
    if (!g_src_ok) return;
    const acr_gen1_stage *c = &g_src.collision;
    const float y = g_cam[1];
    int32_t x0 = 0, x1 = 0, z0 = 0, z1 = 0;
    if (g_sel_drag) {
        x0 = SDL_min(g_sel_a[0], g_sel_b[0]); x1 = SDL_max(g_sel_a[0], g_sel_b[0]);
        z0 = SDL_min(g_sel_a[2], g_sel_b[2]); z1 = SDL_max(g_sel_a[2], g_sel_b[2]);
    }
    for (uint32_t i = 0; i < c->areas; ++i) {
        const acr_gen1_stage_area *a = &c->area[i];
        const int in = g_sel_drag && a->centre[0] >= x0 && a->centre[0] <= x1 && a->centre[2] >= z0 && a->centre[2] <= z1 &&
                       !((a->hi[0] - a->lo[0]) > (x1 - x0) * 2 && (a->hi[2] - a->lo[2]) > (z1 - z0) * 2);
        if (in) world_box((float)a->lo[0], (float)a->lo[2], (float)a->hi[0], (float)a->hi[2], y, GOLD, 255);
        else world_box((float)a->lo[0], (float)a->lo[2], (float)a->hi[0], (float)a->hi[2], y, 0x40, 0xc0, 0xff, 90);
        float sx, sy;
        const float m[3] = { (float)a->centre[0], y, (float)a->centre[2] };
        if (to_hud(m, &sx, &sy)) acr_hud_rect(sx - 1, sy - 1, 2, 2, 0x40, 0xc0, 0xff, 200, 1);
    }
    if (g_sel_drag) world_box((float)x0, (float)z0, (float)x1, (float)z1, y, 0xff, 0xff, 0xff, 255);
}

/* Your map: the pieces' outlines, and where the copy would land. */
static void draw_yours_overlay(void) {
    const float y = g_cam[1];
    for (int i = 0; i < g_piece_count; ++i) {
        float b[4];
        piece_out_box(&g_pieces[i], b);
        world_box(b[0], b[1], b[2], b[3], y, 0x40, 0xc0, 0xff, 120);
    }
    int32_t at[3];
    if (g_clip_on && g_mx < g_hud_w - PANEL_W && pick_ground(g_mx, g_my, at)) {
        piece t = g_clip;
        clip_target(at, t.to);
        float b[4];
        piece_out_box(&t, b);
        world_box(b[0], b[1], b[2], b[3], y, GOLD, 255);
        /* its front: the copied box's +z side, turned */
        float fx = 0, fz = 0;
        switch (t.turns & 3) { case 0: fz = 1; break; case 1: fx = -1; break; case 2: fz = -1; break; default: fx = 1; break; }
        const float mx = (float)t.to[0], mz = (float)t.to[1], hw = (b[2] - b[0]) * 0.5f, hd = (b[3] - b[1]) * 0.5f;
        world_line(mx, mz, mx + fx * hw, mz + fz * hd, y, GOLD, 255);
    }
    /* a grid where there is no map yet */
    if (!(g_stage_ok && own_map())) {
        const float g = (float)g_clip_grid * 2.0f;
        for (int k = -10; k <= 10; ++k) {
            world_line((float)k * g, -10 * g, (float)k * g, 10 * g, y, 0x40, 0x48, 0x50, 255);
            world_line(-10 * g, (float)k * g, 10 * g, (float)k * g, y, 0x40, 0x48, 0x50, 255);
        }
    }
}

/* The map drawn without what lies over the cut (a face all above it: roofs,
 * upper floors), so the 3D view sees into a level as the plan does, and
 * with each point darkened by its height (the map's bottom at 45%, the top
 * or the cut at 100%): lower floors read as lower. Copies kept until the
 * map, the cut or the shading changes. */
static struct {
    const acr_vtx *key; int batches; float cut; int shade;
    acr_vtx *v[DEMO_STAGE_BATCHES]; int n[DEMO_STAGE_BATCHES];
    acr_vtx *tris, *semi; int tri_n, semi_n;
} g_cc;
static int cut_copy(const acr_vtx *src, int count, acr_vtx **dst, float cut, float lo, float span, int shade) {
    SDL_free(*dst);
    *dst = count > 0 ? (acr_vtx *)SDL_malloc(sizeof(acr_vtx) * (size_t)count) : NULL;
    if (!*dst) return 0;
    int n = 0;
    for (int i = 0; i + 2 < count; i += 3) {
        const float low = SDL_min(src[i].y, SDL_min(src[i + 1].y, src[i + 2].y));
        if (low > cut + 1.0f) continue;   /* all of it over the cut */
        for (int k = 0; k < 3; ++k) {
            acr_vtx w = src[i + k];
            if (shade) {
                const float f = 0.45f + 0.55f * SDL_clamp((w.y - lo) / span, 0.0f, 1.0f);
                w.r = (uint8_t)((float)w.r * f); w.g = (uint8_t)((float)w.g * f); w.b = (uint8_t)((float)w.b * f);
            }
            (*dst)[n++] = w;
        }
    }
    return n;
}
static void draw_stage_cut(const demo_stage *st, float cut) {
    if (!st->ok) return;
    const acr_vtx *key = st->batches ? st->batch[0].v : st->tris;
    if (g_cc.key != key || g_cc.batches != st->batches || g_cc.cut != cut || g_cc.shade != g_shade) {
        const float lo = (float)-st->collision.hi[1], top = SDL_min(cut, (float)-st->collision.lo[1]);
        const float span = SDL_max(top - lo, 500.0f);
        for (int i = 0; i < st->batches; ++i) g_cc.n[i] = cut_copy(st->batch[i].v, st->batch[i].count, &g_cc.v[i], cut, lo, span, g_shade);
        g_cc.tri_n = cut_copy(st->tris, st->tri_count, &g_cc.tris, cut, lo, span, g_shade);
        g_cc.semi_n = cut_copy(st->semi, st->semi_count, &g_cc.semi, cut, lo, span, g_shade);
        g_cc.key = key; g_cc.batches = st->batches; g_cc.cut = cut; g_cc.shade = g_shade;
    }
    for (int i = 0; i < st->fars; ++i) acr_render_mesh(st->far[i].v, st->far[i].count, st->far[i].texture, ACR_MESH_PS1_TEXEL);
    for (int i = 0; i < st->batches; ++i)
        if (g_cc.n[i] && !st->batch[i].semi)
            acr_render_mesh(g_cc.v[i], g_cc.n[i], st->batch[i].texture, ACR_MESH_PS1_TEXEL | (st->batch[i].overlay ? ACR_MESH_OVERLAY : 0));
    if (g_cc.tri_n) acr_render_mesh(g_cc.tris, g_cc.tri_n, 0, 0);
    if (st->edge_count) acr_render_lines(st->edges, st->edge_count);
    for (int i = 0; i < st->batches; ++i)
        if (g_cc.n[i] && st->batch[i].semi)
            acr_render_mesh(g_cc.v[i], g_cc.n[i], st->batch[i].texture,
                            ACR_MESH_PS1_TEXEL | ACR_MESH_SEMI | (st->batch[i].overlay ? ACR_MESH_OVERLAY : 0));
    if (g_cc.semi_n) acr_render_mesh(g_cc.semi, g_cc.semi_n, 0, ACR_MESH_SEMI);
}

/* The view's buttons, over the map's top left: PLAN / 3D, turn, back to the
 * start of the view, the level (the cut: what is above it isn't drawn or
 * clicked) and height shading. Readable at 640x480. */
static void cut_by(float by);
static void frame_stage(const demo_stage *st);
static void draw_view_bar(void) {
    const int v = g_mode == MODE_MAP && g_view_src;
    float x = 6;
    const float y = 6;
    acr_hud_rect(2, 2, 384, 20, 0x16, 0x19, 0x1e, 210, 1);
    button_box(x, y, 28, 14, g_3d ? "3D" : "TOP", 1, B_V3D); x += 31;
    button_box(x, y, 18, 14, "<", 0, B_VTURN_L); x += 20;
    button_box(x, y, 18, 14, ">", 0, B_VTURN_R); x += 21;
    button_box(x, y, 48, 14, "RESET", 0, B_VRESET); x += 54;
    char t[32];
    if (g_cut[v] != 0) SDL_snprintf(t, sizeof t, "LEVEL %d", (int)g_cut[v]); else SDL_strlcpy(t, "LEVEL ALL", sizeof t);
    acr_hud_text(x, y + 3, t, g_cut[v] != 0 ? 0xff : 0x8f, g_cut[v] != 0 ? 0xd0 : 0x8a, g_cut[v] != 0 ? 0x60 : 0x80);
    x += 8.0f * 11.0f;
    button_box(x, y, 18, 14, "-", 0, B_LVL_DN); x += 20;
    button_box(x, y, 18, 14, "+", 0, B_LVL_UP); x += 24;
    button_box(x, y, 48, 14, "SHADE", g_shade, B_SHADE);
}
static void view_button(int id) {
    switch (id) {
    case B_V3D:
        g_3d = !g_3d;
        say(g_3d ? "3D VIEW: MIDDLE DRAG OR Z X R F TURN AND TILT IT, V FOR THE TOP VIEW" : "TOP VIEW: CLICKS LAND WHERE THEY LOOK");
        break;
    case B_VTURN_L: g_yaw -= 3.14159265f / 4.0f; break;
    case B_VTURN_R: g_yaw += 3.14159265f / 4.0f; break;
    case B_VRESET: {
        const int v = g_mode == MODE_MAP && g_view_src;
        g_yaw = 0; g_tilt = 0.85f;
        if (v ? g_src_ok : g_stage_ok) frame_stage(v ? &g_src : &g_stage);
        say("VIEW RESET: THE MAP FROM ABOVE, ITS START LEVEL");
        break;
    }
    case B_LVL_DN: cut_by(-500.0f); break;
    case B_LVL_UP: cut_by(500.0f); break;
    case B_SHADE: g_shade = !g_shade; say(g_shade ? "HEIGHT SHADING ON: LOWER IS DARKER" : "HEIGHT SHADING OFF"); break;
    default: break;
    }
}

/* A marker's facing on the screen (any view): engine yaw 0 = +z. */
static float screen_yaw(const float w[3], float yaw) {
    const float q[3] = { w[0] + SDL_sinf(yaw) * 400.0f, w[1], w[2] + SDL_cosf(yaw) * 400.0f };
    float ax, ay, bx, by;
    if (!to_hud(w, &ax, &ay) || !to_hud(q, &bx, &by)) return yaw;
    return SDL_atan2f(bx - ax, -(by - ay));
}

static void draw(void) {
    acr_render_begin(g_pw, g_ph, 10, 12, 16);
    const float s = (float)g_ph / 480.0f;
    g_hud_w = (float)g_pw / s;
    g_vx = 0; g_vy = 0; g_vw = (int)((g_hud_w - PANEL_W) * s); g_vh = g_ph;
    const int src_view = g_mode == MODE_MAP && g_view_src;
    const demo_stage *show = src_view ? &g_src : &g_stage;
    const int show_ok = src_view ? g_src_ok : g_mode == MODE_MAP ? g_stage_ok && own_map() : g_stage_ok;
    {
        /* Straight down, +z to the top of the view, +x to the right, with no
         * perspective (a plan: pieces line up as they will fit). The eye sits
         * at the cut height: everything above it (roofs, upper levels) is
         * left out of the picture. */
        const float top = show_ok ? (float)-show->collision.lo[1] + 200.0f : 2000.0f;
        const float cut = g_cut[src_view] != 0 ? SDL_min(g_cut[src_view], top) : top;
        const float sy = SDL_sinf(g_yaw), cy = SDL_cosf(g_yaw);
        if (!g_3d) {
            const float eye[3] = { g_cam[0], cut, g_cam[2] };
            const float fwd[3] = { 0.0f, -1.0f, 0.0001f }, up[3] = { sy, 0.0f, cy };
            const float hh = g_dist * SDL_tanf(20.0f * 3.14159265f / 180.0f), hw = hh * (float)g_vw / (float)(g_vh ? g_vh : 1);
            const float nz = 1.0f, fz = 120000.0f;
            SDL_memset(g_proj, 0, sizeof g_proj);
            g_proj[0] = 1.0f / hw; g_proj[5] = 1.0f / hh; g_proj[10] = -2.0f / (fz - nz); g_proj[14] = -(fz + nz) / (fz - nz); g_proj[15] = 1.0f;
            acr_mat_look(g_view, eye, fwd, up);
        } else {
            /* from behind and above the look point (at the cut's level when there is one) */
            const float ty = g_cut[src_view] != 0 ? SDL_min(g_cam[1], cut) : g_cam[1];
            const float ct = SDL_cosf(g_tilt), st = SDL_sinf(g_tilt);
            const float eye[3] = { g_cam[0] - sy * ct * g_dist, ty + st * g_dist, g_cam[2] - cy * ct * g_dist };
            const float fwd[3] = { sy * ct, -st, cy * ct }, up[3] = { 0.0f, 1.0f, 0.0f };
            acr_mat_perspective(g_proj, 40.0f * 3.14159265f / 180.0f, (float)g_vw / (float)(g_vh ? g_vh : 1), 50.0f, 300000.0f);
            acr_mat_look(g_view, eye, fwd, up);
        }
        for (int k = 0; k < 4; ++k) g_view[4 * k] = -g_view[4 * k];   /* as the game's view */
        float pv[16];
        mat_mul(pv, g_proj, g_view);
        mat_inv(g_inv, pv);
        acr_fog fog = { 400000.0f, 500000.0f, 10, 12, 16 };
        if (show_ok && g_vw > 8) {
            acr_render_view3d(g_vx, g_vy, g_vw, g_vh, g_proj, g_view, &fog);
            draw_stage_cut(show, g_cut[src_view] != 0 ? cut : 1e9f);
        }
    }
    acr_render_hud(0, 0, g_pw, g_ph);
    if (src_view) draw_source_overlay();
    else if (g_mode == MODE_MAP) draw_yours_overlay();
    if (show_ok && !src_view) {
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
        /* the mission's own areas: the box (warning past it), out of area 1,500 further */
        for (int k = 0; k < M.perims && g_mode == MODE_MISSION; ++k) {
            const int32_t *q = M.perim[k];
            const int sel = g_sel == -10 - k;
            world_box((float)q[0], (float)q[1], (float)q[2], (float)q[3], g_cam[1], sel ? 0xff : 0x8c, sel ? 0xd0 : 0xe0, sel ? 0x60 : 0x9a, 255);
            world_box((float)q[0] - 1500, (float)q[1] - 1500, (float)q[2] + 1500, (float)q[3] + 1500, g_cam[1], 0xff, 0x5a, 0x4e, 150);
            float sx, sy;
            const float m[3] = { (float)q[0], g_cam[1], (float)q[3] };
            if (to_hud(m, &sx, &sy)) {
                char t[16];
                SDL_snprintf(t, sizeof t, "AREA %d", k + 1);
                acr_hud_text(sx + 3, sy + 3, t, 0x8c, 0xe0, 0x9a);
            }
        }
        /* the map's own play area (no drawn areas): its limit in red; past it is out of area */
        if (!M.perims) {
            int shown = 0;
            for (int i = 0; i < ACR_GEN1_POINTS; ++i) {
                const acr_gen1_point *pt = &g_area_pts.point[i];
                if (!pt->used || pt->cls != ACR_GEN1_POINT_AREA || pt->b[6] != 2) continue;
                const float x0 = (float)(int16_t)(uint16_t)(pt->pos[0] + (int8_t)pt->b[0] * 256), z0 = (float)(int16_t)(uint16_t)(pt->pos[2] + (int8_t)pt->b[2] * 256);
                const float x1 = (float)(int16_t)(uint16_t)(pt->pos[0] + (int8_t)pt->b[3] * 256), z1 = (float)(int16_t)(uint16_t)(pt->pos[2] + (int8_t)pt->b[5] * 256);
                world_box(x0, z0, x1, z1, g_cam[1], 0xff, 0x5a, 0x4e, 200);
                float sx, sy;
                const float m[3] = { x0, g_cam[1], z1 };
                if (!shown++ && to_hud(m, &sx, &sy)) acr_hud_text(sx + 3, sy + 3, "PLAY AREA", 0xff, 0x5a, 0x4e);
            }
            for (int i = 0; i < g_stage.collision.bounds && g_stage_ok; ++i) {
                const acr_gen1_stage_bound *bb = &g_stage.collision.bound[i];
                if (bb->bit != 1 && bb->bit != 2) continue;
                world_box((float)bb->lo[0], (float)bb->lo[2], (float)bb->hi[0], (float)bb->hi[2], g_cam[1], 0xff, 0x5a, 0x4e, 120);
            }
        }
        if (g_area_drag) world_box((float)g_sel_a[0], (float)g_sel_a[2], (float)g_sel_b[0], (float)g_sel_b[2], g_cam[1], 0xff, 0xff, 0xff, 255);
        /* area triggers: cyan boxes, T1.. */
        for (int k = 0; k < M.trigs; ++k) {
            const trig_t *g = &M.trig[k];
            if (g->when != TW_AREA) continue;
            const int sel = g_sel == -20 - k;
            world_box((float)g->box[0], (float)g->box[1], (float)g->box[2], (float)g->box[3], g_cam[1], sel ? 0xff : 0x40, sel ? 0xd0 : 0xe0, sel ? 0x60 : 0xe0, 230);
            float sx, sy;
            const float m[3] = { (float)g->box[0], g_cam[1], (float)g->box[3] };
            if (to_hud(m, &sx, &sy)) {
                char t[40];
                SDL_snprintf(t, sizeof t, "T%d %s", k + 1, k_do_name[g->act]);
                acr_hud_text(sx + 3, sy + 3, t, 0x40, 0xe0, 0xe0);
            }
        }
        /* doors: small squares, red with LOCK n when locked; keys gold */
        for (int d = 0; d < g_gim.doors && g_mode == MODE_MISSION; ++d) {
            const acr_gen1_door *dr = &g_gim.door[d];
            const float w[3] = { (float)dr->centre[0], (float)-dr->centre[1], (float)dr->centre[2] };
            float sx, sy;
            if (!door_moves(d) || !to_hud(w, &sx, &sy)) continue;
            const int k = lock_of(d), sel = g_sel == -40 - d;
            acr_hud_rect(sx - 4, sy - 4, 8, 8, 0, 0, 0, 170, 1);
            if (k >= 0) acr_hud_rect(sx - 4, sy - 4, 8, 8, 0xff, 0x5a, 0x4e, 255, 0);
            else acr_hud_rect(sx - 4, sy - 4, 8, 8, 0xb0, 0xa8, 0x98, 200, 0);
            if (sel) acr_hud_rect(sx - 7, sy - 7, 14, 14, GOLD, 255, 0);
            if (k >= 0 || g_tool == TOOL_DOOR || dr->radio) {
                char t[16];
                /* (a door the disc locks stays locked in our missions unless its lock is broken or a trigger opens it) */
                if (k >= 0) SDL_snprintf(t, sizeof t, "LOCK %d", k + 1); else SDL_strlcpy(t, dr->radio ? "DISC LOCK" : "DOOR", sizeof t);
                if (k >= 0) acr_hud_text(sx + 6, sy - 4, t, 0xff, 0x5a, 0x4e); else acr_hud_text(sx + 6, sy - 4, t, 0xb0, 0xa8, 0x98);
            }
        }
        for (int k = 0; k < M.keys; ++k) {
            const float w[3] = { (float)M.key[k][0], (float)-M.key[k][1], (float)M.key[k][2] };
            float sx, sy;
            if (!to_hud(w, &sx, &sy)) continue;
            char t[16];
            SDL_snprintf(t, sizeof t, "KEY %d%s", k + 1, outside_area(M.key[k][0], M.key[k][1], M.key[k][2]) ? " OUT!" : "");
            draw_marker(sx, sy, 0.0f, 4, g_sel == -30 - k, t);
        }
        for (int i = 0; i < M.units; ++i) {
            const placed *u = &M.u[i];
            const float w[3] = { (float)u->x, (float)-u->y, (float)u->z };
            float sx, sy;
            if (!to_hud(w, &sx, &sy)) continue;
            const acr_gen1_roster_row *r = row_of(u->map, u->type);
            static const char *const k_tag[ROLE_COUNT] = { "", " ALLY", " PROTECT", " TARGET", " W1", " W2", " W3", " W4", " T1", " T2", " T3", " T4" };
            static const int k_kind[ROLE_COUNT] = { 0, 3, 3, 4, 5, 5, 5, 5, 5, 5, 5, 5 };
            char tag[16];
            SDL_snprintf(tag, sizeof tag, "%d%s%s", i + 1, k_tag[u->role], outside_area(u->x, u->y, u->z) ? " OUT!" : "");
            const int kind = u->role == ROLE_ENEMY && r && r->weapon == ACR_GEN1_OWPN_NONE ? 1 : k_kind[u->role];
            draw_marker(sx, sy, screen_yaw(w, (float)u->yaw * 6.2831853f / 4096.0f), kind, g_sel == i, tag);
        }
        if (M.start_on) {
            const float w[3] = { (float)M.start[0], (float)-M.start[1], (float)M.start[2] };
            float sx, sy;
            if (to_hud(w, &sx, &sy)) draw_marker(sx, sy, screen_yaw(w, (float)M.start[3] * 6.2831853f / 4096.0f), 2, g_sel == -2, outside_area(M.start[0], M.start[1], M.start[2]) ? "START OUT!" : "START");
        }
        /* the spot under the mouse */
        int32_t at[3];
        if (g_mx < g_hud_w - PANEL_W && pick_ground(g_mx, g_my, at)) {
            char t[64];
            SDL_snprintf(t, sizeof t, "X %d  Z %d  FLOOR %d", (int)at[0], (int)at[2], (int)-at[1]);
            acr_hud_text(8, 26, t, DIM);
        }
    } else if (!src_view && g_mode == MODE_MAP) {
        acr_hud_text(20, 200, "YOUR MAP IS EMPTY: COPY A SECTION FROM A DISC MAP", WHITE);
        acr_hud_text(20, 214, "(DISC MAP VIEW, DRAG A BOX), THEN CLICK HERE TO PASTE", DIM);
    } else if (!show_ok) {
        acr_hud_text(20, 200, "NO MAP: THE BUILDER NEEDS THE GAME'S DISC IMPORT", BAD);
        acr_hud_text(20, 214, "(THE \"import\" FOLDER NEXT TO THE GAME)", DIM);
    }
    /* hints and the message line */
    acr_hud_rect(0, 452, g_hud_w - PANEL_W, 28, 0x16, 0x19, 0x1e, 230, 1);
    acr_hud_text(8, 456, g_mode == MODE_MAP ? "L: COPY/PASTE  R: PAN  WHEEL: ZOOM  TAB: VIEW" : "L:PLACE R:PAN MID:TURN VIEW WHEEL:ZOOM V:3D", DIM);
    if (g_status[0] && SDL_GetTicks() - g_status_ms < 8000) acr_hud_text(8, 468, g_status, GOOD);
    draw_panel();
    draw_view_bar();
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
    case B_SHARE: share_mission(); break;
    case B_PUBLISH: publish_mission(); break;
    case B_NEW: if (sure_to_drop("NEW")) { new_mission(); history_reset(); say("NEW MISSION"); } break;
    case B_OPEN: if (sure_to_drop("OPEN")) open_next(); break;
    case B_DELETE: delete_sel(); break;
    case B_ROLE: cycle_role(1); break;
    case B_TOOL_TRIG: g_tool = TOOL_TRIG; break;
    case B_TOOL_DOOR: g_tool = TOOL_DOOR; if (!g_gim.doors) say("THIS MAP HAS NO DOORS. KEYS CAN STILL BE PLACED (A TRIGGER CAN USE THEM)"); break;
    case B_LOCK: if (g_sel <= -40) toggle_lock(-40 - g_sel); break;
    case B_TRIG_NEW: new_trigger(NULL); break;
    case B_TW: case B_TD: case B_TV_DN: case B_TV_UP: case B_TV2_DN: case B_TV2_UP: case B_TSAY: case B_TO_DN: case B_TO_UP: trig_button(id); break;
    case B_DROP: M.drop_in = !M.drop_in; M.dirty = 1; say(M.drop_in ? "DROP IN: YOU FALL IN FROM THE SKY ONTO YOUR START" : "DROP IN OFF: YOU START ON THE GROUND"); break;
    case B_REDO: history_redo(); break;
    case B_MODE_MISSION: set_mode(MODE_MISSION); break;
    case B_MODE_MAP: set_mode(MODE_MAP); break;
    case B_SRC_PREV: load_source(g_src_cur - 1, -1); break;
    case B_SRC_NEXT: load_source(g_src_cur + 1, 1); break;
    case B_VIEW_SRC: set_view(1); break;
    case B_VIEW_YOURS: set_view(0); break;
    case B_CLIP_TURN: g_clip.turns = (g_clip.turns + 1) & 3; break;
    case B_CLIP_DN: g_clip.dy += 250; break;
    case B_CLIP_UP: g_clip.dy -= 250; break;
    case B_UNDO: history_undo(); break;
    case B_TOOL_AREA: g_tool = TOOL_AREA; break;
    case B_PTOP_DN: case B_PTOP_UP: case B_PLOW_DN: case B_PLOW_UP: {
        if (g_sel > -10 || -10 - g_sel >= M.perims) break;
        int32_t *q = M.perim[-10 - g_sel];
        const int top = id == B_PTOP_DN || id == B_PTOP_UP, up = id == B_PTOP_UP || id == B_PLOW_UP;
        int32_t *v = top ? &q[4] : &q[5];
        /* heights up = -y; from ANY the first step starts at the map's top / bottom */
        int32_t h = top ? (*v <= -32000 ? (g_stage_ok ? -g_stage.collision.lo[1] : 5000) : -*v)
                        : (*v >= 32000 ? (g_stage_ok ? -g_stage.collision.hi[1] : -5000) : -*v);
        h += up ? 500 : -500;
        h = h / 500 * 500;
        if (top && h >= 32000) *v = -32000;
        else if (!top && h <= -32000) *v = 32000;
        else *v = -h;
        if (q[4] > q[5]) { const int32_t t = q[4]; q[4] = q[5]; q[5] = t; }
        M.dirty = 1;
        break;
    }
    case B_CLEAR: while (g_piece_count) undo_piece(); break;
    }
}

/* The drawn box becomes a perimeter (any height). */
static void take_area(void) {
    g_area_drag = 0;
    const int32_t x0 = SDL_min(g_sel_a[0], g_sel_b[0]), x1 = SDL_max(g_sel_a[0], g_sel_b[0]);
    const int32_t z0 = SDL_min(g_sel_a[2], g_sel_b[2]), z1 = SDL_max(g_sel_a[2], g_sel_b[2]);
    if (x1 - x0 < 1000 || z1 - z0 < 1000) { say("DRAG A BIGGER BOX FOR THE AREA"); return; }
    if (M.perims >= ACR_GEN1_MISSION_PERIMS) return;
    int32_t *q = M.perim[M.perims];
    q[0] = x0 / 250 * 250; q[1] = z0 / 250 * 250; q[2] = x1 / 250 * 250; q[3] = z1 / 250 * 250;
    q[4] = -32000; q[5] = 32000;
    g_sel = -10 - M.perims++;
    M.dirty = 1;
    say("AREA %d: OUT OF AREA 1,500 PAST IT. SET ITS HEIGHTS IN THE PANEL", M.perims);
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
    if (button == SDL_BUTTON_LEFT) {
        const int vb = btn_at(hx, hy);
        if (vb >= B_V3D && vb <= B_SHADE) { view_button(vb); return; }
    }
    if (button != SDL_BUTTON_LEFT) { g_pan = button == SDL_BUTTON_MIDDLE ? 2 : 1; return; }
    if (g_mode == MODE_MAP) {
        int32_t at[3];
        if (!pick_ground(hx, hy, at)) return;
        if (g_view_src) { g_sel_drag = 1; SDL_memcpy(g_sel_a, at, sizeof g_sel_a); SDL_memcpy(g_sel_b, at, sizeof g_sel_b); }
        else paste_at(at);
        return;
    }
    if (g_tool == TOOL_TRIG) {
        int32_t at[3];
        if (pick_ground(hx, hy, at)) {
            for (int k = M.trigs - 1; k >= 0; --k)   /* inside a trigger's box: pick it */
                if (M.trig[k].when == TW_AREA && at[0] >= M.trig[k].box[0] && at[0] <= M.trig[k].box[2] && at[2] >= M.trig[k].box[1] && at[2] <= M.trig[k].box[3]) {
                    g_sel = -20 - k;
                    return;
                }
            if (M.trigs >= MAX_TRIGS) { say("%d TRIGGERS IS THE MOST", MAX_TRIGS); return; }
            g_area_drag = 2;
            SDL_memcpy(g_sel_a, at, sizeof g_sel_a);
            SDL_memcpy(g_sel_b, at, sizeof g_sel_b);
        }
        return;
    }
    if (g_tool == TOOL_AREA) {
        int32_t at[3];
        /* inside an area: pick it; else start a new one */
        if (pick_ground(hx, hy, at)) {
            for (int k = M.perims - 1; k >= 0; --k)
                if (at[0] >= M.perim[k][0] && at[0] <= M.perim[k][2] && at[2] >= M.perim[k][1] && at[2] <= M.perim[k][3]) {
                    g_sel = -10 - k;
                    return;
                }
            if (M.perims >= ACR_GEN1_MISSION_PERIMS) { say("%d AREAS IS THE MOST", ACR_GEN1_MISSION_PERIMS); return; }
            g_area_drag = 1;
            SDL_memcpy(g_sel_a, at, sizeof g_sel_a);
            SDL_memcpy(g_sel_b, at, sizeof g_sel_b);
        }
        return;
    }
    if (g_tool == TOOL_DOOR) {
        const int k = key_at(hx, hy);
        if (k >= 0) { g_sel = -30 - k; g_drag = 1; return; }
        const int d = door_at(hx, hy);
        if (d >= 0) { g_sel = -40 - d; toggle_lock(d); return; }
        int32_t at[3];
        if (pick_ground(hx, hy, at)) place_key(at);
        return;
    }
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
        say(outside_area(M.start[0], M.start[1], M.start[2]) ? "START SET, BUT OUT OF THE PLAY AREA: YOU WOULD LOSE AT ONCE" : "YOUR START SET");
    } else g_sel = -1;
}

static void mouse_move(float hx, float hy, float dxp, float dyp) {
    g_mx = hx; g_my = hy;
    if (g_pan == 2) {   /* turn and tilt the view */
        g_yaw += dxp * 0.006f;
        if (g_3d) g_tilt = SDL_clamp(g_tilt + dyp * 0.005f, 0.25f, 1.55f);
        return;
    }
    if (g_pan) {
        /* world units per pixel at the look point's level, along the view's turn */
        const float per = 2.0f * g_dist * SDL_tanf(20.0f * 3.14159265f / 180.0f) / (float)g_vh;
        const float sy = SDL_sinf(g_yaw), cy = SDL_cosf(g_yaw);
        g_cam[0] -= dxp * per * cy - dyp * per * sy;
        g_cam[2] += dxp * per * sy + dyp * per * cy;
        return;
    }
    if (g_sel_drag || g_area_drag) {
        int32_t at[3];
        if (pick_ground(hx, hy, at)) SDL_memcpy(g_sel_b, at, sizeof g_sel_b);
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
        } else if (g_sel <= -30 && g_sel > -30 - M.keys) {
            for (int i = 0; i < 3; ++i) M.key[-30 - g_sel][i] = at[i];
            M.dirty = 1;
        }
    }
}

/* The cut height: lower it to see under roofs and into lower levels. */
static void cut_by(float by) {
    const int v = g_mode == MODE_MAP && g_view_src;
    const demo_stage *st = v ? &g_src : &g_stage;
    const int ok = v ? g_src_ok : g_stage_ok;
    if (!ok) return;
    const float top = (float)-st->collision.lo[1] + 200.0f, bottom = (float)-st->collision.hi[1];
    float c = g_cut[v] != 0 ? SDL_min(g_cut[v], top) : top;
    c += by;
    if (c >= top) c = 0;   /* above everything */
    else if (c > -1.0f && c < 1.0f) c = -1.0f;   /* (0 means none) */
    else if (c < bottom + 200.0f) c = bottom + 200.0f;
    g_cut[v] = c;
    if (c) say("VIEW CUT AT HEIGHT %d (, AND . MOVE IT)", (int)c);
    else say("VIEW CUT OFF: EVERYTHING SHOWN");
}

static void key_down(SDL_Keycode k, SDL_Keymod mod) {
    if (g_edit != EDIT_NONE) {
        const int t = -20 - g_sel;
        if (g_edit == EDIT_SAY && (t < 0 || t >= M.trigs)) { g_edit = EDIT_NONE; return; }
        char *buf = g_edit == EDIT_NAME ? M.name : g_edit == EDIT_SAY ? M.trig[t].text : M.brief;
        if (k == SDLK_BACKSPACE) { const size_t n = SDL_strlen(buf); if (n) buf[n - 1] = 0; M.dirty = 1; }
        else if (k == SDLK_RETURN || k == SDLK_ESCAPE || k == SDLK_TAB) g_edit = EDIT_NONE;
        return;
    }
    if ((mod & SDL_KMOD_CTRL) && k == SDLK_S) { save_mission(); return; }
    if ((mod & SDL_KMOD_CTRL) && k == SDLK_Z && (mod & SDL_KMOD_SHIFT)) { history_redo(); return; }
    if ((mod & SDL_KMOD_CTRL) && k == SDLK_Z) { history_undo(); return; }
    if ((mod & SDL_KMOD_CTRL) && k == SDLK_Y) { history_redo(); return; }
    if (k == SDLK_TAB) { if (g_mode == MODE_MAP) set_view(!g_view_src); return; }
    if (k == SDLK_V) { view_button(B_V3D); return; }
    if (k == SDLK_Z) { view_button(B_VTURN_L); return; }
    if (k == SDLK_X) { view_button(B_VTURN_R); return; }
    if (k == SDLK_HOME) { view_button(B_VRESET); return; }
    if (k == SDLK_PAGEUP && (mod & SDL_KMOD_SHIFT)) { cut_by(500.0f); return; }
    if (k == SDLK_PAGEDOWN && (mod & SDL_KMOD_SHIFT)) { cut_by(-500.0f); return; }
    if (k == SDLK_M) { set_mode(g_mode == MODE_MAP ? MODE_MISSION : MODE_MAP); return; }
    if (k == SDLK_COMMA || k == SDLK_PERIOD) { cut_by(k == SDLK_COMMA ? -500.0f : 500.0f); return; }
    if (g_mode == MODE_MAP) {
        if (k == SDLK_R) g_clip.turns = (g_clip.turns + 1) & 3;
        else if (k == SDLK_LEFTBRACKET) g_clip.dy += 250;
        else if (k == SDLK_RIGHTBRACKET) g_clip.dy -= 250;
        else if (k == SDLK_PAGEUP) load_source(g_src_cur - 1, -1);
        else if (k == SDLK_PAGEDOWN) load_source(g_src_cur + 1, 1);
        return;
    }
    switch (k) {
    case SDLK_DELETE: case SDLK_BACKSPACE: delete_sel(); break;
    case SDLK_Q: turn_sel(-512); break;
    case SDLK_E: turn_sel(512); break;
    case SDLK_1: g_tool = TOOL_PLACE; break;
    case SDLK_2: g_tool = TOOL_START; break;
    case SDLK_3: g_tool = TOOL_AREA; break;
    case SDLK_4: g_tool = TOOL_SELECT; break;
    case SDLK_5: g_tool = TOOL_TRIG; break;
    case SDLK_6: press_button(B_TOOL_DOOR); break;
    case SDLK_ESCAPE: g_sel = -1; break;
    case SDLK_R: if (g_3d) g_tilt = SDL_min(g_tilt + 0.15f, 1.55f); break;
    case SDLK_F: if (g_3d) g_tilt = SDL_max(g_tilt - 0.15f, 0.25f); break;
    case SDLK_PAGEUP: press_button(B_MAP_PREV); break;
    case SDLK_PAGEDOWN: press_button(B_MAP_NEXT); break;
    default: break;
    }
}

static void text_input(const char *t) {
    if (g_edit == EDIT_NONE) return;
    const int tg = -20 - g_sel;
    if (g_edit == EDIT_SAY && (tg < 0 || tg >= M.trigs)) { g_edit = EDIT_NONE; return; }
    char *buf = g_edit == EDIT_NAME ? M.name : g_edit == EDIT_SAY ? M.trig[tg].text : M.brief;
    const size_t cap = g_edit == EDIT_NAME ? sizeof M.name : g_edit == EDIT_SAY ? sizeof M.trig[0].text : sizeof M.brief;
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
    float rx = 0, fw = 0;
    if (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT]) rx -= sp;
    if (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT]) rx += sp;
    if (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP]) fw += sp;
    if (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN]) fw -= sp;
    const float sy = SDL_sinf(g_yaw), cy = SDL_cosf(g_yaw);   /* along the view's turn (+z up at 0) */
    g_cam[0] += rx * cy + fw * sy;
    g_cam[2] += -rx * sy + fw * cy;
}

/* Testing aid (no screen): ACR_BUILDER_SCRIPT="map 4;row 3;click 200 240;
 * tool start;click 100 300;name TEST RAID;save;shot /tmp/b.bmp". */
static void run_script(SDL_Window *w, const char *script) {
    char buf[4096];
    SDL_strlcpy(buf, script, sizeof buf);
    char *save_ctx = NULL;
    for (char *cmd = SDL_strtok_r(buf, ";", &save_ctx); cmd; cmd = SDL_strtok_r(NULL, ";", &save_ctx)) {
        while (*cmd == ' ') ++cmd;
        history_note();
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
        else if (!SDL_strncmp(cmd, "tool ", 5)) g_tool = !SDL_strcmp(cmd + 5, "start") ? TOOL_START : !SDL_strcmp(cmd + 5, "pick") ? TOOL_SELECT
                                                       : !SDL_strcmp(cmd + 5, "area") ? TOOL_AREA : !SDL_strcmp(cmd + 5, "trig") ? TOOL_TRIG : !SDL_strcmp(cmd + 5, "door") ? TOOL_DOOR : TOOL_PLACE;
        else if (!SDL_strncmp(cmd, "heights ", 8) && g_sel <= -10 && -10 - g_sel < M.perims) {
            int top = 0, low = 0;   /* heights up; 99999 = any */
            SDL_sscanf(cmd + 8, "%d %d", &top, &low);
            M.perim[-10 - g_sel][4] = top >= 99999 ? -32000 : -top;
            M.perim[-10 - g_sel][5] = low >= 99999 ? 32000 : -low;
        }
        else if (!SDL_strncmp(cmd, "name ", 5)) SDL_strlcpy(M.name, cmd + 5, sizeof M.name);
        else if (!SDL_strncmp(cmd, "brief ", 6)) SDL_strlcpy(M.brief, cmd + 6, sizeof M.brief);
        else if (!SDL_strncmp(cmd, "turn ", 5)) turn_sel(SDL_atoi(cmd + 5));
        else if (!SDL_strncmp(cmd, "zoom ", 5)) g_dist *= (float)SDL_atof(cmd + 5);
        else if (!SDL_strcmp(cmd, "3d")) g_3d = !g_3d;
        else if (!SDL_strncmp(cmd, "yaw ", 4)) g_yaw = (float)SDL_atof(cmd + 4) * 3.14159265f / 180.0f;
        else if (!SDL_strncmp(cmd, "tilt ", 5)) g_tilt = SDL_clamp((float)SDL_atof(cmd + 5) * 3.14159265f / 180.0f, 0.25f, 1.55f);
        else if (!SDL_strcmp(cmd, "shade")) g_shade = !g_shade;
        else if (!SDL_strncmp(cmd, "look ", 5)) {   /* the view's middle: engine x z */
            char *e = (char *)cmd + 5;
            g_cam[0] = (float)SDL_strtol(e, &e, 10);
            g_cam[2] = (float)SDL_strtol(e, &e, 10);
        }
        else if (!SDL_strncmp(cmd, "mode ", 5)) set_mode(!SDL_strcmp(cmd + 5, "map") ? MODE_MAP : MODE_MISSION);
        else if (!SDL_strncmp(cmd, "view ", 5)) set_view(!SDL_strcmp(cmd + 5, "src"));
        else if (!SDL_strncmp(cmd, "source ", 7)) { const int i = map_index(SDL_atoi(cmd + 7)); if (i >= 0) load_source(i, 1); }
        else if (!SDL_strncmp(cmd, "drag ", 5)) {
            float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            SDL_sscanf(cmd + 5, "%f %f %f %f", &x0, &y0, &x1, &y1);
            mouse_down(SDL_BUTTON_LEFT, x0, y0);
            mouse_move(x1, y1, 0, 0);
            if (g_sel_drag) { take_selection(); g_sel_drag = 0; }
            if (g_area_drag == 2) take_trigger_box();
            else if (g_area_drag) take_area();
            g_drag = g_pan = 0;
        }
        else if (!SDL_strcmp(cmd, "rturn")) g_clip.turns = (g_clip.turns + 1) & 3;
        else if (!SDL_strcmp(cmd, "undo")) history_undo();
        else if (!SDL_strcmp(cmd, "redo")) history_redo();
        else if (!SDL_strncmp(cmd, "role ", 5)) { if (g_sel >= 0 && g_sel < M.units) { M.u[g_sel].role = SDL_clamp(SDL_atoi(cmd + 5), 0, ROLE_COUNT - 1); M.dirty = 1; } }
        else if (!SDL_strcmp(cmd, "drop")) M.drop_in = !M.drop_in;
        else if (!SDL_strcmp(cmd, "trig new")) new_trigger(NULL);
        else if (!SDL_strncmp(cmd, "lock ", 5)) { const int d = acr_gen1_door_find(&g_gim, SDL_atoi(cmd + 5)); if (d >= 0) toggle_lock(d); else say("NO DOOR %s", cmd + 5); }
        else if (!SDL_strncmp(cmd, "key ", 4)) {
            int32_t at[3] = { 0, 0, 0 };
            char *e = (char *)cmd + 4;
            for (int i = 0; i < 3; ++i) at[i] = (int32_t)SDL_strtol(e, &e, 10);
            place_key(at);
        }
        else if (!SDL_strncmp(cmd, "trig key ", 9) && g_sel <= -20 && -20 - g_sel < M.trigs) M.trig[-20 - g_sel].key = SDL_atoi(cmd + 9) - 1;
        else if (!SDL_strncmp(cmd, "trig door ", 10) && g_sel <= -20 && -20 - g_sel < M.trigs) M.trig[-20 - g_sel].door = SDL_atoi(cmd + 10);
        else if (!SDL_strncmp(cmd, "trig pick ", 10)) { const int k = SDL_atoi(cmd + 10) - 1; if (k >= 0 && k < M.trigs) g_sel = -20 - k; }
        else if (!SDL_strncmp(cmd, "trig when ", 10) && g_sel <= -20 && -20 - g_sel < M.trigs) { M.trig[-20 - g_sel].when = SDL_clamp(SDL_atoi(cmd + 10), 0, TW_COUNT - 1); M.dirty = 1; }
        else if (!SDL_strncmp(cmd, "trig do ", 8) && g_sel <= -20 && -20 - g_sel < M.trigs) { M.trig[-20 - g_sel].act = SDL_clamp(SDL_atoi(cmd + 8), 0, TD_COUNT - 1); M.dirty = 1; }
        else if (!SDL_strncmp(cmd, "trig secs ", 10) && g_sel <= -20 && -20 - g_sel < M.trigs) M.trig[-20 - g_sel].secs = SDL_atoi(cmd + 10);
        else if (!SDL_strncmp(cmd, "trig after ", 11) && g_sel <= -20 && -20 - g_sel < M.trigs) M.trig[-20 - g_sel].after = SDL_atoi(cmd + 11);
        else if (!SDL_strncmp(cmd, "trig unit ", 10) && g_sel <= -20 && -20 - g_sel < M.trigs) M.trig[-20 - g_sel].unit = SDL_atoi(cmd + 10) - 1;
        else if (!SDL_strncmp(cmd, "trig text ", 10) && g_sel <= -20 && -20 - g_sel < M.trigs) SDL_strlcpy(M.trig[-20 - g_sel].text, cmd + 10, sizeof M.trig[0].text);
        else if (!SDL_strncmp(cmd, "pick ", 5)) { const int k = SDL_atoi(cmd + 5) - 1; if (k >= 0 && k < M.units) g_sel = k; }
        else if (!SDL_strncmp(cmd, "cut ", 4)) cut_by((float)SDL_atof(cmd + 4));
        else if (!SDL_strncmp(cmd, "mouse ", 6)) SDL_sscanf(cmd + 6, "%f %f", &g_mx, &g_my);
        else if (!SDL_strcmp(cmd, "save")) save_mission();
        else if (!SDL_strcmp(cmd, "share") || !SDL_strcmp(cmd, "publish")) {   /* waits for the answer (up to 20 s) */
            if (cmd[0] == 'p') publish_mission(); else share_mission();
            for (int k = 0; k < 400 && g_share; ++k) { SDL_Delay(50); share_poll(); }
        }
        else if (!SDL_strcmp(cmd, "open")) open_next();
        else if (!SDL_strcmp(cmd, "new")) { new_mission(); history_reset(); }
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

/* The sample missions packed next to the builder (mission-examples/,
 * from docs/missions/examples) go into MY MISSIONS once each: a name in
 * builder-examples.txt is not copied again, so a deleted sample stays
 * deleted. */
static void copy_examples(void) {
    const char *base = SDL_GetBasePath();
    char dir[1200], list_path[1200];
    SDL_snprintf(dir, sizeof dir, "%smission-examples", base ? base : "");
    SDL_snprintf(list_path, sizeof list_path, "%sbuilder-examples.txt", g_pref);
    int n = 0;
    char **names = SDL_GlobDirectory(dir, "*.toml", SDL_GLOB_CASEINSENSITIVE, &n);
    if (!names) return;
    size_t got = 0;
    char *list = SDL_LoadFile(list_path, &got);
    char add[4096] = "";
    for (int i = 0; i < n; ++i) {
        char line[300];
        SDL_snprintf(line, sizeof line, "%s\n", names[i]);
        if (list && SDL_strstr(list, line)) continue;
        char from[1500], to[1500];
        SDL_snprintf(from, sizeof from, "%s/%s", dir, names[i]);
        SDL_snprintf(to, sizeof to, "%s/%s", g_missions_dir, names[i]);
        SDL_PathInfo info;
        size_t len = 0;
        void *t = SDL_GetPathInfo(to, &info) ? NULL : SDL_LoadFile(from, &len);
        if (t && SDL_SaveFile(to, t, len)) SDL_Log("builder: sample mission %s put in MY MISSIONS", names[i]);
        SDL_free(t);
        SDL_strlcat(add, line, sizeof add);
    }
    if (add[0]) {
        char all[8192];
        SDL_snprintf(all, sizeof all, "%s%s", list ? list : "", add);
        SDL_SaveFile(list_path, all, SDL_strlen(all));
    }
    SDL_free(list);
    SDL_free(names);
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
    SDL_strlcpy(g_pref, pref ? pref : "", sizeof g_pref);
    SDL_free(pref);
    SDL_CreateDirectory(g_missions_dir);
    copy_examples();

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
    history_reset();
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
        share_poll();
        while (SDL_PollEvent(&e)) {
            const float s = 480.0f / (float)(g_ph ? g_ph : 480);
            float pd = 1.0f;   /* window points -> pixels */
            { int wpx, wpt, h_; SDL_GetWindowSizeInPixels(win, &wpx, &h_); SDL_GetWindowSize(win, &wpt, &h_); if (wpt > 0) pd = (float)wpx / (float)wpt; }
            switch (e.type) {
            case SDL_EVENT_QUIT:
                if (M.dirty && M.units) {   /* changes not saved: ask */
                    const SDL_MessageBoxButtonData bt[3] = {
                        { SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Save" }, { 0, 2, "Don't save" },
                        { SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel" } };
                    const SDL_MessageBoxData box = { SDL_MESSAGEBOX_WARNING, win, "ACR Mission Builder",
                                                     "This mission has changes that aren't saved.", 3, bt, NULL };
                    int got = 0;
                    if (!SDL_ShowMessageBox(&box, &got)) got = 0;
                    if (got == 1) { save_mission(); if (!M.dirty) running = 0; }
                    else if (got == 2) running = 0;
                } else running = 0;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN: mouse_down(e.button.button, e.button.x * pd * s, e.button.y * pd * s); break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (g_sel_drag) { take_selection(); g_sel_drag = 0; }
                if (g_area_drag == 2) take_trigger_box();
                else if (g_area_drag) take_area();
                g_drag = 0; g_pan = 0;
                break;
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
            if (!g_drag && !g_sel_drag && !g_area_drag) history_note();   /* (a drag is one step, when let go) */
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
