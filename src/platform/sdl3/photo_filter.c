/* Photo mode's pictures (photo_filter.h). */
#include "photo_filter.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SIG_W 640
#define SIG_H 480

const char *photo_style_name(int style) {
    switch (style) {
    case PHOTO_CRT: return "CRT";
    case PHOTO_CRT_FLAT: return "CRT FLAT";
    case PHOTO_CLEAN: return "CLEAN";
    default: return "?";
    }
}

static const uint8_t *px(const uint8_t *src, int sw, int sh, int bottom_up, int x, int y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= sw) x = sw - 1;
    if (y >= sh) y = sh - 1;
    const int row = bottom_up ? sh - 1 - y : y;
    return src + ((size_t)row * (size_t)sw + (size_t)x) * 4;
}

/* The picture's middle 4:3 averaged down to the 640 x 480 signal (linear-ish light, floats). */
static void to_signal(const uint8_t *src, int sw, int sh, int bottom_up, float *sig) {
    int cw = sw, ch = sh;
    if (cw * 3 > ch * 4) cw = ch * 4 / 3; else ch = cw * 3 / 4;
    if (cw < 1) cw = 1;
    if (ch < 1) ch = 1;
    const int ox = (sw - cw) / 2, oy = (sh - ch) / 2;
    for (int y = 0; y < SIG_H; ++y) {
        const float fy0 = (float)y * (float)ch / SIG_H, fy1 = (float)(y + 1) * (float)ch / SIG_H;
        for (int x = 0; x < SIG_W; ++x) {
            const float fx0 = (float)x * (float)cw / SIG_W, fx1 = (float)(x + 1) * (float)cw / SIG_W;
            float acc[3] = { 0, 0, 0 };
            int n = 0;
            /* a few taps across the cell (it is at most a few pixels wide) */
            for (int ty = 0; ty < 2; ++ty)
                for (int tx = 0; tx < 2; ++tx) {
                    const int sx = ox + (int)(fx0 + (fx1 - fx0) * (0.25f + 0.5f * (float)tx));
                    const int sy = oy + (int)(fy0 + (fy1 - fy0) * (0.25f + 0.5f * (float)ty));
                    const uint8_t *p = px(src, sw, sh, bottom_up, sx, sy);
                    for (int c = 0; c < 3; ++c) acc[c] += (float)p[c] / 255.0f;
                    ++n;
                }
            float *o = sig + ((size_t)y * SIG_W + (size_t)x) * 3;
            for (int c = 0; c < 3; ++c) { const float v = acc[c] / (float)n; o[c] = v * v; }   /* to light (gamma 2) */
        }
    }
}

static float sample(const float *sig, float x, float y, int c) {
    /* bilinear across the line (the beam's softness), nearest line */
    int yi = (int)y;
    if (yi < 0) yi = 0;
    if (yi >= SIG_H) yi = SIG_H - 1;
    x -= 0.5f;
    int x0 = (int)floorf(x);
    const float t = x - (float)x0;
    int x1 = x0 + 1;
    if (x0 < 0) x0 = 0;
    if (x1 < 0) x1 = 0;
    if (x0 >= SIG_W) x0 = SIG_W - 1;
    if (x1 >= SIG_W) x1 = SIG_W - 1;
    const float *row = sig + (size_t)yi * SIG_W * 3;
    return row[x0 * 3 + c] * (1.0f - t) + row[x1 * 3 + c] * t;
}

int photo_filter(const uint8_t *src, int sw, int sh, int bottom_up, int style, uint8_t **out, int *ow, int *oh) {
    if (!src || sw < 1 || sh < 1 || !out || !ow || !oh) return 0;
    *out = NULL;
    if (style == PHOTO_CLEAN) {
        uint8_t *o = malloc((size_t)sw * (size_t)sh * 4);
        if (!o) return 0;
        for (int y = 0; y < sh; ++y) {
            memcpy(o + (size_t)y * (size_t)sw * 4, px(src, sw, sh, bottom_up, 0, y), (size_t)sw * 4);
            for (int x = 0; x < sw; ++x) o[((size_t)y * (size_t)sw + (size_t)x) * 4 + 3] = 255;
        }
        *out = o; *ow = sw; *oh = sh;
        return 1;
    }
    float *sig = malloc((size_t)SIG_W * SIG_H * 3 * sizeof(float));
    const int W = SIG_W * 2, H = SIG_H * 2;
    uint8_t *o = malloc((size_t)W * (size_t)H * 4);
    if (!sig || !o) { free(sig); free(o); return 0; }
    to_signal(src, sw, sh, bottom_up, sig);
    const int curved = style == PHOTO_CRT;
    const float k = curved ? 0.045f : 0.0f;
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint8_t *d = o + ((size_t)y * (size_t)W + (size_t)x) * 4;
            float u = ((float)x + 0.5f) / (float)W * 2.0f - 1.0f, v = ((float)y + 0.5f) / (float)H * 2.0f - 1.0f;
            if (curved) {   /* the glass's curve, scaled so the middle keeps its size */
                const float u2 = u * (1.0f + k * v * v), v2 = v * (1.0f + k * u * u);
                u = u2 * (1.0f - k * 0.5f); v = v2 * (1.0f - k * 0.5f);
            }
            if (u < -1.0f || u > 1.0f || v < -1.0f || v > 1.0f) { d[0] = d[1] = d[2] = 0; d[3] = 255; continue; }
            const float sx = (u + 1.0f) * 0.5f * SIG_W, sy = (v + 1.0f) * 0.5f * SIG_H;
            /* scanlines: every other row of the picture is the gap between two beams
             * (kept straight on the picture: bent with the glass, two rows a line
             * beat into rings) */
            const float beam = (y & 1) ? 0.42f : 1.0f;
            /* the shadow mask: every third column leans red, green, blue */
            const int stripe = x % 3;
            float lum = 0;
            float rgb[3];
            for (int c = 0; c < 3; ++c) {
                float l = sample(sig, sx, sy, c);
                lum += l;
                const float mask = stripe == c ? 1.0f : 0.78f;
                rgb[c] = l * beam * mask;
            }
            /* glow: bright parts bleed a little past the lines and the mask */
            const float glow = lum / 3.0f;
            float vig = 1.0f;
            if (curved) {
                const float e = (1.0f - u * u) * (1.0f - v * v);
                vig = e < 0.02f ? e / 0.02f : 1.0f;   /* rounded, dark corners */
                vig *= 0.82f + 0.18f * sqrtf(e > 0 ? e : 0);
            }
            for (int c = 0; c < 3; ++c) {
                float l = (rgb[c] * 1.45f + glow * 0.16f) * vig;
                if (l > 1.0f) l = 1.0f;
                d[c] = (uint8_t)(sqrtf(l) * 255.0f + 0.5f);   /* back from light */
            }
            d[3] = 255;
        }
    free(sig);
    *out = o; *ow = W; *oh = H;
    return 1;
}
