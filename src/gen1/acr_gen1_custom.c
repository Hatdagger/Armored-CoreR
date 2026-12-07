/* Armored-CoreR's own missions from text files. See acr_gen1_custom.h. */
#include "acr_gen1_custom.h"
#include "acr_gen1_mission.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void say_err(char *err, size_t n, const char *what, const char *detail) {
    if (err && n) snprintf(err, n, "%s%s%s", what, detail && *detail ? ": " : "", detail ? detail : "");
}

static const char *skip_space(const char *p, const char *e) {
    while (p < e && (*p == ' ' || *p == '\t' || *p == '\r')) ++p;
    return p;
}

/* A "string" at p (escapes \n \" \\); returns past it. */
static const char *read_string(const char *p, const char *e, char *out, size_t cap) {
    size_t o = 0;
    if (cap) out[0] = 0;
    if (p >= e || *p != '"') return p;
    for (++p; p < e && *p != '"' && *p != '\n'; ++p) {
        char c = *p;
        if (c == '\\' && p + 1 < e) { ++p; c = *p == 'n' ? '\n' : *p; }
        if (o + 1 < cap) out[o++] = c;
    }
    if (cap) out[o] = 0;
    return p < e && *p == '"' ? p + 1 : p;
}

/* [a, b, c] of numbers; returns how many were stored (at most cap). */
static int read_numbers(const char **pp, const char *e, int *out, int cap) {
    const char *p = *pp;
    int n = 0;
    if (p >= e || *p != '[') return 0;
    ++p;
    while (p < e && *p != ']') {
        if ((*p >= '0' && *p <= '9') || *p == '-') {
            char *q;
            const long v = strtol(p, &q, 10);
            if (n < cap) out[n++] = (int)v;
            p = q;
        } else ++p;
    }
    *pp = p < e ? p + 1 : p;
    return n;
}

int acr_gen1_custom_parse(const char *text, size_t len, acr_gen1_custom *c, char *err, size_t err_size) {
    memset(c, 0, sizeof *c);
    c->map = -1;
    c->add_from = -1;
    c->enemy_damage = c->enemy_impact = 100;
    if (err && err_size) err[0] = 0;
    const char *e = text + len;
    while (e > text && e[-1] == 0) --e;   /* built-in texts end in a 0 */
    int in_pages = 0, have_win = 0;
    for (const char *line = text; line < e; ) {
        const char *next = memchr(line, '\n', (size_t)(e - line));
        const char *le = next ? next : e;
        const char *p = skip_space(line, le);
        if (in_pages) {
            if (p < le && *p == ']') in_pages = 0;
            else if (p < le && *p == '"' && c->pages < ACR_GEN1_MISSION_PAGES)
                read_string(p, le, c->page[c->pages++], ACR_GEN1_MISSION_TEXT);
        } else if (p < le && *p != '#') {
            char key[16];
            size_t k = 0;
            while (p < le && *p != ' ' && *p != '\t' && *p != '=' && k + 1 < sizeof key) key[k++] = *p++;
            key[k] = 0;
            p = skip_space(p, le);
            if (p < le && *p == '=') {
                p = skip_space(p + 1, le);
                if (!strcmp(key, "id")) read_string(p, le, c->id, sizeof c->id);
                else if (!strcmp(key, "name")) read_string(p, le, c->name, sizeof c->name);
                else if (!strcmp(key, "requester")) read_string(p, le, c->requester, sizeof c->requester);
                else if (!strcmp(key, "layout")) read_string(p, le, c->layout, sizeof c->layout);
                else if (!strcmp(key, "reward")) c->reward = (int32_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "map")) c->map = (int16_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "start")) c->start = (uint8_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "fence")) { long v = strtol(p, NULL, 10); c->fence = v < 0 ? 0 : v > 60000 ? 60000 : (int32_t)v; }
                else if (!strcmp(key, "enemy_damage") || !strcmp(key, "enemy_impact")) {
                    long v = strtol(p, NULL, 10);
                    v = v < 1 ? 1 : v > 200 ? 200 : v;
                    if (key[6] == 'd') c->enemy_damage = (uint8_t)v;
                    else c->enemy_impact = (uint8_t)v;
                }
                else if (!strcmp(key, "time")) {
                    char t[16];
                    read_string(p, le, t, sizeof t);
                    char *q;
                    const long m = strtol(t, &q, 10);
                    const long s = *q == ':' ? strtol(q + 1, NULL, 10) : 0;
                    if (m >= 0 && s >= 0 && s < 60 && m * 60 + s > 0)
                        c->time_ticks = (uint32_t)((m * 60 + s) * ACR_GEN1_CUSTOM_TICKS_PER_S);
                }
                else if (!strcmp(key, "remove")) {
                    int v[64];
                    const int n = read_numbers(&p, le, v, 64);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4 && v[i] < 64) c->leave_out |= (uint64_t)1 << v[i];
                }
                else if (!strcmp(key, "wrecked")) {
                    int v[64];
                    const int n = read_numbers(&p, le, v, 64);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4 && v[i] < 64) c->wrecked |= (uint64_t)1 << v[i];
                }
                else if (!strcmp(key, "add_from")) c->add_from = (int16_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "add")) {
                    int v[5] = { 0, 0, 0, 0, 0 };
                    const int n = read_numbers(&p, le, v, 5);
                    if (n < 4 || v[0] < 4 || v[0] > 63 || c->adds >= ACR_GEN1_CUSTOM_ADDS) {
                        say_err(err, err_size, "add must be [placement, x, y, z, facing] (at most 8)", c->id);
                        return 0;
                    }
                    c->add[c->adds].record = (uint8_t)v[0];
                    c->add[c->adds].x = v[1];
                    c->add[c->adds].y = v[2];
                    c->add[c->adds].z = v[3];
                    c->add[c->adds].facing = (uint16_t)(v[4] & 4095);
                    ++c->adds;
                }
                else if (!strcmp(key, "win")) {
                    char w[24];
                    read_string(p, le, w, sizeof w);
                    have_win = 1;
                    if (!strcmp(w, "destroy all")) c->win = ACR_GEN1_CUSTOM_WIN_ALL;
                    else if (!strcmp(w, "destroy targets")) c->win = ACR_GEN1_CUSTOM_WIN_TARGETS;
                    else { say_err(err, err_size, "win must be \"destroy all\" or \"destroy targets\"", w); return 0; }
                }
                else if (!strcmp(key, "targets")) {
                    int v[ACR_GEN1_CUSTOM_TARGETS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_CUSTOM_TARGETS);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4 && v[i] < 64) c->target[c->targets++] = (uint8_t)v[i];
                }
                else if (!strcmp(key, "pages")) {
                    p = skip_space(p + 1, le);
                    while (p < le && *p == '"' && c->pages < ACR_GEN1_MISSION_PAGES) {
                        p = skip_space(read_string(p, le, c->page[c->pages++], ACR_GEN1_MISSION_TEXT), le);
                        if (p < le && *p == ',') p = skip_space(p + 1, le);
                    }
                    in_pages = !(p < le && *p == ']');
                }
            }
        }
        line = next ? next + 1 : e;
    }
    if (!c->id[0] || !c->name[0]) { say_err(err, err_size, "no id or name", NULL); return 0; }
    if (!acr_gen1_mission_map_ok(c->map) || c->map >= 20) {
        say_err(err, err_size, "map must be a Master of Arena mission map (0-19)", c->id);
        return 0;
    }
    if (!c->layout[0]) snprintf(c->layout, sizeof c->layout, "MOA-%02d", c->map);
    if (strncmp(c->layout, "MOA-", 4) || atoi(c->layout + 4) != c->map) {
        say_err(err, err_size, "layout must be the same map's Master of Arena mission", c->layout);
        return 0;
    }
    if (!have_win) { say_err(err, err_size, "no win", c->id); return 0; }
    if (c->adds && (c->add_from < 0 || c->add_from >= 20)) {
        say_err(err, err_size, "add needs add_from, a Master of Arena mission map (0-19)", c->id);
        return 0;
    }
    if (c->win == ACR_GEN1_CUSTOM_WIN_TARGETS && !c->targets) {
        say_err(err, err_size, "win is \"destroy targets\" but there are no targets", c->id);
        return 0;
    }
    return 1;
}

int acr_gen1_custom_spec(const acr_gen1_custom *c, const char *base, size_t base_len, acr_gen1_mspec *out,
                         char *err, size_t err_size) {
    /* The layout's spec: its units' kinds and the player's drop. */
    acr_gen1_mspec *layout = malloc(sizeof *layout);
    if (!layout) return 0;
    if (!base || !acr_gen1_mspec_parse(base, base_len, layout, err, err_size)) {
        if (!base) say_err(err, err_size, "no built-in spec for the layout", c->layout);
        free(layout);
        return 0;
    }
    /* The file's own rules, as spec events: the clock from the moment the
     * player gets the controls (a failure at 0, as MoA's clocks), and the
     * win. COM line 153 is the disc's "objective complete" line (box 200),
     * as MoA's wins say it. */
    char json[1024];
    int o = snprintf(json, sizeof json,
                     "{\"format\":\"acg1-mission-spec/1\",\"game\":\"acr\",\"slot\":%d,\"name\":\"%s\","
                     "\"detail\":\"full\",\"player\":{\"start\":{\"placement\":%d}},\"events\":[",
                     c->map, c->id, c->start);
    if (c->time_ticks)
        o += snprintf(json + o, sizeof json - (size_t)o,
                      "{\"id\":\"clock\",\"when\":{\"ticks_after_control\":0},\"once\":true,"
                      "\"do\":[{\"start_timer\":{\"ticks\":%u,\"code\":256}}]},", (unsigned)c->time_ticks);
    o += snprintf(json + o, sizeof json - (size_t)o, "{\"id\":\"win\",\"when\":");
    if (c->win == ACR_GEN1_CUSTOM_WIN_ALL) o += snprintf(json + o, sizeof json - (size_t)o, "{\"all_destroyed\":true}");
    else {
        o += snprintf(json + o, sizeof json - (size_t)o, "{\"destroyed\":[");
        for (int i = 0; i < c->targets; ++i) o += snprintf(json + o, sizeof json - (size_t)o, "%s%d", i ? "," : "", c->target[i]);
        o += snprintf(json + o, sizeof json - (size_t)o, "]}");
    }
    o += snprintf(json + o, sizeof json - (size_t)o,
                  ",\"once\":true,\"do\":[{\"stop_timer\":true},{\"message\":153,\"box\":200},{\"end\":\"complete\"}]}]}");
    if (o >= (int)sizeof json) { say_err(err, err_size, "too many targets", c->id); free(layout); return 0; }
    if (!acr_gen1_mspec_parse(json, (size_t)o, out, err, err_size)) { free(layout); return 0; }
    memcpy(out->unit, layout->unit, sizeof out->unit);
    out->units = layout->units;
    out->no_start = layout->no_start;
    out->smoke_wrecks = layout->smoke_wrecks;
    out->wreck_smoke = layout->wreck_smoke;
    if (!c->start) out->player_start = layout->player_start;
    /* Borrowed units play as their own map's kind (its spec's), under type
     * 100 + their type. Which types: the platform knows the placements; the
     * kinds of every type of that map are carried over (they are few). */
    if (c->adds) {
        size_t blen = 0;
        const char *btext = acr_gen1_mspec_builtin("moa", c->add_from, &blen);
        if (!btext || !acr_gen1_mspec_parse(btext, blen, layout, err, err_size)) {
            if (!btext) say_err(err, err_size, "no built-in spec for add_from", c->id);
            free(layout);
            return 0;
        }
        for (int k = 0; k < layout->units && out->units < ACR_GEN1_MSPEC_UNITS; ++k) {
            acr_gen1_mspec_unit u = layout->unit[k];
            if (u.type >= ACR_GEN1_CUSTOM_ADD_TYPE) continue;
            u.type = (uint8_t)(ACR_GEN1_CUSTOM_ADD_TYPE + u.type);
            if (u.role == ACR_GEN1_ROLE_TARGET) u.role = ACR_GEN1_ROLE_ENEMY;
            out->unit[out->units++] = u;
        }
    }
    out->leave_out = c->leave_out | c->wrecked;
    out->wrecked = c->wrecked;
    out->foe_damage = c->enemy_damage;
    out->foe_impact = c->enemy_impact;
    out->fence = c->fence;
    snprintf(out->name, sizeof out->name, "%s", c->name);
    free(layout);
    return 1;
}

void acr_gen1_custom_info(const acr_gen1_custom *c, acr_gen1_mission_info *m) {
    memset(m, 0, sizeof *m);
    snprintf(m->id, sizeof m->id, "%s", c->id);
    snprintf(m->name, sizeof m->name, "%s", c->name);
    snprintf(m->requester, sizeof m->requester, "%s", c->requester);
    m->reward = c->reward;
    m->map = c->map;
    m->offered[0] = m->offered[1] = -1;
    m->playable = 1;
    m->custom = 1;
    m->time_ms = (int32_t)((int64_t)c->time_ticks * 1000 / ACR_GEN1_CUSTOM_TICKS_PER_S);
    m->pages = c->pages;
    for (int k = 0; k < c->pages; ++k) memcpy(m->page[k], c->page[k], sizeof m->page[k]);
}

/* ---- built in ---- */

static int custom_file(int i) {
    /* Built-in files named c<number>-...: the mission files. */
    int seen = 0;
    for (int k = 0; k < acr_gen1_mspec_builtin_count(); ++k) {
        const char *n = acr_gen1_mspec_builtin_name(k);
        if (!n || n[0] != 'c' || n[1] < '0' || n[1] > '9') continue;
        if (seen++ == i) return k;
    }
    return -1;
}

int acr_gen1_custom_count(void) {
    int n = 0;
    while (custom_file(n) >= 0) ++n;
    return n;
}

int acr_gen1_custom_get(int i, acr_gen1_custom *out) {
    const int k = custom_file(i);
    size_t len = 0;
    const char *t = k >= 0 ? acr_gen1_mspec_builtin_at(k, &len) : NULL;
    return t && acr_gen1_custom_parse(t, len, out, NULL, 0);
}

int acr_gen1_custom_find(const char *id, acr_gen1_custom *out) {
    for (int i = 0; custom_file(i) >= 0; ++i)
        if (acr_gen1_custom_get(i, out) && !strcmp(out->id, id)) return 1;
    return 0;
}

int acr_gen1_custom_builtin_spec(const acr_gen1_custom *c, acr_gen1_mspec *out, char *err, size_t err_size) {
    size_t len = 0;
    const char *base = acr_gen1_mspec_builtin("moa", c->map, &len);
    return acr_gen1_custom_spec(c, base, len, out, err, err_size);
}

int acr_gen1_custom_add_all(acr_gen1_mission_list *list) {
    int added = 0;
    acr_gen1_custom c;
    for (int i = 0; custom_file(i) >= 0 && list->count < ACR_GEN1_MISSIONS_MAX; ++i)
        if (acr_gen1_custom_get(i, &c)) {
            acr_gen1_custom_info(&c, &list->m[list->count++]);
            ++added;
        }
    return added;
}
