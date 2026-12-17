/* Mission results to the relay, and a mission's online standings
 * (relay POST /v1/results, GET
 * /v1/results/<mission>).
 *
 * A result is queued (results-queue.txt in the pref folder, so one made
 * offline goes the next time the relay answers) and sent in the background
 * by results_poll, called every frame. Only missions shipped with the game
 * count (P4, C<n>): the relay refuses others, and results_add skips them. */
#ifndef RESULTS_H
#define RESULTS_H

/* The save's player id (made here on first use; `changed` then marks the save
 * to be written). Same id as shared builds. */
void results_bind_player(char *(*id)(void), void (*changed)(void));
/* A mission ended: id, cleared, time in ms (0 unknown), AP left in percent,
 * pilot name. (No side since factions were removed, 2026-12-16.) */
void results_add(const char *mission, int cleared, int time_ms, int ap_pct, const char *pilot);
/* Sends what is queued; call every frame. */
void results_poll(void);

#define RESULTS_BEST 10
typedef struct results_standings {
    int state;                   /* 0 none, 1 fetching, 2 got, 3 failed */
    char mission[12];
    int attempts, clears;
    int nbest;
    struct { int time_ms; char pilot[24]; } best[RESULTS_BEST];
} results_standings;

/* Fetches a mission's standings into *s (state 1 until results_standings_poll says 2 or 3). */
void results_standings_start(results_standings *s, const char *mission);
void results_standings_poll(results_standings *s);
/* The answer's text into *s (the relay's lines); 1 if it read. Exposed for tests. */
int results_standings_parse(results_standings *s, const char *text);

#endif
