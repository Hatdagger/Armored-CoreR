#include "allegiance.h"

#include <SDL3/SDL.h>

#include "missions.h"
#include "sfx.h"
#include "ui_style.h"
#include "../../gen1/acr_gen1_faction.h"
#include "../../gen1/acr_gen1_missions.h"
#include "../../render/acr_render.h"

/* The three cards, one a row: what each side means, short enough for a
 * 4:3 CRT at 480 lines (11-unit text, at most 46 letters a line). The Nest
 * is no side (owner, 2026-12-13): its jobs are neutral work for anyone. */
#define CARDS 3
static const struct { int f; const char *line[2]; } k_card[CARDS] = {
    { ACR_FACTION_MURAKUMO,    { "THE PARTS MAKER FIGHTING CHROME'S GRIP.", "ESCORTS AND PARTNERS ON THE HARD JOBS." } },
    { ACR_FACTION_CHROME,      { "THE MONOPOLY IN POWER. STEADY WORK, ORDER.", "ESCORTS AND PARTNERS ON THE HARD JOBS." } },
    { ACR_FACTION_INDEPENDENT, { "NO MASTER. HUNTED BY ALL, THE HARDEST JOBS.", "THE BIGGEST PAY, AND THE BIGGEST BILLS." } },
};

static int g_cur, g_ask, g_checked, g_skip;

/* Once: the test switches (allegiance.h). */
static void check_env(void) {
    if (g_checked) return;
    g_checked = 1;
    const char *e = SDL_getenv("ACR_ALLEGIANCE");
    const char *keys = SDL_getenv("ACR_KEYS");
    if (e && *e && SDL_strcmp(e, "ask")) {
        acr_gen1_mission_record *r = missions_record();
        const int f = acr_faction_from_key(e);
        if (r && acr_faction_pickable(f) && !r->allegiance) { r->allegiance = (uint8_t)f; missions_record_changed(); }
        g_skip = 1;
    } else if (keys && *keys && !(e && !SDL_strcmp(e, "ask"))) g_skip = 1;
}

int allegiance_pending(void) {
    check_env();
    const acr_gen1_mission_record *r = missions_record();
    return !g_skip && r && !r->allegiance;
}

int allegiance_input(garage_action a) {
    if (!allegiance_pending()) return 0;
    if (a == GA_NONE) return 1;
    if (g_ask) {   /* SWEAR TO ...? A yes, B no */
        if (a == GA_CANCEL) { g_ask = 0; sfx_ui(SFX_UI_BACK); }
        else if (a == GA_OK) {
            acr_gen1_mission_record *r = missions_record();
            r->allegiance = (uint8_t)k_card[g_cur].f;
            missions_record_changed();
            g_ask = 0;
            sfx_ui(SFX_UI_OK);
            SDL_Log("allegiance: %s", acr_faction_key(r->allegiance));
        }
        return 1;
    }
    if (a == GA_UP || a == GA_LEFT) { g_cur = (g_cur + CARDS - 1) % CARDS; sfx_ui(SFX_UI_CURSOR); }
    else if (a == GA_DOWN || a == GA_RIGHT) { g_cur = (g_cur + 1) % CARDS; sfx_ui(SFX_UI_CURSOR); }
    else if (a == GA_OK) { g_ask = 1; sfx_ui(SFX_UI_OK); }
    return 1;   /* everything else waits for the pick */
}

static void centred(float hud_w, float y, const char *t, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(hud_w * 0.5f - (float)SDL_strlen(t) * size * 0.5f, y, t, size, r, g, b, 255);
}

void allegiance_draw(float hud_w, uint64_t now_ms) {
    if (!allegiance_pending()) return;
    (void)now_ms;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 200, 1);
    const float cw = 560, ch = 82, gap = 12, gx = hud_w * 0.5f - cw * 0.5f, gy = 106;
    ui_popup(gx - 20, 40, cw + 40, 400);
    centred(hud_w, 56, "CHOOSE YOUR ALLEGIANCE", 16, UI_HILITE);
    centred(hud_w, 82, "WHO DO YOU FIGHT FOR, RAVEN?", 11, UI_DIM);
    for (int i = 0; i < CARDS; ++i) {
        const float x = gx, y = gy + (float)i * (ch + gap);
        const int sel = i == g_cur;
        uint8_t c[3];
        acr_faction_colour(k_card[i].f, c);
        if (sel) ui_select(x - 4, y - 4, cw + 8, ch + 8);
        else ui_panel(x, y, cw, ch);
        acr_hud_rect(x, y, 8, ch, c[0], c[1], c[2], 255, 1);   /* the side's colour down the left edge */
        acr_hud_text_size(x + 20, y + 10, acr_faction_name(k_card[i].f), 13, sel ? 255 : c[0], sel ? 236 : c[1], sel ? 200 : c[2], 255);
        for (int l = 0; l < 2; ++l)
            acr_hud_text_size(x + 20, y + 36 + 20.0f * (float)l, k_card[i].line[l], 11, sel ? 255 : 0xe4, sel ? 240 : 0xe0, sel ? 220 : 0xd4, 255);
    }
    const float by = gy + CARDS * (ch + gap) + 10;
    if (g_ask) {
        char q[64];
        SDL_snprintf(q, sizeof q, "SWEAR TO %s?", acr_faction_name(k_card[g_cur].f));
        acr_hud_rect(gx - 20, by - 10, cw + 40, 72, 0, 0, 0, 230, 1);
        centred(hud_w, by, q, 13, UI_HILITE);
        centred(hud_w, by + 22, "SWITCHING SIDES LATER IS HARD.", 11, UI_BAD);
        centred(hud_w, by + 42, "A: SWEAR   B: NOT YET", 11, UI_WHITE);
    } else {
        centred(hud_w, by + 6, "ARROWS: CHOOSE   A: PICK", 11, UI_WHITE);
    }
}
