/* 3D RESOLUTION (SYSTEM > SETTINGS > DISPLAY, 2026-12-07): the big 3D
 * views (a fight, the hangar behind the hub) can be drawn into a smaller
 * picture, at most `g_scale_h` pixels high, which is then stretched over
 * the view's rectangle. Menus and the HUD are still drawn at the screen's
 * own size, so text stays sharp. Fewer pixels is what makes it faster: the
 * game's frame time is almost all filling pixels (measured 2026-12-07,
 * docs/PERFORMANCE.md).
 *
 * Shared by both back ends (acr_render_gl.c, acr_render_gles.c), which
 * provide before including it: the framebuffer entry points (loaded by
 * scale_load; any missing = feature off, the 3D is drawn at full size as
 * before), draw(), set_rect(), g_w / g_h / g_pane_*, and
 * scale_view3d_state() (the 3D state acr_render_view3d sets, minus the
 * rectangle) and scale_blit_state() (identity matrices, no fog, no depth
 * test, no blending, for the stretch). */

#define GL_FRAMEBUFFER 0x8D40
#define GL_RENDERBUFFER 0x8D41
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_DEPTH_COMPONENT16 0x81A5
#define GL_DEPTH_COMPONENT24 0x81A6

#define FB_FUNCS(X) \
    X(void, GenFramebuffers, (GLsizei, GLuint *)) \
    X(void, BindFramebuffer, (GLenum, GLuint)) \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(GLenum, CheckFramebufferStatus, (GLenum)) \
    X(void, GenRenderbuffers, (GLsizei, GLuint *)) \
    X(void, BindRenderbuffer, (GLenum, GLuint)) \
    X(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) \
    X(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))

#define FB_DECLARE(ret, name, args) typedef ret (GLAPI_ENTRY *pfn_##name) args; static pfn_##name gl##name;
FB_FUNCS(FB_DECLARE)
#undef FB_DECLARE

static int g_fb_ok;            /* the framebuffer entry points are there */
static int g_scale_h;          /* 0: full size; else the 3D picture's height at most */
static GLuint g_fb, g_fb_tex, g_fb_depth;
static int g_fb_w, g_fb_h;     /* the picture's size now (0 = not made yet, or failed) */
static int g_fb_bad;           /* making it failed once: stay at full size */
static int g_fb_on;            /* 3D is going into the picture right now */
static int g_fb_rect[4];       /* where it goes: x, GL y (bottom up), w, h in the window */
static uint8_t g_clear_rgb[3]; /* acr_render_begin's colour (the picture starts as it) */

static void scale_load(acr_getproc getproc) {
    int ok = 1;
    /* desktop OpenGL 2.1 has them as ARB_framebuffer_object (same names) or
     * EXT_framebuffer_object (EXT names); GLES 2 has them in the core */
#define FB_LOAD(ret, name, args) { \
        void *p_ = getproc("gl" #name); \
        if (!p_) p_ = getproc("gl" #name "EXT"); \
        memcpy(&gl##name, &p_, sizeof p_); if (!p_) ok = 0; }
    FB_FUNCS(FB_LOAD)
#undef FB_LOAD
    g_fb_ok = ok;
}

static void scale_set_clear(uint8_t r, uint8_t g, uint8_t b) { g_clear_rgb[0] = r; g_clear_rgb[1] = g; g_clear_rgb[2] = b; }

void acr_render_set_scale(int max_h) { g_scale_h = max_h > 0 ? max_h : 0; }

/* Make (or remake at a new size) the picture: a colour texture and a depth
 * buffer. 0 when the driver turns it down. */
static int scale_make(int w, int h) {
    if (g_fb_bad) return 0;
    if (g_fb && g_fb_w == w && g_fb_h == h) return 1;
    if (!g_fb) {
        glGenFramebuffers(1, &g_fb);
        glGenTextures(1, &g_fb_tex);
        glGenRenderbuffers(1, &g_fb_depth);
    }
    glBindTexture(GL_TEXTURE_2D, g_fb_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, g_fb);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_fb_tex, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, g_fb_depth);
    /* 24-bit depth where the driver has it (the hangar's far plane is far
     * off: 16 bits can fight), else 16 (every GLES 2) */
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_fb_depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_fb_depth);
    }
    const int ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok) { g_fb_bad = 1; g_fb_w = g_fb_h = 0; return 0; }
    g_fb_w = w; g_fb_h = h;
    return 1;
}

/* Stretch the finished picture over its rectangle in the window. Called
 * before anything else is drawn: acr_render_hud, acr_render_view3d,
 * acr_render_begin, acr_render_read, acr_render_pane_save, and
 * acr_render_flush (before the frame is shown). */
static void scale_resolve(void) {
    if (!g_fb_on) return;
    g_fb_on = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(g_fb_rect[0], g_fb_rect[1], g_fb_rect[2], g_fb_rect[3]);
    glScissor(g_fb_rect[0], g_fb_rect[1], g_fb_rect[2], g_fb_rect[3]);
    glEnable(GL_SCISSOR_TEST);
    scale_blit_state();
    acr_vtx q[6];
    static const float k[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int i = 0; i < 6; ++i) {
        acr_vtx o = { k[i][0], k[i][1], 0, 255, 255, 255, 255, k[i][0] > 0 ? 1.0f : 0.0f, k[i][1] > 0 ? 1.0f : 0.0f };
        q[i] = o;
    }
    draw(GL_TRIANGLES, q, 6, g_fb_tex);
    glEnable(GL_BLEND);
}

void acr_render_flush(void) { scale_resolve(); }

/* acr_render_view3d, into the smaller picture when 3D RESOLUTION asks for
 * one and the view is taller than it; else exactly acr_render_view3d. */
void acr_render_view3d_scaled(int x, int y, int w, int h, const float proj[16], const float view[16], const acr_fog *fog) {
    if (!g_fb_ok || g_scale_h <= 0 || h <= g_scale_h || w <= 0 || g_fb_bad) {
        acr_render_view3d(x, y, w, h, proj, view, fog);
        return;
    }
    int rx = x, ry = y;
    if (g_pane_on) { rx += g_pane_x; ry += g_pane_y; }
    const int gy = (g_pane_on ? g_pane_win_h : g_h) - (ry + h);
    const int same = g_fb_on && g_fb_rect[0] == rx && g_fb_rect[1] == gy && g_fb_rect[2] == w && g_fb_rect[3] == h;
    if (!same) {
        scale_resolve();
        const int sh = g_scale_h, sw = (int)((long)w * sh / h) > 0 ? (int)((long)w * sh / h) : 1;
        if (!scale_make(sw, sh)) {
            acr_render_view3d(x, y, w, h, proj, view, fog);
            return;
        }
        g_fb_rect[0] = rx; g_fb_rect[1] = gy; g_fb_rect[2] = w; g_fb_rect[3] = h;
        glBindFramebuffer(GL_FRAMEBUFFER, g_fb);
        g_fb_on = 1;
        glViewport(0, 0, g_fb_w, g_fb_h);
        glScissor(0, 0, g_fb_w, g_fb_h);
        glEnable(GL_SCISSOR_TEST);
        glDepthMask(1);
        glClearColor(g_clear_rgb[0] / 255.0f, g_clear_rgb[1] / 255.0f, g_clear_rgb[2] / 255.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    } else {
        glDepthMask(1);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
    scale_view3d_state(proj, view, fog);
}
