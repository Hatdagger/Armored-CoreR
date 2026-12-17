/* Fight sounds: Master of Arena's shared fight bank (FDAT 205, exported by
 * acr-import to <import>/sfx/NN.wav; which sample is which:
 * docs/research/gen1-sound.md), mixed in software and played through SDL.
 *
 * Presentation only, like fx.h: it watches the fight from outside (shots
 * appearing and ending, AP, boosting, locks, energy) and never changes it.
 * Sounds from either AC are placed by distance and side from the listening
 * AC; the warnings (perimeter, low AP, energy red zone, forced charging)
 * and the lock beeps are the listening AC's own, as the game's are. Which
 * sound plays when, its volume, pitch and priority come from the game's
 * code (docs/feel/sound-hud.md); the warnings' timing is battle_warn.h.
 *
 * Volumes come from SETTINGS > AUDIO (sfx_set_volume); ACR_SFX_VOLUME=0..100
 * sets both instead and wins over the settings (default 70; 0 = off).
 * ACR_SFX_LOG=1 prints each sound as it starts (for headless tests). */
#ifndef ACR_SFX_H
#define ACR_SFX_H

#include <stdint.h>

#include "../../gen1/acr_gen1_battle.h"

/* Loads the sounds and opens the audio device (once). 1 when sounds are
 * ready; 0 (silent) if the import has no sfx/ or there is no audio. The
 * menus call it too (their clicks), before any fight. */
int  sfx_open(const char *import_dir);
void sfx_close(void);

/* Split audio: player 2's sounds on their own output (an SDL playback
 * device id), stereo there; 0 puts them back on the shared one. 1 if done. */
int sfx_p2_output(uint32_t device);

/* SETTINGS > AUDIO: fight sounds and menu / screen sounds, 0..1 each
 * (ignored when ACR_SFX_VOLUME is set). */
void sfx_set_volume(float fight, float menu);

/* The HUD's weapon names for a fighter's weapon slots, as fx_set_weapons:
 * they pick each weapon's firing sound. Kept by pointer. */
void sfx_set_weapons(int fighter, const char (*types)[24], int count);

/* Forget every shot seen and stop every sound (a new round). */
void sfx_reset(void);

typedef struct sfx_listen {
    int view;            /* the AC whose ears and warnings these are */
    unsigned beeps;      /* its warning beeps due since the last update (BATTLE_WARN_BEEP_*) */
    int round_over;      /* no warnings, no loops */
    /* Split audio (two players on one shared screen): `view` is heard in
     * mono on the left, `view2` (with its own beeps2) in mono on the right. */
    int split;
    int view2;
    unsigned beeps2;
    /* [Gen2] Each fighter's Armored Core 2 movement, where it moves by
     * AC2's rules (acr_gen2_link.h; on = 0: no link, its Gen 2 sounds then
     * go by what the Gen 1 fight shows): the AC2 state (ACR_GEN2_ST_*),
     * the overboost charge's frames and the shield. Gen 2 builds only. */
    struct { uint8_t on, state, shield_up; int16_t ob_charge; } gen2[ACR_GEN1_MAX_FIGHTERS];
    /* [Gen2] The listening AC's computer voice (0-5, acr_gen2_acfile_voice;
     * -1: none, a Gen 1 AC) and which lines it speaks: 1 test mode (GEN 2
     * TEST: "main system engaging test mode"), 0 combat mode (the arena). */
    int gen2_voice;
    int gen2_test_mode;
} sfx_listen;

/* Once a frame, after the fight has stepped. `now_ns` is a steady clock. */
void sfx_update(const acr_gen1_battle *b, const sfx_listen *l, uint64_t now_ns);

/* ---- menu and screen sounds (not placed in the world) ---- */

enum {
    SFX_UI_BACK, SFX_UI_CURSOR, SFX_UI_OK, SFX_UI_EQUIP,   /* the menu bank's (sfx/menu-*.wav) */
    SFX_VS_SHOT, SFX_VS_SHOT_LAST, SFX_VS_DOOR,           /* Rogue Arena's VS screen (rogue_sound.c) */
    SFX_WIN_STING, SFX_WIN_TICK,                          /* its victory screen */
    SFX_MAIL,                                             /* NEW MAIL (mail.c makes it) */
    SFX_UI_COUNT
};
/* Plays one, centred, at its own level. */
void sfx_ui(int id);
/* Stops one if it is playing. */
void sfx_ui_stop(int id);
/* Gives slot `id` a sound (22050 Hz mono float; sfx keeps the buffer). */
void sfx_set_ui(int id, float *pcm, int frames);
/* A menu or screen sound as loaded: its PCM, length and sample rate (NULL if none). */
const float *sfx_ui_pcm(int id, int *frames, int *rate);
/* A fight bank sample (sfx/NN.wav) as loaded, or NULL. */
const float *sfx_sample(int n, int *frames);

#endif
