/* AI pilot training, step 2 (owner, 2026-12-03; docs/AI-PILOT.md): the
 * ANALYZER. A player's recorded fights (acr_gen1_rec_summary, format 1) in,
 * a pilot that fights like them out, mistakes included. No OS calls, integer
 * maths only (the same fights give the same pilot on every machine).
 *
 * Two stages, each usable on its own:
 *
 *  1. STATS (acr_gen1_trainer_stats): the fights pooled into plain numbers a
 *     person can read: distances kept, ground and air, how often and how long
 *     it boosts, when it lets go of the booster, how it reacts to missiles,
 *     per weapon how much it is used, from how far, how keen, how often it
 *     hits... Newer fights count more (a fight's weight halves every
 *     ACR_GEN1_TRAIN_HALF newer fights); fights flown on the same leg type as
 *     the AC the pilot is for count ACR_GEN1_TRAIN_LEGS times more. These
 *     are also what GARAGE > AI PILOT's PILOT REPORT draws (step 3).
 *
 *  2. PILOT (acr_gen1_trainer_pilot): the stats turned into the hard
 *     brain's numbers (acr_gen1_pilot). Each number starts at the balanced
 *     pilot's and moves only where the fights hold enough of that habit to
 *     go by. The conversions were measured, not guessed: AI pilots with
 *     known numbers fought through the recorder and their numbers came back
 *     (tests/test_gen1_trainer.c, "scripted pilots").
 *
 * Plus what the GARAGE needs from the same fights: which parts the player
 * has data for (acr_gen1_trainer_parts) and the BEST FIT AC built from the
 * ones used most (acr_gen1_trainer_best_fit), the pilot's own base AC at
 * ACR_GEN1_ARENA_MIN_FIGHTS fights. */
#ifndef ACR_GEN1_TRAINER_H
#define ACR_GEN1_TRAINER_H

#include <stdint.h>

#include "acr_gen1_garage.h"
#include "acr_gen1_pilot.h"

#define ACR_GEN1_TRAIN_FORMAT 1   /* the analyzer's own version (kept with a fitted pilot) */
#define ACR_GEN1_TRAIN_HALF   10  /* a fight's weight halves every 10 newer fights */
#define ACR_GEN1_TRAIN_LEGS   4   /* fights on the same leg type count this many times more */
#define ACR_GEN1_TRAIN_MAX    200 /* fights read at most (the newest) */

/* One weapon as the player used it (a part in a slot). */
typedef struct acr_gen1_train_weapon {
    uint8_t  slot, part, kind;   /* ACR_GEN1_SLOT_*, part number, ACR_GEN1_GUN / MISSILE / BLADE */
    uint8_t  straight, stance;
    uint16_t fights;             /* fights it was fitted in */
    uint32_t held_ms;            /* weighted time in hand (blade: time it was fitted) */
    uint16_t share;              /* of the time a gun or missile was in hand, permille (blade 0) */
    int32_t  dist;               /* the distance it was held at (median), world units */
    int32_t  press_dist;         /* average distance at a press (0 none) */
    uint16_t press_aim;          /* average |bearing| at a press, facing units */
    uint16_t presses_min;        /* presses a minute in hand (blade: a minute fitted), x10 */
    uint16_t out_of_reach;       /* of the presses, permille */
    uint16_t unlocked;           /* gun presses without a lock, permille */
    uint16_t hit;                /* presses followed by a hit, permille */
    uint16_t locks;              /* missiles: average locks at a volley, x10 */
    uint16_t max_locks;          /* missiles: most locks ever held at a volley */
    uint16_t whiff;              /* blade: swings that took no AP, permille */
    uint32_t presses;            /* weighted presses (how much data there is) */
    uint32_t held_bin[ACR_GEN1_REC_RANGES];   /* weighted time in hand at each distance, ms */
} acr_gen1_train_weapon;

#define ACR_GEN1_TRAIN_WEAPONS 16

typedef struct acr_gen1_pilot_stats {
    uint16_t fights, wins, losses;
    uint32_t live_ms;            /* total fighting time (unweighted) */
    uint8_t  legs;               /* the leg type the stats lean to (ACR_GEN1_LEGS_*; 255 any) */
    uint16_t same_legs;          /* fights on that leg type */
    /* distance */
    uint16_t range[ACR_GEN1_REC_RANGES];   /* time at each distance bin, permille */
    int32_t  dist_q25, dist, dist_q75;     /* all fights */
    int32_t  dist_blade, dist_noblade;     /* median with a blade fitted / without (0 no data) */
    /* The distance it fights for: where it stops backing off and starts
     * closing in (the fight's own distance is a tug of war with the other
     * side, so this reads what the player pushed for, not where they
     * ended up). push_zone: half the width of the range where it did
     * neither much (the brain's dead band). -1: no data. */
    int32_t  push_dist, push_blade, push_noblade, push_zone;
    uint32_t blade_ms, noblade_ms;         /* weighted time behind each */
    uint16_t still_near;                   /* in the median's bin: time moving forward or back, permille */
    uint16_t fwd, back;                    /* forward / back held, permille of the time */
    /* height */
    uint16_t air, above, below;            /* permille */
    /* side to side */
    uint16_t strafe_l, strafe_r, strafe_none;   /* permille */
    uint32_t strafe_hold_ms;               /* average time on one side before a change */
    /* booster */
    uint16_t boost;                        /* permille of the time */
    uint16_t boosts_min, hops_min, dashes_min;   /* a minute, x10 */
    uint32_t burst_ms;                     /* average boost length */
    uint16_t far_ms;                       /* permille of the time past 3000 */
    uint16_t start_e10, start_e50;         /* energy at a boost start: 10th percentile, median (%) */
    uint16_t end_e10, end_e50;             /* ... at a let-go */
    uint16_t land_e50;                     /* ... at a landing */
    uint16_t drains;                       /* overdrains per boost, permille */
    /* threats */
    uint16_t threat;                       /* permille of the time */
    uint16_t threat_boosts_min;            /* boosts a minute while threatened, x10 */
    uint32_t missiles;                     /* weighted missile volleys seen */
    uint16_t missile_react;                /* of them, permille reacted to (boost or side change) */
    uint32_t missile_react_ms;             /* average reaction */
    /* weapons */
    uint16_t switches_min;                 /* x10 */
    uint32_t box_react_ms;                 /* target in the box to the first press */
    uint32_t box_react_gun_ms;             /* ... in the fights fought mostly with guns (0 none): missiles wait for locks */
    uint16_t missile_presses;              /* missile volleys, permille of all gun and missile presses */
    uint32_t lock_wait_ms;                 /* target in the box to a lock */
    uint16_t locks_lost;                   /* per lock made, permille */
    uint16_t box;                          /* target in the box, permille of the time */
    /* AP standing: average distance ahead / even / behind (0 no data), time there */
    int32_t  stand_dist[ACR_GEN1_REC_STANDINGS];
    uint16_t stand[ACR_GEN1_REC_STANDINGS];       /* permille */
    uint16_t stand_fwd[ACR_GEN1_REC_STANDINGS], stand_back[ACR_GEN1_REC_STANDINGS];   /* permille of that standing's time */
    /* low AP (under 30 %) */
    uint32_t low_ms;                       /* weighted */
    uint16_t low_back, low_blocked, blocked;   /* permille (low_*: of the low time) */
    /* the opening: share of the first 5 s, permille, and how many of the
     * fights agree with the usual one */
    int16_t  open_move, open_strafe;       /* -1, 0, 1: what most fights did */
    uint16_t open_fwd, open_back, open_l, open_r, open_boost, open_air;
    uint16_t open_agree;                   /* fights doing the usual, permille */
    /* weapons by part */
    int weapons;
    acr_gen1_train_weapon w[ACR_GEN1_TRAIN_WEAPONS];
} acr_gen1_pilot_stats;

/* The stats of `n` fights. `fitted` (11, acr_gen1_slot order, may be NULL):
 * the AC the pilot is for; its leg type's fights count more. Fights of a
 * format it doesn't read are skipped. */
void acr_gen1_trainer_stats(const acr_gen1_rec_summary *s, int n, const uint8_t *fitted, acr_gen1_pilot_stats *out);

/* The pilot from the stats. `fitted` as above: per-weapon habits go to
 * the parts in its weapon slots that the stats hold (others keep the
 * pilot's general numbers). Too little of a habit: that number stays the
 * balanced pilot's. Always valid (clamped); present = 1. */
void acr_gen1_trainer_pilot(const acr_gen1_pilot_stats *st, const uint8_t *fitted, acr_gen1_pilot *out);

/* Both at once. */
void acr_gen1_trainer_fit(const acr_gen1_rec_summary *s, int n, const uint8_t *fitted, acr_gen1_pilot *out);

/* ---- parts with data, BEST FIT ---- */

/* How much each part was fought with: weighted time behind it and fights. */
typedef struct acr_gen1_train_parts {
    uint32_t ms[ACR_GEN1_SLOT_COUNT][ACR_GEN1_PART_MAX];
    uint16_t fights[ACR_GEN1_SLOT_COUNT][ACR_GEN1_PART_MAX];
    uint32_t option_ms[ACR_GEN1_OPTION_MAX];
    uint32_t total_ms;
} acr_gen1_train_parts;
void acr_gen1_trainer_parts(const acr_gen1_rec_summary *s, int n, acr_gen1_train_parts *out);

/* The stages the pilot has fight data for (owner, 2026-12-05: a player
 * challenging the pilot may pick only these). Stage ids (0 = the open
 * floor), ascending, each once, at most `max`; fights from before stages
 * were recorded (stage 0) don't add any. Returns the count (0: no stage
 * known, so no stage is left out). */
#define ACR_GEN1_TRAIN_STAGES 32
int acr_gen1_trainer_stages(const acr_gen1_rec_summary *s, int n, uint8_t *out, int max);
/* How sure the pilot is about a part: 0 none, 1 low (amber in the GARAGE),
 * 2 enough. */
int  acr_gen1_trainer_confidence(const acr_gen1_train_parts *p, int slot, int part);

/* BEST FIT: the AC the pilot has most data for. Starts from the whole AC
 * fought with most, then puts in each slot the part used most there when
 * the AC still passes the VS START check (`c` may be NULL: no check). The
 * result's names, paint and emblem come from `look` (may be NULL). Returns
 * 1 when a build was made (0: no fights). */
int  acr_gen1_trainer_best_fit(const acr_gen1_rec_summary *s, int n, const acr_gen1_catalog *c,
                               const acr_gen1_saved_build *look, acr_gen1_saved_build *out);

#endif
