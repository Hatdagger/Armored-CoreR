/* A match (1v1, or two players with AI ACs in co-op): the fight plus the round around it (clock, knock-out,
 * result, next round), in one plain struct that can be copied as a whole.
 *
 * That copy is the snapshot online play needs: rollback saves one before
 * every step and goes back to it when a late input arrives, and a player
 * joining mid-fight will be sent one. Everything that decides what happens
 * next lives in here (integer only, no clocks, no globals); the pointers
 * inside (each AC's def, the stage) point at data that stays the same for
 * the whole match on both machines.
 *
 * The round rules are the VS mode's, as the test build's main loop ran them:
 * a two-minute clock; a knock-out (or leaving the area) settles 12 Gen 1
 * ticks after it; at time up the higher AP wins. After the round the game
 * keeps running with the controls let go, so the ACs drop where they are,
 * then the next round starts by itself. */
#ifndef ACR_GEN1_MATCH_H
#define ACR_GEN1_MATCH_H

#include <stdint.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_battle.h"

struct acr_gen1_match_ext;

typedef struct acr_gen1_match_rules {
    int32_t round_ms;       /* length of a round (0 = no clock) */
    int32_t next_round_ms;  /* after a round ends, the next one starts this much later (0 = never) */
    int32_t arena_half;     /* the open test floor's square walls, world units (used without a stage) */
    /* Computer pilots run inside the match (co-op against the AI): fighter
     * k is flown by the AI when bit k of ai_mask is set, with profile ai[k].
     * Their controls are made in acr_gen1_match_step, so both machines run
     * the same pilots and rollback replays them. ai_half: the arena
     * half-width the pilots steer by (0 = arena_half). ai_seed: their random
     * numbers (both machines must use the same). */
    uint16_t ai_mask;        /* uint8_t before 2026-12-12 (16 fighters) */
    /* Fighters flown by a player's controls (bit k: in[k] is used). 0 = the
     * old rule: fighters 0 and 1 only once there is an AI (co-op), every
     * fighter without one. The host-run mode sets it (2026-12-12, big
     * matches: players 2-15 are people too). */
    uint16_t human_mask;
    int32_t  ai_half;
    uint32_t ai_seed;
    acr_gen1_ai_profile ai[ACR_GEN1_MAX_FIGHTERS];
    /* The pre-fight intro (SYSTEM > SETTINGS > GRAPHICS > FIGHT INTRO,
     * docs/FIGHT-INTRO.md): the first round starts this much before READY
     * (live_ms below 0), held as READY is (no controls, no clock, no AI).
     * A player's skip (acr_gen1_intro_skip) jumps it to READY for everyone.
     * 0 = no intro (as before 2026-12-07). Online it is the host's. */
    int32_t intro_ms;
    /* AI wingmen in co-op seats (2026-12-17, docs/WINGMEN.md): bit k set,
     * the AI fighter k keeps up with its side's nearest player when no enemy
     * is within 7,000 of it (acr_gen1_match_follow). Integer maths only, so
     * every PC agrees. 0 = none (as before). */
    uint16_t follow_mask;
    /* [Gen2] An extension stepped with the battle (NULL: none, as before
     * 2026-12-17): online Gen 2 versus (src/gen2/acr_gen2_vs.h) moves AC2
     * bodies here, so they are in the snapshot and rollback replays them. */
    const struct acr_gen1_match_ext *ext;
} acr_gen1_match_rules;

/* Fighter w's controls turned toward its side's nearest live player in
 * `players` (bit k: fighter k) when no enemy fighter or unit is within 7,000
 * and that player is more than 1,800 away (walking; boosting past 4,000).
 * Leaves `in` alone otherwise. */
void acr_gen1_match_follow(const acr_gen1_battle *b, int w, uint16_t players, acr_gen1_input *in);

/* [Gen2] The extension's hooks. Its state lives in the match
 * (acr_gen1_match.ext_state, copied with the snapshot); ctx is data that stays
 * the same for the whole match on both machines (the builds).
 *  start: a new match and each new round (the battle as it starts);
 *  pre:   before every battle step, may change the controls it is given;
 *  post:  after it;
 *  hash:  fighter k's share of the desync check (mixed into its MOVEMENT). */
#define ACR_GEN1_MATCH_EXT_WORDS 160   /* 1,280 bytes */
typedef struct acr_gen1_match_ext {
    void (*start)(void *state, const acr_gen1_battle *b, const acr_gen1_match_rules *r);
    void (*pre)(void *state, acr_gen1_battle *b, const acr_gen1_match_rules *r, acr_gen1_input in[], acr_gen1_actions act[]);
    void (*post)(void *state, acr_gen1_battle *b, const acr_gen1_match_rules *r);
    uint32_t (*hash)(const void *state, int fighter);
    const void *ctx;
} acr_gen1_match_ext;

/* The round's start, as the original: READY with every pilot's controls
 * held (the clock stopped), then GO as the controls come back, shown for
 * ACR_GEN1_GO_MS more. Timings read off the user's recording of Master of
 * Arena (2026-11-30); adjust in play. */
#define ACR_GEN1_READY_MS 1000
#define ACR_GEN1_GO_MS    800
/* The pre-fight intro's length (rules.intro_ms when it is on): a stage
 * fly-over with the match card, each AC up close, then a wide shot from
 * behind the player (docs/FIGHT-INTRO.md). A skip waits this long first, so
 * the button that started the fight can't skip it too. */
#define ACR_GEN1_INTRO_MS      14000
#define ACR_GEN1_INTRO_SKIP_MS 400

typedef struct acr_gen1_match {
    acr_gen1_battle b;
    uint32_t frame;         /* steps run since the match began */
    int32_t  round_ms;      /* time left in the round */
    int32_t  ko_ms;         /* since the knock-out (or leaving the area) */
    int32_t  over_ms;       /* since the round ended */
    int32_t  live_ms;       /* since the round started (READY holds the controls, then GO); below 0
                               during the first round's intro (rules.intro_ms) */
    uint8_t  round_over;
    uint8_t  result;        /* 1 or 2: that player won; 3: a draw */
    uint8_t  time_up;       /* the round ended on the clock */
    uint8_t  round;         /* rounds started, 1 = the first */
    uint8_t  wins[2];       /* by team */
    acr_gen1_ai ai[ACR_GEN1_MAX_FIGHTERS];   /* the computer pilots (rules.ai_mask) */
    /* Presentation only (not in the hash): the controls each AC used in the
     * latest step, so the computer ACs' poses follow what they pressed. */
    acr_gen1_input shown_in[ACR_GEN1_MAX_FIGHTERS];
    /* [Gen2] rules.ext's state (unused without one); ext is rules.ext, kept for the hash */
    const acr_gen1_match_ext *ext;
    uint64_t ext_state[ACR_GEN1_MATCH_EXT_WORDS];
} acr_gen1_match;

/* A new match from a fight set up and ready to go (both ACs placed,
 * weapons loaded). `start` is kept by the caller and used again for each
 * new round. */
void acr_gen1_match_init(acr_gen1_match *m, const acr_gen1_battle *start, const acr_gen1_match_rules *r);

/* One step (battle.step_ms) with the players' controls: in[] / act[] hold
 * one entry per fighter (entries for AI fighters are not read), at least
 * two. While a round is over the controls are ignored. */
void acr_gen1_match_step(acr_gen1_match *m, const acr_gen1_battle *start, const acr_gen1_match_rules *r,
                         const acr_gen1_input in[], const acr_gen1_actions act[]);

/* A player's controls that skip the intro: A (boost) pressed anew, or the
 * blade / weapon switch button. Read from the controls both PCs share. */
static inline int acr_gen1_intro_skip(const acr_gen1_input *in, const acr_gen1_actions *act) {
    return in->boost_tapped || act->blade || act->next_weapon;
}

/* A check number of everything that decides the fight (positions, speeds,
 * energy, AP, ammo, shots, random numbers, the clock). Two machines whose
 * matches have the same hash at the same frame are still in step. Built
 * field by field, so it does not depend on pointers or padding. */
uint32_t acr_gen1_match_hash(const acr_gen1_match *m);

/* The same check split by what it covers, plus each fighter's build (stats
 * and animations), so two machines that differ can say where: compare the
 * two arrays and name each section that differs. */
enum {
    ACR_SEC_CLOCK, ACR_SEC_BATTLE, ACR_SEC_SHOTS, ACR_SEC_UNITS, ACR_SEC_MISSION,
    ACR_SEC_P_MOVE,                         /* then per fighter (up to 4): move, weapons, AI */
    ACR_SEC_P_WEAPONS = ACR_SEC_P_MOVE + 1,
    ACR_SEC_P_AI = ACR_SEC_P_MOVE + 2,
    ACR_SEC_P_BUILD = ACR_SEC_P_MOVE + 12,  /* per fighter: AC stats */
    ACR_SEC_P_ANIM = ACR_SEC_P_BUILD + 4,   /* per fighter: animations */
    ACR_GEN1_HASH_SECTIONS = ACR_SEC_P_ANIM + 4
};
void acr_gen1_match_hash_sections(const acr_gen1_match *m, uint32_t out[ACR_GEN1_HASH_SECTIONS]);
const char *acr_gen1_match_section_name(int section, char *buf, int size);

#endif
