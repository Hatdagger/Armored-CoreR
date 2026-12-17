/* Our own enemy AI (acr_gen1_battle.c "Our enemy AI", 2026-12-09): the unit
 * roster, the mission file's `unit` / `ai` keys, and the brain itself: a
 * walker closes in and shoots, a turret turns and fires, a flyer holds its
 * height, a prop stays a prop; the unit tactics (2026-12-17) fall back and
 * call for help. */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_custom.h"
#include "acr_gen1_roster.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static const acr_gen1_input none[2];
static const acr_gen1_actions idle[2];

static void setup(acr_gen1_battle *b) {
    memset(b, 0, sizeof *b);
    b->step_ms = 45;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        f->def = &def;
        f->intercept_shot = -1;
        f->target = -1;
        acr_gen1_ac_spawn(&f->ac, &def, 0, i ? -40000 * 64 : 0, 0);
        f->ap = f->ap_max = 8384;
        f->shell_factor = 27;
        f->energy_factor = 32;
    }
}

static int add(acr_gen1_battle *b, int map, int type, int32_t x, int32_t z) {
    acr_gen1_unit u;
    memset(&u, 0, sizeof u);
    u.active = 1;
    u.team = 1;
    u.x = x * 64; u.z = z * 64;
    u.ap = u.ap_max = 3000;
    u.half = 120; u.height = 180;
    u.attack = 150;
    u.target = -1;
    u.record = 10;
    u.type = ACR_GEN1_CUSTOM_UNIT_TYPE;
    u.src_map = (uint8_t)map; u.src_type = (uint8_t)type;
    const int ui = acr_gen1_battle_add_unit(b, &u);
    EXPECT(ui >= 0);
    return ui;
}

int main(void) {
    acr_gen1_world_mirror = 0;
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);

    /* The roster: every disc, ids parse, props are not ours to play. */
    const acr_gen1_roster_row *r = acr_gen1_roster_find(6, 2);
    EXPECT(r && r->cls == ACR_GEN1_OURS_WALKER && r->weapon != ACR_GEN1_OWPN_NONE);
    EXPECT(acr_gen1_roster_find(0, 1) && acr_gen1_roster_find(0, 1)->cls == ACR_GEN1_OURS_NONE);
    EXPECT(acr_gen1_roster_map_known(0) && acr_gen1_roster_map_known(50) && acr_gen1_roster_map_known(102));
    EXPECT(!acr_gen1_roster_find(6, 63));
    int m = 0, t = 0;
    EXPECT(acr_gen1_roster_parse_id("50:3", &m, &t) && m == 50 && t == 3);
    EXPECT(!acr_gen1_roster_parse_id("50", &m, &t));
    EXPECT(!acr_gen1_roster_parse_id("50:0", &m, &t));
    EXPECT(!acr_gen1_roster_parse_id("x:3", &m, &t));
    {   /* every PP and AC1 map the roster knows has at least one armed unit */
        int pp = 0, ac1 = 0;
        for (int i = 0; i < acr_gen1_roster_count; ++i) {
            const acr_gen1_roster_row *q = &acr_gen1_roster_rows[i];
            if (q->cls == ACR_GEN1_OURS_NONE || q->weapon == ACR_GEN1_OWPN_NONE) continue;
            pp += q->map >= 50 && q->map < 100;
            ac1 += q->map > 100;
        }
        EXPECT(pp > 0 && ac1 > 0);
    }

    /* The mission file: `unit` lines and `ai`. */
    {
        static acr_gen1_custom c;
        char err[160];
        const char *ok =
            "id = \"T1\"\nname = \"Test\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
            "unit = [\"50:3\", 100, 0, 2000, 0, 900]\nunit = [\"6:2\", -100, 0, 2500, 2048]\n";
        const int parsed = acr_gen1_custom_parse(ok, strlen(ok), &c, err, sizeof err);
        if (!parsed) printf("parse: %s\n", err);
        EXPECT(parsed);
        EXPECT(c.adds == 2 && c.add[0].src == 2 && c.add[0].umap == 50 && c.add[0].utype == 3 && c.add[0].ap == 900);
        EXPECT(c.add[1].umap == 6 && c.add[1].utype == 2 && c.add[1].z == 2500);
        EXPECT(!c.disc_ai);
        const char *disc = "id = \"T2\"\nname = \"Test\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nai = \"disc\"\n";
        EXPECT(acr_gen1_custom_parse(disc, strlen(disc), &c, err, sizeof err) && c.disc_ai);
        const char *bad = "id = \"T3\"\nname = \"Test\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nunit = [\"6:63\", 0, 0, 0, 0]\n";
        EXPECT(!acr_gen1_custom_parse(bad, strlen(bad), &c, err, sizeof err));
        const char *bad_ai = "id = \"T4\"\nname = \"Test\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nai = \"smart\"\n";
        EXPECT(!acr_gen1_custom_parse(bad_ai, strlen(bad_ai), &c, err, sizeof err));
        const char *classic = "id = \"T5\"\nname = \"Test\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nai = \"classic\"\n";
        EXPECT(acr_gen1_custom_parse(classic, strlen(classic), &c, err, sizeof err) && c.classic_ai && !c.disc_ai);
    }

    static acr_gen1_battle b;

    /* A walker far out closes in and opens fire. */
    setup(&b);
    int w = add(&b, 6, 2, 0, 12000);
    EXPECT(acr_gen1_unit_set_ours(&b, w));
    EXPECT(b.unit[w].brain == ACR_GEN1_BRAIN_OURS);
    for (int i = 0; i < 400; ++i) acr_gen1_battle_step(&b, none, idle);
    EXPECT(b.unit[w].z / 64 < 9000);
    EXPECT(b.f[0].ap < 8384);

    /* A turret: turns to face the player and fires, never moves. */
    setup(&b);
    int tu = add(&b, 5, 1, 3000, 3000);
    EXPECT(acr_gen1_unit_set_ours(&b, tu));
    const int32_t tx = b.unit[tu].x, tz = b.unit[tu].z;
    for (int i = 0; i < 300; ++i) acr_gen1_battle_step(&b, none, idle);
    EXPECT(b.unit[tu].x == tx && b.unit[tu].z == tz);
    EXPECT(b.f[0].ap < 8384);

    /* A flyer climbs to its band (y down: negative is up) and stays there. */
    setup(&b);
    int fl = add(&b, 1, 1, -2000, 5000);
    EXPECT(acr_gen1_unit_set_ours(&b, fl));
    for (int i = 0; i < 600; ++i) acr_gen1_battle_step(&b, none, idle);
    EXPECT(b.unit[fl].y / 64 <= -1000 && b.unit[fl].y / 64 >= -3000);

    /* A prop (no weapon) is not ours to play. */
    setup(&b);
    int pr = add(&b, 0, 1, 0, 3000);
    EXPECT(!acr_gen1_unit_set_ours(&b, pr));
    EXPECT(b.unit[pr].brain != ACR_GEN1_BRAIN_OURS);

    /* Unit tactics (2026-12-17): only with a mission file's spec (ours_ai). */
    static acr_gen1_mspec spec;
    memset(&spec, 0, sizeof spec);
    spec.ours_ai = 1;
    for (int classic = 0; classic < 2; ++classic) {
        /* hurt under 30%: it falls back (classic: holds its band) */
        setup(&b);
        spec.ours_classic = (uint8_t)classic;
        b.mission.spec = &spec;
        int fw = add(&b, 6, 2, 0, 3500);
        EXPECT(acr_gen1_unit_set_ours(&b, fw));
        for (int i = 0; i < 60; ++i) acr_gen1_battle_step(&b, none, idle);
        const int32_t z0 = b.unit[fw].z / 64;
        b.unit[fw].ap = b.unit[fw].ap_max / 5;
        b.unit[fw].hit_by = 0;
        for (int i = 0; i < 140; ++i) acr_gen1_battle_step(&b, none, idle);
        if (!classic) EXPECT(b.tactics.flee == 1 && b.unit[fw].z / 64 > z0 + 600);
        else EXPECT(b.tactics.flee == 0 && b.unit[fw].z / 64 < z0 + 600);

        /* a unit hit calls its side's units near it onto its attacker */
        setup(&b);
        b.mission.spec = &spec;
        int h1 = add(&b, 6, 2, 0, 4000), h2 = add(&b, 6, 2, 1500, 4000), h3 = add(&b, 6, 2, 0, 30000);
        EXPECT(acr_gen1_unit_set_ours(&b, h1) && acr_gen1_unit_set_ours(&b, h2) && acr_gen1_unit_set_ours(&b, h3));
        for (int i = 0; i < 40; ++i) acr_gen1_battle_step(&b, none, idle);
        b.unit[h1].ap -= 200;
        b.unit[h1].hit_by = 0;
        for (int i = 0; i < 40; ++i) acr_gen1_battle_step(&b, none, idle);
        if (!classic) EXPECT(b.tactics.help == 1 && b.unit[h2].o_focus == 1 && b.unit[h2].o_alert && !b.unit[h3].o_focus);
        else EXPECT(b.tactics.help == 0 && !b.unit[h2].o_focus);
    }
    b.mission.spec = NULL;

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("ok\n");
    return 0;
}
