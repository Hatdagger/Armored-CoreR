/* MAIL: the hub's inbox and the update mail (mail.h). */
#include "mail.h"
#include "pref_path.h"
#include "ui_style.h"
#include "ui_motion.h"
#include "sfx.h"
#include "../../render/acr_render.h"

#include <SDL3/SDL.h>
#include <math.h>

/* The changelog built into this build (CMake writes it from the notes in
 * docs/changelog.d/, then docs/CHANGELOG.md): { date, title } per "## "
 * heading, newest first. */
static const char *const k_changes[][2] = {
#include "acr_changelog.inc"
};
#define CHANGES ((int)SDL_arraysize(k_changes))

#define MAIL_MAX 80        /* RAVEN NET's notices kept (the SYSTEM UPDATES thread); the oldest go first */
#define SUBJECT_MAX 48
#define BODY_MAX 2400
typedef struct mail { int read; char date[16], from[24], subject[SUBJECT_MAX], body[BODY_MAX]; } mail;
static mail g_mail[MAIL_MAX];   /* newest first */
static int g_count;
static char g_seen[160];        /* the newest changelog heading the last build had */
static void save(void);
#define save_later() save()
static int g_notice;            /* NEW MAIL waiting for A */
static char g_notice_from[48];  /* "" = RAVEN NET; a game's notice is not saved (lasts until A or quit), the Community Arena's is */
static int g_notice_keep;       /* g_notice_from is saved with the notice */
static const mail_game *g_game[MAIL_FOLDERS];   /* each game's mail in the save, NULL none (yet) */

static const char *const k_folder_name[MAIL_FOLDERS] = { "ARMORED CORE", "PROJECT PHANTASMA", "MASTER OF ARENA", "ARMORED CORE [R]" };

void mail_set_game(int folder, const mail_game *g) { if (folder >= 0 && folder < MAIL_FOLDERS) g_game[folder] = g; }
static int folder_n(int f) { return f >= 0 && f < MAIL_FOLDERS && g_game[f] && g_game[f]->count ? g_game[f]->count() : 0; }
/* Mail i of folder f (newest first). */
typedef struct row_view { const char *from, *subject, *body; int read; } row_view;
static row_view folder_row(int f, int i) {
    row_view v = { "", "", "", 1 };
    if (i >= 0 && i < folder_n(f)) g_game[f]->get(i, &v.from, &v.subject, &v.body, &v.read);
    return v;
}
static int folder_unread(int f) {
    int n = 0;
    for (int i = 0; i < folder_n(f); ++i) n += !folder_row(f, i).read;
    return n;
}
static int thread_unread(void) {
    int n = 0;
    for (int i = 0; i < g_count; ++i) n += !g_mail[i].read;
    return n;
}

/* RAVEN NEWS (2026-12-17, raven_news.c, docs/RAVEN-NEWS.md): the daily
 * digest, rivals' taunts and challenges, as a thread like SYSTEM UPDATES
 * (each notice names its sender). */
#define NEWS_MAX 40
static mail g_news[NEWS_MAX];   /* newest first */
static int g_ncount;
static int news_unread(void) {
    int n = 0;
    for (int i = 0; i < g_ncount; ++i) n += !g_news[i].read;
    return n;
}

/* COMMUNITY ARENA (owner, 2026-12-03): a thank-you thread. Once a day the
 * Community Arena's list is compared with the builds already announced; the
 * new ones go into a new notice (names and a picture of each build) with the
 * NEW MAIL notice. The first notice lists everyone already there. */
#define CMAIL_MAX 40
#define CMAIL_BUILDS 100
#define CSEEN_MAX 400
typedef struct cbuild { char code[12], pilot[24], ac[24]; } cbuild;
/* kind 1 (live rankings, 2026-12-16): a rankings notice, text only */
#define CNEWS_BODY 2000
typedef struct cmail { int read, n, kind; char date[16], subject[32], text[CNEWS_BODY]; cbuild b[CMAIL_BUILDS]; } cmail;
static cmail g_cmail[CMAIL_MAX];   /* newest first */
static int g_ccount;
static char g_cseen[CSEEN_MAX][12];   /* codes announced, oldest first */
static int g_cseen_n;
static char g_cday[16];             /* the day the list was last looked at */
static const mail_community *g_comm;
static int comm_unread(void) {
    int n = 0;
    for (int i = 0; i < g_ccount; ++i) n += !g_cmail[i].read;
    return n;
}
static uint64_t g_notice_at;

static void path_of(char *out, size_t size) {
    char *pref = acr_pref_path();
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
    if (g_notice && g_notice_keep) { SDL_IOprintf(io, "noticefrom\n"); put_escaped(io, g_notice_from); }
    SDL_IOprintf(io, "commday\n");
    put_escaped(io, g_cday);
    SDL_IOprintf(io, "commseen\n");
    for (int i = 0; i < g_cseen_n; ++i) SDL_IOprintf(io, "%s%s", i ? "," : "", g_cseen[i]);
    SDL_IOprintf(io, "\n");
    for (int i = 0; i < g_ccount; ++i) {
        const cmail *c = &g_cmail[i];
        if (c->kind == 1) {   /* a rankings notice: older games skip its lines */
            SDL_IOprintf(io, "cnews\n%d\n", c->read);
            put_escaped(io, c->date);
            put_escaped(io, c->subject);
            put_escaped(io, c->text);
            continue;
        }
        SDL_IOprintf(io, "cmail\n%d\n%d\n", c->read, c->n);
        put_escaped(io, c->date);
        for (int k = 0; k < c->n; ++k) {   /* code, pilot, AC: one line, tabs between (names never hold one) */
            char line[80];
            SDL_snprintf(line, sizeof line, "%s\t%s\t%s", c->b[k].code, c->b[k].pilot, c->b[k].ac);
            put_escaped(io, line);
        }
    }
    for (int i = 0; i < g_ncount; ++i) {
        SDL_IOprintf(io, "news\n%d\n", g_news[i].read);
        put_escaped(io, g_news[i].date);
        put_escaped(io, g_news[i].from);
        put_escaped(io, g_news[i].subject);
        put_escaped(io, g_news[i].body);
    }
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
        } else if (!SDL_strcmp(l, "noticefrom")) {
            char *v = next_line(&p);
            if (v) { unescape(v); SDL_strlcpy(g_notice_from, v, sizeof g_notice_from); g_notice_keep = 1; }
        } else if (!SDL_strcmp(l, "commday")) {
            char *v = next_line(&p);
            if (v) { unescape(v); SDL_strlcpy(g_cday, v, sizeof g_cday); }
        } else if (!SDL_strcmp(l, "commseen")) {
            char *v = next_line(&p);
            for (char *t = v; t && *t && g_cseen_n < CSEEN_MAX;) {
                char *e = SDL_strchr(t, ',');
                if (e) *e = 0;
                if (*t) SDL_strlcpy(g_cseen[g_cseen_n++], t, sizeof g_cseen[0]);
                t = e ? e + 1 : NULL;
            }
        } else if (!SDL_strcmp(l, "cmail")) {
            char *rd = next_line(&p), *nn = next_line(&p), *dt = next_line(&p);
            if (!rd || !nn || !dt) break;
            cmail *c = g_ccount < CMAIL_MAX ? &g_cmail[g_ccount] : NULL;
            const int n = SDL_atoi(nn);
            if (c) { SDL_zerop(c); c->read = SDL_atoi(rd); unescape(dt); SDL_strlcpy(c->date, dt, sizeof c->date); }
            for (int k = 0; k < n; ++k) {
                char *b = next_line(&p);
                if (!b) break;
                if (!c || c->n >= CMAIL_BUILDS) continue;
                unescape(b);
                char *f1 = SDL_strchr(b, '\t'), *f2 = f1 ? SDL_strchr(f1 + 1, '\t') : NULL;
                if (f1) *f1 = 0;
                if (f2) *f2 = 0;
                cbuild *cb = &c->b[c->n++];
                SDL_strlcpy(cb->code, b, sizeof cb->code);
                SDL_strlcpy(cb->pilot, f1 ? f1 + 1 : "", sizeof cb->pilot);
                SDL_strlcpy(cb->ac, f2 ? f2 + 1 : "", sizeof cb->ac);
            }
            if (c) ++g_ccount;
        } else if (!SDL_strcmp(l, "cnews")) {
            char *rd = next_line(&p), *dt = next_line(&p), *sj = next_line(&p), *tx = next_line(&p);
            if (!rd || !dt || !sj || !tx) break;
            if (g_ccount < CMAIL_MAX) {
                cmail *c = &g_cmail[g_ccount++];
                SDL_zerop(c);
                c->kind = 1;
                c->read = SDL_atoi(rd);
                unescape(dt); SDL_strlcpy(c->date, dt, sizeof c->date);
                unescape(sj); SDL_strlcpy(c->subject, sj, sizeof c->subject);
                unescape(tx); SDL_strlcpy(c->text, tx, sizeof c->text);
            }
        } else if ((!SDL_strcmp(l, "mail") && g_count < MAIL_MAX) || (!SDL_strcmp(l, "news") && g_ncount < NEWS_MAX)) {
            const int news = l[0] == 'n';
            mail *m = news ? &g_news[g_ncount] : &g_mail[g_count];
            char *f[5];
            int ok = 1;
            for (int i = 0; i < 5; ++i) if (!(f[i] = next_line(&p))) ok = 0;
            if (!ok) break;
            m->read = SDL_atoi(f[0]);
            unescape(f[1]); SDL_strlcpy(m->date, f[1], sizeof m->date);
            unescape(f[2]); SDL_strlcpy(m->from, f[2], sizeof m->from);
            unescape(f[3]); SDL_strlcpy(m->subject, f[3], sizeof m->subject);
            unescape(f[4]); SDL_strlcpy(m->body, f[4], sizeof m->body);
            if (news) ++g_ncount; else ++g_count;
        }
    }
    SDL_free(text);
    return 1;
}

static void today(char out[16]);
static void upper_copy(char *dst, const char *src, size_t size);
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
    /* no NEW MAIL notice for RAVEN NET's notices (owner, 2026-12-03): the
     * hub's MAIL entry glows while it is unread */
    save();
}

void mail_disc_update(int bits) {
    static const struct { int bit; const char *what; } k_what[] = {
        { 1, "MENU SOUNDS" }, { 2, "ARENA EMBLEMS AND OPPONENTS" }, { 16, "PROJECT PHANTASMA ARENA" },
        { 64, "MISSION MAPS' MOVING PARTS" }, { 4, "MISSION UNITS" }, { 8, "MISSIONS AND BRIEFINGS" },
        { 32, "PROJECT PHANTASMA MISSIONS AND MAPS" }, { 128, "BLADE PART SKINS" }, { 256, "EXPLOSION MODELS" },
        { 512, "MISSILE AND SHOT MODELS" }, { 1024, "MISSILE LAUNCHER TUBES" },
        { 2048, "MISSILE INTERCEPTOR MUZZLES" },
        { 4096, "BLADE WAVE LOOKS" },
        { 8192, "WEAPON BARRELS" },
        { 16384, "WEAPON RECOIL ANIMATIONS" },
        { 32768, "ARMORED CORE [R] MISSION MAPS" },
    };
    char body[BODY_MAX];
    SDL_strlcpy(body, "THIS UPDATE READ MORE FROM YOUR DISC\nON START. ADDED:\n\n", sizeof body);
    for (size_t i = 0; i < SDL_arraysize(k_what); ++i)
        if (bits & k_what[i].bit) { SDL_strlcat(body, "- ", sizeof body); SDL_strlcat(body, k_what[i].what, sizeof body); SDL_strlcat(body, "\n", sizeof body); }
    SDL_strlcat(body, "\nYOUR SAVES WERE KEPT.", sizeof body);
    add_mail(CHANGES ? k_changes[0][0] : "", "RAVEN NET", "DISC DATA UPDATED", body);
    save();   /* no notice (as the update mail): MAIL glows */
}

void mail_system(const char *subject, const char *body) {
    char date[16];
    today(date);
    add_mail(date, "RAVEN NET", subject, body);
    save();
}

void mail_news(const char *from, const char *subject, const char *body, int notice) {
    char date[16];
    today(date);
    if (g_ncount == NEWS_MAX) --g_ncount;   /* full: the oldest goes */
    SDL_memmove(&g_news[1], &g_news[0], sizeof(mail) * (size_t)g_ncount);
    mail *m = &g_news[0];
    SDL_zerop(m);
    SDL_strlcpy(m->date, date, sizeof m->date);
    upper_copy(m->from, from, sizeof m->from);
    upper_copy(m->subject, subject, sizeof m->subject);
    SDL_strlcpy(m->body, body ? body : "", sizeof m->body);
    ++g_ncount;
    if (notice) {
        upper_copy(g_notice_from, from, sizeof g_notice_from);
        g_notice_keep = 1;
        g_notice = 1;
        g_notice_at = 0;
    }
    save();
}

int mail_unread(void) {
    int n = thread_unread() + comm_unread() + news_unread();
    for (int f = 0; f < MAIL_FOLDERS; ++f) n += folder_unread(f);
    return n;
}

void mail_game_arrived(const char *from) {
    SDL_strlcpy(g_notice_from, from ? from : "", sizeof g_notice_from);
    g_notice_keep = 0;
    for (char *c = g_notice_from; *c; ++c) if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
    g_notice = 1;
    g_notice_at = 0;   /* the sound again */
    save();
}
int mail_notice_pending(void) { return g_notice; }

static void today(char out[16]) {
    SDL_Time t = 0;
    SDL_DateTime d;
    SDL_GetCurrentTime(&t);
    if (SDL_TimeToDateTime(t, &d, true)) SDL_snprintf(out, 16, "%04d-%02d-%02d", d.year, d.month, d.day);
    else SDL_strlcpy(out, "", 16);
}
static int cseen(const char *code) {
    for (int i = 0; i < g_cseen_n; ++i) if (!SDL_strcmp(g_cseen[i], code)) return 1;
    return 0;
}
static void upper_copy(char *dst, const char *src, size_t size) {
    SDL_strlcpy(dst, src ? src : "", size);
    for (char *c = dst; *c; ++c) {
        if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 32);
        if (*c == '\t' || *c == '\n') *c = ' ';
    }
}

void mail_community_check(const mail_community *c) {
    g_comm = c;
    if (!c || !c->count) return;
    char day[16];
    today(day);
    const char *force = SDL_getenv("ACR_COMM_MAIL_NOW");   /* testing: look again today */
    if (day[0] && !SDL_strcmp(day, g_cday) && !(force && force[0] == '1')) return;   /* once a day */
    SDL_strlcpy(g_cday, day, sizeof g_cday);
    cmail fresh;
    SDL_zero(fresh);
    SDL_strlcpy(fresh.date, day, sizeof fresh.date);
    const int n = c->count();
    for (int i = n - 1; i >= 0 && fresh.n < CMAIL_BUILDS; --i) {   /* oldest of the new first: the thread reads down in time */
        const char *code = "", *pilot = "", *ac = "";
        c->get(i, &code, &pilot, &ac);
        if (!code || !code[0] || cseen(code)) continue;
        cbuild *b = &fresh.b[fresh.n++];
        upper_copy(b->code, code, sizeof b->code);
        upper_copy(b->pilot, pilot, sizeof b->pilot);
        upper_copy(b->ac, ac, sizeof b->ac);
        if (g_cseen_n == CSEEN_MAX) { SDL_memmove(&g_cseen[0], &g_cseen[1], sizeof g_cseen[0] * (CSEEN_MAX - 1)); --g_cseen_n; }
        SDL_strlcpy(g_cseen[g_cseen_n++], code, sizeof g_cseen[0]);
    }
    if (fresh.n) {
        if (g_ccount == CMAIL_MAX) --g_ccount;   /* full: the oldest goes */
        SDL_memmove(&g_cmail[1], &g_cmail[0], sizeof(cmail) * (size_t)g_ccount);
        g_cmail[0] = fresh;
        ++g_ccount;
        SDL_strlcpy(g_notice_from, "COMMUNITY ARENA", sizeof g_notice_from);
        g_notice_keep = 1;
        g_notice = 1;
        g_notice_at = 0;
        SDL_Log("mail: Community Arena notice, %d new build(s)", fresh.n);
    }
    save();
}

void mail_community_news(const char *subject, const char *body, int notice) {
    if (g_ccount == CMAIL_MAX) --g_ccount;   /* full: the oldest goes */
    SDL_memmove(&g_cmail[1], &g_cmail[0], sizeof(cmail) * (size_t)g_ccount);
    cmail *c = &g_cmail[0];
    SDL_zerop(c);
    c->kind = 1;
    today(c->date);
    upper_copy(c->subject, subject, sizeof c->subject);
    SDL_strlcpy(c->text, body ? body : "", sizeof c->text);
    ++g_ccount;
    if (notice) {   /* one of your ACs moved: NEW MAIL; else MAIL only glows */
        SDL_strlcpy(g_notice_from, "COMMUNITY ARENA", sizeof g_notice_from);
        g_notice_keep = 1;
        g_notice = 1;
        g_notice_at = 0;
    }
    SDL_Log("mail: Community Arena rankings notice \"%s\"%s", c->subject, notice ? " (NEW MAIL)" : "");
    save();
}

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
    if (a == GA_OK) { g_notice = 0; g_notice_from[0] = 0; g_notice_keep = 0; save(); sfx_ui(SFX_UI_OK); }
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

/* ---- the inbox ----
 *
 * Top level (user, 2026-12-03): SYSTEM UPDATES, one mail holding every
 * RAVEN NET notice as a thread (oldest at the top, newest at the bottom),
 * COMMUNITY ARENA, the same for the new-builds thank-you notices, then one
 * folder per game (ARMORED CORE, PROJECT PHANTASMA, MASTER OF ARENA)
 * holding that game's own mail. */

enum { LV_TOP, LV_FOLDER, LV_READ, LV_THREAD };
#define TOP_THREADS 3                 /* rows 0-2 the threads, then the folders */
#define TOP_ROWS (TOP_THREADS + MAIL_FOLDERS)

static int top_unread(int r) { return r == 0 ? thread_unread() : r == 1 ? comm_unread() : r == 2 ? news_unread() : folder_unread(r - TOP_THREADS); }
static const char *const k_thread_name[TOP_THREADS] = { "SYSTEM UPDATES", "COMMUNITY ARENA", "RAVEN NEWS" };

void mail_open(mail_ui *ui) {
    SDL_zerop(ui);
    ui->rows = 13;
    /* start on the first row with something unread */
    for (int r = 0; r < TOP_ROWS; ++r) if (top_unread(r)) { ui->top = r; break; }
}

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
#define BODY_TOP 110.0f
static int rows_below(float top) {
    int r = (int)((UI_BOTTOM - 20 - top) / 24.0f);
    return r < 3 ? 3 : r > BODY_ROWS ? BODY_ROWS : r;
}

/* ---- the SYSTEM UPDATES thread: every notice, oldest first, built on open ---- */
#define THREAD_LINES 4000
enum { TL_TEXT, TL_HEAD, TL_HEAD_NEW, TL_RULE, TL_DIM, TL_BUILD };
#define BUILD_LINES 4   /* a build in the COMMUNITY ARENA thread: pilot, AC, two gap lines (the picture beside them;
                           the code line went 2026-12-03: no share codes in the Community Arena) */
static char g_tl[THREAD_LINES][64];
static unsigned char g_tk[THREAD_LINES];
static const cbuild *g_tb[THREAD_LINES];   /* TL_BUILD: the build */
static int g_tn, g_t_newest;   /* lines; the newest notice's heading line */

static int tline(int kind, const char *text) {
    if (g_tn >= THREAD_LINES) return 0;
    SDL_strlcpy(g_tl[g_tn], text, sizeof g_tl[0]);
    g_tk[g_tn] = (unsigned char)kind;
    g_tb[g_tn] = NULL;
    ++g_tn;
    return 1;
}
static void twrap(const char *body) {
    const int start = g_tn;
    g_tn += wrap(body, BODY_WIDTH, &g_tl[g_tn], THREAD_LINES - g_tn);
    for (int k = start; k < g_tn; ++k) { g_tk[k] = TL_TEXT; g_tb[k] = NULL; }
}

static void comm_build(void) {
    g_tn = 0;
    g_t_newest = 0;
    for (int i = g_ccount - 1; i >= 0 && g_tn < THREAD_LINES - 8; --i) {
        const cmail *c = &g_cmail[i];
        if (g_tn) tline(TL_RULE, "");
        g_t_newest = g_tn;
        char line[64];
        if (c->kind == 1) {   /* a rankings notice */
            SDL_snprintf(line, sizeof line, "%s  %s", c->date, c->subject);
            tline(c->read ? TL_HEAD : TL_HEAD_NEW, line);
            const int start = g_tn;
            twrap(c->text);
            while (g_tn > start && !g_tl[g_tn - 1][0]) --g_tn;
            continue;
        }
        SDL_snprintf(line, sizeof line, "%s  %d NEW AC%s", c->date, c->n, c->n == 1 ? "" : "S");
        tline(c->read ? TL_HEAD : TL_HEAD_NEW, line);
        twrap(i == g_ccount - 1
              ? "THANK YOU, RAVENS! THESE ARE THE ACS YOU HAVE SENT TO THE COMMUNITY ARENA SO FAR. "
                "CHALLENGE THEM IN ARENA > COMMUNITY.\n"
              : "NEW ACS HAVE JOINED THE COMMUNITY ARENA. THANK YOU TO EVERYONE WHO SENT IN A BUILD! "
                "CHALLENGE THEM IN ARENA > COMMUNITY.\n");
        for (int k = 0; k < c->n && g_tn < THREAD_LINES - BUILD_LINES; ++k) {
            const cbuild *b = &c->b[k];
            SDL_snprintf(line, sizeof line, "%s", b->pilot[0] ? b->pilot : "UNKNOWN RAVEN");
            tline(TL_BUILD, line);
            g_tb[g_tn - 1] = b;
            SDL_snprintf(line, sizeof line, "AC: %s", b->ac[0] ? b->ac : "-");
            tline(TL_TEXT, line);
            tline(TL_TEXT, "");   /* (was the share code: none in the Community Arena now) */
            tline(TL_TEXT, "");
        }
        /* the last build's gap line stays: its picture reaches down into it */
    }
}

static void thread_build(int which) {
    if (which == 1) { comm_build(); return; }
    g_tn = 0;
    g_t_newest = 0;
    const mail *list = which == 2 ? g_news : g_mail;
    const int count = which == 2 ? g_ncount : g_count;
    for (int i = count - 1; i >= 0 && g_tn < THREAD_LINES - 3; --i) {
        const mail *m = &list[i];
        if (g_tn) tline(TL_RULE, "");
        g_t_newest = g_tn;
        SDL_snprintf(g_tl[g_tn], sizeof g_tl[0], "%s  %s", m->date, m->subject);
        g_tb[g_tn] = NULL;
        g_tk[g_tn++] = m->read ? TL_HEAD : TL_HEAD_NEW;
        if (which == 2) {   /* RAVEN NEWS: who it is from */
            char from[64];
            SDL_snprintf(from, sizeof from, "FROM %s", m->from);
            tline(TL_DIM, from);
        }
        const int start = g_tn;
        twrap(m->body);
        while (g_tn > start && !g_tl[g_tn - 1][0]) --g_tn;   /* no blank tail before the next rule */
    }
}

/* Open on the newest notice: its heading at the top of the box, or the very
 * end when everything after the heading fits. */
static void thread_open(mail_ui *ui) {
    thread_build(ui->thread);
    ui->rows = rows_below(BODY_TOP);
    const int end = g_tn > ui->rows ? g_tn - ui->rows : 0;
    ui->scroll = g_t_newest < end ? g_t_newest : end;
    int changed = 0;
    if (ui->thread == 1) { for (int i = 0; i < g_ccount; ++i) if (!g_cmail[i].read) { g_cmail[i].read = 1; changed = 1; } }
    else if (ui->thread == 2) { for (int i = 0; i < g_ncount; ++i) if (!g_news[i].read) { g_news[i].read = 1; changed = 1; } }
    else for (int i = 0; i < g_count; ++i) if (!g_mail[i].read) { g_mail[i].read = 1; changed = 1; }
    if (changed) save_later();
}

static void scroll_by(mail_ui *ui, int d, int n) {
    const int max = n > ui->rows ? n - ui->rows : 0;
    int s = ui->scroll + d;
    if (s < 0) s = 0;
    if (s > max) s = max;
    if (s != ui->scroll) { ui->scroll = s; sfx_ui(SFX_UI_CURSOR); }
}

static void clear_notice(void) { if (g_notice) { g_notice = 0; g_notice_from[0] = 0; g_notice_keep = 0; save(); } }

int mail_input(mail_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    if (ui->level == LV_READ || ui->level == LV_THREAD) {
        static char lines[WRAP_LINES][64];
        const int n = ui->level == LV_THREAD ? g_tn
                    : wrap(folder_row(ui->folder, ui->cur).body, BODY_WIDTH, lines, WRAP_LINES);
        if (a == GA_UP) scroll_by(ui, -1, n);
        if (a == GA_DOWN) scroll_by(ui, 1, n);
        if (a == GA_LEFT || a == GA_PREV_TAB) scroll_by(ui, -ui->rows, n);
        if (a == GA_RIGHT || a == GA_NEXT_TAB) scroll_by(ui, ui->rows, n);
        if (a == GA_CANCEL || a == GA_OK) {
            ui->level = ui->level == LV_THREAD ? LV_TOP : LV_FOLDER;
            ui->scroll = 0;
            sfx_ui(SFX_UI_BACK);
        }
        return 0;
    }
    if (ui->level == LV_FOLDER) {
        const int count = folder_n(ui->folder);
        if (a == GA_CANCEL) { ui->level = LV_TOP; sfx_ui(SFX_UI_BACK); return 0; }
        if (!count) return 0;
        if (a == GA_UP) { ui->cur = (ui->cur + count - 1) % count; sfx_ui(SFX_UI_CURSOR); }
        if (a == GA_DOWN) { ui->cur = (ui->cur + 1) % count; sfx_ui(SFX_UI_CURSOR); }
        if (a == GA_OK) {
            ui->level = LV_READ;
            ui->scroll = 0;
            if (!folder_row(ui->folder, ui->cur).read && g_game[ui->folder]->mark_read) g_game[ui->folder]->mark_read(ui->cur);
            clear_notice();
            sfx_ui(SFX_UI_OK);
        }
        return 0;
    }
    /* the top level */
    if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); return 1; }
    if (a == GA_UP) { ui->top = (ui->top + TOP_ROWS - 1) % TOP_ROWS; sfx_ui(SFX_UI_CURSOR); }
    if (a == GA_DOWN) { ui->top = (ui->top + 1) % TOP_ROWS; sfx_ui(SFX_UI_CURSOR); }
    if (a == GA_OK) {
        if (ui->top < TOP_THREADS) { ui->level = LV_THREAD; ui->thread = ui->top; thread_open(ui); clear_notice(); }
        else {
            ui->folder = ui->top - TOP_THREADS;
            ui->level = LV_FOLDER;
            ui->cur = 0;   /* newest first */
            for (int i = 0; i < folder_n(ui->folder); ++i) if (!folder_row(ui->folder, i).read) { ui->cur = i; break; }
        }
        sfx_ui(SFX_UI_OK);
    }
    return 0;
}

/* Small pictures in front of a top-level row: a folder, or a stack of notices. */
static void folder_icon(float x, float y, int lit) {
    const uint8_t c = lit ? 0xe8 : 0xa8;
    acr_hud_rect(x, y + 1, 8, 3, c, (uint8_t)(c - 0x18), (uint8_t)(c - 0x50), 255, 1);
    acr_hud_rect(x, y + 4, 18, 11, c, (uint8_t)(c - 0x18), (uint8_t)(c - 0x50), 255, 1);
}
static void thread_icon(float x, float y, int lit) {
    const uint8_t c = lit ? 0xe8 : 0xa8;
    acr_hud_rect(x + 4, y, 14, 9, c, c, c, 255, 0);
    acr_hud_rect(x + 2, y + 3, 14, 9, c, c, c, 255, 0);
    acr_hud_rect(x, y + 6, 14, 9, c, c, c, 255, 1);
}

static void scroll_note(mail_ui *ui, int n, float rx) {
    if (n <= ui->rows) return;
    char line[32];
    SDL_snprintf(line, sizeof line, "%d-%d / %d", ui->scroll + 1, SDL_min(ui->scroll + ui->rows, n), n);
    acr_hud_text_size(rx - (float)SDL_strlen(line) * 9.0f, 82, line, 9, UI_DIM, 255);
}

/* Mail motion (docs/CHANGELOG.md, 2026-12-17 "Mail motion"): rows come in one
 * after another when a list or a mail opens. g_mo_t = ms since this view came
 * up (huge with ACR_NO_FLAIR=1: everything drawn at once, as before). */
static int g_mo_t = 1000000;
/* Row `i`'s way in: 0..1 (0 = not yet), eased. */
static float mo_in(int i) {
    const float f = SDL_clamp((float)(g_mo_t - 45 * i) / 180.0f, 0.0f, 1.0f);
    return 1.0f - (1.0f - f) * (1.0f - f);
}

/* Message-open motion (ui_motion.h, docs/CHANGELOG.md 2026-12-17 "Screen
 * motion"): an open mail or thread is "received": the heading is spelled
 * out, then the page at RECV_CPS letters a second (a full page in about a
 * second), pictures scan in, and a link mark sits at the top right. */
#define RECV_CPS 900
#define RECV_WAIT 200
static void link_mark(float rx, int mo, uint64_t now, int live) {
    if (!live) return;
    const int busy = mo < 1300;
    const char *t = busy ? "RECEIVING" : "LINK";
    if (!busy || (now / 180) % 2 == 0) acr_hud_text_size(rx - 22 - (float)SDL_strlen(t) * 9.0f, 62, t, 9, 0x7f, 0xe4, 0xb6, 255);
    ui_motion_signal(rx - 16, 60, now, 0x7f, 0xe4, 0xb6);
}

void mail_draw(mail_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f;
    char line[96];
    {
        static int off = -1, key = -1;
        static Uint64 t0;
        if (off < 0) { const char *e = SDL_getenv("ACR_NO_FLAIR"); off = e && *e && *e != '0'; }
        const int k = ui->level * 1000000 + ui->folder * 100000 + ui->thread * 10000 + (ui->level == LV_TOP || ui->level == LV_FOLDER ? 0 : ui->cur);
        const Uint64 now = SDL_GetTicks();
        if (k != key || now - t0 > 500000) { if (k != key) t0 = now; key = k; }
        g_mo_t = off ? 1000000 : (int)SDL_min(now - t0, (Uint64)1000000);
    }
    const uint8_t star_a = g_mo_t >= 1000000 ? 255 : (uint8_t)(175.0f + 80.0f * SDL_sinf((float)SDL_GetTicks() * 0.006f));   /* unread stars breathe */
    ui_back(hud_w);
    SDL_snprintf(line, sizeof line, "%d UNREAD", mail_unread());
    if (ui->level == LV_TOP || ui->level == LV_THREAD) ui_header(hud_w, "MISSION", "MAIL", mail_unread() ? line : NULL);
    else ui_header(hud_w, "MAIL", k_folder_name[ui->folder], mail_unread() ? line : NULL);
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);
    /* message-open motion: the clock restarts with each thread and mail */
    static ui_motion s_mo;
    const uint64_t now = SDL_GetTicks();
    const int mo = ui_motion_ms(&s_mo, ui->level * 100000 + ui->folder * 10000 + ui->thread * 1000 + (ui->level == LV_READ ? ui->cur : 0));
    const int live = ui_motion_on();

    if (ui->level == LV_TOP) {
        for (int r = 0; r < TOP_ROWS; ++r) {
            const float y = 70 + r * 44.0f;
            const int sel = r == ui->top, unread = top_unread(r);
            const int n = r == 0 ? g_count : r == 1 ? g_ccount : r == 2 ? g_ncount : folder_n(r - TOP_THREADS);
            if (sel) ui_select(lx + 8, y - 9, w - 16, 32);
            const float in = mo_in(r), dx = (1.0f - in) * 28.0f;   /* slides in from the right, fading up */
            const uint8_t al = (uint8_t)(255.0f * in);
            if (in > 0.5f) { if (r < TOP_THREADS) thread_icon(lx + 34 + dx, y - 1, sel || n); else folder_icon(lx + 34 + dx, y - 1, sel || n); }
            if (unread) acr_hud_text_size(lx + 16, y, "*", 13, 255, 214, 90, (uint8_t)(star_a * in));
            const char *name = r < TOP_THREADS ? k_thread_name[r] : k_folder_name[r - TOP_THREADS];
            if (sel) acr_hud_text_size(lx + 62 + dx, y, name, 13, UI_HILITE, al);
            else if (n) acr_hud_text_size(lx + 62 + dx, y, name, 13, UI_WHITE, al);
            else acr_hud_text_size(lx + 62 + dx, y, name, 13, UI_DIM, al);
            if (unread) SDL_snprintf(line, sizeof line, "%d NEW", unread);
            else if (!n) SDL_strlcpy(line, "EMPTY", sizeof line);
            else SDL_snprintf(line, sizeof line, "%d", n);
            acr_hud_text_size(lx + w - 20 - (float)SDL_strlen(line) * 10.0f, y + 2, line, 10,
                              unread ? 255 : 0x8f, unread ? 214 : 0x8a, unread ? 90 : 0x80, al);
            if (unread && live && in >= 1.0f)   /* something is coming in on this line */
                ui_motion_signal(lx + w - 20 - (float)SDL_strlen(line) * 10.0f - 26, y + 1, now + (uint64_t)r * 370u, 255, 214, 90);
            if (r == TOP_THREADS - 1) acr_hud_rect(lx + 20, y + 30, w - 40, 1, 0x5a, 0x57, 0x50, 255, 1);   /* the threads apart from the folders */
        }
        ui_footer(hud_w, "UP/DOWN CHOOSE   A OPEN   B BACK", NULL);
        return;
    }

    if (ui->level == LV_FOLDER) {
        const int count = folder_n(ui->folder);
        if (!count) {
            acr_hud_text_size(lx + 24, 80, "NO MAIL IN THIS FOLDER.", 13, UI_DIM, 255);
            ui_footer(hud_w, "B BACK", NULL);
            return;
        }
        if (ui->cur >= count) ui->cur = count - 1;
        const int rows = 11, first = ui->cur >= rows ? ui->cur - rows + 1 : 0;
        for (int r = 0; r < rows && first + r < count; ++r) {
            const row_view m = folder_row(ui->folder, first + r);
            const float y = 62 + r * 32.0f;
            const int sel = first + r == ui->cur;
            if (sel) ui_select(lx + 8, y - 6, w - 16, 26);
            const float in = mo_in(r);
            if (!m.read) acr_hud_text_size(lx + 16, y, "*", 13, 255, 214, 90, (uint8_t)(star_a * in));
            acr_hud_text_size(lx + 34 + (1.0f - in) * 28.0f, y, m.subject, 13, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4, (uint8_t)(255.0f * in));
        }
        ui_footer(hud_w, "UP/DOWN CHOOSE   A READ   B BACK", NULL);
        return;
    }

    if (ui->level == LV_THREAD) {
        const int nn = ui->thread == 1 ? g_ccount : ui->thread == 2 ? g_ncount : g_count;
        ui_motion_text(lx + 20, 60, k_thread_name[ui->thread], 14, UI_HILITE, mo, 70);
        SDL_snprintf(line, sizeof line, "FROM %s    %d NOTICE%s", ui->thread == 1 ? "THE ARENA" : "RAVEN NET",
                     nn, nn == 1 ? "" : "S");
        ui_motion_text(lx + 20, 82, line, 10, UI_DIM, mo - 120, 120);
        link_mark(lx + w - 20, mo, now, live);
        ui_motion_sweep(lx + 2, 100, w - 4, UI_BOTTOM - 112, mo - 100);
        acr_hud_rect(lx + 20, 98, (w - 40) * mo_in(0) * SDL_min(1.0f, (float)g_mo_t / 300.0f), 1, 0x8f, 0x8a, 0x80, 255, 1);   /* the rule draws itself */
        ui->rows = rows_below(BODY_TOP);
        if (!g_tn) acr_hud_text_size(lx + 20, BODY_TOP, "NO NOTICES YET.", 12, UI_DIM, 255);
        int recv = 0;
        for (int r = 0; r < ui->rows && ui->scroll + r < g_tn; ++r) {
            const int k = ui->scroll + r;
            const float y = BODY_TOP + r * 24.0f;
            /* the page is received line after line (RECV_CPS letters a second) */
            const int rm = mo - RECV_WAIT - recv * 1000 / RECV_CPS;
            if (rm < 0) break;
            recv += (int)SDL_strlen(g_tl[k]) + 4;
            switch (g_tk[k]) {
            case TL_RULE: acr_hud_rect(lx + 20, y + 10, w - 40, 1, 0x5a, 0x57, 0x50, 255, 1); break;
            case TL_HEAD_NEW:
                if (!live || (now / 350) % 4 != 3) acr_hud_text_size(lx + w - 20 - 3 * 10.0f, y + 1, "NEW", 10, 255, 214, 90, 255);
                /* fall through */
            case TL_HEAD: ui_motion_text(lx + 20, y, g_tl[k], 12, UI_HILITE, rm, RECV_CPS); break;
            case TL_DIM: ui_motion_text(lx + 20, y, g_tl[k], 11, 0xb8, 0xb4, 0xa8, rm, RECV_CPS); break;
            case TL_BUILD: ui_motion_text(lx + 20, y, g_tl[k], 12, 255, 214, 90, rm, RECV_CPS); break;
            default: ui_motion_text(lx + 20, y, g_tl[k], 12, UI_WHITE, rm, RECV_CPS); break;
            }
        }
        /* each build's picture beside its three lines, when the whole block is in the box */
        const float pw = 200, ph = BUILD_LINES * 24.0f - 6, px = lx + w - 20 - pw;
        for (int r = 0; r < ui->rows && ui->scroll + r < g_tn; ++r) {
            const int k = ui->scroll + r;
            if (g_tk[k] != TL_BUILD || !g_tb[k] || r + BUILD_LINES - 1 > ui->rows) continue;
            const float y = BODY_TOP + r * 24.0f - 4;
            acr_hud_rect(px, y, pw, ph, 0x5a, 0x57, 0x50, 255, 0);   /* outline only: the AC is drawn straight away, a fill queued before it would cover it */
            if (!g_comm || !g_comm->picture || !g_comm->picture(g_tb[k]->code, px + 2, y + 2, pw - 4, ph - 4))
                acr_hud_text_size(px + 12, y + ph * 0.5f - 5, "NOT IN THE ARENA NOW", 9, UI_DIM, 255);
            ui_motion_scan(px + 1, y + 1, pw - 2, ph - 2, mo - RECV_WAIT - 100 * r, 650);   /* the picture scans in */
        }
        scroll_note(ui, g_tn, lx + w - 20);
        ui_footer(hud_w, g_tn > ui->rows ? "UP/DOWN SCROLL   L/R PAGE   B BACK" : "B BACK", NULL);
        return;
    }

    /* reading one of a game's mails */
    const row_view m = folder_row(ui->folder, ui->cur);
    ui_motion_text(lx + 20, 60, m.subject, 14, UI_HILITE, mo, 70);
    SDL_snprintf(line, sizeof line, "FROM %s", m.from);
    ui_motion_text(lx + 20, 82, line, 10, UI_DIM, mo - 120, 120);
    link_mark(lx + w - 20, mo, now, live);
    ui_motion_sweep(lx + 2, 100, w - 4, UI_BOTTOM - 112, mo - 100);
    acr_hud_rect(lx + 20, 98, (w - 40) * mo_in(0) * SDL_min(1.0f, (float)g_mo_t / 300.0f), 1, 0x8f, 0x8a, 0x80, 255, 1);   /* the rule draws itself */
    /* a game mail's picture (MoA: the part a sponsor sends) goes above the text */
    float top = BODY_TOP;
    if (g_game[ui->folder] && g_game[ui->folder]->picture) {
        const float used = g_game[ui->folder]->picture(ui->cur, lx + 20, top, w - 40, 120);
        if (used > 0) { ui_motion_scan(lx + 20, top, w - 40, used, mo - RECV_WAIT, 650); top += used + 8; }
    }
    ui->rows = rows_below(top);
    static char lines[WRAP_LINES][64];
    const int n = wrap(m.body, BODY_WIDTH, lines, WRAP_LINES);
    for (int r = 0, recv = 0; r < ui->rows && ui->scroll + r < n; ++r) {   /* received line after line */
        const int rm = mo - RECV_WAIT - recv * 1000 / RECV_CPS;
        if (rm < 0) break;
        recv += (int)SDL_strlen(lines[ui->scroll + r]) + 4;
        ui_motion_text(lx + 20, top + r * 24.0f, lines[ui->scroll + r], 12, UI_WHITE, rm, RECV_CPS);
    }
    scroll_note(ui, n, lx + w - 20);
    ui_footer(hud_w, n > ui->rows ? "UP/DOWN SCROLL   L/R PAGE   B BACK" : "B BACK", NULL);
}
