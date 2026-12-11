/* AI pilot training (acr_gen1_pilot.h): the pilot profile, its text, the
 * hard brain flying it, the per-fight summary and its recorder.
 *
 * Built with -DGOLDEN_ONLY against an older acr_gen1 (before pilots), this
 * file prints the fight fingerprints the hard brain gave then; the numbers
 * in k_golden below came from that (2026-12-03, main at 6e71061), so a
 * pilot-less AI is checked to fight exactly as before. */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_ai.h"
#ifndef GOLDEN_ONLY
#include "acr_gen1_pilot.h"
#include "acr_gen1_fit.h"
#endif

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;

static acr_gen1_weapon rifle(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN;
    strcpy(w.name, "RIFLE");
    w.attack = 218; w.ammo = 200; w.range = 6100;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200; w.lock_value = 60;
    w.interval = 5; w.hold = 13; w.speed = 700; w.shots = 1;
    return w;
}

static acr_gen1_weapon small_missile(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_MISSILE;
    strcpy(w.name, "MISSILE");
    w.attack = 830; w.ammo = 40; w.range = 8000;
    w.box_w = 200; w.box_h = 200; w.inner_w = 160; w.inner_h = 160;
    w.interval = 10; w.lock_value = 128; w.lock_ticks = (256 - 128) / 8; w.max_locks = 4;
    w.volley_a = 1; w.ignition = 1;
    w.flight = (acr_gen1_flight){ 50, 60, 80, 350, 110, 1024, 0 };
    return w;
}

static acr_gen1_weapon blade(void) {
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_BLADE;
    strcpy(w.name, "LS-2001");
    w.attack = 738; w.energy = 1; w.range = ACR_GEN1_BLADE_REACH; w.charge_drain = 2050;
    return w;
}

#define ARENA 6000

static void setup(acr_gen1_battle *b) {
    memset(b, 0, sizeof *b);
    b->step_ms = 1000 / 60;
    b->step_rate = 60;
    b->gen1_rate = 22;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        f->def = &def;
        f->intercept_shot = -1;
        f->swing_target = -1;
        acr_gen1_ac_spawn(&f->ac, &def, 0, i ? 2500 * 64 : -2500 * 64, i ? 2048 : 0);
        f->ap = f->ap_max = 8384;
        f->shell_factor = 27;
        f->energy_factor = 32;
        f->weapon[0] = rifle();
        f->weapon[1] = small_missile();
        f->weapon[2] = blade();
#ifndef GOLDEN_ONLY
        f->weapon[0].slot = ACR_GEN1_SLOT_HAND; f->weapon[0].part = 4;
        f->weapon[1].slot = ACR_GEN1_SLOT_BACK_L; f->weapon[1].part = 20;
        f->weapon[2].slot = ACR_GEN1_SLOT_BLADE; f->weapon[2].part = 1;
#endif
        f->weapons = 3;
        for (int k = 0; k < 3; ++k) f->ammo[k] = f->weapon[k].ammo;
    }
}

static void walls(acr_gen1_battle *b) {
    const int32_t lim = ARENA * 64;
    for (int k = 0; k < 2; ++k) {
        acr_gen1_ac *q = &b->f[k].ac;
        int32_t *const xs[3] = { &q->x, &q->px, &q->sx }, *const zs[3] = { &q->z, &q->pz, &q->sz };
        for (int c = 0; c < 3; ++c) {
            if (*xs[c] > lim) { *xs[c] = lim; q->vx = 0; }
            if (*xs[c] < -lim) { *xs[c] = -lim; q->vx = 0; }
            if (*zs[c] > lim) { *zs[c] = lim; q->vz = 0; }
            if (*zs[c] < -lim) { *zs[c] = -lim; q->vz = 0; }
        }
    }
}

static uint32_t fnv(uint32_t h, int32_t v) {
    for (int i = 0; i < 4; ++i) h = (h ^ (uint8_t)(v >> (i * 8))) * 16777619u;
    return h;
}

typedef struct fight { uint32_t hash; int steps, result; int64_t dist_sum; int shots0, air0; } fight;

/* Both sides flown by the hard brain for up to `seconds`: a fingerprint of
 * every step (positions, AP, energy, the buttons pressed). */
static fight fly(const acr_gen1_ai_profile *p0, const acr_gen1_ai_profile *p1, uint32_t seed, int seconds) {
    static acr_gen1_battle b;
    static acr_gen1_ai ai[2];
    fight r;
    memset(&r, 0, sizeof r);
    r.hash = 2166136261u;
    setup(&b);
    acr_gen1_ai_init(&ai[0], p0, seed);
    acr_gen1_ai_init(&ai[1], p1, seed * 7 + 1);
    const int total = seconds * 60;
    for (r.steps = 0; r.steps < total; ++r.steps) {
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        acr_gen1_ai_step(&ai[0], &b, 0, ARENA, &in[0], &act[0]);
        acr_gen1_ai_step(&ai[1], &b, 1, ARENA, &in[1], &act[1]);
        for (int k = 0; k < 2; ++k) {
            r.hash = fnv(r.hash, in[k].move * 9 + in[k].strafe * 3 + in[k].turn);
            r.hash = fnv(r.hash, in[k].boost | act[k].fire << 1 | act[k].blade << 2 | act[k].next_weapon << 3 | (in[k].look & 3) << 4);
        }
        acr_gen1_battle_step(&b, in, act);
        walls(&b);
        for (int k = 0; k < 2; ++k) {
            const acr_gen1_ac *a = &b.f[k].ac;
            r.hash = fnv(r.hash, a->x); r.hash = fnv(r.hash, a->y); r.hash = fnv(r.hash, a->z);
            r.hash = fnv(r.hash, b.f[k].ap); r.hash = fnv(r.hash, a->energy);
        }
        const int64_t dx = (b.f[1].ac.x - b.f[0].ac.x) / 64, dz = (b.f[1].ac.z - b.f[0].ac.z) / 64;
        int64_t d2 = dx * dx + dz * dz, q = 0;
        while ((q + 1) * (q + 1) <= d2) q += (q + 1) * (q + 1) * 4 <= d2 ? q + 1 : 1;
        r.dist_sum += q;
        r.air0 += b.f[0].ac.state == ACR_GEN1_AIR;
        for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k)
            r.shots0 += b.shot[k].active && b.shot[k].owner == 0 && b.shot[k].age == 0 && !b.shot[k].travelled;
        r.result = acr_gen1_battle_result(&b, 0);
        if (r.result) break;
    }
    return r;
}

static void set_def(void) {
    def.stats.energy_capacity = 28000;
    def.stats.rise_drain = 400;
    def.stats.refill_standing = 200;
    def.stats.refill_moving = 100;
    def.stats.red_zone = 8000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41; def.stats.friction = 43;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    def.step_rate = 60; def.gen1_rate = 22;
    static const acr_gen1_root_key k_fwd[] = { { 2, 0, 0, -248 }, { 4, 0, 0, -548 } };
    static const acr_gen1_root_key k_back[] = { { 4, 0, 0, 400 } };
    static const acr_gen1_root_key k_left[] = { { 4, 400, 0, 0 } };
    static const acr_gen1_root_key k_right[] = { { 4, -400, 0, 0 } };
    static const acr_gen1_root_key k_jump[] = { { 7, 0, 0, 0 }, { 9, 0, -400, 0 } };
    static const acr_gen1_root_track t_fwd = { 4, 2, k_fwd }, t_back = { 4, 1, k_back },
        t_left = { 4, 1, k_left }, t_right = { 4, 1, k_right }, t_jump = { 9, 2, k_jump };
    def.anim[ACR_GEN1_ANIM_WALK] = &t_fwd;
    def.anim[ACR_GEN1_ANIM_BACK] = &t_back;
    def.anim[ACR_GEN1_ANIM_STRAFE_L] = &t_left;
    def.anim[ACR_GEN1_ANIM_STRAFE_R] = &t_right;
    def.anim[ACR_GEN1_ANIM_JUMP] = &t_jump;
    def.landing_steps = 20;
}

/* The fights the fingerprints cover: each preset against the next, and a
 * custom one with odd sliders and skill. */
#define GOLDEN_N 6
static void golden_profiles(acr_gen1_ai_profile p[GOLDEN_N]) {
    for (int k = 0; k < 5; ++k) {
        acr_gen1_ai_preset(&p[k], k + 1);
        p[k].brain = ACR_GEN1_BRAIN_UTILITY;
    }
    acr_gen1_ai_preset(&p[5], ACR_GEN1_AI_BALANCED);
    p[5].brain = ACR_GEN1_BRAIN_UTILITY;
    const uint8_t odd[6] = { 17, 63, 81, 3, 99, 41 };
    memcpy(p[5].slider, odd, sizeof odd);
    p[5].preset = ACR_GEN1_AI_CUSTOM;
    p[5].skill = 77;
}

/* Main at 6e71061 (before AI pilot training), from -DGOLDEN_ONLY; was
 * { 1879072366u, 3328031646u, 2066955340u, 3784255001u, 1613616118u,
 * 3448116919u } until rules 44 (2026-12-11: missiles lead their target, the
 * vertical missile's turn, the launch's quarter rise / fall) changed how
 * missiles fly. The pilots-equal-sliders check below is what matters. */
static const uint32_t k_golden[GOLDEN_N] = { 2177689253u, 1001642344u, 3003244062u, 3784255001u, 2916172256u, 1875485266u };

#ifdef GOLDEN_ONLY
int main(void) {
    set_def();
    acr_gen1_ai_profile p[GOLDEN_N];
    golden_profiles(p);
    for (int k = 0; k < GOLDEN_N; ++k) {
        const fight f = fly(&p[k], &p[(k + 1) % GOLDEN_N], 1234u + (uint32_t)k * 101u, 60);
        printf("%uu,%s", f.hash, k + 1 < GOLDEN_N ? " " : "\n");
    }
    (void)k_golden;
    return 0;
}
#else

/* ---- the recorder, fed by a scripted player ---- */

static void recorder_tests(void) {
    static acr_gen1_battle b;
    static acr_gen1_rec r;
    static acr_gen1_ai foe;
    setup(&b);
    acr_gen1_ai_profile fp;
    acr_gen1_ai_preset(&fp, ACR_GEN1_AI_BALANCED);
    fp.brain = ACR_GEN1_BRAIN_UTILITY;
    acr_gen1_ai_init(&foe, &fp, 99);
    acr_gen1_rec_start(&r, &b, 0, ACR_GEN1_REC_ARENA, 35, 7);
    EXPECT(r.on && r.s.weapons == 3 && r.s.w[0].slot == ACR_GEN1_SLOT_HAND && r.s.w[1].kind == ACR_GEN1_MISSILE);
    EXPECT(r.s.w[2].kind == ACR_GEN1_BLADE && r.s.w[0].part == 4);
    /* The player: 1 s of READY, then walks forward holding the trigger in
     * bursts, boosts now and then, strafes left then right. */
    int boosts = 0, prev_boost = 0, flips = 0, prev_strafe = 0;
    const int steps = 25 * 60;
    for (int i = 0; i < steps; ++i) {
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        const int live = i >= 60;
        if (live) {
            in[0].move = 1;
            in[0].strafe = (int8_t)((i / 120) % 2 ? 1 : -1);
            in[0].boost = (uint8_t)(i % 300 < 30);
            act[0].fire = (uint8_t)(i % 40 < 20);
            /* steer at the foe */
            acr_gen1_ai_view v;
            acr_gen1_ai_look(&b, 0, ARENA, &v);
            if (v.bearing > 20) in[0].turn = 1; else if (v.bearing < -20) in[0].turn = -1;
            if (in[0].boost && !prev_boost) ++boosts;
            if (in[0].strafe && prev_strafe && in[0].strafe != prev_strafe) ++flips;
            prev_boost = in[0].boost;
            prev_strafe = in[0].strafe;
            acr_gen1_ai_step(&foe, &b, 1, ARENA, &in[1], &act[1]);
        }
        acr_gen1_rec_step(&r, &b, 0, ARENA, &in[0], &act[0], b.step_ms, live);
        acr_gen1_battle_step(&b, in, act);
        walls(&b);
    }
    const acr_gen1_rec_summary *s = &r.s;
    uint32_t range_sum = 0, fwd_sum = 0;
    for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) { range_sum += s->range_ms[k]; fwd_sum += s->fwd_ms[k]; }
    EXPECT(s->live_ms == (uint32_t)((steps - 60) * b.step_ms));
    EXPECT(range_sum == s->live_ms && fwd_sum == s->live_ms);
    EXPECT(s->ground_ms + s->air_ms == s->live_ms);
    EXPECT(s->strafe_l_ms + s->strafe_r_ms + s->strafe_none_ms == s->live_ms);
    EXPECT(s->strafe_flips == (uint32_t)flips);
    EXPECT(s->boosts == (uint32_t)boosts);
    uint32_t starts = 0;
    for (int k = 0; k < ACR_GEN1_REC_ENERGY; ++k) starts += s->boost_start_e[k];
    EXPECT(starts == s->boosts);
    EXPECT(s->w[0].presses > 0);                 /* the rifle was in hand */
    EXPECT(s->open_dist_start == 5000 || (s->open_dist_start > 4900 && s->open_dist_start < 5100));
    EXPECT(s->open_fwd_ms >= 4900 && s->open_fwd_ms < ACR_GEN1_REC_OPEN_MS + (uint32_t)b.step_ms);
    uint32_t stand = 0;
    for (int k = 0; k < ACR_GEN1_REC_STANDINGS; ++k) stand += s->stand_ms[k];
    EXPECT(stand == s->live_ms);

    /* Finishing: a win counts, a short fight or a draw doesn't. */
    {
        acr_gen1_rec c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS) == 1 && c.s.result == ACR_GEN1_REC_WIN);
        c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 2, ACR_GEN1_REC_MIN_MS) == 1 && c.s.result == ACR_GEN1_REC_LOSS);
        c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 3, ACR_GEN1_REC_MIN_MS) == 0 && c.s.result == ACR_GEN1_REC_DRAW);
        c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 0, ACR_GEN1_REC_MIN_MS) == 0);   /* not decided (left, disconnected) */
        c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, 60000) == 0);                 /* too short */
        c = r;
        EXPECT(acr_gen1_rec_finish(&c, &b, 1, 2, ACR_GEN1_REC_MIN_MS) == 1 && c.s.result == ACR_GEN1_REC_WIN);   /* the other side */
        /* A quick kill (2026-12-05): 6 s of real fighting counts; the same
         * 6 s with no shots, or standing still, doesn't. */
        EXPECT(ACR_GEN1_REC_MIN_MS <= 6000);
        c = r;
        c.s.live_ms = 6000;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS) == 1);
        c = r;
        c.s.live_ms = 4000;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS) == 0);   /* under 5 s */
        c = r;
        c.s.live_ms = 6000;
        for (uint32_t k = 0; k < c.s.weapons; ++k) c.s.w[k].presses = 0;
        c.s.blade_swings = 0;
        EXPECT(!acr_gen1_rec_engaged(&c.s));
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS) == 0);   /* never fired */
        c = r;
        c.s.live_ms = 6000;
        memset(c.s.fwd_ms, 0, sizeof c.s.fwd_ms);
        memset(c.s.back_ms, 0, sizeof c.s.back_ms);
        c.s.strafe_l_ms = c.s.strafe_r_ms = c.s.boost_ms = 0;
        EXPECT(acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS) == 0);   /* never moved */
    }

    /* The stage: id + 1, the open floor 1, older fights 0. */
    {
        acr_gen1_rec c = r;
        acr_gen1_rec_set_stage(&c, 27);
        EXPECT(c.s.stage == 28);
        acr_gen1_rec_set_stage(&c, -1);
        EXPECT(c.s.stage == 1);
        static acr_gen1_rec_summary old;
        EXPECT(acr_gen1_rec_read(&old, "[fight]\nformat = 1\nlive_ms = 20000\n") && old.stage == 0);
    }

    /* The text, both ways. */
    {
        static char text[16384];
        acr_gen1_rec c = r;
        acr_gen1_rec_set_stage(&c, 74);
        acr_gen1_rec_finish(&c, &b, 0, 1, ACR_GEN1_REC_MIN_MS);
        const size_t n = acr_gen1_rec_write(&c.s, text, sizeof text);
        EXPECT(n > 0 && n < sizeof text);
        EXPECT(strstr(text, "[fight]\nformat = 1\n") != NULL);
        static acr_gen1_rec_summary back;
        EXPECT(acr_gen1_rec_read(&back, text));
        EXPECT(!memcmp(&back, &c.s, sizeof back));
        EXPECT(!acr_gen1_rec_read(&back, "[fight]\nformat = 2\n"));
    }
    EXPECT(acr_gen1_rec_range_bin(0) == 0 && acr_gen1_rec_range_bin(499) == 0 && acr_gen1_rec_range_bin(500) == 1);
    EXPECT(acr_gen1_rec_range_bin(6999) == 8 && acr_gen1_rec_range_bin(7000) == 9 && acr_gen1_rec_range_bin(99999) == 9);
    EXPECT(acr_gen1_rec_energy_bin(0, 100) == 0 && acr_gen1_rec_energy_bin(100, 100) == 9 && acr_gen1_rec_energy_bin(55, 100) == 5);
}

int main(void) {
    set_def();

    /* The pilot the balanced sliders mean. */
    acr_gen1_ai_profile bal;
    acr_gen1_ai_preset(&bal, ACR_GEN1_AI_BALANCED);
    bal.brain = ACR_GEN1_BRAIN_UTILITY;
    EXPECT(!bal.pilot.present);
    acr_gen1_pilot pb;
    acr_gen1_pilot_from_sliders(&pb, bal.slider, bal.skill);
    EXPECT(pb.present && pb.react_ms == 220 && pb.aim_err == 60 && pb.dist == 2400 && pb.dist_blade == 2400);
    EXPECT(pb.band == 450 && pb.strafe_flip == 51 && pb.strafe_ms == 1700 && pb.dodge == 35 && pb.reserve == 27);
    EXPECT(pb.boost_floor == 20 && pb.missile_bias == 0 && pb.cannon_bias == -12 && pb.blade == 21 && pb.blade_wait == 400);
    EXPECT(pb.fire_gun == 65 && pb.fire_missile == 70 && pb.lock_wait == 50 && pb.reserve_blade == 1);
    EXPECT(!pb.missile_react_ms && !pb.sight_ms && !pb.waste && !pb.overdrain && !pb.open_ms && !pb.retreat_ap);
    EXPECT(acr_gen1_pilot_valid(&pb));
    {   /* every preset's pilot is inside the ranges */
        for (int k = 1; k < ACR_GEN1_AI_PRESETS; ++k) {
            acr_gen1_ai_profile q;
            acr_gen1_ai_preset(&q, k);
            acr_gen1_pilot pq;
            acr_gen1_pilot_from_sliders(&pq, q.slider, q.skill);
            EXPECT(acr_gen1_pilot_valid(&pq));
            for (int sk = 0; sk <= 100; sk += 25) {
                acr_gen1_pilot_from_sliders(&pq, q.slider, sk);
                EXPECT(acr_gen1_pilot_valid(&pq));
            }
        }
        const uint8_t lo[6] = { 0, 0, 0, 0, 0, 0 }, hi[6] = { 100, 100, 100, 100, 100, 100 };
        acr_gen1_pilot pq;
        acr_gen1_pilot_from_sliders(&pq, lo, 0); EXPECT(acr_gen1_pilot_valid(&pq));
        acr_gen1_pilot_from_sliders(&pq, hi, 100); EXPECT(acr_gen1_pilot_valid(&pq));
    }

    /* Text both ways; clamping; an unknown format is refused. */
    {
        acr_gen1_pilot p = pb, q;
        p.dist = 3100; p.waste = 12; p.open_ms = 2000; p.open_move = -1; p.ahead_push = -600;
        p.weapon[ACR_GEN1_PILOT_W_HAND] = (acr_gen1_pilot_weapon){ 1, 4, 2800, 10, 80 };
        static char text[4096];
        const size_t n = acr_gen1_pilot_write(&p, text, sizeof text);
        EXPECT(n > 0 && n < sizeof text && !strncmp(text, "format = 1\n", 11));
        EXPECT(strstr(text, "weapon_hand = [4, 2800, 10, 80]") != NULL);
        EXPECT(strstr(text, "weapon_blade") == NULL);
        EXPECT(acr_gen1_pilot_read(&q, text, &pb));
        EXPECT(!memcmp(&p, &q, sizeof p));
        EXPECT(!acr_gen1_pilot_read(&q, "format = 2\ndist = 100\n", &pb));
        EXPECT(acr_gen1_pilot_read(&q, "format = 1\nreact_ms = 5\naim_err = 9999\nopen_move = -7\nweapon_arms = [3, 99999, -80, 500]\n", &pb));
        EXPECT(q.react_ms == 60 && q.aim_err == 300 && q.open_move == -1 && q.dist == pb.dist);
        EXPECT(q.weapon[ACR_GEN1_PILOT_W_ARMS].on && q.weapon[ACR_GEN1_PILOT_W_ARMS].dist == 9000 &&
               q.weapon[ACR_GEN1_PILOT_W_ARMS].bias == -50 && q.weapon[ACR_GEN1_PILOT_W_ARMS].fire == 100);
        EXPECT(acr_gen1_pilot_valid(&q));
        q.react_ms = 1; EXPECT(!acr_gen1_pilot_valid(&q));
        EXPECT(!strcmp(acr_gen1_pilot_field_name(0), "react_ms"));
        EXPECT(!strcmp(acr_gen1_pilot_field_name(ACR_GEN1_PILOT_FIELDS - 1), "open_hop"));
        EXPECT(acr_gen1_pilot_weapon_slot(ACR_GEN1_SLOT_BACK_R) == ACR_GEN1_PILOT_W_BACK_R && acr_gen1_pilot_weapon_slot(ACR_GEN1_SLOT_LEGS) < 0);
    }

    /* A pilot-less AI fights exactly as before pilots (fingerprints from
     * main at 6e71061), and a pilot made from the same sliders fights the
     * same as no pilot. */
    {
        acr_gen1_ai_profile p[GOLDEN_N], q[GOLDEN_N];
        golden_profiles(p);
        for (int k = 0; k < GOLDEN_N; ++k) {
            q[k] = p[k];
            acr_gen1_pilot_from_sliders(&q[k].pilot, q[k].slider, q[k].skill);
        }
        for (int k = 0; k < GOLDEN_N; ++k) {
            const uint32_t seed = 1234u + (uint32_t)k * 101u;
            const fight a = fly(&p[k], &p[(k + 1) % GOLDEN_N], seed, 60);
            const fight c = fly(&q[k], &q[(k + 1) % GOLDEN_N], seed, 60);
            if (a.hash != k_golden[k]) printf("fight %d: fingerprint %uu, was %uu before pilots\n", k, a.hash, k_golden[k]);
            EXPECT(a.hash == k_golden[k]);
            EXPECT(c.hash == a.hash && c.steps == a.steps && c.result == a.result);
        }
    }

    /* Habits change how it fights. */
    {
        acr_gen1_ai_profile far_ = bal, near_ = bal;
        far_.pilot = pb; far_.pilot.dist = far_.pilot.dist_blade = 5200;
        near_.pilot = pb; near_.pilot.dist = near_.pilot.dist_blade = 900;
        int64_t far_sum = 0, near_sum = 0, far_n = 0, near_n = 0;
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const fight a = fly(&far_, &bal, seed, 40), c = fly(&near_, &bal, seed, 40);
            far_sum += a.dist_sum; far_n += a.steps;
            near_sum += c.dist_sum; near_n += c.steps;
        }
        EXPECT(far_n && near_n && far_sum / far_n > near_sum / near_n + 800);
        /* a pilot that never jumps or dashes stays on the ground more */
        acr_gen1_ai_profile ground = bal, flyer = bal;
        ground.pilot = pb; ground.pilot.hop = ground.pilot.chase_hop = ground.pilot.dodge_hop = 0; ground.pilot.dodge = 0;
        flyer.pilot = pb; flyer.pilot.hop = 60; flyer.pilot.chase_hop = 60; flyer.pilot.dodge_hop = 100; flyer.pilot.reserve = 5;
        int ga = 0, fa = 0;
        for (uint32_t seed = 1; seed <= 3; ++seed) { ga += fly(&ground, &bal, seed, 30).air0; fa += fly(&flyer, &bal, seed, 30).air0; }
        EXPECT(fa > ga);
        /* weapon habit: a big bias on the missile, and it leads with missiles */
        acr_gen1_ai_profile miss = bal;
        miss.pilot = pb;
        miss.pilot.weapon[ACR_GEN1_PILOT_W_BACK_L] = (acr_gen1_pilot_weapon){ 1, 20, 0, 50, 100 };
        miss.pilot.weapon[ACR_GEN1_PILOT_W_HAND] = (acr_gen1_pilot_weapon){ 1, 4, 0, -50, 0 };
        static acr_gen1_battle b;
        static acr_gen1_ai ai;
        setup(&b);
        acr_gen1_ai_init(&ai, &miss, 5);
        int picked_missile = 0;
        for (int i = 0; i < 600; ++i) {
            acr_gen1_input in[2]; acr_gen1_actions act[2];
            memset(in, 0, sizeof in); memset(act, 0, sizeof act);
            acr_gen1_ai_step(&ai, &b, 0, ARENA, &in[0], &act[0]);
            acr_gen1_battle_step(&b, in, act);
            if (b.f[0].current == 1) picked_missile = 1;
        }
        EXPECT(picked_missile);
        /* the same habit learned on another part doesn't apply */
        miss.pilot.weapon[ACR_GEN1_PILOT_W_BACK_L].part = 21;
        miss.pilot.weapon[ACR_GEN1_PILOT_W_HAND].part = 5;
        const fight x = fly(&miss, &bal, 9, 20), y = fly(&bal, &bal, 9, 20);
        EXPECT(x.hash == y.hash);
    }

    recorder_tests();

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 pilot: all passed\n");
    return 0;
}
#endif
