/* HEAT HAZE (SYSTEM > SETTINGS > GRAPHICS, 2026-12-08; docs/GRAPHICS.md):
 * hot air shimmering behind boosters and at the barrels of energy weapons.
 *
 * No shaders needed, so it works on the desktop's fixed-function OpenGL
 * 2.1 as on GLES: the part of the 3D view round the spots is copied into
 * a texture (glCopyTexSubImage2D, one box a frame, never the whole view
 * unless the spots cover it), then drawn back over each spot as a small
 * grid whose texture corners are nudged by a couple of pixels with moving
 * sine waves. The grid fades to nothing at its rim and its nudges go to
 * zero there too, so the edge never shows. Drawn before the HUD, so text
 * and marks stay sharp on a 480-line CRT.
 *
 * Shared by both back ends (acr_render_gl.c, acr_render_gles.c), which
 * provide before including it: GetIntegerv and CopyTexSubImage2D in their
 * GL_FUNCS, draw(), g_fb_on (acr_render_scale.inc), and
 *   haze_matrices(proj, mv)  the current 3D view's matrices
 *   haze_state_begin/end()   identity matrices (the grid is given in
 *                            normalised device coordinates), no fog, no
 *                            depth writes, alpha blending; and back.
 * ACR_HAZE_CUSTOM_GRAB: the back end brings its own haze_grab (GLES 3
 * can't copy from a multisampled window: it resolves with a blit). */

#define GL_VIEWPORT 0x0BA2
#define HAZE_GRID 6                       /* cells across a spot's grid */

static GLuint g_haze_tex;
static int g_haze_tw, g_haze_th;          /* its size (the view's) */
static GLenum g_haze_fmt;                 /* and the internal format it was made with */
static int g_haze_ox, g_haze_oy;          /* where the view's corner is in it (0, 0 but for the GLES blit) */

/* Copy the box (x, y, w, h: pixels inside the view vp) into g_haze_tex,
 * made the view's size so a texel is a pixel (non-power-of-two sizes are
 * fine with clamping and no mipmaps, GLES 2 included). 0: can't, skip. */
static void haze_tex_size(int vw, int vh, GLenum internal, GLenum format, GLenum type) {
    if (!g_haze_tex) glGenTextures(1, &g_haze_tex);
    glBindTexture(GL_TEXTURE_2D, g_haze_tex);
    if (g_haze_tw == vw && g_haze_th == vh && g_haze_fmt == internal) return;
    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)internal, vw, vh, 0, format, type, NULL);
    g_haze_fmt = internal;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    g_haze_tw = vw; g_haze_th = vh;
}
#ifndef ACR_HAZE_CUSTOM_GRAB
static int haze_grab(const GLint vp[4], int x, int y, int w, int h) {
    haze_tex_size(vp[2], vp[3], GL_RGB, GL_RGB, GL_UNSIGNED_BYTE);
    g_haze_ox = g_haze_oy = 0;
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, x, y, vp[0] + x, vp[1] + y, w, h);
    return 1;
}
#endif

static void haze_mul(const float m[16], const float v[4], float o[4]) {
    for (int r = 0; r < 4; ++r) o[r] = m[r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * v[3];
}

void acr_render_haze(const acr_haze *hz, int count, float t) {
    if (!hz || count <= 0) return;
    GLint vp[4] = { 0, 0, 0, 0 };
    glGetIntegerv(GL_VIEWPORT, vp);
    const int vw = vp[2], vh = vp[3];
    if (vw < 16 || vh < 16) return;
    float proj[16], mv[16];
    haze_matrices(proj, mv);
    const float px = (float)vh / 480.0f;   /* one 480-line pixel in this view's pixels */
    struct { float cx, cy, z, r, amp, seed; } s[ACR_HAZE_MAX];
    int n = 0;
    float bx0 = (float)vw, by0 = (float)vh, bx1 = 0.0f, by1 = 0.0f;
    for (int i = 0; i < count && n < ACR_HAZE_MAX; ++i) {
        if (hz[i].strength <= 0.0f || hz[i].radius <= 0.0f) continue;
        const float w4[4] = { hz[i].p[0], hz[i].p[1], hz[i].p[2], 1.0f };
        float e[4], c[4];
        haze_mul(mv, w4, e);
        haze_mul(proj, e, c);
        if (c[3] < 1.0f) continue;                       /* behind the eye, or at it */
        const float nz = c[2] / c[3];
        if (nz < -1.0f || nz > 1.0f) continue;
        const float cx = (c[0] / c[3] * 0.5f + 0.5f) * (float)vw, cy = (c[1] / c[3] * 0.5f + 0.5f) * (float)vh;
        float r = hz[i].radius * proj[5] / c[3] * (float)vh * 0.5f;
        if (r < 4.0f * px) continue;                     /* too small to see */
        if (r > (float)vh * 0.22f) r = (float)vh * 0.22f;   /* right in the camera: no big swirl */
        float amp = r * 0.06f;
        if (amp > 2.5f * px) amp = 2.5f * px;
        amp *= hz[i].strength > 1.0f ? 1.0f : hz[i].strength;
        if (amp < 0.3f) continue;
        if (cx + r < 0.0f || cx - r > (float)vw || cy + r < 0.0f || cy - r > (float)vh) continue;
        s[n].cx = cx; s[n].cy = cy; s[n].z = nz; s[n].r = r; s[n].amp = amp; s[n].seed = hz[i].seed;
        const float m = r + amp + 2.0f;
        if (cx - m < bx0) bx0 = cx - m;
        if (cy - m < by0) by0 = cy - m;
        if (cx + m > bx1) bx1 = cx + m;
        if (cy + m > by1) by1 = cy + m;
        ++n;
    }
    if (!n) return;
    const int x0 = bx0 < 0.0f ? 0 : (int)bx0, y0 = by0 < 0.0f ? 0 : (int)by0;
    const int x1 = bx1 > (float)vw ? vw : (int)bx1 + 1, y1 = by1 > (float)vh ? vh : (int)by1 + 1;
    if (x1 - x0 < 2 || y1 - y0 < 2) return;
    if (!haze_grab(vp, x0, y0, x1 - x0, y1 - y0)) return;

    static acr_vtx buf[ACR_HAZE_MAX * HAZE_GRID * HAZE_GRID * 6];
    int nv = 0;
    const float iw = 1.0f / (float)vw, ih = 1.0f / (float)vh;
    const float tiw = 1.0f / (float)g_haze_tw, tih = 1.0f / (float)g_haze_th;
    for (int i = 0; i < n; ++i) {
        acr_vtx g[HAZE_GRID + 1][HAZE_GRID + 1];
        for (int gy = 0; gy <= HAZE_GRID; ++gy)
            for (int gx = 0; gx <= HAZE_GRID; ++gx) {
                const float fx = -1.0f + 2.0f * (float)gx / HAZE_GRID, fy = -1.0f + 2.0f * (float)gy / HAZE_GRID;
                float f = 1.0f - sqrtf(fx * fx + fy * fy);
                f = f <= 0.0f ? 0.0f : f * f * (3.0f - 2.0f * f);   /* smooth to nothing at the rim */
                const float sd = s[i].seed;
                /* two slow crossing waves, the vertical one drifting up as hot air rises */
                const float dx = s[i].amp * f * sinf(fy * 4.3f + t * 7.1f + sd);
                const float dy = s[i].amp * f * sinf(fx * 3.7f - t * 9.3f + sd * 1.7f);
                const float x = s[i].cx + fx * s[i].r, y = s[i].cy + fy * s[i].r;
                const float a = f * 1.6f > 1.0f ? 255.0f : 255.0f * f * 1.6f;
                acr_vtx o = { x * iw * 2.0f - 1.0f, y * ih * 2.0f - 1.0f, s[i].z, 255, 255, 255, (uint8_t)a,
                              (g_haze_ox + x + dx) * tiw, (g_haze_oy + y + dy) * tih };
                g[gy][gx] = o;
            }
        for (int gy = 0; gy < HAZE_GRID; ++gy)
            for (int gx = 0; gx < HAZE_GRID; ++gx) {
                const acr_vtx *a = &g[gy][gx], *b = &g[gy][gx + 1], *c = &g[gy + 1][gx + 1], *d = &g[gy + 1][gx];
                if (!a->a && !b->a && !c->a && !d->a) continue;   /* the corners, outside the circle */
                buf[nv++] = *a; buf[nv++] = *b; buf[nv++] = *c;
                buf[nv++] = *a; buf[nv++] = *c; buf[nv++] = *d;
            }
    }
    haze_state_begin();
    draw(GL_TRIANGLES, buf, nv, g_haze_tex);
    haze_state_end();
}
