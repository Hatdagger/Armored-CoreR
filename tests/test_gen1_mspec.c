/* Mission specs (acr_gen1_mspec.h): reading every built-in spec, the map
 * sections, the start sequence, spawning by section, mission damage, and
 * the two pilot missions' win and fail paths (Eliminate Fugitive, Destroy
 * Giant Tank) with made-up maps: no game data here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_mspec.h"
#include "acr_gen1_custom.h"
#include "acr_gen1_ai.h"
#include "acr_gen1_fit.h"
#include "acr_gen1_stage.h"
#include "acr_gen1_roster.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static const acr_gen1_input none[4];
static const acr_gen1_actions idle[4];
static acr_gen1_battle b;
static acr_gen1_mspec spec;
static acr_gen1_sections secs;

/* A mission map flown alone: the player (team 0) at game (gx, 0, gz). */
static void solo(int32_t gx, int32_t gz) {
    memset(&b, 0, sizeof b);
    b.step_ms = 45;
    b.count = 1;
    acr_gen1_fighter *f = &b.f[0];
    f->def = &def;
    f->intercept_shot = -1;
    f->target = -1;
    acr_gen1_ac_spawn(&f->ac, &def, ACR_GX(gx) * 64, gz * 64, 0);
    f->ap = f->ap_max = 8000;
    f->shell_factor = 27;
    f->energy_factor = 32;
    f->team = 0;
}

static int add(int record, int type, int32_t gx, int32_t gy, int32_t gz, int ap, int attack, int section, int flags) {
    acr_gen1_unit u;
    memset(&u, 0, sizeof u);
    u.active = 1;
    u.team = 1;
    u.brain = attack ? ACR_GEN1_BRAIN_TURRET : ACR_GEN1_BRAIN_NONE;
    u.x = ACR_GX(gx) * 64; u.y = gy * 64; u.z = gz * 64;
    u.ap = u.ap_max = ap;
    u.half = 100; u.height = 150;
    u.attack = (uint16_t)attack;
    u.record = (uint8_t)record;
    u.type = (uint8_t)type;
    u.section = (int16_t)section;
    u.pflags = (uint16_t)flags;
    return acr_gen1_battle_add_unit(&b, &u);
}

static acr_gen1_unit *rec(int r) {
    for (int u = 0; u < b.units; ++u) if (b.unit[u].record == r) return &b.unit[u];
    return NULL;
}

static void kill(int r) { acr_gen1_unit *u = rec(r); if (u) { u->ap = 0; u->down = 1; } }
static void step(int n) { for (int i = 0; i < n; ++i) acr_gen1_battle_step(&b, none, idle); }
/* Radio lines wait their turn (say() in acr_gen1_mspec.c): said = on
 * screen or waiting; the untils step until a line shows / none does. */
static int said(int line) {
    const acr_gen1_mspec_run *r = &b.mission.run;
    if (r->radio == line) return 1;
    for (int k = 0; k < r->radio_waits; ++k) if (r->radio_wait[k] == line) return 1;
    return 0;
}
static void until_showing(int line) { for (int t = 0; t < 4000 && b.mission.run.radio != line; ++t) step(1); }
static void until_quiet(void) { for (int t = 0; t < 4000 && b.mission.run.radio >= 0; ++t) step(1); }

static int load(int slot) {
    size_t len = 0;
    const char *t = acr_gen1_mspec_builtin("moa", slot, &len);
    char err[96];
    return t && acr_gen1_mspec_parse(t, len, &spec, err, sizeof err);
}

/* A polygon line for a made-up collision.txt (as tests/test_gen1_stage.c): corners in strip order,
 * the flags worked out as the game's (main axis, which corners are the box's min / max). */
static void gpoly(char *out, size_t n, const int32_t (*v)[3], const int idx[4], int nx, int ny, int nz, long d,
                  int inside, int cls) {
    const int ax = abs(nx) >= abs(ny) && abs(nx) >= abs(nz) ? 0 : abs(ny) >= abs(nz) ? 1 : 2;
    unsigned flags = 1u | (unsigned)ax << 2;
    for (int k = 0; k < 3; ++k) {
        int lo = 0, hi = 0;
        for (int j = 1; j < 4; ++j) {
            if (v[idx[j]][k] < v[idx[lo]][k]) lo = j;
            if (v[idx[j]][k] > v[idx[hi]][k]) hi = j;
        }
        flags |= (unsigned)lo << (4 + 2 * k) | (unsigned)hi << (10 + 2 * k);
    }
    snprintf(out, n, "p %u %d %d %d %ld %d %d %d %d\n", flags, nx, ny, nz, d, idx[0] * 8 + (inside ? 1 : 0),
             idx[1] * 8 + cls, idx[2] * 8, idx[3] * 8);
}

static int saw_out(int kind, int v) {
    const acr_gen1_mspec_run *r = &b.mission.run;
    for (int k = 0; k < r->out_serial && k < ACR_GEN1_MSPEC_OUTBOX; ++k)
        if (r->out[k].kind == kind && r->out[k].v == v) return 1;
    return 0;
}

/* Mission 1 (Defend Submarine) from the spec that ships (since chat 4i:
 * data/missions/moa/moa-m01.json), on a made-up map shaped like it: a hull
 * of three breakables along x, a hatch and a lift in the middle piece, a
 * cruiser that steers alongside, guns that leave wrecks, aim markers, and
 * the win / fall / hull rules. The map's numbers are made up. */
static const char k_m1_gim[] =
    "breakable 0 56 -3000 -10 0 2500 300 30000 0 0 0 0 300 0 0\n"
    "breakable 1 55 0 -10 0 2500 300 30000 0 0 0 0 300 0 0\n"
    "breakable 2 54 3000 -10 0 2500 300 30000 0 0 0 0 300 0 0\n"
    "door 3 57 0 0 -10 0 300 120 10 600 0 1 0 0 0 0 0\n"
    "lift 4 58 0 875 0 400 50 10 0 875 1 0 0 0 0 0 0 0\n"
    "ship 5 59 -9000 0 -6000 6000 1000 2000 -20000 -500 -9000 20000 500 -3000 20 0 0 5 0 0\n"
    "ship 6 64 -16000 0 -6000 6000 1000 2000 -30000 -500 -9000 20000 500 -3000 20 0 0 5 0 0\n";
/* Sections: the hull's middle piece 55 holds x -1,500..1,500 (the player's
 * deck), 59 the cruiser's lane, 0 everything else. */
static const char k_m1_secs[] =
    "section 0 0 -40000 -30000 -40000 40000 30000 40000 0 0 0 2 55 59\n"
    "section 55 0 -1500 -1000 -1500 1500 1000 1500 0 0 0 2 59 0\n"
    "section 59 0 -40000 -2000 -9000 40000 2000 -3000 0 0 -6000 1 0\n";
/* The made-up m1: the player on the lift (game x 0, 870 down: inside the
 * hull), guns 10-12 on the cruiser, wrecks 13-15 waiting, markers 7-9. */
/* Steps with the player kept alive (the guns fire at it). */
static void m1_step(int n) { for (int i = 0; i < n; ++i) { b.f[0].ap = b.f[0].ap_max; step(1); } }

static void m1_setup(void) {
    solo(0, 0);
    b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = 870 * 64;
    add(10, 2, -9000, 0, -6000, 8000, 400, 59, 0);
    add(11, 2, -9500, 0, -6000, 8000, 400, 59, 0);
    add(12, 3, -8500, 0, -6000, 8000, 240, 59, 0);
    add(13, 4, -16000, 0, -6000, 100, 0, 59, 0xC0);
    add(14, 4, -16000, 0, -6500, 100, 0, 59, 0xC0);
    add(15, 5, -16000, 0, -7000, 100, 0, 59, 0xC0);
    rec(10)->arg2 = 14; rec(11)->arg2 = 13; rec(12)->arg2 = 15;
    for (int r = 7; r <= 9; ++r) { add(r, 6, (r - 8) * 3000, 0, 0, 0, 0, 0, 0); rec(r)->ap = rec(r)->ap_max = 0; }
    acr_gen1_gimmicks_parse(k_m1_gim, &b.gim);
    acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
}

/* The helicopter (heli-gun-bomb) alone over the open floor (y 0): it keeps
 * 1,500-2,500 up, closes in, fires its gun and drops its bombs, which fall
 * and hit the player below. */
static void test_m1_heli(void) {
    solo(0, 0);
    add(4, 1, 0, -2000, 9000, 1000, 50, 0, 0);
    acr_gen1_unit *h = rec(4);
    h->attack2 = 100; h->impact2 = 8;
    acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
    EXPECT(h->kind == ACR_GEN1_KIND_HELI && h->brain == ACR_GEN1_BRAIN_FLYER && h->shared == 20);
    int lo = 99999, hi = -99999, near = 99999, gun = 0, bombs = 0, bomb_hits = 0;
    uint32_t bomb_serial[256];
    uint32_t ends_seen = b.shot_ends;
    uint32_t last_serial = b.shot_serial;
    for (int t = 0; t < 1500; ++t) {
        b.f[0].ap = b.f[0].ap_max;
        step(1);
        if (!h->active) break;
        if (t > 200) {                                     /* settled */
            const int up = -h->y / 64;
            if (up < lo) lo = up;
            if (up > hi) hi = up;
        }
        const int64_t dx = (h->x - b.f[0].ac.x) / 64, dz = (h->z - b.f[0].ac.z) / 64;
        const int d = (int)sqrt((double)(dx * dx + dz * dz));
        if (d < near) near = d;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            const acr_gen1_shot *sh = &b.shot[k];
            if (!sh->active || sh->owner != ACR_GEN1_UNIT((int)(h - b.unit)) || sh->serial <= last_serial) continue;
            if (sh->bomb) { if (bombs < 256) bomb_serial[bombs] = sh->serial; ++bombs; EXPECT(sh->attack == 100 && sh->wave_impact == 8); }
            else { ++gun; EXPECT(sh->attack == 50); }
        }
        last_serial = b.shot_serial;
        for (; ends_seen < b.shot_ends; ++ends_seen) {
            const acr_gen1_shot_end *e = &b.shot_end[ends_seen % ACR_GEN1_SHOT_ENDS];
            for (int k = 0; k < bombs && k < 256; ++k)
                if (e->serial == bomb_serial[k] && e->kind == ACR_GEN1_END_HIT && e->on == 0) ++bomb_hits;
        }
    }
    EXPECT(lo >= 1000 && hi <= 3000);                      /* the height band (with its swing) */
    EXPECT(near < 3000);                                   /* it came in */
    EXPECT(gun >= 20);                                     /* bursts */
    EXPECT(bombs >= 8 && bombs % 8 == 0);                  /* whole drops of 8 */
    (void)bomb_hits;                                       /* from out there they mostly fall short (as the game's) */
    /* Hovering 700 short of the player: its drops land around it (+-255 of
     * spread, 256..767 down), and sooner or later a bomb hits. */
    solo(0, 0);
    add(4, 1, 0, -1800, -700, 1000, 50, 0, 0);
    h = rec(4);
    h->attack2 = 100; h->impact2 = 8;
    acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
    m1_step(40);
    h->x = h->px = ACR_GX(0) * 64; h->y = h->py = -1800 * 64; h->z = h->pz = -700 * 64;
    h->fvx = h->fvy = h->fvz = 0;
    h->yaw = 0;
    h->shared = 0;
    ends_seen = b.shot_ends;
    const uint32_t from = b.shot_serial;
    int hit = 0, dropped = 0;
    for (int t = 0; t < 1200 && !hit; ++t) {
        h->x = ACR_GX(0) * 64; h->z = -700 * 64; h->y = -1800 * 64;   /* held there */
        m1_step(1);
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) dropped |= b.shot[k].active && b.shot[k].bomb;
        for (; ends_seen < b.shot_ends; ++ends_seen) {
            const acr_gen1_shot_end *e = &b.shot_end[ends_seen % ACR_GEN1_SHOT_ENDS];
            if (e->serial > from && e->kind == ACR_GEN1_END_HIT && e->on == 0) hit = 1;
        }
    }
    EXPECT(dropped && hit);
}

static void test_m1_pieces(void) {
    EXPECT(acr_gen1_sections_parse(k_m1_secs, &secs) == 3);
    EXPECT(load(1) && spec.full && spec.events == 10);
    EXPECT(spec.notes == 1);                 /* a look only: cutscene 1's hook (the hull's explosions and smoke are drawn) */
    EXPECT(spec.hull.pieces == 3 && spec.hull.piece[0].section == 56 && spec.hull.piece[0].points == 5 &&
           spec.hull.piece[0].point[0] == 9 && spec.hull.piece[1].section == 55 && spec.hull.piece[1].points == 6 &&
           spec.hull.piece[2].section == 54 && spec.hull.piece[2].point[5] == 27 &&
           spec.hull.small_ticks == 41 && spec.hull.small_every == 4 && spec.hull.small_reach == 500 &&
           spec.hull.smoke_every == 5 && spec.hull.big_sound == 17);
    EXPECT(spec.rides_lift == 58 && spec.steer.on && spec.steer.ships == 2 && spec.steer.toward == 55 &&
           spec.steer.top == 10 && spec.steer.after == 30 && spec.steer.push == 3 && spec.steer.jitter == 500);
    EXPECT(spec.cuts == 2 && spec.cut[0].radios == 3 && spec.cut[0].secs == 2 && spec.cut[1].radios == 1);
    EXPECT(spec.wreck_smoke == ((1u << 4) | (1u << 5)));
    EXPECT(acr_gen1_mspec_kind(&spec, 6, NULL) == ACR_GEN1_KIND_AIM_MARKER && spec.unit[1].wreck && !spec.unit[3].wreck);
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_HELI);

    /* The start: the skipped intro opens the hatch for good and brings the
     * lift up with the player on it; the lift then ignores the player. */
    m1_setup();
    m1_step(1);
    const int lift = acr_gen1_lift_find(&b.gim, 58), hatch = acr_gen1_door_find(&b.gim, 57);
    EXPECT(lift >= 0 && hatch >= 0 && b.gim.lift[lift].locked);
    EXPECT(spec.stay_count == 3 && spec.stays[0] == 56);
    for (int sec = 54; sec <= 56; ++sec) EXPECT(b.gim.breakable[acr_gen1_breakable_find(&b.gim, sec)].stays);
    EXPECT(b.gim.door[hatch].state == 6);                         /* 60 ticks of 120 left: open */
    EXPECT(b.gim.lift[lift].centre[1] + b.gim.lift[lift].offset[1] < 100);   /* most of the way up */
    EXPECT(b.f[0].ac.y / 64 < 100);                                /* carried up with it */
    EXPECT(rec(10)->active && rec(11)->active && rec(12)->active);  /* the intro takes the guns */
    EXPECT(said(151) && said(22) && said(23) && said(24));          /* the briefing, after the start's line */
    m1_step(200);
    EXPECT(rec(7)->ghost && rec(7)->active && rec(7)->team == 0 && rec(7)->ap > 0);   /* joined with its section */
    EXPECT(b.gim.lift[lift].offset[1] == -875 && b.gim.lift[lift].way == 0);   /* arrived, and stays up */
    EXPECT(!b.mission.end_ticks);                                  /* not "in the sea" */
    /* Aim markers: the player's side can't lock or hit them. */
    acr_gen1_battle_retarget(&b);
    {
        const int t = acr_gen1_battle_target_any(&b, 0);
        EXPECT(t < ACR_GEN1_MAX_FIGHTERS || !b.unit[t - ACR_GEN1_MAX_FIGHTERS].ghost);
        for (int r = 7; r <= 9; ++r) EXPECT(acr_gen1_battle_locks_on(&b, 0, ACR_GEN1_UNIT((int)(rec(r) - b.unit))) == 0);
    }

    /* The cruiser steers alongside the middle piece and stays there. */
    int32_t far = 0;
    for (int t = 0; t < 3000; ++t) {
        m1_step(1);
        const acr_gen1_ship *c = &b.gim.ship[0];
        const int32_t cx = c->centre[0] + c->offset[0];
        if (b.mission.run.steer >= 30 && (cx < 0 ? -cx : cx) > far) far = cx < 0 ? -cx : cx;
    }
    EXPECT(b.mission.run.steer == 30 && b.gim.ship[0].top[0] == 10 && b.gim.ship[1].top[0] == 10);
    EXPECT(far > 0 && far < 1500);
    EXPECT(b.gim.ship[0].acc[0] == 3 || b.gim.ship[0].acc[0] == -3);

    /* Wrecks: a gun destroyed leaves its wreck where it stood, smoking. */
    rec(10)->x = ACR_GX(-1234) * 64;
    kill(10);
    m1_step(1);
    EXPECT(rec(14)->active && rec(14)->x == rec(10)->x && rec(14)->z == rec(10)->z && rec(14)->smoke && !rec(13)->active);
    EXPECT(rec(10)->arg2 == 255);
    kill(11); kill(12);
    m1_step(1);
    EXPECT(rec(13)->active && rec(15)->active && rec(15)->smoke);
    EXPECT(said(26) == 0);
    m1_step(100);
    EXPECT(said(26));
    m1_step(560);
    EXPECT(said(27));
    /* The win: line 27 done, the player in a hull section and on the floor
     * (in the air above the deck doesn't count). */
    for (int t = 0; t < 4000 && b.mission.run.radio >= 0; ++t) {
        b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = -300 * 64;
        b.f[0].ac.vy = 0;
        m1_step(1);
    }
    b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = -300 * 64;
    b.f[0].ac.vy = 0;
    m1_step(1);
    EXPECT(!b.mission.end_ticks);
    b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = 0;
    m1_step(1);
    EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(153));

    /* Mission 1's picker: the player counts four times closer than an aim
     * marker, and is never picked while on the cruiser (section 59). */
    {
        solo(0, 0);
        add(10, 2, 0, 0, -8000, 8000, 0, 0, 0);            /* unarmed: aims, never fires */
        add(7, 6, 0, 0, 1000, 0, 0, 0, 0);
        rec(7)->ap = rec(7)->ap_max = 0;
        acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
        const int gun = (int)(rec(10) - b.unit), marker = ACR_GEN1_UNIT((int)(rec(7) - b.unit));
        m1_step(60);
        EXPECT(rec(10)->active && rec(7)->active);
        /* player 8,000 away (counts as 2,000), marker 9,000: the player */
        m1_step(32);
        EXPECT(b.unit[gun].target == 0);
        /* the player on the cruiser's lane (59), 3,000 away: the marker */
        b.f[0].ac.z = b.f[0].ac.pz = b.f[0].ac.sz = -5000 * 64;
        m1_step(32);
        EXPECT(b.mission.run.player_section == 59 && b.unit[gun].target == marker);
        /* back on the hull, farther than four times the marker: the marker */
        b.f[0].ac.z = b.f[0].ac.pz = b.f[0].ac.sz = 1000 * 64;
        rec(7)->z = rec(7)->pz = -6000 * 64;              /* the marker 2,000 away; the player 9,000 (counts 2,250) */
        m1_step(32);
        EXPECT(b.unit[gun].target == marker);
    }

    /* The fall: under the sea line, COM 158 and failed at once. */
    m1_setup();
    m1_step(100);
    b.f[0].ac.x = ACR_GX(20000) * 64;                              /* off the hull, nothing under */
    for (int t = 0; t < 10 && !b.mission.end_ticks; ++t) { b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = 300 * 64; m1_step(1); }
    EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(158));

    /* The hull: piece 56 broken -> 40 ticks -> cutscene 1's COM 158 and failed. */
    m1_setup();
    m1_step(100);
    const int32_t at56[3] = { -3000, -100, 0 };
    acr_gen1_gimmicks_hit(&b.gim, at56, 100, 30000);
    {   /* broken, the piece stays where it is (0x800A50BC): nobody falls through it */
        const acr_gen1_breakable *k56 = &b.gim.breakable[acr_gen1_breakable_find(&b.gim, 56)];
        EXPECT(k56->hp == 0 && !k56->offset[0] && !k56->offset[1] && !k56->offset[2]);
        EXPECT(!acr_gen1_gimmicks_hit(&b.gim, at56, 100, 30000));     /* and takes no more hits */
    }
    m1_step(2);
    EXPECT(!b.mission.end_ticks);
    m1_step(38);
    EXPECT(!b.mission.end_ticks);
    m1_step(2);
    EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(158));

    /* The hull's look ("hull_smoke" with "pieces"): the tick a piece broke is
     * kept for the platform's explosions and smoke; the large one's sound
     * comes when the small ones are over (41 ticks). A piece that still
     * stands: nothing. The middle piece: the mission goes on. */
    m1_setup();
    m1_step(100);
    EXPECT(!b.mission.run.hull_broke[0] && !b.mission.run.hull_broke[1] && !b.mission.run.hull_broke[2]);
    const int32_t at55[3] = { 0, -100, 0 };
    acr_gen1_gimmicks_hit(&b.gim, at55, 100, 30000);
    m1_step(1);
    const uint32_t broke = b.mission.run.hull_broke[1];
    EXPECT(broke && broke <= b.mission.run.tick + 1 && !b.mission.run.hull_broke[0] && !b.mission.run.hull_broke[2]);
    m1_step(38);
    EXPECT(!saw_out(ACR_MSO_SOUND, 17));
    m1_step(4);
    EXPECT(saw_out(ACR_MSO_SOUND, 17) && b.mission.run.hull_broke[1] == broke && !b.mission.end_ticks);
}

/* What flying the real map found (chat 4i), on a made-up map with the game's
 * kind of collision: a plain section 0 with a floor far down, a deck piece
 * (section 55) and a ship (section 59) that both carry flag bit 9, as the
 * real map's hull pieces and cruiser do. Area numbers are not section numbers
 * here (areas 0, 1, 2), as on a real map with unused records. */
static const char k_rm_secs[] =
    "section 0 0 -12000 -3000 -8000 12000 3000 8000 0 1000 0 2 55 59\n"
    "section 55 512 -1500 -2500 -1000 1500 600 1000 0 -250 0 1 0\n"
    "section 59 512 -6000 -2000 -6500 20000 0 -5500 -5000 -300 -6000 1 0\n";
static const char k_rm_gim[] =
    "breakable 1 55 0 -250 0 3000 850 30000 0 0 0 -250 600 0 0\n"
    "ship 2 59 -5000 -300 -6000 2000 300 1000 -6000 -2000 -6500 20000 0 -5500 0 0 0 0 0 0\n";
static const char k_rm_spec[] =
    "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":1,\"name\":\"made-up\",\"detail\":\"full\","
    "\"units\":[{\"type\":2,\"kind\":\"cannon-20000\",\"role\":\"enemy\"},{\"type\":6,\"kind\":\"aim-marker\",\"role\":\"ally\"}],"
    "\"events\":[{\"id\":\"win\",\"once\":true,\"when\":{\"player_in_section\":[55],\"player_on_floor\":10},"
    "\"do\":[{\"end\":\"complete\"}]}]}";

static void rm_stage(acr_gen1_stage *st) {
    /* Three areas, each a flat floor at its centre's height (model units, 4 a world unit). */
    static const int32_t sea[4][3] = { { -32000, 0, -32000 }, { 32000, 0, -32000 }, { -32000, 0, 32000 }, { 32000, 0, 32000 } };
    static const int32_t deck[4][3] = { { -6000, 0, -4000 }, { 6000, 0, -4000 }, { -6000, 0, 4000 }, { 6000, 0, 4000 } };
    static const int32_t ship[4][3] = { { -4000, 0, -2000 }, { 4000, 0, -2000 }, { -4000, 0, 2000 }, { 4000, 0, 2000 } };
    static const int idx[4] = { 0, 1, 2, 3 };
    static char text[2048];
    int o = snprintf(text, sizeof text,
                     "area -12000 -3000 -8000 12000 3000 8000 0 1000 0 0 1\n"   /* its floor only reaches +-8,000 */
                     "area -1500 -2500 -1000 1500 600 1000 0 -250 0 0 2\n"
                     "area -6000 -2000 -6500 20000 0 -5500 -5000 -300 -6000 0 3\n");
    const int32_t (*models[3])[3] = { sea, deck, ship };
    for (int m = 0; m < 3; ++m) {
        o += snprintf(text + o, sizeof text - (size_t)o, "model %d 4 1\n", m + 1);
        for (int i = 0; i < 4; ++i)
            o += snprintf(text + o, sizeof text - (size_t)o, "v %d %d %d\n", models[m][i][0], models[m][i][1], models[m][i][2]);
        gpoly(text + o, sizeof text - (size_t)o, models[m], idx, 0, 4096, 0, 0, 1, 0);
        o += (int)strlen(text + o);
    }
    memset(st, 0, sizeof *st);
    EXPECT(acr_gen1_stage_parse_game(text, st) && st->gmodels == 3 && st->areas == 3);
}

/* The player held at game (gx, gy, gz), standing still. */
static void rm_put(int32_t gx, int32_t gy, int32_t gz) {
    acr_gen1_ac *a = &b.f[0].ac;
    a->x = a->px = a->sx = ACR_GX(gx) * 64; a->y = a->py = a->sy = gy * 64; a->z = a->pz = a->sz = gz * 64;
    a->vx = a->vy = a->vz = 0;
}

static void test_m1_real_map_rules(void) {
    static acr_gen1_stage st;
    char err[64];
    rm_stage(&st);
    EXPECT(acr_gen1_sections_parse(k_rm_secs, &secs) == 3);
    EXPECT(acr_gen1_mspec_parse(k_rm_spec, strlen(k_rm_spec), &spec, err, sizeof err) && spec.notes == 0);

    /* Areas and sections pair up by their boxes, not by their numbers. */
    EXPECT(acr_gen1_section_of_area(&secs, &st, 0) == 0 && acr_gen1_section_of_area(&secs, &st, 1) == 55 &&
           acr_gen1_section_of_area(&secs, &st, 2) == 59 && acr_gen1_section_of_area(&secs, &st, 3) == -1);

    /* The floor under the player and its section (object +0x2C / +0x30). */
    solo(0, 0);
    b.stage = &st;
    acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
    int32_t fy = 0;
    int sec = -2;
    rm_put(0, -250, 0);                                    /* on the deck piece */
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == -250 && sec == 55);
    {   /* by position the deck piece is never "the player's section" (flag bit 9): the old reading */
        const int32_t p[3] = { 0, -250, 0 };
        EXPECT(acr_gen1_section_find(&secs, -1, p) == 0);
    }
    rm_put(0, -900, 0);                                    /* in the air over it: still its floor */
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == -250 && sec == 55);
    rm_put(3000, 0, 0);                                    /* beside it: the floor far down, section 0 */
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == 1000 && sec == 0);
    rm_put(12000, 0, 0);                                   /* nothing under */
    EXPECT(!acr_gen1_mspec_floor(&b, 0, &fy, &sec) && sec == -1);
    rm_put(-5000, -300, -6000);                            /* on the ship */
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == -300 && sec == 59);

    /* A ship that has sailed far keeps its floor and its section: its box (the
     * lane, to x 20,000) used to wrap round as 16-bit words past 32,767. */
    const int32_t sailed[3] = { 16000, 0, 0 }, home[3] = { 0, 0, 0 };
    acr_gen1_stage_place_area(&st, 2, sailed);
    rm_put(11000, -300, -6000);
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == -300 && sec == 59);
    rm_put(-5000, -300, -6000);                            /* and it has left where it was: the floor far down */
    EXPECT(acr_gen1_mspec_floor(&b, 0, &fy, &sec) && fy == 1000 && sec == 0);
    acr_gen1_stage_place_area(&st, 2, home);

    /* The win: the floor under the player is the deck piece's and the player
     * stands on it. Over it in the air, or beside it, is not enough. */
    for (int t = 0; t < 60; ++t) { rm_put(0, -900, 0); step(1); }
    EXPECT(b.mission.run.control_at >= 0 && !b.mission.end_ticks);
    for (int t = 0; t < 5; ++t) { rm_put(3000, 1000, 0); step(1); }
    EXPECT(!b.mission.end_ticks);
    rm_put(0, -250, 0);
    step(1);
    EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));

    /* Mission 1's picker reads the same word: a player with the cruiser under
     * the feet is never picked, on the deck piece the player counts four
     * times closer than the marker. */
    solo(0, 0);
    b.stage = &st;
    add(10, 2, -5000, -300, -6000, 8000, 0, 59, 0);        /* a cannon on the ship, unarmed: aims, never fires */
    add(7, 6, 0, 0, 0, 0, 0, 0, 0);                        /* an aim marker inside the deck piece */
    rec(7)->ap = rec(7)->ap_max = 0;
    acr_gen1_gimmicks_parse(k_rm_gim, &b.gim);
    acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
    const int gun = (int)(rec(10) - b.unit), marker = ACR_GEN1_UNIT((int)(rec(7) - b.unit));
    for (int t = 0; t < 100; ++t) { rm_put(-4500, -300, -6000); b.f[0].ap = b.f[0].ap_max; step(1); }
    EXPECT(rec(10)->active && rec(7)->active && b.unit[gun].target == marker);   /* the player 500 away, on the ship */
    for (int t = 0; t < 40; ++t) { rm_put(1000, -250, 0); b.f[0].ap = b.f[0].ap_max; step(1); }
    EXPECT(b.unit[gun].target == 0);                       /* on the deck piece: the player */

    /* The sight line (0x8007DEA4): what it hits first decides. A breakable
     * structure (the deck piece) counts as clear, so the cannon sees the
     * marker inside it; anything else blocks; and for mission 1's cannon the
     * ship it stands on counts as clear too, whatever is behind. */
    static const int32_t side[4][3] = { { -1500, -250, -1000 }, { 1500, -250, -1000 }, { 1500, 600, -1000 }, { -1500, 600, -1000 } };
    static const int32_t rock[4][3] = { { -9000, -3000, -3000 }, { 3000, -3000, -3000 }, { 3000, 3000, -3000 }, { -9000, 3000, -3000 } };
    static const int32_t rail[4][3] = { { -6000, -1000, -5600 }, { -4000, -1000, -5600 }, { -4000, 0, -5600 }, { -6000, 0, -5600 } };
#define RM_WATCH() for (int t = 0; t < 40; ++t) { rm_put(-4500, -300, -6000); b.f[0].ap = b.f[0].ap_max; step(1); }
    RM_WATCH();
    EXPECT(b.unit[gun].target == marker && b.unit[gun].los);       /* nothing in the way */
    st.next_area = 1; EXPECT(acr_gen1_stage_add(&st, side, 4));   /* the deck piece's side */
    RM_WATCH();
    EXPECT(b.unit[gun].target == marker && b.unit[gun].los);
    st.next_area = 0; EXPECT(acr_gen1_stage_add(&st, rock, 4));   /* a plain wall before it */
    RM_WATCH();
    EXPECT(b.unit[gun].target == marker && !b.unit[gun].los);
    st.next_area = 2; EXPECT(acr_gen1_stage_add(&st, rail, 4));   /* the ship's own rail, right in front of the gun */
    RM_WATCH();
    EXPECT(b.unit[gun].target == marker && b.unit[gun].los);
#undef RM_WATCH
    acr_gen1_stage_free(&st);
}

/* Mission 14 (Attack Chrome HQ) from the spec that ships (chat 4q), on a
 * made-up map: no start sequence, the time-out film skipped (Hercules put
 * inside and frozen, one volley at once), the HQ's streak volleys every
 * 26 ticks, the failure after line 62, and the win. Points 8 / 9 (the
 * film's moves) and 10-13 (the streaks, high above) are made up. */
static const char k_m14_secs[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 8 0 253 0 0 0 0 0 6000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 9 0 253 0 0 0 0 0 9000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 10 0 253 0 0 0 -3000 -2000 -3000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 11 0 253 0 0 0 3000 -2000 -3000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 12 0 253 0 0 0 -3000 -2000 3000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 13 0 253 0 0 0 3000 -2000 3000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
static int m14_new_streaks(uint32_t *seen) {
    int n = 0;
    uint32_t top = *seen;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        if (b.shot[k].active && b.shot[k].streak && b.shot[k].serial > *seen) {
            ++n;
            if (b.shot[k].serial > top) top = b.shot[k].serial;
        }
    *seen = top;
    return n;
}
static void m14_setup(void) {
    EXPECT(load(14));
    EXPECT(acr_gen1_sections_parse(k_m14_secs, &secs) == 1);
    solo(0, 0);
    add(4, 1, 0, 0, 4000, 5000, 0, 0, 0);               /* Hercules (no AC record here: it stands) */
    acr_gen1_mission_start_spec(&b, 14, &spec, &secs);
}
static void test_m14(void) {
    /* What the spec says, read. */
    EXPECT(load(14) && spec.full && spec.no_start && spec.notes == 1 && !strcmp(spec.note[0], "fx:solid_props"));
    int c1 = -1;
    for (int c = 0; c < spec.cuts; ++c) if (spec.cut[c].n == 1) c1 = c;
    EXPECT(c1 >= 0 && spec.cut[c1].moves == 2 && spec.cut[c1].hook_acts == 1);
    EXPECT(c1 >= 0 && spec.act[spec.cut[c1].hook_first].op == ACR_MSA_STREAKS);
    {   /* start_sequence left out: the start sequence as before */
        static const char js[] = "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":3,\"name\":\"T\",\"events\":[]}";
        acr_gen1_mspec t;
        EXPECT(acr_gen1_mspec_parse(js, sizeof js - 1, &t, NULL, 0) && !t.no_start);
    }

    /* No start sequence: control at once, no COM 151; the intro's line 97
     * (Bugzy, cutscene 0) and the clock; Lana's lines 60 / 61 at 9 / 129. */
    m14_setup();
    EXPECT(!acr_gen1_mspec_frozen(&b) && b.mission.run.control_at == 0);
    step(1);
    EXPECT(!said(151) && said(97) && rec(4)->active);
    EXPECT(b.mission.clock == 3960);
    step(8);
    EXPECT(!said(60));
    step(1);
    EXPECT(said(60));

    /* The time-out: the clock stops at 3 (the engine's own ending never
     * comes); 10 ticks later the film (skipped): Hercules at point 9,
     * frozen, the film's volley at once, line 62. */
    b.mission.clock = 6;
    uint32_t seen = b.shot_serial;
    step(3);                                             /* 6 -> 5 -> 4 -> 3: caught */
    EXPECT(b.mission.clock == 0 && !b.mission.end_ticks);
    step(9);
    EXPECT(!rec(4)->frozen && !m14_new_streaks(&seen));
    step(1);
    EXPECT(rec(4)->frozen && rec(4)->z == 9000 * 64 && rec(4)->x == 0);
    EXPECT(m14_new_streaks(&seen) == 4 && said(62));
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        if (b.shot[k].active && b.shot[k].streak)
            EXPECT(b.shot[k].owner == ACR_GEN1_UNIT(0) && b.shot[k].attack == 1000 && b.shot[k].wave_range == 10000 &&
                   b.shot[k].wave_impact == 32 && b.shot[k].vy > 0);   /* down at the player */
    const int32_t ap = b.f[0].ap;
    const int32_t hx = rec(4)->x, hz = rec(4)->z;
    /* Volleys 25 ticks after the film, then every 26 (counter 0x800A8598). */
    int first = -1, second = -1;
    for (int t = 1; t <= 60 && second < 0 && !b.mission.end_ticks; ++t) {
        step(1);
        if (m14_new_streaks(&seen) == 4) { if (first < 0) first = t; else second = t; }
    }
    EXPECT(first == 25 && second == 51);
    EXPECT(b.f[0].ap < ap);                              /* the streaks hit the player */
    EXPECT(rec(4)->x == hx && rec(4)->z == hz && rec(4)->ap == rec(4)->ap_max);   /* it stands, unhurt */
    /* Line 62 over: COM 158 and the mission failed. */
    b.f[0].ap = b.f[0].ap_max;
    for (int t = 0; t < 2000 && !b.mission.end_ticks; ++t) { b.f[0].ap = b.f[0].ap_max; step(1); }
    EXPECT(b.mission.end_ticks && b.mission.run.radio == 158);
    step(100);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_FAILED);

    /* The win: Hercules destroyed before the clock runs out. */
    m14_setup();
    step(200);
    kill(4);
    step(1);
    EXPECT(b.mission.end_ticks && b.mission.run.radio == 153 && saw_out(ACR_MSO_RAVEN, 21));
    step(100);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
}

/* Mission 8 (Cavern Invasion; ACG1PLUS specs/moa-m08.json, chat 4r): the
 * radio zone (point 3) and the exit (point 4), the boxes as the map has
 * them (signed bytes as stored). */
static const char k_m8_secs[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 3 2 248 49220 0 0 12500 -1024 -2000 247 244 10 8 2 18 0 0 0 0 0 0 0 0\n"
    "point 4 2 248 49220 0 0 -4000 -500 -8000 253 251 250 4 2 3 0 0 0 0 0 0 0 0\n";
static void m8_put(int32_t gx, int32_t gy, int32_t gz) {
    b.f[0].ac.x = ACR_GX(gx) * 64; b.f[0].ac.y = gy * 64; b.f[0].ac.z = gz * 64;
}
static void m8_setup(void) {
    EXPECT(load(8));
    EXPECT(acr_gen1_sections_parse(k_m8_secs, &secs) == 1);
    solo(0, 0);
    add(4, 3, 12500, 4950, -6500, 18000, 0, 0, 0);       /* Evil Kiss (no AC record here: it stands) */
    acr_gen1_mission_start_spec(&b, 8, &spec, &secs);
}
static void test_m8(void) {
    EXPECT(load(8) && spec.full && !spec.no_start && spec.notes == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_TURRET_B);
    for (int k = 0; k < spec.notes; ++k) EXPECT(strncmp(spec.note[k], "kind:", 5) && strncmp(spec.note[k], "cond:", 5) &&
                                                strncmp(spec.note[k], "act:", 4));

    /* The zone: lines 41 / 42 come 19 / 139 ticks after the player is
     * first inside point 3's box (x 10,196..14,548, y -4,096..-512, z
     * 560..2,608); leaving does not stop them. */
    m8_setup();
    step(60);
    EXPECT(!said(41));
    m8_put(12500, -2000, 1500);
    step(1);                                             /* inside: the zone word starts */
    m8_put(0, 0, 0);                                     /* and out again */
    step(18);
    EXPECT(!said(41));
    step(1);
    EXPECT(said(41));
    step(119);
    EXPECT(!said(42));
    step(1);
    EXPECT(said(42));
    /* Evil Kiss down at zone tick 150: the arena rank at once, line 44 19
     * ticks later; line 43 (due at 259) is dropped. The exit only counts
     * from line 44 on: in the box before it, no win. */
    step(10);
    kill(4);
    step(1);
    EXPECT(saw_out(ACR_MSO_RAVEN, 17) && !said(44));
    m8_put(-4000, -600, -8000);                          /* inside point 4's box */
    step(18);
    EXPECT(!said(44) && !b.mission.end_ticks);
    step(1);                                             /* line 44, and the exit on the same tick */
    /* Event 6 = ek_line (line 44); COM 153 takes the box on the same tick. */
    EXPECT(((b.mission.run.fired >> 6) & 1) && said(153) && b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
    for (int t = 0; t < 400 && !said(43); ++t) step(1);
    EXPECT(!said(43));
    step(100);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);

    /* Strictly inside (slt both ways, 0x800A24FC-0x800A2568): on the high
     * x edge (-2,976) is out; one unit in is in. */
    m8_setup();
    step(40);
    kill(4);
    step(20);
    EXPECT(said(44));
    m8_put(-2976, -600, -8000);
    step(3);
    EXPECT(!b.mission.end_ticks);
    m8_put(-2977, -600, -8000);
    step(1);
    EXPECT(b.mission.end_ticks);

    /* turret-b: its range is the placement's word 15 (m8 8,000): it wakes
     * within half of it, its first shot no sooner than 20 ticks, a plain
     * shot at 700 that reaches 8,000; then one every 30. */
    m8_setup();
    add(5, 2, 0, 0, 3500, 5000, 120, 0, 0);
    rec(5)->arg = 8000;
    acr_gen1_mission_start_spec(&b, 8, &spec, &secs);
    EXPECT(rec(5)->kind == ACR_GEN1_KIND_TURRET_B);
    uint32_t seen = b.shot_serial;
    int first = -1, second = -1;
    for (int t = 1; t <= 300 && second < 0; ++t) {     /* it starts facing away: turning 32 a tick */
        b.f[0].ap = b.f[0].ap_max;
        step(1);
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
            if (b.shot[k].active && b.shot[k].serial > seen && b.shot[k].owner == ACR_GEN1_UNIT(rec(5) - b.unit)) {
                seen = b.shot[k].serial;
                EXPECT(b.shot[k].wave_range == 8000 && b.shot[k].wave_speed == 700);
                if (first < 0) first = t; else second = t;
            }
    }
    EXPECT(first >= 36 + 20 && second - first == 30);   /* held through the start sequence, then wait 20 */
    /* Out of its wake range (4,000) it sleeps; with no value it never wakes. */
    m8_setup();
    add(5, 2, 0, 0, 4600, 5000, 120, 0, 0);
    rec(5)->arg = 8000;
    acr_gen1_mission_start_spec(&b, 8, &spec, &secs);
    seen = b.shot_serial;
    step(120);
    EXPECT(b.shot_serial == seen);
    m8_setup();
    add(5, 2, 0, 0, 2000, 5000, 120, 0, 0);
    acr_gen1_mission_start_spec(&b, 8, &spec, &secs);
    step(120);
    EXPECT(b.shot_serial == seen || rec(5)->target < 0);
}

/* Mission 10 (Board Spaceship) from its full spec (chat 4s), on a made-up
 * map: the two class-248 boxes the init builds (points 0 and 1, the real
 * shapes: centre + signed bytes x 256), the player alone. */
static const char k_m10_pts[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 0 0 248 49220 0 0 4692 13839 -182 249 253 254 5 2 0 0 0 0 0 0 0 0 0\n"
    "point 1 0 248 49220 0 0 -4267 7000 -3500 253 253 251 3 2 4 0 0 0 0 0 0 0 0\n";
static void m10_setup(void) {
    solo(0, 0);
    EXPECT(acr_gen1_sections_parse(k_m10_pts, &secs) == 1);
    add(5, 4, 9000, 0, 9000, 10000, 0, 0, 0);              /* William: no record here, so he only stands */
    acr_gen1_mission_start_spec(&b, 10, &spec, &secs);
}
static void m10_put(int32_t gx, int32_t gy, int32_t gz) {
    b.f[0].ac.x = ACR_GX(gx) * 64; b.f[0].ac.y = gy * 64; b.f[0].ac.z = gz * 64;
}
/* Shots by unit ui since serial `from` (counts and the newest speed). */
static int shots_of(int ui, uint32_t *from, int *speed) {
    int n = 0;
    uint32_t top = *from;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *sh = &b.shot[k];
        if (!sh->active || sh->owner != ACR_GEN1_UNIT(ui) || sh->serial <= *from) continue;
        ++n;
        if (sh->serial > top) top = sh->serial;
        *speed = sh->wave_speed;
    }
    *from = top;
    return n;
}

static void test_m10(void) {
    EXPECT(load(10) && spec.full && !spec.no_start && spec.notes == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_FLYER_INDOOR);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_TURRET_B);

    /* Line 49 once, 20 ticks after control (tick 36). */
    m10_setup();
    step(36 + 20);                                       /* ticks 0-55 */
    EXPECT(!said(49));
    step(1);
    EXPECT(said(49));
    until_quiet();
    step(400);
    EXPECT(!said(49));                                   /* never again */

    /* Point 1's box (x -5,035..-3,499, y 6,232..7,512, z -4,780..-2,476):
     * lines 50 / 51 come 19 / 139 ticks after the player is first inside;
     * William down at zone tick 60: rank 15 at once, line 51 dropped. */
    m10_setup();
    step(60);
    m10_put(-4267, 7000, -3500);
    step(1);
    m10_put(0, 0, 0);                                    /* and out again */
    step(18);
    EXPECT(!said(50));
    step(1);
    EXPECT(said(50));
    step(40);
    kill(5);
    step(1);
    EXPECT(saw_out(ACR_MSO_RAVEN, 15));
    for (int t = 0; t < 200; ++t) { step(1); EXPECT(!said(51)); }
    /* Without the kill, line 51 at 139. */
    m10_setup();
    step(60);
    m10_put(-4267, 7000, -3500);
    step(1);
    m10_put(0, 0, 0);
    step(138);
    EXPECT(!said(51));
    step(1);
    EXPECT(said(51));

    /* The win: inside point 0's box, 49 held ticks, then film 0x200
     * (skipped). Its lines 52-54 play first, the fight held, then COM 153
     * (box 200) and the 100 end ticks (owner decision 2026-12-04). */
    m10_setup();
    step(60);
    until_quiet();
    m10_put(4692 + 1000, 13839, -183);                  /* strictly inside (z box -694..-182) */
    step(1);
    EXPECT(acr_gen1_mspec_frozen(&b));
    step(49);
    EXPECT(b.mission.run.radio == 52 && said(53) && said(54) && !said(153) && !b.mission.end_ticks);
    EXPECT(acr_gen1_mspec_frozen(&b));
    until_showing(53);
    until_showing(54);
    EXPECT(!said(153) && !b.mission.end_ticks && acr_gen1_mspec_frozen(&b));
    until_showing(153);
    EXPECT(b.mission.run.radio_box == 200 && b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
    step(101);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);

    /* The indoor flyer over no floor (so its floor is the player's height,
     * 0): it closes in and, on average, keeps 128..384 above (it swings a
     * few hundred either way: nothing stops it here). */
    m10_setup();
    const int fi = add(6, 1, 0, -300, 6000, 2000, 150, 0, 0);
    acr_gen1_mission_start_spec(&b, 10, &spec, &secs);
    acr_gen1_unit *f = &b.unit[fi];
    EXPECT(f->kind == ACR_GEN1_KIND_FLYER_INDOOR && f->brain == ACR_GEN1_BRAIN_FLYER && f->burst == 10 &&
           f->fl_clock == 100 && !f->fl_mode);
    int64_t sum_up = 0;
    int n_up = 0, near = 99999;
    for (int t = 0; t < 600; ++t) {
        b.f[0].ap = b.f[0].ap_max;
        f->fl_clock = 100;                               /* held in gun mode */
        step(1);
        if (t > 150) { sum_up += -f->y / 64; ++n_up; }
        const int64_t dx = (f->x - b.f[0].ac.x) / 64, dz = (f->z - b.f[0].ac.z) / 64;
        const int d = (int)sqrt((double)(dx * dx + dz * dz));
        if (d < near) near = d;
    }
    EXPECT(sum_up / n_up >= 100 && sum_up / n_up <= 420);
    EXPECT(near < 4000);
    /* Held 2,000 out, level with the player: the gun's shots tick by tick.
     * Its body keeps turning toward its goal (a random point by the player)
     * and the gun can follow only 32 a tick, so aim comes and goes (as on
     * the disc): bursts are runs of at most 5 plain shots at 900, 2 apart,
     * and after a full run the wait (10, counting 2 a tick on aim) leaves
     * at least 8 ticks to the next shot. */
    int at[64], shots = 0, speed = 0;
    uint32_t from = b.shot_serial;
    for (int t = 0; t < 200 && shots < 64; ++t) {
        b.f[0].ap = b.f[0].ap_max;
        f->x = ACR_GX(0) * 64; f->z = 2000 * 64; f->y = -300 * 64;
        f->fvx = f->fvy = f->fvz = 0;
        f->fl_clock = 100;
        step(1);
        for (int n = shots_of(fi, &from, &speed); n > 0 && shots < 64; --n) { at[shots++] = t; EXPECT(speed == 900); }
    }
    EXPECT(shots >= 10);
    int run = 1, full_runs = 0;
    for (int q = 1; q < shots; ++q) {
        const int gap = at[q] - at[q - 1];
        EXPECT(gap >= 2);
        if (gap == 2) { ++run; EXPECT(run <= 5); continue; }
        if (run == 5) { ++full_runs; EXPECT(gap >= 8); }
        run = 1;
    }
    EXPECT(full_runs >= 1);
    /* Energy mode: it turns to the player (it starts facing away); 3 shots
     * at 720, 2 apart; the wait 30 makes the next burst 18 after. */
    f->fl_mode = 1; f->burst = 0; f->timer = 0;
    f->yaw = (uint16_t)((f->yaw + 1500) & 4095);
    from = b.shot_serial;
    shots = 0;
    for (int t = 0; t < 60 && shots < 16; ++t) {
        b.f[0].ap = b.f[0].ap_max;
        f->x = ACR_GX(0) * 64; f->z = 2000 * 64; f->y = -300 * 64;
        f->fvx = f->fvy = f->fvz = 0;
        f->fl_clock = 100;
        step(1);
        for (int n = shots_of(fi, &from, &speed); n > 0 && shots < 16; --n) { at[shots++] = t; EXPECT(speed == 720); }
    }
    EXPECT(shots >= 4 && at[1] - at[0] == 2 && at[2] - at[1] == 2 && at[3] - at[2] == 18);
    /* The coin flip: with the clock run out the mode changes about half the time. */
    int flips = 0;
    for (int k = 0; k < 40; ++k) {
        const uint8_t m = f->fl_mode;
        f->fl_clock = 0;
        step(1);
        flips += f->fl_mode != m;
        EXPECT(f->fl_clock == 100 || f->fl_clock == 99);
    }
    EXPECT(flips > 5 && flips < 35);
}

/* Mission 18 (Enter Factory) from its full spec (chat 4t), on a made-up
 * map: point 0's box (class 248, x -6,922..-4,618, y -8,746..-7,466,
 * z 1,228..3,532), point 10 past door 68 (class 253), doors 68 / 92 / 93
 * and lift 96 (its state is set by hand here: the lift rule has its own
 * tests). */
static const char k_m18_pts[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 0 0 248 49220 0 0 -5642 -7978 2508 251 253 251 4 2 4 0 0 0 0 0 0 0 0\n"
    "point 10 0 253 49152 0 0 -5632 -2500 18750 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
static const char k_m18_gim[] =
    "door 68 68 0 -5437 -2968 18375 400 400 10 312 0 3 0 0 0 0 0\n"
    "door 92 92 0 -1562 -2750 22562 400 400 6 250 0 3 0 0 0 0 0\n"
    "door 93 93 0 -1562 -2750 22187 400 400 6 250 0 3 0 0 0 0 0\n"
    "lift 96 96 0 -2469 22375 500 220 20 -2469 -2250 0 0 22375 0 22375 0 0 0\n";
static void m18_setup(void) {
    solo(2500, -11925);
    EXPECT(acr_gen1_sections_parse(k_m18_pts, &secs) == 1);
    add(4, 1, -6132, -2500, 22500, 17000, 0, 0, 0x2C0);
    add(5, 1, -5132, -2500, 22500, 17000, 0, 0, 0x2C0);
    acr_gen1_gimmicks_parse(k_m18_gim, &b.gim);
    acr_gen1_mission_start_spec(&b, 18, &spec, &secs);
}
static void m18_put(int32_t gx, int32_t gy, int32_t gz) {
    b.f[0].ac.x = ACR_GX(gx) * 64; b.f[0].ac.y = gy * 64; b.f[0].ac.z = gz * 64;
}

static void test_m18(void) {
    EXPECT(load(18) && spec.full && !spec.no_start && spec.notes == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_ENEMY_AC);

    /* The radio clock: 140 set on the release pass (tick 36), run out
     * 139 ticks later and every 140 after. Lines 105 and 106, then none. */
    m18_setup();
    EXPECT(!rec(4)->active && !rec(5)->active);           /* flag 0x40: made by door 68 */
    step(36 + 139);                                       /* ticks 0-174 */
    EXPECT(!said(105));
    step(1);
    EXPECT(said(105));
    until_quiet();
    for (int t = (int)b.mission.run.tick; t < 36 + 139 + 140; ++t) step(1);
    EXPECT(!said(106));
    step(1);
    EXPECT(said(106));
    for (int t = 0; t < 900; ++t) { step(1); EXPECT(!said(107) && b.mission.run.radio != 105); }

    /* Point 0's box at tick 60: no 105 / 106; 107 at the first run-out
     * (tick 175), then 108-110 140 apart. */
    m18_setup();
    step(60);
    m18_put(-5642, -7978, 2508);
    step(1);
    m18_put(2500, 0, -11925);                             /* out again: the stage stays */
    step(175 - 61);
    EXPECT(!said(107));
    step(1);
    EXPECT(said(107) && !said(105));
    for (int n = 108; n <= 110; ++n) {
        until_quiet();
        while (!said(n) && b.mission.run.tick < 2000) step(1);
        EXPECT(said(n) && (b.mission.run.tick - 176) % 140 == 0);
    }
    for (int t = 0; t < 500; ++t) { step(1); EXPECT(!said(111) && b.mission.run.radio != 107); }

    /* Door 68 opening: the two ACs made, the film skipped: the player put
     * at point 10 facing 0, door 68 opened for good then shut, lines
     * 111-113 queued; the clock says nothing more. */
    m18_setup();
    step(60);
    const int d68 = acr_gen1_door_find(&b.gim, 68);
    EXPECT(d68 >= 0);
    acr_gen1_door_set_state(&b.gim, d68, 1);
    step(1);
    EXPECT(rec(4)->active && rec(5)->active);
    EXPECT(b.f[0].ac.x == ACR_GX(-5632) * 64 && b.f[0].ac.y == -2500 * 64 && b.f[0].ac.z == 18750 * 64);
    EXPECT(b.f[0].ac.yaw == (uint16_t)ACR_FYAW(0));
    EXPECT(said(111) && said(112) && said(113));
    EXPECT(b.gim.door[d68].state == 0 || b.gim.door[d68].state == 2 || b.gim.door[d68].state == 10);
    for (int t = 0; t < 700; ++t) { step(1); EXPECT(!said(105) && !said(107)); }

    /* Both ACs down: line 114; doors 92 / 93 open for good once the radio is idle. */
    kill(4);
    step(5);
    EXPECT(!said(114));
    kill(5);
    step(1);
    EXPECT(said(114));
    const int d92 = acr_gen1_door_find(&b.gim, 92), d93 = acr_gen1_door_find(&b.gim, 93);
    EXPECT(b.gim.door[d92].state == 0 && b.gim.door[d93].state == 0);
    until_quiet();
    step(1);
    EXPECT(b.gim.door[d92].state >= 4 && b.gim.door[d93].state >= 4);

    /* Lift 96 used: everything held; the fade 32 ticks later, the end 64
     * after the lift, done 100 after that. No line. */
    const int l96 = acr_gen1_lift_find(&b.gim, 96);
    EXPECT(l96 >= 0);
    b.gim.lift[l96].way = 1;
    step(1);
    EXPECT(acr_gen1_mspec_frozen(&b) && !b.mission.end_ticks);
    step(31);
    EXPECT(!saw_out(ACR_MSO_FADE_BLACK, 32));
    step(1);
    EXPECT(saw_out(ACR_MSO_FADE_BLACK, 32) && !b.mission.end_ticks);
    step(31);
    EXPECT(!b.mission.end_ticks);
    step(1);
    EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL) && b.mission.run.radio < 0);
    step(101);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
}

/* Mission 4 (Recover Meteorite) from its full spec (chat 4u): the hook's
 * steps with their pass counts, the eight sections it breaks at the start
 * (they stay, solid), and the hover craft (type 1). A made-up map: one
 * crater piece (5) and one prop (184), both 0 HP as on the disc. */
static const char k_m4_gim[] =
    "breakable 5 5 0 0 0 7500 125 0 0 0 0 -125 0 0 0 146\n"           /* its wreck: area 146 (2026-12-07 imports) */
    "breakable 184 184 1300 -100 -1400 200 100 0 0 0 0 -200 0 0 0 -1\n";
static const char k_m4_pts[] = "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
                               "point 5 4 253 49152 0 0 0 0 -3000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
                               "point 6 4 253 49152 0 0 6000 -20000 22000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
static void m4_setup(void) {
    solo(0, -8000);
    EXPECT(acr_gen1_sections_parse(k_m4_pts, &secs) == 1);
    for (int r = 5; r <= 9; ++r) add(r, 1, -4000 + 300 * r, -200, 10000, 1600, 50, 0, 0);
    add(4, 2, -13000, 0, 10000, 15000, 0, 0, 0x1C0);
    acr_gen1_gimmicks_parse(k_m4_gim, &b.gim);
    acr_gen1_mission_start_spec(&b, 4, &spec, &secs);
}

static void test_m4(void) {
    EXPECT(load(4) && spec.full && !spec.no_start);
    for (int k = 0; k < spec.notes; ++k) EXPECT(!strcmp(spec.note[k], "skip:cutscene hook"));
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_HOVER);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_ENEMY_AC);

    /* The intro (2026-12-07): film 0's lines 3 and 5; its meteorite played:
     * it comes down point 6 -> point 5 at 128 a tick for 200 ticks with the
     * fight held, then the white fade (32), then the crater: the piece
     * swapped for its wreck area (no more hits), the prop untouched, the fade
     * back from white (18); line 6 120 passes after the crater. */
    m4_setup();
    for (int r = 5; r <= 9; ++r) { rec(r)->brain = ACR_GEN1_BRAIN_NONE; rec(r)->attack = 0; }   /* the flow only */
    EXPECT(!rec(4)->active);
    const int c5 = acr_gen1_breakable_find(&b.gim, 5), p184 = acr_gen1_breakable_find(&b.gim, 184);
    EXPECT(c5 >= 0 && p184 >= 0);
    EXPECT(b.gim.breakable[c5].has_wreck && b.gim.breakable[c5].wreck_area == 146 && b.gim.breakable[c5].wreck_offset[1] == 30000);
    EXPECT(!b.gim.breakable[p184].has_wreck);
    step(1);
    EXPECT(said(3) && said(5));
    {
        float at[3], dir[3];
        int slot = 0;
        EXPECT(acr_gen1_mspec_fall(&b, 0.0f, at, &slot, dir) && slot == 72);
        EXPECT(at[2] > 15000 && at[1] < -10000 && dir[1] > 0 && dir[2] < 0);   /* high, far, coming down toward point 5 */
    }
    while (b.mission.run.tick < 200) {
        EXPECT(acr_gen1_mspec_frozen(&b) && b.gim.breakable[c5].hp > 0);
        step(1);
    }
    step(1);
    { float at[3], dir[3]; int slot; EXPECT(!acr_gen1_mspec_fall(&b, 0.0f, at, &slot, dir)); }   /* landed */
    EXPECT(saw_out(ACR_MSO_FADE_WHITE, 32) && b.gim.breakable[c5].hp > 0);
    while (b.mission.run.tick < 233) step(1);
    EXPECT(b.gim.breakable[c5].hp == 0 && b.gim.breakable[c5].offset[1] == 30000 && b.gim.breakable[c5].wreck_offset[1] == 0);
    EXPECT(b.gim.breakable[p184].hp > 0);
    EXPECT(saw_out(ACR_MSO_FADE_FROM_WHITE, 18));
    { const int32_t at[3] = { 0, -60, 0 }; EXPECT(!acr_gen1_gimmicks_hit(&b.gim, at, 0, 50)); }   /* no more hits */
    while (b.mission.run.tick < 233 + 119) { step(1); EXPECT(!said(6)); }
    step(1);
    EXPECT(said(6) && !acr_gen1_mspec_frozen(&b));
    { const int32_t at[3] = { 1300, -150, -1400 }; EXPECT(acr_gen1_gimmicks_hit(&b.gim, at, 0, 1)); }   /* any hit */
    EXPECT(b.gim.breakable[p184].hp == 0 && b.gim.breakable[p184].offset[1] == 30000);

    /* Units 5-9 down: line 94 19 passes later (the counter loses 1 on the
     * pass that sets it); Regulon made the pass the radio is idle again
     * (film 1 skipped: line 7), line 8 19 passes after him. */
    until_quiet();
    step(10);
    for (int r = 5; r <= 9; ++r) kill(r);
    step(1);
    const uint32_t down = b.mission.run.tick;
    while (b.mission.run.tick < down + 18) { step(1); EXPECT(!said(94)); }
    step(1);
    EXPECT(said(94) && !rec(4)->active);
    for (int t = 0; t < 4000 && !rec(4)->active; ++t) { EXPECT(said(94)); step(1); }
    EXPECT(rec(4)->active && said(7) && !said(94));
    /* where film 1 keys him: (-8,000, 0, 4,000), facing 0x800, inside the
     * combat area (his placement, x -13,000, is outside it) */
    EXPECT(rec(4)->x == ACR_GX(-8000) * 64 && rec(4)->z == 4000 * 64 && rec(4)->yaw == (uint16_t)ACR_FYAW(2048));
    const uint32_t made = b.mission.run.tick;
    while (b.mission.run.tick < made + 18) { step(1); EXPECT(!said(8)); }
    step(1);
    EXPECT(said(8));

    /* Regulon down: rank 22 beaten; line 9 9 passes later; line 153 (box
     * 200) and the win after 9 passes with no line up. */
    until_quiet();
    kill(4);
    step(1);
    EXPECT(saw_out(ACR_MSO_RAVEN, 22));
    step(8);
    EXPECT(!said(9));
    step(1);
    EXPECT(said(9) && !b.mission.end_ticks);
    until_quiet();
    step(7);
    EXPECT(!b.mission.end_ticks && !said(153));
    step(1);
    EXPECT(b.mission.end_ticks && said(153) && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
    step(101);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);

    /* The hover craft alone (no stage: the floor is at 0): it settles 200
     * above it, comes in, fires bursts from its first pair and shells from
     * its second. */
    m4_setup();
    for (int r = 6; r <= 9; ++r) kill(r);
    acr_gen1_unit *h = rec(5);
    h->attack2 = 300; h->impact2 = 40;
    EXPECT(h->kind == ACR_GEN1_KIND_HOVER && h->brain == ACR_GEN1_BRAIN_FLYER && h->shared == 20 && h->timer == 2);
    int lo = 99999, hi = -99999, near = 99999, gun = 0, shells = 0;
    uint32_t last_serial = b.shot_serial;
    for (int t = 0; t < 2000; ++t) {
        b.f[0].ap = b.f[0].ap_max;
        h->ap = h->ap_max;
        step(1);
        if (t > 300) {
            const int up = -h->y / 64;
            if (up < lo) lo = up;
            if (up > hi) hi = up;
        }
        const int64_t dx = (h->x - b.f[0].ac.x) / 64, dz = (h->z - b.f[0].ac.z) / 64;
        const int d = (int)sqrt((double)(dx * dx + dz * dz));
        if (d < near) near = d;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
            const acr_gen1_shot *sh = &b.shot[k];
            if (!sh->active || sh->owner != ACR_GEN1_UNIT((int)(h - b.unit)) || sh->serial <= last_serial) continue;
            if (sh->attack == 300) { ++shells; EXPECT(sh->wave_impact == 40 && sh->wave_range == 4000); }
            else { ++gun; EXPECT(sh->attack == 50 && sh->wave_range == 4000); }
        }
        last_serial = b.shot_serial;
    }
    EXPECT(lo >= 195 && hi <= 205);                        /* locked 200 above the floor */
    EXPECT(near < 2500);                                   /* it came in */
    EXPECT(gun >= 20);                                     /* bursts */
    EXPECT(shells >= 1);
}

/* Mission 17 (Defend Laboratory) from its full spec (chat 4v): three waves
 * of two ACs, each wave's gate line twice (60 radio-idle passes apart),
 * then Hustler One: "Why are you here?" when first hit, and at AP 0 he
 * stays standing (keep_alive), the ending film is skipped (line 76, the
 * player at point 0, Hustler at point 1), COM 153 and the win. */
static const char k_m17_pts[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 0 0 253 0 0 0 1000 0 2000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
    "point 1 0 253 0 0 0 3000 0 4000 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
static void m17_setup(void) {
    solo(0, -8000);
    EXPECT(acr_gen1_sections_parse(k_m17_pts, &secs) == 1);
    add(4, 1, -2000, 0, 6000, 5000, 0, 0, 0);
    add(5, 1, -1000, 0, 6000, 5000, 0, 0, 0);
    for (int r = 6; r <= 9; ++r) add(r, 1, 1000 * (r - 6), 0, 7000, 5000, 0, 0, 0x2C0);
    add(10, 2, 0, 0, 9000, 18000, 0, 0, 0x2C0);
    acr_gen1_mission_start_spec(&b, 17, &spec, &secs);
}
/* Steps until line n shows (at most 4000); returns the steps taken. */
static int steps_until(int line) {
    int t = 0;
    while (t < 4000 && !said(line)) { step(1); ++t; }
    return t;
}
static void test_m17(void) {
    EXPECT(load(17) && spec.full && !spec.no_start && spec.notes == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_ENEMY_AC);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_ENEMY_AC);
    EXPECT(spec.unit[0].wp_recs == 6 && spec.num[spec.unit[0].wp_first] == 4 && spec.num[spec.unit[0].wp_first + 1] == 3);

    m17_setup();
    EXPECT(!rec(6)->active && !rec(10)->active);          /* flag 0x40: made by the hook */
    EXPECT(rec(10)->keep && !rec(4)->keep);
    /* Wave 1: Gate Three's line, then again 60 radio-idle passes later. */
    steps_until(73);
    EXPECT(said(73) && b.mission.run.tick > 60);
    until_quiet();
    { const int t = steps_until(73); EXPECT(t >= 59 && t <= 61); }
    until_quiet();
    step(300);
    EXPECT(!said(73) && !said(71));                       /* twice only */

    /* Wave 1 down: 6 / 7 made, Gate One's line twice. */
    kill(4); kill(5);
    step(1);
    EXPECT(rec(6)->active && rec(7)->active && !rec(8)->active);
    { const int t = steps_until(71); EXPECT(t >= 59 && t <= 61); }
    until_quiet();
    { const int t = steps_until(71); EXPECT(t >= 59 && t <= 61); }

    /* Wave 2 down while its line is due: the line is dropped, wave 3 made,
     * Gate Two's line. */
    until_quiet();
    step(30);
    kill(6); kill(7);
    step(1);
    EXPECT(rec(8)->active && rec(9)->active);
    { const int t = steps_until(72); EXPECT(t >= 59 && t <= 61); }
    EXPECT(!said(71));

    /* Wave 3 down: Hustler One made, Gate Four's line once. */
    until_quiet();
    kill(8); kill(9);
    step(1);
    acr_gen1_unit *h = rec(10);
    EXPECT(h->active && !said(75));
    h->brain = ACR_GEN1_BRAIN_NONE; h->attack = 0;        /* the flow only */
    { const int t = steps_until(74); EXPECT(t >= 59 && t <= 61); }
    until_quiet();
    step(400);
    EXPECT(!said(74) && !said(72));

    /* First hit: line 75. */
    h->ap -= 500;
    step(1);
    EXPECT(said(75));
    until_quiet();

    /* AP 0: he stands (not destroyed, no explosion), frozen; film 0
     * skipped: the player at point 0, him at point 1, line 76; then COM
     * 153 and the win. */
    h->ap = 0;
    step(1);
    EXPECT(h->active && !h->down && h->frozen);
    EXPECT(b.f[0].ac.x == ACR_GX(1000) * 64 && b.f[0].ac.z == 2000 * 64);
    EXPECT(h->x == ACR_GX(3000) * 64 && h->z == 4000 * 64);
    EXPECT(said(76));
    for (int t = 0; t < 2000 && !said(153); ++t) step(1);
    EXPECT(said(153) && b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
    step(101);
    EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
    EXPECT(h->active && !h->down);

    /* The player down: the mission has no failure of its own; the script
     * stops (the battle's loss ends it): the next wave never comes. */
    m17_setup();
    step(100);
    b.f[0].ap = 0;
    kill(4); kill(5);
    step(300);
    EXPECT(acr_gen1_mission_players_down(&b) && !rec(6)->active && !b.mission.end_ticks);
}

/* Mission 9 (Enter Abandoned Mine) from its full spec (chat 4v): line 45,
 * The Wolf's lines once the player is in point 3's box, the gate (door
 * 169) unlocked when he is down, line 48 when it opens, the container. */
static const char k_m9_pts[] =
    "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
    "point 1 0 51 0 32 32 0 0 600 5 153 0 0 0 0 1 0 0 0 0 0 0 0\n"
    "point 3 0 248 49220 0 0 5000 0 0 246 252 246 10 4 10 0 0 0 0 0 0 0 0\n";
static const char k_m9_gim[] =
    "door 169 169 0 0 0 9000 500 750 6 500 159 3 0 0 1 0 0\n";
static void m9_setup(void) {
    solo(0, -8000);
    EXPECT(acr_gen1_sections_parse(k_m9_pts, &secs) == 1);
    add(4, 3, 0, 0, 7000, 18000, 0, 0, 0x200);
    acr_gen1_gimmicks_parse(k_m9_gim, &b.gim);
    acr_gen1_mission_start_spec(&b, 9, &spec, &secs);
}
static void m9_put(int32_t gx, int32_t gy, int32_t gz) {
    b.f[0].ac.x = ACR_GX(gx) * 64; b.f[0].ac.y = gy * 64; b.f[0].ac.z = gz * 64;
}
static void test_m9(void) {
    EXPECT(load(9) && spec.full && !spec.no_start && spec.notes == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 3, NULL) == ACR_GEN1_KIND_ENEMY_AC);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_FLYER_INDOOR);

    m9_setup();
    rec(4)->brain = ACR_GEN1_BRAIN_NONE;                  /* the flow only */
    step(36 + 19);                                        /* ticks 0-54 */
    EXPECT(!said(45));
    step(1);
    EXPECT(said(45));
    until_quiet();
    /* Into point 3's box: 46 19 passes later, 47 139. */
    m9_put(5000, -100, 0);
    step(1);
    m9_put(0, 0, -8000);
    step(18);
    EXPECT(!said(46));
    step(1);
    EXPECT(said(46));
    for (int t = 0; t < 119; ++t) { step(1); EXPECT(!said(47)); }
    step(1);
    EXPECT(said(47));
    /* The gate stays locked until The Wolf is down; then rank 14, unlocked. */
    const int d = acr_gen1_door_find(&b.gim, 169);
    EXPECT(d >= 0 && b.gim.door[d].radio == 159);
    kill(4);
    step(1);
    EXPECT(saw_out(ACR_MSO_RAVEN, 14) && b.gim.door[d].radio == 0);
    until_quiet();
    acr_gen1_door_set_state(&b.gim, d, 1);
    step(19);
    EXPECT(!said(48));
    step(1);
    EXPECT(said(48) && !b.mission.end_ticks);
}

int main(void) {
    acr_gen1_world_mirror = 1;
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);

    /* ---- every built-in spec reads; the checker's list of what isn't played ---- */
    EXPECT(acr_gen1_mspec_builtin_count() == 20 + acr_gen1_custom_count());   /* + our own mission files */
    int full = 0;
    for (int i = 0; i < 20; ++i) {
        EXPECT(load(i));
        EXPECT(spec.slot == i && !strcmp(spec.game, "moa") && spec.events > 0);
        full += spec.full;
        for (int k = 0; spec.full && k < spec.notes; ++k)     /* the full ones: only cosmetic gaps */
            EXPECT(!strcmp(spec.note[k], "skip:cutscene hook") || !strcmp(spec.note[k], "fx:map_sprites") ||
                   !strcmp(spec.note[k], "fx:solid_props") || !strcmp(spec.note[k], "fx:hull_smoke"));
    }
    EXPECT(full == 13);                                  /* 0, 15, (chat 4b) 2, (chat 4c) 12, (chat 4i) 1, (chat 4m) 11, (chat 4q) 14, (chat 4r) 8, (chat 4s) 10, (chat 4t) 18, (chat 4u) 4, (chat 4v) 17, 9 */
    EXPECT(load(0) && spec.full && spec.events == 4 && spec.player_start == 0);
    EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_MT_SHORT);
    EXPECT(load(15) && spec.full && spec.smoke_wrecks);
    EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_CANNON && acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_LAUNCHER);
    {   /* a made-up spec: all / any / not, flags, a timer, ticks_after */
        static const char js[] =
            "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":3,\"name\":\"T\",\"detail\":\"full\","
            "\"events\":[{\"id\":\"a\",\"when\":{\"ticks_after_control\":0},\"once\":true,"
            "\"do\":[{\"set_flag\":\"x\"},{\"start_timer\":{\"ticks\":50,\"message\":62,\"code\":\"0x100\"}}]},"
            "{\"id\":\"b\",\"when\":{\"all\":[{\"flag\":\"x\"},{\"not\":{\"destroyed\":[4]}}],\"any\":[{\"timer_left_le\":10},{\"hook_event\":2}]},"
            "\"once\":true,\"do\":[{\"message\":7},{\"mystery\":1}]},"
            "{\"id\":\"c\",\"when\":{\"ticks_after\":{\"event\":\"b\",\"ticks\":5}},\"once\":true,\"do\":[{\"stop_timer\":true}]}]}";
        char err[64];
        EXPECT(acr_gen1_mspec_parse(js, strlen(js), &spec, err, sizeof err));
        EXPECT(spec.events == 3 && spec.flags == 1);
        int unsupported = 0;                             /* hook_event is played since chat 4b */
        for (int k = 0; k < spec.notes; ++k) unsupported += !strcmp(spec.note[k], "cond:hook_event") || !strcmp(spec.note[k], "act:mystery");
        EXPECT(unsupported == 1);
        solo(0, 0);
        add(4, 1, 0, 0, 30000, 100, 0, 0, 0);
        acr_gen1_mission_start_spec(&b, 3, &spec, NULL);
        for (int t = 0; t < 36; ++t) acr_gen1_mission_tick(&b);   /* ticks 0-35: held */
        EXPECT(b.mission.run.control_at < 0 && !b.mission.run.flags && acr_gen1_mspec_frozen(&b));
        acr_gen1_mission_tick(&b);                      /* tick 36: control; event a: flag x, the clock (50) */
        EXPECT(b.mission.run.control_at == 36 && b.mission.run.flags == 1 && b.mission.clock == 50);
        for (int t = 0; t < 39; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.clock == 11 && b.mission.run.radio != 7);
        acr_gen1_mission_tick(&b);                      /* 10 left: event b */
        EXPECT(b.mission.run.radio == 7 && ((b.mission.run.fired >> 1) & 1));
        for (int t = 0; t < 4; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.clock == 6);
        acr_gen1_mission_tick(&b);                      /* 5 after b: event c stops the clock */
        EXPECT(b.mission.clock == 0 && !b.mission.end_ticks);
        /* The clock running out: its line and failed (the timer's code 0x100). */
        acr_gen1_mission_start_spec(&b, 3, &spec, NULL);
        b.mission.run.fired = 1;
        b.mission.run.control_at = 0;
        b.mission.run.frozen = 0;
        b.mission.run.tick = 40;
        b.mission.clock = 3;
        b.mission.run.clock_message = 62;
        b.mission.run.clock_failed = 1;
        kill(4);                                        /* event b can't fire (not destroyed fails) */
        for (int t = 0; t < 3; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.run.radio == 62 && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && b.mission.end_ticks);
        for (int t = 0; t < 101; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_FAILED);
    }

    /* ---- map sections: the player's section and the active set ---- */
    {
        static const char txt[] =
            "# made up\n"
            "section 1 0 0 -1000 0 1000 0 1000 500 0 500 2 2 32771\n"
            "section 2 0 1000 -1000 0 2000 0 1000 1500 0 500 1 1\n"
            "section 3 0 2000 -1000 0 3000 0 1000 2500 0 500 2 2 4\n"
            "section 4 0 3000 -1000 0 4000 0 1000 3500 0 500 1 3\n"
            "section 5 512 0 -1000 0 4000 0 1000 2000 0 500 0\n"    /* bit 9: never the player's */
            "section 6 16384 0 -1000 0 1000 0 1000 500 0 500 0\n";  /* bit 14: weak */
        EXPECT(acr_gen1_sections_parse(txt, &secs) == 6);
        const int32_t p1[3] = { 500, 0, 500 }, p2[3] = { 1500, 0, 500 }, far[3] = { 9000, 0, 500 };
        EXPECT(acr_gen1_section_find(&secs, -1, p1) == 1);
        EXPECT(acr_gen1_section_find(&secs, 6, p1) == 1);      /* the previous one is weak: a better one wins */
        EXPECT(acr_gen1_section_find(&secs, 1, p2) == 2);      /* in the previous one's links */
        EXPECT(acr_gen1_section_find(&secs, 2, far) == 2);     /* in none: the nearest of the previous one and its links */
        uint32_t set[ACR_GEN1_SECTIONS / 32];
        acr_gen1_sections_active(&secs, 1, set);
        EXPECT(((set[0] >> 1) & 1) && ((set[0] >> 2) & 1) && ((set[0] >> 3) & 1));
        EXPECT(((set[0] >> 4) & 1));                          /* 3 has bit 15: its links too */
        acr_gen1_sections_active(&secs, 4, set);
        EXPECT(((set[0] >> 4) & 1) && ((set[0] >> 3) & 1) && !((set[0] >> 2) & 1) && !((set[0] >> 1) & 1));
    }

    /* ---- Eliminate Fugitive (mission 0) ---- */
    static const char k_doors[] =
        "door 290 290 0 2500 0 2500 400 750 8 750 0 4 74 0 0 1 0\n"
        "door 153 153 0 -2500 0 2500 400 750 6 500 159 3 0 0 0 0 0\n"
        "breakable 285 285 -6000 -500 6000 300 600 3000 1 1 153 -1000 0\n";
    static const char k_secs[] =
        "section 0 0 -20000 -5000 -1000 20000 0 1000 0 0 0 1 1\n"       /* where the player starts */
        "section 1 0 -20000 -5000 1000 20000 0 9000 0 0 5000 1 0\n"
        "section 2 0 -20000 -5000 9000 20000 0 20000 0 0 14000 1 1\n";  /* far: not linked to 0 */
    {
        EXPECT(load(0));
        EXPECT(acr_gen1_sections_parse(k_secs, &secs) == 3);
        solo(0, 0);
        add(4, 1, 0, 0, 15000, 1, 0, 2, 0);              /* the Armored Car: 1 AP, far away */
        add(5, 3, 2500, 0, 3000, 10000, 0, 2, 0x40);     /* the one the ending makes */
        add(6, 2, 0, 0, 3000, 800, 200, 1, 0);           /* an MT next door */
        add(7, 2, 3000, 0, 14000, 800, 200, 2, 0);       /* an MT far away */
        acr_gen1_gimmicks_parse(k_doors, &b.gim);
        acr_gen1_mission_start_spec(&b, 0, &spec, &secs);
        EXPECT(b.mission.run.on && b.mission.spec == &spec);
        EXPECT(rec(6)->brain == ACR_GEN1_BRAIN_MT_SHORT && rec(4)->brain == ACR_GEN1_BRAIN_NONE);
        EXPECT(!rec(4)->active && !rec(6)->active && rec(5)->wait == ACR_GEN1_WAIT_HIDDEN);
        /* The start sequence: frozen for 36 ticks, COM 151, sound 35 at 22. */
        const int32_t x0 = b.f[0].ac.x, z0 = b.f[0].ac.z;
        acr_gen1_input go[4];
        memset(go, 0, sizeof go);
        go[0].move = 1;
        for (int t = 0; t < 30; ++t) acr_gen1_battle_step(&b, go, idle);
        EXPECT(b.f[0].ac.x == x0 && b.f[0].ac.z == z0);  /* the pilot can't move */
        EXPECT(b.mission.run.radio == 151 && b.mission.run.radio_box == 0);   /* rank 0 (0x80091104) */
        EXPECT(saw_out(ACR_MSO_SOUND, 35));
        /* By section: the MT next door (section 1, linked) is made, the far ones aren't. */
        EXPECT(rec(6)->active && !rec(7)->active && !rec(4)->active);
        step(7);
        EXPECT(!acr_gen1_mspec_frozen(&b) && b.mission.run.control_at == 36);
        step(9);
        EXPECT(said(10) && b.mission.run.radio == 151);  /* line 10, 9 ticks after control, waits for 151 */
        step(190);
        EXPECT(said(11));
        /* The drone MT has been shooting: 28 AP a hit (200 x 27 >> 6 = 84, x 2 / 3 = 56, half). */
        EXPECT(b.f[0].ap < 8000 && (8000 - b.f[0].ap) % 28 == 0);
        /* Mission damage: the MT's 200 against shell factor 27 is 56 in VS, 28 here. */
        {
            const int32_t ap = b.f[0].ap;
            acr_gen1_battle_step(&b, none, idle);
            const int32_t took = ap - b.f[0].ap;
            EXPECT(took % 28 == 0 || took % 28 == 14);   /* whole shots (and halves carried) */
            EXPECT(acr_gen1_mission_half_damage(&b));
        }
        /* The gate hint: line 159 (the locked gate) brings 119 once, unless the device is gone. */
        until_quiet();
        acr_gen1_mspec_radio(&b, 159, 0);
        acr_gen1_mission_tick(&b);
        EXPECT(said(119));                               /* 159 on screen brings 119 */
        until_quiet();
        acr_gen1_mspec_radio(&b, 159, 0);
        acr_gen1_mission_tick(&b);
        EXPECT(b.mission.run.radio == 159 && !said(119));  /* once only */
        /* Walking into the far section makes its placements; the flag-0x40 one still waits. */
        b.f[0].ac.z = 12000 * 64;
        step(16);
        EXPECT(rec(4)->active && rec(7)->active && !rec(5)->active);
        /* Killing everything doesn't win (only the door does). */
        kill(4); kill(6); kill(7);
        step(30);
        EXPECT(!b.mission.end_ticks && !b.mission.result);
        /* The door of section 290 opening wins: the car is made (cutscenes skipped), COM 153, 100 ticks. */
        b.f[0].ap = b.f[0].ap_max;
        b.f[0].ac.x = ACR_GX(2500) * 64; b.f[0].ac.z = 2500 * 64;
        step(1);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        EXPECT(rec(5)->active && b.mission.run.radio == 153 && b.mission.run.radio_box == 200);
        for (int t = 0; t < 99; ++t) acr_gen1_mission_tick(&b);
        EXPECT(!b.mission.result);
        acr_gen1_mission_tick(&b);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
        /* Fail path: the player's AC destroyed (the battle loses; the spec stops). */
        solo(0, 0);
        add(6, 2, 0, 0, 3000, 800, 200, 1, 0);
        acr_gen1_gimmicks_parse(k_doors, &b.gim);
        acr_gen1_mission_start_spec(&b, 0, &spec, &secs);
        step(40);
        b.f[0].ap = 0;
        const uint32_t at = b.mission.run.tick;
        step(20);
        EXPECT(b.mission.run.tick == at && !b.mission.result);
        EXPECT(acr_gen1_mission_players_down(&b) && acr_gen1_battle_result(&b, 0) == 2);
    }

    /* ---- Assist MTs (mission 12): mt-7000 is a known kind; win and fail on a made-up map ---- */
    {
        EXPECT(load(12));
        EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_MT_7000);
        EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_MT_7000);
        /* Win: the six enemies (4-9) destroyed, the allies (10-12) alive. */
        solo(0, 0);
        for (int r = 4; r <= 9; ++r) add(r, 1, 20000, 0, 20000, 800, 200, 1, 0);
        for (int r = 10; r <= 12; ++r) add(r, 2, -20000, 0, 20000, 800, 200, 0, 0);
        acr_gen1_mission_start_spec(&b, 12, &spec, NULL);
        step(40);
        for (int r = 4; r <= 8; ++r) kill(r);
        step(10);
        EXPECT(!b.mission.end_ticks);
        kill(9);
        step(2);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        for (int t = 0; t < 100; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
        /* Fail: all three allies destroyed (each one's line comes first). */
        solo(0, 0);
        for (int r = 4; r <= 9; ++r) add(r, 1, 20000, 0, 20000, 800, 200, 1, 0);
        for (int r = 10; r <= 12; ++r) add(r, 2, -20000, 0, 20000, 800, 200, 0, 0);
        acr_gen1_mission_start_spec(&b, 12, &spec, NULL);
        step(40);
        kill(10); kill(11);
        step(4);
        EXPECT(!b.mission.end_ticks && b.mission.run.radio >= 102);
        kill(12);
        step(1);
        EXPECT(!b.mission.end_ticks && said(104));
        /* 20 ticks after the last one (0x800AA10C counted down from 20 the same tick): line 59 ... */
        step(18);
        EXPECT(!said(59));
        step(1);
        EXPECT(said(59) && !b.mission.end_ticks);
        /* ... killing the enemies now doesn't win any more ... */
        for (int r = 4; r <= 9; ++r) kill(r);
        step(5);
        EXPECT(!b.mission.end_ticks);
        /* ... and once the radio is quiet, line 158 and failed. */
        for (int t = 0; t < 8 * ACR_GEN1_MSPEC_RADIO_TICKS && !b.mission.end_ticks; ++t) step(1);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && b.mission.run.radio == 158);

        /* Line 101 on the 20th tick after the release (M+0x12 == 20). */
        solo(0, 0);
        for (int r = 4; r <= 9; ++r) add(r, 1, 20000, 0, 20000, 800, 200, 1, 0);
        acr_gen1_mission_start_spec(&b, 12, &spec, NULL);
        while (b.mission.run.control_at < 0) step(1);
        step(19);
        EXPECT(!said(101));
        step(1);
        EXPECT(said(101));

        /* The picker shares targets (0x8007931C): three enemy MTs, the player a little nearer than an
         * ally; without sharing all three would take the player, with it they split 2 / 1. */
        solo(0, 0);
        for (int r = 4; r <= 6; ++r) add(r, 1, 0, 0, 3000, 60000, 1, 1, 0);
        const int ally = add(10, 2, 3300, 0, 3000, 60000, 1, 0, 0);
        acr_gen1_mission_start_spec(&b, 12, &spec, NULL);
        for (int r = 4; r <= 6; ++r) { rec(r)->active = 1; rec(r)->wait = 0; rec(r)->think_off = 1; }
        rec(10)->active = 1; rec(10)->wait = 0; rec(10)->think_off = 1;
        step(60);
        int on_player = 0, on_ally = 0;
        for (int r = 4; r <= 6; ++r) {
            on_player += rec(r)->target == 0;
            on_ally += rec(r)->target == ACR_GEN1_UNIT(ally);
        }
        EXPECT(on_player == 2 && on_ally == 1);
        EXPECT(rec(10)->target >= ACR_GEN1_UNIT(0) && rec(10)->type == 2);   /* the ally goes for an enemy */
    }

    /* ---- Out of area (FDAT 207 0x8005273C): mission 2's three area boxes (class 249) as on the disc.
     * Box 0 x -5632..5120, y -2304..256, z -14592..0; boxes 1 and 2 reach z -11264 / -12032 at most.
     * Inside box 0 and outside both others = out of area: COM 157, failed. Below box 0 (the factory
     * floor, y 2125) never is. ---- */
    {
        static const char k_area[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 0 0 249 0 0 0 0 0 0 234 247 199 20 1 0 0 0 0 0 0 0 0 0\n"
            "point 1 0 249 0 0 0 1392 0 0 227 246 212 18 2 5 1 0 0 0 0 0 0 0\n"
            "point 2 0 249 0 0 0 2608 0 0 221 244 209 14 2 2 2 0 0 0 0 0 0 0\n";
        EXPECT(acr_gen1_sections_parse(k_area, &secs) == 1);
        const int32_t in1[3] = { 0, 0, -5000 }, out[3] = { 0, 0, -13000 }, floor_[3] = { 0, 2125, -13000 };
        EXPECT(load(0));
        solo(0, -5000);
        acr_gen1_mission_start_spec(&b, 0, &spec, &secs);
        EXPECT(acr_gen1_mspec_area_bits(&b, in1) == 7);
        EXPECT(acr_gen1_mspec_area_bits(&b, out) == 1);
        EXPECT(acr_gen1_mspec_area_bits(&b, floor_) == 0);
        b.f[0].ac.x = ACR_GX(0) * 64; b.f[0].ac.y = 2125 * 64; b.f[0].ac.z = -13000 * 64;
        step(60);
        EXPECT(!b.mission.end_ticks);                      /* under box 0: not out of area */
        b.f[0].ac.y = 0;
        step(2);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(157));
    }

    /* ---- Area boxes, chat 4g: 16-bit corners, and the mission's own rule goes first. Made-up numbers in
     * mission 1's shape: box 0's low x is its point + 122 x 256, past 32,767, so it wraps to a far-left
     * corner (the routine stores corners with `sh`, m1 0x800A570C); boxes 1 and 2 end at height 0 / 256,
     * so below 256 is "inside box 0, outside the others" as well as the mission's own sea rule. ---- */
    {
        static const char k_area[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 1 0 249 0 0 0 5000 0 0 122 135 136 93 7 100 0 0 0 0 0 0 0 0\n"
            "point 2 0 249 0 0 0 5000 0 0 244 196 236 12 0 20 1 0 0 0 0 0 0 0\n"
            "point 3 0 249 0 0 0 5000 0 0 224 136 216 32 1 40 2 0 0 0 0 0 0 0\n";
        static const char js[] =
            "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":1,\"name\":\"A\",\"detail\":\"full\","
            "\"events\":[{\"id\":\"fall\",\"when\":{\"player_below_y\":256},\"once\":true,"
            "\"do\":[{\"message\":158},{\"end\":\"failed\",\"code\":\"0x100\"}]}]}";
        char err[64];
        EXPECT(acr_gen1_sections_parse(k_area, &secs) == 1);
        EXPECT(acr_gen1_mspec_parse(js, strlen(js), &spec, err, sizeof err));
        const int32_t on_deck[3] = { 5000, -250, 0 }, far_left[3] = { -20000, -250, 0 }, past[3] = { -29500, -250, 0 };
        solo(5000, 0);
        b.f[0].ac.y = -250 * 64;
        acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
        EXPECT(acr_gen1_mspec_area_bits(&b, on_deck) == 7);
        EXPECT(acr_gen1_mspec_area_bits(&b, far_left) == 1);     /* inside the wrapped box 0 only: out of area */
        EXPECT(acr_gen1_mspec_area_bits(&b, past) == 0);         /* left of the wrapped corner (-29,304) */
        step(60);
        EXPECT(!b.mission.end_ticks);
        b.f[0].ac.y = 300 * 64;                                  /* in the sea: the mission's rule, not "out of area" */
        step(2);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(158) && !said(157));
        solo(5000, 0);
        b.f[0].ac.y = -250 * 64;
        acr_gen1_mission_start_spec(&b, 1, &spec, &secs);
        step(60);
        b.f[0].ac.x = ACR_GX(-20000) * 64;                       /* far from the submarine: out of area */
        step(2);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(157));
    }

    /* ---- Event points: reading them, player_in_box (mission 10's exit), point_gone / remove_point ---- */
    {
        /* Real shape from a MoA map: an exit zone (class 248) whose bytes 0-5 are signed limits x 256:
         * x 4692 -7..+5 (x 256), y 13839 -3..+2, z -182 -2..0. */
        static const char k_pts[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 0 0 248 49220 0 0 4692 13839 -182 249 253 254 5 2 0 0 0 0 0 0 0 0 0\n"
            "point 4 1 55 0 20 40 100 0 100 7 166 118 0 0 0 1 0 0 0 0 0 0 0\n";
        EXPECT(acr_gen1_sections_parse(k_pts, &secs) == 1);
        EXPECT(secs.point[0].used && secs.point[0].cls == 248 && secs.point[0].pos[0] == 4692 && secs.point[0].b[0] == 249);
        EXPECT(secs.point[4].used && secs.point[4].cls == 55 && secs.point[4].b[1] == 166 && !secs.point[1].used);
        EXPECT(load(10));
        solo(0, 0);
        acr_gen1_mission_start_spec(&b, 10, &spec, &secs);
        step(60);
        EXPECT(!b.mission.end_ticks);                      /* far from the box */
        b.f[0].ac.x = ACR_GX(4692 + 1500) * 64;           /* x: inside (-1792 .. +1280)? 1500 is past +1280: outside */
        b.f[0].ac.y = 13839 * 64; b.f[0].ac.z = -183 * 64;    /* z box -694..-182: strictly inside (chat 4r) */
        step(2);
        EXPECT(!b.mission.end_ticks);
        b.f[0].ac.x = ACR_GX(4692 + 1000) * 64;           /* inside */
        step(1);
        EXPECT(!b.mission.end_ticks && b.mission.run.hold > 0);   /* the pad is ignored (hold_controls 50) */
        step(48);
        EXPECT(!b.mission.end_ticks);
        step(1);                                           /* 49 ticks after entering (full spec, chat 4s) */
        EXPECT(!b.mission.end_ticks && said(52) && !said(153));   /* the win film's lines first (test_m10) */
        until_showing(153);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        /* point_gone follows remove_point; a point the map doesn't have is never "gone". */
        static const char js[] =
            "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":9,\"name\":\"P\",\"detail\":\"full\","
            "\"events\":[{\"id\":\"a\",\"when\":{\"ticks_after_control\":5},\"once\":true,\"do\":[{\"remove_point\":4}]},"
            "{\"id\":\"w\",\"when\":{\"point_gone\":4},\"once\":true,\"do\":[{\"end\":\"complete\",\"code\":\"0x80\"}]},"
            "{\"id\":\"n\",\"when\":{\"point_gone\":7},\"once\":true,\"do\":[{\"end\":\"failed\",\"code\":\"0x100\"}]}]}";
        char err[64];
        EXPECT(acr_gen1_mspec_parse(js, strlen(js), &spec, err, sizeof err));
        for (int k = 0; k < spec.notes; ++k) EXPECT(strncmp(spec.note[k], "cond:", 5) && strncmp(spec.note[k], "act:", 4));
        solo(0, 0);
        acr_gen1_mission_start_spec(&b, 9, &spec, &secs);
        step(36 + 3);
        EXPECT(!((b.mission.run.points_gone[0] >> 4) & 1) && !b.mission.end_ticks);
        step(10);
        EXPECT(((b.mission.run.points_gone[0] >> 4) & 1) && b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
    }

    /* ---- Enemy Fortress (mission 5) turrets, and mission 2's drone: kinds and their fire rules ---- */
    {
        EXPECT(load(5));
        EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_TURRET_BURST);
        EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_TURRET_SINGLE);
        solo(0, 0);
        add(4, 1, 0, 0, -3000, 800, 100, 0, 0);      /* burst turret, 3,000 from the player */
        add(5, 2, 0, 0, -3000, 800, 100, 0, 0);      /* single turret, same spot */
        acr_gen1_mission_start_spec(&b, 5, &spec, NULL);
        EXPECT(rec(4)->brain == ACR_GEN1_BRAIN_CANNON && rec(5)->brain == ACR_GEN1_BRAIN_CANNON);
        uint8_t was[ACR_GEN1_MAX_SHOTS] = {0};
        int fired4 = 0, fired5 = 0, first4 = -1, first5 = -1, t4[40] = {0}, nt4 = 0;
        for (int t = 0; t < 400; ++t) {
            step(1);
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                const int fresh = b.shot[k].active && !was[k];
                was[k] = b.shot[k].active;
                if (!fresh) continue;
                if (b.shot[k].owner == ACR_GEN1_UNIT(0)) { ++fired4; if (first4 < 0) first4 = t; if (nt4 < 40) t4[nt4++] = t; }
                if (b.shot[k].owner == ACR_GEN1_UNIT(1)) { ++fired5; if (first5 < 0) first5 = t; }
            }
            b.f[0].ap = b.f[0].ap_max;                 /* the pilot just stands there */
        }
        /* Both faced the pilot and fired; the burst turret fires 5 at a time, 2 ticks apart. */
        EXPECT(fired4 >= 5 && fired5 >= 1);
        EXPECT(nt4 >= 5 && t4[1] - t4[0] == 2 && t4[4] - t4[0] == 8);
        EXPECT(fired4 > fired5 * 2);                   /* a burst turret out-fires the single one */
        (void)first4; (void)first5;
        /* mission 2: mt-short-b is a known kind and plays the drone brain */
        EXPECT(load(2));
        EXPECT(acr_gen1_mspec_kind(&spec, 1, NULL) == ACR_GEN1_KIND_MT_SHORT_B);
        solo(0, 0);
        add(4, 1, 0, 0, 2000, 800, 100, 0, 0);
        acr_gen1_mission_start_spec(&b, 2, &spec, NULL);
        EXPECT(rec(4)->brain == ACR_GEN1_BRAIN_MT_SHORT);
    }

    /* ---- Using a point: pickups (hidden parts, mission 9's container) ---- */
    {
        /* A made-up map: a pickup of the hidden-part kind (class 0x35, radius 50, height 50) at game
         * (1000, 0, 0); one the player can't touch (class flag 0x4000) at (5000, 0, 0); one far below. */
        static const char k_pts[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 4 3 53 0 50 50 1000 0 0 7 165 12 0 0 0 1 0 0 0 0 0 0 0\n"
            "point 5 3 53 16384 50 50 5000 0 0 7 165 12 0 0 0 1 0 0 0 0 0 0 0\n"
            "point 6 3 53 0 50 50 9000 -1000 0 7 165 12 0 0 0 1 0 0 0 0 0 0 0\n"
            "point 7 3 53 0 50 50 12000 -500 0 7 165 12 0 0 0 1 0 0 0 0 0 0 0\n";
        static const char js[] =
            "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":2,\"name\":\"U\",\"detail\":\"full\","
            "\"points\":[{\"point\":4,\"role\":\"pickup\",\"once\":true,\"do\":[{\"message\":165},{\"give_part\":12}]},"
            "{\"point\":5,\"role\":\"pickup\",\"do\":[{\"give_part\":13}]},{\"point\":6,\"role\":\"pickup\",\"do\":[{\"give_part\":14}]},"
            "{\"point\":7,\"role\":\"pickup\",\"once\":false,\"do\":[{\"give_part\":15}]},"
            "{\"points\":[3,13],\"role\":\"marker\"}],"
            "\"events\":[{\"id\":\"e\",\"when\":{\"ticks_after_control\":2000},\"once\":true,\"do\":[{\"end\":\"complete\",\"code\":\"0x80\"}]},"
            "{\"id\":\"u\",\"when\":{\"point_used\":7},\"do\":[{\"set_flag\":\"seven\"}]}]}";
        char err[64];
        acr_gen1_actions press[4];
        memset(press, 0, sizeof press);
        press[0].blade = 1;
        EXPECT(acr_gen1_sections_parse(k_pts, &secs) == 1);
        EXPECT(acr_gen1_mspec_parse(js, strlen(js), &spec, err, sizeof err));
        EXPECT(spec.pickups == 4 && spec.pickup[0].point == 4 && spec.pickup[0].part == 12 && spec.events == 6);
        for (int k = 0; k < spec.notes; ++k) EXPECT(strncmp(spec.note[k], "cond:", 5) && strncmp(spec.note[k], "point:", 6));
#define AT(gx_, gy_, gz_, yaw_) do { b.f[0].ac.x = ACR_GX(gx_) * 64; b.f[0].ac.y = (gy_) * 64; b.f[0].ac.z = (gz_) * 64; \
                                     b.f[0].ac.yaw = (yaw_); b.f[0].ac.vx = b.f[0].ac.vy = b.f[0].ac.vz = 0; } while (0)
#define PRESS() do { acr_gen1_battle_step(&b, none, press); step(1); } while (0)
        solo(1000, -250);                                 /* the spot tested is 250 ahead: right on the point */
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        /* During the start sequence the pad is ignored. */
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 12) && !((b.mission.run.points_gone[0] >> 4) & 1));
        step(40);
        /* Facing away: nothing in reach. */
        AT(1000, 0, -250, 2048);
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 12));
        /* Just out of reach: the spot is 251 from the point (200 + its radius 50 = 250). */
        AT(1000, 0, -501, 0);
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 12));
        /* In reach: its line, the part at once, and the point is gone. */
        AT(1000, 0, -500, 0);
        acr_gen1_battle_step(&b, none, press);
        if (!said(165)) step(1);
        EXPECT(said(165) && saw_out(ACR_MSO_GIVE_PART, 12) && ((b.mission.run.points_gone[0] >> 4) & 1));
        const int given = b.mission.run.out_serial;
        PRESS();                                          /* once only */
        EXPECT(b.mission.run.out_serial == given);
        /* A point that can't be touched (class flag 0x4000) is never used. */
        AT(5000, 0, -250, 0);
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 13));
        /* Height (y is down): the spot tested reaches 575 up from the AC's feet. Point 6 stands 1,000
         * up: out of reach. Point 7, 500 up, is used, a point_used condition sees it, and since it
         * isn't one-shot it can be used again. */
        AT(9000, 0, -250, 0);
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 14) && !b.mission.run.flags);
        AT(12000, 0, -250, 0);
        PRESS();
        EXPECT(saw_out(ACR_MSO_GIVE_PART, 15) && b.mission.run.flags == 1 && !((b.mission.run.points_gone[0] >> 7) & 1));
        const int again = b.mission.run.out_serial;
        PRESS();
        EXPECT(b.mission.run.out_serial == again + 1);
        /* A hidden part you already own isn't there: the platform removes its point as the mission loads. */
        solo(1000, -250);
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        acr_gen1_mspec_remove_point(&b, 4);
        step(40);
        int16_t pos[8][3];
        EXPECT(acr_gen1_mspec_usable_points(&b, pos, 8) == 2 && pos[0][0] == 9000);   /* 5 can't be touched, 4 is gone */
        PRESS();
        EXPECT(!saw_out(ACR_MSO_GIVE_PART, 12));
        /* While the mission is ending the part is still given, without its line. */
        solo(1000, -250);
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        step(40);
        b.mission.end_ticks = 90;
        b.mission.run.radio = 153;
        PRESS();
        EXPECT(saw_out(ACR_MSO_GIVE_PART, 12) && b.mission.run.radio == 153 && ((b.mission.run.points_gone[0] >> 4) & 1));
        /* Using something takes the press: the blade doesn't swing; with nothing in reach it does. */
        solo(1000, -250);
        b.f[0].weapons = 1;
        b.f[0].weapon[0].kind = ACR_GEN1_BLADE;
        b.f[0].weapon[0].attack = 700;
        b.f[0].weapon[0].range = 300;
        b.f[0].ac.energy = 20000;
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        step(40);
        acr_gen1_battle_step(&b, none, press);
        EXPECT(!b.f[0].swing && saw_out(ACR_MSO_GIVE_PART, 12));
        step(2);
        acr_gen1_battle_step(&b, none, press);
        EXPECT(b.f[0].swing);
        /* Mission 9's container: using it shows COM 153 and completes the mission. */
        static const char k_m9[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 1 0 51 0 32 32 0 0 600 5 153 0 0 0 0 1 0 0 0 0 0 0 0\n";
        EXPECT(load(9) && spec.pickups == 1 && spec.pickup[0].point == 1 && !spec.pickup[0].part);
        EXPECT(acr_gen1_sections_parse(k_m9, &secs) == 1);
        solo(0, 0);
        acr_gen1_mission_start_spec(&b, 9, &spec, &secs);
        step(40);
        EXPECT(!b.mission.end_ticks);
        AT(0, 0, 350, 0);
        PRESS();
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL) && said(153));
        /* The hidden parts of missions 2, 8 and 12 are in their specs. */
        EXPECT(load(2) && spec.pickups == 1 && spec.pickup[0].point == 4 && spec.pickup[0].part == 12);
        EXPECT(load(8) && spec.pickups == 1 && spec.pickup[0].point == 6 && spec.pickup[0].part == 212);
        EXPECT(load(12) && spec.pickups == 1 && spec.pickup[0].point == 0 && spec.pickup[0].part == 118);
#undef AT
#undef PRESS
    }

    /* ---- The mission's hook, respawning placements, watcher points, doors used without a blade ---- */
    {
        /* A made-up map: a breakable (section 20, 500 HP) whose event calls the hook with 3; a gate lock
         * (section 21) that unlocks door 30 with line 160; a watcher (point 2, class 0xF4) on section 20
         * and one (point 3) on points 2 and 4. */
        static const char k_gim[] =
            "door 30 30 0 0 0 6000 500 750 6 500 159 3 0 0 0 0 0\n"
            "breakable 20 20 3000 0 0 400 400 500 9 0 3 -400 0 0 0\n"
            "breakable 21 21 -3000 0 0 400 400 500 1 1 30 -400 0 160 0\n";
        static const char k_pts[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 2 1 244 16385 0 0 0 0 0 0 1 20 0 0 0 0 0 0 0 0 0 0 0\n"
            "point 3 1 244 16385 0 0 0 0 0 1 2 2 0 0 0 0 0 0 0 0 0 0 0\n"      /* watches points 2 and 3?: 2 from point 2 */
            "point 4 0 254 49152 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
        static const char js[] =
            "{\"format\":\"acg1-mission-spec/1\",\"game\":\"moa\",\"slot\":2,\"name\":\"H\",\"detail\":\"full\","
            "\"units\":[{\"type\":1,\"kind\":\"prop\",\"role\":\"enemy\"}],"
            "\"events\":[{\"id\":\"stop\",\"when\":{\"hook_event\":3},\"once\":true,\"do\":[{\"respawn_off\":[5]},{\"set_flag\":\"stopped\"},"
            "{\"section_command\":{\"sections\":[30],\"cmd\":1}}]},"
            "{\"id\":\"said\",\"when\":{\"ticks_after\":{\"event\":\"stop\",\"ticks\":10}},\"once\":true,\"do\":[{\"message\":28}]},"
            "{\"id\":\"watch\",\"when\":{\"point_gone\":2},\"once\":true,\"do\":[{\"set_flag\":\"seen\"}]},"
            "{\"id\":\"win\",\"when\":{\"all_destroyed\":true},\"once\":true,\"do\":[{\"end\":\"complete\",\"code\":\"0x80\"}]}]}";
        char err[64];
        EXPECT(acr_gen1_sections_parse(k_pts, &secs) == 1);
        EXPECT(acr_gen1_mspec_parse(js, strlen(js), &spec, err, sizeof err));
        for (int k = 0; k < spec.notes; ++k) EXPECT(strncmp(spec.note[k], "cond:", 5) && strncmp(spec.note[k], "act:", 4));
        solo(0, -4000);
        add(4, 1, 0, 0, 8000, 100, 0, 0, 0);              /* an ordinary placement */
        add(5, 1, 1000, 0, 8000, 100, 0, 0, 0x10);        /* a respawning one (flag 0x10) */
        acr_gen1_gimmicks_parse(k_gim, &b.gim);
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        step(60);
        EXPECT(rec(4)->active && rec(5)->active);
        /* Destroyed, the respawner comes back at its placement with its AP; the other one stays dead. */
        rec(5)->x += 500 * 64;
        kill(4); kill(5);
        step(ACR_GEN1_UNIT_DOWN_TICKS + 20);
        EXPECT(rec(5)->active && !rec(5)->down && rec(5)->ap == 100 && rec(5)->x == ACR_GX(1000) * 64);
        EXPECT(!rec(4)->active && rec(4)->down);
        EXPECT(!b.mission.end_ticks);                      /* "everything destroyed" can't hold while it respawns */
        kill(5);
        step(2);
        EXPECT(!b.mission.end_ticks);                      /* not even while it is down */
        step(ACR_GEN1_UNIT_DOWN_TICKS + 20);
        EXPECT(rec(5)->active);
        /* The breakable's event calls the hook with 3: respawning is switched off, and a later event follows. */
        const int32_t at20[3] = { 3000, -200, 0 };
        EXPECT(!b.mission.run.hooks && !((b.mission.run.points_gone[0] >> 2) & 1));
        acr_gen1_gimmicks_hit(&b.gim, at20, 100, 500);
        step(2);
        EXPECT(b.mission.run.hooks == 8 && (b.mission.run.flags & 1) && !(rec(5)->pflags & 0x10));
        EXPECT(b.gim.door[0].state == 4 || b.gim.door[0].state == 6);   /* section_command 1: unlocked and opening for good */
        step(8);
        EXPECT(b.mission.run.radio != 28);
        step(2);
        EXPECT(b.mission.run.radio == 28);
        /* The watcher on section 20 removed itself, and so did the one watching points 2 and 3?: no,
         * point 3 watches 2 points from 2 (2 and 3, itself): it stays. point_gone 2 was seen. */
        EXPECT(((b.mission.run.points_gone[0] >> 2) & 1) && (b.mission.run.flags & 2));
        EXPECT(!((b.mission.run.points_gone[0] >> 3) & 1));
        /* Now its death is final, and that ends the mission. */
        kill(5);
        step(3);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        step(ACR_GEN1_UNIT_DOWN_TICKS + 20);
        EXPECT(!rec(5)->active);
        /* A gate lock: breaking it unlocks the gate and shows its line; the gate stays shut until it is
         * used, and using it needs no blade (the press is the blade button's). */
        solo(0, 5700);                                     /* in front of door 30 (at z 6,000) */
        acr_gen1_gimmicks_parse(k_gim, &b.gim);
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        step(40);
        acr_gen1_actions press[4];
        memset(press, 0, sizeof press);
        press[0].blade = 1;
        acr_gen1_battle_step(&b, none, press);             /* locked: its line, no move */
        step(1);
        EXPECT(said(159) && b.gim.door[0].state == 0);
        const int32_t at21[3] = { -3000, -200, 0 };
        acr_gen1_gimmicks_hit(&b.gim, at21, 100, 500);
        step(2);
        EXPECT(said(160) && b.gim.door[0].radio == 0 && b.gim.door[0].state == 0);
        acr_gen1_battle_step(&b, none, press);
        EXPECT(b.gim.door[0].state == 1);
        /* A watcher on points: gone once every point it watches is. */
        static const char k_pts2[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 6 1 244 16385 0 0 0 0 0 1 2 7 0 0 0 0 0 0 0 0 0 0 0\n"
            "point 7 0 254 49152 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n"
            "point 8 0 254 49152 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n";
        EXPECT(acr_gen1_sections_parse(k_pts2, &secs) == 1);
        solo(0, 0);
        acr_gen1_mission_start_spec(&b, 2, &spec, &secs);
        step(40);
        acr_gen1_mspec_remove_point(&b, 7);
        step(2);
        EXPECT(!((b.mission.run.points_gone[0] >> 6) & 1));
        acr_gen1_mspec_remove_point(&b, 8);
        step(2);
        EXPECT((b.mission.run.points_gone[0] >> 6) & 1);
    }

    /* ---- Destroy Berserk MTs (mission 2): the whole mission on a made-up map ---- */
    {
        /* Gate 72 (locked, line 159) with its lock (section 70); gate 141 with its lock (69); the
         * production line (section 143: its event calls the hook with 0); the watcher on it (point 3);
         * the hidden part (point 4). Six MTs, four of them respawning (9-12), all unarmed here. */
        static const char k_gim[] =
            "door 72 72 0 0 0 2000 1000 625 12 500 159 4 74 68 0 0 0\n"
            "door 141 141 0 0 0 9000 1000 625 6 625 159 4 74 68 0 0 0\n"
            "breakable 70 70 4000 0 2000 375 300 2000 1 1 72 -300 0 160 0\n"
            "breakable 69 69 4000 0 9000 375 300 2000 1 1 141 -300 0 160 0\n"
            "breakable 143 143 0 0 12000 1000 600 3000 9 0 0 -600 0 0 0\n";
        static const char k_pts[] =
            "section 0 0 -30000 -30000 -30000 30000 30000 30000 0 0 0 0\n"
            "point 3 4 244 16385 0 0 0 0 12000 0 1 143 0 160 15 0 0 0 0 0 0 0 0\n"
            "point 4 3 53 0 50 50 -6000 0 5000 7 165 12 0 0 0 1 0 0 0 0 0 0 0\n";
        const int32_t lock70[3] = { 4000, -150, 2000 }, lock69[3] = { 4000, -150, 9000 }, line[3] = { 0, -300, 12000 };
        acr_gen1_actions press[4];
        memset(press, 0, sizeof press);
        press[0].blade = 1;
#define M2_START() do { \
            EXPECT(load(2) && spec.full); \
            EXPECT(acr_gen1_sections_parse(k_pts, &secs) == 1); \
            solo(0, 0); \
            for (int r = 4; r <= 8; r += 4) add(r, 1, 20000, 0, 20000 + 300 * r, 800, 0, 0, 0); \
            for (int r = 9; r <= 12; ++r) add(r, 1, -20000, 0, 20000 + 300 * r, 800, 0, 0, 0x10); \
            acr_gen1_gimmicks_parse(k_gim, &b.gim); \
            acr_gen1_mission_start_spec(&b, 2, &spec, &secs); \
            step(40); } while (0)
#define AT(gx_, gz_) do { b.f[0].ac.x = ACR_GX(gx_) * 64; b.f[0].ac.y = 0; b.f[0].ac.z = (gz_) * 64; b.f[0].ac.yaw = 0; \
                          b.f[0].ac.vx = b.f[0].ac.vy = b.f[0].ac.vz = 0; } while (0)
        M2_START();
        EXPECT(rec(4)->brain == ACR_GEN1_BRAIN_MT_SHORT && rec(9)->active);
        /* The first gate is locked: its line, then Lana's hint, once. */
        AT(0, 1700);
        acr_gen1_battle_step(&b, none, press);
        EXPECT(said(159) && !said(120));                 /* the line waits for COM 151 */
        until_showing(159);
        step(1);
        EXPECT(said(120) && b.gim.door[0].state == 0);   /* 159 on screen brings the hint */
        until_quiet();
        acr_gen1_battle_step(&b, none, press);
        until_showing(159);
        step(1);
        EXPECT(!said(120));                              /* the hint comes once */
        /* Its lock destroyed: "Gate lock unlocked."; the gate opens when used. */
        acr_gen1_gimmicks_hit(&b.gim, lock70, 100, 2000);
        step(2);
        EXPECT(said(160) && b.gim.door[0].radio == 0 && b.gim.door[0].state == 0);
        acr_gen1_battle_step(&b, none, press);
        EXPECT(b.gim.door[0].state == 1);
        /* The second gate: the other hint (only now that the first lock is gone). */
        AT(0, 8700);                                     /* walking up to a locked gate gives its line too */
        step(2);
        EXPECT(said(121) && b.gim.door[1].state == 0);
        acr_gen1_gimmicks_hit(&b.gim, lock69, 100, 2000);
        step(2);
        EXPECT(b.gim.door[1].radio == 0);
        /* The hidden part. */
        AT(-6000, 4700);
        step(1);
        acr_gen1_battle_step(&b, none, press);
        step(1);
        EXPECT(said(165) && saw_out(ACR_MSO_GIVE_PART, 12));
        /* Every other MT destroyed: no win while the line keeps making its four. */
        kill(4); kill(8); kill(9);
        step(ACR_GEN1_UNIT_DOWN_TICKS + 20);
        EXPECT(rec(9)->active && rec(9)->ap == 800 && !rec(4)->active && !b.mission.end_ticks);
        /* The production line destroyed: 39 ticks later line 28; its watcher is gone. */
        acr_gen1_gimmicks_hit(&b.gim, line, 100, 3000);
        step(2);
        EXPECT(!(rec(9)->pflags & 0x10) && ((b.mission.run.points_gone[0] >> 3) & 1) && !said(28));
        step(37);
        EXPECT(!said(28));
        step(2);
        EXPECT(said(28));
        /* The last four destroyed: 29 ticks, "Battle over", 100 ticks, done. */
        for (int r = 9; r <= 12; ++r) kill(r);
        step(1);
        EXPECT(!b.mission.end_ticks);
        step(27);
        EXPECT(!b.mission.end_ticks && b.mission.run.radio != 153);
        step(3);
        EXPECT(b.mission.end_ticks && b.mission.run.radio == 153 && b.mission.run.radio_box == 200);
        EXPECT(!(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        step(101);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
        for (int r = 9; r <= 12; ++r) EXPECT(!rec(r)->active);   /* they stayed dead */
        /* Fail path: the player's AC destroyed. */
        M2_START();
        b.f[0].ap = 0;
        const uint32_t at = b.mission.run.tick;
        step(20);
        EXPECT(b.mission.run.tick == at && !b.mission.result);
        EXPECT(acr_gen1_mission_players_down(&b) && acr_gen1_battle_result(&b, 0) == 2);
        /* Without breaking the line the mission can't be won, however many are destroyed. */
        M2_START();
        for (int pass = 0; pass < 3; ++pass) {
            for (int r = 4; r <= 12; ++r) kill(r);
            step(ACR_GEN1_UNIT_DOWN_TICKS + 40);
        }
        EXPECT(!b.mission.end_ticks && rec(9)->active && rec(12)->active);
#undef M2_START
#undef AT
    }

    /* ---- Mission 2's drone (mt-short-b): a wall, and no floor under it ---- */
    {
        /* A made-up stage: a floor from x -4000 to 4000, z -4000 to 4000 (y 0), and a wall across it at
         * z 1000 (from y -1000 to 0). Engine axes: with the mirror on, engine x = game x. */
        static const int32_t v[8][3] = {                  /* model units: 4 to a world unit */
            { -16000, 0, -16000 }, { 16000, 0, -16000 }, { -16000, 0, 16000 }, { 16000, 0, 16000 },
            { -16000, -16000, 4000 }, { 16000, -16000, 4000 }, { -16000, 0, 4000 }, { 16000, 0, 4000 },
        };
        static char text[2048];
        int o = snprintf(text, sizeof text, "area -5000 -5000 -5000 5000 1000 5000 0 0 0 0 7\nmodel 7 8 2\n");
        for (int i = 0; i < 8; ++i) o += snprintf(text + o, sizeof text - (size_t)o, "v %d %d %d\n", v[i][0], v[i][1], v[i][2]);
        const int floor_i[4] = { 0, 1, 2, 3 }, wall_i[4] = { 4, 5, 6, 7 };
        gpoly(text + o, sizeof text - (size_t)o, v, floor_i, 0, 4096, 0, 0, 1, 0); o += (int)strlen(text + o);
        gpoly(text + o, sizeof text - (size_t)o, v, wall_i, 0, 0, 4096, -4000L * 4096, 1, 0);
        static acr_gen1_stage st;
        memset(&st, 0, sizeof st);
        EXPECT(acr_gen1_stage_parse_game(text, &st) && st.gmodels == 1);
        {   /* the made-up stage does what it should: a floor under (0, 0, -2000), none under (9000, 0, 0) */
            const int32_t on[3] = { 0, 0, -2000 }, off[3] = { 9000, 0, 0 };
            int32_t fy = 0;
            EXPECT(acr_gen1_stage_floor_probe(&st, on, ACR_GEN1_STAGE_PROBE_HALF, 150, ACR_GEN1_STAGE_AC_MASK, &fy) && fy == 0);
            EXPECT(!acr_gen1_stage_floor_probe(&st, off, ACR_GEN1_STAGE_PROBE_HALF, 150, ACR_GEN1_STAGE_AC_MASK, &fy));
        }
        EXPECT(load(2));
        /* On its floor it lives and moves; the wall stops it (it never gets past z 1,000). */
        solo(0, 3000);                                    /* the pilot beyond the wall */
        b.stage = &st;
        add(4, 1, 0, 0, -2000, 800, 0, 0, 0);
        acr_gen1_mission_start_spec(&b, 2, &spec, NULL);
        int32_t far_z = -2000 * 64;
        for (int t = 0; t < 400; ++t) {
            step(1);
            b.f[0].ac.x = 0; b.f[0].ac.z = 3000 * 64;     /* the pilot stays put */
            if (rec(4)->z > far_z) far_z = rec(4)->z;
        }
        EXPECT(rec(4)->active && !rec(4)->down && rec(4)->ap == 800);
        EXPECT(far_z > -1500 * 64 && far_z < 1000 * 64);  /* it came toward the pilot and met the wall */
        /* With no floor under it, it is removed at once: destroyed for the mission, without an explosion. */
        solo(0, 3000);
        b.stage = &st;
        add(4, 1, 9000, 0, 0, 800, 0, 0, 0);              /* placed beside the floor */
        add(5, 1, 0, 0, -2000, 800, 0, 0, 0);
        acr_gen1_mission_start_spec(&b, 2, &spec, NULL);
        step(40);
        EXPECT(!rec(4)->active && rec(4)->down && rec(4)->quiet && rec(4)->ap == 0);
        EXPECT(rec(5)->active && !rec(5)->down);
        /* Mission 0's drone has no such rule. */
        EXPECT(load(0));
        solo(0, 3000);
        b.stage = &st;
        add(6, 2, 9000, 0, 0, 800, 0, 0, 0);
        acr_gen1_mission_start_spec(&b, 0, &spec, NULL);
        step(40);
        EXPECT(rec(6)->active && !rec(6)->down);
    }

    /* ---- Chat 4b audit: the gun rules as the disc's per-tick routines run them ---- */
    {
        /* Ticks at which unit 0 fired, over n ticks (the pilot is kept alive). */
#define FIRE_TICKS(n_) do { \
            nt = 0; memset(was, 0, sizeof was); \
            for (int t = 0; t < (n_); ++t) { \
                step(1); \
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) { \
                    const int fresh = b.shot[k].active && !was[k]; \
                    was[k] = b.shot[k].active; \
                    if (fresh && b.shot[k].owner == ACR_GEN1_UNIT(0) && nt < 200) { at[nt] = t; energy[nt++] = b.shot[k].wave_energy; } \
                } \
                b.f[0].ap = b.f[0].ap_max; \
            } } while (0)
        uint8_t was[ACR_GEN1_MAX_SHOTS], energy[200];
        int at[200], nt;
        /* turret-burst (m5 type 1): 5 shots 2 ticks apart, the whole cycle 12 ticks (0x800A17D0). */
        EXPECT(load(5));
        solo(0, 0);
        add(4, 1, 0, 0, -3000, 800, 100, 0, 0);
        acr_gen1_mission_start_spec(&b, 5, &spec, NULL);
        FIRE_TICKS(400);
        EXPECT(nt >= 15 && at[5] - at[0] == 12 && at[10] - at[5] == 12 && at[4] - at[0] == 8);
        /* ... and a burst stops while the gun is off its target, and goes on when it is back. */
        solo(0, 0);
        add(4, 1, 0, 0, -3000, 800, 100, 0, 0);
        acr_gen1_mission_start_spec(&b, 5, &spec, NULL);
        nt = 0;
        for (int t = 0; t < 400 && !nt; ++t) {
            step(1);
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) nt += b.shot[k].active && b.shot[k].owner == ACR_GEN1_UNIT(0);
        }
        EXPECT(nt == 1 && rec(4)->burst > 0);            /* its first shot: the burst is running */
        const int left = rec(4)->burst;
        b.f[0].ac.z = 20000 * 64;                        /* out of its sight (10,000) */
        step(40);
        EXPECT(rec(4)->burst == left);                   /* the counter waited */
        /* turret-single (m5 type 2): one shot every 60 ticks (0x800A1C18). */
        solo(0, 0);
        add(4, 2, 0, 0, -3000, 800, 100, 0, 0);
        acr_gen1_mission_start_spec(&b, 5, &spec, NULL);
        FIRE_TICKS(400);
        EXPECT(nt >= 4 && at[1] - at[0] == 60 && at[3] - at[2] == 60);
        /* mt-short (m0): 5 shots 2 apart; its wait (11-18) counts twice as fast on aim, so the next
         * burst starts 8-12 ticks after the last shot (0x800A1AFC + 0x800A1BB0), not 12-19. */
        EXPECT(load(0));
        solo(0, 0);
        add(4, 2, 0, 0, 1500, 800, 200, 0, 0);
        acr_gen1_mission_start_spec(&b, 0, &spec, NULL);
        FIRE_TICKS(300);
        EXPECT(nt >= 10);
        int gaps = 0, least = 1000;                      /* (longer gaps: the gun was off its target for a while) */
        for (int k = 1; k < nt; ++k)
            if (at[k] - at[k - 1] > 2) { ++gaps; if (at[k] - at[k - 1] < least) least = at[k] - at[k - 1]; }
        EXPECT(gaps >= 2 && least >= 8 && least <= 12);
        for (int k = 0; k < nt; ++k) EXPECT(!energy[k]);  /* solid shots (hit flags 0x17) */
        /* mt-short-b (m2): bursts of 10, one shot every 3 ticks (0x800A19B8). */
        EXPECT(load(2));
        solo(0, 0);
        add(4, 1, 0, 0, 1500, 800, 100, 0, 0);
        acr_gen1_mission_start_spec(&b, 2, &spec, NULL);
        FIRE_TICKS(400);
        int threes = 0, closer = 0;                      /* (its gun only covers a quarter turn each side: bursts get cut) */
        for (int k = 1; k < nt; ++k) { threes += at[k] - at[k - 1] == 3; closer += at[k] - at[k - 1] < 3; }
        EXPECT(nt >= 6 && threes >= 3 && !closer);
        /* The light MT (mt-7000): energy shots, since the placement's byte 0x1E (object +0x104) is 0 on
         * the disc's light MTs; solid when it is 2 (m12 0x800A2178). */
        EXPECT(load(12));
        for (int solid = 0; solid < 2; ++solid) {
            solo(0, 0);
            add(4, 1, 0, 0, 3000, 5000, 200, 0, 0);
            rec(4)->brain = ACR_GEN1_BRAIN_MT;
            rec(4)->yaw = 2048;                          /* facing the pilot */
            rec(4)->arg = (uint16_t)(solid ? 2 : 0);
            acr_gen1_mission_start_spec(&b, 12, &spec, NULL);
            EXPECT(rec(4)->kind == ACR_GEN1_KIND_MT_7000 && rec(4)->brain == ACR_GEN1_BRAIN_MT);
            FIRE_TICKS(600);
            EXPECT(nt >= 3);
            for (int k = 0; k < nt; ++k) EXPECT(energy[k] == !solid);
        }
        /* The giant tank's heavy gun (m15 type 3): its wait runs on aim or off (0x800A2200), so after
         * 120 ticks behind it a pilot who steps in front is fired on as soon as the gun has turned. */
        EXPECT(load(15));
        solo(0, 0);
        add(5, 3, 0, -200, 5000, 10000, 3520, 0, 0);
        rec(5)->yaw = 0;                                 /* facing away from the pilot */
        acr_gen1_mission_start_spec(&b, 15, &spec, NULL);
        FIRE_TICKS(160);
        EXPECT(nt == 0 && rec(5)->timer == 0);
        b.f[0].ac.z = 9000 * 64;                         /* now in front of it */
        FIRE_TICKS(60);
        EXPECT(nt == 1);
#undef FIRE_TICKS
    }

    /* ---- Destroy Giant Tank (mission 15) ---- */
    {
        EXPECT(load(15));
        solo(0, -11000);
        /* 4 main guns (type 1), 2 heavy guns (type 3), the missile pod (type 2) */
        static const int k_type[7] = { 1, 3, 3, 2, 1, 1, 1 };
        for (int r = 4; r <= 10; ++r)
            add(r, k_type[r - 4], (r & 1) ? 1200 : -1200, -1200, 3500 + 500 * (r - 4), k_type[r - 4] == 3 ? 10000 : 6000,
                k_type[r - 4] == 1 ? 9830 : k_type[r - 4] == 3 ? 3520 : 1630, 32, 0);
        acr_gen1_mission_start_spec(&b, 15, &spec, NULL);
        EXPECT(rec(4)->brain == ACR_GEN1_BRAIN_CANNON && rec(7)->brain == ACR_GEN1_BRAIN_LAUNCHER);
        step(1);                                         /* the intro (skipped) takes 4-10: all made */
        for (int r = 4; r <= 10; ++r) EXPECT(rec(r)->active);
        EXPECT(b.mission.run.radio == 151);
        step(70);                                        /* COM 151 clears: music 39 */
        EXPECT(saw_out(ACR_MSO_MUSIC, 39));
        for (int r = 4; r <= 9; ++r) kill(r);
        step(20);
        EXPECT(!b.mission.end_ticks);                    /* one left */
        EXPECT(rec(4)->smoke && rec(5)->smoke && !rec(7)->smoke);   /* the guns' wrecks smoke, not the pod */
        kill(10);
        b.f[0].ap = b.f[0].ap_max;
        step(1);
        EXPECT(b.mission.end_ticks && b.mission.run.radio == 153);
        step(100);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
        /* The guns fire at a player in reach (their own rules): the main guns' seeking shots. */
        solo(0, 0);
        add(4, 1, 0, -1200, 5000, 6000, 9830, 32, 0);
        rec(4)->yaw = 2048;                              /* facing the player */
        acr_gen1_mission_start_spec(&b, 15, &spec, NULL);
        int missiles = 0;
        for (int t = 0; t < 200; ++t) {
            step(1);
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) missiles += b.shot[k].active && b.shot[k].missile && b.shot[k].age == 1;
        }
        EXPECT(missiles >= 3);
        EXPECT(b.f[0].ap < b.f[0].ap_max);
        /* Out of the 7,500 wake range: nothing. */
        solo(0, -20000);
        add(4, 1, 0, -1200, 5000, 6000, 9830, 32, 0);
        acr_gen1_mission_start_spec(&b, 15, &spec, NULL);
        step(300);
        EXPECT(b.f[0].ap == b.f[0].ap_max);
    }

    /* ---- mission damage against VS ---- */
    {
        solo(0, 0);
        b.count = 2;
        b.f[1] = b.f[0];
        b.f[1].team = 1;
        b.f[1].ac.z = 3000 * 64;
        acr_gen1_mission_start(&b, -1);                  /* not a mission map: VS */
        EXPECT(!acr_gen1_mission_half_damage(&b));
        acr_gen1_mission_start(&b, 15);
        EXPECT(acr_gen1_mission_half_damage(&b));
    }

    /* The same mission twice: the same fight (netplay). */
    {
        static acr_gen1_battle r1;
        uint32_t sum[2] = { 0, 0 };
        EXPECT(load(0));
        EXPECT(acr_gen1_sections_parse(k_secs, &secs) == 3);
        for (int run = 0; run < 2; ++run) {
            solo(0, 0);
            for (int k = 0; k < 6; ++k) add(6 + k, 2, -2000 + 800 * k, 0, 2500 + 300 * k, 800, 200, 1, 0);
            acr_gen1_gimmicks_parse(k_doors, &b.gim);
            acr_gen1_mission_start_spec(&b, 0, &spec, &secs);
            step(400);
            for (int u = 0; u < b.units; ++u) sum[run] = sum[run] * 31u + (uint32_t)b.unit[u].x + (uint32_t)b.unit[u].z * 7u;
            sum[run] = sum[run] * 31u + (uint32_t)b.f[0].ap;
            if (!run) r1 = b;
        }
        EXPECT(sum[0] == sum[1] && r1.f[0].ap == b.f[0].ap);
        int moved = 0;
        for (int u = 0; u < b.units; ++u) moved += b.unit[u].x != ACR_GX(-2000 + 800 * u) * 64;
        EXPECT(moved > 0);                               /* the drones move */
    }

    /* ---- The radio's 8 boxes (0x80058770 / 0x80058578, chat 4f) ---- */
    {
        static uint16_t ticks[ACR_GEN1_MSPEC_LINES];
        EXPECT(load(0));
        ticks[151] = 65; ticks[10] = 108; ticks[20] = 30;
        spec.line_ticks = ticks;
        solo(0, 0);
        acr_gen1_mission_start_spec(&b, 0, &spec, NULL);
        acr_gen1_mspec_run *r = &b.mission.run;
        step(1);
        EXPECT(r->radio == 151 && r->radio_left == 64);    /* its own length, from the import */
        acr_gen1_mspec_radio(&b, 20, 0);
        acr_gen1_mspec_radio(&b, 20, 0);                   /* the same line while it waits: dropped */
        EXPECT(r->radio == 151 && r->radio_waits == 1);
        for (int k = 30; k < 40; ++k) acr_gen1_mspec_radio(&b, k, 0);
        EXPECT(r->radio_waits == 7 && !said(37));          /* 8 boxes: the rest dropped */
        step(64);
        EXPECT(r->radio == 20 && r->radio_left == 30 && r->radio_waits == 6);   /* the next, the tick after */
        acr_gen1_mspec_radio(&b, 153, 200);                /* a higher rank clears every lower box */
        EXPECT(r->radio == 153 && r->radio_box == 200 && r->radio_waits == 0);
        acr_gen1_mspec_radio(&b, 10, 0);                   /* below the line on screen: dropped */
        EXPECT(!said(10));
        acr_gen1_mspec_radio(&b, 154, 200);                /* the same rank waits */
        EXPECT(r->radio == 153 && said(154));
        spec.line_ticks = NULL;
        until_quiet();
        EXPECT(r->radio < 0 && !r->radio_waits);
    }

    test_m1_pieces();
    test_m1_heli();
    test_m1_real_map_rules();
    test_m14();
    test_m8();
    test_m10();
    test_m18();
    test_m4();
    test_m17();
    test_m9();

    /* ---- Our own missions (acr_gen1_custom.h): a file read, its spec made from a disc layout ---- */
    {
        static acr_gen1_custom c;
        char err[128];
        static const char k_file[] =
            "# a test mission\nid = \"C9\"\nname = \"Test Raid\"\nrequester = \"Someone\"\nmap = 8\n"
            "reward = 1000\ntime = \"0:10\"\nlayout = \"MOA-08\"\nremove = [4, 2]\n"
            "win = \"destroy targets\"\ntargets = [5, 6]\nenemy_damage = 50\npages = [\n  \"One\\ntwo\",\n  \"Three\",\n]\n";
        EXPECT(acr_gen1_custom_parse(k_file, sizeof k_file - 1, &c, err, sizeof err));
        EXPECT(!strcmp(c.id, "C9") && c.map == 8 && c.reward == 1000 && c.time_ticks == 10 * 22);
        EXPECT((c.leave_out.w[0] == ((uint64_t)1 << 4) && !c.leave_out.w[1]));            /* 2 is below the enemies' 4: ignored */
        EXPECT(c.win == ACR_GEN1_CUSTOM_WIN_TARGETS && c.targets == 2 && c.target[1] == 6);
        EXPECT(c.pages == 2 && !strcmp(c.page[0], "One\ntwo"));
        /* Files that can't be flown say why. */
        EXPECT(!acr_gen1_custom_parse("id = \"X\"\nname = \"X\"\nmap = 30\nwin = \"destroy all\"\n", strlen("id = \"X\"\nname = \"X\"\nmap = 30\nwin = \"destroy all\"\n"), &c, err, sizeof err));
        EXPECT(!acr_gen1_custom_parse("id = \"X\"\nname = \"X\"\nmap = 8\n", strlen("id = \"X\"\nname = \"X\"\nmap = 8\n"), &c, err, sizeof err) && strstr(err, "no win"));
        EXPECT(!acr_gen1_custom_parse("id = \"X\"\nname = \"X\"\nmap = 8\nlayout = \"MOA-09\"\nwin = \"destroy all\"\n", strlen("id = \"X\"\nname = \"X\"\nmap = 8\nlayout = \"MOA-09\"\nwin = \"destroy all\"\n"), &c, err, sizeof err));
        /* Its spec: map 8's unit kinds, its own two events, Evil Kiss left out. */
        EXPECT(acr_gen1_custom_parse(k_file, sizeof k_file - 1, &c, err, sizeof err));
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        EXPECT(spec.slot == 8 && spec.full && spec.events == 2 && (spec.leave_out.w[0] == ((uint64_t)1 << 4) && !spec.leave_out.w[1]));
        EXPECT(acr_gen1_mspec_kind(&spec, 2, NULL) == ACR_GEN1_KIND_TURRET_B);
        EXPECT(!strcmp(spec.name, "Test Raid"));
        EXPECT(spec.foe_damage == 50 && spec.foe_impact == 100);   /* toned down; impact left as the disc's */
        /* Won when both targets are down (the clock stopped), not before. */
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        add(6, 2, -20000, 0, 20000, 800, 0, 1, 0);
        add(7, 2, 0, 0, 30000, 800, 0, 1, 0);
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        while (b.mission.run.control_at < 0) step(1);
        step(2);
        EXPECT(b.mission.clock > 0);
        kill(5);
        step(5);
        EXPECT(!b.mission.end_ticks);
        kill(6);
        step(2);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL) && b.mission.clock == 0);
        for (int t = 0; t < 100; ++t) acr_gen1_mission_tick(&b);
        EXPECT(b.mission.result == ACR_GEN1_MISSION_DONE);
        /* Failed when the clock runs out first. */
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        add(6, 2, -20000, 0, 20000, 800, 0, 1, 0);
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        for (int t = 0; t < 400 && !b.mission.end_ticks; ++t) step(1);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL));
        /* "destroy all": every placement made (and not left out) down. */
        static const char k_all[] = "id = \"C8\"\nname = \"All\"\nmap = 8\nwin = \"destroy all\"\n";
        EXPECT(acr_gen1_custom_parse(k_all, sizeof k_all - 1, &c, err, sizeof err) && !c.time_ticks);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && spec.events == 1);
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        add(6, 2, -20000, 0, 20000, 800, 0, 1, 0);
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        step(60);
        kill(5);
        step(5);
        EXPECT(!b.mission.end_ticks);
        kill(6);
        step(2);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        /* The fence holds the player's AC too: started past it, it is put on the edge. */
        solo(0, 30000);
        spec.fence = 9000;
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        step(3);
        EXPECT(b.f[0].ac.z == 9000 * 64 && b.f[0].ac.sz <= 9000 * 64);
        /* ... and an AC fallen 16,000 below the map (map 133's roads, nothing
         * under them) is lost: its AP goes to 0, so the mission fails. */
        EXPECT(b.f[0].ap > 0);
        b.f[0].ac.y = b.f[0].ac.py = b.f[0].ac.sy = 17000 * 64;
        step(1);
        EXPECT(b.f[0].ap == 0);
        spec.fence = 0;
        /* A squad AC (an enemy fighter, team 1) keeps "destroy all" open until it is down. */
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        b.count = 2;
        b.f[1] = b.f[0];
        acr_gen1_ac_spawn(&b.f[1].ac, &def, ACR_GX(-20000) * 64, 20000 * 64, 2048);
        b.f[1].team = 1;
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        step(60);
        kill(5);
        step(5);
        EXPECT(!b.mission.end_ticks);
        b.f[1].ap = 0;
        step(2);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        /* Every built-in mission file reads and makes a spec; C1 is Warehouse Raid. */
        for (int i = 0; i < acr_gen1_custom_count(); ++i) {
            EXPECT(acr_gen1_custom_get(i, &c));
            EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        }
        EXPECT(acr_gen1_custom_find("C1", &c) && c.map == 8 && c.targets == 6 && acr_gen1_pset_has(&c.leave_out, 4));
        /* Listed by number (C2 before C10), C1..C26 (owner, 2026-12-08: maps 4-7, 13, 15 (C26),
         * Project Phantasma's 50, 51, 54, 62, 65 and the open AC1 maps C13-C25), less C8
         * Trench Run (dropped 2026-12-09: its base's shield door never opens), then C27-C33
         * on Armored-CoreR's own maps 170-176 (2026-12-09, docs/maps/KITBASH.md) and C34
         * Squad Rematch (2026-12-10: AC units). Less C17 Gas Plant and C21 Highway Patrol
         * (owner's play-test, 2026-12-10: dropped). C35 Thirty ACs (2026-12-12); C36 Uplink:
         * Murakumo and C37 Raid: Murakumo Refinery (2026-12-13: Uplink Hack team missions).
         * C38 Dune War (2026-12-14: a big battle on AC1's dunes, the battle intro). */
        /* C39-C43 (2026-12-15): AC pairs and squads of three; T1 Training (2026-12-17, c0-training.toml,
         * first by its file number): the new-player training, its targets brought in by "lesson" triggers */
        EXPECT(acr_gen1_custom_count() == 69);   /* + C67-C71 (2026-12-19) */   /* + C44-C51 (2026-12-17), + C52-C54 boss ACs, + C55-C62 on our own maps
                                                  * 177-180, + C63-C66 more boss ACs (2026-12-17) */
        EXPECT(acr_gen1_custom_get(0, &c) && !strcmp(c.id, "T1") && c.training && c.trigs == 4 &&
               c.trig[0].when == ACR_GEN1_TRIG_LESSON && c.trig[0].v[0] == 1 && c.win == ACR_GEN1_CUSTOM_WIN_TARGETS);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && spec.flags == 2 && !strcmp(spec.flag[0], "lesson1"));
        /* C44-C51 (2026-12-17): ambush, race, uplink, 4-on-4, ace, survival, defence and bounty missions */
        EXPECT(acr_gen1_custom_find("C44", &c) && c.map == 176 && c.trigs == 7 && acr_gen1_pset_has(&c.later, 60));
        EXPECT(acr_gen1_custom_find("C45", &c) && c.map == 51 && c.capture_on && c.targets == 4);
        EXPECT(acr_gen1_custom_find("C46", &c) && c.map == 63 && c.uplink_on && acr_gen1_pset_has(&c.defend, 50));
        EXPECT(acr_gen1_custom_find("C47", &c) && c.map == 58 && c.acus == 7 && acr_gen1_pset_has(&c.allies, 52) &&
               !acr_gen1_pset_has(&c.allies, 53));
        EXPECT(acr_gen1_custom_find("C48", &c) && c.map == 12 && acr_gen1_pset_has(&c.later, 58));
        EXPECT(acr_gen1_custom_find("C49", &c) && c.map == 174 && c.trigs == 8 && acr_gen1_pset_has(&c.defend, 50));
        EXPECT(acr_gen1_custom_find("C50", &c) && c.map == 171 && c.waves == 3 && acr_gen1_pset_has(&c.defend, 51));
        EXPECT(acr_gen1_custom_find("C51", &c) && c.map == 59 && c.waves == 4 && c.kill_pay == 2500);
        /* C52-C54 (2026-12-17): boss AC showdowns, each a `boss` line (placement 50) with its own
         * card, paint, lines and phase 3 song; killing the boss wins */
        EXPECT(acr_gen1_custom_find("C52", &c) && c.map == 3 && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_STORM &&
               c.have_boss_card && c.have_card && c.acus == 3 && c.boss_lines == 4 && c.boss_music == 52 &&
               c.trig[0].when == ACR_GEN1_TRIG_BOSS && c.trig[0].v[0] == 2 && acr_gen1_pset_has(&c.later, 51) &&
               c.win == ACR_GEN1_CUSTOM_WIN_TARGETS && c.targets == 1 && c.target[0] == 50);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && spec.flags == 2 && !strcmp(spec.flag[0], "boss2") &&
               !strcmp(spec.flag[1], "boss3"));
        {
            uint8_t parts[ACR_GEN1_SLOT_COUNT];
            acr_gen1_custom_acu_parts(&c, 0, parts);                  /* the boss: boss_card */
            EXPECT(parts[ACR_GEN1_SLOT_LEGS] == 11 && parts[ACR_GEN1_SLOT_HAND] == 1 && parts[ACR_GEN1_SLOT_BACK_R] == 3);
            acr_gen1_custom_acu_parts(&c, 1, parts);                  /* a spotter: squad_card */
            EXPECT(parts[ACR_GEN1_SLOT_LEGS] == 14);
        }
        EXPECT(acr_gen1_custom_find("C53", &c) && c.map == 11 && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_PHANTOM &&
               c.acus == 1 && !c.have_card);
        EXPECT(acr_gen1_custom_find("C54", &c) && c.map == 19 && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_BASTION &&
               c.boss_ap == 200 && c.acus == 3);
        /* C63-C66 (2026-12-17): the second boss set, a pattern each */
        EXPECT(acr_gen1_custom_find("C63", &c) && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_HAWK && c.boss_lines == 4);
        EXPECT(acr_gen1_custom_find("C64", &c) && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_CYCLONE && c.boss_lines == 4);
        EXPECT(acr_gen1_custom_find("C65", &c) && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_WARDEN &&
               c.trig[0].when == ACR_GEN1_TRIG_CALL && c.trig[0].v[0] == 1);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && !strcmp(spec.flag[0], "call1"));
        EXPECT(acr_gen1_custom_find("C66", &c) && c.boss == 1 && c.boss_pattern == ACR_GEN1_BOSS_REVENANT && c.boss_lines == 4);
        /* C67-C71 (2026-12-19): ambush, AC ladder, assault, race, convoy defence */
        EXPECT(acr_gen1_custom_find("C67", &c) && c.map == 177 && acr_gen1_pset_has(&c.later, 59) && c.targets == 2);
        EXPECT(acr_gen1_custom_find("C68", &c) && c.map == 58 && c.acus == 3 && c.waves == 2);
        EXPECT(acr_gen1_custom_find("C69", &c) && c.map == 174 && acr_gen1_pset_has(&c.allies, 50) && c.targets == 3);
        EXPECT(acr_gen1_custom_find("C70", &c) && c.map == 171 && c.capture_on && c.targets == 1);
        EXPECT(acr_gen1_custom_find("C71", &c) && c.map == 178 && c.waves == 3 && acr_gen1_pset_has(&c.defend, 51));
        for (const char *id = "C67"; id; id = !strcmp(id, "C67") ? "C68" : !strcmp(id, "C68") ? "C69" : !strcmp(id, "C69") ? "C70" : !strcmp(id, "C70") ? "C71" : NULL)
            EXPECT(acr_gen1_custom_find(id, &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        EXPECT(acr_gen1_custom_find("C38", &c) && c.map == 136 && c.battle_intro && !c.squad_intro && c.acus == 8 &&
               c.adds == 31 && acr_gen1_pset_has(&c.allies, 59) && !acr_gen1_pset_has(&c.allies, 60) &&
               acr_gen1_pset_has(&c.wave[0], 80));
        EXPECT(acr_gen1_custom_find("C33", &c) && c.map == 176 && c.adds == 11);
        /* 2026-12-17: our own maps 177-180 (Rail Depot, Battery Isles, Twin Command, Frost Crossing), two missions each */
        EXPECT(acr_gen1_custom_find("C55", &c) && c.map == 177 && c.acus == 2 && acr_gen1_pset_has(&c.later, 63));
        EXPECT(acr_gen1_custom_find("C57", &c) && c.map == 178 && c.targets == 7 && c.win == ACR_GEN1_CUSTOM_WIN_TARGETS);
        EXPECT(acr_gen1_custom_find("C60", &c) && c.map == 179 && c.waves == 3 && acr_gen1_pset_has(&c.defend, 51));
        EXPECT(acr_gen1_custom_find("C62", &c) && c.map == 180 && c.kill_pay == 1500 && c.waves == 3);
        for (int i = 1, n = 0; i < acr_gen1_custom_count(); ++i) {   /* (0: T1 Training) */
            char want[16];
            do ++n; while (n == 8 || n == 17 || n == 21);
            snprintf(want, sizeof want, "C%d", n);
            EXPECT(acr_gen1_custom_get(i, &c) && !strcmp(c.id, want));
            /* owner, 2026-12-08: every mission 8:00; 2026-12-14: "drop timer from most missions"
             * (kept where the job is a race: C10's flyers heading for the hangar, C20's wreck, C37's raid) */
            const int timed = n == 10 || n == 20 || n == 37;
            if (n == 45) EXPECT(c.time_ticks == 6 * 60 * 22);   /* C45 Blackbox Run: a race, 6:00 */
            else if (n == 70) EXPECT(c.time_ticks == 150 * 22);   /* C70 Hangar Dash: a race, 2:30 */
            else EXPECT(c.time_ticks == (timed ? 8 * 60 * 22 : 0));
        }
        EXPECT(!acr_gen1_custom_find("C8", &c) && !acr_gen1_custom_find("C17", &c) && !acr_gen1_custom_find("C21", &c));
        /* 2026-12-15: every mission opens with a camera intro, asked for or picked by what it has */
        EXPECT(acr_gen1_custom_find("C39", &c) && acr_gen1_custom_intro(&c) == ACR_GEN1_INTRO_RIVAL);   /* enemy AC units */
        EXPECT(acr_gen1_custom_find("C38", &c) && acr_gen1_custom_intro(&c) == ACR_GEN1_INTRO_BATTLE);  /* asked for */
        EXPECT(acr_gen1_custom_find("C12", &c) && acr_gen1_custom_intro(&c) == ACR_GEN1_INTRO_RECON);   /* even */
        EXPECT(acr_gen1_custom_find("C9", &c) && acr_gen1_custom_intro(&c) == ACR_GEN1_INTRO_INSERT);   /* odd */
        EXPECT(acr_gen1_custom_find("C19", &c) && acr_gen1_custom_intro(&c) == ACR_GEN1_INTRO_BATTLE);  /* allies */
        EXPECT(acr_gen1_custom_find("C2", &c) && acr_gen1_custom_intro(&c) == 0);                       /* its squad intro */
        EXPECT(acr_gen1_custom_find("C4", &c) && acr_gen1_custom_intro(&c) == 0);                       /* dropped in */
        /* 2026-12-09 keys: waves, allies, what you defend, pay per kill, own start, drop. */
        static const char k_waves[] =
            "id = \"C90\"\nname = \"Waves\"\nmap = 8\nwin = \"destroy all\"\nkill_pay = 1500\n"
            "allies = [9]\ndefend = [9]\nwave = [6]\nwave = [7]\nstart_at = [100, -200, 300, 1024]\nintro = \"drop\"\n";
        EXPECT(acr_gen1_custom_parse(k_waves, sizeof k_waves - 1, &c, err, sizeof err));
        EXPECT(c.kill_pay == 1500 && c.waves == 2 && c.drop_intro && c.start_on && c.start_at[2] == 300 && c.start_at[3] == 1024);
        EXPECT(!c.side_b_on);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        EXPECT(spec.ours && acr_gen1_pset_has(&spec.allies, 9) && acr_gen1_pset_has(&spec.later, 6) && acr_gen1_pset_has(&spec.later, 7) && !acr_gen1_pset_has(&spec.later, 5));
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        add(6, 2, -20000, 0, 20000, 800, 0, 1, 0);
        add(7, 2, 0, 0, 30000, 800, 0, 1, 0);
        add(9, 2, 0, 0, 5000, 800, 0, 1, 0);
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        while (b.mission.run.control_at < 0) step(1);
        step(60);
        EXPECT(rec(9)->team == 0 && rec(6)->wait == ACR_GEN1_WAIT_HIDDEN && rec(7)->wait == ACR_GEN1_WAIT_HIDDEN);
        kill(5);
        step(3);
        EXPECT(rec(6)->wait != ACR_GEN1_WAIT_HIDDEN && rec(7)->wait == ACR_GEN1_WAIT_HIDDEN);   /* wave 1 in, wave 2 held */
        kill(6);
        step(3);
        EXPECT(rec(7)->wait != ACR_GEN1_WAIT_HIDDEN && !b.mission.end_ticks);
        kill(7);
        step(2);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));   /* the ally doesn't hold the win back */
        /* ... and losing what you defend fails it. */
        solo(0, 0);
        add(5, 2, 20000, 0, 20000, 800, 0, 1, 0);
        add(9, 2, 0, 0, 5000, 800, 0, 1, 0);
        acr_gen1_mission_start_spec(&b, 8, &spec, NULL);
        while (b.mission.run.control_at < 0) step(1);
        step(5);
        kill(9);
        step(2);
        EXPECT(b.mission.end_ticks && (b.mission.flags & ACR_GEN1_MISSION_FAIL));
        /* Kills: a unit's last hit decides who downed it; only fighters of that side count. */
        rec(5)->down = 1; rec(5)->hit_by = 0;
        EXPECT(acr_gen1_battle_fighter_kills(&b, 0) == 1);
        rec(5)->hit_by = ACR_GEN1_UNIT(1);
        EXPECT(acr_gen1_battle_fighter_kills(&b, 0) == 0);
        /* C3: the crater broken from the start, two gunships at a time; C5: the redesign. */
        EXPECT(acr_gen1_custom_find("C3", &c) && c.break_secs == 7 && c.keep_secs == 1 && c.waves == 2);
        EXPECT(acr_gen1_custom_find("C5", &c) && c.kill_pay == 2000 && c.waves == 3 && acr_gen1_pset_has(&c.defend, 59) &&
               acr_gen1_pset_has(&c.allies, 4) && c.add_from == 16 && c.add_from2 == 5);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && acr_gen1_mspec_kind(&spec, 122, NULL) == ACR_GEN1_KIND_TURRET_SINGLE);
        EXPECT(acr_gen1_custom_find("C4", &c) && c.drop_intro && c.start_on);
        /* Every mission file leaves the layout's late units (reinforcements) to wait
         * for their section: the script that makes them is dropped. */
        EXPECT(acr_gen1_custom_find("C7", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && spec.no_late);
        /* A Project Phantasma map: no layout, every own placement left out, the
         * enemies borrowed (C11: eight of map 0's security MTs on map 62). */
        EXPECT(acr_gen1_custom_find("C11", &c) && c.map == 62 && !strcmp(c.layout, "none") && c.add_from == 0 && c.adds == 8);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && (spec.leave_out.w[0] == ~0ull && spec.leave_out.w[1] == ~0ull) && spec.slot == 62);
        /* 2026-12-10: capture (C20 Crash Site): the win also needs the player near the spot. */
        EXPECT(acr_gen1_custom_find("C20", &c) && !strcmp(c.name, "Crash Site") && c.capture_on && c.capture[2] == 1800);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        {
            static const char k_bad[] = "id = \"C91\"\nname = \"Bad\"\nmap = 8\nwin = \"destroy all\"\ncapture = [0, 0]\n";
            EXPECT(!acr_gen1_custom_parse(k_bad, sizeof k_bad - 1, &c, err, sizeof err) && strstr(err, "capture"));
        }
        /* C26 Tank Breaker (2026-12-08): MOA-15's guns, picking targets at twice the range. */
        EXPECT(acr_gen1_custom_find("C26", &c) && c.map == 15 && c.enemy_reach == 200 && c.enemy_damage == 50);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && spec.foe_reach == 200 && spec.slot == 15);
        EXPECT(acr_gen1_custom_find("C1", &c) && c.enemy_reach == 100);
        /* An AC1 map (C22: map 134's bridges). */
        EXPECT(acr_gen1_custom_find("C22", &c) && c.map == 134 && !strcmp(c.layout, "none"));
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && (spec.leave_out.w[0] == ~0ull && spec.leave_out.w[1] == ~0ull) && spec.slot == 134);
        {
            static const char k_ppl[] = "id = \"C6\"\nname = \"Bad\"\nmap = 62\nlayout = \"MOA-02\"\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_ppl, sizeof k_ppl - 1, &c, err, sizeof err) && strstr(err, "layout"));
            static const char k_ppe[] = "id = \"C6\"\nname = \"Bad\"\nmap = 62\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_ppe, sizeof k_ppe - 1, &c, err, sizeof err) && strstr(err, "enemies"));
            static const char k_map[] = "id = \"C6\"\nname = \"Bad\"\nmap = 30\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_map, sizeof k_map - 1, &c, err, sizeof err) && strstr(err, "map"));
            /* Armored Core's (AC1) maps (stages 101-160, 2026-12-08) take mission files as PP's
             * do; slots without files (116) and the garage test (100) don't. Since the AC1
             * missions (C13-C25) they are mission maps for the fight too (units, spec). */
            EXPECT(acr_gen1_mission_own_map_ok(108) && acr_gen1_mission_own_map_ok(160) && acr_gen1_mission_map_ok(108));
            EXPECT(acr_gen1_mission_has_script(133) && !acr_gen1_mission_map_ok(116));
            EXPECT(!acr_gen1_mission_own_map_ok(116) && !acr_gen1_mission_own_map_ok(100) && !acr_gen1_mission_own_map_ok(150));
        }
        /* C2 Salvage Squad: map 15's tank guns wrecked (left out, drawn dark and
         * smoking), the fence, and a squad of three ACs from the owner's UTUROA
         * card: its build in our slots, each with its own hand and right back
         * weapon, the card's paint, no units of its own. */
        EXPECT(acr_gen1_custom_find("C2", &c) && c.map == 15 && c.win == ACR_GEN1_CUSTOM_WIN_ALL);
        EXPECT((c.wrecked.w[0] == 0x7F0ull && !c.wrecked.w[1]) && c.adds == 0 && c.fence == 14300 && c.squad == 3);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        EXPECT((spec.wrecked.w[0] == 0x7F0ull && !spec.wrecked.w[1]) && (spec.leave_out.w[0] & 0x7F0ull) == 0x7F0ull && spec.fence == 14300);
        {
            static acr_gen1_mission_info mi;
            acr_gen1_custom_info(&c, &mi);
            EXPECT(mi.squad == 3 && !strcmp(mi.squad_ac[0], "M45") && !strcmp(mi.squad_ac[1], "Seven Sisters") && !strcmp(mi.squad_pilot[2], "FETUURA"));
            for (int k = 0; k < 3; ++k) {
                const uint8_t *p = mi.squad_parts[k];
                EXPECT(p[ACR_GEN1_SLOT_CORE] == 0 && p[ACR_GEN1_SLOT_HEAD] == 3 && p[ACR_GEN1_SLOT_ARMS] == 0 &&
                       p[ACR_GEN1_SLOT_LEGS] == 0 && p[ACR_GEN1_SLOT_BACK_L] == 41 && p[ACR_GEN1_SLOT_BLADE] == 255 &&
                       p[ACR_GEN1_SLOT_FCS] == 0 && p[ACR_GEN1_SLOT_GENERATOR] == 1 && p[ACR_GEN1_SLOT_BOOSTER] == 1);
                EXPECT(p[ACR_GEN1_SLOT_HAND] == 2 && p[ACR_GEN1_SLOT_BACK_R] != 255);   /* all WG-MGA1 (owner) */
                for (int j = 0; j < k; ++j)
                    EXPECT(mi.squad_parts[j][ACR_GEN1_SLOT_BACK_R] != p[ACR_GEN1_SLOT_BACK_R]);
            }
            EXPECT(mi.squad_colours[0][2] == 10 && mi.squad_colours[3][0] == 25 && mi.squad_ai[1] == ACR_GEN1_AI_AGGRESSOR);
            EXPECT(mi.squad_ap_pct == 50 && mi.squad_damage_pct == 50);
            EXPECT(mi.squad_intro == 1 && mi.dust == 1 && mi.fog_start == 7000 && mi.fog_end == 28000);
            EXPECT(mi.music == 39);   /* the giant tank mission's song (owner, 2026-12-08) */
        }
        {   /* intro, fog: only the known word, start < end */
            static const char k_intro[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nintro = \"flyby\"\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_intro, sizeof k_intro - 1, &c, err, sizeof err));
            static const char k_fog[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nfog = [9000, 4000]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_fog, sizeof k_fog - 1, &c, err, sizeof err) && strstr(err, "fog"));
            static const char k_mus[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nmusic = 64\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_mus, sizeof k_mus - 1, &c, err, sizeof err) && strstr(err, "music"));
            static const char k_none[] = "id = \"C6\"\nname = \"Quiet\"\nmap = 15\nwin = \"destroy all\"\n";
            EXPECT(acr_gen1_custom_parse(k_none, sizeof k_none - 1, &c, err, sizeof err) && c.music == -1);
        }
        /* A squad line that can't be read is refused. */
        static const char k_bad[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nsquad_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                    "squad = [\"A\", \"B\", 1, 2, 0, 0, 0, 0, \"NOBODY\"]\nwin = \"destroy all\"\n";
        EXPECT(!acr_gen1_custom_parse(k_bad, sizeof k_bad - 1, &c, err, sizeof err));
        static const char k_nocard[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\n"
                                       "squad = [\"A\", \"B\", 1, 2, 0, 0, 0, 0, \"SNIPER\"]\nwin = \"destroy all\"\n";
        EXPECT(!acr_gen1_custom_parse(k_nocard, sizeof k_nocard - 1, &c, err, sizeof err) && strstr(err, "squad_card"));
        /* add / wrecked / fence read from a file. */
        static const char k_add[] =
            "id = \"C7\"\nname = \"Add\"\nmap = 15\nlayout = \"MOA-15\"\nwrecked = [4, 5]\nadd_from = 18\n"
            "add = [4, -2500, 0, -1500, 2048]\nfence = 9000\nwin = \"destroy all\"\n";
        EXPECT(acr_gen1_custom_parse(k_add, sizeof k_add - 1, &c, err, sizeof err));
        EXPECT(c.adds == 1 && c.add[0].record == 4 && c.add[0].x == -2500 && c.add[0].z == -1500 && c.add[0].facing == 2048);
        EXPECT((c.wrecked.w[0] == 0x30ull && !c.wrecked.w[1]) && c.fence == 9000);
        /* AC units (2026-12-10): C34 Squad Rematch is C2's squad as `ac_unit`
         * lines, placements 50-52, one group with three tactics. */
        EXPECT(acr_gen1_custom_find("C34", &c) && c.map == 4 && c.acus == 3 && c.adds == 3 && c.squad == 0);
        EXPECT(c.add[1].src == ACR_GEN1_CUSTOM_ADD_ACU && c.add[1].umap == 1 && c.add[1].x == -2500);
        EXPECT(!strcmp(c.acu[1].ac, "Seven Sisters") && c.acu[1].tactic == ACR_GEN1_ACU_RUSH && c.acu[1].group == 1);
        EXPECT(c.acu[2].tactic == ACR_GEN1_ACU_COVER && c.acu[0].tactic == ACR_GEN1_ACU_BALANCED);
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        {
            uint8_t p[ACR_GEN1_SLOT_COUNT];
            acr_gen1_custom_acu_parts(&c, 2, p);
            EXPECT(p[ACR_GEN1_SLOT_HEAD] == 3 && p[ACR_GEN1_SLOT_BACK_L] == 41 && p[ACR_GEN1_SLOT_HAND] == 2 && p[ACR_GEN1_SLOT_BACK_R] == 4);
        }
        /* Big battles (2026-12-12): C35 had 29 AC units at once; then
         * (2026-12-13) Raider Waves, 16 raiders in waves. Since 2026-12-14
         * (owner: "reduce enemy count to 6, two groups of 3"): 3 allies
         * (50-52, in ally_paint), an attack group (53-55, group 2) and a
         * RESERVE group (56-58, group 3), no waves. Placements past 63 work
         * in every list (they were one 64-bit word before); the synthetic
         * file below still fills 30. */
        EXPECT(acr_gen1_custom_find("C35", &c) && c.acus == 9 && c.adds == 9 && c.have_ally_paint && c.ally_paint[2] == 40);
        EXPECT(c.waves == 0 && c.acu[3].group == 2 && c.acu[5].group == 2 && c.acu[6].group == 3 && c.acu[8].group == 3);
        EXPECT(c.acu[6].tactic == ACR_GEN1_ACU_RESERVE && c.acu[8].tactic == ACR_GEN1_ACU_RESERVE && c.acu[3].tactic == ACR_GEN1_ACU_RUSH);
        /* 2026-12-13: a versus mission's second start (side_b_at), C35 the first. */
        EXPECT(c.side_b_on && c.side_b_at[0] == 0 && c.side_b_at[2] == -8000 && c.side_b_at[3] == 0);
        EXPECT(acr_gen1_pset_has(&c.allies, 52) && !acr_gen1_pset_has(&c.allies, 53));
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && acr_gen1_pset_has(&spec.allies, 50));
        {
            static char big[8192];
            int o = snprintf(big, sizeof big, "id = \"C6\"\nname = \"Big\"\nmap = 15\n"
                             "squad_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\nwin = \"destroy all\"\n");
            for (int i = 0; i < ACR_GEN1_CUSTOM_ACUS; ++i)
                o += snprintf(big + o, sizeof big - (size_t)o, "ac_unit = [\"A%d\", \"P\", 2, 2, %d, 0, 0, 0, \"RUSH\", 2]\n", i, i * 100);
            o += snprintf(big + o, sizeof big - (size_t)o, "allies = [79]\nlater = [70, 4]\nwave = [65, 66]\ndefend = [79]\ntargets = [77]\n");
            EXPECT(acr_gen1_custom_parse(big, (size_t)o, &c, err, sizeof err) && c.acus == ACR_GEN1_CUSTOM_ACUS && c.adds == 30);
            EXPECT(acr_gen1_pset_has(&c.allies, 79) && acr_gen1_pset_has(&c.later, 70) && acr_gen1_pset_has(&c.later, 4));
            EXPECT(acr_gen1_pset_has(&c.wave[0], 66) && c.targets == 1 && c.target[0] == 77);
            EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err) && acr_gen1_pset_has(&spec.later, 65) &&
                   acr_gen1_pset_has(&spec.allies, 79));
            /* one more is refused */
            o += snprintf(big + o, sizeof big - (size_t)o, "ac_unit = [\"X\", \"P\", 2, 2, 0, 0, 0, 0, \"RUSH\", 2]\n");
            EXPECT(!acr_gen1_custom_parse(big, (size_t)o, &c, err, sizeof err));
        }
        {
            static const char k_tac[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nsquad_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                        "ac_unit = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"CHARGE\", 1]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_tac, sizeof k_tac - 1, &c, err, sizeof err) && strstr(err, "tactic"));
            static const char k_nc[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\n"
                                       "ac_unit = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"RUSH\", 1]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_nc, sizeof k_nc - 1, &c, err, sizeof err) && strstr(err, "squad_card"));
        }
        {   /* In the fight: a rusher closes in and fires; its group mate takes the
             * leader's target; a mission start or respawn keeps them AC units. */
            EXPECT(acr_gen1_custom_find("C34", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
            solo(0, -8000);
            for (int k = 0; k < 2; ++k) {
                const int ui = add(50 + k, ACR_GEN1_CUSTOM_UNIT_TYPE, k ? 2500 : 0, 0, 0, 15000, 0, 0, 0);
                acr_gen1_unit *u = &b.unit[ui];
                u->acu = (uint8_t)(1 + k);
                u->a_tactic = k ? ACR_GEN1_ACU_RUSH : ACR_GEN1_ACU_BALANCED;
                u->a_group = 1;
                u->a_hand = ACR_GEN1_OWPN_MG;
                u->a_hand_attack = 40;
                u->a_back = ACR_GEN1_OWPN_MISSILE;
                u->a_back_attack = 400;
                u->a_walk = 34;
                u->a_boost = 75;
                u->yaw = 2048;
                acr_gen1_unit_set_acu(&b, ui);
            }
            acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
            EXPECT(rec(50)->acu == 1 && rec(51)->brain == ACR_GEN1_BRAIN_OURS && rec(51)->a_tactic == ACR_GEN1_ACU_RUSH);
            while (b.mission.run.control_at < 0) step(1);
            const int32_t ap0 = b.f[0].ap;
            step(22 * 20);
            const acr_gen1_unit *r = rec(51);
            const int64_t dx = (r->x - b.f[0].ac.x) / 64, dz = (r->z - b.f[0].ac.z) / 64;
            EXPECT(dx * dx + dz * dz < 2600ll * 2600ll);              /* the rusher came in close (from 8,400) */
            EXPECT(b.f[0].ap < ap0);                                    /* and hit */
            EXPECT(rec(51)->target == rec(50)->target && rec(50)->target == 0);   /* the group's target */
        }
        {   /* `boss` lines (2026-12-17): one only, a known pattern; a boss alone needs no squad_card */
            static const char k_two[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                        "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"STORM\"]\nboss = [\"C\", \"D\", 2, 2, 0, 0, 0, 0, \"STORM\"]\n"
                                        "win = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_two, sizeof k_two - 1, &c, err, sizeof err));
            static const char k_pat[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                        "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"RUSH\"]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_pat, sizeof k_pat - 1, &c, err, sizeof err) && strstr(err, "pattern"));
            static const char k_ok[] = "id = \"C6\"\nname = \"Ok\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                       "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"PHANTOM\"]\nboss_lines = [\"one\", \"two\"]\n"
                                       "trigger = [\"boss\", 3, 0, 0, 0, \"say\", \"Now!\"]\nwin = \"destroy all\"\n";
            EXPECT(acr_gen1_custom_parse(k_ok, sizeof k_ok - 1, &c, err, sizeof err) && c.boss == 1 && c.boss_lines == 2 &&
                   !strcmp(c.boss_line[1], "two") && c.boss_ap == 300 && c.boss_music == -1);
            static const char k_bt[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                       "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"PHANTOM\"]\n"
                                       "trigger = [\"boss\", 4, 0, 0, 0, \"say\", \"No\"]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_bt, sizeof k_bt - 1, &c, err, sizeof err));   /* phases are 2 and 3 */
            static const char k_call[] = "id = \"C6\"\nname = \"Ok\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                         "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"WARDEN\"]\n"
                                         "trigger = [\"call\", 3, 0, 0, 0, \"say\", \"Last call\"]\nwin = \"destroy all\"\n";
            EXPECT(acr_gen1_custom_parse(k_call, sizeof k_call - 1, &c, err, sizeof err) && c.boss_pattern == ACR_GEN1_BOSS_WARDEN &&
                   c.trig[0].when == ACR_GEN1_TRIG_CALL && c.trig[0].v[0] == 3);
            static const char k_call4[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nboss_card = [0, 3, 0, 0, 0, 255, 41, 255, 0, 1, 0, 0, 1]\n"
                                          "boss = [\"A\", \"B\", 2, 2, 0, 0, 0, 0, \"REVENANT\"]\n"
                                          "trigger = [\"call\", 4, 0, 0, 0, \"say\", \"No\"]\nwin = \"destroy all\"\n";
            EXPECT(!acr_gen1_custom_parse(k_call4, sizeof k_call4 - 1, &c, err, sizeof err));   /* calls are 1-3 */
        }
        {   /* A boss in the fight (acr_gen1_battle.c "Boss ACs"): phase 1 until a third of its AP is
             * gone; a salvo shows its tell (the HUD's warning) and fans out several missiles; each
             * phase change breaks off and raises the mission's flag (C52's triggers wait on it). */
            EXPECT(acr_gen1_custom_find("C52", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
            solo(0, -6000);
            const int ui = add(50, ACR_GEN1_CUSTOM_UNIT_TYPE, 0, 0, 0, 30000, 0, 0, 0);
            acr_gen1_unit *u = &b.unit[ui];
            u->acu = 1;
            u->a_boss = 1 + ACR_GEN1_BOSS_STORM;
            u->a_hand = ACR_GEN1_OWPN_GUN;
            u->a_hand_attack = 60;
            u->a_back = ACR_GEN1_OWPN_MISSILE;
            u->a_back_attack = 300;
            u->a_walk = 34;
            u->a_boost = 75;
            u->yaw = 2048;
            acr_gen1_unit_set_acu(&b, ui);
            acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
            u = &b.unit[ui];
            EXPECT(u->a_boss && u->a_phase == 1 && !u->a_move);
            const int me = ACR_GEN1_UNIT(ui);
            int warned = 0, missiles = 0;
            for (int t = 0; t < 22 * 25 && !warned; ++t) {
                step(1);
                warned = acr_gen1_boss_warning(&b.unit[ui]) == ACR_GEN1_BOSS_MOVE_SALVO;
            }
            EXPECT(warned);                                             /* the tell (its first move: 10-12 s in) */
            uint32_t seen[ACR_GEN1_MAX_SHOTS] = { 0 };
            for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) seen[k] = b.shot[k].serial;   /* shots from before the tell */
            for (int t = 0; t < 22 * 2; ++t) {
                step(1);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                    const acr_gen1_shot *sh = &b.shot[k];
                    if (!sh->active || sh->owner != me || seen[k] == sh->serial || !sh->missile) continue;
                    seen[k] = sh->serial;
                    ++missiles;
                }
            }
            EXPECT(missiles >= 4);                                      /* a fan of 4 in phase 1 */
            EXPECT(!acr_gen1_mspec_flag(&b, "boss2"));
            b.unit[ui].ap = 30000 * 6 / 10;                             /* past a third lost */
            step(1);
            EXPECT(b.unit[ui].a_phase == 2 && b.unit[ui].a_move == ACR_GEN1_BOSS_MOVE_BREAK && acr_gen1_mspec_flag(&b, "boss2"));
            EXPECT(!acr_gen1_mspec_flag(&b, "boss3"));
            b.unit[ui].ap = 30000 / 10;                                 /* a big hit: past two thirds */
            step(2);
            EXPECT(b.unit[ui].a_phase == 3 && acr_gen1_mspec_flag(&b, "boss3"));
        }
        {   /* Second boss set (2026-12-17, C63-C66): a HAWK's first move is a SNIPE: a long tell, then
             * one shot at 3x its hand's attack. A WARDEN's first move is a CALL: flag "call1" (the
             * mission's `trigger = ["call", 1, ...]` brings its escorts). */
            for (int pat = ACR_GEN1_BOSS_HAWK; pat <= ACR_GEN1_BOSS_WARDEN; pat += ACR_GEN1_BOSS_WARDEN - ACR_GEN1_BOSS_HAWK) {
                EXPECT(acr_gen1_custom_find("C52", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
                if (pat == ACR_GEN1_BOSS_WARDEN)
                    EXPECT(acr_gen1_custom_find("C65", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
                solo(0, -6000);
                const int ui = add(50, ACR_GEN1_CUSTOM_UNIT_TYPE, 0, 0, 0, 30000, 0, 0, 0);
                acr_gen1_unit *u = &b.unit[ui];
                u->acu = 1;
                u->a_boss = (uint8_t)(1 + pat);
                u->a_hand = ACR_GEN1_OWPN_GUN;
                u->a_hand_attack = 60;
                u->a_back = ACR_GEN1_OWPN_MISSILE;
                u->a_back_attack = 300;
                u->a_walk = 34;
                u->a_boost = 75;
                u->yaw = 2048;
                acr_gen1_unit_set_acu(&b, ui);
                acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
                const int me = ACR_GEN1_UNIT(ui);
                const int want = pat == ACR_GEN1_BOSS_HAWK ? ACR_GEN1_BOSS_MOVE_SNIPE : ACR_GEN1_BOSS_MOVE_CALL;
                int warned = 0;
                for (int t = 0; t < 22 * 25 && !warned; ++t) {
                    step(1);
                    warned = acr_gen1_boss_warning(&b.unit[ui]) == want;
                }
                EXPECT(warned);
                if (pat == ACR_GEN1_BOSS_HAWK) {
                    int heavy = 0;
                    uint32_t seen[ACR_GEN1_MAX_SHOTS] = { 0 };
                    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) seen[k] = b.shot[k].serial;
                    for (int t = 0; t < 22 * 3 && !heavy; ++t) {
                        step(1);
                        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                            const acr_gen1_shot *sh = &b.shot[k];
                            if (!sh->active || sh->owner != me || seen[k] == sh->serial) continue;
                            seen[k] = sh->serial;
                            if (sh->attack == 180) ++heavy;
                        }
                    }
                    EXPECT(heavy == 1);                                 /* one heavy shot */
                } else {
                    EXPECT(!acr_gen1_mspec_flag(&b, "call1"));
                    step(22 * 2);
                    EXPECT(b.unit[ui].a_calls == 1 && acr_gen1_mspec_flag(&b, "call1") && !acr_gen1_mspec_flag(&b, "call2"));
                }
            }
            {   /* a CYCLONE's first move is an ORBIT: it circles you about 2,200 out, firing */
                EXPECT(acr_gen1_custom_find("C52", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
                solo(0, -3000);
                const int ui = add(50, ACR_GEN1_CUSTOM_UNIT_TYPE, 0, 0, 0, 30000, 0, 0, 0);
                acr_gen1_unit *u = &b.unit[ui];
                u->acu = 1;
                u->a_boss = 1 + ACR_GEN1_BOSS_CYCLONE;
                u->a_hand = ACR_GEN1_OWPN_MG;
                u->a_hand_attack = 40;
                u->a_back = ACR_GEN1_OWPN_MISSILE;
                u->a_back_attack = 300;
                u->a_walk = 34;
                u->a_boost = 75;
                u->yaw = 2048;
                acr_gen1_unit_set_acu(&b, ui);
                acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
                int orbit = 0, lo = 1 << 30, hi = 0, turned = 0;
                int32_t x0 = 0, z0 = 0;
                for (int t = 0; t < 22 * 25 && orbit < 66; ++t) {
                    step(1);
                    const acr_gen1_unit *q = &b.unit[ui];
                    if (q->a_move != ACR_GEN1_BOSS_MOVE_ORBIT || q->a_move_t < 12) continue;
                    const int64_t dx = (q->x - b.f[0].ac.x) / 64, dz = (q->z - b.f[0].ac.z) / 64;
                    const int d = (int)sqrt((double)(dx * dx + dz * dz));
                    if (!orbit) { x0 = (int32_t)dx; z0 = (int32_t)dz; }
                    else if ((int64_t)x0 * dx + (int64_t)z0 * dz < 0) turned = 1;   /* round to your other side */
                    if (orbit > 20) { lo = d < lo ? d : lo; hi = d > hi ? d : hi; }
                    ++orbit;
                }
                if (!(orbit >= 50 && lo > 1200 && hi < 3600 && turned)) printf("orbit %d lo %d hi %d turned %d\n", orbit, lo, hi, turned);
                EXPECT(orbit >= 50 && lo > 1200 && hi < 3600 && turned);
            }
            /* the tests below fly C34's spec */
            EXPECT(acr_gen1_custom_find("C34", &c) && acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        }
        {   /* Hit stun as a fighter's (owner, 2026-12-14: "ac bodied acs have a really heavy
             * stun on their weapons"): a machine gun of impact 0 (WG-MGA1) never staggers
             * you; the same gun with impact does. */
            const uint8_t keep_stab = def.stats.stability;
            def.stats.stability = 30;                   /* a light AC: impact 40 is a level 3 hit */
            for (int imp = 0; imp <= 40; imp += 40) {
                solo(0, -8000);
                const int ui = add(50, ACR_GEN1_CUSTOM_UNIT_TYPE, 0, 0, -6000, 15000, 0, 0, 0);
                acr_gen1_unit *u = &b.unit[ui];
                u->acu = 1;
                u->a_tactic = ACR_GEN1_ACU_RUSH;
                u->a_hand = ACR_GEN1_OWPN_MG;
                u->a_hand_attack = 40;
                u->a_hand_impact = (uint8_t)imp;
                u->a_back = ACR_GEN1_OWPN_NONE;
                u->a_walk = 34;
                u->a_boost = 75;
                u->yaw = 2048;
                acr_gen1_unit_set_acu(&b, ui);
                acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
                while (b.mission.run.control_at < 0) step(1);
                const int32_t ap0 = b.f[0].ap;
                int stunned = 0;
                for (int t = 0; t < 22 * 15; ++t) { step(1); stunned |= b.f[0].stagger != 0; }
                EXPECT(b.f[0].ap < ap0);
                EXPECT(imp ? stunned : !stunned);
            }
            def.stats.stability = keep_stab;
        }
        {   /* RESERVE (owner, 2026-12-14: "One group engages while the other 3 sit back
             * and occasionally fire missiles off until the first group is beat"): while
             * the attacker stands, the reserve keeps far off and fires only missiles;
             * once it is down, the reserve comes in and uses its hand gun. */
            solo(0, -8000);
            int ids[2];
            for (int k = 0; k < 2; ++k) {
                ids[k] = add(50 + k, ACR_GEN1_CUSTOM_UNIT_TYPE, k ? 2500 : 0, 0, k ? 3000 : 0, 15000, 0, 0, 0);
                acr_gen1_unit *u = &b.unit[ids[k]];
                u->acu = (uint8_t)(1 + k);
                u->a_tactic = k ? ACR_GEN1_ACU_RESERVE : ACR_GEN1_ACU_RUSH;
                u->a_group = (uint8_t)(2 + k);
                u->a_hand = ACR_GEN1_OWPN_MG;
                u->a_hand_attack = 40;
                u->a_back = ACR_GEN1_OWPN_MISSILE;
                u->a_back_attack = 400;
                u->a_walk = 34;
                u->a_boost = 75;
                u->yaw = 2048;
                acr_gen1_unit_set_acu(&b, ids[k]);
            }
            acr_gen1_mission_start_spec(&b, 4, &spec, NULL);
            while (b.mission.run.control_at < 0) step(1);
            const int res = ACR_GEN1_UNIT(ids[1]);
            int hand = 0, missiles = 0;
            int64_t near2 = -1;
            uint32_t seen[ACR_GEN1_MAX_SHOTS] = { 0 };
            for (int t = 0; t < 22 * 30; ++t) {
                step(1);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                    const acr_gen1_shot *sh = &b.shot[k];
                    if (!sh->active || sh->owner != res || seen[k] == sh->serial) continue;
                    seen[k] = sh->serial;
                    if (sh->missile) ++missiles; else ++hand;
                }
                const acr_gen1_unit *r = &b.unit[ids[1]];
                const int64_t dx = (r->x - b.f[0].ac.x) / 64, dz = (r->z - b.f[0].ac.z) / 64;
                if (t > 22 * 10 && (near2 < 0 || dx * dx + dz * dz < near2)) near2 = dx * dx + dz * dz;
            }
            EXPECT(hand == 0 && missiles >= 2 && missiles <= 8);      /* missile pairs, now and then */
            EXPECT(near2 > 5000ll * 5000ll);                            /* it hung back */
            acr_gen1_unit *a = &b.unit[ids[0]];
            a->ap = 0;                                                  /* the attack group is down */
            a->down = 1;
            near2 = -1;
            for (int t = 0; t < 22 * 30; ++t) {
                step(1);
                for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
                    const acr_gen1_shot *sh = &b.shot[k];
                    if (!sh->active || sh->owner != res || seen[k] == sh->serial) continue;
                    seen[k] = sh->serial;
                    if (!sh->missile) {
                        ++hand;
                        EXPECT(sh->weapon == ACR_GEN1_OWPN_MG);       /* tagged with its kind (the platform's sound) */
                    }
                }
                const acr_gen1_unit *r = &b.unit[ids[1]];
                const int64_t dx = (r->x - b.f[0].ac.x) / 64, dz = (r->z - b.f[0].ac.z) / 64;
                if (near2 < 0 || dx * dx + dz * dz < near2) near2 = dx * dx + dz * dz;
            }
            EXPECT(hand > 0 && near2 < 4600ll * 4600ll);                /* then it fights (BALANCED) */
        }
    }

    /* Uplink Hack team missions (2026-12-13): `uplink` / win "uplink" and
     * `needs`. C36 holds the generator dome; C37's raid needs it cleared. */
    {
        static acr_gen1_custom c;
        char err[160];
        EXPECT(acr_gen1_custom_find("C36", &c) && c.map == 120 && c.uplink_on && c.win == ACR_GEN1_CUSTOM_WIN_UPLINK);
        EXPECT(c.uplink[0] == 6000 && c.uplink[1] == 18500 && c.uplink[2] == 3500 && c.uplink[3] == 240);
        EXPECT(acr_gen1_pset_has(&c.defend, 50) && acr_gen1_pset_has(&c.allies, 50) && c.acus == 3 && c.trigs == 6);
        EXPECT(c.side_b_on && c.side_b_at[0] == 13000 && c.side_b_at[2] == 17500 && c.side_b_at[3] == 3072);   /* VS C36 */
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        EXPECT(spec.uplink_on && spec.uplink_x == 6000 && spec.uplink_z == 18500 && spec.uplink_r == 3500 &&
               spec.uplink_ticks == 240u * ACR_GEN1_CUSTOM_TICKS_PER_S);
        static acr_gen1_mission_info mi;
        acr_gen1_custom_info(&c, &mi);
        EXPECT(mi.uplink && mi.needs == 0);
        EXPECT(acr_gen1_custom_find("C37", &c) && c.needs == 1 && !strcmp(c.need[0], "C36") && c.win == ACR_GEN1_CUSTOM_WIN_TARGETS);
        acr_gen1_custom_info(&c, &mi);
        EXPECT(mi.needs == 1 && !strcmp(mi.need[0], "C36"));
        {   /* locked until C36 is cleared on this record (a failure doesn't open it) */
            static acr_gen1_mission_record r;
            memset(&r, 0, sizeof r);
            const char *first = NULL;
            EXPECT(acr_gen1_mission_locked(&r, &mi, &first) && first && !strcmp(first, "C36"));
            acr_gen1_mission_book(&r, "C36", 0);
            EXPECT(acr_gen1_mission_locked(&r, &mi, NULL));
            acr_gen1_mission_book(&r, "C36", 1);
            EXPECT(!acr_gen1_mission_locked(&r, &mi, &first) && !first);
            static acr_gen1_mission_info free_;
            memset(&free_, 0, sizeof free_);
            EXPECT(!acr_gen1_mission_locked(&r, &free_, NULL) && !acr_gen1_mission_locked(NULL, &free_, NULL));
        }
        /* Bad lines are refused. */
        static const char k_up0[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nwin = \"uplink\"\n";
        EXPECT(!acr_gen1_custom_parse(k_up0, sizeof k_up0 - 1, &c, err, sizeof err) && strstr(err, "uplink"));
        static const char k_up1[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nuplink = [0, 0, 100, 60]\nwin = \"uplink\"\n";
        EXPECT(!acr_gen1_custom_parse(k_up1, sizeof k_up1 - 1, &c, err, sizeof err) && strstr(err, "uplink"));
        static const char k_nd[] = "id = \"C6\"\nname = \"Bad\"\nmap = 15\nneeds = [\"A\", \"B\", \"C\", \"D\", \"E\"]\nwin = \"destroy all\"\n";
        EXPECT(!acr_gen1_custom_parse(k_nd, sizeof k_nd - 1, &c, err, sizeof err) && strstr(err, "needs"));

        /* The hack in the fight (a small file, 20 s of holding): it runs only
         * while the player is in the zone and no enemy is; our ally (the
         * hacker) counts for nobody; 100% wins. */
        static const char k_run[] =
            "id = \"C6\"\nname = \"Run\"\nmap = 15\nlayout = \"none\"\nfence = 14000\n"
            "unit = [\"5:1\", 0, 0, 30000, 0]\n"
            "uplink = [0, 0, 2000, 20]\nwin = \"uplink\"\n";
        EXPECT(acr_gen1_custom_parse(k_run, sizeof k_run - 1, &c, err, sizeof err));
        EXPECT(acr_gen1_custom_builtin_spec(&c, &spec, err, sizeof err));
        solo(0, -8000);                                           /* outside the zone */
        add(50, ACR_GEN1_CUSTOM_UNIT_TYPE, 0, 0, 30000, 900, 0, -1, 0);          /* an enemy far off */
        {
            const int hu = add(51, ACR_GEN1_CUSTOM_UNIT_TYPE, 300, 0, 300, 900, 0, -1, 0);   /* the hacker: ours, in the zone */
            b.unit[hu].team = 0;
        }
        acr_gen1_mission_start_spec(&b, 15, &spec, NULL);
        while (b.mission.run.control_at < 0) step(1);
        step(44);
        EXPECT(b.mission.run.uplink_held == 0 && b.mission.run.uplink_state == ACR_UPLINK_IDLE);
        EXPECT(b.mission.run.uplink_said & (1u << ACR_UPLINK_SAY_START));
        b.f[0].ac.z = 0;                                          /* into the zone */
        step(22 * 6);
        EXPECT(b.mission.run.uplink_state == ACR_UPLINK_HACKING && b.mission.run.uplink_held >= 22u * 5);
        EXPECT(b.mission.run.uplink_said & (1u << ACR_UPLINK_SAY_25));
        const uint32_t held = b.mission.run.uplink_held;
        acr_gen1_unit *foe = rec(50);
        foe->x = ACR_GX(500) * 64; foe->z = 500 * 64;             /* an enemy steps in: stalled */
        foe->brain = ACR_GEN1_BRAIN_NONE;
        step(22);
        EXPECT(b.mission.run.uplink_state == ACR_UPLINK_CONTESTED && b.mission.run.uplink_held <= held + 1);
        EXPECT(b.mission.run.uplink_said & (1u << ACR_UPLINK_SAY_CONTESTED));
        kill(50);                                                 /* cleared: it runs again, to 100% and the win */
        for (int t = 0; t < 22 * 30 && !b.mission.end_ticks; ++t) { b.f[0].ac.z = 0; b.f[0].ap = b.f[0].ap_max; step(1); }
        EXPECT(b.mission.run.uplink_held >= 20u * 22 && b.mission.run.uplink_state == ACR_UPLINK_DONE);
        EXPECT(b.mission.end_ticks && !(b.mission.flags & ACR_GEN1_MISSION_FAIL));
        EXPECT(b.mission.run.uplink_said & (1u << ACR_UPLINK_SAY_DONE));
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 mspec: all passed\n");
    return 0;
}
