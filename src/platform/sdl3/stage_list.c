#include "stage_list.h"
#include "stage_preview.h"
#include "ui_style.h"

#include <SDL3/SDL.h>

#include "acr_render.h"

/* Master of Arena's eight first (Green Silo the default), its three added
 * 2026-12-03 (20, 24, 28), then Project Phantasma's seven in the owner's
 * order (2026-12-03). */
const int stage_list_fight[STAGE_LIST_FIGHT_N] = {
    27, 39, 25, 36, 22, 26, 29, 32, 20, 24, 28,
    75, 78, 79, 82, 84, 85, 81,
};

const int stage_list_versus[STAGE_LIST_VERSUS_N] = {
    27, 39, 25, 36, 22, 26, 29, 32, 20, 24, 28,
    75, 78, 79, 82, 84, 85, 81,
    21, 76, 77,   /* versus only (owner, 2026-12-03) */
    181, 182, 183, /* our own big-match arenas (docs/maps/BIG-ARENAS.md, 2026-12-17) */
#if defined(ACR_GEN2) && ACR_GEN2
    /* [Gen2] B4: Armored Core 2's VS mode: its eight arenas, then its six
     * mission maps (AC2DATA.BIN 176-183, 170-175; docs/research/gen2-stages.md) */
    1176, 1177, 1178, 1179, 1180, 1181, 1182, 1183,
    1170, 1171, 1172, 1173, 1174, 1175,
#endif
    0,
};

static const struct { int id; const char *name; } k_names[] = {
    { 0, "OPEN TEST FLOOR" },
    { 20, "LUNAR BASE" }, { 21, "SPACE ICE FLOES" }, { 22, "PILLAR HALL" }, { 24, "SCAFFOLD YARD" }, { 25, "GARDEN PLAZA" },
    { 26, "DARK WAREHOUSE" }, { 27, "GREEN SILO" }, { 28, "RED DUSK TOWN" }, { 29, "SEABED" }, { 32, "SNOW BUNKERS" },
    { 33, "FOREST" }, { 36, "NIGHT CITY" }, { 39, "OCEAN PLATFORM" },
    /* Project Phantasma (its stage + 50), the owner's names */
    { 75, "DARK CAVERN" }, { 76, "FLOODED CITY" }, { 77, "CASTLE TOWERS" }, { 78, "RIVER PLAINS" },
    { 79, "FLOATING ISLANDS" }, { 81, "SUNDOWN DESERT" }, { 82, "ABANDONED FACTORY" },
    { 84, "CHROME TEST LAB" }, { 85, "SNOW TOWN" },
    /* our own big-match arenas (kitbash maps, docs/maps/BIG-ARENAS.md) */
    { 181, "ATOLL TWELVE" }, { 182, "CROSSFIRE QUAY" }, { 183, "FROST CROWN" },
};

int stage_list_own_arena(int id) { return id >= 181 && id <= 183; }

const char *stage_list_name(int id) {
    if (STAGE_LIST_AC2(id)) {   /* [Gen2] Armored Core 2's (acr_stages_ac2.c names them so too) */
        static char n_[4][24];
        static int k_;
        char *const o_ = n_[k_++ & 3];
        const int f_ = id - 1000;
        if (f_ >= 150 && f_ <= 157) SDL_snprintf(o_, sizeof n_[0], "AC2 ARENA %d", f_ - 149);
        else if (f_ >= 176 && f_ <= 183) SDL_snprintf(o_, sizeof n_[0], "AC2 VS ARENA %d", f_ - 175);
        else if (f_ >= 170 && f_ <= 175) SDL_snprintf(o_, sizeof n_[0], "AC2 VS MAP %d", f_ - 169);
        else SDL_snprintf(o_, sizeof n_[0], "AC2 STAGE %d", f_);
        return o_;
    }
    for (size_t i = 0; i < sizeof k_names / sizeof k_names[0]; ++i)
        if (k_names[i].id == id) return k_names[i].name;
    return "STAGE";
}

int stage_list_have(const char *import_dir, int id) {
    if (id == 0) return 1;
    if (!import_dir || !import_dir[0]) return 0;
    char path[1300];
    if (STAGE_LIST_AC2(id))   /* [Gen2] (demo_stage_load's folder for it) */
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/stages/%d/collision.obj", import_dir, id - 1000);
    else SDL_snprintf(path, sizeof path, "%s/stages/%02d/collision.obj", import_dir, id);
    return SDL_GetPathInfo(path, NULL);
}

void stage_list_pick_draw(int id, int pos, int count, float x, float y, float w, float h, int focus) {
    stage_preview_draw(count ? id : -1, x, y, w, h);
    char line[32];
    if (count) SDL_snprintf(line, sizeof line, "<   %d / %d   >", pos + 1, count);
    else SDL_strlcpy(line, "NONE", sizeof line);
    const float lw = 8.0f * (float)SDL_strlen(line), ly = y + h + 8;
    if (focus) {
        ui_select(x + w * 0.5f - lw * 0.5f - 22, ly - 3, lw + 32, 14);
        acr_hud_text(x + w * 0.5f - lw * 0.5f, ly, line, UI_HILITE);
    } else acr_hud_text(x + w * 0.5f - lw * 0.5f, ly, line, UI_DIM);
}
