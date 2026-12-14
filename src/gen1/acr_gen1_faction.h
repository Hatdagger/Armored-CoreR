/* Factions and the player's allegiance (owner, 2026-12-12; docs/FACTIONS.md).
 *
 * The player swears to one side: Murakumo Millennium, Chrome or Independent
 * (no side). Raven's Nest is a client only (owner, 2026-12-13: "the NEST
 * should remain neutral and cut from the factions"): its jobs are neutral
 * work, open to everyone, outside the war. Missions are sorted by their client (the mission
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

/* A side a pilot can swear to: Murakumo, Chrome or Independent (not the Nest). */
int acr_faction_pickable(int f);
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

/* ---- the war board (stage 3; relay GET /v1/war) ---- */
#define ACR_FACTION_INDEPENDENT_PAY  125   /* percent: Independents' pay on every job (the biggest rewards) */
#define ACR_FACTION_INDEPENDENT_COST 150   /* percent: their repair and ammunition bills (higher costs) */
#define ACR_FACTION_BONUS_MAX        40    /* a corp's pay bonus, at most (percent) */

typedef struct acr_faction_war {
    int  ok;                                   /* read from the relay */
    char season[12];                           /* "preseason" (before January 2027) or "2027-01" */
    char starts[12], ends[12];                 /* "2027-01-01" */
    int  jobs;                                 /* corp jobs cleared this season */
    int  points[ACR_FACTION_COUNT], share[ACR_FACTION_COUNT], bonus[ACR_FACTION_COUNT];   /* Murakumo and Chrome */
    char last_season[12];
    int  last_winner;                          /* last season's winner, NONE if none */
} acr_faction_war;

/* The relay's answer ("season ...", "side murakumo 140 58 0", ...) into *w; 1 if it read. */
int acr_faction_war_parse(acr_faction_war *w, const char *text);
/* The corp behind in the war (MURAKUMO or CHROME), NONE when even or unknown. */
int acr_faction_losing(const acr_faction_war *w);
/* A job's pay for a pilot of `side`: the client's war bonus (the losing corp
 * pays more; Nest jobs are neutral: no bonus), and Independents' extra on top. */
int32_t acr_faction_pay(const acr_faction_war *w, int side, int client, int32_t reward);
/* A repair or ammunition bill for a pilot of `side` (Independents pay more). */
int32_t acr_faction_cost(int side, int32_t cost);
/* The list order with the war known: an Independent sees the losing corp's
 * jobs first (WAR AID); everyone else as acr_faction_list_order. */
int acr_faction_list_order_war(const acr_faction_war *w, int side, int client);
/* A job counts as WAR AID: an Independent flying for the losing corp. */
int acr_faction_war_aid(const acr_faction_war *w, int side, int client);

#endif
