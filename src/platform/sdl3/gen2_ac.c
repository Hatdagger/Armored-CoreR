#include "gen2_ac.h"

#include <SDL3/SDL.h>
#include <math.h>

#define CGLTF_IMPLEMENTATION
#include "../../third_party/cgltf/cgltf.h"

#include "acr_render.h"
#include "acr_gen2_move.h"
#include "acr_gen2_acfile.h"
#include "../../model/acr_png.h"
#include "emblem.h"

/* glb units -> Gen 1 model space (tools/acr_import/acr_models_ac2.h ACR_AC2_SCALE) */
#define GEN2_UNIT 83.5f
/* AC2 frames of standing untouched before the idle loop (0x13b938: +0xce4 past 0x708) */
#define GEN2_IDLE_FRAMES 1800
#define GEN2_MAX_VERTS (8192 * 3)
#define GEN2_MAX_TEX 32
/* [Gen2] A stowed back cannon's barrel when the import has no fold from the
 * disc (before 2026-12-10): ~75 degrees up, a look. The disc's own (the
 * unit's motion bank, build.toml fold_angle_l/_r) is -180: folded back. */
#define GEN2_FOLD_RAD 1.3f

typedef struct gen2_prim {
    int node, verts, tex;          /* tex: index into tex[] or -1 */
    uint8_t r, g, b;
    uint8_t kind;                  /* GEN2_PK_*: which part it belongs to (its node's name), for gen2_ac_rig */
    uint8_t emblem;                /* [Gen2] the arms' emblem square (material "emblem"): the pilot's emblem */
    float *pos, *nrm, *uv;         /* node-local, verts x 3/3/2 */
} gen2_prim;

/* A primitive's part, from acr-import's node names ("booster_0310_mesh0"). */
enum { GEN2_PK_OTHER, GEN2_PK_BOOSTER, GEN2_PK_CORE, GEN2_PK_ARMS };

typedef struct gen2_track {       /* one animation channel, resolved */
    int node, path;                /* path: 1 translation, 2 rotation */
    int keys;
    const float *t, *v;            /* times, values (3 or 4 per key) */
} gen2_track;

typedef struct gen2_clip {
    char name[48];
    float length;
    int loop, first, count;        /* tracks[first .. first + count) */
} gen2_clip;

struct gen2_ac {
    cgltf_data *data;
    int nprim, nclip, ntrack, nnodes;
    gen2_prim *prim;
    gen2_clip *clip;
    gen2_track *track;
    float *rest;                   /* per node: t[3], q[4] */
    float *world;                  /* per node: 4x4 column-major */
    float *keybuf;                 /* all key data, unpacked */
    uint32_t tex[GEN2_MAX_TEX];
    int ntex;
    /* playback */
    int cur, forced;
    float time;
    Uint64 last_ns;
    float lx, ly, lz, air_s;
    int have_last;
    int idle, walk, jump;
    int driven;                    /* gen2_ac_follow picks the clip */
    /* [Gen2] AC2's blend into a new motion (0x127c10 / 0x127934): each
     * AC2 frame k of n the pose moves k / n of the way from where it was
     * drawn to the new motion's, so a change eases in (n by state, read
     * from the state entry code: stand 120 frames, walk 20, turn 120 ...). */
    float *drawn;                  /* per node: t[3], q[4] as last drawn */
    int have_drawn;
    int blend_k, blend_n;
    float blend_acc;               /* AC2 frames owed (60 a second) */
    /* [Gen2] 2026-12-17: AC2 gives some body regions their own blend
     * length (the nodes' +0xc4, written after the play call in the walk,
     * glide, stand-on-tracks and landing states): the core's twist (node 3,
     * here core_*_mesh0's rotation), the pelvis (node 22, legs_*_mesh0's
     * rotation) and the centre's movement (node 1, both meshes'
     * translation). 0 = the motion's own blend. */
    int node_core, node_legs;      /* glTF nodes, -1 none */
    int reg_core, reg_legs, reg_centre;
    int legs_group;                /* the motion set's legs group (gait.toml motion_set), -1 unknown */
    char *gait_toml;               /* <folder>/gait.toml (acr-import), or NULL */
    char *build_toml;              /* <folder>/build.toml: its parts' numbers (acr_gen2_acfile.h), or NULL */
    char *ai_toml;                 /* [Gen2] <folder>/ai.toml: an arena Raven's pilot (acr_gen1_ai_parse), or NULL */
    uint8_t *ai_bin;               /* [Gen2] <folder>/ac2-ai.bin: the Raven's own AC2 pilot data (acr_gen2_ai.h), or NULL */
    size_t ai_bin_len;
    /* [Gen2] Back cannons (build.toml fold_back_l / _r): the barrel node
     * (its meshes past mesh 0) folds up while the cannon is not the picked weapon. */
    int fold_node[2];              /* the cannon's base mesh (back_<B id>_mesh0), -1 none */
    float fold[2];                 /* 0 out (firing pose) .. 1 folded */
    float fold_rad[2];             /* folded: its turn about x (radians; the disc's, or -GEN2_FOLD_RAD) */
    float fold_rate[2];            /* of fold a second: 60 / the deploy clip's frames */
    uint8_t fold_stow[2];          /* 0: AC2 has no stow clip, it stays out once deployed */
    uint8_t fold_out[2];           /* it has been deployed */
    int back_ready;                /* bit 0 left, bit 1 right: gen2_ac_back_ready */
    /* [Gen2] A raised shield (gen2_ac_shield): AC2 plays motion 61, the
     * guard pose, on the left arm's nodes alone (motion nodes 13-16 = arms
     * mesh 0-3) as a second channel over the body's motion, blended in and
     * out over 60 frames (SLUS_200.14 0x13DCB0 / 0x13DDC0). */
    int shield_clip;               /* the 61_ clip, -1: the import has none */
    int shield_up;
    float shield_w;                /* 0 lowered .. 1 raised */
    float shield_t;                /* seconds since raised (the clip's time) */
    /* Where the last draw put the booster's back and the left arm (world
     * units), for the shared effects' rig (gen2_ac_rig). */
    int rig_ok, rig_nozzles, rig_blade;
    float rig_nozzle[2][3], rig_root[3], rig_tip[3];
    /* [Gen2] The emblem on the left shoulder (gen2_ac_set_emblem): an arena
     * Raven's own emblem.png, or the Gen 2 garage's pick (emblem.txt in its
     * folder). 0: the square isn't drawn (no emblem chosen). */
    uint32_t emblem_tex;
    char emblem_id[EMBLEM_ID_MAX];
};

static acr_vtx g_out[GEN2_MAX_VERTS];
static int gait_list(const char *t, const char *key, float *v, int max);

/* [Gen2] The textures already made, by their PNG's bytes: an AC loaded again
 * (the Gen 2 garage's preview is rebuilt at every part change) takes the
 * same parts' textures back, as the renderer can't free one. */
#define TEX_CACHE 1024
static struct { uint64_t hash; uint32_t size, tex; } g_tex_cache[TEX_CACHE];
static int g_tex_cached;

static uint64_t png_hash(const uint8_t *d, size_t n) {
    uint64_t h = 1469598103934665603ull;   /* FNV-1a */
    for (size_t i = 0; i < n; ++i) h = (h ^ d[i]) * 1099511628211ull;
    return h;
}

static uint32_t png_texture(const uint8_t *data, size_t size) {
    const uint64_t hash = png_hash(data, size);
    for (int i = 0; i < g_tex_cached; ++i)
        if (g_tex_cache[i].hash == hash && g_tex_cache[i].size == (uint32_t)size) return g_tex_cache[i].tex;
    acr_image img;
    if (!acr_png_decode(data, size, &img)) return 0;
    uint32_t tex = 0;
    uint8_t *rgba = SDL_malloc((size_t)img.w * img.h * 4);
    if (rgba) {
        for (int i = 0; i < img.w * img.h; ++i)
            SDL_memcpy(rgba + 4 * i, img.indexed ? img.palette[img.pixels[i]] : img.pixels + 4 * i, 4);
        tex = acr_render_texture(rgba, img.w, img.h, 0);
        SDL_free(rgba);
    }
    acr_image_free(&img);
    if (tex && g_tex_cached < TEX_CACHE) {
        g_tex_cache[g_tex_cached].hash = hash;
        g_tex_cache[g_tex_cached].size = (uint32_t)size;
        g_tex_cache[g_tex_cached++].tex = tex;
    }
    return tex;
}

static int find_clip(const gen2_ac *g, const char *prefix) {
    const size_t n = SDL_strlen(prefix);
    for (int i = 0; i < g->nclip; ++i)
        if (!SDL_strncmp(g->clip[i].name, prefix, n)) return i;
    return -1;
}

static float *read_floats(cgltf_accessor *a, int comps, float **at) {
    float *o = *at;
    for (cgltf_size i = 0; i < a->count; ++i) cgltf_accessor_read_float(a, i, o + i * comps, (cgltf_size)comps);
    *at += a->count * comps;
    return o;
}

/* [Gen2] The ACs acr-import assembled (gen2/ac2/acs.toml): GEN 2 TEST's
 * opponents. An import from before them has only test-ac. Each is loaded
 * once and kept (the renderer has no way to free a texture). */
static acr_gen2_roster g_roster;
static int g_roster_sel;
static gen2_ac *g_loaded[ACR_GEN2_ROSTER_MAX];
static uint8_t g_tried[ACR_GEN2_ROSTER_MAX];

int gen2_roster_load(const char *import_dir) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/acs.toml", import_dir);
    char *t = SDL_LoadFile(path, NULL);
    acr_gen2_roster r;
    if (!t || !acr_gen2_roster_parse(t, &r)) {
        SDL_memset(&r, 0, sizeof r);
        r.count = 1;
        SDL_strlcpy(r.dir[0], "test-ac", sizeof r.dir[0]);
        SDL_strlcpy(r.name[0], "TEST AC", sizeof r.name[0]);
    }
    SDL_free(t);
    for (int i = 0; i < ACR_GEN2_ROSTER_MAX; ++i)   /* a re-import may have changed the list: look again */
        if (i >= r.count || i >= g_roster.count || SDL_strcmp(r.dir[i], g_roster.dir[i])) {
            if (g_loaded[i]) gen2_ac_free(g_loaded[i]);
            g_loaded[i] = NULL;
            g_tried[i] = 0;
        } else if (!g_loaded[i]) g_tried[i] = 0;
    g_roster = r;
    if (g_roster_sel >= g_roster.count) g_roster_sel = 0;
    return g_roster.count;
}

int gen2_roster_count(void) { return g_roster.count; }
const char *gen2_roster_name(int i) { return i >= 0 && i < g_roster.count ? g_roster.name[i] : "TEST AC"; }
void gen2_roster_select(int i) { g_roster_sel = i >= 0 && i < g_roster.count ? i : 0; }
int gen2_roster_selected(void) { return g_roster_sel; }
const char *gen2_roster_dir(int i) { return i >= 0 && i < g_roster.count ? g_roster.dir[i] : NULL; }

static gen2_ac *load_dir(const char *import_dir, const char *folder);

gen2_ac *gen2_ac_load(const char *import_dir) {
    if (!g_roster.count) gen2_roster_load(import_dir);
    return gen2_ac_load_index(import_dir, g_roster_sel);
}

gen2_ac *gen2_ac_load_index(const char *import_dir, int i) {
    if (!g_roster.count) gen2_roster_load(import_dir);
    if (i < 0 || i >= g_roster.count) return NULL;
    if (g_loaded[i] || g_tried[i]) return g_loaded[i];
    g_tried[i] = 1;
    g_loaded[i] = load_dir(import_dir, g_roster.dir[i]);
    return g_loaded[i];
}

static gen2_ac *load_abs(const char *base);

/* [Gen2] B1: the player's copies (gen2_ac.h), kept apart from g_loaded. A
 * re-import that puts another AC at place i loads that one afresh. */
static gen2_ac *g_pilot[ACR_GEN2_ROSTER_MAX];
static char g_pilot_dir[ACR_GEN2_ROSTER_MAX][sizeof g_roster.dir[0]];

gen2_ac *gen2_ac_load_pilot(const char *import_dir, int i) {
    if (!g_roster.count) gen2_roster_load(import_dir);
    if (i < 0 || i >= g_roster.count) return NULL;
    if (!SDL_strcmp(g_pilot_dir[i], g_roster.dir[i])) return g_pilot[i];   /* (NULL: tried, none) */
    if (g_pilot[i]) gen2_ac_free(g_pilot[i]);
    g_pilot[i] = load_dir(import_dir, g_roster.dir[i]);
    SDL_strlcpy(g_pilot_dir[i], g_roster.dir[i], sizeof g_pilot_dir[i]);
    return g_pilot[i];
}

static gen2_ac *load_dir(const char *import_dir, const char *folder) {
    char base[1200];
    SDL_snprintf(base, sizeof base, "%s/gen2/ac2/%s", import_dir, folder);
    return load_abs(base);
}

/* [Gen2] B2: an AC in any folder (the Gen 2 garage's, gen2_garage_active_dir).
 * Kept while its build.toml is the same; a rebuilt AC is loaded again (the
 * old one's textures stay, as the renderer can't free them, and are taken
 * again by an AC with the same parts: png_texture). */
gen2_ac *gen2_ac_load_dir(const char *folder) {
    /* [Gen2] B4: one kept per folder (four at most): in a split screen versus
     * each player's Gen 2 garage AC is its own folder, and both are drawn */
    enum { KEEP = 4 };
    static char cached_dir[KEEP][1200];
    static gen2_ac *cached[KEEP];
    static unsigned used[KEEP], clock_;
    if (!folder) return NULL;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/build.toml", folder);
    char *bt = SDL_LoadFile(path, NULL);
    int k = -1;
    for (int i = 0; i < KEEP; ++i) if (cached_dir[i][0] && !SDL_strcmp(cached_dir[i], folder)) k = i;
    if (!(k >= 0 && cached[k] && bt && cached[k]->build_toml && !SDL_strcmp(bt, cached[k]->build_toml))) {
        if (k < 0) {   /* a free place, else the one used longest ago */
            k = 0;
            for (int i = 0; i < KEEP; ++i) {
                if (!cached_dir[i][0]) { k = i; break; }
                if (used[i] < used[k]) k = i;
            }
        }
        if (cached[k]) gen2_ac_free(cached[k]);
        cached[k] = load_abs(folder);
        SDL_strlcpy(cached_dir[k], folder, sizeof cached_dir[k]);
    }
    SDL_free(bt);
    used[k] = ++clock_;
    if (cached[k]) {   /* [Gen2] the garage's emblem pick (emblem.txt: an emblem.h id), read every time: it may change alone */
        SDL_snprintf(path, sizeof path, "%s/emblem.txt", folder);
        char *id = SDL_LoadFile(path, NULL);
        char clean[EMBLEM_ID_MAX] = "";
        if (id) {
            SDL_strlcpy(clean, id, sizeof clean);
            for (char *c = clean; *c; ++c) if (*c == '\r' || *c == '\n') { *c = 0; break; }
            SDL_free(id);
        }
        gen2_ac_set_emblem(cached[k], clean);
    }
    return cached[k];
}

void gen2_ac_set_emblem(gen2_ac *g, const char *id) {
    if (!g || !id || !SDL_strcmp(g->emblem_id, id)) return;
    SDL_strlcpy(g->emblem_id, id, sizeof g->emblem_id);
    g->emblem_tex = emblem_texture(id);
}

static gen2_ac *load_abs(const char *base) {
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/ac.glb", base);
    cgltf_options opt;
    SDL_memset(&opt, 0, sizeof opt);
    cgltf_data *d = NULL;
    if (cgltf_parse_file(&opt, path, &d) != cgltf_result_success || cgltf_load_buffers(&opt, d, path) != cgltf_result_success) {
        SDL_Log("gen 2: no AC at %s (re-run acr-import on an Armored Core 2 disc)", path);
        if (d) cgltf_free(d);
        return NULL;
    }
    gen2_ac *g = SDL_calloc(1, sizeof *g);
    g->data = d;
    SDL_snprintf(path, sizeof path, "%s/gait.toml", base);
    g->gait_toml = SDL_LoadFile(path, NULL);
    SDL_snprintf(path, sizeof path, "%s/build.toml", base);
    g->build_toml = SDL_LoadFile(path, NULL);
    SDL_snprintf(path, sizeof path, "%s/ai.toml", base);
    g->ai_toml = SDL_LoadFile(path, NULL);   /* [Gen2] step 3: only the arena's Ravens have one */
    SDL_snprintf(path, sizeof path, "%s/ac2-ai.bin", base);
    g->ai_bin = SDL_LoadFile(path, &g->ai_bin_len);   /* [Gen2] feel pass: AC2's own AI (an import from 2026-12-15 on) */
    {   /* [Gen2] an arena Raven's own emblem (acr-import's 128 x 128 emblem.png) */
        size_t n = 0;
        SDL_snprintf(path, sizeof path, "%s/emblem.png", base);
        uint8_t *png = SDL_LoadFile(path, &n);
        if (png) { g->emblem_tex = png_texture(png, n); SDL_free(png); }
    }
    g->nnodes = (int)d->nodes_count;
    g->rest = SDL_calloc((size_t)g->nnodes, 7 * sizeof(float));
    g->world = SDL_calloc((size_t)g->nnodes, 16 * sizeof(float));
    g->drawn = SDL_calloc((size_t)g->nnodes, 7 * sizeof(float));
    for (int i = 0; i < g->nnodes; ++i) {
        cgltf_node *n = &d->nodes[i];
        SDL_memcpy(g->rest + 7 * i, n->translation, 12);
        if (n->has_rotation) SDL_memcpy(g->rest + 7 * i + 3, n->rotation, 16);
        else { g->rest[7 * i + 6] = 1; }
        n->has_translation = n->has_rotation = 1;
        SDL_memcpy(n->rotation, g->rest + 7 * i + 3, 16);
    }
    /* textures: embedded PNGs */
    g->ntex = (int)(d->images_count < GEN2_MAX_TEX ? d->images_count : GEN2_MAX_TEX);
    for (int i = 0; i < g->ntex; ++i) {
        cgltf_buffer_view *bv = d->images[i].buffer_view;
        if (bv) g->tex[i] = png_texture((const uint8_t *)bv->buffer->data + bv->offset, bv->size);
    }
    /* how many floats we need for all vertex and key data */
    size_t floats = 0;
    int nprim = 0;
    for (cgltf_size i = 0; i < d->nodes_count; ++i)
        if (d->nodes[i].mesh)
            for (cgltf_size p = 0; p < d->nodes[i].mesh->primitives_count; ++p) {
                const cgltf_primitive *pr = &d->nodes[i].mesh->primitives[p];
                for (cgltf_size a = 0; a < pr->attributes_count; ++a) floats += pr->attributes[a].data->count * 3;
                ++nprim;
            }
    int ntrack = 0;
    for (cgltf_size i = 0; i < d->animations_count; ++i) {
        for (cgltf_size c = 0; c < d->animations[i].channels_count; ++c) {
            const cgltf_animation_sampler *s = d->animations[i].channels[c].sampler;
            floats += s->input->count * 5;
            ++ntrack;
        }
    }
    g->keybuf = SDL_malloc(floats * sizeof(float) + 16);
    g->prim = SDL_calloc((size_t)(nprim ? nprim : 1), sizeof *g->prim);
    g->track = SDL_calloc((size_t)(ntrack ? ntrack : 1), sizeof *g->track);
    g->clip = SDL_calloc(d->animations_count ? d->animations_count : 1, sizeof *g->clip);
    float *at = g->keybuf;
    int verts = 0;
    for (cgltf_size i = 0; i < d->nodes_count; ++i) {
        const cgltf_mesh *m = d->nodes[i].mesh;
        if (!m) continue;
        for (cgltf_size p = 0; p < m->primitives_count; ++p) {
            const cgltf_primitive *pr = &m->primitives[p];
            gen2_prim *P = &g->prim[g->nprim];
            P->node = (int)i;
            P->tex = -1;
            {
                const char *nm = d->nodes[i].name ? d->nodes[i].name : "";
                P->kind = !SDL_strncmp(nm, "booster_", 8) ? GEN2_PK_BOOSTER : !SDL_strncmp(nm, "core_", 5) ? GEN2_PK_CORE
                        : !SDL_strncmp(nm, "arms_", 5) ? GEN2_PK_ARMS : GEN2_PK_OTHER;
            }
            P->r = P->g = P->b = 160;
            if (pr->material) {
                const float *c = pr->material->pbr_metallic_roughness.base_color_factor;
                P->r = (uint8_t)(c[0] * 255); P->g = (uint8_t)(c[1] * 255); P->b = (uint8_t)(c[2] * 255);
                const cgltf_texture *t = pr->material->pbr_metallic_roughness.base_color_texture.texture;
                if (t && t->image) {
                    const int im = (int)(t->image - d->images);
                    if (im < g->ntex && g->tex[im]) P->tex = im;
                }
                /* A textured face shows its texel as it is (128, as Gen 1's
                 * parts in demo_model.c): the file's grey factor (0.6, a
                 * viewer's tint, not the disc's) lit them 1.2x too bright. */
                if (P->tex >= 0) P->r = P->g = P->b = 128;
                if (pr->material->name && !SDL_strcmp(pr->material->name, "emblem")) {   /* [Gen2] */
                    P->emblem = 1;
                    P->r = P->g = P->b = 128;
                }
            }
            for (cgltf_size a = 0; a < pr->attributes_count; ++a) {
                cgltf_attribute *A = &pr->attributes[a];
                if (A->type == cgltf_attribute_type_position) { P->pos = read_floats(A->data, 3, &at); P->verts = (int)A->data->count; }
                else if (A->type == cgltf_attribute_type_normal) P->nrm = read_floats(A->data, 3, &at);
                else if (A->type == cgltf_attribute_type_texcoord && A->index == 0) P->uv = read_floats(A->data, 2, &at);
            }
            /* acr-import writes plain triangle lists (no indices) */
            if (!P->pos || pr->indices || verts + P->verts > GEN2_MAX_VERTS) continue;
            verts += P->verts;
            ++g->nprim;
        }
    }
    for (cgltf_size i = 0; i < d->animations_count; ++i) {
        const cgltf_animation *an = &d->animations[i];
        gen2_clip *C = &g->clip[g->nclip++];
        SDL_strlcpy(C->name, an->name ? an->name : "", sizeof C->name);
        /* [Gen2] AC2 loops the overboost motions too (0x13d650 plays them with loop 1) */
        C->loop = SDL_strstr(C->name, "loop") != NULL || SDL_strstr(C->name, "_overboost_") != NULL;
        C->first = g->ntrack;
        for (cgltf_size c = 0; c < an->channels_count; ++c) {
            const cgltf_animation_channel *ch = &an->channels[c];
            const int path = ch->target_path == cgltf_animation_path_type_translation ? 1
                           : ch->target_path == cgltf_animation_path_type_rotation ? 2 : 0;
            if (!path || !ch->target_node) continue;
            gen2_track *T = &g->track[g->ntrack++];
            T->node = (int)(ch->target_node - d->nodes);
            T->path = path;
            T->keys = (int)ch->sampler->input->count;
            T->t = read_floats(ch->sampler->input, 1, &at);
            T->v = read_floats(ch->sampler->output, path == 1 ? 3 : 4, &at);
            if (T->keys && T->t[T->keys - 1] > C->length) C->length = T->t[T->keys - 1];
        }
        C->count = g->ntrack - C->first;
    }
    g->idle = find_clip(g, "00_");   /* AC2 stands in motion 0; 47 is the idle loop after 30 s */
    if (g->idle < 0) g->idle = find_clip(g, "47_");
    g->walk = find_clip(g, "02_");
    g->jump = find_clip(g, "37_");
    g->cur = g->idle;
    /* [Gen2] 2026-12-17: the region nodes (gen2_ac.node_core / node_legs) and
     * the legs group, which picks AC2's per-region blend lengths. */
    g->node_core = g->node_legs = -1;
    for (int i = 0; i < g->nnodes; ++i) {
        const char *nm = d->nodes[i].name;
        const size_t n = nm ? SDL_strlen(nm) : 0;
        if (n < 6 || SDL_strcmp(nm + n - 6, "_mesh0")) continue;
        if (!SDL_strncmp(nm, "core_", 5) && g->node_core < 0) g->node_core = i;
        else if (!SDL_strncmp(nm, "legs_", 5) && g->node_legs < 0) g->node_legs = i;
    }
    {
        float set = 0;
        g->legs_group = g->gait_toml && gait_list(g->gait_toml, "motion_set", &set, 1) == 1 && set >= 421 && set <= 492
                      ? ((int)set - 421) % 8 : -1;
    }
    /* Back cannons' barrels: the meshes hung on back_<B id>_mesh0 (mesh 1
     * and up; some models split the barrel, as 0693's muzzle block and
     * tube, or 0694's three tubes). Single-mesh cannons don't fold. Start
     * folded. */
    for (int side = 0; side < 2; ++side) {
        float b = 0;
        g->fold_node[side] = -1;
        g->fold[side] = 1;
        g->fold_rad[side] = -GEN2_FOLD_RAD;
        g->fold_rate[side] = 4.0f;   /* the stand-in: a quarter second */
        g->fold_stow[side] = 1;
        g->fold_out[side] = 0;
        if (!g->build_toml || gait_list(g->build_toml, side ? "fold_back_r" : "fold_back_l", &b, 1) != 1 || b <= 0) continue;
        {   /* [Gen2] the disc's fold (acr-import's back_fold_read) */
            float v = 0;
            if (gait_list(g->build_toml, side ? "fold_angle_r" : "fold_angle_l", &v, 1) == 1 && v != 0.0f) {
                g->fold_rad[side] = v;
                if (gait_list(g->build_toml, side ? "fold_frames_r" : "fold_frames_l", &v, 1) == 1 && v > 0.0f)
                    g->fold_rate[side] = 60.0f / v;
                if (gait_list(g->build_toml, side ? "fold_stow_r" : "fold_stow_l", &v, 1) == 1) g->fold_stow[side] = v != 0.0f;
            }
        }
        char want[32];
        SDL_snprintf(want, sizeof want, "back_%04d_mesh0", (int)b);
        for (cgltf_size i = 0; i < d->nodes_count; ++i)
            if (d->nodes[i].name && !SDL_strcmp(d->nodes[i].name, want) && d->nodes[i].children_count)
                g->fold_node[side] = (int)i;
    }
    g->shield_clip = find_clip(g, "61_");
    SDL_Log("gen 2: AC %s loaded from ac.glb: %d primitives, %d textures, %d clips", base, g->nprim, g->ntex,
            g->nclip);
    return g;
}

void gen2_ac_free(gen2_ac *g) {
    if (!g) return;
    cgltf_free(g->data);
    SDL_free(g->prim); SDL_free(g->track); SDL_free(g->clip);
    SDL_free(g->rest); SDL_free(g->world); SDL_free(g->drawn); SDL_free(g->keybuf);
    SDL_free(g->gait_toml);
    SDL_free(g->build_toml);
    SDL_free(g->ai_toml);
    SDL_free(g->ai_bin);
    SDL_free(g);
}

int gen2_ac_force_clip(gen2_ac *g, const char *prefix) {
    if (!g) return 0;
    if (!prefix) { g->forced = 0; return 1; }
    const int c = find_clip(g, prefix);
    if (c < 0) return 0;
    g->forced = 1; g->cur = c; g->time = 0;
    return 1;
}

void gen2_ac_cycle_clip(gen2_ac *g) {
    if (!g || !g->nclip) return;
    if (!g->forced) { g->forced = 1; g->cur = 0; }
    else if (g->cur + 1 < g->nclip) ++g->cur;
    else { g->forced = 0; g->cur = g->idle; }
    g->time = 0;
}

const char *gen2_ac_clip_name(const gen2_ac *g) {
    return g && g->cur >= 0 && g->cur < g->nclip ? g->clip[g->cur].name : "";
}

int gen2_ac_forced(const gen2_ac *g) { return g && g->forced; }

static void sample(const gen2_track *T, float t, float *out) {
    const int w = T->path == 1 ? 3 : 4;
    int k = 0;
    while (k + 1 < T->keys && T->t[k + 1] <= t) ++k;
    if (k + 1 >= T->keys || t <= T->t[0]) { SDL_memcpy(out, T->v + w * (t <= T->t[0] ? 0 : k), w * sizeof(float)); return; }
    const float span = T->t[k + 1] - T->t[k], f = span > 0 ? (t - T->t[k]) / span : 0;
    const float *a = T->v + w * k, *b = a + w;
    float sgn = 1;
    if (w == 4 && a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0) sgn = -1;
    float len = 0;
    for (int i = 0; i < w; ++i) { out[i] = a[i] + (sgn * b[i] - a[i]) * f; len += out[i] * out[i]; }
    if (w == 4 && len > 0) { len = 1.0f / sqrtf(len); for (int i = 0; i < 4; ++i) out[i] *= len; }
}

static void set_clip(gen2_ac *g, int c, int blend);
static void set_clip_at(gen2_ac *g, int c, int blend, float time);

/* Which clip from how the AC moved since last frame (units: AC heights). */
static void pick_clip(gen2_ac *g, float x, float y, float z, float scale, float dt) {
    if (g->forced || g->driven) return;
    const float height = 9.5f * GEN2_UNIT * scale;
    int want = g->idle;
    if (g->have_last && dt > 0) {
        const float vx = (x - g->lx) / dt, vy = (y - g->ly) / dt, vz = (z - g->lz) / dt;
        const float hs = sqrtf(vx * vx + vz * vz) / height;
        g->air_s = fabsf(vy) / height > 0.15f ? g->air_s + dt : 0;
        if (g->air_s > 0.1f && g->jump >= 0) want = g->jump;
        else if (hs > 0.3f && g->walk >= 0) want = g->walk;
    }
    g->lx = x; g->ly = y; g->lz = z; g->have_last = 1;
    if (want >= 0) set_clip(g, want, 20);
}

/* A new motion for the drawn model, eased in over `blend` AC2 frames,
 * from `time` seconds into it (0x127c10; a motion already playing keeps
 * its place and its blend count, and only takes the new blend length). */
static void set_clip_at(gen2_ac *g, int c, int blend, float time) {
    if (c == g->cur) { g->blend_n = blend; return; }
    g->cur = c;
    g->time = time;
    g->blend_k = 0;
    g->blend_n = blend;
    g->blend_acc = 0;
}

static void set_clip(gen2_ac *g, int c, int blend) { set_clip_at(g, c, blend, 0.0f); }

/* AC2's blend (see gen2_ac.blend_*): `frames` AC2 frames go by; each moves
 * the drawn pose k / n of the way to the motion's, n the node's own
 * (node_blend). 0 frames: as drawn. */
static int node_blend(const gen2_ac *g, int node, int path) {
    int n = 0;
    if (path == 1) { if (node == g->node_core || node == g->node_legs) n = g->reg_centre; }
    else if (node == g->node_core) n = g->reg_core;
    else if (node == g->node_legs) n = g->reg_legs;
    return n > 0 ? n : g->blend_n;
}

static void blend_in(gen2_ac *g, int frames) {
    cgltf_data *d = g->data;
    if (!g->drawn) return;
    const int snap = !g->have_drawn;
    for (int i = 0; i < g->nnodes; ++i) {
        float *t = d->nodes[i].translation, *q = d->nodes[i].rotation, *o = g->drawn + 7 * i;
        const int nt = node_blend(g, i, 1), nr = node_blend(g, i, 2);
        if (snap || g->blend_k >= nt) SDL_memcpy(o, t, 12);
        else
            for (int f = 0, k = g->blend_k; f < frames && k < nt; ++f) {
                const float w = (float)++k / (float)nt;
                for (int r = 0; r < 3; ++r) o[r] += (t[r] - o[r]) * w;
            }
        if (snap || g->blend_k >= nr) SDL_memcpy(o + 3, q, 16);
        else
            for (int f = 0, k = g->blend_k; f < frames && k < nr; ++f) {
                const float w = (float)++k / (float)nr;
                const float sg = o[3] * q[0] + o[4] * q[1] + o[5] * q[2] + o[6] * q[3] < 0 ? -1.0f : 1.0f;
                float len = 0;
                for (int r = 0; r < 4; ++r) { o[3 + r] += (sg * q[r] - o[3 + r]) * w; len += o[3 + r] * o[3 + r]; }
                if (len > 0) { len = 1.0f / sqrtf(len); for (int r = 0; r < 4; ++r) o[3 + r] *= len; }
            }
        SDL_memcpy(t, o, 12);
        SDL_memcpy(q, o + 3, 16);
    }
    if (g->blend_k < (1 << 20)) g->blend_k += frames;
    g->have_drawn = 1;
}

static void pose(gen2_ac *g, int frames) {
    cgltf_data *d = g->data;
    for (int i = 0; i < g->nnodes; ++i) {
        SDL_memcpy(d->nodes[i].translation, g->rest + 7 * i, 12);
        SDL_memcpy(d->nodes[i].rotation, g->rest + 7 * i + 3, 16);
    }
    if (g->cur >= 0 && g->cur < g->nclip) {
        const gen2_clip *C = &g->clip[g->cur];
        for (int i = 0; i < C->count; ++i) {
            const gen2_track *T = &g->track[C->first + i];
            sample(T, g->time, T->path == 1 ? d->nodes[T->node].translation : d->nodes[T->node].rotation);
        }
    }
    if (frames >= 0) blend_in(g, frames);
    /* The shield arm's guard pose over the body's motion (see shield_clip). */
    if (g->shield_clip >= 0 && g->shield_w > 0.0f) {
        const gen2_clip *C = &g->clip[g->shield_clip];
        for (int i = 0; i < C->count; ++i) {
            const gen2_track *T = &g->track[C->first + i];
            const char *nm = d->nodes[T->node].name;
            const char *ms = nm && !SDL_strncmp(nm, "arms_", 5) ? SDL_strstr(nm, "_mesh") : NULL;
            if (T->path != 2 || !ms || ms[5] < '0' || ms[5] > '3' || ms[6]) continue;   /* arms mesh 0-3: the left arm */
            float q[4], *o = d->nodes[T->node].rotation;
            sample(T, SDL_min(g->shield_t, C->length), q);
            const float sg = o[0] * q[0] + o[1] * q[1] + o[2] * q[2] + o[3] * q[3] < 0 ? -1.0f : 1.0f;
            float len = 0;
            for (int r = 0; r < 4; ++r) { o[r] += (sg * q[r] - o[r]) * g->shield_w; len += o[r] * o[r]; }
            if (len > 0) { len = 1.0f / sqrtf(len); for (int r = 0; r < 4; ++r) o[r] *= len; }
        }
    }
    /* Folded back cannons: the barrel meshes turned up together about
     * mesh 1's mount (pitch, model +z forward to +y up), as AC2 stows a
     * cannon that isn't picked. */
    for (int side = 0; side < 2; ++side) {
        if (g->fold_node[side] < 0 || g->fold[side] <= 0) continue;
        const cgltf_node *base = &d->nodes[g->fold_node[side]];
        const float h = 0.5f * g->fold_rad[side] * g->fold[side], sn = sinf(h), cs = cosf(h);
        const float *pv = NULL;   /* the pivot: the first barrel mesh's mount */
        for (cgltf_size c = 0; c < base->children_count; ++c) {
            cgltf_node *n = base->children[c];
            if (!n->mesh || (n->name && SDL_strstr(n->name, "_marker"))) continue;
            if (!pv) pv = g->rest + 7 * (int)(n - d->nodes);
            float *t = n->translation, *q = n->rotation;
            const float dy = t[1] - pv[1], dz = t[2] - pv[2];   /* t = pivot + rx * (t - pivot) */
            const float ca = cs * cs - sn * sn, sa = 2 * sn * cs;   /* the full angle */
            t[1] = pv[1] + dy * ca - dz * sa;
            t[2] = pv[2] + dy * sa + dz * ca;
            const float x = q[0], y = q[1], z = q[2], w = q[3];   /* q = rx * q */
            q[0] = cs * x + sn * w;
            q[1] = cs * y - sn * z;
            q[2] = cs * z + sn * y;
            q[3] = cs * w - sn * x;
        }
    }
    for (int i = 0; i < g->nnodes; ++i) cgltf_node_transform_world(&d->nodes[i], g->world + 16 * i);
}

int gen2_ac_bounds(gen2_ac *g, float mn[3], float mx[3]) {
    if (!g) return 0;
    pose(g, -1);
    int any = 0;
    for (int p = 0; p < g->nprim; ++p) {
        const gen2_prim *P = &g->prim[p];
        const float *M = g->world + 16 * P->node;
        for (int v = 0; v < P->verts; ++v) {
            const float *lp = P->pos + 3 * v;
            float w[3];
            for (int r = 0; r < 3; ++r) w[r] = (M[r] * lp[0] + M[4 + r] * lp[1] + M[8 + r] * lp[2] + M[12 + r]) * GEN2_UNIT;
            w[0] = -w[0];
            for (int r = 0; r < 3; ++r) {
                if (!any || w[r] < mn[r]) mn[r] = w[r];
                if (!any || w[r] > mx[r]) mx[r] = w[r];
            }
            any = 1;
        }
    }
    return any;
}

void gen2_ac_draw(gen2_ac *g, float x, float y, float z, float yaw, float scale, int flash,
                  const acr_lighting *light) {
    if (!g) return;
    const Uint64 now = SDL_GetTicksNS();
    float dt = g->last_ns ? (float)(now - g->last_ns) * 1e-9f : 0;
    if (dt > 0.1f) dt = 0.1f;
    g->last_ns = now;
    pick_clip(g, x, y, z, scale, dt);
    if (g->cur >= 0) {
        const gen2_clip *C = &g->clip[g->cur];
        g->time += dt;
        if (C->length > 0) {
            if (C->loop) g->time = fmodf(g->time, C->length);
            else if (g->time > C->length) g->time = C->length;
        }
    }
    for (int side = 0; side < 2; ++side) {   /* AC2's deploy / stow clip time (40 frames), or the stand-in's */
        if (g->fold[side] <= 0.0f) g->fold_out[side] = 1;
        const int out = ((g->back_ready >> side) & 1) || (!g->fold_stow[side] && g->fold_out[side]);
        const float to = out ? 0.0f : 1.0f, step = dt * g->fold_rate[side];
        g->fold[side] = g->fold[side] < to ? SDL_min(to, g->fold[side] + step) : SDL_max(to, g->fold[side] - step);
    }
    {   /* the shield's channel: in or out over 60 AC2 frames */
        const float step = dt * 60.0f / 60.0f;
        g->shield_w = g->shield_up ? SDL_min(1.0f, g->shield_w + step) : SDL_max(0.0f, g->shield_w - step);
        g->shield_t = g->shield_up ? g->shield_t + dt : 0.0f;
    }
    g->blend_acc += dt * 60.0f;
    const int frames_ = (int)g->blend_acc;
    g->blend_acc -= (float)frames_;
    pose(g, frames_);
    const float s = sinf(yaw), c = cosf(yaw), k = GEN2_UNIT * scale;
    /* the rig's boxes, in the AC's own frame (x right, y up, z forward) */
    float bmn[3][3], bmx[3][3];
    int bany[3] = { 0, 0, 0 };
    /* [Gen2] the emblem square goes last: see-through, laid on the shoulder */
    for (int pp = 0; pp < 2 * g->nprim; ++pp) {
        const int pass = pp >= g->nprim;
        const gen2_prim *P = &g->prim[pp - pass * g->nprim];
        if (P->emblem != pass || (P->emblem && !g->emblem_tex)) continue;
        const float *M = g->world + 16 * P->node;
        const int box = P->kind == GEN2_PK_BOOSTER ? 0 : P->kind == GEN2_PK_CORE ? 1 : P->kind == GEN2_PK_ARMS ? 2 : -1;
        for (int v = 0; v < P->verts; ++v) {
            const float *lp = P->pos + 3 * v;
            float wp[3], wn[3] = { 0, 1, 0 };
            for (int r = 0; r < 3; ++r) wp[r] = M[r] * lp[0] + M[4 + r] * lp[1] + M[8 + r] * lp[2] + M[12 + r];
            if (P->nrm) {
                const float *ln = P->nrm + 3 * v;
                for (int r = 0; r < 3; ++r) wn[r] = M[r] * ln[0] + M[4 + r] * ln[1] + M[8 + r] * ln[2];
            }
            /* model space has the right hand at -x, the world at +x (as demo_model_draw_pose) */
            const float lx = -wp[0] * k, ly = wp[1] * k, lz = wp[2] * k;
            if (box >= 0 && (box != 2 || lx < 0.0f)) {   /* arms: the left (blade) side only */
                const float l3[3] = { lx, ly, lz };
                for (int q = 0; q < 3; ++q) {
                    if (!bany[box] || l3[q] < bmn[box][q]) bmn[box][q] = l3[q];
                    if (!bany[box] || l3[q] > bmx[box][q]) bmx[box][q] = l3[q];
                }
                bany[box] = 1;
            }
            const float nx = -wn[0], ny = wn[1], nz = wn[2];
            uint8_t col[3];
            acr_light_color(light, (int32_t)((nx * c + nz * s) * 4096.0f), (int32_t)(ny * 4096.0f),
                            (int32_t)((-nx * s + nz * c) * 4096.0f), P->r, P->g, P->b, col);
            if (flash) for (int q = 0; q < 3; ++q) col[q] = (uint8_t)(col[q] + (255 - col[q]) / 2);
            acr_vtx *o = &g_out[v];
            o->x = x + lx * c + lz * s;
            o->y = y + ly;
            o->z = z - lx * s + lz * c;
            o->r = col[0]; o->g = col[1]; o->b = col[2]; o->a = 255;
            o->u = P->uv ? P->uv[2 * v] : 0; o->v = P->uv ? P->uv[2 * v + 1] : 0;
        }
        /* PS2 modulate: vertex colour 128 = the texel as is, so x2 as the PS1 path */
        if (P->emblem) {
            acr_render_mesh(g_out, P->verts, g->emblem_tex, ACR_MESH_PS1_TEXEL | ACR_MESH_SEMI | ACR_MESH_OVERLAY);
            continue;
        }
        const uint32_t tex = P->tex >= 0 ? g->tex[P->tex] : 0;
        acr_render_mesh(g_out, P->verts, tex, tex ? ACR_MESH_PS1_TEXEL : 0);
    }
#define G2_TO_WORLD(o, l) do { (o)[0] = x + (l)[0] * c + (l)[2] * s; (o)[1] = y + (l)[1]; \
                               (o)[2] = z - (l)[0] * s + (l)[2] * c; } while (0)
    g->rig_ok = 1;
    g->rig_nozzles = 0;
    if (bany[0] || bany[1]) {   /* the booster's back (two flames if it is wide), else the core's */
        const float *mn = bany[0] ? bmn[0] : bmn[1], *mx = bany[0] ? bmx[0] : bmx[1];
        const float hy = bany[0] ? 0.5f : 0.6f, cx = (mn[0] + mx[0]) * 0.5f, w = mx[0] - mn[0];
        const float l0[3] = { cx, mn[1] + (mx[1] - mn[1]) * hy, mn[2] + 2.0f };
        if (bany[0] && w > 60.0f) {
            for (int q = 0; q < 2; ++q) {
                const float lq[3] = { cx + (q ? 0.25f : -0.25f) * w, l0[1], l0[2] };
                G2_TO_WORLD(g->rig_nozzle[q], lq);
            }
            g->rig_nozzles = 2;
        } else {
            G2_TO_WORLD(g->rig_nozzle[0], l0);
            g->rig_nozzles = 1;
        }
    }
    g->rig_blade = bany[2];
    if (bany[2]) {   /* the left arm: shoulder at its top inside, hand low and forward */
        const float r0[3] = { bmx[2][0], bmx[2][1] - (bmx[2][1] - bmn[2][1]) * 0.15f, (bmn[2][2] + bmx[2][2]) * 0.5f };
        const float t0[3] = { (bmn[2][0] + bmx[2][0]) * 0.5f, bmn[2][1] + (bmx[2][1] - bmn[2][1]) * 0.2f, bmx[2][2] };
        G2_TO_WORLD(g->rig_root, r0);
        G2_TO_WORLD(g->rig_tip, t0);
    }
#undef G2_TO_WORLD
}

int gen2_ac_rig(const gen2_ac *g, float nozzle[2][3], int *nozzles, float root[3], float tip[3]) {
    if (!g || !g->rig_ok) return 0;
    *nozzles = g->rig_nozzles;
    SDL_memcpy(nozzle, g->rig_nozzle, sizeof g->rig_nozzle);
    SDL_memcpy(root, g->rig_root, sizeof g->rig_root);
    SDL_memcpy(tip, g->rig_tip, sizeof g->rig_tip);
    return g->rig_blade ? 2 : 1;
}

static int clip_of_motion(const gen2_ac *g, int m) {
    char p[8];
    SDL_snprintf(p, sizeof p, "%02d_", m);
    return find_clip(g, p);
}

/* [Gen2] 2026-12-17: AC2's blend lengths by legs group, in frames
 * (SLUS_200.14 0x3c8c48, 64 bytes a row; 0x145f10 points unit +0x7c0 at row
 * motion set number & 7, which is the legs group + 1). The names are the
 * debug menu's (0x42a088). Row 0 is hover legs, 1-3 humanoid, 4-5 reverse
 * joint, 6 four legs, 7 caterpillar. */
enum { BL_WALK_CORE, BL_WALK_CENTRE, BL_WALK_WAIST, BL_DASH_START, BL_DASH_BRAKE, BL_JUMP, BL_LAND,
       BL_LAND_CORE, BL_LAND_CENTRE, BL_LAND_WAIST, BL_DMGLAND, BL_GNDDAMAGE, BL_AIRDAMAGE, BL_COUNT };
static const int16_t k_blend[8][BL_COUNT] = {
    {  45,  20, 240,  90, 150, 40, 15,  15, 8,  30, 11, 4, 20 },
    { 100,  20, 150, 300, 150, 40, 15,  15, 8,  30, 11, 4, 20 },
    {  45,  20,  65, 300, 100, 40, 15,  15, 8,  30, 11, 4, 20 },
    {  45,  20,  65, 300,  74, 40, 15,  15, 8,  30, 11, 4, 20 },
    { 100,  20, 150,  90, 150, 40, 15,  15, 8,  30, 11, 4, 20 },
    {  45,  20,  65,  90, 150, 40, 15,  15, 8,  30, 11, 4, 20 },
    {  45, 500, 500,  90, 150, 40, 15, 180, 8, 500, 11, 4, 20 },
    {  45,  20, 500,  90, 150, 40, 15, 180, 8, 500, 11, 4, 20 },
};

static int clip_is(const gen2_ac *g, int c, int first, int last, int step) {
    if (c < 0 || c >= g->nclip) return 0;
    const char *n = g->clip[c].name;
    if (n[0] < '0' || n[0] > '9' || n[1] < '0' || n[1] > '9' || n[2] != '_') return 0;
    const int m = (n[0] - '0') * 10 + (n[1] - '0');
    return m >= first && m <= last && (m - first) % step == 0;
}

/* The drawn model follows the AC's state as AC2's state frame handlers do
 * (two legs: table 0x3c8368, four legs and caterpillar 0x3c8020, hover
 * 0x3c86d8; the motion numbers and blends are their play calls, the walk
 * and landing regions their writes to the nodes' blend lengths). */
void gen2_ac_follow(gen2_ac *g, const acr_gen2_ac *ac) {
    static const int8_t boost[8] = { 17, 19, 20, 21, 22, 18, 23, 24 };   /* 0x3c7d30 */
    if (!g) return;
    g->driven = ac != NULL;
    if (!ac || g->forced) return;
    const int lg = g->legs_group >= 0 ? g->legs_group : 0;
    const int16_t *b = k_blend[(lg + 1) & 7];
    const int glide = lg >= 5, tracks = lg == 5 || lg == 6;   /* four legs, caterpillar (5, 6), hover (7) */
    const int d = ac->move_dir < 8 ? ac->move_dir : 0;
    int m = 0, blend = 20, keep = 0, walk_regions = 0;
    float at = 0.0f;
    g->reg_core = g->reg_legs = g->reg_centre = 0;
    switch (ac->state) {
    case ACR_GEN2_ST_STAND:
        if (ac->state_frame > GEN2_IDLE_FRAMES) { m = 47; blend = 30; }   /* untouched: the idle loop (state 2, 0x13bfb0) */
        else { m = 0; blend = 120; walk_regions = glide; }                 /* 0x13b8f8; 0x1439a8 / 0x144cd0 */
        break;
    case ACR_GEN2_ST_WALK_START:
        if (glide) { m = 2 + 2 * d; blend = 180; walk_regions = 1; break; }   /* 0x143a70 / 0x144de8: the loop at once */
        m = 1 + 2 * d;                       /* 0x1445c0: 8 frames on its first frame; a new direction */
        if (clip_is(g, g->cur, 1, 15, 2)) {  /* carries on from the frame reached, over 15 */
            blend = 15; keep = 2; at = (float)ac->state_frame / 60.0f;
        } else blend = 8;
        walk_regions = 1;
        break;
    case ACR_GEN2_ST_WALK:
        if (glide) { m = 2 + 2 * d; blend = 180; walk_regions = 1; break; }
        m = 2 + 2 * d; blend = 20; keep = 1; walk_regions = 1;   /* 0x1447e8: the new loop keeps the old one's phase */
        break;
    case ACR_GEN2_ST_TURN:                   /* 0x13b9f0: 33 while turn left is held, else 34 */
        m = ac->held_turn < 0 ? 33 : ac->held_turn > 0 ? 34 : ac->yaw_speed < 0 ? 33 : 34;
        blend = 120;
        break;
    case ACR_GEN2_ST_DASH:
        if (tracks) { m = 2 + 2 * d; blend = 180; walk_regions = 1; break; }
        m = boost[d]; blend = b[BL_DASH_START];   /* 0x13ba80 */
        break;
    case ACR_GEN2_ST_BRAKE: m = 25 + d; blend = b[BL_DASH_BRAKE]; break;   /* 0x13bce0 */
    case ACR_GEN2_ST_CROUCH: m = 35; blend = 20; break;                      /* 0x13bed8 */
    case ACR_GEN2_ST_AIR:                    /* 0x13c0d0 */
        if (ac->held_dir < 8) m = 39 + ac->held_dir;          /* 0x3c7e90 */
        else if (ac->held_turn) m = ac->held_turn < 0 ? 69 : 70;
        else m = ac->held_boost || ac->jump_rise ? 36 : 37;
        blend = m == 36 && ac->jump_rise ? b[BL_JUMP] : 180;
        break;
    case ACR_GEN2_ST_LAND:                   /* 0x13d2e8 */
        m = 38; blend = b[BL_LAND];
        g->reg_core = b[BL_LAND_CORE]; g->reg_centre = b[BL_LAND_CENTRE]; g->reg_legs = b[BL_LAND_WAIST];
        break;
    case ACR_GEN2_ST_HARD_LAND: m = 51; blend = b[BL_DMGLAND]; break;          /* 0x13d3a0 */
    case ACR_GEN2_ST_OVERBOOST:              /* 0x13d650 */
        m = d == ACR_GEN2_DIR_L ? 64 : d == ACR_GEN2_DIR_R ? 65 : 63; blend = 300;
        break;
    case ACR_GEN2_ST_BLADE:                  /* 49 / 66 ground, 50 / 67 air (0x13c708, 0x13cc90) */
    case ACR_GEN2_ST_AIR_BLADE: m = ac->blade_motion ? ac->blade_motion : 49; blend = 60; break;
    case ACR_GEN2_ST_BLADE_END: m = 0; blend = 500; break;                  /* 0x13cc30 */
    default: m = 0; blend = 20; break;
    }
    if (walk_regions) {
        g->reg_core = b[BL_WALK_CORE];
        g->reg_legs = b[BL_WALK_WAIST];
        if (glide) g->reg_centre = b[BL_WALK_CENTRE];   /* two legs leave the centre on the motion's blend */
    }
    const int c = clip_of_motion(g, m);
    if (c < 0) return;
    if (keep == 1 && c != g->cur && clip_is(g, g->cur, 2, 16, 2) && g->clip[g->cur].length > 0)
        at = g->time / g->clip[g->cur].length * g->clip[c].length;
    else if (keep == 1) at = 0.0f;
    set_clip_at(g, c, blend, at);
}

static int clip_frames(const gen2_ac *g, int m) {
    const int c = clip_of_motion(g, m);
    return c < 0 ? 0 : (int)lroundf(g->clip[c].length * 60.0f);
}

/* gait.toml: `key = [a, b, ...]` or `key = n`. Returns how many numbers it read. */
static int gait_list(const char *t, const char *key, float *v, int max) {
    const size_t kl = SDL_strlen(key);
    for (const char *p = t; p && *p; p = SDL_strchr(p, '\n'), p = p ? p + 1 : NULL) {
        if (SDL_strncmp(p, key, kl) || (p[kl] != ' ' && p[kl] != '=')) continue;
        const char *q = SDL_strchr(p, '=');
        if (!q) return 0;
        ++q;
        while (*q == ' ') ++q;
        const int list = *q == '[';
        if (list) ++q;
        int n = 0;
        while (n < max) {
            char *e;
            const float x = SDL_strtod(q, &e);
            if (e == q) break;
            v[n++] = x;
            q = e;
            while (*q == ' ' || *q == ',') ++q;
            if (!list) break;
        }
        return n;
    }
    return 0;
}

/* The imported AC's own walk numbers (gait.toml, written by acr-import from
 * its motion set). Returns 1 when the file had all of them. */
static int gait_from_toml(const char *t, acr_gen2_gait *out) {
    float sf[8], sd[8], lf[8], ld[8], c, l, h;
    if (!t || gait_list(t, "start_frames", sf, 8) != 8 || gait_list(t, "start_dist", sd, 8) != 8 ||
        gait_list(t, "loop_frames", lf, 8) != 8 || gait_list(t, "loop_dist", ld, 8) != 8)
        return 0;
    acr_gen2_gait r = *out;
    for (int d = 0; d < 8; ++d) {
        if (lf[d] < 1) return 0;
        r.walk_speed[d] = ld[d] / lf[d];
        r.walk_start_frames[d] = (uint8_t)SDL_clamp((int)sf[d], 0, 255);
        r.walk_start_dist[d] = sd[d];
    }
    if (gait_list(t, "crouch_frames", &c, 1) == 1 && c > 0) r.crouch_frames = (uint8_t)SDL_min((int)c, 255);
    if (gait_list(t, "land_frames", &l, 1) == 1 && l > 0) r.land_frames = (uint8_t)SDL_min((int)l, 255);
    if (gait_list(t, "hard_land_frames", &h, 1) == 1 && h > 0) r.hard_land_frames = (uint8_t)SDL_min((int)h, 255);
    *out = r;
    return 1;
}

/* The blade's swing lengths (motions 49, 66, 50, 67): the swing's last part
 * waits for them. */
static void blade_frames(const gen2_ac *g, acr_gen2_gait *out) {
    static const int k[4] = { 49, 66, 50, 67 };
    for (int i = 0; i < 4; ++i) {
        const int f = clip_frames(g, k[i]);
        if (f > 0) out->blade_frames[i] = (uint8_t)SDL_min(f, 255);
    }
}

int gen2_ac_gait(const gen2_ac *g, acr_gen2_gait *out) {
    if (!g) return 0;
    if (gait_from_toml(g->gait_toml, out)) { blade_frames(g, out); return 1; }
    /* Older imports: clip lengths only, B 453's distances. */
    acr_gen2_gait t = *out;
    for (int d = 0; d < 8; ++d) {
        const int loop = clip_frames(g, 2 + 2 * d), start = clip_frames(g, 1 + 2 * d);
        if (loop <= 0) return 0;
        t.walk_speed[d] = (d >= 5 ? 15.0f : 30.0f) / (float)loop;
        if (start > 0) { t.walk_start_frames[d] = (uint8_t)start; t.walk_start_dist[d] = d >= 5 ? 1.0f : 1.5f; }
    }
    int f;
    if ((f = clip_frames(g, 35)) > 0) t.crouch_frames = (uint8_t)f;
    if ((f = clip_frames(g, 38)) > 0) t.land_frames = (uint8_t)f;
    if ((f = clip_frames(g, 51)) > 0) t.hard_land_frames = (uint8_t)f;
    blade_frames(g, &t);
    *out = t;
    return 1;
}

void gen2_ac_status(const gen2_ac *g, char *out, int size) {
    if (!g) { SDL_snprintf(out, (size_t)size, "GEN 2 MODEL: NOT LOADED"); return; }
    const gen2_clip *C = g->cur >= 0 && g->cur < g->nclip ? &g->clip[g->cur] : NULL;
    SDL_snprintf(out, (size_t)size, "CLIP %s %.2f/%.2f  CLIPS %d  %s", C ? C->name : "NONE", (double)g->time,
                 C ? (double)C->length : 0.0, g->nclip, g->forced ? "LOCKED" : g->driven ? "BY STATE" : "AUTO");
    for (char *q = out; *q; ++q) if (*q >= 'a' && *q <= 'z') *q = (char)(*q - 32);
}

void gen2_ac_back_ready(gen2_ac *g, int sides) { if (g) g->back_ready = sides; }
void gen2_ac_shield(gen2_ac *g, int up) { if (g) g->shield_up = up != 0; }

const char *gen2_ac_build_text(const gen2_ac *g) { return g ? g->build_toml : NULL; }
const char *gen2_ac_ai_text(const gen2_ac *g) { return g ? g->ai_toml : NULL; }
const uint8_t *gen2_ac_ai_bin(const gen2_ac *g, size_t *n) { if (n) *n = g ? g->ai_bin_len : 0; return g ? g->ai_bin : NULL; }
