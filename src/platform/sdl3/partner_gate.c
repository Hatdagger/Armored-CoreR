#include "partner_gate.h"
#include "ui_style.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD

void partner_gate_open(partner_gate *g, int p2_in, const char *what) {
    memset(g, 0, sizeof *g);
    g->open = 1;
    g->p2_in = p2_in;
    SDL_strlcpy(g->what, what ? what : "FIGHT", sizeof g->what);
}

static partner_result go(partner_gate *g, partner_result r) { g->open = 0; return r; }

partner_result partner_gate_input(partner_gate *g, int who, garage_action a) {
    if (!g->open || a == GA_NONE) return PG_NONE;
    if (who) {                                   /* player 2: yes or not this one */
        if (a == GA_OK) { g->p2_ok = 1; g->p2_no = 0; return g->waiting ? go(g, PG_TOGETHER) : PG_NONE; }
        if (a == GA_CANCEL) { g->p2_ok = 0; g->p2_no = 1; g->waiting = 0; }
        return PG_NONE;
    }
    if (a == GA_CANCEL) {
        if (g->waiting) { g->waiting = 0; return PG_NONE; }   /* stop waiting */
        return go(g, PG_BACK);
    }
    if (g->waiting) return PG_NONE;
    if (a == GA_UP || a == GA_DOWN || a == GA_LEFT || a == GA_RIGHT) { g->pick = 1 - g->pick; return PG_NONE; }
    if (a != GA_OK) return PG_NONE;
    if (g->pick == 1) return go(g, PG_SOLO);
    if (g->blocked[0]) return PG_NONE;          /* waiting for the partner can't be picked here */
    if (g->p2_ok) return go(g, PG_TOGETHER);    /* player 2 already said yes */
    g->waiting = 1;
    return PG_NONE;
}

void partner_gate_draw(const partner_gate *g, float hud_w) {
    if (!g->open) return;
    const float w = 380, h = 132, x = hud_w / 2 - w / 2, y = 150;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    char line[96];
    SDL_snprintf(line, sizeof line, "%s: START THE %s", g->online ? "ONLINE" : "SPLIT SCREEN", g->what);
    acr_hud_text(x + 14, y + 12, line, HILITE);
    const char *opt[2] = { g->online ? "WAIT FOR PARTNER" : g->p2_in ? "SORTIE TOGETHER" : "WAIT FOR PLAYER 2",
                           g->online ? "GO SOLO" : "GO SOLO (PLAYER 2 SITS OUT)" };
    for (int i = 0; i < 2; ++i) {
        const float ry = y + 38 + i * 18;
        if (i == g->pick && !g->waiting) {
            ui_select(x + 8, ry - 3, w - 16, 14);
            acr_hud_text(x + 14, ry, opt[i], HILITE);
        } else if (g->waiting || (i == 0 && g->blocked[0])) acr_hud_text(x + 14, ry, opt[i], DIM);
        else acr_hud_text(x + 14, ry, opt[i], WHITE);
    }
    const float sy = y + 84;
    if (g->online) {
        if (g->blocked[0]) acr_hud_text(x + 14, sy, g->blocked, BAD);
        else if (g->waiting) acr_hud_text(x + 14, sy, "WAITING: PARTNER PICKS JOIN PARTNER", HILITE);
        else acr_hud_text(x + 14, sy, "YOUR PARTNER JOINS FROM THEIR HUB", WHITE);
        acr_hud_text(x + 14, y + h - 18, g->waiting ? "B: STOP WAITING" : "A: SELECT   B: BACK", DIM);
        return;
    }
    if (g->waiting) acr_hud_text(x + 14, sy, "WAITING FOR PLAYER 2: PRESS A TO GO", HILITE);
    else if (g->p2_ok) acr_hud_text(x + 14, sy, "PLAYER 2: READY TO GO", GOOD);
    else if (g->p2_no) acr_hud_text(x + 14, sy, "PLAYER 2: NOT THIS ONE (B)", BAD);
    else acr_hud_text(x + 14, sy, g->p2_in ? "PLAYER 2: PRESS A TO AGREE" : "PLAYER 2: PRESS A TO JOIN", WHITE);
    acr_hud_text(x + 14, y + h - 18, g->waiting ? "PLAYER 1  B: STOP WAITING" : "PLAYER 1  A: SELECT   B: BACK", DIM);
}
