/* Armored-CoreR's own mission maps from the disc maps' tiles (acr_kitbash.h,
 * docs/maps/KITBASH.md). */
#include "acr_kitbash.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define KB_MKDIR(p) _mkdir(p)
#else
#define KB_MKDIR(p) mkdir(p, 0755)
#endif

#define KB_SOURCES   4
#define KB_MODELS    1024
#define KB_MTLS      64
#define KB_NEW_MTLS  16      /* acr_model.h ACR_MTL_MAX: a stage's visual.mtl holds 16 */
#define KB_CORNERS   8
#define KB_PLACES    2048
#define KB_PATH      1200

static void set_err(char *err, size_t n, const char *a, const char *b) {
    if (err && n) snprintf(err, n, "%s%s%s", a, b ? " " : "", b ? b : "");
}

static char *read_text(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (t) {
        const size_t got = fread(t, 1, (size_t)n, f);
        t[got] = 0;
        if (len) *len = got;
    }
    fclose(f);
    return t;
}

static int copy_file(const char *from, const char *to) {
    size_t n = 0;
    FILE *f = fopen(from, "rb");
    if (!f) return 0;
    FILE *o = fopen(to, "wb");
    if (!o) { fclose(f); return 0; }
    char buf[65536];
    int ok = 1;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        if (fwrite(buf, 1, n, o) != n) { ok = 0; break; }
    fclose(f);
    if (fclose(o) != 0) ok = 0;
    return ok;
}

/* ---- a source stage ---- */

typedef struct karea { int32_t lo[3], hi[3], c[3]; int q, model, light; } karea;
typedef struct kface { int mtl, k, n, v[KB_CORNERS], t[KB_CORNERS]; } kface;
typedef struct cface { int n, v[KB_CORNERS]; } cface;

typedef struct ksrc {
    int id;
    karea *area; int areas;
    char *model_text[KB_MODELS];      /* a model's v / p lines */
    int model_v[KB_MODELS], model_p[KB_MODELS];
    float (*v)[6]; int nv, has_col;
    float (*t)[2]; int nt;
    kface *face; int nface; int *face_area;
    int *area_first, *area_list;      /* faces of an area: area_list[area_first[a] .. area_first[a + 1]) */
    float (*cv)[3]; int ncv;
    cface *cf; int ncf; int *cf_area;
    int *carea_first, *carea_list;
    char mtl_name[KB_MTLS][48], mtl_tex[KB_MTLS][128], mtl_kd[KB_MTLS][64];
    int mtls;
    char set_line[32][320]; int set_ok[32];
} ksrc;

static void src_free(ksrc *s) {
    free(s->area);
    for (int i = 0; i < KB_MODELS; ++i) free(s->model_text[i]);
    free(s->v); free(s->t); free(s->face); free(s->face_area); free(s->area_first); free(s->area_list);
    free(s->cv); free(s->cf); free(s->cf_area); free(s->carea_first); free(s->carea_list);
    memset(s, 0, sizeof *s);
}

static int grow(void **p, int *cap, int need, size_t size) {
    if (need <= *cap) return 1;
    int n = *cap ? *cap * 2 : 256;
    while (n < need) n *= 2;
    void *q = realloc(*p, (size_t)n * size);
    if (!q) return 0;
    *p = q;
    *cap = n;
    return 1;
}

/* "o areaN-..." -> N, or -1 */
static int group_area(const char *s) {
    if (strncmp(s, "o area", 6)) return -1;
    char *e;
    const long a = strtol(s + 6, &e, 10);
    return e > s + 6 && a >= 0 && a < 32768 ? (int)a : -1;
}

/* "o areaN-modelM-K" -> K (0 when not there) */
static int group_k(const char *s) {
    const char *m = strstr(s, "-model");
    if (!m) return 0;
    m = strchr(m + 6, '-');
    return m ? atoi(m + 1) : 0;
}

static void index_faces(int areas, int n, const int *area_of, int **first, int **list) {
    *first = calloc((size_t)areas + 2, sizeof **first);
    *list = malloc(((size_t)n + 1) * sizeof **list);
    if (!*first || !*list) return;
    for (int i = 0; i < n; ++i) if (area_of[i] >= 0 && area_of[i] < areas) ++(*first)[area_of[i] + 1];
    for (int a = 0; a < areas; ++a) (*first)[a + 1] += (*first)[a];
    int *at = calloc((size_t)areas + 1, sizeof *at);
    if (!at) return;
    for (int i = 0; i < n; ++i) {
        const int a = area_of[i];
        if (a >= 0 && a < areas) (*list)[(*first)[a] + at[a]++] = i;
    }
    free(at);
}

static int load_source(ksrc *s, const char *stages_dir, int id, char *err, size_t err_size) {
    char path[KB_PATH];
    memset(s, 0, sizeof *s);
    s->id = id;
    /* collision.txt: the areas and the models */
    snprintf(path, sizeof path, "%s/%02d/collision.txt", stages_dir, id);
    char *t = read_text(path, NULL);
    if (!t) { set_err(err, err_size, "no", path); return -1; }
    int cap_a = 0, cur = -1;
    size_t cur_len = 0, cur_cap = 0;
    for (char *p = t; *p; ) {
        char *e = strchr(p, '\n');
        if (e) *e = 0;
        if (!strncmp(p, "area ", 5)) {
            long v[11];
            char *q = p + 5, *end;
            int k = 0;
            for (; k < 11; ++k) { v[k] = strtol(q, &end, 10); if (end == q) break; q = end; }
            if (k == 11 && grow((void **)&s->area, &cap_a, s->areas + 1, sizeof *s->area)) {
                karea *a = &s->area[s->areas++];
                for (int j = 0; j < 3; ++j) { a->lo[j] = (int32_t)v[j]; a->hi[j] = (int32_t)v[3 + j]; a->c[j] = (int32_t)v[6 + j]; }
                a->q = (int)(v[9] & 3);
                a->model = (int)v[10];
                a->light = 0;
            }
            cur = -1;
        } else if (!strncmp(p, "model ", 6)) {
            long m = 0, nv = 0, np = 0;
            if (sscanf(p + 6, "%ld %ld %ld", &m, &nv, &np) == 3 && m >= 0 && m < KB_MODELS) {
                cur = (int)m;
                s->model_v[cur] = (int)nv;
                s->model_p[cur] = (int)np;
                free(s->model_text[cur]);
                s->model_text[cur] = NULL;
                cur_len = cur_cap = 0;
            } else cur = -1;
        } else if (cur >= 0 && (p[0] == 'v' || p[0] == 'p') && p[1] == ' ') {
            const size_t n = strlen(p);
            if (cur_len + n + 2 > cur_cap) {
                cur_cap = (cur_len + n + 2) * 2;
                char *nt = realloc(s->model_text[cur], cur_cap);
                if (!nt) { free(t); set_err(err, err_size, "out of memory", NULL); return 0; }
                s->model_text[cur] = nt;
            }
            memcpy(s->model_text[cur] + cur_len, p, n);
            cur_len += n;
            s->model_text[cur][cur_len++] = '\n';
            s->model_text[cur][cur_len] = 0;
        }
        if (!e) break;
        p = e + 1;
    }
    free(t);
    if (!s->areas) { set_err(err, err_size, "no areas in", path); return 0; }

    /* lights.txt: the sets, and each area's (its area lines in area order) */
    snprintf(path, sizeof path, "%s/%02d/lights.txt", stages_dir, id);
    if ((t = read_text(path, NULL))) {
        int ai = 0;
        for (char *p = t; *p; ) {
            char *e = strchr(p, '\n');
            if (e) *e = 0;
            if (!strncmp(p, "set ", 4)) {
                const int n = atoi(p + 4);
                if (n >= 0 && n < 32) {
                    const char *rest = strchr(p + 4, ' ');
                    snprintf(s->set_line[n], sizeof s->set_line[n], "%s", rest ? rest + 1 : "");
                    s->set_ok[n] = 1;
                }
            } else if (!strncmp(p, "area ", 5)) {
                long v[7];
                char *q = p + 5, *end;
                int k = 0;
                for (; k < 7; ++k) { v[k] = strtol(q, &end, 10); if (end == q) break; q = end; }
                if (k == 7 && ai < s->areas && v[6] >= 0 && v[6] < 32) s->area[ai].light = (int)v[6];
                ++ai;
            }
            if (!e) break;
            p = e + 1;
        }
        free(t);
    }

    /* visual.mtl */
    snprintf(path, sizeof path, "%s/%02d/visual.mtl", stages_dir, id);
    if ((t = read_text(path, NULL))) {
        int m = -1;
        for (char *p = t; *p; ) {
            char *e = strchr(p, '\n');
            if (e) *e = 0;
            char *r = strchr(p, '\r');
            if (r) *r = 0;
            if (!strncmp(p, "newmtl ", 7) && s->mtls < KB_MTLS) {
                m = s->mtls++;
                snprintf(s->mtl_name[m], sizeof s->mtl_name[m], "%s", p + 7);
                s->mtl_tex[m][0] = s->mtl_kd[m][0] = 0;
            } else if (m >= 0 && !strncmp(p, "map_Kd ", 7)) {
                snprintf(s->mtl_tex[m], sizeof s->mtl_tex[m], "%s", p + 7);
            } else if (m >= 0 && !strncmp(p, "Kd ", 3)) {
                snprintf(s->mtl_kd[m], sizeof s->mtl_kd[m], "%s", p);
            }
            if (!e) break;
            p = e + 1;
        }
        free(t);
    }

    /* visual.obj: faces by area */
    snprintf(path, sizeof path, "%s/%02d/visual.obj", stages_dir, id);
    if (!(t = read_text(path, NULL))) { set_err(err, err_size, "no", path); return -1; }
    {
        int cap_v = 0, cap_t = 0, cap_f = 0, cap_fa = 0, area = -1, k = 0, mtl = 0;
        for (char *p = t; *p; ) {
            char *e = strchr(p, '\n');
            if (e) *e = 0;
            if (p[0] == 'v' && p[1] == ' ') {
                if (!grow((void **)&s->v, &cap_v, s->nv + 1, sizeof *s->v)) break;
                float *o = s->v[s->nv++];
                o[3] = o[4] = o[5] = 0.5f;
                const int got = sscanf(p + 2, "%f %f %f %f %f %f", &o[0], &o[1], &o[2], &o[3], &o[4], &o[5]);
                if (got >= 6) s->has_col = 1;
            } else if (p[0] == 'v' && p[1] == 't' && p[2] == ' ') {
                if (!grow((void **)&s->t, &cap_t, s->nt + 1, sizeof *s->t)) break;
                float *o = s->t[s->nt++];
                o[0] = o[1] = 0;
                sscanf(p + 3, "%f %f", &o[0], &o[1]);
            } else if (!strncmp(p, "o ", 2)) {
                area = group_area(p);
                k = group_k(p);
            } else if (!strncmp(p, "usemtl ", 7)) {
                mtl = 0;
                for (int i = 0; i < s->mtls; ++i) if (!strcmp(s->mtl_name[i], p + 7)) { mtl = i; break; }
            } else if (p[0] == 'f' && p[1] == ' ') {
                if (!grow((void **)&s->face, &cap_f, s->nface + 1, sizeof *s->face) ||
                    !grow((void **)&s->face_area, &cap_fa, s->nface + 1, sizeof *s->face_area)) break;
                kface *f = &s->face[s->nface];
                memset(f, 0, sizeof *f);
                f->mtl = mtl;
                f->k = k;
                for (char *q = p + 2; *q && f->n < KB_CORNERS; ) {
                    while (*q == ' ') ++q;
                    if (!*q || *q == '\r') break;
                    char *end;
                    const long vi = strtol(q, &end, 10);
                    if (end == q) break;
                    long ti = 0;
                    q = end;
                    if (*q == '/') { ++q; ti = strtol(q, &end, 10); if (end != q) q = end; else ti = 0; }
                    while (*q && *q != ' ') ++q;
                    f->v[f->n] = (int)vi - 1;
                    f->t[f->n] = (int)ti - 1;
                    ++f->n;
                }
                if (f->n >= 3) s->face_area[s->nface++] = area;
            }
            if (!e) break;
            p = e + 1;
        }
    }
    free(t);
    index_faces(s->areas, s->nface, s->face_area, &s->area_first, &s->area_list);

    /* collision.obj (the stand-in rules and the stage's bounds) */
    snprintf(path, sizeof path, "%s/%02d/collision.obj", stages_dir, id);
    if (!(t = read_text(path, NULL))) { set_err(err, err_size, "no", path); return -1; }
    {
        int cap_v = 0, cap_f = 0, cap_fa = 0, area = -1;
        for (char *p = t; *p; ) {
            char *e = strchr(p, '\n');
            if (e) *e = 0;
            if (p[0] == 'v' && p[1] == ' ') {
                if (!grow((void **)&s->cv, &cap_v, s->ncv + 1, sizeof *s->cv)) break;
                float *o = s->cv[s->ncv++];
                o[0] = o[1] = o[2] = 0;
                sscanf(p + 2, "%f %f %f", &o[0], &o[1], &o[2]);
            } else if (!strncmp(p, "o ", 2)) {
                area = group_area(p);
            } else if (p[0] == 'f' && p[1] == ' ') {
                if (!grow((void **)&s->cf, &cap_f, s->ncf + 1, sizeof *s->cf) ||
                    !grow((void **)&s->cf_area, &cap_fa, s->ncf + 1, sizeof *s->cf_area)) break;
                cface *f = &s->cf[s->ncf];
                f->n = 0;
                for (char *q = p + 2; *q && f->n < KB_CORNERS; ) {
                    while (*q == ' ') ++q;
                    char *end;
                    const long vi = strtol(q, &end, 10);
                    if (end == q) break;
                    q = end;
                    while (*q && *q != ' ') ++q;
                    f->v[f->n++] = (int)vi - 1;
                }
                if (f->n >= 3) s->cf_area[s->ncf++] = area;
            }
            if (!e) break;
            p = e + 1;
        }
    }
    free(t);
    index_faces(s->areas, s->ncf, s->cf_area, &s->carea_first, &s->carea_list);
    if (!s->area_first || !s->area_list || !s->carea_first || !s->carea_list) {
        set_err(err, err_size, "out of memory", NULL);
        return 0;
    }
    return 1;
}

/* ---- the recipe ---- */

typedef struct place { int src, area, dq, px, pz, tx, tz, dy; } place;

typedef struct recipe {
    int id, version, sky;
    char name[64];
    int32_t drop[4], start[2][4], play[4];
    int has_drop, has_start[2], has_play;
    int src_id[KB_SOURCES], sources;
    /* ops in file order: 'c' copy, 'f' fill, 't' tile */
    struct { char op; long v[24]; int n; } op[256];
    int ops;
} recipe;

static int read_ints(const char *p, const char *e, long *v, int max) {
    int n = 0;
    while (p < e && n < max) {
        while (p < e && !(*p == '-' || (*p >= '0' && *p <= '9'))) ++p;
        if (p >= e) break;
        char *end;
        v[n++] = strtol(p, &end, 10);
        p = end;
    }
    return n;
}

static int recipe_src(recipe *r, int id) {
    for (int i = 0; i < r->sources; ++i) if (r->src_id[i] == id) return i;
    if (r->sources >= KB_SOURCES) return -1;
    r->src_id[r->sources] = id;
    return r->sources++;
}

static int parse_recipe(const char *text, size_t len, recipe *r, char *err, size_t err_size) {
    memset(r, 0, sizeof *r);
    r->sky = -1;
    const char *end = text + len;
    for (const char *p = text; p < end; ) {
        const char *e = memchr(p, '\n', (size_t)(end - p));
        if (!e) e = end;
        const char *q = p;
        while (q < e && (*q == ' ' || *q == '\t')) ++q;
        const char *eq = memchr(q, '=', (size_t)(e - q));
        if (q < e && *q != '#' && eq) {
            char key[32] = "";
            size_t kl = 0;
            for (const char *k = q; k < eq && *k != ' ' && kl < sizeof key - 1; ++k) key[kl++] = *k;
            key[kl] = 0;
            const char *val = eq + 1;
            const char *hash = memchr(val, '#', (size_t)(e - val));
            const char *ve = hash && !memchr(val, '"', (size_t)(hash - val)) ? hash : e;
            long v[24];
            const int n = read_ints(val, ve, v, 24);
            if (!strcmp(key, "id") && n == 1) r->id = (int)v[0];
            else if (!strcmp(key, "version") && n == 1) r->version = (int)v[0];
            else if (!strcmp(key, "sky") && n == 1) r->sky = (int)v[0];
            else if (!strcmp(key, "name")) {
                const char *a = memchr(val, '"', (size_t)(e - val));
                const char *b = a ? memchr(a + 1, '"', (size_t)(e - a - 1)) : NULL;
                if (a && b) snprintf(r->name, sizeof r->name, "%.*s", (int)(b - a - 1), a + 1);
            } else if ((!strcmp(key, "drop") || !strcmp(key, "start_1") || !strcmp(key, "start_2")) && n == 4) {
                int32_t *o = key[0] == 'd' ? r->drop : r->start[key[6] - '1'];
                for (int k = 0; k < 4; ++k) o[k] = (int32_t)v[k];
                if (key[0] == 'd') r->has_drop = 1; else r->has_start[key[6] - '1'] = 1;
            } else if (!strcmp(key, "area") && n == 4) {
                for (int k = 0; k < 4; ++k) r->play[k] = (int32_t)v[k];
                r->has_play = 1;
            } else if ((!strcmp(key, "copy") && n >= 8) || (!strcmp(key, "pick") && n >= 10) || (!strcmp(key, "fill") && n == 8) ||
                       (!strcmp(key, "tile") && (n == 5 || n == 6))) {
                if (r->ops >= (int)(sizeof r->op / sizeof r->op[0])) { set_err(err, err_size, "too many ops in recipe", r->name); return 0; }
                if (recipe_src(r, (int)v[0]) < 0) { set_err(err, err_size, "too many source stages in", r->name); return 0; }
                r->op[r->ops].op = key[0] == 'p' ? 'p' : key[0];
                memcpy(r->op[r->ops].v, v, sizeof v);
                r->op[r->ops].n = n;
                ++r->ops;
            } else {
                char line[96];
                snprintf(line, sizeof line, "%.*s", (int)(e - q > 80 ? 80 : e - q), q);
                set_err(err, err_size, "recipe line not understood:", line);
                return 0;
            }
        }
        p = e < end ? e + 1 : end;
    }
    if (r->id < ACR_KITBASH_FIRST || r->id > ACR_KITBASH_PLAYER_LAST || !r->ops || !r->has_drop) {
        set_err(err, err_size, "recipe needs an id 170-209, a drop and at least one copy / fill / tile:", r->name);
        return 0;
    }
    return 1;
}

/* ---- placing ---- */

static void turnf(int k, double x, double z, double *ox, double *oz) {
    switch (k & 3) {
    case 1: *ox = -z; *oz = x; break;
    case 2: *ox = -x; *oz = -z; break;
    case 3: *ox = z; *oz = -x; break;
    default: *ox = x; *oz = z; break;
    }
}

/* game point -> placed game point */
static void place_point(const place *pl, double x, double y, double z, double out[3]) {
    double rx, rz;
    turnf(pl->dq, x - pl->px, z - pl->pz, &rx, &rz);
    out[0] = rx + pl->tx;
    out[1] = y + pl->dy;
    out[2] = rz + pl->tz;
}

static void place_area(const place *pl, const karea *a, karea *o) {
    *o = *a;
    double c[3], l[3], h[3];
    place_point(pl, a->c[0], a->c[1], a->c[2], c);
    place_point(pl, a->lo[0], a->lo[1], a->lo[2], l);
    place_point(pl, a->hi[0], a->hi[1], a->hi[2], h);
    for (int k = 0; k < 3; ++k) {
        o->c[k] = (int32_t)(c[k] < 0 ? c[k] - 0.5 : c[k] + 0.5);
        const double lo = l[k] < h[k] ? l[k] : h[k], hi = l[k] < h[k] ? h[k] : l[k];
        o->lo[k] = (int32_t)(lo < 0 ? lo - 0.5 : lo + 0.5);
        o->hi[k] = (int32_t)(hi < 0 ? hi - 0.5 : hi + 0.5);
    }
    o->q = (a->q + pl->dq) & 3;
}

static int fits16(const karea *a) {
    for (int k = 0; k < 3; ++k)
        if (a->lo[k] < -32768 || a->hi[k] > 32767 || a->c[k] < -32768 || a->c[k] > 32767) return 0;
    return 1;
}

/* A fill cell is taken when an earlier area at least half a cell wide and
 * deep covers its centre (edges included: four quarter tiles meet there).
 * Props (barrels, small sheds) are smaller and keep the ground under them. */
static int occupied(const karea *placed, int n, int32_t x, int32_t z, int32_t cell) {
    for (int i = 0; i < n; ++i) {
        const karea *a = &placed[i];
        if (a->hi[0] - a->lo[0] < cell / 2 || a->hi[2] - a->lo[2] < cell / 2) continue;
        if (x >= a->lo[0] && x <= a->hi[0] && z >= a->lo[2] && z <= a->hi[2]) return 1;
    }
    return 0;
}

static int make_dir(const char *p) { return KB_MKDIR(p) == 0 || errno == EEXIST; }

int acr_kitbash_build(const char *text, size_t len, const char *stages_dir, char *err, size_t err_size) {
    static recipe r;
    if (!parse_recipe(text, len, &r, err, err_size)) return 0;
    ksrc *src = calloc(KB_SOURCES, sizeof *src);
    place *pl = malloc(KB_PLACES * sizeof *pl);
    karea *out = malloc(KB_PLACES * sizeof *out);
    int ret = 0, np = 0;
    FILE *f = NULL;
    if (!src || !pl || !out) { set_err(err, err_size, "out of memory", NULL); goto done; }
    for (int i = 0; i < r.sources; ++i) {
        const int got = load_source(&src[i], stages_dir, r.src_id[i], err, err_size);
        if (got != 1) { ret = got; goto done; }
    }
    /* the placements, in recipe order */
    for (int o = 0; o < r.ops; ++o) {
        const long *v = r.op[o].v;
        const int si = recipe_src(&r, (int)v[0]);
        const ksrc *s = &src[si];
        if (r.op[o].op == 'c' || r.op[o].op == 'p') {
            /* copy = [src, x0, z0, x1, z1, tx, tz, turns, dy, models left out...]
             * pick = [src, x0, z0, x1, z1, tx, tz, turns, dy, models taken...] */
            const long x0 = v[1] < v[3] ? v[1] : v[3], x1 = v[1] < v[3] ? v[3] : v[1];
            const long z0 = v[2] < v[4] ? v[2] : v[4], z1 = v[2] < v[4] ? v[4] : v[2];
            for (int a = 0; a < s->areas; ++a) {
                const karea *A = &s->area[a];
                if (A->c[0] < x0 || A->c[0] > x1 || A->c[2] < z0 || A->c[2] > z1) continue;
                int listed = 0;
                for (int k = 9; k < r.op[o].n; ++k) if (v[k] == A->model) listed = 1;
                if (r.op[o].op == 'p' ? !listed : listed) continue;
                if (np >= KB_PLACES) { set_err(err, err_size, "too many areas in", r.name); goto done; }
                pl[np] = (place){ si, a, (int)(v[7] & 3), (int)((x0 + x1) / 2), (int)((z0 + z1) / 2), (int)v[5], (int)v[6],
                                  r.op[o].n > 8 ? (int)v[8] : 0 };
                place_area(&pl[np], A, &out[np]);
                ++np;
            }
        } else if (r.op[o].op == 't') {   /* tile = [src, area, x, z, turns, dy] */
            if (v[1] < 0 || v[1] >= s->areas) { set_err(err, err_size, "tile: no such area in", r.name); goto done; }
            const karea *A = &s->area[v[1]];
            if (np >= KB_PLACES) { set_err(err, err_size, "too many areas in", r.name); goto done; }
            pl[np] = (place){ si, (int)v[1], (int)(v[4] & 3), A->c[0], A->c[2], (int)v[2], (int)v[3], r.op[o].n > 5 ? (int)v[5] : 0 };
            place_area(&pl[np], A, &out[np]);
            ++np;
        } else {   /* fill = [src, area, x0, z0, x1, z1, step, turns]: every free cell */
            if (v[1] < 0 || v[1] >= s->areas || v[6] <= 0) { set_err(err, err_size, "fill: bad area or step in", r.name); goto done; }
            const karea *A = &s->area[v[1]];
            const int filled = np;   /* cells taken by earlier ops only */
            for (long z = v[3]; z <= v[5]; z += v[6])
                for (long x = v[2]; x <= v[4]; x += v[6]) {
                    if (occupied(out, filled, (int32_t)x, (int32_t)z, (int32_t)v[6])) continue;
                    if (np >= KB_PLACES) { set_err(err, err_size, "too many areas in", r.name); goto done; }
                    pl[np] = (place){ si, (int)v[1], (int)(v[7] & 3), A->c[0], A->c[2], (int)x, (int)z, 0 };
                    place_area(&pl[np], A, &out[np]);
                    ++np;
                }
        }
    }
    for (int i = 0; i < np; ++i)
        if (!fits16(&out[i])) { set_err(err, err_size, "an area is past +-32767 (the game's 16-bit words) in", r.name); goto done; }

    /* models: (source, model) -> new number */
    static int model_new[KB_SOURCES][KB_MODELS];
    for (int i = 0; i < KB_SOURCES; ++i) for (int m = 0; m < KB_MODELS; ++m) model_new[i][m] = -1;
    int models = 0;
    for (int i = 0; i < np; ++i) {
        const int m = src[pl[i].src].area[pl[i].area].model;
        if (m < 0 || m >= KB_MODELS || model_new[pl[i].src][m] >= 0) continue;
        if (models >= KB_MODELS) { set_err(err, err_size, "too many models in", r.name); goto done; }
        model_new[pl[i].src][m] = models++;
    }
    /* light sets: (source, set) -> new number, the same set once */
    static int set_new[KB_SOURCES][32];
    char new_set[32][320];
    int sets = 0;
    for (int i = 0; i < KB_SOURCES; ++i) for (int k = 0; k < 32; ++k) set_new[i][k] = -1;
    for (int i = 0; i < np; ++i) {
        const ksrc *s = &src[pl[i].src];
        const int l = s->area[pl[i].area].light;
        if (!s->set_ok[l] || set_new[pl[i].src][l] >= 0) continue;
        int found = -1;
        for (int k = 0; k < sets; ++k) if (!strcmp(new_set[k], s->set_line[l])) { found = k; break; }
        if (found < 0 && sets < 32) { found = sets; snprintf(new_set[sets++], sizeof new_set[0], "%s", s->set_line[l]); }
        set_new[pl[i].src][l] = found < 0 ? 0 : found;
    }
    /* materials actually used: (source, material) -> new number */
    static int mtl_new[KB_SOURCES][KB_MTLS];
    int mtl_src[KB_NEW_MTLS], mtl_old[KB_NEW_MTLS], mtls = 0;
    for (int i = 0; i < KB_SOURCES; ++i) for (int k = 0; k < KB_MTLS; ++k) mtl_new[i][k] = -1;
    for (int i = 0; i < np; ++i) {
        const ksrc *s = &src[pl[i].src];
        for (int j = s->area_first[pl[i].area]; j < s->area_first[pl[i].area + 1]; ++j) {
            const int m = s->face[s->area_list[j]].mtl;
            if (mtl_new[pl[i].src][m] >= 0) continue;
            if (mtls >= KB_NEW_MTLS) { set_err(err, err_size, "more than 16 materials (textures) in", r.name); goto done; }
            mtl_src[mtls] = pl[i].src;
            mtl_old[mtls] = m;
            mtl_new[pl[i].src][m] = mtls++;
        }
    }

    char dir[KB_PATH], path[KB_PATH + 64], from[KB_PATH + 64];
    snprintf(dir, sizeof dir, "%s/%02d", stages_dir, r.id);
    if (!make_dir(stages_dir) || !make_dir(dir)) { set_err(err, err_size, "cannot create", dir); goto done; }

    /* collision.txt */
    snprintf(path, sizeof path, "%s/collision.txt", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    fprintf(f, "# Armored-CoreR map %d (%s): areas taken from the disc maps' own tiles by recipe\n"
               "# (data/maps/acr, tools/acr_import/acr_kitbash.c). Same layout as acr-import's:\n"
               "# game axes (x not mirrored, y down). area: box, centre, quarter turns, model.\n", r.id, r.name);
    for (int i = 0; i < np; ++i) {
        const karea *a = &out[i];
        const int m = src[pl[i].src].area[pl[i].area].model;
        fprintf(f, "area %d %d %d %d %d %d %d %d %d %d %d\n", a->lo[0], a->lo[1], a->lo[2], a->hi[0], a->hi[1], a->hi[2],
                a->c[0], a->c[1], a->c[2], a->q, m >= 0 && m < KB_MODELS ? model_new[pl[i].src][m] : -1);
    }
    for (int si = 0; si < r.sources; ++si)
        for (int m = 0; m < KB_MODELS; ++m)
            if (model_new[si][m] >= 0) {
                fprintf(f, "model %d %d %d\n", model_new[si][m], src[si].model_v[m], src[si].model_p[m]);
                if (src[si].model_text[m]) fputs(src[si].model_text[m], f);
            }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;

    /* collision.obj */
    snprintf(path, sizeof path, "%s/collision.obj", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    fprintf(f, "# Armored-CoreR map %d: collision (stand-in rules), placed by its areas.\n"
               "# Engine world: x = -(game x), y up = -(game y), z = game z; world units.\n", r.id);
    {
        long base = 1;
        for (int i = 0; i < np; ++i) {
            const ksrc *s = &src[pl[i].src];
            const int m = s->area[pl[i].area].model;
            fprintf(f, "o area%d-model%d\n", i, m >= 0 && m < KB_MODELS ? model_new[pl[i].src][m] : 0);
            for (int j = s->carea_first[pl[i].area]; j < s->carea_first[pl[i].area + 1]; ++j) {
                const cface *cf = &s->cf[s->carea_list[j]];
                for (int k = 0; k < cf->n; ++k) {
                    const float *v = s->cv[cf->v[k]];
                    double g[3];
                    place_point(&pl[i], -v[0], -v[1], v[2], g);
                    fprintf(f, "v %.2f %.2f %.2f\n", -g[0], -g[1], g[2]);
                }
                fputc('f', f);
                for (int k = 0; k < cf->n; ++k) fprintf(f, " %ld", base + k);
                fputc('\n', f);
                base += cf->n;
            }
        }
    }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;

    /* visual.mtl and the textures */
    snprintf(path, sizeof path, "%s/visual.mtl", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    for (int m = 0; m < mtls; ++m) {
        const ksrc *s = &src[mtl_src[m]];
        const int o = mtl_old[m];
        fprintf(f, "newmtl k%d_%s\n", s->id, s->mtl_name[o]);
        if (s->mtl_kd[o][0]) fprintf(f, "%s\n", s->mtl_kd[o]);
        if (s->mtl_tex[o][0]) {
            fprintf(f, "map_Kd k%d-%s\n", s->id, s->mtl_tex[o]);
            snprintf(from, sizeof from, "%s/%02d/%s", stages_dir, s->id, s->mtl_tex[o]);
            char to[KB_PATH + 64];
            snprintf(to, sizeof to, "%s/k%d-%s", dir, s->id, s->mtl_tex[o]);
            if (!copy_file(from, to)) { fclose(f); f = NULL; set_err(err, err_size, "cannot copy", from); goto done; }
        }
    }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;

    /* visual.obj */
    snprintf(path, sizeof path, "%s/visual.obj", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    fprintf(f, "# Armored-CoreR map %d (%s): the disc maps' own tiles, placed by recipe\n"
               "# (data/maps/acr). Engine world: x = -(game x), y up = -(game y), z = game z.\n"
               "# Colours as the source stages lit them (r g b x 255 = the PS1 colour).\n"
               "mtllib visual.mtl\n", r.id, r.name);
    {
        long vbase = 1, tbase = 1;
        int faces = 0;
        for (int i = 0; i < np; ++i) {
            const ksrc *s = &src[pl[i].src];
            const int m = s->area[pl[i].area].model;
            const int nm = m >= 0 && m < KB_MODELS ? model_new[pl[i].src][m] : 0;
            int last_k = -1, last_m = -1;
            for (int j = s->area_first[pl[i].area]; j < s->area_first[pl[i].area + 1]; ++j) {
                const kface *fc = &s->face[s->area_list[j]];
                if (fc->k != last_k) { fprintf(f, "o area%d-model%d-%d\n", i, nm, fc->k); last_k = fc->k; last_m = -1; }
                if (fc->mtl != last_m) {
                    const int o = mtl_new[pl[i].src][fc->mtl];
                    fprintf(f, "usemtl k%d_%s\n", src[mtl_src[o]].id, src[mtl_src[o]].mtl_name[mtl_old[o]]);
                    last_m = fc->mtl;
                }
                int has_t = 1;
                for (int k = 0; k < fc->n; ++k) {
                    if (fc->v[k] < 0 || fc->v[k] >= s->nv) { has_t = -1; break; }
                    if (fc->t[k] < 0 || fc->t[k] >= s->nt) has_t = 0;
                }
                if (has_t < 0) continue;
                for (int k = 0; k < fc->n; ++k) {
                    const float *v = s->v[fc->v[k]];
                    double g[3];
                    place_point(&pl[i], -v[0], -v[1], v[2], g);
                    if (s->has_col) fprintf(f, "v %.2f %.2f %.2f %.4f %.4f %.4f\n", -g[0], -g[1], g[2], v[3], v[4], v[5]);
                    else fprintf(f, "v %.2f %.2f %.2f\n", -g[0], -g[1], g[2]);
                    if (has_t) fprintf(f, "vt %.5f %.5f\n", s->t[fc->t[k]][0], s->t[fc->t[k]][1]);
                }
                fputc('f', f);
                for (int k = 0; k < fc->n; ++k) {
                    if (has_t) fprintf(f, " %ld/%ld", vbase + k, tbase + k);
                    else fprintf(f, " %ld", vbase + k);
                }
                fputc('\n', f);
                vbase += fc->n;
                if (has_t) tbase += fc->n;
                ++faces;
            }
        }
        (void)faces;
    }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;

    /* lights.txt */
    snprintf(path, sizeof path, "%s/lights.txt", dir);
    if (sets) {
        if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
        fprintf(f, "# Armored-CoreR map %d: the source stages' light sets, and the set each area uses.\n"
                   "# Game axes (x not mirrored, y down), world units.\n", r.id);
        for (int k = 0; k < sets; ++k) fprintf(f, "set %d %s\n", k, new_set[k]);
        for (int i = 0; i < np; ++i) {
            const karea *a = &out[i];
            const int l = src[pl[i].src].area[pl[i].area].light;
            const int nl = set_new[pl[i].src][l] < 0 ? 0 : set_new[pl[i].src][l];
            fprintf(f, "area %d %d %d %d %d %d %d\n", a->lo[0], a->lo[1], a->lo[2], a->hi[0], a->hi[1], a->hi[2], nl);
        }
        if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
        f = NULL;
    } else remove(path);

    /* the backdrop: the sky stage's far plane as it is */
    snprintf(path, sizeof path, "%s/far.obj", dir);
    remove(path);
    if (r.sky >= 0) {
        snprintf(from, sizeof from, "%s/%02d/far.obj", stages_dir, r.sky);
        if (copy_file(from, path)) {
            snprintf(from, sizeof from, "%s/%02d/far.mtl", stages_dir, r.sky);
            snprintf(path, sizeof path, "%s/far.mtl", dir);
            copy_file(from, path);
            for (int k = 0; k < 8; ++k) {
                snprintf(from, sizeof from, "%s/%02d/far-%02d.png", stages_dir, r.sky, k);
                snprintf(path, sizeof path, "%s/far-%02d.png", dir, k);
                copy_file(from, path);
            }
        }
    }

    /* objects.toml: the drop (record 0) and the two starts */
    int32_t st[2][4];
    for (int k = 0; k < 2; ++k) {
        if (r.has_start[k]) memcpy(st[k], r.start[k], sizeof st[k]);
        else {
            memcpy(st[k], r.drop, sizeof st[k]);
            if (k) { st[k][2] += 2500; st[k][3] = (st[k][3] + 2048) & 4095; }
        }
    }
    snprintf(path, sizeof path, "%s/objects.toml", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    fprintf(f, "# Armored-CoreR map %d (%s): no units of its own (missions bring theirs).\n"
               "# position: engine x = -(game x), y down and z as in the game. Record 0 = the drop.\n"
               "map = %d\n", r.id, r.name, r.id);
    for (int k = 0; k < 3; ++k) {
        const int32_t *p = k == 0 ? r.drop : st[k - 1];
        fprintf(f, "\n[[point]]\nrecord   = %d\nposition = [%d, %d, %d]\nfacing   = %d\n"
                   "raw      = [%d, %d, %d, 0, 0, %d, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0]\n",
                k, -p[0], p[1], p[2], p[3] & 4095, p[0], p[1], p[2], p[3] & 4095);
    }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;

    /* stage.toml last: its stamp says the map is complete */
    snprintf(path, sizeof path, "%s/stage.toml", dir);
    if (!(f = fopen(path, "wb"))) { set_err(err, err_size, "cannot write", path); goto done; }
    fprintf(f, "# Armored-CoreR map %d, built at import time from the disc maps' own tiles\n"
               "# (data/maps/acr, docs/maps/KITBASH.md). Engine world units; y is down as in\n"
               "# the game, x mirrored (x = -(game x)).\n"
               "id = %d\nname = \"%s\"\nkind = \"mission\"\nkitbash = \"k%d v%d\"\nareas = %d\n",
            r.id, r.id, r.name, r.id, r.version, np);
    for (int k = 0; k < 2; ++k) fprintf(f, "start_%d = [%d, %d, %d, %d]\n", k + 1, -st[k][0], st[k][1], st[k][2], st[k][3] & 4095);
    if (r.has_play) {
        /* box 0 the whole level; box 1 the play area (warning past it); box 2
         * 1,500 wider (out of area past it). Engine x, y down. */
        int32_t lo[3] = { 32767, 32767, 32767 }, hi[3] = { -32768, -32768, -32768 };
        for (int i = 0; i < np; ++i)
            for (int k = 0; k < 3; ++k) { if (out[i].lo[k] < lo[k]) lo[k] = out[i].lo[k]; if (out[i].hi[k] > hi[k]) hi[k] = out[i].hi[k]; }
        const int32_t x0 = r.play[0] < r.play[2] ? r.play[0] : r.play[2], x1 = r.play[0] < r.play[2] ? r.play[2] : r.play[0];
        const int32_t z0 = r.play[1] < r.play[3] ? r.play[1] : r.play[3], z1 = r.play[1] < r.play[3] ? r.play[3] : r.play[1];
        const int32_t ytop = -30000, ybot = hi[1] + 6000 > 32000 ? 32000 : hi[1] + 6000;
        fprintf(f, "out_of_area = [\n");
        fprintf(f, "  [%d, %d, %d, %d, %d, %d, 0],\n", -32000, -32000, -32000, 32000, 32000, 32000);
        fprintf(f, "  [%d, %d, %d, %d, %d, %d, 1],\n", -x1, ytop, z0, -x0, ybot, z1);
        fprintf(f, "  [%d, %d, %d, %d, %d, %d, 2],\n", -x1 - 1500, ytop, z0 - 1500, -x0 + 1500, ybot, z1 + 1500);
        fprintf(f, "]\n");
    }
    if (fclose(f) != 0) { f = NULL; set_err(err, err_size, "cannot write", path); goto done; }
    f = NULL;
    ret = 1;
done:
    if (f) fclose(f);
    if (src) for (int i = 0; i < KB_SOURCES; ++i) src_free(&src[i]);
    free(src); free(pl); free(out);
    return ret;
}

/* ---- the built-in recipes ---- */

typedef struct kb_file { const char *name; const char *text; size_t len; } kb_file;
extern const kb_file acr_kitbash_files[];
extern const int acr_kitbash_file_count;

int acr_kitbash_count(void) { return acr_kitbash_file_count; }
const char *acr_kitbash_text(int i, size_t *len) {
    if (i < 0 || i >= acr_kitbash_file_count) return NULL;
    if (len) *len = acr_kitbash_files[i].len;
    return acr_kitbash_files[i].text;
}
const char *acr_kitbash_name(int i) { return i >= 0 && i < acr_kitbash_file_count ? acr_kitbash_files[i].name : NULL; }

/* 1 when recipe i's stage is missing or older than the recipe, and every
 * source stage it takes tiles from is there. */
static int recipe_stale(const char *stages_dir, int i) {
    static recipe r;
    size_t len = 0;
    const char *text = acr_kitbash_text(i, &len);
    if (!text || !parse_recipe(text, len, &r, NULL, 0)) return 0;
    char path[KB_PATH], want[48];
    for (int k = 0; k < r.sources; ++k) {
        snprintf(path, sizeof path, "%s/%02d/collision.txt", stages_dir, r.src_id[k]);
        FILE *f = fopen(path, "rb");
        if (!f) return 0;
        fclose(f);
    }
    snprintf(path, sizeof path, "%s/%02d/stage.toml", stages_dir, r.id);
    snprintf(want, sizeof want, "kitbash = \"k%d v%d\"", r.id, r.version);
    char *have = read_text(path, NULL);
    const int fresh = have && strstr(have, want);
    free(have);
    return !fresh;
}

int acr_kitbash_stale(const char *stages_dir) {
    int n = 0;
    for (int i = 0; i < acr_kitbash_file_count; ++i) n += recipe_stale(stages_dir, i);
    return n;
}

int acr_kitbash_build_all(const char *stages_dir, int force, int *failed, char *err, size_t err_size) {
    int built = 0;
    if (failed) *failed = 0;
    for (int i = 0; i < acr_kitbash_file_count; ++i) {
        if (!force && !recipe_stale(stages_dir, i)) continue;
        size_t len = 0;
        const char *text = acr_kitbash_text(i, &len);
        const int got = acr_kitbash_build(text, len, stages_dir, err, err_size);
        if (got == 1) ++built;
        else if (got == 0 && failed) ++*failed;
    }
    return built;
}

/* ---- player maps (mission files' kit_ lines) ---- */

size_t acr_kitbash_player_recipe(const char *mission, size_t len, int id, char *out, size_t cap) {
    if (!cap) return 0;
    const char *end = mission + len;
    size_t o = 0, body = 0;
    uint32_t h = 2166136261u;
    /* the kit_ lines first (hashed), the id and version go before them */
    char *lines = malloc(cap);
    if (!lines) return 0;
    int named = 0;
    for (const char *p = mission; p < end; ) {
        const char *e = memchr(p, '\n', (size_t)(end - p));
        if (!e) e = end;
        const char *q = p;
        while (q < e && (*q == ' ' || *q == '\t')) ++q;
        if (e - q > 4 && !strncmp(q, "kit_", 4)) {
            q += 4;
            size_t n = (size_t)(e - q);
            while (n && (q[n - 1] == '\r' || q[n - 1] == ' ')) --n;
            if (!strncmp(q, "id", 2) || !strncmp(q, "version", 7)) { p = e < end ? e + 1 : end; continue; }   /* ours */
            if (!strncmp(q, "name", 4)) named = 1;
            if (body + n + 2 > cap) { free(lines); return 0; }
            memcpy(lines + body, q, n);
            lines[body + n] = '\n';
            for (size_t k = 0; k < n; ++k) h = (h ^ (unsigned char)q[k]) * 16777619u;
            body += n + 1;
        }
        p = e < end ? e + 1 : end;
    }
    if (!body) { free(lines); out[0] = 0; return 0; }
    const int head = snprintf(out, cap, "id = %d\nversion = %u\n%s", id, (unsigned)(h % 1000000000u),
                              named ? "" : "name = \"Player map\"\n");
    if (head < 0 || (size_t)head + body + 1 > cap) { free(lines); return 0; }
    o = (size_t)head;
    memcpy(out + o, lines, body);
    o += body;
    out[o] = 0;
    free(lines);
    return o;
}

int acr_kitbash_player_build(const char *mission, size_t len, int id, const char *stages_dir, char *err, size_t err_size) {
    static char text[65536];
    const size_t n = acr_kitbash_player_recipe(mission, len, id, text, sizeof text);
    if (!n) { set_err(err, err_size, "no kit_ lines", ""); return -2; }
    static recipe r;
    if (!parse_recipe(text, n, &r, err, err_size)) return 0;
    char path[KB_PATH], want[48];
    snprintf(path, sizeof path, "%s/%02d/stage.toml", stages_dir, id);
    snprintf(want, sizeof want, "kitbash = \"k%d v%d\"", r.id, r.version);
    char *have = read_text(path, NULL);
    const int fresh = have && strstr(have, want);
    free(have);
    if (fresh) return 2;
    return acr_kitbash_build(text, n, stages_dir, err, err_size);
}
