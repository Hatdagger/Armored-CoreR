/* [Gen2] Armored Core 2's extension parts in a Gen 1 fight (2026-12-17).
 *
 * The extension slot (F 3600-3607) holds one of four kinds
 * (acr_gen2_compile.h ACR_GEN2_EXT_*), switched with L3 (KEY ASSIGN's
 * EXTENSION). The AC2 body (acr_gen2_move.c, 0x1423C0) owns the switch,
 * the booster burns, the arming and the reload; the Gen 1 battle
 * (acr_gen1_battle.c gen2_relation / gen2_ext_tick) owns the relation
 * missiles and the interceptor shots. These two calls carry the state
 * across, one Gen 1 step at a time, as the energy bar is carried:
 *
 *   acr_gen2_ext_to_battle(&battle.f[i], &link);   before acr_gen1_battle_step
 *   acr_gen2_ext_from_battle(&battle.f[i], &link);  after it
 *
 * Rules and addresses: docs/research/gen2-extensions.md. Gen 2 project. */
#ifndef ACR_GEN2_EXT_H
#define ACR_GEN2_EXT_H

#include "acr_gen1_battle.h"
#include "acr_gen2_link.h"

void acr_gen2_ext_to_battle(acr_gen1_fighter *f, const acr_gen2_link *l);
void acr_gen2_ext_from_battle(acr_gen1_fighter *f, acr_gen2_link *l);

/* For the HUD: a short word for the extension's state ("ON", "OFF",
 * "BOOST", "RELOAD", "EMPTY"), NULL without an extension. */
const char *acr_gen2_ext_state(const acr_gen2_link *l);
/* Its kind's name, as AC2's shop types it ("BACK BOOSTER" ...), NULL none. */
const char *acr_gen2_ext_type(const acr_gen2_link *l);

#endif
