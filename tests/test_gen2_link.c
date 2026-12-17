/* Gen 2 in a Gen 1 fight (acr_gen2_link.h): axes, units and the 60-a-second
 * clock against Gen 1's step rates. Gen 2 PR. */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "acr_gen2_link.h"
#include "acr_gen2_body.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

#define NEAR(a, b, e) (fabs((double)(a) - (double)(b)) <= (e))

static void run(acr_gen2_link *l, acr_gen1_ac *g1, acr_gen1_input in, int rate, int steps)
{
    acr_gen2_input i = acr_gen2_link_input(&in, 0);
    for (int k = 0; k < steps; ++k) acr_gen2_link_step(l, g1, &i, rate, NULL, 20000);
}

/* Steps at rate with a held tilt (1 up, -1 down, 2 both, 0 none). */
static void look(acr_gen2_link *l, acr_gen1_ac *g1, int dir, int rate, int steps)
{
    acr_gen1_input in;
    memset(&in, 0, sizeof in);
    acr_gen2_input i = acr_gen2_link_input(&in, 0);
    for (int k = 0; k < steps; ++k) {
        acr_gen2_link_step(l, g1, &i, rate, NULL, 20000);
        acr_gen2_link_look(l, g1, dir);
    }
}

static void fresh(acr_gen2_link *l, acr_gen1_ac *g1, uint16_t yaw)
{
    memset(g1, 0, sizeof *g1);
    g1->yaw = yaw;
    acr_gen2_link_init(l, &acr_gen2_tuning_ac2, &acr_gen2_test_build, &acr_gen2_test_gait);
}

int main(void)
{
    acr_gen2_link l;
    acr_gen1_ac g1;
    acr_gen1_input fwd, none, right, boost;
    memset(&none, 0, sizeof none);
    fwd = none; fwd.move = 1;
    right = none; right.turn = 1;
    boost = none; boost.boost = 1;

    /* Walking forward at yaw 0 goes along Gen 1's +z (its forward), at the
     * walk clip's pace: 30 units in 64 frames after the start clip. */
    fresh(&l, &g1, 0);
    run(&l, &g1, fwd, 60, 120);
    EXPECT(l.frames == 120);
    EXPECT(g1.z > 0);
    EXPECT(labs((long)g1.x) < 64);
    {
        const float metres = (float)g1.z / ACR_GEN2_SIM_PER_UNIT;
        EXPECT(metres > 40.0f && metres < 60.0f);   /* ~0.47 m a frame, less the start */
        EXPECT(fabsf(acr_gen2_link_kmh(&l) - 101.25f) < 3.0f);
    }

    /* Facing a quarter turn right (Gen 1 yaw 1024): forward is +x. */
    fresh(&l, &g1, 1024);
    run(&l, &g1, fwd, 60, 60);
    EXPECT(g1.x > 0 && labs((long)g1.z) < 64);
    EXPECT(g1.yaw == 1024);

    /* Turning right grows the Gen 1 yaw. */
    fresh(&l, &g1, 0);
    run(&l, &g1, right, 60, 20);
    EXPECT(g1.yaw > 0 && g1.yaw < 2048);
    {   /* Sync 2026-12-17: a half push of the right stick (or mouse aim)
         * turns slower; the d-pad / a full push (127) as AC2's buttons. */
        const uint16_t full = g1.yaw;
        acr_gen1_input half = right, push = right;
        half.stick_rx = 64; push.stick_rx = 127;
        EXPECT(acr_gen2_link_input(&half, 0).turn_amount == 64);
        EXPECT(acr_gen2_link_input(&right, 0).turn_amount == 0);
        fresh(&l, &g1, 0);
        run(&l, &g1, half, 60, 20);
        EXPECT(g1.yaw > 0 && g1.yaw < full);
        fresh(&l, &g1, 0);
        run(&l, &g1, push, 60, 20);
        EXPECT(g1.yaw == full);
        half.modern = 1;   /* SP-MODERN's own stick rules: not this */
        EXPECT(acr_gen2_link_input(&half, 0).turn_amount == 0);
    }

    /* Gen 1's own pace (22 steps a second) still runs 60 AC2 frames a second. */
    fresh(&l, &g1, 0);
    run(&l, &g1, fwd, 22, 44);
    EXPECT(l.frames == 120);
    {
        acr_gen2_link l60;
        acr_gen1_ac g60;
        fresh(&l60, &g60, 0);
        run(&l60, &g60, fwd, 60, 120);
        EXPECT(g1.z == g60.z);
    }

    /* A plain jump: squat on the ground, then up (y negative), then back down. */
    fresh(&l, &g1, 0);
    run(&l, &g1, boost, 60, 10);
    EXPECT(g1.y == 0 && l.ac.state == ACR_GEN2_ST_CROUCH);
    run(&l, &g1, none, 60, 40);
    EXPECT(g1.y < 0);
    run(&l, &g1, none, 60, 240);
    EXPECT(g1.y == 0);

    /* The same jump with the Gen 1 AC's own rules run between the steps, on
     * a stage floor (as in a fight): they used to put the rising body back
     * on the floor, and the link then started it afresh, so it only ever
     * squatted (owner's test, 2026-12-14). Then a held booster rises. */
    {
        static acr_gen1_stage st;
        static acr_gen1_ac_def def;
        const int32_t floor_[4][3] = { { -5000, 0, -5000 }, { 5000, 0, -5000 }, { 5000, 0, 5000 }, { -5000, 0, 5000 } };
        const acr_gen1_input still = { 0 };
        acr_gen2_input up = acr_gen2_link_input(&boost, 0);
        memset(&st, 0, sizeof st);
        memset(&def, 0, sizeof def);
        EXPECT(acr_gen1_stage_add(&st, floor_, 4));
        def.stage = &st;
        fresh(&l, &g1, 0);
        int32_t top = 0;
        for (int k = 0; k < 60; ++k) {   /* under 3 s at 22 steps a second */
            acr_gen1_ac_advance(&g1, &def, still, 1, 1, 1);
            acr_gen2_link_step(&l, &g1, &up, 22, &st, 20000);
            if (g1.y < top) top = g1.y;
        }
        EXPECT(l.ac.state == ACR_GEN2_ST_AIR && g1.state == ACR_GEN1_AIR);
        EXPECT(top < -20 * 64 * 20);      /* well over 20 m up */
        acr_gen2_input none2 = acr_gen2_link_input(&none, 0);
        for (int k = 0; k < 400; ++k) {   /* let go: it falls and lands */
            acr_gen1_ac_advance(&g1, &def, still, 1, 1, 1);
            acr_gen2_link_step(&l, &g1, &none2, 22, &st, 20000);
        }
        EXPECT(l.ac.state == ACR_GEN2_ST_STAND && g1.state == ACR_GEN1_GROUND && labs((long)g1.y) < 64);
        acr_gen1_stage_free(&st);
    }

    /* The arena edge stops it. */
    fresh(&l, &g1, 0);
    run(&l, &g1, fwd, 60, 60 * 60);
    EXPECT(g1.z / 64 <= 20000 && g1.z / 64 > 19900);

    /* Something else moves the Gen 1 AC (a respawn): the body follows. */
    g1.x = 64 * 5000; g1.z = 0; g1.y = 0;
    run(&l, &g1, none, 60, 1);
    EXPECT(labs((long)(g1.x - 64 * 5000)) < 64);

    /* [Gen 2] The test AC's body: AP 745 + 2870 + 1702 + 3828; defence
     * 1677 shell / 1738 energy -> factors 33 / 32; stability 64 x 1.674 x
     * 0.932 x 0.970; radiator RBG-CM6 with HOY-B999. */
    {
        acr_gen2_armour a = acr_gen2_test_armour;
        acr_gen2_body b;
        acr_gen2_body_compute(&a, &b);
        EXPECT(b.ap == 9145);
        EXPECT(b.shell_factor == 33 && b.energy_factor == 32);
        EXPECT(b.stability >= 95 && b.stability <= 97);
        EXPECT(b.heat_limit == 580.0f);
        EXPECT(b.cool > 0.29f && b.cool < 0.30f && b.cool_over > 0.88f && b.cool_over < 0.89f);
        acr_gen1_fighter f;
        memset(&f, 0, sizeof f);
        acr_gen2_body_fit(&f, &b);
        EXPECT(f.gen2 && f.ap == 9145 && f.ap_max == 9145 && f.gen2_damage_pct == 360 && f.gen2_heat_pct == 260);
        EXPECT(f.gen2_temp_limit == 5800000 && f.gen2_cool > 2900 && f.gen2_cool < 3000 && f.gen2_cool_over > 8800 && f.gen2_cool_over < 8900);
    }

    {   /* [Gen2] B6: AC2's view tilt: speeds up over 20 frames to 0.027 rad a frame, stops at 67.5 degrees */
        fresh(&l, &g1, 0);
        look(&l, &g1, 1, 60, 1);
        EXPECT(NEAR(l.pitch_speed, ACR_GEN2_LOOK_ACCEL, 1e-6) && g1.pitch_fine > 0);
        look(&l, &g1, 1, 60, 19);
        EXPECT(NEAR(l.pitch_speed, ACR_GEN2_LOOK_TOP, 1e-6));
        look(&l, &g1, 0, 60, 2);
        EXPECT(NEAR(l.pitch_speed, ACR_GEN2_LOOK_TOP - 2 * ACR_GEN2_LOOK_BRAKE, 1e-6));
        look(&l, &g1, 0, 60, 1);
        EXPECT(NEAR(l.pitch_speed, 0.0, 1e-6));               /* stops in 3 frames */
        look(&l, &g1, 1, 22, 200);
        EXPECT(NEAR(l.pitch, ACR_GEN2_LOOK_LIMIT, 1e-6));
        EXPECT(g1.pitch > 760 && g1.pitch < 772);           /* 1.1781 rad = 768 Gen 1 units, over Gen 1's 751 */
        look(&l, &g1, 2, 60, 1);                            /* both: level, eased out over 27 frames */
        EXPECT(l.pitch == 0.0f && l.look_hold == ACR_GEN2_LOOK_HOLD && g1.pitch > 700);
        look(&l, &g1, 2, 60, ACR_GEN2_LOOK_HOLD);
        EXPECT(g1.pitch == 0);
        look(&l, &g1, -1, 60, 1);                           /* a fresh press frees it at once */
        EXPECT(l.pitch < 0.0f);
    }

    {   /* the AI's overboost: lit far off on full energy, put out up close; the charge is never called off */
        fresh(&l, &g1, 0);
        run(&l, &g1, none, 60, 30);
        const int32_t full = l.stats.boost_max;
        l.ac.energy = full;
        EXPECT(acr_gen2_link_ai_overboost(&l, 400.0f, 1));
        EXPECT(!acr_gen2_link_ai_overboost(&l, 400.0f, 0));     /* not going forward */
        EXPECT(!acr_gen2_link_ai_overboost(&l, 150.0f, 1));     /* close enough already */
        l.ac.energy = full / 2;
        EXPECT(!acr_gen2_link_ai_overboost(&l, 400.0f, 1));     /* not enough energy */
        l.ac.energy = full;
        acr_gen2_input ob = acr_gen2_link_input(&fwd, 1);
        acr_gen2_link_step(&l, &g1, &ob, 60, NULL, 20000);
        EXPECT(l.ac.ob_charge > 0);
        EXPECT(!acr_gen2_link_ai_overboost(&l, 400.0f, 1));     /* charging: a press would cancel it */
        run(&l, &g1, fwd, 60, ACR_GEN2_OB_IGNITE_FRAMES + 5);
        EXPECT(l.ac.state == ACR_GEN2_ST_OVERBOOST);
        EXPECT(!acr_gen2_link_ai_overboost(&l, 400.0f, 1));     /* on and still far: keep going */
        EXPECT(acr_gen2_link_ai_overboost(&l, 50.0f, 1));       /* arrived: put it out */
        l.ac.energy = full / 5;
        EXPECT(acr_gen2_link_ai_overboost(&l, 400.0f, 1));      /* low energy: put it out */
    }

    {   /* [Gen2] the blade: the AC2 body lunges at a Gen 1 AC 30 m ahead and
         * stops at its body, and the Gen 1 battle's own lunge shifting the
         * Gen 1 AC during the swing is not taken for a teleport */
        fresh(&l, &g1, 0);
        acr_gen2_build b = acr_gen2_test_build;
        b.has_blade = 1;
        b.blade_cost = 2050;
        b.blade_wait = 38;
        acr_gen2_link_init(&l, &acr_gen2_tuning_ac2, &b, &acr_gen2_test_gait);
        run(&l, &g1, none, 60, 2);
        acr_gen1_ac foe;
        memset(&foe, 0, sizeof foe);
        foe.z = (int32_t)(30.0f * ACR_GEN2_SIM_PER_UNIT);   /* Gen 1 forward is +z */
        acr_gen2_target t;
        acr_gen2_link_target(&t, &foe);
        EXPECT(acr_gen2_link_blade_ready(&l));
        acr_gen2_input i = acr_gen2_link_input(&fwd, 0);
        i.target = &t;
        i.blade = 1;
        acr_gen2_link_step(&l, &g1, &i, 60, NULL, 20000);
        EXPECT(l.ac.state == ACR_GEN2_ST_BLADE);
        i.blade = 0;
        for (int k = 0; k < 40; ++k) {
            g1.z += 5000;                                   /* the Gen 1 lunge's shift */
            acr_gen2_link_step(&l, &g1, &i, 60, NULL, 20000);
        }
        const float gap = (float)(foe.z - g1.z) / ACR_GEN2_SIM_PER_UNIT;
        EXPECT(l.ac.state == ACR_GEN2_ST_BLADE || l.ac.state == ACR_GEN2_ST_BLADE_END);
        EXPECT(gap > ACR_GEN2_AC_RADIUS + t.radius - 0.01f && gap < 12.5f);   /* at its body, not through it */
        EXPECT(!acr_gen2_link_blade_ready(&l));
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen2 link: ok\n");
    return 0;
}
