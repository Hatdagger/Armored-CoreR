#include "mouse_aim.h"

#include <math.h>

void mouse_aim_clear(mouse_aim *m) { m->x = m->y = 0.0f; }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

void mouse_aim_add(mouse_aim *m, float dx, float dy, int speed, int invert_y) {
    if (speed < MOUSE_AIM_SPEED_MIN) speed = MOUSE_AIM_SPEED_MIN;
    if (speed > MOUSE_AIM_SPEED_MAX) speed = MOUSE_AIM_SPEED_MAX;
    const float k = MOUSE_AIM_COUNT_S * (float)speed;
    m->x = clampf(m->x + dx * k, -MOUSE_AIM_STORE_S, MOUSE_AIM_STORE_S);
    /* the mouse pushed away (up the screen, -y) tilts the view up */
    m->y = clampf(m->y + (invert_y ? dy : -dy) * k, -MOUSE_AIM_STORE_S, MOUSE_AIM_STORE_S);
}

/* Takes up to `dt` out of the store: the part of the frame it fills, 0..1. */
static float take(float *store, float dt) {
    const float d = clampf(*store, -dt, dt);
    *store -= d;
    if (fabsf(*store) < 1e-5f) *store = 0.0f;   /* rounding crumbs: no one-byte push next frame */
    return d / dt;
}

static int8_t push(float f, int turn) {
    const float a = fabsf(f);
    if (a <= 0.0f) return 0;
    /* the turn's push p gives speed (p/127)^1.5: p = 127 a^(2/3) gives speed a */
    int v = (int)lroundf(127.0f * (turn ? cbrtf(a * a) : a));
    if (v < 1) v = 1;
    if (v > 127) v = 127;
    return (int8_t)(f < 0 ? -v : v);
}

void mouse_aim_take(mouse_aim *m, float dt, int8_t *rx, int8_t *ry) {
    dt = clampf(dt, 0.001f, 0.1f);
    *rx = push(take(&m->x, dt), 1);
    *ry = push(take(&m->y, dt), 0);
}
