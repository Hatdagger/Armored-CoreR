/* Partner invites: see acr_invite.h. */
#include "acr_invite.h"

#include <string.h>

static void put32(uint8_t *b, uint32_t v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); b[2] = (uint8_t)(v >> 16); b[3] = (uint8_t)(v >> 24); }
static uint32_t get32(const uint8_t *b) { return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24; }

void acr_invite_init(acr_invite *v, int side) {
    memset(v, 0, sizeof *v);
    /* odd on side 0, even on side 1, never 0 */
    v->next_seq = side ? 2u : 1u;
}

static int head(uint8_t *out, char op, uint32_t seq) {
    out[0] = ACR_INVITE_TAG;
    out[1] = (uint8_t)op;
    put32(out + 2, seq);
    return 6;
}

int acr_invite_offer_send(acr_invite *v, acr_invite_kind kind, uint32_t id, uint32_t arg,
                          const char *label, uint8_t out[ACR_INVITE_MSG_MAX]) {
    if (kind <= ACR_INVITE_NONE || kind > ACR_INVITE_VERSUS) return 0;
    acr_invite_offer *o = &v->mine;
    memset(o, 0, sizeof *o);
    o->seq = v->next_seq;
    v->next_seq += 2;
    if (!v->next_seq) v->next_seq = (o->seq & 1u) ? 1u : 2u;
    o->kind = (uint8_t)kind;
    o->id = id;
    o->arg = arg;
    if (label) {
        size_t n = strlen(label);
        if (n >= ACR_INVITE_LABEL) n = ACR_INVITE_LABEL - 1;
        memcpy(o->label, label, n);
    }
    v->ready_for = 0;   /* our new pick replaces any yes we gave */
    int n = head(out, 'O', o->seq);
    out[n++] = o->kind;
    put32(out + n, id); n += 4;
    put32(out + n, arg); n += 4;
    const size_t ln = strlen(o->label);
    memcpy(out + n, o->label, ln + 1);
    return n + (int)ln + 1;
}

int acr_invite_cancel(acr_invite *v, uint8_t out[ACR_INVITE_MSG_MAX]) {
    if (v->mine.kind == ACR_INVITE_NONE) return 0;
    const uint32_t seq = v->mine.seq;
    memset(&v->mine, 0, sizeof v->mine);
    return head(out, 'X', seq);
}

int acr_invite_ready(acr_invite *v, uint8_t out[ACR_INVITE_MSG_MAX]) {
    if (v->theirs.kind == ACR_INVITE_NONE) return 0;
    v->ready_for = v->theirs.seq;
    return head(out, 'Y', v->theirs.seq);
}

void acr_invite_clear(acr_invite *v) {
    memset(&v->mine, 0, sizeof v->mine);
    memset(&v->theirs, 0, sizeof v->theirs);
    v->ready_for = 0;
}

acr_invite_event acr_invite_recv(acr_invite *v, const uint8_t *msg, int len, uint32_t seed,
                                 uint8_t out[ACR_INVITE_MSG_MAX], int *out_len) {
    if (out_len) *out_len = 0;
    if (!msg || len < 6 || msg[0] != ACR_INVITE_TAG) return ACR_INVITE_EV_NONE;
    const uint32_t seq = get32(msg + 2);
    switch (msg[1]) {
    case 'O': {
        if (len < 6 + 1 + 4 + 4 + 1) return ACR_INVITE_EV_NONE;
        acr_invite_offer o;
        memset(&o, 0, sizeof o);
        o.seq = seq;
        o.kind = msg[6];
        if (o.kind <= ACR_INVITE_NONE || o.kind > ACR_INVITE_VERSUS) return ACR_INVITE_EV_NONE;
        o.id = get32(msg + 7);
        o.arg = get32(msg + 11);
        int ln = len - 15;
        if (ln > ACR_INVITE_LABEL - 1) ln = ACR_INVITE_LABEL - 1;
        memcpy(o.label, msg + 15, (size_t)ln);
        o.label[ln] = 0;
        o.label[ACR_INVITE_LABEL - 1] = 0;
        v->theirs = o;
        v->ready_for = 0;
        return ACR_INVITE_EV_OFFER;
    }
    case 'X':
        if (v->theirs.kind == ACR_INVITE_NONE || v->theirs.seq != seq) return ACR_INVITE_EV_NONE;
        memset(&v->theirs, 0, sizeof v->theirs);
        v->ready_for = 0;
        return ACR_INVITE_EV_GONE;
    case 'Y':
        /* the partner said yes to our offer: launch it, if it's still the one */
        if (v->mine.kind == ACR_INVITE_NONE || v->mine.seq != seq) return ACR_INVITE_EV_NONE;
        v->launch = v->mine;
        v->launch_seed = seed;
        v->launch_mine = 1;
        if (out && out_len) {
            int n = head(out, 'L', seq);
            put32(out + n, seed);
            *out_len = n + 4;
        }
        acr_invite_clear(v);
        return ACR_INVITE_EV_LAUNCH;
    case 'L':
        if (len < 10 || !v->ready_for || v->ready_for != seq || v->theirs.seq != seq) return ACR_INVITE_EV_NONE;
        v->launch = v->theirs;
        v->launch_seed = get32(msg + 6);
        v->launch_mine = 0;
        acr_invite_clear(v);
        return ACR_INVITE_EV_LAUNCH;
    default:
        return ACR_INVITE_EV_NONE;
    }
}
