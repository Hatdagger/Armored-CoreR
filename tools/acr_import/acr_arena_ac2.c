/* [Gen2] Armored Core 2 arena roster: see acr_arena_ac2.h and
 * docs/research/gen2-arena.md. Gen 2 project, roadmap step 3. */
#include "acr_arena_ac2.h"

#include <stdio.h>
#include <string.h>

#include "acr_models_moa.h"   /* acr_write_png8 */
#include "acr_deflate.h"       /* [Gen2] acr_write_png8_packed */

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* ASCII up to the first NUL (the disc leaves Japanese bytes after it). A
 * Shift-JIS Roman numeral (0x8754-0x875D, as in "Falcon" + VIII) is spelled
 * out; any other byte outside ASCII ends the text. */
static void text_of(const uint8_t *p, size_t max, char *out, size_t size) {
    static const char *const roman[10] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII", "IX", "X" };
    size_t n = 0;
    for (size_t i = 0; i < max && p[i] && n + 1 < size; ++i) {
        if (p[i] == 0x87 && i + 1 < max && p[i + 1] >= 0x54 && p[i + 1] <= 0x5D) {
            const char *r = roman[p[i + 1] - 0x54];
            if (n && out[n - 1] != ' ' && out[n - 1] != '-' && n + 1 < size) out[n++] = ' ';
            for (; *r && n + 1 < size; ++r) out[n++] = *r;
            ++i;
            continue;
        }
        if (p[i] < 32 || p[i] >= 127) break;
        out[n++] = (char)p[i];
    }
    out[n] = 0;
}

int acr_ac2_rank_table(const uint8_t *data, size_t bytes, int start[ACR_AC2_RAVENS_MAX],
                       char pilot[ACR_AC2_RAVENS_MAX][48], int *player_rank) {
    memset(start, 0, sizeof(int) * ACR_AC2_RAVENS_MAX);
    memset(pilot, 0, 48 * ACR_AC2_RAVENS_MAX);
    if (player_rank) *player_rank = 0;
    if (!data || bytes < 64 * 2) return 0;
    if (player_rank) *player_rank = (int)le32(data + 0x30);
    int top = 0;
    for (int r = 1; r < ACR_AC2_RAVENS_MAX && (size_t)(r + 1) * 64 <= bytes; ++r) {
        const uint8_t *row = data + 64 * r;
        const uint32_t k = le32(row + 0x30);     /* Raven r's starting rank */
        if (!row[0] && !k) {                     /* no Raven r (50, beside the player's start), or the end */
            if (r == (player_rank ? *player_rank : 0)) { top = r; continue; }
            break;
        }
        if (k == 0 || k >= ACR_AC2_RAVENS_MAX || le32(row + 0x34) || le32(row + 0x38)) break;
        start[r] = (int)k;
        text_of(row, 0x30, pilot[r], 48);
        top = r;
    }
    return top;
}

int acr_ac2_raven_at(const int start[ACR_AC2_RAVENS_MAX], int top, int rank) {
    for (int k = 1; k <= top && k < ACR_AC2_RAVENS_MAX; ++k)
        if (start[k] == rank) return k;
    return 0;
}

/* The shop (F block) categories in the game's slot order, and their first id
 * (gen2-archive.md). Back units: set 1 for the right, set 2 for the left,
 * as the game numbers them (1000s and 1100s). */
static const struct { uint16_t base, count, f; } k_slot_shop[ACR_AC2_SLOTS] = {
    { 0, 12, 3400 }, { 100, 6, 3420 }, { 200, 23, 3430 }, { 300, 31, 3460 }, { 400, 7, 3500 },
    { 500, 10, 3520 }, { 600, 8, 3540 }, { 700, 8, 3560 }, { 800, 7, 3580 }, { 900, 8, 3600 },
    { 1000, 32, 3620 }, { 1100, 32, 3660 }, { 1200, 25, 3700 }, { 1300, 9, 3730 },
};

uint32_t acr_ac2_part_shop(uint16_t part) {
    for (int s = 0; s < ACR_AC2_SLOTS; ++s)
        if (part >= k_slot_shop[s].base && part < k_slot_shop[s].base + k_slot_shop[s].count)
            return k_slot_shop[s].f + (part - k_slot_shop[s].base);
    return 0;
}

int acr_ac2_raven_parse(const uint8_t *rec, size_t bytes, acr_ac2_raven *out) {
    memset(out, 0, sizeof *out);
    if (!rec || bytes < 0x3170) return 0;
    text_of(rec, 16, out->ac, sizeof out->ac);
    for (int s = 0; s < ACR_AC2_SLOTS; ++s) {
        out->part[s] = le16(rec + 0x30 + 2 * s);
        out->shop[s] = out->part[s] == 0xFFFF ? 0 : acr_ac2_part_shop(out->part[s]);
        /* each slot's number must be its own slot's */
        if (out->part[s] != 0xFFFF && (out->part[s] < k_slot_shop[s].base ||
                                       out->part[s] >= k_slot_shop[s].base + k_slot_shop[s].count)) return 0;
    }
    out->optional_mask = le16(rec + 0x30 + 2 * ACR_AC2_SLOTS);
    memcpy(out->paint, rec + 0x5F, sizeof out->paint);
    out->prize = le16(rec + 0xA2);
    out->rank = rec[0xA4];
    out->number = rec[0xA5];
    out->unknown[0] = rec[0xA6];
    out->unknown[1] = rec[0xA7];
    {   /* the description: "@/" = a line break; a line break in the text
         * with no "@/" ends a line too (the last line of a page). The
         * spaces a line starts with stay: AC2's printer (SLUS 0x253420)
         * moves 12 px a space, and the first six lines of each 8-line page
         * start 12 spaces in, beside the emblem. Other runs of spaces become
         * one, the padding at a line's end goes. */
        size_t n = 0;
        int space = 0, lead = 1;   /* lead: at the start of a line */
        size_t i = 0x160;
        while (i < 0x200 && !rec[i]) ++i;   /* it starts after the part codes' padding */
        for (; i < 0x700 && rec[i] && n + 2 < sizeof out->about; ++i) {
            const uint8_t c = rec[i];
            if (c == '@' && rec[i + 1] == '/') { out->about[n++] = '\n'; ++i; space = 0; lead = 1; continue; }
            if (c == '\r' || c == '\n') {
                if (n && out->about[n - 1] != '\n') { out->about[n++] = '\n'; space = 0; lead = 1; }
                continue;
            }
            if (c == ' ') {
                if (lead) out->about[n++] = ' ';
                else space = 1;
                continue;
            }
            if (c < 32 || c >= 127) continue;
            lead = 0;
            if (space && n && out->about[n - 1] != '\n') out->about[n++] = ' ';
            space = 0;
            out->about[n++] = (char)c;
        }
        while (n && (out->about[n - 1] == '\n' || out->about[n - 1] == ' ')) --n;
        out->about[n] = 0;
    }
    for (int i = 0; i < ACR_AC2_BEHAVIOURS && 0x1170u + 0x40u * (unsigned)(i + 1) <= bytes; ++i) {
        const uint8_t *e = rec + 0x1170 + 0x40 * i;
        if (!e[0] && !e[8]) continue;
        acr_ac2_behaviour *b = &out->behaviour[out->behaviours++];
        b->id = e[0];
        b->flag = e[1];
        memcpy(b->p, e + 4, 4);
        text_of(e + 8, 20, b->name, sizeof b->name);
        memcpy(b->more, e + 0x1C, sizeof b->more);
    }
    for (int s = 0; s < ACR_AC2_SITUATIONS; ++s) {
        const size_t base = 0x1970u + 0x500u * (unsigned)s;
        if (base + 0x400 + 24 > bytes) break;
        for (int j = 0; j < ACR_AC2_SIT_ROWS; ++j) {
            const uint8_t *e = rec + base + 0x20 * j;
            int any = 0;
            for (int q = 0; q < 16; ++q) any |= e[q];
            if (!any) continue;
            acr_ac2_sit_row *w = &out->row[s][out->rows[s]++];
            w->behaviour = e[0]; w->weight = e[1]; w->b = e[3]; w->c = e[4];
            w->frames = le16(e + 6);
            memcpy(w->more, e + 8, sizeof w->more);
        }
        memcpy(out->sit_head[s], rec + base + 0x400, 24);
    }
    if (bytes >= 0x2D40 + sizeof out->general) memcpy(out->general, rec + 0x2D40, sizeof out->general);
    memcpy(out->ai, rec + 0x1170, sizeof out->ai);
    /* The emblem: a 0x20 header (pixel bytes 0x4000, 128 x 128, 8-bit), the
     * pixels, then 256 RGBA with the PS2's CSM1 row swap. Alpha 0x80 = opaque. */
    if (bytes >= 0x3170 + 0x20 + 0x4000 + 0x400 && le32(rec + 0x3170) == 0x4420 && le32(rec + 0x3174) == 0x4000) {
        const uint8_t *h = rec + 0x3170;
        const uint32_t t0 = le32(h + 0x10), t1 = le32(h + 0x14);
        const unsigned psm = (t0 >> 20) & 0x3F, w = 1u << ((t0 >> 26) & 0xF), hh = 1u << (((t1 << 2) | (t0 >> 30)) & 0xF);
        if (psm == 0x13 && w == 128 && hh == 128) {
            memcpy(out->emblem, h + 0x20, sizeof out->emblem);
            const uint8_t *pal = h + 0x20 + 0x4000;
            for (unsigned i = 0; i < 256; ++i) {
                const unsigned src = (i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1);
                memcpy(out->emblem_rgb + 3 * i, pal + 4 * src, 3);
                const unsigned a = pal[4 * src + 3] * 2u;
                out->emblem_alpha[i] = (uint8_t)(a > 255 ? 255 : a);
            }
            out->has_emblem = 1;
        }
    }
    return out->ac[0] && out->part[ACR_AC2_SLOT_HEAD] != 0xFFFF && out->part[ACR_AC2_SLOT_CORE] != 0xFFFF &&
           out->part[ACR_AC2_SLOT_ARMS] != 0xFFFF && out->part[ACR_AC2_SLOT_LEGS] != 0xFFFF;
}

/* ---- into ACR's AI builder ---- */

/* What a behaviour is about, by its name (the disc names them). */
enum { B_KEEP = 1, B_CLOSE = 2, B_DODGE = 4, B_AIR = 8, B_BLADE = 16 };
static int kind_of(const char *name) {
    static const struct { const char *name; int kind; } k[] = {
        { "RETURN REGION", B_KEEP },          { "BACK RANGE", B_KEEP },
        { "ROUND REAR", B_KEEP | B_DODGE },   { "ROUND HOPPING", B_DODGE | B_AIR },
        { "ROUND DASH", B_CLOSE | B_DODGE },  { "FLY REAR", B_DODGE | B_AIR },
        { "AIR STOP", B_AIR },                { "FLY", B_AIR },
        { "BOOST CHARGE", B_CLOSE },          { "BOOSTCHARGE", B_CLOSE },
        { "FINAL ATTACK", B_CLOSE },          { "OBOO ATTACK", B_CLOSE | B_AIR },
        { "FLYING BLADE", B_CLOSE | B_AIR | B_BLADE }, { "GUN&BLADE", B_CLOSE | B_BLADE },
    };
    for (size_t i = 0; i < sizeof k / sizeof k[0]; ++i) if (!strcmp(name, k[i].name)) return k[i].kind;
    return 0;
}

static int clamp100(int v) { return v < 0 ? 0 : v > 100 ? 100 : v; }

void acr_ac2_raven_sliders(const acr_ac2_raven *r, int top_rank, acr_ac2_ai_sliders *o) {
    /* weights by kind, over the four situation tables (id 0: none of the
     * named behaviours, the plain approach-and-shoot) */
    long total = 0, w[32] = { 0 };
    for (int s = 0; s < ACR_AC2_SITUATIONS; ++s)
        for (int j = 0; j < r->rows[s]; ++j) {
            const acr_ac2_sit_row *row = &r->row[s][j];
            total += row->weight;
            int kind = 0;
            for (int b = 0; b < r->behaviours; ++b)
                if (r->behaviour[b].id == row->behaviour) { kind = kind_of(r->behaviour[b].name); break; }
            for (int bit = 0; bit < 5; ++bit) if (kind & (1 << bit)) w[bit] += row->weight;
        }
    const long keep = w[0], close = w[1], dodge = w[2], air = w[3], blade = w[4];
    const long t = total > 0 ? total : 1;
    o->range = clamp100(50 + (int)(50 * (keep - close) / (keep + close > 0 ? keep + close : 1)));
    o->shoot = clamp100(55 + (int)(90 * close / t));
    o->avoid = clamp100((int)(200 * dodge / t));
    o->fly = clamp100((int)(200 * air / t));
    const uint16_t left = r->part[ACR_AC2_SLOT_ARM_L];
    const int has_blade = left >= 1300 && left < 1305;          /* wlb01-05: the laser blades */
    o->blade = has_blade ? clamp100(30 + (int)(200 * blade / t)) : 0;
    o->lock = 50;                                               /* nothing on the disc read for it yet */
    /* the higher its rank, the sharper the pilot (ACR's own "skill") */
    const int last = top_rank > 1 ? top_rank : 2, rank = r->rank > 0 ? r->rank : last;
    o->skill = clamp100(100 - (rank - 1) * 80 / (last - 1));
}

static int write_text(const char *path, const char *mode, FILE **out) {
    *out = fopen(path, mode);
    return *out != NULL;
}

int acr_ac2_raven_write(const acr_ac2_raven *r, int top_rank, const char *dir) {
    static const char *const slot[ACR_AC2_SLOTS] = { "head", "core", "arms", "legs", "booster", "fcs", "generator",
                                                     "radiator", "inside", "extension", "back_r", "back_l", "arm_r", "arm_l" };
    char path[1400];
    FILE *f;
    acr_ac2_ai_sliders s;
    acr_ac2_raven_sliders(r, top_rank, &s);
    snprintf(path, sizeof path, "%s/ai.toml", dir);
    if (!write_text(path, "w", &f)) return 0;
    fprintf(f, "# %s's computer pilot for ACR's AI builder (acr_gen1_ai_parse), made by acr-import from\n"
               "# the Raven's own AI tables on the Armored Core 2 disc (ac2-ai.toml beside this file).\n"
               "# How: docs/research/gen2-arena.md. Gen 2 project.\n"
               "preset = custom\nshoot = %d\nblade = %d\nlock = %d\navoid = %d\nfly = %d\nrange = %d\nskill = %d\n",
            r->pilot, s.shoot, s.blade, s.lock, s.avoid, s.fly, s.range, s.skill);
    if (fclose(f) != 0) return 0;

    snprintf(path, sizeof path, "%s/ac2-ai.toml", dir);
    if (!write_text(path, "w", &f)) return 0;
    fprintf(f, "# %s's AI tables as they are on the Armored Core 2 disc (AC2DATA.BIN %u, record +0x1170 on).\n"
               "# Not all decoded yet: docs/research/gen2-arena.md. Gen 2 project.\n\n",
            r->pilot, (unsigned)(ACR_AC2_RANK_FILE + (unsigned)r->number));
    for (int b = 0; b < r->behaviours; ++b) {
        const acr_ac2_behaviour *x = &r->behaviour[b];
        fprintf(f, "[[behaviour]]\nid = %u\nflag = %u\nname = \"%s\"\nparams = [%u, %u, %u, %u]\nmore = [", x->id, x->flag,
                x->name, x->p[0], x->p[1], x->p[2], x->p[3]);
        for (int q = 0; q < 12; ++q) fprintf(f, "%s%u", q ? ", " : "", x->more[q]);
        fprintf(f, "]\n\n");
    }
    for (int t = 0; t < ACR_AC2_SITUATIONS; ++t) {
        fprintf(f, "[[situation]]\nhead = [");
        for (int q = 0; q < 24; ++q) fprintf(f, "%s%u", q ? ", " : "", r->sit_head[t][q]);
        fprintf(f, "]\n# rows: [behaviour id, weight, b, c, frames, more x8]\nrows = [\n");
        for (int j = 0; j < r->rows[t]; ++j) {
            const acr_ac2_sit_row *w = &r->row[t][j];
            fprintf(f, "  [%u, %u, %u, %u, %u", w->behaviour, w->weight, w->b, w->c, w->frames);
            for (int q = 0; q < 8; ++q) fprintf(f, ", %u", w->more[q]);
            fprintf(f, "],\n");
        }
        fprintf(f, "]\n\n");
    }
    fprintf(f, "# record +0x2D40, 256 bytes\ngeneral = [");
    for (int q = 0; q < 256; ++q) fprintf(f, "%s%u", q ? (q % 32 ? ", " : ",\n  ") : "", r->general[q]);
    fprintf(f, "]\n");
    if (fclose(f) != 0) return 0;

    /* the raw pilot data for the Gen 2 AI port (src/gen2/acr_gen2_ai.c) */
    snprintf(path, sizeof path, "%s/ac2-ai.bin", dir);
    if (!write_text(path, "wb", &f)) return 0;
    if (fwrite(r->ai, 1, sizeof r->ai, f) != sizeof r->ai) { fclose(f); return 0; }
    if (fclose(f) != 0) return 0;

    snprintf(path, sizeof path, "%s/raven.toml", dir);
    if (!write_text(path, "w", &f)) return 0;
    fprintf(f, "# An Armored Core 2 arena Raven, from your disc (AC2DATA.BIN 2200 and %u). Gen 2 project.\n"
               "pilot = \"%s\"\nac = \"%s\"\nrank = %d\nraven = %d\nprize = %u\nunknown = [%u, %u]   # record +0xA6, +0xA7\n"
               "emblem = %s\n\n# Parts: shop package (F block id), 0 = none; the game's own part number after\n",
            (unsigned)(ACR_AC2_RANK_FILE + (unsigned)r->number), r->pilot, r->ac, r->rank, r->number,
            (unsigned)r->prize, r->unknown[0], r->unknown[1], r->has_emblem ? "\"emblem.png\"" : "\"\"");
    for (int i = 0; i < ACR_AC2_SLOTS; ++i)
        fprintf(f, "shop_%-10s= %u   # %d\n", slot[i], (unsigned)r->shop[i], r->part[i] == 0xFFFF ? -1 : (int)r->part[i]);
    fprintf(f, "optional_mask = 0x%04x   # optional parts (SP-..., F 3750-3765), one bit each\n\n"
               "# Paint: [R, G, B] x 5 for head, core, arms, legs (AC2's paint groups)\n",
            (unsigned)r->optional_mask);
    static const char *const grp[4] = { "head", "core", "arms", "legs" };
    for (int g = 0; g < 4; ++g) {
        fprintf(f, "paint_%s = [", grp[g]);
        for (int c = 0; c < 5; ++c)
            fprintf(f, "%s[%u, %u, %u]", c ? ", " : "", r->paint[g][c][0], r->paint[g][c][1], r->paint[g][c][2]);
        fprintf(f, "]\n");
    }
    fprintf(f, "\nabout = \"\"\"\n%s\n\"\"\"\n", r->about);
    if (fclose(f) != 0) return 0;

    if (r->has_emblem) {
        snprintf(path, sizeof path, "%s/emblem.png", dir);
        if (!acr_write_png8_packed(path, 128, 128, r->emblem, r->emblem_rgb, r->emblem_alpha)) return 0;
    }
    return 1;
}
