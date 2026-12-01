#include "acr_stick.h"

/* Whole square root, rounded down. */
static uint32_t isqrt64(uint64_t v) {
    uint64_t r = 0, bit = (uint64_t)1 << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return (uint32_t)r;
}

static int clamp_raw(int v) {
    return v > ACR_STICK_RAW_MAX ? ACR_STICK_RAW_MAX : v < -ACR_STICK_RAW_MAX ? -ACR_STICK_RAW_MAX : v;
}

acr_stick acr_stick_shape(int raw_x, int raw_y) {
    acr_stick s = { 0, 0 };
    const int64_t x = clamp_raw(raw_x), y = clamp_raw(raw_y);
    const int64_t len = isqrt64((uint64_t)(x * x + y * y));
    const int64_t dead = (int64_t)ACR_STICK_RAW_MAX * ACR_STICK_DEADZONE_PCT / 100;
    const int64_t full = (int64_t)ACR_STICK_RAW_MAX * (100 - ACR_STICK_EDGE_PCT) / 100;
    if (len <= dead) return s;
    /* The length past the deadzone, rescaled so it starts from 0. */
    int64_t mag = len >= full ? ACR_STICK_FULL : (len - dead) * ACR_STICK_FULL / (full - dead);
    if (mag > ACR_STICK_FULL) mag = ACR_STICK_FULL;
    /* The same direction at that length. Rounded toward zero, so the
     * result is never longer than mag (a diagonal never beats a straight
     * push) and a straight full push is exactly 127. */
    s.x = (int8_t)(x * mag / len);
    s.y = (int8_t)(y * mag / len);
    return s;
}

int acr_stick_len(acr_stick s) {
    const int64_t x = s.x, y = s.y;
    const int len = (int)isqrt64((uint64_t)(x * x + y * y));
    return len > ACR_STICK_FULL ? ACR_STICK_FULL : len;
}

void acr_stick_dirs(acr_stick s, int *dx, int *dy) {
    const int len = acr_stick_len(s);
    int ox = 0, oy = 0;
    if (len) {
        /* sin 22.5 degrees = 0.383, about 98 / 256 */
        const int ax = s.x < 0 ? -s.x : s.x, ay = s.y < 0 ? -s.y : s.y;
        if (ax * 256 > len * 98) ox = s.x < 0 ? -1 : 1;
        if (ay * 256 > len * 98) oy = s.y < 0 ? -1 : 1;
    }
    if (dx) *dx = ox;
    if (dy) *dy = oy;
}
