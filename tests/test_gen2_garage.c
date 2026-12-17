/* [Gen2] The Gen 2 garage and shop (src/gen2/acr_gen2_garage.c), Phase B
 * step B2: AC2's fitting rules, the shop and the Gen 2 save file.
 *
 * The parts below are 24 of shop.toml's 202, as acr-import wrote them from
 * an Armored Core 2 (USA) disc (F block records, gen2-archive.md). */
#include <stdio.h>
#include <string.h>

#include "acr_gen2_garage.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const char *const k_shop_lines[] = {
    "# a part of shop.toml\n",
    "[[part]]\n",
    "f = 3400\n",
    "cat = \"head\"\n",
    "name = \"ZHD-GE/OHR\"\n",
    "price = 25700\n",
    "w = [114, 350, 0, 0, 16672, 0, 0, 745, 155, 145, 22, 1200, 240, 512, 1026, 0, 0, 0, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3420\n",
    "cat = \"core\"\n",
    "name = \"ZCX-F/ROOK\"\n",
    "price = 99800\n",
    "w = [1016, 1083, 0, 0, 16784, 0, 0, 2870, 542, 548, 442, 3170, 580, 784, 2460, 20000, 3600, 7, 480, 250, 60, 3000, 3600, 0, 0, 35840, 36493, 0, 0, 174, 0, 0]\n",
    "[[part]]\n",
    "f = 3422\n",
    "cat = \"core\"\n",
    "name = \"ECL-ONE\"\n",
    "price = 89000\n",
    "w = [754, 1320, 0, 0, 16784, 0, 0, 2320, 442, 418, 273, 2915, 640, 784, 2820, 22000, 6700, 7, 455, 255, 60, 2400, 2400, 10753, 48, 37170, 37521, 50, 100, 176, 0, 0]\n",
    "[[part]]\n",
    "f = 3425\n",
    "cat = \"core\"\n",
    "name = \"ECH-D4\"\n",
    "price = 105000\n",
    "w = [1516, 884, 0, 0, 16784, 0, 0, 3008, 664, 603, 398, 3842, 780, 776, 2000, 18000, 4000, 7, 540, 380, 40, 3000, 3600, 9729, 50, 39241, 39577, 50, 100, 179, 0, 0]\n",
    "[[part]]\n",
    "f = 3430\n",
    "cat = \"arms\"\n",
    "name = \"ZAN-414/SLA\"\n",
    "price = 23800\n",
    "w = [1400, 1510, 0, 0, 16792, 0, 0, 1702, 226, 389, 112, 768, 110, 100, 280, 6, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3441\n",
    "cat = \"arms\"\n",
    "name = \"ZAN-004/B\"\n",
    "price = 62600\n",
    "w = [2020, 1420, 0, 0, 16792, 0, 0, 1990, 315, 518, 168, 768, 110, 100, 300, 10, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3448\n",
    "cat = \"arms\"\n",
    "name = \"ZAW-XP/T9\"\n",
    "price = 82100\n",
    "w = [1900, 491, 0, 0, 16776, 0, 0, 975, 0, 0, 298, 257, 0, 0, 276, 7, 0, 0, 7, 0, 0, 130, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "weapon = [820, 48, 3817, 24]\n",
    "[[part]]\n",
    "f = 3465\n",
    "cat = \"legs\"\n",
    "name = \"ZLN-EK1/SRRT\"\n",
    "price = 46700\n",
    "w = [1429, 2398, 0, 0, 16856, 0, 0, 2646, 478, 504, 744, 35072, 4010, 452, 92, 677, 570, 1314, 553, 0, 0, 10, 125, 10, 30, 0, 16256, 52429, 16268, 39322, 16281, 26214]\n",
    "[[part]]\n",
    "f = 3469\n",
    "cat = \"legs\"\n",
    "name = \"ELN-STVM\"\n",
    "price = 65000\n",
    "w = [3428, 2414, 0, 0, 16856, 0, 0, 3828, 754, 656, 445, 22528, 7630, 162, 140, 3533, 2998, 2328, 906, 0, 0, 10, 109, 10, 30, 0, 16256, 52429, 16268, 39322, 16281, 26214]\n",
    "[[part]]\n",
    "f = 3484\n",
    "cat = \"legs\"\n",
    "name = \"ELC-HTT0808\"\n",
    "price = 25700\n",
    "w = [2972, 2922, 0, 0, 16916, 0, 0, 3688, 646, 635, 625, 3, 7842, 285, 288, 4530, 1741, 2144, 2365, 11800, 4200, 10, 111, 10, 30, 0, 16256, 52429, 16268, 39322, 16281, 26214]\n",
    "[[part]]\n",
    "f = 3500\n",
    "cat = \"booster\"\n",
    "name = \"EBT-GE\"\n",
    "price = 11000\n",
    "w = [204, 27, 0, 0, 16640, 0, 0, 9800, 4350, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3520\n",
    "cat = \"fcs\"\n",
    "name = \"DOX-105\"\n",
    "price = 11000\n",
    "w = [16, 24, 0, 0, 16592, 0, 0, 0, 16645, 8, 0, 0, 17274, 45, 25, 0, 17342, 17, 17, 15, 15, 66, 0, 32768, 17289, 21, 21, 17, 17, 36, 0, 32768]\n",
    "[[part]]\n",
    "f = 3540\n",
    "cat = \"generator\"\n",
    "name = \"GPS-VA\"\n",
    "price = 20500\n",
    "w = [305, 0, 0, 0, 16640, 0, 0, 5782, 28000, 5800, 2420, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3544\n",
    "cat = \"generator\"\n",
    "name = \"HOY-B999\"\n",
    "price = 48000\n",
    "w = [348, 0, 0, 0, 16624, 0, 0, 9947, 34000, 4500, 3760, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3562\n",
    "cat = \"radiator\"\n",
    "name = \"RBG-CM6\"\n",
    "price = 29800\n",
    "w = [153, 201, 0, 0, 16608, 0, 0, 6672, 5976, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3620\n",
    "cat = \"back\"\n",
    "name = \"EWM-S602\"\n",
    "price = 18500\n",
    "w = [245, 245, 0, 0, 16752, 0, 0, 0, 17, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "weapon = [780, 24, 140, 56]\n",
    "[[part]]\n",
    "f = 3649\n",
    "cat = \"back\"\n",
    "name = \"EWX-GCN77-4\"\n",
    "price = 77700\n",
    "w = [1756, 65, 0, 0, 16752, 0, 0, 1, 52, 86, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "weapon = [205, 140, 70, 4104]\n",
    "[[part]]\n",
    "f = 3700\n",
    "cat = \"arm_r\"\n",
    "name = \"ZWG-RF/37\"\n",
    "price = 11100\n",
    "w = [405, 6, 0, 0, 16784, 0, 0, 0, 1, 32, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "weapon = [203, 180, 20, 33]\n",
    "[[part]]\n",
    "f = 3713\n",
    "cat = \"arm_r\"\n",
    "name = \"ZWG-BZ/S55\"\n",
    "price = 50000\n",
    "w = [1010, 38, 0, 0, 16784, 0, 0, 0, 5, 45, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "weapon = [2040, 30, 185, 75]\n",
    "[[part]]\n",
    "f = 3730\n",
    "cat = \"arm_l\"\n",
    "name = \"ELS-2772\"\n",
    "price = 11000\n",
    "w = [122, 26, 0, 0, 16672, 0, 0, 0, 2050, 8, 38, 23, 748, 5, 17, 1925, 38, 0, 0, 23, 500, 124, 18, 0, 0, 0, 0, 0, 40010, 0, 16656, 0]\n",
    "[[part]]\n",
    "f = 3735\n",
    "cat = \"arm_l\"\n",
    "name = \"EES-255S\"\n",
    "price = 13800\n",
    "w = [123, 18, 0, 0, 16672, 0, 0, 2, 2880, 8, 0, 0, 0, 0, 0, 0, 0, 381, 0, 0, 0, 0, 0, 206, 212, 244, 72, 74, 66, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3750\n",
    "cat = \"option\"\n",
    "name = \"SP-S/SCR\"\n",
    "price = 24200\n",
    "w = [0, 0, 0, 0, 16624, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3752\n",
    "cat = \"option\"\n",
    "name = \"SP-BCNDR\"\n",
    "price = 32900\n",
    "w = [0, 0, 0, 0, 16624, 0, 0, 4, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
    "[[part]]\n",
    "f = 3755\n",
    "cat = \"option\"\n",
    "name = \"SP-CIR-K\"\n",
    "price = 41000\n",
    "w = [0, 0, 0, 0, 16624, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
};
static char k_shop[8192];

static acr_gen2_shop shop;

static void test_parse(void) {
    k_shop[0] = 0;
    for (size_t i = 0; i < sizeof k_shop_lines / sizeof k_shop_lines[0]; ++i)
        strncat(k_shop, k_shop_lines[i], sizeof k_shop - strlen(k_shop) - 1);
    CHECK(acr_gen2_shop_parse(k_shop, &shop) == 24);
    const acr_gen2_shop_part *p = acr_gen2_shop_find(&shop, 3420);
    CHECK(p && !strcmp(p->name, "ZCX-F/ROOK") && p->cat == ACR_GEN2_CAT_CORE && p->price == 99800);
    CHECK(p && p->w[11] == 3170 && acr_gen2_core_slots(p) == 16);
    CHECK(acr_gen2_legs_own_booster(acr_gen2_shop_find(&shop, 3484)));     /* ELC-HTT0808, caterpillar */
    CHECK(!acr_gen2_legs_own_booster(acr_gen2_shop_find(&shop, 3469)));    /* ELN-STVM */
    CHECK(acr_gen2_weapon_arms(acr_gen2_shop_find(&shop, 3448)));          /* ZAW-XP/T9 */
    CHECK(!acr_gen2_weapon_arms(acr_gen2_shop_find(&shop, 3430)));
    CHECK(acr_gen2_two_slot(acr_gen2_shop_find(&shop, 3649)));             /* EWX-GCN77-4 */
    CHECK(!acr_gen2_two_slot(acr_gen2_shop_find(&shop, 3620)));
    CHECK(acr_gen2_option_slots(acr_gen2_shop_find(&shop, 3755)) == 5);    /* SP-CIR-K */
    CHECK(acr_gen2_shop_find(&shop, 3700)->has_weapon);
    CHECK(!acr_gen2_shop_find(&shop, 9999));
}

/* [Gen2] Another Age's new parts (shop-aa.toml, from an AA disc import) are
 * added after AC2's; an id AC2's shop already has is skipped. The two below
 * are as acr-import wrote them from the AA disc. */
static void test_another_age(void) {
    static const char k_aa[] =
        "# Armored Core 2: Another Age's new parts\n"
        "[[part]]\nf = 4005\ncat = \"legs\"\nname = \"ZLR-ARROW\"\ntype = \"FLOAT LEGS\"\nprice = 97000\nmaker = 0\naa = 1\n"
        "w = [2477, 2954, 0, 0, 16856, 0, 0, 2880, 412, 478, 965, 4, 3930, 648, 130, 1135, 1220, 0, 3265, 22000, 5070, 10, 122, 10, 30, 0, 16256, 52429, 16268, 39322, 16281, 26214]\n"
        "[[part]]\nf = 4027\ncat = \"arm_r\"\nname = \"EWG-RF-10LB\"\ntype = \"RIFLE\"\nprice = 39900\nmaker = 1\naa = 1\n"
        "w = [498, 14, 0, 0, 16784, 0, 0, 0, 1, 57, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n"
        "weapon = [350, 120, 60, 23]\n"
        "[[part]]\nf = 3420\ncat = \"core\"\nname = \"NOT AC2'S\"\nprice = 1\naa = 1\n";
    static acr_gen2_shop s;
    s = shop;
    CHECK(acr_gen2_shop_parse_more(k_aa, &s) == shop.count + 2);
    const acr_gen2_shop_part *legs = acr_gen2_shop_find(&s, 4005), *rifle = acr_gen2_shop_find(&s, 4027);
    CHECK(legs && legs->aa && legs->cat == ACR_GEN2_CAT_LEGS && legs->price == 97000);
    CHECK(acr_gen2_legs_own_booster(legs));                                     /* hover: no booster */
    CHECK(rifle && rifle->aa && rifle->has_weapon && rifle->weapon[0] == 350);
    CHECK(!strcmp(acr_gen2_shop_find(&s, 3420)->name, "ZCX-F/ROOK"));         /* AC2's part wins */
    CHECK(!acr_gen2_shop_find(&s, 3420)->aa);
    acr_gen2_garage_ac ac;
    acr_gen2_garage_ac_default(&ac);
    int rm = 0;
    CHECK(acr_gen2_equip(&s, &ac, ACR_GEN2_SLOT_ARM_R, 4027, &rm) == ACR_GEN2_EQ_OK);
    CHECK(acr_gen2_shop_parse_more(NULL, &s) == shop.count + 2);
}

static void test_default_fits(void) {
    acr_gen2_garage_ac ac;
    acr_gen2_garage_ac_default(&ac);
    acr_gen2_totals t;
    acr_gen2_totals_of(&shop, &ac, &t);
    CHECK(t.upper == 3656 && t.legs_max == 7630);
    CHECK(t.arms_load == 1805 && t.core_max == 3170);
    CHECK(t.drain == 5615 && t.output == 9947);
    CHECK(t.weight == 3656 + 3428);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_OK);
}

static void test_fitting(void) {
    acr_gen2_garage_ac ac;
    int rm = 0;
    acr_gen2_garage_ac_default(&ac);
    /* caterpillar legs: the booster comes off, and can't go back on */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_LEGS, 3484, &rm) == ACR_GEN2_EQ_OK);
    CHECK(rm == ACR_GEN2_REMOVED_BOOSTER && ac.slot[ACR_GEN2_SLOT_BOOSTER] == 0);
    CHECK(!strcmp(acr_gen2_equip_message(0, rm), "UNEQUIPPED THE BOOSTER."));
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BOOSTER, 3500, &rm) == ACR_GEN2_EQ_NO_BOOSTER);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_OK);   /* no booster needed */
    /* back on two legs without a booster: incomplete */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_LEGS, 3469, &rm) == ACR_GEN2_EQ_OK && rm == 0);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_INCOMPLETE);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BOOSTER, 3500, &rm) == ACR_GEN2_EQ_OK);
    /* wrong slot, unknown part */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_HEAD, 3420, &rm) == ACR_GEN2_EQ_WRONG_SLOT);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_HEAD, 3999, &rm) == ACR_GEN2_EQ_UNKNOWN);
    /* weapon arms take the arm weapons off and refuse new ones */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_ARM_L, 3730, &rm) == ACR_GEN2_EQ_OK);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_ARMS, 3448, &rm) == ACR_GEN2_EQ_OK);
    CHECK(rm == (ACR_GEN2_REMOVED_ARM_R | ACR_GEN2_REMOVED_ARM_L));
    CHECK(!strcmp(acr_gen2_equip_message(0, rm), "THE RIGHT AND LEFT-HAND WEAPONS HAVE BEEN REMOVED."));
    CHECK(!ac.slot[ACR_GEN2_SLOT_ARM_R] && !ac.slot[ACR_GEN2_SLOT_ARM_L]);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_ARM_R, 3700, &rm) == ACR_GEN2_EQ_WEAPON_ARMS);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_OK);
    /* a two-slot back unit fills both shoulders */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_L, 3620, &rm) == ACR_GEN2_EQ_OK && rm == 0);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_R, 3620, &rm) == ACR_GEN2_EQ_OK && rm == 0);
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_L, 3649, &rm) == ACR_GEN2_EQ_OK);
    CHECK(rm == ACR_GEN2_REMOVED_SHOULDER && ac.slot[ACR_GEN2_SLOT_BACK_L] == 0 && ac.slot[ACR_GEN2_SLOT_BACK_R] == 3649);
    CHECK(!strcmp(acr_gen2_equip_message(0, rm), "SHOULDER PARTS HAVE BEEN REMOVED."));
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_L, 3620, &rm) == ACR_GEN2_EQ_OK);
    CHECK(rm == ACR_GEN2_REMOVED_SHOULDER && ac.slot[ACR_GEN2_SLOT_BACK_L] == 3620 && ac.slot[ACR_GEN2_SLOT_BACK_R] == 0);
    /* taking a part off */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_L, 0, &rm) == ACR_GEN2_EQ_OK && !ac.slot[ACR_GEN2_SLOT_BACK_L]);
}

static void test_sortie_check(void) {
    acr_gen2_garage_ac ac;
    int rm;
    /* legs ZLN-EK1/SRRT (max weight 4010) under the test AC + EWX-GCN77-4: 5412 */
    acr_gen2_garage_ac_default(&ac);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_LEGS, 3465, &rm);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_R, 3649, &rm);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_OVERWEIGHT);
    CHECK(!strcmp(acr_gen2_fit_message(ACR_GEN2_FIT_OVERWEIGHT), "YOUR AC IS OVERWEIGHT."));
    /* ECL-ONE (2915) under ZAN-004/B 2020 + ZWG-BZ/S55 1010 */
    acr_gen2_garage_ac_default(&ac);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_CORE, 3422, &rm);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_ARMS, 3441, &rm);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_ARM_R, 3713, &rm);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_ARMS_OVERWEIGHT);
    /* GPS-VA (output 5782) under 5615 + EWM-S602's 245 */
    acr_gen2_garage_ac_default(&ac);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_GENERATOR, 3540, &rm);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_OK);
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_BACK_L, 3620, &rm);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_ENERGY);
    /* no generator */
    acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_GENERATOR, 0, &rm);
    CHECK(acr_gen2_fit_check(&shop, &ac) == ACR_GEN2_FIT_INCOMPLETE);
}

static void test_options(void) {
    acr_gen2_garage_ac ac;
    int rm;
    acr_gen2_garage_ac_default(&ac);   /* ZCX-F/ROOK: 16 slots */
    CHECK(acr_gen2_option_toggle(&shop, &ac, 5));    /* SP-CIR-K 5 */
    CHECK(acr_gen2_option_toggle(&shop, &ac, 2));    /* SP-BCNDR 4 */
    CHECK(acr_gen2_option_toggle(&shop, &ac, 0));    /* SP-S/SCR 2 */
    CHECK(!acr_gen2_option_toggle(&shop, &ac, 1));   /* not in this shop */
    acr_gen2_totals t;
    acr_gen2_totals_of(&shop, &ac, &t);
    CHECK(t.slots_used == 11 && t.slots == 16);
    CHECK(acr_gen2_option_toggle(&shop, &ac, 0) && !(ac.options & 1));   /* off again */
    /* ECH-D4: 8 slots; 9 used, so the last (SP-CIR-K) comes off */
    CHECK(acr_gen2_equip(&shop, &ac, ACR_GEN2_SLOT_CORE, 3425, &rm) == ACR_GEN2_EQ_OK);
    CHECK(rm == ACR_GEN2_REMOVED_OPTIONS && ac.options == (1u << 2));
    CHECK(!acr_gen2_option_toggle(&shop, &ac, 5));   /* 4 + 5 > 8: "NOT ENOUGH OPEN SLOTS." */
}

/* The garage before AC2's new-game values (PR #417): the test AC owned and
 * fitted, no credits, the test switch on. */
static void test_ac_garage(acr_gen2_garage *g) {
    memset(g, 0, sizeof *g);
    acr_gen2_garage_ac_default(&g->ac);
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i)
        if (g->ac.slot[i]) { g->own_f[g->own_count] = g->ac.slot[i]; g->own_n[g->own_count++] = 1; }
    g->all_parts = 1;
}

/* AC2's new game (SLUS_200.14 0x102378, 0x1ECC68, 0x1EC570). */
static void test_new_game(void) {
    acr_gen2_garage g;
    acr_gen2_garage_new(&g);
    CHECK(g.credits == 5000 && g.all_parts == 0);
    static const uint16_t want[ACR_GEN2_SLOTS] = { 3400, 3421, 3431, 3460, 3500, 3520, 3540, 3560, 0, 0, 3640, 3620, 3700, 3730 };
    CHECK(!memcmp(g.ac.slot, want, sizeof want) && g.ac.options == 0);
    CHECK(g.own_count == 12);
    for (int i = 0; i < ACR_GEN2_SLOTS; ++i)
        if (want[i]) CHECK(acr_gen2_owned(&g, want[i]) == 1 && acr_gen2_spare(&g, want[i]) == 0);
    CHECK(!acr_gen2_owned(&g, 3420) && !acr_gen2_can_fit(&g, ACR_GEN2_SLOT_CORE, 3420));
}

static void test_garage_and_shop(void) {
    acr_gen2_garage g;
    test_ac_garage(&g);
    CHECK(g.all_parts == 1 && g.credits == 0 && g.versus_gen1 == 0);
    CHECK(acr_gen2_owned(&g, 3420) == 1 && acr_gen2_spare(&g, 3420) == 0);
    CHECK(acr_gen2_buy(&shop, &g, 3422) == ACR_GEN2_SHOP_NO_CREDITS);
    g.credits = 100000;
    CHECK(acr_gen2_buy(&shop, &g, 3422) == ACR_GEN2_SHOP_OK && g.credits == 100000 - 89000);
    CHECK(acr_gen2_owned(&g, 3422) == 1 && acr_gen2_spare(&g, 3422) == 1);
    CHECK(acr_gen2_sell(&shop, &g, 3420) == ACR_GEN2_SHOP_NONE_SPARE);   /* fitted */
    g.all_parts = 0;
    CHECK(acr_gen2_can_fit(&g, ACR_GEN2_SLOT_CORE, 3422));
    CHECK(!acr_gen2_can_fit(&g, ACR_GEN2_SLOT_CORE, 3425));
    CHECK(acr_gen2_can_fit(&g, ACR_GEN2_SLOT_CORE, 3420));   /* the one fitted there */
    /* two of a back unit for both shoulders */
    g.credits = 1000000;
    CHECK(acr_gen2_buy(&shop, &g, 3620) == ACR_GEN2_SHOP_OK);
    int rm;
    acr_gen2_equip(&shop, &g.ac, ACR_GEN2_SLOT_BACK_L, 3620, &rm);
    CHECK(!acr_gen2_can_fit(&g, ACR_GEN2_SLOT_BACK_R, 3620));
    CHECK(acr_gen2_buy(&shop, &g, 3620) == ACR_GEN2_SHOP_OK);
    CHECK(acr_gen2_can_fit(&g, ACR_GEN2_SLOT_BACK_R, 3620));
    CHECK(acr_gen2_sell(&shop, &g, 3422) == ACR_GEN2_SHOP_OK && acr_gen2_owned(&g, 3422) == 0);
    /* the save, there and back */
    g.stored_used[1] = 1;
    acr_gen2_garage_ac_default(&g.stored[1]);
    snprintf(g.stored[1].name, sizeof g.stored[1].name, "SPARE \"ONE\"");
    snprintf(g.ac.name, sizeof g.ac.name, "MY AC");
    g.ac.options = 0x24;
    snprintf(g.ac.emblem, sizeof g.ac.emblem, "g:12");          /* [Gen2] AC2's preset emblem 12 */
    snprintf(g.stored[1].emblem, sizeof g.stored[1].emblem, "u:user-003\"x");   /* a stray quote is dropped */
    g.credits = -1234;
    g.versus_gen1 = 1;   /* [Gen2] B4 */
    static char text[16384];
    const int n = acr_gen2_garage_write(&g, text, sizeof text);
    CHECK(n > 0);
    acr_gen2_garage r;
    CHECK(acr_gen2_garage_parse(text, &r));
    CHECK(r.credits == -1234 && r.all_parts == 0 && !strcmp(r.ac.name, "MY AC"));
    CHECK(r.versus_gen1 == 1);
    CHECK(!memcmp(r.ac.slot, g.ac.slot, sizeof r.ac.slot) && r.ac.options == 0x24);
    CHECK(acr_gen2_owned(&r, 3620) == 2 && acr_gen2_owned(&r, 3420) == 1 && r.own_count == g.own_count);
    CHECK(!r.stored_used[0] && r.stored_used[1] && r.stored[1].slot[ACR_GEN2_SLOT_CORE] == 3420);
    CHECK(!strcmp(r.stored[1].name, "SPARE  ONE "));
    CHECK(!strcmp(r.ac.emblem, "g:12") && !strcmp(r.stored[1].emblem, "u:user-003x"));
    CHECK(!r.stored[0].emblem[0]);
    CHECK(acr_gen2_garage_write(&g, text, 40) == 0);   /* too small */
    CHECK(!acr_gen2_garage_parse("credits = 5\n", &r) && r.credits == 5000 && !r.all_parts);   /* not a Gen 2 garage: a new one */
    CHECK(!acr_gen2_garage_parse(NULL, &r));
}

/* The radar a build carries (AC2 records: EHD-NIGHTEYE's radar, ZHD-GE/OHR has
 * none, the ZRS-554/BW back radar reaches further). */
static void test_radar(void) {
    static acr_gen2_shop rs;
    const char *text =
        "[[part]]\nf = 3400\ncat = \"head\"\nname = \"ZHD-GE/OHR\"\nprice = 25700\n"
        "w = [114, 350, 0, 0, 16672, 0, 0, 745, 155, 145, 22, 1200, 240, 512, 1026, 0, 0, 0, 0, 0, 60, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n"
        "[[part]]\nf = 3402\ncat = \"head\"\nname = \"EHD-NIGHTEYE\"\nprice = 49700\n"
        "w = [197, 680, 0, 0, 16672, 0, 0, 840, 177, 155, 80, 1020, 396, 770, 1281, 0, 17302, 0, 0, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n"
        "[[part]]\nf = 3640\ncat = \"back\"\nname = \"ZRS-554/BW\"\ntype = \"RADAR\"\nprice = 12100\n"
        "w = [188, 199, 0, 0, 16752, 0, 0, 256, 35, 0, 0, 0, 0, 0, 0, 0, 17387, 0, 17302, 1, 1, 262, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n";
    CHECK(acr_gen2_shop_parse(text, &rs) == 3);
    float r = -1.0f;
    int sc = -1;
    CHECK(!acr_gen2_radar(acr_gen2_shop_find(&rs, 3400), NULL, NULL, &r, &sc) && r == 0.0f && sc == 0);
    CHECK(acr_gen2_radar(acr_gen2_shop_find(&rs, 3402), NULL, NULL, &r, &sc) && r == 300.0f && sc == 80);
    CHECK(acr_gen2_radar(acr_gen2_shop_find(&rs, 3400), NULL, acr_gen2_shop_find(&rs, 3640), &r, &sc) && r == 470.0f &&
          sc == ACR_GEN2_BACK_RADAR_SCAN);
    CHECK(acr_gen2_radar(acr_gen2_shop_find(&rs, 3402), acr_gen2_shop_find(&rs, 3640), NULL, &r, &sc) && r == 470.0f);
    CHECK(!acr_gen2_radar(NULL, NULL, NULL, NULL, NULL));
}

/* B3: AC2 ARENA prize money into the Gen 2 garage (AC2's pay, 0x253BD8). */
static void test_earn(void) {
    acr_gen2_garage g;
    acr_gen2_garage_new(&g);
    CHECK(g.credits == 5000);   /* AC2's new game */
    g.credits = 0;
    CHECK(acr_gen2_garage_earn(&g, 15000 * 100) == 1500000 && g.credits == 1500000);   /* rank 1's prize x 100 */
    CHECK(acr_gen2_garage_earn(&g, 0) == 0 && acr_gen2_garage_earn(&g, -5) == 0 && g.credits == 1500000);
    g.credits = -20000;   /* in debt (AC2 allows it): paid down first */
    CHECK(acr_gen2_garage_earn(&g, 50000) == 50000 && g.credits == 30000);
    g.credits = 9990000;  /* the cap */
    CHECK(acr_gen2_garage_earn(&g, 600000) == 9999 && g.credits == ACR_GEN2_CREDITS_MAX);
    CHECK(acr_gen2_garage_earn(&g, 1) == 0 && g.credits == ACR_GEN2_CREDITS_MAX);
    g.credits = ACR_GEN2_CREDITS_MAX + 5;   /* (a hand-edited save) never taken down */
    CHECK(acr_gen2_garage_earn(&g, 100) == 0 && g.credits == ACR_GEN2_CREDITS_MAX + 5);
    CHECK(acr_gen2_garage_earn(&g, (int64_t)1 << 40) == 0);   /* no overflow */
    /* the save keeps it */
    g.credits = 1234500;
    static char text[16384];
    CHECK(acr_gen2_garage_write(&g, text, sizeof text) > 0);
    acr_gen2_garage r;
    CHECK(acr_gen2_garage_parse(text, &r) && r.credits == 1234500);
}

int main(void) {
    test_parse();
    test_another_age();
    test_earn();
    test_default_fits();
    test_fitting();
    test_sortie_check();
    test_options();
    test_new_game();
    test_garage_and_shop();
    test_radar();
    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("gen2 garage: all passed\n");
    return 0;
}
