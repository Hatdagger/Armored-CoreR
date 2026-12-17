/* Saved replays (docs/REPLAYS.md, "Saved replays and sharing them").
 *
 * A fight watched again after the round (fight_replay.h) can be kept as a
 * .acrreplay file in the replays folder beside the saves, watched again
 * from DATA > REPLAYS, and given to another player (EXPORT A COPY, or the
 * file copied by hand; a file dropped on the window joins the list).
 *
 * What a file holds: a few lines of text (title, stage, when, each AC's
 * name, pilot, parts and paint), then each AC's figures as the fight used
 * them, kept as the difference from what that AC's parts give on the
 * watching PC (so only what the fight changed, e.g. Human PLUS energy),
 * then the fight's steps (fight_replay.h fr_export: controls, the game's
 * changes, a base every 10 s, also kept as differences from a template the
 * watching PC makes from the parts). No models, textures, maps, sounds or
 * part tables: the watching PC draws and runs it all from its own import.
 * A replay made on a different version of the game (the battle laid out
 * differently) is listed but not played.
 *
 * Fights with mission units (our own missions, Master of Arena's missions,
 * a menu fight on a mission map) are version 2: the head also names the
 * mission and its map, and the watching PC sets that mission up from its
 * own import and mission files (the units, their animations, the enemy-AC
 * records), then plays the steps on it. Still no disc data in the file.
 *
 * Not yet: online fights (not recorded), Gen 2 ACs, a mission's units
 * borrowed from another map (P4 Alternate's drones). */
#ifndef REPLAY_FILE_H
#define REPLAY_FILE_H

#include <stddef.h>
#include <stdint.h>

#include "../../gen1/acr_gen1_battle.h"
#include "demo_data.h"

#define RF_VERSION 2      /* 1: no mission units (still written for those, so older builds play them) */
#define RF_MAX_FIGHTERS ACR_GEN1_MAX_FIGHTERS

typedef struct rf_fighter {
    char name[32], pilot[32];
    int parts[SLOT_COUNT];
    uint8_t paint[4][4][3];        /* CHANGE COLOR paint, 0..63 (as online play sends it) */
    int painted;                   /* 0: the parts' own colours */
    int on_stage;                  /* its figures walked on the stage (else the open floor's rules) */
} rf_fighter;

typedef struct rf_info {
    int version;
    uint32_t layout;               /* rf_layout() of the game that made it */
    char title[64];                /* "ARENA: BLUE RAVEN VS ROSE"; capitals */
    char kind[16];                 /* ARENA, VERSUS, ROGUE, SPAR, TEST ... */
    char when[20];                 /* "2026-12-17 02:41" (local time) */
    int stage;                     /* demo_stage id, 0 = the open floor */
    int mirror;                    /* the map side it was flown on */
    int moving;                    /* the battle moved the stage's doors */
    int fighters;                  /* ACs in it (2..16) */
    int follow;                    /* the AC the viewer starts on (the player's) */
    int steps, step_ms;            /* length kept, a step's ms */
    int result;                    /* 1 fighter 0's side won, 2 lost, 0 draw / none */
    /* Version 2: a fight with mission units. */
    int units_map;                 /* the map whose units joined (-1: none) */
    int units;                     /* units the mission set up */
    uint32_t units_check;          /* rf_units_check of them: the watching PC's set-up must give the same */
    char mission[24];              /* the mission flown ("C2", "M04"); "" a menu fight on the map */
    int variant;                   /* its variant (1..3) */
    rf_fighter f[RF_MAX_FIGHTERS];
} rf_info;

/* The battle's layout as this build has it: a replay plays only where it matches. */
uint32_t rf_layout(void);

/* Zeroes the pointers in an AC's figures (its animations, the stage). */
void rf_sanitize_def(acr_gen1_ac_def *d);
/* The template a file's bases are kept against (fr_export / fr_import):
 * `fighters` ACs, each at full AP with its weapons, from its loaded parts;
 * sanitized. */
void rf_template(acr_gen1_battle *t, int fighters, const demo_ac *const ac[]);

/* A mission's replay: the units as the mission set them up (before the
 * fight changed anything) go into the template, so their figures (places,
 * AP, attack: from the disc's placements) cancel out of the file like the
 * ACs' parts do. `t` is rf_template's; sanitized again. The check is of
 * those units without their pointers. */
void rf_template_units(acr_gen1_battle *t, const acr_gen1_unit *unit, int units);
uint32_t rf_units_check(const acr_gen1_battle *t);

/* Writes a replay: the info, each AC's figures (defs[k], as flown) against
 * base[k] (what its parts alone give), and the step stream. 1 on success. */
int rf_write(const char *path, const rf_info *info, const acr_gen1_ac_def *const defs[],
             const acr_gen1_ac_def *const base[], const uint8_t *stream, size_t stream_n);

/* Reads a file's info only (the list). 1 if it is a replay (any version). */
int rf_read_info(const char *path, rf_info *info);

/* Reads a whole replay: *blob (SDL_free it) holds the file; *defs_at the
 * figures section and *stream / *stream_n the steps. 1 if whole and of
 * this layout. */
int rf_read(const char *path, rf_info *info, void **blob, const uint8_t **defs_at, size_t *defs_n,
            const uint8_t **stream, size_t *stream_n);
/* Puts fighter k's figures from the file's section over `def` (what its
 * parts give here; pointers kept). 1 if found. */
int rf_apply_def(const uint8_t *defs_at, size_t defs_n, int k, acr_gen1_ac_def *def);

/* "ARENA_BLUE-RAVEN_VS_ROSE": a file name's middle from a title. */
void rf_file_word(const char *title, char *out, size_t size);

#endif
