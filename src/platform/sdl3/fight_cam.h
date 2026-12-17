/* The replay viewer and photo mode (docs/REPLAYS.md): their controls, their
 * cameras and the words over the picture. The fight loop (main.c) runs the
 * replay (fight_replay.h) and draws the fight from these cameras.
 *
 * REPLAY (Y / Tab once a round is over, arena, VS, Rogue Arena, missions;
 * not online): A play / pause, LB / RB 5 s back / on, d-pad up / down the
 * speed, d-pad left / right which AC, X the camera (CHASE, ORBIT, TV,
 * FREE), Y photo mode, Start (F5) saves it to a file (replay_file.h), Back
 * hides the words, B back to the result.
 * PHOTO MODE (the pause menu, or Y in a replay): the fight stands still; a
 * free camera (left stick moves, right stick looks, LT / RT down / up,
 * LB / RB zoom), X the picture's look (CRT, CRT FLAT, CLEAN), A takes it
 * (the photos folder beside the saves), Y hides the help, B back. */
#ifndef FIGHT_CAM_H
#define FIGHT_CAM_H

#include <SDL3/SDL.h>

enum { FCAM_CHASE, FCAM_ORBIT, FCAM_TV, FCAM_FREE, FCAM_MODES };

/* What the fight loop has to do after an event or a frame. */
enum { FCAM_DO_NONE, FCAM_DO_EXIT_REPLAY, FCAM_DO_EXIT_PHOTO, FCAM_DO_SAVE_REPLAY };

/* Starts the viewer (fr_play_open done), watching `follow`. */
void fcam_replay_open(int follow, int fighters);
/* Photo mode from where the camera stands now (eye, look: draw world, y up). */
void fcam_photo_open(const float eye[3], const float look[3]);
/* Spectating a live online fight (docs/SPECTATING.md): the viewer's cameras
 * while the fight goes on; d-pad left / right the pilot (only ACs still up,
 * `alive` a bit per fighter), X the camera, Back hides the words. Every other
 * press stays the game's. It only looks: the match is not touched. */
void fcam_spectate_open(int follow, int fighters, unsigned alive);
int  fcam_spectate_on(void);
void fcam_spectate_close(void);
void fcam_spectate_alive(unsigned alive);
int  fcam_replay_on(void);
int  fcam_photo_on(void);
/* Either: the game's HUD stays hidden. */
int  fcam_hides_hud(void);
void fcam_close_all(void);

/* An event while the viewer or photo mode is up: 1 if it was theirs (it
 * always is while they are up). *todo: FCAM_DO_*. */
int  fcam_event(const SDL_Event *e, int *todo);
/* Once a frame: the sticks and held keys (pads may hold NULLs), the frame's
 * real time. Returns the replay steps to run this frame. */
int  fcam_frame(SDL_Gamepad *const pads[], int npads, float dt_s, int step_ms, int fighters);
/* The replay jumped (a seek, or back to the start) since the last call:
 * the effects and sounds start again. */
int  fcam_jumped(void);
/* Between the last two replay steps (0..1) for drawing. */
float fcam_alpha(void);
/* The AC watched (CHASE follows it with the game's own camera). */
int  fcam_follow(void);
/* The camera: given the watched AC (draw world, y up) and the camera the
 * game worked out, 1 if this one replaces it (eye / look set). */
int  fcam_camera(const float ac[3], float ac_yaw, float eye[3], float look[3]);
/* The lens: 1 normal, under 1 zoomed in. */
float fcam_zoom(void);
/* The camera may go through walls (FREE and photo mode). */
int  fcam_free_flight(void);

/* A line over the picture for a few seconds (e.g. "REPLAY SAVED"). */
void fcam_note(const char *text);

/* A photo is due this frame (drawn without the words): its look
 * (PHOTO_*), -1 none. fcam_photo_saved tells how it went. */
int  fcam_photo_due(void);
void fcam_photo_saved(const char *name_or_null);

/* Testing aids (ACR_REPLAY_CAM, ACR_REPLAY_PAUSE, ACR_PHOTO_AT): the camera,
 * the pause, and a photo taken this frame in that look. */
void fcam_test_set(int mode, int paused, int follow);
void fcam_test_photo(int style);

/* The words over the picture (after the fight's HUD), 480-high HUD grid. */
void fcam_draw(float hud_w, int hud_frame, int pos, int first, int total, int step_ms, int has_pad, const char *follow_name);

#endif
