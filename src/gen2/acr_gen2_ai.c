/* Gen 2 AI: Armored Core 2's arena pilot (acr_gen2_ai.h). Every function
 * names the game's own (SLUS_200.14); docs/research/gen2-arena-ai.md says
 * what each does. Gen 2 PR (project "Gen 2 Research"). */
#include "acr_gen2_ai.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define PI_F      3.14159265f
#define TWO_PI_F  6.28318531f
#define DEG(d)    ((d) * (PI_F / 180.0f))

enum { T_MOVE, T_SPARE, T_TURN, T_BOOST, T_FIRE, T_BLADE };
static const uint32_t timer_bits[6] = { 0x0C50u, 0, 0x00A0u, 0x4000u, 0x8000u, 0x2000u };

/* ---- small helpers ---- */

static uint32_t ai_rand(acr_gen2_ai *ai)   /* newlib rand (0x29E1B8) */
{
    ai->seed = ai->seed * 1103515245u + 12345u;
    return ai->seed & 0x7FFFFFFFu;
}
/* rand() & 0xFFFF over 65536: how every chance is rolled */
static float ai_roll(acr_gen2_ai *ai) { return (float)(ai_rand(ai) & 0xFFFFu) * (1.0f / 65536.0f); }

static float wrap(float a)                 /* 0x130CB0 */
{
    while (a > PI_F) a -= TWO_PI_F;
    while (a < -PI_F) a += TWO_PI_F;
    return a;
}
static float angle_diff(float a, float b) { return wrap(a - b); }   /* 0x130DC0 */
/* 0x130D20: the yaw that faces the direction (x, z) (an AC at yaw a faces
 * (-sin a, -cos a)). */
static float heading(float x, float z)
{   /* atan2f(-x, -z), with the game's own choices at the edges (z = 0, and +pi not -pi) */
    if (z == 0.0f) return x > 0.0f ? -1.5707964f : 1.5707964f;
    const float a = atanf(x / z);
    if (z > 0.0f) return x > 0.0f ? a - 3.1415927f : a + 3.1415927f;
    return a;
}

/* The PS2's FPU has no infinities or NaNs: anything over zero is the
 * largest float, signed by the two signs. A row with a zero width (a test
 * such as "the ammo exactly full") hits this, and the score is then huge. */
static float ps2_div(float n, float d)
{
    if (d == 0.0f) return (signbit(n) != 0) != (signbit(d) != 0) ? -FLT_MAX : FLT_MAX;
    return n / d;
}

float acr_gen2_ai_rise(float x, float a, float b)    /* 0x130A18 */
{
    if (b < 0.0f) b = -b;
    if (a + b < x) return 1.0f;
    if (x < a - b) return 0.0f;
    return ps2_div(x - (a - b), b + b);
}
float acr_gen2_ai_fall(float x, float a, float b)    /* 0x130A80 */
{
    if (b < 0.0f) b = -b;
    if (a + b < x) return 0.0f;
    if (x < a - b) return 1.0f;
    return 1.0f - ps2_div(x - (a - b), b + b);
}
float acr_gen2_ai_peak(float x, float a, float b)    /* 0x130AF0 */
{
    if (b < 0.0f) b = -b;
    const float d = a <= x ? x - a : a - x;
    if (b < d) return 0.0f;
    return 1.0f - ps2_div(d, b);
}
#define RISE acr_gen2_ai_rise
#define FALL acr_gen2_ai_fall
#define PEAK acr_gen2_ai_peak

static float stay_bonus(int32_t frames, int32_t longest)   /* 0x130B78 */
{
    if (frames >= longest || longest <= 0) return 1.0f;
    return 1.0f + sqrtf((float)(longest - frames) / (float)longest);
}

/* 0x130BF8: which sides of the box (max, min), widened by m, pos is beyond. */
static int outside(const float p[3], const float mx[3], const float mn[3], float m)
{
    int b = 0;
    if (p[0] < mn[0] - m) b |= 1;
    if (mx[0] + m < p[0]) b |= 2;
    if (p[2] < mn[2] - m) b |= 4;
    if (mx[2] + m < p[2]) b |= 8;
    return b;
}

/* n x (n + 1) / 2 frames of a constant pull: the jump arc's checks. */
static float arc(float v, float g)
{
    if (g == 0.0f) return 0.0f;
    const int n = (int)(v / g);
    return v * (float)n - g * (float)n * (float)(n + 1) * 0.5f;
}

static const uint8_t *P(const acr_gen2_ai *ai, int off) { return ai->pilot + off; }
static int16_t s16(const uint8_t *p) { return (int16_t)(p[0] | (p[1] << 8)); }
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static float share(int32_t a, int32_t b) { return b > 0 ? (float)a / (float)b : 0.0f; }

/* ---- button timers (0x1349D0, 0x134B00, 0x134C18, 0x134C80) ---- */

static void timer_init(acr_gen2_ai_timer *t, uint8_t delay, uint8_t hold)
{
    memset(t, 0, sizeof *t);
    t->delay = delay;
    t->hold = hold;
}

static void timer_push(acr_gen2_ai_timer *t, uint16_t bits)
{
    if (t->ring_bits[t->wr] == bits) { ++t->ring_n[t->wr]; return; }
    t->wr = (uint8_t)((t->wr + 1) & 7);
    t->ring_n[t->wr] = 1;
    t->ring_bits[t->wr] = bits;
}

static void timer_in(acr_gen2_ai_timer *t, uint16_t bits)
{
    uint16_t out = bits;
    switch (t->state) {
    case 0:
        if (!bits) break;
        if (t->delay == 0) { t->pending = bits; t->state = 2; t->count = 0; }
        else { t->pending = bits; t->state = 1; t->count = t->delay; out = 0; }
        break;
    case 1:
        out = 0;
        if (t->count == 0) { t->state = 2; out = t->pending; }
        break;
    case 2:
        if (bits == t->pending) break;
        if (t->hold) { t->count = t->hold; t->state = 3; out = t->pending; }
        else { t->state = 0; t->pending = 0; t->count = 0; }
        break;
    case 3:
        if (t->count) out = t->pending;
        else { t->state = 0; t->pending = 0; out = 0; }
        break;
    }
    timer_push(t, out);
    if (t->count) --t->count;
}

static uint16_t timer_out(acr_gen2_ai_timer *t)
{   /* the read end moves on once its count runs out, even past the write end */
    const uint16_t bits = t->ring_bits[t->rd];
    t->ring_n[t->rd] = (uint16_t)(t->ring_n[t->rd] - 1);
    if ((int16_t)t->ring_n[t->rd] <= 0) t->rd = (uint8_t)((t->rd + 1) & 7);
    return bits;
}

/* 0x131560: a press is queued or showing: the write end, then from the read
 * end on (all 8 when the two meet). */
static int timer_busy(const acr_gen2_ai_timer *t)
{
    if (t->ring_bits[t->wr] && t->ring_n[t->wr]) return 1;
    unsigned i = t->rd;
    do {
        if (t->ring_n[i] && t->ring_bits[i]) return 1;
        i = (i + 1) & 7;
    } while (i != t->wr);
    return 0;
}

/* ---- turning and aiming ---- */

/* 0x133910 / 0x1315F0: the angle a turn covers held n frames from the
 * speed v, then let go until it stops. */
static float turn_reach(float v, int n, float accel, float max)
{
    float a = 0.0f;
    for (int k = 0; k < n; ++k) { v += accel; if (v > max) v = max; a += v; }
    while (v > 0.0f) { v -= accel; if (v < 0.0f) v = 0.0f; a += v; }
    return a;
}

static float turn_end(const acr_gen2_ai_unit *s, float need, int n)
{   /* 0x1315F0: the yaw the AC ends at if it holds the turn n frames, then lets go */
    float v = (s->state || s->airborne) ? s->yaw_speed : 0.0f, yaw = s->yaw;
    const float acc = s->turn_accel, mx = s->turn_max;
    for (int k = 0; k < n; ++k) {
        if (need > 0.0f) { v += acc; if (v > mx) v = mx; }
        else             { v -= acc; if (v < -mx) v = -mx; }
        yaw += v;
    }
    if (v > 0.0f) while (acc < v) { v -= acc; yaw += v; }
    else          while (v < -acc) { v += acc; yaw += v; }
    return wrap(yaw);
}

/* 0x131370: turn toward a heading. The AI presses the turn only if holding it
 * leaves the AC facing nearer the target (the game checks against the target's
 * bearing, not the heading asked for), and then only past the turn zones. */
static void turn_to(acr_gen2_ai *ai, const acr_gen2_ai_world *w, float want)
{
    const acr_gen2_ai_unit *s = &w->self;
    const float need = wrap(want - s->yaw);
    const float left = angle_diff(ai->bearing, turn_end(s, need, ai->timer[T_TURN].hold + 1));
    if (fabsf(left) >= fabsf(need)) return;
    int press = 0;
    if (left * need >= 0.0f && fabsf(need) >= ai->turn_zone[1]) press = 1;
    else if (!timer_busy(&ai->timer[T_TURN]) && fabsf(need) >= ai->turn_zone[0]) press = 1;
    if (press) ai->pad |= need > 0.0f ? ACR_GEN2_PAD_TURN_R : ACR_GEN2_PAD_TURN_L;
}

/* 0x1317E8: face the target and tilt the view toward it (L2 / R2), stopping
 * the tilt in time (the look table at 0x4299C8). */
static void aim(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    static const float accel = 0.00136f, dec = 0.009f, max = 0.027f;
    turn_to(ai, w, ai->bearing);
    const float d = angle_diff(ai->pitch_to, w->self.pitch);
    float r = d >= 0.0f ? w->self.pitch_speed : -w->self.pitch_speed;
    if (r < -accel) return;
    r += accel;
    if (r > max) r = max;
    const float stop = arc(r, dec) + r;   /* how far the view tilts on if let go now */
    if (d >= 0.0f ? stop < ai->rel_pitch : ai->rel_pitch < -stop)
        ai->pad |= d >= 0.0f ? ACR_GEN2_PAD_LOOK_UP : ACR_GEN2_PAD_LOOK_DOWN;
}

/* ---- moving ---- */

/* 0x130F48: toward a heading without turning: one of 8 sectors. */
static void move_dir(acr_gen2_ai *ai, const acr_gen2_ai_world *w, float h)
{
    const float d = angle_diff(h, w->self.yaw);
    uint32_t b;
    if (d < DEG(-157.5f)) b = 0x40;
    else if (d < DEG(-112.5f)) b = 0x440;
    else if (d < DEG(-67.5f)) b = 0x400;
    else if (d < DEG(-22.5f)) b = 0x410;
    else if (d < DEG(22.5f)) b = 0x10;
    else if (d < DEG(67.5f)) b = 0x810;
    else if (d < DEG(112.5f)) b = 0x800;
    else if (d < DEG(157.5f)) b = 0x840;
    else b = 0x40;
    ai->pad |= b;
}

/* 0x131060: toward a point, if it is more than sqrt 3 away on the ground. */
static void move_to(acr_gen2_ai *ai, const acr_gen2_ai_world *w, const float p[3])
{
    const float dx = p[0] - w->self.pos[0], dz = p[2] - w->self.pos[2];
    if (dx * dx + dz * dz < 3.0f) return;
    move_dir(ai, w, heading(dx, dz));
}

static int on_legs(const acr_gen2_ai_unit *u) { return u->leg_kind == 0 || u->leg_kind == 3; }

static void ob_off(acr_gen2_ai *ai, const acr_gen2_ai_world *w)   /* the tail of the ways */
{
    if (w->self.state == 16 && !(ai->pad_prev & ACR_GEN2_PAD_OB)) ai->pad |= ACR_GEN2_PAD_OB;
}

static void way_walk(acr_gen2_ai *ai, const acr_gen2_ai_world *w) { ob_off(ai, w); }   /* 0x1310C8 */

static void way_dash(acr_gen2_ai *ai, const acr_gen2_ai_world *w)   /* 0x131100 */
{
    if (on_legs(&w->self) && (ai->pad & 0x0C50u) && w->self.state != 8) ai->pad |= ACR_GEN2_PAD_BOOST;
    ob_off(ai, w);
}

static void way_jump(acr_gen2_ai *ai, const acr_gen2_ai_world *w)   /* 0x131290 */
{
    ai->pad |= ACR_GEN2_PAD_BOOST;
    if (on_legs(&w->self)) {
        if (w->self.state == 5) {
            if (ai->pad_prev & ACR_GEN2_PAD_BOOST) ai->pad &= ~ACR_GEN2_PAD_BOOST;
        } else if (w->self.state != 8) {
            ai->pad &= ~0x0CF0u;
        }
    }
    ob_off(ai, w);
}

static void way_ob(acr_gen2_ai *ai, const acr_gen2_ai_world *w)     /* 0x131338 */
{
    if (w->self.state != 16 && !(ai->pad_prev & ACR_GEN2_PAD_OB)) ai->pad |= ACR_GEN2_PAD_OB;
}

/* 0x131F80: falling, and the fall would not stay clear of the ground. */
static int falling_short(const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    if (!s->airborne || s->vel[1] <= 0.0f || (s->build_flags & 0x400000u)) return 0;
    return s->ground_y - s->pos[1] < arc(s->vel[1], s->gravity);
}

/* 0x131BF0: how to get there: four ways scored, the best pressed. mode
 * bit 0: the height preference's wide form; bit 1: no extra reserve. */
static void ways(acr_gen2_ai *ai, const acr_gen2_ai_world *w, const acr_gen2_ai_beh *b, int mode)
{
    const acr_gen2_ai_unit *s = &w->self;
    if (s->charging || s->stun > 0) return;
    float w0 = b->way[0], w1 = b->way[1], w2 = b->way[2], w3 = b->way[3];
    if (falling_short(w) && s->energy > s->red_zone / 2) way_jump(ai, w);
    const int32_t step = s->refill;
    int32_t res = s->energy_max / 2;
    if (!(mode & 2)) {
        if (ai->range_target < ai->dist) res += step;
        const float a = ai->from_target;
        if (a >= 0.0f ? a < DEG(90.0f) : -a < DEG(90.0f)) res += step;
        if (s->energy < step) res += 2 * step;
        if (s->pilot_kind <= 5) res += step;
        const acr_gen2_ai_weapon *cw = s->current < s->weapons ? &s->w[s->current] : NULL;
        if (cw && cw->ammo && cw->energy) res += 2 * cw->cost;
        if (res > s->energy_max) res = s->energy_max;
    }
    if (on_legs(s)) {
        if (s->state == 8 || s->state == 5) res -= 2 * step;
    } else {
        w2 = 0.0f;
        if (s->state == 8) res -= 2 * step;
    }
    if (ai->pad & ACR_GEN2_PAD_BACK) w3 = 0.0f;
    if (outside(s->pos, w->in_max, w->in_min, -50.0f)) w3 = 0.0f;
    const float e = RISE((float)s->energy, (float)res, (float)s->red_zone);
    const float h = (mode & 1) ? ai->height_pref2 : ai->height_pref;
    float sc[4];
    sc[0] = ai->drift[0] * w0;
    sc[1] = ai->drift[1] * w1 * e;
    sc[2] = ai->drift[2] * w2 * e * RISE(-ai->d[1], h, h * 0.25f);
    sc[3] = ai->drift[3] * w3 * e;
    int best = 0;
    float top = 0.0f;
    for (int k = 0; k < 4; ++k) if (top < sc[k]) { top = sc[k]; best = k; }
    switch (best) {
    case 0: way_walk(ai, w); break;
    case 1: way_dash(ai, w); break;
    case 2: way_jump(ai, w); break;
    default: way_ob(ai, w); break;
    }
}

/* ---- the behaviours (table 0x3C7868) ---- */

static void strafe_by(acr_gen2_ai *ai, float a)   /* L1 for a >= 0, else R1, replacing any */
{
    ai->pad &= ~0x0C00u;
    ai->pad |= a >= 0.0f ? ACR_GEN2_PAD_LEFT : ACR_GEN2_PAD_RIGHT;
}

static const float *hist_now(const acr_gen2_ai *ai, float *yaw)
{
    const unsigned r = (ai->hist_w + ai->reaction) & 63;
    *yaw = ai->hist_yaw[r];
    return ai->hist_pos[r];
}

static float area_score(const acr_gen2_ai *ai, const acr_gen2_ai_world *w)   /* 0x134DC8 */
{
    float imx[3], imn[3], omx[3], omn[3];
    const float m = w->self.state == 16 ? 30.0f : 0.0f;
    for (int k = 0; k < 3; ++k) {
        imx[k] = w->in_max[k] + m; imn[k] = w->in_min[k] - m;
        omx[k] = w->out_max[k] + m; omn[k] = w->out_min[k] - m;
    }
    (void)ai;
    const float *p = w->self.pos;
    float best = 0.0f;
    for (int ax = 0; ax < 3; ax += 2) {
        float x = 0.0f;
        if (p[ax] < imn[ax] && omn[ax] < imn[ax]) x = (imn[ax] - p[ax]) / (imn[ax] - omn[ax]);
        if (imx[ax] < p[ax] && imx[ax] < omx[ax]) x = (p[ax] - imx[ax]) / (omx[ax] - imx[ax]);
        if (x > best) best = x;
    }
    return 2.0f * (best > 1.0f ? 1.0f : best);
}

static float beh_score(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_beh *b, int current)
{
    const acr_gen2_ai_unit *s = &w->self, *t = &w->target;
    switch (b->id) {
    case 1: case 11:
        return area_score(ai, w);
    case 2: {   /* ROUND REAR 0x135170 */
        const float m = ai->drift[0] < ai->drift[1] ? ai->drift[1] : ai->drift[0];
        return m * (1.0f - fabsf(ai->from_target) / PI_F);
    }
    case 3:     /* FLY REAR 0x135350 */
        return ai->drift[2] * (1.0f - fabsf(ai->from_target) / PI_F);
    case 4:     /* BACK RANGE 0x135558 */
        return 0.75f * FALL(ai->ground_dist, ai->pref, ai->pref * 0.6f);
    case 5:     /* ROUND HOPPING 0x135680 */
        if (!on_legs(s)) return 0.0f;
        if (s->energy < s->energy_max / 4 && -10.0f < s->pos[1] - s->ground_y) return 1.0f;
        return 0.5f;
    case 6:     /* BOOST CHARGE 0x1358F8 */
        if (w->line_clear && fabsf(ai->from_target_pitch) < b->f[0] && fabsf(ai->from_target) < b->f[1] &&
            ai->dist < ai->range_target)
            return 0.0f;
        return FALL(ai->energy_share, b->f[2], b->f[3]);
    case 7: {   /* FINAL ATTACK 0x1359E0 / 0x135A90 */
        float e = current ? RISE(ai->energy_share, 0.5f, 0.4f) * FALL(t->ground_y - t->pos[1], 10.0f, 40.0f)
                          : RISE(ai->energy_share, 0.5f, 0.3f);
        if (b->flag || t->charging || t->stun > 0) return e;
        const acr_gen2_ai_weapon *cw = s->current < s->weapons ? &s->w[s->current] : NULL;
        if (!cw) return e;
        const float tenth = (float)cw->ammo_max * 0.1f;
        return e * FALL((float)cw->ammo, tenth, tenth);
    }
    case 8:     /* FLYING BLADE 0x135C10 / 0x135C88 (that one also takes the caller's
                 * weight, which the pick multiplies in again) */
        if (current) return b->weight * RISE(ai->energy_share, 0.4f, 0.2f) * FALL(ai->ground_dist, 210.0f, 60.0f);
        return RISE(t->ground_y - t->pos[1], 10.0f, 10.0f) * RISE(ai->energy_share, 0.4f, 0.2f) *
               FALL(ai->ground_dist, 150.0f, 60.0f);
    case 9:     /* OBOO ATTACK 0x1362E0 / 0x136360 */
        if (current) {
            if (ai->energy_share <= b->f[4]) return 0.0f;
            if (ai->frames > 120 && s->state != 16) return 0.0f;
            if (fabsf(ai->rel_yaw) > b->f[7]) return 0.0f;
            return 999.0f;
        }
        if (ai->ground_dist < b->f[5] || !w->line_clear) return 0.0f;
        return RISE(ai->energy_share, b->f[2], b->f[3]) * FALL(ai->rel_yaw, b->f[0], b->f[1]);
    case 10: {  /* AIR STOP 0x136758 / 0x136800 */
        if (current) {
            if (ai->frames > 120) {
                if (!s->airborne) return 0.0f;
            } else if (b->step != 2) {
                return 999.0f;
            }
            return RISE(ai->energy_share, b->f[2], b->f[3]) * PEAK(ai->ground_dist, b->f[4], b->f[5]);
        }
        const float gap = ai->d[1];
        if (gap + s->headroom < s->height + b->f[6] + 5.0f) return 0.0f;
        if (b->f[6] < gap) return 0.0f;
        return RISE(ai->energy_share, b->f[0], b->f[1]) * PEAK(ai->ground_dist, b->f[4], b->f[5]);
    }
    default:
        return 0.0f;
    }
}

/* The validity tests (0x134CE8 / 0x134D60): moving at least 0.5 a frame. */
static int beh_valid(const acr_gen2_ai_beh *b, const acr_gen2_ai_world *w)
{
    const float *p = w->self.pos, *q = w->self.prev;
    const float dx = p[0] - q[0], dy = p[1] - q[1], dz = p[2] - q[2];
    switch (b->id) {
    case 1: case 3: case 6: case 7: case 8: case 12:
        return sqrtf(dx * dx + dy * dy + dz * dz) >= 0.5f;
    case 2: case 4: case 5:
        return sqrtf(dx * dx + dz * dz) >= 0.5f;
    default:
        return -1;   /* no test */
    }
}

/* 0x1311D8: keep rising while the arc would stay under h above the target. */
static void hover_at(acr_gen2_ai *ai, const acr_gen2_ai_world *w, float h)
{
    const acr_gen2_ai_unit *s = &w->self;
    const float gap = s->pos[1] - w->target.pos[1] + h;
    if (-gap < arc(s->vel[1], s->gravity)) way_jump(ai, w);
}

/* 0x131178: take off (the booster) when the build can. */
static void take_off(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    if ((w->self.build_flags & 0x10000u) && !w->self.airborne && !timer_busy(&ai->timer[T_MOVE]))
        ai->pad |= ACR_GEN2_PAD_BOOST;
}

static void beh_act(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_beh *b)
{
    const acr_gen2_ai_unit *s = &w->self, *t = &w->target;
    float goal[3], yaw;
    const float *tp;
    switch (b->id) {
    case 1: case 11:   /* RETURN REGION 0x1350F0 */
        aim(ai, w);
        for (int k = 0; k < 3; ++k) goal[k] = (w->in_max[k] + w->in_min[k]) * 0.5f;
        move_to(ai, w, goal);
        ways(ai, w, b, 1);
        break;
    case 2: {          /* ROUND REAR 0x1351F0 */
        aim(ai, w);
        if (b->step == 0) { b->i[0] = 120; b->step = 1; }
        if (--b->i[0] < 0) {
            b->i[0] = 0;
            if (ai->stuck > ai->timer[T_MOVE].hold + 10) { b->f[0] = -b->f[0]; b->i[0] = 120; }
            else b->f[0] = ai->from_target >= 0.0f ? -1.0f : 1.0f;
        }
        tp = hist_now(ai, &yaw);
        const float a = wrap(yaw + b->f[0] * DEG(100.0f));
        goal[0] = tp[0] + sinf(a) * ai->pref; goal[1] = tp[1]; goal[2] = tp[2] + cosf(a) * ai->pref;
        move_to(ai, w, goal);
        ways(ai, w, b, 0);
        break;
    }
    case 3: {          /* FLY REAR 0x1353B8 */
        aim(ai, w);
        tp = hist_now(ai, &yaw);
        goal[0] = tp[0] + sinf(yaw) * ai->pref; goal[1] = tp[1]; goal[2] = tp[2] + cosf(yaw) * ai->pref;
        move_to(ai, w, goal);
        if (ai->dist < ai->range_target && fabsf(ai->from_target) < DEG(30.0f) &&
            fabsf(ai->from_target_pitch) < DEG(30.0f))
            strafe_by(ai, ai->from_target);
        acr_gen2_ai_beh tmp = *b;
        tmp.way[2] *= FALL(ai->from_target, DEG(10.0f), DEG(5.0f));
        ways(ai, w, &tmp, 0);
        break;
    }
    case 4:            /* BACK RANGE 0x135590 */
        aim(ai, w);
        if (ai->dist <= ai->pref) ai->flags |= 1u;
        if (ai_rand(ai) % 60u == 0) {
            if (ai->ground_dist < ai->pref) ai->pad |= ACR_GEN2_PAD_BACK;
            else ai->pad |= ai->from_target < 0.0f ? ACR_GEN2_PAD_LEFT : ACR_GEN2_PAD_RIGHT;
        } else {
            ai->pad = (ai->pad & ~0x0C50u) | (ai->pad_prev & 0x0C50u);
        }
        ways(ai, w, b, 1);
        break;
    case 5:            /* ROUND HOPPING 0x1356F8 */
        if (b->step == 0) { b->i[0] = 0; b->f[2] = ai->rel_yaw > 0.0f ? -1.0f : 1.0f; ++b->step; }
        aim(ai, w);
        if (ai->pref + 1.0f < ai->ground_dist) ai->pad |= ACR_GEN2_PAD_FWD;
        else if (ai->ground_dist < ai->pref - 1.0f) ai->pad |= ACR_GEN2_PAD_BACK;
        ai->pad |= ai->from_target < 0.0f ? ACR_GEN2_PAD_RIGHT : ACR_GEN2_PAD_LEFT;
        if (s->state != 8) {
            if (b->i[0] == 0) {
                ai->pad |= ACR_GEN2_PAD_BOOST;
                if (s->state == 5) b->i[0] = 20;
            } else if (--b->i[0] > 0) {
                ai->pad |= ACR_GEN2_PAD_BOOST;
            }
        }
        break;
    case 6:            /* BOOST CHARGE 0x1359D8 */
        aim(ai, w);
        break;
    case 7:            /* FINAL ATTACK 0x135B68 */
        ai->flags |= 1u;
        aim(ai, w);
        move_to(ai, w, t->pos);
        if (ai->dist < ai->range_target && t->target_set) strafe_by(ai, ai->from_target);
        ways(ai, w, b, 0);
        break;
    case 8: {          /* FLYING BLADE 0x135CE0 */
        ai->flags |= 2u;
        aim(ai, w);
        const float ry = ai->rel_yaw;
        if (fabsf(ry) < DEG(135.0f)) {
            ai->pad |= ACR_GEN2_PAD_FWD;
            if (fabsf(ry) < DEG(90.0f)) {
                if (DEG(10.0f) < ry) { ai->pad &= ~ACR_GEN2_PAD_RIGHT; ai->pad |= ACR_GEN2_PAD_LEFT; }
                else if (ry < DEG(-10.0f)) { ai->pad &= ~ACR_GEN2_PAD_LEFT; ai->pad |= ACR_GEN2_PAD_RIGHT; }
            }
        } else {
            ai->pad |= ACR_GEN2_PAD_BACK;
        }
        if (ai->dist < ai->range_target && t->target_set) strafe_by(ai, ai->from_target);
        if (s->vel[1] > 0.0f) {
            const float gap = s->pos[1] - t->pos[1] + 10.0f;
            if (ai->height_pref < t->pos[1] && s->energy > 2 * s->blade_cost && -gap < arc(s->vel[1], s->gravity) &&
                s->energy > s->red_zone / 2)
                way_jump(ai, w);
        } else if (ai->dist < 100.0f && t->pos[1] - 10.0f < s->pos[1] && s->energy > 2 * s->blade_cost) {
            way_jump(ai, w);
        }
        if (s->energy > s->blade_cost && ai->dist < 50.0f && fabsf(ai->d[1]) < 5.0f && fabsf(ry) < DEG(20.0f))
            ai->pad |= ACR_GEN2_PAD_BLADE;
        break;
    }
    case 9:            /* OBOO ATTACK 0x136428 */
        ai->flags |= 2u;
        ai->pad |= ACR_GEN2_PAD_FWD;
        if (fabsf(ai->from_target) < DEG(3.0f)) strafe_by(ai, ai->from_target);
        aim(ai, w);
        switch (b->step) {
        case 0:
            if (s->state == 16) b->step = 2;
            else { ai->pad |= ACR_GEN2_PAD_OB; b->step = 1; }
            break;
        case 1:
            if (s->state == 16) { ai->pad &= ~0x0C00u; b->step = 2; }
            break;
        case 2:
            if (ai->ground_dist < 20.0f) ai->pad |= ACR_GEN2_PAD_BLADE;
            break;
        case 3:
            if (s->state == 16) ai->pad |= ACR_GEN2_PAD_OB;
            break;
        }
        break;
    case 10:           /* AIR STOP 0x1368A0 */
        aim(ai, w);
        if (s->airborne) b->step = 2;
        if (b->step == 0) {
            if (s->build_flags & 0x10000u) {
                if (s->state == 7) b->step = 1;
                else take_off(ai, w);
            } else {
                b->step = 2;
            }
        } else if (b->step == 2) {
            hover_at(ai, w, b->f[6]);
        }
        break;
    default:
        break;
    }
}

/* A behaviour's own numbers from its init (0x135838, 0x1360C0, 0x136660),
 * the defaults filling a record whose byte +1 is 0. */
static void beh_init(acr_gen2_ai_beh *b, const uint8_t *r)
{
    uint8_t p[16];
    memcpy(p, r + 0x1C, 16);
    const int fill = r[1] == 0;
    switch (b->id) {
    case 6:
        if (fill) { p[0] = 45; p[1] = 45; p[2] = 60; p[3] = 30; }
        b->f[1] = DEG((float)p[0]);
        b->f[0] = DEG((float)p[1]);
        b->f[2] = (float)p[2] / 100.0f;
        b->f[3] = (float)p[3] / 100.0f;
        break;
    case 9: {
        int16_t dist = (int16_t)(p[8] | (p[9] << 8)), f6 = (int16_t)(p[10] | (p[11] << 8));
        if (fill) { p[0] = 5; p[1] = 20; p[2] = 60; p[3] = 60; p[4] = 20; dist = 200; f6 = 0; }
        b->f[0] = DEG((float)p[0]);
        b->f[1] = DEG((float)p[1]);
        b->f[7] = DEG((float)p[2]);
        b->f[2] = (float)p[3] / 100.0f;
        b->f[3] = (float)p[4] / 100.0f;
        b->f[4] = b->f[2] - b->f[3];
        if (b->f[4] < 0.01f) b->f[4] = 0.01f;
        b->f[5] = (float)dist;
        b->f[6] = (float)f6;
        break;
    }
    case 10: {
        int16_t d = (int16_t)(p[8] | (p[9] << 8)), wdt = (int16_t)(p[10] | (p[11] << 8)),
                h = (int16_t)(p[12] | (p[13] << 8));
        if (fill) { p[0] = 70; p[1] = 20; p[2] = 30; p[3] = 10; d = 150; wdt = 10; h = 50; }
        for (int k = 0; k < 4; ++k) b->f[k] = (float)p[k] / 100.0f;
        b->f[4] = (float)d;
        b->f[5] = (float)wdt;
        b->f[6] = (float)h;
        break;
    }
    default:
        break;
    }
}

/* 0x136FC8: behaviour slot row[0] set up for a weapon-table row. */
static int beh_from_row(acr_gen2_ai *ai, acr_gen2_ai_beh *b, const uint8_t *row)
{
    memset(b, 0, sizeof *b);
    const uint8_t *r = P(ai, (row[0] & 31) * 0x40);
    if (r[0] == 0) return 0;
    uint8_t rw[16];
    memcpy(rw, row, 16);
    if (r[0] == 1) { rw[2] = 0; rw[3] = 100; rw[1] = 100; }
    b->id = r[0];
    b->slot = row[0] & 31;
    b->weight = b->cap = (float)rw[1] / 100.0f;
    b->floor_ = (float)rw[2] / 100.0f;
    b->w18 = (float)rw[3] / 100.0f;
    b->shortest = u16(rw + 4);
    b->longest = u16(rw + 6);
    for (int k = 0; k < 4; ++k) {
        b->way[k] = (float)r[4 + k] / 100.0f;
        /* (0x136FC8 leaves +0x2C.. at 0: a weapon's behaviours do not drift) */
        b->drift[k] = 0.0f;
    }
    if (r[0] == 3) b->way[2] = 1.0f;   /* FLY REAR: byte +6 forced to 100 */
    memcpy(b->cond[0], rw + 8, 4);
    memcpy(b->cond[1], rw + 12, 4);
    beh_init(b, r);
    return 1;
}

/* The row's two tests (0x136F60 ammo, 0x136FA0 AP; 0x136ED8). */
static float cond(const uint8_t c[4], int32_t v, int32_t max)
{   /* the bounds are shares of max (byte / 100), compared in whole units like the game */
    if (!c[0]) return 1.0f;
    const float a = (float)(max * c[2]) / 100.0f, b = (float)(max * c[3]) / 100.0f;
    return (int8_t)c[1] ? FALL((float)v, a, b) : RISE((float)v, a, b);
}

/* 0x132068: the behaviour with the best score. */
static void pick_behaviour(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    const acr_gen2_ai_weapon *pw = ai->pick < s->weapons ? &s->w[ai->pick] : NULL;
    int best = 0;
    float top = 0.0f;
    for (int k = 0; k < ai->behs; ++k) {
        acr_gen2_ai_beh *b = &ai->beh[k];
        const int cur = k == ai->cur;
        float sc = b->weight * beh_score(ai, w, b, cur);
        sc *= cond(b->cond[0], pw ? pw->ammo : 0, pw ? pw->ammo_max : 0) * cond(b->cond[1], s->ap, s->ap_max);
        if (cur) {
            sc *= stay_bonus(ai->frames, ai->cur_long);
            const int v = beh_valid(b, w);
            if (v == 0) {
                if (++ai->stuck >= 31) sc *= FALL((float)ai->stuck, 60.0f, 30.0f);
            } else if (v == 1) {
                ai->stuck = 0;
            }
        }
        if (top < sc) { top = sc; best = k; }
    }
    if (best != ai->cur) {
        const uint8_t id = ai->beh[best].id;
        if (id == 1 || id == 11) ai->frames = ai->cur_long;
        if (ai->cur >= 0 && ai->frames < ai->cur_short) { ++ai->frames; return; }
        acr_gen2_ai_beh *b = &ai->beh[best];
        ai->cur = best;
        ai->cur_short = b->shortest;
        ai->cur_long = b->longest;
        ai->frames = 0;
        b->step = 0;
        b->count = 0;
        for (int k = 0; k < 4; ++k) { ai->drift[k] = b->way[k]; ai->step[k] = b->drift[k]; }
        ai->stuck = 0;
    } else {
        ++ai->frames;
    }
}

/* ---- weapons ---- */

static int style_of(const acr_gen2_ai_weapon *x)   /* 0x138950 */
{
    if (x->type == 3) {
        switch (x->row) {
        case 0x74: case 0x75: return 4;
        case 0x76: return 5;
        case 0x77: return 6;
        case 0x78: case 0x79: return 7;
        default: return 8;
        }
    }
    return x->cls == 1 ? 2 : x->cls == 2 ? 3 : 1;
}

static int table_of(uint8_t type)
{
    static const uint8_t t[7] = { 0, 1, 2, 3, 1, 2, 0 };
    return type < 7 ? t[type] : 0;
}

static const uint8_t *wtable(const acr_gen2_ai *ai, int t) { return P(ai, 0x800 + t * 0x500); }

/* 0x1386F0: a weapon's AI from its table's header. */
static void wpn_init(acr_gen2_ai *ai, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    memset(x, 0, sizeof *x);
    x->table = (uint8_t)table_of(sl->type);
    const uint8_t *h = wtable(ai, x->table) + 0x400;
    x->style = h[0] ? h[0] : (uint8_t)style_of(sl);
    const uint8_t lo = h[2], hi = h[3] < h[2] ? h[2] : h[3];
    const uint16_t sh = u16(h + 4), lg = u16(h + 6) < sh ? sh : u16(h + 6);
    x->base = (float)h[1] / 100.0f;
    x->floor_ = (float)lo / 100.0f;
    x->ceil = (float)hi / 100.0f;
    x->lock_chance = (float)h[8] / 100.0f;
    x->free_chance = (float)h[0xE] / 100.0f;
    x->cone[0] = h[0xC] ? h[0xC] : 30;
    x->cone[1] = h[0xD] ? h[0xD] : 30;
    x->hit_gain = (float)(int8_t)h[9] / 100.0f;
    x->pref = (float)u16(h + 0xA);
    if (x->pref == 0.0f) x->pref = sl->range * 0.75f;
    if (sl->range * 0.9f < x->pref) x->pref = sl->range * 0.9f;
    x->shortest = sh;
    x->longest = lg;
    if (x->lock_chance < 1.0f && sl->reload) x->lock_chance = 2.0f * x->lock_chance / (float)sl->reload;
    if (x->free_chance < 1.0f && sl->reload) x->free_chance = 2.0f * x->free_chance / (float)sl->reload;
    if (x->style == 2) x->s[2] = sl->max_locks;                       /* 0x137A58 */
    if (x->style == 3) x->standing = (ai->build_flags & 0x20000u) != 0;   /* 0x138000 */
}

static int usable(const acr_gen2_ai_weapon *x, const acr_gen2_ai_unit *s)   /* 0x132548 */
{
    if (x->type == 5 || x->ammo == 0) return 0;
    if (x->energy && (s->charging || s->stun > 0)) return 0;
    return 1;
}

/* 0x137368: best at 3/4 of the weapon's range. */
static float gun_score(const acr_gen2_ai *ai, const acr_gen2_ai_weapon *sl)
{
    const float r = sl->range * 0.75f;
    const float a = 0.25f + 0.5f * FALL(ai->dist, r, 50.0f), b = PEAK(ai->dist, r, 100.0f);
    return a + b - a * b;
}

static float style_score(const acr_gen2_ai *ai, const acr_gen2_ai_world *w, const acr_gen2_ai_wpn *x,
                         const acr_gen2_ai_weapon *sl)
{
    switch (x->style) {
    case 0: return 1.0f;
    case 1: {
        float g = gun_score(ai, sl);
        if (sl->row == 0x4B) g *= FALL((float)w->self.jammed, 120.0f, 120.0f);
        return g;
    }
    case 2:
        if (w->self.jammed || w->target.missile_out) return 0.0f;
        if (sl->row == 0x47) return FALL(ai->dist, sl->range, sl->range);
        return RISE(ai->dist, 100.0f, 50.0f);
    case 4: return RISE(ai->from_target, DEG(10.0f), DEG(5.0f)) * gun_score(ai, sl);
    default: return gun_score(ai, sl);
    }
}

/* 0x1325A8: the weapon picked: the behaviours on offer are its table's. */
static void use_weapon(acr_gen2_ai *ai, int i)
{
    ai->pick = (uint8_t)i;
    ai->behs = 0;
    const uint8_t *tb = wtable(ai, ai->wpn[i].table);
    for (int r = 0; r < 32; ++r) {
        const uint8_t *row = tb + r * 0x20;
        if (!row[3]) continue;
        if (beh_from_row(ai, &ai->beh[ai->behs], row)) ++ai->behs;
    }
    ai->pref = ai->wpn[i].pref;   /* the behaviour index runs on (0x1325A8 keeps +0x27E4) */
}

/* 0x132300 */
static void pick_weapon(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    int best = 0;
    float top = -1.0f;
    for (int i = 0; i < s->weapons && i < ACR_GEN2_AI_WEAPONS; ++i) {
        const acr_gen2_ai_weapon *sl = &s->w[i];
        const acr_gen2_ai_wpn *x = &ai->wpn[i];
        if (!usable(sl, s)) continue;
        float sc = x->base;
        if (sl->energy && s->energy < s->red_zone) sc *= 0.5f;
        sc *= RISE((float)sl->ammo, (float)sl->ammo_max * 0.25f, (float)sl->ammo_max * 0.25f);
        if (s->current == i) {
            sc *= stay_bonus(ai->w_frames, ai->w_long);
            if (s->locks >= 2) sc *= (float)(s->locks >> 1);
        }
        sc *= style_score(ai, w, x, sl);
        if (sc < x->floor_) sc = x->floor_;
        if (x->ceil < sc) sc = x->ceil;
        if (top < sc) { top = sc; best = i; }
    }
    if (ai->w_frames < ai->w_short) best = ai->pick;
    if (best != ai->pick) use_weapon(ai, best);
    if (s->current == ai->pick) {
        ++ai->w_frames;
    } else {
        if (!(ai->pad_prev & ACR_GEN2_PAD_CHANGE)) ai->pad |= ACR_GEN2_PAD_CHANGE;
        ai->w_frames = 0;
        ai->w_short = ai->wpn[ai->pick].shortest;
        ai->w_long = ai->wpn[ai->pick].longest;
    }
}

/* 0x1373E8: the lock gate. */
static int lock_gate(const acr_gen2_ai *ai, const acr_gen2_ai_wpn *x)
{
    const uint8_t *h = wtable(ai, x->table) + 0x400;
    if (x->lock_frames < h[0xF]) return 0;
    if (h[0x10] < x->lock_frames) return 1;
    if (ai->target_still >= h[0x11]) return 1;
    return ai->dist <= (float)u16(h + 0x12);
}

static int fire(acr_gen2_ai *ai) { ai->pad |= ACR_GEN2_PAD_FIRE; return 1; }

/* Style 1 (0x137460): guns. */
static int fire_gun(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    if (sl->range < ai->dist || !w->line_clear) return 0;
    if (w->self.target_set && w->self.locked) {
        if (!lock_gate(ai, x)) return 0;
        if (ai_roll(ai) < x->lock_chance) { x->lock_frames = 0; return fire(ai); }
        return 0;
    }
    if (!sl->max_locks && x->free_chance <= 0.0001f) {
        x->cone[0] = x->cone[1] = 25;
        x->free_chance = x->lock_chance;
    }
    const float k = (sl->range - ai->dist) / sl->range;
    const float cone_p = k * DEG((float)x->cone[0]), cone_y = k * DEG((float)x->cone[1]);
    float c = x->free_chance;
    if (sl->row == 0x4B) c *= FALL((float)w->self.jammed, 120.0f, 120.0f);
    if (fabsf(ai->rel_pitch) >= cone_p || fabsf(ai->rel_yaw) >= cone_y) return 0;
    if (ai->pad_prev & ACR_GEN2_PAD_FIRE) return 0;
    if (ai_roll(ai) < c) return fire(ai);
    return 0;
}

/* Style 2 (0x137790): missiles. s[0] the most locks seen, s[1] the locks
 * held when the lock was lost, s[2] how many it waits for, s[3] the locks
 * now. It fires at once when no locks are being gathered (or enough are
 * held) and then waits for one more next time, up to the most it has seen;
 * while gathering, it fires when the locks are full or match its missiles
 * left, the likelier the more it holds (only at a target with build bit 24,
 * which no AC known has). */
static int fire_missile(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    const acr_gen2_ai_unit *s = &w->self;
    int32_t *k = x->s;
    float c = x->lock_chance;
    if (s->target_set && s->locked) k[3] = s->locks;
    else {
        if (k[3]) { k[1] = k[3]; k[2] = k[1] - 1; }
        else { k[1] = 0; k[2] = -1; }
        k[3] = 0;
        if (k[2] <= 0) k[2] = 1;
    }
    if (k[0] < k[3]) k[0] = k[3];
    /* the game returns a non-zero leftover here: the lock count restarts */
    if (sl->row == 0x44 || sl->row == 0x53) { if (s->headroom < 200.0f) return 1; }
    else if (!w->line_clear) return 1;
    if (s->lock_busy && k[3] < k[2]) {
        if (!s->lock_full && s->locks != sl->ammo) return 0;
        c *= ((ps2_div((float)s->locks, (float)sl->max_locks) - 0.5f) * 0.5f + 0.5f) + 0.25f;   /* 0x130B50 + 0.25 */
        if (!(w->target.build_flags & 0x01000000u)) return 0;
        if (ai_roll(ai) < c) return fire(ai);
        return 0;
    }
    if (!(ai_roll(ai) < c)) return 0;
    fire(ai);
    if (k[2] < k[0]) ++k[2];
    return 1;
}

/* 0x137DB8: fire like a gun (the standing cannon, and the kneeling one once
 * down): locked on and the lock gate passes, or unlocked inside the cone. */
static int fire_as_gun(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    if (w->self.target_set) {
        if (!lock_gate(ai, x)) return 0;
        if (ai_roll(ai) < x->lock_chance) { x->lock_frames = 0; return fire(ai); }
        return 0;
    }
    if (!sl->max_locks && x->free_chance <= 0.0001f) {
        x->cone[0] = x->cone[1] = 25;
        x->free_chance = x->lock_chance;
    }
    const float k = (sl->range - ai->dist) / sl->range;
    const float cy = k * ((float)x->cone[1] * PI_F / 180.0f), cp = k * ((float)x->cone[0] * PI_F / 180.0f);
    if (!(fabsf(ai->rel_pitch) < cp) || !(fabsf(ai->rel_yaw) < cy)) return 0;
    if (ai->pad_prev & ACR_GEN2_PAD_FIRE) return 0;
    if (ai_roll(ai) < x->free_chance) return fire(ai);
    return 0;
}

#define KEYS_OFF 0x4C50u   /* forward, back, both strafes, the booster */

/* Style 3: back cannons. 0x137A90: standing, it presses fire (which
 * kneels) inside the area, in range, the line clear and the target within
 * 45 deg; kneeling (state 14) it lets go of the move keys and fires as a
 * gun while the target stays in its sights, else lets go of them with
 * chance 0.8. 0x137D68 (build bit 17: legs that fire standing): as a gun
 * whenever the line is clear and the target in range. */
static int fire_cannon(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    const float q = DEG(45.0f);
    if (x->standing) {
        if (!w->line_clear || !(ai->dist <= sl->range)) return 0;
        return fire_as_gun(ai, w, x, sl);
    }
    if (w->self.state == 14) {
        if (w->line_clear && ai->dist < sl->range && fabsf(ai->rel_yaw) < q && fabsf(ai->rel_pitch) < q) {
            ai->pad &= ~KEYS_OFF;
            return fire_as_gun(ai, w, x, sl);
        }
        if (outside(w->self.pos, w->in_max, w->in_min, -10.0f)) return 0;
        if (ai_roll(ai) < 0.8f) ai->pad &= ~KEYS_OFF;
        return 0;
    }
    if (ai->flags & 1u) return 1;   /* the game's leftover: the lock count restarts */
    if (x->lock_chance <= 0.0f) return 0;
    if (outside(w->self.pos, w->in_max, w->in_min, -10.0f)) return 0;
    if (!(ai->dist < sl->range) || !w->line_clear) return 0;
    if (!(fabsf(ai->rel_yaw) < q) || !(fabsf(ai->rel_pitch) < q)) return 0;
    if (ai->pad_prev & ACR_GEN2_PAD_FIRE) return 0;
    fire(ai);
    return 0;
}

static int fire_inside(acr_gen2_ai *ai, const acr_gen2_ai_world *w, acr_gen2_ai_wpn *x, const acr_gen2_ai_weapon *sl)
{
    (void)sl;
    switch (x->style) {
    case 4: {
        if (++x->s[0] > 10000) x->s[0] = 10000;
        const float dx = w->self.pos[0] - x->last[0], dz = w->self.pos[2] - x->last[2];
        if (x->s[0] <= 300 && dx * dx + dz * dz < 100.0f) return 0;
        if (ai_roll(ai) < x->lock_chance) {
            x->s[0] = 0;
            memcpy(x->last, w->self.pos, sizeof x->last);
            return fire(ai);
        }
        return 0;
    }
    case 5: case 6:
        return ai_roll(ai) < x->lock_chance ? fire(ai) : 0;
    case 7: {
        const uint8_t *h = wtable(ai, x->table) + 0x400;
        const float fwd = -sinf(w->self.yaw) * w->self.vel[0] - cosf(w->self.yaw) * w->self.vel[2];
        if (fwd >= 0.0f || fabsf(ai->rel_yaw) <= DEG(100.0f) || ai->ground_dist >= (float)u16(h + 0x12) ||
            ai->d[1] <= -5.0f || 200.0f <= ai->d[1]) { x->lock_frames = 0; return 0; }
        ++x->lock_frames;
        if (x->lock_frames < h[0xF]) return 0;
        if (x->lock_frames < h[0x10] && ai->target_still < h[0x11]) return 0;
        return fire(ai);
    }
    default:   /* 8 */
        if (ai->ground_dist > 30.0f || ai->d[1] < -0.1f || 3.0f < ai->d[1] || fabsf(ai->rel_yaw) < DEG(100.0f)) return 0;
        return ai_roll(ai) < x->lock_chance ? fire(ai) : 0;
    }
}

/* 0x133088 */
static void fire_weapon(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    if (s->current != ai->pick || s->current >= s->weapons) return;
    const acr_gen2_ai_weapon *sl = &s->w[s->current];
    acr_gen2_ai_wpn *x = &ai->wpn[s->current];
    if (sl->energy && s->energy < 2 * (int32_t)sl->cost) return;
    if (sl->max_locks) {
        if (s->target_set && s->locked) ++x->lock_frames;
        else x->lock_frames = 0;
    }
    int r = 0;
    switch (x->style) {
    case 0: break;
    case 1: r = fire_gun(ai, w, x, sl); break;
    case 2: r = fire_missile(ai, w, x, sl); break;
    case 3: r = fire_cannon(ai, w, x, sl); break;
    default: r = fire_inside(ai, w, x, sl); break;
    }
    if (r) x->lock_frames = 0;
}

/* ---- the missile dodge (0x132D68) ---- */

static void dodge(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_shot *sh = &w->shot;
    if (!sh->id) { ai->shot_seen = 0; ai->dodge = 0; return; }
    if (sh->id != ai->shot_seen) {
        ai->shot_seen = sh->id;
        ai->dodge = ai_roll(ai) < ai->dodge_chance ? 1 : 0;
    }
    if (!ai->dodge) return;
    const float *p = w->self.pos;
    const float hv = heading(sh->vel[0], sh->vel[2]);
    const float pv = heading(sh->vel[1], -sqrtf(sh->vel[0] * sh->vel[0] + sh->vel[2] * sh->vel[2]));
    const float dx = p[0] - sh->pos[0], dz = p[2] - sh->pos[2];
    float side = heading(dx, dz);
    const float elev = heading(p[1] - sh->pos[1], -sqrtf(dx * dx + dz * dz));
    const float a = angle_diff(side, hv), b = angle_diff(elev, pv);
    if (fabsf(a) >= DEG(20.0f) || fabsf(b) >= DEG(20.0f)) return;
    side = wrap(side + (a > 0.0f ? DEG(90.0f) : DEG(-90.0f)));
    if (ai->dodge == 1) {
        float dir[3] = { -sinf(side), 0.0f, -cosf(side) };
        float from[3] = { p[0], p[1] - w->self.height * 0.5f, p[2] };
        const float free = w->ray ? w->ray(w->ray_ctx, from, dir, 1.0e6f) : 1.0e6f;
        if (free < 15.0f) { ai->dodge = 0; return; }
        ai->dodge = 2;
    }
    move_dir(ai, w, side);
    if (0.1f < ai->energy_share) ai->pad |= ACR_GEN2_PAD_BOOST;
}

/* ---- the special move (0x1339B8; set up by 0x134290) ---- */

/* 0x133BD8: the target in a window: the line clear, the height gap under
 * hmax, the ground distance dmin..dmax and the bearing within ang. */
static int in_window(const acr_gen2_ai *ai, const acr_gen2_ai_world *w, float hmax, float dmin, float dmax, float ang)
{
    if (!w->line_clear) return 0;
    if (!(fabs((double)ai->d[1]) < (double)hmax)) return 0;
    if (!(dmin <= ai->ground_dist) || !(ai->ground_dist <= dmax)) return 0;
    return fabs((double)ai->rel_yaw) < (double)ang;
}

static void press_blade(acr_gen2_ai *ai, uint32_t bits)
{
    if (!timer_busy(&ai->timer[T_BLADE])) ai->pad |= bits;
}

/* 0x133A40: the blade. A lunge (forward + circle) once the target has sat in
 * the near window for its frames with the energy to spare; the jump slash
 * (cross + circle) from the far window when the pilot has it (build bit 26
 * on the ground) or the blade is kind 1, which also jumps out of a ground
 * swing (state 11). */
static void special_blade(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    if (s->arm == 0) {
        if (in_window(ai, w, ai->sp.hmax[0], 0.0f, ai->sp.dmax[0], ai->sp.angle)) {
            if (ai->sp.frames[0] < ++ai->sp.n[0] && ai->sp.energy[0] <= ai->energy_share &&
                !timer_busy(&ai->timer[T_BLADE])) {
                ai->pad |= ACR_GEN2_PAD_BLADE | ACR_GEN2_PAD_FWD;
                ai->sp.n[0] = 0;
            }
        } else ai->sp.n[0] = 0;
    }
    if (!(((s->build_flags & 0x04000000u) && !s->airborne) || s->arm == 1)) return;
    if (s->state == 11) { ai->pad |= ACR_GEN2_PAD_BOOST; return; }
    if (in_window(ai, w, ai->sp.hmax[1], ai->sp.dmin, ai->sp.dmax[1], ai->sp.angle)) {
        if (ai->sp.frames[1] < ++ai->sp.n[1] && ai->sp.energy[1] < ai->energy_share &&
            !timer_busy(&ai->timer[T_BLADE])) {
            ai->pad |= ACR_GEN2_PAD_BLADE | ACR_GEN2_PAD_BOOST;
            ai->sp.n[1] = 0;
        }
    } else ai->sp.n[1] = 0;
}

/* 0x133F78: a point inside the AC's front cover: its pitch and bearing from
 * the AC's middle within a and b (+ the shield's cover). The game passes
 * 20 for both, in radians, so in practice anything passes. */
static int in_cover(const acr_gen2_ai_unit *s, const float p[3], float a, float b)
{
    const float v[3] = { p[0] - s->pos[0], p[1] - s->pos[1] + s->height * 0.5f, p[2] - s->pos[2] };
    const float pitch = atan2f(-v[1], sqrtf(v[0] * v[0] + v[2] * v[2]));
    const float yaw = wrap(atan2f(v[0], v[2]) + (-s->yaw + PI_F));
    if (fabs((double)pitch) > (double)(a + s->shield_cover[0])) return 0;
    return fabs((double)yaw) <= (double)(b + s->shield_cover[1]);
}

/* 0x1340D0 + 0x134110, halved: a shot coming in counts 1; a target with a
 * blade near (12 m) and facing the AI counts up to 1 more. */
static float threat(const acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self, *t = &w->target;
    float a = (w->shot.id && in_cover(s, w->shot.pos, 20.0f, 20.0f)) ? 1.0f : 0.0f, b = 0.0f;
    if (in_cover(s, t->pos, 20.0f, 20.0f) && t->arm == 0)
        b = (float)((double)FALL(ai->ground_dist, 12.0f, 3.0f) * (1.0 - fabs((double)ai->from_target) / 3.1415927410125732));
    return (a + b) * 0.5f;
}

/* 0x133E70: the shield. Raised with the energy over `up` and any threat;
 * dropped when the energy falls to `down`, or after `hold` frames once the
 * threat is under 0.1. Circle toggles it. */
static void special_shield(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self;
    if (s->arm != 2) return;
    const float t = threat(ai, w);
    if (s->shield_up == 1) {
        const int32_t n = ++ai->sp.held;
        if (!(ai->energy_share <= ai->sp.down)) {
            if (n < ai->sp.hold) return;
            if (!(t < 0.1f)) return;
        }
    } else {
        ai->sp.held = 0;
        if (ai->energy_share <= ai->sp.up) return;
        if (t < 0.0001f) return;
    }
    press_blade(ai, ACR_GEN2_PAD_BLADE);
}

/* 0x134290 with its inits (0x133D00, 0x133E60, 0x134208; the numbers at
 * P + 0x1C40, defaults when its first byte / the u16 at +0x20 is 0). */
static void special_init(acr_gen2_ai *ai, const acr_gen2_ai_unit *s)
{
    uint8_t r[0x40];
    memcpy(r, P(ai, 0x1C40), sizeof r);
    memset(&ai->sp, 0, sizeof ai->sp);
    uint8_t type = s->left_kind != ACR_GEN2_AI_NONE && s->left_kind < 3 ? s->left_kind : (s->arms_type == 2 ? 0 : 3);
    ai->sp.type = type;
    if (type == 0 || type == 1) {   /* both kinds of blade: 0x133D00 */
        if (r[0] == 0) {
            r[3] = 25; r[6] = 5; r[7] = 0; r[4] = 50; r[5] = 0; r[0x11] = 10; r[0x13] = 20;
            r[0x14] = 3; r[0x15] = 0; r[0x16] = 40; r[0x17] = 0; r[0x18] = 0x2C; r[0x19] = 1; r[2] = 0; r[1] = 10; r[0x12] = 0;
        }
        ai->sp.frames[0] = r[2];
        ai->sp.energy[0] = (float)r[1] / 100.0f;
        ai->sp.angle = (float)r[3] * 3.1415927f / 180.0f;
        ai->sp.dmax[0] = (float)s16(r + 4);
        ai->sp.hmax[0] = (float)s16(r + 6);
        ai->sp.frames[1] = r[0x12];
        ai->sp.energy[0] = (float)r[0x11] / 100.0f;   /* the game writes +0x14 twice: +0x28 stays 0 */
        ai->sp.angle2 = (float)r[0x13] * 3.1415927f / 180.0f;
        ai->sp.dmin = (float)s16(r + 0x16);
        ai->sp.dmax[1] = (float)s16(r + 0x18);
        ai->sp.hmax[1] = (float)s16(r + 0x14);
        ai->sp.plan = 1;
    } else if (type == 2) {
        if (!u16(r + 0x20)) { r[0x20] = 40; r[0x21] = 20; r[0x22] = 30; }
        ai->sp.up = (float)r[0x20] / 100.0f;
        ai->sp.down = (float)r[0x21] / 100.0f;
        ai->sp.hold = r[0x22];
        ai->sp.plan = 2;
    }
}

static void special(acr_gen2_ai *ai, const acr_gen2_ai_world *w)   /* 0x1339B8 */
{
    if (ai->sp.type == 3) return;
    const uint16_t st = ai->sp.step;
    const int32_t n = ai->sp.count;
    if (ai->sp.plan == 1) special_blade(ai, w);
    else if (ai->sp.plan == 2) special_shield(ai, w);
    if (ai->sp.step == st && ai->sp.count == n) ++ai->sp.count;
}

/* ---- the extension (0x134368; set up by 0x1347B0) ---- */

enum { EXT_NONE, EXT_BACK, EXT_IDLE, EXT_ON, EXT_CHOOSE, EXT_FIN };

/* 0x130E00 via 0x130F20: the free distance from the AC's middle along a yaw. */
static float free_along(const acr_gen2_ai_world *w, float h)
{
    if (!w->ray) return 1.0e6f;
    const float dir[3] = { -sinf(h), 0.0f, -cosf(h) };
    const float from[3] = { w->self.pos[0], w->self.pos[1] - w->self.height * 0.5f, w->self.pos[2] };
    return w->ray(w->ray_ctx, from, dir, 1.0e6f);
}

/* 0x134630: whether the interceptor should be on against a target with
 * EWM-FIN-B00 (row 0x47) and other missiles. */
static int fin_check(const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *t = &w->target;
    int32_t fin = 0, other = 0;
    for (int i = 0; i < t->weapons && i < ACR_GEN2_AI_WEAPONS; ++i) {
        if (t->w[i].row == 0x47) fin += t->w[i].ammo;
        else if (t->w[i].cls == 1) other += t->w[i].ammo;
    }
    if (!fin || !other) return 1;
    if (!((int32_t)w->self.ext_ammo < 2 * fin)) return 1;
    return t->current < t->weapons && t->current < ACR_GEN2_AI_WEAPONS && t->w[t->current].row == 0x47;
}

static void ext_set(acr_gen2_ai *ai, uint8_t plan)   /* 0x1343E8 */
{
    ai->ext.plan = plan;
    ai->ext.step = 0;
    ai->ext.count = 0;
}

static void extension(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const uint16_t st = ai->ext.step;
    const int32_t n = ai->ext.count;
    const acr_gen2_ai_unit *s = &w->self;
    switch (ai->ext.plan) {
    case EXT_BACK: {   /* 0x1343F8: back away from a blade swing, if there is room behind */
        const uint8_t ts = w->target.state;
        if (ts != 11 && ts != 13) break;
        if (!(fabs((double)ai->rel_yaw) < 1.0471975803375244) || !(fabs((double)ai->from_target) < 1.0471975803375244)) break;
        if (!(50.0f < free_along(w, wrap(s->yaw + 3.1415927f)))) break;
        const float p[3] = { s->pos[0] + sinf(s->yaw) * 50.0f, s->pos[1], s->pos[2] + cosf(s->yaw) * 50.0f };
        if (!outside(p, w->in_max, w->in_min, -50.0f)) ai->pad |= ACR_GEN2_PAD_EXT;
        break;
    }
    case EXT_ON:   /* 0x134590 / 0x1346E8: switch it on once, a second in */
        if (ai->ext.step || ai->ext.count < 61) break;
        if (!s->ext_on) ai->pad |= ACR_GEN2_PAD_EXT;
        ++ai->ext.step;
        break;
    case EXT_CHOOSE: {   /* 0x134738 */
        int fin = 0;
        for (int i = 0; i < w->target.weapons && i < ACR_GEN2_AI_WEAPONS; ++i)
            if (w->target.w[i].row == 0x47) fin = 1;
        ext_set(ai, fin ? EXT_FIN : EXT_ON);
        break;
    }
    case EXT_FIN:   /* 0x1345E0: on exactly while fin_check says so */
        if (fin_check(w) ? !s->ext_on : s->ext_on) ai->pad |= ACR_GEN2_PAD_EXT;
        break;
    default:
        break;
    }
    if (ai->ext.step == st && ai->ext.count == n) ++ai->ext.count;
}

static void ext_init(acr_gen2_ai *ai, const acr_gen2_ai_unit *s)   /* 0x1347B0, table 0x3C3850 */
{
    static const uint8_t plan[5] = { EXT_BACK, EXT_IDLE, EXT_ON, EXT_CHOOSE, EXT_CHOOSE };
    memset(&ai->ext, 0, sizeof ai->ext);
    if (s->ext_kind < 5) ext_set(ai, plan[s->ext_kind]);
}

uint32_t acr_gen2_ai_build_flags(uint8_t leg_kind, uint8_t pilot_kind)   /* 0x145F30 */
{
    static const uint8_t legs[4] = { 0x01, 0x0E, 0x03, 0x18 };   /* two, caterpillar, four, hover */
    uint32_t f = 0;
    if (leg_kind < 4) {
        const uint8_t b = legs[leg_kind];
        f |= (uint32_t)(b & 1) << 16 | (uint32_t)((b >> 1) & 1) << 17 | (uint32_t)((b >> 2) & 1) << 18 |
             (uint32_t)((b >> 3) & 1) << 22 | (uint32_t)((b >> 4) & 1) << 25;
    }
    if (pilot_kind >= 4) f |= 0x60000u;
    if (pilot_kind >= 2) f |= 0x04000000u;
    return f;
}

uint8_t acr_gen2_ai_arm_kind(uint8_t left_kind, uint8_t arms_type)   /* 0x146FB8 */
{
    if (left_kind == ACR_GEN2_AI_NONE) return arms_type == 2 ? 0 : 3;
    return left_kind < 3 ? left_kind : 3;
}

/* ---- sensing (0x1328B8) ---- */

static void sense(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    const acr_gen2_ai_unit *s = &w->self, *t = &w->target;
    ai->hist_w = (uint8_t)((ai->hist_w + 63) & 63);
    memcpy(ai->hist_pos[ai->hist_w], t->pos, sizeof t->pos);
    ai->hist_yaw[ai->hist_w] = t->yaw;
    ai->hist_pitch[ai->hist_w] = t->pitch;
    float ty;
    const float *tp = hist_now(ai, &ty);
    const unsigned r = (ai->hist_w + ai->reaction) & 63;
    for (int k = 0; k < 3; ++k) ai->d[k] = tp[k] - s->pos[k];
    ai->ground_dist = sqrtf(ai->d[0] * ai->d[0] + ai->d[2] * ai->d[2]);
    ai->dist = sqrtf(ai->d[0] * ai->d[0] + ai->d[1] * ai->d[1] + ai->d[2] * ai->d[2]);
    ai->bearing = heading(ai->d[0], ai->d[2]);
    ai->pitch_to = heading(ai->d[1], -ai->ground_dist);
    ai->rel_yaw = angle_diff(ai->bearing, s->yaw);
    ai->rel_pitch = angle_diff(ai->pitch_to, s->pitch);
    ai->from_target = angle_diff(ai->bearing + (ai->bearing > 0.0f ? -PI_F : PI_F), ty);
    ai->from_target_pitch = angle_diff(-ai->pitch_to, ai->hist_pitch[r]);
    if (s->charging || s->stun > 0) ai->energy_share = 0.0f;
    else ai->energy_share = share(s->energy, s->energy_max);
    ai->range_self = s->current < s->weapons ? s->w[s->current].range : 0.0f;
    ai->range_target = t->weapons && t->current < t->weapons ? t->w[t->current].range : 8.0f;
    const float sp = sqrtf(t->vel[0] * t->vel[0] + t->vel[2] * t->vel[2]);
    if (sp < 0.1f) { if (ai->target_still < 30000) ++ai->target_still; }
    else ai->target_still = 0;
}

/* ---- the frame ---- */

uint32_t acr_gen2_ai_step(acr_gen2_ai *ai, const acr_gen2_ai_world *w)
{
    ai->pad_prev = ai->pad;
    ai->pad = 0;
    sense(ai, w);
    if (ai->frame % 60u == 0 && ai_roll(ai) < ai->drift_chance)   /* 0x132C80 */
        for (int k = 0; k < 4; ++k) ai->drift[k] += ai->step[k] * (2.0f * ai_roll(ai) - 1.0f);
    ai->flags &= ~7u;
    pick_behaviour(ai, w);
    pick_weapon(ai, w);
    if (ai->cur >= 0 && ai->cur < ai->behs) beh_act(ai, w, &ai->beh[ai->cur]);
    if (!(ai->flags & 2u)) dodge(ai, w);
    special(ai, w);
    fire_weapon(ai, w);
    extension(ai, w);
    /* the timers: each decision shows after the pilot's delay and is held
     * on for its hold (0x134B00 / 0x134C80) */
    const uint32_t want = ai->pad;
    uint32_t out = want & ~0xECF0u;
    for (int k = 0; k < 6; ++k) {
        if (k == T_SPARE) continue;
        timer_in(&ai->timer[k], (uint16_t)(want & timer_bits[k]));
        out |= timer_out(&ai->timer[k]);
    }
    ai->pad = out;
    ++ai->frame;
    return out;
}

void acr_gen2_ai_hit(acr_gen2_ai *ai, const acr_gen2_ai_world *w, int by, int32_t damage)
{
    if (ai->cur < 0 || ai->cur >= ai->behs) return;
    acr_gen2_ai_beh *b = &ai->beh[ai->cur];
    if (!by) {
        b->weight -= (float)damage * 0.5f / (float)(w->self.ap_max > 0 ? w->self.ap_max : 1);
        if (b->weight < b->floor_) b->weight = b->floor_;
        return;
    }
    const float tap = (float)(w->target.ap_max > 0 ? w->target.ap_max : 1);
    b->weight += (float)damage * 0.5f / tap;
    if (b->weight < b->cap * 0.1f) b->weight = b->cap * 0.1f;
    acr_gen2_ai_wpn *x = &ai->wpn[ai->pick];
    x->base += (float)damage / tap * x->hit_gain;
    if (x->base < x->floor_) x->base = x->floor_;
    if (x->ceil < x->base) x->base = x->ceil;
}

void acr_gen2_ai_init(acr_gen2_ai *ai, const uint8_t *pilot, const acr_gen2_ai_world *w, uint32_t seed)
{
    memset(ai, 0, sizeof *ai);
    ai->pilot = pilot;
    ai->seed = seed ? seed : 1u;
    ai->cur = -1;
    /* 0x1335E8: the timers from the pilot's skill when +0x1C10 bit 0 is clear */
    uint8_t tm[10];
    memcpy(tm, P(ai, 0x1C20), 10);
    if (!(P(ai, 0x1C10)[0] & 1)) {
        const uint16_t sk = u16(P(ai, 0x1C02));
        const uint8_t v = (uint8_t)((sk * 8) / 45);
        for (int k = 0; k < 7; ++k) tm[k] = v;
        tm[7] = v < 3 ? 3 : v;
        tm[8] = (uint8_t)sk;
        tm[9] = sk ? (uint8_t)sk : 1;
    }
    /* 0x134830: moves, (spare), turns, cross, square, circle; P+0x1C20 + 2k */
    static const int src[6] = { 0, 1, 2, 3, 4, 5 };
    for (int k = 0; k < 6; ++k) {
        const int j = src[k];
        timer_init(&ai->timer[k], j < 5 ? tm[2 * j] : P(ai, 0x1C2A)[0], j < 5 ? tm[2 * j + 1] : P(ai, 0x1C2B)[0]);
    }
    const acr_gen2_ai_unit *s = &w->self;
    /* the turn zones (0x134830 end) */
    ai->turn_zone[0] = turn_reach(0.0f, ai->timer[T_TURN].hold + 1, s->turn_accel, s->turn_max);
    float z = turn_reach(0.0f, ai->timer[T_TURN].delay + ai->timer[T_TURN].hold + 2, s->turn_accel, s->turn_max);
    if (z < DEG(1.1f)) z = DEG(1.1f);
    if (DEG(30.0f) < z) z = DEG(30.0f);
    ai->turn_zone[1] = z;
    /* 0x1337E8: the general values */
    ai->drift_chance = (float)P(ai, 0x1C04)[0] / 100.0f;
    ai->shot_radius = 300.0f;
    ai->dodge_chance = P(ai, 0x1C05)[0] < 100 ? (float)P(ai, 0x1C05)[0] / 100.0f : 1.0f;
    int hp = s16(P(ai, 0x1C08));
    if (hp < 0) hp = -hp;
    ai->height_pref = (float)-hp;
    ai->height_pref2 = fabsf(2.0f * ai->height_pref);
    ai->reaction = (uint16_t)(u16(P(ai, 0x1C00)) & 63);
    for (int k = 0; k < 4; ++k) { ai->drift[k] = (float)P(ai, 0x1C0C)[k] / 100.0f; ai->step[k] = 0.0f; }
    /* the target's history, full of where it stands now */
    for (int k = 0; k < 64; ++k) {
        memcpy(ai->hist_pos[k], w->target.pos, sizeof w->target.pos);
        ai->hist_yaw[k] = w->target.yaw;
        ai->hist_pitch[k] = w->target.pitch;
    }
    /* the weapons, then the first pick (0x132300, 0x1325A8) */
    ai->build_flags = s->build_flags;
    special_init(ai, s);   /* 0x134290 */
    ext_init(ai, s);       /* 0x1347B0 */
    for (int i = 0; i < s->weapons && i < ACR_GEN2_AI_WEAPONS; ++i) wpn_init(ai, &ai->wpn[i], &s->w[i]);
    ai->pick = 0xFF;
    ai->w_frames = 0x7FFFFFFF;
    {
        int best = 0;
        float top = -1.0f;
        for (int i = 0; i < s->weapons && i < ACR_GEN2_AI_WEAPONS; ++i)
            if (usable(&s->w[i], s) && top < ai->wpn[i].base) { top = ai->wpn[i].base; best = i; }
        use_weapon(ai, best);
    }
    ai->w_frames = 0;
    ai->w_short = ai->wpn[ai->pick].shortest;
    ai->w_long = ai->wpn[ai->pick].longest;
}
