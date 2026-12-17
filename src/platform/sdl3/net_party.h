/* PC network link for big matches (host-run, docs/BIG-MATCHES.md): one host
 * and up to 15 guests on one UDP port. The host is player 1 and runs the
 * match (acr_hostrun.h); guests talk only to the host. Rollback 1v1 and
 * co-op stay on net_link.h.
 *
 * Lobby (packets start "ACRP"):
 *   guest -> host  JOIN   data check, build, rules version, the guest's
 *                         parts, AC name, pilot name, paint, and the roster
 *                         version it holds whole. Sent 4 times a second.
 *   host  -> guest SEAT   the guest's seat, players, fighters, teams, stage,
 *                         roster version, started + random seed, and the
 *                         co-op mission's id ("" versus), the host's FIGHT INTRO,
 *                         the versus mission flag, the host's picks for the
 *                         empty co-op seats (version 7, 2026-12-17)
 *                  ENTRY  one seat's build, names and paint (only while the
 *                         guest lacks this roster version)
 *                  REFUSE with a reason (other game data, other build,
 *                         full, already started)
 *   guest -> host  LEAVE  gone from the lobby (also on closing)
 *   both ways      EMBLEM a piece of a player's emblem picture, asked for
 *                         at the end of SEAT / JOIN (version 5, 2026-12-15)
 * When the host starts, the roster is fixed and SEAT says started. A guest
 * starts once it holds the whole roster; the host once every guest has said
 * so (their JOIN carries the final roster version), or after 5 s with the
 * missing ones flown by the AI from the first step.
 *
 * During the match the link carries the host-run packets ('H','R'):
 * net_party_send / _recv, by seat. A JOIN that comes after the start (the
 * guest missed SEAT) is answered with SEAT again.
 *
 * Testing: fake lag and loss on what this side sends (--net-lag,
 * --net-loss), so several copies on one PC can feel a bad connection. */
#ifndef NET_PARTY_H
#define NET_PARTY_H

#include <stdint.h>

#include "net_link.h"   /* NET_PARTS, NET_NAME, NET_PAINT, NET_CONNECTING ..., net_data_check */

#define NET_PARTY_SEATS   16     /* = ACR_GEN1_MAX_FIGHTERS */
#define NET_PARTY_PORT    7779
#define NET_PARTY_WINGS   3      /* empty co-op seats at most (4 seats, the host in one) */
#define NET_PARTY_MISSION 8      /* a mission id with its end ("C35") */   /* its own port, so a big match and a 1v1 host can share a PC */

typedef struct net_party net_party;

typedef struct net_party_setup {
    int host;                     /* 1 host (player 1), 0 join */
    int port;                     /* host: port to listen on (0: NET_PARTY_PORT) */
    const char *join;             /* guest: "address[:port]" */
    int guest_port;               /* guest: bind this port (0: any) */
    const char *import_dir;       /* for the data checks */
    int build;                    /* this copy's build number (0: a local build, not checked) */
    int parts[NET_PARTS];
    const char *ac_name, *pilot_name;
    uint8_t paint[NET_PAINT];
    int stage;                    /* host: the stage (0: the open test floor) */
    int fighters;                 /* host: ACs in the match, players + AI (2..16; players beyond it are refused) */
    int teams;                    /* host: 2..16 (fighter k is on team k % teams) */
    const char *mission;          /* host: a co-op mission's id ("C35"; NULL / "": a versus match). The
                                     players are one side, the mission's enemies the other; no AI fill. */
    int intro;                    /* host: its FIGHT INTRO setting (a versus match shows the team intro) */
    int versus;                   /* host: the mission is flown players against players: seat k on side k % 2,
                                     side 1 at the mission's side_b_at (2026-12-13) */
    uint8_t wing[NET_PARTY_WINGS][2];   /* host: its own picks for a co-op match's empty seats, (arena, disc
                                     rank) each, 0 = none (the seed picks): wingmen.h, version 7 */
    int lag_ms, loss_pct;         /* testing */
    const uint8_t *emblem;        /* this player's emblem picture (acr_emblem_wire.h; NULL / 0: none) */
    int emblem_len;
} net_party_setup;

typedef struct net_party_info {
    int players;                  /* machines in the match (seats 0 .. players-1) */
    int fighters;                 /* ACs: players, then the AI's */
    int teams, stage;
    char mission[NET_PARTY_MISSION];   /* "" a versus match, else the co-op mission's id */
    int intro;                    /* the host's FIGHT INTRO: a versus match opens with the intro */
    int versus;                   /* a versus mission: seat k on side k % 2 */
    int local;                    /* our seat */
    uint8_t wing[NET_PARTY_WINGS][2];   /* the host's picks for the empty co-op seats (0, 0: the seed picks) */
    uint32_t seed;
    uint16_t missing;             /* host: seats whose PC never said it had started (the AI flies them) */
    int parts[NET_PARTY_SEATS][NET_PARTS];
    char name[NET_PARTY_SEATS][NET_NAME + 1];
    char pilot[NET_PARTY_SEATS][NET_NAME + 1];
    uint8_t paint[NET_PARTY_SEATS][NET_PAINT];
} net_party_info;

/* Seat `seat`'s emblem picture once it has come whole (acr_emblem_wire.h):
 * its length, 0 none or not yet. The pictures go round in the lobby (EMBLEM
 * packets, net_party.c), 2026-12-15. */
int net_party_emblem(const net_party *p, int seat, const uint8_t **data);

/* Opens the socket. NULL with a message in err on failure. */
net_party *net_party_open(const net_party_setup *s, char *err, int err_size);
/* Says goodbye (a lobby LEAVE; in a match, the caller sends the host-run
 * goodbye first) and closes. NULL is fine. */
void net_party_close(net_party *p);

/* Call each frame in the lobby. start: host only, start the match now (at
 * least one guest needed). Returns NET_CONNECTING, NET_STARTED (info
 * filled in) or NET_FAILED (net_party_error). status: lines to show. */
int net_party_lobby(net_party *p, uint64_t now_ms, int start, net_party_info *info, char *status, int status_size);
const char *net_party_error(const net_party *p);
int net_party_players(const net_party *p);   /* in the lobby now, the host included */

/* The match: host sends to seat `to` (1..), a guest to the host (to = 0).
 * recv returns the next host-run packet's length (0: none) and its seat. */
void net_party_send(net_party *p, int to, const void *data, int len, uint64_t now_ms);
int  net_party_recv(net_party *p, void *buf, int cap, int *from, uint64_t now_ms);
/* Lets held (fake-lag) packets go when their time comes; send and recv call it. */
void net_party_pump(net_party *p, uint64_t now_ms);
/* Milliseconds since seat `seat` was last heard (guest: the host's, any seat). */
uint64_t net_party_quiet_ms(const net_party *p, int seat, uint64_t now_ms);
/* Starts every quiet clock again (after loading the match). */
void net_party_touch(net_party *p, uint64_t now_ms);

#endif
