/* SYSTEM > SETTINGS > VIDEO and AUDIO, kept in settings.toml beside the
 * save. VIDEO: fullscreen or a window, the window's size, the fight HUD's
 * frame (4:3 or wide; F9 in a fight), its colour and the lock sight's
 * thickness (hud_look.h), smooth or stepped animation (F5), and the speed
 * settings 3D RESOLUTION, ANTI-ALIASING and FRAME RATE. Also kept
 * here: AUTO SAVE (the hub's DATA > AUTO SAVE, garage.c).
 * GRAPHICS: VISUALS (UPGRADED as standard, 2026-12-08: every look beyond
 * the disc's on; ORIGINAL turns them all off; docs/GRAPHICS.md) and FIGHT
 * INTRO (on as standard; docs/FIGHT-INTRO.md).
 * ACCESSIBILITY: COLOR VISION, TEXT and AIM ASSIST (docs/ACCESSIBILITY.md).
 * AUDIO: fight sounds, menu sounds, music and controller VIBRATION, 0..10 each. TEST OPPONENT
 * (Gen 2 builds only): AC TEST's opponent (Gen 1 or the Gen 2 test AC).
 * The AI brain / style choices were taken off (2026-12-03): computer pilots
 * fly the original AI in each opponent's own style; docs/AI.md. Changes apply at once;
 * main.c reads the values and puts them into effect (settings_ui.apply). */
#ifndef SETTINGS_H
#define SETTINGS_H

#include "garage.h"

#define SETTINGS_WINDOW_SIZES 5

typedef struct game_settings {
    int fullscreen;    /* 0 window, 1 fullscreen */
    int window;        /* index into settings_window_size */
    int hud_wide;      /* 0 4:3, 1 wide */
    int smooth_anim;   /* 1 smooth, 0 stepped */
    int fx_volume;     /* 0..10 */
    int menu_volume;   /* 0..10 */
    int music_volume;  /* 0..10 (2026-11-30) */
    int vibration;     /* SOUND > VIBRATION: controller shake on hits, 0 (off)..10, 7 standard (2026-12-10; rumble.h) */
    int ai_utility;    /* always 0 (2026-12-03: no longer a setting, not read or written) */
    int ai_style;      /* always 0, ACR_GEN1_STYLE_NATIVE (same) */
    int gen2_test;     /* [Gen 2] AC TEST's opponent: 0 its Gen 1 AC, 1 the Armored Core 2 test AC standing
                          still, 2 the test AC flown by the computer pilot */
    int world_mirror;  /* 1 maps the discs' way round (2026-11-29 fix), 0 the old mirrored maps;
                          applies from the next stage loaded (acr_gen1_stage.h) */
    int hud_color;     /* HUD_LOOK_*: what the fight HUD draws in place of green (0 green, the standard) */
    int lock_sight;    /* HUD_LOOK_SIGHT_*: 0 small (the game's hairline), 1 medium, 2 large (thicker inward) */
    int autosave;      /* 1 the game saves by itself (standard); 0 only DATA > SAVE writes the save */
    /* Speed (2026-12-07, docs/PERFORMANCE.md); looks only, never what happens in a fight: */
    int render_scale;  /* 3D RESOLUTION: 0 full (standard), 1 1080, 2 720, 3 480 lines at most */
    int antialias;     /* ANTI-ALIASING: 1 on (standard, 4x where the driver has it), 0 off; from the next start */
    int frame_cap;     /* FRAME RATE: 0 the screen's own (standard), 1 60 at most, 2 30 at most */
    /* GRAPHICS (2026-12-07, docs/GRAPHICS.md); looks only. Since 2026-12-08 one row, VISUALS, sets them
       all (settings_visuals): 1 UPGRADED (standard) every one on, 0 ORIGINAL every one off (the look before them).
       The fields below follow it; they are no longer settings of their own. */
    int visuals;
    int ac_lighting;   /* AC LIGHTING: 0 classic (one fixed light), 1 disc (the stage area's own light) */
    int flash_lights;  /* FLASH LIGHTS: 1 muzzle flashes, hits and explosions light the ACs near them */
    int glow;          /* GLOW: 1 a soft halo round flashes, fire, energy shots and boost flames */
    int shadows;       /* SHADOWS: 0 round (the disc's blob), 1 in the AC's own shape */
    int contrails;     /* CONTRAILS: 1 white trails behind ACs boosting high and fast under a blue sky */
    int landing_dust;  /* LANDING DUST: 1 a ring of dust where an AC lands (a splash on water) */
    int boost_dust;    /* BOOST DUST: 1 dust behind ground boosts and sparks on a skid stop */
    int damage_smoke;  /* DAMAGE SMOKE: 1 smoke from ACs below half their AP */
    int splashes;      /* WATER SPLASHES: 1 splashes from steps in water and shots hitting it */
    int heat_haze;     /* HEAT HAZE (2026-12-08): 1 hot air shimmers behind boosters and at energy barrels */
    /* FIGHT INTRO (2026-12-07, docs/FIGHT-INTRO.md): 1 (standard) a skippable intro (a glide, the match card,
       close-ups) before READY in Arena and VS fights (online: the host's), 0 straight to READY as before */
    int fight_intro;
    /* TITLE SCREEN (2026-12-16, docs/TITLE.md): 2 (standard) the intro movie, then the title screen (left
       alone it plays demos); 1 the title screen only; 0 straight to the hub, as before */
    int title_screen;
    /* PLAYERS' EMBLEMS (2026-12-15): 1 (standard) other players' emblems show on their ACs online
       (pictures of their own too, sent from their PC), 0 their shoulders stay bare */
    int player_emblems;
    /* [Gen 2] GEN 2 OPPONENT (roadmap step 2): which AC2 AC GEN 2 TEST fights, an index into the
       import's gen2/ac2/acs.toml (gen2_ac.h; 0 the test AC) */
    int gen2_opponent;
    /* [Gen 2] GEN 2 PILOT (Phase B step B1): what you fly in GEN 2 TEST. 0 your own (Gen 1) AC,
       i + 1 the AC2 AC at place i in the import's gen2/ac2/acs.toml, SETTINGS_GEN2_PILOT_GARAGE (the
       standard) the AC built in GEN 2 GARAGE (B2), or the test AC while there is none */
    int gen2_pilot;
    /* ACCESSIBILITY (2026-12-17, docs/ACCESSIBILITY.md); none of them changes a fight's rules:
       COLOR VISION: ACR_VISION_* (acr_vision.h), the palette every HUD and menu colour goes through (0 standard);
       TEXT: ACR_TEXT_* (acr_render.h), 0 standard, 1 bold, 2 large;
       AIM ASSIST: AIM_ASSIST_* (aim_assist.h), 0 off (standard). Never online, in split-screen versus or
       while AI pilot training records the fight. */
    int color_vision;
    int text_style;
    int aim_assist;
} game_settings;
#define SETTINGS_GEN2_PILOT_GARAGE 255

#define SETTINGS_RENDER_SCALES 4
#define SETTINGS_FRAME_CAPS 3
/* The 3D's height at most for settings.render_scale (0 = full size). */
int settings_render_height(int render_scale);
/* Frames a second at most for settings.frame_cap (0 = the screen's own). */
int settings_frame_cap_fps(int frame_cap);

#define SETTINGS_PAGE_AI 2
#define SETTINGS_PAGE_GRAPHICS 3
#define SETTINGS_PAGE_ACCESS 4

extern game_settings g_settings;

void settings_defaults(void);
/* VISUALS: sets every upgrade field from g_settings.visuals. */
void settings_visuals(void);
void settings_load(void);
int  settings_save(void);
void settings_window_size(int index, int *w, int *h);

typedef struct settings_ui {
    int page;          /* 0 VIDEO, 1 AUDIO, 2 TEST OPPONENT (Gen 2 builds), 3 GRAPHICS, 4 ACCESSIBILITY */
    int cur;
    int apply;         /* set when a value changed: main.c applies g_settings and clears it */
    char message[80];
    int message_ms;
} settings_ui;

void settings_open(settings_ui *ui, int page);
/* Returns 1 when the page is left (saved). */
int  settings_input(settings_ui *ui, garage_action a);
void settings_draw(settings_ui *ui, float hud_w, int elapsed_ms);

#endif
