/* Fight replays (docs/REPLAYS.md, "Watching a fight again"): the fight on
 * this PC is recorded while it runs, so it can be watched again from free
 * cameras the moment the round is over.
 *
 * What is kept is what the fight's own step needs: the battle as it stood
 * every 10 seconds (a "base"), then each step's controls (every AC's, the
 * computer pilots' included) and, when the game changed the battle between
 * two steps by itself (an intro putting an AC on its spot, a refill, a
 * challenger dropping in), exactly what changed. Watching runs the same
 * step on the same controls, so the fight plays out as it did, effects and
 * sounds included, at any speed and from any point.
 *
 * Kept in memory only (the battle points at this session's builds and
 * stage), up to the last FR_MAX_CHUNKS x FR_CHUNK_STEPS steps; a new round
 * starts a new recording. No SDL, no files: tests/test_fight_replay.c. */
#ifndef FIGHT_REPLAY_H
#define FIGHT_REPLAY_H

#include <stddef.h>
#include <stdint.h>
#include "../../gen1/acr_gen1_battle.h"

#define FR_CHUNK_STEPS 600   /* a base every 600 steps (10 s at 60 a second) */
#define FR_MAX_CHUNKS  48    /* the last 8 minutes at 60 a second */

/* The step watching runs (acr_gen1_battle_step; tests put their own). */
typedef void (*fr_step_fn)(acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]);
void fr_set_step(fr_step_fn fn);

/* ---- recording (the fight loop) ---- */
/* A new round (or a new fight): what was recorded goes. */
void fr_reset(void);
/* Around every step of the fight: before it, the battle about to step and
 * the controls it gets; after it, the battle it made. */
void fr_before_step(const acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]);
void fr_after_step(const acr_gen1_battle *b);
/* Steps recorded since fr_reset, and the first one still kept. */
int fr_steps(void);
int fr_first(void);
/* Bytes held (for the log). */
size_t fr_bytes(void);

/* ---- watching ---- */
/* Starts watching from the first step kept; 0 if nothing is recorded. */
int fr_play_open(void);
void fr_play_close(void);
int fr_playing(void);
/* The battle after `fr_play_pos` steps, and each AC as it stood a step
 * before (for drawing between steps). */
const acr_gen1_battle *fr_play_battle(void);
const acr_gen1_ac *fr_play_prev(int fighter);
int fr_play_pos(void);
/* Goes to step `pos` (clamped to what is kept): back is from the base
 * before it, forward runs on. 1 if it moved. */
int fr_play_seek(int pos);
/* Runs up to `n` steps on; the steps it ran (0 at the end). */
int fr_play_advance(int n);
/* Steps that played out differently from the recording since opening
 * (checked every 30 steps; 0 when the fight's step is deterministic). */
int fr_play_mismatches(void);

/* ---- the codec (exposed for tests) ---- */
/* Writes `a` XOR `b` (n bytes each; b NULL: zeros) as runs of zeros and
 * literals; returns bytes written to out (cap must be at least
 * fr_rle_bound(n)). */
size_t fr_rle_bound(size_t n);
size_t fr_rle_xor(const uint8_t *a, const uint8_t *b, size_t n, uint8_t *out);
/* XORs what fr_rle_xor wrote into dst (n bytes); bytes read, 0 if damaged. */
size_t fr_rle_apply(const uint8_t *in, size_t in_len, uint8_t *dst, size_t n);

#endif
