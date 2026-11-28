/* Runs Armored-CoreR's Gen 1 sim on a pad script with an
 * imported animation set (motion/model-NN.toml) and prints a trace in the
 * emulator script's columns.
 * usage: acr_gen1_trace <model.toml> <script>
 *        acr_gen1_trace --check <model.toml> <golden.txt>   (tests/data/gen1_moves) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "acr_gen1_sim.h"

static acr_gen1_root_key g_keys[64][64];
static acr_gen1_root_track g_track[64];

static int load(const char *path, acr_gen1_ac_def *d) {
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    char line[4096];
    int idx = -1;
    while (fgets(line, sizeof line, f)) {
        if (!strncmp(line, "index", 5)) idx = atoi(strchr(line, '=') + 1);
        else if (!strncmp(line, "length", 6) && idx >= 0 && idx < 64) g_track[idx].length = (uint16_t)atoi(strchr(line, '=') + 1);
        else if (!strncmp(line, "header", 6) && idx >= 0 && idx < 64) {
            int a = 0, b = 0;
            sscanf(strchr(line, '['), "[%d, %d]", &a, &b);
            g_track[idx].limit_xz = (uint16_t)a;
            g_track[idx].limit_y = (uint16_t)b;
        }
        else if (!strncmp(line, "keys", 4) && idx >= 0 && idx < 64) {
            int n = 0;
            const char *p = strchr(line, '[') + 1;
            while ((p = strchr(p, '[')) && n < 64) {
                int fr, x, y, z;
                if (sscanf(p, "[%d, %d, %d, %d]", &fr, &x, &y, &z) != 4) break;
                g_keys[idx][n++] = (acr_gen1_root_key){ (uint16_t)fr, (int16_t)x, (int16_t)y, (int16_t)z };
                ++p;
            }
            g_track[idx].count = (uint16_t)n;
            g_track[idx].keys = g_keys[idx];
            if (g_track[idx].length || idx == 0) d->anim[idx] = &g_track[idx];
        }
    }
    fclose(f);
    return 1;
}

static void make_def(acr_gen1_ac_def *d) {
    memset(d, 0, sizeof *d);
    d->stats.energy_capacity = 28000;
    d->stats.rise_drain = 0;   /* the emulator runs no energy routine: never run dry */
    d->stats.refill_standing = 210;
    d->stats.refill_moving = 127;
    d->stats.red_zone = 7800;
    d->stats.thrust = 32; d->stats.thrust_80 = 25; d->stats.thrust_120 = 38;
    d->stats.turn_accel = 22; d->stats.turn_speed = 41; d->stats.friction = 43;
    acr_gen1_motion_from_stats(&d->stats, &d->motion);
}

static acr_gen1_input pad_of(const char *keys) {
    acr_gen1_input in;
    memset(&in, 0, sizeof in);
    for (const char *k = keys; *k && *k != ',' && *k != ' '; ++k) {
        if (*k == 'U') in.move = 1;
        if (*k == 'D') in.move = -1;
        if (*k == 'L') in.turn = -1;
        if (*k == 'R') in.turn = 1;
        if (*k == 'l') in.strafe = -1;
        if (*k == 'r') in.strafe = 1;
        if (*k == 'X') in.boost = 1;
    }
    return in;
}

/* --check: every script of a golden file (tools/gen1/move_golden.py: what
 * the emulated game does with the same animation set) against the sim. */
static int check(const acr_gen1_ac_def *d, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "no %s\n", path); return 1; }
    static char line[8192];
    int scripts = 0, ticks = 0, bad = 0;
    acr_gen1_ac ac;
    const char *part = NULL;
    int active = 0;
    static char script[8192];
    int left = 0, tick = 0, failed = 0;
    acr_gen1_input in;
    memset(&in, 0, sizeof in);
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        if (!strncmp(line, "script ", 7)) {
            strcpy(script, line + 7);
            acr_gen1_ac_spawn(&ac, d, 0, 0, 0);
            part = script; left = 0; tick = 0; failed = 0; active = 1;
            ++scripts;
            continue;
        }
        int dx, dy, dz, yaw;
        if (!active || sscanf(line, "%d %d %d %d", &dx, &dy, &dz, &yaw) != 4) continue;
        while (!left && part && *part >= '0' && *part <= '9') {
            left = atoi(part);
            const char *keys = strchr(part, ':');
            in = pad_of(keys ? keys + 1 : "");
            part = strchr(part, ',');
            if (part) ++part;
        }
        if (!left) continue;
        --left;
        const int32_t px = ac.x, py = ac.y, pz = ac.z;
        acr_gen1_ac_step(&ac, d, in);
        ++ticks;
        const int ox = (ac.x - px) / 64, oy = (ac.y - py) / 64, oz = (ac.z - pz) / 64, oyaw = (4096 - ac.yaw) & 4095;
        if (!failed && (ox != dx || oy != dy || oz != dz || oyaw != yaw)) {
            failed = 1;
            ++bad;
            printf("FAIL script %d tick %d: game moved %d %d %d facing %d, the sim %d %d %d facing %d\n  %s",
                   scripts, tick, dx, dy, dz, yaw, ox, oy, oz, oyaw, script);
        }
        ++tick;
    }
    fclose(f);
    printf("%d scripts, %d ticks: %d differ from the game\n", scripts, ticks, bad);
    return bad || !ticks;
}

int main(int argc, char **argv) {
    acr_gen1_ac_def d;
    make_def(&d);
    if (argc == 4 && !strcmp(argv[1], "--check")) {
        if (!load(argv[2], &d)) { fprintf(stderr, "no %s\n", argv[2]); return 1; }
        d.anim[0] = NULL;
        return check(&d, argv[3]);
    }
    if (argc < 3) { fprintf(stderr, "usage: %s <model.toml> <script>\n       %s --check <model.toml> <golden.txt>\n", argv[0], argv[0]); return 2; }
    if (!load(argv[1], &d)) { fprintf(stderr, "no %s\n", argv[1]); return 1; }
    d.anim[0] = NULL;
    acr_gen1_ac ac;
    acr_gen1_ac_spawn(&ac, &d, 0, 0, 0);
    int tick = 0;
    int32_t px = 0, py = 0, pz = 0;
    char *script = argv[2];
    for (char *part = strtok(script, ","); part; part = strtok(NULL, ",")) {
        int n = atoi(part);
        const char *keys = strchr(part, ':');
        const acr_gen1_input in = pad_of(keys ? keys + 1 : "");
        for (int i = 0; i < n; ++i, ++tick) {
            acr_gen1_ac_step(&ac, &d, in);
            printf("%4d %-5s st=%d gb=%d want=%d cnt=%3d left=%d anim=%2d | %6d %6d %6d %4d | %6d %6d %6d | %3d %3d %3d | e=%d\n",
                   tick, keys && keys[1] ? keys + 1 : "-", ac.state, ac.gb, ac.gb_want, ac.gb_count, ac.gb_left, ac.anim,
                   ac.x / 64, ac.y / 64, ac.z / 64, (4096 - ac.yaw) & 4095, ac.vx, ac.vy, ac.vz,
                   (ac.x - px) / 64, (ac.y - py) / 64, (ac.z - pz) / 64, ac.energy);
            px = ac.x; py = ac.y; pz = ac.z;
        }
    }
    return 0;
}
