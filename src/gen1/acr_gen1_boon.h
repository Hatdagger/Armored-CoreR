/* Rogue Arena bonus-round upgrades ("boons"): what a won bonus round gives
 * (owner, 2026-12-15). No OS calls.
 *
 * - A bonus round follows the win that takes the player to rank 40, 30, 20
 *   and 10 (co-op: 16, 12, 8, 4). Losing it costs nothing.
 * - Winning gives one upgrade, not picked: drawn from the round's tier among
 *   those that fit the build (no missile upgrade without missiles).
 * - The first two rounds give the milder tier, the last two the strong one
 *   (owner: "all of these prizes seem too strong, gonna need some slightly
 *   worse upgrades first at ranks 30 and 40").
 * - Every upgrade stacks and lasts the whole run (levels[] counts them).
 *
 * The fight applies them to the AC once, before it starts: weapons and
 * ammunition (acr_gen1_boon_weapon), the AC's energy and booster
 * (acr_gen1_boon_def). Three are rules inside the fight: unlimited energy
 * (def full_energy), the blade beam (fighter blade_wave) and the extra
 * missile (weapon free_missiles). */
#ifndef ACR_GEN1_BOON_H
#define ACR_GEN1_BOON_H

#include <stdint.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_sim.h"

enum {
    /* the milder tier (ranks 40, 30) */
    ACR_GEN1_BOON_IMPACT = 0,     /* weapon impact +6 a level (about one knockback level) */
    ACR_GEN1_BOON_FCS,            /* locks 25% faster a level, +1 missile lock */
    ACR_GEN1_BOON_AMMO,           /* +50% ammunition */
    ACR_GEN1_BOON_RECHARGE,       /* energy recharge +50% */
    ACR_GEN1_BOON_RATE,           /* fire rate +15% */
    ACR_GEN1_BOON_BOOST,          /* booster +30% */
    ACR_GEN1_BOON_MISSILE,        /* one more missile a volley, no ammunition for it */
    /* the strong tier (ranks 20, 10) */
    ACR_GEN1_BOON_UNLIMITED_EN,   /* the energy bar stays full */
    ACR_GEN1_BOON_RATE_BIG,       /* fire rate +50% */
    ACR_GEN1_BOON_BOOST_BIG,      /* booster x2, the speed cap raised to x3 */
    ACR_GEN1_BOON_AMMO_BIG,       /* double ammunition (+100%) */
    ACR_GEN1_BOON_BLADE_WAVE,     /* every slash sends a blade beam */
    ACR_GEN1_BOON_COUNT
};
#define ACR_GEN1_BOON_TIER2 ACR_GEN1_BOON_UNLIMITED_EN   /* the first of the strong tier */

/* What the build has, for the fit rule (acr_gen1_boon_traits). */
#define ACR_GEN1_TRAIT_GUN     0x01u   /* a weapon that isn't a blade or a missile launcher */
#define ACR_GEN1_TRAIT_MISSILE 0x02u
#define ACR_GEN1_TRAIT_BLADE   0x04u
#define ACR_GEN1_TRAIT_AMMO    0x08u   /* a weapon with ammunition (not the blade) */
#define ACR_GEN1_TRAIT_IMPACT  0x10u   /* a ranged weapon with impact (energy weapons have none) */

const char *acr_gen1_boon_name(int boon);
const char *acr_gen1_boon_about(int boon);

/* The build's traits from its weapons. */
unsigned acr_gen1_boon_traits(const acr_gen1_weapon *w, int n);
/* Whether `boon` fits a build with `traits` that already holds `levels`
 * (unlimited energy and the blade beam once only: more does nothing). */
int acr_gen1_boon_fits(int boon, unsigned traits, const uint8_t levels[ACR_GEN1_BOON_COUNT]);
/* The upgrade a bonus round gives: tier 0 (mild) or 1 (strong), drawn from
 * `seed` among those that fit; -1 if none fits (then any of the tier that
 * isn't capped). */
int acr_gen1_boon_draw(uint64_t seed, int tier, unsigned traits, const uint8_t levels[ACR_GEN1_BOON_COUNT]);

/* Before the fight: the AC's def (energy recharge, unlimited energy,
 * booster) and each weapon with its full ammunition. Call once per fight
 * on freshly loaded data. */
void acr_gen1_boon_def(acr_gen1_ac_def *def, const uint8_t levels[ACR_GEN1_BOON_COUNT]);
void acr_gen1_boon_weapon(acr_gen1_weapon *w, const uint8_t levels[ACR_GEN1_BOON_COUNT]);

/* Any upgrade held. */
int acr_gen1_boon_any(const uint8_t levels[ACR_GEN1_BOON_COUNT]);

#endif
