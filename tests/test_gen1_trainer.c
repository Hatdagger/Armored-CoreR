/* AI pilot training, step 2: the analyzer (acr_gen1_trainer.h).
 *
 * "Scripted pilots": AI pilots with known numbers stand in for players.
 * Their fights go through the recorder exactly as a player's would, the
 * analyzer fits a pilot from the summaries, and then the fitted pilot
 * fights again (new seeds) next to the original: it has to fight more like
 * the original than the balanced pilot does, and its standout habits have
 * to come back (a brawler fights close, a sniper far, a flyer jumps...).
 * Also: newer fights and the AC's own leg type count more, the parts with
 * data and BEST FIT. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_ai.h"
#include "acr_gen1_community.h"
#include "acr_gen1_fit.h"
#include "acr_gen1_pilot.h"
#include "acr_gen1_trainer.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;

static acr_gen1_weapon rifle(void) {
    acr_gen1_weapon w; memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN; strcpy(w.name, "RIFLE");
    w.attack = 218; w.ammo = 200; w.range = 6100;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200; w.lock_value = 60;
    w.interval = 5; w.hold = 13; w.speed = 700; w.shots = 1;
    return w;
}
static acr_gen1_weapon small_missile(void) {
    acr_gen1_weapon w; memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_MISSILE; strcpy(w.name, "MISSILE");
    w.attack = 830; w.ammo = 40; w.range = 8000;
    w.box_w = 200; w.box_h = 200; w.inner_w = 160; w.inner_h = 160;
    w.interval = 10; w.lock_value = 128; w.lock_ticks = (256 - 128) / 8; w.max_locks = 4;
    w.volley_a = 1; w.ignition = 1;
    w.flight = (acr_gen1_flight){ 50, 60, 80, 350, 110, 1024, 0 };
    return w;
}
static acr_gen1_weapon blade(void) {
    acr_gen1_weapon w; memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_BLADE; strcpy(w.name, "LS-2001");
    w.attack = 738; w.energy = 1; w.range = ACR_GEN1_BLADE_REACH; w.charge_drain = 2050;
    return w;
}
#define ARENA 6000
static int g_with_blade = 1, g_with_missile = 1;   /* the recorded side's weapons */
static void setup(acr_gen1_battle *b) {
    memset(b, 0, sizeof *b);
    b->step_ms = 1000 / 60; b->step_rate = 60; b->gen1_rate = 22;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &b->f[i];
        f->def = &def; f->intercept_shot = -1; f->swing_target = -1;
        acr_gen1_ac_spawn(&f->ac, &def, 0, i ? 2500 * 64 : -2500 * 64, i ? 2048 : 0);
        f->ap = f->ap_max = 8384; f->shell_factor = 27; f->energy_factor = 32;
        int n = 0;
        f->weapon[n] = rifle(); f->weapon[n].slot = ACR_GEN1_SLOT_HAND; f->weapon[n].part = 4; ++n;
        if (i || g_with_missile) { f->weapon[n] = small_missile(); f->weapon[n].slot = ACR_GEN1_SLOT_BACK_L; f->weapon[n].part = 20; ++n; }
        if (i || g_with_blade) { f->weapon[n] = blade(); f->weapon[n].slot = ACR_GEN1_SLOT_BLADE; f->weapon[n].part = 1; ++n; }
        f->weapons = n;
        for (int k = 0; k < n; ++k) f->ammo[k] = f->weapon[k].ammo;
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
static void set_def(void) {
    def.stats.energy_capacity = 28000; def.stats.rise_drain = 400;
    def.stats.refill_standing = 200; def.stats.refill_moving = 100; def.stats.red_zone = 8000;
    def.stats.thrust = 32; def.stats.thrust_80 = 25; def.stats.thrust_120 = 38;
    def.stats.turn_accel = 22; def.stats.turn_speed = 41; def.stats.friction = 43;
    acr_gen1_motion_from_stats(&def.stats, &def.motion);
    def.step_rate = 60; def.gen1_rate = 22;
    static const acr_gen1_root_key k_fwd[] = { { 2, 0, 0, -248 }, { 4, 0, 0, -548 } };
    static const acr_gen1_root_key k_back[] = { { 4, 0, 0, 400 } };
    static const acr_gen1_root_key k_left[] = { { 4, 400, 0, 0 } };
    static const acr_gen1_root_key k_right[] = { { 4, -400, 0, 0 } };
    static const acr_gen1_root_key k_jump[] = { { 7, 0, 0, 0 }, { 9, 0, -400, 0 } };
    static const acr_gen1_root_track t_fwd = { 4, 2, k_fwd, 0, 0 }, t_back = { 4, 1, k_back, 0, 0 },
        t_left = { 4, 1, k_left, 0, 0 }, t_right = { 4, 1, k_right, 0, 0 }, t_jump = { 9, 2, k_jump, 0, 0 };
    def.anim[ACR_GEN1_ANIM_WALK] = &t_fwd; def.anim[ACR_GEN1_ANIM_BACK] = &t_back;
    def.anim[ACR_GEN1_ANIM_STRAFE_L] = &t_left; def.anim[ACR_GEN1_ANIM_STRAFE_R] = &t_right;
    def.anim[ACR_GEN1_ANIM_JUMP] = &t_jump;
    def.landing_steps = 20;
}
/* one fight of `pilot` (fighter 0, recorded) against `foe`; returns the summary */
static void record_fight(const acr_gen1_ai_profile *me, const acr_gen1_ai_profile *foe, uint32_t seed, int seconds,
                         acr_gen1_rec_summary *out, int seq) {
    static acr_gen1_battle b; static acr_gen1_ai ai[2]; static acr_gen1_rec r;
    setup(&b);
    acr_gen1_ai_init(&ai[0], me, seed);
    acr_gen1_ai_init(&ai[1], foe, seed * 7 + 1);
    acr_gen1_rec_start(&r, &b, 0, ACR_GEN1_REC_ARENA, 35, seq);
    r.s.legs = ACR_GEN1_LEGS_TWO;
    for (int k = 0; k < 11; ++k) r.s.parts[k] = 1;
    r.s.parts[ACR_GEN1_SLOT_HAND] = 4; r.s.parts[ACR_GEN1_SLOT_BACK_L] = g_with_missile ? 20 : 255;
    r.s.parts[ACR_GEN1_SLOT_BACK_R] = 255; r.s.parts[ACR_GEN1_SLOT_ARMS] = 2;
    r.s.parts[ACR_GEN1_SLOT_BLADE] = g_with_blade ? 1 : 255;
    int res = 0;
    for (int i = 0; i < seconds * 60; ++i) {
        acr_gen1_input in[2]; acr_gen1_actions act[2];
        memset(in, 0, sizeof in); memset(act, 0, sizeof act);
        acr_gen1_ai_step(&ai[0], &b, 0, ARENA, &in[0], &act[0]);
        acr_gen1_ai_step(&ai[1], &b, 1, ARENA, &in[1], &act[1]);
        acr_gen1_rec_step(&r, &b, 0, ARENA, &in[0], &act[0], b.step_ms, 1);
        acr_gen1_battle_step(&b, in, act);
        walls(&b);
        res = acr_gen1_battle_result(&b, 0);
        if (res) break;
    }
    acr_gen1_rec_finish(&r, &b, 0, res ? res : 1, 0);
    *out = r.s;
}

static acr_gen1_rec_summary g_s[64];
static uint8_t g_fitted[11];

static void fit_parts(void) {
    for (int k = 0; k < 11; ++k) g_fitted[k] = 1;
    g_fitted[ACR_GEN1_SLOT_HAND] = 4;
    g_fitted[ACR_GEN1_SLOT_BACK_L] = g_with_missile ? 20 : 255;
    g_fitted[ACR_GEN1_SLOT_BACK_R] = 255;
    g_fitted[ACR_GEN1_SLOT_ARMS] = 2;
    g_fitted[ACR_GEN1_SLOT_BLADE] = g_with_blade ? 1 : 255;
}

/* n recorded fights of pilot p into g_s[first..], seq from seq0 */
static void record_n(const acr_gen1_pilot *p, int first, int n, uint32_t seed0, int seq0) {
    acr_gen1_ai_profile me, foe;
    acr_gen1_ai_preset(&me, ACR_GEN1_AI_BALANCED); me.brain = ACR_GEN1_BRAIN_UTILITY;
    acr_gen1_ai_preset(&foe, ACR_GEN1_AI_BALANCED); foe.brain = ACR_GEN1_BRAIN_UTILITY;
    me.pilot = *p;
    for (int k = 0; k < n; ++k) record_fight(&me, &foe, seed0 + (uint32_t)k * 13u, 60, &g_s[first + k], seq0 + k);
}
static void fights_of(const acr_gen1_pilot *p, int n, uint32_t seed0, acr_gen1_pilot_stats *st) {
    record_n(p, 0, n, seed0, 1);
    acr_gen1_trainer_stats(g_s, n, g_fitted, st);
}

static int iabs_(int v) { return v < 0 ? -v : v; }
/* how unlike two pilots' fights are (sum of scaled differences) */
static int unlike(const acr_gen1_pilot_stats *a, const acr_gen1_pilot_stats *b, int verbose) {
    int d[12]; int n = 0;
    d[n++] = iabs_(a->push_dist - b->push_dist) / 50;          /* 1000 units -> 20 */
    d[n++] = iabs_(a->air - b->air) / 10;                       /* 10% -> 10 */
    d[n++] = iabs_(a->boost - b->boost) / 10;
    d[n++] = iabs_((int)a->strafe_hold_ms - (int)b->strafe_hold_ms) / 200;
    d[n++] = iabs_(a->strafe_r - b->strafe_r) / 10;
    d[n++] = iabs_(a->threat_boosts_min - b->threat_boosts_min) / 10;
    d[n++] = iabs_((int)a->box_react_ms - (int)b->box_react_ms) / 20;
    d[n++] = a->boosts_min >= 50 && b->boosts_min >= 50 ? iabs_(a->start_e10 - b->start_e10) : 0;
    int ws = 0;
    for (int k = 0; k < a->weapons && k < b->weapons; ++k) {
        ws += iabs_(a->w[k].share - b->w[k].share) / 10;
        ws += iabs_(a->w[k].presses_min - b->w[k].presses_min) / 20;
    }
    d[n++] = ws;
    d[n++] = iabs_(a->dist - b->dist) / 50;
    int t = 0;
    for (int i = 0; i < n; ++i) t += d[i];
    if (verbose) { printf("   unlike:"); for (int i = 0; i < n; ++i) printf(" %d", d[i]); printf(" = %d\n", t); }
    return t;
}


static void set(acr_gen1_pilot *p, const char *list) {
    char buf[512];
    strncpy(buf, list, sizeof buf - 1);
    buf[sizeof buf - 1] = 0;
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = 0;
        for (int i = 0; i < ACR_GEN1_PILOT_FIELDS; ++i)
            if (!strcmp(acr_gen1_pilot_field_name(i), t)) *acr_gen1_pilot_field(p, i) = (int16_t)atoi(eq + 1);
    }
}

static acr_gen1_pilot g_bal;

/* The scripted pilots: each a player with a few standout habits. */
enum { P_BRAWLER, P_SNIPER, P_FLYER, P_SLOPPY, P_GUNNER, P_CAMPER, P_COUNT };
static const char *const k_pilot[P_COUNT] = {
    "brawler:dist=900,dist_blade=600,band=200,dodge=70,hop=10,strafe_ms=600,strafe_flip=90,react_ms=120,aim_err=30,blade=60",
    "sniper:dist=4500,dist_blade=4500,band=600,dodge=15,hop=0,chase_hop=0,strafe_ms=3000,strafe_flip=30,react_ms=350,aim_err=20,lock_wait=100",
    "flyer:hop=40,chase_hop=80,dodge_hop=90,dodge=60,reserve=10,dist=2800,dist_blade=2800,strafe_right=80",
    "sloppy:react_ms=500,aim_err=250,sight_ms=600,fire_gun=30,lock_wait=0,dodge=10,dist=2000,dist_blade=2000",
    "gunner:missile_bias=-30,dist=1800,dist_blade=1800,fire_gun=80",
    "camper:dist=3500,dist_blade=3500,band=1200,dodge=20,hop=2,reserve=60,strafe_ms=5000,strafe_flip=20",
};
static acr_gen1_pilot scripted(int i) {
    acr_gen1_pilot p = g_bal;
    set(&p, strchr(k_pilot[i], ':') + 1);
    return p;
}

static void round_trips(void) {
    int total_fit = 0, total_bal = 0;
    acr_gen1_pilot fitted[P_COUNT];
    static acr_gen1_pilot_stats st, st_fit, st_bal;
    for (int i = 0; i < P_COUNT; ++i) {
        const acr_gen1_pilot truth = scripted(i);
        fights_of(&truth, 12, 100, &st);
        acr_gen1_trainer_pilot(&st, g_fitted, &fitted[i]);
        EXPECT(fitted[i].present && acr_gen1_pilot_valid(&fitted[i]));
        fights_of(&truth, 12, 7000, &st);
        fights_of(&fitted[i], 12, 7000, &st_fit);
        fights_of(&g_bal, 12, 7000, &st_bal);
        const int uf = unlike(&st, &st_fit, 0), ub = unlike(&st, &st_bal, 0);
        printf("  %.*s: unlike the original %d (balanced pilot: %d)\n", (int)(strchr(k_pilot[i], ':') - k_pilot[i]), k_pilot[i], uf, ub);
        if (uf >= ub) { unlike(&st, &st_fit, 1); unlike(&st, &st_bal, 1); }
        EXPECT(uf < ub);   /* fights more like the player than the default does */
        total_fit += uf;
        total_bal += ub;
    }
    printf("  all: %d (balanced pilot: %d)\n", total_fit, total_bal);
    EXPECT(total_fit * 10 < total_bal * 6);
    /* the standout habits come back */
    const acr_gen1_pilot *f = fitted;
    EXPECT(f[P_BRAWLER].dist_blade < 1200 && f[P_BRAWLER].dodge > 40 && f[P_BRAWLER].blade > 40);
    EXPECT(f[P_SNIPER].dist > 3800 && f[P_SNIPER].dist_blade > 3800 && f[P_SNIPER].dodge < 20 && f[P_SNIPER].hop < 3);
    /* strafe_right comes back 60-68 of its 80 (60 since rules 44's missiles) */
    EXPECT(f[P_FLYER].hop > 20 && f[P_FLYER].strafe_right >= 60 && f[P_FLYER].dodge > 50);
    EXPECT(f[P_SLOPPY].aim_err > 150 && f[P_SLOPPY].fire_missile < 50);
    EXPECT(f[P_GUNNER].weapon[ACR_GEN1_PILOT_W_BACK_L].on && f[P_GUNNER].weapon[ACR_GEN1_PILOT_W_BACK_L].bias < 0);
    EXPECT(f[P_CAMPER].band > 500 && f[P_CAMPER].strafe_ms > 2500 && f[P_CAMPER].dist > 2800);
    /* their written profiles (step 4): what each one writes, it takes; and
     * the standout habits show (acr_gen1_profile.h) */
    for (int i = 0; i < P_COUNT; ++i) {
        acr_gen1_profile_pick pk[ACR_GEN1_PROFILE_SAMPLES];
        acr_gen1_profile_samples(&f[i], pk);
        for (int k = 0; k < ACR_GEN1_PROFILE_SAMPLES; ++k) {
            char t[160];
            acr_gen1_profile_text(pk[k].phrase, pk[k].n, t, sizeof t);
            if (!k) printf("  %.*s profile: %s\n", (int)(strchr(k_pilot[i], ':') - k_pilot[i]), k_pilot[i], t);
            EXPECT(acr_gen1_profile_check(&f[i], pk[k].phrase, pk[k].n));
        }
    }
    {
        const uint32_t br = acr_gen1_profile_traits(&f[P_BRAWLER]), sn = acr_gen1_profile_traits(&f[P_SNIPER]);
        EXPECT((br & (1u << 1)) && (br & (1u << 5)));   /* close range, the blade */
        EXPECT(sn & (1u << 3));                         /* long range */
    }
    /* per-weapon habits name the AC's own parts */
    EXPECT(f[P_BRAWLER].weapon[ACR_GEN1_PILOT_W_HAND].on && f[P_BRAWLER].weapon[ACR_GEN1_PILOT_W_HAND].part == 4);
    EXPECT(f[P_BRAWLER].weapon[ACR_GEN1_PILOT_W_BLADE].part == 1 && !f[P_BRAWLER].weapon[ACR_GEN1_PILOT_W_ARMS].on);
}

/* With guns only, the distance it fights for comes back to within ~400. */
static void distances(void) {
    g_with_blade = g_with_missile = 0;
    fit_parts();
    static const int16_t want[] = { 900, 1500, 2400, 3500 };
    static acr_gen1_pilot_stats st;
    for (int i = 0; i < 4; ++i) {
        acr_gen1_pilot p = g_bal;
        p.dist = p.dist_blade = want[i];
        fights_of(&p, 10, 100, &st);
        acr_gen1_pilot fit;
        acr_gen1_trainer_pilot(&st, g_fitted, &fit);
        printf("  distance %d: pushed for %d, fitted %d\n", want[i], st.push_dist, fit.dist);
        EXPECT(fit.dist > want[i] - 450 && fit.dist < want[i] + 450);
    }
    /* reactions and aim, guns only: slow and off target */
    acr_gen1_pilot sl = scripted(P_SLOPPY), fit;
    fights_of(&sl, 12, 100, &st);
    acr_gen1_trainer_pilot(&st, g_fitted, &fit);
    printf("  sloppy, guns only: react %d sight %d aim %d\n", fit.react_ms, fit.sight_ms, fit.aim_err);
    EXPECT(fit.react_ms >= 350 && fit.sight_ms >= 300 && fit.aim_err >= 200);
    g_with_blade = g_with_missile = 1;
    fit_parts();
}

/* Newer fights count more; the AC's own leg type counts more. */
static void weights(void) {
    static acr_gen1_pilot_stats st;
    const acr_gen1_pilot near_ = scripted(P_BRAWLER), far_ = scripted(P_SNIPER);
    acr_gen1_pilot fit;
    /* 10 sniper fights, then 10 newer brawler fights: a brawler */
    record_n(&far_, 0, 10, 300, 1);
    record_n(&near_, 10, 10, 900, 11);
    acr_gen1_trainer_stats(g_s, 20, g_fitted, &st);
    acr_gen1_trainer_pilot(&st, g_fitted, &fit);
    printf("  newer brawler over older sniper: dist %d\n", fit.dist_blade);
    EXPECT(st.fights == 20 && fit.dist_blade < 2200);
    /* the same fights the other way round (seq decides, not the order given) */
    for (int k = 0; k < 20; ++k) g_s[k].seq = k < 10 ? 100 + (uint32_t)k : (uint32_t)k;
    acr_gen1_trainer_stats(g_s, 20, g_fitted, &st);
    acr_gen1_trainer_pilot(&st, g_fitted, &fit);
    printf("  newer sniper over older brawler: dist %d\n", fit.dist_blade);
    EXPECT(fit.dist_blade > 3000);
    /* leg types: the sniper on four legs (legs part 9), the brawler on two:
     * a pilot for the four-legged AC leans to the sniper's fights */
    record_n(&far_, 0, 10, 300, 1);
    record_n(&near_, 10, 10, 900, 11);
    for (int k = 0; k < 10; ++k) { g_s[k].legs = ACR_GEN1_LEGS_FOUR; g_s[k].parts[ACR_GEN1_SLOT_LEGS] = 9; }
    uint8_t four[11];
    memcpy(four, g_fitted, sizeof four);
    four[ACR_GEN1_SLOT_LEGS] = 9;
    acr_gen1_trainer_stats(g_s, 20, four, &st);
    acr_gen1_trainer_pilot(&st, four, &fit);
    printf("  four legs: dist %d (leans to the sniper)\n", fit.dist_blade);
    EXPECT(st.legs == ACR_GEN1_LEGS_FOUR && st.same_legs == 10 && fit.dist_blade > 3000);
    acr_gen1_trainer_stats(g_s, 20, g_fitted, &st);   /* legs part 1: the brawler's two legs */
    acr_gen1_trainer_pilot(&st, g_fitted, &fit);
    EXPECT(st.legs == ACR_GEN1_LEGS_TWO && fit.dist_blade < 2200);
    /* the same fights give the same pilot, every time */
    acr_gen1_pilot again;
    acr_gen1_trainer_fit(g_s, 20, g_fitted, &again);
    EXPECT(!memcmp(&again, &fit, sizeof fit));
}

static void edges(void) {
    acr_gen1_pilot p;
    static acr_gen1_pilot_stats st;
    /* no fights: the balanced pilot, exactly */
    acr_gen1_trainer_fit(NULL, 0, NULL, &p);
    EXPECT(!memcmp(&p, &g_bal, sizeof p));
    acr_gen1_trainer_stats(g_s, 0, NULL, &st);
    EXPECT(st.fights == 0 && st.legs == 255);
    /* a summary of another format is skipped */
    static acr_gen1_rec_summary odd[2];
    memset(odd, 0, sizeof odd);
    odd[0].format = 2; odd[0].live_ms = 60000;
    acr_gen1_trainer_stats(odd, 2, NULL, &st);
    EXPECT(st.fights == 0);
    acr_gen1_trainer_fit(odd, 2, NULL, &p);
    EXPECT(!memcmp(&p, &g_bal, sizeof p));
    /* nonsense numbers still give a valid pilot */
    record_n(&g_bal, 0, 3, 50, 1);
    for (int k = 0; k < 3; ++k) {
        g_s[k].strafe_flips = 0; g_s[k].boosts = 9999999; g_s[k].reacts = 1; g_s[k].react_ms = 4000000000u;
        g_s[k].w[0].presses = 4000000000u;
    }
    acr_gen1_trainer_fit(g_s, 3, g_fitted, &p);
    EXPECT(p.present && acr_gen1_pilot_valid(&p));
}

/* Parts with data and BEST FIT. */
static void best_fit(void) {
    static acr_gen1_rec_summary s[6];
    memset(s, 0, sizeof s);
    for (int k = 0; k < 6; ++k) {
        s[k].format = ACR_GEN1_REC_FORMAT;
        s[k].seq = (uint32_t)k + 1;
        s[k].live_ms = 60000;
        for (int j = 0; j < 11; ++j) s[k].parts[j] = 2;
        s[k].parts[ACR_GEN1_SLOT_BACK_R] = 255;
    }
    /* AC "A" (hand 3) three times, then AC "B" (hand 5, back R 6) twice, then
     * once A with head 7: whole AC A wins; the head most used is still 2 */
    for (int k = 0; k < 3; ++k) { s[k].parts[ACR_GEN1_SLOT_HAND] = 3; s[k].options = 4; }
    for (int k = 3; k < 5; ++k) { s[k].parts[ACR_GEN1_SLOT_HAND] = 5; s[k].parts[ACR_GEN1_SLOT_BACK_R] = 6; }
    s[5].parts[ACR_GEN1_SLOT_HAND] = 3; s[5].parts[ACR_GEN1_SLOT_HEAD] = 7;
    static acr_gen1_train_parts use;
    acr_gen1_trainer_parts(s, 6, &use);
    EXPECT(use.fights[ACR_GEN1_SLOT_HAND][3] == 4 && use.fights[ACR_GEN1_SLOT_HAND][5] == 2);
    EXPECT(use.fights[ACR_GEN1_SLOT_BACK_R][6] == 2 && !use.fights[ACR_GEN1_SLOT_BACK_R][2]);
    EXPECT(use.ms[ACR_GEN1_SLOT_HAND][3] > use.ms[ACR_GEN1_SLOT_HAND][5]);
    EXPECT(acr_gen1_trainer_confidence(&use, ACR_GEN1_SLOT_HAND, 3) == 2);
    EXPECT(acr_gen1_trainer_confidence(&use, ACR_GEN1_SLOT_HAND, 5) == 1);
    EXPECT(acr_gen1_trainer_confidence(&use, ACR_GEN1_SLOT_HAND, 9) == 0);
    acr_gen1_saved_build look, b;
    memset(&look, 0, sizeof look);
    strcpy(look.ac_name, "MY AC");
    strcpy(look.pilot_name, "ME");
    look.id = 77;
    EXPECT(acr_gen1_trainer_best_fit(s, 6, NULL, &look, &b));
    EXPECT(b.fitted[ACR_GEN1_SLOT_HAND] == 3 && b.fitted[ACR_GEN1_SLOT_HEAD] == 2 && b.fitted[ACR_GEN1_SLOT_BACK_R] == ACR_GEN1_NO_PART);
    EXPECT(!strcmp(b.ac_name, "MY AC") && b.id == 77);
    /* a part this import doesn't have is never put in */
    static acr_gen1_catalog cat;
    memset(&cat, 0, sizeof cat);
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c)
        for (int i = 0; i < 10; ++i) { cat.part[c][i].present = 1; cat.part[c][i].slots = 4; }
    for (int i = 0; i < 10; ++i) {
        cat.part[ACR_GEN1_CAT_LEGS][i].stats.carry_limit = 1000;
        cat.part[ACR_GEN1_CAT_CORE][i].stats.carry_limit = 1000;
    }
    /* B fought more: hand 5 the most used hand */
    for (int k = 0; k < 3; ++k) { s[k].live_ms = 20000; }
    s[5].live_ms = 20000;
    acr_gen1_trainer_parts(s, 6, &use);
    EXPECT(use.ms[ACR_GEN1_SLOT_HAND][5] > use.ms[ACR_GEN1_SLOT_HAND][3]);
    EXPECT(acr_gen1_trainer_best_fit(s, 6, &cat, NULL, &b) && b.fitted[ACR_GEN1_SLOT_HAND] == 5 && b.fitted[ACR_GEN1_SLOT_BACK_R] == 6);
    cat.part[ACR_GEN1_CAT_HAND][5].stats.weight = 5000;   /* too heavy for the legs: B can't be fielded */
    EXPECT(acr_gen1_trainer_best_fit(s, 6, &cat, NULL, &b) && b.fitted[ACR_GEN1_SLOT_HAND] == 3);
    EXPECT(!acr_gen1_community_check(&b, &cat));
    EXPECT(!acr_gen1_trainer_best_fit(s, 0, &cat, NULL, &b));
}

int main(void) {
    set_def();
    acr_gen1_ai_profile bal;
    acr_gen1_ai_preset(&bal, ACR_GEN1_AI_BALANCED);
    acr_gen1_pilot_from_sliders(&g_bal, bal.slider, bal.skill);
    fit_parts();
    edges();
    best_fit();
    distances();
    weights();
    round_trips();
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("gen1 trainer: all passed\n");
    return 0;
}
