#include "quick_match.h"
#include "net_lobby.h"

#include <SDL3/SDL.h>

#define LOOK_MS 5000          /* LOOK: at most this long for a first list */
#define JOIN_TRY_MS 12000     /* JOIN: no link after this long: host instead */
#define TRIED_MAX 8

static struct {
    int kind, step;
    uint64_t t0;              /* when QUICK MATCH was pressed (the wait counts from here) */
    uint64_t step_ms;         /* when this step began */
    uint32_t tried[TRIED_MAX];  /* lobbies we failed to join (not tried again) */
    int tried_n;
    uint32_t joining;
} Q;

static int wait_ms(void) {
    const char *e = SDL_getenv("ACR_QUICK_WAIT_MS");   /* testing */
    const int w = e ? SDL_atoi(e) : 30000;
    return w > 0 ? w : 30000;
}

void quick_begin(int kind, uint64_t now_ms) {
    SDL_zero(Q);
    Q.kind = kind == QUICK_COOP ? QUICK_COOP : QUICK_VS;
    Q.step = QS_LOOK;
    Q.t0 = Q.step_ms = now_ms;
    SDL_Log("quick match: %s, looking for a pilot (AI after %d s)", Q.kind == QUICK_COOP ? "co-op" : "versus", wait_ms() / 1000);
}
void quick_end(void) { SDL_zero(Q); }
int quick_kind(void) { return Q.step ? Q.kind : QUICK_OFF; }
int quick_step(void) { return Q.step; }
void quick_set_step(int step, uint64_t now_ms) { Q.step = step; Q.step_ms = now_ms; }
int quick_waited_s(uint64_t now_ms) { return (int)((now_ms - Q.t0) / 1000); }
int quick_wait_s(void) { return wait_ms() / 1000; }
static int due(uint64_t now_ms) { return now_ms - Q.t0 >= (uint64_t)wait_ms(); }

static int tried(uint32_t id) {
    for (int i = 0; i < Q.tried_n; ++i) if (Q.tried[i] == id) return 1;
    return 0;
}
/* The joinable quick lobby of our kind with the smallest id (both sides of
 * a crossing pick the same one), other than `own`. */
static int best(const net_found *lob, int n, uint32_t own, net_found *pick) {
    int k = -1;
    for (int i = 0; i < n; ++i) {
        const net_found *g = &lob[i];
        if (g->quick != Q.kind || !g->same_build || !g->same_data || g->id == own || tried(g->id)) continue;
        if (k < 0 || g->id < lob[k].id) k = i;
    }
    if (k < 0) return 0;
    *pick = lob[k];
    Q.joining = pick->id;
    return 1;
}

quick_action quick_look(uint64_t now_ms, int lobby_state, const net_found *lob, int n, net_found *pick) {
    if (Q.step != QS_LOOK) return QA_NONE;
    if (lobby_state == LOBBY_NO_RELAY) return QA_AI;
    if (lobby_state == LOBBY_OK && best(lob, n, 0, pick)) return QA_JOIN;
    if (lobby_state == LOBBY_OK && now_ms - Q.step_ms >= 600) return QA_HOST;   /* (a fresh list, not one from before) */
    if (now_ms - Q.step_ms >= LOOK_MS) return due(now_ms) ? QA_AI : QA_HOST;    /* relay slow / unreachable: host anyway */
    return QA_NONE;
}

quick_action quick_host_tick(uint64_t now_ms, uint32_t own_id, const net_found *lob, int n, net_found *pick) {
    if (Q.step != QS_HOST) return QA_NONE;
    if (due(now_ms)) return QA_AI;
    if (own_id && now_ms - Q.step_ms >= 1500) {
        net_found g;
        if (best(lob, n, own_id, &g) && g.id < own_id) { *pick = g; return QA_JOIN; }
        Q.joining = 0;
    }
    return QA_NONE;
}

quick_action quick_join_tick(uint64_t now_ms, int gone) {
    if (Q.step != QS_JOIN) return QA_NONE;
    if (gone || now_ms - Q.step_ms >= JOIN_TRY_MS) {
        if (Q.tried_n < TRIED_MAX && Q.joining) Q.tried[Q.tried_n++] = Q.joining;
        Q.joining = 0;
        return due(now_ms) ? QA_AI : QA_HOST;
    }
    if (due(now_ms) && now_ms - Q.step_ms >= 4000) return QA_AI;   /* (a join just started gets a few seconds) */
    return QA_NONE;
}

void quick_text(char *out, int size, uint64_t now_ms, const char *lobby_line, const char *joining) {
    const int left = quick_wait_s() - quick_waited_s(now_ms);
    char head[96];
    if (joining && joining[0]) SDL_snprintf(head, sizeof head, "FOUND %.20s. JOINING...", joining);
    else SDL_snprintf(head, sizeof head, "LOOKING FOR A PILOT...  %d S", quick_waited_s(now_ms));
    SDL_snprintf(out, (size_t)size, "%s\n\n%s\n%s\n\n%s\n\nB / ESC: CANCEL", head,
                 Q.kind == QUICK_COOP ? "CO-OP: THE TWO OF YOU AGAINST 2 AI ACS." : "VERSUS: ONE ON ONE.",
                 left > 0 ? (Q.kind == QUICK_COOP ? "NOBODY YET? AN AI WINGMAN JOINS YOU SOON."
                                                   : "NOBODY YET? AN AI GHOST PILOT STEPS IN SOON.")
                          : "STARTING WITH AN AI PILOT...",
                 lobby_line && lobby_line[0] ? lobby_line : "");
}

const char *quick_result_line(int kind, int result) {
    if (kind == QUICK_COOP)
        return result == 1 ? "QUICK CO-OP WITH AN AI WINGMAN: WON. NOTHING BOOKED." :
               result == 3 ? "QUICK CO-OP WITH AN AI WINGMAN: DRAW. NOTHING BOOKED." :
                             "QUICK CO-OP WITH AN AI WINGMAN: LOST. NOTHING BOOKED.";
    return result == 1 ? "QUICK MATCH VS AI: YOU WON. NOTHING BOOKED." :
           result == 3 ? "QUICK MATCH VS AI: DRAW. NOTHING BOOKED." :
                         "QUICK MATCH VS AI: YOU LOST. NOTHING BOOKED.";
}
