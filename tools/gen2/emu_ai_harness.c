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


/* The situation the special moves and extensions read (emu_ai.py sit_txt). */
static void read_sit(void)
{
    memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w);
    ai.pilot = pilot;
    w.line_clear = (uint8_t)ri(); ai.d[1] = rf(); ai.ground_dist = rf(); ai.rel_yaw = rf(); ai.energy_share = rf();
    ai.from_target = rf();
    w.self.arm = (uint8_t)ri(); w.self.state = (uint8_t)ri(); w.self.airborne = (uint8_t)ri();
    w.self.build_flags = (uint32_t)ri();
    if (ri()) { ai.timer[T_BLADE].ring_bits[0] = 0x2000; ai.timer[T_BLADE].ring_n[0] = 1; }
    w.self.shield_up = (uint8_t)ri();
    for (int k = 0; k < 3; ++k) w.self.pos[k] = rf();
    w.self.yaw = rf(); w.self.height = rf(); w.self.shield_cover[0] = rf(); w.self.shield_cover[1] = rf();
    for (int k = 0; k < 3; ++k) w.target.pos[k] = rf();
    w.target.arm = (uint8_t)ri(); w.target.state = (uint8_t)ri();
    w.shot.id = ri();
    for (int k = 0; k < 3; ++k) w.shot.pos[k] = rf();
}

static float g_free;
static float fixed_ray(void *c, const float f[3], const float d[3], float m) { (void)c; (void)f; (void)d; (void)m; return g_free; }

static void more_ops(const char *op)
{
    if (!strcmp(op, "spinit")) {
        memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w); memset(pilot, 0, sizeof pilot);
        ai.pilot = pilot;
        w.self.left_kind = (uint8_t)ri(); w.self.arms_type = (uint8_t)ri();
        for (int i = 0; i < 0x40; ++i) pilot[0x1C40 + i] = (uint8_t)ri();
        special_init(&ai, &w.self);
        printf("%d %d %d %d %d %d %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n", ai.sp.type, ai.sp.plan,
               ai.sp.frames[0], ai.sp.frames[1], ai.sp.held, ai.sp.hold, bits(ai.sp.energy[0]), bits(ai.sp.angle),
               bits(ai.sp.dmax[0]), bits(ai.sp.hmax[0]), bits(ai.sp.energy[1]), bits(ai.sp.angle2), bits(ai.sp.dmin),
               bits(ai.sp.dmax[1]), bits(ai.sp.hmax[1]), bits(ai.sp.up), bits(ai.sp.down));
    } else if (!strcmp(op, "special")) {
        const int plan = ri();
        read_sit();
        ai.sp.n[0] = ri(); ai.sp.n[1] = ri();
        ai.sp.frames[0] = ri(); ai.sp.energy[0] = rf(); ai.sp.angle = rf(); ai.sp.dmax[0] = rf(); ai.sp.hmax[0] = rf();
        ai.sp.frames[1] = ri(); ai.sp.energy[1] = rf(); ai.sp.dmin = rf(); ai.sp.dmax[1] = rf(); ai.sp.hmax[1] = rf();
        ai.sp.held = ri(); ai.sp.up = rf(); ai.sp.down = rf(); ai.sp.hold = ri();
        if (plan == 1) { special_blade(&ai, &w); printf("%x %d %d\n", (unsigned)ai.pad, ai.sp.n[0], ai.sp.n[1]); }
        else { special_shield(&ai, &w); printf("%x %d\n", (unsigned)ai.pad, ai.sp.held); }
    } else if (!strcmp(op, "ext")) {
        const int kind = ri();
        read_sit();
        const int nw = ri();
        w.target.weapons = (uint8_t)nw;
        for (int k = 0; k < nw; ++k) w.target.w[k].row = (uint8_t)ri();
        for (int k = 0; k < nw; ++k) w.target.w[k].cls = (uint8_t)ri();
        for (int k = 0; k < nw; ++k) w.target.w[k].ammo = (uint16_t)ri();
        w.target.current = (uint8_t)ri(); w.self.ext_ammo = (uint16_t)ri(); w.self.ext_on = (uint8_t)ri();
        int flips[3];
        for (int k = 0; k < 3; ++k) flips[k] = ri();
        g_free = rf(); w.ray = fixed_ray;
        w.in_max[0] = rf(); w.in_max[2] = rf(); w.in_min[0] = rf(); w.in_min[2] = rf();
        w.self.ext_kind = (uint8_t)kind;
        ext_init(&ai, &w.self);
        printf("%d", ai.ext.plan == EXT_CHOOSE ? 4 : ai.ext.plan);
        for (int f = 0; f < 70; ++f) {
            for (int k = 0; k < 3; ++k) if (flips[k] == f) w.self.ext_on ^= 1;
            ai.pad = 0;
            extension(&ai, &w);
            printf(" %x.%d.%d", (unsigned)ai.pad, ai.ext.step, ai.ext.count);
        }
        printf("\n");
    } else if (!strcmp(op, "fire")) {
        const int style = ri();
        memset(&ai, 0, sizeof ai); memset(&w, 0, sizeof w); memset(pilot, 0, sizeof pilot);
        ai.pilot = pilot;
        acr_gen2_ai_wpn x; memset(&x, 0, sizeof x);
        acr_gen2_ai_weapon sl; memset(&sl, 0, sizeof sl);
        for (int k = 0; k < 4; ++k) x.s[k] = ri();
        w.self.target_set = (uint8_t)ri(); w.self.locked = (uint8_t)ri(); w.self.locks = (uint8_t)ri();
        w.self.lock_busy = (uint8_t)ri(); w.self.lock_full = (uint8_t)(ri() == 1);
        sl.row = (uint8_t)ri(); sl.ammo = (uint16_t)ri(); sl.max_locks = (uint8_t)ri();
        w.line_clear = (uint8_t)ri(); w.self.headroom = rf(); w.target.build_flags = (uint32_t)ri();
        ai.seed = (uint32_t)ri();
        x.lock_chance = rf(); x.free_chance = rf(); sl.range = rf(); ai.dist = rf(); ai.rel_yaw = rf(); ai.rel_pitch = rf();
        for (int k = 0; k < 3; ++k) w.self.pos[k] = rf();
        w.self.state = (uint8_t)ri(); ai.flags = (uint32_t)ri(); ai.pad_prev = (uint32_t)ri();
        w.in_max[0] = rf(); w.in_max[2] = rf(); w.in_min[0] = rf(); w.in_min[2] = rf();
        uint8_t *h = pilot + 0x800 + 0x400;
        h[0xF] = (uint8_t)ri(); h[0x10] = (uint8_t)ri(); h[0x11] = (uint8_t)ri();
        const int d412 = ri(); h[0x12] = (uint8_t)d412; h[0x13] = (uint8_t)(d412 >> 8);
        ai.target_still = (uint16_t)ri();
        x.cone[0] = (uint8_t)ri(); x.cone[1] = (uint8_t)ri();
        x.lock_frames = (uint16_t)ri(); ri(); ri(); ri();
        x.style = style == 2 ? 2 : 3; x.standing = style == 33;
        const int r = style == 2 ? fire_missile(&ai, &w, &x, &sl) : fire_cannon(&ai, &w, &x, &sl);
        printf("%x %d %08x %d %d %d %d %d %d %d\n", (unsigned)ai.pad, r ? 1 : 0, bits(x.free_chance), x.s[0], x.s[1], x.s[2],
               x.s[3], x.lock_frames, x.cone[0], x.cone[1]);
    }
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
        } else more_ops(op);
        fflush(stdout);
    }
    return 0;
}
