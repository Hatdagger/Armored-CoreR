/* The front of the game (owner, 2026-12-16: "Add an intro movie, title
 * screen, attract video"), docs/TITLE.md:
 *
 *  - INTRO MOVIE: at start, a short film made in the engine: two of the
 *    disc's arena ACs fight on one of its stages, both flown by their own
 *    pilots, filmed with set shots (a crane, a low track, an orbit, over the
 *    shoulder, a close-up) under black bars, with our own lines of story,
 *    then the logo. Any button skips it.
 *  - TITLE SCREEN: the logo over a stage seen from a slow, high camera,
 *    PRESS START. Any button goes on to the hub.
 *  - ATTRACT: left alone on the title for TITLE_IDLE_MS, the game plays a
 *    DEMO (two arena ACs, the fight's own camera and HUD with a few set shots
 *    between), then the movie the next time, taking turns. Any button goes
 *    back to the title.
 *
 * Looks only: these fights book nothing (no ladder, record, credits, AI
 * pilot training or rankings) and the player's save isn't touched.
 * SYSTEM > SETTINGS > GRAPHICS > TITLE SCREEN: MOVIE + TITLE (standard),
 * TITLE ONLY, OFF (straight to the hub, as before). Sized for a 4:3 CRT
 * at 480 lines: no text under 12 HUD units. */
#ifndef TITLE_H
#define TITLE_H

#include <stdint.h>

#define TITLE_IDLE_MS 25000    /* on the title, untouched: then the demo / the movie */
#define TITLE_DEMO_MS 50000    /* a demo fight at most (it ends sooner if an AC is destroyed) */
#define TITLE_MOVIE_MS 41000   /* the intro movie, start to the logo's fade */

/* What the title screen asks main.c for. */
typedef enum title_command {
    TITLE_STAY = 0,
    TITLE_GO_HUB,      /* START pressed: on to the hub */
    TITLE_GO_DEMO,     /* idle: a demo fight */
    TITLE_GO_MOVIE,    /* idle: the intro movie */
} title_command;

/* The import, for the background's stages (as given, not copied). */
void title_set_dir(const char *import_dir);
/* Whether demos and the movie can run (this import has at least two arena
 * opponents); without, the title just waits. */
void title_set_fights_ok(int ok);
/* Opening the title (at start, or back from a demo / the movie): a fresh
 * background stage, the idle clock restarts and the logo builds itself in
 * (logo_up 1: it is up already, straight from the movie's last shot). */
void title_open(uint64_t now_ms, int logo_up);
/* A button, key, click or tap on the title (START / A / Enter goes on;
 * anything else restarts the idle clock too). */
title_command title_press(uint64_t now_ms);
/* A stick or d-pad push: restarts the idle clock. */
void title_poke(uint64_t now_ms);
/* Once a frame: the idle clock (TITLE_GO_DEMO / TITLE_GO_MOVIE, taking turns). */
title_command title_tick(uint64_t now_ms);
/* The title screen on the HUD grid (hud_w x 480), over a clear screen. */
void title_draw(float hud_w, int pixel_w, int pixel_h, uint64_t now_ms);
/* The logo, centred at cy: `build` 0..1 is how far it has built itself in
 * (the letters wiping in, the rule drawing out), `a` its opacity. */
void title_logo(float hud_w, float cy, float build, float a);

/* ---- the films (the demo and the movie) ---- */

/* The two ACs, as main.c's camera sees the fight's drawn world (y up). */
typedef struct title_cine_scene {
    float a[3], b[3];          /* the feet of fighter 0 and fighter 1 */
    float a_yaw, b_yaw;        /* facings (radians; forward is (sin, 0, cos)) */
    float side;                /* which side of the line between them the side-on shots stand (1 / -1) */
} title_cine_scene;

/* Which shot is on t_ms into the film (an index that changes at each cut). */
int title_cine_shot(float t_ms, int movie);
/* The shot's camera at t_ms with nothing smoothed (to try where it stands
 * against the stage). 0: the fight's own camera then. */
int title_cine_raw(const title_cine_scene *s, float t_ms, int movie, float eye[3], float look[3], float subj[3]);

/* The camera t_ms into the movie (movie 1) or the demo (0). 1: eye / look
 * set, and subj, the point on the AC the shot is about (a wall between it
 * and the eye pulls the eye in toward it); 0: this moment uses the fight's
 * own chase camera. dt_ms smooths the eye as the ACs move (it snaps on each
 * new shot). */
int title_cine_camera(const title_cine_scene *s, float t_ms, int movie, float dt_ms, float eye[3], float look[3], float subj[3]);
/* Whether a set shot (not the fight's own camera) is on t_ms into the film. */
int title_cine_on(float t_ms, int movie);
/* The movie's overlay: the bars, the fades between shots, the story lines,
 * the AC names, the logo at the end, the skip line. */
void title_movie_draw(float hud_w, float t_ms, const char *ac_a, const char *ac_b, const char *stage);
/* The demo's overlay: DEMO, PRESS START, the match card at the start. */
void title_demo_draw(float hud_w, float t_ms, const char *ac_a, const char *ac_b, const char *stage);

#endif
