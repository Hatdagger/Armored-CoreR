/* AI pilot training (owner, 2026-12-03; docs/AI-PILOT.md): a player's own
 * habits as numbers the hard (utility) brain flies by. No OS calls.
 *
 * Three things live here:
 *
 *  1. The PILOT PROFILE (acr_gen1_pilot): every number the hard brain
 *     decides with (reaction time, aim, distances, how often it strafes,
 *     boosts, hops, fires, swings the blade...) plus a few habits it didn't
 *     have before (missile reaction, sight delay, wasted shots, overdrains,
 *     pressing when ahead on AP, backing off when low, an opening routine),
 *     and per-weapon habits for the five weapon slots. A pilot made from
 *     the six sliders (acr_gen1_pilot_from_profile) plays exactly as the
 *     sliders always did: that is how a pilot-less entry keeps playing as
 *     before. The brain always flies a pilot (acr_gen1_ai.c).
 *
 *  2. The PER-FIGHT SUMMARY (acr_gen1_rec): what one player did in one
 *     recorded fight, kept on the device (newer fights count more when the
 *     pilot is fitted, chat 2). Its text format is FROZEN at
 *     ACR_GEN1_REC_FORMAT 1: the analyzer reads it. Change it only with a
 *     new format number and a reader for the old one.
 *
 *  3. The recorder that fills a summary from what the player saw (the same
 *     view the AI gets, acr_gen1_ai_look) and what they pressed.
 *
 * The Community Arena entry (build + pilot + phrase picks + fight count)
 * is in acr_gen1_community.h. */
#ifndef ACR_GEN1_PILOT_H
#define ACR_GEN1_PILOT_H

#include <stddef.h>
#include <stdint.h>

#include "acr_gen1_battle.h"

/* ---- 1. the pilot profile ---------------------------------------------- */

#define ACR_GEN1_PILOT_FORMAT 1

/* Per-weapon habits, one for each slot that can carry a weapon. */
enum {
    ACR_GEN1_PILOT_W_ARMS = 0,   /* weapon arms (the AC's gun) */
    ACR_GEN1_PILOT_W_HAND,       /* arm weapon R */
    ACR_GEN1_PILOT_W_BACK_L,
    ACR_GEN1_PILOT_W_BACK_R,
    ACR_GEN1_PILOT_W_BLADE,      /* arm weapon L */
    ACR_GEN1_PILOT_WEAPONS
};

typedef struct acr_gen1_pilot_weapon {
    int16_t on;      /* 1: these habits are in use */
    int16_t part;    /* the part they were learned on (part number in its slot) */
    int16_t dist;    /* the distance it likes with this weapon, world units (0: the pilot's) */
    int16_t bias;    /* added to this weapon's score when choosing what to use (-50..50) */
    int16_t fire;    /* how keen to fire it, % (0: the pilot's) */
} acr_gen1_pilot_weapon;

/* The numbers, in the order of ACR_GEN1_PILOT_FIELDS (acr_gen1_pilot.c has
 * each one's name, range and the slider formula it starts from). */
typedef struct acr_gen1_pilot {
    int16_t present;       /* 0: no pilot (the brain makes one from the sliders) */
    /* reaction and aim */
    int16_t react_ms, react_spread, aim_err;
    /* distance */
    int16_t dist, dist_blade, band, lively;
    /* side to side */
    int16_t strafe_flip, strafe_ms, strafe_spread, strafe_right;
    /* booster */
    int16_t dodge, dodge_ms, dodge_spread, dodge_hop;
    int16_t dash, dash_gap, dash_ms, dash_spread;
    int16_t hop, hop_ms, hop_spread;
    int16_t chase_hop, chase_height, chase_ms, chase_spread;
    int16_t reserve, reserve_blade, boost_floor;
    /* weapons */
    int16_t missile_bias, gun_bias, cannon_bias, stay_bonus;
    int16_t lock_wait, missile_locks, fire_missile, fire_gun, fire_rocket;
    int16_t plant_ms, plant_spread;
    /* blade */
    int16_t blade, blade_reach, blade_cone, blade_wait;
    /* threats */
    int16_t hurt_ms;
    /* habits the sliders never had (0 = off, as before) */
    int16_t missile_react_ms;  /* incoming missiles count as a threat only after this long */
    int16_t sight_ms;          /* a target in the lock box is acted on only after this long */
    int16_t waste;             /* % chance to fire with the target out of the weapon's reach */
    int16_t overdrain;         /* % chance a boost runs on past boost_floor until the energy is gone */
    int16_t ahead_push;        /* ahead on AP: the distance it likes moves by this much (- closer) */
    int16_t behind_push;       /* behind on AP: the same */
    int16_t retreat_ap;        /* below this much AP, % of its whole: backs off */
    int16_t retreat_dist;      /* ... this much further than it likes */
    int16_t cover;             /* ... and with the stage in the way, % chance to stay put behind it */
    int16_t open_ms;           /* the opening routine: this long from GO */
    int16_t open_move;         /* -1 back, 0, 1 forward */
    int16_t open_strafe;       /* -1 left, 0, 1 right */
    int16_t open_boost;        /* 1: boosting */
    int16_t open_hop;          /* 1: jumps first */
    acr_gen1_pilot_weapon weapon[ACR_GEN1_PILOT_WEAPONS];
} acr_gen1_pilot;

/* How many numbers (not counting present and the weapons). */
#define ACR_GEN1_PILOT_FIELDS 59

/* The weapon slot of acr_gen1_slot `slot` (ACR_GEN1_SLOT_*), -1 none. */
int acr_gen1_pilot_weapon_slot(int slot);
const char *acr_gen1_pilot_weapon_key(int w);   /* "weapon_arms", ... */

/* The pilot the six sliders, the skill and the presets always meant:
 * flying it is flying the sliders. `slider` 0..100 x6 (acr_gen1_ai.h
 * order), skill 0..100. present = 1. */
void acr_gen1_pilot_from_sliders(acr_gen1_pilot *p, const uint8_t slider[6], int skill);
/* Every number put inside its range (an upload's are clamped the same way
 * on the relay). */
void acr_gen1_pilot_clamp(acr_gen1_pilot *p);
/* 1 if every number is inside its range (nothing would change). */
int  acr_gen1_pilot_valid(const acr_gen1_pilot *p);

/* Text: "key = value" lines (the [pilot] section's body; format = 1 first).
 * Reading starts from `base` (usually the balanced pilot) so a missing
 * key keeps its value; unknown keys are skipped; the result is clamped.
 * Returns 1 when a format line it knows was read. */
size_t acr_gen1_pilot_write(const acr_gen1_pilot *p, char *buf, size_t size);
int    acr_gen1_pilot_read(acr_gen1_pilot *p, const char *text, const acr_gen1_pilot *base);

/* Field access for tools and tests (i < ACR_GEN1_PILOT_FIELDS). */
const char *acr_gen1_pilot_field_name(int i);
int  acr_gen1_pilot_field_min(int i);
int  acr_gen1_pilot_field_max(int i);
int16_t *acr_gen1_pilot_field(acr_gen1_pilot *p, int i);

/* ---- 2. the per-fight summary (FROZEN: format 1) ----------------------- */

#define ACR_GEN1_REC_FORMAT   1
#define ACR_GEN1_REC_RANGES   10   /* distance bins: < 500, 1000, 1500, 2000, 2500, 3000, 4000, 5000, 7000, more */
#define ACR_GEN1_REC_ENERGY   10   /* energy bins: 0-9 % ... 90-100 % of the generator's capacity */
#define ACR_GEN1_REC_WEAPONS  5    /* one per weapon (an AC carries at most 5) */
#define ACR_GEN1_REC_LOCKS    8    /* missile locks held at a volley: 1 ... 8 */
#define ACR_GEN1_REC_OPEN_MS  5000 /* the opening: the first five seconds after GO */
#define ACR_GEN1_REC_MIN_MS   5000    /* a fight shorter than this doesn't count (was 15 s: fast kills fell under it) */
/* An engaged fight (2026-12-05): besides the length, the player pressed a
 * weapon (or swung) at least this often and moved (forward / back / strafe
 * / boost) at least this long. Keeps AFK and quit-at-once fights out
 * without throwing away quick kills. */
#define ACR_GEN1_REC_MIN_PRESSES  3
#define ACR_GEN1_REC_MIN_MOVE_MS  2000

/* What the fight was. */
enum {
    ACR_GEN1_REC_VS = 1,         /* versus: split screen or online */
    ACR_GEN1_REC_ARENA,          /* a ranked arena (Phantasma, MoA, MoA Sub-Arena) */
    ACR_GEN1_REC_COMMUNITY,      /* the Community Arena */
    ACR_GEN1_REC_EX              /* an Ex Arena */
};
/* How it ended for this player. */
enum { ACR_GEN1_REC_WIN = 1, ACR_GEN1_REC_LOSS = 2, ACR_GEN1_REC_DRAW = 3 };
/* AP standing (yours against the target's, 10 % of the whole either way is even). */
enum { ACR_GEN1_REC_AHEAD = 0, ACR_GEN1_REC_EVEN, ACR_GEN1_REC_BEHIND, ACR_GEN1_REC_STANDINGS };

typedef struct acr_gen1_rec_weapon {
    uint32_t slot, part, kind;              /* ACR_GEN1_SLOT_*, part number, ACR_GEN1_GUN / MISSILE / BLADE */
    uint32_t straight, stance;              /* rockets (no lock box); a back cannon that kneels */
    uint32_t held_ms[ACR_GEN1_REC_RANGES];  /* the weapon in hand, by distance */
    uint32_t presses;                       /* trigger presses with it in hand (blade: swings) */
    uint32_t press_dist;                    /* sum of the distance at those presses */
    uint32_t press_aim;                     /* sum of |bearing| at those presses, facing units */
    uint32_t out_of_reach;                  /* presses with the target past its reach */
    uint32_t unlocked;                      /* gun presses without a lock */
    uint32_t hits, damage;                  /* the target's AP dropping with this weapon the last fired */
    uint32_t locks_at_fire[ACR_GEN1_REC_LOCKS];   /* missiles: locks held at each volley */
    uint32_t whiffs;                        /* blade: swings that took no AP */
} acr_gen1_rec_weapon;

typedef struct acr_gen1_rec_summary {
    /* about the fight */
    uint32_t format, rules, seq, mode, result, live_ms;
    uint32_t ap_left, foe_ap_left;            /* % of the whole at the end */
    uint32_t legs;                            /* ACR_GEN1_LEGS_* */
    uint32_t parts[11], options;              /* the AC (acr_gen1_slot order, 255 none) */
    uint32_t foe_legs;
    uint32_t analog;                          /* the sticks were used (Dual Analog) */
    uint32_t stage;                           /* the stage: its id + 1 (1 = the open floor), 0 = not known (older fights) */
    /* where and how it moved */
    uint32_t range_ms[ACR_GEN1_REC_RANGES];   /* time at each distance */
    uint32_t fwd_ms[ACR_GEN1_REC_RANGES];     /* forward held, by distance */
    uint32_t back_ms[ACR_GEN1_REC_RANGES];    /* back held, by distance */
    uint32_t ground_ms, air_ms;
    uint32_t above_ms, level_ms, below_ms;    /* the target higher than us by 300+, within, lower */
    uint32_t strafe_l_ms, strafe_r_ms, strafe_none_ms, strafe_flips;
    /* booster and energy */
    uint32_t boost_ms, boosts, hops, dashes, threat_boosts, air_boost_ms;
    uint32_t boost_start_e[ACR_GEN1_REC_ENERGY];   /* energy at each boost start */
    uint32_t boost_end_e[ACR_GEN1_REC_ENERGY];     /* ... at each let-go */
    uint32_t land_e[ACR_GEN1_REC_ENERGY];          /* ... at each landing */
    uint32_t drains;                               /* overdrains */
    /* threats */
    uint32_t threat_ms;
    uint32_t missiles_seen, missile_react_ms, missile_reacts, missile_hits;
    /* weapons */
    uint32_t switches;
    uint32_t box_ms, locks, lock_wait_ms, locks_lost;   /* time with the target in the box; locks made, the wait for them; lost */
    uint32_t react_ms, reacts;                          /* from the target entering the box to the first press */
    uint32_t blade_swings, blade_hits, blade_far;       /* blade_far: swings from past 760 */
    /* AP standing */
    uint32_t stand_ms[ACR_GEN1_REC_STANDINGS], stand_fwd_ms[ACR_GEN1_REC_STANDINGS];
    uint32_t stand_back_ms[ACR_GEN1_REC_STANDINGS], stand_dist[ACR_GEN1_REC_STANDINGS];   /* dist: sum of distance x seconds */
    /* low AP (under 30 %), cover */
    uint32_t low_ms, low_back_ms, low_blocked_ms, blocked_ms;
    /* the opening (first five seconds after GO) */
    uint32_t open_fwd_ms, open_back_ms, open_l_ms, open_r_ms, open_boost_ms, open_air_ms;
    uint32_t open_dist_start, open_dist_end, open_first_slot;   /* first weapon fired: its slot + 1, 0 none */
    /* per weapon */
    uint32_t weapons;
    acr_gen1_rec_weapon w[ACR_GEN1_REC_WEAPONS];
} acr_gen1_rec_summary;

/* Text: one [fight] section ("format = 1" first), each weapon as
 * "w<N>_<field>" lines. Unknown keys are skipped when read. */
size_t acr_gen1_rec_write(const acr_gen1_rec_summary *s, char *buf, size_t size);
/* Reads one summary from the [fight] section's lines (up to the next
 * section or the end). 1 = read (format 1). */
int    acr_gen1_rec_read(acr_gen1_rec_summary *s, const char *text);

/* ---- 3. the recorder ---------------------------------------------------- */

typedef struct acr_gen1_rec {
    acr_gen1_rec_summary s;
    /* running state */
    uint8_t  on, live_seen;
    int32_t  last_target_ap, last_ap;
    int8_t   last_strafe;
    uint8_t  last_boost, last_air, last_drained, last_fire, last_blade, last_in_box, last_locked;
    uint8_t  last_missiles, missile_pending, last_selected, last_swing;
    int32_t  missile_ms;                     /* since the missiles came */
    int32_t  box_since_ms, react_since_ms;   /* -1: not waiting */
    int8_t   last_fired;                     /* rec weapon index last fired, -1 none */
    int32_t  fired_ms;                       /* since then */
    int32_t  swing_ms;                       /* since the latest swing (-1 none), for whiffs */
    int32_t  swing_ap;                       /* target AP at it */
    uint8_t  weapon_of[ACR_GEN1_MAX_WEAPONS];   /* fighter weapon -> rec weapon (255 none) */
} acr_gen1_rec;

/* A new recording of fighter `me` (the battle set up, before GO). */
void acr_gen1_rec_start(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int mode, int rules, int seq);
/* The stage id the fight is on (-1 or 0 = the open floor); set after start. */
void acr_gen1_rec_set_stage(acr_gen1_rec *r, int stage_id);
/* 1 when the summary shows an engaged fight (presses and movement, see
 * ACR_GEN1_REC_MIN_PRESSES / _MOVE_MS). */
int  acr_gen1_rec_engaged(const acr_gen1_rec_summary *s);
/* One step of the fight: what fighter `me` saw before the step and what
 * its player pressed for it. `live`: past READY and before the round was
 * decided (other steps are skipped). `half`: the arena's half-width the
 * AI would steer by. */
void acr_gen1_rec_step(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int32_t half,
                       const acr_gen1_input *in, const acr_gen1_actions *act, int step_ms, int live);
/* The round ended: `result` is acr_gen1_battle_result's (1 / 2: that team
 * won, 3 a draw, 0 not decided). Returns 1 when it counts as a finished
 * fight (a win or a loss, at least ACR_GEN1_REC_MIN_MS of live time, and
 * engaged: acr_gen1_rec_engaged);
 * the summary is then complete in r->s. */
int  acr_gen1_rec_finish(acr_gen1_rec *r, const acr_gen1_battle *b, int me, int result, int min_ms);

/* The distance and energy bins (for the analyzer and the screens). */
int acr_gen1_rec_range_bin(int32_t dist);
int acr_gen1_rec_energy_bin(int32_t energy, int32_t energy_max);

#endif
