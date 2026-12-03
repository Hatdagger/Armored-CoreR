#ifndef ACR_PARTS_MOA_H
#define ACR_PARTS_MOA_H

#include <stddef.h>
#include <stdint.h>

/* Writes <out_dir>/<category>[/<group>]/<NNN>-<NAME>.toml for every part in
 * Master of Arena's tables, read from the menu module (unpacked
 * GG/COM/FDAT/206.bin). Returns 0 with a message in `err` on failure. */
int acr_export_moa_parts(const char *menu_module, const char *out_dir, uint32_t *count,
                         char *err, size_t err_size);

/* The player weapon whose detail has this kind (0 gun, 1 missile, 2 cannon)
 * and model id, read from the menu module's data: category ("hand", "arms",
 * "back"), game index, name. Of several, the one with this attack, else the
 * first. 0 if no part has it. */
int acr_moa_weapon_part(const uint8_t *menu, size_t size, unsigned kind, unsigned model_id, unsigned attack,
                        const char **category, unsigned *index, char *name, size_t name_size);

#endif
