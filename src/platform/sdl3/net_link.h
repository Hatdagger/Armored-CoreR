/* PC network link for netplay: a UDP socket, the connect handshake and the
 * "same game data?" check. The match itself (rollback) is acr_rollback.
 *
 * Handshake (packets start "ACRH"):
 *   guest -> host  HELLO    data check, guest's parts, AC name, pilot name
 *   host  -> guest WELCOME  data check, both players' parts, stage, input
 *                           delay, random seed, AC names, mode (VS, or
 *                           co-op against 1 or 2 AI ACs, or Rogue Arena
 *                           co-op), the AI's style and the pilot names
 *                  REFUSE   with a reason (other game data, version, full)
 *   guest -> host  READY    stage loaded and its data matches
 * Each side repeats its packet until it hears the next one, so lost packets
 * only cost time. The guest starts the match on WELCOME; the host on READY
 * (or the guest's first match packet).
 *
 * Rogue Arena co-op keeps the link open between fights: menu messages
 * ("ACRM", acr_msg.h: whole, in order, sent again until they arrive) go
 * both ways with net_link_msg_send / _recv; fights use match packets as
 * any netplay match does.
 *
 * Testing: fake lag (each way), jitter and packet loss on what this side
 * sends, so two copies on one PC can feel a bad connection; and
 * ACR_NET_STRICT=1 makes an online host act like a strict router (nothing
 * gets in from an address it hasn't sent to), to test read-backs. */
#ifndef NET_LINK_H
#define NET_LINK_H

#include <stdint.h>

#define NET_PORT_DEFAULT 7777
#define NET_PARTS 12   /* the 11 part slots, then the option mask */
#define NET_NAME 20
#define NET_PAINT 48   /* the hangar paint: 4 part groups x 4 colours x RGB (0..63) */

/* [Gen2] A player's Gen 2 garage AC for online Gen 2 versus (Phase B step
 * B5, 2026-12-17): its AC2 parts by slot (acr_gen2_garage_ac's order and F
 * ids) and optional parts; the other PC builds the same AC from its own AC2
 * import (gen2_garage_net_build). check: gen2_garage_ac_check of the AC as
 * the sending PC built it, so a PC whose AC2 import differs is caught before
 * the fight. on 0: a Gen 1 AC. It travels at the end of the hub's build
 * message ('B', main.c HUB_SEND_BUILD). */
#define NET_GEN2_SLOTS 14
typedef struct net_gen2 {
    uint8_t  on;
    uint16_t slot[NET_GEN2_SLOTS];
    uint16_t options;
    uint32_t check;
    char     name[NET_NAME + 1];   /* its name in the Gen 2 garage (shown; not in the check) */
} net_gen2;
#define NET_GEN2_BYTES (1 + NET_GEN2_SLOTS * 2 + 2 + 4 + NET_NAME)
int  net_gen2_put(uint8_t *b, const net_gen2 *g);   /* NET_GEN2_BYTES */
void net_gen2_get(const uint8_t *b, net_gen2 *g);

typedef struct net_addr { uint8_t ip[4]; uint16_t port; } net_addr;

enum { NET_CONNECTING, NET_STARTED, NET_FAILED };

typedef struct net_link net_link;

typedef struct net_setup {
    int host;                     /* 1 host (player 1), 0 join (player 2) */
    int port;                     /* host: port to listen on */
    const char *join;             /* guest: "address[:port]" */
    const char *import_dir;       /* for the data check */
    int parts[NET_PARTS];         /* this player's build */
    const char *ac_name;
    int stage;                    /* host: the stage (0 = the open test floor) */
    int delay;                    /* host: input delay in steps */
    int coop_ai;                  /* host: 0 VS (1v1); 1 or 2: co-op against that many AI ACs */
    int ai_preset;                /* host: the AI's style (ACR_GEN1_AI_*) */
    int lag_ms, jitter_ms, loss_pct;   /* testing: fake bad connection on what we send */
    int guest_port;               /* guest: bind this port (0: any; testing) */
    int online;                   /* over the internet with briefing codes: find our internet
                                     address (STUN); the guest waits longer for the host */
    int rogue;                    /* host: Rogue Arena co-op (the run is the host's) */
    const char *pilot_name;
    uint8_t paint[NET_PAINT];     /* this player's paint (hangar colours) */
    int build;                    /* this copy's build number (0 = a local build: not checked) */
    int lan_hidden;               /* host: don't answer LAN searches (NETWORK > HOST > SHOW ON LAN off) */
    int intro;                    /* host: the pre-fight intro on (GRAPHICS > FIGHT INTRO; both PCs play the host's) */
} net_setup;

typedef struct net_match_info {
    int parts[2][NET_PARTS];      /* player 1's (host) and player 2's builds */
    char name[2][NET_NAME + 1];
    int stage, delay;
    int coop_ai, ai_preset;       /* see net_setup */
    int rogue;                    /* Rogue Arena co-op: menus and fights follow (rogue_coop.inc) */
    char pilot[2][NET_NAME + 1];
    uint8_t paint[2][NET_PAINT];  /* each player's paint, so both PCs draw both ACs alike */
    uint32_t seed;
    int local;                    /* our player: 0 or 1 */
    int intro;                    /* the host's FIGHT INTRO: VS fights start with the intro (rules.intro_ms) */
    net_gen2 gen2[2];             /* [Gen2] each player's Gen 2 AC for a VERSUS fight (on 0: Gen 1; main.c fills it in) */
} net_match_info;

/* Opens the socket. NULL with a message in err on failure. */
net_link *net_link_open(const net_setup *s, char *err, int err_size);
void net_link_close(net_link *l);     /* says goodbye to the other side first */

/* Call each frame while connecting: returns NET_CONNECTING, NET_STARTED
 * (info filled in) or NET_FAILED (message in net_link_error). `status` gets
 * a line to show while waiting. stage_check(stage) returns the data check
 * of that stage's files on this machine (0 if it's missing). */
int net_link_connect(net_link *l, uint64_t now_ms, net_match_info *info, char *status, int status_size);
const char *net_link_error(const net_link *l);

/* During the match: send a match packet / receive the next one (length, 0
 * when none). Packets from anyone but the other player are dropped. */
void net_link_send(net_link *l, const void *data, int len, uint64_t now_ms);
int  net_link_recv(net_link *l, void *buf, int cap, uint64_t now_ms);
/* Lets held (fake-lag) packets go when their time comes. */
void net_link_pump(net_link *l, uint64_t now_ms);
/* Starts the quiet clock again (after loading the match, say). */
void net_link_touch(net_link *l, uint64_t now_ms);
/* Milliseconds since anything came from the other player. */
uint64_t net_link_quiet_ms(const net_link *l, uint64_t now_ms);
/* Round trip in ms, from the handshake and match pings (0 = not known yet). */
int net_link_ping_ms(const net_link *l);

/* Rogue Arena co-op's menu messages (1 to ACR_MSG_MAX bytes; acr_msg.h).
 * send: 1 = queued, 0 = no room yet. recv: the next whole message's
 * length, 0 when none. */
int  net_link_msg_send(net_link *l, const void *data, int len);
int  net_link_msg_recv(net_link *l, void *buf, int cap);
/* Call once a frame while the link is open between fights (fight = 0:
 * reads the socket, dropping late match packets, noting a goodbye) and
 * during fights (fight = 1: net_link_recv reads; this only sends). Sends
 * the message packets due and pings. */
void net_link_service(net_link *l, uint64_t now_ms, int fight);
/* The other player said goodbye (closed the link). */
int  net_link_peer_left(const net_link *l);

/* The players' emblems (2026-12-15): each side's emblem picture
 * (acr_emblem_wire.h, len 0: none) goes to the other once the link is up,
 * as a menu message, and again whenever set_emblem gets a different one.
 * peer_emblem gives the other player's latest (length, 0 none or not yet;
 * gen counts arrivals). It comes in while the menu messages are read
 * (net_link_msg_recv), which hub, fight and Rogue Arena code all do. */
void net_link_set_emblem(net_link *l, const uint8_t *data, int len);
int  net_link_peer_emblem(const net_link *l, const uint8_t **data, int *gen);

/* Over the internet (briefing codes, acr_brief.h). The link asks public
 * STUN servers (ACR_STUN="host:port" overrides them, for tests) which
 * internet address and port this link's socket shows to the world.
 * Returns 1 once known, -1 if no server answered, 0 while asking. */
int net_link_public(const net_link *l, net_addr *out);
/* Host: the joiner's address from their reply. The host sends to it a few
 * times a second until they're connected, so the host's router lets the
 * joiner's packets in (both sides "punch" a hole at once). */
void net_link_punch(net_link *l, const net_addr *to);

/* Online links also ask the home router (UPnP) to forward a UDP port to
 * this PC (net_upnp.h), so the other player's first packet gets in. When it
 * works, net_link_public gives the router's address and that port, and
 * net_link_public waits for the router's answer (a few seconds at most).
 * The forward is taken away in net_link_close. */
enum {
    NET_ROUTER_NOT_ASKED,    /* not online */
    NET_ROUTER_ASKING,
    NET_ROUTER_OPENED,       /* forwarded; *ext_port is the outside port */
    NET_ROUTER_BEHIND,       /* forwarded, but that router is behind another one: not used */
    NET_ROUTER_REFUSED,      /* the router answered but wouldn't */
    NET_ROUTER_NONE          /* no UPnP router answered */
};
int net_link_router(const net_link *l, int *ext_port);

/* LAN discovery: a host waiting for player 2 announces itself once a
 * second on the local network (UDP broadcast to port NET_BEACON_PORT, and
 * to this PC itself); the finder lists the hosts it hears. */
#define NET_BEACON_PORT 7778
typedef struct net_found {
    char addr[64];            /* "192.168.1.20:7777", ready for --join */
    char name[NET_NAME + 1];  /* the host's AC */
    char pilot[NET_NAME + 1]; /* the host's pilot (open lobbies; "" on the LAN list) */
    int stage;
    int coop_ai;              /* the host's mode: 0 VS, else co-op against that many AI */
    int rogue;                /* the host plays Rogue Arena co-op */
    int quick;                /* a QUICK MATCH lobby (quick_match.h): 1 versus, 2 co-op; 0 not one */
    int same_data;            /* its game data matches ours */
    int same_build;           /* the same build of the game as this one (else it can't be joined) */
    int build;                /* its build number (0 = not known) */
    int this_pc;              /* the host is another copy on this PC */
    uint32_t id;
    uint64_t seen_ms;
} net_found;
typedef struct net_finder net_finder;
net_finder *net_finder_open(const char *import_dir, int build);
void net_finder_close(net_finder *f);
/* Hosts heard in the last 3 seconds (at most max); returns the count. */
int net_finder_poll(net_finder *f, uint64_t now_ms, net_found *out, int max);

/* This PC's address on the local network ("192.168.1.20"), for the host to
 * tell the other player; "" if unknown. */
void net_local_address(char *out, int size);

/* The data check: a hash of the import's part and motion files (what both
 * machines' fights are built from), and of a stage's files. */
uint32_t net_data_check(const char *import_dir);
uint32_t net_stage_check(const char *import_dir, int stage);
/* The same for any folder of the import ("arena": Rogue Arena's opponents). */
uint32_t net_tree_check(const char *import_dir, const char *sub);

#endif
