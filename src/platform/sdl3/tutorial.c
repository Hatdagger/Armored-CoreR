#include "tutorial.h"

#include <SDL3/SDL.h>

#include "../../gen1/acr_gen1_battle.h"
#include "../../gen1/acr_gen1_mspec.h"
#include "../../render/acr_render.h"
#include "controls.h"
#include "pref_path.h"
#include "sfx.h"
#include "ui_style.h"

/* ================= the training overlay ================= */

enum {
    L_WELCOME, L_WALK, L_TURN, L_STRAFE, L_BOOST, L_RISE, L_ENERGY, L_LOCK, L_FIRE, L_SWITCH, L_BLADE, L_LIVE,
    L_COUNT
};

/* How far each lesson's measure has to go (world units / facing units /
 * ms), and how long before it moves on by itself (owner's rule for the
 * training: optional and never stuck). */
#define WALK_GOAL      2200
#define TURN_GOAL      4096        /* a full turn */
#define STRAFE_GOAL    1200
#define BOOST_GOAL_MS  900
#define RISE_GOAL      900
#define LOCK_GOAL_MS   600
#define WELCOME_MS     7000
#define GOOD_MS        1600        /* "GOOD" before the next lesson */
#define GIVE_UP_MS     60000       /* a lesson moves on by itself */
#define GIVE_UP_SAY_MS 30000       /* ... and says so from here */

static struct {
    int on;
    int lesson;
    int lesson_ms;                 /* time in this lesson */
    int good_ms;                   /* > 0: done, showing GOOD for this long more */
    int skipped;                   /* the lesson ran out of time (MOVING ON) */
    int64_t progress, goal;        /* the lesson's measure */
    int32_t x, y, z;               /* last frame's place (1/64 units) */
    uint16_t yaw;
    int32_t floor_y;               /* the start's height (y down) */
    int was_drained;
    int ammo_sum;
    int current;
    int flags_up;                  /* lesson flags raised (bit n-1 = "lesson<n>") */
    int targets_down;
    int has_blade, guns, no_jump, no_drain;
    int done;                      /* lessons passed (not timed out) */
} T;

int tutorial_on(void) { return T.on; }

void tutorial_start(void) {
    SDL_zero(T);
    T.on = 1;
    T.lesson = L_WELCOME;
    T.floor_y = INT32_MIN;
}

void tutorial_stop(void) {
    if (T.on) SDL_Log("training: stopped at lesson %d (%d passed)", T.lesson, T.done);
    T.on = 0;
}

static int lesson_applies(int l) {
    switch (l) {
    case L_ENERGY: return !T.no_drain;
    case L_SWITCH: return T.guns > 1;
    case L_BLADE: return T.has_blade;
    case L_RISE: return 1;
    default: return 1;
    }
}

static void raise_flag(acr_gen1_battle *b, int n) {
    if (T.flags_up & (1 << (n - 1))) return;
    char name[16];
    SDL_snprintf(name, sizeof name, "lesson%d", n);
    const int ok = acr_gen1_mspec_set_flag(b, name);
    T.flags_up |= 1 << (n - 1);
    SDL_Log("training: flag %s %s", name, ok ? "raised" : "(the mission file has no such trigger)");
}

static void enter(acr_gen1_battle *b, int l) {
    while (l < L_COUNT && !lesson_applies(l)) ++l;
    T.lesson = l;
    T.lesson_ms = 0;
    T.good_ms = 0;
    T.skipped = 0;
    T.progress = 0;
    T.goal = 1;
    switch (l) {
    case L_WALK: T.goal = WALK_GOAL; break;
    case L_TURN: T.goal = TURN_GOAL; break;
    case L_STRAFE: T.goal = STRAFE_GOAL; break;
    case L_BOOST: T.goal = BOOST_GOAL_MS; break;
    case L_RISE: T.goal = RISE_GOAL; break;
    case L_LOCK: T.goal = LOCK_GOAL_MS; raise_flag(b, 1); break;   /* the targets come in */
    case L_LIVE: raise_flag(b, 2); break;                          /* the MTs come in */
    default: break;
    }
    SDL_Log("training: lesson %d", l);
}

static void passed(void) {
    if (T.good_ms > 0) return;
    T.good_ms = GOOD_MS;
    ++T.done;
    SDL_Log("training: lesson %d done in %d ms", T.lesson, T.lesson_ms);
    sfx_ui(SFX_UI_OK);
}

void tutorial_frame(acr_gen1_battle *b, int fighter, int frame_ms) {
    if (!T.on || !b || fighter < 0 || fighter >= acr_gen1_battle_fighters(b)) return;
    const acr_gen1_fighter *f = &b->f[fighter];
    const acr_gen1_ac *ac = &f->ac;
    if (frame_ms < 0) frame_ms = 0;
    if (frame_ms > 200) frame_ms = 200;
    if (T.floor_y == INT32_MIN) {   /* the first frame: what this AC has */
        T.floor_y = ac->y;
        T.x = ac->x; T.y = ac->y; T.z = ac->z; T.yaw = ac->yaw;
        T.guns = 0; T.has_blade = 0;
        for (int k = 0; k < f->weapons; ++k) {
            if (f->weapon[k].kind == ACR_GEN1_BLADE) T.has_blade = 1;
            else ++T.guns;
        }
        T.no_jump = f->def && f->def->no_jump;
        T.no_drain = f->def && (f->def->no_overdrain || f->def->full_energy);
        T.current = f->current;
        for (int k = 0; k < f->weapons; ++k) T.ammo_sum += f->ammo[k];
        SDL_Log("training: %d guns, blade %d, no jump %d", T.guns, T.has_blade, T.no_jump);
        const char *at = SDL_getenv("ACR_TRAINING_AT");   /* test aid: start at lesson n */
        if (at && SDL_atoi(at) > 0 && SDL_atoi(at) < L_COUNT) {
            if (SDL_atoi(at) > L_LOCK) raise_flag(b, 1);
            enter(b, SDL_atoi(at));
        }
    }
    /* this frame's moves */
    const int64_t dx = (int64_t)(ac->x - T.x) / 64, dz = (int64_t)(ac->z - T.z) / 64;
    const int64_t step = (int64_t)SDL_sqrt((double)(dx * dx + dz * dz));
    int dyaw = (int)((ac->yaw - T.yaw) & 4095);
    if (dyaw > 2048) dyaw = 4096 - dyaw;
    const int32_t s = acr_gen1_sin(ac->yaw), c = acr_gen1_cos(ac->yaw);   /* forward = (sin, cos) */
    const int64_t side = (dx * c - dz * s) / 4096;
    T.x = ac->x; T.y = ac->y; T.z = ac->z; T.yaw = ac->yaw;
    const int rose = (int)((T.floor_y - ac->y) / 64);
    int ammo = 0;
    for (int k = 0; k < f->weapons; ++k) ammo += f->ammo[k];
    const int fired = ammo < T.ammo_sum;
    T.ammo_sum = ammo;
    const int switched = f->current != T.current;
    T.current = f->current;
    int down = 0;
    for (int u = 0; u < b->units; ++u)
        if (b->unit[u].record >= 50 && b->unit[u].record < 53 && b->unit[u].down) ++down;
    const int new_down = down > T.targets_down;
    T.targets_down = down;

    if (step > 600) return;   /* put somewhere (a respawn, the start): not a move */

    T.lesson_ms += frame_ms;
    if (T.good_ms > 0) {
        T.good_ms -= frame_ms;
        if (T.good_ms <= 0) enter(b, T.lesson + 1);
        return;
    }
    switch (T.lesson) {
    case L_WELCOME: if (T.lesson_ms >= WELCOME_MS) { T.good_ms = 1; } break;
    case L_WALK: T.progress += step; break;
    case L_TURN: T.progress += dyaw; break;
    case L_STRAFE: T.progress += side < 0 ? -side : side; break;
    case L_BOOST:
        if ((ac->gb != ACR_GEN1_GB_NONE && ac->state == ACR_GEN1_GROUND) || (T.no_jump && ac->state == ACR_GEN1_AIR))
            T.progress += frame_ms;
        break;
    case L_RISE: if (rose > T.progress) T.progress = rose; break;
    case L_ENERGY:
        if (ac->drained) T.was_drained = 1;
        T.progress = T.was_drained ? (ac->drained ? 1 : 2) : 0;
        T.goal = 2;
        break;
    case L_LOCK:
        if (f->locked || f->locks) T.progress += frame_ms;
        else if (T.progress > 0) T.progress -= frame_ms / 2;
        break;
    case L_FIRE: if (new_down || (fired && T.lesson_ms > 20000)) T.progress = T.goal; break;
    case L_SWITCH: if (switched) T.progress = T.goal; break;
    case L_BLADE: if (f->swing) T.progress = T.goal; break;
    case L_LIVE: default: return;   /* the mission's own end closes it */
    }
    if (T.progress >= T.goal && T.lesson != L_WELCOME) passed();
    else if (T.lesson != L_WELCOME && T.lesson_ms >= GIVE_UP_MS) {
        T.skipped = 1;
        T.good_ms = GOOD_MS;
        SDL_Log("training: lesson %d moved on by itself", T.lesson);
    }
}

/* ---- words ---- */

static int pad(void) { return controls_last_device() == CONTROLS_DEV_PAD; }
static int dual(void) { return controls_dual_analog(0); }

/* The lesson's title, body (\n between lines) and the buttons line. */
static void words(int l, const char **title, char *body, size_t bn, char *keys, size_t kn) {
    *title = "";
    body[0] = keys[0] = 0;
    const int p = pad(), d = dual();
    switch (l) {
    case L_WELCOME:
        *title = "TRAINING";
        SDL_snprintf(body, bn, "WELCOME, RAVEN. THIS RUN TEACHES THE BASICS:\n"
                               "MOVING, BOOSTING, ENERGY, LOCKING ON AND\n"
                               "FIGHTING. FOLLOW THE ORDERS IN THIS BOX.");
        SDL_snprintf(keys, kn, p ? "START: PAUSE / LEAVE TRAINING" : "ESC: PAUSE / LEAVE TRAINING");
        break;
    case L_WALK:
        *title = "1  WALK";
        SDL_snprintf(body, bn, "WALK AWAY FROM THE START.\nLEGS DECIDE HOW FAST YOU WALK.");
        if (!p) SDL_snprintf(keys, kn, "%s: FORWARD   %s: BACK", controls_key_label(CK_FORWARD), controls_key_label(CK_BACKWARD));
        else SDL_snprintf(keys, kn, d ? "LEFT STICK: WALK" : "LEFT STICK / D-PAD UP AND DOWN: WALK");
        break;
    case L_TURN:
        *title = "2  TURN";
        SDL_snprintf(body, bn, "TURN ALL THE WAY ROUND ONCE.\nTHE SIGHT TURNS WITH THE AC.");
        if (!p) SDL_snprintf(keys, kn, controls_mouse_aim() ? "MOUSE LEFT / RIGHT (OR %s, %s)" : "%s / %s: TURN",
                             controls_key_label(CK_TURN_L), controls_key_label(CK_TURN_R));
        else SDL_snprintf(keys, kn, d ? "RIGHT STICK: TURN (UP / DOWN TILTS THE VIEW)" : "LEFT STICK / D-PAD LEFT AND RIGHT: TURN");
        break;
    case L_STRAFE:
        *title = "3  STRAFE";
        SDL_snprintf(body, bn, "STEP SIDEWAYS WHILE FACING AHEAD.\nSTRAFING KEEPS THE ENEMY IN YOUR SIGHT.");
        if (!p) SDL_snprintf(keys, kn, "%s / %s: STRAFE", controls_key_label(CK_STRAFE_L), controls_key_label(CK_STRAFE_R));
        else if (d) SDL_snprintf(keys, kn, "LEFT STICK LEFT / RIGHT: STRAFE");
        else SDL_snprintf(keys, kn, "%s / %s: STRAFE", controls_pad_label(0, CT_STRAFE_L), controls_pad_label(0, CT_STRAFE_R));
        break;
    case L_BOOST:
        *title = "4  BOOST";
        SDL_snprintf(body, bn, T.no_jump ? "HOLD BOOST: YOUR LEGS FLY STRAIGHT UP\nAND ALONG. BOOSTING USES ENERGY."
                                         : "HOLD BOOST WHILE MOVING TO DASH ALONG\nTHE GROUND. BOOSTING USES ENERGY.");
        SDL_snprintf(keys, kn, "HOLD %s + A DIRECTION", p ? controls_pad_label(0, CT_BOOST) : controls_key_label(CK_BOOST));
        break;
    case L_RISE:
        *title = "5  JUMP AND RISE";
        SDL_snprintf(body, bn, "LET GO OF BOOST, THEN PRESS AND HOLD IT\nTO JUMP AND KEEP RISING. GET HIGH UP.");
        SDL_snprintf(keys, kn, "TAP, THEN HOLD %s", p ? controls_pad_label(0, CT_BOOST) : controls_key_label(CK_BOOST));
        break;
    case L_ENERGY:
        *title = "6  ENERGY";
        SDL_snprintf(body, bn, "THE ENERGY BAR FEEDS BOOST AND ENERGY\n"
                               "WEAPONS. HOLD BOOST UNTIL IT RUNS DRY: YOU\n"
                               "CAN'T BOOST AGAIN UNTIL IT IS FULL. LAND, WAIT.");
        SDL_snprintf(keys, kn, "HOLD %s, THEN LET GO", p ? controls_pad_label(0, CT_BOOST) : controls_key_label(CK_BOOST));
        break;
    case L_LOCK:
        *title = "7  LOCK ON";
        SDL_snprintf(body, bn, "TARGETS AHEAD. TURN TO FACE ONE AND KEEP\n"
                               "IT IN THE SIGHT BOX UNTIL THE MARK LOCKS.\n"
                               "THE FCS DECIDES HOW FAR AND HOW FAST.");
        if (!p) SDL_snprintf(keys, kn, "AIM: MOUSE.  NEXT TARGET: %s", controls_key_label(CK_TARGET));
        else SDL_snprintf(keys, kn, d ? "AIM WITH THE RIGHT STICK.  SELECT: NEXT TARGET" : "AIM BY TURNING.  SELECT: NEXT TARGET");
        break;
    case L_FIRE:
        *title = "8  FIRE";
        SDL_snprintf(body, bn, "LOCKED SHOTS LEAD THE TARGET. DESTROY ONE.\n"
                               "AMMO IS ON THE HUD AND COSTS CREDITS IN\n"
                               "MISSIONS (NOT HERE).");
        SDL_snprintf(keys, kn, "%s: FIRE", p ? controls_pad_label(0, CT_FIRE) : controls_key_label(CK_FIRE));
        break;
    case L_SWITCH:
        *title = "9  SWITCH WEAPON";
        SDL_snprintf(body, bn, "CHANGE TO YOUR NEXT WEAPON. AN EMPTY ONE\nCAN'T BE PICKED AGAIN ONCE YOU LEAVE IT.");
        SDL_snprintf(keys, kn, "%s: SWITCH WEAPON", p ? controls_pad_label(0, CT_SWITCH) : controls_key_label(CK_SWITCH));
        break;
    case L_BLADE:
        *title = "10  BLADE";
        SDL_snprintf(body, bn, "THE ARM BLADE HITS HARD UP CLOSE AND\nNEEDS NO AMMO. SWING IT ONCE.");
        SDL_snprintf(keys, kn, "%s: SWING", p ? controls_pad_label(0, CT_BLADE) : controls_key_label(CK_BLADE));
        break;
    case L_LIVE:
        *title = "LIVE FIRE";
        SDL_snprintf(body, bn, "THREE MTS ARE COMING AND THEY SHOOT BACK.\n"
                               "DESTROY THEM. KEEP MOVING AND BOOST\n"
                               "SIDEWAYS TO DODGE. WATCH YOUR AP.");
        SDL_snprintf(keys, kn, "NEXT: GARAGE > ASSEMBLY TO CHANGE PARTS");
        break;
    default: break;
    }
}

static void text_lines(float x, float y, const char *s, float size, float gap, uint8_t r, uint8_t g, uint8_t bl) {
    char line[96];
    while (*s) {
        size_t n = 0;
        while (s[n] && s[n] != '\n' && n + 1 < sizeof line) { line[n] = s[n]; ++n; }
        line[n] = 0;
        acr_hud_text_size(x, y, line, size, r, g, bl, 255);
        y += gap;
        s += n;
        if (*s == '\n') ++s;
    }
}

void tutorial_draw(float hud_w) {
    if (!T.on || T.lesson >= L_COUNT) return;
    const char *title;
    char body[256], keys[128];
    words(T.lesson, &title, body, sizeof body, keys, sizeof keys);
    /* Low in the middle, under the sight and over the radio's line; sized
     * for a 4:3 picture at 480 lines (10-unit letters). */
    const float w = 460, h = 96, x = hud_w * 0.5f - w * 0.5f, y = 278;
    acr_hud_rect(x, y, w, h, 0x10, 0x14, 0x18, 190, 1);
    acr_hud_rect(x, y, w, h, 0x8d, 0x9a, 0xa3, 230, 0);
    acr_hud_rect(x, y, w, 18, 0xd8, 0x32, 0x2a, 160, 1);
    acr_hud_text_size(x + 10, y + 4, title, 10, 0xff, 0xec, 0xc8, 255);
    if (T.good_ms > 0 && T.lesson != L_WELCOME) {
        const char *g = T.skipped ? "MOVING ON." : "GOOD.";
        acr_hud_text_size(x + w - 10 - (float)SDL_strlen(g) * 10.0f, y + 4, g, 10, 0x8c, 0xe0, 0x9a, 255);
    } else if (T.lesson != L_WELCOME && T.lesson != L_LIVE && T.lesson_ms >= GIVE_UP_SAY_MS) {
        char t[32];
        SDL_snprintf(t, sizeof t, "NEXT IN %d", (GIVE_UP_MS - T.lesson_ms + 999) / 1000);
        acr_hud_text_size(x + w - 10 - (float)SDL_strlen(t) * 8.0f, y + 5, t, 8, 0xc9, 0xc2, 0xb2, 255);
    }
    text_lines(x + 10, y + 26, body, 10, 14, UI_WHITE);
    acr_hud_text_size(x + 10, y + h - 16, keys, 10, 0xff, 0xd2, 0x7a, 255);
    /* the measure, as a bar under the title */
    if (T.lesson != L_WELCOME && T.lesson != L_LIVE && T.goal > 1) {
        const float fr = T.good_ms > 0 && !T.skipped ? 1.0f : (float)SDL_clamp(T.progress, 0, T.goal) / (float)T.goal;
        acr_hud_rect(x, y + 18, w * fr, 3, 0x8c, 0xe0, 0x9a, 230, 1);
    }
}

/* ================= first-time tips ================= */

static const char *const k_tip_title[TIP_COUNT] = { "WELCOME, RAVEN", "ASSEMBLY", "PARTS SHOP", "MISSIONS", "ARENA",
                                                    "TRAINING DONE" };
static const char *const k_tip_text[TIP_COUNT] = {
    "NEW HERE? MISSION > TRAINING TEACHES THE\n"
    "CONTROLS IN A FEW MINUTES.\n"
    "LEFT / RIGHT PICKS A COLUMN, UP / DOWN AN\n"
    "ENTRY. SYSTEM > CONTROLS CHANGES BUTTONS.",
    "PICK A SLOT, THEN A PART. WATCH THE WEIGHT\n"
    "AND ENERGY LIMITS: AN OVERWEIGHT AC CAN'T\n"
    "SORTIE. Y SHOWS A PART'S SPECS, X SAVES\n"
    "WHOLE BUILDS. AC TEST TRIES THE RESULT.",
    "BUY PARTS WITH CREDITS FROM MISSIONS AND\n"
    "ARENA WINS. YOU OWN ONE OF EACH (TWO\n"
    "SHOULDER WEAPONS). SELLING GIVES SOME\n"
    "CREDITS BACK.",
    "EACH CLIENT OFFERS A FEW JOBS AT A TIME.\n"
    "READ THE BRIEFING: IT SAYS WHAT WINS.\n"
    "THE REPORT AFTER TAKES AMMO AND REPAIRS\n"
    "OUT OF THE REWARD.",
    "BEAT THE RANK ABOVE YOU TO TAKE ITS PLACE.\n"
    "PRIZE MONEY COMES ON THE FIRST WIN OVER\n"
    "EACH PILOT. NO TIME LIMIT: FIGHT TO THE END.",
    "NEXT: GARAGE > ASSEMBLY TO TRY OTHER PARTS,\n"
    "MISSION SELECT FOR PAID JOBS, AND THE ARENA\n"
    "TO CLIMB THE RANKS. TRAINING STAYS UNDER\n"
    "MISSION WHENEVER YOU WANT IT.",
};

static struct {
    int loaded;
    unsigned seen;      /* bit per TIP_* */
    int off;            /* B on a tip: no more */
    int open;           /* TIP_* + 1 up now, 0 none */
} G;

static void tips_path(char *out, size_t n) {
    const char *env = SDL_getenv("ACR_TIPS");
    if (env && env[0]) { SDL_strlcpy(out, env, n); return; }
    char *pref = acr_pref_path();
    SDL_snprintf(out, n, "%stips.txt", pref ? pref : "");
    SDL_free(pref);
}

static void tips_load(void) {
    if (G.loaded) return;
    G.loaded = 1;
    char path[1024];
    tips_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    if (!t) return;
    const char *s = SDL_strstr(t, "seen = ");
    if (s) G.seen = (unsigned)SDL_strtoul(s + 7, NULL, 10);
    const char *o = SDL_strstr(t, "off = ");
    if (o) G.off = SDL_atoi(o + 6) != 0;
    SDL_free(t);
}

static void tips_save(void) {
    char path[1024], text[96];
    tips_path(path, sizeof path);
    const int n = SDL_snprintf(text, sizeof text, "# first-time tips (docs/TRAINING.md)\nseen = %u\noff = %d\n", G.seen, G.off);
    if (!acr_save_file(path, text, (size_t)n)) SDL_Log("tips: can't write %s: %s", path, SDL_GetError());
}

void tips_want(int id) {
    if (id < 0 || id >= TIP_COUNT) return;
    tips_load();
    if (G.open || G.off || (G.seen & (1u << id))) return;
    if (SDL_getenv("ACR_NO_TIPS")) return;   /* test runs: key scripts written before the tips */
    G.open = id + 1;
}

int tips_open(void) { return G.open != 0; }

int tips_input(garage_action a) {
    if (!G.open) return 0;
    if (a == GA_OK || a == GA_CANCEL) {
        G.seen |= 1u << (G.open - 1);
        if (a == GA_CANCEL) G.off = 1;
        G.open = 0;
        tips_save();
        sfx_ui(a == GA_OK ? SFX_UI_OK : SFX_UI_BACK);
    }
    return a != GA_NONE;   /* everything else waits for it */
}

void tips_draw(float hud_w) {
    if (!G.open) return;
    const int id = G.open - 1;
    const float w = 480, h = 168, x = hud_w * 0.5f - w * 0.5f, y = 150;
    acr_hud_rect(0, 0, hud_w, 480, 0, 0, 0, 120, 1);
    ui_popup(x, y, w, h);
    acr_hud_rect(x, y, w, 22, 0xd8, 0x32, 0x2a, 150, 1);
    acr_hud_text_size(x + 12, y + 5, "TIP", 11, 0xff, 0xd2, 0x7a, 255);
    acr_hud_text_size(x + 12 + 5 * 11, y + 5, k_tip_title[id], 11, 0xff, 0xec, 0xc8, 255);
    text_lines(x + 12, y + 34, k_tip_text[id], 10, 15, UI_WHITE);
    const int p = controls_last_device() == CONTROLS_DEV_PAD;
    const char *hint = p ? "A: GOT IT     B: NO MORE TIPS" : "ENTER: GOT IT     ESC: NO MORE TIPS";
    acr_hud_text_size(x + w * 0.5f - (float)SDL_strlen(hint) * 5.0f, y + h - 22, hint, 10, UI_HILITE, 255);
}
