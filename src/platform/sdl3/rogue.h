/* Rogue Arena screens for the PC build: SOLO / CO-OP, the start menu, the hub (NEXT
 * BATTLE, SWAP PARTS, STAGE, GARAGE), the VS screen, the prize screen, the
 * loss and victory screens. The run's rules are in src/gen1/acr_gen1_rogue.c;
 * this file draws them, keeps the run file and hands fights to main.c.
 * Controller first; the keyboard mirrors it (garage_action). */
#ifndef ROGUE_H
#define ROGUE_H

#include "garage.h"
#include "net_link.h"
#include "acr_gen1_boon.h"

typedef enum rogue_command {
    RC_NONE,
    RC_FIGHT,       /* start the fight in rogue_fight_info() */
    RC_GARAGE,      /* open the run's garage (assembly only) */
    RC_LEAVE,       /* back to the main garage menu */
    RC_NETWORK,     /* co-op: open NETWORK with ROGUE ARENA CO-OP picked */
    RC_NET_CLOSE,   /* online co-op is over: close the link */
    RC_COOP_OFFER,  /* CO-OP picked with a hub partner there: offer it to them (main.c's invite) */
    RC_COOP_CANCEL  /* ... B on the waiting box: the offer is withdrawn */
} rogue_command;

#define ROGUE_FIGHT_MAX 9   /* 4 co-op players + a bonus round's 5 */
#define ROGUE_PLAYERS_MAX 4
typedef struct rogue_fight {
    /* Solo and the Arena: 0 the player, 1 the opponent. Co-op (humans 2):
     * 0 player 1, 1 player 2, 2 and 3 the pair (fighters 4), or the final
     * duel, player 1 against player 2 (fighters 2). A Rogue Arena bonus
     * round (bonus > 0): solo, the player against fighters 1 and 2
     * (fighters 3); co-op, the two against fighters 2-4 (fighters 5).
     * Co-op with 3-4 players on one PC (2026-12-15, humans 3-4): the
     * players are fighters 0 .. humans-1, the rung's opponents after them
     * (fighters 2 * humans; a bonus round 2 * humans + 1); the final duel
     * (fighters == humans) is a free-for-all. */
    int parts[ROGUE_FIGHT_MAX][SLOT_COUNT];
    uint8_t colours[ROGUE_FIGHT_MAX][4][3];
    uint8_t plus[ROGUE_FIGHT_MAX];     /* Human PLUS level (0 none, 9 full) */
    acr_gen1_ai_profile ai;            /* the opponent's pilot (solo, the Arena) */
    acr_gen1_ai_profile pair_ai[ROGUE_FIGHT_MAX - 2];   /* fighters 2 and up's pilots */
    int stage;                         /* stage id */
    int humans;                        /* 0 or 1 solo / the Arena, 2-4 co-op */
    int fighters;                      /* co-op: 4 against a pair, 2 the duel; a bonus round 3 / 5 */
    char name[ROGUE_FIGHT_MAX][48];
    uint32_t emblem[ROGUE_FIGHT_MAX];  /* each AC's shoulder emblem (texture, 0 none) */
    /* Rogue Arena bonus rounds (2026-12-15): 1 + the round (0 = an ordinary
     * fight); each player's upgrades (acr_gen1_boon.h), applied to the AC
     * before the fight (fighters 0, and 1 in co-op). */
    int bonus;
    uint8_t boons[ROGUE_PLAYERS_MAX][ACR_GEN1_BOON_COUNT];
    /* Rogue Arena variety (2026-12-16, acr_gen1_rogue_mod.h), solo ladder
     * fights only (0 elsewhere): the fight's condition (both sides) and
     * whether fighter 1 is an ELITE / CHAMPION rival (its AP boost; its
     * Human PLUS and skill are already in plus[1] / ai). */
    int cond;
    int rival;
    /* Online co-op (online 1): this PC's player (0 host, 1 guest), the
     * fight's random seed (the host's), the input delay. The fight runs on
     * rollback, the pair's pilots inside the match. */
    int online;
    int net_local;
    uint32_t net_seed;
    int net_delay;
} rogue_fight;

/* main.c draws the ACs of the VS and victory screens: build `parts` in
 * `colours`, inside the HUD box (x, y, w, h) of the 480-high grid, the top
 * `frac` of the AC showing (1 = all of it), turned `yaw` radians from
 * facing the viewer, on its back when `lying`, `shade` 0..1 of its normal
 * light. The drawer leaves the HUD set up again for 2D. */
typedef void (*rogue_ac_drawer)(const int parts[SLOT_COUNT], const uint8_t colours[4][3], float x, float y,
                                float w, float h, float frac, float yaw, int lying, float shade);
void rogue_set_ac_drawer(rogue_ac_drawer fn);
/* main.c draws one part turning (the garage's part models) for the
 * preparation's preview pane, on the HUD grid. */
typedef void (*rogue_part_drawer)(int cat, int index, float x, float y, float w, float h);
void rogue_set_part_drawer(rogue_part_drawer fn);

/* Reads the opponents and part info from the import. 0 = the import has
 * no arena opponents yet (an older import: re-import the disc). */
int rogue_init(const char *import_dir, const acr_gen1_catalog *cat,
               char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]);
/* Whose solo run it is: the save file in use (its path). Call before
 * rogue_open / rogue_open_coop. Each save has its own solo run; the co-op
 * run is one for the PC (owner, 2026-12-02). */
void rogue_set_save(const char *save_path);
/* From the garage's ROGUE ARENA: the start menu. Names for a new run. */
void rogue_open(const char *pilot, const char *ac);
/* Straight into CO-OP (the partner said READY to the offer). */
void rogue_open_coop(const char *pilot, const char *ac);
/* A hub partner is there (multiplayer step 6; two hubs on this PC): CO-OP
 * on the SOLO / CO-OP screen offers the run to them (RC_COOP_OFFER) and
 * shows the waiting box until rogue_partner_wait(0) or B (RC_COOP_CANCEL). */
void rogue_set_partner(int on);
void rogue_partner_wait(int on);
rogue_command rogue_input(garage_action a);
/* Draws the current screen on the HUD grid (480 high, `hud_w` wide). */
void rogue_draw(float hud_w, int elapsed_ms);

const rogue_fight *rogue_fight_info(void);
/* The VS screen is done (the count ran out, or was skipped, and the
 * shutters are shut): start the fight. */
int rogue_vs_due(void);
/* The fight is over: 1 the player won, 2 lost, 3 draw (a loss), as
 * acr_gen1_battle_result. */
void rogue_fight_over(int result);
/* Before rogue_fight_over / rogue_coop_fight_over: each player's weapon
 * traits (acr_gen1_boon_traits), so a bonus round's prize fits the build. */
void rogue_bonus_traits(const unsigned traits[], int n);
/* A co-op fight is over (rogue_fight_info()->humans >= 2): the result as
 * acr_gen1_battle_result (1 the players' team / player 1 in the duel, 2 the
 * pair / player 2, 3 a draw) and whose AC was destroyed (bit p = player p).
 * Online, 0 means the fight was abandoned (a player left, the connection
 * was lost): it doesn't count, and the session ends. */
void rogue_coop_fight_over(int result, unsigned down);
/* The 3-4 player final duel (a free-for-all) is over: the players in the
 * order they finished, the winner first (then the last one down); draw =
 * nobody was left standing (fought again). */
void rogue_coop_ffa_over(const uint8_t order[ROGUE_PLAYERS_MAX], int draw);
/* Controllers connected on this PC (main.c, every frame): the 3-4 player
 * screens say when one is missing. */
void rogue_set_pads(int n);

/* Online co-op (docs/ROGUE-ARENA-COOP.md): the link is connected with
 * ROGUE ARENA CO-OP picked; the co-op screens take it from here (the host
 * keeps the run). main.c keeps the link and closes it on RC_NET_CLOSE. */
void rogue_coop_online_begin(net_link *link, const net_match_info *info);
/* The same from a hub link (multiplayer step 6): `picker` (this PC offered
 * it) keeps the run and is its player 1, whichever side of the link they
 * are. Leaving tells the partner, who leaves too; RC_NET_CLOSE then means
 * "back to the hubs" and main.c keeps the link. rogue_coop_net_why() is
 * the line to show there. rogue_coop_net_tell_left: the picker could not
 * open the run (they had left the screen): the partner's side ends. */
void rogue_coop_hub_begin(net_link *link, const net_match_info *info, int picker);
const char *rogue_coop_net_why(void);
void rogue_coop_net_tell_left(net_link *link);
/* Once a frame while the co-op screens or an online co-op fight are on:
 * messages, the connection, timers. RC_FIGHT starts the fight in
 * rogue_fight_info(); RC_NET_CLOSE ends the online session. */
rogue_command rogue_tick(uint64_t now_ms, int in_fight);
/* Online co-op fight, the guest: the host has sent the result (as
 * rogue_coop_fight_over takes it). 1 = it came. */
int rogue_coop_net_result(int *result, int *p1_down, int *p2_down);
/* Online co-op: this PC is in a session. */
int rogue_coop_online(void);

/* The run's garage (assembly) and its catalogue (prices in P, no shop). */
garage_data rogue_garage_data(void);
/* Back from the run's garage: saves. */
void rogue_garage_done(void);
/* The player's AC as the hub shows it (parts and colours); 0 = no run. */
int rogue_player_ac(int parts[SLOT_COUNT], uint8_t colours[4][3]);

#endif
