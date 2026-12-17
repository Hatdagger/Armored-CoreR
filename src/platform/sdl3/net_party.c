#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#  define _POSIX_C_SOURCE 200112L   /* getaddrinfo under strict C11 */
#endif
#include "net_party.h"
#include "../../net/acr_replay.h"   /* ACR_REPLAY_RULES: both copies run the same fight rules */
#include "../../net/acr_emblem_wire.h"

#include <SDL3/SDL.h>
#include <string.h>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  include <winsock2.h>
#  include <ws2tcpip.h>
typedef SOCKET sock_t;
#  define BAD_SOCK INVALID_SOCKET
#  define close_sock closesocket
#else
#  include <arpa/inet.h>
#  include <errno.h>
#  include <fcntl.h>
#  include <netdb.h>
#  include <netinet/in.h>
#  include <sys/socket.h>
#  include <unistd.h>
typedef int sock_t;
#  define BAD_SOCK (-1)
#  define close_sock close
#endif

#define VERSION 7   /* 2: the co-op mission's id in SEAT (2026-12-12); 3: the host's FIGHT INTRO in SEAT;
                       4: a versus mission's flag in SEAT (2026-12-13); 5: the players' emblems (2026-12-15);
                       6: the co-op Arena ("A<arena>.<rank>" in the mission id, 2026-12-15: an older copy
                       would fly it as a versus match); 7: the host's own AI wingmen in SEAT (2026-12-17:
                       an older copy would pick other Ravens and fall out of step) */
enum { P_JOIN = 1, P_SEAT = 2, P_ENTRY = 3, P_REFUSE = 4, P_LEAVE = 5, P_EMBLEM = 6, P_EMB_ASK = 7 };

/* The players' emblems (2026-12-15): each member names its emblem picture
 * (acr_emblem_wire.h) by length and check; the picture itself goes in
 * EMBLEM packets of EMB_CHUNK bytes, asked for by whoever lacks them:
 *   SEAT  (host -> guest) ends with the chunks of the guest's own emblem the
 *         host still lacks; the guest sends those.
 *   JOIN  (guest -> host) ends with one seat whose emblem the guest lacks and
 *         the chunks it lacks; the host sends those.
 * At most EMB_PER_ASK chunks an answer (about 32 KB a second a guest). The
 * match doesn't wait for them: what is still missing at the start is asked
 * for during the match with EMB_ASK (seat, chunks) every JOIN_EVERY, the
 * host asking each guest for its own, a guest asking the host for anyone's,
 * EMB_PER_ASK_MATCH chunks an answer; the AC wears its emblem once it's
 * whole. */
#define EMB_CHUNK   1000
#define EMB_CHUNKS  ((ACR_EMBLEM_WIRE_MAX + EMB_CHUNK - 1) / EMB_CHUNK)
#define EMB_PER_ASK 8
#define EMB_PER_ASK_MATCH 3
_Static_assert(EMB_CHUNKS <= 32, "emblem chunks fit a 32-bit mask");
enum { R_DATA = 1, R_BUILD = 2, R_FULL = 3, R_STARTED = 4 };

#define PKT_MAX      1400
#define HELD_MAX     1024
#define JOIN_EVERY   250    /* ms between a guest's JOINs */
#define LOBBY_QUIET  5000   /* host: a guest not heard for this long leaves the lobby */
#define GO_WAIT      5000   /* host: the longest wait for every guest to start */
#define HOST_QUIET   10000  /* guest: the host not heard for this long: failed */
#define FIRST_WAIT   15000  /* guest: no answer at all */

typedef struct net_addr4 { uint8_t ip[4]; uint16_t port; } net_addr4;

typedef struct member {
    int used;
    net_addr4 addr;
    int parts[NET_PARTS];
    char name[NET_NAME + 1], pilot[NET_NAME + 1];
    uint8_t paint[NET_PAINT];
    uint64_t heard_ms;
    uint32_t have_ver;            /* host: the roster version this guest holds whole */
    int went;                     /* host: its match packets have come */
    int emb_len;                  /* its emblem picture (0: none) */
    uint32_t emb_check, emb_have; /* emb_have: the chunks held */
    uint8_t emb[ACR_EMBLEM_WIRE_MAX];
} member;

static uint32_t emb_all(int len) {
    const int n = (len + EMB_CHUNK - 1) / EMB_CHUNK;
    return n >= 32 ? 0xFFFFFFFFu : (1u << n) - 1u;
}

typedef struct held { uint64_t due; net_addr4 to; int len; uint8_t data[PKT_MAX]; } held;

struct net_party {
    sock_t s;
    int host, state;
    char error[300];
    const char *import_dir;
    uint32_t data_hash;
    int build;
    net_addr4 host_addr;          /* guest */
    char join[256];
    int port;
    /* the roster (host: decides; guest: as the host says) */
    member m[NET_PARTY_SEATS];
    int players, fighters, teams, stage;
    char mission[NET_PARTY_MISSION];
    int intro;                    /* the host's FIGHT INTRO (SEAT) */
    int versus;                   /* the mission is a versus mission (SEAT) */
    uint8_t wing[NET_PARTY_WINGS][2];   /* the host's picks for the empty co-op seats (SEAT) */
    uint32_t ver;
    int started;
    uint32_t seed;
    uint64_t start_ms, open_ms, last_join_ms;
    /* guest */
    int seat;                     /* -1 until the host gives one */
    uint32_t stage_check;
    uint16_t have;                /* entries of roster `ver` held */
    int heard;                    /* the host has answered */
    uint64_t host_heard_ms;
    /* ours (guest: sent in JOIN; host: seat 0) */
    member me;
    /* fake bad connection */
    int lag_ms, loss_pct;
    uint32_t rng;
    held *held;
    int held_n;
    uint64_t emb_ask_ms;          /* the match: when we last asked for emblem chunks */
};

/* ---------------- sockets ---------------- */

static int sockets_up(void) {
#ifdef _WIN32
    static int done;
    if (!done) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return 0;
        done = 1;
    }
#endif
    return 1;
}

static int same_addr(const net_addr4 *a, const net_addr4 *b) { return !memcmp(a->ip, b->ip, 4) && a->port == b->port; }

static int resolve(const char *text, int default_port, net_addr4 *out) {
    char host[256];
    SDL_strlcpy(host, text, sizeof host);
    int port = default_port;
    char *colon = SDL_strrchr(host, ':');
    if (colon) { *colon = 0; port = SDL_atoi(colon + 1); }
    if (port <= 0 || port > 65535 || !host[0]) return 0;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || !res) return 0;
    memcpy(out->ip, &((const struct sockaddr_in *)res->ai_addr)->sin_addr, 4);
    out->port = (uint16_t)port;
    freeaddrinfo(res);
    return 1;
}

static void raw_send(net_party *p, const net_addr4 *to, const void *data, int len) {
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_port = htons(to->port);
    memcpy(&sa.sin_addr, to->ip, 4);
    sendto(p->s, (const char *)data, len, 0, (const struct sockaddr *)&sa, sizeof sa);
}

static uint32_t rnd(net_party *p) { p->rng = p->rng * 1103515245u + 12345u; return p->rng >> 8; }

static void send_to(net_party *p, const net_addr4 *to, const void *data, int len, uint64_t now_ms) {
    if (len <= 0 || len > PKT_MAX) return;
    if (p->loss_pct && (int)(rnd(p) % 100) < p->loss_pct) return;
    if (!p->lag_ms || !p->held) { raw_send(p, to, data, len); return; }
    if (p->held_n >= HELD_MAX) return;
    held *h = &p->held[p->held_n++];
    h->due = now_ms + (uint64_t)p->lag_ms;
    h->to = *to;
    h->len = len;
    memcpy(h->data, data, (size_t)len);
}

void net_party_pump(net_party *p, uint64_t now_ms) {
    for (int i = 0; i < p->held_n;) {
        if (p->held[i].due <= now_ms) {
            raw_send(p, &p->held[i].to, p->held[i].data, p->held[i].len);
            p->held[i] = p->held[--p->held_n];
        } else {
            ++i;
        }
    }
}

static int raw_recv(net_party *p, net_addr4 *from, uint8_t *buf, int cap) {
    struct sockaddr_in sa;
    socklen_t n = sizeof sa;
    const int len = (int)recvfrom(p->s, (char *)buf, cap, 0, (struct sockaddr *)&sa, &n);
    if (len <= 0) return 0;
    memcpy(from->ip, &sa.sin_addr, 4);
    from->port = ntohs(sa.sin_port);
    return len;
}

/* ---------------- packets ---------------- */

static void put16(uint8_t *b, int v) { b[0] = (uint8_t)v; b[1] = (uint8_t)(v >> 8); }
static int get16(const uint8_t *b) { return b[0] | b[1] << 8; }
static void put32(uint8_t *b, uint32_t v) { put16(b, (int)(v & 0xFFFF)); put16(b + 2, (int)(v >> 16)); }
static uint32_t get32(const uint8_t *b) { return (uint32_t)get16(b) | (uint32_t)get16(b + 2) << 16; }

static int header(uint8_t *b, int type) {
    b[0] = 'A'; b[1] = 'C'; b[2] = 'R'; b[3] = 'P'; b[4] = VERSION; b[5] = (uint8_t)type;
    return 6;
}
static int is_party(const uint8_t *b, int len) { return len >= 6 && b[0] == 'A' && b[1] == 'C' && b[2] == 'R' && b[3] == 'P'; }
static int is_match(const uint8_t *b, int len) { return len >= 5 && b[0] == 'H' && b[1] == 'R'; }

#define MEMBER_BYTES (NET_PARTS * 2 + NET_NAME * 2 + NET_PAINT + 6)
static int put_member(uint8_t *b, const member *m) {
    int n = 0;
    for (int i = 0; i < NET_PARTS; ++i) { put16(b + n, m->parts[i]); n += 2; }
    memcpy(b + n, m->name, NET_NAME); n += NET_NAME;
    memcpy(b + n, m->pilot, NET_NAME); n += NET_NAME;
    memcpy(b + n, m->paint, NET_PAINT); n += NET_PAINT;
    put16(b + n, m->emb_len); n += 2;
    put32(b + n, m->emb_check); n += 4;
    return n;
}
static void get_member(const uint8_t *b, member *m) {
    int n = 0;
    for (int i = 0; i < NET_PARTS; ++i) { m->parts[i] = i < NET_PARTS - 1 ? (int16_t)get16(b + n) : get16(b + n); n += 2; }   /* the last: the option mask */
    memcpy(m->name, b + n, NET_NAME); m->name[NET_NAME] = 0; n += NET_NAME;
    memcpy(m->pilot, b + n, NET_NAME); m->pilot[NET_NAME] = 0; n += NET_NAME;
    memcpy(m->paint, b + n, NET_PAINT); n += NET_PAINT;
    const int emb_len = get16(b + n);
    const uint32_t emb_check = get32(b + n + 2);
    if (emb_len != m->emb_len || emb_check != m->emb_check) {   /* another emblem: its chunks again */
        m->emb_len = emb_len <= ACR_EMBLEM_WIRE_MAX ? emb_len : 0;
        m->emb_check = emb_check;
        m->emb_have = 0;
    }
    for (int i = 0; i < NET_NAME; ++i) {   /* shown on screen: printable only */
        if (m->name[i] && (m->name[i] < 32 || m->name[i] > 126)) m->name[i] = '?';
        if (m->pilot[i] && (m->pilot[i] < 32 || m->pilot[i] > 126)) m->pilot[i] = '?';
    }
}

static void send_join(net_party *p, uint64_t now_ms) {
    uint8_t b[64 + MEMBER_BYTES];
    int n = header(b, P_JOIN);
    put32(b + n, p->data_hash); n += 4;
    b[n++] = (uint8_t)ACR_REPLAY_RULES;
    put32(b + n, (uint32_t)p->build); n += 4;
    const uint16_t whole = p->players > 0 ? (uint16_t)((1u << p->players) - 1u) : 0xFFFF;
    put32(b + n, p->seat >= 0 && p->have == whole ? p->ver : 0); n += 4;
    n += put_member(b + n, &p->me);
    /* the first seat whose emblem we lack, and its missing chunks */
    int want = 0xFF;
    uint32_t need = 0;
    for (int k = 0; k < p->players && want == 0xFF; ++k)
        if (k != p->seat && (p->have >> k & 1) && p->m[k].emb_len && p->m[k].emb_have != emb_all(p->m[k].emb_len)) {
            want = k;
            need = emb_all(p->m[k].emb_len) & ~p->m[k].emb_have;
        }
    b[n++] = (uint8_t)want;
    put32(b + n, need); n += 4;
    send_to(p, &p->host_addr, b, n, now_ms);
    p->last_join_ms = now_ms;
}

/* Up to EMB_PER_ASK of the chunks `need` of seat k's emblem, to `to`. */
static void send_emblem(net_party *p, const net_addr4 *to, int k, uint32_t need, int most, uint64_t now_ms) {
    const member *m = &p->m[k];
    if (!m->emb_len) return;
    need &= m->emb_have & emb_all(m->emb_len);
    for (int c = 0, sent = 0; c < 32 && need && sent < most; ++c) {
        if (!(need >> c & 1)) continue;
        need &= ~(1u << c);
        const int at = c * EMB_CHUNK, len = m->emb_len - at < EMB_CHUNK ? m->emb_len - at : EMB_CHUNK;
        uint8_t b[32 + EMB_CHUNK];
        int n = header(b, P_EMBLEM);
        b[n++] = (uint8_t)k;
        put16(b + n, m->emb_len); n += 2;
        put32(b + n, m->emb_check); n += 4;
        b[n++] = (uint8_t)c;
        memcpy(b + n, m->emb + at, (size_t)len); n += len;
        send_to(p, to, b, n, now_ms);
        ++sent;
    }
}

/* An EMBLEM packet: the chunk, when it belongs to the emblem seat k names now. */
static void got_emblem(net_party *p, const uint8_t *b, int len, int only_seat) {
    if (len < 14) return;
    const int k = b[6], elen = get16(b + 7), c = b[13];
    const uint32_t check = get32(b + 9);
    if (k >= NET_PARTY_SEATS || (only_seat >= 0 && k != only_seat)) return;
    member *m = &p->m[k];
    if (!m->emb_len || elen != m->emb_len || check != m->emb_check || c >= 32) return;
    const int at = c * EMB_CHUNK, want = m->emb_len - at < EMB_CHUNK ? m->emb_len - at : EMB_CHUNK;
    if (want <= 0 || len - 14 != want) return;
    memcpy(m->emb + at, b + 14, (size_t)want);
    m->emb_have |= 1u << c;
    if (m->emb_have == emb_all(m->emb_len) && acr_emblem_wire_check(m->emb, m->emb_len) != m->emb_check) m->emb_have = 0;   /* bent: again */
}

static void send_refuse(net_party *p, const net_addr4 *to, int why) {
    uint8_t b[16];
    int n = header(b, P_REFUSE);
    b[n++] = (uint8_t)why;
    b[n++] = (uint8_t)ACR_REPLAY_RULES;
    put32(b + n, (uint32_t)p->build); n += 4;
    raw_send(p, to, b, n);
}

/* Host: a guest's seat and the match, then the roster if it lacks it. */
static void send_seat(net_party *p, int seat, uint64_t now_ms) {
    const member *g = &p->m[seat];
    uint8_t b[64];
    int n = header(b, P_SEAT);
    put32(b + n, p->ver); n += 4;
    b[n++] = (uint8_t)seat;
    b[n++] = (uint8_t)p->players;
    b[n++] = (uint8_t)p->fighters;
    b[n++] = (uint8_t)p->teams;
    put16(b + n, p->stage); n += 2;
    put32(b + n, p->stage_check); n += 4;
    b[n++] = (uint8_t)p->started;
    put32(b + n, p->seed); n += 4;
    memcpy(b + n, p->mission, NET_PARTY_MISSION); n += NET_PARTY_MISSION;
    b[n++] = (uint8_t)p->intro;
    b[n++] = (uint8_t)p->versus;
    put32(b + n, g->emb_len ? emb_all(g->emb_len) & ~g->emb_have : 0); n += 4;   /* its emblem's chunks still wanted */
    memcpy(b + n, p->wing, sizeof p->wing); n += (int)sizeof p->wing;            /* the host's AI wingmen (version 7) */
    send_to(p, &g->addr, b, n, now_ms);
    if (g->have_ver == p->ver) return;
    for (int k = 0; k < p->players; ++k) {
        uint8_t e[32 + MEMBER_BYTES];
        int en = header(e, P_ENTRY);
        put32(e + en, p->ver); en += 4;
        e[en++] = (uint8_t)k;
        en += put_member(e + en, &p->m[k]);
        send_to(p, &g->addr, e, en, now_ms);
    }
}

static int seat_of(const net_party *p, const net_addr4 *a) {
    for (int k = 1; k < p->players; ++k)
        if (p->m[k].used && same_addr(&p->m[k].addr, a)) return k;
    return -1;
}

static void remove_seat(net_party *p, int k) {
    for (int i = k; i + 1 < p->players; ++i) p->m[i] = p->m[i + 1];
    memset(&p->m[p->players - 1], 0, sizeof p->m[0]);
    --p->players;
    ++p->ver;
}

/* Host: a lobby packet (in the lobby or the match). */
static void host_packet(net_party *p, const net_addr4 *from, const uint8_t *b, int len, uint64_t now_ms) {
    if (b[4] != VERSION) { if (b[5] == P_JOIN) send_refuse(p, from, R_BUILD); return; }
    int k = seat_of(p, from);
    if (b[5] == P_LEAVE) {
        if (k > 0 && !p->started) { SDL_Log("party: seat %d (%s) left the lobby", k + 1, p->m[k].pilot); remove_seat(p, k); }
        return;
    }
    if (b[5] == P_EMBLEM) { if (k > 0) got_emblem(p, b, len, k); return; }
    if (b[5] != P_JOIN || len < 6 + 13 + MEMBER_BYTES) return;
    const uint32_t data = get32(b + 6);
    const int rules = b[10];
    const int build = (int)get32(b + 11);
    const uint32_t have_ver = get32(b + 15);
    if (k < 0) {
        if (rules != ACR_REPLAY_RULES || (p->build && build && p->build != build)) { send_refuse(p, from, R_BUILD); return; }
        if (data != p->data_hash) { send_refuse(p, from, R_DATA); return; }
        if (p->started) { send_refuse(p, from, R_STARTED); return; }
        if (p->players >= p->fighters || p->players >= NET_PARTY_SEATS) { send_refuse(p, from, R_FULL); return; }
        k = p->players++;
        memset(&p->m[k], 0, sizeof p->m[k]);
        p->m[k].used = 1;
        p->m[k].addr = *from;
        get_member(b + 19, &p->m[k]);
        ++p->ver;
        SDL_Log("party: %s (%s) joined, seat %d of %d", p->m[k].pilot, p->m[k].name, k + 1, p->fighters);
    } else if (!p->started) {
        member was = p->m[k];
        get_member(b + 19, &p->m[k]);   /* a guest may change its AC in the lobby later */
        p->m[k].used = 1; p->m[k].addr = was.addr; p->m[k].have_ver = was.have_ver; p->m[k].went = was.went;
        if (memcmp(was.parts, p->m[k].parts, sizeof was.parts) || memcmp(was.paint, p->m[k].paint, sizeof was.paint) ||
            strcmp(was.name, p->m[k].name) || strcmp(was.pilot, p->m[k].pilot) || was.emb_len != p->m[k].emb_len ||
            was.emb_check != p->m[k].emb_check)
            ++p->ver;
    }
    p->m[k].heard_ms = now_ms;
    p->m[k].have_ver = have_ver;
    send_seat(p, k, now_ms);
    if (len >= 6 + 13 + MEMBER_BYTES + 5) {   /* the emblem chunks it asks for */
        const uint8_t *w = b + 19 + MEMBER_BYTES;
        if (w[0] < p->players && w[0] != k) send_emblem(p, from, w[0], get32(w + 1), EMB_PER_ASK, now_ms);
    }
}

/* Guest: a lobby packet from the host. */
static void guest_packet(net_party *p, const uint8_t *b, int len, uint64_t now_ms) {
    if (b[4] != VERSION) {
        SDL_snprintf(p->error, sizeof p->error, "THE HOST RUNS ANOTHER BUILD OF THE GAME.\nUPDATE BOTH: SYSTEM > SETTINGS > UPDATES.");
        p->state = NET_FAILED;
        return;
    }
    p->heard = 1;
    p->host_heard_ms = now_ms;
    if (b[5] == P_REFUSE && len >= 7) {
        const int why = b[6];
        SDL_strlcpy(p->error, why == R_DATA ? "THE HOST'S GAME DATA IS DIFFERENT FROM YOURS (ANOTHER DISC OR IMPORT)."
                              : why == R_BUILD ? "THE HOST RUNS ANOTHER BUILD OF THE GAME.\nUPDATE BOTH: SYSTEM > SETTINGS > UPDATES."
                              : why == R_FULL ? "THAT MATCH IS FULL."
                              : why == R_STARTED ? "THAT MATCH HAS ALREADY STARTED."
                              : "THE HOST SAID NO.", sizeof p->error);
        p->state = NET_FAILED;
        return;
    }
    if (b[5] == P_LEAVE) {
        SDL_strlcpy(p->error, "THE HOST CLOSED THE MATCH.", sizeof p->error);
        p->state = NET_FAILED;
        return;
    }
    if (b[5] == P_SEAT && len >= 27 + NET_PARTY_MISSION) {
        const uint32_t ver = get32(b + 6);
        if (ver != p->ver) p->have = 0;
        p->ver = ver;
        p->seat = b[10];
        p->players = SDL_clamp(b[11], 1, NET_PARTY_SEATS);
        p->fighters = SDL_clamp(b[12], p->players, NET_PARTY_SEATS);
        p->teams = SDL_clamp(b[13], 2, NET_PARTY_SEATS);
        const int stage = get16(b + 14);
        const uint32_t check = get32(b + 16);
        if (stage != p->stage || !p->stage_check) {
            p->stage = stage;
            p->stage_check = stage > 0 ? net_stage_check(p->import_dir, stage) : 1;
        }
        if (stage > 0 && check && p->stage_check != check) {
            SDL_strlcpy(p->error, "THE HOST'S STAGE IS DIFFERENT FROM YOURS, OR YOUR IMPORT LACKS IT.", sizeof p->error);
            p->state = NET_FAILED;
            return;
        }
        p->started = b[20];
        p->seed = get32(b + 21);
        memcpy(p->mission, b + 25, NET_PARTY_MISSION);
        p->mission[NET_PARTY_MISSION - 1] = 0;
        p->intro = b[25 + NET_PARTY_MISSION] ? 1 : 0;
        p->versus = b[26 + NET_PARTY_MISSION] ? 1 : 0;
        if (len >= 31 + NET_PARTY_MISSION + (int)sizeof p->wing) memcpy(p->wing, b + 31 + NET_PARTY_MISSION, sizeof p->wing);
        if (len >= 31 + NET_PARTY_MISSION && p->seat > 0) {   /* our emblem's chunks the host lacks */
            const uint32_t need = get32(b + 27 + NET_PARTY_MISSION);
            if (need) {
                p->m[p->seat] = p->me;   /* (ours, whole) */
                send_emblem(p, &p->host_addr, p->seat, need, EMB_PER_ASK, now_ms);
            }
        }
        return;
    }
    if (b[5] == P_EMBLEM) { got_emblem(p, b, len, -1); return; }
    if (b[5] == P_ENTRY && len >= 11 + MEMBER_BYTES) {
        const uint32_t ver = get32(b + 6);
        const int k = b[10];
        if (ver != p->ver || k >= NET_PARTY_SEATS) return;
        get_member(b + 11, &p->m[k]);
        p->m[k].used = 1;
        if (k == p->seat) p->m[k] = p->me;   /* ours: whole already */
        p->have |= (uint16_t)(1u << k);
    }
}

/* ---------------- open / close ---------------- */

net_party *net_party_open(const net_party_setup *s, char *err, int err_size) {
    if (!sockets_up()) { SDL_snprintf(err, (size_t)err_size, "The network could not be started."); return NULL; }
    net_party *p = (net_party *)SDL_calloc(1, sizeof *p);
    if (!p) return NULL;
    p->host = s->host;
    p->import_dir = s->import_dir;
    p->build = s->build;
    p->data_hash = net_data_check(s->import_dir);
    for (int i = 0; i < NET_PARTS; ++i) p->me.parts[i] = s->parts[i];
    SDL_strlcpy(p->me.name, s->ac_name ? s->ac_name : "", sizeof p->me.name);
    SDL_strlcpy(p->me.pilot, s->pilot_name ? s->pilot_name : "", sizeof p->me.pilot);
    memcpy(p->me.paint, s->paint, NET_PAINT);
    if (s->emblem && s->emblem_len > 0 && s->emblem_len <= ACR_EMBLEM_WIRE_MAX) {
        memcpy(p->me.emb, s->emblem, (size_t)s->emblem_len);
        p->me.emb_len = s->emblem_len;
        p->me.emb_check = acr_emblem_wire_check(s->emblem, s->emblem_len);
        p->me.emb_have = emb_all(s->emblem_len);
    }
    p->me.used = 1;
    p->lag_ms = s->lag_ms > 0 ? s->lag_ms : 0;
    p->loss_pct = s->loss_pct > 0 ? s->loss_pct : 0;
    p->rng = (uint32_t)SDL_GetTicksNS() | 1u;
    if (p->lag_ms) p->held = (held *)SDL_malloc(sizeof *p->held * HELD_MAX);
    p->seat = s->host ? 0 : -1;
    p->port = s->port > 0 ? s->port : NET_PARTY_PORT;
    if (s->host) {
        p->fighters = SDL_clamp(s->fighters, 2, NET_PARTY_SEATS);
        p->teams = SDL_clamp(s->teams, 2, NET_PARTY_SEATS);
        p->stage = s->stage > 0 ? s->stage : 0;
        p->stage_check = p->stage > 0 ? net_stage_check(s->import_dir, p->stage) : 0;
        if (s->mission) SDL_strlcpy(p->mission, s->mission, sizeof p->mission);
        p->intro = s->intro ? 1 : 0;
        p->versus = s->mission && s->mission[0] && s->versus;
        memcpy(p->wing, s->wing, sizeof p->wing);
        p->players = 1;
        p->m[0] = p->me;
        p->ver = 1;
    }
    p->s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (p->s == BAD_SOCK) { SDL_snprintf(err, (size_t)err_size, "Could not open a network socket."); SDL_free(p->held); SDL_free(p); return NULL; }
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(p->s, FIONBIO, &nb);
    BOOL no = FALSE;   /* a "port unreachable" from a guest that left would otherwise break the socket */
    DWORD got = 0;
    WSAIoctl(p->s, _WSAIOW(IOC_VENDOR, 12), &no, sizeof no, NULL, 0, &got, NULL, NULL);
#else
    fcntl(p->s, F_SETFL, fcntl(p->s, F_GETFL, 0) | O_NONBLOCK);
#endif
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof sa);
    sa.sin_family = AF_INET;
    sa.sin_addr.s_addr = htonl(INADDR_ANY);
    sa.sin_port = htons((uint16_t)(s->host ? p->port : s->guest_port));
    if (bind(p->s, (const struct sockaddr *)&sa, sizeof sa) != 0) {
        SDL_snprintf(err, (size_t)err_size, "Could not use port %d (is another copy already hosting on it?).", s->host ? p->port : s->guest_port);
        close_sock(p->s);
        SDL_free(p->held);
        SDL_free(p);
        return NULL;
    }
    if (!s->host) {
        SDL_strlcpy(p->join, s->join ? s->join : "", sizeof p->join);
        if (!resolve(p->join, NET_PARTY_PORT, &p->host_addr)) {
            SDL_snprintf(err, (size_t)err_size, "Can't understand the address \"%s\". Use the host's address, like 192.168.1.20 or 192.168.1.20:%d.",
                         p->join, NET_PARTY_PORT);
            close_sock(p->s);
            SDL_free(p->held);
            SDL_free(p);
            return NULL;
        }
    }
    p->state = NET_CONNECTING;
    p->open_ms = SDL_GetTicks();
    return p;
}

void net_party_close(net_party *p) {
    if (!p) return;
    uint8_t b[8];
    const int n = header(b, P_LEAVE);
    for (int i = 0; i < 3; ++i) {
        if (p->host) { for (int k = 1; k < p->players; ++k) raw_send(p, &p->m[k].addr, b, n); }
        else raw_send(p, &p->host_addr, b, n);
    }
    close_sock(p->s);
    SDL_free(p->held);
    SDL_free(p);
}

const char *net_party_error(const net_party *p) { return p->error; }
int net_party_players(const net_party *p) { return p->players; }

/* ---------------- lobby ---------------- */

static void fill_info(const net_party *p, net_party_info *info, uint16_t missing) {
    memset(info, 0, sizeof *info);
    info->players = p->players;
    info->fighters = p->fighters;
    info->teams = p->teams;
    info->stage = p->stage;
    info->local = p->seat;
    SDL_strlcpy(info->mission, p->mission, sizeof info->mission);
    info->intro = p->intro;
    info->versus = p->versus;
    memcpy(info->wing, p->wing, sizeof info->wing);
    info->seed = p->seed;
    info->missing = missing;
    for (int k = 0; k < p->players; ++k) {
        for (int i = 0; i < NET_PARTS; ++i) info->parts[k][i] = p->m[k].parts[i];
        SDL_strlcpy(info->name[k], p->m[k].name, sizeof info->name[k]);
        SDL_strlcpy(info->pilot[k], p->m[k].pilot, sizeof info->pilot[k]);
        memcpy(info->paint[k], p->m[k].paint, NET_PAINT);
    }
}

/* "PLAYERS 2 OF 8  (THE AI FLIES 6)  TEAMS 4", or a co-op mission's line. */
static void match_line(const net_party *p, char *out, int size) {
    /* co-op: the seats no one takes are flown by AI wingmen (main.c, docs/WINGMEN.md) */
    const int wings = p->fighters > p->players ? p->fighters - p->players : 0;
    char tail[40] = "";
    if (wings) SDL_snprintf(tail, sizeof tail, "  (%d AI WINGM%s)", wings, wings == 1 ? "AN" : "EN");
    if (p->mission[0] == 'A' && p->mission[1] >= '0' && p->mission[1] <= '9')   /* the co-op Arena */
        SDL_snprintf(out, (size_t)size, "CO-OP ARENA  PLAYERS %d OF %d  %d FOES%s", p->players, p->fighters,
                     p->players > p->fighters ? p->players : p->fighters, tail);
    else if (p->mission[0])
        SDL_snprintf(out, (size_t)size, "%s MISSION %s  PLAYERS %d OF %d%s", p->versus ? "VERSUS" : "CO-OP", p->mission, p->players,
                     p->fighters, p->versus ? "" : tail);
    else
        SDL_snprintf(out, (size_t)size, "PLAYERS %d OF %d  (THE AI FLIES %d)  TEAMS %d", p->players, p->fighters,
                     p->fighters - p->players, p->teams);
}

static void roster_text(const net_party *p, char *out, int size) {
    for (int k = 0; k < p->players; ++k) {
        char line[96];
        SDL_snprintf(line, sizeof line, "%2d  %-16s %s%s\n", k + 1, p->m[k].pilot[0] ? p->m[k].pilot : "PILOT", p->m[k].name,
                     k == p->seat ? "  (YOU)" : "");
        SDL_strlcat(out, line, (size_t)size);
    }
}

int net_party_lobby(net_party *p, uint64_t now_ms, int start, net_party_info *info, char *status, int status_size) {
    if (p->state != NET_CONNECTING) return p->state;
    uint8_t b[PKT_MAX];
    net_addr4 from;
    int len;
    while ((len = raw_recv(p, &from, b, sizeof b)) > 0) {
        if (p->host) {
            const int k = seat_of(p, &from);
            if (is_party(b, len)) host_packet(p, &from, b, len, now_ms);
            else if (k > 0 && is_match(b, len)) { p->m[k].heard_ms = now_ms; p->m[k].went = 1; }
        } else if (same_addr(&from, &p->host_addr) && is_party(b, len)) {
            guest_packet(p, b, len, now_ms);
            if (p->state == NET_FAILED) return NET_FAILED;
        }
    }
    net_party_pump(p, now_ms);
    if (p->host) {
        if (!p->started) {
            for (int k = p->players - 1; k >= 1; --k)
                if (now_ms - p->m[k].heard_ms > LOBBY_QUIET) {
                    SDL_Log("party: seat %d (%s) went quiet, out of the lobby", k + 1, p->m[k].pilot);
                    remove_seat(p, k);
                }
            if (start && p->players >= 2) {
                p->started = 1;
                p->seed = (uint32_t)SDL_GetTicksNS() ^ 0x5EEDB16u ^ rnd(p) << 8;
                if (!p->seed) p->seed = 1;
                ++p->ver;   /* the final roster: every guest says it holds it */
                p->start_ms = now_ms;
                for (int k = 1; k < p->players; ++k) send_seat(p, k, now_ms);
                if (p->mission[0] == 'A') SDL_Log("party: starting co-op arena %s with %d players", p->mission, p->players);
                else if (p->mission[0]) SDL_Log("party: starting %s mission %s with %d players", p->versus ? "versus" : "co-op", p->mission, p->players);
                else SDL_Log("party: starting with %d players and %d AI (%d teams), stage %d", p->players, p->fighters - p->players,
                             p->teams, p->stage);
            }
        }
        if (p->started) {
            uint16_t missing = 0;
            for (int k = 1; k < p->players; ++k)
                if (p->m[k].have_ver != p->ver && !p->m[k].went) missing |= (uint16_t)(1u << k);
            if (!missing || now_ms - p->start_ms > GO_WAIT) {
                if (missing) SDL_Log("party: starting without seats %04x (the AI flies them)", missing);
                fill_info(p, info, missing);
                for (int k = 1; k < p->players; ++k) p->m[k].heard_ms = now_ms;
                p->state = NET_STARTED;
                return NET_STARTED;
            }
            SDL_snprintf(status, (size_t)status_size, "STARTING...\n\nWAITING FOR EVERY PC TO LOAD.");
            return NET_CONNECTING;
        }
        char addr[64], ml[96];
        net_local_address(addr, sizeof addr);
        match_line(p, ml, sizeof ml);
        SDL_snprintf(status, (size_t)status_size, "HOSTING A BIG MATCH\nYOUR ADDRESS: %s:%d\n\n%s\n\n", addr[0] ? addr : "?", p->port, ml);
        roster_text(p, status, status_size);
        SDL_strlcat(status, p->players >= 2 ? "\nA / ENTER: START    B / ESC: CANCEL" : "\nWAITING FOR PLAYERS...    B / ESC: CANCEL",
                    (size_t)status_size);
        return NET_CONNECTING;
    }
    /* guest */
    if (now_ms - p->last_join_ms >= JOIN_EVERY) send_join(p, now_ms);
    if (!p->heard && now_ms - p->open_ms > FIRST_WAIT) {
        SDL_snprintf(p->error, sizeof p->error, "NO ANSWER FROM %s.\nIS THE HOST'S MATCH OPEN, AND THE ADDRESS RIGHT?", p->join);
        p->state = NET_FAILED;
        return NET_FAILED;
    }
    if (p->heard && now_ms - p->host_heard_ms > HOST_QUIET) {
        SDL_strlcpy(p->error, "LOST THE HOST.", sizeof p->error);
        p->state = NET_FAILED;
        return NET_FAILED;
    }
    const uint16_t whole = (uint16_t)((1u << p->players) - 1u);
    if (p->seat > 0 && p->started && p->have == whole) {
        send_join(p, now_ms);   /* tell the host at once */
        fill_info(p, info, 0);
        p->state = NET_STARTED;
        return NET_STARTED;
    }
    if (p->seat <= 0) SDL_snprintf(status, (size_t)status_size, "JOINING THE BIG MATCH AT %s...", p->join);
    else {
        char ml[96];
        match_line(p, ml, sizeof ml);
        SDL_snprintf(status, (size_t)status_size, "IN THE BIG MATCH LOBBY  (SEAT %d)\n\n%s\n\n", p->seat + 1, ml);
        if (p->have == whole) roster_text(p, status, status_size);
        SDL_strlcat(status, p->started ? "\nSTARTING..." : "\nWAITING FOR THE HOST TO START.    B / ESC: LEAVE", (size_t)status_size);
    }
    return NET_CONNECTING;
}

/* ---------------- the match ---------------- */

void net_party_send(net_party *p, int to, const void *data, int len, uint64_t now_ms) {
    if (p->host) { if (to > 0 && to < p->players) send_to(p, &p->m[to].addr, data, len, now_ms); }
    else send_to(p, &p->host_addr, data, len, now_ms);
    net_party_pump(p, now_ms);
}

/* The match: asks for missing emblem chunks (see EMB_ASK above). */
static void emb_ask(net_party *p, const net_addr4 *to, int k, uint64_t now_ms) {
    uint8_t b[16];
    int n = header(b, P_EMB_ASK);
    b[n++] = (uint8_t)k;
    put32(b + n, emb_all(p->m[k].emb_len) & ~p->m[k].emb_have); n += 4;
    send_to(p, to, b, n, now_ms);
}
static void emb_match_upkeep(net_party *p, uint64_t now_ms) {
    if (now_ms - p->emb_ask_ms < JOIN_EVERY) return;
    p->emb_ask_ms = now_ms;
    for (int k = 0; k < p->players; ++k) {
        const member *m = &p->m[k];
        if (k == p->seat || !m->emb_len || m->emb_have == emb_all(m->emb_len)) continue;
        if (p->host) emb_ask(p, &m->addr, k, now_ms);   /* each guest for its own */
        else { emb_ask(p, &p->host_addr, k, now_ms); break; }   /* the host for one at a time */
    }
}
/* An emblem packet in the match, from seat `from` (a guest: 0, the host). */
static void emb_match_packet(net_party *p, int from, const net_addr4 *addr, const uint8_t *b, int len, uint64_t now_ms) {
    if (b[4] != VERSION) return;
    if (b[5] == P_EMBLEM) got_emblem(p, b, len, p->host ? from : -1);
    else if (b[5] == P_EMB_ASK && len >= 11 && b[6] < p->players && (p->host ? b[6] != from : b[6] == p->seat)) {
        if (!p->host) p->m[p->seat] = p->me;   /* (ours, whole) */
        send_emblem(p, addr, b[6], get32(b + 7), EMB_PER_ASK_MATCH, now_ms);
    }
}

int net_party_recv(net_party *p, void *buf, int cap, int *from_seat, uint64_t now_ms) {
    emb_match_upkeep(p, now_ms);
    uint8_t b[PKT_MAX];
    net_addr4 from;
    int len;
    while ((len = raw_recv(p, &from, b, sizeof b)) > 0) {
        if (p->host) {
            const int k = seat_of(p, &from);
            if (k <= 0) continue;
            p->m[k].heard_ms = now_ms;
            if (is_party(b, len)) {
                if (b[5] == P_JOIN) host_packet(p, &from, b, len, now_ms);   /* missed the start: SEAT again */
                else emb_match_packet(p, k, &from, b, len, now_ms);
                continue;
            }
            if (!is_match(b, len) || len > cap) continue;
            p->m[k].went = 1;
            memcpy(buf, b, (size_t)len);
            *from_seat = k;
            return len;
        }
        if (!same_addr(&from, &p->host_addr)) continue;
        p->host_heard_ms = now_ms;
        if (is_party(b, len)) { emb_match_packet(p, 0, &from, b, len, now_ms); continue; }   /* emblems; the lobby's leftovers */
        if (!is_match(b, len) || len > cap) continue;
        memcpy(buf, b, (size_t)len);
        *from_seat = 0;
        return len;
    }
    net_party_pump(p, now_ms);
    return 0;
}

uint64_t net_party_quiet_ms(const net_party *p, int seat, uint64_t now_ms) {
    if (!p->host) return now_ms - p->host_heard_ms;
    if (seat <= 0 || seat >= p->players) return 0;
    return now_ms - p->m[seat].heard_ms;
}

void net_party_touch(net_party *p, uint64_t now_ms) {
    p->host_heard_ms = now_ms;
    for (int k = 1; k < p->players; ++k) p->m[k].heard_ms = now_ms;
}

int net_party_emblem(const net_party *p, int seat, const uint8_t **data) {
    if (!p || seat < 0 || seat >= p->players || seat >= NET_PARTY_SEATS) return 0;
    const member *m = &p->m[seat];
    if (!m->emb_len || m->emb_have != emb_all(m->emb_len)) return 0;
    if (data) *data = m->emb;
    return m->emb_len;
}
