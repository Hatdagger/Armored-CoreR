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

/* Builds one recipe into <stages_dir>/<id>/. Returns 1 written, 0 failed
 * (err set), -1 a source stage is missing (nothing written). */
int acr_kitbash_build(const char *recipe, size_t len, const char *stages_dir, char *err, size_t err_size);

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
