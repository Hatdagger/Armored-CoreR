/* Gen 1 AC movement. The game's rules run once per Gen 1 tick (22 a second),
 * integer only, so every machine runs the same match and every step rate
 * moves exactly like the game in real time. Rules and numbers:
 * docs/research/gen1-movement.md.
 *
 * At faster step rates (def step_rate / gen1_rate) the ticks fall between
 * steps; the AC's game state (x, y, z, yaw ...) changes only at a tick, and
 * the shown state (sx, sy, sz, syaw) slides from the tick before to the
 * latest one, for drawing.
 *
 * Units: position in 1/64 world units (y up is negative, ground at 0),
 * speeds in 1/64 world units per tick, facing 0..4095 for a full turn. */
#ifndef ACR_GEN1_SIM_H
#define ACR_GEN1_SIM_H

#include <stdint.h>

#include "acr_gen1_stage.h"

#include "acr_gen1_anim.h"
#include "acr_gen1_compile.h"

/* Animations the movement uses (Master of Arena numbering). */
enum {
    ACR_GEN1_ANIM_IDLE = 0,
    ACR_GEN1_ANIM_WALK_START = 1, ACR_GEN1_ANIM_WALK = 2,
    /* The diagonals (gen1-models.md "Which pose"): forward-left 3/4,
     * forward-right 5/6, back-left 16/17, back-right 18/19. */
    ACR_GEN1_ANIM_FWD_L_START = 3, ACR_GEN1_ANIM_FWD_L = 4,
    ACR_GEN1_ANIM_FWD_R_START = 5, ACR_GEN1_ANIM_FWD_R = 6,
    ACR_GEN1_ANIM_BACK_L_START = 16, ACR_GEN1_ANIM_BACK_L = 17,
    ACR_GEN1_ANIM_BACK_R_START = 18, ACR_GEN1_ANIM_BACK_R = 19,
    ACR_GEN1_ANIM_STRAFE_L_START = 8, ACR_GEN1_ANIM_STRAFE_L = 9,
    ACR_GEN1_ANIM_STRAFE_R_START = 11, ACR_GEN1_ANIM_STRAFE_R = 12,
    ACR_GEN1_ANIM_BACK_START = 14, ACR_GEN1_ANIM_BACK = 15,
    ACR_GEN1_ANIM_JUMP = 22,
    ACR_GEN1_ANIM_LAND_SOFT = 23,   /* landing state 0x60: touchdown below ACR_GEN1_LAND_HARD_VY */
    ACR_GEN1_ANIM_LAND = 36,        /* landing state 0x61: the kneel after a hard touchdown */
    ACR_GEN1_ANIM_KNEEL = 45,       /* cannon stance (46 the right back slot: same length on all but 4 sets) */
    ACR_GEN1_ANIM_COUNT = 64
};

typedef struct acr_gen1_input {
    int8_t  move;     /* +1 forward, -1 back */
    int8_t  turn;     /* +1 right, -1 left */
    int8_t  strafe;   /* +1 right, -1 left */
    uint8_t boost;    /* booster button */
    uint8_t boost_tapped; /* let go and pressed again since the last step (a quick tap) */
    int8_t  look;     /* +1 tilt the view up (L2), -1 down (R2), 2 both: back to level */
    uint8_t crouch;   /* crouched in the cannon stance (VS 0x8007E3E0): crouch turn rates,
                         sliding to a stop, no walking or boosting */
    /* Blade swing (set by the battle): 0 none, else the swing's tick + 1.
     * The swing handler (VS 0x8007EB48) replaces the movement rules: no
     * steering, rising or gravity. A ground swing drops the AC's own
     * velocity (ticks 0-6 are root motion only, tick 7 replaces it: PP
     * 0x8007CAF8, ACG1PLUS mapping/blade.md 4c); the lunge itself, with
     * the forward-held push, is moved by the battle. */
    uint8_t swing;
    uint8_t swing_fwd;
    uint8_t swing_boost;  /* air slash: boost held (drains as a rise) */
    /* The swing is an air slash (VS 0x8007F264): the battle sets the
     * velocity each tick (acr_gen1_battle.h, "Air slash"); the sim keeps it
     * and adds no gravity. */
    uint8_t swing_air;
    /* Hit stun on the ground (set by the battle; VS 0x8007FECC): the
     * velocity, the hit's push included, is kept as it is. */
    uint8_t stun;
    /* Modern controls only (SP-MODERN; always 0 with the original pad): */
    uint8_t cruise;   /* the boost toggle is on: the only ground boost, faster than walking
                         (ACR_GEN1_CRUISE_PCT); also lets the booster rise */
    uint8_t quick;    /* quick boost pressed this step */
    uint8_t modern;   /* SP-MODERN is fitted (set by the battle, never sent): the booster
                         never boosts along the ground; it jumps, and rises only with the
                         toggle on (caterpillars: it always rises) */
    /* The sticks after shaping (src/core/acr_stick.h), -127..127: left x
     * (+ right), left y (+ forward), right x (+ right), right y (+ up).
     * Sent in the pad and stored in replays; 0 for a Classic pad. Nothing
     * in the sim reads them yet (Dual Analog, docs/DUAL-ANALOG.md, step 2). */
    int8_t  stick_lx, stick_ly, stick_rx, stick_ry;
    /* [Gen2] An AC2 pilot's OVER BOOST button, pressed this step (the Gen 1
     * rules never read it; online it is pad bit 18, acr_rollback.h). */
    uint8_t overboost;
} acr_gen1_input;

/* Modern controls' boosts (stand-ins, to tune in play):
 * - cruise: the toggled boost (L1), modern pilots' only ground boost. On the
 *   ground with a direction held it is a ground boost (coast, slide and the
 *   stage's "boosting" rules included) with a top speed of CRUISE_PCT of
 *   the AC's walking pace (CRUISE_HEAVY_PCT for four legs and caterpillars,
 *   def->cruise_pct; the walk animation's distance per tick; never above
 *   the ground boost's top speed) and CRUISE_DRAIN_PCT of a ground boost's
 *   cost. It starts at walking pace and cuts out when the AC runs dry (the
 *   platform also switches the toggle off then). Left on, it always
 *   drains, whatever the AC is doing: on the ground (standing, crouching
 *   for a jump, landing) at that rate, in the air (not rising) at
 *   CRUISE_AIR_DRAIN_PCT of it, and there it slows the fall
 *   (CRUISE_AIR_FALL_PCT of gravity and of the top fall speed).
 * - the booster (cross) with SP-MODERN: never a ground boost. Toggle off:
 *   a plain jump (the legs' take-off, no rise, no energy, as when drained),
 *   and a hop when pressed while sliding. Toggle on: jump and rise as
 *   normal. Caterpillars don't jump: their booster lifts off and rises
 *   either way.
 * - quick boost: a press with a direction held sets the AC's speed that way
 *   to its own top speed (ground boost top speed on the ground, air top
 *   speed in the air) for QUICK_TICKS ticks, then it slides as after any
 *   boost. Never faster than the AC's normal boost. It costs, at the press,
 *   all the energy a normal boost (from a stand, same accel and top speed,
 *   a ground boost's cost a tick) would use to cover the same distance;
 *   nothing drains or refills during the burst. Up to QUICK_CHAIN in a row
 *   (each pressed within QUICK_CHAIN_GAP ticks of the last burst's end;
 *   a press during a burst waits for its end), then QUICK_COOL ticks from
 *   the last press before the next.
 * - running dry (the booster lock, acr_gen1_ac.drained): no toggle and no
 *   quick boost until the bar is full again. */
#define ACR_GEN1_CRUISE_PCT       150   /* of walking pace: two legs and reverse joints */
#define ACR_GEN1_CRUISE_HEAVY_PCT 135   /* four legs and caterpillars */
#define ACR_GEN1_CRUISE_DRAIN_PCT 20    /* of a ground boost's cost */
#define ACR_GEN1_CRUISE_AIR_DRAIN_PCT 110 /* in the air: of the toggle's ground drain */
#define ACR_GEN1_CRUISE_AIR_FALL_PCT  90  /* in the air: gravity and top fall speed */
#define ACR_GEN1_MODERN_JUMP_PCT  50    /* SP-MODERN: the jump's take-off speed */
#define ACR_GEN1_MODERN_RISE_PCT  60    /* SP-MODERN: the rise's lift (acceleration and top speed) */
#define ACR_GEN1_MODERN_RISE_EN_PCT 125 /* SP-MODERN: the rise's energy cost */
#define ACR_GEN1_WALK_PACE        34    /* world units a tick when the AC has no walk track (measured 31-38) */
/* Ticks a ground boost keeps its full speed after it ends, before the slide
 * slows by the boost acceleration (measured 2-3; docs/feel/movement.md). */
#define ACR_GEN1_BOOST_COAST_TICKS 3
#define ACR_GEN1_QUICK_TICKS     4      /* ~0.18 s */
#define ACR_GEN1_QUICK_CHAIN     3
#define ACR_GEN1_QUICK_CHAIN_GAP 8      /* ~0.36 s */
#define ACR_GEN1_QUICK_COOL      16     /* ~0.7 s from the chain's last press */


/* View tilt, measured in the recomp (VS): L2 / R2 tilt the aim up / down
 * by up to ~66 degrees at ~80 degrees a second and it stays where it is let
 * go; L2+R2 together bring it back level in ~0.2 s. Facing units (4096 a
 * circle), per Gen 1 tick (22 a second). */
/* Landing (VS 0x8007BA68 touchdown, arena 0x8007D730 the same): a fall
 * speed below 4,481 (0x1181, 1/64 units a tick) is a soft landing (state
 * 0x60, animation 23): any direction or turn ends it at once (handler
 * 0x80084834), otherwise it plays out. 4,481 and over is the hard landing
 * (state 0x61, animation 36): it plays to the end, nothing cancels it
 * (0x80084C20). Both stop the AC dead: the landing states skip the
 * movement handlers. Lengths when the set has no such animation: */
#define ACR_GEN1_LAND_HARD_VY     4481
#define ACR_GEN1_LAND_SOFT_TICKS  8     /* animation 23, default AC (sets: 8, 9 or 12) */
#define ACR_GEN1_LAND_HARD_TICKS  16    /* animation 36, default AC (sets: 12, 16 or 20) */

#define ACR_GEN1_PITCH_MAX        751
#define ACR_GEN1_PITCH_RATE       41
#define ACR_GEN1_PITCH_LEVEL_RATE 170

/* Dual Analog (docs/DUAL-ANALOG.md): AC1's controls with the stick bytes of
 * acr_gen1_input scaling them. Used only when a stick byte is not 0 and the
 * pilot is not on modern controls, so the original pad, computer pilots
 * and replays without sticks play exactly as before. Never faster than AC1:
 * a full push is AC1's own speed. Stand-ins, to tune on a real DualShock.
 * - Walk / strafe: the walk animation (and the root motion it carries)
 *   plays at the left stick's length / 127 of its speed, linear, so the
 *   feet never slide; never slower than MOVE_MIN_PCT, so a step always
 *   ends. With no direction held the step under way finishes at full speed,
 *   as in AC1.
 * - Turn: the turn speed's cap is the legs' own times (right x / 127)^1.5,
 *   fine aim near the centre; the turn still builds up at the legs' rate.
 * - Look: up to LOOK_EDGE_PCT of the stick's travel the tilt speed grows
 *   from 0 to LOOK_PROP_PCT of AC1's; held past it, it ramps up to AC1's
 *   over LOOK_EDGE_TICKS game ticks. */
#define ACR_DUAL_MOVE_MIN_PCT     25
/* A stick length from this up walks at full speed: the stick shaping rounds
 * each axis down, so a full diagonal push comes out at about 125, not 127. */
#define ACR_DUAL_MOVE_FULL        124
#define ACR_DUAL_LOOK_PROP_PCT    60
#define ACR_DUAL_LOOK_EDGE_PCT    90
#define ACR_DUAL_LOOK_EDGE_TICKS  10

/* Everything fixed for one AC during a match. */
#define ACR_GEN1_SWING_CAP  0x1E00
#define ACR_GEN1_SWING_SLOW 0x500

/* Two-legged ground boost, as the game runs it (VS engine: pad decider
 * 0x80085180, state picker 0x8008389C, handler 0x8007F7BC; checked against
 * that code run in an emulator, docs/feel/two-legs.md):
 * - it starts from a walk: with the booster held when a walk step ends
 *   (a root-motion key), the AC boosts the way it was walking, starting at
 *   that step's pace. From a stand a direction and the booster walk first
 *   (the walk start's first step), then boost; they never jump;
 * - while the booster is held the stick steers it (eight directions).
 *   With the stick let go it keeps its line for GB_NO_DIR_TICKS, then
 *   slides, and the held booster does nothing more (no jump) until it is
 *   let go; a direction pressed during that slide boosts again;
 * - letting go of the booster: the boost carries on for GB_RELEASE_TICKS,
 *   the stick ignored, then slides. Pressing it again before the AC has
 *   stopped hops into the air at a quarter of the rise's top speed;
 * - the slide slows by the boost acceleration a tick and ends below
 *   GB_STOP on both axes;
 * - the move itself is loaded from the speed when the state is checked:
 *   every tick, or every other tick when two ticks of it fit in the
 *   per-axis limit, so the position runs a tick or two behind the speed,
 *   as in the game. The air moves the same way (air installer 0x8007B8B0).
 * acr_gen1_ac.gb holds the state. */
enum {
    ACR_GEN1_GB_NONE = 0,
    ACR_GEN1_GB_FWD, ACR_GEN1_GB_FWD_L, ACR_GEN1_GB_FWD_R, ACR_GEN1_GB_LEFT, ACR_GEN1_GB_RIGHT,
    ACR_GEN1_GB_BACK, ACR_GEN1_GB_BACK_L, ACR_GEN1_GB_BACK_R,   /* the game's states 0x30-0x37 */
    ACR_GEN1_GB_SLIDE,                                          /* 0x38 */
    ACR_GEN1_GB_HOP                                             /* wanted only: 0x40 from a boost */
};
#define ACR_GEN1_GB_NO_DIR_TICKS   5    /* player block +0x0A set to 5 (0x80085258) */
#define ACR_GEN1_GB_RELEASE_TICKS  6    /* ... and to -6 (0x80085350) */
#define ACR_GEN1_GB_STOP           21   /* |vx| and |vz| under 0x15 (0x80084DA0) */
#define ACR_GEN1_GB_TICKS          2    /* AC +0x70: ticks one loaded move may cover */

typedef struct acr_gen1_ac_def {
    acr_gen1_stats  stats;
    acr_gen1_motion motion;
    const acr_gen1_root_track *anim[ACR_GEN1_ANIM_COUNT];   /* NULL = missing */
    uint16_t landing_steps;   /* landing_guess only: the old stand-in's recovery at 5,000+ */
    /* Steps a second when the engine runs faster than Gen 1's 22 ticks a
     * second (step_rate, with gen1_rate = 22): the game's rules still run
     * 22 times a second, between steps. 0 / 0 = a tick every step. */
    uint16_t step_rate, gen1_rate;
    uint8_t  no_boost_hop;    /* caterpillars: re-pressing boost while sliding does not jump */
    uint8_t  no_jump;         /* caterpillars: no jump and no ground boost; the booster goes
                                 straight into the rising boost without a take-off kick */
    uint8_t  drive_walk;      /* four-legged and caterpillar legs: walking pushes the AC like
                                 the ground boost (VS 0x80085704), no root motion */
    uint8_t  cruise_pct;      /* the boost toggle's top speed, % of walking pace (0 = CRUISE_PCT) */
    /* Energy runs down but never over-discharges: it stops at 1 and the
     * AC is never "drained" (Nine-Ball, owner 2026-11-30). 0 = the game's rule. */
    uint8_t  no_overdrain;
    /* Rogue Arena's UNLIMITED ENERGY (acr_gen1_boon.h): the bar is full
     * after every tick, whatever it spent. 0 = the game's rule. */
    uint8_t  full_energy;
    /* Rogue Arena's LOW GRAVITY fight condition (acr_gen1_rogue_mod.h):
     * gravity and the top fall speed as % of the game's. 0 = the game's rule. */
    uint8_t  gravity_pct;
    /* Test: the old stand-in landing (no pause below a 2,000 fall, rising
     * to landing_steps at 5,000) instead of the game's soft / hard landing
     * (ACR_GEN1_LAND_HARD_VY). 0 = the game's rule. */
    uint8_t  landing_guess;
    /* The arena (NULL = the open test floor at y = 0): its floors carry the
     * AC, its walls stop it (acr_gen1_stage.h; step heights are stand-ins). */
    const acr_gen1_stage *stage;
} acr_gen1_ac_def;

/* Walking pace (1/64 world units a tick) from the walk animation, and the
 * boost toggle's top speed. */
int32_t acr_gen1_walk_pace(const acr_gen1_ac_def *def);
int32_t acr_gen1_cruise_top(const acr_gen1_ac_def *def);

/* Energy a quick boost costs on the ground (air = 0) or in the air (1). */
int32_t acr_gen1_quick_cost(const acr_gen1_ac_def *def, int air);

/* Step heights for stages without the game's collision (the simple
 * floor/wall stage), taken from the game's rules (game_stage_tick):
 * - down: the ground AC falls once the floor is 50 or more below its feet
 *   (VS 0x80083960, AC +0x2C - +0x0A >= 0x32);
 * - up: the game has no step-up height; the AC's box is pushed out of the
 *   nearest polygon (0x80078C4C), so a ledge lower than the AC's sideways
 *   push into it is climbed and a taller one is a wall. That push is at
 *   most one move step, cut to 75 a tick. */
#define ACR_GEN1_STEP_UP   75
#define ACR_GEN1_STEP_DOWN 50

enum { ACR_GEN1_GROUND, ACR_GEN1_CROUCH, ACR_GEN1_AIR, ACR_GEN1_LANDING };

typedef struct acr_gen1_ac {
    /* The game's state after the latest tick: what the rules and the fight use. */
    int32_t  x, y, z;
    int32_t  vx, vy, vz;
    uint16_t yaw;
    int16_t  turn_rate;        /* facing units per tick */
    int32_t  pitch_fine;       /* view tilt in 1/256 facing units, + = up (moves every step) */
    int16_t  pitch;            /* view tilt in facing units (pitch_fine >> 8) */
    uint16_t coast;            /* ticks left at full speed after a ground boost ends
                                  (four legs, caterpillars, modern controls) */
    /* Two-legged ground boost (see ACR_GEN1_GB_*). */
    uint8_t  gb;               /* ACR_GEN1_GB_NONE, a direction, or SLIDE */
    uint8_t  gb_want;          /* what the pad asks for at the next state check */
    int8_t   gb_count;         /* the game's counter (player block +0x0A): 5..0 no direction,
                                  -6..-1 booster let go */
    uint8_t  gb_held;          /* the booster is still held from a boost that ended with no
                                  direction (player block +0x18 bit 1): no jump until let go */
    uint8_t  gb_left;          /* ticks until the next state check */
    /* The loaded move, world units a tick: a ground boost's, and in the
     * air (every AC; there gb_left counts it too, 0 = nothing loaded). */
    int16_t  gb_mx, gb_my, gb_mz;
    int16_t  gb_my2;           /* the air: the second tick's drop when a two-tick move was
                                  cut at the floor (gb_cut) */
    uint8_t  gb_cut;           /* 1: cut, and the landing called at that load; 2: cut only */
    int32_t  gb_vy;            /* the air: the fall speed when the move was loaded */
    uint8_t  land_drift;       /* landing: ticks before its animation starts, the move loaded
                                  on arrival still playing and the AC still turning */
    uint8_t  air_dir;          /* in the air: the way the AC is pushing (an ACR_GEN1_GB_*
                                  direction or NONE), taken from the stick at each state check */
    uint8_t  turn_spot;        /* two legs: turning on the spot (the game's states 9 / 10):
                                  1 left, 2 right */
    uint8_t  liftoff;          /* in the air, the jump's take-off animation still carrying
                                  the AC (its last, rising frames): no steering, no gravity */
    int32_t  energy;
    uint8_t  drained;          /* ran out: no boosting until the bar is full again */
    uint8_t  boost_was_down;   /* booster button at the latest tick, to see a fresh press */
    uint8_t  boost_released;   /* let go of since the latest tick (a tap between ticks) */
    uint8_t  quick_ticks;      /* modern quick boost: ticks of burst left */
    uint8_t  quick_cool;       /* ticks until the next quick boost */
    uint8_t  quick_pending;    /* a quick boost pressed since the latest tick */
    uint8_t  quick_chain;      /* quick boosts in the current chain */
    uint8_t  quick_gap;        /* ticks since the chain's last burst ended */
    uint8_t  state;
    uint16_t timer;            /* landing: ticks left; take-off (CROUCH, liftoff): frames played */
    int32_t  vy_at_touchdown;  /* fall speed at the latest touchdown */
    uint16_t landing_pause;    /* ticks the latest landing lasts if not cut short (0: none) */
    uint8_t  landing_soft;     /* the landing is the soft one (state 0x60): a direction ends it */
    uint8_t  drive_lands;      /* four legs / caterpillars: soft landings so far (wraps). They
                                  never enter LANDING (no recovery), so the sound watches this */
    uint8_t  soft_stand;       /* standing after a soft landing that played out: until the next
                                  state check the booster alone does not jump (the state byte
                                  is still 0x60 there, pad decider 0x80085610) */
    uint8_t  anim;
    uint16_t anim_frame;
    uint16_t span_left;
    acr_gen1_stepper step[3];
    /* Dual Analog: the walk's share of a frame played so far (0..126 of
     * 127: a frame plays each time it passes 127), and how long the right
     * stick has been held at its edge for the look ramp (1/256 game ticks). */
    uint8_t  walk_acc;
    uint16_t look_hold;
    /* Dual Analog: how much of the coming frame's move the walk has made
     * already (x and z, 1/64 units), and the share of a frame the latest
     * tick played (127: a whole one), for drawing the pose. */
    int32_t  walk_done_x, walk_done_z;
    uint8_t  walk_last;
    /* Ticks between steps (acr_gen1_ac_step): counts toward the next tick
     * in gen1_rate units out of step_rate. */
    uint16_t phase;
    /* The tick before the latest one, and what to draw: shown = previous +
     * (latest - previous) x show_num / show_den. */
    int32_t  px, py, pz;
    uint16_t pyaw;
    int32_t  sx, sy, sz;
    uint16_t syaw;
    uint16_t show_num, show_den;
} acr_gen1_ac;

/* How far the shown state is from the previous tick to the latest, 0..1
 * (1 when a tick runs every step). */
float acr_gen1_tick_fraction(const acr_gen1_ac *ac);

/* The walking animation's frame to draw (fractional): the frames played,
 * moved back by what the latest tick played times (1 - tick fraction). */
float acr_gen1_walk_frame(const acr_gen1_ac *ac);

void acr_gen1_ac_spawn(acr_gen1_ac *ac, const acr_gen1_ac_def *def, int32_t x, int32_t z, uint16_t yaw);

/* One engine step: the view tilt, then the Gen 1 ticks that fall in this
 * step (from def's rates and the AC's own phase), then the shown state.
 * Returns the number of ticks run. */
int acr_gen1_ac_step(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in);

/* The same with the ticks and the shown fraction given (the fight counts
 * ticks once for both ACs): `ticks` game ticks, then shown = num / den of
 * the way from the previous tick to the latest. */
void acr_gen1_ac_advance(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in,
                         int ticks, uint32_t num, uint32_t den);

/* One tick of the game's rules. */
void acr_gen1_ac_tick(acr_gen1_ac *ac, const acr_gen1_ac_def *def, acr_gen1_input in);

/* Moves or turns the AC outside the movement rules (blade lunge, knock-back,
 * walls), shown state included, so drawing stays smooth. */
void acr_gen1_ac_shift(acr_gen1_ac *ac, int32_t dx, int32_t dz);
void acr_gen1_ac_set_yaw(acr_gen1_ac *ac, uint16_t yaw);

/* sin(a) * 4096 for a = 0..4095 (a full turn), from a fixed table. */
int32_t acr_gen1_sin(uint16_t a);
int32_t acr_gen1_cos(uint16_t a);


#endif
