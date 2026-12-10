/* acr-kitbash: builds Armored-CoreR's own maps (data/maps/acr) into an import
 * folder's stages, as the game does by itself on start (docs/maps/KITBASH.md).
 *   acr-kitbash <import folder>                  every built-in recipe, again
 *   acr-kitbash <import folder> recipe.toml ...  these recipe files (to try one out) */
#include <stdio.h>
#include <stdlib.h>
#include "acr_kitbash.h"

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: acr-kitbash <import folder> [recipe.toml ...]\n");
        return 2;
    }
    char stages[2048], err[512] = "";
    snprintf(stages, sizeof stages, "%s/stages", argv[1]);
    if (argc == 2) {
        int failed = 0;
        const int n = acr_kitbash_build_all(stages, 1, &failed, err, sizeof err);
        printf("built %d map(s), %d failed%s%s\n", n, failed, err[0] ? ": " : "", err);
        return failed ? 1 : 0;
    }
    int bad = 0;
    for (int i = 2; i < argc; ++i) {
        FILE *f = fopen(argv[i], "rb");
        if (!f) { fprintf(stderr, "%s: cannot open\n", argv[i]); bad = 1; continue; }
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *t = malloc((size_t)n + 1);
        const size_t got = t ? fread(t, 1, (size_t)n, f) : 0;
        fclose(f);
        if (!t) return 1;
        t[got] = 0;
        err[0] = 0;
        const int r = acr_kitbash_build(t, got, stages, err, sizeof err);
        printf("%s: %s%s%s\n", argv[i], r == 1 ? "built" : r < 0 ? "source stage missing" : "failed", err[0] ? ": " : "", err);
        if (r != 1) bad = 1;
        free(t);
    }
    return bad;
}
