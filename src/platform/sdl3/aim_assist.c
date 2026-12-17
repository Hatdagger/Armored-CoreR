#include "aim_assist.h"

static const char *const k_name[AIM_ASSIST_LEVELS] = { "OFF", "LOW", "MEDIUM", "HIGH" };

const char *aim_assist_name(int level) { return k_name[level > 0 && level < AIM_ASSIST_LEVELS ? level : 0]; }

/* Per level: how far round the box the pull reaches (percent of the box's
 * half size), and the strongest push (of 127; the sim turns at about
 * (push / 127)^1.5 of the legs' rate, so 80 is about half speed). */
static const int k_zone_pct[AIM_ASSIST_LEVELS] = { 0, 150, 200, 260 };
static const int k_push[AIM_ASSIST_LEVELS] = { 0, 40, 60, 80 };
/* No box (a blade): stand-in half sizes, about 18 and 13 degrees. */
#define NO_BOX_W 200
#define NO_BOX_H 150
/* Inside this part of the box (percent) the target counts as aimed at: no pull, no jitter. */
#define DEAD_PCT 20

static int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

/* The push (signed, -127..127) for an error `err` with a box of half size `box`. */
static int pull(int level, int32_t err, int32_t box) {
    const int32_t dead = box * DEAD_PCT / 100, zone = box * k_zone_pct[level] / 100;
    const int32_t a = iabs(err);
    if (a <= dead || a > zone || zone <= dead) return 0;
    /* ramps up from the dead zone to full push at the box's edge, holds to the zone's edge */
    const int32_t ramp = box - dead > 0 ? box - dead : 1;
    int32_t p = (int32_t)k_push[level] * (a - dead) / ramp;
    if (p > k_push[level]) p = k_push[level];
    if (p < 12) p = 12;   /* less than this barely moves the view */
    return err < 0 ? -p : p;
}

int aim_assist_apply(int level, int32_t dyaw, int32_t dpitch, int32_t box_w, int32_t box_h,
                     int8_t *turn, int8_t *stick_rx, int8_t *look, int8_t *stick_ry) {
    if (level <= AIM_ASSIST_OFF || level >= AIM_ASSIST_LEVELS) return 0;
    if (box_w <= 0) box_w = NO_BOX_W;
    if (box_h <= 0) box_h = NO_BOX_H;
    int done = 0;
    /* The yaw zone decides: a target far off to the side pulls nothing, up or down either. */
    if (iabs(dyaw) > box_w * k_zone_pct[level] / 100) return 0;
    if (!*turn && !*stick_rx) {
        const int p = pull(level, dyaw, box_w);
        if (p) { *turn = (int8_t)(p > 0 ? 1 : -1); *stick_rx = (int8_t)p; done = 1; }
    }
    if (!*look && !*stick_ry) {
        const int p = pull(level, dpitch, box_h);
        if (p) { *look = (int8_t)(p > 0 ? 1 : -1); *stick_ry = (int8_t)p; done = 1; }
    }
    return done;
}
