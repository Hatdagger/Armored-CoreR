#include "acr_aim.h"

#include <math.h>
#include <string.h>

enum { FRESH = -2 };   /* no frame drawn yet: the first aim is set at once (0x80059868) */

void acr_aim_reset(acr_aim_state *st) {
    memset(st, 0, sizeof *st);
    st->table = FRESH;
    st->layer = -1;
}

int acr_aim_clamp(int rest, int min, int max, int add) {
    const int v = add + rest;
    int below = (v - min) & 0xFFF;
    const int range = (max - min) & 0xFFF;
    if (range >= below) return below + min - rest;             /* inside */
    if (below > 0x800) below = 0x1000 - below;                  /* distances to each end */
    int above = (v - max) & 0xFFF;
    if (above > 0x800) above = 0x1000 - above;
    return below < above ? min - rest : max - rest;
}

void acr_aim_targets(const acr_aim_table *t, const int16_t aim[3], const int16_t parent[3],
                     int16_t out[ACR_AIM_MAX_JOINTS][3]) {
    int delta[3];
    for (int a = 0; a < 3; ++a)
        delta[a] = acr_aim_clamp(t->rest[a], t->min[a] + parent[a], t->max[a] + parent[a], aim[a]);
    for (int k = 0; k < t->count; ++k)
        for (int a = 0; a < 3; ++a) {
            const int w = delta[a] < 0 ? t->joint[k].neg[a] : t->joint[k].pos[a];
            out[k][a] = (int16_t)(t->joint[k].rest[a] + ((delta[a] * w) >> 12));
        }
}

static float wrap(float d) {
    d = fmodf(d + 2048.0f, 4096.0f);
    if (d < 0.0f) d += 4096.0f;
    return d - 2048.0f;
}

/* The pose as drawn now: animation, with the eased joints in place. */
static void drawn(const acr_aim_state *st, const acr_skeleton *skel, const acr_pose *anim, acr_pose *out) {
    *out = *anim;
    for (int i = 0; i < skel->count; ++i)
        if (st->easing[i]) {
            for (int a = 0; a < 3; ++a) out->rot[i][a] = (int16_t)lroundf(st->ang[i][a]);
            out->own_rot[i] = st->own[i];
        }
}

static void angles_of(const acr_skeleton *skel, const acr_pose *p, int node, int16_t out[3]) {
    float w[ACR_SKEL_MAX_NODES][9];
    if (node < 0) { out[0] = out[1] = out[2] = 0; return; }
    acr_pose_world_rot(skel, p, w);
    acr_rot_angles(w[node], out);
}

void acr_aim_apply(acr_aim_state *st, const acr_skeleton *skel, const acr_anim_set *set, int table,
                   const int16_t aim[3], float ticks, acr_pose *pose) {
    if (table < 0 || table >= ACR_AIM_MAX || !set->aim[table].count) table = -1;
    const int fresh = st->table == FRESH;
    if (fresh) st->table = -1;
    acr_pose now;
    if (table != st->table) {
        drawn(st, skel, pose, &now);
        /* The old table's joints go back to the animation, easing. */
        if (st->table >= 0) {
            const acr_aim_table *old = &set->aim[st->table];
            for (int k = 0; k < old->count; ++k) {
                const int n = old->joint[k].node;
                st->aimed[n] = 0;
                if (st->own[n]) {
                    /* its angles turned back into its parent's space (0x800599AC) */
                    int16_t pa[3];
                    angles_of(skel, &now, skel->node[n].parent, pa);
                    for (int a = 0; a < 3; ++a) st->ang[n][a] -= pa[a];
                    st->own[n] = 0;
                }
            }
        }
        /* The new table's joints start from where they are drawn. */
        if (table >= 0) {
            const acr_aim_table *t = &set->aim[table];
            for (int k = 0; k < t->count; ++k) {
                const int n = t->joint[k].node;
                if (!st->easing[n])
                    for (int a = 0; a < 3; ++a) st->ang[n][a] = pose->rot[n][a];
                st->easing[n] = st->aimed[n] = 1;
            }
            const int first = t->joint[0].node;
            int16_t own[3];
            angles_of(skel, &now, first, own);         /* its drawn rotation, as its own (0x80059AB4) */
            for (int a = 0; a < 3; ++a) st->ang[first][a] = own[a];
            st->own[first] = 1;
        }
        st->table = table;
    }
    int16_t target[ACR_AIM_MAX_JOINTS][3];
    if (table >= 0) {
        const acr_aim_table *t = &set->aim[table];
        drawn(st, skel, pose, &now);
        int16_t pa[3];
        angles_of(skel, &now, skel->node[t->joint[0].node].parent, pa);
        acr_aim_targets(t, aim, pa, target);
    }
    const float f = ticks > 0.0f ? 1.0f - powf(7.0f / 8.0f, ticks) : 0.0f;
    for (int n = 0; n < skel->count; ++n) {
        if (!st->easing[n]) continue;
        float want[3];
        int k = -1;
        if (st->aimed[n] && table >= 0)
            for (int j = 0; j < set->aim[table].count; ++j)
                if (set->aim[table].joint[j].node == n) { k = j; break; }
        for (int a = 0; a < 3; ++a) want[a] = k >= 0 ? (float)target[k][a] : (float)pose->rot[n][a];
        int settled = 1;
        for (int a = 0; a < 3; ++a) {
            const float d = wrap(want[a] - st->ang[n][a]);
            if (fresh || fabsf(d) < 64.0f) st->ang[n][a] = want[a];   /* snaps within 64 */
            else { st->ang[n][a] += d * f; settled = 0; }
            if (fabsf(st->ang[n][a]) > 4096.0f) st->ang[n][a] = fmodf(st->ang[n][a], 4096.0f);
        }
        if (settled && k < 0) st->easing[n] = 0;                         /* back on the animation */
        if (st->easing[n]) {
            for (int a = 0; a < 3; ++a) pose->rot[n][a] = (int16_t)lroundf(st->ang[n][a]);
            pose->own_rot[n] = st->own[n];
        }
    }
}

/* ---- the firing layer ---- */

int acr_layer_steps(const acr_anim_set *set, int layer, float tick, float rot[][3], float pos[][3]) {
    if (layer < 0 || layer >= ACR_LAYER_MAX) return 0;
    const acr_layer *l = &set->layer[layer];
    if (!l->count || !l->anim.frames) return 0;
    uint8_t mine[ACR_SKEL_MAX_NODES] = { 0 };
    for (int k = 0; k < l->count; ++k) {
        mine[l->node[k]] = 1;
        for (int a = 0; a < 3; ++a) rot[l->node[k]][a] = pos[l->node[k]][a] = 0.0f;
    }
    if (tick < 0.0f) tick = 0.0f;
    /* Frame f is reached at the sum of the holds before it; the keys of the
     * frames reached add in full, the next one's by how far the tick has
     * got towards it (the record player 0x8005893C, then 0x80058E90 with
     * the fraction from 0x8005953C). */
    float at = 0.0f, prev = 0.0f;
    for (int f = 0; f < l->anim.frames; ++f) {
        const acr_anim_frame *fr = &set->frame[l->anim.first_frame + f];
        float w = 1.0f;
        if (f > 0 && tick < at) w = at > prev ? (tick - prev) / (at - prev) : 0.0f;
        if (w > 0.0f)
            for (uint32_t k = 0; k < fr->keys; ++k) {
                const acr_anim_key *key = &set->key[fr->first_key + k];
                if (!mine[key->node]) continue;
                for (int a = 0; a < 3; ++a) {
                    if (key->flags & ACR_KEY_ROT) rot[key->node][a] += (float)key->rot[a] * w;
                    if (key->flags & ACR_KEY_POS) pos[key->node][a] += (float)key->pos[a] * w;
                }
            }
        if (w < 1.0f) break;
        prev = at;
        at += (float)fr->hold;
    }
    return 1;
}

void acr_aim_layer(acr_aim_state *st, const acr_skeleton *skel, const acr_anim_set *set, int layer,
                   float tick, acr_pose *pose) {
    float rot[ACR_SKEL_MAX_NODES][3], pos[ACR_SKEL_MAX_NODES][3];
    if (layer >= 0 && !acr_layer_steps(set, layer, tick, rot, pos)) layer = -1;
    const int again = layer >= 0 && layer == st->layer && tick + 0.001f < st->layer_tick;   /* a new shot */
    if (layer != st->layer || again) {
        /* The old layer's joints ease back from where they are drawn (st->ang,
         * kept below) into the animation and aim (0x80059B78: flag 4). */
        for (int n = 0; n < skel->count; ++n) st->layer_on[n] = 0;
        /* The new one's joints start where they are drawn now (0x80059C10). */
        if (layer >= 0) {
            const acr_layer *l = &set->layer[layer];
            for (int k = 0; k < l->count; ++k) {
                const int n = l->node[k];
                st->layer_on[n] = 1;
                st->layer_own[n] = pose->own_rot[n];
                for (int a = 0; a < 3; ++a) { st->layer_rot[n][a] = pose->rot[n][a]; st->layer_pos[n][a] = pose->pos[n][a]; }
            }
        }
        st->layer = layer;
    }
    st->layer_tick = tick;
    if (layer < 0) return;
    for (int n = 0; n < skel->count; ++n) {
        if (!st->layer_on[n]) continue;
        /* The aim table changed under it (a weapon change): this joint's
         * angles are in another space now, so it lets go and eases. */
        if (pose->own_rot[n] != st->layer_own[n]) { st->layer_on[n] = 0; continue; }
        for (int a = 0; a < 3; ++a) {
            pose->rot[n][a] = (int16_t)(st->layer_rot[n][a] + lroundf(rot[n][a]));
            pose->pos[n][a] = (int16_t)(st->layer_pos[n][a] + lroundf(pos[n][a]));
            st->ang[n][a] = (float)pose->rot[n][a];     /* where the ease back starts */
        }
        st->easing[n] = 1;
        st->own[n] = st->layer_own[n];
    }
}
