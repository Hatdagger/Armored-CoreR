/* The pre-fight intro (SYSTEM > SETTINGS > GRAPHICS > FIGHT INTRO,
 * docs/FIGHT-INTRO.md): before READY, a slow fly-over of the stage with the
 * match card, each AC up close with its name, then a wide shot from behind
 * the player that READY eases down into the fight camera while the HUD
 * fades in. Looks only: the fight's clock (acr_gen1_match live_ms below 0,
 * rules.intro_ms) holds every control until GO, on both PCs online and on
 * both halves of a split screen, and a skip (A) jumps everyone to READY.
 *
 * Shots, in ms since the intro started (ACR_GEN1_INTRO_MS long):
 *   0     - 5000   a slow glide over the field between the ACs; the match card from 1200
 *   5000  - 8500   the AC this view faces, low and in front, drifting round it
 *   8500  - 12000  this view's own AC, the same way mirrored
 *   12000 - 14000  wide from high behind the own AC, sinking toward the fight camera
 * Matches bigger than 1v1 (owner, 2026-12-13: "If matches are larger than
 * 1v1 we should change how intros are done for each team"): the two
 * close-ups are team shots instead, the facing team first, then your own,
 * each pulled back and up to take in the whole group (own_r / foe_r), and
 * the plates name the team and list its pilots.
 * READY (ACR_GEN1_READY_MS) then blends from wherever the intro stood (or
 * was skipped) into the fight camera. Coordinates are the fight's drawn
 * world (y up), as main.c's camera uses. */
#ifndef FIGHT_INTRO_H
#define FIGHT_INTRO_H

#define FIGHT_INTRO_SHOT_FOE   5000.0f   /* the opponent's close-up first (owner, 2026-12-07) */
#define FIGHT_INTRO_SHOT_OWN   8500.0f   /* then the player's own */
#define FIGHT_INTRO_SHOT_WIDE 12000.0f

typedef struct fight_intro_scene {
    float own[3], foe[3];        /* the feet of this view's AC and of the AC it faces */
    float own_yaw, foe_yaw;      /* facings (radians; forward is (sin, 0, cos)) */
    float own_r, foe_r;          /* team shots: how far the group spreads round own_team / foe (0: one AC) */
    float own_team[3];           /* team shots: the middle of this view's team (own stays this view's AC) */
    /* Where the shots stand, picked by the caller so the stage doesn't block
     * them (walls, pillars, ceilings): */
    float fly_side;              /* the fly-over: which side of the two ACs it glides along (1 / -1) */
    float fly_r;                 /* ... and how far out to that side, a scale (1 = the full way) */
    float fly_h;                 /* ... and how high, a scale (1 = the full height; lower under roofs) */
    float wide_ang;              /* the wide shot: radians round from straight behind the own AC */
    float wide_h;                /* ... and how high it starts, a scale (1 = the full height) */
} fight_intro_scene;

/* The eye and the point it looks at, t_ms into the intro. `follow` is a
 * point the eye can be pulled back toward if a wall is in the way (the
 * caller clips against the stage). */
void fight_intro_camera(const fight_intro_scene *s, float t_ms, float eye[3], float look[3], float follow[3]);

/* READY: from the intro's last eye / look to the fight camera's, k 0..1
 * of the way (smoothed: slow out, slow in). The eye swings round `centre`
 * (the own AC) rather than cutting straight across, so coming from a
 * close-up in front of the AC (a skip) it goes round it, not through it. */
void fight_intro_blend(const float centre[3], const float from_eye[3], const float from_look[3], const float to_eye[3],
                       const float to_look[3], float k, float eye[3], float look[3]);

/* 0..1 smoothed (slow at both ends). */
float fight_intro_ease(float k);

typedef struct fight_intro_card {
    const char *mode;            /* e.g. "ARENA MATCH", "VERSUS" */
    const char *stage;           /* the stage's name ("" none) */
    const char *ac[2], *pilot[2];   /* [0] this view's side, [1] the side it faces ("" none); [1]'s plate shows first */
    int online;                  /* the skip line says either player skips */
    int teams;                   /* team intro: ac[] are team names, pilot[] their pilots' list (no "PILOT" label) */
    const char *card_line;       /* team intro with more than two teams: one line in place of "A VS B" (NULL: A VS B) */
} fight_intro_card;

/* The intro's overlay on this view's HUD grid (hud_w x 480): thin bars top
 * and bottom, the match card over the fly-over, the name plate on each
 * close-up, and the skip line. Sized for a 4:3 CRT at 480 lines: nothing
 * smaller than 12 HUD units, and long names shrink to fit the view. */
void fight_intro_draw(float hud_w, float t_ms, const fight_intro_card *c);

#endif
