/* [Gen2] acr-import's zlib compressor (tools/acr_import/acr_deflate.c) read
 * back by the game's inflate and PNG reader (src/model/acr_png.c): empty,
 * tiny, random, repetitive and long inputs, and an indexed PNG. Gen 2 project. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_deflate.h"
#include "acr_png.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 8; }

static size_t round_trip(const uint8_t *in, size_t n, const char *what) {
    size_t zn = 0;
    uint8_t *z = acr_zlib_compress(in, n, &zn);
    CHECK(z != NULL);
    if (!z) return 0;
    uint8_t *back = malloc(n + 1);
    const long got = acr_inflate_zlib(z, zn, back, n + 1);
    if (got != (long)n || (n && memcmp(back, in, n))) { printf("FAIL round trip: %s (%zu bytes, got %ld)\n", what, n, got); ++fails; }
    free(back);
    free(z);
    return zn;
}

int main(void) {
    static uint8_t buf[3 << 20];
    round_trip(buf, 0, "empty");
    buf[0] = 'A';
    round_trip(buf, 1, "one byte");
    memcpy(buf, "abcabcabcabcabcabcabcabc", 24);
    round_trip(buf, 24, "short repeat");
    for (size_t i = 0; i < 200000; ++i) buf[i] = (uint8_t)rnd();
    CHECK(round_trip(buf, 200000, "random") < 200000 + 2000);   /* no worse than stored, near enough */
    memset(buf, 0, sizeof buf);
    CHECK(round_trip(buf, sizeof buf, "3 MB of zeros") < 20000);
    for (size_t i = 0; i < sizeof buf; ++i)   /* model-like: repeated runs, small alphabet, long-range copies */
        buf[i] = (i % 7000 < 3000) ? (uint8_t)(i % 16) : (uint8_t)(rnd() % 5);
    const size_t z = round_trip(buf, sizeof buf, "mixed");
    CHECK(z < sizeof buf / 2);
    for (size_t i = 0; i < 70000; ++i) buf[i] = (uint8_t)(i * 7 / 300);   /* every length/distance code */
    round_trip(buf, 70000, "ramps");

    /* an indexed 64x32 PNG with transparency */
    static uint8_t px[64 * 32], pal[768], alpha[256];
    for (int i = 0; i < 64 * 32; ++i) px[i] = (uint8_t)((i / 64 + i % 64 / 8) % 6);
    for (int i = 0; i < 256; ++i) { pal[3 * i] = (uint8_t)i; pal[3 * i + 1] = (uint8_t)(255 - i); pal[3 * i + 2] = 7; alpha[i] = (uint8_t)(i * 3); }
    size_t pn = 0;
    uint8_t *png = acr_png8_encode(64, 32, px, pal, alpha, &pn);
    CHECK(png != NULL && pn < 64 * 32 / 2 + 768 + 256 + 100);
    acr_image img;
    memset(&img, 0, sizeof img);
    CHECK(png && acr_png_decode(png, pn, &img));
    CHECK(img.w == 64 && img.h == 32 && img.indexed);
    if (img.pixels && img.indexed) CHECK(!memcmp(img.pixels, px, sizeof px));
    CHECK(img.palette[5][0] == 5 && img.palette[5][1] == 250 && img.palette[5][3] == 15);
    acr_image_free(&img);
    free(png);
    CHECK(acr_png8_encode(0, 4, px, pal, NULL, &pn) == NULL);

    if (!fails) printf("gen2_deflate: ok\n");
    return fails ? 1 : 0;
}
