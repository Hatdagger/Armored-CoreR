/* Daily and weekly challenges (2026-12-17, docs/CHALLENGES.md).
 *
 * One of our own mission files (acr_gen1_custom.h) with a twist, the same
 * for every player on the same day (daily) or week (weekly, two twists):
 * the pick is a hash of the day's key, so no server is needed to agree on
 * it. A twist changes the mission file as it is read (acr_gen1_custom_find
 * calls acr_gen1_challenge_apply while one is armed), so the spec, the
 * clock, the haze and the squad all follow without other code knowing.
 *
 * Keys: "D20261217" (the UTC day), "W20261214" (the Monday of the UTC
 * week). A leaderboard is per key, mission and twists: "D20261217-C12-5"
 * (twists as a decimal mask), the relay's /v1/challenge boards. */
#ifndef ACR_GEN1_CHALLENGE_H
#define ACR_GEN1_CHALLENGE_H

#include <stdint.h>

struct acr_gen1_custom;

enum {
    ACR_GEN1_TW_HEAVY = 1 << 0,     /* HEAVY FIRE: enemies hit twice as hard (squads half again) */
    ACR_GEN1_TW_HARD = 1 << 1,      /* HARDENED: enemy ACs (squad, ac_unit) with double AP */
    ACR_GEN1_TW_CLOCK = 1 << 2,     /* BEAT THE CLOCK: a clock (or 3/4 of the mission's own) */
    ACR_GEN1_TW_HAZE = 1 << 3,      /* LOW VISIBILITY: thick haze, you see little */
    ACR_GEN1_TW_ALERT = 1 << 4,     /* ON ALERT: enemies notice you from twice as far */
    ACR_GEN1_TW_COUNT = 5
};

typedef enum { ACR_GEN1_CHAL_DAILY, ACR_GEN1_CHAL_WEEKLY, ACR_GEN1_CHAL_KINDS } acr_gen1_chal_kind;

#define ACR_GEN1_CHAL_KEY 12      /* "D20261217" + NUL, room to spare */
#define ACR_GEN1_CHAL_BOARD 32    /* "D20261217-C12-5" */
#define ACR_GEN1_CHAL_POOL 96

typedef struct acr_gen1_challenge {
    acr_gen1_chal_kind kind;
    char key[ACR_GEN1_CHAL_KEY];
    char mission[8];              /* "C12" */
    unsigned twists;              /* ACR_GEN1_TW_* */
    int32_t bonus;                /* COAM paid on the first clear of this key */
    char board[ACR_GEN1_CHAL_BOARD];
} acr_gen1_challenge;

/* The key of the day (daily) or of the week holding it (weekly: its Monday),
 * from a UTC date (month 1-12, day 1-31). */
void acr_gen1_challenge_key(acr_gen1_chal_kind kind, int year, int month, int day, char out[ACR_GEN1_CHAL_KEY]);
/* Days since 1970-01-01 of a date, and back (proleptic Gregorian). */
int32_t acr_gen1_challenge_days(int year, int month, int day);
void acr_gen1_challenge_date(int32_t days, int *year, int *month, int *day);

/* 1 if the built-in mission file can be a challenge (an ACR C mission, not
 * the training, nothing it needs first, no uplink). Missions on Project
 * Phantasma's or Armored Core's maps fly only with that disc imported. */
int acr_gen1_challenge_eligible(const struct acr_gen1_custom *c);
/* The twists that change something in this mission (HARDENED needs enemy ACs). */
unsigned acr_gen1_challenge_twists_for(const struct acr_gen1_custom *c);

/* Picks the challenge for a key from the built-in mission files. `avoid`:
 * a mission id not to pick (the daily avoids the week's), may be NULL.
 * 0 when no mission can be one. */
int acr_gen1_challenge_pick(acr_gen1_chal_kind kind, const char *key, const char *avoid, acr_gen1_challenge *out);
/* The same pick from a given pool (ids and each one's twists_for), for tests. */
int acr_gen1_challenge_pick_from(acr_gen1_chal_kind kind, const char *key, const char *avoid,
                                 const char ids[][8], const unsigned *twists, int n, acr_gen1_challenge *out);

/* Changes the mission file as the twists say. */
void acr_gen1_challenge_apply(struct acr_gen1_custom *c, unsigned twists);
/* The clock BEAT THE CLOCK gives this mission, in seconds. */
int acr_gen1_challenge_clock_s(const struct acr_gen1_custom *c);

/* Arms a challenge: from now on acr_gen1_custom_find applies `twists` to
 * the mission `id` (NULL or 0 twists: disarmed). */
void acr_gen1_challenge_arm(const char *id, unsigned twists);
/* The armed twists for this mission id, 0 none. */
unsigned acr_gen1_challenge_armed(const char *id);

/* A twist's name ("HEAVY FIRE") and a line on what it does. */
const char *acr_gen1_challenge_twist_name(int bit_index);
const char *acr_gen1_challenge_twist_line(int bit_index);

#endif
