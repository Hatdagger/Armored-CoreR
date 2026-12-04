/* AI pilot training on this PC (owner, 2026-12-03; docs/AI-PILOT.md): the
 * player's opt-in, the recording of their own VS and Arena fights, the
 * fight counter, and GARAGE > AI PILOT (chat 1: the opt-in and TRAINING
 * x / 10; the full section comes later).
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

/* ---- GARAGE > AI PILOT ---- */
typedef struct ai_pilot_ui { int cur, choice; } ai_pilot_ui;
/* `h`: the current save's garage (names and paint for a base AC made now:
 * a save that reached 10 fights before the analyzer existed). */
void ai_pilot_open(ai_pilot_ui *ui, const acr_gen1_hangar *h);
int  ai_pilot_input(ai_pilot_ui *ui, garage_action a);   /* 1: leave */
void ai_pilot_draw(ai_pilot_ui *ui, float hud_w);

#endif
