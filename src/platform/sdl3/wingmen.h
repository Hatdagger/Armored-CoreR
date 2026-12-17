/* Hireable AI wingmen (2026-12-17, docs/WINGMEN.md).
 *
 * Before one of our own mission files (MISSION > ARMORED CORE [R] and MY
 * MISSIONS), after ACCEPT THIS MISSION?, the player can hire a named AI Raven
 * from ACR ARENA or the DEEP LEAGUE (data/arena/acr-arena.txt) to fly beside
 * them: its own build, paint, emblem, pilot sliders and Human PLUS, flown by
 * our own AI as a real AC on the player's side. The fee is taken off the
 * mission's report (the DEDUCTION row), win or lose.
 *
 * Each Raven keeps a record with you on this device (wingmen.txt in the
 * save folder): sorties, successes, kills, times shot down. Pilots you fly
 * with often get cheaper (loyalty), you can mark favourites (they list
 * first), and the list opens on the last Raven you hired ("HIRE AGAIN").
 *
 * Not with the training or the disc's missions (they keep their own fighter
 * slots). Split screen co-op takes seed-picked Ravens instead (main.c,
 * SPLIT_COOP_WINGS_LOAD; no hiring, no fee, no record). */
#ifndef WINGMEN_H
#define WINGMEN_H

#include <stdint.h>

#include "garage.h"
#include "../../gen1/acr_gen1_rogue.h"

/* The hire screen: open it for the mission about to be flown (`reward`, its
 * pay, shown for scale; `credits`, the player's). */
void wingmen_open(int32_t reward, int32_t credits);
/* Its input: 0 still choosing, 1 done (hired or going alone: fly), -1 back. */
int  wingmen_input(garage_action a);
/* Draw it on the HUD grid (480 high, hud_w wide). */
void wingmen_draw(float hud_w, int elapsed_ms);

/* The Raven hired for the next sortie (NULL: none). arena / disc_rank: its
 * league (ACR_GEN1_ARENA_ACR, _ACR2) and place in it (for its emblem). */
const acr_gen1_rogue_foe *wingmen_hired(int *arena, int *disc_rank);
/* Its fee (0 none). */
int32_t wingmen_fee(void);
/* main.c put the hired Raven in the fight (fighter `slot`): the fee is due. */
void wingmen_flying(int slot);
/* The fighter it flies as this sortie (-1 none). */
int  wingmen_slot(void);
/* The fee to take off this sortie's report: the fee when it flew, else 0. */
int32_t wingmen_bill(void);
/* The sortie is over: book it on the Raven's record (success 1 won;
 * kills, units and enemy ACs it brought down; downed 1 it was shot down)
 * and let the hire go. Nothing when no Raven flew. */
void wingmen_after(int success, int kills, int downed);
/* Drop the hire (left the briefing; a fight that never started). */
void wingmen_cancel(void);

/* Radio lines (main.c's voice): the pilot's name, and one of its lines for
 * an event (0 the opening, 1 hurt, 2 shot down, 3 a kill). */
const char *wingmen_pilot(void);
const char *wingmen_line(int event, unsigned seed);

/* Co-op big matches online (2026-12-17, docs/WINGMEN.md "Co-op seats"):
 * the seats the host set that no player took are flown by named AI
 * wingmen. Every PC picks the same `n` distinct Ravens from the match's
 * seed (same import = same roster), in order. Returns how many it found;
 * arena[i] / disc_rank[i] say who (for emblem_arena), foe[i] their build. */
int wingmen_party_pick(uint32_t seed, int n, int arena[], int disc_rank[], const acr_gen1_rogue_foe *foe[]);
/* The host's own picks for those seats (2026-12-17, "The host's picks"):
 * this player's favourite Ravens (X on the hire list), the most flown-with
 * first, as (arena, disc rank) pairs: up to n. Returns how many. The host
 * sends them with the match (net_party.h `wing`); seats beyond them are
 * picked from the seed as before. ACR_PARTY_WINGS="11.5,12.3" (testing):
 * these instead. */
int wingmen_favourites(int n, uint8_t out[][2]);

#endif
