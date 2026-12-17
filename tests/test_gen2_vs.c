/* [Gen2] Online versus with Gen 2 ACs (acr_gen2_vs.h): the AC2 bodies live
 * in the match, so a snapshot replays them exactly and two rollback sessions
 * over a bad network end in step with each other and with a plain run.
 * Gen 2 PR (Phase B step B5). */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_match.h"
#include "acr_gen2_body.h"
#include "acr_gen2_vs.h"
#include "acr_rollback.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static acr_gen1_battle start;
static acr_gen1_match_rules rules = { .round_ms = 20000, .next_round_ms = 3000, .arena_half = 20000 };
static acr_gen2_vs_setup vs;

static uint32_t seed = 4242;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }

/* Two ACs as test_rollback.c builds them; on[k]: fighter k is an AC2 AC. */
static void setup(int on0, int on1) {
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    def.step_rate = 60; def.gen1_rate = 22;
    memset(&start, 0, sizeof start);
    start.step_ms = 16; start.step_rate = 60; start.gen1_rate = 22;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &start.f[i];
        f->def = &def;
        f->intercept_shot = -1; f->swing_target = -1; f->last_missile = -1;
        acr_gen1_ac_spawn(&f->ac, &def, 0, i ? 2500 * 64 : 0, i ? 2048 : 0);
        f->ap = f->ap_max = 4000;
        f->shell_factor = 27; f->energy_factor = 32;
        acr_gen1_weapon *w = f->weapon;
        memset(w, 0, sizeof f->weapon);
        w[0].kind = ACR_GEN1_GUN; strcpy(w[0].name, "RIFLE");
        w[0].attack = 218; w[0].ammo = 200; w[0].range = 6100;
        w[0].lock_ms = 1; w[0].box_w = 240; w[0].box_h = 240; w[0].inner_w = 200; w[0].inner_h = 200; w[0].lock_value = 60;
        w[0].interval = 5; w[0].hold = 13; w[0].speed = 700; w[0].shots = 1;
        w[1].kind = ACR_GEN1_BLADE; strcpy(w[1].name, "LS-2001");
        w[1].attack = 738; w[1].energy = 1; w[1].range = ACR_GEN1_BLADE_REACH; w[1].charge_drain = 2050;
        f->weapons = 2;
        for (int k = 0; k < 2; ++k) f->ammo[k] = w[k].ammo;
    }
    memset(&vs, 0, sizeof vs);
    vs.on[0] = (uint8_t)on0; vs.on[1] = (uint8_t)on1;
    for (int k = 0; k < 2; ++k) {
        vs.build[k] = acr_gen2_test_build;
        vs.gait[k] = acr_gen2_test_gait;
        if (!vs.on[k]) continue;
        acr_gen2_body body;
        acr_gen2_body_compute(&acr_gen2_test_armour, &body);
        acr_gen2_body_fit(&start.f[k], &body);
    }
    acr_gen2_vs_init(&vs);
    rules.ext = acr_gen2_vs_any(&vs) ? &vs.ext : NULL;
}

/* Controls held a while, with presses: overboost, blade, weapon switch. */
typedef struct { acr_rb_pad held; int left; } pilot;
static acr_rb_pad next_pad(pilot *p) {
    if (p->left-- <= 0) {
        acr_gen1_input in = { 0 };
        acr_gen1_actions act = { 0 };
        in.move = (int8_t)((int)(rnd() % 3) - 1);
        in.turn = (int8_t)((int)(rnd() % 3) - 1);
        in.strafe = (int8_t)((int)(rnd() % 3) - 1);
        in.boost = (uint8_t)(rnd() % 3 == 0);
        act.fire = (uint8_t)(rnd() % 2);
        p->held = acr_rb_pack(&in, &act);
        p->left = 1 + (int)(rnd() % 40);
    }
    acr_rb_pad pad = p->held;
    if (rnd() % 90 == 0) pad |= 1u << 18;   /* overboost */
    if (rnd() % 60 == 0) pad |= 1u << 13;   /* blade */
    if (rnd() % 20 == 0) pad |= 1u << 9;    /* boost tapped */
    return pad;
}

static void run_pads(acr_gen1_match *m, const acr_rb_pad pads[][2], int from, int to) {
    for (int f = from; f < to; ++f) {
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        acr_rb_unpack(pads[f][0], &in[0], &act[0]);
        acr_rb_unpack(pads[f][1], &in[1], &act[1]);
        acr_gen1_match_step(m, &start, &rules, in, act);
    }
}

/* ---------------- a simulated network (as test_rollback.c) ---------------- */
#define QMAX 4096
typedef struct { int to; int at; int len; uint8_t data[ACR_RB_PACKET_MAX]; } packet;
static packet q[QMAX];
static int qn;
typedef struct { int lag, jitter, loss; } link;

static void send_packet(int to, const uint8_t *d, int len, int now, const link *l) {
    if (l->loss && (int)(rnd() % 100) < l->loss) return;
    if (qn >= QMAX) return;
    packet *p = &q[qn++];
    p->to = to;
    p->at = now + l->lag + (l->jitter ? (int)(rnd() % (unsigned)(l->jitter + 1)) : 0);
    p->len = len;
    memcpy(p->data, d, (size_t)len);
}
static void deliver(acr_rb *rb[2], int now) {
    for (int i = 0; i < qn;) {
        if (q[i].at <= now) { acr_rb_read(rb[q[i].to], q[i].data, q[i].len); q[i] = q[--qn]; }
        else ++i;
    }
}

static acr_rb A, B;
static acr_rb_pad gen[4096][2];
static acr_gen1_match ref;

static void play(const char *name, int frames, int delay, const link *l) {
    qn = 0;
    memset(gen, 0, sizeof gen);
    acr_rb_init(&A, 0, delay, &start, &rules);
    acr_rb_init(&B, 1, delay, &start, &rules);
    acr_rb *rb[2] = { &A, &B };
    pilot pl[2] = { { 0, 0 }, { 0, 0 } };
    int now = 0;
    for (int it = 0; it < frames * 4 && (A.frame < (uint32_t)frames || B.frame < (uint32_t)frames); ++it, now += 16) {
        deliver(rb, now);
        for (int k = 0; k < 2; ++k) {
            if (k == 1 && it < 5) continue;
            acr_rb *r = rb[k];
            if (r->frame >= (uint32_t)frames) acr_rb_settle(r);
            else {
                const uint32_t f = r->frame + (uint32_t)delay;
                const acr_rb_pad p = next_pad(&pl[k]);
                if (acr_rb_tick(r, p)) gen[f][k] = p;
                else pl[k].left++;
            }
            uint8_t buf[ACR_RB_PACKET_MAX];
            const int n = acr_rb_write(r, buf, sizeof buf);
            if (n) send_packet(1 - k, buf, n, now, l);
        }
    }
    for (int it = 0; it < 100; ++it, now += 16) {
        deliver(rb, now);
        for (int k = 0; k < 2; ++k) {
            acr_rb_settle(rb[k]);
            uint8_t buf[ACR_RB_PACKET_MAX];
            const int n = acr_rb_write(rb[k], buf, sizeof buf);
            if (n) send_packet(1 - k, buf, n, now, l);
        }
    }
    EXPECT(A.frame == (uint32_t)frames && B.frame == (uint32_t)frames);
    acr_gen1_match_init(&ref, &start, &rules);
    run_pads(&ref, (const acr_rb_pad (*)[2])gen, 0, frames);
    const uint32_t ha = acr_gen1_match_hash(&A.cur), hb = acr_gen1_match_hash(&B.cur), hr = acr_gen1_match_hash(&ref);
    printf("%-30s rounds %d  wins %d-%d  rollbacks %u/%u  checks %u/%u  desync %u/%u\n", name, ref.round, ref.wins[0],
           ref.wins[1], A.rollbacks, B.rollbacks, A.checks_ok, B.checks_ok, A.desync_frame, B.desync_frame);
    EXPECT(ha == hr && hb == hr);
    EXPECT(A.desync_frame == 0 && B.desync_frame == 0);
    EXPECT(A.checks_ok > 10 && B.checks_ok > 10);
    if (l->lag > 16 * (delay + 1)) EXPECT(A.rollbacks > 0 && B.rollbacks > 0);
}

int main(void) {
    /* The overboost press goes over the wire and is a press (the guess drops it). */
    {
        acr_gen1_input in = { 0 }, o;
        acr_gen1_actions act = { 0 }, oa;
        in.overboost = 1; in.move = 1;
        const acr_rb_pad p = acr_rb_pack(&in, &act);
        EXPECT(p >> 18 & 1u);
        acr_rb_unpack(p, &o, &oa);
        EXPECT(o.overboost == 1 && o.move == 1);
        acr_rb_unpack(acr_rb_held(p), &o, &oa);
        EXPECT(o.overboost == 0 && o.move == 1);
    }

    static acr_rb_pad pads[3000][2];
    pilot pl[2] = { { 0, 0 }, { 0, 0 } };
    for (int f = 0; f < 3000; ++f) { pads[f][0] = next_pad(&pl[0]); pads[f][1] = next_pad(&pl[1]); }

    /* Both ACs Gen 2: they move by AC2's rules, and a snapshot replays exactly. */
    setup(1, 1);
    {
        static acr_gen1_match m, snap, plain;
        acr_gen1_match_init(&m, &start, &rules);
        EXPECT(acr_gen2_vs_of(&m) != NULL);
        run_pads(&m, (const acr_rb_pad (*)[2])pads, 0, 700);
        snap = m;
        const uint32_t h_mid = acr_gen1_match_hash(&m);
        run_pads(&m, (const acr_rb_pad (*)[2])pads, 700, 2000);
        const uint32_t h_end = acr_gen1_match_hash(&m);
        const acr_gen2_vs_state *st = acr_gen2_vs_of(&m);
        EXPECT(st->link[0].frames > 0 && st->link[1].frames > 0);
        m = snap;
        EXPECT(acr_gen1_match_hash(&m) == h_mid);
        run_pads(&m, (const acr_rb_pad (*)[2])pads, 700, 2000);
        EXPECT(acr_gen1_match_hash(&m) == h_end);
        EXPECT(h_mid != h_end);
        /* The AC2 body really drives the AC: the same controls as Gen 1 ACs end elsewhere. */
        const acr_gen1_match_ext *keep = rules.ext;
        rules.ext = NULL;
        acr_gen1_match_init(&plain, &start, &rules);
        run_pads(&plain, (const acr_rb_pad (*)[2])pads, 0, 200);
        rules.ext = keep;
        acr_gen1_match_init(&m, &start, &rules);
        run_pads(&m, (const acr_rb_pad (*)[2])pads, 0, 200);
        EXPECT(m.b.f[0].ac.x != plain.b.f[0].ac.x || m.b.f[0].ac.z != plain.b.f[0].ac.z);
        EXPECT(acr_gen1_match_hash(&m) != acr_gen1_match_hash(&plain));
    }

    /* Overboost: held forward, one press after READY lights it (after its charge). */
    {
        static acr_gen1_match m;
        acr_gen1_match_init(&m, &start, &rules);
        int lit = 0;
        for (int f = 0; f < 600; ++f) {
            acr_gen1_input in[2];
            acr_gen1_actions act[2];
            memset(in, 0, sizeof in);
            memset(act, 0, sizeof act);
            in[0].move = 1;
            in[0].overboost = (uint8_t)(f == 150);
            acr_gen1_match_step(&m, &start, &rules, in, act);
            if (acr_gen2_vs_of(&m)->link[0].ac.state == ACR_GEN2_ST_OVERBOOST) lit = 1;
        }
        EXPECT(lit);
    }

    const link lan_c = { 1, 0, 0 }, home_c = { 40, 10, 2 }, far_c = { 90, 30, 5 };
    play("gen2 vs gen2, LAN", 1800, 1, &lan_c);
    play("gen2 vs gen2, 40 ms 2% loss", 1800, 2, &home_c);
    play("gen2 vs gen2, 90 ms 5% loss", 1800, 2, &far_c);
    setup(1, 0);
    play("gen2 vs gen1, 40 ms 2% loss", 1800, 2, &home_c);
    setup(0, 1);
    play("gen1 vs gen2, 90 ms 5% loss", 1800, 2, &far_c);

    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("ok\n");
    return 0;
}
