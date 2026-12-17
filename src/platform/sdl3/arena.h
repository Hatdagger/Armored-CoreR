/* The ARENA screens for the PC build (main menu > ARENA): the arena list
 * (the main arena and the Ex Arenas, with the match timer and the stage),
 * the ladder (RANK, PILOT, CHALLENGE / Reference Only, as Master of
 * Arena's), the challenge, and the result and prize windows. The rules are
 * in src/gen1/acr_gen1_arena.c; this file draws them, keeps arena.toml and
 * hands fights to main.c. The player fights with the main garage's AC and
 * the prizes go into that garage. */
#ifndef ARENA_UI_H
#define ARENA_UI_H

#include "rogue.h"

typedef enum arena_command {
    AC_NONE,
    AC_FIGHT,       /* start the fight in arena_fight_info() (now: when arena_vs_due()) */
    AC_READY,       /* online partner: READY on the pinned listing (arena_set_pin) */
    AC_PARTNER,     /* split screen: confirmed; ask about player 2 (partner_gate.h), then arena_go() */
    AC_LEAVE,       /* back to the main menu */
    AC_IMPORT_PP    /* the Phantasma row without its data: ask for the Project Phantasma disc */
} arena_command;

/* Reads the arena roster from the import and the standings file. The
 * player's garage is the main one: prizes are paid into `hangar`. 0 = the
 * import has no arena opponents (re-import the disc). */
int arena_init(const char *import_dir, acr_gen1_hangar *hangar, const acr_gen1_catalog *cat,
               char names[ACR_GEN1_CAT_COUNT][ACR_GEN1_PART_MAX][24]);
void arena_set_ac_drawer(rogue_ac_drawer fn);
/* Draws the ladder's profile picture: the AC standing still in the profile
 * pose (arms bent, guns forward and down), low camera, long lens. */
void arena_set_profile_drawer(rogue_ac_drawer fn);
/* The profile picture with a whole CHANGE COLOR paint (each body part its own
 * colours): a Community Arena build's. */
typedef void (*arena_paint_drawer)(const int parts[SLOT_COUNT], const uint8_t paint[4][4][3], float x, float y,
                                   float w, float h, float frac, float yaw, int lying, float shade);
void arena_set_paint_drawer(arena_paint_drawer fn);
/* Reads the roster again (after the Project Phantasma disc was imported). */
int arena_reload(void);
/* A line in the screen's message box. */
void arena_say(const char *t);
/* Main menu > ARENA. */
void arena_open(void);
/* A new game: every arena back to the start, saved. */
void arena_new_game(void);
/* The arena ranks as text (kept in each save file too, so a copied save
 * carries them) and back: 0 if the text has none. */
size_t arena_write_text(char *buf, size_t size);
/* Champion's prize that builds before 2026-12-04 booked but never gave
 * (SP-ABS_Re): handed over now if this save is owed it, with a RAVEN NET
 * mail. 1 = the garage changed (the caller saves it). */
int arena_late_prizes(void);
/* Arena seasons (2026-12-17, docs/SEASONS.md): at start, after a load and
 * now and then. Starts the season the first time; when a new month has
 * begun, closes the last one (prizes into the garage, titles and emblems,
 * ACR ARENA / DEEP LEAGUE back to the start, a RAVEN NET mail with NEW
 * MAIL). 1 = credits were paid (the caller saves the garage). */
int arena_season_check(void);
/* The season emblems won, newest first ("z:..." ids, emblem.c draws them). */
int arena_season_emblems(char out[][40], int max);
/* The season titles won, newest first ("DEC 2026 ACR ARENA CLASS A"), for the pilot career's TITLES page. */
int arena_season_titles(char out[][64], int max);
/* One line for a news ticker: "ARENA SEASON DEC 2026: 14 DAYS LEFT. YOU: ACR ARENA #12". */
void arena_season_headline(char *out, size_t size);
int arena_read_text(const char *text);
/* The same, the cursor on arena list row `row` (0 Phantasma, 1 MoA
 * SUB-ARENA, 2 MoA, 3 the Community Arena, 4 on the Ex Arenas; the hangar
 * menu's ARENA items). */
#define ARENA_ROW_COMMUNITY 3
#define ARENA_ROW_EX        4
#define ARENA_ROW_AC2       12   /* [Gen2] AC2 ARENA, Gen 2 builds only (GARAGE > AC2 ARENA) */
#define ARENA_ROW_ACR       13   /* ACR ARENA (ARENA > ACR ARENA, 2026-12-15) */
#define ARENA_ROW_ACR2      14   /* ACR DEEP LEAGUE (ARENA > DEEP LEAGUE, 2026-12-15) */
/* ACR ARENA's / ACR DEEP LEAGUE's opponent at disc rank r: its emblem spec (emblem.c acr_emblem_64), "" none. */
const char *arena_acr_emblem(int arena, int disc_rank);
/* Hireable wingmen (wingmen.c): ACR ARENA / DEEP LEAGUE arena's AC at disc
 * rank d (NULL: out of the list here), its class line and team. */
const acr_gen1_rogue_foe *arena_acr_ac(int arena, int d, char *cls, size_t cls_size, char *team, size_t team_size);
void arena_open_at(int row);
int arena_hub_available(int row);
/* After arena_open_at: whether to open the disc picker for Phantasma (once). */
int arena_take_import(void);
arena_command arena_input(garage_action a);
void arena_draw(float hud_w, int elapsed_ms);

/* After YES on a challenge the VS screen runs (as Rogue Arena's); 1 once
 * it is done: start the fight in arena_fight_info(). */
int arena_vs_due(void);
/* 1 once after RETRY / NEXT started a fight: show no loading card. */
int arena_take_quick(void);

/* The fight to start (the same layout as Rogue Arena's) and its round
 * length in ms (0 = no time limit). */
const rogue_fight *arena_fight_info(void);
/* Community rankings (docs/RANKINGS.md): builds `a` (fighter 0) and `b`
 * (fighter 1) from the Community Arena list as arena_fight_info(), on
 * `stage`; `a_options` gets a's options and `a_ai` its pilot (b's is the
 * fight's own, as for any arena opponent). 0: a code isn't in the list. */
int arena_rank_prepare(const char *a, const char *b, int stage, uint16_t *a_options, acr_gen1_ai_profile *a_ai);
int arena_rank_count(void);              /* builds in the list (after the checks) */
/* The ACR Ranker: a freshly fetched list in place of the loaded one (every
 * build, none hidden on this PC); the builds kept / left out by the checks;
 * "AC / PILOT" of a code (the code itself if it isn't in the list). */
int arena_rank_use_list(const char *text);
int arena_rank_dropped(void);
void arena_rank_names(const char *code, char *out, size_t size);
const char *arena_rank_code(int i);
/* Entry i's fingerprint (acr_gen1_community_entry.fp): a re-submitted entry
 * under the same code gets a new one, and the ranker fights it again. */
uint32_t arena_rank_fp(int i);
/* The arena fight in arena_fight_info(): 1 a ranked ladder (Phantasma, MoA,
 * MoA Sub-Arena), 2 the Community Arena, 3 an Ex Arena (AI pilot training
 * records which). */
int arena_fight_kind(void);
/* Emblem unlocks: arena a's opponent at disc rank r has been beaten at least
 * once (the ladder's DEFEATED); how many places arena a has (0 none). */
int arena_beaten(int a, int disc_rank);
/* Missions (docs/missions/RUNNER.md): a Raven beaten in a mission leaves the list; the game's end brings them back. */
void arena_mission_raven(int rank);
void arena_mission_game_end(void);
/* The player's rank on Master of Arena's main ladder (1 best, 0 none). */
int arena_moa_rank(void);
/* 1 once after arena_fight_over: a Master of Arena main-arena opponent was beaten for the first time. */
int arena_take_first_moa_win(void);
int arena_places(int a);
/* The imported arena opponent whose AC is called `ac` (any arena), or NULL. */
const acr_gen1_rogue_foe *arena_find_ac(const char *ac);
int32_t arena_round_ms(void);
/* The fight's own song (XA id), -1 = the usual random one: Nine-Ball's "9". */
int arena_fight_song(void);
/* The opponent's own option parts, -1 = the usual (Nine-Ball only for now). */
int arena_fight_options(void);
/* A community build's own CHANGE COLOR paint for the opponent: 1 = filled
 * (draw it with all 48 colours), 0 = use the fight's 4 colours. */
int arena_fight_paint(uint8_t out[4][4][3]);
/* The Community Arena's builds for MAIL's COMMUNITY ARENA thread (mail.h). */
struct mail_community;
const struct mail_community *arena_mail_community(void);

/* Live rankings (2026-12-16, docs/RANKINGS.md): once at start-up (after
 * mail_startup): a rankings notice from the list in hand, a background
 * fetch of the current list, and asking the relay which entries are this
 * player's (player: the save's player id, may give NULL / ""). Then
 * arena_comm_idle each frame: the answers, a new fetch every 30 minutes.
 * arena_comm_mine_add: a code the relay gave this PC's submit. */
void arena_comm_online(char *(*player)(void));
void arena_comm_idle(void);
void arena_comm_mine_add(const char *code);
/* [Gen2] The fight in arena_fight_info() is against an Armored Core 2 Raven
 * (the AC2 ARENA): its index in the Gen 2 roster (gen2_roster_*, acs.toml),
 * else -1. main.c then fights it as GEN 2 TEST does. */
int arena_fight_gen2(void);
/* [Gen2] Whether the AC2 ARENA can be fought now: one player on this PC only
 * (main.c sets it each frame; not in split screen, two hubs or online). */
void arena_set_gen2_ok(int ok);
/* [Gen2] B3: whether you fly your GEN 2 GARAGE AC in the AC2 ARENA (main.c
 * sets it each frame from SETTINGS > TEST OPPONENT > GEN 2 PILOT: anything
 * but YOUR AC). Then the fight's fighter 0 is marked GEN2_FOE_MARK,
 * GEN2_GARAGE_INDEX (gen2_ac.h), an AC that fails AC2's garage check can't
 * sortie, and prize money goes into the Gen 2 garage (gen2_garage_pay), not
 * your Gen 1 credits. */
void arena_set_gen2_pilot(int on);
/* 1 if the fight in arena_fight_info() is flown in your Gen 2 garage AC. */
int arena_fight_gen2_pilot(void);
/* 1: the opponent's energy never over-discharges (Nine-Ball). */
int arena_fight_no_overdrain(void);
/* The fight is over: 1 won, 2 lost, 3 draw (a loss). Books the result and
 * pays a win into the garage; 1 = the garage changed (save it). */
int arena_fight_over(int result);
void arena_result_other(acr_gen1_hangar *h, int result);   /* with player 2's ladder swapped in */
/* Online co-op (multiplayer step 3): the picker's fight foe (its id on
 * arena *arena's ladder; -1 the Community Arena), and the partner's own
 * result against it on their own ladder (A.s, saved); msg: a line to show.
 * 1 = their rank moved. */
int arena_fight_foe(int *arena);
/* The fight being set up pays the picker (it is not their rematch). The
 * partner's rule (owner, 2026-12-02): they climb only when the foe is their
 * own next challenge too; else a paid win gives them its prize money only. */
int arena_fight_paid(void);
int arena_result_remote(acr_gen1_hangar *h, int arena, int foe, int result, int paid, char *msg, int cap);
void arena_swap_player(void);
/* Multiplayer step 4: the partner's open offer pinned at the top of the
 * ARENA list and ladders ("" or NULL: none). Up from the first row reaches
 * it; A there returns AC_READY. */
/* Split screen's two hubs: these screens as player 0 / 1 left them, from here on. */
void arena_use_player(int who);
void arena_set_pin(const char *label);
void arena_partner_gate(int on);   /* split screen: confirming a challenge returns AC_PARTNER */
void arena_go(void);               /* after AC_PARTNER: on to the VS screen and the fight */    /* split screen: player 1's / player 2's ladder */
void arena_reset_ladder(void);   /* a new game's ladder (player 2's new save) */

/* Co-op Arena in a big match (owner, 2026-12-15: "increase coop to 4 players
 * and just multiply enemies"): the imported disc opponents, whatever this
 * save's ladders say, so every PC with the same import finds the same one.
 * arena_coop_at: entry i's arena and rank and a short label ("MOA 3 AC /
 * PILOT"); 0 = no such entry. arena_coop_foe: that opponent as fighter 1 of
 * `out` (parts, colours, Human PLUS, pilot, name) and its option parts;
 * 0 = this import doesn't have it. Gen 2 (AC2) entries are left out. */
int arena_coop_count(void);
int arena_coop_at(int i, int *arena, int *rank, char *label, size_t size);
int arena_coop_foe(int arena, int rank, rogue_fight *out, uint16_t *options);
/* QUICK MATCH's AI ghost: a Community Arena entry as fighter 1 (0: no list). */
int arena_quick_ghost(uint32_t pick, rogue_fight *out, uint16_t *options, char *pilot, size_t pilot_size);

/* RAVEN NEWS (raven_news.h): your rank in arena a (0 none) and the disc
 * rank of the pilot one place above you (*above, 0 none). */
int arena_league_place(int a, int *above);

#endif
