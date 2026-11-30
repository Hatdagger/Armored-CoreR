#ifndef ACR_MUSIC_H
#define ACR_MUSIC_H
/* The disc's own music, from the import (music.c). Every loading card stops it. */
#include <SDL3/SDL.h>

int  music_open(const char *import_dir);   /* 0: no audio output */
void music_close(void);
void music_set_volume(float v);            /* 0..1 (SETTINGS > SOUND > MUSIC) */
int  music_play(int song);                 /* XA song id 0..63 (file x 16 + channel); 0: not in the import */
void music_stop(void);
#define MUSIC_MENU 100                     /* music_playing(): the menu song */
int  music_play_menu(void);                /* the garage / menu song (menu_song.c); 0: not in the import */
void music_fade_out(int ms);               /* fade the playing song to silence, then stop it */
void music_tick(void);                     /* once a frame: runs the fade */
int  music_playing(void);                  /* the song id, -1 none */
int  music_fight_song(Uint32 seed);        /* one of the ten VS / Arena songs */

#endif
