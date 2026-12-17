/* [Gen2] Armored Core 2's story missions, as acr-import writes them
 * (gen2/ac2/missions/missions.toml and briefing-NN.txt;
 * tools/acr_import/acr_missions_ac2.h): the list and the briefings' pages.
 * Plain C, no SDL: the game's AC2 MISSIONS screen (gen2_missions.c) reads
 * through it. */
#ifndef ACR_GEN2_MISSIONS_H
#define ACR_GEN2_MISSIONS_H

#include <stddef.h>
#include <stdint.h>

#define ACR_GEN2_MISSIONS_MAX 64

typedef struct acr_gen2_mission {
    char name[40];
    char briefing[32];   /* the briefing's file (beside missions.toml), "" none */
    int map;             /* AC2DATA file of its map: stage 1000 + map */
    int step, fixed;
    long advance, reward;
} acr_gen2_mission;

typedef struct acr_gen2_mission_list {
    int count;
    acr_gen2_mission m[ACR_GEN2_MISSIONS_MAX];
} acr_gen2_mission_list;

/* Reads missions.toml's text: how many missions (0 none). */
int acr_gen2_missions_parse(const char *text, acr_gen2_mission_list *out);

/* A briefing's pages: the text is cut in place at its "@PAGE" lines (the
 * text is changed); page[i] the start of page i. How many (at most max). */
int acr_gen2_briefing_pages(char *text, const char **page, int max);

#endif
