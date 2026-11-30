/* Master of Arena's menu (garage) song (menu_song.h), 2026-11-30.
 *
 * What's on the disc (ACG1PLUS docs/research/sound-map.md section 5):
 * GG/MS/MENU_VAB.T entry 2 is the song's VAB header, entry 3 its sample
 * bodies (VAG ADPCM), entry 4 the SEQ ("pQES", 480 ticks a beat, 126 BPM).
 * The menu module starts it with SsSeqOpen / SsSeqPlay (endless) at the BGM
 * option x 2 (default 31 x 2 = 62 of 127).
 *
 * The SEQ has no program changes: channel n plays program n (0, 1, 2 and 9,
 * the drums). Programs are stored packed: the k-th program with tones owns
 * the k-th block of 16 tone records. A note plays every tone of its program
 * whose key range holds it. Each voice runs the sound chip's ADSR envelope
 * from the tone's ADSR words, its pitch is 44,100 Hz x 2^((note - centre -
 * fine / 128) / 12), and its level is velocity x tone x program x bank
 * master, panned by tone + program pan. At the end of the track the song
 * starts again from the top (SsSeqPlay endless). */
#include "menu_song.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_VOICES 48
#define SEQ_LEVEL  (62.0f / 127.0f)   /* the game's default BGM option x 2 */

typedef struct { int16_t *pcm; long frames, loop; } Sample;   /* loop -1: plays once */
typedef struct { uint32_t tick; uint8_t status, a, b; uint32_t tempo; } Event;
typedef struct {
    const Sample *s;
    double pos, step;
    float l, r;
    int ch, note, on;
    int phase;        /* 0 attack, 1 decay, 2 sustain, 3 release */
    int level, counter;
    uint16_t adsr1, adsr2;
} Voice;

static Sample g_samples[256];
static uint8_t g_prog_block[128];   /* program -> tone block + 1, 0 none */
static uint8_t *g_head;
static size_t g_head_n;
static Event *g_ev;
static int g_nev;
static uint32_t g_end_tick;
static int g_res = 480;
static uint32_t g_tempo0 = 500000;
static long g_length;

/* playback */
static Voice g_v[MAX_VOICES];
static int g_next;
static double g_tick, g_ticks_per_frame;

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static uint8_t *read_all(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *d = size > 0 ? malloc((size_t)size) : NULL;
    if (d && fread(d, 1, (size_t)size, f) != (size_t)size) { free(d); d = NULL; }
    fclose(f);
    *n = d ? (size_t)size : 0;
    return d;
}

static void decode(Sample *s, const uint8_t *d, size_t bytes) {
    static const int f0[5] = { 0, 60, 115, 98, 122 }, f1[5] = { 0, 0, -52, -55, -60 };
    s->pcm = malloc((bytes / 16 * 28 + 28) * sizeof *s->pcm);
    s->frames = 0;
    s->loop = -1;
    if (!s->pcm) return;
    int s1 = 0, s2 = 0, repeat = 0;
    long loop = -1;
    for (size_t b = 0; b + 16 <= bytes; b += 16) {
        const int shift = d[b] & 15, flags = d[b + 1];
        int filter = d[b] >> 4;
        if (filter > 4) filter = 0;
        if ((flags & 4) && loop < 0) loop = s->frames;
        if (flags & 2) repeat = 1;
        for (int j = 0; j < 28; ++j) {
            int nib = (d[b + 2 + j / 2] >> ((j & 1) * 4)) & 15;
            if (nib >= 8) nib -= 16;
            int x = shift <= 12 ? (nib * 4096) >> shift : 0;
            x += (s1 * f0[filter] + s2 * f1[filter] + 32) >> 6;
            if (x > 32767) x = 32767;
            if (x < -32768) x = -32768;
            s->pcm[s->frames++] = (int16_t)x;
            s2 = s1;
            s1 = x;
        }
        if (flags & 1) break;
    }
    if (repeat) s->loop = loop < 0 ? 0 : loop;
}

static uint32_t varlen(const uint8_t *d, size_t n, size_t *o) {
    uint32_t v = 0;
    while (*o < n) {
        const uint8_t b = d[(*o)++];
        v = (v << 7) | (b & 127);
        if (!(b & 128)) break;
    }
    return v;
}

static int parse_seq(const uint8_t *d, size_t n) {
    if (n < 16 || memcmp(d, "pQES", 4)) return 0;
    g_res = (d[8] << 8) | d[9];
    g_tempo0 = ((uint32_t)d[10] << 16) | (d[11] << 8) | d[12];
    if (g_res <= 0 || g_tempo0 == 0) return 0;
    int cap = 4096;
    g_ev = malloc((size_t)cap * sizeof *g_ev);
    if (!g_ev) return 0;
    size_t o = 15;
    uint32_t t = 0;
    uint8_t st = 0;
    while (o < n) {
        t += varlen(d, n, &o);
        if (o >= n) break;
        if (d[o] & 0x80) st = d[o++];
        if (g_nev == cap) {
            Event *e = realloc(g_ev, (size_t)(cap *= 2) * sizeof *g_ev);
            if (!e) return 0;
            g_ev = e;
        }
        Event *e = &g_ev[g_nev];
        memset(e, 0, sizeof *e);
        e->tick = t;
        e->status = st;
        if (st == 0xFF) {
            if (o >= n) break;
            const uint8_t m = d[o++];
            if (m == 0x2F) break;                       /* end of track */
            if (m == 0x51 && o + 3 <= n) {               /* tempo: 3 bytes, no length */
                e->tempo = ((uint32_t)d[o] << 16) | (d[o + 1] << 8) | d[o + 2];
                o += 3;
                ++g_nev;
            }
            continue;
        }
        const int k = st >> 4;
        if (k == 0xC || k == 0xD) { e->a = o < n ? d[o++] : 0; }
        else { e->a = o < n ? d[o++] : 0; e->b = o < n ? d[o++] : 0; }
        ++g_nev;
    }
    g_end_tick = t;
    return g_end_tick > 0;
}

void menu_song_free(void) {
    for (int i = 0; i < 256; ++i) { free(g_samples[i].pcm); g_samples[i].pcm = NULL; }
    free(g_head); g_head = NULL;
    free(g_ev); g_ev = NULL;
    g_nev = 0;
    g_length = 0;
    memset(g_v, 0, sizeof g_v);
}

int menu_song_load(const char *import_dir) {
    menu_song_free();
    char path[1200];
    size_t nb = 0, ns = 0;
    snprintf(path, sizeof path, "%s/unpacked/GG/MS/MENU_VAB/002.bin", import_dir);
    g_head = read_all(path, &g_head_n);
    snprintf(path, sizeof path, "%s/unpacked/GG/MS/MENU_VAB/003.bin", import_dir);
    uint8_t *body = read_all(path, &nb);
    snprintf(path, sizeof path, "%s/unpacked/GG/MS/MENU_VAB/004.bin", import_dir);
    uint8_t *seq = read_all(path, &ns);
    int ok = g_head && body && seq && g_head_n >= 32 && !memcmp(g_head, "pBAV", 4);
    if (ok) {
        const unsigned ps = le16(g_head + 0x12), vs = le16(g_head + 0x16);
        const size_t tones = 32 + 128 * 16, sizes = tones + 512 * (size_t)ps;
        ok = ps > 0 && ps <= 128 && vs < 256 && sizes + 512 <= g_head_n;
        unsigned block = 0;
        for (int p = 0; ok && p < 128; ++p)
            if (g_head[32 + 16 * p] && block < ps) g_prog_block[p] = (uint8_t)(++block);
            else g_prog_block[p] = 0;
        size_t at = 0;
        for (unsigned v = 1; ok && v <= vs; ++v) {
            const size_t len = (size_t)le16(g_head + sizes + 2 * v) << 3;
            if (at + len > nb) break;
            decode(&g_samples[v], body + at, len);
            at += len;
        }
    }
    ok = ok && parse_seq(seq, ns);
    free(body);
    free(seq);
    if (!ok) { menu_song_free(); return 0; }
    /* One pass in frames, through any tempo changes. */
    double us = 0;
    uint32_t tempo = g_tempo0, last = 0;
    for (int i = 0; i < g_nev; ++i)
        if (g_ev[i].status == 0xFF) {
            us += (double)(g_ev[i].tick - last) * tempo / g_res;
            last = g_ev[i].tick;
            tempo = g_ev[i].tempo;
        }
    us += (double)(g_end_tick - last) * tempo / g_res;
    g_length = (long)(us * MENU_SONG_RATE / 1e6);
    menu_song_restart();
    return 1;
}

long menu_song_length(void) { return g_length; }

void menu_song_restart(void) {
    memset(g_v, 0, sizeof g_v);
    g_next = 0;
    g_tick = 0;
    g_ticks_per_frame = (double)g_res * 1e6 / ((double)g_tempo0 * MENU_SONG_RATE);
}

/* ---- the sound chip's envelope (one step per output frame) ---- */
static int env_step(Voice *v, int rate, int decrease, int exponential) {
    if (rate >= 0x7F) return 0;   /* never moves */
    int step = decrease ? -8 + (rate & 3) : 7 - (rate & 3);
    const int shift = rate >> 2;
    int inc = 0x8000;
    if (shift < 11) step <<= (11 - shift);
    else inc = 0x8000 >> (shift - 11);
    if (exponential && !decrease && v->level > 0x6000) inc >>= 2;
    if (exponential && decrease) step = (step * v->level) >> 15;
    v->counter += inc;
    if (v->counter < 0x8000) return 0;
    v->counter = 0;
    v->level += step;
    if (v->level > 0x7FFF) v->level = 0x7FFF;
    if (v->level < 0) v->level = 0;
    return 1;
}

static void envelope(Voice *v) {
    switch (v->phase) {
    case 0:
        env_step(v, (v->adsr1 >> 8) & 0x7F, 0, v->adsr1 >> 15);
        if (v->level >= 0x7FFF) { v->phase = 1; v->counter = 0; }
        break;
    case 1: {
        const int sustain = (((v->adsr1 & 15) + 1) * 0x800);
        if (v->level <= sustain) { v->phase = 2; v->counter = 0; break; }
        env_step(v, ((v->adsr1 >> 4) & 15) << 2, 1, 1);
        if (v->level <= sustain) { v->phase = 2; v->counter = 0; }
        break;
    }
    case 2:
        env_step(v, (v->adsr2 >> 6) & 0x7F, (v->adsr2 >> 14) & 1, v->adsr2 >> 15);
        break;
    default:
        env_step(v, (v->adsr2 & 0x1F) << 2, 1, (v->adsr2 >> 5) & 1);
        if (v->level <= 0) v->on = 0;
        break;
    }
}

static Voice *free_voice(void) {
    Voice *best = &g_v[0];
    for (int i = 0; i < MAX_VOICES; ++i) {
        if (!g_v[i].on) return &g_v[i];
        if (g_v[i].phase == 3 && (best->phase != 3 || g_v[i].level < best->level)) best = &g_v[i];
    }
    return best;   /* steal the quietest releasing voice (or the first) */
}

static void note_on(int ch, int note, int vel) {
    const int blk = g_prog_block[ch & 127];
    if (!blk) return;
    const uint8_t *pr = g_head + 32 + 16 * (ch & 127);
    const uint8_t *tones = g_head + 32 + 2048 + 512 * (size_t)(blk - 1);
    const float master = (g_head[0x18] ? g_head[0x18] : 127) / 127.0f;
    for (int t = 0; t < pr[0] && t < 16; ++t) {
        const uint8_t *r = tones + 32 * t;
        if (note < r[6] || note > r[7]) continue;
        const unsigned vag = le16(r + 22);
        if (vag == 0 || vag > 255 || !g_samples[vag].pcm || !g_samples[vag].frames) continue;
        Voice *v = free_voice();
        memset(v, 0, sizeof *v);
        v->s = &g_samples[vag];
        v->ch = ch;
        v->note = note;
        v->on = 1;
        v->adsr1 = le16(r + 16);
        v->adsr2 = le16(r + 18);
        double ratio = pow(2.0, ((double)note - r[4] - r[5] / 128.0) / 12.0);
        if (ratio > 4.0) ratio = 4.0;   /* the chip's pitch limit */
        v->step = ratio;                /* samples are 44,100 Hz at the centre note */
        const float level = vel / 127.0f * (r[2] / 127.0f) * (pr[1] / 127.0f) * master;
        int pan = (int)r[3] + (int)pr[4] - 64;
        if (pan < 0) pan = 0;
        if (pan > 127) pan = 127;
        v->l = level * (pan <= 64 ? 1.0f : (127 - pan) / 63.0f);
        v->r = level * (pan >= 64 ? 1.0f : pan / 64.0f);
    }
}

static void note_off(int ch, int note) {
    for (int i = 0; i < MAX_VOICES; ++i)
        if (g_v[i].on && g_v[i].phase != 3 && g_v[i].ch == ch && g_v[i].note == note) {
            g_v[i].phase = 3;
            g_v[i].counter = 0;
        }
}

static void run_events(void) {
    while (g_next < g_nev && g_ev[g_next].tick <= (uint32_t)g_tick) {
        const Event *e = &g_ev[g_next++];
        const int k = e->status >> 4, ch = e->status & 15;
        if (e->status == 0xFF) {
            if (e->tempo) g_ticks_per_frame = (double)g_res * 1e6 / ((double)e->tempo * MENU_SONG_RATE);
        } else if (k == 9 && e->b) note_on(ch, e->a, e->b);
        else if (k == 8 || k == 9) note_off(ch, e->a);
    }
}

void menu_song_render(int16_t *out, int frames) {
    if (!g_ev) { memset(out, 0, (size_t)frames * 4); return; }
    for (int f = 0; f < frames; ++f) {
        run_events();
        float l = 0, r = 0;
        for (int i = 0; i < MAX_VOICES; ++i) {
            Voice *v = &g_v[i];
            if (!v->on) continue;
            const Sample *s = v->s;
            long a = (long)v->pos;
            if (a >= s->frames) {
                if (s->loop < 0) { v->on = 0; continue; }
                v->pos = s->loop + (v->pos - (double)s->frames);
                a = (long)v->pos;
                if (a >= s->frames) { v->on = 0; continue; }
            }
            const double fr = v->pos - (double)a;
            long b = a + 1;
            if (b >= s->frames) b = s->loop >= 0 ? s->loop : a;
            const float x = (float)(s->pcm[a] + (s->pcm[b] - s->pcm[a]) * fr) * (v->level / 32767.0f);
            l += x * v->l;
            r += x * v->r;
            v->pos += v->step;
            envelope(v);
        }
        l *= SEQ_LEVEL;
        r *= SEQ_LEVEL;
        out[2 * f]     = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        out[2 * f + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
        g_tick += g_ticks_per_frame;
        if (g_tick >= g_end_tick) {   /* endless: round again, notes ring on */
            g_tick -= g_end_tick;
            g_next = 0;
        }
    }
}
