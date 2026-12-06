/* AI pilot training on this PC (owner, 2026-12-03; docs/AI-PILOT.md): the
 * player's opt-in, the recording of their own VS and Arena fights, the
 * fight counter, and GARAGE > AI PILOT (chat 1: the opt-in and TRAINING
 * x / 10; step 3: the section's pages, SPAR, RESET AI PILOT
 * and the ready MAIL / GARAGE glow; step 4: PROFILE TEXT and SUBMIT to the
 * Community Arena; the pages are in ai_pilot_pages.inc).
 *
 * Kept per save, in the pref folder: ai-pilot/<save file name>.toml (the
 * answer, the fight count, the fitted pilot and its AI build once there
 * are AIP_TRAIN_FIGHTS fights, and the newest AIP_KEEP per-fight
 * summaries).
 *
 * Step 2 (the analyzer, acr_gen1_trainer.h): at AIP_TRAIN_FIGHTS counted
 * fights the game assembles the pilot's base AC (BEST FIT: the parts the
 * player fought with most) and fits the pilot to it; every counted fight
 * after that fits the pilot again (newer fights count more).
 * Fight data never leaves the device; only a finished pilot is ever
 * uploaded, and only when the player submits it. Saves, loads and NEW GAME
 * don't touch it (it belongs to the player, not the garage).
 *
 * Recorded: versus (split screen, online: your own fighter only) and Arena
 * fights (Phantasma, MoA, MoA Sub-Arena, Community, Ex Arenas; split screen
 * co-op: each player on their own save). Not recorded: Rogue Arena,
 * missions, AC TEST, the rankings. A fight counts when it ends in a win or
 * a loss after at least ACR_GEN1_REC_MIN_MS of fighting (not a draw, a
 * give-up, a leave or a disconnect). */
#ifndef AI_PILOT_H
#define AI_PILOT_H

#include "garage.h"
#include "../../gen1/acr_gen1_pilot.h"

/* The answer to "record my fights?" */
enum {
    AIP_UNASKED = 0,   /* GARAGE shows AI PILOT; opening it asks */
    AIP_DECLINED,      /* NO THANKS: no GARAGE entry; SYSTEM's AI PILOT TRAINING row is OFF */
    AIP_ON,            /* recording */
    AIP_PAUSED         /* opted in, recording switched off in SYSTEM: the pilot and its data stay */
};
#define AIP_TRAIN_FIGHTS 10   /* fights before a pilot can be fitted (ACR_GEN1_ARENA_MIN_FIGHTS) */
#define AIP_KEEP 100          /* summaries kept per save (the oldest go) */

/* Where each player's save file is: `current` the save in the garage now
 * (the hub being shown), `player(k)` player k's (0 player 1, 1 player 2);
 * `cat` this import's parts (BEST FIT only picks ACs that pass VS START). */
void ai_pilot_bind(const char *(*current)(void), const char *(*player)(int k), const acr_gen1_catalog *cat);
/* SUBMIT (step 4): the current save's player id (acr_gen1_builds.player,
 * "" until made; the buffer is written when SUBMIT makes one) and a call
 * marking the save changed (saved with it). The same id as shared builds,
 * so the relay knows the player's entry stands for their older ones. */
void ai_pilot_bind_player(char *(*id)(void), void (*changed)(void));

/* The current save's answer and fight count (the hub). */
int  ai_pilot_state(void);
int  ai_pilot_fights(void);
/* SYSTEM > AI PILOT TRAINING pressed: NO THANKS -> on (the GARAGE entry
 * comes back), on -> off (kept), off -> on. */
void ai_pilot_settings_toggle(void);

/* ---- fights (main.c) ---- */
/* Once a frame while a fight is shown. `kind` ACR_GEN1_REC_* (0: this
 * fight isn't recorded); seats: the local players to record, each a
 * fighter index, whose save (0 player 1's, 1 player 2's), that fighter's
 * build and whether they left the fight. `live_ms` the round clock from
 * READY (it starts again at 0 each round), `round_over` / `result` as
 * acr_gen1_battle_result. */
typedef struct aip_frame {
    int kind;
    int seats;
    int fighter[2], player[2], left[2];
    uint8_t parts[2][11];
    uint16_t options[2];
    const acr_gen1_hangar *hangar[2];   /* each seat's garage: names and paint for a new base AC */
    int round_over, result;
    int32_t live_ms;
    int stage;                          /* the stage id (-1 = the open floor) */
    const acr_gen1_battle *b;
} aip_frame;
void ai_pilot_fight_frame(const aip_frame *f);
/* One step of the fight, before it is stepped: the controls of every
 * fighter (only the seats' are read). `live`: past READY, round not over. */
void ai_pilot_fight_step(const acr_gen1_battle *b, const acr_gen1_input *in, const acr_gen1_actions *act,
                         int step_ms, int live, int32_t half);
/* Fighter k's player is being recorded now (the HUD's REC marker). */
int  ai_pilot_recording(int fighter);
/* Testing (ACR_AIPILOT_TEST=1): a fight ended by the test switches
 * (ACR_AUTOEND_MS) counts as finished with `result`. */
void ai_pilot_fight_forced_end(int result);

/* The current save's fitted pilot and its AI build (0: not fitted yet). */
int  ai_pilot_fitted(acr_gen1_pilot *pilot, acr_gen1_saved_build *build);

/* ---- GARAGE > AI PILOT (step 3: the section's pages; step 4: PROFILE
 * TEXT and SUBMIT) ----
 * The main page (TRAINING x / 10, what was seen) with the section's list:
 * PILOT REPORT (graphs; from the first fight), AI BUILD, PROFILE TEXT (the
 * written profile: pick 1 of 3 samples), SPAR, SUBMIT (the AI pilot, its
 * AI build and profile text to the Community Arena: one entry per player),
 * DATA (fights, RESET AI PILOT). All but PILOT REPORT and DATA wait for
 * the fitted pilot (10 fights).
 * Every counted fight after the 10th is recorded and fitted too (the
 * newest AIP_KEEP kept, newer ones count more). */
typedef struct ai_pilot_ui {
    int cur, choice;          /* the opt-in: 0 OPT IN, 1 NO THANKS */
    int page;                 /* AIP_PAGE_* */
    int row;                  /* the main page's list row */
    int sub;                  /* the open page's row */
    int report;               /* PILOT REPORT's page (0..AIP_REPORT_PAGES-1) */
    int confirm;              /* DATA / SUBMIT: the YES / NO box is open (0 NO / 1 YES chosen + 1) */
    void *req;                /* SUBMIT: the relay request on its way (relay_req) */
    char msg[96];             /* a line in the footer */
} ai_pilot_ui;
enum { AIP_PAGE_MAIN, AIP_PAGE_REPORT, AIP_PAGE_BUILD, AIP_PAGE_SPAR, AIP_PAGE_DATA, AIP_PAGE_PROFILE, AIP_PAGE_SUBMIT };
#define AIP_REPORT_PAGES 5
enum { AIP_STAY = 0, AIP_LEAVE = 1, AIP_SPAR_GO = 2 };   /* ai_pilot_input */

/* Part names (the import's, by acr_gen1_category) and the import folder
 * (which stages SPAR can use). Once at start. */
void ai_pilot_set_names(char (*names)[ACR_GEN1_PART_MAX][24], const char *import_dir);
/* `h`: the current save's garage (names and paint for a base AC made now:
 * a save that reached 10 fights before the analyzer existed; SPAR's AC). */
void ai_pilot_open(ai_pilot_ui *ui, const acr_gen1_hangar *h);
int  ai_pilot_input(ai_pilot_ui *ui, garage_action a);   /* AIP_STAY / AIP_LEAVE / AIP_SPAR_GO */
void ai_pilot_draw(ai_pilot_ui *ui, float hud_w);
/* A line in the page's footer (main.c: why SPAR can't start now). */
void ai_pilot_say(ai_pilot_ui *ui, const char *t);

/* The GARAGE's AI PILOT entry glows: the pilot is ready (10 fights) and
 * the section hasn't been opened since. The ready MAIL goes with it. */
int  ai_pilot_glow(void);

/* ---- SPAR: fight your own pilot (owner's play-test) ----
 * After AIP_SPAR_GO: the garage's AC (fighter 0) against the AI build flown
 * by the fitted pilot, on the stage picked on the
 * SPAR page, no time limit (as the Arena). Not recorded (not your own
 * play against someone else), not booked anywhere: no Community Arena
 * list, record, rankings or online co-op. */
struct rogue_fight;
const struct rogue_fight *ai_pilot_spar_fight(void);
uint16_t ai_pilot_spar_options(void);          /* the AI build's option parts */
void ai_pilot_spar_paint(uint8_t out[4][4][3]);   /* its whole CHANGE COLOR paint */
/* The fight is over (1 you won, 2 your pilot won, 3 a draw): a line on the SPAR page. */
void ai_pilot_spar_over(ai_pilot_ui *ui, int result);

/* ---- AC1 workbench (ac1_workbench.h, docs/AC1-WORKBENCH.md) ----
 * Each AC1 Raven has a store of its own, like a save's: ac1-workbench/<name>.toml
 * in the save folder (`name` e.g. "raven-01"). While a Raven is flown,
 * player 1's recorded fights (and AC TEST, main.c) go to that Raven's
 * store instead of their own AI pilot's; its pilot is fitted after every
 * fight to the AC saved for it. */
typedef struct ai_pilot_raven {
    int fights;
    int has_build;
    acr_gen1_saved_build build;
    int has_pilot, pilot_fights;
    acr_gen1_pilot pilot;        /* the balanced pilot until fitted */
    const char *summaries;       /* the "[fight]" sections kept (valid until the next ai_pilot call) */
    size_t summaries_len;
} ai_pilot_raven;
void ai_pilot_raven_fly(const char *name);    /* NULL / "": stop */
int  ai_pilot_raven_get(const char *name, ai_pilot_raven *out);
void ai_pilot_raven_set_build(const char *name, const acr_gen1_saved_build *b);   /* saved, the pilot fitted to it */
void ai_pilot_raven_reset(const char *name);  /* deletes its fights and pilot; the build stays */
/* TEST FIGHT: the SPAR fight (ai_pilot_spar_fight & co.) set up as `you`
 * against the Raven's AC flown by its pilot, on the pos-th fight stage;
 * `label` the Raven's name on the VS screen. NULL, or why it can't start. */
struct acr_gen1_ai_profile;
const char *ai_pilot_raven_spar(const char *name, const char *label, const acr_gen1_hangar *you, int stage_pos,
                                const struct acr_gen1_ai_profile *ai);   /* NULL: the Raven's pilot; else this AI (MoA's) */
int  ai_pilot_stage_count(void);   /* the fight stages this import has */
int  ai_pilot_stage_at(int pos);   /* the pos-th one's id */

#endif
