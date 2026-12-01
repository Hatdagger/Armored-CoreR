/* Stick shaping (src/core/acr_stick.h): radial deadzone, output from 0
 * right after it with no jump, full tilt over the last few percent, never
 * longer than full on a diagonal, symmetric, and 8-way direction buttons. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "acr_stick.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main(void) {
    const int dead = ACR_STICK_RAW_MAX * ACR_STICK_DEADZONE_PCT / 100;
    const int full = ACR_STICK_RAW_MAX * (100 - ACR_STICK_EDGE_PCT) / 100;
    acr_stick s;

    /* Centre and inside the deadzone. */
    s = acr_stick_shape(0, 0);               EXPECT(s.x == 0 && s.y == 0);
    s = acr_stick_shape(dead, 0);            EXPECT(s.x == 0 && s.y == 0);
    s = acr_stick_shape(0, -dead);           EXPECT(s.x == 0 && s.y == 0);

    /* Radial: a diagonal whose axes are each inside the deadzone but whose
     * length is past it already moves (a per-axis deadzone would not). */
    s = acr_stick_shape(dead * 7 / 10, dead * 7 / 10);
    EXPECT(s.x == 0 && s.y == 0);            /* length 0.7 x 1.41 = 0.99 of the deadzone: inside */
    s = acr_stick_shape(dead * 9 / 10, dead * 9 / 10);
    EXPECT(s.x > 0 && s.y > 0 && s.x == s.y);

    /* Full tilt: the ends, and the outer edge counts as full. */
    s = acr_stick_shape(32767, 0);           EXPECT(s.x == 127 && s.y == 0);
    s = acr_stick_shape(-32768, 0);          EXPECT(s.x == -127 && s.y == 0);
    s = acr_stick_shape(0, -32768);          EXPECT(s.x == 0 && s.y == -127);
    s = acr_stick_shape(full, 0);            EXPECT(s.x == 127);
    s = acr_stick_shape(full - 400, 0);      EXPECT(s.x < 127 && s.x > 120);

    /* No jump: along one axis the output starts near 0 and never rises by
     * more than one step between neighbouring raw values; never falls. */
    {
        int last = 0, first = -1, ok = 1;
        for (int r = 0; r <= 32767; ++r) {
            const int v = acr_stick_shape(r, 0).x;
            if (v < last || v > last + 1) ok = 0;
            if (v && first < 0) first = r;
            last = v;
        }
        EXPECT(ok);
        EXPECT(first > dead && first < dead + 300);
        EXPECT(last == 127);
    }

    /* A diagonal is never longer than full tilt, and the direction holds. */
    for (int a = 0; a < 360; a += 3) {
        const double rad = a * 3.14159265358979 / 180.0;
        for (int r = dead + 1; r <= 46000; r += 997) {
            int rx = (int)lround(cos(rad) * r), ry = (int)lround(sin(rad) * r);
            if (rx > 32767) rx = 32767;
            if (rx < -32768) rx = -32768;
            if (ry > 32767) ry = 32767;
            if (ry < -32768) ry = -32768;
            s = acr_stick_shape(rx, ry);
            EXPECT(s.x * s.x + s.y * s.y <= 127 * 127);
            /* signs follow the input */
            EXPECT(!(s.x > 0 && rx < 0) && !(s.x < 0 && rx > 0) && !(s.y > 0 && ry < 0) && !(s.y < 0 && ry > 0));
        }
    }
    s = acr_stick_shape(32767, 32767);
    EXPECT(s.x == s.y && acr_stick_len(s) <= 127 && acr_stick_len(s) >= 125);

    /* Symmetric. */
    for (int i = 0; i < 2000; ++i) {
        const int rx = (int)(rand() % 65535) - 32767, ry = (int)(rand() % 65535) - 32767;
        const acr_stick a = acr_stick_shape(rx, ry), b = acr_stick_shape(-rx, -ry);
        EXPECT(a.x == -b.x && a.y == -b.y);
    }

    /* Direction buttons: 8 ways. */
    {
        int dx, dy;
        acr_stick_dirs((acr_stick){ 0, 0 }, &dx, &dy);      EXPECT(dx == 0 && dy == 0);
        acr_stick_dirs((acr_stick){ 127, 0 }, &dx, &dy);    EXPECT(dx == 1 && dy == 0);
        acr_stick_dirs((acr_stick){ 1, 0 }, &dx, &dy);      EXPECT(dx == 1 && dy == 0);
        acr_stick_dirs((acr_stick){ 89, 89 }, &dx, &dy);    EXPECT(dx == 1 && dy == 1);
        acr_stick_dirs((acr_stick){ 120, 30 }, &dx, &dy);   EXPECT(dx == 1 && dy == 0);   /* 14 degrees off x */
        acr_stick_dirs((acr_stick){ -40, -120 }, &dx, &dy); EXPECT(dx == 0 && dy == -1);  /* 18 degrees off y */
        acr_stick_dirs((acr_stick){ -60, -110 }, &dx, &dy); EXPECT(dx == -1 && dy == -1); /* 29 degrees off y */
        /* Around the circle: every push past the deadzone gives at least one
         * direction, and never one against the push. */
        int ok = 1;
        for (int a = 0; a < 360; ++a) {
            const double rad = a * 3.14159265358979 / 180.0;
            const acr_stick t = { (int8_t)lround(cos(rad) * 100), (int8_t)lround(sin(rad) * 100) };
            acr_stick_dirs(t, &dx, &dy);
            if (!dx && !dy) ok = 0;
            if (dx * t.x < 0 || dy * t.y < 0) ok = 0;
        }
        EXPECT(ok);
    }

    if (failures) { printf("%d FAILED\n", failures); return 1; }
    printf("stick: all passed (deadzone %d, full from %d)\n", dead, full);
    return 0;
}
