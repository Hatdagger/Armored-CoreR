/* Mission specs: a mission written down as data (the "logic half"), read
 * at the start of a mission and played back by a small trigger list, so no
 * mission is hard-coded in the engine.
 *
 * The format is ACG1PLUS's acg1-mission-spec/1 (docs/research/missions/moa/
 * mission-spec.md on branch missions/moa-unit-kinds). The specs are research,
 * not game data, so they ship with Armored-CoreR (data/missions/moa/, built
 * into the program). Everything that is game data (where things are, AP,
 * the radio lines' words, the map sections) comes from the player's own
 * import, as for every other mission map.
 *
 * How a spec runs (mission-spec.md 2 and 3):
 * - Every tick each event's condition is checked; when it holds its actions
 *   run in order. "once" events fire one time only.
 * - Engine rules every mission shares: the start sequence (tick 0 frozen,
 *   COM line 151, sound 35 at tick 22, the fight goes at tick 36; none
 *   with "start_sequence": false), units
 *   appear when their map section is active (the player's section and the
 *   sections linked to it), "everything destroyed" counts placements made or
 *   not, and an ending waits 100 ticks.
 * - Cutscenes are skipped, but what they change still happens: the
 *   placements a cutscene takes are made at once, its "moves" end where
 *   they would, and its hook's "hook_does" actions run at once.
 *
 * The runner's state sits in the battle (acr_gen1_mission.run) so rollback
 * and netplay copy it with the rest; the compiled spec and the map sections
 * are read-only and only pointed to.
 *
 * No operating-system calls; integer only. */
#ifndef ACR_GEN1_MSPEC_H
#define ACR_GEN1_MSPEC_H

#include <stddef.h>
#include <stdint.h>

struct acr_gen1_battle;

/* ---- Placement sets (2026-12-12, bigger missions) ----
 * A set of placements by number (bit n = placement n). Placements 0-49 are
 * the map's own, 50 and up our files' added units (acr_gen1_custom.h). Was
 * one uint64_t (placements 0-63, 14 added units); two words now so a
 * mission can add up to ACR_GEN1_CUSTOM_ADDS units (30 AC units and more). */
#define ACR_GEN1_PLACEMENTS 128
typedef struct acr_gen1_pset { uint64_t w[2]; } acr_gen1_pset;
static inline int acr_gen1_pset_has(const acr_gen1_pset *s, int n) {
    return n >= 0 && n < ACR_GEN1_PLACEMENTS && ((s->w[n >> 6] >> (n & 63)) & 1);
}
static inline void acr_gen1_pset_add(acr_gen1_pset *s, int n) {
    if (n >= 0 && n < ACR_GEN1_PLACEMENTS) s->w[n >> 6] |= (uint64_t)1 << (n & 63);
}
static inline void acr_gen1_pset_or(acr_gen1_pset *s, acr_gen1_pset o) { s->w[0] |= o.w[0]; s->w[1] |= o.w[1]; }
static inline int acr_gen1_pset_any(acr_gen1_pset s) { return (s.w[0] | s.w[1]) != 0; }
static inline acr_gen1_pset acr_gen1_pset_all(void) { acr_gen1_pset s = { { ~(uint64_t)0, ~(uint64_t)0 } }; return s; }

/* ---- Map sections (acr-import's stages/MM/sections.txt) ----
 * The mission map's block 7 records (52 bytes, 512 of them): a box, flags
 * (file +0x28) and a list of links. Which section the player is in and
 * which are "active" follow the missions engine (MoA-US, read 2026-11-30):
 * - 0x8007F20C each frame clears the active set (0x801EA9E8) and calls
 *   0x800744A8 with the player's section: it sets that section, then each
 *   of its first +0x26 links (bits 0-8 the section); a link with bit 15
 *   also adds that section's own first +0x26 links (0x800743EC).
 * - 0x80074040(previous, position) finds the section: of the sections
 *   whose box holds the position (min <= p <= max on all three axes) and
 *   whose flag bit 9 is clear, the previous one wins (unless its flag
 *   bit 14 is set), else the one found earliest in the previous one's link
 *   list (bit 14 costs 0x400), else any; with none, the nearest centre
 *   (x + y + z distance) among the previous one and its links. The game
 *   walks a spatial grid for the candidates; here the lowest number goes
 *   first. */
#define ACR_GEN1_SECTIONS      512
#define ACR_GEN1_SECTION_LINKS 32768   /* mission 0: 320 sections, about 12,800 links */
typedef struct acr_gen1_section {
    int16_t  lo[3], hi[3];     /* box, game axes (x not mirrored, y down), world units */
    int16_t  centre[3];        /* +0x10 */
    uint32_t flags;            /* file +0x28: bit 9 never the player's section, bit 14 "weak" */
    uint16_t link, links;      /* first +0x26 entries of its list, in acr_gen1_sections.link */
    uint8_t  used;
} acr_gen1_section;
/* ---- Event points (map block 9; sections.txt "point" lines) ----
 * Position (game axes), the point's type and class (class = what the map's
 * block 8 says; 0xF8 zones / exit boxes, 0xF9 area boxes, 0xF4 watchers,
 * 0x33-0x37 pickups, ...), touch flags / size, and the 14 bytes of file
 * +16..+29: event 1 (kind, byte, u16, byte, byte), the one-shot byte, event
 * 2. For zones, bytes 0-5 are signed box limits (x 256): lo = pos + b[0..2]
 * x 256, hi = pos + b[3..5] x 256 (mission-spec.md 3.2). */
#define ACR_GEN1_POINTS 128
typedef struct acr_gen1_point {
    uint8_t  used;
    int16_t  type, cls;
    uint16_t flags, radius, height;
    int16_t  pos[3];
    uint8_t  b[14];
} acr_gen1_point;
typedef struct acr_gen1_sections {
    acr_gen1_point point[ACR_GEN1_POINTS];
    acr_gen1_section s[ACR_GEN1_SECTIONS];
    uint16_t link[ACR_GEN1_SECTION_LINKS];
    uint16_t links, count;     /* count: sections read (0 = none: everything appears at the start) */
} acr_gen1_sections;

/* Reads sections.txt. Returns how many sections were read. */
int acr_gen1_sections_parse(const char *text, acr_gen1_sections *out);
/* The section holding game-axes point p, given the one before (-1 none). */
int acr_gen1_section_find(const acr_gen1_sections *s, int previous, const int32_t p[3]);
/* The map section that stage area `area` is (the importer's number, as the
 * floor probe and the ray test give it): the section with the same box.
 * Areas and sections are the same chunk 8 records, but the importer leaves
 * the records with an empty box out when it numbers the areas (the Final
 * Mission's map has 18 of them), so the two numbers can differ. An area
 * that was moved (a lift, a ship, a door) is compared where the disc has
 * it. -1: none. */
struct acr_gen1_stage;
int acr_gen1_section_of_area(const acr_gen1_sections *s, const struct acr_gen1_stage *stage, int area);
/* The active set for a player in section `at` (512 bits). */
void acr_gen1_sections_active(const acr_gen1_sections *s, int at, uint32_t set[ACR_GEN1_SECTIONS / 32]);

/* ---- The compiled spec ---- */
#define ACR_GEN1_MSPEC_EVENTS 32
#define ACR_GEN1_MSPEC_CONDS  160
#define ACR_GEN1_MSPEC_ACTS   96
#define ACR_GEN1_MSPEC_NUMS   384
#define ACR_GEN1_MSPEC_UNITS  16
#define ACR_GEN1_MSPEC_FLAGS  16
#define ACR_GEN1_MSPEC_CUTS   8
#define ACR_GEN1_MSPEC_NOTES  24    /* what the runner can't do yet, by name */

/* Conditions (mission-spec.md 2.3). */
enum {
    ACR_MSC_TRUE, ACR_MSC_ALL, ACR_MSC_ANY, ACR_MSC_NOT,
    ACR_MSC_TICKS_AFTER_LOAD, ACR_MSC_AFTER_EVENT, ACR_MSC_TICKS_AFTER_CONTROL, ACR_MSC_TICKS_AFTER,
    ACR_MSC_DESTROYED, ACR_MSC_ALL_DESTROYED, ACR_MSC_LEFT_BELOW, ACR_MSC_AP_ZERO,
    ACR_MSC_SECTION_STATE, ACR_MSC_SECTION_GONE, ACR_MSC_PLAYER_IN_SECTION, ACR_MSC_PLAYER_BELOW_Y,
    ACR_MSC_TIMER_LEFT_LE, ACR_MSC_RADIO_IDLE, ACR_MSC_RADIO_SHOWING, ACR_MSC_FLAG,
    ACR_MSC_PLAYER_IN_BOX, ACR_MSC_POINT_GONE, ACR_MSC_POINT_USED, ACR_MSC_HOOK_EVENT,
    ACR_MSC_PLAYER_ON_FLOOR,   /* within `a` of the floor under the player (AC +0x2C; m1's win, 0x800A66A8) */
    /* {"every": {"after_event", "first", "ticks"}}: event `a` has fired and
     * it is `b` ticks after, or `b` + a whole number of `c` (m14's volley
     * counter 0x800A8598: 25 after the film, then every 26). */
    ACR_MSC_EVERY,
    /* {"idle_ticks": {"after_event", "ticks"}}: event `a` has fired and `b`
     * passes since (from the next) had no radio line up (m4's ending
     * counter 0x800A9CE4, raised only when 0x80058480 says idle). */
    ACR_MSC_IDLE_TICKS,
    /* {"damaged": n}: placement n is made and its AP is below its
     * placement's AP (m17 0x800A1FB8: object +0x168 != record +0x1A). */
    ACR_MSC_DAMAGED,
    /* {"field_left_le": n}: our mission files' waves (acr_gen1_custom.h):
     * at most n enemies are on the field: enemy-side units (team 1) still up
     * that aren't held back for a later wave, and squad ACs still up. */
    ACR_MSC_FIELD_LEFT_LE,
    /* {"player_near": {"x", "z", "r"}}: the player within r of (x, z), game
     * axes, any height (ours: our mission files' capture key, C20). */
    ACR_MSC_PLAYER_NEAR,
    ACR_MSC_PLAYER_IN_AREA,    /* our mission files' triggers: x0 <= x <= x1, z0 <= z <= z1 (game axes, any height) */
    ACR_MSC_UPLINK_DONE,       /* {"uplink_done": true}: the spec's uplink hack is complete (our files' `uplink`) */
    ACR_MSC_UNSUPPORTED        /* never holds (a condition the runner doesn't know) */
};
/* Actions (mission-spec.md 2.4). */
enum {
    ACR_MSA_NOTE, ACR_MSA_MESSAGE, ACR_MSA_SPAWN, ACR_MSA_CUTSCENE, ACR_MSA_END,
    ACR_MSA_SET_FLAG, ACR_MSA_CLEAR_FLAG, ACR_MSA_START_TIMER, ACR_MSA_STOP_TIMER,
    ACR_MSA_MUSIC, ACR_MSA_SOUND, ACR_MSA_UNLOCK, ACR_MSA_SECTION_COMMAND, ACR_MSA_RESPAWN_OFF,
    ACR_MSA_REMOVE_POINT, ACR_MSA_GIVE_PART, ACR_MSA_RAVEN_BEATEN, ACR_MSA_HOLD_CONTROLS,
    ACR_MSA_FADE, ACR_MSA_KEEP_ALIVE,
    ACR_MSA_FREEZE,            /* {"freeze": [n...]}: placement n stops (acr_gen1_unit.frozen; m14 0x800A24F4) */
    ACR_MSA_UNFREEZE,          /* {"unfreeze": [n...]}: placement n is released again (the disc re-runs its type handler; m16, m19) */
    ACR_MSA_STREAKS,           /* {"streaks": {...}}: points num[first..] fire at the player (acr_gen1_battle_streak) */
    ACR_MSA_BREAK_SECTIONS,    /* {"break_sections": [s...]}: a hit of 10,000 to each breakable (m4 0x800A3C9C) */
    ACR_MSA_HARDEN,            /* {"harden": [s...]}: our mission files: those breakables take no more hits (stay whole) */
    ACR_MSA_LOCK,              /* {"lock": {"sections", "message"}}: our mission files: those doors (and the pieces
                                * moving with them) locked, `message` their line when run into */
    /* {"fall": {"model", "from_point", "to_point", "speed", "ticks"}}: one of the map's
     * extra models (slot 72 + n) flies from a point toward another at speed world units
     * a tick and reaches it `ticks` later (m4's meteorite, its film's hook 0x800A3AB4 ->
     * 0x800A39CC: 128 a tick along point 6 -> point 5). Played, not skipped: a stand-in
     * for the film (acr_gen1_mspec_fall). a model, b from, c to, d speed, first ticks. */
    ACR_MSA_FALL
};
typedef struct acr_gen1_mspec_cond {
    uint8_t  op, count;        /* ALL / ANY: `count` children from kid[first]; NOT: kid[first] */
    uint16_t first;            /* children (kid[]) or a number list (num[]) */
    int32_t  a, b, c, d;       /* player_in_area: x0, z0, x1, z1 */
} acr_gen1_mspec_cond;
typedef struct acr_gen1_mspec_act {
    uint8_t  op, count;
    uint16_t first;            /* a number list in num[] (spawn, sections, freeze, streaks' points) */
    int32_t  a, b, c, d;       /* streaks: a attack, b reach, c speed, d impact */
} acr_gen1_mspec_act;
typedef struct acr_gen1_mspec_event {
    char     id[24];
    uint16_t when;             /* its condition (cond[]) */
    uint8_t  once;
    uint8_t  acts, first_act;
} acr_gen1_mspec_event;

/* Unit kinds (mission-spec.md 4): how a placement's object type behaves. */
enum {
    ACR_GEN1_KIND_UNKNOWN, ACR_GEN1_KIND_PROP, ACR_GEN1_KIND_MT_SHORT, ACR_GEN1_KIND_CANNON,
    ACR_GEN1_KIND_LAUNCHER, ACR_GEN1_KIND_MT_7000,
    ACR_GEN1_KIND_MT_SHORT_B, ACR_GEN1_KIND_TURRET_BURST, ACR_GEN1_KIND_TURRET_SINGLE, ACR_GEN1_KIND_OTHER,    /* in the catalogue, not played yet (chat 4) */
    /* aim-marker (m1 type 6, handler 0x800A3D3C: team 1 and +0x32 = 1, no
     * model, no routines): something on the player's side that mission 1's
     * picker can choose, so the enemy fires at the submarine. Ours: a unit
     * with no body (acr_gen1_unit.ghost): only units' pickers see it; no
     * shot, blast, blade, lock or radar does (`guess`: what +0x32 = 1
     * switches off isn't read). */
    ACR_GEN1_KIND_AIM_MARKER,
    ACR_GEN1_KIND_HELI,        /* heli-gun-bomb (m1 type 1): flies, a gun, a drop of 8 bombs (enemy-units.md 8d) */
    ACR_GEN1_KIND_ENEMY_AC,    /* enemy-ac: an AC played from its record (enemy-ac.md; bipeds and four legs, no blade yet) */
    ACR_GEN1_KIND_TURRET_B,    /* turret-b (m8 / m10 type 2, enemy-units.md 8a): a fixed gun whose range is the placement's own value (arg) */
    ACR_GEN1_KIND_FLYER_INDOOR, /* flyer-indoor (m9 type 2, m10 type 1, enemy-units.md 8e): hovers low, a gun mode and an energy mode */
    ACR_GEN1_KIND_HOVER        /* hover-gun-shell (m4 type 1, enemy-units.md 8f): 200 above the floor, a gun and one shell */
};
enum { ACR_GEN1_ROLE_ENEMY, ACR_GEN1_ROLE_TARGET, ACR_GEN1_ROLE_ALLY, ACR_GEN1_ROLE_PROP,
       ACR_GEN1_ROLE_VEHICLE, ACR_GEN1_ROLE_CUTSCENE };
typedef struct acr_gen1_mspec_unit {
    uint8_t type, kind, role;
    uint8_t wreck;             /* "wreck": "placement": destroyed, it makes placement arg2 on its own spot */
    char    kind_name[24];
    /* enemy-ac: what its handler sets after the set-up (its "ac" object):
     * "waypoint_group" (+0x106), "fly_height_range" (+0x104) and
     * "fly_height_from": "own floor" (+0x107 = 1). */
    uint8_t  wp_group, from_floor;
    uint16_t fly;
    /* "waypoint_group" as an object {"placement": group, ...} (m17: the
     * handler picks the group by the placement the AC came from): num[]
     * pairs placement, group from wp_first; wp_group is then 0. */
    uint16_t wp_first;
    uint8_t  wp_recs;
} acr_gen1_mspec_unit;

typedef struct acr_gen1_mspec {
    char     game[8];          /* "moa" */
    uint8_t  slot;             /* mission number (= map) */
    char     name[40];
    uint8_t  full;             /* "detail": "full" (every hook read); outlines aren't played */
    /* "start_sequence": false: the module never calls the start routine
     * 0x8009105C (m3, m5, m13, m14, m19): no frozen ticks, no COM 151, no
     * sound 35; control from the first tick. */
    uint8_t  no_start;
    uint8_t  player_start;     /* placement */
    uint8_t  smoke_wrecks;     /* an effects entry "smoke_emitter": destroyed guns keep smoking */
    acr_gen1_mspec_unit unit[ACR_GEN1_MSPEC_UNITS];
    uint8_t  units;
    acr_gen1_mspec_event ev[ACR_GEN1_MSPEC_EVENTS];
    uint8_t  events;
    acr_gen1_mspec_cond cond[ACR_GEN1_MSPEC_CONDS];
    uint16_t conds;
    acr_gen1_mspec_act act[ACR_GEN1_MSPEC_ACTS];
    uint16_t acts;
    int16_t  num[ACR_GEN1_MSPEC_NUMS];
    uint16_t nums;
    uint16_t kid[ACR_GEN1_MSPEC_CONDS];
    uint16_t kids;
    char     flag[ACR_GEN1_MSPEC_FLAGS][24];
    uint8_t  flags;
    /* Cutscenes (skipped; what they leave behind still happens, mission-spec
     * 3.8): the placements they take (num[first..]), their radio lines
     * (num[] pairs tick, line from radio_first) and their map section
     * commands (num[] triples tick, section, cmd from sec_first).
     * "moves" (its objects track): num[] sixes placement, point, yaw
     * (the game's rotation y, -1 none), x, y, z from move_first; point
     * ACR_GEN1_MSPEC_PUT_AT: the place x, y, z ("put_at", game axes) instead
     * of a point. Skipped, each placement ends at its last move's place. "hook_does": what the
     * cutscene's own hook does on its ticks, actions act[hook_first..];
     * skipped, they run at once. */
#define ACR_GEN1_MSPEC_MOVE_NUMS 6
#define ACR_GEN1_MSPEC_PUT_AT    (-2)
    struct { uint8_t n, count, radios, secs, moves, hook_acts; uint16_t first, ticks, radio_first, sec_first, move_first, hook_first; } cut[ACR_GEN1_MSPEC_CUTS];
    uint8_t  cuts;
    /* "player": {"start": {"rides_lift": n}}: the player starts on lift n
     * (map section) and is carried when a skipped cutscene moves it; then it
     * is locked (acr_gen1_lift.locked; owner decision 2026-12-02). -1 none. */
    int16_t  rides_lift;
    /* A "ship" gimmick's "steer" (mission 1's hook 0x800A6058-0x800A615C):
     * ship[0] (the cruiser) sails on its own until its x reaches section
     * `toward`'s x; then both ships' top speed becomes `top`, and from
     * `after` ticks later every tick their push is -`push` while the
     * target's x is below the cruiser's x plus a random -`jitter`..+`jitter`
     * (0x80015168), else +`push`. */
    struct { uint8_t on, ships; int16_t ship[2], toward, top, after, push, jitter; } steer;
    /* An effects entry "wreck_smoke": units of these object types smoke
     * while they stand (bit = type; m1 0x800A3A0C / 0x800A3BA4). */
    uint32_t wreck_smoke;
    /* Gimmicks with "broken": "stays": breakable sections that stay where
     * they are, solid, once broken (mission 1's hull pieces: the break
     * routine 0x800A50BC swaps the section for its wreck record, data +0x10
     * and +0x14..+0x23, which for the hull is the same model in the same
     * box). They only stop taking hits. */
#define ACR_GEN1_MSPEC_STAYS 8
    int16_t  stays[ACR_GEN1_MSPEC_STAYS];
    uint8_t  stay_count;
    /* An effects entry "hull_smoke" with "pieces" (m1's hook, tables
     * 0x800AC0B8 / 0x800AC0D0): breakable pieces that, once broken, show
     * `small_ticks` ticks of small explosions (one every `small_every`th
     * tick within `small_reach` of the piece's first point), then a large
     * one with sound `big_sound`, then smoke from each of its points every
     * `smoke_every` ticks. "pieces": [{"section": game area, "points":
     * [map points, the first where the explosions are]}]. The large one's
     * blast (attack 5,000; its reach isn't decoded) isn't played. Without
     * "pieces" the entry is a look that isn't drawn (note "fx:hull_smoke"). */
#define ACR_GEN1_MSPEC_HULL        4
#define ACR_GEN1_MSPEC_HULL_POINTS 8
    struct {
        uint8_t pieces, small_ticks, small_every, smoke_every;
        int16_t small_reach, big_sound;
        struct { int16_t section; uint8_t points, point[ACR_GEN1_MSPEC_HULL_POINTS]; } piece[ACR_GEN1_MSPEC_HULL];
    } hull;
    /* Event points the player can use (see "Using a point" below): the
     * spec's pickups and the points its point_used conditions name. A
     * pickup is played as one more event (ev[pickup.event]: when the point
     * is used, its actions, then the point removed if it is one-shot). */
#define ACR_GEN1_MSPEC_PICKUPS 8
    uint32_t usable[ACR_GEN1_POINTS / 32];
    struct { uint8_t point, part, event; } pickup[ACR_GEN1_MSPEC_PICKUPS];   /* part: the inventory part it gives, 0 none */
    uint8_t  pickups;
    /* What the runner can't play yet (unknown keys, conditions, kinds):
     * "cond:player_in_box", "kind:enemy-ac", ... */
    char     note[ACR_GEN1_MSPEC_NOTES][32];
    uint8_t  notes;
    /* How many ticks each radio / COM line stays on screen, from the
     * player's import (missions/radio-ticks-moa.txt; the platform sets it
     * after parsing). NULL, or 0 for a line: the RADIO_TICKS stand-in. */
    const uint16_t *line_ticks;
    /* Placements (bit n) that are never made: an Armored-CoreR mission that
     * starts from a disc layout and leaves some of it out (acr_gen1_custom.h).
     * Like a placement the import couldn't make, one left out counts as
     * destroyed. */
    acr_gen1_pset leave_out;
    uint8_t  no_late;          /* our mission files: placements the script makes later (flag 0x40, the
                                  disc's reinforcements) are made like the rest (C7's flyers, 2026-12-08) */
    acr_gen1_pset wrecked;     /* of those, the ones drawn as dark, smoking wrecks (acr_gen1_custom.h) */
    /* Our own missions: the enemies' attack and impact, percent of the disc's
     * (0 = 100: the disc's own). Applied when the units join (demo_units.c). */
    uint8_t  foe_damage, foe_impact;
    /* Our own missions: how far the enemies pick a target, percent of the
     * disc's (0 = 100). C26 (2026-12-08): the giant tank's guns at 200, the
     * ranges ACG1PLUS's moa-m15 notes give (15,000 / 20,000 / 25,000). */
    uint8_t  foe_reach;
    /* Our own missions on open maps: units are kept within this many world
     * units of the map's middle on x and z (a square), 0 = no fence. The
     * map 15 desert has no edge walls (acr_gen1_battle.c unit_fence). */
    int32_t  fence;
    /* An Armored-CoreR mission file made this spec (acr_gen1_custom.c): the
     * rules that are ours and not the disc's switch on with it (flyers kept
     * above the ground, acr_gen1_battle.c ours_above_ground). */
    uint8_t  ours;
    /* Our mission files: every unit plays our own enemy AI
     * (acr_gen1_unit_set_ours) unless the file says ai = "disc" (then
     * the disc's kinds, as before 2026-12-09). */
    uint8_t  ours_ai;
    /* Our mission files: `ai = "classic"` plays our enemy AI without the
     * unit tactics of 2026-12-17 (cover, flanking, falling back, focus fire,
     * calls for help; acr_gen1_battle.c "Unit tactics"). The platform's
     * ACR_AI_CLASSIC=1 sets it too (to compare). */
    uint8_t  ours_classic;
    /* Our mission files: placements (bit n) on the player's side (team 0;
     * `allies`), and placements held back until an event spawns them
     * (`later` and the waves; they are not made at their section). */
    acr_gen1_pset allies, later;
    /* Our mission files' `uplink` (2026-12-13, Uplink Hack missions): a
     * hacker at a tower digs through the hack while the player's side holds
     * the ground around it, king-of-the-hill style. The hack (run.uplink_held)
     * climbs one a tick while a team-0 fighter (a player) stands within
     * uplink_r of (uplink_x, uplink_z), game axes, any height, and no enemy
     * (a team-1 unit or fighter) is inside; condition {"uplink_done": true}
     * holds once it reaches uplink_ticks. 0 = none. */
    uint8_t  uplink_on;
    int32_t  uplink_x, uplink_z, uplink_r;
    uint32_t uplink_ticks;
} acr_gen1_mspec;
/* The uplink's radio lines (our mission files' own lines, missions_own_line;
 * the base after the keys' and doors' 1008-1010): connected, 25 / 50 / 75%,
 * enemy in the zone, nobody holding it, complete. */
#define ACR_GEN1_MSPEC_UPLINK_LINE 1011
enum { ACR_UPLINK_SAY_START, ACR_UPLINK_SAY_25, ACR_UPLINK_SAY_50, ACR_UPLINK_SAY_75, ACR_UPLINK_SAY_CONTESTED,
       ACR_UPLINK_SAY_UNGUARDED, ACR_UPLINK_SAY_DONE, ACR_UPLINK_LINES };
/* The uplink's state (run.uplink_state), for the HUD's bar. */
enum { ACR_UPLINK_IDLE, ACR_UPLINK_HACKING, ACR_UPLINK_CONTESTED, ACR_UPLINK_DONE };
#define ACR_GEN1_MSPEC_LINES 250   /* radio / COM lines (FDAT 205 block 4) */

/* Reads a spec (JSON). 0 with a message in `err` when it isn't one. */
int acr_gen1_mspec_parse(const char *json, size_t len, acr_gen1_mspec *out, char *err, size_t err_size);
/* The kind a unit of object type `type` plays (ACR_GEN1_KIND_*), and its role. */
int acr_gen1_mspec_kind(const acr_gen1_mspec *s, int type, int *role);

/* The specs built into the program (data/missions/, acr_gen1_mspec_data.c):
 * the text of game `game`'s mission `slot`, or NULL. */
const char *acr_gen1_mspec_builtin(const char *game, int slot, size_t *len);
int acr_gen1_mspec_builtin_count(void);
const char *acr_gen1_mspec_builtin_name(int i);   /* "moa-m00" ... */
const char *acr_gen1_mspec_builtin_at(int i, size_t *len);   /* file i's text */

/* ---- The runner's state (in the battle: acr_gen1_mission.run) ---- */
#define ACR_GEN1_MSPEC_OUTBOX 8
#define ACR_GEN1_MSPEC_RADIO_QUEUE 8   /* the game's message boxes (8 x 0x14 at 0x800AE5D8) */
enum { ACR_MSO_MUSIC = 1, ACR_MSO_SOUND, ACR_MSO_FADE_BLACK, ACR_MSO_FADE_WHITE, ACR_MSO_GIVE_PART, ACR_MSO_RAVEN,
       ACR_MSO_FADE_IN, /* from black to clear */
       ACR_MSO_FADE_FROM_WHITE /* from white to clear (m4's fade after its film, 0x800A3D58: the same
                                * additive fade, mode byte 1, that the film's hook takes to white) */ };
typedef struct acr_gen1_mspec_run {
    uint8_t  on;               /* a spec runs this mission */
    uint8_t  frozen;           /* the start sequence holds the fight */
    uint8_t  skip_start;       /* our missions' squad intro is the start: no start sequence (main.c sets control_at) */
    uint32_t tick;             /* ticks since the mission's first */
    int32_t  control_at;       /* the tick the start sequence let go, -1 not yet */
    uint32_t fired;            /* events that have fired */
    uint32_t fired_at[ACR_GEN1_MSPEC_EVENTS];
    uint16_t idle[ACR_GEN1_MSPEC_EVENTS];   /* idle_ticks: passes with no line up since event e fired */
    uint16_t flags;            /* the spec's named flags */
    uint32_t points_gone[ACR_GEN1_POINTS / 32];   /* event points removed (remove_point, pickups) */
    int16_t  used_point;       /* the point the player used this tick, -1 none */
    uint32_t hooks;            /* bit n: the mission's hook was called with n (hook_event) */
    /* The radio line on screen (-1 none) for `radio_left` more ticks; the
     * platform shows a new line whenever radio_serial changes. `radio_box`
     * is the line's rank (the game's second argument: 200 for the end's
     * COM lines, 0 for the rest). Lines said while one is on screen wait
     * in `radio_wait` (the game's 8 boxes: 0x800AE5D8, see say()). */
    int16_t  radio;
    uint16_t radio_left;
    uint8_t  radio_box;
    uint16_t radio_serial;
    int16_t  radio_wait[ACR_GEN1_MSPEC_RADIO_QUEUE - 1];
    uint8_t  radio_wait_box[ACR_GEN1_MSPEC_RADIO_QUEUE - 1];
    uint8_t  radio_waits;
    int16_t  player_section;   /* -1 unknown */
    uint32_t hull_broke[ACR_GEN1_MSPEC_HULL];   /* "hull_smoke" piece k: the tick + 1 it broke, 0 while whole */
    int16_t  clock_message;    /* start_timer: the line at 1 tick left */
    uint8_t  clock_failed;     /* start_timer's code is a failure */
    uint16_t hold;             /* hold_controls: ticks left */
    /* A skipped cutscene's radio lines play out before a ranked COM line
     * after it in the same step (owner decision 2026-12-04, m10's win film:
     * else COM 153's rank clears them at once). The step's actions from
     * film_k wait, the fight held, until no line is shown or waiting;
     * film_ev is the event (-1: none waiting). */
    int8_t   film_ev;
    uint8_t  film_k;
    /* Sounds, music, fades, parts and Ravens for the platform: entry k is
     * out[k % OUTBOX]; out_serial counts them. */
    struct { uint8_t kind; int16_t v; } out[ACR_GEN1_MSPEC_OUTBOX];
    uint16_t out_serial;
    /* A "fall" in flight (ACR_MSA_FALL): extra model slot `model`, from
     * `from` to `to` (game axes), `left` of `ticks` ticks to go; 0 = none. */
    struct { uint8_t on, model; int16_t from[3], to[3]; uint16_t ticks, left; int32_t speed; } fall;
    uint8_t  gim_ready;        /* acr_gen1_mspec_gimmicks has set the map's moving parts up */
    uint8_t  steer;            /* the steering's state byte (m1 0x800AC144): 0, then 1..`after` */
    /* The uplink hack (spec uplink_on): ticks held so far, its state
     * (ACR_UPLINK_*), the lines said (bit per ACR_UPLINK_SAY_*; contested /
     * unguarded are said again after uplink_quiet ticks without one). */
    uint32_t uplink_held;
    uint8_t  uplink_state;
    uint16_t uplink_said;
    uint16_t uplink_quiet;
} acr_gen1_mspec_run;

/* A "fall" in flight: 1 with the extra model's slot (72 + n), where it is
 * (game axes, y down; `a` = the step between two ticks, 0..1, for smooth
 * drawing) and the way it flies (a unit vector, game axes); 0 none. */
int acr_gen1_mspec_fall(const struct acr_gen1_battle *b, float a, float pos[3], int *slot, float dir[3]);

/* Ticks a radio line stays when its own length isn't known (no
 * line_ticks: an import from before 2026-12-02, or the tests). The game's
 * rule (box updater 0x800592BC) is in docs/missions/RUNNER.md "Radio";
 * 66 is a stand-in, about 3 seconds. */
#define ACR_GEN1_MSPEC_RADIO_TICKS 66
#define ACR_GEN1_MSPEC_BREAK_DAMAGE 10000   /* m4 0x800A0F60 +2 */
#define ACR_GEN1_MSPEC_START_TICKS 36   /* 0x8009105C: frozen ticks 0-35 */
#define ACR_GEN1_MSPEC_START_SOUND 22
#define ACR_GEN1_MSPEC_START_LINE  151
#define ACR_GEN1_MSPEC_SOUND_START 35
#define ACR_GEN1_MSPEC_OUT_LINE    157   /* COM "out of area" (0x80052750) */
#define ACR_GEN1_POINT_AREA        249   /* class 0xF9: area box */

/* Starts spec `spec` on battle b (its units joined; sections may be NULL).
 * Every placement from 4 on waits: flag 0x40 ones for an action, the rest
 * for their map section (all at once without sections). */
void acr_gen1_mspec_start(struct acr_gen1_battle *b, const acr_gen1_mspec *spec, const acr_gen1_sections *sections);
/* One game tick (the battle calls it through acr_gen1_mission_tick). */
void acr_gen1_mspec_tick(struct acr_gen1_battle *b);
/* A radio / COM line shown by the map itself (a locked door's line). */
/* Flag `name` of the running spec is set (0 when it has none). */
int acr_gen1_mspec_flag(const struct acr_gen1_battle *b, const char *name);
/* Raises flag `name` of the running spec from outside the script (the
 * training overlay's lessons, 2026-12-17); 0 when the spec has no such flag. */
int acr_gen1_mspec_set_flag(struct acr_gen1_battle *b, const char *name);
void acr_gen1_mspec_radio(struct acr_gen1_battle *b, int line, int box);

/* The floor under fighter `fighter`, as the missions engine keeps it on
 * every object: its ground routine 0x8007E238 (MoA-US FDAT 207; the probe
 * 0x8007ABF0, from the top of the body's box to 4,096 below the feet)
 * writes the floor's height to object +0x2C and the map section that floor
 * belongs to to +0x30 (0x7FFF and -1 with no floor there). Returns 1 with a
 * floor; *floor_y and *section (-1: not a known section) may be NULL.
 * Mission 1 reads both: its win needs the player's +0x30 to be a hull piece
 * and the feet within 10 of +0x2C (0x800A66DC), and its picker never takes
 * a player whose +0x30 is 59 or 60, the cruiser (0x800A2F3C).
 * This is NOT the section the fighter is in by position
 * (acr_gen1_section_find: what the spawn rule uses; it never names a
 * section with flag bit 9, which on mission 1's map the hull pieces, the
 * hatch, the lift and the cruiser all carry).
 * Without a stage (the tests' open floor) the floor is y = 0 and the
 * section by position stands in. */
int acr_gen1_mspec_floor(const struct acr_gen1_battle *b, int fighter, int32_t *floor_y, int *section);
/* The fight is held (the start sequence, or hold_controls). */
int acr_gen1_mspec_frozen(const struct acr_gen1_battle *b);
/* Before the map's moving parts move each tick (the battle calls it): the
 * first time, the spec's set-up of them (rides_lift: that lift locked);
 * then every tick what the mission's hook does to them (ship steering). In
 * the game the hook runs before the section routines (0x800525F4). */
void acr_gen1_mspec_gimmicks(struct acr_gen1_battle *b);

/* ---- The mission's hook, respawning placements, watcher points ----
 * As the MoA disc does it (read in chat 4b):
 * - The hook (module +0x08, called with a number): from a stored event of
 *   kind 9 (dispatcher 0x80090B1C). Mission 2: the production line (map
 *   section 143, a breakable) calls it with 0 when it breaks. Missions 7 and
 *   13: route ends (the vehicles aren't played yet). A spec's
 *   {"hook_event": n} holds from then on.
 * - A respawning placement (flag 0x10; mission 2's 9-12): when its object
 *   is destroyed its record goes back to "not made" instead of "destroyed"
 *   (0x8007EE8C), with the placement's own AP and place (0x8007ED80), so
 *   the spawn rule makes it again while its map section is active, and
 *   "everything destroyed" can't hold. {"respawn_off": [n...]} clears the
 *   flag (m2's hook 0x800A3974): the next time it dies, it stays dead.
 * - A watcher point (class 0xF4; m2 0x800A32DC / 0x800A3338): every tick,
 *   mode (byte 0) 0 watches n (byte 1) map sections from the u16 at byte 2,
 *   mode 1 watches n points; once all are gone it removes itself, which
 *   {"point_gone": p} then sees. A section counts as gone when it is a
 *   breakable that broke (the game: its controller pointer is 0). */
void acr_gen1_mspec_hook(struct acr_gen1_battle *b, int n);

/* ---- Using a point (pickups: hidden parts, mission 9's container) ----
 * As the MoA disc does it (engine FDAT 207; mission 2's pickup code, the
 * same in missions 8, 9, 12 and 18):
 * - The player "uses" with the blade button. On a fresh press the engine
 *   first looks for something to use (0x800849A4-0x800849D0 -> 0x80090E30),
 *   and only if nothing was used does the blade swing. No blade is needed.
 * - What is in reach: a spot 250 ahead of the AC (0x80090E54: its forward
 *   x 125 >> 11), radius 200, height 575 up from the AC's feet, against the
 *   point's own radius and height (its class; overlap test 0x80012BAC).
 *   Only touchable points count (class flag 0x4000 clear).
 * - A used pickup runs the event stored in the point (m2 0x800A30E8 ->
 *   dispatcher 0x80090934): for a hidden part its COM line, then one of the
 *   part goes into the inventory at once (0x8009090C: the owned count + 1;
 *   the missions engine never takes it back, so it is kept if the mission
 *   then fails); mission 9's container: COM 153 and the mission complete.
 *   A one-shot point (its byte +0x28) is then removed.
 * - A hidden part's point is removed when the mission loads if the player
 *   owns the part or the shop offers it (m2 0x800A3228: owned 0x80036FEC,
 *   shop stock 0x800370EC). The platform does that with
 *   acr_gen1_mspec_remove_point, since the garage is its.
 * In a spec: {"point": 4, "role": "pickup", "once": true, "do": [...]}
 * under "points", or the condition {"point_used": p} in an event.
 * Not read: what a pickup looks like on the disc; ACR draws the part
 * (acr_gen1_mspec_pickup_at). */
/* Fighter i pressed the blade button: 1 = a point was used (no swing). */
int acr_gen1_mspec_use(struct acr_gen1_battle *b, int fighter);
/* Removes event point p (a hidden part already owned). */
void acr_gen1_mspec_remove_point(struct acr_gen1_battle *b, int point);
/* The usable points still there, game axes; returns how many (at most max). */
int acr_gen1_mspec_usable_points(const struct acr_gen1_battle *b, int16_t pos[][3], int max);
/* Pickup k of the running spec while its point is still there: its point's
 * position (game axes) and the owned-parts number of the part it gives;
 * 0 when it is gone, gives no part, or no spec runs. Drawn by the platform
 * as that part's own model lying on the ground (owner, 2026-12-02: the
 * disc's look for a pickup isn't read). */
/* Bits of the area boxes (class 249) holding game-axes point p: bit n =
 * inside box n. Bits exactly 1 = out of area (the mission fails). */
int acr_gen1_mspec_area_bits(const struct acr_gen1_battle *b, const int32_t p[3]);
/* The mission's area box for `bit` (class 249, b[6] == bit), game axes: 1
 * with lo / hi filled, 0 when the map has none. Box 1 is the warning line,
 * box 2 the limit: past it (inside only box 0) is out of area. Drawn on the
 * radar (owner, 2026-12-08: the perimeter didn't match where you fail). */
int acr_gen1_mspec_area_box(const struct acr_gen1_battle *b, int bit, int32_t lo[3], int32_t hi[3]);
int acr_gen1_mspec_pickup_at(const struct acr_gen1_battle *b, int k, int16_t pos[3]);

#endif
