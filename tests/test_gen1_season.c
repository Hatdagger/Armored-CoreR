/* Arena seasons (acr_gen1_season.c): tiers, the season purse, the close
 * (awards, ladder restart), the save text and the season emblems. */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_arena.h"
#include "acr_gen1_season.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void ladder(acr_gen1_arena *a, int ar, int places) {
    acr_gen1_arena_ladder *l = &a->a[ar];
    memset(l, 0, sizeof *l);
    l->places = (uint8_t)places;
    for (int r = 1; r < places; ++r) l->holder[r - 1] = (uint8_t)r;
    l->holder[places - 1] = ACR_GEN1_ARENA_YOU;
}

/* the player takes rank `to` (the ones from `to` down move one down) */
static void put_player(acr_gen1_arena *a, int ar, int to) {
    acr_gen1_arena_ladder *l = &a->a[ar];
    for (int i = l->places - 1; i > to - 1; --i) l->holder[i] = l->holder[i - 1];
    l->holder[to - 1] = ACR_GEN1_ARENA_YOU;
}

int main(void) {
    char t[128];
    EXPECT(acr_gen1_season_key(2026, 12) == 202612u);
    EXPECT(acr_gen1_season_key(2026, 13) == 0u);
    acr_gen1_season_name(202612u, t, sizeof t);
    EXPECT(!strcmp(t, "DEC 2026"));

    acr_gen1_arena a;
    memset(&a, 0, sizeof a);
    ladder(&a, ACR_GEN1_ARENA_ACR, 50);
    ladder(&a, ACR_GEN1_ARENA_ACR2, 50);
    ladder(&a, ACR_GEN1_ARENA_PP, 50);
    put_player(&a, ACR_GEN1_ARENA_ACR, 30);
    put_player(&a, ACR_GEN1_ARENA_PP, 5);

    /* first time: the season starts, your rank now counts, no close */
    acr_gen1_season_close c;
    EXPECT(acr_gen1_season_roll(&a, 202612u, 0, &c) == 0);
    EXPECT(a.season.key == 202612u);
    EXPECT(a.season.best[ACR_GEN1_SEASON_ACR] == 30);
    EXPECT(a.season.best[ACR_GEN1_SEASON_DEEP] == 0);
    EXPECT(acr_gen1_season_tier(&a.season, ACR_GEN1_SEASON_ACR) == 1);
    EXPECT(acr_gen1_season_roll(&a, 202612u, 0, &c) == 0);   /* same month */

    /* wins: best rank, the purse only for an already-paid AC, once a season */
    EXPECT(acr_gen1_season_win(&a.season, ACR_GEN1_SEASON_ACR, 29, 14, 10000, 10000) == 0);   /* first ever: paid */
    EXPECT(acr_gen1_season_win(&a.season, ACR_GEN1_SEASON_ACR, 13, 13, 10000, 0) == 2500);    /* purse 25% */
    EXPECT(acr_gen1_season_win(&a.season, ACR_GEN1_SEASON_ACR, 13, 13, 10000, 0) == 0);       /* once a season */
    EXPECT(a.season.best[ACR_GEN1_SEASON_ACR] == 13);
    EXPECT(acr_gen1_season_tier(&a.season, ACR_GEN1_SEASON_ACR) == 3);   /* CLASS B */
    acr_gen1_season_next(&a.season, ACR_GEN1_SEASON_ACR, t, sizeof t);
    EXPECT(!strcmp(t, "REACH RANK 7"));
    EXPECT(acr_gen1_season_win(&a.season, ACR_GEN1_SEASON_DEEP, 49, 49, 7000, 7000) == 0);
    EXPECT(acr_gen1_season_tier(&a.season, ACR_GEN1_SEASON_DEEP) == 1);
    acr_gen1_season_next(&a.season, ACR_GEN1_SEASON_DEEP, t, sizeof t);
    EXPECT(!strcmp(t, "REACH RANK 21"));

    /* community: distinct builds */
    EXPECT(acr_gen1_season_comm_win(&a.season, "AAAA-1111") == 1);
    EXPECT(acr_gen1_season_comm_win(&a.season, "AAAA-1111") == 0);
    for (int i = 0; i < 5; ++i) { char code[16]; snprintf(code, sizeof code, "B%03d-XXXX", i); acr_gen1_season_comm_win(&a.season, code); }
    EXPECT(a.season.ncomm == 6);
    EXPECT(acr_gen1_season_tier(&a.season, ACR_GEN1_SEASON_COMM) == 3);   /* SILVER */

    /* save text round trip */
    static char buf[4096];
    EXPECT(acr_gen1_season_write(&a.season, buf, sizeof buf) > 0);
    acr_gen1_season back;
    acr_gen1_season_read(&back, buf, NULL);
    EXPECT(back.key == a.season.key && back.ncomm == 6 && back.comm[5] == a.season.comm[5]);
    EXPECT(back.best[ACR_GEN1_SEASON_ACR] == 13 && back.wins[ACR_GEN1_SEASON_ACR] == 3);
    EXPECT(back.first[ACR_GEN1_SEASON_ACR][12] == 1 && back.first[ACR_GEN1_SEASON_ACR][11] == 0);

    /* the whole arena file keeps it */
    static char file[65536];
    EXPECT(acr_gen1_arena_write(&a, file, sizeof file) < sizeof file);
    acr_gen1_arena a2;
    EXPECT(acr_gen1_arena_read(&a2, file));
    EXPECT(a2.season.key == 202612u && a2.season.ncomm == 6 && a2.season.best[ACR_GEN1_SEASON_ACR] == 13);

    /* the close: awards, credits, ACR ladders back to the start, PP untouched */
    put_player(&a, ACR_GEN1_ARENA_ACR, 13);   /* (where the wins left you) */
    a.a[ACR_GEN1_ARENA_ACR].beaten[12] = 1;
    EXPECT(acr_gen1_season_roll(&a, 202701u, 2, &c) == 1);
    EXPECT(c.old_key == 202612u && c.new_key == 202701u);
    EXPECT(c.awards == 4);   /* community SILVER, ACR CLASS B, DEEP CONTENDER, TOP RAVEN #2 */
    EXPECT(c.credits == 50000u + 80000u + 20000u + 60000u);
    EXPECT(c.reset_mask == (1 << ACR_GEN1_SEASON_ACR));
    EXPECT(acr_gen1_arena_rank(&a, ACR_GEN1_ARENA_ACR) == 50);
    EXPECT(a.a[ACR_GEN1_ARENA_ACR].holder[0] == 1 && a.a[ACR_GEN1_ARENA_ACR].beaten[12] == 1);
    EXPECT(acr_gen1_arena_rank(&a, ACR_GEN1_ARENA_PP) == 5);
    EXPECT(a.season.key == 202701u && a.season.ncomm == 0 && a.season.best[ACR_GEN1_SEASON_ACR] == 0);
    EXPECT(a.season.nlog == 4);
    acr_gen1_season_title(&a.season.log[1], t, sizeof t);
    EXPECT(!strcmp(t, "DEC 2026 ACR ARENA CLASS B"));
    acr_gen1_season_title(&a.season.log[3], t, sizeof t);
    EXPECT(!strcmp(t, "DEC 2026 TOP RAVEN #2"));
    acr_gen1_season_title(&a.season.log[2], t, sizeof t);
    EXPECT(t[0] == 0);   /* CONTENDER: no title */

    /* emblems: tier 3 and up, an id that fits EMBLEM_ID_MAX (40), a spec emblem.c reads */
    char id[64], spec[160];
    EXPECT(acr_gen1_season_emblem_id(&a.season.log[1], id, sizeof id) == 1);
    EXPECT(!strcmp(id, "z:202612:1:3") && strlen(id) < 40);
    EXPECT(acr_gen1_season_emblem_spec(id, spec, sizeof spec) == 1);
    EXPECT(!strncmp(spec, "shield ring keystone 26,16,8", 28));
    EXPECT(acr_gen1_season_emblem_id(&a.season.log[2], id, sizeof id) == 0);
    EXPECT(acr_gen1_season_emblem_spec("z:202613:1:3", spec, sizeof spec) == 0);
    EXPECT(acr_gen1_season_emblem_spec("a:11:3", spec, sizeof spec) == 0);

    /* a quiet month: nothing earned, ladders already at the start -> a close with nothing */
    EXPECT(acr_gen1_season_roll(&a, 202702u, 0, &c) == 1);
    EXPECT(c.awards == 0 && c.credits == 0 && c.reset_mask == 0);
    /* a clock set back: starts counting again, no close, awards kept */
    EXPECT(acr_gen1_season_roll(&a, 202611u, 0, &c) == 0);
    EXPECT(a.season.key == 202611u && a.season.nlog == 4);

    /* prizes table spot checks */
    EXPECT(acr_gen1_season_prize(ACR_GEN1_SEASON_DEEP, 5) == 800000u);
    EXPECT(acr_gen1_season_prize(ACR_GEN1_SEASON_TOP, 5) == 150000u);
    EXPECT(!strcmp(acr_gen1_season_tier_name(ACR_GEN1_SEASON_COMM, 5), "LEGEND"));

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 season: all passed\n");
    return 0;
}
