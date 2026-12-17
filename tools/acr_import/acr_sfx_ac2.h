/* [Gen2] Armored Core 2's fight sounds and the head computer's voice, from
 * AC2DATA.BIN's E block (docs/research/gen2-sound.md). Gen 2 project.
 *
 * Writes, under <out>/gen2/ac2/:
 *   sfx/NN.wav        the battle bank (file 2500), one per program (00-51), at
 *                     the sample's own rate (22,050 or 44,100 Hz)
 *   sfx/sounds.toml   each sound code the game plays (file 2502's table):
 *                     its wav, loop start, pitch and level from the bank's
 *                     program, split and sample records
 *   sfx/weapons.toml  each weapon row's firing sound (and a missile's flight
 *                     loop) from its projectile's ballistics record in file 10
 *   voice/V/LL.wav    the English computer voices (files 2906-2911): V = 0..5
 *                     = computer type x 2 + male, LL = the line (00-15)
 *
 * The SCEI bank format (IECS chunks, "Vers" / "Head" / "Vagi" / "Smpl" /
 * "Sset" / "Prog") and the split-folder layout (a file's data starts 0x8000
 * in and runs 0x8000 into the next file) are in the research note. */
#ifndef ACR_SFX_AC2_H
#define ACR_SFX_AC2_H

#include <stddef.h>
#include <stdint.h>

/* Reads AC2DATA.BIN file `id` (malloc'd, as a split folder or the disc
 * gives it), NULL if there is none. */
typedef uint8_t *(*acr_ac2_read_fn)(void *ctx, uint32_t id, size_t *bytes);

/* 1 when the sounds are written; 0 with a reason in err. */
int acr_ac2_sfx_export(acr_ac2_read_fn read, void *ctx, const char *out_dir, char *err, size_t err_size);

/* The bank's pieces, for the test: decodes one PS2 ADPCM sample (16-byte
 * blocks of 28 frames) into out, up to max frames; *loop_start = the frame
 * of the first block after the lead-in marked as the loop's start (0 if
 * none). Returns the frames written. */
size_t acr_ac2_adpcm_decode(const uint8_t *data, size_t bytes, int16_t *out, size_t max, long *loop_start);

#endif
