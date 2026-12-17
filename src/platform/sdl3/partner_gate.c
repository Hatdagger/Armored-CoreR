#include "partner_gate.h"
#include "ui_style.h"
#include "stage_preview.h"
#include "stage_list.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD

void partner_gate_open(partner_gate *g, int p2_in, const char *what) {
    const int wings = g->wings;
    memset(g, 0, sizeof *g);
    g->wings = wings;
    g->open = 1;
    g->p2_in = p2_in;
    SDL_strlcpy(g->what, what ? what : "FIGHT", sizeof g->what);
}

static partner_result go(partner_gate *g, partner_result r) { g->open = 0; return r; }
/* The AI WINGMEN row: split screen on this PC only (not a partner online). */
static int wing_row(const partner_gate *g) { return !g->online || g->local; }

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
    const int rows = wing_row(g) ? 3 : 2;
    if (g->pick == 2 && (a == GA_LEFT || a == GA_RIGHT)) {
        g->wings = (g->wings + (a == GA_RIGHT ? 1 : PARTNER_WINGS_MAX)) % (PARTNER_WINGS_MAX + 1);
        return PG_NONE;
    }
    if (a == GA_UP) { g->pick = (g->pick + rows - 1) % rows; return PG_NONE; }
    if (a == GA_DOWN) { g->pick = (g->pick + 1) % rows; return PG_NONE; }
    if (a == GA_LEFT || a == GA_RIGHT) { g->pick = 1 - (g->pick & 1); return PG_NONE; }
    if (a != GA_OK) return PG_NONE;
    if (g->pick == 1) return go(g, PG_SOLO);
    if (g->pick == 2) { g->pick = 0; return PG_NONE; }   /* A on the row: back up to SORTIE TOGETHER */
    if (g->blocked[0]) return PG_NONE;          /* waiting for the partner can't be picked here */
    if (g->p2_ok) return go(g, PG_TOGETHER);    /* player 2 already said yes */
    g->waiting = 1;
    return PG_NONE;
}

void partner_wait_draw(float hud_w, const char *what, const char *where);

void partner_gate_draw(const partner_gate *g, float hud_w) {
    if (!g->open) return;
    if (g->online && g->waiting) {   /* step 4: the waiting box */
        partner_wait_draw(hud_w, g->what, "THEY JOIN FROM THE TOP OF MULTIPLAYER.");
        return;
    }
    const int wr = wing_row(g);
    const float w = 380, h = wr ? 150 : 132, x = hud_w / 2 - w / 2, y = 150;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    char line[96];
    SDL_snprintf(line, sizeof line, "%s: START THE %s", g->online && !g->local ? "ONLINE" : "SPLIT SCREEN", g->what);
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
    if (wr) {   /* AI WINGMEN < n >: the empty co-op seats */
        const float ry = y + 38 + 2 * 18;
        char wl[48];
        SDL_snprintf(wl, sizeof wl, "AI WINGMEN  < %d >", g->wings);
        if (g->pick == 2 && !g->waiting) { ui_select(x + 8, ry - 3, w - 16, 14); acr_hud_text(x + 14, ry, wl, HILITE); }
        else acr_hud_text(x + 14, ry, wl, g->waiting ? DIM : WHITE);
        acr_hud_text(x + 14 + 8 * 19, ry, g->wings == 2 ? "(SEATS 3-4)" : g->wings ? "(SEAT 3)" : "(NONE)", DIM);
    }
    const float sy = y + 84 + (wr ? 18 : 0);
    if (g->online) {
        if (g->blocked[0]) acr_hud_text(x + 14, sy, g->blocked, BAD);
        else acr_hud_text(x + 14, sy, "YOUR PARTNER JOINS FROM THEIR HUB", WHITE);
        acr_hud_text(x + 14, y + h - 18, "A: SELECT   B: BACK", DIM);
        return;
    }
    if (g->waiting) acr_hud_text(x + 14, sy, "WAITING FOR PLAYER 2: PRESS A TO GO", HILITE);
    else if (g->p2_ok) acr_hud_text(x + 14, sy, "PLAYER 2: READY TO GO", GOOD);
    else if (g->p2_no) acr_hud_text(x + 14, sy, "PLAYER 2: NOT THIS ONE (B)", BAD);
    else acr_hud_text(x + 14, sy, g->p2_in ? "PLAYER 2: PRESS A TO AGREE" : "PLAYER 2: PRESS A TO JOIN", WHITE);
    acr_hud_text(x + 14, y + h - 18, g->waiting ? "PLAYER 1  B: STOP WAITING" : "PLAYER 1  A: SELECT   B: BACK", DIM);
}

/* ---- Multiplayer step 4: invites seen from the hubs ---- */

#include "net_menu.h"

/* Short lines and 8-unit text: readable on a 4:3 CRT at 240p. */
void partner_wait_draw(float hud_w, const char *what, const char *where) {
    const float w = 380, h = 112, x = hud_w / 2 - w / 2, y = 160;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    acr_hud_text(x + 14, y + 12, "WAITING FOR PARTNER", HILITE);
    /* three dots stepping along: the game hasn't frozen */
    const int dots = (int)(SDL_GetTicks() / 400 % 4);
    acr_hud_text(x + 14 + 8 * 19, y + 12, dots == 0 ? "" : dots == 1 ? "." : dots == 2 ? ".." : "...", HILITE);
    acr_hud_text(x + 14, y + 38, what && what[0] ? what : "FIGHT", WHITE);
    if (where && where[0]) acr_hud_text(x + 14, y + 58, where, DIM);
    acr_hud_text(x + 14, y + h - 18, "B: CANCEL", DIM);
}

void partner_pin_draw(float hud_w, const char *label, int selected) {
    if (!label || !label[0]) return;
    const float x = 24, y = 33, w = hud_w - 48, h = 13;
    if (selected) ui_select(x, y, w, h);
    else acr_hud_rect(x, y, w, h, 0x2f, 0x6b, 0x54, 200, 1);
    char line[96];
    SDL_snprintf(line, sizeof line, "> PARTNER: %s", label);
    acr_hud_text(x + 8, y + 3, line, selected ? 0xff : 0xc8, selected ? 0xec : 0xff, selected ? 0xc8 : 0xe6);
    const char *r = selected ? "A: READY" : "[READY]";
    acr_hud_text(x + w - 8 - 8.0f * (float)SDL_strlen(r), y + 3, r, GOOD);
}

static char g_notice[96];
static Uint64 g_notice_at;
#define NOTICE_MS 4000

void partner_notice(const char *text) {
    SDL_strlcpy(g_notice, text ? text : "", sizeof g_notice);
    g_notice_at = SDL_GetTicks();
}

void partner_notice_draw(float hud_w) {
    if (!g_notice[0]) return;
    const Uint64 age = SDL_GetTicks() - g_notice_at;
    if (age > NOTICE_MS) { g_notice[0] = 0; return; }
    const float tw = 8.0f * (float)SDL_strlen(g_notice), w = tw + 28, h = 20, x = hud_w - w - 12, y = 52;
    acr_hud_rect(x, y, w, h, 10, 30, 24, 230, 1);
    acr_hud_rect(x, y, w, h, 0x2f, 0x6b, 0x54, 255, 0);
    acr_hud_text(x + 14, y + 6, g_notice, 0xc8, 0xff, 0xe6);
}

int32_t vs_rules_round_ms(int rules) {
    return rules == VS_RULES_3MIN ? 180000 : rules == VS_RULES_NONE ? 0 : 120000;
}
static const char *rules_name(int rules) {
    return rules == VS_RULES_3MIN ? "3:00" : rules == VS_RULES_NONE ? "NONE" : "2:00";
}

static char g_vs_dir[1024];
void vs_pick_set_dir(const char *import_dir) { SDL_strlcpy(g_vs_dir, import_dir ? import_dir : "", sizeof g_vs_dir); }

void vs_pick_open(vs_pick *v, int stage_index) {
    memset(v, 0, sizeof *v);
    v->open = 1;
    v->stage = stage_index >= 0 && stage_index < NET_MENU_STAGES ? stage_index : 0;
    v->row = 2;   /* on OFFER: A, A offers on the last stage */
}

vs_pick_result vs_pick_input(vs_pick *v, garage_action a) {
    if (!v->open || a == GA_NONE) return VP_NONE;
    if (v->waiting) {
        if (a == GA_CANCEL) { v->waiting = 0; v->open = 0; return VP_CANCEL; }
        return VP_NONE;
    }
    if (a == GA_CANCEL) { v->open = 0; return VP_BACK; }
    if (a == GA_UP) { v->row = (v->row + 2) % 3; return VP_NONE; }
    if (a == GA_DOWN) { v->row = (v->row + 1) % 3; return VP_NONE; }
    const int d = a == GA_LEFT ? -1 : a == GA_RIGHT ? 1 : 0;
    if (d && v->row == 0)   /* past the stages this import lacks */
        for (int k = 0; k < NET_MENU_STAGES; ++k) {
            v->stage = (v->stage + d + NET_MENU_STAGES) % NET_MENU_STAGES;
            if (stage_list_have(g_vs_dir, net_menu_stage_at(v->stage))) break;
        }
    if (d && v->row == 1) v->rules = (v->rules + d + VS_RULES_COUNT) % VS_RULES_COUNT;
    if (a == GA_OK) {
        if (v->row < 2) { v->row = 2; return VP_NONE; }
        v->waiting = 1;
        return VP_OFFER;
    }
    return VP_NONE;
}

void vs_pick_draw(const vs_pick *v, float hud_w) {
    if (!v->open) return;
    if (v->waiting) {
        char what[64];
        SDL_snprintf(what, sizeof what, "VERSUS: %s, %s", net_menu_stage_name(net_menu_stage_at(v->stage)), rules_name(v->rules));
        partner_wait_draw(hud_w, what, "THEY SEE IT AT THE TOP OF MULTIPLAYER.");
        return;
    }
    /* The stage's preview between the title and the rows (owner, 2026-12-02). */
    const float pvw = 320, pvh = 240;
    const float w = 380, h = 132 + pvh, x = hud_w / 2 - w / 2, y = 240 - h / 2;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    acr_hud_text(x + 14, y + 12, "VERSUS YOUR PARTNER", HILITE);
    /* no stage names (owner, 2026-12-03): the preview and its place in the list */
    int have = 0, at = 0;
    for (int i = 0; i < NET_MENU_STAGES; ++i)
        if (stage_list_have(g_vs_dir, net_menu_stage_at(i))) { if (i == v->stage) at = have; ++have; }
    stage_preview_draw(net_menu_stage_at(v->stage), x + w / 2 - pvw / 2, y + 30, pvw, pvh);
    char place[16];
    SDL_snprintf(place, sizeof place, "%d / %d", at + 1, have);
    const char *label[3] = { "STAGE", "TIME LIMIT", "OFFER VERSUS" };
    const char *value[3] = { place, rules_name(v->rules), "" };
    for (int i = 0; i < 3; ++i) {
        const float ry = y + 48 + pvh + i * 18;
        if (i == v->row) ui_select(x + 8, ry - 3, w - 16, 14);
        acr_hud_text(x + 14, ry, label[i], i == v->row ? 0xff : 0xe4, i == v->row ? 0xec : 0xe0, i == v->row ? 0xc8 : 0xd4);
        if (value[i][0]) {
            char t[48];
            SDL_snprintf(t, sizeof t, "< %s >", value[i]);
            acr_hud_text(x + w - 14 - 8.0f * (float)SDL_strlen(t), ry, t, i == v->row ? 0xff : 0xe4, i == v->row ? 0xec : 0xe0, i == v->row ? 0xc8 : 0xd4);
        }
    }
    acr_hud_text(x + 14, y + h - 18, "LEFT/RIGHT: CHANGE   A: OFFER   B: BACK", DIM);
}
