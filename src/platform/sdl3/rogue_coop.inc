/* Rogue Arena co-op screens (docs/ROGUE-ARENA-COOP.md), included at the end
 * of rogue.c so they share its drawing, sounds, stages and prize screen.
 * The rules are in src/gen1/acr_gen1_coop.c.
 *
 * On one PC: player 1 on the keyboard or controller 1, player 2 on
 * controller 2, split screen in fights; both controllers drive the menus,
 * which say whose turn it is.
 *
 * Online (rogue_coop_net.inc): the host keeps the run and sends it whole
 * whenever it changes; each PC shows its own player's screens (rejoin
 * choice, prize screen, SWAP PARTS) at the same time; the guest's choices
 * go to the host as messages; both press READY before a fight, which runs
 * on rollback. */

#include "acr_gen1_coop.h"

#define CSLOTS ACR_GEN1_COOP_RUNGS   /* co-op: 19 pairs + the players (solo is 49 + 1) */

enum { CS_MENU, CS_HUB, CS_STAGES, CS_STASH, CS_STASH_ASK, CS_VS, CS_RESULT, CS_REJOIN, CS_LOST, CS_DUEL,
       CS_CLEARED,
       CS_WAIT,                                  /* online: waiting for the host */
       CS_START, CS_LADDER,                      /* 2026-12-02: pick 1 of 3; the ladder in the middle pane */
       CS_BONUS, CS_BONUS_PRIZE };               /* 2026-12-15: bonus rounds */

static struct {
    acr_gen1_coop run;
    int live;                                 /* a run exists (file or new) */
    int screen, cur, ask_cur, ask_n, ask_put[4];
    int who;                                  /* whose turn: rejoin, prize, the stash's equip */
    int prize_who;                            /* the player whose prize screen is borrowed */
    int last_down[2];                         /* the result screen: who was destroyed */
    int last_draw;                            /* the duel was a draw */
    uint8_t noticed[2];                       /* the win whose +P notice each player has seen */
    int bonus_seen;                           /* 1 + the wins whose BONUS ROUND pop-up was shown */
    int bonus_prize;                          /* a bonus round just ended: its pop-up is due */
} C;

/* Online (rogue_coop_net.inc). */
enum { AW_NONE, AW_STATE, AW_REJOIN };
static struct {
    net_link *link;                           /* NULL: one PC */
    int local;                                /* this PC's player: 0 the host, 1 the guest */
    char pilot[2][24], ac[2][24];             /* each player's names (the NETWORK names) */
    int delay;                                /* input delay in fights */
    int ready[2];                             /* each has pressed READY (next battle / the duel) */
    int got_state;                            /* guest: the host's run has come */
    int host_menu;                            /* guest: the host is on the co-op menu (choosing) */
    int sent_menu;                            /* host: what the guest was last told about that */
    int state_after_result;                   /* guest: the run came after the fight's result */
    int await;                                /* guest: waiting for the host's answer (AW_*) */
    int side_pending;                         /* guest: our prize screen's result is on its way */
    int start_sent;                           /* guest: our start pick is on its way */
    int dirty;                                /* host: the run changed, send it */
    uint64_t now, fight_at;                   /* fight_at: the VS screen's end (0 none) */
    int result_due, res, down[2];             /* guest: the host's fight result */
    int closing;                              /* the session ended: RC_NET_CLOSE next tick */
    int hub;                                  /* the session runs on a hub link (multiplayer step 6): the link is
                                               * main.c's to keep, and leaving tells the partner ('Z') */
    int peer_x;                               /* ... and the partner left it ('Z' came) */
    char why[200];                            /* shown on the co-op menu after a session */
} N;

static int online(void) { return N.link != NULL; }
static int guest(void) { return N.link && N.local == 1; }
static void net_end(const char *why);
static void net_send(int type, const void *data, int n);
static void net_ready(int on);
static void net_hold(int n);
static void net_take(int n, int put);
static void net_sell(int n);
static void net_pick_start(int k);

/* A player as the screens name them: online their pilot name. */
static const char *who(int p) {
    static char t[2][32];
    if (online() && N.pilot[p][0]) SDL_snprintf(t[p], sizeof t[p], "%s", N.pilot[p]);
    else SDL_snprintf(t[p], sizeof t[p], "PLAYER %d", p + 1);
    return t[p];
}

static const char *const k_coop_file[3] = { "rogue-coop-run.toml", "rogue-coop-p1.toml", "rogue-coop-p2.toml" };

/* Keeps the run: the host's files (on one PC, or the host online, which
 * also sends it); the guest never writes its copy. */
static void coop_save(void) {
    if (!C.live || guest()) return;
    if (online()) N.dirty = 1;
    static char text[65536];
    char path[1200];
    size_t n = acr_gen1_coop_write(&C.run, text, sizeof text);
    file_path(k_coop_file[0], path, sizeof path);
    if (n < sizeof text) SDL_SaveFile(path, text, n);
    for (int p = 0; p < 2; ++p) {
        n = acr_gen1_save_write(&C.run.player[p].hangar, text, sizeof text);
        file_path(k_coop_file[1 + p], path, sizeof path);
        if (n < sizeof text) SDL_SaveFile(path, text, n);
    }
}

static int coop_load(void) {
    char path[1200];
    char *t[3];
    for (int i = 0; i < 3; ++i) { file_path(k_coop_file[i], path, sizeof path); t[i] = SDL_LoadFile(path, NULL); }
    int ok = t[0] && t[1] && t[2];
    static acr_gen1_coop c;
    SDL_zero(c);
    for (int p = 0; ok && p < 2; ++p) ok = acr_gen1_save_read(&c.player[p].hangar, t[1 + p]);
    ok = ok && acr_gen1_coop_read(&c, t[0]);
    /* The ladder has to name opponents this import has. */
    const acr_gen1_rogue_world w = world();
    for (int i = 1; ok && i < CSLOTS; ++i)
        for (int k = 0; k < c.players; ++k)
            if (c.pair[i][k].kind == ACR_GEN1_ROGUE_FOE && !acr_gen1_rogue_find(&w, c.pair[i][k].arena, c.pair[i][k].rank)) ok = 0;
    if (ok) C.run = c;
    for (int i = 0; i < 3; ++i) SDL_free(t[i]);
    return ok;
}

static int coop_stage(void) {
    for (int i = 0; i < R.nstages; ++i) if (stage_list_fight[R.stages[i]] == C.run.stage) return C.run.stage;
    return R.nstages ? stage_list_fight[R.stages[0]] : 27;
}

static int coop_rank(void) { return CSLOTS - C.run.wins; }

/* Where the run goes next: each destroyed partner's choice, then each
 * player's prize screen (player 1 first), then the hub, the duel or the
 * end. */
static void coop_next(void) {
    C.cur = 0;
    if (guest() && (!N.got_state || N.host_menu || N.await)) { C.screen = CS_WAIT; return; }
    if (C.bonus_prize) { C.screen = CS_BONUS_PRIZE; return; }
    if (C.run.over) { C.screen = CS_LOST; return; }
    if (C.run.cleared) { C.screen = CS_CLEARED; return; }
    /* Online each PC only shows its own player's screens (both at once). */
    for (int p = 0; p < 2; ++p)
        if (C.run.player[p].start_pending && (!online() || p == N.local)) { C.who = p; C.screen = CS_START; C.cur = 0; return; }
    for (int p = 0; p < 2; ++p)
        if (C.run.rejoin[p] && (!online() || p == N.local)) { C.who = p; C.screen = CS_REJOIN; return; }
    for (int p = 0; p < 2; ++p)
        if (acr_gen1_coop_prize_due(&C.run, p) && (!online() || p == N.local)) {
            C.prize_who = p;
            R.solo = R.run;
            R.run = C.run.player[p];
            R.borrow = &C.run.player[p];
            SDL_snprintf(R.whose, sizeof R.whose, "%s", who(p));
            /* the +P notice once a win, then PREPARATION on this player's side */
            R.notice_p = C.noticed[p] != C.run.wins ? 1 + R.run.income : 0;
            C.noticed[p] = C.run.wins;
            to_hub();
            return;
        }
    /* A bonus round is due: its pop-up once, then NEXT BATTLE is it. */
    if (acr_gen1_coop_bonus_due(&C.run) >= 0 && C.bonus_seen != C.run.wins + 1) { C.screen = CS_BONUS; return; }
    C.screen = C.run.duel_due ? CS_DUEL : CS_HUB;
}

static int coop_prepare_pair(void);

static void coop_prize_done(void) {
    const int ready = R.prep_ready;
    R.prep_ready = 0;
    if (guest()) {
        /* Our side goes to the host, which puts our spares in the shared storage. */
        static char text[16384];
        const size_t n = acr_gen1_coop_side_write(&C.run, 1, text, sizeof text);
        if (n < sizeof text) net_send('D', text, (int)n + 1);
        N.side_pending = 1;
        coop_next();
        if (ready) net_ready(1);
        return;
    }
    acr_gen1_coop_sync(&C.run, C.prize_who);
    coop_save();
    coop_next();
    if (!ready || C.screen != CS_HUB) return;
    if (online()) { net_ready(1); return; }
    /* One PC: both have pressed READY: straight to the fight. */
    for (int p = 0; p < 2; ++p) if (acr_gen1_rogue_check(&C.run.player[p], &R.cat)) return;
    if (R.nstages && acr_gen1_coop_ready(&C.run) && coop_prepare_pair()) C.screen = CS_VS;
}

/* PREPARATION from the co-op hub (player p's side). */
static void coop_open_prep(int p) {
    C.prize_who = p;
    R.solo = R.run;
    R.run = C.run.player[p];
    R.borrow = &C.run.player[p];
    SDL_snprintf(R.whose, sizeof R.whose, "%s", who(p));
    R.notice_p = 0;
    prep_open(0);
}

/* ---- the shared storage, for rogue_prep.inc (on the borrowed side) ---- */

static int coop_borrow_who(void) { return C.prize_who; }
static const char *coop_owner_name(int p) { return who(p); }
static void put_back(void) { if (R.borrow) *R.borrow = R.run; }
static void take_back(void) { if (R.borrow) R.run = *R.borrow; }

static int coop_store_n(void) { return C.run.stash_n; }

static void coop_store_item(int n, int *cat, int *idx, int *owner, int *locked) {
    const acr_gen1_coop_item *it = &C.run.stash[n];
    *cat = it->cat; *idx = it->index; *owner = it->owner;
    *locked = 0;
    for (int q = 0; q < C.run.players; ++q) if (q != coop_borrow_who() && C.run.hold[q] == n) *locked = 1;
}

static int coop_store_fit(int n, acr_gen1_rogue_offer *o) {
    const acr_gen1_rogue_world w = world();
    put_back();
    return acr_gen1_coop_equip_fit(&C.run, &w, coop_borrow_who(), n, o);
}

static int coop_store_equip(int n, int put) {
    const acr_gen1_rogue_world w = world();
    put_back();
    int ok;
    if (online()) { ok = 1; net_take(n, put); }
    else { ok = acr_gen1_coop_equip(&C.run, &w, coop_borrow_who(), n, put); if (ok) coop_save(); }
    take_back();
    return ok;
}

static int coop_store_sell(int n) {
    const acr_gen1_rogue_world w = world();
    put_back();
    int ok;
    if (online()) { ok = 1; net_sell(n); }
    else { ok = acr_gen1_coop_sell(&C.run, &w, coop_borrow_who(), n); if (ok) coop_save(); }
    take_back();
    return ok;
}

static void coop_store_hold(int n) {
    if (online()) net_hold(n);
    else acr_gen1_coop_hold(&C.run, coop_borrow_who(), n);
}

/* The borrowed side changed (a buy, a re-roll, the garage): into the run,
 * its spares into the storage; the guest sends its side to the host. */
static void coop_side_changed(void) {
    put_back();
    acr_gen1_coop_sync(&C.run, coop_borrow_who());
    take_back();
    if (guest()) {
        static char text[16384];
        const size_t n = acr_gen1_coop_side_write(&C.run, 1, text, sizeof text);
        if (n < sizeof text) net_send('D', text, (int)n + 1);
        return;
    }
    coop_save();
}

static void coop_open(void) {
    R.screen = RS_COOP;
    if (!online()) C.live = coop_load();
    C.screen = CS_MENU;
    C.cur = 0;
}

static void coop_new_arena(void) {
    const acr_gen1_rogue_world w = world();
    /* Player 1's names are the garage's; on one PC player 2 has none yet,
     * online the guest's NETWORK names. */
    const char *pilot[2] = { R.pilot, online() ? N.pilot[1] : "PLAYER 2" }, *ac[2] = { R.ac, online() ? N.ac[1] : "PARTNER" };
    static acr_gen1_coop c;
    if (!acr_gen1_coop_new(&c, &w, fresh_seed(), 2, pilot, ac)) { say("NO ARENA COULD BE MADE FROM THIS IMPORT."); return; }
    c.stage = (uint8_t)coop_stage();
    C.run = c;
    C.live = 1;
    coop_save();
    coop_next();
}

/* ---- the fights ---- */

static void coop_player_side(rogue_fight *g, int k, int p) {
    const acr_gen1_rogue *r = &C.run.player[p];
    for (int s = 0; s < SLOT_COUNT; ++s) g->parts[k][s] = r->hangar.fitted[s];
    memcpy(g->colours[k], r->hangar.colours, sizeof g->colours[k]);
    g->plus[k] = r->plus ? 9 : 0;
    SDL_snprintf(g->name[k], sizeof g->name[k], "%s / %s", r->hangar.ac_name, online() ? who(p) : r->hangar.pilot_name);
    if (k < 2) memcpy(g->boons[k], r->boons, sizeof g->boons[k]);   /* bonus round upgrades: every fight */
}

/* A bonus round (2026-12-15): the two against three arena opponents that
 * aren't on the ladder. */
static int coop_prepare_bonus(int k) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue_pick p[ACR_GEN1_COOP_PLAYERS + 1];
    if (!acr_gen1_coop_bonus_foes(&C.run, &w, k, p)) return 0;
    acr_gen1_rogue_foe f[3];
    for (int j = 0; j < 3; ++j) if (!acr_gen1_rogue_rung(&C.run.player[0], &w, &p[j], &f[j])) return 0;
    rogue_fight *g = &R.fight;
    SDL_zero(*g);
    g->humans = 2;
    g->fighters = 5;
    g->bonus = 1 + k;
    for (int q = 0; q < 2; ++q) coop_player_side(g, q, q);
    for (int j = 0; j < 3; ++j) {
        for (int s = 0; s < SLOT_COUNT; ++s) g->parts[2 + j][s] = f[j].parts[s];
        memcpy(g->colours[2 + j], f[j].colours, sizeof g->colours[2 + j]);
        g->plus[2 + j] = f[j].ai.rebel;
        g->pair_ai[j] = f[j].ai;
        name_of(&f[j], g->name[2 + j], sizeof g->name[2 + j]);
    }
    g->ai = f[0].ai;
    g->stage = coop_stage();
    g->online = online();
    g->net_local = N.local;
    g->net_delay = N.delay;
    return 1;
}

static int coop_prepare_pair(void) {
    const acr_gen1_rogue_world w = world();
    for (int p = 0; p < 2; ++p) if (C.run.player[p].start_pending) return 0;
    {
        const int bk = acr_gen1_coop_bonus_due(&C.run);
        if (bk >= 0) return coop_prepare_bonus(bk);
    }
    acr_gen1_rogue_foe f[2];
    if (!acr_gen1_coop_next_pair(&C.run)) return 0;
    for (int k = 0; k < 2; ++k) if (!acr_gen1_coop_rung(&C.run, &w, C.run.wins + 1, k, &f[k])) return 0;
    rogue_fight *g = &R.fight;
    SDL_zero(*g);
    g->humans = 2;
    g->fighters = 4;
    for (int p = 0; p < 2; ++p) coop_player_side(g, p, p);
    for (int k = 0; k < 2; ++k) {
        for (int s = 0; s < SLOT_COUNT; ++s) g->parts[2 + k][s] = f[k].parts[s];
        memcpy(g->colours[2 + k], f[k].colours, sizeof g->colours[2 + k]);
        g->plus[2 + k] = f[k].ai.rebel;
        g->pair_ai[k] = f[k].ai;
        name_of(&f[k], g->name[2 + k], sizeof g->name[2 + k]);
    }
    g->ai = f[0].ai;
    g->stage = coop_stage();
    g->online = online();
    g->net_local = N.local;
    g->net_delay = N.delay;
    return 1;
}

/* The final duel: player 1 against player 2 on the host's stage, as built. */
static void coop_prepare_duel(void) {
    rogue_fight *g = &R.fight;
    SDL_zero(*g);
    g->humans = 2;
    g->fighters = 2;
    for (int p = 0; p < 2; ++p) coop_player_side(g, p, p);
    g->stage = coop_stage();
    g->online = online();
    g->net_local = N.local;
    g->net_delay = N.delay;
}

void rogue_coop_fight_over(int result, int p1_down, int p2_down) {
    if (!C.live) return;
    R.screen = RS_COOP;
    C.cur = 0;
    C.last_draw = 0;
    N.fight_at = 0;
    if (result == 0) {                        /* abandoned (online): it doesn't count */
        net_end("THE FIGHT WAS ABANDONED (A PLAYER LEFT OR THE CONNECTION WAS LOST).\n"
                "IT DOESN'T COUNT. THE RUN IS SAVED ON THE HOST'S PC: HOST AND JOIN AGAIN TO GO ON.");
        C.screen = CS_MENU;
        return;
    }
    if (R.fight.bonus) {
        /* A bonus round: a win gives each player an upgrade that fits
         * their build (the host draws them; the guest's come with the run). */
        if (online() && !guest()) {
            const uint8_t e[3] = { (uint8_t)result, (uint8_t)p1_down, (uint8_t)p2_down };
            net_send('E', e, 3);
        }
        if (!guest()) {
            int got[ACR_GEN1_COOP_PLAYERS];
            acr_gen1_coop_bonus_over(&C.run, R.fight.bonus - 1, result == 1, R.traits, got);
            coop_save();
        } else N.await = N.state_after_result ? AW_NONE : AW_STATE;
        C.last_draw = result == 1;            /* (the pop-up: won or lost) */
        R.fight.bonus = 0;
        C.bonus_prize = 1;
        coop_next();
        return;
    }
    if (guest()) {
        /* The host's result (rogue_coop_net_result); its run follows (or came already). */
        C.last_down[0] = p1_down;
        C.last_down[1] = p2_down;
        C.last_draw = R.fight.fighters == 2 && result == 3;
        N.await = N.state_after_result ? AW_NONE : AW_STATE;
        if (R.fight.fighters == 4 && result == 1) C.screen = CS_RESULT;
        else coop_next();
        return;
    }
    if (online()) {                           /* tell the guest first; the run follows */
        const uint8_t e[3] = { (uint8_t)result, (uint8_t)p1_down, (uint8_t)p2_down };
        net_send('E', e, 3);
    }
    if (C.run.duel_due) {
        if (result == 1 || result == 2) acr_gen1_coop_duel(&C.run, result - 1);
        else C.last_draw = 1;                 /* a draw is fought again */
        coop_save();
        coop_next();
        return;
    }
    if (result == 1) {
        acr_gen1_coop_won(&C.run, (p1_down ? 1u : 0u) | (p2_down ? 2u : 0u));
        C.last_down[0] = p1_down;
        C.last_down[1] = p2_down;
        C.screen = CS_RESULT;
    } else {
        acr_gen1_coop_lost(&C.run);
        C.screen = CS_LOST;
    }
    coop_save();
}

/* ---- input ---- */

enum { CH_NEXT, CH_STASH, CH_STAGE, CH_QUIT, CH_COUNT,
       CH_PREP1, CH_PREP2, CH_LADDER };          /* 2026-12-02 hub rows (CH_STASH is gone: STORAGE is in PREPARATION) */

static int coop_hub_rows(int ids[6]) {
    int n = 0;
    ids[n++] = CH_NEXT;
    ids[n++] = CH_PREP1;
    if (!online()) ids[n++] = CH_PREP2;
    ids[n++] = CH_LADDER;
    ids[n++] = CH_STAGE;
    ids[n++] = CH_QUIT;
    return n;
}

static const char *coop_hub_name(int id) {
    switch (id) {
    case CH_NEXT:
        if (acr_gen1_coop_bonus_due(&C.run) >= 0)
            return online() ? (N.ready[N.local] ? "READY: BONUS (CANCEL)" : "READY: BONUS ROUND") : "BONUS ROUND";
        return online() ? (N.ready[N.local] ? "READY (CANCEL)" : "READY") : "NEXT BATTLE";
    case CH_PREP1: return online() ? "PREPARATION" : "PREPARATION P1";
    case CH_PREP2: return "PREPARATION P2";
    case CH_LADDER: return "LADDER";
    case CH_STAGE: return "STAGE";
    default: return online() ? "LEAVE" : "QUIT";
    }
}

static int coop_hub_index(int id) {
    int ids[6];
    const int n = coop_hub_rows(ids);
    for (int i = 0; i < n; ++i) if (ids[i] == id) return i;
    return 0;
}
enum { MI_ONLINE = 10, MI_LEAVE_NET };        /* co-op's own menu rows, after rogue.c's MI_* */

static int coop_menu_rows(int ids[5]) {
    int n = 0;
    if (C.live && !C.run.over && !C.run.cleared) ids[n++] = MI_CONTINUE;
    if (C.live && C.run.over) ids[n++] = MI_RETRY;
    ids[n++] = MI_NEW;
    if (online()) { ids[n++] = MI_LEAVE_NET; return n; }
    if (!g_partner_run) ids[n++] = MI_ONLINE;   /* (a run with the hub partner: they are here already) */
    ids[n++] = MI_BACK;
    return n;
}

static const char *coop_menu_name(int id) {
    if (id == MI_ONLINE) return "PLAY ONLINE (HOST OR JOIN)";
    if (id == MI_LEAVE_NET) return N.hub ? "LEAVE THE RUN (BACK TO THE HUBS)" : "LEAVE THE ONLINE SESSION";
    return k_menu_name[id];
}

/* Online: the host takes over player 2's side for whoever joined. */
static void coop_guest_names(void) {
    if (!online() || guest()) return;
    acr_gen1_hangar *h = &C.run.player[1].hangar;
    SDL_strlcpy(h->pilot_name, N.pilot[1], sizeof h->pilot_name);
    SDL_strlcpy(h->ac_name, N.ac[1], sizeof h->ac_name);
}

static const char *const k_leave_why = "YOU LEFT THE ONLINE SESSION. THE RUN IS SAVED ON THE HOST'S PC.";

static rogue_command coop_input(garage_action a) {
    const acr_gen1_rogue_world w = world();
    switch (C.screen) {
    case CS_MENU: {
        int ids[5];
        const int n = coop_menu_rows(ids);
        C.cur = step(C.cur, n, a);
        if (C.cur >= n) C.cur = 0;
        if (a == GA_CANCEL) {
            if (online()) { C.cur = n - 1; return RC_NONE; }
            N.why[0] = 0;
            R.screen = RS_MODE; R.cur = 1; return g_partner_run ? RC_LEAVE : RC_NONE;   /* (with the hub partner: back to the hubs) */
        }
        if (a != GA_OK) return RC_NONE;
        switch (ids[C.cur]) {
        case MI_CONTINUE: coop_guest_names(); coop_save(); coop_next(); break;
        case MI_RETRY: if (acr_gen1_coop_retry(&C.run, &w)) { coop_guest_names(); coop_save(); coop_next(); } break;
        case MI_NEW: coop_new_arena(); break;
        case MI_ONLINE: N.why[0] = 0; return RC_NETWORK;
        case MI_LEAVE_NET: net_end(k_leave_why); break;
        default: N.why[0] = 0; R.screen = RS_MODE; R.cur = 1; if (g_partner_run) return RC_LEAVE; break;
        }
        return RC_NONE;
    }
    case CS_WAIT:
        if (a == GA_CANCEL) net_end(k_leave_why);
        return RC_NONE;
    case CS_HUB: {
        int ids[6];
        const int n = coop_hub_rows(ids);
        C.cur = step(C.cur, n, a);
        if (C.cur >= n) C.cur = 0;
        if (a == GA_CANCEL) { C.cur = n - 1; return RC_NONE; }
        if (a != GA_OK) return RC_NONE;
        switch (ids[C.cur]) {
        case CH_NEXT:
            if (online()) {                   /* READY: the host starts the fight when both are */
                const int me = N.local;
                if (!N.ready[me] && acr_gen1_rogue_check(&C.run.player[me], &R.cat)) { say("YOUR AC CAN'T SORTIE AS IT IS."); break; }
                net_ready(!N.ready[me]);
                break;
            }
            for (int p = 0; p < 2; ++p)
                if (acr_gen1_rogue_check(&C.run.player[p], &R.cat)) {
                    say(p ? "PLAYER 2'S AC CAN'T SORTIE AS IT IS." : "PLAYER 1'S AC CAN'T SORTIE AS IT IS.");
                    return RC_NONE;
                }
            if (!R.nstages) { say("RE-IMPORT YOUR DISC: NO STAGES FOUND."); break; }
            if (!coop_prepare_pair()) { say("THE NEXT PAIR COULD NOT BE LOADED."); break; }
            C.screen = CS_VS;
            break;
        case CH_PREP1: case CH_PREP2:
            if (online() && N.ready[N.local]) net_ready(0);
            coop_open_prep(online() ? N.local : ids[C.cur] == CH_PREP2);
            break;
        case CH_LADDER: C.screen = CS_LADDER; break;
        case CH_STAGE:
            if (guest()) { say("THE HOST PICKS THE STAGE."); break; }
            C.screen = CS_STAGES;
            C.cur = 0;
            for (int i = 0; i < R.nstages; ++i) if (stage_list_fight[R.stages[i]] == coop_stage()) C.cur = i;
            break;
        default:
            if (online()) { net_end(k_leave_why); break; }
            coop_save(); C.screen = CS_MENU; C.cur = 0; R.screen = RS_MODE; R.cur = 1; return RC_LEAVE;
        }
        return RC_NONE;
    }
    case CS_LADDER:
        if (a == GA_OK || a == GA_CANCEL) { C.screen = CS_HUB; C.cur = coop_hub_index(CH_LADDER); } else R.snd = -2;
        return RC_NONE;
    case CS_START:
        if (a == GA_LEFT || a == GA_UP) C.cur = (C.cur + 2) % 3;
        else if (a == GA_RIGHT || a == GA_DOWN) C.cur = (C.cur + 1) % 3;
        else if (a == GA_OK) {
            if (guest()) { net_pick_start(C.cur); R.snd = SFX_UI_EQUIP; coop_next(); return RC_NONE; }
            if (acr_gen1_coop_pick_start(&C.run, &w, C.who, C.cur)) { R.snd = SFX_UI_EQUIP; coop_save(); coop_next(); }
            else say("THAT AC COULD NOT BE BUILT.");
        } else if (a == GA_CANCEL) { if (online()) net_end(k_leave_why); else { C.screen = CS_MENU; C.cur = 0; } }
        else R.snd = -2;
        return RC_NONE;
    case CS_STAGES:                           /* the host picks */
        C.cur = stage_step(C.cur, R.nstages, a);
        if (a == GA_PREV_TAB || a == GA_NEXT_TAB) {
            uint64_t s = SDL_GetTicksNS();
            C.cur = (int)acr_gen1_rogue_below(&s, (uint32_t)R.nstages);
            a = GA_OK;
        }
        if (a == GA_CANCEL) { C.screen = CS_HUB; C.cur = coop_hub_index(CH_STAGE); }
        if (a == GA_OK && R.nstages) {
            C.run.stage = (uint8_t)stage_list_fight[R.stages[C.cur]];
            coop_save();
            C.screen = CS_HUB; C.cur = coop_hub_index(CH_STAGE);
        }
        return RC_NONE;
    case CS_STASH: {
        if (online()) {                       /* your own AC only; the lock goes through the host */
            const int was = C.cur;
            C.cur = step(C.cur, C.run.stash_n + 1, a);
            if (C.cur != was) net_hold(C.cur < C.run.stash_n ? C.cur : -1);
            if (a == GA_CANCEL || (a == GA_OK && C.cur == C.run.stash_n)) {
                net_hold(-1);
                C.screen = CS_HUB; C.cur = CH_STASH;
                return RC_NONE;
            }
            if (a == GA_OK) {
                acr_gen1_rogue_offer o;
                if (C.run.hold[1 - N.local] == C.cur) { say("THE OTHER PLAYER IS ON THAT PART."); return RC_NONE; }
                if (!acr_gen1_coop_stash_fit(&C.run, &w, C.who, C.cur, &o)) { say("IT CAN'T BE EQUIPPED WITH THOSE PARTS."); return RC_NONE; }
                C.ask_n = 0;
                for (int k = 0; k < o.nput; ++k) C.ask_put[C.ask_n++] = k;
                C.ask_put[C.ask_n++] = -1;
                C.ask_cur = 0;
                C.screen = CS_STASH_ASK;
            }
            return RC_NONE;
        }
        if (a == GA_LEFT || a == GA_RIGHT) {  /* whose AC it goes on */
            acr_gen1_coop_hold(&C.run, C.who, -1);
            C.who = !C.who;
            if (C.cur < C.run.stash_n && !acr_gen1_coop_hold(&C.run, C.who, C.cur)) say("THE OTHER PLAYER IS ON THAT PART.");
            return RC_NONE;
        }
        const int was = C.cur;
        C.cur = step(C.cur, C.run.stash_n + 1, a);
        if (C.cur != was) {
            acr_gen1_coop_hold(&C.run, C.who, -1);
            if (C.cur < C.run.stash_n && !acr_gen1_coop_hold(&C.run, C.who, C.cur)) say("THE OTHER PLAYER IS ON THAT PART.");
        }
        if (a == GA_CANCEL || (a == GA_OK && C.cur == C.run.stash_n)) {
            acr_gen1_coop_hold(&C.run, 0, -1);
            acr_gen1_coop_hold(&C.run, 1, -1);
            C.screen = CS_HUB; C.cur = CH_STASH;
            return RC_NONE;
        }
        if (a == GA_OK) {
            acr_gen1_rogue_offer o;
            if (!acr_gen1_coop_stash_fit(&C.run, &w, C.who, C.cur, &o)) { say("IT CAN'T BE EQUIPPED WITH THOSE PARTS."); return RC_NONE; }
            C.ask_n = 0;
            for (int k = 0; k < o.nput; ++k) C.ask_put[C.ask_n++] = k;
            C.ask_put[C.ask_n++] = -1;
            C.ask_cur = 0;
            C.screen = CS_STASH_ASK;
        }
        return RC_NONE;
    }
    case CS_STASH_ASK:
        C.ask_cur = step(C.ask_cur, C.ask_n, a);
        if (a == GA_CANCEL || (a == GA_OK && C.ask_put[C.ask_cur] < 0)) { C.screen = CS_STASH; return RC_NONE; }
        if (a == GA_OK && online()) {
            net_take(C.cur, C.ask_put[C.ask_cur]);
            if (!C.run.stash_n) { C.screen = CS_HUB; C.cur = CH_STASH; return RC_NONE; }
            C.screen = CS_STASH;
            if (C.cur >= C.run.stash_n) C.cur = C.run.stash_n - 1;
            /* Back on the list: quietly, so "EQUIPPED." stays up. */
            net_hold(C.run.hold[1 - N.local] == C.cur ? -1 : C.cur);
            return RC_NONE;
        }
        if (a == GA_OK) {
            if (acr_gen1_coop_stash_take(&C.run, &w, C.who, C.cur, C.ask_put[C.ask_cur])) {
                say("EQUIPPED.");
                R.snd = SFX_UI_EQUIP;
                coop_save();
            }
            if (!C.run.stash_n) { C.screen = CS_HUB; C.cur = CH_STASH; return RC_NONE; }
            C.screen = CS_STASH;
            if (C.cur >= C.run.stash_n) C.cur = C.run.stash_n - 1;
            acr_gen1_coop_hold(&C.run, C.who, C.cur);
        }
        return RC_NONE;
    case CS_VS:
        if (online()) return RC_NONE;         /* online the fight starts by itself */
        if (a == GA_CANCEL) { C.screen = CS_HUB; C.cur = CH_NEXT; return RC_NONE; }
        if (a == GA_OK) return RC_FIGHT;
        R.snd = -2;
        return RC_NONE;
    case CS_BONUS:
        if (a != GA_OK && a != GA_CANCEL) { R.snd = -2; return RC_NONE; }
        C.bonus_seen = C.run.wins + 1;
        coop_next();
        return RC_NONE;
    case CS_BONUS_PRIZE:
        if (a != GA_OK && a != GA_CANCEL) { R.snd = -2; return RC_NONE; }
        if (guest() && N.await) { R.snd = -2; return RC_NONE; }   /* the host's run (the upgrades) is on its way */
        C.bonus_prize = 0;
        coop_next();
        return RC_NONE;
    case CS_RESULT:
        if (a != GA_OK && a != GA_CANCEL) { R.snd = -2; return RC_NONE; }
        if (guest() && N.await) { R.snd = -2; return RC_NONE; }   /* the host's run is on its way */
        coop_next();
        return RC_NONE;
    case CS_REJOIN: {
        /* three cards: KEEP YOUR AC (all your P), NEW AC A, NEW AC B (free) */
        if (a == GA_LEFT || a == GA_UP) C.cur = (C.cur + 2) % 3;
        else if (a == GA_RIGHT || a == GA_DOWN) C.cur = (C.cur + 1) % 3;
        if (a != GA_OK) return RC_NONE;
        static const uint8_t k_choice[3] = { ACR_GEN1_COOP_KEEP, ACR_GEN1_COOP_NEW_A, ACR_GEN1_COOP_NEW_B };
        const uint8_t choice = k_choice[C.cur < 3 ? C.cur : 0];
        if (guest()) {                        /* the host applies it and sends the run */
            net_send('J', &choice, 1);
            N.await = AW_REJOIN;
            C.screen = CS_WAIT;
            return RC_NONE;
        }
        if (acr_gen1_coop_rejoin(&C.run, &w, C.who, choice)) {
            say(C.cur == 0 ? "YOUR AC IS BACK." : "A NEW AC IS READY.");
            coop_save();
            coop_next();
        } else say("NO NEW AC COULD BE MADE.");
        return RC_NONE;
    }
    case CS_DUEL:
        if (online()) {                       /* READY from both starts it */
            if (a == GA_OK) net_ready(!N.ready[N.local]);
            if (a == GA_CANCEL && N.ready[N.local]) net_ready(0);
            return RC_NONE;
        }
        if (a == GA_CANCEL) { coop_save(); C.screen = CS_MENU; C.cur = 0; return RC_NONE; }
        if (a != GA_OK) { R.snd = -2; return RC_NONE; }
        coop_prepare_duel();
        return RC_FIGHT;
    case CS_LOST:
        if (guest()) {                        /* the host chooses */
            if (a == GA_OK || a == GA_CANCEL) net_end(k_leave_why);
            return RC_NONE;
        }
        C.cur = step(C.cur, 3, a);
        if (a != GA_OK) return RC_NONE;
        if (C.cur == 0) { if (acr_gen1_coop_retry(&C.run, &w)) { coop_save(); coop_next(); } }
        else if (C.cur == 1) coop_new_arena();
        else if (online()) net_end(k_leave_why);
        else { C.screen = CS_MENU; C.cur = 0; R.screen = RS_MODE; R.cur = 1; return RC_LEAVE; }
        return RC_NONE;
    case CS_CLEARED:
        if (guest()) {
            if (a == GA_OK || a == GA_CANCEL) net_end(k_leave_why);
            return RC_NONE;
        }
        C.cur = step(C.cur, 2, a);
        if (a != GA_OK) return RC_NONE;
        if (C.cur == 0) coop_new_arena();
        else if (online()) net_end(k_leave_why);
        else { C.screen = CS_MENU; C.cur = 0; R.screen = RS_MODE; R.cur = 1; return RC_LEAVE; }
        return RC_NONE;
    }
    return RC_NONE;
}

/* ---- drawing ---- */

static void coop_header(float hud_w, const char *title) {
    char line[96] = "";
    if (C.live) SDL_snprintf(line, sizeof line, "%ld P / %ld P", (long)C.run.player[0].hangar.credits,
                             (long)C.run.player[1].hangar.credits);
    char page[96];
    SDL_snprintf(page, sizeof page, "%s", title && title[0] ? title : "CO-OP");
    crt_title(hud_w, page, line);
}

static void coop_foe_name(int rung, int k, char *out, size_t size) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue_foe f;
    out[0] = 0;
    if (!acr_gen1_coop_rung(&C.run, &w, rung, k, &f)) return;
    SDL_snprintf(out, size, "%s%s", f.ac[0] ? f.ac : f.pilot, C.run.pair[rung][k].kind == ACR_GEN1_ROGUE_GHOST ? "*" : "");
}

/* One player's card on the hub: AC, P, upgrades. */
static void coop_card(float x, float y, int p) {
    char line[96];
    const acr_gen1_rogue *r = &C.run.player[p];
    SDL_snprintf(line, sizeof line, "%s  %s", who(p), r->hangar.ac_name);
    acr_hud_text(x, y, line, p ? 235 : 120, p ? 90 : 170, p ? 80 : 235);
    SDL_snprintf(line, sizeof line, "%ld P   %s%s%s", (long)r->hangar.credits, r->plus ? "HUMAN PLUS  " : "",
                 r->opts ? "ALL OPTIONS  " : "", r->income ? "+P PER WIN" : "");
    acr_hud_text(x + 16, y + 14, line, WHITE);
    const uint8_t hand = r->hangar.fitted[ACR_GEN1_SLOT_HAND];
    SDL_snprintf(line, sizeof line, "%-12s %-12s %-12s", pname(ACR_GEN1_CAT_ARMS, r->hangar.fitted[ACR_GEN1_SLOT_ARMS]),
                 hand == ACR_GEN1_NO_PART ? "" : pname(ACR_GEN1_CAT_HAND, hand),
                 pname(ACR_GEN1_CAT_LEGS, r->hangar.fitted[ACR_GEN1_SLOT_LEGS]));
    acr_hud_text(x + 16, y + 28, line, DIM);
}

static void coop_draw(float hud_w, int elapsed_ms) {
    (void)elapsed_ms;
    char line[128], title[96];
    const crt_geo geo = crt_get(hud_w);
    const float lx = geo.cx + 8, cw = geo.cw - 16;
    g_coop_hint = NULL;                       /* rogue_draw puts the CRT around it (user, 2026-12-02) */
    switch (C.screen) {
    case CS_MENU: {
        coop_header(hud_w, "CO-OP");
        panel(lx, 40, cw, 300);
        acr_hud_text(lx + 16, 56, "TWO PLAYERS, ONE LADDER: 19 PAIRS, 2 AGAINST 2. NO TIME LIMIT.", WHITE);
        acr_hud_text(lx + 16, 72, "EACH WIN: +1 P EACH, THEN PREPARATION. BOTH DOWN ENDS THE RUN.", DIM);
        int ids[5];
        const int n = coop_menu_rows(ids);
        if (C.cur >= n) C.cur = 0;
        for (int i = 0; i < n; ++i) row(lx + 24, 104 + i * 20.0f, 260, coop_menu_name(ids[i]), i == C.cur, 0);
        if (C.live) {
            const char *state = C.run.cleared ? "CLEARED" : C.run.over ? "LOST" : C.run.duel_due ? "FINAL DUEL" : "IN PROGRESS";
            SDL_snprintf(line, sizeof line, "LAST RUN: %s  RANK %d  BEST %d  ATTEMPT %d  GHOSTS %d", state, coop_rank(),
                         CSLOTS - C.run.best, C.run.attempt + 1, C.run.ghosts / 2);
            acr_hud_text(lx + 16, 230, line, WHITE);
            SDL_snprintf(line, sizeof line, "SEED %016llX", (unsigned long long)C.run.seed);
            acr_hud_text(lx + 16, 246, line, DIM);
        }
        if (online()) {
            SDL_snprintf(line, sizeof line, "ONLINE WITH %s. YOU HOST: THE RUN IS YOURS, YOU CHOOSE HERE.", who(1));
            acr_hud_text(lx + 16, 280, line, GOOD);
        } else {
            acr_hud_text(lx + 16, 264, "THIS PC: PLAYER 1 KEYBOARD / CONTROLLER 1, PLAYER 2 CONTROLLER 2.", DIM);
            acr_hud_text(lx + 16, 280, "ONLINE: THE HOST'S RUN IS PLAYED; THE OTHER PC JOINS AS PLAYER 2.", DIM);
        }
        if (N.why[0]) {
            const char *nl = SDL_strchr(N.why, '\n');
            SDL_snprintf(line, sizeof line, "%.*s", nl ? (int)(nl - N.why) : (int)SDL_strlen(N.why), N.why);
            acr_hud_text(lx + 16, 346, line, BAD);
            if (nl) acr_hud_text(lx + 16, 360, nl + 1, BAD);
        }
        acr_hud_text(lx + 16, 320, "UP / DOWN  CHOOSE    ENTER / A  OK    ESC / B  BACK", DIM);
        break;
    }
    case CS_VS: {
        const rogue_fight *g = &R.fight;
        SDL_snprintf(title, sizeof title, "RANK %d  ON %s", coop_rank() - 1, stage_name(g->stage));
        coop_header(hud_w, title);
        panel(lx, 60, cw, 280);
        if (g->fighters == 5) text_mid(hud_w * 0.5f, 80, "BONUS ROUND: 2 AGAINST 3", 16, AMBER);
        else text_mid(hud_w * 0.5f, 80, "2 AGAINST 2", 16, HILITE);
        const float cx[2] = { lx + cw * 0.25f, lx + cw * 0.75f };
        text_mid(cx[0], 130, "YOU TWO", 10, WHITE);
        text_mid(cx[1], 130, g->fighters == 5 ? "THE THREE" : "THE PAIR", 10, WHITE);
        text_mid(hud_w * 0.5f, 170, "VS", 24, HILITE);
        for (int k = 0; k < 2; ++k) text_mid(cx[0], 160 + k * 24.0f, g->name[k], 8, k ? 235 : 120, k ? 90 : 170, k ? 80 : 235);
        for (int k = 0; k < (g->fighters == 5 ? 3 : 2); ++k) text_mid(cx[1], 160 + k * 24.0f, g->name[2 + k], 8, WHITE);
        text_mid(hud_w * 0.5f, 240, "NO TIME LIMIT. FRIENDLY FIRE IS ON; LOCK-ON NEVER PICKS YOUR PARTNER.", 8, DIM);
        text_mid(hud_w * 0.5f, 256, "DESTROYED? YOUR VIEW FOLLOWS YOUR PARTNER UNTIL THE FIGHT ENDS.", 8, DIM);
        if (online()) {
            const int left = N.fight_at > N.now ? (int)((N.fight_at - N.now + 999) / 1000) : 0;
            SDL_snprintf(line, sizeof line, "ONLINE: THE FIGHT STARTS IN %d", left);
            text_mid(hud_w * 0.5f, 310, line, 8, HILITE);
        } else text_mid(hud_w * 0.5f, 310, "ENTER / A  FIGHT    ESC / B  BACK", 8, DIM);
        break;
    }
    case CS_WAIT: {
        coop_header(hud_w, "ROGUE ARENA CO-OP  ONLINE");
        panel(lx, 120, cw, 160);
        const char *what = N.host_menu ? "THE HOST IS CHOOSING: CONTINUE, RETRY OR NEW ARENA."
                         : !N.got_state ? "CONNECTED. WAITING FOR THE HOST'S RUN..."
                         : N.await == AW_REJOIN ? "YOUR CHOICE IS WITH THE HOST..."
                         : "WAITING FOR THE HOST...";
        text_mid(hud_w * 0.5f, 160, what, 10, WHITE);
        SDL_snprintf(line, sizeof line, "YOU ARE PLAYER 2 (%s). THE HOST (%s) KEEPS THE RUN.", who(1), who(0));
        text_mid(hud_w * 0.5f, 200, line, 8, DIM);
        text_mid(hud_w * 0.5f, 250, "ESC / B  LEAVE", 8, DIM);
        break;
    }
    case CS_HUB: case CS_STAGES: case CS_LADDER: case CS_STASH: case CS_STASH_ASK: {
        SDL_snprintf(title, sizeof title, "RANK %d", coop_rank());
        if (C.screen != CS_LADDER) SDL_snprintf(title, sizeof title, "CO-OP RANK %d", coop_rank());
        coop_header(hud_w, C.screen == CS_LADDER ? "CO-OP LADDER" : title);
        box l, c, rr;
        three(hud_w, &l, &c, &rr);
        const float hh = (l.h - 6) * 0.5f;
        for (int p = 0; p < 2; ++p) {           /* left: both players */
            const acr_gen1_rogue *r = &C.run.player[p];
            box b = { l.x, l.y + p * (hh + 6), l.w, hh };
            SDL_snprintf(line, sizeof line, "%ld P", (long)r->hangar.credits);
            ac_block(b, who(p), line, r->hangar.fitted, (const uint8_t (*)[3])r->hangar.colours, 0, r->plus, r->opts, r->income, 84);
        }
        for (int k = 0; k < 2; ++k) {           /* right: the pair */
            box b = { rr.x, rr.y + k * (hh + 6), rr.w, hh };
            const acr_gen1_rogue_world w = world();
            acr_gen1_rogue_foe f;
            if (C.run.wins + 1 < CSLOTS && acr_gen1_coop_rung(&C.run, &w, C.run.wins + 1, k, &f))
                foe_block(b, k ? "ENEMY 2" : "ENEMY 1", &f, 70, C.run.pair[C.run.wins + 1][k].kind == ACR_GEN1_ROGUE_GHOST);
            else pane(b, "ENEMY", NULL);
        }
        if (C.screen == CS_LADDER) {            /* centre: the ladder of pairs */
            pane(c, "LADDER", "PAIRS");
            const float rh = (c.h - 30) / (float)CSLOTS;
            char a[24], b2[24];
            for (int i = CSLOTS - 1; i >= 0; --i) {
                const float y = c.y + 26 + (CSLOTS - 1 - i) * rh;
                if (i == C.run.wins) SDL_snprintf(line, sizeof line, "%2d YOU TWO", CSLOTS - i);
                else if (i == 0) SDL_snprintf(line, sizeof line, "%2d -", CSLOTS - i);
                else {
                    coop_foe_name(i, 0, a, sizeof a);
                    coop_foe_name(i, 1, b2, sizeof b2);
                    SDL_snprintf(line, sizeof line, "%2d %.8s+%.8s", CSLOTS - i, a, b2);
                }
                if (i == C.run.wins) { crt_focus(c.x + 4, y - 2, c.w - 8, rh); text_at(c.x + 8, y, line, T_SMALL, HILITE); }
                else if (i < C.run.wins) text_at(c.x + 8, y, line, T_SMALL, DIM);
                else if (i == C.run.wins + 1) text_at(c.x + 8, y, line, T_SMALL, BAD);
                else text_at(c.x + 8, y, line, T_SMALL, WHITE);
            }
            g_coop_hint = "A / B  BACK";
            break;
        }
        SDL_snprintf(line, sizeof line, "PAIR %d", coop_rank());
        pane(c, "MENU", line);
        int ids[6];
        const int n = coop_hub_rows(ids);
        for (int i = 0; i < n; ++i) {
            const char *note = ids[i] == CH_STAGE ? stage_note(coop_stage()) : NULL;
            prow(c, c.y + 32 + i * 24.0f, coop_hub_name(ids[i]), note, C.screen == CS_HUB && i == C.cur, C.screen != CS_HUB, 0);
        }
        float y = c.y + 32 + n * 24.0f + 10;
        acr_hud_rect(c.x + 6, y - 6, c.w - 12, 1, 0x3a, 0x47, 0x4c, 255, 1);
        SDL_snprintf(line, sizeof line, "WINS %d  BEST %d", C.run.wins, CSLOTS - C.run.best);
        text_at(c.x + 10, y, line, T_SMALL, WHITE); y += 14;
        SDL_snprintf(line, sizeof line, "STORAGE %d (SHARED)", C.run.stash_n);
        text_at(c.x + 10, y, line, T_SMALL, DIM); y += 14;
        if (online()) {
            const int o = 1 - N.local;
            const char *them = C.run.player[o].start_pending ? "PICKING AN AC" : C.run.rejoin[o] ? "CHOOSING AN AC"
                             : acr_gen1_coop_prize_due(&C.run, o) ? "IN PREPARATION" : N.ready[o] ? "READY" : "IN THE HUB";
            SDL_snprintf(line, sizeof line, "%.10s: %s", who(o), them);
            text_at(c.x + 10, y, line, T_SMALL, N.ready[o] ? 0x8c : 0xe4, N.ready[o] ? 0xe0 : 0xe0, N.ready[o] ? 0x9a : 0xd4); y += 14;
            if (N.ready[N.local]) text_at(c.x + 10, y, "YOU ARE READY", T_SMALL, HILITE);
        }
        if (C.screen == CS_STAGES) {
            stage_popup(c, "STAGE (THE HOST PICKS)", C.cur);
        }
        g_coop_hint = C.screen == CS_STAGES ? "LEFT/RIGHT  CHOOSE   L1  RANDOM   A  OK   B  BACK" : "UP/DOWN  CHOOSE   A  OK   B  QUIT";
        break;
    }
    case CS_START: {
        SDL_snprintf(title, sizeof title, "P%d NEW AC", C.who + 1);
        coop_header(hud_w, title);
        uint8_t ch[3][SLOT_COUNT];
        const acr_gen1_rogue_world w = world();
        acr_gen1_rogue_start_choices(&w, C.run.player[C.who].start_seed, ch);
        const char *mark[3] = { NULL, NULL, NULL };
        if (!online()) mark[C.cur] = C.who ? "P2" : "P1";
        start_draw(hud_w, (const uint8_t (*)[SLOT_COUNT])ch, C.cur, mark, (const uint8_t (*)[3])C.run.player[C.who].hangar.colours);
        g_coop_hint = "LEFT/RIGHT  CHOOSE   A  TAKE THIS AC (SAME 3 FOR BOTH)";
        break;
    }
    case CS_BONUS: case CS_BONUS_PRIZE: {
        coop_header(hud_w, "BONUS ROUND");
        panel(lx, 120, cw, 200);
        if (C.screen == CS_BONUS) {
            const int k = acr_gen1_coop_bonus_due(&C.run);
            text_mid(hud_w * 0.5f, 140, "BONUS ROUND", 24, AMBER);
            text_mid(hud_w * 0.5f, 186, "YOU TWO AGAINST THREE RIVALS AT ONCE. LOSING COSTS NOTHING.", 8, WHITE);
            text_mid(hud_w * 0.5f, 202, k >= 0 && acr_gen1_rogue_bonus_tier(k) ? "WIN: A STRONG UPGRADE EACH FOR THIS RUN."
                                                                             : "WIN: AN UPGRADE EACH FOR THIS RUN.", 8, HILITE);
            text_mid(hud_w * 0.5f, 218, "EACH FITS ITS AC AND STACKS. IT IS THE HUB'S NEXT BATTLE NOW.", 8, DIM);
            acr_hud_text(lx + 30, 290, "ENTER / A  OK", DIM);
        } else {
            if (C.last_draw) text_mid(hud_w * 0.5f, 140, "BONUS ROUND WON", 20, AMBER);
            else text_mid(hud_w * 0.5f, 140, "BONUS ROUND LOST", 20, WHITE);
            const int waiting = guest() && N.await;
            for (int p = 0; p < 2; ++p) {
                const int b = C.run.player[p].boon_last;
                if (!C.last_draw) SDL_snprintf(line, sizeof line, "%s: NOTHING LOST.", who(p));
                else if (waiting) SDL_snprintf(line, sizeof line, "%s: ...", who(p));
                else if (b >= 0) SDL_snprintf(line, sizeof line, "%s: %s  (%s)", who(p), acr_gen1_boon_name(b), acr_gen1_boon_about(b));
                else SDL_snprintf(line, sizeof line, "%s: NO UPGRADE FITS THAT AC.", who(p));
                acr_hud_text(lx + 30, 196 + p * 18.0f, line, p ? 235 : 120, p ? 90 : 170, p ? 80 : 235);
            }
            acr_hud_text(lx + 30, 290, waiting ? "WAITING FOR THE HOST..." : "ENTER / A  GO ON", DIM);
        }
        break;
    }
    case CS_RESULT: {
        SDL_snprintf(title, sizeof title, "WIN > RANK %d", coop_rank());
        coop_header(hud_w, title);
        panel(lx, 120, cw, 200);
        text_mid(hud_w * 0.5f, 140, "YOU WIN", 24, HILITE);
        acr_hud_text(lx + 30, 190, online() ? "+1 P EACH. THEN PREPARATION FOR BOTH AT ONCE: READY WHEN DONE."
                                            : "+1 P EACH. THEN PREPARATION: PLAYER 1, THEN PLAYER 2.", WHITE);
        for (int p = 0; p < 2; ++p)
            if (C.last_down[p]) {
                SDL_snprintf(line, sizeof line, "%s WAS DESTROYED: KEEP THE AC, OR PICK A NEW ONE.", who(p));
                acr_hud_text(lx + 30, 210 + p * 16.0f, line, BAD);
            }
        acr_hud_text(lx + 30, 290, guest() && N.await ? "WAITING FOR THE HOST..." : "ENTER / A  GO ON", DIM);
        break;
    }
    case CS_REJOIN: {
        SDL_snprintf(title, sizeof title, "P%d REJOINS", C.who + 1);
        coop_header(hud_w, title);
        /* three cards: your old AC (all your P), or one of two new ACs (free) */
        const acr_gen1_rogue *r = &C.run.player[C.who];
        uint8_t ch[3][SLOT_COUNT], nw[2][SLOT_COUNT];
        const acr_gen1_rogue_world w = world();
        acr_gen1_coop_rejoin_choices(&C.run, &w, C.who, nw);
        SDL_memcpy(ch[0], r->hangar.fitted, SLOT_COUNT);
        SDL_memcpy(ch[1], nw[0], SLOT_COUNT);
        SDL_memcpy(ch[2], nw[1], SLOT_COUNT);
        char keep[24];
        SDL_snprintf(keep, sizeof keep, "KEEP: -%ld P", (long)r->hangar.credits);
        const char *mark[3] = { keep, "NEW: FREE", "NEW: FREE" };
        start_draw(hud_w, (const uint8_t (*)[SLOT_COUNT])ch, C.cur, mark, (const uint8_t (*)[3])r->hangar.colours);
        g_coop_hint = "LEFT/RIGHT  CHOOSE   A  OK   KEEP COSTS ALL YOUR P";
        break;
    }
    case CS_DUEL: {
        coop_header(hud_w, "FINAL DUEL");
        panel(lx, 100, cw, 220);
        text_mid(hud_w * 0.5f, 120, "RANK 1'S PAIR IS DOWN.", 12, HILITE);
        SDL_snprintf(line, sizeof line, "NOW %s AGAINST %s ON %s, AS YOU ARE BUILT.", who(0), who(1), stage_name(coop_stage()));
        acr_hud_text(lx + 30, 160, line, WHITE);
        acr_hud_text(lx + 30, 176, "THE WINNER TAKES RANK 1, THE LOSER RANK 2. NO TIME LIMIT.", WHITE);
        if (C.last_draw) acr_hud_text(lx + 30, 200, "A DRAW: FIGHT AGAIN.", BAD);
        coop_card(lx + 30, 220, 0);
        coop_card(hud_w * 0.5f, 220, 1);
        if (online()) {
            const int o = 1 - N.local;
            SDL_snprintf(line, sizeof line, "%s%s", N.ready[N.local] ? "YOU ARE READY.  " : "ENTER / A  READY    ",
                         N.ready[o] ? "YOUR RIVAL IS READY." : "WAITING FOR YOUR RIVAL.");
            if (N.ready[N.local]) acr_hud_text(lx + 30, 300, line, HILITE);
            else acr_hud_text(lx + 30, 300, line, DIM);
        } else acr_hud_text(lx + 30, 300, "ENTER / A  FIGHT    ESC / B  LATER", DIM);
        break;
    }
    case CS_LOST: {
        coop_header(hud_w, "DEFEATED");
        panel(lx, 120, cw, 200);
        SDL_snprintf(line, sizeof line, "BOTH ACS DOWN AT RANK %d.  BEST RANK %d.", coop_rank(), CSLOTS - C.run.best);
        acr_hud_text(lx + 30, 140, line, WHITE);
        if (C.run.wins) {
            SDL_snprintf(line, sizeof line, "RETRY: YOUR TWO ACS STAY BEHIND AS A GHOST PAIR AT RANK %d.", coop_rank());
            acr_hud_text(lx + 30, 156, line, DIM);
        }
        static const char *const k_lost[3] = { "RETRY ARENA", "NEW ARENA", "QUIT" };
        if (guest()) acr_hud_text(lx + 40, 190, "THE HOST CHOOSES: RETRY OR NEW ARENA.   A / B  LEAVE", WHITE);
        else for (int i = 0; i < 3; ++i) row(lx + 40, 190 + i * 22.0f, 260, i == 2 && online() ? "LEAVE" : k_lost[i], i == C.cur, 0);
        acr_hud_text(lx + 30, 280, "RETRY: THE SAME 19 PAIRS, NEW RANDOM ACS AT 0 P, THE STASH EMPTIED.", DIM);
        break;
    }
    case CS_CLEARED: {
        coop_header(hud_w, "ROGUE ARENA CO-OP CLEARED");
        panel(lx, 100, cw, 220);
        const int win = C.run.duel_winner;
        SDL_snprintf(line, sizeof line, "RANK 1  %s  %s", who(win), C.run.player[win].hangar.ac_name);
        text_mid(hud_w * 0.5f, 124, line, 14, HILITE);
        SDL_snprintf(line, sizeof line, "RANK 2  %s  %s", who(1 - win), C.run.player[1 - win].hangar.ac_name);
        text_mid(hud_w * 0.5f, 150, line, 10, WHITE);
        SDL_snprintf(line, sizeof line, "ATTEMPTS %d   GHOST PAIRS %d   SEED %016llX", C.run.attempt + 1, C.run.ghosts / 2,
                     (unsigned long long)C.run.seed);
        acr_hud_text(lx + 30, 180, line, DIM);
        static const char *const k_done[2] = { "NEW ARENA", "BACK TO THE GARAGE" };
        if (guest()) acr_hud_text(lx + 40, 220, "THE HOST CHOOSES WHAT'S NEXT.   A / B  LEAVE", WHITE);
        else for (int i = 0; i < 2; ++i) row(lx + 40, 220 + i * 22.0f, 260, i == 1 && online() ? "LEAVE" : k_done[i], i == C.cur, 0);
        break;
    }
    }
}

#include "rogue_coop_net.inc"
