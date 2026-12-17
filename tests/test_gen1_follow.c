/* AI wingmen in co-op seats keep up with their players
 * (acr_gen1_match_follow, docs/WINGMEN.md "Co-op seats"). */
#include <stdio.h>
#include <string.h>

#include "acr_gen1_match.h"

static int failures;
#define EXPECT(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static acr_gen1_battle b;
static acr_gen1_ac_def def;

static void place(int k, int team, int32_t x, int32_t z, uint16_t yaw) {
    b.f[k].def = &def;
    b.f[k].ap = b.f[k].ap_max = 5000;
    b.f[k].team = (uint8_t)team;
    b.f[k].ac.x = x * 64; b.f[k].ac.z = z * 64; b.f[k].ac.yaw = yaw;
    b.f[k].ac.energy = 8000;
}

static acr_gen1_input follow(int w, uint16_t players) {
    acr_gen1_input in;
    memset(&in, 0, sizeof in);
    in.move = 9;   /* "left alone" marker */
    acr_gen1_match_follow(&b, w, players, &in);
    return in;
}

int main(void) {
    def.stats.energy_capacity = 10000;
    memset(&b, 0, sizeof b);
    b.count = 3;
    place(0, 0, 0, 0, 0);          /* the player */
    place(1, 0, 0, -6000, 0);      /* the wingman, 6,000 behind, facing +z (toward the player) */
    place(2, 1, 0, 40000, 0);      /* an enemy far away */
    acr_gen1_input in = follow(1, 1u);
    EXPECT(in.move == 1 && in.turn == 0 && in.boost == 1);   /* straight at them, boosting past 4,000 */
    b.f[1].ac.z = -3000 * 64;
    in = follow(1, 1u);
    EXPECT(in.move == 1 && in.boost == 0);                    /* walking under 4,000 */
    b.f[1].ac.z = -1000 * 64;
    in = follow(1, 1u);
    EXPECT(in.move == 9);                                     /* close enough: the pilot's own controls */
    /* facing away: turns, doesn't walk off */
    b.f[1].ac.z = -6000 * 64; b.f[1].ac.yaw = 2048;
    in = follow(1, 1u);
    EXPECT(in.turn != 0 && in.move == 0);
    /* the player to its right (+x) while it faces +z: a positive turn */
    b.f[1].ac.x = -6000 * 64; b.f[1].ac.z = 0; b.f[1].ac.yaw = 0;
    in = follow(1, 1u);
    EXPECT(in.turn == 1);
    /* an enemy within 7,000: it fights instead */
    b.f[2].ac.x = -6000 * 64; b.f[2].ac.z = 3000 * 64;
    in = follow(1, 1u);
    EXPECT(in.move == 9);
    b.f[2].ac.z = 40000 * 64;
    /* no live player: nothing */
    b.f[0].ap = 0;
    in = follow(1, 1u);
    EXPECT(in.move == 9);
    b.f[0].ap = 5000;
    /* the nearest player of several */
    b.count = 4;
    place(3, 0, -6000, 2500, 0);   /* a second player just ahead of it */
    in = follow(1, 1u | 8u);
    EXPECT(in.move == 1 || in.move == 9);
    b.f[3].ac.z = 1000 * 64;
    in = follow(1, 1u | 8u);
    EXPECT(in.move == 9);                                     /* within 1,800 of player 2 */
    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("wingman follow: all passed\n");
    return 0;
}
