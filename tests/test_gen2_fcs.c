/* [Gen 2] AC2's FCS on a Gen 2 opponent's weapons (src/gen2/acr_gen2_fcs.c).
 *
 * Numbers are DOX-105's, read from an Armored Core 2 (USA) disc: classes
 * (range m, pitch, yaw, inner pitch, inner yaw, time) 0: 380, 17, 17, 15, 15,
 * 66; 1: 275, 21, 21, 17, 17, 36; 2: 405, 8, 8, 6, 6, 22; 3: 380, 15, 15,
 * 11, 11, 36; 5 locks. Weapons: EWG-RF-M15 (class 1), EWM-S608 (class 0,
 * 8 locks, 125 %), EWR-M60 (class 2, no lock). */
#include <stdio.h>
#include <string.h>

#include "acr_gen2_acfile.h"
#include "acr_gen2_fcs.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const char k_build[] =
    "fcs_class_0 = [380, 17, 17, 15, 15, 66]\n"
    "fcs_class_1 = [275, 21, 21, 17, 17, 36]\n"
    "fcs_class_2 = [405, 8, 8, 6, 6, 22]\n"
    "fcs_class_3 = [380, 15, 15, 11, 11, 36]\n"
    "fcs_max_locks = 5   # FCS w8 low byte\n";

static acr_gen1_weapon gen1_weapon(int kind, int32_t range)
{
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = (uint8_t)kind;
    w.range = range;
    w.lock_range = range;
    w.box_w = w.box_h = 300;
    w.inner_w = w.inner_h = 200;
    w.lock_ms = 1;
    w.lock_value = 100;
    w.lock_ticks = 19;
    w.max_locks = 6;
    return w;
}

int main(void)
{
    acr_gen2_acfile af;
    acr_gen2_acfile_parse(k_build, &af);   /* only the FCS lines: the rest is missing */
    const acr_gen2_fcs *fcs = &af.fcs;
    CHECK(fcs->ok);
    CHECK(fcs->max_locks == 5);
    CHECK(fcs->cls[1].range_m == 275 && fcs->cls[1].box_v == 21 && fcs->cls[1].inner_h == 17);
    CHECK(fcs->cls[0].time == 66);

    CHECK(acr_gen2_fcs_angle(0) == 0);
    CHECK(acr_gen2_fcs_angle(90) == 1024);
    CHECK(acr_gen2_fcs_angle(21) == 239);   /* 21 x 4096 / 360 = 238.9 */

    {   /* a rifle: class 1, 275 m inside its own 600 m */
        acr_gen1_weapon w = gen1_weapon(ACR_GEN1_GUN, 12525);
        const acr_gen2_weapon_lock lk = { 1, 1, 0, 0 };
        CHECK(acr_gen2_fcs_apply(fcs, &lk, &w));
        CHECK(w.lock_range == 5741);           /* 275 x 20.875 = 5740.6 */
        CHECK(w.range == 12525);               /* the shots still fly their own range */
        CHECK(w.box_w == 239 && w.box_h == 239);
        CHECK(w.inner_w == 193 && w.inner_h == 193);
        CHECK(w.lock_value == 100 && w.lock_ticks == 19);   /* guns keep Gen 1's lock time */
        CHECK(w.max_locks == 6);
    }
    {   /* a weapon that reaches less far than the class: its own range */
        acr_gen1_weapon w = gen1_weapon(ACR_GEN1_GUN, 3000);
        const acr_gen2_weapon_lock lk = { 3, 1, 0, 0 };
        CHECK(acr_gen2_fcs_apply(fcs, &lk, &w));
        CHECK(w.lock_range == 3000);
        CHECK(w.box_w == 171);                 /* 15 degrees */
    }
    {   /* missiles: class 0, 66 frames x 125 % = 82.5 frames = 30 Gen 1 steps a lock; 8 locks, FCS 5 */
        acr_gen1_weapon w = gen1_weapon(ACR_GEN1_MISSILE, 9000);
        const acr_gen2_weapon_lock lk = { 0, 8, 125, 0 };
        CHECK(acr_gen2_fcs_apply(fcs, &lk, &w));
        CHECK(w.lock_range == 7933);           /* 380 x 20.875 = 7932.5 */
        CHECK(w.box_w == 193 && w.inner_w == 171);
        CHECK(w.lock_ticks == 30);
        CHECK(w.max_locks == 5);
    }
    {   /* rockets never lock in AC2 */
        acr_gen1_weapon w = gen1_weapon(ACR_GEN1_GUN, 9000);
        const acr_gen2_weapon_lock lk = { 2, 0, 0, 0 };
        CHECK(acr_gen2_fcs_apply(fcs, &lk, &w));
        CHECK(w.box_w == 0 && w.box_h == 0 && w.lock_ms == 0);
    }
    {   /* Gen 1 weapons, blades and builds with no FCS lines are left alone */
        acr_gen1_weapon w = gen1_weapon(ACR_GEN1_GUN, 9000);
        const acr_gen1_weapon before = w;
        const acr_gen2_weapon_lock gen1 = { -1, 0, 0, 0 };
        CHECK(!acr_gen2_fcs_apply(fcs, &gen1, &w));
        acr_gen1_weapon b = gen1_weapon(ACR_GEN1_BLADE, 400);
        const acr_gen2_weapon_lock lk = { 1, 1, 0, 0 };
        CHECK(!acr_gen2_fcs_apply(fcs, &lk, &b));
        acr_gen2_fcs none;
        memset(&none, 0, sizeof none);
        CHECK(!acr_gen2_fcs_apply(&none, &lk, &w));
        CHECK(!memcmp(&w, &before, sizeof w));
    }
    {   /* [Gen2] 2026-12-10: DOX-105's sight 65 and precision 8 (w8 high byte, w9):
         * AC2's own lock rules on its weapons */
        acr_gen2_acfile af2;
        static const char k_more[] =
            "fcs_class_0 = [380, 17, 17, 15, 15, 66]\nfcs_class_1 = [275, 21, 21, 17, 17, 36]\n"
            "fcs_class_2 = [405, 8, 8, 6, 6, 22]\nfcs_class_3 = [380, 15, 15, 11, 11, 36]\n"
            "fcs_max_locks = 5\nfcs_sight = 65\nfcs_precision = 8\n";
        acr_gen2_acfile_parse(k_more, &af2);
        CHECK(af2.fcs.sight == 65 && af2.fcs.precision == 8);
        /* the cursor: 65 x 0.2 / 256 rad a frame x 2.727 frames x 651.9 units = 90.3 */
        CHECK(acr_gen2_fcs_cursor_speed(65) == 90);
        CHECK(acr_gen2_fcs_cursor_speed(30) == 42);
        CHECK(acr_gen2_fcs_cursor_speed(0) == 1);
        acr_gen1_weapon g = gen1_weapon(ACR_GEN1_GUN, 12525);
        const acr_gen2_weapon_lock lg = { 1, 1, 0, 3 };     /* a rifle shell: 3 refinements */
        CHECK(acr_gen2_fcs_apply(&af2.fcs, &lg, &g));
        CHECK(g.gen2_sight == 65 && g.gen2_lead_max == 3 && g.gen2_cursor == 90);
        acr_gen1_weapon g2 = gen1_weapon(ACR_GEN1_GUN, 12525);
        const acr_gen2_weapon_lock lg2 = { 1, 1, 0, 10 };   /* more than the FCS allows: 8 */
        acr_gen2_fcs_apply(&af2.fcs, &lg2, &g2);
        CHECK(g2.gen2_lead_max == 8);
        acr_gen1_weapon g3 = gen1_weapon(ACR_GEN1_GUN, 12525);
        const acr_gen2_weapon_lock lg3 = { 1, 1, 0, 0 };    /* an import without the shell's: the FCS's */
        acr_gen2_fcs_apply(&af2.fcs, &lg3, &g3);
        CHECK(g3.gen2_lead_max == 8);
        /* without fcs_sight (an import from before): Gen 1's lock rules stay */
        acr_gen1_weapon g4 = gen1_weapon(ACR_GEN1_GUN, 12525);
        acr_gen2_fcs_apply(fcs, &lg, &g4);
        CHECK(g4.gen2_sight == 0 && g4.gen2_cursor == 0);
    }
    {   /* an old build.toml (no FCS lines) */
        acr_gen2_acfile old;
        acr_gen2_acfile_parse("hand_part = 40\n", &old);
        CHECK(!old.fcs.ok);
    }
    if (fails) { printf("%d failures\n", fails); return 1; }
    printf("gen2_fcs ok\n");
    return 0;
}
