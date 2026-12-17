#ifndef ACR_CAREER_PAGE_H
#define ACR_CAREER_PAGE_H
/* MISSION > PILOT CAREER (2026-12-17, docs/CAREER.md): the pilot's
 * lifetime record, the sortie log and titles. The record itself is
 * src/gen1/acr_gen1_career.h; this file keeps it in career.txt in the
 * progress folder (saves, loads and new games don't touch it) and draws
 * the page (4:3, 480 lines).
 *
 * The game books a sortie as it ends: missions_fight_over, arena_fight_over,
 * rogue_fight_over / rogue_coop_fight_over. Practice (AC TEST, AI pilot
 * spars, the training) and versus fights are not booked. A new title sends
 * a RAVEN NET notice (MAIL glows). ACR_NO_CAREER=1 books nothing (key
 * scripts that must not change the file). */
#include <stdint.h>

#include "garage.h"

/* The player's AP after the fight just ended (main.c, before the
 * *_fight_over call); the next booking uses and forgets it. */
void career_fight_facts(int32_t ap, int32_t ap_max);

void career_mission(const char *id, const char *name, int won, int coop, int kills,
                    int ap_pct, int time_ms, int desert, int bonus);
void career_arena(const char *arena, const char *foe, int won, int coop, int top_rank);
void career_rogue(const char *foe, int won, int coop);
/* Mission grades (a separate feature): the grade of mission `id` just
 * booked, 'S'..'D'. Five S grades earn PERFECTIONIST. */
void career_grade(const char *id, char grade);

/* The title the pilot wears ("ROOKIE RAVEN" at first). */
const char *career_title(void);

typedef struct career_ui { int tab, cur, top; char pilot[32]; char msg[64]; uint64_t msg_at; } career_ui;
void career_open(career_ui *ui, const char *pilot_name);
int  career_input(career_ui *ui, garage_action a);   /* 1: leave */
void career_draw(career_ui *ui, float hud_w);

#endif
