/* Factions and the player's allegiance (owner, 2026-12-12; docs/FACTIONS.md).
 *
 * The player swears to one side: Murakumo Millennium, Chrome, Raven's Nest
 * or Independent (no side). Missions are sorted by their client (the mission
 * file's `requester`) and hurt the client's rival (`against`; Murakumo and
 * Chrome are each other's by default). Later stages add the online war board,
 * faction parts and per-side arenas.
 *
 * No operating-system calls. */
#ifndef ACR_GEN1_FACTION_H
#define ACR_GEN1_FACTION_H

#include <stdint.h>

enum {
    ACR_FACTION_NONE = 0,       /* not picked yet / a client that is no faction (city, a private client) */
    ACR_FACTION_MURAKUMO,
    ACR_FACTION_CHROME,
    ACR_FACTION_NEST,
    ACR_FACTION_INDEPENDENT,
    ACR_FACTION_COUNT
};

/* "MURAKUMO MILLENNIUM", "CHROME", "RAVEN'S NEST", "INDEPENDENT"; "" for NONE. */
const char *acr_faction_name(int f);
/* A short name for narrow columns: "MURAKUMO", "CHROME", "NEST", "INDEPENDENT". */
const char *acr_faction_short(int f);
/* The save file's word: "murakumo", "chrome", "nest", "independent"; "" for NONE. */
const char *acr_faction_key(int f);
/* The faction of a save word (as acr_faction_key), NONE if unknown. */
int acr_faction_from_key(const char *key);
/* The faction of a mission's client name (case ignored): any name holding
 * "murakumo", "chrome", "nest" or "raven" is that side; anything else NONE. */
int acr_faction_of_client(const char *client);
/* Whose interests a mission hurts: its `against` name when it has one, else
 * the client's rival (Murakumo <-> Chrome); NONE for other clients. */
int acr_faction_against(const char *client, const char *against);
/* The side's colour (the owner's roster page colours, brightened for a dark CRT). */
void acr_faction_colour(int f, uint8_t rgb[3]);
/* How early a mission comes in the list for a pilot of side `side`
 * (0 first): your own side's jobs, then the corps' jobs (the Nest works for
 * the corps), then jobs for clients outside the war. Independents see every
 * faction alike for now (the war board's WAR AID order is a later stage). */
int acr_faction_list_order(int side, int client);

#endif
