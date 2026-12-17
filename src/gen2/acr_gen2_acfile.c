/* Gen 2 AC files: see acr_gen2_acfile.h. */
#include "acr_gen2_acfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The value text of `key = ...` on its own line, or NULL. */
static const char *value_of(const char *t, const char *key)
{
    const size_t kl = strlen(key);
    for (const char *p = t; p && *p; ) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!strncmp(p, key, kl) && (p[kl] == ' ' || p[kl] == '=' || p[kl] == '\t')) {
            const char *q = p + kl;
            while (*q == ' ' || *q == '\t') ++q;
            if (*q == '=') {
                ++q;
                while (*q == ' ' || *q == '\t') ++q;
                return q;
            }
        }
        p = strchr(p, '\n');
        if (p) ++p;
    }
    return NULL;
}

/* Up to max numbers of `key = n` or `key = [a, b, c]`; how many were read. */
static int numbers(const char *t, const char *key, long *v, int max)
{
    const char *q = value_of(t, key);
    if (!q) return 0;
    const int list = *q == '[';
    if (list) ++q;
    int n = 0;
    while (n < max) {
        char *e;
        const long x = strtol(q, &e, 0);
        if (e == q) break;
        v[n++] = x;
        q = e;
        while (*q == ' ' || *q == ',') ++q;
        if (!list) break;
    }
    return n;
}

static int u16_of(const char *t, const char *key, uint16_t *out)
{
    long v;
    if (numbers(t, key, &v, 1) != 1 || v < 0 || v > 65535) return 0;
    *out = (uint16_t)v;
    return 1;
}

static int u8_of(const char *t, const char *key, uint8_t *out)
{
    long v;
    if (numbers(t, key, &v, 1) != 1 || v < 0 || v > 255) return 0;
    *out = (uint8_t)v;
    return 1;
}

static void string_of(const char *t, const char *key, char *out, size_t size)
{
    const char *q = value_of(t, key);
    if (!q || *q != '"' || !size) return;
    ++q;
    size_t n = 0;
    while (*q && *q != '"' && *q != '\n' && n + 1 < size) out[n++] = *q++;
    out[n] = 0;
}

/* `part_<slot> = [weight, energy drain]`: 1 if there (the part is fitted). */
static int part_of(const char *t, const char *slot, acr_gen2_part *p)
{
    char key[32];
    long v[2];
    strcpy(key, "part_");
    strncat(key, slot, sizeof key - 6);
    memset(p, 0, sizeof *p);
    if (numbers(t, key, v, 2) != 2 || v[0] < 0 || v[0] > 65535 || v[1] < 0 || v[1] > 65535) return 0;
    p->present = 1;
    p->weight = (uint16_t)v[0];
    p->energy_drain = (uint16_t)v[1];
    return 1;
}

static int armour_of(const char *t, const char *key, acr_gen2_armour_part *a)
{
    long v[3];
    if (numbers(t, key, v, 3) != 3) return 0;
    for (int i = 0; i < 3; ++i) if (v[i] < 0 || v[i] > 65535) return 0;
    a->ap = (uint16_t)v[0];
    a->def_shell = (uint16_t)v[1];
    a->def_energy = (uint16_t)v[2];
    return 1;
}

int acr_gen2_acfile_parse(const char *text, acr_gen2_acfile *out)
{
    memset(out, 0, sizeof *out);
    out->hand_part = out->blade_part = out->back_l_part = out->back_r_part = out->arms_part = -1;
    if (!text) return 0;
    acr_gen2_build *b = &out->build;
    acr_gen2_armour *a = &out->armour;
    string_of(text, "name", out->name, sizeof out->name);
    int ok = 1;
    /* Every AC has these seven; the rest may be empty slots (an arena
     * Raven on caterpillar or no-booster legs has no booster, step 3). */
    ok &= part_of(text, "head", &b->head);
    ok &= part_of(text, "core", &b->core);
    ok &= part_of(text, "arms", &b->arms);
    ok &= part_of(text, "legs", &b->legs);
    part_of(text, "booster", &b->booster);
    ok &= part_of(text, "fcs", &b->fcs);
    ok &= part_of(text, "generator", &b->generator);
    ok &= part_of(text, "radiator", &b->radiator);
    part_of(text, "inside", &b->inside);
    part_of(text, "extension", &b->extension);
    part_of(text, "back_l", &b->back_l);
    part_of(text, "back_r", &b->back_r);
    part_of(text, "arm_r", &b->arm_r);
    part_of(text, "arm_l", &b->arm_l);

    ok &= u8_of(text, "leg_type", &b->leg_type);
    ok &= u8_of(text, "jump", &b->jump);
    ok &= u16_of(text, "max_weight", &b->max_weight);
    ok &= u16_of(text, "moving_speed", &b->moving_speed);
    ok &= u16_of(text, "braking", &b->braking);
    ok &= u16_of(text, "stationary_drain", &b->stationary_drain);
    ok &= u16_of(text, "leg_boost_power", &b->leg_boost_power);
    ok &= u16_of(text, "leg_boost_drain", &b->leg_boost_drain);
    ok &= u16_of(text, "turn_accel", &b->turn_accel);
    ok &= u16_of(text, "turning", &b->turning);
    ok &= u16_of(text, "cano_turn_accel", &b->cano_turn_accel);
    ok &= u16_of(text, "ob_power", &b->ob_power);
    ok &= u16_of(text, "ob_start_drain", &b->ob_start_drain);
    ok &= u16_of(text, "ob_drain", &b->ob_drain);
    ok &= u16_of(text, "boost_power", &b->boost_power);
    ok &= u16_of(text, "boost_drain", &b->boost_drain);
    ok &= u16_of(text, "energy_output", &b->energy_output);
    ok &= u16_of(text, "max_charge", &b->max_charge);
    ok &= u16_of(text, "red_zone", &b->red_zone);
    u16_of(text, "option_mask", &b->option_mask);
    u8_of(text, "pilot_kind", &b->pilot_kind);
    /* The blade's timing and cost (imports from 2026-12-07 on; before them
     * the arms' usual 7 and 7, and no AC2 cost or wait). */
    b->blade_lunge_frame = 7;
    b->blade_air_frame = 7;
    u8_of(text, "blade_lunge_frame", &b->blade_lunge_frame);
    u8_of(text, "blade_air_frame", &b->blade_air_frame);
    u16_of(text, "blade_cost", &b->blade_cost);
    u16_of(text, "blade_wait", &b->blade_wait);

    ok &= armour_of(text, "armour_head", &a->head);
    ok &= armour_of(text, "armour_core", &a->core);
    ok &= armour_of(text, "armour_arms", &a->arms);
    ok &= armour_of(text, "armour_legs", &a->legs);
    ok &= u16_of(text, "legs_def_stability", &a->legs_def_stability);
    ok &= u16_of(text, "head_auto_balancer", &a->head_auto_balancer);
    ok &= u16_of(text, "core_heat_limit", &a->core_heat_limit);
    ok &= u16_of(text, "radiator_cooling", &a->radiator_cooling);
    ok &= u16_of(text, "radiator_forced", &a->radiator_forced);
    ok &= u16_of(text, "generator_calorific", &a->generator_calorific);
    {
        long h;
        if (numbers(text, "hand_part", &h, 1) == 1 && h >= 0 && h < 255) out->hand_part = (int)h;
        if (numbers(text, "blade_part", &h, 1) == 1 && h >= 0 && h < 255) out->blade_part = (int)h;
        b->has_blade = out->blade_part >= 0;
        if (numbers(text, "back_l_part", &h, 1) == 1 && h >= 0 && h < 255) out->back_l_part = (int)h;
        if (numbers(text, "back_r_part", &h, 1) == 1 && h >= 0 && h < 255) out->back_r_part = (int)h;
        if (numbers(text, "arms_part", &h, 1) == 1 && h >= 12 && h < 255) out->arms_part = (int)h;
        out->head_computer = -1;
        if (numbers(text, "head_computer", &h, 1) == 1 && h >= 0 && h < 256) out->head_computer = (int)h;
    }
    {   /* [Gen2] 2026-12-10: a left-arm shield (optional): [w8 energy, w17 heat
         * defence, w23 shell defence, w24 energy defence, w26 pitch, w27 yaw] */
        long v[6];
        if (numbers(text, "shield", v, 6) == 6 && v[0] > 0 && v[1] > 0) {
            b->shield_energy = (uint16_t)(v[0] > 65535 ? 65535 : v[0]);
            a->shield.heat_def = (uint16_t)v[1];
            a->shield.def_shell = (uint16_t)(v[2] < 0 ? 0 : v[2]);
            a->shield.def_energy = (uint16_t)(v[3] < 0 ? 0 : v[3]);
            a->shield.pitch = (uint16_t)(v[4] < 0 ? 0 : v[4] > 360 ? 360 : v[4]);
            a->shield.yaw = (uint16_t)(v[5] < 0 ? 0 : v[5] > 360 ? 360 : v[5]);
        }
    }
    {   /* [Gen2] the parts' kinds for AC2's own AI; an import from before
         * them: a shield, a left-arm blade, blade arms, no extension */
        b->ai_left_kind = b->shield_energy ? 2 : b->arm_l.present && b->has_blade ? 0 : 255;
        b->ai_arms_type = b->has_blade && !b->arm_l.present ? 2 : 0;
        b->ai_ext_kind = 255;
        u8_of(text, "ai_left_kind", &b->ai_left_kind);
        u8_of(text, "ai_arms_type", &b->ai_arms_type);
        u8_of(text, "ai_ext_kind", &b->ai_ext_kind);
    }
    {   /* [Gen2] 2026-12-17: the extension's record and weapon (optional:
         * without them an extension only weighs and drains):
         * extension_def = [kind w7 low, w8, w9, w10, w12, w13, w14]
         * extension_weapon = [ammo, energy a shot, reload, attack, pods' launch points] */
        long v[7];
        if (b->extension.present && numbers(text, "extension_def", v, 7) == 7 && v[0] >= 0 && v[0] < 5) {
            for (int i = 1; i < 7; ++i) if (v[i] < 0 || v[i] > 65535) v[i] = 0;
            b->ai_ext_kind = (uint8_t)v[0];
            b->ext_power = (uint16_t)v[1];
            b->ext_cost = (uint16_t)v[2];
            b->ext_time = (uint16_t)v[3];
            b->ext_w12 = (uint16_t)v[4];
            b->ext_angle = (uint16_t)v[5];
            b->ext_range = (uint16_t)v[6];
            if (numbers(text, "extension_weapon", v, 5) == 5) {
                for (int i = 0; i < 5; ++i) if (v[i] < 0 || v[i] > 65535) v[i] = 0;
                b->ext_ammo = (uint16_t)v[0];
                b->ext_shot_energy = (uint16_t)v[1];
                b->ext_reload = (uint16_t)v[2];
                b->ext_attack = (uint16_t)v[3];
                b->ext_points = (uint8_t)(v[4] > 4 ? 4 : v[4]);
            }
        }
    }
    {   /* [Gen2] the FCS (optional: imports from before have none) */
        acr_gen2_fcs *f = &out->fcs;
        int n = 0;
        for (int k = 0; k < 4; ++k) {
            char key[16];
            long v[6];
            snprintf(key, sizeof key, "fcs_class_%d", k);
            if (numbers(text, key, v, 6) != 6 || v[0] <= 0) continue;
            f->cls[k].range_m = (int32_t)v[0];
            f->cls[k].box_v = (int16_t)v[1];
            f->cls[k].box_h = (int16_t)v[2];
            f->cls[k].inner_v = (int16_t)v[3];
            f->cls[k].inner_h = (int16_t)v[4];
            f->cls[k].time = (int16_t)v[5];
            ++n;
        }
        long m;
        if (numbers(text, "fcs_max_locks", &m, 1) == 1 && m >= 0 && m < 256) f->max_locks = (uint8_t)m;
        /* 2026-12-10: AC2's own lock rules (acr_gen2_fcs.h); 0 = Gen 1's */
        if (numbers(text, "fcs_sight", &m, 1) == 1 && m > 0 && m < 256) f->sight = (uint8_t)m;
        if (numbers(text, "fcs_precision", &m, 1) == 1 && m >= 0 && m < 256) f->precision = (uint8_t)m;
        f->ok = n == 4;
    }
    return ok;
}

int acr_gen2_roster_parse(const char *text, acr_gen2_roster *out)
{
    memset(out, 0, sizeof *out);
    if (!text) return 0;
    for (const char *p = text; p && *p; ) {
        while (*p == ' ' || *p == '\t') ++p;
        const char *line_end = strchr(p, '\n');
        const size_t len = line_end ? (size_t)(line_end - p) : strlen(p);
        char line[160];
        const size_t n = len < sizeof line - 1 ? len : sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        if (!strncmp(line, "ac ", 3) || !strncmp(line, "ac=", 3)) {
            if (out->count < ACR_GEN2_ROSTER_MAX) {
                string_of(line, "ac", out->dir[out->count], sizeof out->dir[0]);
                /* Folders are under gen2/ac2/: no way out of it. */
                if (out->dir[out->count][0] && !strstr(out->dir[out->count], "..") && out->dir[out->count][0] != '/')
                    ++out->count;
                else
                    out->dir[out->count][0] = 0;
            }
        } else if (out->count && (!strncmp(line, "name ", 5) || !strncmp(line, "name=", 5))) {
            string_of(line, "name", out->name[out->count - 1], sizeof out->name[0]);
        }
        p = line_end ? line_end + 1 : NULL;
    }
    for (int i = 0; i < out->count; ++i)
        if (!out->name[i][0]) strncpy(out->name[i], out->dir[i], sizeof out->name[i] - 1);
    return out->count;
}

int acr_gen2_acfile_voice(const acr_gen2_acfile *a) {
    if (!a || a->head_computer < 0) return 2;   /* standard, female */
    const int type = a->head_computer & 0x0F, male = (a->head_computer >> 4) & 1;
    return (type > 2 ? 2 : type) * 2 + male;
}
