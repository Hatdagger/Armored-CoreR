/* MISSION > CHALLENGES (2026-12-17, docs/CHALLENGES.md): today's daily and
 * this week's weekly challenge (acr_gen1_challenge.h), each one of our own
 * missions with a twist, the same for everyone, with an online leaderboard
 * on the relay (/v1/challenge) and a COAM bonus on the first clear.
 *
 * The screen is drawn inside the MISSIONS screens (missions.c, MS_CHAL);
 * missions.c arms the twist and flies the sortie, and hands the result
 * here (challenges_fight_over). Kept in challenges.txt (pref folder). */
#ifndef CHALLENGES_H
#define CHALLENGES_H

#include <stdint.h>
#include "garage.h"
#include "../../gen1/acr_gen1_challenge.h"

/* The save's player id, as results_bind_player (the same id). */
void challenges_bind_player(char *(*id)(void), void (*changed)(void));
/* The screen opens: picks today's challenges, fetches their boards. */
void challenges_open(void);
enum { CH_NONE, CH_LEAVE, CH_FLY };
int challenges_input(garage_action a);
void challenges_draw(float hud_w);
/* Challenge k's mission id (ACR_GEN1_CHAL_*), NULL none; whether this
 * install can fly it (its map's disc imported: missions.c tells). */
const char *challenges_mission_of(int k);
void challenges_set_flyable(int k, int ok);
/* After CH_FLY: the challenge to fly (its mission and twists). */
const acr_gen1_challenge *challenges_chosen(void);
/* The challenge sortie ended: books it, queues it for the board. Returns the
 * COAM bonus earned (first clear of that day's / week's challenge), else 0. */
int32_t challenges_fight_over(const acr_gen1_challenge *c, int cleared, int time_ms, int ap_pct, const char *pilot);
/* Sends a run waiting for the relay and reads boards; call every frame. */
void challenges_poll(void);
/* A line for the hub's news (RAVEN NEWS, docs/RAVEN-NEWS.md): today's
 * challenge, e.g. "DAILY CHALLENGE: C12 MOAT FORTRESS, HEAVY FIRE". */
const char *challenges_headline(void);

#endif
