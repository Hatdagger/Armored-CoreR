/* Fight replays (src/platform/sdl3/fight_replay.c): what is recorded plays
 * back step for step, after the game's own changes between steps too, from
 * the start, after a seek back and across bases. */
#include "fight_replay.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

/* A stand-in step: deterministic from the battle and the controls. */
static void fake_step(acr_gen1_battle *b, const acr_gen1_input in[], const acr_gen1_actions act[]) {
    b->rng = b->rng * 1103515245u + 12345u;
    for (int k = 0; k < 4; ++k) {
        b->f[k].ac.x += in[k].move * 37 + (int32_t)(b->rng >> 28);
        b->f[k].ac.z += in[k].strafe * 11 + act[k].fire;
        b->f[k].ac.y -= in[k].boost ? 5 : -3;
        if (act[k].fire) b->shot[b->shot_serial % ACR_GEN1_MAX_SHOTS].owner = (uint8_t)k, ++b->shot_serial;
    }
    ++b->tick_count;
}

static uint32_t hash(const acr_gen1_battle *b) {
    const uint8_t *p = (const uint8_t *)b;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof *b; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

#define STEPS 2000

/* "This PC's" pointers for a file's battle. */
static void link_here(acr_gen1_battle *b) {
    for (int k = 0; k < ACR_GEN1_MAX_FIGHTERS; ++k) b->f[k].def = (const acr_gen1_ac_def *)(uintptr_t)(0x5000 + 64 * k);
    b->stage = (const acr_gen1_stage *)(uintptr_t)0x6000;
    /* a mission's pointers: this PC's where the file says one was set */
    b->mission.spec = b->mission.spec ? (const acr_gen1_mspec *)(uintptr_t)0x8000 : NULL;
    for (int u = 0; u < ACR_GEN1_MAX_UNITS; ++u)
        b->unit[u].motion = b->unit[u].motion ? (const acr_gen1_root_track *const *)(uintptr_t)(0xA000 + 64 * u) : NULL;
}

int main(void) {
    acr_gen1_input in[ACR_GEN1_MAX_FIGHTERS];
    acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS];
    /* the codec */
    {
        uint8_t a[300], b[300], out[1024], back[300];
        for (int i = 0; i < 300; ++i) { a[i] = (uint8_t)(i * 7); b[i] = (uint8_t)(i % 50 == 0 ? i : i * 7); }
        size_t n = fr_rle_xor(a, b, sizeof a, out);
        CHECK(n < 60);
        memcpy(back, b, sizeof back);
        CHECK(fr_rle_apply(out, n, back, sizeof back) == n);
        CHECK(memcmp(back, a, sizeof a) == 0);
        n = fr_rle_xor(a, NULL, sizeof a, out);
        memset(back, 0, sizeof back);
        CHECK(fr_rle_apply(out, n, back, sizeof back) == n && memcmp(back, a, sizeof a) == 0);
        CHECK(fr_rle_apply(out, n / 2, back, sizeof back) == 0);   /* cut short: refused */
    }

    fr_set_step(fake_step);
    static acr_gen1_battle live;
    static uint32_t post[STEPS + 1];
    memset(&live, 0, sizeof live);
    live.count = 4;
    fr_reset();
    post[0] = hash(&live);
    for (int s = 0; s < STEPS; ++s) {
        acr_gen1_input in[ACR_GEN1_MAX_FIGHTERS];
        acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS];
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        for (int k = 0; k < 4; ++k) {
            in[k].move = (int8_t)((s / (13 + k)) % 3 - 1);
            in[k].strafe = (int8_t)((s / (7 + k)) % 3 - 1);
            in[k].boost = (uint8_t)((s / 40) & 1);
            act[k].fire = (uint8_t)(s % (9 + k) == 0);
        }
        /* the game's own changes between steps: an intro holding an AC, a refill */
        if (s < 120) live.f[0].ac.y = -40000 * 64;
        if (s % 333 == 5) live.f[2].ac.energy = 9999;
        fr_before_step(&live, in, act);
        fake_step(&live, in, act);
        fr_after_step(&live);
        post[s + 1] = hash(&live);
    }
    CHECK(fr_steps() == STEPS);
    CHECK(fr_first() == 0);
    printf("recorded %d steps in %zu bytes\n", fr_steps(), fr_bytes());
    CHECK(fr_bytes() < 400 * 1024);

    CHECK(fr_play_open());
    CHECK(fr_play_pos() == 0);
    int ok = 1;
    for (int s = 0; s < STEPS; ++s) {
        if (fr_play_advance(1) != 1) { ok = 0; break; }
        if (hash(fr_play_battle()) != post[s + 1]) { printf("step %d differs\n", s + 1); ok = 0; break; }
    }
    CHECK(ok);
    CHECK(fr_play_advance(5) == 0);   /* the end */
    CHECK(fr_play_mismatches() == 0);
    /* back, across a base, and forward again */
    CHECK(fr_play_seek(250) && fr_play_pos() == 250 && hash(fr_play_battle()) == post[250]);
    CHECK(fr_play_seek(1300) && fr_play_pos() == 1300 && hash(fr_play_battle()) == post[1300]);
    CHECK(fr_play_seek(601) && hash(fr_play_battle()) == post[601]);
    CHECK(fr_play_seek(600) && hash(fr_play_battle()) == post[600]);
    CHECK(fr_play_seek(-5) && fr_play_pos() == 0);
    CHECK(fr_play_seek(STEPS + 50) && fr_play_pos() == STEPS && hash(fr_play_battle()) == post[STEPS]);
    /* the AC a step before, for drawing between steps */
    fr_play_seek(10);
    fr_play_advance(1);
    CHECK(fr_play_prev(0) != NULL);
    /* while watching, nothing is recorded */
    {
        acr_gen1_input in[ACR_GEN1_MAX_FIGHTERS];
        acr_gen1_actions act[ACR_GEN1_MAX_FIGHTERS];
        memset(in, 0, sizeof in);
        memset(act, 0, sizeof act);
        fr_before_step(&live, in, act);
        fr_after_step(&live);
        CHECK(fr_steps() == STEPS);
    }
    fr_play_close();
    CHECK(!fr_playing());

    /* a file (replay_file.h): exported without pointers, bases against a
     * template; read back on "another PC" with its own pointers */
    {
        static acr_gen1_battle tmpl, mine;
        static uint32_t spost[1501];
        memset(&tmpl, 0, sizeof tmpl);
        for (int k = 0; k < 4; ++k) { tmpl.f[k].ap = tmpl.f[k].ap_max = 8000 + k; tmpl.f[k].weapon[0].range = 30000; }
        fr_reset();
        memcpy(&live, &tmpl, sizeof live);
        live.count = 4;
        for (int k = 0; k < 4; ++k) live.f[k].def = (const acr_gen1_ac_def *)(uintptr_t)(0x1000 + 64 * k);
        live.stage = (const acr_gen1_stage *)(uintptr_t)0x9000;
        live.moving = (acr_gen1_stage *)(uintptr_t)0x9000;
        /* mission units (a mission's replay): one with its animations, one without until step 900 */
        live.units = 6;
        live.unit[2].motion = (const acr_gen1_root_track *const *)(uintptr_t)0x2222;
        live.unit[2].ap = 900;
        live.mission.spec = (const acr_gen1_mspec *)(uintptr_t)0x3333;
        memcpy(&mine, &live, sizeof mine);
        fr_sanitize(&mine);
        spost[0] = hash(&mine);
        for (int s = 0; s < 1500; ++s) {
            memset(in, 0, sizeof in);
            memset(act, 0, sizeof act);
            in[0].move = (int8_t)((s / 17) % 3 - 1);
            act[1].fire = (uint8_t)(s % 11 == 0);
            if (s == 700) { live.f[3].def = (const acr_gen1_ac_def *)(uintptr_t)0x7777; live.f[2].ap -= 500; }   /* a change between steps, a pointer too */
            if (s == 900) { live.unit[5].motion = (const acr_gen1_root_track *const *)(uintptr_t)0x4444; live.unit[5].ap = 70; }
            fr_before_step(&live, in, act);
            fake_step(&live, in, act);
            fr_after_step(&live);
            memcpy(&mine, &live, sizeof mine);
            fr_sanitize(&mine);
            spost[s + 1] = hash(&mine);
        }
        uint8_t *stream = NULL, *plain = NULL;
        const size_t n = fr_export(&tmpl, &stream);
        static acr_gen1_battle zero;
        memset(&zero, 0, sizeof zero);
        const size_t n0 = fr_export(&zero, &plain);
        CHECK(n > 0 && n0 > 0);
        printf("file stream %zu bytes (%zu against an empty template)\n", n, n0);
        CHECK(n < n0);   /* the template's figures aren't in it */
        free(plain);
        CHECK(fr_import(stream, n, &tmpl, link_here));
        CHECK(fr_from_file());
        CHECK(fr_steps() == 1500 && fr_first() == 0);
        CHECK(fr_play_open());
        int same = 1;
        for (int s = 0; s < 1500 && same; ++s) {
            if (fr_play_advance(1) != 1) { same = 0; break; }
            const acr_gen1_battle *b = fr_play_battle();
            if (b->f[0].def != (const acr_gen1_ac_def *)(uintptr_t)0x5000 || b->stage != (const acr_gen1_stage *)(uintptr_t)0x6000) {
                printf("step %d: pointers not this PC's\n", s + 1); same = 0; break;
            }
            if (b->unit[2].motion != (const acr_gen1_root_track *const *)(uintptr_t)(0xA000 + 64 * 2) ||
                b->mission.spec != (const acr_gen1_mspec *)(uintptr_t)0x8000 || b->unit[3].motion ||
                (b->unit[5].motion != NULL) != (s >= 900) ||
                (s >= 900 && b->unit[5].motion != (const acr_gen1_root_track *const *)(uintptr_t)(0xA000 + 64 * 5))) {
                printf("step %d: a mission pointer isn't this PC's\n", s + 1); same = 0; break;
            }
            memcpy(&mine, b, sizeof mine);
            fr_sanitize(&mine);
            if (hash(&mine) != spost[s + 1]) { printf("file step %d differs\n", s + 1); same = 0; }
        }
        CHECK(same);
        CHECK(fr_play_mismatches() == 0);
        CHECK(fr_play_seek(650) && fr_play_seek(1200));
        CHECK(fr_play_mismatches() == 0);
        /* nothing is recorded over a file's replay */
        fr_play_close();
        fr_before_step(&live, in, act);
        fr_after_step(&live);
        CHECK(fr_steps() == 1500);
        /* a damaged stream is refused */
        CHECK(!fr_import(stream, n / 3, &tmpl, link_here) || !fr_play_open() || fr_play_advance(100000) < 1500);
        free(stream);
        fr_reset();
        CHECK(!fr_from_file());
    }

    /* a long fight keeps the last FR_MAX_CHUNKS bases */
    fr_reset();
    memset(&live, 0, sizeof live);
    const int long_steps = (FR_MAX_CHUNKS + 3) * FR_CHUNK_STEPS + 17;
    memset(in, 0, sizeof in);
    memset(act, 0, sizeof act);
    uint32_t want = 0;
    const int at = long_steps - 700;
    for (int s = 0; s < long_steps; ++s) {
        in[1].move = (int8_t)(s % 5 == 0);
        fr_before_step(&live, in, act);
        fake_step(&live, in, act);
        fr_after_step(&live);
        if (s + 1 == at) want = hash(&live);
    }
    CHECK(fr_first() == 4 * FR_CHUNK_STEPS);   /* (51 full chunks and a part: the oldest 4 dropped) */
    CHECK(fr_play_open() && fr_play_pos() == 4 * FR_CHUNK_STEPS);
    CHECK(fr_play_seek(at) && hash(fr_play_battle()) == want);
    CHECK(fr_play_mismatches() == 0);
    fr_reset();
    CHECK(!fr_playing() && !fr_play_open());

    if (fails) { printf("%d failed\n", fails); return 1; }
    printf("fight replay: all passed\n");
    return 0;
}
