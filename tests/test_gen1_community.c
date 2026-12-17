/* The Community Arena list (acr_gen1_community.c): reading the relay's list,
 * the checks, the opponent made from an entry, and your record. Made-up
 * parts only (no game data in the repo). */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_community.h"
#include "acr_gen1_compile.h"
#include "acr_gen1_rank_news.h"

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
    EXPECT(strstr(f.about, "GGGG-HHHH") == NULL && strstr(f.about, "CODE") == NULL);   /* no share codes in the arena (2026-12-03) */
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

/* AI pilot entries (ACRARENA, 2026-12-03): written and read back; in the
 * list beside older shared builds; flown by their own pilot; an older game
 * still reads the build. The written entry is also the relay's test
 * fixture (relay/fixtures/arena-entry.txt): the test fails if they differ,
 * so the relay is tested against what the game sends. */
static void test_arena_entry(const char *fixture) {
    static acr_gen1_arena_entry e, back;
    memset(&e, 0, sizeof e);
    static char list[8192];
    list[0] = 0;
    entry(list, sizeof list, "K7QX-M2PD", 42, "PILOT AC", k_good, "0");
    static acr_gen1_community s;
    EXPECT(acr_gen1_community_read(&s, list, &g_cat) == 1);
    e.b = s.e[0].b;
    const uint8_t mid[6] = { 50, 50, 50, 50, 50, 50 };
    acr_gen1_pilot_from_sliders(&e.pilot, mid, 50);
    e.pilot.dist = 3300; e.pilot.waste = 15; e.pilot.open_ms = 1500; e.pilot.open_move = 1;
    e.pilot.weapon[ACR_GEN1_PILOT_W_HAND] = (acr_gen1_pilot_weapon){ 1, 1, 2600, 12, 75 };
    e.fights = 12;
    e.rules = 35;
    {   /* its written profile: sample 1 (the default) */
        acr_gen1_profile_pick pk[ACR_GEN1_PROFILE_SAMPLES];
        acr_gen1_profile_samples(&e.pilot, pk);
        e.phrase_format = ACR_GEN1_ARENA_PHRASE_FORMAT;
        e.phrases = pk[0].n;
        memcpy(e.phrase, pk[0].phrase, sizeof e.phrase);
    }
    e.nstage = 2;   /* the stages it has fight data for (2026-12-05) */
    e.stage[0] = 27;
    e.stage[1] = 74;
    static char text[8192];
    const size_t n = acr_gen1_arena_entry_write(&e, "0123456789abcdef", text, sizeof text);
    EXPECT(n > 0 && n < sizeof text);
    EXPECT(!strncmp(text, "ACRARENA 1\nplayer     = \"0123456789abcdef\"\n", 41));
    EXPECT(strstr(text, "fights = 12\n") && strstr(text, "phrase_format = 1\n") && strstr(text, "[pilot]\nformat = 1\n"));
    EXPECT(strstr(text, "phrases = [7, 70]\n"));   /* long range; opens on the attack */
    EXPECT(strstr(text, "phrases = [7, 70]\nstages = [27, 74]\n[pilot]\n"));
    EXPECT(strstr(text, "ACRBUILD 1\n") && strstr(text, "dist = 3300\n"));
    {   /* one player line only (the build's own is left out) */
        int players = 0;
        for (const char *c = text; (c = strstr(c, "player")) != NULL; ++c) players += c == text || c[-1] == '\n';
        EXPECT(players == 1);
    }
    EXPECT(acr_gen1_arena_entry_read(text, &back));
    EXPECT(back.fights == 12 && back.rules == 35 && back.phrases == 2 && back.phrase_format == 1);
    EXPECT(back.phrase[0] == 7 && back.phrase[1] == 70);
    EXPECT(back.nstage == 2 && back.stage[0] == 27 && back.stage[1] == 74);
    EXPECT(acr_gen1_arena_stage_ok(back.stage, back.nstage, 74) && !acr_gen1_arena_stage_ok(back.stage, back.nstage, 30));
    EXPECT(acr_gen1_arena_stage_ok(back.stage, 0, 30));   /* no list: any stage */
    {   /* repeats and ids past the limit are skipped; no line = any stage */
        static char st[8192];
        strcpy(st, text);
        char *sl = strstr(st, "stages = [27, 74]");
        memcpy(sl, "stages = [27, 27]", 17);
        EXPECT(acr_gen1_arena_entry_read(st, &back) && back.nstage == 1 && back.stage[0] == 27);
        strcpy(st, text);
        sl = strstr(st, "stages = [27, 74]\n");
        memmove(sl, sl + 18, strlen(sl + 18) + 1);
        EXPECT(acr_gen1_arena_entry_read(st, &back) && back.nstage == 0);
        EXPECT(acr_gen1_arena_entry_read(text, &back));   /* (back as written, for what follows) */
    }
    EXPECT(!memcmp(&back.pilot, &e.pilot, sizeof back.pilot));
    EXPECT(back.b.id == 42 && !strcmp(back.b.ac_name, "PILOT AC") && !memcmp(back.b.fitted, e.b.fitted, sizeof e.b.fitted));
    EXPECT(!acr_gen1_arena_entry_read("ACRARENA 2\n", &back));
    {
        static char bad[8192];
        strcpy(bad, text);
        char *pf = strstr(bad, "pilot_format = 1");
        pf[15] = '7';
        EXPECT(!acr_gen1_arena_entry_read(bad, &back));   /* a pilot format this game doesn't know */
    }
    if (fixture) {   /* the relay's fixture: the same text, player id and all */
        FILE *f = fopen(fixture, "rb");
        static char fx[8192];
        size_t fn = f ? fread(fx, 1, sizeof fx - 1, f) : 0;
        if (f) fclose(f);
        fx[fn] = 0;
        {   /* a Windows checkout gives the file CR LF line ends: compare the text, not them */
            size_t o = 0;
            for (size_t i = 0; i < fn; ++i) if (fx[i] != '\r') fx[o++] = fx[i];
            fx[o] = 0;
            fn = o;
        }
        if (fn != n || memcmp(fx, text, n)) {
            printf("relay fixture %s differs from what the game writes; the game writes:\n%s", fixture, text);
            ++failures;
        }
    }

    /* In the list (as the relay sends it: code first, no player line). */
    static char rl[16384];
    rl[0] = 0;
    entry(rl, sizeof rl, "AAAA-BBBB", 7, "OLD BUILD", k_good, "");
    {
        size_t at = strlen(rl);
        at += (size_t)snprintf(rl + at, sizeof rl - at, "code=PPPP-QQQQ\n");
        for (const char *l = text; *l;) {
            const char *eol = strchr(l, '\n');
            const size_t len = eol ? (size_t)(eol - l) + 1 : strlen(l);
            if (strncmp(l, "player", 6) && at + len < sizeof rl) { memcpy(rl + at, l, len); at += len; rl[at] = 0; }
            l += len;
        }
        snprintf(rl + at, sizeof rl - at, "%%%%\n");
    }
    EXPECT(acr_gen1_community_read(&s, rl, &g_cat) == 2);
    EXPECT(!s.e[0].pilot.present && !s.e[0].ai_entry && s.e[0].fights == 0);
    EXPECT(s.e[1].pilot.present && s.e[1].ai_entry && s.e[1].fights == 12 && s.e[1].pilot.dist == 3300);
    EXPECT(!strcmp(s.e[1].b.ac_name, "PILOT AC"));
    EXPECT(s.e[0].nstage == 0 && s.e[1].nstage == 2 && s.e[1].stage[0] == 27 && s.e[1].stage[1] == 74);   /* challenges: only its stages */
    EXPECT(s.e[0].fp != s.e[1].fp);
    acr_gen1_rogue_foe f0, f1;
    acr_gen1_community_foe(&s, 0, &f0);
    acr_gen1_community_foe(&s, 1, &f1);
    EXPECT(!f0.ai.pilot.present && !strcmp(f0.about, "A PLAYER'S AC FROM THE COMMUNITY, FLOWN BY THE HARD AI."));   /* no share code */
    EXPECT(f1.ai.pilot.present && f1.ai.pilot.dist == 3300 && f1.ai.brain == ACR_GEN1_BRAIN_UTILITY);
    EXPECT(s.e[1].profile.n == 2);
    EXPECT(!strcmp(f1.about, "A LONG-RANGE SPECIALIST WHO STRIKES FROM AFAR. CHARGES IN FROM THE FIRST SECOND."));
    {   /* picks the pilot doesn't have (close range, at 3300): the plain line */
        static acr_gen1_community s4;
        static char rl4[16384];
        strcpy(rl4, rl);
        char *ph = strstr(rl4, "phrases = [7, 70]");
        ph[11] = '1';
        EXPECT(acr_gen1_community_read(&s4, rl4, &g_cat) == 2 && s4.e[1].profile.n == 0);
        acr_gen1_rogue_foe f4;
        acr_gen1_community_foe(&s4, 1, &f4);
        EXPECT(strstr(f4.about, "12 OF THEIR FIGHTS") != NULL);
        strcpy(rl4, rl);   /* an older phrase format: the plain line too */
        ph = strstr(rl4, "phrase_format = 1");
        ph[16] = '0';
        EXPECT(acr_gen1_community_read(&s4, rl4, &g_cat) == 2 && s4.e[1].profile.n == 0);
    }
    {   /* the same entry with one number changed: another fingerprint */
        static acr_gen1_community s2;
        static char rl2[16384];
        strcpy(rl2, rl);
        char *d = strstr(rl2, "dist = 3300");
        d[8] = '4';
        EXPECT(acr_gen1_community_read(&s2, rl2, &g_cat) == 2);
        EXPECT(s2.e[1].fp != s.e[1].fp && s2.e[0].fp == s.e[0].fp && s2.e[1].pilot.dist == 3400);
    }
    {   /* an entry whose pilot this game can't read: still in, balanced pilot */
        static acr_gen1_community s3;
        static char rl3[16384];
        strcpy(rl3, rl);
        char *pf = strstr(rl3, "pilot_format = 1");
        pf[15] = '9';
        EXPECT(acr_gen1_community_read(&s3, rl3, &g_cat) == 2);
        EXPECT(s3.e[1].ai_entry && !s3.e[1].pilot.present);
    }
    EXPECT(s.e[0].emblem_pic == 0 && s.e[1].emblem_pic == 0);   /* no picture */
    {   /* ghost pilots (2026-12-16): the picture goes up as emblem_picture, the
         * list names it by its check in emblem_pic's place */
        static acr_gen1_arena_entry ep;
        ep = e;
        ep.emblem_b64 = "RVcBAAAAAA==";
        static char up[8192];
        const size_t un = acr_gen1_arena_entry_write(&ep, "0123456789abcdef", up, sizeof up);
        EXPECT(un > n && strstr(up, "stages = [27, 74]\nemblem_picture = \"RVcBAAAAAA==\"\n[pilot]\n"));
        EXPECT(acr_gen1_arena_entry_read(up, &back) && back.emblem_pic == 0 && back.fights == 12);   /* (not the list's line) */
        static acr_gen1_community s5;
        static char rl5[16384];
        strcpy(rl5, rl);
        char *st = strstr(rl5, "stages = [27, 74]\n") + 18;
        memmove(st + 24, st, strlen(st) + 1);
        memcpy(st, "emblem_pic = \"00c0ffee\"\n", 24);
        EXPECT(acr_gen1_community_read(&s5, rl5, &g_cat) == 2);
        EXPECT(s5.e[1].emblem_pic == 0xc0ffeeu && s5.e[0].emblem_pic == 0 && s5.e[1].pilot.dist == 3300);
    }
}

/* Live rankings (2026-12-16, docs/RANKINGS.md): the "#bout" lines and the
 * COMMUNITY ARENA notice made from two lists. */
static void test_news(void) {
    static char text[65536];
    static acr_gen1_community s;
    static acr_gen1_rank_snap snap, back;
    static char buf[8192];
    acr_gen1_rank_mine mine;
    acr_gen1_rank_news n;
    memset(&mine, 0, sizeof mine);

    /* first list: A #1, B #2, C #3 (mine) */
    strcpy(text, "#ranked 2026-12-16T10:00:00.000Z\n#rank AAAA-AAAA 1 2 0 0\n#rank BBBB-BBBB 2 1 1 0\n#rank CCCC-CCCC 3 0 2 0\n");
    entry(text, sizeof text, "AAAA-AAAA", 1, "ALPHA", k_good, "");
    entry(text, sizeof text, "BBBB-BBBB", 2, "BRAVO", k_good, "");
    entry(text, sizeof text, "CCCC-CCCC", 3, "CHARLIE", k_good, "");
    EXPECT(acr_gen1_community_read(&s, text, &g_cat) == 3 && s.nbout == 0);
    EXPECT(acr_gen1_rank_mine_add(&mine, "cccc-cccc") && !acr_gen1_rank_mine_add(&mine, "CCCCCCCC") && mine.n == 1);

    /* never looked: RANKINGS ARE LIVE, your place, no NEW MAIL pop-up */
    memset(&snap, 0, sizeof snap);
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 1);
    EXPECT(!strcmp(n.subject, "RANKINGS ARE LIVE") && !n.about_you);
    EXPECT(strstr(n.body, "YOUR CHARLIE STANDS AT #3 (0-2-0)") && strstr(n.body, " #1 ALPHA (PILOT 1)"));
    acr_gen1_rank_snap_take(&snap, &s);
    EXPECT(snap.n == 3 && acr_gen1_rank_snap_rank(&snap, "BBBB-BBBB") == 2);

    /* the file round trip */
    acr_gen1_rank_snap_write(&snap, buf, sizeof buf);
    acr_gen1_rank_snap_read(&back, buf);
    EXPECT(back.n == 3 && !strcmp(back.at, snap.at) && acr_gen1_rank_snap_rank(&back, "CCCC-CCCC") == 3);
    acr_gen1_rank_mine_write(&mine, buf, sizeof buf);
    acr_gen1_rank_mine m2;
    acr_gen1_rank_mine_read(&m2, buf);
    EXPECT(m2.n == 1 && acr_gen1_rank_mine_has(&m2, "CCCC-CCCC"));

    /* the same ranks again (the ranker ran with nothing new): no notice */
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 0);

    /* D arrives and takes #1; C wins its new fight and A drops. Bouts name
     * builds in the list only (ZZZZ-ZZZZ is not). */
    strcpy(text, "#ranked 2026-12-16T12:00:00.000Z\n#rank DDDD-DDDD 1 3 0 0\n#rank AAAA-AAAA 2 2 1 0\n"
                 "#rank CCCC-CCCC 3 1 2 0\n#rank BBBB-BBBB 4 1 2 0\n"
                 "#bout DDDD-DDDD AAAA-AAAA 3 1 0\n#bout cccc-cccc DDDD-DDDD 0 3 0\n#bout ZZZZ-ZZZZ AAAA-AAAA 3 0 0\n"
                 "#bout BBBB-BBBB CCCC-CCCC 2 2 1\n");
    entry(text, sizeof text, "DDDD-DDDD", 4, "DELTA", k_good, "");
    entry(text, sizeof text, "AAAA-AAAA", 1, "ALPHA", k_good, "");
    entry(text, sizeof text, "BBBB-BBBB", 2, "BRAVO", k_good, "");
    entry(text, sizeof text, "CCCC-CCCC", 3, "CHARLIE", k_good, "");
    EXPECT(acr_gen1_community_read(&s, text, &g_cat) == 4);
    EXPECT(s.nbout == 3 && !strcmp(s.bout[1].a, "CCCC-CCCC") && s.bout[1].wins_b == 3 && s.bout[2].draws == 1);
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 1);
    EXPECT(!strcmp(n.subject, "RANKINGS UPDATE") && !n.about_you);   /* C held #3 */
    EXPECT(strstr(n.body, "YOUR CHARLIE HOLDS #3 (1-2-0)"));
    EXPECT(strstr(n.body, " #1 DELTA (PILOT 4)  NEW") && strstr(n.body, " #2 ALPHA (PILOT 1)  DOWN"));
    EXPECT(strstr(n.body, "NEW: DELTA PLACED #1") && strstr(n.body, "BRAVO DOWN 2 TO #4"));
    EXPECT(strstr(n.body, "DELTA BEAT ALPHA 3-1") && strstr(n.body, "DELTA BEAT CHARLIE 3-0") &&
           strstr(n.body, "BRAVO AND CHARLIE DREW 2-2"));
    acr_gen1_rank_snap_take(&snap, &s);

    /* B passes C: B took your #3 spot, and the NEW MAIL pop-up */
    strcpy(text, "#ranked 2026-12-16T14:00:00.000Z\n#rank DDDD-DDDD 1 3 0 0\n#rank AAAA-AAAA 2 2 1 0\n"
                 "#rank BBBB-BBBB 3 2 2 0\n#rank CCCC-CCCC 5 1 3 0\n");
    entry(text, sizeof text, "DDDD-DDDD", 4, "DELTA", k_good, "");
    entry(text, sizeof text, "AAAA-AAAA", 1, "ALPHA", k_good, "");
    entry(text, sizeof text, "BBBB-BBBB", 2, "BRAVO", k_good, "");
    entry(text, sizeof text, "CCCC-CCCC", 3, "CHARLIE", k_good, "");
    acr_gen1_community_read(&s, text, &g_cat);
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 1);
    EXPECT(!strcmp(n.subject, "RANKINGS: YOU LOST #3") && n.about_you);
    EXPECT(strstr(n.body, "PILOT 2 IN BRAVO TOOK YOUR #3 SPOT. YOUR CHARLIE IS NOW #5 (1-3-0)."));
    acr_gen1_rank_snap_take(&snap, &s);

    /* and back up */
    strcpy(text, "#ranked 2026-12-16T16:00:00.000Z\n#rank CCCC-CCCC 1 4 0 0\n");
    entry(text, sizeof text, "CCCC-CCCC", 3, "CHARLIE", k_good, "");
    acr_gen1_community_read(&s, text, &g_cat);
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 1);
    EXPECT(!strcmp(n.subject, "RANKINGS: YOU'RE UP TO #1") && n.about_you && strstr(n.body, "CLIMBED FROM #5 TO #1"));

    /* no ranks in the list: nothing */
    acr_gen1_community_read(&s, "", &g_cat);
    EXPECT(acr_gen1_rank_news_make(&snap, &s, &mine, &n) == 0);
}

int main(int argc, char **argv) {
    make_catalog();
    test_read();
    test_cap();
    test_record();
    test_arena_entry(argc > 1 ? argv[1] : NULL);
    test_news();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 community: all passed\n");
    return 0;
}
