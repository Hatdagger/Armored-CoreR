#include "net_menu.h"
#include "ui_style.h"
#include "net_lobby.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../gen1/acr_gen1_ai.h"
#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define BAD UI_BAD
#define GOOD UI_GOOD
#define PANEL_W 460

static const int k_stage[NET_MENU_STAGES] = { 27, 39, 0 };
/* The address picker: characters, then delete and join. */
static const char k_keys[] = "0123456789.:";
#define KEY_DEL  ((int)sizeof k_keys - 1)
#define KEY_JOIN ((int)sizeof k_keys)
#define KEYS     ((int)sizeof k_keys + 1)

enum { ROW_HOST, ROW_HOST_ONLINE, ROW_MODE, ROW_AI, ROW_STAGE, ROW_DELAY, ROW_BRIEF, ROW_ADDRESS, ROW_BACK,
       ROW_FOUND = 100,     /* ROW_FOUND + i: the i-th game found on the network */
       ROW_LOBBY = 200 };   /* ROW_LOBBY + i: the i-th open lobby */
#define ROW_IDS (ROW_BACK + 1 + NET_MENU_FOUND + NET_MENU_LOBBIES)

/* Lobbies shown: fewer when the LAN list shares the screen. */
static int lobbies_shown(const net_menu *m) {
    const int cap = m->kind == NET_KIND_ONLINE ? NET_MENU_LOBBIES : 3;
    return m->lobby_n < cap ? m->lobby_n : cap;
}

/* The rows this screen shows, in order (LAN: no internet rows; ONLINE: no
 * network list or address). Returns how many. */
static int row_list(const net_menu *m, int *ids) {
    int n = 0;
    const int lan = m->kind != NET_KIND_ONLINE, online = m->kind != NET_KIND_LAN;
    if (lan) ids[n++] = ROW_HOST;
    if (online) ids[n++] = ROW_HOST_ONLINE;
    ids[n++] = ROW_MODE; ids[n++] = ROW_AI; ids[n++] = ROW_STAGE; ids[n++] = ROW_DELAY;
    if (lan) for (int i = 0; i < m->found_n; ++i) ids[n++] = ROW_FOUND + i;
    if (online) for (int i = 0; i < lobbies_shown(m); ++i) ids[n++] = ROW_LOBBY + i;
    if (online) ids[n++] = ROW_BRIEF;
    if (lan) ids[n++] = ROW_ADDRESS;
    ids[n++] = ROW_BACK;
    return n;
}
static int rows(const net_menu *m) { int ids[ROW_IDS]; return row_list(m, ids); }
/* The row under the cursor (ROW_...). */
static int cur_row(const net_menu *m) {
    int ids[ROW_IDS];
    const int n = row_list(m, ids);
    return ids[m->row < n ? m->row : n - 1];
}

const char *net_menu_stage_name(int stage) {
    switch (stage) {
    case 27: return "GREEN SILO";
    case 39: return "OCEAN PLATFORM";
    case 0: return "OPEN TEST FLOOR";
    default: return "STAGE";
    }
}

void net_menu_init(net_menu *m) {
    memset(m, 0, sizeof *m);
    m->delay = 1;
    m->ai_preset = ACR_GEN1_AI_BALANCED;
    for (int i = 0; i < NET_MENU_STAGES; ++i) m->stage_ok[i] = 1;
    m->picker = 0;
}

int net_menu_stage(const net_menu *m) { return k_stage[m->stage_pick]; }

void net_menu_say(net_menu *m, const char *text) {
    SDL_strlcpy(m->message, text, sizeof m->message);
    m->message_ms = 4000;
}

int net_menu_typing(const net_menu *m) { return cur_row(m) == ROW_ADDRESS; }

static void add_char(net_menu *m, char c) {
    const size_t n = SDL_strlen(m->address);
    if (n + 1 < sizeof m->address) { m->address[n] = c; m->address[n + 1] = 0; }
}

void net_menu_text(net_menu *m, const char *text) {
    if (!net_menu_typing(m)) return;
    for (const char *t = text; *t; ++t) {
        if (*t == '\b') {
            const size_t n = SDL_strlen(m->address);
            if (n) m->address[n - 1] = 0;
        } else if ((*t >= '0' && *t <= '9') || *t == '.' || *t == ':' || *t == '-' ||
                   (*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z')) {
            add_char(m, *t);
        }
    }
}

static void step_stage(net_menu *m, int d) {
    for (int k = 0; k < NET_MENU_STAGES; ++k) {
        m->stage_pick = (m->stage_pick + d + NET_MENU_STAGES) % NET_MENU_STAGES;
        if (m->stage_ok[m->stage_pick]) return;
    }
}

net_menu_command net_menu_input(net_menu *m, garage_action a, int keyboard, char *join_to, int join_size) {
    const int n = rows(m);
    if (m->row >= n) m->row = n - 1;
    if (a == GA_UP) { m->row = (m->row + n - 1) % n; return NM_NONE; }
    if (a == GA_DOWN) { m->row = (m->row + 1) % n; return NM_NONE; }
    const int r = cur_row(m);
    const int addr_row = r == ROW_ADDRESS;
    if (a == GA_LEFT || a == GA_RIGHT) {
        const int d = a == GA_LEFT ? -1 : 1;
        if (r == ROW_STAGE) step_stage(m, d);
        if (r == ROW_DELAY) m->delay = (m->delay + d + 5) % 5;    /* 0..4 */
        if (r == ROW_MODE) m->coop_ai = (m->coop_ai + d + 4) % 4;
        if (r == ROW_AI) {
            const int k = ACR_GEN1_AI_PRESETS - 1;                     /* BALANCED .. EVASIVE */
            m->ai_preset = (m->ai_preset - 1 + d + k) % k + 1;
        }
        if (addr_row) m->picker = (m->picker + d + KEYS) % KEYS;
        return NM_NONE;
    }
    if (a == GA_CANCEL) {
        if (addr_row && !keyboard && m->address[0]) { net_menu_text(m, "\b"); return NM_NONE; }
        return NM_BACK;
    }
    if (a != GA_OK) return NM_NONE;
    if (r == ROW_HOST) return NM_HOST;
    if (r == ROW_HOST_ONLINE) return NM_HOST_ONLINE;
    if (r == ROW_BRIEF) return NM_JOIN_BRIEF;
    if (r == ROW_STAGE) { step_stage(m, 1); return NM_NONE; }
    if (r == ROW_DELAY) { m->delay = (m->delay + 1) % 5; return NM_NONE; }
    if (r == ROW_MODE) { m->coop_ai = (m->coop_ai + 1) % 4; return NM_NONE; }
    if (r == ROW_AI) { m->ai_preset = m->ai_preset % (ACR_GEN1_AI_PRESETS - 1) + 1; return NM_NONE; }
    if (r >= ROW_FOUND) {
        const int lobby = r >= ROW_LOBBY;
        const net_found *g = lobby ? &m->lobbies[r - ROW_LOBBY] : &m->found[r - ROW_FOUND];
        if (!g->same_build) {   /* another build would fall out of step: both must update */
            char say[120];
            if (g->build > 0 && m->build > 0)
                SDL_snprintf(say, sizeof say, "THAT HOST IS BUILD %d, THIS GAME IS BUILD %d. UPDATE BOTH: SYSTEM > SETTINGS > UPDATES.", g->build, m->build);
            else SDL_strlcpy(say, "THAT HOST RUNS ANOTHER BUILD OF THE GAME. UPDATE BOTH: SYSTEM > SETTINGS > UPDATES.", sizeof say);
            net_menu_say(m, say);
            return NM_NONE;
        }
        if (!g->same_data) {
            net_menu_say(m, "THAT HOST'S GAME DATA IS DIFFERENT: IMPORT THE SAME DISC ON BOTH PCS.");
            return NM_NONE;
        }
        SDL_strlcpy(join_to, g->addr, (size_t)join_size);
        if (lobby) { m->join_lobby = g->id; return NM_JOIN_LOBBY; }
        return NM_JOIN;
    }
    if (addr_row) {
        if (!keyboard && m->picker < KEY_DEL) { add_char(m, k_keys[m->picker]); return NM_NONE; }
        if (!keyboard && m->picker == KEY_DEL) { net_menu_text(m, "\b"); return NM_NONE; }
        if (!m->address[0]) { net_menu_say(m, "TYPE THE HOST'S ADDRESS FIRST (LIKE 192.168.1.20)."); return NM_NONE; }
        SDL_strlcpy(join_to, m->address, (size_t)join_size);
        return NM_JOIN;
    }
    return NM_BACK;
}

static void panel(float x, float y, float w, float h) {
    ui_panel(x, y, w, h);
}

static void row_text(float x, float y, int sel, const char *text) {
    if (sel) {
        ui_select(x - 8, y - 3, PANEL_W - 8, 14);
        acr_hud_text(x, y, text, HILITE);
    } else {
        acr_hud_text(x, y, text, WHITE);
    }
}

void net_menu_draw(net_menu *m, float hud_w, int elapsed_ms) {
    char line[128];
    const float px = hud_w / 2 - PANEL_W / 2, x = px + 12;
    ui_back(hud_w);
    ui_header(hud_w, "VERSUS", m->kind == NET_KIND_LAN ? "LAN" : m->kind == NET_KIND_ONLINE ? "ONLINE" : "NETWORK MATCH", NULL);
    panel(px, 38, PANEL_W, 398);
    {   /* this copy's build: both players need the same one */
        char bl[40];
        if (m->build > 0) SDL_snprintf(bl, sizeof bl, "THIS GAME: BUILD %d", m->build);
        else SDL_strlcpy(bl, "THIS GAME: LOCAL BUILD", sizeof bl);
        acr_hud_text(px + PANEL_W - 12 - 8.0f * (float)SDL_strlen(bl), 38 + 398 - 16, bl, DIM);
    }
    if (m->row >= rows(m)) m->row = rows(m) - 1;
    const int r = cur_row(m);
    const int lan = m->kind != NET_KIND_ONLINE, online = m->kind != NET_KIND_LAN;
    float y = 48;

    acr_hud_text(x, y, "HOST", DIM); y += 14;
    if (lan) { row_text(x, y, r == ROW_HOST, "HOST ON THIS NETWORK (LAN / DIRECT IP)"); y += 18; }
    if (online) { row_text(x, y, r == ROW_HOST_ONLINE, "HOST ONLINE (OPEN LOBBY + BRIEFING)"); y += 18; }
    static const char *const k_mode[4] = { "VS  (YOU AGAINST EACH OTHER)", "CO-OP  (YOU TWO VS 1 AI)", "CO-OP  (YOU TWO VS 2 AI)",
                                           "ROGUE ARENA CO-OP  (YOUR RUN)" };
    const int rogue = m->coop_ai == NET_MODE_ROGUE;
    SDL_snprintf(line, sizeof line, "MODE          < %s >", k_mode[m->coop_ai]);
    row_text(x, y, r == ROW_MODE, line); y += 18;
    SDL_snprintf(line, sizeof line, "AI PILOT      < %s >%s", acr_gen1_ai_preset_name(m->ai_preset),
                 rogue ? "  (NOT USED)" : m->coop_ai ? "" : "  (CO-OP ONLY)");
    row_text(x, y, r == ROW_AI, line); y += 18;
    if (rogue) SDL_snprintf(line, sizeof line, "STAGE         (PICKED IN THE RUN)");
    else SDL_snprintf(line, sizeof line, "STAGE         < %s >", net_menu_stage_name(net_menu_stage(m)));
    row_text(x, y, r == ROW_STAGE, line); y += 18;
    SDL_snprintf(line, sizeof line, "INPUT DELAY   < %d >  %s", m->delay,
                 m->delay == 0 ? "(INSTANT, MORE FIXES)" : m->delay == 1 ? "(DEFAULT)" : "(STEADIER, MORE LAG)");
    row_text(x, y, r == ROW_DELAY, line); y += 30;

    if (lan) {
    acr_hud_text(x, y, "JOIN: GAMES ON YOUR NETWORK", DIM); y += 14;
    if (!m->found_n) { acr_hud_text(x, y, "LOOKING...  (NONE YET: HOST ON THE OTHER PC FIRST)", DIM); y += 18; }
    for (int i = 0; i < m->found_n; ++i) {
        const net_found *g = &m->found[i];
        SDL_snprintf(line, sizeof line, "%-12.12s %-21s %s%s", g->name[0] ? g->name : "AC", g->this_pc ? "THIS PC" : g->addr,
                     !g->same_build ? "DIFFERENT BUILD" : !g->same_data ? "DIFFERENT DATA" : g->rogue ? "ROGUE ARENA" : net_menu_stage_name(g->stage),
                     !g->same_build || !g->same_data ? "" : g->rogue || g->coop_ai ? "  CO-OP" : "");
        row_text(x, y, r == ROW_FOUND + i, line);
        if (!g->same_build && r != ROW_FOUND + i) acr_hud_text(x + 8 * 35, y, "DIFFERENT BUILD", BAD);
        else if (!g->same_data && r != ROW_FOUND + i) acr_hud_text(x + 8 * 35, y, "DIFFERENT DATA", BAD);
        y += 18;
    }
    y += 12;

    }
    if (online) {
    acr_hud_text(x, y, "JOIN OVER THE INTERNET: OPEN LOBBIES", DIM); y += 14;
    if (!lobbies_shown(m)) {
        const char *why = m->lobby_state == LOBBY_NO_RELAY ? "NO LOBBY SERVER IN THIS BUILD: USE A BRIEFING."
                        : m->lobby_state == LOBBY_UNREACHABLE ? "COULDN'T REACH THE LOBBY SERVER (TRYING AGAIN)."
                        : m->lobby_state == LOBBY_LOADING ? "LOOKING..."
                        : "NONE OPEN RIGHT NOW: HOST ONLINE TO OPEN ONE.";
        if (m->lobby_state == LOBBY_UNREACHABLE) acr_hud_text(x, y, why, BAD);
        else acr_hud_text(x, y, why, DIM);
        y += 18;
    }
    for (int i = 0; i < lobbies_shown(m); ++i) {
        const net_found *g = &m->lobbies[i];
        const int sel = r == ROW_LOBBY + i, bad = !g->same_build || !g->same_data;
        SDL_snprintf(line, sizeof line, "%-12.12s %-12.12s %s%s", g->name[0] ? g->name : "AC", g->pilot[0] ? g->pilot : "RAVEN",
                     !g->same_build ? "DIFFERENT BUILD" : !g->same_data ? "DIFFERENT DATA" : g->rogue ? "ROGUE ARENA" : net_menu_stage_name(g->stage),
                     bad ? "" : g->rogue || g->coop_ai ? "  CO-OP" : "");
        row_text(x, y, sel, line);
        if (bad && !sel) acr_hud_text(x + 8 * 26, y, !g->same_build ? "DIFFERENT BUILD" : "DIFFERENT DATA", BAD);
        y += 18;
    }
    row_text(x, y, r == ROW_BRIEF, "JOIN WITH A MISSION BRIEFING"); y += 18;
    y += 8;
    }
    const int addr_sel = r == ROW_ADDRESS;
    if (lan) {
    acr_hud_text(x, y, "JOIN BY ADDRESS (DIRECT IP, OR NOT LISTED)", DIM); y += 14;
    
    const int blink = (SDL_GetTicks() / 400) % 2;
    SDL_snprintf(line, sizeof line, "ADDRESS  %s%s", m->address, addr_sel && blink ? "_" : "");
    row_text(x, y, addr_sel, line); y += 18;
    if (addr_sel) {
        /* The picker, for controllers. */
        float kx = x + 72;
        for (int k = 0; k < KEYS; ++k) {
            const char *label = k == KEY_DEL ? "DEL" : k == KEY_JOIN ? "JOIN" : NULL;
            char one[2] = { k < KEY_DEL ? k_keys[k] : 0, 0 };
            const char *t = label ? label : one;
            const float w = (float)SDL_strlen(t) * 8 + 6;
            if (k == m->picker) ui_select(kx - 3, y - 3, w, 14);
            acr_hud_text(kx, y, t, k == m->picker ? 0xff : 0xe4, k == m->picker ? 0xec : 0xe0, k == m->picker ? 0xc8 : 0xd4);
            kx += w + 4;
        }
        y += 18;
    }
    y += 12;
    }
    row_text(x, y, r == ROW_BACK, "BACK TO THE HANGAR");

    if (m->message_ms > 0) m->message_ms -= elapsed_ms;
    ui_footer(hud_w, addr_sel ? "LEFT/RIGHT, A PICK   B DELETE   KEYBOARD: TYPE, ENTER"
                              : "A SELECT   LEFT/RIGHT CHANGE   B BACK", m->message_ms > 0 ? m->message : NULL);
}

void net_menu_draw_status(float hud_w, const char *title, const char *text) {
    const float px = hud_w / 2 - PANEL_W / 2;
    ui_back(hud_w);
    ui_header(hud_w, "VERSUS", title, NULL);
    panel(px, 38, PANEL_W, 398);
    float y = 50;
    const int wrap = (PANEL_W - 24) / 8;
    for (const char *p = text; *p;) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        int more = 0;
        if (n > (size_t)wrap) {            /* wrap at the last space that fits */
            size_t cut = (size_t)wrap;
            while (cut > 0 && p[cut] != ' ') --cut;
            n = cut ? cut : (size_t)wrap;
            more = 1;
        }
        char line[96];
        SDL_snprintf(line, sizeof line, "%.*s", (int)(n < 95 ? n : 95), p);
        acr_hud_text(px + 12, y, line, WHITE);
        y += 14;
        if (more) { p += n; while (*p == ' ') ++p; continue; }
        if (!nl) break;
        p = nl + 1;
    }
}
