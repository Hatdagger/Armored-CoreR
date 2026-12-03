#ifndef ACR_ENEMY_AC_MOA_H
#define ACR_ENEMY_AC_MOA_H

#include <stddef.h>
#include <stdint.h>

/* Writes <stages_dir>/MM/enemy-acs.toml for Master of Arena's mission maps
 * 0-19: each mission enemy AC's record (movement, blade, weapons, modes,
 * move sets, actions) and, per weapon, the player part whose shot it fires.
 * Reads the unpacked GG/COM/FDAT 5m (mission code) and 206 (menu module).
 * `count` = records written. Returns 0 with a message in `err` on failure. */
int acr_export_moa_enemy_acs(const char *unpacked_dir, const char *stages_dir, uint32_t *count,
                             char *err, size_t err_size);

#endif
