/* MOUSE AIM (src/platform/sdl3/mouse_aim.h): mouse counts become turn /
 * tilt pushes no stronger than a full stick, the turn's speed follows the
 * mouse's speed through the sim's input^1.5 curve, a flick is spread over
 * the next frames but never stored past MOUSE_AIM_STORE_S, and the signs
 * (right turns right, mouse forward tilts up unless inverted). */
#include <math.h>
#include <stdio.h>

#include "../src/platform/sdl3/mouse_aim.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

/* The turn speed the sim gives push p, of full (dual_turn_cap). */
static float turn_speed(int p) { const float a = fabsf((float)p) / 127.0f; return a * sqrtf(a); }

int main(void) {
    const float dt = 1.0f / 60.0f;
    mouse_aim m;
    int8_t rx, ry;

    mouse_aim_clear(&m);
    mouse_aim_take(&m, dt, &rx, &ry);
    EXPECT(rx == 0 && ry == 0);

    /* Signs. */
    mouse_aim_add(&m, 3, 0, 5, 0); mouse_aim_take(&m, dt, &rx, &ry); EXPECT(rx > 0 && ry == 0);
    mouse_aim_add(&m, -3, 0, 5, 0); mouse_aim_take(&m, dt, &rx, &ry); EXPECT(rx < 0);
    mouse_aim_add(&m, 0, -3, 5, 0); mouse_aim_take(&m, dt, &rx, &ry); EXPECT(ry > 0 && rx == 0);   /* forward: up */
    mouse_aim_add(&m, 0, -3, 5, 1); mouse_aim_take(&m, dt, &rx, &ry); EXPECT(ry < 0);              /* inverted */

    /* A slow, steady move: the turn speed is the part of the frame it fills. */
    for (int counts = 1; counts <= 8; ++counts) {
        mouse_aim_clear(&m);
        mouse_aim_add(&m, (float)counts, 0, 5, 0);
        const float want = counts * MOUSE_AIM_COUNT_S * 5 / dt;
        mouse_aim_take(&m, dt, &rx, &ry);
        EXPECT(fabsf(turn_speed(rx) - want) < 0.03f);
        EXPECT(m.x == 0.0f);   /* all taken in one frame */
    }
    /* Faster mouse, faster turn; speed setting scales it. */
    {
        int8_t a, b, c;
        mouse_aim_clear(&m); mouse_aim_add(&m, 2, 0, 5, 0); mouse_aim_take(&m, dt, &a, &ry);
        mouse_aim_clear(&m); mouse_aim_add(&m, 4, 0, 5, 0); mouse_aim_take(&m, dt, &b, &ry);
        mouse_aim_clear(&m); mouse_aim_add(&m, 2, 0, 10, 0); mouse_aim_take(&m, dt, &c, &ry);
        EXPECT(b > a);
        EXPECT(c == b);
    }

    /* A big flick: full push while it lasts, never past the store's cap. */
    mouse_aim_clear(&m);
    mouse_aim_add(&m, 100000, 0, 10, 0);
    int full = 0, frames = 0;
    for (int i = 0; i < 120; ++i) {
        mouse_aim_take(&m, dt, &rx, &ry);
        EXPECT(rx >= 0 && rx <= 127);
        if (rx == 127) ++full;
        if (rx) ++frames;
    }
    EXPECT(full >= (int)(MOUSE_AIM_STORE_S / dt) - 1);
    EXPECT(frames <= (int)(MOUSE_AIM_STORE_S / dt) + 1);
    EXPECT(m.x == 0.0f);

    /* Tilt is linear: half a frame's worth is about half a push. */
    mouse_aim_clear(&m);
    mouse_aim_add(&m, 0, -(dt * 0.5f) / (MOUSE_AIM_COUNT_S * 5), 5, 0);
    mouse_aim_take(&m, dt, &rx, &ry);
    EXPECT(ry >= 62 && ry <= 65);

    /* A bad dt can't divide by zero or blow up. */
    mouse_aim_clear(&m);
    mouse_aim_add(&m, 10, 10, 5, 0);
    mouse_aim_take(&m, 0.0f, &rx, &ry);
    EXPECT(rx >= -127 && rx <= 127 && ry >= -127 && ry <= 127);

    if (!failures) printf("mouse_aim: all passed\n");
    return failures ? 1 : 0;
}
