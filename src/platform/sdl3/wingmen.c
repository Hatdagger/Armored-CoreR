/* Hireable AI wingmen: see wingmen.h and docs/WINGMEN.md. */
#include "wingmen.h"

#include <SDL3/SDL.h>

#include "arena.h"
#include "emblem.h"
#include "pref_path.h"
#include "sfx.h"
#include "ui_style.h"
#include "../../gen1/acr_gen1_arena.h"
#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD
#define SOFT 0xc4, 0xcc, 0xd4   /* second lines: brighter than UI_DIM on the pale panes (480p CRTs) */

#define LEAGUE_PLACES 50          /* disc ranks 1..49 of each league */
#define MAX_ROSTER (2 * LEAGUE_PLACES)
#define MAX_RECORDS 160
#define LIST_ROWS 22
#define FILE_NAME "wingmen.txt"

/* A Raven's record with this player (wingmen.txt). Keyed by league and
 * pilot name, so a reordered roster keeps everyone's history. */
typedef struct wing_rec {
    char pilot[24];
    uint8_t league;               /* 1 ACR ARENA, 2 DEEP LEAGUE */
    uint16_t sorties, wins, kills, downs;
    uint8_t fav;
} wing_rec;

typedef struct wing_row {
    uint8_t arena, d;             /* ACR_GEN1_ARENA_ACR / _ACR2, disc rank */
    int32_t fee;
    int rec;                      /* index in g.rec, -1 none yet */
} wing_row;

static struct {
    int loaded;
    wing_rec rec[MAX_RECORDS];
    int nrec;
    uint8_t last_league;
    char last_pilot[24];
    /* the hire screen */
    wing_row row[MAX_ROSTER];
    int nrow;                     /* list rows: 0 = GO ALONE, then row[0..nrow-1] */
    int cur, top;
    int32_t reward, credits;
    char msg[64];
    int msg_ms;
    /* the hire */
    int hired;                    /* 1: row `hire` is booked for the next sortie */
    wing_row hire;
    int slot;                     /* the fighter it flies as, -1 not flying */
} g = { .slot = -1 };

static int league_of(int arena) { return arena == ACR_GEN1_ARENA_ACR2 ? 2 : 1; }

static void file_path(char *out, size_t cap) {
    char *dir = acr_save_path();
    SDL_snprintf(out, cap, "%s%s", dir ? dir : "", FILE_NAME);
    SDL_free(dir);
}

static void load(void) {
    if (g.loaded) return;
    g.loaded = 1;
    g.nrec = 0;
    char path[1200];
    file_path(path, sizeof path);
    size_t len = 0;
    char *text = (char *)SDL_LoadFile(path, &len);
    if (!text) return;
    for (size_t i = 0; i < len; ++i) if (!text[i]) text[i] = '\n';   /* (a stray NUL ends nothing) */
    for (char *l = text; l && *l;) {
        char *eol = SDL_strchr(l, '\n');
        if (eol) *eol = 0;
        char *cr = SDL_strchr(l, '\r');
        if (cr) *cr = 0;
        char *f[8] = { 0 };
        int nf = 0;
        if (!SDL_strncmp(l, "w = ", 4) || !SDL_strncmp(l, "last = ", 7)) {
            char *s = SDL_strchr(l, '=') + 2;
            f[nf++] = s;
            for (char *p = s; *p && nf < 8; ++p) if (*p == '|') { *p = 0; f[nf++] = p + 1; }
            if (l[0] == 'l' && nf >= 2) {
                g.last_league = (uint8_t)SDL_atoi(f[0]);
                SDL_strlcpy(g.last_pilot, f[1], sizeof g.last_pilot);
            } else if (l[0] == 'w' && nf >= 7 && g.nrec < MAX_RECORDS) {
                wing_rec *r = &g.rec[g.nrec++];
                SDL_zerop(r);
                r->league = (uint8_t)SDL_atoi(f[0]);
                SDL_strlcpy(r->pilot, f[1], sizeof r->pilot);
                r->sorties = (uint16_t)SDL_atoi(f[2]);
                r->wins = (uint16_t)SDL_atoi(f[3]);
                r->kills = (uint16_t)SDL_atoi(f[4]);
                r->downs = (uint16_t)SDL_atoi(f[5]);
                r->fav = (uint8_t)(SDL_atoi(f[6]) != 0);
            }
        }
        l = eol ? eol + 1 : NULL;
    }
    SDL_free(text);
}

static void save(void) {
    char path[1200];
    file_path(path, sizeof path);
    const size_t cap = 128 + (size_t)(g.nrec + 1) * 96;
    char *buf = (char *)SDL_malloc(cap);
    if (!buf) return;
    size_t n = 0;
    #define PUT(...) do { const int w_ = SDL_snprintf(buf + n, cap - n, __VA_ARGS__); \
                          if (w_ > 0) n = SDL_min(cap - 1, n + (size_t)w_); } while (0)
    PUT("# ACR wingmen (docs/WINGMEN.md): league|pilot|sorties|successes|kills|downed|favourite\n");
    if (g.last_pilot[0]) PUT("last = %d|%s\n", g.last_league, g.last_pilot);
    for (int i = 0; i < g.nrec; ++i) {
        const wing_rec *r = &g.rec[i];
        PUT("w = %d|%s|%d|%d|%d|%d|%d\n", r->league, r->pilot, r->sorties, r->wins, r->kills, r->downs, r->fav);
    }
    #undef PUT
    if (!acr_save_file(path, buf, n)) SDL_Log("wingmen: can't write %s: %s", path, SDL_GetError());
    SDL_free(buf);
}

static int find_rec(int league, const char *pilot, int make) {
    for (int i = 0; i < g.nrec; ++i)
        if (g.rec[i].league == league && !SDL_strcmp(g.rec[i].pilot, pilot)) return i;
    if (!make || g.nrec >= MAX_RECORDS) return -1;
    wing_rec *r = &g.rec[g.nrec];
    SDL_zerop(r);
    r->league = (uint8_t)league;
    SDL_strlcpy(r->pilot, pilot, sizeof r->pilot);
    return g.nrec++;
}

static const acr_gen1_rogue_foe *foe_of(const wing_row *w) {
    return w ? arena_acr_ac(w->arena, w->d, NULL, 0, NULL, 0) : NULL;
}

/* The fee: 1,000 C, + 180 C a point of skill over 30, + 1,000 C a level of
 * Human PLUS, + 60 C a place up the ladder; the Deep League a quarter more
 * (its top, the Architect, about 32,000 C; ACR ARENA's #49 1,000 C). 10% off
 * after 3 sorties together, 20% after 10. */
static int loyalty_pct(int rec) {
    const int s = rec >= 0 ? g.rec[rec].sorties : 0;
    return s >= 10 ? 20 : s >= 3 ? 10 : 0;
}
static int32_t fee_of(const acr_gen1_rogue_foe *f, int rec) {
    const int skill = SDL_clamp((int)f->ai.skill, 30, 100);
    int32_t fee = 1000 + (skill - 30) * 180 + (int32_t)SDL_min((int)f->ai.rebel, 9) * 1000 +
                  (int32_t)SDL_max(0, LEAGUE_PLACES - 1 - (int)f->rank) * 60;
    if (f->arena == ACR_GEN1_ARENA_ACR2) fee = fee * 5 / 4;
    fee = fee * (100 - loyalty_pct(rec)) / 100;
    return (fee + 50) / 100 * 100;
}

static int row_order(const void *a, const void *b) {
    const wing_row *x = (const wing_row *)a, *y = (const wing_row *)b;
    const int fx = x->rec >= 0 && g.rec[x->rec].fav, fy = y->rec >= 0 && g.rec[y->rec].fav;
    if (fx != fy) return fy - fx;
    const int sx = x->rec >= 0 ? g.rec[x->rec].sorties : 0, sy = y->rec >= 0 ? g.rec[y->rec].sorties : 0;
    if ((sx > 0) != (sy > 0)) return sy > 0 ? 1 : -1;
    if (sx != sy) return sy - sx;
    if (x->fee != y->fee) return x->fee < y->fee ? -1 : 1;
    if (x->arena != y->arena) return x->arena - y->arena;
    return y->d - x->d;
}

static void build_rows(void) {
    g.nrow = 0;
    for (int a = ACR_GEN1_ARENA_ACR; a <= ACR_GEN1_ARENA_ACR2; ++a)
        for (int d = 1; d < LEAGUE_PLACES && g.nrow < MAX_ROSTER; ++d) {
            const acr_gen1_rogue_foe *f = arena_acr_ac(a, d, NULL, 0, NULL, 0);
            if (!f) continue;
            wing_row *w = &g.row[g.nrow++];
            w->arena = (uint8_t)a;
            w->d = (uint8_t)d;
            w->rec = find_rec(league_of(a), f->pilot, 0);
            w->fee = fee_of(f, w->rec);
        }
    SDL_qsort(g.row, (size_t)g.nrow, sizeof g.row[0], row_order);
}

static void scroll(void) {
    if (g.cur < g.top) g.top = g.cur;
    if (g.cur >= g.top + LIST_ROWS) g.top = g.cur - LIST_ROWS + 1;
    if (g.top < 0) g.top = 0;
}

void wingmen_open(int32_t reward, int32_t credits) {
    load();
    g.reward = reward;
    g.credits = credits;
    g.msg_ms = 0;
    g.hired = 0;
    g.slot = -1;
    build_rows();
    g.cur = 0;
    /* HIRE AGAIN: the list opens on the last Raven hired */
    for (int i = 0; g.last_pilot[0] && i < g.nrow; ++i) {
        const acr_gen1_rogue_foe *f = foe_of(&g.row[i]);
        if (f && league_of(g.row[i].arena) == g.last_league && !SDL_strcmp(f->pilot, g.last_pilot)) { g.cur = 1 + i; break; }
    }
    g.top = 0;
    scroll();
    if (!g.nrow) SDL_Log("wingmen: no Ravens to hire (the arena roster isn't loaded)");
}

static void say(const char *t) { SDL_strlcpy(g.msg, t, sizeof g.msg); g.msg_ms = 2500; }

int wingmen_input(garage_action a) {
    const int n = 1 + g.nrow;
    switch (a) {
    case GA_UP: g.cur = (g.cur + n - 1) % n; scroll(); sfx_ui(SFX_UI_CURSOR); return 0;
    case GA_DOWN: g.cur = (g.cur + 1) % n; scroll(); sfx_ui(SFX_UI_CURSOR); return 0;
    case GA_LEFT: case GA_PREV_TAB: g.cur = SDL_max(0, g.cur - (LIST_ROWS - 1)); scroll(); sfx_ui(SFX_UI_CURSOR); return 0;
    case GA_RIGHT: case GA_NEXT_TAB: g.cur = SDL_min(n - 1, g.cur + (LIST_ROWS - 1)); scroll(); sfx_ui(SFX_UI_CURSOR); return 0;
    case GA_CANCEL: sfx_ui(SFX_UI_BACK); return -1;
    case GA_EXTRA: {   /* favourite (pinned at the top next time) */
        if (g.cur == 0) { sfx_ui(SFX_UI_BACK); return 0; }
        const wing_row *w = &g.row[g.cur - 1];
        const acr_gen1_rogue_foe *f = foe_of(w);
        if (!f) return 0;
        const int r = find_rec(league_of(w->arena), f->pilot, 1);
        if (r < 0) return 0;
        g.rec[r].fav = (uint8_t)!g.rec[r].fav;
        g.row[g.cur - 1].rec = r;
        save();
        say(g.rec[r].fav ? "MARKED AS A FAVOURITE: LISTED FIRST." : "NO LONGER A FAVOURITE.");
        sfx_ui(SFX_UI_OK);
        return 0;
    }
    case GA_OK: {
        if (g.cur == 0) { g.hired = 0; sfx_ui(SFX_UI_OK); return 1; }
        const wing_row *w = &g.row[g.cur - 1];
        const acr_gen1_rogue_foe *f = foe_of(w);
        if (!f) return 0;
        if (g.credits < w->fee) { say("NOT ENOUGH COAM FOR THIS RAVEN'S FEE."); sfx_ui(SFX_UI_BACK); return 0; }
        g.hired = 1;
        g.hire = *w;
        g.last_league = (uint8_t)league_of(w->arena);
        SDL_strlcpy(g.last_pilot, f->pilot, sizeof g.last_pilot);
        save();
        SDL_Log("wingmen: hired %s / %s (%s rank %d) for %d C", f->pilot, f->ac, acr_gen1_arena_name(w->arena), w->d, (int)w->fee);
        sfx_ui(SFX_UI_OK);
        return 1;
    }
    default: return 0;
    }
}

const acr_gen1_rogue_foe *wingmen_hired(int *arena, int *disc_rank) {
    if (!g.hired) return NULL;
    const acr_gen1_rogue_foe *f = foe_of(&g.hire);
    if (f && arena) *arena = g.hire.arena;
    if (f && disc_rank) *disc_rank = g.hire.d;
    return f;
}
int32_t wingmen_fee(void) { return g.hired ? g.hire.fee : 0; }
void wingmen_flying(int slot) { g.slot = g.hired ? slot : -1; }
int  wingmen_slot(void) { return g.hired ? g.slot : -1; }
int32_t wingmen_bill(void) { return g.hired && g.slot >= 0 ? g.hire.fee : 0; }
void wingmen_cancel(void) { g.hired = 0; g.slot = -1; }

void wingmen_after(int success, int kills, int downed) {
    if (!g.hired || g.slot < 0) { wingmen_cancel(); return; }
    const acr_gen1_rogue_foe *f = foe_of(&g.hire);
    if (f) {
        load();
        const int r = find_rec(league_of(g.hire.arena), f->pilot, 1);
        if (r >= 0) {
            wing_rec *w = &g.rec[r];
            if (w->sorties < 65535) ++w->sorties;
            if (success && w->wins < 65535) ++w->wins;
            w->kills = (uint16_t)SDL_min(65535, (int)w->kills + SDL_max(0, kills));
            if (downed && w->downs < 65535) ++w->downs;
            save();
            SDL_Log("wingmen: %s: %s, %d kill(s)%s; now %d sorties with you", f->pilot, success ? "success" : "failure", kills,
                    downed ? ", shot down" : "", w->sorties);
        }
    }
    wingmen_cancel();
}

const char *wingmen_pilot(void) {
    const acr_gen1_rogue_foe *f = g.hired ? foe_of(&g.hire) : NULL;
    return f ? f->pilot : "";
}

const char *wingmen_line(int event, unsigned seed) {
    static const char *const k_open[] = { "ON YOUR WING. LET'S EARN THIS ONE.", "FORMING UP. CALL YOUR TARGETS.",
                                          "I'VE GOT YOUR BACK, RAVEN.", "CONTRACT ACCEPTED. MOVING IN." };
    static const char *const k_hurt[] = { "TAKING HITS. STILL IN IT.", "ARMOUR'S THIN. COVER ME.", "THAT ONE HURT." };
    static const char *const k_down[] = { "I'M HIT. PULLING OUT.", "SYSTEMS FAILING. I'M OUT.",
                                          "SORRY, RAVEN. YOU'RE ON YOUR OWN." };
    static const char *const k_kill[] = { "TARGET DOWN.", "SCRATCH ONE.", "GOT ONE.", "SPLASH ONE." };
    switch (event) {
    case 0: return k_open[seed % SDL_arraysize(k_open)];
    case 1: return k_hurt[seed % SDL_arraysize(k_hurt)];
    case 2: return k_down[seed % SDL_arraysize(k_down)];
    default: return k_kill[seed % SDL_arraysize(k_kill)];
    }
}

/* ---- drawing ---- */

static void num(long v, char *out, size_t cap) {
    char t[32];
    unsigned long u = (unsigned long)(v < 0 ? -v : v);
    int n = 0, k = 0;
    do { if (k && k % 3 == 0) t[n++] = ','; t[n++] = (char)('0' + u % 10u); u /= 10u; ++k; } while (u && n < 28);
    if (v < 0) t[n++] = '-';
    size_t o = 0;
    for (int i = n - 1; i >= 0 && o + 1 < cap; --i) out[o++] = t[i];
    out[o] = 0;
}

static void upper(const char *in, char *out, size_t cap) {
    size_t o = 0;
    for (; in && *in && o + 1 < cap; ++in) out[o++] = (char)(*in >= 'a' && *in <= 'z' ? *in - 32 : *in);
    out[o] = 0;
}

/* Text wrapped to `cols` characters a line, at most `rows` lines; returns the y after it. */
static float wrap(float x, float y, const char *t, int cols, int rows, float size, uint8_t r, uint8_t gr, uint8_t b) {
    char up[256];
    upper(t, up, sizeof up);
    const char *s = up;
    for (int line = 0; *s && line < rows; ++line) {
        while (*s == ' ') ++s;
        int n = (int)SDL_strlen(s);
        if (n > cols) {
            n = cols;
            while (n > 0 && s[n] != ' ') --n;
            if (n == 0) n = cols;
        }
        char buf[96];
        SDL_strlcpy(buf, s, (size_t)SDL_min(n + 1, (int)sizeof buf));
        acr_hud_text_size(x, y, buf, size, r, gr, b, 255);
        y += size * 1.5f;
        s += n;
    }
    return y;
}

void wingmen_draw(float hud_w, int elapsed_ms) {
    if (g.msg_ms > 0) g.msg_ms -= elapsed_ms;
    ui_back(hud_w);
    char right[48], c[24];
    num(g.credits, c, sizeof c);
    SDL_snprintf(right, sizeof right, "COAM %s", c);
    ui_header(hud_w, "MISSION", "HIRE A WINGMAN", right);
    /* 4:3 at 480 lines first: everything inside a 640-wide box */
    const float ox = SDL_max(0.0f, (hud_w - 640.0f) * 0.5f);
    const float lx = ox + 16, ly = UI_TOP + 10, lw = 300, lh = UI_BOTTOM - UI_TOP - 20;
    ui_panel(lx, ly, lw, lh);
    for (int i = 0; i < LIST_ROWS && g.top + i < 1 + g.nrow; ++i) {
        const int at = g.top + i;
        const float y = ly + 8 + (float)i * 16.0f;
        const int sel = at == g.cur;
        if (sel) ui_select(lx + 6, y - 3, lw - 12, 14);
        if (at == 0) {
            acr_hud_text(lx + 12, y, "GO ALONE", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            continue;
        }
        const wing_row *w = &g.row[at - 1];
        const acr_gen1_rogue_foe *f = foe_of(w);
        if (!f) continue;
        const wing_rec *r = w->rec >= 0 ? &g.rec[w->rec] : NULL;
        char nm[40], pl[24];
        upper(f->pilot, pl, sizeof pl);
        SDL_snprintf(nm, sizeof nm, "%s%s", r && r->fav ? "*" : r && r->sorties ? "+" : " ", pl);
        const int afford = g.credits >= w->fee;
        if (sel) acr_hud_text(lx + 4, y, nm, HILITE);
        else if (r && r->fav) acr_hud_text(lx + 4, y, nm, 255, 220, 120);
        else acr_hud_text(lx + 4, y, nm, WHITE);
        num(w->fee, c, sizeof c);
        if (afford && g.reward > 0 && w->fee > g.reward)   /* more than the mission pays: amber */
            acr_hud_text(lx + lw - 10 - 8.0f * (float)SDL_strlen(c), y, c, 255, sel ? 0xd8 : 0xb0, 0x50);
        else if (afford) acr_hud_text(lx + lw - 10 - 8.0f * (float)SDL_strlen(c), y, c, sel ? 0xff : 0xc8, sel ? 0xec : 0xd8, sel ? 0xc8 : 0xe8);
        else acr_hud_text(lx + lw - 10 - 8.0f * (float)SDL_strlen(c), y, c, BAD);
    }
    if (1 + g.nrow > LIST_ROWS) {   /* where in the list */
        char pos[24];
        SDL_snprintf(pos, sizeof pos, "%d/%d", g.cur + 1, 1 + g.nrow);
        acr_hud_text(lx + lw - 10 - 8.0f * (float)SDL_strlen(pos), ly + lh - 14, pos, DIM);
    }
    /* the chosen Raven */
    const float rx = lx + lw + 12, ry = ly, rw = 640.0f - 16.0f - (rx - ox), rh = lh;
    ui_panel(rx, ry, rw, rh);
    float y = ry + 10;
    if (g.cur == 0) {
        y = wrap(rx + 10, y, "Fly this mission alone. The whole pay is yours.", 33, 3, 8, WHITE);
        y += 8;
        y = wrap(rx + 10, y, "A wingman is an ACR ARENA or DEEP LEAGUE Raven flying its own AC beside you on our AI. "
                             "Its fee comes off the mission's report, win or lose.", 33, 7, 8, WHITE);
        y += 8;
        if (g.last_pilot[0]) {
            char t[64], pl[24];
            upper(g.last_pilot, pl, sizeof pl);
            SDL_snprintf(t, sizeof t, "LAST HIRED: %s", pl);
            acr_hud_text(rx + 10, y, t, SOFT);
            y += 14;
        }
        acr_hud_text(rx + 10, y, "* FAVOURITE   + FLOWN WITH YOU", SOFT);
    } else {
        const wing_row *w = &g.row[g.cur - 1];
        char cls[48] = "", team[24] = "";
        const acr_gen1_rogue_foe *f = arena_acr_ac(w->arena, w->d, cls, sizeof cls, team, sizeof team);
        if (f) {
            const wing_rec *r = w->rec >= 0 ? &g.rec[w->rec] : NULL;
            const uint32_t em = emblem_arena(w->arena, w->d);
            if (em) acr_hud_sprite(em, 64, 64, 0, 0, 64, 64, rx + 10, y, 48, 48, 255, 255, 255, 255, ACR_HUD_ALPHA);
            char t[96], a1[32], a2[32];
            upper(f->pilot, a1, sizeof a1);
            upper(f->ac, a2, sizeof a2);
            acr_hud_text_size(rx + 66, y + 2, a1, SDL_strlen(a1) > 15 ? 10.0f : 12.0f, HILITE, 255);
            acr_hud_text(rx + 66, y + 20, a2, WHITE);
            SDL_snprintf(t, sizeof t, "%s #%d", w->arena == ACR_GEN1_ARENA_ACR2 ? "DEEP LEAGUE" : "ACR ARENA", w->d);
            acr_hud_text(rx + 66, y + 34, t, SOFT);
            y += 56;
            if (cls[0]) { acr_hud_text(rx + 10, y, cls, SOFT); y += 12; }
            if (team[0]) {
                upper(team, a1, sizeof a1);
                SDL_snprintf(t, sizeof t, "TEAM %s", a1);
                acr_hud_text(rx + 10, y, t, SOFT);
                y += 12;
            }
            y += 4;
            if (f->ai.rebel) SDL_snprintf(t, sizeof t, "SKILL %d   HUMAN PLUS %d", f->ai.skill, f->ai.rebel);
            else SDL_snprintf(t, sizeof t, "SKILL %d", f->ai.skill);
            acr_hud_text(rx + 10, y, t, WHITE);
            y += 14;
            if (r && r->sorties) {
                SDL_snprintf(t, sizeof t, "WITH YOU: %d SORTIES, %d WON", r->sorties, r->wins);
                acr_hud_text(rx + 10, y, t, GOOD);
                y += 12;
                SDL_snprintf(t, sizeof t, "KILLS %d   SHOT DOWN %d", r->kills, r->downs);
                acr_hud_text(rx + 10, y, t, GOOD);
            } else acr_hud_text(rx + 10, y, "NEVER FLOWN WITH YOU", SOFT);
            y += 14;
            num(w->fee, c, sizeof c);
            const int loy = loyalty_pct(w->rec);
            if (loy) SDL_snprintf(t, sizeof t, "FEE %s C (LOYALTY -%d%%)", c, loy);
            else SDL_snprintf(t, sizeof t, "FEE %s C", c);
            if (g.credits >= w->fee) acr_hud_text(rx + 10, y, t, WHITE);
            else acr_hud_text(rx + 10, y, t, BAD);
            y += 18;
            if (f->about[0]) wrap(rx + 10, y, f->about, (int)((rw - 20) / 8.0f), (int)((ry + rh - 30 - y) / 12.0f), 8, SOFT);
        }
    }
    if (g.reward > 0) {
        char t[48];
        num(g.reward, c, sizeof c);
        SDL_snprintf(t, sizeof t, "MISSION PAY %s C", c);
        acr_hud_text(rx + 10, ry + rh - 16, t, SOFT);
    }
    ui_footer(hud_w, g.cur == 0 ? "A: GO ALONE   UP/DOWN: PICK   B: BACK" : "A: HIRE   X: FAVOURITE   LEFT/RIGHT: PAGE   B: BACK",
              g.msg_ms > 0 ? g.msg : NULL);
}

/* Co-op seats online: n distinct Ravens from both leagues, shuffled by the
 * match's seed (an LCG, so every PC agrees). */
int wingmen_party_pick(uint32_t seed, int n, int arena[], int disc_rank[], const acr_gen1_rogue_foe *foe[]) {
    uint8_t pa[MAX_ROSTER], pd[MAX_ROSTER];
    int count = 0;
    for (int a = ACR_GEN1_ARENA_ACR; a <= ACR_GEN1_ARENA_ACR2; ++a)
        for (int d = 1; d < LEAGUE_PLACES && count < MAX_ROSTER; ++d)
            if (arena_acr_ac(a, d, NULL, 0, NULL, 0)) { pa[count] = (uint8_t)a; pd[count] = (uint8_t)d; ++count; }
    uint32_t r = seed ^ 0x5717u;
    int got = 0;
    for (int i = 0; i < n && i < count; ++i) {
        r = r * 1664525u + 1013904223u;
        const int j = i + (int)((r >> 8) % (uint32_t)(count - i));
        const uint8_t ta = pa[i], td = pd[i];
        pa[i] = pa[j]; pd[i] = pd[j]; pa[j] = ta; pd[j] = td;
        arena[got] = pa[i];
        disc_rank[got] = pd[i];
        foe[got] = arena_acr_ac(pa[i], pd[i], NULL, 0, NULL, 0);
        ++got;
    }
    return got;
}

int wingmen_favourites(int n, uint8_t out[][2]) {
    int got = 0;
    const char *t = SDL_getenv("ACR_PARTY_WINGS");
    if (t) {
        for (char *q = (char *)t; *q && got < n;) {
            const int a = (int)SDL_strtol(q, &q, 10);
            if (*q != '.') break;
            ++q;
            const int d = (int)SDL_strtol(q, &q, 10);
            if (arena_acr_ac(a, d, NULL, 0, NULL, 0)) { out[got][0] = (uint8_t)a; out[got][1] = (uint8_t)d; ++got; }
            if (*q == ',') ++q;
        }
        return got;
    }
    load();
    build_rows();   /* favourites first, the most flown-with first */
    for (int i = 0; i < g.nrow && got < n; ++i) {
        const wing_row *w = &g.row[i];
        if (w->rec < 0 || !g.rec[w->rec].fav) break;
        out[got][0] = w->arena; out[got][1] = w->d; ++got;
    }
    return got;
}
