/* A small renderer shaped like the hardware the game targets: textured,
 * vertex-coloured triangles with depth, fog and blending, plus a HUD layer.
 * Lighting is not done here: the engine lights vertices on the CPU the way
 * the PS1 did (acr_light.h), so every platform shows the same picture and a
 * back end only has to draw. The PC back end is OpenGL 2.1 (fixed
 * function), close to what the original Xbox offers.
 *
 * Coordinates: the 3D view uses the engine's world (y up). The HUD is laid
 * out on a 480-high grid whose width follows the screen (640 at 4:3, ~853
 * at 16:9), drawn at full resolution. */
#ifndef ACR_RENDER_H
#define ACR_RENDER_H

#include <stdint.h>

typedef struct acr_vtx {
    float x, y, z;
    uint8_t r, g, b, a;
    float u, v;
} acr_vtx;

typedef struct acr_fog {
    float start, end;          /* distance from the camera; end <= start = no fog */
    uint8_t r, g, b;
} acr_fog;

typedef void *(*acr_getproc)(const char *name);

/* Loads the GL functions it needs. 0 on failure. */
int  acr_render_init(acr_getproc getproc);

/* Start a frame at the drawable's pixel size; clears it. */
void acr_render_begin(int pixel_w, int pixel_h, uint8_t r, uint8_t g, uint8_t b);

/* 3D view in a pixel rectangle (origin top left): column-major 4x4
 * projection and view matrices. Clears depth inside it. */
void acr_render_view3d(int x, int y, int w, int h, const float proj[16], const float view[16], const acr_fog *fog);
void acr_render_tris(const acr_vtx *v, int count, uint32_t texture);
void acr_render_lines(const acr_vtx *v, int count);

/* Model triangles the PS1 way: with ACR_MESH_PS1_TEXEL a vertex colour of
 * 128 shows the texel as it is (texel x colour / 128, up to twice as
 * bright); see-through texels (alpha 0) are skipped. ACR_MESH_SEMI blends
 * without writing depth (draw these after the solid ones). */
enum { ACR_MESH_PS1_TEXEL = 1, ACR_MESH_SEMI = 2, ACR_MESH_OVERLAY = 4, ACR_MESH_ADD = 8, ACR_MESH_SHADOW = 16 };
/* ACR_MESH_OVERLAY: faces lying on top of others in the same plane (a
 * model's second layer, which the PS1 simply drew later) are pulled toward
 * the eye in depth so they always show over the face below instead of
 * flickering through it.
 * ACR_MESH_LAYER(n) (2026-12-24): the same for a stack of such faces (an
 * imported stage's floor can be three or four decals deep): layer n is
 * pulled n steps, so each shows over the one below it (n 1..
 * ACR_MESH_LAYER_MAX; ACR_MESH_OVERLAY alone = layer 1). */
#define ACR_MESH_LAYER_SHIFT 5
#define ACR_MESH_LAYER_MAX 6
#define ACR_MESH_LAYER(n) ((n) << ACR_MESH_LAYER_SHIFT)
/* ACR_MESH_ADD: the PS1's additive blend (screen + colour x alpha) for
 * glows, fire and sparks; no depth writes and no fog (fog would add the
 * fog colour where the sprite is see-through).
 * ACR_MESH_SHADOW (2026-12-07, SETTINGS > GRAPHICS > SHADOWS): a model
 * flattened onto the floor, see-through by its alpha; it writes depth and
 * tests LESS, so where its faces overlap a pixel is darkened only once. */
void acr_render_mesh(const acr_vtx *v, int count, uint32_t texture, int flags);
/* The same, for a mesh that stays as it is from frame to frame (the stage,
 * 2026-12-17): copied to the graphics chip once (a vertex buffer, found by
 * the pointer v) instead of every frame. Call acr_render_kept_changed(v)
 * after changing its vertices and acr_render_kept_drop(v) before freeing
 * them. Falls back to acr_render_mesh where buffers aren't available. */
void acr_render_mesh_kept(const acr_vtx *v, int count, uint32_t texture, int flags);
void acr_render_kept_changed(const void *v);
void acr_render_kept_drop(const void *v);
/* The stage's sky: textured faces drawn PS1-style around the eye (moved
 * with it), behind everything else (no depth, no fog). Call right after
 * acr_render_view3d, before the stage. */
void acr_render_sky(const acr_vtx *v, int count, uint32_t texture, const float eye[3]);

/* HEAT HAZE (2026-12-08, SETTINGS > GRAPHICS; docs/GRAPHICS.md): the
 * picture shimmers round each spot (world, y up) as if seen through hot
 * air. Call inside the 3D view, after everything in it is drawn and
 * before the HUD (so the HUD is never bent). The back end copies only the
 * screen box round the spots (one copy a frame) and draws it back over a
 * small wavy grid per spot, faded out at the edge; the bend is at most
 * about 2.5 pixels at 480 lines, scaled with the view's height. Spots
 * behind something solid are hidden by it (depth tested at the spot).
 * strength 0..1; seed keeps neighbouring spots from waving in step. Up to
 * ACR_HAZE_MAX spots; time_s a running clock in seconds. */
#define ACR_HAZE_MAX 24
typedef struct acr_haze { float p[3], radius, strength, seed; } acr_haze;
void acr_render_haze(const acr_haze *spots, int count, float time_s);

/* HUD over a pixel rectangle; returns the HUD grid width for that rectangle
 * (the height is always 480). */
float acr_render_hud(int x, int y, int w, int h);
/* Everything drawn on the HUD from here on see-through by f (0 hidden .. 1
 * as drawn), until the next acr_render_hud / acr_render_view3d /
 * acr_render_begin, which put it back to 1 (the fight intro's HUD fade-in). */
void  acr_hud_fade(float f);
void  acr_hud_rect(float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int filled);
void  acr_hud_line(float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/* A line in the PS1's additive blend (screen + colour), `width` HUD units
 * across (0 = a hairline): the aiming guide's dashes. */
void  acr_hud_line_add(float x0, float y0, float x1, float y1, uint8_t r, uint8_t g, uint8_t b, float width);
/* Accessibility (SYSTEM > ACCESSIBILITY, 2026-12-17; docs/ACCESSIBILITY.md):
 * COLOUR VISION, an ACR_VISION_* palette (acr_vision.h) every HUD colour
 * goes through from here on (0 standard), and the TEXT style for both text
 * calls below: 0 STANDARD, 1 BOLD (doubled strokes over a drop shadow),
 * 2 LARGE (an eighth bigger, the same advance, a little bolder, shadowed). */
enum { ACR_TEXT_STANDARD, ACR_TEXT_BOLD, ACR_TEXT_LARGE, ACR_TEXT_STYLES };
void  acr_hud_set_vision(int mode);
int   acr_hud_vision(void);
void  acr_hud_set_text_style(int style);
int   acr_hud_text_style(void);
void  acr_hud_text(float x, float y, const char *text, uint8_t r, uint8_t g, uint8_t b);
/* The same font at `size` HUD units a glyph (acr_hud_text is 8), see-through by `a`. */
void  acr_hud_text_size(float x, float y, const char *text, float size, uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/* Part of a texture on the HUD: texels (u, v, tw, th) of a tex_w x tex_h
 * texture drawn into (x, y, w, h), tinted by the colour (white = as is).
 * Blend as the PS1 does: ACR_HUD_ALPHA the texture's alpha (a = colour
 * alpha), ACR_HUD_ADD screen + colour, ACR_HUD_HALF half screen + half
 * colour. texture 0 = a filled box in that blend. */
enum { ACR_HUD_ALPHA = 0, ACR_HUD_ADD = 1, ACR_HUD_HALF = 2 };
void  acr_hud_sprite(uint32_t texture, int tex_w, int tex_h, float u, float v, float tw, float th,
                     float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a, int blend);
/* The same, turned by quarter turns (1 anticlockwise, 2 half, 3 clockwise). */
void  acr_hud_sprite_turned(uint32_t texture, int tex_w, int tex_h, float u, float v, float tw, float th,
                            float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                            int blend, int turns);

/* Textures: RGBA8 pixels. `nearest` 1 keeps the sharp PS1 look; 2 is that
 * up close with mipmaps further off (no shimmer in the distance); 3 is 2
 * repeating (GL_REPEAT; power-of-two sizes only, for GLES 2). */
uint32_t acr_render_texture(const uint8_t *rgba, int w, int h, int nearest);

/* 3D RESOLUTION (2026-12-07): acr_render_view3d_scaled draws like
 * acr_render_view3d, but when max_h (acr_render_set_scale; 0 = off) is
 * smaller than the view's height, into a picture max_h pixels high that is
 * stretched over the view once the 3D is done (at the next acr_render_hud,
 * view3d, begin, read, pane save or acr_render_flush). For the big views
 * only (a fight, the hangar): the picture starts as acr_render_begin's
 * colour, so whatever was drawn under the view first is covered. Without
 * framebuffer support in the driver it is plain acr_render_view3d. Call
 * acr_render_flush before showing the frame. */
void acr_render_set_scale(int max_h);
void acr_render_view3d_scaled(int x, int y, int w, int h, const float proj[16], const float view[16], const acr_fog *fog);
void acr_render_flush(void);

/* Read the frame back (RGBA, bottom row first), for tests and screenshots. */
void acr_render_read(int w, int h, uint8_t *rgba);

/* Panes (split screen hubs: two players' menus in one window). While a
 * pane is on, the screen draws as if the pane were the whole window: give
 * acr_render_begin / acr_render_view3d / acr_render_hud the pane's size and
 * rects inside it; only the pane is cleared and drawn. x, y: the pane's top
 * left in the window, in pixels; window_h: the window's height.
 * acr_render_pane_save keeps the pane's picture (slot 0 or 1);
 * acr_render_pane_show (pane off) draws a kept picture into a rect of the
 * window. With no pane on, set the size again with acr_render_begin or
 * leave it: acr_render_hud works on the last begin's window. */
void acr_render_pane(int on, int x, int y, int w, int h, int window_h);
void acr_render_size(int pixel_w, int pixel_h);   /* the window's size, without clearing it */
void acr_render_pane_save(int slot);
void acr_render_pane_show(int slot, int x, int y, int w, int h);

/* Matrix helpers (column-major). */
void acr_mat_perspective(float out[16], float fov_y_rad, float aspect, float near_z, float far_z);
void acr_mat_look(float out[16], const float eye[3], const float fwd[3], const float up[3]);

#endif
