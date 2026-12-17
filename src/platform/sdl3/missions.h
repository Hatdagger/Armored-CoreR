/* The MISSIONS screens for the PC build (main menu > MISSIONS): the mission
 * list (Armored-CoreR's own missions, then Master of Arena's from the
 * player's disc), the briefing (the mail header with sender, requester and
 * reward, then the text pages with their pictures), the sortie, and Master
 * of Arena's income and expense report after it. The rules are in
 * src/gen1/acr_gen1_missions.c; this file draws them and hands the sortie
 * to main.c. The player flies the main garage's AC, the report is paid
 * into that garage, and the record of missions played is kept in the
 * garage's save (its [missions] section). */
#ifndef MISSIONS_UI_H
#define MISSIONS_UI_H

#include "../../gen1/acr_gen1_missions.h"
#include "rogue.h"

typedef enum missions_command {
    MC_NONE,
    MC_SORTIE,      /* start the sortie in missions_fight_info() */
    MC_READY,       /* online partner: READY on the pinned listing (missions_set_pin) */
    MC_PARTNER,     /* split screen: confirmed; ask about player 2 (partner_gate.h), then missions_go() + the sortie */
    MC_LEAVE        /* back to the main menu */
} missions_command;

/* Reads the mission list and the report pictures from the import. */
void missions_init(const char *import_dir, acr_gen1_hangar *hangar, const acr_gen1_catalog *cat);
/* Main menu > MISSIONS. */
void missions_open(void);
missions_command missions_input(garage_action a);
void missions_draw(float hud_w, int elapsed_ms);
/* A key (SDL scancode) while MY MISSIONS' share-code keyboard is up: typed
 * into the code; 1 if taken (main.c then skips its own mapping). */
int missions_key(int scancode);
/* The save's player id for rating missions in the MISSION HUB (the same id
 * shared builds carry; made on first use, then changed() saves it). */
void missions_bind_player(char *(*id)(void), void (*changed)(void));
/* The flown mission file's own radio line k (its k-th trigger's "say"
 * text), NULL if none (mission builder triggers). */
const char *missions_own_line(int k);
/* The flown mission file's `key` spots (game axes); the count. */
int missions_own_keys(int32_t pos[][3], int max);

/* The sortie to start: the player's AC and the opponent (mission P4: the
 * Nest examiner), the mission map, and the time limit in ms (0 none). */
const rogue_fight *missions_fight_info(void);
int32_t missions_round_ms(void);
/* The opponent's option bits (the challenger's once it came). */
uint16_t missions_foe_options(void);
/* The sortie's variant (1..3) and its rule for the battle (ACR_GEN1_OWN_*,
 * acr_gen1_mission_start_own), and the time a late arrival adds (ms). */
int missions_variant(void);
/* The sortie is one of our own mission files (acr_gen1_custom.h). */
int missions_custom(void);
/* The flown mission file's squad: how many enemy ACs (fighters 1..n, their
 * builds, paint, names and AI in missions_fight_info()), and squad AC k's
 * spot (x, y, z as objects.toml writes them, facing). */
int missions_squad(void);
int missions_squad_spot(int k, int32_t at[4]);
/* The squad's AP and weapon attack, percent of their builds' (mission file squad_ap / squad_damage). */
void missions_squad_scale(int *ap_pct, int *damage_pct);
/* 1: the flown mission file asks for the squad intro (mission_intro.h). Its name. */
int missions_squad_intro(void);
const char *missions_fly_name(void);
/* The flown mission file's own haze (fog = [start, end]; 0: the stage's)
 * and blowing sand (dust = true). */
int missions_fog(float *start, float *end);
int missions_dust(void);
int missions_rule(void);
/* The sortie is a Master of Arena mission: the player alone on its map
 * against the map's units, run by the map's script (no opponent AC). */
int missions_solo(void);
/* Testing aid (ACR_MISSION=MOA-05, P4, ...): picks that mission and
 * prepares its sortie, skipping the screens; 1 when it can fly. */
int missions_launch(const char *id);
/* Online co-op (multiplayer step 3): prepares the partner's sortie of
 * mission `id` with their variant (1..3), whatever this save has unlocked;
 * 1 when it can fly. missions_fly_id: the prepared sortie's mission. */
int missions_launch_variant(const char *id, int variant);
/* Saved replays: the mission `id` (variant) set up as flown, without a
 * sortie (0 if this PC hasn't that mission); done puts back what was. */
int missions_replay_use(const char *id, int variant);
void missions_replay_done(void);
const char *missions_fly_id(void);
/* Hub MISSION > CHALLENGES (docs/CHALLENGES.md): the daily and weekly
 * challenges screen; A there prepares the sortie (MC_SORTIE). */
void missions_open_challenges(void);
/* The sortie is a daily / weekly challenge (its twists are armed). */
int missions_challenge(void);
/* The prepared sortie is the new-player training (`training = true`,
 * docs/TRAINING.md): tutorial.h runs over it. */
int missions_training(void);
/* The training has been cleared on this save. */
int missions_training_done(void);
/* The training mission's id ("T1"). */
#define MISSIONS_TRAINING_ID "T1"
int32_t missions_extra_ms(void);
/* The radio line for an event of the sortie (0 the start, 1 the challenger
 * comes), NULL none. */
const char *missions_radio(int event);
/* P4 Altered circumstances: puts the challenger (an arena AC from the
 * import) in missions_fight_info()'s opponent place. 0 = not in the import. */
int missions_challenger(void);
/* The sortie is over: 1 won, anything else failed. The player's AP left
 * and AP max, the ammunition bill (acr_gen1_mission_ammo_cost), and
 * whether the variant's bonus was earned (its special addition). Pays
 * the report into the garage and books the record; returns 1 (the garage
 * changed: save it). */
int missions_fight_over(int result, int32_t ap_left, int32_t ap_max, int32_t ammo_cost, int bonus);
/* Enemies downed by the player's side in the fight that just ended (before
 * missions_fight_over): our mission files' kill_pay is paid on them. */
void missions_set_kills(int kills);
/* Mission grades (docs/missions/GRADES.md), before missions_fight_over: how
 * long the sortie took (s) and its enemies that showed up / were downed. */
void missions_set_tally(int secs, int enemies, int downed);
/* The mission being flown is dropped in from the sky (`intro = "drop"`). */
int missions_drop_intro(void);
/* The mission being flown opens with the battle intro (`intro = "battle"`, mission_intro.h). */
int missions_battle_intro(void);
/* Its camera intro (ACR_GEN1_INTRO_*, 0 none): asked for or picked (acr_gen1_custom_intro). */
int missions_intro_style(void);
/* The flown mission file's `ac_unit` line at that placement (50 on): its AC
 * and pilot names and tactic (ACR_GEN1_ACU_*). 0 when it isn't one. */
int missions_acu_names(int placement, const char **ac, const char **pilot, int *tactic);
/* The flown mission's boss AC (`boss`, 2026-12-17): its pilot's line k (0
 * opening, 1 phase 2, 2 phase 3, 3 down; NULL none) and the XA song it
 * switches to in phase 3 (-1 none). */
const char *missions_boss_line(int k);
int missions_boss_music(void);
/* The flown mission file's client (`requester`), "" none. */
const char *missions_fly_requester(void);
/* An enemy AC pilot's line for its tactic (ACR_GEN1_ACU_*) at a moment
 * (MISSIONS_PILOT_*), one of a few by seed. */
enum { MISSIONS_PILOT_OPEN, MISSIONS_PILOT_HURT, MISSIONS_PILOT_LOST_ONE, MISSIONS_PILOT_TAUNT, MISSIONS_PILOT_DOWN,
       MISSIONS_PILOT_EVENTS };
const char *missions_pilot_line(int tactic, int event, unsigned seed);
/* The mission file's own start (`start_at`): 1 and the spot, or 0. */
int missions_start_at(int32_t at[4]);
/* A versus mission's second side start (`side_b_at`): 1 and the spot, or 0. */
int missions_side_b_at(int32_t at[4]);
/* The mission file's `perimeter` lines (2026-12-10) put into the stage's
 * out-of-area boxes, in place of its own (stage.toml): for each, the rule's
 * whole-level box limited to its heights, the box itself (warning past it)
 * and 1,500 wider (out of area past it). 0 when the mission has none (the
 * boxes are left as they are). */
struct acr_gen1_stage;
int missions_perimeter_apply(struct acr_gen1_stage *s);
void missions_settle_other(acr_gen1_hangar *h, int result, int32_t ap_left, int32_t ap_max, int32_t ammo_cost, int bonus);

/* Master of Arena's story (2026-12-02): Enter Factory won starts the Final
 * Mission at once. After missions_fight_over, 1 = that sortie is prepared
 * (start it as MC_SORTIE). */
int missions_take_chain(void);
/* Before missions_fight_over: 1 when the fight was flown together (co-op). */
void missions_set_together(int on);
/* A save from before Master of Arena's story was adopted on load: save it (missions_take_save). */
void missions_story_adopted(void);
/* Delivers MoA mail that is due (NEW MAIL notice); returns how many. Call
 * after a save is read, a new game, and when MAIL opens. */
int missions_mail_check(void);
/* After an arena fight: a first win over a MoA main-arena opponent adds 2
 * story points; chapters 14/16/18/20 wait for arena ranks. */
int missions_arena_done(int moa_rank, int first_win);
/* 1 once: the record changed outside a fight (mail read or arrived, the end): save it. */
int missions_take_save(void);

/* The record of missions played, as the save file keeps it. */
acr_gen1_mission_record *missions_record(void);
/* The record was changed from outside: main.c saves it (missions_take_save). */
void missions_record_changed(void);
/* How long the mission being booked took, in ms (0 unknown): before missions_fight_over, for its online result. */
void missions_set_time(int ms);
/* The fight's live time in ms (clock or not), before missions_fight_over: a challenge's board time. */
void missions_set_fight_ms(int ms);
void missions_swap_record(void);
/* Multiplayer step 4: the partner's open mission offer pinned at the top
 * of the folders and the list ("" or NULL: none). Up from the first row
 * reaches it; A there returns MC_READY. */
/* Split screen's two hubs: the screen's copy for player 0 / 1 from here on. */
void missions_use_player(int who);
void missions_set_pin(const char *label);
void missions_say(const char *t);   /* a line in the footer */
void missions_partner_gate(int on);   /* split screen: confirming a sortie returns MC_PARTNER */
/* After a mission (owner, 2026-12-08): back to the main menu, not the list.
 * take_home_now: 1 once when a mission with no report just ended (leave now);
 * take_home_open: 1 once when the leave just made ends a mission (the hub
 * opens with ui_transition_start(3)). */
int missions_take_home_now(void);
/* The flown mission file's `music` (an XA song id for music_play), -1 none. */
int missions_music(void);
int missions_take_home_open(void);
void missions_go(void);               /* after MC_PARTNER: the sortie goes ahead (start it as MC_SORTIE) */   /* split screen: player 1's / player 2's record */

/* RAVEN NEWS (raven_news.h): our own folder's missions (not the player's
 * files), with whether the clients offer them now; returns how many. */
struct raven_news_mission;
int missions_news_list(struct raven_news_mission *out, int max);

#endif
