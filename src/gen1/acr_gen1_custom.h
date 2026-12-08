/* Armored-CoreR's own missions, written as short text files (owner's plan,
 * 2026-12-07: "generate our own missions using the in game maps and making
 * up our own scenarios that tries to replicate enemy placement").
 *
 * A mission file (a .toml file in data/missions/acr, built into the program) names a
 * mission map, the disc mission whose enemy layout it starts from, the
 * placements it leaves out, what wins it and an optional clock. It is turned
 * into an ordinary mission spec (acr_gen1_mspec.h) so it plays on the same
 * runner, unit kinds and rules as the disc missions:
 * - the units and the player's drop come from the layout's spec (their kinds
 *   are what make them move and shoot as on the disc);
 * - the layout's own events (its radio, cutscenes, pickups, win and fail) are
 *   dropped; the file's win and clock replace them.
 * The how-to for writing one: docs/missions/CUSTOM.md.
 *
 * No operating-system calls. */
#ifndef ACR_GEN1_CUSTOM_H
#define ACR_GEN1_CUSTOM_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_missions.h"
#include "acr_gen1_mspec.h"

#define ACR_GEN1_CUSTOM_TARGETS 60
#define ACR_GEN1_CUSTOM_ADDS    14   /* placements 50-63: the mission's placement bit masks are 64 wide */
#define ACR_GEN1_CUSTOM_ADD_FIRST 50   /* added units are placements 50, 51, ... */
#define ACR_GEN1_CUSTOM_ADD_TYPE  100  /* ... of object type 100 + their own map's type */
#define ACR_GEN1_CUSTOM_TICKS_PER_S 22   /* the mission clock's rate (MoA: 3:00 = 3,960) */

enum { ACR_GEN1_CUSTOM_WIN_ALL, ACR_GEN1_CUSTOM_WIN_TARGETS };

typedef struct acr_gen1_custom_member {
    char     ac[20], pilot[20];
    uint8_t  hand, back_r, ai;             /* part numbers (255 none); ACR_GEN1_AI_* preset */
    int32_t  x, y, z;
    uint16_t facing;
} acr_gen1_custom_member;

typedef struct acr_gen1_custom {
    char     id[ACR_GEN1_MISSION_ID];       /* "C1" */
    char     name[40];
    char     requester[40];
    int32_t  reward;
    int16_t  map;                           /* mission map 0-19 */
    char     layout[12];                    /* "MOA-08": the spec its units and drop come from; "none" (PP maps): no own units */
    uint8_t  start;                         /* the player's drop: a placement (0 = the disc's) */
    uint32_t time_ticks;                    /* 0 = no clock */
    uint64_t leave_out;                     /* placements (bit n) that are not made */
    uint64_t wrecked;                       /* placements left standing as smoking wrecks (not made either) */
    /* Units borrowed from another mission map (`add_from`), each one of its
     * placements put at a spot of ours (`add = [placement, x, y, z, facing]`,
     * as objects.toml writes positions). They join as placements 50, 51 ...
     * of type 100 + their own type, so they don't clash with this map's. */
    int16_t  add_from;                      /* -1 none */
    uint8_t  adds;
    struct { uint8_t record; int32_t x, y, z; uint16_t facing; } add[ACR_GEN1_CUSTOM_ADDS];
    uint8_t  win;                           /* ACR_GEN1_CUSTOM_WIN_* */
    uint8_t  targets;
    uint8_t  target[ACR_GEN1_CUSTOM_TARGETS];
    uint8_t  enemy_damage, enemy_impact;     /* percent of the disc's (default 100) */
    uint8_t  enemy_reach;                    /* `enemy_reach = 200`: target pick range, percent (100-300) */
    int32_t  fence;                          /* `fence = N`: units stay within N of the middle (0 = none) */
    /* A squad of enemy ACs built from an AI Battle card (Raven Card Builder):
     * `squad_card = [13 bytes]` is the card's build in its record order (core,
     * head, arms, legs, hand, blade, back left, back right, FCS, generator,
     * options low, options high, booster; 0 / 255 = none as the card has
     * them), `squad_paint = [12]` its paint (base, optional, detail, joint
     * RGB, 0..64), and each `squad = ["AC", "PILOT", hand, back_right, x, y,
     * z, facing, "PRESET"]` one AC of it: the card's build with that hand
     * weapon and right back weapon (255 none), at that spot, flown by that
     * AI preset (BALANCED, AGGRESSOR, SNIPER, DUELIST, EVASIVE). No emblem.
     * They are fighters 1..3 and "destroy all" needs them down too. */
    uint8_t  squad_card[13];
    uint8_t  squad_paint[12];
    uint8_t  have_card, have_paint;
    /* `fog = [start, end]`: the mission's own haze (world units from the
     * eye, the stage's sky colour), in place of the stage's; 0 = the
     * stage's. `dust = true`: sand blowing low over the ground. */
    int32_t  fog_start, fog_end;
    uint8_t  dust;
    /* `music = 39`: the disc's XA song (BGM file x 16 + channel, 0..63) played
     * through the mission, from the fight's start (-1 / left out: silent). */
    int16_t  music;
    uint8_t  squad_intro;                    /* `intro = "squad"`: the squad boosts in, then you drop in (mission_intro.h) */
    uint8_t  squad_ap, squad_damage;         /* `squad_ap` / `squad_damage`: percent of the build's AP and attack (default 100) */
    uint8_t  squad;
    acr_gen1_custom_member member[ACR_GEN1_MISSION_SQUAD];
    uint8_t  pages;
    char     page[ACR_GEN1_MISSION_PAGES][ACR_GEN1_MISSION_TEXT];
} acr_gen1_custom;

/* Reads a mission file. 0 with a reason in `err` when it can't be flown. */
int acr_gen1_custom_parse(const char *text, size_t len, acr_gen1_custom *out, char *err, size_t err_size);

/* The spec it plays as: `base` is its layout's spec text (the built-in
 * moa-mNN). 0 with a reason in `err` on failure. */
int acr_gen1_custom_spec(const acr_gen1_custom *c, const char *base, size_t base_len, acr_gen1_mspec *out,
                         char *err, size_t err_size);

/* Its row on the MISSIONS screen (the ARMORED CORE [R] folder). */
void acr_gen1_custom_info(const acr_gen1_custom *c, acr_gen1_mission_info *out);
/* Its squad into a mission row (part of _info): parts by slot, paint, spots. */
void acr_gen1_custom_squad(const acr_gen1_custom *c, acr_gen1_mission_info *out);

/* The built-in mission files: how many, and file i read (0 if it doesn't). */
int acr_gen1_custom_count(void);
int acr_gen1_custom_get(int i, acr_gen1_custom *out);
/* The built-in mission with this id ("C1"), read; 0 none. */
int acr_gen1_custom_find(const char *id, acr_gen1_custom *out);
/* Its spec, from the built-in layout spec; 0 on failure (logged in err). */
int acr_gen1_custom_builtin_spec(const acr_gen1_custom *c, acr_gen1_mspec *out, char *err, size_t err_size);

/* Adds every built-in mission file to the list (after P4). Returns how many. */
int acr_gen1_custom_add_all(acr_gen1_mission_list *list);

#endif
