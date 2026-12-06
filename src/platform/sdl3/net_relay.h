/* Talking to the Armored-CoreR relay (relay/worker.js): a small web service
 * on Cloudflare that lists open online lobbies and keeps shared builds. It
 * never carries a match: fights stay peer to peer (net_link.h).
 *
 * Each request runs on a thread of its own, so menus never wait on it.
 * Windows / Linux send it with the system's curl (as the updater does);
 * Android with Relay.java (HttpURLConnection) over JNI.
 *
 * The relay's address: the ACR_RELAY environment switch, else the one built
 * in (cmake -DACR_RELAY_URL=..., "" for none). */
#ifndef NET_RELAY_H
#define NET_RELAY_H

/* The relay's address ("https://acr-relay.example.workers.dev"), "" if none. */
const char *relay_url(void);

typedef struct relay_req relay_req;

/* Starts a request: method "GET" / "POST" / "DELETE", path "/v1/lobbies",
 * body (text, may be NULL), key: the lobby key for X-ACR-Key (may be NULL).
 * NULL when no relay is set or the thread could not start. */
relay_req *relay_start(const char *method, const char *path, const char *body, const char *key);
/* The same with the owner's key in X-ACR-Admin (the ACR Ranker uploading
 * ranks, docs/RANKINGS.md). Desktop only (NULL on Android); NULL for a key
 * with spaces or control characters. */
relay_req *relay_start_admin(const char *method, const char *path, const char *body, const char *admin_key);
/* 0 while it runs. 1 when done: *status is the HTTP status (0: no answer),
 * *body the answer's text (valid until relay_free). */
int relay_done(relay_req *r, int *status, const char **body);
/* Frees it; a request still running frees itself when it finishes. */
void relay_free(relay_req *r);

/* `--update-selftest`: two harmless requests done at once; writes a line to
 * `out` and returns 0 when both were answered as expected (net_relay.c). */
int relay_selftest(char *out, int size);

/* The value of "key=" in a "key=value" answer, copied into out ("" if absent). */
void relay_value(const char *body, const char *key, char *out, int size);

#endif
