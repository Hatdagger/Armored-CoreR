/* Emblems over the network (2026-12-15, user: "players can see each
 * other's custom emblems"). A player's shoulder emblem goes to the other
 * PCs as a small picture, so a picture of their own (emblem id "u:...",
 * which only their PC has) shows on their AC everywhere, and so do the disc
 * emblems of an import the other PC lacks (AC1's, Project Phantasma's).
 *
 * The packed form ("EW", version 1):
 *   0..1  'E' 'W'
 *   2     version (1)
 *   3     side: 0 = 64 x 64, 1 = 128 x 128
 *   4     1 = a smooth picture (drawn with smooth filtering), 0 = pixel art
 *   5     colours - 1 (1..256 colours)
 *   6..   the palette, RGBA each
 *   then  the pixels as palette indexes, row by row, in runs: a byte c
 *         < 128 is c + 1 copies of the next byte; c >= 128 is c - 127
 *         single bytes that follow.
 * The disc's 64 x 64 emblems (16 colours) go as they are. The player's own
 * 256 x 256 pictures go at 128 x 128 (each 2 x 2 block averaged), cut to
 * 256 colours when they have more. At most ACR_EMBLEM_WIRE_MAX bytes.
 *
 * Unpacking checks every length: the bytes come from another PC. No SDL,
 * no sockets: tests/test_emblem_wire.c. */
#ifndef ACR_EMBLEM_WIRE_H
#define ACR_EMBLEM_WIRE_H

#include <stddef.h>
#include <stdint.h>

#define ACR_EMBLEM_WIRE_MAX  (24 * 1024)   /* 128 x 128 worst case: 6 + 1024 + 16384 * 129 / 128 */
#define ACR_EMBLEM_WIRE_SIDE 128            /* the largest side unpacked */

/* Packs an RGBA picture, w x w with w 64, 128 or 256 (256 is halved).
 * smooth: see above. Returns the bytes written to out, 0 on bad input or
 * when cap is too small. */
int acr_emblem_wire_pack(const uint8_t *rgba, int w, int smooth, uint8_t *out, int cap);

/* Unpacks into rgba (room for ACR_EMBLEM_WIRE_SIDE squared x 4). Returns the
 * side (64 or 128) and sets *smooth; 0 when the bytes aren't a whole,
 * well-formed emblem. */
int acr_emblem_wire_unpack(const uint8_t *in, int len, uint8_t *rgba, int *smooth);

/* A 32-bit check of packed bytes (FNV-1a), to name an emblem in big
 * matches' lobbies (net_party.c). Never 0. */
uint32_t acr_emblem_wire_check(const uint8_t *data, int len);

/* Ghost pilots (2026-12-16): a player's own emblem picture rides with their
 * AI pilot's Community Arena entry as base64 text (the relay keeps it apart
 * from the list and serves it by entry code). Standard base64, '=' padded.
 * Encode returns the characters written (out gets a 0 after them), 0 when
 * cap is too small. Decode skips nothing: any character outside the
 * alphabet, or a bad length, gives 0; else the bytes written. */
#define ACR_EMBLEM_WIRE_B64_MAX (((ACR_EMBLEM_WIRE_MAX + 2) / 3) * 4 + 1)
int acr_emblem_wire_b64_encode(const uint8_t *data, int len, char *out, int cap);
int acr_emblem_wire_b64_decode(const char *in, int len, uint8_t *out, int cap);

#endif
