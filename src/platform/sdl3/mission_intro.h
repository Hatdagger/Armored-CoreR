/* A mission file's squad intro (acr_gen1_custom.h `intro = "squad"`; owner,
 * 2026-12-07, Salvage Squad: "an intro for the stage focusing on the 3 units
 * ground boosting into the map in a formation then switch to the player
 * dropping in to the desert before taking control").
 *
 * It runs on the fight intro's clock (fight_intro.h: live_ms below 0 holds
 * every control, A skips to READY, READY eases into the fight camera), with
 * its own shots, in ms since it started (MISSION_INTRO_MS long):
 *   0    - 3600  the squad ground boosting in formation, the camera ahead of
 *                them and off to one side, keeping pace
 *   3600 - 6600  a low camera at their stopping place, watching them come in
 *                and brake, their names on a plate
 *   6600 - 10000 the player's AC dropping into the desert, from a low camera
 *                in front of where it lands
 * main.c moves the ACs (the squad boosts on held inputs; the player is held
 * out of sight, then let fall from DROP_HEIGHT above its start). Coordinates
 * are the fight's drawn world (y up), as fight_intro.h. */
#ifndef MISSION_INTRO_H
#define MISSION_INTRO_H

#define MISSION_INTRO_MS        10000
#define MISSION_INTRO_ARRIVE_MS 3600.0f
#define MISSION_INTRO_DROP_MS   6600.0f
#define MISSION_INTRO_BOOST_MS  4200.0f   /* the squad holds forward + boost this long, then coasts to a stop */
#define MISSION_INTRO_DROP_HEIGHT 2600    /* world units above its start the player falls from */

typedef struct mission_intro_scene {
    int squad;                   /* 1..3 */
    float ac[3][3];              /* the squad ACs' feet now */
    float yaw;                   /* their facing (radians; forward is (sin, 0, cos)) */
    float stop[3];               /* the middle of the spots they stop on */
    float own[3];                /* the player's AC now (falling) */
    float own_ground[3];         /* where it lands */
    float own_yaw;
} mission_intro_scene;

void mission_intro_camera(const mission_intro_scene *s, float t_ms, float eye[3], float look[3]);

/* The overlay on the HUD grid (hud_w x 480): the bars, the mission's name,
 * the squad's names over the arrival, the skip line. Sized for a 4:3 CRT at
 * 480 lines (nothing under 12 HUD units). */
void mission_intro_draw(float hud_w, float t_ms, const char *mission, const char *const names[3], int squad);

#endif
