/* MAIL: the hub's inbox and the update mail (mail.h). */
#include "mail.h"
#include "ui_style.h"
#include "sfx.h"
#include "../../render/acr_render.h"

#include <SDL3/SDL.h>
#include <math.h>

/* The changelog built into this build (CMake writes it from
 * docs/CHANGELOG.md): { date, title } per "## " heading, newest first. */
static const char *const k_changes[][2] = {
#include "acr_changelog.inc"
};
#define CHANGES ((int)SDL_arraysize(k_changes))

#define MAIL_MAX 40
#define SUBJECT_MAX 48
#define BODY_MAX 2400
typedef struct mail { int read; char date[16], from[24], subject[SUBJECT_MAX], body[BODY_MAX]; } mail;
static mail g_mail[MAIL_MAX];   /* newest first */
static int g_count;
static char g_seen[160];        /* the newest changelog heading the last build had */
static void save(void);
#define save_later() save()
static int g_notice;            /* NEW MAIL waiting for A */
static char g_notice_from[48];  /* "" = RAVEN NET (not saved: a game's notice lasts until A or quit) */
static const mail_game *g_game; /* a game's mail in the save (above ours), NULL none */

void mail_set_game(const mail_game *g) { g_game = g; }
static int game_n(void) { return g_game && g_game->count ? g_game->count() : 0; }
static int rows_n(void) { return game_n() + g_count; }
/* Row r of the inbox: game mails first. */
typedef struct row_view { const char *date, *from, *subject, *body; int read, game; } row_view;
static row_view row(int r) {
    row_view v = { "", "", "", "", 1, 0 };
    const int gn = game_n();
    if (r < gn) { g_game->get(r, &v.from, &v.subject, &v.body, &v.read); v.date = "MoA"; v.game = 1; }
    else if (r - gn < g_count) {
        const mail *m = &g_mail[r - gn];
        v.date = m->date; v.from = m->from; v.subject = m->subject; v.body = m->body; v.read = m->read;
    }
    return v;
}
static void mark_read(int r) {
    const int gn = game_n();
    if (r < gn) { if (g_game->mark_read) g_game->mark_read(r); }
    else if (r - gn < g_count && !g_mail[r - gn].read) { g_mail[r - gn].read = 1; save_later(); }
}
static uint64_t g_notice_at;

static void path_of(char *out, size_t size) {
    char *pref = SDL_GetPrefPath("Hatdagger", "Armored-CoreR");
    SDL_snprintf(out, size, "%smail.txt", pref ? pref : "");
    SDL_free(pref);
}

/* One field per line; a mail's body keeps its line breaks as "\n". */
static void put_escaped(SDL_IOStream *io, const char *s) {
    for (; *s; ++s) {
        if (*s == '\n') SDL_WriteIO(io, "\\n", 2);
        else if (*s == '\\') SDL_WriteIO(io, "\\\\", 2);
        else SDL_WriteIO(io, s, 1);
    }
    SDL_WriteIO(io, "\n", 1);
}
static void unescape(char *s) {
    char *o = s;
    for (; *s; ++s) {
        if (*s == '\\' && s[1] == 'n') { *o++ = '\n'; ++s; }
        else if (*s == '\\' && s[1] == '\\') { *o++ = '\\'; ++s; }
        else *o++ = *s;
    }
    *o = 0;
}

static void save(void) {
    char path[512];
    path_of(path, sizeof path);
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) return;
    SDL_IOprintf(io, "notice\n%d\nseen\n", g_notice);
    put_escaped(io, g_seen);
    for (int i = 0; i < g_count; ++i) {
        SDL_IOprintf(io, "mail\n%d\n", g_mail[i].read);
        put_escaped(io, g_mail[i].date);
        put_escaped(io, g_mail[i].from);
        put_escaped(io, g_mail[i].subject);
        put_escaped(io, g_mail[i].body);
    }
    SDL_CloseIO(io);
}

static char *next_line(char **p) {
    char *s = *p;
    if (!s || !*s) return NULL;
    char *e = SDL_strchr(s, '\n');
    if (e) { *e = 0; *p = e + 1; } else *p = s + SDL_strlen(s);
    size_t n = SDL_strlen(s);
    if (n && s[n - 1] == '\r') s[n - 1] = 0;
    return s;
}

static int load(void) {
    char path[512];
    path_of(path, sizeof path);
    size_t size = 0;
    char *text = (char *)SDL_LoadFile(path, &size);
    if (!text) return 0;
    char *p = text, *l;
    while ((l = next_line(&p)) != NULL) {
        if (!SDL_strcmp(l, "notice")) {
            char *v = next_line(&p);
            if (v) g_notice = SDL_atoi(v) != 0;
        } else if (!SDL_strcmp(l, "seen")) {
            char *v = next_line(&p);
            if (v) { unescape(v); SDL_strlcpy(g_seen, v, sizeof g_seen); }
        } else if (!SDL_strcmp(l, "mail") && g_count < MAIL_MAX) {
            mail *m = &g_mail[g_count];
            char *f[5];
            int ok = 1;
            for (int i = 0; i < 5; ++i) if (!(f[i] = next_line(&p))) ok = 0;
            if (!ok) break;
            m->read = SDL_atoi(f[0]);
            unescape(f[1]); SDL_strlcpy(m->date, f[1], sizeof m->date);
            unescape(f[2]); SDL_strlcpy(m->from, f[2], sizeof m->from);
            unescape(f[3]); SDL_strlcpy(m->subject, f[3], sizeof m->subject);
            unescape(f[4]); SDL_strlcpy(m->body, f[4], sizeof m->body);
            ++g_count;
        }
    }
    SDL_free(text);
    return 1;
}

static void add_mail(const char *date, const char *from, const char *subject, const char *body) {
    if (g_count == MAIL_MAX) --g_count;   /* full: the oldest goes */
    SDL_memmove(&g_mail[1], &g_mail[0], sizeof(mail) * (size_t)g_count);
    mail *m = &g_mail[0];
    SDL_zerop(m);
    SDL_strlcpy(m->date, date, sizeof m->date);
    SDL_strlcpy(m->from, from, sizeof m->from);
    SDL_strlcpy(m->subject, subject, sizeof m->subject);
    SDL_strlcpy(m->body, body, sizeof m->body);
    ++g_count;
}

static void heading(int i, char *out, size_t size) { SDL_snprintf(out, size, "%s: %s", k_changes[i][0], k_changes[i][1]); }

void mail_startup(int build_number) {
    load();
    if (!CHANGES) return;
    char top[160];
    heading(0, top, sizeof top);
    if (!g_seen[0]) {   /* first start ever: nothing to tell, just remember where we are */
        SDL_strlcpy(g_seen, top, sizeof g_seen);
        save();
        return;
    }
    if (!SDL_strcmp(g_seen, top)) return;
    /* The entries newer than the last build's newest (all of the ones we
     * have, up to 16, if it isn't found: a long gap). */
    int n = 0;
    char h[160];
    while (n < CHANGES && n < 16) {
        heading(n, h, sizeof h);
        if (!SDL_strcmp(h, g_seen)) break;
        ++n;
    }
    char body[BODY_MAX];
    body[0] = 0;
    SDL_strlcat(body, "THIS UPDATE ADDS OR CHANGES:\n\n", sizeof body);
    for (int i = 0; i < n; ++i) {
        char line[200];
        SDL_snprintf(line, sizeof line, "- %s\n", k_changes[i][1]);
        for (char *c = line; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);   /* the HUD font is caps */
        SDL_strlcat(body, line, sizeof body);
    }
    char subject[SUBJECT_MAX];
    if (build_number > 0) SDL_snprintf(subject, sizeof subject, "SYSTEM UPDATE: BUILD %d", build_number);
    else SDL_strlcpy(subject, "SYSTEM UPDATE", sizeof subject);
    add_mail(k_changes[0][0], "RAVEN NET", subject, body);
    SDL_strlcpy(g_seen, top, sizeof g_seen);
    g_notice = 1;
    save();
}

void mail_disc_update(int bits) {
    static const struct { int bit; const char *what; } k_what[] = {
        { 1, "MENU SOUNDS" }, { 2, "ARENA EMBLEMS AND OPPONENTS" }, { 16, "PROJECT PHANTASMA ARENA" },
        { 64, "MISSION MAPS' MOVING PARTS" }, { 4, "MISSION UNITS" }, { 8, "MISSIONS AND BRIEFINGS" },
        { 32, "PROJECT PHANTASMA MISSIONS AND MAPS" }, { 128, "BLADE PART SKINS" }, { 256, "EXPLOSION MODELS" },
        { 512, "MISSILE AND SHOT MODELS" }, { 1024, "MISSILE LAUNCHER TUBES" },
        { 2048, "MISSILE INTERCEPTOR MUZZLES" },
    };
    char body[BODY_MAX];
    SDL_strlcpy(body, "THIS UPDATE READ MORE FROM YOUR DISC\nON START. ADDED:\n\n", sizeof body);
    for (size_t i = 0; i < SDL_arraysize(k_what); ++i)
        if (bits & k_what[i].bit) { SDL_strlcat(body, "- ", sizeof body); SDL_strlcat(body, k_what[i].what, sizeof body); SDL_strlcat(body, "\n", sizeof body); }
    SDL_strlcat(body, "\nYOUR SAVES WERE KEPT.", sizeof body);
    add_mail(CHANGES ? k_changes[0][0] : "", "RAVEN NET", "DISC DATA UPDATED", body);
    g_notice = 1;
    save();
}

int mail_unread(void) {
    int n = 0;
    for (int i = 0; i < rows_n(); ++i) n += !row(i).read;
    return n;
}

void mail_game_arrived(const char *from) {
    SDL_strlcpy(g_notice_from, from ? from : "", sizeof g_notice_from);
    for (char *c = g_notice_from; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    g_notice = 1;
    g_notice_at = 0;   /* the sound again */
    save();
}
int mail_notice_pending(void) { return g_notice; }

/* ---- the NEW MAIL sound: two rising notes (ours, until the disc's is found) ---- */

static void mail_sound(void) {
    static int made;
    if (!made) {
        made = 1;
        const int rate = 22050, note = rate * 14 / 100, n = note * 2 + rate / 5;
        float *pcm = (float *)SDL_calloc((size_t)n, sizeof(float));
        if (pcm) {
            static const float k_hz[2] = { 1318.5f, 1760.0f };   /* E6, A6 */
            for (int k = 0; k < 2; ++k)
                for (int i = 0; i < note + rate / 5 && k * note + i < n; ++i) {
                    const float t = (float)i / (float)rate;
                    const float env = (i < 200 ? (float)i / 200.0f : 1.0f) * expf(-t * 9.0f);
                    pcm[k * note + i] += 0.35f * env * (sinf(6.2831853f * k_hz[k] * t) > 0 ? 1.0f : -1.0f) * 0.5f +
                                         0.25f * env * sinf(6.2831853f * k_hz[k] * t);
                }
            sfx_set_ui(SFX_MAIL, pcm, n);
        }
    }
    sfx_ui(SFX_MAIL);
}

/* ---- the notice over the hub ---- */

int mail_notice_input(garage_action a) {
    if (!g_notice) return 0;
    if (a == GA_OK) { g_notice = 0; g_notice_from[0] = 0; save(); sfx_ui(SFX_UI_OK); }
    return a != GA_NONE;   /* everything else waits for it */
}

void mail_notice_draw(float hud_w, uint64_t now_ms) {
    if (!g_notice) return;
    if (!g_notice_at) { g_notice_at = now_ms ? now_ms : 1; mail_sound(); }
    /* big and plain, readable at 240p */
    const float w = 420, h = 150, x = hud_w * 0.5f - w * 0.5f, y = 160;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 140, 1);
    ui_popup(x, y, w, h);
    const int on = ((now_ms - g_notice_at) / 400) % 2 == 0;
    acr_hud_text_size(x + w * 0.5f - 8 * 16.0f * 0.5f, y + 22, "NEW MAIL", 16, on ? 255 : 200, on ? 236 : 170, on ? 120 : 90, 255);
    char from[64];
    SDL_snprintf(from, sizeof from, "FROM %s.", g_notice_from[0] ? g_notice_from : "RAVEN NET");
    acr_hud_text_size(x + 24, y + 70, from, 11, UI_WHITE, 255);
    acr_hud_text_size(x + w * 0.5f - 7 * 13.0f * 0.5f, y + 114, "A:  OK", 13, UI_HILITE, 255);
}

/* ---- the inbox ---- */

void mail_open(mail_ui *ui) { ui->cur = 0; ui->reading = 0; ui->scroll = 0; ui->rows = 13; }

/* A mail's body cut into lines of `width` letters (words kept whole). */
#define WRAP_LINES 120
static int wrap(const char *s, int width, char out[][64], int max) {
    int n = 0;
    while (*s && n < max) {
        if (*s == '\n') { out[n++][0] = 0; ++s; continue; }
        int len = 0, cut = -1;
        while (s[len] && s[len] != '\n' && len < width) { if (s[len] == ' ') cut = len; ++len; }
        if (s[len] && s[len] != '\n' && cut > 0) len = cut;
        int w = len < 63 ? len : 63;
        SDL_memcpy(out[n], s, (size_t)w);
        out[n++][w] = 0;
        s += len;
        while (*s == ' ') ++s;
        if (*s == '\n') ++s;
    }
    return n;
}

#define BODY_ROWS 13
#define BODY_WIDTH 40   /* letters a line at 11 HUD units: readable on a 4:3 CRT */

int mail_input(mail_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    const int count = rows_n();
    if (ui->reading) {
        static char lines[WRAP_LINES][64];
        const int n = ui->cur < count ? wrap(row(ui->cur).body, BODY_WIDTH, lines, WRAP_LINES) : 0;
        if (a == GA_UP && ui->scroll > 0) { --ui->scroll; sfx_ui(SFX_UI_CURSOR); }
        if (a == GA_DOWN && ui->scroll + ui->rows < n) { ++ui->scroll; sfx_ui(SFX_UI_CURSOR); }
        if (a == GA_CANCEL || a == GA_OK) { ui->reading = 0; sfx_ui(SFX_UI_BACK); }
        return 0;
    }
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); return 1; }
    if (!count) return a == GA_OK;
    if (a == GA_UP) { ui->cur = (ui->cur + count - 1) % count; sfx_ui(SFX_UI_CURSOR); }
    if (a == GA_DOWN) { ui->cur = (ui->cur + 1) % count; sfx_ui(SFX_UI_CURSOR); }
    if (a == GA_OK) {
        ui->reading = 1;
        ui->scroll = 0;
        if (!row(ui->cur).read) mark_read(ui->cur);
        if (g_notice) { g_notice = 0; g_notice_from[0] = 0; save(); }
        sfx_ui(SFX_UI_OK);
    }
    return 0;
}

void mail_draw(mail_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f;
    const int count = rows_n();
    char line[96];
    ui_back(hud_w);
    SDL_snprintf(line, sizeof line, "%d UNREAD", mail_unread());
    ui_header(hud_w, "MISSION", "MAIL", mail_unread() ? line : NULL);
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    if (!count) {
        acr_hud_text_size(lx + 24, 80, "NO MAIL.", 13, UI_DIM, 255);
        ui_footer(hud_w, "B BACK", NULL);
        return;
    }
    if (ui->cur >= count) ui->cur = count - 1;
    if (!ui->reading) {
        /* the list: big rows, unread ones marked */
        const int rows = 11, first = ui->cur >= rows ? ui->cur - rows + 1 : 0;
        for (int r = 0; r < rows && first + r < count; ++r) {
            const row_view m = row(first + r);
            const float y = 62 + r * 32.0f;
            const int sel = first + r == ui->cur;
            if (sel) ui_select(lx + 8, y - 6, w - 16, 26);
            if (!m.read) acr_hud_text_size(lx + 16, y, "*", 13, 255, 214, 90, 255);
            acr_hud_text_size(lx + 34, y, m.subject, 13, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4, 255);
            acr_hud_text_size(lx + w - 16 - 10 * 9.0f, y + 2, m.date, 9, UI_DIM, 255);
        }
        ui_footer(hud_w, "UP/DOWN CHOOSE   A READ   B BACK", NULL);
        return;
    }
    const row_view m = row(ui->cur);
    acr_hud_text_size(lx + 20, 60, m.subject, 14, UI_HILITE, 255);
    SDL_snprintf(line, sizeof line, "FROM %s    %s", m.from, m.date);
    acr_hud_text_size(lx + 20, 82, line, 10, UI_DIM, 255);
    acr_hud_rect(lx + 20, 98, w - 40, 1, 0x8f, 0x8a, 0x80, 255, 1);
    /* a game mail's picture (MoA: the part a sponsor sends) goes above the text */
    float top = 110;
    if (m.game && g_game->picture) {
        const float used = g_game->picture(ui->cur, lx + 20, top, w - 40, 120);
        if (used > 0) top += used + 8;
    }
    ui->rows = (int)((UI_BOTTOM - 20 - top) / 24.0f);
    if (ui->rows < 3) ui->rows = 3;
    if (ui->rows > BODY_ROWS) ui->rows = BODY_ROWS;
    static char lines[WRAP_LINES][64];
    const int n = wrap(m.body, BODY_WIDTH, lines, WRAP_LINES);
    for (int r = 0; r < ui->rows && ui->scroll + r < n; ++r)
        acr_hud_text_size(lx + 20, top + r * 24.0f, lines[ui->scroll + r], 12, UI_WHITE, 255);
    if (n > ui->rows) {
        SDL_snprintf(line, sizeof line, "%d-%d / %d", ui->scroll + 1, SDL_min(ui->scroll + ui->rows, n), n);
        acr_hud_text_size(lx + w - 20 - (float)SDL_strlen(line) * 9.0f, 82, line, 9, UI_DIM, 255);
    }
    ui_footer(hud_w, n > ui->rows ? "UP/DOWN SCROLL   B BACK" : "B BACK", NULL);
}
