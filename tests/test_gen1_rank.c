/* Community rankings (acr_gen1_rank.h): reading the game's RANK lines, the
 * results file, the pairs still to fight and the standings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_rank.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_rank_cache g_c, g_c2;
static const acr_gen1_rank_key k_key = { 32, 27, 3, 0 };

static void add_line(acr_gen1_rank_cache *c, const char *line) {
    acr_gen1_rank_result r;
    EXPECT(acr_gen1_rank_parse_line(line, &r));
    EXPECT(acr_gen1_rank_add(c, &r));
}

int main(void) {
    acr_gen1_rank_result r;

    /* A RANK line, put in a-before-b order (numbers swap with the codes). */
    EXPECT(acr_gen1_rank_parse_line("RANK a=WAF9-ZN32 b=JEC6-BLRT wins=2:1 draws=0 ap=147:40 rounds=3 steps=5551", &r));
    EXPECT(!strcmp(r.a, "JEC6-BLRT") && !strcmp(r.b, "WAF9-ZN32"));
    EXPECT(r.wins_a == 1 && r.wins_b == 2 && r.draws == 0 && r.ap_a == 40 && r.ap_b == 147);
    /* Lower case codes come out upper case; no ap is 0. */
    EXPECT(acr_gen1_rank_parse_line("RANK a=aaaa-1111 b=BBBB-2222 wins=0:2 draws=1", &r));
    EXPECT(!strcmp(r.a, "AAAA-1111") && r.wins_b == 2 && r.draws == 1 && r.ap_a == 0);
    /* Not a result: the round lines, the start line, a build against itself, nonsense. */
    EXPECT(!acr_gen1_rank_parse_line("RANK-ROUND a=X b=Y round=1 winner=a ap=1:0 time_ms=5", &r));
    EXPECT(!acr_gen1_rank_parse_line("RANK-START builds=7 pairs=1", &r));
    EXPECT(!acr_gen1_rank_parse_line("RANK a=X b=x wins=1:0", &r));
    EXPECT(!acr_gen1_rank_parse_line("RANK a=X b=Y wins=lots", &r));
    EXPECT(!acr_gen1_rank_parse_line(NULL, &r));

    /* The round robin of the 7 builds in the Community Arena on 2026-12-03,
     * as the game fought them (Green Silo, best of 3, rules 32). */
    static const char codes[7][ACR_GEN1_RANK_CODE] = {
        "EKV7-D6EZ", "PPWT-FMP8", "NR86-FAHK", "6H8D-Z9AK", "J8F7-PLAB", "JEC6-BLRT", "WAF9-ZN32" };
    char pairs[30][2][ACR_GEN1_RANK_CODE];
    acr_gen1_rank_cache_read(&g_c, NULL, &k_key);
    EXPECT(acr_gen1_rank_missing(&g_c, codes, 7, pairs, 30) == 21);
    EXPECT(acr_gen1_rank_missing(&g_c, codes, 7, pairs, 5) == 5);
    EXPECT(strcmp(pairs[0][0], pairs[0][1]) < 0);   /* a before b */

    add_line(&g_c, "RANK a=EKV7-D6EZ b=PPWT-FMP8 wins=0:2 draws=0 ap=0:200 rounds=2");
    add_line(&g_c, "RANK a=EKV7-D6EZ b=J8F7-PLAB wins=0:2 draws=0 ap=0:160 rounds=2");
    add_line(&g_c, "RANK a=PPWT-FMP8 b=J8F7-PLAB wins=1:1 draws=1 ap=50:50 rounds=3");
    EXPECT(g_c.count == 3);
    /* The same pair again (either way round) replaces it. */
    add_line(&g_c, "RANK a=J8F7-PLAB b=PPWT-FMP8 wins=2:1 draws=0 ap=90:30 rounds=3");
    EXPECT(g_c.count == 3);
    const acr_gen1_rank_result *f = acr_gen1_rank_find(&g_c, "ppwt-fmp8", "J8F7-PLAB");
    EXPECT(f && !strcmp(f->a, "J8F7-PLAB") && f->wins_a == 2 && f->wins_b == 1 && f->ap_a == 90);
    EXPECT(acr_gen1_rank_missing(&g_c, codes, 7, pairs, 30) == 18);

    /* Standings of three: J8F7 2 wins, PPWT 1, EKV7 none. */
    static const char three[3][ACR_GEN1_RANK_CODE] = { "EKV7-D6EZ", "PPWT-FMP8", "J8F7-PLAB" };
    acr_gen1_rank_row rows[7];
    acr_gen1_rank_table(&g_c, three, 3, rows);
    EXPECT(!strcmp(rows[0].code, "J8F7-PLAB") && rows[0].rank == 1 && rows[0].wins == 2 && rows[0].points == 4);
    EXPECT(rows[0].round_diff == 3 && rows[0].ap == 250 && !rows[0].unrated);
    EXPECT(!strcmp(rows[1].code, "PPWT-FMP8") && rows[1].rank == 2 && rows[1].wins == 1 && rows[1].losses == 1);
    EXPECT(!strcmp(rows[2].code, "EKV7-D6EZ") && rows[2].rank == 3 && rows[2].losses == 2 && rows[2].points == 0);
    /* With all seven, the four without a full set of results are unrated and last. */
    acr_gen1_rank_table(&g_c, codes, 7, rows);
    EXPECT(rows[0].unrated && rows[6].unrated);   /* nobody has all six fights yet */

    /* A draw is 1 point each; equal rows share a rank. */
    acr_gen1_rank_cache_read(&g_c2, NULL, &k_key);
    add_line(&g_c2, "RANK a=AAAA-1111 b=BBBB-2222 wins=1:1 draws=1 ap=60:60");
    static const char two[2][ACR_GEN1_RANK_CODE] = { "BBBB-2222", "AAAA-1111" };
    acr_gen1_rank_table(&g_c2, two, 2, rows);
    EXPECT(rows[0].points == 1 && rows[1].points == 1 && rows[0].rank == 1 && rows[1].rank == 1);
    EXPECT(!strcmp(rows[0].code, "AAAA-1111"));   /* then by code, always the same order */

    /* The file: written and read back; another key starts afresh. */
    static char text[1 << 16];
    const size_t n = acr_gen1_rank_cache_write(&g_c, text, sizeof text);
    EXPECT(n > 0 && n < sizeof text && strstr(text, "rules = 32") && strstr(text, "stage = 27"));
    EXPECT(acr_gen1_rank_cache_write(&g_c, NULL, 0) == n);   /* size only */
    EXPECT(acr_gen1_rank_cache_read(&g_c2, text, &k_key) == 3);
    f = acr_gen1_rank_find(&g_c2, "J8F7-PLAB", "PPWT-FMP8");
    EXPECT(f && f->wins_a == 2 && f->ap_b == 30);
    const acr_gen1_rank_key newer = { 33, 27, 3, 0 }, other_stage = { 32, 39, 3, 0 };
    EXPECT(acr_gen1_rank_cache_read(&g_c2, text, &newer) == 0 && g_c2.key.rules == 33);
    EXPECT(acr_gen1_rank_cache_read(&g_c2, text, &other_stage) == 0);
    EXPECT(acr_gen1_rank_cache_read(&g_c2, "rules = 32\nstage = 27\nrounds = 3\nAAAA BBBB x y z\n", &k_key) == 0);

    /* Builds that left the list take their fights with them. */
    static const char kept[2][ACR_GEN1_RANK_CODE] = { "PPWT-FMP8", "J8F7-PLAB" };
    acr_gen1_rank_prune(&g_c, kept, 2);
    EXPECT(g_c.count == 1 && acr_gen1_rank_find(&g_c, "PPWT-FMP8", "J8F7-PLAB"));

    /* The ranks file: rated builds only, best first. */
    acr_gen1_rank_table(&g_c, kept, 2, rows);
    char ranks[256];
    acr_gen1_rank_ranks_write(rows, 2, ranks, sizeof ranks);
    EXPECT(!strcmp(ranks, "J8F7-PLAB 1\nPPWT-FMP8 2\n"));

    /* A full list: 100 builds is 4950 fights, all of which fit. */
    static char many[ACR_GEN1_RANK_BUILDS][ACR_GEN1_RANK_CODE];
    for (int i = 0; i < ACR_GEN1_RANK_BUILDS; ++i) snprintf(many[i], sizeof many[i], "C%03d-TEST", i);
    static char (*all)[2][ACR_GEN1_RANK_CODE];
    all = calloc(ACR_GEN1_RANK_RESULTS + 1, sizeof *all);
    acr_gen1_rank_cache_read(&g_c2, NULL, &k_key);
    const int need = acr_gen1_rank_missing(&g_c2, (const char (*)[ACR_GEN1_RANK_CODE])many, ACR_GEN1_RANK_BUILDS,
                                           all, ACR_GEN1_RANK_RESULTS + 1);
    EXPECT(need == ACR_GEN1_RANK_RESULTS);
    for (int i = 0; i < need; ++i) {
        acr_gen1_rank_result x;
        memset(&x, 0, sizeof x);
        memcpy(x.a, all[i][0], sizeof x.a);
        memcpy(x.b, all[i][1], sizeof x.b);
        x.wins_a = 2;   /* the lower code always wins: C000 tops, C099 last */
        EXPECT(acr_gen1_rank_add(&g_c2, &x));
    }
    EXPECT(acr_gen1_rank_missing(&g_c2, (const char (*)[ACR_GEN1_RANK_CODE])many, ACR_GEN1_RANK_BUILDS, all, 10) == 0);
    static acr_gen1_rank_row big[ACR_GEN1_RANK_BUILDS];
    acr_gen1_rank_table(&g_c2, (const char (*)[ACR_GEN1_RANK_CODE])many, ACR_GEN1_RANK_BUILDS, big);
    EXPECT(!strcmp(big[0].code, "C000-TEST") && big[0].wins == 99 && big[0].rank == 1);
    EXPECT(!strcmp(big[99].code, "C099-TEST") && big[99].losses == 99 && big[99].rank == 100);
    free(all);

    /* Re-submitted entries (2026-12-03): a changed fingerprint drops that
     * code's fights; codes not seen before keep theirs. */
    {
        static acr_gen1_rank_cache c3;
        const acr_gen1_rank_key k = { 35, 27, 5, 0 };
        acr_gen1_rank_cache_read(&c3, NULL, &k);
        acr_gen1_rank_result r;
        EXPECT(acr_gen1_rank_parse_line("RANK a=AAAA-AAAA b=BBBB-BBBB wins=3:1 draws=0 ap=1:1", &r)); acr_gen1_rank_add(&c3, &r);
        EXPECT(acr_gen1_rank_parse_line("RANK a=AAAA-AAAA b=CCCC-CCCC wins=3:0 draws=0 ap=1:1", &r)); acr_gen1_rank_add(&c3, &r);
        EXPECT(acr_gen1_rank_parse_line("RANK a=BBBB-BBBB b=CCCC-CCCC wins=0:3 draws=0 ap=1:1", &r)); acr_gen1_rank_add(&c3, &r);
        const char codes3[3][ACR_GEN1_RANK_CODE] = { "AAAA-AAAA", "BBBB-BBBB", "CCCC-CCCC" };
        const uint32_t fps[3] = { 0x11u, 0x22u, 0x33u };
        char text[256];
        EXPECT(acr_gen1_rank_fps_write(codes3, fps, 3, text, sizeof text) < sizeof text);
        EXPECT(strstr(text, "BBBB-BBBB 00000022\n") != NULL);
        EXPECT(!acr_gen1_rank_changed(text, "aaaa-aaaa", 0x11u));
        EXPECT(acr_gen1_rank_changed(text, "BBBB-BBBB", 0x23u));
        EXPECT(!acr_gen1_rank_changed(text, "DDDD-DDDD", 0x99u));
        EXPECT(!acr_gen1_rank_changed(NULL, "AAAA-AAAA", 0x11u));
        acr_gen1_rank_forget(&c3, "bbbb-bbbb");
        EXPECT(c3.count == 1 && acr_gen1_rank_find(&c3, "AAAA-AAAA", "CCCC-CCCC") && !acr_gen1_rank_find(&c3, "AAAA-AAAA", "BBBB-BBBB"));
    }

    /* The stage a pair fights on (owner, 2026-12-06). */
    {
        const uint8_t silo_ocean[] = { 27, 39 }, ocean_city[] = { 36, 39 }, city[] = { 36 }, garden[] = { 25 };
        uint8_t have[100] = { 0 };
        have[25] = have[27] = have[36] = 1;   /* no Ocean Platform in this import */
        EXPECT(acr_gen1_rank_pair_stage(NULL, 0, NULL, 0, 27, NULL) == 27);                 /* no lists: Green Silo */
        EXPECT(acr_gen1_rank_pair_stage(silo_ocean, 2, NULL, 0, 27, NULL) == 27);           /* one knows it, one any */
        EXPECT(acr_gen1_rank_pair_stage(city, 1, NULL, 0, 27, NULL) == 36);                 /* its only stage */
        EXPECT(acr_gen1_rank_pair_stage(silo_ocean, 2, ocean_city, 2, 27, NULL) == 39);     /* the shared one */
        EXPECT(acr_gen1_rank_pair_stage(ocean_city, 2, silo_ocean, 2, 27, NULL) == 39);     /* either way round */
        EXPECT(acr_gen1_rank_pair_stage(silo_ocean, 2, ocean_city, 2, 27, have) == 27);     /* shared one not here */
        EXPECT(acr_gen1_rank_pair_stage(ocean_city, 2, city, 1, 27, have) == 36);
        EXPECT(acr_gen1_rank_pair_stage(garden, 1, city, 1, 27, NULL) == 27);               /* nothing shared */
        /* the rule is part of the results' key: results from before it are fought again */
        const acr_gen1_rank_key k0 = { 38, 27, 5, 0 }, k1 = { 38, 27, 5, 1 };
        static acr_gen1_rank_cache c0, c1;
        acr_gen1_rank_cache_read(&c0, NULL, &k0);
        acr_gen1_rank_add(&c0, &r);
        char text[512];
        acr_gen1_rank_cache_write(&c0, text, sizeof text);
        EXPECT(strstr(text, "pick") == NULL);
        EXPECT(acr_gen1_rank_cache_read(&c1, text, &k1) == 0);
        acr_gen1_rank_cache_read(&c1, NULL, &k1);
        acr_gen1_rank_add(&c1, &r);
        acr_gen1_rank_cache_write(&c1, text, sizeof text);
        EXPECT(strstr(text, "pick = 1\n") != NULL);
        EXPECT(acr_gen1_rank_cache_read(&c0, text, &k1) == 1);
    }

    if (failures) printf("%d failure(s)\n", failures);
    else printf("rank: all ok\n");
    return failures ? 1 : 0;
}
