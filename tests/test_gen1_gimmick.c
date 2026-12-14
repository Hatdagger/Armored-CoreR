/* Moving map parts: the mission maps' doors (acr_gen1_gimmick.h). The
 * door lines are acr-import's gimmicks.txt format; the numbers are map 0's
 * door by the botanical zone (area 290: 750 up at 8 a tick, opens when the
 * player comes near) and its locked pair (153 / 154). */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_gimmick.h"
#include "acr_gen1_stage.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static const char *k_doors =
    "# a comment\n"
    "door 290 290 0 22500 0 24375 813 750 8 750 0 4 74 0 0 1 0\n"
    "door 153 153 0 2500 0 -15000 500 750 6 500 159 3 0 0 0 0 1 154\n"
    "door 154 154 0 2500 0 -15000 500 750 6 500 159 1 73 0 0 0 1 153\n"
    "door 155 155 0 -2500 0 0 500 750 0 0 161 1 0 0 0 0 1 -1\n";

static void run(acr_gen1_gimmicks *g, const int32_t p[3], int ticks, acr_gen1_gimmick_events *ev) {
    int32_t move[ACR_GEN1_MAX_DOORS][3];
    for (int t = 0; t < ticks; ++t) acr_gen1_gimmicks_tick(g, p, 100, 212, move, ev);
}

static void test_parse(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_doors, &g);
    EXPECT(g.doors == 4);
    const acr_gen1_door *d = &g.door[0];
    EXPECT(d->game_area == 290 && d->axis == 4 && d->opens_near == 1);
    EXPECT(d->ticks == 93);                 /* 750 / 8 */
    EXPECT(d->step_lo == 8 && d->step_hi == 9);
    EXPECT(g.door[1].radio == 159 && g.door[1].partners == 1 && g.door[1].partner[0] == 154);
    EXPECT(g.door[3].ticks == 0);           /* speed 0: never moves */
    EXPECT(acr_gen1_door_find(&g, 290) == 0 && acr_gen1_door_find(&g, 1) == -1);
}

static void test_auto_door(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_doors, &g);
    const int32_t far[3] = { 0, 0, 0 }, near[3] = { 22500, 0, 24000 };
    run(&g, far, 50, NULL);
    EXPECT(g.door[0].state == 0 && g.door[0].offset[1] == 0);
    run(&g, near, 1, NULL);
    EXPECT(g.door[0].state == 1);
    run(&g, near, 92, NULL);
    /* 93 ticks: exactly 750 up (y down), then open and holding. */
    EXPECT(g.door[0].offset[1] == -750 && g.door[0].offset[0] == 0 && g.door[0].offset[2] == 0);
    EXPECT(g.door[0].state == 3);
    run(&g, near, 100, NULL);
    EXPECT(g.door[0].state == 3 && g.door[0].offset[1] == -750);
    /* The player leaves: it shuts, back exactly where it was. */
    run(&g, far, 200, NULL);
    EXPECT(g.door[0].state == 0 && g.door[0].offset[1] == 0);
    /* Back while it is shutting: it opens again from where it got to. */
    run(&g, near, 93, NULL);
    run(&g, far, 30, NULL);
    EXPECT(g.door[0].state == 2);
    const int32_t was = g.door[0].offset[1];
    run(&g, near, 1, NULL);
    EXPECT(g.door[0].state == 1 && g.door[0].offset[1] <= was);
}

/* Co-op (2026-12-01): player 2 opens a door player 1 is nowhere near, and
 * it holds open while either player is in the way. */
static void test_coop_door(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_doors, &g);
    int32_t move[ACR_GEN1_MAX_DOORS][3];
    const int32_t apart[2][3] = { { 0, 0, 0 }, { 22500, 0, 24000 } };
    const int32_t gone[2][3] = { { 0, 0, 0 }, { 0, 0, 0 } };
    acr_gen1_gimmicks_tick_n(&g, apart, 2, 100, 212, move, NULL);
    EXPECT(g.door[0].state == 1);
    for (int t = 0; t < 200; ++t) acr_gen1_gimmicks_tick_n(&g, apart, 2, 100, 212, move, NULL);
    EXPECT(g.door[0].state == 3 && g.door[0].offset[1] == -750);
    for (int t = 0; t < 200; ++t) acr_gen1_gimmicks_tick_n(&g, gone, 2, 100, 212, move, NULL);
    EXPECT(g.door[0].state == 0 && g.door[0].offset[1] == 0);
}

static void test_locked_pair(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_doors, &g);
    const int32_t at[3] = { 2500, 0, -15000 }, far[3] = { 0, 0, 0 };
    acr_gen1_gimmick_events ev;
    int32_t move[ACR_GEN1_MAX_DOORS][3];
    acr_gen1_gimmicks_tick(&g, at, 100, 212, move, &ev);
    EXPECT(ev.radio == 159);                /* locked: the radio line, no move */
    EXPECT(g.door[1].state == 0 && g.door[2].state == 0);
    run(&g, at, 20, NULL);
    EXPECT(g.door[1].offset[2] == 0);
    /* The script's unlock (message 0x8201): both pieces open for good, apart. */
    acr_gen1_door_unlock(&g, 1);
    EXPECT(g.door[1].state == 4 && g.door[2].state == 4 && g.door[1].radio == 0);
    run(&g, far, 200, NULL);
    EXPECT(g.door[1].state == 6 && g.door[2].state == 6);
    /* Axis 3 -> +x, axis 1 -> -x (quarter 0): they slide apart, 500 each. */
    EXPECT(g.door[1].offset[0] == 500 && g.door[2].offset[0] == -500);
}

/* Our mission files' locks (2026-12-10): a door and the piece moving with
 * it get our line (1000+, past a byte); 0 unlocks both; it then opens when
 * run into. */
static void test_own_lock(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_doors, &g);
    const int32_t at[3] = { 2500, 0, -15000 }, far[3] = { 0, 0, 0 };
    acr_gen1_gimmick_events ev;
    int32_t move[ACR_GEN1_MAX_DOORS][3];
    EXPECT(acr_gen1_door_lock(&g, 153, 0) == 2 && g.door[1].radio == 0 && g.door[2].radio == 0);
    EXPECT(acr_gen1_door_lock(&g, 153, 1008) == 2 && g.door[1].radio == 1008 && g.door[2].radio == 1008);
    acr_gen1_gimmicks_tick(&g, at, 100, 212, move, &ev);
    EXPECT(ev.radio == 1008 && g.door[1].state == 0);
    run(&g, far, 2, NULL);
    EXPECT(acr_gen1_door_lock(&g, 153, 0) == 2);
    acr_gen1_gimmicks_tick(&g, at, 100, 212, move, &ev);
    EXPECT(ev.radio == 0 && g.door[1].state == 1);   /* opening */
    EXPECT(acr_gen1_door_lock(&g, 999, 5) == 0);
}

/* Map 1's hatch (area 57): doesn't open on its own; the blade opens it,
 * standing on it or beside it. */
static void test_blade_hatch(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse("door 57 57 2 9625 -250 0 750 125 10 630 0 1 74 0 1 0 0\n", &g);
    const int32_t on[3] = { 9625, -380, 0 }, far[3] = { 12000, -380, 0 };
    acr_gen1_gimmicks_blade(&g, far, 100, 212, 300, NULL);
    EXPECT(g.door[0].state == 0);
    acr_gen1_gimmicks_blade(&g, on, 100, 212, 300, NULL);
    EXPECT(g.door[0].state == 1);
    run(&g, on, 70, NULL);
    EXPECT(g.door[0].state == 3 && g.door[0].offset[0] != 0);   /* stays open */
    /* A locked door only plays its line. */
    acr_gen1_gimmicks_parse(k_doors, &g);
    const int32_t at[3] = { 2500, 0, -15000 };
    acr_gen1_gimmick_events ev = { 0 };
    acr_gen1_gimmicks_blade(&g, at, 100, 212, 300, &ev);
    EXPECT(ev.radio == 159 && g.door[1].state == 0);
    /* Map 0's door 61 (to the generator): the blade opens it too. */
    acr_gen1_gimmicks_parse("door 61 61 0 263 0 14738 813 750 8 750 0 4 74 0 0 1 0\n", &g);
    const int32_t by61[3] = { 263, 0, 13700 };
    acr_gen1_gimmicks_blade(&g, by61, 100, 212, 300, NULL);
    EXPECT(g.door[0].state == 1);
}

/* Map 0's generator (area 285, 3,000 HP): destroyed, its stored event (kind
 * 1, a 2, b 153, c 160) unlocks the locked pair 153 / 154 and shows COM 160.
 * The gates stay shut until they are used (dispatcher 0x80090990). */
static void test_generator(void) {
    char text[1024];
    snprintf(text, sizeof text, "%sbreakable 285 285 -2496 0 17478 450 1213 3000 1 2 153 -1213 0 160 0\n", k_doors);
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(text, &g);
    EXPECT(g.breakables == 1 && g.breakable[0].hp == 3000 && g.breakable[0].kind == 1 && g.breakable[0].line == 160);
    const int32_t miss[3] = { 0, -500, 0 }, at[3] = { -2496, -500, 17478 };
    EXPECT(!acr_gen1_gimmicks_hit(&g, miss, 100, 1000));
    EXPECT(acr_gen1_gimmicks_hit(&g, at, 100, 1000));
    acr_gen1_gimmicks_hit(&g, at, 100, 1000);
    EXPECT(g.breakable[0].hp == 1000 && g.door[1].radio == 159 && !g.brokes);
    acr_gen1_gimmicks_hit(&g, at, 100, 1000);
    EXPECT(g.breakable[0].hp == 0 && g.breakable[0].offset[1] != 0);
    EXPECT(g.door[1].radio == 0 && g.door[2].radio == 0);              /* both unlocked ... */
    EXPECT(g.door[1].state == 0 && g.door[2].state == 0);              /* ... and still shut */
    EXPECT(g.brokes == 1 && g.broke[0].line == 160 && g.broke[0].kind == 1);
    EXPECT(!acr_gen1_gimmicks_hit(&g, at, 100, 1000));   /* gone */
    const int32_t gate[3] = { 2500, 0, -15000 };
    acr_gen1_gimmicks_blade(&g, gate, 100, 212, 300, NULL);            /* used: now it opens (with its partner) */
    EXPECT(g.door[1].state == 1 && g.door[2].state == 1);
    /* Map 2's gate lock (a 1): the same for one gate. */
    acr_gen1_gimmicks_parse("door 72 72 0 0 2125 -1375 1000 625 12 500 159 4 74 68 0 0 0\n"
                            "breakable 70 70 5256 2125 -6375 375 300 2000 1 1 72 1825 2125 160 0\n", &g);
    const int32_t at2[3] = { 5256, 2000, -6375 };
    acr_gen1_gimmicks_hit(&g, at2, 100, 5000);
    EXPECT(g.door[0].state == 0 && g.door[0].radio == 0 && g.brokes == 1 && g.broke[0].line == 160);
    /* Map 2's production line (kind 9, b 0): breaking it calls the mission's hook with 0; no line. */
    acr_gen1_gimmicks_parse("breakable 143 143 -3713 825 20350 1000 600 3000 9 0 0 225 825 0 0\n", &g);
    EXPECT(g.breakables == 1 && g.breakable[0].kind == 9);
    const int32_t at3[3] = { -3713, 500, 20350 };
    acr_gen1_gimmicks_hit(&g, at3, 100, 2999);
    EXPECT(!g.brokes);
    acr_gen1_gimmicks_hit(&g, at3, 100, 1);
    EXPECT(g.brokes == 1 && g.broke[0].kind == 9 && g.broke[0].target == 0 && g.broke[0].line == 0);
    /* An import from before chat 4b (no line, no command): it still breaks and unlocks. */
    acr_gen1_gimmicks_parse("door 72 72 0 0 2125 -1375 1000 625 12 500 159 4 74 68 0 0 0\n"
                            "breakable 70 70 5256 2125 -6375 375 300 2000 1 1 72\n", &g);
    acr_gen1_gimmicks_hit(&g, at2, 100, 5000);
    EXPECT(g.door[0].radio == 0 && !g.brokes);
    /* Kind 10 (a command to doors): d 1 unlocks and opens for good. */
    acr_gen1_gimmicks_parse("door 72 72 0 0 2125 -1375 1000 625 12 500 159 4 74 68 0 0 0\n"
                            "breakable 70 70 5256 2125 -6375 375 300 2000 10 1 72 1825 2125 0 1\n", &g);
    acr_gen1_gimmicks_hit(&g, at2, 100, 5000);
    EXPECT(g.door[0].state == 4 && g.door[0].radio == 0);
}

static void test_stage_move(void) {
    acr_gen1_stage s;
    memset(&s, 0, sizeof s);
    const char *obj = "o area7-model1\nv 0 0 0\nv 100 0 0\nv 100 0 100\nv 0 0 100\nf 1 2 3 4\n"
                      "o area8-model1\nv 0 0 500\nv 100 0 500\nv 100 0 600\nf 5 6 7\n";
    EXPECT(acr_gen1_stage_parse(obj, &s));
    EXPECT(s.polys == 2 && s.poly[0].area == 7 && s.poly[1].area == 8);
    int32_t fy = 0;
    EXPECT(acr_gen1_stage_floor(&s, 50, 50, -100, &fy) && fy == 0);
    /* 750 up (game y down) and 200 along game x (engine x mirrored). */
    const int32_t off[3] = { 200, -750, 0 };
    acr_gen1_stage_place_area(&s, 7, off);
    EXPECT(acr_gen1_stage_floor(&s, -150, 50, -1000, &fy) && fy == -750);
    EXPECT(!acr_gen1_stage_floor(&s, 50, 50, -100, &fy));
    EXPECT(s.poly[1].v[0][1] == 0);         /* the other area stays */
    const int32_t zero[3] = { 0, 0, 0 };
    acr_gen1_stage_place_area(&s, 7, zero);
    EXPECT(acr_gen1_stage_floor(&s, 50, 50, -100, &fy) && fy == 0);
    acr_gen1_stage_free(&s);
}

/* Map 18's lift 58 (-7,875 to -2,250 at 25, starting at the top) with
 * its call button 99, and the core 96 (game numbers as acr-import writes
 * them). */
static const char *k_lifts =
    "lift 58 58 -5625 -7875 11875 1000 438 25 -7875 -2250 0 0 0 0 0 114 78 78\n"
    "lift 95 96 0 -2250 22375 1000 438 20 -2250 0 0 0 0 0 0 114 78 78\n"
    "button 98 99 -5963 -2562 12663 125 125 58 78\n";

static void test_lift(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(k_lifts, &g);
    EXPECT(g.lifts == 2 && g.buttons == 1);
    const int l = acr_gen1_lift_find(&g, 58);
    EXPECT(l == 0 && acr_gen1_lift_find(&g, 96) == 1 && g.lift[0].way == 0);
    int32_t move[ACR_GEN1_MAX_LIFTS][3];
    const int32_t away[3] = { 20000, 0, 0 };
    for (int t = 0; t < 30; ++t) acr_gen1_lifts_tick(&g, away, 100, 212, move);
    EXPECT(g.lift[l].offset[1] == 0);             /* at its end: stays */
    /* The call button: the lift comes down, speeding up to 25 a tick and
     * slowing to a stop exactly at -2,250. */
    const int32_t at_button[3] = { -5963, -2562, 12663 };
    acr_gen1_lifts_tick(&g, at_button, 100, 212, move);
    EXPECT(g.lift[l].way == 1);
    int top = 0;
    for (int t = 0; t < 600; ++t) {
        acr_gen1_lifts_tick(&g, away, 100, 212, move);
        if (move[l][1] > top) top = move[l][1];
    }
    EXPECT(top == 25);
    EXPECT(g.lift[l].centre[1] + g.lift[l].offset[1] == -2250);
    /* Standing on it: carried and bumped (it flips back up). */
    const int32_t on[3] = { -5625, -2250 - 438, 11875 };
    EXPECT(acr_gen1_lift_under(&g.lift[l], on, 100));
    acr_gen1_lifts_tick(&g, on, 100, 212, move);
    EXPECT(g.lift[l].way == 0);
    for (int t = 0; t < 600; ++t) acr_gen1_lifts_tick(&g, on, 100, 212, move);
    EXPECT(g.lift[l].centre[1] + g.lift[l].offset[1] == -7875);   /* no second flip while on it */
    /* The core: bumped -> state 1 (map 18's win). */
    const int32_t core[3] = { 0, -2250, 22375 - 600 };
    acr_gen1_lifts_tick(&g, core, 100, 212, move);
    EXPECT(g.lift[1].way == 1);
}

/* Map 1: a hull piece (kind 0, its box -250..25) and ship 59. */
static void test_ship_and_hull(void) {
    acr_gen1_gimmicks g;
    acr_gen1_gimmicks_parse(
        "breakable 56 56 5000 -250 0 2500 1100 30000 0 0 0 -750 350\n"
        "ship 59 59 -18922 0 -7500 7500 1375 1000 -22672 -7500 -11250 17760 0 -3750 20 0 0 5 0 0\n", &g);
    EXPECT(g.breakables == 1 && g.ships == 1 && acr_gen1_breakable_find(&g, 56) == 0);
    const int32_t side[3] = { 5000, 200, -1250 };     /* the hull's side, below the deck */
    EXPECT(acr_gen1_gimmicks_hit(&g, side, 100, 30000));
    EXPECT(g.breakable[0].hp == 0);
    int32_t move[ACR_GEN1_MAX_SHIPS][3];
    acr_gen1_ships_tick(&g, move);
    EXPECT(move[0][0] == 20 && move[0][1] == 0 && move[0][2] == 0);
    /* Sails to x 17,760, turns, comes back past -22,672 and turns again. */
    int turned = 0, back = 0;
    for (int t = 0; t < 6000; ++t) {
        acr_gen1_ships_tick(&g, move);
        if (move[0][0] < 0) turned = 1;
        if (turned && move[0][0] > 0) back = 1;
    }
    EXPECT(turned && back);
    const int32_t x = g.ship[0].centre[0] + g.ship[0].offset[0];
    EXPECT(x > -22672 - 2000 && x < 17760 + 2000);
}

int main(void) {
    /* These fixtures are in the old engine x (= -(game x)); the world mirror
     * fix (acr_gen1_stage.h) is checked on its own below / in test_gen1_stage. */
    acr_gen1_world_mirror = 0;
    test_ship_and_hull();
    test_lift();
    test_parse();
    test_auto_door();
    test_coop_door();
    test_locked_pair();
    test_own_lock();
    test_blade_hatch();
    test_generator();
    test_stage_move();
    if (failures) { printf("%d failed\n", failures); return 1; }
    printf("gimmick tests passed\n");
    return 0;
}
