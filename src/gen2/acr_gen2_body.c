/* Gen 2 body: see acr_gen2_body.h. */
#include "acr_gen2_body.h"

#include <math.h>
#include <string.h>

const acr_gen2_armour acr_gen2_test_armour = {
    { 745, 155, 145 },    /* ZHD-GE/OHR */
    { 2870, 542, 548 },   /* ZCX-F/ROOK */
    { 1702, 226, 389 },   /* ZAN-414/SLA */
    { 3828, 754, 656 },   /* ELN-STVM */
    2998, 240, 580,       /* legs defensive stability, head auto balancer, core heat limit */
    6672, 5976,           /* RBG-CM6 cooling, forced cooling */
    3760,                 /* HOY-B999 calorific value */
    7084                  /* the test build's weight */
};

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static uint8_t factor(int sum)
{
    const int f = 45 - (sum - 1066) / 50;
    return (uint8_t)(f < 1 ? 1 : f > 45 ? 45 : f);
}

void acr_gen2_body_compute(const acr_gen2_armour *a, acr_gen2_body *out)
{
    out->ap = (int32_t)a->head.ap + a->core.ap + a->arms.ap + a->legs.ap;
    out->shell_factor = factor(a->head.def_shell + a->core.def_shell + a->arms.def_shell + a->legs.def_shell);
    out->energy_factor = factor(a->head.def_energy + a->core.def_energy + a->arms.def_energy + a->legs.def_energy);
    {
        const float A = clampf((float)a->legs_def_stability / 1791.0f, 0.5f, 4.0f);
        const float B = clampf(1.0f + 0.3f * ((float)a->head_auto_balancer / 310.0f - 1.0f), 0.8f, 1.0f);
        const float C = clampf(1.0f + 0.8f * ((float)a->total_weight / 7357.0f - 1.0f), 0.5f, 2.0f);
        const float s = 64.0f * A * B * C;
        out->stability = (uint8_t)(s < 32 ? 32 : s > 255 ? 255 : (int)s);
    }
    {
        const float R = clampf(1.0f + 1.1f * ((float)a->radiator_cooling / 7909.0f - 1.0f), 0.75f, 1.25f);
        const float Q = clampf(1.0f + 1.1f * ((float)a->radiator_forced / 7771.0f - 1.0f), 0.5f, 1.5f);
        const float G = clampf((float)a->generator_calorific / 3617.0f, 0.5f, 1.5f);
        out->cool = fmaxf(0.0f, 0.37f * R - 0.01f * G);
        out->cool_over = fmaxf(0.0f, 1.2f * Q - 0.01f * G);
    }
    out->heat_limit = (float)a->core_heat_limit;
    out->shield = 0;
    out->shield_shell_factor = out->shield_energy_factor = 0;
    out->shield_heat = out->shield_pitch = out->shield_yaw = 0;
    if (a->shield.heat_def) {   /* [Gen2] 0x140028 */
        const int ds = a->head.def_shell + a->core.def_shell + a->arms.def_shell + a->legs.def_shell;
        const int de = a->head.def_energy + a->core.def_energy + a->arms.def_energy + a->legs.def_energy;
        out->shield = 1;
        out->shield_shell_factor = factor(ds + a->shield.def_shell);
        out->shield_energy_factor = factor(de + a->shield.def_energy);
        const float h = clampf(1.0f + (375.0f / (float)a->shield.heat_def - 1.0f) * 0.9f, 0.85f, 1.2f) * 0.8f;
        out->shield_heat = (uint16_t)lroundf(h * 1000.0f);
        /* degrees, the whole width -> half of it in 4096 units a turn */
        out->shield_pitch = (uint16_t)lround(a->shield.pitch * 2048.0 / 360.0);
        out->shield_yaw = (uint16_t)lround(a->shield.yaw * 2048.0 / 360.0);
    }
}

void acr_gen2_body_fit(acr_gen1_fighter *f, const acr_gen2_body *b)
{
    f->gen2 = 1;
    f->ap = f->ap_max = b->ap;
    f->shell_factor = b->shell_factor;
    f->energy_factor = b->energy_factor;
    f->gen2_stability = b->stability;
    f->gen2_damage_pct = ACR_GEN2_ARENA_DAMAGE_PCT;
    f->gen2_heat_pct = ACR_GEN2_ARENA_HEAT_PCT;
    f->gen2_reload_carry = 0;
    memset(f->gen2_wait, 0, sizeof f->gen2_wait);
    f->gen2_temp = 0;
    f->gen2_overheat = 0;
    f->gen2_frame_acc = 0;
    f->gen2_temp_limit = (int32_t)lroundf(b->heat_limit * 10000.0f);
    f->gen2_cool = (int32_t)lroundf(b->cool * 10000.0f);
    f->gen2_cool_over = (int32_t)lroundf(b->cool_over * 10000.0f);
    f->heat = 0;   /* the Gen 1 stand-in gauge is not used on a Gen 2 body */
    f->gen2_shield = b->shield;
    f->gen2_shield_up = f->gen2_blocking = 0;
    f->gen2_shield_shell = b->shield_shell_factor;
    f->gen2_shield_energy = b->shield_energy_factor;
    f->gen2_shield_heat = b->shield_heat;
    f->gen2_shield_pitch = b->shield_pitch;
    f->gen2_shield_yaw = b->shield_yaw;
}
