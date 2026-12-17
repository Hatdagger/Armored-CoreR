/* [Gen2] Armored Core 2's weapon and hit effects out of AC2DATA.BIN
 * (2026-12-17, docs/research/gen2-effects.md).
 *
 *   file 1   the effect pictures: a texture pack (u32 total, u32 count,
 *            then 16-byte entries whose first word is the offset) 0x8000 in,
 *            180 pictures (explosion, flame and smoke flipbooks, glows,
 *            sparks); the last four run on into file 2
 *   file 2   the effect models: a pack 0x8000 in (u32 count, u32 total,
 *            u32 offset of its own texture pack, then 16-byte entries
 *            u16 id, u16 kind, u32 offset), 356 small models in AC2's
 *            indexed format, and 46 more pictures; runs on into file 3
 *   file 10  the effect table (pack entry 3, 0x300B0: 512 records of 0x100
 *            bytes) and the ballistics table (0x180B0) that names each
 *            weapon's shot, hit and muzzle effects
 *
 * Writes <out>/gen2/ac2/fx/: tex-NNN.png (pictures: 0-179 file 1's, 200-245
 * file 2's) and fx.txt (the models as triangles, the effect records and the
 * weapons' effect ids), which src/platform/sdl3/fx_gen2.c reads. */
#ifndef ACR_FX_AC2_H
#define ACR_FX_AC2_H

#include <stddef.h>
#include <stdint.h>

/* f1, f2, f3: AC2DATA.BIN files 1-3 as the disc's table has them (each runs
 * into the next); f10: file 10. Returns the number of effects written, 0 on
 * failure (err says why). */
int acr_export_ac2_fx(const uint8_t *f1, size_t n1, const uint8_t *f2, size_t n2, const uint8_t *f3, size_t n3,
                      const uint8_t *f10, size_t n10, const char *out_dir, char *err, size_t err_size);

/* Pack offsets in file 10 (tools/gen2/weapons.py, gen2-effects.md). */
#define ACR_AC2_FX_TABLE      0x300B0u   /* 512 effect records, 0x100 bytes each */
#define ACR_AC2_FX_RECORDS    512u
#define ACR_AC2_FX_BALLISTICS 0x180B0u   /* 128 projectile records, 0x100 bytes each */
#define ACR_AC2_FX_WEAPONS    0x280B0u   /* weapon rows, 0x80 bytes each */
#define ACR_AC2_FX_PACK2_TEX  200        /* file 2's pictures are tex-200 onward */

#endif
