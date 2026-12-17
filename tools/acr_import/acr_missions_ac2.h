/* [Gen2] Armored Core 2's story missions, read off AC2DATA.BIN (roadmap:
 * AC2 story mode, 2026-12-17; formats in docs/research/gen2-missions.md).
 *
 * acr-import writes, beside the arena's stages:
 *   <out>/gen2/ac2/stages/<MAP>/...              the mission maps 101-145 as stages
 *                                                (acr_stages_ac2.h; start_2 = the
 *                                                first enemy's place)
 *   <out>/gen2/ac2/missions/missions.toml        the 37 missions in the disc's order
 *   <out>/gen2/ac2/missions/briefing-<NN>.txt    mission NN's briefing, markup read
 *   <out>/gen2/ac2/missions/<MAP>/radio.txt      the map's radio lines, one a line
 *   <out>/gen2/ac2/missions/<MAP>/units.toml     the map's placements: unit kind,
 *                                                AP, weapon rows, place and facing
 *
 * Every AC2DATA file is read as the disc's table has it: its data starts
 * 0x8000 in and runs into the next file there is. The mission scripts are
 * not ported: each mission's rules are written by hand on the game's side. */
#ifndef ACR_MISSIONS_AC2_H
#define ACR_MISSIONS_AC2_H

#include <stddef.h>
#include <stdint.h>

#define ACR_AC2_MISSION_LIST 2100u    /* the mission list, 0x40 a mission */
#define ACR_AC2_BRIEFING_FIRST 2101u  /* mission k's briefing: 2101 + k */
#define ACR_AC2_MAP_FIRST 101u        /* the mission maps: 101-145 (138, 139 absent) */
#define ACR_AC2_MAP_LAST 145u
#define ACR_AC2_UNIT_KINDS 10u        /* the unit-kind table: directory entry 0 */
#define ACR_AC2_MISSIONS_MAX 64
#define ACR_AC2_PLACEMENTS_MAX 128

typedef struct acr_ac2_mission {
    char name[33];
    uint8_t step;      /* the story step it is offered from */
    uint8_t b21;       /* +0x21, not known */
    uint16_t map;      /* AC2DATA file: 100 + the row's +0x22 */
    uint8_t fixed;     /* 1: one of the story's nine fixed missions */
    uint32_t advance;  /* paid on accepting */
    uint32_t reward;   /* paid on success */
} acr_ac2_mission;

/* The rows of the mission list (the file's data, 0x8000 in): how many. */
int acr_ac2_mission_list(const uint8_t *data, size_t bytes, acr_ac2_mission *out, int max);

/* A briefing's text (the file's data +0x190) as plain text: "@/" a line
 * break, "@*" a new page (a line holding only "@PAGE"), "@x0" / "@x1" the
 * advance and the reward, the briefing map's markers and the highlights
 * left out, carriage returns dropped. The length written (always ended). */
size_t acr_ac2_briefing_text(const char *src, size_t src_len, uint32_t advance, uint32_t reward, char *out,
                             size_t out_size);

typedef struct acr_ac2_placement {
    float pos[3];      /* AC2 units, the game's frame */
    float yaw;         /* radians, AC2's */
    float scale;
    uint32_t type;     /* +0x30 */
    uint32_t kind;     /* +0x48: unit-kind row, 0 none (props, markers) */
    uint32_t ap;       /* the kind's AP (0 none) */
    uint16_t weapon[4];/* the kind's weapon-table rows */
} acr_ac2_placement;

/* The map's placements (the map's data from the stage's start; kinds = the
 * unit-kind file's data or NULL): how many. */
int acr_ac2_placements(const uint8_t *map, size_t bytes, const uint8_t *kinds, size_t kinds_bytes,
                       acr_ac2_placement *out, int max);

/* The map's radio line n (0x80 at +0x76D90 + n * 0x80): 1 if there is one. */
int acr_ac2_radio_line(const uint8_t *map, size_t bytes, int n, char *out, size_t out_size);

/* A file of AC2DATA.BIN, whole (malloc'd), NULL if none. */
typedef uint8_t *(*acr_ac2_read_fn)(void *ctx, uint32_t id, size_t *bytes);

/* Writes everything above into <out_dir>/gen2/ac2/. A map or briefing that
 * can't be read is left out. 0 only if the list itself can't be read or
 * written (err says why). */
int acr_ac2_missions_export(acr_ac2_read_fn read, void *ctx, const char *out_dir, char *err, size_t err_size);

#endif
