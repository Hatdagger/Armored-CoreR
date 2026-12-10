#ifndef ACR_KITBASH_H
#define ACR_KITBASH_H

#include <stddef.h>
#include <stdint.h>

/* Armored-CoreR's own mission maps (2026-12-09, docs/maps/KITBASH.md): new
 * stages put together from the tiles of the disc's mission maps that the
 * import already wrote (stages/NN: collision.txt, collision.obj, visual.obj,
 * visual.mtl, texture PNGs, lights.txt). Every map tile is an area: a
 * model placed at a centre with quarter turns, carrying its own collision,
 * so a new layout of the same areas brings walls and floors with it.
 *
 * A recipe (data/maps/acr, one .toml each, built into the program) says which areas
 * to take from which stage and where to put them; nothing from the disc is
 * in the recipe or in the repository. The new stage is written to
 * <stages>/<id>/ in the import's own layout, ids from ACR_KITBASH_FIRST. */
#define ACR_KITBASH_FIRST 170
#define ACR_KITBASH_LAST  189
/* Player maps (2026-12-10, docs/missions/BUILDER.md "Your own map"): a
 * player mission file carries its own recipe as `kit_...` lines; the game
 * builds it into one of these when it reads the file (190-208), the
 * mission builder into the last one while it is being made. */
#define ACR_KITBASH_PLAYER_FIRST 190
#define ACR_KITBASH_PLAYER_LAST  209
#define ACR_KITBASH_BUILDER_ID   209

/* Builds one recipe into <stages_dir>/<id>/. Returns 1 written, 0 failed
 * (err set), -1 a source stage is missing (nothing written). */
int acr_kitbash_build(const char *recipe, size_t len, const char *stages_dir, char *err, size_t err_size);

/* The recipe in a mission file's `kit_...` lines (`kit_copy = [...]` is the
 * recipe's `copy = [...]`, and so on for every recipe key), as stage `id`,
 * its version a hash of those lines (so a changed map is built again).
 * Writes the recipe text into out; returns its length, 0 when the file has
 * no kit_ lines (or it doesn't fit). */
size_t acr_kitbash_player_recipe(const char *mission, size_t len, int id, char *out, size_t cap);
/* Builds that recipe into <stages_dir>/<id>/ unless the stage there already
 * is this recipe's. 2 already there, 1 built, 0 failed (err), -1 a source
 * stage is missing, -2 no kit_ lines. */
int acr_kitbash_player_build(const char *mission, size_t len, int id, const char *stages_dir, char *err, size_t err_size);

/* Every built-in recipe whose stage is missing or was built by an older
 * version of its recipe (the stamp in stage.toml). Returns the number
 * built; *failed counts recipes that couldn't be built. `force` rebuilds all. */
int acr_kitbash_build_all(const char *stages_dir, int force, int *failed, char *err, size_t err_size);

/* How many built-in recipes need building (their source stages are there). */
int acr_kitbash_stale(const char *stages_dir);

/* The built-in recipes (acr_kitbash_data.c, made from data/maps/acr/). */
int acr_kitbash_count(void);
const char *acr_kitbash_text(int i, size_t *len);
const char *acr_kitbash_name(int i);

#endif
