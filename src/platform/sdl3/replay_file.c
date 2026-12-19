/* Saved replays: the file (replay_file.h). */
#include "pref_path.h"
#include "replay_file.h"

#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "fight_replay.h"

#define MAGIC "ACRREPLAY"

uint32_t rf_layout(void) {
    const uint32_t sz[] = {
        (uint32_t)sizeof(acr_gen1_battle), (uint32_t)sizeof(acr_gen1_fighter), (uint32_t)sizeof(acr_gen1_unit),
        (uint32_t)sizeof(acr_gen1_ac_def), (uint32_t)sizeof(acr_gen1_weapon), (uint32_t)sizeof(acr_gen1_input),
        (uint32_t)sizeof(acr_gen1_actions), (uint32_t)sizeof(acr_gen1_ac), (uint32_t)ACR_GEN1_MAX_FIGHTERS,
        (uint32_t)FR_CHUNK_STEPS,
    };
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof sz / sizeof sz[0]; ++i)
        for (int b = 0; b < 4; ++b) h = (h ^ ((sz[i] >> (8 * b)) & 0xff)) * 16777619u;
    return h;
}

void rf_sanitize_def(acr_gen1_ac_def *d) {
    for (int i = 0; i < ACR_GEN1_ANIM_COUNT; ++i) d->anim[i] = NULL;
    d->stage = NULL;
}

void rf_template(acr_gen1_battle *t, int fighters, const demo_ac *const ac[]) {
    memset(t, 0, sizeof *t);
    for (int k = 0; k < fighters && k < ACR_GEN1_MAX_FIGHTERS; ++k) {
        const demo_ac *d = ac[k];
        if (!d) continue;
        acr_gen1_fighter *f = &t->f[k];
        f->ap = f->ap_max = d->ap;
        f->shell_factor = d->shell_factor;
        f->energy_factor = d->energy_factor;
        f->weapons = (uint8_t)d->weapons;
        for (int w = 0; w < d->weapons && w < ACR_GEN1_MAX_WEAPONS; ++w) {
            f->weapon[w] = d->weapon[w];
            f->ammo[w] = d->weapon[w].ammo;
        }
        f->intercept_shot = -1;
        f->swing_target = -1;
        f->last_missile = -1;
        f->target = -1;
    }
    fr_sanitize(t);
}

void rf_template_units(acr_gen1_battle *t, const acr_gen1_unit *unit, int units) {
    if (units < 0) units = 0;
    if (units > ACR_GEN1_MAX_UNITS) units = ACR_GEN1_MAX_UNITS;
    memset(t->unit, 0, sizeof t->unit);
    if (unit) memcpy(t->unit, unit, (size_t)units * sizeof t->unit[0]);
    t->units = units;
    fr_sanitize(t);
}

uint32_t rf_units_check(const acr_gen1_battle *t) {
    const uint8_t *b = (const uint8_t *)t->unit;
    uint32_t h = 2166136261u ^ (uint32_t)t->units;
    for (size_t i = 0; i < sizeof t->unit; ++i) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* ---- writing ---- */

typedef struct wbuf { uint8_t *d; size_t n, cap; int bad; } wbuf;
static void put(wbuf *o, const void *p, size_t n) {
    if (o->bad) return;
    if (o->n + n > o->cap) {
        size_t cap = o->cap ? o->cap : 64 * 1024;
        while (o->n + n > cap) cap *= 2;
        uint8_t *d = realloc(o->d, cap);
        if (!d) { o->bad = 1; return; }
        o->d = d;
        o->cap = cap;
    }
    memcpy(o->d + o->n, p, n);
    o->n += n;
}
static void put_u32(wbuf *o, uint32_t v) {
    const uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
    put(o, b, 4);
}
static void put_line(wbuf *o, const char *fmt, ...) SDL_PRINTF_VARARG_FUNC(2);
static void put_line(wbuf *o, const char *fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    SDL_vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    put(o, line, SDL_strlen(line));
    put(o, "\n", 1);
}
/* names stay on one line, and printable */
static void clean(const char *in, char *out, size_t size) {
    size_t k = 0;
    for (; in && *in && k + 1 < size; ++in) out[k++] = (unsigned char)*in < 32 ? ' ' : *in;
    out[k] = 0;
}

int rf_write(const char *path, const rf_info *in, const acr_gen1_ac_def *const defs[],
             const acr_gen1_ac_def *const base[], const uint8_t *stream, size_t stream_n) {
    wbuf o = { 0 };
    char a[64], b[64];
    put_line(&o, MAGIC " %d", in->units_map >= 0 ? 2 : 1);
    put_line(&o, "layout %08x", (unsigned)rf_layout());
    clean(in->title, a, sizeof a);
    put_line(&o, "title %s", a);
    clean(in->kind, a, sizeof a);
    put_line(&o, "kind %s", a);
    put_line(&o, "when %s", in->when);
    put_line(&o, "stage %d", in->stage);
    put_line(&o, "mirror %d", in->mirror);
    put_line(&o, "moving %d", in->moving);
    put_line(&o, "fighters %d", in->fighters);
    put_line(&o, "follow %d", in->follow);
    put_line(&o, "steps %d", in->steps);
    put_line(&o, "step_ms %d", in->step_ms);
    put_line(&o, "result %d", in->result);
    if (in->units_map >= 0) {
        put_line(&o, "units_map %d", in->units_map);
        put_line(&o, "units %d", in->units);
        put_line(&o, "units_check %08x", (unsigned)in->units_check);
        clean(in->mission, a, sizeof a);
        if (a[0]) put_line(&o, "mission %s", a);
        put_line(&o, "variant %d", in->variant);
    }
    for (int k = 0; k < in->fighters; ++k) {
        const rf_fighter *f = &in->f[k];
        clean(f->name, a, sizeof a);
        clean(f->pilot, b, sizeof b);
        put_line(&o, "ac %d %s", k, a);
        put_line(&o, "pilot %d %s", k, b);
        char parts[160] = "";
        for (int s = 0; s < SLOT_COUNT; ++s) {
            char one[16];
            SDL_snprintf(one, sizeof one, s ? ",%d" : "%d", f->parts[s]);
            SDL_strlcat(parts, one, sizeof parts);
        }
        put_line(&o, "parts %d %s", k, parts);
        put_line(&o, "onstage %d %d", k, f->on_stage);
        if (f->painted) {
            char hex[4 * 4 * 3 * 2 + 1];
            const uint8_t *p = &f->paint[0][0][0];
            for (int i = 0; i < 48; ++i) SDL_snprintf(hex + 2 * i, 3, "%02x", p[i]);
            put_line(&o, "paint %d %s", k, hex);
        }
    }
    put_line(&o, "end");
    /* each AC's figures against its parts' own */
    put_u32(&o, (uint32_t)in->fighters);
    acr_gen1_ac_def *x = malloc(sizeof *x), *y = malloc(sizeof *y);
    uint8_t *scr = malloc(fr_rle_bound(sizeof *x));
    if (!x || !y || !scr) o.bad = 1;
    for (int k = 0; k < in->fighters && !o.bad; ++k) {
        *x = *defs[k];
        *y = *base[k];
        rf_sanitize_def(x);
        rf_sanitize_def(y);
        const size_t n = fr_rle_xor((const uint8_t *)x, (const uint8_t *)y, sizeof *x, scr);
        put_u32(&o, (uint32_t)n);
        put(&o, scr, n);
    }
    free(x); free(y); free(scr);
    put(&o, stream, stream_n);
    const int ok = !o.bad && acr_save_file(path, o.d, o.n);
    free(o.d);
    return ok;
}

/* ---- reading ---- */

static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

/* The text part: fills info, returns where the binary starts (0: not a replay). */
static size_t parse_head(const char *t, size_t n, rf_info *info) {
    SDL_zerop(info);
    info->version = -1;
    info->units_map = -1;
    size_t pos = 0;
    int line_no = 0;
    while (pos < n) {
        const char *ls = t + pos;
        const char *le = memchr(ls, '\n', n - pos);
        if (!le) return 0;
        char line[512];
        size_t len = (size_t)(le - ls);
        if (len >= sizeof line) len = sizeof line - 1;
        memcpy(line, ls, len);
        line[len] = 0;
        pos = (size_t)(le - t) + 1;
        if (line_no++ == 0) {
            if (SDL_strncmp(line, MAGIC " ", sizeof MAGIC)) return 0;
            info->version = SDL_atoi(line + sizeof MAGIC);
            continue;
        }
        if (!SDL_strcmp(line, "end")) return pos;
        char *sp = SDL_strchr(line, ' ');
        if (!sp) continue;
        *sp = 0;
        const char *v = sp + 1;
        int k = -1;
        const char *rest = v;
        if (!SDL_strcmp(line, "ac") || !SDL_strcmp(line, "pilot") || !SDL_strcmp(line, "parts") || !SDL_strcmp(line, "paint") ||
            !SDL_strcmp(line, "onstage")) {
            k = SDL_atoi(v);
            rest = SDL_strchr(v, ' ');
            rest = rest ? rest + 1 : "";
            if (k < 0 || k >= RF_MAX_FIGHTERS) continue;
        }
        if (!SDL_strcmp(line, "layout")) info->layout = (uint32_t)SDL_strtoul(v, NULL, 16);
        else if (!SDL_strcmp(line, "title")) SDL_strlcpy(info->title, v, sizeof info->title);
        else if (!SDL_strcmp(line, "kind")) SDL_strlcpy(info->kind, v, sizeof info->kind);
        else if (!SDL_strcmp(line, "when")) SDL_strlcpy(info->when, v, sizeof info->when);
        else if (!SDL_strcmp(line, "stage")) info->stage = SDL_atoi(v);
        else if (!SDL_strcmp(line, "mirror")) info->mirror = SDL_atoi(v);
        else if (!SDL_strcmp(line, "moving")) info->moving = SDL_atoi(v);
        else if (!SDL_strcmp(line, "fighters")) info->fighters = SDL_clamp(SDL_atoi(v), 0, RF_MAX_FIGHTERS);
        else if (!SDL_strcmp(line, "follow")) info->follow = SDL_atoi(v);
        else if (!SDL_strcmp(line, "steps")) info->steps = SDL_atoi(v);
        else if (!SDL_strcmp(line, "step_ms")) info->step_ms = SDL_atoi(v);
        else if (!SDL_strcmp(line, "result")) info->result = SDL_atoi(v);
        else if (!SDL_strcmp(line, "units_map")) info->units_map = SDL_atoi(v);
        else if (!SDL_strcmp(line, "units")) info->units = SDL_atoi(v);
        else if (!SDL_strcmp(line, "units_check")) info->units_check = (uint32_t)SDL_strtoul(v, NULL, 16);
        else if (!SDL_strcmp(line, "mission")) SDL_strlcpy(info->mission, v, sizeof info->mission);
        else if (!SDL_strcmp(line, "variant")) info->variant = SDL_atoi(v);
        else if (!SDL_strcmp(line, "ac")) SDL_strlcpy(info->f[k].name, rest, sizeof info->f[k].name);
        else if (!SDL_strcmp(line, "pilot")) SDL_strlcpy(info->f[k].pilot, rest, sizeof info->f[k].pilot);
        else if (!SDL_strcmp(line, "onstage")) info->f[k].on_stage = SDL_atoi(rest) != 0;
        else if (!SDL_strcmp(line, "parts")) {
            char *q = (char *)rest;
            for (int s = 0; s < SLOT_COUNT; ++s) {
                info->f[k].parts[s] = (int)SDL_strtol(q, &q, 10);
                if (*q == ',') ++q;
            }
        } else if (!SDL_strcmp(line, "paint")) {
            uint8_t *p = &info->f[k].paint[0][0][0];
            info->f[k].painted = 1;
            for (int i = 0; i < 48 && rest[2 * i] && rest[2 * i + 1]; ++i) {
                const int hi = hexv(rest[2 * i]), lo = hexv(rest[2 * i + 1]);
                if (hi < 0 || lo < 0) break;
                p[i] = (uint8_t)(hi * 16 + lo);
            }
        }
    }
    return 0;
}

int rf_read_info(const char *path, rf_info *info) {
    SDL_IOStream *io = SDL_IOFromFile(path, "rb");
    if (!io) return 0;
    char head[8192];
    const size_t n = SDL_ReadIO(io, head, sizeof head);
    SDL_CloseIO(io);
    return parse_head(head, n, info) > 0;
}

static int get_u32(const uint8_t *in, size_t n, size_t *pos, uint32_t *v) {
    if (*pos + 4 > n) return 0;
    const uint8_t *b = in + *pos;
    *v = (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
    *pos += 4;
    return 1;
}

int rf_read(const char *path, rf_info *info, void **blob, const uint8_t **defs_at, size_t *defs_n,
            const uint8_t **stream, size_t *stream_n) {
    *blob = NULL;
    size_t n = 0;
    uint8_t *d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    size_t pos = parse_head((const char *)d, n, info);
    if (!pos || info->version < 1 || info->version > RF_VERSION || info->layout != rf_layout() || info->fighters < 1) { SDL_free(d); return 0; }
    const size_t defs_start = pos;
    uint32_t count;
    if (!get_u32(d, n, &pos, &count) || count != (uint32_t)info->fighters) { SDL_free(d); return 0; }
    for (uint32_t k = 0; k < count; ++k) {
        uint32_t len;
        if (!get_u32(d, n, &pos, &len) || len > n - pos) { SDL_free(d); return 0; }
        pos += len;
    }
    *blob = d;
    *defs_at = d + defs_start;
    *defs_n = pos - defs_start;
    *stream = d + pos;
    *stream_n = n - pos;
    return 1;
}

int rf_apply_def(const uint8_t *defs_at, size_t defs_n, int k, acr_gen1_ac_def *def) {
    size_t pos = 0;
    uint32_t count;
    if (!get_u32(defs_at, defs_n, &pos, &count) || k < 0 || (uint32_t)k >= count) return 0;
    for (int i = 0; i <= k; ++i) {
        uint32_t len;
        if (!get_u32(defs_at, defs_n, &pos, &len) || len > defs_n - pos) return 0;
        if (i == k) {
            acr_gen1_ac_def *t = malloc(sizeof *t);
            if (!t) return 0;
            *t = *def;
            rf_sanitize_def(t);
            if (!fr_rle_apply(defs_at + pos, len, (uint8_t *)t, sizeof *t)) { free(t); return 0; }
            for (int a = 0; a < ACR_GEN1_ANIM_COUNT; ++a) t->anim[a] = def->anim[a];
            t->stage = def->stage;
            *def = *t;
            free(t);
            return 1;
        }
        pos += len;
    }
    return 0;
}

void rf_file_word(const char *title, char *out, size_t size) {
    size_t k = 0;
    int dash = 0;
    for (const char *p = title; p && *p && k + 1 < size && k < 48; ++p) {
        const char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z')) {
            out[k++] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
            dash = 0;
        } else if (!dash && k) {
            out[k++] = '-';
            dash = 1;
        }
    }
    while (k && out[k - 1] == '-') --k;
    out[k] = 0;
    if (!k) SDL_strlcpy(out, "FIGHT", size);
}
