/* Screen motion for the information screens (owner, 2026-12-17: "give users
 * more eye candy all around ... make looking at things feel interesting"):
 * MAIL, the RAVEN NEWS ticker, PILOT CAREER, CHALLENGES and the Arena's
 * ranking lists. Rows arrive one after another, text is "received" letter
 * by letter, pictures scan in, numbers count up.
 *
 * Rules: drawn only (nothing saved, no key or layout changes), every effect
 * ends within about a second and leaves the screen exactly as it was before,
 * and nothing covers text that has arrived. Off with GRAPHICS > VISUALS =
 * ORIGINAL or ACR_NO_FLAIR=1 (every helper then draws the finished state).
 * See docs/CHANGELOG.md, 2026-12-17. All on the HUD grid (480 high). */
#ifndef UI_MOTION_H
#define UI_MOTION_H

#include <stdint.h>

/* One screen's clock: restarts when `key` changes (a tab, a page, the mail
 * that is open) or when the screen was away for a moment. */
typedef struct ui_motion { int key, set; uint64_t t0, last; } ui_motion;

int   ui_motion_on(void);
/* Milliseconds since the screen (or `key`) opened; a very large number when
 * motion is off. Call once a frame. */
int   ui_motion_ms(ui_motion *m, int key);
/* 0..1, fast at first and settling (1 when motion is off). */
float ui_motion_ease(float f);
/* The same for list row `row`: each row starts 45 ms after the one above. */
float ui_motion_row(int ms, int row);
/* `v` counting up from 0 between `delay` and `delay + dur` ms. */
long  ui_motion_count(long v, int ms, int delay, int dur);
/* Text being received: the letters arrive at `cps` a second from `ms` = 0,
 * the newest two still scrambled, a block cursor after them. Returns the
 * letters still to come (0: all there). */
int   ui_motion_text(float x, float y, const char *s, float size, uint8_t r, uint8_t g, uint8_t b, int ms, int cps);
/* A bright line running once down a pane as it opens (the first 320 ms). */
void  ui_motion_sweep(float x, float y, float w, float h, int ms);
/* A picture scanning in over `dur` ms: the part not yet received stays dark
 * under a scan line, with corner marks. Call after the picture is drawn. */
void  ui_motion_scan(float x, float y, float w, float h, int ms, int dur);
/* Four signal bars, 16 wide and 10 high, that never sit still. */
void  ui_motion_signal(float x, float y, uint64_t now_ms, uint8_t r, uint8_t g, uint8_t b);
/* Corner marks that breathe around (x, y, w, h). */
void  ui_motion_corners(float x, float y, float w, float h, uint64_t now_ms, uint8_t r, uint8_t g, uint8_t b);

#endif
