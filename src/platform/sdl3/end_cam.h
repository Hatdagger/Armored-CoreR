/* The camera moments when a fight ends (docs/CHANGELOG.md, 2026-12-17; ours,
 * not the discs'): the last kill watched in slow motion, then the winner
 * shown from the front and low, or the camera lifting away from the loser.
 * Only the picture: the fight itself is untouched, so online stays in step
 * (the slow motion is left out there). GRAPHICS > VISUALS = ORIGINAL or
 * ACR_NO_ENDCAM=1: the fight camera as before. */
#ifndef END_CAM_H
#define END_CAM_H

enum { ECAM_KILL, ECAM_WIN, ECAM_LOSE };

#define ECAM_BLEND_MS   450    /* from the fight camera into the first shot */
#define ECAM_KILL_MS    1900   /* the last kill, then the cut to the winner */
#define ECAM_SLOW_MS    1500   /* slow motion (not online) */
#define ECAM_SLOW_NUM   3      /* ... at 3/10 speed */
#define ECAM_SLOW_DEN   10

/* 1 unless VISUALS = ORIGINAL (visuals 0) or ACR_NO_ENDCAM is set. */
int end_cam_on(int visuals);
/* A shot `t_s` seconds in. ac: the AC shown (feet, draw world, y up) and its
 * facing; from: where the other side stands (ECAM_KILL starts on that side).
 * focus: the point the stage clipping should keep in sight. */
void end_cam_shot(int shot, float t_s, const float ac[3], float ac_yaw, const float from[3],
                  float eye[3], float look[3], float focus[3]);
/* Eased 0..1 over the blend. */
float end_cam_blend(float t_ms);

#endif
