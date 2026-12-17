/* [Gen2] The whole Armored Core 2 import, on real disc files: every part
 * model, assembled AC, arena Raven, stage and shop entry comes out and
 * loads the way the game loads it (cgltf for ac.glb, acr_png_decode for
 * every texture), and the Gen 2 garage can build an AC with each shop part
 * from the import's compressed disc copies (gen2/ac2/src). Gen 2 project.
 *
 * Needs AC2's split disc files (tools/gen2/split_bin.py's output, or the
 * project's "AC2 1D/3/F" zips with "AC2 2A/2Ba/2Bb" in D/; never in this
 * public repo): give the folder as the first argument or in
 * ACR_AC2_SPLIT. Without them the test is skipped (exit 77), as in CI.
 *   ACR_AC2_SPLIT=/path/to/split ctest -R gen2_import_disc --output-on-failure
 * docs/research/gen2-import.md. */
#define CGLTF_IMPLEMENTATION
#include "../src/third_party/cgltf/cgltf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

#include "acr_models_ac2.h"
#include "acr_png.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
#define CHECKF(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); ++fails; } } while (0)

static uint8_t *load(const char *path, size_t *n) {
    *n = 0;
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    uint8_t *d = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long len = ftell(f);
        if (len >= 0 && fseek(f, 0, SEEK_SET) == 0 && (d = malloc((size_t)len + 1)) != NULL) {
            if (fread(d, 1, (size_t)len, f) != (size_t)len) { free(d); d = NULL; }
            else { d[len] = 0; *n = (size_t)len; }
        }
    }
    fclose(f);
    return d;
}

static int exists(const char *path) { FILE *f = fopen(path, "rb"); if (f) fclose(f); return f != NULL; }

static int png_ok(const uint8_t *d, size_t n, int *w, int *h) {
    acr_image img;
    memset(&img, 0, sizeof img);
    if (!acr_png_decode(d, n, &img)) return 0;
    if (w) *w = img.w;
    if (h) *h = img.h;
    acr_image_free(&img);
    return 1;
}

static int png_file_ok(const char *path, int *w, int *h) {
    size_t n = 0;
    uint8_t *d = load(path, &n);
    const int ok = d && png_ok(d, n, w, h);
    free(d);
    return ok;
}

/* An ac.glb as gen2_ac.c loads it. Returns its animation count, -1 if it doesn't load. */
static int glb_ok(const char *path, int *images, int *meshes) {
    cgltf_options opt;
    memset(&opt, 0, sizeof opt);
    cgltf_data *d = NULL;
    if (cgltf_parse_file(&opt, path, &d) != cgltf_result_success) return -1;
    int ok = cgltf_load_buffers(&opt, d, path) == cgltf_result_success && cgltf_validate(d) == cgltf_result_success;
    for (cgltf_size i = 0; ok && i < d->images_count; ++i) {
        const cgltf_buffer_view *bv = d->images[i].buffer_view;
        ok = bv && png_ok((const uint8_t *)bv->buffer->data + bv->offset, bv->size, NULL, NULL);
    }
    int prims = 0;
    for (cgltf_size i = 0; i < d->meshes_count; ++i) prims += (int)d->meshes[i].primitives_count;
    for (cgltf_size i = 0; ok && i < d->animations_count; ++i)
        for (cgltf_size c = 0; ok && c < d->animations[i].samplers_count; ++c) {
            const cgltf_animation_sampler *s = &d->animations[i].samplers[c];
            float t = 0;
            ok = s->input->count > 0 && s->input->count == s->output->count &&
                 cgltf_accessor_read_float(s->input, 0, &t, 1);
        }
    if (images) *images = (int)d->images_count;
    if (meshes) *meshes = prims;
    const int anims = (int)d->animations_count;
    cgltf_free(d);
    return ok ? anims : -1;
}

/* The `key = "value"` / `key = N` lines of a TOML file, in order. */
static int toml_values(const char *text, const char *key, char out[][96], int max) {
    int n = 0;
    const size_t kl = strlen(key);
    for (const char *p = text; p && *p && n < max; p = strchr(p, '\n'), p = p ? p + 1 : NULL) {
        if (strncmp(p, key, kl) || (p[kl] != ' ' && p[kl] != '=')) continue;
        const char *v = strchr(p, '=');
        if (!v) continue;
        ++v;
        while (*v == ' ' || *v == '"') ++v;
        size_t k = 0;
        while (v[k] && v[k] != '"' && v[k] != '\n' && v[k] != '\r' && k < 95) { out[n][k] = v[k]; ++k; }
        out[n][k] = 0;
        ++n;
    }
    return n;
}

static void mk(const char *p) {
#ifdef _WIN32
    _mkdir(p);
#else
    mkdir(p, 0755);
#endif
}

int main(int argc, char **argv) {
    const char *split = argc > 1 && argv[1][0] ? argv[1] : getenv("ACR_AC2_SPLIT");
    const char *work = argc > 2 ? argv[2] : "gen2_import_disc_work";
    char path[1400], probe[1400];
    snprintf(probe, sizeof probe, "%s/B/00301.bin", split ? split : "");
    if (!split || !split[0] || !exists(probe)) {
        printf("gen2_import_disc: skipped (no Armored Core 2 split files: set ACR_AC2_SPLIT)\n");
        return 77;
    }
    mk(work);
    char err[300] = "";
    uint32_t parts = 0;
    const clock_t t0 = clock();
    const int ok = acr_export_ac2_models_split(split, work, &parts, err, sizeof err);
    printf("import: %s, %u part models, %.1f s CPU\n", ok ? "ok" : err, (unsigned)parts,
           (double)(clock() - t0) / CLOCKS_PER_SEC);
    CHECK(ok);
    if (!ok) return 1;
    CHECKF(parts == 193, "part models: %u, expected 193", (unsigned)parts);

    /* the assembled ACs: test AC, the AI opponents and every arena Raven */
    static char acs[128][96];
    size_t n = 0;
    snprintf(path, sizeof path, "%s/gen2/ac2/acs.toml", work);
    char *t = (char *)load(path, &n);
    CHECK(t != NULL);
    const int nac = t ? toml_values(t, "ac", acs, 128) : 0;
    free(t);
    int ravens = 0;
    for (int i = 0; i < nac; ++i) {
        int images = 0, meshes = 0;
        snprintf(path, sizeof path, "%s/gen2/ac2/%s/ac.glb", work, acs[i]);
        const int anims = glb_ok(path, &images, &meshes);
        CHECKF(anims > 0 && images > 0 && meshes > 0, "%s: anims %d, images %d, meshes %d", acs[i], anims, images, meshes);
        snprintf(path, sizeof path, "%s/gen2/ac2/%s/build.toml", work, acs[i]);
        CHECKF(exists(path), "%s: no build.toml", acs[i]);
        snprintf(path, sizeof path, "%s/gen2/ac2/%s/gait.toml", work, acs[i]);
        CHECKF(exists(path), "%s: no gait.toml", acs[i]);
        snprintf(path, sizeof path, "%s/gen2/ac2/%s/ac.obj", work, acs[i]);
        CHECKF(!exists(path), "%s: an ac.obj (no longer written)", acs[i]);
        if (strncmp(acs[i], "arena/", 6)) continue;
        ++ravens;
        static const char *const need[] = { "raven.toml", "ai.toml", "ac2-ai.toml", "ac2-ai.bin" };
        for (size_t k = 0; k < sizeof need / sizeof need[0]; ++k) {
            snprintf(path, sizeof path, "%s/gen2/ac2/%s/%s", work, acs[i], need[k]);
            CHECKF(exists(path), "%s: no %s", acs[i], need[k]);
        }
        int w = 0, h = 0;
        snprintf(path, sizeof path, "%s/gen2/ac2/%s/emblem.png", work, acs[i]);
        CHECKF(png_file_ok(path, &w, &h) && w == 128 && h == 128, "%s: emblem.png", acs[i]);
    }
    printf("assembled ACs: %d (arena Ravens %d)\n", nac, ravens);
    CHECKF(nac == 7 + 57 && ravens == 57, "ACs %d, Ravens %d: expected 64 and 57", nac, ravens);

    /* the arena stages */
    for (int id = 150; id <= 157; ++id) {
        static const char *const need[] = { "stage.toml", "visual.obj", "visual.mtl", "collision.obj" };
        for (size_t k = 0; k < sizeof need / sizeof need[0]; ++k) {
            snprintf(path, sizeof path, "%s/gen2/ac2/stages/%d/%s", work, id, need[k]);
            size_t sz = 0;
            uint8_t *d = load(path, &sz);
            CHECKF(d && sz > 0, "stage %d: %s", id, need[k]);
            free(d);
        }
        int textures = 0;
        for (int k = 0; k < 64; ++k) {
            snprintf(path, sizeof path, "%s/gen2/ac2/stages/%d/texture-%02d.png", work, id, k);
            if (!exists(path)) continue;
            ++textures;
            CHECKF(png_file_ok(path, NULL, NULL), "stage %d: texture-%02d.png doesn't decode", id, k);
        }
        CHECKF(textures > 0, "stage %d: no textures", id);
    }

    /* the shop, and a garage AC built with each of its parts from the import's own copies */
    static char fs[256][96], cats[256][96], names[256][96];
    snprintf(path, sizeof path, "%s/gen2/ac2/shop.toml", work);
    t = (char *)load(path, &n);
    CHECK(t != NULL);
    const int nshop = t ? toml_values(t, "f", fs, 256) : 0;
    CHECK(t && toml_values(t, "cat", cats, 256) == nshop && toml_values(t, "name", names, 256) == nshop);
    free(t);
    printf("shop entries: %d\n", nshop);
    CHECKF(nshop == 202, "shop entries %d, expected 202", nshop);
    char src[1400], dst[1400];
    snprintf(src, sizeof src, "%s/gen2/ac2/src", work);
    snprintf(dst, sizeof dst, "%s/garage-ac", work);
    const acr_ac2_custom base = { "TEST", 3400, 3420, 3430, 3469, 3500, 3520, 3544, 3562, 3700, 0, 0, 0, 0, 0, 0 };
    int built = 0;
    for (int i = 0; i < nshop; ++i) {
        const uint16_t f = (uint16_t)atoi(fs[i]);
        acr_ac2_custom c = base;
        const char *cat = cats[i];
        if (!strcmp(cat, "head")) c.head = f;
        else if (!strcmp(cat, "core")) c.core = f;
        else if (!strcmp(cat, "arms")) { c.arms = f; if (f >= 3444) c.arm_r = 0; }   /* weapon arms hold no gun */
        else if (!strcmp(cat, "legs")) c.legs = f;
        else if (!strcmp(cat, "booster")) c.booster = f;
        else if (!strcmp(cat, "fcs")) c.fcs = f;
        else if (!strcmp(cat, "generator")) c.generator = f;
        else if (!strcmp(cat, "radiator")) c.radiator = f;
        else if (!strcmp(cat, "inside")) c.inside = f;
        else if (!strcmp(cat, "extension")) c.extension = f;
        else if (!strcmp(cat, "back")) c.back_l = c.back_r = f;
        else if (!strcmp(cat, "arm_r")) c.arm_r = f;
        else if (!strcmp(cat, "arm_l")) c.arm_l = f;
        else if (!strcmp(cat, "option")) c.option_mask = 1u << (f - 3750);
        else { CHECKF(0, "shop part %u: unknown category %s", (unsigned)f, cat); continue; }
        CHECKF(names[i][0], "shop part %u has no name", (unsigned)f);
        err[0] = 0;
        const int b = acr_ac2_assemble(src, dst, &c, err, sizeof err);
        CHECKF(b, "garage AC with shop part %u (%s %s): %s", (unsigned)f, cat, names[i], err);
        if (!b) continue;
        int images = 0, meshes = 0;
        snprintf(path, sizeof path, "%s/ac.glb", dst);
        const int anims = glb_ok(path, &images, &meshes);
        CHECKF(anims > 0 && meshes > 0, "garage AC with shop part %u (%s %s): anims %d meshes %d", (unsigned)f, cat,
               names[i], anims, meshes);
        ++built;
    }
    printf("garage ACs built: %d\n", built);

    /* the compressed copies give the same AC as the disc files themselves */
    {
        const acr_ac2_custom c = { "SAME", 3409, 3422, 3437, 3465, 3502, 3524, 3542, 3560, 3707, 3730, 3622, 3634, 3581, 3601, 5 };
        char a_dir[1400], b_dir[1400];
        snprintf(a_dir, sizeof a_dir, "%s/same-from-copies", work);
        snprintf(b_dir, sizeof b_dir, "%s/same-from-disc", work);
        CHECK(acr_ac2_assemble(src, a_dir, &c, err, sizeof err));
        CHECK(acr_ac2_assemble(split, b_dir, &c, err, sizeof err));
        static const char *const files[] = { "ac.glb", "build.toml", "gait.toml" };
        for (size_t k = 0; k < sizeof files / sizeof files[0]; ++k) {
            size_t na = 0, nb = 0;
            snprintf(path, sizeof path, "%s/%s", a_dir, files[k]);
            uint8_t *da = load(path, &na);
            snprintf(path, sizeof path, "%s/%s", b_dir, files[k]);
            uint8_t *db = load(path, &nb);
            CHECKF(da && db && na == nb && !memcmp(da, db, na), "%s differs between the copies and the disc files", files[k]);
            free(da);
            free(db);
        }
    }

    /* the part models on their own, and the Gen 2 weapons as Gen 1 parts */
    {
        static const char *const kinds[] = { "core", "booster", "head", "arms", "legs", "weapon-r", "weapon-l", "back", "extension" };
        int glbs = 0;
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; ++k)
            for (int id = 300; id < 900; ++id) {
                snprintf(path, sizeof path, "%s/gen2/ac2/parts/%s/%04d.glb", work, kinds[k], id);
                if (!exists(path)) continue;
                ++glbs;
                CHECKF(glb_ok(path, NULL, NULL) >= 0, "part %s %d doesn't load", kinds[k], id);
            }
        CHECKF(glbs == 193, "part glbs %d, expected 193", glbs);
        int hands = 0;
        for (int i = 40; i < 40 + 25; ++i) {
            snprintf(path, sizeof path, "%s/models/hand/%d/texture.png", work, i);
            if (exists(path)) { ++hands; CHECKF(png_file_ok(path, NULL, NULL), "hand model %d texture", i); }
        }
        CHECKF(hands == 25, "Gen 2 hand weapon models %d, expected 25", hands);
    }

    if (!fails) printf("gen2_import_disc: ok\n");
    return fails ? 1 : 0;
}
