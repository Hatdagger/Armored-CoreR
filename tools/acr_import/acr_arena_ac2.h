/* [Gen2] Armored Core 2 (USA) arena roster out of AC2DATA.BIN (Gen 2 project,
 * roadmap step 3, 2026-12-07). Format notes: docs/research/gen2-arena.md.
 *
 *   file 2200        the rank table: 64-byte rows, row 0 the player (its
 *                    u32 at +0x30 = the player's starting rank, 50), row k
 *                    Raven k: pilot name (0x30 bytes), u32 at +0x30 = the
 *                    Raven's STARTING RANK (the game's arena code at SLUS
 *                    0x253958 copies it to its rank-by-Raven table). It is k
 *                    for most, but Ravens 17/22, 24/35 and 30/34 start in
 *                    each other's places. Row 50 is empty (no Raven 50).
 *   file 2200 + k    Raven k's file; its record is 0x8000 in:
 *       +0x00  AC name (16 bytes)
 *       +0x30  14 x u16: the parts, one per slot, as the game numbers them
 *              (slot x 100 + index in the shop category; 0xFFFF empty), then
 *              the optional parts bit mask
 *       +0x5F  paint: 4 part groups x 5 colours x RGB
 *       +0xA2  u16 prize, u8 rank, u8 Raven number, u8 x 2 (not known yet)
 *       +0xD0  the parts' model codes (10 bytes a slot, "h10n", "wlb05n"...)
 *       +0x160 the pilot's description after some NULs (ASCII, "@/" line breaks)
 *       +0x1170 the AI's behaviours: 0x40 bytes each, u8 id, u8 flag,
 *              4 parameters at +4, name at +8, more parameters at +0x1C
 *       +0x1970 four situation tables, 0x500 apart: 0x20-byte rows (u8
 *              behaviour id, u8 weight, ..., u16 frames at +6)
 *       +0x3170 the emblem: a 128 x 128 8-bit texture (gen2-archive.md)
 *
 * The parser works on bytes so the tests can feed it a made-up record. */
#ifndef ACR_ARENA_AC2_H
#define ACR_ARENA_AC2_H

#include <stddef.h>
#include <stdint.h>

#define ACR_AC2_RANK_FILE      2200u
#define ACR_AC2_RAVEN_FIRST    2201u    /* Raven k: file 2200 + k */
#define ACR_AC2_RAVENS_MAX     64
#define ACR_AC2_RAVEN_REC      0x8000u  /* where the record starts in Raven k's file */
#define ACR_AC2_RAVEN_REC_SIZE 0x7600u  /* record + emblem */

/* The game's part slots, in the record's order. */
enum {
    ACR_AC2_SLOT_HEAD = 0, ACR_AC2_SLOT_CORE, ACR_AC2_SLOT_ARMS, ACR_AC2_SLOT_LEGS, ACR_AC2_SLOT_BOOSTER,
    ACR_AC2_SLOT_FCS, ACR_AC2_SLOT_GENERATOR, ACR_AC2_SLOT_RADIATOR, ACR_AC2_SLOT_INSIDE, ACR_AC2_SLOT_EXTENSION,
    ACR_AC2_SLOT_BACK_R, ACR_AC2_SLOT_BACK_L, ACR_AC2_SLOT_ARM_R, ACR_AC2_SLOT_ARM_L,
    ACR_AC2_SLOTS
};

#define ACR_AC2_BEHAVIOURS 16
#define ACR_AC2_SITUATIONS 4
#define ACR_AC2_SIT_ROWS   32

typedef struct acr_ac2_behaviour {
    uint8_t id, flag;
    uint8_t p[4];           /* +4 */
    char    name[21];       /* +8, "BOOST CHARGE" */
    uint8_t more[12];       /* +0x1C */
} acr_ac2_behaviour;

typedef struct acr_ac2_sit_row {
    uint8_t  behaviour, weight, b, c;   /* bytes 0, 1, 3, 4 */
    uint16_t frames;                    /* +6 */
    uint8_t  more[8];                   /* +8 */
} acr_ac2_sit_row;

typedef struct acr_ac2_raven {
    int      number;                    /* k: file 2200 + k */
    int      rank;                      /* its starting rank, 1 = top (rank table row k) */
    char     pilot[48], ac[20];
    uint16_t part[ACR_AC2_SLOTS];       /* game part numbers (slot x 100 + index), 0xFFFF none */
    uint16_t optional_mask;
    uint32_t shop[ACR_AC2_SLOTS];       /* the same as shop package (F block) ids, 0 none */
    uint8_t  paint[4][5][3];
    uint16_t prize;
    uint8_t  unknown[2];                /* record +0xA6, +0xA7 */
    char     about[512];                /* the description, one line per "@/" */
    int      behaviours;
    acr_ac2_behaviour behaviour[ACR_AC2_BEHAVIOURS];
    int      rows[ACR_AC2_SITUATIONS];
    acr_ac2_sit_row row[ACR_AC2_SITUATIONS][ACR_AC2_SIT_ROWS];
    uint8_t  sit_head[ACR_AC2_SITUATIONS][24];   /* each table's +0x400 block */
    uint8_t  general[0x100];            /* record +0x2D40, not decoded yet */
    uint8_t  ai[0x2000];                /* record +0x1170..+0x3170 as the game loads it: the pilot data
                                         * src/gen2/acr_gen2_ai.c reads (written as ac2-ai.bin) */
    int      has_emblem;
    uint8_t  emblem[128 * 128];         /* palette indices */
    uint8_t  emblem_rgb[256 * 3], emblem_alpha[256];
} acr_ac2_raven;

/* The rank table (file 2200's bytes): for each Raven k = 1..max-1, its
 * starting rank (start[k], 0 = no Raven k) and its pilot name. Returns the
 * highest k read. (Until 2026-12-07 this was read the other way round, row
 * = rank and value = Raven, which put six pilots in the wrong AC.) */
int acr_ac2_rank_table(const uint8_t *data, size_t bytes, int start[ACR_AC2_RAVENS_MAX],
                       char pilot[ACR_AC2_RAVENS_MAX][48], int *player_rank);
/* The Raven starting at `rank` (start[] from acr_ac2_rank_table, k = 1..top),
 * 0 none (the player's place). */
int acr_ac2_raven_at(const int start[ACR_AC2_RAVENS_MAX], int top, int rank);

/* Raven k's record (rec = its file's bytes + ACR_AC2_RAVEN_REC). 1 if it
 * looks like one (an AC name and a head, core, arms and legs). */
int acr_ac2_raven_parse(const uint8_t *rec, size_t bytes, acr_ac2_raven *out);

/* The shop package (F block id) of a game part number, 0 if none. */
uint32_t acr_ac2_part_shop(uint16_t part);

/* ACR's AI builder (acr_gen1_ai.h): the six sliders and skill a Raven's
 * own AI data comes out as (docs/research/gen2-arena.md, "Into ACR's AI").
 * A first mapping, until AC2's AI code is traced: what each behaviour does
 * is read from its name, how often from the situation tables' weights. */
typedef struct acr_ac2_ai_sliders {
    int shoot, blade, lock, avoid, fly, range, skill;
} acr_ac2_ai_sliders;
void acr_ac2_raven_sliders(const acr_ac2_raven *r, int top_rank, acr_ac2_ai_sliders *out);

/* Writes ai.toml (the profile acr_gen1_ai_parse reads, then the Raven's
 * AC2 AI tables as comments-free keys for later work) and raven.toml. */
int acr_ac2_raven_write(const acr_ac2_raven *r, int top_rank, const char *dir);

#endif
