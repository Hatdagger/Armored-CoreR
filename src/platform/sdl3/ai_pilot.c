/* AI pilot training on this PC (ai_pilot.h, docs/AI-PILOT.md). */
#include "ai_pilot.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "mail.h"
#include "pref_path.h"
#include "rogue.h"
#include "sfx.h"
#include "stage_list.h"
#include "ui_style.h"
#include "../../gen1/acr_gen1_community.h"
#include "../../gen1/acr_gen1_missions.h"
#include "../../gen1/acr_gen1_trainer.h"
#include "../../net/acr_replay.h"
#include "../../render/acr_render.h"

/* ---- the per-save file ---- */

/* A snapshot (step 3): the pilot and its AI build as they stood at a 10th
 * fight (10, 20, 30...), kept so SPAR can fly an older pilot against the
 * new one. In ai-pilot/<save>-snapshots.toml. */
typedef struct snap {
    int fights;
    int64_t when;         /* seconds (SDL_Time / 1e9) */
    acr_gen1_pilot pilot;
    acr_gen1_saved_build build;
} snap;

typedef struct store {
    char save[1200];      /* the save file it belongs to ("" = empty slot) */
    int state, fights, seq;
    int ready_seen;       /* the section was opened since the pilot became ready (the GARAGE glow is off) */
    int nsnap;
    snap snaps[AIP_SNAPS];   /* oldest first */
    /* the analyzer's result (step 2): from AIP_TRAIN_FIGHTS fights on */
    int has_pilot, has_build, pilot_fights;
    acr_gen1_pilot pilot;
    acr_gen1_saved_build build;   /* the AI build: BEST FIT at first, the player's own later (step 3) */
    char *text;           /* the summaries: "[fight]" sections, oldest first (SDL_malloc'd, may be NULL) */
    size_t len;
    Uint64 used;          /* for the cache */
} store;
static store g_st[3];
static const char *(*g_current)(void);
static const char *(*g_player)(int k);
static const acr_gen1_catalog *g_cat;

void ai_pilot_bind(const char *(*current)(void), const char *(*player)(int k), const acr_gen1_catalog *cat) {
    g_current = current;
    g_player = player;
    g_cat = cat;
}

static void file_of_as(const char *save, const char *tail, char *out, size_t size) {
    const char *base = save;
    for (const char *c = save; *c; ++c) if (*c == '/' || *c == '\\') base = c + 1;
    char name[160];
    size_t n = 0;
    const char *dot = SDL_strrchr(base, '.');
    for (const char *c = base; *c && c != dot && n + 1 < sizeof name; ++c)
        name[n++] = SDL_isalnum((unsigned char)*c) || *c == '-' || *c == '_' ? *c : '_';
    name[n] = 0;
    char *pref = acr_pref_path();
    char dir[1200];
    SDL_snprintf(dir, sizeof dir, "%sai-pilot", pref ? pref : "");
    SDL_free(pref);
    SDL_CreateDirectory(dir);
    SDL_snprintf(out, size, "%s/%s%s", dir, n ? name : "save", tail);
}
static void file_of(const char *save, char *out, size_t size) { file_of_as(save, ".toml", out, size); }

static int count_fights(const char *t, size_t len) {
    int n = 0;
    for (size_t i = 0; i + 7 <= len; ++i)
        if (t[i] == '[' && !SDL_strncmp(t + i, "[fight]", 7) && (i == 0 || t[i - 1] == '\n')) ++n;
    return n;
}

static void store_save(store *s) {
    char path[1300];
    file_of(s->save, path, sizeof path);
    static char head[8192];
    int hn = SDL_snprintf(head, sizeof head,
        "# Armored-CoreR: AI pilot training for this save (docs/AI-PILOT.md).\n"
        "# Your fights' summaries stay on this device; nothing here is uploaded.\n"
        "[aipilot]\n"
        "state  = %d   # 0 not asked, 1 no thanks, 2 recording, 3 recording off\n"
        "fights = %d   # finished fights recorded (TRAINING x / %d)\n"
        "seq    = %d   # summaries written so far\n"
        "ready_seen = %d   # 1: GARAGE > AI PILOT was opened since the pilot became ready (no glow)\n",
        s->state, s->fights, AIP_TRAIN_FIGHTS, s->seq, s->ready_seen);
    if (s->has_pilot && hn > 0 && hn < (int)sizeof head) {
        hn += SDL_snprintf(head + hn, sizeof head - (size_t)hn,
            "pilot_fights = %d   # fights the pilot below was fitted from (analyzer %d)\n"
            "\n# The pilot: the hard brain's numbers, fitted from the fights below (acr_gen1_trainer).\n[pilot]\n",
            s->pilot_fights, ACR_GEN1_TRAIN_FORMAT);
        if (hn < (int)sizeof head) hn += (int)acr_gen1_pilot_write(&s->pilot, head + hn, sizeof head - (size_t)hn);
    }
    if (s->has_build && hn > 0 && hn < (int)sizeof head) {
        hn += SDL_snprintf(head + hn, sizeof head - (size_t)hn, "\n# The AI build: the AC the pilot flies.\n");
        if (hn < (int)sizeof head) hn += (int)acr_gen1_build_share_write(&s->build, "", head + hn, sizeof head - (size_t)hn);
    }
    if (hn <= 0 || hn >= (int)sizeof head) { SDL_Log("ai pilot: file head too big for %s", s->save); return; }
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) { SDL_Log("ai pilot: can't write %s", path); return; }
    SDL_WriteIO(io, head, (size_t)hn);
    if (s->text && s->len) SDL_WriteIO(io, s->text, s->len);
    SDL_CloseIO(io);
}

/* ---- snapshots (ai-pilot/<save>-snapshots.toml) ---- */

static void balanced(acr_gen1_pilot *p) {
    static const uint8_t k_mid[6] = { 50, 50, 50, 50, 50, 50 };
    acr_gen1_pilot_from_sliders(p, k_mid, 50);
}

static void snaps_save(const store *s) {
    char path[1300];
    file_of_as(s->save, "-snapshots.toml", path, sizeof path);
    if (!s->nsnap) { SDL_RemovePath(path); return; }
    static char t[AIP_SNAPS * 8192];
    size_t n = 0;
    int w = SDL_snprintf(t, sizeof t, "# Armored-CoreR: AI pilot snapshots for this save (docs/AI-PILOT.md):\n"
                                      "# the pilot and its AI build at every 10th fight, oldest first.\n");
    if (w > 0) n = (size_t)w;
    for (int i = 0; i < s->nsnap && n < sizeof t; ++i) {
        const snap *p = &s->snaps[i];
        w = SDL_snprintf(t + n, sizeof t - n, "\n[snapshot]\nfights = %d\nwhen = %lld\n[pilot]\n", p->fights, (long long)p->when);
        if (w > 0) n += (size_t)w;
        if (n < sizeof t) n += acr_gen1_pilot_write(&p->pilot, t + n, sizeof t - n);
        if (n < sizeof t) n += acr_gen1_build_share_write(&p->build, "", t + n, sizeof t - n);
    }
    if (n >= sizeof t) { SDL_Log("ai pilot: snapshots too big for %s", s->save); return; }
    SDL_IOStream *io = SDL_IOFromFile(path, "wb");
    if (!io) { SDL_Log("ai pilot: can't write %s", path); return; }
    SDL_WriteIO(io, t, n);
    SDL_CloseIO(io);
}

static void snaps_load(store *s) {
    s->nsnap = 0;
    char path[1300];
    file_of_as(s->save, "-snapshots.toml", path, sizeof path);
    size_t n = 0;
    char *t = (char *)SDL_LoadFile(path, &n);
    if (!t) return;
    acr_gen1_pilot base;
    balanced(&base);
    for (char *seg = SDL_strstr(t, "[snapshot]\n"); seg && s->nsnap < AIP_SNAPS;) {
        char *next = SDL_strstr(seg + 1, "\n[snapshot]\n");
        if (next) *next = 0;   /* this snapshot alone */
        snap *p = &s->snaps[s->nsnap];
        SDL_zerop(p);
        long long when = 0;
        const char *f = SDL_strstr(seg, "\nfights = "), *wh = SDL_strstr(seg, "\nwhen = ");
        const char *pl = SDL_strstr(seg, "\n[pilot]\n"), *bd = SDL_strstr(seg, "\nACRBUILD ");
        if (f) p->fights = SDL_atoi(f + 10);
        if (wh && SDL_sscanf(wh + 8, "%lld", &when) == 1) p->when = when;
        if (pl && bd && p->fights > 0 && acr_gen1_pilot_read(&p->pilot, pl + 9, &base) && acr_gen1_build_share_read(bd + 1, &p->build))
            ++s->nsnap;
        seg = next ? next + 1 : NULL;
    }
    SDL_free(t);
}

/* The pilot as it stands now, kept (at every 10th fight). */
static void snap_take(store *s) {
    if (!s->has_pilot || !s->has_build) return;
    if (s->nsnap && s->snaps[s->nsnap - 1].fights == s->fights) return;
    if (s->nsnap == AIP_SNAPS) { SDL_memmove(&s->snaps[0], &s->snaps[1], sizeof(snap) * (AIP_SNAPS - 1)); --s->nsnap; }
    snap *p = &s->snaps[s->nsnap++];
    SDL_zerop(p);
    p->fights = s->fights;
    SDL_Time now = 0;
    SDL_GetCurrentTime(&now);
    p->when = (int64_t)(now / SDL_NS_PER_SECOND);
    p->pilot = s->pilot;
    p->build = s->build;
    snaps_save(s);
    SDL_Log("ai pilot: snapshot at %d fights for %s", s->fights, s->save);
}

static store *get(const char *save) {
    if (!save || !save[0]) return NULL;
    store *free_ = NULL, *old = NULL;
    for (int i = 0; i < 3; ++i) {
        store *s = &g_st[i];
        if (s->save[0] && !SDL_strcmp(s->save, save)) { s->used = SDL_GetTicks(); return s; }
        if (!s->save[0] && !free_) free_ = s;
        if (!old || s->used < old->used) old = s;
    }
    store *s = free_ ? free_ : old;
    SDL_free(s->text);
    SDL_zerop(s);
    SDL_strlcpy(s->save, save, sizeof s->save);
    s->used = SDL_GetTicks();
    char path[1300];
    file_of(save, path, sizeof path);
    size_t n = 0;
    char *t = (char *)SDL_LoadFile(path, &n);
    if (t) {
        const char *f = SDL_strstr(t, "\n[fight]");
        const char *pl = SDL_strstr(t, "\n[pilot]\n");
        const char *bd = SDL_strstr(t, "\nACRBUILD ");
        if (f && pl > f) pl = NULL;
        if (f && bd > f) bd = NULL;
        int in_head = 0;
        for (const char *l = t; l && *l && (!f || l < f);) {
            int v;
            if (*l == '[') in_head = !SDL_strncmp(l, "[aipilot]", 9);   /* only [aipilot]'s own lines */
            else if (in_head) {
                if (SDL_sscanf(l, "state = %d", &v) == 1 && v >= AIP_UNASKED && v <= AIP_PAUSED) s->state = v;
                else if (SDL_sscanf(l, "fights = %d", &v) == 1 && v >= 0) s->fights = v;
                else if (SDL_sscanf(l, "seq = %d", &v) == 1 && v >= 0) s->seq = v;
                else if (SDL_sscanf(l, "pilot_fights = %d", &v) == 1 && v >= 0) s->pilot_fights = v;
                else if (SDL_sscanf(l, "ready_seen = %d", &v) == 1) s->ready_seen = v != 0;
            }
            l = SDL_strchr(l, '\n');
            if (l) ++l;
        }
        if (pl) {   /* the fitted pilot (read against the balanced one, clamped) */
            acr_gen1_pilot base;
            balanced(&base);
            s->has_pilot = acr_gen1_pilot_read(&s->pilot, pl + 9, &base);
        }
        if (bd) s->has_build = acr_gen1_build_share_read(bd + 1, &s->build);
        if (f) {
            s->len = n - (size_t)(f + 1 - t);
            s->text = (char *)SDL_malloc(s->len + 1);
            if (s->text) { SDL_memcpy(s->text, f + 1, s->len); s->text[s->len] = 0; }
            else s->len = 0;
        }
        SDL_free(t);
    }
    snaps_load(s);
    return s;
}

/* A fight's summary at the end; the oldest go past AIP_KEEP. */
static void store_add(store *s, const acr_gen1_rec_summary *sum) {
    static char one[16384];
    const size_t n = acr_gen1_rec_write(sum, one, sizeof one);
    if (!n || n >= sizeof one) return;
    char *t = (char *)SDL_realloc(s->text, s->len + n + 1);
    if (!t) return;
    SDL_memcpy(t + s->len, one, n + 1);
    s->text = t;
    s->len += n;
    int over = count_fights(s->text, s->len) - AIP_KEEP;
    while (over-- > 0) {
        const char *next = SDL_strstr(s->text + 1, "\n[fight]");
        if (!next) break;
        const size_t cut = (size_t)(next - s->text);
        SDL_memmove(s->text, s->text + cut, s->len - cut + 1);
        s->len -= cut;
    }
}

/* The summaries kept, read back (oldest first). */
static acr_gen1_rec_summary g_sum[AIP_KEEP];
static int read_summaries(const store *s) {
    int n = 0;
    for (const char *p = s->text; p && *p && n < AIP_KEEP;) {
        if (acr_gen1_rec_read(&g_sum[n], p)) ++n;
        p = SDL_strstr(p + 1, "\n[fight]");
        if (p) ++p;
    }
    return n;
}

/* From AIP_TRAIN_FIGHTS fights on: the pilot fitted again from every fight
 * kept, and the first time its base AC assembled (BEST FIT; names and
 * paint from `look`, the player's garage). Returns 1 when the pilot was
 * made for the first time. */
static int refit(store *s, const acr_gen1_hangar *look) {
    if (s->fights < AIP_TRAIN_FIGHTS) return 0;
    const int n = read_summaries(s);
    if (!n) return 0;
    const int first = !s->has_pilot;
    if (!s->has_build) {
        acr_gen1_saved_build lk, b;
        SDL_zero(lk);
        if (look) acr_gen1_build_from_hangar(look, &lk);
        if (acr_gen1_trainer_best_fit(g_sum, n, g_cat, &lk, &b)) {
            b.id = SDL_rand_bits() | 1u;
            b.folder = 0;
            b.saved = 0;
            s->build = b;
            s->has_build = 1;
            SDL_Log("ai pilot: base AC (BEST FIT) assembled for %s", s->save);
        }
    }
    if (!s->has_build) return 0;
    acr_gen1_trainer_fit(g_sum, n, s->build.fitted, &s->pilot);
    s->has_pilot = 1;
    s->pilot_fights = s->fights;
    SDL_Log("ai pilot: pilot fitted from %d fight%s for %s (distance %d, band %d, dodge %d%%, aim %d, react %d ms)",
            n, n == 1 ? "" : "s", s->save, s->pilot.dist_blade == s->pilot.dist ? s->pilot.dist : s->pilot.dist_blade,
            s->pilot.band, s->pilot.dodge, s->pilot.aim_err, s->pilot.react_ms);
    return first;
}

static store *cur(void) { return get(g_current ? g_current() : NULL); }

int ai_pilot_state(void) { const store *s = cur(); return s ? s->state : AIP_UNASKED; }

int ai_pilot_fitted(acr_gen1_pilot *pilot, acr_gen1_saved_build *build) {
    const store *s = cur();
    if (!s || !s->has_pilot || !s->has_build) return 0;
    if (pilot) *pilot = s->pilot;
    if (build) *build = s->build;
    return 1;
}
int ai_pilot_fights(void) { const store *s = cur(); return s ? s->fights : 0; }

void ai_pilot_settings_toggle(void) {
    store *s = cur();
    if (!s) return;
    s->state = s->state == AIP_ON ? AIP_PAUSED : AIP_ON;
    store_save(s);
    SDL_Log("ai pilot: recording %s for %s", s->state == AIP_ON ? "on" : "off", s->save);
}

/* ---- fights ---- */

static struct {
    int active, done;
    int kind, seats;
    int fighter[2];
    char save[2][1200];
    acr_gen1_hangar look[2];   /* each seat's garage at the start (a new base AC's names and paint) */
    int has_look[2];
    acr_gen1_rec rec[2];
    int32_t last_live;
    Uint64 last_ms;
    const acr_gen1_battle *b;
} F;

static int min_ms(void) {
    const char *e = SDL_getenv("ACR_AIPILOT_MIN_MS");   /* testing */
    return e && e[0] ? SDL_atoi(e) : ACR_GEN1_REC_MIN_MS;
}

static void abort_fight(const char *why) {
    if (!F.active) return;
    for (int i = 0; i < F.seats; ++i)
        if (!F.done && F.rec[i].on) SDL_Log("ai pilot: fight not counted for %s (%s)", F.save[i], why);
    F.active = F.done = 0;
}

/* The pilot is ready (step 3): a mail in RAVEN NET's thread and the GARAGE
 * entry's glow until the section is opened. */
static void ready_mail(store *s) {
    s->ready_seen = 0;
    char body[512];
    SDL_snprintf(body, sizeof body,
                 "YOUR AI PILOT FINISHED ITS TRAINING:\n%d FIGHTS RECORDED.\n\n"
                 "IT ASSEMBLED ITS OWN AC FROM THE PARTS\nYOU FIGHT WITH MOST: %s.\n\n"
                 "GARAGE > AI PILOT: SEE WHAT IT LEARNED,\nARM ITS AC AND SPAR WITH IT.\n\n"
                 "IT KEEPS LEARNING FROM EVERY NEW FIGHT.",
                 s->fights, s->has_build && s->build.ac_name[0] ? s->build.ac_name : "NO NAME");
    mail_system("AI PILOT READY", body);
}

static void finish(int result) {
    for (int i = 0; i < F.seats; ++i) {
        acr_gen1_rec *r = &F.rec[i];
        if (!r->on) continue;
        const int counts = acr_gen1_rec_finish(r, F.b, F.fighter[i], result, min_ms());
        store *s = get(F.save[i]);
        if (!s) continue;
        if (counts) {
            ++s->seq;
            r->s.seq = (uint32_t)s->seq;
            store_add(s, &r->s);
            ++s->fights;
            const int first = refit(s, F.has_look[i] ? &F.look[i] : NULL);
            if (first) {
                SDL_Log("ai pilot: training done for %s: the pilot is ready", s->save);
                ready_mail(s);
            }
            if (first || (s->has_pilot && s->fights % AIP_TRAIN_FIGHTS == 0)) snap_take(s);
            store_save(s);
            SDL_Log("ai pilot: fight recorded for %s (%s, %u s): %d / %d", s->save,
                    r->s.result == ACR_GEN1_REC_WIN ? "won" : "lost", (unsigned)(r->s.live_ms / 1000), s->fights, AIP_TRAIN_FIGHTS);
        } else
            SDL_Log("ai pilot: fight not counted for %s (%s, %u s of fighting)", s->save,
                    r->s.result == ACR_GEN1_REC_DRAW ? "a draw" : r->s.result ? "too short" : "not decided",
                    (unsigned)(r->s.live_ms / 1000));
    }
    F.done = 1;
}

void ai_pilot_fight_frame(const aip_frame *f) {
    const Uint64 now = SDL_GetTicks();
    if (F.active && now - F.last_ms > 1500) abort_fight("left the fight");
    F.last_ms = now;
    if (!f || !f->kind || f->seats <= 0 || !f->b) { abort_fight("not a recorded fight"); return; }
    if (F.active && (f->live_ms < F.last_live || (F.done && !f->round_over))) abort_fight("a new round");
    F.b = f->b;
    if (!F.active && !f->round_over) {
        SDL_zero(F.rec);
        F.active = 1;
        F.done = 0;
        F.kind = f->kind;
        F.seats = f->seats > 2 ? 2 : f->seats;
        int any = 0;
        for (int i = 0; i < F.seats; ++i) {
            F.fighter[i] = f->fighter[i];
            SDL_strlcpy(F.save[i], g_player ? g_player(f->player[i]) : "", sizeof F.save[i]);
            F.has_look[i] = f->hangar[i] != NULL;
            if (f->hangar[i]) F.look[i] = *f->hangar[i];
            const store *s = get(F.save[i]);
            if (!s || s->state != AIP_ON) continue;
            acr_gen1_rec_start(&F.rec[i], f->b, f->fighter[i], f->kind, ACR_REPLAY_RULES, s->seq + 1);
            for (int k = 0; k < 11; ++k) F.rec[i].s.parts[k] = f->parts[i][k];
            F.rec[i].s.options = f->options[i];
            any |= F.rec[i].on;
        }
        if (any) SDL_Log("ai pilot: recording %s", f->kind == ACR_GEN1_REC_VS ? "a versus fight" : "an arena fight");
    }
    if (F.active && !F.done) {
        for (int i = 0; i < F.seats; ++i)
            if (f->left[i] && F.rec[i].on) { F.rec[i].on = 0; SDL_Log("ai pilot: fight not counted for %s (left it)", F.save[i]); }
        if (f->round_over) finish(f->result);
    }
    F.last_live = f->live_ms;
}

void ai_pilot_fight_step(const acr_gen1_battle *b, const acr_gen1_input *in, const acr_gen1_actions *act,
                         int step_ms, int live, int32_t half) {
    if (!F.active || F.done || !b) return;
    for (int i = 0; i < F.seats; ++i)
        if (F.rec[i].on && F.fighter[i] >= 0 && F.fighter[i] < ACR_GEN1_MAX_FIGHTERS)
            acr_gen1_rec_step(&F.rec[i], b, F.fighter[i], half, &in[F.fighter[i]], &act[F.fighter[i]], step_ms, live);
}

int ai_pilot_recording(int fighter) {
    if (!F.active || F.done || SDL_GetTicks() - F.last_ms > 1500) return 0;
    for (int i = 0; i < F.seats; ++i)
        if (F.fighter[i] == fighter && F.rec[i].on) return 1;
    return 0;
}

void ai_pilot_fight_forced_end(int result) {
    if (F.active && !F.done && SDL_getenv("ACR_AIPILOT_TEST")) finish(result);
}

/* ---- GARAGE > AI PILOT: the section's pages (step 3) ---- */

#include "ai_pilot_pages.inc"
