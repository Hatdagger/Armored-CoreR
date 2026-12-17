/* Gen 2 AC movement: one step per Armored Core 2 frame (60 a second), by the
 * game's own rules. Read from the AC state code in SLUS_200.14 (state tables
 * 0x3c8020 / 0x3c8368 / 0x3c86d8, per-frame update 0x139050); the rules,
 * numbers and what is still unconfirmed are in docs/research/gen2-movement.md.
 *
 * What is here: standing, walking, turning, ground boost and its slide,
 * jumping, flying, landing, overboost, energy and the laser blade's swing
 * (the ground lunge, the air slash's homing flight, the recovery), for all
 * four leg kinds, on a ground plane the caller supplies. What is not:
 * kneeling to fire, hit reactions, the blade's hit itself, walls (the
 * battle and the stage own those).
 *
 * Axes are the game's: y points down (up is negative, the ground at
 * ground_y), an AC at yaw 0 faces -z, +x is its left. Units as in
 * acr_gen2_compile.h. */
#ifndef ACR_GEN2_MOVE_H
#define ACR_GEN2_MOVE_H

#include <stdint.h>

#include "acr_gen2_compile.h"

/* The game's own state numbers (the ones this module uses). */
enum {
    ACR_GEN2_ST_STAND = 0,
    ACR_GEN2_ST_WALK_START = 1,
    ACR_GEN2_ST_WALK = 3,
    ACR_GEN2_ST_TURN = 4,
    ACR_GEN2_ST_DASH = 5,        /* ground boost */
    ACR_GEN2_ST_BRAKE = 6,       /* the slide after a ground boost */
    ACR_GEN2_ST_CROUCH = 7,      /* jump take-off */
    ACR_GEN2_ST_AIR = 8,
    ACR_GEN2_ST_LAND = 9,
    ACR_GEN2_ST_HARD_LAND = 10,
    ACR_GEN2_ST_BLADE = 11,      /* ground swing: wind-up, lunge (0x13c708) */
    ACR_GEN2_ST_BLADE_END = 12,  /* after a swing: 8 frames locked, back to standing by 40 (0x13cc30) */
    ACR_GEN2_ST_AIR_BLADE = 13,  /* air slash: flies at the target (0x13cc90) */
    ACR_GEN2_ST_OVERBOOST = 16
};

/* Directions as the game numbers them (0x13fa68); 8 = none held. */
enum {
    ACR_GEN2_DIR_FWD = 0, ACR_GEN2_DIR_FWD_L = 1, ACR_GEN2_DIR_FWD_R = 2,
    ACR_GEN2_DIR_L = 3, ACR_GEN2_DIR_R = 4,
    ACR_GEN2_DIR_BACK = 5, ACR_GEN2_DIR_BACK_L = 6, ACR_GEN2_DIR_BACK_R = 7,
    ACR_GEN2_DIR_NONE = 8
};

/* What the AC has locked (unit +0x130), for the blade's homing. Game axes
 * and units; position = the feet. */
typedef struct acr_gen2_target {
    float x, y, z;
    float height;           /* its height (unit +0xc30 of an AC2 AC) */
    float radius;           /* its body's radius (unit +0xc34 of an AC2 AC: 7) */
} acr_gen2_target;

typedef struct acr_gen2_input {
    uint8_t forward, back, left, right;   /* move and strafe */
    int8_t  turn;                         /* +1 / -1: the game's two turn buttons */
    uint8_t turn_amount;                  /* ACR's analog turn (right stick, mouse aim): 1-127 caps the
                                           * turn speed at (amount / 127)^1.5 of the legs' own, as Gen 1's
                                           * Dual Analog does; 0 = full (AC2's buttons) */
    uint8_t boost;                        /* booster button held */
    uint8_t overboost;                    /* overboost button pressed this frame */
    uint8_t blade;                        /* left-arm (blade) button pressed this frame; with a
                                           * shield: raise / lower it */
    const acr_gen2_target *target;        /* the locked target, NULL none */
    uint8_t extension;                    /* [Gen2] L3 (extension) pressed this frame */
} acr_gen2_input;

/* What the AC's motion set (AC2 B 421-492) decides: two-legged ACs walk at
 * the speed their walk clips are authored at, and several states wait for a
 * clip to end. tools/gen2/movement.py --walk lists all 72 sets. */
typedef struct acr_gen2_gait {
    float   walk_speed[8];          /* walk loop: units a frame, by direction */
    float   walk_start_dist[8];     /* walk start: units covered over the clip */
    uint8_t walk_start_frames[8];
    uint8_t crouch_frames;          /* motion 35: jump take-off */
    uint8_t land_frames;            /* motion 38 */
    uint8_t hard_land_frames;       /* motion 51 */
    uint8_t blade_frames[4];        /* motions 49, 66 (ground swing, second swing), 50, 67 (air) */
} acr_gen2_gait;

typedef struct acr_gen2_ac {
    float   x, y, z;
    float   vx, vy, vz;
    float   yaw, yaw_speed;
    int32_t energy;
    uint8_t charging;       /* ran dry: no boosting until the bar is full */
    uint8_t state, substate;
    uint8_t pending;        /* a state queued for when the current one ends (unit +0xce2) */
    int32_t state_frame;
    uint8_t move_dir;       /* direction the walk / boost is going */
    int32_t dash_idle;      /* ground boost: frames with no direction held */
    int32_t dash_coast;     /* ground boost: frames since it was let go */
    int32_t ob_charge;      /* overboost: frames since the press while the core opens and charges
                             * (task +0xd0 phases 1-2), 0 = not charging */
    int32_t ob_close;       /* overboost: frames left while the core closes after one (phase 4);
                             * the button does nothing until then */
    float   speed_shown;    /* the HUD's smoothed speed (x 216 = km/h) */
    int32_t blade_wait;     /* frames before the next swing may start (unit +0xc82) */
    int32_t motion_frame;   /* frames into the swing's motion (unit +0xc48 -> +0x1bc) */
    uint8_t blade_second;   /* this is the second swing of a pair (unit +0xd08) */
    uint8_t blade_motion;   /* the swing's motion: 49, 66, 50 or 67 (unit +0xd0c) */
    float   aim_prev[3];    /* the target's middle last frame: its velocity (unit +0x160) */
    uint8_t aim_prev_ok;
    uint8_t events;         /* scratch: this frame's inputs may change the state */
    uint8_t changed;        /* scratch: the state or substate changed this frame */
    uint8_t shield_up;      /* [Gen2] a left-arm shield is raised (unit +0x19) */
    /* [Gen2] 2026-12-17: the extension (unit +0x1860; acr_gen2_ext_*) */
    uint8_t ext_on;         /* +0x1860: switched on (a booster: while it burns) */
    uint8_t ext_handler;    /* the running handler (+0x16C), ACR_GEN2_EXTH_* */
    uint8_t ext_armed;      /* relation missiles fire with the next missile launch (+0xD54);
                             * an interceptor looks for missiles (+0xD58) */
    uint8_t ext_flame;      /* a booster burned this frame (unit +0x16 bit 0x40) */
    uint8_t ext_side;       /* an interceptor's pod that shoots next (+0x1870) */
    uint8_t ext_turn;       /* the interceptor's every-other-look counter (unit +0xC97) */
    int16_t ext_step, ext_count;   /* +0x1868, +0x186A */
    uint16_t ext_ammo;      /* the extension weapon's rounds (unit +0xAC8) */
    /* [Gen2] 2026-12-17, for the drawn model's motion (gen2_ac.c): what this
     * frame's buttons held, as AC2's state frame handlers see them. */
    uint8_t held_dir;       /* acr_gen2_dir of this frame's input, 8 = none */
    int8_t  held_turn;      /* +1 right, -1 left, 0 none */
    uint8_t held_boost;     /* the booster held and not charging */
    uint8_t jump_rise;      /* the jump's own rise plays (unit +0xd00, 0x13c0d0): set by the
                             * squat's take-off, cleared once anything else picks the air motion */
} acr_gen2_ac;

/* [Gen2] Extension handlers (the function at +0x16C). */
enum {
    ACR_GEN2_EXTH_IDLE = 0,     /* nothing running */
    ACR_GEN2_EXTH_UNFOLD,       /* 0x1425B8: the pods open, then READY */
    ACR_GEN2_EXTH_BOOST,        /* 0x1427B8: a back or dive booster burns */
    ACR_GEN2_EXTH_OFF,          /* 0x142738: the boost is over: off */
    ACR_GEN2_EXTH_READY,        /* 0x142900 / 0x142A98: arms the relation missiles or the interceptor */
    ACR_GEN2_EXTH_RELOAD        /* 0x142928: relation missiles reloading */
};

#define ACR_GEN2_KMH_PER_SPEED 216.0f   /* HUD: speed x 60 x 60 x 60 x 10 / 1000, shown / 10 */
/* Overboost (task at unit +0xd0, 0x141b20; phases 0x3c7ff0): the press opens
 * the core (motion 62 blended in over 10 frames), then 90 frames of charge,
 * then ignition; once it ends the core closes (motion 0 over 60 frames) and a
 * press does nothing until it has. A press while charging does nothing. */
#define ACR_GEN2_OB_OPEN_FRAMES   10
#define ACR_GEN2_OB_CHARGE_FRAMES 90
#define ACR_GEN2_OB_CLOSE_FRAMES  60
#define ACR_GEN2_OB_IGNITE_FRAMES (ACR_GEN2_OB_OPEN_FRAMES + 2 + ACR_GEN2_OB_CHARGE_FRAMES)   /* press to ignition, the press frame being 1 */
#define ACR_GEN2_BLADE_SPD0 3.0f        /* the ground lunge's speed, every AC (compiled +0x480) */
#define ACR_GEN2_BLADE_BRK  0.3f        /* its braking once let go (compiled +0x484) */
#define ACR_GEN2_AC_RADIUS  7.0f        /* every AC2 AC's radius (unit +0xc34, 0x141568) */
#define ACR_GEN2_AC_HEIGHT  10.2f       /* the test AC's height, metres (unit +0xc30 is per AC) */

/* [Gen2] The relation missiles just fired with a missile launch (the
 * battle launched them: 0x142958): disarm and reload (ext_reload frames). */
void acr_gen2_ext_fired(acr_gen2_ac *ac);

/* Can a swing start now (0x13fb38)? The blade's own rules: the AC has a
 * blade, is not charging, has more energy than a swing costs, the last
 * lunge's wait is over, and its state allows one. */
int acr_gen2_blade_ready(const acr_gen2_ac *ac, const acr_gen2_stats *s);

/* [Gen2] The left-arm button with a shield (0x13DCB0): raised, it lowers;
 * lowered, it is raised if the AC is not charging, no blade wait runs and
 * there is more energy than a frame of its drain. Nothing without a shield. */
void acr_gen2_shield_press(acr_gen2_ac *ac, const acr_gen2_stats *s);

/* A full-energy AC standing at the origin. */
void acr_gen2_move_init(acr_gen2_ac *ac, const acr_gen2_stats *s);

/* One frame. ground_y is the height of the ground under the AC. */
void acr_gen2_move_step(acr_gen2_ac *ac, const acr_gen2_tuning *t, const acr_gen2_stats *s,
                        const acr_gen2_gait *g, const acr_gen2_input *in, float ground_y);

/* The direction number for an input (0x13fa68). */
int acr_gen2_dir(const acr_gen2_input *in);

#endif
