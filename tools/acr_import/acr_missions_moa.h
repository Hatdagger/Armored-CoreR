/* Master of Arena's missions as the mission screens show them, from the
 * player's disc (AC1Recomp docs/mapping/missions.md, "Stock per-slot
 * values"; PHANTASMA-MISSIONS.md, "Mission screen"):
 *
 *   GG/MS/MIS.T entry 0   the mission table the menu copies to 0x8019F7A8 + 80:
 *                         +0 offer window (lo, hi chapter, 0, 255) x 24,
 *                         +96 names (32 bytes, '>' ends) x 24,
 *                         +960 rewards (u32) x 24, +1056 engine mission
 *                         number x 24, +1080 a byte x 24 (an enemy AC? unknown),
 *                         +1104 page records (32 bytes: u16 picture[8],
 *                         u16 text[8], each = entry - 1, -1 none) x 24
 *   GG/MS/MIS.T entries   briefing pages (ASCII, '>' ends a page, '/' the
 *                         last; "@1 ... @0" marks highlighted words, "%n"
 *                         puts picture n beside the page) and pictures
 *                         (8-bit TIMs, 104 x 100)
 *   GG/COM/RTIM.T 63-65   the "Income and expense report" (320 x 240): 63
 *                         or 64 after a success (chosen at random), 65
 *                         after a failure; each also holds the report's
 *                         digits "0123456789-" (88 x 16), white and red
 *
 * Writes:
 *   <out>/missions.toml          one [[mission]] per slot 0-19 (20-23 are
 *                                "Dummy" and left out), text pages as on the
 *                                disc with their markup
 *   <out>/MM-pic-K.png           mission MM's briefing picture K
 *   <out>/report-NN.png          RTIM NN's report picture (NN 63, 64, 65)
 *   <out>/report-digits.png      the white digits, report-digits-red.png the red
 * Returns 0 with a message in `err` on failure. */
#ifndef ACR_MISSIONS_MOA_H
#define ACR_MISSIONS_MOA_H

#include <stddef.h>
#include <stdint.h>

int acr_export_moa_missions(const char *unpacked_dir, const char *out_dir, uint32_t *count,
                            char *err, size_t err_size);

/* The mission radio / COM lines (FDAT 205 block 4) as <out>/radio-moa.txt,
 * "<n> <text>" a line ('|' = a line break); acr_export_moa_missions writes
 * it too. Mission specs show them by number. */
int acr_export_moa_radio(const char *unpacked_dir, const char *out_dir, char *err, size_t err_size);
/* How long each of those lines stays on screen, in ticks, as
 * <out>/radio-ticks-moa.txt ("<n> <ticks>"), from the lines' codes and the
 * boot program's voice lengths (<unpacked>/../disc/SLUS_010.30). Writes
 * nothing (and returns 1) when the boot program isn't there. */
int acr_export_moa_radio_ticks(const char *unpacked_dir, const char *out_dir, char *err, size_t err_size);
/* Master of Arena's mail: mail-moa.toml (triggers, sender, subject, text) and
 * mail-MM-pic-n.png, from MIS.T 386 and the entries after it. */
int acr_export_moa_mail(const char *unpacked_dir, const char *out_dir, uint32_t *count, char *err, size_t err_size);

/* Project Phantasma's 17 missions (2026-11-27), from <pp>/unpacked: the
 * same table with 64 slots (names +256, rewards +2560, engine numbers
 * +2816, a byte +2880, page records +2944). Writes <out>/missions-pp.toml
 * (map = ACR_PP_MISSION_MAP_BASE + the disc's mission number, the stage id
 * its map is imported as) and <out>/pp-MM-pic-K.png. */
#define ACR_PP_MISSION_MAP_BASE 50u
#define ACR_PP_MISSION_MAPS     17u
int acr_export_pp_missions(const char *pp_unpacked_dir, const char *out_dir, uint32_t *count,
                           char *err, size_t err_size);

#endif
