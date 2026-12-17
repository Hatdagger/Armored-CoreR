/* Gen 2 in a Gen 1 fight: an Armored Core 2 AC that moves by AC2's own rules
 * (acr_gen2_move.h, 60 frames a second) inside the Gen 1 battle, which steps
 * at its own rate and owns everything else (hits, AP, the AI, the HUD).
 *
 * Each Gen 1 step the link:
 *  - turns the fighter's Gen 1 controls into AC2 buttons (the AI's included),
 *  - runs as many AC2 frames as that step's share of a second holds,
 *  - keeps the AC2 body on the stage: the floor under it from the Gen 1 floor
 *    probe, walls and ceilings from the Gen 1 stage move (the game's own box),
 *  - and writes the result back into the Gen 1 AC as its position and facing,
 *    so hits, lock-on and the camera follow the Gen 2 body.
 *
 * Units and axes (docs/research/gen2-movement.md, "Scale"): 1 AC2 unit = 1 m =
 * 20.875 Gen 1 world units = 1,336 Gen 1 sim units (1/64 world). Both games
 * have y down. Gen 1 faces (sin, cos) at its yaw; AC2 faces -z at yaw 0 with
 * +x on its left, which is the same picture turned half round: Gen 1 x, z =
 * -(AC2 x, z), and the yaws (both growing to the right) are the same angle.
 *
 * Gen 2 PR (project "Gen 2 Research"). */
#ifndef ACR_GEN2_LINK_H
#define ACR_GEN2_LINK_H

#include <stdint.h>

#include "acr_gen2_move.h"
#include "acr_gen1_sim.h"
#include "acr_gen1_stage.h"

#define ACR_GEN2_WORLD_PER_UNIT 20.875f                 /* Gen 1 world units in one AC2 unit */
#define ACR_GEN2_SIM_PER_UNIT   (ACR_GEN2_WORLD_PER_UNIT * 64.0f)

typedef struct acr_gen2_link {
    acr_gen2_ac    ac;
    acr_gen2_stats stats;
    acr_gen2_gait  gait;
    const acr_gen2_tuning *tuning;
    int32_t frame_acc;      /* AC2 frames owed, in 1/rate parts */
    int32_t last_x, last_y, last_z;   /* where the link last put the Gen 1 AC */
    uint8_t synced;
    uint8_t ob_pending;     /* overboost pressed, not yet given to an AC2 frame */
    uint8_t blade_pending;  /* blade pressed, not yet given to an AC2 frame */
    int32_t frames;         /* AC2 frames run since the last sync */
    float   ground_y;       /* the floor under the body at the last AC2 frame (AC2 units) */
    /* [Gen2] for AC2's own AI (acr_gen2_ai_link.c), from the build */
    uint8_t pilot_kind, ai_left_kind, ai_arms_type, ai_ext_kind;
    uint8_t ext_pending;    /* [Gen2] L3 pressed, not yet given to an AC2 frame */
    /* [Gen2] the player's view tilt by AC2's rules (acr_gen2_link_look) */
    int32_t step_frames;    /* AC2 frames the last acr_gen2_link_step ran */
    float   pitch, pitch_speed;   /* radians (+ = up) and radians a frame (unit +0x30 / +0x40) */
    float   pitch_from;     /* the tilt when it was last levelled (eased out on screen) */
    int32_t look_hold;      /* frames the levelled view holds (unit +0x24) */
    int8_t  look_prev;      /* the tilt buttons last frame */
    uint8_t look_ok;        /* pitch taken from the Gen 1 AC */
} acr_gen2_link;

/* AC2's view tilt (0x13e9d0; constants 0x4299c8): a held LOOK UP or DOWN
 * speeds the tilt up 0.00136 rad a frame to 0.027 (93 degrees a second),
 * let go it stops at 0.009 a frame; limits +-1.1781 rad (67.5 degrees).
 * Both at once level the view and hold it there for 27 frames unless one is
 * pressed again. */
#define ACR_GEN2_LOOK_ACCEL 0.00136f
#define ACR_GEN2_LOOK_BRAKE 0.009f
#define ACR_GEN2_LOOK_TOP   0.027f
#define ACR_GEN2_LOOK_LIMIT 1.1781f
#define ACR_GEN2_LOOK_HOLD  27

/* The Armored Core 2 test AC (ZCX-F/ROOK, ZAN-414/SLA, ELN-STVM; the
 * "heavy two legs, test AC parts" build of the compile tests). */
extern const acr_gen2_build acr_gen2_test_build;
/* Its gait if the motion set is not to hand: B 453, heavy humanoid legs
 * group, core 0 arms 0 (gen2-movement.md, "Walking": 30 units in 64 frames). */
extern const acr_gen2_gait acr_gen2_test_gait;

void acr_gen2_link_init(acr_gen2_link *l, const acr_gen2_tuning *t, const acr_gen2_build *b,
                        const acr_gen2_gait *g);
/* Drops the body where the Gen 1 AC stands (spawn, round start, a teleport). */
void acr_gen2_link_sync(acr_gen2_link *l, const acr_gen1_ac *g1);

/* The AC2 buttons for a Gen 1 pilot's controls. */
acr_gen2_input acr_gen2_link_input(const acr_gen1_input *in, int overboost);

/* One Gen 1 step (in->overboost: pressed this step; it reaches the next
 * AC2 frame only) of step_rate a second: runs the AC2 frames it holds and
 * writes the body into *g1 (position, facing, the shown copies; velocity 0
 * so the Gen 1 rules leave it where it is). stage may be NULL: a flat floor
 * at 0, walls at +-arena_half world units. Re-syncs first if something else
 * moved the Gen 1 AC (more than a metre from where the link put it). */
void acr_gen2_link_step(acr_gen2_link *l, acr_gen1_ac *g1, const acr_gen2_input *in, int step_rate,
                        const acr_gen1_stage *stage, int32_t arena_half);

/* After acr_gen2_link_step: the view tilt for the AC2 frames that step ran
 * (look: Gen 1's in.look, 1 up, -1 down, 2 both, 0 none), written into the
 * Gen 1 AC's pitch. The caller gives Gen 1's own tilt no look input then. */
void acr_gen2_link_look(acr_gen2_link *l, acr_gen1_ac *g1, int look);

/* The AI pilot's overboost (Gen 1 pilots have no button for it). 1 = press
 * the button this step: to light it when the target is far (beyond
 * ACR_GEN2_AI_OB_FAR metres), the pilot is going forward and the energy is
 * near full; to put it out again when the target is close (within
 * ACR_GEN2_AI_OB_NEAR) or the energy is low. Never while it is charging
 * (a press would call the charge off) or after it ran dry. dist_m: to the
 * target, metres; forward: the pilot is moving forward this step. */
#define ACR_GEN2_AI_OB_FAR  250.0f
#define ACR_GEN2_AI_OB_NEAR 100.0f
int acr_gen2_link_ai_overboost(const acr_gen2_link *l, float dist_m, int forward);

/* [Gen2] The AI pilot's shield (2026-12-10). AC2's own pilots' shield
 * rule is not decoded, so this is ACR's: raise it when the target is
 * nearer than ACR_GEN2_AI_SHIELD_NEAR metres with at least half the energy
 * left; lower it past ACR_GEN2_AI_SHIELD_FAR or below a quarter. 1 = press
 * the left-arm button now. 0 without a shield. */
#define ACR_GEN2_AI_SHIELD_NEAR 150.0f
#define ACR_GEN2_AI_SHIELD_FAR  220.0f
int acr_gen2_link_ai_shield(const acr_gen2_link *l, float dist_m);

/* The blade (gen2-movement.md, "The blade"). The battle owns the swing's
 * hit; the AC2 body owns its movement: the wind-up, the lunge at 3 m a
 * frame (648 km/h) and the air slash's flight at the target. So a swing
 * starts in both or in neither: the caller asks blade_ready before letting
 * the Gen 1 battle start one, then presses in->blade for the AC2 body on
 * the step it started. in->target = the locked target (acr_gen2_link_target),
 * NULL for none; it must live until acr_gen2_link_step returns. */
int acr_gen2_link_blade_ready(const acr_gen2_link *l);
#define ACR_GEN2_GEN1_HEIGHT_M (212.0f / ACR_GEN2_WORLD_PER_UNIT)   /* a Gen 1 AC, feet to top */
#define ACR_GEN2_GEN1_RADIUS_M (100.0f / ACR_GEN2_WORLD_PER_UNIT)   /* its body (a two-legged hit cylinder) */
void acr_gen2_link_target(acr_gen2_target *out, const acr_gen1_ac *g1);

/* For the test HUD: speed in km/h as AC2's HUD shows it. */
float acr_gen2_link_kmh(const acr_gen2_link *l);

#endif
