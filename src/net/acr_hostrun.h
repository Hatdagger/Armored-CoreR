/* Host-run netplay: up to 16 machines, one player each, for big matches
 * (2026-12-12, docs/BIG-MATCHES.md). Rollback (acr_rollback.h) is the 1v1
 * mode and lockstep (acr_lockstep.h) the 2-4 machine LAN mode; neither holds
 * up with many players (rollback re-runs on every late pad, lockstep waits
 * for the slowest machine).
 *
 * The host decides. It runs the match at its own pace and never waits:
 * for each step it takes every guest's pad if it has come in time, else the
 * guest's last pad (held controls kept; a press that came late is used at
 * the next step), and sends every guest the pads it used. Each guest runs
 * the same match from those pads (the fight is deterministic), so all
 * machines end up with the host's fight, step for step.
 *
 * A guest shows its own controls at once: it runs ahead of the host's
 * pads by guessing (its own real pads, everyone else's held), from the last
 * step it has from the host, each frame (as rollback does, against one
 * authority). The guest's clock is kept a little ahead of the host's, so its
 * pads reach the host before the host runs their step (acr_hr_adjust).
 *
 * - Player p flies fighter p; player 0 is the host. Guests talk only to the
 *   host (one connection each).
 * - Host to guest: the pads of each step, sent again until the guest says it
 *   has them; a step's pads are sent as the ones that changed since the step
 *   before (held controls cost nothing), so a 16-player step is usually a
 *   few bytes.
 * - A player who leaves (acr_hr_drop on the host, or their goodbye) is flown
 *   by the AI from the next step (rules.ai[p]); every machine switches at
 *   the same step, as the host's pads carry the AI mask.
 * - Desync check: every ACR_HR_HASH_EVERY steps the host sends a hash of the
 *   match; a guest compares it with its own and reports a mismatch.
 *
 * No sockets or clocks in here: the caller moves the packets and calls
 * acr_hr_tick once a step. */
#ifndef ACR_HOSTRUN_H
#define ACR_HOSTRUN_H

#include <stdint.h>

#include "acr_gen1_match.h"
#include "acr_rollback.h"   /* the pad: acr_rb_pad, acr_rb_pack, acr_rb_unpack, acr_rb_held */

#define ACR_HR_PLAYERS     ACR_GEN1_MAX_FIGHTERS   /* 16 */
#define ACR_HR_RING        256   /* steps of pads kept (over 4 s at 60) */
#define ACR_HR_WINDOW      40    /* steps a guest may run past the host's last pads it has (~0.66 s) */
#define ACR_HR_HASH_EVERY  60    /* steps between desync checks (1 s at 60) */
#define ACR_HR_HASHES      8
#define ACR_HR_PADS_MAX    40    /* a guest's own pads in one packet */
#define ACR_HR_LEAD        2     /* steps a guest's pads aim to reach the host early (at least; raised on a jittery link) */
#define ACR_HR_LEAD_MAX    12
/* Largest packets: a guest's 18 + 40 x 7; the host's header plus as many
 * steps as fit (a step is 4 bytes + 7 for each pad that changed). */
#define ACR_HR_GUEST_PACKET_MAX (18 + ACR_HR_PADS_MAX * ACR_RB_PAD_BYTES)
#define ACR_HR_PACKET_MAX  1200  /* what the host writes at most (under a usual UDP MTU) */

typedef struct acr_hr {
    int players;                          /* machines in the match: 2..ACR_HR_PLAYERS */
    int local;                            /* our player; 0 is the host */
    const acr_gen1_battle *start;
    acr_gen1_match_rules rules;           /* rules.ai_mask follows the steps run (players who left) */
    acr_gen1_match cur;                   /* the match as shown now (the host's: the real one) */
    uint32_t frame;                       /* the next step to show (= cur.frame) */

    /* The host's decisions: each step's pads and AI mask, as run. */
    acr_rb_pad step_pad[ACR_HR_RING][ACR_HR_PLAYERS];
    uint16_t   step_ai[ACR_HR_RING];
    uint32_t   step_for[ACR_HR_RING];     /* the step + 1 each slot holds (0 = empty) */

    /* Host: what came in from each guest. */
    acr_rb_pad in_pad[ACR_HR_PLAYERS][ACR_HR_RING];     /* pads by the step they were meant for */
    uint32_t   in_for[ACR_HR_PLAYERS][ACR_HR_RING];
    uint32_t   in_next[ACR_HR_PLAYERS];  /* the step after the newest pad from them (what we ask from) */
    acr_rb_pad last_used[ACR_HR_PLAYERS]; /* the pad each player's last step used */
    acr_rb_pad late_pad[ACR_HR_PLAYERS];  /* the newest pad that came after its step ran */
    uint8_t    late_new[ACR_HR_PLAYERS];  /* ... not used yet */
    uint32_t   acked[ACR_HR_PLAYERS];     /* each guest's first step it lacks, as it last said */
    int32_t    slack256[ACR_HR_PLAYERS];  /* how early their pads come, averaged, 1/256 steps (stats) */
    int32_t    late256[ACR_HR_PLAYERS];   /* percent of their recent steps run without their pad, x 256 */
    uint16_t   gone;                      /* bit p: player p left (the AI flies them) */
    uint16_t   ai_mask;                   /* the mask for the next step the host runs */
    uint32_t   seen_at[ACR_HR_PLAYERS];   /* host's frame when each guest was last heard from */

    /* Guest: the host's match as far as we have its pads. */
    acr_gen1_match conf;                  /* before step conf_frame */
    uint32_t conf_frame;
    uint32_t have_next;                   /* first step whose pads we lack */
    acr_gen1_match_rules conf_rules;      /* the rules as of conf_frame */
    acr_rb_pad own[ACR_HR_RING];          /* our own pads by step */
    uint32_t own_for[ACR_HR_RING];
    uint32_t host_frame;                  /* the host's step, as it last said */
    int32_t  my_slack256;                 /* how early our pads reach the host, as it last said */
    int32_t  target256;                   /* how early we aim to be: ACR_HR_LEAD, more while the host says we are late */
    uint32_t checked_at;                  /* the last host hash we compared */
    uint32_t pad_ack;                     /* the host has our pads before this step */
    uint32_t resims;                      /* steps run again (stats) */

    /* Desync checks */
    uint32_t hash_at[ACR_HR_HASHES], hash_val[ACR_HR_HASHES];   /* host: sent; guest: our own, by step */
    uint8_t  hash_have[ACR_HR_HASHES];
    uint32_t host_hash_frame, host_hash;  /* guest: the host's latest */
    uint32_t desync_frame;                /* first step found out of step + 1 (0 = fine) */
    uint16_t desync_from;                 /* host: the guests that reported one */
    uint32_t checks_ok;

    /* Stats for the screen and the tests */
    uint32_t waits, late, packets_in, packets_bad;
} acr_hr;

/* A new session. Every machine passes the same players, start and rules
 * (rules.ai[p] for every player: who flies them if they leave; rules.ai_mask
 * the seats the AI fills from the start). `local` is this machine's player. */
void acr_hr_init(acr_hr *hr, int players, int local, const acr_gen1_battle *start, const acr_gen1_match_rules *rules);

/* One step with our controls. Host: always runs. Guest: runs (1) unless it
 * is ACR_HR_WINDOW steps past the host's pads it has (0: call again next
 * frame, with the same pad). */
int acr_hr_tick(acr_hr *hr, acr_rb_pad local_pad);

/* Guest clock: -1 hold back one frame (our pads reach the host too early),
 * +1 run one extra step this frame (too late), 0 fine. Host: 0. */
int acr_hr_adjust(const acr_hr *hr);

/* Host: player p left or went silent: the AI flies them from the next step. */
void acr_hr_drop(acr_hr *hr, int p);

/* Packets. A guest writes to the host (to = 0) only; the host writes to
 * every guest. write returns the length (0: not a machine we send to, or no
 * room). read returns 1 for a valid packet, 2 for a goodbye, 0 for anything
 * else. Host packets are at most ACR_HR_PACKET_MAX bytes, a guest's
 * ACR_HR_GUEST_PACKET_MAX. */
int acr_hr_write(acr_hr *hr, int to, uint8_t *buf, int cap);
int acr_hr_write_bye(const acr_hr *hr, uint8_t *buf, int cap);
int acr_hr_read(acr_hr *hr, const uint8_t *buf, int len);

/* The pads (and AI mask) the host ran step f with, for replays: host any
 * step it still holds; guest the steps it has from the host. 0 if not held. */
int acr_hr_pads(const acr_hr *hr, uint32_t f, acr_rb_pad pads[ACR_HR_PLAYERS], uint16_t *ai_mask);

/* The steps the host has run (host), or the host's last pads we have (guest). */
static inline uint32_t acr_hr_confirmed(const acr_hr *hr) { return hr->local ? hr->have_next : hr->frame; }
/* The first step found out of step with the host, + 1 (0 = in step so far). */
static inline uint32_t acr_hr_desync(const acr_hr *hr) { return hr->desync_frame; }

#endif
