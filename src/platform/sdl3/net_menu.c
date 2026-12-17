#include "net_menu.h"
#include "ui_style.h"
#include "net_lobby.h"
#include "stage_list.h"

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

/* The versus list (stage_list.c); the open test floor (0) stays last: the menu falls back to it. */
#define k_stage stage_list_versus
/* The address picker: characters, then delete and join. */
static const char k_keys[] = "0123456789.:";
#define KEY_DEL  ((int)sizeof k_keys - 1)
#define KEY_JOIN ((int)sizeof k_keys)
#define KEYS     ((int)sizeof k_keys + 1)

/* Rows per tab. */
enum { ROW_LIST = 0,          /* LOBBIES: ROW_LIST + i, the i-th merged entry */
       ROW_SHOW_LAN = 100, ROW_SHOW_LIST, ROW_SHOW_CODE, ROW_DELAY, ROW_START,   /* HOST */
       ROW_BIG_MODE, ROW_BIG_ACS, ROW_BIG_TEAMS, ROW_BIG_STAGE, ROW_BIG_START, ROW_BIG_FOE,   /* HOST: a big match */
       ROW_QUICK_VS = 50, ROW_QUICK_COOP,                                          /* LOBBIES: QUICK MATCH */
       ROW_ADDRESS = 200, ROW_BRIEF, ROW_BIG_JOIN,                                /* JOIN */
       ROW_BACK = 300 };
#define ROW_IDS (NET_MENU_LIST + 8)

static int row_list(const net_menu *m, int *ids) {
    int n = 0;
    if (m->tab == NET_TAB_LOBBIES) {
        for (int i = 0; i < m->list_n; ++i) ids[n++] = ROW_LIST + i;
        ids[n++] = ROW_QUICK_VS; ids[n++] = ROW_QUICK_COOP;
    } else if (m->tab == NET_TAB_HOST) {
        ids[n++] = ROW_SHOW_LAN; ids[n++] = ROW_SHOW_LIST; ids[n++] = ROW_SHOW_CODE;
        ids[n++] = ROW_DELAY; ids[n++] = ROW_START;
        ids[n++] = ROW_BIG_MODE; ids[n++] = ROW_BIG_ACS;
        if (!m->big_mode) { ids[n++] = ROW_BIG_TEAMS; ids[n++] = ROW_BIG_STAGE; }   /* a mission has its own */
        else if (net_menu_big_arena(m)) { ids[n++] = ROW_BIG_FOE; ids[n++] = ROW_BIG_STAGE; }   /* co-op Arena */
        ids[n++] = ROW_BIG_START;
    } else {
        ids[n++] = ROW_ADDRESS; ids[n++] = ROW_BIG_JOIN; ids[n++] = ROW_BRIEF;
    }
    ids[n++] = ROW_BACK;
    return n;
}
static int rows(const net_menu *m) { int ids[ROW_IDS]; return row_list(m, ids); }
static int cur_row(const net_menu *m) {
    int ids[ROW_IDS];
    const int n = row_list(m, ids);
    return ids[m->row < n ? m->row : n - 1];
}

static int same_host(const net_found *a, const net_found *b) {
    if (a->addr[0] && SDL_strcmp(a->addr, b->addr) == 0) return 1;
    return a->name[0] && SDL_strcmp(a->name, b->name) == 0 && a->pilot[0] && SDL_strcmp(a->pilot, b->pilot) == 0;
}

void net_menu_merge(net_menu *m) {
    int n = 0;
    for (int i = 0; i < m->found_n && n < NET_MENU_LIST; ++i) { m->list[n] = m->found[i]; m->list_lan[n++] = 1; }
    for (int i = 0; i < m->lobby_n && n < NET_MENU_LIST; ++i) {
        int dup = 0;
        for (int k = 0; k < m->found_n; ++k) if (same_host(&m->lobbies[i], &m->found[k])) dup = 1;
        if (dup) continue;
        m->list[n] = m->lobbies[i]; m->list_lan[n++] = 0;
    }
    m->list_n = n;
}

int net_menu_host_online(const net_menu *m) { return m->host_list || m->host_code; }

const char *net_menu_stage_name(int stage) { return stage_list_name(stage); }

void net_menu_init(net_menu *m) {
    memset(m, 0, sizeof *m);
    m->delay = 1;
    m->host_lan = m->host_list = m->host_code = 1;
    m->ai_preset = ACR_GEN1_AI_BALANCED;
    m->big_acs = 8;
    m->big_teams = 2;
    for (int i = 0; i < NET_MENU_STAGES; ++i) m->stage_ok[i] = 1;
    m->picker = 0;
}

int net_menu_stage(const net_menu *m) { return k_stage[m->stage_pick]; }
int net_menu_stage_at(int i) { return k_stage[i >= 0 && i < NET_MENU_STAGES ? i : 0]; }

void net_menu_say(net_menu *m, const char *text) {
    SDL_strlcpy(m->message, text, sizeof m->message);
    m->message_ms = 4000;
}

int net_menu_big_arena(const net_menu *m) {
    return m->big_mode > 0 && m->big_mode <= m->big_missions && !strcmp(m->big_mission_id[m->big_mode - 1], NET_MENU_ARENA_ID);
}

static int big_max(const net_menu *m) {
    return !m->big_mode ? 16 : m->big_mission_vs[m->big_mode - 1] ? NET_MENU_VS_MAX : NET_MENU_COOP_MAX;
}
void net_menu_big_fit(net_menu *m) {
    if (m->big_mode > m->big_missions) m->big_mode = 0;
    if (m->big_acs > big_max(m)) m->big_acs = big_max(m);
    if (m->big_foe >= m->big_foes) m->big_foe = 0;
}

int net_menu_typing(const net_menu *m) { return m->tab == NET_TAB_JOIN && cur_row(m) == ROW_ADDRESS; }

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


net_menu_command net_menu_input(net_menu *m, garage_action a, int keyboard, char *join_to, int join_size) {
    if (a == GA_PREV_TAB || a == GA_NEXT_TAB) {
        m->tab = (m->tab + (a == GA_PREV_TAB ? NET_TABS - 1 : 1)) % NET_TABS;
        m->row = 0;
        return NM_NONE;
    }
    const int n = rows(m);
    if (m->row >= n) m->row = n - 1;
    if (a == GA_UP) { m->row = (m->row + n - 1) % n; return NM_NONE; }
    if (a == GA_DOWN) { m->row = (m->row + 1) % n; return NM_NONE; }
    const int r = cur_row(m);
    const int addr_row = r == ROW_ADDRESS;
    if (a == GA_LEFT || a == GA_RIGHT) {
        const int d = a == GA_LEFT ? -1 : 1;
        if (r == ROW_DELAY) m->delay = (m->delay + d + 5) % 5;    /* 0..4 */
        if (r == ROW_SHOW_LAN) m->host_lan = !m->host_lan;
        if (r == ROW_SHOW_LIST) m->host_list = !m->host_list;
        if (r == ROW_SHOW_CODE) m->host_code = !m->host_code;
        if (r == ROW_BIG_MODE) m->big_mode = (m->big_mode + d + m->big_missions + 1) % (m->big_missions + 1);
        if (r == ROW_BIG_ACS) m->big_acs = 2 + (m->big_acs - 2 + d + big_max(m) - 1) % (big_max(m) - 1);   /* 2..the most */
        if (r == ROW_BIG_MODE || r == ROW_BIG_ACS) net_menu_big_fit(m);
        if (r == ROW_BIG_FOE && m->big_foes > 0) m->big_foe = (m->big_foe + d + m->big_foes) % m->big_foes;
        if (r == ROW_BIG_TEAMS) m->big_teams = 2 + (m->big_teams - 2 + d + 15) % 15;  /* 2..16 */
        if (r == ROW_BIG_STAGE)
            for (int i = 0; i < NET_MENU_STAGES; ++i) {                           /* the next stage this import has */
                m->stage_pick = (m->stage_pick + d + NET_MENU_STAGES) % NET_MENU_STAGES;
                if (m->stage_ok[m->stage_pick]) break;
            }
        if (addr_row) m->picker = (m->picker + d + KEYS) % KEYS;
        return NM_NONE;
    }
    if (a == GA_CANCEL) {
        if (addr_row && !keyboard && m->address[0]) { net_menu_text(m, "\b"); return NM_NONE; }
        return NM_BACK;
    }
    if (a != GA_OK) return NM_NONE;
    if (r == ROW_BACK) return NM_BACK;
    if (r == ROW_SHOW_LAN) { m->host_lan = !m->host_lan; return NM_NONE; }
    if (r == ROW_SHOW_LIST) { m->host_list = !m->host_list; return NM_NONE; }
    if (r == ROW_SHOW_CODE) { m->host_code = !m->host_code; return NM_NONE; }
    if (r == ROW_DELAY) { m->delay = (m->delay + 1) % 5; return NM_NONE; }
    if (r == ROW_START) return net_menu_host_online(m) ? NM_HOST_ONLINE : NM_HOST;
    if (r == ROW_BRIEF) return NM_JOIN_BRIEF;
    if (r == ROW_QUICK_VS || r == ROW_QUICK_COOP) { m->quick = r == ROW_QUICK_COOP ? 2 : 1; return NM_QUICK; }
    if (r == ROW_BIG_MODE) return net_menu_input(m, GA_RIGHT, keyboard, join_to, join_size);
    if (r == ROW_BIG_ACS) { m->big_acs = m->big_acs >= big_max(m) ? 2 : m->big_acs + 1; return NM_NONE; }
    if (r == ROW_BIG_TEAMS) { m->big_teams = m->big_teams >= 16 ? 2 : m->big_teams + 1; return NM_NONE; }
    if (r == ROW_BIG_STAGE) return net_menu_input(m, GA_RIGHT, keyboard, join_to, join_size);
    if (r == ROW_BIG_START) return NM_PARTY_HOST;
    if (r == ROW_BIG_JOIN) {
        if (!m->address[0]) { net_menu_say(m, "TYPE THE HOST'S ADDRESS ABOVE FIRST (LIKE 192.168.1.20)."); return NM_NONE; }
        SDL_strlcpy(join_to, m->address, (size_t)join_size);
        return NM_PARTY_JOIN;
    }
    if (r >= ROW_LIST && r < ROW_LIST + m->list_n) {
        const net_found *g = &m->list[r - ROW_LIST];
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
        if (!m->list_lan[r - ROW_LIST]) { m->join_lobby = g->id; m->quick = g->quick; return NM_JOIN_LOBBY; }
        return NM_JOIN;
    }
    if (addr_row) {
        if (!keyboard && m->picker < KEY_DEL) { add_char(m, k_keys[m->picker]); return NM_NONE; }
        if (!keyboard && m->picker == KEY_DEL) { net_menu_text(m, "\b"); return NM_NONE; }
        if (!m->address[0]) { net_menu_say(m, "TYPE THE HOST'S ADDRESS FIRST (LIKE 192.168.1.20)."); return NM_NONE; }
        SDL_strlcpy(join_to, m->address, (size_t)join_size);
        return NM_JOIN;
    }
    return NM_NONE;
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

/* A tab like ASSEMBLY's (garage.c tab_pad): the chosen one a bright solid
 * block with dark text and a glow; the others outlined. Returns its width. */
static float net_tab(float x, float y, const char *t, int on) {
    const float sz = on ? 13 : 12, pad = 16, h = 26;
    const float w = (float)SDL_strlen(t) * sz + 2 * pad;
    if (on) {
        acr_hud_rect(x - 3, y - 3, w + 6, h + 6, 0x7c, 0xe0, 0x8a, 60, 1);
        acr_hud_rect(x, y, w, h, 0x7c, 0xe0, 0x8a, 255, 1);
        acr_hud_text_size(x + pad, y + (h - sz) * 0.5f, t, sz, 0x04, 0x1a, 0x07, 255);
    } else {
        acr_hud_rect(x, y, w, h, 0x6a, 0x70, 0x6a, 255, 0);
        acr_hud_rect(x + 1, y + 1, w - 2, h - 2, 0x6a, 0x70, 0x6a, 255, 0);
        acr_hud_text_size(x + pad, y + (h - sz) * 0.5f, t, sz, 0x9a, 0xb0, 0x9a, 255);
    }
    return w;
}

static const char *found_what(const net_found *g) {
    return !g->same_build ? "DIFFERENT BUILD" : !g->same_data ? "DIFFERENT DATA" : "";
}

void net_menu_draw(net_menu *m, float hud_w, int elapsed_ms) {
    char line[128];
    const float px = hud_w / 2 - PANEL_W / 2, x = px + 12;
    ui_back(hud_w);
    ui_header(hud_w, "MULTIPLAYER", "NETWORK", NULL);
    {   /* the tabs, as on ASSEMBLY */
        static const char *const k_tab[NET_TABS] = { "LOBBIES", "HOST", "JOIN" };
        float tx = px;
        for (int t = 0; t < NET_TABS; ++t) tx += net_tab(tx, 46, k_tab[t], t == m->tab) + 8;
        acr_hud_text(px + PANEL_W - 8 * 7, 55, "L1/R1", DIM);
    }
    const float top = 80;
    panel(px, top, PANEL_W, 356);
    {   /* this copy's build: both players need the same one */
        char bl[40];
        if (m->build > 0) SDL_snprintf(bl, sizeof bl, "THIS GAME: BUILD %d", m->build);
        else SDL_strlcpy(bl, "THIS GAME: LOCAL BUILD", sizeof bl);
        acr_hud_text(px + PANEL_W - 12 - 8.0f * (float)SDL_strlen(bl), top + 356 - 16, bl, DIM);
    }
    if (m->row >= rows(m)) m->row = rows(m) - 1;
    const int r = cur_row(m);
    float y = top + 10;
    int addr_sel = 0;

    if (m->tab == NET_TAB_LOBBIES) {
        acr_hud_text(x, y, "GAMES TO JOIN  (LAN FIRST)", DIM); y += 16;
        if (!m->list_n) { acr_hud_text(x, y, "LOOKING...  NONE YET: HOST ONE, OR QUICK MATCH BELOW.", DIM); y += 18; }
        for (int i = 0; i < m->list_n; ++i) {
            const net_found *g = &m->list[i];
            const int sel = r == ROW_LIST + i, bad = !g->same_build || !g->same_data;
            SDL_snprintf(line, sizeof line, "%-6s %-12.12s %-12.12s %s", m->list_lan[i] ? "LAN" : g->quick ? "QUICK" : "ONLINE",
                         g->name[0] ? g->name : "AC", g->pilot[0] ? g->pilot : (g->this_pc ? "THIS PC" : "RAVEN"),
                         bad && sel ? found_what(g) : "");
            row_text(x, y, sel, line);
            if (bad && !sel) acr_hud_text(x + 8 * 33, y, found_what(g), BAD);
            y += 18;
        }
        y += 8;
        /* QUICK MATCH (quick_match.h): someone online, else an AI after the wait */
        acr_hud_text(x, y, "QUICK MATCH  (NOBODY IN 30 S? AN AI STEPS IN)", DIM); y += 16;
        row_text(x, y, r == ROW_QUICK_VS, "QUICK MATCH: VERSUS"); y += 18;
        row_text(x, y, r == ROW_QUICK_COOP, "QUICK MATCH: CO-OP  (2 OF YOU VS 2 AI)"); y += 22;
        if (m->lobby_state == LOBBY_UNREACHABLE) { acr_hud_text(x, y, "RELAY OFFLINE: ONLY LAN GAMES SHOWN.", BAD); y += 18; }
        else if (m->lobby_state == LOBBY_NO_RELAY) { acr_hud_text(x, y, "NO LOBBY SERVER IN THIS BUILD: LAN ONLY.", DIM); y += 18; }
    } else if (m->tab == NET_TAB_HOST) {
        acr_hud_text(x, y, "HOW PEOPLE CAN FIND YOU", DIM); y += 16;
        SDL_snprintf(line, sizeof line, "SHOW ON LAN          < %s >", m->host_lan ? "ON" : "OFF");
        row_text(x, y, r == ROW_SHOW_LAN, line); y += 18;
        SDL_snprintf(line, sizeof line, "PUBLIC ONLINE LIST   < %s >", m->host_list ? "ON" : "OFF");
        row_text(x, y, r == ROW_SHOW_LIST, line); y += 18;
        SDL_snprintf(line, sizeof line, "BRIEFING CODE        < %s >", m->host_code ? "ON" : "OFF");
        row_text(x, y, r == ROW_SHOW_CODE, line); y += 18;
        acr_hud_text(x, y, "DIRECT IP ALWAYS WORKS (YOUR ADDRESS SHOWS ONCE HOSTING).", DIM); y += 14;
        if (!m->host_lan && !m->host_list) acr_hud_text(x, y, "PRIVATE: NOT LISTED; CODE OR IP ONLY.", GOOD);
        y += 22;
        SDL_snprintf(line, sizeof line, "INPUT DELAY          < %d >  %s", m->delay,
                     m->delay == 0 ? "(INSTANT)" : m->delay == 1 ? "(DEFAULT)" : "(STEADIER)");
        row_text(x, y, r == ROW_DELAY, line); y += 26;
        row_text(x, y, r == ROW_START, "START HOSTING"); y += 18;
        acr_hud_text(x, y, "NO GAME TYPE HERE: PICK WHAT TO PLAY IN THE HUB.", DIM); y += 22;
        acr_hud_text(x, y, "BIG MATCH  (UP TO 16 PCS, DIRECT IP, PORT 7779)", DIM); y += 16;
        net_menu_big_fit(m);
        const int arena_ = net_menu_big_arena(m);
        if (arena_) SDL_snprintf(line, sizeof line, "MODE                 < CO-OP ARENA >");
        else if (m->big_mode) SDL_snprintf(line, sizeof line, "MODE                 < %s %s %.16s >",
                                      m->big_mission_vs[m->big_mode - 1] ? "VS" : "CO-OP", m->big_mission_id[m->big_mode - 1],
                                      m->big_mission_name[m->big_mode - 1]);
        else SDL_snprintf(line, sizeof line, "MODE                 < VERSUS >");
        row_text(x, y, r == ROW_BIG_MODE, line); y += 18;
        if (m->big_mode && m->big_mission_vs[m->big_mode - 1])
            SDL_snprintf(line, sizeof line, "PLAYERS              < %d >  (2 SIDES, UP TO %d)", m->big_acs, NET_MENU_VS_MAX);
        else if (arena_) SDL_snprintf(line, sizeof line, "PLAYERS              < %d >  (AS MANY FOES)", m->big_acs);
        else if (m->big_mode) SDL_snprintf(line, sizeof line, "PLAYERS              < %d >  (CO-OP, UP TO %d)", m->big_acs, NET_MENU_COOP_MAX);
        else SDL_snprintf(line, sizeof line, "ACS                  < %d >  (AI FILLS EMPTY SEATS)", m->big_acs);
        row_text(x, y, r == ROW_BIG_ACS, line); y += 18;
        if (arena_) {
            SDL_snprintf(line, sizeof line, "FOE                  < %.30s >", m->big_foes ? m->big_foe_label : "NO ARENA DATA");
            row_text(x, y, r == ROW_BIG_FOE, line); y += 18;
            SDL_snprintf(line, sizeof line, "STAGE                < %s >", net_menu_stage_name(net_menu_stage(m)));
            row_text(x, y, r == ROW_BIG_STAGE, line); y += 18;
        }
        if (!m->big_mode) {
            if (m->big_teams >= 16) SDL_snprintf(line, sizeof line, "TEAMS                < FREE-FOR-ALL >");
            else SDL_snprintf(line, sizeof line, "TEAMS                < %d >", m->big_teams);
            row_text(x, y, r == ROW_BIG_TEAMS, line); y += 18;
            SDL_snprintf(line, sizeof line, "STAGE                < %s >", net_menu_stage_name(net_menu_stage(m)));
            row_text(x, y, r == ROW_BIG_STAGE, line); y += 18;
        }
        row_text(x, y, r == ROW_BIG_START, "HOST A BIG MATCH"); y += 18;
    } else {
        addr_sel = r == ROW_ADDRESS;
        acr_hud_text(x, y, "DIRECT IP", DIM); y += 16;
        const int blink = (SDL_GetTicks() / 400) % 2;
        SDL_snprintf(line, sizeof line, "ADDRESS  %s%s", m->address, addr_sel && blink ? "_" : "");
        row_text(x, y, addr_sel, line); y += 18;
        if (addr_sel) {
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
        row_text(x, y, r == ROW_BIG_JOIN, "JOIN A BIG MATCH AT THIS ADDRESS"); y += 18;
        y += 12;
        acr_hud_text(x, y, "OVER THE INTERNET", DIM); y += 16;
        row_text(x, y, r == ROW_BRIEF, "ENTER A BRIEFING CODE"); y += 18;
    }
    y += 12;
    row_text(x, y, r == ROW_BACK, "BACK TO THE HANGAR");

    if (m->message_ms > 0) m->message_ms -= elapsed_ms;
    ui_footer(hud_w, addr_sel ? "LEFT/RIGHT, A PICK   B DELETE   L1/R1 TABS   KEYBOARD: TYPE, ENTER"
                              : "A SELECT   LEFT/RIGHT CHANGE   L1/R1 TABS   B BACK", m->message_ms > 0 ? m->message : NULL);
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
