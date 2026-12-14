/* Gen 2 body: what an Armored Core 2 AC takes when it is hit, from its
 * parts, as AC2 sets it up (docs/research/gen2-archive.md, "What a hit does",
 * "Impact vs stability", "Heat"):
 *
 *  - AP: head + core + arms + legs armour points (record w7).
 *  - Defence factor (0x146C98 / 0x146D40), shell and energy separately:
 *    45 - (head + core + arms + legs defence - 1066) / 50, 1..45. Damage is
 *    then Gen 1's shape, attack x factor >> 6 x 2 / 3, x 3.6 in the arena
 *    and VS (x 1.71 in the story missions).
 *  - Stability (0x146DE8): 64 x A x B x C, 32..255, A = legs defensive
 *    stability / 1791 (0.5..4), B = 1 + 0.3 x (head auto balancer / 310 - 1)
 *    (0.8..1), C = 1 + 0.8 x (total weight / 7357 - 1) (0.5..2).
 *  - Heat: limit = core w12; cooling a frame 0.37 x R - 0.01 x G, overheated
 *    1.2 x Q - 0.01 x G, R = 1 + 1.1 x (radiator cooling / 7909 - 1)
 *    (0.75..1.25), Q = 1 + 1.1 x (forced cooling / 7771 - 1) (0.5..1.5),
 *    G = generator calorific value / 3617 (0.5..1.5).
 *
 * acr_gen2_body_fit puts the result into a Gen 1 fighter, whose battle code
 * then applies AC2's rules to hits on it (acr_gen1_fighter, "[Gen 2]").
 *
 * Gen 2 PR (project "Gen 2 Research"). */
#ifndef ACR_GEN2_BODY_H
#define ACR_GEN2_BODY_H

#include <stdint.h>

#include "acr_gen1_battle.h"

typedef struct acr_gen2_armour_part {
    uint16_t ap, def_shell, def_energy;   /* record w7, w8, w9 */
} acr_gen2_armour_part;

typedef struct acr_gen2_armour {
    acr_gen2_armour_part head, core, arms, legs;
    uint16_t legs_def_stability;          /* legs w16 */
    uint16_t head_auto_balancer;          /* head w12 */
    uint16_t core_heat_limit;             /* core w12 */
    uint16_t radiator_cooling;            /* radiator w7 */
    uint16_t radiator_forced;             /* radiator w8 */
    uint16_t generator_calorific;         /* generator w10 */
    int32_t  total_weight;                /* acr_gen2_stats.weight */
    /* [Gen2] 2026-12-10: a left-arm shield (F 3735-3738; heat_def 0 = none):
     * w17 heat defence, w23 shell and w24 energy defence, w26 / w27 the
     * pitch and yaw it covers (degrees, all of it, centred on the facing). */
    struct { uint16_t heat_def, def_shell, def_energy, pitch, yaw; } shield;
} acr_gen2_armour;

typedef struct acr_gen2_body {
    int32_t ap;
    uint8_t shell_factor, energy_factor;  /* 1..45 */
    uint8_t stability;                    /* 32..255 */
    float   heat_limit;                   /* temperature */
    float   cool, cool_over;              /* temperature a frame */
    /* [Gen2] A raised shield's block (SLUS_200.14 0x140028): a hit whose
     * point is within shield_pitch / shield_yaw (Gen 1 angle units, each
     * side) of the facing takes the defence factors with the shield's
     * defence added to the frame's (same formula), stability 255, and heat
     * x shield_heat / 1000 = clamp(1 + (375 / w17 - 1) x 0.9, 0.85, 1.2)
     * x 0.8. shield 0: none. */
    uint8_t shield, shield_shell_factor, shield_energy_factor;
    uint16_t shield_heat, shield_pitch, shield_yaw;
} acr_gen2_body;

/* The test AC's armour (ZHD-GE/OHR, ZCX-F/ROOK, ZAN-414/SLA, ELN-STVM,
 * RBG-CM6, HOY-B999: tools/gen2/stats.py on the AC2 F block). */
extern const acr_gen2_armour acr_gen2_test_armour;

void acr_gen2_body_compute(const acr_gen2_armour *a, acr_gen2_body *out);

/* AC2's damage and hit-heat rates, in percent (SLUS_200.14 0x13FD00 and
 * 0x13ECB0, constants at 0x429330..0x42933C). Both read the battle-mode
 * byte at 0x2B6902, set at 0x100450 from the main menu's choice: 0 in the
 * story missions (damage x 1.71, the human x 2.0 on Hard; heat x 1.0),
 * 2 in the arena (the AI opponent's fights: the AI runs only then,
 * 0x10895c / 0x10076c) and 1 / 3 in two-player VS. Any non-zero mode takes
 * the VS rates, so AC2's arena is x 3.6 damage and x 2.6 heat (feel pass,
 * 2026-12-14; part 1 had wrongly taken the arena for the story rates). */
#define ACR_GEN2_VS_DAMAGE_PCT    360
#define ACR_GEN2_STORY_DAMAGE_PCT 171
#define ACR_GEN2_VS_HEAT_PCT      260
#define ACR_GEN2_STORY_HEAT_PCT   100
#define ACR_GEN2_ARENA_DAMAGE_PCT ACR_GEN2_VS_DAMAGE_PCT
#define ACR_GEN2_ARENA_HEAT_PCT   ACR_GEN2_VS_HEAT_PCT

/* Makes fighter f an AC2 body: its AP, defence, stability and heat, at the
 * arena's damage and heat rates. */
void acr_gen2_body_fit(acr_gen1_fighter *f, const acr_gen2_body *b);

#endif
