/* Daily and weekly challenges (src/gen1/acr_gen1_challenge.h, docs/CHALLENGES.md). */
#include "acr_gen1_challenge.h"
#include "acr_gen1_custom.h"

#include <stdio.h>
#include <string.h>

static int fails, checks;
#define CHECK(c, m) do { ++checks; if (!(c)) { ++fails; printf("FAIL: %s (line %d)\n", m, __LINE__); } } while (0)

int main(void) {
    char k[ACR_GEN1_CHAL_KEY];
    /* keys */
    acr_gen1_challenge_key(ACR_GEN1_CHAL_DAILY, 2026, 12, 17, k);
    CHECK(!strcmp(k, "D20261217"), "daily key");
    acr_gen1_challenge_key(ACR_GEN1_CHAL_WEEKLY, 2026, 12, 17, k);   /* a Thursday */
    CHECK(!strcmp(k, "W20261214"), "weekly key is the Monday");
    acr_gen1_challenge_key(ACR_GEN1_CHAL_WEEKLY, 2026, 12, 14, k);
    CHECK(!strcmp(k, "W20261214"), "Monday is its own week");
    acr_gen1_challenge_key(ACR_GEN1_CHAL_WEEKLY, 2026, 12, 20, k);
    CHECK(!strcmp(k, "W20261214"), "Sunday ends the week");
    acr_gen1_challenge_key(ACR_GEN1_CHAL_WEEKLY, 2027, 1, 2, k);
    CHECK(!strcmp(k, "W20261228"), "a week across the new year");
    int y, m, d;
    for (int32_t z = -1000; z < 30000; z += 37) {
        acr_gen1_challenge_date(z, &y, &m, &d);
        CHECK(acr_gen1_challenge_days(y, m, d) == z, "days and back");
    }
    CHECK(acr_gen1_challenge_days(1970, 1, 1) == 0, "epoch");

    /* the built-in pool */
    acr_gen1_challenge c1, c2, w;
    CHECK(acr_gen1_challenge_pick(ACR_GEN1_CHAL_WEEKLY, "W20261214", NULL, &w), "a weekly pick");
    CHECK(acr_gen1_challenge_pick(ACR_GEN1_CHAL_DAILY, "D20261217", w.mission, &c1), "a daily pick");
    CHECK(acr_gen1_challenge_pick(ACR_GEN1_CHAL_DAILY, "D20261217", w.mission, &c2), "again");
    CHECK(!memcmp(&c1, &c2, sizeof c1), "the same day picks the same");
    CHECK(strcmp(c1.mission, w.mission), "the daily is not the week's mission");
    CHECK(c1.twists && !(c1.twists & (c1.twists - 1)), "a daily has one twist");
    CHECK(w.twists && (w.twists & (w.twists - 1)), "a weekly has two");
    CHECK(c1.bonus == 15000 && w.bonus == 60000, "bonuses");
    printf("daily %s, weekly %s\n", c1.board, w.board);
    /* every pick over a year is flyable with a twist that does something */
    int distinct = 0;
    char seen[400][8];
    for (int day = 0; day < 365; ++day) {
        acr_gen1_challenge_date(acr_gen1_challenge_days(2027, 1, 1) + day, &y, &m, &d);
        acr_gen1_challenge_key(ACR_GEN1_CHAL_DAILY, y, m, d, k);
        acr_gen1_challenge c;
        static acr_gen1_custom f;
        CHECK(acr_gen1_challenge_pick(ACR_GEN1_CHAL_DAILY, k, NULL, &c), "picks every day");
        CHECK(acr_gen1_custom_find(c.mission, &f) && acr_gen1_challenge_eligible(&f), "an eligible mission");
        CHECK((c.twists & ~acr_gen1_challenge_twists_for(&f)) == 0, "a twist it can take");
        int s = 0;
        for (int i = 0; i < distinct; ++i) if (!strcmp(seen[i], c.mission)) s = 1;
        if (!s) strcpy(seen[distinct++], c.mission);
    }
    printf("%d missions over a year\n", distinct);
    CHECK(distinct >= 15, "variety");

    /* twists, armed only for their mission */
    static acr_gen1_custom a, b;
    CHECK(acr_gen1_custom_find("C12", &a), "C12");
    CHECK(!a.time_ticks, "C12 has no clock");
    acr_gen1_challenge_arm("C12", ACR_GEN1_TW_HEAVY | ACR_GEN1_TW_CLOCK | ACR_GEN1_TW_HAZE | ACR_GEN1_TW_ALERT);
    CHECK(acr_gen1_custom_find("C12", &b), "C12 armed");
    CHECK(b.enemy_damage == a.enemy_damage * 2, "heavy fire");
    CHECK(b.time_ticks == (uint32_t)acr_gen1_challenge_clock_s(&a) * ACR_GEN1_CUSTOM_TICKS_PER_S && b.time_ticks, "a clock");
    CHECK(acr_gen1_challenge_clock_s(&a) >= 180 && acr_gen1_challenge_clock_s(&a) <= 600, "a fair clock");
    CHECK(b.fog_end > b.fog_start && b.fog_end <= 7000, "haze");
    CHECK(b.enemy_reach == 200, "alert");
    CHECK(acr_gen1_custom_find("C13", &b) && b.enemy_reach == a.enemy_reach && !b.time_ticks, "other missions untouched");
    acr_gen1_challenge_arm(NULL, 0);
    CHECK(acr_gen1_custom_find("C12", &b) && b.enemy_damage == a.enemy_damage && !b.time_ticks, "disarmed");
    CHECK(acr_gen1_custom_find("C34", &a), "C34 (a squad)");
    CHECK(acr_gen1_challenge_twists_for(&a) & ACR_GEN1_TW_HARD, "hardened for a squad");
    acr_gen1_challenge_apply(&a, ACR_GEN1_TW_HARD);
    CHECK(a.squad_ap == 100, "C34's 50% squad AP doubled");
    CHECK(acr_gen1_custom_find("T1", &a) && !acr_gen1_challenge_eligible(&a), "never the training");
    CHECK(acr_gen1_custom_find("C36", &a) && !acr_gen1_challenge_eligible(&a), "never an uplink");

    printf("gen1_challenge: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
