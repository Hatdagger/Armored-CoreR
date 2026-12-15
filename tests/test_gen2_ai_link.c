/* [Gen2] AC2's own arena AI flying a Gen 2 body in the real Gen 1 battle
 * (acr_gen2_ai_link.h), on a made-up pilot: it closes in, turns to the
 * target, and its gun hits. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "acr_gen2_ai_link.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_ac_def def;
static uint8_t pilot[ACR_GEN2_AI_PILOT_BYTES];

static void make_pilot(void)   /* as test_gen2_ai.c: ROUND REAR and BOOST CHARGE on an arm weapon */
{
    memset(pilot, 0, sizeof pilot);
    pilot[0x00] = 2;  pilot[0x04] = 60; pilot[0x05] = 20; pilot[0x07] = 20;
    pilot[0x40] = 6;  pilot[0x44] = 20; pilot[0x45] = 60; pilot[0x47] = 20;
    uint8_t *t = pilot + 0x800;
    t[0x00] = 0; t[0x01] = 100; t[0x02] = 10; t[0x03] = 100; t[0x04] = 60; t[0x06] = 200;
    t[0x20] = 1; t[0x21] = 80;  t[0x22] = 10; t[0x23] = 100; t[0x24] = 60; t[0x26] = 200;
    uint8_t *h = t + 0x400;
    h[0x01] = 100; h[0x02] = 10; h[0x03] = 100; h[0x08] = 100; h[0x0E] = 100; h[0x0C] = 30; h[0x0D] = 30;
    h[0x12] = 0xFF; h[0x13] = 0xFF;
    pilot[0x1C02] = 45; pilot[0x1C04] = 50; pilot[0x1C05] = 50;
    pilot[0x1C0C] = 50; pilot[0x1C0D] = 50; pilot[0x1C0F] = 50;
}

static acr_gen1_weapon rifle(void)
{
    acr_gen1_weapon w;
    memset(&w, 0, sizeof w);
    w.kind = ACR_GEN1_GUN;
    strcpy(w.name, "RIFLE");
    w.attack = 218; w.ammo = 300; w.range = 6100;
    w.lock_ms = 1; w.box_w = 240; w.box_h = 240; w.inner_w = 200; w.inner_h = 200; w.lock_value = 60;
    w.interval = 5; w.hold = 13; w.speed = 700; w.shots = 1;
    return w;
}

int main(void)
{
    static acr_gen1_battle b;
    static acr_gen2_link l;
    static acr_gen2_ai_pilot p;
    make_pilot();
    memset(&b, 0, sizeof b);
    const int rate = 22;
    b.step_ms = 1000 / rate;
    b.step_rate = rate;
    b.gen1_rate = 22;
    for (int i = 0; i < 2; ++i) {
        acr_gen1_fighter *f = &b.f[i];
        f->def = &def;
        f->intercept_shot = -1;
        f->swing_target = -1;
        acr_gen1_ac_spawn(&f->ac, &def, i ? 1500 * 64 : 0, i ? 9000 * 64 : 0, 0);   /* 1 is off to one side, far */
        f->ap = f->ap_max = 8384;
        f->shell_factor = 27;
        f->energy_factor = 32;
        f->weapon[0] = rifle();
        f->weapons = 1;
        f->ammo[0] = f->weapon[0].ammo;
    }
    acr_gen2_link_init(&l, &acr_gen2_tuning_ac2, &acr_gen2_test_build, &acr_gen2_test_gait);
    EXPECT(acr_gen2_ai_pilot_load(&p, pilot, sizeof pilot, 11));
    EXPECT(!acr_gen2_ai_pilot_load(&(acr_gen2_ai_pilot){ 0 }, pilot, 100, 11));
    const float d0 = hypotf((float)b.f[1].ac.x, (float)b.f[1].ac.z) / 64.0f;
    int fired = 0, turned = 0;
    float dmin = d0;
    for (int s = 0; s < 60 * rate; ++s) {
        acr_gen1_input in[2];
        acr_gen1_actions act[2];
        int ob = 0;
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        acr_gen2_ai_pilot_step(&p, &b, 1, &l, rate, &in[1], &act[1], &ob);
        acr_gen2_input g2 = acr_gen2_link_input(&in[1], ob);
        fired += act[1].fire;
        turned += in[1].turn != 0;
        in[1].move = in[1].turn = in[1].strafe = 0;
        in[1].boost = in[1].boost_tapped = 0;
        acr_gen1_battle_step(&b, in, act);
        acr_gen2_link_step(&l, &b.f[1].ac, &g2, rate, NULL, 20000);
        const float d = hypotf((float)(b.f[1].ac.x - b.f[0].ac.x), (float)(b.f[1].ac.z - b.f[0].ac.z)) / 64.0f;
        if (d < dmin) dmin = d;
        if (b.f[0].ap <= 0) break;
    }
    printf("start %.0f, nearest %.0f world units; fired on %d steps, turned on %d; target AP %d of %d\n", (double)d0,
           (double)dmin, fired, turned, (int)b.f[0].ap, (int)b.f[0].ap_max);
    EXPECT(turned > 0);
    EXPECT(dmin < d0 * 0.8f);
    EXPECT(fired > 0);
    EXPECT(b.f[0].ap < b.f[0].ap_max);
    if (failures) { printf("%d failures\n", failures); return 1; }
    printf("gen2 ai link: ok\n");
    return 0;
}
