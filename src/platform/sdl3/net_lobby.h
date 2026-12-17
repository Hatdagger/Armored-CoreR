/* OPEN LOBBIES: online hosts listed on the relay (net_relay.h, relay/worker.js).
 *
 * The relay only swaps addresses; the match itself is always peer to peer
 * over the link (net_link.h), exactly as with a mission briefing:
 *
 *  - HOST ONLINE lists the host as soon as STUN / UPnP have found its
 *    internet address, keeps the lobby alive (a beat every 15 s), and asks
 *    every 2 s who wants to join. A joiner's address goes straight to
 *    net_link_punch, so the host's router lets them in (what the read-back
 *    did by hand). The lobby is closed when the match starts or the host
 *    stops waiting (and drops off the list by itself 45 s after a crash).
 *  - The NETWORK screen (online) shows the list, refreshed every 3 s.
 *    Picking a lobby opens the link to the host's address and, once STUN
 *    knows ours, tells the host through the relay.
 *  - Two players in the same home are given each other's LAN address by the
 *    relay (most routers can't loop back to their own internet address).
 *
 * One host lobby and one list at a time (the game only ever needs that). */
#ifndef NET_LOBBY_H
#define NET_LOBBY_H

#include <stdint.h>

#include "net_link.h"

enum {
    LOBBY_NO_RELAY,        /* no relay address set */
    LOBBY_LOADING,         /* asking (nothing heard yet) */
    LOBBY_OK,
    LOBBY_UNREACHABLE      /* the relay didn't answer (the list shown is the last one heard) */
};

/* ---- the list ---- */
/* Call each frame while the list shows: asks again every 3 s. Fills out
 * (at most max) with what the relay last said, marking same_build /
 * same_data against ours (net_found.id is the lobby id). Returns LOBBY_*. */
int lobby_browse(uint64_t now_ms, const char *import_dir, int build, net_found *out, int max, int *count);

/* ---- hosting ---- */
typedef struct lobby_host_info {
    net_addr pub;              /* our internet address (net_link_public) */
    char lan[64];              /* "192.168.1.20:7777" ("" if unknown) */
    const char *name, *pilot;
    int mode;                  /* 0 VS, 1 / 2 co-op against that many AI, 3 Rogue Arena co-op,
                                  4 / 5 QUICK MATCH versus / co-op (quick_match.h) */
    int stage, build;
    const char *import_dir;    /* for the data check */
} lobby_host_info;
void lobby_host_begin(const lobby_host_info *h);
/* Each frame while waiting. Returns 1 with a joiner's address (and their
 * pilot name) the first time each one is seen. */
int  lobby_host_poll(uint64_t now_ms, net_addr *joiner, char *pilot, int pilot_size);
/* Closes the lobby (no-op if none). */
void lobby_host_end(void);
int  lobby_hosting(void);
/* Our lobby's id once the relay listed it (0 before). */
uint32_t lobby_host_id(void);
/* One line for the host's screen ("LOBBY: LISTED IN OPEN LOBBIES", ...). */
void lobby_host_line(char *out, int size, int *good);

/* ---- joining ---- */
/* Remembers which lobby we are joining; lobby_join_poll sends our address
 * once STUN knows it. */
void lobby_join_begin(uint32_t lobby_id);
void lobby_join_poll(const net_addr *me, const char *pilot);
void lobby_join_end(void);
/* 1 while a lobby join is under way (the guest's screen says so). */
int  lobby_joining(void);
/* 1: the relay passed our address on; -1: it said the lobby is gone; 0: not yet. */
int  lobby_join_state(void);

#endif
