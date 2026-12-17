/* Kept meshes (acr_render_mesh_kept in acr_render.h, 2026-12-17): a mesh that
 * stays the same from frame to frame (the stage) is copied to the graphics
 * chip once, into a vertex buffer, instead of being sent again every frame.
 * Shared by both back ends (#included after their draw()). The back end
 * provides draw_raw() reading g_kept_on (draw from the bound buffer, offsets
 * from 0) and calls kept_load() from acr_render_init.
 *
 * The buffers are looked up by the caller's vertex pointer: the caller says
 * when its vertices change (acr_render_kept_changed) and before it frees
 * them (acr_render_kept_drop). As a guard against a freed array's address
 * coming back, the count and the first and last vertex are checked too; a
 * mismatch uploads again. Without buffer entry points, with the table full
 * or while the HUD fades, it draws the ordinary way: the picture is the same
 * either way. ACR_NO_KEPT=1 (environment) turns it off, to compare. */

#define KEPT_FUNCS(X) \
    X(void, GenBuffers, (GLsizei, GLuint *)) \
    X(void, BindBuffer, (GLenum, GLuint)) \
    X(void, BufferData, (GLenum, ptrdiff_t, const void *, GLenum)) \
    X(void, DeleteBuffers, (GLsizei, const GLuint *))

#define KEPT_DECLARE(ret, name, args) typedef ret (GLAPI_ENTRY *pfn_##name) args; static pfn_##name gl##name;
KEPT_FUNCS(KEPT_DECLARE)
#undef KEPT_DECLARE

#define KEPT_ARRAY_BUFFER 0x8892
#define KEPT_STATIC_DRAW 0x88E4
#define KEPT_MAX 512

static int g_kept_ok;   /* the entry points are there */
static int g_kept_on;   /* draw_raw: the vertices come from the bound buffer */
static struct {
    const acr_vtx *v;
    int count;
    GLuint buf;
    acr_vtx first, last;
} g_kept[KEPT_MAX];

static void kept_load(acr_getproc getproc) {
    int ok = 1;
#define KEPT_LOAD(ret, name, args) { \
        void *p_ = getproc("gl" #name); \
        if (!p_) p_ = getproc("gl" #name "ARB"); \
        memcpy(&gl##name, &p_, sizeof p_); if (!p_) ok = 0; }
    KEPT_FUNCS(KEPT_LOAD)
#undef KEPT_LOAD
    const char *off = getenv("ACR_NO_KEPT");
    g_kept_ok = ok && !(off && off[0] == '1');
}

static int kept_find(const void *v) {
    for (int i = 0; i < KEPT_MAX; ++i)
        if (g_kept[i].v == v && g_kept[i].buf) return i;
    return -1;
}

void acr_render_kept_changed(const void *v) {
    const int i = kept_find(v);
    if (i >= 0) g_kept[i].count = -1;   /* uploaded again at the next draw */
}

void acr_render_kept_drop(const void *v) {
    const int i = kept_find(v);
    if (i < 0) return;
    glDeleteBuffers(1, &g_kept[i].buf);
    memset(&g_kept[i], 0, sizeof g_kept[i]);
}

void acr_render_mesh_kept(const acr_vtx *v, int count, uint32_t texture, int flags) {
    if (count <= 0) return;
    if (!g_kept_ok || g_hud_fade < 1.0f) { acr_render_mesh(v, count, texture, flags); return; }
    int i = kept_find(v);
    if (i < 0) {
        for (int k = 0; k < KEPT_MAX && i < 0; ++k)
            if (!g_kept[k].buf) i = k;
        if (i < 0) { acr_render_mesh(v, count, texture, flags); return; }
        glGenBuffers(1, &g_kept[i].buf);
        if (!g_kept[i].buf) { acr_render_mesh(v, count, texture, flags); return; }
        g_kept[i].v = v;
        g_kept[i].count = -1;
    }
    glBindBuffer(KEPT_ARRAY_BUFFER, g_kept[i].buf);
    if (g_kept[i].count != count || memcmp(&g_kept[i].first, &v[0], sizeof v[0]) ||
        memcmp(&g_kept[i].last, &v[count - 1], sizeof v[0])) {
        glBufferData(KEPT_ARRAY_BUFFER, (ptrdiff_t)sizeof(acr_vtx) * count, v, KEPT_STATIC_DRAW);
        g_kept[i].count = count;
        g_kept[i].first = v[0];
        g_kept[i].last = v[count - 1];
    }
    g_kept_on = 1;
    acr_render_mesh(NULL, count, texture, flags);
    g_kept_on = 0;
    glBindBuffer(KEPT_ARRAY_BUFFER, 0);
}
