/* QUICK MATCH (NETWORK > LOBBIES, 2026-12-17, docs/NETPLAY.md#quick-match).
 *
 * One press finds someone to play with: VERSUS (1v1) or CO-OP (the two of
 * you against 2 AI ACs).
 *
 *  1. LOOK: the open lobbies on the relay (net_lobby.h). A joinable quick
 *     lobby of the same kind (same build and data) is joined at once.
 *  2. HOST: none, so this PC lists its own quick lobby (lobby mode 4 for
 *     versus, 5 for co-op) and waits. If another quick host of the same kind
 *     shows up meanwhile (two players pressed at once), the one with the
 *     larger lobby id joins the other, so the two meet instead of both
 *     waiting.
 *  3. AI: nobody came within the wait (30 s; ACR_QUICK_WAIT_MS for tests),
 *     or there is no lobby server: the fight starts offline against an AI
 *     ghost pilot (versus: a Community Arena player's AI if this PC has the
 *     list, else an arena AC), or with an AI wingman against 2 AI ACs
 *     (co-op). Always labelled AI. Booked nowhere and never recorded for
 *     AI pilot training.
 *
 * A real match found online is the classic direct match (no hubs): versus,
 * or co-op against 2 AI, on the host's stage. Co-op fights are never
 * recorded (more than two ACs), versus is a normal online 1v1.
 *
 * No sockets, drawing or game state in here: main.c does those. */
#ifndef QUICK_MATCH_H
#define QUICK_MATCH_H

#include <stdint.h>

#include "net_link.h"

enum { QUICK_OFF, QUICK_VS, QUICK_COOP };          /* the kind */
enum { QS_OFF, QS_LOOK, QS_HOST, QS_JOIN };        /* the step */
typedef enum { QA_NONE, QA_JOIN, QA_HOST, QA_AI } quick_action;

#define QUICK_LOBBY_MODE(kind) (3 + (kind))       /* the lobby's mode on the relay: 4 versus, 5 co-op */

void quick_begin(int kind, uint64_t now_ms);
void quick_end(void);
int  quick_kind(void);
int  quick_step(void);
void quick_set_step(int step, uint64_t now_ms);
/* LOOK, each frame: QA_JOIN with *pick, QA_HOST once the list was read (or
 * after 5 s), QA_AI when there is no lobby server. */
quick_action quick_look(uint64_t now_ms, int lobby_state, const net_found *lob, int n, net_found *pick);
/* HOST, each frame: QA_JOIN (*pick) when another quick host of our kind has
 * a smaller lobby id than ours (`own_id`), QA_AI when the wait is over. */
quick_action quick_host_tick(uint64_t now_ms, uint32_t own_id, const net_found *lob, int n, net_found *pick);
/* JOIN, each frame: QA_HOST when the join failed (`gone`: the lobby closed,
 * or no link after 12 s): host instead; QA_AI when the wait is over. */
quick_action quick_join_tick(uint64_t now_ms, int gone);
/* Whole seconds waited, and the wait. */
int  quick_waited_s(uint64_t now_ms);
int  quick_wait_s(void);
/* The waiting screen's text. */
void quick_text(char *out, int size, uint64_t now_ms, const char *lobby_line, const char *joining);
/* The line for the NETWORK screen after an AI fight. */
const char *quick_result_line(int kind, int result);

#endif
