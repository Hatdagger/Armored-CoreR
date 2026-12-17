/* The Calder City story (src/gen1/acr_gen1_story.c): progress, mail order,
 * the save round trip, and the text fitting a 4:3 480p briefing. */
#include "../src/gen1/acr_gen1_story.h"
#include "../src/gen1/acr_gen1_missions.h"

#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

/* Briefing pages: lines of at most 36 characters (markup not counted), at
 * most 7 lines, as our mission files. */
static int page_fits(const char *t) {
    int lines = 1, col = 0;
    for (const char *s = t; *s; ++s) {
        if (*s == '\n') { ++lines; col = 0; continue; }
        if (*s == '@' && s[1] >= '0' && s[1] <= '9') { ++s; continue; }
        if (++col > 36) return 0;
    }
    return lines <= 7;
}

int main(void) {
    CHECK(acr_gen1_story_count == 10);

    acr_gen1_story_progress p;
    memset(&p, 0, sizeof p);
    CHECK(acr_gen1_story_current(&p) == 0);
    CHECK(acr_gen1_story_reached(&p) == 1);
    CHECK(acr_gen1_story_mail_count(&p) == 1);   /* the prologue */
    CHECK(acr_gen1_story_unread(&p) == 1);
    uint32_t bit;
    CHECK(acr_gen1_story_mail_at(&p, 0, &bit) == &acr_gen1_story_prologue && bit == 1);

    /* a replay or a chapter out of turn doesn't move it */
    CHECK(acr_gen1_story_won(&p, 1) == 0);
    CHECK(acr_gen1_story_won(&p, -1) == 0);
    CHECK(acr_gen1_story_won(&p, 0) == 1);
    CHECK(acr_gen1_story_won(&p, 0) == 0);
    CHECK(p.cleared == 1 && acr_gen1_story_reached(&p) == 2);
    CHECK(acr_gen1_story_mail_count(&p) == 2);
    CHECK(acr_gen1_story_mail_at(&p, 0, &bit) == &acr_gen1_story_chapters[0].mail && bit == 2);
    CHECK(acr_gen1_story_mail_at(&p, 1, &bit) == &acr_gen1_story_prologue);
    CHECK(acr_gen1_story_mail_at(&p, 2, &bit) == NULL && bit == 0);
    CHECK(acr_gen1_story_finish(&p) == 0);   /* not at the end yet */

    for (int c = 1; c < acr_gen1_story_count - 1; ++c) CHECK(acr_gen1_story_won(&p, c) == 1);
    CHECK(acr_gen1_story_won(&p, acr_gen1_story_count - 1) == 2);
    CHECK(acr_gen1_story_current(&p) == -1);
    CHECK(acr_gen1_story_reached(&p) == acr_gen1_story_count);
    CHECK(acr_gen1_story_won(&p, acr_gen1_story_count - 1) == 0);
    CHECK(acr_gen1_story_finish(&p) == ACR_GEN1_STORY_BONUS);
    CHECK(acr_gen1_story_finish(&p) == 0);   /* paid once */
    CHECK(acr_gen1_story_mail_count(&p) == acr_gen1_story_count + 2);
    CHECK(acr_gen1_story_mail_at(&p, 0, &bit) == &acr_gen1_story_epilogue && bit == (1u << 31));
    CHECK(acr_gen1_story_mail_at(&p, 1, &bit) == &acr_gen1_story_chapters[acr_gen1_story_count - 1].mail);
    CHECK(acr_gen1_story_mail_at(&p, acr_gen1_story_count + 1, &bit) == &acr_gen1_story_prologue);
    p.read = 1u | (1u << 31);
    CHECK(acr_gen1_story_unread(&p) == acr_gen1_story_count);

    /* the save keeps it */
    acr_gen1_mission_record rec, back;
    memset(&rec, 0, sizeof rec);
    rec.story.cleared = 4;
    rec.story.read = 0x8000001Fu;
    rec.story.finished = 1;
    static char buf[16384];
    acr_gen1_mission_record_write(&rec, buf, sizeof buf);
    acr_gen1_mission_record_read(&back, buf);
    CHECK(back.story.cleared == 4 && back.story.finished == 1 && back.story.read == 0x8000001Fu);
    /* an old save: no story keys */
    acr_gen1_mission_record_read(&back, "[missions]\nsorties = 3\n");
    CHECK(back.story.cleared == 0 && back.story.finished == 0 && back.story.read == 0);
    acr_gen1_mission_record_read(&back, "[missions]\nstory_cleared = 250\n");
    CHECK(back.story.cleared == acr_gen1_story_count);

    /* every chapter has a mission, a title, a mail; pages fit the screen */
    for (int c = 0; c < acr_gen1_story_count; ++c) {
        const acr_gen1_story_chapter *k = &acr_gen1_story_chapters[c];
        CHECK(k->title && k->title[0] && strlen(k->title) <= 20);
        CHECK(k->mission && k->mission[0] == 'C');
        CHECK(k->mail.from && k->mail.subject && k->mail.body);
        CHECK(strlen(k->mail.subject) < 40);
        CHECK(k->page[0] != NULL);
        for (int i = 0; i < ACR_GEN1_STORY_PAGES && k->page[i]; ++i) {
            if (!page_fits(k->page[i])) printf("chapter %d page %d too big\n", c + 1, i + 1);
            CHECK(page_fits(k->page[i]));
            CHECK(strlen(k->page[i]) < ACR_GEN1_MISSION_TEXT);
        }
    }
    for (int i = 0; i < ACR_GEN1_STORY_ENDING_PAGES && acr_gen1_story_ending[i]; ++i) CHECK(page_fits(acr_gen1_story_ending[i]));

    if (fails) { printf("%d failure(s)\n", fails); return 1; }
    printf("story: all passed\n");
    return 0;
}
