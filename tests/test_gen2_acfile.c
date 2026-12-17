/* [Gen 2] acr-import's AC files (src/gen2/acr_gen2_acfile.c), roadmap step 2.
 *
 * tests/data/gen2/ holds three files acr-import wrote from an Armored Core 2
 * (USA) disc: the test AC's build.toml, one opponent's, and acs.toml. The
 * test AC read back from the disc's part records must give exactly the
 * numbers the compile and body tests were written with by hand
 * (acr_gen2_test_build, acr_gen2_test_armour), and so the same compile. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen2_acfile.h"
#include "acr_gen2_link.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static char *load(const char *dir, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { printf("FAIL cannot open %s\n", path); ++fails; return NULL; }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)n + 1);
    if (t && fread(t, 1, (size_t)n, f) == (size_t)n) t[n] = 0;
    else { free(t); t = NULL; }
    fclose(f);
    return t;
}

static int same_part(const acr_gen2_part *a, const acr_gen2_part *b)
{
    return a->present == b->present && a->weight == b->weight && a->energy_drain == b->energy_drain;
}

static int same_build(const acr_gen2_build *a, const acr_gen2_build *b)
{
    const acr_gen2_part *pa = &a->head, *pb = &b->head;
    for (int i = 0; i < 14; ++i) if (!same_part(pa + i, pb + i)) { printf("  part slot %d differs\n", i); return 0; }
    return a->leg_type == b->leg_type && a->jump == b->jump && a->max_weight == b->max_weight &&
           a->moving_speed == b->moving_speed && a->braking == b->braking && a->stationary_drain == b->stationary_drain &&
           a->leg_boost_power == b->leg_boost_power && a->leg_boost_drain == b->leg_boost_drain &&
           a->turn_accel == b->turn_accel && a->turning == b->turning && a->cano_turn_accel == b->cano_turn_accel &&
           a->ob_power == b->ob_power && a->ob_start_drain == b->ob_start_drain && a->ob_drain == b->ob_drain &&
           a->boost_power == b->boost_power && a->boost_drain == b->boost_drain &&
           a->energy_output == b->energy_output && a->max_charge == b->max_charge && a->red_zone == b->red_zone &&
           a->option_mask == b->option_mask && a->pilot_kind == b->pilot_kind;
}

static int same_armour_part(const acr_gen2_armour_part *a, const acr_gen2_armour_part *b)
{
    return a->ap == b->ap && a->def_shell == b->def_shell && a->def_energy == b->def_energy;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "tests/data/gen2";

    {   /* the test AC, from the disc: the same numbers as the built-in test build */
        char *t = load(dir, "test-ac-build.toml");
        acr_gen2_acfile f;
        CHECK(acr_gen2_acfile_parse(t, &f));
        CHECK(!strcmp(f.name, "TEST AC"));
        CHECK(f.hand_part == 40);   /* ZWG-RF/37 */
        CHECK(f.fcs.ok && f.fcs.max_locks == 5 && f.fcs.cls[1].range_m == 275 && f.fcs.cls[3].inner_h == 11);   /* DOX-105 */
        CHECK(f.blade_part == -1 && f.back_l_part == -1 && f.back_r_part == -1);   /* the test AC carries no more */
        CHECK(same_build(&f.build, &acr_gen2_test_build));
        const acr_gen2_armour *A = &acr_gen2_test_armour;
        CHECK(same_armour_part(&f.armour.head, &A->head) && same_armour_part(&f.armour.core, &A->core) &&
              same_armour_part(&f.armour.arms, &A->arms) && same_armour_part(&f.armour.legs, &A->legs));
        CHECK(f.armour.legs_def_stability == A->legs_def_stability && f.armour.head_auto_balancer == A->head_auto_balancer &&
              f.armour.core_heat_limit == A->core_heat_limit && f.armour.radiator_cooling == A->radiator_cooling &&
              f.armour.radiator_forced == A->radiator_forced && f.armour.generator_calorific == A->generator_calorific);
        acr_gen2_stats s1, s2;
        acr_gen2_compile(&acr_gen2_tuning_ac2, &f.build, &s1);
        acr_gen2_compile(&acr_gen2_tuning_ac2, &acr_gen2_test_build, &s2);
        CHECK(!memcmp(&s1, &s2, sizeof s1));
        CHECK(s1.weight == A->total_weight);   /* the armour's weight is the compile's */
        free(t);
    }
    {   /* [Gen2] step 3: an arena Raven on caterpillar legs has no booster and
         * may have no right-arm weapon; it still reads as a whole build */
        char *t = load(dir, "test-ac-build.toml");
        if (t) {
            char *b = strstr(t, "part_booster");
            if (b) b[0] = '#';                        /* drop the booster line */
            char *h = strstr(t, "hand_part = ");
            if (h) memcpy(h, "hand_part = -1", 14);
            acr_gen2_acfile f;
            CHECK(acr_gen2_acfile_parse(t, &f));
            CHECK(!f.build.booster.present);
            CHECK(f.hand_part == -1);
            free(t);
        }
    }
    {   /* an opponent: its own numbers, so its own movement and body */
        char *t = load(dir, "heavy-bazooka-build.toml");
        acr_gen2_acfile f;
        CHECK(acr_gen2_acfile_parse(t, &f));
        CHECK(!strcmp(f.name, "HEAVY BAZOOKA"));
        CHECK(!f.fcs.ok);   /* written before the FCS lines */
        CHECK(f.hand_part == 53);   /* ZWG-BZ/S55: 40 + its place among the right-arm weapons */
        /* EWC-GN44-AC on the right back: Gen 1 back part 80 + its place among the back units */
        CHECK(f.back_r_part == 94 && f.back_l_part == -1 && f.blade_part == -1);
        CHECK(f.build.back_r.present && f.build.back_r.weight == 1033 && !f.build.back_l.present);
        CHECK(f.build.head.weight == 378 && f.build.core.weight == 1322 && f.build.arm_r.weight == 1010);
        CHECK(f.build.boost_power == 21000 && f.build.energy_output == 13000 && f.build.max_weight == 6518);
        CHECK(f.armour.head.ap == 1012 && f.armour.legs.def_energy == 711);
        acr_gen2_stats s;
        acr_gen2_compile(&acr_gen2_tuning_ac2, &f.build, &s);
        int sum = 0;
        for (const acr_gen2_part *p = &f.build.head; p <= &f.build.arm_l; ++p) sum += p->present ? p->weight : 0;
        CHECK(s.weight == sum);   /* under the legs' limit */
        acr_gen2_stats t2;
        acr_gen2_compile(&acr_gen2_tuning_ac2, &acr_gen2_test_build, &t2);
        CHECK(s.dash_maxspd != t2.dash_maxspd);   /* not the test AC's speed */
        f.armour.total_weight = s.weight;
        acr_gen2_body b;
        acr_gen2_body_compute(&f.armour, &b);
        CHECK(b.ap == 1012 + 3164 + 1930 + 3763);
        free(t);
    }
    {   /* a file missing a needed number is refused */
        acr_gen2_acfile f;
        CHECK(!acr_gen2_acfile_parse("name = \"X\"\npart_head = [1, 2]\n", &f));
        CHECK(!acr_gen2_acfile_parse(NULL, &f));
        CHECK(f.hand_part == -1 && f.blade_part == -1 && f.back_l_part == -1 && f.back_r_part == -1);
        CHECK(f.arms_part == -1);
    }
    {   /* [Gen2] weapon arms (EAW-MG-03 ...): a Gen 1 weapon arms part, 12 and up */
        char *t = load(dir, "heavy-bazooka-build.toml");
        if (t) {
            const size_t n = strlen(t);
            char *u = malloc(n + 64);
            acr_gen2_acfile f;
            snprintf(u, n + 64, "%sarms_part = 41\n", t);
            CHECK(acr_gen2_acfile_parse(u, &f) && f.arms_part == 41);
            snprintf(u, n + 64, "%sarms_part = 3\n", t);   /* not a weapon arms index: ignored */
            CHECK(acr_gen2_acfile_parse(u, &f) && f.arms_part == -1);
            CHECK(acr_gen2_acfile_parse(t, &f) && f.arms_part == -1);   /* an older file has no line */
            free(u);
            free(t);
        }
    }
    {   /* the list */
        char *t = load(dir, "acs.toml");
        acr_gen2_roster r;
        CHECK(acr_gen2_roster_parse(t, &r) == 7);
        CHECK(!strcmp(r.dir[0], "test-ac") && !strcmp(r.name[0], "TEST AC"));
        CHECK(!strcmp(r.dir[3], "acs/03-heavy-bazooka") && !strcmp(r.name[3], "HEAVY BAZOOKA"));
        free(t);
        CHECK(acr_gen2_roster_parse("ac = \"../x\"\nac = \"/abs\"\nac = \"ok\"\n", &r) == 1 && !strcmp(r.name[0], "ok"));
    }
    {   /* [Gen2] 2026-12-10: a shield line (EES-255S) on the test AC's armour */
        acr_gen2_acfile sf;
        memset(&sf, 0, sizeof sf);
        acr_gen2_acfile_parse("shield = [2880, 381, 206, 212, 72, 74]\n", &sf);
        CHECK(sf.build.shield_energy == 2880);
        CHECK(sf.armour.shield.heat_def == 381 && sf.armour.shield.def_shell == 206 && sf.armour.shield.def_energy == 212);
        CHECK(sf.armour.shield.pitch == 72 && sf.armour.shield.yaw == 74);
        acr_gen2_armour a = acr_gen2_test_armour;
        a.shield = sf.armour.shield;
        acr_gen2_body body;
        acr_gen2_body_compute(&a, &body);
        CHECK(body.shield == 1);
        CHECK(body.shell_factor == 33 && body.shield_shell_factor == 29);    /* 1677 -> 1883 */
        CHECK(body.energy_factor == 32 && body.shield_energy_factor == 28);  /* 1738 -> 1950 */
        CHECK(body.shield_heat == 789);       /* (1 + (375 / 381 - 1) x 0.9) x 0.8 */
        CHECK(body.shield_pitch == 410 && body.shield_yaw == 421);   /* 36, 37 degrees each side */
        acr_gen2_body plain;
        acr_gen2_body_compute(&acr_gen2_test_armour, &plain);
        CHECK(plain.shield == 0);
        static acr_gen1_fighter f;
        memset(&f, 0, sizeof f);
        acr_gen2_body_fit(&f, &body);
        CHECK(f.gen2_shield == 1 && f.gen2_shield_shell == 29 && f.gen2_shield_heat == 789 && !f.gen2_shield_up);
    }
    {   /* [Gen2] an extension's record and weapon (BEX-BAMS-287, acr-import) */
        acr_gen2_acfile ef;
        acr_gen2_stats es;
        /* (a whole file needs more lines: parsed for these alone) */
        acr_gen2_acfile_parse("part_extension = [100, 50]\n"
                              "extension_def = [3, 0, 0, 0, 5190, 32, 250]\n"
                              "extension_weapon = [50, 0, 5, 92, 2]\n", &ef);
        CHECK(ef.build.extension.present && ef.build.ai_ext_kind == 3);
        CHECK(ef.build.ext_w12 == 5190 && ef.build.ext_angle == 32 && ef.build.ext_range == 250);
        CHECK(ef.build.ext_ammo == 50 && ef.build.ext_reload == 5 && ef.build.ext_attack == 92 && ef.build.ext_points == 2);
        acr_gen2_compile(&acr_gen2_tuning_ac2, &ef.build, &es);
        CHECK(es.ext_kind == ACR_GEN2_EXT_GUARD && es.ext_chance == 70 && es.ext_miss == 20);   /* 5190 = 0x1446 */
        acr_gen2_acfile_parse("part_extension = [100, 50]\n"
                              "extension_def = [0, 18000, 5700, 5130, 0, 0, 0]\n", &ef);
        acr_gen2_compile(&acr_gen2_tuning_ac2, &ef.build, &es);
        CHECK(es.ext_kind == ACR_GEN2_EXT_BACK && es.ext_cost == 5700 && es.ext_thrust == 10 && es.ext_end == 20);
        acr_gen2_acfile_parse("extension_def = [0, 18000, 5700, 5130, 0, 0, 0]\n", &ef);
        acr_gen2_compile(&acr_gen2_tuning_ac2, &ef.build, &es);
        CHECK(es.ext_kind == ACR_GEN2_EXT_NONE);   /* no extension part: none */
    }
    printf(fails ? "gen2_acfile: %d FAILED\n" : "gen2_acfile: all passed\n", fails);
    return fails != 0;
}
