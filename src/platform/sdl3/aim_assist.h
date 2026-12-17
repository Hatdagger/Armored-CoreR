/* AIM ASSIST (SYSTEM > ACCESSIBILITY, 2026-12-17; docs/ACCESSIBILITY.md):
 * a gentle pull of the view toward the FCS target when it is near the lock
 * box but off its middle, for players who find holding it in the sight
 * hard. It is input, not a cheat in the sim: the pull is written into the
 * pad's turn / tilt bytes (as a Dual Analog right stick pushed part way),
 * before the input is stored in a replay or sent, and it is never faster
 * than the AC's own turn.
 *
 * Rules (owner's coordinator note, 2026-12-17): OFF online (every online
 * fight, whatever the setting), OFF in split-screen VERSUS (two people
 * against each other), and OFF while AI pilot training records the fight,
 * so a trained pilot only ever learns the player's own hands. Only an axis
 * the player is not steering is pulled: turning or tilting yourself always
 * wins. No SDL here: pure maths for the tests (tests/test_aim_assist.c). */
#ifndef AIM_ASSIST_H
#define AIM_ASSIST_H

#include <stdint.h>

enum { AIM_ASSIST_OFF, AIM_ASSIST_LOW, AIM_ASSIST_MEDIUM, AIM_ASSIST_HIGH, AIM_ASSIST_LEVELS };

const char *aim_assist_name(int level);

/* The target's angles off the sight (4096 a turn, + right / + up) and the
 * weapon's lock box (angles either side, 0 for none: a blade). turn / look
 * are the pad's -1 / 0 / +1 (look 2: levelling), stick_rx / stick_ry its
 * right stick bytes. Fills them in where the player isn't steering; returns
 * 1 when anything was pulled. */
int aim_assist_apply(int level, int32_t dyaw, int32_t dpitch, int32_t box_w, int32_t box_h,
                     int8_t *turn, int8_t *stick_rx, int8_t *look, int8_t *stick_ry);

#endif
