/* The enemy-AC player (acr_gen1_battle.c "enemy-ac", acr_gen1_eac.h):
 * reading an enemy-acs.toml, then a four-legged AC on an open floor that
 * closes in when far, backs off when near, flies up to its height goal and
 * lands. Every number here is made up (no game data). */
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
    "legs_class         = 0   # a biped: not played yet\n"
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

/* Not played: no record for its type, or a biped (its state isn't read). */
static void test_not_played(void) {
    solo();
    acr_gen1_unit *a = add_ac(2, 5000);
    EXPECT(a->brain == ACR_GEN1_BRAIN_NONE && !a->eac);
    acr_gen1_unit *c = add_ac(7, 5000);
    EXPECT(c->brain == ACR_GEN1_BRAIN_NONE && !c->eac);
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
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok\n");
    return 0;
}
