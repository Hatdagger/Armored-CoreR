/* RAVEN NET news (2026-12-17, docs/RAVEN-NEWS.md): the hub feels lived in.
 *
 * - A news ticker across the top of the hub: real players' recent clears and
 *   mission records from the relay (tagged LIVE), made-up Ravens to keep the
 *   board busy when few are about (tagged SIM, always), the ACR ARENA and
 *   DEEP LEAGUE's own pilots (tagged ARENA: the game's characters), Calder
 *   City headlines (CITY) and your own news (YOU).
 * - MAIL > RAVEN NEWS: once a day a short news digest, a taunt from your
 *   rival (the ACR ARENA pilot one rank above you) and, when none is open, a
 *   challenge: clear one of the missions on offer to a mark (AP left, or a
 *   time when a real record exists) for a COAM prize, paid when you land.
 *
 * State (the day, the open challenge, your last news) is raven-news.txt in
 * the pref folder, so saves don't carry it; the prize goes to the save you
 * fly it with. ACR_NO_NEWS=1 turns it all off (headless tests);
 * ACR_NEWS_NOW=1 runs the daily mail again on the same day. */
#ifndef RAVEN_NEWS_H
#define RAVEN_NEWS_H

#include <stdint.h>

/* The missions a challenge can name: our own folder's, with whether the
 * clients offer it now (missions.c fills it). */
typedef struct raven_news_mission { char id[12]; char name[40]; int32_t time_ms; int32_t reward; int open; } raven_news_mission;

/* After missions_init and arena_init: reads the state, makes the day's mail
 * (once a day) and asks the relay for the news. `pilot` is the save's pilot. */
void raven_news_init(const char *pilot);
/* Every frame: the relay's answer, when it comes. */
void raven_news_poll(void);
/* The ticker, a band across the top of the hub (garage.c's cross menu). */
void raven_news_ticker(float hud_w, uint64_t now_ms);
/* A mission ended (missions.c): the open challenge is checked; returns the
 * prize to pay (0 none). ap_pct = AP left in percent, time_ms 0 unknown. */
int32_t raven_news_mission_done(const char *id, int cleared, int time_ms, int ap_pct);

/* Exposed for tests: the relay's news lines into the ticker's LIVE items;
 * returns how many it read. */
int raven_news_parse(const char *text);

#endif
