/* The replay viewer and photo mode (fight_cam.h). */
#include "fight_cam.h"

#include <math.h>
#include <string.h>

#include "battle_hud.h"
#include "fight_replay.h"
#include "photo_filter.h"
#include "sfx.h"
#include "../../render/acr_render.h"

static const float k_speeds[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
#define SPEEDS ((int)(sizeof k_speeds / sizeof k_speeds[0]))
static const char *const k_mode_names[FCAM_MODES] = { "CHASE", "ORBIT", "TV", "FREE" };

static struct {
    int replay, photo;
    int spec;                 /* watching a live online fight (docs/SPECTATING.md) */
    unsigned alive;           /* spec: the ACs still up (bit per fighter) */
    int paused, speed;        /* speed: k_speeds index */
    int mode, follow, fighters;
    int words_off, help_off;
    float step_acc;           /* replay steps owed (fractions carry) */
    float alpha;
    int jumped;
    /* the free camera (FREE and photo mode) */
    int free_ok;
    float pos[3], yaw, pitch, zoom;
    /* ORBIT */
    float orb_ang, orb_r, orb_h;
    /* TV: the current cut */
    float tv_eye[3], tv_left;
    unsigned tv_seed;
    /* the last camera drawn (photo mode starts from it) */
    float last_eye[3], last_look[3];
    int style, photo_due;
    char note[64];
    Uint64 note_until;
    int was_paused;           /* the replay's pause before photo mode */
    int sps;                  /* replay steps a second */
} C = { .sps = 60, .speed = 2, .zoom = 1.0f, .orb_r = 1600.0f, .orb_h = 500.0f, .style = PHOTO_CRT, .tv_seed = 12345u };

static void note(const char *t) {
    SDL_strlcpy(C.note, t, sizeof C.note);
    C.note_until = SDL_GetTicks() + 2500;
}
void fcam_note(const char *text) {
    note(text);
    C.note_until = SDL_GetTicks() + 4000;
}

static void free_from(const float eye[3], const float look[3]) {
    for (int c = 0; c < 3; ++c) C.pos[c] = eye[c];
    const float dx = look[0] - eye[0], dy = look[1] - eye[1], dz = look[2] - eye[2];
    C.yaw = atan2f(dx, dz);
    C.pitch = atan2f(dy, sqrtf(dx * dx + dz * dz));
    C.free_ok = 1;
}

void fcam_replay_open(int follow, int fighters) {
    C.replay = 1;
    C.photo = 0;
    C.paused = 0;
    C.speed = 2;
    C.mode = FCAM_TV;          /* the TV cuts first: it looks most like a replay */
    C.fighters = fighters > 0 ? fighters : 1;
    C.follow = follow >= 0 && follow < C.fighters ? follow : 0;
    C.step_acc = 0;
    C.alpha = 1.0f;
    C.tv_left = 0;
    C.zoom = 1.0f;
    C.jumped = 1;
    C.free_ok = 0;
    C.words_off = 0;
}

void fcam_photo_open(const float eye[3], const float look[3]) {
    C.was_paused = C.paused;
    C.paused = 1;
    C.photo = 1;
    C.help_off = 0;
    C.zoom = 1.0f;
    C.photo_due = 0;
    free_from(eye, look);
}

/* Spectating: the same cameras over a fight that is still going. Nothing
 * here touches the fight, so the match stays in step. */
static int spec_next(int from, int dir) {
    for (int k = 1; k <= C.fighters; ++k) {
        const int j = ((from + dir * k) % C.fighters + C.fighters) % C.fighters;
        if (C.alive >> j & 1u) return j;
    }
    return from;
}
void fcam_spectate_open(int follow, int fighters, unsigned alive) {
    C.spec = 1;
    C.replay = C.photo = 0;
    C.paused = 0;
    C.mode = FCAM_CHASE;       /* over the pilot's shoulder first: the fight as they fly it */
    C.fighters = fighters > 0 ? fighters : 1;
    C.alive = alive;
    C.follow = follow >= 0 && follow < C.fighters ? follow : 0;
    if (!(C.alive >> C.follow & 1u)) C.follow = spec_next(C.follow, 1);
    C.alpha = 1.0f;
    C.tv_left = 0;
    C.zoom = 1.0f;
    C.free_ok = 0;
    C.words_off = 0;
}
int fcam_spectate_on(void) { return C.spec; }
void fcam_spectate_close(void) { C.spec = 0; }
void fcam_spectate_alive(unsigned alive) {
    C.alive = alive;
    if (C.spec && !(alive >> C.follow & 1u)) { C.follow = spec_next(C.follow, 1); C.tv_left = 0; }   /* the pilot watched went down: the next */
}
int fcam_replay_on(void) { return C.replay; }
int fcam_photo_on(void) { return C.photo; }
int fcam_hides_hud(void) { return C.replay || C.photo || C.spec; }
void fcam_close_all(void) { C.replay = C.photo = C.spec = 0; C.photo_due = 0; }
int fcam_follow(void) { return C.follow; }
float fcam_alpha(void) { return C.alpha; }
float fcam_zoom(void) { return C.photo || ((C.replay || C.spec) && C.mode == FCAM_FREE) ? C.zoom : 1.0f; }
int fcam_free_flight(void) { return C.photo || ((C.replay || C.spec) && C.mode == FCAM_FREE); }
int fcam_jumped(void) { const int j = C.jumped; C.jumped = 0; return j; }

static void seek_by(int steps) {
    if (fr_play_seek(fr_play_pos() + steps)) { C.jumped = 1; C.step_acc = 0; C.alpha = 1.0f; }
}

int fcam_event(const SDL_Event *e, int *todo) {
    *todo = FCAM_DO_NONE;
    if (C.spec && !C.photo) {   /* spectating: only its own few presses; the rest (Esc, pause) stay the game's */
        int b = -1, key = -1;
        if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) b = e->gbutton.button;
        else if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) key = e->key.scancode;
        else return 0;
        if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_C) {
            C.follow = spec_next(C.follow, 1);
        } else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_Z) {
            C.follow = spec_next(C.follow, -1);
        } else if (b == SDL_GAMEPAD_BUTTON_WEST || key == SDL_SCANCODE_X) {
            C.mode = (C.mode + 1) % FCAM_MODES;
            if (C.mode == FCAM_FREE) free_from(C.last_eye, C.last_look);
        } else if (b == SDL_GAMEPAD_BUTTON_BACK || key == SDL_SCANCODE_H) {
            C.words_off ^= 1;
            return 1;
        } else return 0;
        C.tv_left = 0;
        sfx_ui(SFX_UI_CURSOR);
        return 1;
    }
    if (!C.replay && !C.photo) return 0;
    int b = -1, key = -1;
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) b = e->gbutton.button;
    else if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) key = e->key.scancode;
    else return 1;   /* (sticks and held keys: fcam_frame) */
    if (C.photo) {
        if (b == SDL_GAMEPAD_BUTTON_EAST || key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_BACKSPACE) {
            C.photo = 0;
            C.paused = C.was_paused;
            sfx_ui(SFX_UI_BACK);
            *todo = FCAM_DO_EXIT_PHOTO;
        } else if (b == SDL_GAMEPAD_BUTTON_SOUTH || key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_SPACE ||
                   key == SDL_SCANCODE_P) {
            C.photo_due = 1;
        } else if (b == SDL_GAMEPAD_BUTTON_WEST || key == SDL_SCANCODE_X) {
            C.style = (C.style + 1) % PHOTO_STYLES;
            sfx_ui(SFX_UI_CURSOR);
        } else if (b == SDL_GAMEPAD_BUTTON_NORTH || key == SDL_SCANCODE_TAB || key == SDL_SCANCODE_H) {
            C.help_off ^= 1;
        }
        return 1;
    }
    /* the replay viewer */
    if (b == SDL_GAMEPAD_BUTTON_EAST || key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_BACKSPACE) {
        C.replay = 0;
        sfx_ui(SFX_UI_BACK);
        *todo = FCAM_DO_EXIT_REPLAY;
    } else if (b == SDL_GAMEPAD_BUTTON_SOUTH || key == SDL_SCANCODE_SPACE || key == SDL_SCANCODE_RETURN) {
        if (fr_play_pos() >= fr_steps()) { fr_play_seek(fr_first()); C.jumped = 1; C.paused = 0; }   /* at the end: again */
        else C.paused ^= 1;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || key == SDL_SCANCODE_Q) {
        seek_by(-5 * C.sps);
    } else if (b == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || key == SDL_SCANCODE_E) {
        seek_by(5 * C.sps);
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_UP || key == SDL_SCANCODE_UP) {
        if (C.speed < SPEEDS - 1) ++C.speed;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN || key == SDL_SCANCODE_DOWN) {
        if (C.speed > 0) --C.speed;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT || key == SDL_SCANCODE_RIGHT || key == SDL_SCANCODE_C) {
        C.follow = (C.follow + 1) % C.fighters;
        C.tv_left = 0;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || key == SDL_SCANCODE_LEFT || key == SDL_SCANCODE_Z) {
        C.follow = (C.follow + C.fighters - 1) % C.fighters;
        C.tv_left = 0;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_WEST || key == SDL_SCANCODE_X) {
        C.mode = (C.mode + 1) % FCAM_MODES;
        if (C.mode == FCAM_FREE) free_from(C.last_eye, C.last_look);
        C.tv_left = 0;
        sfx_ui(SFX_UI_CURSOR);
    } else if (b == SDL_GAMEPAD_BUTTON_NORTH || key == SDL_SCANCODE_TAB) {
        fcam_photo_open(C.last_eye, C.last_look);
        sfx_ui(SFX_UI_OK);
    } else if (b == SDL_GAMEPAD_BUTTON_BACK || key == SDL_SCANCODE_H) {
        C.words_off ^= 1;
    } else if (b == SDL_GAMEPAD_BUTTON_START || key == SDL_SCANCODE_F5) {
        *todo = FCAM_DO_SAVE_REPLAY;   /* (main.c writes it and says how it went) */
    }
    return 1;
}

static float stick(SDL_Gamepad *const pads[], int n, SDL_GamepadAxis ax) {
    float v = 0;
    for (int i = 0; i < n; ++i) {
        if (!pads[i]) continue;
        const float a = (float)SDL_GetGamepadAxis(pads[i], ax) / 32767.0f;
        if (fabsf(a) > fabsf(v)) v = a;
    }
    if (ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ax == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) return v > 0.15f ? v : 0.0f;
    const float dead = 0.18f;
    if (fabsf(v) < dead) return 0;
    return (v - (v > 0 ? dead : -dead)) / (1.0f - dead);
}
static int held(SDL_Gamepad *const pads[], int n, SDL_GamepadButton b) {
    for (int i = 0; i < n; ++i) if (pads[i] && SDL_GetGamepadButton(pads[i], b)) return 1;
    return 0;
}

int fcam_frame(SDL_Gamepad *const pads[], int npads, float dt_s, int step_ms, int fighters) {
    if (!C.replay && !C.photo && !C.spec) return 0;
    if (dt_s > 0.1f) dt_s = 0.1f;
    if (fighters > 0) C.fighters = fighters;
    if (step_ms > 0) C.sps = 1000 / step_ms;
    if (C.follow >= C.fighters) C.follow = 0;
    const bool *ks = SDL_GetKeyboardState(NULL);
    float mx = stick(pads, npads, SDL_GAMEPAD_AXIS_LEFTX), my = -stick(pads, npads, SDL_GAMEPAD_AXIS_LEFTY);
    float lx = stick(pads, npads, SDL_GAMEPAD_AXIS_RIGHTX), ly = -stick(pads, npads, SDL_GAMEPAD_AXIS_RIGHTY);
    float up = stick(pads, npads, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - stick(pads, npads, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    if (ks) {
        mx += (float)ks[SDL_SCANCODE_D] - (float)ks[SDL_SCANCODE_A];
        my += (float)ks[SDL_SCANCODE_W] - (float)ks[SDL_SCANCODE_S];
        lx += (float)ks[SDL_SCANCODE_L] - (float)ks[SDL_SCANCODE_J];
        ly += (float)ks[SDL_SCANCODE_I] - (float)ks[SDL_SCANCODE_K];
        up += (float)ks[SDL_SCANCODE_R] - (float)ks[SDL_SCANCODE_F];
    }
    const int fast = held(pads, npads, SDL_GAMEPAD_BUTTON_LEFT_STICK) || (ks && (ks[SDL_SCANCODE_LSHIFT] || ks[SDL_SCANCODE_RSHIFT]));
    if (C.photo || C.mode == FCAM_FREE) {
        if (C.photo) {   /* zoom: LB / RB (photo mode only; in a replay they seek) */
            float z = 0;
            if (held(pads, npads, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) || (ks && ks[SDL_SCANCODE_E])) z -= 1;
            if (held(pads, npads, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) || (ks && ks[SDL_SCANCODE_Q])) z += 1;
            C.zoom *= expf(z * dt_s * 0.9f);
            if (C.zoom < 0.2f) C.zoom = 0.2f;
            if (C.zoom > 1.6f) C.zoom = 1.6f;
        }
        const float turn = 1.7f * C.zoom;
        C.yaw += lx * turn * dt_s;
        C.pitch += ly * turn * dt_s;
        if (C.pitch > 1.45f) C.pitch = 1.45f;
        if (C.pitch < -1.45f) C.pitch = -1.45f;
        const float sp = (fast ? 7000.0f : 2200.0f) * dt_s;
        const float fx = sinf(C.yaw), fz = cosf(C.yaw);
        /* (the engine's right is (cos, 0, -sin) of the facing) */
        C.pos[0] += (fx * my + cosf(C.yaw) * mx) * sp;
        C.pos[2] += (fz * my - sinf(C.yaw) * mx) * sp;
        C.pos[1] += up * sp;
    } else if (C.mode == FCAM_ORBIT) {
        C.orb_ang += (lx != 0 ? lx * 1.6f : 0.12f) * dt_s;
        C.orb_h += ly * 900.0f * dt_s;
        C.orb_r *= expf(-my * dt_s * 1.2f);
        if (C.orb_r < 500.0f) C.orb_r = 500.0f;
        if (C.orb_r > 8000.0f) C.orb_r = 8000.0f;
        if (C.orb_h < -200.0f) C.orb_h = -200.0f;
        if (C.orb_h > 4000.0f) C.orb_h = 4000.0f;
    }
    if (C.spec && C.tv_left > 0) C.tv_left -= dt_s;
    if (!C.replay || C.paused || C.photo || step_ms <= 0) { C.alpha = 1.0f; return 0; }
    C.step_acc += dt_s * 1000.0f * k_speeds[C.speed] / (float)step_ms;
    int n = (int)C.step_acc;
    C.step_acc -= (float)n;
    C.alpha = C.step_acc;
    if (n > 30) n = 30;
    if (fr_play_pos() >= fr_steps()) { C.paused = 1; C.alpha = 1.0f; return 0; }   /* the end: hold it */
    if (C.tv_left > 0) C.tv_left -= dt_s * k_speeds[C.speed];
    return n;
}

static unsigned rnd(void) { C.tv_seed = C.tv_seed * 1103515245u + 12345u; return C.tv_seed >> 8; }

int fcam_camera(const float ac[3], float ac_yaw, float eye[3], float look[3]) {
    int mine = 0;
    if (C.photo || ((C.replay || C.spec) && C.mode == FCAM_FREE)) {
        if (!C.free_ok) free_from(eye, look);
        const float cp = cosf(C.pitch);
        for (int c = 0; c < 3; ++c) eye[c] = C.pos[c];
        look[0] = eye[0] + sinf(C.yaw) * cp * 1000.0f;
        look[1] = eye[1] + sinf(C.pitch) * 1000.0f;
        look[2] = eye[2] + cosf(C.yaw) * cp * 1000.0f;
        mine = 1;
    } else if ((C.replay || C.spec) && C.mode == FCAM_ORBIT) {
        const float a = ac_yaw + 3.14159265f + C.orb_ang;
        eye[0] = ac[0] + sinf(a) * C.orb_r;
        eye[1] = ac[1] + 200.0f + C.orb_h;
        eye[2] = ac[2] + cosf(a) * C.orb_r;
        look[0] = ac[0]; look[1] = ac[1] + 220.0f; look[2] = ac[2];
        mine = 1;
    } else if ((C.replay || C.spec) && C.mode == FCAM_TV) {
        /* a camera set down near the AC, held a few seconds, then the next */
        float dx = C.tv_eye[0] - ac[0], dz = C.tv_eye[2] - ac[2];
        const float d2 = dx * dx + dz * dz;
        if (C.tv_left <= 0 || d2 > 3800.0f * 3800.0f || d2 < 300.0f * 300.0f) {
            const float ang = ac_yaw + (float)(rnd() % 628) / 100.0f;
            const float r = 800.0f + (float)(rnd() % 1000);
            C.tv_eye[0] = ac[0] + sinf(ang) * r;
            C.tv_eye[1] = ac[1] + 150.0f + (float)(rnd() % 600);
            C.tv_eye[2] = ac[2] + cosf(ang) * r;
            C.tv_left = 4.0f + (float)(rnd() % 300) / 100.0f;
        }
        for (int c = 0; c < 3; ++c) eye[c] = C.tv_eye[c];
        look[0] = ac[0]; look[1] = ac[1] + 220.0f; look[2] = ac[2];
        mine = 1;
    }
    for (int c = 0; c < 3; ++c) { C.last_eye[c] = eye[c]; C.last_look[c] = look[c]; }
    return mine;
}

int fcam_photo_due(void) { return C.photo && C.photo_due ? C.style : -1; }
void fcam_photo_saved(const char *name) {
    C.photo_due = 0;
    if (name) {
        char t[64];
        SDL_snprintf(t, sizeof t, "SAVED %s", name);
        note(t);
        sfx_ui(SFX_UI_OK);
    } else {
        note("COULDN'T SAVE THE PHOTO");
        sfx_ui(SFX_UI_BACK);
    }
}

void fcam_test_set(int mode, int paused, int follow) {
    if (mode >= 0 && mode < FCAM_MODES) { C.mode = mode; C.tv_left = 0; if (mode == FCAM_FREE) C.free_ok = 0; }
    C.paused = paused;
    if (follow >= 0 && follow < C.fighters) C.follow = follow;
}
void fcam_test_photo(int style) {
    if (style >= 0 && style < PHOTO_STYLES) C.style = style;
    C.photo_due = 1;
}

static void centre(float hud_w, int frame, float y, const char *t, uint8_t r, uint8_t g, uint8_t b) {
    battle_hud_text(hud_w, frame, 0, 160.0f - 2.0f * (float)SDL_strlen(t), y, t, 0, r, g, b);
}

void fcam_draw(float hud_w, int frame, int pos, int first, int total, int step_ms, int has_pad, const char *follow_name) {
    if (C.spec && !C.replay && !C.photo) {   /* spectating a live fight: who, which camera, the few keys */
        if (C.words_off) return;
        char l_[96];
        acr_hud_rect(0, 0, hud_w, 30, 0, 0, 0, 140, 1);
        SDL_snprintf(l_, sizeof l_, "SPECTATING  %s  %s", follow_name ? follow_name : "", k_mode_names[C.mode]);
        centre(hud_w, frame, 4, l_, 255, 230, 120);
        acr_hud_rect(0, 440, hud_w, 40, 0, 0, 0, 140, 1);
        centre(hud_w, frame, 224, has_pad ? "LEFT/RIGHT PILOT   X CAMERA   BACK HIDE"
                                          : "Z/C PILOT   X CAMERA   H HIDE   ESC LEAVE", 200, 210, 220);
        if (C.mode == FCAM_FREE || C.mode == FCAM_ORBIT)
            centre(hud_w, frame, 34, has_pad ? "STICKS MOVE THE CAMERA" : "WASD / IJKL MOVE THE CAMERA", 160, 180, 200);
        return;
    }
    if (!C.replay && !C.photo) return;
    if (C.photo_due) return;   /* this frame is the photo: nothing over it */
    char line[96];
    const Uint64 now = SDL_GetTicks();
    if (C.photo) {
        if (!C.help_off) {
            acr_hud_rect(0, 0, hud_w, 30, 0, 0, 0, 140, 1);
            SDL_snprintf(line, sizeof line, "PHOTO MODE   LOOK: %s   ZOOM %d%%", photo_style_name(C.style), (int)(100.0f / C.zoom + 0.5f));
            centre(hud_w, frame, 4, line, 255, 230, 120);
            acr_hud_rect(0, 430, hud_w, 50, 0, 0, 0, 140, 1);
            centre(hud_w, frame, 218, has_pad ? "L STICK MOVE  R STICK LOOK  LT/RT DOWN/UP  LB/RB ZOOM"
                                              : "WASD MOVE  IJKL LOOK  R/F UP/DOWN  Q/E ZOOM  SHIFT FAST", 200, 210, 220);
            centre(hud_w, frame, 228, has_pad ? "A TAKE PHOTO   X LOOK   Y HIDE HELP   B BACK"
                                              : "ENTER TAKE PHOTO   X LOOK   TAB HIDE HELP   ESC BACK", 200, 210, 220);
        }
        if (now < C.note_until) centre(hud_w, frame, 112, C.note, 140, 255, 160);
        return;
    }
    if (C.words_off) return;
    const int sps = step_ms > 0 ? 1000 / step_ms : 60;
    const int at = (pos - first) / (sps > 0 ? sps : 60), len = (total - first) / (sps > 0 ? sps : 60);
    acr_hud_rect(0, 0, hud_w, 30, 0, 0, 0, 140, 1);
    SDL_snprintf(line, sizeof line, "REPLAY  %d:%02d / %d:%02d  %s  X%s  %s  %s", at / 60, at % 60, len / 60, len % 60,
                 C.paused ? "PAUSED" : "", C.speed == 0 ? "1/4" : C.speed == 1 ? "1/2" : C.speed == 2 ? "1" : C.speed == 3 ? "2" : "4",
                 k_mode_names[C.mode], follow_name ? follow_name : "");
    centre(hud_w, frame, 4, line, 255, 230, 120);
    if ((now / 500) & 1) acr_hud_rect(12, 6, 10, 10, 230, 40, 40, 255, 1);   /* the blinking REC-style light */
    /* where in the fight */
    const float bw = hud_w - 80.0f, fx = total > first ? (float)(pos - first) / (float)(total - first) : 0.0f;
    acr_hud_rect(40, 400, bw, 6, 60, 70, 80, 200, 1);
    acr_hud_rect(40, 400, bw * fx, 6, 255, 210, 90, 230, 1);
    acr_hud_rect(0, 430, hud_w, 50, 0, 0, 0, 140, 1);
    centre(hud_w, frame, 218, has_pad ? "A PLAY/PAUSE  LB/RB -5S/+5S  UP/DOWN SPEED  LEFT/RIGHT AC"
                                      : "SPACE PLAY/PAUSE  Q/E -5S/+5S  UP/DOWN SPEED  Z/C AC", 200, 210, 220);
    centre(hud_w, frame, 228, has_pad ? "X CAMERA  Y PHOTO  START SAVE  BACK HIDE  B DONE"
                                      : "X CAMERA  TAB PHOTO  F5 SAVE  H HIDE  ESC DONE", 200, 210, 220);
    if (C.mode == FCAM_FREE || C.mode == FCAM_ORBIT)
        centre(hud_w, frame, 34, has_pad ? "STICKS MOVE THE CAMERA" : "WASD / IJKL MOVE THE CAMERA", 160, 180, 200);
    if (now < C.note_until) centre(hud_w, frame, 112, C.note, 140, 255, 160);
}
