/* Partner invites (docs/NETPLAY.md#partner-invites; design: two full hubs,
 * one per player). Each player browses their own hub. Either one picks an
 * Arena opponent, a mission, Rogue Arena or Versus and says WAIT FOR
 * PARTNER: that sends an OFFER. The partner sees it pinned at the top of
 * the matching menu and presses READY; the picker answers with LAUNCH
 * (carrying the fight's seed) and both games start. The picker can CANCEL
 * while waiting. The fight runs on the picker's progress; each player's
 * result goes on their own save.
 *
 * No sockets or clocks in here: every call that has something to say
 * writes one message into `out` and returns its length (0 = nothing to
 * send). The caller moves it: net_link_msg_send between PCs, or straight
 * into the other player's acr_invite_recv in split screen. Messages are
 * whole and in order (acr_msg.h), so nothing here resends.
 *
 * Message: 'I', op, then op's fields (little endian):
 *   'O' offer   seq u32, kind u8, id u32, arg u32, label (zero-ended)
 *   'X' cancel  seq u32
 *   'Y' ready   seq u32   (partner: yes to the picker's offer `seq`)
 *   'L' launch  seq u32, seed u32
 * A seq names one offer; a ready or launch for an offer that has since
 * been replaced or cancelled is ignored, so crossing messages are safe. */
#ifndef ACR_INVITE_H
#define ACR_INVITE_H

#include <stdint.h>

#define ACR_INVITE_LABEL 48
#define ACR_INVITE_MSG_MAX (2 + 4 + 1 + 4 + 4 + ACR_INVITE_LABEL)
#define ACR_INVITE_TAG 'I'   /* first byte: tells these apart from other menu messages */

typedef enum acr_invite_kind {
    ACR_INVITE_NONE = 0,
    ACR_INVITE_ARENA,      /* id: the opponent (picker's ladder), arg: the arena */
    ACR_INVITE_MISSION,    /* id: the mission, arg: unused */
    ACR_INVITE_ROGUE,      /* Rogue Arena co-op on the picker's run */
    ACR_INVITE_VERSUS,     /* id: the stage, arg: rules; no GO SOLO for this one */
} acr_invite_kind;

typedef struct acr_invite_offer {
    uint32_t seq;
    uint8_t  kind;         /* acr_invite_kind */
    uint32_t id, arg;
    char     label[ACR_INVITE_LABEL];   /* shown on the partner's listing */
} acr_invite_offer;

typedef enum acr_invite_event {
    ACR_INVITE_EV_NONE = 0,
    ACR_INVITE_EV_OFFER,     /* the partner's offer is new or changed: show it (acr_invite.theirs) */
    ACR_INVITE_EV_GONE,      /* the partner's offer was cancelled: take the listing away */
    ACR_INVITE_EV_LAUNCH,    /* start the fight: acr_invite.launch, seed in launch_seed */
} acr_invite_event;

typedef struct acr_invite {
    uint32_t next_seq;       /* this side's offer numbers */
    acr_invite_offer mine;   /* our open offer (kind NONE: none) */
    acr_invite_offer theirs; /* the partner's open offer (kind NONE: none) */
    uint32_t ready_for;      /* we said READY to theirs with this seq (0: no) */
    acr_invite_offer launch; /* the offer being launched (after EV_LAUNCH) */
    uint32_t launch_seed;
    int launch_mine;         /* 1: it's our offer (our progress), 0: the partner's */
} acr_invite;

/* `side`: 0 or 1, keeps the two sides' seq numbers apart. */
void acr_invite_init(acr_invite *v, int side);

/* We pick something and wait for the partner. Replaces our open offer and
 * drops a READY we had given the partner's. */
int acr_invite_offer_send(acr_invite *v, acr_invite_kind kind, uint32_t id, uint32_t arg,
                          const char *label, uint8_t out[ACR_INVITE_MSG_MAX]);
/* We stop waiting (B). 0 if we had nothing open. */
int acr_invite_cancel(acr_invite *v, uint8_t out[ACR_INVITE_MSG_MAX]);
/* READY on the partner's listing. Our own open offer is withdrawn (one
 * thing at a time): call acr_invite_cancel first if we had one. 0 if the
 * partner has no offer open. */
int acr_invite_ready(acr_invite *v, uint8_t out[ACR_INVITE_MSG_MAX]);

/* A message from the partner. May write an answer into out (*out_len, 0
 * when none): the picker's LAUNCH, sent when the partner's READY arrives;
 * `seed` is used for it. Returns what to do on screen. */
acr_invite_event acr_invite_recv(acr_invite *v, const uint8_t *msg, int len, uint32_t seed,
                                 uint8_t out[ACR_INVITE_MSG_MAX], int *out_len);

/* After EV_LAUNCH, or when the partner disconnects: everything open goes. */
void acr_invite_clear(acr_invite *v);

#endif
