/* Controller vibration strengths (src/platform/sdl3/rumble.c). */
#include <stdio.h>

#include "../src/platform/sdl3/rumble.h"

static int g_fail;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

int main(void) {
    rumble_out r;
    /* no loss, AP going up (a new fight), off, or already down: nothing */
    r = rumble_for_hit(8000, 8000, 8000, 7); CHECK(r.ms == 0);
    r = rumble_for_hit(5000, 8000, 8000, 7); CHECK(r.ms == 0);
    r = rumble_for_hit(8000, 7000, 8000, 0); CHECK(r.ms == 0);
    r = rumble_for_hit(0, 0, 8000, 10);      CHECK(r.ms == 0);
    /* a small hit is felt, a big one harder and longer */
    rumble_out s = rumble_for_hit(8000, 7990, 8000, 10);
    rumble_out b = rumble_for_hit(8000, 7000, 8000, 10);
    CHECK(s.ms > 0 && s.low > 0);
    CHECK(b.low > s.low && b.ms > s.ms);
    CHECK(b.low == 0xFFFF);
    /* the level scales it */
    rumble_out h = rumble_for_hit(8000, 7000, 8000, 5);
    CHECK(h.low < b.low && h.low > 0x7000 && h.low < 0x8800);
    /* going down: the long shake */
    r = rumble_for_hit(300, -50, 8000, 10); CHECK(r.ms == 700 && r.low == 0xFFFF);
    if (!g_fail) printf("rumble: all passed\n");
    return g_fail ? 1 : 0;
}
