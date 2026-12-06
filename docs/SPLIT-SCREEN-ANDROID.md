# Split screen on Android tablets

Branch `android-split-screen`, PR #313, merged to main 2026-12-06 at the owner's go-ahead.

## What the player gets

MULTIPLAYER > SCREENS (split screen's two hubs) now cycles:

| Pick | Layout |
|---|---|
| SCREENS: ONE | side by side, as before |
| SCREENS: STACKED | player 1 on top, player 2 below. **Android: the tablet turns upright** for the session |
| SCREENS: TWO | player 2 on another screen. **Android: the tablet's video out** (USB-C to HDMI, a dock), listed as `VIDEO OUT <name>` |

- A 16:10 tablet held upright gives each player a 5:4 half, close to the original 4:3. Hub menus are drawn 4:3
  in each half; fights use the whole half.
- Any window taller than wide (a portrait monitor on PC) is stacked whatever the pick.
- SOUND is unchanged. SPLIT (player 1 left speaker, player 2 right) makes little sense with an upright tablet's
  speakers: SHARED is the better pick there. With TWO, Android may offer the HDMI output under SOUND: P2 OWN.

## How it works

- `src/platform/sdl3/split_android.{h,c}`: does nothing off Android.
  - `split_android_upright`: `GameActivity.upright` (`SCREEN_ORIENTATION_SENSOR_PORTRAIT` / `_LANDSCAPE`).
    Called every frame from `main.c` with "split session on, STACKED, one screen, not online"; only changes
    reach Java.
  - Video out: `ExtScreen.java` finds a presentation display (`DisplayManager.DISPLAY_CATEGORY_PRESENTATION`)
    and shows a `Presentation` holding one `SurfaceView` (not focusable or touchable, so the controllers stay
    with the game). Its Surface is handed to C (`ExtScreen.nativeSurface`); the game's thread makes an EGL
    window surface on it with SDL's own display, config and context, draws player 2's frame there and swaps
    it (swap interval 0: the main window keeps the vsync wait). When the surface goes away, Android's thread
    waits (up to 1 s) until the game has let go of it.
  - SDL keeps its own idea of the current window, so going back to it is done with the EGL surfaces saved
    before the switch (`split_android_ext_leave`), not with `SDL_GL_MakeCurrent` alone.
- `main.c`: on Android `p2_window` opens / closes the video out instead of an SDL window; `g_window2` is the tag
  `ACR_EXT_WIN` and `SDL_GL_MakeCurrent`, `SDL_GL_SwapWindow` and the window size are routed by `gl_current`,
  `gl_swap` and `window_size`. Everything else (two hubs on two screens, fights) is the PC's two-window code.
- Layout: `split_stacked`, `hub2_pane_rect`, the hub bars, and the fight's per-view rectangle (`vy`).

## Fixes after the first tablet test (2026-12-06)

- Solo fights (AC TEST, a solo Arena fight or mission) stay in their player's half; they used to take the whole screen.
- The partner step (WAIT FOR PARTNER / GO SOLO) now answers to each hub's own controller. Before, every controller
  button counted as player 2's there: A while waiting started a fight with no partner (it hung), B and GO SOLO did nothing.
  See docs/CHANGELOG.md for the way back.

## Checked

- Headless on PC: stacked hubs and a stacked versus in a portrait window (480x768, 500x800) and with SCREENS:
  STACKED in 800x600 / 640x480. The Android parts compile-checked against stub headers.
- Not yet: a real tablet (turning upright, controllers), the video out, DeX. Samsung DeX may take the screen over
  as a desktop instead of offering it as a presentation display: use plain mirroring (DeX off).

## Way back

Revert PR #313's merge commit on main. See docs/CHANGELOG.md (2026-12-06, split screen stacked).
