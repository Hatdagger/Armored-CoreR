/* A mission file's squad intro (acr_gen1_custom.h `intro = "squad"`; owner,
 * 2026-12-07, Salvage Squad: "an intro for the stage focusing on the 3 units
 * ground boosting into the map in a formation then switch to the player
 * dropping in to the desert before taking control"; 2026-12-08: "their intro
 * should show them already boosting and when player takes control they should
 * still be approaching from off field. don't recycle arena camera intros for
 * missions. should be a unique intro for the mission").
 *
 * It runs on the fight intro's clock (live_ms below 0 holds the player's
 * controls; A skips), with its own shots, in ms since it started
 * (MISSION_INTRO_MS long). Nothing of the arena's intro is used: no READY
 * swing, no READY / GO words; the last shot hands straight to the fight
 * camera and the controls come at once.
 *   0    -  500  black (the squad is already boosting underneath), fading in
 *   500  - 3000  alongside the formation, ground boosting in, the camera ahead
 *                and off to one flank keeping pace; the mission's name
 *   3000 - 5200  a low camera planted off the flank of their path: they boost
 *                past it; an ENEMY SQUAD plate with "AC / PILOT" names
 *   5200 - 7800  the player's AC dropping onto its start, from a low camera in
 *                front of where it lands (off screen, the squad is put far out
 *                on the line toward the player, still boosting)
 *   7800 - 9400  over the player's shoulder toward the squad closing in from
 *                the distance; the last 700 ms ease into the fight camera
 * main.c moves the ACs: the squad holds forward + boost the whole intro (their
 * energy kept full), the player is held out of sight, then let fall from
 * DROP_HEIGHT above its start. At the controls the squad is about 10,000 away
 * and the AI takes them. Coordinates are the fight's drawn world (y up), as
 * fight_intro.h. */
#ifndef MISSION_INTRO_H
#define MISSION_INTRO_H

#define MISSION_INTRO_MS        9400
#define MISSION_INTRO_BLACK_MS   500.0f
#define MISSION_INTRO_PASS_MS   3000.0f
#define MISSION_INTRO_DROP_MS   5200.0f
#define MISSION_INTRO_WATCH_MS  7800.0f
#define MISSION_INTRO_HAND_MS    700.0f   /* the last shot's ease into the fight camera */
#define MISSION_INTRO_DROP_HEIGHT 2600    /* world units above its start the player falls from */
#define MISSION_INTRO_RUN_A     7600      /* the run in: start this far back from the pass point (about 4.5 s) */
#define MISSION_INTRO_RUN_B    17000      /* at the cut: put this far from the player, toward it */
#define MISSION_INTRO_RUN_END  10000      /* a skip: this far from the player (about where the run ends) */

typedef struct mission_intro_scene {
    int squad;                   /* 1..3 */
    float ac[3][3];              /* the squad ACs' feet now */
    float yaw;                   /* their run past (radians; forward is (sin, 0, cos)) */
    float stop[3];               /* the middle of the formation where they pass */
    float own[3];                /* the player's AC now (falling) */
    float own_ground[3];         /* where it lands */
    float own_yaw;
    float fight_eye[3], fight_look[3];   /* the fight camera this frame (the last shot eases into it) */
} mission_intro_scene;

void mission_intro_camera(const mission_intro_scene *s, float t_ms, float eye[3], float look[3]);

/* The overlay on the HUD grid (hud_w x 480): the opening black, the bars, the
 * mission's name, the squad's names, the skip line. Sized for a 4:3 CRT at
 * 480 lines (nothing under 12 HUD units). */
void mission_intro_draw(float hud_w, float t_ms, const char *mission, const char *const names[3], int squad);

#endif
