/* [Gen2] The Gen 2 garage and shop (Phase B step B2, 2026-12-14): Armored
 * Core 2's parts list, its fitting rules and the player's Gen 2 garage, kept
 * apart from the Gen 1 garage and saves.
 *
 * The parts come from <import>/gen2/ac2/shop.toml, which acr-import writes
 * from the disc's F block (every shop part with its record; tools/acr_import
 * acr_models_ac2.c export_shop). The rules are AC2's own, from the game's
 * help text and messages on the disc (AC2DATA.BIN 1997, "AC Assembly", and
 * 3303, the garage's messages; docs/research/gen2-garage.md):
 *
 *  - Sortie check (message set 6, in this order): every required part
 *    (head, core, arms, legs, FCS, generator, radiator, and a booster unless
 *    the legs have their own) or "YOUR EQUIPMENT IS INCOMPLETE."; the weight
 *    of everything but the legs within the legs' maximum weight or "YOUR AC
 *    IS OVERWEIGHT."; the arms and both arm weapons within the core's maximum
 *    weight or "ARMS ARE OVERWEIGHT."; every part's energy drain within the
 *    generator's output or "ENERGY OUTPUT INSUFFICIENT."
 *  - Fitting (message set 2): caterpillar and hover legs take no booster
 *    ("UNEQUIPPED THE BOOSTER."); weapon arms take no arm weapons ("THE RIGHT
 *    AND LEFT-HAND WEAPONS HAVE BEEN REMOVED."); a two-slot back unit (record
 *    w7 low byte 1: the EWX/ZWX units and ZXR-S/STEALTH) fills both
 *    shoulders ("SHOULDER PARTS HAVE BEEN REMOVED.").
 *  - Optional parts (message set 0): their slots (record w7) within the
 *    core's (w13 low byte), or "NOT ENOUGH OPEN SLOTS."
 *  - Shop (message set 1): a part sells for what it cost.
 *
 * Pure C, no SDL: the screen is src/platform/sdl3/gen2_garage.c. */
#ifndef ACR_GEN2_GARAGE_H
#define ACR_GEN2_GARAGE_H

#include <stdint.h>

/* Shop categories, in shop.toml's `cat` names and AC2's shop order. */
enum {
    ACR_GEN2_CAT_HEAD, ACR_GEN2_CAT_CORE, ACR_GEN2_CAT_ARMS, ACR_GEN2_CAT_LEGS, ACR_GEN2_CAT_BOOSTER,
    ACR_GEN2_CAT_FCS, ACR_GEN2_CAT_GENERATOR, ACR_GEN2_CAT_RADIATOR, ACR_GEN2_CAT_INSIDE, ACR_GEN2_CAT_EXTENSION,
    ACR_GEN2_CAT_BACK, ACR_GEN2_CAT_ARM_R, ACR_GEN2_CAT_ARM_L, ACR_GEN2_CAT_OPTION,
    ACR_GEN2_CATS
};
const char *acr_gen2_cat_name(int cat);    /* shop.toml's name: "head" ... "option" */
const char *acr_gen2_cat_title(int cat);   /* the screen's: "HEAD" ... "OPTIONAL PARTS" */

#define ACR_GEN2_REC_WORDS 32
#define ACR_GEN2_SHOP_MAX 288   /* AC2 has 202 shop parts, Another Age 272 */
#define ACR_GEN2_OPTIONS 16     /* F 3750-3765 */
#define ACR_GEN2_OPTION_F 3750

typedef struct acr_gen2_shop_part {
    uint16_t f;                 /* shop package (F block id) */
    uint8_t cat;                /* ACR_GEN2_CAT_* */
    uint8_t maker;              /* 0 Zio, 1 Emeraude, 2 the third */
    uint8_t aa;                 /* an Another Age part (shop-aa.toml), not in AC2 */
    char name[20], type[20];
    uint32_t price;
    uint16_t w[ACR_GEN2_REC_WORDS];   /* the record's u16 words from +114 (gen2-archive.md) */
    uint8_t has_weapon;
    uint16_t weapon[4];         /* its file 10 row: attack, ammo, ammo price or energy a shot, reload */
} acr_gen2_shop_part;

typedef struct acr_gen2_shop {
    int count;
    acr_gen2_shop_part part[ACR_GEN2_SHOP_MAX];
} acr_gen2_shop;

/* Reads shop.toml's text; how many parts (0: none). */
int acr_gen2_shop_parse(const char *text, acr_gen2_shop *out);
/* [Gen2] Adds more parts after those already read: Another Age's new parts
 * (gen2/ac2/shop-aa.toml, from an AA disc import), listed after AC2's own.
 * Ids already in the shop are skipped. The shop's new count. */
int acr_gen2_shop_parse_more(const char *text, acr_gen2_shop *out);
const acr_gen2_shop_part *acr_gen2_shop_find(const acr_gen2_shop *s, uint16_t f);

/* What a part is, by its record. */
int acr_gen2_legs_own_booster(const acr_gen2_shop_part *legs);   /* caterpillar or hover */
int acr_gen2_weapon_arms(const acr_gen2_shop_part *arms);         /* the arms are a weapon */
int acr_gen2_two_slot(const acr_gen2_shop_part *back);            /* fills both shoulders */
/* The radar an AC carries, for AC2's radar screen (docs/research/gen2-hud.md
 * "Radar"): a head with a radar (w14 bit 0x100) gives its range (the float
 * in w15-16, AC2 units) and scanning interval (w19, frames: the blips are
 * redrawn that often); a back radar unit (type RADAR) its range, the
 * longer one counting. Its interval isn't read yet: ACR_GEN2_BACK_RADAR_SCAN
 * frames (a guess). 0 and range 0: no radar (no blips). */
#define ACR_GEN2_BACK_RADAR_SCAN 30
int acr_gen2_radar(const acr_gen2_shop_part *head, const acr_gen2_shop_part *back_l, const acr_gen2_shop_part *back_r,
                   float *range, int *scan);
int acr_gen2_option_slots(const acr_gen2_shop_part *opt);         /* slots it takes */
int acr_gen2_core_slots(const acr_gen2_shop_part *core);          /* slots it has */

/* An AC: one part per slot (F ids, 0 = empty) and the optional parts. Back
 * units by their first-set package (F 3620-3651); a two-slot unit sits in
 * back_r with back_l empty, as AC2's arena Ravens store it. */
enum {
    ACR_GEN2_SLOT_HEAD, ACR_GEN2_SLOT_CORE, ACR_GEN2_SLOT_ARMS, ACR_GEN2_SLOT_LEGS, ACR_GEN2_SLOT_BOOSTER,
    ACR_GEN2_SLOT_FCS, ACR_GEN2_SLOT_GENERATOR, ACR_GEN2_SLOT_RADIATOR, ACR_GEN2_SLOT_INSIDE,
    ACR_GEN2_SLOT_EXTENSION, ACR_GEN2_SLOT_BACK_L, ACR_GEN2_SLOT_BACK_R, ACR_GEN2_SLOT_ARM_R, ACR_GEN2_SLOT_ARM_L,
    ACR_GEN2_SLOTS
};
int acr_gen2_slot_cat(int slot);           /* the shop category a slot takes */
const char *acr_gen2_slot_title(int slot); /* "HEAD" ... "L ARM WEAPON" */

#define ACR_GEN2_EMBLEM_MAX 40   /* = EMBLEM_ID_MAX (src/platform/sdl3/emblem.h) */
typedef struct acr_gen2_garage_ac {
    char name[24];
    uint16_t slot[ACR_GEN2_SLOTS];
    uint16_t options;           /* bit n = F 3750 + n */
    char emblem[ACR_GEN2_EMBLEM_MAX];   /* the shoulder emblem, an emblem.h id ("g:N" AC2's own); "" none.
                                           Kept with the AC, as AC2's AC DATA does */
} acr_gen2_garage_ac;

/* The test AC (ZHD-GE/OHR, ZCX-F/ROOK, ZAN-414/SLA, ELN-STVM, EBT-GE, DOX-105,
 * HOY-B999, RBG-CM6, ZWG-RF/37): acr-import's test-ac, the new Gen 2 garage's AC. */
void acr_gen2_garage_ac_default(acr_gen2_garage_ac *ac);
/* AC2's own starting AC, from the game's new-game code (SLUS_200.14
 * 0x1EC570): ZHD-GE/OHR, ECM-XR00, EAN-S0, ZLN-XX0/TP, EBT-GE, DOX-105,
 * GPS-VA, RPS-MER/SA, ZWG-RF/37 rifle, ELS-2772 laser blade, EWM-S602
 * missiles (right back) and ZRS-554/BW radar (left back); no inside part,
 * extension or optional parts. A new Gen 2 garage's AC. */
void acr_gen2_garage_ac_start(acr_gen2_garage_ac *ac);

/* Fitting a part (f 0: taking the slot's part off). Returns ACR_GEN2_EQ_OK
 * or a refusal; *removed (may be NULL) gets the ACR_GEN2_REMOVED_* bits of
 * what fitting it took off. Refusals leave the AC as it was. */
enum {
    ACR_GEN2_EQ_OK = 0,
    ACR_GEN2_EQ_WRONG_SLOT,     /* the part doesn't go in that slot */
    ACR_GEN2_EQ_NO_BOOSTER,     /* a booster on legs with their own */
    ACR_GEN2_EQ_WEAPON_ARMS,    /* an arm weapon on weapon arms */
    ACR_GEN2_EQ_UNKNOWN         /* not in the shop */
};
enum {
    ACR_GEN2_REMOVED_BOOSTER = 1,   /* "UNEQUIPPED THE BOOSTER." */
    ACR_GEN2_REMOVED_ARM_R = 2,     /* both: "THE RIGHT AND LEFT-HAND WEAPONS HAVE BEEN REMOVED." */
    ACR_GEN2_REMOVED_ARM_L = 4,
    ACR_GEN2_REMOVED_SHOULDER = 8,  /* "SHOULDER PARTS HAVE BEEN REMOVED." */
    ACR_GEN2_REMOVED_OPTIONS = 16   /* a core with fewer slots: optional parts came off (ACR's own message) */
};
int acr_gen2_equip(const acr_gen2_shop *s, acr_gen2_garage_ac *ac, int slot, uint16_t f, int *removed);
/* The message for an acr_gen2_equip result / removed bits (AC2's words, upper case). */
const char *acr_gen2_equip_message(int result, int removed);

/* Optional part k (0-15) on or off: 1 done, 0 "NOT ENOUGH OPEN SLOTS." (or no core). */
int acr_gen2_option_toggle(const acr_gen2_shop *s, acr_gen2_garage_ac *ac, int k);

typedef struct acr_gen2_totals {
    int weight;         /* every part */
    int upper;          /* every part but the legs: against legs_max */
    int legs_max;       /* legs w12 */
    int arms_load;      /* arms + arm weapons: against core_max */
    int core_max;       /* core w11 */
    int drain;          /* every part's energy drain: against output */
    int output;         /* generator w7 */
    int slots_used, slots;   /* optional parts' slots, the core's */
    int ap;             /* head + core + arms + legs armour points */
} acr_gen2_totals;
void acr_gen2_totals_of(const acr_gen2_shop *s, const acr_gen2_garage_ac *ac, acr_gen2_totals *t);

/* AC2's sortie check, in its order. */
enum {
    ACR_GEN2_FIT_OK = 0,
    ACR_GEN2_FIT_INCOMPLETE,        /* "YOUR EQUIPMENT IS INCOMPLETE." */
    ACR_GEN2_FIT_OVERWEIGHT,        /* "YOUR AC IS OVERWEIGHT." */
    ACR_GEN2_FIT_ARMS_OVERWEIGHT,   /* "ARMS ARE OVERWEIGHT." */
    ACR_GEN2_FIT_ENERGY             /* "ENERGY OUTPUT INSUFFICIENT." */
};
int acr_gen2_fit_check(const acr_gen2_shop *s, const acr_gen2_garage_ac *ac);
const char *acr_gen2_fit_message(int fit);

/* The player's Gen 2 garage: credits, what they own (count per shop part,
 * fitted ones included), the AC and four stored ACs (AC2's AC DATA). */
#define ACR_GEN2_STORED 4
#define ACR_GEN2_OWN_MAX ACR_GEN2_SHOP_MAX
typedef struct acr_gen2_garage {
    int32_t credits;            /* may go below 0, as in AC2 */
    uint8_t all_parts;          /* test: every part free to fit, the shop shut (AC DATA turns it on; a new garage has it off) */
    uint8_t versus_gen1;        /* [Gen2] B4: split screen VERSUS flies the Gen 1 garage AC (0: this Gen 2 AC) */
    int own_count;
    uint16_t own_f[ACR_GEN2_OWN_MAX];
    uint8_t own_n[ACR_GEN2_OWN_MAX];
    acr_gen2_garage_ac ac;
    uint8_t stored_used[ACR_GEN2_STORED];
    acr_gen2_garage_ac stored[ACR_GEN2_STORED];
} acr_gen2_garage;

/* A new Gen 2 garage, as AC2's new game starts (SLUS_200.14 0x102378 sets
 * the money, 0x1ECC68 the parts): 5,000 credits, and only the starting AC's
 * twelve parts owned and fitted (acr_gen2_garage_ac_start). The test switch
 * (all_parts) starts off; AC DATA turns it on. */
#define ACR_GEN2_START_CREDITS 5000
void acr_gen2_garage_new(acr_gen2_garage *g);

int acr_gen2_owned(const acr_gen2_garage *g, uint16_t f);
/* Owned and not fitted on the AC (a two-back-unit AC needs two). */
int acr_gen2_spare(const acr_gen2_garage *g, uint16_t f);
/* What the slot list may fit there: owned and spare (or all_parts), or the
 * part already in that slot. */
int acr_gen2_can_fit(const acr_gen2_garage *g, int slot, uint16_t f);

/* The shop: 1 bought / sold. Buying needs the credits; selling a spare one
 * (a fitted part can't be sold) and pays the price back. */
enum { ACR_GEN2_SHOP_OK = 0, ACR_GEN2_SHOP_NO_CREDITS, ACR_GEN2_SHOP_NONE_SPARE, ACR_GEN2_SHOP_UNKNOWN };
int acr_gen2_buy(const acr_gen2_shop *s, acr_gen2_garage *g, uint16_t f);
int acr_gen2_sell(const acr_gen2_shop *s, acr_gen2_garage *g, uint16_t f);

/* [Gen2] B3: arena prize money paid in (AC2's pay, SLUS_200.14 0x253BD8:
 * credits += prize, capped at 9,999,999; docs/research/gen2-arena.md). A
 * balance below 0 (AC2 lets it go there) is paid down first. Returns what
 * was actually added (less than `amount` at the cap; 0 for amount <= 0). */
#define ACR_GEN2_CREDITS_MAX 9999999
int32_t acr_gen2_garage_earn(acr_gen2_garage *g, int64_t amount);

/* The save file (gen2-garage.toml in the save folder; never the Gen 1
 * saves). Writes into out (size bytes); the length, 0 if it didn't fit. */
int acr_gen2_garage_write(const acr_gen2_garage *g, char *out, int size);
/* 1 if it read a Gen 2 garage; 0 leaves a new one (acr_gen2_garage_new). */
int acr_gen2_garage_parse(const char *text, acr_gen2_garage *g);

#endif
