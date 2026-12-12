/* Rollback netplay: snapshots replay exactly, and two sessions talking over
 * a simulated network (lag, jitter, lost and reordered packets) end every
 * match in step with each other and with a plain run of the same controls. */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "acr_gen1_match.h"
#include "acr_rollback.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static acr_gen1_battle start;
static acr_gen1_match_rules rules = { .round_ms = 20000, .next_round_ms = 3000, .arena_half = 20000 };   /* short rounds: round ends get tested too */

static uint32_t seed = 12345;
static uint32_t rnd(void) { seed = seed * 1103515245u + 12345u; return seed >> 8; }

static void setup(void) {
    memset(&def, 0, sizeof def);
    def.stats.energy_capacity = 28000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    def.step_rate = 60; def.gen1_rate = 22;
    memset(&start, 0, sizeof start);
    start.step_ms = 16; start.step_rate = 60; start.gen1_rate = 22;
    for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) {
        acr_gen1_fighter *f = &start.f[i];
        f->def = &def;
        f->intercept_shot = -1; f->swing_target = -1; f->last_missile = -1;
        acr_gen1_ac_spawn(&f->ac, &def, (i & 2) ? 1500 * 64 : 0, (i & 1) ? 2500 * 64 : 0, (i & 1) ? 2048 : 0);
        f->ap = f->ap_max = 4000;
        f->shell_factor = 27; f->energy_factor = 32;
        acr_gen1_weapon *w = f->weapon;
        memset(w, 0, sizeof f->weapon);
        w[0].kind = ACR_GEN1_GUN; strcpy(w[0].name, "RIFLE");
        w[0].attack = 218; w[0].ammo = 200; w[0].range = 6100;
        w[0].lock_ms = 1; w[0].box_w = 240; w[0].box_h = 240; w[0].inner_w = 200; w[0].inner_h = 200; w[0].lock_value = 60;
        w[0].interval = 5; w[0].hold = 13; w[0].speed = 700; w[0].shots = 1;
        w[1].kind = ACR_GEN1_MISSILE; strcpy(w[1].name, "MISSILE");
        w[1].attack = 830; w[1].ammo = 40; w[1].range = 8000;
        w[1].box_w = 200; w[1].box_h = 200; w[1].inner_w = 160; w[1].inner_h = 160;
        w[1].interval = 10; w[1].lock_value = 128; w[1].lock_ticks = 16; w[1].max_locks = 4;
        w[1].volley_a = 1; w[1].ignition = 1;
        w[1].flight = (acr_gen1_flight){ 50, 60, 80, 350, 110, 1024, 0 };
        w[2].kind = ACR_GEN1_BLADE; strcpy(w[2].name, "LS-2001");
        w[2].attack = 738; w[2].energy = 1; w[2].range = ACR_GEN1_BLADE_REACH; w[2].charge_drain = 2050;
        f->weapons = 3;
        for (int k = 0; k < 3; ++k) f->ammo[k] = w[k].ammo;
    }
}

/* A player who holds controls for a while, with the odd quick press. */
typedef struct { acr_rb_pad held; int left; } pilot;
static acr_rb_pad next_pad(pilot *p) {
    if (p->left-- <= 0) {
        acr_gen1_input in = { 0 };
        acr_gen1_actions act = { 0 };
        in.move = (int8_t)((int)(rnd() % 3) - 1);
        in.turn = (int8_t)((int)(rnd() % 3) - 1);
        in.strafe = (int8_t)((int)(rnd() % 3) - 1);
        in.boost = (uint8_t)(rnd() % 3 == 0);
        in.look = (int8_t)(rnd() % 8 == 0 ? (int)(rnd() % 4) - 1 : 0);
        act.fire = (uint8_t)(rnd() % 2);
        p->held = acr_rb_pack(&in, &act);
        p->left = 1 + (int)(rnd() % 40);
    }
    acr_rb_pad pad = p->held;
    if (rnd() % 30 == 0) pad |= 1u << 12;   /* next weapon */
    if (rnd() % 25 == 0) pad |= 1u << 14;   /* switch target */
    if (rnd() % 60 == 0) pad |= 1u << 13;   /* blade */
    if (rnd() % 20 == 0) pad |= 1u << 9;    /* boost tapped */
    return pad;
}

/* ---------------- a simulated network ---------------- */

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
        if (q[i].at <= now) {
            acr_rb_read(rb[q[i].to], q[i].data, q[i].len);
            q[i] = q[--qn];       /* out of order on purpose */
        } else {
            ++i;
        }
    }
}

static acr_rb A, B;
static acr_rb_pad gen[2][4096];
static acr_gen1_match ref;

/* Plays `frames` steps between two machines and checks they agree. */
static void play(const char *name, int frames, int delay, const link *l, int corrupt_at) {
    qn = 0;
    memset(gen, 0, sizeof gen);
    acr_rb_init(&A, 0, delay, &start, &rules);
    static acr_gen1_battle other;
    other = start;
    if (corrupt_at == 1) other.f[0].ap -= 1;   /* "different data" on the second machine */
    if (corrupt_at == 2) other.tick_phase = 37;  /* a tick phase left over from earlier play: must not matter */
    acr_rb_init(&B, 1, delay, corrupt_at ? &other : &start, &rules);
    acr_rb *rb[2] = { &A, &B };
    pilot pl[2] = { { 0, 0 }, { 0, 0 } };
    int now = 0, skip[2] = { 0, 0 };
    /* B starts a few frames late, as a joining machine does. */
    for (int it = 0; it < frames * 4 && (A.frame < (uint32_t)frames || B.frame < (uint32_t)frames); ++it, now += 16) {
        deliver(rb, now);
        for (int k = 0; k < 2; ++k) {
            if (k == 1 && it < 5) continue;
            acr_rb *r = rb[k];
            if (r->frame >= (uint32_t)frames) {
                acr_rb_settle(r);
            } else if (skip[k] > 0) {
                --skip[k];
            } else if (acr_rb_should_wait(r) && rnd() % 4 == 0) {
                skip[k] = 1;
            } else {
                const uint32_t f = r->frame + (uint32_t)delay;
                const acr_rb_pad p = next_pad(&pl[k]);
                if (acr_rb_tick(r, p)) gen[k][f] = p;
                else pl[k].left++;   /* (the same pad again next frame) */
            }
            uint8_t buf[ACR_RB_PACKET_MAX];
            const int n = acr_rb_write(r, buf, sizeof buf);
            if (n) send_packet(1 - k, buf, n, now, l);
        }
    }
    /* Let the last packets land and the corrections settle. */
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
    /* The plain run with the same controls. */
    acr_gen1_match_init(&ref, &start, &rules);
    for (int f = 0; f < frames; ++f) {
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        acr_rb_unpack(gen[0][f], &in[0], &act[0]);
        acr_rb_unpack(gen[1][f], &in[1], &act[1]);
        acr_gen1_match_step(&ref, &start, &rules, in, act);
    }
    const uint32_t ha = acr_gen1_match_hash(&A.cur), hb = acr_gen1_match_hash(&B.cur), hr = acr_gen1_match_hash(&ref);
    printf("%-26s rounds %d  wins %d-%d  rollbacks %u/%u (deepest %u)  waits %u/%u  checks %u/%u  desync %u/%u\n",
           name, ref.round, ref.wins[0], ref.wins[1], A.rollbacks, B.rollbacks, A.deepest > B.deepest ? A.deepest : B.deepest,
           A.waits, B.waits, A.checks_ok, B.checks_ok, A.desync_frame, B.desync_frame);
    if (corrupt_at == 1) {
        EXPECT(A.desync_frame != 0 && B.desync_frame != 0);
    } else {
        EXPECT(ha == hr);
        EXPECT(hb == hr);
        EXPECT(A.desync_frame == 0 && B.desync_frame == 0);
        EXPECT(A.checks_ok > 10 && B.checks_ok > 10);
        if (l->lag > 16 * (delay + 1)) EXPECT(A.rollbacks > 0 && B.rollbacks > 0);
    }
}

int main(void) {
    setup();
    const link lan_c = { 1, 0, 0 }, home_c = { 40, 10, 2 }, far_c = { 90, 30, 5 };

    /* Pads survive packing. */
    for (int i = 0; i < 2000; ++i) {
        pilot p = { 0, 0 };
        const acr_rb_pad a = next_pad(&p);
        acr_gen1_input in;
        acr_gen1_actions act;
        acr_rb_unpack(a, &in, &act);
        EXPECT(acr_rb_pack(&in, &act) == a);
    }
    {
        const acr_gen1_input in = { 1, -1, 0, 1, 1, 2, 0 };
        const acr_gen1_actions act = { 1, 1, 1, 1 };
        acr_gen1_input o;
        acr_gen1_actions oa;
        acr_rb_unpack(acr_rb_pack(&in, &act), &o, &oa);
        EXPECT(o.move == 1 && o.turn == -1 && o.strafe == 0 && o.boost && o.boost_tapped && o.look == 2);
        EXPECT(oa.fire && oa.next_weapon && oa.blade && oa.switch_target);
        acr_rb_unpack(acr_rb_held(acr_rb_pack(&in, &act)), &o, &oa);
        EXPECT(o.boost && !o.boost_tapped && oa.fire && !oa.next_weapon && !oa.blade && !oa.switch_target);
        /* Modern controls: the toggle is held, quick boost and hard lock are presses. */
        acr_gen1_input mi = { 0 };
        acr_gen1_actions ma = { 0 };
        mi.cruise = 1; mi.quick = 1; ma.hard_lock = 1; ma.switch_target = 1;
        acr_rb_unpack(acr_rb_pack(&mi, &ma), &o, &oa);
        EXPECT(o.cruise && o.quick && oa.hard_lock && oa.switch_target);
        /* The sticks (rollback version 3): four signed bytes, ends included,
         * kept by the guess like held buttons, and nothing spills into the
         * buttons. */
        acr_gen1_input si = { 0 };
        acr_gen1_actions sa = { 0 };
        si.stick_lx = -127; si.stick_ly = 127; si.stick_rx = -1; si.stick_ry = 64;
        const acr_rb_pad sp = acr_rb_pack(&si, &sa);
        EXPECT((sp & 0xFFFFFFu) == acr_rb_pack(&(acr_gen1_input){ 0 }, &sa));
        EXPECT(sp >> 56 == 0);
        acr_rb_unpack(acr_rb_held(sp), &o, &oa);
        EXPECT(o.stick_lx == -127 && o.stick_ly == 127 && o.stick_rx == -1 && o.stick_ry == 64);
        uint8_t wire[ACR_RB_PAD_BYTES];
        acr_rb_pad_put(wire, sp);
        EXPECT(acr_rb_pad_get(wire) == sp);
        acr_rb_unpack(acr_rb_held(acr_rb_pack(&mi, &ma)), &o, &oa);
        EXPECT(o.cruise && !o.quick && !oa.hard_lock && !oa.switch_target);
    }

    /* A snapshot replays exactly: copy the match, run on, go back, run the
     * same controls again. */
    {
        static acr_gen1_match m, snap;
        static acr_rb_pad pads[2][1200];
        pilot pl[2] = { { 0, 0 }, { 0, 0 } };
        for (int f = 0; f < 1200; ++f) { pads[0][f] = next_pad(&pl[0]); pads[1][f] = next_pad(&pl[1]); }
        acr_gen1_match_init(&m, &start, &rules);
        uint32_t h_mid = 0;
        for (int f = 0; f < 1200; ++f) {
            if (f == 400) { snap = m; h_mid = acr_gen1_match_hash(&m); }
            acr_gen1_input in[2];
            acr_gen1_actions act[2];
            acr_rb_unpack(pads[0][f], &in[0], &act[0]);
            acr_rb_unpack(pads[1][f], &in[1], &act[1]);
            acr_gen1_match_step(&m, &start, &rules, in, act);
        }
        const uint32_t h_end = acr_gen1_match_hash(&m);
        m = snap;
        EXPECT(acr_gen1_match_hash(&m) == h_mid);
        for (int f = 400; f < 1200; ++f) {
            acr_gen1_input in[2];
            acr_gen1_actions act[2];
            acr_rb_unpack(pads[0][f], &in[0], &act[0]);
            acr_rb_unpack(pads[1][f], &in[1], &act[1]);
            acr_gen1_match_step(&m, &start, &rules, in, act);
        }
        EXPECT(acr_gen1_match_hash(&m) == h_end);
        EXPECT(h_mid != h_end);
        /* The fight did something: shots fired, AP lost. */
        EXPECT(m.b.f[0].ammo[0] < 200 || m.b.f[1].ammo[0] < 200);
    }

    /* Co-op: the two players (team 0) against two AI ACs, which run inside
     * the match on both machines. */
    start.count = 4;
    for (int i = 0; i < 4; ++i) start.f[i].team = (uint8_t)(i >= 2);
    /* players 0 and 1 side by side at z 0; the AIs across at z 2500 */
    acr_gen1_ac_spawn(&start.f[1].ac, &def, 1500 * 64, 0, 0);
    acr_gen1_ac_spawn(&start.f[2].ac, &def, 0, 2500 * 64, 2048);
    acr_gen1_ac_spawn(&start.f[3].ac, &def, 1500 * 64, 2500 * 64, 2048);
    rules.ai_mask = 0xC;
    rules.ai_seed = 99;
    acr_gen1_ai_preset(&rules.ai[2], ACR_GEN1_AI_AGGRESSOR);
    acr_gen1_ai_preset(&rules.ai[3], ACR_GEN1_AI_SNIPER);
    {
        /* The AI really flies: it moves and shoots. */
        static acr_gen1_match m;
        acr_gen1_match_init(&m, &start, &rules);
        const acr_gen1_input in[2] = { { 0 } };
        const acr_gen1_actions act[2] = { { 0 } };
        const int32_t z0 = m.b.f[2].ac.z;
        for (int f = 0; f < 600; ++f) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.b.f[2].ac.z != z0);
        EXPECT(m.b.f[2].ammo[0] < 200 || m.b.f[2].ammo[1] < 40 || m.b.f[3].ammo[0] < 200 || m.b.f[3].ammo[1] < 40);
        EXPECT(m.b.f[0].ap < m.b.f[0].ap_max || m.b.f[1].ap < m.b.f[1].ap_max);
    }
    play("co-op vs 2 AI, LAN", 3000, 0, &lan_c, 0);
    play("co-op vs 2 AI, 90 ms 5%", 3000, 2, &far_c, 0);
    rules.ai_mask = 0x4;                     /* two players against one AI */
    start.count = 3;
    play("co-op vs 1 AI, 40 ms 2%", 3000, 1, &home_c, 0);
    play("co-op, different data", 1500, 1, &home_c, 1);

    /* Big matches (2026-12-12): 16 ACs, eight teams of two, every one an
     * AI pilot, in a ring facing the middle. The match runs to a result
     * (the last team standing, or the most AP at time up), the same twice
     * over, and every AC moves. */
    {
        setup();
        start.count = ACR_GEN1_MAX_FIGHTERS;
        for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) {
            const uint16_t yaw = (uint16_t)(i * 4096 / ACR_GEN1_MAX_FIGHTERS);
            const int32_t r = 6000;
            /* on the ring at angle yaw, facing in (the battle's sin / cos, 4096 a turn) */
            acr_gen1_ac_spawn(&start.f[i].ac, &def, -(int32_t)((int64_t)r * acr_gen1_sin(yaw) / 4096) * 64,
                              -(int32_t)((int64_t)r * acr_gen1_cos(yaw) / 4096) * 64, yaw);
            start.f[i].team = (uint8_t)(i / 2);
        }
        acr_gen1_match_rules big = rules;
        big.round_ms = 120000;
        big.next_round_ms = 0;
        big.ai_mask = (uint16_t)((1u << ACR_GEN1_MAX_FIGHTERS) - 1);
        big.ai_seed = 7;
        for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) acr_gen1_ai_preset(&big.ai[i], i & 1 ? ACR_GEN1_AI_AGGRESSOR : ACR_GEN1_AI_BALANCED);
        EXPECT(acr_gen1_battle_teams(&start) == 8);
        static acr_gen1_match m;
        uint32_t h[2] = { 0, 0 };
        int steps = 0;
        int32_t x0[ACR_GEN1_MAX_FIGHTERS];
        int moved = 0;
        const clock_t t0 = clock();
        for (int run = 0; run < 2; ++run) {
            acr_gen1_match_init(&m, &start, &big);
            for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) x0[i] = m.b.f[i].ac.x;
            const acr_gen1_input in[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
            const acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS] = { { 0 } };
            int f = 0;
            for (; f < 60 * 140 && !m.round_over; ++f) {
                acr_gen1_match_step(&m, &start, &big, in, act);
                if (f == 600) for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) moved += m.b.f[i].ac.x != x0[i];
            }
            h[run] = acr_gen1_match_hash(&m);
            steps += f;
        }
        const double ms = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC / steps;
        const int w = acr_gen1_battle_winner(&m.b, m.time_up);
        int down = 0, hurt = 0;
        for (int i = 0; i < ACR_GEN1_MAX_FIGHTERS; ++i) { down += m.b.f[i].ap <= 0; hurt += m.b.f[i].ap < m.b.f[i].ap_max; }
        printf("16 ACs, 8 teams: %d steps, %.3f ms a step, winner %d, %d hit, %d down\n", steps / 2, ms, w, hurt, down);
        EXPECT(h[0] == h[1]);
        EXPECT(m.round_over && (w == ACR_GEN1_DRAW || (w >= 0 && w < 8)));
        EXPECT(moved >= ACR_GEN1_MAX_FIGHTERS * 3 / 4 * 2);   /* both runs */
        EXPECT(hurt >= ACR_GEN1_MAX_FIGHTERS / 2);   /* they fight (the test's weak guns rarely finish one in 2 minutes) */
        /* Seen from team 0, as acr_gen1_battle_result reports it. */
        EXPECT(m.result == (w == 0 ? 1 : w == ACR_GEN1_DRAW ? 3 : 2));
    }
    /* Two teams read as before: team 1 all down is 1, team 0 all down 2. */
    {
        setup();
        start.count = 4;
        for (int i = 0; i < 4; ++i) start.f[i].team = (uint8_t)(i >= 2);
        static acr_gen1_battle b;
        b = start;
        b.f[2].ap = b.f[3].ap = 0;
        EXPECT(acr_gen1_battle_result(&b, 0) == 1 && acr_gen1_battle_winner(&b, 0) == 0);
        b = start;
        b.f[0].ap = b.f[1].ap = 0;
        EXPECT(acr_gen1_battle_result(&b, 0) == 2 && acr_gen1_battle_winner(&b, 0) == 1);
        b = start;
        for (int i = 0; i < 4; ++i) b.f[i].ap = 0;
        EXPECT(acr_gen1_battle_result(&b, 0) == 3);
        b = start;
        EXPECT(acr_gen1_battle_result(&b, 0) == 0 && acr_gen1_battle_result(&b, 1) == 3);   /* equal AP at time up */
        b.f[3].ap = 100;
        EXPECT(acr_gen1_battle_result(&b, 1) == 1);
        /* Free-for-all with three left of four: still fighting; one left wins. */
        for (int i = 0; i < 4; ++i) start.f[i].team = (uint8_t)i;
        b = start;
        b.f[1].ap = 0;
        EXPECT(acr_gen1_battle_winner(&b, 0) == ACR_GEN1_FIGHTING);
        b.f[0].ap = b.f[3].ap = 0;
        EXPECT(acr_gen1_battle_winner(&b, 0) == 2 && acr_gen1_battle_result(&b, 0) == 2);
    }

    /* Matches over different networks: in step, and the same as a plain run. */
    setup();                                 /* back to 1v1 */
    rules.ai_mask = 0;
    const link lan = { 1, 0, 0 }, home = { 40, 10, 2 }, far = { 90, 30, 5 }, awful = { 120, 60, 20 };
    play("LAN, no delay", 3000, 0, &lan, 0);
    play("LAN, delay 1", 3000, 1, &lan, 0);
    play("40 ms + jitter, 2% loss", 3000, 1, &home, 0);
    play("90 ms + jitter, 5% loss", 3000, 2, &far, 0);
    play("120 ms, 20% loss", 3000, 2, &awful, 0);
    play("different data on purpose", 1500, 1, &home, 1);
    play("leftover tick phase", 3000, 1, &home, 2);

    /* The pre-fight intro (rules.intro_ms): the first round starts that far
     * before READY with every control held and the clock stopped; a press
     * in its first ACR_GEN1_INTRO_SKIP_MS does nothing; player 2's A skips
     * it to READY for both; GO hands the controls back as before. */
    {
        rules.intro_ms = ACR_GEN1_INTRO_MS;
        static acr_gen1_match m;
        acr_gen1_match_init(&m, &start, &rules);
        EXPECT(m.live_ms == -ACR_GEN1_INTRO_MS);
        acr_gen1_input in[2] = { { 0 } };
        acr_gen1_actions act[2] = { { 0 } };
        in[0].move = 1; in[0].boost = 1; act[0].fire = 1;   /* held all along: does nothing until GO */
        const int32_t z0 = m.b.f[0].ac.z, round0 = m.round_ms;
        in[1].boost = in[1].boost_tapped = 1;                 /* too early: not a skip */
        acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.live_ms < 0);
        in[1].boost = in[1].boost_tapped = 0;
        for (int f = 0; f < 200; ++f) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.live_ms < 0 && m.b.f[0].ac.z == z0 && m.round_ms == round0 && m.b.f[0].ammo[0] == 200);
        in[1].boost = in[1].boost_tapped = 1;                 /* player 2 skips */
        acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.live_ms >= 0 && m.live_ms < ACR_GEN1_READY_MS);
        in[1].boost = in[1].boost_tapped = 0;
        while (m.live_ms < ACR_GEN1_READY_MS) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.b.f[0].ac.z == z0 && m.round_ms == round0);   /* READY still held them */
        for (int f = 0; f < 60; ++f) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.b.f[0].ac.z != z0 && m.round_ms < round0);    /* GO: player 1 moves, the clock runs */
        /* Untouched, it runs its whole length, then READY. */
        acr_gen1_match_init(&m, &start, &rules);
        memset(in, 0, sizeof in);
        for (int f = 0; f < ACR_GEN1_INTRO_MS / 16 - 2; ++f) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.live_ms < 0);
        for (int f = 0; f < 4; ++f) acr_gen1_match_step(&m, &start, &rules, in, act);
        EXPECT(m.live_ms >= 0 && m.live_ms < ACR_GEN1_READY_MS);
        /* Only the first round has it. */
        EXPECT(m.round == 1);
        /* Two machines over a bad network, someone skipping at some point:
         * in step, and the same as a plain run. */
        play("intro, 90 ms + jitter, 5% loss", 3000, 2, &far, 0);
        play("intro, LAN", 3000, 0, &lan, 0);
        rules.intro_ms = 0;
    }

    if (failures) printf("%d failure(s)\n", failures);
    else printf("rollback: all passed\n");
    return failures ? 1 : 0;
}
