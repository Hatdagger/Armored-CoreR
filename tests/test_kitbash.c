/* Armored-CoreR's own maps from the disc maps' tiles (tools/acr_import/acr_kitbash.h):
 * a made-up source stage of two tiles, put together by a recipe, read back with the
 * engine's own collision parser. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "acr_kitbash.h"
#include "acr_gen1_stage.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0755)
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "cannot write %s\n", path); exit(1); }
    fputs(text, f);
    fclose(f);
}

static char *get(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *t = malloc((size_t)n + 1);
    t[fread(t, 1, (size_t)n, f)] = 0;
    fclose(f);
    return t;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "kitbash-test";
    char stages[512], dir[600], path[700];
    MKDIR(root);
    snprintf(stages, sizeof stages, "%s/stages", root);
    MKDIR(stages);
    snprintf(dir, sizeof dir, "%s/101", stages);
    MKDIR(dir);
    /* Source stage 101: area 0 a floor tile (model 0) at the origin; area 1 a
     * low block (model 1) at x 2500, turned once. Game axes, y down; model
     * units are 4 a world unit. */
    snprintf(path, sizeof path, "%s/collision.txt", dir);
    put(path,
        "# test\n"
        "area -1250 -2500 -1250 1250 0 1250 0 0 0 0 0\n"
        "area 1250 -2500 -1250 3750 0 1250 2500 0 0 1 1\n"
        "model 0 4 1\n"
        "v -5000 0 5000\nv 5000 0 5000\nv 5000 0 -5000\nv -5000 0 -5000\n"
        "p 293 0 -4096 0 0 32768 32776 32784 32792\n"
        "model 1 4 1\n"
        "v -2000 -400 2000\nv 2000 -400 2000\nv 2000 -400 -2000\nv -2000 -400 -2000\n"
        "p 293 0 -4096 0 400 32768 32776 32784 32792\n");
    snprintf(path, sizeof path, "%s/collision.obj", dir);
    put(path,
        "o area0-model0\nv 1250 0 1250\nv -1250 0 1250\nv -1250 0 -1250\nv 1250 0 -1250\nf 1 2 3 4\n"
        "o area1-model1\nv -2000 100 500\nv -3000 100 500\nv -3000 100 -500\nv -2000 100 -500\nf 5 6 7 8\n");
    snprintf(path, sizeof path, "%s/visual.obj", dir);
    put(path,
        "mtllib visual.mtl\n"
        "o area0-model0-0\nusemtl t00\n"
        "v 1250 0 1250 0.5 0.5 0.5\nv -1250 0 1250 0.5 0.5 0.5\nv -1250 0 -1250 0.5 0.5 0.5\n"
        "vt 0 0\nvt 1 0\nvt 1 1\nf 1/1 2/2 3/3\n"
        "o area1-model1-0\nusemtl c606060\n"
        "v -2000 100 500 0.5 0.5 0.5\nv -3000 100 500 0.5 0.5 0.5\nv -3000 100 -500 0.5 0.5 0.5\nf 4 5 6\n");
    snprintf(path, sizeof path, "%s/visual.mtl", dir);
    put(path, "newmtl t00\nmap_Kd texture-00.png\nnewmtl c606060\nKd 0.3765 0.3765 0.3765\n");
    snprintf(path, sizeof path, "%s/texture-00.png", dir);
    put(path, "not really a png");
    snprintf(path, sizeof path, "%s/lights.txt", dir);
    put(path, "set 0 0 -4096 0 0 0 0 0 0 0 4096 0 0 0 4096 0 0 0 4096 128 128 128 0\n"
              "area -1250 -2500 -1250 1250 0 1250 0\narea 1250 -2500 -1250 3750 0 1250 0\n");

    /* The recipe: both tiles moved 10,000 north and turned a half turn about
     * the copied box's middle (1250, 0); the floor tile again by itself 5,000
     * east; then a fill of floor tiles, which keeps off the cells taken. */
    static const char recipe[] =
        "# test recipe\n"
        "id      = 170\n"
        "version = 3\n"
        "name    = \"Test Yard\"\n"
        "copy    = [101, -1250, -1250, 3750, 1250, 1250, 10000, 2]\n"
        "tile    = [101, 0, 5000, 0, 1, 0]\n"
        "fill    = [101, 0, -2500, -2500, 2500, 2500, 2500, 0]\n"
        "drop    = [0, 0, -2500, 0]\n"
        "area    = [-5000, -5000, 5000, 12000]\n";
    char err[256] = "";
    const int got = acr_kitbash_build(recipe, sizeof recipe - 1, stages, err, sizeof err);
    if (got != 1) fprintf(stderr, "build: %s\n", err);
    CHECK(got == 1);

    snprintf(path, sizeof path, "%s/170/collision.txt", stages);
    char *game = get(path);
    CHECK(game != NULL);
    if (game) {
        /* copy: area 0 (centre 0,0) -> R2((0,0) - (1250,0)) + (1250,10000) = (2500, 10000), quarter 2;
         * area 1 (centre 2500, q1) -> (0, 10000), quarter 3; tile: (5000, 0), quarter 1. */
        CHECK(strstr(game, "area 1250 -2500 8750 3750 0 11250 2500 0 10000 2 0\n") != NULL);
        CHECK(strstr(game, "area -1250 -2500 8750 1250 0 11250 0 0 10000 3 1\n") != NULL);
        CHECK(strstr(game, "area 3750 -2500 -1250 6250 0 1250 5000 0 0 1 0\n") != NULL);
        /* the fill: none of its nine cells is under an earlier area (the tile at
         * x 5000 covers 3750..6250), so 2 + 1 + 9 areas */
        int areas = 0;
        for (const char *p = game; (p = strstr(p, "\narea ")); ++p) ++areas;
        CHECK(areas == 12);
        CHECK(strstr(game, "model 0 4 1\n") != NULL && strstr(game, "model 1 4 1\n") != NULL);
        acr_gen1_stage s;
        memset(&s, 0, sizeof s);
        snprintf(path, sizeof path, "%s/170/collision.obj", stages);
        char *coll = get(path);
        CHECK(coll && acr_gen1_stage_parse(coll, &s));
        CHECK(acr_gen1_stage_parse_game(game, &s));
        CHECK(s.areas == 12);
        free(coll);
        acr_gen1_stage_free(&s);
    }
    free(game);
    snprintf(path, sizeof path, "%s/170/stage.toml", stages);
    char *toml = get(path);
    CHECK(toml && strstr(toml, "kitbash = \"k170 v3\""));
    CHECK(toml && strstr(toml, "name = \"Test Yard\""));
    CHECK(toml && strstr(toml, "out_of_area = [\n"));
    free(toml);
    snprintf(path, sizeof path, "%s/170/visual.obj", stages);
    char *vis = get(path);
    /* area 0's first corner: engine (1250, 0, 1250) = game (-1250, 0, 1250) ->
     * R2(-2500, 1250) + (1250, 10000) = game (3750, 8750) = engine x -3750 */
    CHECK(vis && strstr(vis, "o area0-model0-0\nusemtl k101_t00\nv -3750.00 -0.00 8750.00") != NULL);
    CHECK(vis && strstr(vis, "usemtl k101_c606060\n") != NULL);
    free(vis);
    snprintf(path, sizeof path, "%s/170/k101-texture-00.png", stages);
    char *tex = get(path);
    CHECK(tex && !strcmp(tex, "not really a png"));
    free(tex);
    snprintf(path, sizeof path, "%s/170/objects.toml", stages);
    char *objs = get(path);
    CHECK(objs && strstr(objs, "record   = 0\nposition = [0, 0, -2500]"));
    free(objs);

    /* a bad recipe is refused, a missing source is -1 */
    CHECK(acr_kitbash_build("id = 170\nname = \"x\"\nwhat = 1\n", 27, stages, err, sizeof err) == 0);
    static const char missing[] = "id = 171\nname = \"y\"\ncopy = [99, 0, 0, 0, 0, 0, 0, 0]\ndrop = [0, 0, 0, 0]\n";
    CHECK(acr_kitbash_build(missing, sizeof missing - 1, stages, err, sizeof err) == -1);

    /* a player mission file's own map (kit_ lines): its recipe, built once
     * into a player stage, then left alone until the lines change */
    {
        static const char mission[] =
            "name = \"Mine\"\nmap = 190\n"
            "kit_name = \"My Yard\"\n"
            "kit_copy = [101, -1250, -1250, 3750, 1250, 1250, 10000, 2]\n"
            "  kit_drop = [0, 0, -2500, 0]\n"
            "kit_id = 5\nunit = [\"16:2\", 0, 0, 0, 0]\n";
        static char r[4096];
        const size_t n = acr_kitbash_player_recipe(mission, sizeof mission - 1, 195, r, sizeof r);
        CHECK(n > 0 && !strncmp(r, "id = 195\nversion = ", 19));
        CHECK(strstr(r, "\nname = \"My Yard\"\ncopy = [101,") && strstr(r, "\ndrop = [0, 0, -2500, 0]\n"));
        CHECK(!strstr(r, "unit") && !strstr(r, "id = 5") && !strstr(r, "Player map"));
        CHECK(acr_kitbash_player_recipe("name = \"x\"\n", 11, 195, r, sizeof r) == 0);
        CHECK(acr_kitbash_player_build(mission, sizeof mission - 1, 195, stages, err, sizeof err) == 1);
        CHECK(acr_kitbash_player_build(mission, sizeof mission - 1, 195, stages, err, sizeof err) == 2);   /* already built */
        static char changed[sizeof mission + 8];
        memcpy(changed, mission, sizeof mission);
        changed[strstr(changed, "10000") - changed] = '2';   /* moved: built again */
        CHECK(acr_kitbash_player_build(changed, sizeof mission - 1, 195, stages, err, sizeof err) == 1);
        CHECK(acr_kitbash_player_build("name = \"x\"\n", 11, 195, stages, err, sizeof err) == -2);
    }

    if (!fails) printf("kitbash: ok\n");
    return fails ? 1 : 0;
}
