/* Master of Arena's mission enemy ACs: the records the importer writes to
 * stages/MM/enemy-acs.toml (tools/acr_import/acr_enemy_ac_moa.c), read
 * back for the battle's enemy-AC player (acr_gen1_battle.c, "enemy-ac").
 *
 * What every field means: ACG1PLUS docs/research/missions/moa/enemy-ac.md
 * (section 3 the record, 12 what the weapons fire, 12.6 how four legs
 * move). Speeds are 64ths of a world unit a tick, clocks are screen
 * refreshes (60 a second), distances in the modes are twice the world
 * distance, as on the disc. No game data here: the numbers come from the
 * player's own import. */
#ifndef ACR_GEN1_EAC_H
#define ACR_GEN1_EAC_H

#include <stdint.h>
#include <stddef.h>

#define ACR_GEN1_EAC_MODES    8
#define ACR_GEN1_EAC_SETS     12
#define ACR_GEN1_EAC_ACTIONS  32
#define ACR_GEN1_EAC_WEAPONS  3
#define ACR_GEN1_EAC_MAX      24     /* records on one map (the disc's most is 2 types x 2) */

typedef struct acr_gen1_eac_weapon {
    uint8_t  kind;                   /* 0 / 128 gun, 1 launcher, 2 cannon */
    uint16_t shot_code;
    uint8_t  player_kind;            /* the player weapon kind whose shot it fires: 0 gun, 1 missile, 2 cannon */
    int16_t  model_id;               /* -1 none */
    char     part[12];               /* the player part's category ("" none) */
    uint16_t part_index;
    uint8_t  flags;                  /* shot code bits 0x10 / 0x20 / 0x40 / 0x80 */
    uint8_t  shot_arg;
    uint8_t  muzzles[4];
    int8_t   arm_pose;
    uint8_t  fire_anim;
    uint8_t  weight, keep_seconds;
    uint16_t fire_chance;            /* out of 256 (the record's byte + 1) */
    uint8_t  burst, lead;
    int16_t  range;
    int16_t  aim_box[4];             /* pitch down, pitch up, yaw left, yaw right */
    int16_t  max_locks, ticks_per_lock;
    uint8_t  wait_ticks;
    uint8_t  hit_flags;
    uint16_t attack;
    uint8_t  impact;
    /* Cannons (the missions engine's cannon table, by the shot code's low
     * nibble; imports from chat 4m on, else 0): the speed it leads with,
     * its push back (x the record's recoil >> 8) and its wait after a shot. */
    int16_t  cannon_speed;
    uint16_t cannon_kick;
    uint8_t  cannon_reload;
} acr_gen1_eac_weapon;

typedef struct acr_gen1_eac_mode {
    int32_t  enter, stay, split;     /* twice the world distance; 2147483647 = any */
    uint16_t most;                   /* refreshes it may stay in the mode */
    uint8_t  far_w[ACR_GEN1_EAC_SETS], near_w[ACR_GEN1_EAC_SETS];
    uint16_t far_keep[ACR_GEN1_EAC_SETS], near_keep[ACR_GEN1_EAC_SETS];
} acr_gen1_eac_mode;

typedef struct acr_gen1_eac {
    uint8_t  type;                   /* the objects' handler it belongs to */
    uint8_t  second;                 /* the swapped-in record of missions 7 and 17 */
    uint8_t  team;
    uint8_t  legs_class;             /* 0 biped, 2 four legs (enemy-ac.md 12.4) */
    uint16_t lift, max_climb, air_accel, air_max, ground_accel, ground_max, turn_step;
    uint16_t recoil;                 /* +0x24: a cannon shot pushes it back by this x the cannon table's +2 >> 8 */
    uint16_t blade_attack, blade_reach;
    uint8_t  modes, move_sets, actions, weapons;
    uint8_t  obstacle_command;
    uint8_t  mode_w[ACR_GEN1_EAC_MODES];
    acr_gen1_eac_mode mode[ACR_GEN1_EAC_MODES];
    uint8_t  action[ACR_GEN1_EAC_ACTIONS];               /* command codes */
    uint8_t  set[ACR_GEN1_EAC_SETS][ACR_GEN1_EAC_ACTIONS + 1];   /* weight of nothing, then one per action */
    acr_gen1_eac_weapon weapon[ACR_GEN1_EAC_WEAPONS];
} acr_gen1_eac;

/* Reads an enemy-acs.toml text into out[0..max). Returns the number of
 * records read (0 for none or a text that isn't one). Keys it doesn't know
 * are skipped, so older and newer imports both read. */
int acr_gen1_eac_parse(const char *text, size_t len, acr_gen1_eac *out, int max);

/* The record for object type `type` (not a swapped-in one), or NULL. */
const acr_gen1_eac *acr_gen1_eac_find(const acr_gen1_eac *list, int n, int type);

#endif
