#include "controls.h"
#include "mouse_aim.h"
#include "pref_path.h"
#include "ui_style.h"

#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define BAD UI_BAD

static const char *const k_action[CT_COUNT] = {
    "BOOST", "FIRE", "SWITCH WEAPON", "BLADE", "STRAFE LEFT", "STRAFE RIGHT", "TILT VIEW UP", "TILT VIEW DOWN",
};
static const char *const k_key[CT_COUNT] = {
    "boost", "fire", "switch", "blade", "strafe_left", "strafe_right", "look_up", "look_down",
};
/* Two pad layouts, one per stick scheme (CLASSIC, DUAL ANALOG): each
 * player uses the one for their own scheme.
 * CLASSIC, the test build's own (README): A boost, X fire, Y switch, B
 * blade, LB / RB strafe, L2 / R2 tilt.
 * DUAL ANALOG (owner, 2026-11-30): L1 weapon change, L2 boost, R1 blade,
 * R2 shoot; strafing and the tilt are on the sticks, so those rows start
 * unbound (CT_NONE) and can be given a button. R3 levels the sight. */
static const int k_default[2][CT_COUNT] = {
    { SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST,
      SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, CT_LEFT_TRIGGER, CT_RIGHT_TRIGGER },
    { CT_LEFT_TRIGGER, CT_RIGHT_TRIGGER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
      CT_NONE, CT_NONE, CT_NONE, CT_NONE },
};
static int g_bind[2][CT_COUNT] = {
    { SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST,
      SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, CT_LEFT_TRIGGER, CT_RIGHT_TRIGGER },
    { CT_LEFT_TRIGGER, CT_RIGHT_TRIGGER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER,
      CT_NONE, CT_NONE, CT_NONE, CT_NONE },
};
/* The file keys of the Dual Analog layout ("dual_" + the classic key). */
#define DUAL_PREFIX "dual_"

#define TRIGGER_ON 8000

/* Stick scheme per player slot: 0 classic, 1 Dual Analog. */
static int g_dual[2];

int controls_dual_analog(int slot) { return g_dual[slot & 1]; }
void controls_set_dual_analog(int slot, int on) { g_dual[slot & 1] = on ? 1 : 0; }

/* ---- keyboard ---- */

static const char *const k_key_action[CK_COUNT] = {
    "FORWARD", "BACK", "TURN LEFT", "TURN RIGHT", "STRAFE LEFT", "STRAFE RIGHT", "BOOST", "FIRE",
    "SWITCH WEAPON", "BLADE", "SWITCH TARGET", "TILT VIEW UP", "TILT VIEW DOWN",
};
static const char *const k_key_key[CK_COUNT] = {
    "key_forward", "key_back", "key_turn_left", "key_turn_right", "key_strafe_left", "key_strafe_right",
    "key_boost", "key_fire", "key_switch", "key_blade", "key_target", "key_look_up", "key_look_down",
};
/* The keyboard layout (owner, 2026-12-07: WASD moves, the mouse looks):
 * W / S walk, A / D strafe, Q / E turn, Space boost, F fire, Tab switch
 * weapon, V blade, X switch target, Page Up / Down tilt. Before layout 2
 * A / D turned and Q / E strafed (controls_load moves such a file over). */
static const int k_key_default[CK_COUNT] = {
    SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_A, SDL_SCANCODE_D,
    SDL_SCANCODE_SPACE, SDL_SCANCODE_F, SDL_SCANCODE_TAB, SDL_SCANCODE_V, SDL_SCANCODE_X,
    SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN,
};
static int g_key[CK_COUNT] = {
    SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_A, SDL_SCANCODE_D,
    SDL_SCANCODE_SPACE, SDL_SCANCODE_F, SDL_SCANCODE_TAB, SDL_SCANCODE_V, SDL_SCANCODE_X,
    SDL_SCANCODE_PAGEUP, SDL_SCANCODE_PAGEDOWN,
};
/* Mouse buttons per keyboard action (CM_*): left fires, right swings the
 * blade, the wheel switches weapon, the middle button switches target. */
static const int k_mouse_default[CK_COUNT] = {
    [CK_FIRE] = SDL_BUTTON_LEFT, [CK_BLADE] = SDL_BUTTON_RIGHT, [CK_SWITCH] = CM_WHEEL, [CK_TARGET] = SDL_BUTTON_MIDDLE,
};
static int g_mouse[CK_COUNT] = {
    [CK_FIRE] = SDL_BUTTON_LEFT, [CK_BLADE] = SDL_BUTTON_RIGHT, [CK_SWITCH] = CM_WHEEL, [CK_TARGET] = SDL_BUTTON_MIDDLE,
};
/* MOUSE AIM on / off, MOUSE SPEED 1-10, MOUSE Y normal / inverted. */
static int g_mouse_aim = 1, g_mouse_speed = MOUSE_AIM_SPEED_DEFAULT, g_mouse_invert;
/* ---- menus (MENUS tab, 2026-12-17, docs/ACCESSIBILITY.md) ----
 * The six menu actions on the pad and the keyboard. Fixed whatever the
 * mapping, so no one can lock themselves out: the d-pad, sticks and arrow
 * keys move, Enter is OK and Esc is BACK. */
static const char *const k_menu_action[CMN_COUNT] = { "OK", "BACK", "PREVIOUS TAB", "NEXT TAB", "INFO / SPECS", "EXTRA" };
static const char *const k_menu_file[CMN_COUNT] = { "ok", "back", "prev_tab", "next_tab", "info", "extra" };
static const garage_action k_menu_ga[CMN_COUNT] = { GA_OK, GA_CANCEL, GA_PREV_TAB, GA_NEXT_TAB, GA_INFO, GA_EXTRA };
static const int k_menu_pad_default[CMN_COUNT] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
};
static const int k_menu_key_default[CMN_COUNT] = {
    SDL_SCANCODE_SPACE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_TAB, SDL_SCANCODE_F,
};
static int g_menu_pad[CMN_COUNT] = {
    SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
};
static int g_menu_key[CMN_COUNT] = {
    SDL_SCANCODE_SPACE, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_TAB, SDL_SCANCODE_F,
};

garage_action controls_menu_pad(int button) {
    for (int a = 0; a < CMN_COUNT; ++a)
        if (g_menu_pad[a] == button) return k_menu_ga[a];
    return GA_NONE;
}

garage_action controls_menu_key(int scancode) {
    if (scancode == SDL_SCANCODE_RETURN || scancode == SDL_SCANCODE_KP_ENTER) return GA_OK;
    if (scancode == SDL_SCANCODE_ESCAPE) return GA_CANCEL;
    for (int a = 0; a < CMN_COUNT; ++a)
        if (g_menu_key[a] == scancode) return k_menu_ga[a];
    return GA_NONE;
}

/* The wheel only makes presses: it can't be held. */
static int press_action(int a) { return a == CK_SWITCH || a == CK_BLADE || a == CK_TARGET; }

/* The arrow keys move and turn whatever the mapping. */
static const int k_key_fixed[CK_COUNT] = {
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
};

/* Keys that keep their jobs: the arrows, menus and leaving (Esc, Enter,
 * Backspace), the F and number keys and the test build's letter keys. */
static int key_bindable(int sc) {
    if (sc <= SDL_SCANCODE_UNKNOWN || sc >= SDL_SCANCODE_COUNT) return 0;
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return 0;
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_0) return 0;
    switch (sc) {
    case SDL_SCANCODE_UP: case SDL_SCANCODE_DOWN: case SDL_SCANCODE_LEFT: case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_ESCAPE: case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: case SDL_SCANCODE_BACKSPACE:
    case SDL_SCANCODE_DELETE:   /* clears a row's mouse button on the CONTROLS page */
    case SDL_SCANCODE_R: case SDL_SCANCODE_T: case SDL_SCANCODE_B: case SDL_SCANCODE_G:
    case SDL_SCANCODE_C: case SDL_SCANCODE_L: case SDL_SCANCODE_H:
        return 0;
    default:
        return SDL_GetScancodeName((SDL_Scancode)sc)[0] != 0;
    }
}

static const char *key_name(int sc) {
    static char buf[32];
    const char *n = SDL_GetScancodeName((SDL_Scancode)sc);
    size_t i = 0;
    for (; n[i] && i + 1 < sizeof buf; ++i) buf[i] = (char)SDL_toupper((unsigned char)n[i]);
    buf[i] = 0;
    return buf[0] ? buf : "?";
}

/* ---- the mouse ---- */

/* Android plays by touch, which SDL also reports as a mouse: no mouse there. */
#ifdef SDL_PLATFORM_ANDROID
#define MOUSE_ON 0
#else
#define MOUSE_ON 1
#endif

static unsigned g_mouse_down;   /* buttons held (bit = SDL button), real mice only */
static int g_grabbed;
static SDL_Window *g_grab_win;
static mouse_aim g_aim;

static int real_mouse(SDL_MouseID which) { return MOUSE_ON && which != SDL_TOUCH_MOUSEID && which != SDL_PEN_MOUSEID; }

static const char *mouse_name(int code) {
    switch (code) {
    case SDL_BUTTON_LEFT: return "MOUSE LEFT";
    case SDL_BUTTON_MIDDLE: return "MOUSE MIDDLE";
    case SDL_BUTTON_RIGHT: return "MOUSE RIGHT";
    case SDL_BUTTON_X1: return "MOUSE 4";
    case SDL_BUTTON_X2: return "MOUSE 5";
    case CM_WHEEL: return "WHEEL";
    default: return "";
    }
}

/* The device player 1 last pressed something on (training prompts). */
static int g_last_device = -1;
int controls_last_device(void) {
    if (g_last_device >= 0) return g_last_device;
    int n = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&n);
    SDL_free(ids);
    return n > 0 || !MOUSE_ON ? CONTROLS_DEV_PAD : CONTROLS_DEV_KEYS;
}

void controls_mouse_event(const SDL_Event *e) {
    if ((e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) ||
        (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && real_mouse(e->button.which)) ||
        (e->type == SDL_EVENT_MOUSE_WHEEL && real_mouse(e->wheel.which)))
        g_last_device = CONTROLS_DEV_KEYS;
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
        (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e->gaxis.value > 16000 || e->gaxis.value < -16000)))
        g_last_device = CONTROLS_DEV_PAD;
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && real_mouse(e->button.which) && e->button.button < 32)
        g_mouse_down |= 1u << e->button.button;
    if (e->type == SDL_EVENT_MOUSE_BUTTON_UP && e->button.button < 32) g_mouse_down &= ~(1u << e->button.button);
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST) { g_mouse_down = 0; mouse_aim_clear(&g_aim); }
    if (e->type == SDL_EVENT_MOUSE_MOTION && g_grabbed && real_mouse(e->motion.which))
        mouse_aim_add(&g_aim, e->motion.xrel, e->motion.yrel, g_mouse_speed, g_mouse_invert);
}

void controls_mouse_grab(SDL_Window *w, int on) {
    on = on && w && MOUSE_ON && g_mouse_aim && (SDL_GetWindowFlags(w) & SDL_WINDOW_INPUT_FOCUS);
    if (on == g_grabbed && (!on || w == g_grab_win)) return;
    if (g_grabbed && g_grab_win) SDL_SetWindowRelativeMouseMode(g_grab_win, false);
    if (on) SDL_SetWindowRelativeMouseMode(w, true);
    g_grabbed = on;
    g_grab_win = on ? w : NULL;
    mouse_aim_clear(&g_aim);
}

void controls_mouse_take(float dt, int8_t *rx, int8_t *ry) {
    *rx = *ry = 0;
    if (g_grabbed) mouse_aim_take(&g_aim, dt, rx, ry);
}

int controls_mouse_aim(void) { return g_mouse_aim; }

int controls_key_held(int action) {
    if (action < 0 || action >= CK_COUNT) return 0;
    const bool *k = SDL_GetKeyboardState(NULL);
    const int m = g_mouse[action];
    if (m > CM_NONE && m < CM_WHEEL && (g_mouse_down >> m & 1)) return 1;
    return k[g_key[action]] || (k_key_fixed[action] && k[k_key_fixed[action]]);
}

int controls_key_pressed(const SDL_Event *e, int action) {
    if (action < 0 || action >= CK_COUNT) return 0;
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
        return real_mouse(e->button.which) && g_mouse[action] != CM_NONE && e->button.button == g_mouse[action];
    if (e->type == SDL_EVENT_MOUSE_WHEEL)
        return real_mouse(e->wheel.which) && g_mouse[action] == CM_WHEEL && (e->wheel.integer_y || e->wheel.y != 0.0f);
    if (e->type != SDL_EVENT_KEY_DOWN || e->key.repeat) return 0;
    return (int)e->key.scancode == g_key[action];
}

static const char *input_name(int code) {
    switch (code) {
    case CT_NONE: return "-- (STICK)";
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A / CROSS";
    case SDL_GAMEPAD_BUTTON_EAST: return "B / CIRCLE";
    case SDL_GAMEPAD_BUTTON_WEST: return "X / SQUARE";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y / TRIANGLE";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB / L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB / R1";
    case CT_LEFT_TRIGGER: return "LT / L2";
    case CT_RIGHT_TRIGGER: return "RT / R2";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3 (LEFT STICK)";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3 (RIGHT STICK)";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "GUIDE";
    case SDL_GAMEPAD_BUTTON_MISC1: return "MISC / SHARE";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1: return "PADDLE R1";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1: return "PADDLE L1";
    case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2: return "PADDLE R2";
    case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2: return "PADDLE L2";
    case SDL_GAMEPAD_BUTTON_TOUCHPAD: return "TOUCHPAD";
    default: return "?";
    }
}

const char *controls_pad_label(int slot, int action) {
    if (action < 0 || action >= CT_COUNT) return "?";
    return input_name(g_bind[g_dual[slot & 1]][action]);
}

const char *controls_key_label(int action) {
    static char buf[2][48];
    static int turn;
    if (action < 0 || action >= CK_COUNT) return "?";
    char *b = buf[turn ^= 1];
    const char *k = key_name(g_key[action]);
    const char *m = MOUSE_ON && g_mouse[action] ? mouse_name(g_mouse[action]) : "";
    if (m[0]) SDL_snprintf(b, sizeof buf[0], "%s / %s", k, m);
    else SDL_snprintf(b, sizeof buf[0], "%s", k);
    return b;
}

/* Start, Back and the d-pad keep their jobs (menus, reset, moving). */
static int bindable(int code) {
    if (code == CT_LEFT_TRIGGER || code == CT_RIGHT_TRIGGER) return 1;
    if (code < 0 || code >= SDL_GAMEPAD_BUTTON_COUNT) return 0;
    return code != SDL_GAMEPAD_BUTTON_START && code != SDL_GAMEPAD_BUTTON_BACK &&
           code != SDL_GAMEPAD_BUTTON_DPAD_UP && code != SDL_GAMEPAD_BUTTON_DPAD_DOWN &&
           code != SDL_GAMEPAD_BUTTON_DPAD_LEFT && code != SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
}

/* Menus: any key the fight keys may take, and Backspace / Delete too. */
static int menu_key_bindable(int sc) {
    return key_bindable(sc) || sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE;
}

/* Menus: any button but Start, Back and the d-pad (triggers aren't menu buttons). */
static int menu_pad_bindable(int code) {
    return code >= 0 && code < SDL_GAMEPAD_BUTTON_COUNT && bindable(code);
}

/* ---- file ---- */

static void file_path(char *out, size_t size) {
    const char *env = SDL_getenv("ACR_CONTROLS");
    if (env && env[0]) { SDL_strlcpy(out, env, size); return; }
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%scontrols.toml", pref ? pref : "");
    SDL_free(pref);
}

void controls_defaults(void) {
    memcpy(g_bind, k_default, sizeof g_bind);
    memcpy(g_key, k_key_default, sizeof g_key);
    memcpy(g_mouse, k_mouse_default, sizeof g_mouse);
    memcpy(g_menu_pad, k_menu_pad_default, sizeof g_menu_pad);
    memcpy(g_menu_key, k_menu_key_default, sizeof g_menu_key);
    g_mouse_aim = 1;
    g_mouse_speed = MOUSE_AIM_SPEED_DEFAULT;
    g_mouse_invert = 0;
}

/* The number after "key =" at the start of a line, or `fallback`. */
static int file_value(const char *t, const char *key, int fallback) {
    const size_t n = SDL_strlen(key);
    for (const char *p = t; p && *p; ) {
        if (!SDL_strncmp(p, key, n) && (p[n] == ' ' || p[n] == '=')) {
            const char *v = p + n;
            while (*v == ' ' || *v == '=') ++v;
            return SDL_atoi(v);
        }
        p = SDL_strchr(p, '\n');
        if (p) ++p;
    }
    return fallback;
}

void controls_load(void) {
    char path[1200];
    file_path(path, sizeof path);
    char *t = SDL_LoadFile(path, NULL);
    if (!t) return;
    for (int a = 0; a < CT_COUNT; ++a) {
        const int code = file_value(t, k_key[a], -1);
        if (bindable(code)) g_bind[0][a] = code;
        /* Dual Analog: files from before it have none (its standard stays);
         * -1 is a row left to the sticks */
        char dk[48];
        SDL_snprintf(dk, sizeof dk, DUAL_PREFIX "%s", k_key[a]);
        const int dc = file_value(t, dk, -2);
        if (dc == CT_NONE || (bindable(dc) && dc != SDL_GAMEPAD_BUTTON_RIGHT_STICK)) g_bind[1][a] = dc;
    }
    /* Keyboard keys (files from before keyboard remapping have none: the
     * standard keys stay). A key given twice keeps only its first action. */
    int key[CK_COUNT];
    memcpy(key, g_key, sizeof key);
    for (int a = 0; a < CK_COUNT; ++a) {
        const int sc = file_value(t, k_key_key[a], -1);
        if (key_bindable(sc)) key[a] = sc;
    }
    /* Layout 1 (before the mouse): A / D turned and Q / E strafed. Left as
     * they were on the disc's standard, they move over to WASD + Q / E. */
    if (file_value(t, "key_layout", 1) < 2 && key[CK_TURN_L] == SDL_SCANCODE_A && key[CK_TURN_R] == SDL_SCANCODE_D &&
        key[CK_STRAFE_L] == SDL_SCANCODE_Q && key[CK_STRAFE_R] == SDL_SCANCODE_E) {
        key[CK_TURN_L] = SDL_SCANCODE_Q; key[CK_TURN_R] = SDL_SCANCODE_E;
        key[CK_STRAFE_L] = SDL_SCANCODE_A; key[CK_STRAFE_R] = SDL_SCANCODE_D;
    }
    int clash = 0;
    for (int a = 0; a < CK_COUNT; ++a)
        for (int b = 0; b < a; ++b) clash |= key[a] == key[b];
    if (!clash) memcpy(g_key, key, sizeof g_key);
    /* Mouse buttons (files from before the mouse have none: the standard
     * ones stay). 0 is a row with none. A button given twice keeps only
     * its first action. */
    int mouse[CK_COUNT];
    memcpy(mouse, g_mouse, sizeof mouse);
    for (int a = 0; a < CK_COUNT; ++a) {
        char mk[48];
        SDL_snprintf(mk, sizeof mk, "mouse_%s", k_key_key[a] + 4);
        const int m = file_value(t, mk, -1);
        if (m >= CM_NONE && m <= CM_WHEEL && (m != CM_WHEEL || press_action(a))) mouse[a] = m;
    }
    clash = 0;
    for (int a = 0; a < CK_COUNT; ++a)
        for (int b = 0; b < a; ++b) clash |= mouse[a] && mouse[a] == mouse[b];
    if (!clash) memcpy(g_mouse, mouse, sizeof g_mouse);
    g_mouse_aim = file_value(t, "mouse_aim", 1) != 0;
    {
        const int sp = file_value(t, "mouse_speed", MOUSE_AIM_SPEED_DEFAULT);
        g_mouse_speed = sp < MOUSE_AIM_SPEED_MIN || sp > MOUSE_AIM_SPEED_MAX ? MOUSE_AIM_SPEED_DEFAULT : sp;
    }
    g_mouse_invert = file_value(t, "mouse_invert_y", 0) == 1;
    /* MENUS (2026-12-17): files from before it have none (the standard stays).
     * A button or key given twice: the whole table stays standard. */
    {
        int mp[CMN_COUNT], mk[CMN_COUNT];
        memcpy(mp, g_menu_pad, sizeof mp);
        memcpy(mk, g_menu_key, sizeof mk);
        for (int a = 0; a < CMN_COUNT; ++a) {
            char fk[48];
            SDL_snprintf(fk, sizeof fk, "menu_pad_%s", k_menu_file[a]);
            const int b = file_value(t, fk, -1);
            if (menu_pad_bindable(b)) mp[a] = b;
            SDL_snprintf(fk, sizeof fk, "menu_key_%s", k_menu_file[a]);
            const int k = file_value(t, fk, -1);
            if (menu_key_bindable(k)) mk[a] = k;
        }
        int dup = 0;
        for (int a = 0; a < CMN_COUNT; ++a)
            for (int b = 0; b < a; ++b) dup |= mp[a] == mp[b] || mk[a] == mk[b];
        if (!dup) { memcpy(g_menu_pad, mp, sizeof mp); memcpy(g_menu_key, mk, sizeof mk); }
    }
    g_dual[0] = file_value(t, "sticks_p1", 0) == 1;
    g_dual[1] = file_value(t, "sticks_p2", 0) == 1;
    SDL_free(t);
}

int controls_save(void) {
    char path[1200], text[6144];
    file_path(path, sizeof path);
    int n = SDL_snprintf(text, sizeof text,
                         "# Armored-CoreR controller and keyboard mapping (the CONTROLS page writes this).\n"
                         "# Controller: SDL gamepad buttons; 100 = left trigger, 101 = right trigger.\n");
    for (int a = 0; a < CT_COUNT && n < (int)sizeof text - 80; ++a)
        n += SDL_snprintf(text + n, sizeof text - (size_t)n, "%s = %d   # %s\n", k_key[a], g_bind[0][a], input_name(g_bind[0][a]));
    n += SDL_snprintf(text + n, sizeof text - (size_t)n, "# Dual Analog layout (-1 = on the sticks only).\n");
    for (int a = 0; a < CT_COUNT && n < (int)sizeof text - 80; ++a)
        n += SDL_snprintf(text + n, sizeof text - (size_t)n, DUAL_PREFIX "%s = %d   # %s\n", k_key[a], g_bind[1][a], input_name(g_bind[1][a]));
    n += SDL_snprintf(text + n, sizeof text - (size_t)n, "# Keyboard: SDL scancodes (layout 2: WASD + Q / E turn).\nkey_layout = 2\n");
    for (int a = 0; a < CK_COUNT && n < (int)sizeof text - 80; ++a)
        n += SDL_snprintf(text + n, sizeof text - (size_t)n, "%s = %d   # %s\n", k_key_key[a], g_key[a], key_name(g_key[a]));
    n += SDL_snprintf(text + n, sizeof text - (size_t)n,
                      "# Mouse: 0 none, 1 left, 2 middle, 3 right, 4 / 5 side buttons, 6 wheel.\n");
    for (int a = 0; a < CK_COUNT && n < (int)sizeof text - 80; ++a)
        n += SDL_snprintf(text + n, sizeof text - (size_t)n, "mouse_%s = %d\n", k_key_key[a] + 4, g_mouse[a]);
    n += SDL_snprintf(text + n, sizeof text - (size_t)n, "mouse_aim = %d\nmouse_speed = %d\nmouse_invert_y = %d\n",
                      g_mouse_aim, g_mouse_speed, g_mouse_invert);
    n += SDL_snprintf(text + n, sizeof text - (size_t)n,
                      "# Sticks per player: 0 classic, 1 Dual Analog.\nsticks_p1 = %d\nsticks_p2 = %d\n", g_dual[0], g_dual[1]);
    n += SDL_snprintf(text + n, sizeof text - (size_t)n,
                      "# Menus (pad buttons, keys). Enter is always OK, Esc always BACK.\n");
    for (int a = 0; a < CMN_COUNT && n < (int)sizeof text - 120; ++a)
        n += SDL_snprintf(text + n, sizeof text - (size_t)n, "menu_pad_%s = %d   # %s\nmenu_key_%s = %d   # %s\n",
                          k_menu_file[a], g_menu_pad[a], input_name(g_menu_pad[a]), k_menu_file[a], g_menu_key[a],
                          key_name(g_menu_key[a]));
    return acr_save_file(path, text, (size_t)n);
}

/* ---- reading the pad ---- */

int controls_held(SDL_Gamepad *pad, int slot, int action) {
    if (!pad || action < 0 || action >= CT_COUNT) return 0;
    const int c = g_bind[g_dual[slot & 1]][action];
    if (c == CT_NONE) return 0;
    if (c == CT_LEFT_TRIGGER) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > TRIGGER_ON;
    if (c == CT_RIGHT_TRIGGER) return SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > TRIGGER_ON;
    return SDL_GetGamepadButton(pad, (SDL_GamepadButton)c);
}

/* Which triggers were past half way, per pad (a few pads at most). */
static struct { SDL_JoystickID id; uint8_t on[2]; } g_trig[8];

/* A trigger event: 1 if it was just pulled past half way. Updates the state. */
static int trigger_pulled(const SDL_Event *e, int *which) {
    if (e->type != SDL_EVENT_GAMEPAD_AXIS_MOTION) return 0;
    const int t = e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 0 : e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER ? 1 : -1;
    if (t < 0) return 0;
    int slot = -1;
    for (int i = 0; i < 8; ++i) if (g_trig[i].id == e->gaxis.which) { slot = i; break; }
    if (slot < 0) for (int i = 0; i < 8; ++i) if (!g_trig[i].id) { slot = i; g_trig[i].id = e->gaxis.which; break; }
    if (slot < 0) slot = 0;
    const int on = e->gaxis.value > TRIGGER_ON, was = g_trig[slot].on[t];
    g_trig[slot].on[t] = (uint8_t)on;
    *which = t ? CT_RIGHT_TRIGGER : CT_LEFT_TRIGGER;
    return on && !was;
}

/* The same event can be asked about more than once (several actions): the
 * trigger state is updated once per event (told apart by its time stamp,
 * pad and axis). */
static int event_input(const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) return e->gbutton.button;
    if (e->type != SDL_EVENT_GAMEPAD_AXIS_MOTION) return -1;
    static Uint64 last_ts;
    static SDL_JoystickID last_pad;
    static int last_axis = -1, last_result = -1;
    if (e->common.timestamp == last_ts && e->gaxis.which == last_pad && e->gaxis.axis == last_axis) return last_result;
    int which = -1;
    last_result = trigger_pulled(e, &which) ? which : -1;
    last_ts = e->common.timestamp;
    last_pad = e->gaxis.which;
    last_axis = e->gaxis.axis;
    return last_result;
}

int controls_pressed(const SDL_Event *e, int slot, int action) {
    if (action < 0 || action >= CT_COUNT) return 0;
    const int c = event_input(e);
    return c >= 0 && c == g_bind[g_dual[slot & 1]][action];
}

SDL_JoystickID controls_event_pad(const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP) return e->gbutton.which;
    if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) return e->gaxis.which;
    return 0;
}

/* ---- the page ---- */

/* Rows: the tab's actions, then the controller tabs' two players' stick
 * schemes or the keyboard tab's MOUSE AIM, MOUSE SPEED and MOUSE Y, then
 * INPUT DISPLAY, STANDARD LAYOUT and BACK. */
/* Tabs: 0 the CLASSIC pad layout, 1 the DUAL ANALOG pad layout, 2 the keyboard and mouse,
 * 3 MENUS (2026-12-17): the menu buttons, pad and key on each row. */
#define TABS 4
#define TAB_MENUS 3
static int kb(const controls_ui *ui) { return ui->tab == 2; }
static int menus(const controls_ui *ui) { return ui->tab == TAB_MENUS; }
static int actions(const controls_ui *ui) { return menus(ui) ? CMN_COUNT : kb(ui) ? CK_COUNT : CT_COUNT; }
static int schemes(const controls_ui *ui) { return menus(ui) ? 0 : kb(ui) ? 3 : 2; }
#define EXTRAS 3   /* INPUT DISPLAY, STANDARD LAYOUT, BACK */
static int row_count(const controls_ui *ui) { return actions(ui) + schemes(ui) + EXTRAS; }

static void say(controls_ui *ui, const char *t) {
    SDL_strlcpy(ui->message, t, sizeof ui->message);
    ui->message_ms = 2500;
}

void controls_open(controls_ui *ui) {
    memset(ui, 0, sizeof *ui);
}

int controls_input(controls_ui *ui, garage_action a) {
    if (a == GA_NONE || ui->waiting || ui->display) return 0;
    const int rows = row_count(ui);
    if (a == GA_UP) ui->cur = (ui->cur + rows - 1) % rows;
    if (a == GA_DOWN) ui->cur = (ui->cur + 1) % rows;
    if (a == GA_LEFT || a == GA_RIGHT || a == GA_PREV_TAB || a == GA_NEXT_TAB) {
        const int extra = ui->cur - actions(ui) - schemes(ui);   /* 0 INPUT DISPLAY, 1 STANDARD LAYOUT, 2 BACK, < 0 an action or scheme */
        ui->tab = (ui->tab + (a == GA_LEFT || a == GA_PREV_TAB ? TABS - 1 : 1)) % TABS;
        if (extra >= 0) ui->cur = actions(ui) + schemes(ui) + extra;
        else if (ui->cur >= actions(ui)) ui->cur = actions(ui) - 1;
        return 0;
    }
    if (a == GA_CANCEL) { controls_save(); return 1; }
    if (a != GA_OK) return 0;
    if (ui->cur < actions(ui)) { ui->waiting = 1; return 0; }
    if (kb(ui) && ui->cur < actions(ui) + schemes(ui)) {   /* the mouse's settings */
        const int row = ui->cur - actions(ui);
        if (row == 0) {
            g_mouse_aim = !g_mouse_aim;
            say(ui, g_mouse_aim ? "THE MOUSE TURNS AND TILTS THE VIEW." : "THE MOUSE ONLY CLICKS.");
        } else if (row == 1) {
            g_mouse_speed = g_mouse_speed >= MOUSE_AIM_SPEED_MAX ? MOUSE_AIM_SPEED_MIN : g_mouse_speed + 1;
        } else {
            g_mouse_invert = !g_mouse_invert;
            say(ui, g_mouse_invert ? "MOUSE FORWARD TILTS THE VIEW DOWN." : "MOUSE FORWARD TILTS THE VIEW UP.");
        }
        controls_save();
        return 0;
    }
    if (ui->cur < actions(ui) + schemes(ui)) {   /* a player's sticks: CLASSIC <-> DUAL ANALOG */
        const int slot = ui->cur - actions(ui);
        g_dual[slot] = !g_dual[slot];
        controls_save();
        say(ui, g_dual[slot] ? "L STICK WALK / STRAFE, R STICK TURN / TILT."
                             : "L STICK / D-PAD WALK AND TURN, AS ON THE DISC.");
        return 0;
    }
    if (ui->cur == actions(ui) + schemes(ui)) {   /* INPUT DISPLAY */
        ui->display = 1;
        ui->start_ms = 0;
        return 0;
    }
    if (ui->cur == actions(ui) + schemes(ui) + 1) {   /* STANDARD LAYOUT, for this tab only (not the stick schemes) */
        if (menus(ui)) {
            memcpy(g_menu_pad, k_menu_pad_default, sizeof g_menu_pad);
            memcpy(g_menu_key, k_menu_key_default, sizeof g_menu_key);
        } else if (kb(ui)) {   /* keys and mouse buttons; the mouse's settings stay */
            memcpy(g_key, k_key_default, sizeof g_key);
            memcpy(g_mouse, k_mouse_default, sizeof g_mouse);
        }
        else memcpy(g_bind[ui->tab], k_default[ui->tab], sizeof g_bind[ui->tab]);
        controls_save();
        say(ui, "BACK TO THE STANDARD LAYOUT.");
        return 0;
    }
    controls_save();
    return 1;
}

/* Keyboard tab, a mouse button (or the wheel) for row `cur`. One in use swaps. */
static int capture_mouse(controls_ui *ui, int m) {
    if (m == CM_WHEEL && !press_action(ui->cur)) { say(ui, "THE WHEEL CAN'T BE HELD: PICK A BUTTON."); return 1; }
    const int old = g_mouse[ui->cur];
    for (int a = 0; a < CK_COUNT; ++a)
        if (a != ui->cur && g_mouse[a] == m) {
            g_mouse[a] = old == CM_WHEEL && !press_action(a) ? CM_NONE : old;
            char line[80];
            SDL_snprintf(line, sizeof line, "SWAPPED: %s IS NOW %s.", k_key_action[a], g_mouse[a] ? mouse_name(g_mouse[a]) : "NO MOUSE");
            say(ui, line);
        }
    g_mouse[ui->cur] = m;
    ui->waiting = 0;
    controls_save();
    return 1;
}

/* Keyboard tab: the next key (or mouse button) pressed. One already in use swaps. */
static int capture_key(controls_ui *ui, const SDL_Event *e) {
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
        ui->waiting = 0; say(ui, "NOT CHANGED."); return 1;
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && real_mouse(e->button.which) &&
        e->button.button >= SDL_BUTTON_LEFT && e->button.button <= SDL_BUTTON_X2)
        return capture_mouse(ui, e->button.button);
    if (e->type == SDL_EVENT_MOUSE_WHEEL && real_mouse(e->wheel.which)) return capture_mouse(ui, CM_WHEEL);
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN || e->type == SDL_EVENT_MOUSE_BUTTON_UP) return 1;
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && e->key.scancode == SDL_SCANCODE_DELETE) {
        g_mouse[ui->cur] = CM_NONE;
        ui->waiting = 0;
        controls_save();
        say(ui, "NO MOUSE BUTTON FOR THIS ONE.");
        return 1;
    }
    if (e->type != SDL_EVENT_KEY_DOWN) return e->type == SDL_EVENT_KEY_UP || e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                                              e->type == SDL_EVENT_GAMEPAD_BUTTON_UP || e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
    if (e->key.repeat) return 1;
    const int sc = (int)e->key.scancode;
    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_BACKSPACE) { ui->waiting = 0; say(ui, "NOT CHANGED."); return 1; }
    if (!key_bindable(sc)) { say(ui, "THAT KEY KEEPS ITS JOB: PICK ANOTHER."); return 1; }
    const int old = g_key[ui->cur];
    for (int a = 0; a < CK_COUNT; ++a)
        if (a != ui->cur && g_key[a] == sc) {
            g_key[a] = old;
            char line[80];
            SDL_snprintf(line, sizeof line, "SWAPPED: %s IS NOW %s.", k_key_action[a], key_name(old));
            say(ui, line);
        }
    g_key[ui->cur] = sc;
    ui->waiting = 0;
    controls_save();
    return 1;
}

/* MENUS tab: the next pad button sets the row's button, the next key its
 * key. One already in use swaps with this row's old one, so every menu
 * action always has a button and a key. */
static int capture_menu(controls_ui *ui, const SDL_Event *e) {
    char line[80];
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        const int b = e->gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_BACK) { ui->waiting = 0; say(ui, "NOT CHANGED."); return 1; }
        if (!menu_pad_bindable(b)) { say(ui, "START AND THE D-PAD KEEP THEIR JOBS: PICK ANOTHER."); return 1; }
        const int old = g_menu_pad[ui->cur];
        for (int a = 0; a < CMN_COUNT; ++a)
            if (a != ui->cur && g_menu_pad[a] == b) {
                g_menu_pad[a] = old;
                SDL_snprintf(line, sizeof line, "SWAPPED: %s IS NOW %s.", k_menu_action[a], input_name(old));
                say(ui, line);
            }
        g_menu_pad[ui->cur] = b;
        ui->waiting = 0;
        controls_save();
        return 1;
    }
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        const int sc = (int)e->key.scancode;
        if (sc == SDL_SCANCODE_ESCAPE) { ui->waiting = 0; say(ui, "NOT CHANGED."); return 1; }
        if (!menu_key_bindable(sc)) { say(ui, "THAT KEY KEEPS ITS JOB: PICK ANOTHER."); return 1; }
        const int old = g_menu_key[ui->cur];
        for (int a = 0; a < CMN_COUNT; ++a)
            if (a != ui->cur && g_menu_key[a] == sc) {
                g_menu_key[a] = old;
                SDL_snprintf(line, sizeof line, "SWAPPED: %s IS NOW %s.", k_menu_action[a], key_name(old));
                say(ui, line);
            }
        g_menu_key[ui->cur] = sc;
        ui->waiting = 0;
        controls_save();
        return 1;
    }
    /* everything else waits (the triggers' and sticks' moves, letting go) */
    return e->type == SDL_EVENT_KEY_DOWN || e->type == SDL_EVENT_KEY_UP || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP ||
           e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
           e->type == SDL_EVENT_MOUSE_BUTTON_UP;
}

int controls_capture(controls_ui *ui, const SDL_Event *e) {
    if (ui->display) {   /* INPUT DISPLAY: only Esc (or Start held, in the draw) leaves */
        if (e->type == SDL_EVENT_KEY_DOWN && e->key.scancode == SDL_SCANCODE_ESCAPE) ui->display = 0;
        if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) event_input(e);   /* keep the trigger state current */
        return 1;
    }
    if (!ui->waiting) return 0;
    if (menus(ui)) return capture_menu(ui, e);
    if (kb(ui)) return capture_key(ui, e);
    /* Esc on the keyboard cancels. */
    if (e->type == SDL_EVENT_KEY_DOWN) {
        if (e->key.scancode == SDL_SCANCODE_ESCAPE || e->key.scancode == SDL_SCANCODE_BACKSPACE) {
            ui->waiting = 0;
            say(ui, "NOT CHANGED.");
        }
        return 1;
    }
    if (e->type != SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->type != SDL_EVENT_GAMEPAD_AXIS_MOTION) {
        return e->type == SDL_EVENT_GAMEPAD_BUTTON_UP;
    }
    const int code = event_input(e);
    if (code < 0) return 1;
    if (code == SDL_GAMEPAD_BUTTON_BACK) { ui->waiting = 0; say(ui, "NOT CHANGED."); return 1; }
    if (!bindable(code)) { say(ui, "START AND THE D-PAD KEEP THEIR JOBS: PICK ANOTHER."); return 1; }
    if (ui->tab == 1 && code == SDL_GAMEPAD_BUTTON_RIGHT_STICK) { say(ui, "R3 LEVELS THE SIGHT: PICK ANOTHER."); return 1; }
    /* A button already in use swaps with this action's old one. */
    int *bind = g_bind[ui->tab];
    const int old = bind[ui->cur];
    for (int a = 0; a < CT_COUNT; ++a)
        if (a != ui->cur && bind[a] == code) {
            bind[a] = old;
            char line[80];
            SDL_snprintf(line, sizeof line, "SWAPPED: %s IS NOW %s.", k_action[a], input_name(old));
            say(ui, line);
        }
    bind[ui->cur] = code;
    ui->waiting = 0;
    controls_save();
    return 1;
}

/* ---- INPUT DISPLAY (owner, 2026-11-30): a drawn controller per pad, each
 * button lit while held, the sticks' dots where they are pushed, the
 * triggers filling up, and below it what the held buttons do in that
 * player's layout. Sized for a 4:3 CRT at 240p: thick shapes, 12-unit text.
 * Nothing is acted on; Start held for a second (or Esc) leaves. ---- */

static SDL_Gamepad *g_show_pad[2];
void controls_set_pads(SDL_Gamepad *p1, SDL_Gamepad *p2) { g_show_pad[0] = p1; g_show_pad[1] = p2; }

#define LIT 0xff, 0x5a, 0x3c, 255     /* held: the menus' red */
#define OFF 0x3a, 0x38, 0x35, 255     /* not held */
#define EDGE 0xc9, 0xc2, 0xb2, 255    /* outlines */

static void disc(float cx, float cy, float r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    for (float dy = -r; dy <= r; dy += 1.0f) {
        const float hw = SDL_sqrtf(r * r - dy * dy);
        acr_hud_line(cx - hw, cy + dy, cx + hw, cy + dy, cr, cg, cb, ca);
    }
}
static void ring(float cx, float cy, float r, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca) {
    float px = cx + r, py = cy;
    for (int i = 1; i <= 32; ++i) {
        const float t = (float)i / 32.0f * 6.2831853f, x = cx + r * SDL_cosf(t), y = cy + r * SDL_sinf(t);
        acr_hud_line(px, py, x, y, cr, cg, cb, ca);
        px = x; py = y;
    }
}
static void button(float cx, float cy, float r, int on, const char *label) {
    if (on) disc(cx, cy, r, LIT); else disc(cx, cy, r, OFF);
    ring(cx, cy, r, EDGE);
    if (label) acr_hud_text_size(cx - (float)SDL_strlen(label) * 5.0f, cy - 5, label, 10, 0xf1, 0xe6, 0xc8, 255);
}
static void box(float x, float y, float w, float h, int on, const char *label) {
    if (on) acr_hud_rect(x, y, w, h, LIT, 1); else acr_hud_rect(x, y, w, h, OFF, 1);
    acr_hud_rect(x, y, w, h, EDGE, 0);
    if (label) acr_hud_text_size(x + w * 0.5f - (float)SDL_strlen(label) * 5.0f, y + h * 0.5f - 5, label, 10, 0xf1, 0xe6, 0xc8, 255);
}
static void stick(SDL_Gamepad *p, float cx, float cy, float r, SDL_GamepadAxis ax, SDL_GamepadAxis ay, SDL_GamepadButton click) {
    const int on = SDL_GetGamepadButton(p, click);
    disc(cx, cy, r, 0x22, 0x21, 0x20, 255);
    ring(cx, cy, r, EDGE);
    const float x = (float)SDL_GetGamepadAxis(p, ax) / 32767.0f, y = (float)SDL_GetGamepadAxis(p, ay) / 32767.0f;
    if (on) disc(cx + x * r * 0.7f, cy + y * r * 0.7f, r * 0.4f, LIT);
    else disc(cx + x * r * 0.7f, cy + y * r * 0.7f, r * 0.4f, 0xe4, 0xe0, 0xd4, 255);
}
static void trigger(SDL_Gamepad *p, float x, float y, float w, float h, SDL_GamepadAxis ax, const char *label) {
    const int v = SDL_GetGamepadAxis(p, ax);
    const float f = v > 0 ? (float)v / 32767.0f : 0.0f;
    acr_hud_rect(x, y, w, h, OFF, 1);
    if (f > 0) {
        if (v > TRIGGER_ON) acr_hud_rect(x, y + h * (1 - f), w, h * f, LIT, 1);
        else acr_hud_rect(x, y + h * (1 - f), w, h * f, 0x8f, 0x8a, 0x80, 255, 1);
    }
    acr_hud_rect(x, y, w, h, EDGE, 0);
    acr_hud_text_size(x + w * 0.5f - (float)SDL_strlen(label) * 5.0f, y + h + 3, label, 10, 0xf1, 0xe6, 0xc8, 255);
}

/* What `slot`'s held buttons do in their layout ("FIRE  BOOST ..."). */
static void held_actions(SDL_Gamepad *p, int slot, char *out, size_t size) {
    out[0] = 0;
    for (int a = 0; a < CT_COUNT; ++a)
        if (controls_held(p, slot, a)) {
            if (out[0]) SDL_strlcat(out, "  ", size);
            SDL_strlcat(out, k_action[a], size);
        }
    if (g_dual[slot] && SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
        if (out[0]) SDL_strlcat(out, "  ", size);
        SDL_strlcat(out, "LEVEL SIGHT", size);
    }
    if (SDL_GetGamepadButton(p, SDL_GAMEPAD_BUTTON_BACK)) {
        if (out[0]) SDL_strlcat(out, "  ", size);
        SDL_strlcat(out, "SWITCH TARGET", size);
    }
}

/* One controller, `w` wide (about 0.62 w tall) from (x, y). */
static void draw_pad(SDL_Gamepad *p, int slot, float x, float y, float w) {
    const float u = w / 300.0f;   /* drawn at 300 wide, scaled */
#define B(b) SDL_GetGamepadButton(p, (b))
    trigger(p, x + 30 * u, y, 36 * u, 26 * u, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, "L2");
    trigger(p, x + 234 * u, y, 36 * u, 26 * u, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "R2");
    box(x + 24 * u, y + 44 * u, 48 * u, 16 * u, B(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER), "L1");
    box(x + 228 * u, y + 44 * u, 48 * u, 16 * u, B(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER), "R1");
    /* the body and its grips */
    const float by = y + 62 * u;
    acr_hud_rect(x + 10 * u, by, 280 * u, 90 * u, 0x2b, 0x2a, 0x29, 255, 1);
    acr_hud_rect(x + 10 * u, by + 90 * u, 70 * u, 60 * u, 0x2b, 0x2a, 0x29, 255, 1);
    acr_hud_rect(x + 220 * u, by + 90 * u, 70 * u, 60 * u, 0x2b, 0x2a, 0x29, 255, 1);
    acr_hud_rect(x + 10 * u, by, 280 * u, 90 * u, EDGE, 0);
    /* d-pad */
    const float dx = x + 55 * u, dy = by + 40 * u, s = 14 * u;
    box(dx - s * 0.5f, dy - s * 1.5f, s, s, B(SDL_GAMEPAD_BUTTON_DPAD_UP), NULL);
    box(dx - s * 0.5f, dy + s * 0.5f, s, s, B(SDL_GAMEPAD_BUTTON_DPAD_DOWN), NULL);
    box(dx - s * 1.5f, dy - s * 0.5f, s, s, B(SDL_GAMEPAD_BUTTON_DPAD_LEFT), NULL);
    box(dx + s * 0.5f, dy - s * 0.5f, s, s, B(SDL_GAMEPAD_BUTTON_DPAD_RIGHT), NULL);
    /* face buttons: PlayStation names, Xbox letters inside */
    const float fx = x + 245 * u, fy = by + 40 * u, r = 9 * u, o = 17 * u;
    button(fx, fy - o, r, B(SDL_GAMEPAD_BUTTON_NORTH), "Y");
    button(fx, fy + o, r, B(SDL_GAMEPAD_BUTTON_SOUTH), "A");
    button(fx - o, fy, r, B(SDL_GAMEPAD_BUTTON_WEST), "X");
    button(fx + o, fy, r, B(SDL_GAMEPAD_BUTTON_EAST), "B");
    /* select / start */
    box(x + 118 * u, by + 30 * u, 22 * u, 10 * u, B(SDL_GAMEPAD_BUTTON_BACK), NULL);
    box(x + 160 * u, by + 30 * u, 22 * u, 10 * u, B(SDL_GAMEPAD_BUTTON_START), NULL);
    acr_hud_text_size(x + 114 * u, by + 12 * u, "SEL", 10, 0x8f, 0x8a, 0x80, 255);
    acr_hud_text_size(x + 152 * u, by + 12 * u, "START", 10, 0x8f, 0x8a, 0x80, 255);
    /* sticks */
    stick(p, x + 105 * u, by + 78 * u, 22 * u, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, SDL_GAMEPAD_BUTTON_LEFT_STICK);
    stick(p, x + 195 * u, by + 78 * u, 22 * u, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, SDL_GAMEPAD_BUTTON_RIGHT_STICK);
#undef B
    char line[160];
    SDL_snprintf(line, sizeof line, "P%d  %s", slot + 1, g_dual[slot] ? "DUAL ANALOG" : "CLASSIC");
    acr_hud_text_size(x + 10 * u, by + 160 * u, line, 12, 0xf1, 0xe6, 0xc8, 255);
    held_actions(p, slot, line, sizeof line);
    acr_hud_text_size(x + 10 * u, by + 180 * u, line[0] ? line : "-", 12, 0xff, 0xd2, 0x7a, 255);
}

static void display_draw(controls_ui *ui, float hud_w, int elapsed_ms) {
    ui_back(hud_w);
    ui_header(hud_w, "CONTROLS", "INPUT DISPLAY", NULL);
    SDL_Gamepad *p1 = g_show_pad[0], *p2 = g_show_pad[1];
    /* Start held a second leaves (Start is shown too, so a tap doesn't) */
    const int start = (p1 && SDL_GetGamepadButton(p1, SDL_GAMEPAD_BUTTON_START)) ||
                      (p2 && SDL_GetGamepadButton(p2, SDL_GAMEPAD_BUTTON_START));
    ui->start_ms = start ? ui->start_ms + elapsed_ms : 0;
    if (ui->start_ms >= 1000) { ui->display = 0; ui->start_ms = 0; return; }
    if (!p1 && !p2) {
        acr_hud_text_size(hud_w * 0.5f - 15 * 6, 200, "NO CONTROLLER", 12, 0xe4, 0xe0, 0xd4, 255);
    } else if (p1 && p2) {
        const float w = (hud_w - 60) * 0.5f < 290 ? (hud_w - 60) * 0.5f : 290;
        draw_pad(p1, 0, hud_w * 0.5f - w - 10, 70, w);
        draw_pad(p2, 1, hud_w * 0.5f + 10, 70, w);
    } else {
        const float w = 400;
        draw_pad(p1 ? p1 : p2, p1 ? 0 : 1, hud_w * 0.5f - w * 0.5f, 60, w);
    }
    char hint[64];
    if (ui->start_ms > 0) SDL_snprintf(hint, sizeof hint, "LEAVING... %d", 1 + (1000 - ui->start_ms) / 340);
    ui_footer(hud_w, ui->start_ms > 0 ? hint : "HOLD START (OR ESC) TO LEAVE", NULL);
}

void controls_draw(controls_ui *ui, float hud_w, int elapsed_ms) {
    if (ui->message_ms > 0) ui->message_ms -= elapsed_ms;
    if (ui->display) { display_draw(ui, hud_w, elapsed_ms); return; }
    const float w = 460, lx = hud_w * 0.5f - w * 0.5f;
    const int rows = row_count(ui), acts = actions(ui), sch = schemes(ui);
    const float step = kb(ui) ? 18.0f : 22.0f;   /* 19 keyboard rows still end above the footer (440) */
    ui_back(hud_w);
    static const char *const k_tabs[TABS] = { "[CLASSIC] DUAL ANALOG  KEYS+MOUSE  MENUS ",
                                              " CLASSIC [DUAL ANALOG] KEYS+MOUSE  MENUS ",
                                              " CLASSIC  DUAL ANALOG [KEYS+MOUSE] MENUS ",
                                              " CLASSIC  DUAL ANALOG  KEYS+MOUSE [MENUS]" };
    ui_header(hud_w, "SYSTEM", "CONTROLS", k_tabs[ui->tab]);
    ui_panel(lx, 40, w, (kb(ui) ? 56 : 60) + rows * step);
    acr_hud_text(lx + 16, 52, menus(ui) ? "MENU BUTTONS. ENTER = OK, ESC = BACK (FIXED)"
                              : kb(ui) ? "ARROW KEYS ALSO MOVE AND TURN. DEL: NO MOUSE"
                              : ui->tab ? "FOR DUAL ANALOG PILOTS. R3: LEVEL SIGHT (FIXED)"
                                        : "FOR CLASSIC PILOTS. D-PAD: MOVE AND TURN (FIXED)", DIM);
    for (int r = 0; r < rows; ++r) {
        const float y = 76 + r * step;
        const int sel = r == ui->cur;
        if (sel) ui_select(lx + 8, y - 4, w - 16, 16);
        if (r < acts && menus(ui)) {   /* MENUS: the action, its pad button, its key */
            const uint8_t cr = sel ? 0xff : 0xe4, cg = sel ? 0xec : 0xe0, cb = sel ? 0xc8 : 0xd4;
            acr_hud_text(lx + 16, y, k_menu_action[r], cr, cg, cb);
            if (sel && ui->waiting) acr_hud_text(lx + 160, y, "PRESS A BUTTON OR A KEY...", BAD);
            else {
                acr_hud_text(lx + 160, y, input_name(g_menu_pad[r]), cr, cg, cb);
                acr_hud_text(lx + 320, y, key_name(g_menu_key[r]), cr, cg, cb);
            }
        } else if (r < acts) {
            acr_hud_text(lx + 16, y, kb(ui) ? k_key_action[r] : k_action[r], sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            char both[48];
            if (kb(ui)) {   /* the key, and the mouse button if it has one */
                if (g_mouse[r]) SDL_snprintf(both, sizeof both, "%s / %s", key_name(g_key[r]), mouse_name(g_mouse[r]));
                else SDL_strlcpy(both, key_name(g_key[r]), sizeof both);
            }
            if (sel && ui->waiting) acr_hud_text(lx + 200, y, kb(ui) ? "PRESS A KEY OR MOUSE..." : "PRESS A BUTTON...", BAD);
            else acr_hud_text(lx + (kb(ui) ? 200 : 220), y, kb(ui) ? both : input_name(g_bind[ui->tab][r]),
                              sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        } else if (r < acts + sch && kb(ui)) {   /* the mouse's settings */
            static const char *const k_mrow[3] = { "MOUSE AIM", "MOUSE SPEED", "MOUSE Y" };
            char v[24];
            const int row = r - acts;
            if (row == 0) SDL_strlcpy(v, g_mouse_aim ? "ON (TURN / TILT)" : "OFF", sizeof v);
            else if (row == 1) SDL_snprintf(v, sizeof v, "%d", g_mouse_speed);
            else SDL_strlcpy(v, g_mouse_invert ? "INVERTED" : "NORMAL", sizeof v);
            acr_hud_text(lx + 16, y, k_mrow[row], sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            acr_hud_text(lx + 200, y, v, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        } else if (r < acts + sch) {
            const int slot = r - acts;
            acr_hud_text(lx + 16, y, slot ? "P2 STICKS" : "P1 STICKS", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
            acr_hud_text(lx + 220, y, g_dual[slot] ? "DUAL ANALOG" : "CLASSIC", sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        } else {
            static const char *const k_extra[EXTRAS] = { "INPUT DISPLAY", "STANDARD LAYOUT", "BACK" };
            acr_hud_text(lx + 16, y, k_extra[r - acts - sch], sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
        }
    }
    ui_footer(hud_w, ui->waiting ? (menus(ui) ? "BACK / ESC CANCEL" : kb(ui) ? "ESC CANCEL   DEL NO MOUSE BUTTON" : "BACK / ESC CANCEL")
                                 : "A CHANGE   LEFT/RIGHT TAB   B BACK",
              ui->message_ms > 0 ? ui->message : NULL);
}
