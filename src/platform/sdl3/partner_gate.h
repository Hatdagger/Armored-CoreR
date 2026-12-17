/* Split screen co-op: the step between "yes, sortie" and the fight, when
 * player 1 confirms a mission or an Arena challenge. Player 1 picks
 * SORTIE TOGETHER (WAIT FOR PLAYER 2 when player 2 sat the last one out)
 * or GO SOLO; going together needs player 2's A too (both agree). Player 2
 * can press A at any time on this screen: that quick-joins them, straight
 * into the launch once player 1 has said together. B (player 1) backs out;
 * B (player 2) says "not this one". */
#ifndef PARTNER_GATE_H
#define PARTNER_GATE_H

#include "garage.h"

#include <stdint.h>

typedef enum partner_result {
    PG_NONE,
    PG_TOGETHER,   /* both agreed: the fight with player 2 */
    PG_SOLO,       /* player 1 alone (player 2 sits this one out) */
    PG_BACK,       /* player 1 backed out: back to the confirmation */
} partner_result;

typedef struct partner_gate {
    int open;
    int p2_in;       /* player 2 played the last one (else they sat out / left) */
    int pick;        /* player 1's cursor: 0 together / wait, 1 solo */
    int waiting;     /* player 1 picked together: waiting for player 2's A */
    int p2_ok;       /* player 2 pressed A */
    int p2_no;       /* player 2 pressed B */
    char what[48];   /* "MISSION" / "ARENA FIGHT" */
    /* Network partner (multiplayer step 3): player 2's yes comes from their
     * PC (main.c feeds it as who = 1, GA_OK) and the texts say PARTNER.
     * blocked: why waiting for the partner can't be picked ("" = it can). */
    int online;
    int local;       /* ... the partner is the other hub on this PC (split screen's two hubs) */
    char blocked[64];
    /* Split screen (local, 2026-12-17, docs/WINGMEN.md "Split screen"): a
     * third row, AI WINGMEN < 0..2 >: the co-op's empty seats (four in all)
     * flown by ACR ARENA Ravens. Kept between fights (partner_gate_open
     * doesn't clear it). */
    int wings;       /* 0..PARTNER_WINGS_MAX */
} partner_gate;
#define PARTNER_WINGS_MAX 2

void partner_gate_open(partner_gate *g, int p2_in, const char *what);
partner_result partner_gate_input(partner_gate *g, int who, garage_action a);
void partner_gate_draw(const partner_gate *g, float hud_w);

/* ---- Multiplayer step 4: invites seen from the hubs ---- */

/* The picker's waiting box (online): what was offered, where the partner
 * finds it, B cancels. Also used by the VERSUS picker. */
void partner_wait_draw(float hud_w, const char *what, const char *where);

/* The pinned listing at the top of a menu (ARENA, MISSIONS): the partner's
 * open offer, e.g. "> PARTNER: MISSION 07  [READY]". Drawn in the strip
 * between the header and the screen's first panel. */
void partner_pin_draw(float hud_w, const char *label, int selected);

/* A small notice on any menu screen for a few seconds (a new offer, the
 * partner cancelling). */
void partner_notice(const char *text);
void partner_notice_draw(float hud_w);

/* MULTIPLAYER > VERSUS while linked: stage and time limit, then OFFER
 * (and the waiting box until the partner says READY; B cancels). */
typedef enum vs_pick_result { VP_NONE, VP_OFFER, VP_BACK, VP_CANCEL } vs_pick_result;
typedef struct vs_pick {
    int open;
    int row;        /* 0 stage, 1 time limit, 2 OFFER */
    int stage;      /* index into the stage list (net_menu's) */
    int rules;      /* VS_RULES_... */
    int waiting;    /* offered: the waiting box */
} vs_pick;
enum { VS_RULES_2MIN, VS_RULES_3MIN, VS_RULES_NONE, VS_RULES_COUNT };
int32_t vs_rules_round_ms(int rules);   /* 0 = no limit */
void vs_pick_set_dir(const char *import_dir);   /* which stages this import has */
void vs_pick_open(vs_pick *v, int stage_index);
vs_pick_result vs_pick_input(vs_pick *v, garage_action a);
void vs_pick_draw(const vs_pick *v, float hud_w);

#endif
