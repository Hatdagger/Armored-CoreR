/* The Community Arena list (acr_gen1_community.c): reading the relay's list,
 * the checks, the opponent made from an entry, and your record. Made-up
 * parts only (no game data in the repo). */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_community.h"
#include "acr_gen1_compile.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_catalog g_cat;

static void add(acr_gen1_category cat, acr_gen1_slot slot, unsigned index, uint16_t weight, uint16_t drain) {
    acr_gen1_catalog_part *p = &g_cat.part[cat][index];
    memset(p, 0, sizeof *p);
    p->present = p->for_sale = 1;
    p->price = 100;
    p->stats.present = 1;
    p->stats.weight = weight;
    p->stats.energy_drain = drain;
    p->flags = acr_gen1_fit_flags_moa(slot, index);
}

static void make_catalog(void) {
    memset(&g_cat, 0, sizeof g_cat);
    g_cat.sell_percent = 100;
    add(ACR_GEN1_CAT_CORE, ACR_GEN1_SLOT_CORE, 0, 900, 300);
    g_cat.part[ACR_GEN1_CAT_CORE][0].stats.carry_limit = 3000;
    g_cat.part[ACR_GEN1_CAT_CORE][0].slots = 2;
    add(ACR_GEN1_CAT_BOOSTER, ACR_GEN1_SLOT_BOOSTER, 0, 100, 100);
    add(ACR_GEN1_CAT_HEAD, ACR_GEN1_SLOT_HEAD, 0, 150, 100);
    add(ACR_GEN1_CAT_ARMS, ACR_GEN1_SLOT_ARMS, 1, 700, 200);
    add(ACR_GEN1_CAT_BLADE, ACR_GEN1_SLOT_BLADE, 0, 100, 10);
    add(ACR_GEN1_CAT_HAND, ACR_GEN1_SLOT_HAND, 1, 300, 10);
    add(ACR_GEN1_CAT_BACK, ACR_GEN1_SLOT_BACK_L, 0, 300, 50);
    add(ACR_GEN1_CAT_GENERATOR, ACR_GEN1_SLOT_GENERATOR, 0, 400, 5000);
    add(ACR_GEN1_CAT_FCS, ACR_GEN1_SLOT_FCS, 0, 50, 50);
    add(ACR_GEN1_CAT_LEGS, ACR_GEN1_SLOT_LEGS, 3, 1800, 1200);
    g_cat.part[ACR_GEN1_CAT_LEGS][3].stats.carry_limit = 5000;
    add(ACR_GEN1_CAT_LEGS, ACR_GEN1_SLOT_LEGS, 4, 1800, 1200);    /* carries nothing: always overweight */
    for (unsigned b = 0; b < 3; ++b) {
        add(ACR_GEN1_CAT_OPTION, ACR_GEN1_SLOT_COUNT, b, 0, 0);
        g_cat.part[ACR_GEN1_CAT_OPTION][b].slots = 1;
    }
}

/* One relay entry: code, then the build file (player line dropped). */
static void entry(char *out, size_t size, const char *code, unsigned id, const char *ac, const char *parts,
                  const char *options) {
    char paint[400] = "";
    for (int i = 0; i < 48; ++i) {
        char n[8];
        snprintf(n, sizeof n, "%s%d", i ? ", " : "", i == 12 ? 64 : 10 + i);   /* core BASE R: 64, the paint maximum */
        strcat(paint, n);
    }
    const size_t len = strlen(out);
    snprintf(out + len, size - len,
             "code=%s\nACRBUILD 1\n[build]\nid         = %u\nac_name    = \"%s\"\npilot_name = \"PILOT %u\"\n"
             "emblem     = \"\"\nparts      = [%s]\noptions    = [%s]\npaint      = [%s]\n%%%%\n",
             code, id, ac, id, parts, options, paint);
}

static const char k_good[] = "0, 0, 0, 1, 0, 1, 0, -1, 0, 0, 3";

static void test_read(void) {
    static char text[65536];
    static acr_gen1_community s;
    strcpy(text, "# Community Arena list, made by the update build\n");
    entry(text, sizeof text, "K7QX-M2PD", 11, "ALPHA", k_good, "0");
    entry(text, sizeof text, "k7qxm2pd", 12, "DUPLICATE CODE", k_good, "");                  /* the same code again */
    entry(text, sizeof text, "AAAA-BBBB", 13, "NO SUCH PART", "0, 0, 0, 1, 0, 9, 0, -1, 0, 0, 3", "");
    entry(text, sizeof text, "CCCC-DDDD", 14, "TOO HEAVY", "0, 0, 0, 1, 0, 1, 0, -1, 0, 0, 4", "");
    entry(text, sizeof text, "EEEE-FFFF", 15, "TOO MANY OPTIONS", k_good, "0, 1, 2");          /* 3 slots, core has 2 */
    entry(text, sizeof text, "GGGG-HHHH", 16, "MODERN", k_good, "0, 13");                       /* SP-MODERN dropped */
    strcat(text, "code=BAD\nnot a build\n%%\n");
    EXPECT(acr_gen1_community_read(&s, text, &g_cat) == 2);
    EXPECT(s.count == 2 && s.dropped == 3 && s.logged == 3);
    EXPECT(!strcmp(s.log_code[0], "AAAA-BBBB") && s.log_why[0] == ACR_GEN1_COMMUNITY_NO_PART);
    EXPECT(!strcmp(s.log_code[1], "CCCC-DDDD") && s.log_why[1] == ACR_GEN1_COMMUNITY_ILLEGAL);
    EXPECT(!strcmp(s.log_code[2], "EEEE-FFFF") && (s.log_why[2] & ACR_GEN1_COMMUNITY_OPTIONS));
    EXPECT(!strcmp(s.e[0].code, "K7QX-M2PD") && !strcmp(s.e[0].b.ac_name, "ALPHA") && s.e[0].b.id == 11);
    EXPECT(!strcmp(s.e[1].code, "GGGG-HHHH"));

    /* no catalogue: no checks */
    EXPECT(acr_gen1_community_read(&s, text, NULL) == 5);

    /* the opponent */
    acr_gen1_community_read(&s, text, &g_cat);
    acr_gen1_rogue_foe f;
    acr_gen1_community_foe(&s, 1, &f);
    EXPECT(f.rank == 2 && f.entries == 3);
    EXPECT(!strcmp(f.ac, "MODERN") && !strcmp(f.pilot, "PILOT 16"));
    EXPECT(f.options == 0x0001);   /* SP-MODERN off */
    EXPECT(f.parts[ACR_GEN1_SLOT_LEGS] == 3 && f.parts[ACR_GEN1_SLOT_BACK_R] == ACR_GEN1_NO_PART);
    EXPECT(f.colours[0][0] == 63 && f.colours[0][1] == 23);   /* the core's paint, capped at 63 */
    EXPECT(f.prize_money == 0 && f.prize_part == 255);
    EXPECT(strstr(f.about, "GGGG-HHHH") != NULL);
    EXPECT(f.ai.preset == ACR_GEN1_AI_BALANCED && f.ai.rebel == 0 && !f.ai.rec.present);
    EXPECT(f.ai.brain == ACR_GEN1_BRAIN_UTILITY);   /* the hard AI (owner, 2026-12-01) */

    /* an empty or missing list */
    EXPECT(acr_gen1_community_read(&s, "", &g_cat) == 0 && s.count == 0);
    EXPECT(acr_gen1_community_read(&s, NULL, &g_cat) == 0);
    EXPECT(acr_gen1_community_read(&s, "# nothing yet\n", &g_cat) == 0);

    /* The rankings' lines from the relay (docs/RANKINGS.md): each entry's
     * rank and record; a code not in the list or a bad line is skipped;
     * an entry with no line is unranked (0). */
    strcpy(text, "#ranked 2026-12-03T17:40:00.000Z\n#rank gggg-hhhh 1 1 0 0\n#rank K7QX-M2PD 2 0 1 0\n"
                 "#rank ZZZZ-ZZZZ 3 0 2 0\n#rank K7QX-M2PD x\n");
    entry(text, sizeof text, "K7QX-M2PD", 11, "ALPHA", k_good, "0");
    entry(text, sizeof text, "GGGG-HHHH", 16, "MODERN", k_good, "");
    entry(text, sizeof text, "JJJJ-KKKK", 17, "NEWCOMER", k_good, "");
    EXPECT(acr_gen1_community_read(&s, text, &g_cat) == 3);
    EXPECT(s.ranked == 2 && !strcmp(s.ranked_at, "2026-12-03T17:40:00.000Z"));
    EXPECT(s.e[0].rank == 2 && s.e[0].wins == 0 && s.e[0].losses == 1);
    EXPECT(s.e[1].rank == 1 && s.e[1].wins == 1);
    EXPECT(s.e[2].rank == 0);   /* NEW */
    acr_gen1_community_read(&s, "", &g_cat);
    EXPECT(s.ranked == 0 && !s.ranked_at[0]);
}

static void test_cap(void) {
    static char text[400000];
    static acr_gen1_community s;
    text[0] = 0;
    for (int i = 0; i < 105; ++i) {
        char code[16];
        snprintf(code, sizeof code, "A%03dBBBB", i);
        entry(text, sizeof text, code, (unsigned)(100 + i), "X", k_good, "");
    }
    EXPECT(acr_gen1_community_read(&s, text, &g_cat) == ACR_GEN1_COMMUNITY_MAX);
    EXPECT(s.dropped == 5 && s.log_why[0] == ACR_GEN1_COMMUNITY_FULL);
    EXPECT(!strcmp(s.e[0].code, "A000-BBBB") && !strcmp(s.e[99].code, "A099-BBBB"));   /* newest first: the oldest go */
}

static void test_record(void) {
    static acr_gen1_community_record r, back;
    static acr_gen1_community s;
    memset(&r, 0, sizeof r);
    acr_gen1_community_book(&r, "K7QX-M2PD", 1);
    acr_gen1_community_book(&r, "K7QX-M2PD", 1);
    acr_gen1_community_book(&r, "AAAA-BBBB", 0);
    acr_gen1_community_book(&r, "OLD0-CODE", 1);
    EXPECT(r.challenges == 4 && r.wins == 3 && r.losses == 1 && r.beaten == 2);
    EXPECT(acr_gen1_community_beaten(&r, "K7QX-M2PD") && !acr_gen1_community_beaten(&r, "AAAA-BBBB"));
    char text[8192];
    acr_gen1_community_write(&r, text, sizeof text);
    EXPECT(acr_gen1_community_record_read(&back, text));
    EXPECT(back.challenges == 4 && back.wins == 3 && back.losses == 1 && back.beaten == 2);
    EXPECT(acr_gen1_community_beaten(&back, "OLD0-CODE"));
    /* a new list without OLD0-CODE: pruned */
    static char list[8192];
    list[0] = 0;
    entry(list, sizeof list, "K7QX-M2PD", 1, "A", k_good, "");
    acr_gen1_community_read(&s, list, &g_cat);
    acr_gen1_community_prune(&back, &s);
    EXPECT(back.beaten == 1 && acr_gen1_community_beaten(&back, "K7QX-M2PD"));
    EXPECT(!acr_gen1_community_record_read(&back, "") && back.beaten == 0 && back.wins == 0);
}

int main(void) {
    make_catalog();
    test_read();
    test_cap();
    test_record();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 community: all passed\n");
    return 0;
}
