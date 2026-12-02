/* SYSTEM > SETTINGS > VIDEO and AUDIO, kept in settings.toml beside the
 * save. VIDEO: fullscreen or a window, the window's size, the fight HUD's
 * frame (4:3 or wide; F9 in a fight), its colour and the lock sight's
 * thickness (hud_look.h) and smooth or stepped animation (F5). Also kept
 * here: AUTO SAVE (the hub's DATA > AUTO SAVE, garage.c).
 * AUDIO: fight sounds and menu sounds, 0..10 each. AI PILOTS: the
 * computer pilots' brain (ORIGINAL or ACR UTILITY (HARD)) and the original
 * brain's style (each opponent's own disc, Phantasma or Master of Arena)
 * and AC TEST's opponent (Gen 1 or the Gen 2 test AC, Gen 2 project);
 * docs/AI.md. Changes apply at once;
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
    int ai_utility;    /* 0 the original arena AI, 1 the ACR utility brain everywhere */
    int ai_style;      /* ACR_GEN1_STYLE_*: 0 own disc, 1 Phantasma, 2 Master of Arena */
    int gen2_test;     /* [Gen 2] AC TEST's opponent: 0 its Gen 1 AC, 1 the Armored Core 2 test AC standing
                          still, 2 the test AC flown by the computer pilot */
    int world_mirror;  /* 1 maps the discs' way round (2026-11-29 fix), 0 the old mirrored maps;
                          applies from the next stage loaded (acr_gen1_stage.h) */
    int hud_color;     /* HUD_LOOK_*: what the fight HUD draws in place of green (0 green, the standard) */
    int lock_sight;    /* HUD_LOOK_SIGHT_*: 0 small (the game's hairline), 1 medium, 2 large (thicker inward) */
    int autosave;      /* 1 the game saves by itself (standard); 0 only DATA > SAVE writes the save */
} game_settings;

#define SETTINGS_PAGE_AI 2

extern game_settings g_settings;

void settings_defaults(void);
void settings_load(void);
int  settings_save(void);
void settings_window_size(int index, int *w, int *h);

typedef struct settings_ui {
    int page;          /* 0 VIDEO, 1 AUDIO, 2 AI PILOTS */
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
