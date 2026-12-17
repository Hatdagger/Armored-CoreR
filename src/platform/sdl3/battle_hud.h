/* The Gen 1 battle HUD, drawn as Master of Arena draws it
 * (docs/research/gen1-hud.md): the game's own HUD pictures (acr-import
 * writes them to <import>/hud), placed on the PS1's 320 x 240 screen as
 * measured from the game.
 *
 * Framing: the PS1 screen is 4:3. ACR_HUD_FRAME_43 keeps the whole layout
 * in the middle 4:3 of a wider view (default); ACR_HUD_FRAME_WIDE moves the
 * left and right columns out to the view's edges. Views narrower than 4:3
 * (split screen) shrink the layout to fit. */
#ifndef BATTLE_HUD_H
#define BATTLE_HUD_H

#include <stdint.h>

enum { BATTLE_HUD_FRAME_43 = 0, BATTLE_HUD_FRAME_WIDE = 1 };

/* Warning boxes, bottom right, as the game shows them. */
enum { BATTLE_HUD_MSG_HIT = 1, BATTLE_HUD_MSG_DAMAGED = 2, BATTLE_HUD_MSG_LEAVING_AREA = 4,
       BATTLE_HUD_MSG_ARMOR_LOW = 8, BATTLE_HUD_MSG_CHARGING = 16, BATTLE_HUD_MSG_SYSTEM_ERROR = 32 };

/* The energy bar's height in PS1 pixels (arena engine 0x80057020). */
#define BATTLE_HUD_BAR 157

#define BATTLE_HUD_MAX_WEAPONS 4
#define BATTLE_HUD_MAX_OTHERS 112  /* co-op ACs and mission units (72 before 2026-12-12) */

typedef struct battle_hud_weapon {
    const char *name;
    int ammo, ammo_max;      /* ammo_max 0: no ammo count (blade, energy weapons) */
} battle_hud_weapon;

typedef struct battle_hud_state {
    int ap, ap_max;          /* ap_max: the AC's full AP (the digits redden at a tenth) */
    int energy, energy_max, red_zone;
    int drained;
    int enemy_ap;            /* < 0: no enemy */
    int heading;             /* the AC's facing, 4096 a turn */
    battle_hud_weapon weapon[BATTLE_HUD_MAX_WEAPONS];
    int weapons, current;
    int radar_range;         /* 0: no radar fitted: the game's no-radar screen (square
                                frame, centre dot), no blips */
    int enemy_dx, enemy_dz;  /* enemy minus own position, world units (engine axes) */
    int enemy_up;            /* how far above (+) or below (-) the AC, world units */
    /* The stage's area boxes on the radar (Phantasma 0x8004E85C): [0] the
     * inner warning box (yellow), [1] the limit (red), as offsets from the
     * AC (box minus own position, world units, engine axes). Shown only
     * while area_lines (the AC inside the stage's outer box). */
    int area_lines;
    struct { int x0, z0, x1, z1, on; } area_box[2];
    /* Our missions' fence (ours, not the disc's): a side of the limit box
     * [1] past the radar's range shows as a short arc on the radar's rim
     * in its direction, so the perimeter is on the radar from anywhere. */
    int area_far;
    int enemy_on_radar;
    /* Co-op: the other ACs on the radar (not the target): enemies orange, teammates light blue. */
    struct { int dx, dz, up, ally; } other[BATTLE_HUD_MAX_OTHERS];
    int others;
    unsigned messages;       /* BATTLE_HUD_MSG_* */
    int recording;           /* REC: only while the game records replay data
                                (arena and VS fights, never missions) */
    const char *ac_name;
    int time_ms;             /* round clock; < 0: none (shown above the radar) */
    /* Our Uplink Hack missions (acr_gen1_mspec.h uplink, 2026-12-13): the
     * hack's bar under the compass (permille done, state ACR_UPLINK_*) and
     * the zone on the radar (its middle as an offset from the AC, engine
     * axes, and its radius). uplink_on 0: none. */
    int uplink_on, uplink_permille, uplink_state;
    int uplink_dx, uplink_dz, uplink_r;
    /* A versus mission's attacking side (team 1, 2026-12-13): the same bar,
     * read the other way (STOP THE HACK: red while it climbs, green when
     * contested). */
    int uplink_attacker;
    /* A mission's boss AC (2026-12-17, acr_gen1_battle.c "Boss ACs"): its
     * name, AP (permille of its full AP) and phase (1-3) in a bar under the
     * compass, notched at the phase changes, and the special move it is
     * winding up (ACR_GEN1_BOSS_MOVE_*, 0 none) as a flashing warning.
     * boss_on 0: none. */
    int boss_on, boss_permille, boss_phase, boss_warn;
    const char *boss_name;
    /* [Gen2] Phase B step B1: the player flies an Armored Core 2 AC. With
     * gen2.on the Gen 1 AP digits, energy bar and compass give way to an
     * AC2-style set: AP top centre with its bar (and the enemy's AP under
     * it), the AC2 energy bar bottom centre (its red zone; the caller sets
     * BATTLE_HUD_MSG_CHARGING from the AC2 bar), the
     * heat gauge over it (OVERHEAT), OVER BOOST while it charges or burns,
     * and the speed in km/h bottom left, one decimal as AC2 shows it.
     * 2026-12-17: with an import that has AC2's HUD pictures (gen2/ac2/hud)
     * AC2's own HUD is drawn instead (battle_hud_gen2.c); these gauges stay
     * for older imports. */
    struct {
        int on;
        int energy, energy_max, red_zone, charging;
        int heat, heat_limit, overheat;      /* any units, the same for both */
        int kmh_x10;                         /* speed, tenths of km/h */
        int ob;                              /* 1 charging, 2 burning */
        /* AC2's own HUD (battle_hud_gen2.c, docs/research/gen2-hud.md):
         * the head's maker picks one of its two designs (0 Zio's rounded
         * frames, 1 the others' angular ones); each weapon's slot names
         * its row (0 right arm, 1 back left, 2 back right, 3 inside);
         * the altitude tapes read alt (AC2 units above the floor). */
        int maker;
        int slot[BATTLE_HUD_MAX_WEAPONS];
        int locked;                          /* LOCKED lit: the FCS has a lock */
        float alt;
        int scope;                           /* the radar screen's picture, 0-3 */
        /* The AC's radar (acr_gen2_radar): its range in AC2 units (0: no
         * radar, no blips) and the frames between sweeps; the blips stand
         * still between sweeps as AC2's do. The other ACs' up (other[].up,
         * enemy_up) colours them by height. */
        float radar_range;
        int radar_scan;
        int pane;                            /* split screen: whose pane (0, 1): each keeps its own sweep */
        /* its extension (acr_gen2_ext.h), bottom right: type and state,
         * NULL for none; ext_ammo -1 for one with no shots */
        const char *ext_type, *ext_state;
        int ext_ammo, ext_on;
    } gen2;
} battle_hud_state;

/* [Gen2] Armored Core 2's own battle HUD, drawn for gen2.on as the game
 * draws it (battle_hud_gen2.c): its pictures are <import>/gen2/ac2/hud
 * (acr-import). 0 until an import with them is there; battle_hud_draw
 * falls back to the first-guess gauges then. */
int  battle_hud_gen2_ready(const char *import_dir);
void battle_hud_gen2_draw(const battle_hud_state *s, float hud_w, int frame);
/* AC2's sight, missile cursor, aiming guide and lock-on markers
 * (battle_hud_gen2.c, from 0x158F50), for an AC2 AC you fly. 0 from
 * _sight_ok until an import with the sight pictures (hud/sight-*.png) is
 * there: the Gen 1 ones are drawn then. Points are HUD grid positions;
 * `width` the line width DISPLAY > LOCK SIGHT asks for. kind: 0 guns and
 * rockets, 1 missiles, 2 back cannons; distance in AC2 units. */
int  battle_hud_gen2_sight_ok(void);
void battle_hud_gen2_sight(const float hx[8], const float hy[8], float width, int locked);
void battle_hud_gen2_missile_cursor(float hud_w, int frame, float hx, float hy, float width);
void battle_hud_gen2_guide(float x0, float y0, float x1, float y1, float width);
void battle_hud_gen2_lock_marker(float hud_w, int frame, float hx, float hy, int kind, int locked, int distance, int locks);

/* Loads the PNGs in <import_dir>/hud. 0 if the import has no HUD pictures (an
 * older import): the HUD is then drawn with plain text and boxes. */
int  battle_hud_load(const char *import_dir);
int  battle_hud_ready(void);

/* Draws into the current HUD rectangle (acr_render_hud), hud_w x 480. */
void battle_hud_draw(const battle_hud_state *s, float hud_w, int frame);

/* The layout's transform for this view, for the parts the PC shell draws
 * itself: PS1 screen x, y (320 x 240) to the HUD grid. `anchor` -1 left
 * column, 0 middle, 1 right column. */
void battle_hud_point(float hud_w, int frame, int anchor, float x, float y, float *hx, float *hy);

/* Text in the game's small HUD fonts at a PS1 screen position, for the
 * shell (LOCK and the like). big: 6 x 7 letters, else 4 x 5. */
void battle_hud_text(float hud_w, int frame, int anchor, float x, float y, const char *text, int big,
                     uint8_t r, uint8_t g, uint8_t b);

/* The game's big round words (layer 2 of the HUD sheet), centred:
 * WIN, LOSE, DRAW, TIME UP. y is the top, PS1 screen lines. */
enum { BATTLE_HUD_WIN, BATTLE_HUD_LOSE, BATTLE_HUD_DRAW, BATTLE_HUD_TIME_UP };
void battle_hud_word(float hud_w, int frame, int word, float y, uint8_t r, uint8_t g, uint8_t b);
/* The end of a fight, dressed up (docs/CHANGELOG.md, 2026-12-17 "End banner"):
 * a dark band opens across the view at HUD y (480 grid), `h` tall, a line
 * shoots in along its top and bottom, a flash, and `text` (may be NULL: the
 * band alone, behind the disc's WIN / LOSE) closes in from wide-spaced
 * letters. `t_ms` since the fight ended. ACR_NO_FLAIR=1: nothing drawn. */
void battle_hud_end_banner(float hud_w, float y, float h, const char *text, int t_ms, uint8_t r, uint8_t g, uint8_t b);
/* How dark the banner's band is (150 as standard): lighter while the end
 * camera shows the ACs behind it (end_cam.h). */
void battle_hud_end_banner_shade(int alpha);
/* The round's start, big and green in the middle: READY (ready = 1), else GO. */
void battle_hud_start_word(float hud_w, int frame, int ready);

/* Lock-on markers on a target (VS 0x80057B8C guns, 0x80057E8C missiles),
 * centred on (hx, hy) in HUD units: the game's brackets (guns) or bars
 * (missiles), dark green (the player's HUD COLOR, hud_look.h) before a lock
 * and dark red once locked, with a
 * leader line to the distance or LOCK, and for missiles one numbered box
 * per missile locked on (up to 4). */
void battle_hud_lock_marker(float hud_w, int frame, float hx, float hy, int missile, int locked, int distance, int locks);
/* The missile lock cursor (VS 0x800580EC): the diamond, centred on (hx, hy). */
void battle_hud_missile_cursor(float hud_w, int frame, float hx, float hy);

/* The FCS lock sight (VS 0x800576E0): the octagon through its eight
 * corners, HUD units, in the HUD's colour (red once `locked`). `width` 0 is
 * the game's hairline; more fills a band that wide inside the line
 * (hud_look_sight_width: DISPLAY > LOCK SIGHT). The outer edge is the same
 * at every width. */
void battle_hud_sight(const float hx[8], const float hy[8], float width, int locked);

#endif
