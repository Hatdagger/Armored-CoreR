/* The written profile's phrase lists (acr_gen1_profile.h; AI pilot training
 * step 4): the list's own rules, the three samples, and the check the relay
 * and every game apply to an entry's picks. */
#include <stdio.h>
#include <string.h>

#include "../src/gen1/acr_gen1_profile.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_pilot balanced(void) {
    acr_gen1_pilot p;
    const uint8_t mid[6] = { 50, 50, 50, 50, 50, 50 };
    acr_gen1_pilot_from_sliders(&p, mid, 50);
    return p;
}

/* The list: numbers 1..N once each, style lines then strengths, caps only,
 * three wordings of each, short enough that any style line and any strength
 * line together fit the arena's box. */
static void test_list(void) {
    const int n = acr_gen1_profile_phrases();
    EXPECT(n == 75);
    int count[32][2] = { { 0 } };
    for (int i = 0; i < n; ++i) {
        int t, k;
        const char *s;
        const int num = acr_gen1_profile_phrase(i, &t, &k, &s);
        EXPECT(num == i + 1);   /* (numbers are forever: new lines go on the end) */
        EXPECT(t >= 1 && t <= 23 && (k == 0 || k == 1));
        EXPECT((int)strlen(s) <= (k ? 48 : 50));
        for (const char *c = s; *c; ++c) EXPECT(!(*c >= 'a' && *c <= 'z'));   /* the HUD font is caps */
        EXPECT(s[strlen(s) - 1] == '.');
        ++count[t][k];
    }
    for (int t = 1; t <= 23; ++t)
        for (int k = 0; k < 2; ++k) EXPECT(count[t][k] == 0 || count[t][k] == 3);
    for (int t = 1; t <= 5; ++t) EXPECT(count[t][0] == 3);   /* the style lines: distance, air, blade */
    for (int t = 4; t <= 23; ++t) EXPECT(count[t][1] == 3);
    /* any style line with any strength line: fits */
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            int ki, kj;
            acr_gen1_profile_phrase(i, NULL, &ki, NULL);
            acr_gen1_profile_phrase(j, NULL, &kj, NULL);
            if (ki != 0 || kj != 1) continue;
            const uint16_t two[2] = { (uint16_t)(i + 1), (uint16_t)(j + 1) };
            char t[256];
            const size_t len = acr_gen1_profile_text(two, 2, t, sizeof t);
            EXPECT(len <= ACR_GEN1_PROFILE_CHARS && acr_gen1_profile_fits(t, ACR_GEN1_PROFILE_COLS, ACR_GEN1_PROFILE_ROWS));
        }
}

static void show(const char *name, const acr_gen1_pilot *p, acr_gen1_profile_pick pk[3]) {
    acr_gen1_profile_samples(p, pk);
    for (int i = 0; i < ACR_GEN1_PROFILE_SAMPLES; ++i) {
        char t[256];
        acr_gen1_profile_text(pk[i].phrase, pk[i].n, t, sizeof t);
        printf("  %s %d: %s\n", name, i + 1, t);
        EXPECT(acr_gen1_profile_check(p, pk[i].phrase, pk[i].n));   /* what it writes, it takes */
        EXPECT(pk[i].n >= 2 && strlen(t) <= ACR_GEN1_PROFILE_CHARS);
        for (int j = 0; j < i; ++j)
            EXPECT(pk[i].n != pk[j].n || memcmp(pk[i].phrase, pk[j].phrase, sizeof pk[i].phrase[0] * pk[i].n));   /* all different */
    }
}

static int has(const acr_gen1_profile_pick *pk, int num) {
    for (int i = 0; i < pk->n; ++i) if (pk->phrase[i] == num) return 1;
    return 0;
}

static void test_samples(void) {
    acr_gen1_profile_pick pk[3];
    /* the balanced pilot (nothing moved): mid range and well-rounded, no strength claimed */
    acr_gen1_pilot b = balanced();
    EXPECT(acr_gen1_profile_traits(&b) == ((1u << 2) | (1u << 23)));
    show("balanced", &b, pk);
    EXPECT(pk[0].n == 2 && pk[0].phrase[0] == 4 && pk[0].phrase[1] == 73);
    EXPECT(pk[1].phrase[0] == 5 && pk[1].phrase[1] == 74 && pk[2].phrase[0] == 6 && pk[2].phrase[1] == 75);

    /* a close-range blade brawler: the blade leads, then the distance */
    acr_gen1_pilot br = b;
    br.dist = 900; br.dist_blade = 600; br.blade = 60; br.dodge = 70; br.react_ms = 120; br.aim_err = 30; br.strafe_ms = 600;
    br.weapon[ACR_GEN1_PILOT_W_BLADE] = (acr_gen1_pilot_weapon){ 1, 1, 0, 0, 60 };
    show("brawler", &br, pk);
    EXPECT(pk[0].phrase[0] == 13 && pk[1].phrase[0] == 2);   /* BLADE SPECIALIST; then UP CLOSE (wording 2) */
    EXPECT(!has(&pk[0], 19) && !has(&pk[0], 20) && !has(&pk[0], 21));   /* not the blade twice */
    {   /* the three show different strengths (footwork, reflexes, dodging...) */
        uint32_t seen = 0;
        for (int i = 0; i < 3; ++i)
            for (int k = 1; k < pk[i].n; ++k) seen |= 1u << pk[i].phrase[k] % 32;
        int kinds = 0;
        for (int k = 0; k < 32; ++k) kinds += (seen >> k) & 1;
        EXPECT(kinds >= 4);
    }
    /* without the blade fitted the blade lines are gone (blade_on) */
    br.weapon[ACR_GEN1_PILOT_W_BLADE].on = 0;
    EXPECT(!(acr_gen1_profile_traits(&br) & (1u << 5)));
    EXPECT(acr_gen1_profile_traits(&br) & (1u << 1));   /* close range from dist (900) without the blade */

    /* a sniper: long range, waits for locks, sharp aim */
    acr_gen1_pilot sn = b;
    sn.dist = sn.dist_blade = 4500; sn.lock_wait = 100; sn.aim_err = 20; sn.band = 200;
    show("sniper", &sn, pk);
    for (int i = 0; i < 3; ++i) EXPECT(pk[i].phrase[0] >= 7 && pk[i].phrase[0] <= 9);
    EXPECT(has(&pk[0], 25));   /* the aim stands out most (20 of 40) */

    /* a flyer that presses when ahead */
    acr_gen1_pilot fl = b;
    fl.hop = 40; fl.chase_hop = 100; fl.ahead_push = -1200;
    show("flyer", &fl, pk);
    EXPECT(pk[0].phrase[0] == 10 && pk[1].phrase[0] == 5);   /* the air first, then mid range */

    /* everything at once: still fits, at most four lines */
    acr_gen1_pilot all = br;
    all.weapon[ACR_GEN1_PILOT_W_BLADE].on = 1;
    all.hop = 60; all.lock_wait = 100; all.missile_locks = 100; all.fire_gun = 100; all.fire_missile = 100;
    all.ahead_push = -3000; all.behind_push = -3000; all.band = 50; all.dash = 100; all.reserve = 90;
    all.retreat_ap = 30; all.cover = 100; all.open_move = 1; all.open_ms = 5000;
    show("all", &all, pk);
    for (int i = 0; i < 3; ++i) EXPECT(pk[i].n >= 2 && pk[i].n <= ACR_GEN1_PROFILE_MAX);
}

/* The check: what the relay and every game ask of an entry's picks. */
static void test_check(void) {
    acr_gen1_pilot b = balanced();
    const uint16_t ok[2] = { 4, 73 };
    EXPECT(acr_gen1_profile_check(&b, ok, 2));
    const uint16_t lone[1] = { 4 };
    EXPECT(acr_gen1_profile_check(&b, lone, 1));
    EXPECT(!acr_gen1_profile_check(&b, ok, 0));
    const uint16_t unknown[2] = { 4, 999 };
    EXPECT(!acr_gen1_profile_check(&b, unknown, 2));
    const uint16_t strength_first[2] = { 73, 4 };
    EXPECT(!acr_gen1_profile_check(&b, strength_first, 2));
    const uint16_t two_styles[2] = { 4, 5 };
    EXPECT(!acr_gen1_profile_check(&b, two_styles, 2));
    const uint16_t twice[3] = { 4, 73, 74 };
    EXPECT(!acr_gen1_profile_check(&b, twice, 3));
    const uint16_t not_it[2] = { 4, 22 };   /* quick reactions: the balanced pilot hasn't */
    EXPECT(!acr_gen1_profile_check(&b, not_it, 2));
    const uint16_t wrong_range[2] = { 7, 73 };   /* long range at 2400 */
    EXPECT(!acr_gen1_profile_check(&b, wrong_range, 2));
    /* too long for the box: a long style line and three long strengths */
    acr_gen1_pilot a = b;
    a.behind_push = 3000; a.band = 50; a.missile_locks = 100;
    const uint16_t lots[4] = { 5, 52, 55, 37 };
    EXPECT(!acr_gen1_profile_check(&a, lots, 4));
    const uint16_t five[5] = { 5, 73, 52, 55, 37 };
    EXPECT(!acr_gen1_profile_check(&a, five, 5));
    /* the box's wrap */
    EXPECT(acr_gen1_profile_fits("ABC DEF", 3, 2) && !acr_gen1_profile_fits("ABC DEF G", 3, 2));
    EXPECT(acr_gen1_profile_fits("", 30, 4));
}

int main(void) {
    test_list();
    test_samples();
    test_check();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 profile: all passed\n");
    return 0;
}
