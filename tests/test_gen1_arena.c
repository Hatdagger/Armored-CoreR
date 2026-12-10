/* The Arena's ranked ladders. Made-up opponents only (no game data in the
 * repo): a 50-place main arena, a 10-place leg arena and a 16-place
 * Champion arena. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_arena.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_rogue_foe g_foe[200];
static acr_gen1_catalog g_cat;
static acr_gen1_arena_world g_w;

static void add_arena(int arena, int places) {
    for (int r = 1; r < places; ++r) {
        acr_gen1_rogue_foe *f = &g_foe[g_w.foes++];
        memset(f, 0, sizeof *f);
        f->arena = (uint8_t)arena;
        f->rank = (uint8_t)r;
        f->entries = (uint8_t)places;
        f->prize_money = (uint32_t)(1000 * (places - r));
        f->prize_part = 255;
        snprintf(f->pilot, sizeof f->pilot, "P%d-%d", arena, r);
    }
}

static void make_world(void) {
    memset(&g_w, 0, sizeof g_w);
    memset(&g_cat, 0, sizeof g_cat);
    g_w.foe = g_foe;
    g_w.cat = &g_cat;
    add_arena(0, 50);
    add_arena(1, 10);
    add_arena(5, 16);
    /* Prizes as on the disc: arena 0 rank 3 (entry 2) -> id 4 (arms 8),
     * rank 9 (entry 8) -> id 10 (back 17, a paired back weapon); Champion
     * record 0 -> id 22 on the disc (SP-ABS_Re); 13 here, to tell them apart. */
    for (int i = 0; i < g_w.foes; ++i) {
        acr_gen1_rogue_foe *f = &g_foe[i];
        if (f->arena == 0 && f->rank == 3) f->prize_part = 4;
        if (f->arena == 0 && f->rank == 9) f->prize_part = 10;
        if (f->arena == 5 && f->rank == 1) f->prize_part = 13;   /* a part, to see it given */
        if (f->arena == 5 && f->rank == 2) f->prize_part = 0;    /* ignored: Champion gives record 0's only */
    }
}

/* Win against the opponent just above until rank `to`, in arena a. */
static void climb(acr_gen1_arena *s, int a, int to) {
    for (int guard = 0; guard < 200 && acr_gen1_arena_rank(s, a) > to; ++guard) {
        const int me = acr_gen1_arena_rank(s, a);
        int target = 0;
        for (int r = me - 1; r >= 1 && !target; --r)
            if (acr_gen1_arena_can_challenge(s, a, r, a >= 1 && a <= 4 ? a : 0, 0) == ACR_GEN1_ARENA_OK) target = r;
        if (!target) break;
        EXPECT(acr_gen1_arena_result(s, &g_w, a, target, 1, NULL));
    }
}

static void test_new(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    EXPECT(s.a[0].places == 50);
    EXPECT(s.a[1].places == 10);
    EXPECT(s.a[2].places == 0);
    EXPECT(acr_gen1_arena_rank(&s, 0) == 50);
    EXPECT(acr_gen1_arena_holder(&s, 0, 1) == 1);
    EXPECT(acr_gen1_arena_holder(&s, 0, 49) == 49);
    EXPECT(acr_gen1_arena_holder(&s, 0, 50) == 0);
    EXPECT(acr_gen1_arena_open(&s, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_open(&s, 1) == ACR_GEN1_ARENA_LOCKED);
    EXPECT(acr_gen1_arena_open(&s, 2) == ACR_GEN1_ARENA_NO_DATA);
    EXPECT(acr_gen1_arena_timer_ms(ACR_GEN1_ARENA_TIMER_2MIN) == 120000);
    EXPECT(acr_gen1_arena_timer_ms(ACR_GEN1_ARENA_TIMER_5MIN) == 300000);
    EXPECT(acr_gen1_arena_timer_ms(ACR_GEN1_ARENA_TIMER_NONE) == 0);
}

static void test_challenge_rules(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    /* Sub arena: anyone above in it; the ranked list stays closed. */
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 49, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 16, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 15, 0, 0) == ACR_GEN1_ARENA_SUB_FIRST);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 50, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 40, 0, ACR_GEN1_FAIL_WEIGHT) == ACR_GEN1_ARENA_INCOMPLETE);
    /* Beat rank 20 from 50: you go to 49, it drops to 50, 21-49 move up. */
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 20, 1, &p));
    EXPECT(p.won && p.old_rank == 50 && p.new_rank == 49);
    EXPECT(p.money == 1000u * 30u);
    EXPECT(acr_gen1_arena_rank(&s, 0) == 49);
    EXPECT(acr_gen1_arena_holder(&s, 0, 50) == 20);
    EXPECT(acr_gen1_arena_holder(&s, 0, 20) == 21);
    EXPECT(acr_gen1_arena_holder(&s, 0, 48) == 49);
    EXPECT(acr_gen1_arena_holder(&s, 0, 19) == 19);
    EXPECT(s.a[0].beaten[19] == 1);
    /* A loss changes no rank. */
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 30, 0, &p));
    EXPECT(!p.won && p.new_rank == 49 && acr_gen1_arena_rank(&s, 0) == 49);
    EXPECT(s.a[0].challenges == 2 && s.a[0].wins == 1 && s.a[0].losses == 1);
    /* Below the player: only the beaten (rank 50, disc rank 20) can be
     * fought again, as a rematch. */
    EXPECT(acr_gen1_arena_defeated(&s, 0, 50));
    EXPECT(acr_gen1_arena_is_rematch(&s, 0, 50));
    EXPECT(!acr_gen1_arena_is_rematch(&s, 0, 48));
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 49, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
}

static void test_rematch(void) {
    /* A rematch moves no rank and pays nothing, win or lose, but counts. */
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 49, 1, &p));   /* disc 49 now at 50 */
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 50, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 50, 0, ACR_GEN1_FAIL_WEIGHT) == ACR_GEN1_ARENA_INCOMPLETE);
    const acr_gen1_arena_ladder before = s.a[0];
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 50, 1, &p));
    EXPECT(p.won && p.rematch && p.money == 0 && p.prize_id == -1 && p.old_rank == 49 && p.new_rank == 49);
    EXPECT(memcmp(s.a[0].holder, before.holder, sizeof before.holder) == 0);
    EXPECT(s.a[0].wins == before.wins + 1 && s.a[0].challenges == before.challenges + 1);
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 50, 0, &p));
    EXPECT(!p.won && p.rematch && s.a[0].losses == before.losses + 1);
    acr_gen1_hangar h;
    memset(&h, 0, sizeof h);
    acr_gen1_arena_pay(&h, &p);
    EXPECT(h.credits == 0);
    /* Leg arenas: rematches still need the legs. */
    climb(&s, 0, 15);
    EXPECT(acr_gen1_arena_result(&s, &g_w, 1, 9, 1, NULL));
    EXPECT(acr_gen1_arena_is_rematch(&s, 1, 10));
    EXPECT(acr_gen1_arena_can_challenge(&s, 1, 10, ACR_GEN1_ARENA_LEGS_FOUR, 0) == ACR_GEN1_ARENA_WRONG_LEGS);
    EXPECT(acr_gen1_arena_can_challenge(&s, 1, 10, ACR_GEN1_ARENA_LEGS_HUMANOID, 0) == ACR_GEN1_ARENA_OK);
}

static void test_sub_never_strands(void) {
    /* Win the sub arena from the bottom in a scrambled order: every
     * opponent above stays unbeaten, so the player always has a fight. */
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    unsigned seed = 7;
    for (int guard = 0; guard < 100 && acr_gen1_arena_rank(&s, 0) > 16; ++guard) {
        const int me = acr_gen1_arena_rank(&s, 0);
        int ok[50], n = 0;
        for (int r = 16; r < me; ++r) if (acr_gen1_arena_can_challenge(&s, 0, r, 0, 0) == ACR_GEN1_ARENA_OK) ok[n++] = r;
        EXPECT(n == me - 16);       /* everyone above in the sub arena */
        if (!n) break;
        seed = seed * 1103515245u + 12345u;
        acr_gen1_arena_result(&s, &g_w, 0, ok[(seed >> 8) % (unsigned)n], 1, NULL);
    }
    EXPECT(acr_gen1_arena_rank(&s, 0) == 16);
    /* Below the player: the 34 beaten sub-arena opponents, each open for a rematch. */
    for (int r = 17; r <= 50; ++r) {
        EXPECT(s.a[0].beaten[acr_gen1_arena_holder(&s, 0, r) - 1]);
        EXPECT(acr_gen1_arena_can_challenge(&s, 0, r, 0, 0) == ACR_GEN1_ARENA_OK);
    }
    /* The ranked list is open now; leg arenas not yet (rank 16 is not 15). */
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 15, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 1, 0, 0) == ACR_GEN1_ARENA_NEXT_ONLY);
    EXPECT(acr_gen1_arena_open(&s, 1) == ACR_GEN1_ARENA_LOCKED);
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 15, 1, NULL));
    EXPECT(acr_gen1_arena_rank(&s, 0) == 15);
    EXPECT(acr_gen1_arena_open(&s, 1) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_open(&s, 5) == ACR_GEN1_ARENA_LOCKED);
}

static void test_prizes(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    climb(&s, 0, 16);
    /* Rank 3 (prize 4: AN-891-S, owned 37 = arms 8), first time only. */
    acr_gen1_hangar h;
    memset(&h, 0, sizeof h);
    h.credits = 100;
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 3, 1, &p));
    EXPECT(p.prize_id == 4 && p.part_cat == ACR_GEN1_CAT_ARMS && p.part_index == 8);
    acr_gen1_arena_pay(&h, &p);
    EXPECT(h.credits == 100 + 1000 * 47);
    EXPECT(h.owned[ACR_GEN1_CAT_ARMS][8] == 1);
    /* It dropped to 16 (just below). */
    climb(&s, 0, 2);
    int rank_of_3 = 0;
    for (int r = 1; r <= 50; ++r) if (acr_gen1_arena_holder(&s, 0, r) == 3) rank_of_3 = r;
    EXPECT(rank_of_3 > 2);
    /* Paired back weapon: prize 10 (owned 174 = back 17) gives 2 copies. */
    acr_gen1_arena_payout q;
    memset(&q, 0, sizeof q);
    q.won = 1; q.prize_id = 10;
    EXPECT(acr_gen1_arena_prize_part(10, &q.part_cat, &q.part_index));
    EXPECT(q.part_cat == ACR_GEN1_CAT_BACK && q.part_index == 17);
    acr_gen1_arena_pay(&h, &q);
    EXPECT(h.owned[ACR_GEN1_CAT_BACK][17] == 2);
    /* P77-ST (prize 21, owned 214 = back 57) is single. */
    EXPECT(acr_gen1_arena_prize_part(21, &q.part_cat, &q.part_index));
    EXPECT(q.part_cat == ACR_GEN1_CAT_BACK && q.part_index == 57);
    acr_gen1_arena_pay(&h, &q);
    EXPECT(h.owned[ACR_GEN1_CAT_BACK][57] == 1);
    /* Prize 22 (owned 136) is option bit 12, SP-ABS_Re (2026-12-04; was no part). */
    EXPECT(acr_gen1_arena_prize_part(22, &q.part_cat, &q.part_index));
    EXPECT(q.part_cat == ACR_GEN1_CAT_OPTION && q.part_index == 12);
    acr_gen1_arena_pay(&h, &q);
    EXPECT(h.owned[ACR_GEN1_CAT_OPTION][12] == 1);
    /* The owned table: first and last option IDs, and the bits past ours. */
    {
        int oc, oi;
        EXPECT(acr_gen1_owned_part(124, &oc, &oi) && oc == ACR_GEN1_CAT_OPTION && oi == 0);
        EXPECT(acr_gen1_owned_part(123, &oc, &oi) && oc == ACR_GEN1_CAT_FCS && oi == 15);
        EXPECT(!acr_gen1_owned_part(124 + ACR_GEN1_OPTION_MAX, NULL, NULL));
        EXPECT(acr_gen1_owned_part(143, &oc, &oi) && oc == ACR_GEN1_CAT_BOOSTER && oi == 0);
    }
    /* Other table spots from arena-prizes.md. */
    int c, i;
    EXPECT(acr_gen1_arena_prize_part(0, &c, &i) && c == ACR_GEN1_CAT_BLADE && i == 4);
    EXPECT(acr_gen1_arena_prize_part(15, &c, &i) && c == ACR_GEN1_CAT_LEGS && i == 32);
    EXPECT(acr_gen1_arena_prize_part(18, &c, &i) && c == ACR_GEN1_CAT_HEAD && i == 11);
    EXPECT(acr_gen1_arena_prize_part(5, &c, &i) && c == ACR_GEN1_CAT_BOOSTER && i == 7);
    /* Credits cap. */
    h.credits = ACR_GEN1_ARENA_CREDITS_MAX - 5;
    memset(&q, 0, sizeof q);
    q.won = 1; q.money = 1000; q.part_cat = -1;
    acr_gen1_arena_pay(&h, &q);
    EXPECT(h.credits == ACR_GEN1_ARENA_CREDITS_MAX);
}

static void test_second_win_no_part(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    climb(&s, 0, 16);
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 9, 1, &p));
    EXPECT(p.prize_id == 10);
    /* Rank 9's opponent is now 16; the player at 15. Lose the place back
     * isn't possible (losses don't move ranks), so check refights from a
     * fresh ladder where it stays above: beaten flag + part_given hold. */
    EXPECT(s.a[0].part_given[8] == 1);
    EXPECT(acr_gen1_arena_holder(&s, 0, 16) == 9);
    /* Put it back above the player (ranks never fall, so only a hand-made
     * ladder can do this): a second win pays no money and no part. */
    s.a[0].holder[13] = 9;            /* rank 14 */
    s.a[0].holder[15] = 14;           /* rank 16 */
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 14, 1, &p));
    EXPECT(p.won && p.money == 0 && p.prize_id == -1);
}

static void test_leg_arena_and_champion(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    climb(&s, 0, 15);
    const int next = acr_gen1_arena_rank(&s, 1) - 1;
    EXPECT(acr_gen1_arena_can_challenge(&s, 1, next, ACR_GEN1_ARENA_LEGS_FOUR, 0) == ACR_GEN1_ARENA_WRONG_LEGS);
    EXPECT(acr_gen1_arena_can_challenge(&s, 1, next, ACR_GEN1_ARENA_LEGS_HUMANOID, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 1, 1, ACR_GEN1_ARENA_LEGS_HUMANOID, 0) == ACR_GEN1_ARENA_NEXT_ONLY);
    climb(&s, 1, 1);
    EXPECT(acr_gen1_arena_rank(&s, 1) == 1);
    EXPECT(s.a[1].best == 1);
    /* Champion opens at main-arena rank 1. */
    EXPECT(acr_gen1_arena_open(&s, 5) == ACR_GEN1_ARENA_LOCKED);
    climb(&s, 0, 1);
    EXPECT(acr_gen1_arena_rank(&s, 0) == 1);
    EXPECT(acr_gen1_arena_open(&s, 5) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_open(&s, 8) == ACR_GEN1_ARENA_NO_DATA);
    /* Champion: no part until all 15 beaten, then record 0's, once. */
    int parts = 0, set = 0, fights = 0;
    for (int guard = 0; guard < 100 && acr_gen1_arena_rank(&s, 5) > 1; ++guard) {
        const int me = acr_gen1_arena_rank(&s, 5);
        acr_gen1_arena_payout p;
        acr_gen1_arena_result(&s, &g_w, 5, me - 1, 1, &p);
        ++fights;
        if (p.prize_id >= 0) { ++parts; set = p.set_prize; EXPECT(p.prize_id == 13); }
    }
    EXPECT(fights == 15 && parts == 1 && set == 1);
    EXPECT(s.a[5].set_given == ACR_GEN1_ARENA_SET_PAID);
}

/* Champion's prize booked by an older build (set_given 1) without the part:
 * handed over once, on load (2026-12-04). New bookings are owed nothing. */
static void test_late_champion_prize(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    acr_gen1_hangar h;
    memset(&h, 0, sizeof h);
    acr_gen1_arena_payout p;
    EXPECT(!acr_gen1_arena_late_prizes(&s, &g_w, &h, &p));   /* nothing booked: nothing owed */
    /* An old save: Champion done, flag 1, read back from text as old builds wrote it. */
    s.a[5].set_given = 1;
    static char text[16384];
    acr_gen1_arena_write(&s, text, sizeof text);
    acr_gen1_arena r;
    EXPECT(acr_gen1_arena_read(&r, text));
    EXPECT(r.a[5].set_given == 1);
    EXPECT(acr_gen1_arena_late_prizes(&r, &g_w, &h, &p));
    EXPECT(p.prize_id == 13 && p.part_cat == ACR_GEN1_CAT_LEGS && h.owned[ACR_GEN1_CAT_LEGS][20] == 1);
    EXPECT(p.money == 0 && h.credits == 0);
    EXPECT(r.a[5].set_given == ACR_GEN1_ARENA_SET_PAID);
    EXPECT(!acr_gen1_arena_late_prizes(&r, &g_w, &h, &p));    /* once only */
    EXPECT(h.owned[ACR_GEN1_CAT_LEGS][20] == 1);
    /* The flag survives a save (2 stays 2). */
    acr_gen1_arena_write(&r, text, sizeof text);
    acr_gen1_arena r2;
    EXPECT(acr_gen1_arena_read(&r2, text) && r2.a[5].set_given == ACR_GEN1_ARENA_SET_PAID);
    /* Guest's flag 1 only moves on: its part always came. */
    acr_gen1_arena g;
    acr_gen1_arena_new(&g, &g_w);
    g.a[6].set_given = 1;
    EXPECT(!acr_gen1_arena_late_prizes(&g, &g_w, &h, &p));
    EXPECT(g.a[6].set_given == ACR_GEN1_ARENA_SET_PAID);
}

static void test_save_round_trip(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    s.timer = ACR_GEN1_ARENA_TIMER_NONE;
    s.stage = 39;
    acr_gen1_arena_result(&s, &g_w, 0, 30, 1, NULL);
    acr_gen1_arena_result(&s, &g_w, 0, 31, 0, NULL);
    static char text[16384];
    const size_t n = acr_gen1_arena_write(&s, text, sizeof text);
    EXPECT(n > 0 && n < sizeof text);
    acr_gen1_arena r;
    memset(&r, 0xAB, sizeof r);
    EXPECT(acr_gen1_arena_read(&r, text));
    EXPECT(memcmp(&r, &s, sizeof r) == 0);
    EXPECT(acr_gen1_arena_sync(&r, &g_w) == 0);
    /* A broken ladder (the player twice) is refused. */
    char *bad = strstr(text, "holder = [");
    EXPECT(bad != NULL);
    if (bad) { bad += 10; bad[0] = '2'; bad[1] = '5'; bad[2] = '5'; }
    acr_gen1_arena keep = r;
    EXPECT(!acr_gen1_arena_read(&r, text));
    EXPECT(memcmp(&r, &keep, sizeof r) == 0);
    EXPECT(!acr_gen1_arena_read(&r, "format = 9\n"));
    /* An import that lost an arena: that arena starts over. */
    r.a[2].places = 10;
    EXPECT(acr_gen1_arena_sync(&r, &g_w) == 1);
    EXPECT(r.a[2].places == 0);
}

/* Ravens beaten in Master of Arena's missions (as the MoA disc does it,
 * docs/ARENA.md): out of the list until the game is finished, then back
 * unbeaten (prizes paid as usual); Nine-Ball (1) leaves for good then; a
 * mission after the end takes no one out. */
static void test_mission_ravens(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    EXPECT(acr_gen1_arena_mission_kill(&s, 17));    /* a sub-arena Raven */
    EXPECT(acr_gen1_arena_mission_kill(&s, 14));    /* a ranked one */
    EXPECT(acr_gen1_arena_mission_kill(&s, 3));     /* one with a prize part (id 4) */
    EXPECT(!acr_gen1_arena_mission_kill(&s, 3));    /* already out */
    EXPECT(!acr_gen1_arena_mission_kill(&s, 50));   /* the player's place */
    EXPECT(!acr_gen1_arena_mission_kill(&s, 0));
    EXPECT(acr_gen1_arena_hidden_at(&s, 0, 17) && !acr_gen1_arena_hidden_at(&s, 0, 16));
    EXPECT(!acr_gen1_arena_hidden_at(&s, 0, 50));   /* the player */
    /* out of the list: not a challenge, not a fight, not a rematch */
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 17, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    EXPECT(!acr_gen1_arena_result(&s, &g_w, 0, 17, 1, &p));
    /* Climb as far as the list goes: the hidden three are carried up with
     * everyone else and end at the top, above the player. */
    climb(&s, 0, 1);
    EXPECT(acr_gen1_arena_rank(&s, 0) == 4);
    EXPECT(acr_gen1_arena_next_up(&s, 0, 4) == 0);
    int seen = 0;
    for (int r = 1; r <= 3; ++r) {
        const int d = acr_gen1_arena_holder(&s, 0, r);
        EXPECT(acr_gen1_arena_hidden_at(&s, 0, r) && !s.a[0].beaten[d - 1]);
        seen |= d == 3 ? 1 : d == 14 ? 2 : d == 17 ? 4 : 8;
    }
    EXPECT(seen == 7);
    EXPECT(s.a[0].beaten[0]);                       /* Nine-Ball was beaten on the way */
    EXPECT(!s.moa_cleared);
    /* The game is finished: the three come back unbeaten above the player,
     * Nine-Ball leaves the list. Only once. */
    EXPECT(acr_gen1_arena_game_end(&s));
    EXPECT(!acr_gen1_arena_game_end(&s));
    EXPECT(s.moa_cleared && s.a[0].hidden[0] && !s.a[0].hidden[2] && !s.a[0].hidden[13] && !s.a[0].hidden[16]);
    for (int r = 1; r <= s.a[0].places; ++r)
        if (acr_gen1_arena_holder(&s, 0, r) == 1) EXPECT(acr_gen1_arena_can_challenge(&s, 0, r, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    acr_gen1_hangar h;
    memset(&h, 0, sizeof h);
    int part_seen = 0;
    uint32_t money = 0;
    for (int guard = 0; guard < 3; ++guard) {
        EXPECT(acr_gen1_arena_can_challenge(&s, 0, acr_gen1_arena_rank(&s, 0) - 1, 0, 0) == ACR_GEN1_ARENA_OK);
        EXPECT(acr_gen1_arena_result(&s, &g_w, 0, acr_gen1_arena_rank(&s, 0) - 1, 1, &p));
        EXPECT(p.money > 0);                        /* a first win: paid */
        money += p.money;
        if (p.prize_id == 4) part_seen = 1;
        acr_gen1_arena_pay(&h, &p);
    }
    EXPECT(acr_gen1_arena_rank(&s, 0) == 1);
    EXPECT(part_seen && money == 1000u * (50 - 3) + 1000u * (50 - 14) + 1000u * (50 - 17));
    EXPECT((uint32_t)h.credits == money);
    /* after the end, a mission takes no one out */
    EXPECT(!acr_gen1_arena_mission_kill(&s, 20));
    EXPECT(!s.a[0].hidden[19]);
    /* the test switch still can */
    EXPECT(acr_gen1_arena_hide(&s, 0, 20) && s.a[0].hidden[19]);
    EXPECT(!acr_gen1_arena_hide(&s, 2, 1));         /* no such arena in the import */
    /* saved and read back */
    static char text[16384];
    acr_gen1_arena_write(&s, text, sizeof text);
    acr_gen1_arena r;
    EXPECT(acr_gen1_arena_read(&r, text));
    EXPECT(memcmp(&r, &s, sizeof r) == 0);
    /* a save from before (no hidden line): no one out; one from 2026-11-30
     * ("absent", 2 = given a default win): read as out of the list */
    char *line = strstr(text, "hidden = [");
    EXPECT(line != NULL);
    if (line) memcpy(line, "absent", 6);
    if (line) { char *v = strstr(line, "[") + 1; v[0] = '2'; }
    EXPECT(acr_gen1_arena_read(&r, text));
    EXPECT(r.a[0].hidden[0] == 1 && r.a[0].hidden[19] == 1 && r.a[0].hidden[1] == 0);
    if (line) line[0] = 'X';
    EXPECT(acr_gen1_arena_read(&r, text));
    EXPECT(r.a[0].hidden[0] == 0 && r.a[0].hidden[19] == 0);
}

/* MoA's step from the sub arena into MoA ARENA with Ravens out of the list
 * between: they move up above the player. */
static void test_mission_ravens_sub_step(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    EXPECT(acr_gen1_arena_mission_kill(&s, 16) && acr_gen1_arena_mission_kill(&s, 15));
    climb(&s, 0, 17);
    EXPECT(acr_gen1_arena_rank(&s, 0) == 17);
    EXPECT(acr_gen1_arena_sub_done(&s));             /* only a hidden one above in the sub arena */
    EXPECT(acr_gen1_arena_next_up(&s, 0, 17) == 14);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 14, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 13, 0, 0) == ACR_GEN1_ARENA_NEXT_ONLY);
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 14, 1, &p));
    EXPECT(p.new_rank == 16 && acr_gen1_arena_rank(&s, 0) == 16);
    EXPECT(acr_gen1_arena_holder(&s, 0, 14) == 15 || acr_gen1_arena_holder(&s, 0, 14) == 16);
    EXPECT(acr_gen1_arena_hidden_at(&s, 0, 14) && acr_gen1_arena_hidden_at(&s, 0, 15));
    EXPECT(acr_gen1_arena_holder(&s, 0, 17) == 14);  /* the beaten one: the player's old place */
    EXPECT(acr_gen1_arena_game_end(&s));
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 15, 0, 0) == ACR_GEN1_ARENA_OK);   /* back, just above */
}

/* Project Phantasma's arena (9) as the main Arena: open from the start,
 * one list (no sub arena); Master of Arena's main ladder opens once it's
 * topped; its prizes 23-31 are Phantasma's parts. */
static void test_phantasma(void) {
    static acr_gen1_rogue_foe save_foe[200];
    const acr_gen1_arena_world save_w = g_w;
    memcpy(save_foe, g_foe, sizeof g_foe);
    add_arena(ACR_GEN1_ARENA_PP, 50);
    for (int i = 0; i < g_w.foes; ++i)
        if (g_foe[i].arena == ACR_GEN1_ARENA_PP && g_foe[i].rank == 1) g_foe[i].prize_part = 23;   /* WA-Finger */
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    EXPECT(s.a[ACR_GEN1_ARENA_PP].places == 50);
    EXPECT(acr_gen1_arena_open(&s, ACR_GEN1_ARENA_PP) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_open(&s, ACR_GEN1_ARENA_MOA) == ACR_GEN1_ARENA_LOCKED);
    EXPECT(!acr_gen1_arena_is_sub(ACR_GEN1_ARENA_PP, 40));
    /* no sub arena to clear, but ranked: only rank 49 from 50 */
    EXPECT(acr_gen1_arena_can_challenge(&s, ACR_GEN1_ARENA_PP, 49, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, ACR_GEN1_ARENA_PP, 20, 0, 0) == ACR_GEN1_ARENA_NEXT_ONLY);
    climb(&s, ACR_GEN1_ARENA_PP, 2);
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, ACR_GEN1_ARENA_PP, 1, 1, &p));
    EXPECT(acr_gen1_arena_rank(&s, ACR_GEN1_ARENA_PP) == 1);
    EXPECT(p.prize_id == 23 && p.part_cat == ACR_GEN1_CAT_HAND && p.part_index == 20);
    EXPECT(acr_gen1_arena_open(&s, ACR_GEN1_ARENA_MOA) == ACR_GEN1_ARENA_OK);
    int cat, ix;
    EXPECT(acr_gen1_arena_prize_part(31, &cat, &ix) && cat == ACR_GEN1_CAT_GENERATOR && ix == 7);   /* GBX-TL */
    EXPECT(acr_gen1_arena_prize_part(29, &cat, &ix) && cat == ACR_GEN1_CAT_BACK && ix == 15);       /* M118-TD */
    EXPECT(acr_gen1_arena_prize_part(30, &cat, &ix) && cat == ACR_GEN1_CAT_BACK && ix == 35);       /* WC-SPGUN */
    EXPECT(!strcmp(acr_gen1_arena_name(ACR_GEN1_ARENA_PP), "PP ARENA"));
    /* the standings round-trip with arena 9 in them */
    static char text[40000];
    acr_gen1_arena_write(&s, text, sizeof text);
    acr_gen1_arena r;
    EXPECT(acr_gen1_arena_read(&r, text) && acr_gen1_arena_rank(&r, ACR_GEN1_ARENA_PP) == 1);
    g_w = save_w;
    memcpy(g_foe, save_foe, sizeof g_foe);
}

/* [Gen2] Armored Core 2's arena (roadmap step 4; rules in acr_gen1_arena.h,
 * read off the AC2 disc's arena code): the next rank only, a win swaps the
 * two places, no rematches, the prize on the first win; a Raven missing from
 * the import is out of the list and the next one up is fought instead. */
static void test_ac2_arena(void) {
    static acr_gen1_rogue_foe save_foe[200];
    const acr_gen1_arena_world save_w = g_w;
    memcpy(save_foe, g_foe, sizeof g_foe);
    add_arena(ACR_GEN1_ARENA_AC2, 50);
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    const int a = ACR_GEN1_ARENA_AC2;
    EXPECT(s.a[a].places == 50);
    EXPECT(!strcmp(acr_gen1_arena_name(a), "AC2 ARENA"));
    EXPECT(acr_gen1_arena_open(&s, a) == ACR_GEN1_ARENA_OK);   /* open from the start */
    EXPECT(acr_gen1_arena_rank(&s, a) == 50);
    EXPECT(acr_gen1_arena_can_challenge(&s, a, 49, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_can_challenge(&s, a, 48, 0, 0) == ACR_GEN1_ARENA_NEXT_ONLY);
    /* a loss: nothing moves */
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, a, 49, 0, &p) && !p.won && acr_gen1_arena_rank(&s, a) == 50);
    /* a win: the two swap places, the prize is paid */
    EXPECT(acr_gen1_arena_result(&s, &g_w, a, 49, 1, &p) && p.won && p.new_rank == 49 && p.money == 1000);
    EXPECT(acr_gen1_arena_holder(&s, a, 50) == 49);
    EXPECT(acr_gen1_arena_defeated(&s, a, 50));
    /* no rematch of a beaten Raven below */
    EXPECT(!acr_gen1_arena_is_rematch(&s, a, 50));
    EXPECT(acr_gen1_arena_can_challenge(&s, a, 50, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    EXPECT(!acr_gen1_arena_result(&s, &g_w, a, 50, 1, &p));
    /* rank 13 missing from the import: out of the list, 12 is next from 14 */
    acr_gen1_arena_hide(&s, a, 13);
    climb(&s, a, 14);
    EXPECT(acr_gen1_arena_rank(&s, a) == 14);
    EXPECT(acr_gen1_arena_can_challenge(&s, a, 13, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    EXPECT(acr_gen1_arena_can_challenge(&s, a, 12, 0, 0) == ACR_GEN1_ARENA_OK);
    EXPECT(acr_gen1_arena_result(&s, &g_w, a, 12, 1, &p) && p.new_rank == 12);
    EXPECT(acr_gen1_arena_holder(&s, a, 13) == 13);   /* he stays where he was */
    EXPECT(acr_gen1_arena_holder(&s, a, 14) == 12);   /* the beaten one takes your old place */
    climb(&s, a, 1);
    EXPECT(acr_gen1_arena_rank(&s, a) == 1 && s.a[a].best == 1);
    /* every place still holds one opponent, and the standings round-trip */
    static char text[40000];
    acr_gen1_arena_write(&s, text, sizeof text);
    acr_gen1_arena r;
    EXPECT(acr_gen1_arena_read(&r, text) && acr_gen1_arena_rank(&r, a) == 1 && r.a[a].hidden[12]);
    /* an older save (no AC2 arena) gets a fresh one */
    acr_gen1_arena old;
    acr_gen1_arena_new(&old, &save_w);
    acr_gen1_arena_write(&old, text, sizeof text);
    EXPECT(acr_gen1_arena_read(&r, text) && r.a[a].places == 0);
    EXPECT(acr_gen1_arena_sync(&r, &g_w) >= 1 && r.a[a].places == 50 && acr_gen1_arena_rank(&r, a) == 50);
    g_w = save_w;
    memcpy(g_foe, save_foe, sizeof g_foe);
}

/* The owner's save (2026-12-09): MoA ARENA climbed to the top straight from
 * the sub arena's bottom (every arena open: the platform lets rank 15 be
 * challenged from anywhere in the sub arena). The sub arena's 34 unbeaten
 * opponents end up below the player; they must stay open challenges. */
static void test_sub_left_behind(void) {
    acr_gen1_arena s;
    acr_gen1_arena_new(&s, &g_w);
    acr_gen1_arena_payout p;
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 15, 1, &p));   /* the step from 50 into rank 15 */
    EXPECT(acr_gen1_arena_rank(&s, 0) == 15 && acr_gen1_arena_holder(&s, 0, 50) == 15);
    for (int guard = 0; guard < 20 && acr_gen1_arena_rank(&s, 0) > 1; ++guard)
        EXPECT(acr_gen1_arena_result(&s, &g_w, 0, acr_gen1_arena_rank(&s, 0) - 1, 1, NULL));
    EXPECT(acr_gen1_arena_rank(&s, 0) == 1);
    /* The broken state as reported: ranks 16-49 unbeaten, 50 the main-arena pilot. */
    for (int r = 16; r <= 49; ++r) {
        EXPECT(!acr_gen1_arena_defeated(&s, 0, r));
        EXPECT(acr_gen1_arena_is_sub_left(&s, 0, r));
        EXPECT(!acr_gen1_arena_is_rematch(&s, 0, r));
        EXPECT(acr_gen1_arena_can_challenge(&s, 0, r, 0, 0) == ACR_GEN1_ARENA_OK);
    }
    EXPECT(!acr_gen1_arena_is_sub_left(&s, 0, 50) && acr_gen1_arena_is_rematch(&s, 0, 50));
    EXPECT(!acr_gen1_arena_is_sub_left(&s, 0, 10));          /* MoA ARENA below you: rematches only */
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 30, 0, ACR_GEN1_FAIL_WEIGHT) == ACR_GEN1_ARENA_INCOMPLETE);
    /* A loss: counted, nothing moves. */
    const acr_gen1_arena_ladder before = s.a[0];
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 30, 0, &p));
    EXPECT(!p.won && !p.rematch && s.a[0].losses == before.losses + 1);
    /* A win: first-win money, DEFEATED, nobody moves. */
    const int disc = acr_gen1_arena_holder(&s, 0, 30);
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 30, 1, &p));
    EXPECT(p.won && !p.rematch && p.old_rank == 1 && p.new_rank == 1);
    EXPECT(p.money == 1000u * (unsigned)(50 - disc));
    EXPECT(memcmp(s.a[0].holder, before.holder, sizeof before.holder) == 0);
    EXPECT(s.a[0].best == 1 && acr_gen1_arena_rank(&s, 0) == 1);
    EXPECT(acr_gen1_arena_defeated(&s, 0, 30) && acr_gen1_arena_is_rematch(&s, 0, 30));
    EXPECT(!acr_gen1_arena_is_sub_left(&s, 0, 30));
    /* Again: a rematch now, nothing paid. */
    EXPECT(acr_gen1_arena_result(&s, &g_w, 0, 30, 1, &p));
    EXPECT(p.rematch && p.money == 0);
    /* A sub-arena Raven out of the list (a mission) can't be fought. */
    EXPECT(acr_gen1_arena_hide(&s, 0, acr_gen1_arena_holder(&s, 0, 20)));
    EXPECT(!acr_gen1_arena_is_sub_left(&s, 0, 20));
    EXPECT(acr_gen1_arena_can_challenge(&s, 0, 20, 0, 0) == ACR_GEN1_ARENA_REFERENCE);
    EXPECT(!acr_gen1_arena_result(&s, &g_w, 0, 20, 1, &p));
    /* All the rest beaten: every sub-arena opponent DEFEATED, still one ladder. */
    for (int r = 16; r <= 49; ++r)
        if (acr_gen1_arena_is_sub_left(&s, 0, r)) EXPECT(acr_gen1_arena_result(&s, &g_w, 0, r, 1, NULL));
    for (int r = 16; r <= 50; ++r) EXPECT(!acr_gen1_arena_is_sub_left(&s, 0, r));
    EXPECT(acr_gen1_arena_rank(&s, 0) == 1);
    /* The save keeps it (a reload of such a save recovers with no change to the file). */
    char buf[8192];
    EXPECT(acr_gen1_arena_write(&s, buf, sizeof buf) < sizeof buf);
    acr_gen1_arena t;
    acr_gen1_arena_new(&t, &g_w);
    EXPECT(acr_gen1_arena_read(&t, buf) && memcmp(&t.a[0], &s.a[0], sizeof s.a[0]) == 0);
}

int main(void) {
    make_world();
    test_phantasma();
    test_new();
    test_challenge_rules();
    test_sub_never_strands();
    test_rematch();
    test_prizes();
    test_second_win_no_part();
    test_leg_arena_and_champion();
    test_late_champion_prize();
    test_save_round_trip();
    test_mission_ravens();
    test_mission_ravens_sub_step();
    test_sub_left_behind();
    test_ac2_arena();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 arena: all passed\n");
    return 0;
}
