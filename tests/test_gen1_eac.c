/* The enemy-AC player (acr_gen1_battle.c "enemy-ac", acr_gen1_eac.h):
 * reading an enemy-acs.toml, then a four-legged AC on an open floor that
 * closes in when far, backs off when near, flies up to its height goal and
 * lands; its weapons (gun, launcher, cannon) firing their player weapons'
 * shots with the record's own hit; being hit; and (piece 5) a biped that
 * walks by its animations, boosts, brakes, jumps and lands, following
 * waypoints on a made-up line of points. Every number here is made up
 * (no game data). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_eac.h"
#include "acr_gen1_mspec.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static const acr_gen1_input none[4];
static const acr_gen1_actions idle[4];
static acr_gen1_battle b;

/* Made up, in the importer's shape: two records, one with a weapon. */
static const char k_toml[] =
    "# a made-up map\n"
    "acs = 2\n"
    "\n[[ac]]\n"
    "type               = 1   # handler\n"
    "team               = 2\n"
    "legs_class         = 2\n"
    "lift               = 60\n"
    "max_climb          = 4000\n"
    "air_accel          = 250\n"
    "air_max            = 2000\n"
    "ground_accel       = 600\n"
    "ground_max         = 3600\n"
    "turn_step          = 500\n"
    "weapons            = 1\n"
    "modes              = 1\n"
    "mode_weights       = [7]\n"
    "mode_0             = [2147483647, 2147483647, 6000, 900]   # enter, stay, near, refreshes\n"
    "mode_0_far         = [10, 0, 0]\n"
    "mode_0_far_keep    = [60, 60, 60]\n"
    "mode_0_near        = [0, 10, 0]\n"
    "mode_0_near_keep   = [60, 60, 60]\n"
    "move_sets          = 3\n"
    "actions            = 3\n"
    "action_codes       = [1, 6, 65]   # walk ahead, walk back, fly ahead\n"
    "move_set_0         = [0, 5, 0, 0]\n"
    "move_set_1         = [0, 0, 5, 0]\n"
    "move_set_2         = [0, 0, 0, 5]\n"
    "\n[[weapon]]\n"
    "type               = 1\n"
    "slot               = 0\n"
    "kind               = 0\n"
    "part               = \"arms\"\n"
    "part_index         = 3\n"
    "aim_box            = [600, 500, 400, 300]\n"
    "fire_chance        = 52\n"
    "weight             = 9\n"
    "keep_seconds       = 3\n"
    "attack             = 1234\n"
    "\n[[ac]]\n"
    "type               = 2\n"
    "legs_class         = 0   # a biped\n"
    "modes              = 1\n";

static acr_gen1_eac recs[4];
static int nrec;

static void test_parse(void) {
    nrec = acr_gen1_eac_parse(k_toml, sizeof k_toml - 1, recs, 4);
    EXPECT(nrec == 2);
    const acr_gen1_eac *e = acr_gen1_eac_find(recs, nrec, 1);
    EXPECT(e && e->legs_class == 2 && e->lift == 60 && e->ground_max == 3600 && e->turn_step == 500);
    EXPECT(e && e->modes == 1 && e->mode_w[0] == 7 && e->mode[0].enter == 2147483647 && e->mode[0].split == 6000);
    EXPECT(e && e->mode[0].most == 900 && e->mode[0].far_w[0] == 10 && e->mode[0].near_w[1] == 10);
    EXPECT(e && e->mode[0].near_keep[2] == 60 && e->move_sets == 3 && e->actions == 3);
    EXPECT(e && e->action[2] == 65 && e->set[1][2] == 5 && e->set[2][3] == 5);
    EXPECT(e && e->weapons == 1 && e->weapon[0].attack == 1234 && e->weapon[0].fire_chance == 52);
    EXPECT(e && !strcmp(e->weapon[0].part, "arms") && e->weapon[0].part_index == 3 && e->weapon[0].aim_box[3] == 300);
    EXPECT(acr_gen1_eac_find(recs, nrec, 2) && !acr_gen1_eac_find(recs, nrec, 3));
    EXPECT(acr_gen1_eac_parse("nothing here", 12, recs + 2, 2) == 0);
}

/* The player alone on an open floor, at game (0, 0, 0). */
static void solo(void) {
    memset(&b, 0, sizeof b);
    b.step_ms = 45;
    b.count = 1;
    acr_gen1_fighter *f = &b.f[0];
    f->def = &def;
    f->intercept_shot = -1;
    f->target = -1;
    acr_gen1_ac_spawn(&f->ac, &def, 0, 0, 0);
    f->ap = f->ap_max = 8000;
    f->shell_factor = 27;
    f->energy_factor = 32;
    f->team = 0;
    b.eac = recs;
    b.eacs = (uint8_t)nrec;
}

static acr_gen1_unit *add_ac(int type, int32_t gz) {
    acr_gen1_unit u;
    memset(&u, 0, sizeof u);
    u.active = 1;
    u.team = 1;
    u.brain = ACR_GEN1_BRAIN_NONE;
    u.z = gz * 64;
    u.yaw = 2048;                                      /* facing away from the player */
    u.ap = u.ap_max = 13000;
    u.half = 112; u.height = 150;
    u.type = (uint8_t)type;
    const int ui = acr_gen1_battle_add_unit(&b, &u);
    acr_gen1_unit_set_kind(&b, ui, 99, ACR_GEN1_KIND_ENEMY_AC);
    return &b.unit[ui];
}

static int flat(const acr_gen1_unit *u) {
    const double dx = (u->x - b.f[0].ac.x) / 64.0, dz = (u->z - b.f[0].ac.z) / 64.0;
    return (int)sqrt(dx * dx + dz * dz);
}
static void step(int n) {
    for (int i = 0; i < n; ++i) { b.f[0].ap = b.f[0].ap_max; acr_gen1_battle_step(&b, none, idle); }
}

/* Far: walks (glides) toward; near (under 3,000): backs off. A move set
 * is kept its whole keep time (60 refreshes = 22 ticks here), so it runs
 * on into the near range before it turns back, as on the disc. */
static void test_close_in_back_off(void) {
    solo();
    acr_gen1_unit *u = add_ac(1, 12000);
    EXPECT(u->brain == ACR_GEN1_BRAIN_EAC && u->eac);
    EXPECT(u->cmd == 1 && u->anim == 2);              /* the set-up's think: far -> walk ahead */
    int top = 0, low = 99999, backed = 0, air = 0;
    for (int t = 0; t < 900; ++t) {
        step(1);
        const int sp = (int)sqrt((double)u->fvx * u->fvx + (double)u->fvz * u->fvz);
        if (sp > top) top = sp;
        if (flat(u) < low) low = flat(u);
        backed |= u->cmd == 6;
        air |= u->eac_air;
        EXPECT(u->y == 0);                            /* glides on the floor */
    }
    EXPECT(top == 3600);                              /* held to its ground top speed */
    EXPECT(low < 3000 && low > 1000);                 /* came near, never on top of the player */
    EXPECT(backed);
    EXPECT(!air);
}

/* Fly ahead: crouch, lift off, hover about 100 above the player's feet,
 * then a walk in the air brings it down (air ahead, goal far below) and it
 * lands, going on as the ground command of the same way. */
static void test_fly_and_land(void) {
    static acr_gen1_eac fly;
    fly = recs[0];
    fly.mode[0].far_w[0] = 0; fly.mode[0].far_w[2] = 10;   /* far: only "fly ahead" */
    fly.mode[0].near_w[1] = 0; fly.mode[0].near_w[2] = 10;
    fly.set[0][1] = 0; fly.set[0][3] = 5;                  /* set 0, kept after the set-up's think: fly */
    solo();
    b.eac = &fly;
    b.eacs = 1;
    acr_gen1_unit *u = add_ac(1, 20000);
    EXPECT(u->anim == 0x16 && u->cmd == 0x40 && !u->eac_air);    /* a jump: the crouch first */
    int up = 0, high = 0, ticks = 0;
    for (; ticks < 600; ++ticks) {
        step(1);
        if (u->eac_air) up = 1;
        if (-u->y / 64 > high) high = -u->y / 64;
    }
    EXPECT(up && u->eac_air);
    EXPECT(high >= 100 && high < 400);                /* climbs to its goal (100 up), overshoots a little */
    EXPECT(flat(u) < 19000);                          /* and flies toward the player */
    /* Now only walking: the next action in the air sends it down. */
    fly.mode[0].far_w[2] = 0; fly.mode[0].far_w[0] = 10;
    fly.mode[0].near_w[2] = 0; fly.mode[0].near_w[1] = 10;
    fly.set[0][3] = 0; fly.set[0][1] = 5;
    int landed = 0;
    for (int t = 0; t < 600 && !landed; ++t) {
        step(1);
        landed = !u->eac_air;
    }
    EXPECT(landed && u->y == 0);
    EXPECT(u->cmd >= 1 && u->cmd <= 8 && u->anim != 0x16);
}

/* ---- piece 3: the weapons ----
 * Three made-up ACs that stand still (their one move set only ever picks
 * "nothing"), each with one weapon, and made-up player weapons for their
 * shots. */
static const char k_armed[] =
    "acs = 3\n"
    "\n[[ac]]\ntype = 3\nlegs_class = 2\nground_accel = 600\nground_max = 3600\nturn_step = 500\n"
    "weapons = 1\nmodes = 1\nmode_weights = [1]\nmode_0 = [2147483647, 2147483647, 100, 9999]\n"
    "mode_0_far = [1]\nmode_0_far_keep = [999]\nmode_0_near = [1]\nmode_0_near_keep = [999]\n"
    "move_sets = 1\nactions = 1\naction_codes = [0]\nmove_set_0 = [10, 0]\n"
    "\n[[ac]]\ntype = 4\nlegs_class = 2\nground_accel = 600\nground_max = 3600\nturn_step = 500\n"
    "weapons = 1\nmodes = 1\nmode_weights = [1]\nmode_0 = [2147483647, 2147483647, 100, 9999]\n"
    "mode_0_far = [1]\nmode_0_far_keep = [999]\nmode_0_near = [1]\nmode_0_near_keep = [999]\n"
    "move_sets = 1\nactions = 1\naction_codes = [0]\nmove_set_0 = [10, 0]\n"
    "\n[[ac]]\ntype = 5\nlegs_class = 2\nground_accel = 600\nground_max = 3600\nturn_step = 500\nrecoil_factor = 40\n"
    "weapons = 1\nmodes = 1\nmode_weights = [1]\nmode_0 = [2147483647, 2147483647, 100, 9999]\n"
    "mode_0_far = [1]\nmode_0_far_keep = [999]\nmode_0_near = [1]\nmode_0_near_keep = [999]\n"
    "move_sets = 1\nactions = 1\naction_codes = [0]\nmove_set_0 = [10, 0]\n"
    /* a gun: always fires when ready, 2 at once from both arms, 12 ticks apart */
    "\n[[weapon]]\ntype = 3\nslot = 0\nkind = 0\nflags = 80\nfire_anim = 255\nweight = 1\nkeep_seconds = 99\n"
    "fire_chance = 256\nburst = 2\nlead = 0\nrange = 7000\naim_box = [500, 500, 500, 500]\n"
    "wait_ticks = 12\nhit_flags = 23\nattack = 900\nimpact = 0\n"
    /* a launcher: 3 locks of 4 ticks, waits for all 3, all at once */
    "\n[[weapon]]\ntype = 4\nslot = 0\nkind = 1\nflags = 48\nfire_anim = 255\nweight = 1\nkeep_seconds = 99\n"
    "fire_chance = 256\nburst = 0\nlead = 0\nrange = 9000\naim_box = [500, 500, 500, 500]\n"
    "max_locks = 3\nticks_per_lock = 4\nwait_ticks = 30\nhit_flags = 23\nattack = 700\nimpact = 0\n"
    /* a cannon: energy, its table's speed, push and wait */
    "\n[[weapon]]\ntype = 5\nslot = 0\nkind = 2\nflags = 0\nfire_anim = 255\nweight = 1\nkeep_seconds = 99\n"
    "fire_chance = 256\nburst = 1\nlead = 0\nrange = 9000\naim_box = [500, 500, 600, 600]\n"
    "wait_ticks = 9\nhit_flags = 39\nattack = 1500\nimpact = 0\n"
    "cannon_speed = 480\ncannon_kick = 256\ncannon_reload = 6\n";

static acr_gen1_eac armed[3];
static acr_gen1_weapon armed_w[3 * ACR_GEN1_EAC_WEAPONS];

static void arm(void) {
    EXPECT(acr_gen1_eac_parse(k_armed, sizeof k_armed - 1, armed, 3) == 3);
    acr_gen1_weapon gun, pod, cannon;
    memset(&gun, 0, sizeof gun);
    gun.kind = ACR_GEN1_GUN; gun.speed = 400; gun.range = 123; gun.attack = 1; gun.ammo = 99;
    memset(&pod, 0, sizeof pod);
    pod.kind = ACR_GEN1_MISSILE; pod.attack = 1; pod.ignition = 1;
    pod.flight.top = 300; pod.flight.thrust = 80; pod.flight.fuel = 60; pod.flight.life = 90;
    pod.flight.turn = 110; pod.flight.cone = 1024;
    memset(&cannon, 0, sizeof cannon);
    cannon.kind = ACR_GEN1_GUN; cannon.speed = 520; cannon.attack = 1; cannon.kick_table = 32;
    memset(armed_w, 0, sizeof armed_w);
    acr_gen1_eac_shot_weapon(&armed[0].weapon[0], &gun, &armed_w[0]);
    acr_gen1_eac_shot_weapon(&armed[1].weapon[0], &pod, &armed_w[3]);
    acr_gen1_eac_shot_weapon(&armed[2].weapon[0], &cannon, &armed_w[6]);
    /* The record's hit on the player part's shot, the gun's range + 400. */
    EXPECT(armed_w[0].attack == 900 && !armed_w[0].energy && armed_w[0].range == 7400 && armed_w[0].speed == 400);
    EXPECT(armed_w[0].ammo == 0);
    EXPECT(armed_w[6].attack == 1500 && armed_w[6].energy && armed_w[6].range == 9000);
    EXPECT(armed[2].recoil == 40 && armed[2].weapon[0].cannon_kick == 256 && armed[2].weapon[0].cannon_reload == 6);
    EXPECT(armed[2].weapon[0].cannon_speed == 480);
}

static void solo_armed(void) {
    solo();
    b.eac = armed;
    b.eacs = 3;
    b.eac_w = armed_w;
}

static int eac_shots(int missiles) {
    int n = 0;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        n += b.shot[k].active && b.shot[k].eac && b.shot[k].missile == missiles;
    return n;
}

/* The gun: 2 shots in one tick, one from each arm, then 12 ticks of wait;
 * they hit the player for the record's attack (not the part's). */
static void test_gun(void) {
    solo_armed();
    acr_gen1_unit *u = add_ac(3, 3000);
    EXPECT(u->brain == ACR_GEN1_BRAIN_EAC);
    int first = -1, second = -1, pair_ok = 0;
    for (int t = 0; t < 60 && second < 0; ++t) {
        const int before = eac_shots(0);
        b.f[0].ap = b.f[0].ap_max;
        acr_gen1_battle_step(&b, none, idle);
        const int fresh = eac_shots(0) - before;
        if (fresh > 0) {
            if (first < 0) {
                first = t;
                EXPECT(fresh == 2);
                /* the two leave from opposite sides */
                int32_t xs[2]; int k2 = 0;
                for (int k = ACR_GEN1_MAX_SHOTS - 1; k >= 0 && k2 < 2; --k)
                    if (b.shot[k].active && b.shot[k].eac) xs[k2++] = b.shot[k].x;
                pair_ok = k2 == 2 && xs[0] != xs[1];
            } else if (t > first + 1) second = t;
        }
    }
    EXPECT(first >= 0 && first < 10);                 /* turns to face, then fires at once */
    EXPECT(pair_ok);
    EXPECT(second - first == 13);                     /* the wait: 12 ticks, then the next tick */
    /* Hits: let them land. Both arms fire along the one aim (taken from
     * the first pair, 0x800A4770), so up close the second arm's shot
     * passes beside the target. */
    const int32_t before = b.f[0].ap;
    for (int t = 0; t < 12; ++t) acr_gen1_battle_step(&b, none, idle);
    const int32_t hit = acr_gen1_hit_ap(900, b.f[0].shell_factor);
    EXPECT(before - b.f[0].ap >= hit && (before - b.f[0].ap) % hit == 0);
}

/* Out of its box (behind it, the AC can't turn: turn step 0): never fires. */
static void test_gun_box(void) {
    static acr_gen1_eac stiff;
    stiff = armed[0];
    stiff.turn_step = 0;
    solo_armed();
    b.eac = &stiff;
    b.eacs = 1;
    acr_gen1_unit *u = add_ac(3, 3000);
    u->yaw = 0;                                        /* faces away from the player (at -z) */
    for (int t = 0; t < 60; ++t) acr_gen1_battle_step(&b, none, idle);
    EXPECT(eac_shots(0) == 0 && b.f[0].ap == b.f[0].ap_max);
    EXPECT(u->eac_aim_yaw == 0);
}

/* The lead: against a player moving sideways the aim is ahead of it. */
static void test_gun_lead(void) {
    static acr_gen1_eac lead;
    int16_t aim[2] = { 0, 0 };
    for (int pass = 0; pass < 2; ++pass) {
        lead = armed[0];
        lead.weapon[0].lead = (uint8_t)(pass ? 4 : 0);
        lead.weapon[0].fire_chance = 0;              /* it only aims */
        solo_armed();
        b.eac = &lead;
        b.eacs = 1;
        acr_gen1_unit *u = add_ac(3, 4000);
        for (int t = 0; t < 30; ++t) {
            b.f[0].ac.vx = 60 * 64;                   /* the player slides sideways */
            acr_gen1_battle_step(&b, none, idle);
        }
        aim[pass] = u->eac_aim_yaw;
    }
    EXPECT(aim[0] != 0 && aim[1] != 0);
    EXPECT((aim[0] > 0) == (aim[1] > 0) && (aim[1] > 0 ? aim[1] > aim[0] : aim[1] < aim[0]));   /* further the way it moves */
}

/* The launcher: a lock every 4 ticks in view, all 3 needed, then 3
 * missiles in one tick that fly the part's flight and hit for 700 each. */
static void test_launcher(void) {
    solo_armed();
    acr_gen1_unit *u = add_ac(4, 3000);
    int launched = -1, max_locks = 0;
    for (int t = 0; t < 60 && launched < 0; ++t) {
        acr_gen1_battle_step(&b, none, idle);
        if (u->eac_locks > max_locks) max_locks = u->eac_locks;
        if (eac_shots(1)) launched = t;
    }
    EXPECT(max_locks == 2);                           /* the third lock and the salvo come on one tick */
    EXPECT(launched > 10 && eac_shots(1) == 3);
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
        if (b.shot[k].active && b.shot[k].eac) EXPECT(b.shot[k].missile && b.shot[k].flight.top == 300 && b.shot[k].target == 0);
    EXPECT(u->eac_wait == 30 && u->eac_locks == 0);
    const int32_t before = b.f[0].ap;
    for (int t = 0; t < 25; ++t) acr_gen1_battle_step(&b, none, idle);   /* before the next salvo (wait 30) */
    const int32_t hit = acr_gen1_hit_ap(700, b.f[0].shell_factor);
    EXPECT(before - b.f[0].ap == 3 * hit);
}

/* The cannon: energy hits, its table's wait between shots (6, counted
 * down on the shot's tick too: 6 ticks apart), and a push back. */
static void test_cannon(void) {
    solo_armed();
    acr_gen1_unit *u = add_ac(5, 4000);
    int shots[3] = { -1, -1, -1 }, n = 0, pushed = 0;
    for (int t = 0; t < 60 && n < 3; ++t) {
        const int before = eac_shots(0);
        acr_gen1_battle_step(&b, none, idle);
        if (eac_shots(0) > before) {
            shots[n++] = t;
            pushed |= u->fvz > 0;                     /* away from the player (it stands at +z) */
        }
        b.f[0].ap = b.f[0].ap_max;
    }
    EXPECT(n == 3 && shots[1] - shots[0] == 6 && shots[2] - shots[1] == 6);
    EXPECT(pushed);
    const int32_t before = b.f[0].ap;
    for (int t = 0; t < 12; ++t) acr_gen1_battle_step(&b, none, idle);
    EXPECT(before > b.f[0].ap && (before - b.f[0].ap) % acr_gen1_hit_ap(1500, b.f[0].energy_factor) == 0);
}

/* The swap waits for the wait: the think wants another weapon, the held
 * one changes only once no wait runs; no player part: it holds its fire. */
static void test_swap_and_unarmed(void) {
    static acr_gen1_eac two;
    static acr_gen1_weapon two_w[3];
    two = armed[0];
    two.weapons = 2;
    two.weapon[1] = armed[1].weapon[0];
    two_w[0] = armed_w[0];
    two_w[1] = armed_w[3];
    solo_armed();
    b.eac = &two;
    b.eacs = 1;
    b.eac_w = two_w;
    acr_gen1_unit *u = add_ac(3, 3000);
    u->eac_weapon = 0; u->eac_held = 0;
    int fired = 0;
    for (int t = 0; t < 40 && !fired; ++t) { acr_gen1_battle_step(&b, none, idle); fired = u->eac_wait > 0; }
    EXPECT(fired);
    u->eac_weapon = 1;                                 /* the think now wants the launcher */
    acr_gen1_battle_step(&b, none, idle);
    EXPECT(u->eac_held == 0 && u->eac_wait > 0);
    for (int t = 0; t < 20; ++t) acr_gen1_battle_step(&b, none, idle);
    EXPECT(u->eac_held == 1 || u->eac_weapon != 1);
    /* No weapons table: nothing fires. */
    solo_armed();
    b.eac_w = NULL;
    add_ac(3, 3000);
    for (int t = 0; t < 40; ++t) acr_gen1_battle_step(&b, none, idle);
    EXPECT(eac_shots(0) == 0 && b.f[0].ap == b.f[0].ap_max);
}

/* ---- piece 4: being hit (enemy-ac.md 12.9) ---- */
static void give_rifle(int impact) {
    acr_gen1_fighter *f = &b.f[0];
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN;
    strcpy(w.name, "RIFLE");
    w.attack = 218; w.ammo = 200; w.range = 8500; w.impact = (uint8_t)impact;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200; w.lock_value = 60;
    w.interval = 5; w.speed = 700; w.shots = 1;
    f->weapons = 1;
    f->weapon[0] = w;
    f->ammo[0] = 200;
}

static void test_hit_level(void) {
    EXPECT(acr_gen1_eac_hit_level(18, 13000) == 0);   /* 18 x 256 / 52,000 */
    EXPECT(acr_gen1_eac_hit_level(18, 19000) == 0);   /* 76,000 kept in 16 bits: 10,464 */
    EXPECT(acr_gen1_eac_hit_level(120, 19000) == 2);  /* 30,720 / 10,464 */
    EXPECT(acr_gen1_eac_hit_level(255, 100) == 5);    /* held to 5 */
    EXPECT(acr_gen1_eac_hit_level(10, 16384) == 5);   /* x 4 = 65,536: 0 in 16 bits */
}

/* On the ground: hit from the front (it faces the player) by a rifle of
 * impact 30, it slides away at 95 a tick (191 >> 1; less 128 64ths once)
 * for its hit animation (16 ticks with no length in the import), then the
 * command waiting starts again. Impact 40 would push 128 a tick: held to
 * the body's half-width (112). */
static void test_hit_ground(void) {
    solo_armed();
    give_rifle(30);
    b.eac_w = NULL;                                     /* it holds its fire */
    acr_gen1_unit *u = add_ac(3, 3000);
    acr_gen1_battle_retarget(&b);
    acr_gen1_actions fire[4] = { { 0 } };
    fire[0].fire = 1;
    int t = 0;
    while (u->ap == u->ap_max && t < 100) { acr_gen1_battle_step(&b, none, fire); ++t; }
    EXPECT(u->ap < u->ap_max);
    EXPECT(u->eac_hit == 0x80 && u->anim == 0x28);       /* from the front */
    EXPECT(u->fvz > 5800 && u->fvz <= 95 * 64 - 128 && abs(u->fvx) < 200 && u->fvy == 0);
    const int32_t z0 = u->z / 64;
    int ticks = 0;
    while (u->eac_hit && ticks < 40) { acr_gen1_battle_step(&b, none, idle); ++ticks; }
    EXPECT(ticks >= 14 && ticks <= 16);
    EXPECT(u->z / 64 - z0 > 1000);                      /* slid on, away from the player */
    EXPECT(u->anim == 0 && u->cmd == 0);                /* stands again */
}

/* In the air (a record that flies): the hit state 0x81 with an air hit
 * animation; landing ends it. */
static void test_hit_air(void) {
    static acr_gen1_eac fly;
    fly = recs[0];
    fly.weapons = 0;
    solo();
    give_rifle(40);
    b.eac = &fly;
    b.eacs = 1;
    acr_gen1_unit *u = add_ac(1, 3000);
    u->eac_air = 1;
    u->cmd = 0x41;
    u->y = -300 * 64;
    acr_gen1_battle_retarget(&b);
    acr_gen1_actions fire[4] = { { 0 } };
    fire[0].fire = 1;
    int t = 0, air_hit = 0;
    while (t < 100 && !air_hit) {
        acr_gen1_battle_step(&b, none, fire);
        ++t;
        air_hit = u->eac_hit == 0x81;
    }
    EXPECT(air_hit && u->eac_air && u->anim >= 0x29 && u->anim <= 0x2C);
    EXPECT(u->eac_stun == 0);                           /* level 0 at AP 13,000 */
    int landed = 0;
    for (t = 0; t < 400 && !landed; ++t) {
        acr_gen1_battle_step(&b, none, idle);
        landed = !u->eac_air;
    }
    EXPECT(landed ? !u->eac_hit : 1);
}

/* Shot at: the move set is picked again at once about 30 % of the time. */
static void test_shot_at(void) {
    solo_armed();
    give_rifle(0);
    b.eac_w = NULL;
    acr_gen1_unit *u = add_ac(3, 3000);
    acr_gen1_battle_retarget(&b);
    acr_gen1_actions fire[4] = { { 0 } };
    fire[0].fire = 1;
    int triggers = 0, repicks = 0;
    for (int t = 0; t < 600; ++t) {
        const uint16_t was = u->eac_set_t;
        const uint16_t ammo = b.f[0].ammo[0];
        acr_gen1_battle_step(&b, none, fire);
        if (b.f[0].ammo[0] != ammo) { ++triggers; repicks += u->eac_set_t != was; }
    }
    EXPECT(triggers > 50);
    EXPECT(repicks * 100 > triggers * 15 && repicks * 100 < triggers * 45);
    EXPECT(u->target == 0);
    EXPECT(!u->eac_hit);                                /* impact 0: no knock-back */
}

/* Not played: no record for its type, or legs class 3 (its state isn't matched). */
static void test_not_played(void) {
    static acr_gen1_eac odd;
    odd = recs[0];
    odd.legs_class = 3;
    solo();
    b.eac = &odd;
    b.eacs = 1;
    acr_gen1_unit *a = add_ac(1, 5000);
    EXPECT(a->brain == ACR_GEN1_BRAIN_NONE && !a->eac);
    acr_gen1_unit *c = add_ac(7, 5000);
    EXPECT(c->brain == ACR_GEN1_BRAIN_NONE && !c->eac);
}

/* ---- piece 5: bipeds and waypoints ----
 * A made-up biped: its one move set walks ahead (action 0), boosts ahead
 * (1) or jumps (2), by the test's choice. Its walk moves by made-up root
 * tracks: start 1 (8 frames, 20 units ahead), loop 2 (16 frames, 80). */
static const char k_biped[] =
    "acs = 1\n"
    "\n[[ac]]\ntype = 8\nlegs_class = 0\nlift = 64\nmax_climb = 3000\nair_accel = 300\nair_max = 2000\n"
    "ground_accel = 640\nground_max = 6400\nturn_step = 512\n"
    "modes = 2\nmode_weights = [1, 0]\n"
    "mode_0 = [2147483647, 2147483647, 0, 9999]\nmode_0_far = [1]\nmode_0_far_keep = [9999]\n"
    "mode_0_near = [1]\nmode_0_near_keep = [9999]\n"
    "mode_1 = [2147483647, 2147483647, 0, 9999]\nmode_1_far = [1]\nmode_1_far_keep = [9999]\n"
    "mode_1_near = [1]\nmode_1_near_keep = [9999]\n"
    "move_sets = 1\nactions = 3\naction_codes = [1, 48, 64]\nmove_set_0 = [0, 5, 0, 0]\n";

static acr_gen1_eac biped;
static const acr_gen1_root_key k_start_keys[] = { { 8, 0, 0, -80 } };
static const acr_gen1_root_key k_loop_keys[] = { { 16, 0, 0, -320 } };
static const acr_gen1_root_track k_start = { 8, 1, k_start_keys, 0, 0 };
static const acr_gen1_root_track k_loop = { 16, 1, k_loop_keys, 0, 0 };
static const acr_gen1_root_track *k_motion[ACR_GEN1_UNIT_ANIMS];

static acr_gen1_unit *add_biped(int32_t gz) {
    k_motion[1] = &k_start;
    k_motion[2] = &k_loop;
    solo();
    b.eac = &biped;
    b.eacs = 1;
    acr_gen1_unit u;
    memset(&u, 0, sizeof u);
    u.active = 1;
    u.team = 1;
    u.z = gz * 64;
    u.yaw = 2048;
    u.ap = u.ap_max = 13000;
    u.half = 112; u.height = 150;
    u.type = 8;
    u.motion = k_motion;
    const int ui = acr_gen1_battle_add_unit(&b, &u);
    acr_gen1_unit_set_kind(&b, ui, 99, ACR_GEN1_KIND_ENEMY_AC);
    return &b.unit[ui];
}

static void pick_action(int a) {
    for (int k = 0; k < 3; ++k) biped.set[0][k + 1] = (uint8_t)(k == a ? 5 : 0);
}

/* Walks by its tracks: the start, then the loop, turning to the player;
 * no glide speed. */
static void test_biped_walk(void) {
    EXPECT(acr_gen1_eac_parse(k_biped, sizeof k_biped - 1, &biped, 1) == 1);
    pick_action(0);
    acr_gen1_unit *u = add_biped(10000);
    EXPECT(u->brain == ACR_GEN1_BRAIN_EAC && u->eac);
    EXPECT(u->cmd == 1 && u->anim == 1);              /* the start */
    step(8);
    EXPECT(u->anim == 2);                             /* then the loop */
    const int at = flat(u);
    step(160);
    EXPECT(u->anim == 2 && u->cmd == 1);
    EXPECT(!u->fvx && !u->fvz && u->y == 0);
    EXPECT(at - flat(u) > 600 && at - flat(u) <= 800);   /* 5 a tick by the loop's track */
}

/* Boosts: pushed up to its top speed; a walk then is the brake, which
 * stands it once slow. */
static void test_biped_boost(void) {
    pick_action(1);
    acr_gen1_unit *u = add_biped(20000);
    EXPECT(u->cmd == 0x30 && u->eac_boost && u->anim == 0x30);
    int top = 0;
    for (int t = 0; t < 40; ++t) {
        step(1);
        const int sp = (int)sqrt((double)u->fvx * u->fvx + (double)u->fvz * u->fvz);
        if (sp > top) top = sp;
    }
    EXPECT(top == 6400);
    pick_action(0);
    int braked = 0, stood = 0;
    for (int t = 0; t < 120 && !stood; ++t) {
        step(1);
        braked |= u->cmd == 0x38;
        stood = braked && !u->eac_boost && u->anim == 0;
    }
    EXPECT(braked && stood && !u->fvx && !u->fvz);
}

/* A jump while boosting goes straight up, keeping its speed (no crouch);
 * coming down fast it lands hard (0x24), then stands. */
static void test_biped_jump_land(void) {
    pick_action(1);
    acr_gen1_unit *u = add_biped(20000);
    step(20);
    EXPECT(u->eac_boost);
    const int16_t vz = u->fvz;
    pick_action(2);
    int crouched = 0;
    for (int t = 0; t < 40 && !u->eac_air; ++t) { step(1); crouched |= u->anim == 0x16; }
    EXPECT(u->eac_air && !crouched && u->cmd == 0x41 && u->anim == 0x1A);
    EXPECT(vz && (u->fvx || u->fvz));                 /* still moving (now held to its air top speed) */
    /* Down from high and fast: a hard landing. */
    pick_action(0);
    biped.set[0][1] = 0;                               /* then nothing at all */
    u->y = -6000 * 64;
    u->fvy = 9000;
    u->cmd = 0x4B;
    int hard = 0;
    for (int t = 0; t < 80 && !hard; ++t) { step(1); hard = u->eac_land == 0x61 && u->anim == 0x24; }
    EXPECT(hard && u->y == 0 && !u->eac_air && !u->fvx && !u->fvz);
    for (int t = 0; t < 40 && u->eac_land; ++t) step(1);
    EXPECT(!u->eac_land && u->anim == 0);
}

/* Waypoints on a made-up map: points 1-3 of group 1 in a line along z,
 * 1 -> 2 -> 3, point 3 the goal (kind 3), each a box 512 wide. Point 2
 * says mode 1. It walks the line instead of toward the player. */
static acr_gen1_sections wp_map;

static void wp_point(int n, int z, int l1, int l2, int mode, int goal) {
    acr_gen1_point *p = &wp_map.point[n];
    p->used = 1;
    p->cls = 0xF8;
    p->pos[0] = 4000; p->pos[1] = 0; p->pos[2] = (int16_t)z;
    p->b[0] = (uint8_t)-1; p->b[1] = (uint8_t)-1; p->b[2] = (uint8_t)-1;
    p->b[3] = 1; p->b[4] = 1; p->b[5] = 1;
    p->b[6] = (uint8_t)l1; p->b[7] = (uint8_t)l2;
    p->b[8] = 1;
    p->b[9] = (uint8_t)mode;
    p->b[10] = (uint8_t)(goal ? 3 : 0);
    p->b[12] = 10;
}

static void test_waypoints(void) {
    memset(&wp_map, 0, sizeof wp_map);
    wp_point(1, 12000, 2, 0, 0, 0);
    wp_point(2, 8000, 3, 0, 1, 0);
    wp_point(3, 4000, 0, 0, 0, 1);
    pick_action(0);
    acr_gen1_unit *u = add_biped(12000);
    u->x = ACR_GX(4000) * 64;
    b.mission.sections = &wp_map;                      /* no map sections: every point counts as seen */
    u->eac_wp_group = 1;                               /* what the handler sets after the set-up */
    step(16);                                          /* its next think */
    EXPECT(u->eac_goal_pt == 3);
    EXPECT(u->eac_wp == 1 || u->eac_wp == 2);          /* inside point 1's box: on to 2 at once */
    int reached2 = 0, mode1 = 0, headed = 0;
    for (int t = 0; t < 2000 && u->eac_wp != -1; ++t) {
        step(1);
        reached2 |= u->eac_wp == 3;                    /* point 2 reached: heading for 3 */
        mode1 |= u->eac_wp == 2 && u->eac_mode == 1;   /* point 2's mode on the way there */
        headed |= u->eac_goal_kind == 6;
    }
    EXPECT(reached2 && mode1 && headed);
    EXPECT(u->eac_wp == -1 && u->z / 64 < 4400);       /* in the goal's box: no waypoint any more */
    b.mission.sections = NULL;
}

int main(void) {
    acr_gen1_world_mirror = 1;
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    test_parse();
    test_close_in_back_off();
    test_fly_and_land();
    test_not_played();
    arm();
    test_gun();
    test_gun_box();
    test_gun_lead();
    test_launcher();
    test_cannon();
    test_swap_and_unarmed();
    test_hit_level();
    test_hit_ground();
    test_hit_air();
    test_shot_at();
    test_biped_walk();
    test_biped_boost();
    test_biped_jump_land();
    test_waypoints();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok\n");
    return 0;
}
