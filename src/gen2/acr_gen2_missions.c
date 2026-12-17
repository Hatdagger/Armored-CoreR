/* [Gen2] See acr_gen2_missions.h. */
#include "acr_gen2_missions.h"

#include <stdlib.h>
#include <string.h>

/* "key = value" -> value (quotes taken off), 1 if the line is that key. */
static int key_is(const char *line, const char *key, char *val, size_t val_size) {
    const size_t k = strlen(key);
    if (strncmp(line, key, k) != 0) return 0;
    const char *p = line + k;
    while (*p == ' ' || *p == '\t') ++p;
    if (*p != '=') return 0;
    ++p;
    while (*p == ' ' || *p == '\t') ++p;
    size_t o = 0;
    if (*p == '"') {
        for (++p; *p && *p != '"' && *p != '\n'; ++p) {
            if (*p == '\\' && p[1]) ++p;
            if (o + 1 < val_size) val[o++] = *p;
        }
    } else
        for (; *p && *p != '\n' && *p != '\r' && *p != '#' && *p != ' '; ++p)
            if (o + 1 < val_size) val[o++] = *p;
    val[o] = '\0';
    return 1;
}

static void copy(char *out, size_t size, const char *in) {
    size_t n = strlen(in);
    if (n >= size) n = size - 1;
    memcpy(out, in, n);
    out[n] = '\0';
}

int acr_gen2_missions_parse(const char *text, acr_gen2_mission_list *out) {
    memset(out, 0, sizeof *out);
    if (!text) return 0;
    acr_gen2_mission *m = NULL;
    char v[64];
    for (const char *line = text; *line;) {
        while (*line == ' ' || *line == '\t') ++line;
        if (key_is(line, "mission", v, sizeof v)) {
            m = out->count < ACR_GEN2_MISSIONS_MAX ? &out->m[out->count++] : NULL;
            if (m) m->map = -1;
        } else if (m && key_is(line, "name", v, sizeof v)) {
            copy(m->name, sizeof m->name, v);
        } else if (m && key_is(line, "briefing", v, sizeof v)) {
            /* a file name only, no folders */
            if (!strchr(v, '/') && !strchr(v, '\\') && !strstr(v, "..")) copy(m->briefing, sizeof m->briefing, v);
        } else if (m && key_is(line, "map", v, sizeof v)) m->map = atoi(v);
        else if (m && key_is(line, "step", v, sizeof v)) m->step = atoi(v);
        else if (m && key_is(line, "fixed", v, sizeof v)) m->fixed = atoi(v);
        else if (m && key_is(line, "advance", v, sizeof v)) m->advance = atol(v);
        else if (m && key_is(line, "reward", v, sizeof v)) m->reward = atol(v);
        const char *nl = strchr(line, '\n');
        if (!nl) break;
        line = nl + 1;
    }
    /* a mission without a map can't be flown: dropped */
    int n = 0;
    for (int i = 0; i < out->count; ++i)
        if (out->m[i].map > 0) out->m[n++] = out->m[i];
    out->count = n;
    return n;
}

int acr_gen2_briefing_pages(char *text, const char **page, int max) {
    if (!text || max <= 0) return 0;
    int n = 0;
    page[n++] = text;
    for (char *p = text; *p;) {
        char *nl = strchr(p, '\n');
        const size_t len = nl ? (size_t)(nl - p) : strlen(p);
        if (len >= 5 && !strncmp(p, "@PAGE", 5) && (len == 5 || p[5] == '\r')) {
            if (p > text) p[-1] = '\0';   /* the page before ends at the line break */
            *p = '\0';
            if (!nl) break;
            if (n < max) page[n++] = nl + 1;
            else { *nl = '\0'; break; }
        }
        if (!nl) break;
        p = nl + 1;
    }
    /* trim a final newline off each page */
    for (int i = 0; i < n; ++i) {
        char *e = (char *)page[i] + strlen(page[i]);
        while (e > page[i] && (e[-1] == '\n' || e[-1] == '\r')) *--e = '\0';
    }
    return n;
}
