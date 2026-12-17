/* [Gen2] The Gen 2 garage and shop: see acr_gen2_garage.h. */
#include "acr_gen2_garage.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_cat_name[ACR_GEN2_CATS] = {
    "head", "core", "arms", "legs", "booster", "fcs", "generator", "radiator", "inside", "extension",
    "back", "arm_r", "arm_l", "option",
};
static const char *const k_cat_title[ACR_GEN2_CATS] = {
    "HEAD", "CORE", "ARMS", "LEGS", "BOOSTER", "FCS", "GENERATOR", "RADIATOR", "INSIDE", "EXTENSION",
    "BACK UNIT", "ARM WEAPON R", "ARM WEAPON L", "OPTIONAL PARTS",
};
static const char *const k_slot_title[ACR_GEN2_SLOTS] = {
    "HEAD", "CORE", "ARMS", "LEGS", "BOOSTER", "FCS", "GENERATOR", "RADIATOR", "INSIDE", "EXTENSION",
    "BACK UNIT L", "BACK UNIT R", "ARM WEAPON R", "ARM WEAPON L",
};
static const uint8_t k_slot_cat[ACR_GEN2_SLOTS] = {
    ACR_GEN2_CAT_HEAD, ACR_GEN2_CAT_CORE, ACR_GEN2_CAT_ARMS, ACR_GEN2_CAT_LEGS, ACR_GEN2_CAT_BOOSTER,
    ACR_GEN2_CAT_FCS, ACR_GEN2_CAT_GENERATOR, ACR_GEN2_CAT_RADIATOR, ACR_GEN2_CAT_INSIDE, ACR_GEN2_CAT_EXTENSION,
    ACR_GEN2_CAT_BACK, ACR_GEN2_CAT_BACK, ACR_GEN2_CAT_ARM_R, ACR_GEN2_CAT_ARM_L,
};

const char *acr_gen2_cat_name(int cat) { return cat >= 0 && cat < ACR_GEN2_CATS ? k_cat_name[cat] : ""; }
const char *acr_gen2_cat_title(int cat) { return cat >= 0 && cat < ACR_GEN2_CATS ? k_cat_title[cat] : ""; }
int acr_gen2_slot_cat(int slot) { return slot >= 0 && slot < ACR_GEN2_SLOTS ? k_slot_cat[slot] : -1; }
const char *acr_gen2_slot_title(int slot) { return slot >= 0 && slot < ACR_GEN2_SLOTS ? k_slot_title[slot] : ""; }

/* ---- shop.toml ---- */

/* The value after `key =` if line starts with key, else NULL. */
static const char *line_value(const char *line, const char *key) {
    const size_t kl = strlen(key);
    if (strncmp(line, key, kl)) return NULL;
    const char *q = line + kl;
    while (*q == ' ' || *q == '\t') ++q;
    if (*q != '=') return NULL;
    ++q;
    while (*q == ' ' || *q == '\t') ++q;
    return q;
}

static void quoted(const char *q, char *out, size_t size) {
    size_t n = 0;
    if (*q == '"') ++q;
    while (*q && *q != '"' && *q != '\n' && n + 1 < size) out[n++] = *q++;
    out[n] = 0;
}

/* `[a, b, c]` or `a`: up to max numbers; how many. */
static int number_list(const char *q, long *v, int max) {
    const int list = *q == '[';
    if (list) ++q;
    int n = 0;
    while (n < max) {
        while (*q == ' ' || *q == ',') ++q;
        char *e;
        const long x = strtol(q, &e, 10);
        if (e == q) break;
        v[n++] = x;
        q = e;
        if (!list) break;
    }
    return n;
}

/* Adds text's parts after those out already has; entries whose id is already
 * there are dropped (AC2's own part wins). */
static int shop_parse_into(const char *text, acr_gen2_shop *out) {
    const int first = out->count;
    if (!text) return first;
    acr_gen2_shop_part *p = NULL;
    for (const char *line = text; line && *line; ) {
        while (*line == ' ' || *line == '\t') ++line;
        const char *q;
        long v[ACR_GEN2_REC_WORDS];
        if (!strncmp(line, "[[part]]", 8)) {
            if (p && !p->f) --out->count;   /* the last one had no id: drop it */
            p = out->count < ACR_GEN2_SHOP_MAX ? &out->part[out->count++] : NULL;
            if (p) { memset(p, 0, sizeof *p); p->cat = 0xFF; }
        } else if (p) {
            if ((q = line_value(line, "f")) && number_list(q, v, 1) == 1 && v[0] > 0 && v[0] < 65536) p->f = (uint16_t)v[0];
            else if ((q = line_value(line, "cat"))) {
                char c[16];
                quoted(q, c, sizeof c);
                for (int k = 0; k < ACR_GEN2_CATS; ++k) if (!strcmp(c, k_cat_name[k])) p->cat = (uint8_t)k;
            } else if ((q = line_value(line, "name"))) quoted(q, p->name, sizeof p->name);
            else if ((q = line_value(line, "type"))) quoted(q, p->type, sizeof p->type);
            else if ((q = line_value(line, "price")) && number_list(q, v, 1) == 1 && v[0] >= 0) p->price = (uint32_t)v[0];
            else if ((q = line_value(line, "maker")) && number_list(q, v, 1) == 1) p->maker = (uint8_t)v[0];
            else if ((q = line_value(line, "aa")) && number_list(q, v, 1) == 1) p->aa = v[0] != 0;
            else if ((q = line_value(line, "weapon")) && number_list(q, v, 4) == 4) {
                p->has_weapon = 1;
                for (int i = 0; i < 4; ++i) p->weapon[i] = (uint16_t)v[i];
            } else if ((q = line_value(line, "w"))) {
                const int n = number_list(q, v, ACR_GEN2_REC_WORDS);
                for (int i = 0; i < n; ++i) p->w[i] = (uint16_t)v[i];
            }
        }
        line = strchr(line, '\n');
        if (line) ++line;
    }
    /* drop entries without an id or a known category, or already listed */
    int k = first;
    for (int i = first; i < out->count; ++i) {
        const acr_gen2_shop_part *e = &out->part[i];
        int dup = 0;
        for (int j = 0; j < k && !dup; ++j) dup = out->part[j].f == e->f;
        if (e->f && e->cat < ACR_GEN2_CATS && !dup) out->part[k++] = *e;
    }
    out->count = k;
    return k;
}

int acr_gen2_shop_parse(const char *text, acr_gen2_shop *out) {
    memset(out, 0, sizeof *out);
    return shop_parse_into(text, out);
}

int acr_gen2_shop_parse_more(const char *text, acr_gen2_shop *out) {
    return shop_parse_into(text, out);
}

const acr_gen2_shop_part *acr_gen2_shop_find(const acr_gen2_shop *s, uint16_t f) {
    if (!s || !f) return NULL;
    for (int i = 0; i < s->count; ++i) if (s->part[i].f == f) return &s->part[i];
    return NULL;
}

/* ---- what a part is ---- */

int acr_gen2_legs_own_booster(const acr_gen2_shop_part *legs) {
    if (!legs || legs->cat != ACR_GEN2_CAT_LEGS) return 0;
    const int kind = legs->w[11] & 0xFF;   /* 3 caterpillar, 4 hover */
    return kind == 3 || kind == 4;
}
int acr_gen2_weapon_arms(const acr_gen2_shop_part *arms) {
    /* arms w11: 0x300 on arm units, 0x101 / 0x102 (blade arms) on weapon arms */
    return arms && arms->cat == ACR_GEN2_CAT_ARMS && (arms->w[11] & 0xFF) != 0;
}
int acr_gen2_two_slot(const acr_gen2_shop_part *back) {
    return back && back->cat == ACR_GEN2_CAT_BACK && (back->w[7] & 0xFF) == 1;
}
/* A float stored in two record words (low, high). */
static float word_float(const acr_gen2_shop_part *p, int i) {
    const uint32_t u = (uint32_t)p->w[i] | (uint32_t)p->w[i + 1] << 16;
    float f;
    memcpy(&f, &u, sizeof f);
    return f == f && f > 0.0f && f < 100000.0f ? f : 0.0f;
}

int acr_gen2_radar(const acr_gen2_shop_part *head, const acr_gen2_shop_part *back_l, const acr_gen2_shop_part *back_r,
                   float *range, int *scan) {
    float r = 0.0f;
    int sc = 0;
    if (head && head->cat == ACR_GEN2_CAT_HEAD && (head->w[14] & 0x100)) {
        r = word_float(head, 15);
        sc = head->w[19];
    }
    const acr_gen2_shop_part *bk[2] = { back_l, back_r };
    for (int i = 0; i < 2; ++i) {
        const acr_gen2_shop_part *b = bk[i];
        if (!b || b->cat != ACR_GEN2_CAT_BACK || strcmp(b->type, "RADAR") != 0) continue;
        const float br = word_float(b, 15);
        if (br > r) { r = br; sc = ACR_GEN2_BACK_RADAR_SCAN; }
    }
    if (r <= 0.0f) { r = 0.0f; sc = 0; }
    else if (sc <= 0) sc = ACR_GEN2_BACK_RADAR_SCAN;
    if (range) *range = r;
    if (scan) *scan = sc;
    return r > 0.0f;
}
int acr_gen2_option_slots(const acr_gen2_shop_part *opt) { return opt && opt->cat == ACR_GEN2_CAT_OPTION ? opt->w[7] : 0; }
int acr_gen2_core_slots(const acr_gen2_shop_part *core) { return core && core->cat == ACR_GEN2_CAT_CORE ? core->w[13] & 0xFF : 0; }

void acr_gen2_garage_ac_default(acr_gen2_garage_ac *ac) {
    static const uint16_t k[ACR_GEN2_SLOTS] = { 3400, 3420, 3430, 3469, 3500, 3520, 3544, 3562, 0, 0, 0, 0, 3700, 0 };
    memset(ac, 0, sizeof *ac);
    memcpy(ac->slot, k, sizeof k);
    snprintf(ac->name, sizeof ac->name, "GEN 2 AC");
}

/* AC2's own starting AC (SLUS_200.14 0x1EC570 writes it as one index per
 * shop category: 0, 1, 1, 0, 0, 0, 0, 0, none, none, 0, 20, 0, 0, no
 * optional parts; docs/research/gen2-garage.md "A new game"). */
void acr_gen2_garage_ac_start(acr_gen2_garage_ac *ac) {
    static const uint16_t k[ACR_GEN2_SLOTS] = { 3400, 3421, 3431, 3460, 3500, 3520, 3540, 3560, 0, 0, 3640, 3620, 3700, 3730 };
    memset(ac, 0, sizeof *ac);
    memcpy(ac->slot, k, sizeof k);
    snprintf(ac->name, sizeof ac->name, "GEN 2 AC");
}

/* ---- fitting ---- */

static int slots_used(const acr_gen2_shop *s, uint16_t options) {
    int n = 0;
    for (int k = 0; k < ACR_GEN2_OPTIONS; ++k)
        if (options >> k & 1) n += acr_gen2_option_slots(acr_gen2_shop_find(s, (uint16_t)(ACR_GEN2_OPTION_F + k)));
    return n;
}

int acr_gen2_equip(const acr_gen2_shop *s, acr_gen2_garage_ac *ac, int slot, uint16_t f, int *removed) {
    if (removed) *removed = 0;
    if (slot < 0 || slot >= ACR_GEN2_SLOTS) return ACR_GEN2_EQ_WRONG_SLOT;
    const acr_gen2_shop_part *p = NULL;
    if (f) {
        p = acr_gen2_shop_find(s, f);
        if (!p) return ACR_GEN2_EQ_UNKNOWN;
        if (p->cat != k_slot_cat[slot]) return ACR_GEN2_EQ_WRONG_SLOT;
        if (slot == ACR_GEN2_SLOT_BOOSTER && acr_gen2_legs_own_booster(acr_gen2_shop_find(s, ac->slot[ACR_GEN2_SLOT_LEGS])))
            return ACR_GEN2_EQ_NO_BOOSTER;
        if ((slot == ACR_GEN2_SLOT_ARM_R || slot == ACR_GEN2_SLOT_ARM_L) &&
            acr_gen2_weapon_arms(acr_gen2_shop_find(s, ac->slot[ACR_GEN2_SLOT_ARMS])))
            return ACR_GEN2_EQ_WEAPON_ARMS;
    }
    int rm = 0;
    if (p && slot == ACR_GEN2_SLOT_LEGS && acr_gen2_legs_own_booster(p) && ac->slot[ACR_GEN2_SLOT_BOOSTER]) {
        ac->slot[ACR_GEN2_SLOT_BOOSTER] = 0;
        rm |= ACR_GEN2_REMOVED_BOOSTER;
    }
    if (p && slot == ACR_GEN2_SLOT_ARMS && acr_gen2_weapon_arms(p)) {
        if (ac->slot[ACR_GEN2_SLOT_ARM_R]) { ac->slot[ACR_GEN2_SLOT_ARM_R] = 0; rm |= ACR_GEN2_REMOVED_ARM_R; }
        if (ac->slot[ACR_GEN2_SLOT_ARM_L]) { ac->slot[ACR_GEN2_SLOT_ARM_L] = 0; rm |= ACR_GEN2_REMOVED_ARM_L; }
    }
    if (slot == ACR_GEN2_SLOT_BACK_L || slot == ACR_GEN2_SLOT_BACK_R) {
        const int other = slot == ACR_GEN2_SLOT_BACK_L ? ACR_GEN2_SLOT_BACK_R : ACR_GEN2_SLOT_BACK_L;
        if (p && acr_gen2_two_slot(p)) {
            /* it fills both shoulders, kept in the right slot (as AC2's Ravens):
             * what sits on the other shoulder comes off */
            if (ac->slot[other]) rm |= ACR_GEN2_REMOVED_SHOULDER;
            ac->slot[ACR_GEN2_SLOT_BACK_L] = 0;
            ac->slot[ACR_GEN2_SLOT_BACK_R] = f;
            if (removed) *removed = rm;
            return ACR_GEN2_EQ_OK;
        }
        /* a one-slot unit (or none) on the left while a two-slot unit holds
         * both: that one comes off (on the right it is simply replaced) */
        if (slot == ACR_GEN2_SLOT_BACK_L && acr_gen2_two_slot(acr_gen2_shop_find(s, ac->slot[ACR_GEN2_SLOT_BACK_R]))) {
            if (f) rm |= ACR_GEN2_REMOVED_SHOULDER;
            ac->slot[ACR_GEN2_SLOT_BACK_R] = 0;
        }
    }
    ac->slot[slot] = f;
    if (slot == ACR_GEN2_SLOT_CORE) {   /* fewer slots: the last optional parts come off until they fit */
        const int have = acr_gen2_core_slots(p);
        for (int k = ACR_GEN2_OPTIONS - 1; k >= 0 && slots_used(s, ac->options) > have; --k)
            if (ac->options >> k & 1) { ac->options &= (uint16_t)~(1u << k); rm |= ACR_GEN2_REMOVED_OPTIONS; }
    }
    if (removed) *removed = rm;
    return ACR_GEN2_EQ_OK;
}

const char *acr_gen2_equip_message(int result, int removed) {
    switch (result) {
    case ACR_GEN2_EQ_NO_BOOSTER: return "THESE LEGS HAVE THEIR OWN BOOSTER.";
    case ACR_GEN2_EQ_WEAPON_ARMS: return "WEAPON ARMS TAKE NO ARM WEAPONS.";
    case ACR_GEN2_EQ_WRONG_SLOT: return "THAT PART DOESN'T GO THERE.";
    case ACR_GEN2_EQ_UNKNOWN: return "THAT PART IS NOT IN THE SHOP.";
    default: break;
    }
    if ((removed & (ACR_GEN2_REMOVED_ARM_R | ACR_GEN2_REMOVED_ARM_L)) == (ACR_GEN2_REMOVED_ARM_R | ACR_GEN2_REMOVED_ARM_L))
        return "THE RIGHT AND LEFT-HAND WEAPONS HAVE BEEN REMOVED.";
    if (removed & ACR_GEN2_REMOVED_ARM_R) return "RIGHT-HAND WEAPON HAS BEEN REMOVED.";
    if (removed & ACR_GEN2_REMOVED_ARM_L) return "LEFT-HAND WEAPON HAS BEEN REMOVED.";
    if (removed & ACR_GEN2_REMOVED_BOOSTER) return "UNEQUIPPED THE BOOSTER.";
    if (removed & ACR_GEN2_REMOVED_SHOULDER) return "SHOULDER PARTS HAVE BEEN REMOVED.";
    if (removed & ACR_GEN2_REMOVED_OPTIONS) return "NOT ENOUGH OPEN SLOTS: OPTIONAL PARTS REMOVED.";
    return "";
}

int acr_gen2_option_toggle(const acr_gen2_shop *s, acr_gen2_garage_ac *ac, int k) {
    if (k < 0 || k >= ACR_GEN2_OPTIONS) return 0;
    const uint16_t bit = (uint16_t)(1u << k);
    if (ac->options & bit) { ac->options &= (uint16_t)~bit; return 1; }
    const acr_gen2_shop_part *o = acr_gen2_shop_find(s, (uint16_t)(ACR_GEN2_OPTION_F + k));
    if (!o) return 0;
    const int have = acr_gen2_core_slots(acr_gen2_shop_find(s, ac->slot[ACR_GEN2_SLOT_CORE]));
    if (slots_used(s, ac->options) + acr_gen2_option_slots(o) > have) return 0;
    ac->options |= bit;
    return 1;
}

void acr_gen2_totals_of(const acr_gen2_shop *s, const acr_gen2_garage_ac *ac, acr_gen2_totals *t) {
    memset(t, 0, sizeof *t);
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) {
        const acr_gen2_shop_part *p = acr_gen2_shop_find(s, ac->slot[i]);
        if (!p) continue;
        t->weight += p->w[0];
        t->drain += p->w[1];
        if (i != ACR_GEN2_SLOT_LEGS) t->upper += p->w[0];
        if (i == ACR_GEN2_SLOT_ARMS || i == ACR_GEN2_SLOT_ARM_R || i == ACR_GEN2_SLOT_ARM_L) t->arms_load += p->w[0];
        if (i <= ACR_GEN2_SLOT_LEGS) t->ap += p->w[7];
        if (i == ACR_GEN2_SLOT_LEGS) t->legs_max = p->w[12];
        if (i == ACR_GEN2_SLOT_CORE) { t->core_max = p->w[11]; t->slots = acr_gen2_core_slots(p); }
        if (i == ACR_GEN2_SLOT_GENERATOR) t->output = p->w[7];
    }
    t->slots_used = slots_used(s, ac->options);
}

int acr_gen2_fit_check(const acr_gen2_shop *s, const acr_gen2_garage_ac *ac) {
    static const int need[] = { ACR_GEN2_SLOT_HEAD, ACR_GEN2_SLOT_CORE, ACR_GEN2_SLOT_ARMS, ACR_GEN2_SLOT_LEGS,
                                ACR_GEN2_SLOT_FCS, ACR_GEN2_SLOT_GENERATOR, ACR_GEN2_SLOT_RADIATOR };
    for (size_t i = 0; i < sizeof need / sizeof need[0]; ++i)
        if (!acr_gen2_shop_find(s, ac->slot[need[i]])) return ACR_GEN2_FIT_INCOMPLETE;
    if (!ac->slot[ACR_GEN2_SLOT_BOOSTER] && !acr_gen2_legs_own_booster(acr_gen2_shop_find(s, ac->slot[ACR_GEN2_SLOT_LEGS])))
        return ACR_GEN2_FIT_INCOMPLETE;
    acr_gen2_totals t;
    acr_gen2_totals_of(s, ac, &t);
    if (t.upper > t.legs_max) return ACR_GEN2_FIT_OVERWEIGHT;
    if (t.arms_load > t.core_max) return ACR_GEN2_FIT_ARMS_OVERWEIGHT;
    if (t.drain > t.output) return ACR_GEN2_FIT_ENERGY;
    return ACR_GEN2_FIT_OK;
}

const char *acr_gen2_fit_message(int fit) {
    switch (fit) {
    case ACR_GEN2_FIT_INCOMPLETE: return "YOUR EQUIPMENT IS INCOMPLETE.";
    case ACR_GEN2_FIT_OVERWEIGHT: return "YOUR AC IS OVERWEIGHT.";
    case ACR_GEN2_FIT_ARMS_OVERWEIGHT: return "ARMS ARE OVERWEIGHT.";
    case ACR_GEN2_FIT_ENERGY: return "ENERGY OUTPUT INSUFFICIENT.";
    default: return "";
    }
}

/* ---- the player's garage ---- */

static int own_index(const acr_gen2_garage *g, uint16_t f) {
    for (int i = 0; i < g->own_count; ++i) if (g->own_f[i] == f) return i;
    return -1;
}

static void own_add(acr_gen2_garage *g, uint16_t f, int n) {
    if (!f) return;
    int i = own_index(g, f);
    if (i < 0) {
        if (n <= 0 || g->own_count >= ACR_GEN2_OWN_MAX) return;
        i = g->own_count++;
        g->own_f[i] = f;
        g->own_n[i] = 0;
    }
    int v = g->own_n[i] + n;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    g->own_n[i] = (uint8_t)v;
    if (!v) {   /* none left: out of the list */
        g->own_f[i] = g->own_f[g->own_count - 1];
        g->own_n[i] = g->own_n[g->own_count - 1];
        --g->own_count;
    }
}

void acr_gen2_garage_new(acr_gen2_garage *g) {
    memset(g, 0, sizeof *g);
    acr_gen2_garage_ac_start(&g->ac);   /* AC2's new game: its starting AC's parts, nothing else */
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) own_add(g, g->ac.slot[i], 1);
    g->credits = ACR_GEN2_START_CREDITS;
    g->all_parts = 0;
}

int acr_gen2_owned(const acr_gen2_garage *g, uint16_t f) {
    const int i = own_index(g, f);
    return i < 0 ? 0 : g->own_n[i];
}

static int fitted(const acr_gen2_garage_ac *ac, uint16_t f) {
    int n = 0;
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) if (f && ac->slot[i] == f) ++n;
    if (f >= ACR_GEN2_OPTION_F && f < ACR_GEN2_OPTION_F + ACR_GEN2_OPTIONS && (ac->options >> (f - ACR_GEN2_OPTION_F) & 1)) ++n;
    return n;
}

int acr_gen2_spare(const acr_gen2_garage *g, uint16_t f) {
    const int n = acr_gen2_owned(g, f) - fitted(&g->ac, f);
    return n > 0 ? n : 0;
}

int acr_gen2_can_fit(const acr_gen2_garage *g, int slot, uint16_t f) {
    if (!f) return 1;
    if (g->all_parts) return 1;
    if (slot >= 0 && slot < ACR_GEN2_SLOTS && g->ac.slot[slot] == f) return 1;
    if (slot < 0 && f >= ACR_GEN2_OPTION_F && f < ACR_GEN2_OPTION_F + ACR_GEN2_OPTIONS &&
        (g->ac.options >> (f - ACR_GEN2_OPTION_F) & 1)) return 1;
    return acr_gen2_spare(g, f) > 0;
}

int acr_gen2_buy(const acr_gen2_shop *s, acr_gen2_garage *g, uint16_t f) {
    const acr_gen2_shop_part *p = acr_gen2_shop_find(s, f);
    if (!p) return ACR_GEN2_SHOP_UNKNOWN;
    if (g->credits < 0 || (uint32_t)g->credits < p->price) return ACR_GEN2_SHOP_NO_CREDITS;
    g->credits -= (int32_t)p->price;
    own_add(g, f, 1);
    return ACR_GEN2_SHOP_OK;
}

int acr_gen2_sell(const acr_gen2_shop *s, acr_gen2_garage *g, uint16_t f) {
    const acr_gen2_shop_part *p = acr_gen2_shop_find(s, f);
    if (!p) return ACR_GEN2_SHOP_UNKNOWN;
    if (acr_gen2_spare(g, f) <= 0) return ACR_GEN2_SHOP_NONE_SPARE;
    g->credits += (int32_t)p->price;
    own_add(g, f, -1);
    return ACR_GEN2_SHOP_OK;
}

int32_t acr_gen2_garage_earn(acr_gen2_garage *g, int64_t amount) {
    if (amount <= 0) return 0;
    const int64_t before = g->credits;
    int64_t c = before + amount;
    if (c > ACR_GEN2_CREDITS_MAX) c = before > ACR_GEN2_CREDITS_MAX ? before : ACR_GEN2_CREDITS_MAX;
    g->credits = (int32_t)c;
    return (int32_t)(c - before);
}

/* ---- the save file ---- */

typedef struct out_buf { char *p; int size, len, over; } out_buf;
static void put(out_buf *o, const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 2, 3)))
#endif
    ;
static void put(out_buf *o, const char *fmt, ...) {
    if (o->over) return;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(o->p + o->len, (size_t)(o->size - o->len), fmt, ap);
    va_end(ap);
    if (n < 0 || n >= o->size - o->len) { o->over = 1; return; }
    o->len += n;
}

static void put_name(out_buf *o, const char *key, const char *name) {
    char clean[24];
    size_t n = 0;
    for (const char *q = name; *q && n + 1 < sizeof clean; ++q) clean[n++] = (*q == '"' || *q == '\\' || *q == '\n') ? ' ' : *q;
    clean[n] = 0;
    put(o, "%s = \"%s\"\n", key, clean);
}

static void put_ac(out_buf *o, const char *prefix, const acr_gen2_garage_ac *ac) {
    char key[32];
    snprintf(key, sizeof key, "%sname", prefix);
    put_name(o, key, ac->name);
    put(o, "%sparts = [", prefix);
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) put(o, "%s%u", i ? ", " : "", (unsigned)ac->slot[i]);
    put(o, "]   # head core arms legs booster fcs generator radiator inside extension back_l back_r arm_r arm_l\n");
    put(o, "%soptions = %u\n", prefix, (unsigned)ac->options);
    if (ac->emblem[0]) {   /* [Gen2] emblem ids are letters, digits, ':', '-' and '_' */
        char clean[ACR_GEN2_EMBLEM_MAX];
        size_t n = 0;
        for (const char *q = ac->emblem; *q && n + 1 < sizeof clean; ++q)
            if ((*q >= 'a' && *q <= 'z') || (*q >= '0' && *q <= '9') || *q == ':' || *q == '-' || *q == '_') clean[n++] = *q;
        clean[n] = 0;
        put(o, "%semblem = \"%s\"\n", prefix, clean);
    }
}

int acr_gen2_garage_write(const acr_gen2_garage *g, char *out, int size) {
    if (!out || size <= 0) return 0;
    out_buf o = { out, size, 0, 0 };
    out[0] = 0;
    put(&o, "# Armored-CoreR's Gen 2 garage (Armored Core 2 parts; Gen 2 project). Kept apart from the\n"
            "# Gen 1 saves. Parts are AC2 shop packages (F block ids, gen2/ac2/shop.toml).\n"
            "gen2_garage = 1\ncredits = %ld\nall_parts = %d\n", (long)g->credits, g->all_parts ? 1 : 0);
    put(&o, "versus_gen1 = %d\n", g->versus_gen1 ? 1 : 0);   /* [Gen2] B4: VERSUS AC */
    put_ac(&o, "", &g->ac);
    put(&o, "owned = [");
    for (int i = 0; i < g->own_count; ++i) put(&o, "%s%u, %u", i ? ", " : "", (unsigned)g->own_f[i], (unsigned)g->own_n[i]);
    put(&o, "]   # part, how many\n");
    for (int k = 0; k < ACR_GEN2_STORED; ++k) {
        if (!g->stored_used[k]) continue;
        char prefix[16];
        snprintf(prefix, sizeof prefix, "stored%d_", k + 1);
        put_ac(&o, prefix, &g->stored[k]);
    }
    return o.over ? 0 : o.len;
}

static const char *find_key(const char *text, const char *key) {
    for (const char *line = text; line && *line; ) {
        while (*line == ' ' || *line == '\t') ++line;
        const char *q = line_value(line, key);
        if (q) return q;
        line = strchr(line, '\n');
        if (line) ++line;
    }
    return NULL;
}

static int parse_ac(const char *text, const char *prefix, acr_gen2_garage_ac *ac) {
    char key[32];
    long v[ACR_GEN2_SLOTS];
    snprintf(key, sizeof key, "%sparts", prefix);
    const char *q = find_key(text, key);
    if (!q || number_list(q, v, ACR_GEN2_SLOTS) != ACR_GEN2_SLOTS) return 0;
    memset(ac, 0, sizeof *ac);
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i) ac->slot[i] = (uint16_t)(v[i] > 0 && v[i] < 65536 ? v[i] : 0);
    snprintf(key, sizeof key, "%soptions", prefix);
    if ((q = find_key(text, key)) && number_list(q, v, 1) == 1) ac->options = (uint16_t)v[0];
    snprintf(key, sizeof key, "%sname", prefix);
    if ((q = find_key(text, key))) quoted(q, ac->name, sizeof ac->name);
    snprintf(key, sizeof key, "%semblem", prefix);
    if ((q = find_key(text, key))) quoted(q, ac->emblem, sizeof ac->emblem);
    return 1;
}

int acr_gen2_garage_parse(const char *text, acr_gen2_garage *g) {
    acr_gen2_garage_new(g);
    if (!text || !find_key(text, "gen2_garage")) return 0;
    acr_gen2_garage r;
    memset(&r, 0, sizeof r);
    if (!parse_ac(text, "", &r.ac)) return 0;
    long v[2 * ACR_GEN2_OWN_MAX];
    const char *q;
    if ((q = find_key(text, "credits")) && number_list(q, v, 1) == 1) r.credits = (int32_t)v[0];
    if ((q = find_key(text, "all_parts")) && number_list(q, v, 1) == 1) r.all_parts = v[0] != 0;
    if ((q = find_key(text, "versus_gen1")) && number_list(q, v, 1) == 1) r.versus_gen1 = v[0] != 0;
    if ((q = find_key(text, "owned"))) {
        const int n = number_list(q, v, 2 * ACR_GEN2_OWN_MAX);
        for (int i = 0; i + 1 < n; i += 2)
            if (v[i] > 0 && v[i] < 65536 && v[i + 1] > 0) own_add(&r, (uint16_t)v[i], (int)v[i + 1]);
    }
    for (int k = 0; k < ACR_GEN2_STORED; ++k) {
        char prefix[16];
        snprintf(prefix, sizeof prefix, "stored%d_", k + 1);
        r.stored_used[k] = (uint8_t)parse_ac(text, prefix, &r.stored[k]);
    }
    *g = r;
    return 1;
}
