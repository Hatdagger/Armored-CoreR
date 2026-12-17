/* Gen 1 damage (checked against the game) and the fight stepping, against the
 * VS engine as mapped in the AC1Recomp fork (docs/mapping/battle-system.md). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "acr_gen1_battle.h"
#include "aim_assist.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static const acr_gen1_input none[2];

static acr_gen1_weapon rifle(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN;
    strcpy(w.name, "RIFLE");
    w.attack = 218; w.ammo = 200; w.range = 6100;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200; w.lock_value = 60;
    w.interval = 5; w.hold = 7; w.speed = 700; w.shots = 1;   /* 7 + 5 + 1 = 13 ticks */
    return w;
}

static acr_gen1_weapon small_missile(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_MISSILE;
    strcpy(w.name, "MISSILE");
    w.attack = 830; w.ammo = 40; w.range = 8000;
    w.box_w = 200; w.box_h = 200; w.inner_w = 160; w.inner_h = 160;
    w.interval = 10; w.lock_value = 128; w.lock_ticks = (256 - 128) / 8; w.max_locks = 4;
    w.volley_a = 1; w.ignition = 1;
    w.flight = (acr_gen1_flight){ 50, 60, 80, 350, 110, 1024, 0, 1 };
    return w;
}

static acr_gen1_weapon blade(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_BLADE;
    strcpy(w.name, "LS-2001");
    w.attack = 738; w.energy = 1; w.range = ACR_GEN1_BLADE_REACH; w.charge_drain = 2050;
    return w;
}

static void setup(acr_gen1_battle *b, int32_t dist) {
    memset(b, 0, sizeof *b);
    b->step_ms = 45;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *fi = &b->f[i];
        fi->def = &def;
        fi->intercept_shot = -1;
        acr_gen1_ac_spawn(&fi->ac, &def, 0, i ? dist * 64 : 0, i ? 2048 : 0);
        fi->ap = fi->ap_max = 8384;
        fi->shell_factor = 27;
        fi->energy_factor = 32;
    }
}

static int shots_alive(const acr_gen1_battle *b) {
    int n = 0;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) n += b->shot[k].active;
    return n;
}

int main(void) {
    /* Factor from defense: the default AC's shell defense 1,604 -> 27. */
    EXPECT(acr_gen1_damage_factor(1604, 0, 0) == 27);
    EXPECT(acr_gen1_damage_factor(100000, 0, 0) >= 1);
    /* Measured in the game: rifle (attack 218) against factors 1..96. */
    static const int f[] = { 1, 10, 20, 26, 27, 28, 30, 45, 64, 96 };
    static const int ap[] = { 2, 22, 45, 58, 60, 63, 68, 102, 145, 218 };
    for (int i = 0; i < 10; ++i) EXPECT(acr_gen1_hit_ap(218, (uint8_t)f[i]) == ap[i]);
    EXPECT(acr_gen1_hit_ap(830, 27) == 233);        /* missile, measured */
    EXPECT(acr_gen1_hit_ap(738, 32) == 246);        /* LS-2001 blade on the default AC, measured */
    /* Knockback level: the blade (impact 11) on stability 38 tops out at 5. */
    EXPECT(acr_gen1_knockback_level(11, 38) == 5);
    EXPECT(acr_gen1_knockback_level(3, 38) == 3);
    EXPECT(acr_gen1_knockback_level(0, 38) == 0);

    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    const acr_gen1_actions fire[2] = { { 1, 0, 0, 0 }, { 0, 0, 0, 0 } };
    const acr_gen1_actions idle[2] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
    const acr_gen1_actions swing[2] = { { 0, 0, 1, 0 }, { 0, 0, 0, 0 } };

    /* Two ACs 3,000 apart, facing each other: the rifle locks, then hits. */
    static acr_gen1_battle b;
    setup(&b, 3000);
    for (int i = 0; i < 2; ++i) { b.f[i].weapons = 1; b.f[i].weapon[0] = rifle(); b.f[i].ammo[0] = 200; }
    EXPECT(acr_gen1_in_lock_box(&b, 0, &b.f[0].weapon[0]));
    {   /* Lock feel pass (docs/feel/lockon.md). Box axes: w bounds the yaw,
         * h the pitch. A target ~15 degrees to the side (~170 units). */
        acr_gen1_weapon *w = &b.f[0].weapon[0];
        const int32_t x = b.f[1].ac.x;
        b.f[1].ac.x += 800 * 64;
        w->box_w = 100; w->box_h = 300;
        EXPECT(!acr_gen1_in_lock_box(&b, 0, w));
        w->box_w = 300; w->box_h = 100;
        EXPECT(acr_gen1_in_lock_box(&b, 0, w));
        b.f[1].ac.x = x;
        *w = rifle();
        /* Range: the sweep's flat distance against lock_range. */
        const int32_t z = b.f[1].ac.z, z0 = b.f[0].ac.z;
        w->lock_range = 6100;
        b.f[1].ac.z = z0 + (z > z0 ? 1 : -1) * 6000 * 64;
        EXPECT(acr_gen1_in_lock_box(&b, 0, w));
        b.f[1].ac.z = z0 + (z > z0 ? 1 : -1) * 6200 * 64;
        EXPECT(!acr_gen1_in_lock_box(&b, 0, w));
        b.f[1].ac.z = z;
        *w = rifle();
    }
    {   /* AIM ASSIST (docs/ACCESSIBILITY.md): a target off to the side gives its angle
         * and the box; the pull, stepped through the sim, brings it nearer the middle. */
        const int32_t x = b.f[1].ac.x;
        b.f[1].ac.x += 900 * 64;
        int32_t dy, dp, bw, bh;
        EXPECT(acr_gen1_battle_aim_info(&b, 0, &dy, &dp, &bw, &bh) && bw == 240 && bh == 240);
        const int32_t start = dy < 0 ? -dy : dy;
        EXPECT(start > 100 && start < 400);
        const acr_gen1_actions idle2[2] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
        for (int t = 0; t < 30; ++t) {
            acr_gen1_input in[2];
            memset(in, 0, sizeof in);
            EXPECT(acr_gen1_battle_aim_info(&b, 0, &dy, &dp, &bw, &bh));
            aim_assist_apply(AIM_ASSIST_HIGH, dy, dp, bw, bh, &in[0].turn, &in[0].stick_rx, &in[0].look, &in[0].stick_ry);
            acr_gen1_battle_step(&b, in, idle2);
        }
        EXPECT(acr_gen1_battle_aim_info(&b, 0, &dy, &dp, &bw, &bh));
        EXPECT((dy < 0 ? -dy : dy) < start / 2);
        /* past the sight's range: nothing to pull toward */
        const int32_t z = b.f[1].ac.z;
        b.f[1].ac.z += (z > b.f[0].ac.z ? 1 : -1) * 9000 * 64;
        EXPECT(!acr_gen1_battle_aim_info(&b, 0, &dy, &dp, &bw, &bh));
        b.f[1].ac.z = z;
        b.f[1].ac.x = x;
        setup(&b, 3000);
        for (int i = 0; i < 2; ++i) { b.f[i].weapons = 1; b.f[i].weapon[0] = rifle(); b.f[i].ammo[0] = 200; }
    }
    /* View tilt (L2/R2): a target high above locks only when looking up. */
    {
        const int32_t y = b.f[1].ac.y;
        b.f[1].ac.y = -2000 * 64;                       /* 2,000 up, 3,000 ahead */
        EXPECT(!acr_gen1_in_lock_box(&b, 0, &b.f[0].weapon[0]));
        b.f[0].ac.pitch = 700;                          /* ~62 degrees up: 28 past it, outside 21 */
        EXPECT(!acr_gen1_in_lock_box(&b, 0, &b.f[0].weapon[0]));
        b.f[0].ac.pitch = 384;                          /* ~34 degrees: on it */
        EXPECT(acr_gen1_in_lock_box(&b, 0, &b.f[0].weapon[0]));
        /* Aiming (presentation): in the box, x = the angle up to it (- = up),
         * the hand weapon's left / right on z; out of it, the view tilt. */
        int16_t aim[3];
        b.f[0].weapon[0].aim_table = 0;
        EXPECT(acr_gen1_aim(&b, 0, aim) == 0);
        EXPECT(aim[0] < -300 && aim[0] > -400 && aim[1] == 0 && aim[2] == 0);   /* ~34 degrees up */
        b.f[0].ac.pitch = 700;
        EXPECT(acr_gen1_aim(&b, 0, aim) == 0 && aim[0] == -700);
        b.f[0].weapon[0].aim_table = 255;
        EXPECT(acr_gen1_aim(&b, 0, aim) == -1);
        b.f[0].weapon[0].aim_table = 0;
        b.f[0].ac.pitch = 0;
        b.f[1].ac.y = y;
    }
    {   /* The aiming guide (sight bit 1, VS 0x8004FC6C; ACG1PLUS
         * mapping/manual-reticle.md): three dashes 300 across, 2,048 apart,
         * the nearest 1,024 + 1,024 x step out, step 1-4 by the tick. */
        acr_gen1_weapon *w = &b.f[0].weapon[0];
        acr_gen1_guide g;
        const uint32_t tc = b.tick_count;
        EXPECT(!acr_gen1_aim_guide(&b, 0, &g));                     /* the rifle has none */
        /* A rocket: no lock box, straight down the facing (AC 0 faces +z). */
        w->guide = 1; w->straight = 1; w->box_w = w->box_h = w->inner_w = w->inner_h = 0;
        b.tick_count = 0;
        EXPECT(acr_gen1_aim_guide(&b, 0, &g) && g.step == 1 && !g.on_target);
        EXPECT(g.dash[0][0][2] == 2048 && g.dash[0][1][2] == 2048 && g.dash[1][0][2] == 4096 && g.dash[2][0][2] == 6144);
        EXPECT(g.dash[0][0][0] == -150 && g.dash[0][1][0] == 150 && g.dash[0][0][1] == 0 && g.dash[2][1][1] == 0);
        b.tick_count = 3;                                           /* step 4: marched out 3,072 more */
        EXPECT(acr_gen1_aim_guide(&b, 0, &g) && g.step == 4 && g.dash[0][0][2] == 5120 && g.dash[2][0][2] == 9216);
        b.tick_count = 4;                                           /* and round again */
        EXPECT(acr_gen1_aim_guide(&b, 0, &g) && g.step == 1 && g.dash[0][0][2] == 2048);
        /* Looking up 45 degrees: the frame tilts with the view (y + is down). */
        b.f[0].ac.pitch = 512;
        EXPECT(acr_gen1_aim_guide(&b, 0, &g));
        EXPECT(g.dash[0][0][1] > -1452 && g.dash[0][0][1] < -1444 && g.dash[0][0][2] > 1444 && g.dash[0][0][2] < 1452);
        b.f[0].ac.pitch = 0;
        /* An energy cannon's guide (box + guide): toward the target in the
         * box, from 1,024 out along the facing; a rocket never holds one. */
        *w = rifle(); w->guide = 1;
        const int32_t tx = b.f[1].ac.x;
        b.f[1].ac.x += 600 * 64;                                    /* ~11 degrees to the right */
        EXPECT(acr_gen1_in_lock_box(&b, 0, w));
        EXPECT(acr_gen1_aim_guide(&b, 0, &g) && g.on_target);
        {
            const double cx = (g.dash[2][0][0] + g.dash[2][1][0]) * 0.5, cz = (g.dash[2][0][2] + g.dash[2][1][2]) * 0.5 - 1024;
            EXPECT(cx > 0 && fabs(cx / cz - 0.2) < 0.05);
        }
        w->straight = 1;
        EXPECT(acr_gen1_aim_guide(&b, 0, &g) && !g.on_target && g.dash[2][0][0] == -150);
        /* Missiles never draw it. */
        w->straight = 0; w->kind = ACR_GEN1_MISSILE;
        EXPECT(!acr_gen1_aim_guide(&b, 0, &g));
        b.f[1].ac.x = tx;
        *w = rifle();
        b.tick_count = tc;
    }
    {
        /* Off to the right: + on z (hand weapons), on y with aim_y. */
        int16_t aim[3];
        const int32_t x = b.f[1].ac.x;
        b.f[1].ac.x += (b.f[1].ac.z > b.f[0].ac.z ? 1 : -1) * 600 * 64;
        const int t = acr_gen1_aim(&b, 0, aim);
        EXPECT(t == 0 && aim[0] == 0 && aim[1] == 0 && aim[2] != 0);
        const int16_t side = aim[2];
        b.f[0].weapon[0].aim_y = 1;
        acr_gen1_aim(&b, 0, aim);
        EXPECT(aim[1] == side && aim[2] == 0);
        b.f[0].weapon[0].aim_y = 0;
        b.f[1].ac.x = x;
    }
    int steps = 0;
    while (b.f[1].ap == 8384 && steps < 200) { acr_gen1_battle_step(&b, none, fire); ++steps; }
    EXPECT(b.f[1].ap == 8384 - 60);
    EXPECT(b.f[0].hit_flash > 0);
    /* Cadence: held fire, one shot every 13 ticks (the WG-RF35's hold;
     * its refire wait of 5 ends first), as measured. */
    {
        int fired_at[3] = { 0, 0, 0 }, n = 0;
        uint16_t ammo = b.f[0].ammo[0];
        for (int t = 1; t <= 40 && n < 3; ++t) {
            acr_gen1_battle_step(&b, none, fire);
            if (b.f[0].ammo[0] != ammo) { fired_at[n++] = t; ammo = b.f[0].ammo[0]; }
        }
        EXPECT(n == 3 && fired_at[1] - fired_at[0] == 13 && fired_at[2] - fired_at[1] == 13);
    }

    /* Gun lock (VS 0x800800E4): a target standing still locks the tick it is
     * in the inner box; a moving one takes longer, the shots go ahead of it
     * and hit; leaving the inner box drops the lock at once, though the
     * sight (outer box) still sees it. */
    {
        static acr_gen1_battle g;
        setup(&g, 4000);
        for (int i = 0; i < 2; ++i) { g.f[i].weapons = 1; g.f[i].weapon[0] = rifle(); g.f[i].ammo[0] = 200; }
        acr_gen1_battle_step(&g, none, idle);
        EXPECT(g.f[0].locked);
        /* Sliding sideways at about 75 a tick. */
        setup(&g, 4000);
        for (int i = 0; i < 2; ++i) { g.f[i].weapons = 1; g.f[i].weapon[0] = rifle(); g.f[i].ammo[0] = 200; }
        int locked_at = 0;
        for (int t = 1; t <= 20 && !locked_at; ++t) {
            g.f[1].ac.vx = 100 * 64; g.f[1].ac.vz = 0;
            acr_gen1_battle_step(&g, none, idle);
            if (g.f[0].locked) locked_at = t;
        }
        EXPECT(locked_at >= 3 && locked_at <= 12);
        /* Held on it, the lock aims further ahead each 4 ticks: to the side
         * the target is going (+x), where it will be when the shot gets there. */
        for (int t = 0; t < 8; ++t) {
            g.f[1].ac.vx = 100 * 64; g.f[1].ac.vz = 0;
            acr_gen1_battle_step(&g, none, idle);
        }
        {
            const double bearing = atan2((double)g.f[1].ac.x / 64, 4000.0) * 4096 / 6.2831853;
            const int32_t lead = g.f[0].lead_yaw >= 2048 ? g.f[0].lead_yaw - 4096 : g.f[0].lead_yaw;
            EXPECT(g.f[0].locked && lead > bearing + 40);
        }
        /* Fire: the shot goes straight and meets the moving target. */
        const int32_t ap = g.f[1].ap;
        for (int t = 0; t < 12 && g.f[1].ap == ap; ++t) {
            g.f[1].ac.vx = 100 * 64; g.f[1].ac.vz = 0;
            acr_gen1_battle_step(&g, none, t ? idle : fire);
        }
        EXPECT(g.f[1].ap < ap);
        /* 220 off the facing: inside the outer box (240), outside the inner (200). */
        setup(&g, 4000);
        for (int i = 0; i < 2; ++i) { g.f[i].weapons = 1; g.f[i].weapon[0] = rifle(); g.f[i].ammo[0] = 200; }
        acr_gen1_battle_step(&g, none, idle);
        EXPECT(g.f[0].locked);
        g.f[0].ac.yaw = (uint16_t)(4096 - 220);
        acr_gen1_battle_step(&g, none, idle);
        EXPECT(!g.f[0].locked && acr_gen1_in_lock_box(&g, 0, &g.f[0].weapon[0]));
    }

    /* At 60 steps a second a rifle shot moves 700 x 22 / 60 = 256 units a
     * step: the same speed per second as the original. */
    memset(b.shot, 0, sizeof b.shot);
    b.step_rate = 60; b.gen1_rate = 22;
    b.f[0].cooldown = 0; b.f[0].hold_left = 0;
    b.f[1].ac.x = 50000 * 64;                         /* out of the way */
    acr_gen1_battle_step(&b, none, fire);
    int found = 0;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        if (b.shot[k].active) { found = 1; EXPECT(b.shot[k].vz / 64 == 256); }
    EXPECT(found);
    /* Two shots per trigger (fire pattern 1) take two rounds. */
    memset(b.shot, 0, sizeof b.shot);
    b.f[0].cooldown = 0; b.f[0].hold_left = 0;
    b.f[0].weapon[0].shots = 2;
    {
        const uint16_t ammo = b.f[0].ammo[0];
        acr_gen1_battle_step(&b, none, fire);
        EXPECT(shots_alive(&b) == 2 && b.f[0].ammo[0] == ammo - 2);
    }
    b.f[0].weapon[0].shots = 1;

    /* Blade: its own button, not in the weapon cycle. One hit = 246 on the
     * default AC; from 650 and closer the arc hits twice (492), at 700
     * once, from 800 not at all (measured in the recomp). */
    {
        static const int dist[] = { 300, 400, 500, 550, 600, 650, 700, 800 };
        static const int hits[] = { 2, 2, 2, 2, 2, 2, 1, 0 };
        for (int d = 0; d < 16; ++d) {
            static acr_gen1_battle bb;
            setup(&bb, dist[d & 7]);
            if (d >= 8) { bb.step_rate = 60; bb.gen1_rate = 22; bb.step_ms = 16; }   /* the same at 60 steps */
            acr_gen1_fighter *me = &bb.f[0];
            me->weapons = 2;
            me->weapon[0] = rifle(); me->ammo[0] = 200;
            me->weapon[1] = blade();
            acr_gen1_battle_step(&bb, none, swing);
            EXPECT(me->swing > 0 && me->ac.energy == 28000 - 2050);
            for (int k = 0; k < 120; ++k) acr_gen1_battle_step(&bb, none, idle);
            EXPECT(me->swing == 0);
            EXPECT(bb.f[1].ap == 8384 - 246 * hits[d & 7]);
            if (bb.f[1].ap != 8384 - 246 * hits[d & 7])
                printf("  blade at %d (%s): %d hit(s)\n", dist[d & 7], d >= 8 ? "60/s" : "22/s", (8384 - bb.f[1].ap) / 246);
        }
        static acr_gen1_battle bb;
        setup(&bb, 3000);
        acr_gen1_fighter *me = &bb.f[0];
        me->weapons = 2;
        me->weapon[0] = rifle(); me->ammo[0] = 200;
        me->weapon[1] = blade();
        const acr_gen1_actions cycle[2] = { { 0, 1, 0, 0 }, { 0, 0, 0, 0 } };
        acr_gen1_battle_step(&bb, none, cycle);
        EXPECT(me->current == 0);                       /* only the gun to cycle to */
        /* Empty weapons: skipped by the switch; one that runs dry stays
         * selected until the pilot switches; with nothing left it stays. */
        {
            static acr_gen1_battle eb;
            setup(&eb, 3000);
            acr_gen1_fighter *ef = &eb.f[0];
            ef->weapons = 3;
            ef->weapon[0] = rifle(); ef->ammo[0] = 200;
            ef->weapon[1] = small_missile(); ef->ammo[1] = 0;
            ef->weapon[2] = rifle(); ef->ammo[2] = 5;
            acr_gen1_actions sw[2] = { { 0 }, { 0 } }, still[2] = { { 0 }, { 0 } };
            sw[0].next_weapon = 1;
            acr_gen1_battle_step(&eb, none, sw);
            EXPECT(ef->current == 2);                   /* the empty missile is skipped */
            ef->ammo[2] = 0;
            acr_gen1_battle_step(&eb, none, still);
            EXPECT(ef->current == 2);                   /* ran dry: no automatic swap */
            acr_gen1_battle_step(&eb, none, sw);
            EXPECT(ef->current == 0);                   /* switched away to the rifle */
            acr_gen1_battle_step(&eb, none, sw);
            EXPECT(ef->current == 0);                   /* the empty ones can't be picked again */
            ef->ammo[0] = 0;
            acr_gen1_battle_step(&eb, none, sw);
            EXPECT(ef->current == 0);                   /* nothing left: it stays */
        }
        /* Nothing in reach: the full lunge, 516 straight ahead. */
        acr_gen1_battle_step(&bb, none, swing);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(me->ac.z / 64 >= 510 && me->ac.z / 64 <= 522 && me->ac.x == 0);
        /* Not enough energy: no swing. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        me->ac.energy = 2050;
        acr_gen1_battle_step(&bb, none, swing);
        EXPECT(me->swing == 0);
        /* Steering: a target 30 degrees right turns the AC toward it at its
         * top turn rate (38 a tick) all through the swing (PP 0x80076A54),
         * so it ends up facing it (30 degrees = 341). */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 1000 * 64, 1732 * 64, 2048);
        acr_gen1_battle_step(&bb, none, swing);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(me->ac.yaw >= 338 && me->ac.yaw <= 344 && me->ac.x > 0);
        if (me->ac.yaw < 338 || me->ac.yaw > 344) printf("  steer: yaw %u\n", me->ac.yaw);
        /* Boosting into a slash: the AC's own speed is dropped (PP
         * 0x8007CAF8), so the swing moves it only the lunge's 516 ahead. */
        bb.f[1].ac.x = 1000000 * 64;               /* out of the way */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        me->ac.energy = 28000;
        me->ac.vz = -40 * 64;                      /* sliding backwards */
        acr_gen1_battle_step(&bb, none, swing);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(me->ac.z / 64 >= 470 && me->ac.z / 64 <= 522);   /* less the press step's slide */
        if (me->ac.z / 64 < 470 || me->ac.z / 64 > 522) printf("  boost-in lunge: %d\n", me->ac.z / 64);
        /* Forward held keeps the push: about 695. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        me->ac.energy = 28000;
        {
            acr_gen1_input fwd[2] = { { 0 }, { 0 } };
            fwd[0].move = 1;
            acr_gen1_battle_step(&bb, fwd, swing);
            for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, fwd, idle);
        }
        EXPECT(me->ac.z / 64 >= 680 && me->ac.z / 64 <= 760);
        if (me->ac.z / 64 < 680 || me->ac.z / 64 > 760) printf("  forward lunge: %d\n", me->ac.z / 64);
        /* Reverse-joint legs (animation 56's root: 187 to frame 7) lunge
         * shorter: 187 + the same bleeding push (141) = 328. */
        {
            static const acr_gen1_root_key rj[] = { { 5, 0, 0, -374 }, { 7, 0, 0, -749 }, { 8, 0, 0, -1124 },
                                                    { 10, 0, 0, -1499 }, { 26, 0, 0, -1595 } };
            static const acr_gen1_root_track rjt = { 26, 5, rj };
            const acr_gen1_root_track *was = def.anim[ACR_GEN1_SHOW_SWING];
            def.anim[ACR_GEN1_SHOW_SWING] = &rjt;
            acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
            me->ac.energy = 28000;
            acr_gen1_battle_step(&bb, none, swing);
            for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
            EXPECT(me->ac.z / 64 >= 318 && me->ac.z / 64 <= 338);
            if (me->ac.z / 64 < 318 || me->ac.z / 64 > 338) printf("  reverse-joint lunge: %d\n", me->ac.z / 64);
            def.anim[ACR_GEN1_SHOW_SWING] = was;
        }
        /* A target far above (more than 45 degrees up) is not sought. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        me->ac.energy = 28000;
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 0, 500 * 64, 2048);
        bb.f[1].ac.y = -1500 * 64;
        acr_gen1_battle_step(&bb, none, swing);
        EXPECT(me->swing && me->swing_target < 0);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        bb.f[1].ac.y = 0;
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 1000 * 64, 1732 * 64, 2048);
        me->ac.energy = 28000;
        /* Far to the side (70 degrees): no turn. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 2750 * 64, 1000 * 64, 2048);
        acr_gen1_battle_step(&bb, none, swing);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(me->ac.yaw == 0);
        /* Behind: a swing hits nothing. */
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 0, 400 * 64, 2048);
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 2048);
        const int32_t before = bb.f[1].ap;
        acr_gen1_battle_step(&bb, none, swing);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(bb.f[1].ap == before);
        /* Air slash (VS 0x8007F264): started in the air it flies at the
         * target and hits with the blade's attack x 3. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 0, 600 * 64, 2048);
        bb.f[1].ap = 8384;
        me->ac.state = ACR_GEN1_AIR;
        me->ac.y = -200 * 64;
        me->ac.energy = 28000;
        acr_gen1_battle_step(&bb, none, swing);
        EXPECT(me->swing > 0 && me->air_swing);
        for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&bb, none, idle);
        {
            const int32_t one = acr_gen1_hit_ap(738 * ACR_GEN1_AIR_SLASH_ATTACK_X, 32);
            EXPECT(bb.f[1].ap < 8384 && (8384 - bb.f[1].ap) % one == 0);
            if (bb.f[1].ap >= 8384 || (8384 - bb.f[1].ap) % one) printf("  air slash: took %d (one hit %d)\n", 8384 - bb.f[1].ap, one);
        }
        EXPECT(!me->air_swing && me->swing == 0);
        /* A stunning hit ends the victim's own swing (its hit state
         * replaces the swing state): two ACs swinging face to face, the
         * first to cut wins. */
        acr_gen1_ac_spawn(&me->ac, &def, 0, 0, 0);
        acr_gen1_ac_spawn(&bb.f[1].ac, &def, 0, 400 * 64, 2048);
        me->ac.energy = bb.f[1].ac.energy = 28000;
        me->ap = bb.f[1].ap = 8384;
        bb.f[1].weapons = 1; bb.f[1].weapon[0] = blade(); bb.f[1].current = 0;
        bb.f[1].weapon[0].impact = 11; me->weapon[1].impact = 11;   /* LS-2001's impact: a stunning hit */
        static acr_gen1_ac_def steady_def;
        steady_def = def;
        steady_def.stats.stability = 38;
        me->def = bb.f[1].def = &steady_def;
        const acr_gen1_actions both[2] = { { 0, 0, 1, 0 }, { 0, 0, 1, 0 } };
        acr_gen1_battle_step(&bb, none, both);
        EXPECT(me->swing > 0 && bb.f[1].swing > 0);
        for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&bb, none, idle);
        EXPECT(bb.f[1].ap < 8384 && me->ap == 8384);
        if (!(bb.f[1].ap < 8384 && me->ap == 8384)) printf("  face-off: me %d them %d stag %d/%d\n", me->ap, bb.f[1].ap, me->stagger, bb.f[1].stagger);
        bb.f[1].weapons = 0;
        me->def = bb.f[1].def = &def;
    }

    /* Cannon stance: a two-legged AC crouches first, four legs need the
     * ground, caterpillars and Human PLUS fire freely. */
    setup(&b, 3000);
    b.f[0].weapons = 1; b.f[0].weapon[0] = rifle(); b.f[0].ammo[0] = 200;
    b.f[0].weapon[0].stance = 1;
    b.f[0].legs = ACR_GEN1_LEGS_TWO;
    /* Standing, the cannon is stowed: no lock, no aim pose (owner, 2026-12-01). */
    for (int k = 0; k < 30; ++k) acr_gen1_battle_step(&b, none, idle);
    EXPECT(!b.f[0].locked && !b.f[0].lock_lead);
    {
        int16_t aim_[3];
        EXPECT(acr_gen1_aim(&b, 0, aim_) == -1);
    }
    acr_gen1_battle_step(&b, none, fire);
    EXPECT(shots_alive(&b) == 0 && b.f[0].kneeling);
    EXPECT(!b.f[0].locked);   /* still going down */
    for (int k = 0; k < 12; ++k) acr_gen1_battle_step(&b, none, fire);
    EXPECT(b.f[0].ammo[0] < 200);
    b.f[0].legs = ACR_GEN1_LEGS_FOUR;
    b.f[0].ac.state = ACR_GEN1_AIR;
    EXPECT(!acr_gen1_stance_ok(&b.f[0]));
    b.f[0].legs = ACR_GEN1_LEGS_TRACKS;
    EXPECT(acr_gen1_stance_ok(&b.f[0]));
    b.f[0].legs = ACR_GEN1_LEGS_FOUR;
    b.f[0].human_plus = 1;
    EXPECT(acr_gen1_stance_ok(&b.f[0]));

    /* Weapons pass (2026-11-27). Standing up (VS 0x800822C0 / 0x80085050):
     * moving does nothing while the refire wait runs; once it is 0 the AC
     * stands up for as long as the kneel took, with the controls held. */
    {
        static acr_gen1_battle kb;
        setup(&kb, 3000);
        acr_gen1_fighter *me = &kb.f[0];
        me->weapons = 1; me->weapon[0] = rifle(); me->ammo[0] = 200;
        me->weapon[0].stance = 1;
        me->legs = ACR_GEN1_LEGS_TWO;
        for (int k = 0; k < 13; ++k) acr_gen1_battle_step(&kb, none, fire);
        EXPECT(me->kneeling && me->ammo[0] < 200);
        acr_gen1_input mv[2];
        memset(mv, 0, sizeof mv);
        mv[0].move = 1;
        while (me->cooldown || me->hold_left) {
            acr_gen1_battle_step(&kb, mv, idle);
            EXPECT(me->kneeling);
        }
        acr_gen1_battle_step(&kb, mv, idle);
        EXPECT(!me->kneeling && me->stand_ms > 0);
        const int32_t z0 = me->ac.z;
        int steps = 0;
        while (me->stand_ms > 0 && steps < 40) { acr_gen1_battle_step(&kb, mv, idle); ++steps; }
        EXPECT(steps >= 8 && steps <= 10);              /* 400 ms at 45 ms a step */
        EXPECT(me->ac.z == z0);                         /* held in place while standing */
        acr_gen1_battle_step(&kb, mv, fire);
        EXPECT(!me->kneeling || me->stand_ms == 0);
    }
    /* Weapon switch (VS 0x80083044): the pick waits for the refire wait. */
    {
        static acr_gen1_battle sb;
        setup(&sb, 3000);
        acr_gen1_fighter *me = &sb.f[0];
        me->weapons = 2; me->weapon[0] = rifle(); me->weapon[1] = rifle();
        me->ammo[0] = me->ammo[1] = 200;
        const acr_gen1_actions next[2] = { { 0, 1, 0, 0 }, { 0, 0, 0, 0 } };
        acr_gen1_battle_step(&sb, none, fire);
        EXPECT(me->cooldown > 0);
        acr_gen1_battle_step(&sb, none, next);
        EXPECT(me->current == 0 && me->switch_pending && me->switch_to == 1);
        int steps = 0;
        while (me->current == 0 && steps < 40) { acr_gen1_battle_step(&sb, none, idle); ++steps; }
        EXPECT(me->current == 1 && !me->switch_pending && me->cooldown == 0);
        acr_gen1_battle_step(&sb, none, next);           /* nothing to wait for: at once */
        EXPECT(me->current == 0);
        /* An empty weapon is skipped. */
        me->ammo[1] = 0;
        acr_gen1_battle_step(&sb, none, next);
        EXPECT(me->current == 0 && !me->switch_pending);
    }
    /* Cannon kick: slot recoil and the push (VS 0x80081E80). */
    EXPECT(acr_gen1_cannon_kick(10, 32, 1000, 5000) == 4);
    EXPECT(acr_gen1_cannon_kick(0, 32, 1000, 5000) == 0);
    EXPECT(acr_gen1_cannon_kick(255, 256, 100, 100) == ((64u * 75u / 32u + 1u) * 256u >> 8));
    {
        static acr_gen1_battle cb;
        setup(&cb, 3000);
        acr_gen1_fighter *me = &cb.f[0];
        me->weapons = 1; me->weapon[0] = rifle(); me->ammo[0] = 200;
        me->weapon[0].stance = 1; me->weapon[0].kick = 40;
        me->legs = ACR_GEN1_LEGS_TRACKS;               /* fires at once */
        acr_gen1_battle_step(&cb, none, fire);
        for (int k = 0; k < 3; ++k) acr_gen1_battle_step(&cb, none, idle);
        EXPECT(me->ac.z < 0);                           /* pushed back, away from the shot */
        setup(&cb, 3000);
        me->weapons = 1; me->weapon[0] = rifle(); me->ammo[0] = 200;
        me->weapon[0].stance = 1; me->weapon[0].kick = 40;
        me->legs = ACR_GEN1_LEGS_TWO; me->human_plus = 1;
        acr_gen1_battle_step(&cb, none, fire);
        for (int k = 0; k < 3; ++k) acr_gen1_battle_step(&cb, none, idle);
        EXPECT(me->ac.z == 0);                          /* Human PLUS on the ground: no kick */
    }

    /* Missiles: the cursor reaches the target, then (256 - 128) / 8 = 16
     * ticks make a lock; the volley leaves 4 ticks after fire. The game
     * launched 0.93 s (about 20 ticks) after the target entered the box. */
    {
        static acr_gen1_battle mb;
        setup(&mb, 3000);
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
        int t = 0;
        while (mb.f[0].ammo[0] == 40 && t < 60) { acr_gen1_battle_step(&mb, none, fire); ++t; }
        EXPECT(t >= 18 && t <= 24);
        EXPECT(mb.f[0].ammo[0] == 39 && shots_alive(&mb) == 1);
        /* It flies to the target and hits for 233. */
        for (int k = 0; k < 40 && shots_alive(&mb); ++k) acr_gen1_battle_step(&mb, none, idle);
        EXPECT(mb.f[1].ap == 8384 - 233);
        /* Held off fire, the locks stack up to the FCS / weapon cap, and one
         * press sends a volley per lock. */
        setup(&mb, 3000);
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
        for (int k = 0; k < 120; ++k) acr_gen1_battle_step(&mb, none, idle);
        EXPECT(mb.f[0].locks == 4);
        {   /* the locking beep (sound 47) ran while locking, and stops at the cap */
            const uint8_t tones = mb.f[0].tones;
            EXPECT(tones > 4);
            for (int k = 0; k < 10; ++k) acr_gen1_battle_step(&mb, none, idle);
            EXPECT(mb.f[0].tones == tones);
        }
        for (int k = 0; k < 20; ++k) acr_gen1_battle_step(&mb, none, k == 0 ? fire : idle);
        EXPECT(mb.f[0].ammo[0] == 36 && mb.f[0].locks == 0);
        /* A target well off to the side never starts a lock. */
        setup(&mb, 3000);
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
        mb.f[1].ac.x = 2500 * 64;
        for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&mb, none, fire);
        EXPECT(mb.f[0].ammo[0] == 40 && mb.f[0].locks == 0);
        /* A missile that passes its target and leaves the cone gives up. */
        setup(&mb, 3000);
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
        while (mb.f[0].ammo[0] == 40) acr_gen1_battle_step(&mb, none, fire);
        mb.f[1].ac.z = -3000 * 64;                    /* the target is suddenly behind */
        for (int k = 0; k < 6; ++k) acr_gen1_battle_step(&mb, none, idle);
        int gave_up = 0;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) if (mb.shot[k].active && (mb.shot[k].flags & 2)) gave_up = 1;
        EXPECT(gave_up);
        /* Launch tubes (2026-12-02): a triple (WM-PS-2's tubes, raised) leaves
         * along each tube, 1 / 20 / 34 degrees up, from the tube's base; a dual
         * (WM-P4001's) fans out left and right. */
        {
            static const int16_t ps2[3][5] = { { -63, 187, -26, 15, 0 }, { -63, 190, -29, 229, 0 }, { -63, 190, -35, 386, 0 } };
            setup(&mb, 3000);
            acr_gen1_weapon tw = small_missile();
            tw.volley_a = 3; tw.max_locks = 1; tw.ignition = 10;   /* coasting: the start heading holds */
            tw.tubes[0] = 3;
            memcpy(tw.tube[0], ps2, sizeof ps2);
            mb.f[0].weapons = 1; mb.f[0].weapon[0] = tw; mb.f[0].ammo[0] = 40;
            while (mb.f[0].ammo[0] == 40) acr_gen1_battle_step(&mb, none, fire);
            EXPECT(mb.f[0].ammo[0] == 37);
            int seen = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                const acr_gen1_shot *s = &mb.shot[k];
                if (!s->active || !s->missile) continue;
                int best = 0;
                for (int n = 1; n < 3; ++n)
                    if (abs(s->pitch - ps2[n][3]) < abs(s->pitch - ps2[best][3])) best = n;
                EXPECT(abs(s->pitch - ps2[best][3]) < 40);   /* the tube, plus a quarter of the lock */
                EXPECT(s->pitch > -40);                       /* level or climbing */
                seen |= 1 << best;
            }
            EXPECT(seen == 7);
            static const int16_t p4001[2][5] = { { -56, 185, -41, 211, -212 }, { -36, 178, -48, 211, 208 } };
            setup(&mb, 3000);
            tw = small_missile();
            tw.volley_a = 2; tw.max_locks = 1; tw.ignition = 10;
            tw.tubes[0] = 2;
            memcpy(tw.tube[0], p4001, sizeof p4001);
            mb.f[0].weapons = 1; mb.f[0].weapon[0] = tw; mb.f[0].ammo[0] = 40;
            while (mb.f[0].ammo[0] == 40) acr_gen1_battle_step(&mb, none, fire);
            int left = 0, right = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                const acr_gen1_shot *s = &mb.shot[k];
                if (!s->active || !s->missile) continue;
                const int32_t d = (int32_t)((s->yaw - mb.f[0].ac.yaw + 2048) & 4095) - 2048;
                if (d < -150) ++left;
                if (d > 150) ++right;
            }
            EXPECT(left == 1 && right == 1);
            /* The vertical missile (kind 4, WM-SMSS24): its tube, raised 45
             * degrees with the selected launcher, stands straight up. Until
             * ignition it rises as launched (no push, no fall) while its
             * heading turns toward the target (rules 44), then the thrust
             * bends it down onto the target. */
            static const int16_t smss[1][5] = { { -49, 184, -53, 1024, -2048 } };
            setup(&mb, 3000);
            tw = small_missile();
            tw.max_locks = 1; tw.ignition = 20;
            tw.flight = (acr_gen1_flight){ 120, 160, 60, 300, 90, 1024, 4, 3 };
            tw.tubes[0] = 1;
            memcpy(tw.tube[0], smss, sizeof smss);
            mb.f[0].weapons = 1; mb.f[0].weapon[0] = tw; mb.f[0].ammo[0] = 40;
            while (mb.f[0].ammo[0] == 40) acr_gen1_battle_step(&mb, none, fire);
            int up = 0, vy0 = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
                if (mb.shot[k].active && mb.shot[k].missile) { up = mb.shot[k].pitch > 900; vy0 = mb.shot[k].vy; }
            EXPECT(up && vy0 < -90 * 64);                 /* leaves near vertical, rising */
            for (int k = 0; k < 10; ++k) acr_gen1_battle_step(&mb, none, idle);
            int still = 0, turned = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
                if (mb.shot[k].active && mb.shot[k].missile) {
                    still = mb.shot[k].vy == vy0;          /* still rising as launched before it lights */
                    turned = mb.shot[k].pitch < 500;       /* while its nose turns down to the target */
                }
            EXPECT(still);
            EXPECT(turned);
            for (int k = 0; k < 60 && mb.f[1].ap == mb.f[1].ap_max; ++k) acr_gen1_battle_step(&mb, none, idle);
            EXPECT(mb.f[1].ap < mb.f[1].ap_max);         /* lit: came down onto the target 3,000 away */
        }
        /* SP-JAM: locks on a jammer break (5% a tick), so they rarely stack. */
        setup(&mb, 3000);
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
        mb.f[1].jammer = 1;
        int broke = 0;
        for (int k = 0; k < 400; ++k) {
            const uint8_t l = mb.f[0].locks;
            acr_gen1_battle_step(&mb, none, idle);
            if (mb.f[0].locks < l) ++broke;
        }
        EXPECT(broke > 0);
        /* The interceptor: with chance 128 / 128 it reacts every tick and
         * shoots down an incoming missile now and then. */
        int downed = 0;
        for (int run = 0; run < 20; ++run) {
            setup(&mb, 4000);
            mb.rng = (uint32_t)run + 1;
            static acr_gen1_ac_def tough;
            tough = def;
            tough.stats.intercept_chance = 128;
            tough.stats.intercept_angle = 128;
            mb.f[1].def = &tough;
            mb.f[0].weapons = 1; mb.f[0].weapon[0] = small_missile(); mb.f[0].ammo[0] = 40;
            while (mb.f[0].ammo[0] == 40) acr_gen1_battle_step(&mb, none, fire);
            for (int k = 0; k < 60 && shots_alive(&mb); ++k) acr_gen1_battle_step(&mb, none, idle);
            if (mb.f[1].ap == 8384) ++downed;
        }
        EXPECT(downed > 0 && downed < 20);
    }
    /* The interceptor's cone follows the view tilt (VS 0x80082B70: up / down
     * against player block +0x218), and it fires from the core's point. */
    {
        static acr_gen1_battle ib;
        static acr_gen1_ac_def keen;
        int fired[2] = { 0, 0 };
        for (int tilt = 0; tilt < 2; ++tilt) {
            setup(&ib, 4000);
            keen = def;
            keen.stats.intercept_chance = 128;
            keen.stats.intercept_angle = 20;                     /* +-80: about 7 degrees */
            ib.f[1].def = &keen;
            ib.f[1].intercept_at[0] = 0; ib.f[1].intercept_at[1] = 600; ib.f[1].intercept_at[2] = 250;
            ib.f[1].intercept_at_ok = 1;
            ib.f[1].ac.pitch_fine = (tilt ? 340 : 0) * 256;     /* looking 30 degrees up, or level */
            ib.f[1].ac.pitch = (int16_t)(tilt ? 340 : 0);
            acr_gen1_shot *m = &ib.shot[0];
            memset(m, 0, sizeof *m);
            m->active = 1; m->missile = 1; m->owner = 0; m->target = 1; m->serial = 1;
            m->flight = (acr_gen1_flight){ 50, 600, 80, 350, 110, 1024, 0 };
            m->ignition = 500;
            /* 3,000 toward player 1's foe and 1,730 up from its interceptor point (30 degrees) */
            const int64_t dx = ib.f[0].ac.x - ib.f[1].ac.x, dz = ib.f[0].ac.z - ib.f[1].ac.z;
            const int64_t len = (int64_t)sqrt((double)(dx / 64) * (dx / 64) + (double)(dz / 64) * (dz / 64));
            m->x = ib.f[1].ac.x + (int32_t)(dx / 64 * 3000 / len * 64);
            m->z = ib.f[1].ac.z + (int32_t)(dz / 64 * 3000 / len * 64);
            m->y = ib.f[1].ac.y - (600 + 1730) * 64;
            const uint8_t seq = ib.f[1].intercept_seq;
            acr_gen1_battle_step(&ib, none, idle);
            fired[tilt] = ib.f[1].intercept_seq != seq;
            if (fired[tilt]) EXPECT(ib.f[1].intercept_from[1] == ib.f[1].ac.y - 600 * 64 ||
                                    ib.f[1].intercept_from[1] / 64 == (ib.f[1].ac.y - 600 * 64) / 64);
        }
        EXPECT(!fired[0] && fired[1]);
    }

    /* Round result: knock-out, double knock-out, time up on AP. */
    setup(&b, 3000);
    EXPECT(acr_gen1_battle_result(&b, 0) == 0);
    EXPECT(acr_gen1_battle_result(&b, 1) == 3);
    b.f[1].ap = 100;
    EXPECT(acr_gen1_battle_result(&b, 1) == 1);
    b.f[0].ap = 0;
    EXPECT(acr_gen1_battle_result(&b, 0) == 2);
    b.f[1].ap = 0;
    EXPECT(acr_gen1_battle_result(&b, 0) == 3);

    /* Camera swing (VS 0x8008774C): toward half the target's angle at 20 a
     * tick while it is in the sight, back to 0 otherwise. The disc's 3/4 at
     * 64 while a missile flies at it was taken out (owner, 2026-12-03). */
    {
        static acr_gen1_battle cb;
        setup(&cb, 3000);
        cb.f[0].last_missile = cb.f[1].last_missile = -1;
        cb.f[0].weapon[0] = rifle();
        cb.f[0].weapons = 1;
        cb.f[0].ammo[0] = 200;
        acr_gen1_ac_set_yaw(&cb.f[0].ac, 60);              /* target 60 to the left (bearing -60) */
        acr_gen1_actions none_act[2] = { { 0, 0, 0, 0 }, { 0, 0, 0, 0 } };
        acr_gen1_battle_step(&cb, none, none_act);
        EXPECT(cb.f[0].cam_yaw == -20 && cb.f[0].cam_yaw_prev == 0);
        for (int t = 0; t < 5; ++t) acr_gen1_battle_step(&cb, none, none_act);
        EXPECT(cb.f[0].cam_yaw == -30 && cb.f[0].cam_pitch == 0);
        cb.f[1].ap = 0;                                    /* gone: back to 0 */
        acr_gen1_battle_step(&cb, none, none_act);
        EXPECT(cb.f[0].cam_yaw == -10);
        cb.f[1].ap = 8384;
        cb.shot[5].active = 1; cb.shot[5].missile = 1; cb.shot[5].owner = 0;
        cb.shot[5].y = -100000 * 64; cb.shot[5].flight.life = 1000;
        cb.f[0].last_missile = 5;
        acr_gen1_ac_set_yaw(&cb.f[0].ac, 2048 + 600);      /* facing away: not in the sight */
        acr_gen1_battle_step(&cb, none, none_act);
        EXPECT(cb.f[0].cam_yaw == 0);                      /* a missile out no longer pulls the camera */
    }

    /* Four ACs in two teams (co-op): targets are enemies only, shots and
     * blades hit teammates too, the round goes by team. */
    {
        static const acr_gen1_input none4[ACR_GEN1_MAX_FIGHTERS];
        static const acr_gen1_actions none_act4[ACR_GEN1_MAX_FIGHTERS];
        static acr_gen1_battle q;
        /* 0 and 1 (team 0) face +z; enemies 2 and 3 (team 1) face them. */
        const int32_t pos[4][2] = { { 0, 0 }, { 0, 1200 }, { 0, 3000 }, { 3000, 3000 } };
        #define SETUP4() do { \
            memset(&q, 0, sizeof q); q.step_ms = 45; q.count = 4; \
            for (int i = 0; i < 4; ++i) { \
                acr_gen1_fighter *fi = &q.f[i]; \
                fi->def = &def; fi->intercept_shot = -1; fi->swing_target = -1; fi->last_missile = -1; \
                acr_gen1_ac_spawn(&fi->ac, &def, pos[i][0] * 64, pos[i][1] * 64, i < 2 ? 0 : 2048); \
                fi->ap = fi->ap_max = 8384; fi->shell_factor = 27; fi->energy_factor = 32; \
                fi->team = (uint8_t)(i >= 2); \
                fi->weapon[0] = rifle(); fi->weapon[1] = small_missile(); fi->weapon[2] = blade(); \
                fi->weapons = 3; for (int k = 0; k < 3; ++k) fi->ammo[k] = fi->weapon[k].ammo; \
            } \
            acr_gen1_battle_retarget(&q); \
        } while (0)
        SETUP4();
        EXPECT(acr_gen1_battle_fighters(&q) == 4);
        EXPECT(acr_gen1_battle_team(&q, 1) == 0 && acr_gen1_battle_team(&q, 3) == 1);
        /* 0 looks past its teammate (in the box) at enemy 2. */
        EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        EXPECT(acr_gen1_battle_target(&q, 1) == 2);
        EXPECT(acr_gen1_battle_target(&q, 2) == 1);           /* the nearest in its box */
        for (int i = 0; i < 4; ++i) EXPECT(acr_gen1_battle_team(&q, acr_gen1_battle_target(&q, i)) != acr_gen1_battle_team(&q, i));
        /* The user's lock rules. Starting a lock with two enemies side by
         * side: the closer. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[1].ac, &def, -3000 * 64, 0, 0);
        acr_gen1_ac_spawn(&q.f[2].ac, &def, 150 * 64, 3000 * 64, 2048);
        acr_gen1_ac_spawn(&q.f[3].ac, &def, -150 * 64, 2400 * 64, 2048);
        q.targeted = 0;
        acr_gen1_battle_retarget(&q);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3);
        /* Switch target: the next one in the sight, then round again. */
        acr_gen1_actions sw4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        sw4[0].switch_target = 1;
        acr_gen1_battle_retarget_acts(&q, sw4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        acr_gen1_battle_retarget_acts(&q, sw4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3);
        acr_gen1_battle_retarget_acts(&q, none_act4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3);
        /* One gun only: weapon switch swaps targets too (not with two weapons). */
        acr_gen1_actions nx4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        nx4[0].next_weapon = 1;
        acr_gen1_battle_retarget_acts(&q, nx4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3);
        q.f[0].weapon[1] = blade();
        acr_gen1_battle_retarget_acts(&q, nx4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        q.f[0].weapon[1] = small_missile();
        acr_gen1_battle_retarget_acts(&q, sw4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3);
        /* Crossing: locked on 2, enemy 3 passes in front of it; the lock stays on 2. */
        acr_gen1_battle_retarget_acts(&q, sw4);
        EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        for (int x = 1500; x >= -1500; x -= 250) {
            acr_gen1_ac_spawn(&q.f[3].ac, &def, x * 64, 1800 * 64, 2048);
            acr_gen1_battle_retarget(&q);
            EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        }
        SETUP4();
        /* Friendly fire: 0's rifle shots run into teammate 1, standing in the way. */
        acr_gen1_actions fire4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        fire4[0].fire = 1;
        for (int t = 0; t < 40; ++t) acr_gen1_battle_step(&q, none4, fire4);
        EXPECT(q.f[1].ap < q.f[1].ap_max);
        EXPECT(q.f[2].ap == q.f[2].ap_max);
        EXPECT(q.f[0].hit_flash == 0);                       /* no "HIT" for hitting a friend */
        /* Teammate out of the way: the shots reach the enemy. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[1].ac, &def, -3000 * 64, 0, 0);
        for (int t = 0; t < 40; ++t) acr_gen1_battle_step(&q, none4, fire4);
        EXPECT(q.f[2].ap < q.f[2].ap_max);
        EXPECT(acr_gen1_battle_target(&q, 0) == 2);
        /* Missiles: launched at the target, they keep it. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[1].ac, &def, -3000 * 64, 0, 0);
        acr_gen1_actions next4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        next4[0].next_weapon = 1;
        acr_gen1_battle_step(&q, none4, next4);
        EXPECT(q.f[0].current == 1);
        int launched = 0, ok_target = 1;
        for (int t = 0; t < 200; ++t) {
            acr_gen1_battle_step(&q, none4, fire4);
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
                if (q.shot[k].active && q.shot[k].missile && q.shot[k].owner == 0) { ++launched; if (q.shot[k].target != 2) ok_target = 0; }
        }
        EXPECT(launched > 0 && ok_target);
        /* The blade seeks the enemy, not the teammate just ahead, but hits the teammate in its arc. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[1].ac, &def, 0, 300 * 64, 0);
        acr_gen1_ac_spawn(&q.f[2].ac, &def, 0, 2000 * 64, 2048);
        acr_gen1_actions slash4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        slash4[0].blade = 1;
        acr_gen1_battle_step(&q, none4, slash4);
        EXPECT(q.f[0].swing_target == 2);
        for (int t = 0; t < 40; ++t) acr_gen1_battle_step(&q, none4, none_act4);
        EXPECT(q.f[1].ap < q.f[1].ap_max);
        /* Teams: the round goes on while one of a team stands. */
        SETUP4();
        EXPECT(acr_gen1_battle_result(&q, 0) == 0);
        q.f[2].ap = 0;
        EXPECT(acr_gen1_battle_result(&q, 0) == 0);
        acr_gen1_battle_retarget(&q);
        EXPECT(acr_gen1_battle_target(&q, 0) == 3 && acr_gen1_battle_target(&q, 1) == 3);
        q.f[3].ap = 0;
        EXPECT(acr_gen1_battle_result(&q, 0) == 1);
        SETUP4();
        q.f[0].ap = 0;
        EXPECT(acr_gen1_battle_result(&q, 0) == 0);
        q.f[2].ap = 100;                                      /* time up: 8384 vs 8484 */
        EXPECT(acr_gen1_battle_result(&q, 1) == 2);
        /* Three ACs: two against one. */
        SETUP4();
        q.count = 3;
        acr_gen1_battle_retarget(&q);
        EXPECT(acr_gen1_battle_target(&q, 0) == 2 && acr_gen1_battle_target(&q, 2) == 1);
        q.f[2].ap = 0;
        EXPECT(acr_gen1_battle_result(&q, 0) == 1);
        /* SP-MODERN with teams: hard lock pins the picked enemy and holds it
         * when it leaves the sight, even with another enemy nearer. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[1].ac, &def, -3000 * 64, 0, 0);
        q.f[0].modern = 1;
        acr_gen1_actions hl4[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
        hl4[0].hard_lock = 1;
        acr_gen1_battle_step(&q, none4, hl4);
        EXPECT(q.f[0].hard_lock && acr_gen1_battle_target(&q, 0) == 2);
        acr_gen1_ac_spawn(&q.f[2].ac, &def, 3000 * 64, 0, 2048);            /* off to the side */
        acr_gen1_ac_spawn(&q.f[3].ac, &def, 0, -1500 * 64, 2048);           /* nearer, behind */
        for (int t = 0; t < 5; ++t) acr_gen1_battle_step(&q, none4, none_act4);
        EXPECT(q.f[0].hard_lock && acr_gen1_battle_target(&q, 0) == 2);
        EXPECT(q.f[0].look_yaw > 1024 - 16 && q.f[0].look_yaw < 1024 + 16);  /* the camera on 2 */
        q.f[2].ap = 0;                                                        /* down: the lock drops */
        for (int t = 0; t < 2; ++t) acr_gen1_battle_step(&q, none4, none_act4);
        EXPECT(!q.f[0].hard_lock && acr_gen1_battle_target(&q, 0) == 3);
        /* Missile locks spread (owner, 2026-12-01): two enemies in the box and
         * an FCS with 4 locks: 2 on each, the main target first; after each
         * lock the cursor is back in the centre and hidden for that tick; with
         * every lock taken there's no cursor. */
        SETUP4();
        acr_gen1_ac_spawn(&q.f[3].ac, &def, 500 * 64, 3000 * 64, 2048);      /* beside 2, both in the box */
        q.f[1].ac.x = -100000 * 64;                                           /* the teammate out of the way */
        q.f[0].current = 1;
        acr_gen1_battle_retarget(&q);
        {
            int first = -1, hidden_after_lock = 1, prev_locks = 0;
            for (int t = 0; t < 400 && q.f[0].locks < 4; ++t) {
                acr_gen1_battle_step(&q, none4, none_act4);
                if (q.f[0].locks > prev_locks) {
                    if (first < 0) first = q.f[0].lock_on[0];
                    if (acr_gen1_battle_seek(&q, 0) != -1 || q.f[0].cursor_yaw || q.f[0].cursor_pitch) hidden_after_lock = 0;
                    prev_locks = q.f[0].locks;
                }
            }
            EXPECT(q.f[0].locks == 4);
            EXPECT(acr_gen1_battle_locks_on(&q, 0, 2) == 2 && acr_gen1_battle_locks_on(&q, 0, 3) == 2);
            EXPECT(first == acr_gen1_battle_target_any(&q, 0));
            EXPECT(hidden_after_lock);
            acr_gen1_battle_step(&q, none4, none_act4);
            EXPECT(acr_gen1_battle_seek(&q, 0) == -1);
            if (q.f[0].locks != 4) printf("  spread: %d locks (2: %d, 3: %d)\n", q.f[0].locks,
                                           acr_gen1_battle_locks_on(&q, 0, 2), acr_gen1_battle_locks_on(&q, 0, 3));
            /* one leaves the box: only its locks go */
            q.f[3].ac.x = 100000 * 64;
            acr_gen1_battle_step(&q, none4, none_act4);
            EXPECT(acr_gen1_battle_locks_on(&q, 0, 3) == 0 && acr_gen1_battle_locks_on(&q, 0, 2) == 2);
        }
        #undef SETUP4
    }
    /* Modern controls: a smaller sight that lags the facing, part-way lead,
     * slower missile locks, a dearer blade with a recovery. */
    {
        static acr_gen1_battle mb;
        acr_gen1_actions na[2] = { { 0 }, { 0 } };
        setup(&mb, 3000);
        mb.f[0].last_missile = mb.f[1].last_missile = -1;
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = rifle(); mb.f[0].ammo[0] = 200;
        /* Target ~19 degrees off: inside the rifle's 21-degree box, outside 30 % of it. */
        acr_gen1_ac_set_yaw(&mb.f[0].ac, 216);
        EXPECT(acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));
        mb.f[0].modern = 1;
        acr_gen1_battle_step(&mb, none, na);
        EXPECT(!acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));
        /* Facing it: in the sight. A sudden turn away leaves the sight behind for a moment. */
        acr_gen1_ac_set_yaw(&mb.f[0].ac, 0); mb.f[0].look_yaw = 0;
        for (int t = 0; t < 10; ++t) acr_gen1_battle_step(&mb, none, na);
        EXPECT(mb.f[0].sight_yaw == 0 && !acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));   /* no FCS without hard lock */
        mb.f[0].hard_lock = 1;
        EXPECT(acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));
        mb.f[0].hard_lock = 0;
        acr_gen1_ac_set_yaw(&mb.f[0].ac, 600); mb.f[0].look_yaw = 600;
        acr_gen1_battle_step(&mb, none, na);
        /* The sight follows at the legs' turn rate, no faster. */
        EXPECT(mb.f[0].sight_yaw > 0 && mb.f[0].sight_yaw <= mb.f[0].def->motion.turn_max &&
               !acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));   /* no FCS without hard lock */
        for (int t = 0; t < 40; ++t) acr_gen1_battle_step(&mb, none, na);
        EXPECT(mb.f[0].sight_yaw == 600);
        /* The free camera: the right stick spins it; the AC follows at its own turn rate. */
        {
            acr_gen1_input spin[2] = { { 0 }, { 0 } };
            spin[0].turn = 1;
            const uint16_t l0 = mb.f[0].look_yaw, y0 = mb.f[0].ac.yaw;
            acr_gen1_battle_step(&mb, spin, na);
            EXPECT(mb.f[0].look_yaw == ((l0 + ACR_GEN1_MODERN_CAM_RATE) & 4095));
            for (int t = 0; t < 4; ++t) acr_gen1_battle_step(&mb, spin, na);
            const int32_t cam_moved = ((int32_t)mb.f[0].look_yaw - l0) & 4095, ac_moved = ((int32_t)mb.f[0].ac.yaw - y0) & 4095;
            EXPECT(cam_moved == 5 * ACR_GEN1_MODERN_CAM_RATE && ac_moved > 0 && ac_moved < cam_moved);
            /* Forward on the stick with the camera a quarter turn right of the AC: the AC strafes right. */
            acr_gen1_ac_set_yaw(&mb.f[0].ac, 0);
            mb.f[0].look_yaw = 1024;
            acr_gen1_input fwd[2] = { { 0 }, { 0 } };
            fwd[0].move = 1;
            acr_gen1_battle_step(&mb, fwd, na);
            EXPECT(mb.f[0].used.move == 0 && mb.f[0].used.strafe == 1 && mb.f[0].used.turn == 1);
            acr_gen1_ac_set_yaw(&mb.f[0].ac, 0); mb.f[0].look_yaw = 0;
            for (int t = 0; t < 10; ++t) acr_gen1_battle_step(&mb, none, na);
        }
        /* Hard lock: the camera stays on the target wherever it is (here
         * right behind). The AC turns freely until it fires, then turns
         * round toward the target at its own rate. */
        acr_gen1_ac_set_yaw(&mb.f[0].ac, 2048); mb.f[0].look_yaw = 2048;
        acr_gen1_battle_step(&mb, none, na);
        na[0].hard_lock = 1;
        acr_gen1_battle_step(&mb, none, na);
        na[0].hard_lock = 0;
        EXPECT(mb.f[0].hard_lock && mb.f[0].look_yaw == 0);       /* the camera on the target at once */
        for (int t = 0; t < 20; ++t) acr_gen1_battle_step(&mb, none, na);
        EXPECT(mb.f[0].look_yaw == 0 && mb.f[0].hard_lock && mb.f[0].ac.yaw == 2048);   /* not firing: no aim */
        {
            acr_gen1_input spin[2] = { { 0 }, { 0 } };
            spin[0].turn = 1;
            for (int t = 0; t < 3; ++t) acr_gen1_battle_step(&mb, spin, na);
            EXPECT(mb.f[0].ac.yaw > 2048 && mb.f[0].look_yaw == 0);  /* the right stick turns the AC */
            acr_gen1_ac_set_yaw(&mb.f[0].ac, 2048);
        }
        {
            /* Firing: the AC snaps to the target; the FCS sight swings round
             * from the old facing at the legs' rate, and only then locks. */
            acr_gen1_actions hold[2] = { { 1 }, { 0 } };
            for (int k = 0; k < 100; ++k) acr_gen1_battle_step(&mb, none, na);   /* the sight settles behind */
            EXPECT(mb.f[0].sight_yaw == 2048 && mb.f[0].ac.yaw == 2048);
            acr_gen1_battle_step(&mb, none, hold);
            const int32_t tm = mb.f[0].def->motion.turn_max;
            const int32_t s1 = mb.f[0].sight_yaw >= 2048 ? (int32_t)mb.f[0].sight_yaw - 4096 : mb.f[0].sight_yaw;
            EXPECT(mb.f[0].ac.yaw == 0);                                  /* snapped */
            EXPECT(s1 != -2048 && (s1 > 0 ? 2048 - s1 : 2048 + s1) <= tm && !acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));
            int t = 0;
            while (!acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]) && t < 200) { acr_gen1_battle_step(&mb, none, hold); ++t; }
            EXPECT(t > 2 && t < 200 && mb.f[0].hard_lock);              /* caught up after a while */
            /* Already facing it: the sight is there at once. */
            acr_gen1_battle_step(&mb, none, hold);
            EXPECT(acr_gen1_in_lock_box(&mb, 0, &mb.f[0].weapon[0]));
            /* Dodging (not firing): the AC turns to face its way at the legs' rate. */
            acr_gen1_input side[2] = { { 0 }, { 0 } };
            side[0].strafe = 1;
            acr_gen1_battle_step(&mb, side, na);
            const int32_t y = mb.f[0].ac.yaw >= 2048 ? (int32_t)mb.f[0].ac.yaw - 4096 : mb.f[0].ac.yaw;
            EXPECT(y > 0 && y <= tm);
            for (int k = 0; k < 100; ++k) acr_gen1_battle_step(&mb, side, na);
            EXPECT(mb.f[0].ac.yaw > 1024 - 64 && mb.f[0].ac.yaw < 1024 + 64 && mb.f[0].look_yaw == 0);
            /* Firing while strafing: faces the target, still strafing. */
            acr_gen1_battle_step(&mb, side, hold);
            EXPECT(mb.f[0].ac.yaw == 0 && mb.f[0].used.strafe == 1 && mb.f[0].used.move == 0);
            acr_gen1_ac_set_yaw(&mb.f[0].ac, 0);
        }
        /* Modern rockets: a third of the fire rate and slower flight, hard lock or not. */
        mb.f[0].weapon[0].straight = 1; mb.f[0].weapon[0].box_w = mb.f[0].weapon[0].box_h = 0;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) mb.shot[k].active = 0;
        mb.f[0].cooldown = mb.f[0].hold_left = 0;
        acr_gen1_actions shoot[2] = { { 1 }, { 0 } };
        acr_gen1_battle_step(&mb, none, shoot);
        EXPECT(mb.f[0].hard_lock && mb.f[0].cooldown == 5 * ACR_GEN1_MODERN_ROCKET_ROF_PCT / 100 + 1);
        {
            int64_t v2 = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
                if (mb.shot[k].active && mb.shot[k].owner == 0)
                    v2 = (int64_t)mb.shot[k].vx * mb.shot[k].vx + (int64_t)mb.shot[k].vz * mb.shot[k].vz + (int64_t)mb.shot[k].vy * mb.shot[k].vy;
            const int64_t full = (int64_t)mb.f[0].weapon[0].speed * 64;
            const int64_t want = full * ACR_GEN1_MODERN_ROCKET_SPEED_PCT / 100;
            EXPECT(v2 > (want - want / 50) * (want - want / 50) && v2 < (want + want / 50) * (want + want / 50));
        }
        mb.f[0].hard_lock = 0;
        mb.f[0].cooldown = mb.f[0].hold_left = 0;
        acr_gen1_battle_step(&mb, none, shoot);
        EXPECT(mb.f[0].cooldown == 5 * ACR_GEN1_MODERN_ROCKET_ROF_PCT / 100 + 1);   /* without hard lock too */
        /* Spread and bloom: rapid fire spreads the shots, then settles; the
         * original controls get none. */
        {
            mb.f[0].weapon[0] = rifle(); mb.f[0].weapon[0].interval = 1; mb.f[0].weapon[0].hold = 0; mb.f[0].ammo[0] = 200;
            mb.f[0].hard_lock = 0; mb.f[0].bloom = 0; mb.f[0].cooldown = mb.f[0].hold_left = 0;
            acr_gen1_ac_set_yaw(&mb.f[0].ac, 0); mb.f[0].look_yaw = 0;
            acr_gen1_actions mg[2] = { { 1 }, { 0 } };
            int32_t lo = 4096, hi = -4096;
            for (int k = 0; k < 40; ++k) {
                for (int q = 0; q < ACR_GEN1_MAX_SHOTS; ++q) mb.shot[q].active = 0;
                acr_gen1_battle_step(&mb, none, mg);
                for (int q = 0; q < ACR_GEN1_MAX_SHOTS; ++q)
                    if (mb.shot[q].active && mb.shot[q].owner == 0) {
                        const int32_t sx = mb.shot[q].vx;
                        if (sx < lo) lo = sx;
                        if (sx > hi) hi = sx;
                    }
            }
            EXPECT(mb.f[0].bloom + 2 * ACR_GEN1_MODERN_BLOOM_DECAY >= ACR_GEN1_MODERN_BLOOM_MAX);   /* fires every other tick */
            EXPECT(hi > 0 && lo < 0);                                   /* shots go both ways off the line */
            for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&mb, none, na);
            EXPECT(mb.f[0].bloom == 0);
            mb.f[0].modern = 0;
            for (int k = 0; k < 10; ++k) acr_gen1_battle_step(&mb, none, mg);
            EXPECT(mb.f[0].bloom == 0);
            mb.f[0].modern = 1;
        }
        mb.f[0].weapon[0] = rifle();
        /* Any distance, and it holds when the target moves far off. */
        mb.f[1].ac.z = mb.f[1].ac.pz = mb.f[1].ac.sz = 20000 * 64;
        na[0].hard_lock = 1;
        acr_gen1_battle_step(&mb, none, na);
        na[0].hard_lock = 0;
        EXPECT(mb.f[0].hard_lock);
        mb.f[1].ac.x = mb.f[1].ac.px = mb.f[1].ac.sx = 6000 * 64;
        acr_gen1_battle_step(&mb, none, na);
        EXPECT(mb.f[0].hard_lock);
        na[0].hard_lock = 1;                                      /* R3 again: off */
        acr_gen1_battle_step(&mb, none, na);
        na[0].hard_lock = 0;
        EXPECT(!mb.f[0].hard_lock);
        mb.f[1].ac.x = mb.f[1].ac.px = mb.f[1].ac.sx = 0;
        mb.f[1].ac.z = mb.f[1].ac.pz = mb.f[1].ac.sz = 3000 * 64;

        /* Missile locks take 40 % longer. */
        static acr_gen1_battle ml[2];
        int took[2] = { 0, 0 };
        for (int k = 0; k < 2; ++k) {
            setup(&ml[k], 3000);
            ml[k].f[0].last_missile = ml[k].f[1].last_missile = -1;
            ml[k].f[0].weapons = 1; ml[k].f[0].weapon[0] = small_missile(); ml[k].f[0].ammo[0] = 40;
            ml[k].f[0].modern = (uint8_t)k;
            ml[k].f[0].hard_lock = (uint8_t)k;                  /* modern: the FCS only with hard lock */
            for (int t = 0; t < 200 && ml[k].f[0].locks < 2; ++t) { acr_gen1_battle_step(&ml[k], none, na); ++took[k]; }
        }
        EXPECT(ml[0].f[0].locks == 2 && ml[1].f[0].locks == 2 && took[1] > took[0] * 13 / 10);

        /* Blade: 25 % more energy, and a miss leaves the AC standing longer than a hit. */
        static acr_gen1_battle bb;
        setup(&bb, 5000);                                           /* out of reach: a miss */
        bb.f[0].weapons = 1; bb.f[0].weapon[0] = blade();
        bb.f[0].modern = 1;
        const int32_t e0 = bb.f[0].ac.energy;
        acr_gen1_actions sw[2] = { { 0 }, { 0 } };
        sw[0].blade = 1;
        acr_gen1_battle_step(&bb, none, sw);
        EXPECT(e0 - bb.f[0].ac.energy >= 2050 * 125 / 100 - 600 && bb.f[0].swing);
        int steps_left = 0;
        while (bb.f[0].swing && steps_left < 100) { acr_gen1_battle_step(&bb, none, na); ++steps_left; }
        EXPECT(!bb.f[0].swing && bb.f[0].recover_ms > 200);
        const acr_gen1_input fwd_in[2] = { { 1, 0, 0, 0, 0, 0, 0, 0, 0 }, { 0 } };
        const int32_t z0 = bb.f[0].ac.z;
        acr_gen1_battle_step(&bb, fwd_in, sw);                       /* held still, no new swing */
        EXPECT(bb.f[0].ac.z == z0 && !bb.f[0].swing);
        for (int t = 0; t < 10; ++t) acr_gen1_battle_step(&bb, none, na);
        EXPECT(bb.f[0].recover_ms == 0);
        setup(&bb, 400);                                            /* close: a hit */
        bb.f[0].weapons = 1; bb.f[0].weapon[0] = blade();
        bb.f[0].modern = 1;
        acr_gen1_battle_step(&bb, none, sw);
        while (bb.f[0].swing) acr_gen1_battle_step(&bb, none, na);
        EXPECT(bb.f[1].ap < bb.f[1].ap_max && bb.f[0].recover_ms > 0 && bb.f[0].recover_ms <= ACR_GEN1_MODERN_RECOVER_HIT_MS);
    }

    /* Splash (ACG1PLUS weapon-effects.md 2c): a model shot with explosion
     * #5 hits for its attack, then its blast for about attack / 8 more; an
     * AC standing beside the blast takes only the splash, shooter included. */
    {
        static acr_gen1_battle sb;
        acr_gen1_actions fire[2] = { { 1, 0, 0, 0 }, { 0 } }, na3[2] = { { 0 }, { 0 } };
        const acr_gen1_input none3[2] = { { 0 }, { 0 } };
        setup(&sb, 600);
        sb.f[0].weapons = 1; sb.f[0].weapon[0] = rifle(); sb.f[0].ammo[0] = 200;
        sb.f[0].weapon[0].attack = 1600; sb.f[0].weapon[0].blast_on = 1; sb.f[0].weapon[0].blast = 5;
        for (int k = 0; k < 6; ++k) acr_gen1_battle_step(&sb, none3, fire);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&sb, none3, na3);
        const int32_t direct = acr_gen1_hit_ap(1600, 27), took = 8384 - sb.f[1].ap;
        EXPECT(took > direct && took <= direct + acr_gen1_hit_ap(200, 27) + 1);
        if (!(took > direct)) printf("  splash: took %d, direct %d\n", took, direct);
        /* the shooter, 600 away, is past the medium blast's 575: unhurt */
        EXPECT(sb.f[0].ap == 8384);
        /* point blank (250): the shooter is caught too */
        setup(&sb, 250);
        sb.f[0].weapons = 1; sb.f[0].weapon[0] = rifle(); sb.f[0].ammo[0] = 200;
        sb.f[0].weapon[0].attack = 1600; sb.f[0].weapon[0].blast_on = 1; sb.f[0].weapon[0].blast = 0;
        for (int k = 0; k < 6; ++k) acr_gen1_battle_step(&sb, none3, fire);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&sb, none3, na3);
        EXPECT(sb.f[0].ap < 8384 && sb.f[1].ap < 8384 - direct);
        if (!(sb.f[0].ap < 8384)) printf("  self splash: shooter ap %d\n", sb.f[0].ap);
    }

    /* Energy per shot (2026-12-01 play-test): an energy gun takes its cost
     * from the bar each trigger, won't fire at or below it, and won't fire
     * at all while the bar is locked (forced charging). */
    {
        static acr_gen1_battle eb;
        acr_gen1_actions fire[2] = { { 1, 0, 0, 0 }, { 0 } }, na_d[2] = { { 0 }, { 0 } };
        const acr_gen1_input none3[2] = { { 0 }, { 0 } };
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 4800;
        eb.f[0].ac.energy = 28000;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 199 && eb.f[0].ac.energy <= 28000 - 4000);
        if (!(eb.f[0].ac.energy <= 24000)) printf("  energy shot: energy %d\n", eb.f[0].ac.energy);
        /* forced charging: no shot */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 4800;
        eb.f[0].ac.energy = 20000; eb.f[0].ac.drained = 1;
        for (int k = 0; k < 4; ++k) acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 200);
        /* not enough left: no shot */
        eb.f[0].ac.drained = 0; eb.f[0].ac.energy = 4800;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 200);
        /* a pair (WG-XW11: two sides a trigger) with energy for one: only one comes out */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 1000; eb.f[0].weapon[0].pellets = 2;
        eb.f[0].ac.energy = 28000;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(shots_alive(&eb) == 2);
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 1000; eb.f[0].weapon[0].pellets = 2;
        eb.f[0].ac.energy = 1500;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(shots_alive(&eb) == 1 && eb.f[0].ac.energy < 1000);
        if (shots_alive(&eb) != 1) printf("  pair at low energy: %d shots\n", shots_alive(&eb));
        /* paired weapon arms (two shots a trigger, AW-XC5500): 2 rounds at full
         * energy, 1 when the bar covers one arm (owner's MoA clip, 2026-12-01) */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 70;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 1000; eb.f[0].weapon[0].shots = 2;
        eb.f[0].ac.energy = 28000;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 68);
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 70;
        eb.f[0].weapon[0].energy = 1; eb.f[0].weapon[0].energy_per_shot = 1000; eb.f[0].weapon[0].shots = 2;
        eb.f[0].ac.energy = 1500;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 69 && !eb.f[0].ac.drained);
        eb.f[0].ac.drained = 0;
        /* Paired weapons (weapon arms, 2026-12-03): the shots of a trigger
         * leave mirrored left and right of the AC, not in a row from one
         * point. Facing +z: right is +x. Muzzle measured 40 to the left. */
        for (int n4 = 0; n4 < 2; ++n4) {
            setup(&eb, 3000);
            eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
            eb.f[0].weapon[0].shots = (uint8_t)(n4 ? 4 : 2); eb.f[0].weapon[0].mount = ACR_GEN1_MOUNT_ARMS;
            eb.f[0].weapon[0].muzzle[0] = -40; eb.f[0].weapon[0].muzzle[1] = 120; eb.f[0].weapon[0].muzzle_ok = 1;
            acr_gen1_battle_step(&eb, none3, fire);
            int left = 0, right = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                if (!eb.shot[k].active) continue;
                const int32_t x = (eb.shot[k].x - eb.f[0].ac.x) / 64;
                left += x <= -15 && x >= -65; right += x >= 15 && x <= 65;   /* a step of flight in */
            }
            EXPECT(left == (n4 ? 2 : 1) && right == (n4 ? 2 : 1));
            if (left != (n4 ? 2 : 1) || right != (n4 ? 2 : 1)) printf("  paired shots: %d left, %d right\n", left, right);
        }
        /* Alternating barrels (AW-R/4, 2026-12-03): one shot a trigger, left
         * then right. */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].weapon[0].mount = ACR_GEN1_MOUNT_ARMS; eb.f[0].weapon[0].alternate = 1; eb.f[0].weapon[0].hold = 0;
        eb.f[0].weapon[0].interval = 0;
        eb.f[0].weapon[0].muzzle[0] = -40; eb.f[0].weapon[0].muzzle[1] = 120; eb.f[0].weapon[0].muzzle_ok = 1;
        {
            int side_seen[2] = { 0, 0 };
            for (int shot = 0; shot < 2; ++shot) {
                acr_gen1_battle_step(&eb, none3, fire);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                    if (!eb.shot[k].active || eb.shot[k].travelled > 800) continue;
                    side_seen[shot] = (eb.shot[k].x - eb.f[0].ac.x) / 64 < 0 ? -1 : 1;
                }
            }
            EXPECT(side_seen[0] == -1 && side_seen[1] == 1 && eb.f[0].ammo[0] == 198);
            if (side_seen[0] != -1 || side_seen[1] != 1) printf("  alternate: %d then %d, ammo %d\n", side_seen[0], side_seen[1], eb.f[0].ammo[0]);
        }
        /* AW-R/4's burst (gun fire 0x80080DF4, 2026-12-03): one press sends
         * 6 rockets, left and right in turn, every third tick (pattern
         * 0xAB: burst 2 x 2 + 1 more shots, gap 2), then the refire wait. */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 180;
        eb.f[0].weapon[0].mount = ACR_GEN1_MOUNT_ARMS; eb.f[0].weapon[0].alternate = 1; eb.f[0].weapon[0].hold = 0;
        eb.f[0].weapon[0].burst = 2; eb.f[0].weapon[0].burst_gap = 2; eb.f[0].weapon[0].interval = 15;
        eb.f[0].weapon[0].barrel[0][0] = -44; eb.f[0].weapon[0].barrel[0][1] = 120;
        eb.f[0].weapon[0].barrel[2][0] = 44; eb.f[0].weapon[0].barrel[2][1] = 120;
        eb.f[0].weapon[0].barrel_ok = 5;
        {
            int sides[8] = { 0 }, at[8] = { 0 }, got = 0;
            uint32_t last = 0;
            for (int st = 0; st < 40; ++st) {
                acr_gen1_battle_step(&eb, none3, st == 0 ? fire : na_d);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                    if (!eb.shot[k].active || eb.shot[k].serial <= last || got >= 8) continue;
                    last = eb.shot[k].serial;
                    sides[got] = (eb.shot[k].x - eb.f[0].ac.x) / 64 < 0 ? -1 : 1;
                    at[got++] = st;
                }
            }
            EXPECT(got == 6 && eb.f[0].ammo[0] == 174 && !eb.f[0].burst_left);
            EXPECT(sides[0] == -1 && sides[1] == 1 && sides[2] == -1 && sides[3] == 1 && sides[4] == -1 && sides[5] == 1);
            EXPECT(at[1] - at[0] == 3 && at[5] - at[4] == 3);
            if (got != 6) printf("  burst: %d shots, ammo %d\n", got, eb.f[0].ammo[0]);
        }
        /* The weapon's own barrels (2026-12-03): WG-XW11's two shots leave
         * its upper and lower barrel, 12 apart, not side by side. */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 70;
        eb.f[0].weapon[0].pellets = 2;
        eb.f[0].weapon[0].barrel[0][0] = 42; eb.f[0].weapon[0].barrel[0][1] = 172; eb.f[0].weapon[0].barrel[0][2] = 120;
        eb.f[0].weapon[0].barrel[1][0] = 42; eb.f[0].weapon[0].barrel[1][1] = 160; eb.f[0].weapon[0].barrel[1][2] = 116;
        eb.f[0].weapon[0].barrel_ok = 3;
        acr_gen1_battle_step(&eb, none3, fire);
        {
            int32_t ys[2] = { 0, 0 }, xs[2] = { 0, 0 }, vys[2] = { 0, 0 };
            int n = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS && n < 2; ++k)
                if (eb.shot[k].active) {   /* where it left: one step back along its way */
                    ys[n] = (eb.shot[k].y - eb.shot[k].vy) / 64; vys[n] = eb.shot[k].vy;
                    xs[n++] = (eb.shot[k].x - eb.f[0].ac.x) / 64;
                }
            EXPECT(n == 2 && xs[0] == xs[1] && (ys[0] - ys[1] == 12 || ys[1] - ys[0] == 12));
            /* The second (lower barrel) flies along the barrel even with a
             * lock (0x800812E8 -> the no-lock path): level here, while the
             * first follows the lock down to the target's middle. */
            EXPECT(eb.f[0].locked && vys[0] != 0 && vys[1] == 0);
            if (n != 2 || xs[0] != xs[1]) printf("  two barrels: %d shots, x %d %d, y %d %d\n", n, (int)xs[0], (int)xs[1], (int)ys[0], (int)ys[1]);
        }
        /* WRR-10's mine (2026-12-03; range 0 on the disc removed it on its
         * first step): it slides to a stop, floats, and bursts (explosion
         * #19, the whole hit as splash) when an AC comes near. */
        setup(&eb, 6000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 100;
        eb.f[0].weapon[0].lock_ms = 0; eb.f[0].weapon[0].box_w = 0; eb.f[0].weapon[0].straight = 1;
        eb.f[0].weapon[0].speed = 200; eb.f[0].weapon[0].range = 1100; eb.f[0].weapon[0].interval = 8; eb.f[0].weapon[0].hold = 0;
        eb.f[0].weapon[0].attack = 2240; eb.f[0].weapon[0].impact = 59; eb.f[0].weapon[0].mine = 1;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(shots_alive(&eb) == 1 && eb.f[0].ammo[0] == 99);
        for (int st = 0; st < 30; ++st) acr_gen1_battle_step(&eb, none3, na_d);
        {
            const acr_gen1_shot *mn = NULL;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) if (eb.shot[k].active && eb.shot[k].mine) mn = &eb.shot[k];
            EXPECT(mn != NULL);
            if (mn) {
                const int32_t ahead = (mn->z - eb.f[0].ac.z) / 64;
                EXPECT(mn->mine_speed == 0 && ahead > 900 && ahead < 1300);   /* 200 + 180 + ... + 20 */
                if (!(ahead > 900 && ahead < 1300)) printf("  mine: stopped %d ahead\n", (int)ahead);
                /* the other AC walks up to it: within 400 it goes off */
                const int32_t ap1 = eb.f[1].ap;
                eb.f[1].ac.z = mn->z + 300 * 64; eb.f[1].ac.sz = eb.f[1].ac.z;
                acr_gen1_battle_step(&eb, none3, na_d);
                int blast19 = 0;
                for (int k = 0; k < ACR_GEN1_MAX_BLASTS; ++k) blast19 += eb.blast[k].active && eb.blast[k].rec == 19;
                EXPECT(blast19 == 1 && shots_alive(&eb) == 0);
                for (int st = 0; st < 8; ++st) acr_gen1_battle_step(&eb, none3, na_d);
                EXPECT(eb.f[1].ap < ap1);
                if (eb.f[1].ap >= ap1) printf("  mine: no splash damage (AP %d)\n", (int)eb.f[1].ap);
            }
        }
        /* WR-RS7 (2026-12-03): a hit switches the target's FCS off for
         * `attack` ticks (half with a NOISE CANCELER head): no gun lock. */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 10;
        eb.f[0].weapon[0].lock_ms = 0; eb.f[0].weapon[0].box_w = 0; eb.f[0].weapon[0].straight = 1;
        eb.f[0].weapon[0].attack = 200; eb.f[0].weapon[0].jams = 1; eb.f[0].weapon[0].speed = 512; eb.f[0].weapon[0].range = 9000;
        eb.f[1].weapons = 1; eb.f[1].weapon[0] = rifle(); eb.f[1].ammo[0] = 10;
        eb.f[1].noise_canceler = 1;
        acr_gen1_battle_step(&eb, none3, fire);
        for (int st = 0; st < 12 && !eb.f[1].jam_ticks; ++st) acr_gen1_battle_step(&eb, none3, na_d);
        EXPECT(eb.f[1].jam_ticks > 90 && eb.f[1].jam_ticks <= 100);
        for (int st = 0; st < 40; ++st) acr_gen1_battle_step(&eb, none3, na_d);
        EXPECT(eb.f[1].jam_ticks > 0 && !eb.f[1].locked);
        for (int st = 0; st < 120; ++st) acr_gen1_battle_step(&eb, none3, na_d);
        EXPECT(!eb.f[1].jam_ticks && eb.f[1].locked);
        /* Bomb dispensers (2026-12-03): a volley of falling bombs for one
         * round, still there steps later (range 0 on the disc removed each
         * on its first step), and they end on the floor. */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 10;
        eb.f[0].weapon[0].lock_ms = 0; eb.f[0].weapon[0].box_w = 0; eb.f[0].weapon[0].straight = 1;
        eb.f[0].weapon[0].speed = 70; eb.f[0].weapon[0].range = 7000; eb.f[0].weapon[0].interval = 50;
        eb.f[0].weapon[0].dispenser = 16; eb.f[0].weapon[0].dispenser_spread = 511;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(shots_alive(&eb) == 16 && eb.f[0].ammo[0] == 9);
        {
            int bombs = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) bombs += eb.shot[k].active && eb.shot[k].bomb;
            EXPECT(bombs == 16);
        }
        for (int k = 0; k < 3; ++k) acr_gen1_battle_step(&eb, none3, na_d);
        EXPECT(shots_alive(&eb) == 16);
        for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&eb, none3, na_d);
        EXPECT(shots_alive(&eb) == 0 && eb.f[0].ammo[0] == 9);
        /* a solid gun (no cost) still fires with the bar locked */
        setup(&eb, 3000);
        eb.f[0].weapons = 1; eb.f[0].weapon[0] = rifle(); eb.f[0].ammo[0] = 200;
        eb.f[0].ac.energy = 20000; eb.f[0].ac.drained = 1;
        acr_gen1_battle_step(&eb, none3, fire);
        EXPECT(eb.f[0].ammo[0] == 199);
    }

    /* Timed shells (WC-GN230 / WC-IR24): touching an AC is only the burst;
     * the blast's attack counts once (no contact hit on top). */
    {
        static acr_gen1_battle tb;
        acr_gen1_actions fire[2] = { { 1, 0, 0, 0 }, { 0 } }, na3[2] = { { 0 }, { 0 } };
        const acr_gen1_input none3[2] = { { 0 }, { 0 } };
        setup(&tb, 1500);
        tb.f[0].weapons = 1; tb.f[0].weapon[0] = rifle(); tb.f[0].ammo[0] = 1;
        tb.f[0].weapon[0].attack = 3025; tb.f[0].weapon[0].timed = 1;
        tb.f[0].weapon[0].blast_on = 1; tb.f[0].weapon[0].blast = 0;
        for (int k = 0; k < 6; ++k) acr_gen1_battle_step(&tb, none3, fire);
        for (int k = 0; k < 60; ++k) acr_gen1_battle_step(&tb, none3, na3);
        const int32_t took = 8384 - tb.f[1].ap, once = acr_gen1_hit_ap(3025, 27);
        EXPECT(took > 0 && took <= once + 1);
        if (!(took > 0 && took <= once + 1)) printf("  timed shell: took %d, one hit %d\n", took, once);
    }

    /* Blade waves (VS 0x8007EB48): LS-2001 sends one only with Human PLUS
     * and boost held; LS-1000W always sends one and has no melee hit; the
     * swing drops every lock when it ends. */
    {
        static acr_gen1_battle wb;
        acr_gen1_actions sw[2] = { { 0 }, { 0 } }, na2[2] = { { 0 }, { 0 } };
        sw[0].blade = 1;
        acr_gen1_input boost_in[2];
        memset(boost_in, 0, sizeof boost_in);
        boost_in[0].boost = 1;
        int waves;
        /* No Human PLUS: no wave. */
        setup(&wb, 3000);
        wb.f[0].weapons = 1; wb.f[0].weapon[0] = blade();
        acr_gen1_battle_step(&wb, boost_in, sw);
        waves = 0;
        for (int t = 0; t < 40 && wb.f[0].swing; ++t) {
            acr_gen1_battle_step(&wb, boost_in, na2);
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) waves += wb.shot[k].active && wb.shot[k].wave;
        }
        EXPECT(waves == 0);
        /* Human PLUS and boost: one wave, and it reaches a target 3,000 away. */
        setup(&wb, 3000);
        wb.f[0].weapons = 1; wb.f[0].weapon[0] = blade(); wb.f[0].human_plus = 1;
        acr_gen1_battle_step(&wb, boost_in, sw);
        int fired = 0;
        for (int t = 0; t < 60; ++t) {
            int now = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) now += wb.shot[k].active && wb.shot[k].wave;
            if (now > fired) fired = now;
            acr_gen1_battle_step(&wb, boost_in, na2);
        }
        EXPECT(fired == 1 && wb.f[1].ap < wb.f[1].ap_max);
        /* 2026-12-07 (owner's play-test: the wave flew off to the right):
         * the wave starts at the blade arm's hand (blade_at, left), not at
         * the selected weapon's muzzle (here a right-hand one). */
        setup(&wb, 3000);
        wb.f[0].weapons = 1; wb.f[0].weapon[0] = blade(); wb.f[0].human_plus = 1;
        wb.f[0].muzzle_set = 1; wb.f[0].muzzle[0] = 200; wb.f[0].muzzle[1] = 120; wb.f[0].muzzle[2] = 50;
        wb.f[0].blade_at_ok = 1; wb.f[0].blade_at[0] = -104; wb.f[0].blade_at[1] = 96; wb.f[0].blade_at[2] = 40;
        acr_gen1_battle_step(&wb, boost_in, sw);
        {
            int64_t side = 0;
            int seen = 0;
            for (int t = 0; t < 60 && !seen; ++t) {
                acr_gen1_battle_step(&wb, boost_in, na2);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS && !seen; ++k) {
                    const acr_gen1_shot *sh = &wb.shot[k];
                    if (!sh->active || !sh->wave) continue;
                    /* sideways from the AC along its right (vz, -vx of the flight) */
                    const int64_t dx = sh->x - wb.f[0].ac.x, dz = sh->z - wb.f[0].ac.z;
                    side = (dx * sh->vz - dz * sh->vx);
                    seen = 1;
                }
            }
            EXPECT(seen && side < 0);
            if (!(seen && side < 0)) printf("  wave start: seen %d, side %lld (want < 0: the left, blade arm)\n", seen, (long long)side);
        }
        /* LS-1000W: a wave without Human PLUS or boost (reaching 3,000), and
         * up close only the wave hits (246), no melee hits on top. */
        for (int d = 0; d < 2; ++d) {
            setup(&wb, d ? 400 : 3000);
            wb.f[0].weapons = 1; wb.f[0].weapon[0] = blade(); strcpy(wb.f[0].weapon[0].name, "LS-1000W");
            acr_gen1_battle_step(&wb, none, sw);
            for (int t = 0; t < 60; ++t) acr_gen1_battle_step(&wb, none, na2);
            /* 2026-12-03: the wave bursts on the AC (record 0) and the
             * burst adds a splash of attack / 8, so a little more than 246. */
            const int32_t took = wb.f[1].ap_max - wb.f[1].ap, splash = acr_gen1_hit_ap(738 >> 3, wb.f[1].energy_factor);
            EXPECT(took > 246 && took <= 246 + splash);
            if (!(took > 246 && took <= 246 + splash)) printf("  LS-1000W wave: took %d (splash up to %d)\n", took, splash);
            /* 2026-12-03: the burst catches the swinging AC too when it
             * is close (400 away: inside record 0's reach), not at 3,000. */
            EXPECT(d ? wb.f[0].ap < wb.f[0].ap_max : wb.f[0].ap == wb.f[0].ap_max);
        }
        /* Locks are dropped when the swing ends. */
        setup(&wb, 5000);
        wb.f[0].weapons = 1; wb.f[0].weapon[0] = blade();
        acr_gen1_battle_step(&wb, none, sw);
        wb.f[0].locked = 1; wb.f[0].locks = 2;
        while (wb.f[0].swing) acr_gen1_battle_step(&wb, none, na2);
        EXPECT(!wb.f[0].locked && !wb.f[0].locks);
    }

    /* Refire (VS 0x80081034): a wait of n fires every n + 1 ticks, so the
     * WG-MGA1 (wait 1, no hold) fires every other tick, not every tick. */
    {
        static acr_gen1_battle rb;
        setup(&rb, 3000);
        rb.f[0].weapons = 1; rb.f[0].weapon[0] = rifle(); rb.f[0].ammo[0] = 200;
        rb.f[0].weapon[0].interval = 1; rb.f[0].weapon[0].hold = 0;
        for (int t = 0; t < 20; ++t) acr_gen1_battle_step(&rb, none, fire);
        EXPECT(rb.f[0].ammo[0] == 190);
    }
    /* Hit stagger: a rifle hit (impact 3) on stability 38 is level 3: the
     * target loses its controls for a while and is pushed back. */
    {
        static acr_gen1_ac_def steady;
        steady = def;
        steady.stats.stability = 38;
        static acr_gen1_battle sb;
        setup(&sb, 1500);
        sb.f[1].def = &steady;
        sb.f[0].weapons = 1; sb.f[0].weapon[0] = rifle(); sb.f[0].weapon[0].impact = 3; sb.f[0].ammo[0] = 200;
        const int32_t z0 = sb.f[1].ac.z;
        int k = 0;
        while (sb.f[1].ap == sb.f[1].ap_max && k++ < 200) acr_gen1_battle_step(&sb, none, fire);
        EXPECT(sb.f[1].ap < sb.f[1].ap_max);
        EXPECT(sb.f[1].stagger > 0 && sb.f[1].stagger <= ACR_GEN1_STAGGER_BASE + 3 * ACR_GEN1_STAGGER_PER_LEVEL);
        acr_gen1_battle_step(&sb, none, idle);
        EXPECT(sb.f[1].ac.z > z0);                              /* pushed away from the shooter */
        for (int t = 0; t < 30; ++t) acr_gen1_battle_step(&sb, none, idle);
        EXPECT(sb.f[1].stagger == 0);
        /* no impact: no stagger */
        setup(&sb, 1500);
        sb.f[1].def = &steady;
        sb.f[0].weapons = 1; sb.f[0].weapon[0] = rifle(); sb.f[0].ammo[0] = 200;
        k = 0;
        while (sb.f[1].ap == sb.f[1].ap_max && k++ < 200) acr_gen1_battle_step(&sb, none, fire);
        EXPECT(sb.f[1].ap < sb.f[1].ap_max && sb.f[1].stagger == 0);
    }
    /* Round over: shots still fly but do no damage; a destroyed AC in the
     * air falls instead of hanging there. */
    {
        static acr_gen1_battle ob;
        setup(&ob, 1500);
        ob.f[0].weapons = 1; ob.f[0].weapon[0] = rifle(); ob.f[0].ammo[0] = 200;
        acr_gen1_battle_step(&ob, none, fire);
        ob.over = 1;
        for (int t = 0; t < 60; ++t) acr_gen1_battle_step(&ob, none, idle);
        EXPECT(ob.f[1].ap == ob.f[1].ap_max);
        setup(&ob, 1500);
        ob.f[1].ac.y = -1500 * 64;
        ob.f[1].ac.state = ACR_GEN1_AIR;
        ob.f[1].ap = 0;
        for (int t = 0; t < 200; ++t) acr_gen1_battle_step(&ob, none, idle);
        EXPECT(ob.f[1].ac.y > -100 * 64);                       /* back on the floor (y 0) */
    }
    /* The vertical missile (flight kind 4): leaves upward and doesn't drop
     * before its motor lights. */
    {
        static acr_gen1_battle vb;
        setup(&vb, 4000);
        acr_gen1_weapon vm = small_missile();
        vm.flight = (acr_gen1_flight){ 120, 160, 60, 300, 90, 1024, 4 };
        vm.ignition = 20;
        vb.f[0].weapons = 1; vb.f[0].weapon[0] = vm; vb.f[0].ammo[0] = 40;
        int k = 0;
        while (!shots_alive(&vb) && k++ < 200) acr_gen1_battle_step(&vb, none, fire);
        EXPECT(shots_alive(&vb));
        int si = -1;
        for (int q = 0; q < ACR_GEN1_MAX_SHOTS; ++q) if (vb.shot[q].active) si = q;
        const int32_t y_launch = vb.shot[si].y;
        acr_gen1_battle_step(&vb, none, idle);
        EXPECT(vb.shot[si].vy < 0 && vb.shot[si].y < y_launch);  /* going up */
        int32_t top_y = vb.shot[si].y;
        for (int t = 0; t < 10; ++t) { acr_gen1_battle_step(&vb, none, idle); if (vb.shot[si].y < top_y) top_y = vb.shot[si].y; }
        EXPECT(vb.shot[si].active && top_y < y_launch - 300 * 64);
    }

    /* The split missile (flight kind 3) breaks into four 6 ticks after it
     * lights: two at its pitch, two 0x200 above it (MoA 0x8008939C: the
     * game's -0x200 is up). None of the four may point below the parent. */
    {
        static acr_gen1_battle sb;
        setup(&sb, 4000);
        acr_gen1_weapon sm = small_missile();
        sm.flight = (acr_gen1_flight){ 120, 160, 60, 300, 90, 1024, 3 };
        sm.split = (acr_gen1_flight){ 50, 60, 80, 350, 110, 1024, 0 };
        sm.ignition = 4;
        sb.f[0].weapons = 1; sb.f[0].weapon[0] = sm; sb.f[0].ammo[0] = 40;
        int k = 0;
        while (!shots_alive(&sb) && k++ < 200) acr_gen1_battle_step(&sb, none, fire);
        int si = -1;
        for (int q = 0; q < ACR_GEN1_MAX_SHOTS; ++q) if (sb.shot[q].active && sb.shot[q].flight.kind == 3) si = q;
        EXPECT(si >= 0);
        int16_t parent_pitch = 0;
        for (int t = 0; t < 30 && si >= 0 && sb.shot[si].active && sb.shot[si].flight.kind == 3; ++t) {
            parent_pitch = sb.shot[si].pitch;
            acr_gen1_battle_step(&sb, none, idle);
        }
        int kids = 0, raised = 0;
        for (int q = 0; q < ACR_GEN1_MAX_SHOTS; ++q) {
            const acr_gen1_shot *c = &sb.shot[q];
            if (!c->active || !c->missile || c->flight.kind != 0) continue;
            ++kids;
            EXPECT(c->pitch >= parent_pitch - 2 * 110);           /* none dives (a tick's turn either way) */
            if (c->pitch > parent_pitch + 0x200 - 2 * 110) ++raised;
        }
        EXPECT(kids == 4 && raised == 2);
    }

    /* Missile blasts (MoA 0x800896A0 -> 0x8008C50C): flight kinds 2-7 end
     * in an explosion (#5, WM-AT's kind 5: #18) worth attack / 8 more;
     * small missiles (kind 0) don't. */
    for (int kind = 0; kind <= 5; kind += 5) {
        static acr_gen1_battle mb;
        setup(&mb, 3000);
        acr_gen1_weapon mw = small_missile();
        mw.attack = 9830; mw.impact = 64; mw.max_locks = 1;
        if (kind == 5) mw.flight = (acr_gen1_flight){ 180, 200, 30, 100, 50, 1024, 5 };
        mb.f[0].weapons = 1; mb.f[0].weapon[0] = mw; mb.f[0].ammo[0] = 1;
        int rec = -1, t = 0;
        while (t++ < 400 && mb.f[1].ap == 8384) {
            acr_gen1_battle_step(&mb, none, t & 1 ? fire : idle);
            for (int q = 0; q < ACR_GEN1_MAX_BLASTS; ++q) if (mb.blast[q].active) rec = mb.blast[q].rec;
        }
        for (int q = 0; q < 30; ++q) {
            acr_gen1_battle_step(&mb, none, idle);
            for (int r = 0; r < ACR_GEN1_MAX_BLASTS; ++r) if (mb.blast[r].active) rec = mb.blast[r].rec;
        }
        const int32_t took = 8384 - mb.f[1].ap, direct = acr_gen1_hit_ap(9830, 27);
        if (kind == 0) EXPECT(took == direct && rec == -1);
        else EXPECT(rec == 18 && took > direct && took <= direct + acr_gen1_hit_ap(9830 >> 3, 27) + 1);
        if (kind && !(rec == 18 && took > direct)) printf("  missile blast kind %d: rec %d took %d direct %d\n", kind, rec, took, direct);
    }

    /* AW-XC65's blast (#11) is for walls and the floor: a hit on an AC is
     * its plain hit, no blast (MoA 0x8008D68C). */
    {
        static acr_gen1_battle xb;
        acr_gen1_actions fire2[2] = { { 1, 0, 0, 0 }, { 0 } }, na4[2] = { { 0 }, { 0 } };
        const acr_gen1_input none4[2] = { { 0 }, { 0 } };
        setup(&xb, 1500);
        xb.f[0].weapons = 1; xb.f[0].weapon[0] = rifle(); xb.f[0].ammo[0] = 1;
        xb.f[0].weapon[0].attack = 2322; xb.f[0].weapon[0].energy = 1;
        xb.f[0].weapon[0].blast_on = 1; xb.f[0].weapon[0].blast = 11;
        int blasts = 0;
        for (int k = 0; k < 40; ++k) {
            acr_gen1_battle_step(&xb, none4, k < 6 ? fire2 : na4);
            for (int q = 0; q < ACR_GEN1_MAX_BLASTS; ++q) blasts += xb.blast[q].active;
        }
        EXPECT(xb.f[1].ap == 8384 - acr_gen1_hit_ap(2322, 32) && blasts == 0);
        if (blasts) printf("  XC65 blast on an AC hit\n");
    }

    {   /* AC bodies: walking, then ground boosting, straight at another AC
         * doesn't go through it (no AC-AC bodies before 2026-11-27). */
        static acr_gen1_battle c;
        setup(&c, 600);                              /* 600 apart, facing each other */
        acr_gen1_input go[2];
        memset(go, 0, sizeof go);
        go[0].move = 1;                              /* walk, then ground boost once moving */
        int passed = 0;
        for (int t = 0; t < 160; ++t) {
            go[0].boost = (uint8_t)(t >= 10);
            acr_gen1_battle_step(&c, go, idle);
            if (c.f[0].ac.z > c.f[1].ac.z) passed = 1;
            c.f[0].ac.energy = 28000;               /* keep boosting */
        }
        EXPECT(!passed);
        EXPECT((c.f[1].ac.z - c.f[0].ac.z) / 64 >= 2 * ACR_GEN1_HIT_RADIUS - 1);
        /* and two ACs put inside each other are pushed apart */
        setup(&c, 40);
        acr_gen1_battle_step(&c, none, idle);
        EXPECT((c.f[1].ac.z - c.f[0].ac.z) / 64 >= 2 * ACR_GEN1_HIT_RADIUS);
    }
    {   /* Burn (WG-FGI-00, bit 0x80): 100 steps, 6.25 x the hit's damage in all. */
        EXPECT(acr_gen1_burn_quarters(56) == 14);
        EXPECT(acr_gen1_gen2_heat_gain(91) == 5678);    /* ZWG-RF/37: 56.8 temperature (VS) */
        static acr_gen1_battle c;
        for (int gen2 = 0; gen2 < 2; ++gen2) {
            setup(&c, 3000);
            for (int i = 0; i < 2; ++i) { c.f[i].weapons = 1; c.f[i].weapon[0] = rifle(); c.f[i].ammo[0] = 200; }
            if (gen2) { c.f[0].weapon[0].gen2_heat = 91; c.f[1].heat = ACR_GEN1_HEAT_LIMIT - 100; }
            else c.f[0].weapon[0].burn = 1;
            int k = 0;
            while (c.f[1].ap == c.f[1].ap_max && k++ < 400) acr_gen1_battle_step(&c, none, fire);
            const int32_t hit = c.f[1].ap_max - c.f[1].ap;
            EXPECT(hit == 60);                           /* attack 218 on factor 27 */
            EXPECT(c.f[1].burn_steps > 0);
            if (gen2) EXPECT(c.f[1].heat == 0);          /* overheated: the gauge empties */
            c.f[0].ammo[0] = 0;                          /* no more hits: watch the burn */
            for (int t = 0; t < 150; ++t) acr_gen1_battle_step(&c, none, idle);
            EXPECT(c.f[1].burn_steps == 0);
            EXPECT(c.f[1].ap_max - c.f[1].ap == hit + 100 * 60 / 16);   /* 60 + 375 */
        }
        /* Below the limit a Gen 2 hit only warms the AC, and it cools. */
        setup(&c, 3000);
        for (int i = 0; i < 2; ++i) { c.f[i].weapons = 1; c.f[i].weapon[0] = rifle(); c.f[i].ammo[0] = 200; }
        c.f[0].weapon[0].gen2_heat = 91;
        int k = 0;
        while (c.f[1].ap == c.f[1].ap_max && k++ < 400) acr_gen1_battle_step(&c, none, fire);
        EXPECT(c.f[1].burn_steps == 0 && c.f[1].heat > 0 && c.f[1].heat <= 5678);
        c.f[0].ammo[0] = 0;
        for (int t = 0; t < 80; ++t) acr_gen1_battle_step(&c, none, idle);
        EXPECT(c.f[1].heat == 0);
    }
    {   /* [Gen 2] A raised shield (SLUS_200.14 0x140028): a shot from the
         * front within its pitch / yaw takes the shield's defence factor;
         * turned away, or lowered, the body's. */
        static acr_gen1_battle c;
        for (int k = 0; k < 3; ++k) {   /* 0 up, facing; 1 up, turned away; 2 down */
            setup(&c, 3000);
            c.f[0].weapons = 1; c.f[0].weapon[0] = rifle(); c.f[0].ammo[0] = 200;
            acr_gen1_fighter *t = &c.f[1];
            t->gen2 = 1; t->gen2_damage_pct = 100; t->gen2_stability = 100;
            t->gen2_shield = 1; t->gen2_shield_up = (uint8_t)(k != 2);
            t->gen2_shield_shell = 10; t->gen2_shield_energy = 12;
            t->gen2_shield_pitch = 410; t->gen2_shield_yaw = 421;   /* EES-255S: 72 x 74 degrees */
            t->gen2_shield_heat = 789;
            if (k == 1) t->ac.yaw = 0;                               /* its back to the shooter */
            int n = 0;
            while (t->ap == t->ap_max && n++ < 400) acr_gen1_battle_step(&c, none, fire);
            const int32_t hit = t->ap_max - t->ap;
            EXPECT(hit == (k == 0 ? acr_gen1_hit_ap(218, 10) : acr_gen1_hit_ap(218, 27)));
            EXPECT(t->gen2_blocks == (k == 0) && !t->gen2_blocking);
        }
    }
    {   /* [Gen 2] An AC2 anti-missile extension (SLUS_200.14 0x1396B8,
         * 0x142AC8): armed, it shoots down a missile coming within its
         * range (w14, squared metres) and angle, a round each; switched off
         * or empty, the missile hits. */
        for (int k = 0; k < 3; ++k) {   /* 0 armed, 1 not armed, 2 no rounds */
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[0].weapons = 1; c.f[0].weapon[0] = small_missile(); c.f[0].ammo[0] = 40;
            acr_gen1_fighter *t = &c.f[1];
            t->gen2 = 1; t->gen2_damage_pct = 100; t->gen2_stability = 100;
            t->gen2_ext_kind = ACR_GEN2_EXT_KIND_GUARD; t->gen2_ext_armed = (uint8_t)(k != 1);
            t->gen2_ext_ammo = k == 2 ? 0 : 40; t->gen2_ext_chance = 100; t->gen2_ext_miss = 0;
            t->gen2_ext_range = 250; t->gen2_ext_angle = 1024;   /* BAMS-287: 15.8 m; 90 degrees */
            int n = 0;
            while (c.f[0].ammo[0] == 40 && n++ < 60) acr_gen1_battle_step(&c, none, fire);
            for (int j = 0; j < 60 && shots_alive(&c); ++j) acr_gen1_battle_step(&c, none, idle);
            if (k == 0) {
                EXPECT(t->ap == t->ap_max && t->gen2_ext_downed == 1 && t->gen2_ext_ammo == 39);
                EXPECT(t->intercept_fired == 1 && t->intercept_seq == 1);
            } else {
                EXPECT(t->ap < t->ap_max && t->gen2_ext_downed == 0);
            }
        }
        {   /* an anti laser (REX) pays its energy a shot from the AC2 bar */
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[0].weapons = 1; c.f[0].weapon[0] = small_missile(); c.f[0].ammo[0] = 40;
            acr_gen1_fighter *t = &c.f[1];
            t->gen2 = 1; t->gen2_damage_pct = 100; t->gen2_stability = 100;
            t->gen2_ext_kind = ACR_GEN2_EXT_KIND_GUARD; t->gen2_ext_armed = 1; t->gen2_ext_ammo = 40;
            t->gen2_ext_chance = 100; t->gen2_ext_range = 250; t->gen2_ext_angle = 1024;
            t->gen2_ext_shot_energy = 2200;
            t->gen2_energy_on = 1; t->gen2_energy = 30000; t->gen2_energy_max = 30000;
            int n = 0;
            while (c.f[0].ammo[0] == 40 && n++ < 60) acr_gen1_battle_step(&c, none, fire);
            int32_t spent = 0;
            for (int j = 0; j < 60 && shots_alive(&c); ++j) {
                acr_gen1_battle_step(&c, none, idle);
                spent += t->gen2_en_spent; t->gen2_energy -= t->gen2_en_spent; t->gen2_en_spent = 0;
            }
            EXPECT(t->gen2_ext_downed == 1 && spent == 2200);
        }
        {   /* from behind it doesn't look */
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[0].weapons = 1; c.f[0].weapon[0] = small_missile(); c.f[0].ammo[0] = 40;
            acr_gen1_fighter *t = &c.f[1];
            t->gen2 = 1; t->gen2_damage_pct = 100; t->gen2_stability = 100;
            t->gen2_ext_kind = ACR_GEN2_EXT_KIND_GUARD; t->gen2_ext_armed = 1; t->gen2_ext_ammo = 40;
            t->gen2_ext_chance = 100; t->gen2_ext_range = 250; t->gen2_ext_angle = 1024;
            t->ac.yaw = 0;   /* its back to the shooter */
            int n = 0;
            while (c.f[0].ammo[0] == 40 && n++ < 60) acr_gen1_battle_step(&c, none, fire);
            for (int j = 0; j < 60 && shots_alive(&c); ++j) acr_gen1_battle_step(&c, none, idle);
            EXPECT(t->gen2_ext_downed == 0 && t->ap < t->ap_max);
        }
    }
    {   /* [Gen 2] AC2 relation missiles (0x142958): armed, the AC's own
         * missile launch sends one from each launch point at its target,
         * each at the extension's attack; then they reload. */
        static acr_gen1_battle c;
        setup(&c, 3000);
        acr_gen1_fighter *a = &c.f[0];
        a->weapons = 1; a->weapon[0] = small_missile(); a->ammo[0] = 40;
        a->gen2 = 1; a->gen2_damage_pct = 100; a->gen2_stability = 100;
        a->gen2_ext_kind = ACR_GEN2_EXT_KIND_RELATION; a->gen2_ext_armed = 1;
        a->gen2_ext_ammo = 20; a->gen2_ext_points = 4; a->gen2_ext_attack = 462;
        int n = 0;
        while (a->ammo[0] == 40 && n++ < 60) acr_gen1_battle_step(&c, none, fire);
        EXPECT(a->ammo[0] == 39 && a->gen2_ext_ammo == 16 && a->gen2_ext_fired && !a->gen2_ext_armed);
        EXPECT(shots_alive(&c) == 5);
        int rel = 0;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
            if (c.shot[k].active && c.shot[k].gen2_rel) { ++rel; EXPECT(c.shot[k].attack == 462); }
        EXPECT(rel == 4);
        a->gen2_ext_fired = 0;
        while (a->ammo[0] == 39 && n++ < 120) acr_gen1_battle_step(&c, none, fire);
        EXPECT(a->ammo[0] == 38 && a->gen2_ext_ammo == 16 && !a->gen2_ext_fired);   /* not armed: none */
    }
    {   /* [Gen 2] Feel pass (2026-12-10). An AC2 body's energy weapon pays
         * from its AC2 bar (0x13EC60: not charging, energy >= the cost) and
         * leaves the Gen 1 bar alone. */
        static acr_gen1_battle c;
        setup(&c, 3000);
        c.f[1].weapons = 1; c.f[1].weapon[0] = rifle(); c.f[1].ammo[0] = 50;
        c.f[1].weapon[0].energy = 1; c.f[1].weapon[0].energy_per_shot = 3280;   /* KARASAWA-MK2 */
        c.f[1].gen2 = 1; c.f[1].gen2_damage_pct = 171;
        c.f[1].gen2_energy_on = 1; c.f[1].gen2_energy = 3280; c.f[1].gen2_energy_max = 30000;
        c.f[1].ac.energy = 100;                                   /* the Gen 1 bar: not used */
        const acr_gen1_actions f1[2] = { { 0 }, { 1, 0, 0, 0 } };
        acr_gen1_battle_step(&c, none, f1);
        EXPECT(c.f[1].ammo[0] == 49 && c.f[1].gen2_energy == 0 && c.f[1].gen2_en_spent == 3280);
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&c, none, f1);   /* empty: no more */
        EXPECT(c.f[1].ammo[0] == 49);
        c.f[1].gen2_energy = 30000; c.f[1].gen2_charging = 1;      /* charging: none either */
        for (int k = 0; k < 40; ++k) acr_gen1_battle_step(&c, none, f1);
        EXPECT(c.f[1].ammo[0] == 49);
    }
    {   /* [Gen 2] An AC2 weapon on an AC2 body refires by its reload in AC2
         * frames, the part of a step carried over: AR/K (3 frames) fires
         * 20 times a second, not 22; RF/37 (33 frames) every 12.1 steps. */
        static const struct { uint8_t reload; int shots; } k_rl[] = { { 3, 440 }, { 33, 40 }, { 5, 264 } };
        for (unsigned r = 0; r < sizeof k_rl / sizeof k_rl[0]; ++r) {
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[1].weapons = 1; c.f[1].weapon[0] = rifle(); c.f[1].ammo[0] = 2000;
            c.f[1].weapon[0].interval = 0; c.f[1].weapon[0].hold = 0; c.f[1].weapon[0].lock_ms = 0;
            c.f[1].weapon[0].gen2_reload = k_rl[r].reload;
            c.f[1].gen2 = 1; c.f[1].gen2_damage_pct = 171;
            c.f[0].ap = c.f[0].ap_max = 1000000;
            const acr_gen1_actions f1[2] = { { 0 }, { 1, 0, 0, 0 } };
            for (int k = 0; k < 484; ++k) acr_gen1_battle_step(&c, none, f1);   /* 22 seconds: 1320 frames */
            const int shots = 2000 - c.f[1].ammo[0];
            EXPECT(shots >= k_rl[r].shots - 1 && shots <= k_rl[r].shots + 1);
            if (shots < k_rl[r].shots - 1 || shots > k_rl[r].shots + 1)
                printf("  gen2 reload %u: %d shots in 1320 frames\n", k_rl[r].reload, shots);
        }
    }
    {   /* [Gen 2] B6: AC2 switches weapons at once, mid-reload too (0x147e40), and a
         * weapon put away keeps its reload, counted only while in hand (0x14a47c).
         * Gen 1 waits out the refire first. */
        for (int g2 = 0; g2 < 2; ++g2) {
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[1].weapons = 2; c.f[1].weapon[0] = rifle(); c.f[1].weapon[1] = rifle();
            c.f[1].ammo[0] = c.f[1].ammo[1] = 100;
            c.f[1].weapon[0].interval = 30; c.f[1].weapon[0].hold = 0; c.f[1].weapon[0].lock_ms = 0;
            c.f[1].weapon[1].interval = 30; c.f[1].weapon[1].hold = 0; c.f[1].weapon[1].lock_ms = 0;
            c.f[1].gen2 = (uint8_t)g2; c.f[1].gen2_damage_pct = 171;
            c.f[0].ap = c.f[0].ap_max = 1000000;
            const acr_gen1_actions shoot[2] = { { 0 }, { 1, 0, 0, 0 } }, next[2] = { { 0 }, { 0, 1, 0, 0 } },
                                   idle[2] = { { 0 }, { 0, 0, 0, 0 } };
            acr_gen1_battle_step(&c, none, shoot);                 /* weapon 0 fires: a 31-step wait */
            EXPECT(c.f[1].ammo[0] == 99 && c.f[1].cooldown > 20);
            acr_gen1_battle_step(&c, none, next);
            EXPECT(c.f[1].current == (g2 ? 1 : 0));                /* AC2 at once; Gen 1 still waiting */
            if (g2) {
                const uint16_t kept = c.f[1].gen2_wait[0];
                EXPECT(kept > 20 && c.f[1].cooldown == 0);
                acr_gen1_battle_step(&c, none, shoot);             /* weapon 1 is ready at once */
                EXPECT(c.f[1].ammo[1] == 99);
                for (int k = 0; k < 10; ++k) acr_gen1_battle_step(&c, none, idle);
                EXPECT(c.f[1].gen2_wait[0] == kept);               /* put away: frozen */
                acr_gen1_battle_step(&c, none, next);              /* back to 0: its wait goes on */
                EXPECT(c.f[1].current == 0 && c.f[1].cooldown < kept && c.f[1].cooldown + 3 >= kept);   /* less this step's count */
            }
        }
    }
    {   /* [Gen 2] Hit heat on an AC2 body by its rate: ZWG-RF/37 (heat 91)
         * adds 91 x 0.24 = 21.84 temperature in the story, 2.6 x that in the
         * arena and VS. */
        for (int vs = 0; vs < 2; ++vs) {
            static acr_gen1_battle c;
            setup(&c, 3000);
            c.f[0].weapons = 1; c.f[0].weapon[0] = rifle(); c.f[0].ammo[0] = 200;
            c.f[0].weapon[0].gen2_heat = 91;
            acr_gen1_fighter *t = &c.f[1];
            t->gen2 = 1; t->gen2_damage_pct = 171; t->gen2_heat_pct = (uint16_t)(vs ? 260 : 100);
            t->gen2_stability = 100; t->gen2_temp_limit = 100000000;
            int n = 0;
            while (t->ap == t->ap_max && n++ < 400) acr_gen1_battle_step(&c, none, fire);
            const int32_t hit = t->ap_max - t->ap;
            EXPECT(hit == acr_gen1_hit_ap(218, 27) * 171 / 100);
            const int32_t want = vs ? 567840 : 218400;   /* 1/10000ths, before a step's cooling */
            EXPECT(t->gen2_temp <= want && t->gen2_temp > want - 20000);
            if (!(t->gen2_temp <= want && t->gen2_temp > want - 20000)) printf("  gen2 heat %d: %d\n", vs, t->gen2_temp);
        }
    }
    {   /* [Gen 2] AC2's gun lock (0x157FB8): locked the first step in the
         * inner box, even on a target moving fast, aiming straight at it;
         * the lead is refined once every FCS sight frames (65 here: from
         * the 24th step, 2.727 frames a step), at most gen2_lead_max times. */
        static acr_gen1_battle c;
        setup(&c, 3000);
        c.f[0].weapons = 1; c.f[0].weapon[0] = rifle(); c.f[0].ammo[0] = 0;
        acr_gen1_weapon *w = &c.f[0].weapon[0];
        w->box_w = w->box_h = w->inner_w = w->inner_h = 1000;   /* keep it in the box */
        w->gen2_sight = 65; w->gen2_lead_max = 3;
        acr_gen1_input mv[2];
        memset(mv, 0, sizeof mv);
        mv[1].strafe = 1; mv[1].boost = 1;
        int locked_from = -1, early_err = 0, late_err = 4096;
        for (int t = 0; t < 34; ++t) {
            c.f[1].ac.energy = 28000;
            acr_gen1_battle_step(&c, mv, idle);
            if (c.f[0].locked && locked_from < 0) locked_from = t;
            const double dx = (c.f[1].ac.x - c.f[0].ac.x) / 64.0, dz = (c.f[1].ac.z - c.f[0].ac.z) / 64.0;
            int direct = (int)lround(atan2(dx, dz) * 4096.0 / (2.0 * 3.14159265358979)) & 4095;
            int err = ((int)c.f[0].lead_yaw - direct) & 4095;
            if (err > 2048) err -= 4096;
            if (err < 0) err = -err;
            if (t >= 2 && t <= 21 && err > early_err) early_err = err;
            if (t >= 26 && err < late_err) late_err = err;
        }
        EXPECT(locked_from == 0);
        EXPECT(early_err <= 12);      /* no lead yet: straight at it */
        EXPECT(late_err >= 30);       /* led */
        if (early_err > 12 || late_err < 30) printf("  gen2 lead: early %d late %d\n", early_err, late_err);
    }
    /* Projectiles pass (docs/feel/projectiles.md), values from the ACG1PLUS
     * mapping (weapon-map.md, battle-system.md) and the shot tables. */
    {
        static acr_gen1_battle pb;
        /* Speed and life: WG-RF35 flies 700 a tick (pool +0x24 measured
         * 701 with rounding), range 8,500: life = range / speed + 1 = 13
         * ticks (0x8008A898; measured 13). No target on the line. */
        setup(&pb, 3000);
        pb.f[1].ac.x = 4000 * 64;
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = rifle(); pb.f[0].weapon[0].range = 8500; pb.f[0].weapon[0].lock_ms = 0;
        pb.f[0].ammo[0] = 200;
        acr_gen1_battle_step(&pb, none, fire);
        int si = -1;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) if (pb.shot[k].active) si = k;
        EXPECT(si >= 0);
        if (si >= 0) {
            const double v = sqrt((double)pb.shot[si].vx * pb.shot[si].vx + (double)pb.shot[si].vy * pb.shot[si].vy +
                                  (double)pb.shot[si].vz * pb.shot[si].vz) / 64.0;
            EXPECT(v > 698 && v < 702);
            int life = 1;
            while (pb.shot[si].active && life < 40) { acr_gen1_battle_step(&pb, none, idle); ++life; }
            EXPECT(life == 8500 / 700 + 1);
        }
        /* Pellets: WG-HG235 (B table +14 = 3, spread mask 383): three shots
         * a trigger for one round, each axis off by at most 383 / 2 of 4096. */
        setup(&pb, 3000);
        pb.f[1].ac.x = 4000 * 64;
        acr_gen1_weapon hg = rifle();
        hg.lock_ms = 0; hg.speed = 720; hg.range = 4800; hg.pellets = 3; hg.spread = 383;
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = hg; pb.f[0].ammo[0] = 50;
        acr_gen1_battle_step(&pb, none, fire);
        EXPECT(shots_alive(&pb) == 3 && pb.f[0].ammo[0] == 49);
        {
            int differ = 0, within = 1;
            const acr_gen1_shot *s0 = NULL;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                const acr_gen1_shot *s = &pb.shot[k];
                if (!s->active) continue;
                /* facing +z: x and y are the spread alone (speed 720 x 64 / 4096 per unit) */
                const int64_t lim = (int64_t)(383 / 2 + 1) * 720 * 64 / 4096 + 1;
                if (s->vx > lim || s->vx < -lim || s->vy > lim + 2 * 720 * 64 / 4096 || s->vy < -lim - 2 * 720 * 64 / 4096) within = 0;
                if (s0 && (s->vx != s0->vx || s->vy != s0->vy)) differ = 1;
                if (!s0) s0 = s;
            }
            EXPECT(differ && within);
        }
        /* WA-Finger (A id 8): five bullets, five rounds a trigger. */
        setup(&pb, 3000);
        pb.f[1].ac.x = 4000 * 64;
        acr_gen1_weapon fg = rifle();
        fg.lock_ms = 0; fg.speed = 1000; fg.range = 3700; fg.pellets = 5; fg.pellet_ammo = 1; fg.spread = 511;
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = fg; pb.f[0].ammo[0] = 500;
        acr_gen1_battle_step(&pb, none, fire);
        EXPECT(shots_alive(&pb) == 5 && pb.f[0].ammo[0] == 495);
        /* WG-XW11 (D id 66): two shots, one from each side, one round. */
        setup(&pb, 3000);
        pb.f[1].ac.x = 4000 * 64;
        acr_gen1_weapon xw = rifle();
        xw.lock_ms = 0; xw.speed = 900; xw.range = 10500; xw.pellets = 2; xw.energy = 1;
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = xw; pb.f[0].ammo[0] = 80;
        acr_gen1_battle_step(&pb, none, fire);
        {
            int32_t xs[2] = { 0, 0 }, n = 0;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS && n < 2; ++k) if (pb.shot[k].active) xs[n++] = pb.shot[k].x;
            EXPECT(n == 2 && pb.f[0].ammo[0] == 79 && xs[0] != xs[1]);
        }
        /* No spread mask (rifles): every shot of a burst on the same line. */
        setup(&pb, 3000);
        pb.f[1].ac.x = 4000 * 64;
        acr_gen1_weapon r2 = rifle();
        r2.lock_ms = 0; r2.shots = 2;
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = r2; pb.f[0].ammo[0] = 50;
        acr_gen1_battle_step(&pb, none, fire);
        {
            const acr_gen1_shot *a = NULL, *c = NULL;
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) if (pb.shot[k].active) { if (!a) a = &pb.shot[k]; else c = &pb.shot[k]; }
            EXPECT(a && c && a->vx == c->vx && a->vy == c->vy && a->vz == c->vz);
        }
        /* Missile turning (flight table 0x80093114, kind 0): the heading
         * turns at most 110 a tick, and the speed never passes 350. */
        setup(&pb, 3000);
        pb.f[0].weapons = 1; pb.f[0].weapon[0] = small_missile(); pb.f[0].ammo[0] = 40;
        while (pb.f[0].ammo[0] == 40) acr_gen1_battle_step(&pb, none, fire);
        pb.f[1].ac.x = 3000 * 64;                     /* the target jumps aside */
        int mi = -1;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) if (pb.shot[k].active && pb.shot[k].missile) mi = k;
        EXPECT(mi >= 0);
        if (mi >= 0) {
            int worst = 0, fastest = 0, turned = 0;
            uint16_t yaw = pb.shot[mi].yaw;
            for (int k = 0; k < 30 && pb.shot[mi].active; ++k) {
                acr_gen1_battle_step(&pb, none, idle);
                if (!pb.shot[mi].active) break;
                int d = (int)pb.shot[mi].yaw - (int)yaw;
                d = ((d + 2048) & 4095) - 2048;
                if (d < 0) d = -d;
                if (d > worst) worst = d;
                if (d) turned = 1;
                yaw = pb.shot[mi].yaw;
                const double v = sqrt((double)pb.shot[mi].vx * pb.shot[mi].vx + (double)pb.shot[mi].vz * pb.shot[mi].vz +
                                      (double)pb.shot[mi].vy * pb.shot[mi].vy) / 64.0;
                if ((int)v > fastest) fastest = (int)v;
            }
            EXPECT(turned && worst <= 110);
            EXPECT(fastest <= 350 + 16);              /* + gravity before ignition / after burn-out */
        }
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 battle: all passed (first hit after %d steps)\n", steps);
    return 0;
}
