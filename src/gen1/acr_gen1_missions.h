/* Gen 1 missions as the MISSIONS screens see them: the mission list (Master
 * of Arena's from acr-import's missions.toml, and Armored-CoreR's own), the
 * sortie check, the income and expense report after a sortie, and the
 * record of missions played, kept in the garage's save file.
 *
 * The rules are Master of Arena's, read from the disc (AC1Recomp
 * docs/mapping/missions.md and menus-screens.md; the report from the
 * missions engine, FDAT 207 0x800918E8, read 2026-11-25):
 *
 * - Sortie (menu 0x800967C4): three checks in this order, each with its
 *   own message: 0x80096288 "Your equipment is incomplete." (head, core,
 *   arms, legs, generator or FCS missing, or no booster on legs that
 *   aren't caterpillars), 0x8009632C "You exceed the weight limit." (the
 *   arms and what they hold over the core's arm limit, or the weight over
 *   the legs' limit), 0x800965B8 "You don't have enough energy.". Option
 *   slots are not checked.
 * - At launch (0x800976E0) the menu adds up the price of every fitted part
 *   but the options (0x8003EC48): the repair bill is figured from it.
 * - The report (0x800918E8), on the picture RTIM 63 or 64 after a success
 *   and 65 after a failure:
 *     Income   Reward             the reward, success only
 *              Special addition   mission tallies (success only)
 *     Expense  Ammunition         - sum over solid weapons (damage flag
 *                                   0x10) of rounds used x ammo price
 *              A.C. repair        - (AP max - AP left) x (AC price / 100) / 8000
 *              Special deduction  mission tallies
 *     Balance                     the sum of the five
 *     Total credits               credits + balance, kept within
 *                                 -999,999 .. 9,999,999
 *   Every division rounds down. The two "special" rows come from a
 *   mission's own code (hook +0x0C) and its breakable structures (the
 *   tallies at 0x801F8E94 / +4); missions without them pay 0.
 * - Record (0x80097660 and 0x80093CD8): sorties, successes and failures,
 *   each capped at 999, and per mission completed / failed.
 *
 * No operating-system calls: the platform reads the import's file and
 * keeps the save. */
#ifndef ACR_GEN1_MISSIONS_H
#define ACR_GEN1_MISSIONS_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_garage.h"
#include "acr_gen1_moa_flow.h"
#include "acr_gen1_story.h"

struct acr_gen1_fighter;

#define ACR_GEN1_MISSIONS_MAX   224  /* P4, our own (data/missions/acr), the player's (MY MISSIONS, up to 96), MoA's 20, Project Phantasma's 17 */
#define ACR_GEN1_MISSION_PAGES  8
#define ACR_GEN1_MISSION_TEXT   400   /* bytes per page (the disc's longest is under 200) */
#define ACR_GEN1_MISSION_ID     12
#define ACR_GEN1_MISSION_NEEDS  4     /* a mission file's `needs`: missions cleared first */
#define ACR_GEN1_MISSION_PERIMS 5     /* a mission file's `perimeter` boxes (3 out-of-area boxes each) */
#define ACR_GEN1_MISSION_SQUAD  3     /* enemy ACs of a mission file's squad (fighters 1..3) */

/* Our mission files' camera intros (mission_intro.h; `intro = "..."`). */
enum { ACR_GEN1_INTRO_BATTLE = 1, ACR_GEN1_INTRO_RECON, ACR_GEN1_INTRO_INSERT, ACR_GEN1_INTRO_RIVAL,
       ACR_GEN1_INTRO_NONE = 255 };

typedef struct acr_gen1_mission_info {
    char     id[ACR_GEN1_MISSION_ID];   /* "MOA-00".."MOA-19", "PP-00".."PP-16", or Armored-CoreR's own ("P4") */
    char     name[40];
    char     sender[40], requester[40]; /* "" = none on the briefing */
    char     against[40];               /* our mission files' `against`: whose interests the job hurts (story
                                         * only since factions were removed, 2026-12-16) */
    int32_t  reward;
    int16_t  map;                       /* mission map 0-19 (MoA), 50-66 (Project Phantasma) */
    uint8_t  own;                       /* Armored-CoreR's own mission (not from the disc) */
    uint8_t  custom;                    /* one of our mission files (acr_gen1_custom.h): flown like a disc
                                         * mission on its map, by its own spec */
    uint8_t  user;                      /* a player mission file (MY MISSIONS folder; acr_gen1_custom.h) */
    uint8_t  playable;                  /* the engine can run it today */
    int32_t  time_ms;                   /* own missions: the time limit; 0 none */
    uint8_t  pages, pictures;
    int8_t   offered[2];                /* MoA: the chapter window (first, last; -1 never), from the import */
    /* The opponent AC (own missions with one): parts by acr_gen1_slot
     * (ACR_GEN1_NO_PART none), option bits, 4 colours (0..63), names. */
    uint8_t  foe_set;
    uint8_t  foe_parts[ACR_GEN1_SLOT_COUNT];
    uint16_t foe_options;
    uint8_t  foe_colours[4][3];
    char     foe_pilot[20], foe_ac[20];
    /* Our mission files' squad (acr_gen1_custom.h `squad`): up to three enemy
     * ACs flown as fighters 1..3 by their own AI presets (ACR_GEN1_AI_*), at
     * their own spots (x, y, z as objects.toml writes them, facing), one
     * paint and option set for all; 0 = none. */
    uint8_t  squad;
    uint8_t  squad_parts[ACR_GEN1_MISSION_SQUAD][ACR_GEN1_SLOT_COUNT];
    uint16_t squad_options;
    int32_t  fog_start, fog_end;              /* our mission files' own haze (0: the stage's) */
    uint8_t  dust;                            /* our mission files: sand blowing over the ground */
    int16_t  music;                           /* our mission files: the XA song through the fight, -1 none */
    uint8_t  squad_intro;                     /* the squad intro before control (mission_intro.h) */
    uint8_t  drop_intro;                      /* our mission files' `intro = "drop"`: dropped in from the sky (mission_intro.h) */
    uint8_t  battle_intro;                    /* our mission files' camera intro: ACR_GEN1_INTRO_* (mission_intro.h), 0 none */
    int32_t  kill_pay;                        /* our mission files: credits per enemy you down (the report's special addition) */
    /* Mission grades (2026-12-17, docs/missions/GRADES.md): the file's `par`
     * time in seconds (0: figured from the enemy count) and its hidden bonus
     * objectives (`hidden`; none in the file: two picked from its id). */
    int16_t  par_s;
    uint8_t  hiddens;
    struct acr_gen1_hidden { uint8_t kind; int32_t value; } hidden[3];
    /* Our mission files' `needs` (acr_gen1_custom.h): missions that must be
     * cleared on this save before this one opens (acr_gen1_mission_locked). */
    uint8_t  needs;
    char     need[ACR_GEN1_MISSION_NEEDS][ACR_GEN1_MISSION_ID];
    int16_t  step;                            /* our mission files' `step`: place in its client's progression, 0 = by reward */
    uint8_t  uplink;                          /* our mission files' `uplink`: an Uplink Hack mission */
    uint8_t  training;                        /* our mission files' `training`: the new-player training (not listed, no pay) */
    uint8_t  perims;                          /* our mission files' `perimeter` lines (acr_gen1_custom.h) */
    int32_t  perim[ACR_GEN1_MISSION_PERIMS][6];
    uint8_t  start_on;                        /* our mission files' `start_at`: the player starts at start_at (game x, y down, z, facing) */
    int32_t  start_at[4];
    uint8_t  side_b_on;                       /* `side_b_at`: a versus mission's team 1 player start (as start_at) */
    int32_t  side_b_at[4];
    uint8_t  squad_ap_pct, squad_damage_pct;   /* their AP and weapons' attack, percent of the build's (100 = as built) */
    uint8_t  squad_colours[4][3];
    uint8_t  squad_ai[ACR_GEN1_MISSION_SQUAD];
    int32_t  squad_at[ACR_GEN1_MISSION_SQUAD][4];
    char     squad_pilot[ACR_GEN1_MISSION_SQUAD][20], squad_ac[ACR_GEN1_MISSION_SQUAD][20];
    /* Variants (Armored-CoreR's own missions; docs/MISSIONS.md "Three
     * variants per mission"): how many it has (0 = just the one), and for
     * an info made by acr_gen1_mission_variant the variant it is (1..3),
     * the one its briefing describes (variant 3 is never briefed: it shows
     * variant 1's), the script rule (ACR_GEN1_OWN_*), the special addition
     * paid when the rule's BONUS is earned, the time added when a late
     * arrival comes in, and the late arrival's AC (an arena AC name). */
    uint8_t  variants, variant, briefed;
    uint8_t  rule;
    int32_t  bonus;
    int32_t  extra_ms;
    char     late_ac[20];
    /* Text pages with the disc's markup: "@1".."@0" highlight, "%n" picture n. */
    char     page[ACR_GEN1_MISSION_PAGES][ACR_GEN1_MISSION_TEXT];
} acr_gen1_mission_info;

typedef struct acr_gen1_mission_list {
    acr_gen1_mission_info m[ACR_GEN1_MISSIONS_MAX];
    int count;
} acr_gen1_mission_list;

/* The list as the MISSIONS screen shows it: Armored-CoreR's own playable
 * missions first, then Master of Arena's from the import's missions.toml
 * (`toml` may be NULL: none imported). Returns how many MoA missions were
 * read. */
int acr_gen1_missions_build(acr_gen1_mission_list *list, const char *toml);
/* Adds another imported list (Project Phantasma's missions-pp.toml: ids
 * "PP-NN", maps 50-66) after what is there. Returns how many were read. */
int acr_gen1_missions_append(acr_gen1_mission_list *list, const char *toml);

/* ---- variants ----
 * The roll when a mission is taken: 1 Standard (40 %), 2 Alternate layout
 * (40 %), 3 Altered circumstances (20 %). `r` is any random number; r % 100
 * is used. */
int acr_gen1_mission_roll(uint32_t r);
const char *acr_gen1_mission_variant_name(int v);   /* "STANDARD", ... */
/* Mission `m` as variant `v` is briefed and flown (variant 1, or a mission
 * without variants: a copy of m). */
void acr_gen1_mission_variant(const acr_gen1_mission_info *m, int v, acr_gen1_mission_info *out);

/* P4's Alternate layout on map 11 (engine x, y down, z; facing 4096 a
 * turn): the player's and the examiner's starts and the two drones. The
 * drones are Master of Arena's small drone (unit U10) as map 13 has it
 * (records 11-14: AP 950, attack 50). Altered circumstances: where the
 * challenger drops in (it falls from DROP_HEIGHT above). */
typedef struct acr_gen1_mission_spot { int32_t x, y, z; uint16_t facing; } acr_gen1_mission_spot;
extern const acr_gen1_mission_spot acr_gen1_p4_alt_start[2];
extern const acr_gen1_mission_spot acr_gen1_p4_alt_drone[2];
#define ACR_GEN1_P4_DRONE_MAP    13
#define ACR_GEN1_P4_DRONE_RECORD 11
extern const acr_gen1_mission_spot acr_gen1_p4_challenger_drop;
#define ACR_GEN1_P4_DROP_HEIGHT  2500

/* ---- sortie check ---- */
typedef enum acr_gen1_sortie {
    ACR_GEN1_SORTIE_OK,
    ACR_GEN1_SORTIE_INCOMPLETE,
    ACR_GEN1_SORTIE_WEIGHT,
    ACR_GEN1_SORTIE_ENERGY
} acr_gen1_sortie;
/* From an ACR_GEN1_FAIL_* mask (acr_gen1_garage_check), in the game's order. */
acr_gen1_sortie acr_gen1_sortie_from_fail(unsigned fail);
const char *acr_gen1_sortie_message(acr_gen1_sortie s);   /* the game's words; NULL for OK */

/* ---- report ---- */
/* The price of every fitted part but the options (0x8003EC48). */
int32_t acr_gen1_mission_ac_price(const acr_gen1_hangar *h, const acr_gen1_catalog *c);
/* Ammunition used by a fighter: rounds fired x ammo price, solid weapons only. */
int32_t acr_gen1_mission_ammo_cost(const struct acr_gen1_fighter *f);
/* The repair bill: (AP max - AP left) x (price / 100) / 8000. */
int32_t acr_gen1_mission_repair_cost(int32_t ap_max, int32_t ap_left, int32_t ac_price);

typedef struct acr_gen1_mission_report {
    int32_t reward, addition, ammo, repair, deduction;  /* ammo, repair, deduction <= 0 */
    int32_t balance, credits;                           /* credits: the total after */
    uint8_t success;
} acr_gen1_mission_report;

#define ACR_GEN1_CREDITS_TOP    9999999
#define ACR_GEN1_CREDITS_BOTTOM (-999999)

/* Fills the report and pays it into the garage. Costs are passed as
 * positive amounts; `addition` / `deduction` are the mission's specials
 * (deduction positive too). */
void acr_gen1_mission_settle(acr_gen1_hangar *h, acr_gen1_mission_report *r, int success, int32_t reward,
                             int32_t addition, int32_t ammo_cost, int32_t repair_cost, int32_t deduction);

/* ---- record of missions played ---- */
#define ACR_GEN1_MISSION_RECORD_MAX 224
#define ACR_GEN1_MISSION_COUNT_CAP  999
enum { ACR_GEN1_MISSION_DONE_BIT = 2, ACR_GEN1_MISSION_FAILED_BIT = 4 };   /* the game's T+20 bits */
/* ACR's own bit: a Master of Arena mission won before its story was in the
 * game (acr_gen1_moa_adopt). Kept in the save as moa_before; the story and
 * the list's STATUS don't count it. */
enum { ACR_GEN1_MISSION_BEFORE_BIT = 0x10 };

typedef struct acr_gen1_mission_record {
    uint16_t sorties, successes, failures;
    uint8_t  n;
    char     id[ACR_GEN1_MISSION_RECORD_MAX][ACR_GEN1_MISSION_ID];
    uint8_t  flags[ACR_GEN1_MISSION_RECORD_MAX];   /* ACR_GEN1_MISSION_*_BIT */
    acr_gen1_moa_story moa;                         /* Master of Arena's chapter, points, mail, end */
    acr_gen1_story_progress story;                  /* the Calder City story (acr_gen1_story.h) */
    uint8_t  before_story;                          /* read from a save with no story in it (not saved): acr_gen1_moa_adopt */
    uint8_t  grade[ACR_GEN1_MISSION_RECORD_MAX];    /* best grade (ACR_GEN1_GRADE_*; 0 none yet), save key `grades` */
    uint8_t  found[ACR_GEN1_MISSION_RECORD_MAX];    /* hidden bonus objectives ever met: bit k = hidden[k] */
} acr_gen1_mission_record;

/* A sortie of mission `id` ended. */
void acr_gen1_mission_book(acr_gen1_mission_record *rec, const char *id, int success);
/* The mission's flags (0 = never played). */
unsigned acr_gen1_mission_flags(const acr_gen1_mission_record *rec, const char *id);
/* Our mission files' `needs`: 1 while a mission it needs isn't cleared on
 * this record (the list shows it as SIGNAL LOST); `first` gets the first
 * such id (may be NULL). */
int acr_gen1_mission_locked(const acr_gen1_mission_record *rec, const acr_gen1_mission_info *m, const char **first);

/* Progression (owner, 2026-12-13: "Sort missions so there's some
 * progression. Only show a few at a time from each client"). `rows` are
 * indices into `l` (one folder's missions); each client's (by requester)
 * are put in order of `step`, then reward, then id, and only the first
 * `open_max` it hasn't cleared on this save are kept. Cleared ones stay
 * (to fly again), after that client's open ones; locked ones (`needs`)
 * stay as SIGNAL LOST teasers and take no open place; open ones this
 * import can't fly (its disc's maps missing) are left out. Clients keep the
 * order they first appear in. Returns the new count. */
#define ACR_GEN1_MISSIONS_OPEN_PER_CLIENT 3
int acr_gen1_missions_progress(const acr_gen1_mission_list *l, const acr_gen1_mission_record *rec,
                               int *rows, int n, int open_max);

/* ---- Master of Arena's story (acr_gen1_moa_flow.h) ---- */
/* The chapter windows from the MoA rows of the list ("MOA-NN"). */
void acr_gen1_moa_windows(const acr_gen1_mission_list *list, acr_gen1_moa_tables *t);
/* A save from before Master of Arena's story (rec->before_story, set by
 * acr_gen1_mission_record_read when the save has a [missions] section but
 * no moa_chapter). Its Master of Arena results were made on the old open
 * list, in any order, so they are no point in the story: with Eliminate
 * Fugitive already won, chapter 0 would offer nothing and nothing could
 * move it on.
 * - `game_cleared` (the arena's moa_cleared: the game was finished): the
 *   story is finished too, so every mission stays listed, as it was.
 * - Otherwise the story starts at its beginning: each MOA-NN's completed
 *   mark moves to ACR_GEN1_MISSION_BEFORE_BIT and its failed mark goes, so
 *   the story offers them again as it reaches them. The totals (sorties,
 *   success, failure) and every other game's missions are untouched.
 * Returns 1 when the record changed. Safe to call on any record. */
int acr_gen1_moa_adopt(acr_gen1_mission_record *rec, int game_cleared);
/* Per mission completed / failed, from the record. */
void acr_gen1_moa_marks_of(const acr_gen1_mission_record *rec, acr_gen1_moa_marks m);

#define ACR_GEN1_MOA_MAIL_TEXT 1200
typedef struct acr_gen1_moa_mail {
    uint8_t set, pictures;
    char sender[40], subject[40];
    char body[ACR_GEN1_MOA_MAIL_TEXT];   /* the disc's markup kept: "@1".."@0", "%n" */
} acr_gen1_moa_mail;
/* Reads the import's mail-moa.toml into the triggers of `t` and the texts.
 * Unused slots get kind 255. Returns how many mails were read. */
int acr_gen1_moa_mail_read(const char *toml, acr_gen1_moa_tables *t, acr_gen1_moa_mail mail[ACR_GEN1_MOA_MAILS]);

/* ---- mission grades and hidden bonus objectives (2026-12-17) ----
 * Our own mission files only (not the disc's, not the training). A cleared
 * sortie is scored 0-100 and graded S, A, B, C or D (a failure has no
 * grade):
 *   AP left            35 x AP left / AP max
 *   time               25 within par, falling to 0 at 3 x par
 *   enemies downed     15 x downed / enemies (15 when there are none)
 *   ammunition         10 when the ammo bill is 0, 0 at half the reward
 *   hidden objectives  15 x met / hidden
 * S 88+, A 74+, B 58+, C 40+, D below. Pay on top of the reward (the
 * report's special addition): S +30%, A +15%, B +5% of the reward, and
 * +5% (at least 500 C) for every hidden objective met. The best grade and
 * the objectives ever met are kept per mission in the save. */
enum { ACR_GEN1_GRADE_NONE, ACR_GEN1_GRADE_D, ACR_GEN1_GRADE_C, ACR_GEN1_GRADE_B, ACR_GEN1_GRADE_A, ACR_GEN1_GRADE_S };
/* Hidden objective kinds (mission file `hidden = ["ap 80", "time 150", ...]`). */
enum { ACR_GEN1_HID_AP = 1,      /* "ap N": clear with N% AP or more */
       ACR_GEN1_HID_TIME,        /* "time N": clear within N seconds (0: within par) */
       ACR_GEN1_HID_SWEEP,       /* "sweep": down every enemy */
       ACR_GEN1_HID_AMMO,        /* "ammo N": ammo bill of N C or less (0: a tenth of the reward) */
       ACR_GEN1_HID_KILLS,       /* "kills N": down N enemies yourself */
       ACR_GEN1_HID_FLAWLESS,    /* "flawless": clear without losing any AP */
       ACR_GEN1_HID_KINDS };
typedef struct acr_gen1_hidden acr_gen1_hidden;
typedef struct acr_gen1_grade_in {
    int success;
    int32_t ap_left, ap_max;
    int32_t secs;              /* how long the sortie took */
    int32_t enemies, downed;   /* enemy units and ACs that showed up / were downed (by anyone) */
    int32_t kills;             /* downed by the player's side */
    int32_t ammo, reward;      /* the ammo bill, the mission's reward */
} acr_gen1_grade_in;
typedef struct acr_gen1_grade_out {
    uint8_t grade;             /* ACR_GEN1_GRADE_* */
    int16_t score;             /* 0..100 */
    int16_t part[5];           /* AP, time, enemies, ammo, hidden: the points of each */
    int32_t par;               /* the par time used, seconds */
    uint8_t met;               /* bit k: hidden[k] met */
    uint8_t met_count;
    int32_t pay_grade, pay_hidden;   /* the extra pay */
} acr_gen1_grade_out;
/* A string "ap 80" / "sweep" ... into h; 0 when it isn't one. */
int acr_gen1_hidden_parse(const char *s, acr_gen1_hidden *h);
/* The two hidden objectives for a mission file with none of its own (by its id). */
int acr_gen1_hidden_default(const char *id, acr_gen1_hidden h[3]);
/* The par time: the file's (seconds, > 0), else 60 + 12 per enemy, kept
 * within 90 .. 420 and under the mission's time limit (ms, 0 none). */
int32_t acr_gen1_grade_par(int par_s, int enemies, int32_t time_limit_ms);
/* Its name ("IRON HIDE") and what it asks, for the screens ("CLEAR WITH 80% AP OR MORE"). */
const char *acr_gen1_hidden_name(const acr_gen1_hidden *h);
void acr_gen1_hidden_text(const acr_gen1_hidden *h, int32_t par, int32_t reward, char *out, size_t cap);
/* Grades a sortie of mission m. */
void acr_gen1_mission_grade(const acr_gen1_mission_info *m, const acr_gen1_grade_in *in, acr_gen1_grade_out *out);
/* "S".."D", "-" none. */
const char *acr_gen1_grade_letter(int grade);
/* Books a graded sortie: keeps the best grade and adds the objectives met.
 * Returns 1 when the grade is a new best. */
int acr_gen1_mission_grade_book(acr_gen1_mission_record *rec, const char *id, int grade, unsigned met);
/* The best grade on this record (0 none) and the objectives ever met. */
int acr_gen1_mission_best(const acr_gen1_mission_record *rec, const char *id, unsigned *found);

/* The save file's [missions] section (appended to acr_gen1_save_write's
 * text; acr_gen1_save_read skips it). Returns the length it needs. */
size_t acr_gen1_mission_record_write(const acr_gen1_mission_record *rec, char *buf, size_t size);
/* Reads the [missions] section of a save; no section = an empty record. */
void acr_gen1_mission_record_read(acr_gen1_mission_record *rec, const char *save_text);

#endif
