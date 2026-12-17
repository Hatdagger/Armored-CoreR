/* [Gen2] AC2's arena AI flying a Gen 2 body in the Gen 1 battle
 * (acr_gen2_ai_link.h). Units: AC2 metres, y down; Gen 1 x, z = -(AC2 x, z)
 * (acr_gen2_link.h). Gen 2 project. */
#include "acr_gen2_ai_link.h"

#include <math.h>
#include <string.h>

#define TWO_PI 6.28318531f

static float yaw_of(uint16_t yaw)   /* Gen 1 facing units -> AC2 radians (the same angle) */
{
    const float r = (float)(yaw & 4095) * (TWO_PI / 4096.0f);
    return r > 3.14159265f ? r - TWO_PI : r;
}
static float pitch_of(int16_t pitch) { return (float)pitch * (TWO_PI / 4096.0f); }

static void pos_of(const acr_gen1_ac *g1, float out[3])
{
    out[0] = -(float)g1->x / ACR_GEN2_SIM_PER_UNIT;
    out[1] = (float)g1->y / ACR_GEN2_SIM_PER_UNIT;
    out[2] = -(float)g1->z / ACR_GEN2_SIM_PER_UNIT;
}

static void world_of(const float p[3], int32_t w[3])   /* AC2 units -> Gen 1 world units */
{
    w[0] = (int32_t)lroundf(-p[0] * ACR_GEN2_WORLD_PER_UNIT);
    w[1] = (int32_t)lroundf(p[1] * ACR_GEN2_WORLD_PER_UNIT);
    w[2] = (int32_t)lroundf(-p[2] * ACR_GEN2_WORLD_PER_UNIT);
}

/* The free distance along dir (the missile dodge's look, 0x130E00). */
static float ray(void *ctx, const float from[3], const float dir[3], float max)
{
    const acr_gen1_stage *s = ctx;
    if (!s) return max;
    float to[3];
    int32_t a[3], b[3], t;
    const float mid[3] = { from[0], from[1] - 5.0f, from[2] };   /* from the body's middle, not the feet */
    for (int k = 0; k < 3; ++k) to[k] = mid[k] + dir[k] * max;
    world_of(mid, a);
    world_of(to, b);
    if (!acr_gen1_stage_segment(s, a, b, &t)) return max;
    return max * (float)t / 1024.0f;
}

/* The fighter's weapons as the AI's slots (blades are not on the list). */
static void weapons_of(const acr_gen1_fighter *f, acr_gen2_ai_unit *u, int8_t *wmap)
{
    u->weapons = 0;
    u->current = 0xFF;
    for (int j = 0; j < f->weapons && u->weapons < ACR_GEN2_AI_WEAPONS; ++j) {
        const acr_gen1_weapon *x = &f->weapon[j];
        if (x->kind == ACR_GEN1_BLADE) continue;
        acr_gen2_ai_weapon *w = &u->w[u->weapons];
        memset(w, 0, sizeof *w);
        /* slot type: arm 0, weapon arms 6, back right 1 / left 2 (a guess,
         * docs/research/gen2-arena-ai.md) */
        w->type = x->mount == ACR_GEN1_MOUNT_ARMS ? 6 : x->mount == ACR_GEN1_MOUNT_BACK ? (x->back_side == 1 ? 1 : 2) : 0;
        w->row = x->gen2_row;
        w->cls = x->kind == ACR_GEN1_MISSILE ? 1 : x->stance ? 2 : 0;
        w->reload = x->gen2_reload ? x->gen2_reload : (uint8_t)(x->interval * 60 / 22 > 255 ? 255 : x->interval * 60 / 22);
        w->max_locks = x->kind == ACR_GEN1_MISSILE ? x->max_locks : (x->lock_ms ? 1 : 0);
        w->energy = x->energy_per_shot ? 1 : 0;
        w->ammo = f->ammo[j];
        w->ammo_max = x->ammo;
        w->cost = x->energy_per_shot;
        w->range = (float)x->range / ACR_GEN2_WORLD_PER_UNIT;
        if (j == f->current) {
            u->current = u->weapons;
            /* AC2's lock state (+0xFC, +0x13A; see acr_gen2_ai.h): missiles
             * still gathering locks, and the locks full */
            if (x->kind == ACR_GEN1_MISSILE && x->max_locks) {
                u->lock_full = (uint8_t)(f->locks >= x->max_locks);
                u->lock_busy = (uint8_t)(!u->lock_full && f->lock_count > 0);
            }
        }
        if (wmap) wmap[u->weapons] = (int8_t)j;
        ++u->weapons;
    }
}

/* The other side's fighter it fights: its FCS target, else the nearest one standing. */
static int foe_of(const acr_gen1_battle *b, int me)
{
    const int t = acr_gen1_battle_target(b, me), n = acr_gen1_battle_fighters(b);
    if (t >= 0 && t < n && b->f[t].ap > 0) return t;
    int best = -1;
    double bd = 0.0;
    for (int i = 0; i < n; ++i) {
        if (i == me || b->f[i].ap <= 0 || acr_gen1_battle_team(b, i) == acr_gen1_battle_team(b, me)) continue;
        const double dx = (double)(b->f[i].ac.x - b->f[me].ac.x), dz = (double)(b->f[i].ac.z - b->f[me].ac.z);
        const double d = dx * dx + dz * dz;
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    return best;
}

static void fill(acr_gen2_ai_pilot *p, const acr_gen1_battle *b, int me, int foe, const acr_gen2_link *l,
                 int step_rate, acr_gen2_ai_world *w)
{
    const acr_gen1_fighter *f = &b->f[me], *g = &b->f[foe];
    memset(w, 0, sizeof *w);
    acr_gen2_ai_unit *s = &w->self, *t = &w->target;

    s->pos[0] = l->ac.x; s->pos[1] = l->ac.y; s->pos[2] = l->ac.z;
    s->vel[0] = l->ac.vx; s->vel[1] = l->ac.vy; s->vel[2] = l->ac.vz;
    for (int k = 0; k < 3; ++k) s->prev[k] = s->pos[k] - s->vel[k];
    s->yaw = l->ac.yaw; s->yaw_speed = l->ac.yaw_speed;
    s->pitch = pitch_of(f->ac.pitch);
    s->ground_y = l->ground_y < 1.0e5f ? l->ground_y : s->pos[1] + 100.0f;
    s->height = ACR_GEN2_GEN1_HEIGHT_M;         /* AC2's own AC height is not read yet */
    s->headroom = 100.0f;
    s->gravity = l->tuning ? l->tuning->gravity : 0.042f;
    s->turn_accel = l->stats.turn_accel; s->turn_max = l->stats.turn_maxspd;
    s->energy = l->ac.energy; s->energy_max = l->stats.boost_max; s->red_zone = l->stats.boost_redarea;
    s->refill = l->stats.boost_add; s->blade_cost = l->stats.blade_cost;
    s->ap = f->ap; s->ap_max = f->ap_max;
    s->state = l->ac.state;
    s->leg_kind = (uint8_t)l->stats.leg_kind;
    s->charging = l->ac.charging;
    s->airborne = (uint8_t)(l->ac.state == ACR_GEN2_ST_AIR || l->ac.state == ACR_GEN2_ST_AIR_BLADE ||
                            s->pos[1] < s->ground_y - 0.5f);
    s->stun = (int16_t)f->stagger;
    s->target_set = (uint8_t)(acr_gen1_battle_target(b, me) >= 0);
    s->locked = f->locked; s->locks = f->locks;
    /* the parts' kinds: the special move and extension plan (0x134290, 0x1347B0) */
    s->left_kind = (uint8_t)l->ai_left_kind;
    s->arms_type = (uint8_t)l->ai_arms_type;
    s->ext_kind = (uint8_t)l->ai_ext_kind;
    s->arm = acr_gen2_ai_arm_kind(s->left_kind, s->arms_type);
    s->pilot_kind = (uint8_t)l->pilot_kind;
    s->build_flags = acr_gen2_ai_build_flags(s->leg_kind, s->pilot_kind);
    s->shield_up = l->ac.shield_up;
    s->ext_on = l->ac.ext_on;         /* [Gen2] the extension (acr_gen2_ext.h) */
    s->ext_ammo = l->ac.ext_ammo;
    weapons_of(f, s, p->wmap);
    p->weapons = s->weapons;

    pos_of(&g->ac, t->pos);
    const float per_frame = (float)step_rate / 60.0f / ACR_GEN2_SIM_PER_UNIT;   /* sim units a tick -> m a frame */
    t->vel[0] = -(float)g->ac.vx * per_frame; t->vel[1] = (float)g->ac.vy * per_frame; t->vel[2] = -(float)g->ac.vz * per_frame;
    for (int k = 0; k < 3; ++k) t->prev[k] = t->pos[k] - t->vel[k];
    t->yaw = yaw_of(g->ac.yaw);
    t->pitch = pitch_of(g->ac.pitch);
    t->ground_y = t->pos[1];
    if (g->ac.state == ACR_GEN1_AIR) {
        int32_t fy;
        if (b->stage && acr_gen1_stage_floor(b->stage, g->ac.x / 64, g->ac.z / 64, g->ac.y / 64, &fy))
            t->ground_y = (float)fy / ACR_GEN2_WORLD_PER_UNIT;
        else if (!b->stage)
            t->ground_y = 0.0f;
    }
    t->height = ACR_GEN2_GEN1_HEIGHT_M;
    t->ap = g->ap; t->ap_max = g->ap_max;
    t->charging = (uint8_t)(g->gen2_energy_on ? g->gen2_charging : g->ac.drained);
    /* its blade (+0xB32 0) or shield (2), and a swing as AC2's states: 11 on
     * the ground, 13 in the air (the shield and the back booster watch them) */
    t->arm = 3;
    for (int k = 0; k < g->weapons; ++k)
        if (g->weapon[k].kind == ACR_GEN1_BLADE) t->arm = 0;
    if (g->gen2_shield) t->arm = 2;
    t->state = (uint8_t)(g->swing ? (g->air_swing ? 13 : 11) : g->ac.state == ACR_GEN1_AIR ? 8 : 0);
    t->stun = (int16_t)g->stagger;
    weapons_of(g, t, NULL);

    /* The stage's area: AC2's inner and outer bounds are boxes 1 and 2
     * (acr_stages_ac2.c); none on a stage without them. */
    for (int k = 0; k < 3; ++k) {
        w->in_max[k] = w->out_max[k] = 1.0e6f;
        w->in_min[k] = w->out_min[k] = -1.0e6f;
    }
    if (b->stage)
        for (unsigned i = 0; i < b->stage->bounds && i < ACR_GEN1_STAGE_BOUNDS; ++i) {
            const acr_gen1_stage_bound *x = &b->stage->bound[i];
            if (x->bit != 1 && x->bit != 2) continue;
            float *mx = x->bit == 1 ? w->in_max : w->out_max, *mn = x->bit == 1 ? w->in_min : w->out_min;
            mn[0] = -(float)x->hi[0] / ACR_GEN2_WORLD_PER_UNIT; mx[0] = -(float)x->lo[0] / ACR_GEN2_WORLD_PER_UNIT;
            mn[1] = (float)x->lo[1] / ACR_GEN2_WORLD_PER_UNIT;  mx[1] = (float)x->hi[1] / ACR_GEN2_WORLD_PER_UNIT;
            mn[2] = -(float)x->hi[2] / ACR_GEN2_WORLD_PER_UNIT; mx[2] = -(float)x->lo[2] / ACR_GEN2_WORLD_PER_UNIT;
        }

    /* nothing between the two ACs (0x14F1B0): their middles */
    w->line_clear = 1;
    if (b->stage) {
        int32_t a[3] = { f->ac.x / 64, f->ac.y / 64 - 100, f->ac.z / 64 };
        int32_t c[3] = { g->ac.x / 64, g->ac.y / 64 - 100, g->ac.z / 64 };
        int32_t tt;
        w->line_clear = (uint8_t)!acr_gen1_stage_segment(b->stage, a, c, &tt);
    }

    /* the nearest missile flying at it within 300 m (0x1239C0) */
    float best = 300.0f * 300.0f;
    for (int i = 0; i < ACR_GEN1_MAX_SHOTS; ++i) {
        const acr_gen1_shot *x = &b->shot[i];
        if (!x->active || !x->missile || x->owner == me) continue;
        float q[3] = { -(float)x->x / ACR_GEN2_SIM_PER_UNIT, (float)x->y / ACR_GEN2_SIM_PER_UNIT,
                       -(float)x->z / ACR_GEN2_SIM_PER_UNIT };
        const float dx = q[0] - s->pos[0], dy = q[1] - s->pos[1], dz = q[2] - s->pos[2];
        const float d = dx * dx + dy * dy + dz * dz;
        if (d >= best) continue;
        best = d;
        w->shot.id = (int32_t)(x->serial ? x->serial : 1u);
        memcpy(w->shot.pos, q, sizeof q);
        w->shot.vel[0] = -(float)x->vx; w->shot.vel[1] = (float)x->vy; w->shot.vel[2] = -(float)x->vz;
    }
    w->ray = ray;
    w->ray_ctx = (void *)(uintptr_t)b->stage;
    p->stage = b->stage;
}

int acr_gen2_ai_pilot_load(acr_gen2_ai_pilot *p, const uint8_t *bytes, size_t n, uint32_t seed)
{
    memset(p, 0, sizeof *p);
    if (!bytes || n < ACR_GEN2_AI_PILOT_BYTES) return 0;
    memcpy(p->data, bytes, ACR_GEN2_AI_PILOT_BYTES);
    p->seed = seed ? seed : 1u;
    p->loaded = 1;
    return 1;
}

void acr_gen2_ai_pilot_step(acr_gen2_ai_pilot *p, const acr_gen1_battle *b, int me, const acr_gen2_link *l,
                            int step_rate, acr_gen1_input *in, acr_gen1_actions *act, int *ob)
{
    if (!p->loaded || step_rate <= 0) return;
    const int foe = foe_of(b, me);
    if (foe < 0) return;
    acr_gen2_ai_world w;
    fill(p, b, me, foe, l, step_rate, &w);
    /* a new round (the link dropped the body afresh): start over */
    if (!p->started || !l->synced || l->frames < p->link_frames) {
        acr_gen2_ai_init(&p->ai, p->data, &w, p->seed++);
        p->started = 1;
        p->frame_acc = 0;
        p->ap_seen[0] = w.self.ap; p->ap_seen[1] = w.target.ap;
    }
    p->link_frames = l->frames;
    /* hit learning (0x1331D0): the AP each side lost since the last step */
    if (w.target.ap < p->ap_seen[1]) acr_gen2_ai_hit(&p->ai, &w, 1, p->ap_seen[1] - w.target.ap);
    if (w.self.ap < p->ap_seen[0]) acr_gen2_ai_hit(&p->ai, &w, 0, p->ap_seen[0] - w.self.ap);
    p->ap_seen[0] = w.self.ap; p->ap_seen[1] = w.target.ap;

    uint32_t pad = p->ai.pad, presses = 0, held = 0;
    p->frame_acc += 60;
    int n = 0;
    while (p->frame_acc >= step_rate) {
        p->frame_acc -= step_rate;
        const uint32_t prev = pad;
        pad = acr_gen2_ai_step(&p->ai, &w);
        presses |= pad & ~prev;
        held |= pad;
        ++n;
    }
    if (!n) pad = p->ai.pad;

    in->move = (int8_t)((pad & ACR_GEN2_PAD_FWD) ? 1 : (pad & ACR_GEN2_PAD_BACK) ? -1 : 0);
    in->turn = (int8_t)((pad & ACR_GEN2_PAD_TURN_R) ? 1 : (pad & ACR_GEN2_PAD_TURN_L) ? -1 : 0);
    in->strafe = (int8_t)((pad & ACR_GEN2_PAD_RIGHT) ? 1 : (pad & ACR_GEN2_PAD_LEFT) ? -1 : 0);
    in->boost_tapped = (uint8_t)(!in->boost && (pad & ACR_GEN2_PAD_BOOST));
    in->boost = (uint8_t)((pad & ACR_GEN2_PAD_BOOST) != 0);
    in->cruise = 0;
    in->look = (int8_t)((pad & ACR_GEN2_PAD_LOOK_UP) ? 1 : (pad & ACR_GEN2_PAD_LOOK_DOWN) ? -1 : 0);
    act->fire = (uint8_t)((held & ACR_GEN2_PAD_FIRE) != 0);
    act->next_weapon = (uint8_t)((presses & ACR_GEN2_PAD_CHANGE) != 0);
    act->blade = (uint8_t)((presses & ACR_GEN2_PAD_BLADE) != 0);
    *ob = (presses & ACR_GEN2_PAD_OB) != 0;
    p->ext_press = (uint8_t)((presses & ACR_GEN2_PAD_EXT) != 0);   /* [Gen2] L3 */
}
