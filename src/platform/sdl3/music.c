/* Music (2026-11-30): the disc's own songs, played from the import.
 *
 * Master of Arena's music is XA audio, GG/BGM/BGM00-03.XA, eight stereo songs
 * interleaved per file; song id = file x 16 + channel (ACG1PLUS
 * docs/research/sound-map.md section 6/7). The import keeps those files' raw
 * 2,352-byte sectors (<import>/disc/GG/BGM/BGMnn.XA.raw2352), so nothing new
 * is read from the disc: each song is decoded from there as it plays, on the
 * audio thread, and loops at its end-of-file sector.
 *
 * The menu (garage) song is not XA: it is a SEQ on the sound chip
 * (MENU_VAB.T 2-4), played by menu_song.c from the import (2026-11-30). */
#include "music.h"
#include "menu_song.h"

#include <SDL3/SDL.h>
#include <string.h>

#define SECTOR 2352
#define GROUPS 18

static SDL_AudioStream *g_stream;
static SDL_IOStream *g_file;     /* the song's .raw2352, read by the audio thread */
static int g_channel = -1;       /* -1: silent */
static int g_song = -1;
static Sint64 g_sectors;
static Sint64 g_pos;             /* next sector */
static int g_stereo = 1, g_rate = 37800;
static int g_old[2], g_older[2]; /* decoder history, per side */
static float g_volume = 0.7f;
static char g_dir[1100];
static int g_menu;               /* the menu song is playing (menu_song.c) */
static int g_menu_loaded;
static Uint64 g_fade_at, g_fade_ms;   /* a fade-out in progress (music_fade_out) */        /* -1 tried and not in the import */

static const int k_k0[4] = { 0, 60, 115, 98 };
static const int k_k1[4] = { 0, 0, -52, -55 };

/* One 4-bit sound unit (28 samples) into out[step * j]. */
static void unit(const Uint8 *group, int u, int side, Sint16 *out, int step) {
    const int head = group[4 + u];
    const int shift = head & 15, filter = (head >> 4) & 3;
    for (int j = 0; j < 28; ++j) {
        const Uint8 b = group[16 + j * 4 + (u >> 1)];
        int t = (Sint16)((u & 1 ? b >> 4 : b & 15) << 12) >> (shift > 12 ? 12 : shift);
        int s = t + ((g_old[side] * k_k0[filter] + g_older[side] * k_k1[filter] + 32) >> 6);
        s = SDL_clamp(s, -32768, 32767);
        g_older[side] = g_old[side];
        g_old[side] = s;
        out[j * step] = (Sint16)s;
    }
}

/* The next sector of the song's channel, decoded; 0 frames at its end. */
static int next_sector(Sint16 *pcm) {
    Uint8 s[SECTOR];
    while (g_pos < g_sectors) {
        SDL_SeekIO(g_file, g_pos * SECTOR, SDL_IO_SEEK_SET);
        ++g_pos;
        if (SDL_ReadIO(g_file, s, SECTOR) != SECTOR) return -1;
        const Uint8 channel = s[17], submode = s[18], coding = s[19];
        if (channel != g_channel || !(submode & 0x04)) continue;   /* another song, or not audio */
        if ((coding >> 4) & 3) continue;                           /* 8-bit: not used by this disc */
        g_stereo = coding & 1;
        g_rate = (coding >> 2) & 3 ? 18900 : 37800;
        int frames = 0;
        for (int g = 0; g < GROUPS; ++g) {
            const Uint8 *group = s + 24 + g * 128;
            if (g_stereo) {
                for (int u = 0; u < 8; u += 2) {
                    unit(group, u, 0, pcm + frames * 2, 2);
                    unit(group, u + 1, 1, pcm + frames * 2 + 1, 2);
                    frames += 28;
                }
            } else {
                for (int u = 0; u < 8; ++u) { unit(group, u, 0, pcm + frames, 1); frames += 28; }
            }
        }
        if (submode & 0x80) g_pos = g_sectors;   /* end of the song */
        return frames;
    }
    return -1;
}

static void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional, int total) {
    (void)user; (void)total;
    static Sint16 pcm[GROUPS * 8 * 28 * 2];
    if (g_menu) {
        const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, MENU_SONG_RATE };
        SDL_SetAudioStreamFormat(stream, &spec, NULL);
        while (additional > 0) {
            const int frames = 1024;
            menu_song_render(pcm, frames);
            SDL_PutAudioStreamData(stream, pcm, frames * 4);
            additional -= frames * 4;
        }
        return;
    }
    while (additional > 0 && g_file && g_channel >= 0) {
        int frames = next_sector(pcm);
        if (frames < 0) {   /* the end: round again */
            g_pos = 0;
            g_old[0] = g_old[1] = g_older[0] = g_older[1] = 0;
            if ((frames = next_sector(pcm)) < 0) { g_channel = -1; break; }
        }
        const SDL_AudioSpec spec = { SDL_AUDIO_S16, g_stereo ? 2 : 1, g_rate };
        SDL_SetAudioStreamFormat(stream, &spec, NULL);
        const int bytes = frames * (g_stereo ? 4 : 2);
        SDL_PutAudioStreamData(stream, pcm, bytes);
        additional -= bytes;
    }
}

int music_open(const char *import_dir) {
    if (SDL_strcmp(g_dir, import_dir ? import_dir : "")) g_menu_loaded = 0;   /* another import: read the song again */
    SDL_strlcpy(g_dir, import_dir ? import_dir : "", sizeof g_dir);
    if (g_stream) return 1;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return 0;
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, 37800 };
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (!g_stream) { SDL_Log("music: no output: %s", SDL_GetError()); return 0; }
    SDL_SetAudioStreamGain(g_stream, g_volume);
    SDL_ResumeAudioStreamDevice(g_stream);
    return 1;
}

void music_close(void) {
    if (g_stream) { SDL_DestroyAudioStream(g_stream); g_stream = NULL; }
    if (g_file) { SDL_CloseIO(g_file); g_file = NULL; }
    g_menu = 0;
    menu_song_free();
    g_menu_loaded = 0;
}

void music_set_volume(float v) {
    g_volume = SDL_clamp(v, 0.0f, 1.0f);
    if (g_stream && !g_fade_at) SDL_SetAudioStreamGain(g_stream, g_volume);
}

int music_play(int song) {
    if (!g_stream || song < 0 || song > 63) return 0;
    if (song == g_song && g_channel >= 0) return 1;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/disc/GG/BGM/BGM%02d.XA.raw2352", g_dir, song / 16);
    SDL_IOStream *f = SDL_IOFromFile(path, "rb");
    if (!f) { SDL_Log("music: no %s (import without the music)", path); return 0; }
    if (g_fade_at) { g_fade_at = 0; SDL_SetAudioStreamGain(g_stream, g_volume); }
    SDL_LockAudioStream(g_stream);
    if (g_file) SDL_CloseIO(g_file);
    g_file = f;
    g_menu = 0;
    g_sectors = SDL_GetIOSize(f) / SECTOR;
    g_pos = 0;
    g_channel = song % 16;
    g_song = song;
    g_old[0] = g_old[1] = g_older[0] = g_older[1] = 0;
    SDL_ClearAudioStream(g_stream);
    SDL_UnlockAudioStream(g_stream);
    return 1;
}

void music_stop(void) {
    if (!g_stream) return;
    SDL_LockAudioStream(g_stream);
    g_channel = -1;
    g_song = -1;
    g_menu = 0;
    if (g_file) { SDL_CloseIO(g_file); g_file = NULL; }
    SDL_ClearAudioStream(g_stream);
    SDL_UnlockAudioStream(g_stream);
}

void music_fade_out(int ms) {
    if (!g_stream || g_fade_at || music_playing() < 0) return;
    g_fade_at = SDL_GetTicks();
    g_fade_ms = ms > 0 ? (Uint64)ms : 1;
}

void music_tick(void) {
    if (!g_stream || !g_fade_at) return;
    const Uint64 t = SDL_GetTicks() - g_fade_at;
    if (t >= g_fade_ms || music_playing() < 0) {   /* faded (or stopped meanwhile): silent, gain back */
        music_stop();
        g_fade_at = 0;
        SDL_SetAudioStreamGain(g_stream, g_volume);
        return;
    }
    SDL_SetAudioStreamGain(g_stream, g_volume * (1.0f - (float)t / (float)g_fade_ms));
}

int music_playing(void) { return g_menu ? MUSIC_MENU : g_channel >= 0 ? g_song : -1; }

int music_play_menu(void) {
    if (!g_stream) return 0;
    if (g_menu) return 1;
    if (!g_menu_loaded) {
        g_menu_loaded = menu_song_load(g_dir) ? 1 : -1;
        if (g_menu_loaded < 0) SDL_Log("music: no menu song in %s/unpacked/GG/MS/MENU_VAB (re-import?)", g_dir);
    }
    if (g_menu_loaded < 0) return 0;
    if (g_fade_at) { g_fade_at = 0; SDL_SetAudioStreamGain(g_stream, g_volume); }
    SDL_LockAudioStream(g_stream);
    if (g_file) { SDL_CloseIO(g_file); g_file = NULL; }
    g_channel = -1;
    g_song = -1;
    menu_song_restart();
    g_menu = 1;
    SDL_ClearAudioStream(g_stream);
    SDL_UnlockAudioStream(g_stream);
    return 1;
}

int music_fight_song(Uint32 seed) {
    /* The ten the disc picks from for VS and the Arena (VS START 0x800B348C). */
    static const int k_fight[10] = { 16, 17, 19, 20, 23, 32, 33, 38, 50, 54 };
    return k_fight[seed % 10];
}
