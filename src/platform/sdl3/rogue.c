#include "rogue.h"
#include "career.h"
#include "acr_gen1_rogue_mod.h"
#include "stage_list.h"
#include "pref_path.h"
#include "ui_style.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <string.h>

#include "../../render/acr_render.h"
#include "rogue_sound.h"
#include "rogue_tiles_data.h"
#include "sfx.h"
#include "vs_screen.h"
#include "partner_gate.h"
#include "hangar_scene.h"

#define SLOTS ACR_GEN1_ROGUE_SLOTS

/* GARAGE > ASSEMBLY's green CRT (user, 2026-12-02: Rogue Arena looks like
 * the assembly screen; garage.c's POP_* colours). */
#define WHITE 0x7d, 0xff, 0x7d       /* body text */
#define DIM 0x4c, 0xc8, 0x56         /* labels */
#define HILITE 0xd8, 0xff, 0xd8      /* names, the chosen row */
#define GOOD 0xb8, 0xff, 0x9a
#define BAD 0xff, 0x8a, 0x60
#define AMBER 0xff, 0xc8, 0x50       /* what changes, messages */

/* ---- state ---- */

enum { RS_MENU, RS_HUB, RS_STAGES, RS_SWAP, RS_SWAP_ASK, RS_VS, RS_RESULT, RS_PRIZE, RS_PRIZE_ASK,
       RS_REROLL_ASK, RS_LOST, RS_CLEARED, RS_SPECS,
       RS_MODE,                                  /* SOLO / CO-OP */
       RS_COOP,                                  /* co-op's screens (rogue_coop.inc) */
       RS_START, RS_NOTICE, RS_PREP, RS_PREP_ASK, RS_LADDER,     /* 2026-12-02 rework (rogue_prep.inc) */
       RS_BONUS, RS_BONUS_PRIZE };               /* bonus rounds (2026-12-15, rogue_prep.inc) */

/* The VS screen's strip of small boxes (AC1Recomp: MOA_VS_*). */
enum { VM_DOWN, VM_YOU, VM_NEXT, VM_AHEAD };
#define VS_MINI_MAX 8
typedef struct vs_mini {
    int kind, rank, top;
    float slash_at;                /* DOWN: when its slash starts; < -1 crossed out from the start */
    int parts[SLOT_COUNT];
    uint8_t colours[4][3];
} vs_mini;

static struct {
    int ok;                                   /* opponents loaded */
    char import_dir[1024];
    acr_gen1_rogue_foe roster[ACR_GEN1_ROGUE_ROSTER];
    int foes;
    acr_gen1_rogue_parts info;
    acr_gen1_catalog cat;                     /* prices in P, no shop */
    char (*names)[ACR_GEN1_PART_MAX][24];
    acr_gen1_rogue run;
    int live;                                 /* a run exists (file or new) */
    int screen, cur, top;
    int ask_cur, ask_n, ask_put[4];
    char message[96];
    int message_ms;
    char pilot[20], ac[20];
    /* the prize screen */
    acr_gen1_rogue_offer offer[3];
    int offers;
    int alt;                                  /* bottom row: 1 RE-ROLL, 0 PASS */
    /* the next fight */
    rogue_fight fight;
    int last_won;                             /* the result screen: 1 a win */
    int stages[STAGE_LIST_FIGHT_N], nstages;
    uint32_t tile_tex[11];
    int err;                                  /* say() ran during this input: the back sound */
    int snd;                                  /* the sound this input asked for, -1 none */
    /* PART SPECS */
    demo_part_specs *specs;
    int specs_back;                           /* the screen it opened from (RS_PRIZE or RS_SWAP) */
    /* VS screen (AC1Recomp's, user 2026-11-17/18; vs_screen.c) */
    vs_mini mini[VS_MINI_MAX];
    int mini_n;
    char vs_belt[40];
    /* victory screen */
    float vic_t;
    int vic_words;
    int vic_parts[SLOT_COUNT];
    uint8_t vic_colours[4][3];
    char vic_rank[16], vic_pay[12], vic_beaten[64], vic_line[2][48];
    int vic_ghost;
    /* Co-op borrows the prize screen: `run` is a player's side while it
     * shows, the solo run waits in `solo`. */
    acr_gen1_rogue *borrow;
    acr_gen1_rogue solo;
    char whose[24];
    /* 2026-12-02 rework (rogue_prep.inc) */
    int tab, ask_kind, notice_p, prep_garage, prep_ready;
    uint8_t spare[160][2];
    int spare_n;
    /* Bonus rounds: the players' weapon traits from the last fight
     * (rogue_bonus_traits); the prize pop-up's lines. */
    unsigned traits[4];                   /* (one a co-op player, ACR_GEN1_COOP_PLAYERS) */
    char bonus_line[2][64];
    /* Variety (2026-12-16): the save's personal bests and the records the
     * attempt that just ended broke (the summary screen). */
    acr_gen1_rogue_bests bests;
    unsigned broke;
} R;

static rogue_command prep_input(garage_action a);
static const char *g_coop_hint;                   /* co-op's screens: their bottom line */
static int prep_specs_n(void);
static int prep_offer(acr_gen1_rogue_offer *o, int *fits);
static void coop_side_changed(void);

/* Co-op's screens (rogue_coop.inc, included at the end). */
static void coop_open(void);
static rogue_command coop_input(garage_action a);
static void coop_draw(float hud_w, int elapsed_ms);
static void coop_prize_done(void);
static void coop_next_pane(float x, float y, float w, float h);   /* a borrowed side's NEXT: the co-op rung */

void rogue_set_ac_drawer(rogue_ac_drawer fn) { vs_set_ac_drawer(fn); }

static acr_gen1_rogue_world world(void) {
    acr_gen1_rogue_world w = { R.roster, R.foes, &R.cat, &R.info };
    return w;
}

/* The stages the hub offers (user, 2026-11-19: only these four matter for
 * the current build; the rest of AC1Recomp's list comes later). Green
 * Silo is the default. */
#define NSTAGE STAGE_LIST_FIGHT_N   /* the shared fight list (stage_list.c), as the Arena */

static const char *stage_name(int id) {
    return stage_list_name(id);
}

static int stage_now(void) {
    for (int i = 0; i < R.nstages; ++i) if (stage_list_fight[R.stages[i]] == R.run.stage) return R.run.stage;
    return R.nstages ? stage_list_fight[R.stages[0]] : 27;
}

static void say(const char *t) {
    SDL_strlcpy(R.message, t, sizeof R.message);
    R.message_ms = 2500;
    R.err = 1;
}

/* ---- files ---- */

static void file_path(const char *name, char *out, size_t size) {
    const char *env = SDL_getenv("ACR_ROGUE_DIR");
    if (env && env[0]) { SDL_snprintf(out, size, "%s/%s", env, name); return; }
    char *pref = acr_save_path();
    SDL_snprintf(out, size, "%s%s", pref ? pref : "", name);
    SDL_free(pref);
}

/* The solo run is the save's own (owner, 2026-12-02): its two files carry
 * the save file's name, "rogue-run-<save>.toml" and "rogue-garage-<save>.toml"
 * (rogue_set_save; no save named: the old shared names). The co-op run
 * (rogue_coop.inc) and the ghosts stay the PC's. `which`: 0 the run, 1 its
 * garage. */
static char g_save_key[64];

static void solo_path(int which, char *out, size_t size) {
    char name[96];
    SDL_snprintf(name, sizeof name, "%s%s%s.toml", which ? "rogue-garage" : "rogue-run", g_save_key[0] ? "-" : "", g_save_key);
    file_path(name, out, size);
}

static void save_run(void) {
    if (!R.live || R.borrow) return;
    static char text[32768];
    char path[1200];
    size_t n = acr_gen1_rogue_write(&R.run, text, sizeof text);
    solo_path(0, path, sizeof path);
    if (n < sizeof text) acr_save_file(path, text, n);
    n = acr_gen1_save_write(&R.run.hangar, text, sizeof text);
    solo_path(1, path, sizeof path);
    if (n < sizeof text) acr_save_file(path, text, n);
}

/* Personal bests (2026-12-16): "rogue-bests-<save>.toml", the save's own. */
static void bests_path(char *out, size_t size) {
    char name[96];
    SDL_snprintf(name, sizeof name, "rogue-bests%s%s.toml", g_save_key[0] ? "-" : "", g_save_key);
    file_path(name, out, size);
}
static void bests_load(void) {
    char path[1200];
    bests_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    if (!t || !acr_gen1_rogue_bests_read(&R.bests, t)) SDL_zero(R.bests);
    SDL_free(t);
}
static void bests_save(void) {
    char path[1200], text[1024];
    bests_path(path, sizeof path);
    const size_t n = acr_gen1_rogue_bests_write(&R.bests, text, sizeof text);
    if (n < sizeof text) acr_save_file(path, text, n);
}
static int upgrades_held(const acr_gen1_rogue *r) {
    int n = 0;
    for (int b = 0; b < ACR_GEN1_BOON_COUNT; ++b) n += r->boons[b];
    return n;
}
/* The attempt has ended (lost or cleared): into the bests. */
static void bests_record(void) {
    acr_gen1_rogue_tally t;
    SDL_zero(t);
    t.slots = SLOTS; t.wins = R.run.wins; t.cleared = R.run.cleared; t.attempt = R.run.attempt;
    t.points = R.run.points; t.spent = R.run.spent; t.elites = R.run.elites; t.cond_wins = R.run.cond_wins;
    t.upgrades = upgrades_held(&R.run);
    R.broke = acr_gen1_rogue_bests_add(&R.bests, &t);
    bests_save();
    SDL_Log("rogue arena: attempt over at rank %d (%d wins, %d elites, %d condition wins, %d P); records broken 0x%x",
            t.cleared ? 1 : SLOTS - t.wins, t.wins, t.elites, t.cond_wins, t.points, R.broke);
}

static int load_run(void) {
    char path[1200];
    if (g_save_key[0]) {
        /* The run from before runs were kept per save (one for the PC): the
         * first save to open the Rogue Arena takes it over. */
        char old_run[1200], old_garage[1200], garage[1200];
        SDL_PathInfo info;
        solo_path(0, path, sizeof path);
        solo_path(1, garage, sizeof garage);
        file_path("rogue-run.toml", old_run, sizeof old_run);
        file_path("rogue-garage.toml", old_garage, sizeof old_garage);
        if (!SDL_GetPathInfo(path, &info) && !SDL_GetPathInfo(garage, &info) &&
            SDL_GetPathInfo(old_run, &info) && SDL_GetPathInfo(old_garage, &info) &&
            SDL_RenamePath(old_run, path) && SDL_RenamePath(old_garage, garage))
            SDL_Log("rogue arena: the PC's solo run is now this save's (%s)", g_save_key);
    }
    solo_path(1, path, sizeof path);
    char *g = SDL_LoadFile(path, NULL);
    solo_path(0, path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    int ok = 0;
    if (g && t) {
        acr_gen1_rogue r;
        SDL_zero(r);
        ok = acr_gen1_save_read(&r.hangar, g) && acr_gen1_rogue_read(&r, t);
        const acr_gen1_rogue_world w = world();
        /* A run from the 19 + 1 ladder: ranks 50-21 are added below it. */
        if (ok && r.widen_pending) {
            ok = acr_gen1_rogue_widen(&r, &w);
            SDL_Log("rogue arena: a 19 + 1 run widened to 49 + 1 (%s), rank %d", ok ? "ok" : "failed", SLOTS - r.wins);
        }
        /* The ladder has to name opponents this import has. */
        for (int i = 1; ok && i < SLOTS; ++i)
            if (r.slot[i].kind == ACR_GEN1_ROGUE_FOE && !acr_gen1_rogue_find(&w, r.slot[i].arena, r.slot[i].rank)) ok = 0;
        if (ok) { R.run = r; R.run.saved_n = 0; }   /* saved parts are spares now: storage */
    }
    SDL_free(g);
    SDL_free(t);
    return ok;
}

/* A beaten ghost goes to rogue-ghosts/, marked as defeated (AC1Recomp: to
 * be shown in a fun way once the player reaches rank 1). */
static void save_defeated_ghost(const acr_gen1_rogue_foe *g, int ghost_attempt, int attempt) {
    char dir[1200], path[1400], text[2048];
    file_path("rogue-ghosts", dir, sizeof dir);
    SDL_CreateDirectory(dir);
    char hex[17];
    for (int i = 0; i < 16; ++i) hex[i] = "0123456789ABCDEF"[(R.run.seed >> (60 - 4 * i)) & 15u];
    hex[16] = 0;
    SDL_snprintf(path, sizeof path, "%s/%s-attempt%d-beaten-by-%d.toml", dir, hex, ghost_attempt + 1, attempt + 1);
    int n = SDL_snprintf(text, sizeof text,
        "# A Rogue Arena ghost, defeated.\ndefeated = 1\nseed = \"%s\"\npilot = \"%s\"\nac = \"%s\"\n"
        "rank = %d\nbeaten_by_attempt = %d\nparts = [", hex, g->pilot, g->ac, (int)g->rank, attempt + 1);
    for (int s = 0; s < SLOT_COUNT && n < (int)sizeof text - 8; ++s) n += SDL_snprintf(text + n, sizeof text - (size_t)n, "%s%d", s ? ", " : "", g->parts[s]);
    if (n < (int)sizeof text - 64) n += SDL_snprintf(text + n, sizeof text - (size_t)n, "]\noptions = %d\nhuman_plus = %d\n", g->options, g->ai.rebel);
    acr_save_file(path, text, (size_t)n);
}

/* ---- setup ---- */

static int stage_exists(int id) {
    char path[1300];
    SDL_snprintf(path, sizeof path, "%s/stages/%d", R.import_dir, id);
    SDL_PathInfo info;
    return SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

int rogue_init(const char *import_dir, const acr_gen1_catalog *cat,
               char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]) {
    SDL_strlcpy(R.import_dir, import_dir, sizeof R.import_dir);
    R.names = names;
    /* The run's catalogue: nothing for sale (parts come from the prize
     * screen) and nothing sells back; prices stay in credits, which the
     * prize rules turn into P. */
    R.cat = *cat;
    R.cat.sell_percent = 0;
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c)
        for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) R.cat.part[c][i].for_sale = 0;
    demo_rogue_parts(import_dir, &R.info);
    R.foes = demo_rogue_roster(import_dir, R.roster, ACR_GEN1_ROGUE_ROSTER, names);
    if (!R.specs) R.specs = SDL_calloc(1, sizeof *R.specs);
    if (R.specs) demo_part_specs_load(import_dir, R.specs);
    R.nstages = 0;
    for (int i = 0; i < NSTAGE && R.nstages < NSTAGE; ++i) if (stage_exists(stage_list_fight[i])) R.stages[R.nstages++] = i;
    R.ok = R.foes >= SLOTS;
    R.live = R.ok && load_run();
    R.screen = RS_MODE;
    return R.ok;
}

static uint64_t fresh_seed(void) {
    const char *env = SDL_getenv("ACR_ROGUE_SEED");
    if (env && env[0]) return acr_gen1_rogue_seed_from_text(env);
    uint64_t s = SDL_GetTicksNS() ^ ((uint64_t)SDL_GetPerformanceCounter() << 17);
    return acr_gen1_rogue_next(&s);
}

static void prep_open(int tab);

/* Where the run goes now: the start pick, the +P notice and the
 * preparation after a win, or the hub. */
static void to_hub(void) {
    if (R.borrow && !acr_gen1_rogue_prize_due(&R.run) && !R.run.start_pending) {   /* a co-op player's preparation is done */
        *R.borrow = R.run;
        R.run = R.solo;
        R.borrow = NULL;
        R.screen = RS_COOP;
        coop_prize_done();
        return;
    }
    R.cur = R.top = 0;
    R.alt = 0;
    if (R.run.over) { R.screen = RS_LOST; return; }
    if (R.run.cleared) { R.screen = RS_CLEARED; return; }
    if (R.run.start_pending) { R.screen = RS_START; return; }
    if (acr_gen1_rogue_prize_due(&R.run)) {
        if (R.notice_p > 0) { R.screen = RS_NOTICE; return; }
        if (!R.borrow && acr_gen1_rogue_bonus_due(&R.run) >= 0) { R.screen = RS_BONUS; return; }
        prep_open(0);
        return;
    }
    if (!R.borrow && acr_gen1_rogue_bonus_due(&R.run) >= 0) { R.screen = RS_BONUS; return; }
    R.screen = RS_HUB;
}

static void new_arena(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    if (!acr_gen1_rogue_new(&r, &w, fresh_seed(), R.pilot, R.ac)) { say("NO ARENA COULD BE MADE FROM THIS IMPORT."); return; }
    r.stage = (uint8_t)stage_now();
    R.run = r;
    R.live = 1;
    save_run();
    to_hub();
}

void rogue_open(const char *pilot, const char *ac);
static int g_partner;        /* a hub partner is there: CO-OP is offered to them */
static int g_partner_wait;   /* ... and the offer is open: the waiting box */
static int g_partner_run;    /* ... and they said READY: the co-op screens are a run together (BACK leaves it) */

void rogue_open_coop(const char *pilot, const char *ac) {
    rogue_open(pilot, ac);
    if (R.ok) { R.cur = 1; coop_open(); g_partner_run = g_partner; }
}

void rogue_set_save(const char *save_path) {
    char key[sizeof g_save_key];
    const char *base = save_path ? save_path : "";
    for (const char *c = base; *c; ++c) if (*c == '/' || *c == '\\') base = c + 1;
    size_t n = 0;
    const char *dot = SDL_strrchr(base, '.');
    for (const char *c = base; *c && c != dot && n + 1 < sizeof key; ++c)
        key[n++] = SDL_isalnum((unsigned char)*c) || *c == '-' || *c == '_' ? *c : '_';
    key[n] = 0;
    if (!SDL_strcmp(key, g_save_key)) return;
    if (R.borrow) return;                       /* (a co-op player's screens are up: not now) */
    SDL_strlcpy(g_save_key, key, sizeof g_save_key);
    R.live = R.ok && load_run();
    if (!R.live) SDL_zero(R.run);
    bests_load();
    R.broke = 0;
    SDL_Log("rogue arena: solo run of save \"%s\": %s", g_save_key, R.live ? "found" : "none yet");
}

void rogue_open(const char *pilot, const char *ac) {
    SDL_strlcpy(R.pilot, pilot && pilot[0] ? pilot : "RAVEN", sizeof R.pilot);
    SDL_strlcpy(R.ac, ac && ac[0] ? ac : "AC", sizeof R.ac);
    R.screen = RS_MODE;
    R.cur = 0;
    R.message[0] = 0;
    g_partner_run = 0;
}

/* ---- the start menu ---- */

enum { MI_CONTINUE, MI_RETRY, MI_NEW, MI_BACK };
static int menu_rows(int ids[4]) {
    int n = 0;
    if (R.live && !R.run.over && !R.run.cleared) ids[n++] = MI_CONTINUE;
    if (R.live && R.run.over) ids[n++] = MI_RETRY;
    ids[n++] = MI_NEW;
    ids[n++] = MI_BACK;
    return n;
}
static const char *const k_menu_name[4] = { "CONTINUE", "RETRY ARENA", "NEW ARENA", "BACK" };

/* ---- the next fight ---- */

static void name_of(const acr_gen1_rogue_foe *f, char *out, size_t size) {
    if (f->ac[0] && f->pilot[0]) SDL_snprintf(out, size, "%s / %s", f->ac, f->pilot);
    else SDL_snprintf(out, size, "%s", f->ac[0] ? f->ac : f->pilot);
}

static int next_foe(acr_gen1_rogue_foe *f) {
    const acr_gen1_rogue_world w = world();
    const acr_gen1_rogue_pick *p = acr_gen1_rogue_next_pick(&R.run);
    return p && acr_gen1_rogue_rung(&R.run, &w, p, f);
}

static int next_is_ghost(void) {
    const acr_gen1_rogue_pick *p = acr_gen1_rogue_next_pick(&R.run);
    return p && p->kind == ACR_GEN1_ROGUE_GHOST;
}

/* The victory screen after a win (the AC, the win quote, the sting): off
 * (owner, 2026-11-30); a win goes straight to the prize screen / hub. 1
 * brings it back as it was. */
#define ROGUE_VICTORY_SCREEN 0
static void victory_open(void);
static void vs_start(void);

static int prepare_fight(void) {
    acr_gen1_rogue_foe f;
    if (!next_foe(&f)) return 0;
    rogue_fight *g = &R.fight;
    SDL_zero(*g);
    for (int s = 0; s < SLOT_COUNT; ++s) {
        g->parts[0][s] = R.run.hangar.fitted[s];
        g->parts[1][s] = f.parts[s];
    }
    memcpy(g->colours[0], R.run.hangar.colours, sizeof g->colours[0]);
    memcpy(g->colours[1], f.colours, sizeof g->colours[1]);
    g->plus[0] = R.run.plus ? 9 : 0;
    /* Variety (2026-12-16): the rung's condition and elite / champion
     * rival (ACR_ROGUE_COND / ACR_ROGUE_RIVAL force them for tests). */
    const int rung = R.run.wins + 1;
    g->cond = acr_gen1_rogue_cond_at(R.run.seed, SLOTS, rung);
    g->rival = acr_gen1_rogue_rival_at(SLOTS, rung);
    {
        const char *e = SDL_getenv("ACR_ROGUE_COND");
        if (e && e[0]) g->cond = SDL_clamp(SDL_atoi(e), 0, ACR_GEN1_COND_COUNT - 1);
        e = SDL_getenv("ACR_ROGUE_RIVAL");
        if (e && e[0]) g->rival = SDL_clamp(SDL_atoi(e), 0, ACR_GEN1_RIVAL_CHAMPION);
    }
    if (g->rival) {
        f.ai.rebel = acr_gen1_rogue_rival_plus(g->rival, f.ai.rebel);
        if (f.ai.rec.present) f.ai.rec.human_plus = f.ai.rebel;
        f.ai.skill = acr_gen1_rogue_rival_skill(g->rival, f.ai.skill);
    }
    g->plus[1] = f.ai.rebel;
    g->ai = f.ai;
    g->stage = stage_now();
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", R.run.hangar.ac_name, R.run.hangar.pilot_name);
    name_of(&f, g->name[1], sizeof g->name[1]);
    if (g->cond || g->rival)
        SDL_Log("rogue arena: rank %d fight: %s%s%s", SLOTS - rung, g->rival ? acr_gen1_rogue_rival_name(g->rival) : "",
                g->rival && g->cond ? ", " : "", acr_gen1_rogue_cond_name(g->cond));
    memcpy(g->boons[0], R.run.boons, sizeof g->boons[0]);   /* bonus round upgrades: every fight of the run */
    return 1;
}

/* A bonus round (owner, 2026-12-15): the player against two arena
 * opponents that aren't on the ladder, about as hard as the next ranks. */
static int prepare_bonus(int k) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue_pick p[2];
    if (acr_gen1_rogue_bonus_foes(&w, R.run.seed, k, R.run.attempt, R.run.slot, SLOTS, 1, R.run.wins, 2, p) != 2) return 0;
    acr_gen1_rogue_foe f[2];
    for (int j = 0; j < 2; ++j) if (!acr_gen1_rogue_rung(&R.run, &w, &p[j], &f[j])) return 0;
    rogue_fight *g = &R.fight;
    SDL_zero(*g);
    for (int s = 0; s < SLOT_COUNT; ++s) g->parts[0][s] = R.run.hangar.fitted[s];
    memcpy(g->colours[0], R.run.hangar.colours, sizeof g->colours[0]);
    g->plus[0] = R.run.plus ? 9 : 0;
    SDL_snprintf(g->name[0], sizeof g->name[0], "%s / %s", R.run.hangar.ac_name, R.run.hangar.pilot_name);
    for (int j = 0; j < 2; ++j) {
        for (int s = 0; s < SLOT_COUNT; ++s) g->parts[1 + j][s] = f[j].parts[s];
        memcpy(g->colours[1 + j], f[j].colours, sizeof g->colours[1 + j]);
        g->plus[1 + j] = f[j].ai.rebel;
        name_of(&f[j], g->name[1 + j], sizeof g->name[1 + j]);
    }
    g->ai = f[0].ai;
    g->pair_ai[0] = f[1].ai;                      /* fighter 2 */
    g->fighters = 3;
    g->bonus = 1 + k;
    g->stage = stage_now();
    memcpy(g->boons[0], R.run.boons, sizeof g->boons[0]);
    return 1;
}

void rogue_bonus_traits(const unsigned traits[], int n) {
    for (int p = 0; p < 4; ++p) R.traits[p] = p < n ? traits[p] : 0;
}
static int g_rogue_pads;
void rogue_set_pads(int n) { g_rogue_pads = n; }

/* The prize pop-up's lines: what was won (or not). */
static void bonus_lines(int boon, int k) {
    if (boon >= 0) {
        SDL_snprintf(R.bonus_line[0], sizeof R.bonus_line[0], "%s", acr_gen1_boon_name(boon));
        SDL_snprintf(R.bonus_line[1], sizeof R.bonus_line[1], "%s", acr_gen1_boon_about(boon));
    } else if (k >= 0) {
        SDL_strlcpy(R.bonus_line[0], "NO PRIZE THIS TIME", sizeof R.bonus_line[0]);
        SDL_strlcpy(R.bonus_line[1], "NOTHING LOST: THE RUN GOES ON.", sizeof R.bonus_line[1]);
    }
}

const rogue_fight *rogue_fight_info(void) { return &R.fight; }

void rogue_fight_over(int result) {
    if (!R.live) return;
    career_rogue(R.fight.bonus ? "BONUS ROUND" : R.fight.name[1], result == 1, 0);   /* the pilot career (career.h) */
    if (R.fight.bonus) {
        /* A bonus round: a win adds an upgrade that fits the build; a loss
         * costs nothing. Then the pop-up, then PREPARATION as usual. */
        const int k = R.fight.bonus - 1;
        const int b = acr_gen1_rogue_bonus_over(&R.run, k, result == 1, R.traits[0]);
        bonus_lines(b, result == 1 ? -1 : k);
        if (result == 1 && b < 0) {
            SDL_strlcpy(R.bonus_line[0], "BONUS ROUND WON", sizeof R.bonus_line[0]);
            SDL_strlcpy(R.bonus_line[1], "NO UPGRADE FITS YOUR AC.", sizeof R.bonus_line[1]);
        }
        R.last_won = result == 1;
        R.fight.bonus = 0;
        R.screen = RS_BONUS_PRIZE;
        R.cur = 0;
        save_run();
        return;
    }
    if (result == 1) {
        acr_gen1_rogue_foe f;
        const acr_gen1_rogue_pick *p = acr_gen1_rogue_next_pick(&R.run);
        if (p && p->kind == ACR_GEN1_ROGUE_GHOST && p->rank < SLOTS && next_foe(&f))
            save_defeated_ghost(&f, R.run.ghost[p->rank].attempt, R.run.attempt);
        R.vic_ghost = next_is_ghost();
        R.notice_p = 1 + R.run.income;            /* the +P notice */
        acr_gen1_rogue_won(&R.run);
        R.last_won = 1;
        /* Variety (2026-12-16): an elite pays extra P; both counts go
         * into the run summary. */
        if (R.fight.rival) {
            if (R.run.elites < 255) ++R.run.elites;
            if (R.fight.rival == ACR_GEN1_RIVAL_ELITE && !R.run.cleared) {
                R.run.hangar.credits += ACR_GEN1_ROGUE_ELITE_P;
                R.run.points = (uint16_t)(R.run.points + ACR_GEN1_ROGUE_ELITE_P);
                R.notice_p += ACR_GEN1_ROGUE_ELITE_P;
            }
        }
        if (R.fight.cond && R.run.cond_wins < 255) ++R.run.cond_wins;
        if (R.run.cleared) bests_record();
#if ROGUE_VICTORY_SCREEN
        victory_open();
        R.screen = RS_RESULT;
#endif
    } else {
        acr_gen1_rogue_lost(&R.run);
        R.last_won = 0;
        R.screen = RS_LOST;
        bests_record();
    }
    R.cur = 0;
    save_run();
#if !ROGUE_VICTORY_SCREEN
    (void)victory_open;          /* kept for ROGUE_VICTORY_SCREEN 1 */
    if (result == 1) to_hub();   /* straight on: the prize screen, or the hub */
#endif
}

/* ---- garage ---- */

garage_data rogue_garage_data(void) {
    garage_data d = { &R.run.hangar, &R.cat, R.names };
    return d;
}

void rogue_garage_done(void) {
    if (R.prep_garage) {                          /* back to PREPARATION > GARAGE */
        R.prep_garage = 0;
        R.screen = RS_PREP;
        if (R.borrow) coop_side_changed();
        else save_run();
        return;
    }
    save_run();
    R.screen = RS_HUB;
}

int rogue_player_ac(int parts[SLOT_COUNT], uint8_t colours[4][3]) {
    if (!R.live) return 0;
    for (int s = 0; s < SLOT_COUNT; ++s) parts[s] = R.run.hangar.fitted[s];
    memcpy(colours, R.run.hangar.colours, 12);
    return 1;
}

/* ---- offers in words ---- */

static const char *cat_label(int cat) {
    static const char *const k[ACR_GEN1_CAT_COUNT] = { "CORE", "BOOSTER", "HEAD", "ARMS", "BLADE", "ARM WEAPON",
                                                       "BACK WEAPON", "GENERATOR", "FCS", "LEGS", "OPTION" };
    return cat >= 0 && cat < ACR_GEN1_CAT_COUNT ? k[cat] : "";
}

static const char *pname(int cat, int i) {
    if (i < 0 || i >= ACR_GEN1_PART_MAX || cat < 0 || cat >= ACR_GEN1_CAT_COUNT) return "NO EQUIP";
    return R.names && R.names[cat][i][0] ? R.names[cat][i] : "?";
}

static void offer_title(const acr_gen1_rogue_offer *o, char *name, size_t ns, char *cat, size_t cs) {
    switch (o->kind) {
    case ACR_GEN1_OFFER_HPLUS: SDL_strlcpy(name, "HUMAN PLUS", ns); SDL_strlcpy(cat, "UPGRADE  NO LOAD OR ENERGY LIMITS", cs); return;
    case ACR_GEN1_OFFER_OPTS: SDL_strlcpy(name, "ALL OPTIONS", ns); SDL_strlcpy(cat, "UPGRADE  EVERY OPTION PART, NO SLOT LIMIT", cs); return;
    case ACR_GEN1_OFFER_INCOME: SDL_strlcpy(name, "+1 P PER WIN", ns); SDL_strlcpy(cat, "UPGRADE  EVERY WIN PAYS 1 P MORE", cs); return;
    case ACR_GEN1_OFFER_SET:
        SDL_snprintf(name, ns, "ARMS SET");
        SDL_snprintf(cat, cs, "%s + %s + %s", pname(o->cat, o->index), pname(o->xcat[0], o->xindex[0]), pname(o->xcat[1], o->xindex[1]));
        return;
    default:
        SDL_strlcpy(name, pname(o->cat, o->index), ns);
        SDL_strlcpy(cat, cat_label(o->cat), cs);
        return;
    }
}

static const char *put_name(const acr_gen1_rogue_offer *o, int k) {
    if (o->nput < 2) return "EQUIP NOW";
    return o->put_slot[k] == ACR_GEN1_SLOT_BACK_L ? "EQUIP LEFT" : "EQUIP RIGHT";
}

/* ---- input ---- */

static int step(int cur, int n, garage_action a) {
    if (n <= 0) return 0;
    if (a == GA_UP) return (cur + n - 1) % n;
    if (a == GA_DOWN) return (cur + 1) % n;
    return cur;
}

/* The stage pickers turn with left / right too (a preview, no list). */
static int stage_step(int cur, int n, garage_action a) {
    if (a == GA_LEFT) a = GA_UP;
    else if (a == GA_RIGHT) a = GA_DOWN;
    return step(cur, n, a);
}

enum { HR_NEXT, HR_SWAP, HR_STAGE, HR_GARAGE, HR_QUIT, HR_COUNT };

#define VIC_DONE 99.0f
static int victory_typed(void);

static rogue_command input(garage_action a) {
    const acr_gen1_rogue_world w = world();
    switch (R.screen) {
    case RS_MODE:
        if (!R.ok) { if (a == GA_OK || a == GA_CANCEL) return RC_LEAVE; return RC_NONE; }
        R.cur = step(R.cur, 3, a);
        if (a == GA_CANCEL || (a == GA_OK && R.cur == 2)) { R.cur = 0; return RC_LEAVE; }
        if (a == GA_OK && R.cur == 0) { R.screen = RS_MENU; R.cur = 0; }
        else if (a == GA_OK && g_partner) { g_partner_wait = 1; return RC_COOP_OFFER; }   /* their READY opens it */
        else if (a == GA_OK) coop_open();
        return RC_NONE;
    case RS_COOP:
        return coop_input(a);
    case RS_MENU: {
        int ids[4];
        const int n = menu_rows(ids);
        if (!R.ok) { if (a == GA_OK || a == GA_CANCEL) return RC_LEAVE; return RC_NONE; }
        R.cur = step(R.cur, n, a);
        if (R.cur >= n) R.cur = 0;
        if (a == GA_CANCEL) { R.screen = RS_MODE; R.cur = 0; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        switch (ids[R.cur]) {
        case MI_CONTINUE: to_hub(); break;
        case MI_RETRY:
            if (acr_gen1_rogue_retry(&R.run, &w)) { save_run(); to_hub(); }
            break;
        case MI_NEW: new_arena(); break;
        default: R.screen = RS_MODE; R.cur = 0; return RC_NONE;
        }
        return RC_NONE;
    }
    case RS_START: case RS_HUB: case RS_LADDER: case RS_NOTICE: case RS_PREP: case RS_PREP_ASK:
    case RS_BONUS: case RS_BONUS_PRIZE:
        return prep_input(a);
    case RS_STAGES:
        R.cur = stage_step(R.cur, R.nstages, a);
        if (a == GA_PREV_TAB || a == GA_NEXT_TAB) {   /* a stage at random */
            uint64_t s = SDL_GetTicksNS();
            R.cur = (int)acr_gen1_rogue_below(&s, (uint32_t)R.nstages);
            a = GA_OK;
        }
        if (a == GA_CANCEL) { R.screen = RS_HUB; R.cur = 3; }
        if (a == GA_OK && R.nstages) {
            R.run.stage = (uint8_t)stage_list_fight[R.stages[R.cur]];
            save_run();
            R.screen = RS_HUB; R.cur = 3;           /* HB_STAGE */
        }
        return RC_NONE;
    case RS_SWAP:
        if (a == GA_INFO) {
            if (R.cur < R.run.saved_n) { R.specs_back = RS_SWAP; R.screen = RS_SPECS; }
            else R.snd = -2;
            return RC_NONE;
        }
        R.cur = step(R.cur, R.run.saved_n + 1, a);
        if (a == GA_CANCEL || (a == GA_OK && R.cur == R.run.saved_n)) { R.screen = RS_HUB; R.cur = HR_SWAP; return RC_NONE; }
        if (a == GA_OK) {
            acr_gen1_rogue_offer o;
            if (!acr_gen1_rogue_saved_fit(&R.run, &w, R.cur, &o)) { say("IT CAN'T BE EQUIPPED WITH YOUR CURRENT PARTS."); return RC_NONE; }
            R.ask_n = 0;
            for (int k = 0; k < o.nput; ++k) R.ask_put[R.ask_n++] = k;
            R.ask_put[R.ask_n++] = -1;
            R.ask_cur = 0;
            R.screen = RS_SWAP_ASK;
        }
        return RC_NONE;
    case RS_SWAP_ASK:
        R.ask_cur = step(R.ask_cur, R.ask_n, a);
        if (a == GA_CANCEL || (a == GA_OK && R.ask_put[R.ask_cur] < 0)) { R.screen = RS_SWAP; return RC_NONE; }
        if (a == GA_OK) {
            if (acr_gen1_rogue_swap(&R.run, &w, R.cur, R.ask_put[R.ask_cur])) { say("EQUIPPED."); R.snd = SFX_UI_EQUIP; save_run(); }
            R.screen = R.run.saved_n ? RS_SWAP : RS_HUB;
            if (R.cur >= R.run.saved_n) R.cur = R.run.saved_n ? R.run.saved_n - 1 : HR_SWAP;
        }
        return RC_NONE;
    case RS_VS:
        if (vs_closing()) { R.snd = -2; return RC_NONE; }             /* closing: nothing to do */
        if (a == GA_CANCEL) { R.screen = RS_HUB; R.cur = HR_NEXT; return RC_NONE; }
        if (a == GA_OK) vs_skip();                                    /* skip the count: the shutters now */
        else R.snd = -2;
        return RC_NONE;
    case RS_RESULT:
        if (a != GA_OK && a != GA_CANCEL) { R.snd = -2; return RC_NONE; }
        if (!victory_typed()) { R.vic_t = VIC_DONE; R.snd = -2; return RC_NONE; }   /* first press: all of it */
        to_hub();
        return RC_NONE;
    case RS_PRIZE: {
        const int rows = R.offers + 1;
        if (a == GA_INFO) {
            if (R.cur < R.offers) { R.specs_back = RS_PRIZE; R.screen = RS_SPECS; }
            else R.snd = -2;
            return RC_NONE;
        }
        R.cur = step(R.cur, rows, a);
        if (R.cur == R.offers && (a == GA_LEFT || a == GA_RIGHT)) R.alt = !R.alt;
        if (a != GA_OK) return RC_NONE;
        if (R.cur == R.offers) {
            if (R.alt) {
                if (!acr_gen1_rogue_can_reroll(&R.run)) { say(R.run.reroll_win == R.run.prize_wins + 1u ? "ONE RE-ROLL PER WIN." : "NOT ENOUGH P."); return RC_NONE; }
                R.screen = RS_REROLL_ASK; R.ask_cur = 0;
                return RC_NONE;
            }
            acr_gen1_rogue_pass(&R.run);
            say("PASSED: +1 P.");
            R.snd = SFX_UI_OK;
            save_run();
            to_hub();
            return RC_NONE;
        }
        const acr_gen1_rogue_offer *o = &R.offer[R.cur];
        if ((int32_t)o->cost > R.run.hangar.credits) { say("NOT ENOUGH P."); return RC_NONE; }
        R.ask_n = 0;
        if (o->kind == ACR_GEN1_OFFER_PART || o->kind == ACR_GEN1_OFFER_SET) {
            for (int k = 0; k < o->nput; ++k) R.ask_put[R.ask_n++] = k;
            R.ask_put[R.ask_n++] = -1;              /* SAVE FOR LATER */
        } else {
            R.ask_put[R.ask_n++] = 0;               /* BUY */
        }
        R.ask_put[R.ask_n++] = -2;                  /* BACK */
        R.ask_cur = 0;
        R.screen = RS_PRIZE_ASK;
        return RC_NONE;
    }
    case RS_PRIZE_ASK: {
        R.ask_cur = step(R.ask_cur, R.ask_n, a);
        if (a == GA_CANCEL || (a == GA_OK && R.ask_put[R.ask_cur] == -2)) { R.screen = RS_PRIZE; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        const acr_gen1_rogue_offer o = R.offer[R.cur];
        if (acr_gen1_rogue_take(&R.run, &w, &o, R.ask_put[R.ask_cur])) {
            say(R.ask_put[R.ask_cur] == -1 ? "SAVED FOR LATER: SWAP PARTS AT THE HUB." : "DONE.");
            R.snd = R.ask_put[R.ask_cur] >= 0 && (o.kind == ACR_GEN1_OFFER_PART || o.kind == ACR_GEN1_OFFER_SET)
                  ? SFX_UI_EQUIP : SFX_UI_OK;
            save_run();
            to_hub();
        }
        return RC_NONE;
    }
    case RS_REROLL_ASK:
        R.ask_cur = step(R.ask_cur, 2, a);
        if (a == GA_CANCEL || (a == GA_OK && R.ask_cur == 1)) { R.screen = RS_PRIZE; return RC_NONE; }
        if (a == GA_OK && acr_gen1_rogue_reroll(&R.run)) {
            save_run();
            to_hub();
        }
        return RC_NONE;
    case RS_LOST:
        R.cur = step(R.cur, 3, a);
        if (a != GA_OK) return RC_NONE;
        if (R.cur == 0) { if (acr_gen1_rogue_retry(&R.run, &w)) { save_run(); to_hub(); } }
        else if (R.cur == 1) new_arena();
        else { R.screen = RS_MENU; R.cur = 0; return RC_LEAVE; }
        return RC_NONE;
    case RS_CLEARED:
        R.cur = step(R.cur, 2, a);
        if (a != GA_OK) return RC_NONE;
        if (R.cur == 0) new_arena();
        else { R.screen = RS_MENU; R.cur = 0; return RC_LEAVE; }
        return RC_NONE;
    case RS_SPECS: {
        /* Up / down: the next item with the windows open. */
        const int n = R.specs_back == RS_PREP ? prep_specs_n() : R.specs_back == RS_PRIZE ? R.offers : R.run.saved_n;
        if (a == GA_UP || a == GA_DOWN) { if (n > 1) R.cur = step(R.cur, n, a); else R.snd = -2; }
        else if (a == GA_INFO || a == GA_CANCEL) R.screen = R.specs_back;
        else R.snd = -2;
        return RC_NONE;
    }
    }
    return RC_NONE;
}

/* Every press gets the game's menu click (AC1Recomp's overlay sounds, from
 * the menu bank on the disc): the cursor on a move, OK, back on cancel or
 * when the press is refused, the garage's equip sound on an equip. */
void rogue_set_partner(int on) { g_partner = on; if (!on) g_partner_wait = g_partner_run = 0; }
void rogue_partner_wait(int on) { g_partner_wait = on; }

rogue_command rogue_input(garage_action a) {
    if (a == GA_NONE) return RC_NONE;
    if (g_partner_wait) {                       /* waiting for the partner: only B (the offer goes) */
        if (a != GA_CANCEL) return RC_NONE;
        g_partner_wait = 0;
        sfx_ui(SFX_UI_BACK);
        return RC_COOP_CANCEL;
    }
    const int screen = R.screen, cur = R.cur, ask = R.ask_cur, alt = R.alt;
    R.err = 0;
    R.snd = -1;
    const rogue_command c = input(a);
    int k = R.snd;
    if (k == -1) {
        if (R.err) k = SFX_UI_BACK;
        else if (a == GA_OK) k = SFX_UI_OK;
        else if (a == GA_CANCEL) k = SFX_UI_BACK;
        else if (a == GA_INFO) k = R.screen != screen ? SFX_UI_OK : SFX_UI_BACK;
        else if (R.screen != screen || R.cur != cur || R.ask_cur != ask || R.alt != alt) k = SFX_UI_CURSOR;
    }
    if (k >= 0) sfx_ui(k);
    return c;
}

/* ---- drawing ---- */

#define PANEL_W 300.0f

/* ---- the CRT window (garage.c's pop_back / pop_front) ---- */
typedef struct { float wx, wy, ww, wh, cx, cy, cw, ch; } crt_geo;
static crt_geo crt_get(float hud_w) {
    crt_geo g;
    g.ww = hud_w - 16 < 624 ? hud_w - 16 : 624;   /* a 4:3 window, also on a wide screen */
    g.wx = (hud_w - g.ww) * 0.5f;
    g.wy = 6; g.wh = 468;
    g.cx = g.wx + 10; g.cy = g.wy + 32; g.cw = g.ww - 20; g.ch = g.wh - 32 - 36;
    return g;
}
static void crt_back(float hud_w) {
    const crt_geo g = crt_get(hud_w);
    acr_hud_rect(0, 0, hud_w, 480, 4, 6, 5, 255, 1);
    const uint8_t b0[4] = { 0xa8, 0xaa, 0xa6, 255 }, b1[4] = { 0x86, 0x88, 0x84, 255 };
    hs_quad(g.wx, g.wy, g.ww, g.wh, b0, b1);
    acr_hud_rect(g.wx, g.wy, g.ww, g.wh, 0x4d, 0x4f, 0x4b, 255, 0);
    acr_hud_rect(g.wx + 1, g.wy + 1, g.ww - 2, g.wh - 2, 0x5d, 0x5f, 0x5b, 255, 0);
    acr_hud_rect(g.cx - 4, g.cy - 4, g.cw + 8, g.ch + 8, 0x2a, 0x2c, 0x29, 255, 1);   /* the tube's rim */
    acr_hud_rect(g.cx, g.cy, g.cw, g.ch, 0x04, 0x1a, 0x07, 255, 1);
    const uint8_t gl0[4] = { 60, 220, 90, 40 }, gl1[4] = { 60, 220, 90, 0 };          /* the glow at the edges */
    hs_quad(g.cx, g.cy, g.cw, 16, gl0, gl1);
    hs_quad(g.cx, g.cy + g.ch - 16, g.cw, 16, gl1, gl0);
}
/* The title strip on the bezel: RAVEN NET // ROGUE ARENA > PAGE, P on the right. */
static void crt_title(float hud_w, const char *page, const char *right) {
    const crt_geo g = crt_get(hud_w);
    char t[96];
    if (page && page[0]) SDL_snprintf(t, sizeof t, "RAVEN NET // ROGUE > %s", page);
    else SDL_snprintf(t, sizeof t, "RAVEN NET // ROGUE ARENA");
    acr_hud_text_size(g.wx + 12, g.wy + 9, t, 13, 0x11, 0x12, 0x10, 255);
    if (right && right[0]) acr_hud_text_size(g.wx + g.ww - 12 - 11.0f * (float)SDL_strlen(right), g.wy + 10, right, 11, 0x11, 0x12, 0x10, 255);
}
/* Over everything: scanlines, the slow sweep, the hints (or a message) on the bezel. */
static void crt_front(float hud_w, const char *hint, const char *message) {
    const crt_geo g = crt_get(hud_w);
    for (float y = g.cy + 1; y < g.cy + g.ch; y += 3) acr_hud_line(g.cx, y, g.cx + g.cw, y, 0, 0, 0, 70);
    const float u = (float)(SDL_GetTicks() % 4000u) / 4000.0f, band = 30;
    const float by = g.cy - g.ch * 0.1f + g.ch * 1.2f * u;
    const float y0 = by < g.cy ? g.cy : by, y1 = by + band > g.cy + g.ch ? g.cy + g.ch : by + band;
    if (y1 > y0) acr_hud_rect(g.cx, y0, g.cw, y1 - y0, 120, 255, 150, 14, 1);
    const float hy = g.cy + g.ch + 11;
    if (message && message[0])
        acr_hud_text_size(hud_w * 0.5f - 11.0f * (float)SDL_strlen(message) * 0.5f, hy, message, 11, 0x7a, 0x20, 0x10, 255);
    else if (hint && hint[0])
        acr_hud_text_size(hud_w * 0.5f - 10.0f * (float)SDL_strlen(hint) * 0.5f, hy + 1, hint, 10, 0x11, 0x12, 0x10, 255);
}
/* A pane: green edge, a little darker inside. */
static void panel(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 0x02, 0x10, 0x04, 160, 1);
    acr_hud_rect(x, y, w, h, 0x2f, 0x8a, 0x38, 255, 0);
    acr_hud_rect(x + 1, y + 1, w - 2, h - 2, 0x2f, 0x8a, 0x38, 90, 0);
}
/* A pop-up over the panes: dark, bright edge. */
static void crt_popup(float x, float y, float w, float h) {
    acr_hud_rect(x - 3, y - 3, w + 6, h + 6, 0x7d, 0xff, 0x7d, 40, 1);
    acr_hud_rect(x, y, w, h, 0x02, 0x0c, 0x03, 245, 1);
    acr_hud_rect(x, y, w, h, 0xd8, 0xff, 0xd8, 255, 0);
    acr_hud_rect(x + 1, y + 1, w - 2, h - 2, 0x7d, 0xff, 0x7d, 255, 0);
}
/* The chosen row (garage.c's row_focus). */
static void crt_focus(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 0x1f, 0x6b, 0x26, 255, 1);
    acr_hud_rect(x, y, w, h, 0x7d, 0xff, 0x7d, 255, 0);
}

static void row(float x, float y, float w, const char *text, int selected, int dim) {
    if (selected) crt_focus(x - 8, y - 3, w, 14);
    if (dim) acr_hud_text(x, y, text, DIM);
    else if (selected) acr_hud_text(x, y, text, HILITE);
    else acr_hud_text(x, y, text, WHITE);
}

static void row16(float x, float y, float w, const char *text, int selected, int dim) {
    /* 16 a letter, for the one-panel screens (SOLO / CO-OP, NEW ARENA, DEFEATED, CLEARED) */
    if (selected) crt_focus(x - 8, y - 4, w, 24);
    if (dim) acr_hud_text_size(x, y, text, 16, DIM, 255);
    else if (selected) acr_hud_text_size(x, y, text, 16, HILITE, 255);
    else acr_hud_text_size(x, y, text, 16, WHITE, 255);
}

/* Lines of 16-unit text, split at '\n', 20 apart; the y after the last. */
static float lines16(float x, float y, const char *text, uint8_t r, uint8_t g, uint8_t b) {
    char one[64];
    while (text && *text) {
        const char *nl = SDL_strchr(text, '\n');
        const size_t n = nl ? (size_t)(nl - text) : SDL_strlen(text);
        SDL_snprintf(one, sizeof one, "%.*s", (int)n, text);
        acr_hud_text_size(x, y, one, 16, r, g, b, 255);
        y += 20;
        text = nl ? nl + 1 : NULL;
    }
    return y;
}

static void no_import_draw(float x, float y) {
    y = lines16(x, y, "THIS IMPORT HAS NO ARENA\nOPPONENTS YET.", BAD) + 8;
    y = lines16(x, y, "IMPORT YOUR MASTER OF ARENA DISC\nAGAIN TO PLAY ROGUE ARENA.", WHITE) + 8;
    lines16(x, y, "(DROP THE .CUE ON THE WINDOW,\nOR RUN ACR-IMPORT.)", DIM);
}

/* (a co-op player's side, borrowed for PREPARATION: the co-op ladder's rank) */
static int rank_now(void) { return (R.borrow ? ACR_GEN1_COOP_RUNGS : SLOTS) - R.run.wins; }

static void header(float hud_w, const char *title) {
    char line[96] = "";
    if (R.live) SDL_snprintf(line, sizeof line, "%ld P", (long)R.run.hangar.credits);
    crt_title(hud_w, SDL_strcmp(title, "ROGUE ARENA") ? title : NULL, line);
}

/* ---- shared drawing bits for the VS, victory and PART SPECS screens ---- */

static void text_at(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) { vs_text_at(x, y, t, size, r, g, b); }
static float text_w(const char *t, float size) { return vs_text_w(t, size); }
static void text_mid(float cx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) { vs_text_mid(cx, y, t, size, r, g, b); }
static void text_right(float rx, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) { vs_text_right(rx, y, t, size, r, g, b); }
/* Text with a dark edge (YOU WIN). */
static void text_edged(float x, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    const float e = size / 16.0f;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (dx || dy) acr_hud_text_size(x + dx * e, y + dy * e, t, size, 8, 8, 10, 255);
    acr_hud_text_size(x, y, t, size, r, g, b, 255);
}

static void gradient(float x, float y, float w, float h, const uint8_t c[3], float k0, float k1) { vs_gradient(x, y, w, h, c, k0, k1); }
static void frame(float x, float y, float w, float h, const uint8_t c[3], float t) { vs_frame(x, y, w, h, c, t); }
static void thick_line(float x0, float y0, float x1, float y1, float t, uint8_t r, uint8_t g, uint8_t b) { vs_thick_line(x0, y0, x1, y1, t, r, g, b); }
static void soft_dot(float cx, float cy, float rad, uint8_t r, uint8_t g, uint8_t b, uint8_t a) { vs_soft_dot(cx, cy, rad, r, g, b, a); }


static float ease_out(float t) { t = t < 0 ? 0 : t > 1 ? 1 : t; return 1 - (1 - t) * (1 - t) * (1 - t); }

/* Belt colours (AC1Recomp k_belt_band) and names as the victory lines say them. */
static const uint8_t k_band[11][3] = {
    { 0xE1, 0xE1, 0xDC }, { 0xEC, 0xA8, 0x24 }, { 0xEC, 0x70, 0x1C }, { 0x40, 0xA8, 0x48 }, { 0x30, 0x70, 0xD0 },
    { 0x80, 0x48, 0xB8 }, { 0xCC, 0x28, 0x28 }, { 0x8C, 0x54, 0x2C }, { 0x36, 0x36, 0x3C }, { 0x8C, 0x1C, 0x1C },
    { 0xB0, 0x8C, 0x28 },
};
static const char *const k_belt_said[11] = {
    "WHITE", "YELLOW", "ORANGE", "GREEN", "BLUE", "PURPLE", "RED", "BROWN", "BLACK", "BLACK AND RED", "BLACK AND GOLD",
};
static int belt_of_rank(int rank) { return acr_gen1_rogue_belt(SLOTS - rank); }

static const uint8_t k_blue[3] = { 120, 170, 235 }, k_red[3] = { 235, 90, 80 }, k_grey_box[3] = { 110, 116, 132 };

static void draw_ac(const int parts[SLOT_COUNT], const uint8_t colours[4][3], float x, float y, float w, float h,
                    float frac, float yaw, int lying, float shade) {
    vs_draw_ac(parts, colours, x, y, w, h, frac, yaw, lying, shade);
}

/* ---- the VS screen (vs_screen.c, shared with the Arena) ----
 * Ladder of 49 (AC1Recomp's): its belts are about five ranks, so the strip
 * along the bottom shows the last three ACs beaten (whatever their belt),
 * YOU, the next and the rest of the next one's belt; the last three beaten
 * are crossed out with a rifle shot on counts 3, 2, 1. */

static void foe_paint(const acr_gen1_rogue_foe *f, uint8_t c[4][3]) { SDL_memcpy(c, f->colours, 12); }

static void vs_strip(float hud_w, float sx, float t, const uint8_t band[3]);

static void vs_start(void) {
    R.mini_n = 0;
    const int my_rank = rank_now(), foe_rank = my_rank - 1;
    const int belt = belt_of_rank(foe_rank);
    int lo = foe_rank;
    while (lo > 1 && belt_of_rank(lo - 1) == belt) --lo;
    int hi = foe_rank;
    while (hi < SLOTS - 1 && belt_of_rank(hi + 1) == belt) ++hi;
    if (hi == lo) SDL_snprintf(R.vs_belt, sizeof R.vs_belt, "%s BELT  %d", acr_gen1_rogue_belt_name(belt), hi);
    else SDL_snprintf(R.vs_belt, sizeof R.vs_belt, "%s BELT  %d-%d", acr_gen1_rogue_belt_name(belt), hi, lo);
    const acr_gen1_rogue_world w = world();
    /* the beaten, oldest first (ranks above rank 50, the player's start) */
    int first = my_rank + 3;
    if (first > SLOTS - 1) first = SLOTS - 1;
    int beaten = 0;
    for (int r = first; r > my_rank && R.mini_n < VS_MINI_MAX; --r) {
        vs_mini *m = &R.mini[R.mini_n];
        acr_gen1_rogue_foe f;
        if (!acr_gen1_rogue_rung(&R.run, &w, &R.run.slot[SLOTS - r], &f)) continue;
        SDL_zero(*m);
        m->kind = VM_DOWN; m->rank = r;
        for (int s = 0; s < SLOT_COUNT; ++s) m->parts[s] = f.parts[s];
        foe_paint(&f, m->colours);
        ++R.mini_n;
        ++beaten;
    }
    /* the last three beaten are crossed out on counts 3, 2, 1 */
    for (int i = 0; i < beaten; ++i) {
        const int from_end = beaten - 1 - i;
        R.mini[i].slash_at = from_end >= 3 ? -9.0f : VS_C0 + (float)(4 - from_end) * VS_STEP;
    }
    if (R.mini_n < VS_MINI_MAX) {
        vs_mini *m = &R.mini[R.mini_n++];
        SDL_zero(*m);
        m->kind = VM_YOU; m->rank = my_rank;
        for (int s = 0; s < SLOT_COUNT; ++s) m->parts[s] = R.run.hangar.fitted[s];
        SDL_memcpy(m->colours, R.run.hangar.colours, 12);
    }
    for (int r = foe_rank; r >= lo && R.mini_n < VS_MINI_MAX; --r) {
        acr_gen1_rogue_foe f;
        if (!acr_gen1_rogue_rung(&R.run, &w, &R.run.slot[SLOTS - r], &f)) continue;
        vs_mini *m = &R.mini[R.mini_n++];
        SDL_zero(*m);
        m->kind = r == foe_rank ? VM_NEXT : VM_AHEAD;
        m->rank = r;
        m->top = r == lo && r != foe_rank;
        for (int s = 0; s < SLOT_COUNT; ++s) m->parts[s] = f.parts[s];
        foe_paint(&f, m->colours);
    }
    vs_setup s;
    SDL_zero(s);
    s.fight = &R.fight;
    s.mode = "ROGUE ARENA";
    s.right = R.vs_belt;
    SDL_memcpy(s.band, k_band[belt < 0 ? 0 : belt > 10 ? 10 : belt], 3);
    s.rank[0] = R.run.wins ? rank_now() : 0;
    s.rank[1] = foe_rank;
    /* the opponent's emblem (none for ghosts) */
    const acr_gen1_rogue_pick *p = acr_gen1_rogue_next_pick(&R.run);
    if (p && p->kind == ACR_GEN1_ROGUE_FOE) s.emblem[1] = vs_emblem(R.import_dir, p->arena, p->rank);
    R.fight.emblem[1] = s.emblem[1];   /* on its shoulder too */
    s.for_rank = foe_rank;
    s.tag = next_is_ghost() ? "GHOST" : NULL;
    s.stage = stage_name(R.fight.stage);
    s.hint = "ENTER / A  SORTIE NOW    ESC / B  BACK TO THE HUB";
    s.shots = beaten < 3 ? beaten : 3;
    s.strip = vs_strip;
    vs_open(&s);
}

/* The strip of small boxes along the bottom. */
static void vs_strip(float hud_w, float sx, float t, const uint8_t band[3]) {
    const float cx = hud_w * 0.5f;
    char s[16];
    float total = 0;
    for (int i = 0; i < R.mini_n; ++i) total += (R.mini[i].top ? 124 : 100) * sx + (i ? 15 : 0);
    float x = cx - total * 0.5f;
    const float pulse = 0.5f + 0.5f * SDL_sinf(t * 6.0f);
    for (int i = 0; i < R.mini_n; ++i) {
        const vs_mini *m = &R.mini[i];
        const float w = (m->top ? 124 : 100) * sx, h = m->top ? 100 : 80, y = 431 - h;
        float gk = 0, sk = 0;
        if (m->kind == VM_DOWN) {
            const float after = t - (m->slash_at + 0.08f);
            gk = SDL_clamp(after / 0.15f, 0.0f, 1.0f);
            sk = SDL_clamp(after / 0.5f, 0.0f, 1.0f);
            if (m->slash_at < -1) gk = sk = 1;
        }
        const uint8_t *tint = m->kind == VM_YOU ? k_blue : m->kind == VM_AHEAD ? (m->top ? band : k_grey_box) : k_red;
        gradient(x, y, w, h, tint, 0.5f, 0.12f);
        draw_ac(m->parts, m->colours, x, y, w, h, 0.62f, m->kind == VM_YOU ? -0.35f : 0.35f, 0, 1.0f - 0.5f * gk);
        if (gk > 0) acr_hud_rect(x, y, w, h, 40, 40, 44, (uint8_t)(150 * gk), 1);   /* greyed */
        if (sk > 0)                                          /* smoking */
            for (int k = 0; k < 6; ++k) {
                const float u = SDL_fmodf(t * 0.45f + (float)k / 6.0f + (float)m->rank * 0.37f, 1.0f);
                soft_dot(x + w * (0.25f + 0.1f * (float)k) + u * 8, y + h * 0.7f - u * h * 0.6f, 8 + u * 14,
                         60, 58, 56, (uint8_t)(150 * sk * (1 - u)));
            }
        if (m->kind == VM_DOWN) {                            /* the slash, then it stays */
            float prog = m->slash_at < -1 ? 1.0f : (t - m->slash_at) / 0.08f;
            if (prog > 0) {
                if (prog > 1) prog = 1;
                const float x0 = x + 5, y0 = y + h - 5, x1 = x + w - 5, y1 = y + 5;
                const float xe = x0 + (x1 - x0) * prog, ye = y0 + (y1 - y0) * prog;
                thick_line(x0, y0, xe, ye, 3.0f, 20, 0, 0);
                thick_line(x0, y0, xe, ye, 1.7f, 215, 40, 34);
                if (m->slash_at >= -1 && t - m->slash_at >= 0 && t - m->slash_at < 0.16f) soft_dot(xe, ye, 7, 255, 235, 190, 220);
            }
        }
        uint8_t col[3];
        float th = 2;
        if (m->kind == VM_DOWN) {
            col[0] = (uint8_t)(150 + (80 - 150) * gk); col[1] = (uint8_t)(70 + (80 - 70) * gk); col[2] = (uint8_t)(64 + (86 - 64) * gk);
        } else if (m->kind == VM_YOU) SDL_memcpy(col, k_blue, 3);
        else if (m->kind == VM_NEXT) {
            const float k = 0.75f + 0.25f * pulse;
            col[0] = (uint8_t)(k_red[0] * k); col[1] = (uint8_t)(k_red[1] * k); col[2] = (uint8_t)(k_red[2] * k);
            th = 3;
        } else if (m->top) SDL_memcpy(col, band, 3);
        else { col[0] = 96; col[1] = 102; col[2] = 118; }
        frame(x, y, w, h, col, th);
        if (m->kind == VM_YOU) SDL_strlcpy(s, "YOU", sizeof s);
        else SDL_snprintf(s, sizeof s, "%d", m->rank);
        if (m->kind == VM_DOWN && gk >= 1) text_mid(x + w * 0.5f, y + h + 6, s, 10, 150, 156, 170);
        else if (m->kind == VM_AHEAD && m->top) text_mid(x + w * 0.5f, y + h + 6, s, 10, 255, 196, 72);
        else text_mid(x + w * 0.5f, y + h + 6, s, 10, 236, 236, 236);
        x += w + 15;
    }
}


/* ---- the victory screen (fighting-game style, AC1Recomp's) ----
 * Black bars, a band in the belt's colour with the belt pattern in it, the
 * beaten AC on its back on the right (dark, smoking), the winner large on
 * the left rising out of the band. The beaten AC slides in from the left
 * (0-0.40 s), the winner from the right (0.30-0.72 s), YOU WIN stamps in
 * with a white flash at 0.72 s (the sting's big chord), then the two lines
 * are typed a word at a time, a tick each. */
#define VIC_DOWN    0.40f
#define VIC_WIN_AT  0.30f
#define VIC_WIN_LEN 0.42f
#define VIC_HIT     0.72f
#define VIC_POP     0.16f
#define VIC_FLASH   0.48f
#define VIC_TYPE    1.95f
#define VIC_WORD    0.18f

/* Victory lines by belt (AC1Recomp's, ladder words fitted to 49 + 1): the
 * words grow with the climb; '#' is the ranks left to the top. */
#define VL_N 8
static const char *const k_victory_belt[11][VL_N] = {
    { "EVERYONE STARTS AT THE BOTTOM.", "NOT BAD FOR A NEWCOMER.", "THE CROWD BARELY NOTICED. YET.",
      "A FIRST STEP. THERE ARE MANY MORE.", "THE BOOKIES JUST CHANGED YOUR ODDS.", "THE LOW RANKS ARE CROWDED. MAKE ROOM.",
      "YOUR AC HAS A FEW SCRATCHES NOW. GOOD.", "THE ARENA KEEPS A RECORD OF EVERYTHING." },
    { "THE ARENA IS STARTING TO KNOW YOUR NAME.", "SOMEONE IN THE STANDS IS CHEERING.", "THE ROOKIES ARE WATCHING YOU NOW.",
      "A FEW SPONSORS ARE TAKING NOTES.", "YOU ARE NOT A FLUKE.", "THAT ONE WILL NEED A NEW AC.",
      "ONE STEP CLOSER TO THE TOP.", "THEY NEVER SAW IT COMING." },
    { "YOUR SPONSORS ARE WATCHING.", "THE CROWD WANTS MORE.", "THE BETTING BOARD HAS YOUR NAME ON IT.",
      "THE BOTTOM OF THE BOARD IS BEHIND YOU.", "CLEAN WORK, RAVEN.", "THE MECHANICS ARE TALKING ABOUT YOUR AC.",
      "YOUR NAME IS ON THE BIG SCREEN NOW.", "THEY WILL STUDY THIS FIGHT." },
    { "THE ARENA HAS STOPPED LAUGHING.", "PEOPLE ARE BETTING ON YOU NOW.", "A CONTENDER, NOT A NEWCOMER.",
      "THE UPPER RANKS JUST FELT A CHILL.", "YOUR REPLAYS ARE GETTING VIEWS.", "THAT WAS NOT LUCK. EVERYONE SAW IT.",
      "THE GARAGE CREWS KNOW YOUR AC BY SOUND.", "THEY WILL REMEMBER THIS ONE." },
    { "THE CROWD CHANTS YOUR NAME.", "THE TOP 25 IS IN SIGHT.", "VETERANS ARE CHECKING YOUR RECORD.",
      "A REAL RAVEN NOW.", "THE PRESS WANTS AN INTERVIEW.", "YOU FIGHT LIKE YOU WERE BORN IN AN AC.",
      "THE RANKERS ABOVE YOU ARE NERVOUS.", "ANOTHER NAME CROSSED OFF THE BOARD." },
    { "HALFWAY UP. THE AIR IS GETTING THIN.", "THE TOP HALF BELONGS TO YOU NOW.", "ONLY THE SERIOUS RAVENS ARE LEFT.",
      "SPONSORS ARE FIGHTING OVER YOU.", "KIDS PAINT THEIR TOY ACS LIKE YOURS.", "THAT WAS A VETERAN. NOW IT IS SCRAP.",
      "THE TOP 20 HAS BEEN WARNED.", "THE BOARD MOVED YOUR NAME UP AGAIN." },
    { "THE TOP 20. FEW EVER GET THIS FAR.", "EVERY FIGHT FROM HERE IS A HEADLINE.", "THE ELITE ARE WATCHING YOUR REPLAYS.",
      "NO ONE CALLS YOU A NEWCOMER NOW.", "THE CROWD IS ON ITS FEET.", "THAT AC WAS BUILT TO BEAT YOU. IT FAILED.",
      "THE RANKS ABOVE ARE RUNNING OUT.", "A NAME THE ARENA WILL NOT FORGET." },
    { "THE TOP 15. LEGENDS LIVE UP HERE.", "THE BOOKIES STOPPED TAKING BETS ON THEM.", "EVEN THE CHAMPIONS ARE WATCHING NOW.",
      "EVERY RAVEN HERE HAS A STORY. NOW YOU DO.", "THE ARENA HAS NEVER SEEN A CLIMB LIKE IT.", "THE TOP 10 IS GETTING CLOSE.",
      "THAT WAS A LEGEND. WAS.", "THE CROWD KNOWS EVERY PART OF YOUR AC." },
    { "THE TOP 10. THE ARENA HOLDS ITS BREATH.", "# MORE TO THE TOP.", "ONLY CHAMPIONS ARE LEFT.",
      "EVERY SPONSOR WANTS YOU NOW.", "EVERY STEP NOW IS ARENA HISTORY.", "THE TOP 5 CAN HEAR YOU COMING.",
      "THERE ARE NO EASY FIGHTS UP HERE.", "# LEFT. THEY ARE ALL WATCHING." },
    { "# MORE TO THE TOP.", "THE LAST CLIMB.", "THE CHAMPION IS WATCHING THIS ONE.",
      "ONE OF THE GREATS. ALMOST THE GREATEST.", "THE WHOLE ARENA CAME TO SEE THIS.", "NOTHING LEFT ABOVE YOU BUT GIANTS.",
      "THE TOP IS IN SIGHT.", "THE CROWD HAS GONE SILENT." },
    { "NO ONE IS LEFT ABOVE YOU.", "THE ARENA BELONGS TO YOU.", "THEY WILL TELL STORIES ABOUT THIS RUN.",
      "THE TOP OF THE ARENA. YOURS.", "NO ONE IS LEFT ABOVE YOU.", "THE ARENA BELONGS TO YOU.",
      "THEY WILL TELL STORIES ABOUT THIS RUN.", "THE TOP OF THE ARENA. YOURS." },
};
static const char *const k_victory_rank_line[] = {
    "RANK # IS YOURS.", "RANK # TAKEN.", "YOU NOW HOLD RANK #.", "UP TO RANK #.", "RANK #. KEEP CLIMBING.",
};
static const char *const k_victory_ghost[] = {
    "YOUR OLD AC IS SCRAP NOW.", "YOU BEAT YOUR OWN PAST.", "THE LAST RUN IS BURIED.", "THAT AC LOST TO YOU TWICE NOW.",
};

static void fill_n(char *out, size_t cap, const char *tpl, int n) {
    size_t k = 0;
    for (const char *q = tpl; *q && k + 1 < cap; ++q) {
        if (*q != '#') { out[k++] = *q; continue; }
        char num[12];
        SDL_snprintf(num, sizeof num, "%d", n);
        for (const char *d = num; *d && k + 1 < cap; ++d) out[k++] = *d;
    }
    out[k] = 0;
}

static void victory_open(void) {
    rogue_sound_build();
    R.vic_t = 0;
    R.vic_words = 0;
    for (int s = 0; s < SLOT_COUNT; ++s) R.vic_parts[s] = R.fight.parts[1][s];
    SDL_memcpy(R.vic_colours, R.fight.colours[1], 12);
    SDL_snprintf(R.vic_beaten, sizeof R.vic_beaten, "%s  DOWN", R.fight.name[1]);
    const int wins = R.run.wins, rank = rank_now();
    SDL_snprintf(R.vic_rank, sizeof R.vic_rank, "RANK %d", rank);
    SDL_snprintf(R.vic_pay, sizeof R.vic_pay, "+%d P", 1 + R.run.income);
    /* the lines, by belt; a run never repeats a line within a belt */
    const int belt = acr_gen1_rogue_belt(wins);
    int belt_top = rank;
    while (belt_top < SLOTS && acr_gen1_rogue_belt(SLOTS - belt_top - 1) == belt) ++belt_top;
    const int step = belt_top - rank;                    /* 0 = just promoted */
    uint64_t q = R.run.seed ^ ((uint64_t)(belt + 1) * 0x9E3779B97F4A7C15ull) ^ ((uint64_t)R.run.attempt << 32);
    const int base = (int)acr_gen1_rogue_below(&q, VL_N);
    const int nr = (int)(sizeof k_victory_rank_line / sizeof k_victory_rank_line[0]);
    if (rank == 1) SDL_strlcpy(R.vic_line[0], "RANK 1. THE CHAMPION.", sizeof R.vic_line[0]);
    else if (wins == 1) SDL_snprintf(R.vic_line[0], sizeof R.vic_line[0], "FIRST WIN. RANK %d IS YOURS.", rank);
    else if (step == 0 && belt > 0) SDL_snprintf(R.vic_line[0], sizeof R.vic_line[0], "%s BELT. RANK %d.", k_belt_said[belt], rank);
    else fill_n(R.vic_line[0], sizeof R.vic_line[0], k_victory_rank_line[(base + wins) % nr], rank);
    if (R.vic_ghost && rank > 1) {
        const int ng = (int)(sizeof k_victory_ghost / sizeof k_victory_ghost[0]);
        SDL_strlcpy(R.vic_line[1], k_victory_ghost[(base + wins) % ng], sizeof R.vic_line[1]);
    } else if (rank == 2) SDL_strlcpy(R.vic_line[1], "ONE FIGHT LEFT. THE TOP AWAITS.", sizeof R.vic_line[1]);
    else fill_n(R.vic_line[1], sizeof R.vic_line[1], k_victory_belt[belt][(base + step) % VL_N], rank - 1);
    sfx_ui(SFX_WIN_STING);
}

static int victory_word_total(void) {
    int total = 0;
    for (int i = 0; i < 2; ++i)
        for (const char *q = R.vic_line[i]; *q; ++q)
            if (*q != ' ' && (q == R.vic_line[i] || q[-1] == ' ')) ++total;
    return total;
}
static int victory_words(void) {
    if (R.vic_t < VIC_TYPE) return 0;
    const int total = victory_word_total(), n = 1 + (int)((R.vic_t - VIC_TYPE) / VIC_WORD);
    return n < total ? n : total;
}
static int victory_typed(void) { return R.vic_t >= VIC_TYPE && victory_words() >= victory_word_total(); }

static void victory_draw(float hud_w, int elapsed_ms) {
    if (R.vic_t < VIC_DONE) R.vic_t += (float)elapsed_ms / 1000.0f;
    const float t = R.vic_t;
    const int words = victory_words();
    if (words > R.vic_words) { R.vic_words = words; if (t < VIC_DONE) sfx_ui(SFX_WIN_TICK); }
    const int belt = acr_gen1_rogue_belt(R.run.wins);
    const uint8_t *band = k_band[belt < 0 ? 0 : belt > 10 ? 10 : belt];
    const float by0 = 85, by1 = 301;
    /* black, the band with the belt pattern pressed in (the hub's tile) */
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 255, 1);
    acr_hud_rect(0, by0, hud_w, by1 - by0, band[0], band[1], band[2], 255, 1);
    if (R.tile_tex[belt])
        for (float y = by0; y < by1; y += 96)
            for (float x = 0; x < hud_w; x += 96) {
                const float hh = SDL_min(96.0f, by1 - y);
                acr_hud_sprite(R.tile_tex[belt], 64, 64, 0, 0, 64, 64 * hh / 96, x, y, 96, hh, 0, 0, 0, 40, ACR_HUD_ALPHA);
            }
    acr_hud_rect(0, by0 - 4, hud_w, 2, band[0], band[1], band[2], 255, 1);
    /* the beaten AC: on its back, dark, sliding in from the left; smoke once down */
    const float dw = 260, dh = 150, dx_end = hud_w - 27 - dw, dy = by1 + 15 - dh;
    const float dx = -dw + (dx_end + dw) * ease_out(t / VIC_DOWN);
    if (t >= VIC_DOWN) {
        const float k = t < VIC_DOWN + 0.8f ? (t - VIC_DOWN) / 0.8f : 1.0f;
        for (int i = 0; i < 6; ++i) soft_dot(dx + dw * (0.15f + 0.14f * (float)i), by1 - 8, 34, 60, 30, 0, 70);   /* the scorch */
        for (int i = 0; i < 14; ++i) {
            const float u = SDL_fmodf(t * 0.35f + (float)i / 14.0f, 1.0f);
            const float sxp = dx + 40 + (float)((i * 97) % 170), syp = dy + 40 + (float)((i * 53) % 22) - 10;
            soft_dot(sxp + u * 20, syp - u * 100, 15 + u * 28, 60, 58, 56, (uint8_t)(150 * k * (1 - u)));
        }
    }
    draw_ac(R.vic_parts, (const uint8_t (*)[3])R.vic_colours, dx, dy, dw, dh, 1.0f, 0.6f, 1, 0.41f);
    if (t >= VIC_DOWN) {                                     /* sparks, twinkling */
        const int f = (int)(t * 25.0f);
        for (int i = 0; i < 8; ++i) {
            if ((f + i * 3) % 7 >= 3) continue;
            const float spx = dx + 40 + (float)((i * 61) % 180), spy = dy + 30 + (float)((i * 37) % 80);
            soft_dot(spx, spy, 6, 255, 200, 96, 160);
            acr_hud_rect(spx - 4, spy, 9, 1.4f, 255, 240, 180, 255, 1);
            acr_hud_rect(spx, spy - 4, 1.4f, 9, 255, 240, 180, 255, 1);
        }
    }
    /* the winner: large, from the head down, rising out of the band */
    if (t >= VIC_WIN_AT) {
        const float ww = 320, wh = 420, wx_end = SDL_max(20.0f, hud_w * 40 / 853);
        const float wx = hud_w + (wx_end - hud_w) * ease_out((t - VIC_WIN_AT) / VIC_WIN_LEN);
        int me[SLOT_COUNT];
        for (int s = 0; s < SLOT_COUNT; ++s) me[s] = R.run.hangar.fitted[s];
        draw_ac(me, (const uint8_t (*)[3])R.run.hangar.colours, wx, 13, ww, wh, 0.86f, -0.45f, 0, 1.0f);
    }
    /* the bottom bar is in front of both */
    acr_hud_rect(0, by1 + 4, hud_w, 480 - by1 - 4, 0, 0, 0, 255, 1);
    acr_hud_rect(0, by1 + 1, hud_w, 2, band[0], band[1], band[2], 255, 1);
    text_at(24, 22, "ROGUE ARENA", 10, 170, 176, 190);
    if (t >= VIC_HIT) {
        const float sc = t < VIC_HIT + VIC_POP ? 43 : 32;
        text_edged(hud_w * 600 / 1280 - (sc - 32) * 3.5f, 110 - (sc - 32) * 0.5f, "YOU WIN", sc, 240, 240, 240);
        text_right(hud_w - 24, 22, R.vic_rank, 21, 240, 240, 240);
        text_right(hud_w - 24, 52, R.vic_pay, 16, 255, 200, 72);
    }
    if (t >= VIC_HIT + VIC_FLASH) text_right(hud_w - 27, by1 + 16, R.vic_beaten, 10, 170, 176, 190);
    int left = words;
    for (int i = 0; i < 2 && left > 0; ++i) {                /* a word at a time */
        char part[64];
        int k = 0, n = 0;
        const char *q = R.vic_line[i];
        while (q[k] && k < 63) {
            if (q[k] != ' ' && (k == 0 || q[k - 1] == ' ') && ++n > left) break;
            part[k] = q[k];
            ++k;
        }
        while (k > 0 && part[k - 1] == ' ') --k;
        part[k] = 0;
        left -= n > left ? left : n;
        const float sz = text_w(R.vic_line[i], 16) <= hud_w - 93 ? 16 : 11;
        text_at(67, 352 + i * 37, part, sz, 240, 240, 240);
    }
    if (victory_typed() && ((int)(t * 2) & 1) == 0) text_right(hud_w - 24, 456, "ENTER / A  CONTINUE", 10, 170, 176, 190);
    if (t >= VIC_HIT && t < VIC_HIT + VIC_FLASH)            /* the flash */
        acr_hud_rect(0, 0, hud_w, 480, 255, 255, 255, (uint8_t)(230 * (1 - (t - VIC_HIT) / VIC_FLASH)), 1);
}

/* ---- PART SPECS (Triangle / Tab on a prize or a saved part, AC1Recomp's) ----
 * Two windows: the part fitted in that slot now on the left, the new one on
 * the right, the same rows in both, the new values green / red against the
 * old with the difference, the part's shop text from the disc under them,
 * and the AC's weight, legs load and energy before > after. Sets and
 * upgrades get one window saying what they do. Up / down: the next prize. */
enum { ST_WEIGHT, ST_DRAIN, ST_OUTPUT, ST_AP, ST_DEF_S, ST_DEF_E, ST_RADAR, ST_RADAR_R, ST_COMPUTER, ST_ARM_LOAD,
       ST_SLOTS, ST_LOAD, ST_SPEED, ST_TURN, ST_STAB, ST_POWER, ST_BOOST_D, ST_CAP, ST_RED, ST_LOCKS, ST_AREA,
       ST_ATTACK, ST_AMMO, ST_RANGE, ST_RELOAD, ST_EPS, ST_MISS_LOCK, ST_KIND, ST_IMPACT, ST_MISS_RADAR, ST_N };
static const struct { const char *label; int better, key; } k_stat[ST_N] = {
    { "WEIGHT", -1, DS_WEIGHT }, { "ENERGY DRAIN", -1, DS_DRAIN }, { "OUTPUT", 1, DS_OUTPUT }, { "AP", 1, DS_AP },
    { "SHELL DEFENSE", 1, DS_DEF_S }, { "ENERGY DEFENSE", 1, DS_DEF_E }, { "RADAR", 0, DS_RADAR },
    { "RADAR RANGE", 1, DS_RADAR_R }, { "COMPUTER", 0, DS_COMPUTER }, { "ARM LOAD", 1, DS_ARM_LOAD },
    { "OPTION SLOTS", 1, DS_SLOTS }, { "LOAD", 1, DS_LOAD }, { "SPEED", 1, DS_SPEED }, { "TURNING", 1, DS_TURN },
    { "STABILITY", 1, DS_STAB }, { "BOOST POWER", 1, DS_POWER }, { "BOOST DRAIN", -1, DS_BOOST_D },
    { "CAPACITY", 1, DS_CAP }, { "RED ZONE", -1, DS_RED }, { "LOCK TARGETS", 1, DS_LOCKS }, { "LOCK AREA", 0, DS_AREA },
    { "ATTACK", 1, DS_ATTACK }, { "AMMO", 1, DS_AMMO }, { "RANGE", 1, DS_RANGE }, { "RELOAD TIME", -1, DS_RELOAD },
    { "ENERGY PER SHOT", -1, DS_EPS }, { "MISSILE LOCKS", 1, DS_SALVO }, { "AMMO TYPE", 0, DS_AMMO_FLAGS },
    { "IMPACT", 1, DS_IMPACT }, { "MISSILES ON RADAR", 0, DS_RADAR_FLAGS },
};

static int is_radar(int cat, int i) { return cat == ACR_GEN1_CAT_BACK && i >= 0 && i < ACR_GEN1_PART_MAX && (R.info.flags[cat][i] & ACR_GEN1_ROGUE_RADAR); }
static int is_warms(int i) { return i >= 0 && i < ACR_GEN1_PART_MAX && (R.cat.part[ACR_GEN1_CAT_ARMS][i].flags & ACR_GEN1_FIT_ARM_WEAPON); }

static int stat_rows(int cat, int warms, int radar, int out[ST_N]) {
    int n = 0;
    out[n++] = ST_WEIGHT;
    out[n++] = cat == ACR_GEN1_CAT_GENERATOR ? ST_OUTPUT : ST_DRAIN;
    switch (cat) {
    case ACR_GEN1_CAT_HEAD: out[n++] = ST_AP; out[n++] = ST_DEF_S; out[n++] = ST_DEF_E; out[n++] = ST_RADAR;
                            out[n++] = ST_RADAR_R; out[n++] = ST_COMPUTER; break;
    case ACR_GEN1_CAT_CORE: out[n++] = ST_AP; out[n++] = ST_DEF_S; out[n++] = ST_DEF_E; out[n++] = ST_ARM_LOAD;
                            out[n++] = ST_SLOTS; break;
    case ACR_GEN1_CAT_LEGS: out[n++] = ST_AP; out[n++] = ST_DEF_S; out[n++] = ST_DEF_E; out[n++] = ST_LOAD;
                            out[n++] = ST_SPEED; out[n++] = ST_TURN; out[n++] = ST_STAB; break;
    case ACR_GEN1_CAT_ARMS: out[n++] = ST_AP; out[n++] = ST_DEF_S; out[n++] = ST_DEF_E;
                            if (warms) { out[n++] = ST_ATTACK; out[n++] = ST_AMMO; out[n++] = ST_RANGE; out[n++] = ST_RELOAD; out[n++] = ST_KIND; }
                            break;
    case ACR_GEN1_CAT_HAND: case ACR_GEN1_CAT_BACK:
        if (radar) { out[n++] = ST_RADAR_R; out[n++] = ST_MISS_RADAR; break; }
        out[n++] = ST_ATTACK; out[n++] = ST_AMMO; out[n++] = ST_RANGE; out[n++] = ST_RELOAD;
        out[n++] = ST_EPS; out[n++] = ST_MISS_LOCK; out[n++] = ST_KIND; break;
    case ACR_GEN1_CAT_BLADE: out[n++] = ST_ATTACK; out[n++] = ST_IMPACT; break;
    case ACR_GEN1_CAT_BOOSTER: out[n++] = ST_POWER; out[n++] = ST_BOOST_D; break;
    case ACR_GEN1_CAT_FCS: out[n++] = ST_LOCKS; out[n++] = ST_AREA; break;
    case ACR_GEN1_CAT_GENERATOR: out[n++] = ST_CAP; out[n++] = ST_RED; break;
    }
    return n;
}

/* Stat `st` of part (cat, i): 1 and the number, 2 and text, 0 none. */
static int stat_of(int cat, int i, int st, long *v, char *txt, size_t cap) {
    if (!R.specs || cat < 0 || cat >= ACR_GEN1_CAT_COUNT || i < 0 || i >= ACR_GEN1_PART_MAX || !R.specs->present[cat][i]) return 0;
    const int32_t *p = R.specs->v[cat][i];
    const int32_t x = p[k_stat[st].key];
    if (x == DEMO_SPEC_NONE) return 0;
    switch (st) {
    case ST_RADAR: SDL_strlcpy(txt, x ? "YES" : "NO", cap); return 2;
    case ST_RADAR_R: *v = x / 10; return 1;
    case ST_COMPUTER: { static const char *const k[3] = { "STANDARD", "DETAILED", "ROUGH" }; SDL_strlcpy(txt, x >= 0 && x < 3 ? k[x] : "?", cap); return 2; }
    case ST_AREA: { static const char *const k[5] = { "STANDARD", "SIDEWAY", "LENGTHWAY", "WIDE & SHALLOW", "NARROW & DEEP" };
                    SDL_strlcpy(txt, x >= 0 && x < 5 ? k[x] : "?", cap); return 2; }
    case ST_KIND: SDL_strlcpy(txt, x & 0x20 ? "ENERGY" : "SOLID", cap); return 2;
    case ST_MISS_RADAR: SDL_strlcpy(txt, x & 1 ? "SHOWN" : "NOT SHOWN", cap); return 2;
    case ST_MISS_LOCK: if (p[DS_KIND] != 1) return 0; *v = x; return 1;
    case ST_EPS: if (!x) return 0; *v = x; return 1;
    default: *v = x; return 1;
    }
}

static void num(long v, char *out, size_t cap) {
    char t[24];
    SDL_snprintf(t, sizeof t, "%ld", v < 0 ? -v : v);
    const size_t n = SDL_strlen(t);
    size_t k = 0;
    if (v < 0 && k + 1 < cap) out[k++] = '-';
    for (size_t i = 0; i < n && k + 1 < cap; ++i) {
        out[k++] = t[i];
        if ((n - 1 - i) % 3u == 0 && i + 1 < n && k + 1 < cap) out[k++] = ',';
    }
    out[k] = 0;
}

/* The AC's weight, legs load and energy use with these parts. */
static void totals_of(const uint8_t fitted[SLOT_COUNT], long *weight, int *legs_pct, int *energy_pct) {
    acr_gen1_hangar h = R.run.hangar;
    SDL_memcpy(h.fitted, fitted, sizeof h.fitted);
    acr_gen1_fit_build b;
    acr_gen1_garage_build(&h, &R.cat, &b);
    acr_gen1_fit_numbers nm;
    SDL_zero(nm);
    acr_gen1_fit_check(&b, &nm);
    *weight = (long)nm.carried_weight + (b.parts.legs.present ? b.parts.legs.weight : 0);
    *legs_pct = b.parts.legs.carry_limit ? (int)(nm.carried_weight * 100 / b.parts.legs.carry_limit) : 0;
    const long out = b.parts.generator.present ? b.parts.generator.energy_drain : 0;
    *energy_pct = out ? (int)((out - nm.energy_surplus) * 100 / out) : 0;
}

static void specs_draw(float hud_w) {
    const crt_geo cg = crt_get(hud_w);
    const float oy = cg.cy - 12;                                /* inside the CRT */
    acr_hud_rect(cg.cx, cg.cy, cg.cw, cg.ch, 0, 0, 0, 170, 1);   /* the screen behind, greyed */
    const int from_prize = R.specs_back == RS_PRIZE;
    acr_gen1_rogue_offer o;
    SDL_zero(o);
    char head_r[32];
    if (R.specs_back == RS_PREP) {               /* PREPARATION: the shop or storage row */
        int fits;
        if (!prep_offer(&o, &fits)) return;
        if (!fits) o.nput = 0;
        SDL_snprintf(head_r, sizeof head_r, "%s %d OF %d", R.tab == 0 ? "SHOP" : "REPOSITORY", R.cur + 1, prep_specs_n());
    } else if (from_prize) {
        if (R.cur >= R.offers) return;
        o = R.offer[R.cur];
        SDL_snprintf(head_r, sizeof head_r, "PRIZE %d OF %d", R.cur + 1, R.offers);
    } else {
        const acr_gen1_rogue_world w = world();
        if (R.cur >= R.run.saved_n) return;
        if (!acr_gen1_rogue_saved_fit(&R.run, &w, R.cur, &o)) {
            o.kind = ACR_GEN1_OFFER_PART;
            o.cat = R.run.saved[R.cur][0];
            o.index = R.run.saved[R.cur][1];
            o.nput = 0;
        }
        SDL_snprintf(head_r, sizeof head_r, "SAVED %d OF %d", R.cur + 1, R.run.saved_n);
    }
    char line[160];
    const float x0 = cg.cx + 4, wx = cg.cw - 8;
    panel(x0, cg.cy + 2, wx, cg.ch - 4);
    text_at(x0 + 12, oy + 22, "PART SPECS", 16, HILITE);
    if (o.kind != ACR_GEN1_OFFER_PART) {                        /* one window: what it does */
        char name[40], cat[96];
        offer_title(&o, name, sizeof name, cat, sizeof cat);
        text_right(x0 + wx - 12, oy + 26, head_r, 8, 150, 156, 170);
        text_at(x0 + 24, oy + 60, name, 16, 255, 255, 255);
        SDL_snprintf(line, sizeof line, "%u P", (unsigned)o.cost);
        text_right(x0 + wx - 24, oy + 60, line, 16, 255, 196, 72);
        float y = oy + 92;
        if (o.kind == ACR_GEN1_OFFER_OPTS) {
            static const char *const k_short[12] = { "MISSILES ON RADAR", "JAMS MISSILE LOCKS", "AUTO MISSILE FIRE",
                "LESS IMPACT SHOCK", "LESS CANNON RECOIL", "MORE ENERGY OUTPUT", "FASTER LOCK-ON", "LESS SOLID DAMAGE",
                "LESS ENERGY DAMAGE", "FASTER ENERGY RECHARGE", "STRONGER ENERGY WEAPONS", "LESS ENERGY USED" };
            for (int i = 0; i < 12; ++i) {
                SDL_snprintf(line, sizeof line, "%-10s %s", R.names && R.names[ACR_GEN1_CAT_OPTION][i][0] ? R.names[ACR_GEN1_CAT_OPTION][i] : "OPTION", k_short[i]);
                text_at(x0 + 24 + (i & 1) * (wx * 0.5f), y + (float)(i / 2) * 16, line, 8, 220, 230, 235);
            }
            y += 6 * 16 + 10;
            text_at(x0 + 24, y, "ALL FITTED: OPTION SLOTS NO LONGER COUNT", 8, 120, 230, 140); y += 16;
            text_at(x0 + 24, y, "FOR THE REST OF THIS ATTEMPT (A RETRY TAKES IT AWAY)", 8, 150, 156, 170);
        } else if (o.kind == ACR_GEN1_OFFER_HPLUS) {
            static const char *const k_hp[] = { "NO LOAD LIMITS: LEGS AND ARMS CARRY ANY WEIGHT",
                "NO ENERGY LIMIT: ANY GENERATOR RUNS ANY PARTS", "BUILT-IN RADAR WHEN NO RADAR IS FITTED",
                "TWO-LEGGED ACS FIRE BACK CANNONS STANDING", "BOOSTING DRAINS HALF, ENERGY REFILLS TWICE AS FAST",
                "FOR THE REST OF THIS ATTEMPT (A RETRY TAKES IT AWAY)" };
            for (int i = 0; i < 6; ++i, y += 18) text_at(x0 + 24, y, k_hp[i], 8, i == 5 ? 150 : 220, i == 5 ? 156 : 230, i == 5 ? 170 : 235);
        } else if (o.kind == ACR_GEN1_OFFER_INCOME) {
            const int now_p = 1 + R.run.income;
            text_at(x0 + 24, y, "EVERY WIN PAYS 1 P MORE FROM NOW ON", 8, 220, 230, 235); y += 18;
            SDL_snprintf(line, sizeof line, "A WIN PAYS %d P NOW, %d P WITH THIS", now_p, now_p + 1);
            text_at(x0 + 24, y, line, 8, 220, 230, 235); y += 18;
            SDL_snprintf(line, sizeof line, "PAYS ITS %u P BACK AFTER %u WINS", (unsigned)o.cost, (unsigned)o.cost);
            text_at(x0 + 24, y, line, 8, 220, 230, 235);
        } else {                                                /* a set: each part, a line of its shop text */
            for (int k = 0; k <= o.xn && k < 3; ++k) {
                const int c = k ? o.xcat[k - 1] : o.cat, id = k ? o.xindex[k - 1] : o.index;
                SDL_snprintf(line, sizeof line, "%s  %s", pname(c, id), cat_label(c));
                text_at(x0 + 24, y, line, 8, 255, 220, 120); y += 14;
                if (R.specs && c < ACR_GEN1_CAT_COUNT && id < ACR_GEN1_PART_MAX)
                    for (int j = 0; j < R.specs->text_n[c][id]; ++j, y += 12) text_at(x0 + 36, y, R.specs->text[c][id][j], 8, 170, 176, 190);
                y += 8;
            }
        }
    } else {                                                    /* two windows */
        const int slot = o.nput ? o.put_slot[0] : (o.cat == ACR_GEN1_CAT_BACK ? ACR_GEN1_SLOT_BACK_L : -1);
        int lslot = slot;
        if (lslot < 0) for (int s = 0; s < SLOT_COUNT; ++s) if (acr_gen1_slot_category((acr_gen1_slot)s) == o.cat) { lslot = s; break; }
        const int lid = lslot >= 0 ? R.run.hangar.fitted[lslot] : ACR_GEN1_NO_PART;
        const int has_l = lid != ACR_GEN1_NO_PART && R.specs && R.specs->present[o.cat][lid];
        const float cw = (wx - 36) * 0.5f, lx = x0 + 12, rx = x0 + 24 + cw, top = oy + 50;
        panel(lx, top, cw, 250);
        panel(rx, top, cw, 250);
        text_at(lx + 10, top + 8, o.nput >= 2 ? "FITTED NOW  LEFT" : "FITTED NOW", 10, 150, 156, 170);
        text_at(rx + 10, top + 8, head_r, 8, 150, 156, 170);
        char tl[48], tr[48];
        SDL_snprintf(tl, sizeof tl, "%s  %s", cat_label(o.cat), has_l ? R.specs->type[o.cat][lid] : "");
        SDL_snprintf(tr, sizeof tr, "%s  %s", cat_label(o.cat), R.specs && R.specs->present[o.cat][o.index] ? R.specs->type[o.cat][o.index] : "");
        text_at(lx + 10, top + 22, has_l ? pname(o.cat, lid) : "(EMPTY)", 16, has_l ? 255 : 150, has_l ? 255 : 156, has_l ? 255 : 170);
        text_at(rx + 10, top + 22, pname(o.cat, o.index), 16, 255, 255, 255);
        text_at(lx + 10, top + 42, tl, 8, 150, 156, 170);
        text_at(rx + 10, top + 42, tr, 8, 150, 156, 170);
        SDL_snprintf(line, sizeof line, "%u P", (unsigned)o.cost);
        if (from_prize || R.specs_back == RS_PREP) text_right(rx + cw - 10, top + 22, line, 16, 255, 196, 72);
        int rows[ST_N];
        const int n = stat_rows(o.cat, o.cat == ACR_GEN1_CAT_ARMS && (is_warms(o.index) || (has_l && is_warms(lid))), is_radar(o.cat, o.index), rows);
        float y = top + 64;
        for (int i = 0; i < n; ++i) {
            long a = 0, b = 0;
            char ta[24] = "", tb[24] = "";
            const int ka = has_l ? stat_of(o.cat, lid, rows[i], &a, ta, sizeof ta) : 0;
            const int kb = stat_of(o.cat, o.index, rows[i], &b, tb, sizeof tb);
            if (!ka && !kb) continue;
            char va[24], vb[24];
            if (ka == 1) num(a, va, sizeof va); else SDL_strlcpy(va, ka ? ta : "-", sizeof va);
            if (kb == 1) num(b, vb, sizeof vb); else SDL_strlcpy(vb, kb ? tb : "-", sizeof vb);
            text_at(lx + 10, y, k_stat[rows[i]].label, 8, 170, 176, 190);
            text_right(lx + cw - 12, y, va, 8, 220, 230, 235);
            text_at(rx + 10, y, k_stat[rows[i]].label, 8, 170, 176, 190);
            int better = 0;
            char d[24] = "";
            if (ka == 1 && kb == 1 && a != b) {
                char dd[20];
                num(b - a, dd, sizeof dd);
                SDL_snprintf(d, sizeof d, "%s%s", b > a ? "+" : "", dd);
                better = k_stat[rows[i]].better ? ((b > a) == (k_stat[rows[i]].better > 0) ? 1 : -1) : 0;
            }
            const uint8_t cr = better > 0 ? 120 : better < 0 ? 255 : 220, cg = better > 0 ? 230 : better < 0 ? 90 : 230,
                          cb = better > 0 ? 140 : better < 0 ? 70 : 235;
            text_right(rx + cw - 12 - (d[0] ? 64 : 0), y, vb, 8, cr, cg, cb);
            if (d[0]) text_right(rx + cw - 12, y, d, 8, cr, cg, cb);
            y += 15;
        }
        /* the shop's text, under the new part */
        float ty = top + 262;
        if (R.specs && R.specs->present[o.cat][o.index])
            for (int j = 0; j < R.specs->text_n[o.cat][o.index]; ++j, ty += 13)
                text_at(rx, ty, R.specs->text[o.cat][o.index][j], 8, 220, 230, 235);
        if (has_l)
            for (int j = 0, yy = (int)(top + 262); j < R.specs->text_n[o.cat][lid]; ++j, yy += 13)
                text_at(lx, (float)yy, R.specs->text[o.cat][lid][j], 8, 150, 156, 170);
        /* the AC with it fitted, against the AC now */
        if (o.nput) {
            long w0, w1;
            int l0, l1, e0, e1;
            totals_of(R.run.hangar.fitted, &w0, &l0, &e0);
            totals_of(o.put_fitted[0], &w1, &l1, &e1);
            char a[16], b[16];
            num(w0, a, sizeof a);
            num(w1, b, sizeof b);
            SDL_snprintf(line, sizeof line, "WEIGHT %s > %s  LEGS %d%% > %d%%  ENERGY %d%% > %d%%%s",
                         a, b, l0, l1, e0, e1, R.run.plus ? "  H+" : "");
            const int bad = !R.run.plus && (l1 > 100 || e1 > 100);
            text_at(x0 + 12, oy + 372, line, 8, bad ? 255 : 220, bad ? 90 : 230, bad ? 70 : 235);
        } else if (!from_prize) text_at(x0 + 12, oy + 372, "IT CAN'T BE EQUIPPED WITH YOUR CURRENT PARTS.", 8, 255, 90, 70);
    }
}

#include "rogue_prep.inc"

/* The run summary (2026-12-16): what the attempt did, then any records it
 * broke. Returns the y under it. */
static float summary_draw(float x, float y) {
    char line[160];
    SDL_snprintf(line, sizeof line, "WINS %d   ELITES BEATEN %d\nCONDITION FIGHTS WON %d\nP EARNED %d   P SPENT %d\nUPGRADES HELD %d",
                 R.run.wins, R.run.elites, R.run.cond_wins, R.run.points, R.run.spent, upgrades_held(&R.run));
    y = lines16(x, y, line, WHITE) + 6;
    static const struct { unsigned bit; const char *said; } k_rec[] = {
        { ACR_GEN1_BEST_FIRST_CLEAR, "FIRST CLEAR!" }, { ACR_GEN1_BEST_FEWEST, "RECORD: FEWEST ATTEMPTS" },
        { ACR_GEN1_BEST_RANK, "RECORD: HIGHEST RANK" }, { ACR_GEN1_BEST_P, "RECORD: MOST P IN A RUN" },
        { ACR_GEN1_BEST_UPGRADES, "RECORD: MOST UPGRADES" },
    };
    int shown = 0;
    for (size_t i = 0; i < SDL_arraysize(k_rec) && shown < 2; ++i)
        if (R.broke & k_rec[i].bit) { y = lines16(x, y, k_rec[i].said, AMBER) + 2; ++shown; }
    return y;
}

/* Personal bests on the start menu. */
static void bests_lines(float x, float y) {
    char line[160];
    if (!R.bests.runs) return;
    SDL_snprintf(line, sizeof line, "BESTS: RANK %d  CLEARS %d\nRUNS %d  MOST P %d",
                 R.bests.best_rank, R.bests.clears, R.bests.runs, R.bests.most_p);
    lines16(x, y, line, DIM);
}

void rogue_draw(float hud_w, int elapsed_ms) {
    char line[128], title[64];
    if (R.message_ms > 0) R.message_ms -= elapsed_ms;
    const int belt = acr_gen1_rogue_belt(R.run.wins);
    (void)belt;
    crt_back(hud_w);                              /* ASSEMBLY's CRT (user, 2026-12-02: no belt pattern) */
    const char *hint = NULL;
    const crt_geo geo = crt_get(hud_w);
    const float lx = geo.cx + 8, cw = geo.cw - 16;

    switch (R.screen) {
    case RS_MODE:
        header(hud_w, "ROGUE ARENA");
        panel(lx, 46, cw, 384);
        if (!R.ok) { no_import_draw(lx + 16, 60); break; }
        {
            static const char *const k_mode[3] = { "SOLO", "CO-OP (2-4 PLAYERS)", "BACK" };
            static const char *const k_mode_said[3] = {
                "ONE AC. ONE LIFE. 49 RIVALS.",
                "2-4 PLAYERS, ONE LADDER:\n19 RANKS, ONE RIVAL FOR EACH OF YOU.",
                "BACK TO THE GARAGE." };
            for (int i = 0; i < 3; ++i)
                row16(lx + 24, 62 + i * 26.0f, 440, i == 1 && g_partner ? "CO-OP (WITH YOUR PARTNER)" : k_mode[i], i == R.cur, 0);
            float y = lines16(lx + 16, 156, k_mode_said[R.cur < 3 ? R.cur : 0], WHITE) + 10;
            if (R.cur == 1 && g_partner) {
                lines16(lx + 16, y, "A: OFFER IT TO YOUR PARTNER.\nTHEY JOIN IN THEIR MULTIPLAYER TAB\nYOU ARE PLAYER 1 OF THE RUN,\nYOUR PARTNER PLAYER 2.", DIM);
                if (g_partner_wait) partner_wait_draw(hud_w, "ROGUE ARENA CO-OP", "THEY JOIN FROM THE TOP OF MULTIPLAYER.");
            } else if (R.cur == 1) {
                lines16(lx + 16, y, "ON THIS PC, SPLIT SCREEN:\nPLAYER 1 ON THE KEYBOARD OR\nCONTROLLER 1, PLAYERS 2-4 ON\nCONTROLLERS 2-4 (FOUR-WAY SPLIT).\nONLINE CO-OP: 2 PLAYERS.", DIM);
            }
        }
        break;
    case RS_COOP:
        coop_draw(hud_w, elapsed_ms);
        break;
    case RS_MENU: {
        header(hud_w, "ROGUE ARENA");
        panel(lx, 46, cw, 384);
        if (!R.ok) { no_import_draw(lx + 16, 60); break; }
        lines16(lx + 16, 58, "ONE AC. ONE LIFE. 49 RIVALS.", WHITE);
        lines16(lx + 16, 82, "WIN FOR P, SPEND IT IN PREPARATION.\nONE LOSS ENDS THE RUN.", DIM);
        int ids[4];
        const int n = menu_rows(ids);
        if (R.cur >= n) R.cur = 0;
        for (int i = 0; i < n; ++i) row16(lx + 24, 140 + i * 26.0f, 440, k_menu_name[ids[i]], i == R.cur, 0);
        if (R.live) {
            const char *state = R.run.cleared ? "CLEARED" : R.run.over ? "LOST" : "IN PROGRESS";
            SDL_snprintf(line, sizeof line, "LAST RUN: %s\nRANK %d  BEST RANK %d\nATTEMPT %d  GHOSTS %d", state, rank_now(),
                         SLOTS - R.run.best, R.run.attempt + 1, R.run.ghosts);
            const float y = lines16(lx + 16, 260, line, WHITE) + 6;
            SDL_snprintf(line, sizeof line, "SEED %016llX", (unsigned long long)R.run.seed);
            lines16(lx + 16, y, line, DIM);
        }
        bests_lines(lx + 16, 360);
        break;
    }
    case RS_HUB: case RS_STAGES: case RS_LADDER:
        SDL_snprintf(title, sizeof title, "RANK %d", rank_now());
        header(hud_w, R.screen == RS_LADDER ? "LADDER" : title);
        hub_draw(hud_w);
        hint = R.screen == RS_LADDER ? "UP/DOWN  SCROLL   LEFT/RIGHT  PAGE   A / B  BACK" : R.screen == RS_STAGES ? "LEFT/RIGHT  CHOOSE   L1  RANDOM   A  OK   B  BACK"
                                     : "UP/DOWN  CHOOSE   A  OK   B  QUIT";
        break;
    case RS_NOTICE:
        SDL_snprintf(title, sizeof title, "RANK %d", rank_now());
        header(hud_w, title);
        hub_draw(hud_w);
        notice_draw(hud_w);
        hint = "A  OK";
        break;
    case RS_BONUS: case RS_BONUS_PRIZE:
        SDL_snprintf(title, sizeof title, "RANK %d", rank_now());
        header(hud_w, R.screen == RS_BONUS ? "BONUS ROUND" : title);
        hub_draw(hud_w);
        if (R.screen == RS_BONUS) bonus_draw(hud_w); else bonus_prize_draw(hud_w);
        hint = R.screen == RS_BONUS ? "UP/DOWN  CHOOSE   A  OK" : "A  OK";
        break;
    case RS_START: {
        header(hud_w, "NEW AC");
        uint8_t ch[3][SLOT_COUNT];
        const acr_gen1_rogue_world w = world();
        acr_gen1_rogue_start_choices(&w, R.run.start_seed, ch);
        start_draw(hud_w, (const uint8_t (*)[SLOT_COUNT])ch, R.cur, NULL, (const uint8_t (*)[3])R.run.hangar.colours);
        hint = "LEFT/RIGHT  CHOOSE   A  TAKE THIS AC   B  BACK";
        break;
    }
    case RS_VS:
        vs_draw(hud_w, elapsed_ms);
        break;
    case RS_RESULT:
        victory_draw(hud_w, elapsed_ms);
        break;
    case RS_SPECS:
        if (R.specs_back != RS_PREP) break;
        goto prep_screens;                        /* the preparation behind the pop-up */
    case RS_PREP: case RS_PREP_ASK:
    prep_screens:
        if (R.borrow) SDL_snprintf(title, sizeof title, "%s > PREPARATION", R.whose);
        else SDL_snprintf(title, sizeof title, "PREPARATION");
        header(hud_w, title);
        prep_draw(hud_w);
        hint = R.screen == RS_PREP_ASK ? "UP/DOWN  CHOOSE   A  OK   B  BACK"
             : R.tab == 2 ? "L1/R1 TAB  A EQUIP  X SELL  Y COMPARE  B READY"
             : R.tab == 0 ? "L1/R1 TAB  A BUY  Y COMPARE  B READY"
             : "L1/R1 TAB  A OPEN  B READY";
        break;
    case RS_LOST: {
        header(hud_w, "DEFEATED");
        panel(lx, 60, cw, 340);
        SDL_snprintf(line, sizeof line, "RUN OVER AT RANK %d. BEST %d.", rank_now(), SLOTS - R.run.best);
        float y = lines16(lx + 24, 70, line, HILITE) + 6;
        y = summary_draw(lx + 24, y) + 4;
        if (R.run.wins) {
            SDL_snprintf(line, sizeof line, "YOUR AC STAYS AS A GHOST\nAT RANK %d IF YOU RETRY.", rank_now());
            y = lines16(lx + 24, y, line, DIM) + 4;
        }
        static const char *const k_lost[3] = { "RETRY ARENA", "NEW ARENA", "QUIT" };
        y += 6;
        for (int i = 0; i < 3; ++i) row16(lx + 40, y + i * 26.0f, 300, k_lost[i], i == R.cur, 0);
        lines16(lx + 24, y + 3 * 26.0f + 8, "RETRY: THE SAME 49, A NEW AC.", DIM);
        break;
    }
    case RS_CLEARED: {
        header(hud_w, "CLEARED");
        panel(lx, 60, cw, 340);
        lines16(lx + 24, 76, "ROGUE ARENA CLEARED.\nRANK 1.  BLACK-GOLD BELT.", HILITE);
        SDL_snprintf(line, sizeof line, "ATTEMPTS %d   GHOSTS %d\nSEED %016llX", R.run.attempt + 1, R.run.ghosts,
                     (unsigned long long)R.run.seed);
        float y = lines16(lx + 24, 124, line, DIM) + 6;
        y = summary_draw(lx + 24, y) + 10;
        static const char *const k_done[2] = { "NEW ARENA", "BACK TO THE GARAGE" };
        for (int i = 0; i < 2; ++i) row16(lx + 40, y + i * 26.0f, 340, k_done[i], i == R.cur, 0);
        break;
    }
    }
    if (R.screen == RS_SPECS) { specs_draw(hud_w); hint = "UP/DOWN  NEXT   Y / B  CLOSE"; }
    if (R.screen == RS_COOP && !hint) hint = g_coop_hint;
    if (R.screen != RS_VS && R.screen != RS_RESULT) crt_front(hud_w, hint ? hint : "UP/DOWN  CHOOSE   A  OK   B  BACK", R.message_ms > 0 ? R.message : NULL);
}

int rogue_vs_due(void) {
    return R.screen == RS_VS && vs_due();
}

/* ---- co-op ---- */

#include "rogue_coop.inc"
