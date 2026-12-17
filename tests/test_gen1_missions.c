/* Gen 1 missions: list reading, the sortie check, the income and expense
 * report and the record in the save. Made-up numbers and text only (no
 * game data in the repo); they check the rules, not the game's values. */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_battle.h"
#include "acr_gen1_missions.h"
#include "acr_gen1_custom.h"
#include "acr_gen1_faction.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static const char *k_toml =
    "# test list\n"
    "\n[[mission]]\nslot     = 0\nname     = \"First Job\"\nreward   = 1200\nmap      = 0\n"
    "byte_1160 = 255\noffered  = [0, 1]\nsender   = \"Someone\"\nrequester = \"A \\\"Client\\\"\"\n"
    "pages    = [\n  \"Line one\\nline two\",\n  \"%0@1Word@0 here\",\n]\npictures = 1\n"
    "\n[[mission]]\nslot     = 7\nname     = \"Second\"\nreward   = 0\nmap      = 7\n"
    "sender   = \"\"\nrequester = \"-\"\npages    = [\n]\npictures = 0\n";

static void test_list(void) {
    static acr_gen1_mission_list l;
    /* P4, then our own mission files (data/missions/acr, built in), then the disc's. */
    const int own = 1 + acr_gen1_custom_count();
    EXPECT(acr_gen1_missions_build(&l, NULL) == 0);
    EXPECT(l.count == own && l.m[0].own && l.m[0].playable);   /* the own missions are always there */
    EXPECT(l.m[0].foe_set && l.m[0].foe_parts[ACR_GEN1_SLOT_CORE] != ACR_GEN1_NO_PART);   /* with its opponent */
    for (int i = 1; i < own; ++i) EXPECT(l.m[i].custom && l.m[i].playable && !l.m[i].own);
    EXPECT(acr_gen1_missions_build(&l, k_toml) == 2);
    EXPECT(l.count == own + 2);
    const acr_gen1_mission_info *a = &l.m[own], *b = &l.m[own + 1];
    EXPECT(!strcmp(a->id, "MOA-00") && !strcmp(a->name, "First Job"));
    EXPECT(a->reward == 1200 && a->map == 0 && !a->own && !a->custom && a->playable && a->time_ms == 0);   /* flown on its map (2026-11-27) */
    EXPECT(!strcmp(a->sender, "Someone") && !strcmp(a->requester, "A \"Client\""));
    EXPECT(a->pages == 2 && !strcmp(a->page[0], "Line one\nline two") && !strcmp(a->page[1], "%0@1Word@0 here"));
    EXPECT(a->pictures == 1);
    EXPECT(!strcmp(b->id, "MOA-07") && b->pages == 0 && b->sender[0] == 0 && b->map == 7);
    /* Project Phantasma's list goes after it, ids PP-NN, maps 50-66, flown alone. */
    static const char *pp = "# pp\ngame = \"pp\"\n\n[[mission]]\nslot     = 3\nname     = \"Raid the Laboratory\"\n"
                            "reward   = 34000\nmap      = 53\npages    = [\n  \"One\",\n]\n";
    EXPECT(acr_gen1_missions_append(&l, pp) == 1 && l.count == own + 3);
    EXPECT(!strcmp(l.m[own + 2].id, "PP-03") && l.m[own + 2].map == 53 && l.m[own + 2].playable && l.m[own + 2].pages == 1);
    EXPECT(acr_gen1_mission_map_ok(53) && acr_gen1_mission_map_ok(19) && !acr_gen1_mission_map_ok(20) && !acr_gen1_mission_map_ok(67));
    EXPECT(acr_gen1_missions_append(&l, k_toml) == 2 && !strcmp(l.m[own + 3].id, "MOA-00"));   /* no game line: MoA ids */
}

static void test_sortie(void) {
    EXPECT(acr_gen1_sortie_from_fail(0) == ACR_GEN1_SORTIE_OK);
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_OPTION_SLOTS) == ACR_GEN1_SORTIE_OK);   /* not checked */
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_NO_BOOSTER) == ACR_GEN1_SORTIE_INCOMPLETE);
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_ARM_LOAD) == ACR_GEN1_SORTIE_WEIGHT);
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_ENERGY) == ACR_GEN1_SORTIE_ENERGY);
    /* In the game's order: incomplete before weight before energy. */
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_ENERGY | ACR_GEN1_FAIL_WEIGHT | ACR_GEN1_FAIL_MISSING_PART) ==
           ACR_GEN1_SORTIE_INCOMPLETE);
    EXPECT(acr_gen1_sortie_from_fail(ACR_GEN1_FAIL_ENERGY | ACR_GEN1_FAIL_WEIGHT) == ACR_GEN1_SORTIE_WEIGHT);
    EXPECT(!strcmp(acr_gen1_sortie_message(ACR_GEN1_SORTIE_ENERGY), "You don't have enough energy."));
    EXPECT(acr_gen1_sortie_message(ACR_GEN1_SORTIE_OK) == NULL);
}

static void test_costs(void) {
    static acr_gen1_fighter f;
    memset(&f, 0, sizeof f);
    f.weapons = 3;
    f.weapon[0].ammo = 100; f.weapon[0].ammo_price = 7; f.weapon[0].solid = 1; f.ammo[0] = 40;  /* 60 x 7 */
    f.weapon[1].ammo = 20; f.weapon[1].ammo_price = 50; f.weapon[1].solid = 0; f.ammo[1] = 0;   /* energy: free */
    f.weapon[2].ammo = 8; f.weapon[2].ammo_price = 300; f.weapon[2].solid = 1; f.ammo[2] = 8;   /* unused */
    EXPECT(acr_gen1_mission_ammo_cost(&f) == 420);

    EXPECT(acr_gen1_mission_repair_cost(5000, 5000, 400000) == 0);
    /* (5000 - 1000) x (400099 / 100 = 4000) / 8000 = 2000 */
    EXPECT(acr_gen1_mission_repair_cost(5000, 1000, 400099) == 2000);
    /* rounds down: 3 x 4000 / 8000 = 1.5 -> 1 */
    EXPECT(acr_gen1_mission_repair_cost(5000, 4997, 400000) == 1);
    EXPECT(acr_gen1_mission_repair_cost(5000, -20, 400000) == 2500);   /* destroyed: AP 0 */

    static acr_gen1_catalog c;
    static acr_gen1_hangar h;
    memset(&c, 0, sizeof c);
    memset(&h, 0, sizeof h);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) h.fitted[s] = ACR_GEN1_NO_PART;
    h.fitted[ACR_GEN1_SLOT_HEAD] = 1; c.part[ACR_GEN1_CAT_HEAD][1].price = 1000;
    h.fitted[ACR_GEN1_SLOT_LEGS] = 2; c.part[ACR_GEN1_CAT_LEGS][2].price = 2000;
    h.fitted[ACR_GEN1_SLOT_BACK_L] = h.fitted[ACR_GEN1_SLOT_BACK_R] = 3; c.part[ACR_GEN1_CAT_BACK][3].price = 500;
    h.options = 1; c.part[ACR_GEN1_CAT_OPTION][0].price = 99999;   /* options are left out */
    EXPECT(acr_gen1_mission_ac_price(&h, &c) == 1000 + 2000 + 500 + 500);
}

static void test_settle(void) {
    static acr_gen1_hangar h;
    acr_gen1_mission_report r;
    memset(&h, 0, sizeof h);
    h.credits = 1000;
    acr_gen1_mission_settle(&h, &r, 1, 5000, 300, 420, 2000, 0);
    EXPECT(r.reward == 5000 && r.addition == 300 && r.ammo == -420 && r.repair == -2000 && r.deduction == 0);
    EXPECT(r.balance == 2880 && r.credits == 3880 && h.credits == 3880 && r.success);
    /* A failure pays no reward or addition; the costs stay. */
    acr_gen1_mission_settle(&h, &r, 0, 5000, 300, 100, 200, 50);
    EXPECT(r.reward == 0 && r.addition == 0 && r.balance == -350 && h.credits == 3530 && !r.success);
    /* The total stays within the report's limits. */
    h.credits = 9999000;
    acr_gen1_mission_settle(&h, &r, 1, 5000, 0, 0, 0, 0);
    EXPECT(h.credits == ACR_GEN1_CREDITS_TOP && r.balance == 5000);
    h.credits = -999000;
    acr_gen1_mission_settle(&h, &r, 0, 0, 0, 5000, 0, 0);
    EXPECT(h.credits == ACR_GEN1_CREDITS_BOTTOM);
}

static void test_record(void) {
    static acr_gen1_mission_record rec, back;
    memset(&rec, 0, sizeof rec);
    acr_gen1_mission_book(&rec, "P4", 0);
    acr_gen1_mission_book(&rec, "P4", 1);
    acr_gen1_mission_book(&rec, "MOA-03", 1);
    EXPECT(rec.sorties == 3 && rec.successes == 2 && rec.failures == 1);
    EXPECT(acr_gen1_mission_flags(&rec, "P4") == (ACR_GEN1_MISSION_DONE_BIT | ACR_GEN1_MISSION_FAILED_BIT));
    EXPECT(acr_gen1_mission_flags(&rec, "MOA-03") == ACR_GEN1_MISSION_DONE_BIT);
    EXPECT(acr_gen1_mission_flags(&rec, "MOA-04") == 0);
    rec.sorties = 999;
    acr_gen1_mission_book(&rec, "P4", 1);
    EXPECT(rec.sorties == 999);   /* capped as the game caps it */

    /* Round trip through a whole save: the garage reader skips the section. */
    static acr_gen1_hangar h, h2;
    memset(&h, 0, sizeof h);
    for (int s = 0; s < ACR_GEN1_SLOT_COUNT; ++s) h.fitted[s] = ACR_GEN1_NO_PART;
    h.credits = 4321;
    strcpy(h.ac_name, "AC");
    strcpy(h.pilot_name, "RAVEN");
    static char text[16384];
    size_t n = acr_gen1_save_write(&h, text, sizeof text);
    rec.allegiance = ACR_FACTION_INDEPENDENT;
    n += acr_gen1_mission_record_write(&rec, text + n, sizeof text - n);
    EXPECT(n < sizeof text);
    EXPECT(acr_gen1_save_read(&h2, text) && h2.credits == 4321);
    acr_gen1_mission_record_read(&back, text);
    EXPECT(back.sorties == 999 && back.successes == 3 && back.failures == 1);
    EXPECT(acr_gen1_mission_flags(&back, "P4") == (ACR_GEN1_MISSION_DONE_BIT | ACR_GEN1_MISSION_FAILED_BIT));
    EXPECT(acr_gen1_mission_flags(&back, "MOA-03") == ACR_GEN1_MISSION_DONE_BIT);
    EXPECT(back.allegiance == ACR_FACTION_INDEPENDENT);   /* the side kept (docs/FACTIONS.md) */
    /* a save from before the Nest went neutral (2026-12-13): pick again */
    acr_gen1_mission_record_read(&back, "[missions]\nallegiance   = \"nest\"\n");
    EXPECT(back.allegiance == ACR_FACTION_NONE);
    EXPECT(acr_faction_pickable(ACR_FACTION_CHROME) && acr_faction_pickable(ACR_FACTION_INDEPENDENT) && !acr_faction_pickable(ACR_FACTION_NEST));
    /* An older save with no [missions] section: an empty record. */
    acr_gen1_mission_record_read(&back, "format = 2\n[ac]\nhead = 1\n");
    EXPECT(back.sorties == 0 && back.n == 0 && back.allegiance == ACR_FACTION_NONE);
    /* No side picked: no line, so older games read it as before. */
    rec.allegiance = 0;
    acr_gen1_mission_record_write(&rec, text, sizeof text);
    EXPECT(!strstr(text, "allegiance"));
}

/* P4's variants: the 40/40/20 roll, what each is briefed and flown as. */
static void test_variants(void) {
    int count[4] = { 0, 0, 0, 0 };
    for (uint32_t r = 0; r < 1000; ++r) ++count[acr_gen1_mission_roll(r)];
    EXPECT(count[1] == 400 && count[2] == 400 && count[3] == 200);
    static acr_gen1_mission_list l;
    acr_gen1_missions_build(&l, NULL);
    const acr_gen1_mission_info *p4 = &l.m[0];
    EXPECT(!strcmp(p4->id, "P4") && p4->variants == 3);
    static acr_gen1_mission_info v;
    acr_gen1_mission_variant(p4, 1, &v);
    EXPECT(v.variant == 1 && v.briefed == 1 && v.rule == ACR_GEN1_OWN_NONE && v.reward == 10000);
    acr_gen1_mission_variant(p4, 2, &v);
    EXPECT(v.variant == 2 && v.briefed == 2 && v.rule == ACR_GEN1_OWN_P4_ALTERNATE && v.reward == 12000);
    EXPECT(v.time_ms == 180000 && v.pages == 3 && strstr(v.page[2], "MT (drone) x2"));
    acr_gen1_mission_variant(p4, 3, &v);
    /* Never briefed: variant 1's pages and reward; the rule, the bonus and the late arrival. */
    EXPECT(v.variant == 3 && v.briefed == 1 && v.rule == ACR_GEN1_OWN_P4_ALTERED);
    EXPECT(v.reward == 10000 && v.bonus == 12000 && v.extra_ms == 120000 && v.time_ms == 180000);
    EXPECT(!strcmp(v.page[0], p4->page[0]) && v.late_ac[0]);
    acr_gen1_mission_variant(&l.m[0], 9, &v);   /* out of range: variant 1 */
    EXPECT(v.variant == 1 && v.rule == ACR_GEN1_OWN_NONE);
}

/* The own-mission rules: only fighter 1 counts (P4's drones don't), and
 * P4 Altered brings the challenger below half AP before it can be won. */
static void test_own_rules(void) {
    static acr_gen1_battle b;
    memset(&b, 0, sizeof b);
    b.f[0].ap = b.f[0].ap_max = 8000;
    b.f[1].ap = b.f[1].ap_max = 8000;
    b.units = 1;
    b.unit[0].active = 1; b.unit[0].team = 1; b.unit[0].ap = 950;
    acr_gen1_mission_start_own(&b, ACR_GEN1_OWN_P4_ALTERNATE);
    EXPECT(acr_gen1_battle_result(&b, 0) == 0);
    b.f[1].ap = 0;                                  /* examiner down, a drone still up: won */
    EXPECT(acr_gen1_battle_result(&b, 0) == 1);
    b.f[1].ap = 9000;                               /* time up: the ACs' AP alone */
    EXPECT(acr_gen1_battle_result(&b, 1) == 2);
    b.f[1].ap = 3000;
    EXPECT(acr_gen1_battle_result(&b, 1) == 1);

    memset(&b, 0, sizeof b);
    b.f[0].ap = b.f[0].ap_max = 8000;
    b.f[1].ap = b.f[1].ap_max = 8000;
    acr_gen1_mission_start_own(&b, ACR_GEN1_OWN_P4_ALTERED);
    acr_gen1_mission_tick(&b);
    EXPECT(b.mission.phase == 0 && !(b.mission.flags & ACR_GEN1_MISSION_SWAP));
    b.f[1].ap = 4000;                               /* half: not yet */
    acr_gen1_mission_tick(&b);
    EXPECT(b.mission.phase == 0);
    EXPECT(acr_gen1_battle_result(&b, 1) == 1);     /* time up before it comes: more AP wins */
    b.f[1].ap = 0;                                  /* one big hit to 0: the challenger still comes */
    acr_gen1_mission_tick(&b);
    EXPECT(b.mission.phase == 1 && (b.mission.flags & ACR_GEN1_MISSION_SWAP));
    EXPECT(acr_gen1_battle_result(&b, 0) == 0);     /* not won by that */
    b.f[1].ap = b.f[1].ap_max = 7000;               /* the platform swaps fighter 1 in */
    acr_gen1_mission_challenger_in(&b);
    EXPECT(b.mission.phase == 2 && !(b.mission.flags & ACR_GEN1_MISSION_SWAP));
    acr_gen1_mission_tick(&b);
    EXPECT(!(b.mission.flags & ACR_GEN1_MISSION_BONUS) && acr_gen1_battle_result(&b, 0) == 0);
    b.f[1].ap = 0;
    acr_gen1_mission_tick(&b);
    EXPECT((b.mission.flags & ACR_GEN1_MISSION_BONUS) && acr_gen1_battle_result(&b, 0) == 1);
    b.f[0].ap = 0;                                  /* the player down loses */
    EXPECT(acr_gen1_battle_result(&b, 0) == 3);
}

/* Player mission files (MY MISSIONS, 2026-12-10). */
static void test_user_missions(void) {
    static acr_gen1_mission_list l;
    static acr_gen1_custom c;
    char err[200], id[ACR_GEN1_MISSION_ID], id2[ACR_GEN1_MISSION_ID];
    const char *ok = "name = \"My Raid\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
                     "unit = [\"50:3\", 100, 0, 2000, 0]\n";
    const char *bad = "name = \"Broken\"\nmap = 4\n";
    acr_gen1_custom_user_clear();
    const int own = 1 + acr_gen1_custom_count();
    EXPECT(acr_gen1_custom_user_add("raid.toml", ok, strlen(ok), err, sizeof err));   /* no id line needed */
    EXPECT(!acr_gen1_custom_user_add("RAID.toml", ok, strlen(ok), err, sizeof err) && err[0]);   /* same name */
    EXPECT(!acr_gen1_custom_user_add("broken.toml", bad, strlen(bad), err, sizeof err) && err[0]);
    const char *with_id = "id = \"C1\"\nname = \"Not ours\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n";
    EXPECT(acr_gen1_custom_user_add("c1.toml", with_id, strlen(with_id), err, sizeof err));
    EXPECT(acr_gen1_custom_user_count() == 2);
    acr_gen1_custom_user_id("raid.toml", id);
    acr_gen1_custom_user_id("c1.toml", id2);
    EXPECT(!strncmp(id, "U-", 2) && strlen(id) == 10 && strcmp(id, id2));
    EXPECT(acr_gen1_custom_find(id, &c) && !strcmp(c.name, "My Raid") && c.map == 4);
    EXPECT(acr_gen1_custom_find(id2, &c) && !strcmp(c.id, id2));   /* its own id "C1" is replaced */
    EXPECT(acr_gen1_custom_find("C1", &c) && strcmp(c.name, "Not ours"));   /* ours stays ours */
    EXPECT(acr_gen1_missions_build(&l, NULL) == 0 && l.count == own + 2);
    EXPECT(l.m[own].user && l.m[own].custom && !strcmp(l.m[own].id, id) && l.m[own + 1].user);
    for (int i = 0; i < own; ++i) EXPECT(!l.m[i].user);
    /* perimeter lines (2026-12-10): corners in any order, heights optional */
    {
        const char *pm = "id = \"T9\"\nname = \"P\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
                         "perimeter = [500, 400, -500, -400]\nperimeter = [0, 0, 100, 100, 200, -3000]\n";
        EXPECT(acr_gen1_custom_parse(pm, strlen(pm), &c, err, sizeof err) && c.perims == 2);
        EXPECT(c.perim[0][0] == -500 && c.perim[0][2] == 500 && c.perim[0][1] == -400 && c.perim[0][4] == -32000 && c.perim[0][5] == 32000);
        EXPECT(c.perim[1][4] == -3000 && c.perim[1][5] == 200);
        const char *bad_pm = "id = \"T9\"\nname = \"P\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nperimeter = [1, 2, 3]\n";
        EXPECT(!acr_gen1_custom_parse(bad_pm, strlen(bad_pm), &c, err, sizeof err));
    }
    acr_gen1_custom_user_clear();
    EXPECT(acr_gen1_custom_user_count() == 0 && !acr_gen1_custom_find(id, &c));
    /* Room for everything: P4, ours, MoA's 20, Project Phantasma's 17 and a full MY MISSIONS. */
    EXPECT(own + 20 + 17 + ACR_GEN1_CUSTOM_USER_MAX <= ACR_GEN1_MISSIONS_MAX);
}

/* Sharing by code (2026-12-10, mission builder stage 4): what goes to the
 * relay and what comes back, read back to the same mission file. */
static void test_share(void) {
    static char buf[ACR_GEN1_CUSTOM_SHARE_MAX + 64];
    char err[200];
    const char *ok = "name = \"My Raid\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
                     "unit = [\"50:3\", 100, 0, 2000, 0]";
    size_t n = acr_gen1_custom_share_write("0123456789abcdef", "Raid.toml", ok, strlen(ok), buf, sizeof buf);
    EXPECT(n > strlen(ok) && !strncmp(buf, "ACRMISSION 1\nplayer = \"0123456789abcdef\"\nfile = \"", 49));
    EXPECT(strstr(buf, "\n%%\nname = \"My Raid\"") && buf[n - 1] == '\n' && strlen(buf) == n);
    static char again[ACR_GEN1_CUSTOM_SHARE_MAX + 64];
    EXPECT(acr_gen1_custom_share_write("0123456789ABCDEF", "raid.toml", ok, strlen(ok), again, sizeof again)
           && !strcmp(strstr(buf, "file ="), strstr(again, "file =")));   /* the same file: the same hash, any case */
    EXPECT(!acr_gen1_custom_share_write("0123", "raid.toml", ok, strlen(ok), buf, sizeof buf));   /* not a player id */
    EXPECT(!acr_gen1_custom_share_write("0123456789abcdef", "raid.toml", "name = \"\x01\"", 10, buf, sizeof buf));
    EXPECT(!acr_gen1_custom_share_write("0123456789abcdef", "raid.toml", ok, strlen(ok), buf, 40));   /* doesn't fit */
    /* back from the relay (its player line left out), Windows line ends too */
    const char *got = "ACRMISSION 1\r\nfile = \"1a2b3c4d\"\r\n%%\r\nname = \"My Raid\"\nmap = 4\n";
    size_t len = 0;
    const char *f = acr_gen1_custom_share_file(got, strlen(got), &len);
    EXPECT(f && len == strlen("name = \"My Raid\"\nmap = 4\n") && !strncmp(f, "name =", 6));
    EXPECT(!acr_gen1_custom_share_file("ACRBUILD 1\n%%\nname = \"x\"\n", 25, &len));
    EXPECT(!acr_gen1_custom_share_file("ACRMISSION 1\nname = \"x\"\n", 25, &len));
    EXPECT(acr_gen1_custom_user_check(ok, strlen(ok), err, sizeof err));
    EXPECT(!acr_gen1_custom_user_check("name = \"Broken\"\nmap = 4\n", 24, err, sizeof err) && err[0]);
}

/* Trigger lines (mission builder, 2026-12-10). */
static void test_triggers(void) {
    static acr_gen1_custom tm;
    char err[200];
    const char *ok = "id = \"T1\"\nname = \"Trig\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
                     "unit = [\"50:3\", 100, 0, 2000, 0]\nunit = [\"50:3\", 200, 0, 2000, 0]\nlater = [51]\n"
                     "trigger = [\"area\", 500, 900, -500, -900, \"spawn\", 51]\n"
                     "trigger = [\"time\", 10, 0, 0, 0, \"say\", \"Hello, Raven.\"]\n"
                     "trigger = [\"after\", 2, 2, 0, 0, \"say\", \"Two seconds on.\"]\n"
                     "trigger = [\"destroyed\", 50, 0, 0, 0, \"win\"]\n";
    EXPECT(acr_gen1_custom_parse(ok, strlen(ok), &tm, err, sizeof err));
    EXPECT(tm.trigs == 4 && tm.trig[0].when == ACR_GEN1_TRIG_AREA && tm.trig[0].act == ACR_GEN1_TRIG_SPAWN);
    EXPECT(tm.trig[0].v[0] == -500 && tm.trig[0].v[2] == 500 && tm.trig[0].n == 1 && tm.trig[0].list[0] == 51);
    EXPECT(tm.trig[1].when == ACR_GEN1_TRIG_TIME && !strcmp(tm.trig[1].say, "Hello, Raven."));
    EXPECT(tm.trig[2].when == ACR_GEN1_TRIG_AFTER && tm.trig[3].act == ACR_GEN1_TRIG_WIN);
    /* keys and doors */
    const char *keys = "id = \"T3\"\nname = \"Keys\"\nmap = 2\nwin = \"destroy all\"\n"
                       "unit = [\"50:3\", 100, 0, 2000, 0]\nlock = [88, 141]\n"
                       "trigger = [\"key\", 1, 0, 0, 0, \"open\", 88, 141]\nkey = [-3250, 0, -9900]\n";
    EXPECT(acr_gen1_custom_parse(keys, strlen(keys), &tm, err, sizeof err));
    EXPECT(tm.keys == 1 && tm.key[0][2] == -9900 && tm.locks == 2 && tm.lock[1] == 141);
    EXPECT(tm.trig[0].when == ACR_GEN1_TRIG_KEY && tm.trig[0].act == ACR_GEN1_TRIG_OPEN && tm.trig[0].n == 2 && tm.trig[0].list[1] == 141);
    const char *nokey = "id = \"T4\"\nname = \"No key\"\nmap = 2\nwin = \"destroy all\"\n"
                        "unit = [\"50:3\", 100, 0, 2000, 0]\ntrigger = [\"key\", 1, 0, 0, 0, \"win\"]\n";
    EXPECT(!acr_gen1_custom_parse(nokey, strlen(nokey), &tm, err, sizeof err) && strstr(err, "key"));
    const char *bad[] = {
        "trigger = [\"area\", 1, 2, 3, \"say\", \"x\"]\n",           /* area needs 4 numbers */
        "trigger = [\"after\", 2, 1, 0, 0, \"say\", \"x\"]\n",        /* after itself */
        "trigger = [\"time\", 5, 0, 0, 0, \"say\"]\n",                  /* no words */
        "trigger = [\"time\", 5, 0, 0, 0, \"spawn\"]\n",                /* nothing to bring in */
        "trigger = [\"soon\", 5, 0, 0, 0, \"win\"]\n",                  /* no such kind */
    };
    char text[600];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        snprintf(text, sizeof text, "id = \"T2\"\nname = \"Bad\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\n"
                 "unit = [\"50:3\", 100, 0, 2000, 0]\n%s", bad[i]);
        err[0] = 0;
        EXPECT(!acr_gen1_custom_parse(text, strlen(text), &tm, err, sizeof err) && strstr(err, "trigger"));
    }
}

/* Factions (docs/FACTIONS.md): client names, rivals, the list order, and
 * every built-in mission's client is one of the three sides. */
static void test_factions(void) {
    EXPECT(acr_faction_of_client("Murakumo Millennium") == ACR_FACTION_MURAKUMO);
    EXPECT(acr_faction_of_client("CHROME") == ACR_FACTION_CHROME);
    EXPECT(acr_faction_of_client("Raven's Nest") == ACR_FACTION_NEST);
    EXPECT(acr_faction_of_client("Player") == ACR_FACTION_NONE && acr_faction_of_client("") == ACR_FACTION_NONE);
    EXPECT(acr_faction_against("Chrome", "") == ACR_FACTION_MURAKUMO);
    EXPECT(acr_faction_against("Murakumo Millennium", NULL) == ACR_FACTION_CHROME);
    EXPECT(acr_faction_against("Raven's Nest", "") == ACR_FACTION_NONE);
    EXPECT(acr_faction_against("Raven's Nest", "Chrome") == ACR_FACTION_CHROME);
    for (int f = 1; f < ACR_FACTION_COUNT; ++f) EXPECT(acr_faction_from_key(acr_faction_key(f)) == f);
    EXPECT(acr_faction_from_key("rebels") == ACR_FACTION_NONE);
    /* your side first, then the other sides' jobs, then clients outside the war */
    EXPECT(acr_faction_list_order(ACR_FACTION_CHROME, ACR_FACTION_CHROME) == 0);
    EXPECT(acr_faction_list_order(ACR_FACTION_CHROME, ACR_FACTION_MURAKUMO) == 1);
    EXPECT(acr_faction_list_order(ACR_FACTION_CHROME, ACR_FACTION_NONE) == 2);
    EXPECT(acr_faction_list_order(ACR_FACTION_INDEPENDENT, ACR_FACTION_NEST) == acr_faction_list_order(ACR_FACTION_INDEPENDENT, ACR_FACTION_CHROME));
    /* the war board (stage 3) */
    acr_faction_war w;
    EXPECT(acr_faction_war_parse(&w, "season 2027-01\nstarts 2027-01-01\nends 2027-02-01\njobs 12\n"
                                     "side murakumo 80 40 15\nside chrome 120 60 0\nlast 2026-12 chrome\n"));
    EXPECT(!strcmp(w.season, "2027-01") && w.jobs == 12 && w.last_winner == ACR_FACTION_CHROME);
    EXPECT(w.share[ACR_FACTION_MURAKUMO] == 40 && w.bonus[ACR_FACTION_MURAKUMO] == 15 && w.bonus[ACR_FACTION_CHROME] == 0);
    EXPECT(acr_faction_losing(&w) == ACR_FACTION_MURAKUMO);
    EXPECT(acr_faction_pay(&w, ACR_FACTION_CHROME, ACR_FACTION_MURAKUMO, 10000) == 11500);    /* the loser pays more */
    EXPECT(acr_faction_pay(&w, ACR_FACTION_CHROME, ACR_FACTION_CHROME, 10000) == 10000);
    EXPECT(acr_faction_pay(&w, ACR_FACTION_NEST, ACR_FACTION_NEST, 10000) == 10000);          /* Nest jobs are neutral: no war bonus */
    EXPECT(acr_faction_pay(&w, ACR_FACTION_INDEPENDENT, ACR_FACTION_MURAKUMO, 10000) == 14375);
    EXPECT(acr_faction_pay(NULL, ACR_FACTION_INDEPENDENT, ACR_FACTION_CHROME, 10000) == 12500);   /* offline: no war bonus */
    EXPECT(acr_faction_cost(ACR_FACTION_INDEPENDENT, 1000) == 1500 && acr_faction_cost(ACR_FACTION_NEST, 1000) == 1000);
    EXPECT(acr_faction_war_aid(&w, ACR_FACTION_INDEPENDENT, ACR_FACTION_MURAKUMO));
    EXPECT(!acr_faction_war_aid(&w, ACR_FACTION_INDEPENDENT, ACR_FACTION_CHROME) && !acr_faction_war_aid(&w, ACR_FACTION_NEST, ACR_FACTION_MURAKUMO));
    EXPECT(acr_faction_list_order_war(&w, ACR_FACTION_INDEPENDENT, ACR_FACTION_MURAKUMO) <
           acr_faction_list_order_war(&w, ACR_FACTION_INDEPENDENT, ACR_FACTION_CHROME));
    EXPECT(!acr_faction_war_parse(&w, "error=not found\n") && acr_faction_losing(&w) == ACR_FACTION_NONE);
    w.share[ACR_FACTION_MURAKUMO] = 1;   /* a big bonus is capped */
    EXPECT(acr_faction_war_parse(&w, "season preseason\nside murakumo 1 2 90\nside chrome 99 98 0\n") && w.bonus[ACR_FACTION_MURAKUMO] == ACR_FACTION_BONUS_MAX);
    static acr_gen1_mission_list l;
    acr_gen1_missions_build(&l, NULL);
    int sides[ACR_FACTION_COUNT] = { 0 };
    for (int i = 0; i < l.count; ++i) {
        const int f = acr_faction_of_client(l.m[i].requester);
        if (!f) printf("FAIL mission %s: client \"%s\" is no side\n", l.m[i].id, l.m[i].requester);
        EXPECT(f != ACR_FACTION_NONE);
        ++sides[f];
    }
    EXPECT(sides[ACR_FACTION_MURAKUMO] && sides[ACR_FACTION_CHROME] && sides[ACR_FACTION_NEST]);
}

/* Progression (owner, 2026-12-13): a few jobs a client, easiest first. */
static void test_progress(void) {
    static acr_gen1_mission_list l;
    static acr_gen1_mission_record rec;
    memset(&rec, 0, sizeof rec);
    acr_gen1_missions_build(&l, NULL);
    int rows[ACR_GEN1_MISSIONS_MAX], n = 0;
    for (int i = 0; i < l.count; ++i)   /* our folder: P4 and the C missions */
        if (l.m[i].own || (l.m[i].custom && !l.m[i].user)) rows[n++] = i;
    EXPECT(n > 20);
    int got[ACR_GEN1_MISSIONS_MAX];
    memcpy(got, rows, sizeof rows);
    const int k = acr_gen1_missions_progress(&l, &rec, got, n, 3);
    EXPECT(k < n);
    /* each client: at most 3 open (not locked), the cheapest first */
    const char *clients[] = { "Murakumo Millennium", "Chrome", "Raven's Nest" };
    for (int c = 0; c < 3; ++c) {
        int open = 0, last = -1, first = -1;
        for (int q = 0; q < k; ++q) {
            const acr_gen1_mission_info *m = &l.m[got[q]];
            if (strcmp(m->requester, clients[c]) || acr_gen1_mission_locked(&rec, m, NULL)) continue;
            ++open;
            if (first < 0) first = got[q];
            EXPECT(m->reward >= last);
            last = m->reward;
        }
        EXPECT(open >= 1 && open <= 3);
        if (c == 0) EXPECT(!strcmp(l.m[first].id, "C5"));   /* Seabed Sweep, the lowest pay */
    }
    /* a client's rows stay together */
    for (int q = 2; q < k; ++q)
        if (!strcmp(l.m[got[q - 2]].requester, l.m[got[q]].requester))
            EXPECT(!strcmp(l.m[got[q - 1]].requester, l.m[got[q]].requester));
    /* clearing one: it stays (after the open ones) and the next is offered */
    acr_gen1_mission_book(&rec, "C5", 1);
    memcpy(got, rows, sizeof rows);
    const int k2 = acr_gen1_missions_progress(&l, &rec, got, n, 3);
    EXPECT(k2 == k + 1);
    int seen = 0, open = 0;
    for (int q = 0; q < k2; ++q) {
        const acr_gen1_mission_info *m = &l.m[got[q]];
        if (strcmp(m->requester, "Murakumo Millennium")) continue;
        if (!strcmp(m->id, "C5")) { seen = 1; EXPECT(open == 3); }
        else if (!seen) ++open;
    }
    EXPECT(seen);
}

/* Mission grades and hidden bonus objectives (2026-12-17, docs/missions/GRADES.md). */
static void test_grades(void) {
    static acr_gen1_custom c;
    static acr_gen1_mission_info m;
    char err[200];
    const char *f = "id = \"T8\"\nname = \"G\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nreward = 20000\n"
                    "par = \"2:30\"\nhidden = [\"ap 80\", \"sweep\", \"kills 3\"]\n";
    EXPECT(acr_gen1_custom_parse(f, strlen(f), &c, err, sizeof err));
    EXPECT(c.par_s == 150 && c.hiddens == 3 && c.hidden[0].kind == ACR_GEN1_HID_AP && c.hidden[0].value == 80);
    EXPECT(c.hidden[1].kind == ACR_GEN1_HID_SWEEP && c.hidden[2].kind == ACR_GEN1_HID_KILLS && c.hidden[2].value == 3);
    const char *bad = "id = \"T8\"\nname = \"G\"\nmap = 4\nlayout = \"MOA-04\"\nwin = \"destroy all\"\nhidden = [\"fly\"]\n";
    EXPECT(!acr_gen1_custom_parse(bad, strlen(bad), &c, err, sizeof err) && err[0]);
    acr_gen1_custom_parse(f, strlen(f), &c, err, sizeof err);
    acr_gen1_custom_info(&c, &m);
    EXPECT(m.par_s == 150 && m.hiddens == 3);
    /* a perfect clear: S, every objective, +30% and 3 x 1000 */
    acr_gen1_grade_in in = { 1, 9000, 9000, 100, 10, 10, 5, 0, 20000 };
    acr_gen1_grade_out o;
    acr_gen1_mission_grade(&m, &in, &o);
    EXPECT(o.grade == ACR_GEN1_GRADE_S && o.score == 100 && o.met == 7 && o.met_count == 3);
    EXPECT(o.pay_grade == 6000 && o.pay_hidden == 3000 && o.par == 150);
    /* a scrape: low AP, slow, half the enemies, a big ammo bill */
    acr_gen1_grade_in slow = { 1, 900, 9000, 400, 10, 5, 1, 12000, 20000 };
    acr_gen1_mission_grade(&m, &slow, &o);
    EXPECT(o.grade == ACR_GEN1_GRADE_D && o.met == 0 && o.pay_grade == 0 && o.pay_hidden == 0);
    /* in between */
    acr_gen1_grade_in mid = { 1, 7300, 9000, 200, 10, 9, 3, 2000, 20000 };
    acr_gen1_mission_grade(&m, &mid, &o);
    EXPECT(o.grade >= ACR_GEN1_GRADE_B && o.grade <= ACR_GEN1_GRADE_A && o.met == 5);
    /* a failure: no grade */
    in.success = 0;
    acr_gen1_mission_grade(&m, &in, &o);
    EXPECT(o.grade == ACR_GEN1_GRADE_NONE && o.met == 0 && o.pay_grade == 0);
    /* no file objectives: two picked from the id, the same each time, never two AP ones */
    acr_gen1_hidden h[3], h2[3];
    const char *ids[] = { "C1", "C2", "C17", "C44", "C51", "U-ABCDEFGH" };
    for (int i = 0; i < 6; ++i) {
        EXPECT(acr_gen1_hidden_default(ids[i], h) == 2 && acr_gen1_hidden_default(ids[i], h2) == 2);
        EXPECT(!memcmp(h, h2, 2 * sizeof h[0]) && h[0].kind && h[1].kind && (h[0].kind != h[1].kind || h[0].value != h[1].value));
        EXPECT(!(h[0].kind == ACR_GEN1_HID_AP && h[1].kind == ACR_GEN1_HID_AP));
    }
    /* par: from the enemies, within 90..420, under 3/4 of a time limit */
    EXPECT(acr_gen1_grade_par(0, 0, 0) == 90 && acr_gen1_grade_par(0, 10, 0) == 180 && acr_gen1_grade_par(0, 60, 0) == 420);
    EXPECT(acr_gen1_grade_par(0, 10, 120000) == 90 && acr_gen1_grade_par(200, 0, 0) == 200);
    /* the record keeps the best grade and every objective ever met, and the save keeps both */
    static acr_gen1_mission_record r, r2;
    memset(&r, 0, sizeof r);
    acr_gen1_mission_book(&r, "C5", 1);
    EXPECT(acr_gen1_mission_grade_book(&r, "C5", ACR_GEN1_GRADE_B, 1));
    EXPECT(!acr_gen1_mission_grade_book(&r, "C5", ACR_GEN1_GRADE_C, 4));
    EXPECT(acr_gen1_mission_grade_book(&r, "C5", ACR_GEN1_GRADE_S, 0));
    unsigned found = 0;
    EXPECT(acr_gen1_mission_best(&r, "C5", &found) == ACR_GEN1_GRADE_S && found == 5);
    EXPECT(acr_gen1_mission_best(&r, "C6", &found) == 0 && found == 0);
    static char buf[16384];
    acr_gen1_mission_record_write(&r, buf, sizeof buf);
    EXPECT(strstr(buf, "grades       = [\"C5 5 5\"]") != NULL);
    acr_gen1_mission_record_read(&r2, buf);
    EXPECT(acr_gen1_mission_best(&r2, "C5", &found) == ACR_GEN1_GRADE_S && found == 5);
    EXPECT(acr_gen1_mission_flags(&r2, "C5") & ACR_GEN1_MISSION_DONE_BIT);
    EXPECT(!strcmp(acr_gen1_grade_letter(ACR_GEN1_GRADE_S), "S") && !strcmp(acr_gen1_grade_letter(0), "-"));
}

int main(void) {
    test_grades();
    test_progress();
    test_factions();
    test_triggers();
    test_share();
    test_user_missions();
    test_variants();
    test_own_rules();
    test_list();
    test_sortie();
    test_costs();
    test_settle();
    test_record();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 missions: all tests passed\n");
    return 0;
}
