/* The computer pilots' look ahead: would a shot fired now meet the stage?
 * (acr_gen1_battle_shot_blocked, the hard brain's trigger; 2026-12-04.)
 *
 * The first wall test was one line, chest to chest. It let the pilots fire
 * into low cover, pillar edges and the wall ahead of a moving target, with
 * the chest line clear. Here, on a made-up stage:
 *   1. the cases by hand (low cover, a pillar edge, a lock aimed into a
 *      pillar, missile tubes, a wall right behind the target);
 *   2. what the look ahead says against what a shot then does, over a few
 *      thousand random stands: "blocked" must mean the shot ends on the
 *      stage, "clear" that it reaches the target;
 *   3. hard-brain fights: the trigger is never down while the look ahead
 *      says blocked, and the pilots still fight (no stand-off). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_battle.h"
#include "acr_gen1_stage.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static const acr_gen1_root_key k_walk[] = { { 2, 0, 0, -248 }, { 4, 0, 0, -548 } };
static const acr_gen1_root_key k_jump[] = { { 7, 0, 0, 0 }, { 9, 0, -400, 0 } };

static acr_gen1_ac_def make_def(const acr_gen1_stage *stage) {
    acr_gen1_ac_def d;
    memset(&d, 0, sizeof d);
    d.stats.energy_capacity = 28000;
    d.stats.rise_drain = 400;
    d.stats.refill_standing = 200;
    d.stats.refill_moving = 100;
    d.stats.red_zone = 8000;
    d.stats.thrust = 32; d.stats.thrust_80 = 25; d.stats.thrust_120 = 38;
    d.stats.turn_accel = 22; d.stats.turn_speed = 41; d.stats.friction = 43;
    acr_gen1_motion_from_stats(&d.stats, &d.motion);
    static acr_gen1_root_track walk, jump;
    walk.length = 4; walk.count = 2; walk.keys = k_walk;
    jump.length = 9; jump.count = 2; jump.keys = k_jump;
    d.anim[ACR_GEN1_ANIM_WALK] = &walk;
    d.anim[ACR_GEN1_ANIM_JUMP] = &jump;
    d.landing_steps = 20;
    d.stage = stage;
    return d;
}

static void quad(acr_gen1_stage *s, int32_t a0, int32_t a1, int32_t a2, int32_t b0, int32_t b1, int32_t b2,
                 int32_t c0, int32_t c1, int32_t c2, int32_t d0, int32_t d1, int32_t d2) {
    const int32_t v[4][3] = { { a0, a1, a2 }, { b0, b1, b2 }, { c0, c1, c2 }, { d0, d1, d2 } };
    EXPECT(acr_gen1_stage_add(s, v, 4));
}

/* A block standing on the floor (y down: its top is at -h): four sides and a lid. */
typedef struct block { int32_t x0, z0, x1, z1, h; } block;
static void add_block(acr_gen1_stage *s, const block *k) {
    quad(s, k->x0, 0, k->z0, k->x0, -k->h, k->z0, k->x0, -k->h, k->z1, k->x0, 0, k->z1);
    quad(s, k->x1, 0, k->z0, k->x1, -k->h, k->z0, k->x1, -k->h, k->z1, k->x1, 0, k->z1);
    quad(s, k->x0, 0, k->z0, k->x0, -k->h, k->z0, k->x1, -k->h, k->z0, k->x1, 0, k->z0);
    quad(s, k->x0, 0, k->z1, k->x0, -k->h, k->z1, k->x1, -k->h, k->z1, k->x1, 0, k->z1);
    quad(s, k->x0, -k->h, k->z0, k->x1, -k->h, k->z0, k->x1, -k->h, k->z1, k->x0, -k->h, k->z1);
}

/* A rifle with a lock. Its muzzle: `right` of the AC's middle, `up` from
 * the feet, 30 ahead (a hand gun's is lower than the chest and off to the
 * side; the chest line starts at 0 / 120 / 0). */
static acr_gen1_weapon rifle(int right, int up) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN; w.attack = 218; w.ammo = 2000; w.range = 9000;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200;
    w.lock_value = 60; w.interval = 5; w.speed = 700; w.shots = 1;
    w.muzzle[0] = (int16_t)right; w.muzzle[1] = (int16_t)up; w.muzzle[2] = 30; w.muzzle_ok = 1;
    return w;
}

static uint16_t yaw_to(int32_t x0, int32_t z0, int32_t x1, int32_t z1) {      /* facing: 0 = +z, 1024 = +x */
    const double a = atan2((double)(x1 - x0), (double)(z1 - z0)) * 4096.0 / 6.283185307179586;
    return (uint16_t)((int)floor(a + 0.5) & 4095);
}

/* Two ACs standing on the floor (y 0), 0 turned to face 1, 0 with `w`. */
static void stand(acr_gen1_battle *b, const acr_gen1_stage *st, const acr_gen1_ac_def *def, const acr_gen1_weapon *w,
                  int32_t ax, int32_t az, int32_t bx, int32_t bz) {
    memset(b, 0, sizeof *b);
    b->stage = st;
    b->step_ms = 45;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        f->def = def;
        f->intercept_shot = -1; f->swing_target = -1; f->last_missile = -1;
        f->ap = f->ap_max = 8000;
        f->shell_factor = 27; f->energy_factor = 32;
    }
    b->f[0].weapon[0] = *w;
    b->f[0].weapons = 1; b->f[0].ammo[0] = w->ammo;
    acr_gen1_ac_spawn(&b->f[0].ac, def, ax * 64, az * 64, yaw_to(ax, az, bx, bz));
    acr_gen1_ac_spawn(&b->f[1].ac, def, bx * 64, bz * 64, yaw_to(bx, bz, ax, az));
}

static void idle(acr_gen1_battle *b, int steps) {
    acr_gen1_input in[2];
    acr_gen1_actions act[2];
    memset(in, 0, sizeof in);
    memset(act, 0, sizeof act);
    for (int t = 0; t < steps; ++t) acr_gen1_battle_step(b, in, act);
}

/* One press of 0's trigger, then what its shot ended on (ACR_GEN1_END_*;
 * 0: nothing left the gun, or it never ended). */
static int shoot(acr_gen1_battle *b) {
    acr_gen1_input in[2];
    acr_gen1_actions act[2];
    memset(in, 0, sizeof in);
    memset(act, 0, sizeof act);
    const uint32_t before = b->shot_serial;
    act[0].fire = 1;
    acr_gen1_battle_step(b, in, act);
    if (b->shot_serial == before) return 0;
    const uint32_t serial = before + 1;
    for (int t = 0; t < 80; ++t) {
        const acr_gen1_shot_end *e = acr_gen1_battle_shot_end(b, serial);
        if (e) return e->kind;
        idle(b, 1);
    }
    return 0;
}

static uint32_t g_rng = 12345u;
static int32_t rnd(int32_t lo, int32_t hi) {      /* lo..hi inclusive */
    g_rng = g_rng * 1664525u + 1013904223u;
    return lo + (int32_t)((g_rng >> 8) % (uint32_t)(hi - lo + 1));
}

/* The test yard: a floor and, on it, low cover (100: under the chest line
 * at 120, over a hand gun at 80), a tall pillar, more cover and pillars of
 * other sizes. */
static const block k_yard[] = {
    { 1000, -400, 1040, 400, 100 },          /* [0] low cover across the +x way */
    { 2000, 600, 2400, 1000, 3000 },         /* [1] a tall pillar */
    { -3000, -3000, -2600, -2600, 3000 },    /* another */
    { -2500, 1500, -1500, 1560, 140 },       /* cover a little over the chest line */
    { 500, -3500, 560, -2000, 60 },          /* a kerb */
    { -4500, -500, -4200, 2500, 180 },       /* a long low block */
    { 3000, -2500, 4200, -2300, 3000 },      /* a wall section */
    { 1500, 2500, 1700, 2700, 110 },         /* a crate */
};
#define YARD (int)(sizeof k_yard / sizeof k_yard[0])
#define YARD_HALF 6000

/* Clear of every block by `gap` (an AC's body is 100 out from its middle)? */
static int free_spot(int32_t x, int32_t z, int32_t gap) {
    for (int k = 0; k < YARD; ++k)
        if (x > k_yard[k].x0 - gap && x < k_yard[k].x1 + gap && z > k_yard[k].z0 - gap && z < k_yard[k].z1 + gap) return 0;
    return 1;
}

int main(void) {
    acr_gen1_world_mirror = 0;
    static acr_gen1_stage st;
    memset(&st, 0, sizeof st);
    quad(&st, -8000, 0, -8000, 8000, 0, -8000, 8000, 0, 8000, -8000, 0, 8000);
    for (int k = 0; k < YARD; ++k) add_block(&st, &k_yard[k]);
    const acr_gen1_ac_def def = make_def(&st);
    static acr_gen1_battle b;
    acr_gen1_ai_view v;

    /* ---- 1. by hand ---- */

    /* Low cover (100 high) between the two. The chests (120 up) see each
     * other over it: the old test said clear. The gun (80 up) doesn't: the
     * shot ends on the cover. Locked (aimed at the target's middle) and
     * unlocked (level along the facing) alike. */
    {
        const acr_gen1_weapon w = rifle(40, 80);
        stand(&b, &st, &def, &w, 0, 0, 2000, 0);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(!b.f[0].locked && !v.blocked && v.shot_blocked);            /* no lock yet: along the facing */
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && v.in_box && !v.blocked && v.shot_blocked);
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 1);
        EXPECT(shoot(&b) == ACR_GEN1_END_WALL && b.f[1].ap == 8000);
        /* The same gun carried above the cover (150 up): clear, and it hits. */
        const acr_gen1_weapon hi = rifle(40, 150);
        stand(&b, &st, &def, &hi, 0, 0, 2000, 0);
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && !v.blocked && !v.shot_blocked);
        EXPECT(shoot(&b) == ACR_GEN1_END_HIT && b.f[1].ap < 8000);
        /* And the low gun beside the cover (z -1500: nothing between). */
        stand(&b, &st, &def, &w, 0, -1500, 2000, -1500);
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && !v.blocked && !v.shot_blocked);
        EXPECT(shoot(&b) == ACR_GEN1_END_HIT);
    }

    /* A pillar's edge. Facing +x the AC's right is -z. Standing 20 clear of
     * the pillar's side (z 1000), the chest line passes it; a gun 60 to the
     * right starts behind the edge and its shot ends on the pillar. The
     * same gun on the left side passes. */
    {
        const acr_gen1_weapon right = rifle(60, 110), left = rifle(-60, 110);
        stand(&b, &st, &def, &right, 0, 1020, 4000, 1020);
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && !v.blocked && v.shot_blocked);
        EXPECT(shoot(&b) == ACR_GEN1_END_WALL && b.f[1].ap == 8000);
        stand(&b, &st, &def, &left, 0, 1020, 4000, 1020);
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && !v.blocked && !v.shot_blocked);
        EXPECT(shoot(&b) == ACR_GEN1_END_HIT);
    }

    /* Paired weapons (weapon arms) fire mirrored from both sides: with one
     * side behind the pillar's edge the trigger waits, whichever side the
     * measured muzzle is. */
    {
        acr_gen1_weapon arms = rifle(-60, 110);       /* measured on the left (the clear side here) */
        arms.mount = ACR_GEN1_MOUNT_ARMS; arms.shots = 2;
        stand(&b, &st, &def, &arms, 0, 1020, 4000, 1020);
        idle(&b, 40);
        EXPECT(b.f[0].locked && acr_gen1_battle_shot_blocked(&b, 0) == 1);
        stand(&b, &st, &def, &arms, 0, 1200, 4000, 1200);     /* both sides past the edge */
        idle(&b, 40);
        EXPECT(b.f[0].locked && acr_gen1_battle_shot_blocked(&b, 0) == 0);
    }

    /* The lead point. A lock aims where the target will be when the shot
     * gets there. A target walking across, toward the far side of the
     * pillar: for a while it is still in plain view (the chest line and the
     * straight way to it are clear) while the lock already aims behind the
     * pillar's edge. The old test fired then, into the pillar. */
    {
        const acr_gen1_weapon w = rifle(0, 120);
        stand(&b, &st, &def, &w, 0, 800, 4000, 2300);
        b.f[1].ac.yaw = 2048;                                /* the target walks along -z, behind the pillar */
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        in[1].move = 1;
        int found = 0, end = 0, clear_first = 0;
        for (int t = 0; t < 600 && !found; ++t) {
            acr_gen1_battle_step(&b, in, act);
            acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
            if (b.f[0].locked && !v.blocked && !v.shot_blocked) clear_first = 1;
            if (clear_first && b.f[0].locked && !v.blocked && v.shot_blocked) {
                found = 1;
                act[0].fire = 1;                             /* fire anyway: where does the shot go? */
                const uint32_t serial = b.shot_serial + 1;
                acr_gen1_battle_step(&b, in, act);
                act[0].fire = 0;
                EXPECT(b.shot_serial == serial);
                for (int k = 0; k < 80 && !end; ++k) {
                    const acr_gen1_shot_end *e = acr_gen1_battle_shot_end(&b, serial);
                    if (e) end = e->kind;
                    else acr_gen1_battle_step(&b, in, act);
                }
            }
        }
        EXPECT(clear_first && found);                        /* in view, the lock already behind the edge */
        EXPECT(end == ACR_GEN1_END_WALL && b.f[1].ap == 8000);
    }

    /* A wall right behind the target is not in the way: the look ahead
     * stops at the target's hit cylinder. */
    {
        const acr_gen1_weapon w = rifle(40, 110);
        stand(&b, &st, &def, &w, 400, -2600, 2880, -2400);    /* the wall section's face is at x 3000 */
        idle(&b, 40);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(b.f[0].locked && !v.blocked && !v.shot_blocked);
        EXPECT(shoot(&b) == ACR_GEN1_END_HIT);
    }

    /* Rockets (straight weapons) fly along the facing: judged the same way. */
    {
        acr_gen1_weapon w = rifle(40, 80);
        w.straight = 1; w.lock_ms = 0; w.box_w = w.box_h = w.inner_w = w.inner_h = 0;
        stand(&b, &st, &def, &w, 0, 0, 2000, 0);              /* behind the low cover */
        idle(&b, 5);
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 1);
        EXPECT(shoot(&b) == ACR_GEN1_END_WALL);
        stand(&b, &st, &def, &w, 0, -1500, 2000, -1500);
        idle(&b, 5);
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
        EXPECT(shoot(&b) == ACR_GEN1_END_HIT);
    }

    /* Missiles leave from the launcher's tubes. A tube on the right
     * shoulder, behind the pillar's edge: wait. On the left: clear. A tube
     * that points straight up is not judged (its missile climbs first). */
    {
        acr_gen1_weapon m;
        memset(&m, 0, sizeof m);
        m.kind = ACR_GEN1_MISSILE; m.ammo = 20; m.range = 9000; m.volley_a = 1; m.max_locks = 1;
        m.tubes[0] = 1;
        m.tube[0][0][0] = 80; m.tube[0][0][1] = 200; m.tube[0][0][2] = 0;      /* right, up, ahead */
        stand(&b, &st, &def, &m, 0, 1020, 4000, 1020);
        acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
        EXPECT(!v.blocked && v.shot_blocked);
        b.f[0].weapon[0].tube[0][0][3] = 1024;                                 /* straight up */
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
        b.f[0].weapon[0].tube[0][0][3] = 0;
        b.f[0].weapon[0].tube[0][0][0] = -80;                                  /* the left shoulder */
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
        /* Two sides: one clear tube is not enough. */
        b.f[0].weapon[0].volley_b = 1; b.f[0].weapon[0].tubes[1] = 1;
        b.f[0].weapon[0].tube[1][0][0] = 80; b.f[0].weapon[0].tube[1][0][1] = 200;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 1);
        /* An older import without tubes: the stand-in launch points (60 either side, 120 up). */
        b.f[0].weapon[0].tubes[0] = b.f[0].weapon[0].tubes[1] = 0;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 1);
        b.f[0].weapon[0].flight.kind = 4;                                      /* the vertical launcher */
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
    }

    /* Nothing to judge: no stage, a dead target, the blade. And asking
     * changes nothing in the fight. */
    {
        const acr_gen1_weapon w = rifle(40, 80);
        stand(&b, &st, &def, &w, 0, 0, 2000, 0);
        idle(&b, 40);
        static acr_gen1_battle copy;
        copy = b;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 1);
        EXPECT(memcmp(&copy, &b, sizeof b) == 0);
        b.f[1].ap = 0;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
        b.f[1].ap = 8000;
        b.f[0].weapon[0].kind = ACR_GEN1_BLADE;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
        b.f[0].weapon[0].kind = ACR_GEN1_GUN;
        b.stage = NULL;
        EXPECT(acr_gen1_battle_shot_blocked(&b, 0) == 0);
    }

    /* ---- 2. the look ahead against the shot ---- */

    /* Random stands around the yard, guns at different heights and sides.
     * With a lock on a standing target the look ahead and the shot must
     * agree: blocked = the shot ends on the stage, clear = it hits (but for
     * a shot grazing an edge, see below). Counted too: how often the old chest line alone would have let
     * the shot go into the stage. */
    {
        int tried = 0, said_blocked = 0, said_clear = 0, wrong = 0, chest_clear_but_wall = 0;
        static const int k_right[] = { 60, -60, 40, 0 }, k_up[] = { 80, 110, 150, 120 };
        for (int n = 0; n < 6000; ++n) {
            const int32_t ax = rnd(-5000, 5000), az = rnd(-5000, 5000), bx = rnd(-5000, 5000), bz = rnd(-5000, 5000);
            const int64_t dx = bx - ax, dz = bz - az;
            if (dx * dx + dz * dz < 500 * 500 || dx * dx + dz * dz > (int64_t)6000 * 6000) continue;
            if (!free_spot(ax, az, 160) || !free_spot(bx, bz, 160)) continue;
            const acr_gen1_weapon w = rifle(k_right[n & 3], k_up[(n >> 2) & 3]);
            stand(&b, &st, &def, &w, ax, az, bx, bz);
            idle(&b, 40);
            if (!b.f[0].locked) continue;                    /* (the lock box doesn't ask about walls: nearly all lock) */
            acr_gen1_ai_look(&b, 0, YARD_HALF, &v);
            const int blocked = acr_gen1_battle_shot_blocked(&b, 0);
            const int end = shoot(&b);
            ++tried;
            if (blocked) { ++said_blocked; wrong += end != ACR_GEN1_END_WALL; }
            else { ++said_clear; wrong += end != ACR_GEN1_END_HIT; }
            if (!v.blocked && end == ACR_GEN1_END_WALL) ++chest_clear_but_wall;
            if ((blocked && end != ACR_GEN1_END_WALL) || (!blocked && end != ACR_GEN1_END_HIT))
                printf("  disagree: (%d, %d) -> (%d, %d), gun %d right %d up: said %s, shot ended %d\n", ax, az, bx, bz,
                       k_right[n & 3], k_up[(n >> 2) & 3], blocked ? "blocked" : "clear", end);
        }
        printf("look ahead against the shot: %d stands, %d blocked, %d clear, %d disagree; the chest line alone would have "
               "fired %d shots into the stage\n", tried, said_blocked, said_clear, wrong, chest_clear_but_wall);
        EXPECT(tried > 2000 && said_blocked > 100 && said_clear > 1000);
        /* Not quite never: a shot flies in steps at a rounded speed, the
         * look ahead is one line, and the two can pass an edge a few units
         * apart. A handful of grazing stands in thousands; anything more
         * would be a real difference between the two. */
        EXPECT(wrong * 200 <= tried);
        EXPECT(chest_clear_but_wall > 0);                    /* the yard does have what the old test missed */
    }

    /* ---- 3. hard-brain fights in the yard ---- */

    /* Two hard-brain pilots, low guns, two minutes a fight. Every step:
     * the trigger is not down while the look ahead says blocked. And they
     * still fight: shots are fired and land. */
    {
        int64_t fired = 0, hit = 0, wall = 0, blocked_steps = 0, steps = 0;
        for (int fight = 0; fight < 6; ++fight) {
            const acr_gen1_weapon w = rifle(fight & 1 ? 60 : -60, 80 + 10 * (fight % 3));
            stand(&b, &st, &def, &w, -3500, fight * 300 - 800, 3500, 600 - fight * 250);
            b.f[1].weapon[0] = w; b.f[1].weapons = 1; b.f[1].ammo[0] = w.ammo;
            static acr_gen1_ai ai[2];
            for (int i = 0; i < 2; ++i) {
                acr_gen1_ai_profile prof;
                acr_gen1_ai_preset(&prof, i ? ACR_GEN1_AI_AGGRESSOR : ACR_GEN1_AI_BALANCED);
                prof.brain = ACR_GEN1_BRAIN_UTILITY;
                acr_gen1_ai_init(&ai[i], &prof, 900u + (uint32_t)(fight * 2 + i));
            }
            uint32_t seen = b.shot_serial;
            static uint8_t counted[65536];                   /* by shot serial */
            memset(counted, 0, sizeof counted);
            for (int t = 0; t < 120 * 22 && b.f[0].ap > 0 && b.f[1].ap > 0; ++t) {
                acr_gen1_input in[2];
                acr_gen1_actions act[2];
                memset(in, 0, sizeof in);
                memset(act, 0, sizeof act);
                for (int i = 0; i < 2; ++i) {
                    acr_gen1_ai_look(&b, i, YARD_HALF, &v);
                    acr_gen1_ai_think(&ai[i], &v, b.step_ms, &in[i], &act[i]);
                    EXPECT(!(v.shot_blocked && act[i].fire));
                    EXPECT(v.shot_blocked || !v.blocked);                      /* the chest line is part of it */
                    blocked_steps += v.shot_blocked;
                    ++steps;
                }
                acr_gen1_battle_step(&b, in, act);
                fired += b.shot_serial - seen;
                seen = b.shot_serial;
                /* What each shot ended on, from the fight's own notes. */
                for (int k = 0; k < ACR_GEN1_SHOT_ENDS; ++k) {
                    const acr_gen1_shot_end *e = &b.shot_end[k];
                    if (!e->serial || counted[e->serial & 65535]) continue;
                    counted[e->serial & 65535] = 1;
                    hit += e->kind == ACR_GEN1_END_HIT;
                    wall += e->kind == ACR_GEN1_END_WALL;
                }
            }
        }
        printf("yard fights: %lld shots fired, %lld hit, %lld ended on the stage; the way was blocked %lld of %lld pilot "
               "steps\n", (long long)fired, (long long)hit, (long long)wall, (long long)blocked_steps, (long long)steps);
        EXPECT(fired > 200);                                 /* they do shoot */
        EXPECT(hit > wall);                                  /* and mostly at the target */
        EXPECT(blocked_steps * 2 < steps);                   /* not stuck behind something all fight */
    }

    acr_gen1_stage_free(&st);
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 shot path: ok\n");
    return 0;
}
