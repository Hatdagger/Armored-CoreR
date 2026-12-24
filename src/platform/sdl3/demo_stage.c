/* Arena stages in the test build. Formats: tools/acr_import/acr_stages_moa.h;
 * notes: docs/research/gen1-stages.md. */
#include "demo_stage.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

#include "acr_model.h"
#include "acr_png.h"
#include "../../gen1/acr_gen1_mission.h"

static char *load_text(const char *path) {
    size_t n = 0;
    char *t = SDL_LoadFile(path, &n);
    return t;
}

/* World mirror fix (acr_gen1_stage.h): an import's OBJ text, written in the
 * old engine x (= -(game x)), with every vertex and normal x turned round
 * and every face's corners reversed (so the collision's normals keep their
 * side). Takes `t` and returns the new text (or `t` itself when off). */
static char *mirror_obj(char *t) {
    if (!t || !acr_gen1_world_mirror) return t;
    const size_t n = SDL_strlen(t);
    char *o = SDL_malloc(n * 2 + 64), *w = o;
    if (!o) return t;
    for (const char *p = t; *p; ) {
        const char *e = SDL_strchr(p, '\n');
        const size_t len = e ? (size_t)(e - p) : SDL_strlen(p);
        if ((p[0] == 'v' && (p[1] == ' ' || (p[1] == 'n' && p[2] == ' ')))) {
            const size_t head = p[1] == ' ' ? 2 : 3;
            const char *q = p + head;
            while (*q == ' ') ++q;
            SDL_memcpy(w, p, head); w += head;
            if (*q == '-') ++q;                         /* -a -> a */
            else *w++ = '-';                            /* a -> -a */
            SDL_memcpy(w, q, len - (size_t)(q - p)); w += len - (size_t)(q - p);
        } else if (p[0] == 'f' && p[1] == ' ') {
            const char *tok[64]; size_t tl[64]; int k = 0;
            for (const char *q = p + 2; q < p + len && k < 64; ) {
                while (q < p + len && *q == ' ') ++q;
                if (q >= p + len) break;
                const char *b = q;
                while (q < p + len && *q != ' ' && *q != '\r') ++q;
                tok[k] = b; tl[k] = (size_t)(q - b); ++k;
                if (q < p + len && *q == '\r') break;
            }
            *w++ = 'f';
            for (int i = k - 1; i >= 0; --i) { *w++ = ' '; SDL_memcpy(w, tok[i], tl[i]); w += tl[i]; }
            if (len && p[len - 1] == '\r') *w++ = '\r';
        } else {
            SDL_memcpy(w, p, len); w += len;
        }
        if (!e) break;
        *w++ = '\n';
        p = e + 1;
    }
    *w = 0;
    SDL_free(t);
    return o;
}

/* start_1 = [x, y, z, facing] (import x and facing -> the engine's) */
static int read_start(const char *toml, const char *key, int32_t out[4]) {
    const char *p = SDL_strstr(toml, key);
    if (!p || !(p = SDL_strchr(p, '['))) return 0;
    ++p;
    for (int i = 0; i < 4; ++i) {
        char *e;
        out[i] = (int32_t)SDL_strtol(p, &e, 10);
        if (e == p) return 0;
        p = e;
        while (*p == ',' || *p == ' ') ++p;
    }
    out[0] = ACR_FX(out[0]);
    out[3] = ACR_FYAW(out[3]);
    return 1;
}

/* out_of_area = [ [lo x, y, z, hi x, y, z, bit], ... ] (engine axes). */
static uint8_t read_out_of_area(const char *toml, acr_gen1_stage_bound *out, unsigned max) {
    const char *p = SDL_strstr(toml, "\nout_of_area");
    if (!p || !(p = SDL_strchr(p, '['))) return 0;
    ++p;
    unsigned n = 0;
    while (n < max) {
        while (*p == ' ' || *p == '\n' || *p == '\r' || *p == ',') ++p;
        if (*p != '[') break;
        ++p;
        long v[7];
        int k = 0;
        for (; k < 7; ++k) {
            char *e;
            v[k] = SDL_strtol(p, &e, 10);
            if (e == p) break;
            p = e;
            while (*p == ',' || *p == ' ') ++p;
        }
        if (k < 7 || *p != ']' || v[6] < 0 || v[6] > 7) return 0;
        ++p;
        for (int i = 0; i < 3; ++i) { out[n].lo[i] = (int32_t)v[i]; out[n].hi[i] = (int32_t)v[3 + i]; }
        if (acr_gen1_world_mirror) { out[n].lo[0] = (int32_t)-v[3]; out[n].hi[0] = (int32_t)-v[0]; }
        out[n].bit = (uint8_t)v[6];
        ++n;
    }
    return (uint8_t)n;
}

static acr_vtx vtx(const float *p, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    acr_vtx v = { p[0], p[1], p[2], r, g, b, a, 0, 0 };
    return v;
}

static uint32_t load_texture(const char *path) {
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return 0;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return 0;
    uint32_t tex = 0;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        if (img.indexed) for (int i = 0; i < img.w * img.h; ++i) SDL_memcpy(rgba + 4 * i, img.palette[img.pixels[i]], 4);
        else SDL_memcpy(rgba, img.pixels, (size_t)img.w * img.h * 4);
        tex = acr_render_texture(rgba, img.w, img.h, 2);   /* sharp, mipmapped far off */
        SDL_free(rgba);
    }
    acr_image_free(&img);
    return tex;
}

/* Faces lit the game's way when the import wrote the stage lights (a
 * colour on every point: r g b x 255 = the PS1 colour, 128 = the texel as
 * it is; docs/research/gen1-stages.md, "Stage lights"); otherwise (older
 * imports, custom maps) shaded by a fixed light from above. Textured faces
 * go in a batch per texture, coloured the PS1 way. */
/* Faces lying on another face in the same plane: the smaller of two such
 * faces is the overlay (a decal or a model's second layer); an exact copy
 * of an earlier face is dropped (MARK_DROP). Plane within half a unit,
 * normals within about 2.5 degrees, and the two overlapping: the smaller
 * one's middle inside the other face, or some of either face well inside
 * the other.
 * Stacks (2026-12-24): an imported floor can be several decals deep (Project
 * Phantasma's Abandoned Factory: a base floor, big tiles, then small tiles
 * on those, up to five faces over one spot). With one overlay level every
 * decal above the first fought the others at the same depth and flickered
 * as the camera moved (the owner's clip, EX ARENA stage preview). Now each
 * face gets a layer, one above the highest face it lies on (bigger faces
 * first), drawn that many depth steps toward the eye (ACR_MESH_LAYER). */
#define MARK_DROP 255
typedef struct { int small, big; } overlay_pair;

/* p well inside triangle t (more than half a unit in from every edge),
 * seen along the plane's normal n. */
static int well_inside(const float *p, const acr_mesh *mesh, int t, const float *n) {
    for (int k = 0; k < 3; ++k) {
        const float *a = mesh->v[t * 3 + k].p, *b = mesh->v[t * 3 + (k + 1) % 3].p;
        const float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, r[3] = { p[0] - a[0], p[1] - a[1], p[2] - a[2] };
        const float c[3] = { e[1] * r[2] - e[2] * r[1], e[2] * r[0] - e[0] * r[2], e[0] * r[1] - e[1] * r[0] };
        const float el = sqrtf(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        if (el <= 0 || (c[0] * n[0] + c[1] * n[1] + c[2] * n[2]) / el < 0.5f) return 0;
    }
    return 1;
}
/* Some of face i well inside face j (points a little in from i's corners,
 * and its middle), either way round; n = i's normal, flipped to j's facing. */
static int faces_overlap(const acr_mesh *mesh, int i, int j, const float *ni, const float *nj) {
    static const float w[4][3] = { { 0.6f, 0.2f, 0.2f }, { 0.2f, 0.6f, 0.2f }, { 0.2f, 0.2f, 0.6f }, { 1 / 3.0f, 1 / 3.0f, 1 / 3.0f } };
    for (int side = 0; side < 2; ++side) {
        const int a = side ? j : i, b = side ? i : j;
        const float *nb = side ? ni : nj;
        float nf[3] = { nb[0], nb[1], nb[2] }, nr[3] = { -nb[0], -nb[1], -nb[2] };
        for (int k = 0; k < 4; ++k) {
            float p[3];
            for (int m = 0; m < 3; ++m)
                p[m] = w[k][0] * mesh->v[a * 3].p[m] + w[k][1] * mesh->v[a * 3 + 1].p[m] + w[k][2] * mesh->v[a * 3 + 2].p[m];
            if (well_inside(p, mesh, b, nf) || well_inside(p, mesh, b, nr)) return 1;
        }
    }
    return 0;
}

typedef struct { float area; int t; } face_by_area;
static int by_area_desc(const void *x, const void *y) {
    const face_by_area *a = x, *b = y;
    if (a->area != b->area) return a->area > b->area ? -1 : 1;
    return a->t < b->t ? -1 : a->t > b->t;
}

/* mark: 0 = a face on nothing, 1..ACR_MESH_LAYER_MAX = its layer, MARK_DROP. */
static void find_overlays(const acr_mesh *mesh, uint8_t *mark) {
    const int n = mesh->tri_count;
    float (*nrm)[4] = SDL_malloc(sizeof *nrm * (size_t)(n ? n : 1));
    float (*box)[6] = SDL_malloc(sizeof *box * (size_t)(n ? n : 1));
    int pair_n = 0, pair_cap = 1024;
    overlay_pair *pair = SDL_malloc(sizeof *pair * (size_t)pair_cap);
    if (!nrm || !box || !pair) { SDL_free(nrm); SDL_free(box); SDL_free(pair); return; }
    for (int t = 0; t < n; ++t) {
        const float *a = mesh->v[t * 3].p, *b = mesh->v[t * 3 + 1].p, *c = mesh->v[t * 3 + 2].p;
        const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, w[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float q[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
        const float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        nrm[t][3] = len * 0.5f;                                     /* area */
        for (int k = 0; k < 3; ++k) nrm[t][k] = len > 0 ? q[k] / len : 0;
        for (int k = 0; k < 3; ++k) {
            box[t][k] = SDL_min(a[k], SDL_min(b[k], c[k]));
            box[t][3 + k] = SDL_max(a[k], SDL_max(b[k], c[k]));
        }
    }
    for (int i = 0; i < n; ++i) {
        if (nrm[i][3] <= 0) continue;
        for (int j = i + 1; j < n; ++j) {
            if (nrm[j][3] <= 0 || mark[i] == MARK_DROP || mark[j] == MARK_DROP) continue;
            if (box[j][0] > box[i][3] + 0.5f || box[j][3] < box[i][0] - 0.5f || box[j][1] > box[i][4] + 0.5f ||
                box[j][4] < box[i][1] - 0.5f || box[j][2] > box[i][5] + 0.5f || box[j][5] < box[i][2] - 0.5f) continue;
            const float d = nrm[i][0] * nrm[j][0] + nrm[i][1] * nrm[j][1] + nrm[i][2] * nrm[j][2];
            if (d < 0.999f && d > -0.999f) continue;
            const float *pi = mesh->v[i * 3].p;
            int same_plane = 1;
            for (int k = 0; k < 3 && same_plane; ++k) {
                const float *pj = mesh->v[j * 3 + k].p;
                const float off = (pj[0] - pi[0]) * nrm[i][0] + (pj[1] - pi[1]) * nrm[i][1] + (pj[2] - pi[2]) * nrm[i][2];
                if (off > 0.5f || off < -0.5f) same_plane = 0;
            }
            if (!same_plane) continue;
            /* Exact copy? */
            int copy = 1;
            for (int k = 0; k < 3 && copy; ++k) {
                int found = 0;
                for (int m = 0; m < 3; ++m) {
                    const float *a = mesh->v[i * 3 + m].p, *b = mesh->v[j * 3 + k].p;
                    if (SDL_fabsf(a[0] - b[0]) < 0.01f && SDL_fabsf(a[1] - b[1]) < 0.01f && SDL_fabsf(a[2] - b[2]) < 0.01f)
                        found = 1;
                }
                if (!found) copy = 0;
            }
            if (copy) { mark[j] = MARK_DROP; continue; }
            /* The smaller one's middle inside the bigger one (the old rule),
             * or the two overlapping some other way. Equal areas: the later
             * face is the smaller (the same order as the layers below). */
            const int small = nrm[j][3] <= nrm[i][3] ? j : i, big = small == j ? i : j;
            float mid[3] = { 0, 0, 0 };
            for (int k = 0; k < 3; ++k)
                for (int m = 0; m < 3; ++m) mid[m] += mesh->v[small * 3 + k].p[m] / 3.0f;
            int pos = 0, neg = 0;
            for (int k = 0; k < 3; ++k) {
                const float *a = mesh->v[big * 3 + k].p, *b = mesh->v[big * 3 + (k + 1) % 3].p;
                const float e[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, r[3] = { mid[0] - a[0], mid[1] - a[1], mid[2] - a[2] };
                const float c[3] = { e[1] * r[2] - e[2] * r[1], e[2] * r[0] - e[0] * r[2], e[0] * r[1] - e[1] * r[0] };
                const float side = c[0] * nrm[big][0] + c[1] * nrm[big][1] + c[2] * nrm[big][2];
                if (side > 0) ++pos;
                if (side < 0) ++neg;
            }
            if (pos && neg && !faces_overlap(mesh, i, j, nrm[i], nrm[j])) continue;
            if (pair_n == pair_cap) {
                overlay_pair *np = SDL_realloc(pair, sizeof *pair * (size_t)pair_cap * 2);
                if (!np) continue;
                pair = np;
                pair_cap *= 2;
            }
            pair[pair_n].small = small;
            pair[pair_n].big = big;
            ++pair_n;
        }
    }
    /* Layers: bigger faces first, each one above the highest it lies on. */
    face_by_area *order = SDL_malloc(sizeof *order * (size_t)(n ? n : 1));
    int *first = SDL_malloc(sizeof *first * (size_t)(n + 1));
    int *bigs = SDL_malloc(sizeof *bigs * (size_t)(pair_n ? pair_n : 1));
    if (order && first && bigs) {
        for (int t = 0; t <= n; ++t) first[t] = 0;
        for (int k = 0; k < pair_n; ++k) ++first[pair[k].small + 1];
        for (int t = 0; t < n; ++t) first[t + 1] += first[t];
        int *fill = SDL_malloc(sizeof *fill * (size_t)(n ? n : 1));
        if (fill) {
            for (int t = 0; t < n; ++t) fill[t] = first[t];
            for (int k = 0; k < pair_n; ++k) bigs[fill[pair[k].small]++] = pair[k].big;
            SDL_free(fill);
            for (int t = 0; t < n; ++t) { order[t].area = nrm[t][3]; order[t].t = t; }
            SDL_qsort(order, (size_t)n, sizeof *order, by_area_desc);
            for (int o = 0; o < n; ++o) {
                const int t = order[o].t;
                if (mark[t] == MARK_DROP) continue;
                int layer = 0;
                for (int k = first[t]; k < first[t + 1]; ++k)
                    if (mark[bigs[k]] != MARK_DROP && mark[bigs[k]] + 1 > layer) layer = mark[bigs[k]] + 1;
                mark[t] = (uint8_t)SDL_min(layer, ACR_MESH_LAYER_MAX);
            }
        }
    }
    SDL_free(order);
    SDL_free(first);
    SDL_free(bigs);
    SDL_free(pair);
    SDL_free(nrm);
    SDL_free(box);
}

/* Armored Core's maps (101-160) keep a few of their pieces parked high up
 * in a far corner or edge of the map, by themselves, which the disc never
 * shows where the player can see them (owner, 2026-12-10: "floating X in
 * the sky", "another floating sky chunk"). Not drawn here: an area of the
 * visual model that is wholly more than PARKED_UP above the ground, more
 * than PARKED_OUT out from the middle, and touches no other area.
 * Ours, a guess at the disc's rule (found headless: map 123 area 328,
 * 117's 89-97, 136's 49, 137's 56, ...). Collision is not changed. */
#define PARKED_UP  9000.0f
#define PARKED_OUT 20000.0f
#define PARKED_GAP 300.0f
static int g_build_ac1;
static void drop_parked_areas(const acr_mesh *mesh, uint8_t *mark) {
    if (!mesh->area) return;
    int top = -1;
    for (int t = 0; t < mesh->tri_count; ++t) if (mesh->area[t] > top) top = mesh->area[t];
    if (top < 0) return;
    float (*box)[6] = SDL_malloc(sizeof *box * (size_t)(top + 1));
    uint8_t *has = SDL_calloc((size_t)top + 1, 1);
    if (!box || !has) { SDL_free(box); SDL_free(has); return; }
    for (int t = 0; t < mesh->tri_count; ++t) {
        const int a = mesh->area[t];
        if (a < 0) continue;
        for (int j = 0; j < 3; ++j) {
            const float *p = mesh->v[t * 3 + j].p;
            if (!has[a]) { has[a] = 1; for (int k = 0; k < 3; ++k) box[a][k] = box[a][k + 3] = p[k]; }
            for (int k = 0; k < 3; ++k) { box[a][k] = SDL_min(box[a][k], p[k]); box[a][k + 3] = SDL_max(box[a][k + 3], p[k]); }
        }
    }
    int dropped = 0;
    for (int a = 0; a <= top; ++a) {
        if (!has[a] || box[a][1] < PARKED_UP) continue;            /* obj y is up */
        const float cx = (box[a][0] + box[a][3]) / 2, cz = (box[a][2] + box[a][5]) / 2;
        if (SDL_fabsf(cx) < PARKED_OUT && SDL_fabsf(cz) < PARKED_OUT) continue;
        int alone = 1;
        for (int b = 0; b <= top && alone; ++b) {
            if (b == a || !has[b]) continue;
            int touch = 1;
            for (int k = 0; k < 3; ++k)
                if (box[b][k] > box[a][k + 3] + PARKED_GAP || box[b][k + 3] < box[a][k] - PARKED_GAP) touch = 0;
            if (touch) alone = 0;
        }
        if (!alone) continue;
        for (int t = 0; t < mesh->tri_count; ++t) if (mesh->area[t] == a) mark[t] = MARK_DROP;
        ++dropped;
    }
    if (dropped) SDL_Log("stage: %d parked area(s) high in a far corner not drawn", dropped);
    SDL_free(box);
    SDL_free(has);
}

static int build_faces(demo_stage *s, const char *obj, const char *mtl_text, const char *dir, int unlit) {
    acr_mtl mtl;
    if (!acr_mtl_parse(mtl_text ? mtl_text : "", &mtl)) return 0;
    acr_mesh mesh;
    if (!acr_obj_parse(obj, &mtl, &mesh)) return 0;
    if (!mesh.tri_count) { acr_mesh_free(&mesh); return 0; }
    uint8_t *mark = SDL_calloc((size_t)mesh.tri_count + 1, 1);
    if (!mark) { acr_mesh_free(&mesh); return 0; }
    find_overlays(&mesh, mark);
    if (g_build_ac1) drop_parked_areas(&mesh, mark);
    /* A batch per texture and layer (layers 0..the material's top one, each
     * sized to its faces); bat[i] = material i's layer-0 batch, -1 = none. */
    int *bat = SDL_malloc(sizeof *bat * (size_t)(mtl.count + 1));
    int *top = SDL_calloc((size_t)mtl.count + 1, sizeof *top);
    int *cnt = SDL_calloc((size_t)(mtl.count + 1) * (ACR_MESH_LAYER_MAX + 1), sizeof *cnt);
    if (!bat || !top || !cnt) { SDL_free(bat); SDL_free(top); SDL_free(cnt); SDL_free(mark); acr_mesh_free(&mesh); return 0; }
    {
        int ov = 0, cp = 0, deep = 0;
        for (int t = 0; t < mesh.tri_count; ++t) {
            if (mark[t] == MARK_DROP) { ++cp; continue; }
            ov += mark[t] > 0;
            deep = SDL_max(deep, mark[t]);
            const int mi = mesh.material[t];
            if (mi >= 0 && mi < mtl.count) {
                ++cnt[mi * (ACR_MESH_LAYER_MAX + 1) + mark[t]];
                top[mi] = SDL_max(top[mi], mark[t]);
            }
        }
        SDL_Log("stage faces: %d, lying on another face: %d (layers up to %d), exact copies dropped: %d",
                mesh.tri_count, ov, deep, cp);
    }
    for (int i = 0; i < mtl.count; ++i) {
        bat[i] = -1;
        if (!mtl.m[i].textured) continue;
        const int room = DEMO_STAGE_BATCHES - s->batches;
        if (room < 1) continue;
        const int layers = SDL_min(top[i] + 1, room);   /* out of room: the top layers share the last batch */
        char path[1200];
        SDL_snprintf(path, sizeof path, "%s/%s", dir, mtl.m[i].texture);
        const uint32_t tex = load_texture(path);
        for (int ov = 0; ov < layers; ++ov) {
            int need = 0;
            for (int l = ov; l <= (ov == layers - 1 ? ACR_MESH_LAYER_MAX : ov); ++l) need += cnt[i * (ACR_MESH_LAYER_MAX + 1) + l];
            s->batch[s->batches + ov].texture = tex;
            s->batch[s->batches + ov].semi = mtl.m[i].semi;
            s->batch[s->batches + ov].overlay = (uint8_t)ov;
            s->batch[s->batches + ov].count = 0;
            s->batch[s->batches + ov].v = SDL_malloc(sizeof(acr_vtx) * (size_t)(need * 3 + 3));
            s->batch[s->batches + ov].area = SDL_malloc(sizeof(int16_t) * (size_t)(need * 3 + 3));
            if (!s->batch[s->batches + ov].v || !s->batch[s->batches + ov].area) {
                SDL_free(bat); SDL_free(top); SDL_free(cnt); SDL_free(mark); acr_mesh_free(&mesh); return 0;
            }
        }
        bat[i] = s->batches;
        top[i] = layers - 1;
        s->batches += layers;
        s->textured = 1;
    }
    /* Grown, not replaced: a Gen 2 stage's models come in several files
     * (visual.obj, visual-1.obj, ...), each added on. Gen 1: one call. */
    {
        const size_t tn = (size_t)s->tri_count + (size_t)mesh.tri_count * 3 + 3;
        const size_t sn = (size_t)s->semi_count + (size_t)mesh.tri_count * 3 + 3;
        void *a = SDL_realloc(s->tris, sizeof *s->tris * tn);
        if (a) s->tris = a;
        void *b = SDL_realloc(s->semi, sizeof *s->semi * sn);
        if (b) s->semi = b;
        void *c = SDL_realloc(s->tri_area, sizeof(int16_t) * tn);
        if (c) s->tri_area = c;
        void *d = SDL_realloc(s->semi_area, sizeof(int16_t) * sn);
        if (d) s->semi_area = d;
        if (!a || !b || !c || !d) { SDL_free(bat); SDL_free(top); SDL_free(cnt); SDL_free(mark); acr_mesh_free(&mesh); return 0; }
    }
    const float L[3] = { 0.3f, 0.9f, 0.3f };
    for (int t = 0; t < mesh.tri_count; ++t) {
        const float *a = mesh.v[t * 3].p, *b = mesh.v[t * 3 + 1].p, *c = mesh.v[t * 3 + 2].p;
        const float u[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, w[3] = { c[0] - a[0], c[1] - a[1], c[2] - a[2] };
        float n[3] = { u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0] };
        const float len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        float lit = unlit ? 1.0f : 0.75f;
        if (len > 0 && !unlit) lit = 0.55f + 0.45f * fabsf((n[0] * L[0] + n[1] * L[1] + n[2] * L[2]) / len);
        const acr_material *m = mesh.material[t] < mtl.count ? &mtl.m[mesh.material[t]] : NULL;
        /* The game's light for this face, per channel (1 = the texel as it is). */
        float gl[3] = { lit, lit, lit };
        if (mesh.has_colour && (!unlit || s->smooth))   /* [Gen2] a Gen 2 sky has its own colours */
            for (int k = 0; k < 3; ++k) gl[k] = SDL_roundf(mesh.v[t * 3].c[k] * 255.0f) / 128.0f;
        const float fr = (m ? m->r : 160) * gl[0], fg = (m ? m->g : 160) * gl[1], fb = (m ? m->b : 160) * gl[2];
        const uint8_t r = (uint8_t)SDL_min(fr, 255.0f), g = (uint8_t)SDL_min(fg, 255.0f), bl = (uint8_t)SDL_min(fb, 255.0f);
        if (mark[t] == MARK_DROP) continue;            /* an exact copy of an earlier face */
        /* [Gen2] each point its own light (the PS2 shades across a face) */
        float pl[3][3];
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                pl[j][k] = s->smooth && mesh.has_colour ? SDL_roundf(mesh.v[t * 3 + j].c[k] * 255.0f) / 128.0f : gl[k];
        const int mi = mesh.material[t];
        if (m && m->textured && bat[mi] >= 0) {
            const int bi = bat[mi] + SDL_min((int)mark[t], top[mi]);
            acr_vtx *out = s->batch[bi].v + s->batch[bi].count;
            for (int j = 0; j < 3; ++j) {
                uint8_t c[3];
                for (int k = 0; k < 3; ++k) c[k] = (uint8_t)SDL_min(128.0f * pl[j][k] + 0.5f, 255.0f);
                s->batch[bi].area[s->batch[bi].count + j] = mesh.area ? mesh.area[t] : -1;
                out[j] = vtx(mesh.v[t * 3 + j].p, c[0], c[1], c[2], s->batch[bi].semi ? 128 : 255);
                out[j].u = mesh.v[t * 3 + j].uv[0];
                out[j].v = 1.0f - mesh.v[t * 3 + j].uv[1];
            }
            s->batch[bi].count += 3;
            continue;
        }
        const int semi = m && m->semi;
        acr_vtx *out = semi ? s->semi + s->semi_count : s->tris + s->tri_count;
        int16_t *oa = semi ? s->semi_area + s->semi_count : s->tri_area + s->tri_count;
        for (int j = 0; j < 3; ++j) {
            out[j] = s->smooth ? vtx(mesh.v[t * 3 + j].p, (uint8_t)SDL_min((m ? m->r : 160) * pl[j][0], 255.0f),
                                     (uint8_t)SDL_min((m ? m->g : 160) * pl[j][1], 255.0f),
                                     (uint8_t)SDL_min((m ? m->b : 160) * pl[j][2], 255.0f), semi ? 40 : 255)
                               : vtx(mesh.v[t * 3 + j].p, r, g, bl, semi ? 40 : 255);
            oa[j] = mesh.area ? mesh.area[t] : -1;
        }
        if (semi) s->semi_count += 3;
        else s->tri_count += 3;
    }
    SDL_free(bat);
    SDL_free(top);
    SDL_free(cnt);
    SDL_free(mark);
    acr_mesh_free(&mesh);
    return 1;
}

/* Outlines of the faces as written (before triangulation), in the face colour. */
static int build_edges(demo_stage *s, const char *obj) {
    int lines = 0, cap = 0, nv = 0, vcap = 0;
    float (*v)[3] = NULL;
    for (int pass = 0; pass < 2; ++pass) {
        nv = 0;
        for (const char *p = obj; *p; ) {
            const char *e = SDL_strchr(p, '\n');
            if (!e) e = p + SDL_strlen(p);
            if (p[0] == 'v' && p[1] == ' ') {
                if (pass == 0) {
                    if (nv == vcap) {
                        vcap = vcap ? vcap * 2 : 1024;
                        float (*nvv)[3] = SDL_realloc(v, sizeof *v * (size_t)vcap);
                        if (!nvv) { SDL_free(v); return 0; }
                        v = nvv;
                    }
                    char *q;
                    v[nv][0] = SDL_strtod(p + 2, &q);
                    v[nv][1] = SDL_strtod(q, &q);
                    v[nv][2] = SDL_strtod(q, &q);
                }
                ++nv;
            } else if (p[0] == 'f' && p[1] == ' ') {
                long idx[8];
                int k = 0;
                const char *q = p + 1;
                while (q < e && k < 8) {
                    while (q < e && *q == ' ') ++q;
                    if (q >= e || *q < '0' || *q > '9') break;
                    char *qe;
                    idx[k++] = SDL_strtol(q, &qe, 10);
                    q = qe;
                    while (q < e && *q != ' ') ++q;
                }
                if (pass == 1)
                    for (int j = 0; j < k; ++j) {
                        const long a = idx[j], b = idx[(j + 1) % k];
                        if (a < 1 || b < 1 || a > nv || b > nv || lines + 2 > cap) continue;
                        s->edges[lines++] = vtx(v[a - 1], 120, 255, 140, 200);
                        s->edges[lines++] = vtx(v[b - 1], 120, 255, 140, 200);
                    }
                else cap += 2 * k;
            }
            p = *e ? e + 1 : e;
        }
        if (pass == 0) {
            s->edges = SDL_malloc(sizeof *s->edges * (size_t)(cap + 2));
            if (!s->edges) { SDL_free(v); return 0; }
        }
    }
    SDL_free(v);
    s->edge_count = lines;
    return 1;
}

static void demo_stage_free_draw(demo_stage *s);

/* ---- our backdrop (made up, not from the disc; ARENA.md "Backgrounds") ---- */

/* Per stage: zenith, horizon and cloud colours, cloud cover. Green Silo
 * has the game's starfield instead; Night City is black in the game, so
 * its sky stays dark. */
static const struct { int id; uint8_t zenith[3], horizon[3], cloud[3]; float cover; } k_backdrops[] = {
    { 25, { 62, 104, 168 }, { 186, 196, 204 }, { 236, 236, 240 }, 0.45f },   /* Garden Plaza */
    { 36, { 2, 3, 8 }, { 18, 22, 40 }, { 40, 44, 62 }, 0.55f },              /* Night City */
    { 39, { 38, 86, 156 }, { 168, 192, 212 }, { 240, 242, 246 }, 0.35f },   /* Ocean Platform */
    /* 2026-12-02: colours taken from the stages' own preview pictures (MENU_TIM 9 + id - 20) */
    { 32, { 112, 112, 172 }, { 182, 192, 194 }, { 236, 238, 244 }, 0.30f },  /* Snow Bunkers: lavender into pale haze */
    { 29, { 26, 46, 104 }, { 4, 26, 54 }, { 70, 110, 170 }, 0.20f },         /* Seabed: lit water above, deep blue below */
    /* 2026-12-03: Master of Arena stages added to the lists */
    { 20, { 0, 0, 2 }, { 4, 6, 12 }, { 0, 0, 0 }, 0.0f },                    /* Lunar Base: space */
    { 21, { 8, 8, 19 }, { 14, 14, 28 }, { 0, 0, 0 }, 0.0f },                 /* Space Ice Floes: space */
    { 24, { 74, 72, 46 }, { 64, 54, 38 }, { 92, 88, 62 }, 0.55f },          /* Scaffold Yard: olive overcast */
    { 28, { 34, 24, 118 }, { 171, 46, 40 }, { 120, 40, 60 }, 0.15f },       /* Red Dusk Town: purple into red */
    /* 2026-12-03: Project Phantasma's open stages, from their preview pictures (its MENU_TIM 52 + stage - 20) */
    { 76, { 10, 30, 70 }, { 2, 16, 44 }, { 40, 70, 120 }, 0.15f },           /* Flooded City: under water */
    { 77, { 110, 140, 156 }, { 222, 224, 228 }, { 246, 246, 248 }, 0.40f },  /* Castle Towers: over a sea of cloud */
    { 78, { 100, 142, 160 }, { 196, 176, 160 }, { 236, 236, 238 }, 0.35f },  /* River Plains: pale blue, warm band */
    { 79, { 60, 120, 196 }, { 200, 214, 228 }, { 244, 244, 248 }, 0.40f },   /* Floating Islands: clear blue */
    { 81, { 10, 2, 0 }, { 176, 92, 10 }, { 120, 60, 20 }, 0.10f },           /* Sundown Desert: black into orange */
    { 82, { 10, 50, 230 }, { 190, 170, 140 }, { 240, 240, 240 }, 0.15f },    /* Abandoned Factory: deep blue, tan haze */
    /* 2026-12-07: mission maps have no sky on the disc import (the screen
     * cleared dark behind them); our own missions' maps get one too. */
    { 15, { 92, 128, 170 }, { 214, 188, 146 }, { 232, 222, 204 }, 0.15f },  /* Desert (map 15, C2): dusty blue into sand haze */
    { 85, { 96, 116, 130 }, { 170, 180, 190 }, { 210, 214, 220 }, 0.60f },   /* Snow Town: overcast */
    /* 2026-12-10, owner's play-test of our missions on Armored Core's maps */
    { 102, { 38, 86, 156 }, { 168, 192, 212 }, { 240, 242, 246 }, 0.35f },  /* Island Battery (C13): Ocean Platform's sky */
    { 106, { 70, 78, 88 }, { 128, 132, 136 }, { 170, 172, 176 }, 0.70f },    /* Canal Works (C14): grey overcast, its fog */
    { 136, { 118, 120, 118 }, { 204, 170, 120 }, { 220, 196, 160 }, 0.50f }, /* Dune Gang (C23): dusty sky into a sand haze */
};

#define DOME_R      1000.0f
#define DOME_RINGS  12
#define DOME_SEGS   32
#define CLOUD_TEX   128
#define CLOUD_CELL  2400.0f     /* one texture repeat, sky units */
#define CLOUD_CELLS 8           /* each way */
#define CLOUD_H     420.0f      /* above the eye, sky units */

/* Tileable value noise (lattice wraps every `per`). */
static float lattice(int x, int y, int per, uint32_t seed) {
    uint32_t h = (uint32_t)(((x % per) + per) % per) * 374761393u + (uint32_t)(((y % per) + per) % per) * 668265263u + seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
static float vnoise(float x, float y, int per, uint32_t seed) {
    const int x0 = (int)SDL_floorf(x), y0 = (int)SDL_floorf(y);
    float fx = x - x0, fy = y - y0;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    const float a = lattice(x0, y0, per, seed), b = lattice(x0 + 1, y0, per, seed);
    const float c = lattice(x0, y0 + 1, per, seed), d = lattice(x0 + 1, y0 + 1, per, seed);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

static uint32_t make_cloud_texture(float cover) {
    uint8_t *px = SDL_malloc(CLOUD_TEX * CLOUD_TEX * 4);
    if (!px) return 0;
    for (int y = 0; y < CLOUD_TEX; ++y)
        for (int x = 0; x < CLOUD_TEX; ++x) {
            float n = 0, amp = 0.5f, sum = 0;
            for (int o = 0, per = 4; o < 5; ++o, per *= 2, amp *= 0.5f) {
                n += amp * vnoise(x * per / (float)CLOUD_TEX, y * per / (float)CLOUD_TEX, per, 17u + (uint32_t)o * 101u);
                sum += amp;
            }
            n /= sum;
            const float lo = 0.62f - cover * 0.3f, hi = lo + 0.25f;
            float a = (n - lo) / (hi - lo);
            a = a < 0 ? 0 : a > 1 ? 1 : a;
            a = a * a * (3 - 2 * a);
            uint8_t *p = px + 4 * (y * CLOUD_TEX + x);
            const uint8_t shade = (uint8_t)(200 + 55 * a);   /* thicker = lighter */
            p[0] = p[1] = p[2] = shade;
            p[3] = (uint8_t)(a * 230);
        }
    const uint32_t tex = acr_render_texture(px, CLOUD_TEX, CLOUD_TEX, 0);
    SDL_free(px);
    return tex;
}

static void mix(const uint8_t a[3], const uint8_t b[3], float t, uint8_t out[3]) {
    for (int k = 0; k < 3; ++k) out[k] = (uint8_t)(a[k] + (b[k] - a[k]) * t + 0.5f);
}

/* A sphere around the eye: the horizon colour below the horizon and at it,
 * blending to the zenith colour overhead (eased, so the haze band is wide). */
static int build_dome(demo_stage *s) {
    const int n = DOME_RINGS * DOME_SEGS * 6 + DOME_SEGS * 6;
    s->dome = SDL_malloc(sizeof *s->dome * (size_t)n);
    if (!s->dome) return 0;
    int k = 0;
    for (int r = -1; r < DOME_RINGS; ++r) {
        /* ring -1: from straight down to the horizon */
        const float e0 = r < 0 ? -1.5707963f : 1.5707963f * r / DOME_RINGS;
        const float e1 = r < 0 ? 0.0f : 1.5707963f * (r + 1) / DOME_RINGS;
        uint8_t c0[3], c1[3];
        const float t0 = r < 0 ? 0 : SDL_powf(e0 / 1.5707963f, 0.6f), t1 = SDL_powf(e1 / 1.5707963f, 0.6f);
        mix(s->horizon, s->zenith, t0, c0);
        mix(s->horizon, s->zenith, t1, c1);
        for (int g = 0; g < DOME_SEGS; ++g) {
            const float a0 = 6.2831853f * g / DOME_SEGS, a1 = 6.2831853f * (g + 1) / DOME_SEGS;
            float p[4][3];
            const float e[4] = { e0, e0, e1, e1 }, a[4] = { a0, a1, a1, a0 };
            for (int i = 0; i < 4; ++i) {
                p[i][0] = DOME_R * SDL_cosf(e[i]) * SDL_cosf(a[i]);
                p[i][1] = DOME_R * SDL_sinf(e[i]);
                p[i][2] = DOME_R * SDL_cosf(e[i]) * SDL_sinf(a[i]);
            }
            const int idx[6] = { 0, 1, 2, 0, 2, 3 };
            for (int i = 0; i < 6; ++i) {
                const uint8_t *c = idx[i] < 2 ? c0 : c1;
                s->dome[k++] = vtx(p[idx[i]], c[0], c[1], c[2], 255);
            }
        }
    }
    s->dome_count = k;
    return 1;
}

static void setup_backdrop(demo_stage *s) {
    if (s->skies) return;                                   /* the game's own sky */
    for (size_t i = 0; i < SDL_arraysize(k_backdrops); ++i) {
        if (k_backdrops[i].id != s->id) continue;
        SDL_memcpy(s->zenith, k_backdrops[i].zenith, 3);
        SDL_memcpy(s->horizon, k_backdrops[i].horizon, 3);
        SDL_memcpy(s->cloud, k_backdrops[i].cloud, 3);
        s->cloud_cover = k_backdrops[i].cover;
        if (!build_dome(s)) return;
        s->cloud_tex = make_cloud_texture(s->cloud_cover);
        s->backdrop = 1;
    }
}

/* far.obj: built like a stage, then every batch copied into a grid of
 * tiles out to the horizon, a little under the stage so the stage's own
 * ground wins where both are. Drawn solid (the game's is see-through). */
/* How much of the stage's own drawn floor lies at height `y` (within 20),
 * as a share of the box round it (*lo / *hi: x, z), overlapping faces
 * counted twice. 0 with no such faces. */
static float floor_cover(const demo_stage *s, float y, float lo[2], float hi[2]) {
    double area = 0;
    lo[0] = lo[1] = 1e9f; hi[0] = hi[1] = -1e9f;
    for (int b = -1; b < s->batches; ++b) {
        const acr_vtx *v = b < 0 ? s->tris : s->batch[b].v;
        const int n = b < 0 ? s->tri_count : s->batch[b].count;
        for (int i = 0; i + 2 < n; i += 3) {
            const acr_vtx *p = v + i;
            if (SDL_fabsf(p[0].y - y) > 20 || SDL_fabsf(p[1].y - y) > 20 || SDL_fabsf(p[2].y - y) > 20) continue;
            area += SDL_fabs(((double)p[1].x - p[0].x) * ((double)p[2].z - p[0].z) -
                             ((double)p[2].x - p[0].x) * ((double)p[1].z - p[0].z)) * 0.5;
            for (int k = 0; k < 3; ++k) {
                lo[0] = SDL_min(lo[0], p[k].x); hi[0] = SDL_max(hi[0], p[k].x);
                lo[1] = SDL_min(lo[1], p[k].z); hi[1] = SDL_max(hi[1], p[k].z);
            }
        }
    }
    const double box = ((double)hi[0] - lo[0]) * ((double)hi[1] - lo[1]);
    return box > 1 ? (float)(area / box) : 0.0f;
}

/* The far ground (2026-12-07, owner's report: "seeing this pattern in
 * almost every stage"). Every far.obj on the MoA disc is the same model: a
 * round sheet 11,750 units across with a square hole in its middle, one
 * texture picture (a quarter of its page) repeated over its faces. Copied
 * into a grid out to the horizon (as before), it showed as round patches
 * with a hole each and dark gaps between them, past the stage's edge.
 * Now: that one picture cut out of its page as a repeating texture, laid
 * over one flat sheet (a grid of 4,000-unit squares, for the fog) from the
 * stage's edge out to the horizon; no gaps, no holes, and far fewer faces
 * than the tiles (~1,500 triangles against ~12,000). Same height, same
 * light, the stage's own floor density (16 units a texel). The way back:
 * return 0 here (docs/CHANGELOG.md). 1: built. */
#define FAR_CELL 4000.0f
#define FAR_TEXEL 16.0f
static int far_ground(demo_stage *s, const demo_stage *tmp, const char *mtl, const char *sdir, float far_y,
                      int cut, const float cut_lo[2], const float cut_hi[2]) {
    /* One textured material only, and its picture. */
    int bi = -1;
    for (int i = 0; i < tmp->batches; ++i)
        if (tmp->batch[i].count) {
            if (bi >= 0 && tmp->batch[i].texture != tmp->batch[bi].texture) return 0;
            bi = i;
        }
    const char *k = mtl ? SDL_strstr(mtl, "map_Kd ") : NULL;
    if (bi < 0 || !k || SDL_strstr(k + 7, "map_Kd ")) return 0;
    char name[256];
    int n = 0;
    for (k += 7; *k && *k != '\n' && *k != '\r' && n + 1 < (int)sizeof name; ++k) name[n++] = *k;
    name[n] = 0;
    /* The part of the page its faces use, and their light. */
    float ulo = 1e9f, uhi = -1e9f, vlo = 1e9f, vhi = -1e9f, rgb[3] = { 0, 0, 0 };
    int cnt = 0;
    for (int i = 0; i < tmp->batches; ++i)
        for (int j = 0; j < tmp->batch[i].count; ++j) {
            const acr_vtx *v = &tmp->batch[i].v[j];
            ulo = SDL_min(ulo, v->u); uhi = SDL_max(uhi, v->u);
            vlo = SDL_min(vlo, v->v); vhi = SDL_max(vhi, v->v);
            rgb[0] += v->r; rgb[1] += v->g; rgb[2] += v->b;
            ++cnt;
        }
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/%s", sdir, name);
    size_t size = 0;
    uint8_t *data = SDL_LoadFile(path, &size);
    if (!data) return 0;
    acr_image img;
    const int ok = acr_png_decode(data, size, &img);
    SDL_free(data);
    if (!ok) return 0;
    const int x0 = (int)SDL_floorf(ulo * img.w + 0.25f), x1 = (int)SDL_ceilf(uhi * img.w - 0.25f);
    const int y0 = (int)SDL_floorf(vlo * img.h + 0.25f), y1 = (int)SDL_ceilf(vhi * img.h - 0.25f);
    const int w = x1 - x0, h = y1 - y0;
    uint32_t tex = 0;
    /* Power-of-two sizes only (GLES 2 repeats no others). */
    if (x0 >= 0 && y0 >= 0 && x1 <= img.w && y1 <= img.h && w >= 8 && h >= 8 && !(w & (w - 1)) && !(h & (h - 1))) {
        uint8_t *rgba = SDL_malloc((size_t)w * h * 4);
        if (rgba) {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const int i = (y0 + y) * img.w + x0 + x;
                    uint8_t *o = rgba + 4 * (y * w + x);
                    if (img.indexed) SDL_memcpy(o, img.palette[img.pixels[i]], 4);
                    else SDL_memcpy(o, img.pixels + 4 * (size_t)i, 4);
                    o[3] = 255;                                     /* drawn solid, as the tiles were */
                }
            tex = acr_render_texture(rgba, w, h, 3);
            SDL_free(rgba);
        }
    }
    acr_image_free(&img);
    if (!tex) return 0;
    /* The sheet: out to the horizon (40,000) past the stage's edge, or
     * round the middle; squares cut at the stage's box edge so none
     * reaches inside it (its pits stay open). */
    const float lo[2] = { cut ? cut_lo[0] : 0, cut ? cut_lo[1] : 0 }, hi[2] = { cut ? cut_hi[0] : 0, cut ? cut_hi[1] : 0 };
    float line[2][64];
    int lines[2] = { 0, 0 };
    for (int a = 0; a < 2; ++a) {
        const float r_lo = lo[a] - 40000.0f, r_hi = hi[a] + 40000.0f;
        const int out = (int)SDL_ceilf(40000.0f / FAR_CELL), in = SDL_min(40, (int)SDL_ceilf((hi[a] - lo[a]) / FAR_CELL));
        for (int i = out; i > 0; --i) line[a][lines[a]++] = SDL_max(r_lo, lo[a] - i * FAR_CELL);
        for (int i = 0; i < in; ++i) line[a][lines[a]++] = lo[a] + (hi[a] - lo[a]) * i / (float)in;
        line[a][lines[a]++] = hi[a];
        for (int i = 1; i <= out; ++i) line[a][lines[a]++] = SDL_min(r_hi, hi[a] + i * FAR_CELL);
    }
    acr_vtx *v = SDL_malloc(sizeof *v * (size_t)(lines[0] * lines[1] * 6));
    if (!v) return 0;
    const uint8_t r = (uint8_t)(rgb[0] / cnt), g = (uint8_t)(rgb[1] / cnt), b = (uint8_t)(rgb[2] / cnt);
    const float per_u = w * FAR_TEXEL, per_v = h * FAR_TEXEL;
    int m = 0;
    for (int j = 0; j + 1 < lines[1]; ++j)
        for (int i = 0; i + 1 < lines[0]; ++i) {
            const float xa = line[0][i], xb = line[0][i + 1], za = line[1][j], zb = line[1][j + 1];
            if (xb - xa < 1 || zb - za < 1) continue;
            const float cx = (xa + xb) / 2, cz = (za + zb) / 2;
            if (cut && cx > lo[0] && cx < hi[0] && cz > lo[1] && cz < hi[1]) continue;
            const float px[4] = { xa, xb, xb, xa }, pz[4] = { za, za, zb, zb };
            static const int idx[6] = { 0, 2, 1, 0, 3, 2 };
            for (int c = 0; c < 6; ++c) {
                const float p[3] = { px[idx[c]], far_y - 6.0f, pz[idx[c]] };
                v[m] = vtx(p, r, g, b, 255);
                v[m].u = p[0] / per_u;
                v[m].v = p[2] / per_v;
                ++m;
            }
        }
    s->far[s->fars].v = v;
    s->far[s->fars].count = m;
    s->far[s->fars].texture = tex;
    ++s->fars;
    SDL_Log("stage: far ground %d triangles (%dx%d texels from %s, one sheet past the stage's edge)", m / 3, w, h, name);
    return 1;
}

static void load_far(demo_stage *s, const char *sdir) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/far.obj", sdir);
    char *obj = mirror_obj(load_text(path));
    SDL_snprintf(path, sizeof path, "%s/far.mtl", sdir);
    char *mtl = load_text(path);
    demo_stage tmp;
    SDL_memset(&tmp, 0, sizeof tmp);
    if (obj && build_faces(&tmp, obj, mtl, sdir, 0)) {
        float lo = 1e9f, hi = -1e9f;
        for (int i = 0; i < tmp.batches; ++i)
            for (int j = 0; j < tmp.batch[i].count; ++j) {
                lo = SDL_min(lo, tmp.batch[i].v[j].x);
                hi = SDL_max(hi, tmp.batch[i].v[j].x);
            }
        const float size = hi - lo;
        int reach = size > 1000.0f ? (int)SDL_ceilf(40000.0f / size) : 0;
        /* A far plane level with the stage's own floor (Snow Bunkers: both
         * at 0) would be drawn over the floor's holes, the pits the ACs drop
         * into. Where the stage's floor already covers the ground (half its
         * box or more; Ocean Platform's sea has none), the far plane's
         * pieces inside that box are left out: it only shows beyond the
         * stage, as on the disc. (2026-12-02, owner's report) */
        float far_y = 0, cut_lo[2] = { 0, 0 }, cut_hi[2] = { 0, 0 };
        int far_n = 0, cut = 0;
        for (int i = 0; i < tmp.batches; ++i)
            for (int j = 0; j < tmp.batch[i].count; ++j) { far_y += tmp.batch[i].v[j].y; ++far_n; }
        if (far_n) {
            far_y /= (float)far_n;
            cut = floor_cover(s, far_y, cut_lo, cut_hi) >= 0.5f;
            if (cut) SDL_Log("stage: far plane left out inside the stage's floor (%.0f..%.0f, %.0f..%.0f)",
                             cut_lo[0], cut_hi[0], cut_lo[1], cut_hi[1]);
        }
        const int tiles = (2 * reach + 1) * (2 * reach + 1);
        if (far_n && far_ground(s, &tmp, mtl, sdir, far_y, cut, cut_lo, cut_hi)) reach = 0;   /* done: no tiles */
        for (int i = 0; i < tmp.batches && s->fars < 4 && reach; ++i) {
            const int n = tmp.batch[i].count;
            if (!n) continue;
            acr_vtx *v = SDL_malloc(sizeof *v * (size_t)n * (size_t)tiles);
            if (!v) break;
            int k = 0;
            for (int tz = -reach; tz <= reach; ++tz)
                for (int tx = -reach; tx <= reach; ++tx)
                    for (int j = 0; j + 2 < n; j += 3) {
                        int inside = cut;
                        for (int c = 0; c < 3 && inside; ++c) {
                            const float x = tmp.batch[i].v[j + c].x + tx * size, z = tmp.batch[i].v[j + c].z + tz * size;
                            inside = x >= cut_lo[0] - 1 && x <= cut_hi[0] + 1 && z >= cut_lo[1] - 1 && z <= cut_hi[1] + 1;
                        }
                        if (inside) continue;
                        for (int c = 0; c < 3; ++c) {
                            v[k] = tmp.batch[i].v[j + c];
                            v[k].x += tx * size;
                            v[k].z += tz * size;
                            v[k].y -= 6.0f;
                            v[k].a = 255;
                            ++k;
                        }
                    }
            s->far[s->fars].v = v;
            s->far[s->fars].count = k;
            s->far[s->fars].texture = tmp.batch[i].texture;
            ++s->fars;
        }
    }
    demo_stage_free_draw(&tmp);
    SDL_free(obj); SDL_free(mtl);
}

/* lights.txt (acr_stages_moa.c write_lights): game axes, x not mirrored.
 * Kept with the engine's x, as the collision is. */
static void read_lights(const char *text, demo_stage *s) {
    int n = 0, cap = 0;
    for (const char *p = text; p && *p; ) {
        const char *e = SDL_strchr(p, '\n');
        if (!SDL_strncmp(p, "set ", 4)) {
            long v[23];
            int k = 0;
            char *q = (char *)p + 4;
            for (; k < 23; ++k) {
                char *end;
                v[k] = SDL_strtol(q, &end, 10);
                if (end == q) break;
                q = end;
            }
            if (k >= 22 && v[0] >= 0 && v[0] < 32) {
                const int i = (int)v[0];
                for (int j = 0; j < 9; ++j) { s->light_set[i].llm[j] = (int16_t)v[1 + j]; s->light_set[i].lcm[j] = (int16_t)v[10 + j]; }
                for (int j = 0; j < 3; ++j) s->light_set[i].bk[j] = (uint8_t)SDL_clamp(v[19 + j], 0, 255);
                s->light_set[i].ok = 1;
            }
        } else if (!SDL_strncmp(p, "area ", 5)) {
            long v[7];
            int k = 0;
            char *q = (char *)p + 5;
            for (; k < 7; ++k) {
                char *end;
                v[k] = SDL_strtol(q, &end, 10);
                if (end == q) break;
                q = end;
            }
            if (k == 7 && v[6] >= 0 && v[6] < 32) {
                if (n == cap) {
                    cap = cap ? cap * 2 : 64;
                    void *grown = SDL_realloc(s->light_area, sizeof *s->light_area * (size_t)cap);
                    if (!grown) break;
                    s->light_area = grown;
                }
                struct demo_stage_light_area *a = &s->light_area[n++];
                for (int j = 0; j < 3; ++j) { a->lo[j] = (int32_t)v[j]; a->hi[j] = (int32_t)v[3 + j]; }
                if (!acr_gen1_world_mirror) { a->lo[0] = (int32_t)-v[3]; a->hi[0] = (int32_t)-v[0]; }
                a->set = (uint8_t)v[6];
            }
        }
        p = e ? e + 1 : NULL;
    }
    s->light_areas = n;
}

int demo_stage_light(const demo_stage *s, const float pos[3], acr_lighting *out) {
    if (!s->ok || s->light_areas <= 0) return 0;
    /* the area whose box is nearest (0 inside it); game y is down */
    const float p[3] = { pos[0], -pos[1], pos[2] };
    int best = -1;
    float best_d = 0;
    for (int i = 0; i < s->light_areas; ++i) {
        const struct demo_stage_light_area *a = &s->light_area[i];
        if (!s->light_set[a->set].ok) continue;
        float d = 0;
        for (int k = 0; k < 3; ++k) {
            const float lo = (float)SDL_min(a->lo[k], a->hi[k]), hi = (float)SDL_max(a->lo[k], a->hi[k]);
            const float o = p[k] < lo ? lo - p[k] : p[k] > hi ? p[k] - hi : 0.0f;
            d += o * o;
        }
        if (best < 0 || d < best_d) { best = i; best_d = d; }
    }
    if (best < 0) return 0;
    const int mirror = s->mirror;
    const int16_t *llm = s->light_set[s->light_area[best].set].llm, *lcm = s->light_set[s->light_area[best].set].lcm;
    const uint8_t *bk = s->light_set[s->light_area[best].set].bk;
    /* GTE, per channel: i = BK x 16 + sum(LCM x lim(L . n)) / 4096 (4096 = 1), and
     * the colour 0x40 x i / 4096, where 128 is the texel as it is. acr_light:
     * colour = surface x (ambient + sum(light x dot)) / 128, so for a surface of
     * 128 (the texel as it is): ambient = BK / 4, a light's channel = LCM / 64.
     * A light row L points toward the light; acr_light wants the way it travels. */
    out->ambient_r = (uint8_t)(bk[0] / 4);
    out->ambient_g = (uint8_t)(bk[1] / 4);
    out->ambient_b = (uint8_t)(bk[2] / 4);
    out->count = 3;
    for (int j = 0; j < 3; ++j) {
        const int gx = llm[j * 3], gy = llm[j * 3 + 1], gz = llm[j * 3 + 2];
        const int ex = mirror ? gx : -gx, ey = -gy, ez = gz;   /* game -> engine axes */
        acr_light_dir *d = &out->light[j];
        d->dx = (int16_t)-ex; d->dy = (int16_t)-ey; d->dz = (int16_t)-ez;
        d->r = (uint8_t)SDL_clamp(lcm[0 * 3 + j] / 64, 0, 255);
        d->g = (uint8_t)SDL_clamp(lcm[1 * 3 + j] / 64, 0, 255);
        d->b = (uint8_t)SDL_clamp(lcm[2 * 3 + j] / 64, 0, 255);
    }
    return 1;
}

int demo_stage_mirror = 1;

int demo_stage_load(const char *dir, int id, demo_stage *out) {
    SDL_memset(out, 0, sizeof *out);
    const int mirror_before = acr_gen1_world_mirror;
    acr_gen1_world_mirror = demo_stage_mirror;   /* the setting, taken as a stage loads */
    out->mirror = demo_stage_mirror;
    char path[1200];
    char sdir[1100];
    SDL_snprintf(sdir, sizeof sdir, "%s/stages/%02d", dir, id);
#ifdef ACR_GEN2
    if (id >= DEMO_STAGE_AC2_BASE) {   /* [Gen2] an Armored Core 2 stage (acr_stages_ac2.c) */
        SDL_snprintf(sdir, sizeof sdir, "%s/gen2/ac2/stages/%d", dir, id - DEMO_STAGE_AC2_BASE);
        out->smooth = 1;
    }
#endif
    SDL_snprintf(path, sizeof path, "%s/collision.obj", sdir);
    char *coll = mirror_obj(load_text(path));
    SDL_snprintf(path, sizeof path, "%s/stage.toml", sdir);
    char *toml = load_text(path);
    SDL_snprintf(path, sizeof path, "%s/visual.obj", sdir);
    char *vis = mirror_obj(load_text(path));
    SDL_snprintf(path, sizeof path, "%s/visual.mtl", sdir);
    char *mtl = load_text(path);
    int ok = coll && toml && acr_gen1_stage_parse(coll, &out->collision) &&
             read_start(toml, "start_1", out->start[0]) && read_start(toml, "start_2", out->start[1]);
    if (ok) {
        out->own_bounds = read_out_of_area(toml, out->own_bound, ACR_GEN1_STAGE_BOUNDS);
        SDL_memcpy(out->collision.bound, out->own_bound, sizeof out->own_bound);
        out->collision.bounds = out->own_bounds;
    }
    /* Mission maps (stages 0-19) keep the arena's two start records, but
     * the mission engine doesn't use them as drops: some sit side by side or
     * off the floor. Maps used by the mission tests get their own starts
     * here until missions bring their drop points (docs/research/gen1-stages.md,
     * "Mission maps"). */
    if (ok) {
        static const struct { int id; int32_t start[2][4]; } k_mission_starts[] = {
            /* 11, the four-pillar hall (P4 Qualifier): facing each other down the
             * middle, clear of the four pillars; the floor is at 3,000. */
            { 11, { { 0, 3000, -8000, 0 }, { 0, 3000, 8000, 2048 } } },
            /* 1 and 6 are sea maps: their class 1 / 4 ground is the water,
             * which ACs pass through, and the arena starts sit over it. 1: on
             * the long ship's deck (-250), facing each other along it; 6: on
             * the platform in the middle (-500). */
            { 1, { { -6600, -250, 0, 3072 }, { -9000, -250, 0, 1024 } } },
            { 6, { { 0, -500, -2500, 0 }, { 0, -500, 2500, 2048 } } },
        };
        int fixed = 0;
        for (size_t i = 0; i < sizeof k_mission_starts / sizeof k_mission_starts[0]; ++i)
            if (k_mission_starts[i].id == id) {
                SDL_memcpy(out->start, k_mission_starts[i].start, sizeof out->start);
                for (int k = 0; k < 2; ++k) { out->start[k][0] = ACR_FX(out->start[k][0]); out->start[k][3] = ACR_FYAW(out->start[k][3]); }
                fixed = 1;
            }
        /* The other mission maps: the player at the map's record 0, which
         * stands on the floor on 15 of the 20 maps and over it on 3 and 5
         * (a drop from the air), so it is very likely the mission's drop
         * (docs/research/gen1-stages.md, "Missions"); the target 2,500
         * ahead, facing back. Not 13 (record 0 is outside the map). Imports
         * from before 2026-11-23 have no objects.toml and keep the arena's. */
        out->record0_ok = 0;
        if (acr_gen1_mission_map_ok(id)) {
            SDL_snprintf(path, sizeof path, "%s/objects.toml", sdir);
            char *objs = load_text(path);
            const char *r0 = objs ? SDL_strstr(objs, "[[point]]\nrecord   = 0\n") : NULL;
            int32_t p[4] = { 0, 0, 0, 0 };
            const char *pos = r0 ? SDL_strstr(r0, "position") : NULL;
            int got = 0;
            if (pos && (pos = SDL_strchr(pos, '['))) {
                char *q = (char *)pos + 1, *e;
                for (; got < 3; ++got) {
                    p[got] = (int32_t)SDL_strtol(q, &e, 10);
                    if (e == q) break;
                    q = e;
                    while (*q == ',' || *q == ' ') ++q;
                }
            }
            if (got == 3) {
                const char *f = SDL_strstr(r0, "facing");
                p[3] = f && (f = SDL_strchr(f, '=')) ? (int32_t)SDL_atoi(f + 1) & 4095 : 0;
                p[0] = ACR_FX(p[0]);
                p[3] = ACR_FYAW(p[3]);
                const float a = (float)p[3] * (6.2831853f / 4096.0f);
                SDL_memcpy(out->record0, p, sizeof p);
                out->record0_ok = 1;
                if (!fixed && id != 13) {
                    SDL_memcpy(out->start[0], p, sizeof p);
                    out->start[1][0] = p[0] + (int32_t)(sinf(a) * 2500.0f);
                    out->start[1][1] = p[1];
                    out->start[1][2] = p[2] + (int32_t)(cosf(a) * 2500.0f);
                    out->start[1][3] = (p[3] + 2048) & 4095;
                }
            }
            SDL_free(objs);
        }
    }
    /* The game's own collision (imports from 2026-11-19 on): walls and
     * floors then follow the game's rules instead of the stand-ins. */
    if (ok) {
        SDL_snprintf(path, sizeof path, "%s/collision.txt", sdir);
        char *game = load_text(path);
        if (game && !acr_gen1_stage_parse_game(game, &out->collision))
            SDL_Log("stage %02d: collision.txt unreadable; using the stand-in walls and floors", id);
        SDL_free(game);
    }
    /* The textured models; imports from before 2026-11-19 (or a stage
     * without them) fall back to the flat green ones, with outlines. */
    g_build_ac1 = id >= ACR_GEN1_AC1_MAP_BASE && id < ACR_GEN1_AC1_MAP_BASE + 61;
    int drawn = ok && vis && build_faces(out, vis, mtl, sdir, 0);
    g_build_ac1 = 0;
#ifdef ACR_GEN2
    /* [Gen2] the rest of an AC2 stage's models: visual-1.obj, visual-2.obj, ...
     * (16 materials a file), added to the first's. */
    for (int f = 1; drawn && out->smooth && f < 16; ++f) {
        SDL_snprintf(path, sizeof path, "%s/visual-%d.obj", sdir, f);
        char *more = mirror_obj(load_text(path));
        if (!more) break;
        SDL_snprintf(path, sizeof path, "%s/visual-%d.mtl", sdir, f);
        char *more_mtl = load_text(path);
        if (!build_faces(out, more, more_mtl, sdir, 0)) SDL_Log("stage %d: visual-%d.obj unreadable", id, f);
        SDL_free(more); SDL_free(more_mtl);
    }
#endif
    if (ok && !drawn) {
        demo_stage_free_draw(out);
        SDL_free(vis); SDL_free(mtl);
        SDL_snprintf(path, sizeof path, "%s/simple.obj", sdir);
        vis = mirror_obj(load_text(path));
        SDL_snprintf(path, sizeof path, "%s/simple.mtl", sdir);
        mtl = load_text(path);
        if (!vis) {   /* the first stage import named the flat models visual.obj */
            SDL_snprintf(path, sizeof path, "%s/visual.obj", sdir);
            vis = mirror_obj(load_text(path));
            SDL_snprintf(path, sizeof path, "%s/visual.mtl", sdir);
            mtl = load_text(path);
        }
        drawn = vis && build_faces(out, vis, mtl, sdir, 0) && build_edges(out, vis);
    }
    ok = ok && drawn;
    if (ok) {
        /* The sky: its faces built as a stage of their own, then kept. */
        SDL_snprintf(path, sizeof path, "%s/sky.obj", sdir);
        char *sky = mirror_obj(load_text(path));
        SDL_snprintf(path, sizeof path, "%s/sky.mtl", sdir);
        char *sky_mtl = load_text(path);
        demo_stage tmp;
        SDL_memset(&tmp, 0, sizeof tmp);
        tmp.smooth = out->smooth;
        if (sky && build_faces(&tmp, sky, sky_mtl, sdir, 1)) {
            for (int i = 0; i < tmp.batches; ++i) {
                if (tmp.batch[i].count && out->skies < DEMO_STAGE_SKIES) {
                    out->sky[out->skies].v = tmp.batch[i].v;
                    out->sky[out->skies].count = tmp.batch[i].count;
                    out->sky[out->skies].texture = tmp.batch[i].texture;
                    ++out->skies;
                    tmp.batch[i].v = NULL;
                }
            }
        }
        demo_stage_free_draw(&tmp);
        SDL_free(sky); SDL_free(sky_mtl);
        out->ok = 1;
        out->id = id;
        SDL_snprintf(path, sizeof path, "%s/gimmicks.txt", sdir);
        out->gimmicks = load_text(path);
        load_far(out, sdir);
        setup_backdrop(out);
#ifdef ACR_GEN2
        /* [Gen2] an AC2 stage without a sky model: its fog colour behind it
         * (stage.toml fog, the PS2's FOGCOL; the sea arena's is sky blue). */
        const char *fg = out->smooth ? SDL_strstr(toml, "\nfog = [") : NULL;
        if (fg) {
            int c[5] = { 0, 0, 0, 0, 0 };
            const int got = SDL_sscanf(fg + 8, "%d, %d, %d, %d, %d", &c[0], &c[1], &c[2], &c[3], &c[4]);
            if (got >= 3) {
                for (int k = 0; k < 3; ++k) out->fog_rgb[k] = (uint8_t)SDL_clamp(c[k], 0, 255);
                if (!out->skies) {
                    SDL_memcpy(out->zenith, out->fog_rgb, 3);
                    SDL_memcpy(out->horizon, out->fog_rgb, 3);
                    out->backdrop = build_dome(out);
                }
            }
            /* and the fog itself (imports from 2026-12-07 evening on: start, end) */
            if (got == 5 && c[4] > c[3]) { out->fog_on = 1; out->fog_start = (float)c[3]; out->fog_end = (float)c[4]; }
        }
#endif
        const char *n = SDL_strstr(toml, "name = \"");
        if (n) {
            n += 8;
            int k = 0;
            while (n[k] && n[k] != '"' && k < (int)sizeof out->name - 1) { out->name[k] = n[k]; ++k; }
            out->name[k] = 0;
        }
        /* A square inside the walls (round arenas: the circle's inner square). */
        const acr_gen1_stage *c = &out->collision;
        const int32_t hx = (c->hi[0] - c->lo[0]) / 2, hz = (c->hi[2] - c->lo[2]) / 2;
        out->half = (hx < hz ? hx : hz) * 7 / 10;
    }
    if (ok) {
        SDL_snprintf(path, sizeof path, "%s/lights.txt", sdir);
        char *lights = load_text(path);
        if (lights) read_lights(lights, out);
        SDL_free(lights);
    }
    SDL_free(coll); SDL_free(toml); SDL_free(vis); SDL_free(mtl);
    if (!ok) {
        demo_stage_free(out);
        acr_gen1_world_mirror = mirror_before;   /* nothing loaded: the stage still in use keeps its side */
    }
    return ok;
}

static void demo_stage_free_draw(demo_stage *s) {
    /* their copies on the graphics chip (acr_render_mesh_kept) go first */
    acr_render_kept_drop(s->tris); acr_render_kept_drop(s->semi);
    for (int i = 0; i < s->batches; ++i) acr_render_kept_drop(s->batch[i].v);
    for (int i = 0; i < s->fars; ++i) acr_render_kept_drop(s->far[i].v);
    SDL_free(s->tris); SDL_free(s->semi); SDL_free(s->edges);
    SDL_free(s->tri_area); SDL_free(s->semi_area);
    s->tris = s->semi = s->edges = NULL;
    s->tri_area = s->semi_area = NULL;
    s->tri_count = s->semi_count = s->edge_count = 0;
    for (int i = 0; i < s->batches; ++i) { SDL_free(s->batch[i].v); SDL_free(s->batch[i].area); }   /* textures stay with GL */
    s->batches = 0;
    for (int i = 0; i < s->skies; ++i) SDL_free(s->sky[i].v);
    s->skies = 0;
    for (int i = 0; i < s->fars; ++i) SDL_free(s->far[i].v);
    s->fars = 0;
    SDL_free(s->dome);
    s->dome = NULL;
    s->dome_count = 0;
    s->backdrop = 0;
    s->textured = 0;
}

void demo_stage_free(demo_stage *s) {
    SDL_free(s->gimmicks);
    SDL_free(s->light_area);
    s->gimmicks = NULL;
    acr_gen1_stage_free(&s->collision);
    demo_stage_free_draw(s);
    SDL_memset(s, 0, sizeof *s);
}

static void move_vtx(acr_vtx *v, const int16_t *area, int count, int a, const float d[3]) {
    if (!v || !area) return;
    for (int i = 0; i < count; ++i)
        if (area[i] == a) { v[i].x += d[0]; v[i].y += d[1]; v[i].z += d[2]; }
}

void demo_stage_place_area(demo_stage *s, int area, const int32_t off[3]) {
    if (!s->ok || area < 0) return;
    int i = 0;
    while (i < s->drawn_moveds && s->drawn_moved[i].area != area) ++i;
    if (i == s->drawn_moveds) {
        if ((!off[0] && !off[1] && !off[2]) || s->drawn_moveds >= ACR_GEN1_STAGE_MOVED) return;
        s->drawn_moved[i].area = (int16_t)area;
        SDL_memset(s->drawn_moved[i].off, 0, sizeof s->drawn_moved[i].off);
        ++s->drawn_moveds;
    }
    const int32_t step[3] = { off[0] - s->drawn_moved[i].off[0], off[1] - s->drawn_moved[i].off[1],
                              off[2] - s->drawn_moved[i].off[2] };
    SDL_memcpy(s->drawn_moved[i].off, off, sizeof s->drawn_moved[i].off);
    if (!step[0] && !step[1] && !step[2]) return;
    /* Game-axes step -> the drawn world (engine x via ACR_GX, y up). */
    const float d[3] = { (float)ACR_GX(step[0]), (float)-step[1], (float)step[2] };
    for (int i = 0; i < s->batches; ++i) move_vtx(s->batch[i].v, s->batch[i].area, s->batch[i].count, area, d);
    move_vtx(s->tris, s->tri_area, s->tri_count, area, d);
    move_vtx(s->semi, s->semi_area, s->semi_count, area, d);
    for (int i = 0; i < s->batches; ++i) acr_render_kept_changed(s->batch[i].v);
    acr_render_kept_changed(s->tris);
    acr_render_kept_changed(s->semi);
}

void demo_stage_draw(const demo_stage *s, int pass) {
    if (!s->ok) return;
    /* kept on the graphics chip (acr_render_mesh_kept): the stage changes only
     * when an area moves (demo_stage_place_area says so) */
    if (pass == 0) {
        for (int i = 0; i < s->fars; ++i) acr_render_mesh_kept(s->far[i].v, s->far[i].count, s->far[i].texture, ACR_MESH_PS1_TEXEL);
        for (int i = 0; i < s->batches; ++i)
            if (s->batch[i].count && !s->batch[i].semi)
                acr_render_mesh_kept(s->batch[i].v, s->batch[i].count, s->batch[i].texture,
                                ACR_MESH_PS1_TEXEL | ACR_MESH_LAYER(s->batch[i].overlay));
        if (s->tri_count) acr_render_mesh_kept(s->tris, s->tri_count, 0, 0);
        if (s->edge_count) acr_render_lines(s->edges, s->edge_count);
    } else {
        /* See-through glass and the like: 50/50 (the PS1's default blend). */
        for (int i = 0; i < s->batches; ++i)
            if (s->batch[i].count && s->batch[i].semi)
                acr_render_mesh_kept(s->batch[i].v, s->batch[i].count, s->batch[i].texture,
                                ACR_MESH_PS1_TEXEL | ACR_MESH_SEMI | ACR_MESH_LAYER(s->batch[i].overlay));
        if (s->semi_count) acr_render_mesh_kept(s->semi, s->semi_count, 0, ACR_MESH_SEMI);
    }
}

void demo_stage_draw_sky(const demo_stage *s, const float eye[3], float t) {
    if (!s->ok) return;
    for (int i = 0; i < s->skies; ++i) acr_render_sky(s->sky[i].v, s->sky[i].count, s->sky[i].texture, eye);
    if (!s->backdrop) return;
    acr_render_sky(s->dome, s->dome_count, 0, eye);
    if (!s->cloud_tex) return;
    /* The cloud layer: a grid of texture repeats overhead, drifting, fading
     * out toward the horizon. */
    static acr_vtx v[CLOUD_CELLS * CLOUD_CELLS * 6];
    const float half = CLOUD_CELL * CLOUD_CELLS / 2, drift = SDL_fmodf(t * 18.0f, CLOUD_CELL);
    int k = 0;
    for (int cz = 0; cz < CLOUD_CELLS; ++cz)
        for (int cx = 0; cx < CLOUD_CELLS; ++cx) {
            const float x0 = -half + cx * CLOUD_CELL + drift - CLOUD_CELL / 2, z0 = -half + cz * CLOUD_CELL;
            const float px[4] = { x0, x0 + CLOUD_CELL, x0 + CLOUD_CELL, x0 };
            const float pz[4] = { z0, z0, z0 + CLOUD_CELL, z0 + CLOUD_CELL };
            const float u[4] = { 0, 1, 1, 0 }, w[4] = { 0, 0, 1, 1 };
            const int idx[6] = { 0, 1, 2, 0, 2, 3 };
            for (int i = 0; i < 6; ++i) {
                const int c = idx[i];
                const float d = SDL_sqrtf(px[c] * px[c] + pz[c] * pz[c]) / half;
                const float fade = d >= 1 ? 0 : 1 - d * d;
                const float p[3] = { px[c], CLOUD_H, pz[c] };
                v[k] = vtx(p, (uint8_t)(s->cloud[0] / 2), (uint8_t)(s->cloud[1] / 2), (uint8_t)(s->cloud[2] / 2),
                           (uint8_t)(255 * fade));
                v[k].u = u[c];
                v[k].v = w[c];
                ++k;
            }
        }
    acr_render_sky(v, k, s->cloud_tex, eye);
}

int demo_stage_blue_sky(const demo_stage *s) {
    /* Bright and blue overhead: blue at least 140 and well above red (night,
     * space, dusk, overcast and under-water skies all fail one of these). */
    if (!s->ok || !s->backdrop) return 0;
    const int r = s->zenith[0], g = s->zenith[1], b = s->zenith[2];
    return b >= 140 && b > r + 40 && b > g;
}

int demo_stage_desert(const demo_stage *s) {
    return s->ok && (s->id == 15 || s->id == 81);
}

int demo_stage_fog(const demo_stage *s, acr_fog *out) {
    if (s->ok && s->smooth) {   /* [Gen2] an AC2 stage: its own fog, or none */
        if (!s->fog_on) return 0;
        out->start = s->fog_start;
        out->end = s->fog_end;
        out->r = s->fog_rgb[0]; out->g = s->fog_rgb[1]; out->b = s->fog_rgb[2];
        return 1;
    }
    if (!s->ok || !s->backdrop) return 0;
    out->start = 18000.0f;
    out->end = 39000.0f;
    out->r = s->horizon[0];
    out->g = s->horizon[1];
    out->b = s->horizon[2];
    return 1;
}
