#include "acr_gen2_move.h"

#include "acr_gen2_fp.h"

/* Every float operation goes through these: the PS2's rounding, and the same
 * bits on every machine (acr_gen2_fp.h). */
#define ADD(a, b) g2_add((a), (b))
#define SUB(a, b) g2_sub((a), (b))
#define MUL(a, b) g2_mul((a), (b))
#define DIV(a, b) g2_div((a), (b))

static float g2_sqrt(float v) { return g2_chop(sqrt((double)v)); }
static float g2_len(float x, float z) { return g2_sqrt(ADD(MUL(x, x), MUL(z, z))); }

#define G2_PI      3.14159274f
#define G2_TWO_PI  6.28318548f
#define G2_HALF_PI 1.57079637f
#define G2_EPS     0.001f       /* the game's own "not moving" margin */

/* Movement directions, in the AC's own frame: x, z (0x3c7f90). */
static const float DIR_X[8] = { 0.0f, 0.707107f, -0.707107f, 1.0f, -1.0f, 0.0f, 0.707107f, -0.707107f };
static const float DIR_Z[8] = { -1.0f, -0.707107f, -0.707107f, 0.0f, 0.0f, 1.0f, 0.707107f, 0.707107f };
/* Overboost goes forward, or sideways with a strafe held (0x3c7ee8). */
static const uint8_t OB_DIR[9] = { 0, 3, 4, 3, 4, 0, 3, 4, 0 };

/* Sine and cosine by series, from the same arithmetic, so every machine
 * agrees (the C library's differ in the last bit). Good to 4e-6. */
static void g2_sincos(float a, float *s, float *c)
{
    static const float SK[4] = { 2.75573192e-6f, -1.98412698e-4f, 8.33333333e-3f, -0.166666667f };
    static const float CK[5] = { -2.75573192e-7f, 2.48015873e-5f, -1.38888889e-3f, 4.16666667e-2f, -0.5f };
    float x, x2, p, sign = 1.0f;
    int i;
    while (a > G2_PI) a = SUB(a, G2_TWO_PI);
    while (a < -G2_PI) a = ADD(a, G2_TWO_PI);
    x = a;
    if (x > G2_HALF_PI) { x = SUB(G2_PI, x); sign = -1.0f; }
    else if (x < -G2_HALF_PI) { x = SUB(-G2_PI, x); sign = -1.0f; }
    x2 = MUL(x, x);
    for (p = SK[0], i = 1; i < 4; i++) p = ADD(MUL(p, x2), SK[i]);
    *s = MUL(x, ADD(MUL(p, x2), 1.0f));
    for (p = CK[0], i = 1; i < 5; i++) p = ADD(MUL(p, x2), CK[i]);
    *c = MUL(sign, ADD(MUL(p, x2), 1.0f));
}

/* atan2(y, x) the same way: odd polynomial on [0, 1] (good to 1e-5), then
 * the octant. */
static float g2_atan2(float y, float x)
{
    static const float AK[6] = { -0.0117212f, 0.05265332f, -0.11643287f, 0.19354346f, -0.33262347f, 0.99997726f };
    float ax = fabsf(x), ay = fabsf(y), a, t, t2, p;
    int i;
    if (ax == 0.0f && ay == 0.0f) return 0.0f;
    t = ax > ay ? DIV(ay, ax) : DIV(ax, ay);
    t2 = MUL(t, t);
    for (p = AK[0], i = 1; i < 6; i++) p = ADD(MUL(p, t2), AK[i]);
    a = MUL(p, t);
    if (ay > ax) a = SUB(G2_HALF_PI, a);
    if (x < 0.0f) a = SUB(G2_PI, a);
    return y < 0.0f ? -a : a;
}

static float wrap_pi(float a)
{
    while (a > G2_PI) a = SUB(a, G2_TWO_PI);
    while (a < -G2_PI) a = ADD(a, G2_TWO_PI);
    return a;
}

int acr_gen2_dir(const acr_gen2_input *in)
{
    if (in->forward) {
        if (in->left) return ACR_GEN2_DIR_FWD_L;
        if (in->right) return ACR_GEN2_DIR_FWD_R;
    }
    if (in->back) {
        if (in->left) return ACR_GEN2_DIR_BACK_L;
        if (in->right) return ACR_GEN2_DIR_BACK_R;
    }
    if (in->forward) return ACR_GEN2_DIR_FWD;
    if (in->back) return ACR_GEN2_DIR_BACK;
    if (in->left) return ACR_GEN2_DIR_L;
    return in->right ? ACR_GEN2_DIR_R : ACR_GEN2_DIR_NONE;
}

void acr_gen2_move_init(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    acr_gen2_ac zero = { 0 };
    *ac = zero;
    ac->energy = s->boost_max;
    ac->move_dir = ACR_GEN2_DIR_FWD;
    ac->ext_ammo = (uint16_t)(s->ext_ammo > 0 ? s->ext_ammo : 0);
}

/* 0x13f960 */
static void set_state(acr_gen2_ac *ac, int state)
{
    ac->state = (uint8_t)state;
    ac->substate = 0;
    ac->pending = 0;
    ac->state_frame = 0;
    ac->changed = 1;
    ac->jump_rise = 0;
}

/* 0x140af8: turning speeds up by accel a frame while a turn button is held
 * and slows by the same when it is not. */
static void turn(acr_gen2_ac *ac, const acr_gen2_input *in, float accel, float max)
{
    float v = ac->yaw_speed;
    if (in->turn_amount && in->turn_amount < 127) {   /* ACR's analog turn: a smaller cap */
        const float a = (float)in->turn_amount / 127.0f;
        max = MUL(max, MUL(a, g2_sqrt(a)));
    }
    if (in->turn > 0) v = ADD(v, accel);
    else if (in->turn < 0) v = SUB(v, accel);
    else if (0.0f < v) v = accel < v ? SUB(v, accel) : 0.0f;
    else v = v < -accel ? ADD(v, accel) : 0.0f;
    if (max < v) v = max;
    if (v < -max) v = -max;
    ac->yaw_speed = v;
    ac->yaw = ADD(ac->yaw, v);
    if (ac->yaw > G2_PI) ac->yaw = SUB(ac->yaw, G2_TWO_PI);
    else if (ac->yaw < -G2_PI) ac->yaw = ADD(ac->yaw, G2_TWO_PI);
}

/* 0x140c58: slow the ground speed by dec; returns what is left. */
static float brake(acr_gen2_ac *ac, float dec)
{
    float s = g2_len(ac->vx, ac->vz);
    float n = SUB(s, dec);
    if (n <= 0.0f) {
        ac->vx = 0.0f;
        ac->vz = 0.0f;
        return 0.0f;
    }
    ac->vx = DIV(MUL(ac->vx, n), s);
    ac->vz = DIV(MUL(ac->vz, n), s);
    return n;
}

/* 0x140d18: add a push to the ground velocity and hold the speed to max. An
 * AC already faster than max (out of an overboost) keeps its speed and
 * sheds the air acceleration a frame. */
static void push(acr_gen2_ac *ac, const acr_gen2_stats *s, float ax, float az, float max)
{
    float old = g2_len(ac->vx, ac->vz), now, to, k;
    ac->vx = ADD(ac->vx, ax);
    ac->vz = ADD(ac->vz, az);
    now = g2_len(ac->vx, ac->vz);
    if (ADD(max, G2_EPS) < old) {
        to = SUB(old, s->flymv_accel);
        if (to < max) to = max;
    } else {
        to = now;
        if (max < to) to = max;
    }
    if (0.0f < now) {
        k = DIV(to, now);
        ac->vz = MUL(ac->vz, k);
        ac->vx = MUL(ac->vx, k);
    }
}

/* 0x140bb8: accelerate along a direction of the AC's own frame. */
static void move(acr_gen2_ac *ac, const acr_gen2_stats *s, int dir, float accel, float max)
{
    float sn, cs, lx = MUL(accel, DIR_X[dir]), lz = MUL(accel, DIR_Z[dir]);
    g2_sincos(ac->yaw, &sn, &cs);
    push(ac, s, ADD(MUL(lx, cs), MUL(lz, sn)), SUB(MUL(lz, cs), MUL(lx, sn)), max);
}

/* 0x140e58: fall. */
static void fall(acr_gen2_ac *ac, float gravity, float max)
{
    float v;
    float sum = ADD(ac->vy, gravity);
    if (ADD(max, G2_EPS) < ac->vy) {
        v = SUB(ac->vy, gravity);
        if (v < max) v = max;
    } else {
        v = sum;
        if (max < v) v = max;
    }
    /* The game scales the sum to the result rather than storing it (the last
     * bit can differ); a zero sum gives 0 on the PS2. */
    ac->vy = sum != 0.0f ? MUL(sum, DIV(v, sum)) : 0.0f;
}

/* 0x143858 with the rise's values: up is negative. */
static void rise(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    float v = SUB(ac->vy, s->flyup_accel);
    if (v < -s->flyup_maxspd) v = -s->flyup_maxspd;
    ac->vy = v;
}

/* 0x143858 as the blade calls it: accel and limit given (up is negative). */
static void rise_by(acr_gen2_ac *ac, float accel, float top)
{
    float v = SUB(ac->vy, accel);
    if (v < -top) v = -top;
    ac->vy = v;
}

/* 0x13ec60 */
static int spend(acr_gen2_ac *ac, int32_t cost)
{
    if (ac->charging || ac->energy < cost) return 0;
    ac->energy -= cost;
    return 1;
}

static int can_crouch(const acr_gen2_stats *s)
{
    return s->leg_kind == ACR_GEN2_LEGS_TWO || s->leg_kind == ACR_GEN2_LEGS_FOUR;
}

static void lift_off(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    ac->vy = -s->flyup_accel;
    set_state(ac, ACR_GEN2_ST_AIR);
}

/* 0x13daf8: the booster with no direction held, on legs that can: jump. */
static int try_crouch(acr_gen2_ac *ac, const acr_gen2_stats *s, int dir)
{
    if (dir != ACR_GEN2_DIR_NONE || !can_crouch(s)) return 0;
    set_state(ac, ACR_GEN2_ST_CROUCH);
    return 1;
}

/* Two-legged walking: the walk clip's own forward movement (0x144a40). */
static void walk(acr_gen2_ac *ac, const acr_gen2_stats *s, int dir, float speed)
{
    if (speed > 0.0f) move(ac, s, dir, speed, speed);
}

/* ---- per-frame state handlers ---- */

static void st_stand(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    brake(ac, s->leg_kind == ACR_GEN2_LEGS_HOVER ? MUL(s->flymv_accel, 0.25f) : s->dash_brake);
}

static void st_turn(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in)
{
    if (ac->substate == 0) {
        ac->yaw_speed = 0.0f;
        ac->substate = 1;
        ac->changed = 1;
    }
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    brake(ac, s->leg_kind == ACR_GEN2_LEGS_HOVER ? MUL(s->flymv_accel, 0.25f) : s->dash_brake);
}

/* 0x1445c0: the first steps. No turning, and no change of mind for 7 frames. */
static void st_walk_start(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g, int dir)
{
    int d, frames;
    if (ac->substate == 0) {
        ac->move_dir = (uint8_t)(dir == ACR_GEN2_DIR_NONE ? ACR_GEN2_DIR_FWD : dir);
        ac->substate = 1;
        ac->changed = 1;
        ac->events = 0;
        return;
    }
    d = ac->move_dir;
    frames = g->walk_start_frames[d];
    ac->events = ac->state_frame >= 7;
    if (ac->state_frame >= frames - 1) {
        set_state(ac, ac->pending ? ac->pending : ACR_GEN2_ST_WALK);
        return;
    }
    if (frames > 0) walk(ac, s, d, DIV(g->walk_start_dist[d], (float)frames));
}

static void st_walk(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g,
                    const acr_gen2_input *in, int dir)
{
    if (dir != ACR_GEN2_DIR_NONE) ac->move_dir = (uint8_t)dir;
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    walk(ac, s, ac->move_dir, g->walk_speed[ac->move_dir]);
}

/* 0x143a70 (caterpillar, four legs) and 0x144de8 (hover): glide. */
static void st_glide(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in, int dir)
{
    int hover = s->leg_kind == ACR_GEN2_LEGS_HOVER;
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    if (dir == ACR_GEN2_DIR_NONE) {
        brake(ac, hover ? MUL(s->flymv_accel, 0.25f) : s->dash_brake);
        return;
    }
    ac->move_dir = (uint8_t)dir;
    if (hover) move(ac, s, dir, s->flymv_accel, s->flymv_maxspd);
    else move(ac, s, dir, s->dash_accel, s->dash_maxspd);
}

/* 0x13ba80: ground boost. While the button is held (pending 5) the stick
 * steers it; with no direction it keeps its last one. Once let go (pending
 * 6, set by the events below) it holds its direction, and after frame 16
 * coasts dash_mintime more frames before the slide. */
static void st_dash(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                    const acr_gen2_input *in, int dir)
{
    int held;
    if (ac->state_frame == 0) {
        ac->pending = ACR_GEN2_ST_DASH;
        ac->dash_idle = 0;
        ac->dash_coast = 0;
    }
    held = ac->pending == ACR_GEN2_ST_DASH;
    if (held && (float)ac->dash_idle < t->dash_mintime) {
        if (dir != ACR_GEN2_DIR_NONE) ac->dash_idle = 0;
        else ac->dash_idle++;
    }
    if (dir != ACR_GEN2_DIR_NONE && held && (float)ac->dash_idle < t->dash_mintime)
        ac->move_dir = (uint8_t)dir;
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    move(ac, s, ac->move_dir, s->dash_accel, s->dash_maxspd);
    if (held && !ac->charging && (float)ac->dash_idle < t->dash_mintime) return;
    if (ac->state_frame < 16) return;
    ac->dash_coast++;
    if (t->dash_mintime < (float)ac->dash_coast) {
        set_state(ac, ACR_GEN2_ST_BRAKE);
        ac->events = 0;
    }
}

/* 0x13bce0: the slide. At least 21 frames, then 17 more once stopped. */
static void st_brake(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in)
{
    float left;
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    left = brake(ac, s->dash_brake);
    if (ac->substate == 0) {
        if (ac->state_frame > 20 && left <= G2_EPS) {
            ac->substate = 1;
            ac->state_frame = 0;
            ac->changed = 1;
        }
    } else if (ac->state_frame > 16) {
        set_state(ac, ACR_GEN2_ST_STAND);
    }
}

/* 0x13bed8 (0x144ec8 for hovers, which lift at once): the squat before a jump. */
static void st_crouch(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g,
                      const acr_gen2_input *in)
{
    int frames = g->crouch_frames > 20 ? g->crouch_frames : 20;   /* a 20-frame blend, then the clip's end */
    if (s->leg_kind == ACR_GEN2_LEGS_HOVER) {
        brake(ac, MUL(s->flymv_accel, 0.25f));
        lift_off(ac, s);
        return;
    }
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    if (ac->state_frame < frames) return;
    ac->vx = 0.0f;
    ac->vz = 0.0f;
    ac->vy = -s->jumpspd;
    set_state(ac, ACR_GEN2_ST_AIR);
    ac->jump_rise = 1;  /* [Gen2] 0x13c0d0: the air state's first frame sees the squat's motion (35) */
    ac->events = 0;     /* the first frame up is the full jump speed: no gravity, no booster yet */
}

/* 0x13c0d0 */
static void st_air(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in, int dir)
{
    /* [Gen2] 2026-12-17: the air motion's choice (0x13c0d0) keeps the jump's
     * rise (motion 36) only while no direction or turn is held, and, without
     * the booster, only while still going up (y points down). */
    if (dir != ACR_GEN2_DIR_NONE || in->turn) ac->jump_rise = 0;
    else if (!(in->boost && !ac->charging) && ac->vy > 0.0f) ac->jump_rise = 0;
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    if (dir != ACR_GEN2_DIR_NONE) move(ac, s, dir, s->flymv_accel, s->flymv_maxspd);
    else brake(ac, MUL(s->flymv_accel, 0.25f));
}

/* 0x13d2e8 */
static void st_land(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g,
                    const acr_gen2_input *in)
{
    brake(ac, s->dash_brake);
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    if (ac->state_frame >= g->land_frames) set_state(ac, ACR_GEN2_ST_STAND);
}

/* 0x13d3a0: no control until the clip ends. */
static void st_hard_land(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g)
{
    brake(ac, s->dash_brake);
    ac->events = 0;
    if (ac->state_frame >= g->hard_land_frames) set_state(ac, ACR_GEN2_ST_STAND);
}

/* 0x13d650 */
static void st_overboost(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                         const acr_gen2_input *in, int dir)
{
    float accel = s->oboost_acc;
    if (ac->substate == 0) {
        accel = s->oboost_spd0;
        ac->substate = 1;
    }
    turn(ac, in, s->turn_accel, s->turn_maxspd);
    move(ac, s, OB_DIR[dir], accel, s->oboost_spd0);
    if (in->boost) rise(ac, s);
    else fall(ac, t->gravity, t->fall_maxspd);
}


/* ---- the laser blade (states 11-13) ----
 * Read from SLUS_200.14 (docs/research/gen2-movement.md, "The blade"). The
 * hit itself (the blade's line test on motion frames) is the battle's. */

/* The swing's motion-frame windows by leg kind (AC +0x94 -> 0x3c8b80 +
 * kind x 0x32, words +0x2a / +0x2c on the ground, +0x2e / +0x30 in the
 * air): hits from the first - 1 up to the second, then the swing winds down. */
static const uint8_t BLADE_WIN[4][4] = {
    { 10, 15, 12, 15 }, { 10, 12, 12, 14 }, { 10, 12, 12, 14 }, { 10, 14, 12, 14 } };
#define BLADE_STOP_FRAME 19     /* the lunge stops dead on motion frame 19 */
#define BLADE_END_FRAMES 121    /* the last part waits for the motion, at most this */
#define BLADE_FALLBACK_FRAMES 60

static void set_substate(acr_gen2_ac *ac, int sub)
{
    ac->substate = (uint8_t)sub;
    ac->changed = 1;
}

static int blade_motion_frames(const acr_gen2_gait *g, int motion)
{
    int i = motion == 49 ? 0 : motion == 66 ? 1 : motion == 50 ? 2 : 3;
    return g->blade_frames[i] ? g->blade_frames[i] : BLADE_FALLBACK_FRAMES;
}

/* 0x156618: turn yaw toward want by at most max. */
static void face(acr_gen2_ac *ac, float want, float max)
{
    float d = wrap_pi(SUB(want, ac->yaw));
    if (d > max) d = max;
    if (d < -max) d = -max;
    ac->yaw = wrap_pi(ADD(ac->yaw, d));
}

/* Ground swing homing (0x13cac4): face the target at the top turn speed. */
static void blade_face(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_target *tg)
{
    if (!tg) return;
    face(ac, wrap_pi(ADD(g2_atan2(SUB(tg->x, ac->x), SUB(tg->z, ac->z)), G2_PI)), s->turn_maxspd);
}

/* 0x13c708 */
static void st_blade(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_gait *g, const acr_gen2_input *in)
{
    const uint8_t *win = BLADE_WIN[s->leg_kind & 3];
    const int f = ac->motion_frame;
    switch (ac->substate) {
    case 0:
        ac->blade_motion = 49;
        ac->pending = ACR_GEN2_ST_BLADE_END;
        ac->blade_second = 0;
        /* fall through */
    case 1:
        brake(ac, s->dash_brake);
        if (ac->state_frame == s->blade_lunge_frame) {   /* the lunge: straight ahead, once */
            float sn, cs;
            g2_sincos(ac->yaw, &sn, &cs);
            ac->vx = MUL(-sn, ACR_GEN2_BLADE_SPD0);
            ac->vz = MUL(-cs, ACR_GEN2_BLADE_SPD0);
            ac->vy = 0.0f;
            set_substate(ac, 2);
            if (!ac->blade_second) ac->blade_wait = s->blade_wait;
        }
        break;
    case 2:
        if (f >= win[1]) set_substate(ac, 3);
        else if (f >= win[0] && !in->forward) brake(ac, ACR_GEN2_BLADE_BRK);   /* forward held: full speed */
        break;
    case 3:
        if (!in->forward) brake(ac, ACR_GEN2_BLADE_BRK);
        if (f < BLADE_STOP_FRAME) break;
        ac->vx = ac->vy = ac->vz = 0.0f;
        if (!ac->blade_second && ac->pending == ACR_GEN2_ST_BLADE && spend(ac, s->blade_cost)) {
            ac->blade_motion = 66;          /* pressed again during the swing: the second one */
            ac->motion_frame = -1;
            ac->blade_second = 1;
            ac->pending = 0;
            ac->state_frame = 0;
            set_substate(ac, 1);
        } else {
            ac->state_frame = 0;
            set_substate(ac, 4);
        }
        break;
    default:
        if (ac->state_frame >= BLADE_END_FRAMES || f >= blade_motion_frames(g, ac->blade_motion))
            set_state(ac, ACR_GEN2_ST_BLADE_END);
        break;
    }
    ac->events = 0;
    blade_face(ac, s, in->target);
}

/* 0x13cc30: 8 frames with no control, then the standing rules; standing
 * again by frame 40. */
static void st_blade_end(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    if (ac->state_frame < 8) ac->events = 0;
    if (ac->state_frame >= 40) set_state(ac, ACR_GEN2_ST_STAND);
    else if (s->leg_kind == ACR_GEN2_LEGS_HOVER) brake(ac, MUL(s->flymv_accel, 0.25f));
}

/* The air slash's flight (0x13cf80). With a target: aim at where it will
 * be (5 passes at the air top speed), stop short of it by both radii, and
 * fly there at up to the air top speed on each axis; climb or drop to its
 * height. Without one: the booster rises, otherwise it falls. */
static void air_blade_fly(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                          const acr_gen2_input *in)
{
    const acr_gen2_target *tg = in->target;
    if (tg) {
        const float own_y = SUB(ac->y, MUL(ACR_GEN2_AC_HEIGHT, 0.5f));
        const float mid[3] = { tg->x, SUB(tg->y, ADD(0.4f, MUL(tg->height, 0.5f))), tg->z };
        float vel[3] = { 0, 0, 0 }, pred[3], dx, dz, dy, a, sn, cs, off, top = s->flymv_maxspd;
        int i;
        if (ac->aim_prev_ok)
            for (i = 0; i < 3; i++) vel[i] = SUB(mid[i], ac->aim_prev[i]);
        for (i = 0; i < 3; i++) { ac->aim_prev[i] = mid[i]; pred[i] = mid[i]; }
        ac->aim_prev_ok = 1;
        for (i = 0; i < 5; i++) {   /* 0x159da0 */
            float ex = SUB(pred[0], ac->x), ey = SUB(pred[1], own_y), ez = SUB(pred[2], ac->z);
            float k = DIV(g2_sqrt(ADD(ADD(MUL(ex, ex), MUL(ey, ey)), MUL(ez, ez))), top);
            int j;
            for (j = 0; j < 3; j++) pred[j] = ADD(mid[j], MUL(vel[j], k));
        }
        a = g2_atan2(SUB(pred[0], ac->x), SUB(pred[2], ac->z));
        face(ac, wrap_pi(ADD(a, G2_PI)), s->turn_maxspd);
        g2_sincos(a, &sn, &cs);
        off = MUL(ADD(ACR_GEN2_AC_RADIUS, tg->radius), 1.05f);
        dx = SUB(SUB(pred[0], MUL(sn, off)), ac->x);
        dz = SUB(SUB(pred[2], MUL(cs, off)), ac->z);
        ac->vx = dx > top ? top : dx < -top ? -top : dx;
        ac->vz = dz > top ? top : dz < -top ? -top : dz;
        dy = SUB(pred[1], own_y);
        if (t->gravity < dy) fall(ac, t->gravity, t->fall_maxspd < dy ? t->fall_maxspd : dy);
        else if (dy < MUL(-s->flyup_accel, 4.0f)) rise_by(ac, MUL(s->flyup_accel, 4.0f), s->flyup_maxspd);
        else ac->vy = dy;
        return;
    }
    ac->aim_prev_ok = 0;
    if (!ac->charging && in->boost) rise(ac, s);
    else fall(ac, t->gravity, t->fall_maxspd);
    brake(ac, MUL(s->flymv_accel, 0.25f));
}

/* 0x13cc90 */
static void st_air_blade(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                         const acr_gen2_gait *g, const acr_gen2_input *in)
{
    const uint8_t *win = BLADE_WIN[s->leg_kind & 3];
    const int f = ac->motion_frame;
    switch (ac->substate) {
    case 0:
        ac->blade_motion = 50;
        ac->pending = ACR_GEN2_ST_AIR;
        ac->blade_second = 0;
        set_substate(ac, 1);
        /* fall through */
    case 1:
        if (ac->state_frame == s->blade_air_frame) {
            set_substate(ac, 2);
            if (!ac->blade_second) ac->blade_wait = s->blade_wait;
        }
        break;
    case 2:
        if (f >= win[3]) set_substate(ac, 3);
        break;
    case 3:
        if (f < BLADE_STOP_FRAME) break;
        if (!ac->blade_second && ac->pending == ACR_GEN2_ST_AIR_BLADE && spend(ac, s->blade_cost)) {
            ac->blade_motion = 67;
            ac->motion_frame = -1;
            ac->blade_second = 1;
            ac->pending = ACR_GEN2_ST_AIR;
            ac->state_frame = 0;
            set_substate(ac, 1);
        } else {
            set_substate(ac, 4);
        }
        break;
    default:
        if (f >= blade_motion_frames(g, ac->blade_motion)) set_state(ac, ACR_GEN2_ST_AIR);
        break;
    }
    ac->events = 0;
    if (ac->state == ACR_GEN2_ST_AIR_BLADE) air_blade_fly(ac, t, s, in);
}

void acr_gen2_shield_press(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    if (!s->shield_drain) return;
    if (ac->shield_up) { ac->shield_up = 0; return; }
    if (ac->charging || ac->blade_wait > 0 || ac->energy <= s->shield_drain) return;
    ac->shield_up = 1;
}

int acr_gen2_blade_ready(const acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    if (!s->has_blade || ac->charging || ac->energy <= s->blade_cost || ac->blade_wait > 0) return 0;
    switch (ac->state) {
    case ACR_GEN2_ST_CROUCH: case ACR_GEN2_ST_HARD_LAND: case ACR_GEN2_ST_BLADE_END:
    case ACR_GEN2_ST_BLADE: case ACR_GEN2_ST_AIR_BLADE:
        return 0;
    case ACR_GEN2_ST_LAND:   /* only caterpillar and four legs swing out of a landing */
        return s->leg_kind == ACR_GEN2_LEGS_CATERPILLAR || s->leg_kind == ACR_GEN2_LEGS_FOUR;
    default:
        return 1;
    }
}

/* The blade button (0x13f9d8 -> 0x13fb38, then the state's own entry):
 * looked at before the other buttons, and only while the state takes
 * buttons, so never during a swing. (A press during a swing would ask for a
 * second one, 0x13cc20 / 0x13d2d8, but the swing turns the buttons off
 * unless the build has the flag at +0x7a0 bit 19, which no AC here has.)
 * 1 = a swing started. */
static int blade_press(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in, float ground_y)
{
    int air;
    if (!acr_gen2_blade_ready(ac, s)) return 0;
    air = ac->state == ACR_GEN2_ST_AIR;
    if (ac->state == ACR_GEN2_ST_OVERBOOST)          /* 0x13dfd0: by the height over the ground */
        air = !(SUB(ground_y, ac->y) < 0.1f);
    if (!spend(ac, s->blade_cost)) return 0;
    if (air) {
        if (in->boost) rise(ac, s);                   /* 0x13c2b4 */
        set_state(ac, ACR_GEN2_ST_AIR_BLADE);
        ac->aim_prev_ok = 0;
    } else {
        set_state(ac, ACR_GEN2_ST_BLADE);
    }
    ac->motion_frame = -1;
    return 1;
}

/* ---- [Gen2] the extension (0x1423C0, run each frame before the state) ---- */

/* 0x142520: start a handler; its step and frame count from 0. */
static void ext_set(acr_gen2_ac *ac, int h)
{
    ac->ext_handler = (uint8_t)h;
    ac->ext_step = 0;
    ac->ext_count = 0;
}

/* 0x13EC60: pay a booster's energy; not while the bar is charging. */
static int ext_pay(acr_gen2_ac *ac, int32_t cost)
{
    if (ac->charging || ac->energy < cost) return 0;
    ac->energy -= cost;
    return 1;
}

static int ext_booster(const acr_gen2_stats *s)
{
    return s->ext_kind == ACR_GEN2_EXT_BACK || s->ext_kind == ACR_GEN2_EXT_DIVE;
}

/* L3: 0x142470 switches it on, 0x1424C8 off. A booster's on-hook
 * (0x142740) pays and lights it at once; its off-hook (0x1428C0) refuses,
 * so a burn always runs out. The others open their pods first; switched
 * off (0x1428E8, 0x142A80) they disarm and the handler is left as it is. */
static void ext_press(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    if (!ac->ext_on) {
        if (ext_booster(s)) {
            if (!ext_pay(ac, s->ext_cost)) return;
            ext_set(ac, ACR_GEN2_EXTH_BOOST);
        } else {
            ext_set(ac, ACR_GEN2_EXTH_UNFOLD);
        }
        ac->ext_on = 1;
    } else if (!ext_booster(s)) {
        ac->ext_armed = 0;
        ac->ext_on = 0;
    }
}

/* 0x1427B8: the first frame kicks at ext_kick, then ext_accel a frame
 * while the count is within ext_thrust, then nothing, never past ext_kick;
 * over once the count passes ext_end. Back: along the AC's back (0x140BB8,
 * direction 5); dive: down (0x140E58, y down). */
static void ext_boost(acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    float a;
    if (!ac->ext_step) {
        a = s->ext_kick;
        ac->ext_step++;
    } else {
        a = ac->ext_count <= s->ext_thrust ? s->ext_accel : 0.0f;
    }
    ac->ext_flame = 1;
    if (s->ext_kind == ACR_GEN2_EXT_BACK) move(ac, s, ACR_GEN2_DIR_BACK, a, s->ext_kick);
    else fall(ac, a, s->ext_kick);
    if (s->ext_end < ac->ext_count) ext_set(ac, ACR_GEN2_EXTH_OFF);
}

static void ext_step(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in)
{
    const int16_t st = ac->ext_step, n = ac->ext_count;
    ac->ext_flame = 0;
    if (s->ext_kind == ACR_GEN2_EXT_NONE) return;
    if (in->extension) ext_press(ac, s);
    switch (ac->ext_handler) {
    case ACR_GEN2_EXTH_UNFOLD:   /* AC2 waits for the pods' open motion; theirs are still (0x142590) */
        ext_set(ac, ACR_GEN2_EXTH_READY);
        break;
    case ACR_GEN2_EXTH_BOOST:
        ext_boost(ac, s);
        break;
    case ACR_GEN2_EXTH_OFF:
        ac->ext_on = 0;
        break;
    case ACR_GEN2_EXTH_READY:
        if (!ac->ext_step) {
            ac->ext_step++;
            ac->ext_armed = 1;
            ac->ext_side = 0;
        }
        break;
    case ACR_GEN2_EXTH_RELOAD:
        if (s->ext_reload < ac->ext_count) ext_set(ac, ACR_GEN2_EXTH_READY);
        break;
    default:
        break;
    }
    if (ac->ext_step == st && ac->ext_count == n) ac->ext_count++;
}

void acr_gen2_ext_fired(acr_gen2_ac *ac)
{
    ac->ext_armed = 0;
    ext_set(ac, ACR_GEN2_EXTH_RELOAD);
}

/* ---- events: what the held buttons do in each state (0x13fc08) ---- */

enum { EV_BOOST, EV_BOOST_ONLY, EV_DIR, EV_TURN, EV_NONE };

static int pick_event(const acr_gen2_ac *ac, const acr_gen2_input *in, int dir, int has_boost, int has_boost_only)
{
    if (has_boost && in->boost && !ac->charging) return EV_BOOST;
    if (dir != ACR_GEN2_DIR_NONE) return EV_DIR;
    if (has_boost_only && in->boost) return EV_BOOST_ONLY;
    return in->turn ? EV_TURN : EV_NONE;
}

/* The booster on the ground. Two legs: jump with no direction, boost with one
 * (0x144760). Caterpillar and four legs: jump if they can, else lift off
 * (0x143bb0). Hover: boost with a direction, else lift off (0x144f20). */
static void ev_ground_boost(acr_gen2_ac *ac, const acr_gen2_stats *s, int dir)
{
    switch (s->leg_kind) {
    case ACR_GEN2_LEGS_TWO:
        if (try_crouch(ac, s, dir)) return;
        if (dir != ACR_GEN2_DIR_NONE) {
            ac->move_dir = (uint8_t)dir;
            set_state(ac, ACR_GEN2_ST_DASH);
        }
        return;
    case ACR_GEN2_LEGS_HOVER:
        if (dir != ACR_GEN2_DIR_NONE) {
            ac->move_dir = (uint8_t)dir;
            set_state(ac, ACR_GEN2_ST_DASH);
        } else {
            lift_off(ac, s);
        }
        return;
    default:
        if (!try_crouch(ac, s, dir)) lift_off(ac, s);
        return;
    }
}

static void events(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                   const acr_gen2_input *in, int dir)
{
    int two = s->leg_kind == ACR_GEN2_LEGS_TWO, hover = s->leg_kind == ACR_GEN2_LEGS_HOVER;
    int walk_to = two ? ACR_GEN2_ST_WALK_START : ACR_GEN2_ST_WALK;
    int ev;
    switch (ac->state) {
    case ACR_GEN2_ST_STAND:
        ev = pick_event(ac, in, dir, 1, !hover);
        if (ev == EV_BOOST) ev_ground_boost(ac, s, dir);
        else if (ev == EV_BOOST_ONLY) try_crouch(ac, s, dir);   /* run dry: a plain jump still works */
        else if (ev == EV_DIR) set_state(ac, walk_to);
        else if (ev == EV_TURN) set_state(ac, ACR_GEN2_ST_TURN);
        break;
    case ACR_GEN2_ST_WALK_START:
        ev = pick_event(ac, in, dir, 1, 0);
        if (ev == EV_BOOST) {
            if (two) ac->pending = ACR_GEN2_ST_DASH;            /* 0x144730: boost when the steps end */
            else ev_ground_boost(ac, s, dir);
        } else if (ev == EV_TURN) set_state(ac, ACR_GEN2_ST_TURN);
        else if (ev == EV_NONE) set_state(ac, ac->pending ? ac->pending : ACR_GEN2_ST_STAND);
        break;
    case ACR_GEN2_ST_WALK:
        ev = pick_event(ac, in, dir, 1, 0);
        if (ev == EV_BOOST) {
            if (two) set_state(ac, ACR_GEN2_ST_DASH);           /* 0x13db68 */
            else ev_ground_boost(ac, s, dir);
        } else if (ev == EV_TURN || ev == EV_NONE) set_state(ac, ACR_GEN2_ST_STAND);
        break;
    case ACR_GEN2_ST_TURN:
        ev = pick_event(ac, in, dir, hover, 0);                 /* two legs: the booster waits for the turn to end */
        if (ev == EV_BOOST) ev_ground_boost(ac, s, dir);
        else if (ev == EV_DIR) set_state(ac, walk_to);
        else if (ev == EV_NONE) set_state(ac, ACR_GEN2_ST_STAND);
        break;
    case ACR_GEN2_ST_DASH:
        ev = pick_event(ac, in, dir, 1, 0);
        if (ev != EV_BOOST) {
            ac->pending = ACR_GEN2_ST_BRAKE;                    /* 0x13bc80: let go */
        } else if (ac->pending == ACR_GEN2_ST_BRAKE) {          /* 0x13bc90: pressed again: hop into the air */
            ac->vy = hover ? -s->flyup_accel : -t->dashjumpspd;
            set_state(ac, ACR_GEN2_ST_AIR);
        }
        break;
    case ACR_GEN2_ST_BRAKE:
        if (hover && pick_event(ac, in, dir, 1, 0) == EV_BOOST) ev_ground_boost(ac, s, dir);
        break;
    case ACR_GEN2_ST_AIR:
        /* The booster lifts; without it (or run dry) gravity pulls. Never both. */
        if (pick_event(ac, in, dir, 1, 0) == EV_BOOST) rise(ac, s);
        else fall(ac, t->gravity, t->fall_maxspd);
        break;
    case ACR_GEN2_ST_BLADE_END:      /* 0x3c8020 state 12: the standing rules */
        ev = pick_event(ac, in, dir, 1, !hover);
        if (ev == EV_BOOST) ev_ground_boost(ac, s, dir);
        else if (ev == EV_BOOST_ONLY) try_crouch(ac, s, dir);
        else if (ev == EV_DIR) set_state(ac, walk_to);
        break;
    case ACR_GEN2_ST_LAND:
        ev = pick_event(ac, in, dir, !two, !two && !hover);
        if (ev == EV_BOOST) ev_ground_boost(ac, s, dir);
        else if (ev == EV_BOOST_ONLY) try_crouch(ac, s, dir);
        else if (ev == EV_DIR) set_state(ac, ACR_GEN2_ST_WALK); /* 0x13d998: straight into the walk loop */
        break;
    default:
        break;
    }
}

/* ---- energy (0x139c50) ---- */

static int32_t half(int32_t v) { return (int32_t)MUL((float)v, 0.5f); }

static int32_t drain_now(const acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in)
{
    if (ac->state == ACR_GEN2_ST_OVERBOOST)
        return in->boost ? (int32_t)ADD((float)s->oboost_sub, MUL((float)s->boost_sub, 0.5f)) : s->oboost_sub;
    if (!in->boost) return 0;
    if (ac->state == ACR_GEN2_ST_AIR) return s->boost_sub;
    if (ac->state == ACR_GEN2_ST_DASH) return half(s->boost_sub);   /* the ground boost costs half */
    return 0;
}

static int32_t refill_now(const acr_gen2_ac *ac, const acr_gen2_stats *s)
{
    int moving;
    if (ac->state == ACR_GEN2_ST_STAND) return s->boost_add;
    if (s->leg_kind == ACR_GEN2_LEGS_TWO)
        return (ac->state == ACR_GEN2_ST_WALK || ac->state == ACR_GEN2_ST_DASH) ? s->move_boost_add : s->boost_add;
    if (ac->state != ACR_GEN2_ST_DASH) return s->boost_add;    /* gliding refills as standing does */
    moving = fabsf(ac->vx) >= G2_EPS || fabsf(ac->vz) >= G2_EPS;
    return moving ? s->move_boost_add : s->boost_add;
}

static void energy(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in)
{
    int32_t drain = drain_now(ac, s, in);
    int32_t refill = drain ? 0 : refill_now(ac, s);
    /* [Gen2] a raised shield: lowered while charging or a blade wait runs
     * (0x139234); otherwise its drain is added on top, the refill kept
     * (0x139C50). */
    if (ac->shield_up && (ac->charging || ac->blade_wait > 0 || !s->shield_drain)) ac->shield_up = 0;
    if (ac->shield_up) drain += s->shield_drain;
    if (ac->charging) {
        refill = half(refill);
        drain = 0;
    } else if (ac->energy < s->boost_redarea) {     /* red zone: a quarter of both */
        refill = (int32_t)MUL((float)refill, 0.25f);
        drain = (int32_t)MUL((float)drain, 0.25f);
    }
    ac->energy += refill;
    if (ac->energy >= s->boost_max) {
        ac->energy = s->boost_max;
        ac->charging = 0;
    }
    if (!spend(ac, drain) && !ac->charging) {
        ac->charging = 1;
        ac->energy = 0;
    }
}

/* ---- overboost switch (task 0x141b20, phases 0x141d68 / 0x141df8 / 0x1421d8 / 0x1421e8) ---- */

/* 0x13df30: out of the overboost, on the ground (within 0.001) into the
 * slide, else into the air; then the core closes. */
static void end_overboost(acr_gen2_ac *ac, float ground_y)
{
    if (ac->state == ACR_GEN2_ST_OVERBOOST)
        set_state(ac, ground_y < ADD(ac->y, 0.001f) ? ACR_GEN2_ST_BRAKE : ACR_GEN2_ST_AIR);
    ac->ob_charge = 0;
    ac->ob_close = ACR_GEN2_OB_CLOSE_FRAMES;
}

static void overboost_switch(acr_gen2_ac *ac, const acr_gen2_stats *s, const acr_gen2_input *in, float ground_y)
{
    if (ac->ob_close > 0) {          /* phase 4: the core closing; the button does nothing */
        ac->ob_close--;
        return;
    }
    if (ac->state == ACR_GEN2_ST_OVERBOOST) {   /* phase 3: a press puts it out */
        if (in->overboost) end_overboost(ac, ground_y);
        return;
    }
    if (!ac->ob_charge) {            /* phase 0: only a press starts one (charging or not) */
        if (!in->overboost) return;
        ac->ob_charge = 1;
        return;
    }
    if (++ac->ob_charge <= ACR_GEN2_OB_OPEN_FRAMES + 1) return;   /* phase 1: the core opening */
    /* phase 2: called off when charging or short of the ignition cost */
    if (ac->charging || ac->energy < s->oboost_1stsub) {
        end_overboost(ac, ground_y);
        return;
    }
    if (ac->ob_charge >= ACR_GEN2_OB_IGNITE_FRAMES) {
        ac->ob_charge = 0;
        spend(ac, s->oboost_1stsub);
        set_state(ac, ACR_GEN2_ST_OVERBOOST);
    }
}

/* ---- touching down (0x13f494) ---- */

static void touch_down(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s)
{
    if (s->leg_kind == ACR_GEN2_LEGS_HOVER) {
        set_state(ac, ACR_GEN2_ST_STAND);
    } else if (s->leg_kind != ACR_GEN2_LEGS_CATERPILLAR && t->land_dmgspd < ac->vy) {
        ac->vx = MUL(ac->vx, 0.3f);         /* 0x13da80 */
        ac->vz = MUL(ac->vz, 0.3f);
        set_state(ac, ACR_GEN2_ST_HARD_LAND);
    } else {
        if (DIV(t->fall_maxspd, 3.0f) < ac->vy) {   /* 0x13d9a8 */
            ac->vx = MUL(ac->vx, 0.7f);
            ac->vz = MUL(ac->vz, 0.7f);
        }
        set_state(ac, ACR_GEN2_ST_LAND);
    }
}

void acr_gen2_move_step(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                        const acr_gen2_gait *g, const acr_gen2_input *in, float ground_y)
{
    int dir = acr_gen2_dir(in);
    int two = s->leg_kind == ACR_GEN2_LEGS_TWO;
    float px = ac->x, pz = ac->z, moved, speed;

    ac->held_dir = (uint8_t)dir;
    ac->held_turn = (int8_t)(in->turn > 0 ? 1 : in->turn < 0 ? -1 : 0);
    ac->held_boost = (uint8_t)(in->boost && !ac->charging);
    overboost_switch(ac, s, in, ground_y);
    if (ac->blade_wait > 0) ac->blade_wait--;      /* 0x138b8c, before the frame */
    ext_step(ac, s, in);                           /* [Gen2] 0x1423C0, before the state (0x139098) */

    /* The state's own frame, then what the buttons ask of it (0x13f8d8). */
    ac->events = 1;
    ac->changed = 0;
    ac->motion_frame++;
    switch (ac->state) {
    case ACR_GEN2_ST_STAND:      st_stand(ac, s); break;
    case ACR_GEN2_ST_WALK_START: if (two) st_walk_start(ac, s, g, dir); else st_glide(ac, s, in, dir); break;
    case ACR_GEN2_ST_WALK:       if (two) st_walk(ac, s, g, in, dir); else st_glide(ac, s, in, dir); break;
    case ACR_GEN2_ST_TURN:       st_turn(ac, s, in); break;
    case ACR_GEN2_ST_DASH:       st_dash(ac, t, s, in, dir); break;
    case ACR_GEN2_ST_BRAKE:      st_brake(ac, s, in); break;
    case ACR_GEN2_ST_CROUCH:     st_crouch(ac, s, g, in); break;
    case ACR_GEN2_ST_AIR:        st_air(ac, s, in, dir); break;
    case ACR_GEN2_ST_LAND:       st_land(ac, s, g, in); break;
    case ACR_GEN2_ST_HARD_LAND:  st_hard_land(ac, s, g); break;
    case ACR_GEN2_ST_OVERBOOST:  st_overboost(ac, t, s, in, dir); break;
    case ACR_GEN2_ST_BLADE:      st_blade(ac, s, g, in); break;
    case ACR_GEN2_ST_BLADE_END:  st_blade_end(ac, s); break;
    case ACR_GEN2_ST_AIR_BLADE:  st_air_blade(ac, t, s, g, in); break;
    default:                     set_state(ac, ACR_GEN2_ST_STAND); break;
    }
    if (ac->events && in->blade && s->shield_drain) acr_gen2_shield_press(ac, s);   /* [Gen2] a shield's arm */
    if (ac->events && !(in->blade && blade_press(ac, s, in, ground_y))) events(ac, t, s, in, dir);
    if (!ac->changed) ac->state_frame++;

    /* Move, and meet the ground. */
    ac->x = ADD(ac->x, ac->vx);
    ac->y = ADD(ac->y, ac->vy);
    ac->z = ADD(ac->z, ac->vz);
    if (ac->y >= ground_y) {
        ac->y = ground_y;
        if (ac->state == ACR_GEN2_ST_AIR && ac->vy >= 0.0f) touch_down(ac, t, s);
        if (ac->vy > 0.0f) ac->vy = 0.0f;
    } else if (ac->state != ACR_GEN2_ST_AIR && ac->state != ACR_GEN2_ST_OVERBOOST
               && ac->state != ACR_GEN2_ST_CROUCH && ac->state != ACR_GEN2_ST_AIR_BLADE
               && ac->state != ACR_GEN2_ST_BLADE && ac->y < SUB(ground_y, G2_EPS)) {
        set_state(ac, ACR_GEN2_ST_AIR);     /* the ground fell away */
    }

    /* Gravity for every state that does not handle its own (0x1391b0). */
    if (ac->state != ACR_GEN2_ST_AIR && ac->state != ACR_GEN2_ST_OVERBOOST && ac->state != ACR_GEN2_ST_CROUCH
        && ac->state != ACR_GEN2_ST_AIR_BLADE)
        fall(ac, t->gravity, t->fall_maxspd);

    energy(ac, s, in);
    if (ac->state == ACR_GEN2_ST_OVERBOOST && ac->charging) end_overboost(ac, ground_y);

    /* The HUD's speed: the smaller of distance covered and ground speed, eased in (0x138f08). */
    moved = g2_len(SUB(ac->x, px), SUB(ac->z, pz));
    speed = g2_len(ac->vx, ac->vz);
    if (moved < speed) speed = moved;
    ac->speed_shown = ADD(ac->speed_shown, MUL(SUB(speed, ac->speed_shown), 0.1f));
}
