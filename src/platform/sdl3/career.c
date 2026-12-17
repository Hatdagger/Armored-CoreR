/* MISSION > PILOT CAREER (career.h, docs/CAREER.md). */
#include "career.h"
#include "arena.h"
#include "mail.h"
#include "pref_path.h"
#include "ui_style.h"
#include "ui_motion.h"
#include "../../gen1/acr_gen1_career.h"
#include "../../render/acr_render.h"

#include <SDL3/SDL.h>

static acr_career g_c;
static int g_loaded;
static int32_t g_ap = -1, g_ap_max;   /* career_fight_facts */

static void path_of(char *out, size_t size) {
    char *dir = acr_save_path();
    SDL_snprintf(out, size, "%scareer.txt", dir ? dir : "");
    SDL_free(dir);
}

static void load(void) {
    if (g_loaded) return;
    g_loaded = 1;
    acr_career_new(&g_c);
    char path[1200];
    path_of(path, sizeof path);
    size_t size = 0;
    char *text = (char *)SDL_LoadFile(path, &size);
    if (text) { acr_career_read(&g_c, text); SDL_free(text); }
}

static void save(void) {
    enum { BUF = 64 * 1024 };
    char *buf = (char *)SDL_malloc(BUF);
    if (!buf) return;
    const size_t n = acr_career_write(&g_c, buf, BUF);
    char path[1200];
    path_of(path, sizeof path);
    acr_save_file(path, buf, n);
    SDL_free(buf);
}

static uint32_t today(void) {
    SDL_Time t = 0;
    SDL_DateTime d;
    SDL_GetCurrentTime(&t);
    if (!SDL_TimeToDateTime(t, &d, true)) return 0;
    return (uint32_t)(d.year * 10000 + d.month * 100 + d.day);
}

static void upper(char *dst, const char *src, size_t size) {
    SDL_strlcpy(dst, src ? src : "", size);
    for (char *c = dst; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
}

static int off(void) { return SDL_getenv("ACR_NO_CAREER") != NULL; }

static int take_ap_pct(void) {
    const int p = g_ap >= 0 && g_ap_max > 0 ? (int)((int64_t)SDL_max(g_ap, 0) * 100 / g_ap_max) : 101;
    g_ap = -1;
    return p;
}

static void book(acr_career_entry *e, unsigned flags) {
    e->date = today();
    const uint32_t fresh = acr_career_add(&g_c, e, flags);
    SDL_Log("career: booked %s %s (%s): %u sorties, %u kills", e->where, e->what, e->won ? "won" : "lost",
            g_c.sorties[0] + g_c.sorties[1] + g_c.sorties[2], g_c.kills);
    for (int t = 0; t < acr_career_titles(); ++t) {
        if (!(fresh >> t & 1u)) continue;
        char subject[48], body[200];
        SDL_snprintf(subject, sizeof subject, "NEW TITLE: %s", acr_career_title_name(t));
        SDL_snprintf(body, sizeof body, "YOU EARNED THE TITLE %s.\n%s\n\nWEAR IT ON MISSION > PILOT CAREER > TITLES.",
                     acr_career_title_name(t), acr_career_title_about(t));
        mail_system(subject, body);
        SDL_Log("career: new title %s", acr_career_title_name(t));
    }
    acr_career_announced(&g_c, fresh);
    save();
}

void career_fight_facts(int32_t ap, int32_t ap_max) { g_ap = ap; g_ap_max = ap_max; }

void career_mission(const char *id, const char *name, int won, int coop, int kills,
                    int ap_pct, int time_ms, int desert, int bonus) {
    g_ap = -1;
    if (off()) return;
    load();
    acr_career_entry e;
    SDL_zero(e);
    e.kind = ACR_CAREER_MISSION;
    e.won = (uint8_t)(won != 0);
    e.coop = (uint8_t)(coop != 0);
    e.kills = (uint16_t)SDL_clamp(kills, 0, 65535);
    e.ap_pct = (uint8_t)SDL_clamp(ap_pct, 0, 101);
    e.time_ms = time_ms > 0 ? time_ms : 0;
    upper(e.where, id, sizeof e.where);
    upper(e.what, name, sizeof e.what);
    book(&e, (desert ? ACR_CAREER_F_DESERT : 0u) | (bonus && won ? ACR_CAREER_F_BONUS : 0u));
}

void career_arena(const char *arena, const char *foe, int won, int coop, int top_rank) {
    const int ap = take_ap_pct();
    if (off()) return;
    load();
    acr_career_entry e;
    SDL_zero(e);
    e.kind = ACR_CAREER_ARENA;
    e.won = (uint8_t)(won != 0);
    e.coop = (uint8_t)(coop != 0);
    e.kills = (uint16_t)(won != 0);
    e.ap_pct = (uint8_t)ap;
    upper(e.where, arena, sizeof e.where);
    upper(e.what, foe, sizeof e.what);
    book(&e, top_rank && won ? ACR_CAREER_F_TOP_RANK : 0u);
}

void career_rogue(const char *foe, int won, int coop) {
    const int ap = take_ap_pct();
    if (off()) return;
    load();
    acr_career_entry e;
    SDL_zero(e);
    e.kind = ACR_CAREER_ROGUE;
    e.won = (uint8_t)(won != 0);
    e.coop = (uint8_t)(coop != 0);
    e.kills = (uint16_t)(won != 0);
    e.ap_pct = (uint8_t)ap;
    SDL_strlcpy(e.where, "ROGUE ARENA", sizeof e.where);
    upper(e.what, foe && foe[0] ? foe : "RIVAL", sizeof e.what);
    book(&e, 0);
}

void career_grade(const char *id, char grade) {
    if (off() || !id) return;
    load();
    char up[ACR_CAREER_WHERE];
    upper(up, id, sizeof up);
    const uint32_t before = acr_career_earned(&g_c);
    acr_career_grade(&g_c, up, grade);
    const uint32_t fresh = acr_career_earned(&g_c) & ~before & ~g_c.announced;
    if (fresh) {   /* PERFECTIONIST */
        for (int t = 0; t < acr_career_titles(); ++t)
            if (fresh >> t & 1u) {
                char subject[48], body[200];
                SDL_snprintf(subject, sizeof subject, "NEW TITLE: %s", acr_career_title_name(t));
                SDL_snprintf(body, sizeof body, "YOU EARNED THE TITLE %s.\n%s\n\nWEAR IT ON MISSION > PILOT CAREER > TITLES.",
                             acr_career_title_name(t), acr_career_title_about(t));
                mail_system(subject, body);
                g_c.latest = t;
            }
        acr_career_announced(&g_c, fresh);
    }
    save();
}

/* ---- arena season titles (docs/SEASONS.md) ----
 * Listed after the career's own titles on the TITLES page; the one worn is
 * kept by its text in career-season-title.txt beside career.txt. */
#define SEASON_TITLES 24
static char g_st[SEASON_TITLES][64];
static int g_nst;
static char g_st_worn[64];
static int g_st_loaded;

static void st_path(char *out, size_t size) {
    char p[1200];
    path_of(p, sizeof p);
    char *dot = SDL_strrchr(p, '.');
    if (dot) *dot = 0;
    SDL_snprintf(out, size, "%s-season-title.txt", p);
}
static void st_refresh(void) {
    g_nst = arena_season_titles(g_st, SEASON_TITLES);
    if (!g_st_loaded) {
        g_st_loaded = 1;
        char path[1300];
        st_path(path, sizeof path);
        char *t = (char *)SDL_LoadFile(path, NULL);
        if (t) {
            SDL_strlcpy(g_st_worn, t, sizeof g_st_worn);
            for (char *c = g_st_worn; *c; ++c) if (*c == '\n' || *c == '\r') { *c = 0; break; }
            SDL_free(t);
        }
    }
}
static void st_wear(const char *title) {
    SDL_strlcpy(g_st_worn, title ? title : "", sizeof g_st_worn);
    char path[1300];
    st_path(path, sizeof path);
    if (g_st_worn[0]) SDL_SaveFile(path, g_st_worn, SDL_strlen(g_st_worn));
    else SDL_RemovePath(path);
}
/* The season title worn, if it is still one of the titles won; else NULL. */
static const char *st_worn(void) {
    st_refresh();
    if (!g_st_worn[0]) return NULL;
    for (int i = 0; i < g_nst; ++i) if (!SDL_strcmp(g_st[i], g_st_worn)) return g_st[i];
    return NULL;
}

const char *career_title(void) {
    load();
    const char *s = st_worn();
    return s ? s : acr_career_title_name(acr_career_shown_title(&g_c));
}

/* ---- the page ---- */

enum { TAB_RECORD, TAB_LOG, TAB_TITLES, TABS };
static const char *const k_tab[TABS] = { "RECORD", "SORTIE LOG", "TITLES" };
#define LOG_ROWS 12
#define TITLE_ROWS 11

void career_open(career_ui *ui, const char *pilot_name) {
    load();
    SDL_zerop(ui);
    upper(ui->pilot, pilot_name && pilot_name[0] ? pilot_name : "RAVEN", sizeof ui->pilot);
}

static void tell(career_ui *ui, const char *s) { SDL_strlcpy(ui->msg, s, sizeof ui->msg); ui->msg_at = SDL_GetTicks(); }

int career_input(career_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    if (a == GA_CANCEL) return 1;
    if (a == GA_LEFT || a == GA_PREV_TAB) { ui->tab = (ui->tab + TABS - 1) % TABS; ui->cur = ui->top = 0; return 0; }
    if (a == GA_RIGHT || a == GA_NEXT_TAB) { ui->tab = (ui->tab + 1) % TABS; ui->cur = ui->top = 0; return 0; }
    if (ui->tab == TAB_TITLES) st_refresh();
    const int n = ui->tab == TAB_LOG ? g_c.n : ui->tab == TAB_TITLES ? acr_career_titles() + g_nst : 0;
    const int rows = ui->tab == TAB_LOG ? LOG_ROWS : TITLE_ROWS;
    if (n && (a == GA_UP || a == GA_DOWN)) {
        ui->cur = (ui->cur + (a == GA_UP ? n - 1 : 1)) % n;
        if (ui->cur < ui->top) ui->top = ui->cur;
        if (ui->cur >= ui->top + rows) ui->top = ui->cur - rows + 1;
    }
    if (a == GA_OK && ui->tab == TAB_TITLES) {
        const int t = ui->cur;
        if (t >= acr_career_titles()) {   /* an arena season title */
            const char *st = g_st[t - acr_career_titles()];
            if (st_worn() == st) { st_wear(NULL); tell(ui, "SEASON TITLE TAKEN OFF."); }
            else { st_wear(st); tell(ui, "SEASON TITLE WORN."); }
        }
        else if (!(acr_career_earned(&g_c) >> t & 1u)) tell(ui, "NOT EARNED YET.");
        else if (g_c.worn == t && !st_worn()) { g_c.worn = -1; save(); tell(ui, "TITLE: THE LATEST ONE YOU EARN."); }
        else { g_c.worn = t; save(); st_wear(NULL); tell(ui, "TITLE WORN."); }
    }
    return 0;
}

static void text(float x, float y, const char *s, float size, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text_size(x, y, s, size, r, g, b, 255);
}
static void text_right(float right, float y, const char *s, float size, uint8_t r, uint8_t g, uint8_t b) {
    text(right - (float)SDL_strlen(s) * size, y, s, size, r, g, b);
}
static void clock_text(uint32_t ms, char *out, size_t size) {
    const uint32_t s = ms / 1000;
    SDL_snprintf(out, size, "%u:%02u", s / 60, s % 60);
}

/* Screen motion (ui_motion.h): g_mo is the milliseconds since the page opened. */
static int g_mo;
#define UP(x) ((unsigned)ui_motion_count((long)(x), g_mo, 150, 700))   /* the numbers count up */

static void draw_record(float lx, float w) {
    const acr_career *c = &g_c;
    char v[48];
    const int t = acr_career_shown_title(c);
    const char *name = acr_career_title_name(t);
    const float big = 22;
    const float nx = lx + w * 0.5f - (float)SDL_strlen(name) * big * 0.5f;
    ui_motion_text(nx, 98, name, big, 255, 214, 90, g_mo, 40);   /* the title is spelled out */
    if (ui_motion_on() && g_mo >= 600) {   /* and a glint crosses it now and then */
        const float nw = (float)SDL_strlen(name) * big, u = (float)((g_mo - 600) % 3600) / 500.0f;
        if (u < 1.0f) acr_hud_rect(nx + nw * u - 8, 98 + big + 3, 16, 2, 255, 240, 190, (uint8_t)(230.0f * (1.0f - u)), 1);
        acr_hud_rect(nx, 98 + big + 4, nw * ui_motion_ease((float)(g_mo - 300) / 400.0f), 1, 0xc8, 0x9a, 0x4a, 255, 1);
    }
    const uint32_t s_all = c->sorties[0] + c->sorties[1] + c->sorties[2];
    const uint32_t w_all = c->wins[0] + c->wins[1] + c->wins[2];
    if (c->first_date)
        SDL_snprintf(v, sizeof v, "FLYING SINCE %04u-%02u-%02u", c->first_date / 10000, c->first_date / 100 % 100, c->first_date % 100);
    else SDL_strlcpy(v, "NO SORTIES FLOWN YET", sizeof v);
    text(lx + w * 0.5f - (float)SDL_strlen(v) * 5.5f, 128, v, 11, UI_DIM);
    acr_hud_rect(lx + 20, 148, w - 40, 1, 0x5a, 0x57, 0x50, 255, 1);

    char cell[14][2][24];
    int k = 0;
#define CELL(label, ...) do { SDL_strlcpy(cell[k][0], label, 24); SDL_snprintf(cell[k][1], 24, __VA_ARGS__); ++k; } while (0)
    CELL("MISSIONS WON", "%u/%u", UP(c->wins[ACR_CAREER_MISSION]), UP(c->sorties[ACR_CAREER_MISSION]));
    CELL("ARENA WON", "%u/%u", UP(c->wins[ACR_CAREER_ARENA]), UP(c->sorties[ACR_CAREER_ARENA]));
    CELL("ROGUE WON", "%u/%u", UP(c->wins[ACR_CAREER_ROGUE]), UP(c->sorties[ACR_CAREER_ROGUE]));
    CELL("WIN RATE", s_all ? "%u%%" : "-", s_all ? UP(w_all * 100 / s_all) : 0);
    CELL("ENEMIES DOWNED", "%u", UP(c->kills));
    CELL("ACS DOWNED", "%u", UP(c->ac_kills));
    CELL("BEST SORTIE", "%u KILLS", UP(c->best_kills));
    CELL("BEST STREAK", "%u WINS", UP(c->best_streak));
    if (c->fastest_ms) { clock_text(c->fastest_ms, v, sizeof v); CELL("FASTEST WIN", "%s", v); }
    else CELL("FASTEST WIN", "-");
    CELL("MISSION TIME", "%uH %02uM", (unsigned)(c->flown_ms / 3600000u), (unsigned)(c->flown_ms / 60000u % 60u));
    CELL("FLAWLESS WINS", "%u", UP(c->flawless));
    CELL("CO-OP WINS", "%u", UP(c->coop_wins));
    {
        const uint32_t e = acr_career_earned(c);
        int got = 0;
        for (int i = 0; i < acr_career_titles(); ++i) got += (e >> i & 1u) != 0;
        CELL("TITLES", "%d/%d", got, acr_career_titles());
    }
    CELL("S GRADES", "%u", UP(c->s_grades));
#undef CELL
    const float colw = (w - 60) * 0.5f;
    for (int i = 0; i < k; ++i) {
        const float x = lx + 20 + (float)(i % 2) * (colw + 20), y = 164 + (float)(i / 2) * 30;
        const float in = ui_motion_row(g_mo, i / 2);   /* row by row */
        if (in <= 0.0f) continue;
        acr_hud_text_size(x - (1.0f - in) * 14.0f, y, cell[i][0], 11, UI_DIM, (uint8_t)(255.0f * in));
        text_right(x + colw, y, cell[i][1], 12, UI_WHITE);
        acr_hud_rect(x, y + 17, colw * in, 1, 0x5a, 0x57, 0x50, 140, 1);   /* a faint rule draws itself under each */
    }
}

static void draw_log(career_ui *ui, float lx, float w) {
    const float x = lx + 20, fs = 11;
    text(x, 88, "DATE", 10, UI_DIM);
    text(x + 66, 88, "SORTIE", 10, UI_DIM);
    text(x + 262, 88, "RESULT", 10, UI_DIM);
    text_right(x + 352, 88, "KO", 10, UI_DIM);
    text_right(x + 410, 88, "AP", 10, UI_DIM);
    text_right(x + 474, 88, "TIME", 10, UI_DIM);
    text(x + 490, 88, "GR", 10, UI_DIM);
    acr_hud_rect(lx + 20, 102, w - 40, 1, 0x5a, 0x57, 0x50, 255, 1);
    if (!g_c.n) { text(x, 116, "NO SORTIES YET. FLY A MISSION, THE ARENA", 11, UI_DIM); text(x, 136, "OR THE ROGUE ARENA AND IT SHOWS HERE.", 11, UI_DIM); return; }
    char v[48];
    for (int r = 0; r < LOG_ROWS && ui->top + r < g_c.n; ++r) {
        const int i = ui->top + r;
        const acr_career_entry *e = &g_c.log[i];
        const float y = 112 + (float)r * 22;
        const int sel = i == ui->cur;
        if (sel) ui_select(lx + 8, y - 5, w - 16, 21);
        if (g_mo < 40 * r) continue;   /* the log prints line by line */
        if (g_mo < 40 * r + 120) acr_hud_rect(lx + 14, y - 3, w - 28, 17, 0xff, 0xec, 0xc8, (uint8_t)(70 - (g_mo - 40 * r) / 2), 1);
        const uint8_t cr = sel ? 0xff : 0xe4, cg = sel ? 0xec : 0xe0, cb = sel ? 0xc8 : 0xd4;
        if (e->date) { SDL_snprintf(v, sizeof v, "%02u-%02u", e->date / 100 % 100, e->date % 100); text(x, y, v, fs, UI_DIM); }
        if (e->kind == ACR_CAREER_MISSION) SDL_snprintf(v, sizeof v, "%s %s", e->where, e->what);
        else SDL_strlcpy(v, e->what, sizeof v);
        v[17] = 0;
        text(x + 66, y, v, fs, cr, cg, cb);
        if (e->won) text(x + 262, y, "WON", fs, UI_GOOD); else text(x + 262, y, "LOST", fs, UI_BAD);
        SDL_snprintf(v, sizeof v, "%u", e->kills);
        text_right(x + 352, y, v, fs, cr, cg, cb);
        if (e->ap_pct <= 100) { SDL_snprintf(v, sizeof v, "%u%%", e->ap_pct); text_right(x + 410, y, v, fs, cr, cg, cb); }
        if (e->time_ms > 0) { clock_text((uint32_t)e->time_ms, v, sizeof v); text_right(x + 474, y, v, fs, cr, cg, cb); }
        if (e->grade) { const char g[2] = { e->grade, 0 }; text(x + 494, y, g, fs, 255, 214, 90); }
    }
    /* the chosen sortie's details */
    const acr_career_entry *e = &g_c.log[ui->cur < g_c.n ? ui->cur : 0];
    if (e->kind == ACR_CAREER_MISSION) SDL_snprintf(v, sizeof v, "MISSION %s: %.26s", e->where, e->what);
    else SDL_snprintf(v, sizeof v, "%.14s: %.22s", e->where, e->what);
    if (e->coop) SDL_strlcat(v, " (CO-OP)", sizeof v);
    text(x, 390, v, 11, UI_WHITE);
    SDL_snprintf(v, sizeof v, "%d OF %d  (THE NEWEST %d ARE KEPT)", ui->cur + 1, g_c.n, ACR_CAREER_LOG);
    text(x, 410, v, 10, UI_DIM);
}

static void draw_titles(career_ui *ui, float lx, float w) {
    const float x = lx + 20;
    const uint32_t e = acr_career_earned(&g_c);
    st_refresh();
    const char *sworn = st_worn();
    const int base = acr_career_titles(), n = base + g_nst;
    const int shown = sworn ? -1 : acr_career_shown_title(&g_c);
    char v[48];
    for (int r = 0; r < TITLE_ROWS && ui->top + r < n; ++r) {
        const int t = ui->top + r;
        const float y = 92 + (float)r * 26;
        const int sel = t == ui->cur, got = t < base && (e >> t & 1u) != 0;
        if (sel) ui_select(lx + 8, y - 6, w - 16, 24);
        if (g_mo < 40 * r) continue;
        if (g_mo < 40 * r + 120) acr_hud_rect(lx + 14, y - 4, w - 28, 20, 0xff, 0xec, 0xc8, (uint8_t)(70 - (g_mo - 40 * r) / 2), 1);
        if (t >= base) {   /* an arena season title: always earned */
            const char *st = g_st[t - base];
            if (st == sworn) text(x, y, "*", 12, 255, 214, 90);
            if (sel) text(x + 18, y, st, 12, UI_HILITE);
            else text(x + 18, y, st, 12, UI_WHITE);
            text_right(lx + w - 24, y, st == sworn ? "WORN" : "SEASON", 11, UI_GOOD);
            continue;
        }
        if (t == shown && ui_motion_on())   /* the worn title's mark breathes */
            acr_hud_text_size(x, y, "*", 12, 255, 214, 90, (uint8_t)(175 + 80 * SDL_sinf((float)(SDL_GetTicks() % 60000u) * 0.006f)));
        else if (t == shown) text(x, y, "*", 12, 255, 214, 90);
        if (sel) text(x + 18, y, acr_career_title_name(t), 12, UI_HILITE);
        else if (got) text(x + 18, y, acr_career_title_name(t), 12, UI_WHITE);
        else text(x + 18, y, acr_career_title_name(t), 12, UI_DIM);
        if (got) text_right(lx + w - 24, y, t == shown ? "WORN" : "EARNED", 11, UI_GOOD);
        else {
            uint32_t have, need;
            acr_career_title_progress(&g_c, t, &have, &need);
            const float bw = 110, bx = lx + w - 24 - bw - 92;
            acr_hud_rect(bx, y + 2, bw, 8, 0x5a, 0x57, 0x50, 255, 0);
            const float fill = ui_motion_ease((float)(g_mo - 40 * r - 100) / 500.0f);   /* the bars fill, the counts run up */
            if (need) acr_hud_rect(bx + 1, y + 3, (bw - 2) * (float)have / (float)need * fill, 6, 0xc8, 0x9a, 0x4a, 255, 1);
            if (need && have && fill < 1.0f)
                acr_hud_rect(bx + 1 + (bw - 2) * (float)have / (float)need * fill - 1, y + 2, 2, 8, 0xff, 0xec, 0xc8, 255, 1);
            SDL_snprintf(v, sizeof v, "%u/%u", (unsigned)((float)have * fill + 0.5f), need);
            text_right(lx + w - 24, y, v, 11, UI_DIM);
        }
    }
    acr_hud_rect(lx + 20, 384, w - 40, 1, 0x5a, 0x57, 0x50, 255, 1);
    if (ui->cur >= base) {
        text(x, 394, "WON IN AN ARENA SEASON (ARENA > Y: SEASON).", 11, UI_WHITE);
        text(x, 414, g_st[ui->cur - base] == sworn ? "A: STOP WEARING" : "A: WEAR THIS TITLE", 10, UI_WHITE);
        return;
    }
    text(x, 394, acr_career_title_about(ui->cur), 11, UI_WHITE);
    text(x, 414, (e >> ui->cur & 1u) ? (g_c.worn == ui->cur ? "A: STOP WEARING (SHOW THE LATEST)" : "A: WEAR THIS TITLE")
                                     : "NOT EARNED YET.", 10, UI_DIM);
}

void career_draw(career_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f;
    ui_back(hud_w);
    ui_header(hud_w, "MISSION", "PILOT CAREER", ui->pilot);
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    /* the tabs */
    for (int t = 0; t < TABS; ++t) {
        const float tw = w / TABS, tx = lx + tw * (float)t;
        const float cx = tx + tw * 0.5f - (float)SDL_strlen(k_tab[t]) * 6.0f;
        if (t == ui->tab) { ui_select(tx + 8, 54, tw - 16, 22); text(cx, 59, k_tab[t], 12, UI_HILITE); }
        else text(cx, 59, k_tab[t], 12, 0xc8, 0xc4, 0xb8);
    }
    ui_popup(lx + 12, 82, w - 24, UI_BOTTOM - 98);   /* a dark pane: the small grey labels stay readable at 480p */
    static ui_motion s_mo;
    g_mo = ui_motion_ms(&s_mo, ui->tab);   /* each page opens afresh */
    ui_motion_sweep(lx + 13, 83, w - 26, UI_BOTTOM - 100, g_mo);
    if (ui->tab == TAB_RECORD) draw_record(lx, w);
    else if (ui->tab == TAB_LOG) draw_log(ui, lx, w);
    else draw_titles(ui, lx, w);
    const int fresh = ui->msg[0] && SDL_GetTicks() - ui->msg_at < 2500;
    ui_footer(hud_w, ui->tab == TAB_TITLES ? "LEFT/RIGHT PAGE   UP/DOWN CHOOSE   A WEAR   B BACK"
                   : ui->tab == TAB_LOG ? "LEFT/RIGHT PAGE   UP/DOWN SCROLL   B BACK" : "LEFT/RIGHT PAGE   B BACK",
              fresh ? ui->msg : NULL);
}
