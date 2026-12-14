#include "results.h"

#include <SDL3/SDL.h>

#include "net_relay.h"
#include "pref_path.h"
#include "../../gen1/acr_gen1_faction.h"

#define QUEUE_MAX 40                  /* results waiting to be sent (the oldest go first when full) */
#define RETRY_MS 60000                /* after the relay didn't answer */

static char *(*g_id)(void);
static void (*g_changed)(void);
static char g_queue[QUEUE_MAX][256];
static int g_n, g_loaded;
static relay_req *g_req;
static uint64_t g_wait_until;

void results_bind_player(char *(*id)(void), void (*changed)(void)) { g_id = id; g_changed = changed; }

static void path_of(char *out, size_t size) {
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%sresults-queue.txt", pref ? pref : "");
    SDL_free(pref);
}
/* One result a line, its "key=value" fields joined by '|'. */
static void save(void) {
    char path[512];
    path_of(path, sizeof path);
    if (!g_n) { SDL_RemovePath(path); return; }
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) return;
    for (int i = 0; i < g_n; ++i) SDL_IOprintf(io, "%s\n", g_queue[i]);
    SDL_CloseIO(io);
}
static void load(void) {
    if (g_loaded) return;
    g_loaded = 1;
    char path[512];
    path_of(path, sizeof path);
    size_t size = 0;
    char *t = (char *)SDL_LoadFile(path, &size);
    if (!t) return;
    for (char *line = t; line && *line && g_n < QUEUE_MAX; ) {
        char *nl = SDL_strchr(line, '\n');
        if (nl) *nl = 0;
        if (*line) SDL_strlcpy(g_queue[g_n++], line, sizeof g_queue[0]);
        line = nl ? nl + 1 : NULL;
    }
    SDL_free(t);
}

static int counted(const char *m) {
    if (!SDL_strcmp(m, "P4")) return 1;
    if (m[0] != 'C' || !m[1]) return 0;
    for (const char *p = m + 1; *p; ++p) if (*p < '0' || *p > '9') return 0;
    return SDL_strlen(m) <= 4;
}

void results_add(const char *mission, int side, int client, int against, int cleared, int time_ms, int ap_pct, const char *pilot) {
    if (!mission || !counted(mission) || !acr_faction_key(side)[0]) return;
    if (!relay_url()[0]) return;
    char *id = g_id ? g_id() : NULL;
    if (!id) return;
    if (!id[0]) {   /* the save's player id, as a first build upload makes it (garage_builds.inc) */
        SDL_snprintf(id, 17, "%08x%08x", (unsigned)SDL_rand_bits(), (unsigned)(SDL_rand_bits() ^ (Uint32)SDL_GetTicks()));
        if (g_changed) g_changed();
    }
    load();
    char name[24];
    int k = 0;
    for (const char *p = pilot ? pilot : ""; *p && k < 20; ++p)
        if (*p != '|' && *p != '\n' && *p != '\r' && *p != '=') name[k++] = *p;
    name[k] = 0;
    if (g_n == QUEUE_MAX) { SDL_memmove(g_queue[0], g_queue[1], sizeof g_queue[0] * (QUEUE_MAX - 1)); --g_n; }
    SDL_snprintf(g_queue[g_n++], sizeof g_queue[0], "player=%s|mission=%s|side=%s|client=%s|against=%s|cleared=%d|time_ms=%d|ap_pct=%d|pilot=%s",
                 id, mission, acr_faction_key(side), acr_faction_key(client), acr_faction_key(against), cleared ? 1 : 0,
                 time_ms > 0 ? time_ms : 0, ap_pct < 0 ? 0 : ap_pct > 100 ? 100 : ap_pct, name);
    SDL_Log("results: %s %s %s (%d queued)", mission, acr_faction_key(side), cleared ? "cleared" : "failed", g_n);
    save();
    g_wait_until = 0;
}

void results_poll(void) {
    if (g_req) {
        int status = 0;
        const char *body = NULL;
        if (!relay_done(g_req, &status, &body)) return;
        if (status == 200 || (status >= 400 && status < 500)) {   /* sent, or refused for good (limits, checks): drop it */
            if (status != 200) SDL_Log("results: the relay refused a result (%d): %s", status, body ? body : "");
            if (g_n) { SDL_memmove(g_queue[0], g_queue[1], sizeof g_queue[0] * (size_t)(g_n - 1)); --g_n; save(); }
        } else g_wait_until = SDL_GetTicks() + RETRY_MS;           /* no answer: try again later */
        relay_free(g_req);
        g_req = NULL;
        return;
    }
    if (!g_loaded) { if (!relay_url()[0]) return; load(); }
    if (!g_n || SDL_GetTicks() < g_wait_until) return;
    char body[300];
    SDL_strlcpy(body, g_queue[0], sizeof body);
    for (char *p = body; *p; ++p) if (*p == '|') *p = '\n';
    g_req = relay_start("POST", "/v1/results", body, NULL);
    if (!g_req) g_wait_until = SDL_GetTicks() + RETRY_MS;
}

int results_standings_parse(results_standings *s, const char *text) {
    s->attempts = s->clears = s->nbest = 0;
    SDL_memset(s->side_attempts, 0, sizeof s->side_attempts);
    SDL_memset(s->side_clears, 0, sizeof s->side_clears);
    int got = 0;
    for (const char *line = text; line && *line; ) {
        const char *nl = SDL_strchr(line, '\n');
        char l[96];
        const size_t n = nl ? (size_t)(nl - line) : SDL_strlen(line);
        SDL_strlcpy(l, line, n + 1 < sizeof l ? n + 1 : sizeof l);
        char key[16] = "", a[24] = "", b[24] = "", c[24] = "";
        const int f = SDL_sscanf(l, "%15s %23s %23s %23s", key, a, b, c);
        if (f >= 2 && !SDL_strcmp(key, "attempts")) { s->attempts = SDL_atoi(a); got = 1; }
        else if (f >= 2 && !SDL_strcmp(key, "clears")) s->clears = SDL_atoi(a);
        else if (f >= 4 && !SDL_strcmp(key, "side")) {
            const int sd = acr_faction_from_key(a);
            if (sd) { s->side_attempts[sd] = SDL_atoi(b); s->side_clears[sd] = SDL_atoi(c); }
        } else if (f >= 3 && !SDL_strcmp(key, "best") && s->nbest < RESULTS_BEST) {
            s->best[s->nbest].time_ms = SDL_atoi(a);
            s->best[s->nbest].side = acr_faction_from_key(b);
            /* the pilot: the rest of the line (names may hold spaces) */
            const char *p = l;
            for (int w = 0; w < 3 && *p; ++w) { while (*p && *p != ' ') ++p; while (*p == ' ') ++p; }
            SDL_strlcpy(s->best[s->nbest].pilot, p, sizeof s->best[0].pilot);
            ++s->nbest;
        }
        line = nl ? nl + 1 : NULL;
    }
    return got;
}

static relay_req *g_sreq;
void results_standings_start(results_standings *s, const char *mission) {
    SDL_zerop(s);
    SDL_strlcpy(s->mission, mission, sizeof s->mission);
    if (g_sreq) { relay_free(g_sreq); g_sreq = NULL; }
    if (!counted(mission)) { s->state = 3; return; }
    char path[48];
    SDL_snprintf(path, sizeof path, "/v1/results/%s", mission);
    g_sreq = relay_start("GET", path, NULL, NULL);
    s->state = g_sreq ? 1 : 3;
}
void results_standings_poll(results_standings *s) {
    if (s->state != 1 || !g_sreq) return;
    int status = 0;
    const char *body = NULL;
    if (!relay_done(g_sreq, &status, &body)) return;
    s->state = status == 200 && body && results_standings_parse(s, body) ? 2 : 3;
    relay_free(g_sreq);
    g_sreq = NULL;
}
