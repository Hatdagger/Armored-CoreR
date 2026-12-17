/* Weapon effects: muzzle flashes, tracers, missile flames and smoke trails,
 * hits, explosions and a destroyed AC's blast, drawn with Master of Arena's
 * own effect pictures (RTIM 61, exported by acr-import to <import>/fx/;
 * docs/research/gen1-effects.md).
 *
 * Presentation only, like the camera and HUD: it watches the fight's shots
 * and AP from outside and never changes them, so replays, rollback and
 * spectators see the same fight whatever is drawn. Boosting and the blade
 * are watched the same way: the booster's flame and ignition flash, and the
 * blade's beam with its slash trail. A shot appearing is a
 * muzzle flash, a shot ending is a hit (on an AC, a wall, or nothing when it
 * ran out of range; which one is the fight's own note,
 * acr_gen1_battle_shot_end, never a guess), and AP reaching zero is the
 * AC's blast. */
#ifndef ACR_FX_H
#define ACR_FX_H

#include <stdint.h>

#include "../../gen1/acr_gen1_battle.h"
#include "../../render/acr_light.h"
#include "../../render/acr_render.h"

/* Fighters (bit k) whose wreck keeps the no-AP smoke and sparks once down
 * (our missions' squad); 0 none. Shown whatever GRAPHICS > DAMAGE SMOKE says. */
void fx_set_down_smoke(unsigned fighter_bits);

/* Our own missions' blowing sand (mission file `dust = true`), in the
 * stage's haze colour; 0 stops new clouds. */
void fx_set_wind_dust(int on, const uint8_t rgb[3]);

/* Loads the effect pictures (once); without them effects draw as plain
 * glows. 1 when the pictures were found. */
int  fx_load(const char *import_dir);

/* The HUD's weapon names (RIFLE, MACHINE GUN, ...) for a fighter's weapon
 * slots, in the fight's order: they pick how each weapon's shots look. The
 * names are kept by pointer; call again when a build changes. */
void fx_set_weapons(int fighter, const char (*types)[24], int count);

/* How one weapon's shots look and hit, read by acr-import from the disc's
 * shot tables (the part files: shot_family ... hit_flash; ACG1PLUS
 * weapon-map.md; docs/feel/projectiles.md). family < 0: an older import
 * without them, drawn by the weapon's type as before. */
enum { FX_FAM_NONE = -1, FX_FAM_STREAK = 0, FX_FAM_BILLBOARD = 1, FX_FAM_MODEL = 2, FX_FAM_ENERGY = 3,
       FX_FAM_DISPENSER = 4, FX_FAM_MINE = 5 };
typedef struct fx_look {
    int8_t   family;
    uint16_t sprite;          /* effect atlas index (fx/sprites.txt) */
    uint16_t model;           /* C shots and timed shells: their effect model (fx/model-NN.txt) */
    uint8_t  tint[3];         /* streaks: RGB, 128 = 1.0 (0,0,0: the atlas colour) */
    uint16_t width;           /* streak half-width / billboard size, world units */
    uint16_t trail;           /* streaks: ticks the tail waits at the muzzle */
    uint16_t glow, glow_size; /* B: trailing glow sprite and size (0 none) */
    uint8_t  glow_tint[3];
    uint32_t hit_flash;       /* impact flash word (0x8008B60C); 0 = by type */
    uint8_t  hit_sparks;      /* B: a spark burst instead of the flash */
    /* C model shots and timed shells (ACG1PLUS mapping/weapon-effects.md
     * 2, 3): the light they cast in flight (C +0x0C strength, +0x10 RGB;
     * drawn as a glow, there is no per-area light here), the explosion
     * model on impact (C +0x17: 0 the big one, 5 the medium one, 255 none)
     * or, without one, a white flare (C +0x18 x 64; 0 none), and whether
     * it is a timed shell (burst: three fireballs, three ticks apart). */
    uint16_t light;
    uint8_t  light_tint[3];
    uint8_t  blast;
    uint16_t flare;
    uint8_t  timed;
    uint32_t debris;          /* debris word (0x8008C164): chips cut off an AC it hits; 0 none */
} fx_look;

/* The colours a fighter's chips come off in (its paint: up to 4 RGB,
 * 0..255); n = 0 a neutral grey. */
void fx_set_chip_colours(int fighter, const uint8_t rgb[][3], int n);

/* The looks of a fighter's weapons, in the fight's order (kept by pointer;
 * call again when a build changes). NULL: by type only. */
void fx_set_looks(int fighter, const fx_look *looks, int count);
/* Enemy ACs' record weapons (demo_units.c load_enemy_acs): record r's slot
 * k at [r x 3 + k], the look of the player part whose shot it fires. NULL:
 * none (their shots drawn with the stand-in). */
void fx_set_eac_looks(const fx_look *looks, int count);

/* Where a fighter's booster nozzles and blade arm are as drawn this frame
 * (world units, y up), from the posed model; the draw sets it before
 * fx_draw. Without one (no model) the effects go on a stand-in spot. */
typedef struct fx_rig {
    int   nozzles;            /* 0: no booster drawn */
    float nozzle[4][3];
    float back[3];            /* the AC's backward, flat */
    int   blade_ok;
    float blade_root[3], blade_tip[3];   /* the blade arm's shoulder and hand */
    uint8_t flame[3], beam[3];            /* the booster's flame and the blade's beam colour (fx_part_colour) */
} fx_rig;

/* The flame colour of a booster and the beam colour of a blade, by part
 * name (any disc). PLACEHOLDERS, not yet read from the game: to check in
 * play (user, 2026-11-27). Unknown parts get the default orange / blue. */
void fx_part_colour(const char *booster, const char *blade, uint8_t flame[3], uint8_t beam[3]);
void fx_set_rig(int fighter, const fx_rig *rig);
/* [Gen2] An AC2 extension booster burning on fighter `fighter` this frame
 * (acr_gen2_ext.h): 0 none, 1 the back booster (its pods blow forward and
 * push the AC back), 2 the dive booster (they blow up). Its two shoulder
 * pods are placed from the AC's place and facing, as acr-import puts them
 * (the arms' extension markers, about 2.9 m out, 9 m up). */
void fx_set_ext_flame(int fighter, int kind);

/* Forget every shot seen and every effect in flight (a new round). */
void fx_reset(void);

/* Once a frame, after the fight has stepped: spawns effects for what
 * changed and ages the ones in flight. `now_ns` is a steady clock. */
void fx_update(const acr_gen1_battle *b, uint64_t now_ns);

/* Draws the shots and effects into the current 3D view (after the solid
 * scene and the stage's see-through faces). `eye` is the camera position
 * and `fwd` the way it looks, both in the drawn world (y up). */
void fx_draw(const acr_gen1_battle *b, const float eye[3], const float fwd[3]);

/* FLASH LIGHTS (SETTINGS > GRAPHICS, 2026-12-07; docs/GRAPHICS.md): the
 * flashes, fireballs and glows on screen as points of light (world, y up),
 * the strongest `max` (at most FX_LIGHTS_MAX). rgb is 0..1 at the centre,
 * fading to nothing at `radius`. */
#define FX_LIGHTS_MAX 16
typedef struct fx_light { float p[3], radius, rgb[3]; } fx_light;
int  fx_lights(fx_light *out, int max);
/* Adds those lights' sum at `at` to `l` as one more directional light (and
 * a little ambient): nothing when `l` has no free slot or none reach. */
void fx_light_ac(acr_lighting *l, const float at[3], const fx_light *lights, int n);
/* GLOW (SETTINGS > GRAPHICS, 2026-12-07): 1 draws a soft halo round each
 * glowing effect (flashes, fireballs, energy shots, boost flames). */
void fx_set_glow(int on);
/* SHADOWS (SETTINGS > GRAPHICS, 2026-12-07): 1 leaves out the round shadow
 * under each AC (main.c draws one in the AC's shape instead). */
void fx_set_ac_shadows(int on);
/* CONTRAILS (SETTINGS > GRAPHICS, 2026-12-07): 1 lets ACs boosting in the
 * air, high and fast, leave white trails from their nozzles. main.c passes
 * it only on blue-sky stages (demo_stage_blue_sky). */
void fx_set_contrails(int on);
/* 1 on desert stages (demo_stage_desert; owner 2026-12-08): missile and
 * rocket trails, and CONTRAILS when that row is on, are black smoke puffs
 * instead of white lines and grey smoke. */
void fx_set_desert(int on);
/* LANDING DUST (SETTINGS > GRAPHICS, 2026-12-07): 1 kicks up a ring of
 * dust where an AC lands, bigger the harder it lands; in water (the
 * stage's "flag 1" surfaces) a splash at the water's surface instead. */
void fx_set_landing_dust(int on);
/* BOOST DUST (SETTINGS > GRAPHICS, 2026-12-07): 1 leaves dust behind an
 * AC boosting along the ground (spray in water) and throws sparks from
 * its feet while it skids to a stop after a ground boost. */
void fx_set_boost_dust(int on);
/* DAMAGE SMOKE (SETTINGS > GRAPHICS, 2026-12-07): 1 lets an AC below half
 * its AP trail grey smoke from its body, thicker and darker the lower it
 * gets, with the odd spark near the end. */
void fx_set_damage_smoke(int on);
/* Wrecks that smoke and spark for the whole fight (our own missions'
 * "wrecked" placements, acr_gen1_custom.h): the DAMAGE SMOKE look at its
 * worst, at each point (engine world, y up). Shown whatever DAMAGE SMOKE
 * says: it is part of the mission's scene. Each point is x, y, z and the
 * wreck's height, which sizes the puffs. 0 points: none. */
void fx_set_wreck_points(const float (*pts)[4], int n);
/* WATER SPLASHES (SETTINGS > GRAPHICS, 2026-12-07): 1 splashes the water
 * at each step of an AC walking in it (as the disc's footsteps do) and
 * where a shot meets the water. */
void fx_set_water_splashes(int on);
/* MORE FIGHT EFFECTS (2026-12-17, with GRAPHICS > VISUALS; docs/GRAPHICS.md):
 * 1 adds embers out of fireballs, sparks and grit where rounds land, gun
 * smoke at the barrel, a shock ring, flying plating and a burning wreck
 * when an AC goes down, wreckage and smoke from destroyed mission units.
 * Not on the disc. */
void fx_set_more(int on);
/* HEAT HAZE (SETTINGS > GRAPHICS, 2026-12-08): the spots where hot air
 * shimmers this frame, for acr_render_haze: behind each burning booster
 * (fading in as it lights, lingering a moment after it stops) and at the
 * barrel of each energy weapon just fired (rising and fading in about half
 * a second). Watched whatever the row says, like every effect; main.c
 * draws them only with the row on. Returns how many (at most `max`). */
int fx_haze(const acr_gen1_battle *b, acr_haze *out, int max);

#endif
