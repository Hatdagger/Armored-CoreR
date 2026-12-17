/* Mission clients: Murakumo Millennium, Chrome and Raven's Nest.
 *
 * The player allegiance, the online war between the corps and its pay
 * rules (2026-12-12/13) were removed on 2026-12-16 (owner: "Let's drop the
 * factions thing ... Remove the winning factions thing"; docs/CHANGELOG.md
 * has the way back). What is left names a mission's client (the mission
 * file's `requester`) for the list's colour tags and LEFT / RIGHT filter.
 *
 * No operating-system calls. */
#ifndef ACR_GEN1_FACTION_H
#define ACR_GEN1_FACTION_H

#include <stdint.h>

enum {
    ACR_FACTION_NONE = 0,       /* a client that is none of these (city, a private client) */
    ACR_FACTION_MURAKUMO,
    ACR_FACTION_CHROME,
    ACR_FACTION_NEST,
    ACR_FACTION_COUNT
};

/* "MURAKUMO MILLENNIUM", "CHROME", "RAVEN'S NEST"; "" for NONE. */
const char *acr_faction_name(int f);
/* A short name for narrow columns: "MURAKUMO", "CHROME", "NEST". */
const char *acr_faction_short(int f);
/* The client of a mission's requester name (case ignored): any name holding
 * "murakumo", "chrome", "nest" or "raven" is that one; anything else NONE. */
int acr_faction_of_client(const char *client);
/* The client's colour (the owner's roster page colours, brightened for a dark CRT). */
void acr_faction_colour(int f, uint8_t rgb[3]);

#endif
