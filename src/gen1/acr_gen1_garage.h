/* Gen 1 garage and shop: what a player owns, what their AC is built from,
 * buying and selling, fitting parts under the game's rules, and a readable
 * save file. No operating-system calls: the platform reads and writes the
 * file and fills the catalogue from acr-import's part files.
 *
 * Economy as in the PS1 games: parts sell back for what they cost, and
 * while the balance is below zero nothing can be bought or sold. A new game
 * starts with the starting AC's parts and a starting balance. Parts sold to
 * the shop stay in its stock and can be bought back, even parts it does not
 * otherwise sell (the test builds start the player with every part and an
 * empty shop this way). */
#ifndef ACR_GEN1_GARAGE_H
#define ACR_GEN1_GARAGE_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_fit.h"
#include "acr_gen1_perf.h"

#define ACR_GEN1_PART_MAX   64    /* part numbers per category */
#define ACR_GEN1_NO_PART    255
#define ACR_GEN1_OWN_MAX    99    /* copies of one part */
#define ACR_GEN1_OPTION_MAX 16

/* Shop categories. Both back slots use the back table. */
typedef enum acr_gen1_category {
    ACR_GEN1_CAT_CORE, ACR_GEN1_CAT_BOOSTER, ACR_GEN1_CAT_HEAD, ACR_GEN1_CAT_ARMS,
    ACR_GEN1_CAT_BLADE, ACR_GEN1_CAT_HAND, ACR_GEN1_CAT_BACK, ACR_GEN1_CAT_GENERATOR,
    ACR_GEN1_CAT_FCS, ACR_GEN1_CAT_LEGS, ACR_GEN1_CAT_OPTION,
    ACR_GEN1_CAT_COUNT
} acr_gen1_category;

acr_gen1_category acr_gen1_slot_category(acr_gen1_slot slot);

/* One part as the shop and the fitting rules see it. */
typedef struct acr_gen1_catalog_part {
    uint8_t  present;      /* in the game's part table */
    uint8_t  for_sale;     /* the shop sells it */
    uint8_t  slots;        /* core: option slots it has; option: slots it uses */
    uint16_t flags;        /* ACR_GEN1_FIT_* */
    uint32_t price;
    acr_gen1_part stats;   /* fitting and compile stats */
    acr_gen1_perf_part perf;   /* what the PERFORMANCE page reads */
} acr_gen1_catalog_part;

typedef struct acr_gen1_catalog {
    acr_gen1_catalog_part part[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX];
    uint8_t sell_percent;  /* of the price paid back on a sale; 100 in the game */
} acr_gen1_catalog;

/* A player's garage. */
typedef struct acr_gen1_hangar {
    int32_t  credits;
    uint8_t  owned[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX];   /* copies, fitted ones included */
    uint8_t  fitted[ACR_GEN1_SLOT_COUNT];                    /* part number or ACR_GEN1_NO_PART */
    uint16_t options;                                        /* bit n = option n fitted */
    char     ac_name[20], pilot_name[20];
    uint8_t  colours[4][3];                                  /* Rogue Arena's run paint: 4 slots, 0..63 */
    uint8_t  paint[4][4][3];   /* CHANGE COLOR: [part][colour][R, G, B], 0..64 (see below) */
    uint8_t  stock[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX];   /* sold to the shop, can be bought back */
    char     emblem[40];   /* the shoulder emblem's id ("" none; see src/platform/sdl3/emblem.h) */
} acr_gen1_hangar;

/* Copies of one part the shop lets the player own, as in the original
 * game: 1 of everything, except back units, 2 (one per shoulder), and
 * two-slot back units (ACR_GEN1_FIT_TWO_SLOT), 1. Prizes and old saves
 * holding more are left alone; the shop just won't sell another. */
unsigned acr_gen1_own_cap(const acr_gen1_catalog *c, acr_gen1_category cat, unsigned index);

/* New game: owns one of each starting part (options too) with them fitted,
 * and one SP-MODERN (not fitted). */
void acr_gen1_hangar_new(acr_gen1_hangar *h, const uint8_t start[ACR_GEN1_SLOT_COUNT],
                         uint16_t start_options, int32_t credits);

/* Adds Armored-CoreR's own parts (not on the disc) to a catalogue read
 * from acr-import: SP-MODERN, for sale from the start at no cost. `name`
 * gets its shop name (may be NULL). */
void acr_gen1_catalog_add_own_parts(acr_gen1_catalog *c, char name[24]);

/* Test builds: own (at least) one of every part in the catalogue, options too. */
void acr_gen1_hangar_give_all(acr_gen1_hangar *h, const acr_gen1_catalog *c);

/* The shop offers a part: it sells it, or holds copies sold to it. */
int acr_gen1_shop_offers(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                         acr_gen1_category cat, unsigned index);

/* Copies of a part fitted to the AC (0..2; options 0..1). */
unsigned acr_gen1_fitted_copies(const acr_gen1_hangar *h, acr_gen1_category cat, unsigned index);
/* Copies free to fit or sell. */
unsigned acr_gen1_spare_copies(const acr_gen1_hangar *h, acr_gen1_category cat, unsigned index);

typedef enum acr_gen1_result {
    ACR_GEN1_OK,
    ACR_GEN1_NOT_IN_SHOP,      /* no such part, or not sold */
    ACR_GEN1_NO_CREDITS,
    ACR_GEN1_IN_DEBT,          /* balance below zero: no buying or selling */
    ACR_GEN1_STOCK_FULL,       /* acr_gen1_own_cap() copies already */
    ACR_GEN1_NONE_SPARE,       /* every copy is fitted (or none owned) */
    ACR_GEN1_ALREADY_FITTED,
    ACR_GEN1_REQUIRED,         /* head, core, arms, legs, generator and FCS can't be left empty */
    ACR_GEN1_NOT_ALLOWED,      /* the fitting rules refuse it with the current parts */
    ACR_GEN1_NO_OPTION_SLOTS
} acr_gen1_result;

acr_gen1_result acr_gen1_shop_buy(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                  acr_gen1_category cat, unsigned index);
acr_gen1_result acr_gen1_shop_sell(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                   acr_gen1_category cat, unsigned index);

/* Fits part `index` into `slot` (ACR_GEN1_NO_PART empties an optional slot).
 * Parts the new one can't be used with come off, as in the game; `removed`
 * gets a mask of those slots (bit = acr_gen1_slot). A part that the current
 * build rules out (a hand weapon on weapon arms, a booster on caterpillars)
 * is refused instead. */
acr_gen1_result acr_gen1_garage_fit(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                    acr_gen1_slot slot, unsigned index, uint32_t *removed);

/* Fits or removes option `bit`. Fitting needs a spare copy and free core
 * slots; SP-MODERN takes every other option off instead (it uses all the
 * slots), and while it is fitted no other option fits. Exception to come:
 * the player's Human PLUS option part (not added yet) goes on with
 * SP-MODERN and stays on when SP-MODERN is fitted (docs/MODERN-CONTROLS.md). */
acr_gen1_result acr_gen1_garage_option(acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                       unsigned bit, int on);

/* The fitted parts as the compile and fitting code take them. */
void acr_gen1_garage_build(const acr_gen1_hangar *h, const acr_gen1_catalog *c, acr_gen1_fit_build *out);

/* VS START / AC TEST check of the fitted build (ACR_GEN1_FAIL_* mask; 0 = legal). */
unsigned acr_gen1_garage_check(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                               acr_gen1_fit_numbers *out);

/* The fitted build as the PERFORMANCE page takes it (acr_gen1_perf.h).
 * `human_plus`: Human PLUS is on (the garage has no Human PLUS yet: 0). */
void acr_gen1_garage_perf_build(const acr_gen1_hangar *h, const acr_gen1_catalog *c,
                                int human_plus, acr_gen1_perf_build *out);

/* ---- CHANGE COLOR (custom paint, AC1Recomp menus-screens.md §2l) ----
 * The game's 48 paint bytes: parts in the order head, core, arms, legs;
 * each with BASE, OPTIONAL, DETAIL and JOINT colours; R, G, B 0..64 (values
 * above 31 give lighter shadows, acr_colour_ramp). */
enum { ACR_GEN1_PAINT_HEAD, ACR_GEN1_PAINT_CORE, ACR_GEN1_PAINT_ARMS, ACR_GEN1_PAINT_LEGS,
       ACR_GEN1_PAINT_GENERAL };   /* GENERAL: the core's colours, copied over the other three */
enum { ACR_GEN1_COLOUR_BASE, ACR_GEN1_COLOUR_OPTIONAL, ACR_GEN1_COLOUR_DETAIL, ACR_GEN1_COLOUR_JOINT };
#define ACR_GEN1_PAINT_MAX 64

/* Every part gets the same 4 colours (DEFAULT: the disc's default scheme). */
void acr_gen1_paint_fill(uint8_t paint[4][4][3], const uint8_t colours[4][3]);
/* One channel of one colour; `part` ACR_GEN1_PAINT_HEAD..LEGS or GENERAL
 * (sets the core's, then copies the core's 4 colours over head, arms and
 * legs, as the game does after every change). Clamped to 0..64. */
void acr_gen1_paint_set(uint8_t paint[4][4][3], int part, int colour, int channel, int value);
/* RANDOM: a fresh colour scheme from `seed` (same seed, same scheme). One
 * scheme of 4 colours that go together: a base, an optional in a matching
 * hue (close, opposite, a third round or a shade of the base), a stronger
 * detail accent and a dark, greyish joint. `part` HEAD..LEGS paints that
 * part only; GENERAL paints every part with the same scheme (the whole AC). */
void acr_gen1_paint_random(uint8_t paint[4][4][3], int part, uint32_t seed);
/* FROM EMBLEM (the old Raven card builder's rule): the picture's 4 most
 * used colours, most used first, as BASE, OPTIONAL, DETAIL and JOINT on
 * every part. `rgba` is n pixels; see-through ones (alpha < 128) don't
 * count, and near-identical shades count as one colour. A picture with
 * fewer than 4 colours fills the rest with darker shades of its first.
 * Returns how many colours the picture gave (0: nothing changed). */
int acr_gen1_paint_from_image(uint8_t paint[4][4][3], const uint8_t *rgba, int n);
/* The value the editor shows for a part (GENERAL shows the core's). */
uint8_t acr_gen1_paint_get(const uint8_t paint[4][4][3], int part, int colour, int channel);

/* ---- save file ----
 * Plain text in the same style as acr-import's part files. `format` is the
 * file's version; readers upgrade older formats. */
#define ACR_GEN1_SAVE_FORMAT 3   /* 2: the shop's stock ([shop]); 3: CHANGE COLOR paint */

/* Writes the save text into buf (always zero-terminated when size > 0).
 * Returns the length it needs, not counting the zero. */
size_t acr_gen1_save_write(const acr_gen1_hangar *h, char *buf, size_t size);

/* Reads a save; 1 on success. On failure *h is left as it was. */
int acr_gen1_save_read(acr_gen1_hangar *h, const char *text);

/* ---- saved builds (GARAGE > ASSEMBLY, X / Square; docs/BUILDS.md) ----
 * A build is the AC as it stands: the fitted parts, options, paint,
 * emblem, AC name and pilot name. Builds only point at part numbers: the
 * parts stay in the one shared garage, so builds can share parts and every
 * part the player owns is open to every build. Selling a part a build uses
 * is allowed; loading that build then keeps what is fitted in the slots
 * whose part is gone (acr_gen1_build_load). Builds live in the save file
 * as [build] sections after the garage (older readers skip them).
 * Folders: up to ACR_GEN1_FOLDER_MAX, each build in one folder or none.
 * The array order is the order the player sees (MOVE and SORT change it). */
#define ACR_GEN1_BUILD_MAX  40
#define ACR_GEN1_FOLDER_MAX 8
#define ACR_GEN1_FOLDER_NAME 16
#define ACR_GEN1_PLAYER_ID 16     /* hex digits: a random id made once per save (shared builds) */

typedef struct acr_gen1_saved_build {
    uint32_t id;         /* random, never changes: the build's identity (community arena, docs/BUILDS.md) */
    uint32_t saved;      /* save counter when last written (SORT NEWEST) */
    uint8_t  folder;     /* 0 none, else 1..ACR_GEN1_FOLDER_MAX */
    char     ac_name[20], pilot_name[20];
    char     emblem[40];
    uint8_t  fitted[ACR_GEN1_SLOT_COUNT];
    uint16_t options;
    uint8_t  paint[4][4][3];
} acr_gen1_saved_build;

typedef struct acr_gen1_builds {
    int      count;
    uint32_t next_saved;
    uint32_t active;     /* id of the build last loaded or saved (0 none): renaming it renames the AC */
    char     folder[ACR_GEN1_FOLDER_MAX][ACR_GEN1_FOLDER_NAME];   /* "" = no such folder */
    char     player[ACR_GEN1_PLAYER_ID + 1];   /* this save's player id for shared builds ("" until the first upload) */
    acr_gen1_saved_build b[ACR_GEN1_BUILD_MAX];
} acr_gen1_builds;

/* The AC as it stands, as a build (id, saved and folder left at 0). */
void acr_gen1_build_from_hangar(const acr_gen1_hangar *h, acr_gen1_saved_build *out);

/* Saves the hangar's AC as a new build at the end of `folder`; `id` is
 * its identity (non-zero, the caller's random number). Index, or -1 full. */
int acr_gen1_builds_add(acr_gen1_builds *s, const acr_gen1_hangar *h, int folder, uint32_t id);
/* Writes the hangar's AC over build i (keeps its id and folder). */
void acr_gen1_builds_overwrite(acr_gen1_builds *s, int i, const acr_gen1_hangar *h);
void acr_gen1_builds_delete(acr_gen1_builds *s, int i);
/* Moves build i one place up (dir -1) or down (+1) among the builds of
 * its own folder. Its new index, or i if it can't move. */
int acr_gen1_builds_move(acr_gen1_builds *s, int i, int dir);
/* Sorts the builds of one folder (0 = the ones in no folder) in place. */
enum { ACR_GEN1_SORT_NAME, ACR_GEN1_SORT_NEWEST, ACR_GEN1_SORT_OLDEST, ACR_GEN1_SORT_COUNT };
void acr_gen1_builds_sort(acr_gen1_builds *s, int folder, int how);
/* Folders: a new one (its number 1..MAX, or 0 when full), rename, and
 * delete (its builds go to no folder). */
int  acr_gen1_folder_add(acr_gen1_builds *s, const char *name);
void acr_gen1_folder_delete(acr_gen1_builds *s, int folder);

/* Loads build b onto the hangar's AC. Parts the garage no longer has
 * enough copies of are not fitted: those slots keep what is fitted now
 * (or are left empty where a slot may be), options not owned stay off,
 * and the game's fitting fix-ups then run over the result. Paint, emblem
 * and names come along. Returns a mask of the slots that could not take
 * the build's part (bit = acr_gen1_slot; bit ACR_GEN1_SLOT_COUNT: an
 * option was missing); 0 = loaded exactly. */
uint32_t acr_gen1_build_load(acr_gen1_hangar *h, const acr_gen1_catalog *c, const acr_gen1_saved_build *b);
/* The slots of build b the garage can't supply now (same mask as above). */
uint32_t acr_gen1_build_missing(const acr_gen1_hangar *h, const acr_gen1_catalog *c, const acr_gen1_saved_build *b);

/* The [build] sections. Write appends to buf like acr_gen1_save_write;
 * read takes the whole save text (other sections are skipped) and is
 * always 1 for a save without builds. */
size_t acr_gen1_builds_write(const acr_gen1_builds *s, char *buf, size_t size);
int    acr_gen1_builds_read(acr_gen1_builds *s, const char *text);

/* Shared builds (docs/BUILDS.md): what an upload sends is "ACRBUILD 1", this
 * save's player id, then the build's own [build] section (its id travels, so
 * the relay can tell a re-upload of the same build from the same player and
 * replace the older copy: the Community Arena's duplicate rule). Part numbers,
 * options, paint, emblem and names only: never disc data. */
size_t acr_gen1_build_share_write(const acr_gen1_saved_build *b, const char *player, char *buf, size_t size);
/* Reads a shared build (folder and saved left at 0). 1 if it is one. */
int    acr_gen1_build_share_read(const char *text, acr_gen1_saved_build *out);
/* Adds a build (an imported one) at the end of `folder` with a new id.
 * Index, or -1 when the list is full. Doesn't change `active`. */
int    acr_gen1_builds_insert(acr_gen1_builds *s, const acr_gen1_saved_build *b, int folder, uint32_t id);

#endif
