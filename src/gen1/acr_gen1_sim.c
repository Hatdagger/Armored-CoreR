#include "acr_gen1_sim.h"

#include <stddef.h>

#include "acr_gen1_sin.inc"

int32_t acr_gen1_sin(uint16_t a) {
    a &= 4095;
    if (a <= 1024) return k_quarter_sin[a];
    if (a <= 2048) return k_quarter_sin[2048 - a];
    if (a <= 3072) return -k_quarter_sin[a - 2048];
    return -k_quarter_sin[4096 - a];
}
int32_t acr_gen1_cos(uint16_t a) { return acr_gen1_sin((uint16_t)(a + 1024)); }

/* v >> n rounding down, as the console's arithmetic shift does. */
static int32_t shift_down(int32_t v, int n) {
    return v >= 0 ? v >> n : -((-v + (1 << n) - 1) >> n);
}

/* A value kept in 16 bits, as the game's velocity fields are. */
static int32_t wrap16(int32_t v) {
    v &= 0xFFFF;
    return v >= 0x8000 ? v - 0x10000 : v;
}

static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

/* a / b rounded to nearest, halves away from zero. */
static int32_t div_round(int32_t a, int32_t b) {
    return a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b);
}

/* Local (x right-ish as the tracks use it, z negative forward) to world. */
static void to_world(uint16_t yaw, int32_t lx, int32_t lz, int32_t *wx, int32_t *wz) {
    const int32_t s = acr_gen1_sin(yaw), c = acr_gen1_cos(yaw);
    const int32_t fwd = -lz, left = lx;      /* tracks: +x is to the AC's left */
    /* forward = (sin, cos), right = (cos, -sin) */
    *wx = (int32_t)(((int64_t)fwd * s - (int64_t)left * c) / 4096);
    *wz = (int32_t)(((int64_t)fwd * c + (int64_t)left * s) / 4096);
}

static void limit_length(int32_t *x, int32_t *z, uint32_t max) {
    const uint64_t len2 = (uint64_t)((int64_t)*x * *x) + (uint64_t)((int64_t)*z * *z);
    if (len2 <= (uint64_t)max * max) return;
    const uint32_t len = isqrt64(len2);
    if (len == 0) return;
    *x = (int32_t)((int64_t)*x * max / len);
    *z = (int32_t)((int64_t)*z * max / len);
}

static void slow_down(int32_t *x, int32_t *z, uint32_t by) {
    const uint64_t len2 = (uint64_t)((int64_t)*x * *x) + (uint64_t)((int64_t)*z * *z);
    const uint32_t len = isqrt64(len2);
    if (len <= by) { *x = 0; *z = 0; return; }
    *x = (int32_t)((int64_t)*x * (len - by) / len);
    *z = (int32_t)((int64_t)*z * (len - by) / len);
}

/* Stick direction in world space, length 4096 (diagonals normalised). */
static int stick_dir(uint16_t yaw, acr_gen1_input in, int32_t *dx, int32_t *dz) {
    if (!in.move && !in.strafe) return 0;
    int32_t lz = -in.move * 4096, lx = -in.strafe * 4096;   /* -x = right */
    if (in.move && in.strafe) { lz = lz * 2896 / 4096; lx = lx * 2896 / 4096; }
    to_world(yaw, lx, lz, dx, dz);
    return 1;
}

/* --- Dual Analog (ACR_DUAL_* in the header) --- */

static int dual(acr_gen1_input in) {
    return !in.modern && (in.stick_lx || in.stick_ly || in.stick_rx || in.stick_ry);
}

static int stick_length(int a, int b) {
    const uint32_t len = isqrt64((uint64_t)((int64_t)a * a + (int64_t)b * b));
    return len > 127 ? 127 : (int)len;
}

/* The walk's speed this tick, of 127. Full for the original pad, with no
 * direction held (the step under way ends as in AC1), or on a full push. */
static int dual_walk_speed(acr_gen1_input in) {
    if (!dual(in) || (!in.move && !in.strafe)) return 127;
    const int len = stick_length(in.stick_lx, in.stick_ly);
    if (!len) return 127;                       /* the d-pad on a Dual Analog pad */
    if (len >= ACR_DUAL_MOVE_FULL) return 127;   /* a full push, diagonals included */
    const int lo = 127 * ACR_DUAL_MOVE_MIN_PCT / 100;
    return len < lo ? lo : len;
}

/* The turn speed's cap: the legs' own, times (right x / 127)^1.5. */
static int32_t dual_turn_cap(int32_t tm, acr_gen1_input in) {
    if (!dual(in) || !in.stick_rx) return tm;
    const int64_t r = in.stick_rx < 0 ? -in.stick_rx : in.stick_rx;
    const int64_t num = r * isqrt64((uint64_t)r << 16);        /* r^1.5 x 256 */
    const int64_t den = 127 * (int64_t)isqrt64((uint64_t)127 << 16);
    const int32_t cap = (int32_t)(tm * num / den);
    return cap < 1 ? 1 : cap;
}

/* The tilt speed this step, in percent of AC1's (advance). */
static int dual_look_pct(acr_gen1_ac *ac, acr_gen1_input in, int64_t rn, int64_t rd) {
    if (!dual(in) || !in.stick_ry || in.look == 2 || !in.look) { ac->look_hold = 0; return 100; }
    const int d = in.stick_ry < 0 ? -in.stick_ry : in.stick_ry;
    const int edge = 127 * ACR_DUAL_LOOK_EDGE_PCT / 100;
    if (d < edge) { ac->look_hold = 0; return ACR_DUAL_LOOK_PROP_PCT * d / edge; }
    const int32_t full = ACR_DUAL_LOOK_EDGE_TICKS * 256;
    int32_t h = ac->look_hold + (int32_t)(256 * rn / rd);
    if (h > full) h = full;
    ac->look_hold = (uint16_t)h;
    return ACR_DUAL_LOOK_PROP_PCT + (100 - ACR_DUAL_LOOK_PROP_PCT) * h / full;
}

static void set_anim(acr_gen1_ac *ac, uint8_t anim) {
    ac->anim = anim;
    ac->anim_frame = 0;
    ac->span_left = 0;
    ac->walk_done_x = ac->walk_done_z = 0;
}

static int walking(const acr_gen1_ac *ac) {
    return ac->anim != ACR_GEN1_ANIM_IDLE && ac->anim != ACR_GEN1_ANIM_JUMP;
}

float acr_gen1_tick_fraction(const acr_gen1_ac *ac) {
    if (!ac->show_den || ac->show_num >= ac->show_den) return 1.0f;
    return (float)ac->show_num / (float)ac->show_den;
}

static int walk_loop_anim(uint8_t a) {
    return a == ACR_GEN1_ANIM_WALK || a == ACR_GEN1_ANIM_FWD_L || a == ACR_GEN1_ANIM_FWD_R ||
           a == ACR_GEN1_ANIM_STRAFE_L || a == ACR_GEN1_ANIM_STRAFE_R || a == ACR_GEN1_ANIM_BACK ||
           a == ACR_GEN1_ANIM_BACK_L || a == ACR_GEN1_ANIM_BACK_R;
}

/* The start animations that hand over to each other at the same frame:
 * the three forward ones, and the three backward ones. */
static int start_family(uint8_t a) {
    if (a == ACR_GEN1_ANIM_WALK_START || a == ACR_GEN1_ANIM_FWD_L_START || a == ACR_GEN1_ANIM_FWD_R_START) return 1;
    if (a == ACR_GEN1_ANIM_BACK_START || a == ACR_GEN1_ANIM_BACK_L_START || a == ACR_GEN1_ANIM_BACK_R_START) return 2;
    return 0;
}

/* Walking, strafing, walking back: the legs' animation moves the AC, one
 * animation frame a tick (walk_step). The pad is read when a step ends (a
 * root-motion span; the game's state picker 0x8008389C runs then, at the
 * end of the tick, and so does walk_pick), so a step under way is always
 * finished: letting go stops the walk at the step's end, a new direction
 * starts there too, and from a stand the first step begins the tick after
 * the press. Changing direction (picker tables 0x80051578 ...; all eight
 * checked in the emulated game):
 * - from any walking loop: straight into the new direction's loop at the
 *   same frame, so the gait carries on (0x80054B30 keeps the frame);
 * - between the forward starts (forward, forward-left, forward-right),
 *   and between the backward ones: the new start at the same frame;
 * - otherwise the new direction's start from its first frame. */
/* Standing still is a step too: two ticks that move nothing (stand handler
 * 0x8007DD60 with AC +0x70 = 2), so a standing AC answers the pad every
 * other tick. */
static void idle_span(acr_gen1_ac *ac) {
    for (int a = 0; a < 3; ++a) acr_gen1_stepper_init(&ac->step[a], ACR_GEN1_GB_TICKS, 0);
    ac->span_left = ACR_GEN1_GB_TICKS;
}

static void walk_pick(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in, int skip_start, int legged) {
    {
        /* An animation that has played its last frame is back at its first
         * (0x80054CD8). */
        const acr_gen1_root_track *cur = def->anim[ac->anim];
        int ended = 0;
        if (ac->anim != ACR_GEN1_ANIM_IDLE && cur && ac->anim_frame >= cur->length) { ac->anim_frame = 0; ended = 1; }
        uint8_t start = ACR_GEN1_ANIM_IDLE, loop = ACR_GEN1_ANIM_IDLE;
        if (in.move > 0)        { start = ACR_GEN1_ANIM_WALK_START;     loop = ACR_GEN1_ANIM_WALK; }
        else if (in.move < 0)   { start = ACR_GEN1_ANIM_BACK_START;     loop = ACR_GEN1_ANIM_BACK; }
        else if (in.strafe < 0) { start = ACR_GEN1_ANIM_STRAFE_L_START; loop = ACR_GEN1_ANIM_STRAFE_L; }
        else if (in.strafe > 0) { start = ACR_GEN1_ANIM_STRAFE_R_START; loop = ACR_GEN1_ANIM_STRAFE_R; }
        /* Diagonals: the set's own diagonal walk (the game has eight walking
         * directions); a set without it walks the straight track turned 45. */
        int diag_track = 0;
        if (in.move && in.strafe) {
            uint8_t ds, dl;
            if (in.move > 0) { ds = in.strafe < 0 ? ACR_GEN1_ANIM_FWD_L_START : ACR_GEN1_ANIM_FWD_R_START; }
            else             { ds = in.strafe < 0 ? ACR_GEN1_ANIM_BACK_L_START : ACR_GEN1_ANIM_BACK_R_START; }
            dl = (uint8_t)(ds + 1);
            if (def->anim[dl] && def->anim[dl]->count) { start = ds; loop = dl; diag_track = 1; }
        }
        if (loop == ACR_GEN1_ANIM_IDLE) {               /* no direction: stand, or turn on the spot */
            if (walking(ac)) set_anim(ac, ACR_GEN1_ANIM_IDLE);
            idle_span(ac);
            if (legged && in.turn) {
                /* Two legs: turning on the spot is a state of its own
                 * (9 / 10, picker 0x800844A4): entered here, its turn
                 * speed starts from nothing, and it checks the pad every
                 * tick. */
                const uint8_t way = in.turn < 0 ? 1 : 2;
                if (ac->turn_spot != way) { ac->turn_rate = 0; ac->turn_spot = way; }
                else ac->span_left = 1;         /* already turning: the next check is next tick */
            } else {
                ac->turn_spot = 0;
            }
            return;
        }
        /* Two legs: a walk begun from a stand or a turn on the spot starts
         * with no turn speed (0x8007AA04 clears it when the AC was not
         * already walking), so the turn builds up again. */
        if (legged && ac->anim == ACR_GEN1_ANIM_IDLE) ac->turn_rate = 0;
        ac->turn_spot = 0;
        if (ac->anim == start && ended && def->anim[loop]) {
            set_anim(ac, loop);                         /* the start has played out */
        } else if (ac->anim != start && ac->anim != loop) {
            if (walk_loop_anim(ac->anim) && def->anim[loop]) {
                ac->anim = loop;                        /* the gait carries on */
            } else if (start_family(ac->anim) && start_family(ac->anim) == start_family(start) && def->anim[start]) {
                ac->anim = start;
            } else {
                /* Out of a soft landing the game goes straight into the loop
                 * (0x80084890: animations 2, 4, 6 ...), without the start. */
                set_anim(ac, def->anim[start] && !skip_start ? start : loop);
            }
        }
        const acr_gen1_root_track *t = def->anim[ac->anim];
        if (!t || ac->anim == ACR_GEN1_ANIM_IDLE) return;
        if (ac->anim_frame >= t->length) ac->anim_frame = 0;
        int32_t d[3];
        unsigned frames;
        if (!acr_gen1_root_span_at(t, ac->anim_frame, d, &frames)) { ac->anim_frame = t->length; return; }
        /* Walking diagonally (forward or back with a strafe): the walk
         * track turned 45 degrees toward the strafe side, only for a set
         * without its own diagonal track. */
        int turn = 0;
        if (in.move && in.strafe && !diag_track) turn = (in.move > 0 ? in.strafe : -in.strafe) * 512;
        /* The span turned to the facing as the game does it (0x80054970:
         * a rotation matrix about y, the GTE's multiply with its >> 12,
         * then >> 2 from track units to world units, both rounding down;
         * so a walk toward -x or -z gains a unit on some spans). */
        const uint16_t a = (uint16_t)((ac->yaw + turn) & 4095);
        const int32_t sn = acr_gen1_sin(a), cs = acr_gen1_cos(a);
        const int32_t wx = shift_down(-cs * d[0] - sn * d[2], 12);
        const int32_t wz = shift_down(sn * d[0] - cs * d[2], 12);
        ac->walk_done_x = ac->walk_done_z = 0;     /* a new span: nothing of it moved yet */
        acr_gen1_stepper_init(&ac->step[0], (int)frames, shift_down(wx, 2));
        acr_gen1_stepper_init(&ac->step[1], (int)frames, shift_down(d[1], 2));
        acr_gen1_stepper_init(&ac->step[2], (int)frames, shift_down(wz, 2));
        ac->span_left = (uint16_t)frames;
    }
}

/* Dual Analog: moves the AC to (walk_acc / 127) of the way through the
 * coming frame of the step, from what of that frame it has moved already
 * (walk_done_x / _z). The tick that plays the frame adds the rest, so each
 * frame still covers exactly its own ground. */
static void walk_lead(acr_gen1_ac *ac, int32_t *mx, int32_t *mz) {
    if (!ac->span_left || !ac->walk_acc) return;
    acr_gen1_stepper sx = ac->step[0], sz = ac->step[2];
    const int32_t tx = acr_gen1_stepper_next(&sx) * 64 * ac->walk_acc / 127;
    const int32_t tz = acr_gen1_stepper_next(&sz) * 64 * ac->walk_acc / 127;
    *mx += tx - ac->walk_done_x;
    *mz += tz - ac->walk_done_z;
    ac->walk_done_x = tx;
    ac->walk_done_z = tz;
}

/* One tick of the step under way. Returns 1 when no step is left: this
 * one has ended, or there was none (standing, or a walk with no track).
 * Dual Analog: a frame plays each time the speed adds up to 127; on the
 * ticks in between (and with what is left over after a frame) the AC
 * already moves its share of the coming frame (walk_lead), so a part push
 * glides instead of moving a whole frame on some ticks and none on others.
 * A step that ends with some left over leads into the next step once the
 * pad has picked it (the caller runs walk_lead after walk_pick). */
static int walk_step(acr_gen1_ac *ac, int32_t *mx, int32_t *mz, int speed) {
    if (!ac->span_left) { ac->walk_acc = 0; ac->walk_done_x = ac->walk_done_z = 0; ac->walk_last = 127; return 1; }
    if (speed < 127) {
        ac->walk_last = (uint8_t)speed;
        const int acc = ac->walk_acc + speed;
        if (acc < 127) {
            ac->walk_acc = (uint8_t)acc;
            walk_lead(ac, mx, mz);
            return 0;
        }
        ac->walk_acc = (uint8_t)(acc - 127);
    } else {
        ac->walk_acc = 0;
        ac->walk_last = 127;
    }
    *mx += acr_gen1_stepper_next(&ac->step[0]) * 64 - ac->walk_done_x;
    (void)acr_gen1_stepper_next(&ac->step[1]);
    *mz += acr_gen1_stepper_next(&ac->step[2]) * 64 - ac->walk_done_z;
    ac->walk_done_x = ac->walk_done_z = 0;
    ac->anim_frame++;
    ac->span_left--;
    walk_lead(ac, mx, mz);
    return !ac->span_left;
}

/* The walk animation's place to draw, in frames: as acr_gen1_tick_fraction
 * moves the AC from the previous tick to the latest, the pose moves through
 * the share of a frame the latest tick played (all of one on a full push). */
float acr_gen1_walk_frame(const acr_gen1_ac *ac) {
    /* Frames played so far, counting the share of the coming one (all
     * whole on a full push), moved back by what the latest tick played
     * for the part of it not shown yet. A full push: anim_frame - 1 +
     * the tick fraction, as before. */
    const int last = ac->walk_last ? ac->walk_last : 127;
    const float now = (float)ac->anim_frame * 127.0f + (float)ac->walk_acc;
    const float t = now - (float)last * (1.0f - acr_gen1_tick_fraction(ac));
    return t > 0.0f ? t / 127.0f : 0.0f;
}

/* --- Two-legged ground boost (see ACR_GEN1_GB_* in the header). --- */

/* The boost's line against the facing (handler 0x8007F7BC, table
 * 0x8005116C): our facing grows to the right, the game's to the left. */
static const int16_t k_gb_angle[ACR_GEN1_GB_SLIDE] = { 0, 0, -0x200, 0x200, -0x400, 0x400, 0x800, -0x600, 0x600 };

/* The stick's direction, diagonals first (pad decider 0x8008522C). */
static uint8_t gb_from_stick(acr_gen1_input in) {
    if (in.move > 0) return in.strafe < 0 ? ACR_GEN1_GB_FWD_L : in.strafe > 0 ? ACR_GEN1_GB_FWD_R : ACR_GEN1_GB_FWD;
    if (in.move < 0) return in.strafe < 0 ? ACR_GEN1_GB_BACK_L : in.strafe > 0 ? ACR_GEN1_GB_BACK_R : ACR_GEN1_GB_BACK;
    if (in.strafe) return in.strafe < 0 ? ACR_GEN1_GB_LEFT : ACR_GEN1_GB_RIGHT;
    return ACR_GEN1_GB_NONE;
}

/* The boost a walking animation turns into (picker table 0x80051320). */
static uint8_t gb_from_anim(uint8_t anim) {
    switch (anim) {
    case ACR_GEN1_ANIM_WALK_START: case ACR_GEN1_ANIM_WALK: return ACR_GEN1_GB_FWD;
    case ACR_GEN1_ANIM_FWD_L_START: case ACR_GEN1_ANIM_FWD_L: return ACR_GEN1_GB_FWD_L;
    case ACR_GEN1_ANIM_FWD_R_START: case ACR_GEN1_ANIM_FWD_R: return ACR_GEN1_GB_FWD_R;
    case ACR_GEN1_ANIM_STRAFE_L_START: case ACR_GEN1_ANIM_STRAFE_L: return ACR_GEN1_GB_LEFT;
    case ACR_GEN1_ANIM_STRAFE_R_START: case ACR_GEN1_ANIM_STRAFE_R: return ACR_GEN1_GB_RIGHT;
    case ACR_GEN1_ANIM_BACK_START: case ACR_GEN1_ANIM_BACK: return ACR_GEN1_GB_BACK;
    case ACR_GEN1_ANIM_BACK_L_START: case ACR_GEN1_ANIM_BACK_L: return ACR_GEN1_GB_BACK_L;
    case ACR_GEN1_ANIM_BACK_R_START: case ACR_GEN1_ANIM_BACK_R: return ACR_GEN1_GB_BACK_R;
    default: return ACR_GEN1_GB_NONE;
    }
}

/* Loads the move from the speed (installer 0x8007B60C with 0x80054124):
 * whole units a tick; as many ticks (up to ACR_GEN1_GB_TICKS) as fit in the
 * per-axis limit, and an axis over the limit is cut to it. */
static void gb_load(acr_gen1_ac *ac, const acr_gen1_motion *m) {
    int32_t sx = shift_down(ac->vx, 6), sz = shift_down(ac->vz, 6);
    const int32_t lim = m->axis_step_max ? (int32_t)m->axis_step_max : 0x7FFF;
    const int32_t tx = sx ? lim / (sx < 0 ? -sx : sx) : 0xFFFF;
    const int32_t tz = sz ? lim / (sz < 0 ? -sz : sz) : 0xFFFF;
    int32_t n = tx < tz ? tx : tz;
    if (n == 0) {
        if (!tx) sx = sx > 0 ? lim : -lim;
        if (!tz) sz = sz > 0 ? lim : -lim;
        n = 1;
    } else if (n > ACR_GEN1_GB_TICKS) {
        n = ACR_GEN1_GB_TICKS;
    }
    ac->gb_mx = (int16_t)sx;
    ac->gb_mz = (int16_t)sz;
    ac->gb_left = (uint8_t)n;
}

/* The same in the air, with the height (air installer 0x8007B8B0; up and
 * down the limit is three quarters of the AC's height, 159). */
#define ACR_GEN1_AIR_STEP_Y 159

/* World units from the AC's feet down to the floor under it, or -1. */
static int32_t floor_gap(const acr_gen1_ac *ac, const acr_gen1_ac_def *def) {
    const int32_t feet = ac->y >= 0 ? ac->y / 64 : -((-ac->y + 63) / 64);
    const acr_gen1_stage *st = def->stage;
    int32_t f;
    if (!st) return feet <= 0 ? -feet : -1;
    if (st->areas) {
        const int32_t now[3] = { ac->x >= 0 ? ac->x / 64 : -((-ac->x + 63) / 64), feet,
                                 ac->z >= 0 ? ac->z / 64 : -((-ac->z + 63) / 64) };
        if (!acr_gen1_stage_floor_probe(st, now, ACR_GEN1_STAGE_PROBE_HALF, ACR_GEN1_STAGE_BOX_HEIGHT,
                                        ACR_GEN1_STAGE_AC_MASK, &f))
            return -1;
        return f >= feet ? f - feet : -1;
    }
    if (!acr_gen1_stage_floor(st, ac->x / 64, ac->z / 64, feet - ACR_GEN1_STEP_UP, &f)) return -1;
    return f >= feet ? f - feet : -1;
}

/* The air installer calls the landing at a load whose move the floor cut
 * to less than three quarters of a tick's fall (the fall speed >> 7 plus
 * >> 8), with the floor within 50 of the feet (0x8007B9F4-0x8007BA58). */
static int landing_called(int32_t gap, int32_t vy) {
    const int32_t fall = vy < 0 ? -vy : vy;
    return gap < (fall >> 7) + (fall >> 8) && gap <= ACR_GEN1_STAGE_GROUNDED;
}

static void air_load(acr_gen1_ac *ac, const acr_gen1_ac_def *def) {
    const acr_gen1_motion *m = &def->motion;
    int32_t s[3] = { shift_down(ac->vx, 6), shift_down(ac->vy, 6), shift_down(ac->vz, 6) };
    const int32_t side = m->axis_step_max ? (int32_t)m->axis_step_max : 0x7FFF;
    const int32_t lim[3] = { side, m->axis_step_max ? ACR_GEN1_AIR_STEP_Y : 0x7FFF, side };
    int32_t t[3], n = 0xFFFF;
    for (int a = 0; a < 3; ++a) {
        t[a] = s[a] ? lim[a] / (s[a] < 0 ? -s[a] : s[a]) : 0xFFFF;
        if (t[a] < n) n = t[a];
    }
    if (n == 0) {
        for (int a = 0; a < 3; ++a) if (!t[a]) s[a] = s[a] > 0 ? lim[a] : -lim[a];
        n = 1;
    } else if (n > ACR_GEN1_GB_TICKS) {
        n = ACR_GEN1_GB_TICKS;
    }
    ac->gb_mx = (int16_t)s[0];
    ac->gb_my = (int16_t)s[1];
    ac->gb_mz = (int16_t)s[2];
    ac->gb_left = (uint8_t)n;
    ac->gb_cut = 0;
    ac->gb_vy = ac->vy;
    /* A two-tick move that would go through the floor is cut to reach it
     * and spread over its two ticks (the stage test 0x80078F3C on the whole
     * loaded move, then the stepper: the odd unit in the first tick). The
     * landing is called at this load if the floor is close enough
     * (landing_called), otherwise when the AC is down. */
    if (n == 2 && s[1] > 0) {
        const int32_t gap = floor_gap(ac, def);
        if (gap >= 0 && gap < 2 * s[1]) {
            ac->gb_my = (int16_t)((gap + 1) / 2);
            ac->gb_my2 = (int16_t)(gap / 2);
            ac->gb_cut = (uint8_t)(landing_called(gap, ac->vy) ? 1 : 2);
        }
    }
}

/* A walk turns into a boost (picker 0x80083BE8, state setter 0x8007FFF0):
 * the speed starts at the pace the walk had, in whole units a tick. */
static void gb_start(acr_gen1_ac *ac, const acr_gen1_motion *m, uint8_t dir, int32_t vx, int32_t vz) {
    ac->gb = ac->gb_want = dir;
    ac->gb_count = ACR_GEN1_GB_NO_DIR_TICKS;
    ac->vx = vx;
    ac->vz = vz;
    ac->coast = 0;
    gb_load(ac, m);
    set_anim(ac, ACR_GEN1_ANIM_IDLE);
}

/* What the pad asks of a boosting AC (pad decider 0x800851E8), once a tick.
 * `held`: the booster is down and not locked out. */
static void gb_decide(acr_gen1_ac *ac, acr_gen1_input in, int held) {
    if (ac->gb_count >= 0) {
        if (!held) {
            ac->gb_count = -ACR_GEN1_GB_RELEASE_TICKS;
        } else if (gb_from_stick(in)) {
            ac->gb_want = gb_from_stick(in);
            ac->gb_count = ACR_GEN1_GB_NO_DIR_TICKS;
        } else if (ac->gb_count == 0) {
            ac->gb_held = 1;
            ac->gb_want = ACR_GEN1_GB_SLIDE;
        } else {
            --ac->gb_count;
        }
    } else if (held) {                 /* let go and pressed again: the hop */
        ac->gb_want = ACR_GEN1_GB_HOP;
        ac->gb_count = 0;
    } else if (ac->gb_count == -1) {
        ac->gb_want = ACR_GEN1_GB_SLIDE;
    } else {
        ++ac->gb_count;
    }
}

/* The boost handler's push or brake (0x8007F968 / 0x8007FAC8). */
static void gb_thrust(acr_gen1_ac *ac, const acr_gen1_motion *m) {
    if (ac->gb == ACR_GEN1_GB_SLIDE) {
        const int32_t len = (int32_t)acr_gen1_sqrt0((uint32_t)(ac->vx * ac->vx + ac->vz * ac->vz));
        const int32_t left = len - (int32_t)m->boost_accel;
        if (left <= 0) { ac->vx = 0; ac->vz = 0; return; }
        ac->vx = wrap16(ac->vx * left / len);
        ac->vz = wrap16(ac->vz * left / len);
        return;
    }
    const uint16_t a = (uint16_t)((ac->yaw + k_gb_angle[ac->gb]) & 4095);
    ac->vx = wrap16(ac->vx + shift_down(acr_gen1_sin(a) * (int32_t)m->boost_accel, 12));
    ac->vz = wrap16(ac->vz + shift_down(acr_gen1_cos(a) * (int32_t)m->boost_accel, 12));
    const int32_t len = (int32_t)acr_gen1_sqrt0((uint32_t)(ac->vx * ac->vx + ac->vz * ac->vz));
    if ((int32_t)m->boost_max < len) {
        ac->vx = wrap16(ac->vx * (int32_t)m->boost_max / len);
        ac->vz = wrap16(ac->vz * (int32_t)m->boost_max / len);
    }
}

/* The state check (picker 0x8008389C) for a boosting AC: the hop, the
 * stop, or the next move. */
static int gb_pick(acr_gen1_ac *ac, const acr_gen1_motion *m) {
    if (ac->gb_want == ACR_GEN1_GB_HOP) {            /* in the air from the next tick */
        ac->vy = -((int32_t)m->rise_max / 4);       /* decider 0x80085388 */
        ac->gb = ACR_GEN1_GB_NONE;
        ac->gb_held = 0;
        ac->gb_left = 0;                            /* the air loads its own move */
        ac->air_dir = ACR_GEN1_GB_FWD;              /* 0x8007FFD0: state 0x41 until the first check */
        return 1;
    }
    if (ac->gb_want == ACR_GEN1_GB_SLIDE) {
        const int32_t ax = ac->vx < 0 ? -ac->vx : ac->vx, az = ac->vz < 0 ? -ac->vz : ac->vz;
        if (ax < ACR_GEN1_GB_STOP && az < ACR_GEN1_GB_STOP) {     /* standing again */
            ac->gb = ACR_GEN1_GB_NONE;
            ac->vx = 0;
            ac->vz = 0;
            ac->gb_mx = ac->gb_mz = 0;
            idle_span(ac);
            return 0;
        }
    }
    ac->gb = ac->gb_want;
    gb_load(ac, m);
    return 0;
}

/* The jump's take-off (animation 22) carries the AC by its root motion,
 * a frame a tick, to its last frame; only then is the AC in free flight,
 * at the speed of the animation's last span (picker 0x800838E4: the
 * steppers' steps x 64 on all three axes). The default AC: 7 still frames,
 * 2 rising 50 each, then 3,200 up. Some sets shuffle along the ground
 * first or leave with a little sideways speed. `timer` counts the frames
 * played; the AC is in the air (acr_gen1_ac.liftoff) from the first span
 * that rises. Returns 1 on the last frame; the caller then sets the
 * flight speed (takeoff_speed) once the tick's move is made. */
static const acr_gen1_root_key k_jump_keys[] = { { 7, 0, 0, 0 }, { 9, 0, -400, 0 } };
static const acr_gen1_root_track k_jump_default = { 9, 2, k_jump_keys, 0, 0 };

static int takeoff_tick(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int modern, int32_t *mx, int32_t *mz) {
    const acr_gen1_root_track *t = def->anim[ACR_GEN1_ANIM_JUMP];
    if (!t || !t->count || !t->length) t = &k_jump_default;
    if (ac->span_left == 0) {
        int32_t d[3] = { 0, 0, 0 };
        unsigned frames = 1;
        if (!acr_gen1_root_span(t, ac->timer, d, &frames)) {      /* past the last key: stays put */
            d[0] = d[1] = d[2] = 0;
            frames = (unsigned)(t->length > ac->timer ? t->length - ac->timer : 1);
        }
        if (modern) d[1] = d[1] * ACR_GEN1_MODERN_JUMP_PCT / 100;
        const int32_t sn = acr_gen1_sin(ac->pyaw), cs = acr_gen1_cos(ac->pyaw);   /* as walking: the facing before this tick */
        acr_gen1_stepper_init(&ac->step[0], (int)frames, shift_down(shift_down(-cs * d[0] - sn * d[2], 12), 2));
        acr_gen1_stepper_init(&ac->step[1], (int)frames, shift_down(d[1], 2));
        acr_gen1_stepper_init(&ac->step[2], (int)frames, shift_down(shift_down(sn * d[0] - cs * d[2], 12), 2));
        ac->span_left = (uint16_t)frames;
        if (shift_down(d[1], 2) < 0) { ac->state = ACR_GEN1_AIR; ac->liftoff = 1; }
    }
    *mx += acr_gen1_stepper_next(&ac->step[0]) * 64;
    const int32_t sy = acr_gen1_stepper_next(&ac->step[1]) * 64;
    *mz += acr_gen1_stepper_next(&ac->step[2]) * 64;
    ac->vy = ac->state == ACR_GEN1_AIR ? sy : 0;       /* the tick's move adds vy to the height */
    ac->span_left--;
    ac->timer++;
    return ac->timer >= t->length;
}

static void takeoff_speed(acr_gen1_ac *ac) {
    ac->vx = (int32_t)ac->step[0].step * 64;
    ac->vy = (int32_t)ac->step[1].step * 64;
    ac->vz = (int32_t)ac->step[2].step * 64;
    ac->state = ACR_GEN1_AIR;
    ac->liftoff = 0;
    ac->timer = 0;
    ac->span_left = 0;
    ac->gb_left = 0;
    ac->air_dir = ACR_GEN1_GB_NONE;             /* state 0x40: no push until the first check */
}

/* The old take-off numbers, for the hop of four legs and modern controls:
 * still frames before lift-off and the take-off speed, from the jump
 * animation's first upward key (default AC: 7 ticks, 3,200). */
static void takeoff(const acr_gen1_ac_def *def, uint16_t *crouch, int32_t *vy) {
    *crouch = 7;
    *vy = -3200;
    const acr_gen1_root_track *t = def->anim[ACR_GEN1_ANIM_JUMP];
    if (!t) return;
    uint16_t prev_frame = 0;
    int32_t prev_y = 0;
    for (uint16_t i = 0; i < t->count; ++i) {
        if (t->keys[i].y != prev_y) {
            const int32_t n = t->keys[i].frame - prev_frame;
            *crouch = prev_frame;
            *vy = div_round(t->keys[i].y - prev_y, 4) * 64 / (n > 0 ? n : 1);
            return;
        }
        prev_frame = t->keys[i].frame;
        prev_y = t->keys[i].y;
    }
}

/* The cannon stance's slide (VS 0x8007E3E0): an eighth off each axis a
 * tick, nothing left below 512. */
static void crouch_slide(int32_t *v) {
    *v -= *v / 8;
    if (*v > -512 && *v < 512) *v = 0;
}

/* Height of the AC for ceilings (its hit cylinder, 212). */
#define ACR_GEN1_HIT_HEIGHT_SIM 212

/* Arena: walls push the AC out sideways, then the floor under it.
 * On the ground it steps up to ACR_GEN1_STEP_UP and follows a floor
 * dropping away by up to ACR_GEN1_STEP_DOWN; further down it falls. In
 * the air *floor_y is the floor it would land on (1/64 units). */
static void stage_move(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t *floor_y, int *have_floor) {
    const acr_gen1_stage *st = def->stage;
    int32_t x = ac->x / 64, z = ac->z / 64;
    const int32_t feet = ac->y / 64;
    if (acr_gen1_stage_push(st, &x, &z, feet, ACR_GEN1_HIT_HEIGHT_SIM, 75, ACR_GEN1_STEP_UP)) {
        ac->x = x * 64 + ac->x % 64;
        ac->z = z * 64 + ac->z % 64;
    }
    int32_t f;
    const int grounded = ac->state != ACR_GEN1_AIR;
    const int32_t from = grounded ? feet : ac->py / 64;
    if (!acr_gen1_stage_floor(st, ac->x / 64, ac->z / 64, from - ACR_GEN1_STEP_UP, &f)) {
        *have_floor = 0;                         /* nothing below: keeps falling */
        if (grounded) { ac->state = ACR_GEN1_AIR; ac->vy = 0; }
        return;
    }
    *floor_y = f * 64;
    if (grounded) {
        if (f - feet > ACR_GEN1_STEP_DOWN) {    /* walked off an edge */
            ac->state = ACR_GEN1_AIR;
            ac->vy = 0;
        } else {
            ac->y = f * 64;
        }
    }
}

/* Touchdown (VS 0x8007BA68): the fall speed picks the soft landing
 * (state 0x60, animation 23, cut short by any direction or turn) or the
 * hard one (0x61, animation 36, played to the end), see
 * ACR_GEN1_LAND_HARD_VY. Either way the AC stops dead: the landing states
 * skip the movement handlers, so nothing slides. y is already at the
 * floor. */
static void touch_down(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t dropped) {
    /* The landing is called at a state check (air_load's note). Where it
     * was called at the load whose move brought the AC down, the landing
     * animation starts as it arrives, and the fall speed that picks soft
     * or hard is that load's. Otherwise it is called on arrival: one more
     * move is loaded from the sideways speed left, and for its one or two
     * ticks the AC still drifts and turns before the animation starts. */
    int called;
    if (ac->gb_cut) called = ac->gb_cut == 1;                       /* a two-tick move */
    else called = landing_called(dropped, ac->gb_vy);               /* one tick's move */
    int32_t fall = ac->vy;
    ac->land_drift = 0;
    if (called && ac->gb_vy > 0 && ac->gb_vy < fall) fall = ac->gb_vy;
    if (!called) {
        const int32_t lim = def->motion.axis_step_max ? (int32_t)def->motion.axis_step_max : 0x7FFF;
        int32_t sx = shift_down(ac->vx, 6), sz = shift_down(ac->vz, 6);
        const int32_t sy = shift_down(ac->vy < 0 ? -ac->vy : ac->vy, 6);
        const int32_t tx = sx ? lim / (sx < 0 ? -sx : sx) : 0xFFFF, tz = sz ? lim / (sz < 0 ? -sz : sz) : 0xFFFF;
        const int32_t ty = sy && def->motion.axis_step_max ? ACR_GEN1_AIR_STEP_Y / sy : 0xFFFF;   /* the fall counts too, though the floor takes it */
        int32_t n = tx < tz ? tx : tz;
        if (ty < n) n = ty;
        if (n == 0) {
            if (!tx) sx = sx > 0 ? lim : -lim;
            if (!tz) sz = sz > 0 ? lim : -lim;
            n = 1;
        } else if (n > ACR_GEN1_GB_TICKS) {
            n = ACR_GEN1_GB_TICKS;
        }
        ac->gb_mx = (int16_t)sx;
        ac->gb_mz = (int16_t)sz;
        ac->land_drift = (uint8_t)n;
    }
    ac->gb_cut = 0;
    ac->vy_at_touchdown = fall;
    ac->vy = 0;
    /* Four legs and caterpillars (ACG1PLUS mapping/quad-caterpillar.md 6):
     * the quad / cat pad decider turns every caterpillar landing into the
     * soft one (0x8007E8D4), and their soft landing (0x8007E328) has no
     * recovery: steering in the air lands straight into the matching drive
     * direction, rising or falling straight lands standing, speed kept
     * either way (the drive / stand rules take it from the next tick).
     * Quads still hard-land over 4,480 (same as two legs: stop, kneel). */
    if (def->drive_walk && !def->landing_guess && (def->no_jump || fall < ACR_GEN1_LAND_HARD_VY)) {
        ac->land_drift = 0;
        ac->coast = 0;
        ac->gb = ACR_GEN1_GB_NONE;
        ac->landing_soft = 0;
        ac->landing_pause = 0;
        ac->timer = 0;
        ac->state = ACR_GEN1_GROUND;
        ac->drive_lands++;
        set_anim(ac, ACR_GEN1_ANIM_IDLE);
        idle_span(ac);
        return;
    }
    ac->vx = 0;
    ac->vz = 0;
    ac->coast = 0;
    ac->gb = ACR_GEN1_GB_NONE;
    ac->state = ACR_GEN1_LANDING;
    set_anim(ac, ACR_GEN1_ANIM_IDLE);
    uint32_t ticks;
    if (def->landing_guess) {                /* test: the old stand-in curve */
        ticks = 0;
        if (fall >= 5000) ticks = def->landing_steps;
        else if (fall > 2000) ticks = (uint32_t)def->landing_steps * (uint32_t)(fall - 2000) / 3000u;
        ac->landing_soft = 0;
    } else {
        ac->landing_soft = fall < ACR_GEN1_LAND_HARD_VY;
        const acr_gen1_root_track *t = def->anim[ac->landing_soft ? ACR_GEN1_ANIM_LAND_SOFT : ACR_GEN1_ANIM_LAND];
        ticks = t && t->length ? t->length : ac->landing_soft ? ACR_GEN1_LAND_SOFT_TICKS : ACR_GEN1_LAND_HARD_TICKS;
        /* It ends at the first of its state checks (every other tick) to
         * find the animation on its last frame or past it (0x80054C88), so
         * an odd length ends a tick early: 9 frames last 8 ticks. */
        ticks &= ~1u;
        if (!ticks) ticks = ACR_GEN1_GB_TICKS;
    }
    ac->landing_pause = (uint16_t)ticks;        /* the animation; the timer adds the wait before it */
    ac->timer = (uint16_t)(ticks + (def->landing_guess ? 0 : ac->land_drift));
    if (!ac->timer) ac->state = ACR_GEN1_GROUND;
}

/* Floor division by 64 (positions are in 1/64 units). */
static int32_t whole(int32_t v) { return v >= 0 ? v / 64 : -((-v + 63) / 64); }

/* The game's own stage rules (VS engine, gen1-stages.md, "Walls and
 * floors"), for an import with the game's collision:
 * - the move goes through the stage as one box (100 either side, 212
 *   tall), up to six tries, each pushed out of the nearest polygon
 *   (0x80078C4C); on the ground the step also leans down by a quarter of
 *   its length, so the AC follows slopes and steps down (0x8007B60C), but
 *   not where the floor already holds it (the first try comes back level);
 * - where the stage cut a sideways step by 7 or more the speed becomes the
 *   step taken; the fall stops at a floor (touchdown) or a ceiling;
 * - on the ground: once the floor under the AC (0x8007C964) is 50 or more
 *   below the feet and the AC could drop 50, it falls from 256 a tick
 *   (0x80083978), its sideways speed gone unless it was ground boosting. */
static void game_stage_tick(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t mx, int32_t air_my, int32_t mz, int boosting) {
    const acr_gen1_stage *st = def->stage;
    const int air = ac->state == ACR_GEN1_AIR;
    const int32_t my = air ? air_my : 0;
    const int32_t pos[3] = { whole(ac->x), whole(ac->y), whole(ac->z) };
    int32_t step[3] = { whole(ac->x + mx) - pos[0], whole(ac->y + my) - pos[1], whole(ac->z + mz) - pos[2] };
    if (!air) {
        step[1] = (int32_t)(isqrt64((uint64_t)((int64_t)step[0] * step[0] + (int64_t)step[2] * step[2])) / 4);
        int32_t t[3] = { step[0], step[1], step[2] };
        if (acr_gen1_stage_try(st, pos, t, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, ACR_GEN1_STAGE_AC_MASK) &&
            t[1] <= 0)
            step[1] = 0;
    }
    const int32_t want[3] = { step[0], step[1], step[2] };
    if (!acr_gen1_stage_move(st, pos, step, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, ACR_GEN1_STAGE_AC_MASK)) {
        ac->x += mx;
        ac->z += mz;
        if (air) ac->y += my;
        else ac->y += step[1] * 64;
    } else {
        ac->x = (pos[0] + step[0]) * 64 + (ac->x - pos[0] * 64);
        ac->y = (pos[1] + step[1]) * 64 + (ac->y - pos[1] * 64);
        ac->z = (pos[2] + step[2]) * 64 + (ac->z - pos[2] * 64);
        /* Sideways speed (sliding, boosting, the air): what the stage left. */
        if ((want[0] - step[0] >= 7 || step[0] - want[0] >= 7) && ac->vx) ac->vx = step[0] * 64;
        if ((want[2] - step[2] >= 7 || step[2] - want[2] >= 7) && ac->vz) ac->vz = step[2] * 64;
        if (air && step[1] != want[1]) {
            const int32_t fall = ac->vy;
            ac->vy = step[1] * 64;
            if (fall >= 0 && step[1] < want[1]) {          /* stopped by a floor */
                ac->vy = fall;
                ac->y = (pos[1] + step[1]) * 64;
                touch_down(ac, def, step[1]);
                return;
            }
        }
    }
    if (ac->state == ACR_GEN1_AIR) return;
    /* Still on the ground? */
    const int32_t now[3] = { whole(ac->x), whole(ac->y), whole(ac->z) };
    int32_t f;
    if (acr_gen1_stage_floor_probe(st, now, ACR_GEN1_STAGE_PROBE_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, ACR_GEN1_STAGE_AC_MASK,
                                   &f) && f - now[1] < ACR_GEN1_STAGE_GROUNDED)
        return;
    const int32_t lower[3] = { now[0], now[1] + ACR_GEN1_STAGE_GROUNDED, now[2] };
    int32_t none[3] = { 0, 0, 0 };
    if (acr_gen1_stage_try(st, lower, none, ACR_GEN1_STAGE_BOX_HALF, ACR_GEN1_STAGE_BOX_HEIGHT, ACR_GEN1_STAGE_AC_MASK))
        return;                                         /* something holds it up */
    ac->state = ACR_GEN1_AIR;
    ac->vy = 256;
    ac->timer = 0;
    if (!boosting) { ac->vx = 0; ac->vz = 0; }
}

int32_t acr_gen1_walk_pace(const acr_gen1_ac_def *def) {
    const acr_gen1_root_track *t = def->anim[ACR_GEN1_ANIM_WALK];
    if (t && t->count && t->keys[t->count - 1].frame) {
        const acr_gen1_root_key *k = &t->keys[t->count - 1];
        const int32_t z = k->z < 0 ? -k->z : k->z;          /* model units: a quarter of world units */
        return (int32_t)((int64_t)z * 64 / 4 / k->frame);
    }
    return ACR_GEN1_WALK_PACE * 64;
}

int32_t acr_gen1_cruise_top(const acr_gen1_ac_def *def) {
    /* Four legs and caterpillars already walk at the ground boost's top
     * speed (drive_walk), so the toggle can't go faster than walking. */
    if (def->drive_walk) return def->motion.boost_max;
    int32_t top = acr_gen1_walk_pace(def) * (def->cruise_pct ? def->cruise_pct : ACR_GEN1_CRUISE_PCT) / 100;
    if (top > (int32_t)def->motion.boost_max) top = def->motion.boost_max;
    return top;
}

int32_t acr_gen1_quick_cost(const acr_gen1_ac_def *def, int air) {
    const acr_gen1_motion *m = &def->motion;
    const int32_t accel = air ? m->air_accel : m->boost_accel, top = air ? m->air_max : m->boost_max;
    const int64_t dist = (int64_t)top * ACR_GEN1_QUICK_TICKS;
    int64_t covered = 0, v = 0;
    int32_t ticks = 0;
    if (accel <= 0 || top <= 0) ticks = ACR_GEN1_QUICK_TICKS;
    while (covered < dist && ticks < 1000) {    /* a normal boost from a stand */
        v += accel;
        if (v > top) v = top;
        covered += v;
        ++ticks;
    }
    return ticks * (int32_t)(def->stats.rise_drain >> 1);
}

void acr_gen1_ac_spawn(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t x, int32_t z, uint16_t yaw) {
    *ac = (acr_gen1_ac){0};
    ac->x = ac->px = ac->sx = x;
    ac->z = ac->pz = ac->sz = z;
    ac->yaw = ac->pyaw = ac->syaw = yaw;
    ac->energy = def->stats.energy_capacity;
    ac->state = ACR_GEN1_GROUND;
    idle_span(ac);                              /* standing: its first state check in two ticks */
    ac->show_num = ac->show_den = 1;
    /* The first step runs a tick. */
    if (def->step_rate && def->gen1_rate && def->gen1_rate < def->step_rate)
        ac->phase = (uint16_t)(def->step_rate - def->gen1_rate);
}

void acr_gen1_ac_tick(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in) {
    const acr_gen1_motion *m = &def->motion;
    const acr_gen1_stats *s = &def->stats;
    const acr_gen1_input pad = in;              /* as pressed: `in.turn` may become a turn state's own */
    ac->px = ac->x; ac->py = ac->y; ac->pz = ac->z;
    ac->pyaw = ac->yaw;

    /* A soft landing ends when the pad asks for a walk, strafe or turn
     * at one of its state checks (0x80084834), which come every other tick
     * (the landing animation is loaded two ticks at a time, AC +0x70); the
     * AC moves from the tick after the check, a walk straight in its loop. */
    int soft_cancel = 0;
    if (ac->state == ACR_GEN1_LANDING && ac->landing_soft && (in.move || in.strafe || in.turn)) {
        const int played = (int)ac->landing_pause - (int)ac->timer + 1;   /* of the animation, with this tick */
        if (played > 0 && played % ACR_GEN1_GB_TICKS == 0) {
            ac->state = ACR_GEN1_GROUND;
            ac->timer = 0;
            ac->landing_soft = 0;
            soft_cancel = 1;
        }
    }

    /* Two legs on the original pad follow the game's own walk, turn and
     * boost rules; four legs, caterpillars (the game's second handler
     * family, 0x80085D40) and modern controls keep theirs. */
    const int legged = !def->drive_walk && !def->no_jump && !def->no_boost_hop && !in.modern;
    /* Two legs standing still turn only once in the turn-on-the-spot state
     * (walk_pick), which a standing AC reaches at its next state check. */
    const int standing = ac->state == ACR_GEN1_GROUND && !ac->gb && ac->anim == ACR_GEN1_ANIM_IDLE &&
                         !ac->vx && !ac->vz && !in.crouch && !in.swing && !in.stun;
    if (ac->turn_spot && !(legged && standing)) ac->turn_spot = 0;
    /* Turning on the spot (handlers 0x8007E2AC / 0x8007E3B0): the state
     * turns its own way every tick. Its state check comes first on the
     * ticks that have one (not the tick after it was entered): there the
     * pad has to ask for the same turn still, with no direction; the other
     * way hands over to the other turn state within the tick, from no turn
     * speed; anything else ends the turn before this tick's. */
    int8_t spot_way = 0;
    int spot_reversed = 0;
    if (ac->turn_spot) {
        const int8_t way = ac->turn_spot == 1 ? -1 : 1;
        if (ac->span_left > 1 || (in.turn == way && !in.move && !in.strafe)) {
            spot_way = way;
        } else if (in.turn == -way && !in.move && !in.strafe) {
            ac->turn_spot = (uint8_t)(in.turn < 0 ? 1 : 2);
            ac->turn_rate = 0;
            spot_way = in.turn;
            spot_reversed = 1;
        }
    }
    const int turn_ok = (ac->state != ACR_GEN1_LANDING || ac->land_drift) && !(legged && standing && !spot_way);
    if (spot_way) in.turn = spot_way;           /* the state's turn, whatever the pad says this tick */

    /* Turning: speeds up each tick to the top rate, stops at once on
     * release (VS 0x8007E1DC). Crouched in the cannon stance it uses the
     * weapon's crouch rates. */
    if (in.turn && turn_ok) {
        const int crouched = in.crouch && m->crouch_turn_max;
        const int32_t ta = crouched ? m->crouch_turn_accel : m->turn_accel;
        const int32_t tm = dual_turn_cap(crouched ? m->crouch_turn_max : m->turn_max, pad);
        int32_t r = ac->turn_rate + in.turn * (ta ? ta : 1);
        if (r > tm) r = tm;
        if (r < -tm) r = -tm;
        ac->turn_rate = (int16_t)r;
    } else if (legged && turn_ok && !standing && !in.crouch && !in.swing && !in.stun) {
        /* Two legs on the move (walking, boosting, sliding, the take-off,
         * the air): the turn winds down by its acceleration a tick instead
         * of stopping (turn helper 0x8007DCD0). Only the turn on the spot
         * stops at once. */
        const int32_t ta = m->turn_accel ? m->turn_accel : 1;
        if (ac->turn_rate > ta) ac->turn_rate = (int16_t)(ac->turn_rate - ta);
        else if (ac->turn_rate < -ta) ac->turn_rate = (int16_t)(ac->turn_rate + ta);
        else ac->turn_rate = 0;
    } else {
        ac->turn_rate = 0;
    }
    ac->yaw = (uint16_t)((ac->yaw + ac->turn_rate) & 4095);

    /* Two-legged ground boost: only on the ground, and the "still held"
     * mark goes as soon as the booster is up (pad decider 0x800851AC). */
    if (ac->gb && ac->state != ACR_GEN1_GROUND) ac->gb = ACR_GEN1_GB_NONE;
    if (!in.boost) ac->gb_held = 0;
    if (ac->liftoff && ac->state != ACR_GEN1_AIR) ac->liftoff = 0;
    int hop_now = 0, takeoff_done = 0, taking_off = 0, root_move = 0;
    /* Let go and pressed again between two ticks: this tick counts as let go. */
    const int boost_blip = in.boost && ac->boost_was_down && (ac->boost_released || in.boost_tapped);

    /* The game reads the pad once a tick: a press is fresh when the button
     * was up at the last tick or was let go of since. */
    const int can_boost = in.boost && !ac->drained && ac->energy > 0;
    /* SP-MODERN: the booster rises only with the toggle on (caterpillars
     * always), never boosts along the ground, and jumps whatever the bar. */
    const int tracks = def->no_boost_hop;
    const int can_rise = can_boost && (!in.modern || in.cruise || tracks);
    const int ground_boost = can_boost && !in.modern;
    /* Jumping is the legs' take-off, not the booster: every leg type that
     * jumps can, with or without energy; only the rise and boosts need the
     * bar (user, 2026-11-27). Caterpillars don't jump: theirs is the rise. */
    const int can_jump = tracks ? can_rise : in.boost;
    const int fresh_press = in.boost && (!ac->boost_was_down || ac->boost_released || in.boost_tapped);
    ac->boost_was_down = in.boost;
    ac->boost_released = 0;
    int32_t drain = 0, mx = 0, mz = 0, dx = 0, dz = 0;
    int air_lag = 0;            /* the air's move is the loaded one, not this tick's speed */
    const int dir = stick_dir(ac->yaw, in, &dx, &dz);

    /* Modern controls: the quick boost (see ACR_GEN1_QUICK_TICKS). */
    if (ac->quick_cool) --ac->quick_cool;
    if (!ac->quick_ticks && ac->quick_chain && ++ac->quick_gap > ACR_GEN1_QUICK_CHAIN_GAP) {
        ac->quick_chain = 0;                    /* too long: the chain starts over */
        ac->quick_gap = 0;
    }
    const int quick_press = ac->quick_pending;
    ac->quick_pending = (uint8_t)(quick_press && ac->quick_ticks);   /* pressed mid-burst: waits for its end */
    if (quick_press && !ac->quick_ticks && dir && !ac->quick_cool && !ac->drained && ac->energy > 0 && !in.crouch &&
        (ac->state == ACR_GEN1_GROUND || ac->state == ACR_GEN1_AIR)) {
        const int air = ac->state == ACR_GEN1_AIR;
        const int32_t top = air ? m->air_max : m->boost_max;
        const int32_t cost = acr_gen1_quick_cost(def, air);
        if (ac->energy > cost) ac->energy -= cost;
        else if (def->no_overdrain) ac->energy = 1;
        else { ac->energy = 0; ac->drained = 1; }
        ac->vx = (int32_t)((int64_t)dx * top / 4096);
        ac->vz = (int32_t)((int64_t)dz * top / 4096);
        ac->quick_ticks = ACR_GEN1_QUICK_TICKS;
        ac->quick_gap = 0;
        if (++ac->quick_chain >= ACR_GEN1_QUICK_CHAIN) { ac->quick_chain = 0; ac->quick_cool = ACR_GEN1_QUICK_COOL; }
        if (!air) set_anim(ac, ACR_GEN1_ANIM_IDLE);
    }
    /* The boost toggle on in the air slows the fall (not while rising). */
    const int toggle_on = in.modern && in.cruise && !ac->drained && ac->energy > 0;
    const int32_t grav_pct = def->gravity_pct ? def->gravity_pct : 100;
    const int32_t gravity = (toggle_on ? ACR_GEN1_GRAVITY * ACR_GEN1_CRUISE_AIR_FALL_PCT / 100 : ACR_GEN1_GRAVITY) * grav_pct / 100;
    const int32_t fall_max = (toggle_on ? ACR_GEN1_FALL_MAX * ACR_GEN1_CRUISE_AIR_FALL_PCT / 100 : ACR_GEN1_FALL_MAX) * grav_pct / 100;
    if (ac->quick_ticks && (ac->state == ACR_GEN1_GROUND || ac->state == ACR_GEN1_AIR)) {
        --ac->quick_ticks;
        drain = 4;                              /* paid at the press: no cost, no refill */
        if (ac->state == ACR_GEN1_GROUND) {
            ac->coast = ACR_GEN1_BOOST_COAST_TICKS;
            mx = ac->vx;
            mz = ac->vz;
            goto moved;
        }
    } else {
        ac->quick_ticks = 0;
    }

    if (in.stun && ac->state == ACR_GEN1_GROUND && !in.swing) {
        ac->gb = ACR_GEN1_GB_NONE;
        ac->vy = 0;
        mx = ac->vx;
        mz = ac->vz;
        goto moved;
    }
    if (in.swing && ac->liftoff) {              /* a swing takes over from the take-off */
        ac->liftoff = 0;
        ac->timer = 0;
        ac->span_left = 0;
    }
    if (in.swing && in.swing_air && ac->state == ACR_GEN1_AIR) {
        /* Air slash: mode 0xC0, so boost held drains as a normal rise
         * (VS 0x8007AA7C; ACG1PLUS mapping/blade.md 3). */
        if (in.swing_boost && !ac->drained && ac->energy > 0) drain = 1;
        mx = ac->vx;
        mz = ac->vz;
        goto moved;
    }
    if (in.swing && (ac->state == ACR_GEN1_GROUND || ac->state == ACR_GEN1_AIR)) {
        /* Ground swing (state 0x20, ACG1PLUS mapping/blade.md 4a / 4c): the
         * AC's own velocity is not used on ticks 0-6 (root motion only) and
         * is replaced on tick 7, so a boosting AC stops dead when it slashes
         * and stands after the swing. The whole lunge, forward push
         * included, is the battle's (lunge_move); here the AC's velocity is
         * dropped. */
        ac->vx = ac->vy = ac->vz = 0;    /* off a ledge mid-swing: no gravity until it ends (0x8007E764) */
        ac->gb = ACR_GEN1_GB_NONE;
        mx = mz = 0;
        goto moved;
    }

    switch (ac->state) {
    case ACR_GEN1_GROUND: {
        if (in.crouch) {
            ac->gb = ACR_GEN1_GB_NONE;
            crouch_slide(&ac->vx);
            crouch_slide(&ac->vz);
            if (walking(ac)) set_anim(ac, ACR_GEN1_ANIM_IDLE);
            mx = ac->vx;
            mz = ac->vz;
            break;
        }
        /* Four legs on the original pad (ACG1PLUS mapping/quad-caterpillar.md
         * 4a / 5): the booster held on the ground is always the jump, moving
         * or not, energy or not; there is no ground boost. A 7-step crouch
         * (the set's animation 22, root motion only, so the drive speed goes)
         * then the throw from its last step, cut to the rise top on the
         * first air tick. Nothing guards a held re-jump: holding the booster
         * through a landing jumps again at once (the bunny hop). Caterpillars
         * rise instead (below). */
        if (def->drive_walk && !def->no_jump && !in.modern && in.boost) {
            ac->vx = ac->vz = 0;
            ac->coast = 0;
            ac->state = ACR_GEN1_CROUCH;
            ac->timer = 0;
            ac->span_left = 0;
            set_anim(ac, ACR_GEN1_ANIM_JUMP);
            taking_off = 1;
            break;
        }
        /* Two legs, boosting or sliding: the pad decider, the handler's push
         * or brake, the move loaded at the last state check, then the check
         * itself when that move is used up. The booster held costs a ground
         * boost throughout, the slide included (energy routine 0x80082EB8:
         * the button and movement class 0xB0); after a hop it is the rise. */
        if (legged && ac->gb) {
            const int held = in.boost && !boost_blip && !ac->drained;
            gb_decide(ac, in, held);
            gb_thrust(ac, m);
            mx = (int32_t)ac->gb_mx * 64;
            mz = (int32_t)ac->gb_mz * 64;
            if (ac->gb_left) --ac->gb_left;
            if (!ac->gb_left) hop_now = gb_pick(ac, m);
            if (held) drain = hop_now ? 1 : ac->gb ? 2 : 0;
            break;
        }
        /* Already moving (walking, or sliding after a boost): a direction
         * and the booster boost along the ground. From a stand the booster
         * jumps, with or without a direction (checked in the recomp: the
         * first step's press still jumps). */
        const int moving = walking(ac) || ac->vx || ac->vz;
        /* Boost hop: let go of the booster during a ground boost and press it
         * again while still sliding, and the AC jumps straight into the air,
         * keeping its speed (humanoid, reverse-joint and four-legged legs;
         * as described by a player, not yet measured). */
        /* Caterpillars (user, 2026-11-19): no ground boost and no jump. The
         * booster lifts them straight into the rising boost, from a stand
         * or on the move, without the take-off kick the other legs start
         * their arc with; they keep their speed across the ground. With
         * SP-MODERN the same, at the modern rise's lift (and any other
         * no_boost_hop legs lift off this way while moving). */
        if ((def->no_jump && can_rise) || (in.modern && tracks && can_jump && moving)) {
            if (!ac->vx && !ac->vz && dir && in.modern) {   /* from a walk: walking pace */
                const int32_t pace = acr_gen1_walk_pace(def);
                ac->vx = (int32_t)((int64_t)dx * pace / 4096);
                ac->vz = (int32_t)((int64_t)dz * pace / 4096);
            }
            ac->vy = -(int32_t)m->rise_accel * (in.modern ? ACR_GEN1_MODERN_RISE_PCT : 100) / 100;   /* the rise's first tick */
            if (ac->vy >= 0) ac->vy = -1;
            drain = 1;                                 /* marker: rising */
            ac->state = ACR_GEN1_AIR;
            set_anim(ac, ACR_GEN1_ANIM_IDLE);
            mx = ac->vx;
            mz = ac->vz;
            break;
        }
        if (!legged && can_jump && fresh_press && (ac->vx || ac->vz) && !def->no_boost_hop && !(def->drive_walk && dir && !in.modern)) {
            int32_t vy;
            uint16_t crouch;
            takeoff(def, &crouch, &vy);
            if (in.modern) vy = vy * ACR_GEN1_MODERN_JUMP_PCT / 100;
            ac->vy = vy;
            ac->state = ACR_GEN1_AIR;
            set_anim(ac, ACR_GEN1_ANIM_IDLE);
            mx = ac->vx;
            mz = ac->vz;
            break;
        }
        /* Four-legged and caterpillar ACs (the game's second movement
         * handler, VS 0x80085704): their walking animations carry no root
         * motion. A direction pushes the AC that way by the ground boost's
         * acceleration (player block +0x208) up to its top speed (+0x20A),
         * along the facing turned by the direction (0, +-45, +-90, 180,
         * +-135 degrees); with none it is cut to the top speed and slows by
         * a quarter of the acceleration (0x80014790, as in the air). The
         * booster from a stand still jumps; boosting while moving is the
         * ground boost, which uses the same two numbers. */
        /* Modern controls: the boost toggle, a slow ground boost. */
        const int cruising = in.cruise && !in.boost && !ac->drained && ac->energy > 0 && dir && moving;
        /* SP-MODERN on these legs: they walk the same way unless the toggle
         * is cruising or cross jumps from a stand. */
        if (def->drive_walk && !ground_boost && !cruising && !(can_jump && !ac->vx && !ac->vz)) {
            uint8_t loop = ACR_GEN1_ANIM_IDLE;
            if (dir) {
                ac->vx += dx * (int32_t)m->boost_accel / 4096;
                ac->vz += dz * (int32_t)m->boost_accel / 4096;
                limit_length(&ac->vx, &ac->vz, m->boost_max);
                loop = in.move > 0 ? ACR_GEN1_ANIM_WALK : in.move < 0 ? ACR_GEN1_ANIM_BACK
                     : in.strafe < 0 ? ACR_GEN1_ANIM_STRAFE_L : ACR_GEN1_ANIM_STRAFE_R;
            } else {
                limit_length(&ac->vx, &ac->vz, m->boost_max);
                slow_down(&ac->vx, &ac->vz, m->boost_accel / 4 ? m->boost_accel / 4 : 1);
            }
            /* The legs' walking loop shows while it moves (pose only). */
            if (loop == ACR_GEN1_ANIM_IDLE && !ac->vx && !ac->vz) { if (walking(ac)) set_anim(ac, ACR_GEN1_ANIM_IDLE); }
            else if (loop != ACR_GEN1_ANIM_IDLE) { if (ac->anim != loop) set_anim(ac, loop); else ac->anim_frame++; }
            mx = ac->vx;
            mz = ac->vz;
            break;
        }
        if (cruising) {
            const int32_t top = acr_gen1_cruise_top(def);
            if (!ac->vx && !ac->vz) {               /* from a walk: starts at walking pace */
                const int32_t pace = acr_gen1_walk_pace(def);
                ac->vx = (int32_t)((int64_t)dx * pace / 4096);
                ac->vz = (int32_t)((int64_t)dz * pace / 4096);
            }
            ac->vx += dx * (int32_t)m->boost_accel / 4096;
            ac->vz += dz * (int32_t)m->boost_accel / 4096;
            limit_length(&ac->vx, &ac->vz, top);
            ac->coast = ACR_GEN1_BOOST_COAST_TICKS;
            drain = 3;                          /* marker: cruise (a ground boost at CRUISE_PCT) */
            set_anim(ac, ACR_GEN1_ANIM_IDLE);
        } else if (!legged && ground_boost && dir && moving) {
            ac->vx += dx * (int32_t)m->boost_accel / 4096;
            ac->vz += dz * (int32_t)m->boost_accel / 4096;
            limit_length(&ac->vx, &ac->vz, m->boost_max);
            ac->coast = ACR_GEN1_BOOST_COAST_TICKS;   /* measured: 2-3 ticks at full speed */
            drain = 2;                          /* marker: ground boost (half cost) */
            set_anim(ac, ACR_GEN1_ANIM_IDLE);
        } else if (!legged && can_jump && ac->vx == 0 && ac->vz == 0) {
            ac->state = ACR_GEN1_CROUCH;      /* the take-off animation, from the next tick */
            ac->timer = 0;
            set_anim(ac, ACR_GEN1_ANIM_JUMP);
            taking_off = 1;
        } else if (ac->vx || ac->vz) {
            /* Slide: keep full speed a moment, then slow by the boost
             * acceleration a tick. */
            if (ac->coast) --ac->coast;
            else slow_down(&ac->vx, &ac->vz, m->boost_accel);
        } else {
            /* The step under way; when it ends (or none is), the state
             * check. Two legs: the booster held then turns the walk into a
             * boost the way the AC was walking, at that step's pace
             * (picker 0x80083B94: the button, not locked out, not "still
             * held", and a walking animation playing, whatever the stick
             * says); it costs a ground boost from this tick. Otherwise the
             * booster alone jumps, or the pad picks the next step. */
            root_move = 1;
            if (walk_step(ac, &mx, &mz, dual_walk_speed(pad))) {
                const uint8_t way = gb_from_anim(ac->anim);
                if (legged && way && in.boost && !ac->drained && !ac->gb_held && m->boost_accel) {
                    if (def->anim[ac->anim]) gb_start(ac, m, way, (int32_t)ac->step[0].step * 64, (int32_t)ac->step[2].step * 64);
                    else gb_start(ac, m, way, 0, 0);    /* no walk track: boost from a stand */
                    drain = 2;
                } else if (legged && in.boost && !dir && !pad.turn && !ac->gb_held && !ac->soft_stand) {
                    /* Two legs jump on the booster alone (pad decider
                     * 0x80085514-0x80085644): with a direction they walk
                     * and then boost, turning on the spot ignores it, and
                     * so does a booster still held from a boost that ran
                     * out of direction. The take-off animation plays from
                     * the next tick. */
                    ac->state = ACR_GEN1_CROUCH;
                    ac->timer = 0;
                    ac->turn_rate = 0;
                    set_anim(ac, ACR_GEN1_ANIM_JUMP);
                    taking_off = 1;
                } else {
                    walk_pick(ac, def, pad, soft_cancel, legged);
                    if (spot_reversed && ac->turn_spot) ac->span_left = ACR_GEN1_GB_TICKS;   /* a state just entered */
                    if (walking(ac)) walk_lead(ac, &mx, &mz);   /* Dual Analog: what was left over leads into the new step */
                    else ac->walk_acc = 0;
                }
                ac->soft_stand = 0;             /* one state check after the landing */
            }
        }
        if (!ac->gb) {                  /* a boost that just began moves from the next tick */
            mx += ac->vx;
            mz += ac->vz;
        }
        break;
    }
    case ACR_GEN1_CROUCH:
        takeoff_done = takeoff_tick(ac, def, in.modern, &mx, &mz);
        taking_off = 1;
        root_move = 1;
        break;
    case ACR_GEN1_AIR:
        if (ac->liftoff) {                      /* the take-off's rising frames still carry it */
            takeoff_done = takeoff_tick(ac, def, in.modern, &mx, &mz);
            taking_off = 1;
            root_move = 1;
            break;
        }
        if (ac->quick_ticks) {                  /* quick boost: keeps its line, no rise */
            ac->vy += gravity;
            if (ac->vy > fall_max) ac->vy = fall_max;
            mx = ac->vx;
            mz = ac->vz;
            ac->gb_left = 0;
            break;
        }
        /* The move this tick is the one loaded at the last state check
         * (air installer 0x8007B8B0), a tick or two behind the speed. */
        if (!ac->gb_left) air_load(ac, def);
        air_lag = 1;
        {
            const int32_t pct = in.modern ? ACR_GEN1_MODERN_RISE_PCT : 100;
            if (can_rise) {
                ac->vy -= (int32_t)m->rise_accel * pct / 100;
                drain = 1;                      /* marker: rising / air boost */
            } else {
                ac->vy += gravity;
                if (ac->vy > fall_max) ac->vy = fall_max;
            }
            /* Never faster up than the rise's top speed, rising or not
             * (0x8007FCB4): a take-off kick above it is cut on the first
             * tick in the air, so a weak booster also means a low jump. */
            if (ac->vy < -(int32_t)m->rise_max * pct / 100) ac->vy = -(int32_t)m->rise_max * pct / 100;
        }
        /* Steering in the air (VS air handler 0x8007FBAC, direction states
         * 0x41-0x48 from the pad, 0x80085400): any direction held, booster
         * or not, pushes the AC that way by the air acceleration and the
         * speed is then cut to the air top speed. The booster only decides
         * rising or falling. With no direction (or only turning) the speed
         * is first cut to the air top speed, then slows by a quarter of the
         * air acceleration (0x80014790). The arithmetic is the game's: the
         * push rounds down, lengths come from its square root, and after a
         * cut the length counts as the top speed. The direction is the
         * AC's air state, which follows the stick at each state check (a
         * tick or two late), not the stick itself. */
        if (ac->air_dir) {
            const uint16_t a = (uint16_t)((ac->yaw + k_gb_angle[ac->air_dir]) & 4095);
            ac->vx = wrap16(ac->vx + shift_down(acr_gen1_sin(a) * (int32_t)m->air_accel, 12));
            ac->vz = wrap16(ac->vz + shift_down(acr_gen1_cos(a) * (int32_t)m->air_accel, 12));
            const int32_t len = (int32_t)acr_gen1_sqrt0((uint32_t)(ac->vx * ac->vx + ac->vz * ac->vz));
            if ((int32_t)m->air_max < len) {
                ac->vx = wrap16(ac->vx * (int32_t)m->air_max / len);
                ac->vz = wrap16(ac->vz * (int32_t)m->air_max / len);
            }
        } else {
            int32_t len = (int32_t)acr_gen1_sqrt0((uint32_t)(ac->vx * ac->vx + ac->vz * ac->vz));
            if ((int32_t)m->air_max < len) {
                ac->vx = wrap16(ac->vx * (int32_t)m->air_max / len);
                ac->vz = wrap16(ac->vz * (int32_t)m->air_max / len);
                len = (int32_t)m->air_max;
            }
            const int32_t left = len - (int32_t)(m->air_accel >> 2);
            if (left <= 0) { ac->vx = 0; ac->vz = 0; }
            else { ac->vx = wrap16(ac->vx * left / len); ac->vz = wrap16(ac->vz * left / len); }
        }
        mx = (int32_t)ac->gb_mx * 64;
        mz = (int32_t)ac->gb_mz * 64;
        break;
    case ACR_GEN1_LANDING:
        if (ac->timer) --ac->timer;
        if (!ac->timer) {
            ac->state = ACR_GEN1_GROUND;
            ac->soft_stand = ac->landing_soft && !def->landing_guess;
            ac->landing_soft = 0;
            idle_span(ac);
        }
        slow_down(&ac->vx, &ac->vz, m->boost_accel);   /* only the stand-in keeps speed */
        mx = ac->vx;
        mz = ac->vz;
        if (ac->land_drift) {                   /* the move loaded on arrival (touch_down) */
            mx += (int32_t)ac->gb_mx * 64;
            mz += (int32_t)ac->gb_mz * 64;
            --ac->land_drift;
        }
        break;
    }
    /* SP-MODERN: the boost toggle left on always drains, never refills:
     * on the ground (standing, crouching for a jump, landing) at its own
     * rate, in the air (falling or drifting, not rising) at 110 % of it. */
    if (!drain && toggle_on)
        drain = ac->state == ACR_GEN1_AIR ? 6 : 5;   /* marker: the toggle's drain, not moving on it */

moved:
    /* A move made from a speed is cut to 75 a tick on each axis (three
     * quarters of the AC's width, AC object +0x28; VS 0x80054124, which the
     * speed-driven handlers load their step through). The air boost
     * measured 54 a tick, so the air uses the same three-quarter limit, not
     * the half one. An animation's own steps (walking, the take-off) are
     * not cut: some light-leg sets take 99 in one frame of their walk. */
    if (m->axis_step_max && !root_move) {
        const int32_t lim = (int32_t)m->axis_step_max * 64;
        if (mx > lim) mx = lim;
        if (mx < -lim) mx = -lim;
        if (mz > lim) mz = lim;
        if (mz < -lim) mz = -lim;
    }
    /* The jump's take-off animation counts on a frame a tick through the
     * crouch and into the air, as the game's animation player does; the
     * drawing plays it from this and turns to the air poses when it ends. */
    if (ac->anim == ACR_GEN1_ANIM_JUMP && ac->anim_frame < UINT16_MAX) ++ac->anim_frame;
    const int32_t my = air_lag ? (int32_t)ac->gb_my * 64 : ac->vy;
    const int was_air = ac->state == ACR_GEN1_AIR;
    /* A two-tick move cut at the floor plays both its ticks before the AC
     * lands, even where the first already has it down (it still drifts and
     * turns through the second). */
    const int cut_first = air_lag && ac->gb_cut && ac->gb_left > 1;
    const int cut_last = air_lag && ac->gb_cut && ac->gb_left == 1;
    if (def->stage && def->stage->areas) {
        game_stage_tick(ac, def, mx, my, mz, drain == 2 || drain == 3 || ac->gb);
        if (cut_last && ac->state == ACR_GEN1_AIR) {
            const int32_t gap = floor_gap(ac, def);
            if (gap >= 0 && gap <= 1) { ac->y += gap * 64; touch_down(ac, def, 0); }
        }
    } else {
        ac->x += mx;
        ac->z += mz;
        /* The floor under the AC: y = 0 on the open test floor; in an arena the
         * stage's (walls first, then floors; see the step stand-ins). */
        int32_t floor_y = 0;
        int have_floor = 1;
        if (def->stage) stage_move(ac, def, &floor_y, &have_floor);
        if (ac->state == ACR_GEN1_AIR) {
            ac->y += my;
            if (def->stage && ac->vy < 0) {          /* rising into a ceiling */
                int32_t c;
                const int32_t head = ac->y / 64 - ACR_GEN1_HIT_HEIGHT_SIM;
                if (acr_gen1_stage_ceiling(def->stage, ac->x / 64, ac->z / 64, ac->py / 64 - ACR_GEN1_HIT_HEIGHT_SIM, &c) &&
                    head < c) {
                    ac->y = (c + ACR_GEN1_HIT_HEIGHT_SIM) * 64;
                    ac->vy = 0;
                }
            }
            if (have_floor && ac->y >= floor_y && ac->vy >= 0) {          /* touch down */
                ac->y = floor_y;
                if (!cut_first) touch_down(ac, def, (floor_y - ac->py) / 64);
            }
        }
    }
    /* Still in the air: when the loaded move is used up, the next one is
     * loaded from the speed as it now is. Anything else that reached the
     * air this tick loads its first move on its first tick there. */
    if (air_lag && was_air && ac->state == ACR_GEN1_AIR) {
        if (ac->gb_left) --ac->gb_left;
        if (!ac->gb_left) {                     /* the state check */
            ac->air_dir = gb_from_stick(in);
            air_load(ac, def);
        } else if (ac->gb_cut) {
            ac->gb_my = ac->gb_my2;             /* the second half of a move cut at the floor */
        }
    } else if (ac->state == ACR_GEN1_AIR && !was_air && !hop_now && !takeoff_done) {
        ac->gb_left = 0;                        /* off a ledge, a lift-off: no push yet */
        ac->air_dir = ACR_GEN1_GB_NONE;
    }
    /* The take-off animation is over: free flight from the next tick. A
     * boost hop likewise leaves the ground now, its move made. */
    if (takeoff_done && (ac->state == ACR_GEN1_CROUCH || (ac->state == ACR_GEN1_AIR && ac->liftoff))) takeoff_speed(ac);
    if (hop_now && ac->state == ACR_GEN1_GROUND) ac->state = ACR_GEN1_AIR;
    /* Energy (VS engine 0x80082D90): boosting drains, otherwise the
     * generator refills it.
     * - The moving refill is for an AC moving on the ground (walking,
     *   boosting or sliding, and the jump's take-off: movement classes
     *   0x10 and 0xB0); standing, turning on the spot and the air
     *   (not boosting) get the standing refill.
     * - Below the red zone both draining and refilling run at a quarter.
     * - A ground boost costs half.
     * - The refill is added before the cap is checked, so a full bar goes
     *   over by up to one refill for a tick, then back to the capacity.
     * - Running dry locks the booster; the bar then refills at half speed
     *   (with no quarter below the red zone) and the lock lifts only when
     *   it is completely full. */
    const int on_ground = ac->state == ACR_GEN1_GROUND || ac->state == ACR_GEN1_LANDING;
    /* Four legs / caterpillars (0x8007A98C): only driving (class 0xB0 with
     * speed) gets the moving rate; the quad's jump crouch (class 0x10) and
     * turning on the spot get the standing one. */
    const int moving_refill = (taking_off && !def->drive_walk) || (on_ground && (walking(ac) || ac->vx || ac->vz || ac->gb));
    int32_t cost = s->rise_drain;
    int32_t refill = moving_refill ? s->refill_moving : s->refill_standing;
    if (def->full_energy) { ac->energy = s->energy_capacity; ac->drained = 0; return; }   /* Rogue Arena boon */
    if (drain == 4) return;                     /* quick boost burst: paid at the press */
    if (ac->drained) {
        if (ac->energy >= s->energy_capacity) { ac->energy = s->energy_capacity; ac->drained = 0; }
        else ac->energy += refill >> 1;
        return;
    }
    if (ac->energy < s->red_zone) { cost >>= 2; refill >>= 2; }
    if (drain) {
        if (drain >= 2) cost >>= 1;
        else if (drain == 1 && in.modern) cost = cost * ACR_GEN1_MODERN_RISE_EN_PCT / 100;
        if (drain == 3 || drain == 5 || drain == 6) cost = cost * ACR_GEN1_CRUISE_DRAIN_PCT / 100;
        if (drain == 6) cost = cost * ACR_GEN1_CRUISE_AIR_DRAIN_PCT / 100;
        if (ac->energy > cost) ac->energy -= cost;
        else if (def->no_overdrain) ac->energy = 1;
        else { ac->energy = 0; ac->drained = 1; }
    } else if (ac->energy >= s->energy_capacity) {
        ac->energy = s->energy_capacity;
    } else {
        ac->energy += refill;
    }
}

static int32_t lerp32(int32_t a, int32_t b, uint32_t num, uint32_t den) {
    return a + (int32_t)((int64_t)(b - a) * num / den);
}

static void show(acr_gen1_ac *ac, uint32_t num, uint32_t den) {
    if (!den || num >= den) { num = 1; den = 1; }
    ac->show_num = (uint16_t)num;
    ac->show_den = (uint16_t)den;
    ac->sx = lerp32(ac->px, ac->x, num, den);
    ac->sy = lerp32(ac->py, ac->y, num, den);
    ac->sz = lerp32(ac->pz, ac->z, num, den);
    int32_t dyaw = ((int32_t)ac->yaw - (int32_t)ac->pyaw) & 4095;
    if (dyaw >= 2048) dyaw -= 4096;
    ac->syaw = (uint16_t)((ac->pyaw + (int32_t)((int64_t)dyaw * num / den)) & 4095);
}

void acr_gen1_ac_advance(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in,
                         int ticks, uint32_t num, uint32_t den) {
    /* View tilt: L2 up, R2 down, both back to level (rates per Gen 1 tick,
     * moved every step so it stays smooth). */
    const int scaled = def->step_rate && def->gen1_rate;
    const int64_t rn = scaled ? def->gen1_rate : 1, rd = scaled ? def->step_rate : 1;
    if (in.look != 1 && in.look != -1) ac->look_hold = 0;
    if (in.look == 2) {
        const int32_t r = (int32_t)((int64_t)ACR_GEN1_PITCH_LEVEL_RATE * 256 * rn / rd);
        if (ac->pitch_fine > r) ac->pitch_fine -= r;
        else if (ac->pitch_fine < -r) ac->pitch_fine += r;
        else ac->pitch_fine = 0;
    } else if (in.look) {
        const int32_t lim = ACR_GEN1_PITCH_MAX * 256;
        const int pct = dual_look_pct(ac, in, rn, rd);
        ac->pitch_fine += in.look * (int32_t)((int64_t)ACR_GEN1_PITCH_RATE * 256 * rn / rd * pct / 100);
        if (ac->pitch_fine > lim) ac->pitch_fine = lim;
        if (ac->pitch_fine < -lim) ac->pitch_fine = -lim;
    }
    ac->pitch = (int16_t)(ac->pitch_fine / 256);

    if (!in.boost || in.boost_tapped) ac->boost_released = 1;
    if (in.quick) ac->quick_pending = 1;          /* a press between ticks still counts */
    for (int k = 0; k < ticks; ++k) acr_gen1_ac_tick(ac, def, in);
    show(ac, num, den);
}

int acr_gen1_ac_step(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in) {
    const int scaled = def->step_rate && def->gen1_rate;
    const uint32_t rn = scaled ? def->gen1_rate : 1, rd = scaled ? def->step_rate : 1;
    if (ac->phase >= rd) ac->phase = (uint16_t)(rn < rd ? rd - rn : 0);   /* the rate changed */
    uint32_t p = ac->phase + rn;
    const int ticks = (int)(p / rd);
    p %= rd;
    ac->phase = (uint16_t)p;
    acr_gen1_ac_advance(ac, def, in, ticks, scaled ? p : 1, scaled ? rd : 1);
    return ticks;
}

void acr_gen1_ac_shift(acr_gen1_ac *ac, int32_t dx, int32_t dz) {
    ac->x += dx; ac->px += dx; ac->sx += dx;
    ac->z += dz; ac->pz += dz; ac->sz += dz;
}

void acr_gen1_ac_set_yaw(acr_gen1_ac *ac, uint16_t yaw) {
    ac->yaw = ac->pyaw = ac->syaw = (uint16_t)(yaw & 4095);
}
