/* Accessibility (2026-12-17, docs/ACCESSIBILITY.md), shared by both
 * renderers: the HUD's COLOUR VISION palette (acr_vision.h) on every HUD
 * vertex, and the TEXT style (bold strokes, a drop shadow, a little
 * larger) for the 8x8 font. Included where hv() was: it defines hv(). */
#include "acr_vision.h"

static int g_hud_vision;
static int g_text_style;

void acr_hud_set_vision(int mode) { g_hud_vision = mode > 0 && mode < ACR_VISION_COUNT ? mode : 0; }
int  acr_hud_vision(void) { return g_hud_vision; }
void acr_hud_set_text_style(int style) { g_text_style = style > 0 && style < ACR_TEXT_STYLES ? style : 0; }
int  acr_hud_text_style(void) { return g_text_style; }

static acr_vtx hv(float x, float y, uint8_t r, uint8_t g, uint8_t b, uint8_t a, float u, float v) {
    if (g_hud_vision) {
        /* one-entry cache: runs of vertices share a colour */
        static int c_mode = -1;
        static uint8_t c_in[3], c_out[3];
        if (c_mode != g_hud_vision || c_in[0] != r || c_in[1] != g || c_in[2] != b) {
            c_mode = g_hud_vision;
            c_in[0] = r; c_in[1] = g; c_in[2] = b;
            c_out[0] = r; c_out[1] = g; c_out[2] = b;
            acr_vision_map(g_hud_vision, &c_out[0], &c_out[1], &c_out[2]);
        }
        r = c_out[0]; g = c_out[1]; b = c_out[2];
    }
    acr_vtx o = { x, y, 0, r, g, b, a, u, v };
    return o;
}

/* One glyph quad at (x, y), `w` x `h`. */
static int glyph_quad(acr_vtx *q, float x, float y, float w, float h, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                      float u0, float v0, float u1, float v1) {
    q[0] = hv(x, y, r, g, b, a, u0, v0);
    q[1] = hv(x + w, y, r, g, b, a, u1, v0);
    q[2] = hv(x + w, y + h, r, g, b, a, u1, v1);
    q[3] = hv(x, y, r, g, b, a, u0, v0);
    q[4] = hv(x + w, y + h, r, g, b, a, u1, v1);
    q[5] = hv(x, y + h, r, g, b, a, u0, v1);
    return 6;
}

/* The text's quads into q (room for `cap` vertices), in the TEXT style:
 * STANDARD the font as it always was; BOLD each glyph twice, one font
 * pixel apart, over a dark drop shadow; LARGE an eighth bigger (grown up
 * and left from the cell's middle, the advance unchanged so layouts stay
 * put), half a pixel bolder, over the shadow. `exact`: size 8 standard text
 * takes the atlas's exact cells (acr_hud_text's old look). */
static int text_quads(acr_vtx *q, int cap, float x, float y, const char *text, float size, uint8_t r, uint8_t g,
                      uint8_t b, uint8_t a, int exact) {
    /* the hub's small print (under 8 units) stays as drawn: bold strokes and
     * a shadow only smear letters that small */
    const int style = size < 7.5f ? 0 : g_text_style;
    const float px = size / 8.0f;   /* one font pixel */
    const float grow = style == 2 ? size / 8.0f : 0.0f;
    const float w = size + grow, h = size + grow, ox = -grow * 0.5f, oy = -grow * 0.5f;
    const float bold = style == 1 ? px : style == 2 ? px * 0.5f : 0.0f;
    const int per = style ? 4 : 1;   /* quads a glyph */
    int n = 0;
    for (const unsigned char *c = (const unsigned char *)text; *c && n + 6 * per <= cap; ++c, x += size) {
        if (*c <= 32 || *c > 126) continue;
        const int gi = *c - 33;
        float u0, v0, u1, v1;
        if (exact && !style) {
            u0 = (gi % 16) * 8 / 128.0f; v0 = (gi / 16) * 8 / 48.0f;
            u1 = u0 + 8 / 128.0f; v1 = v0 + 8 / 48.0f;
        } else {
            /* (scaled, a hair inside the glyph's cell: the edge texel can
             * otherwise round into the next glyph and draw its first column) */
            u0 = ((gi % 16) * 8 + 0.02f) / 128.0f; v0 = ((gi / 16) * 8 + 0.02f) / 48.0f;
            u1 = u0 + 7.96f / 128.0f; v1 = v0 + 7.96f / 48.0f;
        }
        if (style) {   /* the shadow first, bold too, a font pixel down and right */
            const uint8_t sa = (uint8_t)(a * 3 / 4);
            n += glyph_quad(q + n, x + ox + px, y + oy + px, w, h, 0, 0, 0, sa, u0, v0, u1, v1);
            n += glyph_quad(q + n, x + ox + px + bold, y + oy + px, w, h, 0, 0, 0, sa, u0, v0, u1, v1);
            n += glyph_quad(q + n, x + ox + bold, y + oy, w, h, r, g, b, a, u0, v0, u1, v1);
        }
        n += glyph_quad(q + n, x + ox, y + oy, w, h, r, g, b, a, u0, v0, u1, v1);
    }
    return n;
}
