/* New-player training and first-time tips (2026-12-17, docs/TRAINING.md).
 *
 * TRAINING: MISSION > TRAINING on the hub flies the mission file marked
 * `training = true` (data/missions/acr/c0-training.toml). This overlay runs
 * over it: one lesson at a time in a box low on the screen (walk, turn,
 * strafe, boost, rise, energy, lock-on, fire, switch weapon, blade, live
 * fire), each with the buttons the player actually has: the pad's CLASSIC
 * or DUAL ANALOG layout or the keyboard and mouse, whichever was pressed
 * last, read from the CONTROLS page's own mapping. A lesson ends when the
 * AC has done it (read from the fight's state; nothing is changed) or after
 * a while by itself, so nobody gets stuck. Lessons that need targets raise
 * the mission's flags "lesson1" / "lesson2" (acr_gen1_mspec_set_flag); the
 * mission file's `lesson` triggers bring its units in. Leaving: pause >
 * LEAVE TRAINING.
 *
 * TIPS: a short box the first time the player reaches the hub, ASSEMBLY,
 * the PARTS SHOP, MISSIONS and the ARENA list, and once after the training.
 * A dismisses one, B turns them all off. Kept in tips.txt beside the save
 * folder (per install, not per save). */
#ifndef TUTORIAL_H
#define TUTORIAL_H

#include "garage.h"

struct acr_gen1_battle;

/* ---- the training overlay ---- */
void tutorial_start(void);
void tutorial_stop(void);
int  tutorial_on(void);
/* Once a fight frame while not paused: reads fighter `fighter` of `b`,
 * moves the lessons on, raises the mission's lesson flags. */
void tutorial_frame(struct acr_gen1_battle *b, int fighter, int frame_ms);
/* Over the fight's HUD (the 480-high grid, hud_w wide). */
void tutorial_draw(float hud_w);

/* ---- first-time tips ---- */
enum { TIP_HUB, TIP_ASSEMBLY, TIP_SHOP, TIP_MISSIONS, TIP_ARENA, TIP_AFTER_TRAINING, TIP_COUNT };
/* Show tip `id` now if it hasn't been seen (and tips are on). */
void tips_want(int id);
/* A tip is up: it takes the menu input (A closes it, B turns tips off). 1 if it used `a`. */
int  tips_input(garage_action a);
int  tips_open(void);
void tips_draw(float hud_w);

#endif
