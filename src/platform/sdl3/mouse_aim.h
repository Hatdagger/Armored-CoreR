/* Mouse aim (owner, 2026-12-07: "mouse for look"): the mouse turns the AC
 * and tilts the view for the keyboard player, like a PC shooter, but within
 * AC1's limits. The mouse never turns faster than the legs or tilts faster
 * than AC1's look speed: its movement is turned into the same right-stick
 * bytes Dual Analog sends (stick_rx / stick_ry), so replays and netplay
 * record it like any stick and the sim needs nothing new.
 *
 * How: each mouse count adds to a store, measured in seconds of turning at
 * full speed (the speed setting picks how much a count is worth). Each
 * frame takes out at most one frame's worth: how much of the frame it fills
 * is the stick push. A slow move turns slowly, a fast flick turns at full
 * speed and finishes over the next few frames (the store holds at most
 * MOUSE_AIM_STORE_S, so a big flick never turns on for long after the hand
 * stops). The turn push is shaped to undo the sim's input^1.5 curve for the
 * turn (dual_turn_cap), so the turn speed follows the mouse's speed.
 *
 * No SDL here, so tests/test_mouse_aim.c can run it on its own. */
#ifndef MOUSE_AIM_H
#define MOUSE_AIM_H

#include <stdint.h>

#define MOUSE_AIM_SPEED_MIN 1
#define MOUSE_AIM_SPEED_MAX 10
#define MOUSE_AIM_SPEED_DEFAULT 5
/* Seconds of full-speed turning one mouse count is worth at speed 1. */
#define MOUSE_AIM_COUNT_S 0.0004f
/* The most the store keeps, in seconds of full speed. */
#define MOUSE_AIM_STORE_S 0.25f

typedef struct mouse_aim {
    float x, y;   /* stored turn (+ right) and tilt (+ up), seconds of full speed */
} mouse_aim;

void mouse_aim_clear(mouse_aim *m);
/* Mouse movement in counts (SDL's relative motion: +x right, +y down). */
void mouse_aim_add(mouse_aim *m, float dx, float dy, int speed, int invert_y);
/* One frame of `dt` seconds: the turn push (rx, + right) and tilt push
 * (ry, + up), -127..127 each, 0 with nothing stored. */
void mouse_aim_take(mouse_aim *m, float dt, int8_t *rx, int8_t *ry);

#endif
