/* Reads stages/MM/enemy-acs.toml (see acr_gen1_eac.h). Only the shape the
 * importer writes: `[[ac]]` / `[[weapon]]` tables, `key = number`,
 * `key = [n, n, ...]`, `key = "text"` and `#` comments. A [[weapon]]
 * belongs to the record of the same `type` and `second`. */
#include "acr_gen1_eac.h"

#include <stdlib.h>
#include <string.h>

#define LIST_MAX 40

typedef struct line_val {
    char    key[32];
    long    n[LIST_MAX];
    int     count;                 /* numbers read (1 for a plain number) */
    char    text[16];
} line_val;

static const char *skip_sp(const char *p, const char *e) {
    while (p < e && (*p == ' ' || *p == '\t')) ++p;
    return p;
}

/* One `key = value` line; 0 when it isn't one. */
static int read_line(const char *p, const char *e, line_val *v) {
    memset(v, 0, sizeof *v);
    p = skip_sp(p, e);
    size_t k = 0;
    while (p < e && (*p == '_' || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9')) && k + 1 < sizeof v->key)
        v->key[k++] = *p++;
    if (!k) return 0;
    p = skip_sp(p, e);
    if (p >= e || *p != '=') return 0;
    p = skip_sp(p + 1, e);
    if (p < e && *p == '"') {
        ++p;
        size_t t = 0;
        while (p < e && *p != '"' && t + 1 < sizeof v->text) v->text[t++] = *p++;
        v->count = 1;
        return 1;
    }
    const int list = p < e && *p == '[';
    if (list) ++p;
    while (p < e && *p != '#' && v->count < LIST_MAX) {
        p = skip_sp(p, e);
        if (p >= e || *p == ']' || *p == '#') break;
        char *end;
        const long n = strtol(p, &end, 0);
        if (end == p) break;
        v->n[v->count++] = n;
        p = skip_sp(end, e);
        if (p < e && *p == ',') ++p;
        if (!list) break;
    }
    return v->count > 0;
}

static void put_u8(uint8_t *d, int max, const line_val *v) {
    for (int i = 0; i < v->count && i < max; ++i) d[i] = (uint8_t)v->n[i];
}
static void put_u16(uint16_t *d, int max, const line_val *v) {
    for (int i = 0; i < v->count && i < max; ++i) d[i] = (uint16_t)v->n[i];
}

static void ac_key(acr_gen1_eac *a, const line_val *v) {
    const long n = v->n[0];
#define K(name) (!strcmp(v->key, name))
    if (K("type")) a->type = (uint8_t)n;
    else if (K("second")) a->second = (uint8_t)n;
    else if (K("team")) a->team = (uint8_t)n;
    else if (K("legs_class")) a->legs_class = (uint8_t)n;
    else if (K("lift")) a->lift = (uint16_t)n;
    else if (K("max_climb")) a->max_climb = (uint16_t)n;
    else if (K("air_accel")) a->air_accel = (uint16_t)n;
    else if (K("air_max")) a->air_max = (uint16_t)n;
    else if (K("ground_accel")) a->ground_accel = (uint16_t)n;
    else if (K("ground_max")) a->ground_max = (uint16_t)n;
    else if (K("turn_step")) a->turn_step = (uint16_t)n;
    else if (K("recoil_factor")) a->recoil = (uint16_t)n;
    else if (K("blade_attack")) a->blade_attack = (uint16_t)n;
    else if (K("blade_reach")) a->blade_reach = (uint16_t)n;
    else if (K("weapons")) a->weapons = (uint8_t)(n > ACR_GEN1_EAC_WEAPONS ? ACR_GEN1_EAC_WEAPONS : n);
    else if (K("obstacle_command")) a->obstacle_command = (uint8_t)n;
    else if (K("modes")) a->modes = (uint8_t)(n > ACR_GEN1_EAC_MODES ? ACR_GEN1_EAC_MODES : n);
    else if (K("mode_weights")) put_u8(a->mode_w, ACR_GEN1_EAC_MODES, v);
    else if (K("move_sets")) a->move_sets = (uint8_t)(n > ACR_GEN1_EAC_SETS ? ACR_GEN1_EAC_SETS : n);
    else if (K("actions")) a->actions = (uint8_t)(n > ACR_GEN1_EAC_ACTIONS ? ACR_GEN1_EAC_ACTIONS : n);
    else if (K("action_codes")) put_u8(a->action, ACR_GEN1_EAC_ACTIONS, v);
    else if (!strncmp(v->key, "move_set_", 9)) {
        const int s = atoi(v->key + 9);
        if (s >= 0 && s < ACR_GEN1_EAC_SETS) put_u8(a->set[s], ACR_GEN1_EAC_ACTIONS + 1, v);
    } else if (!strncmp(v->key, "mode_", 5) && v->key[5] >= '0' && v->key[5] <= '9') {
        char *rest;
        const long m = strtol(v->key + 5, &rest, 10);
        if (m < 0 || m >= ACR_GEN1_EAC_MODES) return;
        acr_gen1_eac_mode *md = &a->mode[m];
        if (!*rest && v->count >= 4) {
            md->enter = (int32_t)v->n[0]; md->stay = (int32_t)v->n[1]; md->split = (int32_t)v->n[2];
            md->most = (uint16_t)v->n[3];
        } else if (!strcmp(rest, "_far")) put_u8(md->far_w, ACR_GEN1_EAC_SETS, v);
        else if (!strcmp(rest, "_far_keep")) put_u16(md->far_keep, ACR_GEN1_EAC_SETS, v);
        else if (!strcmp(rest, "_near")) put_u8(md->near_w, ACR_GEN1_EAC_SETS, v);
        else if (!strcmp(rest, "_near_keep")) put_u16(md->near_keep, ACR_GEN1_EAC_SETS, v);
    }
}

typedef struct weapon_head { int type, second, slot; } weapon_head;

static void weapon_key(acr_gen1_eac_weapon *w, weapon_head *h, const line_val *v) {
    const long n = v->n[0];
    if (K("type")) h->type = (int)n;
    else if (K("second")) h->second = (int)n;
    else if (K("slot")) h->slot = (int)n;
    else if (K("kind")) w->kind = (uint8_t)n;
    else if (K("shot_code")) w->shot_code = (uint16_t)n;
    else if (K("player_kind")) w->player_kind = (uint8_t)n;
    else if (K("model_id")) w->model_id = (int16_t)n;
    else if (K("part")) { strncpy(w->part, v->text, sizeof w->part - 1); w->part[sizeof w->part - 1] = 0; }
    else if (K("part_index")) w->part_index = (uint16_t)n;
    else if (K("flags")) w->flags = (uint8_t)n;
    else if (K("shot_arg")) w->shot_arg = (uint8_t)n;
    else if (K("muzzles")) put_u8(w->muzzles, 4, v);
    else if (K("arm_pose")) w->arm_pose = (int8_t)n;
    else if (K("fire_anim")) w->fire_anim = (uint8_t)n;
    else if (K("weight")) w->weight = (uint8_t)n;
    else if (K("keep_seconds")) w->keep_seconds = (uint8_t)n;
    else if (K("fire_chance")) w->fire_chance = (uint16_t)n;
    else if (K("burst")) w->burst = (uint8_t)n;
    else if (K("lead")) w->lead = (uint8_t)n;
    else if (K("range")) w->range = (int16_t)n;
    else if (K("cannon_speed")) w->cannon_speed = (int16_t)n;
    else if (K("cannon_kick")) w->cannon_kick = (uint16_t)n;
    else if (K("cannon_reload")) w->cannon_reload = (uint8_t)n;
    else if (K("aim_box")) for (int i = 0; i < v->count && i < 4; ++i) w->aim_box[i] = (int16_t)v->n[i];
    else if (K("max_locks")) w->max_locks = (int16_t)n;
    else if (K("ticks_per_lock")) w->ticks_per_lock = (int16_t)n;
    else if (K("wait_ticks")) w->wait_ticks = (uint8_t)n;
    else if (K("hit_flags")) w->hit_flags = (uint8_t)n;
    else if (K("attack")) w->attack = (uint16_t)n;
    else if (K("impact")) w->impact = (uint8_t)n;
#undef K
}

static void weapon_done(acr_gen1_eac *out, int n, const acr_gen1_eac_weapon *w, const weapon_head *h) {
    if (h->slot < 0 || h->slot >= ACR_GEN1_EAC_WEAPONS) return;
    for (int i = 0; i < n; ++i)
        if (out[i].type == h->type && out[i].second == h->second) { out[i].weapon[h->slot] = *w; return; }
}

int acr_gen1_eac_parse(const char *text, size_t len, acr_gen1_eac *out, int max) {
    if (!text || !out || max <= 0) return 0;
    memset(out, 0, sizeof *out * (size_t)max);
    const char *p = text, *end = text + len;
    int n = 0, in = 0;                     /* in: 0 none, 1 [[ac]], 2 [[weapon]] */
    acr_gen1_eac_weapon w;
    weapon_head h = { -1, 0, -1 };
    while (p < end) {
        const char *e = p;
        while (e < end && *e != '\n') ++e;
        const char *s = skip_sp(p, e);
        if (s < e && *s == '[') {
            if (in == 2) weapon_done(out, n, &w, &h);
            in = 0;
            if (e - s >= 6 && !strncmp(s, "[[ac]]", 6)) {
                if (n < max) { in = 1; ++n; }
            } else if (e - s >= 10 && !strncmp(s, "[[weapon]]", 10)) {
                in = 2;
                memset(&w, 0, sizeof w);
                w.model_id = -1;
                h.type = -1; h.second = 0; h.slot = -1;
            }
        } else {
            line_val v;
            if (in && read_line(s, e, &v)) {
                if (in == 1) ac_key(&out[n - 1], &v);
                else weapon_key(&w, &h, &v);
            }
        }
        p = e < end ? e + 1 : e;
    }
    if (in == 2) weapon_done(out, n, &w, &h);
    return n;
}

const acr_gen1_eac *acr_gen1_eac_find(const acr_gen1_eac *list, int n, int type) {
    for (int i = 0; list && i < n; ++i)
        if (list[i].type == type && !list[i].second) return &list[i];
    return NULL;
}
