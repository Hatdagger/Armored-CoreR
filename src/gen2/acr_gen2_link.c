/* Gen 2 in a Gen 1 fight: see acr_gen2_link.h. */
#include "acr_gen2_link.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Compile test vector "heavy two legs, test AC parts" (tests/gen2_compile_vectors.h). */
const acr_gen2_build acr_gen2_test_build = {
    {1, 114, 350}, {1, 1016, 1083}, {1, 1400, 1510}, {1, 3428, 2414}, {1, 204, 27}, {1, 16, 24},
    {1, 348, 0}, {1, 153, 201}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {1, 405, 6}, {0, 0, 0},
    0, 88, 7630, 162, 140, 906, 0, 0, 10, 109, 10,   /* legs */
    2460, 20000, 3600,  9800, 4350,  9947, 34000, 4500,  0x0000, 0,
    0, 6, 6, 0, 0,  /* no blade; ZAN-414/SLA's swing timing (arms w15, w18) */
    0, 255, 0, 255  /* no shield; for AC2's AI: no left-arm part, hands, no extension */
    , 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0   /* [Gen2] no extension record */
};

/* B 453 by the walk table (gen2-movement.md): loops of 30 units in 64 frames,
 * back 15 in 76; start clip 1.5 units in 20; the group's longest squat and
 * landing. The game reads all of these from the clips: gen2_ac.c overrides
 * them from the imported ac.glb when it has one. */
const acr_gen2_gait acr_gen2_test_gait = {
    { 30.0f / 64, 30.0f / 64, 30.0f / 64, 30.0f / 64, 30.0f / 64, 15.0f / 76, 15.0f / 76, 15.0f / 76 },
    { 1.5f, 1.5f, 1.5f, 1.5f, 1.5f, 1.0f, 1.0f, 1.0f },
    { 20, 20, 20, 20, 20, 20, 20, 20 },
    28, 24, 52,
    { 0, 0, 0, 0 }   /* blade motions: not to hand */
};

#define TWO_PI 6.2831853f

void acr_gen2_link_init(acr_gen2_link *l, const acr_gen2_tuning *t, const acr_gen2_build *b,
                        const acr_gen2_gait *g)
{
    memset(l, 0, sizeof *l);
    l->tuning = t;
    l->gait = *g;
    acr_gen2_compile(t, b, &l->stats);
    acr_gen2_move_init(&l->ac, &l->stats);
    l->pilot_kind = b->pilot_kind;
    l->ai_left_kind = b->ai_left_kind;
    l->ai_arms_type = b->ai_arms_type;
    l->ai_ext_kind = b->ai_ext_kind;
}

static uint16_t yaw_to_gen1(float yaw)
{
    int32_t u = (int32_t)lroundf(yaw * (4096.0f / TWO_PI));
    return (uint16_t)(u & 4095);
}

static float yaw_from_gen1(uint16_t yaw)
{
    float r = (float)(yaw & 4095) * (TWO_PI / 4096.0f);
    return r > 3.14159265f ? r - TWO_PI : r;
}

void acr_gen2_link_sync(acr_gen2_link *l, const acr_gen1_ac *g1)
{
    int32_t energy = l->ac.energy;
    uint8_t charging = l->ac.charging;
    uint16_t ext_ammo = l->ac.ext_ammo;
    const int keep = l->synced;
    acr_gen2_move_init(&l->ac, &l->stats);
    if (keep) { l->ac.energy = energy; l->ac.charging = charging; l->ac.ext_ammo = ext_ammo; }   /* a teleport, not a new AC */
    l->ac.x = -(float)g1->x / ACR_GEN2_SIM_PER_UNIT;
    l->ac.y = (float)g1->y / ACR_GEN2_SIM_PER_UNIT;
    l->ac.z = -(float)g1->z / ACR_GEN2_SIM_PER_UNIT;
    l->ac.yaw = yaw_from_gen1(g1->yaw);
    l->last_x = g1->x; l->last_y = g1->y; l->last_z = g1->z;
    l->frame_acc = 0;
    l->frames = 0;
    l->synced = 1;
}

acr_gen2_input acr_gen2_link_input(const acr_gen1_input *in, int overboost)
{
    acr_gen2_input o;
    memset(&o, 0, sizeof o);
    o.forward = in->move > 0;
    o.back = in->move < 0;
    o.right = in->strafe > 0;
    o.left = in->strafe < 0;
    o.turn = (int8_t)(in->turn > 0 ? 1 : in->turn < 0 ? -1 : 0);   /* both: + = right */
    if (o.turn && !in->modern && in->stick_rx) {   /* right stick / mouse aim: how far, as Gen 1's Dual Analog */
        const int r = in->stick_rx < 0 ? -in->stick_rx : in->stick_rx;
        o.turn_amount = (uint8_t)(r > 127 ? 127 : r);
    }
    o.boost = (uint8_t)(in->boost || in->cruise);
    o.overboost = (uint8_t)(overboost != 0);
    return o;
}

/* World units (Gen 1) of an AC2 position. */
static void to_world(const acr_gen2_ac *a, int32_t w[3])
{
    w[0] = (int32_t)lroundf(-a->x * ACR_GEN2_WORLD_PER_UNIT);
    w[1] = (int32_t)lroundf(a->y * ACR_GEN2_WORLD_PER_UNIT);
    w[2] = (int32_t)lroundf(-a->z * ACR_GEN2_WORLD_PER_UNIT);
}

static int in_air(const acr_gen2_ac *a)
{
    return a->state == ACR_GEN2_ST_AIR || a->state == ACR_GEN2_ST_OVERBOOST || a->state == ACR_GEN2_ST_CROUCH ||
           a->state == ACR_GEN2_ST_AIR_BLADE;
}

/* The floor under the body, in AC2 units; also lets a two-step drop be
 * walked down rather than fallen off (Gen 1's ACR_GEN1_STEP_DOWN). */
static float ground_under(acr_gen2_link *l, const acr_gen1_stage *stage)
{
    int32_t w[3], fy;
    if (!stage) return 0.0f;
    to_world(&l->ac, w);
    if (stage->areas ? !acr_gen1_stage_floor_probe(stage, w, ACR_GEN1_STAGE_PROBE_HALF, ACR_GEN1_STAGE_BOX_HEIGHT,
                                                   ACR_GEN1_STAGE_AC_MASK, &fy)
                     : !acr_gen1_stage_floor(stage, w[0], w[2], w[1] - ACR_GEN1_STEP_UP, &fy))
        return 1.0e6f;     /* nothing below: keep falling (out of the area rules take over) */
    if (!in_air(&l->ac) && fy > w[1] && fy - w[1] <= ACR_GEN1_STEP_DOWN)
        l->ac.y = (float)fy / ACR_GEN2_WORLD_PER_UNIT;
    return (float)fy / ACR_GEN2_WORLD_PER_UNIT;
}

/* After an AC2 frame moved the body from `from` (world units): walls and
 * ceilings by the Gen 1 stage move. Sideways the box rides ACR_GEN1_STEP_UP
 * above the feet, so a ledge lower than that is climbed (the AC2 step puts
 * the feet on it next frame); up, only while rising. */
static void collide(acr_gen2_link *l, const int32_t from[3], const acr_gen1_stage *stage, int32_t arena_half)
{
    int32_t to[3];
    to_world(&l->ac, to);
    if (stage && !stage->areas) {
        /* Only the drawn stage's polygons (no game collision): Gen 1's stand-in push. */
        int32_t x = to[0], z = to[2];
        if (acr_gen1_stage_push(stage, &x, &z, to[1], ACR_GEN1_STAGE_BOX_HEIGHT, 75, ACR_GEN1_STEP_UP)) {
            if ((int64_t)(x - from[0]) * (to[0] - from[0]) <= 0) l->ac.vx = 0.0f;
            if ((int64_t)(z - from[2]) * (to[2] - from[2]) <= 0) l->ac.vz = 0.0f;
            l->ac.x = -(float)x / ACR_GEN2_WORLD_PER_UNIT;
            l->ac.z = -(float)z / ACR_GEN2_WORLD_PER_UNIT;
        }
    } else if (stage) {
        int32_t pos[3] = { from[0], from[1] - ACR_GEN1_STEP_UP, from[2] };
        int32_t step[3] = { to[0] - from[0], 0, to[2] - from[2] };
        if ((step[0] || step[2]) &&
            acr_gen1_stage_move(stage, pos, step, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT - ACR_GEN1_STEP_UP,
                                ACR_GEN1_STAGE_AC_MASK)) {
            const int32_t want_x = to[0] - from[0], want_z = to[2] - from[2];
            l->ac.x = -(float)(from[0] + step[0]) / ACR_GEN2_WORLD_PER_UNIT;
            l->ac.z = -(float)(from[2] + step[2]) / ACR_GEN2_WORLD_PER_UNIT;
            /* slide along: keep the velocity's part the wall let through */
            if ((int64_t)step[0] * want_x <= 0) l->ac.vx = 0.0f;
            if ((int64_t)step[2] * want_z <= 0) l->ac.vz = 0.0f;
        }
        if (to[1] < from[1]) {
            int32_t p2[3] = { -(int32_t)lroundf(l->ac.x * ACR_GEN2_WORLD_PER_UNIT), from[1], -(int32_t)lroundf(l->ac.z * ACR_GEN2_WORLD_PER_UNIT) };
            int32_t up[3] = { 0, to[1] - from[1], 0 };
            if (acr_gen1_stage_move(stage, p2, up, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT,
                                    ACR_GEN1_STAGE_AC_MASK)) {
                l->ac.y = (float)(from[1] + up[1]) / ACR_GEN2_WORLD_PER_UNIT;
                if (l->ac.vy < 0.0f) l->ac.vy = 0.0f;   /* head on the ceiling */
            }
        }
    } else {
        const float lim = (float)arena_half / ACR_GEN2_WORLD_PER_UNIT;
        if (l->ac.x > lim) { l->ac.x = lim; l->ac.vx = 0.0f; }
        if (l->ac.x < -lim) { l->ac.x = -lim; l->ac.vx = 0.0f; }
        if (l->ac.z > lim) { l->ac.z = lim; l->ac.vz = 0.0f; }
        if (l->ac.z < -lim) { l->ac.z = -lim; l->ac.vz = 0.0f; }
    }
}

/* The body is off the ground (Gen 1's air state): the air states, or an
 * overboost more than 0.1 over the floor. The jump squat is on the ground. */
static int off_ground(const acr_gen2_link *l)
{
    const acr_gen2_ac *a = &l->ac;
    if (a->state == ACR_GEN2_ST_AIR || a->state == ACR_GEN2_ST_AIR_BLADE) return 1;
    return a->state == ACR_GEN2_ST_OVERBOOST && a->y < l->ground_y - 0.1f;
}

static int swinging(const acr_gen2_ac *a)
{
    return a->state == ACR_GEN2_ST_BLADE || a->state == ACR_GEN2_ST_BLADE_END || a->state == ACR_GEN2_ST_AIR_BLADE;
}

/* A swing's movement is the AC2 body's own: it stops at the target's body
 * (its radius and AC2's 7 m) instead of passing through it. A stand-in for
 * AC2's own body collision (0x13ee38, not read). */
static void stop_at_target(acr_gen2_link *l, const acr_gen2_target *t)
{
    acr_gen2_ac *a = &l->ac;
    const float dx = a->x - t->x, dz = a->z - t->z, d = sqrtf(dx * dx + dz * dz);
    const float rr = ACR_GEN2_AC_RADIUS + t->radius;
    if (d >= rr || d <= 0.0f) return;
    if (a->y < t->y - t->height || t->y < a->y - ACR_GEN2_AC_HEIGHT) return;   /* over or under it */
    a->x = t->x + dx * rr / d;
    a->z = t->z + dz * rr / d;
    if (a->vx * dx + a->vz * dz < 0.0f) { a->vx = 0.0f; a->vz = 0.0f; }
}

void acr_gen2_link_step(acr_gen2_link *l, acr_gen1_ac *g1, const acr_gen2_input *in, int step_rate,
                        const acr_gen1_stage *stage, int32_t arena_half)
{
    const int32_t one_m = (int32_t)ACR_GEN2_SIM_PER_UNIT;
    if (step_rate <= 0) step_rate = 60;
    /* During a swing the Gen 1 battle's own lunge shifts the Gen 1 AC: the
     * AC2 body's movement wins, so that is not a teleport. */
    if (!l->synced || (!swinging(&l->ac) &&
                       (labs((long)(g1->x - l->last_x)) > one_m || labs((long)(g1->y - l->last_y)) > one_m ||
                        labs((long)(g1->z - l->last_z)) > one_m)))
        acr_gen2_link_sync(l, g1);

    /* 60 AC2 frames a second whatever the Gen 1 step rate. */
    if (in->overboost) l->ob_pending = 1;
    if (in->blade) l->blade_pending = 1;
    if (in->extension) l->ext_pending = 1;   /* [Gen2] L3: a press too */
    l->frame_acc += 60;
    l->step_frames = 0;
    while (l->frame_acc >= step_rate) {
        int32_t from[3];
        acr_gen2_input i = *in;
        float gy;
        l->frame_acc -= step_rate;
        /* The overboost button is a press: only the first frame of it. */
        i.overboost = l->ob_pending;     /* a press: one frame */
        l->ob_pending = 0;
        i.blade = l->blade_pending;      /* the blade button too */
        l->blade_pending = 0;
        i.extension = l->ext_pending;    /* [Gen2] and the extension's */
        l->ext_pending = 0;
        gy = ground_under(l, stage);
        l->ground_y = gy;
        to_world(&l->ac, from);
        acr_gen2_move_step(&l->ac, l->tuning, &l->stats, &l->gait, &i, gy);
        collide(l, from, stage, arena_half);
        if (i.target && swinging(&l->ac)) stop_at_target(l, i.target);
        l->frames++;
        l->step_frames++;
    }

    /* Into the Gen 1 AC: this step's position, nothing for its own rules to add. */
    g1->x = g1->px = g1->sx = (int32_t)lroundf(-l->ac.x * ACR_GEN2_SIM_PER_UNIT);
    g1->y = g1->py = g1->sy = (int32_t)lroundf(l->ac.y * ACR_GEN2_SIM_PER_UNIT);
    g1->z = g1->pz = g1->sz = (int32_t)lroundf(-l->ac.z * ACR_GEN2_SIM_PER_UNIT);
    g1->yaw = g1->pyaw = g1->syaw = yaw_to_gen1(l->ac.yaw);
    g1->vx = g1->vy = g1->vz = 0;
    g1->turn_rate = 0;
    /* Gen 1's own rules see the body off the ground as in the air: on the
     * ground they put the AC back on the floor (a step down), and a body
     * pulled down over 1 m is synced afresh, so a jump or a rise near the
     * floor was undone every step (owner's test, 2026-12-14). */
    if (off_ground(l)) g1->state = ACR_GEN1_AIR;
    else if (g1->state == ACR_GEN1_AIR || g1->state == ACR_GEN1_LANDING) g1->state = ACR_GEN1_GROUND;
    l->last_x = g1->x; l->last_y = g1->y; l->last_z = g1->z;
}

void acr_gen2_link_look(acr_gen2_link *l, acr_gen1_ac *g1, int look)
{
    const int up = look == 1 || look == 2, down = look == -1 || look == 2;
    float shown;
    if (!l->look_ok) {
        l->pitch = (float)g1->pitch_fine / 256.0f * (TWO_PI / 4096.0f);
        l->pitch_speed = 0.0f;
        l->look_hold = 0;
        l->look_ok = 1;
    }
    for (int k = 0; k < l->step_frames; ++k) {
        const int prev_up = l->look_prev == 1 || l->look_prev == 2, prev_down = l->look_prev == -1 || l->look_prev == 2;
        if ((up && !prev_up) || (down && !prev_down)) l->look_hold = 0;   /* a fresh press: free again */
        if (l->look_hold > 0) {
            l->look_hold--;
        } else if (up && down) {
            l->pitch_from = l->pitch;
            l->pitch = 0.0f;
            l->pitch_speed = 0.0f;
            l->look_hold = ACR_GEN2_LOOK_HOLD;
        } else {
            if (up) {
                l->pitch_speed += ACR_GEN2_LOOK_ACCEL;
                if (l->pitch_speed > ACR_GEN2_LOOK_TOP) l->pitch_speed = ACR_GEN2_LOOK_TOP;
            } else if (down) {
                l->pitch_speed -= ACR_GEN2_LOOK_ACCEL;
                if (l->pitch_speed < -ACR_GEN2_LOOK_TOP) l->pitch_speed = -ACR_GEN2_LOOK_TOP;
            } else if (l->pitch_speed > 0.0f) {
                l->pitch_speed -= ACR_GEN2_LOOK_BRAKE;
                if (l->pitch_speed < 0.0f) l->pitch_speed = 0.0f;
            } else {
                l->pitch_speed += ACR_GEN2_LOOK_BRAKE;
                if (l->pitch_speed > 0.0f) l->pitch_speed = 0.0f;
            }
            l->pitch += l->pitch_speed;
            if (l->pitch > ACR_GEN2_LOOK_LIMIT) { l->pitch = ACR_GEN2_LOOK_LIMIT; l->pitch_speed = 0.0f; }
            if (l->pitch < -ACR_GEN2_LOOK_LIMIT) { l->pitch = -ACR_GEN2_LOOK_LIMIT; l->pitch_speed = 0.0f; }
        }
        l->look_prev = (int8_t)look;
    }
    if (!l->step_frames) l->look_prev = (int8_t)look;
    /* AC2 levels the tilt at once and its camera eases over the hold; here
     * the tilt itself eases (the camera and aim follow it). */
    shown = l->pitch;
    if (l->look_hold > 0 && l->pitch == 0.0f)
        shown = l->pitch_from * (float)l->look_hold / (float)ACR_GEN2_LOOK_HOLD;
    g1->pitch_fine = (int32_t)lroundf(shown * (4096.0f / TWO_PI) * 256.0f);
    g1->pitch = (int16_t)(g1->pitch_fine / 256);
}

float acr_gen2_link_kmh(const acr_gen2_link *l)
{
    return l->ac.speed_shown * ACR_GEN2_KMH_PER_SPEED;
}

int acr_gen2_link_ai_overboost(const acr_gen2_link *l, float dist_m, int forward)
{
    const acr_gen2_ac *ac = &l->ac;
    const int32_t full = l->stats.boost_max;
    if (full <= 0 || l->ob_pending || ac->ob_charge || ac->ob_close) return 0;
    if (ac->state == ACR_GEN2_ST_OVERBOOST)
        return dist_m < ACR_GEN2_AI_OB_NEAR || ac->energy < full / 4;
    return !ac->charging && forward && dist_m > ACR_GEN2_AI_OB_FAR && ac->energy >= full - full / 5;
}

int acr_gen2_link_ai_shield(const acr_gen2_link *l, float dist_m)
{
    const acr_gen2_ac *ac = &l->ac;
    const int32_t full = l->stats.boost_max;
    if (!l->stats.shield_drain || full <= 0 || l->blade_pending) return 0;
    if (ac->shield_up) return dist_m > ACR_GEN2_AI_SHIELD_FAR || ac->energy < full / 4;
    return !ac->charging && dist_m < ACR_GEN2_AI_SHIELD_NEAR && ac->energy >= full / 2;
}

int acr_gen2_link_blade_ready(const acr_gen2_link *l)
{
    return acr_gen2_blade_ready(&l->ac, &l->stats);
}

void acr_gen2_link_target(acr_gen2_target *out, const acr_gen1_ac *g1)
{
    out->x = -(float)g1->x / ACR_GEN2_SIM_PER_UNIT;
    out->y = (float)g1->y / ACR_GEN2_SIM_PER_UNIT;
    out->z = -(float)g1->z / ACR_GEN2_SIM_PER_UNIT;
    out->height = ACR_GEN2_GEN1_HEIGHT_M;
    out->radius = ACR_GEN2_GEN1_RADIUS_M;
}
