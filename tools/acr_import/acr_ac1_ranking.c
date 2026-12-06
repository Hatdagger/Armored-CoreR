/* Armored Core (AC1): the Raven ranking -> ranking.toml. See acr_ac1_ranking.h. */
#include "acr_ac1_ranking.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MODULE_BASE 0x8004ADA0u   /* FDAT 201's load address */
#define TABLE_AT    0x73228u
#define RECORD      16u

static void set_err(char *err, size_t n, const char *what, const char *path) {
    if (err && n) snprintf(err, n, "%s%s%s", what, path ? ": " : "", path ? path : "");
}

static uint8_t *load(const char *path, size_t *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = n > 0 ? malloc((size_t)n + 1) : NULL;
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    if (d) { d[n] = 0; *size = (size_t)n; }
    return d;
}

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* A '>'-ended name at RAM address `addr` in the module, as plain ASCII. */
static int name_at(const uint8_t *m, size_t size, uint32_t addr, char *out, size_t cap) {
    if (addr < MODULE_BASE || addr - MODULE_BASE >= size) return 0;
    size_t o = addr - MODULE_BASE, n = 0;
    for (; o < size && m[o] && m[o] != '>'; ++o) {
        if (m[o] < 0x20 || m[o] > 0x7E || n + 1 >= cap) return 0;
        out[n++] = (char)m[o];
    }
    out[n] = 0;
    return n > 0;
}

/* A TOML string's inside: quotes and backslashes escaped. */
static void put_str(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; ++s) {
        if (*s == '"' || *s == '\\') fputc('\\', f);
        fputc(*s, f);
    }
    fputc('"', f);
}

int acr_export_ac1_ranking(const char *ac1_unpacked, const char *out_file, uint32_t *count, char *err, size_t err_size) {
    char path[1200];
    snprintf(path, sizeof path, "%s/GG/COM/FDAT/201.bin", ac1_unpacked);
    size_t size = 0;
    uint8_t *m = load(path, &size);
    if (!m) { set_err(err, err_size, "cannot read", path); return 0; }
    if (size < TABLE_AT + RECORD * (ACR_AC1_RAVENS + 1)) { free(m); set_err(err, err_size, "too short for the ranking table", path); return 0; }
    FILE *f = fopen(out_file, "wb");
    if (!f) { free(m); set_err(err, err_size, "cannot write", out_file); return 0; }
    fprintf(f, "# Armored Core (AC1) Raven ranking, read from your disc by acr-import\n"
               "# (FDAT 201 +0x73228, MENU_TIM 11-41; docs/AC1-WORKBENCH.md).\n"
               "# portrait = the MENU_TIM entry in unpacked/GG/MS/MENU_TIM (an 8-bit TIM).\n");
    uint32_t n = 0;
    int ok = 1;
    for (unsigned r = 0; r < ACR_AC1_RAVENS && ok; ++r) {
        const uint8_t *rec = m + TABLE_AT + r * RECORD;
        char pilot[40], ac[40];
        const uint32_t portrait = u32(rec + 8), points = u32(rec + 12);
        if (!name_at(m, size, u32(rec), pilot, sizeof pilot) || !name_at(m, size, u32(rec + 4), ac, sizeof ac) ||
            portrait > 15 || points > 100000) {
            set_err(err, err_size, "the ranking table isn't where AC1 (USA) keeps it", path);
            ok = 0;
            break;
        }
        /* the profile text: lines joined by spaces, up to the '>' */
        char text[400] = "", tpath[1200];
        snprintf(tpath, sizeof tpath, "%s/GG/MS/MENU_TIM/%03u.bin", ac1_unpacked, ACR_AC1_PROFILE_FIRST + r);
        size_t tn = 0;
        uint8_t *t = load(tpath, &tn);
        if (t) {
            size_t o = 0;
            for (size_t i = 0; i < tn && t[i] && t[i] != '>' && o + 2 < sizeof text; ++i) {
                const uint8_t c = t[i];
                if (c == '\r') continue;
                if (c == '\n') { if (o && text[o - 1] != ' ') text[o++] = ' '; continue; }
                if (c >= 0x20 && c <= 0x7E) text[o++] = (char)c;
            }
            while (o && text[o - 1] == ' ') --o;
            text[o] = 0;
            free(t);
        }
        fprintf(f, "\n[[raven]]\nrank = %u\npilot = ", r + 1);
        put_str(f, pilot);
        fprintf(f, "\nac = ");
        put_str(f, ac);
        fprintf(f, "\npoints = %u\nportrait = %u\nprofile = ", (unsigned)points, (unsigned)(ACR_AC1_PORTRAIT_FIRST + portrait));
        put_str(f, text);
        fputc('\n', f);
        ++n;
    }
    free(m);
    if (fclose(f) != 0) ok = 0;
    if (!ok) { remove(out_file); return 0; }
    if (count) *count = n;
    return 1;
}
