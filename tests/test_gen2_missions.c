/* [Gen2] AC2 story missions reader (tools/acr_import/acr_missions_ac2.c). The
 * data here is made up in the disc's layout (docs/research/gen2-missions.md):
 * no game data. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_missions_ac2.h"
#include "acr_gen2_missions.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }
static void putf(uint8_t *p, float f) { uint32_t u; memcpy(&u, &f, 4); put32(p, u); }

int main(void) {
    /* The list: two rows, then a row that isn't text (past the list). */
    static uint8_t list[0x100];
    memcpy(list, "First Job", 9);
    list[0x20] = 0; list[0x21] = 1; list[0x22] = 25; list[0x23] = 1;
    memcpy(list + 0x40, "Second Job", 10);
    list[0x60] = 1; list[0x62] = 18;
    put32(list + 0x64, 500); put32(list + 0x68, 27000);
    list[0x80] = 0x83; list[0x81] = 0x76;
    acr_ac2_mission m[8];
    CHECK(acr_ac2_mission_list(list, sizeof list, m, 8) == 2);
    CHECK(!strcmp(m[0].name, "First Job") && m[0].map == 125 && m[0].fixed == 1 && m[0].b21 == 1);
    CHECK(!strcmp(m[1].name, "Second Job") && m[1].map == 118 && m[1].step == 1);
    CHECK(m[1].advance == 500 && m[1].reward == 27000);
    CHECK(acr_ac2_mission_list(list, sizeof list, m, 1) == 1);

    /* A briefing: line and page breaks, the credits, markers and highlights. */
    const char *src = "@g0@g1@g2Requester: Someone@/\r\n@/\r\nAdvance: @x0@/\r\nUpon Success: @x1@*\r\n\r\n"
                      "@w0@c1Prototype MTs@c0 run@w12 loose.@*\r\n\r\nGood luck.\r\n";
    char out[512];
    acr_ac2_briefing_text(src, strlen(src), 500, 1234567, out, sizeof out);
    CHECK(!strcmp(out, "Requester: Someone\n\nAdvance: 500\nUpon Success: 1,234,567\n@PAGE\n"
                       "Prototype MTs run loose.\n@PAGE\nGood luck."));
    char tiny[8];
    CHECK(acr_ac2_briefing_text(src, strlen(src), 0, 0, tiny, sizeof tiny) == 7);
    CHECK(!strcmp(tiny, "Request"));

    /* A map: two placements (a marker, an MT of kind 3), a radio line. */
    const size_t n = 0x76D90 + 0x80 * 4;
    uint8_t *map = calloc(1, n);
    static uint8_t kinds[0x200 * 4];
    put32(kinds + 3 * 0x200 + 4, 1480);
    put32(kinds + 3 * 0x200 + 0xB0, 0x00C90000u | 201);
    put32(kinds + 3 * 0x200 + 0xC0, 209);
    put32(map + 0x14, 2);
    put32(map + 0x40290 + 0x30, 52);
    uint8_t *u = map + 0x40290 + 0x80;
    putf(u, 60.0f); putf(u + 4, -13.5f); putf(u + 8, 250.0f);
    putf(u + 0x14, 0.5f); putf(u + 0x20, 1.35f);
    put32(u + 0x30, 31); put32(u + 0x48, 3);
    acr_ac2_placement p[4];
    CHECK(acr_ac2_placements(map, n, kinds, sizeof kinds, p, 4) == 2);
    CHECK(p[0].type == 52 && p[0].kind == 0 && p[0].ap == 0);
    CHECK(p[1].type == 31 && p[1].kind == 3 && p[1].ap == 1480);
    CHECK(p[1].weapon[0] == 201 && p[1].weapon[1] == 209 && p[1].weapon[2] == 0);
    CHECK(p[1].pos[0] == 60.0f && p[1].pos[2] == 250.0f && p[1].yaw == 0.5f && p[1].scale == 1.35f);
    CHECK(acr_ac2_placements(map, n, kinds, sizeof kinds, p, 1) == 1);
    CHECK(acr_ac2_placements(map, 0x40290 + 0x80, NULL, 0, p, 4) == 1);   /* cut short */

    memcpy(map + 0x76D90 + 0x80, "Strung:\nHello.", 14);
    char line[160];
    CHECK(!acr_ac2_radio_line(map, n, 0, line, sizeof line) && line[0] == '\0');
    CHECK(acr_ac2_radio_line(map, n, 1, line, sizeof line) && !strcmp(line, "Strung: / Hello."));
    CHECK(!acr_ac2_radio_line(map, n, 4, line, sizeof line));   /* past the end */
    free(map);

    /* The game's side: missions.toml as acr-import writes it, and the pages. */
    const char *toml = "# comment\n\nmission = 0\nname = \"First \\\"Job\\\"\"\nmap = 125\nstep = 0\nfixed = 1\n"
                       "advance = 0\nreward = 0\nbriefing = \"briefing-00.txt\"\n\nmission = 1\nname = \"No Map\"\n"
                       "\nmission = 2\nname = \"Second\"\nmap = 118\nstep = 1\nreward = 27000\nbriefing = \"../x.txt\"\n";
    static acr_gen2_mission_list ml;
    CHECK(acr_gen2_missions_parse(toml, &ml) == 2);
    CHECK(!strcmp(ml.m[0].name, "First \"Job\"") && ml.m[0].map == 125 && ml.m[0].fixed == 1);
    CHECK(!strcmp(ml.m[0].briefing, "briefing-00.txt"));
    CHECK(!strcmp(ml.m[1].name, "Second") && ml.m[1].map == 118 && ml.m[1].reward == 27000 && ml.m[1].step == 1);
    CHECK(ml.m[1].briefing[0] == '\0');   /* not a plain file name */
    CHECK(acr_gen2_missions_parse(NULL, &ml) == 0);

    char brief[] = "Requester: X\n\nAdvance: 0\n@PAGE\nLine one\nLine two\n@PAGE\nLast.\n";
    const char *pg[8];
    CHECK(acr_gen2_briefing_pages(brief, pg, 8) == 3);
    CHECK(!strcmp(pg[0], "Requester: X\n\nAdvance: 0"));
    CHECK(!strcmp(pg[1], "Line one\nLine two"));
    CHECK(!strcmp(pg[2], "Last."));
    char brief2[] = "A\n@PAGE\nB\n@PAGE\nC";
    CHECK(acr_gen2_briefing_pages(brief2, pg, 2) == 2 && !strcmp(pg[0], "A") && !strcmp(pg[1], "B"));

    if (fails) return 1;
    printf("gen2 missions: ok\n");
    return 0;
}
