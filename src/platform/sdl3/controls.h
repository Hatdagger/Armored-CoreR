/* Controller, keyboard and mouse mapping: which pad button, key and mouse
 * button does what in a fight, changeable on the CONTROLS page (SYSTEM >
 * SETTINGS) and kept in controls.toml beside the save. Pad: moving and
 * turning stay on the left stick and d-pad; Start and Back stay the game's
 * own (reset, menus, the test build's Back + button combinations).
 * Keyboard: every fight action has one key and may have one mouse button
 * too (or the wheel, for the press actions); the arrow keys always move and
 * turn too, and Esc, Enter, Backspace, Delete, the F and number keys and
 * the test build's letter keys (R, T, B, G, C, L, H) keep their jobs.
 * MOUSE AIM (owner, 2026-12-07): the mouse turns and tilts the view for
 * player 1, as Dual Analog's right stick (mouse_aim.h, docs/KEYBOARD-MOUSE.md).
 * MENUS tab (2026-12-17, docs/ACCESSIBILITY.md): the menus' OK, BACK, tab,
 * INFO and EXTRA buttons and keys are mapped too (controls_menu_pad / _key). */
#ifndef CONTROLS_H
#define CONTROLS_H

#include <SDL3/SDL.h>

#include "garage.h"

enum {
    CT_BOOST, CT_FIRE, CT_SWITCH, CT_BLADE, CT_STRAFE_L, CT_STRAFE_R, CT_LOOK_UP, CT_LOOK_DOWN,
    CT_COUNT
};
/* A binding is a pad button (SDL_GamepadButton) or one of the triggers. */
#define CT_LEFT_TRIGGER  100
#define CT_RIGHT_TRIGGER 101
/* No button: the Dual Analog layout leaves strafing and the tilt to the sticks. */
#define CT_NONE (-1)

/* Keyboard actions (player 1). */
enum {
    CK_FORWARD, CK_BACKWARD, CK_TURN_L, CK_TURN_R, CK_STRAFE_L, CK_STRAFE_R, CK_BOOST, CK_FIRE,
    CK_SWITCH, CK_BLADE, CK_TARGET, CK_LOOK_UP, CK_LOOK_DOWN,
    CK_COUNT
};
/* Menu actions (MENUS tab), in the order shown there. */
enum { CMN_OK, CMN_BACK, CMN_PREV_TAB, CMN_NEXT_TAB, CMN_INFO, CMN_EXTRA, CMN_COUNT };
/* The menu action a pad button / key makes as mapped (GA_NONE: none).
 * Enter is always OK and Esc always BACK; directions are not mapped here. */
garage_action controls_menu_pad(int button);
garage_action controls_menu_key(int scancode);

/* The key is held (arrow keys count for moving and turning). */
int controls_key_held(int action);
/* This event presses the key (a key going down, not a repeat). */
int controls_key_pressed(const SDL_Event *e, int action);

/* ---- the mouse (player 1, with the keyboard) ---- */
/* Mouse bindings: 0 none, 1-5 SDL's buttons (left, middle, right, X1, X2),
 * 6 the wheel (either way; press actions only). */
#define CM_NONE  0
#define CM_WHEEL 6
/* Every event goes here first (buttons held, aim movement). */
void controls_mouse_event(const SDL_Event *e);
/* Once a frame: `on` while a fight wants the mouse (player 1 flying,
 * not paused): with MOUSE AIM on, the pointer is hidden and held in the
 * window, off it is given back and anything stored is dropped. */
void controls_mouse_grab(SDL_Window *w, int on);
/* Once a fight frame: the aim pushes (mouse_aim.h), 0 when not grabbed. */
void controls_mouse_take(float dt, int8_t *rx, int8_t *ry);
int  controls_mouse_aim(void);

/* Words for prompts (the training, docs/TRAINING.md): the pad button bound
 * to CT_* action in player `slot`'s layout ("A / CROSS", "-- (STICK)"),
 * and the key (and mouse button) bound to CK_* action ("SPACE",
 * "F / MOUSE LEFT"). The key label's buffer holds two calls. */
const char *controls_pad_label(int slot, int action);
const char *controls_key_label(int action);
/* What player 1 pressed last: a pad (CONTROLS_DEV_PAD) or the keyboard /
 * mouse (CONTROLS_DEV_KEYS); before any press, a pad when one is plugged in. */
enum { CONTROLS_DEV_PAD, CONTROLS_DEV_KEYS };
int controls_last_device(void);

void controls_load(void);
int  controls_save(void);
void controls_defaults(void);

/* Stick scheme per player slot (0 = player 1, 1 = player 2), on the
 * CONTROLS page's controller tab and kept in controls.toml:
 * 0 CLASSIC (left stick / d-pad move and turn, as on the disc), 1 DUAL
 * ANALOG (left stick walks and strafes, right stick turns and tilts the
 * view, both proportionally; docs/DUAL-ANALOG.md). */
int  controls_dual_analog(int slot);
void controls_set_dual_analog(int slot, int on);

/* The action is held on this pad. `slot` is the player (0 / 1) the pad
 * belongs to: their stick scheme picks the layout (CLASSIC or DUAL ANALOG,
 * each mapped on its own tab). */
int controls_held(SDL_Gamepad *pad, int slot, int action);
/* This event presses the action (a button going down, or a trigger
 * pulled past half way), in player `slot`'s layout. */
int controls_pressed(const SDL_Event *e, int slot, int action);
/* The pad an event came from (button or axis events), 0 if neither. */
SDL_JoystickID controls_event_pad(const SDL_Event *e);

/* ---- the CONTROLS page ---- */
typedef struct controls_ui {
    int tab;                   /* 0 controller CLASSIC, 1 controller DUAL ANALOG, 2 keyboard and mouse, 3 MENUS */
    int cur;
    int waiting;               /* waiting for a button (or key) for row `cur` */
    char message[80];
    int message_ms;
    int display;               /* INPUT DISPLAY open: every press shown, none acted on */
    int start_ms;              /* how long Start has been held there (1 s leaves) */
} controls_ui;

/* The pads INPUT DISPLAY shows (player 1, player 2; either may be NULL). */
void controls_set_pads(SDL_Gamepad *p1, SDL_Gamepad *p2);

void controls_open(controls_ui *ui);
/* Menu input (not while waiting); left / right (or LB / RB) switch between
 * the controller and keyboard tabs. Returns 1 when the page is left. */
int  controls_input(controls_ui *ui, garage_action a);
/* While waiting (or INPUT DISPLAY is open): every event goes here first.
 * Returns 1 if it used it. */
int  controls_capture(controls_ui *ui, const SDL_Event *e);
void controls_draw(controls_ui *ui, float hud_w, int elapsed_ms);

#endif
