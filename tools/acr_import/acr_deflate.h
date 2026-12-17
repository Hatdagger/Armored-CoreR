/* [Gen2] A small zlib (RFC 1950/1951) compressor for acr-import's Armored
 * Core 2 output: hash-chain LZ77 and a dynamic Huffman block per 64K
 * symbols. The game's reader is acr_inflate_zlib (src/model/acr_png.c).
 * Used for the AC2 PNG textures (acr_png8_encode) and the garage's disc
 * copies (gen2/ac2/src, docs/research/gen2-import.md). Gen 2 project. */
#ifndef ACR_DEFLATE_H
#define ACR_DEFLATE_H

#include <stddef.h>
#include <stdint.h>

/* A zlib stream of in[0..n) (malloc'd, *out_n bytes), NULL when out of memory. */
uint8_t *acr_zlib_compress(const uint8_t *in, size_t n, size_t *out_n);

/* An 8-bit indexed PNG in memory (compressed IDAT), malloc'd; NULL on a bad
 * size or no memory. palette = 256 RGB triples, alpha = 256 bytes or NULL. */
uint8_t *acr_png8_encode(unsigned w, unsigned h, const uint8_t *pixels, const uint8_t *palette,
                         const uint8_t *alpha, size_t *out_n);

/* acr_png8_encode written to `path`; 1 on success. */
int acr_write_png8_packed(const char *path, unsigned w, unsigned h, const uint8_t *pixels,
                          const uint8_t *palette, const uint8_t *alpha);

#endif
