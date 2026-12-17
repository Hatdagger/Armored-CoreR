/* [Gen2] Armored Core 2's own weapon effects for Gen 2 ACs: muzzle flashes,
 * the shots in flight (tracers, laser bolts, rocket bodies), explosions and
 * hit sparks, drawn from AC2's effect table and effect models as acr-import
 * exports them (<import>/gen2/ac2/fx: fx.txt and tex-NNN.png; formats and
 * addresses in docs/research/gen2-effects.md).
 *
 * Presentation only, like fx.c, which calls it: it never changes the fight.
 * Without an AC2 import (or in a build without ACR_GEN2) nothing loads and
 * Gen 2 ACs keep Gen 1's effects. */
#ifndef ACR_FX_GEN2_H
#define ACR_FX_GEN2_H

#include <stdint.h>

/* AC2's effect record for the sparks an AC part throws when hit (the
 * part-hit table at 0x140480, kind 1): used for bullet hits, whose own
 * hit record is a streak, not a flash. */
#define FX_GEN2_SPARKS 0x37

/* Loads <import>/gen2/ac2/fx/fx.txt (once). 1 when AC2's effects are there. */
int  fx_gen2_load(const char *import_dir);
int  fx_gen2_ready(void);

/* The effects AC2's weapon row `row` (the part file's gen2_weapon_row) uses:
 * its shot in flight, its hit and its two muzzle effects (0 none). 0 when
 * the row has no shot effect (not loaded, or a row without a projectile). */
typedef struct fx_gen2_weapon {
    uint16_t shot, hit, muzzle[2];
    uint8_t  kind;            /* AC2's projectile kind (ballistics +0) */
} fx_gen2_weapon;
int  fx_gen2_weapon_of(int row, fx_gen2_weapon *out);

/* The effect to show where a shot of this weapon hits something: its own
 * hit record when that is a burst (explosions, energy rings), else AC2's
 * part sparks (FX_GEN2_SPARKS). 0 none. */
int  fx_gen2_hit_of(const fx_gen2_weapon *w);

/* Starts effect `id` at p (world, y up), its forward along dir (need not be
 * unit length; zero: faces the camera). */
void fx_gen2_spawn(int id, const float p[3], const float dir[3]);

/* Forget every effect in flight (a new round). */
void fx_gen2_reset(void);
/* Ages the effects in flight by dt milliseconds. */
void fx_gen2_age(float dt_ms);

/* A shot in flight this frame: draws effect `id` at its head p, along dir,
 * `age_ms` after it was fired (call between fx_gen2_draw calls; drawn by
 * the next fx_gen2_draw). */
void fx_gen2_shot(int id, const float p[3], const float dir[3], float age_ms);

/* Draws the effects in flight and this frame's shots (after the solid
 * scene). eye: the camera position, world, y up. */
void fx_gen2_draw(const float eye[3]);

/* Pure helpers, kept apart for tests (tests/test_fx_gen2.c). */
/* AC2's three-key curve (0x194a50): `a` at frame 0, `k` at frame `kf`, `e`
 * at frame life - 1, linear between; kf = 0: no key, straight from a to
 * e (records such as the bazooka's muzzle smoke 0xae only make sense so). */
float fx_gen2_curve(float a, float k, float e, int kf, int frame, int life);
/* Which picture of a flipbook of `count` models shows at `frame` of `life`. */
int   fx_gen2_picture(int count, int frame, int life);

#endif
