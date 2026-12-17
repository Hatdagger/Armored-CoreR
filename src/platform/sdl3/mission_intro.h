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

/* A mission file's battle intro (`intro = "battle"`; owner, 2026-12-14: "missions
 * need intros and transitions too. it's just so boring and repetitive to get
 * same thing every time" and, of the AC1 dunes map, "let's repurpose that stage
 * for some kind of big battle"). Its own shots, none of the squad intro's or the
 * arena's. Both forces are already moving (the units' AI runs through it: the
 * lines close and the first shots fly); you are held out of sight, then put
 * behind your own line ground boosting forward, and take over at full speed.
 *   0    -  500  black, fading in
 *   500  - 3800  high over the gap between the two forces, sliding along it, the
 *                mission's name
 *   3800 - 6600  low on the sand in front of the enemy force as it comes on; an
 *                ENEMY FORCES plate with what it has
 *   6600 - 8800  behind your side's line, looking past it at the enemy; an
 *                ALLIED FORCES plate
 *   8800 - 11000 your AC ground boosting in from behind the line, the camera
 *                low beside it, easing into the fight camera over the last 700
 * Coordinates as mission_intro_scene's (drawn world, y up). */
#define BATTLE_INTRO_MS        11000
#define BATTLE_INTRO_HIGH_MS    3800.0f
#define BATTLE_INTRO_FOE_MS     6600.0f
#define BATTLE_INTRO_OWN_MS     8800.0f
#define BATTLE_INTRO_RUN        3600     /* you start your run this far behind your start (about 2.2 s of boost) */

typedef struct battle_intro_scene {
    float foe[3], own_side[3];   /* the middle of each force at the start (own side: allies, else your start) */
    float foe_now[3], own_now[3];   /* ... and now (the forces move through the intro) */
    float own[3];                /* your AC now */
    float own_yaw;               /* your run's way (radians; forward is (sin, 0, cos)) */
    float fight_eye[3], fight_look[3];
} battle_intro_scene;

void battle_intro_camera(const battle_intro_scene *s, float t_ms, float eye[3], float look[3]);

/* What each side has, for the plates (counted when the intro starts). */
typedef struct battle_intro_counts {
    int foe_ac, foe_mt, foe_air, foe_later;   /* later: held back (waves) */
    int own_ac, own_mt, own_air;
} battle_intro_counts;

/* The overlay (hud_w x 480 HUD grid, 4:3 CRT at 480 lines: nothing under 12). */
void battle_intro_draw(float hud_w, float t_ms, const char *mission, const battle_intro_counts *n);

/* ---- More camera intros (2026-12-14; owner: "missions need intros and
 * transitions too. it's just so boring and repetitive to get same thing
 * every time"). A mission file picks one with `intro = "..."`, or gets one
 * picked from what it has (acr_gen1_custom_intro). Each has its own shots
 * and its own way in from black; they share the battle intro's state in
 * main.c (g_bintro): you are held out of sight until your part, the units'
 * AI runs through it, the controls come at its end, A skips.
 *   recon  (ACR_GEN1_INTRO_RECON, 8,600 ms): static breaking up into a
 *          RECON FEED from high over the enemy (a slow turn, scan lines,
 *          TARGETS plate), then your AC standing on its start, the camera
 *          swinging round from its front to behind it.
 *   insert (ACR_GEN1_INTRO_INSERT, 7,800 ms): shutters opening on a wide
 *          shot from high behind your start over the field (mission and
 *          client), then low beside your AC ground boosting in (OBJECTIVE
 *          plate). The run is as long as the way behind your start is clear
 *          (up to 9,000).
 *   rival  (ACR_GEN1_INTRO_RIVAL, 9,400 ms): a red wipe; high over the gap;
 *          low in front of the lead enemy AC with its AC / PILOT plate and
 *          a line from its pilot; then your run in from behind your start.
 * Every style's overlay is sized for a 4:3 CRT at 480 lines. */
#define RECON_INTRO_MS     8600
#define RECON_INTRO_FEED_MS 5000.0f    /* the feed ends: you, on your start */
#define INSERT_INTRO_MS    7800
#define INSERT_INTRO_WIDE_MS 3400.0f
#define INSERT_INTRO_RUN_MAX 9000
#define RIVAL_INTRO_MS     9400
#define RIVAL_INTRO_HIGH_MS 3000.0f
#define RIVAL_INTRO_FACE_MS 6400.0f
#define INTRO_BOOST_SPEED  1.6f        /* world units a ms a ground boost covers (about) */

/* Its length (ms) for a style (ACR_GEN1_INTRO_*). */
int mission_intro_style_ms(int style);

typedef struct intro_style_scene {
    battle_intro_scene b;        /* the forces, your AC, the fight camera */
    float start[3];              /* your start (where you take over) */
    float run_from[3];           /* where your run begins */
    float run_at;                /* ms: your AC is on its run (or on its start) from here */
    int have_rival;
    float rival[3], rival_now[3];   /* the lead enemy AC at the count, and now */
    float recon_turn;            /* recon: the feed's camera turned this far round the enemy (radians; main.c picks a clear view) */
} intro_style_scene;

void intro_style_camera(int style, const intro_style_scene *s, float t_ms, float eye[3], float look[3]);

/* The words for a style's overlay. */
typedef struct intro_style_words {
    const char *mission, *client;
    const char *rival_ac, *rival_pilot, *rival_line;   /* rival: the lead enemy AC */
    int rival_boss;                                    /* ... a boss AC (2026-12-17): BOSS AC over its name */
} intro_style_words;

void intro_style_draw(int style, float hud_w, float t_ms, const intro_style_words *w, const battle_intro_counts *n);

#endif
