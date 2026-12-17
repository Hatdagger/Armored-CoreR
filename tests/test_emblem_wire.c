/* Emblems over the network (acr_emblem_wire.h): a disc emblem (64 x 64, 16
 * colours) comes back exactly; a player's 256 x 256 picture comes back at
 * 128 x 128, exactly when it has few colours and close when it has many;
 * every packed emblem fits ACR_EMBLEM_WIRE_MAX; cut, bent or foreign bytes
 * are refused (they come from another PC). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_emblem_wire.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static uint32_t seed = 777;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }

static uint8_t big[256 * 256 * 4], back[128 * 128 * 4], wire[ACR_EMBLEM_WIRE_MAX];

int main(void) {
    /* a disc emblem: 64 x 64, 16 colours, see-through background */
    static uint8_t disc[64 * 64 * 4];
    for (int i = 0; i < 64 * 64; ++i) {
        const int x = i % 64, y = i / 64, c = (x / 8 + y / 8) % 16;
        uint8_t *p = disc + 4 * i;
        if ((x - 32) * (x - 32) + (y - 32) * (y - 32) > 900) { memset(p, 0, 4); continue; }
        p[0] = (uint8_t)(c * 16); p[1] = (uint8_t)(255 - c * 8); p[2] = (uint8_t)(c * 5); p[3] = 255;
    }
    int n = acr_emblem_wire_pack(disc, 64, 0, wire, sizeof wire);
    EXPECT(n > 0 && n < 4096);
    int smooth = -1;
    EXPECT(acr_emblem_wire_unpack(wire, n, back, &smooth) == 64);
    EXPECT(smooth == 0);
    EXPECT(!memcmp(back, disc, sizeof disc));
    printf("disc emblem: %d bytes\n", n);

    /* every cut is refused */
    for (int cut = 0; cut < n; ++cut) EXPECT(acr_emblem_wire_unpack(wire, cut, back, &smooth) == 0);
    /* trailing bytes too */
    wire[n] = 0;
    EXPECT(acr_emblem_wire_unpack(wire, n + 1, back, &smooth) == 0);
    /* an index past the palette */
    {
        uint8_t bad[64];
        int o = 0;
        bad[o++] = 'E'; bad[o++] = 'W'; bad[o++] = 1; bad[o++] = 0; bad[o++] = 0; bad[o++] = 1;   /* 2 colours */
        memset(bad + o, 9, 8); o += 8;
        for (int k = 0; k < 32; ++k) { bad[o] = 127; bad[o + 1] = 2; }   /* not filled; just the index check */
        bad[o++] = 127; bad[o++] = 2;
        EXPECT(acr_emblem_wire_unpack(bad, o, back, &smooth) == 0);
    }
    /* random garbage never crashes and is (almost always) refused */
    for (int t = 0; t < 2000; ++t) {
        const int len = 6 + (int)(rnd() % 3000);
        for (int i = 0; i < len; ++i) wire[i] = (uint8_t)rnd();
        wire[0] = 'E'; wire[1] = 'W'; wire[2] = 1; wire[3] = (uint8_t)(rnd() & 1); wire[4] = 0;
        (void)acr_emblem_wire_unpack(wire, len, back, &smooth);
    }

    /* a player's picture with few colours: 256 x 256 in 2 x 2 blocks */
    for (int i = 0; i < 256 * 256; ++i) {
        const int x = i % 256 / 2, y = i / 256 / 2, c = (x / 16 * 3 + y / 16) % 40;
        uint8_t *p = big + 4 * i;
        if (x < 4) { memset(p, 0, 4); continue; }
        p[0] = (uint8_t)(c * 6); p[1] = (uint8_t)(c * 3); p[2] = (uint8_t)(250 - c * 6); p[3] = 255;
    }
    n = acr_emblem_wire_pack(big, 256, 1, wire, sizeof wire);
    EXPECT(n > 0);
    EXPECT(acr_emblem_wire_unpack(wire, n, back, &smooth) == 128);
    EXPECT(smooth == 1);
    int same = 1;
    for (int y = 0; y < 128 && same; ++y)
        for (int x = 0; x < 128 && same; ++x) same = !memcmp(back + 4 * (y * 128 + x), big + 4 * (2 * y * 256 + 2 * x), 4);
    EXPECT(same);
    printf("player picture, 40 colours: %d bytes\n", n);

    /* a photo-like picture: every pixel its own colour, soft alpha edge */
    for (int i = 0; i < 256 * 256; ++i) {
        uint8_t *p = big + 4 * i;
        const int x = i % 256, y = i / 256;
        p[0] = (uint8_t)x; p[1] = (uint8_t)y; p[2] = (uint8_t)(rnd() & 255);
        p[3] = x < 8 ? 0 : x < 16 ? (uint8_t)((x - 8) * 32) : 255;
    }
    n = acr_emblem_wire_pack(big, 256, 1, wire, sizeof wire);
    EXPECT(n > 0 && n <= ACR_EMBLEM_WIRE_MAX);
    EXPECT(acr_emblem_wire_unpack(wire, n, back, &smooth) == 128);
    long err = 0, see = 0;
    for (int y = 0; y < 128; ++y)
        for (int x = 0; x < 128; ++x) {
            const uint8_t *b = back + 4 * (y * 128 + x);
            if (x < 4) see += b[3] != 0;   /* see-through stays see-through */
            for (int c = 0; c < 2; ++c) { const long e = (long)b[c] - (c ? 2 * y : 2 * x); err += e < 0 ? -e : e; }
        }
    EXPECT(see == 0);
    EXPECT(err / (128 * 128 * 2) < 24);   /* red and green (the smooth ramps) stay close */
    printf("photo: %d bytes, mean ramp error %ld\n", n, err / (128 * 128 * 2));

    /* worst case: noise in all channels still fits */
    for (int i = 0; i < 256 * 256 * 4; ++i) big[i] = (uint8_t)rnd();
    n = acr_emblem_wire_pack(big, 256, 1, wire, sizeof wire);
    EXPECT(n > 0 && n <= ACR_EMBLEM_WIRE_MAX);
    EXPECT(acr_emblem_wire_unpack(wire, n, back, &smooth) == 128);
    printf("noise: %d bytes\n", n);

    EXPECT(acr_emblem_wire_check(wire, n) != 0);
    EXPECT(acr_emblem_wire_pack(big, 100, 0, wire, sizeof wire) == 0);
    EXPECT(acr_emblem_wire_pack(big, 256, 0, wire, 100) == 0);

    /* base64 (ghost pilots, 2026-12-16): a round trip of the worst case,
     * every tail length, and bad text refused */
    {
        static char b64[ACR_EMBLEM_WIRE_B64_MAX];
        static uint8_t again[ACR_EMBLEM_WIRE_MAX];
        const int bn = acr_emblem_wire_b64_encode(wire, n, b64, sizeof b64);
        EXPECT(bn > 0 && bn == ((n + 2) / 3) * 4);
        EXPECT(acr_emblem_wire_b64_decode(b64, bn, again, sizeof again) == n);
        EXPECT(memcmp(again, wire, (size_t)n) == 0);
        for (int len = 1; len <= 5; ++len) {
            const int k = acr_emblem_wire_b64_encode(wire, len, b64, sizeof b64);
            EXPECT(acr_emblem_wire_b64_decode(b64, k, again, sizeof again) == len && !memcmp(again, wire, (size_t)len));
        }
        EXPECT(acr_emblem_wire_b64_encode((const uint8_t *)"Man", 3, b64, sizeof b64) == 4 && !strcmp(b64, "TWFu"));
        EXPECT(acr_emblem_wire_b64_encode((const uint8_t *)"Ma", 2, b64, sizeof b64) == 4 && !strcmp(b64, "TWE="));
        EXPECT(acr_emblem_wire_b64_decode("TWE", 3, again, sizeof again) == 0);       /* bad length */
        EXPECT(acr_emblem_wire_b64_decode("TW=u", 4, again, sizeof again) == 0);      /* data after padding */
        EXPECT(acr_emblem_wire_b64_decode("TW\"u", 4, again, sizeof again) == 0);     /* outside the alphabet */
        EXPECT(acr_emblem_wire_b64_decode("TWFu", 4, again, 2) == 0);                 /* too small */
        EXPECT(acr_emblem_wire_b64_encode(wire, 3, b64, 4) == 0);                     /* no room for the 0 */
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("emblem wire: all good\n");
    return 0;
}
