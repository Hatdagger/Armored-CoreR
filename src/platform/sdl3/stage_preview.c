#include "stage_preview.h"
#include "demo_stage.h"
#include "ui_style.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "acr_render.h"

/* Stages shown so far, kept loaded (a stage's textures stay with GL once
 * made, so loading one again would only add more). The pickers offer eight
 * at most. */
#define PREVIEW_MAX 12
#define RETRY_MS 5000      /* a stage the import lacked is looked for again after this */
#define TURN_S 150.0f      /* one full circle of the camera (slow: owner, 2026-12-02) */
#define SWAY_S 50.0f       /* one sway back and forth, indoors */
#define NEAR 0.45f         /* how far out the camera sits, of the full framing (owner: "much closer") */

typedef struct preview {
    int used, id, mirror, ok;
    Uint64 tried_ms;
    demo_stage s;
    float focus[3];        /* the drawn world: x, y up, z */
    float floor_y;         /* game axes (y down) */
    float radius;
    float pull;            /* 0..1 of the way out to the ring (eased) */
    Uint64 last_ms;
} preview;

static preview g_p[PREVIEW_MAX];
static const char *g_dir = "";
static int g_pw = 640, g_ph = 480;

void stage_preview_set_dir(const char *import_dir) { g_dir = import_dir ? import_dir : ""; }
void stage_preview_set_screen(int pixel_w, int pixel_h) {
    if (pixel_w > 0 && pixel_h > 0) { g_pw = pixel_w; g_ph = pixel_h; }
}

/* Where to look and how far out: the middle of the two starts, on their
 * floor; out to the inner square or past the starts, whichever is wider. */
static void frame(preview *p) {
    const demo_stage *s = &p->s;
    const float ax = (float)s->start[0][0], az = (float)s->start[0][2];
    const float bx = (float)s->start[1][0], bz = (float)s->start[1][2];
    p->focus[0] = (ax + bx) * 0.5f;
    p->focus[2] = (az + bz) * 0.5f;
    p->floor_y = ((float)s->start[0][1] + (float)s->start[1][1]) * 0.5f;
    p->focus[1] = -p->floor_y;
    const float dx = bx - ax, dz = bz - az, apart = SDL_sqrtf(dx * dx + dz * dz);
    float r = (float)s->half;
    if (r < apart * 0.75f) r = apart * 0.75f;
    if (r < 3000.0f) r = 3000.0f;
    p->radius = r;
    p->pull = 1.0f;
}

static preview *get(int id) {
    const int mirror = demo_stage_mirror;
    preview *free_ = NULL, *oldest = NULL;
    for (int i = 0; i < PREVIEW_MAX; ++i) {
        preview *p = &g_p[i];
        if (p->used && p->id == id && p->mirror == mirror) {
            if (!p->ok && SDL_GetTicks() - p->tried_ms > RETRY_MS) break;   /* look again below */
            return p;
        }
        if (!p->used && !free_) free_ = p;
        if (p->used && !p->ok && !oldest) oldest = p;   /* a failed look can be reused */
    }
    preview *p = NULL;
    for (int i = 0; i < PREVIEW_MAX; ++i)
        if (g_p[i].used && g_p[i].id == id && g_p[i].mirror == mirror) p = &g_p[i];
    if (!p) p = free_ ? free_ : oldest;
    if (!p) return NULL;   /* full of loaded stages (the pickers never get here) */
    if (p->ok) demo_stage_free(&p->s);
    memset(p, 0, sizeof *p);
    p->used = 1;
    p->id = id;
    p->mirror = mirror;
    p->tried_ms = SDL_GetTicks();
    /* Loading sets the fights' map side; the preview mustn't change it. */
    const int was = acr_gen1_world_mirror;
    p->ok = g_dir[0] && demo_stage_load(g_dir, id, &p->s);
    acr_gen1_world_mirror = was;
    if (p->ok) frame(p);
    return p;
}

static void frame_box(float x, float y, float w, float h) {
    acr_hud_rect(x - 1, y - 1, w + 2, h + 2, 0x8f, 0x8a, 0x80, 255, 0);
}

static void centred(float x, float y, float w, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    acr_hud_text(x + w * 0.5f - 4.0f * (float)SDL_strlen(t), y, t, r, g, b);
}

/* The open test floor: no stage files, a grid in perspective. */
static void draw_floor(float x, float y, float w, float h) {
    acr_hud_rect(x, y, w, h, 10, 14, 18, 255, 1);
    const float hy = y + h * 0.38f, cx = x + w * 0.5f;
    for (int i = -8; i <= 8; ++i) {
        const float tx = cx + (float)i * w * 0.03f;
        float bx = cx + (float)i * w * 0.16f, by = y + h;
        if (bx < x || bx > x + w) {   /* kept inside the box: stopped at its side */
            const float edge = bx < x ? x : x + w;
            by = hy + (by - hy) * (edge - tx) / (bx - tx);
            bx = edge;
        }
        acr_hud_line(tx, hy, bx, by, 0x2f, 0x6b, 0x54, 255);
    }
    for (int i = 0; i < 7; ++i) {
        const float f = (float)i / 6.0f, ly = hy + (y + h - hy) * f * f;
        acr_hud_line(x, ly, x + w, ly, 0x2f, 0x6b, 0x54, 255);
    }
    centred(x, y + h * 0.18f, w, "OPEN TEST FLOOR", UI_WHITE);
}

void stage_preview_draw(int id, float x, float y, float w, float h) {
    if (w < 8 || h < 8) return;
    if (id == 0) { draw_floor(x, y, w, h); frame_box(x, y, w, h); return; }
    acr_hud_rect(x, y, w, h, 10, 14, 18, 255, 1);   /* behind stages with no sky */
    preview *p = get(id);
    if (!p || !p->ok) {
        centred(x, y + h * 0.5f - 12, w, "NO PREVIEW", UI_DIM);
        centred(x, y + h * 0.5f + 4, w, "RE-IMPORT YOUR DISC", UI_DIM);
        frame_box(x, y, w, h);
        return;
    }
    const float s = (float)g_ph / 480.0f;
    const int px = (int)(x * s), py = (int)(y * s), pw = (int)(w * s), ph = (int)(h * s);
    if (pw < 4 || ph < 4) return;

    /* The eye on a ring around the middle, high up, turning slowly; pulled
     * in when a wall or a roof is between it and the middle. */
    const Uint64 now = SDL_GetTicks();
    const float dt = p->last_ms ? (float)(now - p->last_ms) / 1000.0f : 0.0f;
    p->last_ms = now;
    const float t = (float)now / 1000.0f;
    const float ang = t * 6.2831853f / TURN_S;
    /* Close in on the middle; Snow Bunkers and Ocean Platform a little
     * wider (owner, 2026-12-03: closer than before, not as close as the rest). */
    const int wide = id == 32 || id == 39;
    const float near = wide ? 0.75f : NEAR;
    const float ring = p->radius * 0.85f * near, high = p->radius * 0.7f * (wide ? 0.85f : 0.6f);
    const acr_gen1_stage *cs = &p->s.collision;
    float eye[3], look[3] = { p->focus[0], p->focus[1] + 200.0f, p->focus[2] };
    /* A roof straight over the middle: indoors. */
    float roof = 0;
    {
        /* Indoors when a ceiling covers most of the floor around the middle
         * (one structure over the middle, as on Ocean Platform, isn't a roof). */
        int found = 0;
        for (int i = 0; i < 5; ++i) {
            const float a = (float)i * 1.5707963f, rr = i ? p->radius * 0.5f : 0.0f;
            int32_t cy;
            if (acr_gen1_stage_ceiling(cs, (int32_t)(p->focus[0] + SDL_sinf(a) * rr), (int32_t)(p->focus[2] + SDL_cosf(a) * rr),
                                       (int32_t)p->floor_y - 300, &cy) && (float)-cy < p->focus[1] + p->radius * 0.7f) {
                ++found;
                if (!roof || (float)-cy > roof) roof = (float)-cy;
            }
        }
        if (found < 3) roof = 0;
    }
    if (roof) {
        /* Indoors: from behind player 1's start, under the roof, across at
         * player 2's, swaying a little side to side. */
        const demo_stage *st = &p->s;
        const float sx = (float)st->start[0][0], sz = (float)st->start[0][2];
        float dx = sx - p->focus[0], dz = sz - p->focus[2];
        const float d = SDL_sqrtf(dx * dx + dz * dz);
        if (d > 1) { dx /= d; dz /= d; } else { dx = 0; dz = -1; }
        const float sway = SDL_sinf(t * 6.2831853f / SWAY_S) * 0.35f, c = SDL_cosf(sway), sn = SDL_sinf(sway);
        const float rx = dx * c - dz * sn, rz = dx * sn + dz * c;
        const float back = (d * 1.35f + 800.0f) * near;
        eye[0] = p->focus[0] + rx * back;
        eye[2] = p->focus[2] + rz * back;
        eye[1] = p->focus[1] + (roof - p->focus[1]) * 0.6f;
        if (eye[1] < p->focus[1] + 300.0f) eye[1] = p->focus[1] + 300.0f;
        look[1] = p->focus[1] + (eye[1] - p->focus[1]) * 0.5f;
        /* not through the back wall: checked from player 1's start (a pillar
         * in the middle would stop it at once) */
        const int32_t a[3] = { (int32_t)sx, (int32_t)-eye[1], (int32_t)sz },
                      b[3] = { (int32_t)eye[0], (int32_t)-eye[1], (int32_t)eye[2] };
        int32_t hit;
        if (acr_gen1_stage_segment(cs, a, b, &hit)) {
            const float f = (float)(hit > 60 ? hit - 60 : 0) / 1024.0f;
            eye[0] = sx + (eye[0] - sx) * f;
            eye[2] = sz + (eye[2] - sz) * f;
        }
    } else {
        /* Open stages: on a ring around the middle, high up, turning slowly;
         * pulled in when a wall is between it and the middle. */
        eye[0] = p->focus[0] + SDL_sinf(ang) * ring;
        eye[1] = p->focus[1] + high;
        eye[2] = p->focus[2] + SDL_cosf(ang) * ring;
        const int32_t a[3] = { (int32_t)p->focus[0], (int32_t)-eye[1], (int32_t)p->focus[2] },
                      b[3] = { (int32_t)eye[0], (int32_t)-eye[1], (int32_t)eye[2] };
        int32_t hit;
        float want = 1.0f;
        if (acr_gen1_stage_segment(cs, a, b, &hit)) want = (float)(hit > 80 ? hit - 80 : 0) / 1024.0f;
        if (want < 0.15f) want = 0.15f;
        const float k = dt > 0 ? 1.0f - SDL_expf(-3.0f * dt) : 1.0f;
        p->pull += (want - p->pull) * (want < p->pull ? 1.0f : k);   /* in at once, out gently */
        eye[0] = p->focus[0] + (eye[0] - p->focus[0]) * p->pull;
        eye[2] = p->focus[2] + (eye[2] - p->focus[2]) * p->pull;
    }
    const float fwd[3] = { look[0] - eye[0], look[1] - eye[1], look[2] - eye[2] }, up[3] = { 0, 1, 0 };
    if (SDL_getenv("ACR_PREVIEW_LOG")) {
        static int logged[64];
        if (id >= 0 && id < 64 && !logged[id]) {
            logged[id] = 1;
            SDL_Log("preview %d: focus %.0f %.0f %.0f r %.0f roof %.0f eye %.0f %.0f %.0f lo %d %d %d hi %d %d %d", id, p->focus[0], p->focus[1], p->focus[2],
                    p->radius, roof, eye[0], eye[1], eye[2], cs->lo[0], cs->lo[1], cs->lo[2], cs->hi[0], cs->hi[1], cs->hi[2]);
        }
    }
    float proj[16], viewm[16];
    acr_mat_perspective(proj, 60.0f * 3.14159265f / 180.0f, (float)pw / (float)ph, 50.0f, 80000.0f);
    acr_mat_look(viewm, eye, fwd, up);
    for (int k = 0; k < 4; ++k) viewm[4 * k] = -viewm[4 * k];   /* as the fight's view */
    acr_fog fog = { 30000.0f, 60000.0f, 18, 22, 28 };
    demo_stage_fog(&p->s, &fog);
    acr_render_view3d(px, py, pw, ph, proj, viewm, &fog);
    demo_stage_draw_sky(&p->s, eye, t);
    demo_stage_draw(&p->s, 0);
    demo_stage_draw(&p->s, 1);
    acr_render_hud(0, 0, g_pw, g_ph);
    frame_box(x, y, w, h);
}
