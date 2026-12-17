/* Armored-CoreR's own missions from text files. See acr_gen1_custom.h. */
#include "acr_gen1_custom.h"
#include "acr_gen1_challenge.h"
#include "acr_gen1_roster.h"
#include "acr_gen1_mission.h"
#include "acr_gen1_ai.h"
#include "acr_gen1_fit.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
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
            p = q > p ? q : p + 1;   /* a "-" with no number after it: step over it (it used to loop for ever) */
        } else ++p;
    }
    *pp = p < e ? p + 1 : p;
    return n;
}

/* Numbers from p up to the closing ']' (the rest of an array whose first
 * item was a string); returns how many were stored. */
static int read_numbers_on(const char **pp, const char *e, int *out, int cap) {
    const char *p = *pp;
    int n = 0;
    while (p < e && *p != ']') {
        if ((*p >= '0' && *p <= '9') || *p == '-') {
            char *q;
            const long v = strtol(p, &q, 10);
            if (n < cap) out[n++] = (int)v;
            p = q > p ? q : p + 1;   /* a "-" with no number after it: step over it (it used to loop for ever) */
        } else ++p;
    }
    *pp = p < e ? p + 1 : p;
    return n;
}

int acr_gen1_custom_parse(const char *text, size_t len, acr_gen1_custom *c, char *err, size_t err_size) {
    memset(c, 0, sizeof *c);
    c->music = -1;
    c->map = -1;
    c->add_from = -1;
    c->add_from2 = -1;
    c->enemy_damage = c->enemy_impact = 100;
    c->enemy_reach = 100;
    c->squad_ap = c->squad_damage = 100;
    c->boss_ap = 300;
    c->boss_damage = 60;
    c->boss_music = -1;
    if (err && err_size) err[0] = 0;
    const char *e = text + len;
    while (e > text && e[-1] == 0) --e;   /* built-in texts end in a 0 */
    int in_pages = 0, in_boss_lines = 0, have_win = 0;
    for (const char *line = text; line < e; ) {
        const char *next = memchr(line, '\n', (size_t)(e - line));
        const char *le = next ? next : e;
        const char *p = skip_space(line, le);
        if (in_boss_lines) {   /* boss_lines = [ over several lines, one line each */
            if (p < le && *p == ']') in_boss_lines = 0;
            else if (p < le && *p == '"' && c->boss_lines < 4)
                read_string(p, le, c->boss_line[c->boss_lines++], ACR_GEN1_CUSTOM_SAY);
        } else if (in_pages) {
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
                else if (!strcmp(key, "against")) read_string(p, le, c->against, sizeof c->against);
                else if (!strcmp(key, "layout")) read_string(p, le, c->layout, sizeof c->layout);
                else if (!strcmp(key, "reward")) c->reward = (int32_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "map")) c->map = (int16_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "start")) c->start = (uint8_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "fence")) { long v = strtol(p, NULL, 10); c->fence = v < 0 ? 0 : v > 60000 ? 60000 : (int32_t)v; }
                else if (!strcmp(key, "intro")) {
                    char w[16];
                    read_string(p, le, w, sizeof w);
                    if (!strcmp(w, "drop")) c->drop_intro = 1;
                    else if (!strcmp(w, "squad")) c->squad_intro = 1;
                    else if (!strcmp(w, "battle")) c->battle_intro = ACR_GEN1_INTRO_BATTLE;
                    else if (!strcmp(w, "recon")) c->battle_intro = ACR_GEN1_INTRO_RECON;
                    else if (!strcmp(w, "insert")) c->battle_intro = ACR_GEN1_INTRO_INSERT;
                    else if (!strcmp(w, "rival")) c->battle_intro = ACR_GEN1_INTRO_RIVAL;
                    else if (!strcmp(w, "none")) c->battle_intro = ACR_GEN1_INTRO_NONE;
                    else {
                        say_err(err, err_size, "intro must be \"squad\", \"drop\", \"battle\", \"recon\", \"insert\", \"rival\" or \"none\"", w);
                        return 0;
                    }
                }
                else if (!strcmp(key, "fog")) {   /* fog = [start, end], world units from the eye */
                    char *q;
                    if (*p == '[') ++p;
                    const long a = strtol(p, &q, 10);
                    while (q < le && (*q == ',' || *q == ' ')) ++q;
                    const long z = strtol(q, NULL, 10);
                    if (a < 500 || z <= a || z > 200000) { say_err(err, err_size, "fog needs [start, end], 500 <= start < end", ""); return 0; }
                    c->fog_start = (int32_t)a; c->fog_end = (int32_t)z;
                }
                else if (!strcmp(key, "dust")) c->dust = !strncmp(p, "true", 4);
                else if (!strcmp(key, "training")) c->training = !strncmp(p, "true", 4);
                else if (!strcmp(key, "music")) {
                    const long v = strtol(p, NULL, 10);
                    if (v < 0 || v > 63) { say_err(err, err_size, "music must be an XA song, 0-63", c->id); return 0; }
                    c->music = (int16_t)v;
                }
                else if (!strcmp(key, "squad_ap") || !strcmp(key, "squad_damage")) {
                    long v = strtol(p, NULL, 10);
                    v = v < 1 ? 1 : v > 200 ? 200 : v;
                    if (key[6] == 'a') c->squad_ap = (uint8_t)v;
                    else c->squad_damage = (uint8_t)v;
                }
                else if (!strcmp(key, "enemy_damage") || !strcmp(key, "enemy_impact")) {
                    long v = strtol(p, NULL, 10);
                    v = v < 1 ? 1 : v > 200 ? 200 : v;
                    if (key[6] == 'd') c->enemy_damage = (uint8_t)v;
                    else c->enemy_impact = (uint8_t)v;
                }
                else if (!strcmp(key, "enemy_reach")) {
                    long v = strtol(p, NULL, 10);
                    c->enemy_reach = (uint8_t)(v < 100 ? 100 : v > 250 ? 250 : v);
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
                    int v[ACR_GEN1_PLACEMENTS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_PLACEMENTS);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4) acr_gen1_pset_add(&c->leave_out, v[i]);
                }
                else if (!strcmp(key, "wrecked")) {
                    int v[ACR_GEN1_PLACEMENTS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_PLACEMENTS);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4) acr_gen1_pset_add(&c->wrecked, v[i]);
                }
                else if (!strcmp(key, "ai")) {
                    char v[12] = "";
                    read_string(p, le, v, sizeof v);
                    if (strcmp(v, "disc") && strcmp(v, "ours") && strcmp(v, "classic")) {
                        say_err(err, err_size, "ai must be \"ours\", \"classic\" or \"disc\"", c->id);
                        return 0;
                    }
                    c->disc_ai = !strcmp(v, "disc");
                    c->classic_ai = !strcmp(v, "classic");
                }
                else if (!strcmp(key, "unit")) {
                    /* unit = ["50:3", x, y, z, facing, ap] */
                    char id[16] = "";
                    const char *q = p < le && *p == '[' ? skip_space(p + 1, le) : p;
                    q = read_string(q, le, id, sizeof id);
                    int um = 0, ut = 0;
                    int v[5] = { 0, 0, 0, 0, 0 };
                    const char *r = q;
                    const int n = read_numbers_on(&r, le, v, 5);
                    if (!acr_gen1_roster_parse_id(id, &um, &ut) || n < 3 || c->adds >= ACR_GEN1_CUSTOM_ADDS) {
                        say_err(err, err_size, "unit must be [\"map:type\", x, y, z, facing, ap] (at most 14 with add)", c->id);
                        return 0;
                    }
                    c->add[c->adds].record = 0;
                    c->add[c->adds].src = 2;
                    c->add[c->adds].umap = (uint8_t)um;
                    c->add[c->adds].utype = (uint8_t)ut;
                    c->add[c->adds].x = v[0];
                    c->add[c->adds].y = v[1];
                    c->add[c->adds].z = v[2];
                    c->add[c->adds].facing = (uint16_t)(v[3] & 4095);
                    c->add[c->adds].ap = v[4] > 0 ? v[4] : 0;
                    ++c->adds;
                }
                else if (!strcmp(key, "add_from")) c->add_from = (int16_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "add_from2")) c->add_from2 = (int16_t)strtol(p, NULL, 10);
                else if (!strcmp(key, "trigger")) {
                    /* trigger = ["WHEN", a, b, c, d, "DO", list... or "text"] */
                    if (c->trigs >= ACR_GEN1_CUSTOM_TRIGGERS) { say_err(err, err_size, "at most 8 trigger lines", c->id); return 0; }
                    char tok[2][16] = { "", "" };
                    int nums[2][16], nn[2] = { 0, 0 }, ns = 0;
                    char text[ACR_GEN1_CUSTOM_SAY] = "";
                    const char *q = p < le && *p == '[' ? p + 1 : le;
                    while (q < le && *q != ']') {
                        if (*q == '"') {
                            char t[ACR_GEN1_CUSTOM_SAY];
                            q = read_string(q, le, t, sizeof t);
                            if (ns < 2) snprintf(tok[ns++], sizeof tok[0], "%.15s", t);
                            else snprintf(text, sizeof text, "%s", t);
                        } else if ((*q >= '0' && *q <= '9') || *q == '-') {
                            char *z;
                            const long v = strtol(q, &z, 10);
                            if (ns >= 1 && nn[ns - 1] < 16) nums[ns - 1][nn[ns - 1]++] = (int)v;
                            q = z > q ? z : q + 1;   /* a "-" with no number: step over it (it used to loop for ever) */
                        } else ++q;
                    }
                    static const char *const k_when[] = { "area", "time", "clear", "after", "destroyed", "key", "lesson", "boss", "call" };
                    static const char *const k_do[] = { "spawn", "say", "win", "fail", "open" };
                    int w = -1, d = -1;
                    for (int i = 0; i < 9; ++i) if (!strcmp(tok[0], k_when[i])) w = i;
                    for (int i = 0; i < 5; ++i) if (!strcmp(tok[1], k_do[i])) d = i;
                    const int t = c->trigs;
                    if (w < 0 || d < 0 || (w == ACR_GEN1_TRIG_AREA && nn[0] < 4) || (w == ACR_GEN1_TRIG_AFTER && (nn[0] < 2 || nums[0][1] < 1 || nums[0][1] > t))
                        || (d == ACR_GEN1_TRIG_SAY && !text[0]) || ((d == ACR_GEN1_TRIG_SPAWN || d == ACR_GEN1_TRIG_OPEN) && !nn[1])
                        || (w == ACR_GEN1_TRIG_KEY && (nn[0] < 1 || nums[0][0] < 1 || nums[0][0] > ACR_GEN1_CUSTOM_KEYS))
                        || (w == ACR_GEN1_TRIG_LESSON && (nn[0] < 1 || nums[0][0] < 1 || nums[0][0] > ACR_GEN1_CUSTOM_LESSONS))
                        || (w == ACR_GEN1_TRIG_BOSS && (nn[0] < 1 || nums[0][0] < 2 || nums[0][0] > 3))
                        || (w == ACR_GEN1_TRIG_CALL && (nn[0] < 1 || nums[0][0] < 1 || nums[0][0] > ACR_GEN1_BOSS_CALLS))) {
                        say_err(err, err_size, "trigger must be [\"area|time|clear|after|destroyed|key|lesson|boss|call\", a, b, c, d, \"spawn|say|win|fail|open\", ...]", c->id);
                        return 0;
                    }
                    c->trig[t].when = (uint8_t)w;
                    c->trig[t].act = (uint8_t)d;
                    for (int i = 0; i < 4; ++i) c->trig[t].v[i] = i < nn[0] ? nums[0][i] : 0;
                    if (w == ACR_GEN1_TRIG_AREA) {   /* corners in any order */
                        if (c->trig[t].v[0] > c->trig[t].v[2]) { const int32_t x = c->trig[t].v[0]; c->trig[t].v[0] = c->trig[t].v[2]; c->trig[t].v[2] = x; }
                        if (c->trig[t].v[1] > c->trig[t].v[3]) { const int32_t x = c->trig[t].v[1]; c->trig[t].v[1] = c->trig[t].v[3]; c->trig[t].v[3] = x; }
                    }
                    c->trig[t].n = 0;
                    for (int i = 0; i < nn[1] && c->trig[t].n < 12; ++i)
                        if (d == ACR_GEN1_TRIG_OPEN ? nums[1][i] >= 0 && nums[1][i] < 4096 : nums[1][i] >= 4 && nums[1][i] < ACR_GEN1_PLACEMENTS)
                            c->trig[t].list[c->trig[t].n++] = (int16_t)nums[1][i];
                    snprintf(c->trig[t].say, sizeof c->trig[t].say, "%s", text);
                    ++c->trigs;
                }
                else if (!strcmp(key, "key")) {
                    int v[3] = { 0, 0, 0 };
                    if (read_numbers(&p, le, v, 3) < 3) { say_err(err, err_size, "key must be [x, y, z]", c->id); return 0; }
                    if (c->keys >= ACR_GEN1_CUSTOM_KEYS) { say_err(err, err_size, "at most 4 key lines", c->id); return 0; }
                    for (int i = 0; i < 3; ++i) c->key[c->keys][i] = v[i];
                    ++c->keys;
                }
                else if (!strcmp(key, "lock")) {
                    int v[ACR_GEN1_CUSTOM_LOCKS];
                    const int got = read_numbers(&p, le, v, ACR_GEN1_CUSTOM_LOCKS);
                    for (int i = 0; i < got && c->locks < ACR_GEN1_CUSTOM_LOCKS; ++i)
                        if (v[i] >= 0 && v[i] < 4096) c->lock[c->locks++] = (int16_t)v[i];
                }
                else if (!strcmp(key, "perimeter")) {
                    int v[6] = { 0, 0, 0, 0, -32000, 32000 };
                    const int got = read_numbers(&p, le, v, 6);
                    if (got != 4 && got != 6) { say_err(err, err_size, "perimeter must be [x0, z0, x1, z1] or [x0, z0, x1, z1, top, bottom]", c->id); return 0; }
                    if (c->perims >= ACR_GEN1_MISSION_PERIMS) { say_err(err, err_size, "at most 5 perimeter lines", c->id); return 0; }
                    int32_t *q = c->perim[c->perims++];
                    q[0] = v[0] < v[2] ? v[0] : v[2]; q[2] = v[0] < v[2] ? v[2] : v[0];
                    q[1] = v[1] < v[3] ? v[1] : v[3]; q[3] = v[1] < v[3] ? v[3] : v[1];
                    q[4] = v[4] < v[5] ? v[4] : v[5]; q[5] = v[4] < v[5] ? v[5] : v[4];
                }
                else if (!strcmp(key, "start_at")) {
                    int v[4] = { 0, 0, 0, 0 };
                    if (read_numbers(&p, le, v, 4) < 3) { say_err(err, err_size, "start_at must be [x, y, z, facing]", c->id); return 0; }
                    for (int i = 0; i < 4; ++i) c->start_at[i] = v[i];
                    c->start_at[3] &= 4095;
                    c->start_on = 1;
                }
                else if (!strcmp(key, "side_b_at")) {
                    int v[4] = { 0, 0, 0, 0 };
                    if (read_numbers(&p, le, v, 4) < 3) { say_err(err, err_size, "side_b_at must be [x, y, z, facing]", c->id); return 0; }
                    for (int i = 0; i < 4; ++i) c->side_b_at[i] = v[i];
                    c->side_b_at[3] &= 4095;
                    c->side_b_on = 1;
                }
                else if (!strcmp(key, "capture")) {
                    int v[3] = { 0, 0, 0 };
                    if (read_numbers(&p, le, v, 3) < 3 || v[2] <= 0) { say_err(err, err_size, "capture must be [x, z, radius]", c->id); return 0; }
                    for (int i = 0; i < 3; ++i) c->capture[i] = v[i];
                    c->capture_on = 1;
                }
                else if (!strcmp(key, "uplink")) {
                    /* uplink = [x, z, radius, seconds] */
                    int v[4] = { 0, 0, 0, 0 };
                    if (read_numbers(&p, le, v, 4) < 4 || v[2] < 500 || v[2] > 20000 || v[3] < 10 || v[3] > 1800) {
                        say_err(err, err_size, "uplink must be [x, z, radius 500-20000, seconds 10-1800]", c->id);
                        return 0;
                    }
                    for (int i = 0; i < 4; ++i) c->uplink[i] = v[i];
                    c->uplink_on = 1;
                }
                else if (!strcmp(key, "needs")) {
                    /* needs = ["C36", ...] */
                    const char *q = p < le && *p == '[' ? p + 1 : le;
                    c->needs = 0;
                    while (q < le && *q != ']') {
                        if (*q == '"') {
                            if (c->needs >= ACR_GEN1_MISSION_NEEDS) { say_err(err, err_size, "needs takes up to 4 missions", c->id); return 0; }
                            q = read_string(q, le, c->need[c->needs], sizeof c->need[0]);
                            if (c->need[c->needs][0]) ++c->needs;
                        } else ++q;
                    }
                }
                else if (!strcmp(key, "step")) { const long v = strtol(p, NULL, 10); c->step = (int16_t)(v < 0 ? 0 : v > 999 ? 999 : v); }
                else if (!strcmp(key, "par")) {
                    /* par = "3:00": the time a sortie is graded against (docs/missions/GRADES.md) */
                    char t[16];
                    read_string(p, le, t, sizeof t);
                    char *q;
                    const long m = strtol(t, &q, 10);
                    const long s = *q == ':' ? strtol(q + 1, NULL, 10) : 0;
                    if (m >= 0 && s >= 0 && s < 60 && m * 60 + s > 0 && m * 60 + s < 3600) c->par_s = (int16_t)(m * 60 + s);
                }
                else if (!strcmp(key, "hidden")) {
                    /* hidden = ["ap 80", "sweep"]: up to 3 hidden bonus objectives */
                    const char *q = p < le && *p == '[' ? p + 1 : le;
                    c->hiddens = 0;
                    while (q < le && *q != ']') {
                        if (*q == '"') {
                            char t[24];
                            q = read_string(q, le, t, sizeof t);
                            if (c->hiddens >= 3) { say_err(err, err_size, "hidden takes up to 3 objectives", c->id); return 0; }
                            if (!acr_gen1_hidden_parse(t, &c->hidden[c->hiddens])) {
                                say_err(err, err_size, "hidden: use ap N, time N, sweep, ammo N, kills N or flawless", c->id);
                                return 0;
                            }
                            ++c->hiddens;
                        } else ++q;
                    }
                }
                else if (!strcmp(key, "kill_pay")) { const long v = strtol(p, NULL, 10); c->kill_pay = v < 0 ? 0 : v > 100000 ? 100000 : (int32_t)v; }
                else if (!strcmp(key, "allies") || !strcmp(key, "defend") || !strcmp(key, "later") || !strcmp(key, "wave")) {
                    int v[ACR_GEN1_PLACEMENTS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_PLACEMENTS);
                    acr_gen1_pset bits = { { 0, 0 } };
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4) acr_gen1_pset_add(&bits, v[i]);
                    if (key[0] == 'a') acr_gen1_pset_or(&c->allies, bits);
                    else if (key[0] == 'd') acr_gen1_pset_or(&c->defend, bits);
                    else if (key[0] == 'l') acr_gen1_pset_or(&c->later, bits);
                    else {
                        if (c->waves >= ACR_GEN1_CUSTOM_WAVES || !acr_gen1_pset_any(bits)) {
                            say_err(err, err_size, "wave must list placements (at most 4 waves)", c->id);
                            return 0;
                        }
                        c->wave[c->waves++] = bits;
                    }
                }
                else if (!strcmp(key, "break_sections") || !strcmp(key, "keep_sections")) {
                    int v[ACR_GEN1_CUSTOM_BREAKS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_CUSTOM_BREAKS);
                    for (int i = 0; i < n; ++i) {
                        /* (the key can come twice: never past the list) */
                        if (key[0] == 'b') { if (c->break_secs < ACR_GEN1_CUSTOM_BREAKS) c->break_sec[c->break_secs++] = (int16_t)v[i]; }
                        else if (c->keep_secs < ACR_GEN1_CUSTOM_BREAKS) c->keep_sec[c->keep_secs++] = (int16_t)v[i];
                    }
                }
                else if (!strcmp(key, "add") || !strcmp(key, "add2")) {
                    int v[6] = { 0, 0, 0, 0, 0, 0 };
                    const int n = read_numbers(&p, le, v, 6);
                    if (n < 4 || v[0] < 4 || v[0] > 63 || c->adds >= ACR_GEN1_CUSTOM_ADDS) {
                        say_err(err, err_size, "add must be [placement, x, y, z, facing] (at most 14)", c->id);
                        return 0;
                    }
                    c->add[c->adds].record = (uint8_t)v[0];
                    c->add[c->adds].src = key[3] == '2';
                    c->add[c->adds].x = v[1];
                    c->add[c->adds].y = v[2];
                    c->add[c->adds].z = v[3];
                    c->add[c->adds].facing = (uint16_t)(v[4] & 4095);
                    c->add[c->adds].ap = v[5] > 0 ? v[5] : 0;
                    ++c->adds;
                }
                else if (!strcmp(key, "boss_card") || !strcmp(key, "boss_paint")) {
                    int v[16];
                    const int want = key[5] == 'c' ? 13 : 12;
                    const int n = read_numbers(&p, le, v, 16);
                    if (n != want) {
                        say_err(err, err_size, want == 13 ? "boss_card needs the card's 13 build bytes"
                                                          : "boss_paint needs 12 numbers (4 colours x RGB)", c->id);
                        return 0;
                    }
                    for (int i = 0; i < n; ++i) {
                        const int x = v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i];
                        if (want == 13) c->boss_card[i] = (uint8_t)x;
                        else c->boss_paint[i] = (uint8_t)(x > 63 ? 63 : x);
                    }
                    if (want == 13) c->have_boss_card = 1;
                    else c->have_boss_paint = 1;
                }
                else if (!strcmp(key, "boss_ap") || !strcmp(key, "boss_damage")) {
                    const long v = strtol(p, NULL, 10);
                    if (v < 10 || v > 2000) { say_err(err, err_size, "boss_ap / boss_damage must be a percent, 10-2000", c->id); return 0; }
                    if (key[5] == 'a') c->boss_ap = (uint16_t)v;
                    else c->boss_damage = (uint16_t)v;
                }
                else if (!strcmp(key, "boss_music")) {
                    const long v = strtol(p, NULL, 10);
                    if (v < -1 || v > 63) { say_err(err, err_size, "boss_music must be an XA song, 0-63", c->id); return 0; }
                    c->boss_music = (int16_t)v;
                }
                else if (!strcmp(key, "boss_lines")) {
                    if (*p == '[') p = skip_space(p + 1, le);
                    c->boss_lines = 0;
                    while (p < le && *p == '"' && c->boss_lines < 4) {
                        p = skip_space(read_string(p, le, c->boss_line[c->boss_lines++], ACR_GEN1_CUSTOM_SAY), le);
                        if (p < le && *p == ',') p = skip_space(p + 1, le);
                    }
                    in_boss_lines = !(p < le && *p == ']');
                }
                else if (!strcmp(key, "squad_card") || !strcmp(key, "squad_paint") || !strcmp(key, "ally_paint")) {
                    int v[16];
                    const int want = key[6] == 'c' ? 13 : 12;
                    const int n = read_numbers(&p, le, v, 16);
                    if (n != want) {
                        say_err(err, err_size, want == 13 ? "squad_card needs the card's 13 build bytes"
                                                          : "squad_paint needs 12 numbers (4 colours x RGB)", c->id);
                        return 0;
                    }
                    for (int i = 0; i < n; ++i) {
                        const int x = v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i];
                        if (want == 13) c->squad_card[i] = (uint8_t)x;
                        else if (key[0] == 'a') c->ally_paint[i] = (uint8_t)(x > 63 ? 63 : x);
                        else c->squad_paint[i] = (uint8_t)(x > 63 ? 63 : x);
                    }
                    if (want == 13) c->have_card = 1;
                    else if (key[0] == 'a') c->have_ally_paint = 1;
                    else c->have_paint = 1;
                }
                else if (!strcmp(key, "squad")) {
                    if (c->squad >= ACR_GEN1_MISSION_SQUAD || *p != '[') {
                        say_err(err, err_size, "squad must be [\"AC\", \"PILOT\", hand, back_right, x, y, z, facing, \"PRESET\"] (at most 3)", c->id);
                        return 0;
                    }
                    acr_gen1_custom_member *m = &c->member[c->squad];
                    p = skip_space(p + 1, le);
                    p = skip_space(read_string(p, le, m->ac, sizeof m->ac), le);
                    if (p < le && *p == ',') p = skip_space(p + 1, le);
                    p = skip_space(read_string(p, le, m->pilot, sizeof m->pilot), le);
                    long v[6] = { 0, 0, 0, 0, 0, 0 };
                    int n = 0;
                    while (p < le && *p != '"' && *p != ']') {
                        if ((*p >= '0' && *p <= '9') || *p == '-') {
                            char *q;
                            const long x = strtol(p, &q, 10);
                            if (n < 6) v[n++] = x;
                            p = q > p ? q : p + 1;   /* a "-" with no number after it: step over it (it used to loop for ever) */
                        } else ++p;
                    }
                    char preset[16] = "BALANCED";
                    if (p < le && *p == '"') read_string(p, le, preset, sizeof preset);
                    m->ai = 0;
                    for (int k = 1; k < ACR_GEN1_AI_PRESETS; ++k)
                        if (!strcmp(preset, acr_gen1_ai_preset_name(k))) m->ai = (uint8_t)k;
                    if (!m->ac[0] || !m->pilot[0] || n < 5 || !m->ai) {
                        say_err(err, err_size, "squad must be [\"AC\", \"PILOT\", hand, back_right, x, y, z, facing, \"PRESET\"]", m->ac);
                        return 0;
                    }
                    m->hand = (uint8_t)(v[0] < 0 || v[0] > 255 ? 255 : v[0]);
                    m->back_r = (uint8_t)(v[1] < 0 || v[1] > 255 ? 255 : v[1]);
                    m->x = (int32_t)v[2]; m->y = (int32_t)v[3]; m->z = (int32_t)v[4];
                    m->facing = (uint16_t)(v[5] & 4095);
                    ++c->squad;
                }
                else if (!strcmp(key, "ac_unit") || !strcmp(key, "boss")) {
                    /* ac_unit = ["AC", "PILOT", hand, back_right, x, y, z, facing, "TACTIC", group];
                     * boss = ["AC", "PILOT", hand, back_right, x, y, z, facing, "PATTERN"] */
                    const int is_boss = key[0] == 'b';
                    const char *bad = is_boss ? "boss must be [\"AC\", \"PILOT\", hand, back_right, x, y, z, facing, \"PATTERN\"] (one)"
                                              : "ac_unit must be [\"AC\", \"PILOT\", hand, back_right, x, y, z, facing, \"TACTIC\", group]"
                                                " (at most 10, and 14 with add and unit)";
                    if (c->acus >= ACR_GEN1_CUSTOM_ACUS || c->adds >= ACR_GEN1_CUSTOM_ADDS || *p != '[' || (is_boss && c->boss)) {
                        say_err(err, err_size, bad, c->id);
                        return 0;
                    }
                    const int a = c->acus;
                    p = skip_space(p + 1, le);
                    p = skip_space(read_string(p, le, c->acu[a].ac, sizeof c->acu[a].ac), le);
                    if (p < le && *p == ',') p = skip_space(p + 1, le);
                    p = skip_space(read_string(p, le, c->acu[a].pilot, sizeof c->acu[a].pilot), le);
                    long v[6] = { 0, 0, 0, 0, 0, 0 };
                    int n = 0;
                    while (p < le && *p != '"' && *p != ']') {
                        if ((*p >= '0' && *p <= '9') || *p == '-') {
                            char *q;
                            const long x = strtol(p, &q, 10);
                            if (n < 6) v[n++] = x;
                            p = q > p ? q : p + 1;   /* a "-" with no number after it: step over it (it used to loop for ever) */
                        } else ++p;
                    }
                    char tactic[16] = "BALANCED";
                    if (p < le && *p == '"') p = read_string(p, le, tactic, sizeof tactic);
                    long group = 0;
                    while (p < le && *p != ']' && !(*p >= '0' && *p <= '9')) ++p;
                    if (p < le && *p >= '0' && *p <= '9') group = strtol(p, NULL, 10);
                    const int pat = is_boss ? acr_gen1_boss_pattern(tactic) : 0;
                    const int t = is_boss ? ACR_GEN1_ACU_BALANCED : acr_gen1_acu_tactic(tactic);
                    if (is_boss) group = 0;
                    if (!c->acu[a].ac[0] || n < 5 || t < 0 || pat < 0 || group < 0 || group > 9) {
                        say_err(err, err_size, pat < 0 ? "boss pattern must be STORM, PHANTOM, BASTION, HAWK, CYCLONE, WARDEN or REVENANT"
                                               : t < 0 ? "ac_unit tactic must be BALANCED, RUSH, SNIPER, FLANK or COVER" : bad,
                                c->acu[a].ac);
                        return 0;
                    }
                    if (is_boss) { c->boss = (uint8_t)(a + 1); c->boss_pattern = (uint8_t)pat; }
                    c->acu[a].hand = (uint8_t)(v[0] < 0 || v[0] > 255 ? 255 : v[0]);
                    c->acu[a].back_r = (uint8_t)(v[1] < 0 || v[1] > 255 ? 255 : v[1]);
                    c->acu[a].tactic = (uint8_t)t;
                    c->acu[a].group = (uint8_t)group;
                    c->add[c->adds].record = 0;
                    c->add[c->adds].src = ACR_GEN1_CUSTOM_ADD_ACU;
                    c->add[c->adds].umap = (uint8_t)a;
                    c->add[c->adds].utype = 0;
                    c->add[c->adds].x = (int32_t)v[2];
                    c->add[c->adds].y = (int32_t)v[3];
                    c->add[c->adds].z = (int32_t)v[4];
                    c->add[c->adds].facing = (uint16_t)(v[5] & 4095);
                    c->add[c->adds].ap = 0;
                    ++c->adds;
                    ++c->acus;
                }
                else if (!strcmp(key, "win")) {
                    char w[24];
                    read_string(p, le, w, sizeof w);
                    have_win = 1;
                    if (!strcmp(w, "destroy all")) c->win = ACR_GEN1_CUSTOM_WIN_ALL;
                    else if (!strcmp(w, "destroy targets")) c->win = ACR_GEN1_CUSTOM_WIN_TARGETS;
                    else if (!strcmp(w, "uplink")) c->win = ACR_GEN1_CUSTOM_WIN_UPLINK;
                    else { say_err(err, err_size, "win must be \"destroy all\", \"destroy targets\" or \"uplink\"", w); return 0; }
                }
                else if (!strcmp(key, "targets")) {
                    int v[ACR_GEN1_CUSTOM_TARGETS];
                    const int n = read_numbers(&p, le, v, ACR_GEN1_CUSTOM_TARGETS);
                    for (int i = 0; i < n; ++i)
                        if (v[i] >= 4 && v[i] < ACR_GEN1_PLACEMENTS && c->targets < ACR_GEN1_CUSTOM_TARGETS)   /* (the key can come twice) */
                            c->target[c->targets++] = (uint8_t)v[i];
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
    for (int t = 0; t < c->trigs; ++t)
        if (c->trig[t].when == ACR_GEN1_TRIG_KEY && c->trig[t].v[0] > c->keys) {
            say_err(err, err_size, "a \"key\" trigger names a key line the file doesn't have", c->id);
            return 0;
        }
    if (!acr_gen1_mission_own_map_ok(c->map)) {
        say_err(err, err_size, "map must be a mission map (Master of Arena 0-19, Project Phantasma 50-66, Armored Core 101-160, our own 170-209)", c->id);
        return 0;
    }
    /* Project Phantasma's maps have no disc mission ACR can play (their units'
     * rules aren't read): no layout, every own placement left out; the enemies
     * come from `add` (Master of Arena units at our spots) and `squad`. */
    if (!c->layout[0]) snprintf(c->layout, sizeof c->layout, c->map >= 20 ? "none" : "MOA-%02d", c->map);
    if (c->map >= 20 && strcmp(c->layout, "none")) {
        say_err(err, err_size, "a Project Phantasma map takes no layout (layout = \"none\")", c->layout);
        return 0;
    }
    if (c->map >= 20 && !c->adds && !c->squad) {
        say_err(err, err_size, "layout \"none\" needs enemies: add or squad", c->id);
        return 0;
    }
    if (strcmp(c->layout, "none") && (strncmp(c->layout, "MOA-", 4) || atoi(c->layout + 4) != c->map)) {
        say_err(err, err_size, "layout must be the same map's Master of Arena mission", c->layout);
        return 0;
    }
    if (!have_win) { say_err(err, err_size, "no win", c->id); return 0; }
    for (int k = 0; k < c->adds; ++k) {
        if (c->add[k].src == ACR_GEN1_CUSTOM_ADD_ACU) continue;   /* ac_unit: the card's build */
        if (c->add[k].src == 2) {
            if (!acr_gen1_roster_find(c->add[k].umap, c->add[k].utype)) {
                say_err(err, err_size, "unit: no such unit in the roster (map:type as its disc places it)", c->id);
                return 0;
            }
            continue;
        }
        const int from = c->add[k].src ? c->add_from2 : c->add_from;
        /* Any disc's mission map; Phantasma's and Armored Core's units only
         * move under our enemy AI (they have no disc kind here). */
        if (!(from >= 0 && from < 20) && (c->disc_ai || !acr_gen1_roster_map_known(from))) {
            say_err(err, err_size, c->add[k].src ? "add2 needs add_from2, a mission map (0-19, or 50-66 / 101-160 with our AI)"
                                                  : "add needs add_from, a mission map (0-19, or 50-66 / 101-160 with our AI)", c->id);
            return 0;
        }
    }
    if (c->acus > (c->boss ? 1 : 0) && !c->have_card) { say_err(err, err_size, "ac_unit needs squad_card", c->id); return 0; }
    if (c->boss && !c->have_card && !c->have_boss_card) { say_err(err, err_size, "boss needs boss_card (or squad_card)", c->id); return 0; }
    if (c->squad && !c->have_card) { say_err(err, err_size, "squad needs squad_card", c->id); return 0; }
    if (c->win == ACR_GEN1_CUSTOM_WIN_UPLINK && !c->uplink_on) {
        say_err(err, err_size, "win is \"uplink\" but there is no uplink line", c->id);
        return 0;
    }
    if (c->win == ACR_GEN1_CUSTOM_WIN_TARGETS && !c->targets) {
        say_err(err, err_size, "win is \"destroy targets\" but there are no targets", c->id);
        return 0;
    }
    return 1;
}

/* A trigger's seconds, 0 s to 10 h (any larger number overflowed the tick count). */
static int32_t trig_secs(int32_t s) { return s < 0 ? 0 : s > 36000 ? 36000 : s; }

/* Adds formatted text at buf + o and returns the new length. Once the text
 * no longer fits it adds nothing more and keeps returning a length past the
 * end, so the caller's one check at the end still sees it. (Before the
 * 2026-12-17 audit each piece was added with "size - o": after the first
 * piece that didn't fit, that went negative and the next one wrote past the
 * buffer.) */
#if defined(__GNUC__)
__attribute__((format(printf, 4, 5)))
#endif
static int app(char *buf, size_t size, int o, const char *fmt, ...) {
    if (o < 0 || (size_t)o >= size) return (int)size;
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(buf + o, size - (size_t)o, fmt, ap);
    va_end(ap);
    return n < 0 ? (int)size : o + n;
}

int acr_gen1_custom_spec(const acr_gen1_custom *c, const char *base, size_t base_len, acr_gen1_mspec *out,
                         char *err, size_t err_size) {
    /* The layout's spec: its units' kinds and the player's drop. */
    acr_gen1_mspec *layout = malloc(sizeof *layout);
    if (!layout) return 0;
    const int none = !strcmp(c->layout, "none");
    if (none) memset(layout, 0, sizeof *layout);   /* no units of the map's own; the stage's start */
    else if (!base || !acr_gen1_mspec_parse(base, base_len, layout, err, err_size)) {
        if (!base) say_err(err, err_size, "no built-in spec for the layout", c->layout);
        free(layout);
        return 0;
    }
    /* The file's own rules, as spec events: the clock from the moment the
     * player gets the controls (a failure at 0, as MoA's clocks), and the
     * win. COM line 153 is the disc's "objective complete" line (box 200),
     * as MoA's wins say it. */
    static char json[16384];   /* 4096 before 2026-12-12 (up to 46 added units now) */
    int o = snprintf(json, sizeof json,
                     "{\"format\":\"acg1-mission-spec/1\",\"game\":\"acr\",\"slot\":%d,\"name\":\"%s\","
                     "\"detail\":\"full\",\"player\":{\"start\":{\"placement\":%d}},\"events\":[",
                     c->map, c->id, c->start);
    if (c->time_ticks)
        o = app(json, sizeof json, o,
                      "{\"id\":\"clock\",\"when\":{\"ticks_after_control\":0},\"once\":true,"
                      "\"do\":[{\"start_timer\":{\"ticks\":%u,\"code\":256}}]},", (unsigned)c->time_ticks);
    /* Breakable sections broken from the start (C3: map 4's crater). */
    if (c->break_secs || c->keep_secs) {
        o = app(json, sizeof json, o,
                      "{\"id\":\"broken\",\"when\":{\"ticks_after_load\":0},\"once\":true,\"do\":[{\"break_sections\":[");
        for (int i = 0; i < c->break_secs; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->break_sec[i]);
        o = app(json, sizeof json, o, "]},{\"harden\":[");
        for (int i = 0; i < c->keep_secs; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->keep_sec[i]);
        o = app(json, sizeof json, o, "]}]},");
    }
    /* Waves: each once no enemy is left on the field (and after the wave
     * before it), 2 s into the fight at the earliest. COM line 151 ("enemy
     * reinforcements approaching" on the disc's list `guess`: the line MoA
     * missions say as their late units come) is not used: the radar shows
     * them. */
    for (int w = 0; w < c->waves; ++w) {
        o = app(json, sizeof json, o, "{\"id\":\"wave%d\",\"when\":{\"all\":[", w);
        if (w) o = app(json, sizeof json, o, "{\"after_event\":\"wave%d\"},", w - 1);
        else o = app(json, sizeof json, o, "{\"ticks_after_control\":44},");
        o = app(json, sizeof json, o, "{\"field_left_le\":0}]},\"once\":true,\"do\":[{\"spawn\":[");
        int first = 1;
        for (int n = 4; n < ACR_GEN1_PLACEMENTS; ++n)
            if (acr_gen1_pset_has(&c->wave[w], n)) { o = app(json, sizeof json, o, "%s%d", first ? "" : ",", n); first = 0; }
        o = app(json, sizeof json, o, "]}]},");
    }
    /* What you defend: any one of them down fails the mission. */
    if (acr_gen1_pset_any(c->defend)) {
        o = app(json, sizeof json, o, "{\"id\":\"lost\",\"when\":{\"any\":[");
        int first = 1;
        for (int n = 4; n < ACR_GEN1_PLACEMENTS; ++n)
            if (acr_gen1_pset_has(&c->defend, n)) {
                o = app(json, sizeof json, o, "%s{\"destroyed\":[%d]}", first ? "" : ",", n);
                first = 0;
            }
        o = app(json, sizeof json, o,
                      "]},\"once\":true,\"do\":[{\"stop_timer\":true},{\"end\":\"failed\"}]},");
    }
    /* Keys and locked doors (mission builder): doors locked at load, each
     * key an event of its own ("k0"..) that sets flag "key<n>" (main.c
     * stops drawing it; "key" triggers wait for it). */
    if (c->locks) {
        o = app(json, sizeof json, o, "{\"id\":\"locks\",\"when\":{\"ticks_after_load\":0},\"once\":true,"
                      "\"do\":[{\"lock\":{\"message\":%d,\"sections\":[", ACR_GEN1_CUSTOM_LINE_LOCKED);
        for (int i = 0; i < c->locks; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->lock[i]);
        o = app(json, sizeof json, o, "]}}]},");
    }
    for (int k = 0; k < c->keys; ++k)
        o = app(json, sizeof json, o,
                      "{\"id\":\"k%d\",\"when\":{\"player_near\":{\"x\":%d,\"z\":%d,\"r\":%d}},\"once\":true,"
                      "\"do\":[{\"set_flag\":\"key%d\"},{\"message\":%d,\"box\":0}]},",
                      k, (int)c->key[k][0], (int)c->key[k][2], ACR_GEN1_CUSTOM_KEY_REACH, k, ACR_GEN1_CUSTOM_LINE_KEY);
    /* The file's triggers (mission builder): one event each, "t0".. */
    for (int t = 0; t < c->trigs; ++t) {
        const int32_t *v = c->trig[t].v;
        o = app(json, sizeof json, o, "{\"id\":\"t%d\",\"when\":", t);
        switch (c->trig[t].when) {
        case ACR_GEN1_TRIG_AREA:
            o = app(json, sizeof json, o, "{\"player_in_area\":{\"x0\":%d,\"z0\":%d,\"x1\":%d,\"z1\":%d}}",
                          (int)v[0], (int)v[1], (int)v[2], (int)v[3]);
            break;
        case ACR_GEN1_TRIG_TIME:
            o = app(json, sizeof json, o, "{\"ticks_after_control\":%d}", (int)(trig_secs(v[0]) * ACR_GEN1_CUSTOM_TICKS_PER_S));
            break;
        case ACR_GEN1_TRIG_CLEAR:
            o = app(json, sizeof json, o, "{\"all\":[{\"ticks_after_control\":44},{\"field_left_le\":0}]}");
            break;
        case ACR_GEN1_TRIG_AFTER:
            o = app(json, sizeof json, o, "{\"ticks_after\":{\"event\":\"t%d\",\"ticks\":%d}}", (int)v[1] - 1,
                          (int)(trig_secs(v[0]) * ACR_GEN1_CUSTOM_TICKS_PER_S));
            break;
        case ACR_GEN1_TRIG_KEY:
            o = app(json, sizeof json, o, "{\"flag\":\"key%d\"}", (int)v[0] - 1);
            break;
        case ACR_GEN1_TRIG_LESSON:   /* raised by the training overlay (acr_gen1_mspec_set_flag) */
            o = app(json, sizeof json, o, "{\"flag\":\"lesson%d\"}", (int)v[0]);
            break;
        case ACR_GEN1_TRIG_BOSS:     /* raised by the boss's phase change (acr_gen1_battle.c "Boss ACs") */
            o = app(json, sizeof json, o, "{\"flag\":\"boss%d\"}", (int)v[0]);
            break;
        case ACR_GEN1_TRIG_CALL:     /* raised by the boss's CALL move, 1..3 (acr_gen1_battle.c "Boss ACs") */
            o = app(json, sizeof json, o, "{\"flag\":\"call%d\"}", (int)v[0]);
            break;
        default: {   /* destroyed */
            o = app(json, sizeof json, o, "{\"destroyed\":[");
            int first = 1;
            for (int i = 0; i < 4; ++i)
                if (v[i] >= 4 && v[i] < ACR_GEN1_PLACEMENTS) { o = app(json, sizeof json, o, "%s%d", first ? "" : ",", (int)v[i]); first = 0; }
            o = app(json, sizeof json, o, "]}");
            break;
        }
        }
        o = app(json, sizeof json, o, ",\"once\":true,\"do\":[");
        switch (c->trig[t].act) {
        case ACR_GEN1_TRIG_SPAWN:
            o = app(json, sizeof json, o, "{\"spawn\":[");
            for (int i = 0; i < c->trig[t].n; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->trig[t].list[i]);
            o = app(json, sizeof json, o, "]}");
            break;
        case ACR_GEN1_TRIG_SAY:
            o = app(json, sizeof json, o, "{\"message\":%d,\"box\":0}", ACR_GEN1_CUSTOM_LINE_BASE + t);
            break;
        case ACR_GEN1_TRIG_WIN:
            o = app(json, sizeof json, o, "{\"stop_timer\":true},{\"message\":153,\"box\":200},{\"end\":\"complete\"}");
            break;
        case ACR_GEN1_TRIG_OPEN:
            o = app(json, sizeof json, o, "{\"unlock\":{\"pieces\":true,\"message\":%d,\"sections\":[",
                          ACR_GEN1_CUSTOM_LINE_UNLOCKED);
            for (int i = 0; i < c->trig[t].n; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->trig[t].list[i]);
            o = app(json, sizeof json, o, "]}}");
            break;
        default:
            o = app(json, sizeof json, o, "{\"stop_timer\":true},{\"end\":\"failed\"}");
            break;
        }
        o = app(json, sizeof json, o, "]},");
    }
    o = app(json, sizeof json, o, "{\"id\":\"win\",\"when\":");
    if (c->capture_on) o = app(json, sizeof json, o, "{\"all\":[{\"player_near\":{\"x\":%d,\"z\":%d,\"r\":%d}},",
                                     (int)c->capture[0], (int)c->capture[1], (int)c->capture[2]);
    if (c->win == ACR_GEN1_CUSTOM_WIN_UPLINK) o = app(json, sizeof json, o, "{\"uplink_done\":true}");
    else if (c->win == ACR_GEN1_CUSTOM_WIN_ALL) o = app(json, sizeof json, o, "{\"all_destroyed\":true}");
    else {
        o = app(json, sizeof json, o, "{\"destroyed\":[");
        for (int i = 0; i < c->targets; ++i) o = app(json, sizeof json, o, "%s%d", i ? "," : "", c->target[i]);
        o = app(json, sizeof json, o, "]}");
    }
    if (c->capture_on) o = app(json, sizeof json, o, "]}");
    o = app(json, sizeof json, o,
                  ",\"once\":true,\"do\":[{\"stop_timer\":true},{\"message\":153,\"box\":200},{\"end\":\"complete\"}]}]}");
    if (o >= (int)sizeof json) { say_err(err, err_size, "too many targets", c->id); free(layout); return 0; }
    if (!acr_gen1_mspec_parse(json, (size_t)o, out, err, err_size)) { free(layout); return 0; }
    memcpy(out->unit, layout->unit, sizeof out->unit);
    out->units = layout->units;
    out->no_start = layout->no_start;
    /* the layout's breakables that stay where they are once broken (map 4's crater) */
    out->stay_count = layout->stay_count;
    memcpy(out->stays, layout->stays, sizeof out->stays);
    out->smoke_wrecks = layout->smoke_wrecks;
    out->wreck_smoke = layout->wreck_smoke;
    if (!c->start) out->player_start = layout->player_start;
    /* Borrowed units play as their own map's kind (its spec's), under type
     * 100 + their type. Which types: the platform knows the placements; the
     * kinds of every type of that map are carried over (they are few). */
    for (int src = 0; src < 2; ++src) {
        int any = 0;
        for (int k = 0; k < c->adds; ++k) any |= c->add[k].src == src;
        if (!any) continue;
        const int from = src ? c->add_from2 : c->add_from;
        const int type_add = src ? ACR_GEN1_CUSTOM_ADD_TYPE2 : ACR_GEN1_CUSTOM_ADD_TYPE;
        if (from >= 20) continue;   /* Phantasma / Armored Core: no disc spec (our enemy AI plays them) */
        size_t blen = 0;
        const char *btext = acr_gen1_mspec_builtin("moa", from, &blen);
        if (!btext || !acr_gen1_mspec_parse(btext, blen, layout, err, err_size)) {
            if (!btext) say_err(err, err_size, "no built-in spec for add_from", c->id);
            free(layout);
            return 0;
        }
        for (int k = 0; k < layout->units && out->units < ACR_GEN1_MSPEC_UNITS; ++k) {
            acr_gen1_mspec_unit u = layout->unit[k];
            if (u.type >= ACR_GEN1_CUSTOM_ADD_TYPE) continue;
            u.type = (uint8_t)(type_add + u.type);
            if (u.role == ACR_GEN1_ROLE_TARGET) u.role = ACR_GEN1_ROLE_ENEMY;
            out->unit[out->units++] = u;
        }
    }
    out->leave_out = c->leave_out;
    acr_gen1_pset_or(&out->leave_out, c->wrecked);
    if (none) out->leave_out = acr_gen1_pset_all();   /* "none": every own placement out */
    out->wrecked = c->wrecked;
    out->no_late = 1;   /* the layout's script is dropped: nothing else would make its late units */
    out->foe_damage = c->enemy_damage;
    out->foe_impact = c->enemy_impact;
    out->foe_reach = c->enemy_reach;
    out->fence = c->fence;
    out->ours = 1;
    out->ours_ai = !c->disc_ai;
    out->ours_classic = c->classic_ai;
    out->allies = c->allies;
    out->later = c->later;
    if (c->uplink_on) {
        out->uplink_on = 1;
        out->uplink_x = c->uplink[0];
        out->uplink_z = c->uplink[1];
        out->uplink_r = c->uplink[2];
        out->uplink_ticks = (uint32_t)c->uplink[3] * ACR_GEN1_CUSTOM_TICKS_PER_S;
    }
    for (int w = 0; w < c->waves; ++w) acr_gen1_pset_or(&out->later, c->wave[w]);
    snprintf(out->name, sizeof out->name, "%s", c->name);
    free(layout);
    return 1;
}

int acr_gen1_custom_intro(const acr_gen1_custom *c) {
    if (c->battle_intro == ACR_GEN1_INTRO_NONE) return 0;
    if (c->battle_intro) return c->battle_intro;
    /* None asked for (owner, 2026-12-14: "missions need intros and
     * transitions too. it's just so boring and repetitive to get same thing
     * every time"): one picked from what the mission has. The drop and the
     * squad intro keep theirs. */
    if (c->drop_intro || c->squad_intro || c->squad) return 0;
    int enemy_acu = 0;
    for (int k = 0; k < c->adds; ++k)
        if (c->add[k].src == ACR_GEN1_CUSTOM_ADD_ACU && !acr_gen1_pset_has(&c->allies, 50 + k)) enemy_acu = 1;
    if (enemy_acu) return ACR_GEN1_INTRO_RIVAL;              /* a look at the enemy AC first */
    if (acr_gen1_pset_any(c->allies)) return ACR_GEN1_INTRO_BATTLE;
    /* the rest take turns by their number, so two in a row don't open alike */
    const long n = strtol(c->id[0] == 'C' ? c->id + 1 : c->id, NULL, 10);
    return n % 2 ? ACR_GEN1_INTRO_INSERT : ACR_GEN1_INTRO_RECON;
}

void acr_gen1_custom_info(const acr_gen1_custom *c, acr_gen1_mission_info *m) {
    memset(m, 0, sizeof *m);
    snprintf(m->id, sizeof m->id, "%s", c->id);
    snprintf(m->name, sizeof m->name, "%s", c->name);
    snprintf(m->requester, sizeof m->requester, "%s", c->requester);
    snprintf(m->against, sizeof m->against, "%s", c->against);
    m->reward = c->reward;
    m->map = c->map;
    m->offered[0] = m->offered[1] = -1;
    m->playable = 1;
    m->custom = 1;
    m->fog_start = c->fog_start;
    m->fog_end = c->fog_end;
    m->dust = c->dust;
    m->music = c->music;
    m->drop_intro = c->drop_intro;
    m->battle_intro = acr_gen1_custom_intro(c);
    m->needs = c->needs;
    memcpy(m->need, c->need, sizeof m->need);
    m->step = c->step;
    m->uplink = c->uplink_on;
    m->training = c->training;
    m->kill_pay = c->kill_pay;
    m->par_s = c->par_s;
    m->hiddens = c->hiddens;
    memcpy(m->hidden, c->hidden, sizeof m->hidden);
    m->start_on = c->start_on;
    for (int i = 0; i < 4; ++i) m->start_at[i] = c->start_at[i];
    m->side_b_on = c->side_b_on;
    for (int i = 0; i < 4; ++i) m->side_b_at[i] = c->side_b_at[i];
    m->perims = c->perims;
    memcpy(m->perim, c->perim, sizeof m->perim);
    m->time_ms = (int32_t)((int64_t)c->time_ticks * 1000 / ACR_GEN1_CUSTOM_TICKS_PER_S);
    m->pages = c->pages;
    for (int k = 0; k < c->pages; ++k) memcpy(m->page[k], c->page[k], sizeof m->page[k]);
    acr_gen1_custom_squad(c, m);
}

/* The squad card's build with this hand and right back weapon, by slot. */
static void card_parts_of(const uint8_t *r, uint8_t hand, uint8_t back_r, uint8_t p[ACR_GEN1_SLOT_COUNT]);
static void card_parts(const acr_gen1_custom *c, uint8_t hand, uint8_t back_r, uint8_t p[ACR_GEN1_SLOT_COUNT]) {
    card_parts_of(c->squad_card, hand, back_r, p);
}
static void card_parts_of(const uint8_t *r, uint8_t hand, uint8_t back_r, uint8_t p[ACR_GEN1_SLOT_COUNT]) {
    p[ACR_GEN1_SLOT_CORE] = r[0];
    p[ACR_GEN1_SLOT_HEAD] = r[1];
    p[ACR_GEN1_SLOT_ARMS] = r[2];
    p[ACR_GEN1_SLOT_LEGS] = r[3];
    p[ACR_GEN1_SLOT_HAND] = hand;
    p[ACR_GEN1_SLOT_BLADE] = r[5];
    p[ACR_GEN1_SLOT_BACK_L] = r[6];
    p[ACR_GEN1_SLOT_BACK_R] = back_r;
    p[ACR_GEN1_SLOT_FCS] = r[8];
    p[ACR_GEN1_SLOT_GENERATOR] = r[9];
    p[ACR_GEN1_SLOT_BOOSTER] = r[12];
    if (r[2] >= 12 && r[2] != 255) p[ACR_GEN1_SLOT_HAND] = p[ACR_GEN1_SLOT_BLADE] = 255;   /* weapon arms */
}

void acr_gen1_custom_acu_parts(const acr_gen1_custom *c, int a, uint8_t parts[ACR_GEN1_SLOT_COUNT]) {
    if (a < 0 || a >= c->acus) { memset(parts, 255, ACR_GEN1_SLOT_COUNT); return; }
    card_parts_of(c->boss == a + 1 && c->have_boss_card ? c->boss_card : c->squad_card, c->acu[a].hand, c->acu[a].back_r, parts);
}

void acr_gen1_custom_squad(const acr_gen1_custom *c, acr_gen1_mission_info *m) {
    m->squad = c->squad;
    if (!c->squad) return;
    /* The card's record order -> our slots (the card's part numbers are the
     * game's, as ours are). A card keeps 0 for "no hand weapon" and 255 for
     * the empty blade and back slots (moa_card_game_hand). */
    const uint8_t *r = c->squad_card;
    for (int k = 0; k < c->squad; ++k) {
        card_parts(c, c->member[k].hand, c->member[k].back_r, m->squad_parts[k]);
        m->squad_ai[k] = c->member[k].ai;
        m->squad_at[k][0] = c->member[k].x;
        m->squad_at[k][1] = c->member[k].y;
        m->squad_at[k][2] = c->member[k].z;
        m->squad_at[k][3] = c->member[k].facing;
        snprintf(m->squad_ac[k], sizeof m->squad_ac[k], "%s", c->member[k].ac);
        snprintf(m->squad_pilot[k], sizeof m->squad_pilot[k], "%s", c->member[k].pilot);
    }
    m->squad_options = (uint16_t)(r[10] | r[11] << 8);
    m->squad_ap_pct = c->squad_ap;
    m->squad_intro = c->squad_intro;
    m->squad_damage_pct = c->squad_damage;
    for (int k = 0; k < 4; ++k)
        for (int j = 0; j < 3; ++j) m->squad_colours[k][j] = c->have_paint ? c->squad_paint[k * 3 + j] : 32;
}

/* ---- built in ---- */

static int custom_file(int i) {
    /* Built-in files named c<number>-...: the mission files, by their number
     * (c2 before c10; the build lists them by name). */
    int seen = 0, last = -1;
    for (;;) {
        int best = -1, best_n = 0;
        for (int k = 0; k < acr_gen1_mspec_builtin_count(); ++k) {
            const char *n = acr_gen1_mspec_builtin_name(k);
            if (!n || n[0] != 'c' || n[1] < '0' || n[1] > '9') continue;
            const int num = atoi(n + 1);
            if (num > last && (best < 0 || num < best_n)) { best = k; best_n = num; }
        }
        if (best < 0) return -1;
        if (seen++ == i) return best;
        last = best_n;
    }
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

/* ---- the player's own (MY MISSIONS) ---- */

static struct { char *text; size_t len; } g_user[ACR_GEN1_CUSTOM_USER_MAX];
static int g_users;

void acr_gen1_custom_user_clear(void) {
    for (int i = 0; i < g_users; ++i) free(g_user[i].text);
    memset(g_user, 0, sizeof g_user);
    g_users = 0;
}

void acr_gen1_custom_user_id(const char *file_name, char out[ACR_GEN1_MISSION_ID]) {
    uint32_t h = 2166136261u;   /* FNV-1a of the name, letters folded to lower case */
    for (const char *p = file_name; p && *p; ++p) {
        const unsigned char ch = (unsigned char)*p;
        h = (h ^ (ch >= 'A' && ch <= 'Z' ? ch + 32u : ch)) * 16777619u;
    }
    snprintf(out, ACR_GEN1_MISSION_ID, "U-%08x", (unsigned)h);
}

int acr_gen1_custom_user_add(const char *file_name, const char *text, size_t len, char *err, size_t err_size) {
    if (err && err_size) err[0] = 0;
    if (g_users >= ACR_GEN1_CUSTOM_USER_MAX) { say_err(err, err_size, "too many player missions", file_name); return 0; }
    while (len && text[len - 1] == 0) --len;
    char id[ACR_GEN1_MISSION_ID];
    acr_gen1_custom_user_id(file_name, id);
    for (int i = 0; i < g_users; ++i) {
        acr_gen1_custom o;
        if (acr_gen1_custom_parse(g_user[i].text, g_user[i].len, &o, NULL, 0) && !strcmp(o.id, id)) {
            say_err(err, err_size, "a mission file of the same name is already in", file_name);
            return 0;
        }
    }
    /* The file's text with its id line added at the end (the last id wins). */
    char line[48];
    const int n = snprintf(line, sizeof line, "\nid = \"%s\"\n", id);
    char *t = malloc(len + (size_t)n + 1);
    if (!t) { say_err(err, err_size, "out of memory", file_name); return 0; }
    memcpy(t, text, len);
    memcpy(t + len, line, (size_t)n + 1);
    acr_gen1_custom c;
    if (!acr_gen1_custom_parse(t, len + (size_t)n, &c, err, err_size)) { free(t); return 0; }
    g_user[g_users].text = t;
    g_user[g_users].len = len + (size_t)n;
    ++g_users;
    return 1;
}

int acr_gen1_custom_user_count(void) { return g_users; }

/* ---- sharing by code (docs/missions/SHARING.md) ---- */

static uint32_t name_hash(const char *file_name) {
    uint32_t h = 2166136261u;
    for (const char *p = file_name; p && *p; ++p) {
        const unsigned char ch = (unsigned char)*p;
        h = (h ^ (ch >= 'A' && ch <= 'Z' ? ch + 32u : ch)) * 16777619u;
    }
    return h;
}

size_t acr_gen1_custom_share_write(const char *player, const char *file_name, const char *text, size_t len,
                                   char *out, size_t cap) {
    return acr_gen1_custom_share_write_listed(player, file_name, text, len, 0, out, cap);
}
size_t acr_gen1_custom_share_write_listed(const char *player, const char *file_name, const char *text, size_t len,
                                          int listed, char *out, size_t cap) {
    if (!player || strlen(player) != 16 || !out || !cap) return 0;
    for (int i = 0; i < 16; ++i) {
        const char c = player[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return 0;
    }
    while (len && text[len - 1] == 0) --len;
    const int n = snprintf(out, cap, "ACRMISSION 1\nplayer = \"%s\"\nfile = \"%08x\"\n%s%%%%\n", player, (unsigned)name_hash(file_name),
                         listed ? "listed = 1\n" : "");
    if (n < 0 || (size_t)n + len + 2 > cap || (size_t)n + len + 1 > ACR_GEN1_CUSTOM_SHARE_MAX) { out[0] = 0; return 0; }
    for (size_t i = 0; i < len; ++i) {
        const unsigned char c = (unsigned char)text[i];
        out[n + i] = (char)c;
        if (c < 32 && c != '\n' && c != '\r' && c != '\t') { out[0] = 0; return 0; }   /* the relay refuses those */
    }
    size_t t = (size_t)n + len;
    if (!len || out[t - 1] != '\n') out[t++] = '\n';
    out[t] = 0;
    return t;
}

const char *acr_gen1_custom_share_file(const char *body, size_t body_len, size_t *len) {
    if (len) *len = 0;
    if (!body || body_len < 16 || strncmp(body, "ACRMISSION 1", 12) || (body[12] != '\n' && body[12] != '\r')) return NULL;
    for (size_t i = 12; i + 3 < body_len; ++i) {
        if (body[i] != '\n' || body[i + 1] != '%' || body[i + 2] != '%') continue;
        size_t k = i + 3;
        if (k < body_len && body[k] == '\r') ++k;
        if (k >= body_len || body[k] != '\n') continue;
        if (len) *len = body_len - (k + 1);
        return body + k + 1;
    }
    return NULL;
}

int acr_gen1_custom_user_check(const char *text, size_t len, char *err, size_t err_size) {
    if (err && err_size) err[0] = 0;
    while (len && text[len - 1] == 0) --len;
    static const char line[] = "\nid = \"U-00000000\"\n";
    char *t = malloc(len + sizeof line);
    if (!t) { say_err(err, err_size, "out of memory", "the mission"); return 0; }
    memcpy(t, text, len);
    memcpy(t + len, line, sizeof line);
    acr_gen1_custom *c = malloc(sizeof *c);
    const int ok = c && acr_gen1_custom_parse(t, len + sizeof line - 1, c, err, err_size);
    free(c);
    free(t);
    return ok;
}

static int user_get(int i, acr_gen1_custom *out) {
    return i >= 0 && i < g_users && acr_gen1_custom_parse(g_user[i].text, g_user[i].len, out, NULL, 0);
}

int acr_gen1_custom_find(const char *id, acr_gen1_custom *out) {
    if (id[0] == 'U' && id[1] == '-') {
        for (int i = 0; i < g_users; ++i)
            if (user_get(i, out) && !strcmp(out->id, id)) return 1;
        return 0;
    }
    for (int i = 0; custom_file(i) >= 0; ++i)
        if (acr_gen1_custom_get(i, out) && !strcmp(out->id, id)) {
            /* A daily or weekly challenge armed for it (acr_gen1_challenge.h): its twists. */
            const unsigned tw = acr_gen1_challenge_armed(id);
            if (tw) acr_gen1_challenge_apply(out, tw);
            return 1;
        }
    return 0;
}

int acr_gen1_custom_builtin_spec(const acr_gen1_custom *c, acr_gen1_mspec *out, char *err, size_t err_size) {
    size_t len = 0;
    const char *base = c->map < 20 ? acr_gen1_mspec_builtin("moa", c->map, &len) : NULL;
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
    for (int i = 0; i < g_users && list->count < ACR_GEN1_MISSIONS_MAX; ++i)
        if (user_get(i, &c)) {
            acr_gen1_custom_info(&c, &list->m[list->count]);
            list->m[list->count++].user = 1;
            ++added;
        }
    return added;
}

/* ---- the mission hub's list (GET /v1/missions, 2026-12-17) ---- */
static const char *hub_field(const char *p, const char *end, char *out, size_t cap) {
    size_t o = 0;
    while (p < end && *p != '\t') {
        if (o + 1 < cap) out[o++] = *p;
        ++p;
    }
    if (cap) out[o] = 0;
    return p < end ? p + 1 : p;
}
int acr_gen1_hub_parse(const char *body, acr_gen1_hub_page *out) {
    memset(out, 0, sizeof *out);
    if (!body) return 0;
    int any = 0;
    for (const char *l = body; *l; ) {
        const char *e = strchr(l, '\n');
        if (!e) e = l + strlen(l);
        const char *le = (e > l && e[-1] == '\r') ? e - 1 : e;
        if (!strncmp(l, "#total ", 7)) { out->total = atoi(l + 7); any = 1; }
        else if (!strncmp(l, "#page ", 6)) out->page = atoi(l + 6);
        else if (le > l && *l != '#' && out->count < ACR_GEN1_HUB_PAGE) {
            acr_gen1_hub_entry *h = &out->e[out->count];
            char n[16];
            const char *p = l;
            p = hub_field(p, le, h->code, sizeof h->code);
            p = hub_field(p, le, h->name, sizeof h->name);
            p = hub_field(p, le, h->requester, sizeof h->requester);
            p = hub_field(p, le, n, sizeof n); h->map = atoi(n);
            p = hub_field(p, le, n, sizeof n); h->own = atoi(n) != 0;
            p = hub_field(p, le, n, sizeof n); h->stars10 = atoi(n);
            p = hub_field(p, le, n, sizeof n); h->votes = atoi(n);
            p = hub_field(p, le, n, sizeof n); h->downloads = atoi(n);
            p = hub_field(p, le, n, sizeof n); h->days = atoi(n);
            p = hub_field(p, le, n, sizeof n); h->units = atoi(n);
            p = hub_field(p, le, h->win, sizeof h->win);
            hub_field(p, le, h->summary, sizeof h->summary);
            /* a code is XXXX-XXXX: anything else isn't a row */
            if (strlen(h->code) == 9 && h->code[4] == '-' && h->name[0]) ++out->count;
            else memset(h, 0, sizeof *h);
        }
        l = *e ? e + 1 : e;
    }
    return any;
}
