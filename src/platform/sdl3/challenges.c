#include "challenges.h"
#include "ui_style.h"
#include "ui_motion.h"
#include "net_relay.h"
#include "pref_path.h"
#include "sfx.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../gen1/acr_gen1_custom.h"
#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define HILITE UI_HILITE
#define GOOD UI_GOOD
#define BAD UI_BAD

#define KEEP 24          /* challenges.txt keeps this many keys (newest) */
#define BEST_SHOWN 5     /* board rows shown a challenge */
#define RETRY_MS 60000

/* What this save did on a challenge key (challenges.txt: one a line,
 * "KEY BOARD best_ms best_ap paid tries rank of"). */
typedef struct mine {
    char key[ACR_GEN1_CHAL_KEY];
    char board[ACR_GEN1_CHAL_BOARD];
    int best_ms, best_ap, paid, tries, rank, of;
} mine;

typedef struct board {
    int state;                    /* 0 none, 1 fetching, 2 got, 3 no answer */
    relay_req *req;
    int players, clears, n;
    struct { int ms, ap; char pilot[24]; } best[BEST_SHOWN];
} board;

static struct {
    char *(*id)(void);
    void (*changed)(void);
    mine m[KEEP];
    int nm, loaded;
    acr_gen1_challenge ch[ACR_GEN1_CHAL_KINDS];
    int have[ACR_GEN1_CHAL_KINDS];
    int flyable[ACR_GEN1_CHAL_KINDS];
    char name[ACR_GEN1_CHAL_KINDS][40];
    int clock_s[ACR_GEN1_CHAL_KINDS];      /* BEAT THE CLOCK's time for that mission */
    board b[ACR_GEN1_CHAL_KINDS];
    int cur;
    int32_t ends_s[ACR_GEN1_CHAL_KINDS];   /* seconds left (as at the pick) */
    uint64_t picked_at;
    char day[ACR_GEN1_CHAL_KEY];           /* the daily key picked for (a new day picks again) */
    /* one run waiting for the relay */
    char post[300];
    char post_board[ACR_GEN1_CHAL_BOARD];
    relay_req *preq;
    uint64_t wait_until;
    char headline[96];
} C;

void challenges_bind_player(char *(*id)(void), void (*changed)(void)) { C.id = id; C.changed = changed; }

/* ---- the save's file ---- */
static void path_of(char *out, size_t size) {
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%schallenges.txt", pref ? pref : "");
    SDL_free(pref);
}
static void load(void) {
    if (C.loaded) return;
    C.loaded = 1;
    char path[512];
    path_of(path, sizeof path);
    size_t size = 0;
    char *t = (char *)SDL_LoadFile(path, &size);
    if (!t) return;
    for (char *line = t; line && *line && C.nm < KEEP; ) {
        char *nl = SDL_strchr(line, '\n');
        if (nl) *nl = 0;
        mine x;
        SDL_zero(x);
        if (SDL_sscanf(line, "%11s %31s %d %d %d %d %d %d", x.key, x.board, &x.best_ms, &x.best_ap, &x.paid, &x.tries, &x.rank, &x.of) == 8)
            C.m[C.nm++] = x;
        line = nl ? nl + 1 : NULL;
    }
    SDL_free(t);
}
static void save(void) {
    char path[512];
    path_of(path, sizeof path);
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) return;
    for (int i = 0; i < C.nm; ++i)
        SDL_IOprintf(io, "%s %s %d %d %d %d %d %d\n", C.m[i].key, C.m[i].board, C.m[i].best_ms, C.m[i].best_ap,
                     C.m[i].paid, C.m[i].tries, C.m[i].rank, C.m[i].of);
    SDL_CloseIO(io);
}
/* This save's line for a key (made when `make`). */
static mine *mine_of(const char *key, const char *board_name, int make) {
    load();
    for (int i = 0; i < C.nm; ++i)
        if (!SDL_strcmp(C.m[i].key, key) && !SDL_strcmp(C.m[i].board, board_name)) return &C.m[i];
    if (!make) return NULL;
    if (C.nm == KEEP) { SDL_memmove(&C.m[0], &C.m[1], sizeof C.m[0] * (KEEP - 1)); --C.nm; }
    mine *x = &C.m[C.nm++];
    SDL_zerop(x);
    SDL_strlcpy(x->key, key, sizeof x->key);
    SDL_strlcpy(x->board, board_name, sizeof x->board);
    return x;
}

/* ---- the pick ---- */
static void today(int *y, int *mo, int *d, int *secs) {
    SDL_Time t = 0;
    SDL_DateTime dt;
    SDL_zero(dt);
    SDL_GetCurrentTime(&t);
    if (!SDL_TimeToDateTime(t, &dt, false)) { dt.year = 2026; dt.month = 12; dt.day = 17; }
    *y = dt.year; *mo = dt.month; *d = dt.day;
    *secs = dt.hour * 3600 + dt.minute * 60 + dt.second;
    const char *e = SDL_getenv("ACR_CHALLENGE_DATE");   /* testing aid: ACR_CHALLENGE_DATE=20261217 */
    if (e && SDL_strlen(e) == 8) {
        const long v = SDL_strtol(e, NULL, 10);
        *y = (int)(v / 10000); *mo = (int)(v / 100 % 100); *d = (int)(v % 100);
    }
}

static void fetch(int k);
static void pick(void) {
    int y, mo, d, secs;
    today(&y, &mo, &d, &secs);
    char day[ACR_GEN1_CHAL_KEY], week[ACR_GEN1_CHAL_KEY];
    acr_gen1_challenge_key(ACR_GEN1_CHAL_DAILY, y, mo, d, day);
    acr_gen1_challenge_key(ACR_GEN1_CHAL_WEEKLY, y, mo, d, week);
    const int32_t z = acr_gen1_challenge_days(y, mo, d);
    const int wd = (int)(((z % 7) + 7 + 3) % 7);   /* 0 = Monday */
    C.ends_s[ACR_GEN1_CHAL_DAILY] = 86400 - secs;
    C.ends_s[ACR_GEN1_CHAL_WEEKLY] = (6 - wd) * 86400 + 86400 - secs;
    C.picked_at = SDL_GetTicks();
    if (!SDL_strcmp(C.day, day)) return;
    SDL_strlcpy(C.day, day, sizeof C.day);
    C.have[ACR_GEN1_CHAL_WEEKLY] = acr_gen1_challenge_pick(ACR_GEN1_CHAL_WEEKLY, week, NULL, &C.ch[ACR_GEN1_CHAL_WEEKLY]);
    C.have[ACR_GEN1_CHAL_DAILY] = acr_gen1_challenge_pick(ACR_GEN1_CHAL_DAILY, day,
        C.have[ACR_GEN1_CHAL_WEEKLY] ? C.ch[ACR_GEN1_CHAL_WEEKLY].mission : NULL, &C.ch[ACR_GEN1_CHAL_DAILY]);
    static acr_gen1_custom c;
    for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) {
        C.name[k][0] = 0;
        C.clock_s[k] = 0;
        if (C.have[k] && acr_gen1_custom_find(C.ch[k].mission, &c)) {
            C.clock_s[k] = acr_gen1_challenge_clock_s(&c);
            size_t o = 0;
            for (const char *p = c.name; *p && o + 1 < sizeof C.name[k]; ++p) C.name[k][o++] = (char)SDL_toupper((unsigned char)*p);
            C.name[k][o] = 0;
        }
        if (C.have[k]) SDL_Log("challenges: %s %s %s twists %u (board %s)", k ? "weekly" : "daily", C.ch[k].key,
                               C.ch[k].mission, C.ch[k].twists, C.ch[k].board);
    }
    for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) C.b[k].state = 0;
    C.headline[0] = 0;
}

static void twist_names(unsigned t, char *out, size_t cap) {
    out[0] = 0;
    for (int i = 0; i < ACR_GEN1_TW_COUNT; ++i)
        if (t & (1u << i)) {
            if (out[0]) SDL_strlcat(out, " + ", cap);
            SDL_strlcat(out, acr_gen1_challenge_twist_name(i), cap);
        }
}

const char *challenges_headline(void) {
    pick();
    if (!C.have[0]) return NULL;
    if (!C.headline[0]) {
        char tw[64];
        twist_names(C.ch[0].twists, tw, sizeof tw);
        SDL_snprintf(C.headline, sizeof C.headline, "DAILY CHALLENGE: %s %s, %s", C.ch[0].mission, C.name[0], tw);
    }
    return C.headline;
}

/* ---- boards ---- */
static void fetch(int k) {
    board *b = &C.b[k];
    if (b->req) { relay_free(b->req); b->req = NULL; }
    if (!C.have[k] || !relay_url()[0]) { b->state = 3; return; }
    char path[64];
    SDL_snprintf(path, sizeof path, "/v1/challenge/%s", C.ch[k].board);
    b->req = relay_start("GET", path, NULL, NULL);
    b->state = b->req ? 1 : 3;
}
static void board_poll(int k) {
    board *b = &C.b[k];
    if (b->state != 1 || !b->req) return;
    int status = 0;
    const char *body = NULL;
    if (!relay_done(b->req, &status, &body)) return;
    b->state = 3;
    if (status == 200 && body) {
        b->players = b->clears = b->n = 0;
        for (const char *line = body; line && *line; ) {
            const char *nl = SDL_strchr(line, '\n');
            char l[96];
            const size_t n = nl ? (size_t)(nl - line) : SDL_strlen(line);
            SDL_strlcpy(l, line, n + 1 < sizeof l ? n + 1 : sizeof l);
            int a = 0, ap = 0, off = 0;
            if (SDL_sscanf(l, "players %d", &a) == 1) { b->players = a; b->state = 2; }
            else if (SDL_sscanf(l, "clears %d", &a) == 1) b->clears = a;
            else if (b->n < BEST_SHOWN && SDL_sscanf(l, "best %d %d %n", &a, &ap, &off) >= 2 && off > 0) {
                b->best[b->n].ms = a;
                b->best[b->n].ap = ap;
                SDL_strlcpy(b->best[b->n].pilot, l + off, sizeof b->best[0].pilot);
                ++b->n;
            }
            line = nl ? nl + 1 : NULL;
        }
    }
    relay_free(b->req);
    b->req = NULL;
}

/* ---- runs to the relay ---- */
static void post_poll(void) {
    if (C.preq) {
        int status = 0;
        const char *body = NULL;
        if (!relay_done(C.preq, &status, &body)) return;
        if (status == 200 && body) {
            int rank = 0, of = 0;
            const char *r = SDL_strstr(body, "rank="), *o = SDL_strstr(body, "of=");
            if (r) rank = SDL_atoi(r + 5);
            if (o) of = SDL_atoi(o + 3);
            for (int i = 0; i < C.nm; ++i)
                if (!SDL_strcmp(C.m[i].board, C.post_board)) { C.m[i].rank = rank; C.m[i].of = of; }
            save();
            for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k)
                if (C.have[k] && !SDL_strcmp(C.ch[k].board, C.post_board)) fetch(k);
            SDL_Log("challenges: %s: rank %d of %d", C.post_board, rank, of);
        } else if (status >= 400 && status < 500) SDL_Log("challenges: the relay refused a run (%d): %s", status, body ? body : "");
        if (status == 200 || (status >= 400 && status < 500)) C.post[0] = 0;
        else C.wait_until = SDL_GetTicks() + RETRY_MS;
        relay_free(C.preq);
        C.preq = NULL;
        return;
    }
    if (!C.post[0] || SDL_GetTicks() < C.wait_until || !relay_url()[0]) return;
    C.preq = relay_start("POST", "/v1/challenge", C.post, NULL);
    if (!C.preq) C.wait_until = SDL_GetTicks() + RETRY_MS;
}

void challenges_poll(void) {
    post_poll();
    for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) board_poll(k);
}

int32_t challenges_fight_over(const acr_gen1_challenge *c, int cleared, int time_ms, int ap_pct, const char *pilot) {
    mine *x = mine_of(c->key, c->board, 1);
    ++x->tries;
    int32_t bonus = 0;
    if (cleared) {
        const int better = !x->best_ms || time_ms < x->best_ms || (time_ms == x->best_ms && ap_pct > x->best_ap);
        if (better && time_ms > 0) { x->best_ms = time_ms; x->best_ap = ap_pct; }
        if (!x->paid) { x->paid = 1; bonus = c->bonus; }
    }
    save();
    SDL_Log("challenges: %s %s: %s in %d ms, AP %d%%, bonus %d C", c->board, c->kind ? "weekly" : "daily",
            cleared ? "cleared" : "failed", time_ms, ap_pct, (int)bonus);
    /* The board: a clear needs a real time (the relay refuses quicker ones). */
    char *id = C.id ? C.id() : NULL;
    if (id && relay_url()[0] && (!cleared || time_ms >= 10000)) {
        if (!id[0]) {   /* the save's player id, as results.c makes it */
            SDL_snprintf(id, 17, "%08x%08x", (unsigned)SDL_rand_bits(), (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicks()));
            if (C.changed) C.changed();
        }
        char name[24];
        int k = 0;
        for (const char *p = pilot ? pilot : ""; *p && k < 20; ++p)
            if (*p != '\n' && *p != '\r' && *p != '=') name[k++] = *p;
        name[k] = 0;
        SDL_snprintf(C.post, sizeof C.post, "player=%s\nboard=%s\ncleared=%d\ntime_ms=%d\nap_pct=%d\npilot=%s\n",
                     id, c->board, cleared ? 1 : 0, cleared ? time_ms : (time_ms > 0 ? time_ms : 0),
                     ap_pct < 0 ? 0 : ap_pct > 100 ? 100 : ap_pct, name);
        SDL_strlcpy(C.post_board, c->board, sizeof C.post_board);
        C.wait_until = 0;
    }
    return bonus;
}

/* ---- the screen ---- */
void challenges_open(void) {
    pick();
    for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) fetch(k);
    if (!C.have[C.cur]) C.cur = 0;
}

const char *challenges_mission_of(int k) { return k >= 0 && k < ACR_GEN1_CHAL_KINDS && C.have[k] ? C.ch[k].mission : NULL; }
void challenges_set_flyable(int k, int ok) { if (k >= 0 && k < ACR_GEN1_CHAL_KINDS) C.flyable[k] = ok; }

const acr_gen1_challenge *challenges_chosen(void) { return C.have[C.cur] ? &C.ch[C.cur] : NULL; }

int challenges_input(garage_action a) {
    if (a == GA_UP || a == GA_DOWN) { C.cur ^= 1; return CH_NONE; }
    if (a == GA_CANCEL) return CH_LEAVE;
    if (a == GA_EXTRA) { for (int k = 0; k < ACR_GEN1_CHAL_KINDS; ++k) fetch(k); return CH_NONE; }
    if (a == GA_OK) return C.have[C.cur] ? CH_FLY : CH_NONE;
    return CH_NONE;
}

static void clock_text(int ms, char *out, size_t cap) {
    if (ms <= 0) { SDL_strlcpy(out, "-", cap); return; }
    SDL_snprintf(out, cap, "%d:%02d.%d", ms / 60000, ms / 1000 % 60, ms / 100 % 10);
}
static void money(long v, char *out, size_t cap) {
    char t[32];
    int n = 0, k = 0;
    unsigned long u = (unsigned long)(v < 0 ? 0 : v);
    do { if (k && k % 3 == 0) t[n++] = ','; t[n++] = (char)('0' + u % 10u); u /= 10u; ++k; } while (u && n < 28);
    size_t o = 0;
    for (int i = n - 1; i >= 0 && o + 1 < cap; --i) out[o++] = t[i];
    out[o] = 0;
}
static void text_right(float rx, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text(rx - 8.0f * (float)SDL_strlen(t), y, t, r, g, b);
}

/* Screen motion (ui_motion.h): g_mo is the milliseconds since the page opened. */
static int g_mo;

static void draw_one(int k, float x, float y, float w) {
    const acr_gen1_challenge *c = &C.ch[k];
    const int on = C.cur == k;
    const uint64_t now = SDL_GetTicks();
    const int mo = g_mo - 180 * k;   /* the weekly card opens just after the daily one */
    ui_panel(x - 16, y, w + 32, 182);
    ui_motion_sweep(x - 14, y + 2, w + 28, 178, mo);
    if (on && ui_motion_on()) ui_motion_corners(x - 20, y - 4, w + 40, 190, now, 0xff, 0xec, 0xc8);
    if (mo < 0) return;
    float ly = y + 10;
    if (on) ui_select(x - 6, ly - 3, w + 12, 14);
    static const uint8_t hi[3] = { HILITE }, wh[3] = { WHITE };
    const uint8_t *tc = on ? hi : wh, *rc = tc;
    acr_hud_text(x, ly, k ? "WEEKLY CHALLENGE" : "DAILY CHALLENGE", tc[0], tc[1], tc[2]);
    int32_t left = C.ends_s[k] - (int32_t)((SDL_GetTicks() - C.picked_at) / 1000);
    if (left < 0) left = 0;
    char t[96];
    if (left >= 86400) SDL_snprintf(t, sizeof t, "ENDS IN %dD %dH", (int)(left / 86400), (int)(left / 3600 % 24));
    else SDL_snprintf(t, sizeof t, "ENDS IN %dH %02dM", (int)(left / 3600), (int)(left / 60 % 60));
    text_right(x + w, ly, t, rc[0], rc[1], rc[2]);
    if (ui_motion_on()) {   /* the clock is running: a tick beside it and a bar that drains each second */
        const float tx = x + w - 8.0f * (float)SDL_strlen(t), u = 1.0f - (float)(now % 1000u) / 1000.0f;
        acr_hud_rect(tx - 12, ly + 1, 6, 6, rc[0], rc[1], rc[2], (now / 500) % 2 ? 255 : 90, 1);
        acr_hud_rect(tx, ly + 11, (x + w - tx) * u, 1, rc[0], rc[1], rc[2], 200, 1);
    }
    ly += 20;
    if (!C.have[k]) { acr_hud_text(x, ly, "NO MISSION CAN BE A CHALLENGE ON THIS BUILD.", BAD); return; }
    SDL_snprintf(t, sizeof t, "%s  %s", c->mission, C.name[k]);
    acr_hud_text(x, ly, t, WHITE);
    if (!C.flyable[k]) text_right(x + w, ly, "NEEDS ITS DISC IMPORTED", BAD);
    ly += 16;
    for (int i = 0; i < ACR_GEN1_TW_COUNT; ++i)
        if (c->twists & (1u << i)) {
            char clk[48];
            const char *line = acr_gen1_challenge_twist_line(i);
            if ((1u << i) == ACR_GEN1_TW_CLOCK && C.clock_s[k] > 0) {
                SDL_snprintf(clk, sizeof clk, "CLEAR IT WITHIN %d:%02d.", C.clock_s[k] / 60, C.clock_s[k] % 60);
                line = clk;
            }
            SDL_snprintf(t, sizeof t, "%-16s%s", acr_gen1_challenge_twist_name(i), line);
            acr_hud_text(x, ly, t, BAD);
            ly += 14;
        }
    if (!(c->twists & (c->twists - 1))) ly += 14;   /* one twist: keep the rows below in place */
    const mine *me = mine_of(c->key, c->board, 0);
    char b[24];
    money(ui_motion_count(c->bonus, mo, 200, 700), b, sizeof b);   /* the bonus counts up */
    SDL_snprintf(t, sizeof t, "FIRST CLEAR BONUS %s C", b);
    acr_hud_text(x, ly + 4, t, WHITE);
    if (me && me->paid) text_right(x + w, ly + 4, "PAID", GOOD);
    ly += 20;
    if (me && me->best_ms) {
        char ct[16];
        clock_text(me->best_ms, ct, sizeof ct);
        if (me->rank > 0) SDL_snprintf(t, sizeof t, "YOUR BEST %s  AP %d%%  RANK #%d OF %d", ct, me->best_ap, me->rank, me->of);
        else SDL_snprintf(t, sizeof t, "YOUR BEST %s  AP %d%%", ct, me->best_ap);
        acr_hud_text(x, ly, t, GOOD);
    } else if (me && me->tries) {
        SDL_snprintf(t, sizeof t, "NOT CLEARED YET (%d TR%s)", me->tries, me->tries == 1 ? "Y" : "IES");
        acr_hud_text(x, ly, t, WHITE);
    } else acr_hud_text(x, ly, "NOT FLOWN YET", WHITE);
    ly += 18;
    /* the board */
    const board *bd = &C.b[k];
    if (bd->state == 1) {
        acr_hud_text(x, ly, "LEADERBOARD: ASKING RAVEN NET...", WHITE);
        if (ui_motion_on()) ui_motion_signal(x + 33 * 8.0f, ly - 2, now, WHITE);
    }
    else if (bd->state != 2) acr_hud_text(x, ly, "LEADERBOARD: OFFLINE", WHITE);
    else if (!bd->n) {
        SDL_snprintf(t, sizeof t, "LEADERBOARD: NO CLEARS YET (%d PILOT%s TRIED)", bd->players, bd->players == 1 ? "" : "S");
        acr_hud_text(x, ly, t, WHITE);
    } else {
        SDL_snprintf(t, sizeof t, "LEADERBOARD  %d PILOT%s, %d CLEARED", bd->players, bd->players == 1 ? "" : "S", bd->clears);
        acr_hud_text(x, ly, t, WHITE);
        for (int i = 0; i < bd->n && i < (c->twists & (c->twists - 1) ? 3 : 4); ++i) {
            char ct[16];
            clock_text(bd->best[i].ms, ct, sizeof ct);
            SDL_snprintf(t, sizeof t, "%d. %-20s %9s  AP %3d%%", i + 1, bd->best[i].pilot, ct, bd->best[i].ap);
            const int rm = mo - 500 - 120 * i;   /* the board comes in place by place */
            if (i == 0) ui_motion_text(x + 8, ly + 13.0f * (float)(i + 1), t, 8, HILITE, rm, 160);
            else ui_motion_text(x + 8, ly + 13.0f * (float)(i + 1), t, 8, WHITE, rm, 160);
        }
    }
}

void challenges_draw(float hud_w) {
    const float w = SDL_max(560.0f, SDL_min(hud_w - 80.0f, 640.0f));
    const float x = (hud_w - w) * 0.5f;
    static ui_motion s_mo;
    g_mo = ui_motion_ms(&s_mo, 0);
    draw_one(ACR_GEN1_CHAL_DAILY, x, 50, w);
    draw_one(ACR_GEN1_CHAL_WEEKLY, x, 240, w);
}
