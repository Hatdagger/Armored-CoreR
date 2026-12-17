/* Gen 2 AI: Armored Core 2's arena pilot, ported from SLUS_200.14 (the AI
 * step 0x132680 and everything it calls). docs/research/gen2-arena-ai.md
 * has what each part does and the addresses; the names here follow it.
 *
 * The game's AI drives its AC through a pad word, exactly like a player:
 * every frame it looks at the fight, picks a behaviour by score from the
 * Raven's own tables (the pilot data on the disc, 0x2000 bytes), picks a
 * weapon, moves, aims, fires, dodges missiles, and the button timers hold
 * or delay each decision as the pilot's reaction allows. This module does
 * the same: the caller fills an acr_gen2_ai_world (both ACs as the AI sees
 * them, in the game's units) once an AC2 frame, calls acr_gen2_ai_step and
 * gets the pad word back. Turning that into the AC2 body's buttons and the
 * battle's actions is the caller's (the ACR_GEN2_PAD_* bits below are
 * AC2's default layout).
 *
 * Units and axes are the game's: metres, radians, y down; an AC at yaw 0
 * faces -z (acr_gen2_move.h).
 *
 * Everything in the AI step is ported, the blade and shield special moves
 * (+0x2630) and the extension plans (+0x26C0) included. Unit fields the
 * port has no source for yet are in acr_gen2_ai_unit with the game's
 * offset; 0 is what an arena Raven's AC has as far as is known.
 *
 * Gen 2 PR (project "Gen 2 Research"). Behind ACR_GEN2. */
#ifndef ACR_GEN2_AI_H
#define ACR_GEN2_AI_H

#include <stdint.h>

/* The pad word (PS2 bit order, AC2's default layout). */
#define ACR_GEN2_PAD_EXT       0x0002u   /* L3: extension */
#define ACR_GEN2_PAD_OB        0x0004u   /* R3: overboost */
#define ACR_GEN2_PAD_FWD       0x0010u
#define ACR_GEN2_PAD_TURN_R    0x0020u
#define ACR_GEN2_PAD_BACK      0x0040u
#define ACR_GEN2_PAD_TURN_L    0x0080u
#define ACR_GEN2_PAD_LOOK_UP   0x0100u   /* L2 */
#define ACR_GEN2_PAD_LOOK_DOWN 0x0200u   /* R2 */
#define ACR_GEN2_PAD_LEFT      0x0400u   /* L1: strafe left */
#define ACR_GEN2_PAD_RIGHT     0x0800u   /* R1: strafe right */
#define ACR_GEN2_PAD_CHANGE    0x1000u   /* triangle: change weapon */
#define ACR_GEN2_PAD_BLADE     0x2000u   /* circle: blade (shield) */
#define ACR_GEN2_PAD_BOOST     0x4000u   /* cross */
#define ACR_GEN2_PAD_FIRE      0x8000u   /* square */

#define ACR_GEN2_AI_PILOT_BYTES 0x2000   /* the Raven record from +0x1170 */
#define ACR_GEN2_AI_SLOTS       32       /* behaviour slots */
#define ACR_GEN2_AI_WEAPONS     8
#define ACR_GEN2_AI_NONE        0xFFu    /* no such part */

/* One weapon slot (unit +0x8B0 + 0x80 i). */
typedef struct acr_gen2_ai_weapon {
    uint8_t  row;          /* +0x0: the weapon row (acr-import gen2_weapon_row) */
    uint8_t  cls;          /* +0x4: row byte 0 (1 missiles, 2 back cannons that kneel) */
    uint8_t  type;         /* +0x6: 0 arm weapon, 1 back R, 2 back L, 3 inside, 4 / 5 back (radar), 6 weapon arms */
    uint8_t  reload;       /* +0xB: frames between shots */
    uint8_t  max_locks;    /* +0xC: 0 = never locks (rockets) */
    uint8_t  energy;       /* +0x2C flag 0x20: an energy weapon */
    uint16_t ammo, ammo_max;   /* +0x18, +0x1A */
    uint16_t cost;         /* +0x1C: energy a shot */
    float    range;        /* +0x20: metres */
} acr_gen2_ai_weapon;

/* One AC as the AI reads it (unit fields). */
typedef struct acr_gen2_ai_unit {
    float    pos[3], prev[3], vel[3];   /* +0x50, +0x70 (last frame), +0x90 */
    float    yaw, yaw_speed;            /* +0x64, +0xA8 */
    float    pitch, pitch_speed;        /* +0x30, +0x40: the view's tilt */
    float    ground_y;                  /* +0xAC: the ground under it (y down) */
    float    height;                    /* +0xC30 */
    float    headroom;                  /* +0xDA8: room above (vertical missiles, hovering) */
    float    gravity;                   /* +0xBA0: speed lost a frame rising */
    float    turn_accel, turn_max;      /* +0xB6C, +0xB70 */
    int32_t  energy, energy_max;        /* +0x08, +0xB40 */
    int32_t  red_zone, refill;          /* +0xB44, +0xB4C (refill a frame standing) */
    int32_t  blade_cost;                /* +0xB64 */
    int32_t  ap, ap_max;                /* +0x04, +0x800 */
    uint8_t  state;                     /* +0x0C: ACR_GEN2_ST_* */
    uint8_t  leg_kind;                  /* +0x7A0: 0 two legs, 1 caterpillar, 2 four legs, 3 hover */
    uint8_t  pilot_kind;                /* +0x7A1 */
    uint32_t build_flags;               /* +0x7A0 as a word, bits 16 and up: acr_gen2_ai_build_flags */
    uint8_t  charging;                  /* +0x10 bit 2 */
    uint8_t  airborne;                  /* +0x0E bit 0 */
    int16_t  stun;                      /* +0xEA */
    uint8_t  target_set;                /* +0x130 != 0: the FCS has a target */
    uint8_t  locked;                    /* +0x13E bit 1: locked on */
    uint8_t  locks;                     /* +0xFA: missile locks */
    uint8_t  current;                   /* +0x1C: weapon in hand */
    uint8_t  arm;                       /* +0xB32: 0 / 1 a blade (two kinds), 2 a shield, 3 none
                                           (acr_gen2_ai_arm_kind) */
    uint8_t  left_kind;                 /* the left-arm part's kind (record w7 low byte, part +0x80):
                                           0 / 1 blades, 2 shields; ACR_GEN2_AI_NONE: no left-arm part */
    uint8_t  arms_type;                 /* the arms' type (w11 low byte, part +0x88): 2 blade arms */
    uint8_t  ext_kind;                  /* the extension's kind (w7 low byte, part +0x80), ACR_GEN2_AI_NONE */
    uint8_t  ext_on;                    /* +0x1860: the extension is switched on */
    uint16_t ext_ammo;                  /* +0xAC8: the extension's ammunition (interceptors) */
    uint8_t  shield_up;                 /* +0x19 == 1: the shield is raised */
    float    shield_cover[2];           /* +0x87C / +0x880: the shield's pitch / yaw cover, radians */
    uint8_t  lock_busy;                 /* +0xFC: missile locks are still being gathered (see the doc) */
    uint8_t  lock_full;                 /* +0x13A == 1: the missile locks are full (see the doc) */
    int16_t  jammed;                    /* +0xC8C */
    int16_t  missile_out;               /* +0xC94 */
    uint8_t  weapons;                   /* +0xB30 */
    acr_gen2_ai_weapon w[ACR_GEN2_AI_WEAPONS];
} acr_gen2_ai_unit;

/* The nearest projectile flying at the AC (0x1239C0, within 300 m). */
typedef struct acr_gen2_ai_shot {
    int32_t id;            /* a new id is a new projectile; 0 = none */
    float   pos[3], vel[3];
} acr_gen2_ai_shot;

/* What the stage tells the AI. */
typedef struct acr_gen2_ai_world {
    acr_gen2_ai_unit self, target;
    /* The stage block's area (+0x170..+0x1A0): the inner bound, where a
     * Raven means to stay, and the outer bound. */
    float in_max[3], in_min[3], out_max[3], out_min[3];
    uint8_t line_clear;    /* nothing between the two ACs (0x14F1B0) */
    acr_gen2_ai_shot shot;
    /* Free distance from `from` along the unit vector `dir` (at most max);
     * NULL: nothing in the way. */
    float (*ray)(void *ctx, const float from[3], const float dir[3], float max);
    void *ray_ctx;
} acr_gen2_ai_world;

/* A behaviour's working copy (state +0x130 + 0x110 k). */
typedef struct acr_gen2_ai_beh {
    uint8_t  id, step, flag;            /* +0, +2, +0xE4 */
    uint8_t  slot;                      /* its slot in the pilot data */
    int32_t  count;                     /* +8 */
    float    weight, cap, floor_, w18;  /* +0xC, +0x10, +0x14, +0x18 */
    float    way[4];                    /* +0x1C..: leanings toward the four ways of moving */
    float    drift[4];                  /* +0x2C..: how far those drift */
    uint16_t shortest, longest;         /* +0x3C, +0x3E */
    uint8_t  cond[2][4];                /* the weapon-table row's two tests (+8, +0xC) */
    float    f[8];                      /* +0x50..: its own numbers (init) and scratch */
    int32_t  i[2];
} acr_gen2_ai_beh;

/* A weapon's AI (state +0x2330 + 0xC0 i). */
typedef struct acr_gen2_ai_wpn {
    float    base, floor_, ceil;        /* +0x0 (+0x4 the start), +0x8, +0xC */
    float    lock_chance, free_chance;  /* +0x10, +0x14 */
    float    hit_gain, pref;            /* +0x18, +0x1C */
    uint16_t shortest, longest;         /* +0x20, +0x22 */
    uint16_t lock_frames;               /* +0x24 */
    uint8_t  style;
    uint8_t  standing;                  /* style 3 without the kneel (0x137D68: build bit 17) */
    uint8_t  table;                     /* which of the four tables */
    uint8_t  cone[2];                   /* table +0x40C / +0x40D (style 1 may reset them) */
    int32_t  s[4];                      /* +0x30..: the style's own counters */
    float    last[3];                   /* style 4: where it last fired */
} acr_gen2_ai_wpn;

/* A button timer (state +0x26CC.. 0x2E each). */
typedef struct acr_gen2_ai_timer {
    uint16_t delay, hold, state, count, pending;
    uint8_t  rd, wr;
    uint16_t ring_n[8], ring_bits[8];
} acr_gen2_ai_timer;

typedef struct acr_gen2_ai {
    const uint8_t *pilot;               /* P: ACR_GEN2_AI_PILOT_BYTES */
    uint32_t seed;                      /* rand() (newlib's) */
    uint32_t frame;                     /* the game's frame counter (gp-0x4E30) */
    uint32_t pad, pad_prev;             /* +0xC, +0x10 */
    float    drift_chance;              /* +0x34 */
    float    shot_radius;               /* +0x38 */
    float    dodge_chance;              /* +0x3C */
    float    height_pref, height_pref2; /* +0x44, +0x48 */
    uint16_t reaction;                  /* +0x4C: frames the target is seen late */
    float    look_zone, turn_zone[2];   /* +0x54, +0x58, +0x5C */
    float    step[4];                   /* +0x24..: the drift steps */
    float    drift[4];                  /* +0x110..: the drifting leanings */
    /* sensing */
    float    pref;                      /* +0xC8 */
    float    dist, energy_share, ground_dist;  /* +0xCC, +0xD0, +0xD4 */
    float    d[3];                      /* +0xE0: delayed target - self */
    float    pitch_to, bearing;         /* +0xF0, +0xF4 */
    float    rel_yaw, rel_pitch;        /* +0x100, +0x104 */
    float    from_target, from_target_pitch;   /* +0x108, +0x10C */
    float    range_self, range_target;  /* +0x2804, +0x2808 */
    uint16_t target_still;              /* +0x303A */
    /* behaviours */
    uint8_t  behs;                      /* +0x121 */
    acr_gen2_ai_beh beh[ACR_GEN2_AI_SLOTS];
    int32_t  cur;                       /* +0x27E4, -1 none */
    int32_t  frames, cur_short, cur_long;   /* +0x27EC, +0x27F0, +0x27F4 */
    int32_t  stuck;                     /* +0x2810 */
    uint32_t flags;                     /* +0x27E0: bit 0 no dodge, bit 1, bit 2 */
    /* weapons */
    uint8_t  pick;                      /* +0x120 */
    int32_t  w_frames, w_short, w_long; /* +0x27F8, +0x27FC, +0x2800 */
    acr_gen2_ai_wpn wpn[ACR_GEN2_AI_WEAPONS];
    /* the target's history: 64 frames */
    float    hist_pos[64][3], hist_yaw[64], hist_pitch[64];
    uint8_t  hist_w;
    /* the missile dodge */
    int32_t  shot_seen;                 /* +0x302C */
    uint8_t  dodge;                     /* +0x3038 */
    acr_gen2_ai_timer timer[6];         /* moves, (unused), turns, cross, square, circle */
    uint32_t build_flags;               /* the own AC's, at the start (the cannon style reads it) */
    /* the special move (+0x2630): 0 / 1 blade, 2 shield, 3 none */
    struct {
        uint8_t  type, plan;            /* plan: 0 none, 1 blade (0x133A40), 2 shield (0x133E70) */
        uint16_t step;                  /* +2 */
        int32_t  count;                 /* +4: frames in this step */
        int32_t  n[2];                  /* +8 / +0xC: frames the target has been in window 1 / 2 */
        int32_t  frames[2];             /* +0x10 / +0x24: frames it must be */
        float    energy[2];             /* +0x14 / +0x28: the energy share it needs */
        float    angle, angle2;         /* +0x18 (both windows use it), +0x2C (set, never read) */
        float    dmin, dmax[2], hmax[2];/* +0x30; +0x1C / +0x34; +0x20 / +0x38 */
        int32_t  held;                  /* shield +0x40: frames raised */
        float    up, down;              /* shield +0x44 / +0x48: energy to raise, energy to drop it */
        int32_t  hold;                  /* shield +0x4C: frames it stays up at least */
    } sp;
    /* the extension (+0x26C0): 0 none, 1 back boost (0x1343F8), 2 idle (0x134588),
     * 3 on after a second (0x134590 / 0x1346E8), 4 the choice (0x134738),
     * 5 the interceptor against EWM-FIN-B00 (0x1345E0) */
    struct {
        uint8_t  plan;
        uint16_t step;                  /* +0 */
        int32_t  count;                 /* +4 */
    } ext;
} acr_gen2_ai;

/* The build bits the AI reads (+0x7A0 as a word, set by the AC set-up
 * 0x145F30): bit 16 / 17 / 18 / 22 / 25 by the leg kind (table 0x3C8E48:
 * two legs 16; four legs 16, 17; caterpillar 17, 18, 22; hover 22, 25),
 * 17 and 18 for pilot kind 4 and up, 26 for pilot kind 2 and up. Bit 17 =
 * back cannons fire standing (no kneel); bit 26 = the blade's jump slash. */
uint32_t acr_gen2_ai_build_flags(uint8_t leg_kind, uint8_t pilot_kind);

/* +0xB32 (0x146FB8): the left-arm part's kind (0, 1, 2; 3 for any other),
 * or with no left-arm part, 0 for blade arms (arms_type 2), else 3. */
uint8_t acr_gen2_ai_arm_kind(uint8_t left_kind, uint8_t arms_type);

/* Set up for a fight (0x133460). pilot: the Raven's 0x2000 bytes (kept, not
 * copied); w: the world as at the start (the weapons, the target). */
void acr_gen2_ai_init(acr_gen2_ai *ai, const uint8_t *pilot, const acr_gen2_ai_world *w, uint32_t seed);

/* One AC2 frame (0x132680): the pad word. */
uint32_t acr_gen2_ai_step(acr_gen2_ai *ai, const acr_gen2_ai_world *w);

/* A hit (0x1331D0): by = 1 the AI hit the target, 0 the AI was hit;
 * damage in AP. The behaviour running and the weapon in hand learn from it. */
void acr_gen2_ai_hit(acr_gen2_ai *ai, const acr_gen2_ai_world *w, int by, int32_t damage);

/* The score shapes (0x130A18, 0x130A80, 0x130AF0), for the tests. */
float acr_gen2_ai_rise(float x, float a, float b);
float acr_gen2_ai_fall(float x, float a, float b);
float acr_gen2_ai_peak(float x, float a, float b);

#endif
