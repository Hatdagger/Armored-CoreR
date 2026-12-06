/* Split screen on Android tablets (docs/SPLIT-SCREEN-ANDROID.md).
 *
 * Two things the PC version gets from SDL but Android doesn't:
 *  - turning the tablet upright for SCREENS: ONE, STACKED (player 1 on top,
 *    player 2 below); the game is otherwise locked to landscape;
 *  - player 2's own screen on the tablet's video out (USB-C to HDMI etc.).
 *    SDL on Android has one window only, so player 2's view is drawn into an
 *    Android Presentation (ExtScreen.java) through its own EGL surface, with
 *    the game's one GL context.
 *
 * On every other platform these do nothing (and the ext screen never shows
 * up), so the callers need no #ifdefs. */
#ifndef ACR_SPLIT_ANDROID_H
#define ACR_SPLIT_ANDROID_H

/* Lock the tablet upright (1) or back to landscape (0). Cheap to call every
 * frame: only a change reaches Android. */
void split_android_upright(int on);

/* The video out screen: its name (upper case) and 1 if one is plugged in. */
int split_android_ext_name(char *out, int size);

/* Show (1) or close (0) player 2's screen on the video out. */
void split_android_ext_open(int on);

/* 1 once the video out screen has its drawing surface. */
int split_android_ext_ready(void);

/* Draw into it from now on (the game's GL context on its surface): 1 done. */
int split_android_ext_current(void);

/* Back to the main window's surface if the video out's was current. SDL
 * doesn't know about the switch (it thinks its window stayed current and
 * would skip its own make-current), so this puts back exactly what was
 * current before split_android_ext_current. */
void split_android_ext_leave(void);

/* Its size in pixels; 0 when not ready. */
int split_android_ext_size(int *w, int *h);

/* Show what was drawn on it. */
void split_android_ext_swap(void);

#endif
