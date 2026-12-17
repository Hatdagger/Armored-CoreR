#include "end_cam.h"

#include <SDL3/SDL.h>
#include <math.h>

int end_cam_on(int visuals) {
    static int off = -1;
    if (off < 0) off = SDL_getenv("ACR_NO_ENDCAM") != NULL;
    return visuals && !off;
}

static float ease(float x) {
    if (x < 0.0f) x = 0.0f;
    if (x > 1.0f) x = 1.0f;
    return x * x * (3.0f - 2.0f * x);
}

float end_cam_blend(float t_ms) { return ease(t_ms / (float)ECAM_BLEND_MS); }

void end_cam_shot(int shot, float t, const float ac[3], float ac_yaw, const float from[3],
                  float eye[3], float look[3], float focus[3]) {
    float ang, dist, up, at;
    if (shot == ECAM_KILL) {
        /* From the winner's side, swinging round the downed AC and closing in. */
        const float dx = from[0] - ac[0], dz = from[2] - ac[2];
        ang = (dx * dx + dz * dz > 1.0f ? atan2f(dx, dz) : ac_yaw) + 0.35f + 0.30f * t;
        dist = 520.0f - 60.0f * t;
        if (dist < 380.0f) dist = 380.0f;
        up = 110.0f + 40.0f * t;
        at = 105.0f;
    } else if (shot == ECAM_WIN) {
        /* From the front and low, a slow turn round the winner, pushing in. */
        ang = ac_yaw + 0.55f + 0.20f * t;
        dist = 400.0f - 90.0f * ease(t / 5.0f);
        up = 45.0f + 40.0f * ease(t / 6.0f);
        at = 125.0f;
    } else {
        /* From behind, lifting up and away from the loser. */
        const float k = ease(t / 3.5f);
        ang = ac_yaw + 3.1415927f + 0.12f * t;
        dist = 380.0f + 360.0f * k;
        up = 250.0f + 520.0f * k;
        at = 90.0f;
    }
    eye[0] = ac[0] + sinf(ang) * dist; eye[1] = ac[1] + up; eye[2] = ac[2] + cosf(ang) * dist;
    look[0] = ac[0]; look[1] = ac[1] + at; look[2] = ac[2];
    focus[0] = ac[0]; focus[1] = ac[1] + 150.0f; focus[2] = ac[2];
}
