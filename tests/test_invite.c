/* Partner invites (acr_invite): offer -> ready -> launch on both sides;
 * cancel takes the listing away; crossing messages (cancel vs ready, a new
 * offer vs ready) never launch the wrong thing; both sides offering at once;
 * Versus carries its stage; junk is ignored. */
#include <stdio.h>
#include <string.h>

#include "acr_invite.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

typedef struct { uint8_t b[ACR_INVITE_MSG_MAX]; int n; } pkt;

/* deliver p to v; returns the event; answer (if any) into ans */
static acr_invite_event give(acr_invite *v, const pkt *p, uint32_t seed, pkt *ans) {
    pkt dummy;
    if (!ans) ans = &dummy;
    return acr_invite_recv(v, p->b, p->n, seed, ans->b, &ans->n);
}

int main(void) {
    acr_invite a, b;
    pkt p, q, r;

    /* plain: A offers a mission, B readies, A launches, B launches */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_MISSION, 7, 0, "MISSION 07 - DESTROY THE MT", p.b);
    EXPECT(p.n > 0);
    EXPECT(give(&b, &p, 0, NULL) == ACR_INVITE_EV_OFFER);
    EXPECT(b.theirs.kind == ACR_INVITE_MISSION && b.theirs.id == 7);
    EXPECT(strcmp(b.theirs.label, "MISSION 07 - DESTROY THE MT") == 0);
    q.n = acr_invite_ready(&b, q.b);
    EXPECT(q.n > 0);
    EXPECT(give(&a, &q, 0xBEEF, &r) == ACR_INVITE_EV_LAUNCH);
    EXPECT(a.launch_mine == 1 && a.launch.id == 7 && a.launch_seed == 0xBEEF);
    EXPECT(a.mine.kind == ACR_INVITE_NONE);
    EXPECT(r.n > 0);
    EXPECT(give(&b, &r, 0, NULL) == ACR_INVITE_EV_LAUNCH);
    EXPECT(b.launch_mine == 0 && b.launch.kind == ACR_INVITE_MISSION && b.launch.id == 7 && b.launch_seed == 0xBEEF);
    EXPECT(b.theirs.kind == ACR_INVITE_NONE);

    /* cancel: listing goes; a ready that crossed it does nothing */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_ARENA, 12, 1, "ARENA: RANK 12", p.b);
    give(&b, &p, 0, NULL);
    q.n = acr_invite_ready(&b, q.b);          /* B says yes ... */
    r.n = acr_invite_cancel(&a, r.b);         /* ... while A cancels */
    EXPECT(r.n > 0);
    pkt l;
    EXPECT(give(&a, &q, 1, &l) == ACR_INVITE_EV_NONE && l.n == 0);   /* A: nothing to launch */
    EXPECT(give(&b, &r, 0, NULL) == ACR_INVITE_EV_GONE);
    EXPECT(b.theirs.kind == ACR_INVITE_NONE && b.ready_for == 0);
    EXPECT(acr_invite_cancel(&a, r.b) == 0);  /* nothing left to cancel */
    EXPECT(acr_invite_ready(&b, q.b) == 0);   /* nothing to ready */

    /* a new offer crossing a ready for the old one: the old ready is ignored */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_ARENA, 3, 0, "ARENA: RANK 3", p.b);
    give(&b, &p, 0, NULL);
    q.n = acr_invite_ready(&b, q.b);
    pkt p2;
    p2.n = acr_invite_offer_send(&a, ACR_INVITE_MISSION, 9, 0, "MISSION 09", p2.b);
    EXPECT(give(&a, &q, 5, &l) == ACR_INVITE_EV_NONE && l.n == 0);
    EXPECT(give(&b, &p2, 0, NULL) == ACR_INVITE_EV_OFFER);
    EXPECT(b.theirs.kind == ACR_INVITE_MISSION && b.ready_for == 0);
    q.n = acr_invite_ready(&b, q.b);
    EXPECT(give(&a, &q, 5, &l) == ACR_INVITE_EV_LAUNCH && a.launch.id == 9);
    EXPECT(give(&b, &l, 0, NULL) == ACR_INVITE_EV_LAUNCH && b.launch.id == 9);

    /* a stale launch (for an offer B never readied) is ignored */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_ROGUE, 0, 0, "ROGUE ARENA", p.b);
    give(&b, &p, 0, NULL);
    pkt fake;
    fake.b[0] = 'I'; fake.b[1] = 'L'; memcpy(fake.b + 2, p.b + 2, 4); memset(fake.b + 6, 0, 4); fake.n = 10;
    EXPECT(give(&b, &fake, 0, NULL) == ACR_INVITE_EV_NONE);
    EXPECT(b.theirs.kind == ACR_INVITE_ROGUE);

    /* both offer at once: each sees the other's; one readies, that one launches */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_MISSION, 1, 0, "MISSION 01", p.b);
    q.n = acr_invite_offer_send(&b, ACR_INVITE_ARENA, 40, 0, "ARENA: RANK 40", q.b);
    EXPECT(p.b[2] != q.b[2] || memcmp(p.b + 2, q.b + 2, 4) != 0);   /* seqs differ */
    EXPECT(give(&b, &p, 0, NULL) == ACR_INVITE_EV_OFFER);
    EXPECT(give(&a, &q, 0, NULL) == ACR_INVITE_EV_OFFER);
    /* B goes with A's: withdraws its own, then readies */
    r.n = acr_invite_cancel(&b, r.b);
    EXPECT(give(&a, &r, 0, NULL) == ACR_INVITE_EV_GONE);
    r.n = acr_invite_ready(&b, r.b);
    EXPECT(give(&a, &r, 77, &l) == ACR_INVITE_EV_LAUNCH && a.launch.id == 1 && a.launch_mine);
    EXPECT(give(&b, &l, 0, NULL) == ACR_INVITE_EV_LAUNCH && b.launch.id == 1 && !b.launch_mine && b.launch_seed == 77);

    /* versus carries stage + rules */
    acr_invite_init(&a, 0); acr_invite_init(&b, 1);
    p.n = acr_invite_offer_send(&a, ACR_INVITE_VERSUS, 4, 2, "VERSUS: AIRPORT", p.b);
    EXPECT(give(&b, &p, 0, NULL) == ACR_INVITE_EV_OFFER && b.theirs.id == 4 && b.theirs.arg == 2);

    /* long labels are cut, junk ignored, bad kinds refused */
    char longl[200];
    memset(longl, 'X', sizeof longl - 1); longl[sizeof longl - 1] = 0;
    p.n = acr_invite_offer_send(&a, ACR_INVITE_ARENA, 1, 0, longl, p.b);
    EXPECT(p.n <= ACR_INVITE_MSG_MAX);
    EXPECT(give(&b, &p, 0, NULL) == ACR_INVITE_EV_OFFER && strlen(b.theirs.label) == ACR_INVITE_LABEL - 1);
    EXPECT(acr_invite_offer_send(&a, ACR_INVITE_NONE, 0, 0, "", p.b) == 0);
    EXPECT(acr_invite_offer_send(&a, (acr_invite_kind)99, 0, 0, "", p.b) == 0);
    const uint8_t junk[] = { 'C', 1, 2, 3, 4, 5, 6 };
    EXPECT(acr_invite_recv(&b, junk, sizeof junk, 0, r.b, &r.n) == ACR_INVITE_EV_NONE);
    const uint8_t shortm[] = { 'I', 'O', 1 };
    EXPECT(acr_invite_recv(&b, shortm, sizeof shortm, 0, r.b, &r.n) == ACR_INVITE_EV_NONE);

    /* disconnect: clear drops everything */
    acr_invite_clear(&b);
    EXPECT(b.theirs.kind == ACR_INVITE_NONE && b.mine.kind == ACR_INVITE_NONE && b.ready_for == 0);

    if (failures) { printf("invite: %d failures\n", failures); return 1; }
    printf("invite: ok\n");
    return 0;
}
