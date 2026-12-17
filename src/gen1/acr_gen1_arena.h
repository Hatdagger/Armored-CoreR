/* The Arena: Master of Arena's ranked ladders (the main arena and the
 * eight Ex Arenas), with their prize money and prize parts. No OS calls:
 * the platform reads the opponents from the import (acr-import's arena/
 * files, the same roster Rogue Arena uses) and keeps the save file.
 *
 * From the AC1Recomp mapping (docs/mapping/arena-prizes.md,
 * menus-screens.md, games/master-of-arena/moa_arena_run_boot.c):
 *  - Arena 0 has 50 places (49 opponents and the player). Ranks 1-15 are
 *    the ranked list, 16-50 the sub arena; the ranked list opens once the
 *    player is at the top of the sub arena (rank 16). (In the game a
 *    beaten sub-arena opponent can't be fought again: see rematches below.)
 *  - A win over anyone above moves the player up one rank (the ranked list
 *    and the Ex Arenas).
 *  - A win pays the opponent's prize money (credits, capped at
 *    99,999,999). Some opponents also give a part (one of 23 prize ids);
 *    the part goes into the garage (+1 copy, +1 more for back weapons).
 *  - Champion (arena 5) and Guest (6) give their part (record 0's) only
 *    once every opponent there has been beaten.
 *  - Ex Arenas 1-4 need the matching legs ("Requires a specific leg type.").
 * Project Phantasma's arena (Armored-CoreR's main one, number 9): 49
 * opponents and the player, one list (no sub arena), its own prize money
 * and nine prize parts (ACG1PLUS docs/research/mapping/content-data.md
 * section 4a). Armored-CoreR's unlocks (user, 2026-11-27; docs/ARENA.md):
 *  - Phantasma's arena is open from the start;
 *  - Master of Arena's main ladder opens once Phantasma's is topped (or at
 *    once when the import has no Phantasma arena);
 *  - Master of Arena's Ex Arenas open as before, from its main ladder.
 * Armored-CoreR's own choices where the mapping is silent (docs/ARENA.md):
 *  - The beaten opponent drops to just below the player; the ones between
 *    move up one (so the sub arena never strands the player). Beating the
 *    one just above means taking its place.
 *  - The sub arena left behind (2026-12-09): going up into MoA ARENA
 *    from the sub arena (every arena open) leaves the sub arena's unbeaten
 *    opponents below the player. They stay open challenges: a win pays and
 *    marks them DEFEATED, with no rank change (acr_gen1_arena_is_sub_left).
 *  - Rematches (user, 2026-11-25): a beaten ("DEFEATED") opponent below
 *    the player can be fought again, in any arena, for fun only: no rank
 *    change, no money, no part. It still counts in the ARENA REPORT.
 *  - Prize money and prize parts are paid the first time an opponent is
 *    beaten only (user, 2026-11-24).
 *  - Ex Arenas open: 1-4 at main-arena rank 15, 5-7 at main-arena rank 1,
 *    8 (Master) once 5, 6 and 7 have each been topped.
 *  - A draw (both down at once) counts as a loss.
 *  - No match timer in the Arena (user, 2026-11-25): a fight goes on until
 *    one side is down or out of the area, or the player gives up (a loss).
 *    The timer setting below stays in the save file but isn't used.
 *
 * Ravens beaten in Master of Arena's missions (read from the MoA disc,
 * 2026-11-30; docs/ARENA.md "Ravens beaten in missions"):
 *  - A mission that kills a ranked Raven marks him (bit 1 of 0x8004B5D5 + his
 *    rank, mission call 0x800907D0) unless the game has been finished
 *    (0x8003EAC9). The arena list (menu FDAT 206 0x800BC1CC) skips marked
 *    opponents: not shown, can't be challenged. No message, no win, no pay.
 *  - Winning the game (0x800571D0, the hub opened after the ending) sets the
 *    finished flag, marks rank 1 (Nine-Ball: gone for good) and clears the
 *    mark on ranks 2-49. The mission never set their "beaten" bit, so they
 *    come back unbeaten: the first win over each pays as usual.
 *  - "Opponent unavailable, default win." (0x800BF43C) is the Arena Maker's
 *    path for a ranker AC that fails the sortie check, not a mission rule;
 *    Armored-CoreR has no Arena Maker, so it isn't used.
 * Armored-CoreR keeps a hidden opponent in his place on the ladder: the
 * "next rank up" and the sub arena's end skip him, and a win carries him up
 * with everyone else between, so he is still above the player when he
 * comes back. */
#ifndef ACR_GEN1_ARENA_H
#define ACR_GEN1_ARENA_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_rogue.h"
#include "acr_gen1_season.h"

/* Arena numbers: 0-8 are Master of Arena's (0 its main 50-place ladder,
 * 1-8 its Ex Arenas), 9 Project Phantasma's 49 + 1, Armored-CoreR's main
 * Arena (user, 2026-11-27: the normal Arena is Phantasma's; Master of
 * Arena's ladders stay as Ex Arenas). Master of Arena keeps the low numbers
 * so saves and Rogue Arena runs made before stay as they are. */
#define ACR_GEN1_ARENA_COUNT  13
#define ACR_GEN1_ARENA_MOA    0     /* Master of Arena's main ladder (ranked + sub arena) */
#define ACR_GEN1_ARENA_PP     9     /* Project Phantasma's: the main Arena */
/* [Gen2] Armored Core 2's arena (roadmap step 4, 2026-12-07): a Gen 1 player
 * climbs AC2's ladder of Gen 2 Ravens. Only ACR_GEN2 builds give it opponents
 * (arena.c); elsewhere it has no places and nothing shows. Its rules, from
 * the AC2 disc (SLUS_200.14, docs/research/gen2-arena.md "The ladder"):
 *  - 50 places shown, the player starting at 50 (the rank table's ranks
 *    51-58 are never listed in the normal arena: its list stops at 50);
 *  - only the Raven just above can be challenged (menu 0x254088: status 2
 *    for rank - 1 only); a beaten Raven can't be fought again (status 3);
 *  - a win swaps the two places (0x253958): the player takes the Raven's
 *    rank, the Raven takes the player's old one; nobody else moves;
 *  - the first win over a Raven pays its prize x 100 (0x253bd8; a Raven
 *    already beaten has its prize zeroed when loaded, 0x256404); its prize
 *    part (record +0xA0) is none for every Raven on the USA disc.
 * A Raven the import couldn't build (rank 13 for now) is kept out of the list
 * (hidden): the next one up is challenged in his place. */
#define ACR_GEN1_ARENA_AC2    10
/* Armored-CoreR's own arena (owner, 2026-12-15; docs/ACR-ARENA.md): 49
 * original ACs in seven classes of seven, each class fought on its own
 * stage. The roster is ours (data/arena/acr-arena.txt), built from part
 * names, so it needs no disc arena data, only the parts. A ranked ladder:
 * the next rank up only, the first win pays the AC's prize, no prize parts. */
#define ACR_GEN1_ARENA_ACR    11
/* ACR DEEP LEAGUE (owner, 2026-12-15: "double it"): the second 49, the same rules. */
#define ACR_GEN1_ARENA_ACR2   12
#define ACR_GEN1_ARENA_PLACES 50    /* the most places in one arena (arena 0) */
#define ACR_GEN1_ARENA_RANKED 15    /* arena 0: ranks 1-15 ranked, the rest the sub arena */
#define ACR_GEN1_ARENA_YOU    255   /* the player's place in holder[] */
#define ACR_GEN1_ARENA_PRIZES 32    /* Master of Arena's 0-22, Project Phantasma's 0-8 as 23-31 */
#define ACR_GEN1_ARENA_CREDITS_MAX 99999999
#define ACR_GEN1_ARENA_SET_PAID 2   /* set_given: the all-beaten prize given, part included */

/* Leg kinds, numbered as the Ex Arenas that ask for them. */
enum { ACR_GEN1_ARENA_LEGS_NONE = 0, ACR_GEN1_ARENA_LEGS_HUMANOID, ACR_GEN1_ARENA_LEGS_FOUR,
       ACR_GEN1_ARENA_LEGS_REVERSE, ACR_GEN1_ARENA_LEGS_CATERPILLAR };

/* What the platform supplies: the arena roster (with prize_money and
 * prize_part filled), the catalogue, and each leg part's kind. */
typedef struct acr_gen1_arena_world {
    const acr_gen1_rogue_foe *foe;
    int foes;
    const acr_gen1_catalog *cat;
    uint8_t legs_kind[ACR_GEN1_PART_MAX];   /* ACR_GEN1_ARENA_LEGS_* per legs part */
} acr_gen1_arena_world;

/* One arena's standings. Opponents are named by their disc rank (1 = the
 * arena's top on a new game). */
typedef struct acr_gen1_arena_ladder {
    uint8_t  places;                              /* opponents + the player; 0 = not in the import */
    uint8_t  holder[ACR_GEN1_ARENA_PLACES];       /* holder[r - 1]: disc rank at rank r, or ARENA_YOU */
    uint8_t  beaten[ACR_GEN1_ARENA_PLACES];       /* by disc rank - 1: beaten at least once */
    uint8_t  part_given[ACR_GEN1_ARENA_PLACES];   /* by disc rank - 1: its prize part was given */
    uint8_t  hidden[ACR_GEN1_ARENA_PLACES];       /* by disc rank - 1: out of the list (beaten in a mission) */
    uint8_t  set_given;                           /* Champion / Guest: the all-beaten prize was given
                                                     (ACR_GEN1_ARENA_SET_PAID; 1 = by an older build) */
    uint8_t  best;                                /* the player's best rank (0 = never fought) */
    uint16_t challenges, wins, losses;            /* ARENA REPORT */
} acr_gen1_arena_ladder;

typedef struct acr_gen1_arena {
    acr_gen1_arena_ladder a[ACR_GEN1_ARENA_COUNT];
    uint8_t timer;                                /* ACR_GEN1_ARENA_TIMER_* */
    uint8_t stage;                                /* stage id last picked, 0 = the default */
    uint8_t moa_cleared;                          /* Master of Arena's game finished (its 0x8003EAC9) */
    acr_gen1_season season;                       /* the monthly arena season (acr_gen1_season.h) */
} acr_gen1_arena;

enum { ACR_GEN1_ARENA_TIMER_2MIN = 0, ACR_GEN1_ARENA_TIMER_5MIN, ACR_GEN1_ARENA_TIMER_NONE,
       ACR_GEN1_ARENA_TIMERS };
/* The round's length in ms; 0 = no time limit. */
int32_t acr_gen1_arena_timer_ms(int timer);
const char *acr_gen1_arena_timer_name(int timer);

const char *acr_gen1_arena_name(int arena);

/* New standings from the roster: every arena the import has, the player
 * at the bottom of each. */
void acr_gen1_arena_new(acr_gen1_arena *s, const acr_gen1_arena_world *w);
/* After reading a save: an arena whose opponents no longer match the
 * import starts over. Returns the arenas that were reset. */
int acr_gen1_arena_sync(acr_gen1_arena *s, const acr_gen1_arena_world *w);

/* The player's rank in arena `a` (places when at the bottom, 0 no data). */
int acr_gen1_arena_rank(const acr_gen1_arena *s, int a);
/* The opponent at rank r: its disc rank, 0 for the player or none. */
int acr_gen1_arena_holder(const acr_gen1_arena *s, int a, int rank);
/* The roster entry for (arena, disc rank). */
const acr_gen1_rogue_foe *acr_gen1_arena_foe(const acr_gen1_arena_world *w, int a, int disc_rank);
/* Master of Arena's main ladder's sub arena: rank > 15. */
int acr_gen1_arena_is_sub(int a, int rank);

/* Why a challenge can or can't happen (the game's messages in comments). */
typedef enum acr_gen1_arena_why {
    ACR_GEN1_ARENA_OK = 0,
    ACR_GEN1_ARENA_NO_DATA,      /* "No Arena data exists." */
    ACR_GEN1_ARENA_LOCKED,       /* "You may not enter this Arena now." */
    ACR_GEN1_ARENA_WRONG_LEGS,   /* "Requires a specific leg type." */
    ACR_GEN1_ARENA_REFERENCE,    /* at or below the player: "Reference Only" */
    ACR_GEN1_ARENA_DONE,         /* the game's "beaten, can't refight" (unused: rematches are allowed) */
    ACR_GEN1_ARENA_SUB_FIRST,    /* ranked list before the sub arena is cleared: the same message */
    ACR_GEN1_ARENA_INCOMPLETE,   /* the AC fails the garage's checks: "Your equipment is incomplete." */
    ACR_GEN1_ARENA_NEXT_ONLY     /* ranked ladders: only the rank just above the player (the sub arena: anyone) */
} acr_gen1_arena_why;
const char *acr_gen1_arena_why_text(acr_gen1_arena_why why);

/* Whether arena `a` is open (OK, NO_DATA or LOCKED). */
acr_gen1_arena_why acr_gen1_arena_open(const acr_gen1_arena *s, int a);
/* Whether the player can challenge rank `rank` of arena `a`, with legs of
 * kind `legs_kind` and `build_fail` from the garage check (0 = legal). */
acr_gen1_arena_why acr_gen1_arena_can_challenge(const acr_gen1_arena *s, int a, int rank, int legs_kind,
                                                unsigned build_fail);

/* A fight against rank `rank` would be a rematch: an opponent below the
 * player that has been beaten before (no rank change, no prize). */
int acr_gen1_arena_is_rematch(const acr_gen1_arena *s, int a, int rank);
/* Master of Arena's sub arena, after the player went up into MoA ARENA
 * before beating everyone in it (2026-12-09): an opponent there below the
 * player, not beaten yet and in the list. He can still be challenged; a
 * win pays as a first win and marks him DEFEATED, and nobody moves (on the
 * disc a sub-arena win never moves the rank either: 0x800BBEA8 changes it
 * only below rank 16). */
int acr_gen1_arena_is_sub_left(const acr_gen1_arena *s, int a, int rank);
/* The opponent at rank `rank` has been beaten at least once (DEFEATED). */
int acr_gen1_arena_defeated(const acr_gen1_arena *s, int a, int rank);

/* A prize part as a catalogue entry. 1 = it maps to a part (all 32 do;
 * prize 22 is the option part SP-ABS_Re). */
int acr_gen1_arena_prize_part(int prize_id, int *cat, int *index);
/* An index of Master of Arena's owned-parts table (0x80036FEC: heads 0-17,
 * cores 18-28, arms 29-52, legs 53-92, generators 93-107, FCS 108-123,
 * options 124-142 (124 + option bit), boosters 143-156, back 157-216, hand
 * 217-242, blades 243-255) as a catalogue entry; 0 when it isn't a part
 * (option bits from ACR_GEN1_OPTION_MAX up).
 * What a mission's hidden part names (spec action give_part). */
int acr_gen1_owned_part(int owned, int *cat, int *index);

/* What a won fight pays. */
typedef struct acr_gen1_arena_payout {
    int     won;
    int     old_rank, new_rank;
    uint32_t money;
    int     prize_id;              /* -1 none */
    int     part_cat, part_index;  /* -1 when prize_id has no part */
    int     set_prize;             /* the part is Champion's / Guest's all-beaten prize */
    int     rematch;               /* a rematch: no rank change, nothing paid */
} acr_gen1_arena_payout;

/* Books a fight against rank `rank` of arena `a` (a challenge or a rematch
 * the player could make): won = 1 or 0 (draws are losses). Moves the ranks
 * (not for a rematch) and fills `out`. 1 = booked. */
int acr_gen1_arena_result(acr_gen1_arena *s, const acr_gen1_arena_world *w, int a, int rank, int won,
                          acr_gen1_arena_payout *out);
/* Champion's all-beaten prize (SP-ABS_Re) was booked as given by builds
 * before 2026-12-04 without the part ever reaching the garage. For a save
 * like that (set_given 1) it hands the part over now, once (set_given ->
 * ACR_GEN1_ARENA_SET_PAID; Guest's flag is just moved on). 1 = a part was
 * given (`out` says which); the caller saves the garage and the arena. */
int acr_gen1_arena_late_prizes(acr_gen1_arena *s, const acr_gen1_arena_world *w, acr_gen1_hangar *h,
                               acr_gen1_arena_payout *out);
/* Pays a booked win into the garage: credits (capped), the part's copies
 * (+1, +1 more for the paired back weapons, capped at ACR_GEN1_OWN_MAX). */
void acr_gen1_arena_pay(acr_gen1_hangar *h, const acr_gen1_arena_payout *p);

/* ---- Ravens beaten in missions (see the top of this file) ---- */

/* Takes (arena, disc rank) out of the list (the ACR_ARENA_HIDE test switch;
 * missions go through acr_gen1_arena_mission_kill). 1 = it is hidden now. */
int acr_gen1_arena_hide(acr_gen1_arena *s, int a, int disc_rank);
/* The opponent at rank `rank` is out of the list (0 for the player or no one). */
int acr_gen1_arena_hidden_at(const acr_gen1_arena *s, int a, int rank);
/* A mission killed the Raven of Master of Arena's main-ladder disc rank
 * `disc_rank`: he leaves the list, unless the game is finished (then
 * nothing happens, as on the disc). 1 = he was hidden now. */
int acr_gen1_arena_mission_kill(acr_gen1_arena *s, int disc_rank);
/* Master of Arena's game is finished (its Final Mission won): the finished
 * flag is set, Nine-Ball (disc rank 1) leaves the list for good and every
 * other hidden Raven comes back, unbeaten unless beaten in the arena before.
 * Only the first call does anything: 1 = done now. */
int acr_gen1_arena_game_end(acr_gen1_arena *s);
/* The nearest rank above `rank` whose opponent is in the list (0: none). */
int acr_gen1_arena_next_up(const acr_gen1_arena *s, int a, int rank);
/* Master of Arena's sub arena is done for the player: no opponent in the
 * list is left in it above them (rank 16, or only hidden ones above). */
int acr_gen1_arena_sub_done(const acr_gen1_arena *s);

/* ---- save file (plain text, arena.toml) ---- */
#define ACR_GEN1_ARENA_FORMAT 1
size_t acr_gen1_arena_write(const acr_gen1_arena *s, char *buf, size_t size);
/* 1 = ok; *s is left as it was on failure. */
int acr_gen1_arena_read(acr_gen1_arena *s, const char *text);

#endif
