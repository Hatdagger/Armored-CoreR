/* Master of Arena's story flow (src/gen1/acr_gen1_moa_flow.c). The windows
 * below are the disc's stock ones as the research notes list them
 * (docs/research/recomp/mapping/missions.md "Stock per-slot values"). */
#include "../src/gen1/acr_gen1_moa_flow.h"
#include "../src/gen1/acr_gen1_missions.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const int8_t k_win[20][2] = {
    { 0, 1 }, { 5, 12 }, { 1, 3 }, { 9, 12 }, { 1, 3 }, { 5, 12 }, { 8, 8 }, { 2, 3 }, { 4, 4 }, { 13, 13 },
    { 9, 12 }, { 4, 4 }, { 17, 17 }, { 2, 3 }, { 4, 4 }, { 9, 12 }, { 19, 19 }, { 15, 15 }, { 21, 21 }, { -1, -1 },
};

static void tables(acr_gen1_moa_tables *t) {
    memset(t, 0, sizeof *t);
    memcpy(t->window, k_win, sizeof k_win);
    memset(t->mail_kind, 255, sizeof t->mail_kind);
    static const uint8_t ch[20] = { 0, 1, 4, 5, 5, 8, 9, 9, 13, 14, 15, 16, 16, 17, 18, 19, 19, 20, 21, 21 };
    for (int k = 0; k < 20; ++k) { t->mail_kind[k] = 0; t->mail_value[k] = ch[k]; }
}

static int offered_count(const acr_gen1_moa_story *s, const acr_gen1_moa_tables *t, const acr_gen1_moa_marks m) {
    int n = 0;
    for (int i = 0; i < 20; ++i) n += acr_gen1_moa_offered(s, t, m, i);
    return n;
}

int main(void) {
    acr_gen1_moa_tables t;
    tables(&t);
    acr_gen1_moa_story s;
    acr_gen1_moa_marks m;
    memset(m, 0, sizeof m);
    acr_gen1_moa_story_new(&s);

    /* chapter 0: only Eliminate Fugitive */
    CHECK(offered_count(&s, &t, m) == 1 && acr_gen1_moa_offered(&s, &t, m, 0));
    /* the Final Mission is never on the list before the end */
    for (int c = 0; c < 23; ++c) { s.chapter = (int8_t)c; CHECK(!acr_gen1_moa_offered(&s, &t, m, 19)); }
    /* chapter 8: only Assist Marine Lab, though 5-12 windows cover 8 */
    s.chapter = 8;
    CHECK(offered_count(&s, &t, m) == 1 && acr_gen1_moa_offered(&s, &t, m, 6));
    /* completed missions leave the list; failed ones stay */
    s.chapter = 1;
    CHECK(acr_gen1_moa_offered(&s, &t, m, 2));
    m[2] = 4; CHECK(acr_gen1_moa_offered(&s, &t, m, 2));
    m[2] = 2; CHECK(!acr_gen1_moa_offered(&s, &t, m, 2));
    memset(m, 0, sizeof m);

    /* a win: chapter + 1, points + 4; chapter 5 pays the gift */
    acr_gen1_moa_gift g;
    acr_gen1_moa_story_new(&s);
    s.chapter = 4;
    acr_gen1_moa_after_mission(&s, 1, 0, &g);
    CHECK(s.chapter == 5 && s.points == 4 && g.credits == 50000 && g.owned_part == 247);
    acr_gen1_moa_after_mission(&s, 0, 0, &g);
    CHECK(s.chapter == 5 && s.points == 4 && g.credits == 0 && g.owned_part == -1);
    /* 32 points in chapters 5-7 jump to 8 */
    s.chapter = 6; s.points = 28;
    acr_gen1_moa_after_mission(&s, 1, 0, &g);
    CHECK(s.chapter == 8 && s.points == 32);
    /* 54 points in 9-12 jump to 13; reaching 14 by a win pays the second gift */
    s.chapter = 10; s.points = 50;
    acr_gen1_moa_after_mission(&s, 1, 0, &g);
    CHECK(s.chapter == 13);
    acr_gen1_moa_after_mission(&s, 1, 30, &g);
    CHECK(s.chapter == 14 && g.credits == 50000 && g.owned_part == 241);
    /* chapter 14 waits for main-arena rank 10 or better */
    CHECK(!acr_gen1_moa_after_arena(&s, 11, 0) && s.chapter == 14);
    CHECK(acr_gen1_moa_after_arena(&s, 9, 0) && s.chapter == 15);
    /* a failed mission still runs the gate (rank already good) */
    s.chapter = 16;
    acr_gen1_moa_after_mission(&s, 0, 3, &g);
    CHECK(s.chapter == 17);
    CHECK(!acr_gen1_moa_after_arena(&s, 0, 0));   /* not on the ladder */

    /* arena first wins: +2 points each, and the 32-point jump can come from the arena */
    s.chapter = 7; s.points = 28;
    CHECK(!acr_gen1_moa_after_arena(&s, 40, 1) && s.points == 30);
    CHECK(!acr_gen1_moa_after_arena(&s, 40, 0) && s.points == 30);   /* a rematch: nothing */
    CHECK(acr_gen1_moa_after_arena(&s, 39, 1) && s.points == 32 && s.chapter == 8);

    /* 18 won -> 19 at once; no report for 18 or 19 */
    CHECK(acr_gen1_moa_chain(18, 1) == 19 && acr_gen1_moa_chain(18, 0) == -1 && acr_gen1_moa_chain(5, 1) == -1);
    CHECK(acr_gen1_moa_has_report(17) && !acr_gen1_moa_has_report(18) && !acr_gen1_moa_has_report(19));
    /* the end: 18 completed (the Final Mission's win is booked on it) */
    acr_gen1_moa_story_new(&s);
    s.chapter = 21;
    CHECK(!acr_gen1_moa_ending_due(&s, m));
    m[18] = 2;
    CHECK(acr_gen1_moa_ending_due(&s, m));
    acr_gen1_moa_finish(&s);
    CHECK(!acr_gen1_moa_ending_due(&s, m));
    /* after the end everything is offered, and nothing moves any more */
    CHECK(offered_count(&s, &t, m) == 20);
    acr_gen1_moa_after_mission(&s, 1, 1, &g);
    CHECK(s.chapter == 21 && g.credits == 0);

    /* mail: chapter mail arrives once, in order; the list is newest first */
    acr_gen1_moa_story_new(&s);
    memset(m, 0, sizeof m);
    int out[32];
    CHECK(acr_gen1_moa_mail_deliver(&s, &t, m, out, 32) == 1 && out[0] == 0);
    CHECK(acr_gen1_moa_mail_deliver(&s, &t, m, out, 32) == 0);
    s.chapter = 5;
    CHECK(acr_gen1_moa_mail_deliver(&s, &t, m, out, 32) == 4 && out[0] == 1 && out[3] == 4);
    CHECK(s.mails == 5);
    CHECK(acr_gen1_moa_mail_list(&s, out, 32) == 5 && out[0] == 4 && out[4] == 0);
    /* kinds 1 / 2: completed / played */
    t.mail_kind[20] = 1; t.mail_value[20] = 3;
    t.mail_kind[21] = 2; t.mail_value[21] = 3;
    m[3] = 4;
    CHECK(acr_gen1_moa_mail_deliver(&s, &t, m, out, 32) == 1 && out[0] == 21);
    m[3] = 2;
    CHECK(acr_gen1_moa_mail_deliver(&s, &t, m, out, 32) == 1 && out[0] == 20);

    /* the save keeps the story */
    {
        static acr_gen1_mission_record a, b;
        memset(&a, 0, sizeof a);
        a.moa.chapter = 14; a.moa.points = 52; a.moa.finished = 1; a.moa.mails = 3;
        a.moa.mail[0] = 1 | 2; a.moa.mail[9] = 1 | (2 << 2); a.moa.mail[31] = 1 | (1 << 2);
        acr_gen1_mission_book(&a, "MOA-18", 1);
        static char text[4096];
        acr_gen1_mission_record_write(&a, text, sizeof text);
        acr_gen1_mission_record_read(&b, text);
        CHECK(b.moa.chapter == 14 && b.moa.points == 52 && b.moa.finished == 1 && b.moa.mails == 3);
        CHECK(!memcmp(a.moa.mail, b.moa.mail, sizeof a.moa.mail));
        acr_gen1_moa_marks mk;
        acr_gen1_moa_marks_of(&b, mk);
        CHECK(mk[18] == 2 && mk[0] == 0);
        /* an older save without the keys starts the story at chapter 0 */
        acr_gen1_mission_record_read(&b, "[missions]\nsorties = 3\n");
        CHECK(b.moa.chapter == 0 && b.moa.mails == 0 && b.sorties == 3);
    }
    /* the import: chapter windows and mail */
    {
        static acr_gen1_mission_list l;
        acr_gen1_missions_build(&l, "[[mission]]\nslot     = 6\nname     = \"X\"\noffered  = [8, 8]   # c\n"
                                    "[[mission]]\nslot     = 19\nname     = \"Y\"\noffered  = []   # none\n");
        acr_gen1_moa_tables tt;
        acr_gen1_moa_windows(&l, &tt);
        CHECK(tt.window[6][0] == 8 && tt.window[6][1] == 8 && tt.window[19][0] == -1 && tt.window[0][0] == -1);
        static acr_gen1_moa_mail mails[32];
        const int n = acr_gen1_moa_mail_read("[[mail]]\nindex    = 3\nkind     = 0\nvalue    = 5\nsender   = \"PROGTECH\"\n"
                                             "subject  = \"Arena Registration\"\nbody     = \"Good day.\\nGift.\"\npictures = 1\n",
                                             &tt, mails);
        CHECK(n == 1 && tt.mail_kind[3] == 0 && tt.mail_value[3] == 5 && tt.mail_kind[0] == 255);
        CHECK(!strcmp(mails[3].sender, "PROGTECH") && !strcmp(mails[3].body, "Good day.\nGift.") && mails[3].pictures == 1);
    }

    /* a save from before the story: Eliminate Fugitive was won on the old open
     * list, so chapter 0 would offer nothing and nothing could move it on */
    {
        static acr_gen1_mission_record r;
        static char buf[2048];
        const char *old_save = "[missions]\nsorties = 5\nsuccess = 4\nfailure = 1\n"
                               "completed = [\"MOA-00\", \"MOA-15\", \"PP-03\"]\nfailed = [\"MOA-02\", \"PP-04\"]\n";
        acr_gen1_mission_record_read(&r, old_save);
        CHECK(r.before_story == 1);
        acr_gen1_moa_marks mk;
        acr_gen1_moa_marks_of(&r, mk);
        CHECK(offered_count(&r.moa, &t, mk) == 0);                  /* the stuck state */
        CHECK(acr_gen1_moa_adopt(&r, 0) == 1 && r.before_story == 0);
        acr_gen1_moa_marks_of(&r, mk);
        CHECK(offered_count(&r.moa, &t, mk) == 1 && acr_gen1_moa_offered(&r.moa, &t, mk, 0));   /* the story's start */
        CHECK(acr_gen1_mission_flags(&r, "MOA-00") == ACR_GEN1_MISSION_BEFORE_BIT);
        CHECK(acr_gen1_mission_flags(&r, "MOA-15") == ACR_GEN1_MISSION_BEFORE_BIT);
        CHECK(acr_gen1_mission_flags(&r, "MOA-02") == 0);          /* a failed mark just goes */
        CHECK(acr_gen1_mission_flags(&r, "PP-03") == ACR_GEN1_MISSION_DONE_BIT);     /* other games: untouched */
        CHECK(acr_gen1_mission_flags(&r, "PP-04") == ACR_GEN1_MISSION_FAILED_BIT);
        CHECK(r.sorties == 5 && r.successes == 4 && r.failures == 1 && r.moa.chapter == 0 && !r.moa.finished);
        CHECK(acr_gen1_moa_adopt(&r, 0) == 0);                      /* once */
        /* written and read back: no longer "before the story", the old wins kept aside */
        const size_t len = acr_gen1_mission_record_write(&r, buf, sizeof buf);
        CHECK(len > 0 && len < sizeof buf && strstr(buf, "moa_before   = [\"MOA-00\", \"MOA-15\"]"));
        static acr_gen1_mission_record back;
        acr_gen1_mission_record_read(&back, buf);
        CHECK(back.before_story == 0 && acr_gen1_moa_adopt(&back, 0) == 0);
        CHECK(acr_gen1_mission_flags(&back, "MOA-00") == ACR_GEN1_MISSION_BEFORE_BIT);
        CHECK(acr_gen1_mission_flags(&back, "PP-03") == ACR_GEN1_MISSION_DONE_BIT);
        /* won again in the story: completed, and still on record as won before */
        acr_gen1_mission_book(&back, "MOA-00", 1);
        CHECK(acr_gen1_mission_flags(&back, "MOA-00") == (ACR_GEN1_MISSION_BEFORE_BIT | ACR_GEN1_MISSION_DONE_BIT));

        /* that save's game was finished: the story is finished, marks stay, everything listed */
        acr_gen1_mission_record_read(&r, old_save);
        CHECK(acr_gen1_moa_adopt(&r, 1) == 1 && r.moa.finished == 1);
        CHECK(acr_gen1_mission_flags(&r, "MOA-00") == ACR_GEN1_MISSION_DONE_BIT);
        acr_gen1_moa_marks_of(&r, mk);
        CHECK(offered_count(&r.moa, &t, mk) == 20);

        /* an old save with no Master of Arena results: nothing to change */
        acr_gen1_mission_record_read(&r, "[missions]\nsorties = 1\ncompleted = [\"PP-03\"]\n");
        CHECK(r.before_story == 1 && acr_gen1_moa_adopt(&r, 0) == 0 && r.before_story == 0);
        /* a save with the story in it, a save with no [missions] at all, a new game: never adopted */
        acr_gen1_mission_record_read(&r, "[missions]\nmoa_chapter = 3\ncompleted = [\"MOA-00\"]\n");
        CHECK(r.before_story == 0 && acr_gen1_moa_adopt(&r, 0) == 0 && acr_gen1_mission_flags(&r, "MOA-00") == ACR_GEN1_MISSION_DONE_BIT);
        acr_gen1_mission_record_read(&r, "[garage]\ncredits = 5\n");
        CHECK(r.before_story == 0);
        memset(&r, 0, sizeof r);
        CHECK(acr_gen1_moa_adopt(&r, 0) == 0);
    }

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("moa flow: all passed\n");
    return 0;
}
