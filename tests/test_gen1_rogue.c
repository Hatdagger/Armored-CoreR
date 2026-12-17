/* Rogue Arena run rules. Made-up parts, prices and opponents only (no game
 * data in the repo); the fitting flags are the Master of Arena index rules. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_rogue.h"
#include "acr_gen1_rogue_mod.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

#include "gen1_rogue_fixture.h"

static void test_lineup(void) {
    const acr_gen1_rogue_world w = world();
    for (uint64_t seed = 1; seed < 200; ++seed) {
        acr_gen1_rogue_pick l[ACR_GEN1_ROGUE_SLOTS];
        EXPECT(acr_gen1_rogue_lineup(&w, seed, l) == ACR_GEN1_ROGUE_SLOTS);
        EXPECT(l[0].kind == ACR_GEN1_ROGUE_PLAYER);
        for (int i = 1; i < ACR_GEN1_ROGUE_SLOTS; ++i) {
            const acr_gen1_rogue_foe *f = acr_gen1_rogue_find(&w, l[i].arena, l[i].rank);
            EXPECT(f != NULL);
            if (!f) continue;
            EXPECT(!(f->arena == 0 && f->rank == 1));               /* Nine-Ball sits out */
            const int rank = ACR_GEN1_ROGUE_SLOTS - i;
            if (rank > 25) EXPECT(!f->karasawa);                     /* AC1Recomp's 49 + 1 rules */
            if (rank > 20) EXPECT(f->ai.rebel == 0);
            for (int j = 1; j < i; ++j) EXPECT(!(l[j].arena == l[i].arena && l[j].rank == l[i].rank));
        }
    }
    /* One seed, one ladder. */
    acr_gen1_rogue_pick a[ACR_GEN1_ROGUE_SLOTS], b[ACR_GEN1_ROGUE_SLOTS];
    acr_gen1_rogue_lineup(&w, 42, a);
    acr_gen1_rogue_lineup(&w, 42, b);
    EXPECT(!memcmp(a, b, sizeof a));
}

static void test_start_ac(void) {
    const acr_gen1_rogue_world w = world();
    for (uint64_t seed = 1; seed < 100; ++seed) {
        acr_gen1_rogue r;
        EXPECT(acr_gen1_rogue_new(&r, &w, seed, "RAVEN", "TEST"));
        EXPECT(r.hangar.credits == 0 && r.wins == 0);
        EXPECT(acr_gen1_rogue_check(&r, &g_cat) == 0);
        const uint8_t arms = r.hangar.fitted[ACR_GEN1_SLOT_ARMS], hand = r.hangar.fitted[ACR_GEN1_SLOT_HAND];
        EXPECT(arms >= 12 || (hand != ACR_GEN1_NO_PART && g_info.attack[ACR_GEN1_CAT_HAND][hand] > 0));
        EXPECT(!strcmp(r.hangar.pilot_name, "RAVEN"));
    }
}

static void test_prizes(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 1234, "RAVEN", ""));
    EXPECT(!acr_gen1_rogue_prize_due(&r));
    acr_gen1_rogue_won(&r);
    EXPECT(r.wins == 1 && r.hangar.credits == 1 && acr_gen1_rogue_prize_due(&r));
    acr_gen1_rogue_offer o[3], o2[3];
    const int n = acr_gen1_rogue_offers(&r, &w, o);
    EXPECT(n >= 1 && n <= 3);
    EXPECT(acr_gen1_rogue_offers(&r, &w, o2) == n && !memcmp(o, o2, sizeof o[0] * (size_t)n));   /* reopens the same */
    for (int i = 0; i < n; ++i) {
        if (o[i].kind != ACR_GEN1_OFFER_PART) continue;
        EXPECT(!r.hangar.owned[o[i].cat][o[i].index]);
        EXPECT(!(o[i].cat == ACR_GEN1_CAT_BACK && (g_info.flags[ACR_GEN1_CAT_BACK][o[i].index] &
                                                   (ACR_GEN1_ROGUE_RADAR | ACR_GEN1_ROGUE_STEALTH))));
        EXPECT(o[i].band == (o[i].cost <= 2 ? 0 : o[i].cost <= 4 ? 1 : 2));
    }
    /* RE-ROLL: 1 P, once per screen, different offers. */
    EXPECT(acr_gen1_rogue_reroll(&r));
    EXPECT(r.hangar.credits == 0 && !acr_gen1_rogue_can_reroll(&r));
    const int n2 = acr_gen1_rogue_offers(&r, &w, o2);
    EXPECT(n2 >= 1);
    /* PASS: +1 P, the screen is done. */
    acr_gen1_rogue_pass(&r);
    EXPECT(r.hangar.credits == 1 && !acr_gen1_rogue_prize_due(&r));
    /* Earn enough for a cheap part, take it into the AC. */
    for (int k = 0; k < 6; ++k) { acr_gen1_rogue_won(&r); acr_gen1_rogue_pass(&r); }
    acr_gen1_rogue_won(&r);
    const int m = acr_gen1_rogue_offers(&r, &w, o);
    int took = 0;
    for (int i = 0; i < m && !took; ++i) {
        if (o[i].kind != ACR_GEN1_OFFER_PART || (int32_t)o[i].cost > r.hangar.credits) continue;
        const int32_t before = r.hangar.credits;
        EXPECT(acr_gen1_rogue_take(&r, &w, &o[i], 0));
        EXPECT(r.hangar.credits == before - o[i].cost);
        EXPECT(r.hangar.fitted[o[i].put_slot[0]] == o[i].index);
        EXPECT(r.hangar.owned[o[i].cat][o[i].index] >= 1);
        EXPECT(acr_gen1_rogue_check(&r, &g_cat) == 0);
        took = 1;
    }
    EXPECT(took);
    /* Save for later, then SWAP PARTS. */
    acr_gen1_rogue_won(&r);
    const int m2 = acr_gen1_rogue_offers(&r, &w, o);
    for (int i = 0; i < m2; ++i) {
        if (o[i].kind != ACR_GEN1_OFFER_PART || (int32_t)o[i].cost > r.hangar.credits) continue;
        EXPECT(acr_gen1_rogue_take(&r, &w, &o[i], -1));
        EXPECT(r.saved_n == 1 && r.saved[0][0] == o[i].cat && r.saved[0][1] == o[i].index);
        acr_gen1_rogue_offer s;
        if (acr_gen1_rogue_saved_fit(&r, &w, 0, &s)) {
            EXPECT(acr_gen1_rogue_swap(&r, &w, 0, 0));
            EXPECT(r.saved_n == 0 && r.hangar.fitted[s.put_slot[0]] == o[i].index);
        }
        break;
    }
}

static void test_retry_ghost(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 99, "RAVEN", "FIRST"));
    const acr_gen1_rogue_pick ladder[ACR_GEN1_ROGUE_SLOTS];
    memcpy((void *)ladder, r.slot, sizeof r.slot);
    uint8_t lost_build[ACR_GEN1_SLOT_COUNT];
    for (int k = 0; k < 5; ++k) { acr_gen1_rogue_won(&r); acr_gen1_rogue_pass(&r); }
    memcpy(lost_build, r.hangar.fitted, sizeof lost_build);
    acr_gen1_rogue_lost(&r);
    EXPECT(r.over);
    EXPECT(acr_gen1_rogue_retry(&r, &w));
    EXPECT(!r.over && r.wins == 0 && r.attempt == 1 && r.hangar.credits == 0 && r.best == 5);
    EXPECT(r.ghosts == 1);
    /* The ghost holds rank 45 (slot 5); the old rank 49 left; ranks below moved down. */
    EXPECT(r.slot[5].kind == ACR_GEN1_ROGUE_GHOST);
    for (int i = 1; i < 5; ++i) EXPECT(!memcmp(&r.slot[i], &ladder[i + 1], sizeof r.slot[i]));
    for (int i = 6; i < ACR_GEN1_ROGUE_SLOTS; ++i) EXPECT(!memcmp(&r.slot[i], &ladder[i], sizeof r.slot[i]));
    acr_gen1_rogue_foe g;
    EXPECT(acr_gen1_rogue_rung(&r, &w, &r.slot[5], &g));
    EXPECT(!memcmp(g.parts, lost_build, sizeof lost_build) && !strcmp(g.ac, "FIRST"));
    /* The run file keeps it all. */
    static char text[16384];
    const size_t len = acr_gen1_rogue_write(&r, text, sizeof text);
    EXPECT(len > 0 && len < sizeof text);
    acr_gen1_rogue back;
    memset(&back, 0, sizeof back);
    back.hangar = r.hangar;
    EXPECT(acr_gen1_rogue_read(&back, text));
    EXPECT(back.seed == r.seed && back.attempt == r.attempt && back.best == r.best && back.ghosts == r.ghosts);
    EXPECT(!memcmp(back.slot, r.slot, sizeof r.slot));
    EXPECT(!memcmp(&back.ghost[r.slot[5].rank], &r.ghost[r.slot[5].rank], sizeof r.ghost[0]));
}

static void test_clear(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 5, "RAVEN", ""));
    for (int k = 0; k < ACR_GEN1_ROGUE_SLOTS - 1; ++k) {
        EXPECT(acr_gen1_rogue_next_pick(&r) != NULL);
        acr_gen1_rogue_won(&r);
        if (acr_gen1_rogue_prize_due(&r)) acr_gen1_rogue_pass(&r);
    }
    EXPECT(r.cleared && r.wins == ACR_GEN1_ROGUE_SLOTS - 1 && !acr_gen1_rogue_next_pick(&r));
    EXPECT(acr_gen1_rogue_belt(r.wins) == 10 && acr_gen1_rogue_belt(0) == 0);
}

/* A run file from the 19 + 1 ladder (before 2026-12-15): its 19 opponents
 * become ranks 19-1, the player keeps their rank, ranks 49-20 are drawn. */
static void test_widen(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 77, "RAVEN", "OLD"));
    for (int k = 0; k < 3; ++k) { acr_gen1_rogue_won(&r); acr_gen1_rogue_restock(&r, &w); acr_gen1_rogue_prep_done(&r); }
    static char text[16384];
    EXPECT(acr_gen1_rogue_write(&r, text, sizeof text) > 0);
    /* Cut the ladder line down to 20 rungs, as the old files had: the
     * player and the top 19 of this ladder stand in for an old one. */
    char *lad = strstr(text, "\nladder");
    EXPECT(lad != NULL);
    if (!lad) return;
    char *eol = strchr(lad + 1, '\n');
    char line[512];
    int n = snprintf(line, sizeof line, "\nladder = [%d, %d, %d", r.slot[0].kind, r.slot[0].arena, r.slot[0].rank);
    for (int i = ACR_GEN1_ROGUE_SLOTS - 19; i < ACR_GEN1_ROGUE_SLOTS; ++i)
        n += snprintf(line + n, sizeof line - (size_t)n, ", %d, %d, %d", r.slot[i].kind, r.slot[i].arena, r.slot[i].rank);
    snprintf(line + n, sizeof line - (size_t)n, "]");
    static char old[16384];
    snprintf(old, sizeof old, "%.*s%s%s", (int)(lad - text), text, line, eol ? eol : "");
    acr_gen1_rogue back;
    memset(&back, 0, sizeof back);
    back.hangar = r.hangar;
    EXPECT(acr_gen1_rogue_read(&back, old));
    EXPECT(back.widen_pending && back.wins == 33 && back.prize_wins == 33 && back.stocked == 33);
    EXPECT(ACR_GEN1_ROGUE_SLOTS - back.wins == 17);                       /* old rank 17 kept */
    for (int i = 0; i < back.shop_n; ++i) EXPECT(back.shop[i].batch > 30);
    EXPECT(acr_gen1_rogue_widen(&back, &w) && !back.widen_pending);
    for (int i = 1; i < ACR_GEN1_ROGUE_SLOTS; ++i) {
        EXPECT(back.slot[i].kind == ACR_GEN1_ROGUE_FOE && acr_gen1_rogue_find(&w, back.slot[i].arena, back.slot[i].rank));
        for (int j = 1; j < i; ++j) EXPECT(!(back.slot[j].arena == back.slot[i].arena && back.slot[j].rank == back.slot[i].rank));
    }
    for (int i = ACR_GEN1_ROGUE_SLOTS - 19; i < ACR_GEN1_ROGUE_SLOTS; ++i) EXPECT(!memcmp(&back.slot[i], &r.slot[i], sizeof r.slot[i]));
    EXPECT(acr_gen1_rogue_next_pick(&back) == &back.slot[34]);
    /* Written again, it is a 49 + 1 file. */
    EXPECT(acr_gen1_rogue_write(&back, text, sizeof text) > 0);
    acr_gen1_rogue again;
    memset(&again, 0, sizeof again);
    again.hangar = back.hangar;
    EXPECT(acr_gen1_rogue_read(&again, text) && !again.widen_pending && !memcmp(again.slot, back.slot, sizeof back.slot));
}

/* Bonus rounds (owner, 2026-12-15): after ranks 40, 30, 20, 10; mild tier
 * first; upgrades fit the build and stack; they go into the run file. */
static void test_bonus(void) {
    EXPECT(acr_gen1_rogue_bonus_at(50, 10) == 0 && acr_gen1_rogue_bonus_at(50, 20) == 1 &&
           acr_gen1_rogue_bonus_at(50, 30) == 2 && acr_gen1_rogue_bonus_at(50, 40) == 3);
    EXPECT(acr_gen1_rogue_bonus_at(50, 9) == -1 && acr_gen1_rogue_bonus_at(50, 0) == -1 && acr_gen1_rogue_bonus_at(50, 49) == -1);
    EXPECT(acr_gen1_rogue_bonus_at(20, 4) == 0 && acr_gen1_rogue_bonus_at(20, 16) == 3 && acr_gen1_rogue_bonus_at(20, 5) == -1);
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 31, "RAVEN", "B"));
    r.start_pending = 0;
    for (int k = 0; k < 10; ++k) { EXPECT(acr_gen1_rogue_bonus_due(&r) == -1); acr_gen1_rogue_won(&r); }
    EXPECT(acr_gen1_rogue_bonus_due(&r) == 0);
    acr_gen1_rogue_pick foes[2];
    EXPECT(acr_gen1_rogue_bonus_foes(&w, r.seed, 0, r.attempt, r.slot, ACR_GEN1_ROGUE_SLOTS, 1, r.wins, 2, foes) == 2);
    EXPECT(!(foes[0].arena == foes[1].arena && foes[0].rank == foes[1].rank));
    for (int i = 0; i < ACR_GEN1_ROGUE_SLOTS; ++i)
        for (int j = 0; j < 2; ++j) EXPECT(!(r.slot[i].kind == ACR_GEN1_ROGUE_FOE && r.slot[i].arena == foes[j].arena && r.slot[i].rank == foes[j].rank));
    /* a gun-only build: no missile or blade upgrade */
    const unsigned gun = ACR_GEN1_TRAIT_GUN | ACR_GEN1_TRAIT_AMMO | ACR_GEN1_TRAIT_IMPACT;
    const int b0 = acr_gen1_rogue_bonus_over(&r, 0, 1, gun);
    EXPECT(b0 >= 0 && b0 < ACR_GEN1_BOON_TIER2 && b0 != ACR_GEN1_BOON_MISSILE && r.boons[b0] == 1 && r.boon_last == b0);
    EXPECT(acr_gen1_rogue_bonus_due(&r) == -1 && (r.bonus_done & 1));
    for (int s = 0; s < 300; ++s) {
        uint8_t lv[ACR_GEN1_BOON_COUNT] = { 0 };
        const int m = acr_gen1_boon_draw((uint64_t)s * 77, 0, gun, lv);
        EXPECT(m >= 0 && m < ACR_GEN1_BOON_TIER2 && m != ACR_GEN1_BOON_MISSILE);
        const int t = acr_gen1_boon_draw((uint64_t)s * 77, 1, gun, lv);
        EXPECT(t >= ACR_GEN1_BOON_TIER2 && t != ACR_GEN1_BOON_BLADE_WAVE);
    }
    {   /* once only: unlimited energy and the blade beam */
        uint8_t lv[ACR_GEN1_BOON_COUNT] = { 0 };
        lv[ACR_GEN1_BOON_UNLIMITED_EN] = 1; lv[ACR_GEN1_BOON_BLADE_WAVE] = 1;
        for (int s = 0; s < 100; ++s) {
            const int t = acr_gen1_boon_draw((uint64_t)s, 1, ACR_GEN1_TRAIT_BLADE | gun, lv);
            EXPECT(t != ACR_GEN1_BOON_UNLIMITED_EN && t != ACR_GEN1_BOON_BLADE_WAVE);
        }
    }
    /* a lost round: done, nothing given */
    for (int k = 0; k < 10; ++k) acr_gen1_rogue_won(&r);
    EXPECT(acr_gen1_rogue_bonus_due(&r) == 1);
    uint8_t before[ACR_GEN1_BOON_COUNT];
    memcpy(before, r.boons, sizeof before);
    EXPECT(acr_gen1_rogue_bonus_over(&r, 1, 0, gun) == -1 && !memcmp(before, r.boons, sizeof before));
    EXPECT(acr_gen1_rogue_bonus_due(&r) == -1);
    /* the run file keeps them */
    static char text[16384];
    EXPECT(acr_gen1_rogue_write(&r, text, sizeof text) > 0);
    acr_gen1_rogue back;
    memset(&back, 0, sizeof back);
    back.hangar = r.hangar;
    EXPECT(acr_gen1_rogue_read(&back, text) && back.bonus_done == r.bonus_done && !memcmp(back.boons, r.boons, sizeof r.boons));
    /* stacking: applied to a weapon and the def */
    acr_gen1_weapon wpn;
    memset(&wpn, 0, sizeof wpn);
    wpn.kind = ACR_GEN1_MISSILE; wpn.ammo = 40; wpn.interval = 30; wpn.volley_a = 2; wpn.max_locks = 2; wpn.lock_value = 100; wpn.lock_ticks = 20;
    uint8_t lv[ACR_GEN1_BOON_COUNT] = { 0 };
    lv[ACR_GEN1_BOON_AMMO] = 1; lv[ACR_GEN1_BOON_AMMO_BIG] = 1; lv[ACR_GEN1_BOON_MISSILE] = 2; lv[ACR_GEN1_BOON_RATE] = 1; lv[ACR_GEN1_BOON_FCS] = 1;
    acr_gen1_boon_weapon(&wpn, lv);
    EXPECT(wpn.ammo == 100 && wpn.volley_a == 4 && wpn.free_missiles == 2 && wpn.interval == 26 && wpn.max_locks == 3 && wpn.lock_ticks == 16);
    acr_gen1_ac_def d;
    memset(&d, 0, sizeof d);
    d.stats.refill_standing = 100; d.motion.boost_max = 1000; d.motion.axis_step_max = 75;
    memset(lv, 0, sizeof lv);
    lv[ACR_GEN1_BOON_RECHARGE] = 2; lv[ACR_GEN1_BOON_BOOST_BIG] = 1; lv[ACR_GEN1_BOON_UNLIMITED_EN] = 1;
    acr_gen1_boon_def(&d, lv);
    EXPECT(d.stats.refill_standing == 200 && d.motion.boost_max == 2000 && d.motion.axis_step_max == 225 && d.full_energy);
    /* a Retry starts them over */
    acr_gen1_rogue_lost(&r);
    EXPECT(acr_gen1_rogue_retry(&r, &w) && !acr_gen1_boon_any(r.boons) && !r.bonus_done);
}

static void test_misc(void) {
    EXPECT(acr_gen1_rogue_price(10800) == 1 && acr_gen1_rogue_price(500000) == 7 && acr_gen1_rogue_price(48000) == 4);
    EXPECT(acr_gen1_rogue_seed_from_text("00000000000000FF") == 255);
    EXPECT(acr_gen1_rogue_seed_from_text("RAVEN") == acr_gen1_rogue_seed_from_text("RAVEN"));
}

/* 2026-12-02: pick 1 of 3, the preparation shop, storage, selling. */
static void test_prep(void) {
    const acr_gen1_rogue_world w = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &w, 4321, "RAVEN", "TEST"));
    EXPECT(r.start_pending);
    uint8_t ch[3][ACR_GEN1_SLOT_COUNT];
    acr_gen1_rogue_start_choices(&w, r.start_seed, ch);
    EXPECT(!memcmp(ch[0], r.hangar.fitted, sizeof ch[0]));            /* choice 0 = what it starts with */
    EXPECT(memcmp(ch[0], ch[1], sizeof ch[0]) && memcmp(ch[1], ch[2], sizeof ch[0]));
    EXPECT(acr_gen1_rogue_pick_start(&r, &w, 2));
    EXPECT(!r.start_pending && !memcmp(ch[2], r.hangar.fitted, sizeof ch[2]));
    EXPECT(acr_gen1_rogue_check(&r, &g_cat) == 0 && !strcmp(r.hangar.pilot_name, "RAVEN"));
    EXPECT(!acr_gen1_rogue_pick_start(&r, &w, 1));                     /* once */
    /* Wins stock the shop; buying puts parts in storage, not on the AC. */
    for (int k = 0; k < 6; ++k) acr_gen1_rogue_won(&r);
    acr_gen1_rogue_restock(&r, &w);
    EXPECT(r.stocked == 6 && r.shop_n > 3 && r.shop_n <= ACR_GEN1_ROGUE_SHOP_MAX);
    for (int i = 1; i < r.shop_n; ++i) EXPECT(r.shop[i - 1].cost <= r.shop[i].cost);   /* price order */
    uint8_t before[ACR_GEN1_SLOT_COUNT];
    memcpy(before, r.hangar.fitted, sizeof before);
    int bought = -1;
    for (int i = 0; i < r.shop_n && bought < 0; ++i)
        if (r.shop[i].kind == ACR_GEN1_OFFER_PART && r.shop[i].cost <= r.hangar.credits) bought = i;
    EXPECT(bought >= 0);
    if (bought >= 0) {
        const acr_gen1_rogue_ware s = r.shop[bought];
        const int32_t p = r.hangar.credits;
        const int n = r.shop_n;
        EXPECT(acr_gen1_rogue_buy(&r, &w, bought));
        EXPECT(r.hangar.credits == p - s.cost && r.shop_n == n - 1);
        EXPECT(!memcmp(before, r.hangar.fitted, sizeof before));
        uint8_t sp[64][2];
        const int ns = acr_gen1_rogue_spares(&r, sp, 64);
        int found = 0;
        for (int i = 0; i < ns; ++i) found |= sp[i][0] == s.cat && sp[i][1] == s.index;
        EXPECT(found);
        /* Equip it from storage: what comes off stays in storage. */
        acr_gen1_rogue_offer o;
        if (acr_gen1_rogue_spare_fit(&r, &w, s.cat, s.index, &o)) {
            EXPECT(acr_gen1_rogue_spare_equip(&r, &w, s.cat, s.index, 0));
            int s2 = 0;
            for (int q = 0; q < ACR_GEN1_SLOT_COUNT; ++q) if (o.put_lost[0] & (1u << q)) s2 += before[q] != ACR_GEN1_NO_PART;
            EXPECT(acr_gen1_rogue_spares(&r, sp, 64) == ns - 1 + s2);
        }
        /* Sell whatever is spare. */
        const int ns2 = acr_gen1_rogue_spares(&r, sp, 64);
        if (ns2) {
            const int32_t c0 = r.hangar.credits;
            EXPECT(acr_gen1_rogue_sell(&r, &w, sp[0][0], sp[0][1]));
            EXPECT(r.hangar.credits == c0 + (int32_t)acr_gen1_rogue_sell_price(&w, sp[0][0], sp[0][1]));
            EXPECT(acr_gen1_rogue_spares(&r, sp, 64) == ns2 - 1);
        }
        EXPECT(!acr_gen1_rogue_sell(&r, &w, ACR_GEN1_CAT_CORE, r.hangar.fitted[ACR_GEN1_SLOT_CORE]) ||
               acr_gen1_spare_copies(&r.hangar, ACR_GEN1_CAT_CORE, r.hangar.fitted[ACR_GEN1_SLOT_CORE]) == 0);
    }
    /* Re-roll once per win; READY ends the preparation. */
    EXPECT(acr_gen1_rogue_prize_due(&r));
    if (r.hangar.credits >= 1) { EXPECT(acr_gen1_rogue_shop_reroll(&r, &w)); EXPECT(!acr_gen1_rogue_shop_can_reroll(&r)); }
    acr_gen1_rogue_prep_done(&r);
    EXPECT(!acr_gen1_rogue_prize_due(&r));
    /* The shop and start state survive the file. */
    static char text[16384];
    acr_gen1_rogue_write(&r, text, sizeof text);
    acr_gen1_rogue back;
    memset(&back, 0, sizeof back);
    back.hangar = r.hangar;
    EXPECT(acr_gen1_rogue_read(&back, text));
    EXPECT(back.shop_n == r.shop_n && back.stocked == r.stocked && back.start_seed == r.start_seed && !back.start_pending);
    EXPECT(!memcmp(back.shop, r.shop, sizeof r.shop[0] * r.shop_n));
}

/* Variety (2026-12-16): conditions, elite rivals, run counts, bests. */
static void test_variety(void) {
    enum { S = ACR_GEN1_ROGUE_SLOTS };
    /* Elites at ranks 45, 35, 25, 15, 5; the champion at rank 1. */
    int elites = 0;
    for (int rung = 1; rung < S; ++rung) {
        const int rv = acr_gen1_rogue_rival_at(S, rung), rank = S - rung;
        if (rank == 1) EXPECT(rv == ACR_GEN1_RIVAL_CHAMPION);
        else if (rank % 10 == 5) { EXPECT(rv == ACR_GEN1_RIVAL_ELITE); ++elites; }
        else EXPECT(rv == ACR_GEN1_RIVAL_PLAIN);
    }
    EXPECT(elites == 5);
    EXPECT(acr_gen1_rogue_rival_at(S, 0) == ACR_GEN1_RIVAL_PLAIN && acr_gen1_rogue_rival_at(S, S) == ACR_GEN1_RIVAL_PLAIN);
    /* Conditions: none early, none on elite rungs, about one in three, every kind seen, one seed one set. */
    int seen[ACR_GEN1_COND_COUNT] = { 0 }, with = 0, total = 0;
    for (uint64_t seed = 1; seed < 400; ++seed) {
        for (int rung = 1; rung < S; ++rung) {
            const int c = acr_gen1_rogue_cond_at(seed, S, rung);
            EXPECT(c >= 0 && c < ACR_GEN1_COND_COUNT);
            EXPECT(c == acr_gen1_rogue_cond_at(seed, S, rung));
            if (rung < ACR_GEN1_ROGUE_COND_FROM || acr_gen1_rogue_rival_at(S, rung)) { EXPECT(c == 0); continue; }
            ++total;
            if (c) { ++with; ++seen[c]; }
        }
    }
    EXPECT(with * 100 / total > 25 && with * 100 / total < 42);
    for (int c = 1; c < ACR_GEN1_COND_COUNT; ++c) { EXPECT(seen[c] > 0); EXPECT(acr_gen1_rogue_cond_name(c)[0]); }
    /* What they do. */
    acr_gen1_ac_def d;
    memset(&d, 0, sizeof d);
    d.stats.refill_standing = 100; d.stats.refill_moving = 50;
    acr_gen1_rogue_cond_def(&d, ACR_GEN1_COND_OVERCHARGE);
    EXPECT(d.stats.refill_standing == 160 && d.stats.refill_moving == 80 && d.gravity_pct == 0);
    acr_gen1_rogue_cond_def(&d, ACR_GEN1_COND_LOW_GRAVITY);
    EXPECT(d.gravity_pct == 45);
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN; w.ammo = 41;
    acr_gen1_rogue_cond_weapon(&w, ACR_GEN1_COND_AMMO);
    EXPECT(w.ammo == 21);
    w.ammo = 1;
    acr_gen1_rogue_cond_weapon(&w, ACR_GEN1_COND_AMMO);
    EXPECT(w.ammo == 1);
    w.kind = ACR_GEN1_BLADE; w.ammo = 0;
    acr_gen1_rogue_cond_weapon(&w, ACR_GEN1_COND_AMMO);
    EXPECT(w.ammo == 0);
    EXPECT(acr_gen1_rogue_ap_pct(0, 0, 1) == 100);
    EXPECT(acr_gen1_rogue_ap_pct(ACR_GEN1_COND_HEAVY_ARMOR, 0, 0) == 160);
    EXPECT(acr_gen1_rogue_ap_pct(ACR_GEN1_COND_GLASS, ACR_GEN1_RIVAL_ELITE, 0) == 60);
    EXPECT(acr_gen1_rogue_ap_pct(0, ACR_GEN1_RIVAL_ELITE, 1) == 130);
    EXPECT(acr_gen1_rogue_ap_pct(0, ACR_GEN1_RIVAL_CHAMPION, 1) == 160);
    EXPECT(acr_gen1_rogue_rival_plus(ACR_GEN1_RIVAL_ELITE, 0) == 5 && acr_gen1_rogue_rival_plus(ACR_GEN1_RIVAL_ELITE, 9) == 9);
    EXPECT(acr_gen1_rogue_rival_plus(ACR_GEN1_RIVAL_CHAMPION, 0) == 9 && acr_gen1_rogue_rival_plus(0, 3) == 3);
    EXPECT(acr_gen1_rogue_rival_skill(ACR_GEN1_RIVAL_CHAMPION, 90) == 100 && acr_gen1_rogue_rival_skill(0, 50) == 50);
    /* The run file keeps this attempt's counts; a Retry clears them. */
    const acr_gen1_rogue_world wd = world();
    acr_gen1_rogue r;
    EXPECT(acr_gen1_rogue_new(&r, &wd, 77, "P", "A"));
    r.elites = 3; r.cond_wins = 4;
    static char text[32768];
    acr_gen1_rogue_write(&r, text, sizeof text);
    acr_gen1_rogue back;
    memset(&back, 0, sizeof back);
    back.hangar = r.hangar;
    EXPECT(acr_gen1_rogue_read(&back, text));
    EXPECT(back.elites == 3 && back.cond_wins == 4);
    acr_gen1_rogue_lost(&r);
    EXPECT(acr_gen1_rogue_retry(&r, &wd));
    EXPECT(r.elites == 0 && r.cond_wins == 0);
    /* Bests. */
    acr_gen1_rogue_bests b;
    memset(&b, 0, sizeof b);
    acr_gen1_rogue_tally t;
    memset(&t, 0, sizeof t);
    t.slots = S; t.wins = 10; t.points = 12; t.upgrades = 1; t.elites = 1;
    EXPECT(acr_gen1_rogue_bests_add(&b, &t) == 0);            /* the first run sets, breaks nothing */
    EXPECT(b.best_rank == 40 && b.runs == 1 && b.most_p == 12 && b.total_wins == 10);
    t.wins = 5; t.points = 6;
    EXPECT(acr_gen1_rogue_bests_add(&b, &t) == 0);
    EXPECT(b.best_rank == 40 && b.total_wins == 15 && b.elites == 2);
    t.wins = S - 1; t.cleared = 1; t.points = 70; t.attempt = 2; t.upgrades = 4;
    const unsigned broke = acr_gen1_rogue_bests_add(&b, &t);
    EXPECT(broke == (ACR_GEN1_BEST_RANK | ACR_GEN1_BEST_P | ACR_GEN1_BEST_UPGRADES | ACR_GEN1_BEST_FIRST_CLEAR));
    EXPECT(b.best_rank == 1 && b.clears == 1 && b.fewest_attempts == 3);
    t.attempt = 0;
    EXPECT(acr_gen1_rogue_bests_add(&b, &t) & ACR_GEN1_BEST_FEWEST);
    char bt[1024];
    acr_gen1_rogue_bests_write(&b, bt, sizeof bt);
    acr_gen1_rogue_bests bb;
    EXPECT(acr_gen1_rogue_bests_read(&bb, bt));
    EXPECT(!memcmp(&bb, &b, sizeof b));
    EXPECT(!acr_gen1_rogue_bests_read(&bb, "nothing here"));
}

int main(void) {
    make_catalog();
    make_roster();
    test_lineup();
    test_start_ac();
    test_prizes();
    test_retry_ghost();
    test_clear();
    test_widen();
    test_bonus();
    test_misc();
    test_prep();
    test_variety();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("rogue arena: all passed\n");
    return 0;
}
