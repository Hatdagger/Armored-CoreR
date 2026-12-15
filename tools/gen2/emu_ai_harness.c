/* Harness for emu_ai.py: exposes acr_gen2_ai.c's routines, one case per input
 * line (floats as hex bit patterns), so they can be compared with the game's
 * own code run in an emulator.
 *   cc -O2 tools/gen2/emu_ai_harness.c -lm -o g2ai */
#include <stdio.h>
#include "../../src/gen2/acr_gen2_ai.c"

static float rf(void) { unsigned u; if (scanf("%x", &u) != 1) return 0; float f; memcpy(&f, &u, 4); return f; }
static int ri(void) { int v = 0; if (scanf("%d", &v) != 1) return 0; return v; }
static unsigned bits(float f) { unsigned u; memcpy(&u, &f, 4); return u; }

static acr_gen2_ai ai;
static acr_gen2_ai_world w;
static acr_gen2_ai_beh b;
static uint8_t pilot[ACR_GEN2_AI_PILOT_BYTES];

/* The common situation (the order emu_ai.py writes it). */
static void read_situation(void)
{
    memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w); memset(&b, 0, sizeof b);
    ai.pilot = pilot;
    for (int k = 0; k < 4; ++k) ai.drift[k] = rf();
    ai.from_target = rf(); ai.from_target_pitch = rf(); ai.pref = rf(); ai.dist = rf();
    ai.energy_share = rf(); ai.ground_dist = rf(); ai.d[1] = rf(); ai.rel_yaw = rf(); ai.rel_pitch = rf();
    w.line_clear = (uint8_t)ri(); ai.range_target = rf(); ai.frames = ri(); ai.height_pref = rf();
    w.self.leg_kind = (uint8_t)ri(); w.self.energy_max = ri(); w.self.energy = ri();
    w.self.ground_y = rf(); w.self.pos[1] = rf(); w.self.state = (uint8_t)ri(); w.self.airborne = (uint8_t)ri();
    w.self.weapons = 1; w.self.current = 0;
    w.self.w[0].ammo = (uint16_t)ri(); w.self.w[0].ammo_max = (uint16_t)ri();
    w.self.headroom = rf(); w.self.height = rf();
    w.target.charging = (uint8_t)ri(); w.target.stun = (int16_t)ri(); w.target.pos[1] = rf(); w.target.ground_y = rf();
    b.weight = rf(); b.flag = (uint8_t)ri(); b.step = (uint8_t)ri();
    for (int k = 0; k < 8; ++k) b.f[k] = rf();
}

int main(void)
{
    char op[24];
    while (scanf("%23s", op) == 1) {
        if (!strcmp(op, "shape")) {
            const int k = ri(); const float x = rf(), a = rf(), c = rf();
            const float r = k == 0 ? RISE(x, a, c) : k == 1 ? FALL(x, a, c) : PEAK(x, a, c);
            printf("%08x\n", bits(r));
        } else if (!strcmp(op, "stay")) {
            const int f = ri(), l = ri();
            printf("%08x\n", bits(stay_bonus(f, l)));
        } else if (!strcmp(op, "heading")) {
            const float x = rf(), z = rf();
            printf("%08x\n", bits(heading(x, z)));
        } else if (!strcmp(op, "movedir")) {
            memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w);
            w.self.yaw = rf(); const float h = rf();
            move_dir(&ai, &w, h);
            printf("%x\n", (unsigned)ai.pad);
        } else if (!strcmp(op, "score")) {
            const int id = ri(), cur = ri();
            read_situation();
            b.id = (uint8_t)id;
            printf("%08x\n", bits(beh_score(&ai, &w, &b, cur)));
        } else if (!strcmp(op, "timer")) {
            acr_gen2_ai_timer t;
            const int d = ri(), h = ri(), n = ri();
            timer_init(&t, (uint8_t)d, (uint8_t)h);
            for (int i = 0; i < n; ++i) {
                timer_in(&t, (uint16_t)ri());
                const unsigned o = timer_out(&t);
                printf("%s%x.%d", i ? " " : "", o, timer_busy(&t));
            }
            printf("\n");
        } else if (!strcmp(op, "binit")) {
            const int id = ri();
            uint8_t r[0x40] = { 0 };
            for (int i = 0; i < 0x40; ++i) r[i] = (uint8_t)ri();
            memset(&b, 0, sizeof b);
            b.id = (uint8_t)id;
            beh_init(&b, r);
            for (int k = 0; k < 8; ++k) printf("%s%08x", k ? " " : "", bits(b.f[k]));
            printf("\n");
        } else if (!strcmp(op, "wpn")) {
            acr_gen2_ai_weapon sl; memset(&sl, 0, sizeof sl);
            sl.row = (uint8_t)ri(); sl.cls = (uint8_t)ri(); sl.type = (uint8_t)ri(); sl.reload = (uint8_t)ri();
            sl.range = rf();
            const uint8_t *tb = NULL;
            memset(pilot, 0, sizeof pilot);
            memset(&ai, 0, sizeof ai); ai.pilot = pilot;
            const int t = table_of(sl.type);
            uint8_t *h = pilot + 0x800 + t * 0x500 + 0x400;
            for (int i = 0; i < 0x14; ++i) h[i] = (uint8_t)ri();
            (void)tb;
            acr_gen2_ai_wpn x;
            wpn_init(&ai, &x, &sl);
            printf("%d %08x %08x %08x %08x %08x %08x %08x %d %d %d %d\n", x.style, bits(x.base), bits(x.floor_), bits(x.ceil),
                   bits(x.lock_chance), bits(x.free_chance), bits(x.hit_gain), bits(x.pref), x.shortest, x.longest,
                   x.cone[0], x.cone[1]);
        } else if (!strcmp(op, "turn")) {
            memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w);
            w.self.yaw = rf(); w.self.yaw_speed = rf(); w.self.state = (uint8_t)ri(); w.self.airborne = (uint8_t)ri();
            w.self.turn_accel = rf(); w.self.turn_max = rf();
            ai.bearing = rf(); ai.turn_zone[0] = rf(); ai.turn_zone[1] = rf();
            ai.timer[T_TURN].hold = (uint16_t)ri();
            if (ri()) { ai.timer[T_TURN].ring_bits[0] = 0x20; ai.timer[T_TURN].ring_n[0] = 1; }
            const float want = rf();
            turn_to(&ai, &w, want);
            printf("%x\n", (unsigned)ai.pad);
        } else if (!strcmp(op, "aim")) {
            memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w);
            w.self.yaw = rf(); w.self.pitch = rf(); w.self.pitch_speed = rf();
            ai.bearing = rf(); ai.rel_yaw = rf(); ai.pitch_to = rf(); ai.rel_pitch = rf();
            w.self.turn_accel = 0.002f; w.self.turn_max = 0.03f; ai.turn_zone[0] = 9.0f; ai.turn_zone[1] = 9.0f;
            aim(&ai, &w);
            printf("%x\n", (unsigned)ai.pad);
        } else if (!strcmp(op, "gun")) {
            memset(&ai, 0, sizeof ai);
            acr_gen2_ai_weapon sl; memset(&sl, 0, sizeof sl);
            ai.dist = rf(); sl.range = rf();
            printf("%08x\n", bits(gun_score(&ai, &sl)));
        }
        fflush(stdout);
    }
    return 0;
}
