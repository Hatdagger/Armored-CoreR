#ifndef ACR_MENU_SONG_H
#define ACR_MENU_SONG_H
/* Master of Arena's menu (garage) song: the disc's one SEQ, played through
 * its own instruments (GG/MS/MENU_VAB.T entries 2-4) by a small sequencer
 * that does what the sound chip did (menu_song.c). Read straight from the
 * import, nothing converted. Plain C, no SDL, so a tool can render it too. */
#include <stddef.h>
#include <stdint.h>

#define MENU_SONG_RATE 44100

/* Loads <import>/unpacked/GG/MS/MENU_VAB/002-004.bin. 0: not in the import. */
int  menu_song_load(const char *import_dir);
void menu_song_free(void);
void menu_song_restart(void);
/* Stereo 16-bit frames at MENU_SONG_RATE; the song loops from the top at its end. */
void menu_song_render(int16_t *out, int frames);
/* Song length in frames (one pass), 0 when not loaded. */
long menu_song_length(void);
#endif
