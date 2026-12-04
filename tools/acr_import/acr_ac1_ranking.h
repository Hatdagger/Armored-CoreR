/* Armored Core (AC1, USA, SCUS-94182): the Raven ranking only (owner,
 * 2026-12-04; docs/ARENA-AC1.md, docs/AC1-WORKBENCH.md). AC1 has no arena
 * fights: its ranking screen lists 15 Ravens with a portrait, pilot, AC,
 * points and a profile text. Nothing else is read from that disc.
 *
 * Where it lives (read on the owner's disc 2026-12-04):
 *  - GG/COM/FDAT.T entry 201 (module loaded at RAM 0x8004ADA0), +0x73228:
 *    16 records of 16 bytes, rank 1 first: u32 RAM address of the pilot's
 *    name, u32 of the AC's name (both ended by '>'), u32 portrait 0-15,
 *    u32 points (150, 140 ... 10). The 16th record is the player's own row
 *    (no names, 0 points): not written.
 *  - GG/MS/MENU_TIM.T entries 11-26: the portraits (8-bit TIMs, 120 x 128,
 *    one CLUT), portrait p = entry 11 + p.
 *  - GG/MS/MENU_TIM.T entries 27-41: the profile texts of ranks 1-15
 *    (ASCII, CR LF line breaks, ended by '>'). 42-51 are the player's own.
 *
 * Writes <out>/ac1/ranking.toml (one [[raven]] per rank) and keeps the two
 * archives unpacked in <out>/ac1/unpacked/GG/... (the game reads the
 * portraits from there). */
#ifndef ACR_AC1_RANKING_H
#define ACR_AC1_RANKING_H

#include <stddef.h>
#include <stdint.h>

#define ACR_AC1_RAVENS 15
#define ACR_AC1_FOLDER "ac1"
#define ACR_AC1_PORTRAIT_FIRST 11   /* MENU_TIM entry of portrait 0 */
#define ACR_AC1_PROFILE_FIRST 27    /* MENU_TIM entry of rank 1's profile */

/* `ac1_unpacked`: <out>/ac1/unpacked. Writes `out_file` (ranking.toml).
 * 0 with a message in `err` on failure; `count` gets the Ravens written. */
int acr_export_ac1_ranking(const char *ac1_unpacked, const char *out_file, uint32_t *count, char *err, size_t err_size);

#endif
