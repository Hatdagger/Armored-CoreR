/* [Gen2] AC2's arena AI (src/gen2/acr_gen2_ai.c) on a made-up pilot. The
 * routines themselves are checked against the game's code by
 * tools/gen2/emu_ai.py; this checks that the whole step behaves: it turns
 * toward the target, fires a gun at a target in front, keeps to the pad
 * layout and repeats itself from the same seed. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "acr_gen2_ai.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static uint8_t pilot[ACR_GEN2_AI_PILOT_BYTES];

/* Two behaviours (ROUND REAR, BOOST CHARGE) offered for an arm weapon, a
 * pilot who reacts 8 frames late. */
static void make_pilot(void)
{
    memset(pilot, 0, sizeof pilot);
    pilot[0x00] = 2;  pilot[0x04] = 60; pilot[0x05] = 20; pilot[0x06] = 0; pilot[0x07] = 20;   /* slot 0 */
    pilot[0x40] = 6;  pilot[0x44] = 20; pilot[0x45] = 60; pilot[0x46] = 0; pilot[0x47] = 20;   /* slot 1 */
    uint8_t *t = pilot + 0x800;                     /* table 0: arm weapons */
    t[0x00] = 0; t[0x01] = 100; t[0x02] = 10; t[0x03] = 100; t[0x04] = 60; t[0x06] = 200;
    t[0x20] = 1; t[0x21] = 80;  t[0x22] = 10; t[0x23] = 100; t[0x24] = 60; t[0x26] = 200;
    uint8_t *h = t + 0x400;                         /* its header */
    h[0x01] = 100; h[0x02] = 10; h[0x03] = 100; h[0x08] = 100; h[0x0E] = 100; h[0x0C] = 30; h[0x0D] = 30;
    h[0x12] = 0xFF; h[0x13] = 0xFF;                 /* fire on a lock at any distance */
    pilot[0x1C02] = 45;                             /* skill: 8 frames late */
    pilot[0x1C04] = 50; pilot[0x1C05] = 50;
    pilot[0x1C0C] = 50; pilot[0x1C0D] = 50; pilot[0x1C0E] = 0; pilot[0x1C0F] = 50;
}

static void make_world(acr_gen2_ai_world *w, float tx, float tz)
{
    memset(w, 0, sizeof *w);
    acr_gen2_ai_unit *s = &w->self;
    s->height = 10.0f; s->headroom = 100.0f; s->gravity = 0.042f;
    s->turn_accel = 0.0016f; s->turn_max = 0.026f;
    s->energy = s->energy_max = 38000; s->red_zone = 4000; s->refill = 300;
    s->ap = s->ap_max = 8000; s->leg_kind = 0; s->state = 1;
    s->weapons = 1; s->current = 0;
    s->w[0].row = 0x10; s->w[0].type = 0; s->w[0].cls = 0; s->w[0].reload = 10;
    s->w[0].ammo = s->w[0].ammo_max = 300; s->w[0].range = 300.0f;
    w->target = *s;
    w->target.pos[0] = tx; w->target.pos[2] = tz;
    for (int k = 0; k < 3; ++k) {
        w->in_max[k] = 400.0f; w->in_min[k] = -400.0f; w->out_max[k] = 500.0f; w->out_min[k] = -500.0f;
    }
    w->in_max[1] = 100.0f; w->in_min[1] = -300.0f;
    w->line_clear = 1;
}

/* A crude AC: the turn buttons turn it at its turn rate. */
static void apply_turn(acr_gen2_ai_unit *s, uint32_t pad)
{
    float a = 0.0f;
    if (pad & ACR_GEN2_PAD_TURN_R) a += s->turn_accel;   /* right: yaw up, as in acr_gen2_move.c */
    if (pad & ACR_GEN2_PAD_TURN_L) a -= s->turn_accel;
    s->yaw_speed = a != 0.0f ? s->yaw_speed + a : s->yaw_speed * 0.5f;
    if (s->yaw_speed > s->turn_max) s->yaw_speed = s->turn_max;
    if (s->yaw_speed < -s->turn_max) s->yaw_speed = -s->turn_max;
    s->yaw += s->yaw_speed;
    if (s->yaw > 3.14159265f) s->yaw -= 6.28318531f;
    if (s->yaw < -3.14159265f) s->yaw += 6.28318531f;
}

static void test_turns(void)
{
    static acr_gen2_ai ai;
    acr_gen2_ai_world w;
    make_world(&w, 150.0f, 0.0f);   /* off to the side: the yaw that faces it is -pi/2 */
    acr_gen2_ai_init(&ai, pilot, &w, 7);
    int both = 0, turned = 0;
    for (int f = 0; f < 600; ++f) {
        const uint32_t pad = acr_gen2_ai_step(&ai, &w);
        if ((pad & ACR_GEN2_PAD_TURN_L) && (pad & ACR_GEN2_PAD_TURN_R)) ++both;
        if (pad & (ACR_GEN2_PAD_TURN_L | ACR_GEN2_PAD_TURN_R)) ++turned;
        apply_turn(&w.self, pad);
    }
    EXPECT(both == 0);
    EXPECT(turned > 0);
    const float off = fabsf(w.self.yaw + 1.5707964f);
    printf("turned toward the target: off by %.3f rad\n", (double)off);
    EXPECT(off < 0.35f);
}

static void test_fires(void)
{
    static acr_gen2_ai ai;
    acr_gen2_ai_world w;
    make_world(&w, 0.0f, -120.0f);  /* straight ahead, in range */
    w.self.target_set = 1; w.self.locked = 1;
    acr_gen2_ai_init(&ai, pilot, &w, 3);
    int shots = 0;
    for (int f = 0; f < 300; ++f) {
        const uint32_t pad = acr_gen2_ai_step(&ai, &w);
        if (pad & ACR_GEN2_PAD_FIRE) ++shots;
    }
    printf("fired on %d of 300 frames\n", shots);
    EXPECT(shots > 0);

    /* out of range: no shots */
    make_world(&w, 0.0f, -900.0f);
    w.self.target_set = 1; w.self.locked = 1;
    acr_gen2_ai_init(&ai, pilot, &w, 3);
    shots = 0;
    for (int f = 0; f < 300; ++f)
        if (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_FIRE) ++shots;
    EXPECT(shots == 0);
}

static void test_repeats(void)
{
    static acr_gen2_ai a, b;
    acr_gen2_ai_world w1, w2;
    make_world(&w1, 80.0f, -60.0f);
    make_world(&w2, 80.0f, -60.0f);
    acr_gen2_ai_init(&a, pilot, &w1, 99);
    acr_gen2_ai_init(&b, pilot, &w2, 99);
    int same = 1;
    uint32_t all = 0;
    for (int f = 0; f < 900; ++f) {
        const uint32_t p = acr_gen2_ai_step(&a, &w1), q = acr_gen2_ai_step(&b, &w2);
        if (p != q) same = 0;
        all |= p;
        apply_turn(&w1.self, p);
        apply_turn(&w2.self, q);
    }
    EXPECT(same);
    EXPECT((all & 0x0009u) == 0);   /* only AC2's layout bits (no SELECT / START) */
}


/* The special moves and the extension (0x1339B8, 0x134368). */
static void test_specials(void)
{
    static acr_gen2_ai ai;
    acr_gen2_ai_world w;
    /* the build bits and the arm's kind (0x145F30, 0x146FB8) */
    EXPECT(acr_gen2_ai_build_flags(2, 0) & 0x20000u);          /* four legs fire cannons standing */
    EXPECT(acr_gen2_ai_build_flags(1, 0) & 0x20000u);          /* caterpillar too */
    EXPECT(!(acr_gen2_ai_build_flags(0, 0) & 0x20000u));       /* two legs kneel */
    EXPECT(acr_gen2_ai_build_flags(0, 2) & 0x04000000u);       /* the jump slash */
    EXPECT(acr_gen2_ai_arm_kind(ACR_GEN2_AI_NONE, 2) == 0);    /* blade arms */
    EXPECT(acr_gen2_ai_arm_kind(ACR_GEN2_AI_NONE, 0) == 3);
    EXPECT(acr_gen2_ai_arm_kind(1, 0) == 1 && acr_gen2_ai_arm_kind(7, 0) == 3);

    /* a blade: the target 30 m ahead, level, the line clear: a lunge (forward + circle) */
    make_world(&w, 0.0f, -30.0f);
    w.self.left_kind = 0; w.self.arm = 0; w.self.ext_kind = ACR_GEN2_AI_NONE;
    acr_gen2_ai_init(&ai, pilot, &w, 5);
    EXPECT(ai.sp.type == 0 && ai.sp.plan == 1);
    int blade = 0;
    for (int f = 0; f < 20; ++f) blade |= (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_BLADE) != 0;
    EXPECT(blade);
    /* out of reach (200 m): no swing */
    make_world(&w, 0.0f, -200.0f);
    w.self.left_kind = 0; w.self.arm = 0; w.self.ext_kind = ACR_GEN2_AI_NONE;
    acr_gen2_ai_init(&ai, pilot, &w, 5);
    blade = 0;
    for (int f = 0; f < 60; ++f) blade |= (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_BLADE) != 0;
    EXPECT(!blade);

    /* a shield: up when a shot comes in, down 30 frames after it has gone */
    make_world(&w, 0.0f, -200.0f);
    w.self.left_kind = 2; w.self.arm = 2; w.self.ext_kind = ACR_GEN2_AI_NONE;
    acr_gen2_ai_init(&ai, pilot, &w, 5);
    EXPECT(ai.sp.type == 2 && ai.sp.plan == 2);
    w.shot.id = 1; w.shot.pos[2] = -40.0f; w.shot.vel[2] = 3.0f;
    int up = -1;
    for (int f = 0; f < 10 && up < 0; ++f)
        if (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_BLADE) up = f;
    EXPECT(up >= 0);
    w.self.shield_up = 1; w.shot.id = 0;
    int down = -1;
    for (int f = 0; f < 60 && down < 0; ++f)
        if (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_BLADE) down = f;
    EXPECT(down >= 25 && down <= 35);

    /* an extension of kind 2: switched on once, a second in */
    make_world(&w, 0.0f, -200.0f);
    w.self.left_kind = ACR_GEN2_AI_NONE; w.self.arm = 3; w.self.ext_kind = 2;
    acr_gen2_ai_init(&ai, pilot, &w, 5);
    int on = -1, presses = 0;
    for (int f = 0; f < 200; ++f)
        if (acr_gen2_ai_step(&ai, &w) & ACR_GEN2_PAD_EXT) { if (on < 0) on = f; ++presses; }
    EXPECT(on == 61 && presses == 1);
}

int main(void)
{
    make_pilot();
    test_turns();
    test_fires();
    test_repeats();
    test_specials();
    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("gen2 ai: ok\n");
    return 0;
}
