#include "acr_vision.h"

/* Below this strength (HSV saturation) or brightness a colour is a grey and
 * stays as it is (the menus' cream, steel and the dark glass). */
#define MIN_STRENGTH 0.40f
#define MIN_BRIGHT   0.08f

static float clamp1(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static void to_hsv(float r, float g, float b, float *h, float *s, float *v) {
    const float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const float d = mx - mn;
    float hh = 0.0f;
    if (d > 0.0f) {
        if (mx == r) { hh = 60.0f * ((g - b) / d); if (hh < 0.0f) hh += 360.0f; }
        else if (mx == g) hh = 60.0f * ((b - r) / d + 2.0f);
        else hh = 60.0f * ((r - g) / d + 4.0f);
    }
    *h = hh;
    *s = mx > 0.0f ? d / mx : 0.0f;
    *v = mx;
}

static void from_hsv(float h, float s, float v, float *r, float *g, float *b) {
    while (h < 0.0f) h += 360.0f;
    while (h >= 360.0f) h -= 360.0f;
    const float k = v * s, hp = h / 60.0f;
    const int sector = (int)hp;
    float f = hp - (float)(sector & ~1);   /* hp mod 2 */
    const float x = k * (1.0f - (f > 1.0f ? f - 1.0f : 1.0f - f)), m = v - k;
    float rr = 0, gg = 0, bb = 0;
    switch (sector % 6) {
    case 0: rr = k; gg = x; break;
    case 1: rr = x; gg = k; break;
    case 2: gg = k; bb = x; break;
    case 3: gg = x; bb = k; break;
    case 4: rr = x; bb = k; break;
    default: rr = k; bb = x; break;
    }
    *r = rr + m; *g = gg + m; *b = bb + m;
}

static uint8_t byte_of(float v) { return (uint8_t)(clamp1(v) * 255.0f + 0.5f); }

void acr_vision_map(int mode, uint8_t *r, uint8_t *g, uint8_t *b) {
    if (mode <= ACR_VISION_STANDARD || mode >= ACR_VISION_COUNT) return;
    float h, s, v;
    to_hsv(*r / 255.0f, *g / 255.0f, *b / 255.0f, &h, &s, &v);
    if (s < MIN_STRENGTH || v < MIN_BRIGHT) return;
    if (mode == ACR_VISION_RED_GREEN) {
        if (h >= 75.0f && h < 165.0f) {          /* greens -> sky blue, a third of the old spread kept */
            h = 200.0f + (h - 120.0f) * 0.35f;
            s *= 0.85f;
            v = clamp1(v * 1.20f);
        } else if (h >= 340.0f || h < 15.0f) {   /* reds -> brighter vermilion */
            h = 10.0f;
            v = clamp1(v * 1.15f);
        } else {
            return;                               /* yellows, oranges, blues, pinks: safe already */
        }
    } else {
        if (h >= 40.0f && h < 75.0f) {           /* yellows -> near white */
            s *= 0.15f;
            v = clamp1(v * 1.05f);
        } else if (h >= 165.0f && h < 260.0f) {  /* cyans and blues -> pink */
            h = 320.0f;
            s *= 0.70f;
            v = clamp1(v * 1.15f);
        } else {
            return;
        }
    }
    float fr, fg, fb;
    from_hsv(h, s, v, &fr, &fg, &fb);
    *r = byte_of(fr); *g = byte_of(fg); *b = byte_of(fb);
}
