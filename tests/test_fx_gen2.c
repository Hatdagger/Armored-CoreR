/* [Gen2] AC2's effect curves and flipbook pictures (src/platform/sdl3/fx_gen2.c,
 * built with FX_GEN2_PURE: no renderer). Records from an Armored Core 2 (USA)
 * disc's effect table: 0x34 (a part's smoke cloud: life 40, alpha 180 ->
 * 90 at frame 15 -> 0, scale 0 -> 2.25 with no key) and 0x39
 * (the bazooka's explosion: 25 pictures over 35 frames). */
#include <math.h>
#include <stdio.h>

#include "../src/platform/sdl3/fx_gen2.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
#define NEAR(a, b) (fabsf((a) - (b)) < 1e-3f)

int main(void) {
    /* alpha of 0x34: start, key at 15, end at 39 */
    CHECK(NEAR(fx_gen2_curve(180, 90, 0, 15, 0, 40), 180));
    CHECK(NEAR(fx_gen2_curve(180, 90, 0, 15, 15, 40), 90));
    CHECK(NEAR(fx_gen2_curve(180, 90, 0, 15, 39, 40), 0));
    CHECK(NEAR(fx_gen2_curve(180, 90, 0, 15, 27, 40), 45));
    CHECK(NEAR(fx_gen2_curve(180, 90, 0, 15, 99, 40), 0));    /* past the end: held */
    /* scale of 0x34: key frame 0 = no key, start -> end */
    CHECK(NEAR(fx_gen2_curve(0, 1, 2.25f, 0, 0, 40), 0));
    CHECK(NEAR(fx_gen2_curve(0, 1, 2.25f, 0, 1, 40), 2.25f / 39));
    CHECK(NEAR(fx_gen2_curve(0, 1, 2.25f, 0, 39, 40), 2.25f));
    /* one-frame records (tracers): always the start */
    CHECK(NEAR(fx_gen2_curve(3, 1, 1, 0, 5, 1), 3));
    /* 0x39: 25 pictures over 35 frames, first and last */
    CHECK(fx_gen2_picture(25, 0, 35) == 0);
    CHECK(fx_gen2_picture(25, 34, 35) == 24);
    CHECK(fx_gen2_picture(25, 14, 35) == 10);
    CHECK(fx_gen2_picture(25, 80, 35) == 24);
    CHECK(fx_gen2_picture(1, 10, 35) == 0);
    if (!fails) printf("test_fx_gen2: ok\n");
    return fails != 0;
}
