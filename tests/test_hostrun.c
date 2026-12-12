/* Host-run netplay (big matches, 2026-12-12): up to 16 machines over a
 * simulated network (lag, jitter, lost and reordered packets) all end with
 * the host's match, step for step; the host never waits; guests show their
 * own controls at once (their guess is mostly right); a player who leaves is
 * flown by the AI on every machine from the same step; different data on a
 * guest is caught at the first check. */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_match.h"
#include "acr_hostrun.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

/* ---------------- the fight (as tests/test_rollback.c sets it up) ---------------- */

static acr_gen1_ac_def def;
static acr_gen1_battle start;
static acr_gen1_match_rules rules = { .round_ms = 20000, .next_round_ms = 3000, .arena_half = 20000 };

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
    if (rnd() % 25 == 0) pad |= 1u << 17;   /* switch target */
    if (rnd() % 60 == 0) pad |= 1u << 13;   /* blade */
    if (rnd() % 20 == 0) pad |= 1u << 9;    /* boost tapped */
    return pad;
}

/* ---------------- a simulated network, every packet through the host ---------------- */

#define QMAX 65536
typedef struct { int to; int at; int len; uint8_t data[ACR_HR_PACKET_MAX]; } packet;
static packet q[QMAX];
static int qn;
typedef struct { int lag, jitter, loss; } link;
static long bytes_from_host, bytes_to_host;

static void send_packet(int to, const uint8_t *d, int len, int now, const link *l) {
    if (l->loss && (int)(rnd() % 100) < l->loss) return;
    if (qn >= QMAX) return;
    packet *p = &q[qn++];
    p->to = to;
    p->at = now + l->lag + (l->jitter ? (int)(rnd() % (unsigned)(l->jitter + 1)) : 0);
    p->len = len;
    memcpy(p->data, d, (size_t)len);
}

static acr_hr M[ACR_HR_PLAYERS];
static int g_fighters;   /* fighters when more than the machines (the rest AI) */

static void deliver(int now, int n) {
    for (int i = 0; i < qn;) {
        if (q[i].at <= now) {
            if (q[i].to < n) acr_hr_read(&M[q[i].to], q[i].data, q[i].len);
            q[i] = q[--qn];       /* out of order on purpose */
        } else {
            ++i;
        }
    }
}

static void send_from(int k, int n, int now, const link *l) {
    uint8_t buf[ACR_HR_PACKET_MAX];
    if (k == 0) {
        for (int to = 1; to < n; ++to) {
            const int len = acr_hr_write(&M[0], to, buf, sizeof buf);
            if (len) { send_packet(to, buf, len, now, l); bytes_from_host += len; }
        }
    } else {
        const int len = acr_hr_write(&M[k], 0, buf, sizeof buf);
        if (len) { send_packet(0, buf, len, now, l); bytes_to_host += len; }
    }
}

/* n machines, the host runs `frames` steps; then the network drains and
 * every guest's match from the host's pads must equal the host's. corrupt:
 * that guest has one AP less on an AC. leave: guest 1 says goodbye at
 * step 300. ai: seats the AI fills from the start. */
static void play(const char *name, int n, int frames, const link *l, int corrupt, int leave, uint16_t ai) {
    qn = 0;
    bytes_from_host = bytes_to_host = 0;
    static acr_gen1_battle other;
    const int nf = g_fighters > n ? g_fighters : n;
    start.count = (uint8_t)nf;
    for (int i = 0; i < nf; ++i) {
        const uint16_t yaw = (uint16_t)(i * 4096 / nf);
        acr_gen1_ac_spawn(&start.f[i].ac, &def, -(int32_t)((int64_t)5000 * acr_gen1_sin(yaw) / 4096) * 64,
                          -(int32_t)((int64_t)5000 * acr_gen1_cos(yaw) / 4096) * 64, yaw);
        start.f[i].team = (uint8_t)(i % 4);
    }
    other = start;
    other.f[0].ap -= 1;
    acr_gen1_match_rules r = rules;
    r.round_ms = 0;
    r.ai_mask = ai;
    r.ai_seed = 31;
    for (int k = 0; k < ACR_HR_PLAYERS; ++k) acr_gen1_ai_preset(&r.ai[k], ACR_GEN1_AI_BALANCED);
    for (int k = 0; k < n; ++k) acr_hr_init(&M[k], n, k, corrupt && k == corrupt ? &other : &start, &r);
    pilot pl[ACR_HR_PLAYERS];
    memset(pl, 0, sizeof pl);
    long guessed = 0, guessed_right = 0;
    int now = 0, left = 0, most_behind = 0;
    for (int it = 0; M[0].frame < (uint32_t)frames; ++it, now += 16) {
        deliver(now, n);
        for (int k = 0; k < n; ++k) {
            if (k == 1 && left) continue;
            acr_hr *m = &M[k];
            if (k == 1 && leave && M[1].frame >= 300) {
                uint8_t bye[8];
                const int len = acr_hr_write_bye(m, bye, sizeof bye);
                send_packet(0, bye, len, now, l);
                left = 1;
                continue;
            }
            int runs = 1;
            if (k) { const int a = acr_hr_adjust(m); runs = a < 0 ? 0 : a > 0 ? 2 : 1; }
            for (int r_ = 0; r_ < runs; ++r_) {
                const acr_rb_pad p = next_pad(&pl[k]);
                if (!acr_hr_tick(m, p)) break;
            }
            send_from(k, n, now, l);
            if (k) {
                const int behind = (int)M[0].frame - (int)m->frame;
                if (behind > most_behind) most_behind = behind;
                /* How often our guess of our own controls is what the host used. */
                acr_rb_pad pads[ACR_HR_PLAYERS];
                const uint32_t f = m->have_next ? m->have_next - 1 : 0;
                if (m->have_next && acr_hr_pads(m, f, pads, NULL) && m->own_for[f % ACR_HR_RING] == f + 1) {
                    ++guessed;
                    guessed_right += pads[k] == m->own[f % ACR_HR_RING];
                }
            }
        }
    }
    /* Drain: the host stops; the guests get the rest of its steps. */
    for (int it = 0; it < 400; ++it, now += 16) {
        deliver(now, n);
        int all = 1;
        for (int k = 1; k < n; ++k) {
            if (k == 1 && left) continue;
            acr_hr_tick(&M[k], 0);
            send_from(k, n, now, l);
            all &= M[k].conf_frame == M[0].frame;
        }
        send_from(0, n, now, l);
        if (all) break;
    }
    const uint32_t h = acr_gen1_match_hash(&M[0].cur);
    int same = 1;
    for (int k = 1; k < n; ++k) {
        if (k == 1 && left) continue;
        EXPECT(M[k].conf_frame == M[0].frame);
        if (corrupt == k) continue;
        same &= M[k].conf_frame == M[0].frame && acr_gen1_match_hash(&M[k].conf) == h;
        EXPECT(!acr_hr_desync(&M[k]));
    }
    EXPECT(same);
    const double secs = frames / 60.0;
    printf("%-34s %2d players: host late pads %5.1f%%, own guess right %5.1f%%, host out %6.0f kbit/s (%4.0f a guest), "
           "guest out %4.0f kbit/s, checks %u\n", name, n,
           100.0 * M[0].late / ((double)frames * (n - 1 - (left ? 1 : 0)) + 1), guessed ? 100.0 * guessed_right / guessed : 0.0,
           bytes_from_host * 8 / 1000.0 / secs, bytes_from_host * 8 / 1000.0 / secs / (n - 1),
           bytes_to_host * 8 / 1000.0 / secs / (n - 1), M[n - 1].checks_ok);
    if (corrupt) {
        EXPECT(acr_hr_desync(&M[corrupt]) == ACR_HR_HASH_EVERY + 1 || acr_hr_desync(&M[corrupt]) == ACR_HR_HASH_EVERY);
        EXPECT(M[0].desync_from >> corrupt & 1);
    } else {
        EXPECT(!M[0].desync_from);
        EXPECT(M[n - 1].checks_ok >= (uint32_t)(frames / ACR_HR_HASH_EVERY) - 2);
    }
    if (leave) {
        EXPECT(M[0].gone >> 1 & 1);
        EXPECT(M[0].rules.ai_mask >> 1 & 1);            /* the AI flies them now */
        EXPECT(M[n - 1].conf_rules.ai_mask >> 1 & 1);   /* ... on the guests too */
    }
    (void)most_behind;
}

int main(void) {
    setup();
    const link lan = { 1, 0, 0 }, home = { 40, 10, 2 }, far = { 90, 30, 5 }, awful = { 150, 60, 10 };
    play("2 players, LAN", 2, 1200, &lan, 0, 0, 0);
    play("4 players, 40 ms 2% loss", 4, 1200, &home, 0, 0, 0);
    play("8 players, 40 ms 2% loss", 8, 900, &home, 0, 0, 0);
    play("16 players, LAN", 16, 600, &lan, 0, 0, 0);
    play("16 players, 40 ms 2% loss", 16, 900, &home, 0, 0, 0);
    play("16 players, 90 ms 5% loss", 16, 900, &far, 0, 0, 0);
    play("16 players, 150 ms 10% loss", 16, 600, &awful, 0, 0, 0);
    g_fighters = 16;   /* AI seats: 6 players and 10 AI ACs in 16 fighters */
    play("6 players + 10 AI ACs", 6, 900, &home, 0, 0, 0xFFC0);
    g_fighters = 0;
    play("16 players, one leaves at 300", 16, 600, &home, 0, 1, 0);
    play("16 players, guest 5 different data", 16, 300, &home, 5, 0, 0);

    /* Junk is refused. */
    {
        acr_hr h;
        static acr_hr g;
        acr_gen1_match_rules r = rules;
        start.count = 2;
        acr_hr_init(&h, 2, 0, &start, &r);
        acr_hr_init(&g, 2, 1, &start, &r);
        const uint8_t junk[40] = { 'H', 'R', 1, 2, 9 };
        EXPECT(acr_hr_read(&h, junk, sizeof junk) == 0);          /* player 9 of 2 */
        EXPECT(acr_hr_read(&h, junk, 3) == 0);
        const uint8_t wrong[40] = { 'L', 'S', 1, 1 };
        EXPECT(acr_hr_read(&g, wrong, sizeof wrong) == 0);
        uint8_t buf[ACR_HR_PACKET_MAX];
        EXPECT(acr_hr_write(&h, 0, buf, sizeof buf) == 0);      /* the host doesn't write to itself */
        EXPECT(acr_hr_write(&g, 1, buf, sizeof buf) == 0);      /* a guest writes only to the host */
        EXPECT(acr_hr_adjust(&h) == 0);
    }
    if (failures) printf("%d FAILED\n", failures);
    else printf("host-run netplay: all passed\n");
    return failures ? 1 : 0;
}
