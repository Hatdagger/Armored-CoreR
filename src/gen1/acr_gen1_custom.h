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
#define ACR_GEN1_CUSTOM_ADDS    46   /* placements 50-95 (was 14, 50-63, before 2026-12-12's 128-wide placement sets) */
#define ACR_GEN1_CUSTOM_ADD_FIRST 50   /* added units are placements 50, 51, ... */
#define ACR_GEN1_CUSTOM_UNIT_TYPE 200   /* `unit` lines: a type no disc kind rule names (our enemy AI plays them) */
#define ACR_GEN1_CUSTOM_ADD_TYPE  100  /* ... of object type 100 + their own map's type */
#define ACR_GEN1_CUSTOM_ADD_TYPE2 120  /* ... or 120 + it, borrowed from add_from2 (`add2`) */
#define ACR_GEN1_CUSTOM_WAVES     4
/* Triggers (2026-12-10, mission builder): `trigger = ["WHEN", a, b, c, d, "DO", ...]`
 * WHEN: "area" (you enter the box x0, z0, x1, z1: a b c d, as start_at's axes,
 * any height), "time" (a seconds after you get the controls), "clear" (no
 * enemy left on the field), "after" (a seconds after trigger number b fired,
 * 1 = the file's first trigger line; only an earlier one), "destroyed"
 * (placements a, b, c, d, those from 4 up, are all down).
 * DO: "spawn" then placements (held back with `later`), "say" then a
 * "text" (a radio line of the mission's own), "win", "fail". Each fires once.
 * Keys and doors (2026-12-10): WHEN "key", k (key line k, from 1, picked
 * up); DO "open" then door game areas (unlocked with the pieces moving with
 * them; locked ones open when run into). `key = [x, y, z]` lines (up to 4)
 * are picked up by flying within ACR_GEN1_CUSTOM_KEY_REACH of them;
 * `lock = [area, ...]` locks doors at the start. */
#define ACR_GEN1_CUSTOM_TRIGGERS  8
#define ACR_GEN1_CUSTOM_SAY       96
/* WHEN "lesson", n (2026-12-17, training): the lesson overlay reached
 * lesson flag n (1..ACR_GEN1_CUSTOM_LESSONS): spec flag "lesson<n>". */
/* WHEN "boss", n (2026-12-17, boss ACs): the mission's boss reached phase
 * n (2 or 3): spec flag "boss<n>", raised by the battle (acr_gen1_battle.c
 * "Boss ACs"). */
enum { ACR_GEN1_TRIG_AREA, ACR_GEN1_TRIG_TIME, ACR_GEN1_TRIG_CLEAR, ACR_GEN1_TRIG_AFTER, ACR_GEN1_TRIG_DESTROYED,
       ACR_GEN1_TRIG_KEY, ACR_GEN1_TRIG_LESSON, ACR_GEN1_TRIG_BOSS, ACR_GEN1_TRIG_CALL };
/* WHEN "call", n (2026-12-17, second boss set): the boss's n-th CALL move
 * (1..3, patterns WARDEN ...): spec flag "call<n>". */
#define ACR_GEN1_CUSTOM_LESSONS 8
enum { ACR_GEN1_TRIG_SPAWN, ACR_GEN1_TRIG_SAY, ACR_GEN1_TRIG_WIN, ACR_GEN1_TRIG_FAIL, ACR_GEN1_TRIG_OPEN };
#define ACR_GEN1_CUSTOM_KEYS      4
#define ACR_GEN1_CUSTOM_LOCKS     16
#define ACR_GEN1_CUSTOM_KEY_REACH 700
/* Lines of their own after the triggers' (missions_own_line): a locked door
 * run into, a key picked up, a door unlocked. */
#define ACR_GEN1_CUSTOM_LINE_LOCKED   (ACR_GEN1_CUSTOM_LINE_BASE + ACR_GEN1_CUSTOM_TRIGGERS)
#define ACR_GEN1_CUSTOM_LINE_KEY      (ACR_GEN1_CUSTOM_LINE_LOCKED + 1)
#define ACR_GEN1_CUSTOM_LINE_UNLOCKED (ACR_GEN1_CUSTOM_LINE_LOCKED + 2)
/* A mission's own radio lines are spec lines from this number (main.c shows
 * them from the mission file: missions_own_line). */
#define ACR_GEN1_CUSTOM_LINE_BASE 1000
#define ACR_GEN1_CUSTOM_ACUS      30   /* `ac_unit` lines (they take places among the adds too; was 10 before 2026-12-12) */
#define ACR_GEN1_CUSTOM_ADD_ACU   3    /* add[].src of an `ac_unit` line; its umap is its acu[] index */
#define ACR_GEN1_CUSTOM_BREAKS    16
#define ACR_GEN1_CUSTOM_TICKS_PER_S 22   /* the mission clock's rate (MoA: 3:00 = 3,960) */

enum { ACR_GEN1_CUSTOM_WIN_ALL, ACR_GEN1_CUSTOM_WIN_TARGETS, ACR_GEN1_CUSTOM_WIN_UPLINK };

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
    char     against[40];      /* `against`: whose interests the job hurts (story only; the war that used it was removed 2026-12-16) */
    int32_t  reward;
    int16_t  map;                           /* mission map 0-19 */
    char     layout[12];                    /* "MOA-08": the spec its units and drop come from; "none" (PP maps): no own units */
    uint8_t  start;                         /* the player's drop: a placement (0 = the disc's) */
    uint32_t time_ticks;                    /* 0 = no clock */
    acr_gen1_pset leave_out;                /* placements (bit n) that are not made */
    acr_gen1_pset wrecked;                  /* placements left standing as smoking wrecks (not made either) */
    /* Units borrowed from another mission map (`add_from`), each one of its
     * placements put at a spot of ours (`add = [placement, x, y, z, facing]`,
     * as objects.toml writes positions). They join as placements 50, 51 ...
     * of type 100 + their own type, so they don't clash with this map's. */
    int16_t  add_from;                      /* -1 none */
    uint8_t  adds;
    struct { uint8_t record, src; int32_t x, y, z; uint16_t facing; int32_t ap; uint8_t umap, utype; } add[ACR_GEN1_CUSTOM_ADDS];   /* ap: 6th number, 0 = its own */
    /* `unit = ["50:3", x, y, z, facing, ap]` lines (src 2; 2026-12-09): a
     * unit of the roster (acr_gen1_roster.h) by the map and object type its
     * disc places it with, any disc's (Master of Arena 0-19, Phantasma 50-66,
     * Armored Core 101-160): its model, AP and attack are its first
     * placement of that type there. They share the ACR_GEN1_CUSTOM_ADDS places with `add`
     * and play our own enemy AI (they have no disc kind here). */
    /* A second map to borrow from (`add_from2`, `add2 = [...]` lines, src 1):
     * its units join as type 120 + their type. The ACR_GEN1_CUSTOM_ADDS places are shared. */
    int16_t  add_from2;                     /* -1 none */
    /* 2026-12-09 (owner's play-test asks; docs/missions/CUSTOM.md):
     * - `allies = [n...]`: placements on your side (team 0): they fight the
     *   enemies, the enemies go for them too, and "destroy all" doesn't wait
     *   for them;
     * - `defend = [n...]`: placements you must keep: the mission fails when
     *   any one of them is destroyed (give them as allies too);
     * - `later = [n...]` / `wave = [n...]`: held back until spawned; each
     *   `wave` line comes in order once no enemy is left on the field;
     * - `break_sections = [s...]`: breakable map sections broken at the
     *   start (map 4's crater, which the disc breaks after its film);
     * - `kill_pay = N`: N credits for every enemy you down yourself (your
     *   allies' kills pay nothing), paid as the report's special addition;
     * - `intro = "drop"`: you are dropped in from the sky onto your start. */
    acr_gen1_pset allies, defend, later;
    uint8_t  waves;
    acr_gen1_pset wave[ACR_GEN1_CUSTOM_WAVES];
    uint8_t  break_secs, keep_secs;
    int16_t  break_sec[ACR_GEN1_CUSTOM_BREAKS];
    int16_t  keep_sec[ACR_GEN1_CUSTOM_BREAKS];   /* `keep_sections`: breakables that never break */
    int32_t  kill_pay;
    int16_t  par_s;                                /* `par`: grading's par time, seconds (0: from the enemies) */
    uint8_t  hiddens;                              /* `hidden`: hidden bonus objectives (docs/missions/GRADES.md) */
    struct acr_gen1_hidden hidden[3];
    uint8_t  trigs;
    struct { uint8_t when, act, n; int32_t v[4]; int16_t list[12]; char say[ACR_GEN1_CUSTOM_SAY]; } trig[ACR_GEN1_CUSTOM_TRIGGERS];
    uint8_t  keys, locks;
    int32_t  key[ACR_GEN1_CUSTOM_KEYS][3];   /* game axes, as start_at */
    int16_t  lock[ACR_GEN1_CUSTOM_LOCKS];    /* door game areas locked at the start */
    uint8_t  drop_intro;
    uint8_t  battle_intro;                   /* `intro = "battle"` / "recon" / "insert" / "rival" / "none": ACR_GEN1_INTRO_* (mission_intro.h); 0 = not given */
    /* `start_at = [x, y, z, facing]`: your start (as ACR_PLAYER_AT takes it:
     * game x, y down, z), in place of the layout's. */
    uint8_t  start_on;
    int32_t  start_at[4];
    /* `side_b_at = [x, y, z, facing]` (2026-12-13, versus missions): the
     * second side's player start, as start_at. A mission with it can be
     * flown as a VERSUS MISSION in a big match: the players on team 1 start
     * here and win when team 0's mission fails. */
    uint8_t  side_b_on;
    int32_t  side_b_at[4];
    /* `capture = [x, z, radius]` (game axes, as start_at): the win also
     * needs the player within radius of (x, z) (2026-12-10, C20 Crash Site:
     * clear the guards, then reach the downed ship). */
    uint8_t  capture_on;
    int32_t  capture[3];
    /* `uplink = [x, z, radius, seconds]` (2026-12-13, Uplink Hack team
     * missions): a hacker at a tower; the hack runs while you (or a co-op
     * partner) hold the ground within radius of (x, z), game axes as
     * start_at, and no enemy is inside; `seconds` of holding complete it.
     * `win = "uplink"` wins on that (acr_gen1_mspec.h uplink). */
    uint8_t  uplink_on;
    int32_t  uplink[4];
    /* `needs = ["C36", ...]` (2026-12-13): the mission is locked (SIGNAL
     * LOST in the list) until every one of those is cleared on this save:
     * the Uplink Hack missions locate the resource centres the raids hit. */
    uint8_t  needs;
    char     need[ACR_GEN1_MISSION_NEEDS][ACR_GEN1_MISSION_ID];
    /* `step = N` (2026-12-13): the mission's place in its client's
     * progression (acr_gen1_missions_progress); 0 = by reward. */
    int16_t  step;
    /* `perimeter = [x0, z0, x1, z1, top, bottom]` (2026-12-10, mission
     * builder): the play area, engine x, z and y down; the out-of-area rule
     * holds only between top and bottom (a lower level can be left free).
     * Up to ACR_GEN1_MISSION_PERIMS lines, in place of the map's own boxes. */
    uint8_t  perims;
    int32_t  perim[ACR_GEN1_MISSION_PERIMS][6];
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
    /* `ally_paint = [12]` (2026-12-12, big battles): the paint of the
     * `ac_unit` lines listed in `allies`, so your side doesn't wear the
     * enemies' colours (squad_paint stays the enemies'). */
    uint8_t  ally_paint[12];
    uint8_t  have_ally_paint;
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
    /* AC units (2026-12-10): `ac_unit = ["AC", "PILOT", hand, back_right, x,
     * y, z, facing, "TACTIC", group]` is one AC of the squad card's build
     * (squad_card / squad_paint, as `squad`), with that hand and right back
     * weapon, played as a unit (acr_gen1_battle.c "AC units"): many can
     * fight at once, alone or in co-op. TACTIC is BALANCED, RUSH, SNIPER,
     * FLANK or COVER; members of one group (1-9; 0 = none) fight together.
     * Each is placement 50 + its place among the `add` / `unit` /
     * `ac_unit` lines, so allies / later / wave / targets can name it.
     * squad_ap / squad_damage tone them down as the squad. */
    uint8_t  acus;
    struct { char ac[20], pilot[20]; uint8_t hand, back_r, tactic, group; } acu[ACR_GEN1_CUSTOM_ACUS];
    /* A boss AC (2026-12-17, docs/missions/CUSTOM.md "Boss ACs"): `boss =
     * ["AC", "PILOT", hand, back_right, x, y, z, facing, "PATTERN"]` is an
     * `ac_unit` (it takes its place among them, group 0) flown by a boss
     * pattern (STORM, PHANTOM, BASTION; acr_gen1_battle.c "Boss ACs"):
     * three phases, special moves with a tell, a bar of its own on the HUD.
     * boss = 1 + its acu[] index (0: none). `boss_card` / `boss_paint`
     * (as squad_card / squad_paint) give it a build and colours apart from
     * the mission's other AC units (default: theirs); `boss_ap` /
     * `boss_damage` percent of its build's AP / attack (default 300 / 60);
     * `boss_lines = ["opening", "phase 2", "phase 3", "down"]` its pilot's
     * radio lines; `boss_music = N` the XA song it switches to in phase 3
     * (-1 / left out: the mission's song plays on). */
    uint8_t  boss, boss_pattern;
    uint8_t  boss_card[13], boss_paint[12];
    uint8_t  have_boss_card, have_boss_paint;
    uint16_t boss_ap, boss_damage;
    int16_t  boss_music;
    uint8_t  boss_lines;
    char     boss_line[4][ACR_GEN1_CUSTOM_SAY];
    /* `ai = "disc"`: the units play their disc's own kinds (as before
     * 2026-12-09), not our enemy AI; `unit` lines then stand still. */
    uint8_t  disc_ai;
    uint8_t  classic_ai;      /* `ai = "classic"`: our enemy AI without the 2026-12-17 unit tactics */
    /* `training = true` (2026-12-17, docs/TRAINING.md): the new-player
     * training mission. Not listed in MISSIONS (MISSION > TRAINING on the
     * hub flies it), no report or pay, and the platform's lesson overlay
     * (tutorial.h) runs over it, raising flags "lesson1".. that `lesson`
     * triggers wait on. */
    uint8_t  training;
    uint8_t  pages;
    char     page[ACR_GEN1_MISSION_PAGES][ACR_GEN1_MISSION_TEXT];
} acr_gen1_custom;

/* Reads a mission file. 0 with a reason in `err` when it can't be flown. */
int acr_gen1_custom_parse(const char *text, size_t len, acr_gen1_custom *out, char *err, size_t err_size);

/* The spec it plays as: `base` is its layout's spec text (the built-in
 * moa-mNN). 0 with a reason in `err` on failure. */
int acr_gen1_custom_spec(const acr_gen1_custom *c, const char *base, size_t base_len, acr_gen1_mspec *out,
                         char *err, size_t err_size);

/* The camera intro it opens with (ACR_GEN1_INTRO_*, 0 none): the file's
 * `intro`, else one picked from what it has (2026-12-14): a look at the
 * enemy AC (enemy `ac_unit` lines), the two forces (allies), else recon and
 * insertion by turns (odd ids insert). Drop and squad missions keep theirs. */
int acr_gen1_custom_intro(const acr_gen1_custom *c);

/* Its row on the MISSIONS screen (the ARMORED CORE [R] folder). */
void acr_gen1_custom_info(const acr_gen1_custom *c, acr_gen1_mission_info *out);
/* Its squad into a mission row (part of _info): parts by slot, paint, spots. */
void acr_gen1_custom_squad(const acr_gen1_custom *c, acr_gen1_mission_info *out);
/* Its `ac_unit` line a's build (the squad card with its hand and right back weapon), by slot. */
void acr_gen1_custom_acu_parts(const acr_gen1_custom *c, int a, uint8_t parts[ACR_GEN1_SLOT_COUNT]);

/* The built-in mission files: how many, and file i read (0 if it doesn't). */
int acr_gen1_custom_count(void);
int acr_gen1_custom_get(int i, acr_gen1_custom *out);
/* The mission with this id ("C1", or a player mission's "U-..."), read; 0 none. */
int acr_gen1_custom_find(const char *id, acr_gen1_custom *out);
/* Its spec, from the built-in layout spec; 0 on failure (logged in err). */
int acr_gen1_custom_builtin_spec(const acr_gen1_custom *c, acr_gen1_mspec *out, char *err, size_t err_size);

/* Adds every built-in mission file to the list (after P4), then the
 * player's own (below). Returns how many. */
int acr_gen1_custom_add_all(acr_gen1_mission_list *list);

/* Player missions (2026-12-10, mission builder stage 1): mission files the
 * player keeps in the game's MY MISSIONS folder (missions.c reads them),
 * in the same format as the built-in ones (docs/missions/CUSTOM.md). Their
 * own `id` is replaced by "U-" and 8 hex digits of the file's name, so two
 * players' files never clash with ours or each other's; `id` may be left
 * out. They are listed in the MY MISSIONS folder (info.user). */
#define ACR_GEN1_CUSTOM_USER_MAX 96
/* Forgets every player mission. */
void acr_gen1_custom_user_clear(void);
/* Adds one: `file_name` (no folder) and its text. 1 if it reads as a
 * mission; 0 with the reason in `err` (it is not added). */
int acr_gen1_custom_user_add(const char *file_name, const char *text, size_t len, char *err, size_t err_size);
int acr_gen1_custom_user_count(void);
/* The id a player mission file of this name gets ("U-1a2b3c4d"). */
void acr_gen1_custom_user_id(const char *file_name, char out[ACR_GEN1_MISSION_ID]);

/* Sharing a player mission by code (mission builder stage 4,
 * docs/missions/SHARING.md). What the relay keeps (POST /v1/missions):
 *   ACRMISSION 1
 *   player = "<16 hex>"      the sharer's own id (the relay keeps only a hash)
 *   file = "<8 hex>"         a hash of the file's name: the same file shared
 *   %%                       again keeps its code
 *   <the mission file as it is>
 * The file carries names, positions and map recipes only, never disc data.
 * Writes that into out (a NUL-terminated text); its length, 0 if it doesn't
 * fit or the player id isn't 16 hex digits. */
#define ACR_GEN1_CUSTOM_SHARE_MAX 32768   /* the relay's limit (relay/worker.js MAX_MISSION) */
size_t acr_gen1_custom_share_write(const char *player, const char *file_name, const char *text, size_t len,
                                   char *out, size_t cap);
/* The same with `listed = 1` in the header when listed: PUBLISH, the mission
 * is also listed in the game's MISSION HUB for anyone to browse, rate and
 * download (2026-12-17). */
size_t acr_gen1_custom_share_write_listed(const char *player, const char *file_name, const char *text, size_t len,
                                          int listed, char *out, size_t cap);
/* The mission file in a shared mission as the relay sends it back (the
 * header checked and skipped), NULL if it isn't one; *len its length. */
const char *acr_gen1_custom_share_file(const char *body, size_t body_len, size_t *len);
/* 1 if `text` reads as a mission file the MY MISSIONS folder would take
 * (an id is added for the check, as acr_gen1_custom_user_add does); 0 with
 * the reason in err. */
int acr_gen1_custom_user_check(const char *text, size_t len, char *err, size_t err_size);

/* The MISSION HUB's list as the relay sends it (GET /v1/missions, relay/worker.js):
 * "#total N", "#page N", then a tab-separated line a mission. */
#define ACR_GEN1_HUB_PAGE 20   /* the relay's HUB_PAGE */
typedef struct acr_gen1_hub_entry {
    char code[10];          /* K7QX-M2PD */
    char name[41], requester[25], win[25];
    char summary[201];      /* its first briefing page, on one line */
    int map, own;           /* own: its own map (kit_ lines), built from the player's import */
    int stars10, votes;     /* average stars x 10 (0 = no votes), how many */
    int downloads, days, units;
} acr_gen1_hub_entry;
typedef struct acr_gen1_hub_page {
    int total, page, count;
    acr_gen1_hub_entry e[ACR_GEN1_HUB_PAGE];
} acr_gen1_hub_page;
/* 1 if body reads as a hub page (rows that don't read are skipped). */
int acr_gen1_hub_parse(const char *body, acr_gen1_hub_page *out);

#endif
