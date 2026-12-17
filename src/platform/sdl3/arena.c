#include "arena.h"
#include "career.h"
#include "pref_path.h"
#include "partner_gate.h"
#include "emblem.h"
#include "ui_style.h"
#include "ui_motion.h"
#include "stage_preview.h"
#include "stage_list.h"
#include "acr_gen1_rank.h"

#include <SDL3/SDL.h>

#include <string.h>

#include "../../gen1/acr_gen1_arena.h"
#include "../../gen1/acr_gen1_community.h"
#include "../../gen1/acr_gen1_rank_news.h"
#include "mail.h"
#include "../../gen1/acr_gen1_compile.h"
#include "../../render/acr_render.h"
#include "sfx.h"
#include "vs_screen.h"
#include "net_relay.h"
#include "settings.h"
#include "../../net/acr_emblem_wire.h"
#include "gen2_ac.h"
#include "gen2_garage.h"
#include "../../gen1/acr_gen1_ai.h"

#ifndef ACR_GEN2
#define ACR_GEN2 0
#endif

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD

/* AS_LADDER = the ranking list (rank, pilot, CHALLENGE); A opens AS_PROFILE,
 * the pilot's profile (Master of Arena's layout), where A challenges. */
enum { AS_PICK, AS_LADDER, AS_ASK, AS_VS, AS_RESULT, AS_PROFILE, AS_REPORT, AS_SEASON };

/* The stages offered: the shared fight list (stage_list.c; as Rogue Arena
 * and versus). Green Silo is the default. */
#define NSTAGE STAGE_LIST_FIGHT_N

#define LADDER_ROWS 7   /* big rows, readable on a 240p CRT (owner, 2026-11-29) */

/* The Community Arena (docs/BUILDS.md; src/gen1/acr_gen1_community.h): not one
 * of the save's ladders but a list shipped with each update, unranked like
 * the MoA Sub-Arena. Its "arena number" here, past the save's ones. */
#define ARENA_COMM ACR_GEN1_ARENA_COUNT
#define ROWS_MAX   (ACR_GEN1_COMMUNITY_MAX > ACR_GEN1_ARENA_PLACES ? ACR_GEN1_COMMUNITY_MAX : ACR_GEN1_ARENA_PLACES)
/* The built-in list (data/community/arena.txt, acr_community_data.c): only
 * used until this PC has fetched the relay's list once (docs/MODERATION.md). */
extern const char *const acr_community_list;
/* ACR ARENA's roster (data/arena/acr-arena.txt, acr_arena_data.c). */
extern const char *const acr_arena_list;
#define ACR_PLACES 50
#define ACR_CLASSES 8
/* One of our leagues (ACR ARENA, ACR DEEP LEAGUE), by disc rank = its place
 * in acr-arena.txt: its class, emblem spec, team and ties, whether it is out
 * of the list (a part this import lacks, or the build fails the check here);
 * the classes' letters, names and stages (stage2: the stand-in). */
typedef struct acr_league {
    uint8_t cls[ACR_PLACES], absent[ACR_PLACES];
    char emblem[ACR_PLACES][64];
    char team[ACR_PLACES][24];
    char ties[ACR_PLACES][120];
    int ncls;
    char letter[ACR_CLASSES];
    int stage[ACR_CLASSES], stage2[ACR_CLASSES];
    char cname[ACR_CLASSES][24];
} acr_league;

static struct {
    int ok;
    char import_dir[1024];
    acr_gen1_rogue_foe roster[ACR_GEN1_ROGUE_ROSTER + 3 * ACR_GEN1_ARENA_PLACES];   /* [Gen2] + the AC2 arena's, + ACR ARENA's */
    uint8_t ac2_absent[ACR_GEN1_ARENA_PLACES];   /* [Gen2] by disc rank: a Raven this import couldn't build */
    int gen2_ok;                         /* [Gen2] the AC2 arena can be fought now (one player, on this PC) */
    int gen2_pilot;                      /* [Gen2] B3: the AC2 arena is flown in your Gen 2 garage AC */
    int ac2_ids[8], nac2, ac2_at;        /* [Gen2] the AC2 arena stages this import has (1150-1157), the one picked */
    acr_league acr[2];                   /* ACR ARENA, ACR DEEP LEAGUE */
    acr_gen1_arena_world w;
    acr_gen1_arena s;
    acr_gen1_hangar *h;
    const acr_gen1_catalog *cat;
    char (*names)[ACR_GEN1_PART_MAX][24];
    struct arena_view {                  /* one player's place on these screens (arena_use_player) */
    int screen, cur;                     /* AS_PICK: the row */
    int want_import;                     /* the hub's PP ARENA with no disc yet: ask for it */
    int only;                            /* opened from a hub entry: 0 the whole list, 1 one ladder (B leaves), 2 Ex Arenas only */
    int arena, page, lcur, ltop;         /* AS_LADDER: arena, page (arena 0: 0 ranked, 1 sub), row, scroll */
    int ask;                             /* (unused: the challenge window is the stage select now) */
    int fight_arena, fight_rank;
    int fight_disc;                      /* the opponent fought (its disc rank), for RETRY */
    int comm_newest;                     /* Community Arena list: 0 by ranking (the default: 1 on top, NEW last), 1 newest first (docs/RANKINGS.md) */
    int rcur;                            /* AS_RESULT: END / RETRY / NEXT */
    int quick;                           /* RETRY / NEXT: the fight starts with no loading card */
    rogue_fight fight;
    acr_gen1_arena_payout pay;
    char pay_foe[48];
    char message[96];
    int message_ms, err, snd;
    float spin;
    char vs_right[40];                   /* AS_VS: the top right line */
    int comm_was_beaten;                 /* the fight in hand was a rematch */
    char pin[48];                        /* the partner's offer, pinned on AS_PICK / AS_LADDER */
    int pin_on;                          /* the cursor is on it */
    int first_moa_win;                   /* the last fight was a first win over a MoA main-arena opponent */
    int rep_yes;                         /* AS_REPORT: the cursor on YES (NO first) */
    int fight_g2p;                       /* [Gen2] B3: the fight in hand is flown in your Gen 2 garage AC */
    int pay_gen2;                        /* [Gen2] B3: the result's prize went into the Gen 2 garage */
    uint32_t purse;                      /* the result's season purse (docs/SEASONS.md), 0 none */
    } v;
    int stages[NSTAGE], nstages;
    /* the challenge window's stages: A.stages, and for a Community Arena AI
     * pilot only those it has fight data for (owner, 2026-12-05) */
    int ask[NSTAGE], nask;
    acr_gen1_community comm;             /* the Community Arena's list (this update's) */
    acr_gen1_rogue_foe comm_foe[ACR_GEN1_COMMUNITY_MAX];
    acr_gen1_community_record crec;      /* your wins there (community.toml) */
} A;

static rogue_ac_drawer g_draw_ac;
void arena_set_ac_drawer(rogue_ac_drawer fn) { g_draw_ac = fn; vs_set_ac_drawer(fn); }
static rogue_ac_drawer g_draw_profile;
void arena_set_profile_drawer(rogue_ac_drawer fn) { g_draw_profile = fn; }
static arena_paint_drawer g_draw_paint;
void arena_set_paint_drawer(arena_paint_drawer fn) { g_draw_paint = fn; }

/* Each AC's profile picture is seen from its own fixed angle (owner,
 * 2026-11-29): front three-quarters either side (Master of Arena's own
 * view), back three-quarters either side, or nearly side-on. Picked from
 * its parts, so the same AC always gets the same view. Radians from facing
 * the viewer. */
static float profile_yaw(const int parts[SLOT_COUNT]) {
    static const float view[] = { 0.55f, -0.55f, 3.14159265f - 0.65f, 3.14159265f + 0.65f, 1.15f, -1.15f };
    uint32_t h = 2166136261u;
    for (int s = 0; s < SLOT_COUNT; ++s) { h ^= (uint32_t)parts[s]; h *= 16777619u; }
    return view[h % (sizeof view / sizeof view[0])];
}

/* The profile picture, or the old turning one if no profile drawer is set. */
static void draw_ac_picture(const int parts[SLOT_COUNT], const uint8_t colours[4][3], float x, float y, float w, float h) {
    if (g_draw_profile) g_draw_profile(parts, colours, x, y, w, h, 1.0f, profile_yaw(parts), 0, 1.0f);
    else if (g_draw_ac) g_draw_ac(parts, colours, x, y, w, h, 1.0f, A.v.spin, 0, 1.0f);
}

static void say(const char *t) {
    SDL_strlcpy(A.v.message, t, sizeof A.v.message);
    A.v.message_ms = 2500;
    A.v.err = 1;
}

void arena_say(const char *t) { say(t); A.v.err = 0; }

/* 1234567 -> "1,234,567" */
static void num(long v, char *out, size_t cap) {
    char t[32];
    const int neg = v < 0;
    unsigned long u = (unsigned long)(neg ? -v : v);
    int n = 0, k = 0;
    do { if (k && k % 3 == 0) t[n++] = ','; t[n++] = (char)('0' + u % 10u); u /= 10u; ++k; } while (u && n < 28);
    if (neg) t[n++] = '-';
    size_t o = 0;
    for (int i = n - 1; i >= 0 && o + 1 < cap; --i) out[o++] = t[i];
    out[o] = 0;
}

/* ---- files ---- */

static void file_path(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_ARENA_FILE");
    if (env && env[0]) { SDL_strlcpy(out, env, size); return; }
    char *pref = acr_save_path();
    SDL_snprintf(out, size, "%sarena.toml", pref ? pref : "");
    SDL_free(pref);
}

/* ---- the Community Arena's list and your record there ---- */

static int is_comm(int a) { return a == ARENA_COMM; }
static void acr_hide_absent(void);
static int acr_stage_of(int a, int d);
static const char *acr_class_line(int a, int d);
static int is_acr(int a);
static int acr_class_of(int a, int d);
static struct acr_league *acr_of(int a);
static int places_of(int a) {
    if (is_comm(a)) return A.comm.count;
    return a >= 0 && a < ACR_GEN1_ARENA_COUNT ? A.s.a[a].places : 0;
}
/* Your rank (0 in the Community Arena: you're not on its list). */
static int my_rank(int a) { return is_comm(a) ? 0 : acr_gen1_arena_rank(&A.s, a); }
static const char *comm_code(int rank) { return rank >= 1 && rank <= A.comm.count ? A.comm.e[rank - 1].code : ""; }
static int comm_beaten(int rank) { return acr_gen1_community_beaten(&A.crec, comm_code(rank)); }
/* A fight against `rank` of arena `a` would be a rematch. */
static int is_rematch(int a, int rank) {
    return is_comm(a) ? comm_beaten(rank) : acr_gen1_arena_is_rematch(&A.s, a, rank);
}

static void comm_path(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_ARENA_FILE");
    if (env && env[0]) { SDL_snprintf(out, size, "%s.community.toml", env); return; }
    char *pref = acr_save_path();
    SDL_snprintf(out, size, "%scommunity.toml", pref ? pref : "");
    SDL_free(pref);
}

static void comm_save(void) {
    static char text[16384];
    char path[1200];
    const size_t n = acr_gen1_community_write(&A.crec, text, sizeof text);
    comm_path(path, sizeof path);
    if (n < sizeof text) acr_save_file(path, text, n);
}

/* ---- the list, kept fresh (owner, 2026-12-03; docs/MODERATION.md) ----
 * Opening COMMUNITY ARENA asks the relay for its current list
 * (GET /v1/community) on a thread; the answer is kept on this PC
 * (community-list.txt) and used from then on, so a build the owner takes
 * down disappears from every game the next time its arena is opened, not
 * only with the next update. Offline: the last list fetched; never fetched:
 * the list this update shipped with. A build reported on this PC is hidden
 * here at once (community-hidden.txt). */
static relay_req *g_comm_req;     /* the fetch in flight */
static char *g_comm_pending;      /* a fetched list waiting for a quiet moment (no fight in hand) */
static int g_comm_wait;           /* opened while empty: 1 enter when it comes, 2 the same from the hub entry */
static struct arena_view *g_other_view;   /* split screen: the other player's place (arena_use_player) */

static void pref_file(char *out, size_t size, const char *name) {
    const char *env = SDL_getenv("ACR_ARENA_FILE");
    if (env && env[0]) { SDL_snprintf(out, size, "%s.%s", env, name); return; }
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%s%s", pref ? pref : "", name);
    SDL_free(pref);
}

/* A code reported on this PC (one per line in community-hidden.txt). */
static int comm_hidden_here(const char *hidden, const char *code) {
    if (!hidden || !code[0]) return 0;
    const size_t n = SDL_strlen(code);
    for (const char *p = hidden; (p = SDL_strstr(p, code)) != NULL; p += n)
        if ((p == hidden || p[-1] == '\n') && (p[n] == '\n' || p[n] == '\r' || p[n] == 0)) return 1;
    return 0;
}

/* Entry i out of the list (the rest move up). */
static void comm_drop_at(int i) {
    if (i < 0 || i >= A.comm.count) return;
    SDL_memmove(&A.comm.e[i], &A.comm.e[i + 1], (size_t)(A.comm.count - i - 1) * sizeof A.comm.e[0]);
    --A.comm.count;
}

/* Reads a list: checked against this import's parts, minus what this PC reported. */
static void comm_apply(const char *text) {
    acr_gen1_community_read(&A.comm, text ? text : "", A.cat);
    char path[1200];
    pref_file(path, sizeof path, "community-hidden.txt");
    char *hidden = SDL_LoadFile(path, NULL);
    for (int i = A.comm.count - 1; i >= 0; --i) if (comm_hidden_here(hidden, A.comm.e[i].code)) comm_drop_at(i);
    SDL_free(hidden);
    for (int i = 0; i < A.comm.count; ++i) acr_gen1_community_foe(&A.comm, i, &A.comm_foe[i]);
    if (A.comm.count || A.comm.dropped)
        SDL_Log("community arena: %d builds, %d left out", A.comm.count, A.comm.dropped);
    for (int i = 0; i < A.comm.logged; ++i) {
        const unsigned why = A.comm.log_why[i];
        SDL_Log("community arena: left out %s:%s%s%s%s%s", A.comm.log_code[i],
                why & ACR_GEN1_COMMUNITY_NO_PART ? " a part this import doesn't have;" : "",
                why & ACR_GEN1_COMMUNITY_ILLEGAL ? " fails the VS START check;" : "",
                why & ACR_GEN1_COMMUNITY_OPTIONS ? " options don't fit;" : "",
                why & ACR_GEN1_COMMUNITY_UNREADABLE ? " not a readable build;" : "",
                why & ACR_GEN1_COMMUNITY_FULL ? " past the first 100;" : "");
    }
}

/* The list (ACR_COMMUNITY_FILE for testing by hand, else the last one
 * fetched, else the one built in) and your record. */
static void comm_load(void) {
    const char *env = SDL_getenv("ACR_COMMUNITY_FILE");
    char path[1200];
    pref_file(path, sizeof path, "community-list.txt");
    char *own = env && env[0] ? SDL_LoadFile(env, NULL) : SDL_LoadFile(path, NULL);
    comm_apply(own ? own : acr_community_list);
    SDL_free(own);
    comm_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    acr_gen1_community_record_read(&A.crec, t);
    SDL_free(t);
    acr_gen1_community_prune(&A.crec, &A.comm);
}

/* ---- ghost pilots' emblem pictures (2026-12-16) ----
 * An AI pilot entry can bring its player's own emblem picture (docs/AI-PILOT.md
 * "Ghost pilots"). The list names it by its check (emblem_pic); the picture
 * itself is fetched once from the relay (GET /v1/emblems/<code>), one at a
 * time while COMMUNITY ARENA is open, checked against that check and kept on
 * this PC (ghost-emblem-<check>.ew), so it shows offline from then on.
 * GRAPHICS > PLAYERS' EMBLEMS HIDE hides these too (the name's emblem then,
 * which for a picture of their own is none). */
static relay_req *g_pic_req;
static uint32_t g_pic_want;                /* the check being fetched */
static struct { uint32_t check, tex; uint8_t tried, failed; } g_pic[ACR_GEN1_COMMUNITY_MAX];
static int g_pic_n;

static void pic_path(char *out, size_t size, uint32_t check) {
    char name[40];
    SDL_snprintf(name, sizeof name, "ghost-emblem-%08x.ew", (unsigned)check);
    pref_file(out, size, name);
}

static int pic_slot(uint32_t check) {
    for (int i = 0; i < g_pic_n; ++i) if (g_pic[i].check == check) return i;
    if (g_pic_n >= ACR_GEN1_COMMUNITY_MAX) return -1;
    SDL_zero(g_pic[g_pic_n]);
    g_pic[g_pic_n].check = check;
    return g_pic_n++;
}

/* Packed bytes -> a texture, only when they are what the list named. */
static uint32_t pic_make(int slot, const uint8_t *data, int len) {
    if (slot < 0 || len <= 0 || acr_emblem_wire_check(data, len) != g_pic[slot].check) return 0;
    g_pic[slot].tex = emblem_wire_texture(data, len);
    return g_pic[slot].tex;
}

/* The picture's texture (0: not here yet, or none). Reads the kept file
 * the first time it is asked for. */
static uint32_t pic_texture(uint32_t check) {
    const int k = check ? pic_slot(check) : -1;
    if (k < 0) return 0;
    if (!g_pic[k].tex && !g_pic[k].tried) {
        g_pic[k].tried = 1;
        char path[1200];
        pic_path(path, sizeof path, check);
        size_t n = 0;
        uint8_t *d = SDL_LoadFile(path, &n);
        if (d && n <= ACR_EMBLEM_WIRE_MAX && !pic_make(k, d, (int)n)) SDL_Log("community arena: kept emblem %08x doesn't match", (unsigned)check);
        SDL_free(d);
    }
    return g_pic[k].tex;
}

/* Each frame while the Community Arena is open: the answer in hand, else
 * the next picture the list names that isn't on this PC. */
static void pic_poll(void) {
    int status = 0;
    const char *body = NULL;
    if (g_pic_req) {
        if (!relay_done(g_pic_req, &status, &body)) return;
        const int k = pic_slot(g_pic_want);
        static char b64[ACR_EMBLEM_WIRE_B64_MAX + 8];
        static uint8_t bytes[ACR_EMBLEM_WIRE_MAX];
        int n = 0;
        if (status == 200 && body) {
            relay_value(body, "emblem", b64, sizeof b64);
            n = acr_emblem_wire_b64_decode(b64, (int)SDL_strlen(b64), bytes, sizeof bytes);
        }
        if (k >= 0 && n > 0 && pic_make(k, bytes, n)) {
            char path[1200];
            pic_path(path, sizeof path, g_pic_want);
            acr_save_file(path, bytes, (size_t)n);
            SDL_Log("community arena: ghost emblem %08x fetched (%d bytes)", (unsigned)g_pic_want, n);
        } else {
            if (k >= 0) g_pic[k].failed = 1;   /* not again this session */
            SDL_Log("community arena: ghost emblem %08x not fetched (status %d)", (unsigned)g_pic_want, status);
        }
        relay_free(g_pic_req);
        g_pic_req = NULL;
        return;
    }
    if (!is_comm(A.v.arena) || !relay_url()[0] || !g_settings.player_emblems) return;
    for (int i = 0; i < A.comm.count; ++i) {
        const uint32_t c = A.comm.e[i].emblem_pic;
        if (!c || pic_texture(c)) continue;
        const int k = pic_slot(c);
        if (k < 0 || g_pic[k].failed) continue;
        char path[64];
        SDL_snprintf(path, sizeof path, "/v1/emblems/%s", A.comm.e[i].code);
        g_pic_want = c;
        g_pic_req = relay_start("GET", path, NULL, NULL);
        if (!g_pic_req) g_pic[k].failed = 1;
        return;
    }
}

/* Community Arena entry `rank`'s emblem: its own picture when it brought
 * one (and PLAYERS' EMBLEMS is SHOW), else the emblem by name. */
static uint32_t comm_emblem(int rank) {
    if (rank < 1 || rank > A.comm.count) return 0;
    const acr_gen1_community_entry *e = &A.comm.e[rank - 1];
    if (e->emblem_pic && g_settings.player_emblems) {
        const uint32_t t = pic_texture(e->emblem_pic);
        if (t) return t;
    }
    return SDL_strncmp(e->b.emblem, "u:", 2) ? emblem_texture(e->b.emblem) : 0;   /* (a "u:" name is only ever its player's own) */
}

/* A Community Arena entry flown by a player's trained pilot: a ghost, shown
 * as AI wherever its name is (owner's rule: players always know it's AI). */
static int comm_is_ghost(int rank) {
    return rank >= 1 && rank <= A.comm.count && A.comm.e[rank - 1].ai_entry;
}

/* Asks the relay for the current list (nothing if one is on its way, no
 * relay is set, or a test list is in use). 1 = asking. */
static int comm_sync_start(void) {
    if (g_comm_req) return 1;
    const char *env = SDL_getenv("ACR_COMMUNITY_FILE");
    if ((env && env[0]) || !relay_url()[0]) return 0;
    g_comm_req = relay_start("GET", "/v1/community", NULL, NULL);
    return g_comm_req != NULL;
}

static int comm_safe_view(const struct arena_view *v) {
    return v->screen == AS_PICK || v->screen == AS_LADDER || v->screen == AS_PROFILE || v->screen == AS_REPORT;
}
static int page_rows(int rows[ROWS_MAX]);
static int cursor_rank(void);
static void scroll_to_cursor(void);
static int enter_row(int row);

/* A view on the Community Arena after the list changed: the cursor stays on
 * the same build if it's still there; an empty list goes back to the arenas. */
static void comm_fix_view(const char *code) {
    if (!is_comm(A.v.arena) || A.v.screen == AS_PICK) return;
    if (!A.comm.count) {
        A.v.screen = AS_PICK;
        A.v.only = 0;
        A.v.cur = ARENA_ROW_COMMUNITY;
        return;
    }
    int at = -1, rows[ROWS_MAX];
    page_rows(rows);   /* (sorted by ranking: the row isn't the entry) */
    for (int i = 0; i < A.comm.count; ++i) if (code[0] && !SDL_strcmp(A.comm.e[rows[i] - 1].code, code)) at = i;
    if (at < 0) {   /* the build in hand left the list: back to the list, nearest row */
        if (A.v.screen != AS_LADDER) A.v.screen = AS_LADDER;
        at = A.v.lcur < A.comm.count ? A.v.lcur : A.comm.count - 1;
    }
    A.v.lcur = at;
    scroll_to_cursor();
}

/* ---- live rankings (2026-12-16, docs/RANKINGS.md "Live rankings") ----
 * The ranks this PC last saw (community-ranks-seen.txt) and this PC's own
 * entries (community-mine.txt). A list whose ranks differ writes a
 * COMMUNITY ARENA notice (acr_gen1_rank_news.h): "X TOOK YOUR #3 SPOT". */
static acr_gen1_rank_mine g_mine;
static int g_mine_loaded;
static relay_req *g_mine_req;            /* asking the relay which entries are ours */
static char *(*g_player_fn)(void);
static Uint64 g_comm_fetched_ms;         /* the last background fetch */

static void mine_load(void) {
    if (g_mine_loaded) return;
    g_mine_loaded = 1;
    char path[1200];
    pref_file(path, sizeof path, "community-mine.txt");
    char *t = SDL_LoadFile(path, NULL);
    acr_gen1_rank_mine_read(&g_mine, t);
    SDL_free(t);
}
static void mine_save(void) {
    char path[1200], text[256];
    pref_file(path, sizeof path, "community-mine.txt");
    const size_t n = acr_gen1_rank_mine_write(&g_mine, text, sizeof text);
    if (n < sizeof text) acr_save_file(path, text, n);
}

/* After a list is in place: a notice if its ranks moved since last time. */
static void comm_news(void) {
    if (!A.comm.ranked || !A.comm.ranked_at[0]) return;
    mine_load();
    static acr_gen1_rank_snap old, now;
    char path[1200];
    pref_file(path, sizeof path, "community-ranks-seen.txt");
    char *t = SDL_LoadFile(path, NULL);
    acr_gen1_rank_snap_read(&old, t);
    SDL_free(t);
    if (!SDL_strcmp(old.at, A.comm.ranked_at)) return;   /* seen these */
    static acr_gen1_rank_news n;
    if (acr_gen1_rank_news_make(&old, &A.comm, &g_mine, &n)) mail_community_news(n.subject, n.body, n.about_you);
    acr_gen1_rank_snap_take(&now, &A.comm);
    static char text[ACR_GEN1_COMMUNITY_MAX * 20 + 64];
    const size_t len = acr_gen1_rank_snap_write(&now, text, sizeof text);
    if (len < sizeof text) acr_save_file(path, text, len);
}

void arena_comm_mine_add(const char *code) {
    mine_load();
    if (acr_gen1_rank_mine_add(&g_mine, code)) { mine_save(); SDL_Log("community arena: %s is one of ours", code); }
}

static int comm_sync_start(void);
static void comm_sync_poll(void);

void arena_comm_online(char *(*player)(void)) {
    g_player_fn = player;
    mine_load();
    comm_news();   /* the list this start has (the last fetched, or the one shipped) */
    g_comm_fetched_ms = SDL_GetTicks();
    if (comm_sync_start()) SDL_Log("community arena: fetching the list in the background");
    const char *id = player ? player() : NULL;
    if (id && id[0] && relay_url()[0] && !(SDL_getenv("ACR_COMMUNITY_FILE") && SDL_getenv("ACR_COMMUNITY_FILE")[0])) {
        char body[64];
        SDL_snprintf(body, sizeof body, "player=%s\n", id);
        g_mine_req = relay_start("POST", "/v1/arena/mine", body, NULL);
    }
}

void arena_comm_idle(void) {
    int status = 0;
    const char *body = NULL;
    if (g_mine_req && relay_done(g_mine_req, &status, &body)) {
        if (status == 200 && body)   /* "code=XXXX-XXXX" a line: this player's entries in the arena */
            for (const char *l = body; *l;) {
                const char *eol = SDL_strchr(l, '\n');
                const size_t n = eol ? (size_t)(eol - l) : SDL_strlen(l);
                if (n > 5 && n < 24 && !SDL_strncmp(l, "code=", 5)) {
                    char c[24];
                    SDL_memcpy(c, l + 5, n - 5);
                    c[n - 5] = 0;
                    arena_comm_mine_add(c);
                }
                l = eol ? eol + 1 : l + n;
            }
        relay_free(g_mine_req);
        g_mine_req = NULL;
    }
    /* a fresh list every 30 minutes while the game is open (the ACR Ranker
     * may have run): the rankings notice comes without opening the arena */
    if (g_player_fn && SDL_GetTicks() - g_comm_fetched_ms > 30u * 60u * 1000u) {
        g_comm_fetched_ms = SDL_GetTicks();
        comm_sync_start();
    }
    comm_sync_poll();
}

/* Each frame: picks up the relay's answer, and puts a new list in place
 * once no one has a Community Arena fight in hand. */
static void comm_sync_poll(void) {
    int status = 0;
    const char *body = NULL;
    if (g_comm_req && relay_done(g_comm_req, &status, &body)) {
        /* a list is empty, comments, or starts with "code=" */
        const int good = status == 200 && body && (!body[0] || body[0] == '#' || !SDL_strncmp(body, "code=", 5));
        if (good) {
            char path[1200];
            pref_file(path, sizeof path, "community-list.txt");
            acr_save_file(path, body, SDL_strlen(body));
            SDL_free(g_comm_pending);
            g_comm_pending = SDL_strdup(body);
        } else {
            SDL_Log("community arena: list not fetched (status %d): keeping the last one", status);
            if (g_comm_wait) say(A.comm.count ? "COULDN'T REACH THE SERVER: SHOWING THE LAST LIST."
                                              : "COULDN'T REACH THE SERVER. TRY AGAIN LATER.");
            g_comm_wait = 0;
        }
        relay_free(g_comm_req);
        g_comm_req = NULL;
    }
    if (!g_comm_pending || !comm_safe_view(&A.v) || (g_other_view && !comm_safe_view(g_other_view))) return;
    char code[ACR_GEN1_COMMUNITY_CODE] = "";
    if (is_comm(A.v.arena) && A.v.screen != AS_PICK) SDL_strlcpy(code, comm_code(cursor_rank()), sizeof code);
    comm_apply(g_comm_pending);
    SDL_free(g_comm_pending);
    g_comm_pending = NULL;
    comm_fix_view(code);
    comm_news();
    if (g_other_view && is_comm(g_other_view->arena) && g_other_view->screen != AS_PICK) {   /* split screen's other player */
        if (!A.comm.count) { g_other_view->screen = AS_PICK; g_other_view->only = 0; }
        else if (g_other_view->lcur >= A.comm.count) { g_other_view->lcur = A.comm.count - 1; g_other_view->screen = AS_LADDER; }
        if (g_other_view->ltop > g_other_view->lcur) g_other_view->ltop = g_other_view->lcur;
    }
    if (g_comm_wait) {   /* opened while it was empty */
        const int from_hub = g_comm_wait == 2;
        g_comm_wait = 0;
        if (A.v.screen == AS_PICK && A.v.cur == ARENA_ROW_COMMUNITY) {
            A.v.message_ms = 0;
            if (A.comm.count) { if (enter_row(ARENA_ROW_COMMUNITY) == 1 && from_hub) A.v.only = 1; }
            else say("NO COMMUNITY BUILDS YET.");
        }
    }
}

/* REPORT on a build's profile: hidden on this PC at once, and the relay
 * told (enough reports from different homes take it down for everyone
 * until the owner looks). */
static void comm_report(int rank) {
    if (rank < 1 || rank > A.comm.count) return;
    char code[ACR_GEN1_COMMUNITY_CODE];
    SDL_strlcpy(code, A.comm.e[rank - 1].code, sizeof code);
    char path[1200];
    pref_file(path, sizeof path, "community-hidden.txt");
    size_t n = 0;
    char *old = SDL_LoadFile(path, &n);
    if (!comm_hidden_here(old, code)) {
        char *t = SDL_malloc(n + 16);
        if (t) {
            if (old) SDL_memcpy(t, old, n);
            if (n && t[n - 1] != '\n') t[n++] = '\n';
            const int k = SDL_snprintf(t + n, 16, "%s\n", code);
            acr_save_file(path, t, n + (size_t)k);
            SDL_free(t);
        }
    }
    SDL_free(old);
    char where[64];
    SDL_snprintf(where, sizeof where, "/v1/builds/%s/report", code);
    relay_req *r = relay_start("POST", where, "why=reported in game\n", NULL);
    if (r) relay_free(r);   /* nothing to wait for: it finishes on its own */
    comm_drop_at(rank - 1);
    for (int i = 0; i < A.comm.count; ++i) acr_gen1_community_foe(&A.comm, i, &A.comm_foe[i]);
    acr_gen1_community_prune(&A.crec, &A.comm);
    comm_save();
    comm_fix_view("");
    SDL_Log("community arena: reported %s%s", code, r ? "" : " (no relay: hidden on this PC only)");
    say(r ? "REPORTED. IT'S HIDDEN HERE AND THE OWNER WILL LOOK AT IT." : "HIDDEN ON THIS PC (NO SERVER TO TELL).");
    A.v.err = 0;
    A.v.message_ms = 5000;   /* long enough to read on a TV */
}

static int g_gate;      /* split screen: confirming asks about player 2 first */
void arena_partner_gate(int on) { g_gate = on; }
/* Split screen's two hubs (multiplayer step 5): each player has their own
 * place on these screens; the waiting player's is kept here. (The ladders
 * are swapped by arena_swap_player, with the saves.) */
void arena_use_player(int who) {
    static struct arena_view other;   /* starts on the first screen */
    static int now;
    g_other_view = &other;
    who = who ? 1 : 0;
    if (who == now) return;
    const struct arena_view t = A.v;
    A.v = other; other = t;
    now = who;
}
void arena_set_pin(const char *label) {
    SDL_strlcpy(A.v.pin, label ? label : "", sizeof A.v.pin);
    if (!A.v.pin[0]) A.v.pin_on = 0;
}
/* The pinned listing takes the input while the cursor is on it. */
static int pin_input(garage_action a, int at_top, arena_command *out) {
    if (!A.v.pin[0] || (A.v.screen != AS_PICK && A.v.screen != AS_LADDER)) { A.v.pin_on = 0; return 0; }
    if (!A.v.pin_on) {
        if (a == GA_UP && at_top) { A.v.pin_on = 1; return 1; }
        return 0;
    }
    if (a == GA_DOWN || a == GA_UP) { A.v.pin_on = 0; return 1; }
    if (a == GA_OK) { *out = AC_READY; return 1; }
    if (a == GA_CANCEL) { A.v.pin_on = 0; return 0; }   /* B still leaves as usual */
    A.v.snd = -3;
    return 1;
}
static void vs_start(void);
void arena_go(void) { vs_start(); A.v.screen = AS_VS; }
static int g_swapped;   /* split screen: A.s is player 2's ladder just now */
static acr_gen1_arena g_other;
static int g_other_set;

static void save(void) {
    if (g_swapped) return;   /* player 2's ladder goes in player 2's save only */
    static char text[32768];
    char path[1200];
    const size_t n = acr_gen1_arena_write(&A.s, text, sizeof text);
    file_path(path, sizeof path);
    if (n < sizeof text) acr_save_file(path, text, n);
}

static void load(void) {
    char path[1200];
    file_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    acr_gen1_arena s;
    if (t && acr_gen1_arena_read(&s, t)) {
        A.s = s;
        if (acr_gen1_arena_sync(&A.s, &A.w)) save();
    } else {
        acr_gen1_arena_new(&A.s, &A.w);
    }
    SDL_free(t);
}

static const char *part_name(int cat, int index);
static void ac2_hide_absent(void);

int arena_late_prizes(void) {
    acr_gen1_arena_payout p;
    if (!A.h || !acr_gen1_arena_late_prizes(&A.s, &A.w, A.h, &p)) return 0;
    char body[400];
    SDL_snprintf(body, sizeof body,
                 "YOU BEAT EVERY CHAMPION ARENA OPPONENT IN AN EARLIER BUILD, BUT ITS PRIZE "
                 "NEVER REACHED YOUR GARAGE.\n\n%s IS IN YOUR GARAGE NOW.", part_name(p.part_cat, p.part_index));
    mail_system("CHAMPION ARENA PRIZE", body);
    SDL_Log("arena: late Champion prize: category %d part %d", p.part_cat, p.part_index);
    save();
    return 1;
}

/* ---- arena seasons (2026-12-17; docs/SEASONS.md, acr_gen1_season.h) ----
 * A season a calendar month (UTC) for the Community Arena, ACR ARENA and ACR
 * DEEP LEAGUE. ACR_SEASON_NOW=YYYYMM[DD] pretends it is that date (testing);
 * ACR_NO_SEASONS=1 turns the close (prizes, ladder restart) off. */
static int season_today(int *year, int *month, int *day) {
    const char *env = SDL_getenv("ACR_SEASON_NOW");
    if (env && SDL_strlen(env) >= 6) {
        const long v = SDL_strtol(env, NULL, 10);
        const int has_day = SDL_strlen(env) >= 8;
        *year = (int)(has_day ? v / 10000 : v / 100);
        *month = (int)(has_day ? v / 100 % 100 : v % 100);
        *day = has_day ? (int)(v % 100) : 1;
        return acr_gen1_season_key(*year, *month) != 0;
    }
    SDL_Time t = 0;
    SDL_DateTime d;
    if (!SDL_GetCurrentTime(&t) || !SDL_TimeToDateTime(t, &d, false)) return 0;
    *year = d.year; *month = d.month; *day = d.day;
    return 1;
}
static uint32_t season_now(void) {
    int y, m, d;
    return season_today(&y, &m, &d) ? acr_gen1_season_key(y, m) : 0;
}
/* Days left in this season, today included. */
static int season_days_left(void) {
    int y, m, d;
    if (!season_today(&y, &m, &d)) return 0;
    static const int k_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int n = k_days[(m - 1) % 12];
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) n = 29;
    return n - d + 1 < 1 ? 1 : n - d + 1;
}
/* Your best AC's place in the Community Arena rankings now (0 none). */
static int season_my_comm_rank(void) {
    mine_load();
    int best = 0;
    for (int i = 0; i < A.comm.count; ++i)
        if (A.comm.e[i].rank && acr_gen1_rank_mine_has(&g_mine, A.comm.e[i].code) && (!best || A.comm.e[i].rank < best))
            best = A.comm.e[i].rank;
    return best;
}
static int season_k(int a) {
    return is_comm(a) ? ACR_GEN1_SEASON_COMM : a == ACR_GEN1_ARENA_ACR ? ACR_GEN1_SEASON_ACR
         : a == ACR_GEN1_ARENA_ACR2 ? ACR_GEN1_SEASON_DEEP : -1;
}

/* The close's mail: each arena's finish, prizes, titles, emblems, the new season. */
static void season_mail(const acr_gen1_season_close *c) {
    char old_[16], new_[16], subject[48], line[160], cs[24];
    static char body[2400];
    acr_gen1_season_name(c->old_key, old_, sizeof old_);
    acr_gen1_season_name(c->new_key, new_, sizeof new_);
    SDL_snprintf(subject, sizeof subject, "%s SEASON RESULTS", old_);
    body[0] = 0;
    SDL_snprintf(line, sizeof line, "THE %s ARENA SEASON IS OVER.\n\n", old_);
    SDL_strlcat(body, line, sizeof body);
    for (int k = 0; k < ACR_GEN1_SEASON_ARENAS; ++k) {
        const acr_gen1_season_award *w = NULL;
        for (int i = 0; i < c->awards; ++i) if (c->award[i].arena == k) w = &c->award[i];
        if (k == ACR_GEN1_SEASON_COMM) SDL_snprintf(line, sizeof line, "%s: %d BUILDS BEATEN", acr_gen1_season_arena_name(k), c->best[k]);
        else if (c->best[k]) SDL_snprintf(line, sizeof line, "%s: BEST RANK %d, %d WINS", acr_gen1_season_arena_name(k), c->best[k], c->wins[k]);
        else SDL_snprintf(line, sizeof line, "%s: %d WINS", acr_gen1_season_arena_name(k), c->wins[k]);
        SDL_strlcat(body, line, sizeof body);
        if (w) {
            num((long)acr_gen1_season_prize(k, w->tier), cs, sizeof cs);
            SDL_snprintf(line, sizeof line, "\n  %s  +%s C\n", acr_gen1_season_tier_name(k, w->tier), cs);
        } else SDL_snprintf(line, sizeof line, "\n  NO PRIZE\n");
        SDL_strlcat(body, line, sizeof body);
    }
    for (int i = 0; i < c->awards; ++i)
        if (c->award[i].arena == ACR_GEN1_SEASON_TOP) {
            num((long)acr_gen1_season_prize(ACR_GEN1_SEASON_TOP, c->award[i].tier), cs, sizeof cs);
            SDL_snprintf(line, sizeof line, "TOP RAVEN: YOUR AC HELD #%d IN THE COMMUNITY RANKINGS\n  +%s C\n",
                         c->award[i].place, cs);
            SDL_strlcat(body, line, sizeof body);
        }
    if (c->credits) {
        num((long)c->credits, cs, sizeof cs);
        SDL_snprintf(line, sizeof line, "\nPAID INTO YOUR GARAGE: %s C\n", cs);
        SDL_strlcat(body, line, sizeof body);
    }
    int titles = 0, emblems = 0;
    for (int i = 0; i < c->awards; ++i) {
        char t[64];
        acr_gen1_season_title(&c->award[i], t, sizeof t);
        if (!t[0]) continue;
        if (!titles++) SDL_strlcat(body, "\nTITLES WON:\n", sizeof body);
        SDL_snprintf(line, sizeof line, "  %s\n", t);
        SDL_strlcat(body, line, sizeof body);
        if (acr_gen1_season_emblem_id(&c->award[i], NULL, 0)) ++emblems;
    }
    if (emblems) {
        SDL_snprintf(line, sizeof line, "\n%d SEASON EMBLEM%s: GARAGE > EMBLEM > WON.\n", emblems, emblems == 1 ? "" : "S");
        SDL_strlcat(body, line, sizeof body);
    }
    SDL_snprintf(line, sizeof line, "\nTHE %s SEASON HAS BEGUN.\n", new_);
    SDL_strlcat(body, line, sizeof body);
    if (c->reset_mask) {
        SDL_snprintf(line, sizeof line, "%s%s%s: A NEW LADDER, YOU START AT THE BOTTOM. ",
                     c->reset_mask & (1 << ACR_GEN1_SEASON_ACR) ? "ACR ARENA" : "",
                     (c->reset_mask & 6) == 6 ? " AND " : "",
                     c->reset_mask & (1 << ACR_GEN1_SEASON_DEEP) ? "DEEP LEAGUE" : "");
        SDL_strlcat(body, line, sizeof body);
    }
    SDL_snprintf(line, sizeof line, "THE FIRST WIN THIS SEASON OVER AN AC YOU HAVE BEATEN BEFORE PAYS %d%% OF ITS PRIZE.\n"
                 "ARENA > SEASON (Y ON THE LIST) SHOWS YOUR STANDING.", ACR_GEN1_SEASON_PURSE_PCT);
    SDL_strlcat(body, line, sizeof body);
    mail_system(subject, body);
    mail_game_arrived("ARENA SEASON");   /* NEW MAIL over the hub */
    SDL_Log("arena season: %s closed, %d awards, %u credits, ladders reset 0x%x", old_, c->awards, (unsigned)c->credits,
            (unsigned)c->reset_mask);
}

int arena_season_check(void) {
    if (!A.ok || g_swapped) return 0;
    const char *off = SDL_getenv("ACR_NO_SEASONS");
    if (off && off[0] == '1') return 0;
    const uint32_t now = season_now();
    if (!now || A.s.season.key == now) return 0;
    const uint32_t was = A.s.season.key;
    acr_gen1_season_close c;
    const int closed = acr_gen1_season_roll(&A.s, now, season_my_comm_rank(), &c);
    if (!closed) {   /* the first season (or the clock went back): counting starts */
        save();
        SDL_Log("arena season: %u started (was %u)", (unsigned)now, (unsigned)was);
        return 0;
    }
    if (c.credits && A.h) {
        int64_t cr = (int64_t)A.h->credits + c.credits;
        A.h->credits = (int32_t)(cr > ACR_GEN1_ARENA_CREDITS_MAX ? ACR_GEN1_ARENA_CREDITS_MAX : cr);
    }
    save();
    if (c.awards || c.reset_mask) season_mail(&c);
    else SDL_Log("arena season: %u closed quietly", (unsigned)c.old_key);
    return c.credits != 0;
}

int arena_season_emblems(char out[][40], int max) {
    int n = 0;
    for (int i = A.s.season.nlog - 1; i >= 0 && n < max; --i)
        if (acr_gen1_season_emblem_id(&A.s.season.log[i], out[n], 40)) ++n;
    return n;
}

int arena_season_titles(char out[][64], int max) {
    int n = 0;
    for (int i = A.s.season.nlog - 1; i >= 0 && n < max; --i) {
        acr_gen1_season_title(&A.s.season.log[i], out[n], 64);
        if (out[n][0]) ++n;
    }
    return n;
}

void arena_season_headline(char *out, size_t size) {
    if (!out || !size) return;
    char when[16];
    acr_gen1_season_name(A.s.season.key ? A.s.season.key : season_now(), when, sizeof when);
    const int d = season_days_left();
    const int me = acr_gen1_arena_rank(&A.s, ACR_GEN1_ARENA_ACR);
    if (me && me < A.s.a[ACR_GEN1_ARENA_ACR].places)
        SDL_snprintf(out, size, "ARENA SEASON %s: %d DAY%s LEFT. YOU: ACR ARENA #%d", when, d, d == 1 ? "" : "S", me);
    else SDL_snprintf(out, size, "ARENA SEASON %s: %d DAY%s LEFT", when, d, d == 1 ? "" : "S");
}

size_t arena_write_text(char *buf, size_t size) { return acr_gen1_arena_write(&A.s, buf, size); }

int arena_read_text(const char *text) {
    acr_gen1_arena s;
    if (!text || !acr_gen1_arena_read(&s, text)) return 0;
    A.s = s;
    acr_gen1_arena_sync(&A.s, &A.w);
    save();
    ac2_hide_absent();
    acr_hide_absent();
    return 1;
}

/* ---- setup ---- */

static int stage_exists(int id) {
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/stages/%d", A.import_dir, id);
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

static int stage_now(void) {
    for (int i = 0; i < A.nstages; ++i) if (stage_list_fight[A.stages[i]] == A.s.stage) return A.s.stage;
    return A.nstages ? stage_list_fight[A.stages[0]] : 27;
}

/* The stages a fight against `rank` may be on (into A.ask): every stage
 * this import has, but a Community Arena entry whose pilot lists the stages
 * it has fight data for gets only those (an empty list: any). Returns the
 * count (0: none of its stages are in this import). */
static int ask_stages(int rank) {
    const uint8_t *only = NULL;
    int nonly = 0;
    if (is_comm(A.v.arena) && rank >= 1 && rank <= A.comm.count) {
        only = A.comm.e[rank - 1].stage;
        nonly = A.comm.e[rank - 1].nstage;
    }
    uint8_t acr_only[1];
    if (is_acr(A.v.arena)) {   /* each class fights on its own stage */
        const int st = acr_stage_of(A.v.arena, acr_gen1_arena_holder(&A.s, A.v.arena, rank));
        if (st) { acr_only[0] = (uint8_t)st; only = acr_only; nonly = 1; }
    }
    A.nask = 0;
    for (int i = 0; i < A.nstages; ++i)
        if (acr_gen1_arena_stage_ok(only, nonly, stage_list_fight[A.stages[i]])) A.ask[A.nask++] = A.stages[i];
    return A.nask;
}

/* The stage now picked for the challenge window: the remembered one when
 * it's offered, else the first offered. */
static int ask_now(void) {
    const int id = stage_now();
    for (int i = 0; i < A.nask; ++i) if (stage_list_fight[A.ask[i]] == id) return id;
    return A.nask ? stage_list_fight[A.ask[0]] : id;
}

static const char *stage_name(int id) {
    if (id >= 1150 && id <= 1157) {   /* [Gen2] Armored Core 2's arenas (stage ids 1000 + file) */
        static char n_[24];
        SDL_snprintf(n_, sizeof n_, "AC2 ARENA %d", id - 1149);
        return n_;
    }
    return stage_list_name(id);
    return "STAGE";
}

/* Test switch: ACR_ARENA_HIDE="0:12,5:3" takes (arena : disc rank) out of
 * the list, as a mission kill does (disc rank = the rank on a new game).
 * Kept in arena.toml. (ACR_ARENA_ABSENT, its old name, still works.) */
static void hide_from_env(void) {
    const char *e = SDL_getenv("ACR_ARENA_HIDE");
    if (!e) e = SDL_getenv("ACR_ARENA_ABSENT");
    if (!e) return;
    int changed = 0;
    while (*e) {
        char *end;
        const long a = SDL_strtol(e, &end, 10);
        if (end == e || *end != ':') break;
        e = end + 1;
        const long d = SDL_strtol(e, &end, 10);
        if (end == e) break;
        e = end;
        const int was = a >= 0 && a < ACR_GEN1_ARENA_COUNT && d >= 1 && d <= ACR_GEN1_ARENA_PLACES ? A.s.a[a].hidden[d - 1] : 1;
        if (!was && acr_gen1_arena_hide(&A.s, (int)a, (int)d)) changed = 1;
        while (*e == ',' || *e == ' ') ++e;
    }
    if (changed) save();
}

/* Nine-Ball (MoA Arena rank 1, owner 2026-11-30). Master of Arena never
 * lets the player fight him in the arena (story only), so the disc's record
 * for rank 1 doesn't carry his real AC: the wrong model loaded. Here he gets
 * his story build by part name, with the QX-9009 FCS (in place of TRYX-QUAD:
 * it suits his weapons), his colours, the hard ACR UTILITY brain, and his
 * theme "9" (arena_fight_song). Parts the import doesn't have keep the
 * disc's. Revert: delete this block and its two nineball_fix() calls. */
static int g_nineball_stage = 27;   /* his stage, whatever the picker says: Green Silo for now (owner, 2026-11-30) */
static int g_nineball_song = 54;   /* XA id; MoA Final Mission msg 118 "B54" (sound-map.md 7): confirmed by ear (owner, 2026-11-30) */

static int part_by_name(int cat, const char *want) {
    for (int i = 0; A.names && i < ACR_GEN1_PART_MAX; ++i)
        if (A.names[cat][i][0] && !SDL_strcasecmp(A.names[cat][i], want)) return i;
    SDL_Log("arena: Nine-Ball's %s isn't in the import; keeping the disc's part", want);
    return -1;
}

static void nineball_fix(void) {
    static const struct { int slot, cat; const char *name; } k_build[] = {
        { SLOT_HEAD, ACR_GEN1_CAT_HEAD, "HD-X1487" },
        { SLOT_CORE, ACR_GEN1_CAT_CORE, "XCL-01" },
        { SLOT_ARMS, ACR_GEN1_CAT_ARMS, "AN-K1" },
        { SLOT_LEGS, ACR_GEN1_CAT_LEGS, "LN-1001B" },
        { SLOT_GEN, ACR_GEN1_CAT_GENERATOR, "GBG-10000" },
        { SLOT_FCS, ACR_GEN1_CAT_FCS, "QX-9009" },
        { SLOT_BOOSTER, ACR_GEN1_CAT_BOOSTER, "B-VR-33" },
        { SLOT_BACK_L, ACR_GEN1_CAT_BACK, "WC-GN230" },
        { SLOT_BACK_R, ACR_GEN1_CAT_BACK, "WM-S40/2" },
        { SLOT_BLADE, ACR_GEN1_CAT_BLADE, "LS-2001" },
        { SLOT_HAND, ACR_GEN1_CAT_HAND, "WG-XP2000" },
    };
    /* base, optional, detail, joint */
    static const uint8_t k_paint[4][3] = { { 36, 10, 10 }, { 12, 12, 12 }, { 44, 12, 12 }, { 8, 8, 8 } };
    for (int i = 0; i < A.w.foes; ++i) {
        acr_gen1_rogue_foe *f = &A.roster[i];
        if (f->arena != ACR_GEN1_ARENA_MOA || f->rank != 1) continue;
        for (size_t k = 0; k < SDL_arraysize(k_build); ++k) {
            const int at = part_by_name(k_build[k].cat, k_build[k].name);
            if (at >= 0) f->parts[k_build[k].slot] = (uint8_t)at;
        }
        SDL_memcpy(f->colours, k_paint, sizeof f->colours);
        f->ai.brain = ACR_GEN1_BRAIN_UTILITY;
        f->ai.rebel = 9;   /* full Human PLUS (owner, 2026-11-30) */
        /* More aggressive, lock held (owner, 2026-11-30): top skill = no aim
         * error and 90 ms reactions, so his sight stays on the target; keen
         * to shoot, waits for full locks, fights close, flies, blades. */
        f->ai.preset = ACR_GEN1_AI_CUSTOM;
        f->ai.skill = 100;
        f->ai.slider[ACR_GEN1_AI_SHOOT] = 100;
        f->ai.slider[ACR_GEN1_AI_LOCK] = 100;
        f->ai.slider[ACR_GEN1_AI_RANGE] = 55;   /* best at mid range, fine at long (owner) */
        f->ai.slider[ACR_GEN1_AI_FLY] = 25;     /* on the ground or low-mid height (owner) */
        f->ai.slider[ACR_GEN1_AI_AVOID] = 70;
        f->ai.slider[ACR_GEN1_AI_BLADE] = 70;
        /* Every option part that helps him (owner, 2026-11-30), no slot cost
         * (opponents get them free). Left out: SP-M/AUTO (not with Human
         * PLUS) and SP-MODERN. Over the core's limits is fine (owner). */
        f->options = ACR_GEN1_OPTION_RADAR | ACR_GEN1_OPTION_JAMMER | ACR_GEN1_OPTION_BALANCER | ACR_GEN1_OPTION_ABSORBER |
                     ACR_GEN1_OPTION_BALANCER_RE | ACR_GEN1_OPTION_CHARGE_EXPANDER | ACR_GEN1_OPTION_FCS_ACCEL |
                     ACR_GEN1_OPTION_SHELL_SCREEN | ACR_GEN1_OPTION_ENERGY_SCREEN | ACR_GEN1_OPTION_RAPID_CHARGE |
                     ACR_GEN1_OPTION_ENERGY_AMP | ACR_GEN1_OPTION_ENERGY_REDUCE;
        f->karasawa = 0;
    }
}

/* The opponent of the fight in hand (a disc opponent or a community build). */
static const acr_gen1_rogue_foe *fight_foe(void) {
    if (is_comm(A.v.fight_arena)) return A.v.fight_disc >= 1 && A.v.fight_disc <= A.comm.count ? &A.comm_foe[A.v.fight_disc - 1] : NULL;
    return acr_gen1_arena_foe(&A.w, A.v.fight_arena, A.v.fight_disc);
}

int arena_fight_options(void) {
    /* Every arena opponent fits its own option parts from the disc data (owner, 2026-11-30);
     * a community build its uploaded ones. */
    const acr_gen1_rogue_foe *f = fight_foe();
    return f ? f->options : -1;
}

int arena_fight_no_overdrain(void) {
    const acr_gen1_rogue_foe *f = fight_foe();
    return f && f->arena == ACR_GEN1_ARENA_MOA && f->rank == 1;   /* Nine-Ball */
}

int arena_fight_song(void) {
    const acr_gen1_rogue_foe *f = fight_foe();
    return f && f->arena == ACR_GEN1_ARENA_MOA && f->rank == 1 ? g_nineball_song : -1;
}

/* A community build keeps its whole CHANGE COLOR paint (each body part its
 * own colours), not just the 4 colours a disc opponent has. */
int arena_fight_paint(uint8_t out[4][4][3]) {
    if (!is_comm(A.v.fight_arena) || A.v.fight_disc < 1 || A.v.fight_disc > A.comm.count) return 0;
    SDL_memcpy(out, A.comm.e[A.v.fight_disc - 1].b.paint, sizeof A.comm.e[0].b.paint);
    return 1;
}

/* The Community Arena's builds for MAIL's COMMUNITY ARENA thank-you thread
 * (mail.h, owner 2026-12-03). */
static int mc_count(void) { return A.comm.count; }
static void mc_get(int i, const char **code, const char **pilot, const char **ac) {
    if (i < 0 || i >= A.comm.count) return;
    *code = A.comm.e[i].code;
    *pilot = A.comm.e[i].b.pilot_name;
    *ac = A.comm.e[i].b.ac_name;
}
static int mc_picture(const char *code, float x, float y, float w, float h) {
    for (int i = 0; i < A.comm.count; ++i) {
        if (SDL_strcmp(A.comm.e[i].code, code)) continue;
        const acr_gen1_rogue_foe *f = &A.comm_foe[i];
        int parts[SLOT_COUNT];
        for (int k = 0; k < SLOT_COUNT; ++k) parts[k] = f->parts[k];
        if (g_draw_paint)
            g_draw_paint(parts, (const uint8_t (*)[4][3])A.comm.e[i].b.paint, x, y, w, h, 1.0f, profile_yaw(parts), 0, 1.0f);
        else draw_ac_picture(parts, f->colours, x, y, w, h);
        return 1;
    }
    return 0;
}
const mail_community *arena_mail_community(void) {
    static const mail_community k = { mc_count, mc_get, mc_picture };
    return &k;
}

/* ---- [Gen2] Armored Core 2's arena (roadmap step 4) ----
 * Its Ravens are the ones acr-import built in gen2/ac2/arena/RR-<pilot>/
 * (raven.toml, ai.toml; docs/research/gen2-arena.md), listed in acs.toml.
 * Each becomes an arena opponent of ACR_GEN1_ARENA_AC2 at its starting rank
 * (1-49, the player starts at 50), flown by its own pilot (ai.toml). Its
 * "parts" only say which Gen 2 AC it is (GEN2_FOE_MARK, roster index):
 * main.c draws and fights it as GEN 2 TEST does. A rank the import has no
 * Raven for (13, Stoic, for now) gets a stand-in that is kept out of the
 * list, so the ladder still has its 50 places. Gen 2 builds only. */
#define AC2_PLACES 50

static const char *toml_str(const char *t, const char *key, char *out, size_t size) {
    out[0] = 0;
    const size_t n = SDL_strlen(key);
    for (const char *p = t; p && *p; p = SDL_strchr(p, '\n'), p = p ? p + 1 : NULL) {
        if (SDL_strncmp(p, key, n) || (p[n] != ' ' && p[n] != '=')) continue;
        const char *q = SDL_strchr(p, '"');
        const char *e = SDL_strchr(p, '\n');
        if (!q || (e && q > e)) return NULL;
        ++q;
        size_t k = 0;
        while (*q && *q != '"' && *q != '\n' && k + 1 < size) out[k++] = *q++;
        out[k] = 0;
        return out;
    }
    return NULL;
}

static long toml_num(const char *t, const char *key, long fallback) {
    const size_t n = SDL_strlen(key);
    for (const char *p = t; p && *p; p = SDL_strchr(p, '\n'), p = p ? p + 1 : NULL) {
        if (SDL_strncmp(p, key, n) || (p[n] != ' ' && p[n] != '=')) continue;
        const char *q = p + n;
        while (*q == ' ' || *q == '=') ++q;
        return *q >= '0' && *q <= '9' ? SDL_strtol(q, NULL, 10) : fallback;
    }
    return fallback;
}

/* raven.toml's about = """...""": the lines joined with spaces, upper case
 * (the arena's font). */
static void toml_about(const char *t, char *out, size_t size) {
    out[0] = 0;
    const char *p = SDL_strstr(t, "about = \"\"\"");
    if (!p) return;
    p += 11;
    const char *e = SDL_strstr(p, "\"\"\"");
    size_t k = 0;
    int space = 1;
    for (; *p && p != e && k + 1 < size; ++p) {
        const char c = *p == '\n' || *p == '\r' || *p == '\t' ? ' ' : *p;
        if (c == ' ') { if (!space) out[k++] = ' '; space = 1; continue; }
        out[k++] = (char)SDL_toupper((unsigned char)c);
        space = 0;
    }
    while (k && out[k - 1] == ' ') --k;
    out[k] = 0;
}

/* [Gen2] An AC2 Raven's words as on the disc, for the AC2-look profile:
 * mixed case, the disc's line breaks kept (f->about is the one-line,
 * upper-case copy the other screens use). By disc rank. */
static char g_ac2_about[ACR_GEN1_ARENA_PLACES][640];

static void toml_about_lines(const char *t, char *out, size_t size) {
    out[0] = 0;
    const char *p = SDL_strstr(t, "about = \"\"\"");
    if (!p) return;
    p += 11;
    while (*p == '\n' || *p == '\r') ++p;
    const char *e = SDL_strstr(p, "\"\"\"");
    size_t k = 0;
    for (; *p && p != e && k + 1 < size; ++p) if (*p != '\r') out[k++] = *p == '\t' ? ' ' : *p;
    while (k && (out[k - 1] == '\n' || out[k - 1] == ' ')) --k;
    out[k] = 0;
}

static int ac2_add_foes(acr_gen1_rogue_foe *out, int max) {
    SDL_zeroa(A.ac2_absent);
    if (!ACR_GEN2 || max < AC2_PLACES - 1) return 0;
    uint8_t have[AC2_PLACES];
    SDL_zeroa(have);
    int n = 0;
    const int count = gen2_roster_load(A.import_dir);
    for (int i = 0; i < count && i < 255; ++i) {
        const char *dir = gen2_roster_dir(i);
        if (!dir || SDL_strncmp(dir, "arena/", 6)) continue;
        char path[1400];
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/%s/raven.toml", A.import_dir, dir);
        char *t = SDL_LoadFile(path, NULL);
        if (!t) continue;
        const long rank = toml_num(t, "rank", 0);
        if (rank < 1 || rank >= AC2_PLACES || have[rank]) { SDL_free(t); continue; }
        acr_gen1_rogue_foe *f = &out[n++];
        SDL_zerop(f);
        f->arena = ACR_GEN1_ARENA_AC2;
        f->rank = (uint8_t)rank;
        f->entries = AC2_PLACES;
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) f->parts[k] = ACR_GEN1_NO_PART;
        f->parts[0] = GEN2_FOE_MARK;
        f->parts[1] = (uint8_t)i;
        for (int c = 0; c < 4; ++c) f->colours[c][0] = f->colours[c][1] = f->colours[c][2] = 128;
        char s_[64];
        toml_str(t, "pilot", s_, sizeof s_);
        SDL_strlcpy(f->pilot, s_, sizeof f->pilot);
        toml_str(t, "ac", s_, sizeof s_);
        SDL_strlcpy(f->ac, s_, sizeof f->ac);
        for (char *c = f->pilot; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        for (char *c = f->ac; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
        /* AC2 pays its prize x 100 on the first win (SLUS 0x253bd8) */
        f->prize_money = (uint32_t)toml_num(t, "prize", 0) * 100u;
        f->prize_part = 255;   /* record +0xA0: none on the USA disc */
        toml_about(t, f->about, sizeof f->about);
        toml_about_lines(t, g_ac2_about[rank], sizeof g_ac2_about[rank]);
        SDL_free(t);
        acr_gen1_ai_preset(&f->ai, ACR_GEN1_AI_BALANCED);   /* its own pilot when ai.toml reads */
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/%s/ai.toml", A.import_dir, dir);
        char *ai = SDL_LoadFile(path, NULL);
        if (ai) {
            acr_gen1_ai_profile p_ = f->ai;
            p_.preset = ACR_GEN1_AI_CUSTOM;
            if (acr_gen1_ai_parse(&p_, ai)) f->ai = p_;
            SDL_free(ai);
        }
        f->ai.rebel = 0;   /* no Human PLUS */
        have[rank] = 1;
    }
    if (!n) return 0;
    for (int r = 1; r < AC2_PLACES && n < max; ++r) {   /* stand-ins, out of the list */
        if (have[r]) continue;
        acr_gen1_rogue_foe *f = &out[n++];
        SDL_zerop(f);
        f->arena = ACR_GEN1_ARENA_AC2;
        f->rank = (uint8_t)r;
        f->entries = AC2_PLACES;
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) f->parts[k] = ACR_GEN1_NO_PART;
        f->parts[0] = GEN2_FOE_MARK;
        f->parts[1] = 255;
        f->prize_part = 255;
        SDL_strlcpy(f->pilot, "?", sizeof f->pilot);
        A.ac2_absent[r] = 1;
        SDL_Log("arena: AC2 arena rank %d has no Raven in this import: kept out of the list", r);
    }
    return n;
}

/* After the standings are read: a Raven the import couldn't build is out of
 * the list, one it has is in (a re-import may have added him). */
static void ac2_hide_absent(void) {
    acr_gen1_arena_ladder *l = &A.s.a[ACR_GEN1_ARENA_AC2];
    int changed = 0;
    for (int d = 1; d < l->places && d < AC2_PLACES; ++d)
        if (l->hidden[d - 1] != A.ac2_absent[d]) { l->hidden[d - 1] = A.ac2_absent[d]; changed = 1; }
    if (changed) save();
}

/* ---- ACR ARENA and ACR DEEP LEAGUE (owner, 2026-12-15; docs/ACR-ARENA.md) ----
 * 98 original ACs, two leagues of seven classes, read from acr-arena.txt
 * (built in). Parts are named, found in this import's catalogue; an AC with a
 * part the import lacks, or whose build fails the VS START check here, stays
 * on the ladder out of the list (hidden), so the ladder keeps its places.
 * A class names its stage and one to use when the first isn't imported
 * (a Phantasma stage with only Master of Arena imported). */

static int is_acr(int a) { return a == ACR_GEN1_ARENA_ACR || a == ACR_GEN1_ARENA_ACR2; }
static acr_league *acr_of(int a) { return is_acr(a) ? &A.acr[a - ACR_GEN1_ARENA_ACR] : NULL; }

static const char *acr_field(const char *line, const char *end, int n, char *out, size_t size) {
    /* the n-th '|' separated field of line..end, trimmed */
    const char *s = line;
    for (int i = 0; i < n; ++i) {
        while (s < end && *s != '|') ++s;
        if (s >= end) { out[0] = 0; return NULL; }
        ++s;
    }
    const char *e = s;
    while (e < end && *e != '|') ++e;
    while (s < e && (*s == ' ' || *s == '\t')) ++s;
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) --e;
    size_t k = (size_t)(e - s);
    if (k >= size) k = size - 1;
    SDL_memcpy(out, s, k);
    out[k] = 0;
    return out;
}

static void acr_rgb(const char *s, uint8_t out[3]) {
    for (int c = 0; c < 3; ++c) {
        const long v = SDL_strtol(s, (char **)&s, 10);
        out[c] = (uint8_t)(v < 0 ? 0 : v > 64 ? 64 : v);
        if (*s == ',') ++s;
    }
}

static int acr_part(int cat, const char *name) {
    if (!SDL_strcmp(name, "-")) return ACR_GEN1_NO_PART;
    for (int i = 0; A.names && i < ACR_GEN1_PART_MAX; ++i)
        if (A.names[cat][i][0] && !SDL_strcasecmp(A.names[cat][i], name)) return i;
    return -1;
}

static int acr_option_bit(const char *name) {
    static const char *const k[] = { "SP-MAW", "SP-JAM", "SP-M/AUTO", "SP-ABS", "SP-SAP", "SP-CND-K", "SP-AXL",
                                     "SP-S/SCR", "SP-E/SCR", "SP-EH", "SP-E+", "SP-DEtq", "SP-ABS_Re" };
    for (int i = 0; i < (int)SDL_arraysize(k); ++i) if (!SDL_strcasecmp(k[i], name)) return i;
    return -1;
}

static void acr_copy(char *out, size_t size, const char *v, const char *end) {
    size_t k = (size_t)(end - v);
    if (k >= size) k = size - 1;
    SDL_memcpy(out, v, k);
    out[k] = 0;
}

/* One AC's "key = value" line into f (the ac line itself is read by the caller). */
static void acr_line(acr_league *L, acr_gen1_rogue_foe *f, const char *key, const char *v, const char *end, int *bad) {
    char s_[208];
    const int rank = f->rank;
    if (!SDL_strcmp(key, "build")) {
        static const int slot[11] = { SLOT_HEAD, SLOT_CORE, SLOT_ARMS, SLOT_LEGS, SLOT_GEN, SLOT_FCS, SLOT_BOOSTER,
                                      SLOT_BACK_L, SLOT_BACK_R, SLOT_BLADE, SLOT_HAND };
        static const int cat[11] = { ACR_GEN1_CAT_HEAD, ACR_GEN1_CAT_CORE, ACR_GEN1_CAT_ARMS, ACR_GEN1_CAT_LEGS,
                                     ACR_GEN1_CAT_GENERATOR, ACR_GEN1_CAT_FCS, ACR_GEN1_CAT_BOOSTER, ACR_GEN1_CAT_BACK,
                                     ACR_GEN1_CAT_BACK, ACR_GEN1_CAT_BLADE, ACR_GEN1_CAT_HAND };
        for (int k = 0; k < 11; ++k) {
            if (!acr_field(v, end, k, s_, sizeof s_)) { *bad = 1; return; }
            const int at = acr_part(cat[k], s_);
            if (at < 0) { SDL_Log("arena: %s rank %d: %s isn't in this import", acr_gen1_arena_name(f->arena), rank, s_); *bad = 1; continue; }
            f->parts[slot[k]] = (uint8_t)at;
        }
    } else if (!SDL_strcmp(key, "options")) {
        const char *s = v;
        while (s < end) {
            while (s < end && *s == ' ') ++s;
            const char *e = s;
            while (e < end && *e != ' ' && *e != '\r') ++e;
            if (e > s && (size_t)(e - s) < sizeof s_) {
                SDL_memcpy(s_, s, (size_t)(e - s));
                s_[e - s] = 0;
                const int b = acr_option_bit(s_);
                if (b >= 0) f->options |= (uint16_t)(1u << b);
            }
            s = e + 1;
        }
    } else if (!SDL_strcmp(key, "paint")) {
        const char *s = v;
        for (int c = 0; c < 4 && s < end; ++c) {
            acr_rgb(s, f->colours[c]);
            while (s < end && *s != ' ') ++s;
            while (s < end && *s == ' ') ++s;
        }
    } else if (!SDL_strcmp(key, "emblem")) {
        acr_copy(L->emblem[rank - 1], sizeof L->emblem[0], v, end);
    } else if (!SDL_strcmp(key, "ties")) {
        acr_copy(L->ties[rank - 1], sizeof L->ties[0], v, end);
    } else if (!SDL_strcmp(key, "ai")) {
        const char *s = v;
        static const int order[6] = { ACR_GEN1_AI_SHOOT, ACR_GEN1_AI_BLADE, ACR_GEN1_AI_LOCK,
                                      ACR_GEN1_AI_AVOID, ACR_GEN1_AI_FLY, ACR_GEN1_AI_RANGE };
        /* (each number read once before the clamp: SDL_clamp evaluates its
         * argument more than once, and until 2026-12-17 every slider took a
         * later number and skill and Human PLUS came out 0) */
        long n_[8];
        for (int k = 0; k < 8; ++k) n_[k] = SDL_strtol(s, (char **)&s, 10);
        for (int k = 0; k < 6; ++k) f->ai.slider[order[k]] = (uint8_t)SDL_clamp(n_[k], 0, 100);
        f->ai.skill = (uint8_t)SDL_clamp(n_[6], 0, 100);
        f->ai.rebel = (uint8_t)SDL_clamp(n_[7], 0, 9);
    } else if (!SDL_strcmp(key, "prize")) {
        f->prize_money = (uint32_t)SDL_strtoul(v, NULL, 10);
    } else if (!SDL_strcmp(key, "about")) {
        acr_copy(f->about, sizeof f->about, v, end);
    }
}

/* League `which` (1 ACR ARENA, 2 ACR DEEP LEAGUE) as arena opponents. */
static int acr_add_foes(acr_gen1_rogue_foe *out, int max, int which) {
    const int arena = which == 2 ? ACR_GEN1_ARENA_ACR2 : ACR_GEN1_ARENA_ACR;
    acr_league *L = acr_of(arena);
    SDL_zerop(L);
    if (!A.names || !A.cat || max < ACR_PLACES - 1) return 0;
    int n = 0, bad = 0, league = 1;
    acr_gen1_rogue_foe *f = NULL;
    for (const char *l = acr_arena_list; l && *l;) {
        const char *eol = SDL_strchr(l, '\n');
        const char *end = eol ? eol : l + SDL_strlen(l);
        const char *eq = SDL_strchr(l, '=');
        if (*l != '#' && eq && eq < end) {
            char key[16];
            const char *ke = eq;
            while (ke > l && ke[-1] == ' ') --ke;
            const size_t kn = (size_t)(ke - l) < sizeof key ? (size_t)(ke - l) : sizeof key - 1;
            SDL_memcpy(key, l, kn);
            key[kn] = 0;
            const char *v = eq + 1;
            while (v < end && *v == ' ') ++v;
            const char *ve = end;
            while (ve > v && (ve[-1] == '\r' || ve[-1] == ' ')) --ve;
            char s_[64];
            if (!SDL_strcmp(key, "league")) {
                if (f && bad) L->absent[f->rank] = 1;
                f = NULL;
                acr_field(v, ve, 0, s_, sizeof s_);
                league = SDL_atoi(s_);
            } else if (league != which) {
                /* the other league's */
            } else if (!SDL_strcmp(key, "class") && L->ncls < ACR_CLASSES) {
                const int c = L->ncls++;
                acr_field(v, ve, 0, s_, sizeof s_);
                L->letter[c] = s_[0];
                acr_field(v, ve, 1, s_, sizeof s_);
                L->stage[c] = SDL_atoi(s_);
                const char *slash = SDL_strchr(s_, '/');
                L->stage2[c] = slash ? SDL_atoi(slash + 1) : 0;
                acr_field(v, ve, 2, L->cname[c], sizeof L->cname[c]);
            } else if (!SDL_strcmp(key, "ac")) {
                if (f && bad) L->absent[f->rank] = 1;
                if (n >= ACR_PLACES - 1 || n >= max) { f = NULL; break; }
                f = &out[n++];
                SDL_zerop(f);
                bad = 0;
                f->arena = (uint8_t)arena;
                f->rank = (uint8_t)n;
                f->entries = ACR_PLACES;
                for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) f->parts[k] = ACR_GEN1_NO_PART;
                f->prize_part = 255;
                acr_gen1_ai_preset(&f->ai, ACR_GEN1_AI_BALANCED);
                f->ai.preset = ACR_GEN1_AI_CUSTOM;
                f->ai.brain = ACR_GEN1_BRAIN_UTILITY;
                acr_field(v, ve, 0, s_, sizeof s_);
                SDL_strlcpy(f->pilot, s_, sizeof f->pilot);
                acr_field(v, ve, 1, s_, sizeof s_);
                SDL_strlcpy(f->ac, s_, sizeof f->ac);
                acr_field(v, ve, 2, L->team[n - 1], sizeof L->team[0]);
                if (!SDL_strcmp(L->team[n - 1], "-")) L->team[n - 1][0] = 0;
                L->cls[n] = (uint8_t)(L->ncls ? L->ncls - 1 : 0);
            } else if (f) acr_line(L, f, key, v, ve, &bad);
        }
        l = eol ? eol + 1 : end;
    }
    if (f && bad) L->absent[f->rank] = 1;
    /* every build checked as VS START would: one that fails here is out of the list */
    for (int i = 0; i < n; ++i) {
        acr_gen1_rogue_foe *g = &out[i];
        if (L->absent[g->rank]) continue;
        static acr_gen1_hangar h;   /* big: not on the stack */
        SDL_zero(h);
        SDL_memcpy(h.fitted, g->parts, sizeof h.fitted);
        h.options = g->options;
        const unsigned why = acr_gen1_garage_check(&h, A.cat, NULL);
        if (why) {
            SDL_Log("arena: %s rank %d (%s) fails the VS START check here (0x%x): out of the list",
                    acr_gen1_arena_name(arena), g->rank, g->ac, why);
            L->absent[g->rank] = 1;
        }
    }
    if (!n) return 0;
    for (int r = n + 1; r < ACR_PLACES && n < max; ++r) {   /* a short list: stand-ins, out of the list */
        acr_gen1_rogue_foe *g = &out[n++];
        SDL_zerop(g);
        g->arena = (uint8_t)arena;
        g->rank = (uint8_t)r;
        g->entries = ACR_PLACES;
        for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) g->parts[k] = ACR_GEN1_NO_PART;
        g->prize_part = 255;
        SDL_strlcpy(g->pilot, "?", sizeof g->pilot);
        L->absent[r] = 1;
    }
    return n;
}

/* The class of league arena a's opponent at disc rank d (-1 none). */
static int acr_class_of(int a, int d) {
    const acr_league *L = acr_of(a);
    if (!L || d < 1 || d >= ACR_PLACES || !L->ncls) return -1;
    return L->cls[d] < L->ncls ? L->cls[d] : -1;
}

/* Its class's stage: the class's own, else its stand-in, else 0 (any). */
static int acr_stage_of(int a, int d) {
    const int c = acr_class_of(a, d);
    if (c < 0) return 0;
    const acr_league *L = acr_of(a);
    if (stage_exists(L->stage[c])) return L->stage[c];
    return L->stage2[c] && stage_exists(L->stage2[c]) ? L->stage2[c] : 0;
}

const char *arena_acr_emblem(int arena, int disc_rank) {
    const acr_league *L = acr_of(arena);
    return L && disc_rank >= 1 && disc_rank < ACR_PLACES ? L->emblem[disc_rank - 1] : "";
}

/* Hireable wingmen (wingmen.c): league arena a's AC at disc rank d, NULL
 * when it is out of the list here; its class line and team when asked. */
const acr_gen1_rogue_foe *arena_acr_ac(int a, int d, char *cls, size_t cls_size, char *team, size_t team_size) {
    const acr_league *L = acr_of(a);
    if (!A.ok || !L || !L->ncls || d < 1 || d >= ACR_PLACES || L->absent[d]) return NULL;
    const acr_gen1_rogue_foe *f = acr_gen1_arena_foe(&A.w, a, d);
    if (!f || !f->pilot[0] || f->pilot[0] == '?') return NULL;
    if (cls && cls_size) SDL_strlcpy(cls, acr_class_line(a, d), cls_size);
    if (team && team_size) SDL_strlcpy(team, L->team[d - 1], team_size);
    return f;
}

/* "CLASS A  THE CROWN" for the opponent at disc rank d ("" none). */
static const char *acr_class_line(int a, int d) {
    static char line[48];
    line[0] = 0;
    const int c = acr_class_of(a, d);
    if (c >= 0) SDL_snprintf(line, sizeof line, "CLASS %c  %s", acr_of(a)->letter[c], acr_of(a)->cname[c]);
    return line;
}

static void acr_hide_absent(void) {
    int changed = 0;
    for (int a = ACR_GEN1_ARENA_ACR; a <= ACR_GEN1_ARENA_ACR2; ++a) {
        acr_gen1_arena_ladder *l = &A.s.a[a];
        const acr_league *L = acr_of(a);
        for (int d = 1; d < l->places && d < ACR_PLACES; ++d)
            if (l->hidden[d - 1] != L->absent[d]) { l->hidden[d - 1] = L->absent[d]; changed = 1; }
    }
    if (changed) save();
}

static void read_roster(void) {
    A.w.foe = A.roster;
    A.w.foes = demo_rogue_roster(A.import_dir, A.roster, ACR_GEN1_ROGUE_ROSTER, A.names);
    nineball_fix();
    A.w.foes += ac2_add_foes(A.roster + A.w.foes, (int)SDL_arraysize(A.roster) - A.w.foes);   /* [Gen2] */
    A.w.foes += acr_add_foes(A.roster + A.w.foes, (int)SDL_arraysize(A.roster) - A.w.foes, 1);   /* ACR ARENA */
    A.w.foes += acr_add_foes(A.roster + A.w.foes, (int)SDL_arraysize(A.roster) - A.w.foes, 2);   /* ACR DEEP LEAGUE */
    A.nac2 = 0;   /* [Gen2] the AC2 arena's stages: AC2DATA files 150-157, as GEN 2 TEST */
    for (int f = 150; ACR_GEN2 && f <= 157; ++f) {
        char path[1300];
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/stages/%d/stage.toml", A.import_dir, f);
        if (SDL_GetPathInfo(path, NULL)) A.ac2_ids[A.nac2++] = 1000 + f;
    }
    if (A.ac2_at >= A.nac2) A.ac2_at = 0;
}

static int any_arena(void) {
    return A.s.a[ACR_GEN1_ARENA_MOA].places > 0 || A.s.a[ACR_GEN1_ARENA_PP].places > 0 ||
           A.s.a[ACR_GEN1_ARENA_AC2].places > 0 || A.s.a[ACR_GEN1_ARENA_ACR].places > 0 ||
           A.s.a[ACR_GEN1_ARENA_ACR2].places > 0;
}

int arena_fight_gen2(void) {
    if (!ACR_GEN2 || A.v.fight_arena != ACR_GEN1_ARENA_AC2) return -1;
    const acr_gen1_rogue_foe *f = fight_foe();
    return f && f->parts[0] == GEN2_FOE_MARK && f->parts[1] != 255 ? f->parts[1] : -1;
}

void arena_set_gen2_ok(int ok) { A.gen2_ok = ok; }

/* [Gen2] B3: arena `a` is flown in your Gen 2 garage AC */
static int gen2_pilot_in(int a) { return ACR_GEN2 && a == ACR_GEN1_ARENA_AC2 && A.gen2_pilot; }
void arena_set_gen2_pilot(int on) { A.gen2_pilot = on != 0; }
int arena_fight_gen2_pilot(void) { return ACR_GEN2 && A.v.fight_arena == ACR_GEN1_ARENA_AC2 && A.v.fight_g2p; }

int arena_init(const char *import_dir, acr_gen1_hangar *hangar, const acr_gen1_catalog *cat,
               char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]) {
    SDL_strlcpy(A.import_dir, import_dir, sizeof A.import_dir);
    A.h = hangar;
    A.cat = cat;
    A.names = names;
    SDL_zero(A.w);
    read_roster();
    A.w.cat = cat;
    /* Leg kinds for the Ex Arenas: caterpillars from 27, four legs 21-26
     * (as the fight sorts them), reverse joints by name (LB-), the rest
     * humanoid. */
    for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) {
        const char *n = names ? names[ACR_GEN1_CAT_LEGS][i] : "";
        A.w.legs_kind[i] = (uint8_t)(i >= 27 ? ACR_GEN1_ARENA_LEGS_CATERPILLAR
                                   : i >= 21 ? ACR_GEN1_ARENA_LEGS_FOUR
                                   : (n[0] == 'L' && n[1] == 'B') ? ACR_GEN1_ARENA_LEGS_REVERSE
                                   : ACR_GEN1_ARENA_LEGS_HUMANOID);
    }
    A.nstages = 0;
    for (int i = 0; i < NSTAGE; ++i) if (stage_exists(stage_list_fight[i])) A.stages[A.nstages++] = i;
    load();
    ac2_hide_absent();
    acr_hide_absent();
    hide_from_env();
    comm_load();
    A.ok = any_arena();
    A.v.screen = AS_PICK;
    return A.ok;
}

int arena_reload(void) {
    read_roster();
    load();
    ac2_hide_absent();
    acr_hide_absent();
    comm_load();
    A.ok = any_arena();
    return A.ok;
}

void arena_new_game(void) {
    acr_gen1_arena_new(&A.s, &A.w);
    save();
    ac2_hide_absent();
    acr_hide_absent();
    SDL_zero(A.crec);
    comm_save();
}

void arena_open(void) { arena_open_at(0); }

static int enter_row(int row);

/* row < 0: the whole arena list (main menu ARENA). The hub's own entries
 * open their arena: 0 PP ARENA, 1 MoA SUB-ARENA, 2 MoA ARENA, 3 COMMUNITY
 * ARENA go straight to that list (B goes back to the hub); 4 (EX ARENA)
 * opens a list of just the Ex Arenas (user, 2026-11-27). */
void arena_open_at(int row) {
    A.v.screen = AS_PICK;
    A.v.message[0] = 0;
    A.v.message_ms = 0;
    A.v.only = 0;
    A.v.cur = 0;
    if (row < 0 || row > ACR_GEN1_ARENA_COUNT + 1) return;
    if (row >= ARENA_ROW_EX && !(ACR_GEN2 && row == ARENA_ROW_AC2) && row != ARENA_ROW_ACR && row != ARENA_ROW_ACR2) { A.v.only = 2; A.v.cur = ARENA_ROW_EX; return; }
    A.v.cur = row;
    /* Locked, or no data yet: stay on the list on that row, saying why. */
    const int e = enter_row(row);
    if (e == 1) A.v.only = 1;
    if (row == ARENA_ROW_COMMUNITY && g_comm_wait) g_comm_wait = 2;   /* when the list comes: straight in, B back to the hub */
    if (e < 0) A.v.want_import = 1;   /* no Phantasma disc yet: pick it now */
}

int arena_take_import(void) { const int w = A.v.want_import; A.v.want_import = 0; return w; }

/* ---- the ladder ---- */

static int legs_kind(void) {
    const int l = A.h ? A.h->fitted[ACR_GEN1_SLOT_LEGS] : ACR_GEN1_NO_PART;
    return l < ACR_GEN1_PART_MAX ? A.w.legs_kind[l] : 0;
}

static unsigned build_fail(void) {
    if (!A.h || !A.cat) return 1;
    acr_gen1_fit_numbers n;
    return acr_gen1_garage_check(A.h, A.cat, &n);
}

/* The game's locks are on again (owner, 2026-11-30): rematches of opponents
 * already beaten and the next rank up; the MoA sub arena, anyone in it.
 * (2026-11-29 to 30 everything was open.) ACR_ARENA_UNLOCK=1 opens every
 * rank for testing. */
static int all_open(void) {
    const char *u = SDL_getenv("ACR_ARENA_UNLOCK");
    return u && *u && *u != '0';
}

/* Every arena can be played from the start (owner, 2026-11-30): no arena is
 * locked behind another. Inside each ladder the player starts at the
 * bottom and climbs: the next rank up and rematches of opponents beaten
 * below you; the MoA sub arena is open challenges (anyone in it). From the
 * sub arena, MoA ARENA's next opponent is its bottom rank (15). */
static acr_gen1_arena_why why_at(int rank) {
    if (is_comm(A.v.arena)) {   /* open challenges, any order, rematches any time */
        if (rank < 1 || rank > A.comm.count) return ACR_GEN1_ARENA_REFERENCE;
        return build_fail() ? ACR_GEN1_ARENA_INCOMPLETE : ACR_GEN1_ARENA_OK;
    }
    const int legs = legs_kind();
    /* [Gen2] B3: flown in your Gen 2 AC, your Gen 1 build's checks don't count
     * (AC2's own garage check stops the sortie instead: gen2_garage_sortie_check) */
    const unsigned fail = gen2_pilot_in(A.v.arena) ? 0 : build_fail();
    if (all_open()) {
        const acr_gen1_arena_why why = acr_gen1_arena_can_challenge(&A.s, A.v.arena, rank, legs, fail);
        if (why != ACR_GEN1_ARENA_LOCKED && why != ACR_GEN1_ARENA_SUB_FIRST && why != ACR_GEN1_ARENA_NEXT_ONLY) return why;
    } else {
        if (!A.s.a[A.v.arena].places) return ACR_GEN1_ARENA_NO_DATA;
        const int me = acr_gen1_arena_rank(&A.s, A.v.arena), places = A.s.a[A.v.arena].places;
        if (rank < 1 || rank > places || rank == me) return ACR_GEN1_ARENA_REFERENCE;
        if (acr_gen1_arena_hidden_at(&A.s, A.v.arena, rank)) return ACR_GEN1_ARENA_REFERENCE;   /* out of the list */
        if (rank > me) {   /* (none in the AC2 arena: acr_gen1_arena_is_rematch) */
            /* a rematch, or a MoA sub-arena opponent left unbeaten below you */
            if (!acr_gen1_arena_is_rematch(&A.s, A.v.arena, rank) && !acr_gen1_arena_is_sub_left(&A.s, A.v.arena, rank))
                return ACR_GEN1_ARENA_REFERENCE;
        } else if (acr_gen1_arena_is_sub(A.v.arena, rank)) {
            /* the sub arena: open challenges */
        } else if (acr_gen1_arena_is_sub(A.v.arena, me)) {
            /* MoA ARENA's bottom rank (15), or the first one in the list above it */
            if (rank != acr_gen1_arena_next_up(&A.s, A.v.arena, ACR_GEN1_ARENA_RANKED + 1)) return ACR_GEN1_ARENA_NEXT_ONLY;
        } else if (rank != acr_gen1_arena_next_up(&A.s, A.v.arena, me)) return ACR_GEN1_ARENA_NEXT_ONLY;
    }
    if (A.v.arena >= 1 && A.v.arena <= 4 && legs != A.v.arena) return ACR_GEN1_ARENA_WRONG_LEGS;
    if (fail) return ACR_GEN1_ARENA_INCOMPLETE;
    return ACR_GEN1_ARENA_OK;
}

/* Whether the ladder rules let this opponent be fought (the next rank up, a
 * rematch, anyone in the sub arena), as in the game: their names are yellow.
 * Leg type and an incomplete AC are about your build: still yellow, and A
 * says why. */
static int fightable(int rank) {
    const acr_gen1_arena_why why = why_at(rank);
    if (!is_comm(A.v.arena) && acr_gen1_arena_hidden_at(&A.s, A.v.arena, rank)) return 0;
    return why == ACR_GEN1_ARENA_OK || why == ACR_GEN1_ARENA_WRONG_LEGS || why == ACR_GEN1_ARENA_INCOMPLETE;
}

/* The rows of the ladder page, by rank. Ravens out of the list (beaten in
 * Master of Arena's missions) aren't shown, as in the game (FDAT 206
 * 0x800BC1CC). Returns the count. */
static int page_rows(int rows[ROWS_MAX]) {
    if (is_comm(A.v.arena)) {   /* by ranking, unranked (NEW) last (the default); or the list as fetched: newest first */
        for (int r = 1; r <= A.comm.count; ++r) rows[r - 1] = r;
        if (!A.v.comm_newest)
            for (int i = 1; i < A.comm.count; ++i)   /* insertion sort: keeps newest first among equals */
                for (int j = i; j > 0; --j) {
                    const int ra = A.comm.e[rows[j - 1] - 1].rank, rb = A.comm.e[rows[j] - 1].rank;
                    if (!(rb && (!ra || rb < ra))) break;
                    const int t = rows[j]; rows[j] = rows[j - 1]; rows[j - 1] = t;
                }
        return A.comm.count;
    }
    const int places = A.s.a[A.v.arena].places, me = acr_gen1_arena_rank(&A.s, A.v.arena);
    int first = 1, last = places, n = 0;
    if (A.v.arena == ACR_GEN1_ARENA_MOA && places > ACR_GEN1_ARENA_RANKED) {
        /* MoA ARENA (page 0) ranks 1-15, with the player's row while they
         * wait at the top of the sub arena; MoA SUB-ARENA (page 1) ranks
         * 16-50. Two rows of the list, one ladder underneath. */
        if (A.v.page == 0) last = ACR_GEN1_ARENA_RANKED;
        else first = ACR_GEN1_ARENA_RANKED + 1;
    }
    for (int r = first; r <= last; ++r)
        if (!acr_gen1_arena_hidden_at(&A.s, A.v.arena, r)) rows[n++] = r;
    if (A.v.arena == ACR_GEN1_ARENA_MOA && places > ACR_GEN1_ARENA_RANKED && A.v.page == 0 &&
        me > ACR_GEN1_ARENA_RANKED && acr_gen1_arena_sub_done(&A.s)) rows[n++] = me;
    return n;
}

static int cursor_rank(void) {
    int rows[ROWS_MAX];
    const int n = page_rows(rows);
    if (!n) return 0;
    return rows[A.v.lcur < n ? (A.v.lcur < 0 ? 0 : A.v.lcur) : n - 1];
}

static void scroll_to_cursor(void) {
    if (A.v.lcur < A.v.ltop) A.v.ltop = A.v.lcur;
    if (A.v.lcur >= A.v.ltop + LADDER_ROWS) A.v.ltop = A.v.lcur - LADDER_ROWS + 1;
    if (A.v.ltop < 0) A.v.ltop = 0;
}

/* The page with the player on it, the cursor on the nearest opponent
 * that can be challenged above (or the player's row). */
static void ladder_home(void) {
    const int me = my_rank(A.v.arena);
    int rows[ROWS_MAX];
    const int n = page_rows(rows);
    if (is_comm(A.v.arena)) {   /* the newest build you haven't beaten yet */
        A.v.lcur = 0;
        for (int i = n - 1; i >= 0; --i) if (!comm_beaten(rows[i])) A.v.lcur = i;
        A.v.ltop = 0;
        scroll_to_cursor();
        return;
    }
    int target = -1, mine = -1;
    for (int i = 0; i < n; ++i) if (rows[i] == me) mine = i;
    for (int i = n - 1; i >= 0 && target < 0; --i)
        if (rows[i] < me && why_at(rows[i]) == ACR_GEN1_ARENA_OK) target = i;
    if (target < 0) target = mine >= 0 ? mine : n - 1;
    A.v.lcur = target < 0 ? 0 : target;
    A.v.ltop = 0;
    scroll_to_cursor();
}

static void foe_name(const acr_gen1_rogue_foe *f, char *out, size_t size) {
    if (!f) { SDL_snprintf(out, size, "?"); return; }
    /* A Community Arena entry (arena 255) is always flown by AI, a player's
     * trained pilot or the hard AI: its pilot shows as AI wherever its name
     * goes (the fight intro, results, REPORT; ghost pilots, 2026-12-16). */
    const char *ai = f->arena == 255 ? " (AI)" : "";
    if (f->ac[0] && f->pilot[0]) SDL_snprintf(out, size, "%s / %s%s", f->ac, f->pilot, ai);
    else SDL_snprintf(out, size, "%s%s", f->ac[0] ? f->ac : f->pilot, ai);
}

static const acr_gen1_rogue_foe *foe_at_in(int arena, int rank) {
    if (is_comm(arena)) return rank >= 1 && rank <= A.comm.count ? &A.comm_foe[rank - 1] : NULL;
    const int d = acr_gen1_arena_holder(&A.s, arena, rank);
    return d ? acr_gen1_arena_foe(&A.w, arena, d) : NULL;
}

static const acr_gen1_rogue_foe *foe_at(int rank) { return foe_at_in(A.v.arena, rank); }

static const char *part_name(int cat, int index) {
    if (!A.names || cat < 0 || cat >= ACR_GEN1_CAT_COUNT || index < 0 || index >= ACR_GEN1_PART_MAX) return "A PART";
    return A.names[cat][index][0] ? A.names[cat][index] : "A PART";
}

static int prepare_fight(int rank) {
    const acr_gen1_rogue_foe *f = foe_at(rank);
    if (!f || !A.h) return 0;
    rogue_fight *g = &A.v.fight;
    SDL_zero(*g);
    for (int s = 0; s < SLOT_COUNT; ++s) {
        g->parts[0][s] = A.h->fitted[s];
        g->parts[1][s] = f->parts[s];
    }
    memcpy(g->colours[0], A.h->colours, sizeof g->colours[0]);
    memcpy(g->colours[1], f->colours, sizeof g->colours[1]);
    g->plus[0] = 0;
    g->plus[1] = f->ai.rebel;
    g->ai = f->ai;
    g->stage = f->arena == ACR_GEN1_ARENA_MOA && f->rank == 1 ? g_nineball_stage : stage_now();   /* (community: arena 255) */
    if (f->arena == ACR_GEN1_ARENA_AC2 && A.nac2) g->stage = A.ac2_ids[A.ac2_at];   /* [Gen2] an AC2 arena stage */
    if (is_acr(f->arena) && acr_stage_of(f->arena, f->rank)) g->stage = acr_stage_of(f->arena, f->rank);   /* its class's stage */
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", A.h->ac_name, A.h->pilot_name);
    A.v.fight_g2p = gen2_pilot_in(f->arena);
    if (A.v.fight_g2p) {   /* [Gen2] B3: you, in your Gen 2 garage AC (the test AC with no garage yet) */
        for (int s = 0; s < SLOT_COUNT; ++s) g->parts[0][s] = ACR_GEN1_NO_PART;
        g->parts[0][0] = GEN2_FOE_MARK;
        g->parts[0][1] = GEN2_GARAGE_INDEX;
        const char *n_ = gen2_garage_ac_name();
        SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", n_ ? n_ : "GEN 2 TEST AC", A.h->pilot_name);
    }
    foe_name(f, g->name[1], sizeof g->name[1]);
    A.v.fight_arena = A.v.arena;
    A.v.fight_rank = rank;
    A.v.fight_disc = is_comm(A.v.arena) ? rank : acr_gen1_arena_holder(&A.s, A.v.arena, rank);
    return 1;
}

/* Community rankings (docs/RANKINGS.md): two community builds against each
 * other, both flown by the AI, on `stage`. Fighter 0 is build `a`, fighter 1
 * build `b` (so arena_fight_options() gives b's options); `a_options` gets
 * a's. Nothing is booked in your record. 0: a code isn't in the list. */
int arena_rank_prepare(const char *a, const char *b, int stage, uint16_t *a_options, acr_gen1_ai_profile *a_ai) {
    int ia = -1, ib = -1;
    for (int i = 0; i < A.comm.count; ++i) {
        if (a && !SDL_strcasecmp(A.comm.e[i].code, a)) ia = i;
        if (b && !SDL_strcasecmp(A.comm.e[i].code, b)) ib = i;
    }
    if (ia < 0 || ib < 0) return 0;
    const acr_gen1_rogue_foe *fa = &A.comm_foe[ia], *fb = &A.comm_foe[ib];
    rogue_fight *g = &A.v.fight;
    SDL_zero(*g);
    for (int s = 0; s < SLOT_COUNT; ++s) {
        g->parts[0][s] = fa->parts[s];
        g->parts[1][s] = fb->parts[s];
    }
    memcpy(g->colours[0], fa->colours, sizeof g->colours[0]);
    memcpy(g->colours[1], fb->colours, sizeof g->colours[1]);
    g->ai = fb->ai;     /* b's pilot: its own trained one (an AI pilot entry), else the balanced hard brain */
    /* A stage both pilots know (owner, 2026-12-06): `stage` (Green Silo) when
     * both have fought there or list no stages, else the lowest one both list
     * that this import has; Green Silo if they share none. */
    {
        uint8_t have[100];
        SDL_zero(have);
        for (int i = 0; i < A.nstages; ++i)
            if (stage_list_fight[A.stages[i]] >= 0 && stage_list_fight[A.stages[i]] < 100) have[stage_list_fight[A.stages[i]]] = 1;
        const acr_gen1_community_entry *ea = &A.comm.e[ia], *eb = &A.comm.e[ib];
        g->stage = acr_gen1_rank_pair_stage(ea->stage, ea->nstage, eb->stage, eb->nstage, stage, have);
        if (g->stage != stage) SDL_Log("rankings: %s vs %s on stage %d (a stage both pilots know)", a, b, g->stage);
    }
    foe_name(fa, g->name[0], sizeof g->name[0]);
    foe_name(fb, g->name[1], sizeof g->name[1]);
    A.v.fight_arena = ARENA_COMM;
    A.v.fight_rank = A.v.fight_disc = ib + 1;
    if (a_options) *a_options = fa->options;
    if (a_ai) *a_ai = fa->ai;   /* ... and a's (2026-12-03: each entry flies with its own pilot) */
    return 1;
}

int arena_rank_count(void) { return A.comm.count; }
int arena_rank_use_list(const char *text) {
    /* the whole list, as players get it (no builds hidden on this PC) */
    acr_gen1_community_read(&A.comm, text ? text : "", A.cat);
    for (int i = 0; i < A.comm.count; ++i) acr_gen1_community_foe(&A.comm, i, &A.comm_foe[i]);
    return A.comm.count;
}
int arena_rank_dropped(void) { return A.comm.dropped; }
void arena_rank_names(const char *code, char *out, size_t size) {
    for (int i = 0; i < A.comm.count; ++i)
        if (!SDL_strcasecmp(A.comm.e[i].code, code)) {
            SDL_snprintf(out, size, "%s / %s", A.comm.e[i].b.ac_name, A.comm.e[i].b.pilot_name);
            return;
        }
    SDL_snprintf(out, size, "%s", code);
}
const char *arena_rank_code(int i) { return i >= 0 && i < A.comm.count ? A.comm.e[i].code : ""; }
int arena_fight_kind(void) {
    const int a = A.v.fight_arena;
    if (is_comm(a)) return 2;
    return a == ACR_GEN1_ARENA_MOA || a == ACR_GEN1_ARENA_PP || a == ACR_GEN1_ARENA_AC2 || is_acr(a) ? 1 : 3;
}
uint32_t arena_rank_fp(int i) { return i >= 0 && i < A.comm.count ? A.comm.e[i].fp : 0; }

const acr_gen1_rogue_foe *arena_find_ac(const char *ac) {
    for (int i = 0; ac && i < A.w.foes; ++i)
        if (!SDL_strcasecmp(A.roster[i].ac, ac)) return &A.roster[i];
    return NULL;
}

static const char *section_title(int a, int sub) {
    if (is_comm(a)) return "COMMUNITY ARENA";
    if (a == ACR_GEN1_ARENA_PP) return "PP ARENA";
    if (a == ACR_GEN1_ARENA_AC2) return "AC2 ARENA";
    if (is_acr(a)) return acr_gen1_arena_name(a);
    if (a == ACR_GEN1_ARENA_MOA) return sub ? "MoA SUB-ARENA" : "MoA ARENA";
    return "EX ARENA";
}

/* ---- the VS screen (vs_screen.c, shared with Rogue Arena) ----
 * The Arena's is the simpler one (user, 2026-11-25): both ACs, their RANK
 * badges and names, the opponent's emblem, VS, a 3 count and the
 * shutters; no strip in the bottom band. */

static void vs_start(void) {
    const int a = A.v.fight_arena, rank = A.v.fight_rank, me = my_rank(a);
    const int rematch = is_rematch(a, rank);
    SDL_snprintf(A.v.vs_right, sizeof A.v.vs_right, "%s",
                 is_comm(a) ? "PLAYERS' BUILDS"
                 : a == ACR_GEN1_ARENA_PP ? "PROJECT PHANTASMA" : a == ACR_GEN1_ARENA_MOA ? "MASTER OF ARENA"
                 : a == ACR_GEN1_ARENA_AC2 ? "ARMORED CORE 2"
                 : is_acr(a) ? acr_class_line(a, acr_gen1_arena_holder(&A.s, a, rank))
                                                                 : acr_gen1_arena_name(a));
    vs_setup s;
    SDL_zero(s);
    s.fight = &A.v.fight;
    s.mode = section_title(a, acr_gen1_arena_is_sub(a, rank));
    s.right = A.v.vs_right;
    s.band[0] = 0xEC; s.band[1] = 0xA8; s.band[2] = 0x24;
    s.rank[0] = me;
    s.rank[1] = is_comm(a) ? 0 : rank;
    s.emblem[0] = A.h ? emblem_texture(A.h->emblem) : 0;
    s.emblem[1] = is_comm(a) ? comm_emblem(rank)
                             : vs_emblem(A.import_dir, a, acr_gen1_arena_holder(&A.s, a, rank));
    A.v.fight.emblem[0] = s.emblem[0];
    A.v.fight.emblem[1] = s.emblem[1];
    s.tag = rematch ? "REMATCH" : NULL;
    s.stage = stage_name(A.v.fight.stage);
    s.hint = "ENTER / A  SORTIE NOW    ESC / B  BACK TO THE LADDER";
    s.count = 3;
    vs_open(&s);
}

/* ---- after a fight: END, RETRY, NEXT (owner, 2026-11-30) ---- */
enum { RI_END, RI_RETRY, RI_NEXT };

/* Where the opponent just fought stands now (a win moves them below you). */
static int retry_rank(void) {
    if (is_comm(A.v.arena)) return A.v.fight_disc >= 1 && A.v.fight_disc <= A.comm.count ? A.v.fight_disc : 0;
    const int places = A.s.a[A.v.arena].places;
    for (int r = 1; r <= places; ++r)
        if (A.v.fight_disc && acr_gen1_arena_holder(&A.s, A.v.arena, r) == A.v.fight_disc) return r;
    return 0;
}
/* NEXT (owner, 2026-11-30): the opponent above. After a climb that is the
 * rank just above you; after a rematch below you (rank 1 beating rank 50)
 * it is the one above the opponent you beat (49, then 48...), skipping you.
 * In the MoA sub arena: the next one in it not beaten yet. 0: none. */
static int next_rank(void) {
    if (is_comm(A.v.arena)) {   /* down the list: the next build not beaten yet (from the top again at the end) */
        const int n = A.comm.count;
        for (int k = 1; k < n; ++k) {
            const int r = (A.v.fight_disc - 1 + k) % n + 1;
            if (!comm_beaten(r) && why_at(r) == ACR_GEN1_ARENA_OK) return r;
        }
        return 0;
    }
    const int me = acr_gen1_arena_rank(&A.s, A.v.arena);
    if (A.v.pay.rematch) {
        for (int r = retry_rank() - 1; r >= 1; --r)
            if (r != me && why_at(r) == ACR_GEN1_ARENA_OK) return r;
        return 0;
    }
    if (!acr_gen1_arena_is_sub(A.v.arena, me) && acr_gen1_arena_is_sub(A.v.arena, A.v.fight_rank)) {
        /* a sub-arena opponent left behind below you: the next one there not beaten yet */
        const int places = A.s.a[A.v.arena].places;
        for (int r = ACR_GEN1_ARENA_RANKED + 1; r <= places; ++r)
            if (acr_gen1_arena_is_sub_left(&A.s, A.v.arena, r) && why_at(r) == ACR_GEN1_ARENA_OK) return r;
    }
    if (acr_gen1_arena_is_sub(A.v.arena, me)) {
        const int places = A.s.a[A.v.arena].places;
        for (int r = ACR_GEN1_ARENA_RANKED + 1; r <= places; ++r)
            if (r != me && !acr_gen1_arena_defeated(&A.s, A.v.arena, r) && why_at(r) == ACR_GEN1_ARENA_OK) return r;
        if (acr_gen1_arena_sub_done(&A.s)) {
            const int r = acr_gen1_arena_next_up(&A.s, A.v.arena, ACR_GEN1_ARENA_RANKED + 1);
            if (r && why_at(r) == ACR_GEN1_ARENA_OK) return r;
        }
        return 0;
    }
    const int up = acr_gen1_arena_next_up(&A.s, A.v.arena, me);
    return up && why_at(up) == ACR_GEN1_ARENA_OK ? up : 0;
}
static int result_items(int out[3]) {
    int n = 0;
    out[n++] = RI_END;
    /* (the AC2 arena: no rematch of a Raven you beat, so RETRY only after a loss) */
    if (retry_rank() && (A.v.arena != ACR_GEN1_ARENA_AC2 || why_at(retry_rank()) == ACR_GEN1_ARENA_OK)) out[n++] = RI_RETRY;
    if (A.v.pay.won) out[n++] = RI_NEXT;   /* shown greyed when there is no one left */
    return n;
}
static int item_ok(int item) { return item != RI_NEXT || next_rank() != 0; }

int arena_take_quick(void) { const int q = A.v.quick; A.v.quick = 0; return q; }

int arena_vs_due(void) { return A.v.screen == AS_VS && vs_due(); }

const rogue_fight *arena_fight_info(void) { return &A.v.fight; }

/* A mission killed the Raven of MoA arena rank `rank` (spec action
 * raven_beaten): he leaves the arena list until the game is finished (not
 * once it is), as on the MoA disc. Not an arena win. */
void arena_mission_raven(int rank) {
    if (acr_gen1_arena_mission_kill(&A.s, rank)) save();
}
/* Master of Arena's game is finished (Final Mission won): the Ravens
 * missions took out come back unbeaten, Nine-Ball leaves the list. */
int arena_take_first_moa_win(void) { const int w = A.v.first_moa_win; A.v.first_moa_win = 0; return w; }
int arena_moa_rank(void) { return acr_gen1_arena_rank(&A.s, ACR_GEN1_ARENA_MOA); }

void arena_mission_game_end(void) {
    if (acr_gen1_arena_game_end(&A.s)) save();
}

/* ---- co-op Arena in a big match (arena.h) ---- */
static int coop_ok(const acr_gen1_rogue_foe *f) { return f->arena != ACR_GEN1_ARENA_AC2 && f->rank >= 1; }
int arena_coop_count(void) {
    int n = 0;
    for (int i = 0; i < A.w.foes; ++i) n += coop_ok(&A.roster[i]);
    return n;
}
int arena_coop_at(int i, int *arena, int *rank, char *label, size_t size) {
    for (int k = 0; k < A.w.foes; ++k) {
        const acr_gen1_rogue_foe *f = &A.roster[k];
        if (!coop_ok(f) || i--) continue;
        if (arena) *arena = f->arena;
        if (rank) *rank = f->rank;
        if (label) {
            char who[48], where[8];
            foe_name(f, who, sizeof who);
            if (f->arena == ACR_GEN1_ARENA_MOA) SDL_snprintf(where, sizeof where, "MOA");
            else if (f->arena == ACR_GEN1_ARENA_PP) SDL_snprintf(where, sizeof where, "PP");
            else SDL_snprintf(where, sizeof where, "EX%d", f->arena);
            SDL_snprintf(label, size, "%s %d %s", where, f->rank, who);
            for (char *q = label; *q; ++q) *q = (char)SDL_toupper((unsigned char)*q);
        }
        return 1;
    }
    return 0;
}
int arena_coop_foe(int arena, int rank, rogue_fight *out, uint16_t *options) {
    for (int k = 0; k < A.w.foes; ++k) {
        const acr_gen1_rogue_foe *f = &A.roster[k];
        if (!coop_ok(f) || f->arena != arena || f->rank != rank) continue;
        SDL_zero(*out);
        for (int s = 0; s < SLOT_COUNT; ++s) out->parts[1][s] = f->parts[s];
        memcpy(out->colours[1], f->colours, sizeof out->colours[1]);
        out->plus[1] = f->ai.rebel;
        out->ai = f->ai;
        foe_name(f, out->name[1], sizeof out->name[1]);
        if (options) *options = f->options;
        return 1;
    }
    return 0;
}

/* QUICK MATCH's AI ghost (quick_match.h): a Community Arena player's AI
 * (their build, paint and trained pilot), picked by `pick`; 0 when this PC
 * has no list. Its name ends "(AI)". Nothing is booked. */
int arena_quick_ghost(uint32_t pick, rogue_fight *out, uint16_t *options, char *pilot, size_t pilot_size) {
    if (A.comm.count <= 0) return 0;
    const int i = (int)(pick % (uint32_t)A.comm.count);
    const acr_gen1_rogue_foe *f = &A.comm_foe[i];
    SDL_zero(*out);
    for (int s = 0; s < SLOT_COUNT; ++s) out->parts[1][s] = f->parts[s];
    memcpy(out->colours[1], f->colours, sizeof out->colours[1]);
    out->ai = f->ai;
    SDL_snprintf(out->name[1], sizeof out->name[1], "%.20s", A.comm.e[i].b.ac_name);
    if (pilot) SDL_snprintf(pilot, pilot_size, "%.16s (AI)", A.comm.e[i].b.pilot_name);
    if (options) *options = f->options;
    return 1;
}

int arena_beaten(int a, int disc_rank) {
    if (a < 0 || a >= ACR_GEN1_ARENA_COUNT || disc_rank < 1 || disc_rank > ACR_GEN1_ARENA_PLACES) return 0;
    const int places = A.s.a[a].places;
    return disc_rank < places && A.s.a[a].beaten[disc_rank - 1] != 0;
}
int arena_places(int a) {
    return a >= 0 && a < ACR_GEN1_ARENA_COUNT ? A.s.a[a].places : 0;
}
int32_t arena_round_ms(void) { return 0; }   /* no clock in the Arena */

int arena_fight_over(int result) {
    if (is_comm(A.v.fight_arena)) {   /* no rank, no prize: your record only */
        const acr_gen1_rogue_foe *f = fight_foe();
        foe_name(f, A.v.pay_foe, sizeof A.v.pay_foe);
        SDL_zero(A.v.pay);
        A.v.pay.prize_id = A.v.pay.part_cat = A.v.pay.part_index = -1;
        A.v.comm_was_beaten = comm_beaten(A.v.fight_disc);
        A.v.pay.won = result == 1;
        A.v.pay.rematch = A.v.comm_was_beaten;
        acr_gen1_community_book(&A.crec, comm_code(A.v.fight_disc), result == 1);
        comm_save();
        A.v.purse = 0;
        if (result == 1 && !g_swapped) { acr_gen1_season_comm_win(&A.s.season, comm_code(A.v.fight_disc)); save(); }
        career_arena("COMMUNITY ARENA", A.v.pay_foe, result == 1, 0, 0);   /* the pilot career (career.h) */
        A.v.arena = A.v.fight_arena;
        A.v.screen = AS_RESULT;
        A.v.rcur = 0;
        return 0;
    }
    const acr_gen1_rogue_foe *f = acr_gen1_arena_foe(&A.w, A.v.fight_arena,
                                                     acr_gen1_arena_holder(&A.s, A.v.fight_arena, A.v.fight_rank));
    foe_name(f, A.v.pay_foe, sizeof A.v.pay_foe);
    SDL_zero(A.v.pay);
    A.v.pay.prize_id = A.v.pay.part_cat = A.v.pay.part_index = -1;
    const int disc_ = acr_gen1_arena_holder(&A.s, A.v.fight_arena, A.v.fight_rank);
    const int was_beaten_ = arena_beaten(A.v.fight_arena, disc_);
    const int booked = acr_gen1_arena_result(&A.s, &A.w, A.v.fight_arena, A.v.fight_rank, result == 1, &A.v.pay);
    /* Master of Arena's story: +2 points for a main-arena opponent beaten for the first time (0x800BBFC8) */
    A.v.first_moa_win = A.v.fight_arena == ACR_GEN1_ARENA_MOA && booked && A.v.pay.won && !was_beaten_;
    A.v.pay_gen2 = arena_fight_gen2_pilot();
    if (A.v.pay_gen2) {   /* [Gen2] B3: AC2's prize into the Gen 2 garage (no prize parts on the USA disc) */
        if (booked && A.v.pay.won && A.v.pay.money) A.v.pay.money = (uint32_t)gen2_garage_pay((long)A.v.pay.money);
    } else if (booked && A.v.pay.won && A.h) acr_gen1_arena_pay(A.h, &A.v.pay);
    A.v.purse = 0;
    if (booked && A.v.pay.won && !A.v.pay.rematch && season_k(A.v.fight_arena) > 0 && !g_swapped) {
        /* the season: best rank, wins, and the purse for an AC paid in an earlier season */
        A.v.purse = acr_gen1_season_win(&A.s.season, season_k(A.v.fight_arena), disc_, A.v.pay.new_rank,
                                        f ? f->prize_money : 0, A.v.pay.money);
        if (A.v.purse && A.h) {
            int64_t cr = (int64_t)A.h->credits + A.v.purse;
            A.h->credits = (int32_t)(cr > ACR_GEN1_ARENA_CREDITS_MAX ? ACR_GEN1_ARENA_CREDITS_MAX : cr);
        }
    }
    save();
    career_arena(section_title(A.v.fight_arena, 0), A.v.pay_foe, result == 1, 0, A.v.fight_rank == 1);   /* the pilot career */
    A.v.arena = A.v.fight_arena;
    A.v.screen = AS_RESULT;
    A.v.rcur = 0;
    return booked && A.v.pay.won;
}

/* Split screen co-op: the other player's prize for the fight just won (on
 * their own save; the ladder is player 1's and is not moved). Call before
 * arena_fight_over. */
void arena_swap_player(void) {
    if (!g_other_set) { acr_gen1_arena_new(&g_other, &A.w); g_other_set = 1; }
    const acr_gen1_arena t = A.s;
    A.s = g_other; g_other = t;
    g_swapped ^= 1;
}

void arena_reset_ladder(void) { acr_gen1_arena_new(&A.s, &A.w); save(); ac2_hide_absent(); }

/* The partner's result of an Arena fight together (split screen co-op with
 * player 2's ladder swapped in, or the partner's PC online), against foe
 * `foe` of arena `a`, on the ladder in A.s (theirs), with their garage `h`.
 * Owner's rule (2026-12-02): they move up only if this was a fight they
 * could have challenged themselves, on their own ladder, with this AC (the
 * next rank up; anyone in the sub arena): then it is booked as their own
 * challenge (rank, first-win prize). Any other fight: a win pays them the
 * opponent's prize money and nothing else (no rank, no prize part), and
 * only when it paid the picker too (`paid`: not a rematch), so it can't be
 * farmed. Wins and losses count on their record either way.
 * 1 = the ladder moved, 2 = credits only, 0 = record only (*out filled). */
static int result_vs_foe(acr_gen1_hangar *h, int a, int foe, int result, int paid, acr_gen1_arena_payout *out) {
    acr_gen1_arena_ladder *l = &A.s.a[a];
    int at = 0;
    for (int r = 1; r <= l->places; ++r) if (l->holder[r - 1] == foe) { at = r; break; }
    const int me = acr_gen1_arena_rank(&A.s, a);
    acr_gen1_arena_payout pay;
    SDL_zero(pay);
    pay.prize_id = pay.part_cat = pay.part_index = -1;
    /* their own challenge? (the Arena screen's own rule, on their ladder and AC) */
    const int keep_arena = A.v.arena;
    acr_gen1_hangar *const keep_h = A.h;
    A.v.arena = a;
    if (h) A.h = h;
    const int own = at && me && at < me && why_at(at) == ACR_GEN1_ARENA_OK;
    A.v.arena = keep_arena;
    A.h = keep_h;
    if (own && acr_gen1_arena_result(&A.s, &A.w, a, at, result == 1, &pay)) {
        if (pay.won && h) acr_gen1_arena_pay(h, &pay);
        if (out) *out = pay;
        return 1;
    }
    if (l->challenges < 0xFFFFu) ++l->challenges;
    if (result == 1) { if (l->wins < 0xFFFFu) ++l->wins; }
    else if (l->losses < 0xFFFFu) ++l->losses;
    SDL_zero(pay);
    pay.prize_id = pay.part_cat = pay.part_index = -1;
    pay.old_rank = pay.new_rank = me;
    const acr_gen1_rogue_foe *f = acr_gen1_arena_foe(&A.w, a, foe);
    if (result == 1 && paid && f && f->prize_money) {
        pay.won = 1;
        pay.money = f->prize_money;
        if (h) acr_gen1_arena_pay(h, &pay);
    }
    if (out) *out = pay;
    return pay.won ? 2 : 0;
}

int arena_fight_paid(void) {
    const int a = A.v.fight_arena;
    if (a < 0 || a >= ACR_GEN1_ARENA_COUNT || A.v.fight_rank < 1) return 0;
    return !acr_gen1_arena_is_rematch(&A.s, a, A.v.fight_rank);
}

int arena_fight_foe(int *arena) {
    const int a = A.v.fight_arena;
    if (a < 0 || a >= ACR_GEN1_ARENA_COUNT || A.v.fight_rank < 1) return -1;   /* (the Community Arena) */
    if (arena) *arena = a;
    return A.s.a[a].holder[A.v.fight_rank - 1];
}

int arena_result_remote(acr_gen1_hangar *h, int a, int foe, int result, int paid, char *msg, int cap) {
    if (msg && cap > 0) msg[0] = 0;
    if (a < 0 || a >= ACR_GEN1_ARENA_COUNT || foe < 0) {
        if (msg) SDL_strlcpy(msg, result == 1 ? "ARENA: WON WITH YOUR PARTNER." : "ARENA: LOST WITH YOUR PARTNER.", (size_t)cap);
        return 0;
    }
    acr_gen1_arena_payout pay;
    SDL_zero(pay);
    const int moved = result_vs_foe(h, a, foe, result, paid, &pay);
    save();
    SDL_Log("arena 2v2: the partner's own result: %s (rank %d -> %d, %u credits)",
            moved == 1 ? "their own challenge" : moved == 2 ? "credits only" : "record only", pay.old_rank, pay.new_rank,
            pay.won ? (unsigned)pay.money : 0u);
    if (msg) {
        if (moved == 1 && pay.won) SDL_snprintf(msg, (size_t)cap, "ARENA: WON. YOUR RANK %d -> %d.", pay.old_rank, pay.new_rank);
        else if (moved == 2) SDL_snprintf(msg, (size_t)cap, "ARENA: WON. +%uC (NOT YOUR NEXT RANK: NO CLIMB).", (unsigned)pay.money);
        else SDL_strlcpy(msg, result == 1 ? "ARENA: WON WITH YOUR PARTNER (A REMATCH: NO PAY)." : "ARENA: LOST WITH YOUR PARTNER.", (size_t)cap);
    }
    return moved == 1;
}

void arena_result_other(acr_gen1_hangar *h, int result) {
    if (!h) return;
    const int a = A.v.fight_arena;
    if (a < 0 || a >= ACR_GEN1_ARENA_COUNT) return;   /* (the Community Arena: player 1's record only) */
    const int foe = g_other.a[a].holder[A.v.fight_rank - 1];   /* g_other: player 1's ladder */
    acr_gen1_arena_payout pay;
    /* (g_other is still as before the fight: the picker's fight pays unless it is their rematch) */
    const int paid = !acr_gen1_arena_is_rematch(&g_other, a, A.v.fight_rank);
    const int moved = result_vs_foe(h, a, foe, result, paid, &pay);
    if (moved == 1) SDL_Log("split screen co-op: player 2's ladder %d -> %d (their own challenge too)", pay.old_rank, pay.new_rank);
    else SDL_Log("split screen co-op: player 2's ladder stays at %d (%s)", pay.old_rank,
                 moved == 2 ? "credits only: not their own challenge" : "record only");
}

/* ---- input ---- */

static int step(int cur, int n, garage_action a) {
    if (n <= 0) return 0;
    if (a == GA_UP) return (cur + n - 1) % n;
    if (a == GA_DOWN) return (cur + 1) % n;
    return cur;
}

/* No match timer: an Arena fight goes on until one side is down or out of
 * the area, or the player gives up (a loss) (user, 2026-11-25). */
/* (the stage is picked in the challenge window: user, 2026-11-27) */
enum { ROW_PP = 0, ROW_MOA_SUB = 1, ROW_MOA = 2, ROW_COMM = ARENA_ROW_COMMUNITY, ROW_EX = ARENA_ROW_EX,
       ROW_EX_END = ROW_EX + 8,
       ROW_AC2 = ROW_EX_END,                              /* [Gen2] AC2 ARENA: Gen 2 builds only (hidden in others) */
       ROW_ACR = ARENA_ROW_ACR,                           /* ACR ARENA (2026-12-15) */
       ROW_ACR2 = ARENA_ROW_ACR2,                         /* ACR DEEP LEAGUE (2026-12-15) */
       PR_ARENAS = ROW_ACR2 + 1, PR_BACK = PR_ARENAS, PR_COUNT };
/* The pick list's first row: the Ex-only list starts at the Ex Arenas. */
static int pick_first(void) { return A.v.only == 2 ? ROW_EX : 0; }
/* [Gen2] The Ex-only list leaves out the AC2 ARENA row. */
static int row_shown(int row) {
    if (row == ROW_AC2) return ACR_GEN2 && A.v.only != 2;
    if (row == ROW_ACR || row == ROW_ACR2) return A.v.only != 2;
    return 1;
}
static int pick_step(int cur, garage_action a) {
    const int first = pick_first(), n = PR_COUNT - first;
    int c = cur;
    for (int k = 0; k < n; ++k) {
        c = first + step(c - first, n, a);
        if (row_shown(c)) break;
    }
    return c;
}

/* The list's rows: PP ARENA (Project Phantasma's, the main one), then
 * Master of Arena's main ladder as its two sections, MoA SUB-ARENA (the
 * unranked 16-50) and MoA ARENA (ranked 1-15), then its Ex Arenas. */
static int row_arena(int row) {
    if (row == ROW_AC2) return ACR_GEN1_ARENA_AC2;
    if (row == ROW_ACR) return ACR_GEN1_ARENA_ACR;
    if (row == ROW_ACR2) return ACR_GEN1_ARENA_ACR2;
    if (row == ROW_PP) return ACR_GEN1_ARENA_PP;
    if (row <= ROW_MOA) return ACR_GEN1_ARENA_MOA;
    if (row == ROW_COMM) return ARENA_COMM;
    return row - ROW_EX + 1;
}
static int row_page(int row) { return row == ROW_MOA_SUB ? 1 : 0; }
static int arena_row(int a, int page) {
    if (a == ACR_GEN1_ARENA_AC2) return ROW_AC2;
    if (a == ACR_GEN1_ARENA_ACR) return ROW_ACR;
    if (a == ACR_GEN1_ARENA_ACR2) return ROW_ACR2;
    if (a == ACR_GEN1_ARENA_PP) return ROW_PP;
    if (a == ACR_GEN1_ARENA_MOA) return page ? ROW_MOA_SUB : ROW_MOA;
    if (is_comm(a)) return ROW_COMM;
    return a - 1 + ROW_EX;
}
/* MoA ARENA opens at the top of the sub arena (rank 16, or only Ravens out
 * of the list above). */
static int moa_ranked_open(void) { return acr_gen1_arena_sub_done(&A.s); }
static acr_gen1_arena_why row_open(int row) {
    if (row == ROW_COMM) return A.comm.count || relay_url()[0] ? ACR_GEN1_ARENA_OK : ACR_GEN1_ARENA_NO_DATA;
    const acr_gen1_arena_why why = acr_gen1_arena_open(&A.s, row_arena(row));
    return why == ACR_GEN1_ARENA_LOCKED ? ACR_GEN1_ARENA_OK : why;   /* every arena open (2026-11-30) */
}

static void ladder_home(void);
/* Open the ladder for a list row: 1 opened, 0 refused (said why),
 * -1 Phantasma's row with no disc yet. */
static int enter_row(int row) {
    const int ar = row_arena(row);
    if (ar == ACR_GEN1_ARENA_PP && !places_of(ar)) return -1;
    if (row == ROW_COMM) {   /* fetch the current list each time it's opened */
        const int asking = comm_sync_start();
        if (!A.comm.count) {
            if (asking) {
                g_comm_wait = 1;
                say("CHECKING FOR PLAYERS' BUILDS...");
                A.v.err = 0;
                A.v.message_ms = 15000;
            } else say("NO COMMUNITY BUILDS YET.");
            return 0;
        }
    }
    const acr_gen1_arena_why why = row_open(row);
    if (row == ROW_COMM && why != ACR_GEN1_ARENA_OK) { say("NO COMMUNITY BUILDS YET."); return 0; }
    if (why != ACR_GEN1_ARENA_OK) { say(acr_gen1_arena_why_text(why)); return 0; }
    if (!places_of(ar)) { say(acr_gen1_arena_why_text(ACR_GEN1_ARENA_NO_DATA)); return 0; }
    A.v.arena = ar;
    A.v.page = row_page(row);
    ladder_home();
    A.v.screen = AS_LADDER;
    return 1;
}

/* Whether a hub arena entry has anything to open right now (the hub
 * crosses out the rest): 0-2 its ladder, 3 the Community Arena, 4 any Ex Arena. */
int arena_hub_available(int row) {
    if (!A.ok) return 0;
    if (row == ROW_COMM) return A.comm.count > 0 || relay_url()[0];   /* opening it fetches the list */
    if (ACR_GEN2 && row == ROW_AC2) return A.s.a[ACR_GEN1_ARENA_AC2].places > 0;
    if (row == ROW_ACR) return A.s.a[ACR_GEN1_ARENA_ACR].places > 0;
    if (row == ROW_ACR2) return A.s.a[ACR_GEN1_ARENA_ACR2].places > 0;
    if (row >= ROW_EX) {
        for (int r = ROW_EX; r < ROW_EX_END; ++r)
            if (row_open(r) == ACR_GEN1_ARENA_OK && A.s.a[row_arena(r)].places) return 1;
        return 0;
    }
    if (row == ROW_PP && !A.s.a[ACR_GEN1_ARENA_PP].places) return 1;   /* pressing it adds the disc */
    return row >= 0 && A.s.a[row_arena(row)].places && row_open(row) == ACR_GEN1_ARENA_OK;
}

static void cycle_stage(int dir) {   /* through the challenge window's stages (A.ask) */
    if (A.v.arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] through the AC2 arenas */
        if (A.nac2) A.ac2_at = (A.ac2_at + dir + A.nac2) % A.nac2;
        return;
    }
    if (!A.nask) { say("RE-IMPORT YOUR DISC: NO STAGES FOUND."); return; }
    int i = 0;
    for (int k = 0; k < A.nask; ++k) if (stage_list_fight[A.ask[k]] == ask_now()) i = k;
    i = (i + dir + A.nask) % A.nask;
    A.s.stage = (uint8_t)stage_list_fight[A.ask[i]];
    save();
}

static arena_command input(garage_action a) {
    {
        arena_command pc = AC_NONE;
        const int top = A.v.screen == AS_PICK ? A.v.cur == pick_first() : A.v.lcur == 0;
        if (pin_input(a, top, &pc)) return pc;
    }
    switch (A.v.screen) {
    case AS_PICK:
        if (!A.ok) { if (a == GA_OK || a == GA_CANCEL) return AC_LEAVE; return AC_NONE; }
        A.v.cur = pick_step(A.v.cur, a);
        if (a == GA_CANCEL) return AC_LEAVE;
        if (a != GA_OK) return AC_NONE;
        if (A.v.cur == PR_BACK) return AC_LEAVE;
        /* No Phantasma arena yet: its row asks for the disc. */
        if (enter_row(A.v.cur) < 0) return AC_IMPORT_PP;
        return AC_NONE;
    case AS_LADDER: {
        int rows[ROWS_MAX];
        const int count = page_rows(rows);
        if (a == GA_PREV_TAB || a == GA_NEXT_TAB) { A.v.snd = -2; return AC_NONE; }
        if (a == GA_EXTRA && is_comm(A.v.arena) && count) {   /* SORT: ranking / newest, the cursor kept on its build */
            const int on = rows[A.v.lcur < count ? A.v.lcur : count - 1];
            A.v.comm_newest = !A.v.comm_newest;
            const int n = page_rows(rows);
            for (int i = 0; i < n; ++i) if (rows[i] == on) A.v.lcur = i;
            scroll_to_cursor();
            A.v.snd = SFX_UI_CURSOR;
            return AC_NONE;
        }
        if (a == GA_INFO && season_k(A.v.arena) >= 0) { A.v.screen = AS_SEASON; return AC_NONE; }   /* the season's page */
        if (a == GA_UP || a == GA_DOWN) { A.v.lcur = step(A.v.lcur, count, a); scroll_to_cursor(); return AC_NONE; }
        if (a == GA_LEFT || a == GA_RIGHT) {   /* a page of rows at a time */
            A.v.lcur += a == GA_LEFT ? -LADDER_ROWS : LADDER_ROWS;
            if (A.v.lcur < 0) A.v.lcur = 0;
            if (A.v.lcur >= count) A.v.lcur = count - 1;
            scroll_to_cursor();
            return AC_NONE;
        }
        if (a == GA_CANCEL) {
            if (A.v.only == 1) return AC_LEAVE;   /* opened from its hub entry: back to the hub */
            A.v.screen = AS_PICK; A.v.cur = arena_row(A.v.arena, A.v.page); return AC_NONE;
        }
        if (a != GA_OK) return AC_NONE;
        A.v.screen = AS_PROFILE;   /* any row: its pilot's profile */
        return AC_NONE;
    }
    case AS_PROFILE: {   /* Up / Down: the next pilot; A: challenge; B: the list */
        int rows[ROWS_MAX];
        const int count = page_rows(rows);
        if (a == GA_UP || a == GA_DOWN) { A.v.lcur = step(A.v.lcur, count, a); scroll_to_cursor(); return AC_NONE; }
        if (a == GA_CANCEL) { A.v.screen = AS_LADDER; return AC_NONE; }
        if (a == GA_INFO && is_comm(A.v.arena) && foe_at(cursor_rank())) {   /* REPORT this build */
            A.v.rep_yes = 0;
            A.v.screen = AS_REPORT;
            return AC_NONE;
        }
        if (a != GA_OK) { A.v.snd = -3; return AC_NONE; }
        const int rank = cursor_rank();
        const acr_gen1_arena_why why = why_at(rank);
        if (!fightable(rank)) { A.v.snd = -3; return AC_NONE; }   /* not available yet: nothing happens */
        if (why != ACR_GEN1_ARENA_OK) { say(acr_gen1_arena_why_text(why)); return AC_NONE; }
        if (A.v.arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] */
            if (!A.gen2_ok) { say("THE AC2 ARENA IS ONE PLAYER ONLY FOR NOW."); return AC_NONE; }
            if (!A.nac2) { say("NO AC2 ARENAS IN THIS IMPORT: RE-IMPORT THE ARMORED CORE 2 DISC."); return AC_NONE; }
            const char *no_ = gen2_pilot_in(A.v.arena) ? gen2_garage_sortie_check() : NULL;
            if (no_) {   /* B3: AC2 lets no AC out of the garage that fails its check */
                char m_[96];
                SDL_snprintf(m_, sizeof m_, "GEN 2 GARAGE: %s", no_);
                say(m_);
                return AC_NONE;
            }
            A.v.ask = 0;
            A.v.screen = AS_ASK;   /* the stage: one of the AC2 arenas (cycle_stage) */
            return AC_NONE;
        }
        if (!A.nstages) { say("RE-IMPORT YOUR DISC: NO STAGES FOUND."); return AC_NONE; }
        if (!ask_stages(rank)) { say("THIS PILOT HAS ONLY FOUGHT ON STAGES YOUR IMPORT DOESN'T HAVE."); return AC_NONE; }
        A.s.stage = (uint8_t)ask_now();   /* (not saved: only a pick in the window is remembered) */
        A.v.ask = 0;
        A.v.screen = AS_ASK;
        return AC_NONE;
    }
    case AS_SEASON:   /* the season's page: any of A / B / Y back to the list */
        if (a == GA_CANCEL || a == GA_OK || a == GA_INFO) { A.v.screen = AS_LADDER; A.v.snd = SFX_UI_BACK; return AC_NONE; }
        A.v.snd = -3;
        return AC_NONE;
    case AS_REPORT:   /* REPORT THIS BUILD? YES / NO (NO first) */
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) { A.v.rep_yes = !A.v.rep_yes; A.v.snd = SFX_UI_CURSOR; return AC_NONE; }
        if (a == GA_CANCEL || (a == GA_OK && !A.v.rep_yes)) { A.v.screen = AS_PROFILE; A.v.snd = SFX_UI_BACK; return AC_NONE; }
        if (a != GA_OK) { A.v.snd = -3; return AC_NONE; }
        comm_report(cursor_rank());
        return AC_NONE;
    case AS_ASK:   /* the challenge window: Left / Right pick the stage, A fights, B backs out */
        if (a == GA_LEFT || a == GA_RIGHT) { cycle_stage(a == GA_LEFT ? -1 : 1); return AC_NONE; }
        if (a == GA_CANCEL) { A.v.screen = AS_PROFILE; return AC_NONE; }
        if (a != GA_OK) { A.v.snd = -3; return AC_NONE; }
        if (!prepare_fight(cursor_rank())) { say("THE OPPONENT COULD NOT BE LOADED."); A.v.screen = AS_LADDER; return AC_NONE; }
        if (g_gate) return AC_PARTNER;  /* (arena_go once player 2 is settled) */
        vs_start();                     /* the fight starts when it's done (arena_vs_due) */
        A.v.screen = AS_VS;
        return AC_NONE;
    case AS_VS:
        if (vs_closing()) { A.v.snd = -3; return AC_NONE; }             /* closing: nothing to do (silent) */
        if (a == GA_CANCEL) { A.v.screen = AS_LADDER; return AC_NONE; }
        if (a == GA_OK) vs_skip();                                    /* skip the count: the shutters now */
        else A.v.snd = -3;
        return AC_NONE;
    case AS_RESULT: {
        int items[3];
        const int n = result_items(items);
        if (A.v.rcur >= n) A.v.rcur = n - 1;
        if (a == GA_UP || a == GA_LEFT) { A.v.rcur = (A.v.rcur + n - 1) % n; return AC_NONE; }
        if (a == GA_DOWN || a == GA_RIGHT) { A.v.rcur = (A.v.rcur + 1) % n; return AC_NONE; }
        if (a != GA_OK && a != GA_CANCEL) return AC_NONE;
        if (a == GA_OK && !item_ok(items[A.v.rcur])) { A.v.snd = -3; return AC_NONE; }   /* NEXT with no one left */
        if (a == GA_OK && items[A.v.rcur] != RI_END) {
            /* RETRY / NEXT: the same stage, the fighters back at their starts,
             * the fight launched at once (no VS screen, no partner question). */
            const int rank = items[A.v.rcur] == RI_RETRY ? retry_rank() : next_rank();
            const int stage = A.v.fight.stage;
            if (!rank || !prepare_fight(rank)) {
                say("OPPONENT IS UNABLE TO COMPETE."); A.v.err = 1; return AC_NONE;
            }
            A.v.fight.stage = stage;
            if (A.v.arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] the same AC2 arena again */
                A.v.screen = AS_LADDER;
                A.v.quick = 1;
                return AC_FIGHT;
            }
            /* NEXT in the Community Arena: the next AI pilot may not have
             * fought on this stage; then its first stage (2026-12-05) */
            if (!ask_stages(rank)) { say("THIS PILOT HAS ONLY FOUGHT ON STAGES YOUR IMPORT DOESN'T HAVE."); A.v.err = 1; return AC_NONE; }
            {
                int ok = 0;
                for (int i = 0; i < A.nask && !ok; ++i) ok = stage_list_fight[A.ask[i]] == stage;
                if (!ok) A.v.fight.stage = stage_list_fight[A.ask[0]];
            }
            A.v.screen = AS_LADDER;
            A.v.quick = 1;   /* no loading card (main.c, arena_take_quick) */
            return AC_FIGHT;
        }
        /* Topped the sub arena: on to MoA ARENA. */
        if (A.v.arena == ACR_GEN1_ARENA_MOA && A.v.page == 1 && moa_ranked_open()) {
            A.v.page = 0;
            say("MoA ARENA IS OPEN.");
        }
        ladder_home();
        A.v.screen = AS_LADDER;
        return AC_NONE;
    }
    }
    return AC_NONE;
}

arena_command arena_input(garage_action a) {
    if (a == GA_NONE) return AC_NONE;
    const int screen = A.v.screen, cur = A.v.cur, lcur = A.v.lcur, page = A.v.page, ask = A.v.ask, pin = A.v.pin_on;
    A.v.err = 0;
    A.v.snd = -1;
    const arena_command c = input(a);
    int k = A.v.snd == -2 ? SFX_UI_BACK : A.v.snd;   /* -3: silent */
    if (k == -1) {
        if (A.v.err) k = SFX_UI_BACK;
        else if (a == GA_OK) k = SFX_UI_OK;
        else if (a == GA_CANCEL) k = SFX_UI_BACK;
        else if (A.v.screen != screen || A.v.cur != cur || A.v.lcur != lcur || A.v.page != page || A.v.ask != ask || A.v.pin_on != pin) k = SFX_UI_CURSOR;
        else if (a == GA_LEFT || a == GA_RIGHT) k = SFX_UI_CURSOR;   /* stage */
    }
    if (k >= 0) sfx_ui(k);
    return c;
}

/* ---- drawing ---- */

static void panel(float x, float y, float w, float h) {
    ui_panel(x, y, w, h);
}

static void row_bar(float x, float y, float w) { ui_select(x - 6, y - 3, w, 14); }

static void text_right(float rx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text(rx - 8.0f * (float)SDL_strlen(t), y, t, r, g, b);
}

static float g_ui_w = 640;   /* this frame's HUD width, for hints() */

static void header(float hud_w, const char *title) {
    g_ui_w = hud_w;
    ui_back(hud_w);
    char right[48] = "";
    if (gen2_pilot_in(A.v.arena) && (A.v.screen != AS_PICK)) {   /* [Gen2] B3: your Gen 2 garage's credits */
        char c[24];
        num(gen2_garage_credits(), c, sizeof c);
        SDL_snprintf(right, sizeof right, "GEN 2  %s C", c);
    } else if (A.h) {
        char c[24];
        num(A.h->credits, c, sizeof c);
        SDL_snprintf(right, sizeof right, "COAM %s", c);
    }
    ui_header(hud_w, "ARENA", SDL_strcasecmp(title, "ARENA") && SDL_strcasecmp(title, "ARENAS") ? title : NULL, right);
}

static void message(float hud_w, int elapsed_ms) {   /* shown in the footer, by hints() */
    (void)hud_w;
    if (A.v.message_ms > 0) A.v.message_ms -= elapsed_ms;
}

static void hints(float hud_w, const char *t) { ui_footer(hud_w, t, A.v.message_ms > 0 ? A.v.message : NULL); }

static void draw_pick(float hud_w) {
    header(hud_w, "ARENA");
    if (!A.ok) {
        panel(24, 60, hud_w - 48, 60);
        acr_hud_text(40, 76, "NO ARENA OPPONENTS IN THIS IMPORT.", WHITE);
        acr_hud_text(40, 92, "RE-IMPORT YOUR DISC TO FILL THE ARENA.", DIM);
        hints(hud_w, "A / ENTER: BACK");
        return;
    }
    const float x = 40, w = 520;
    const int first = pick_first();
    int shown = 0;
    for (int i = first; i < PR_COUNT; ++i) shown += row_shown(i);
    panel(x - 16, 56, w + 32, 20 * shown + 40);
    acr_hud_text(x, 64, first ? "EX ARENA" : "ARENA", DIM);
    text_right(x + w - 120, 64, "RANK", DIM);
    text_right(x + w, 64, "STATUS", DIM);
    for (int i = first, at = 0; i < PR_COUNT; ++i) {
        if (!row_shown(i)) continue;
        const float y = 86 + 20.0f * (float)(at++) + (i >= PR_BACK ? 10 : 0);
        const int sel = A.v.cur == i;
        if (sel) row_bar(x, y, w + 12);
        char line[64];
        if (i == ROW_COMM) {   /* the Community Arena: how many builds this version has */
            const int open = A.comm.count > 0 || relay_url()[0];   /* opening it fetches the list */
            if (open) acr_hud_text(x, y, "COMMUNITY ARENA", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            else acr_hud_text(x, y, "COMMUNITY ARENA", DIM);
            if (A.comm.count) {
                SDL_snprintf(line, sizeof line, "%d", A.comm.count);
                text_right(x + w - 120, y, line, 220, 230, 235);
            }
            if (g_comm_req) text_right(x + w, y, "CHECKING", 220, 230, 235);
            else if (open) text_right(x + w, y, "OPEN", GOOD);
            else text_right(x + w, y, "EMPTY", DIM);
            continue;
        }
        if (i < PR_ARENAS) {
            const int ar = row_arena(i);
            const acr_gen1_arena_why why = row_open(i);
            const int open = why == ACR_GEN1_ARENA_OK;
            const char *name = i == ROW_MOA_SUB ? "MoA SUB-ARENA" : acr_gen1_arena_name(ar);
            if (ar == ACR_GEN1_ARENA_PP && !A.s.a[ar].places) {
                acr_hud_text(x, y, name, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
                text_right(x + w, y, "A: ADD PROJECT PHANTASMA DISC", sel ? 255 : 150, sel ? 220 : 160, sel ? 120 : 170);
                continue;
            }
            if (ar == ACR_GEN1_ARENA_PP || ar == ACR_GEN1_ARENA_MOA || ar == ACR_GEN1_ARENA_AC2 || is_acr(ar)) {
                if (open) acr_hud_text(x, y, name, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
                else acr_hud_text(x, y, name, DIM);
            } else {
                SDL_snprintf(line, sizeof line, "EX ARENA  %s", name);
                if (open) acr_hud_text(x, y, line, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
                else acr_hud_text(x, y, line, DIM);
            }
            const int me = acr_gen1_arena_rank(&A.s, ar);
            int sub_done = i == ROW_MOA_SUB && me <= ACR_GEN1_ARENA_RANKED + 1;
            for (int r = ACR_GEN1_ARENA_RANKED + 1; sub_done && r <= A.s.a[ar].places; ++r)
                if (acr_gen1_arena_is_sub_left(&A.s, ar, r)) sub_done = 0;   /* some left unbeaten below you */
            if (A.s.a[ar].places) {
                if (i == ROW_MOA) {
                    if (me <= ACR_GEN1_ARENA_RANKED) SDL_snprintf(line, sizeof line, "%d / %d", me, ACR_GEN1_ARENA_RANKED);
                    else SDL_snprintf(line, sizeof line, "-- / %d", ACR_GEN1_ARENA_RANKED);
                } else if (i == ROW_MOA_SUB) {
                    /* unranked: just how many entries it has (35 with MoA's 50 places) */
                    (void)me;
                    SDL_snprintf(line, sizeof line, "%d", A.s.a[ar].places - ACR_GEN1_ARENA_RANKED);
                } else SDL_snprintf(line, sizeof line, "%d / %d", me, A.s.a[ar].places);
                text_right(x + w - 120, y, line, open ? 220 : 120, open ? 230 : 135, open ? 235 : 145);
            }
            const char *st = why == ACR_GEN1_ARENA_NO_DATA ? "NO DATA" : !open ? "LOCKED"
                           : sub_done ? "CLEARED" : i == ROW_MOA_SUB ? "OPEN" : me == 1 ? "CHAMPION" : "OPEN";
            if (open) text_right(x + w, y, st, GOOD); else text_right(x + w, y, st, DIM);
        } else {
            acr_hud_text(x, y, "BACK", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        }
    }
    /* ARENA REPORT for the row under the cursor. */
    if (A.v.cur == ROW_COMM) {
        const float ry = 86 + 20.0f * (float)shown + 30;
        panel(x - 16, ry, w + 32, 50);
        char line[96];
        const acr_gen1_community_record *r = &A.crec;
        const int pct = r->challenges ? r->wins * 100 / r->challenges : 0;
        SDL_snprintf(line, sizeof line, "CHALLENGE %u   WIN %u (%d%%)   LOSE %u (%d%%)", r->challenges, r->wins, pct,
                     r->losses, r->challenges ? 100 - pct : 0);
        acr_hud_text(x, ry + 10, line, WHITE);
        SDL_snprintf(line, sizeof line, "BUILDS BEATEN %d / %d   PLAYERS' ACS, FRESH EACH VISIT", A.crec.beaten, A.comm.count);
        acr_hud_text(x, ry + 26, line, DIM);
    } else if (A.v.cur < PR_ARENAS && A.s.a[row_arena(A.v.cur)].places) {
        const acr_gen1_arena_ladder *l = &A.s.a[row_arena(A.v.cur)];
        const float ry = 86 + 20.0f * (float)shown + 30;
        panel(x - 16, ry, w + 32, 50);
        char line[96];
        const int pct = l->challenges ? l->wins * 100 / l->challenges : 0;
        SDL_snprintf(line, sizeof line, "CHALLENGE %u   WIN %u (%d%%)   LOSE %u (%d%%)", l->challenges, l->wins, pct,
                     l->losses, l->challenges ? 100 - pct : 0);
        acr_hud_text(x, ry + 10, line, WHITE);
        int beaten = 0;
        for (int r = 1; r < l->places; ++r) beaten += l->beaten[r - 1] != 0;
        SDL_snprintf(line, sizeof line, "OPPONENTS BEATEN %d / %d   BEST RANK %d", beaten, l->places - 1,
                     l->best ? l->best : acr_gen1_arena_rank(&A.s, row_arena(A.v.cur)));
        acr_hud_text(x, ry + 26, line, DIM);
    }
    hints(hud_w, "UP/DOWN: CHOOSE   LEFT/RIGHT: STAGE   A: ENTER   B: BACK");
}


static void ladder_title(char *title, size_t size) {
    if (is_comm(A.v.arena)) { SDL_snprintf(title, size, "COMMUNITY ARENA"); return; }
    if (A.v.arena == ACR_GEN1_ARENA_PP || A.v.arena == ACR_GEN1_ARENA_MOA || A.v.arena == ACR_GEN1_ARENA_AC2 || is_acr(A.v.arena))
        SDL_snprintf(title, size, "%s", section_title(A.v.arena, A.v.page));
    else SDL_snprintf(title, size, "EX ARENA  -  %s", acr_gen1_arena_name(A.v.arena));
}

/* The name shown for a rank: yours, or the opponent's pilot (its AC if no pilot). */
static void rank_pilot(int rank, char *out, size_t size) {
    const acr_gen1_rogue_foe *f = foe_at(rank);
    if (rank == my_rank(A.v.arena) && A.h)
        SDL_snprintf(out, size, "%.20s", A.h->pilot_name[0] ? A.h->pilot_name : "YOU");
    else SDL_snprintf(out, size, "%.20s", f ? (f->pilot[0] ? f->pilot : f->ac) : "?");
}

/* Sizes for a 4:3 CRT at 240p (owner, 2026-11-29): the HUD grid is 480
 * high, so 16 = the font's own 8 lines on the TV - the smallest used here. */
#define TXT_S 16.0f   /* labels, profile text */
#define TXT_L 24.0f   /* list names, rank */

static void txt(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(x, y, t, size, r, g, b, 255);
}
static void txt_right(float rx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    txt(rx - size * (float)SDL_strlen(t), y, t, size, r, g, b);
}

/* The ranking list (Master of Arena's): RANK  PILOT  CHALLENGE, one bar a
 * row; CLG on the ones you can challenge now, in yellow; you in green. */
static void draw_ladder(float hud_w, int elapsed_ms) {
    char title[64];
    const int me = my_rank(A.v.arena);
    ladder_title(title, sizeof title);
    header(hud_w, title);
    int rows[ROWS_MAX];
    const int count = page_rows(rows);
    const float lw = hud_w - 48 < 600 ? hud_w - 48 : 600, lx = hud_w * 0.5f - lw * 0.5f, rowh = 48, top = 76;
    /* MoA SUB-ARENA and the Community Arena are unranked: no rank numbers. */
    const int unranked = (A.v.arena == ACR_GEN1_ARENA_MOA && A.v.page == 1) || is_comm(A.v.arena);
    const int comm = is_comm(A.v.arena);
    if (!unranked || comm) txt(lx + 8, 54, "RANK", TXT_S, DIM);
    txt(lx + 96, 54, comm ? "AI PILOT" : "PILOT", TXT_S, DIM);   /* (every Community Arena entry is flown by AI) */
    if (comm) txt(lx + 248, 54, !A.v.comm_newest && A.comm.ranked ? "BY RANK" : "NEWEST FIRST", TXT_S, DIM);
    txt_right(lx + lw - 8, 54, "CHALLENGE", TXT_S, DIM);
    /* Screen motion (ui_motion.h): the rows arrive one after another; when your
     * place has changed since the list was last up, your row travels from the
     * old place to the new one, its number runs to the new rank and an arrow
     * says how far (about 2.5 s). */
    static ui_motion s_mo;
    static int s_seen[16], s_chg_arena = -1, s_chg_by;
    static uint64_t s_chg_at;
    const uint64_t now = SDL_GetTicks();
    const int mo = ui_motion_ms(&s_mo, A.v.arena * 8 + A.v.page), live = ui_motion_on();
    if (me > 0 && A.v.arena >= 0 && A.v.arena < 16) {
        if (s_seen[A.v.arena] && s_seen[A.v.arena] != me) { s_chg_arena = A.v.arena; s_chg_by = s_seen[A.v.arena] - me; s_chg_at = now; }
        s_seen[A.v.arena] = me;
    }
    const int chg_ms = live && s_chg_arena == A.v.arena && now - s_chg_at < 2600 ? (int)(now - s_chg_at) : -1;
    for (int i = 0; i < LADDER_ROWS && A.v.ltop + i < count; ++i) {
        const int rank = rows[A.v.ltop + i];
        const float in = ui_motion_row(mo, i);
        if (in <= 0.0f) continue;
        const float cf = rank == me && chg_ms >= 0 ? ui_motion_ease((float)(chg_ms - 250) / 900.0f) : 1.0f;
        const float travel = (float)SDL_clamp(rank == me && chg_ms >= 0 ? s_chg_by : 0, -2, 2) * rowh * (1.0f - cf);
        const float y = top + rowh * (float)i + travel, ty = y + (rowh - 6 - TXT_L) * 0.5f;
        const float rx = lx + (1.0f - in) * 48.0f;
        const int sel = A.v.ltop + i == A.v.lcur;
        panel(rx, y, lw, rowh - 6);
        if (sel) ui_select(rx + 3, y + 3, lw - 6, rowh - 12);   /* fills the row (row_bar is for 8-unit text) */
        if (rank == me && live) ui_motion_corners(rx + 1, y + 1, lw - 2, rowh - 8, now, 0x8c, 0xe0, 0x9a);   /* your row */
        char line[64];
        if (!unranked) {
            SDL_snprintf(line, sizeof line, "%d", rank == me && chg_ms >= 0 ? rank + (int)((float)s_chg_by * (1.0f - cf)) : rank);
            txt_right(rx + 72, ty, line, TXT_L, WHITE);
        } else if (comm) {   /* the community rankings' place (docs/RANKINGS.md); NEW until ranked */
            const int cr = rank >= 1 && rank <= A.comm.count ? A.comm.e[rank - 1].rank : 0;
            if (cr) { SDL_snprintf(line, sizeof line, "%d", cr); txt_right(rx + 72, ty, line, TXT_L, WHITE); }
            else if (!live || (now / 450) % 4 != 3) txt_right(rx + 72, ty, "NEW", TXT_S, DIM);
        }
        char name[64];
        rank_pilot(rank, name, sizeof name);
        SDL_snprintf(line, sizeof line, "%.16s", name);
        const int can = rank != me && fightable(rank) && why_at(rank) == ACR_GEN1_ARENA_OK;
        if (rank == me) txt(rx + 96, ty, line, TXT_L, GOOD);
        else if (can) txt(rx + 96, ty, line, TXT_L, HILITE);
        else txt(rx + 96, ty, line, TXT_L, WHITE);
        if (rank == me && chg_ms >= 0 && (chg_ms > 600 || (chg_ms / 100) % 2 == 0)) {   /* how far you moved */
            const int up = s_chg_by > 0;
            const float ax = rx + lw - 112, ay = ty + 4 + (up ? -1.0f : 1.0f) * 3.0f * SDL_sinf((float)chg_ms * 0.012f);
            for (int k = 0; k < 8; ++k)   /* a small arrow head, up or down */
                acr_hud_rect(ax + 8 - (float)k, up ? ay + (float)k : ay + 15 - (float)k, 2.0f * (float)k + 2, 1,
                             up ? 0x8c : 0xff, up ? 0xe0 : 0x5a, up ? 0x9a : 0x4e, 255, 1);
            acr_hud_rect(ax + 5, up ? ay + 8 : ay, 8, 8, up ? 0x8c : 0xff, up ? 0xe0 : 0x5a, up ? 0x9a : 0x4e, 255, 1);
            SDL_snprintf(line, sizeof line, "%d", up ? s_chg_by : -s_chg_by);
            if (up) txt(ax + 24, ty + 4, line, TXT_S, GOOD); else txt(ax + 24, ty + 4, line, TXT_S, BAD);
        }
        if (is_comm(A.v.arena) && comm_beaten(rank)) txt_right(rx + lw - 16, ty, "WON", TXT_L, GOOD);   /* beaten: a rematch now */
        else if (can) txt_right(rx + lw - 16, ty, "CLG", TXT_L, HILITE);
        if (can && sel && live) {   /* the open challenge: a mark runs along the row's foot */
            const float u = (float)(now % 1400u) / 1400.0f;
            acr_hud_rect(rx + 6 + (lw - 52) * u, y + rowh - 11, 40, 1, 0xff, 0xec, 0xc8, (uint8_t)(220.0f * (1.0f - u)), 1);
        }
    }
    if (count > LADDER_ROWS) {   /* scroll marks */
        if (A.v.ltop > 0) txt(lx + lw + 4, top + 12, "^", TXT_S, HILITE);
        if (A.v.ltop + LADDER_ROWS < count) txt(lx + lw + 4, top + rowh * (LADDER_ROWS - 1) + 12, "v", TXT_S, HILITE);
    }
    const int sk = season_k(A.v.arena);
    if (sk >= 0) {   /* the season strip under the list (docs/SEASONS.md) */
        char when[16], strip[80];
        acr_gen1_season_name(A.s.season.key ? A.s.season.key : season_now(), when, sizeof when);
        const int t = acr_gen1_season_tier(&A.s.season, sk), d = season_days_left();
        SDL_snprintf(strip, sizeof strip, "%s: %d DAY%s LEFT", when, d, d == 1 ? "" : "S");
        acr_hud_rect(lx, 412, lw, 24, 0, 0, 0, 150, 1);
        txt(lx + 8, 416, strip, TXT_S, HILITE);
        if (t) txt_right(lx + lw - 8, 416, acr_gen1_season_tier_name(sk, t), TXT_S, GOOD);
        else txt_right(lx + lw - 8, 416, "NO TIER YET", TXT_S, WHITE);
    }
    message(hud_w, elapsed_ms);
    if (sk >= 0)
        hints(hud_w, comm ? "UP/DOWN: PILOT   A: PROFILE   X: SORT   Y: SEASON   B: BACK"
                          : "UP/DOWN: PILOT   LEFT/RIGHT: PAGE   A: PROFILE   Y: SEASON   B: BACK");
    else hints(hud_w, "UP/DOWN: PILOT   LEFT/RIGHT: PAGE   A: PROFILE   B: BACK");
}

/* `text` word-wrapped into lines of `cols` characters from (x, y), at most
 * `rows` lines. */
static void draw_wrapped(float x, float y, int cols, int rows, float size, float lh, const char *text) {
    char line[128];
    const char *p = text;
    for (int r = 0; r < rows && *p; ++r) {
        while (*p == ' ') ++p;
        int n = (int)SDL_strlen(p), cut = n;
        if (n > cols) {
            cut = cols;
            while (cut > 0 && p[cut] != ' ') --cut;
            if (cut == 0) cut = cols;
        }
        if (cut > (int)sizeof line - 1) cut = (int)sizeof line - 1;
        SDL_memcpy(line, p, (size_t)cut);
        line[cut] = 0;
        txt(x, y + lh * (float)r, line, size, WHITE);
        p += cut;
    }
}

/* Text cut into lines of at most cols characters, at spaces (as
 * draw_wrapped does). Returns the count. */
static int wrap_lines(const char *text, int cols, char out[][128], int max) {
    int n = 0;
    const char *p = text;
    while (*p && n < max) {
        while (*p == ' ') ++p;
        if (!*p) break;
        int len = (int)SDL_strlen(p), cut = len;
        if (len > cols) {
            cut = cols;
            while (cut > 0 && p[cut] != ' ') --cut;
            if (cut == 0) cut = cols;
        }
        if (cut > 127) cut = 127;
        SDL_memcpy(out[n], p, (size_t)cut);
        out[n++][cut] = 0;
        p += cut;
    }
    return n;
}

/* What A does on a profile, in the footer. */
static void profile_hints(float hud_w, int rank, int mine, const acr_gen1_rogue_foe *f) {
    const char *hint = "UP/DOWN: PILOT   B: LIST";
    if (!mine && f && fightable(rank)) {
        const acr_gen1_arena_why why = why_at(rank);
        if (why != ACR_GEN1_ARENA_OK) hint = acr_gen1_arena_why_text(why);
        else if (is_rematch(A.v.arena, rank)) hint = is_comm(A.v.arena) ? "UP/DOWN: PILOT   A: REMATCH   B: LIST   Y: REPORT"
                                                                          : "UP/DOWN: PILOT   A: REMATCH   B: LIST";
        else hint = is_comm(A.v.arena) ? "UP/DOWN: PILOT   A: CHALLENGE   B: LIST   Y: REPORT"
                                       : "UP/DOWN: PILOT   A: CHALLENGE   B: LIST";
    }
    hints(hud_w, hint);
}

/* ACR ARENA / DEEP LEAGUE profile (owner, 2026-12-15: lay it out to fit all
 * the text rather than turn pages). A shorter top row: one panel with the
 * emblem, rank, pilot, AC, class and team (60% of the width), the AC beside it; then a text box
 * the full width of the screen, 9 lines of 36 characters at the profile
 * size, the AC's story in white and its ties (only some ACs have them) in
 * yellow under it. tools/arena/acr_arena_check.py keeps every AC's text
 * within the 9 lines. */
#define ACR_TEXT_LINES 9
static void draw_acr_profile(float hud_w, int elapsed_ms) {
    char title[64], line[96];
    const int me = my_rank(A.v.arena);
    ladder_title(title, sizeof title);
    header(hud_w, title);
    const int rank = cursor_rank();
    const acr_gen1_rogue_foe *f = foe_at(rank);
    const int mine = rank == me && A.h;
    const acr_league *L = acr_of(A.v.arena);
    const float W = hud_w - 32 < 608 ? hud_w - 32 : 608, x0 = hud_w * 0.5f - W * 0.5f;
    const float top = 50, th = 172, lw = W * 0.60f, px = x0 + lw + 8, pw = W - lw - 8;
    /* emblem, RANK, then PILOT / AC / CLASS / TEAM as label + value rows */
    panel(x0, top, lw, th);
    const uint32_t em = mine ? 0 : vs_emblem(A.import_dir, A.v.arena, acr_gen1_arena_holder(&A.s, A.v.arena, rank));
    if (em) acr_hud_sprite(em, 64, 64, 0, 0, 64, 64, x0 + 10, top + 8, 64, 64, 255, 255, 255, 255, ACR_HUD_ALPHA);
    const float rx = em ? x0 + 88 : x0 + 12;
    txt(rx, top + 14, "RANK", TXT_S, DIM);
    SDL_snprintf(line, sizeof line, "%d", rank);
    txt(rx, top + 38, line, TXT_L, WHITE);
    const int cl = f ? acr_class_of(A.v.arena, f->rank) : -1;
    const char *rows[4][2] = {
        { "PILOT", mine ? (A.h->pilot_name[0] ? A.h->pilot_name : "YOU") : (f ? f->pilot : "?") },
        { "AC", mine ? A.h->ac_name : (f ? f->ac : "?") },
        { "CLASS", "" },
        { "TEAM", "" },
    };
    char cls[48];
    if (cl >= 0) { SDL_snprintf(cls, sizeof cls, "%c %s", L->letter[cl], L->cname[cl]); rows[2][1] = cls; }
    if (!mine && f && f->rank >= 1 && f->rank <= ACR_PLACES - 1) rows[3][1] = L->team[f->rank - 1][0] ? L->team[f->rank - 1] : "SOLO";
    const float vx = x0 + 100, vw = x0 + lw - 10 - vx;
    for (int i = 0; i < 4; ++i) {
        if (!rows[i][1][0]) continue;
        const float y = top + 84 + 22.0f * (float)i;
        txt(x0 + 12, y, rows[i][0], TXT_S, DIM);
        /* a long value steps down a size rather than being cut */
        const float sz = (float)SDL_strlen(rows[i][1]) * TXT_S > vw ? 12.0f : TXT_S;
        SDL_snprintf(line, sizeof line, "%.*s", (int)(vw / sz), rows[i][1]);
        if (i == 0) txt(vx, y + (TXT_S - sz) * 0.5f, line, sz, HILITE);
        else txt(vx, y + (TXT_S - sz) * 0.5f, line, sz, WHITE);
    }
    /* the AC */
    panel(px, top, pw, th);
    if (mine || f) {
        int parts[SLOT_COUNT];
        for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = mine ? A.h->fitted[s] : f->parts[s];
        if (mine && g_draw_paint)
            g_draw_paint(parts, (const uint8_t (*)[4][3])A.h->paint, px + 4, top + 4, pw - 8, th - 8, 1.0f, profile_yaw(parts), 0, 1.0f);
        else draw_ac_picture(parts, mine ? (const uint8_t (*)[3])A.h->colours : f->colours, px + 4, top + 4, pw - 8, th - 8);
    }
    /* the story, then the ties */
    const float by = top + th + 8, bh = UI_BOTTOM - 6 - by, tx = x0 + 12;
    panel(x0, by, W, bh);
    const int cols = (int)((W - 24) / TXT_S);
    char a[ACR_TEXT_LINES][128], b[ACR_TEXT_LINES][128], tl[160];
    const char *about = mine ? "YOU." : f && f->about[0] ? f->about : "NO PROFILE TEXT.";
    const int na = wrap_lines(about, cols, a, ACR_TEXT_LINES);
    const char *ties = !mine && f && f->rank >= 1 && f->rank < ACR_PLACES ? L->ties[f->rank - 1] : "";
    SDL_snprintf(tl, sizeof tl, "TIES: %s", ties);
    const int nb = ties[0] ? wrap_lines(tl, cols, b, ACR_TEXT_LINES - na) : 0;
    const float pitch = 20.0f;
    for (int i = 0; i < na; ++i) txt(tx, by + 12 + pitch * (float)i, a[i], TXT_S, WHITE);
    for (int i = 0; i < nb; ++i) txt(tx, by + 18 + pitch * (float)(na + i), b[i], TXT_S, HILITE);   /* 6 px apart from the story */
    message(hud_w, elapsed_ms);
    profile_hints(hud_w, rank, mine, f);
}

/* The pilot's profile (Master of Arena's): RANK box, PILOT / AC box, the AC
 * on the right, the emblem and profile text in the wide box below. No prize
 * box (owner, 2026-11-29); what A does is in the footer. */
static void draw_profile(float hud_w, int elapsed_ms) {
    if (is_acr(A.v.arena)) { draw_acr_profile(hud_w, elapsed_ms); return; }
    char title[64], line[96];
    const int me = my_rank(A.v.arena);
    ladder_title(title, sizeof title);
    header(hud_w, title);
    const int rank = cursor_rank();
    const int unranked = (A.v.arena == ACR_GEN1_ARENA_MOA && A.v.page == 1) || is_comm(A.v.arena);
    const acr_gen1_rogue_foe *f = foe_at(rank);
    const int mine = rank == me && A.h;
    const float W = hud_w - 32 < 608 ? hud_w - 32 : 608, x0 = hud_w * 0.5f - W * 0.5f;
    const float lw = W * 0.50f, px = x0 + lw + 8, pw = W - lw - 8;
    /* RANK (+ Human PLUS on the right) */
    panel(x0, 50, lw, 52);
    txt(x0 + 12, 50 + 18, "RANK", TXT_S, DIM);
    if (is_comm(A.v.arena) && rank >= 1 && rank <= A.comm.count && A.comm.e[rank - 1].rank) {
        /* the community rankings: place, then its record (won-lost-drawn) */
        const acr_gen1_community_entry *ce = &A.comm.e[rank - 1];
        SDL_snprintf(line, sizeof line, "%d", ce->rank);
        txt(x0 + 88, 50 + 14, line, TXT_L, WHITE);
        SDL_snprintf(line, sizeof line, "%u-%u-%u", (unsigned)ce->wins, (unsigned)ce->losses, (unsigned)ce->draws);
        txt_right(x0 + lw - 12, 50 + 18, line, TXT_S, DIM);
    } else if (is_comm(A.v.arena)) txt(x0 + 88, 50 + 14, "NEW", TXT_L, WHITE);
    else if (unranked) txt(x0 + 88, 50 + 14, "-", TXT_L, WHITE);
    else { SDL_snprintf(line, sizeof line, "%d", rank); txt(x0 + 88, 50 + 14, line, TXT_L, WHITE); }
    /* PILOT / AC */
    panel(x0, 110, lw, 190);
    {
        const char *pil = mine ? (A.h->pilot_name[0] ? A.h->pilot_name : "YOU") : (f ? f->pilot : "?");
        const char *g2n_ = mine && gen2_pilot_in(A.v.arena) ? gen2_garage_ac_name() : NULL;   /* [Gen2] B3 */
        const char *acn = mine ? (gen2_pilot_in(A.v.arena) ? (g2n_ ? g2n_ : "GEN 2 TEST AC") : A.h->ac_name) : (f ? f->ac : "?");
        const int fit = (int)((lw - 24) / TXT_L);
        /* a long name steps down a size rather than being cut */
        const float ps = (int)SDL_strlen(pil) > fit ? TXT_S : TXT_L, as = (int)SDL_strlen(acn) > fit ? TXT_S : TXT_L;
        {
            const int comm = !mine && is_comm(A.v.arena);
            txt(x0 + 12, 110 + 30, comm ? "AI PILOT" : "PILOT", TXT_S, DIM);
            if (comm)   /* ghost pilots (2026-12-16): whose habits fly it */
                txt(x0 + 12, 110 + 162, comm_is_ghost(rank) ? "PLAYER'S AI GHOST" : "FLOWN BY HARD AI", TXT_S, 0xf2, 0xb3, 0x3d);
            SDL_snprintf(line, sizeof line, "%.*s", (int)((lw - 24) / ps), pil);
            txt(x0 + 12, 110 + 52 + (TXT_L - ps) * 0.5f, line, ps, HILITE);
            txt(x0 + 12, 110 + 106, "AC", TXT_S, DIM);
            SDL_snprintf(line, sizeof line, "%.*s", (int)((lw - 24) / as), acn);
            txt(x0 + 12, 110 + 128 + (TXT_L - as) * 0.5f, line, as, WHITE);
        }
    }
    /* the AC */
    panel(px, 50, pw, 250);
    if (mine || f) {
        int parts[SLOT_COUNT];
        for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = mine ? A.h->fitted[s] : f->parts[s];
        if (!mine && is_comm(A.v.arena) && g_draw_paint && rank >= 1 && rank <= A.comm.count)   /* each part its own colours */
            g_draw_paint(parts, (const uint8_t (*)[4][3])A.comm.e[rank - 1].b.paint, px + 4, 54, pw - 8, 242, 1.0f,
                         profile_yaw(parts), 0, 1.0f);
        /* Your own AC: its CHANGE COLOR paint, each part its own (it was
         * drawn in the old four-colour field, the default green; 2026-12-03). */
        else if (mine && g_draw_paint)
            g_draw_paint(parts, (const uint8_t (*)[4][3])A.h->paint, px + 4, 54, pw - 8, 242, 1.0f, profile_yaw(parts), 0, 1.0f);
        else draw_ac_picture(parts, mine ? (const uint8_t (*)[3])A.h->colours : f->colours, px + 4, 54, pw - 8, 242);
    }
    /* emblem + profile text */
    const float by = 308, bh = 116;   /* 4 lines (owner: shorter, 2026-11-29) */
    panel(x0, by, W, bh);
    const uint32_t em = mine ? 0
                      : is_comm(A.v.arena) ? comm_emblem(rank)
                      : vs_emblem(A.import_dir, A.v.arena, acr_gen1_arena_holder(&A.s, A.v.arena, rank));
    const float es = 84, tx = em ? x0 + es + 28 : x0 + 16;
    if (em) acr_hud_sprite(em, 64, 64, 0, 0, 64, 64, x0 + 14, by + 16, es, es, 255, 255, 255, 255, ACR_HUD_ALPHA);
    const char *about = mine ? "" : (f ? f->about : "");
    const int cols = (int)((x0 + W - 12 - tx) / TXT_S);
    if (about && about[0]) draw_wrapped(tx, by + 16, cols, 4, TXT_S, 22, about);
    else draw_wrapped(tx, by + 16, cols, 4, TXT_S, 22, mine ? "YOU." : "NO PROFILE TEXT. RE-IMPORT YOUR DISC.");
    message(hud_w, elapsed_ms);
    /* what A does, in the footer */
    profile_hints(hud_w, rank, mine, f);
}

/* REPORT THIS BUILD? over the profile (a Community Arena build). */
static void draw_report(float hud_w, int elapsed_ms) {
    draw_profile(hud_w, elapsed_ms);
    const acr_gen1_rogue_foe *f = foe_at(cursor_rank());
    char name[48], line[96];
    foe_name(f, name, sizeof name);
    SDL_snprintf(line, sizeof line, "REPORT %s?", name);
    static const char *const k_lines[] = {
        "FOR AN OFFENSIVE NAME OR BUILD.",
        "IT'S HIDDEN ON THIS PC AT ONCE, AND",
        "THE GAME'S OWNER IS TOLD SO THEY CAN",
        "TAKE IT DOWN FOR EVERYONE.",
    };
    float w = 8.0f * (float)SDL_strlen(line) + 48;
    for (int i = 0; i < 4; ++i) if (8.0f * (float)SDL_strlen(k_lines[i]) + 48 > w) w = 8.0f * (float)SDL_strlen(k_lines[i]) + 48;
    const float h = 168, x = hud_w * 0.5f - w * 0.5f, y = 240 - h * 0.5f;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    acr_hud_text(x + 24, y + 16, line, WHITE);
    for (int i = 0; i < 4; ++i) acr_hud_text(x + 24, y + 40 + 16.0f * (float)i, k_lines[i], DIM);
    const float by = y + h - 40, cx = x + w * 0.5f;
    if (A.v.rep_yes) row_bar(cx - 88, by, 3 * 8 + 12); else row_bar(cx + 40, by, 2 * 8 + 12);
    acr_hud_text(cx - 88, by, "YES", A.v.rep_yes ? 255 : 150, A.v.rep_yes ? 220 : 160, A.v.rep_yes ? 120 : 170);
    acr_hud_text(cx + 40, by, "NO", A.v.rep_yes ? 150 : 255, A.v.rep_yes ? 160 : 220, A.v.rep_yes ? 170 : 120);
}

static void draw_ask(float hud_w, int elapsed_ms) {
    draw_profile(hud_w, elapsed_ms);
    const acr_gen1_rogue_foe *f = foe_at(cursor_rank());
    char name[48], line[96];
    foe_name(f, name, sizeof name);
    SDL_snprintf(line, sizeof line, "%s %s?", is_rematch(A.v.arena, cursor_rank()) ? "REMATCH" : "CHALLENGE", name);
    /* The window carries the stage's preview (owner, 2026-12-02): a 4:3
     * picture over the stage select. */
    const float pvw = 320, pvh = 240;
    const float w = 8.0f * (float)SDL_strlen(line) + 48 > pvw + 48 ? 8.0f * (float)SDL_strlen(line) + 48 : pvw + 48;
    const float h = 128 + pvh, x = hud_w * 0.5f - w * 0.5f, y = 240 - h * 0.5f;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);   /* the profile dimmed behind: the window is big now */
    ui_popup(x, y, w, h);
    acr_hud_text(x + 24, y + 14, line, WHITE);
    /* (2026-12-06 play-test: say why the list is short when the entry's
     * pilot has a stage list, PR #311) */
    const int rk = cursor_rank();
    const int only = is_comm(A.v.arena) && rk >= 1 && rk <= A.comm.count && A.comm.e[rk - 1].nstage > 0;
    acr_hud_text(x + 24, y + 32, only ? "NO TIME LIMIT. ONLY STAGES IT KNOWS." : "NO TIME LIMIT", DIM);
    /* the stage select in place of YES / NO: no names, the preview and its
     * place in the list (owner, 2026-12-03) */
    if (A.v.arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] the AC2 arenas, with their names */
        const int id = A.nac2 ? A.ac2_ids[A.ac2_at] : -1;
        stage_list_pick_draw(id, A.ac2_at, A.nac2, x + w * 0.5f - pvw * 0.5f, y + 52, pvw, pvh, 1);
        if (A.nac2) text_right(x + w - 24, y + 32, stage_name(id), WHITE);
    } else {
        int at = 0;
        for (int k = 0; k < A.nask; ++k) if (stage_list_fight[A.ask[k]] == ask_now()) at = k;
        stage_list_pick_draw(ask_now(), at, A.nask, x + w * 0.5f - pvw * 0.5f, y + 52, pvw, pvh, 1);
    }
    static const char k_keys[] = "A: FIGHT   B: BACK   LEFT/RIGHT: STAGE";
    acr_hud_text(x + w * 0.5f - 4.0f * (float)(sizeof k_keys - 1), y + h - 24, k_keys, DIM);
}

static void draw_result(float hud_w) {
    header(hud_w, section_title(A.v.arena, A.v.page));
    const float w = 440, x = hud_w * 0.5f - w * 0.5f, y = 110;
    panel(x, y, w, 230);
    char line[96], c[24];
    const char *word = A.v.pay.won ? "YOU WIN" : "YOU LOSE";
    /* Result flair (docs/CHANGELOG.md, 2026-12-17 "Arena result flair"): rt = ms since
     * this screen came up; ACR_NO_FLAIR=1 draws it still, as before. */
    static int rf_off = -1;
    static Uint64 rf_t0, rf_last;
    if (rf_off < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); rf_off = e && *e && *e != '0'; }
    const Uint64 rf_now = SDL_GetTicks();
    if (rf_now - rf_last > 250 || ui_transition_input_blocked(rf_now)) rf_t0 = rf_now;   /* just opened, or still under the RETURNING card */
    rf_last = rf_now;
    const int rt = rf_off ? 1000000 : (int)SDL_min(rf_now - rf_t0, (Uint64)1000000);
    const float rup = SDL_clamp((float)(rt - 350) / 700.0f, 0.0f, 1.0f), rcount = 1.0f - (1.0f - rup) * (1.0f - rup);   /* numbers count up */
    /* the word stamps down, a line runs out under it, a win glints */
    const float ws = rt < 220 ? 44.0f - 20.0f * (float)rt / 220.0f : 24.0f;
    const float wx = x + w * 0.5f - ws * (float)SDL_strlen(word) * 0.5f, wy = y + 18 - (ws - 24.0f) * 0.5f;
    if (A.v.pay.won) acr_hud_text_size(wx, wy, word, ws, GOOD, 255);
    else acr_hud_text_size(wx, wy, word, ws, BAD, 255);
    if (!rf_off && rt >= 220) {
        const float lf = SDL_min(1.0f, (float)(rt - 220) / 300.0f), lw = (w - 48) * (1.0f - (1.0f - lf) * (1.0f - lf));
        if (A.v.pay.won) acr_hud_rect(x + w * 0.5f - lw * 0.5f, y + 48, lw, 2, GOOD, 255, 1);
        else acr_hud_rect(x + w * 0.5f - lw * 0.5f, y + 48, lw, 2, BAD, 255, 1);
        if (rt < 420) acr_hud_rect(x + 2, y + 10, w - 4, 40, 255, 255, 255, (uint8_t)(120 - (rt - 220) * 120 / 200), 1);
        if (A.v.pay.won) {
            static const float k_gl[4][2] = { { -120, 4 }, { 118, -2 }, { -96, 26 }, { 104, 24 } };
            for (int q = 0; q < 4; ++q) {
                const int ph = (rt + q * 410) % 1700;
                if (ph >= 600) continue;
                const float a = ph < 300 ? (float)ph / 300.0f : (float)(600 - ph) / 300.0f, r = 2.0f + 5.0f * a;
                const float gx = x + w * 0.5f + k_gl[q][0], gy = y + 22 + k_gl[q][1];
                acr_hud_line(gx - r, gy, gx + r + 1, gy, 255, 244, 190, (uint8_t)(255.0f * a));
                acr_hud_line(gx, gy - r, gx, gy + r + 1, 255, 244, 190, (uint8_t)(255.0f * a));
            }
        }
    }
    acr_hud_text(x + 24, y + 62, A.v.pay_foe, WHITE);
    /* A sub-arena fight (unranked): no rank numbers in the result. */
    const int unranked = A.v.arena == ACR_GEN1_ARENA_MOA && A.v.pay.old_rank > ACR_GEN1_ARENA_RANKED;
    if (is_comm(A.v.arena)) {   /* no rank, no prize */
        if (A.v.pay.won) {
            acr_hud_text(x + 24, y + 86, A.v.comm_was_beaten ? "REMATCH WON." : "A NEW BUILD BEATEN.", HILITE);
            SDL_snprintf(line, sizeof line, "BUILDS BEATEN  %d / %d", A.crec.beaten, A.comm.count);
            acr_hud_text(x + 24, y + 110, line, WHITE);
        } else {
            acr_hud_text(x + 24, y + 86, A.v.comm_was_beaten ? "REMATCH LOST." : "NOT THIS TIME.", WHITE);
        }
        acr_hud_text(x + 24, y + 138, "NO PRIZE MONEY HERE. SEASON PRIZES AT MONTH END.", WHITE);
        {
            const int t_ = acr_gen1_season_tier(&A.s.season, ACR_GEN1_SEASON_COMM);
            SDL_snprintf(line, sizeof line, "SEASON  %d BUILDS BEATEN  %s", A.s.season.ncomm, t_ ? acr_gen1_season_tier_name(ACR_GEN1_SEASON_COMM, t_) : "");
            acr_hud_text(x + 24, y + 186, line, HILITE);
        }
        if (A.v.fight_disc >= 1 && A.v.fight_disc <= A.comm.count) {
            SDL_snprintf(line, sizeof line, "SHARE CODE  %s", A.comm.e[A.v.fight_disc - 1].code);
            acr_hud_text(x + 24, y + 162, line, WHITE);
        }
    } else if (A.v.pay.rematch) {
        if (unranked) SDL_snprintf(line, sizeof line, "REMATCH");
        else SDL_snprintf(line, sizeof line, "REMATCH: RANK STAYS %d", A.v.pay.old_rank);
        acr_hud_text(x + 24, y + 86, line, WHITE);
        acr_hud_text(x + 24, y + 110, "NO PRIZE IN A REMATCH. GOOD FIGHT.", DIM);
    } else if (A.v.pay.won) {
        if (!unranked) {
            /* the new rank rolls up from the old one */
            SDL_snprintf(line, sizeof line, "RANK  %d  >  %d", A.v.pay.old_rank,
                         A.v.pay.old_rank + (int)((float)(A.v.pay.new_rank - A.v.pay.old_rank) * rcount + (A.v.pay.new_rank < A.v.pay.old_rank ? -0.5f : 0.5f)));
            acr_hud_text(x + 24, y + 86, line, HILITE);
        }
        if (A.v.pay.money) {   /* a repeat win over the same opponent: no prize line */
            num((long)((float)A.v.pay.money * rcount + 0.5f), c, sizeof c);
            SDL_snprintf(line, sizeof line, "PRIZE MONEY   %s C", c);
            acr_hud_text(x + 24, y + 110, line, WHITE);
            if (A.v.pay_gen2) acr_hud_text(x + 24, y + 126, "PAID INTO YOUR GEN 2 GARAGE.", DIM);   /* [Gen2] B3 */
        }
        if (A.v.pay.prize_id >= 0) {
            acr_hud_text(x + 24, y + 138, "SPECIAL PARTS OBTAINED", GOOD);
            if (A.v.pay.part_cat >= 0) acr_hud_text(x + 24, y + 154, part_name(A.v.pay.part_cat, A.v.pay.part_index), HILITE);
            else acr_hud_text(x + 24, y + 154, "(A PART THIS BUILD DOESN'T HAVE YET)", DIM);
        }
        if (A.v.purse) {   /* the season purse: a first win this season over an AC paid before */
            num((long)((float)A.v.purse * rcount + 0.5f), c, sizeof c);
            SDL_snprintf(line, sizeof line, "SEASON PURSE   %s C", c);
            acr_hud_text(x + 24, A.v.pay.money ? y + 126 : y + 110, line, GOOD);
        }
        if (A.v.pay.new_rank == 1) acr_hud_text(x + 24, y + 182, "YOU ARE THE TOP OF THIS ARENA.", HILITE);
        if (season_k(A.v.arena) > 0) {
            const int sk_ = season_k(A.v.arena), t_ = acr_gen1_season_tier(&A.s.season, sk_);
            SDL_snprintf(line, sizeof line, "SEASON BEST #%d  %s", A.s.season.best[sk_], acr_gen1_season_tier_name(sk_, t_));
            acr_hud_text(x + 24, y + 204, line, WHITE);
        }
    } else {
        if (!unranked) {
            SDL_snprintf(line, sizeof line, "RANK  %d", A.v.pay.old_rank);
            acr_hud_text(x + 24, y + 86, line, WHITE);
        }
        acr_hud_text(x + 24, y + 110, "NO PRIZE. REPAIR, REBUILD, TRY AGAIN.", DIM);
    }
    {   /* END / RETRY / NEXT, big, side by side (240p) */
        static const char *const k_word[3] = { "END", "RETRY", "NEXT" };
        int items[3];
        const int n = result_items(items);
        if (A.v.rcur >= n) A.v.rcur = n - 1;
        const float bw = 110, gap = 16, bx = hud_w * 0.5f - (n * bw + (n - 1) * gap) * 0.5f, by = y + 240;
        for (int i = 0; i < n; ++i) {
            const float ix = bx + i * (bw + gap);
            const int sel = i == A.v.rcur;
            panel(ix, by, bw, 34);
            if (sel) ui_select(ix + 4, by + 4, bw - 8, 26);
            const char *t = k_word[items[i]];
            const float tx = ix + bw * 0.5f - 14.0f * (float)SDL_strlen(t) * 0.5f;
            if (!item_ok(items[i])) acr_hud_text_size(tx, by + 10, t, 14, DIM, 255);
            else if (sel) acr_hud_text_size(tx, by + 10, t, 14, HILITE, 255);
            else acr_hud_text_size(tx, by + 10, t, 14, WHITE, 255);
        }
    }
    hints(hud_w, "LEFT / RIGHT: CHOOSE   A: OK");
}

/* The season's page (Y on the Community Arena's / ACR ARENA's / DEEP LEAGUE's
 * list): the three arenas' season standing, tier, prize and the next step,
 * then the latest titles won. Sized for 480 lines (16 / 24 px text). */
static void draw_season(float hud_w) {
    char when[16], line[96], cs[24];
    const uint32_t key = A.s.season.key ? A.s.season.key : season_now();
    acr_gen1_season_name(key, when, sizeof when);
    SDL_snprintf(line, sizeof line, "SEASON %s", when);
    header(hud_w, line);
    const float lw = hud_w - 40 < 600 ? hud_w - 40 : 600, lx = hud_w * 0.5f - lw * 0.5f;
    const int d = season_days_left();
    SDL_snprintf(line, sizeof line, "%d DAY%s LEFT. NEW SEASON EACH MONTH.", d, d == 1 ? "" : "S");
    txt(lx + 8, 42, line, TXT_S, WHITE);
    const acr_gen1_season *s = &A.s.season;
    static const int k_order[3] = { ACR_GEN1_SEASON_ACR, ACR_GEN1_SEASON_DEEP, ACR_GEN1_SEASON_COMM };
    for (int i = 0; i < 3; ++i) {
        const int k = k_order[i];
        const float y = 66 + 94.0f * (float)i;
        acr_hud_rect(lx, y, lw, 88, 0, 0, 0, 160, 1);   /* a dark pane: the text stays readable */
        panel(lx, y, lw, 88);
        const int here = season_k(A.v.arena) == k;
        if (here) txt(lx + 12, y + 8, acr_gen1_season_arena_name(k), TXT_L, HILITE);
        else txt(lx + 12, y + 8, acr_gen1_season_arena_name(k), TXT_L, WHITE);
        const int t = acr_gen1_season_tier(s, k);
        if (t) txt_right(lx + lw - 12, y + 8, acr_gen1_season_tier_name(k, t), TXT_L, GOOD);
        else txt_right(lx + lw - 12, y + 12, "NO TIER YET", TXT_S, WHITE);
        num((long)acr_gen1_season_prize(k, t), cs, sizeof cs);
        if (k == ACR_GEN1_SEASON_COMM)
            SDL_snprintf(line, sizeof line, "%d BUILDS BEATEN   PRIZE %s C", s->ncomm, t ? cs : "0");
        else if (s->best[k])
            SDL_snprintf(line, sizeof line, "BEST #%d   %d WINS   PRIZE %s C", s->best[k], s->wins[k], t ? cs : "0");
        else SDL_snprintf(line, sizeof line, "%d WINS   PRIZE %s C", s->wins[k], t ? cs : "0");
        txt(lx + 12, y + 40, line, TXT_S, WHITE);
        char next[48];
        acr_gen1_season_next(s, k, next, sizeof next);
        if (next[0]) SDL_snprintf(line, sizeof line, "NEXT: %s FOR %s", next, acr_gen1_season_tier_name(k, t + 1));
        else SDL_snprintf(line, sizeof line, "TOP TIER. HOLD IT TO THE END.");
        txt(lx + 12, y + 62, line, TXT_S, 200, 205, 210);
    }
    const float ty = 350;
    acr_hud_rect(lx, ty - 4, lw, 84, 0, 0, 0, 160, 1);
    txt(lx + 8, ty, "TITLES WON", TXT_S, HILITE);
    int shown = 0;
    for (int i = s->nlog - 1; i >= 0 && shown < 3; --i) {
        acr_gen1_season_title(&s->log[i], line, sizeof line);
        if (!line[0]) continue;
        txt(lx + 8, ty + 20 + 18.0f * (float)shown++, line, TXT_S, WHITE);
    }
    if (!shown) txt(lx + 8, ty + 20, "NONE YET. CLASS C OR BRONZE WINS ONE.", TXT_S, WHITE);
    hints(hud_w, "PRIZES, TITLES AND EMBLEMS AT THE SEASON'S END   B: BACK");
}

static void draw_report(float hud_w, int elapsed_ms);

#include "arena_ac2_screens.inc"   /* [Gen2] the AC2 ARENA in AC2's own look */

void arena_draw(float hud_w, int elapsed_ms) {
    comm_sync_poll();
    pic_poll();
    A.v.spin += (float)elapsed_ms * 0.0008f;
    if (ACR_GEN2 && A.v.arena == ACR_GEN1_ARENA_AC2) {   /* [Gen2] AC2's own screens (arena_ac2_screens.inc) */
        switch (A.v.screen) {
        case AS_LADDER: ac2_draw_ladder(hud_w, elapsed_ms); return;
        case AS_PROFILE: ac2_draw_profile(hud_w, elapsed_ms); return;
        case AS_ASK: ac2_draw_ask(hud_w, elapsed_ms); return;
        case AS_RESULT: ac2_draw_result(hud_w, elapsed_ms); return;
        default: break;
        }
    }
    switch (A.v.screen) {
    case AS_PICK: draw_pick(hud_w); partner_pin_draw(hud_w, A.v.pin, A.v.pin_on); message(hud_w, elapsed_ms); break;
    case AS_LADDER: draw_ladder(hud_w, elapsed_ms); partner_pin_draw(hud_w, A.v.pin, A.v.pin_on); break;
    case AS_PROFILE: draw_profile(hud_w, elapsed_ms); break;
    case AS_ASK: draw_ask(hud_w, elapsed_ms); break;
    case AS_REPORT: draw_report(hud_w, elapsed_ms); break;
    case AS_VS:
        acr_hud_rect(0, 0, hud_w, 480, 8, 10, 14, 255, 1);
        vs_draw(hud_w, elapsed_ms);
        break;
    case AS_RESULT: draw_result(hud_w); break;
    case AS_SEASON: draw_season(hud_w); break;
    }
}

int arena_league_place(int a, int *above) {
    const int r = acr_gen1_arena_rank(&A.s, a);
    if (above) *above = r > 1 ? acr_gen1_arena_holder(&A.s, a, r - 1) : 0;
    return r;
}
