/* [Gen2] The AC2 arena roster reader (tools/acr_import/acr_arena_ac2.c),
 * roadmap step 3. The records here are made up in the disc's layout
 * (docs/research/gen2-arena.md): no game data. Also: the AI builder's
 * sliders come out of the tables as documented. */
#include <stdio.h>
#include <string.h>

#include "acr_arena_ac2.h"
#include "acr_gen1_ai.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, unsigned v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }

static uint8_t rec[ACR_AC2_RAVEN_REC_SIZE];
static uint8_t table[64 * 8];

static void behaviour(int i, int id, const char *name) {
    uint8_t *e = rec + 0x1170 + 0x40 * i;
    e[0] = (uint8_t)id;
    e[4] = 10; e[5] = 20; e[6] = 30; e[7] = 40;
    memcpy(e + 8, name, strlen(name));
}

static void row(int s, int j, int id, int weight) {
    uint8_t *e = rec + 0x1970 + 0x500 * s + 0x20 * j;
    e[0] = (uint8_t)id; e[1] = (uint8_t)weight; e[3] = 100;
    put16(e + 6, 600);
}

int main(void) {
    /* rank table: row k is Raven k and the rank it starts at (SLUS 0x253958).
     * The player starts at rank 3; Raven 1 starts at 2, Raven 2 at 1 (swapped,
     * as Ravens 17 and 22 are on the disc), no Raven 3, Raven 4 at 4. */
    memcpy(table, "\x83v", 2);
    put32(table + 0x30, 3);
    memcpy(table + 64 * 1, "Top Dog", 7);         put32(table + 64 * 1 + 0x30, 2);
    memcpy(table + 64 * 2, "Falcon\x87\x5b\x00", 9); put32(table + 64 * 2 + 0x30, 1);
    memcpy(table + 64 * 4, "Last", 4);            put32(table + 64 * 4 + 0x30, 4);
    int number[ACR_AC2_RAVENS_MAX], player = 0;
    static char pilot[ACR_AC2_RAVENS_MAX][48];
    const int top = acr_ac2_rank_table(table, sizeof table, number, pilot, &player);
    CHECK(top == 4);
    CHECK(player == 3);
    CHECK(number[1] == 2 && number[2] == 1 && number[3] == 0 && number[4] == 4);
    CHECK(!strcmp(pilot[1], "Top Dog"));
    CHECK(!strcmp(pilot[2], "Falcon VIII"));
    CHECK(acr_ac2_raven_at(number, top, 1) == 2);   /* rank 1: Falcon VIII, Raven 2 */
    CHECK(acr_ac2_raven_at(number, top, 2) == 1);
    CHECK(acr_ac2_raven_at(number, top, 3) == 0);   /* the player's place */
    CHECK(acr_ac2_raven_at(number, top, 4) == 4);

    /* a Raven: tank legs (no booster), a blade, grenade launcher on the right */
    memcpy(rec, "Test Tank\0junk", 14);
    static const unsigned parts[ACR_AC2_SLOTS] = { 10, 104, 211, 320, 0xFFFF, 504, 606, 704, 0xFFFF, 905, 1014, 1114,
                                                   1222, 1302 };
    for (int s = 0; s < ACR_AC2_SLOTS; ++s) put16(rec + 0x30 + 2 * s, parts[s]);
    put16(rec + 0x30 + 2 * ACR_AC2_SLOTS, 0x216F);
    rec[0x5F] = 15; rec[0x60] = 25; rec[0x61] = 35;
    put16(rec + 0xA2, 6000);
    rec[0xA4] = 2; rec[0xA5] = 5;
    memcpy(rec + 0x170, "   The pilot is   @/\r\n   a test.\r\nNext  page.", 46);
    behaviour(0, 1, "RETURN REGION");
    behaviour(1, 4, "BACK RANGE");
    behaviour(2, 6, "BOOST CHARGE");
    behaviour(3, 8, "FLYING BLADE");
    row(0, 0, 0, 50);
    row(0, 1, 4, 50);
    row(0, 2, 6, 100);
    row(1, 0, 8, 100);
    put32(rec + 0x3170, 0x4420);
    put32(rec + 0x3174, 0x4000);
    put32(rec + 0x3178, 1);
    /* TEX0: PSM 0x13, width 2^7, height 2^7 */
    const unsigned long long tex0 = (0x13ull << 20) | (7ull << 26) | (7ull << 30);
    put32(rec + 0x3180, (unsigned)(tex0 & 0xFFFFFFFFu));
    put32(rec + 0x3184, (unsigned)(tex0 >> 32));
    rec[0x3190 + 5] = 3;                           /* pixel 5 = colour 3 */
    uint8_t *pal = rec + 0x3190 + 0x4000;
    pal[4 * 3] = 200; pal[4 * 3 + 3] = 0x80;       /* colour 3 (no CSM1 swap below 8) */
    pal[4 * 8 + 1] = 77;                           /* stored at 8 = colour 16 after the swap */

    static acr_ac2_raven r;
    CHECK(acr_ac2_raven_parse(rec, sizeof rec, &r));
    CHECK(!strcmp(r.ac, "Test Tank"));
    CHECK(!memcmp(r.ai, rec + 0x1170, sizeof r.ai));   /* [Gen2] the raw pilot data (ac2-ai.bin) */
    CHECK(r.rank == 2 && r.number == 5 && r.prize == 6000);
    CHECK(r.shop[ACR_AC2_SLOT_HEAD] == 3410 && r.shop[ACR_AC2_SLOT_CORE] == 3424 && r.shop[ACR_AC2_SLOT_ARMS] == 3441);
    CHECK(r.shop[ACR_AC2_SLOT_LEGS] == 3480 && r.shop[ACR_AC2_SLOT_BOOSTER] == 0 && r.shop[ACR_AC2_SLOT_INSIDE] == 0);
    CHECK(r.shop[ACR_AC2_SLOT_BACK_R] == 3634 && r.shop[ACR_AC2_SLOT_BACK_L] == 3674);
    CHECK(r.shop[ACR_AC2_SLOT_ARM_R] == 3722 && r.shop[ACR_AC2_SLOT_ARM_L] == 3732);
    CHECK(r.optional_mask == 0x216F);
    CHECK(r.paint[0][0][0] == 15 && r.paint[0][0][2] == 35);
    /* leading spaces kept (beside the emblem), a bare line break ends a line, inner runs become one space */
    CHECK(!strcmp(r.about, "   The pilot is\n   a test.\nNext page."));
    CHECK(r.behaviours == 4 && !strcmp(r.behaviour[2].name, "BOOST CHARGE") && r.behaviour[2].p[3] == 40);
    CHECK(r.rows[0] == 3 && r.rows[1] == 1 && r.rows[2] == 0 && r.row[0][2].weight == 100 && r.row[0][2].frames == 600);
    CHECK(r.has_emblem && r.emblem[5] == 3 && r.emblem_rgb[9] == 200 && r.emblem_alpha[3] == 255);
    CHECK(r.emblem_rgb[3 * 16 + 1] == 77);

    /* sliders: keep 50 (BACK RANGE), close 200 (BOOST CHARGE, FLYING BLADE), total 300 */
    acr_ac2_ai_sliders s;
    acr_ac2_raven_sliders(&r, 4, &s);
    CHECK(s.range == 50 + 50 * (50 - 200) / 250);
    CHECK(s.shoot == 55 + 90 * 200 / 300 || s.shoot == 100);
    CHECK(s.fly == 200 * 100 / 300);
    CHECK(s.blade == 30 + 200 * 100 / 300);
    CHECK(s.skill == 100 - 80 / 3);
    /* the same numbers as the AI builder reads them */
    char text[256];
    snprintf(text, sizeof text, "preset = custom\nshoot = %d\nblade = %d\nrange = %d\nskill = %d\n", s.shoot, s.blade,
             s.range, s.skill);
    acr_gen1_ai_profile p;
    acr_gen1_ai_preset(&p, ACR_GEN1_AI_BALANCED);
    CHECK(acr_gen1_ai_parse(&p, text));
    CHECK(p.slider[ACR_GEN1_AI_RANGE] == s.range && p.slider[ACR_GEN1_AI_BLADE] == s.blade && p.skill == s.skill);

    /* no blade in the left arm: blade 0 */
    put16(rec + 0x30 + 2 * ACR_AC2_SLOT_ARM_L, 1306);   /* a shield */
    CHECK(acr_ac2_raven_parse(rec, sizeof rec, &r));
    acr_ac2_raven_sliders(&r, 4, &s);
    CHECK(s.blade == 0);
    /* a part number in the wrong slot: not a record */
    put16(rec + 0x30, 104);
    CHECK(!acr_ac2_raven_parse(rec, sizeof rec, &r));
    CHECK(acr_ac2_part_shop(1231) == 0 && acr_ac2_part_shop(1300) == 3730);

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("gen2 arena: ok\n");
    return 0;
}
