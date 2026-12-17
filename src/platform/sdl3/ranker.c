/* The ACR Ranker (ranker.h, docs/RANKINGS.md). */
#include "ranker.h"
#include "controls.h"

#include <stdio.h>
#include <string.h>

#include "pref_path.h"
#include "arena.h"
#include "net_relay.h"
#include "../../gen1/acr_gen1_rank.h"
#include "../../net/acr_replay.h"
#include "../../render/acr_render.h"

#define RANK_STAGE  27      /* Green Silo (owner, 2026-12-03) */
#define RANK_ROUNDS 5
#define RANK_ROUNDS_STR "5"   /* keep with RANK_ROUNDS */
#define MAX_WORKERS 8
#define TXT_S 16.0f         /* the smallest size a 4:3 CRT at 480 lines reads (as the arena's) */
#define TXT_L 24.0f
#define ROWS_SHOWN  12
#define AGAIN_MS    (30u * 60u * 1000u)   /* left open: a new run every 30 minutes (live rankings, 2026-12-16) */
#define BOUTS_SENT  30                    /* this run's fights sent with the ranks (the relay keeps 30) */

typedef enum { R_KEY, R_CHECK, R_FETCH, R_FIGHT, R_UPLOAD, R_DONE, R_ERROR } r_state;

typedef struct worker {
    SDL_Process *p;
    char line[512];
    int len;
    int pairs, done;            /* its share, and how many came back (results and errors) */
    char now[2][ACR_GEN1_RANK_CODE];   /* the pair it is on (the one after its last result) */
    int first;                  /* its first pair's index in g_pairs */
    int alive;
} worker;

static struct {
    SDL_Window *w;
    char import_dir[1200], exe[1200], folder[1200];
    char key[128];
    r_state st;
    char msg[160];              /* the ERROR screen's text, or the status line */
    relay_req *req;
    int builds, left_out;
    char codes[ACR_GEN1_RANK_BUILDS][ACR_GEN1_RANK_CODE];
    int missing, done, failed;
    Uint64 fight_start, last_save;
    worker wk[MAX_WORKERS];
    int workers;
    acr_gen1_rank_row rows[ACR_GEN1_RANK_BUILDS];
    int top;                    /* the table's first row shown */
    int uploaded;               /* builds ranked in the upload */
    int running;
    Uint64 finished_at;         /* when the last run ended (done or error): the next starts AGAIN_MS later */
    int nbout;                  /* this run's fights, newest last (sent as BOUT lines) */
    acr_gen1_rank_result bout[BOUTS_SENT];
} R;

static acr_gen1_rank_cache g_cache;
static char g_pairs[ACR_GEN1_RANK_RESULTS][2][ACR_GEN1_RANK_CODE];

static void path(char *out, size_t size, const char *name) { SDL_snprintf(out, size, "%s%s", R.folder, name); }

/* pick 1 (owner, 2026-12-06): each pair on a stage both pilots know, Green
 * Silo first; results from before it are fought again once */
static const acr_gen1_rank_key k_key = { ACR_REPLAY_RULES, RANK_STAGE, RANK_ROUNDS, 1 };

static void save_results(void) {
    static char text[ACR_GEN1_RANK_RESULTS * 48 + 512];
    const size_t n = acr_gen1_rank_cache_write(&g_cache, text, sizeof text);
    char p[1300];
    path(p, sizeof p, "results.txt");
    if (n < sizeof text) SDL_SaveFile(p, text, n);
}

static void fail(const char *why) {
    SDL_strlcpy(R.msg, why, sizeof R.msg);
    R.st = R_ERROR;
    SDL_Log("ranker: %s", why);
}

/* ---- the key ---- */

static int key_ok(const char *k) {
    const size_t n = SDL_strlen(k);
    if (n < 16 || n >= sizeof R.key) return 0;
    for (const char *c = k; *c; ++c) if ((unsigned char)*c < 0x21 || (unsigned char)*c > 0x7e) return 0;
    return 1;
}

static void key_from_clipboard(void) {
    char *t = SDL_GetClipboardText();
    char k[256] = "";
    if (t) {   /* the text, without the spaces and line breaks a copy picks up */
        const char *a = t;
        while (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n') ++a;
        SDL_strlcpy(k, a, sizeof k);
        size_t n = SDL_strlen(k);
        while (n && (k[n - 1] == ' ' || k[n - 1] == '\t' || k[n - 1] == '\r' || k[n - 1] == '\n')) k[--n] = 0;
    }
    SDL_free(t);
    if (!key_ok(k)) { SDL_strlcpy(R.msg, "THE CLIPBOARD HAS NO KEY IN IT. COPY THE KEY, THEN TRY AGAIN.", sizeof R.msg); return; }
    SDL_strlcpy(R.key, k, sizeof R.key);
    R.req = relay_start_admin("GET", "/v1/admin/check", NULL, R.key);
    if (!R.req) { SDL_strlcpy(R.msg, "THE RELAY CAN'T BE ASKED FROM HERE.", sizeof R.msg); return; }
    R.msg[0] = 0;
    R.st = R_CHECK;
}

/* ---- the list and the pairs ---- */

static void start_fetch(void) {
    R.nbout = 0;
    R.req = relay_start("GET", "/v1/community", NULL, NULL);
    if (!R.req) { fail("NO RELAY IS SET IN THIS BUILD."); return; }
    R.st = R_FETCH;
}

static void start_upload(void) {
    acr_gen1_rank_table(&g_cache, (const char (*)[ACR_GEN1_RANK_CODE])R.codes, R.builds, R.rows);
    static char text[ACR_GEN1_RANK_BUILDS * 40 + BOUTS_SENT * 48 + 64];
    size_t at = (size_t)SDL_snprintf(text, sizeof text, "# ACR Ranker, rules %d\n", ACR_REPLAY_RULES);
    R.uploaded = 0;
    for (int i = 0; i < R.builds; ++i) {   /* CODE RANK WINS LOSSES DRAWS (worker.js parseRanks) */
        const acr_gen1_rank_row *w = &R.rows[i];
        if (w->unrated || at >= sizeof text) continue;
        at += (size_t)SDL_snprintf(text + at, sizeof text - at, "%s %d %d %d %d\n", w->code, w->rank, w->wins, w->losses, w->draws);
        ++R.uploaded;
    }
    /* live rankings (2026-12-16): this run's fights, newest first, so players
     * read "X BEAT Y 3-1" in their COMMUNITY ARENA mail */
    for (int i = R.nbout - 1; i >= 0 && at < sizeof text; --i) {
        const acr_gen1_rank_result *b = &R.bout[i];
        at += (size_t)SDL_snprintf(text + at, sizeof text - at, "BOUT %s %s %d %d %d\n", b->a, b->b, b->wins_a, b->wins_b, b->draws);
    }
    R.req = relay_start_admin("POST", "/v1/admin/ranks", text, R.key);
    if (!R.req) { fail("THE RANKS COULD NOT BE SENT."); return; }
    R.st = R_UPLOAD;
}

static int spawn(worker *k, int index) {
    char pairs[1300], list[1300], home[1300], tag[32];
    SDL_snprintf(tag, sizeof tag, "pairs-%d.txt", index);
    path(pairs, sizeof pairs, tag);
    path(list, sizeof list, "list.txt");
    SDL_snprintf(tag, sizeof tag, "work-%d", index);
    path(home, sizeof home, tag);
    /* its share of the pairs */
    static char text[ACR_GEN1_RANK_RESULTS * 24];
    size_t at = 0;
    for (int i = k->first; i < R.missing && at + 40 < sizeof text; i += R.workers)
        at += (size_t)SDL_snprintf(text + at, sizeof text - at, "%s %s\n", g_pairs[i][0], g_pairs[i][1]);
    if (!SDL_SaveFile(pairs, text, at)) return 0;
    const char *args[] = { R.exe, R.import_dir, "--rank-pairs", pairs, "--rank-rounds", RANK_ROUNDS_STR, "--rank-stage", "27", NULL };
    SDL_Environment *env = SDL_CreateEnvironment(true);
    if (!env) return 0;
    SDL_SetEnvironmentVariable(env, "ACR_COMMUNITY_FILE", list, true);
    SDL_SetEnvironmentVariable(env, "ACR_PREF_DIR", home, true);     /* never the player's saves */
    SDL_SetEnvironmentVariable(env, "ACR_HIDDEN", "1", true);
    SDL_SetEnvironmentVariable(env, "ACR_WINDOW", "160x120", true);
    SDL_SetEnvironmentVariable(env, "ACR_FAST_CARD", "1", true);
    SDL_SetEnvironmentVariable(env, "SDL_AUDIODRIVER", "dummy", true);
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);   /* (Windows: no console window) */
    k->p = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    if (!k->p) { SDL_Log("ranker: can't start %s: %s", R.exe, SDL_GetError()); return 0; }
    k->alive = 1;
    k->len = 0;
    return 1;
}

static void start_fights(const char *list_text) {
    char p[1300];
    path(p, sizeof p, "list.txt");
    if (!SDL_SaveFile(p, list_text, SDL_strlen(list_text))) { fail("THE LIST COULD NOT BE SAVED."); return; }
    R.builds = arena_rank_use_list(list_text);
    R.left_out = arena_rank_dropped();
    if (R.builds > ACR_GEN1_RANK_BUILDS) R.builds = ACR_GEN1_RANK_BUILDS;
    for (int i = 0; i < R.builds; ++i) SDL_strlcpy(R.codes[i], arena_rank_code(i), sizeof R.codes[i]);
    /* what was fought before (under these rules), minus builds that left */
    path(p, sizeof p, "results.txt");
    char *old = (char *)SDL_LoadFile(p, NULL);
    acr_gen1_rank_cache_read(&g_cache, old, &k_key);
    SDL_free(old);
    acr_gen1_rank_prune(&g_cache, (const char (*)[ACR_GEN1_RANK_CODE])R.codes, R.builds);
    {   /* an entry changed under its code (a re-submitted AI pilot): fought again */
        static uint32_t fps[ACR_GEN1_RANK_BUILDS];
        static char fp_text[ACR_GEN1_RANK_BUILDS * 32];
        path(p, sizeof p, "builds.txt");
        char *was = (char *)SDL_LoadFile(p, NULL);
        for (int i = 0; i < R.builds; ++i) {
            fps[i] = arena_rank_fp(i);
            if (acr_gen1_rank_changed(was, R.codes[i], fps[i])) {
                SDL_Log("ranker: %s changed since the last run: its fights again", R.codes[i]);
                acr_gen1_rank_forget(&g_cache, R.codes[i]);
            }
        }
        SDL_free(was);
        const size_t n = acr_gen1_rank_fps_write((const char (*)[ACR_GEN1_RANK_CODE])R.codes, fps, R.builds, fp_text, sizeof fp_text);
        if (n < sizeof fp_text) SDL_SaveFile(p, fp_text, n);
    }
    save_results();
    R.missing = acr_gen1_rank_missing(&g_cache, (const char (*)[ACR_GEN1_RANK_CODE])R.codes, R.builds,
                                      g_pairs, ACR_GEN1_RANK_RESULTS);
    R.done = R.failed = 0;
    SDL_Log("ranker: %d builds (%d left out), %d results kept, %d pairs to fight",
            R.builds, R.left_out, g_cache.count, R.missing);
    if (!R.missing) { start_upload(); return; }
    int cores = SDL_GetNumLogicalCPUCores();
    R.workers = cores > 2 ? cores - 1 : 1;   /* a core left for the window and the PC */
    if (R.workers > MAX_WORKERS) R.workers = MAX_WORKERS;
    if (R.workers > R.missing) R.workers = R.missing;
    SDL_zeroa(R.wk);
    for (int i = 0; i < R.workers; ++i) {
        worker *k = &R.wk[i];
        k->first = i;
        k->pairs = (R.missing - i + R.workers - 1) / R.workers;
        memcpy(k->now, g_pairs[i], sizeof k->now);
        if (!spawn(k, i)) { fail("THE GAME COULD NOT BE STARTED FOR THE FIGHTS."); return; }
    }
    R.fight_start = R.last_save = SDL_GetTicks();
    R.st = R_FIGHT;
}

/* One line of a worker's output. */
static void worker_line(worker *k, const char *line) {
    acr_gen1_rank_result r;
    if (acr_gen1_rank_parse_line(line, &r)) {
        acr_gen1_rank_add(&g_cache, &r);
        if (R.nbout == BOUTS_SENT) { SDL_memmove(&R.bout[0], &R.bout[1], sizeof R.bout[0] * (BOUTS_SENT - 1)); --R.nbout; }
        R.bout[R.nbout++] = r;
        ++k->done; ++R.done;
    } else if (!SDL_strncmp(line, "RANK-ERROR", 10)) {
        ++k->done; ++R.done; ++R.failed;
        SDL_Log("ranker: %s", line);
    } else return;
    const int next = k->first + k->done * R.workers;
    if (next < R.missing) memcpy(k->now, g_pairs[next], sizeof k->now);
}

static void poll_workers(void) {
    int alive = 0;
    for (int i = 0; i < R.workers; ++i) {
        worker *k = &R.wk[i];
        if (!k->alive) continue;
        int code = 0;
        const int ended = SDL_WaitProcess(k->p, false, &code);   /* asked first: once it has ended, the read below takes the rest */
        SDL_IOStream *out = SDL_GetProcessOutput(k->p);
        char buf[1024];
        size_t n;
        while (out && (n = SDL_ReadIO(out, buf, sizeof buf)) > 0)
            for (size_t c = 0; c < n; ++c) {
                if (buf[c] == '\n' || k->len + 1 >= (int)sizeof k->line) {
                    k->line[k->len] = 0;
                    worker_line(k, k->line);
                    k->len = 0;
                } else if (buf[c] != '\r') k->line[k->len++] = buf[c];
            }
        if (ended) {
            if (k->len) { k->line[k->len] = 0; worker_line(k, k->line); k->len = 0; }
            if (k->done < k->pairs) {   /* it stopped early: those pairs stay unfought (the builds show as NEW) */
                SDL_Log("ranker: fight process %d stopped with %d of %d pairs done (exit %d)", i, k->done, k->pairs, code);
                R.failed += k->pairs - k->done;
                R.done += k->pairs - k->done;
            }
            SDL_DestroyProcess(k->p);
            k->p = NULL;
            k->alive = 0;
        } else ++alive;
    }
    if (SDL_GetTicks() - R.last_save > 2000) { save_results(); R.last_save = SDL_GetTicks(); }
    if (!alive) { save_results(); start_upload(); }
}

static void stop_workers(void) {
    for (int i = 0; i < R.workers; ++i)
        if (R.wk[i].alive) {
            SDL_KillProcess(R.wk[i].p, true);
            SDL_WaitProcess(R.wk[i].p, true, NULL);
            SDL_DestroyProcess(R.wk[i].p);
            R.wk[i].alive = 0;
        }
    if (R.st == R_FIGHT) save_results();
}

/* ---- relay answers ---- */

static void poll_relay(void) {
    int status = 0;
    const char *body = NULL;
    if (!R.req || !relay_done(R.req, &status, &body)) return;
    if (R.st == R_CHECK) {
        if (status == 200) {
            char p[1300];
            path(p, sizeof p, "key.txt");
            SDL_SaveFile(p, R.key, SDL_strlen(R.key));
            relay_free(R.req); R.req = NULL;
            start_fetch();
            return;
        }
        SDL_strlcpy(R.msg, status == 403 ? "THE RELAY SAYS THAT KEY IS WRONG." : "THE RELAY DIDN'T ANSWER. CHECK THE INTERNET.", sizeof R.msg);
        R.key[0] = 0;
        R.st = R_KEY;
    } else if (R.st == R_FETCH) {
        if (status == 200 && body) {
            char *copy = SDL_strdup(body);
            relay_free(R.req); R.req = NULL;
            start_fights(copy ? copy : "");
            SDL_free(copy);
            return;
        }
        fail("THE RELAY DIDN'T SEND THE LIST. CHECK THE INTERNET.");
    } else if (R.st == R_UPLOAD) {
        if (status == 200) { R.st = R_DONE; R.top = 0; }
        else if (status == 403) {   /* the key was changed on the relay: ask again */
            R.key[0] = 0;
            char p[1300];
            path(p, sizeof p, "key.txt");
            SDL_RemovePath(p);
            SDL_strlcpy(R.msg, "THE RELAY NO LONGER TAKES THE SAVED KEY. PASTE THE NEW ONE.", sizeof R.msg);
            R.st = R_KEY;
        } else fail("THE RANKS COULD NOT BE SENT. THE RESULTS ARE KEPT: TRY AGAIN.");
    }
    if (R.req) { relay_free(R.req); R.req = NULL; }
}

/* ---- the screen (480 lines high, for a 4:3 CRT) ---- */

static void text(float x, float y, const char *t, float size, int dim) {
    acr_hud_text_size(x, y, t, size, dim ? 150 : 236, dim ? 160 : 232, dim ? 170 : 214, 255);
}

/* `t` wrapped at 38 characters (16-unit glyphs on the 608-wide area); the y after it. */
static float wrapped(float x, float y, const char *t, int dim) {
    while (*t) {
        int n = (int)SDL_strlen(t);
        if (n > 38) {
            n = 38;
            while (n > 0 && t[n] != ' ') --n;
            if (!n) n = 38;
        }
        char line[48];
        SDL_snprintf(line, sizeof line, "%.*s", n, t);
        text(x, y, line, TXT_S, dim);
        y += 22;
        t += n;
        while (*t == ' ') ++t;
    }
    return y;
}

static void draw(void) {
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(R.w, &pw, &ph);
    acr_render_begin(pw, ph, 18, 22, 28);
    const float W = acr_render_hud(0, 0, pw, ph);
    const float x0 = W * 0.5f - 304;
    char line[160];
    text(x0, 16, "ACR RANKER", TXT_L, 0);
    text(x0 + 264, 22, "COMMUNITY RANKINGS", TXT_S, 1);
    acr_hud_rect(x0, 48, 608, 2, 120, 130, 140, 255, 1);
    float y = 70;
    switch (R.st) {
    case R_KEY:
    case R_CHECK:
        text(x0, y, "FIRST, THE RELAY'S ADMIN KEY.", TXT_S, 0); y += 32;
        text(x0, y, "COPY IT (THE ONE YOU USE ON THE", TXT_S, 1); y += 22;
        text(x0, y, "ADMIN PAGE), THEN PRESS A / ENTER", TXT_S, 1); y += 22;
        text(x0, y, "TO PASTE IT. IT IS KEPT ON THIS PC.", TXT_S, 1); y += 40;
        if (R.st == R_CHECK) text(x0, y, "CHECKING THE KEY WITH THE RELAY...", TXT_S, 0);
        else if (R.msg[0]) wrapped(x0, y, R.msg, 0);
        text(x0, 448, "A / ENTER / CTRL+V: PASTE   B: CLOSE", TXT_S, 1);
        break;
    case R_FETCH:
        text(x0, y, "FETCHING THE COMMUNITY ARENA LIST...", TXT_S, 0);
        break;
    case R_FIGHT: {
        SDL_snprintf(line, sizeof line, "%d BUILDS. NEW PAIRS: %d OF %d", R.builds, R.done, R.missing);
        text(x0, y, line, TXT_S, 0); y += 30;
        /* the bar */
        acr_hud_rect(x0, y, 608, 20, 60, 66, 74, 255, 1);
        const float f = R.missing ? (float)R.done / (float)R.missing : 1.0f;
        acr_hud_rect(x0, y, 608 * f, 20, 232, 168, 36, 255, 1);
        y += 34;
        const Uint64 ms = SDL_GetTicks() - R.fight_start;
        if (R.done > 0) {
            const Uint64 left = ms * (Uint64)(R.missing - R.done) / (Uint64)R.done / 1000;
            SDL_snprintf(line, sizeof line, "TIME LEFT: ABOUT %u:%02u", (unsigned)(left / 60), (unsigned)(left % 60));
        } else SDL_snprintf(line, sizeof line, "TIME LEFT: WORKING IT OUT...");
        text(x0, y, line, TXT_S, 1); y += 22;
        SDL_snprintf(line, sizeof line, "%d CORE%s, GREEN SILO, BEST OF %d", R.workers, R.workers == 1 ? "" : "S", RANK_ROUNDS);
        text(x0, y, line, TXT_S, 1); y += 34;
        for (int i = 0; i < R.workers && y < 430; ++i) {
            const worker *k = &R.wk[i];
            if (!k->alive) continue;
            char a[64], b[64];
            arena_rank_names(k->now[0], a, sizeof a);
            arena_rank_names(k->now[1], b, sizeof b);
            SDL_snprintf(line, sizeof line, "%.16s VS %.16s", a, b);
            text(x0, y, line, TXT_S, 0);
            y += 24;
        }
        text(x0, 448, "B / ESC: STOP. RESULTS ARE KEPT.", TXT_S, 1);
        break;
    }
    case R_UPLOAD:
        text(x0, y, "SENDING THE RANKS TO THE RELAY...", TXT_S, 0);
        break;
    case R_DONE: {
        SDL_snprintf(line, sizeof line, "%d BUILDS RANKED AND SENT.", R.uploaded);
        text(x0, y - 6, line, TXT_S, 0); y += 22;
        if (R.failed) { SDL_snprintf(line, sizeof line, "%d FIGHTS FAILED: THOSE BUILDS ARE NEW.", R.failed); text(x0, y - 6, line, TXT_S, 1); y += 22; }
        text(x0, y, "RANK  AC / PILOT              W-L-D", TXT_S, 1); y += 24;
        for (int i = R.top; i < R.builds && i < R.top + ROWS_SHOWN; ++i) {
            const acr_gen1_rank_row *w = &R.rows[i];
            char who[64], rk[8];
            arena_rank_names(w->code, who, sizeof who);
            if (w->unrated) SDL_strlcpy(rk, "NEW", sizeof rk);
            else SDL_snprintf(rk, sizeof rk, "%d", w->rank);
            SDL_snprintf(line, sizeof line, "%4s  %-22.22s %d-%d-%d", rk, who, w->wins, w->losses, w->draws);
            text(x0, y, line, TXT_S, w->unrated);
            y += 22;
        }
        {   /* left open, it runs again by itself: the rankings stay live */
            const Uint64 since = SDL_GetTicks() - R.finished_at;
            const unsigned left = since >= AGAIN_MS ? 0 : (unsigned)((AGAIN_MS - since) / 1000);
            SDL_snprintf(line, sizeof line, "LEFT OPEN: NEXT RUN IN %u:%02u", left / 60, left % 60);
            text(x0, 418, line, TXT_S, 1);
        }
        text(x0, 448, R.builds > ROWS_SHOWN ? "UP/DOWN: SCROLL   A: AGAIN   B: CLOSE" : "A: AGAIN   B: CLOSE", TXT_S, 1);
        break;
    }
    case R_ERROR:
        wrapped(x0, y, R.msg, 0);
        text(x0, 448, "A: TRY AGAIN   B: CLOSE", TXT_S, 1);
        break;
    }
    {   /* testing aid: ACR_RANKER_SHOT=/tmp/rk saves /tmp/rk-<screen>.bmp the first time each screen is drawn
         * (the fight screen once a few results are in) */
        static int shot_done[R_ERROR + 1];
        const char *shot = SDL_getenv("ACR_RANKER_SHOT");
        if (shot && !shot_done[R.st] && (R.st != R_FIGHT || R.done >= 3) && pw > 0 && ph > 0) {
            shot_done[R.st] = 1;
            SDL_Surface *img = SDL_CreateSurface(pw, ph, SDL_PIXELFORMAT_RGBA32);
            uint8_t *buf = img ? (uint8_t *)SDL_malloc((size_t)pw * (size_t)ph * 4) : NULL;
            if (buf) {
                acr_render_read(pw, ph, buf);
                for (int yy = 0; yy < ph; ++yy)   /* GL rows run bottom up */
                    SDL_memcpy((uint8_t *)img->pixels + (size_t)yy * (size_t)img->pitch, buf + (size_t)(ph - 1 - yy) * (size_t)pw * 4, (size_t)pw * 4);
                char f[1300];
                SDL_snprintf(f, sizeof f, "%s-%d.bmp", shot, (int)R.st);
                SDL_SaveBMP(img, f);
            }
            SDL_free(buf);
            if (img) SDL_DestroySurface(img);
        }
    }
    SDL_GL_SwapWindow(R.w);
}

/* ---- input ---- */

static void press(int ok, int back, int up, int down) {
    if (back) { R.running = 0; return; }
    if (R.st == R_KEY && ok) { key_from_clipboard(); return; }
    if ((R.st == R_DONE || R.st == R_ERROR) && ok) { if (R.key[0]) start_fetch(); else R.st = R_KEY; return; }
    if (R.st == R_DONE && (up || down)) {
        R.top += up ? -1 : 1;
        if (R.top > R.builds - ROWS_SHOWN) R.top = R.builds - ROWS_SHOWN;
        if (R.top < 0) R.top = 0;
    }
}

int ranker_run(SDL_Window *window, const char *import_dir, const char *exe) {
    SDL_zero(R);
    R.w = window;
    SDL_strlcpy(R.import_dir, import_dir, sizeof R.import_dir);
    /* the fight processes are this program; a bare name is found next to it */
    if (SDL_strchr(exe, '/') || SDL_strchr(exe, '\\')) SDL_strlcpy(R.exe, exe, sizeof R.exe);
    else SDL_snprintf(R.exe, sizeof R.exe, "%s%s", SDL_GetBasePath() ? SDL_GetBasePath() : "", exe);
    char *pref = acr_pref_path();
    SDL_snprintf(R.folder, sizeof R.folder, "%sranker/", pref ? pref : "");
    SDL_free(pref);
    SDL_CreateDirectory(R.folder);
    SDL_SetWindowTitle(window, "ACR Ranker");
    char p[1300];
    path(p, sizeof p, "key.txt");
    char *k = (char *)SDL_LoadFile(p, NULL);
    if (k) {
        size_t n = SDL_strlen(k);
        while (n && (k[n - 1] == '\n' || k[n - 1] == '\r' || k[n - 1] == ' ')) k[--n] = 0;
        if (key_ok(k)) SDL_strlcpy(R.key, k, sizeof R.key);
        SDL_free(k);
    }
    /* testing aid: ACR_RANKER_KEY="<key>" stands in for the saved key */
    if (SDL_getenv("ACR_RANKER_KEY") && key_ok(SDL_getenv("ACR_RANKER_KEY"))) SDL_strlcpy(R.key, SDL_getenv("ACR_RANKER_KEY"), sizeof R.key);
    if (R.key[0]) start_fetch();
    else R.st = R_KEY;
    R.running = 1;
    /* testing aid: ACR_RANKER_EXIT=1 closes it once the ranks are sent (or on an error) */
    const int auto_exit = SDL_getenv("ACR_RANKER_EXIT") != NULL;
    while (R.running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) R.running = 0;
            if (e.type == SDL_EVENT_GAMEPAD_ADDED) SDL_OpenGamepad(e.gdevice.which);
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                const SDL_Scancode s = e.key.scancode;
                const int paste = s == SDL_SCANCODE_V && (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI));
                press(s == SDL_SCANCODE_RETURN || s == SDL_SCANCODE_SPACE || paste, s == SDL_SCANCODE_ESCAPE,
                      s == SDL_SCANCODE_UP, s == SDL_SCANCODE_DOWN);
            }
            if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                const int b = e.gbutton.button;
                press(controls_menu_pad(b) == GA_OK, controls_menu_pad(b) == GA_CANCEL || b == SDL_GAMEPAD_BUTTON_BACK,
                      b == SDL_GAMEPAD_BUTTON_DPAD_UP, b == SDL_GAMEPAD_BUTTON_DPAD_DOWN);
            }
        }
        const r_state was = R.st;
        poll_relay();
        if (R.st == R_FIGHT) poll_workers();
        if ((R.st == R_DONE || R.st == R_ERROR) && was != R.st) R.finished_at = SDL_GetTicks();
        /* live rankings (2026-12-16): left open, it fetches the list and
         * fights the new pairs again every 30 minutes */
        if ((R.st == R_DONE || R.st == R_ERROR) && R.key[0] && !auto_exit && SDL_GetTicks() - R.finished_at >= AGAIN_MS) {
            SDL_Log("ranker: 30 minutes since the last run: running again");
            start_fetch();
        }
        if (auto_exit && (R.st == R_DONE || R.st == R_ERROR)) {
            draw();
            SDL_Log("ranker: finished: %s", R.st == R_DONE ? "ranks sent" : R.msg);
            R.running = 0;
        }
        draw();
        SDL_Delay(30);
    }
    stop_workers();
    if (R.req) relay_free(R.req);
    return R.st == R_ERROR ? 1 : 0;
}
