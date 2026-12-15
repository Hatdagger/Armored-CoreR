/* Rogue Arena bonus-round upgrades. See acr_gen1_boon.h. */
#include "acr_gen1_boon.h"

#include "acr_gen1_rogue.h"

static const char *const k_name[ACR_GEN1_BOON_COUNT] = {
    "IMPACT +1", "FCS UPGRADE", "AMMO +50%", "ENERGY RECHARGE +50%", "FIRE RATE +15%", "BOOSTER +30%",
    "MISSILES +1", "UNLIMITED ENERGY", "FIRE RATE +50%", "BOOSTER X2", "DOUBLE AMMO", "BLADE BEAM",
};
static const char *const k_about[ACR_GEN1_BOON_COUNT] = {
    "YOUR GUNS HIT HARDER: MORE STAGGER.",
    "LOCKS COME FASTER, ONE MORE MISSILE LOCK.",
    "EVERY WEAPON CARRIES HALF AGAIN AS MUCH.",
    "THE ENERGY BAR REFILLS HALF AGAIN AS FAST.",
    "EVERY GUN FIRES 15% FASTER.",
    "BOOSTING PUSHES 30% HARDER.",
    "EACH VOLLEY FIRES ONE MORE MISSILE, FREE.",
    "THE ENERGY BAR NEVER RUNS DOWN.",
    "EVERY GUN FIRES 50% FASTER.",
    "TWICE THE BOOST, THE SPEED CAP LIFTED.",
    "EVERY WEAPON CARRIES TWICE AS MUCH.",
    "EVERY SLASH SENDS A BLADE BEAM.",
};

const char *acr_gen1_boon_name(int b) { return b >= 0 && b < ACR_GEN1_BOON_COUNT ? k_name[b] : ""; }
const char *acr_gen1_boon_about(int b) { return b >= 0 && b < ACR_GEN1_BOON_COUNT ? k_about[b] : ""; }

unsigned acr_gen1_boon_traits(const acr_gen1_weapon *w, int n) {
    unsigned t = 0;
    for (int i = 0; i < n; ++i) {
        if (w[i].kind == ACR_GEN1_BLADE) { t |= ACR_GEN1_TRAIT_BLADE; continue; }
        t |= w[i].kind == ACR_GEN1_MISSILE ? ACR_GEN1_TRAIT_MISSILE : ACR_GEN1_TRAIT_GUN;
        if (w[i].ammo) t |= ACR_GEN1_TRAIT_AMMO;
        if (w[i].kind == ACR_GEN1_GUN && w[i].impact) t |= ACR_GEN1_TRAIT_IMPACT;
    }
    return t;
}

int acr_gen1_boon_fits(int b, unsigned t, const uint8_t lv[ACR_GEN1_BOON_COUNT]) {
    switch (b) {
    case ACR_GEN1_BOON_IMPACT: return (t & ACR_GEN1_TRAIT_IMPACT) != 0;
    case ACR_GEN1_BOON_FCS: return (t & (ACR_GEN1_TRAIT_GUN | ACR_GEN1_TRAIT_MISSILE)) != 0;
    case ACR_GEN1_BOON_AMMO: case ACR_GEN1_BOON_AMMO_BIG: return (t & ACR_GEN1_TRAIT_AMMO) != 0;
    case ACR_GEN1_BOON_RATE: case ACR_GEN1_BOON_RATE_BIG: return (t & (ACR_GEN1_TRAIT_GUN | ACR_GEN1_TRAIT_MISSILE)) != 0;
    case ACR_GEN1_BOON_MISSILE: return (t & ACR_GEN1_TRAIT_MISSILE) != 0;
    case ACR_GEN1_BOON_RECHARGE: return !lv[ACR_GEN1_BOON_UNLIMITED_EN];
    case ACR_GEN1_BOON_UNLIMITED_EN: return !lv[ACR_GEN1_BOON_UNLIMITED_EN];
    case ACR_GEN1_BOON_BLADE_WAVE: return (t & ACR_GEN1_TRAIT_BLADE) && !lv[ACR_GEN1_BOON_BLADE_WAVE];
    case ACR_GEN1_BOON_BOOST: case ACR_GEN1_BOON_BOOST_BIG: return 1;
    default: return 0;
    }
}

int acr_gen1_boon_draw(uint64_t seed, int tier, unsigned traits, const uint8_t lv[ACR_GEN1_BOON_COUNT]) {
    const int lo = tier ? ACR_GEN1_BOON_TIER2 : 0, hi = tier ? ACR_GEN1_BOON_COUNT : ACR_GEN1_BOON_TIER2;
    int pool[ACR_GEN1_BOON_COUNT], n = 0;
    for (int b = lo; b < hi; ++b) if (acr_gen1_boon_fits(b, traits, lv)) pool[n++] = b;
    if (!n) return -1;
    uint64_t s = seed ^ 0x424F4F4Eull;                /* "BOON" */
    return pool[acr_gen1_rogue_below(&s, (uint32_t)n)];
}

int acr_gen1_boon_any(const uint8_t lv[ACR_GEN1_BOON_COUNT]) {
    for (int b = 0; b < ACR_GEN1_BOON_COUNT; ++b) if (lv[b]) return 1;
    return 0;
}

static uint16_t pct16(uint32_t v, uint32_t pct) {
    const uint64_t x = (uint64_t)v * pct / 100u;
    return (uint16_t)(x > 65535u ? 65535u : x);
}

void acr_gen1_boon_def(acr_gen1_ac_def *d, const uint8_t lv[ACR_GEN1_BOON_COUNT]) {
    const uint32_t refill = 100u + 50u * lv[ACR_GEN1_BOON_RECHARGE];
    d->stats.refill_standing = pct16(d->stats.refill_standing, refill);
    d->stats.refill_moving = pct16(d->stats.refill_moving, refill);
    if (lv[ACR_GEN1_BOON_UNLIMITED_EN]) d->full_energy = 1;
    const uint32_t boost = 100u + 30u * lv[ACR_GEN1_BOON_BOOST] + 100u * lv[ACR_GEN1_BOON_BOOST_BIG];
    if (boost != 100u) {
        acr_gen1_motion *m = &d->motion;
        m->boost_accel = pct16(m->boost_accel, boost);
        m->boost_max = pct16(m->boost_max, boost);
        m->air_accel = pct16(m->air_accel, boost);
        m->air_max = pct16(m->air_max, boost);
        m->rise_accel = pct16(m->rise_accel, boost);
        m->rise_max = pct16(m->rise_max, boost);
    }
    /* "speed limit removal": the per-tick cap goes to x3 (not off: the stage
     * collision steps with it) */
    if (lv[ACR_GEN1_BOON_BOOST_BIG] && d->motion.axis_step_max) d->motion.axis_step_max = (uint16_t)(d->motion.axis_step_max * 3u);
}

void acr_gen1_boon_weapon(acr_gen1_weapon *w, const uint8_t lv[ACR_GEN1_BOON_COUNT]) {
    if (w->kind == ACR_GEN1_BLADE) return;
    if (w->ammo) w->ammo = pct16(w->ammo, 100u + 50u * lv[ACR_GEN1_BOON_AMMO] + 100u * lv[ACR_GEN1_BOON_AMMO_BIG]);
    const uint32_t rate = 100u + 15u * lv[ACR_GEN1_BOON_RATE] + 50u * lv[ACR_GEN1_BOON_RATE_BIG];
    if (rate != 100u) w->interval = (uint16_t)((uint32_t)w->interval * 100u / rate);
    if (w->kind == ACR_GEN1_GUN && w->impact) {
        const unsigned v = w->impact + 6u * lv[ACR_GEN1_BOON_IMPACT];
        w->impact = (uint8_t)(v > 255u ? 255u : v);
    }
    for (unsigned k = 0; k < lv[ACR_GEN1_BOON_FCS]; ++k) {
        if (w->kind == ACR_GEN1_MISSILE) {
            /* the cursor moves value x 3 / 16 a tick; a lock takes lock_ticks on target */
            w->lock_value = (uint8_t)(w->lock_value + (255u - w->lock_value) / 4u);
            w->lock_ticks = (uint8_t)(w->lock_ticks * 4u / 5u);
            if (w->max_locks < ACR_GEN1_MAX_LOCKS) ++w->max_locks;
        } else {
            w->lock_value = (uint8_t)(w->lock_value * 4u / 5u);          /* guns: the lock time grows with it */
        }
    }
    if (w->kind == ACR_GEN1_MISSILE && lv[ACR_GEN1_BOON_MISSILE]) {
        const unsigned add = lv[ACR_GEN1_BOON_MISSILE];
        w->volley_a = (uint8_t)(w->volley_a + add);
        w->free_missiles = (uint8_t)(w->free_missiles + add);
    }
}
