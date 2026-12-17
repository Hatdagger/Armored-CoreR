/* Fight sounds (sfx.h). Which sample plays for what comes from listening
 * to them (the user's labels) and from the game's code
 * (docs/research/gen1-sound.md, docs/feel/sound-hud.md): the movement
 * sounds, their volumes (0-127, as the game's), pitches, distances and the
 * voice priorities are the VS engine's (FDAT 209); the warnings' timing is
 * battle_warn.c. Shot volumes are still set by ear. */
#include "sfx.h"
#include "battle_warn.h"
#include "acr_gen1_roster.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <string.h>

/* Samples (VAB sample numbers, sfx/NN.wav). */
enum {
    S_FOOTSTEP = 1, S_QUAD_STEP = 2 /* sound 18 */, S_TREADS = 4 /* sound 16, loops */, S_EXPLOSION = 5, S_GUN_LOCKED = 10 /* sound 42 (VS 0x80080470) */, S_LASER = 7, S_BOOST_START = 9, S_LOCK = 11, S_CANNON = 12,
    S_LANDING = 13, S_MACHINE_GUN = 14, S_MISSILE = 18, S_PULSE = 20, S_RIFLE = 21, S_BLADE = 23,
    S_PERIMETER = 27, S_AP_LOW = 28, S_RED_ZONE = 29, S_DRAINED = 30, S_BOOST = 31,
    S_LOCK_NEW = 32, S_LOCK_FULL = 33, S_BIG_EXPLOSION = 34, S_LEG_HUM = 37 /* sound 13, loops */,
    S_COUNT = 39
};
/* [Gen2] Armored Core 2's sounds share the sample table after the fight
 * bank: its battle bank by the code the game plays it with (G2_BASE + code,
 * gen2/ac2/sfx), then the listening AC's computer voice, 16 lines
 * (gen2/ac2/voice/N). docs/research/gen2-sound.md. */
#if ACR_GEN2
#define G2_CODES 64
#define G2_BASE  S_COUNT
#define G2_VOICE (G2_BASE + G2_CODES)
#define G2_LINES 16
#define NS (G2_VOICE + G2_LINES)
#else
#define NS S_COUNT
#endif

/* The hard landing's thud is sound 5: the cannon's sample, #12. */
#define S_HARD_LANDING S_CANNON

/* Each sample's priority: the weight of the sound id that plays it (FDAT
 * 205's id table, record +8). When every voice is busy a new sound takes
 * the lowest-weight one below its own weight (VS 0x80053154); the two
 * area / AP alarms (5,000) beat everything. 0 = 1,000. */
static const uint16_t k_weight[S_COUNT] = {
    [S_FOOTSTEP] = 200, [S_EXPLOSION] = 500, [S_BOOST_START] = 900, [S_MACHINE_GUN] = 200,
    [S_MISSILE] = 200, [19] = 200, [S_RIFLE] = 200, [S_BOOST] = 200, [S_BIG_EXPLOSION] = 600,
    [S_PERIMETER] = 5000, [S_AP_LOW] = 5000,
};
static int weight_of(int n) { return n > 0 && n < S_COUNT && k_weight[n] ? k_weight[n] : 1000; }

#define RATE 22050      /* the game's own sample rate (the fight bank, the made screen sounds) */
#define MIX_RATE 48000  /* the mix (2026-11-28: was 22,050 with nearest-sample reads, which sounded gritty) */
#define DECLICK 96      /* frames a cut-off click fades out over (2 ms), so a restart doesn't pop */
#define VOICES 48      /* the game has 22 for the fight (twice with split audio); the rest are for the menus' own sounds */

typedef struct sample { float *pcm; int frames, loop_start; double step; } sample;   /* step: its rate / MIX_RATE */
static sample g_s[NS];

static sample g_ui[SFX_UI_COUNT];      /* menu and screen sounds */

typedef struct voice {
    const sample *s;
    double pos, rate;     /* rate: samples a frame (1 = 22050 Hz; the game's pitch offsets move it) */
    float l, r;
    int key;              /* > 0: a held loop, found again by key */
    int weight;           /* priority (k_weight) */
    int n;                /* fight bank sample, 0 for menu sounds */
    int side;             /* split audio: the listener it was started for (0 / 1) */
    int fade;             /* > 0: fading out over this many more frames, then stopped (DECLICK) */
} voice;
static voice g_v[VOICES];
static SDL_AudioStream *g_stream;
static SDL_AudioDeviceID g_dev;
/* Split audio with player 2 on their own output: player 2's voices (side
 * 1) are mixed into g_stream2 on that device, everyone else's into
 * g_stream. g_v stays under g_stream's lock (g_stream2's feed takes it). */
static SDL_AudioStream *g_stream2;
static SDL_AudioDeviceID g_dev2;
static int g_dual;
static float g_master = 0.7f;   /* fight sounds */
static float g_menu = 0.7f;     /* menu and screen sounds */
static int g_env_volume;        /* ACR_SFX_VOLUME given: it wins over the settings */
static int g_log, g_tried, g_ok;
/* Last time the fight was heard (sfx_update). Held loops (boost) only live
 * while a fight is updating them: once the fight stops calling in (menus,
 * results, a screen opened mid-round) the mixer lets them go, so a boost
 * held as the fight ended can't keep playing over the menus. */
static uint64_t g_fight_ns;
#define LOOP_TIMEOUT_NS 200000000ull

/* ---- the mixer (the audio thread; the stream's lock guards g_v) ---- */

/* The mix's ceiling (2026-11-29). Several loud sounds at once add up past
 * full scale; cutting the tops off flat (the old hard clamp) is the harsh
 * "recorded too loud" sound. Up to LIMIT_KNEE nothing changes; above it the
 * signal is bent smoothly toward full scale and never reaches it. */
#define LIMIT_KNEE 0.75f
static float soft_limit(float x) {
    const float a = fabsf(x);
    if (a <= LIMIT_KNEE) return x;
    const float y = LIMIT_KNEE + (1.0f - LIMIT_KNEE) * tanhf((a - LIMIT_KNEE) / (1.0f - LIMIT_KNEE));
    return x < 0.0f ? -y : y;
}

static void SDLCALL feed(void *user, SDL_AudioStream *stream, int additional, int total) {
    (void)total;
    const int out = user != NULL;   /* 1: player 2's own output */
    float buf[2 * 512];
    if (SDL_GetTicksNS() - g_fight_ns > LOOP_TIMEOUT_NS)
        for (int i = 0; i < VOICES; ++i) if (g_v[i].key) { g_v[i].s = NULL; g_v[i].key = 0; }
    while (additional > 0) {
        const int frames = SDL_min(additional / 8 + 1, 512);
        SDL_memset(buf, 0, sizeof(float) * 2 * (size_t)frames);
        for (int i = 0; i < VOICES; ++i) {
            voice *v = &g_v[i];
            if (!v->s) continue;
            if (g_dual ? (v->side == 1) != out : out) continue;
            for (int f = 0; f < frames; ++f) {
                int p = (int)v->pos;
                if (p >= v->s->frames) {
                    if (!(v->s->loop_start >= 0 && v->key)) { v->s = NULL; break; }
                    v->pos = (double)v->s->loop_start + (v->pos - (double)v->s->frames);
                    p = (int)v->pos;
                    if (p < v->s->loop_start || p >= v->s->frames) { v->pos = v->s->loop_start; p = v->s->loop_start; }
                }
                /* linear interpolation between this sample and the next (the loop's start at its end) */
                const int q = p + 1 < v->s->frames ? p + 1 : (v->s->loop_start >= 0 && v->key ? v->s->loop_start : -1);
                const float a = v->s->pcm[p], b = q >= 0 ? v->s->pcm[q] : 0.0f, fr = (float)(v->pos - (double)p);
                float x = a + (b - a) * fr;
                if (v->fade > 0) {
                    x *= (float)v->fade / DECLICK;
                    if (--v->fade == 0) { v->s = NULL; break; }
                }
                buf[2 * f] += x * v->l;
                buf[2 * f + 1] += x * v->r;
                v->pos += (v->rate > 0 ? v->rate : 1.0) * v->s->step;
            }
        }
        for (int f = 0; f < 2 * frames; ++f) buf[f] = soft_limit(buf[f]);
        SDL_PutAudioStreamData(stream, buf, (int)(sizeof(float) * 2 * (size_t)frames));
        additional -= 8 * frames;
    }
}

static int load_wav_path(int n, const char *path) {
    SDL_AudioSpec spec;
    Uint8 *data = NULL;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path, &spec, &data, &len)) return 0;
    if (spec.format != SDL_AUDIO_S16LE || spec.channels != 1) { SDL_free(data); return 0; }
    const int frames = (int)(len / 2);
    float *pcm = SDL_malloc(sizeof(float) * (size_t)(frames ? frames : 1));
    if (!pcm) { SDL_free(data); return 0; }
    const Sint16 *s = (const Sint16 *)data;
    for (int i = 0; i < frames; ++i) pcm[i] = (float)s[i] / 32768.0f;
    SDL_free(data);
    g_s[n].pcm = pcm;
    g_s[n].frames = frames;
    g_s[n].loop_start = -1;
    g_s[n].step = (double)(spec.freq > 0 ? spec.freq : RATE) / MIX_RATE;
    return 1;
}

static int load_wav(int n, const char *dir) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/sfx/%02d.wav", dir, n);
    return load_wav_path(n, path);
}

static int load_named(const char *dir, const char *name, sample *out) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/sfx/%s.wav", dir, name);
    SDL_AudioSpec spec;
    Uint8 *data = NULL;
    Uint32 len = 0;
    if (!SDL_LoadWAV(path, &spec, &data, &len)) return 0;
    if (spec.format != SDL_AUDIO_S16LE || spec.channels != 1 || len < 2) { SDL_free(data); return 0; }
    const int frames = (int)(len / 2);
    float *pcm = SDL_malloc(sizeof(float) * (size_t)frames);
    if (!pcm) { SDL_free(data); return 0; }
    const Sint16 *s = (const Sint16 *)data;
    for (int i = 0; i < frames; ++i) pcm[i] = (float)s[i] / 32768.0f;
    SDL_free(data);
    out->pcm = pcm;
    out->frames = frames;
    out->loop_start = -1;
    out->step = (double)(spec.freq > 0 ? spec.freq : RATE) / MIX_RATE;   /* menu clicks: their own rate (2026-11-28 import) */
    return 1;
}

/* sounds.toml: the loop points (n = .. then loop_start = ..). */
static void load_loops(const char *dir) {
    char path[1024];
    SDL_snprintf(path, sizeof path, "%s/sfx/sounds.toml", dir);
    size_t size = 0;
    char *t = SDL_LoadFile(path, &size);
    if (!t) return;
    int n = -1;
    for (char *line = t; line && *line;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        int v;
        if (SDL_sscanf(line, "n = %d", &v) == 1) n = v;
        else if (SDL_sscanf(line, "loop_start = %d", &v) == 1 && n > 0 && n < S_COUNT && g_s[n].pcm)
            g_s[n].loop_start = v < g_s[n].frames ? v : -1;
        line = next;
    }
    SDL_free(t);
}

#if ACR_GEN2
/* [Gen2] What acr-import wrote (gen2/ac2/sfx/sounds.toml, weapons.toml):
 * each code's pitch (sixteenths at note 60) and level (program x split x
 * sample volume), and each weapon row's shot sound. */
static int g_g2_ok;
static int16_t g_g2_pitch[G2_CODES];
static float g_g2_gain[G2_CODES];
typedef struct g2_fire { uint8_t code, vol, loop, loop_vol; float range; } g2_fire;
static g2_fire g_g2_fire[256];
static char g_g2_dir[1024];
static int g_g2_voice = -1;      /* the voice bank in G2_VOICE.. */

static char *g2_text(const char *dir, const char *name) {
    char path[1100];
    SDL_snprintf(path, sizeof path, "%s/gen2/ac2/sfx/%s", dir, name);
    return SDL_LoadFile(path, NULL);
}

static void g2_load(const char *dir) {
    SDL_strlcpy(g_g2_dir, dir, sizeof g_g2_dir);
    char *t = g2_text(dir, "sounds.toml");
    if (!t) return;
    int code = -1, any = 0;
    for (char *line = t; line && *line;) {
        char *next = SDL_strchr(line, '\n');
        if (next) *next++ = 0;
        int v;
        float g;
        char file[64];
        if (SDL_sscanf(line, "code = %d", &v) == 1) code = v > 0 && v < G2_CODES ? v : -1;
        else if (code > 0 && SDL_sscanf(line, "file = \"%63[^\"]\"", file) == 1) {
            char path[1200];
            SDL_snprintf(path, sizeof path, "%s/gen2/ac2/sfx/%s", dir, file);
            any |= load_wav_path(G2_BASE + code, path);
        } else if (code > 0 && SDL_sscanf(line, "loop_start = %d", &v) == 1 && g_s[G2_BASE + code].pcm)
            g_s[G2_BASE + code].loop_start = v >= 0 && v < g_s[G2_BASE + code].frames ? v : -1;
        else if (code > 0 && SDL_sscanf(line, "pitch = %d", &v) == 1) g_g2_pitch[code] = (int16_t)v;
        else if (code > 0 && SDL_sscanf(line, "gain = %f", &g) == 1) g_g2_gain[code] = g;
        line = next;
    }
    SDL_free(t);
    if ((t = g2_text(dir, "weapons.toml")) != NULL) {
        int row = -1;
        for (char *line = t; line && *line;) {
            char *next = SDL_strchr(line, '\n');
            if (next) *next++ = 0;
            int v;
            float r;
            if (SDL_sscanf(line, "row = %d", &v) == 1) row = v >= 0 && v < 256 ? v : -1;
            else if (row >= 0 && SDL_sscanf(line, "fire = %d", &v) == 1) g_g2_fire[row].code = (uint8_t)(v > 0 && v < G2_CODES ? v : 0);
            else if (row >= 0 && SDL_sscanf(line, "fire_vol = %d", &v) == 1) g_g2_fire[row].vol = (uint8_t)SDL_clamp(v, 0, 127);
            else if (row >= 0 && SDL_sscanf(line, "fire_range = %f", &r) == 1) g_g2_fire[row].range = r;
            else if (row >= 0 && SDL_sscanf(line, "loop = %d", &v) == 1) g_g2_fire[row].loop = (uint8_t)(v > 0 && v < G2_CODES ? v : 0);
            else if (row >= 0 && SDL_sscanf(line, "loop_vol = %d", &v) == 1) g_g2_fire[row].loop_vol = (uint8_t)SDL_clamp(v, 0, 127);
            line = next;
        }
        SDL_free(t);
    }
    g_g2_ok = any;
    if (any) SDL_Log("sfx: Armored Core 2's battle sounds are in");
}

/* The listening AC's computer voice (0-5): its 16 lines, loaded when it
 * changes. */
static void g2_voice_load(int v) {
    if (v == g_g2_voice || v < 0 || v > 5) return;
    g_g2_voice = v;
    if (g_stream) SDL_LockAudioStream(g_stream);
    for (int i = 0; i < VOICES; ++i)
        if (g_v[i].s >= &g_s[G2_VOICE] && g_v[i].s < &g_s[G2_VOICE + G2_LINES]) g_v[i].s = NULL;
    for (int l = 0; l < G2_LINES; ++l) {
        SDL_free(g_s[G2_VOICE + l].pcm);
        g_s[G2_VOICE + l].pcm = NULL;
        char path[1200];
        SDL_snprintf(path, sizeof path, "%s/gen2/ac2/voice/%d/%02d.wav", g_g2_dir, v, l);
        load_wav_path(G2_VOICE + l, path);
    }
    if (g_stream) SDL_UnlockAudioStream(g_stream);
}
#endif

int sfx_open(const char *import_dir) {
    if (g_tried) return g_ok;
    g_tried = 1;
    const char *e = SDL_getenv("ACR_SFX_VOLUME");
    if (e) { g_master = g_menu = SDL_clamp(SDL_atoi(e), 0, 100) / 100.0f; g_env_volume = 1; }
    g_log = SDL_getenv("ACR_SFX_LOG") != NULL;
    if (g_env_volume && g_master <= 0) return 0;   /* ACR_SFX_VOLUME=0: no audio at all */
    int any = 0;
    for (int n = 1; n < S_COUNT; ++n) any |= load_wav(n, import_dir);
    static const char *const k_menu[4] = { "menu-back", "menu-cursor", "menu-ok", "menu-equip" };
    for (int k = 0; k < 4; ++k) any |= load_named(import_dir, k_menu[k], &g_ui[k]);
    if (!any) return 0;
    load_loops(import_dir);
#if ACR_GEN2
    g2_load(import_dir);
#endif
#ifdef SDL_PLATFORM_ANDROID
    /* Android: a roomier buffer (1,024 frames, about 21 ms), so the mixer
     * never runs dry. Running dry is heard as a rasp over every sound, worst
     * in the menus, where the device idles and wakes the mixer late. SDL
     * only honours this on Android from release 3.2.14 (before that it was
     * ignored and the mixer was fed in the device's own tiny bursts). */
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "1024");
#endif
    if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return 0;
    /* The mix is 48,000 Hz, each sample read at its own rate with
     * interpolation; the device stays at its own rate and SDL converts
     * if it differs. (Before 2026-11-28 the mix was 22,050 Hz; asking the
     * device itself for 22,050 gave a crunchy, underrunning path on
     * Android, so the device is still left at its own rate.) */
    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, MIX_RATE };
#ifdef SDL_PLATFORM_ANDROID
    /* Android has no device format of its own to report: left to itself SDL
     * opens it at 16-bit 44,100 Hz, so the 48,000 Hz mix was converted down
     * by SDL and back up by Android. Ask for the mix's own format instead
     * (48,000 Hz is what current devices run at). */
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec);
#else
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
#endif
    if (!dev) return 0;
    {
        SDL_AudioSpec got;
        int got_frames = 0;
        if (SDL_GetAudioDeviceFormat(dev, &got, &got_frames))
            SDL_Log("sfx: sound output %d Hz, %s, %d channels, %d frames a buffer", got.freq,
                    SDL_GetAudioFormatName(got.format), got.channels, got_frames);
    }
    g_stream = SDL_CreateAudioStream(&spec, NULL);
    if (!g_stream) { SDL_CloseAudioDevice(dev); return 0; }
    if (!SDL_SetAudioStreamGetCallback(g_stream, feed, NULL) || !SDL_BindAudioStream(dev, g_stream)) {
        SDL_DestroyAudioStream(g_stream); g_stream = NULL; SDL_CloseAudioDevice(dev); return 0;
    }
    g_dev = dev;
    g_ok = 1;
    return 1;
}

/* Player 2's own output's feed: the same mixer, under g_stream's lock. */
static void SDLCALL feed2(void *user, SDL_AudioStream *stream, int additional, int total) {
    SDL_LockAudioStream(g_stream);
    feed(user, stream, additional, total);
    SDL_UnlockAudioStream(g_stream);
}

int sfx_p2_output(uint32_t device) {
    if (!g_ok) return 0;
    if (device && device == g_dev2) return 1;
    SDL_LockAudioStream(g_stream);
    g_dual = 0;
    SDL_UnlockAudioStream(g_stream);
    if (g_stream2) SDL_DestroyAudioStream(g_stream2);
    if (g_dev2) SDL_CloseAudioDevice(g_dev2);
    g_stream2 = NULL; g_dev2 = 0;
    if (!device) return 1;
    const SDL_AudioSpec spec = { SDL_AUDIO_F32, 2, MIX_RATE };
    const SDL_AudioDeviceID dev = SDL_OpenAudioDevice((SDL_AudioDeviceID)device, NULL);
    SDL_AudioStream *st = dev ? SDL_CreateAudioStream(&spec, NULL) : NULL;
    if (!st || !SDL_SetAudioStreamGetCallback(st, feed2, (void *)1) || !SDL_BindAudioStream(dev, st)) {
        if (st) SDL_DestroyAudioStream(st);
        if (dev) SDL_CloseAudioDevice(dev);
        SDL_Log("sfx: player 2's sound output could not be opened (%s)", SDL_GetError());
        return 0;
    }
    g_stream2 = st; g_dev2 = dev;
    SDL_LockAudioStream(g_stream);
    g_dual = 1;
    SDL_UnlockAudioStream(g_stream);
    SDL_Log("sfx: player 2 on their own sound output");
    return 1;
}

void sfx_close(void) {
    sfx_p2_output(0);
    if (g_stream) SDL_DestroyAudioStream(g_stream);
    g_stream = NULL;
    if (g_dev) SDL_CloseAudioDevice(g_dev);
    g_dev = 0;
    for (int n = 0; n < NS; ++n) { SDL_free(g_s[n].pcm); g_s[n].pcm = NULL; }
    for (int n = 0; n < SFX_UI_COUNT; ++n) { SDL_free(g_ui[n].pcm); g_ui[n].pcm = NULL; }
    g_ok = 0;
}

/* ---- starting and holding sounds (main thread) ---- */

/* Split audio (one shared screen, two players): each player's sounds are
 * heard from their own AC, in mono on their own side (player 1 left,
 * player 2 right). Everything that follows a listener is kept per side. */
static int g_split;        /* split audio on */
static int g_side;         /* the listener sounds are started for just now */

static struct ear {
    uint64_t last_start[NS];   /* ms: the game plays a sound once a frame at most */
    float clock_ms;
} g_E[2];
#define g_last_start (g_E[g_side].last_start)
#define g_clock_ms (g_E[g_side].clock_ms)

/* A voice's left and right levels: placed by pan, or (split audio) mono
 * on the listener's own side. */
static void set_levels(voice *v, float vol, float pan) {
    v->side = g_side;
    if (!g_split || g_dual) {   /* (player 2 on their own output: stereo there) */
        v->l = vol * SDL_min(1.0f, 1.0f - pan);
        v->r = vol * SDL_min(1.0f, 1.0f + pan);
        return;
    }
    v->l = g_side ? 0.0f : vol;
    v->r = g_side ? vol : 0.0f;
}

/* The game's pitch offset (sixteenths of a semitone, record note + offset /
 * 16) as a playback rate. */
static double pitch_rate(int sixteenths) { return sixteenths ? pow(2.0, (double)sixteenths / (16.0 * 12.0)) : 1.0; }

/* A voice for a new sound of weight w (VS 0x80053154): a free one; else one
 * already playing the same sample (it restarts); else the lowest-weight
 * one that is not held, if lower than w; else none (the sound is dropped).
 * Under the stream's lock. */
static int pick_voice(int n, int w) {
    for (int i = 0; i < VOICES; ++i) if (!g_v[i].s) return i;
    for (int i = 0; i < VOICES; ++i) if (n && g_v[i].n == n && !g_v[i].key && g_v[i].side == g_side) return i;
    int pick = -1, low = w;
    for (int i = 0; i < VOICES; ++i)
        if (!g_v[i].key && g_v[i].weight < low) { low = g_v[i].weight; pick = i; }
    return pick;
}

static void play_ex(int n, float vol, float pan, int sixteenths, int weight) {
    if (!g_ok || n <= 0 || n >= NS || !g_s[n].pcm || vol <= 0.01f) return;
    if (g_last_start[n] && g_clock_ms - (float)g_last_start[n] < 30.0f) return;   /* once a frame (0x80045178) */
    g_last_start[n] = (uint64_t)g_clock_ms + 1;
    if (g_log) SDL_Log("sfx #%02d vol %.2f pan %+.2f pitch %+d%s", n, (double)vol, (double)pan, sixteenths, g_split ? (g_side ? " (P2 side)" : " (P1 side)") : "");
    vol *= g_master;
    SDL_LockAudioStream(g_stream);
    const int pick = pick_voice(n, weight);
    if (pick >= 0) {
        voice *v = &g_v[pick];
        v->s = &g_s[n]; v->pos = 0; v->key = 0; v->n = n; v->weight = weight; v->fade = 0;
        v->rate = pitch_rate(sixteenths);
        set_levels(v, vol, pan);
    }
    SDL_UnlockAudioStream(g_stream);
}

static void play(int n, float vol, float pan) { play_ex(n, vol, pan, 0, weight_of(n)); }

/* ---- menu and screen sounds ---- */

void sfx_set_ui(int id, float *pcm, int frames) {
    if (id < 0 || id >= SFX_UI_COUNT) { SDL_free(pcm); return; }
    if (g_stream) SDL_LockAudioStream(g_stream);
    for (int i = 0; i < VOICES; ++i) if (g_v[i].s == &g_ui[id]) g_v[i].s = NULL;
    SDL_free(g_ui[id].pcm);
    g_ui[id].pcm = pcm;
    g_ui[id].frames = pcm ? frames : 0;
    g_ui[id].loop_start = -1;
    g_ui[id].step = (double)RATE / MIX_RATE;   /* the made screen sounds are 22,050 Hz */
    if (g_stream) SDL_UnlockAudioStream(g_stream);
}

const float *sfx_ui_pcm(int id, int *frames, int *rate) {
    if (id < 0 || id >= SFX_UI_COUNT || !g_ui[id].pcm) return NULL;
    *frames = g_ui[id].frames;
    *rate = (int)(g_ui[id].step * MIX_RATE + 0.5);
    return g_ui[id].pcm;
}

const float *sfx_sample(int n, int *frames) {
    if (n <= 0 || n >= S_COUNT || !g_s[n].pcm) return NULL;
    *frames = g_s[n].frames;
    return g_s[n].pcm;
}

void sfx_set_volume(float fight, float menu) {
    if (g_env_volume) return;
    g_master = SDL_clamp(fight, 0.0f, 1.0f);
    g_menu = SDL_clamp(menu, 0.0f, 1.0f);
}

void sfx_ui(int id) {
    if (!g_ok || id < 0 || id >= SFX_UI_COUNT || !g_ui[id].pcm) return;
    if (g_log) SDL_Log("sfx ui %d", id);
    const float vol = g_menu;
    SDL_LockAudioStream(g_stream);
    int pick = -1;
    /* a click restarts: the one still sounding fades out over 2 ms (a hard cut pops) */
    for (int i = 0; i < VOICES; ++i)
        if (g_v[i].s == &g_ui[id] && id <= SFX_UI_EQUIP && !g_v[i].fade) g_v[i].fade = DECLICK;
    for (int i = 0; i < VOICES && pick < 0; ++i) if (!g_v[i].s) pick = i;
    for (int i = 0; i < VOICES && pick < 0; ++i) if (g_v[i].s == &g_ui[id]) pick = i;   /* none free: reuse it */
    if (pick < 0) {
        double far = -1;
        for (int i = 0; i < VOICES; ++i) if (!g_v[i].key && g_v[i].pos > far) { far = g_v[i].pos; pick = i; }
    }
    if (pick >= 0) {
        voice *v = &g_v[pick];
        v->s = &g_ui[id]; v->pos = 0; v->key = 0; v->n = 0; v->weight = 1000; v->rate = 1.0; v->side = -1; v->fade = 0;
        v->l = v->r = vol;
    }
    SDL_UnlockAudioStream(g_stream);
}

void sfx_ui_stop(int id) {
    if (!g_ok || id < 0 || id >= SFX_UI_COUNT) return;
    SDL_LockAudioStream(g_stream);
    for (int i = 0; i < VOICES; ++i) if (g_v[i].s == &g_ui[id]) g_v[i].s = NULL;
    SDL_UnlockAudioStream(g_stream);
}

/* A held sound (boost, turning, the drive): started, moved or stopped by
 * key, as the game's play calls with a handle (VS 0x80053284: a running
 * voice with that handle only gets its new volume and pitch). Held voices
 * are never taken for another sound. */
static void hold_ex(int key, int n, int on, float vol, float pan, int sixteenths) {
    key += g_side * 1000;   /* each listener's own held sounds */
    if (!g_ok || n <= 0 || n >= NS || !g_s[n].pcm) return;
    vol *= g_master;
    SDL_LockAudioStream(g_stream);
    voice *v = NULL;
    for (int i = 0; i < VOICES && !v; ++i) if (g_v[i].s && g_v[i].key == key) v = &g_v[i];
    if (!on) { if (v) { v->s = NULL; v->key = 0; } }
    else {
        if (!v) {
            const int pick = pick_voice(0, weight_of(n));
            if (pick >= 0) {
                v = &g_v[pick];
                v->s = &g_s[n]; v->pos = 0; v->key = key; v->n = n; v->weight = weight_of(n); v->fade = 0;
                if (g_log) SDL_Log("sfx #%02d loop on", n);
            }
        }
        if (v) {
            v->rate = pitch_rate(sixteenths);
            set_levels(v, vol, pan);
        }
    }
    SDL_UnlockAudioStream(g_stream);
}

/* ---- watching the fight ---- */

static const char (*g_types[ACR_GEN1_MAX_FIGHTERS])[24];
static int g_type_count[ACR_GEN1_MAX_FIGHTERS];

void sfx_set_weapons(int fighter, const char (*types)[24], int count) {
    if (fighter < 0 || fighter >= ACR_GEN1_MAX_FIGHTERS) return;
    g_types[fighter] = types;
    g_type_count[fighter] = count;
}

static int has(const char *s, const char *word) { return s && SDL_strstr(s, word) != NULL; }

/* A shot's firing sound and whether it ends in a blast. The game picks the
 * sound by weapon (AC1Recomp mapping/weapon-map.md, "Fire snd" sound ids),
 * which the labels (project doc sound-labels.md) turn into samples:
 *   id 4 -> #21 (rifle), 48 -> #15 (machine gun), 50 -> #20 (pulse),
 *   51 -> #07 (laser), 53 -> #22 (heavy guns, rockets, flame),
 *   0 -> #12 (cannon), 2 -> #18 (missile launch).
 * The type alone doesn't settle every weapon (machine guns, laser and
 * plasma cannons, grenade launchers split), so those go by name first; any
 * other weapon (Phantasma's own) by its type, as the game's majority. */
enum { S_GUN_HEAVY = 22, S_MG = 15 };
static const struct { const char *name; uint8_t sample; } k_fire_by_name[] = {
    { "WG-AR1000", S_RIFLE }, { "WA-Finger", S_RIFLE },               /* machine guns on id 4 */
    { "WC-GN230", S_CANNON }, { "AW-DC/2", S_CANNON },                /* grenade launchers on id 0 */
    { "WX-C/4", S_CANNON }, { "WX-ED2", S_CANNON },                   /* two-slot energy cannons, id 0 */
    { "AW-XC65", S_LASER }, { "WC-XC8000", S_LASER },                 /* id 51 */
    { "WC-01QL", S_GUN_HEAVY }, { "WC-IR24", S_GUN_HEAVY }, { "AW-XC5500", S_GUN_HEAVY },   /* id 53 */
    { "WG-RF/E", S_LASER },
};

static int fire_sound(int owner, int slot, const char *nm, int energy, int missile, int *blast) {
    const char *t = owner >= 0 && owner < ACR_GEN1_MAX_FIGHTERS && g_types[owner] && slot < g_type_count[owner] ? g_types[owner][slot] : NULL;
    *blast = missile || has(t, "ROCKET") || has(t, "BAZOOKA") || has(t, "GRENADE");
    if (missile) return S_MISSILE;
    if (nm && nm[0])
        for (size_t k = 0; k < sizeof k_fire_by_name / sizeof k_fire_by_name[0]; ++k)
            if (!SDL_strcmp(nm, k_fire_by_name[k].name)) return k_fire_by_name[k].sample;
    if (has(t, "DISPEN")) return has(t, "MINE") ? S_GUN_HEAVY : S_RIFLE;   /* bombs, plasma dispenser: id 4 */
    if (has(t, "PULSE")) return S_PULSE;
    if (has(t, "LASER") || has(t, "PLASMA RIFLE")) return S_LASER;
    if (has(t, "ROCKET") || has(t, "BAZOOKA") || has(t, "FLAME") || has(t, "GRENADE") ||
        has(t, "CANNON") || has(t, "PLASMA")) return S_GUN_HEAVY;
    if (has(t, "MACHINE")) return S_MG;
    /* WC-SPGUN is an energy slug gun, on id 4 as WC-ST120 (it played the laser). */
    if (has(t, "SLUG") || has(t, "LINEAR") || has(t, "CHAIN") || has(t, "GATLING")) return S_RIFLE;
    if (energy) return S_LASER;
    return S_RIFLE;   /* rifles, hand guns, chain, gatling, slug and linear guns: id 4 */
}

/* A unit's shot: its own weapon's sound. Until 2026-12-14 a unit's shot
 * took fighter 0's weapon in the same slot, so units sounded like the
 * player's gun (owner: "I switched my weapon to a pulse rifle and their
 * shots sound the same as mine"). AC units (mission `ac_unit`) tag their
 * shots with their weapon's kind (ACR_GEN1_OWPN_*); enemy-AC units have
 * their record's weapon; others: a rifle, the laser for energy. Ours. */
static int unit_fire_sound(const acr_gen1_battle *b, const acr_gen1_shot *s, int *blast) {
    *blast = 0;
    if (s->missile) { *blast = 1; return S_MISSILE; }
    const int ui = s->owner - ACR_GEN1_MAX_FIGHTERS;
    const acr_gen1_unit *u = ui >= 0 && ui < b->units ? &b->unit[ui] : NULL;
    if (u && u->acu) {
        switch (s->weapon) {
        case ACR_GEN1_OWPN_MG: return S_MG;
        case ACR_GEN1_OWPN_ENERGY: return S_LASER;
        case ACR_GEN1_OWPN_CANNON: return S_GUN_HEAVY;
        default: return S_RIFLE;
        }
    }
    const acr_gen1_weapon *w = acr_gen1_battle_shot_weapon(b, s);
    if (w) {
        if (w->name[0])
            for (size_t k = 0; k < sizeof k_fire_by_name / sizeof k_fire_by_name[0]; ++k)
                if (!SDL_strcmp(w->name, k_fire_by_name[k].name)) return k_fire_by_name[k].sample;
        return w->energy ? S_LASER : S_RIFLE;
    }
    return s->wave_energy ? S_LASER : S_RIFLE;
}

/* ---- movement sounds (VS engine, FDAT 209) ----
 *
 * Each animation set has a 20-byte sound record (0x80091340 + set x 20,
 * pointed to by player block +0x44; the same table in all five fight
 * engines): five (frame, sound, volume, 0) entries. Only three records
 * exist, one per leg kind:
 *
 *   legs (humanoid, reverse joint)  (4,  3, 50) (11, 3, 50) (2, 5, 80) (1, 13, 60) (1, 13, 60)
 *   four legs                       (4, 18, 50) (11, 3, 50)    same
 *   caterpillars                    (4, 16, 50) (11, 3, 50)    same    (1, 13, 60) (1, 16, 60)
 *
 * (humanoid sets differ only in the step frames: 3 / 9 or 4 / 14 on some.)
 * Entries 0-1 are the walk cycle's two steps, attached to every walk,
 * strafe and back-step animation (0x8007A9E0 with count 2); entry 2 the
 * hard landing's thud (frame 2 of animation 36, 0x80054ADC); entry 3 the
 * jump take-off (frame 1 of animation 22, 0x8007AD7C); byte 1 of the record
 * is also the drive sound (0x80087108) and byte 0x11 the turning sound
 * (0x8007E1DC / 0x8007E2DC / 0x8007E3E0). */

#define WALK_CYCLE    16      /* frames of the default walk animation (2) */
#define STEP_1_FRAME  4       /* the record's step frames; the event fires a frame after (0x8007DF14 compares frame + 1) */
#define STEP_2_FRAME  11
#define TICK_MS       (1000.0f / 22.0f)

enum { LEG_TWO, LEG_FOUR, LEG_TREADS };
static int leg_kind(const acr_gen1_fighter *f) {
    if (!f->def) return LEG_TWO;
    if (f->def->no_jump) return LEG_TREADS;
    return f->def->drive_walk ? LEG_FOUR : LEG_TWO;
}

typedef struct { uint8_t on, blast, timed, looping, mine, g2 /* [Gen2] its AC2 weapon row, 0: none */; int32_t travelled; uint16_t age; float p[3]; uint32_t serial; } seen_shot;
#if ACR_GEN2
#define SEEN_G2(k) (g_seen[k].g2 != 0)
#define G2_BLAST_AT(p) g2_play_at(G2_BLAST, (p), 80, 500, 0)
#else
#define SEEN_G2(k) 0
#define G2_BLAST_AT(p) ((void)(p))
#endif
typedef struct {
    int32_t ap;
    uint8_t boosting, state, locked, locks, tones, swinging, swing_frame;
    int32_t sx, sz;          /* shown position last update (footsteps by distance) */
    float walk;              /* walk cycle phase, 0..1 */
    float drive;             /* the drive sound's speed (AC +0x116): toward the ground speed */
    float hard_land_ms;      /* > 0: the hard landing's thud is due at this clock */
    uint8_t anim;            /* the sim's animation and frame last update (footsteps) */
    uint8_t drive_lands;     /* four legs / caterpillars: the sim's soft-landing count */
    uint16_t anim_frame;
} was_fighter;
/* What a listener saw last update (per side with split audio). */
static struct listener {
    seen_shot seen[ACR_GEN1_MAX_SHOTS];
    was_fighter was[ACR_GEN1_MAX_FIGHTERS];
    int was_ok;
    uint64_t last_ns;
    float ear[3], ear_yaw;
    int primed;              /* shot serials learnt since the last reset */
} g_L[2];
#define g_seen (g_L[g_side].seen)
#define g_was (g_L[g_side].was)
#define g_was_ok (g_L[g_side].was_ok)
#define g_last_ns (g_L[g_side].last_ns)
#define g_ear (g_L[g_side].ear)
#define g_ear_yaw (g_L[g_side].ear_yaw)

#if ACR_GEN2
static void g2_reset(void);
#endif
void sfx_reset(void) {
#if ACR_GEN2
    g2_reset();
#endif
    SDL_memset(g_L, 0, sizeof g_L);
    SDL_memset(g_E, 0, sizeof g_E);
    if (g_ok) {
        SDL_LockAudioStream(g_stream);
        SDL_memset(g_v, 0, sizeof g_v);
        SDL_UnlockAudioStream(g_stream);
    }
}

/* Volume (0..1) and pan of a sound at p (drawn world) for the listening AC,
 * by the game's 3D rule (VS 0x80052D9C / 0x80052C88): silent at `cut` or
 * further, else volume x (fade - d) / fade, nothing under 30 of 127. The
 * game measures from the camera, which rides about 650 behind the AC. */
#define CUT_NEAR 8000.0f
#define FADE_NEAR 10000.0f
#define CUT_FAR 12000.0f      /* explosions (ids 6, 7) carry half as far again */
#define FADE_FAR 14000.0f
static void place3d_ex(const float p[3], float gvol, float cut, float fade, int floor30, float *vol, float *pan) {
    const float dx = p[0] - g_ear[0], dy = p[1] - g_ear[1], dz = p[2] - g_ear[2];
    const float flat = sqrtf(dx * dx + dy * dy + dz * dz);
    const float d = sqrtf(flat * flat + 650.0f * 650.0f);
    float v = d >= cut ? 0.0f : gvol * (fade - d) / fade;
    if (floor30 && v < 30.0f) v = 0.0f;
    if (v < 0.0f) v = 0.0f;
    if (v > 127.0f) v = 127.0f;
    *vol = v / 127.0f;
    /* the engine's right is (cos, 0, -sin) of the facing */
    *pan = flat > 1.0f ? 0.6f * (dx * cosf(g_ear_yaw) - dz * sinf(g_ear_yaw)) / flat : 0.0f;
}
static void place3d(const float p[3], float gvol, float cut, float fade, float *vol, float *pan) {
    place3d_ex(p, gvol, cut, fade, 1, vol, pan);
}

/* At p, game volume 0-127, pitch offset in 1/16 semitones. */
static void play_at_ex(int n, const float p[3], float gvol, int sixteenths, int weight, int far) {
    float v, pan;
    place3d(p, gvol, far ? CUT_FAR : CUT_NEAR, far ? FADE_FAR : FADE_NEAR, &v, &pan);
    play_ex(n, v, pan, sixteenths, weight);
}
static void play_at(int n, const float p[3], float gvol) { play_at_ex(n, p, gvol, 0, weight_of(n), 0); }

static void hold_at(int key, int n, int on, const float p[3], float gvol, int sixteenths) {
    float v = 0, pan = 0;
    if (on) place3d(p, gvol, CUT_NEAR, FADE_NEAR, &v, &pan);
    hold_ex(key, n, on && v > 0.0f, v, pan, sixteenths);
}

static void ac_pos(const acr_gen1_battle *b, int k, float p[3]) {
    const acr_gen1_ac *ac = &b->f[k].ac;
    p[0] = (float)ac->sx / 64.0f; p[1] = -(float)ac->sy / 64.0f + 106.0f; p[2] = (float)ac->sz / 64.0f;
}

/* Held-sound keys, one set per fighter, then one per shot slot. */
enum { KEY_BOOST = 1, KEY_TURN = 1 + ACR_GEN1_MAX_FIGHTERS, KEY_DRIVE = 1 + 2 * ACR_GEN1_MAX_FIGHTERS,
       KEY_MISSILE = 1 + 3 * ACR_GEN1_MAX_FIGHTERS };

/* Missile sounds (MoA missile update 0x8008907C; ACG1PLUS
 * mapping-explosions-missiles.md 3). The motor lighting plays sound 2 (#18)
 * at 110 (0x80052E70), not the launch; the vertical missile (flight kind 4)
 * plays it at launch as well. The four a kind-3 missile splits into are
 * silent there (+0xC2 = 0). While the motor burns, sound 12 (#19, a loop)
 * is kept playing on each missile (0x80052B18(12, voice by pool slot,
 * missile, its velocity, 60, 4000, 4300, 0, 500)): volume 60 fading out by
 * 4,300 (heard to 4,000), no floor at 30, its pitch shifted by the velocity
 * toward the ear x 500 / 4,096 sixteenths of a semitone. */
enum { S_MISSILE_LOOP = 19 };
static int missile_split_child(const acr_gen1_battle *b, const acr_gen1_shot *s) {
    if (s->owner >= ACR_GEN1_MAX_FIGHTERS) return 0;
    const acr_gen1_fighter *o = &b->f[s->owner];
    return s->weapon < o->weapons && s->flight.kind != o->weapon[s->weapon].flight.kind;
}
static int missile_burning(const acr_gen1_shot *s) {
    if (!s->missile || s->age >= s->flight.fuel) return 0;
    return s->age >= s->ignition || s->flight.kind == 4;
}
static void missile_loop(int k, const acr_gen1_shot *s, int on) {
    const float p[3] = { (float)s->x / 64.0f, -(float)s->y / 64.0f, (float)s->z / 64.0f };
    float v = 0, pan = 0;
    int pitch = 0;
    if (on) {
        place3d_ex(p, 60.0f, 4000.0f, 4300.0f, 0, &v, &pan);
        const float d[3] = { g_ear[0] - p[0], g_ear[1] - p[1], g_ear[2] - p[2] };
        const float l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (l > 1.0f) {
            const float toward = ((float)s->vx * d[0] - (float)s->vy * d[1] + (float)s->vz * d[2]) / 64.0f / l;
            pitch = (int)(toward * 500.0f / 4096.0f);
        }
    }
    hold_ex(KEY_MISSILE + k, S_MISSILE_LOOP, on && v > 0.0f, v, pan, pitch);
}

#if ACR_GEN2
/* ---- [Gen2] Armored Core 2's fight sounds (docs/research/gen2-sound.md) ----
 *
 * For a Gen 2 AC (fighter gen2) and for any shot of an AC2 weapon (its
 * weapon row). Where each comes from in SLUS_200.14:
 *   a shot: its projectile record's +0x70 sound (code, volume, range),
 *     played as it spawns (0x1a1d90); a missile's flight loop +0x50;
 *   booster: code 2 at "jet vol" 73 on lighting (0x13a398), code 3 the
 *     held loop (unit slot 1, 0x141744);
 *   overboost (0x141d68 / 0x141df8): code 11 "oboo_open" 93 on the press,
 *     code 12 "oboo_charge" 116 at 30 frames, code 2 "oboo_jet" 120 on
 *     ignition, code 13 "oboo_fly" 80 held while it flies;
 *   blade: code 10 "blade_vol" 84 (0x13c708 / 0x13cc90);
 *   landing: code 5 "land_vol" 99 (0x13d9a8), hard landing code 4
 *     "dmgland_vol" 96 (0x13da80); footsteps: code 1 "walk_vol" 110 (0x1447e8);
 *   shield: code 19 held while raised (unit slot 3, 0x13dcb0);
 *   lock beeps, the player's own (0x157fb8 / 0x158638): guns code 28 every
 *     10 frames while locking, 29 locked; missiles 30 while locking, 31 a
 *     new lock, 32 the last one;
 *   destroyed: code 7 at 127, note 65, range 1,800 (0x1a29c0).
 * Not traced: what a hit sounds like (a stand-in: code 16, the small
 * explosion records' sound, at 60) and the HUD warnings' beeps (codes 22 /
 * 23 every 30 frames, which flags they follow is open). Volumes are the
 * game's 0-127 x the program's level (sounds.toml gain) x G2_LEVEL;
 * ranges are AC2 metres (20.875 Gen 1 world units each). */
#define G2_LEVEL 4.0f            /* the bank's levels are quiet beside Gen 1's (64 x 64 = 0 dB on the SPU) */
#define G2_WORLD_PER_M 20.875f
enum {
    G2_FOOTSTEP = 1, G2_JET = 2, G2_BOOST = 3, G2_HARD_LAND = 4, G2_LAND = 5, G2_DESTROYED = 7, G2_MISSILE_FLY = 9,
    G2_BLADE = 10, G2_OB_OPEN = 11, G2_OB_CHARGE = 12, G2_OB_FLY = 13, G2_BLAST = 16, G2_SHIELD = 19,
    G2_GUN_TICK = 28, G2_GUN_LOCKED = 29, G2_MSL_TICK = 30, G2_MSL_LOCK = 31, G2_MSL_FULL = 32
};
enum { G2_ST_WALK_START = 1, G2_ST_WALK = 3, G2_ST_DASH = 5, G2_ST_AIR = 8, G2_ST_LAND = 9, G2_ST_HARD_LAND = 10,
       G2_ST_BLADE = 11, G2_ST_AIR_BLADE = 13, G2_ST_OVERBOOST = 16 };
/* voice lines (gen2/ac2/voice/N/LL.wav) */
enum { V_ENGAGE = 0, V_ACHIEVED = 1, V_DEFEATED = 2, V_TEMPERATURE = 9, V_TEST_ENGAGE = 13, V_TEST_WON = 14, V_TEST_LOST = 15 };

static int g2_has(int code) { return g_g2_ok && code > 0 && code < G2_CODES && g_s[G2_BASE + code].pcm; }

/* A code at p: the game's volume (0-127) and range (m); note: semitones
 * above the game's 60. */
static void g2_play_at(int code, const float p[3], float gvol, float range_m, int note) {
    if (!g2_has(code)) return;
    float v, pan;
    const float cut = (range_m > 0.0f ? range_m : 200.0f) * G2_WORLD_PER_M;
    place3d_ex(p, SDL_min(127.0f, gvol * g_g2_gain[code] * G2_LEVEL), cut, cut * 1.25f, 0, &v, &pan);
    play_ex(G2_BASE + code, v, pan, g_g2_pitch[code] + note * 16, 1000);
}
/* The listening AC's own (lock beeps): not placed. */
static void g2_play(int code, float gvol) {
    if (!g2_has(code)) return;
    play_ex(G2_BASE + code, SDL_min(1.0f, gvol / 127.0f * g_g2_gain[code] * G2_LEVEL), 0.0f, g_g2_pitch[code], 1000);
}
static void g2_hold_at(int key, int code, int on, const float p[3], float gvol, float range_m, int pitch) {
    if (!g2_has(code)) return;
    float v = 0, pan = 0;
    const float cut = range_m * G2_WORLD_PER_M;
    if (on) place3d_ex(p, SDL_min(127.0f, gvol * g_g2_gain[code] * G2_LEVEL), cut, cut * 1.25f, 0, &v, &pan);
    hold_ex(key, G2_BASE + code, on && v > 0.0f, v, pan, g_g2_pitch[code] + pitch);
}
static void g2_line(int line) {
    if (g_g2_voice < 0 || line < 0 || line >= G2_LINES || !g_s[G2_VOICE + line].pcm) return;
    play_ex(G2_VOICE + line, 0.9f, 0.0f, 0, 5000);
}

/* A shot's AC2 sounds (its weapon row), or NULL for a Gen 1 weapon. */
static const g2_fire *g2_fire_of(const acr_gen1_battle *b, const acr_gen1_shot *s) {
    if (!g_g2_ok || s->owner >= ACR_GEN1_MAX_FIGHTERS) return NULL;
    const acr_gen1_fighter *o = &b->f[s->owner];
    if (s->weapon >= o->weapons || !o->weapon[s->weapon].gen2_row) return NULL;
    const g2_fire *g = &g_g2_fire[o->weapon[s->weapon].gen2_row];
    return g->code ? g : NULL;
}

/* Keys for the held sounds of Gen 2 ACs (after the Gen 1 ones). */
enum { KEY_G2_BOOST = KEY_MISSILE + ACR_GEN1_MAX_SHOTS, KEY_G2_OB = KEY_G2_BOOST + ACR_GEN1_MAX_FIGHTERS,
       KEY_G2_SHIELD = KEY_G2_OB + ACR_GEN1_MAX_FIGHTERS, KEY_G2_END = KEY_G2_SHIELD + ACR_GEN1_MAX_FIGHTERS };
SDL_COMPILE_TIME_ASSERT(g2_keys, KEY_G2_END < 1000);   /* hold_ex adds 1,000 for player 2's side */

typedef struct g2_was {
    uint8_t ok, state, boosting, shield, locked, locks, tones, overheat;
    int16_t ob_charge;
    int32_t ap;
    float step_ms;           /* footsteps: time walked since the last step */
} g2_was;
static struct g2_ear {
    g2_was was[ACR_GEN1_MAX_FIGHTERS];
    int live;                /* the round was on last update (the voice's start / end lines) */
} g_G2[2];

static void g2_reset(void) { SDL_memset(g_G2, 0, sizeof g_G2); }

/* AC2 walks at about two steps a walk cycle; its clips run 48-64 frames
 * by leg set, so a step every 0.4 s (24 frames) is close. Approximate. */
#define G2_STEP_MS 400.0f

static void g2_fighter(const acr_gen1_battle *b, const sfx_listen *l, int k, int me, const float p[3], float dt_ms) {
    const acr_gen1_fighter *f = &b->f[k];
    const acr_gen1_ac *ac = &f->ac;
    g2_was *w = &g_G2[g_side].was[k];
    const int alive = !l->round_over && f->ap > 0;
    const int linked = l->gen2[k].on;
    const int st = linked ? l->gen2[k].state : -1;
    const int ob_charge = linked ? l->gen2[k].ob_charge : 0;
    const int overboost = st == G2_ST_OVERBOOST;
    /* the booster: AC2's ground boost, or held in the air (the Gen 1 fight's
     * boost button, which the link turns into AC2's) */
    const int boosting = alive && !overboost &&
        (linked ? st == G2_ST_DASH || (st == G2_ST_AIR && ac->boost_was_down && !ac->drained)
                : ac->boost_was_down && !ac->drained && ac->energy > 0);
    if (w->ok) {
        if (f->ap < w->ap && f->ap > 0) g2_play_at(G2_BLAST, p, 60, 500, 0);   /* a hit: a stand-in */
        if (f->ap <= 0 && w->ap > 0) g2_play_at(G2_DESTROYED, p, 127, 1800, 5);
        if (alive && boosting && !w->boosting) g2_play_at(G2_JET, p, 73, 230, 0);
        if (alive && linked) {
            if (ob_charge > 0 && w->ob_charge == 0) g2_play_at(G2_OB_OPEN, p, 93, 220, 0);
            if (ob_charge >= 30 && w->ob_charge < 30) g2_play_at(G2_OB_CHARGE, p, 116, 280, 0);
            if (overboost && w->state != G2_ST_OVERBOOST) g2_play_at(G2_JET, p, 120, 320, 0);
            if ((st == G2_ST_BLADE || st == G2_ST_AIR_BLADE) && st != w->state) g2_play_at(G2_BLADE, p, 84, 250, 0);
            if (st == G2_ST_LAND && w->state != G2_ST_LAND) g2_play_at(G2_LAND, p, 99, 200, 0);
            if (st == G2_ST_HARD_LAND && w->state != G2_ST_HARD_LAND) g2_play_at(G2_HARD_LAND, p, 96, 210, 0);
        }
        if (k == me && alive) {
            /* lock beeps: the AC2 FCS's own */
            const acr_gen1_weapon *cw = f->current < f->weapons ? &f->weapon[f->current] : NULL;
            const int missile = cw && cw->kind == ACR_GEN1_MISSILE;
            if (f->tones != w->tones && !(missile && f->locks > w->locks)) g2_play(missile ? G2_MSL_TICK : G2_GUN_TICK, 127);
            if (missile) {
                unsigned cap = cw->max_locks ? cw->max_locks : 1;
                if (cw->ammo && cap > f->ammo[f->current]) cap = f->ammo[f->current];
                if (cap > ACR_GEN1_MAX_LOCKS) cap = ACR_GEN1_MAX_LOCKS;
                if (f->locks > w->locks) g2_play(f->locks >= cap ? G2_MSL_FULL : G2_MSL_LOCK, 127);
            } else if (f->locked && !w->locked) g2_play(G2_GUN_LOCKED, 127);
            /* the computer: "AC temperature is rising" as it overheats */
            if (f->gen2_overheat && !w->overheat) g2_line(V_TEMPERATURE);
        }
    }
    /* footsteps while walking */
    if (alive && linked && (st == G2_ST_WALK || st == G2_ST_WALK_START)) {
        w->step_ms += dt_ms;
        if (w->step_ms >= G2_STEP_MS || w->state != st) {
            if (w->step_ms >= G2_STEP_MS || (w->state != G2_ST_WALK && w->state != G2_ST_WALK_START)) {
                g2_play_at(G2_FOOTSTEP, p, 110, 200, 0);
                w->step_ms = 0.0f;
            }
        }
    } else w->step_ms = G2_STEP_MS * 0.5f;   /* the first step comes half a step in */
    g2_hold_at(KEY_G2_BOOST + k, G2_BOOST, boosting, p, 73, 230, 0);
    g2_hold_at(KEY_G2_OB + k, G2_OB_FLY, alive && overboost, p, 80, 230, 0);
    g2_hold_at(KEY_G2_SHIELD + k, G2_SHIELD, alive && linked && l->gen2[k].shield_up, p, 60, 200, 0);
    w->ok = 1;
    w->ap = f->ap;
    w->state = (uint8_t)(st < 0 ? 255 : st);
    w->ob_charge = (int16_t)ob_charge;
    w->boosting = (uint8_t)boosting;
    w->shield = linked && l->gen2[k].shield_up;
    w->locked = f->locked;
    w->locks = f->locks;
    w->tones = f->tones;
    w->overheat = f->gen2_overheat;
}

/* The computer's start and end lines for the listening AC. */
/* [Gen2] AC2's own warning beeps for the listening AC2 AC, as the game's HUD
 * warning loops play them (docs/research/gen2-sound.md "Warning beeps"):
 * code 22 every 30 AC2 frames while the energy bar is out and charging (unit
 * +0x10 bit 2), code 23 every 30 frames while AP is under a tenth of full
 * (+0x10 bit 3, set by the damage code 0x140254), and code 27 every 60
 * frames while a caution is up (+0x12 bit 0; ACR has the heat one: the
 * temperature over 0.8 of its limit, 0x13A054). All at 80 (0x50), on the
 * battle clock's beat (gp-0x4E30 % 30), so they keep one rhythm. Returns 0
 * when the AC or the bank isn't AC2's, and Gen 1's beeps play instead. */
static struct { float ms; } g_g2_warn[2];
static int g2_warn_beeps(const acr_gen1_fighter *f) {
    if (!f->gen2 || !g2_has(22) || !g2_has(23)) return 0;
    const float beat = 500.0f;                            /* 30 AC2 frames */
    const float was = g_g2_warn[g_side].ms, now = g_clock_ms;
    g_g2_warn[g_side].ms = now;
    if (now < was || now - was > 1000.0f) return 1;       /* a new fight or a pause: no burst */
    const int half = (int)(now / beat) != (int)(was / beat);
    const int whole = (int)(now / (2.0f * beat)) != (int)(was / (2.0f * beat));
    const int charging = f->gen2_energy_on ? f->gen2_charging : 0;
    const int ap_low = f->ap_max > 0 && (int64_t)f->ap * 10 < f->ap_max;
    const int heat = f->gen2_temp_limit > 0 && !f->gen2_overheat
                     && (int64_t)f->gen2_temp * 10 > (int64_t)f->gen2_temp_limit * 8;
    if (half && charging) g2_play(22, 80);
    if (half && ap_low) g2_play(23, 80);
    if (whole && heat && g2_has(27)) g2_play(27, 80);
    return 1;
}
static void g2_voice_round(const acr_gen1_battle *b, const sfx_listen *l, int me) {
    if (!g_g2_ok || l->gen2_voice < 0 || me >= acr_gen1_battle_fighters(b) || !b->f[me].gen2) return;
    g2_voice_load(l->gen2_voice);
    const int live = !l->round_over;
    struct g2_ear *e = &g_G2[g_side];
    if (live && !e->live) g2_line(l->gen2_test_mode ? V_TEST_ENGAGE : V_ENGAGE);
    if (!live && e->live) {
        int foes_down = 1;
        for (int k = 0; k < acr_gen1_battle_fighters(b); ++k)
            if (k != me && b->f[k].ap > 0) foes_down = 0;
        if (b->f[me].ap <= 0) g2_line(l->gen2_test_mode ? V_TEST_LOST : V_DEFEATED);
        else if (foes_down) g2_line(l->gen2_test_mode ? V_TEST_WON : V_ACHIEVED);
    }
    e->live = live;
}
#endif

static void update_one(const acr_gen1_battle *b, const sfx_listen *l, uint64_t now_ns);

void sfx_update(const acr_gen1_battle *b, const sfx_listen *l, uint64_t now_ns) {
    const int split = l->split && b->count >= 2;
    if (split != g_split && g_ok) {   /* switching: the held sounds start over on their new sides */
        SDL_LockAudioStream(g_stream);
        for (int i = 0; i < VOICES; ++i) if (g_v[i].key) { g_v[i].s = NULL; g_v[i].key = 0; }
        SDL_UnlockAudioStream(g_stream);
    }
    g_split = split;
    g_side = 0;
    update_one(b, l, now_ns);
    if (split) {
        sfx_listen l2 = *l;
        l2.view = l->view2;
        l2.beeps = l->beeps2;
        g_side = 1;
        update_one(b, &l2, now_ns);
        g_side = 0;
    }
}

static void update_one(const acr_gen1_battle *b, const sfx_listen *l, uint64_t now_ns) {
    g_fight_ns = SDL_GetTicksNS();
    float dt = g_last_ns ? (float)(now_ns - g_last_ns) / 1e6f : 0.0f;
    if (dt > 100.0f) dt = 100.0f;
    g_last_ns = now_ns;
    g_clock_ms += dt;
    if (!g_ok) return;
    const float ticks = dt / TICK_MS;
    const int me = l->view >= 0 && l->view < ACR_GEN1_MAX_FIGHTERS ? l->view : 0;
    ac_pos(b, me, g_ear);
    g_ear_yaw = (float)b->f[me].ac.syaw * (6.2831853f / 4096.0f);

    /* Shots: a new one fires, a rocket or missile ending is a blast. Each
     * shot carries a serial, so one that fired and ended between two
     * updates (point blank: the round is in the target within a frame)
     * still sounds, fire and blast both, where it stopped. The first update
     * after a reset only learns the slots, so old shots don't replay. */
    const int primed = g_L[g_side].primed;
    g_L[g_side].primed = 1;
    for (int k = 0; k < ACR_GEN1_MAX_SHOTS; ++k) {
        const acr_gen1_shot *s = &b->shot[k];
        const int fresh = s->serial != g_seen[k].serial;
        const int restarted = g_seen[k].on && s->active &&
            (fresh || s->travelled < g_seen[k].travelled || (s->missile && s->age < g_seen[k].age));
        if (g_seen[k].on && (!s->active || restarted || fresh)) {
            if (g_seen[k].blast && SEEN_G2(k)) G2_BLAST_AT(g_seen[k].p);   /* [Gen2] the small explosion records' sound */
            else if (g_seen[k].blast) play_at_ex(S_BIG_EXPLOSION, g_seen[k].p, g_seen[k].timed ? 127 : 70, 0, weight_of(S_BIG_EXPLOSION), 1);
            if (g_seen[k].mine) play_at_ex(S_EXPLOSION, g_seen[k].p, 127, 0, weight_of(S_EXPLOSION), 1);   /* a mine's burst: sound 6 at 127 (0x8008D32C) */
            g_seen[k].on = 0;
        }
        /* a missile's flight loop: on while its motor burns, off when it ends */
        if (g_seen[k].looping && (!s->active || !missile_burning(s) || restarted || fresh)) {
            missile_loop(k, s, 0);
            g_seen[k].looping = 0;
        }
        if (!primed) { g_seen[k].serial = s->serial; if (!s->active) continue; }
        if (!s->active && !(fresh && s->serial)) continue;
        const float p[3] = { (float)s->x / 64.0f, -(float)s->y / 64.0f, (float)s->z / 64.0f };
        if (!g_seen[k].on) {
            const int owner = s->owner < ACR_GEN1_MAX_FIGHTERS ? s->owner : 0;
            const acr_gen1_fighter *o = &b->f[owner];
            int blast = 0;
            const int n = s->owner < ACR_GEN1_MAX_FIGHTERS
                ? fire_sound(owner, s->weapon, s->weapon < ACR_GEN1_MAX_WEAPONS ? o->weapon[s->weapon].name : NULL,
                             s->weapon < o->weapons && o->weapon[s->weapon].energy, s->missile, &blast)
                : unit_fire_sound(b, s, &blast);
            /* Timed shells (WC-GN230, WC-IR24): fired at 120 (cannon fire 0x80082090), and
             * always a burst, big explosion (7) at 127 (shell update 0x80089BF4). */
            const int timed = !s->missile && s->owner < ACR_GEN1_MAX_FIGHTERS && s->weapon < o->weapons && o->weapon[s->weapon].timed;
            if (timed) blast = 1;
            const float fire_vol = timed ? 120.0f : 110.0f;
            g_seen[k].serial = s->serial;
#if ACR_GEN2
            const g2_fire *g2f = g2_fire_of(b, s);   /* [Gen2] an AC2 weapon: its own shot sound */
            if (g2f) blast = s->missile || blast;
#endif
            if (!s->active) {                       /* came and went unseen */
                float m[3] = { p[0], p[1], p[2] };
                if (s->owner < ACR_GEN1_MAX_FIGHTERS) ac_pos(b, owner, m);
#if ACR_GEN2
                if (g2f) {
                    g2_play_at(g2f->code, m, g2f->vol, g2f->range, 0);
                    if (blast) g2_play_at(G2_BLAST, p, 80, 500, 0);
                    continue;
                }
#endif
                play_at(n, m, fire_vol);
                if (blast) play_at_ex(S_BIG_EXPLOSION, p, timed ? 127 : 70, 0, weight_of(S_BIG_EXPLOSION), 1);
                continue;
            }
            g_seen[k].on = 1;
            g_seen[k].blast = (uint8_t)blast;
            g_seen[k].timed = (uint8_t)timed;
            g_seen[k].mine = s->mine;
#if ACR_GEN2
            g_seen[k].g2 = g2f ? (uint8_t)(g2f - g_g2_fire) : 0;
            if (g2f) {   /* AC2 plays a shot's sound as it spawns, missiles too (0x1a1d90) */
                g2_play_at(g2f->code, p, g2f->vol, g2f->range, 0);
                goto seen;
            }
#endif
            /* fighters' missiles sound when the motor lights (below), the
             * vertical missile at launch too; units' missiles at launch */
            if (!s->missile || s->owner >= ACR_GEN1_MAX_FIGHTERS || s->flight.kind == 4) play_at(n, p, fire_vol);
            if (s->missile && s->owner < ACR_GEN1_MAX_FIGHTERS && !missile_split_child(b, s) &&
                s->age >= s->ignition)
                play_at(S_MISSILE, p, 110);        /* lit already when first seen */
        } else if (s->missile && s->owner < ACR_GEN1_MAX_FIGHTERS && !missile_split_child(b, s) && !SEEN_G2(k) &&
                   g_seen[k].age < s->ignition && s->age >= s->ignition) {
            play_at(S_MISSILE, p, 110);            /* the motor lights */
        }
#if ACR_GEN2
        if (g_seen[k].g2) {   /* an AC2 weapon: no Gen 1 motor lighting; its own flight loop */
            const g2_fire *g2f = &g_g2_fire[g_seen[k].g2];
            if (s->missile && missile_burning(s) && g2f->loop) {
                g2_hold_at(KEY_MISSILE + k, g2f->loop, 1, p, g2f->loop_vol, 230, 0);
                g_seen[k].looping = 1;
            }
            goto seen;
        }
#endif
        if (s->missile && missile_burning(s)) {
            missile_loop(k, s, 1);
            g_seen[k].looping = 1;
        }
#if ACR_GEN2
    seen:
#endif
        g_seen[k].travelled = s->travelled;
        g_seen[k].age = s->age;
        SDL_memcpy(g_seen[k].p, p, sizeof p);
    }

    for (int k = 0; k < acr_gen1_battle_fighters(b); ++k) {
        const acr_gen1_fighter *f = &b->f[k];
        const acr_gen1_ac *ac = &f->ac;
        float p[3];
        ac_pos(b, k, p);
#if ACR_GEN2
        if (f->gen2 && g_g2_ok) {   /* an AC2 AC: AC2's own sounds */
            g2_fighter(b, l, k, me, p, dt);
            continue;
        }
#endif
        const int alive = !l->round_over && f->ap > 0;
        const int legs = leg_kind(f);
        const int swinging = f->swing != 0;
        /* The swing's Gen 1 frame (+1; 0 = not swinging): the sound plays on
         * frame 8 of a ground swing, 5 of an air slash (VS 0x8007EC24 /
         * 0x8007F5C8), not on the press. */
        const int swing_frame = swinging ? SDL_min((f->swing - 1) * 22 / 1000 + 1, 250) : 0;
        const int sound_frame = 1 + (f->air_swing ? ACR_GEN1_AIR_SLASH_SOUND_TICK : ACR_GEN1_BLADE_SOUND_TICK);
        /* The booster sounds while it is held, and while a two-legged ground
         * boost carries on after it is let go. */
        const int boost_held = alive && ((ac->boost_was_down && !ac->drained && ac->energy > 0) ||
                                         (ac->gb >= ACR_GEN1_GB_FWD && ac->gb <= ACR_GEN1_GB_BACK_R));
        /* The swing's lunge on frames 3-11 runs the boost routine too
         * (0x8007EBD0 calls 0x8007E698), so it sounds like a boost. */
        const int lunge = alive && swinging && swing_frame >= 4 && swing_frame <= 12;
        const int boosting = boost_held || lunge;
        const int on_ground = ac->state == ACR_GEN1_GROUND;
        const acr_gen1_weapon *w = f->current < f->weapons ? &f->weapon[f->current] : NULL;
        const float ddx = (float)(ac->sx - g_was[k].sx), ddz = (float)(ac->sz - g_was[k].sz);
        const float moved = g_was_ok ? sqrtf(ddx * ddx + ddz * ddz) : 0.0f;
        if (g_was_ok) {
            if (f->ap < g_was[k].ap && f->ap > 0) play_at_ex(S_EXPLOSION, p, 90, 0, weight_of(S_EXPLOSION), 1);  /* a hit (0x800930A0) */
            if (f->ap <= 0 && g_was[k].ap > 0) play_at_ex(S_BIG_EXPLOSION, p, 127, 0, weight_of(S_BIG_EXPLOSION), 1);
            /* Boost (0x8007E698): the first tick plays sound 1 (#09) a
             * fourth lower (-80 / 16 semitones), at 80; from then on the
             * loop below. Nothing plays when it stops: the loop just ends. */
            if (boosting && !g_was[k].boosting) play_at_ex(S_BOOST_START, p, 80, -80, weight_of(S_BOOST_START), 0);
            if (swing_frame >= sound_frame && g_was[k].swing_frame < sound_frame) play_at(S_BLADE, p, 110);
            /* Jump take-off: sound 13 (#37) at 60 on frame 1 of animation 22. */
            if (alive && ac->state == ACR_GEN1_CROUCH && g_was[k].state != ACR_GEN1_CROUCH) play_at(S_LEG_HUM, p, 60);
            /* Landing: soft (state 0x60, 0x80084834) plays sound 14 (#13)
             * at 60 on touching down; hard (0x61, 0x80084C20) plays sound 5
             * (#12, a deep thud) at 80 on frame 2 of the kneel. */
            /* Four legs / caterpillars land soft without the landing state
             * (no recovery): the same sound 14 at 60. */
            if (ac->drive_lands != g_was[k].drive_lands) play_at(S_LANDING, p, 60);
            if (ac->state == ACR_GEN1_LANDING && g_was[k].state != ACR_GEN1_LANDING) {
                if (ac->landing_soft) play_at(S_LANDING, p, 60);
                else g_was[k].hard_land_ms = g_clock_ms + 2.0f * TICK_MS;
            }
            if (k == me && !l->round_over) {
                /* lock beeps: the listening AC's own */
                /* (docs/feel/lockon.md "Sounds"): the build-up beep is #11
                 * (sounds 46 / 47); missiles: a new lock #32 (43), the last
                 * free one #33 (44, the cap is the FCS / weapon limit, the
                 * ammo and 6); guns: locked plays sound 42, sample #10. */
                if (f->tones != g_was[k].tones && !(w && w->kind == ACR_GEN1_MISSILE && f->locks > g_was[k].locks))
                    play(S_LOCK, 0.4f, 0);
                if (w && w->kind == ACR_GEN1_MISSILE) {
                    unsigned cap = w->max_locks ? w->max_locks : 1;
                    if (w->ammo && cap > f->ammo[f->current]) cap = f->ammo[f->current];
                    if (cap > ACR_GEN1_MAX_LOCKS) cap = ACR_GEN1_MAX_LOCKS;
                    if (f->locks > g_was[k].locks)
                        play(f->locks >= cap ? S_LOCK_FULL : S_LOCK_NEW, 0.6f, 0);
                } else if (f->locked && !g_was[k].locked) play(S_GUN_LOCKED, 0.5f, 0);
            }
        }
        if (g_was[k].hard_land_ms > 0 && g_clock_ms >= g_was[k].hard_land_ms) {
            g_was[k].hard_land_ms = 0;
            if (alive) play_at_ex(S_HARD_LANDING, p, 80, 0, 900, 0);
        }

        /* Footsteps: the walk cycle's two steps (record entries 0-1, volume
         * 50), on the walk animation's own frames now that feel/animations
         * is in: the game fires an entry when the frame counter (+0x76)
         * reaches its frame + 1, so frames 5 and 12 of the walk loops (2, 4,
         * 6, 9, 12, 15, 17, 19); the start animations have none. Legs: #01
         * twice; four legs #02 then #01; caterpillars #04 (their tread
         * sound) then #01. Four legs and caterpillars walk in a single pose
         * (docs/feel/animations.md), and a set may have no walk track: those
         * step by distance walked, one 16-frame cycle per 16 ticks at the
         * walking pace. */
        const int walking = alive && on_ground && !boosting;
        const int loop_anim = ac->anim == 2 || ac->anim == 4 || ac->anim == 6 || ac->anim == 9 || ac->anim == 12 ||
                              ac->anim == 15 || ac->anim == 17 || ac->anim == 19;
        const int step1 = legs == LEG_FOUR ? S_QUAD_STEP : legs == LEG_TREADS ? S_TREADS : S_FOOTSTEP;
        const int e1 = STEP_1_FRAME + 1, e2 = STEP_2_FRAME + 1;
        if (walking && loop_anim && f->def && f->def->anim[ac->anim] && f->def->anim[ac->anim]->length > e2) {
            const int now = ac->anim_frame;
            const int was = g_was_ok && g_was[k].anim == ac->anim ? g_was[k].anim_frame : -1;
            if (now != was) {
                for (int e = 0; e < 2; ++e) {
                    const int at = e ? e2 : e1;
                    const int hit = was < 0 ? now >= at && now - 1 < at
                                  : now > was ? was < at && at <= now
                                  : at > was || at <= now;   /* the loop wrapped */
                    if (hit) play_at(e ? S_FOOTSTEP : step1, p, 50);
                }
            }
            g_was[k].walk = 0.0f;
        } else if (walking && moved > 0.5f && f->def) {
            const float stride = (float)acr_gen1_walk_pace(f->def) * (float)WALK_CYCLE;
            const float was = g_was[k].walk;
            const float now = was + (stride > 1.0f ? moved / stride : 0.0f);
            const float f1 = (float)e1 / WALK_CYCLE, f2 = (float)e2 / WALK_CYCLE;
            for (float base = 0.0f; base < now; base += 1.0f) {
                if (was < base + f1 && now >= base + f1) play_at(step1, p, 50);
                if (was < base + f2 && now >= base + f2) play_at(S_FOOTSTEP, p, 50);
            }
            g_was[k].walk = now - floorf(now);
        } else g_was[k].walk = 0.0f;   /* walking starts over from the start animation */

        /* Turning (record byte 0x11, at 40, held while the turn handlers
         * run): legs #37, caterpillars #04. */
        hold_at(KEY_TURN + k, legs == LEG_TREADS ? S_TREADS : S_LEG_HUM, alive && ac->turn_rate != 0, p, 40, 0);

        /* The drive (0x80087108, every tick, record byte 1): volume 50 +
         * speed / 128, pitch up by speed / 128 sixteenths, where the speed
         * (AC +0x116) climbs 512 a tick toward the ground boost's speed
         * (0x800858E4) and falls 256 a tick. Four legs (#02) and
         * caterpillars (#04) drone the whole fight; the two-legged sound
         * is #01, a one-shot, so it can't hold and is left out. */
        {
            const int ground_drive = alive && on_ground && (boosting || (legs != LEG_TWO && moved > 0.5f));
            const float target = ground_drive ? sqrtf((float)ac->vx * (float)ac->vx + (float)ac->vz * (float)ac->vz) : 0.0f;
            float d = g_was[k].drive;
            if (d < target) d = SDL_min(target, d + 512.0f * ticks);
            else d = SDL_max(target, d - 256.0f * ticks);
            g_was[k].drive = d;
            const int up = (int)d >> 7;
            hold_at(KEY_DRIVE + k, legs == LEG_FOUR ? S_QUAD_STEP : S_TREADS, alive && legs != LEG_TWO, p, (float)(50 + up), up);
        }

        /* The boost loop: sound 11 (#31) at 80, three semitones down (-48). */
        hold_at(KEY_BOOST + k, S_BOOST, boosting, p, 80, -48);

        g_was[k].ap = f->ap;
        g_was[k].boosting = (uint8_t)boosting;
        g_was[k].state = ac->state;
        g_was[k].drive_lands = ac->drive_lands;
        g_was[k].locked = f->locked;
        g_was[k].locks = f->locks;
        g_was[k].tones = f->tones;
        g_was[k].swinging = (uint8_t)swinging;
        g_was[k].swing_frame = (uint8_t)swing_frame;
        g_was[k].sx = ac->sx;
        g_was[k].sz = ac->sz;
        g_was[k].anim = ac->anim;
        g_was[k].anim_frame = ac->anim_frame;
    }
    g_was_ok = 1;
#if ACR_GEN2
    g2_voice_round(b, l, me);
#endif

    /* Warnings, the listening AC's own (battle_warn.c times them): area and
     * low AP at 90 (weight 5,000: they always get a voice), the red zone at
     * 100, over-drain at 90. */
    if (!l->round_over && b->f[me].ap > 0) {
#if ACR_GEN2
        if (g2_warn_beeps(&b->f[me])) {
            if (l->beeps & BATTLE_WARN_BEEP_PERIMETER) play(S_PERIMETER, 90.0f / 127.0f, 0);
            return;
        }
#endif
        if (l->beeps & BATTLE_WARN_BEEP_PERIMETER) play(S_PERIMETER, 90.0f / 127.0f, 0);
        if (l->beeps & BATTLE_WARN_BEEP_AP_LOW) play(S_AP_LOW, 90.0f / 127.0f, 0);
        if (l->beeps & BATTLE_WARN_BEEP_RED_ZONE) play(S_RED_ZONE, 100.0f / 127.0f, 0);
        if (l->beeps & BATTLE_WARN_BEEP_DRAINED) play(S_DRAINED, 90.0f / 127.0f, 0);
    }
}
