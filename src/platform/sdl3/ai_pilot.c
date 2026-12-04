/* AI pilot training on this PC (ai_pilot.h, docs/AI-PILOT.md). */
#include "ai_pilot.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "pref_path.h"
#include "sfx.h"
#include "ui_style.h"
#include "../../gen1/acr_gen1_trainer.h"
#include "../../net/acr_replay.h"
#include "../../render/acr_render.h"

/* ---- the per-save file ---- */

typedef struct store {
    char save[1200];      /* the save file it belongs to ("" = empty slot) */
    int state, fights, seq;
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

static void file_of(const char *save, char *out, size_t size) {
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
    SDL_snprintf(out, size, "%s/%s.toml", dir, n ? name : "save");
}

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
        "seq    = %d   # summaries written so far\n",
        s->state, s->fights, AIP_TRAIN_FIGHTS, s->seq);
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
            }
            l = SDL_strchr(l, '\n');
            if (l) ++l;
        }
        if (pl) {   /* the fitted pilot (read against the balanced one, clamped) */
            static const uint8_t k_mid[6] = { 50, 50, 50, 50, 50, 50 };
            acr_gen1_pilot base;
            acr_gen1_pilot_from_sliders(&base, k_mid, 50);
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
            if (refit(s, F.has_look[i] ? &F.look[i] : NULL))
                SDL_Log("ai pilot: training done for %s: the pilot is ready", s->save);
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

/* ---- GARAGE > AI PILOT (chat 1: the opt-in and the training count) ---- */

/* What the fights so far show (built when the page opens). */
static struct {
    int fights, wins, losses, mode[5];
    uint32_t ms, ground_ms, air_ms, range_ms[ACR_GEN1_REC_RANGES];
} V;

static void tally(const store *s) {
    SDL_zero(V);
    if (!s || !s->text) return;
    static acr_gen1_rec_summary sum;
    for (const char *p = s->text; p && *p;) {
        if (acr_gen1_rec_read(&sum, p)) {
            ++V.fights;
            if (sum.result == ACR_GEN1_REC_WIN) ++V.wins;
            if (sum.result == ACR_GEN1_REC_LOSS) ++V.losses;
            if (sum.mode < 5) ++V.mode[sum.mode];
            V.ms += sum.live_ms;
            V.ground_ms += sum.ground_ms;
            V.air_ms += sum.air_ms;
            for (int k = 0; k < ACR_GEN1_REC_RANGES; ++k) V.range_ms[k] += sum.range_ms[k];
        }
        p = SDL_strstr(p + 1, "\n[fight]");
        if (p) ++p;
    }
}

/* What the fitted pilot learned (the page's PILOT lines). */
static acr_gen1_pilot_stats g_pst;

void ai_pilot_open(ai_pilot_ui *ui, const acr_gen1_hangar *h) {
    SDL_zerop(ui);
    ui->choice = 0;   /* OPT IN highlighted */
    store *s = cur();
    /* a save that reached its 10 fights before the analyzer came: fit now */
    if (s && s->fights >= AIP_TRAIN_FIGHTS && (!s->has_pilot || s->pilot_fights != s->fights) && s->state != AIP_DECLINED) {
        refit(s, h);
        store_save(s);
    }
    tally(s);
    SDL_zero(g_pst);
    if (s && s->has_pilot && s->has_build) {
        const int n = read_summaries(s);
        acr_gen1_trainer_stats(g_sum, n, s->build.fitted, &g_pst);
    }
}

int ai_pilot_input(ai_pilot_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    store *s = cur();
    if (!s) return a == GA_CANCEL;
    if (s->state == AIP_UNASKED) {
        if (a == GA_LEFT || a == GA_RIGHT || a == GA_UP || a == GA_DOWN) { ui->choice ^= 1; sfx_ui(SFX_UI_CURSOR); return 0; }
        if (a == GA_CANCEL) { sfx_ui(SFX_UI_BACK); return 1; }   /* not an answer: asked again next time */
        if (a == GA_OK) {
            s->state = ui->choice ? AIP_DECLINED : AIP_ON;
            store_save(s);
            SDL_Log("ai pilot: %s for %s", s->state == AIP_ON ? "opted in" : "no thanks", s->save);
            sfx_ui(SFX_UI_OK);
            return s->state == AIP_DECLINED;   /* NO THANKS: back to the hub (the entry is gone) */
        }
        return 0;
    }
    if (a == GA_CANCEL || a == GA_OK) { sfx_ui(SFX_UI_BACK); return 1; }
    return 0;
}

/* Wrapped text: `w` characters a line at `size`; the y after it. */
static float para(float x, float y, float size, int w, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    while (*t) {
        int n = (int)SDL_strlen(t);
        if (n > w) {
            n = w;
            while (n > 0 && t[n] != ' ') --n;
            if (!n) n = w;
        }
        char line[96];
        SDL_snprintf(line, sizeof line, "%.*s", n, t);
        acr_hud_text_size(x, y, line, size, r, g, b, 255);
        y += size + 9;
        t += n;
        while (*t == ' ') ++t;
    }
    return y;
}

static void row(float x, float y, float w, const char *name, const char *note, int crossed) {
    const float ts = 13;
    acr_hud_text_size(x, y, name, ts, crossed ? 0x4a : 0xe4, crossed ? 0x48 : 0xe0, crossed ? 0x44 : 0xd4, 255);
    if (crossed) {
        const float tw = (float)SDL_strlen(name) * ts, my = y + ts * 0.5f;
        acr_hud_line(x - 2, my, x + tw + 2, my, 0x4a, 0x48, 0x44, 255);
        acr_hud_line(x - 2, my + 1, x + tw + 2, my + 1, 0x4a, 0x48, 0x44, 255);
    }
    if (note && note[0]) acr_hud_text_size(x + w - (float)SDL_strlen(note) * 11.0f, y + 1, note, 11, UI_WHITE, 255);
}

void ai_pilot_draw(ai_pilot_ui *ui, float hud_w) {
    const float w = 560, lx = hud_w * 0.5f - w * 0.5f, tx = lx + 22;
    const store *s = cur();
    const int state = s ? s->state : AIP_UNASKED;
    char line[96];
    ui_back(hud_w);
    ui_header(hud_w, "GARAGE", "AI PILOT", NULL);
    ui_panel(lx, UI_TOP + 4, w, UI_BOTTOM - UI_TOP - 12);

    if (state == AIP_UNASKED) {
        float y = 62;
        acr_hud_text_size(tx, y, "TRAIN AN AI PILOT THAT FIGHTS LIKE YOU", 13, UI_HILITE, 255);
        y += 30;
        y = para(tx, y, 12, 42, "THE GAME CAN LEARN HOW YOU FIGHT AND BUILD AN AI PILOT FROM IT, MISTAKES AND ALL.", UI_WHITE);
        y += 8;
        y = para(tx, y, 12, 42, "RECORDED: YOUR OWN VERSUS AND ARENA FIGHTS (COMMUNITY AND EX ARENAS TOO).", UI_WHITE);
        y = para(tx, y, 12, 42, "NOT RECORDED: ROGUE ARENA AND MISSIONS.", UI_WHITE);
        y += 8;
        y = para(tx, y, 12, 42, "WHAT FOR: AFTER 10 FIGHTS YOUR PILOT FLIES AN AC YOU ARM, YOU CAN SPAR WITH IT AND SEND IT TO THE COMMUNITY ARENA.", UI_WHITE);
        y += 8;
        y = para(tx, y, 12, 42, "YOUR FIGHT DATA STAYS ON THIS DEVICE. ONLY A FINISHED PILOT IS SENT, AND ONLY WHEN YOU SUBMIT IT.", UI_WHITE);
        y = para(tx, y, 12, 42, "RECORDING CAN BE SWITCHED OFF IN SYSTEM.", UI_WHITE);
        /* the two answers */
        const float by = 382, bw = 200, bh = 34;
        for (int k = 0; k < 2; ++k) {
            const float bx = hud_w * 0.5f + (k ? 20 : -20 - bw);
            const int on = ui->choice == k;
            if (on) ui_select(bx, by, bw, bh);
            else acr_hud_rect(bx, by, bw, bh, 0x8f, 0x8a, 0x80, 255, 0);
            const char *t = k ? "NO THANKS" : "OPT IN";
            const float ts = 14;
            acr_hud_text_size(bx + bw * 0.5f - (float)SDL_strlen(t) * ts * 0.5f, by + (bh - ts) * 0.5f, t,
                              ts, on ? 0xff : 0xe4, on ? 0xec : 0xe0, on ? 0xc8 : 0xd4, 255);
        }
        ui_footer(hud_w, "LEFT/RIGHT CHOOSE   A ANSWER   B LATER", NULL);
        return;
    }

    /* opted in (recording on or off) */
    const int n = s ? s->fights : 0, shown = n > AIP_TRAIN_FIGHTS ? AIP_TRAIN_FIGHTS : n;
    float y = 62;
    SDL_snprintf(line, sizeof line, "TRAINING %d / %d", shown, AIP_TRAIN_FIGHTS);
    acr_hud_text_size(tx, y, line, 16, UI_HILITE, 255);
    {
        const char *rec = state == AIP_ON ? "RECORDING ON" : "RECORDING OFF";
        acr_hud_text_size(lx + w - 22 - (float)SDL_strlen(rec) * 11.0f, y + 3, rec, 11,
                          state == AIP_ON ? 0xff : 0x8f, state == AIP_ON ? 0x6a : 0x8a, state == AIP_ON ? 0x5a : 0x80, 255);
    }
    y += 28;
    {   /* the ten fights as boxes */
        const float bw = (w - 44 - 9 * 6) / 10.0f;
        for (int k = 0; k < AIP_TRAIN_FIGHTS; ++k) {
            const float bx = tx + k * (bw + 6);
            if (k < shown) acr_hud_rect(bx, y, bw, 14, UI_GOOD, 255, 1);
            else acr_hud_rect(bx, y, bw, 14, 0x8f, 0x8a, 0x80, 255, 0);
        }
    }
    y += 30;
    if (n < AIP_TRAIN_FIGHTS) {
        SDL_snprintf(line, sizeof line, "%d MORE FINISHED FIGHT%s (A WIN OR A LOSS, 15 S OR LONGER) IN VERSUS OR THE ARENA.",
                     AIP_TRAIN_FIGHTS - n, AIP_TRAIN_FIGHTS - n == 1 ? "" : "S");
        y = para(tx, y, 12, 42, line, UI_WHITE);
    } else if (s && s->has_pilot) {
        SDL_snprintf(line, sizeof line, "TRAINING DONE: FITTED FROM %d FIGHT%s. IT KEEPS LEARNING FROM EVERY NEW ONE.",
                     s->pilot_fights, s->pilot_fights == 1 ? "" : "S");
        y = para(tx, y, 12, 42, line, UI_WHITE);
        if (s->has_build) {
            SDL_snprintf(line, sizeof line, "ITS AC (BEST FIT): %s", s->build.ac_name[0] ? s->build.ac_name : "NO NAME");
            acr_hud_text_size(tx, y, line, 12, UI_HILITE, 255);
            y += 21;
        }
    } else y = para(tx, y, 12, 42, "TRAINING DONE: THE PILOT IS FITTED AFTER YOUR NEXT RECORDED FIGHT.", UI_WHITE);
    if (state != AIP_ON) y = para(tx, y, 12, 42, "RECORDING IS OFF: SYSTEM > AI PILOT TRAINING TURNS IT BACK ON.", UI_WHITE);
    y += 10;
    acr_hud_rect(tx, y, w - 44, 1, 0x8f, 0x8a, 0x80, 255, 1);
    y += 12;
    /* what has been seen so far */
    acr_hud_text_size(tx, y, "SEEN SO FAR", 12, UI_HILITE, 255);
    y += 20;
    if (!V.fights) {
        acr_hud_text_size(tx, y, "NO FIGHTS RECORDED YET.", 12, UI_WHITE, 255);
        y += 21;
    } else {
        SDL_snprintf(line, sizeof line, "%d FIGHT%s: %d WON, %d LOST.  %u MIN %02u S", V.fights, V.fights == 1 ? "" : "S",
                     V.wins, V.losses, (unsigned)(V.ms / 60000), (unsigned)(V.ms / 1000 % 60));
        acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
        y += 21;
        SDL_snprintf(line, sizeof line, "VERSUS %d   ARENA %d   COMMUNITY %d   EX %d", V.mode[ACR_GEN1_REC_VS], V.mode[ACR_GEN1_REC_ARENA],
                     V.mode[ACR_GEN1_REC_COMMUNITY], V.mode[ACR_GEN1_REC_EX]);
        acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
        y += 21;
        const uint32_t moved = V.ground_ms + V.air_ms;
        int best = 0;
        for (int k = 1; k < ACR_GEN1_REC_RANGES; ++k) if (V.range_ms[k] > V.range_ms[best]) best = k;
        static const char *const k_bin[ACR_GEN1_REC_RANGES] = {
            "UNDER 500", "500-1000", "1000-1500", "1500-2000", "2000-2500", "2500-3000", "3000-4000", "4000-5000", "5000-7000", "7000+" };
        const unsigned ground = moved ? (unsigned)((uint64_t)V.ground_ms * 100 / moved) : 0;
        SDL_snprintf(line, sizeof line, "GROUND %u%%   AIR %u%%   MOSTLY AT %s", ground, moved ? 100 - ground : 0, k_bin[best]);
        acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
        y += 21;
    }
    if (s && s->has_pilot && g_pst.fights) {
        /* what the pilot took from them (the full PILOT REPORT comes with the section's pages) */
        const acr_gen1_pilot *pl = &s->pilot;
        const int d = s->has_build && s->build.fitted[ACR_GEN1_SLOT_BLADE] != ACR_GEN1_NO_PART ? pl->dist_blade : pl->dist;
        SDL_snprintf(line, sizeof line, "FIGHTS AT ABOUT %d, %u.%u BOOSTS A MIN", d,
                     (unsigned)(g_pst.boosts_min / 10), (unsigned)(g_pst.boosts_min % 10));
        acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
        y += 21;
        int best = -1;
        for (int k = 0; k < g_pst.weapons; ++k)
            if (g_pst.w[k].kind != ACR_GEN1_BLADE && (best < 0 || g_pst.w[k].held_ms > g_pst.w[best].held_ms)) best = k;
        static const char *const k_slot[ACR_GEN1_SLOT_COUNT] = { "CORE", "BOOSTER", "HEAD", "WEAPON ARMS", "BLADE",
                                                                 "ARM WEAPON", "BACK L", "BACK R", "GENERATOR", "FCS", "LEGS" };
        if (best >= 0) {
            const acr_gen1_train_weapon *bw = &g_pst.w[best];
            SDL_snprintf(line, sizeof line, "MOST USED: %s (PART %u), HITS %u%%", bw->slot < ACR_GEN1_SLOT_COUNT ? k_slot[bw->slot] : "?",
                         (unsigned)bw->part, (unsigned)(bw->hit / 10));
            acr_hud_text_size(tx, y, line, 12, UI_WHITE, 255);
            y += 21;
        }
    }
    y += 8;
    /* the section's pages: there from 10 fights (crossed out until then;
     * after that until the update that brings them, step 3) */
    static const char *const k_rows[] = { "PILOT REPORT", "AI BUILD", "PROFILE TEXT", "SPAR", "SUBMIT" };
    if (s && s->has_pilot) {   /* one line: the room goes to what the pilot learned */
        para(tx, y, 12, 42, "PILOT REPORT, AI BUILD, PROFILE TEXT, SPAR AND SUBMIT COME IN AN UPDATE.", UI_WHITE);
    } else
        for (int k = 0; k < 5; ++k) {
            row(tx, y, w - 44, k_rows[k], k ? "" : "AFTER 10 FIGHTS", 1);
            y += 23;
        }
    ui_footer(hud_w, "B BACK", NULL);
}
