#include "acr_gen1_anim.h"

#include <stddef.h>

/* EXE 0x800135DC: step = total / frames, the remainder handed out with a
 * counter that starts at (frames + 1) / 2. C division truncates toward zero,
 * as the R3000's div does. */
void acr_gen1_stepper_init(acr_gen1_stepper *s, int frames, int total) {
    if (frames <= 0) frames = 1;
    const int q = total / frames;
    int r = total % frames;
    if (r < 0) r = -r;
    s->frames = (int16_t)frames;
    s->counter = (int16_t)((frames + 1) >> 1);
    s->dec = (int16_t)r;
    s->step = (int16_t)q;
    s->step_alt = (int16_t)(total < 0 ? q - 1 : q + 1);
}

/* VS engine 0x80054FF8: counter -= remainder; when it runs out, take the
 * longer step and refill the counter. */
int16_t acr_gen1_stepper_next(acr_gen1_stepper *s) {
    const int16_t c = (int16_t)(s->counter - s->dec);
    if (c > 0) {
        s->counter = c;
        return s->step;
    }
    s->counter = (int16_t)(c + s->frames);
    return s->step_alt;
}

int acr_gen1_root_span(const acr_gen1_root_track *t, unsigned frame,
                       int32_t delta[3], unsigned *frames) {
    uint16_t prev_frame = 0;
    int32_t px = 0, py = 0, pz = 0;
    for (uint16_t i = 0; i < t->count; ++i) {
        const acr_gen1_root_key *k = &t->keys[i];
        if (frame < k->frame) {
            delta[0] = k->x - px;
            delta[1] = k->y - py;
            delta[2] = k->z - pz;
            *frames = (unsigned)(k->frame - prev_frame);
            return 1;
        }
        prev_frame = k->frame;
        px = k->x; py = k->y; pz = k->z;
    }
    return 0;
}

#include "acr_gen1_sqrt.inc"

/* Boot program 0x80028E74: with z the count of leading zero bits, cut down
 * to an even number, the top eight bits of v (64..255) pick a table value,
 * shifted back by half the bits taken off. A value with its top bit set
 * never reaches the movement code; it is read here as unsigned. */
uint32_t acr_gen1_sqrt0(uint32_t v) {
    if (!v) return 0;
    int z = 0;
    while (!(v & (0x80000000u >> z))) ++z;
    z &= ~1;
    const uint32_t m = z >= 24 ? v << (z - 24) : v >> (24 - z);
    return ((uint32_t)k_sqrt0[m - 64] << ((31 - z) >> 1)) >> 12;
}

static int32_t wrap16(int32_t v) {
    v &= 0xFFFF;
    return v >= 0x8000 ? v - 0x10000 : v;
}

int acr_gen1_root_span_at(const acr_gen1_root_track *t, unsigned frame,
                          int32_t delta[3], unsigned *frames) {
    if (!t->count) return 0;
    const acr_gen1_root_key *k = t->keys;
    if (frame == 0) {                               /* 0x80054338: the first key, from the start */
        delta[0] = k[0].x; delta[1] = k[0].y; delta[2] = k[0].z;
        *frames = k[0].frame ? k[0].frame : 1;
        return 1;
    }
    unsigned i = 0;
    while (i < t->count && k[i].frame < frame) ++i;
    if (i >= t->count) return 0;
    if (k[i].frame == frame) {                      /* on a key: to the next one */
        if (i + 1 >= t->count) return 0;
        delta[0] = wrap16(k[i + 1].x - k[i].x);
        delta[1] = wrap16(k[i + 1].y - k[i].y);
        delta[2] = wrap16(k[i + 1].z - k[i].z);
        *frames = (unsigned)(k[i + 1].frame - frame);
        return 1;
    }
    /* Between two keys (0x80054554). */
    int32_t from[3] = { 0, 0, 0 }, from_frame = 0;
    unsigned to = i;
    if (i + 1 < t->count) {                         /* the span after the next key */
        from[0] = k[i].x; from[1] = k[i].y; from[2] = k[i].z;
        from_frame = k[i].frame;
        to = i + 1;
    } else if (i > 0) {                             /* the last key: this span */
        from[0] = k[i - 1].x; from[1] = k[i - 1].y; from[2] = k[i - 1].z;
        from_frame = k[i - 1].frame;
    } else if (t->limit_xz || t->limit_y) {
        /* A single key: the game steps back onto the record's own header
         * and reads it as a key (frame = the sideways limit, then the up
         * limit, the length and the key count as x, y, z). It makes a
         * back start entered part-way shuffle a unit or two sideways. */
        from[0] = wrap16(t->limit_y); from[1] = t->length; from[2] = t->count;
        from_frame = t->limit_xz;
    }                                               /* made-up tracks with no header: from the start */
    int32_t n = (int32_t)k[to].frame - (int32_t)frame;
    const int32_t span = (int32_t)k[to].frame - from_frame;
    if (span == 0 || n <= 0) return 0;
    int32_t d[3] = { wrap16(k[to].x - from[0]), wrap16(k[to].y - from[1]), wrap16(k[to].z - from[2]) };
    for (int a = 0; a < 3; ++a) d[a] = wrap16(d[a] * n / span);
    if (t->limit_xz || t->limit_y) {
        const int32_t lim[3] = { (t->limit_xz >> 2) << 2, (t->limit_y >> 2) << 1, (t->limit_xz >> 2) << 2 };
        int32_t c[3] = { d[0], d[1], d[2] };
        int cut = 0;
        for (int a = 0; a < 3; ++a) {
            if (c[a] > lim[a]) { c[a] = lim[a]; cut = 1; }
            else if (c[a] < -lim[a]) { c[a] = -lim[a]; cut = 1; }
        }
        if (cut) {
            const uint32_t whole = acr_gen1_sqrt0((uint32_t)(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
            const uint32_t part = acr_gen1_sqrt0((uint32_t)(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]));
            if (whole) n = (int32_t)((uint32_t)n * part / whole);
            d[0] = c[0]; d[1] = c[1]; d[2] = c[2];
        }
    }
    delta[0] = d[0]; delta[1] = d[1]; delta[2] = d[2];
    *frames = (unsigned)(n > 0 ? n : 1);
    return 1;
}
