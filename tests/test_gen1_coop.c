/* Rogue Arena co-op rules. Made-up parts, prices and opponents only (no
 * game data in the repo; gen1_rogue_fixture.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_coop.h"
#include "acr_gen1_boon.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

#include "gen1_rogue_fixture.h"

#define SLOTS ACR_GEN1_COOP_RUNGS

static const char *k_pilot[2] = { "RAVEN", "HAWK" }, *k_ac[2] = { "FIRST", "SECOND" };

static acr_gen1_coop g_c;   /* large: off the stack */

static void test_pairs(void) {
    const acr_gen1_rogue_world w = world();
    for (uint64_t seed = 1; seed < 200; ++seed) {
        acr_gen1_rogue_pick l[SLOTS][4];
        EXPECT(acr_gen1_rogue_lineup_pairs(&w, seed, 2, &l[0][0]) == SLOTS);
        EXPECT(l[0][0].kind == ACR_GEN1_ROGUE_PLAYER && l[0][1].kind == ACR_GEN1_ROGUE_PLAYER);
        for (int i = 1; i < SLOTS; ++i)
            for (int k = 0; k < 2; ++k) {
                const acr_gen1_rogue_foe *f = acr_gen1_rogue_find(&w, l[i][k].arena, l[i][k].rank);
                EXPECT(l[i][k].kind == ACR_GEN1_ROGUE_FOE && f != NULL);
                if (!f) continue;
                EXPECT(!(f->arena == 0 && f->rank == 1));       /* Nine-Ball sits out */
                const int rank = SLOTS - i;
                if (rank > 10) EXPECT(!f->karasawa);             /* counted in pairs */
                if (rank > 8) EXPECT(f->ai.rebel == 0);
                /* 38 different opponents. */
                for (int j = 1; j <= i; ++j)
                    for (int m = 0; m < 2; ++m)
                        if (j < i || m < k)
                            EXPECT(!(l[j][m].arena == l[i][k].arena && l[j][m].rank == l[i][k].rank));
            }
    }
    acr_gen1_rogue_pick a[SLOTS][4], b[SLOTS][4];
    acr_gen1_rogue_lineup_pairs(&w, 42, 2, &a[0][0]);
    acr_gen1_rogue_lineup_pairs(&w, 42, 2, &b[0][0]);
    EXPECT(!memcmp(a, b, sizeof a));
    /* The pairs run easiest to hardest on the curve: the bottom pair's
     * average score is below the top pair's. */
    const int lo = acr_gen1_rogue_score(acr_gen1_rogue_find(&w, a[1][0].arena, a[1][0].rank)) +
                   acr_gen1_rogue_score(acr_gen1_rogue_find(&w, a[1][1].arena, a[1][1].rank));
    const int hi = acr_gen1_rogue_score(acr_gen1_rogue_find(&w, a[SLOTS - 1][0].arena, a[SLOTS - 1][0].rank)) +
                   acr_gen1_rogue_score(acr_gen1_rogue_find(&w, a[SLOTS - 1][1].arena, a[SLOTS - 1][1].rank));
    EXPECT(lo < hi);
}

static void test_new(void) {
    const acr_gen1_rogue_world w = world();
    for (uint64_t seed = 1; seed < 60; ++seed) {
        EXPECT(acr_gen1_coop_new(&g_c, &w, seed, 2, k_pilot, k_ac));
        EXPECT(g_c.wins == 0 && g_c.stash_n == 0 && acr_gen1_coop_ready(&g_c));
        for (int p = 0; p < 2; ++p) {
            const acr_gen1_rogue *r = &g_c.player[p];
            EXPECT(r->hangar.credits == 0 && acr_gen1_rogue_check(r, &g_cat) == 0);
            EXPECT(!strcmp(r->hangar.pilot_name, k_pilot[p]) && !strcmp(r->hangar.ac_name, k_ac[p]));
            const uint8_t arms = r->hangar.fitted[ACR_GEN1_SLOT_ARMS], hand = r->hangar.fitted[ACR_GEN1_SLOT_HAND];
            EXPECT(arms >= 12 || (hand != ACR_GEN1_NO_PART && g_info.attack[ACR_GEN1_CAT_HAND][hand] > 0));
        }
        acr_gen1_rogue_foe f;
        EXPECT(acr_gen1_coop_next_pair(&g_c) == g_c.pair[1]);
        EXPECT(acr_gen1_coop_rung(&g_c, &w, 1, 0, &f) && acr_gen1_coop_rung(&g_c, &w, 1, 1, &f));
    }
    /* Each player has their own build and their own prize screens. */
    EXPECT(acr_gen1_coop_new(&g_c, &w, 77, 2, k_pilot, k_ac));
    EXPECT(g_c.player[0].seed != g_c.player[1].seed);
}

/* Wins (with prize screens passed) until player p holds at least `want` P. */
static void earn(const acr_gen1_rogue_world *w, int want) {
    (void)w;
    while (g_c.player[0].hangar.credits < want || g_c.player[1].hangar.credits < want) {
        acr_gen1_coop_won(&g_c, 0u);
        for (int p = 0; p < 2; ++p) if (acr_gen1_coop_prize_due(&g_c, p)) acr_gen1_rogue_pass(&g_c.player[p]);
    }
}

/* Player p's current prize screen: save the first affordable part for later. */
static int save_one(const acr_gen1_rogue_world *w, int p) {
    acr_gen1_rogue_offer o[3];
    const int n = acr_gen1_rogue_offers(&g_c.player[p], w, o);
    for (int i = 0; i < n; ++i) {
        if (o[i].kind != ACR_GEN1_OFFER_PART || (int32_t)o[i].cost > g_c.player[p].hangar.credits) continue;
        if (!acr_gen1_coop_stash_room(&g_c, &o[i]) || !acr_gen1_rogue_take(&g_c.player[p], w, &o[i], -1)) return 0;
        acr_gen1_coop_collect(&g_c, p);
        return 1;
    }
    return 0;
}

static void test_win_and_rejoin(void) {
    const acr_gen1_rogue_world w = world();
    EXPECT(acr_gen1_coop_new(&g_c, &w, 1234, 2, k_pilot, k_ac));
    /* A win with player 2 destroyed: both score, player 2 chooses first. */
    acr_gen1_coop_won(&g_c, 2u);
    EXPECT(g_c.wins == 1 && g_c.player[0].hangar.credits == 1 && g_c.player[1].hangar.credits == 1);
    EXPECT(!g_c.rejoin[0] && g_c.rejoin[1]);
    EXPECT(acr_gen1_coop_prize_due(&g_c, 0) && !acr_gen1_coop_prize_due(&g_c, 1));
    EXPECT(!acr_gen1_coop_ready(&g_c));
    /* NEW RANDOM AC: free, a legal AC, P kept. */
    const uint8_t before[ACR_GEN1_SLOT_COUNT];
    memcpy((void *)before, g_c.player[1].hangar.fitted, sizeof before);
    EXPECT(acr_gen1_coop_rejoin(&g_c, &w, 1, 0));
    EXPECT(!g_c.rejoin[1] && g_c.player[1].hangar.credits == 1);
    EXPECT(acr_gen1_rogue_check(&g_c.player[1], &g_cat) == 0);
    EXPECT(memcmp(before, g_c.player[1].hangar.fitted, sizeof before) != 0);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        const uint8_t f = g_c.player[1].hangar.fitted[s];
        if (f != ACR_GEN1_NO_PART) EXPECT(g_c.player[1].hangar.owned[acr_gen1_slot_category((acr_gen1_slot)s)][f] >= 1);
    }
    EXPECT(acr_gen1_coop_prize_due(&g_c, 1));
    EXPECT(!acr_gen1_coop_rejoin(&g_c, &w, 1, 0));          /* only once */
    acr_gen1_rogue_pass(&g_c.player[0]);
    acr_gen1_rogue_pass(&g_c.player[1]);
    EXPECT(acr_gen1_coop_ready(&g_c));

    /* Both save parts into the stash, then player 1 is destroyed and keeps
     * the old AC: their parts and P go, player 2's stay. */
    earn(&w, 8);
    acr_gen1_coop_won(&g_c, 0u);
    EXPECT(save_one(&w, 0));
    EXPECT(save_one(&w, 1));
    EXPECT(g_c.stash_n == 2 && g_c.stash[0].owner == 0 && g_c.stash[1].owner == 1);
    EXPECT(acr_gen1_coop_ready(&g_c));
    const acr_gen1_coop_item mine = g_c.stash[0];
    const uint8_t mine_owned = g_c.player[0].hangar.owned[mine.cat][mine.index];
    const uint8_t fitted0[ACR_GEN1_SLOT_COUNT];
    memcpy((void *)fitted0, g_c.player[0].hangar.fitted, sizeof fitted0);
    acr_gen1_coop_won(&g_c, 1u);
    int parts = -1;
    int32_t pts = -1;
    acr_gen1_coop_keep_cost(&g_c, 0, &parts, &pts);
    EXPECT(parts == 0 && pts == g_c.player[0].hangar.credits && pts > 0);   /* 2026-12-02: P only */
    EXPECT(acr_gen1_coop_rejoin(&g_c, &w, 0, 1));
    EXPECT(g_c.player[0].hangar.credits == 0);
    EXPECT(!memcmp(fitted0, g_c.player[0].hangar.fitted, sizeof fitted0));   /* the old AC */
    EXPECT(g_c.stash_n == 2 && g_c.stash[0].owner == 0);                  /* parts kept */
    EXPECT(g_c.player[0].hangar.owned[mine.cat][mine.index] == mine_owned);
    /* With nothing to pay for, a prize screen still comes (PASS: +1 P). */
    EXPECT(acr_gen1_coop_prize_due(&g_c, 0));
    acr_gen1_rogue_pass(&g_c.player[0]);
    EXPECT(g_c.player[0].hangar.credits == 1);
}

static void test_stash_lock(void) {
    const acr_gen1_rogue_world w = world();
    int tried = 0;
    for (uint64_t seed = 300; seed < 340 && tried < 5; ++seed) {
        EXPECT(acr_gen1_coop_new(&g_c, &w, seed, 2, k_pilot, k_ac));
        earn(&w, 8);
        acr_gen1_coop_won(&g_c, 0u);
        if (!save_one(&w, 0)) continue;
        acr_gen1_rogue_pass(&g_c.player[1]);
        /* Player 1 highlights it: player 2 can't highlight or take it. */
        EXPECT(acr_gen1_coop_hold(&g_c, 0, 0));
        EXPECT(!acr_gen1_coop_hold(&g_c, 1, 0));
        acr_gen1_rogue_offer o;
        EXPECT(!acr_gen1_coop_stash_fit(&g_c, &w, 1, 0, &o));
        EXPECT(!acr_gen1_coop_stash_take(&g_c, &w, 1, 0, 0));
        EXPECT(acr_gen1_coop_hold(&g_c, 0, -1));
        EXPECT(acr_gen1_coop_hold(&g_c, 1, 0));
        if (!acr_gen1_coop_stash_fit(&g_c, &w, 1, 0, &o)) continue;
        ++tried;
        /* Player 2 equips player 1's part: the copy changes hands. */
        const acr_gen1_coop_item it = g_c.stash[0];
        const uint8_t o0 = g_c.player[0].hangar.owned[it.cat][it.index], o1 = g_c.player[1].hangar.owned[it.cat][it.index];
        EXPECT(acr_gen1_coop_stash_take(&g_c, &w, 1, 0, 0));
        EXPECT(g_c.stash_n == 0 && g_c.hold[1] == -1);
        EXPECT(g_c.player[0].hangar.owned[it.cat][it.index] == o0 - 1);
        EXPECT(g_c.player[1].hangar.owned[it.cat][it.index] == o1 + 1);
        EXPECT(g_c.player[1].hangar.fitted[o.put_slot[0]] == it.index);
        EXPECT(acr_gen1_rogue_check(&g_c.player[1], &g_cat) == 0);
    }
    EXPECT(tried > 0);
}

static void test_retry_ghosts(void) {
    const acr_gen1_rogue_world w = world();
    EXPECT(acr_gen1_coop_new(&g_c, &w, 99, 2, k_pilot, k_ac));
    acr_gen1_rogue_pick ladder[SLOTS][ACR_GEN1_COOP_PLAYERS];
    memcpy(ladder, g_c.pair, sizeof ladder);
    for (int k = 0; k < 5; ++k) {
        acr_gen1_coop_won(&g_c, 0u);
        for (int p = 0; p < 2; ++p) acr_gen1_rogue_pass(&g_c.player[p]);
    }
    uint8_t lost_build[2][ACR_GEN1_SLOT_COUNT];
    for (int p = 0; p < 2; ++p) memcpy(lost_build[p], g_c.player[p].hangar.fitted, sizeof lost_build[p]);
    acr_gen1_coop_lost(&g_c);
    EXPECT(g_c.over && !acr_gen1_coop_next_pair(&g_c) && !acr_gen1_coop_ready(&g_c));
    EXPECT(acr_gen1_coop_retry(&g_c, &w));
    EXPECT(!g_c.over && g_c.wins == 0 && g_c.attempt == 1 && g_c.best == 5 && g_c.ghosts == 2);
    for (int p = 0; p < 2; ++p) EXPECT(g_c.player[p].hangar.credits == 0 && acr_gen1_rogue_check(&g_c.player[p], &g_cat) == 0);
    /* The ghost pair holds rank 15 (rung 5); the old bottom pair left. */
    EXPECT(g_c.pair[5][0].kind == ACR_GEN1_ROGUE_GHOST && g_c.pair[5][1].kind == ACR_GEN1_ROGUE_GHOST);
    for (int i = 1; i < 5; ++i) EXPECT(!memcmp(g_c.pair[i], ladder[i + 1], sizeof g_c.pair[i]));
    for (int i = 6; i < SLOTS; ++i) EXPECT(!memcmp(g_c.pair[i], ladder[i], sizeof g_c.pair[i]));
    for (int p = 0; p < 2; ++p) {
        acr_gen1_rogue_foe g;
        EXPECT(acr_gen1_coop_rung(&g_c, &w, 5, p, &g));
        EXPECT(!memcmp(g.parts, lost_build[p], sizeof lost_build[p]) && !strcmp(g.ac, k_ac[p]) && g.rank == 15);
    }
    /* The run file keeps it all. */
    static char text[32768];
    const size_t len = acr_gen1_coop_write(&g_c, text, sizeof text);
    EXPECT(len > 0 && len < sizeof text);
    static acr_gen1_coop back;
    memset(&back, 0, sizeof back);
    for (int p = 0; p < 2; ++p) back.player[p].hangar = g_c.player[p].hangar;
    EXPECT(acr_gen1_coop_read(&back, text));
    EXPECT(back.seed == g_c.seed && back.attempt == g_c.attempt && back.best == g_c.best && back.ghosts == 2);
    EXPECT(!memcmp(back.pair, g_c.pair, sizeof g_c.pair));
    for (int p = 0; p < 2; ++p) {
        const int gi = g_c.pair[5][p].rank;
        EXPECT(!memcmp(&back.ghost[gi], &g_c.ghost[gi], sizeof back.ghost[0]));
        EXPECT(back.player[p].seed == g_c.player[p].seed);
    }
}

static void test_save_mid_run(void) {
    const acr_gen1_rogue_world w = world();
    EXPECT(acr_gen1_coop_new(&g_c, &w, 4242, 2, k_pilot, k_ac));
    earn(&w, 8);
    acr_gen1_coop_won(&g_c, 1u);                           /* player 1's rejoin due, player 2's prize */
    EXPECT(save_one(&w, 1));
    g_c.stage = 39;
    static char text[32768];
    acr_gen1_coop_write(&g_c, text, sizeof text);
    static acr_gen1_coop back;
    memset(&back, 0, sizeof back);
    for (int p = 0; p < 2; ++p) back.player[p].hangar = g_c.player[p].hangar;
    EXPECT(acr_gen1_coop_read(&back, text));
    EXPECT(back.wins == g_c.wins && back.stage == 39 && back.rejoin[0] && !back.rejoin[1]);
    EXPECT(back.stash_n == 1 && back.stash[0].owner == 1 && back.stash[0].cat == g_c.stash[0].cat &&
           back.stash[0].index == g_c.stash[0].index);
    for (int p = 0; p < 2; ++p) {
        EXPECT(back.player[p].prize_wins == g_c.player[p].prize_wins && back.player[p].wins == g_c.wins);
        EXPECT(acr_gen1_coop_prize_due(&back, p) == acr_gen1_coop_prize_due(&g_c, p));
    }
    /* The same prize screen comes back after a resume. */
    acr_gen1_rogue_offer a[3], b[3];
    g_c.rejoin[0] = back.rejoin[0] = 0;
    const int na = acr_gen1_rogue_offers(&g_c.player[0], &w, a), nb = acr_gen1_rogue_offers(&back.player[0], &w, b);
    EXPECT(na == nb && na > 0 && !memcmp(a, b, sizeof a[0] * (size_t)na));
}

static void test_duel(void) {
    const acr_gen1_rogue_world w = world();
    EXPECT(acr_gen1_coop_new(&g_c, &w, 5, 2, k_pilot, k_ac));
    for (int k = 0; k < SLOTS - 1; ++k) {
        EXPECT(acr_gen1_coop_next_pair(&g_c) != NULL);
        acr_gen1_coop_won(&g_c, 0u);
        for (int p = 0; p < 2; ++p) if (acr_gen1_coop_prize_due(&g_c, p)) acr_gen1_rogue_pass(&g_c.player[p]);
    }
    /* Rank 1's pair beaten: no prize at the top, the duel is next. */
    EXPECT(g_c.wins == SLOTS - 1 && g_c.duel_due && !g_c.cleared && !acr_gen1_coop_next_pair(&g_c));
    EXPECT(!acr_gen1_coop_prize_due(&g_c, 0) && !acr_gen1_coop_prize_due(&g_c, 1));
    EXPECT(acr_gen1_coop_rank(&g_c, 0) == 1 && acr_gen1_coop_rank(&g_c, 1) == 1);
    acr_gen1_coop_duel(&g_c, 1);
    EXPECT(g_c.cleared && !g_c.duel_due && g_c.duel_winner == 1);
    EXPECT(acr_gen1_coop_rank(&g_c, 1) == 1 && acr_gen1_coop_rank(&g_c, 0) == 2);
    acr_gen1_coop_lost(&g_c);                                /* nothing after it's decided */
    EXPECT(!g_c.over);
}

/* Online: the host keeps the run and sends it whole; the guest plays its
 * own prize screen on its copy and sends back only its side. */
static int same_state(const acr_gen1_coop *a, const acr_gen1_coop *b) {
    static char ta[96 * 1024], tb[96 * 1024];
    const size_t na = acr_gen1_coop_state_write(a, ta, sizeof ta), nb = acr_gen1_coop_state_write(b, tb, sizeof tb);
    return na == nb && na < sizeof ta && !strcmp(ta, tb);
}

static void test_online(void) {
    const acr_gen1_rogue_world w = world();
    static acr_gen1_coop guest;
    static char text[96 * 1024];
    EXPECT(acr_gen1_coop_new(&g_c, &w, 9090, 2, k_pilot, k_ac));
    size_t n = acr_gen1_coop_state_write(&g_c, text, sizeof text);
    EXPECT(n > 0 && n < sizeof text);
    memset(&guest, 0, sizeof guest);
    EXPECT(acr_gen1_coop_state_read(&guest, text));
    EXPECT(same_state(&g_c, &guest));
    EXPECT(guest.seed == g_c.seed && !memcmp(guest.pair, g_c.pair, sizeof g_c.pair));
    for (int p = 0; p < 2; ++p) EXPECT(guest.player[p].seed == g_c.player[p].seed);

    /* A win with player 2 destroyed. The host applies the guest's NEW RANDOM AC. */
    earn(&w, 8);
    acr_gen1_coop_won(&g_c, 2u);
    EXPECT(acr_gen1_coop_rejoin(&g_c, &w, 1, 0));
    acr_gen1_coop_state_write(&g_c, text, sizeof text);
    EXPECT(acr_gen1_coop_state_read(&guest, text) && same_state(&g_c, &guest));
    /* Both prize screens at once: the host's on the run, the guest's on its copy. */
    EXPECT(save_one(&w, 0));
    acr_gen1_rogue_offer o[3];
    const int no = acr_gen1_rogue_offers(&guest.player[1], &w, o);
    int took = 0;
    for (int i = 0; i < no && !took; ++i)
        if (o[i].kind == ACR_GEN1_OFFER_PART && (int32_t)o[i].cost <= guest.player[1].hangar.credits)
            took = acr_gen1_rogue_take(&guest.player[1], &w, &o[i], -1);   /* saved for later */
    if (!took) acr_gen1_rogue_pass(&guest.player[1]);
    EXPECT(!acr_gen1_coop_prize_due(&guest, 1));
    EXPECT(acr_gen1_coop_side_write(&guest, 1, text, sizeof text) < sizeof text);
    EXPECT(acr_gen1_coop_side_read(&g_c, 1, text));
    EXPECT(!acr_gen1_coop_prize_due(&g_c, 1));
    EXPECT(g_c.player[1].hangar.credits == guest.player[1].hangar.credits);
    EXPECT(!memcmp(g_c.player[1].hangar.owned, guest.player[1].hangar.owned, sizeof g_c.player[1].hangar.owned));
    EXPECT(g_c.player[1].saved_n == took);
    g_c.player[1].saved_n = 0;              /* side_read already put the guest's spares in the stash */
    EXPECT(g_c.stash_n == 1 + took && g_c.stash[g_c.stash_n - 1].owner == (took ? 1 : 0));
    EXPECT(acr_gen1_coop_ready(&g_c));
    /* The stash lock travels too. */
    EXPECT(acr_gen1_coop_hold(&g_c, 0, 0));
    acr_gen1_coop_state_write(&g_c, text, sizeof text);
    EXPECT(acr_gen1_coop_state_read(&guest, text) && same_state(&g_c, &guest));
    EXPECT(guest.hold[0] == 0 && guest.hold[1] == -1 && !acr_gen1_coop_hold(&guest, 1, 0));
    /* A side can't claim prize screens that haven't happened; nonsense is refused. */
    acr_gen1_coop_side_write(&guest, 1, text, sizeof text);
    const uint8_t wins = g_c.wins;
    g_c.wins = 0;
    EXPECT(!acr_gen1_coop_side_read(&g_c, 1, text));
    g_c.wins = wins;
    EXPECT(!acr_gen1_coop_side_read(&g_c, 0, text));           /* player 2's side as player 1's */
    const acr_gen1_coop keep = g_c;
    EXPECT(!acr_gen1_coop_state_read(&g_c, "nonsense") && !memcmp(&keep, &g_c, sizeof keep));
    /* A long run with ghosts still fits one message. */
    acr_gen1_coop_lost(&g_c);
    EXPECT(acr_gen1_coop_retry(&g_c, &w));
    n = acr_gen1_coop_state_write(&g_c, text, sizeof text);
    printf("co-op online: the whole run is %u bytes\n", (unsigned)n);
    EXPECT(n < 60000);
    EXPECT(acr_gen1_coop_state_read(&guest, text) && same_state(&g_c, &guest) && guest.ghosts == g_c.ghosts);
}

/* 2026-12-02: shared starts, 3-way rejoin, shared storage. */
static void test_storage(void) {
    const acr_gen1_rogue_world w = world();
    EXPECT(acr_gen1_coop_new(&g_c, &w, 999, 2, k_pilot, k_ac));
    EXPECT(g_c.player[0].start_seed == g_c.player[1].start_seed);      /* the same 3 for both */
    EXPECT(acr_gen1_coop_pick_start(&g_c, &w, 0, 1) && acr_gen1_coop_pick_start(&g_c, &w, 1, 1));
    EXPECT(!memcmp(g_c.player[0].hangar.fitted, g_c.player[1].hangar.fitted, ACR_GEN1_SLOT_COUNT));
    for (int k = 0; k < 6; ++k) acr_gen1_coop_won(&g_c, 0u);
    acr_gen1_rogue_restock(&g_c.player[0], &w);
    int bought = 0;
    for (int i = 0; i < g_c.player[0].shop_n && !bought; ++i)
        if (g_c.player[0].shop[i].kind == ACR_GEN1_OFFER_PART && g_c.player[0].shop[i].cost <= g_c.player[0].hangar.credits)
            bought = acr_gen1_coop_buy(&g_c, &w, 0, i);
    EXPECT(bought && g_c.stash_n == 1 && g_c.stash[0].owner == 0);
    /* Player 2 sells player 1's part: player 2 gets the P, player 1 loses the copy. */
    const acr_gen1_coop_item it = g_c.stash[0];
    const int32_t c1 = g_c.player[1].hangar.credits;
    const uint8_t own0 = g_c.player[0].hangar.owned[it.cat][it.index];
    EXPECT(acr_gen1_coop_hold(&g_c, 0, 0));
    EXPECT(!acr_gen1_coop_sell(&g_c, &w, 1, 0));                       /* held by player 1 */
    acr_gen1_coop_hold(&g_c, 0, -1);
    EXPECT(acr_gen1_coop_sell(&g_c, &w, 1, 0));
    EXPECT(g_c.stash_n == 0 && g_c.player[0].hangar.owned[it.cat][it.index] == own0 - 1);
    EXPECT(g_c.player[1].hangar.credits == c1 + (int32_t)acr_gen1_rogue_sell_price(&w, it.cat, it.index));
    /* Buy again and let player 2 equip it: it changes hands, the replaced part goes in the stash as theirs. */
    acr_gen1_rogue_won(&g_c.player[0]);
    g_c.wins = g_c.player[0].wins;
    acr_gen1_rogue_restock(&g_c.player[0], &w);
    for (int i = 0; i < g_c.player[0].shop_n; ++i)
        if (g_c.player[0].shop[i].kind == ACR_GEN1_OFFER_PART && g_c.player[0].shop[i].cost <= g_c.player[0].hangar.credits &&
            acr_gen1_coop_buy(&g_c, &w, 0, i)) break;
    for (int n = 0; n < g_c.stash_n; ++n) {
        acr_gen1_rogue_offer o;
        if (!acr_gen1_coop_equip_fit(&g_c, &w, 1, n, &o)) continue;
        const acr_gen1_coop_item e = g_c.stash[n];
        EXPECT(acr_gen1_coop_equip(&g_c, &w, 1, n, 0));
        EXPECT(g_c.player[1].hangar.owned[e.cat][e.index] >= 1);
        int lost = 0;
        for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) lost += (o.put_lost[0] >> s) & 1u;
        int theirs = 0;
        for (int k = 0; k < g_c.stash_n; ++k) theirs += g_c.stash[k].owner == 1;
        EXPECT(theirs >= 1 || !lost);
        break;
    }
    /* Rejoin: two different new ACs; KEEP costs P only. */
    acr_gen1_coop_won(&g_c, 2u);
    uint8_t ch[2][ACR_GEN1_SLOT_COUNT];
    acr_gen1_coop_rejoin_choices(&g_c, &w, 1, ch);
    EXPECT(memcmp(ch[0], ch[1], ACR_GEN1_SLOT_COUNT) != 0);
    EXPECT(acr_gen1_coop_rejoin(&g_c, &w, 1, ACR_GEN1_COOP_NEW_B));
    EXPECT(!memcmp(g_c.player[1].hangar.fitted, ch[1], ACR_GEN1_SLOT_COUNT));
    EXPECT(acr_gen1_rogue_check(&g_c.player[1], &g_cat) == 0);
}

/* 2026-12-15: up to four players, one opponent each a rung. */
static void test_four(void) {
    /* 76 opponents a ladder: more than the made-up roster's 80 leave after
     * Nine-Ball and the bonus picks, so add ranks 10-19 for a while. */
    const int keep_foes = g_foes;
    uint64_t s = 11;
    for (int a = 0; a < 9 && g_foes < 160; ++a)
        for (int r = 10; r < 19 && g_foes < 160; ++r) {
            acr_gen1_rogue_foe *f = &g_foe[g_foes++];
            *f = g_foe[a < keep_foes ? a : 0];
            f->arena = (uint8_t)a; f->rank = (uint8_t)r;
            f->karasawa = acr_gen1_rogue_below(&s, 8) == 0;
            f->ai.rebel = 0;
            snprintf(f->pilot, sizeof f->pilot, "P%d-%d", a, r);
        }
    const acr_gen1_rogue_world w = world();
    static const char *const pilot[4] = { "RAVEN", "HAWK", "KITE", "OWL" }, *const ac[4] = { "A1", "A2", "A3", "A4" };
    EXPECT(!acr_gen1_coop_new(&g_c, &w, 3, 5, pilot, ac));
    EXPECT(!acr_gen1_coop_new(&g_c, &w, 3, 1, pilot, ac));
    for (int np = 3; np <= 4; ++np) {
        EXPECT(acr_gen1_coop_new(&g_c, &w, 3, np, pilot, ac));
        EXPECT(g_c.players == np);
        for (int i = 1; i < SLOTS; ++i)
            for (int k = 0; k < ACR_GEN1_COOP_PLAYERS; ++k) {
                EXPECT((k < np) == (g_c.pair[i][k].kind == ACR_GEN1_ROGUE_FOE));
                for (int j = 1; j <= i && k < np; ++j)       /* 19 * np different opponents */
                    for (int m = 0; m < np; ++m)
                        if (j < i || m < k)
                            EXPECT(!(g_c.pair[j][m].arena == g_c.pair[i][k].arena && g_c.pair[j][m].rank == g_c.pair[i][k].rank));
            }
        for (int p = 0; p < ACR_GEN1_COOP_PLAYERS; ++p) {
            EXPECT((p < np) == (g_c.player[p].start_pending != 0));
            if (p < np) EXPECT(!strcmp(g_c.player[p].hangar.pilot_name, pilot[p]));
        }
    }
    /* Player 3 down in a won fight: only their rejoin is due. */
    for (int p = 0; p < 4; ++p) EXPECT(acr_gen1_coop_pick_start(&g_c, &w, p, p % 3));
    acr_gen1_coop_won(&g_c, 4u);
    EXPECT(g_c.wins == 1 && !g_c.rejoin[0] && !g_c.rejoin[1] && g_c.rejoin[2] && !g_c.rejoin[3]);
    EXPECT(acr_gen1_coop_rejoin(&g_c, &w, 2, ACR_GEN1_COOP_KEEP) && !g_c.rejoin[2]);
    for (int p = 0; p < 4; ++p) if (acr_gen1_coop_prize_due(&g_c, p)) acr_gen1_rogue_pass(&g_c.player[p]);
    EXPECT(acr_gen1_coop_ready(&g_c));
    /* The stash lock holds against every other player. */
    g_c.player[3].hangar.credits += 200000;
    acr_gen1_rogue_restock(&g_c.player[3], &w);
    int bought = 0;
    for (int i = 0; i < g_c.player[3].shop_n && !bought; ++i)
        if (g_c.player[3].shop[i].kind == ACR_GEN1_OFFER_PART && g_c.player[3].shop[i].cost <= g_c.player[3].hangar.credits)
            bought = acr_gen1_coop_buy(&g_c, &w, 3, i);
    EXPECT(bought);
    if (bought) {
        EXPECT(g_c.stash[g_c.stash_n - 1].owner == 3);
        EXPECT(acr_gen1_coop_hold(&g_c, 3, g_c.stash_n - 1));
        for (int p = 0; p < 3; ++p) EXPECT(!acr_gen1_coop_hold(&g_c, p, g_c.stash_n - 1) && !acr_gen1_coop_sell(&g_c, &w, p, g_c.stash_n - 1));
        acr_gen1_coop_hold(&g_c, 3, -1);
    }
    /* Bonus round: five opponents off the ladder. */
    acr_gen1_rogue_pick foes[ACR_GEN1_COOP_PLAYERS + 1];
    EXPECT(acr_gen1_coop_bonus_foes(&g_c, &w, 0, foes));
    for (int j = 0; j < 5; ++j) {
        EXPECT(foes[j].kind == ACR_GEN1_ROGUE_FOE && acr_gen1_rogue_find(&w, foes[j].arena, foes[j].rank));
        for (int i = 1; i < SLOTS; ++i)
            for (int k = 0; k < 4; ++k) EXPECT(!(g_c.pair[i][k].arena == foes[j].arena && g_c.pair[i][k].rank == foes[j].rank));
    }
    {
        const unsigned traits[4] = { ACR_GEN1_TRAIT_GUN, ACR_GEN1_TRAIT_GUN, ACR_GEN1_TRAIT_GUN, ACR_GEN1_TRAIT_GUN };
        int got[4];
        acr_gen1_coop_bonus_over(&g_c, 0, 1, traits, got);
        for (int p = 0; p < 4; ++p) EXPECT(got[p] >= 0 && g_c.player[p].boons[got[p]] == 1);
        EXPECT(g_c.bonus_done == 1);
    }
    /* The run and the online state keep all four. */
    {
        static char text[192 * 1024];
        static acr_gen1_coop back;
        size_t n = acr_gen1_coop_state_write(&g_c, text, sizeof text);
        EXPECT(n > 0 && n < sizeof text);
        EXPECT(acr_gen1_coop_state_read(&back, text));
        EXPECT(back.players == 4 && same_state(&g_c, &back));
        EXPECT(!memcmp(back.pair, g_c.pair, sizeof g_c.pair) && back.player[3].boons[0] == g_c.player[3].boons[0]);
        /* A side from player 4 */
        n = acr_gen1_coop_side_write(&g_c, 3, text, sizeof text);
        EXPECT(n > 0 && acr_gen1_coop_side_read(&back, 3, text));
    }
    /* All four down: a ghost team of four at the rank held. */
    acr_gen1_coop_lost(&g_c);
    EXPECT(acr_gen1_coop_retry(&g_c, &w) && g_c.ghosts == 4);
    for (int k = 0; k < 4; ++k) EXPECT(g_c.pair[1][k].kind == ACR_GEN1_ROGUE_GHOST);
    for (int k = 0; k < 4; ++k) {
        acr_gen1_rogue_foe f;
        EXPECT(acr_gen1_coop_rung(&g_c, &w, 1, k, &f) && !strcmp(f.pilot, pilot[k]));
    }
    /* To the top: the free-for-all ranks every player. */
    for (int p = 0; p < 4; ++p) acr_gen1_coop_pick_start(&g_c, &w, p, 0);
    for (int k = 0; k < SLOTS - 1; ++k) {
        acr_gen1_coop_won(&g_c, 0u);
        for (int p = 0; p < 4; ++p) if (acr_gen1_coop_prize_due(&g_c, p)) acr_gen1_rogue_pass(&g_c.player[p]);
    }
    EXPECT(g_c.duel_due);
    const uint8_t bad[4] = { 2, 2, 3, 1 };
    acr_gen1_coop_duel_order(&g_c, bad);
    EXPECT(g_c.duel_due && !g_c.cleared);
    const uint8_t order[4] = { 2, 0, 3, 1 };
    acr_gen1_coop_duel_order(&g_c, order);
    EXPECT(g_c.cleared && g_c.duel_winner == 2);
    EXPECT(acr_gen1_coop_rank(&g_c, 2) == 1 && acr_gen1_coop_rank(&g_c, 0) == 2 &&
           acr_gen1_coop_rank(&g_c, 3) == 3 && acr_gen1_coop_rank(&g_c, 1) == 4);
    {
        static char text[64 * 1024];
        static acr_gen1_coop back;
        memset(&back, 0, sizeof back);
        for (int p = 0; p < 4; ++p) back.player[p].hangar = g_c.player[p].hangar;
        EXPECT(acr_gen1_coop_write(&g_c, text, sizeof text) < sizeof text && acr_gen1_coop_read(&back, text));
        EXPECT(back.cleared && !memcmp(back.place, g_c.place, sizeof back.place));
    }
    g_foes = keep_foes;
}

int main(void) {
    make_catalog();
    make_roster();
    test_pairs();
    test_new();
    test_win_and_rejoin();
    test_stash_lock();
    test_retry_ghosts();
    test_save_mid_run();
    test_duel();
    test_online();
    test_storage();
    test_four();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("rogue arena co-op: all passed\n");
    return 0;
}
