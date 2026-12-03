#include "acr_gen1_garage.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

acr_gen1_category acr_gen1_slot_category(acr_gen1_slot slot) {
    if (slot <= ACR_GEN1_SLOT_BACK_L) return (acr_gen1_category)slot;
    if (slot == ACR_GEN1_SLOT_BACK_R) return ACR_GEN1_CAT_BACK;
    return (acr_gen1_category)(slot - 1);
}

static int required(acr_gen1_slot s) {
    return s == ACR_GEN1_SLOT_HEAD || s == ACR_GEN1_SLOT_CORE || s == ACR_GEN1_SLOT_ARMS ||
           s == ACR_GEN1_SLOT_LEGS || s == ACR_GEN1_SLOT_GENERATOR || s == ACR_GEN1_SLOT_FCS;
}

void acr_gen1_hangar_new(acr_gen1_hangar *h, const uint8_t start[ACR_GEN1_SLOT_COUNT],
                         uint16_t start_options, int32_t credits) {
    memset(h, 0, sizeof *h);
    h->credits = credits;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        h->fitted[s] = start[s];
        if (start[s] < ACR_GEN1_PART_MAX) ++h->owned[acr_gen1_slot_category((acr_gen1_slot)s)][start[s]];
    }
    h->options = start_options;
#if ACR_GEN1_MODERN_ENABLED
    h->owned[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT] = 1;   /* the choice is there from the start */
#endif
    for (unsigned b = 0; b < ACR_GEN1_OPTION_MAX; ++b)
        if (start_options & (1u << b)) ++h->owned[ACR_GEN1_CAT_OPTION][b];
}

void acr_gen1_paint_fill(uint8_t paint[4][4][3], const uint8_t colours[4][3]) {
    for (int p = 0; p < 4; ++p)
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 3; ++k)
                paint[p][c][k] = colours[c][k] > ACR_GEN1_PAINT_MAX ? ACR_GEN1_PAINT_MAX : colours[c][k];
}

void acr_gen1_paint_set(uint8_t paint[4][4][3], int part, int colour, int channel, int value) {
    if (part < 0 || part > ACR_GEN1_PAINT_GENERAL || colour < 0 || colour > 3 || channel < 0 || channel > 2) return;
    const uint8_t v = (uint8_t)(value < 0 ? 0 : value > ACR_GEN1_PAINT_MAX ? ACR_GEN1_PAINT_MAX : value);
    if (part != ACR_GEN1_PAINT_GENERAL) { paint[part][colour][channel] = v; return; }
    paint[ACR_GEN1_PAINT_CORE][colour][channel] = v;
    for (int p = 0; p < 4; ++p)
        if (p != ACR_GEN1_PAINT_CORE) memcpy(paint[p], paint[ACR_GEN1_PAINT_CORE], sizeof paint[p]);
}

/* RANDOM's numbers: xorshift32, never 0. */
static uint32_t rnd_next(uint32_t *s) {
    uint32_t x = *s ? *s : 0x9E3779B9u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *s = x;
}
static float rnd01(uint32_t *s) { return (float)(rnd_next(s) >> 8) / 16777216.0f; }
static float rnd_in(uint32_t *s, float lo, float hi) { return lo + (hi - lo) * rnd01(s); }

/* Hue 0..360, saturation and value 0..1, into paint values 0..64. The shown
 * shade is about half the paint value (the ramp, acr_colour_ramp), so a full
 * value of 1 is 62: bright without washing the shadows out. */
static void hsv_paint(float h, float s, float v, uint8_t out[3]) {
    while (h < 0) h += 360.0f;
    while (h >= 360.0f) h -= 360.0f;
    const float c = v * s, hp = h / 60.0f;
    float mod2 = hp - 2.0f * (float)(int)(hp * 0.5f) - 1.0f;   /* fmod(hp, 2) - 1, hp >= 0 */
    if (mod2 < 0) mod2 = -mod2;
    const float x = c * (1.0f - mod2);
    float r = 0, g = 0, b = 0;
    if (hp < 1) { r = c; g = x; } else if (hp < 2) { r = x; g = c; } else if (hp < 3) { g = c; b = x; }
    else if (hp < 4) { g = x; b = c; } else if (hp < 5) { r = x; b = c; } else { r = c; b = x; }
    const float m = v - c, rgb[3] = { r + m, g + m, b + m };
    for (int k = 0; k < 3; ++k) {
        int n = (int)(rgb[k] * 62.0f + 0.5f);
        out[k] = (uint8_t)(n < 0 ? 0 : n > ACR_GEN1_PAINT_MAX ? ACR_GEN1_PAINT_MAX : n);
    }
}

void acr_gen1_paint_random(uint8_t paint[4][4][3], int part, uint32_t seed) {
    if (part < 0 || part > ACR_GEN1_PAINT_GENERAL) return;
    uint32_t s = seed ^ 0xA5C3E1F7u;
    rnd_next(&s); rnd_next(&s);
    uint8_t col[4][3];
    const float hue = rnd_in(&s, 0, 360);
    /* About 1 in 5 is a muted, military look; the rest are coloured. */
    const int muted = rnd_next(&s) % 5 == 0;
    const float bs = muted ? rnd_in(&s, 0.0f, 0.25f) : rnd_in(&s, 0.35f, 0.9f);
    const float bv = rnd_in(&s, 0.45f, 0.95f);
    hsv_paint(hue, bs, bv, col[ACR_GEN1_COLOUR_BASE]);
    static const float k_turn[5] = { 0, 30, 180, 120, -30 };   /* shade, close, opposite, a third, close */
    const float oh = hue + k_turn[rnd_next(&s) % 5];
    const float ov = bv > 0.7f ? bv - rnd_in(&s, 0.25f, 0.4f) : bv + rnd_in(&s, 0.2f, 0.35f);
    hsv_paint(oh, muted ? rnd_in(&s, 0.0f, 0.3f) : rnd_in(&s, 0.3f, 0.85f), ov > 1 ? 1 : ov, col[ACR_GEN1_COLOUR_OPTIONAL]);
    /* DETAIL: the accent (lights, stripes), strong and bright. */
    const float dh = rnd_next(&s) % 2 ? hue + 180.0f + rnd_in(&s, -40, 40) : rnd_in(&s, 0, 360);
    hsv_paint(dh, rnd_in(&s, 0.6f, 1.0f), rnd_in(&s, 0.75f, 1.0f), col[ACR_GEN1_COLOUR_DETAIL]);
    /* JOINT: dark metal, a touch of the base hue. */
    hsv_paint(hue, rnd_in(&s, 0.0f, 0.3f), rnd_in(&s, 0.15f, 0.4f), col[ACR_GEN1_COLOUR_JOINT]);
    for (int p = 0; p < 4; ++p)
        if (part == ACR_GEN1_PAINT_GENERAL || p == part) memcpy(paint[p], col, sizeof paint[p]);
}

static uint8_t c8_paint(int c) { const int v = (c * 62 + 127) / 255; return (uint8_t)(v > ACR_GEN1_PAINT_MAX ? ACR_GEN1_PAINT_MAX : v); }

int acr_gen1_paint_from_image(uint8_t paint[4][4][3], const uint8_t *rgba, int n) {
    if (!rgba || n <= 0) return 0;
    /* 4 bits a channel: 4096 bins, each with its pixel count and colour sums
     * (so a bin's colour is its pixels' average, not the bin's corner). */
    enum { BINS = 4096 };
    uint32_t *count = calloc(BINS, sizeof *count), (*sum)[3] = calloc(BINS, sizeof *sum);
    if (!count || !sum) { free(count); free(sum); return 0; }
    for (int i = 0; i < n; ++i) {
        const uint8_t *p = rgba + 4 * (size_t)i;
        if (p[3] < 128) continue;
        const int b = (p[0] >> 4) << 8 | (p[1] >> 4) << 4 | p[2] >> 4;
        ++count[b];
        for (int k = 0; k < 3; ++k) sum[b][k] += p[k];
    }
    int pick[4][3], got = 0;
    /* First pass: colours clearly apart (a shade or two of the same colour
     * counts once). Second pass: anything left, most used first. */
    for (int pass = 0; pass < 2 && got < 4; ++pass) {
        uint8_t used[BINS] = { 0 };
        for (;;) {
            if (got == 4) break;
            int best = -1;
            for (int b = 0; b < BINS; ++b)
                if (count[b] && !used[b] && (best < 0 || count[b] > count[best])) best = b;
            if (best < 0) break;
            used[best] = 1;
            int c[3];
            for (int k = 0; k < 3; ++k) c[k] = (int)(sum[best][k] / count[best]);
            int near = 0;
            for (int j = 0; j < got; ++j) {
                const int d = abs(c[0] - pick[j][0]) + abs(c[1] - pick[j][1]) + abs(c[2] - pick[j][2]);
                if (d < (pass == 0 ? 72 : 1)) near = 1;
            }
            if (near) continue;
            memcpy(pick[got++], c, sizeof c);
        }
    }
    free(count);
    free(sum);
    if (!got) return 0;
    const int found = got;
    for (; got < 4; ++got)   /* too few colours: darker shades of the first */
        for (int k = 0; k < 3; ++k) pick[got][k] = pick[0][k] * (4 - got + 1) / 6;
    uint8_t col[4][3];
    for (int c = 0; c < 4; ++c)
        for (int k = 0; k < 3; ++k) col[c][k] = c8_paint(pick[c][k]);
    acr_gen1_paint_fill(paint, (const uint8_t (*)[3])col);
    return found;
}

uint8_t acr_gen1_paint_get(const uint8_t paint[4][4][3], int part, int colour, int channel) {
    if (part < 0 || part > ACR_GEN1_PAINT_GENERAL || colour < 0 || colour > 3 || channel < 0 || channel > 2) return 0;
    return paint[part == ACR_GEN1_PAINT_GENERAL ? ACR_GEN1_PAINT_CORE : part][colour][channel];
}

unsigned acr_gen1_fitted_copies(const acr_gen1_hangar *h, acr_gen1_category cat, unsigned index) {
    if (cat == ACR_GEN1_CAT_OPTION) return index < ACR_GEN1_OPTION_MAX && (h->options >> index) & 1u;
    unsigned n = 0;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        if (acr_gen1_slot_category((acr_gen1_slot)s) == cat && h->fitted[s] == index) ++n;
    return n;
}

unsigned acr_gen1_spare_copies(const acr_gen1_hangar *h, acr_gen1_category cat, unsigned index) {
    if (index >= ACR_GEN1_PART_MAX) return 0;
    const unsigned owned = h->owned[cat][index], fitted = acr_gen1_fitted_copies(h, cat, index);
    return owned > fitted ? owned - fitted : 0;
}

static const acr_gen1_catalog_part *find(const acr_gen1_catalog *c, acr_gen1_category cat, unsigned index);

void acr_gen1_hangar_give_all(acr_gen1_hangar *h, const acr_gen1_catalog *c) {
    for (int cat = 0; cat < ACR_GEN1_CAT_COUNT; ++cat)
        for (unsigned i = 0; i < ACR_GEN1_PART_MAX; ++i)
            if (c->part[cat][i].present && !h->owned[cat][i]) h->owned[cat][i] = 1;
}

int acr_gen1_shop_offers(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                         acr_gen1_category cat, unsigned index) {
    const acr_gen1_catalog_part *p = find(c, cat, index);
    return p && (p->for_sale || h->stock[cat][index]);
}

static const acr_gen1_catalog_part *find(const acr_gen1_catalog *c, acr_gen1_category cat, unsigned index) {
    if (index >= ACR_GEN1_PART_MAX || !c->part[cat][index].present) return NULL;
    return &c->part[cat][index];
}

unsigned acr_gen1_own_cap(const acr_gen1_catalog *c, acr_gen1_category cat, unsigned index) {
    if (cat != ACR_GEN1_CAT_BACK) return 1;
    const acr_gen1_catalog_part *p = find(c, cat, index);
    return p && (p->flags & ACR_GEN1_FIT_TWO_SLOT) ? 1 : 2;
}

acr_gen1_result acr_gen1_shop_buy(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                  acr_gen1_category cat, unsigned index) {
    /* The game's shop (0x800A01B4) only checks credits against the price,
     * so nothing can be bought while in debt ("Not enough credits."). */
    const acr_gen1_catalog_part *p = find(c, cat, index);
    if (!p || !(p->for_sale || h->stock[cat][index])) return ACR_GEN1_NOT_IN_SHOP;
    if (h->owned[cat][index] >= acr_gen1_own_cap(c, cat, index)) return ACR_GEN1_STOCK_FULL;
    if ((int64_t)h->credits < (int64_t)p->price) return ACR_GEN1_NO_CREDITS;
    h->credits -= (int32_t)p->price;
    ++h->owned[cat][index];
    if (h->stock[cat][index]) --h->stock[cat][index];
    return ACR_GEN1_OK;
}

/* Frame parts: the ones the shop guards while the player is in debt. */
static int frame_category(acr_gen1_category cat) {
    return cat == ACR_GEN1_CAT_HEAD || cat == ACR_GEN1_CAT_CORE || cat == ACR_GEN1_CAT_ARMS ||
           cat == ACR_GEN1_CAT_LEGS || cat == ACR_GEN1_CAT_GENERATOR || cat == ACR_GEN1_CAT_FCS ||
           cat == ACR_GEN1_CAT_BOOSTER;
}

/* After a sale: slots whose part has no copy left come off (the shop's exit,
 * 0x80099EAC); the right back slot goes first when both sides hold it. */
static void drop_unowned(acr_gen1_hangar *h, acr_gen1_category cat, unsigned index) {
    if (cat == ACR_GEN1_CAT_OPTION) {
        if (index < ACR_GEN1_OPTION_MAX && !h->owned[cat][index]) h->options &= (uint16_t)~(1u << index);
        return;
    }
    for (int s = ACR_GEN1_SLOT_COUNT - 1; s >= 0; --s) {
        if (acr_gen1_slot_category((acr_gen1_slot)s) != cat || h->fitted[s] != index) continue;
        if (acr_gen1_fitted_copies(h, cat, index) > h->owned[cat][index]) h->fitted[s] = ACR_GEN1_NO_PART;
    }
}

acr_gen1_result acr_gen1_shop_sell(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                   acr_gen1_category cat, unsigned index) {
    const acr_gen1_catalog_part *p = find(c, cat, index);
    if (!p) return ACR_GEN1_NOT_IN_SHOP;
    if (!h->owned[cat][index]) return ACR_GEN1_NONE_SPARE;
    /* In debt the game refuses to sell a frame part (head, core, arms,
     * legs, generator, FCS, booster) that is fitted, or any frame part while
     * the AC is incomplete, overweight or short of energy ("Pay back your
     * debt first"). Weapons and options always sell, and out of debt
     * anything does, fitted or not (0x800A01B4 and its checks). */
    if (h->credits < 0 && frame_category(cat)) {
        if (!acr_gen1_spare_copies(h, cat, index)) return ACR_GEN1_IN_DEBT;
        acr_gen1_fit_numbers n;
        if (acr_gen1_garage_check(h, c, &n) & ~ACR_GEN1_FAIL_OPTION_SLOTS) return ACR_GEN1_IN_DEBT;
    }
    const int64_t back = (int64_t)p->price * c->sell_percent / 100;
    const int64_t total = (int64_t)h->credits + back;
    h->credits = total > 0x7FFFFFFF ? 0x7FFFFFFF : (int32_t)total;
    --h->owned[cat][index];
    if (h->stock[cat][index] < 255) ++h->stock[cat][index];
    drop_unowned(h, cat, index);
    return ACR_GEN1_OK;
}

void acr_gen1_garage_build(const acr_gen1_hangar *h, const acr_gen1_catalog *c, acr_gen1_fit_build *out) {
    memset(out, 0, sizeof *out);
    acr_gen1_part *by_slot[ACR_GEN1_SLOT_COUNT] = {
        &out->parts.core, &out->parts.booster, &out->parts.head, &out->parts.arms, &out->parts.blade,
        &out->parts.hand, &out->parts.back_l, &out->parts.back_r, &out->parts.generator,
        &out->parts.fcs, &out->parts.legs };
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        const acr_gen1_catalog_part *p = find(c, acr_gen1_slot_category((acr_gen1_slot)s), h->fitted[s]);
        if (!p) continue;
        *by_slot[s] = p->stats;
        by_slot[s]->present = 1;
        out->flags[s] = p->flags;
        if (s == ACR_GEN1_SLOT_CORE) out->core_option_slots = p->slots;
    }
    for (unsigned b = 0; b < ACR_GEN1_OPTION_MAX; ++b) {
        const acr_gen1_catalog_part *o = find(c, ACR_GEN1_CAT_OPTION, b);
        out->option_cost[b] = o ? o->slots : 0;
        if (b == ACR_GEN1_OPTION_MODERN_BIT && o) out->option_cost[b] = out->core_option_slots;   /* all of them */
    }
    out->parts.option_mask = h->options;
}

void acr_gen1_garage_perf_build(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                int human_plus, acr_gen1_perf_build *out) {
    memset(out, 0, sizeof *out);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        const acr_gen1_catalog_part *p = find(c, acr_gen1_slot_category((acr_gen1_slot)s), h->fitted[s]);
        if (!p) continue;
        out->part[s] = &p->perf;
        out->weight[s] = p->stats.weight;
        out->price[s] = p->price;
        if (s == ACR_GEN1_SLOT_ARMS && (p->flags & ACR_GEN1_FIT_ARM_WEAPON)) out->weapon_arms = 1;
        if (s == ACR_GEN1_SLOT_LEGS && (p->flags & ACR_GEN1_FIT_CATERPILLAR)) out->caterpillar = 1;
    }
    for (unsigned b = 0; b < ACR_GEN1_OPTION_MAX; ++b) {
        const acr_gen1_catalog_part *o = (h->options & (1u << b)) ? find(c, ACR_GEN1_CAT_OPTION, b) : NULL;
        if (o) out->option_price += o->price;
    }
    out->options = h->options;
    out->human_plus = (uint8_t)(human_plus != 0);
}

unsigned acr_gen1_garage_check(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                               acr_gen1_fit_numbers *out) {
    acr_gen1_fit_build b;
    acr_gen1_garage_build(h, c, &b);
    return acr_gen1_fit_check(&b, out);
}

acr_gen1_result acr_gen1_garage_fit(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                    acr_gen1_slot slot, unsigned index, uint32_t *removed) {
    if (removed) *removed = 0;
    if (index == ACR_GEN1_NO_PART) {
        if (required(slot)) return ACR_GEN1_REQUIRED;
        h->fitted[slot] = ACR_GEN1_NO_PART;
        return ACR_GEN1_OK;
    }
    const acr_gen1_category cat = acr_gen1_slot_category(slot);
    if (!find(c, cat, index)) return ACR_GEN1_NOT_IN_SHOP;
    if (h->fitted[slot] == index) return ACR_GEN1_ALREADY_FITTED;
    if (!acr_gen1_spare_copies(h, cat, index)) return ACR_GEN1_NONE_SPARE;

    acr_gen1_hangar t = *h;
    t.fitted[slot] = (uint8_t)index;
    acr_gen1_fit_build b;
    acr_gen1_garage_build(&t, c, &b);
    const uint32_t off = acr_gen1_fit_repair(&b, slot);
    if (off & (1u << slot)) return ACR_GEN1_NOT_ALLOWED;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        if (off & (1u << s)) t.fitted[s] = ACR_GEN1_NO_PART;
    /* The game's ASSEMBLY fix-ups (menus-screens.md 2h):
     * - a new core keeps the options in bit order while they fit its slots;
     *   the first that doesn't, and every one after it, come off;
     * - legs that aren't caterpillars, fitted in place of caterpillars, get
     *   the first owned booster. */
    if (slot == ACR_GEN1_SLOT_CORE && t.options) {
        const acr_gen1_catalog_part *core = find(c, ACR_GEN1_CAT_CORE, index);
        if (!core) t.options = 0;
        unsigned used = 0;
        int full = 0;
        for (unsigned bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
            const uint16_t m = (uint16_t)(1u << bit);
            if (!(t.options & m)) continue;
            const acr_gen1_catalog_part *o = find(c, ACR_GEN1_CAT_OPTION, bit);
            const unsigned cost = !o ? 0u : bit == ACR_GEN1_OPTION_MODERN_BIT ? core->slots : o->slots;
            if (!full && core && used + cost <= core->slots) { used += cost; continue; }
            full = 1;
            t.options &= (uint16_t)~m;
        }
    }
    const acr_gen1_catalog_part *old_legs = find(c, ACR_GEN1_CAT_LEGS, h->fitted[ACR_GEN1_SLOT_LEGS]);
    if (slot == ACR_GEN1_SLOT_LEGS && t.fitted[ACR_GEN1_SLOT_BOOSTER] == ACR_GEN1_NO_PART &&
        old_legs && (old_legs->flags & ACR_GEN1_FIT_CATERPILLAR) && !(b.flags[ACR_GEN1_SLOT_LEGS] & ACR_GEN1_FIT_CATERPILLAR)) {
        for (unsigned k = 0; k < ACR_GEN1_PART_MAX; ++k)
            if (h->owned[ACR_GEN1_CAT_BOOSTER][k] && find(c, ACR_GEN1_CAT_BOOSTER, k)) {
                t.fitted[ACR_GEN1_SLOT_BOOSTER] = (uint8_t)k;
                break;
            }
    }
    *h = t;
    if (removed) *removed = off;
    return ACR_GEN1_OK;
}

acr_gen1_result acr_gen1_garage_option(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                       unsigned bit, int on) {
    if (bit >= ACR_GEN1_OPTION_MAX) return ACR_GEN1_NOT_IN_SHOP;
    const uint16_t m = (uint16_t)(1u << bit);
    if (!on) { h->options &= (uint16_t)~m; return ACR_GEN1_OK; }
    const acr_gen1_catalog_part *o = find(c, ACR_GEN1_CAT_OPTION, bit);
    if (!o) return ACR_GEN1_NOT_IN_SHOP;
    if (h->options & m) return ACR_GEN1_ALREADY_FITTED;
    if (!acr_gen1_spare_copies(h, ACR_GEN1_CAT_OPTION, bit)) return ACR_GEN1_NONE_SPARE;
    if (bit == ACR_GEN1_OPTION_MODERN_BIT) { h->options = (uint16_t)m; return ACR_GEN1_OK; }   /* the others come off */
    acr_gen1_fit_build b;
    acr_gen1_garage_build(h, c, &b);
    unsigned used = 0;
    for (unsigned i = 0; i < ACR_GEN1_OPTION_MAX; ++i)
        if (h->options & (1u << i)) used += b.option_cost[i];
    if (used + b.option_cost[bit] > b.core_option_slots) return ACR_GEN1_NO_OPTION_SLOTS;
    h->options |= m;
    return ACR_GEN1_OK;
}

void acr_gen1_catalog_add_own_parts(acr_gen1_catalog *c, char name[24]) {
#if !ACR_GEN1_MODERN_ENABLED
    (void)c; (void)name;   /* SP-MODERN shelved: not in the catalogue (acr_gen1_compile.h) */
    return;
#endif
    acr_gen1_catalog_part *p = &c->part[ACR_GEN1_CAT_OPTION][ACR_GEN1_OPTION_MODERN_BIT];
    memset(p, 0, sizeof *p);
    p->present = 1;
    p->for_sale = 1;
    p->price = 0;
    p->slots = 0;          /* shown as ALL: it takes every slot of the core (garage_build) */
    if (name) { memset(name, 0, 24); memcpy(name, "SP-MODERN", 9); }
}

/* ---------------- save file ---------------- */

static const char *const k_slot_key[ACR_GEN1_SLOT_COUNT] = {
    "core", "booster", "head", "arms", "blade", "hand", "back_l", "back_r", "generator", "fcs", "legs"
};
static const char *const k_cat_key[ACR_GEN1_CAT_COUNT] = {
    "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option"
};

typedef struct out_buf { char *p; size_t size, len; } out_buf;

static void put(out_buf *o, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const size_t room = o->len < o->size ? o->size - o->len : 0;
    const int n = vsnprintf(room ? o->p + o->len : NULL, room, fmt, ap);
    va_end(ap);
    if (n > 0) o->len += (size_t)n;
}

/* Names go between quotes: keep them to printable characters without quotes. */
static void put_name(out_buf *o, const char *key, const char *name) {
    char clean[20];
    size_t i = 0;
    for (; name[i] && i + 1 < sizeof clean; ++i) {
        const unsigned char ch = (unsigned char)name[i];
        clean[i] = (char)(ch < 32 || ch > 126 || ch == '"' || ch == '\\' ? '_' : ch);
    }
    clean[i] = 0;
    put(o, "%-10s = \"%s\"\n", key, clean);
}

size_t acr_gen1_save_write(const acr_gen1_hangar *h, char *buf, size_t size) {
    out_buf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    put(&o, "# Armored-CoreR save. Plain text: it can be read and edited, but keep the layout.\n");
    put(&o, "format     = %d\n", ACR_GEN1_SAVE_FORMAT);
    put(&o, "generation = \"gen1\"\n");
    put_name(&o, "ac_name", h->ac_name);
    put_name(&o, "pilot_name", h->pilot_name);
    put(&o, "credits    = %ld\n", (long)h->credits);
    put(&o, "colours    = [");
    for (int k = 0; k < 12; ++k) put(&o, k ? ", %d" : "%d", h->colours[k / 3][k % 3]);
    put(&o, "]   # 4 colour slots as red, green, blue 0..63\n");
    put(&o, "paint      = [");
    for (int k = 0; k < 48; ++k) put(&o, k ? ", %d" : "%d", h->paint[k / 12][(k / 3) % 4][k % 3]);
    put(&o, "]   # CHANGE COLOR: head, core, arms, legs; BASE, OPTIONAL, DETAIL, JOINT; R, G, B 0..64\n");
    {   /* "" none, s:N a disc sample, a:ARENA:RANK an opponent's, u:NAME the player's own */
        char clean[40];
        size_t i = 0;
        for (; h->emblem[i] && i + 1 < sizeof clean; ++i) {
            const unsigned char ch = (unsigned char)h->emblem[i];
            clean[i] = (char)(ch < 32 || ch > 126 || ch == '"' || ch == '\\' ? '_' : ch);
        }
        clean[i] = 0;
        put(&o, "emblem     = \"%s\"\n", clean);
    }
    put(&o, "\n[ac]   # fitted parts by part number; -1 = none\n");
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        put(&o, "%-10s = %d\n", k_slot_key[s], h->fitted[s] == ACR_GEN1_NO_PART ? -1 : h->fitted[s]);
    put(&o, "%-10s = [", "options");
    for (unsigned b = 0, first = 1; b < ACR_GEN1_OPTION_MAX; ++b)
        if (h->options & (1u << b)) { put(&o, first ? "%u" : ", %u", b); first = 0; }
    put(&o, "]\n");
    put(&o, "\n[owned]   # part numbers, once per copy (fitted ones included)\n");
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        put(&o, "%-10s = [", k_cat_key[c]);
        int first = 1;
        for (int i = 0; i < ACR_GEN1_PART_MAX; ++i)
            for (int n = 0; n < h->owned[c][i]; ++n) { put(&o, first ? "%d" : ", %d", i); first = 0; }
        put(&o, "]\n");
    }
    put(&o, "\n[shop]   # parts sold to the shop, once per copy: these can be bought back\n");
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        put(&o, "%-10s = [", k_cat_key[c]);
        int first = 1;
        for (int i = 0; i < ACR_GEN1_PART_MAX; ++i)
            for (int n = 0; n < h->stock[c][i]; ++n) { put(&o, first ? "%d" : ", %d", i); first = 0; }
        put(&o, "]\n");
    }
    return o.len;
}

/* ---- reading ---- */

static const char *skip_space(const char *p) {
    while (*p == ' ' || *p == '\t') ++p;
    return p;
}

/* Parses "[a, b, c]" calling back for each number; 0 if malformed. */
typedef int (*list_fn)(void *user, long v);

static int parse_list(const char *p, list_fn fn, void *user) {
    p = skip_space(p);
    if (*p != '[') return 0;
    ++p;
    for (;;) {
        p = skip_space(p);
        if (*p == ']') return 1;
        char *end;
        const long v = strtol(p, &end, 10);
        if (end == p || !fn(user, v)) return 0;
        p = skip_space(end);
        if (*p == ',') ++p;
        else if (*p != ']') return 0;
    }
}

typedef struct own_ctx { uint8_t (*counts)[ACR_GEN1_PART_MAX]; int cat; unsigned max; } own_ctx;
static int add_owned(void *user, long v) {
    own_ctx *c = user;
    if (v < 0 || v >= ACR_GEN1_PART_MAX || c->counts[c->cat][v] >= c->max) return 0;
    ++c->counts[c->cat][v];
    return 1;
}
static int add_option(void *user, long v) {
    acr_gen1_hangar *h = user;
    if (v < 0 || v >= ACR_GEN1_OPTION_MAX) return 0;
    h->options |= (uint16_t)(1u << v);
    return 1;
}
typedef struct colour_ctx { acr_gen1_hangar *h; int n; } colour_ctx;
static int add_colour(void *user, long v) {
    colour_ctx *c = user;
    if (c->n >= 12 || v < 0 || v > 63) return 0;
    c->h->colours[c->n / 3][c->n % 3] = (uint8_t)v;
    ++c->n;
    return 1;
}

static int add_paint(void *user, long v) {
    colour_ctx *c = user;
    if (c->n >= 48 || v < 0 || v > ACR_GEN1_PAINT_MAX) return 0;
    c->h->paint[c->n / 12][(c->n / 3) % 4][c->n % 3] = (uint8_t)v;
    ++c->n;
    return 1;
}

static int parse_string(const char *p, char *out, size_t size) {
    p = skip_space(p);
    if (*p != '"') return 0;
    ++p;
    size_t i = 0;
    while (*p && *p != '"' && *p != '\n') {
        if (i + 1 < size) out[i++] = *p;
        ++p;
    }
    out[i] = 0;
    return *p == '"';
}

int acr_gen1_save_read(acr_gen1_hangar *h, const char *text) {
    acr_gen1_hangar t;
    memset(&t, 0, sizeof t);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) t.fitted[s] = ACR_GEN1_NO_PART;
    char section[16] = "";
    long format = -1;
    int gen1 = 0, has_paint = 0;
    for (const char *line = text; line && *line; ) {
        const char *next = strchr(line, '\n');
        const char *p = skip_space(line);
        if (*p == '[') {
            size_t i = 0;
            for (++p; *p && *p != ']' && *p != '\n' && i + 1 < sizeof section; ++p) section[i++] = *p;
            section[i] = 0;
        } else if (*p && *p != '#' && *p != '\n' && *p != '\r') {
            char key[16];
            size_t i = 0;
            while (*p && *p != ' ' && *p != '=' && *p != '\n' && i + 1 < sizeof key) key[i++] = *p++;
            key[i] = 0;
            p = skip_space(p);
            if (*p != '=') return 0;
            p = skip_space(p + 1);
            int ok = 1;
            if (!section[0]) {
                if (!strcmp(key, "format")) format = strtol(p, NULL, 10);
                else if (!strcmp(key, "generation")) {
                    char g[8];
                    gen1 = parse_string(p, g, sizeof g) && !strcmp(g, "gen1");
                } else if (!strcmp(key, "ac_name")) ok = parse_string(p, t.ac_name, sizeof t.ac_name);
                else if (!strcmp(key, "pilot_name")) ok = parse_string(p, t.pilot_name, sizeof t.pilot_name);
                else if (!strcmp(key, "emblem")) ok = parse_string(p, t.emblem, sizeof t.emblem);
                else if (!strcmp(key, "credits")) t.credits = (int32_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "colours")) {
                    colour_ctx cc = { &t, 0 };
                    ok = parse_list(p, add_colour, &cc) && cc.n == 12;
                } else if (!strcmp(key, "paint")) {
                    colour_ctx cc = { &t, 0 };
                    ok = parse_list(p, add_paint, &cc) && cc.n == 48;
                    has_paint = 1;
                }
            } else if (!strcmp(section, "ac")) {
                if (!strcmp(key, "options")) ok = parse_list(p, add_option, &t);
                else
                    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
                        if (!strcmp(key, k_slot_key[s])) {
                            const long v = strtol(p, NULL, 10);
                            if (v >= ACR_GEN1_PART_MAX || v < -1) ok = 0;
                            else t.fitted[s] = (uint8_t)(v < 0 ? ACR_GEN1_NO_PART : v);
                        }
            } else if (!strcmp(section, "owned") || !strcmp(section, "shop")) {
                const int shop = !strcmp(section, "shop");
                for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c)
                    if (!strcmp(key, k_cat_key[c])) {
                        own_ctx oc = { shop ? t.stock : t.owned, c, shop ? 255u : ACR_GEN1_OWN_MAX };
                        ok = parse_list(p, add_owned, &oc);
                    }
            }
            if (!ok) return 0;
        }
        line = next ? next + 1 : NULL;
    }
    /* Format 1 had no [shop] section: its stock starts empty. Newer formats
     * than this build can't be read. */
    if (format < 1 || format > ACR_GEN1_SAVE_FORMAT || !gen1) return 0;
    /* Before format 3 there was no paint: every part takes the 4 colours. */
    if (!has_paint) acr_gen1_paint_fill(t.paint, (const uint8_t (*)[3])t.colours);
    /* A hand-edited file may list fewer copies than are fitted: own what is fitted. */
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c)
        for (unsigned i = 0; i < ACR_GEN1_PART_MAX; ++i) {
            const unsigned f = acr_gen1_fitted_copies(&t, (acr_gen1_category)c, i);
            if (t.owned[c][i] < f) t.owned[c][i] = (uint8_t)f;
        }
    *h = t;
    return 1;
}

/* ---------------- saved builds (docs/BUILDS.md) ---------------- */

static void copy_name(char *dst, size_t size, const char *src) {
    size_t i = 0;
    for (; src[i] && i + 1 < size; ++i) dst[i] = src[i];
    dst[i] = 0;
}

void acr_gen1_build_from_hangar(const acr_gen1_hangar *h, acr_gen1_saved_build *out) {
    memset(out, 0, sizeof *out);
    copy_name(out->ac_name, sizeof out->ac_name, h->ac_name);
    copy_name(out->pilot_name, sizeof out->pilot_name, h->pilot_name);
    copy_name(out->emblem, sizeof out->emblem, h->emblem);
    memcpy(out->fitted, h->fitted, sizeof out->fitted);
    out->options = h->options;
    memcpy(out->paint, h->paint, sizeof out->paint);
}

int acr_gen1_builds_add(acr_gen1_builds *s, const acr_gen1_hangar *h, int folder, uint32_t id) {
    if (s->count >= ACR_GEN1_BUILD_MAX) return -1;
    if (folder < 0 || folder > ACR_GEN1_FOLDER_MAX || (folder && !s->folder[folder - 1][0])) folder = 0;
    acr_gen1_saved_build *b = &s->b[s->count];
    acr_gen1_build_from_hangar(h, b);
    b->id = id ? id : 1;
    b->saved = ++s->next_saved;
    b->folder = (uint8_t)folder;
    s->active = b->id;
    return s->count++;
}

void acr_gen1_builds_overwrite(acr_gen1_builds *s, int i, const acr_gen1_hangar *h) {
    if (i < 0 || i >= s->count) return;
    acr_gen1_saved_build *b = &s->b[i];
    const uint32_t id = b->id;
    const uint8_t folder = b->folder;
    acr_gen1_build_from_hangar(h, b);
    b->id = id;
    b->folder = folder;
    b->saved = ++s->next_saved;
    s->active = id;
}

void acr_gen1_builds_delete(acr_gen1_builds *s, int i) {
    if (i < 0 || i >= s->count) return;
    if (s->active == s->b[i].id) s->active = 0;
    memmove(&s->b[i], &s->b[i + 1], (size_t)(s->count - i - 1) * sizeof s->b[0]);
    --s->count;
}

int acr_gen1_builds_move(acr_gen1_builds *s, int i, int dir) {
    if (i < 0 || i >= s->count || !dir) return i;
    for (int j = i + dir; j >= 0 && j < s->count; j += dir)
        if (s->b[j].folder == s->b[i].folder) {
            const acr_gen1_saved_build t = s->b[i];
            s->b[i] = s->b[j];
            s->b[j] = t;
            return j;
        }
    return i;
}

static int name_cmp(const char *a, const char *b) {
    for (;; ++a, ++b) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y || !x) return x - y;
    }
}

static int build_before(const acr_gen1_saved_build *a, const acr_gen1_saved_build *b, int how) {
    if (how == ACR_GEN1_SORT_NEWEST) return a->saved > b->saved;
    if (how == ACR_GEN1_SORT_OLDEST) return a->saved < b->saved;
    const int c = name_cmp(a->ac_name, b->ac_name);
    return c ? c < 0 : name_cmp(a->pilot_name, b->pilot_name) < 0;
}

void acr_gen1_builds_sort(acr_gen1_builds *s, int folder, int how) {
    /* Insertion sort over the folder's places only (the others stay put). */
    int at[ACR_GEN1_BUILD_MAX], n = 0;
    for (int i = 0; i < s->count; ++i) if (s->b[i].folder == folder) at[n++] = i;
    for (int k = 1; k < n; ++k)
        for (int j = k; j > 0 && build_before(&s->b[at[j]], &s->b[at[j - 1]], how); --j) {
            const acr_gen1_saved_build t = s->b[at[j]];
            s->b[at[j]] = s->b[at[j - 1]];
            s->b[at[j - 1]] = t;
        }
}

int acr_gen1_folder_add(acr_gen1_builds *s, const char *name) {
    for (int f = 0; f < ACR_GEN1_FOLDER_MAX; ++f)
        if (!s->folder[f][0]) {
            copy_name(s->folder[f], sizeof s->folder[f], name && name[0] ? name : "FOLDER");
            return f + 1;
        }
    return 0;
}

void acr_gen1_folder_delete(acr_gen1_builds *s, int folder) {
    if (folder < 1 || folder > ACR_GEN1_FOLDER_MAX) return;
    s->folder[folder - 1][0] = 0;
    for (int i = 0; i < s->count; ++i) if (s->b[i].folder == folder) s->b[i].folder = 0;
}

/* Builds the AC the build would give with the garage as it is: `missing`
 * gets the slots that couldn't take the build's part. */
static void build_onto(const acr_gen1_hangar *h, const acr_gen1_catalog *c, const acr_gen1_saved_build *b,
                       acr_gen1_hangar *t, uint32_t *missing) {
    *t = *h;
    *missing = 0;
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) {
        const acr_gen1_category cat = acr_gen1_slot_category((acr_gen1_slot)s);
        const unsigned want = b->fitted[s];
        if (want == ACR_GEN1_NO_PART) {
            if (!required((acr_gen1_slot)s)) t->fitted[s] = ACR_GEN1_NO_PART;
            continue;
        }
        /* copies this build needs (both back slots may hold the same unit) */
        unsigned need = 1;
        if (s == ACR_GEN1_SLOT_BACK_R && b->fitted[ACR_GEN1_SLOT_BACK_L] == want) need = 2;
        if (find(c, cat, want) && h->owned[cat][want] >= need) t->fitted[s] = (uint8_t)want;
        else {
            *missing |= 1u << s;
            /* keep what is there, unless the build's other back slot now uses it up */
            const unsigned cur = h->fitted[s];
            if (s == ACR_GEN1_SLOT_BACK_R && cur != ACR_GEN1_NO_PART &&
                t->fitted[ACR_GEN1_SLOT_BACK_L] == cur && h->owned[cat][cur] < 2)
                t->fitted[s] = ACR_GEN1_NO_PART;
        }
    }
    /* the left back slot kept its old unit: it may clash with the right's new one */
    {
        const unsigned l = t->fitted[ACR_GEN1_SLOT_BACK_L], r = t->fitted[ACR_GEN1_SLOT_BACK_R];
        if (l != ACR_GEN1_NO_PART && l == r && h->owned[ACR_GEN1_CAT_BACK][l] < 2) {
            t->fitted[ACR_GEN1_SLOT_BACK_L] = ACR_GEN1_NO_PART;
            *missing |= 1u << ACR_GEN1_SLOT_BACK_L;
        }
    }
    uint16_t opts = 0;
    for (unsigned bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
        const uint16_t m = (uint16_t)(1u << bit);
        if (!(b->options & m)) continue;
        if (find(c, ACR_GEN1_CAT_OPTION, bit) && h->owned[ACR_GEN1_CAT_OPTION][bit]) opts |= m;
        else *missing |= 1u << ACR_GEN1_SLOT_COUNT;
    }
    if (opts & (1u << ACR_GEN1_OPTION_MODERN_BIT)) opts = (uint16_t)(1u << ACR_GEN1_OPTION_MODERN_BIT);
    t->options = opts;
    /* the game's fix-ups over the whole AC, as for a loaded build */
    acr_gen1_fit_build fb;
    acr_gen1_garage_build(t, c, &fb);
    const uint32_t off = acr_gen1_fit_repair(&fb, ACR_GEN1_SLOT_COUNT);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s)
        if ((off & (1u << s)) && !required((acr_gen1_slot)s)) t->fitted[s] = ACR_GEN1_NO_PART;
    /* options beyond the core's slots come off, in bit order as the game does */
    const acr_gen1_catalog_part *core = find(c, ACR_GEN1_CAT_CORE, t->fitted[ACR_GEN1_SLOT_CORE]);
    unsigned used = 0;
    for (unsigned bit = 0; bit < ACR_GEN1_OPTION_MAX; ++bit) {
        const uint16_t m = (uint16_t)(1u << bit);
        if (!(t->options & m)) continue;
        const acr_gen1_catalog_part *o = find(c, ACR_GEN1_CAT_OPTION, bit);
        const unsigned cost = !o || !core ? 0u : bit == ACR_GEN1_OPTION_MODERN_BIT ? core->slots : o->slots;
        if (core && used + cost <= core->slots) used += cost;
        else { t->options &= (uint16_t)~m; *missing |= 1u << ACR_GEN1_SLOT_COUNT; }
    }
}

uint32_t acr_gen1_build_missing(const acr_gen1_hangar *h, const acr_gen1_catalog *c, const acr_gen1_saved_build *b) {
    acr_gen1_hangar t;
    uint32_t missing;
    build_onto(h, c, b, &t, &missing);
    return missing;
}

uint32_t acr_gen1_build_load(acr_gen1_hangar *h, const acr_gen1_catalog *c, const acr_gen1_saved_build *b) {
    acr_gen1_hangar t;
    uint32_t missing;
    build_onto(h, c, b, &t, &missing);
    copy_name(t.ac_name, sizeof t.ac_name, b->ac_name);
    copy_name(t.pilot_name, sizeof t.pilot_name, b->pilot_name);
    copy_name(t.emblem, sizeof t.emblem, b->emblem);
    memcpy(t.paint, b->paint, sizeof t.paint);
    *h = t;
    return missing;
}

static void put_clean(out_buf *o, const char *key, const char *name, size_t max) {
    char clean[48];
    size_t i = 0;
    for (; name[i] && i + 1 < sizeof clean && i < max; ++i) {
        const unsigned char ch = (unsigned char)name[i];
        clean[i] = (char)(ch < 32 || ch > 126 || ch == '"' || ch == '\\' ? '_' : ch);
    }
    clean[i] = 0;
    put(o, "%-10s = \"%s\"\n", key, clean);
}

static void put_build(out_buf *o, const acr_gen1_saved_build *b, int shared);

size_t acr_gen1_builds_write(const acr_gen1_builds *s, char *buf, size_t size) {
    out_buf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    put(&o, "\n[builds]   # saved builds (GARAGE > ASSEMBLY, X / Square): they share the garage's parts\n");
    put(&o, "next_saved = %lu\n", (unsigned long)s->next_saved);
    put(&o, "active     = %lu\n", (unsigned long)s->active);
    for (int f = 0; f < ACR_GEN1_FOLDER_MAX; ++f) {
        char key[8];
        snprintf(key, sizeof key, "folder%d", f + 1);
        put_clean(&o, key, s->folder[f], ACR_GEN1_FOLDER_NAME - 1);
    }
    if (s->player[0]) put_clean(&o, "player", s->player, ACR_GEN1_PLAYER_ID);
    for (int i = 0; i < s->count; ++i) put_build(&o, &s->b[i], 0);
    return o.len;
}

/* One [build] section; `shared`: without this save's own bookkeeping (saved, folder). */
static void put_build(out_buf *o_, const acr_gen1_saved_build *b, int shared) {
    out_buf o = *o_;
    put(&o, "\n[build]\n");
    put(&o, "id         = %lu\n", (unsigned long)b->id);
    if (!shared) {
        put(&o, "saved      = %lu\n", (unsigned long)b->saved);
        put(&o, "folder     = %d\n", b->folder);
    }
    put_clean(&o, "ac_name", b->ac_name, sizeof b->ac_name - 1);
    put_clean(&o, "pilot_name", b->pilot_name, sizeof b->pilot_name - 1);
    put_clean(&o, "emblem", b->emblem, sizeof b->emblem - 1);
    put(&o, "parts      = [");
    for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k)
        put(&o, k ? ", %d" : "%d", b->fitted[k] == ACR_GEN1_NO_PART ? -1 : b->fitted[k]);
    put(&o, "]   # core, booster, head, arms, blade, hand, back_l, back_r, generator, fcs, legs\n");
    put(&o, "options    = [");
    for (unsigned bit = 0, first = 1; bit < ACR_GEN1_OPTION_MAX; ++bit)
        if (b->options & (1u << bit)) { put(&o, first ? "%u" : ", %u", bit); first = 0; }
    put(&o, "]\n");
    put(&o, "paint      = [");
    for (int k = 0; k < 48; ++k) put(&o, k ? ", %d" : "%d", b->paint[k / 12][(k / 3) % 4][k % 3]);
    put(&o, "]\n");
    *o_ = o;
}

size_t acr_gen1_build_share_write(const acr_gen1_saved_build *b, const char *player, char *buf, size_t size) {
    out_buf o = { buf, size, 0 };
    if (size) buf[0] = 0;
    put(&o, "ACRBUILD 1\n");
    put_clean(&o, "player", player ? player : "", ACR_GEN1_PLAYER_ID);
    put_build(&o, b, 1);
    return o.len;
}

int acr_gen1_build_share_read(const char *text, acr_gen1_saved_build *out) {
    static acr_gen1_builds tmp;   /* big: not on the stack */
    if (!text || strncmp(text, "ACRBUILD", 8) != 0) return 0;
    acr_gen1_builds_read(&tmp, text);
    if (tmp.count < 1) return 0;
    *out = tmp.b[0];
    out->folder = 0;
    out->saved = 0;
    return 1;
}

int acr_gen1_builds_insert(acr_gen1_builds *s, const acr_gen1_saved_build *b, int folder, uint32_t id) {
    if (s->count >= ACR_GEN1_BUILD_MAX) return -1;
    if (folder < 0 || folder > ACR_GEN1_FOLDER_MAX || (folder && !s->folder[folder - 1][0])) folder = 0;
    acr_gen1_saved_build *x = &s->b[s->count];
    *x = *b;
    x->id = id ? id : 1;
    x->saved = ++s->next_saved;
    x->folder = (uint8_t)folder;
    return s->count++;
}

typedef struct slot_ctx { acr_gen1_saved_build *b; int n; } slot_ctx;
static int add_build_part(void *user, long v) {
    slot_ctx *c = user;
    if (c->n >= ACR_GEN1_SLOT_COUNT || v < -1 || v >= ACR_GEN1_PART_MAX) return 0;
    c->b->fitted[c->n++] = (uint8_t)(v < 0 ? ACR_GEN1_NO_PART : v);
    return 1;
}
static int add_build_option(void *user, long v) {
    acr_gen1_saved_build *b = user;
    if (v < 0 || v >= ACR_GEN1_OPTION_MAX) return 0;
    b->options |= (uint16_t)(1u << v);
    return 1;
}
static int add_build_paint(void *user, long v) {
    slot_ctx *c = user;
    if (c->n >= 48 || v < 0 || v > ACR_GEN1_PAINT_MAX) return 0;
    c->b->paint[c->n / 12][(c->n / 3) % 4][c->n % 3] = (uint8_t)v;
    ++c->n;
    return 1;
}

int acr_gen1_builds_read(acr_gen1_builds *s, const char *text) {
    memset(s, 0, sizeof *s);
    char section[16] = "";
    acr_gen1_saved_build *b = NULL;
    int parts_ok = 0;
    for (const char *line = text; line && *line; ) {
        const char *next = strchr(line, '\n');
        const char *p = skip_space(line);
        if (*p == '[') {
            if (b && !parts_ok) { memset(b, 0, sizeof *b); --s->count; }   /* a build without parts: dropped */
            b = NULL;
            size_t i = 0;
            for (++p; *p && *p != ']' && *p != '\n' && i + 1 < sizeof section; ++p) section[i++] = *p;
            section[i] = 0;
            if (!strcmp(section, "build")) {
                if (s->count < ACR_GEN1_BUILD_MAX) {
                    b = &s->b[s->count++];
                    memset(b, 0, sizeof *b);
                    for (int k = 0; k < ACR_GEN1_SLOT_COUNT; ++k) b->fitted[k] = ACR_GEN1_NO_PART;
                    parts_ok = 0;
                }
            }
        } else if (*p && *p != '#' && *p != '\n' && *p != '\r' && (b || !strcmp(section, "builds"))) {
            char key[16];
            size_t i = 0;
            while (*p && *p != ' ' && *p != '=' && *p != '\n' && i + 1 < sizeof key) key[i++] = *p++;
            key[i] = 0;
            p = skip_space(p);
            if (*p == '=') {
                p = skip_space(p + 1);
                if (!b) {   /* [builds] */
                    if (!strcmp(key, "next_saved")) s->next_saved = (uint32_t)strtoul(p, NULL, 10);
                    else if (!strcmp(key, "active")) s->active = (uint32_t)strtoul(p, NULL, 10);
                    else if (!strcmp(key, "player")) parse_string(p, s->player, sizeof s->player);
                    else if (!strncmp(key, "folder", 6)) {
                        const int f = atoi(key + 6);
                        if (f >= 1 && f <= ACR_GEN1_FOLDER_MAX) parse_string(p, s->folder[f - 1], ACR_GEN1_FOLDER_NAME);
                    }
                } else if (!strcmp(key, "id")) b->id = (uint32_t)strtoul(p, NULL, 10);
                else if (!strcmp(key, "saved")) b->saved = (uint32_t)strtoul(p, NULL, 10);
                else if (!strcmp(key, "folder")) {
                    const long f = strtol(p, NULL, 10);
                    b->folder = (uint8_t)(f >= 0 && f <= ACR_GEN1_FOLDER_MAX ? f : 0);
                } else if (!strcmp(key, "ac_name")) parse_string(p, b->ac_name, sizeof b->ac_name);
                else if (!strcmp(key, "pilot_name")) parse_string(p, b->pilot_name, sizeof b->pilot_name);
                else if (!strcmp(key, "emblem")) parse_string(p, b->emblem, sizeof b->emblem);
                else if (!strcmp(key, "parts")) {
                    slot_ctx sc = { b, 0 };
                    parts_ok = parse_list(p, add_build_part, &sc) && sc.n == ACR_GEN1_SLOT_COUNT;
                } else if (!strcmp(key, "options")) { b->options = 0; parse_list(p, add_build_option, b); }
                else if (!strcmp(key, "paint")) {
                    slot_ctx sc = { b, 0 };
                    if (!parse_list(p, add_build_paint, &sc) || sc.n != 48) memset(b->paint, 0, sizeof b->paint);
                }
            }
        }
        line = next ? next + 1 : NULL;
    }
    if (b && !parts_ok) { memset(b, 0, sizeof *b); --s->count; }
    /* builds pointing at a folder that isn't there go to none; ids must be set */
    for (int i = 0; i < s->count; ++i) {
        acr_gen1_saved_build *x = &s->b[i];
        if (x->folder && !s->folder[x->folder - 1][0]) x->folder = 0;
        if (!x->id) x->id = 0x9e3779b9u ^ (uint32_t)(i + 1) * 2654435761u;
        if (x->saved > s->next_saved) s->next_saved = x->saved;
    }
    return 1;
}
