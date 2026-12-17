#include "demo_data.h"
#include "acr_moa_region.h"

#include <SDL3/SDL.h>

#include <stdlib.h>
#include <limits.h>
#include <string.h>

/* ---- a very small reader for the files acr-import writes ---- */

/* Value text after "key =" on its own line within [start, end), or NULL. */
static const char *find_key(const char *start, const char *end, const char *key) {
    const size_t n = strlen(key);
    for (const char *p = start; p && p < end; ) {
        const char *line_end = memchr(p, '\n', (size_t)(end - p));
        if (!line_end) line_end = end;
        if ((size_t)(line_end - p) > n && strncmp(p, key, n) == 0 &&
            (p[n] == ' ' || p[n] == '=')) {
            const char *v = p + n;
            while (v < line_end && (*v == ' ' || *v == '=')) ++v;
            return v;
        }
        p = line_end + 1;
    }
    return NULL;
}

static long get_int(const char *start, const char *end, const char *key, long fallback) {
    const char *v = find_key(start, end, key);
    return v ? strtol(v, NULL, 10) : fallback;
}

static uint32_t get_u32(const char *start, const char *end, const char *key, uint32_t fallback) {
    const char *v = find_key(start, end, key);
    return v ? (uint32_t)strtoul(v, NULL, 10) : fallback;
}

static void get_string(const char *start, const char *end, const char *key, char *out, size_t size) {
    out[0] = 0;
    const char *v = find_key(start, end, key);
    if (!v || *v != '"') return;
    ++v;
    size_t i = 0;
    while (v[i] && v[i] != '"' && i + 1 < size) { out[i] = v[i]; ++i; }
    out[i] = 0;
}

/* Element k of "[a, b, c]", or fallback. */
static long list_at(const char *start, const char *end, const char *key, int k, long fallback) {
    const char *v = find_key(start, end, key);
    if (!v || *v != '[') return fallback;
    char *p = (char *)v + 1;
    for (int i = 0; ; ++i) {
        char *next;
        const long x = strtol(p, &next, 10);
        if (next == p) return fallback;
        if (i == k) return x;
        p = next;
        while (*p == ',' || *p == ' ') ++p;
    }
}

/* "[a, b, c]" -> 1 if `value` is in it. */
static int list_has(const char *start, const char *end, const char *key, long value) {
    const char *v = find_key(start, end, key);
    if (!v || *v != '[') return 0;
    for (++v; *v && *v != ']'; ) {
        char *next;
        const long x = strtol(v, &next, 10);
        if (next == v) { ++v; continue; }
        if (x == value) return 1;
        v = next;
    }
    return 0;
}

static char *load_text(const char *path) {
    return SDL_LoadFile(path, NULL);   /* SDL adds a terminating zero */
}

/* ---- parts ---- */

static const char *const k_category[SLOT_COUNT] = {
    "core", "booster", "head", "arms", "blade", "hand", "back", "back", "generator", "fcs", "legs"
};

#ifndef ACR_GEN2
#define ACR_GEN2 0
#endif
/* Release gate (CMake ACR_GEN2): imported Gen 2 parts (parts/<cat>/gen2/,
 * e.g. the AC2 rifle) are skipped so they never show in shops or garages. */
static int gen2_hidden(const char *fname) {
    return !ACR_GEN2 && (SDL_strcmp(fname, "gen2") == 0 || SDL_strcmp(fname, "gen2-ai") == 0);
}
/* [Gen2] parts/<cat>/gen2-ai/: AC2 weapons acr-import writes for the Gen 2
 * AI opponents only (roadmap step 2). The part search finds them (Gen 2
 * builds), but no shop, garage or part list ever shows them. */
static int listing_hidden(const char *fname) { return gen2_hidden(fname) || SDL_strcmp(fname, "gen2-ai") == 0; }

/* Finds parts/<category>/.../NNN-*.toml for a game index, looking into
 * sub-folders (arms/regular, legs/humanoid...) itself so it works the same
 * on every system. */
typedef struct part_search { char prefix[8]; char found[1400]; int depth; } part_search;

static SDL_EnumerationResult SDLCALL search_cb(void *user, const char *dirname, const char *fname) {
    part_search *ps = user;
    char path[1400];
    const size_t n = strlen(dirname);
    const int has_sep = n && (dirname[n - 1] == '/' || dirname[n - 1] == '\\');
    SDL_snprintf(path, sizeof path, "%s%s%s", dirname, has_sep ? "" : "/", fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (ps->depth < 3 && !gen2_hidden(fname)) {
            ++ps->depth;
            SDL_EnumerateDirectory(path, search_cb, ps);
            --ps->depth;
        }
    } else if (strncmp(fname, ps->prefix, 4) == 0 && SDL_strstr(fname, ".toml")) {
        SDL_strlcpy(ps->found, path, sizeof ps->found);
    }
    return ps->found[0] ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
}

/* Finds parts/<category>/.../NNN-<slug>.toml by its name part. */
typedef struct named_search { const char *suffix; char found[1400]; int depth; } named_search;

static SDL_EnumerationResult SDLCALL named_cb(void *user, const char *dirname, const char *fname) {
    named_search *ns = user;
    char path[1400];
    const size_t n = strlen(dirname);
    const int has_sep = n && (dirname[n - 1] == '/' || dirname[n - 1] == '\\');
    SDL_snprintf(path, sizeof path, "%s%s%s", dirname, has_sep ? "" : "/", fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (ns->depth < 3) {
            ++ns->depth;
            SDL_EnumerateDirectory(path, named_cb, ns);
            --ns->depth;
        }
    } else {
        const char *dash = SDL_strchr(fname, '-');
        if (dash && !SDL_strcmp(dash + 1, ns->suffix)) SDL_strlcpy(ns->found, path, sizeof ns->found);
    }
    return ns->found[0] ? SDL_ENUM_SUCCESS : SDL_ENUM_CONTINUE;
}

/* look_as = "NAME": a part (Gen 2) with no shot look of its own takes the
 * shot_*, hit_* and pellets lines of that part of the same category.
 * behave_as = "NAME" (Gen 2 back units and blades, roadmap step 2): every
 * line of that part is added after the file's own, so what the file sets
 * wins (find_key takes the first) and the rest (missile flight, tubes,
 * stance, firing layer, shot look) is the Gen 1 part's. */
static char *borrow_look(const char *import_dir, int slot, char *t) {
    const char *e = t + strlen(t);
    char name[64], suffix[80], dir[1024];
    get_string(t, e, "behave_as", name, sizeof name);
    const int whole = name[0] != 0;
    if (!whole) {
        if (find_key(t, e, "shot_family")) return t;
        get_string(t, e, "look_as", name, sizeof name);
    }
    if (!name[0]) return t;
    for (char *q = name; *q; ++q) if (!SDL_isalnum((unsigned char)*q) && *q != '-' && *q != '.') *q = '_';
    SDL_snprintf(suffix, sizeof suffix, "%s.toml", name);
    SDL_snprintf(dir, sizeof dir, "%s/parts/%s", import_dir, k_category[slot]);
    named_search ns;
    memset(&ns, 0, sizeof ns);
    ns.suffix = suffix;
    SDL_EnumerateDirectory(dir, named_cb, &ns);
    char *src = ns.found[0] ? load_text(ns.found) : NULL;
    if (!src) return t;
    const size_t tn = strlen(t), sn = strlen(src);
    char *out = SDL_malloc(tn + sn + 2);
    if (!out) { SDL_free(src); return t; }
    memcpy(out, t, tn);
    size_t n = tn;
    out[n++] = '\n';
    for (const char *p = src; *p; ) {
        const char *le = SDL_strchr(p, '\n');
        const size_t len = le ? (size_t)(le - p) + 1 : strlen(p);
        if (whole || !SDL_strncmp(p, "shot_", 5) || !SDL_strncmp(p, "hit_", 4) || !SDL_strncmp(p, "pellets", 7)) {
            memcpy(out + n, p, len);
            n += len;
        }
        p += len;
    }
    out[n] = 0;
    SDL_free(src);
    SDL_free(t);
    return out;
}

static char *load_part(const char *import_dir, int slot, int index) {
    char dir[1024];
    SDL_snprintf(dir, sizeof dir, "%s/parts/%s", import_dir, k_category[slot]);
    part_search ps;
    memset(&ps, 0, sizeof ps);
    SDL_snprintf(ps.prefix, sizeof ps.prefix, "%03d-", index);
    SDL_EnumerateDirectory(dir, search_cb, &ps);
    char *t = ps.found[0] ? load_text(ps.found) : NULL;
    return t ? borrow_look(import_dir, slot, t) : NULL;
}

/* Part specs: Master of Arena's for every part (owner, 2026-11-28), the
 * five generators included (they had been put back to Phantasma's lower
 * output; MoA's refill is faster: starting AC PP 129 / 46, MoA 210 / 127).
 * docs/ROADMAP.md has the idea of a per-part spec choice later. */
static void read_part(int slot, const char *t, acr_gen1_part *p, char *name, size_t name_size) {
    const char *e = t + strlen(t);
    memset(p, 0, sizeof *p);
    p->present = 1;
    get_string(t, e, "name", name, name_size);
    p->weight = (uint16_t)get_int(t, e, "weight", 0);
    p->energy_drain = (uint16_t)get_int(t, e, "energy_drain", 0);
    switch (slot) {
    case SLOT_GEN:
        p->energy_drain = (uint16_t)get_int(t, e, "output", 0);
        p->stat_2c = (uint16_t)get_int(t, e, "capacity", 0);
        p->stat_2e = (uint16_t)get_int(t, e, "red_zone", 0);
        break;
    case SLOT_BOOSTER:
        p->stat_2c = (uint16_t)get_int(t, e, "power", 0);
        p->stat_2e = (uint16_t)get_int(t, e, "boost_drain", 0);
        break;
    case SLOT_BLADE:
        /* Compiled +0x1C is the swing's charge drain (blade +0x2C). Imports
         * before the AC1Recomp mapping called it "attack". */
        p->stat_2c = (uint16_t)get_int(t, e, "charge_drain", get_int(t, e, "attack", 0));
        break;
    case SLOT_CORE:
        p->stat_2c = (uint16_t)get_int(t, e, "ap", 0);
        p->carry_limit = (uint16_t)get_int(t, e, "arm_load_limit", 0);
        p->intercept_chance = (uint8_t)get_int(t, e, "interceptor_reaction", 0);
        p->intercept_angle = (uint8_t)get_int(t, e, "interceptor_angle", 0);
        break;
    case SLOT_LEGS:
        p->stat_2c = (uint16_t)get_int(t, e, "ap", 0);
        p->carry_limit = (uint16_t)get_int(t, e, "carry_limit", 0);
        p->drain_standing = (uint16_t)get_int(t, e, "drain_standing", 0);
        p->stability = (uint16_t)get_int(t, e, "stability", 0);
        p->boost_drain_legs = (uint16_t)get_int(t, e, "boost_drain", 0);
        p->turn_accel = (uint16_t)get_int(t, e, "turn_accel", 0);
        p->turn_speed = (uint8_t)get_int(t, e, "turn_speed", 0);
        p->fixed_boost = (uint8_t)get_int(t, e, "fixed_boost", 0);
        p->back_turn = (uint16_t)get_int(t, e, "back_turn", 0);
        break;
    default:
        p->stat_2c = (uint16_t)get_int(t, e, "ap", 0);
        break;
    }
}

/* ---- motion ---- */

int demo_pick_model(const char *import_dir, const int parts[SLOT_COUNT]) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/motion/models.toml", import_dir);
    char *t = load_text(path);
    if (!t) return -1;
    int core = parts[SLOT_CORE];
    if (core == 3 || core == 4) core = 0;          /* as the game does */
    int found = -1;
    for (char *b = strstr(t, "[[model]]"); b && found < 0; ) {
        char *next = strstr(b + 9, "[[model]]");
        const char *e = next ? next : b + strlen(b);
        if (get_int(b, e, "core", -1) == core && list_has(b, e, "arms", parts[SLOT_ARMS]) &&
            list_has(b, e, "legs", parts[SLOT_LEGS]))
            found = (int)get_int(b, e, "id", -1);
        b = next;
    }
    SDL_free(t);
    return found;
}

static int load_tracks(const char *import_dir, int model, demo_ac *out) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/motion/model-%02d.toml", import_dir, model);
    char *t = load_text(path);
    if (!t) return 0;
    int used = 0;
    for (char *b = strstr(t, "[[anim]]"); b; ) {
        char *next = strstr(b + 8, "[[anim]]");
        const char *e = next ? next : b + strlen(b);
        const long index = get_int(b, e, "index", -1);
        const char *keys = find_key(b, e, "keys");
        if (index >= 0 && index < ACR_GEN1_ANIM_COUNT && keys) {
            acr_gen1_root_track *tr = &out->tracks[index];
            tr->length = (uint16_t)get_int(b, e, "length", 0);
            /* header = [sideways, up]: the most one span may move when it is
             * entered between two keys (acr_gen1_root_span_at). */
            const char *hdr = find_key(b, e, "header");
            tr->limit_xz = tr->limit_y = 0;
            if (hdr && *hdr == '[') {
                char *q = (char *)hdr + 1;
                tr->limit_xz = (uint16_t)strtol(q, &q, 10);
                while (*q == ',' || *q == ' ') ++q;
                tr->limit_y = (uint16_t)strtol(q, &q, 10);
            }
            tr->keys = &out->keys[used];
            tr->count = 0;
            const char *p = keys + 1;   /* past the outer '[' */
            while (p < e && *p && *p != '\n') {
                if (*p == '[') {
                    long v[4] = { 0, 0, 0, 0 };
                    char *q = (char *)p + 1;
                    for (int k = 0; k < 4; ++k) {
                        v[k] = strtol(q, &q, 10);
                        while (*q == ',' || *q == ' ') ++q;
                    }
                    if (used < DEMO_MAX_KEYS) {
                        out->keys[used++] = (acr_gen1_root_key){ (uint16_t)v[0], (int16_t)v[1],
                                                                  (int16_t)v[2], (int16_t)v[3] };
                        ++tr->count;
                    }
                    p = strchr(q, ']');
                    if (!p) break;
                }
                ++p;
            }
            out->def.anim[index] = tr;
        }
        b = next;
    }
    SDL_free(t);
    return 1;
}

/* A weapon part's weapon and its shots' look (one slot of demo_load; also
 * an enemy AC's record weapon, demo_part_weapon). s: the demo slot, part_no
 * its part number (back units 52 and up are two-slot), t / e the part file. */
static void read_weapon(int s, int part_no, const char *t, const char *e, const char *name,
                        acr_gen1_weapon *w, fx_look *lk) {
    memset(w, 0, sizeof *w);
    SDL_strlcpy(w->name, name, sizeof w->name);
    w->slot = (uint8_t)s;          /* AI pilot training keeps habits per weapon (acr_gen1_pilot.h) */
    w->part = (uint8_t)part_no;
    {   /* presentation: how the shots look (fx.h) */
        memset(lk, 0, sizeof *lk);
        lk->family = (int8_t)get_int(t, e, "shot_family", FX_FAM_NONE);
        lk->sprite = (uint16_t)get_int(t, e, "shot_sprite", 0);
        lk->model = (uint16_t)get_int(t, e, "shot_model", 0);
        const long tint = get_int(t, e, "shot_tint", 0), gt = get_int(t, e, "shot_glow_tint", 0);
        lk->tint[0] = (uint8_t)(tint >> 16); lk->tint[1] = (uint8_t)(tint >> 8); lk->tint[2] = (uint8_t)tint;
        lk->glow_tint[0] = (uint8_t)(gt >> 16); lk->glow_tint[1] = (uint8_t)(gt >> 8); lk->glow_tint[2] = (uint8_t)gt;
        lk->width = (uint16_t)get_int(t, e, "shot_width", 0);
        lk->trail = (uint16_t)get_int(t, e, "shot_trail", 0);
        lk->glow = (uint16_t)get_int(t, e, "shot_glow", 0);
        lk->glow_size = (uint16_t)get_int(t, e, "shot_glow_size", 0);
        lk->hit_flash = get_u32(t, e, "hit_flash", 0);
        lk->hit_sparks = (uint8_t)get_int(t, e, "hit_sparks", 0);
        {
            const long li = get_int(t, e, "shot_light", 0), lt = get_int(t, e, "shot_light_tint", 0);
            lk->light = (uint16_t)(li < 0 ? 0 : li > 65535 ? 65535 : li);
            lk->light_tint[0] = (uint8_t)(lt >> 16); lk->light_tint[1] = (uint8_t)(lt >> 8); lk->light_tint[2] = (uint8_t)lt;
            lk->blast = (uint8_t)get_int(t, e, "shot_blast", 255);
            lk->flare = (uint16_t)get_int(t, e, "shot_flare", 0);
            lk->timed = (uint8_t)get_int(t, e, "shot_timed", 0);
            lk->debris = get_u32(t, e, "hit_debris", 0);
            w->blast = lk->blast;
            w->blast_on = (uint8_t)(lk->family == FX_FAM_MODEL && (lk->blast == 0 || lk->blast == 5));
            /* AW-XC65 (energy streak drawn with the smoke cloud, sprite 34): its
             * shot ends in explosion record 11 where it meets a wall or the floor,
             * not on an AC (MoA energy shot update 0x8008D68C). */
            if (lk->family == FX_FAM_ENERGY && lk->sprite == 34) { w->blast = 11; w->blast_on = 1; }
            w->timed = lk->timed;
        }
    }
    w->attack = (uint16_t)get_int(t, e, "attack", 0);
    {   /* knockback: detail +0x16 (blade +0x32) */
        const long imp = get_int(t, e, "impact", 0);
        w->impact = (uint8_t)(imp < 0 ? 0 : imp > 255 ? 255 : imp);
    }
    if (s == SLOT_BLADE) {
        w->kind = ACR_GEN1_BLADE;
        w->energy = (uint8_t)((get_int(t, e, "hit_flags", 0x20) & 0x20) != 0);
        w->charge_drain = (uint16_t)get_int(t, e, "charge_drain", 0);
        w->range = ACR_GEN1_BLADE_REACH;    /* fitted to LS-2001 measurements; others not measured */
    } else {
        const long cls = get_int(t, e, "lock_class", 4);
        /* Kind from the weapon detail (0 gun, 1 missile, 2 cannon); old
         * imports without it: the back weapon was taken as a missile. */
        const long kind = get_int(t, e, "kind", s == SLOT_BACK_L || s == SLOT_BACK_R ? 1 : 0);
        w->kind = kind == 1 ? ACR_GEN1_MISSILE : ACR_GEN1_GUN;
        w->ammo = (uint16_t)get_int(t, e, "ammo", 0);
        w->ammo_price = (uint16_t)get_int(t, e, "ammo_price", 0);
        {   /* energy per shot (detail +0xA; 0 for solid weapons) */
            const long eps = get_int(t, e, "energy_per_shot", 0);
            w->energy_per_shot = (uint16_t)(eps < 0 ? 0 : eps > 65535 ? 65535 : eps);
        }
        w->solid = (uint8_t)((get_int(t, e, "ammo_flags", 0) & 0x10) != 0);
        w->burn = (uint8_t)((get_int(t, e, "ammo_flags", 0) & 0x80) != 0);
        w->smoke = (uint8_t)((get_int(t, e, "ammo_flags", 0) & 0x40) != 0);
        {   /* [Gen 2] AC2 ammo heat ([gen2] gen2_ammo_heat): heats Gen 1 ACs */
            const long heat = get_int(t, e, "gen2_ammo_heat", 0);
            w->gen2_heat = (uint16_t)(heat < 0 ? 0 : heat > 65535 ? 65535 : heat);
            /* [Gen2] its reload in AC2 frames: a Gen 2 AC refires by it */
            const long rl = get_int(t, e, "gen2_reload", 0);
            w->gen2_reload = (uint8_t)(rl < 0 ? 0 : rl > 255 ? 255 : rl);
            const long row = get_int(t, e, "gen2_weapon_row", 0);
            w->gen2_row = (uint8_t)(row < 0 || row > 255 ? 0 : row);
        }
        w->range = (int32_t)get_int(t, e, "range", 6000);
        w->energy = (uint8_t)get_int(t, e, "energy_damage", 0);
        /* Solid weapons never cost energy (owner, 2026-12-03). The disc
         * has a number at +0xA on two of them (AW-DC/2 3200, WA-Finger
         * 100) and they were charged it. */
        if (!w->energy) w->energy_per_shot = 0;
        w->lock_ms = (uint16_t)(cls < 4 ? 1 : 0);
        w->box_w = (uint16_t)(cls < 4 ? cls + 1 : 0);   /* class for now; FCS applied below */
        w->mount = (uint8_t)(s == SLOT_HAND ? ACR_GEN1_MOUNT_HAND
                             : s == SLOT_ARMS ? ACR_GEN1_MOUNT_ARMS : ACR_GEN1_MOUNT_BACK);
        /* Refire wait: detail +0x11 in game ticks (AC +0x48 counts it
         * down; 5 after a WG-RF35 shot). */
        w->interval = (uint16_t)get_int(t, e, "fire_interval", 5);
        /* Post-shot hold (detail +4, 255 none): the firing animation,
         * during which the refire wait doesn't count down. Its length
         * is the set's layer-2 base (7 in all 72 sets) + detail +4
         * (VS 0x80054DE4). WG-RF35 (hold 0, wait 5): 7 + 5 + 1 = its
         * measured 13-tick cadence. The byte is also the firing layer
         * drawn (the recoil, acr_aim_layer); the right back slot's is
         * the next one (slot +11 = detail +4, +1 there unless 255), so a
         * right WC-GN230 / WC-IR24 holds 9 ticks, not 8 (2026-12-03). */
        const long hold = get_int(t, e, "post_shot_hold", 255);
        w->hold = (uint8_t)(hold == 255 || hold < 0 || kind == 1 ? 0 : 7 + hold + (s == SLOT_BACK_R));
        const long pattern = get_int(t, e, "fire_pattern", 0);
        /* Guns only: a cannon's detail +2 is its base recoil (ACG1PLUS
         * mapping/parts-tables.md), not a pattern. Read as one it made
         * WC-IR24 (50) fire four shells a trigger and WC-SPGUN (5) fire
         * two, straight ahead with no lock (2026-12-03). */
        w->shots = (uint8_t)(kind == 2 ? 1 : (pattern & 3) == 1 ? 2 : (pattern & 3) == 2 ? 4 : 1);
        w->alternate = (uint8_t)(kind == 0 && (pattern & 3) == 3 && (pattern & 0x30) != 0);
        /* The burst (gun fire 0x800814C4, 0x80081538): bits 4-5 more
         * shots follow a trigger by themselves (alternating: x 2 + 1),
         * bits 6-7 ticks apart. Only AW-R/4 (0xAB) has bits 4-5. */
        w->burst = (uint8_t)(kind == 0 ? (pattern >> 4) & 3 : 0);
        w->burst_gap = (uint8_t)(kind == 0 ? (pattern >> 6) & 3 : 0);
        /* Fires straight ahead: sight bit 2, or fire pattern bit 2 on
         * guns and cannons. Missiles' fire pattern is their own
         * (every back missile has bit 2 set), so it doesn't count:
         * it hid their lock marker and made them rockets. */
        w->straight = (uint8_t)((get_int(t, e, "sight", 1) & 4) != 0 || (kind == 0 && (pattern & 4) != 0));
        /* The aiming guide (sight bit 1): rockets, the flamethrower,
         * the energy back cannons and some weapon arms. */
        w->guide = (uint8_t)((get_int(t, e, "sight", 1) & 2) != 0);
        /* Aim table (detail +3; "firing_anim" in older part files' notes)
         * and its axis: the gun routine passes fire pattern bit 3, the
         * cannon routine always y (VS 0x80080FB4, 0x80081CE4). */
        long aim = get_int(t, e, "firing_anim", 255);
        /* The right back slot's table is the next one (slot +10 =
         * detail +3, +1 on the right back slot: 1/2 raised, 3/4
         * cannon stance, 5/6 aiming). Without it a right-side unit
         * raised the left one (owner, 2026-12-01). A two-slot unit
         * (255, none) sits in the left weapon slot. */
        if (s == SLOT_BACK_R && aim >= 0 && aim < 254) ++aim;
        w->aim_table = (uint8_t)(aim < 0 || aim > 254 ? 255 : aim);
        w->aim_y = (uint8_t)((pattern & 8) != 0 || kind == 2);
        w->speed = (int32_t)get_int(t, e, "shot_speed", 700);
        /* Pellets and spread (docs/feel/projectiles.md); older imports
         * lack them: one shot, no spread, as before. */
        if (kind != 1) {
            const long pel = get_int(t, e, "pellets", 1), spr = get_int(t, e, "shot_spread", 0);
            w->pellets = (uint8_t)(pel < 1 ? 1 : pel > 16 ? 16 : pel);
            w->pellet_ammo = (uint8_t)(get_int(t, e, "shot_family", -1) == 0 && w->pellets > 1);
            w->spread = (uint16_t)(spr < 0 || spr > 1023 ? 0 : spr);
        }
        /* Bomb dispensers (shot family E). Their range on the disc
         * is 0 (every bomb was removed on its first step): a bomb
         * lives 100 steps at its drop speed. WM-X15-EX (4 bombs) has
         * the narrower spread 255; its explosion model isn't done. */
        if (kind == 0 && get_int(t, e, "shot_family", -1) == FX_FAM_DISPENSER) {
            const long nb = get_int(t, e, "dispenser_pellets", 8);
            w->dispenser = (uint8_t)(nb < 1 ? 1 : nb > 16 ? 16 : nb);
            w->dispenser_spread = (uint16_t)get_int(t, e, "dispenser_spread", nb == 4 ? 255 : 511);
            w->shots = 1; w->pellets = 1; w->spread = 0;
            w->range = w->speed * 100;
            if (!lk->sprite) { lk->sprite = 282; lk->width = 28; }   /* white round glow, size 56 */
            /* WM-X15-EX (the 4-bomb record, MoA only): blue-violet
             * bombs that also end in explosion #10 with splash
             * (ACG1PLUS mapping/weapon-effects.md 4). */
            if (nb == 4) {
                w->blast = 10; w->blast_on = 1;
                lk->tint[0] = 0x40; lk->tint[1] = 0x40; lk->tint[2] = 0x80;
            }
        }
        /* WRR-10's mine (shot family F). Its range on the disc is 0
         * (it was removed on its first step: "no projectile"); it
         * slides about 1,100 before it floats. */
        if (kind == 0 && get_int(t, e, "shot_family", -1) == FX_FAM_MINE) {
            w->mine = 1;
            w->shots = 1; w->pellets = 1; w->spread = 0; w->alternate = 0; w->burst = 0;
            w->range = 1100;
        }
        w->jams = (uint8_t)(kind != 1 && (get_int(t, e, "ammo_flags", 0) & 0x40) != 0);
        w->stance = (uint8_t)get_int(t, e, "stance", 0);
        /* Which shoulder: 0 left, 1 right, 2 a two-slot unit (both).
         * Missiles launch from it; every back weapon's muzzle is its
         * own barrel (main.c g_muzzle_parts). */
        w->back_side = (uint8_t)((s == SLOT_BACK_L || s == SLOT_BACK_R) && part_no >= 52 ? 2 : s == SLOT_BACK_R ? 1 : 0);
        /* Cannon kick: base recoil (detail +2) and the cannon table's
         * +2 for the model (32 for most; imports before the weapons
         * pass lack it: 32). Finished after the compile, below. */
        if (kind == 2) {
            w->kick = (uint8_t)(pattern & 0xFF);
            w->kick_table = (uint16_t)get_int(t, e, "cannon_kick", 32);
        }
        w->max_locks = (uint8_t)get_int(t, e, "salvo", 1);
        if (w->kind == ACR_GEN1_MISSILE) {
            w->volley_a = (uint8_t)get_int(t, e, "volley_a", 1);
            w->volley_b = (uint8_t)get_int(t, e, "volley_b", 0);
            w->ignition = (uint8_t)get_int(t, e, "ignition_delay", 1);
            w->spread_pitch = (uint16_t)get_int(t, e, "spread_pitch", 0);
            w->spread_yaw = (uint16_t)get_int(t, e, "spread_yaw", 0);
            /* Launch tubes (acr-import 2026-12-02): side A is the
             * shoulder worn on (a two-slot unit's and weapon arms'
             * A is the left), B the other. */
            {
                const char *ka = s == SLOT_BACK_R && part_no < 52 ? "tubes_right" : "tubes_left";
                const char *kb = !SDL_strcmp(ka, "tubes_left") ? "tubes_right" : "tubes_left";
                const char *key[2] = { ka, kb };
                const uint8_t want[2] = { w->volley_a, w->volley_b };
                for (int sd = 0; sd < 2; ++sd) {
                    const long n = list_at(t, e, key[sd], 0, 0);
                    if (n < want[sd] || n < 1 || n > 3) continue;
                    for (int k = 0; k < (int)n; ++k)
                        for (int c = 0; c < 5; ++c)
                            w->tube[sd][k][c] = (int16_t)list_at(t, e, key[sd], 1 + 5 * k + c, 0);
                    w->tubes[sd] = (uint8_t)n;
                }
            }
            /* Flight (table 0x80093114); defaults are kind 0 (WM-S40/1). */
            acr_gen1_flight *fl = &w->flight;
            fl->kind = (uint8_t)get_int(t, e, "flight_kind", 0);
            fl->top = (uint16_t)get_int(t, e, "shot_speed", 350);
            fl->thrust = (uint16_t)get_int(t, e, "homing", 80);
            fl->fuel = (uint16_t)get_int(t, e, "fuel", 50);
            fl->life = (uint16_t)get_int(t, e, "life", 60);
            fl->turn = (uint16_t)get_int(t, e, "turn", 110);
            fl->cone = (uint16_t)get_int(t, e, "cone", 1024);
            fl->lead = (uint8_t)get_int(t, e, "lead", 0);           /* imports before 2026-12-11: none */
            acr_gen1_flight *sp = &w->split;
            sp->kind = 0;
            sp->top = (uint16_t)get_int(t, e, "split_top", 350);
            sp->thrust = (uint16_t)get_int(t, e, "split_thrust", 80);
            sp->fuel = (uint16_t)get_int(t, e, "split_fuel", 50);
            sp->life = (uint16_t)get_int(t, e, "split_life", 60);
            sp->turn = (uint16_t)get_int(t, e, "split_turn", 110);
            sp->cone = (uint16_t)get_int(t, e, "split_cone", 1024);
            sp->lead = (uint8_t)get_int(t, e, "split_lead", 0);
        }
    }
}

int demo_part_weapon(const char *import_dir, const char *category, int index, acr_gen1_weapon *w, fx_look *look) {
    int slot = -1;
    if (!SDL_strcmp(category, "hand")) slot = SLOT_HAND;
    else if (!SDL_strcmp(category, "arms")) slot = SLOT_ARMS;
    else if (!SDL_strcmp(category, "back")) slot = SLOT_BACK_L;
    else if (!SDL_strcmp(category, "blade")) slot = SLOT_BLADE;
    if (slot < 0 || index < 0) return 0;
    char *t = load_part(import_dir, slot, index);
    if (!t) return 0;
    const char *e = t + strlen(t);
    char name[24] = "";
    get_string(t, e, "name", name, sizeof name);
    read_weapon(slot, index, t, e, name, w, look);
    SDL_free(t);
    return 1;
}

int demo_load(const char *import_dir, const int parts[SLOT_COUNT], demo_ac *out,
              char *err, int err_size) {
    memset(out, 0, sizeof *out);
    acr_gen1_build b;
    memset(&b, 0, sizeof b);
    int32_t ap = 0;
    uint32_t shell = 0, energy = 0;
    long fcs[4][6], fcs_max_locks = 0;
    memset(fcs, 0, sizeof fcs);
    acr_gen1_part *by_slot[SLOT_COUNT] = { &b.core, &b.booster, &b.head, &b.arms, &b.blade, &b.hand,
                                           &b.back_l, &b.back_r, &b.generator, &b.fcs, &b.legs };
    for (int s = 0; s < SLOT_COUNT; ++s) {
        if (parts[s] == 255 || (s == SLOT_BOOSTER && parts[SLOT_LEGS] >= 27)) {   /* caterpillars: no booster */
            SDL_strlcpy(out->names[s], "-", sizeof out->names[s]);
            continue;
        }
        char *t = load_part(import_dir, s, parts[s]);
        if (!t) {
            SDL_snprintf(err, err_size, "(No %s part %d in %s/parts.)", k_category[s], parts[s],
                         import_dir);
            return 0;
        }
        read_part(s, t, by_slot[s], out->names[s], sizeof out->names[s]);
        const char *e = t + strlen(t);
        if (s == SLOT_HEAD || s == SLOT_CORE || s == SLOT_ARMS || s == SLOT_LEGS) {
            ap += get_int(t, e, "ap", 0);
            shell += (uint32_t)get_int(t, e, "defense_shell", 0);
            energy += (uint32_t)get_int(t, e, "defense_energy", 0);
        }
        /* Radar: the head's (fields radar / radar_range, or words 9 / 10 of
         * `raw` in older imports) or a back radar unit's (type RADAR; range word 5). */
        if (s == SLOT_HEAD && get_int(t, e, "radar", list_at(t, e, "raw", 9, 0)))
            out->radar_range = SDL_max(out->radar_range, (int32_t)get_int(t, e, "radar_range", list_at(t, e, "raw", 10, 0)));
        char ptype[32] = "";
        get_string(t, e, "type", ptype, sizeof ptype);
        if (s == SLOT_HEAD && get_int(t, e, "noise_canceler", list_at(t, e, "raw", 8, 0) & 0xFF)) out->noise_canceler = 1;
        if ((s == SLOT_BACK_L || s == SLOT_BACK_R) && !SDL_strcmp(ptype, "STEALTH")) out->stealth = 1;
        if ((s == SLOT_BACK_L || s == SLOT_BACK_R) && (get_int(t, e, "radar", 0) || SDL_strstr(ptype, "RADAR")))
            out->radar_range = SDL_max(out->radar_range, (int32_t)get_int(t, e, "radar_range", list_at(t, e, "raw", 5, 0)));
        if (s == SLOT_FCS) {
            for (int k = 0; k < 4; ++k) {
                char key[16];
                SDL_snprintf(key, sizeof key, "lock_class_%d", k);
                for (int j = 0; j < 6; ++j) fcs[k][j] = list_at(t, e, key, j, 0);
            }
            fcs_max_locks = get_int(t, e, "max_locks", 0);
        }
        /* Weapon arms (arms 12 and up) are the AC's gun: the game's slot 0. */
        /* Both back slots are weapons (a two-slot unit sits in both: one weapon). */
        const int back_r_own = s == SLOT_BACK_R && !(parts[SLOT_BACK_R] == parts[SLOT_BACK_L] && parts[SLOT_BACK_L] >= 52);
        if ((s == SLOT_HAND || s == SLOT_BACK_L || back_r_own || s == SLOT_BLADE || (s == SLOT_ARMS && parts[SLOT_ARMS] >= 12)) &&
            get_int(t, e, "attack", 0) > 0 && out->weapons < ACR_GEN1_MAX_WEAPONS) {
            acr_gen1_weapon *w = &out->weapon[out->weapons];
            /* The HUD names weapons by type, as the game does (weapon arms
             * are only "ARM UNIT": those keep the part's name). */
            SDL_strlcpy(out->weapon_type[out->weapons], ptype[0] && SDL_strcmp(ptype, "ARM UNIT") ? ptype : out->names[s],
                        sizeof out->weapon_type[out->weapons]);
            read_weapon(s, parts[s], t, e, out->names[s], w, &out->look[out->weapons]);
            out->weapon_slot[out->weapons] = (uint8_t)(s == SLOT_BACK_L ? 1 : s == SLOT_BACK_R ? 2 : 0);
            {   /* [Gen2] its AC2 lock (acr_gen2_fcs.h); -1 when the part has none */
                acr_gen2_weapon_lock *lk = &out->gen2_lock[out->weapons];
                const long cls = get_int(t, e, "gen2_lock_class", -1), most = get_int(t, e, "gen2_max_locks", 0),
                           pct = get_int(t, e, "gen2_lock_time", 0);
                lk->lock_class = (int8_t)(cls >= 0 && cls <= 3 ? cls : -1);
                lk->max_locks = (uint8_t)(most < 0 ? 0 : most > 255 ? 255 : most);
                lk->time_pct = (uint8_t)(pct < 0 ? 0 : pct > 255 ? 255 : pct);
                const long lead = get_int(t, e, "gen2_lead_max", 0);   /* its shell's most lead refinements */
                lk->lead_max = (uint8_t)(lead < 0 ? 0 : lead > 255 ? 255 : lead);
            }
            ++out->weapons;
        }
        SDL_free(t);
    }
    /* Order as the AC carries them: arm weapon, back weapons (left first),
     * blade. Only the blade moves (to the end); the rest keep their slot
     * order. Sorting by kind put every gun before every missile, so missile
     * arms started behind a back rocket or cannon and a right-side rocket
     * came before a left-side missile (2026-12-03). */
    for (int i = 0; i + 1 < out->weapons; ++i) {
        if (out->weapon[i].kind != ACR_GEN1_BLADE) continue;
        for (int j = i; j + 1 < out->weapons; ++j) {
            const acr_gen1_weapon tmp = out->weapon[j];
            out->weapon[j] = out->weapon[j + 1];
            out->weapon[j + 1] = tmp;
            char tn[24];
            SDL_memcpy(tn, out->weapon_type[j], sizeof tn);
            SDL_memcpy(out->weapon_type[j], out->weapon_type[j + 1], sizeof tn);
            SDL_memcpy(out->weapon_type[j + 1], tn, sizeof tn);
            const fx_look tl = out->look[j];
            out->look[j] = out->look[j + 1];
            out->look[j + 1] = tl;
            const uint8_t ts = out->weapon_slot[j];
            out->weapon_slot[j] = out->weapon_slot[j + 1];
            out->weapon_slot[j + 1] = ts;
            const acr_gen2_weapon_lock tk = out->gen2_lock[j];
            out->gen2_lock[j] = out->gen2_lock[j + 1];
            out->gen2_lock[j + 1] = tk;
        }
        break;                                   /* one blade */
    }
    /* M118-TD, the ammo pack (a back unit with no attack of its own): every weapon's ammo
     * x1.2 with one fitted, x1.4 with two (Master of Arena's compile, 0x800AA76C; ACG1PLUS
     * docs/research/mapping/content-data.md). Rounded down. */
    {
        const int packs = (SDL_strstr(out->names[SLOT_BACK_L], "M118-TD") != NULL) +
                          (SDL_strstr(out->names[SLOT_BACK_R], "M118-TD") != NULL);
        for (int i = 0; packs && i < out->weapons; ++i) {
            acr_gen1_weapon *w = &out->weapon[i];
            const uint32_t more = (uint32_t)w->ammo * (uint32_t)(100 + 20 * packs) / 100u;
            w->ammo = (uint16_t)(more > 65535u ? 65535u : more);
        }
    }
    /* Apply the FCS: each weapon's lock class sets its range cap, box and lock time. */
    for (int i = 0; i < out->weapons; ++i) {
        acr_gen1_weapon *w = &out->weapon[i];
        if (w->kind == ACR_GEN1_BLADE || !w->box_w) { w->box_w = 0; w->lock_ms = 0; continue; }
        const int cls = w->box_w - 1;
        /* Lock range = weapon slot +20, the smaller of the FCS class range
         * and the weapon's own; the shots keep the weapon's range (slot +22,
         * passed to the shot spawners in VS 0x800812D4 / 0x8008138C), so a
         * rifle on the COMDEX-C7 locks to 6,100 but its shots fly 8,500
         * (menu compile 0x800A8C88-0x800A8CC8; docs/feel/lockon.md). */
        w->lock_range = fcs[cls][0] && fcs[cls][0] < w->range ? (int32_t)fcs[cls][0] : w->range;
        /* The FCS group's first box value bounds the pitch, the second the
         * yaw (compile copies +2..+8 to slot +24..+30; the sight sweep VS
         * 0x80078230 tests the pitch against slot +24 / +28 and the yaw
         * against +26 / +30). box_w / inner_w are the yaw (left / right). */
        w->box_h = (uint16_t)fcs[cls][1];
        w->box_w = (uint16_t)fcs[cls][2];
        w->inner_h = (uint16_t)fcs[cls][3];
        w->inner_w = (uint16_t)fcs[cls][4];
        /* Guns: lock time from the FCS value, the target's speed and
         * distance (VS 0x800800E4, see acr_gen1_battle.h). Missiles: cursor
         * speed and ticks per lock from the FCS value (VS 0x80080638). */
        w->lock_value = (uint8_t)(fcs[cls][5] > 255 ? 255 : fcs[cls][5]);
        w->lock_ticks = (uint8_t)((256 - w->lock_value) / 8);
        if (fcs_max_locks && w->max_locks > fcs_max_locks) w->max_locks = (uint8_t)fcs_max_locks;
    }
    out->ap = ap;
    out->shell_factor = acr_gen1_damage_factor(shell, 0, 0);
    out->energy_factor = acr_gen1_damage_factor(energy, 1, 0);
    acr_gen1_compile(&b, &out->def.stats);
    for (int i = 0; i < out->weapons && i < ACR_GEN1_MAX_WEAPONS; ++i) {
        acr_gen1_weapon *w = &out->weapon[i];
        if (b.option_mask & ACR_GEN1_OPTION_ENERGY_REDUCE)              /* SP-DEtq: energy per shot x 3 / 4 */
            w->energy_per_shot = (uint16_t)(w->energy_per_shot * 3u / 4u);
        /* SP-EH and SP-E+ (2026-12-03; they did nothing): energy weapons in
         * the arm, hand and back slots, not the blade (menu compile
         * 0x800A8904, ACG1PLUS mapping/stat-block.md): refire wait x 100 /
         * 120, attack x 115 / 100. */
        if (w->energy && w->kind != ACR_GEN1_BLADE) {
            if (b.option_mask & ACR_GEN1_OPTION_RAPID_CHARGE) w->interval = (uint16_t)(w->interval * 100u / 120u);
            if (b.option_mask & ACR_GEN1_OPTION_ENERGY_AMP) w->attack = (uint16_t)(w->attack * 115u / 100u);
        }
        if (!w->stance || !w->kick) { w->kick = 0; continue; }
        uint32_t st = b.legs.stability;
        if (b.option_mask & ACR_GEN1_OPTION_ABSORBER) st += 800;      /* SP-SAP */
        w->kick = acr_gen1_cannon_kick(w->kick, w->kick_table, st, out->def.stats.carried_weight);
    }
    acr_gen1_motion_from_stats(&out->def.stats, &out->def.motion);
    out->def.landing_steps = 20;
    out->def.no_boost_hop = parts[SLOT_LEGS] >= 27;   /* caterpillars */
    out->def.drive_walk = parts[SLOT_LEGS] >= 21;     /* four legs and caterpillars */
    out->def.no_jump = parts[SLOT_LEGS] >= 27;        /* caterpillars: rise without a jump */

    out->model = demo_pick_model(import_dir, parts);
    if (out->model < 0 || !load_tracks(import_dir, out->model, out)) {
        SDL_snprintf(err, err_size, "(No walking animation in %s/motion: import the disc again.)",
                     import_dir);
        return 0;
    }
    return 1;
}

/* ---- the shop catalogue ---- */

typedef struct catalog_walk {
    acr_gen1_catalog *cat;
    char (*names)[ACR_GEN1_PART_MAX][24];
    int category, depth;
    acr_gen1_rogue_parts *info;   /* Rogue Arena's part info, when wanted */
    demo_part_specs *specs;       /* PART SPECS' numbers, when wanted */
} catalog_walk;

/* PART SPECS: the TOML key of each number (demo_data.h DS_*). */
static const char *const k_spec_key[DS_COUNT] = {
    "weight", "energy_drain", "output", "ap", "defense_shell", "defense_energy", "radar", "radar_range",
    "computer_type", "arm_load_limit", "option_slots", "carry_limit", "moving_speed", "turn_accel", "stability",
    "power", "boost_drain", "capacity", "red_zone", "max_locks", "lock_area", "attack", "ammo", "range",
    "fire_interval", "energy_per_shot", "salvo", "kind", "ammo_flags", "impact", "radar_flags",
    "map_type", "noise_canceler", "bio_sensor", "radar_display", "lock_class",
};

static const char *const k_cat_folder[ACR_GEN1_CAT_COUNT] = {
    "core", "booster", "head", "arms", "blade", "hand", "back", "generator", "fcs", "legs", "option"
};
/* The demo slot whose stats a category's files hold (back: either back slot). */
static const int k_cat_slot[ACR_GEN1_CAT_COUNT] = {
    SLOT_CORE, SLOT_BOOSTER, SLOT_HEAD, SLOT_ARMS, SLOT_BLADE, SLOT_HAND, SLOT_BACK_L, SLOT_GEN,
    SLOT_FCS, SLOT_LEGS, -1
};

/* What the garage's PERFORMANCE page reads from a part file (acr_gen1_perf.h).
 * Older imports without the named keys fall back to the record's words
 * (`raw` starts at byte 0x24). */
static void read_perf(int category, const char *t, const char *e, acr_gen1_perf_part *q) {
    memset(q, 0, sizeof *q);
    q->ap = (uint16_t)get_int(t, e, "ap", 0);
    q->defense_shell = (uint16_t)get_int(t, e, "defense_shell", 0);
    q->defense_energy = (uint16_t)get_int(t, e, "defense_energy", 0);
    const long atk = get_int(t, e, "attack", 0);   /* radars have none */
    q->attack = (uint16_t)(atk > 0 && atk < 65536 ? atk : 0);
    switch (category) {
    case ACR_GEN1_CAT_LEGS:
        q->moving_speed = (uint16_t)get_int(t, e, "moving_speed", list_at(t, e, "raw", 9, 0));
        q->turn_accel = (uint16_t)get_int(t, e, "turn_accel", list_at(t, e, "raw", 10, 0));
        q->stability = (uint16_t)get_int(t, e, "stability", list_at(t, e, "raw", 14, 0));
        break;
    case ACR_GEN1_CAT_BOOSTER:
        q->power = (uint16_t)get_int(t, e, "power", list_at(t, e, "raw", 4, 0));
        break;
    case ACR_GEN1_CAT_HEAD:
        q->radar_range = (uint16_t)get_int(t, e, "radar_range", list_at(t, e, "raw", 10, 0));
        break;
    case ACR_GEN1_CAT_BACK:
        if (get_int(t, e, "radar", 0)) {
            q->radar_unit = 1;
            q->radar_range = (uint16_t)get_int(t, e, "radar_range", list_at(t, e, "raw", 5, 0));
        }
        break;
    case ACR_GEN1_CAT_FCS: {
        static const char *const k_class[4] = { "lock_class_0", "lock_class_1", "lock_class_2", "lock_class_3" };
        q->max_locks = (uint8_t)get_int(t, e, "max_locks", list_at(t, e, "raw", 4, 0));
        /* each lock class: range, box pitch, yaw, inner pitch, yaw, lock value (raw words 5 + 6k ...);
         * the garage page's lock_w / lock_h keep the file's order (only summed) */
        q->fcs_range = (uint16_t)list_at(t, e, k_class[0], 0, list_at(t, e, "raw", 5, 0));
        q->lock_time = (int16_t)list_at(t, e, k_class[0], 5, list_at(t, e, "raw", 10, 0));
        for (int k = 0; k < 4; ++k) {
            q->lock_w[k] = (int16_t)list_at(t, e, k_class[k], 1, list_at(t, e, "raw", 6 + 6 * k, 0));
            q->lock_h[k] = (int16_t)list_at(t, e, k_class[k], 2, list_at(t, e, "raw", 7 + 6 * k, 0));
        }
        break;
    }
    default:
        break;
    }
}

static void catalog_file(catalog_walk *w, const char *path) {
    char *t = load_text(path);
    if (!t) return;
    const char *e = t + strlen(t);
    const int option = w->category == ACR_GEN1_CAT_OPTION;
    const long index = get_int(t, e, option ? "bit" : "game_index", -1);
    if (index >= 0 && index < ACR_GEN1_PART_MAX) {
        acr_gen1_catalog_part *p = &w->cat->part[w->category][index];
        memset(p, 0, sizeof *p);
        char name[24];
        if (option) {
            get_string(t, e, "name", name, sizeof name);
            p->slots = (uint8_t)get_int(t, e, "slots", 1);
        } else {
            read_part(k_cat_slot[w->category], t, &p->stats, name, sizeof name);
            p->flags = acr_gen1_fit_flags_moa((acr_gen1_slot)k_cat_slot[w->category], (unsigned)index);
            if (w->category == ACR_GEN1_CAT_CORE) p->slots = (uint8_t)get_int(t, e, "option_slots", 0);
            read_perf(w->category, t, e, &p->perf);
        }
        p->present = 1;
        p->for_sale = 1;   /* the shop's stock is not decoded yet: everything is for sale */
        p->price = (uint32_t)get_int(t, e, "price", 0);
        if (w->names) SDL_strlcpy(w->names[w->category][index], name, sizeof w->names[0][0]);
        if (w->specs) {
            demo_part_specs *sp = w->specs;
            for (int k = 0; k < DS_COUNT; ++k) {
                const long v = get_int(t, e, k_spec_key[k], LONG_MIN);
                sp->v[w->category][index][k] = v == LONG_MIN ? DEMO_SPEC_NONE : (int32_t)v;
            }
            /* back radars keep their range in the same key as heads */
            get_string(t, e, option ? "full_name" : "type", sp->type[w->category][index], sizeof sp->type[0][0]);
            if (option) {   /* the option's own shop line */
                char d[3 * 76];
                get_string(t, e, "description", d, sizeof d);
                SDL_strlcpy(sp->text[w->category][index][0], d, sizeof sp->text[0][0][0]);
                sp->text_n[w->category][index] = d[0] ? 1 : 0;
            }
            sp->present[w->category][index] = 1;
        }
        if (w->info) {
            const long atk = get_int(t, e, "attack", 0);
            w->info->attack[w->category][index] = (uint16_t)(atk > 0 && atk < 65536 ? atk : 0);
            uint8_t fl = 0;
            if (w->category == ACR_GEN1_CAT_BACK) {
                if (SDL_strstr(path, "radar")) fl |= ACR_GEN1_ROGUE_RADAR;
                if (SDL_strstr(name, "P77-ST")) fl |= ACR_GEN1_ROGUE_STEALTH;
                if (get_int(t, e, "stance", 0)) fl |= ACR_GEN1_ROGUE_STANCE;
            }
            w->info->flags[w->category][index] = fl;
        }
    }
    SDL_free(t);
}

static SDL_EnumerationResult SDLCALL catalog_cb(void *user, const char *dirname, const char *fname) {
    catalog_walk *w = user;
    char path[1400];
    const size_t n = strlen(dirname);
    const int has_sep = n && (dirname[n - 1] == '/' || dirname[n - 1] == '\\');
    SDL_snprintf(path, sizeof path, "%s%s%s", dirname, has_sep ? "" : "/", fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (w->depth < 3 && !listing_hidden(fname)) { ++w->depth; SDL_EnumerateDirectory(path, catalog_cb, w); --w->depth; }
    } else if (SDL_strstr(fname, ".toml")) {
        catalog_file(w, path);
    }
    return SDL_ENUM_CONTINUE;
}

int demo_catalog(const char *import_dir, acr_gen1_catalog *cat, char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]) {
    memset(cat, 0, sizeof *cat);
    if (names) memset(names, 0, sizeof(char) * ACR_GEN1_CAT_COUNT * ACR_GEN1_PART_MAX * 24);
    cat->sell_percent = 100;   /* parts sell back for what they cost */
    int found = 0;
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        char dir[1024];
        SDL_snprintf(dir, sizeof dir, "%s/parts/%s", import_dir, k_cat_folder[c]);
        catalog_walk w = { cat, names, c, 0, NULL, NULL };
        SDL_EnumerateDirectory(dir, catalog_cb, &w);
    }
    for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) found += cat->part[ACR_GEN1_CAT_CORE][i].present;
    return found > 0;
}

/* ---- Rogue Arena ---- */

int demo_rogue_parts(const char *import_dir, acr_gen1_rogue_parts *info) {
    static acr_gen1_catalog scratch;
    memset(info, 0, sizeof *info);
    memset(&scratch, 0, sizeof scratch);
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        char dir[1024];
        SDL_snprintf(dir, sizeof dir, "%s/parts/%s", import_dir, k_cat_folder[c]);
        catalog_walk w = { &scratch, NULL, c, 0, info, NULL };
        SDL_EnumerateDirectory(dir, catalog_cb, &w);
    }
    return 1;
}

typedef struct roster_walk {
    acr_gen1_rogue_foe *out;
    int max, n, depth;
    char (*names)[ACR_GEN1_PART_MAX][24];
} roster_walk;

static void roster_file(roster_walk *w, const char *path) {
    char *t = load_text(path);
    if (!t) return;
    const char *e = t + strlen(t);
    if (w->n < w->max && find_key(t, e, "pilot") && find_key(t, e, "core")) {
        acr_gen1_rogue_foe *f = &w->out[w->n];
        memset(f, 0, sizeof *f);
        f->arena = (uint8_t)get_int(t, e, "arena", 0);
        f->rank = (uint8_t)get_int(t, e, "rank", 0);
        f->entries = (uint8_t)get_int(t, e, "entries", 0);
        static const char *const k_key[SLOT_COUNT] = {
            "core", "booster", "head", "arms", "blade", "hand", "back_l", "back_r", "generator", "fcs", "legs" };
        for (int s = 0; s < SLOT_COUNT; ++s) {
            const long v = get_int(t, e, k_key[s], 255);
            f->parts[s] = (uint8_t)(v >= 0 && v < ACR_GEN1_PART_MAX ? v : ACR_GEN1_NO_PART);
        }
        f->options = (uint16_t)get_int(t, e, "options", 0);
        /* The Arena's prizes (acr-import writes them from the reward records). */
        const long money = get_int(t, e, "prize_money", 0);
        f->prize_money = (uint32_t)(money > 0 && money < 100000000L ? money : 0);
        const long prize = get_int(t, e, "prize_part", -1);
        f->prize_part = (uint8_t)(prize >= 0 && prize < 32 ? prize : 255);   /* ACR_GEN1_ARENA_PRIZES */
        for (int k = 0; k < 12; ++k) {
            const long c = list_at(t, e, "colours", k, 32);
            f->colours[k / 3][k % 3] = (uint8_t)(c >= 0 && c <= 63 ? c : 32);
        }
        get_string(t, e, "pilot", f->pilot, sizeof f->pilot);
        get_string(t, e, "ac", f->ac, sizeof f->ac);
        get_string(t, e, "about", f->about, sizeof f->about);   /* the profile text (Arena) */
        /* The AI editor's rows, as acr-import read them from its record. */
        acr_gen1_ai_profile *p = &f->ai;
        acr_gen1_ai_preset(p, ACR_GEN1_AI_BALANCED);
        p->preset = ACR_GEN1_AI_CUSTOM;
        static const char *const k_ai[ACR_GEN1_AI_SLIDERS] = { "shoot", "blade_use", "lock", "avoid", "fly", "range" };
        for (int k = 0; k < ACR_GEN1_AI_SLIDERS; ++k) {
            const long v = get_int(t, e, k_ai[k], 50);
            p->slider[k] = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v);
        }
        const long rebel = get_int(t, e, "rebel", 0);
        p->rebel = (uint8_t)(rebel < 0 ? 0 : rebel > 9 ? 9 : rebel);
        /* The disc's own AI record, for the original brain (docs/AI.md):
         * Phantasma's 60 bytes or Master of Arena's 36. Record n belongs to
         * opponent n = starting rank - 1 (ACG1PLUS ai.md 3a). */
        {
            uint8_t rec[ACR_GEN1_AI_PP_RECORD_SIZE];
            const int pp = find_key(t, e, "ai_record_pp") != NULL;
            const int n = pp ? ACR_GEN1_AI_PP_RECORD_SIZE : ACR_GEN1_AI_RECORD_SIZE;
            int ok = pp || find_key(t, e, "ai_record") != NULL;
            for (int k = 0; ok && k < n; ++k) {
                const long b = list_at(t, e, pp ? "ai_record_pp" : "ai_record", k, -1);
                if (b < 0 || b > 255) ok = 0;
                else rec[k] = (uint8_t)b;
            }
            const int opp = f->rank ? f->rank - 1 : 0;
            if (ok && pp) acr_gen1_ai_orig_from_pp(&p->rec, rec, opp);
            else if (ok) acr_gen1_ai_orig_from_moa(&p->rec, rec, opp, f->arena == 0);
        }
        const uint8_t hand = f->parts[SLOT_HAND];
        f->karasawa = (uint8_t)(w->names && hand < ACR_GEN1_PART_MAX && SDL_strstr(w->names[ACR_GEN1_CAT_HAND][hand], "KARASAWA") != NULL);
        if (f->rank && f->entries && f->parts[SLOT_CORE] != ACR_GEN1_NO_PART) ++w->n;
    }
    SDL_free(t);
}

static SDL_EnumerationResult SDLCALL roster_cb(void *user, const char *dirname, const char *fname) {
    roster_walk *w = user;
    char path[1400];
    const size_t n = strlen(dirname);
    const int has_sep = n && (dirname[n - 1] == '/' || dirname[n - 1] == '\\');
    SDL_snprintf(path, sizeof path, "%s%s%s", dirname, has_sep ? "" : "/", fname);
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info)) return SDL_ENUM_CONTINUE;
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
        if (w->depth < 1 && !listing_hidden(fname)) { ++w->depth; SDL_EnumerateDirectory(path, roster_cb, w); --w->depth; }
    } else if (w->depth == 1 && SDL_strstr(fname, ".toml")) {
        roster_file(w, path);
    }
    return SDL_ENUM_CONTINUE;
}

int demo_rogue_roster(const char *import_dir, acr_gen1_rogue_foe *out, int max,
                      char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]) {
    char dir[1024];
    SDL_snprintf(dir, sizeof dir, "%s/arena", import_dir);
    roster_walk w = { out, max, 0, 0, names };
    SDL_EnumerateDirectory(dir, roster_cb, &w);
    if (w.n >= max) SDL_Log("arena: the roster is full (%d): some opponents were left out", max);
    /* A steady order whatever the file system lists first. */
    for (int i = 1; i < w.n; ++i) {
        const acr_gen1_rogue_foe x = out[i];
        int k = i - 1;
        while (k >= 0 && (out[k].arena > x.arena || (out[k].arena == x.arena && out[k].rank > x.rank))) { out[k + 1] = out[k]; --k; }
        out[k + 1] = x;
    }
    return w.n;
}

/* ---- PART SPECS ---- */

/* The shop's part text: GG/MS/MIS.T entry 385, one 76-byte line per part in
 * the game's owned-table order (head 0, core 18, arms 29, legs 53, generator
 * 93, FCS 108, booster 143, back 157, hand 217, blade 243), "\r\n" written
 * out where the shop breaks the line (AC1Recomp, moa_arena_run_boot.c). */
static const int k_text_base[ACR_GEN1_CAT_COUNT] = { 18, 143, 0, 29, 243, 217, 157, 93, 108, 53, -1 };

static void shop_text(const char *import_dir, demo_part_specs *sp) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/unpacked/GG/MS/MIS/385.bin", import_dir);
    size_t size = 0;
    char *d = SDL_LoadFile(path, &size);
    if (!d) return;
    if (acr_moa_region_of_import(import_dir) == ACR_MOA_JP) {
        acr_moa_set_region(ACR_MOA_JP);
        /* Japanese disc (2026-12-04): one 38-byte Shift-JIS line per part
         * (36 bytes of text, then "\r\n"), same order; kept as UTF-8. */
        for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
            if (k_text_base[c] < 0) continue;
            for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) {
                const size_t at = (size_t)(k_text_base[c] + i) * 38u;
                if (!sp->present[c][i] || at + 38u > size) continue;
                char line[76];
                acr_moa_clean_text((const uint8_t *)d + at, 36u, 0, 0, line, sizeof line);
                size_t k = SDL_strlen(line);   /* the full-width padding */
                while (k >= 3 && !SDL_memcmp(line + k - 3, "\xE3\x80\x80", 3)) line[k -= 3] = 0;
                SDL_strlcpy(sp->text[c][i][0], line, sizeof sp->text[c][i][0]);
                sp->text_n[c][i] = line[0] ? 1 : 0;
            }
        }
        SDL_free(d);
        return;
    }
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        if (k_text_base[c] < 0) continue;
        for (int i = 0; i < ACR_GEN1_PART_MAX; ++i) {
            const size_t at = (size_t)(k_text_base[c] + i) * 76u;
            if (!sp->present[c][i] || at + 76u > size) continue;
            const char *t = d + at;
            int n = 0, k = 0;
            char (*out)[76] = sp->text[c][i];
            for (unsigned j = 0; j < 74u && n < 3; ++j) {
                const char ch = t[j];
                if (ch == '\\' && j + 3u < 76u && t[j + 1] == 'r' && t[j + 2] == '\\' && t[j + 3] == 'n') {
                    out[n][k] = 0; if (k) ++n; k = 0; j += 3; continue;
                }
                if (ch == '\r' || ch == '\n' || ch == 0) break;
                if (k < 75) out[n][k++] = (char)((unsigned char)ch >= 32u && (unsigned char)ch < 127u ? ch : ' ');
            }
            if (n < 3) { while (k && out[n][k - 1] == ' ') --k; out[n][k] = 0; if (k) ++n; }
            sp->text_n[c][i] = (uint8_t)n;
        }
    }
    SDL_free(d);
}

int demo_part_specs_load(const char *import_dir, demo_part_specs *sp) {
    static acr_gen1_catalog scratch;
    memset(sp, 0, sizeof *sp);
    memset(&scratch, 0, sizeof scratch);
    for (int c = 0; c < ACR_GEN1_CAT_COUNT; ++c) {
        char dir[1024];
        SDL_snprintf(dir, sizeof dir, "%s/parts/%s", import_dir, k_cat_folder[c]);
        catalog_walk w = { &scratch, NULL, c, 0, NULL, sp };
        SDL_EnumerateDirectory(dir, catalog_cb, &w);
    }
    shop_text(import_dir, sp);
    return 1;
}
