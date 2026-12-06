/* Stage ambience (ambience.h), 2026-11-30.
 *
 * Each fight stage carries its own small sound bank in its map file
 * (FDAT 5s + 4, the "map bank", slot 1, sound ids 64-127; ACG1PLUS
 * docs/research/sound-map.md section 4). Every sample in those banks loops.
 * Ocean Platform (stage 39) is the only stage with program 0 tone 14 (id
 * 113): its water, which plays under the whole fight and on alone once the
 * music fades at the end (owner, 2026-11-30).
 *
 * Read straight from the import (unpacked/GG/COM/FDAT/NNN.bin, where the bank
 * list sits: count, size-prefixed VAB headers, then bodies each led by their
 * slot), decoded at load, played as a loop at the tone's pitch for note 60
 * (44,100 Hz x 2^((60 - centre - fine / 128) / 12)) and level. Fades in like
 * the tone's slow attack. Not placed in the world.
 *
 * Which stages have which ambience is a table (k_amb): only what's been
 * confirmed by ear is in it. */
#include "ambience.h"

#include <SDL3/SDL.h>
#include <math.h>

#define RATE 44100

static const struct { int stage, prog, tone; float level; } k_amb[] = {
    { 39, 0, 14, 0.8f },   /* Ocean Platform: water (id 113) */
};

static SDL_AudioStream *g_stream;
static Sint16 *g_pcm;           /* the loop, at RATE */
static long g_frames, g_loop, g_pos;
static float g_gain = 0.7f, g_level;
static int g_fade;              /* frames into the fade-in */
static char g_dir[1100];

static Uint16 le16(const Uint8 *p) { return (Uint16)(p[0] | (p[1] << 8)); }

static void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional, int total) {
    (void)user; (void)total;
    Sint16 out[1024];
    while (additional > 0 && g_pcm && g_frames > 0) {
        for (int i = 0; i < 1024; ++i) {
            if (g_pos >= g_frames) g_pos = g_loop;
            const float f = g_fade < RATE ? (float)g_fade++ / RATE : 1.0f;   /* ~1 s fade-in */
            out[i] = (Sint16)(g_pcm[g_pos++] * g_level * f);
        }
        SDL_PutAudioStreamData(stream, out, sizeof out);
        additional -= (int)sizeof out;
    }
}

int ambience_open(const char *import_dir) {
    SDL_strlcpy(g_dir, import_dir ? import_dir : "", sizeof g_dir);
    if (g_stream) return 1;
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return 0;
    const SDL_AudioSpec spec = { SDL_AUDIO_S16, 1, RATE };
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, NULL);
    if (!g_stream) return 0;
    SDL_SetAudioStreamGain(g_stream, g_gain);
    SDL_ResumeAudioStreamDevice(g_stream);
    return 1;
}

void ambience_set_volume(float v) {
    g_gain = SDL_clamp(v, 0.0f, 1.0f);
    if (g_stream) SDL_SetAudioStreamGain(g_stream, g_gain);
}

void ambience_stop(void) {
    if (!g_stream) return;
    SDL_LockAudioStream(g_stream);
    SDL_free(g_pcm);
    g_pcm = NULL;
    g_frames = 0;
    SDL_ClearAudioStream(g_stream);
    SDL_UnlockAudioStream(g_stream);
}

/* The tone's sample, decoded (VAG ADPCM) with its loop start. */
static Sint16 *decode(const Uint8 *d, size_t bytes, long *frames, long *loop) {
    static const int f0[5] = { 0, 60, 115, 98, 122 }, f1[5] = { 0, 0, -52, -55, -60 };
    Sint16 *pcm = SDL_malloc((bytes / 16 * 28 + 28) * sizeof *pcm);
    if (!pcm) return NULL;
    long n = 0, ls = -1;
    int s1 = 0, s2 = 0;
    for (size_t b = 0; b + 16 <= bytes; b += 16) {
        const int shift = d[b] & 15, flags = d[b + 1];
        int filter = d[b] >> 4;
        if (filter > 4) filter = 0;
        if ((flags & 4) && ls < 0) ls = n;
        for (int j = 0; j < 28; ++j) {
            int nib = (d[b + 2 + j / 2] >> ((j & 1) * 4)) & 15;
            if (nib >= 8) nib -= 16;
            int x = shift <= 12 ? (nib * 4096) >> shift : 0;
            x += (s1 * f0[filter] + s2 * f1[filter] + 32) >> 6;
            x = SDL_clamp(x, -32768, 32767);
            pcm[n++] = (Sint16)x;
            s2 = s1;
            s1 = x;
        }
        if (flags & 1) break;
    }
    *frames = n;
    *loop = ls < 0 ? 0 : ls;
    return pcm;
}

int ambience_start(int stage) {
    ambience_stop();
    if (!g_stream) return 0;
    int k = -1;
    for (int i = 0; i < (int)SDL_arraysize(k_amb); ++i) if (k_amb[i].stage == stage) k = i;
    if (k < 0) return 0;
    char path[1200];
    SDL_snprintf(path, sizeof path, "%s/unpacked/GG/COM/FDAT/%03d.bin", g_dir, 5 * stage + 4);
    size_t n = 0;
    Uint8 *d = SDL_LoadFile(path, &n);
    if (!d) return 0;
    int ok = 0;
    /* The bank list's first header. */
    size_t i = 0;
    while (i + 4 <= n && SDL_memcmp(d + i, "pBAV", 4)) ++i;
    if (i >= 8 && i + 32 <= n) {
        const Uint8 *h = d + i;
        const size_t hl = (size_t)SDL_Swap32LE(*(const Uint32 *)(d + i - 4));
        const unsigned ps = le16(h + 0x12), vs = le16(h + 0x16);
        const size_t sizes = 32 + 2048 + 512 * (size_t)ps;
        const size_t body = i + hl + 8;   /* past the body's size and slot words */
        int blk = -1, used = 0;
        for (int p = 0; p < 128 && blk < 0; ++p)
            if (h[32 + 16 * p]) { if (p == k_amb[k].prog) blk = used; ++used; }
        if (blk >= 0 && hl <= n - i && sizes + 512 <= hl) {
            const Uint8 *pr = h + 32 + 16 * k_amb[k].prog;
            const Uint8 *t = h + 32 + 2048 + 512 * (size_t)blk + 32 * (size_t)k_amb[k].tone;
            const unsigned v = le16(t + 22);
            size_t at = 0;
            for (unsigned j = 1; j < v && j <= vs; ++j) at += (size_t)le16(h + sizes + 2 * j) << 3;
            const size_t len = v && v <= vs ? (size_t)le16(h + sizes + 2 * v) << 3 : 0;
            long frames = 0, loop = 0;
            Sint16 *raw = len && body + at + len <= n ? decode(d + body + at, len, &frames, &loop) : NULL;
            if (raw && frames > 1) {
                const double step = pow(2.0, (60.0 - t[4] - t[5] / 128.0) / 12.0);
                const long m = (long)(frames / step);
                Sint16 *pcm = SDL_malloc((size_t)(m > 0 ? m : 1) * sizeof *pcm);
                for (long q = 0; pcm && q < m; ++q) {
                    const double x = q * step;
                    const long a = (long)x;
                    const long b = a + 1 < frames ? a + 1 : loop;
                    pcm[q] = (Sint16)(raw[a] + (raw[b] - raw[a]) * (x - a));
                }
                if (pcm && m > 1) {
                    SDL_LockAudioStream(g_stream);
                    g_pcm = pcm;
                    g_frames = m;
                    g_loop = (long)(loop / step);
                    if (g_loop >= m) g_loop = 0;
                    g_pos = 0;
                    g_fade = 0;
                    g_level = k_amb[k].level * (t[2] / 127.0f) * (pr[1] / 127.0f);
                    SDL_UnlockAudioStream(g_stream);
                    ok = 1;
                } else SDL_free(pcm);
            }
            SDL_free(raw);
        }
    }
    SDL_free(d);
    return ok;
}

void ambience_close(void) {
    ambience_stop();
    if (g_stream) { SDL_DestroyAudioStream(g_stream); g_stream = NULL; }
}
