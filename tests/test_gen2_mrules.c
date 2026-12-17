/* [Gen2] AC2 story missions' rules (src/gen2/acr_gen2_mrules.h): made-up unit states. */
#include "../src/gen2/acr_gen2_mrules.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void run(acr_gen2_mrun *r, uint8_t *there, uint8_t *down, int ticks) {
    for (int i = 0; i < ticks && !r->result; ++i) {
        acr_gen2_mrun_step(r, there, down, ACR_GEN2_MR_UNITS, 0);
        for (int k = 0; k < ACR_GEN2_MR_UNITS; ++k)
            if (r->respawn[k]) { r->respawn[k] = 0; down[k] = 0; }
    }
}

int main(void) {
    acr_gen2_mrun r;
    uint8_t there[ACR_GEN2_MR_UNITS], down[ACR_GEN2_MR_UNITS];

    /* Raven Test: 2-7 fight, 8 sleeps until they are down, 8 down wins. */
    acr_gen2_mrun_start(&r, 125);
    CHECK(r.on && r.joins[2] && r.joins[8] && !r.joins[1] && r.asleep[8] && !r.asleep[2]);
    memset(there, 0, sizeof there); memset(down, 0, sizeof down);
    for (int k = 2; k <= 8; ++k) there[k] = 1;
    run(&r, there, down, 100);
    CHECK(!r.result && r.phase == 0);
    CHECK(acr_gen2_mrun_next_line(&r) == 6);
    for (int k = 2; k <= 7; ++k) down[k] = 1;
    int woke = 0;
    for (int i = 0; i < 200 && !woke; ++i) { acr_gen2_mrun_step(&r, there, down, ACR_GEN2_MR_UNITS, 0); woke = r.wake[8]; }
    CHECK(woke && !r.result);
    CHECK(acr_gen2_mrun_next_line(&r) == 9);
    run(&r, there, down, 50);
    CHECK(!r.result);
    down[8] = 1;
    run(&r, there, down, 2);
    CHECK(r.result == ACR_GEN2_MR_WON);
    CHECK(acr_gen2_mrun_next_line(&r) == 10 && acr_gen2_mrun_next_line(&r) == 11 && acr_gen2_mrun_next_line(&r) == -1);

    /* MT Suppression: three waves of the ten MTs, 30 down wins. */
    acr_gen2_mrun_start(&r, 118);
    memset(there, 0, sizeof there); memset(down, 0, sizeof down);
    for (int k = 0; k < 10; ++k) there[k] = 1;
    for (int wave = 0; wave < 3; ++wave) {
        CHECK(!r.result);
        for (int k = 0; k < 10; ++k) down[k] = 1;
        acr_gen2_mrun_step(&r, there, down, ACR_GEN2_MR_UNITS, 0);
        if (wave < 2) {
            CHECK(r.respawn[0] && r.respawn[9]);
            if (wave == 0) CHECK(r.respawn_at[0][0] == (int32_t)(390 * 20.875f));   /* Block B, x mirrored */
            for (int k = 0; k < 10; ++k) { r.respawn[k] = 0; down[k] = 0; }
            acr_gen2_mrun_step(&r, there, down, ACR_GEN2_MR_UNITS, 0);
        }
    }
    CHECK(r.result == ACR_GEN2_MR_WON && r.kills == 30);

    /* Eliminate Informer: the car (6) down wins; Defend the Bridge: all ten; the player down loses. */
    acr_gen2_mrun_start(&r, 137);
    memset(there, 0, sizeof there); memset(down, 0, sizeof down);
    for (int k = 0; k <= 6; ++k) there[k] = 1;
    run(&r, there, down, 50);
    CHECK(!r.result);
    down[6] = 1;
    run(&r, there, down, 1);
    CHECK(r.result == ACR_GEN2_MR_WON);
    acr_gen2_mrun_start(&r, 108);
    acr_gen2_mrun_step(&r, there, down, ACR_GEN2_MR_UNITS, 1);
    CHECK(r.result == ACR_GEN2_MR_LOST);
    acr_gen2_mrun_start(&r, 140);
    CHECK(!r.on && !acr_gen2_mrules_known(140));

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("gen2 mission rules: ok\n");
    return 0;
}
