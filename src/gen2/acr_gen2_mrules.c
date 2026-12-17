/* [Gen2] Armored Core 2's first story missions' rules (acr_gen2_mrules.h).
 * Each is the map's own script (tools/gen2/mission_script.py <split> script MAP)
 * read by hand; the script's waits are AC2 frames (60 a second). */
#include "acr_gen2_mrules.h"

#include <string.h>

#define SEC(s) ((int32_t)((s) * ACR_GEN2_MR_TPS))
#define FRAMES(f) ((int32_t)((f) * ACR_GEN2_MR_TPS / 60))

/* AC2 units -> the import's frame (Gen 1 world units: 83.5 / 4 an AC2 unit, x
 * mirrored, y down: acr_missions_ac2.c). */
#define AC2_WORLD 20.875f

/* MT Suppression (map 118): the script's L2202 / L2203 put the ten MTs into
 * Block B, then Block C (opEC(unit, x, y, z), AC2 units). */
static const short mt_block_b[10][3] = {
    { -390, -50, 195 }, { -390, -30, 50 }, { -390, -10, 0 }, { -400, -40, 300 }, { -400, -10, 200 },
    { -410, -10, 250 }, { -450, 0, 0 },    { -440, -20, -100 }, { -380, -60, -50 }, { -390, -40, -100 },
};
static const short mt_block_c[10][3] = {
    { 0, -30, 200 },  { -50, 30, 200 }, { -50, -60, 350 }, { -75, -40, 400 }, { -50, -75, 520 },
    { 20, 10, 580 },  { -30, 5, 600 },  { -50, -50, 650 }, { -50, -50, 500 }, { -10, 0, 200 },
};

typedef struct rule {
    int map;
    const char *name;
} rule;

static const rule k_rules[] = {
    { 125, "RAVEN TEST" },
    { 118, "MT SUPPRESSION" },
    { 137, "ELIMINATE INFORMER" },
    { 108, "DEFEND THE BRIDGE" },
};

static const rule *find(int map) {
    for (size_t i = 0; i < sizeof k_rules / sizeof k_rules[0]; ++i)
        if (k_rules[i].map == map) return &k_rules[i];
    return NULL;
}

int acr_gen2_mrules_known(int map) { return find(map) != NULL; }

const char *acr_gen2_mrules_name(int map) {
    const rule *r = find(map);
    return r ? r->name : NULL;
}

static void say(acr_gen2_mrun *r, int line) {
    if (line < 0 || line >= 32 || (r->said >> line & 1u) || r->says >= ACR_GEN2_MR_SAY) return;
    r->said |= 1u << line;
    r->say[r->says++] = line;
}

int acr_gen2_mrun_next_line(acr_gen2_mrun *r) {
    if (!r->says) return -1;
    const int l = r->say[0];
    memmove(r->say, r->say + 1, sizeof r->say[0] * (size_t)(r->says - 1));
    --r->says;
    return l;
}

static void join_range(acr_gen2_mrun *r, int from, int to) {
    for (int k = from; k <= to && k < ACR_GEN2_MR_UNITS; ++k) r->joins[k] = 1;
}

void acr_gen2_mrun_start(acr_gen2_mrun *r, int map) {
    memset(r, 0, sizeof *r);
    r->map = map;
    if (!find(map)) return;
    r->on = 1;
    switch (map) {
    case 125:   /* Raven Test: the six MTs (2-7) fight; the leader (8) waits for them to fall */
        join_range(r, 2, 8);
        r->asleep[8] = 1;
        break;
    case 118:   /* MT Suppression: the ten MTs of Block A, then again in B and C */
        join_range(r, 0, 9);
        break;
    case 137:   /* Eliminate Informer: six MTs (0-5) guard the LCC employee's car (6) */
        join_range(r, 0, 6);
        break;
    case 108:   /* Defend the Bridge: ten MTs */
        join_range(r, 0, 9);
        break;
    }
}

static int all_down(const uint8_t *there, const uint8_t *down, int n, int from, int to) {
    for (int k = from; k <= to; ++k)
        if (k < n && there[k] && !down[k]) return 0;
    return 1;
}

static void next_phase(acr_gen2_mrun *r) { ++r->phase; r->phase_ticks = 0; }

void acr_gen2_mrun_step(acr_gen2_mrun *r, const uint8_t *there, const uint8_t *down, int n, int player_down) {
    if (!r->on || r->result) return;
    ++r->ticks;
    ++r->phase_ticks;
    if (n > ACR_GEN2_MR_UNITS) n = ACR_GEN2_MR_UNITS;
    if (player_down) { r->result = ACR_GEN2_MR_LOST; return; }
    const int32_t t = r->phase_ticks;
    switch (r->map) {
    case 125:   /* Raven Test (threads 4000, 11000, 20000, 30000, 10000) */
        if (r->phase == 0) {
            if (r->ticks == SEC(1)) say(r, 6);                       /* "Your mission is to destroy ..." */
            if (all_down(there, down, n, 2, 7)) next_phase(r);
        } else if (r->phase == 1) {
            if (t == SEC(1)) say(r, 9);                              /* "The leader is headed your way" */
            if (t >= SEC(3)) { r->wake[8] = 1; next_phase(r); }      /* 20600: the leader comes */
        } else if (r->phase == 2) {
            if (all_down(there, down, n, 8, 8)) {
                say(r, 10);
                say(r, 11);                                          /* "From now on, you are a Raven." */
                r->result = ACR_GEN2_MR_WON;
            }
        }
        /* 10000: 12,000 frames of combat without the test done */
        if (!r->result && r->ticks == FRAMES(12000)) say(r, 8);
        break;
    case 118: {   /* MT Suppression (2000, L87D0: 10 down opens Block B, 20 Block C, 30 wins) */
        if (r->ticks == FRAMES(300)) say(r, 0);
        if (r->ticks == FRAMES(750)) say(r, 1);
        for (int k = 0; k < 10 && k < n; ++k)
            if (there[k] && down[k] && !r->counted[k]) { r->counted[k] = 1; ++r->kills; }
        if (r->phase < 2 && r->kills >= 10 * (r->phase + 1)) {
            say(r, r->phase == 0 ? 2 : 3);                           /* "The gate lock to Block B / C ..." */
            const short (*at)[3] = r->phase == 0 ? mt_block_b : mt_block_c;
            for (int k = 0; k < 10; ++k) {
                r->respawn[k] = 1;
                r->counted[k] = 0;
                r->respawn_at[k][0] = (int32_t)(-at[k][0] * AC2_WORLD);
                r->respawn_at[k][1] = (int32_t)(at[k][1] * AC2_WORLD);
                r->respawn_at[k][2] = (int32_t)(at[k][2] * AC2_WORLD);
            }
            next_phase(r);
        } else if (r->phase == 2 && r->kills >= 30)
            r->result = ACR_GEN2_MR_WON;
        break;
    }
    case 137:   /* Eliminate Informer: the MTs' and the employee's lines, then his car down wins */
        if (r->ticks == SEC(1)) say(r, 0);
        if (r->ticks == SEC(4)) say(r, 1);
        if (r->ticks == SEC(7)) say(r, 2);
        if (all_down(there, down, n, 6, 6)) { say(r, 3); r->result = ACR_GEN2_MR_WON; }
        break;
    case 108:   /* Defend the Bridge (3400: lines 0, 1; L24F8: all ten MTs down wins) */
        if (r->ticks == SEC(1)) say(r, 0);
        if (r->ticks == SEC(1) + FRAMES(300)) say(r, 1);
        if (all_down(there, down, n, 0, 9)) r->result = ACR_GEN2_MR_WON;
        break;
    }
}
