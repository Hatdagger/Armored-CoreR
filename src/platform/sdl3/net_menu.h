/* MULTIPLAYER > NETWORK: LAN and online in one screen (2026-12-02 design,
 * project doc claude/multiplayer-shared-hub.md). Three tabs, switched with
 * the bumpers (L1/R1, Q/E), drawn like ASSEMBLY's tabs:
 *   LOBBIES  one list: games on this network (LAN) first, then open online
 *            lobbies; each tagged LAN / ONLINE; one seen both ways shows once.
 *   HOST     how people can find you (show on LAN, public online list,
 *            briefing code; direct IP always works), input delay, START.
 *   JOIN     type an address (direct IP) or enter a briefing code.
 * Big matches (2026-12-12, docs/BIG-MATCHES.md): HOST has a BIG MATCH part
 * (mode: versus or a co-op mission; ACs / players, teams, stage, HOST A BIG
 * MATCH); JOIN joins one at the address.
 * No game type or stage is picked here any more: once connected, each
 * player has their own hub and picks what to play there.
 * Controller first (the address has an on-screen picker); the keyboard can
 * type the address too. The caller does the networking. */
#ifndef NET_MENU_H
#define NET_MENU_H

#include "garage.h"
#include "net_link.h"

#define NET_MENU_FOUND 8
#define NET_MENU_LIST 10                 /* LOBBIES rows (LAN + online merged) */
#define NET_MENU_LOBBIES 6                /* open lobbies shown (online) */
#include "stage_list.h"
#define NET_MENU_STAGES STAGE_LIST_VERSUS_N   /* (25; 39 in Gen 2 builds) */
#define NET_MODE_ROGUE 3                 /* net_menu.coop_ai: Rogue Arena co-op */
#define NET_MENU_MISSIONS 64              /* big match co-op missions offered */
#define NET_MENU_COOP_MAX 4               /* players in a big match co-op mission */
#define NET_MENU_VS_MAX 8                 /* players in a versus mission (4 a side) */
#define NET_MENU_ARENA_ID "ARENA"         /* MODE's co-op Arena entry in big_mission_id */

typedef enum net_menu_command {
    NM_NONE, NM_HOST, NM_JOIN, NM_BACK,
    NM_HOST_ONLINE,              /* host over the internet: show a mission briefing */
    NM_JOIN_BRIEF,               /* join over the internet: enter a mission briefing */
    NM_JOIN_LOBBY,               /* join an open lobby: address in join_to, lobby in join_lobby */
    NM_PARTY_HOST,               /* host a big match (net_party.h): big_acs, big_teams, the stage pick */
    NM_PARTY_JOIN,               /* join a big match: address in join_to */
    NM_QUICK                     /* QUICK MATCH (quick_match.h): the kind in quick */
} net_menu_command;

/* Kept for old callers: the screen is always everything now. */
enum { NET_KIND_ALL, NET_KIND_LAN, NET_KIND_ONLINE };
enum { NET_TAB_LOBBIES, NET_TAB_HOST, NET_TAB_JOIN, NET_TABS };

typedef struct net_menu {
    int kind;                        /* NET_KIND_ALL (kept for old callers) */
    int tab;                         /* NET_TAB_... */
    int host_lan;                    /* HOST: answer LAN searches (default on) */
    int host_list;                   /* HOST: list in the public online lobbies (default on) */
    int host_code;                   /* HOST: make a briefing code (default on) */
    int build;                       /* this copy's build number, shown on the page (0 = a local build) */
    int row;                         /* cursor */
    int stage_pick;                  /* index into the stage list */
    int stage_ok[NET_MENU_STAGES];   /* that stage is in this import */
    int delay;                       /* input delay to host with */
    int coop_ai;                     /* mode: 0 VS (1v1), 1 or 2: co-op against that many AI ACs,
                                        NET_MODE_ROGUE: Rogue Arena co-op (your run) */
    int ai_preset;                   /* co-op: the AI's style (ACR_GEN1_AI_BALANCED ...) */
    int big_acs;                     /* big match: ACs in it, players + AI (2..16) */
    int big_teams;                   /* big match: teams (2..16; 16 = free-for-all) */
    int big_mode;                    /* big match: 0 versus, k: mission big_mission_id[k - 1] */
    int big_missions;                /* missions offered (filled by the caller) */
    unsigned char big_mission_vs[NET_MENU_MISSIONS];   /* that entry is a versus mission (players on 2 sides) */
    char big_mission_id[NET_MENU_MISSIONS][8];
    char big_mission_name[NET_MENU_MISSIONS][28];
    /* Co-op Arena (2026-12-15): MODE's "CO-OP ARENA" entry (big_mission_id
     * NET_MENU_ARENA_ID): 2-4 players against as many copies of one arena
     * opponent. The caller fills big_foes and big_foe_label (arena_coop_at). */
    int big_foe;                     /* the opponent pick, 0 .. big_foes - 1 */
    int big_foes;
    char big_foe_label[48];
    char address[64];                /* join by address */
    int picker;                      /* address picker: which key */
    net_found found[NET_MENU_FOUND];
    int found_n;
    net_found lobbies[NET_MENU_LOBBIES];   /* open lobbies on the relay (net_lobby.h) */
    int lobby_n;
    int lobby_state;                 /* LOBBY_* */
    net_found list[NET_MENU_LIST];   /* LOBBIES tab: the merged list (net_menu_merge) */
    int list_lan[NET_MENU_LIST];     /* 1: found on this network */
    int list_n;
    uint32_t join_lobby;             /* NM_JOIN_LOBBY: the lobby picked */
    int quick;                       /* NM_QUICK: QUICK_VS or QUICK_COOP (quick_match.h); NM_JOIN_LOBBY: the lobby's (0 none) */
    char message[200];
    int message_ms;
} net_menu;

void net_menu_init(net_menu *m);
/* Builds the LOBBIES list from found[] and lobbies[]: LAN first; an online
 * lobby whose address or name+pilot matches a LAN game is dropped. */
void net_menu_merge(net_menu *m);
/* HOST: 1 when hosting needs the internet side (public list or a code). */
int net_menu_host_online(const net_menu *m);
/* The stage number of the current pick (27 Green Silo, 39 Ocean Platform, 0 open floor). */
int net_menu_stage(const net_menu *m);
const char *net_menu_stage_name(int stage);
/* The stage number of list entry i (0 .. NET_MENU_STAGES-1). */
int net_menu_stage_at(int i);

/* A menu action (from the pad, or the keyboard: `keyboard` makes OK on
 * the address row join at once). NM_JOIN: the address is in join_to. */
net_menu_command net_menu_input(net_menu *m, garage_action a, int keyboard, char *join_to, int join_size);
/* Typed text (keyboard), added to the address while its row is selected. */
void net_menu_text(net_menu *m, const char *text);
/* Keeps the big match picks in range (co-op: at most NET_MENU_COOP_MAX players,
 * a versus mission NET_MENU_VS_MAX). */
void net_menu_big_fit(net_menu *m);
/* MODE is the co-op Arena entry. */
int net_menu_big_arena(const net_menu *m);
/* Typing goes to the address now (letters shouldn't move the cursor). */
int net_menu_typing(const net_menu *m);
void net_menu_say(net_menu *m, const char *text);

void net_menu_draw(net_menu *m, float hud_w, int elapsed_ms);
/* A waiting / error screen: lines of text in a panel. */
void net_menu_draw_status(float hud_w, const char *title, const char *text);

#endif
