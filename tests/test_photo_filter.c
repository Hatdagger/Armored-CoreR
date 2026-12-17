/* Photo mode's CRT pictures (src/platform/sdl3/photo_filter.c). */
#include "photo_filter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main(void) {
    const int w = 800, h = 450;   /* a wide window: the middle 4:3 is used */
    uint8_t *src = malloc((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t *p = src + ((size_t)y * w + x) * 4;
            p[0] = (uint8_t)(y < h / 2 ? 255 : 0);   /* GL rows: bottom half red */
            p[1] = 200; p[2] = 40; p[3] = 255;
        }
    uint8_t *o = NULL;
    int ow = 0, oh = 0;
    CHECK(photo_filter(src, w, h, 1, PHOTO_CLEAN, &o, &ow, &oh) && ow == w && oh == h);
    CHECK(o && o[0] == 0 && o[((size_t)(h - 1) * w) * 4] == 255);   /* flipped: red at the bottom */
    free(o);
    CHECK(photo_filter(src, w, h, 1, PHOTO_CRT, &o, &ow, &oh) && ow == 1280 && oh == 960);
    if (o) {
        const uint8_t *corner = o, *mid = o + ((size_t)700 * 1280 + 640) * 4;
        CHECK(corner[0] == 0 && corner[1] == 0 && corner[3] == 255);   /* the glass's dark corner */
        CHECK(mid[0] > 120 && mid[1] > 100);                           /* red + green in the lower half */
        int dark = 0, bright = 0;   /* scanlines: lines differ down a column */
        for (int y = 400; y < 440; ++y) { const int g = o[((size_t)y * 1280 + 640) * 4 + 1]; if (g < 165) ++dark; if (g > 195) ++bright; }
        CHECK(dark > 3 && bright > 3);
    }
    free(o);
    CHECK(photo_filter(src, w, h, 1, PHOTO_CRT_FLAT, &o, &ow, &oh) && o && o[1] > 40);   /* flat: no dark corner */
    free(o);
    CHECK(!photo_filter(NULL, w, h, 1, PHOTO_CRT, &o, &ow, &oh));
    free(src);
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("photo filter: all passed\n");
    return 0;
}
