/* Master of Arena missions -> missions.toml and pictures. See
 * acr_missions_moa.h for where they live on the disc. */
#include "acr_missions_moa.h"
#include "acr_models_moa.h"
#include "acr_moa_region.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define acr_mkdir(p) _mkdir(p)
#else
#include <sys/stat.h>
#define acr_mkdir(p) mkdir((p), 0755)
#endif

/* The mission table's layout: Master of Arena's (24 slots, 0-19 used,
 * 20-23 "Dummy") and Project Phantasma's (64 slots, 0-16 used; read
 * 2026-11-27, docs/research/recomp/phantasma/missions-import.md). */
typedef struct table_layout {
    unsigned slots, bytes, window, name, reward, engine, byte, pages;
} table_layout;
static const table_layout k_moa = { 20u, 1872u, 0u, 96u, 960u, 1056u, 1080u, 1104u };
static const table_layout k_pp  = { 17u, 4992u, 0u, 256u, 2560u, 2816u, 2880u, 2944u };

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)u16(p) | (uint32_t)u16(p + 2) << 16; }

static void set_err(char *err, size_t n, const char *what, const char *path) {
    if (err && n) snprintf(err, n, "%s%s%s", what, path ? ": " : "", path ? path : "");
}

static int make_dirs(const char *path) {
    char buf[1024];
    const size_t len = strlen(path);
    if (len >= sizeof buf) return 0;
    memcpy(buf, path, len + 1);
    for (size_t i = 1; i <= len; ++i) {
        if (buf[i] == '/' || buf[i] == '\\' || buf[i] == '\0') {
            const char saved = buf[i];
            buf[i] = '\0';
            if (acr_mkdir(buf) != 0 && errno != EEXIST) return 0;
            buf[i] = saved;
        }
    }
    return 1;
}

static uint8_t *read_all(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = n > 0 ? malloc((size_t)n) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    *size = d ? (size_t)n : 0;
    return d;
}

static uint8_t *read_entry(const char *unpacked, const char *archive, unsigned k, size_t *size) {
    char path[1200];
    snprintf(path, sizeof path, "%s/%s/%03u.bin", unpacked, archive, k);
    return read_all(path, size);
}

/* A page's text up to its end mark ('>' a page, '/' the last, or a zero),
 * without carriage returns or the trailing line break. `sjis`: the
 * Japanese Master of Arena disc's pages are Shift-JIS, written as UTF-8
 * (2026-12-04; a Shift-JIS second byte is never '>' or '/'). */
static void page_text_any(const uint8_t *d, size_t n, char *out, size_t cap, int sjis) {
    size_t o = 0;
    if (sjis) {
        uint8_t raw[4096];
        size_t r = 0;
        for (size_t i = 0; i < n && d[i] && d[i] != '>' && d[i] != '/' && r + 2 < sizeof raw; ++i) {
            const uint8_t c = d[i];
            const int lead = ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && i + 1 < n;
            if (lead) { raw[r++] = c; raw[r++] = d[++i]; continue; }
            if (c == '\r') continue;
            raw[r++] = (c >= 32 && c < 127) || c == '\n' || (c >= 0xA1 && c <= 0xDF) ? c : '?';
        }
        o = acr_moa_text(raw, r, out, cap);
    } else {
        for (size_t i = 0; i < n && d[i] && d[i] != '>' && d[i] != '/' && o + 1 < cap; ++i) {
            if (d[i] == '\r') continue;
            out[o++] = (d[i] >= 32 && d[i] < 127) || d[i] == '\n' ? (char)d[i] : '?';
        }
    }
    /* trailing line breaks and spaces, the full-width space (U+3000) too */
    for (;;) {
        if (o && (out[o - 1] == '\n' || out[o - 1] == ' ')) --o;
        else if (o >= 3 && (uint8_t)out[o - 3] == 0xE3 && (uint8_t)out[o - 2] == 0x80 && (uint8_t)out[o - 1] == 0x80) o -= 3;
        else break;
    }
    out[o] = 0;
}
static int g_sjis;   /* the pages being read are the Japanese MoA disc's */
static void page_text(const uint8_t *d, size_t n, char *out, size_t cap) { page_text_any(d, n, out, cap, g_sjis); }

/* A name ending in '>' (or 0) within `max` bytes, as UTF-8 on the
 * Japanese disc. */
static void short_text(const uint8_t *p, size_t max, char *out, size_t cap) {
    size_t k = 0;
    while (k < max && p[k] && p[k] != '>') {
        const int lead = g_sjis && ((p[k] >= 0x81 && p[k] <= 0x9F) || (p[k] >= 0xE0 && p[k] <= 0xFC));
        k += lead ? 2 : 1;
    }
    if (k > max) k = max;
    if (g_sjis) { acr_moa_text(p, k, out, cap); return; }
    if (k >= cap) k = cap - 1;
    memcpy(out, p, k);
    out[k] = 0;
}

/* TOML basic string. */
static void put_string(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
        else if (*s == '\n') fputs("\\n", f);
        else fputc(*s, f);
    }
    fputc('"', f);
}

/* The value after "key:" on a line of the header page ("" if missing). */
static void header_field(const char *text, const char *key, char *out, size_t cap) {
    out[0] = 0;
    const char *p = strstr(text, key);
    if (!p) return;
    p += strlen(key);
    while (*p == ' ' || !strncmp(p, "\xE3\x80\x80", 3)) p += *p == ' ' ? 1 : 3;   /* U+3000 too (Japanese disc) */
    size_t o = 0;
    while (*p && *p != '\n' && o + 1 < cap) out[o++] = *p++;
    for (;;) {
        if (o && out[o - 1] == ' ') --o;
        else if (o >= 3 && !strncmp(out + o - 3, "\xE3\x80\x80", 3)) o -= 3;
        else break;
    }
    out[o] = 0;
}

/* The Japanese headers' full-width colon (and spaces) after the key. */
static void strip_colon(char *s) {
    char *p = s;
    while (*p == ' ' || !strncmp(p, "\xE3\x80\x80", 3) || !strncmp(p, "\xEF\xBC\x9A", 3)) p += *p == ' ' ? 1 : 3;
    memmove(s, p, strlen(p) + 1);
}

/* Finds the n-th TIM in an entry: bits per pixel, CLUT (colours), pixels. */
typedef struct tim_view {
    unsigned bpp, colours, w, h;
    const uint8_t *clut, *px;
} tim_view;

static int tim_at(const uint8_t *d, size_t n, unsigned want, tim_view *t) {
    size_t o = 0;
    for (unsigned k = 0; o + 8 <= n && u32(d + o) == 0x10; ++k) {
        const uint32_t flags = u32(d + o + 4);
        o += 8;
        memset(t, 0, sizeof *t);
        if (flags & 8) {
            if (o + 12 > n) return 0;
            const uint32_t len = u32(d + o);
            t->colours = u16(d + o + 8) * u16(d + o + 10);
            t->clut = d + o + 12;
            if (len < 12 || o + len > n) return 0;
            o += len;
        }
        if (o + 12 > n) return 0;
        const uint32_t len = u32(d + o);
        if (len < 12 || o + len > n) return 0;
        t->bpp = (flags & 3) == 0 ? 4 : (flags & 3) == 1 ? 8 : 16;
        const unsigned words = u16(d + o + 8);
        t->w = t->bpp == 4 ? words * 4 : t->bpp == 8 ? words * 2 : words;
        t->h = u16(d + o + 10);
        t->px = d + o + 12;
        if (k == want) return t->bpp != 16 && t->clut && (size_t)words * 2 * t->h <= len - 12;
        o += len;
    }
    return 0;
}

/* Writes a palette picture as PNG; colour 0x0000 see-through when `clear`. */
static int write_tim_png(const char *path, const tim_view *t, int clear) {
    uint8_t *pixels = malloc((size_t)t->w * t->h);
    if (!pixels) return 0;
    for (unsigned y = 0; y < t->h; ++y)
        for (unsigned x = 0; x < t->w; ++x)
            pixels[y * t->w + x] = t->bpp == 8 ? t->px[y * t->w + x]
                                               : (uint8_t)((t->px[(y * t->w + x) / 2] >> ((x & 1) * 4)) & 15);
    uint8_t pal[768], alpha[256];
    memset(pal, 0, sizeof pal);
    memset(alpha, 255, sizeof alpha);
    for (unsigned c = 0; c < 256 && c < t->colours; ++c) {
        const uint16_t v = u16(t->clut + 2 * c);
        pal[3 * c] = (uint8_t)((v & 31) << 3);
        pal[3 * c + 1] = (uint8_t)(((v >> 5) & 31) << 3);
        pal[3 * c + 2] = (uint8_t)(((v >> 10) & 31) << 3);
        if (clear && v == 0) alpha[c] = 0;
    }
    const int ok = acr_write_png8(path, t->w, t->h, pixels, pal, alpha);
    free(pixels);
    return ok;
}

/* Phantasma's narrow space "{4" reads as a plain space; runs of spaces
 * that leaves inside a name close up. */
static void narrow_spaces(char *s) {
    char *w = s;
    for (const char *r = s; *r; ++r) {
        if (r[0] == '{' && r[1] == '4') { ++r; if (w == s || w[-1] != ' ') *w++ = ' '; continue; }
        *w++ = *r;
    }
    *w = 0;
}

static int export_missions(const table_layout *L, const char *unpacked_dir, const char *out_dir, const char *toml_name,
                           const char *pic_prefix, unsigned map_base, const char *game, uint32_t *count,
                           char *err, size_t err_size) {
    if (count) *count = 0;
    g_sjis = !map_base && acr_moa_region() == ACR_MOA_JP;   /* Phantasma's (map_base) are the US disc's */
    size_t tn = 0;
    uint8_t *t = read_entry(unpacked_dir, "GG/MS/MIS", 0, &tn);
    if (!t || tn < L->bytes) {
        free(t);
        set_err(err, err_size, "the mission table (MIS.T entry 0) could not be read", unpacked_dir);
        return 0;
    }
    if (!make_dirs(out_dir)) { free(t); set_err(err, err_size, "cannot create", out_dir); return 0; }
    char path[1400];
    snprintf(path, sizeof path, "%s/%s", out_dir, toml_name);
    FILE *f = fopen(path, "w");
    if (!f) { free(t); set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# %s's missions, imported from your disc by acr-import (GG/MS/MIS.T).\n"
               "# Pages keep the disc's markup: \"@1 ... @0\" highlights words, \"%%n\" shows picture n\n"
               "# (file %sMM-pic-n.png) beside the page. map = the engine's mission map: %s.\n",
            game, pic_prefix, map_base ? "50 + the disc's mission number (stages/50-66)" : "mission n is played on map n");
    if (map_base) fprintf(f, "game = \"pp\"\n");
    int ok = 1;
    static char text[4096], head[512];
    for (unsigned s = 0; s < L->slots && ok; ++s) {
        char name[100];
        short_text(t + L->name + 32 * s, 32, name, sizeof name);
        narrow_spaces(name);
        const uint8_t *win = t + L->window + 4 * s, *pg = t + L->pages + 32 * s;
        fprintf(f, "\n[[mission]]\nslot     = %u\nname     = ", s);
        put_string(f, name);
        fprintf(f, "\nreward   = %u\nmap      = %u   # the engine's mission number: its map and mission code\n",
                (unsigned)u32(t + L->reward + 4 * s), map_base + (unsigned)t[L->engine + s]);
        fprintf(f, "byte_1160 = %u   # table +1160: 255 except three missions (what it does: unknown)\n",
                (unsigned)t[L->byte + s]);
        if (win[0] == 255) fprintf(f, "offered  = []   # chapter window (none); likely the chapters it is offered in\n");
        else fprintf(f, "offered  = [%u, %u]   # chapter window, first and last; likely the chapters it is offered in\n", win[0], win[1]);
        /* Text pages: the first is the mail header (sender, requester, reward). */
        int first = 1, pages = 0;
        char sender[128] = "", requester[128] = "";
        for (unsigned p = 0; p < 8; ++p) {
            const int16_t e = (int16_t)u16(pg + 16 + 2 * p);
            if (e < 0) continue;
            size_t n = 0;
            uint8_t *d = read_entry(unpacked_dir, "GG/MS/MIS", (unsigned)e + 1u, &n);
            if (!d) continue;
            page_text(d, n, first ? head : text, first ? sizeof head : sizeof text);
            narrow_spaces(first ? head : text);
            free(d);
            if (first) {
                /* Japanese disc: 発信者　：, 依頼主　： (full-width space and colon) */
                header_field(head, g_sjis ? "\xE7\x99\xBA\xE4\xBF\xA1\xE8\x80\x85" : "Sender:", sender, sizeof sender);
                header_field(head, g_sjis ? "\xE4\xBE\x9D\xE9\xA0\xBC\xE4\xB8\xBB" : "Requester:", requester, sizeof requester);
                if (g_sjis) { strip_colon(sender); strip_colon(requester); }
                fputs("sender   = ", f); put_string(f, sender);
                fputs("\nrequester = ", f); put_string(f, requester);
                fputs("\npages    = [\n", f);
                first = 0;
            } else {
                fputs("  ", f); put_string(f, text); fputs(",\n", f);
                ++pages;
            }
        }
        if (first) fputs("sender   = \"\"\nrequester = \"\"\npages    = [\n", f);
        fputs("]\n", f);
        /* Pictures, as "%n" in the pages counts them. */
        unsigned pics = 0;
        for (unsigned p = 0; p < 8; ++p) {
            const int16_t e = (int16_t)u16(pg + 2 * p);
            if (e < 0) continue;
            size_t n = 0;
            uint8_t *d = read_entry(unpacked_dir, "GG/MS/MIS", (unsigned)e + 1u, &n);
            tim_view tv;
            if (d && tim_at(d, n, 0, &tv)) {
                snprintf(path, sizeof path, "%s/%s%02u-pic-%u.png", out_dir, pic_prefix, s, p);
                if (!write_tim_png(path, &tv, 0)) { set_err(err, err_size, "cannot write", path); ok = 0; }
                pics = p + 1;
            }
            free(d);
        }
        fprintf(f, "pictures = %u\n", pics);
        (void)pages;
        if (count) ++*count;
    }
    if (fclose(f) != 0 && ok) { set_err(err, err_size, "cannot write", toml_name); ok = 0; }
    free(t);
    if (map_base) return ok;                 /* the report's pictures come from Master of Arena */
    /* The income and expense report and its digits. */
    for (unsigned r = 63; r <= 65 && ok; ++r) {
        size_t n = 0;
        uint8_t *d = read_entry(unpacked_dir, "GG/COM/RTIM", r, &n);
        tim_view tv;
        if (d && tim_at(d, n, 0, &tv)) {
            snprintf(path, sizeof path, "%s/report-%u.png", out_dir, r);
            if (!write_tim_png(path, &tv, 0)) { set_err(err, err_size, "cannot write", path); ok = 0; }
        }
        for (unsigned k = 1; r == 64 && ok && k <= 2; ++k)
            if (d && tim_at(d, n, k, &tv)) {
                snprintf(path, sizeof path, "%s/report-digits%s.png", out_dir, k == 2 ? "-red" : "");
                if (!write_tim_png(path, &tv, 1)) { set_err(err, err_size, "cannot write", path); ok = 0; }
            }
        free(d);
    }
    return ok;
}

/* ---- the mission radio / COM lines (for mission specs: "message n") ----
 * FDAT 205 block 4 (counted from 0 over its u32-sized blocks; blocks 5 and
 * 6 differ only in the COM lines): u32 offset T to a table of 250 u16
 * offsets from the block's start, each a line in the game's own letters
 * (ACG1PLUS tools/mapping/missions/moa_mission_data.py decode_msg). Written
 * one per line: "<n> <text>", a line break in the text as '|'. */
static void radio_line(const uint8_t *b, size_t n, char *out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; i < n && b[i] && o + 8 < cap; ++i) {
        const uint8_t c = b[i];
        char ch = 0;
        if (c >= 0xAA && c <= 0xC3) ch = (char)('A' + c - 0xAA);
        else if (c >= 0xC4 && c <= 0xDD) ch = (char)('a' + c - 0xC4);
        else if (c >= 0x80 && c <= 0x89) ch = (char)('0' + c - 0x80);
        else if (c == 0x8B) ch = '-';
        else if (c == 0x8E) ch = '.';
        else if (c == 0x8F) ch = ',';
        else if (c == 0x90) ch = '?';
        else if (c == 0x91) ch = '!';
        else if (c == 0x98) ch = ':';
        else if (c == 0x9E) ch = '\'';
        else if (c == 0x0A) ch = '|';
        else if (c >= 0xF0 && i + 1 < n && acr_moa_region() == ACR_MOA_JP) {   /* Japanese disc: its own letters */
            const char *u = b[i + 1] >= 0x80 ? acr_moa_jp_letter((c - 0xF0u) * 128u + (b[i + 1] - 0x80u)) : NULL;
            ++i;
            if (u && o + 4 < cap) { memcpy(out + o, u, 3); o += 3; }
            continue;
        }
        else if (c == 0xF0 && i + 1 < n) { ch = b[i + 1] == 0x81 ? '<' : b[i + 1] == 0x82 ? '>' : ' '; ++i; }
        else if (c >= 0x20 && c < 0x7F) ch = (char)c;
        if (ch) out[o++] = ch;
    }
    out[o] = 0;
}

int acr_export_moa_radio(const char *unpacked_dir, const char *out_dir, char *err, size_t err_size) {
    char path[1200];
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/205.bin", unpacked_dir);
    size_t n = 0;
    uint8_t *d = read_all(path, &n);
    if (!d) { set_err(err, err_size, "cannot read", path); return 0; }
    size_t o = 0, at = 0, len = 0;
    for (int k = 0; k <= 4; ++k) {                       /* block 4 */
        if (o + 4 > n) { free(d); set_err(err, err_size, "radio lines not found in", path); return 0; }
        len = u32(d + o);
        at = o + 4;
        if (len > n - at) { free(d); set_err(err, err_size, "radio lines not found in", path); return 0; }
        o = at + len;
    }
    const size_t t = at + u32(d + at);
    if (len < 4 || t + 500 > at + len) { free(d); set_err(err, err_size, "radio lines not found in", path); return 0; }
    if (!make_dirs(out_dir)) { free(d); set_err(err, err_size, "cannot make", out_dir); return 0; }
    snprintf(path, sizeof path, "%s/radio-moa.txt", out_dir);
    FILE *f = fopen(path, "wb");
    if (!f) { free(d); set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# Master of Arena's mission radio and COM lines (FDAT 205 block 4), from your disc.\n"
               "# <n> <text>; '|' = a new line. Mission specs show them by number.\n");
    char line[1024];
    for (unsigned k = 0; k < 250; ++k) {
        const unsigned off = u16(d + t + 2 * k);
        if (!off || at + off >= at + len) continue;
        radio_line(d + at + off, len - off, line, sizeof line);
        fprintf(f, "%u %s\n", k, line);
    }
    free(d);
    if (fclose(f) != 0) { set_err(err, err_size, "cannot write", path); return 0; }
    return 1;
}

/* ---- how long each radio / COM line stays on screen (chat 4f) ----
 * Missions engine FDAT 207 (docs/missions/RUNNER.md "Radio"). A line's
 * box opens for 4 ticks (0x800593A8), types one letter a tick (0x800594D8;
 * letters are the bytes 0x80 and up, 0xF0 and up two bytes each, and
 * W<n> waits n ticks: 0x80058C4C), holds at least 31 ticks and longer
 * while its voice plays (0x80059534), then closes in 4 (0x8005959C). So
 * life = max(letters + 41, voice + 5) ticks. The voice is the first X<n>
 * (XA id 64 + n) or V<n> (176 + n: COM voice type 0, the type of block 4)
 * after the layout codes M L W C P; its length is the low 12 bits of its
 * u16 in the exe's XA table (0x80036C74, 36-byte records of 16 u16), times
 * 6 vertical blanks (0x80053BBC; the clock 0x80043C74 counts them,
 * 0x800166A0), only for one-shot clips (bit 15; the hold test
 * 0x80059570). A tick is 715 scanlines, a vertical blank 263. Writes
 * radio-ticks-moa.txt, "<n> <ticks>". Needs the boot program
 * (<out>/disc/SLUS_010.30, US disc only); without it, nothing written. */
static unsigned radio_number(const uint8_t *b, size_t n, size_t *i) {
    unsigned v = 0;
    while (*i < n && b[*i] >= '0' && b[*i] <= '9') v = v * 10 + (unsigned)(b[(*i)++] - '0');
    return v;
}

static unsigned radio_life(const uint8_t *b, size_t n, const uint8_t *xa) {
    size_t len = 0;
    while (len < n && b[len]) ++len;
    size_t i = 0;
    while (i < len && strchr("MmLlWwCcPp", b[i])) { ++i; (void)radio_number(b, len, &i); }   /* 0x800588A8 */
    int voice = -1;
    while (i < len && strchr("BbNnXxVv", b[i])) {                                         /* 0x800593D8 */
        const uint8_t c = b[i++];
        const unsigned v = radio_number(b, len, &i);
        if ((c == 'X' || c == 'x') && voice < 0) voice = 64 + (int)v;
        if ((c == 'V' || c == 'v') && voice < 0) voice = 176 + (int)v;
    }
    unsigned letters = 0;
    for (size_t k = i; k < len; ) {
        const uint8_t c = b[k++];
        if (c >= 0xF0) { ++letters; ++k; }
        else if (c >= 0x80) ++letters;
        else if (c == 'W' || c == 'w') letters += radio_number(b, len, &k);
    }
    unsigned life = letters + 41, said = 0;
    if (voice >= 0 && voice < 23 * 16) {
        const unsigned e = (unsigned)xa[(voice >> 4) * 36 + (voice & 15) * 2] |
                           (unsigned)xa[(voice >> 4) * 36 + (voice & 15) * 2 + 1] << 8;
        if (e & 0x8000) said = ((e & 0xFFF) * 6u * 263u + 714u) / 715u;
    }
    return said + 5 > life ? said + 5 : life;
}

int acr_export_moa_radio_ticks(const char *unpacked_dir, const char *out_dir, char *err, size_t err_size) {
    char path[1200];
    snprintf(path, sizeof path, "%s/../disc/%s", unpacked_dir, acr_moa_info()->exe);   /* SLPS_018.55 on the Japanese disc */
    size_t xn = 0;
    uint8_t *exe = read_all(path, &xn);
    const size_t xa_at = 0x800 + (acr_moa_info()->xa_table - 0x80011000u);
    if (!exe || xn < xa_at + 23 * 36) { free(exe); return 1; }   /* no boot program: the stand-in stays */
    const uint8_t *xa = exe + xa_at;
    int one_shot = 0;                                   /* the radio voices (ids 64-175) are one-shot */
    for (int k = 64; k < 176; ++k) one_shot += (xa[(k >> 4) * 36 + (k & 15) * 2 + 1] & 0x80) != 0;
    if (one_shot < 100) { free(exe); return 1; }
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/205.bin", unpacked_dir);
    size_t n = 0;
    uint8_t *d = read_all(path, &n);
    if (!d) { free(exe); set_err(err, err_size, "cannot read", path); return 0; }
    size_t o = 0, at = 0, len = 0;
    for (int k = 0; k <= 4; ++k) {                       /* block 4, as acr_export_moa_radio */
        if (o + 4 > n || (len = u32(d + o)) > n - o - 4) { free(d); free(exe); set_err(err, err_size, "radio lines not found in", path); return 0; }
        at = o + 4;
        o = at + len;
    }
    const size_t t = at + u32(d + at);
    if (len < 4 || t + 500 > at + len) { free(d); free(exe); set_err(err, err_size, "radio lines not found in", path); return 0; }
    if (!make_dirs(out_dir)) { free(d); free(exe); set_err(err, err_size, "cannot make", out_dir); return 0; }
    snprintf(path, sizeof path, "%s/radio-ticks-moa.txt", out_dir);
    FILE *f = fopen(path, "wb");
    if (!f) { free(d); free(exe); set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# How many ticks (22 a second) each radio / COM line stays on screen, from your disc.\n"
               "# <n> <ticks>; docs/missions/RUNNER.md \"Radio\".\n");
    for (unsigned k = 0; k < 250; ++k) {
        const unsigned off = u16(d + t + 2 * k);
        if (!off || off >= len) continue;
        fprintf(f, "%u %u\n", k, radio_life(d + at + off, len - off, xa));
    }
    free(d);
    free(exe);
    if (fclose(f) != 0) { set_err(err, err_size, "cannot write", path); return 0; }
    return 1;
}

/* ---- Master of Arena's mail (2026-12-02) ----
 * MIS.T entry 386 (docs/research/recomp/mapping/missions.md "MIS.T entry 386
 * layout"): 32 (kind, value) triggers at 0x000, 32-byte subjects ending in
 * '>' at 0x040, page records at 0x440 (u16[8] pictures, u16[8] text pages,
 * each MIS.T entry - 387, -1 none). A text page opens with "Sender: ...".
 * Written to mail-moa.toml; pictures as mail-MM-pic-n.png. */
int acr_export_moa_mail(const char *unpacked_dir, const char *out_dir, uint32_t *count, char *err, size_t err_size) {
    if (count) *count = 0;
    g_sjis = acr_moa_region() == ACR_MOA_JP;
    size_t tn = 0;
    uint8_t *t = read_entry(unpacked_dir, "GG/MS/MIS", 386, &tn);
    if (!t || tn < 0x840) { free(t); set_err(err, err_size, "the mail table (MIS.T entry 386) could not be read", unpacked_dir); return 0; }
    if (!make_dirs(out_dir)) { free(t); set_err(err, err_size, "cannot create", out_dir); return 0; }
    char path[1400];
    snprintf(path, sizeof path, "%s/mail-moa.toml", out_dir);
    FILE *f = fopen(path, "w");
    if (!f) { free(t); set_err(err, err_size, "cannot write", path); return 0; }
    fprintf(f, "# Master of Arena's mail, imported from your disc by acr-import (GG/MS/MIS.T 386 and 387+).\n"
               "# kind 0: arrives at chapter `value` or later; 1: when mission `value` is completed;\n"
               "# 2: when it is completed or failed; 255: never (unused slot).\n");
    int ok = 1;
    static char text[4096], body[8192];
    for (unsigned k = 0; k < 32 && ok; ++k) {
        const unsigned kind = t[2 * k], value = t[2 * k + 1];
        if (kind == 255) continue;
        char subject[100];
        short_text(t + 0x40 + 32 * k, 32, subject, sizeof subject);
        narrow_spaces(subject);
        const uint8_t *pg = t + 0x440 + 32 * k;
        char sender[128] = "";
        body[0] = 0;
        for (unsigned p = 0; p < 8; ++p) {
            const int16_t e = (int16_t)u16(pg + 16 + 2 * p);
            if (e < 0) continue;
            size_t dn = 0;
            uint8_t *d = read_entry(unpacked_dir, "GG/MS/MIS", 387u + (unsigned)e, &dn);
            if (!d) continue;
            page_text(d, dn, text, sizeof text);
            free(d);
            const char *b = text;
            /* the header line, then the text; Japanese disc: 発信： */
            const char *key = g_sjis ? "\xE7\x99\xBA\xE4\xBF\xA1" : "Sender:";
            if (!sender[0] && !strncmp(text, key, strlen(key))) {
                header_field(text, key, sender, sizeof sender);
                if (g_sjis) strip_colon(sender);
                b = strchr(text, '\n');
                b = b ? b + 1 : text + strlen(text);
                while (*b == ' ' || *b == '\n' || !strncmp(b, "\xE3\x80\x80", 3)) b += *b == ' ' || *b == '\n' ? 1 : 3;
            }
            if (body[0]) strncat(body, "\n\n", sizeof body - strlen(body) - 1);
            strncat(body, b, sizeof body - strlen(body) - 1);
        }
        narrow_spaces(body);
        {   /* the disc pads its lines with spaces: drop them before each line break */
            char *w = body;
            for (const char *r = body; *r; ++r) {
                if (*r == '\n')
                    for (;;) {   /* spaces, and the Japanese disc's full-width ones */
                        if (w > body && w[-1] == ' ') --w;
                        else if (w - body >= 3 && !strncmp(w - 3, "\xE3\x80\x80", 3)) w -= 3;
                        else break;
                    }
                *w++ = *r;
            }
            *w = 0;
        }
        fprintf(f, "\n[[mail]]\nindex    = %u\nkind     = %u\nvalue    = %u\nsender   = ", k, kind, value);
        put_string(f, sender);
        fputs("\nsubject  = ", f); put_string(f, subject);
        fputs("\nbody     = ", f); put_string(f, body);
        unsigned pics = 0;
        for (unsigned p = 0; p < 8; ++p) {
            const int16_t e = (int16_t)u16(pg + 2 * p);
            if (e < 0) continue;
            size_t dn = 0;
            uint8_t *d = read_entry(unpacked_dir, "GG/MS/MIS", 387u + (unsigned)e, &dn);
            tim_view tv;
            if (d && tim_at(d, dn, 0, &tv)) {
                snprintf(path, sizeof path, "%s/mail-%02u-pic-%u.png", out_dir, k, p);
                if (!write_tim_png(path, &tv, 0)) { set_err(err, err_size, "cannot write", path); ok = 0; }
                pics = p + 1;
            }
            free(d);
        }
        fprintf(f, "\npictures = %u\n", pics);
        if (count) ++*count;
    }
    if (fclose(f) != 0 && ok) { set_err(err, err_size, "cannot write", "mail-moa.toml"); ok = 0; }
    free(t);
    return ok;
}

int acr_export_moa_missions(const char *unpacked_dir, const char *out_dir, uint32_t *count,
                            char *err, size_t err_size) {
    return export_missions(&k_moa, unpacked_dir, out_dir, "missions.toml", "", 0, "Master of Arena", count, err, err_size) &&
           acr_export_moa_radio(unpacked_dir, out_dir, err, err_size) &&
           acr_export_moa_radio_ticks(unpacked_dir, out_dir, err, err_size) &&
           acr_export_moa_mail(unpacked_dir, out_dir, NULL, err, err_size);
}

int acr_export_pp_missions(const char *pp_unpacked_dir, const char *out_dir, uint32_t *count,
                           char *err, size_t err_size) {
    return export_missions(&k_pp, pp_unpacked_dir, out_dir, "missions-pp.toml", "pp-", ACR_PP_MISSION_MAP_BASE,
                           "Project Phantasma", count, err, err_size);
}
