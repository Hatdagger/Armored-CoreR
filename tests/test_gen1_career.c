/* The pilot career (acr_gen1_career.h): booking, titles, the log and the file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gen1/acr_gen1_career.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_career_entry entry(int kind, int won, int kills, int ap, int ms, const char *where, const char *what) {
    acr_career_entry e;
    memset(&e, 0, sizeof e);
    e.date = 20261217;
    e.kind = (uint8_t)kind;
    e.won = (uint8_t)won;
    e.kills = (uint16_t)kills;
    e.ap_pct = (uint8_t)ap;
    e.time_ms = ms;
    snprintf(e.where, sizeof e.where, "%s", where);
    snprintf(e.what, sizeof e.what, "%s", what);
    return e;
}

static int title_named(const char *name) {
    for (int t = 0; t < acr_career_titles(); ++t)
        if (!strcmp(acr_career_title_name(t), name)) return t;
    return -1;
}

static void test_titles_table(void) {
    EXPECT(acr_career_titles() <= 32);
    for (int t = 0; t < acr_career_titles(); ++t) {
        EXPECT(strlen(acr_career_title_name(t)) <= 16);   /* the record page's big title line */
        EXPECT(strlen(acr_career_title_about(t)) <= 40);
        for (const char *s = acr_career_title_about(t); *s; ++s) EXPECT(!(*s >= 'a' && *s <= 'z'));   /* caps font */
    }
    acr_career c;
    acr_career_new(&c);
    EXPECT(acr_career_earned(&c) == 1u);          /* ROOKIE RAVEN only */
    EXPECT(acr_career_shown_title(&c) == 0);
}

static void test_booking(void) {
    acr_career c;
    acr_career_new(&c);
    acr_career_entry e = entry(ACR_CAREER_MISSION, 1, 22, 97, 80000, "C23", "DUNE GANG");
    const uint32_t got = acr_career_add(&c, &e, ACR_CAREER_F_DESERT);
    const int army = title_named("ONE-MAN ARMY"), fast = title_named("SPEED DEMON");
    EXPECT(army > 0 && fast > 0);
    EXPECT(got >> army & 1u);
    EXPECT(got >> fast & 1u);
    EXPECT(!(got & 1u));                          /* the rookie title is never announced */
    EXPECT(c.latest >= 0 && (got >> c.latest & 1u));
    acr_career_announced(&c, got);
    EXPECT(c.sorties[0] == 1 && c.wins[0] == 1 && c.kills == 22 && c.flawless == 1 && c.desert_wins == 1);
    EXPECT(c.streak == 1 && c.fastest_ms == 80000 && c.first_date == 20261217);

    /* two more desert wins: DESERT FOX, announced once */
    for (int i = 0; i < 2; ++i) { e = entry(ACR_CAREER_MISSION, 1, 3, 50, 200000, "C38", "DUNE WAR"); acr_career_add(&c, &e, ACR_CAREER_F_DESERT); }
    const int fox = title_named("DESERT FOX");
    EXPECT(acr_career_earned(&c) >> fox & 1u);
    EXPECT(c.latest == fox);

    /* a loss breaks the streak; arena wins count as ACs downed */
    e = entry(ACR_CAREER_ARENA, 0, 0, 0, 0, "MoA ARENA", "NINE-BALL");
    acr_career_add(&c, &e, 0);
    EXPECT(c.streak == 0 && c.best_streak == 3);
    e = entry(ACR_CAREER_ARENA, 1, 1, 5, 0, "MoA ARENA", "NINE-BALL");
    const uint32_t king = acr_career_add(&c, &e, ACR_CAREER_F_TOP_RANK);
    EXPECT(king >> title_named("ARENA KING") & 1u);
    EXPECT(king >> title_named("LAST STAND") & 1u);
    EXPECT(c.ac_kills == 1 && c.n == 5);
    EXPECT(!strcmp(c.log[0].what, "NINE-BALL"));

    /* grades arrive after the booking */
    acr_career_grade(&c, "C38", 'S');
    EXPECT(c.s_grades == 1 && c.log[2].grade == 'S');
    acr_career_grade(&c, "C38", 'A');
    EXPECT(c.s_grades == 0);

    /* wearing an earned title; one not earned is ignored */
    c.worn = fox;
    EXPECT(acr_career_shown_title(&c) == fox);
    c.worn = title_named("LIFER");
    EXPECT(acr_career_shown_title(&c) == c.latest);

    /* the log keeps the newest ACR_CAREER_LOG */
    for (int i = 0; i < ACR_CAREER_LOG + 5; ++i) { e = entry(ACR_CAREER_ROGUE, i & 1, 1, 50, 1000, "ROGUE", "X"); acr_career_add(&c, &e, 0); }
    EXPECT(c.n == ACR_CAREER_LOG);
}

static void test_file(void) {
    acr_career c, d;
    acr_career_new(&c);
    acr_career_entry e = entry(ACR_CAREER_MISSION, 1, 7, 64, 123456, "C12", "MOAT\tFORTRESS");
    acr_career_add(&c, &e, ACR_CAREER_F_BONUS);
    e = entry(ACR_CAREER_ROGUE, 0, 0, 0, 5000, "ROGUE ARENA", "ZINC");
    e.coop = 1;
    acr_career_add(&c, &e, 0);
    acr_career_grade(&c, "C12", 'S');
    c.worn = 0;
    char *buf = malloc(64 * 1024);
    acr_career_write(&c, buf, 64 * 1024);
    EXPECT(acr_career_read(&d, buf) == 1);
    EXPECT(d.n == 2 && d.kills == 7 && d.bonus_wins == 1 && d.s_grades == 1 && d.worn == 0);
    EXPECT(d.flown_ms == c.flown_ms && d.fastest_ms == 123456);
    EXPECT(!strcmp(d.log[0].what, "ZINC") && d.log[0].coop == 1 && d.log[0].kind == ACR_CAREER_ROGUE);
    EXPECT(!strcmp(d.log[1].what, "MOAT FORTRESS") && d.log[1].grade == 'S' && d.log[1].ap_pct == 64);
    EXPECT(!strcmp(d.log[1].where, "C12") && d.log[1].time_ms == 123456);
    EXPECT(acr_career_read(&d, "nonsense") == 0 && d.n == 0);
    /* a short buffer is cut, never overrun */
    char small[40];
    const size_t n = acr_career_write(&c, small, sizeof small);
    EXPECT(n < sizeof small && small[n] == 0);
    free(buf);
}

int main(void) {
    test_titles_table();
    test_booking();
    test_file();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("career: all good\n");
    return 0;
}
