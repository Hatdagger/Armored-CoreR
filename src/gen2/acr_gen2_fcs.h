/* Gen 2 FCS: how an Armored Core 2 AC's fire control locks on, put on the
 * Gen 1 weapons a Gen 2 opponent fights with.
 *
 * AC2's FCS record holds four lock classes (record +0x90 + k x 16): a range
 * in metres, a pitch box, a yaw box, an inner pitch box and an inner yaw box
 * in degrees, and a lock time in frames. Each weapon's row in file 10 names
 * the class it locks with (+8), how many locks it takes (+0xA, 0 = it never
 * locks, as AC2's rockets) and its lock time as a percentage of the class's
 * (+0xB). The lock range is the smaller of the class's and the weapon's own
 * (0x147670). docs/research/gen2-fcs.md has the format and what is unsure.
 *
 * acr_gen2_fcs_apply puts that on one Gen 1 weapon (acr_gen1_weapon): the
 * Gen 1 battle's sight, box test and missile locking then run with AC2's
 * numbers. Gen 1 weapons and Gen 1 ACs are not touched.
 *
 * Gen 2 PR (project "Gen 2 Research", shared engine work: lock-on range). */
#ifndef ACR_GEN2_FCS_H
#define ACR_GEN2_FCS_H

#include <stdint.h>

#include "acr_gen1_battle.h"

typedef struct acr_gen2_fcs_class {
    int32_t range_m;              /* lock range, metres (AC2 units) */
    int16_t box_v, box_h;         /* outer box: pitch, yaw, degrees off the facing (each side) */
    int16_t inner_v, inner_h;     /* inner box, where a lock starts */
    int16_t time;                 /* lock time, AC2 frames (60 a second) */
} acr_gen2_fcs_class;

typedef struct acr_gen2_fcs {
    int ok;                       /* 0: the build has no FCS lines (an import from before) */
    acr_gen2_fcs_class cls[4];    /* 0 missiles, 1 rifles / hand guns, 2 rockets / cannons, 3 the rest */
    uint8_t max_locks;            /* FCS w8 low byte */
    /* [Gen2] 2026-12-10 (SLUS_200.14 0x147670, 0x157FB8, 0x158638): the
     * FCS's "sight" (w8 high byte) and "precision" (w9). 0: an import from
     * before, the weapons keep Gen 1's lock rules. */
    uint8_t sight;                /* guns: AC2 frames per lead refinement; missiles: cursor speed */
    uint8_t precision;            /* guns: most lead refinements */
} acr_gen2_fcs;

typedef struct acr_gen2_weapon_lock {
    int8_t  lock_class;           /* -1: not a Gen 2 weapon (left as Gen 1 set it) */
    uint8_t max_locks;            /* 0: never locks */
    uint8_t time_pct;             /* lock time, % of the class time (missiles) */
    uint8_t lead_max;             /* its shell's most lead refinements (ballistics +0x22); 0 unknown */
} acr_gen2_weapon_lock;

/* 1 metre in Gen 1 world units (ACR_AC2_SCALE / 4). */
#define ACR_GEN2_FCS_WORLD_PER_M 20.875

/* AC2 degrees -> Gen 1 angle units (4096 a turn). */
int32_t acr_gen2_fcs_angle(int degrees);

/* AC2's missile cursor: sight x 0.2 / 256 radians a frame (0x156618), in
 * Gen 1 angle units a step (4096 a turn, ACR_GEN2_FRAMES_X1000 frames).
 * At least 1. */
int32_t acr_gen2_fcs_cursor_speed(uint8_t sight);

/* Puts the FCS class's range, boxes and missile lock time and the most
 * locks on w. Nothing when fcs isn't ok, lk is not a Gen 2 weapon or w is
 * a blade. A weapon that never locks in AC2 gets no box (Gen 1's "no
 * lock"). With fcs->sight set, w also gets gen2_sight, gen2_cursor and gen2_lead_max
 * (the smaller of the shell's and the FCS precision): the battle then runs
 * AC2's gun lock (at once in the inner box, the lead refined every sight
 * frames) and AC2's missile cursor. Returns 1 when w changed. */
int acr_gen2_fcs_apply(const acr_gen2_fcs *fcs, const acr_gen2_weapon_lock *lk, acr_gen1_weapon *w);

#endif
