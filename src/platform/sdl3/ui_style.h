/* One look for every menu screen (user, 2026-11-28: "unify the menus with the
 * hub and the assembly screen"). The style is GARAGE > ASSEMBLE's (project doc
 * claude/hangar-menu-and-garage-ui.md): the monitor's tinted glass, a grey
 * bezel on top with a breadcrumb (ROOT > PAGE in cream and red) and the AC /
 * COAM on the right, a grey bezel at the bottom with the button hints, steel-
 * edged glass panes and a red focus row.
 *
 * Also the screen changes: a short fade from black between menus, and the
 * loading card before a fight (it hides the ACs being built on the first
 * frames). See docs/CHANGELOG.md, 2026-11-28, for how to revert.
 *
 * All on the HUD grid (480 high, hud_w wide). */
#ifndef UI_STYLE_H
#define UI_STYLE_H

#include <stdint.h>

/* The shared text colours (the old screens' names, new values). */
#define UI_WHITE 0xe4, 0xe0, 0xd4    /* body text: warm cream */
#define UI_DIM 0x8f, 0x8a, 0x80      /* labels and hints */
#define UI_HILITE 0xff, 0xec, 0xc8   /* the chosen row's text (on the red focus row) */
#define UI_BAD 0xff, 0x5a, 0x4e
#define UI_GOOD 0x8c, 0xe0, 0x9a

#define UI_TOP 44.0f      /* first HUD row under the top bezel */
#define UI_BOTTOM 440.0f  /* the bottom bezel's top */

/* The whole screen's back: the dark room and the monitor's tinted glass. */
void ui_back(float hud_w);
/* The top bezel: ROOT > PAGE (PAGE may be NULL) and `right` (may be NULL)
 * at the right edge. */
void ui_header(float hud_w, const char *root, const char *page, const char *right);
/* The bottom bezel: the button hints in the middle and, above them, a
 * message (may be NULL or empty). */
void ui_footer(float hud_w, const char *hint, const char *message);
/* A pane of the monitor: lighter glass with a steel edge. */
void ui_panel(float x, float y, float w, float h);
/* A dark pane over the rest (pop-ups, the confirm box). */
void ui_popup(float x, float y, float w, float h);
/* The focus row behind the chosen item. */
void ui_select(float x, float y, float w, float h);

/* ---- screen changes ---- */
/* Say the screen changed (call when the game's screen differs from the
 * last frame's); `to_fight` 1 shows the loading card before a fight (and
 * holds the fight clock under it), 2 the card on the way back to the hub
 * (it only covers the first frames; nothing is held), 3 the hub's opening
 * (a monitor powering on, back to the main menu after a mission), 0 a short fade. */
void ui_transition_start(int to_fight, uint64_t now_ms);
/* Into a fight: something is still loading at `now_ms` (the card stays up a
 * second past the last call). Slow frames under the card count by themselves. */
void ui_transition_busy(uint64_t now_ms);
/* While the loading card is fully up: the fight should not run yet. */
int ui_transition_holding(uint64_t now_ms);
/* While a loading card (into a fight or back to the hub) is still on screen,
 * until it has faded off: the menus behind it take no input. */
int ui_transition_input_blocked(uint64_t now_ms);
/* Draw it over the frame (after everything else). */
void ui_transition_draw(float hud_w, uint64_t now_ms);

#endif
