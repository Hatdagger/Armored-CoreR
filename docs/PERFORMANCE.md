# Performance

Where the game's time goes, and the settings that trade looks for speed. Measured 2026-12-07 headless (Mesa's
software renderer, `tools/headless`), on Master of Arena data, in an AI vs AI fight (`--test --ai-vs-ai`) and on
the hub.

## Where the time goes

- **Game code is cheap.** Movement, AI, weapons and building the models' triangles take about 0.3 ms a frame
  (gprof). Nothing to gain there, and that code is what online play keeps in step, so it is left alone.
- **Filling pixels is the cost.** At 640x480 a fight ran at about 42 fps; at 1280x720 (3x the pixels) about 15;
  at 1920x1080 about 7. Turning 4x anti-aliasing off doubled the frame rate. (The software renderer
  exaggerates both; a phone's graphics chip gains less, but the order is the same.)
- **The hub costs more than a fight** (17 against 42 fps at 640x480): about half of it is the hangar's glow and
  steam sprites (`hangar3d.c`). Since 2026-12-17 they go in a few draws and are cut to the part that shows (below).
- Loading is quick (start to hub under half a second after the first import), memory about 155 MB, the program
  about 2 MB compressed.

## Settings (SYSTEM > SETTINGS > DISPLAY, 2026-12-07)

Looks only: none of them changes what happens in a fight, so two players with different settings stay in step
online.

| Row | Values | What it does |
| --- | --- | --- |
| 3D RESOLUTION | FULL (standard), 1080P, 720P, 480P | The fight's 3D and the hangar behind the hub are drawn at most that many lines high, then stretched over the screen; menus and the HUD stay at the screen's own size. Only when the screen is taller than the choice. Measured: 1280x720 window at 480P went from 15 to 43 fps. |
| ANTI-ALIASING | ON (standard), OFF | 4x multisampling, chosen with the window, so from the next start. At a lowered 3D RESOLUTION the 3D has none either way. |
| FRAME RATE | SCREEN'S OWN (standard), 60, 30 | At most that many frames a second. The fight still steps 22 times a second by the clock. Where the screen's refresh is a whole multiple (60 on 120 Hz, 30 on 60 Hz) the driver waits that many refreshes; otherwise a timer waits. |

`settings.toml`: `render_scale` (0-3), `anti_aliasing` (0/1), `frame_rate` (0-2). `ACR_FPS=N` (testing aid) still
wins over FRAME RATE.

## How it works

- `src/render/acr_render_scale.inc` (both back ends): `acr_render_view3d_scaled` draws into a framebuffer object
  (colour texture + 24-bit depth, 16-bit where the driver has no 24) sized to the chosen height, cleared to
  `acr_render_begin`'s colour, and stretched (linear) over the view at the next `acr_render_hud`, `view3d`,
  `begin`, `read`, `pane_save` or `acr_render_flush` (`gl_swap` in `main.c` calls it before every swap). Only the
  fight views and the hangar use it; small previews (garage, arena profiles) draw as before. Without framebuffer
  entry points (very old desktop drivers) it falls back to full size.
- `main.c` `frame_pace`: the FRAME RATE cap, after each swap.

## Drawing changes (2026-12-17, same picture)

- **Hangar sprites** (`hangar3d.c` `flush_sprites`): one draw per run of same-blend sprites (hub 796 -> 519 draws a
  frame), each an octagon cut where its puff stops changing a pixel by half a colour step. Hub 56.4 -> 53.7 ms a
  frame on the software renderer. The rest of the hub's cost is the hangar's solid faces and the glows' and steam's
  real coverage; trimming the glows further would change the look.
- **Stage in vertex buffers** (`acr_render_mesh_kept`, `src/render/acr_render_kept.inc`): the stage's faces are sent
  to the graphics chip once, not every frame; again after an area moves. `ACR_NO_KEPT=1` turns it off (to compare).
  The software renderer gains nothing from it; real chips, phones most, save the copy every frame.

## Ideas not done yet

- Everything else measured is fill (pixels drawn): 3D RESOLUTION 480P is the big lever on a weak device.

## Measuring

A headless build needs `libgl1-mesa-dev` and `libegl1-mesa-dev` installed before configuring: without them SDL3
builds with no desktop GL and the game exits at once without a message. Headless fights show a regular ~170 ms
stall every dozen frames inside Mesa's software rasterizer; it is the test renderer, not the game.
