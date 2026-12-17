#include "net_lobby.h"
#include "net_relay.h"

#include <SDL3/SDL.h>

#include <string.h>

#define LIST_EVERY_MS 3000
#define BEAT_EVERY_MS 15000
#define JOINS_EVERY_MS 2000
#define LIST_MAX 24

/* "1.2.3.4:5678" -> net_addr. */
static int parse_addr(const char *s, net_addr *a) {
    unsigned v[5];
    if (SDL_sscanf(s, "%u.%u.%u.%u:%u", &v[0], &v[1], &v[2], &v[3], &v[4]) != 5) return 0;
    for (int i = 0; i < 4; ++i) { if (v[i] > 255) return 0; a->ip[i] = (uint8_t)v[i]; }
    if (v[4] < 1 || v[4] > 65535) return 0;
    a->port = (uint16_t)v[4];
    return 1;
}

/* Names go to the relay on one "key=value" line: no line breaks. */
static void clean(char *out, int size, const char *in) {
    int n = 0;
    for (const char *p = in ? in : ""; *p && n < size - 1; ++p)
        if (*p != '\n' && *p != '\r' && *p != '\t' && *p != '=') out[n++] = *p;
    out[n] = 0;
}

/* ---------------- the list ---------------- */

static struct {
    relay_req *req;
    uint64_t next_ms;
    int state;
    net_found found[LIST_MAX];
    int n;
    uint32_t data;             /* our data check (0: not worked out yet) */
    int data_done;
} L = { .state = LOBBY_LOADING };

static void read_list(const char *body, int build) {
    L.n = 0;
    for (const char *p = body; p && *p && L.n < LIST_MAX;) {
        const char *end = SDL_strchr(p, '\n');
        char line[256];
        const size_t len = end ? (size_t)(end - p) : SDL_strlen(p);
        SDL_snprintf(line, sizeof line, "%.*s", (int)(len < 255 ? len : 255), p);
        p = end ? end + 1 : NULL;
        /* id name pilot mode stage build data addr */
        char *f[8] = {0};
        int k = 0;
        for (char *t = line, *save = NULL; k < 8 && (t = SDL_strtok_r(k ? NULL : t, "\t", &save)); ++k) f[k] = t;
        if (k < 8) continue;
        net_found *g = &L.found[L.n];
        SDL_zerop(g);
        net_addr a;
        if (!parse_addr(f[7], &a)) continue;
        SDL_strlcpy(g->addr, f[7], sizeof g->addr);
        SDL_strlcpy(g->name, f[1], sizeof g->name);
        SDL_strlcpy(g->pilot, f[2], sizeof g->pilot);
        const int mode = SDL_atoi(f[3]);
        g->rogue = mode == 3;
        g->coop_ai = mode == 1 || mode == 2 ? mode : mode == 5 ? 2 : 0;
        g->quick = mode == 4 ? 1 : mode == 5 ? 2 : 0;   /* QUICK MATCH (quick_match.h): versus / co-op against 2 AI */
        g->stage = SDL_atoi(f[4]);
        g->build = SDL_atoi(f[5]);
        g->same_build = g->build == build;          /* both 0: two local builds, as the LAN list does */
        g->same_data = (uint32_t)SDL_strtoul(f[6], NULL, 16) == L.data;
        g->id = (uint32_t)SDL_strtoul(f[0], NULL, 16);
        ++L.n;
    }
}

int lobby_browse(uint64_t now_ms, const char *import_dir, int build, net_found *out, int max, int *count) {
    if (!relay_url()[0]) { *count = 0; return LOBBY_NO_RELAY; }
    if (!L.data_done) { L.data = net_data_check(import_dir); L.data_done = 1; }
    int status;
    const char *body;
    if (L.req && relay_done(L.req, &status, &body)) {
        if (status == 200) { read_list(body, build); L.state = LOBBY_OK; }
        else L.state = LOBBY_UNREACHABLE;
        relay_free(L.req);
        L.req = NULL;
        L.next_ms = now_ms + LIST_EVERY_MS;
    }
    if (!L.req && now_ms >= L.next_ms) {
        L.req = relay_start("GET", "/v1/lobbies", NULL, NULL);
        L.next_ms = now_ms + LIST_EVERY_MS;
    }
    /* Joinable lobbies first (same build and data), newest first within each. */
    int n = 0;
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < L.n && n < max; ++i) {
            const int ok = L.found[i].same_build && L.found[i].same_data;
            if (ok == (pass == 0)) out[n++] = L.found[i];
        }
    *count = n;
    return L.state;
}

/* ---------------- hosting ---------------- */

enum { H_OFF, H_LISTING, H_LISTED, H_FAILED };

static struct {
    int state;
    relay_req *req;            /* the one request in flight (list / beat / joins) */
    int req_kind;              /* 1 create, 2 beat, 3 joins */
    char id[16], key[64];
    uint64_t beat_ms, joins_ms, retry_ms;
    char body[400];            /* the create request (kept for retries) */
    net_addr seen[8];
    int seen_n;
    net_addr joiner;
    char joiner_pilot[NET_NAME + 1];
    int have_joiner;
    char last_pilot[NET_NAME + 1];
} H;

void lobby_host_begin(const lobby_host_info *h) {
    lobby_host_end();
    if (!relay_url()[0]) return;
    char name[NET_NAME + 1], pilot[NET_NAME + 1];
    clean(name, sizeof name, h->name);
    clean(pilot, sizeof pilot, h->pilot);
    SDL_snprintf(H.body, sizeof H.body,
                 "addr=%d.%d.%d.%d:%d\nlan=%s\nname=%s\npilot=%s\nmode=%d\nstage=%d\nbuild=%d\ndata=%08x\n",
                 h->pub.ip[0], h->pub.ip[1], h->pub.ip[2], h->pub.ip[3], h->pub.port, h->lan, name, pilot,
                 h->mode, h->stage, h->build, (unsigned)net_data_check(h->import_dir));
    H.state = H_LISTING;
    H.retry_ms = 0;
}

int lobby_hosting(void) { return H.state != H_OFF; }
uint32_t lobby_host_id(void) { return H.state == H_LISTED ? (uint32_t)SDL_strtoul(H.id, NULL, 16) : 0; }

static void forget_host(void) {
    if (H.req) relay_free(H.req);
    SDL_zero(H);
}

void lobby_host_end(void) {
    if (H.state == H_OFF) return;
    if (H.id[0]) {
        char path[64];
        SDL_snprintf(path, sizeof path, "/v1/lobbies/%s", H.id);
        relay_req *r = relay_start("DELETE", path, NULL, H.key);
        relay_free(r);                         /* fire and forget: it frees itself */
        SDL_Log("netplay: lobby %s closed", H.id);
    }
    forget_host();
}

int lobby_host_poll(uint64_t now_ms, net_addr *joiner, char *pilot, int pilot_size) {
    if (H.state == H_OFF) return 0;
    int status;
    const char *body;
    if (H.req && relay_done(H.req, &status, &body)) {
        if (H.req_kind == 1) {
            if (status == 200) {
                relay_value(body, "id", H.id, sizeof H.id);
                relay_value(body, "key", H.key, sizeof H.key);
                H.state = H.id[0] && H.key[0] ? H_LISTED : H_FAILED;
                H.beat_ms = now_ms + BEAT_EVERY_MS;
                H.joins_ms = now_ms + 500;
                if (H.state == H_LISTED) SDL_Log("netplay: listed as lobby %s", H.id);
            } else {
                H.state = H_FAILED;
                H.retry_ms = now_ms + 10000;   /* try listing again in a while */
                SDL_Log("netplay: could not list the lobby (relay status %d)", status);
            }
        } else if (status == 404) {
            /* The relay forgot us (we were too slow with a beat): list again. */
            H.id[0] = H.key[0] = 0;
            H.state = H_LISTING;
            H.retry_ms = 0;
        } else if (H.req_kind == 3 && status == 200) {
            for (const char *p = body; p && *p;) {
                const char *end = SDL_strchr(p, '\n');
                char line[96];
                const size_t len = end ? (size_t)(end - p) : SDL_strlen(p);
                SDL_snprintf(line, sizeof line, "%.*s", (int)(len < 95 ? len : 95), p);
                p = end ? end + 1 : NULL;
                char *tab = SDL_strchr(line, '\t');
                if (tab) *tab++ = 0;
                net_addr a;
                if (!parse_addr(line, &a)) continue;
                int known = 0;
                for (int i = 0; i < H.seen_n; ++i)
                    if (!memcmp(H.seen[i].ip, a.ip, 4) && H.seen[i].port == a.port) known = 1;
                if (known || H.have_joiner) continue;
                if (H.seen_n < (int)SDL_arraysize(H.seen)) H.seen[H.seen_n++] = a;
                H.joiner = a;
                SDL_strlcpy(H.joiner_pilot, tab ? tab : "", sizeof H.joiner_pilot);
                H.have_joiner = 1;
            }
        }
        relay_free(H.req);
        H.req = NULL;
    }
    if (!H.req) {
        char path[64];
        if (H.state == H_LISTING || (H.state == H_FAILED && H.retry_ms && now_ms >= H.retry_ms)) {
            H.req = relay_start("POST", "/v1/lobbies", H.body, NULL);
            H.req_kind = 1;
            H.state = H_LISTING;
            if (!H.req) { H.state = H_FAILED; H.retry_ms = now_ms + 10000; }
        } else if (H.state == H_LISTED && now_ms >= H.beat_ms) {
            SDL_snprintf(path, sizeof path, "/v1/lobbies/%s/beat", H.id);
            H.req = relay_start("POST", path, "", H.key);
            H.req_kind = 2;
            H.beat_ms = now_ms + BEAT_EVERY_MS;
        } else if (H.state == H_LISTED && now_ms >= H.joins_ms) {
            SDL_snprintf(path, sizeof path, "/v1/lobbies/%s/joins", H.id);
            H.req = relay_start("GET", path, NULL, H.key);
            H.req_kind = 3;
            H.joins_ms = now_ms + JOINS_EVERY_MS;
        }
    }
    if (H.have_joiner) {
        H.have_joiner = 0;
        *joiner = H.joiner;
        if (pilot) SDL_strlcpy(pilot, H.joiner_pilot, (size_t)pilot_size);
        SDL_strlcpy(H.last_pilot, H.joiner_pilot[0] ? H.joiner_pilot : "PLAYER 2", sizeof H.last_pilot);
        return 1;
    }
    return 0;
}

void lobby_host_line(char *out, int size, int *good) {
    *good = 0;
    if (!relay_url()[0]) { SDL_strlcpy(out, "LOBBY: NO LOBBY SERVER IN THIS BUILD. SEND THE BRIEFING.", (size_t)size); return; }
    switch (H.state) {
    case H_LISTED:
        *good = 1;
        if (H.last_pilot[0]) SDL_snprintf(out, (size_t)size, "LOBBY: %s IS JOINING FROM OPEN LOBBIES...", H.last_pilot);
        else SDL_strlcpy(out, "LOBBY: LISTED. PLAYER 2 CAN PICK YOU IN OPEN LOBBIES.", (size_t)size);
        return;
    case H_FAILED:
        SDL_strlcpy(out, "LOBBY: COULDN'T REACH THE LOBBY SERVER. SEND THE BRIEFING (TRYING AGAIN).", (size_t)size);
        return;
    case H_LISTING:
        SDL_strlcpy(out, "LOBBY: LISTING YOU IN OPEN LOBBIES...", (size_t)size);
        return;
    default:
        out[0] = 0;
    }
}

/* ---------------- joining ---------------- */

static struct {
    int on;
    uint32_t id;
    int sent;                  /* 0 not yet, 1 sending, 2 done */
    int state;
    uint64_t retry_ms;
    relay_req *req;
} J;

void lobby_join_begin(uint32_t lobby_id) {
    lobby_join_end();
    J.on = 1;
    J.id = lobby_id;
}

void lobby_join_poll(const net_addr *me, const char *pilot) {
    if (!J.on) return;
    int status;
    const char *body;
    if (J.req && relay_done(J.req, &status, &body)) {
        J.state = status == 200 ? 1 : status == 404 ? -1 : 0;
        SDL_Log("netplay: lobby %08x: %s", (unsigned)J.id, status == 200 ? "the host has our address"
                : status == 404 ? "that lobby has closed" : "the relay didn't answer, trying again");
        J.sent = status == 200 || status == 404 ? 2 : 0;     /* no answer: try again shortly */
        J.retry_ms = SDL_GetTicks() + 2000;
        relay_free(J.req);
        J.req = NULL;
    }
    if (!J.req && !J.sent && me && SDL_GetTicks() >= J.retry_ms) {
        char p[NET_NAME + 1], text[160], path[64];
        clean(p, sizeof p, pilot);
        SDL_snprintf(text, sizeof text, "addr=%d.%d.%d.%d:%d\npilot=%s\n", me->ip[0], me->ip[1], me->ip[2], me->ip[3], me->port, p);
        SDL_snprintf(path, sizeof path, "/v1/lobbies/%08x/join", (unsigned)J.id);
        J.req = relay_start("POST", path, text, NULL);
        if (J.req) J.sent = 1;
        else J.retry_ms = SDL_GetTicks() + 2000;
    }
}

void lobby_join_end(void) {
    if (J.req) relay_free(J.req);
    SDL_zero(J);
}

int lobby_joining(void) { return J.on; }
int lobby_join_state(void) { return J.state; }
