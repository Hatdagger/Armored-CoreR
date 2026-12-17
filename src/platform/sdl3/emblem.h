/* Emblems (user, 2026-11-29): the picture on the AC's left shoulder.
 *
 * Every emblem is EMBLEM_SIZE x EMBLEM_SIZE RGBA, transparent where the
 * picture is. 256 is 4x the game's 64 x 64, a power of two (the Xbox and
 * older GLES phones want those), and far more than a 240p screen shows.
 *
 * Where they come from, named by an id kept in the save (hangar emblem):
 *   ""          none (the shoulder shows no emblem)
 *   "s:N"       the disc's sample N (0..31: PICTURE MENU_TIM 8 and 9, a 4 x 4
 *               grid each, emblem n with its own 16 colours in CLUT row n)
 *   "a:A:R"     arena A's opponent at disc rank R (arena/<AA-name>/<RR>-emblem.tim)
 *   "u:NAME"    the player's own picture, <pref>/emblems/NAME.png
 *   "c:N"       AC1's sheet emblem N (0..47, MENU_TIM 8-10 of the AC1 import,
 *               ac1/unpacked; 32-45 the ranked Ravens'), the AC1 workbench's
 *   "p:N"       Project Phantasma's sheet emblem N (pp/unpacked; 0 "RN")
 *   "z:YYYYMM:A:T" an arena season's emblem (acr_gen1_season.h; drawn, no disc data)
 *   "g:N"       [Gen2] Armored Core 2's preset emblem N (0..39, F 3800 of the
 *               AC2 disc, gen2/ac2/emblems/NN.png; 128 x 128, Scale2x once)
 * The disc's 64 x 64 pictures are scaled up 4x with Scale2x twice, which
 * keeps pixel-art edges sharp. Imported pictures are cut to the middle
 * square and resized. */
#ifndef EMBLEM_H
#define EMBLEM_H

#include <stddef.h>
#include <stdint.h>

#define EMBLEM_SIZE    256
#define EMBLEM_SAMPLES 32
#define EMBLEM_ID_MAX  40
#define EMBLEM_AC2     40   /* [Gen2] AC2's preset emblems ("g:N") */

void emblem_init(const char *import_dir);

/* The texture for an id (cached), 0 when there is none or it can't be read. */
uint32_t emblem_texture(const char *id);
/* An emblem's own pixels (RGBA, no scaling) into rgba, which must hold
 * EMBLEM_SIZE x EMBLEM_SIZE. Returns how many pixels were written (64 x 64
 * for the disc's, 256 x 256 for the player's), 0 when there is none. Used
 * by CHANGE COLOR's FROM EMBLEM. */
int emblem_pixels(const char *id, uint8_t *rgba);
/* [Gen2] How many of AC2's preset emblems the import has (0: none, an
 * import from before 2026-12-17 or no AC2 disc). */
int emblem_ac2_count(void);
/* An arena opponent's emblem (as vs_emblem used to give, now 256 x 256). */
uint32_t emblem_arena(int arena, int disc_rank);

/* Imports a PNG (any size; 8-bit, not interlaced) as the player's own
 * emblem: middle square, resized, saved as <pref>/emblems/user-NNN.png.
 * 1 and its id in id_out; 0 with the reason in err. */
int emblem_import(const char *path, char *id_out, size_t id_size, char *err, size_t err_size);

/* The player's own emblems, newest first: ids in out (up to max). */
int emblem_user_list(char out[][EMBLEM_ID_MAX], int max);
/* Deletes one of the player's own emblems (id "u:..."). */
void emblem_user_delete(const char *id);

/* Over the network (src/net/acr_emblem_wire.h, 2026-12-15): an emblem as
 * the small picture sent to the other players' PCs, so it shows there even
 * when it's the player's own (or from an import they lack). Returns the
 * bytes written to out (ACR_EMBLEM_WIRE_MAX is enough), 0 for none. */
int emblem_wire_of(const char *id, uint8_t *out, int cap);
/* The texture for a picture another PC sent (cached by its bytes), 0 when
 * the bytes aren't an emblem. */
uint32_t emblem_wire_texture(const uint8_t *data, int len);

/* Scale2x on an RGBA picture (w x h -> 2w x 2h). For tests. */
void emblem_scale2x(const uint8_t *in, int w, int h, uint8_t *out);
/* A PNG of an RGBA picture (stored deflate). Returns bytes, 0 if it won't fit. */
size_t emblem_png_encode(const uint8_t *rgba, int w, int h, uint8_t *out, size_t cap);

#endif
