/* Gen 1 fighting: lock-on, weapons, shots, missiles and damage for two to
 * four ACs in two teams (1v1, or co-op: two players against AI ACs).
 * Integer only and stepped with the movement, so every machine agrees.
 *
 * Follows Master of Arena's split-screen VS engine (FDAT 209) as mapped in
 * the AC1Recomp fork (docs/mapping/battle-system.md, stat-block.md,
 * parts-tables.md). Numbers, sources and what is still a stand-in:
 * docs/research/gen1-weapons.md.
 *
 * Time: the game counts most things in its own steps (22 a second, "ticks"
 * here). The battle may run faster (step_rate); counters stay in ticks and
 * movement is spread over the steps, so a match plays the same per second. */
#ifndef ACR_GEN1_BATTLE_H
#define ACR_GEN1_BATTLE_H

#include <stdint.h>

#include "acr_gen1_sim.h"
#include "acr_gen1_mission.h"
#include "acr_gen1_gimmick.h"

enum { ACR_GEN1_GUN, ACR_GEN1_MISSILE, ACR_GEN1_BLADE };
enum { ACR_GEN1_MOUNT_HAND, ACR_GEN1_MOUNT_BACK, ACR_GEN1_MOUNT_ARMS };

/* One row of the VS engine's missile flight table (0x80093114), all per tick. */
typedef struct acr_gen1_flight {
    uint16_t fuel;      /* ticks of thrust; after it the nose drops */
    uint16_t life;      /* ticks before the missile is removed */
    uint16_t thrust;    /* added along the heading each tick (world units) */
    uint16_t top;       /* top speed, world units a tick */
    uint16_t turn;      /* most the heading turns a tick, 4096 a turn */
    uint16_t cone;      /* gives up once the target leaves +- this after being inside */
    uint8_t  kind;      /* 3 splits into four, 5 and 11 never give up */
    uint8_t  lead;      /* aim-ahead passes toward where the target will be (flight +0x14,
                         * 0x80088F60 -> 0x800155DC); 0 = straight at it */
} acr_gen1_flight;

typedef struct acr_gen1_weapon {
    uint8_t  kind;
    char     name[20];
    uint16_t attack;
    uint16_t ammo;          /* 0 = unlimited (blade) */
    uint16_t ammo_price;    /* per round (detail +0xC): the mission report's ammunition bill */
    uint8_t  solid;         /* damage flag 0x10: only these are billed for ammunition */
    int32_t  range;         /* world units: how far the shots fly (slot +22, not capped by the FCS); blade: reach */
    uint8_t  energy;        /* energy damage (else shell) */
    uint16_t lock_ms;       /* guns: non-zero = locks on (the time itself comes from the FCS
                             * value, the target's speed and distance: see gun lock below) */
    uint16_t box_w, box_h;  /* FCS outer lock box: angles off the facing (w, yaw) / view tilt (h, pitch),
                             * 4096 a turn. The FCS group lists h first (slot +24 pitch, +26 yaw) */
    uint16_t interval;      /* refire wait after a shot or the last volley, in ticks (detail +0x11);
                             * guns fire every interval + 1 ticks (see ACR_GEN1_STAGGER_* below) */
    uint8_t  impact;        /* knockback (detail +0x16, blade +0x32): see acr_gen1_knockback_level */
    int32_t  speed;         /* gun shot speed, world units a tick */
    uint8_t  stance;        /* back cannons: needs a steady stance to fire (see below) */
    uint8_t  kick;          /* cannons: push back on the firing AC, world units a tick, along
                             * the shot (VS 0x80081E80; acr_gen1_cannon_kick) */
    uint16_t kick_table;    /* cannons: the cannon table's +2 for the model (0x80091310) */
    /* Guns */
    uint8_t  shots;         /* per trigger: 1, 2 or 4 (detail +2 bits 0-1) */
    uint8_t  pellets;       /* shots per spawn (0 = 1): B table +14 (WG-HG235 / HG1 3, slug guns 7),
                             * WA-Finger 5 (A id 8), WG-XW11 2 (D id 66, the other side) */
    uint8_t  pellet_ammo;   /* 1: every pellet costs a round (WA-Finger: 5 a trigger); 0: one a spawn */
    uint16_t spread;        /* shot table spread mask: each axis of the 4096-long direction gets
                             * (rnd & mask) - mask / 2 (spawners 0x8008AC30, 0x8008DEC0, 0x8008D8CC).
                             * MGs 127, hand guns 383, slugs 255, pulse 63 */
    uint8_t  straight;      /* sight bit 2 (rockets, dispensers): no aiming, straight ahead */
    uint8_t  guide;         /* sight bit 1: the HUD's aiming guide (rockets, flamethrower, energy
                             * back cannons, some weapon arms; acr_gen1_aim_guide) */
    uint8_t  hold;          /* post-shot hold in ticks: the firing animation, 7 + detail +4
                             * (255: none). VS 0x80054DE4: the layer-2 frame count runs to the
                             * set's base (7 in all 72 sets) + the animation number */
    /* Aiming (presentation): the animation set's aim table this weapon uses
     * (detail +3, +1 on the right back slot; 255 none), and whether left /
     * right goes on the y axis (cannons, weapon arms: fire pattern bit 3)
     * rather than z (hand weapons). */
    uint8_t  aim_table;
    uint8_t  aim_y;
    uint8_t  mount;         /* ACR_GEN1_MOUNT_*: which part the shots leave from */
    /* Where it came from (2026-12-03, AI pilot training: habits are kept per
     * weapon): its slot (acr_gen1_slot; 0 = not known) and part number. */
    uint8_t  slot, part;
    /* Online (2026-11-30): where this weapon fires from, measured once on
     * the AC's standing model at the match start (the same on both PCs),
     * used when the drawn muzzle (fighter muzzle_set) isn't fed in. The
     * fighter's right / up / ahead in world units; muzzle_ok 0 = the stand-in. */
    int16_t  muzzle[3];
    uint8_t  muzzle_ok;
    int32_t  lock_range;    /* how far the sight looks: the smaller of the FCS class range and
                             * range (slot +20; 0 = range) */
    /* Missiles */
    uint16_t inner_w, inner_h;  /* FCS inner box (angles): where a lock can start; guns hold one only here */
    uint8_t  lock_value;    /* FCS class value. Missiles: the cursor moves value x 3 / 16 a tick;
                             * guns: lock time grows with it (gun lock below) */
    uint8_t  lock_ticks;    /* ticks on target per lock: (256 - FCS value) / 8 */
    uint8_t  max_locks;     /* the smaller of the FCS's and the weapon's (detail +0x10) */
    uint8_t  volley_a, volley_b;     /* missiles per volley from each side */
    uint8_t  free_missiles;  /* Rogue Arena's MISSILES +1 (acr_gen1_boon.h): the last this many of a
                              * volley (counted in volley_a) cost no ammunition */
    uint8_t  back_side;     /* back weapons: which launcher side A is (0 left, 1 right; 2 two-slot:
                             * A left, B right) */
    uint8_t  ignition;      /* ticks of coasting before the motor lights */
    uint16_t spread_pitch, spread_yaw;
    /* Launch tubes (VS 0x800815A4, 2026-12-02): each missile leaves along
     * its own tube of the launcher model, side A then B, up to 3 a side:
     * the base (right, up, ahead from the AC's feet, world units) and the
     * heading (pitch up +, yaw right +, 4096 a turn, from the facing).
     * tubes[side] 0: an older import, the stand-in (toward the target). */
    uint8_t  tubes[2];
    int16_t  tube[2][3][5];
    /* 1: the tubes were measured on the AC's own posed model (the launcher's
     * raise included); 0: the part file's two-legged bind pose. */
    uint8_t  tubes_posed;
    uint8_t  auto_launch;   /* SP-M/AUTO: fires by itself when the locks are full */
    acr_gen1_flight flight, split;   /* split: the four a kind-3 missile breaks into */
    /* Energy guns / cannons (2026-12-01): weapon detail +0xA, x 3 / 4 with
     * SP-DEtq (stat-block +18). A trigger needs energy above it and the bar
     * not locked (forced charging), then takes it - the blade's rule. */
    uint16_t energy_per_shot;
    /* Blade */
    uint16_t charge_drain;  /* energy a swing takes (blade +0x2C) */
    /* Fire (see ACR_GEN1_BURN_* below) */
    uint8_t  burn;          /* detail +0x12 bit 0x80 (WG-FGI-00): a hit sets the target burning */
    uint8_t  smoke;         /* detail +0x12 bit 0x40 (WR-RS7): a hit on a mission unit makes it smoke */
    uint16_t gen2_heat;     /* [Gen 2] AC2 ammo heat (0 = a Gen 1 weapon): heats a Gen 1 AC */
    /* [Gen 2] AC2's lock rules (acr_gen2_fcs_apply; 0 = Gen 1's): the FCS
     * sight (guns: frames per lead refinement, lock at once in the inner
     * box; missiles: cursor speed) and the most lead refinements;
     * gen2_cursor: the missile cursor's speed in angle units a step. */
    uint8_t  gen2_sight, gen2_lead_max;
    uint16_t gen2_cursor;
    /* [Gen 2] AC2's reload in frames (weapon row byte 0x10; 0 = a Gen 1
     * weapon). On a Gen 2 AC the refire wait is counted in AC2 frames, so
     * the cadence matches AC2's over time instead of rounding to whole
     * steps (feel pass, 2026-12-10). */
    uint8_t  gen2_reload;
    /* [Gen2] its row in AC2's weapon table ([gen2] gen2_weapon_row; 0 = a
     * Gen 1 weapon): AC2's AI treats a few rows on their own (acr_gen2_ai.c). */
    uint8_t  gen2_row;
    /* Splash (model shots, timed shells): the explosion model the shot ends
     * in (C +0x17: 0 big, 5 medium; 255 or 0 with blast_on clear: none)
     * and whether it is a timed shell (full attack, bursts at its fuse). */
    uint8_t  blast_on, blast, timed;
    /* Bomb dispensers (shot family E: WM-X5-AA, WM-X10, WM-X15-EX; ACG1PLUS
     * mapping/weapon-effects.md 4): bombs a trigger (record +8; 0 = not a
     * dispenser) and the yaw spread mask (+0x0A). Each bomb leaves level
     * along the facing with a random yaw and a quarter of the AC's motion,
     * falls 8 faster a step up to 500, ends on the first thing it touches
     * and lives 100 steps (range = speed x 100). One round a trigger. */
    uint8_t  dispenser;
    uint16_t dispenser_spread;
    /* Guns, fire pattern bits 0-1 = 3 with bits 4-5 set (AW-R/4): one shot
     * a trigger, from the left and the right barrel in turn (ACG1PLUS
     * mapping/parts-tables.md, detail +2). */
    uint8_t  alternate;
    /* A burst (gun fire 0x80080DF4, read 2026-12-03): a trigger starts
     * `burst` more shots that follow by themselves (fire pattern bits 4-5;
     * an alternating weapon: bits x 2 + 1), `burst_gap` ticks apart (bits
     * 6-7) instead of the refire wait. AW-R/4 (pattern 0xAB): 6 rockets a
     * trigger, left and right in turn, every 3rd tick. */
    uint8_t  burst, burst_gap;
    /* WRR-10's floating mine (shot family F, MoA only; ACG1PLUS
     * mapping/weapon-effects.md 5; record 0x800928E4). */
    uint8_t  mine;
    /* WR-RS7 (detail +0x12 bit 0x40): a hit jams the target's FCS for
     * `attack` ticks (half with a NOISE CANCELER head). */
    uint8_t  jams;
    /* The weapon's own barrels (2026-12-03): the points the game fires
     * from (0x80078888 -> 0x8005A8D4: the weapon piece's point list, pair
     * n = points 2n / 2n + 1, the shot starts at the first), measured on
     * the AC's standing model with the weapon raised. Index side x 2 +
     * pair: side 0 = A (hand; weapon arms and two-slot units: the left;
     * a one-slot back unit: its own), 1 = B (the right). barrel_ok: a bit
     * each. Right / up / ahead of the feet, world units. Used when the
     * drawn barrels (fighter barrel_set) aren't fed in. */
    int16_t  barrel[4][3];
    uint8_t  barrel_ok;
} acr_gen1_weapon;

/* WRR-10's mine (MoA record 0x800928E4, 22 bytes): launch speed and its
 * change a tick, trigger radius (record 100, compared with distances / 4),
 * the bob's limit, ticks before it can be set off, its life in ticks. */
#define ACR_GEN1_MINE_SPEED   200
#define ACR_GEN1_MINE_SLOW    (-20)
#define ACR_GEN1_MINE_TRIGGER 400
#define ACR_GEN1_MINE_BOB     5
#define ACR_GEN1_MINE_ARM     10
#define ACR_GEN1_MINE_LIFE    200

/* Burn, Gen 1's rule (VS 0x8007D038; weapon-map.md section 5, bit 0x80):
 * a hit sets 100 steps of burning at damage x 4 >> 4 AP quarters a step
 * (no defence), 6.25 x the hit's damage in all. A new hit restarts it. */
#define ACR_GEN1_BURN_STEPS 100

/* Smoke and burn on mission units (MoA missions engine, FDAT 207). The
 * damage routine 0x8007AF00 reads the hit record's flag byte: bit 0x40 sets
 * smoke steps = the record's attack (+2; halved only on the player,
 * 0x8007AF70..0x8007AF98); bit 0x80 sets 100 burn steps of the hit's loss
 * >> 4 (0x8007AFAC..0x8007AFB8). Each step (0x8007E6A8) a smoking unit gives
 * off one puff and counts down; a burning one loses that much, no defence,
 * and the loss goes through its hit routine like a hit with flags 0x17
 * (0x8007E85C..0x8007EA0C). In the missions only the player's WR-RS7 (0x40)
 * and WG-FGI-00 (0x80) carry the bits: no mission unit's or enemy AC's
 * record does (chat 4e, all 20 modules). */
#define ACR_GEN1_UNIT_BURN_SHIFT 4
int32_t acr_gen1_burn_quarters(int32_t hit_damage);

/* [Gen 2] heat on a Gen 1 AC (docs/research/gen2-archive.md "Heat across
 * generations"). Gen 1 ACs have no radiators, so they get a standard Gen 2
 * gauge: a hit adds AC2 heat x 0.24 x 2.6 (VS) temperature, it cools 0.36 a
 * frame (= 0.98 a Gen 1 step), and past 600 the AC overheats: the gauge drops
 * to 0 and Gen 1's burn starts from that hit's damage. Temperatures here are
 * in hundredths. First guess, to tune (inferred cooling from energy defence,
 * spare generator output, core / legs comes later). */
#define ACR_GEN1_HEAT_LIMIT      60000
#define ACR_GEN1_HEAT_COOL_STEP  98
int32_t acr_gen1_gen2_heat_gain(uint16_t gen2_heat);

/* Legs, for the cannon stance rule: two legs (humanoid, reverse joint) must
 * crouch to fire a cannon, four legs only fire them on the ground,
 * caterpillars fire them freely. Human PLUS (level 4 and up, body frame 3)
 * lifts the rule for two legs. */
enum { ACR_GEN1_LEGS_TWO, ACR_GEN1_LEGS_FOUR, ACR_GEN1_LEGS_TRACKS };
/* Time to crouch before a cannon fires when the set has no kneel animation;
 * otherwise the kneel animation (45) plays out first (VS 0x80081C04: state 34,
 * animation player +0x12 = 0x2A + slot, finished): 8-17 ticks by set.
 * The kneel can't be cut short (the stand-up test only runs once it has
 * finished). Standing up (state 0x23, VS 0x80085050) plays the same
 * animation backwards with the controls held, so it takes as long as the
 * kneel went down; it starts when the pilot moves (forward, back, strafe,
 * boost) with the refire wait at 0 and not firing (VS 0x800822C0), or on a
 * weapon switch (0x800830A8). */
#define ACR_GEN1_KNEEL_MS 400

/* Cannon kick (VS 0x80081E80; AC1Recomp mapping/stat-block.md, slot +9):
 *   recoil = detail +2 x (4,169,728 / S) x (32,768,000 / W) >> 24, 1..64
 *            (S legs stability, +800 with SP-SAP; W carried weight)
 *   kick   = (recoil x 75 / 32 + 1) x cannon table +2 (0x80091310, 32 or 256) >> 8
 * The firing AC's motion loses kick world units a tick along the shot (it
 * then slides to a stop in the stance). Human PLUS two-legged ACs (body
 * frame 3) standing on the ground get none. */
uint8_t acr_gen1_cannon_kick(uint8_t base_recoil, uint16_t table_kick, uint32_t stability, uint32_t carried_weight);

#define ACR_GEN1_MAX_WEAPONS 4   /* arm weapon, back left, back right, blade */
#define ACR_GEN1_MAX_SHOTS   384   /* 128 before 2026-12-12 (crowded missions) */
#define ACR_GEN1_MAX_LOCKS   6     /* locks on one target (lock slot +0x26) */
#define ACR_GEN1_MAX_FIGHTERS 16   /* 4 before 2026-12-12 (big matches: up to 16 real ACs) */
/* Fighters' teams: 0..ACR_GEN1_MAX_TEAMS - 1 (two teams before 2026-12-12;
 * free-for-all gives each AC its own). Units are on team 0 (your side) or 1. */
#define ACR_GEN1_MAX_TEAMS    16

/* Teams and targets (ours; the game has only two ACs). battle.count = 0 is
 * the old two-AC fight: fighter i is team i and always aims at 1 - i. With
 * a count, each fighter has a team (0 or 1) and the battle picks its target
 * every step (acr_gen1_battle_retarget), as the user set out:
 * - the current target is kept while it stays inside the current weapon's
 *   lock box, even when another enemy crosses in front of or behind it;
 * - else the nearest enemy inside the box (two side by side: the closer);
 * - else the nearest enemy anywhere;
 * - the switch-target button moves to the next enemy inside the box, from
 *   near to far, round to the nearest again; with only one gun or missile
 *   (the blade aside) the weapon-switch button does the same.
 * A new target drops the gun lock; missile locks each keep their own
 * target and spread over the enemies in the box (2026-12-01, see
 * missile_lock_tick); a missile volley in flight keeps its target. Lock-on, the blade's seek and the
 * missiles' homing only ever pick enemies; shots and blade hits land on
 * any AC in the way, teammates included (friendly fire). */

typedef struct acr_gen1_fighter {
    acr_gen1_ac ac;
    const acr_gen1_ac_def *def;
    int32_t  ap, ap_max;
    uint8_t  shell_factor, energy_factor;     /* damage taken, 1..45 */
    acr_gen1_weapon weapon[ACR_GEN1_MAX_WEAPONS];
    uint8_t  weapons, current;
    uint16_t ammo[ACR_GEN1_MAX_WEAPONS];
    uint16_t cooldown;                         /* ticks until the next shot (AC +0x48) */
    uint16_t hold_left;                        /* ticks of post-shot hold (AC +0x6D) */
    uint8_t  locked;                           /* guns: locked; missiles: at least one lock */
    /* Gun lock (lock record at player block +0x7C, VS 0x800800E4) */
    uint16_t lock_wait;                        /* +0x08: ticks toward the lock time */
    uint16_t lock_lead;                        /* +0x0A: ticks of aiming ahead since */
    uint16_t lead_yaw;                         /* where locked shots go (+0x18 / +0x1A, absolute) */
    int16_t  lead_pitch;
    /* Where the current weapon's shots leave from (game: the weapon's joint,
     * VS 0x80078888), from the drawn model: right, up, forward of the AC's
     * feet in world units. muzzle_set = 0: the stand-in, 120 up the middle. */
    int16_t  muzzle[3];
    uint8_t  muzzle_set;
    /* The current weapon's barrels as drawn (see acr_gen1_weapon.barrel),
     * fed with the muzzle each frame; barrel_set: a bit each. */
    int16_t  barrel[4][3];
    uint8_t  barrel_set;
    /* Missiles (lock slot at player block +0x7C) */
    uint8_t  locks;                            /* missile locks held (any targets) */
    uint8_t  lock_count;                       /* ticks with the cursor on the seek target */
    int16_t  cursor_yaw, cursor_pitch;         /* lock cursor, relative to the view (+0x20 / +0x22) */
    /* Missile locks spread over several targets (owner, 2026-12-01: "missiles
     * can spread onto multiple targets if the FCS allows it"): lock k is on
     * target lock_on[k] (k < locks; a fighter or ACR_GEN1_UNIT id). seek1 =
     * 1 + the target the cursor is heading for, 0 = none (cursor hidden). */
    int8_t   lock_on[ACR_GEN1_MAX_LOCKS];
    int8_t   seek1;
    /* Lock tones (presentation; the sim never reads them): `tones` goes up by
     * one each time the game would play its lock build-up beep, sound 46
     * (guns: every other tick while the target is in the sight but not locked,
     * VS 0x800804BC) or 47 (missiles: every fourth tick while the cursor works
     * toward a lock, VS 0x80080638). tone_tick paces them. */
    uint8_t  tone_tick, tones;
    uint8_t  volley_ticks;                     /* AC +0x47: volleys left x 4, counting down */
    /* Blade */
    uint16_t swing;                            /* ms into the swing, 0 = not swinging */
    uint8_t  wave_armed;                       /* player block +0x40: a blade wave may still leave this swing */
    uint8_t  boost_held;                       /* the pilot's boost button (the swing holds the AC's boost) */
    uint8_t  swing_hits;                       /* hits landed this swing (no guard, as in the game) */
    uint8_t  lunge_done;                       /* a hit or body contact ended the lunge */
    int8_t   swing_target;                     /* AC found ahead at the swing's start, -1 none */
    int32_t  lunge_x, lunge_z;                 /* lunge direction (4096 = 1) */
    uint8_t  air_swing;                        /* this swing started in the air (AC state 0x21, VS 0x8007F264) */
    uint8_t  blade_hit_seq;                    /* counts blade hits taken (wraps): the sound and flash watch it */
    uint8_t  blade_wave;                       /* Rogue Arena's BLADE BEAM (acr_gen1_boon.h): every slash, any
                                                * blade, ground or air, sends a wave */
    /* Stance */
    uint8_t  legs;                             /* ACR_GEN1_LEGS_* */
    uint8_t  human_plus;
    uint8_t  kneeling;
    int32_t  kneel_ms;
    int32_t  stand_ms;                         /* standing up from the stance: ms left (state 0x23) */
    /* Weapon switch (VS 0x80082F68): a press picks the next slot (player
     * block +0x11); it becomes the weapon (+0x10) only once the refire wait
     * is 0, so the switch waits out the current weapon's reload. */
    uint8_t  switch_pending, switch_to;
    /* Defences */
    uint8_t  jammer;                           /* SP-JAM: missile locks on it break 5% a tick */
    uint32_t intercept_burst;                  /* AC +0x118: the burst counter (odd: looks every tick; see intercept_tick) */
    int16_t  intercept_shot;                   /* the missile the burst is aimed at, -1 none */
    uint8_t  intercept_fired;                  /* this tick's interceptor shot for the effects: 0 none, 1 hit, 2 miss */
    uint8_t  intercept_seq;                    /* + 1 a shot (the effects watch it; not in the match hash) */
    int32_t  intercept_from[3], intercept_to[3];   /* its red line (x64 units, as the ACs) */
    int16_t  intercept_at[3];                  /* the interceptor's muzzle: right, up, ahead of the feet (world
                                                * units, standing), measured on the core's model (point 1 of its
                                                * point list, 0x8005A8D4); intercept_at_ok 0: the old stand-in */
    uint8_t  intercept_at_ok;
    int16_t  blade_at[3];                      /* the blade arm's hand: right, up, ahead of the feet (world units,
                                                * standing, measured on the arms' model; to an 8-unit grid). The
                                                * Human PLUS waves start there (the blade line's point A, ACG1PLUS
                                                * mapping/blade.md 7); blade_at_ok 0: the AC's middle */
    uint8_t  blade_at_ok;
    uint16_t hit_flash;                        /* ticks of the "HIT" blink (player block +0x24C) */
    /* Camera swing (presentation; camera record +0x2C / +0x2E, VS
     * 0x8008774C): the chase camera's pitch and yaw offsets from the view
     * tilt and the facing, turned each tick toward the target (see
     * acr_gen1_camera_angles). prev = the tick before, for drawing between
     * ticks. */
    int16_t  cam_pitch, cam_yaw, cam_pitch_prev, cam_yaw_prev;
    uint8_t  cam_level;                        /* L2+R2 pressed: no vertical swing until the next new lock */
    uint8_t  cam_was_locked;                   /* last tick's lock, for that */
    uint8_t  burst_left;                       /* AC +0x47 for guns: shots of a burst still to come (acr_gen1_weapon.burst);
                                                * an alternating weapon fires from side B while it is odd */
    /* P77-ST (AC +0x16E): this AC isn't drawn on an enemy's radar (VS radar 0x800570B4). */
    uint8_t  stealth;
    /* WR-RS7's jam (AC +0x3A, VS 0x8007CF28): ticks left with the FCS off -
     * missile locks wiped every tick, no gun lock. noise_canceler: the head
     * halves a new jam (0x800796A4). */
    uint16_t jam_ticks;
    uint8_t  noise_canceler;
    int16_t  last_missile;                     /* shot index of the latest missile launched (+0x1C) */
    uint8_t  team;                             /* 0..ACR_GEN1_MAX_TEAMS - 1 (used when battle.count is set) */
    int8_t   target;                           /* fighter aimed at, -1 none (battle.count set) */
    /* Modern controls (SP-MODERN fitted; see ACR_GEN1_MODERN_* below) */
    uint8_t  modern;
    uint8_t  sees_units;   /* our AI takes a unit as its target too (hired wingmen, 2026-12-17; acr_gen1_ai_look) */
    uint8_t  hard_lock;                        /* on: the camera stays on the target (any distance) */
    uint16_t look_yaw;                         /* modern: the free camera's heading (world); the AC
                                                  turns toward it at its own turn rate */
    uint8_t  look_init;
    acr_gen1_input used;                       /* the input the AC last moved by (camera-relative
                                                  stick turned to the AC's own), for the poses */
    uint16_t sight_yaw;                        /* where the FCS sight points (modern: lags the facing) */
    int16_t  sight_pitch;
    uint16_t hist_yaw[4];                      /* facing / tilt over the last ticks, newest first */
    int16_t  hist_pitch[4];
    uint8_t  hist_n;
    uint16_t recover_ms;                       /* modern blade: recovery left after a swing */
    uint16_t bloom;                            /* modern: extra shot spread built up by firing */
    /* Hit stagger (ACR_GEN1_STAGGER_*): ticks left with the controls taken
     * away, and the push still to come (1/64 units a tick, halving). */
    uint8_t  stagger;
    int32_t  knock_x, knock_z;
    /* Burn (ACR_GEN1_BURN_*): steps left, AP quarters a step, quarters
     * carried; [Gen 2] heat gauge in hundredths (ACR_GEN1_HEAT_*). */
    uint8_t  burn_steps;
    int32_t  burn_q, burn_carry;
    int32_t  heat;
    /* Presentation (the sim never reads them): each stunning hit adds one
     * to hit_seq and sets hit_side (acr_gen1_hit_side: 0 front, 1 back,
     * 2 left, 3 right) and hit_air (taken in the air), so the drawing can
     * start the flinch animation (37-40, air 41-44). */
    uint8_t  hit_seq, hit_side, hit_air;
    /* [Gen 2] An Armored Core 2 body in the fight (acr_gen2_body_fit sets
     * these; gen2 = 0: a Gen 1 AC, none of them used). Hits on it take AC2's
     * rules (docs/research/gen2-archive.md "What a hit does"): damage x
     * gen2_damage_pct / 100 (360: AC2's arena and VS rate), stagger frames = impact x
     * 40.96 / gen2_stability (at most 60), AC2 temperature cooled by its own
     * radiator, and above the core's limit an overheat of -2 AP a frame until
     * it has cooled to 0. Temperatures and cooling in 1/10000ths; the battle
     * runs ACR_GEN2_FRAMES_X1000 / 1000 AC2 frames a step. */
    uint8_t  gen2, gen2_overheat, gen2_stability;
    uint16_t gen2_damage_pct;
    uint16_t gen2_heat_pct;                    /* hit heat rate: 100 story, 260 arena / VS (AC2's VS rates) */
    /* [Gen 2] The AC2 energy bar (feel pass, 2026-12-10): with
     * gen2_energy_on the caller copies the AC2 body's energy, its full bar
     * and its charging flag in before each step; AC2 energy weapons then
     * pay from it by AC2's rule (SLUS_200.14 0x13EC60: not charging and
     * energy >= the cost), the cost is added to gen2_en_spent for the
     * caller to take off the body, and the AI sees this bar. */
    uint8_t  gen2_energy_on, gen2_charging;
    int32_t  gen2_energy, gen2_energy_max, gen2_en_spent;
    int32_t  gen2_reload_carry;                /* thousandths of a frame the last refire was short */
    uint16_t gen2_wait[ACR_GEN1_MAX_WEAPONS];  /* [Gen 2] the refire wait each weapon put away kept: AC2
                                                * counts a reload only while the weapon is in hand (0x14a47c) */
    int32_t  gen2_temp, gen2_temp_limit, gen2_cool, gen2_cool_over;
    int32_t  gen2_frame_acc;                   /* thousandths of a frame owed */
    /* [Gen 2] A left-arm shield (acr_gen2_body.h): gen2_shield_up is set
     * each step from the AC2 movement; a hit coming from within
     * gen2_shield_pitch / _yaw of the facing (angle units, each side) is
     * blocked: the shield's defence factors, stability 255, heat x
     * gen2_shield_heat / 1000. gen2_blocking: scratch, the hit in progress
     * is blocked. gen2_blocks counts blocks (presentation). */
    uint8_t  gen2_shield, gen2_shield_up, gen2_blocking;
    uint8_t  gen2_shield_shell, gen2_shield_energy;
    uint16_t gen2_shield_heat, gen2_shield_pitch, gen2_shield_yaw;
    uint16_t gen2_blocks;
    /* [Gen 2] 2026-12-17: its AC2 extension (SLUS_200.14 0x142260; kinds as
     * acr_gen2_compile.h ACR_GEN2_EXT_*, 0 none; the AC2 body owns switching it). The
     * caller sets gen2_ext_armed (on and ready: the body's ext_on and
     * ext_armed) and gen2_ext_ammo before a step and reads them back after.
     * Relation missiles (ACR_GEN2_EXT_KIND_RELATION): with the next missile launch, one more
     * missile from each of gen2_ext_points pods at the volley's target,
     * attack gen2_ext_attack, a round each; gen2_ext_fired tells the body to
     * reload. Interceptors (ACR_GEN2_EXT_KIND_GUARD; 0x1396B8, 0x142AC8), each AC2 frame: an
     * enemy missile within gen2_ext_range SQUARED metres of the AC's middle
     * and +- gen2_ext_angle (angle units) of its facing is taken on with
     * gen2_ext_chance % (else every other look); a shot costs a round
     * (gen2_ext_shot_energy: energy too, ZEX-AL/REX), misses with
     * gen2_ext_miss %, else destroys the missile and ends that frame's looks.
     * Drawn as the Gen 1 interceptor's line (intercept_fired ...). */
    uint8_t  gen2_ext_kind, gen2_ext_armed, gen2_ext_fired, gen2_ext_points;
    uint8_t  gen2_ext_chance, gen2_ext_miss, gen2_ext_side, gen2_ext_turn;
    uint16_t gen2_ext_ammo, gen2_ext_attack, gen2_ext_shot_energy, gen2_ext_angle;
    int32_t  gen2_ext_range, gen2_ext_acc;
    uint16_t gen2_ext_downed;                  /* missiles it shot down (presentation) */
} acr_gen1_fighter;

/* [Gen 2] AC2 frames in one Gen 1 step, x 1000 (60 / 22.003). */
#define ACR_GEN2_FRAMES_X1000 2727
/* [Gen 2] AC2's missile cursor counts lock frames within 0.1 radian of the
 * target on both axes (SLUS_200.14 0x158638): in angle units (4096 a turn). */
#define ACR_GEN2_CURSOR_WINDOW 65
#define ACR_GEN2_STAGGER_MAX  60   /* frames (0x1404F8) */
#define ACR_GEN2_OVERHEAT_AP  2    /* AP a frame (overheat_damage) */
/* [Gen 2] Sim units (1/64 world) in an AC2 metre (acr_gen2_link.h: 20.875 x 64). */
#define ACR_GEN2_SIM_PER_M   1336
#define ACR_GEN2_EXT_KIND_RELATION 3   /* fighter gen2_ext_kind: acr_gen2_compile.h ACR_GEN2_EXT_RELATION */
#define ACR_GEN2_EXT_KIND_GUARD    4   /* ACR_GEN2_EXT_GUARD */
#define ACR_GEN2_AC_MID_M    5.1    /* an AC2 AC's middle over its feet (unit +0xC30 x 0.5, the test AC) */
#define ACR_GEN2_POD_UP_M    9.0    /* the extension pods: shoulder height */
#define ACR_GEN2_POD_SIDE_M 2.9   /* the arms' extension markers 4 / 6, about 2.6-4.3 m out (acr-import) */

typedef struct acr_gen1_shot {
    uint8_t  active, owner, weapon;            /* owner: a fighter, or ACR_GEN1_UNIT(u) */
    uint32_t serial;                           /* new for every shot fired (b->shot_serial): lets
                                                * sounds and effects catch a shot that fired and
                                                * ended between two frames (point-blank hits) */
    uint16_t attack;                           /* a unit's shot: its attack (solid) */
    int32_t  x, y, z;                          /* 1/64 world units */
    int32_t  vx, vy, vz;                       /* guns: 1/64 units a step; missiles: 1/64 units a tick */
    int32_t  travelled;                        /* world units */
    int32_t  fuse;                             /* timed shells: bursts at this distance (world units;
                                                * 0 = at the weapon's range) */
    /* Missiles */
    uint8_t  missile, flags;                   /* bit 0 has been in the cone, bit 1 gave up */
    uint16_t yaw;                              /* heading, 4096 a turn */
    int16_t  pitch;                            /* + = up */
    uint16_t age;                              /* ticks since launch */
    uint8_t  ignition, split;                  /* split: ticks after ignition, 0 = never */
    int8_t   target;                           /* missiles: the AC it was launched at */
    acr_gen1_flight flight;
    /* Blade waves (VS 0x8007EB48 -> shot spawner 0x8008E664): their own
     * hit record, speed (world units a tick) and range, not the weapon's. */
    uint8_t  wave, wave_energy, wave_impact;
    uint8_t  wave_rec;                         /* its C record: 7, 11 (LS-1000W) or 6 (MOONLIGHT) */
    int32_t  wave_speed, wave_range;
    /* A falling bomb (m1's helicopter; engine stepper 0x8008DD50): its fall
     * speed, world units a tick, grows by 8 a tick up to 500. */
    uint8_t  bomb;
    int16_t  bomb_vy;
    /* WRR-10's mine (update 0x8008D0A4): flies at mine_speed (world units a
     * tick, 200 losing 20 a tick) along yaw / pitch, then floats, bobbing
     * +-5; `age` counts its ticks (armed after 10, gone at 200). */
    uint8_t  mine;
    int16_t  mine_speed, mine_bob, mine_bob_step;
    /* An enemy AC's shot (piece 3, enemy-ac.md 12.1): `weapon` is a slot of
     * the owning unit's record and the shot flies and hits as that record
     * weapon's player weapon (acr_gen1_battle_shot_weapon). 0: any other. */
    uint8_t  eac;
    /* A mission's energy streak ({"streaks"}, m14 0x800A2564 -> spawner
     * 0x8008ECD4): its speed, reach, attack and impact are its own
     * (wave_speed, wave_range, attack, wave_impact); it leaves from high
     * above the map, so it needs no arming past its owner's hull. */
    uint8_t  streak;
    /* [Gen 2] an AC2 relation missile (fighter gen2_ext_*): it flies as the
     * launch's missile but hits with `attack`. */
    uint8_t  gen2_rel;
} acr_gen1_shot;

/* What each shot that ended in shots_step ended on, for the effects (not in
 * the match hash; nothing in the fight reads it). The effects used to guess
 * it from where the shot was last drawn, and showed a hit on an AC standing
 * beside the wall that had stopped the shot (user report, 2026-12-02). A
 * ring: the newest ACR_GEN1_SHOT_ENDS, found by the shot's serial. */
enum { ACR_GEN1_END_GONE = 1,                  /* out of range, a fuse, the open floor */
       ACR_GEN1_END_HIT = 2,                   /* an AC or a unit: `on` (a fighter, or ACR_GEN1_UNIT(u)) */
       ACR_GEN1_END_WALL = 3 };                /* the stage: x, y, z is where it met it */
#define ACR_GEN1_SHOT_ENDS 64
typedef struct acr_gen1_shot_end {
    uint32_t serial;                           /* the shot's (0: empty) */
    uint8_t  kind, on;
    int32_t  x, y, z;                          /* 1/64 world units: the wall point, else where the step ended */
} acr_gen1_shot_end;

/* Splash damage (PP explosion update 0x80081E60 -> splash 0x8007FEC8;
 * ACG1PLUS docs/research/mapping/weapon-effects.md 2c). The blast is a
 * shell that grows each Gen 1 tick (scale += growth, growth += change);
 * an AC or unit whose middle the shell passes (last tick's scale / 4 <=
 * distance < this tick's scale / 4) takes one hit, at most one a blast,
 * shooter included (user, 2026-11-28). Damage and impact x (1 - (d / 2) /
 * (falloff / 4)): model shots attack / 8, impact / 4; timed shells their
 * full record. Big (#0): 15 ticks to 1,262; medium (#5): 10 ticks to 575.
 * Missiles of flight kinds 2-7 end in #5 (kind 5, WM-AT: #18, 20 ticks to
 * about 3,700) with attack / 8 and impact / 4 (MoA 0x800896A0). */
#define ACR_GEN1_MAX_BLASTS 48   /* 16 before 2026-12-12 */
typedef struct acr_gen1_blast {
    uint8_t  active, owner, life, energy, impact;
    uint8_t  smoke, burn;                      /* from the shot's weapon: units hit smoke / burn */
    uint8_t  rec, burst;                       /* explosion record (0, 5, 17, 18, 10); fireballs drawn (timed shells 3) */
    uint16_t attack;
    int32_t  x, y, z;                          /* 1/64 world units */
    int32_t  scale, growth, change, prev, falloff;
    uint16_t fmask;                            /* fighters already hit (bit i; ACR_GEN1_MAX_FIGHTERS <= 16) */
    uint64_t umask[2];                         /* units already hit (bit u; ACR_GEN1_MAX_UNITS <= 128) */
} acr_gen1_blast;

/* ---- Modern controls (the SP-MODERN option) ----
 * Twin sticks give free movement; the price is paid in aim, so a skilled
 * pilot on the original controls stays competitive. Everything else (the
 * AC's turn speed, weapons, switching) is the original's.
 * - FCS: the lock boxes are BOX_PCT of the FCS's own (inner and outer);
 *   locked gun shots aim only LEAD_PCT of the way to the predicted point;
 *   missile locks take MISSILE_PCT of the ticks. The FCS sight does not sit
 *   on the facing: it follows where the facing was SIGHT_LAG ticks ago (0 by
 *   default: no delay), and turns no faster than the AC's own top turn rate (tilt: the L2 / R2
 *   rate). A target crossing quickly slips out of the sight (the lock
 *   breaks) while staying on screen.
 * - Blade: easier to land, dearer to miss. Lunge steering at STEER_PCT of
 *   the turn rate (the blade ignores the weaker sight), each swing costs
 *   BLADE_EN_PCT of the charge drain, and after the swing the AC stands
 *   still for RECOVER_HIT_MS after a hit or RECOVER_MISS_MS after a miss
 *   (no moving, firing or swinging).
 * - Running dry: no energy weapons (or blade, as for everyone) until the
 *   bar is full again; the boost toggle still works (acr_gen1_sim.h).
 * - Hard lock (R3, a toggle): pins the camera on the target. Not firing,
 *   the AC turns to face the way it moves (the right stick turns it while
 *   standing). While the pilot fires or swings it snaps to face the target;
 *   the FCS sight swings round from the old facing at the legs' turn rate
 *   (unlocked shots go along it), and still has to box and lock as normal.
 * - Rockets (no lead, straight down the facing): a modern pilot's refire
 *   wait is ROCKET_ROF_PCT of normal and they fly at ROCKET_SPEED_PCT of
 *   their speed (same range), with or without hard lock.
 * Stand-in values to tune in play (mirror matches, modern vs original). */
#define ACR_GEN1_MODERN_BOX_PCT          30    /* aiming is automatic: a much smaller sight */
#define ACR_GEN1_MODERN_LEAD_PCT         60
#define ACR_GEN1_MODERN_SIGHT_LAG        0     /* ticks late, at most 3 (0: the legs' turn speed is the only limit) */
#define ACR_GEN1_MODERN_MISSILE_PCT      140
#define ACR_GEN1_MODERN_BLADE_EN_PCT     125
#define ACR_GEN1_MODERN_STEER_PCT        115
#define ACR_GEN1_MODERN_RECOVER_HIT_MS   100
#define ACR_GEN1_MODERN_RECOVER_MISS_MS  300
/* The free camera (third-person): the right stick spins the camera at
 * CAM_RATE; the left stick moves relative to the camera; the AC turns to
 * face the camera's heading at its own legs' turn rate, so its FCS sight
 * still turns no faster than in AC1. Hard lock (R3) keeps the camera on
 * the target wherever it is (see hard lock above). HARD_LOCK_START: hard lock only
 * switches on within this distance (0 = any distance). */
#define ACR_GEN1_MODERN_CAM_RATE         93    /* facing units a Gen 1 tick: ~180 degrees a second */
#define ACR_GEN1_MODERN_HARD_LOCK_START  0
#define ACR_GEN1_MODERN_ROCKET_BOX       240   /* the default FCS's gun box ... */
#define ACR_GEN1_MODERN_ROCKET_BOX_PCT   20    /* ... at 20 %, never drawn */
#define ACR_GEN1_MODERN_ROCKET_ROF_PCT   300   /* modern rockets' refire wait: a third of the rate */
#define ACR_GEN1_MODERN_ROCKET_SPEED_PCT 60    /* modern rockets fly at 60 % speed (same range) */
/* Shot spread and bloom (modern guns and rockets, locked or not): each shot
 * goes off by a random angle up to SPREAD + the bloom either side (half that
 * up / down). Every shot adds BLOOM_SHOT to the bloom, up to BLOOM_MAX, and it
 * falls by BLOOM_DECAY a tick, so rapid fire (machine guns) spreads wide and
 * slow guns stay near SPREAD. Facing units, 4096 a turn. */
#define ACR_GEN1_MODERN_SPREAD           8     /* ~0.7 degrees */
#define ACR_GEN1_MODERN_BLOOM_SHOT       10
#define ACR_GEN1_MODERN_BLOOM_MAX        56    /* ~5 degrees more */
#define ACR_GEN1_MODERN_BLOOM_DECAY      2

typedef struct acr_gen1_modern_tuning {
    uint16_t box_pct, lead_pct, sight_lag, missile_pct, blade_en_pct, steer_pct, recover_hit_ms, recover_miss_ms;
    uint16_t hard_lock_start, rocket_rof_pct, rocket_box_pct, rocket_speed_pct;
    uint16_t spread, bloom_shot, bloom_max, bloom_decay;
} acr_gen1_modern_tuning;

/* ---- Mission units (MTs, turrets, vehicles) ----
 * Master of Arena's mission engine (FDAT 207) keeps them as 376-byte
 * objects like the ACs, built from the map's records (chunk 13) and the
 * handler's chunk 12 entry (docs/research/gen1-stages.md, "Mission unit
 * behaviour"). In a battle they are extra targets beside the fighters:
 * lockable, hit by shots and missiles, and (with a brain) moving and
 * firing at the other team. A unit is target number ACR_GEN1_UNIT(u).
 *
 * - AP: record +22, in the attack's own units (an AC keeps AP x 4).
 * - Damage taken (0x8007AEA4): a solid shot its attack; an energy shot
 *   attack x (8 - n) / 8 + 1, n = record +16 bits 8-11 (signed).
 * - Damage given (0x8007AE34): as an AC's gun, attack = record +24, through
 *   the AC's shell factor (acr_gen1_hit_ap).
 * - Body: chunk 12 entry +0 (half width, either side) and +2 (height).
 * - MT brain (map 6 code 0x800A3A9C / 0x800A38B4 / 0x800A3430): see
 *   acr_gen1_battle.c, "Units". */
#define ACR_GEN1_MAX_UNITS 96   /* 64 before 2026-12-12 (missions with up to 30 AC units) */
#define ACR_GEN1_UNIT(u)   (ACR_GEN1_MAX_FIGHTERS + (u))
/* Targets are kept in int8_t (fighter or unit number) and blasts mark units
 * hit in 128 bits: the fighters and units together must stay under 128. */
typedef char acr_gen1_targets_fit[(ACR_GEN1_MAX_FIGHTERS + ACR_GEN1_MAX_UNITS <= 127) ? 1 : -1];
enum { ACR_GEN1_BRAIN_NONE, ACR_GEN1_BRAIN_MT, ACR_GEN1_BRAIN_TURRET,
       /* From a mission spec's unit kinds (acr_gen1_unit_set_kind; ACG1PLUS
        * missions/moa/enemy-units.md 4 and 8): */
       ACR_GEN1_BRAIN_MT_SHORT,   /* mt-short: the small drone MT (mission 0) */
       ACR_GEN1_BRAIN_CANNON,     /* cannon-20000: a fixed gun (mission 15's tank guns) */
       ACR_GEN1_BRAIN_LAUNCHER,   /* launcher: a fixed missile pod (mission 15) */
       ACR_GEN1_BRAIN_FLYER,      /* heli-gun-bomb: mission 1's helicopter (enemy-units.md 8d) */
       ACR_GEN1_BRAIN_EAC,        /* enemy-ac: a mission's enemy AC, played from its record (enemy-ac.md) */
       ACR_GEN1_BRAIN_OURS };     /* our own enemy AI (acr_gen1_battle.c "our enemy AI"; our mission files) */
/* MT states (object +74; pairs a hit swaps: 1-6, 2-8, 3-7, 4-5). */
enum { ACR_GEN1_UNIT_IDLE, ACR_GEN1_UNIT_AHEAD, ACR_GEN1_UNIT_AHEAD_L, ACR_GEN1_UNIT_AHEAD_R,
       ACR_GEN1_UNIT_LEFT, ACR_GEN1_UNIT_RIGHT, ACR_GEN1_UNIT_BACK, ACR_GEN1_UNIT_BACK_L,
       ACR_GEN1_UNIT_BACK_R, ACR_GEN1_UNIT_TURN_L, ACR_GEN1_UNIT_TURN_R };
#define ACR_GEN1_UNIT_RANGE     7000    /* the MT gun's range (aim routine 0x800A3714, shot table) */
#define ACR_GEN1_UNIT_SHOT      700     /* its shot speed, world units a tick (shot table +4) */
#define ACR_GEN1_UNIT_FAR       2500    /* decision distances (game's measure, see .c) */
#define ACR_GEN1_UNIT_NEAR      1000
#define ACR_GEN1_UNIT_DOWN_TICKS 20     /* a destroyed unit stays this long (the explosion) */
#define ACR_GEN1_UNIT_ANIMS     64      /* animations a unit's motion set may have (enemy ACs use up to 0x38) */

typedef struct acr_gen1_unit {
    uint8_t  active;                           /* in the fight (0: dormant, drawn only) */
    uint8_t  team;                             /* the fighters' teams; enemies of the other */
    uint8_t  brain;                            /* ACR_GEN1_BRAIN_* */
    int32_t  x, y, z;                          /* feet, 1/64 world units, as acr_gen1_ac */
    int32_t  px, py, pz;                       /* the tick before (gun lead) */
    uint16_t yaw;                              /* facing, 4096 a turn */
    int16_t  turn;                             /* turn speed (+212) */
    int32_t  ap, ap_max;
    uint16_t half, height;                     /* body box */
    int8_t   energy_n;                         /* energy defence nibble */
    uint16_t attack;                           /* its gun's attack, 0 = unarmed */
    uint8_t  impact;                           /* its shots' impact (placement +0x1C; 0 = none) */
    uint8_t  state, state_ticks;               /* MT state and ticks left in it */
    uint8_t  think_off;                        /* the light MT's +0x4B is not 1: it doesn't decide (the disc never clears it; tests hold a state with it) */
    uint8_t  burst, cooldown;                  /* +71 / +72 */
    int16_t  gun_yaw, gun_pitch;               /* +126 / +128: the gun off the facing */
    uint8_t  side;                             /* muzzle alternates (+272 ^ 2) */
    uint8_t  down;                             /* ticks since destroyed, 0 = alive */
    uint8_t  quiet;                            /* it was removed, not blown up: no explosion (mission 2's drone with no floor under it) */
    int8_t   target;                           /* fighter it aims at, -1 none */
    int16_t  hit_by;                           /* who hit it last (a fighter, or a unit id), -1 none: the one that downs it scores the kill */
    uint8_t  hit_flash;                        /* ticks of the hit blink */
    uint8_t  record;                           /* its chunk 13 record (the script's name for it), 0 = none */
    uint8_t  wait;                             /* ACR_GEN1_WAIT_*: waiting for the map's script (active 0) */
    /* The placement (objects.toml): its object type (= handler), map
     * section (disc +0x0E) and flags (+0x10). */
    uint8_t  type;
    int16_t  section;
    uint16_t pflags;
    /* Placement words 15 and 16 (disc +0x1E, +0x20), which the engine
     * copies to object +0x104 / +0x106 (0x8007EC18): per kind. arg: the
     * light MT's shot (low byte 2 = solid, else energy), turret-b's range
     * (m8 8,000, m10 5,000). arg2: the map point or placement a destroyed
     * gun turns into its wreck (m15, m1). */
    uint16_t arg, arg2;
    /* Where the placement put it (a respawning placement, flag 0x10, comes
     * back there: the engine doesn't write a respawner's place back to its
     * record, 0x8007ED80). Set when a spec mission starts. */
    int32_t  home_x, home_y, home_z;
    uint16_t home_yaw;
    /* Spec missions: the unit kind (ACR_GEN1_KIND_*), the rule it plays
     * (acr_gen1_unit_set_kind), ticks since it was made, a wreck that keeps
     * smoking (drawn by the platform). */
    uint8_t  kind, rule, smoke;
    /* Flyers (kind_heli; m1 type 1, handler 0x800A2D20): velocity (object
     * +0xD4 / +0xD6 / +0xD8, 1/64 units a tick; y down), the goal's height
     * offset from its target (+0xEE; goal_x / goal_z hold the rest), the
     * counter the gun and the drop share (+0x47), the drop armed (+0x110)
     * and its countdown (+0x114). */
    int16_t  fvx, fvy, fvz;
    int16_t  goal_y;
    uint8_t  shared, drop_on, drop_ticks;
    /* flyer-indoor (kind_flyer_indoor; m10 handler 0x800A2D1C): its mode
     * (+0x110: 0 gun, 1 energy) and the mode clock (+0x114). */
    uint8_t  fl_mode, fl_clock;
    /* The placement's second attack pair (disc +0x1A, and +0x1D: object
     * +0x1E / +0x21 through its record): mission 1's bombs. */
    uint16_t attack2;
    uint8_t  impact2;
    /* An aim marker (ACR_GEN1_KIND_AIM_MARKER): no body. Units' pickers can
     * choose it; shots, blasts, blades, locks, bodies and the radar pass it. */
    uint8_t  ghost;
    /* Our mission files: the spawn check has looked at it (acr_gen1_battle.c
     * "Units put inside the map"): 0 not yet, 1 fine where it was, 2 moved
     * out of the map's walls, 3 no open spot near: taken out of the fight. */
    uint8_t  spawn_fix;
    int32_t  spawn_was[3];                     /* where the file put it, world units (spawn_fix 2 / 3) */
    /* Frozen by its mission ({"freeze": [n]}; m14's 0x800A24F4 clears the
     * object's five routines, +0x54 .. +0x64): it no longer thinks, moves,
     * turns or fires; it can still be hit. */
    uint8_t  frozen;
    /* Kept at AP 0 by its mission ({"keep_alive": n}; m17 sets +0x49 =
     * 255 and clears its routines): at AP 0 it doesn't go down or
     * explode, it stands; nothing hurts it any more. */
    uint8_t  keep;
    /* Smoke and burn from hits (ACR_GEN1_UNIT_BURN_SHIFT): steps of smoke
     * left (+0x3A), burn steps left (+0x3C) and AP lost each (+0x3E). */
    uint16_t smoke_steps, burn_steps, burn_ap;
    uint16_t age;
    uint16_t timer;                            /* kind rules: the wait before the next shot / volley */
    uint8_t  los, los_timer;                   /* line of sight as last checked, ticks to the next check */
    uint8_t  cmd;                              /* mt-short: its command (1-8 directions, 0 stand) */
    int32_t  speed;                            /* mt-short: 1/64 units a tick */
    int32_t  goal_x, goal_z;                   /* mt-short: its goal's offset from its target (1/64 units) */
    /* Root motion (chunk 12's motion set, stages/MM/motion-HH.toml): an MT
     * walks by its animations' tracks, ACR_GEN1_UNIT_ANIMS of them (entries
     * may be NULL). NULL: the stand-in speeds in acr_gen1_battle.c. */
    const acr_gen1_root_track *const *motion;
    uint8_t  anim;                             /* the animation it plays (+0x6C), 0 = none / idle */
    uint16_t anim_frame, span_left;
    acr_gen1_stepper step[2];                  /* x and z of the key span it is in */
    /* Enemy ACs (ACR_GEN1_BRAIN_EAC; ACG1PLUS enemy-ac.md 4, 5, 12.6): its
     * record (object +0x110), the mode (+0x4B), near table (+0x13E), move
     * set (+0x138) and weapon held (+0x13A), the clocks they were picked
     * at (+0x4C, +0x132, +0x134; refreshes, acr_gen1_battle.c eac_now),
     * airborne (+0x46 = 0xC0), the height goal (absolute, world units, y
     * down) and how it was given (+0xF4: 0 beside the target, 4 a height),
     * ticks of the crouch before a lift-off. cmd is its command (+0x4A),
     * fvx / fvy / fvz its speed (+0xD4..), anim its animation (+0x6C). */
    const struct acr_gen1_eac *eac;
    uint8_t  eac_mode, eac_near, eac_set, eac_weapon, eac_air, eac_goal_kind, eac_crouch;
    uint16_t eac_mode_t, eac_set_t, eac_weapon_t;
    int32_t  eac_goal_y;
    /* Its weapons (enemy-ac.md 12.2; acr_gen1_battle.c "enemy-ac weapons"):
     * eac_weapon above is the one the think wants (+0x13A), eac_held the
     * one it holds (+0x139, swapped when no wait runs), shots left in the
     * burst or missiles left in the salvo (+0x47), the wait (+0x48), the
     * lock counter and locks (+0x13B / +0x13C), ticks left of the fire
     * animation (+0x6D), and where it aims (the arm angles +0x7E / +0x82,
     * as a yaw / pitch off its facing; presentation). */
    uint8_t  eac_held, eac_shots, eac_wait, eac_lock_t, eac_locks, eac_fire_t;
    int16_t  eac_aim_yaw, eac_aim_pitch;
    /* Being hit (enemy-ac.md 7, 12.9; acr_gen1_battle.c eac_hurt): the hit
     * state it is in (+0x45: 0x80 knocked back on the ground, 0x81 in the
     * air, 0 none), ticks left of the hit animation (it ends the state),
     * and the stun counter (+0xDA: in the air no turning and no climbing
     * while it runs). Commands issued meanwhile wait in cmd. */
    uint8_t  eac_hit, eac_hit_t, eac_stun;
    /* Bipeds (legs class 0, piece 5; acr_gen1_battle.c "enemy-ac bipeds"):
     * boosting (+0x46 = 0xB0) and the landing it is busy with (+0x45 0x60
     * / 0x61 with +0x36 bit 0x10; 0 none). */
    uint8_t  eac_boost, eac_land, eac_stand_plays;
    /* Waypoints (enemy-ac.md 6; "enemy-ac waypoints"): the group its
     * handler gave it (+0x106, 0 none), the height range it flies at
     * (+0x104) and whether that is over its own floor (+0x107), the goal
     * point (+0x12C) and the waypoint it heads for (+0x12E), -1 none. A
     * command toward a waypoint is goal kind 6: goal_x / goal_z (1/64,
     * engine axes) and eac_goal_y are then the point itself. */
    uint8_t  eac_wp_group, eac_from_floor;
    uint16_t eac_fly;
    int16_t  eac_goal_pt, eac_wp;
    /* Our own enemy AI (ACR_GEN1_BRAIN_OURS; acr_gen1_battle.c "our enemy
     * AI", acr_gen1_roster.h). The platform fills src_map / src_type (the
     * map and object type its disc placed it with: its roster row) and
     * anims (its model's animations with frames). The rest is the AI's:
     * class and weapon (ACR_GEN1_OURS_* / ACR_GEN1_OWPN_*), the way it is
     * moving (OURS_MOVE_*), its sidestep side, ticks to its next decision,
     * bursts fired since its last missile pair, the animation it plays for
     * standing / forward / back / left / right and the world units a tick
     * each moves it when the motion set has no track for it. */
    uint8_t  src_map, src_type, anims;
    uint8_t  o_cls, o_wpn, o_move, o_side, o_ticks, o_bursts, o_volley;
    uint8_t  o_anim[5];
    uint8_t  o_speed[5];
    int16_t  o_alt;                            /* flyers: height over the ground they keep (world units) */
    /* Unit tactics (2026-12-17, acr_gen1_battle.c "Unit tactics"; our
     * mission files unless `ai = "classic"`): o_role 1 = a flanker (works
     * round its target's side), o_flee ticks left falling back hurt (o_fled:
     * it already did, once a fight), o_duck 1 = ducked out of sight while
     * its gun reloads, o_focus 1 + the enemy a team-mate called it onto (a
     * target id; 0 none) for o_alert more ticks, o_help_cd ticks before it
     * calls for help again, o_ap_seen its AP at its last look (hits since;
     * 0 = not looked yet). */
    uint8_t  o_role, o_flee, o_fled, o_duck, o_alert, o_help_cd, o_focus;
    int32_t  o_ap_seen;
    /* AC units (acr_gen1_battle.c "AC units"; a mission file's `ac_unit`
     * lines, 2026-12-10): an AC build played as a unit, with its own AP, its
     * hand and back weapons and its tactic, drawn by the platform with the
     * build's own model (acu = 1 + its look, 0: not an AC unit). The
     * platform fills the build's numbers (a_*) before
     * acr_gen1_unit_set_acu; the rest is the AI's. */
    uint8_t  acu;
    uint8_t  a_tactic, a_group;                /* ACR_GEN1_ACU_* and its group (0 = on its own) */
    uint8_t  a_hand, a_back;                   /* the hand / back weapon as ACR_GEN1_OWPN_* (NONE: none) */
    uint16_t a_hand_attack, a_back_attack;
    uint8_t  a_hand_impact, a_back_impact;
    uint8_t  a_walk, a_boost;                  /* world units a tick: walking, ground boosting */
    uint8_t  a_pose;                           /* what it is doing, for its look (ACR_GEN1_ACU_POSE_*) */
    uint8_t  a_air, a_burst, a_volley, a_dodge;
    int16_t  a_vx, a_vz, a_vy;                 /* its speed, world units a tick (y down) */
    uint16_t a_hand_timer, a_back_timer, a_think;
    int32_t  a_goal_x, a_goal_z;               /* where it is heading (world units) */
    /* where its hand / back weapon's barrel is on its standing model
     * (right, up, ahead of its feet, world units; the platform measures
     * them, 2026-12-14); a_mz_ok bit 0 hand, bit 1 back: unknown = the old
     * front-of-the-body spot */
    int16_t  a_hand_mz[3], a_back_mz[3];
    uint8_t  a_mz_ok;
    /* Boss ACs (2026-12-17, a mission file's `boss` line; acr_gen1_battle.c
     * "Boss ACs"): an AC unit with a pattern of its own. a_boss 0: not a
     * boss, else 1 + ACR_GEN1_BOSS_* (its pattern). Its phase (1..3) moves
     * on as it loses a third and two thirds of its AP; each phase has its
     * tactic, speed and set of special moves (a_move, ACR_GEN1_BOSS_MOVE_*:
     * a_move_t ticks into it, a_move_n shots left in it, a_move_cd ticks to
     * the next one, a_move_dx / dz the way a charge or a break-off goes). */
    uint8_t  a_boss, a_phase, a_move, a_move_n, a_move_i;   /* a_move_i: its next pick in its phase's list */
    uint8_t  a_calls;                                        /* CALLs made (flags call1..call3) */
    uint16_t a_move_t, a_move_cd;
    int16_t  a_move_dx, a_move_dz;
} acr_gen1_unit;

/* AC units' tactics (a mission file's `ac_unit = [..., "TACTIC", group]`).
 * Members of one group share their leader's target (the first of the group
 * still standing); see acr_gen1_battle.c "AC units" for each. */
enum { ACR_GEN1_ACU_BALANCED, ACR_GEN1_ACU_RUSH, ACR_GEN1_ACU_SNIPER, ACR_GEN1_ACU_FLANK, ACR_GEN1_ACU_COVER,
       ACR_GEN1_ACU_RESERVE, ACR_GEN1_ACU_TACTICS };
/* An AC unit's look: the AC animation the platform plays for it. */
enum { ACR_GEN1_ACU_POSE_STAND, ACR_GEN1_ACU_POSE_WALK_FWD, ACR_GEN1_ACU_POSE_WALK_BACK, ACR_GEN1_ACU_POSE_WALK_LEFT,
       ACR_GEN1_ACU_POSE_WALK_RIGHT, ACR_GEN1_ACU_POSE_BOOST_FWD, ACR_GEN1_ACU_POSE_BOOST_BACK,
       ACR_GEN1_ACU_POSE_BOOST_LEFT, ACR_GEN1_ACU_POSE_BOOST_RIGHT, ACR_GEN1_ACU_POSE_AIR };
/* Boss ACs' patterns (a mission file's `boss = [..., "PATTERN"]`, see
 * acr_gen1_battle.c "Boss ACs") and their special moves. */
enum { ACR_GEN1_BOSS_STORM, ACR_GEN1_BOSS_PHANTOM, ACR_GEN1_BOSS_BASTION,
       /* 2026-12-17, second set (C63-C66) */
       ACR_GEN1_BOSS_HAWK, ACR_GEN1_BOSS_CYCLONE, ACR_GEN1_BOSS_WARDEN, ACR_GEN1_BOSS_REVENANT, ACR_GEN1_BOSS_PATTERNS };
enum { ACR_GEN1_BOSS_MOVE_NONE, ACR_GEN1_BOSS_MOVE_SALVO, ACR_GEN1_BOSS_MOVE_CHARGE, ACR_GEN1_BOSS_MOVE_SUPPRESS,
       ACR_GEN1_BOSS_MOVE_SKYFALL, ACR_GEN1_BOSS_MOVE_BREAK,
       /* second set: a long-tell heavy shot, circling you, calling help (spec flag "call<n>"), falling back */
       ACR_GEN1_BOSS_MOVE_SNIPE, ACR_GEN1_BOSS_MOVE_ORBIT, ACR_GEN1_BOSS_MOVE_CALL, ACR_GEN1_BOSS_MOVE_RETREAT,
       ACR_GEN1_BOSS_MOVES };
#define ACR_GEN1_BOSS_CALLS 3   /* CALLs a boss makes at most (flags call1..call3) */
/* "STORM", "PHANTOM", "BASTION", "HAWK", "CYCLONE", "WARDEN", "REVENANT" -> ACR_GEN1_BOSS_*; -1 for none. */
int acr_gen1_boss_pattern(const char *name);
const char *acr_gen1_boss_pattern_name(int pattern);
/* The special move unit u is winding up (ACR_GEN1_BOSS_MOVE_*: the HUD's
 * warning while it shows its tell), 0 none. */
int acr_gen1_boss_warning(const acr_gen1_unit *u);
/* "BALANCED", "RUSH", ... -> ACR_GEN1_ACU_*; -1 for none. */
int acr_gen1_acu_tactic(const char *name);
const char *acr_gen1_acu_tactic_name(int tactic);

typedef struct acr_gen1_battle {
    acr_gen1_fighter f[ACR_GEN1_MAX_FIGHTERS];
    uint8_t count;                             /* fighters in the fight, 1..4 (0 = the old 2, see above; 1 = a mission map flown alone) */
    uint8_t units;                             /* mission units in unit[] (0 = none) */
    acr_gen1_unit unit[ACR_GEN1_MAX_UNITS];
    uint8_t targeted;                          /* targets picked at least once (set by retarget) */
    acr_gen1_shot shot[ACR_GEN1_MAX_SHOTS];
    uint32_t shot_serial;                      /* last serial handed to a shot */
    acr_gen1_shot_end shot_end[ACR_GEN1_SHOT_ENDS];
    uint32_t shot_ends;                        /* how many were ever written (the ring's next slot) */
    acr_gen1_blast blast[ACR_GEN1_MAX_BLASTS];
    uint16_t step_ms;                          /* length of a step, for times in ms */
    /* Shots fly at the original's speed per second whatever the step rate:
     * per step they move speed x gen1_rate / step_rate (0 / 0 = Gen 1). */
    uint16_t step_rate, gen1_rate;
    uint32_t tick_phase;                       /* counts toward the next tick, in gen1_rate units */
    uint32_t rng;                              /* the battle's own random numbers (0 = default seed) */
    const acr_gen1_stage *stage;               /* the arena (NULL = open floor): stops shots */
    acr_gen1_modern_tuning modern;             /* 0 fields = the defaults below */
    acr_gen1_mission mission;                  /* the mission map's script (0 = none: the plain rule) */
    /* Moving map parts (doors), ticked with the mission (0 doors = none).
     * `moving` (the same stage as `stage`, writable; NULL = don't move its
     * collision) is put where the doors are each tick; the platform moves
     * what it draws the same way (both catch up after a rollback). */
    acr_gen1_gimmicks gim;
    acr_gen1_stage *moving;
    /* The round is decided (user, 2026-11-26): the fight goes on with the
     * pilots' controls let go (the caller sends empty ones), ACs fall where
     * they are, shots and missiles still fly, but nothing does damage any
     * more (a missile landing after the win, an MT still firing). */
    uint8_t over;
    /* Gen 1 ticks the units have run (not while a mission's start holds
     * the fight): picks whose think it is (one slot of 16 a tick). */
    uint32_t tick_count;
    /* The map's enemy-AC records (stages/MM/enemy-acs.toml, read by the
     * platform with acr_gen1_eac_parse); a unit of kind enemy-ac plays the
     * one of its object type. NULL / 0: none (enemy-ac units then keep the
     * brain the platform gave them). */
    const struct acr_gen1_eac *eac;
    uint8_t eacs;
    /* Each record weapon as the player weapon whose shot it fires, the
     * record's own hit on it (acr_gen1_eac_shot_weapon): eacs x
     * ACR_GEN1_EAC_WEAPONS, record r's slot k at [r x 3 + k]. NULL: enemy
     * ACs hold their fire (an import without the parts). */
    const acr_gen1_weapon *eac_w;
    /* Unit tactics counters (acr_gen1_battle.c "Unit tactics"), for the
     * mission watch log and tests: times units fell back hurt, called for
     * help, ducked out of sight to reload, peeked back out, and team-mates
     * that answered a call. */
    struct { uint16_t flee, help, duck, peek, answered; } tactics;
} acr_gen1_battle;

typedef struct acr_gen1_actions {
    uint8_t fire;            /* held: the selected gun or missile */
    uint8_t next_weapon;     /* pressed this step: cycles guns and missiles (not the blade) */
    uint8_t blade;           /* pressed this step: the blade has its own button, as in the game */
    uint8_t switch_target;   /* pressed this step: the next enemy in the sight (ours, for 2+ enemies) */
    uint8_t hard_lock;       /* pressed this step: hard lock on / off (modern controls only) */
} acr_gen1_actions;

/* The game draws an AC at a quarter of its model's units (VS model draw
 * 0x80062C00: "a model unit is 1/4 of a world unit"). So ranges, speeds and
 * the lock box keep the game's world numbers and the models are scaled down. */
#define ACR_GEN1_MODEL_SCALE 0.25f

/* An AC's hit cylinder (AC object +0x28 / +0x2A; ACG1PLUS mapping/blade.md
 * 6), standing on its feet: two legs 100 x 225 (these), four legs and
 * caterpillars 112 x 150 (the battle's ac_radius / ac_height). Was 75 x 212
 * before 2026-11-28. */
#define ACR_GEN1_HIT_RADIUS 100   /* two legs; per legs: ac_radius / ac_height in the battle */
#define ACR_GEN1_HIT_HEIGHT 225

/* FCS lock boxes are angles (4096 a turn) either side of the facing and
 * above / below the view tilt, measured from the weapon (VS sight sweep
 * 0x80078230). The default FCS's gun boxes, 240 outer and 200 inner, are
 * 21 and 17.6 degrees; the recomp measured the rifle locking out to about
 * 17 (tan 0.29-0.32).
 *
 * Gun lock (VS 0x800800E4), each tick, while the target is inside the
 * inner box (leaving it drops the lock at once):
 *   lock time T = (target speed a tick x FCS value / 256) x distance / 32768
 *   first T ticks waiting, then T ticks aiming ahead; locked from there.
 * So a target standing still is locked the tick it enters the box, and one
 * boosting across far away takes longer (WG-RF35, default FCS, a target
 * moving 100 a tick 4,000 away: T = 2, locked in 5 ticks). Aiming ahead
 * (main program 0x800155DC): the point the target will reach when a shot
 * gets there, refined (ticks aiming / 4) times, at most 8. */
#define ACR_GEN1_LEAD_MAX 8

/* The HUD's sight (VS 0x800576E0) is the inner box drawn as an octagon:
 * half-sizes sin(inner angle), corners cut by 512 at 16,384 out. */
#define ACR_GEN1_SIGHT_DEPTH 16384
#define ACR_GEN1_SIGHT_CORNER 512

/* Blade swing (VS 0x80083224 / 0x8007EB48, plus measurements; checked
 * against Phantasma in ACG1PLUS docs/research/mapping/blade.md, 2026-11-28).
 * A press needs energy above the charge drain and takes it, and wipes every
 * lock. The swing looks for an AC up to SEEK ahead within +-45 degrees
 * sideways and up / down, and turns toward it at the AC's top turn rate on
 * every tick of the swing. A ground swing drops the AC's own velocity
 * (boosting into it stops dead) and lunges along its facing (measured
 * profile, acr_gen1_blade_lunge; forward held keeps the push for ~695). The game tests the blade line twice a tick
 * over ticks 7-11 with no "already hit" guard, so a close target can be hit
 * twice (492 on the default AC, 246 each). Here the arc crosses the front
 * twice, HIT_TICK and HIT_TICK + 1 lunge ticks in: the first crossing hits
 * a target within REACH, the second within REACH2; a hit pushes the target
 * KNOCK back and ends the lunge. Fitted to the recomp's harness runs (11
 * swings each): 2 hits from 650 and closer, 1 at 700, none at 800. Bodies
 * stop the lunge at contact (two hit radii). */
#define ACR_GEN1_BLADE_SEEK       3000
#define ACR_GEN1_BLADE_SEEK_ANGLE 512     /* 45 degrees */
#define ACR_GEN1_BLADE_LUNGE_MS   330
#define ACR_GEN1_BLADE_STEPS      7
#define ACR_GEN1_BLADE_HIT_TICK   2
#define ACR_GEN1_BLADE_REACH      450
#define ACR_GEN1_BLADE_REACH2     420
#define ACR_GEN1_BLADE_KNOCK      10
#define ACR_GEN1_BLADE_SWING_MS   1450    /* swing to swing, measured */
#define ACR_GEN1_BLADE_SOUND_TICK 8       /* the swing sound (#23, id 15) plays on swing frame 8 (VS 0x8007EC24) */

/* Air slash (VS 0x8007F264, read 2026-11-27): a swing started in the air
 * (AC +0x46 = 0xC0) is AC state 0x21 with animation 47, and a different
 * handler from the ground swing (state 0x20, animation 56):
 * - Each tick, with a target, it predicts where the target will be
 *   (0x800155DC: 5 passes at the AC's air top speed), turns toward that
 *   point at FOUR times the AC's top turn rate (+0x20E << 2), and aims for
 *   the point short of it by (both hit radii) x 1.25. Horizontal velocity
 *   = the gap x 64 on each axis (there in one tick), capped to +- the air
 *   top speed (+0x206). Vertical: aim above or level (gap <= 256): the gap,
 *   or less the rise accel x 4 when the gap climbs faster than that; aim
 *   below: falls 256 a tick more, at most 9,600.
 * - No target: velocity kept; boost held (and not drained) rises by the
 *   rise accel, otherwise falls 256 a tick more, at most 9,600, no faster
 *   up than the rise top speed.
 * - Sound #23 on frame 5; the blade line is tested on frames 6 and 7 only,
 *   with the blade's attack x 3 (0x8007F65C: attack + attack x 2).
 * The swing ends with animation 47. */
#define ACR_GEN1_AIR_SLASH_TURN_X   4
#define ACR_GEN1_AIR_SLASH_ATTACK_X 3
#define ACR_GEN1_AIR_SLASH_HIT_TICK 6     /* and 7 */
/* Air slash reach (ACG1PLUS blade.md 6b, 2026-11-30, posed from the game's
 * own skeleton): 260 from the AC's centre on steps 6-7, whatever the
 * blade's range; it whiffs unless the dash has brought the AC that close.
 * The game assumes the dash matched heights; we test the height too:
 * the target's middle within ACR_GEN1_AIR_SLASH_HIGH of ours (a guess:
 * about a hit cylinder's height). */
#define ACR_GEN1_AIR_SLASH_REACH    260
#define ACR_GEN1_AIR_SLASH_HIGH     225
#define ACR_GEN1_AIR_SLASH_SOUND_TICK 5
#define ACR_GEN1_AIR_SLASH_FALL     256
#define ACR_GEN1_AIR_SLASH_FALL_MAX 9600
#define ACR_GEN1_SHOW_AIR_SWING     47
extern const int16_t acr_gen1_blade_lunge[ACR_GEN1_BLADE_STEPS];

/* Blade waves (VS 0x8007EB48, read 2026-11-27). The wave type is the
 * blade's id (stat +0x33 = player block +0x283): 0 LS-2001, 1 LS-200G,
 * 2 LS-3303, 3 LS-99-MOONLIGHT, 4 LS-1000W. At most one wave a swing, in
 * the hit window (swing frames 7-11):
 * - types 0-3 only with Human PLUS (stat +0x03, player block +0x253) and
 *   the boost button held; they carry their own hit record (flags 7, so
 *   solid damage): attack 1,024 / 1,792 / 1,024 x 3 (a fan at -11.25, 0,
 *   +11.25 degrees) / 5,120 (MOONLIGHT, impact 32, the rest 16);
 * - type 4 (LS-1000W) always fires, with the blade's own hit record, and
 *   its swing has no melee hit at all.
 * Shots (table 0x80092C20): kind 7 (types 0-2) and 11 (type 4) fly 360 a
 * tick for 3,600; kind 6 (MOONLIGHT) 600 a tick for 10,000.
 * Ends (C update 0x8008E1B0, read 2026-12-03): on an AC or a surface the
 * wave bursts like any model shot (0x8008C50C), explosion record C +0x17:
 * 0 (the big one) for records 7 and 11, 17 for MOONLIGHT (record 6: #5's
 * timings, the blue sphere, model 61), carrying attack / 8 and impact / 4
 * of the wave's hit record. Out of range it just goes. The blast hurts
 * whoever it reaches, the swinging AC included: the spawner is passed no
 * owner (0x8008E34C), as for every model shot (owner, 2026-12-03). */
#define ACR_GEN1_WAVE_TICK 7
#define ACR_GEN1_SHOW_SWING 56      /* the swing's animation */

/* Missile interceptor (VS 0x800829E4): each tick, chance core +0x34 / 128
 * to look for an enemy missile within 5,000 of the core's interceptor point
 * (level distance; +-5,000 up or down) and +- core +0x35 x 4 of the facing
 * sideways and of the view tilt up / down; while the counter AC +0x118 is
 * odd it looks every tick. A find sets the counter to 15 if it was 0 and
 * shoots: 1 in 32 destroys the missile (a red line to it), else a red line
 * 5,000 long toward it, off by up to 16 each way. Every look counts it down
 * (past 0 too: a 32-bit counter, as the game's). */
#define ACR_GEN1_INTERCEPT_RANGE 5000
#define ACR_GEN1_INTERCEPT_BURST 15

/* Damage factor from the summed head, core, arms and legs defense
 * (menu module 0x800A83D8), with or without the matching screen option. */
uint8_t acr_gen1_damage_factor(uint32_t defense, int energy, int screen);
/* AP a hit takes (VS engine 0x80079500). */
int32_t acr_gen1_hit_ap(uint16_t attack, uint8_t factor);
/* Knockback level of a hit (VS 0x80079AA4): impact x 256 / (stability x 25 / 4), 0..5. */
int acr_gen1_knockback_level(uint16_t impact, uint8_t stability);
/* An enemy AC's hit level (missions engine 0x8007B354): impact x 256 /
 * (its full AP x 4, kept in 16 bits), 0..5 (enemy-ac.md 12.9). */
int acr_gen1_eac_hit_level(uint8_t impact, int32_t ap);

/* Hit stagger (VS hit callback 0x80082430 / 0x80082500, read 2026-11-26;
 * ACG1PLUS docs/research/weapon-map.md section 5 and mapping/feel-diff.md
 * 4.2). Impact 0 (every energy weapon) does nothing. Otherwise the level
 * (above) is the stun: 0 skips it; 1-5 puts the AC in a hit state (+0x45
 * = 128 on the ground, animations 37-40 by the side it was hit from; 129
 * in the air, 41-44) with AC +0xDA = level, counted down a tick at a time
 * by the stun handler 0x8007FECC while the busy bit (+0x36 bit 0x10)
 * holds the controls. So most hits freeze a normal AC for 3-5 ticks. The
 * firing animation is cut short (+0x150 / +0x164 cleared). The push
 * (0x80079ADC): impact x 3,276 x 8 >> 12, about 3.2 units a tick per
 * point of impact, at most 98, away from the shot. A crouched AC (state
 * 34) is pushed in its stance (0x8007B454); ours skips that. A new hit
 * restarts the stun at its own level, and adds its push, even while
 * one is running (0x8007BC1C writes +0xDA every time): rapid fire can
 * hold an AC in place. The hit state replaces whatever state the AC was
 * in, so a stunning hit also ends the AC's own blade swing.
 * Ours: no vertical push yet (the game adds half of it in the air). */
#define ACR_GEN1_STAGGER_BASE      0
#define ACR_GEN1_STAGGER_PER_LEVEL 1
#define ACR_GEN1_KNOCK_PER_IMPACT  205     /* 1/64 units a tick per point of impact (3.2 world units) */
#define ACR_GEN1_KNOCK_MAX         (98 * 64)

/* One step; in[] and act[] hold one entry per fighter. */
void acr_gen1_battle_step(acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]);

/* The battle's own random numbers, 0..32767 (b->rng; rollback carries it). */
int32_t acr_gen1_battle_rand(acr_gen1_battle *b);
/* Fighters in the fight (count, or 2). */
int acr_gen1_battle_fighters(const acr_gen1_battle *b);
/* Fighter i's team: its team field, or i in the old two-AC fight. */
int acr_gen1_battle_team(const acr_gen1_battle *b, int i);
/* Units of the other side downed by a fighter of team `team` (the last hit
 * on each was that fighter's): our mission files' pay per kill
 * (acr_gen1_custom.h kill_pay). Kills by allied units don't count. */
int acr_gen1_battle_fighter_kills(const acr_gen1_battle *b, int team);
/* Mission grades: the enemies of `team` in this fight (units that showed
 * up, removed ones not counted, and enemy fighters) and how many are down. */
void acr_gen1_battle_enemy_tally(const acr_gen1_battle *b, int team, int *total, int *downed);
/* Fighter i's target, -1 none (or a unit: see _target_any). */
int acr_gen1_battle_target(const acr_gen1_battle *b, int i);
/* AIM ASSIST (SYSTEM > ACCESSIBILITY, 2026-12-17; docs/ACCESSIBILITY.md):
 * fighter i's live target's angles off its sight (4096 a turn, + right / +
 * up) and the current weapon's lock box (angles either side; 0 for a blade
 * or a weapon with none). 0 with no target, or one past the sight's range.
 * Reads only: the platform turns it into stick pushes before the input is
 * recorded or sent. */
int acr_gen1_battle_aim_info(const acr_gen1_battle *b, int i, int32_t *dyaw, int32_t *dpitch, int32_t *box_w,
                             int32_t *box_h);
/* The same, units included: a fighter, ACR_GEN1_UNIT(u), or -1. */
int acr_gen1_battle_target_any(const acr_gen1_battle *b, int i);
/* Where target t (fighter or unit) is: its middle in world units (y down),
 * its height; 0 when there is no such target. */
/* Missile locks (2026-12-01): how many of fighter i's locks are on target t,
 * and the target its lock cursor is heading for (-1: none, the diamond is
 * hidden - after a lock it goes back to the sight's centre and vanishes, as
 * in the game). */
int acr_gen1_battle_locks_on(const acr_gen1_battle *b, int i, int t);
int acr_gen1_battle_seek(const acr_gen1_battle *b, int i);
int acr_gen1_battle_target_at(const acr_gen1_battle *b, int t, int32_t mid[3], int32_t *height);
/* What the shot with this serial ended on (NULL: still flying, ended some
 * other way - shot down, burnt out, split - or too long ago). */
const acr_gen1_shot_end *acr_gen1_battle_shot_end(const acr_gen1_battle *b, uint32_t serial);

/* Units. Adds one (its fields set as the header says; state, gun and the
 * like start at 0); returns its number or -1 when full. */
int acr_gen1_battle_add_unit(acr_gen1_battle *b, const acr_gen1_unit *u);
/* Unit u plays kind `kind` (ACR_GEN1_KIND_*) of mission `slot`: sets its
 * brain and rule. */
void acr_gen1_unit_set_kind(acr_gen1_battle *b, int u, int slot, int kind);
/* Unit u plays our own enemy AI by its roster row (src_map / src_type):
 * 1 when it does (0: no row, or unarmed: it keeps what it had). Our
 * mission files call it for every unit unless the file says ai = "disc"
 * (acr_gen1_unit_set_kind does, when the mission's spec has ours_ai). */
int acr_gen1_unit_set_ours(acr_gen1_battle *b, int u);
/* Unit u plays as an AC unit (its acu and a_* build numbers set): its AI
 * starts afresh. Called again by acr_gen1_unit_set_kind (mission start,
 * respawn), which leaves AC units to it. */
void acr_gen1_unit_set_acu(acr_gen1_battle *b, int u);
/* A mission's streak (m14's security system, 0x800A2564): one shot from
 * `from` (game axes, world units) straight at fighter `at` (the game: its
 * feet; ACR: half its height up, a stand-in for ACR's hit test),
 * `speed` world units a tick, ending after `reach`; attack `attack`
 * (solid), impact `impact`. The game's has no owner (spawner argument 0);
 * ACR's shots need one, so unit `owner` stands in (its own side's units
 * are then passed: a stand-in, owner decision 2026-12-03). */
void acr_gen1_battle_streak(acr_gen1_battle *b, int owner, const int32_t from[3], int at,
                            int32_t speed, int32_t reach, uint16_t attack, uint8_t impact);
/* Damage a unit takes from a hit (0x8007AEA4). */
int32_t acr_gen1_unit_damage(uint16_t attack, int energy, int8_t n);
/* Picks every fighter's target now (the step does this itself; call it
 * once after setting a fight up so the first frame shows the right one). */
void acr_gen1_battle_retarget(acr_gen1_battle *b);
/* The same, with each fighter's switch-target press (act[] one per fighter, or NULL). */
void acr_gen1_battle_retarget_acts(acr_gen1_battle *b, const acr_gen1_actions act[]);

/* Can the fighter fire its current weapon in its present stance? */
int acr_gen1_stance_ok(const acr_gen1_fighter *f);
/* Start standing up from the cannon stance (state 0x23): as long as the kneel went down. */
void acr_gen1_stand_up(acr_gen1_battle *b, acr_gen1_fighter *f);

/* Does fighter i's sight see its target for weapon w: inside the outer
 * lock box and the FCS range (lock record +0x16 bit 1)? */
int acr_gen1_in_lock_box(const acr_gen1_battle *b, int i, const acr_gen1_weapon *w);
/* The same for any target t (an enemy fighter or ACR_GEN1_UNIT id): each
 * enemy in the box gets its own marker (missiles, 2026-12-01). */
int acr_gen1_in_lock_box_of(const acr_gen1_battle *b, int i, int t, const acr_gen1_weapon *w);

/* For the computer pilots (2026-12-04): would the shots of fighter i's
 * current weapon, fired now, meet the stage before they reach its target?
 * Each shot of a trigger is walked from where it would start (the weapon's
 * own barrels, both sides of a paired or alternating weapon, a missile's
 * tube) the way it would fly: a locked gun along the lock's aim (the lead
 * point), an unlocked one, rockets and timed shells along the facing, a
 * missile straight at the target; as far as the target is, less its hit
 * cylinder. 1 when any of them meets the stage. 0 with no stage, no living
 * target, and for what isn't judged: the blade, mines, falling bombs and
 * missiles that leave straight up. Reads the fight only (no random numbers,
 * nothing changed), so asking never alters a match. */
int acr_gen1_battle_shot_blocked(const acr_gen1_battle *b, int i);

/* What fighter i aims with (presentation only), as the game's fire routines
 * set it every tick (VS 0x80080DF4, 0x800800E4): returns the selected
 * weapon's aim table (-1: none, e.g. during a blade swing) and the aim
 * angles (4096 a turn): x = down (+) / up (-), the angle to the target while
 * it is in the weapon's lock box, else the view tilt; y or z = the target's
 * angle off the facing (+ = to the right) while in the box, else 0.
 * Straight-firing weapons (rockets) follow the tilt only. */
int acr_gen1_aim(const acr_gen1_battle *b, int i, int16_t aim[3]);

/* The aiming guide: the manual-aim reticle of rockets and the other weapons
 * with sight bit 1 (Phantasma VS HUD sight 0x8004FC6C, Master of Arena
 * 0x800576E0; ACG1PLUS docs/research/mapping/manual-reticle.md). Three
 * short dashes, GUIDE_HALF either side, GUIDE_GAP apart along the way the
 * shot will go, that march outward GUIDE_STEP a tick and start over every
 * 4 ticks (the dash nearest the AC is GUIDE_START + GUIDE_STEP x step out).
 * - With a target in the weapon's lock box (energy cannons, weapon arms)
 *   they run toward the target's middle, from GUIDE_START out along the
 *   level facing.
 * - Otherwise, and always for straight-firing weapons (rockets clear the
 *   lock every tick, VS 0x80078CF8), straight down the facing at the view
 *   tilt: where an unlocked shot goes.
 * Returns 0 when the selected weapon has no guide (missiles never get one)
 * or is stowed. dash[k][0] / [1] = the ends of dash k (k = 0 nearest), in
 * world units from the AC's position (y + down, as the battle); step 1-4. */
#define ACR_GEN1_GUIDE_HALF  150
#define ACR_GEN1_GUIDE_GAP   2048
#define ACR_GEN1_GUIDE_STEP  1024
#define ACR_GEN1_GUIDE_START 1024
typedef struct acr_gen1_guide {
    int32_t dash[3][2][3];
    uint8_t step;
    uint8_t on_target;
} acr_gen1_guide;
int acr_gen1_aim_guide(const acr_gen1_battle *b, int i, acr_gen1_guide *g);

/* The chase camera's swing (VS 0x8008774C, once a tick): its pitch / yaw
 * offsets turn toward
 * - 3/4 of the target's angle from the view, 64 a tick, while the latest
 *   missile launched at it is still flying (player block +0x1C);
 * - else 1/2 of it, 20 a tick, while the target is in the selected
 *   weapon's sight (lock record +0x16 bit 1: inside the outer lock box);
 * - else back to 0, 20 a tick.
 * The camera then looks along facing + yaw offset, at view tilt + pitch
 * offset (clamped to +-800), so it swings toward the target and the FCS
 * box, which stays on the AC's facing, drifts off the screen's centre
 * (VS chase camera 0x800878FC, HUD sight 0x800576E0). Run by the battle;
 * angles in 4096 a turn, pitch + = up, yaw + = right. */
#define ACR_GEN1_CAM_PITCH_MAX 800

/* Out of area for fighter i (the stage's boxes, acr_gen1_stage_bound):
 * 0 inside, 1 inside box 0 but outside one inner box (the warning), 2
 * inside box 0 and outside both inner boxes (that side loses). 0 on a
 * stage without the boxes, and outside box 0. */
int acr_gen1_battle_out_of_area(const acr_gen1_battle *b, int i);

/* How a round stands (VS main loop end checks): 0 still fighting, 1 or 2 that
 * team won (team 0 / 1; in 1v1 the player), 3 a draw. Knock-out: a team
 * whose ACs are all down loses, both teams down is a draw; out of area
 * counts as down. Time up: the higher total AP wins, equal is a draw. */
int acr_gen1_battle_result(const acr_gen1_battle *b, int time_up);
/* The same for any number of teams (2026-12-12, big matches): the team that
 * won (0..ACR_GEN1_MAX_TEAMS - 1), ACR_GEN1_FIGHTING, or ACR_GEN1_DRAW. The
 * last team with an AC standing wins; all down at once is a draw; time up:
 * the highest total AP. acr_gen1_battle_result is this seen from team 0
 * (1 team 0 won, 2 another team won, 3 a draw); with two teams both read
 * the same as before. */
#define ACR_GEN1_FIGHTING (-1)
#define ACR_GEN1_DRAW     (-2)
int acr_gen1_battle_winner(const acr_gen1_battle *b, int time_up);
/* How many teams the fighters are on (the highest team + 1, at least 2). */
int acr_gen1_battle_teams(const acr_gen1_battle *b);

/* An enemy AC's record weapon as a weapon the battle can fire (enemy-ac.md
 * 12.1): the player weapon `part` whose shot it is (look, speed, spread,
 * pellets, missile flight; the platform reads it from the part file), with
 * the record's own attack, impact and hit flags (0x20 energy, 0x40 smoke,
 * 0x80 burn), no ammunition, and the range the record hands the shot: a
 * gun's range + 400 (0x800A54BC), a cannon's own (0x800A4FC8). */
struct acr_gen1_eac_weapon;
void acr_gen1_eac_shot_weapon(const struct acr_gen1_eac_weapon *rw, const acr_gen1_weapon *part, acr_gen1_weapon *out);

/* The weapon a shot flies and hits as: a fighter's, an enemy AC's record
 * weapon (acr_gen1_shot.eac), or NULL (a plain unit shot, a blade wave). */
const acr_gen1_weapon *acr_gen1_battle_shot_weapon(const acr_gen1_battle *b, const acr_gen1_shot *s);

#endif
