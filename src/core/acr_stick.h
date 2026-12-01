/* Stick shaping, shared by every analog control scheme (Dual Analog, and
 * later SP-MODERN). Design: the project doc "modern-controls.md", section
 * "Stick shaping"; docs/DUAL-ANALOG.md here.
 *
 * One stick at a time, both axes together:
 * - Deadzone: ACR_STICK_DEADZONE_PCT of the stick's travel, measured on its
 *   length (radial), not per axis, so a diagonal push never snaps to one
 *   axis.
 * - Rescale: past the deadzone the output starts from 0 and grows evenly to
 *   full at the outer edge, so there is no jump when the stick leaves the
 *   deadzone.
 * - Outer edge: the last ACR_STICK_EDGE_PCT of travel counts as full tilt
 *   (worn sticks never quite reach the end).
 * - The result is never longer than full tilt, so a diagonal is no stronger
 *   than a straight push.
 *
 * The output is one signed byte per axis (-127..127), which is what the
 * pad sends over the network and stores in replays (acr_rollback.h). The
 * signs are the caller's: whatever direction is positive going in is
 * positive coming out.
 *
 * No floats and no OS calls, so it builds the same everywhere. */
#ifndef ACR_STICK_H
#define ACR_STICK_H

#include <stdint.h>

#define ACR_STICK_DEADZONE_PCT 12   /* stand-in: tune on a real DualShock */
#define ACR_STICK_EDGE_PCT     6    /* stand-in */
#define ACR_STICK_RAW_MAX      32767
#define ACR_STICK_FULL         127

typedef struct acr_stick {
    int8_t x, y;   /* -127..127 each; (0, 0) inside the deadzone */
} acr_stick;

/* Shapes one stick from its raw axes (-32768..32767 each, as SDL reports
 * them; -32768 is taken as -32767). */
acr_stick acr_stick_shape(int raw_x, int raw_y);

/* The stick's length after shaping, 0..127. */
int acr_stick_len(acr_stick s);

/* The old direction buttons the stick stands for, so menus and anything
 * still reading buttons keep working: 8 ways, each axis -1, 0 or +1. An
 * axis counts once the push is within 67.5 degrees of it, so a push
 * mostly up gives only up, a push near 45 degrees gives both. (0, 0)
 * inside the deadzone. */
void acr_stick_dirs(acr_stick s, int *dx, int *dy);

#endif
