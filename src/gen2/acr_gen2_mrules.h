/* [Gen2] Armored Core 2's first story missions' own rules (2026-12-17), translated
 * by hand from each mission map's script (docs/research/gen2-missions.md, "The
 * missions' rules in ACR"): which units fight from the start, which wait to be
 * woken and when, the radio lines and when they are said, and what wins or
 * loses. Plain C, no SDL: the game (main.c) feeds it the units' state each Gen 1
 * tick and does what it says.
 *
 * Units are the map's placements by number (units.toml `unit`, the script's
 * own numbering). The game joins every placement that has a unit kind with AP;
 * these rules say which of them start asleep. */
#ifndef ACR_GEN2_MRULES_H
#define ACR_GEN2_MRULES_H

#include <stdint.h>

#define ACR_GEN2_MR_UNITS 64
#define ACR_GEN2_MR_SAY   8    /* radio lines queued at once */

enum { ACR_GEN2_MR_RUNNING = 0, ACR_GEN2_MR_WON = 1, ACR_GEN2_MR_LOST = 2 };

typedef struct acr_gen2_mrun {
    int on;                    /* 1: a mission with rules is being flown */
    int map;                   /* AC2DATA file of the map (125 Raven Test ...) */
    int phase;                 /* the rule's own step */
    int32_t ticks;             /* Gen 1 ticks since the fight started */
    int32_t phase_ticks;       /* ticks since the phase began */
    int result;                /* ACR_GEN2_MR_* */
    uint8_t asleep[ACR_GEN2_MR_UNITS];   /* 1: waits for the rule to wake it */
    uint8_t joins[ACR_GEN2_MR_UNITS];    /* 1: the game joins this placement as an enemy (else left out) */
    uint8_t wake[ACR_GEN2_MR_UNITS];     /* set by step: wake this unit now (the game clears it) */
    /* Set by step: bring unit k back, whole, at respawn_at[k] (the stage's frame,
     * Gen 1 world units, x mirrored, y down: as units.toml's `at`). The game
     * clears it. MT Suppression's next block (the script's own opEC). */
    uint8_t respawn[ACR_GEN2_MR_UNITS];
    int32_t respawn_at[ACR_GEN2_MR_UNITS][3];
    uint8_t counted[ACR_GEN2_MR_UNITS];  /* destroyed and counted this wave */
    int kills;                 /* counted kills (MT Suppression: 30 wins) */
    /* Radio lines to say, oldest first (the map's radio.txt numbers); the game
     * takes them with acr_gen2_mrun_next_line. */
    int say[ACR_GEN2_MR_SAY], says;
    uint32_t said;             /* lines already queued (bit n), so none twice */
    int timeout_line_said;
} acr_gen2_mrun;

/* 1 if map `map` has rules here (125, 118, 137, 108). */
int acr_gen2_mrules_known(int map);
/* The mission's name in the rules' table ("RAVEN TEST"), or NULL. */
const char *acr_gen2_mrules_name(int map);

/* Starts the rules for map `map` (r->on 0 if it has none): sets asleep[]. */
void acr_gen2_mrun_start(acr_gen2_mrun *r, int map);

/* One Gen 1 tick. down[k] = 1 if unit k is destroyed (or never joined: `there[k]`
 * 0), player_down = 1 once the player's AC is down. Fills wake[] and the radio
 * queue, sets result once it is settled. */
void acr_gen2_mrun_step(acr_gen2_mrun *r, const uint8_t *there, const uint8_t *down, int n, int player_down);

/* The next radio line to say (-1 none), taken off the queue. */
int acr_gen2_mrun_next_line(acr_gen2_mrun *r);

/* Gen 1 ticks a second (ACR_GEN1_TICK_NS: about 22). */
#define ACR_GEN2_MR_TPS 22

#endif
