/* Split screen on Android tablets: see split_android.h and
 * docs/SPLIT-SCREEN-ANDROID.md. The Java side is GameActivity.upright and
 * ExtScreen.java. */
#include "split_android.h"

#include <SDL3/SDL.h>

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>
#include <EGL/egl.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>

/* ---- Java calls (the game's thread) ---- */

static jclass g_game_cls, g_ext_cls;

static JNIEnv *jenv(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return NULL;
    if (!g_game_cls) {
        jclass c = (*env)->FindClass(env, "io/github/hatdagger/armoredcorer/GameActivity");
        if (c) { g_game_cls = (jclass)(*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
        else (*env)->ExceptionClear(env);
    }
    if (!g_ext_cls) {
        jclass c = (*env)->FindClass(env, "io/github/hatdagger/armoredcorer/ExtScreen");
        if (c) { g_ext_cls = (jclass)(*env)->NewGlobalRef(env, c); (*env)->DeleteLocalRef(env, c); }
        else (*env)->ExceptionClear(env);
    }
    return env;
}

static void clear(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); }
}

/* cls.name(Activity[, int]) returning void or a String (into out). */
static void call_act(jclass cls, const char *name, const char *sig, int arg, char *out, int out_size) {
    JNIEnv *env = jenv();
    if (out && out_size > 0) out[0] = 0;
    if (!env || !cls) return;
    jmethodID m = (*env)->GetStaticMethodID(env, cls, name, sig);
    if (!m) { clear(env); return; }
    jobject act = (jobject)SDL_GetAndroidActivity();
    if (out) {
        jstring s = (jstring)(*env)->CallStaticObjectMethod(env, cls, m, act);
        clear(env);
        if (s) {
            const char *c = (*env)->GetStringUTFChars(env, s, NULL);
            if (c) { SDL_strlcpy(out, c, (size_t)out_size); (*env)->ReleaseStringUTFChars(env, s, c); }
            (*env)->DeleteLocalRef(env, s);
        }
    } else if (SDL_strstr(sig, "I)")) (*env)->CallStaticVoidMethod(env, cls, m, act, (jint)arg);
    else (*env)->CallStaticVoidMethod(env, cls, m, act);
    clear(env);
    if (act) (*env)->DeleteLocalRef(env, act);
}

void split_android_upright(int on) {
    static int was = -1;
    on = on ? 1 : 0;
    if (on == was) return;
    was = on;
    jenv();
    call_act(g_game_cls, "upright", "(Landroid/app/Activity;I)V", on, NULL, 0);
    SDL_Log("split screen: tablet %s", on ? "upright (stacked)" : "landscape");
}

int split_android_ext_name(char *out, int size) {
    char n[64];
    jenv();
    call_act(g_ext_cls, "name", "(Landroid/app/Activity;)Ljava/lang/String;", 0, n, (int)sizeof n);
    if (!n[0]) { if (out && size > 0) out[0] = 0; return 0; }
    if (out && size > 0) {
        SDL_strlcpy(out, n, (size_t)size);
        for (char *c = out; *c; ++c) *c = (char)SDL_toupper((unsigned char)*c);
    }
    return 1;
}

/* ---- The video out's surface ----
 * Android's UI thread hands its Surface over (ExtScreen.java's callback,
 * below); the game's thread takes it at its next frame and makes an EGL
 * surface on it. When it goes away the UI thread waits (up to a second)
 * until the game's thread has let go of it, as Android expects. */
static SDL_Mutex *g_mx;
static SDL_Condition *g_cv;
static ANativeWindow *g_new;    /* handed over, not taken yet */
static int g_new_set;           /* a hand-over is waiting (g_new NULL: the surface is gone) */
static int g_held;              /* the game's thread has an EGL surface on a window */
static int g_open;              /* the game wants the screen shown */

static ANativeWindow *g_win;
static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static EGLConfig g_cfg;
static EGLContext g_ctx = EGL_NO_CONTEXT;
static EGLSurface g_surf = EGL_NO_SURFACE;
static EGLSurface g_back_draw = EGL_NO_SURFACE, g_back_read = EGL_NO_SURFACE;
static int g_now;               /* our surface is current */
static int g_swap_set;

JNIEXPORT void JNICALL Java_io_github_hatdagger_armoredcorer_ExtScreen_nativeSurface(JNIEnv *env, jclass cls, jobject surface) {
    (void)cls;
    if (!g_mx) return;   /* (made before the game ever asks for the screen) */
    SDL_LockMutex(g_mx);
    if (g_new_set && g_new) ANativeWindow_release(g_new);   /* an older hand-over nobody took */
    g_new = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
    g_new_set = 1;
    if (!surface && g_held) {
        const Uint64 until = SDL_GetTicks() + 1000;
        while (g_new_set && SDL_GetTicks() < until) SDL_WaitConditionTimeout(g_cv, g_mx, 100);
    }
    SDL_UnlockMutex(g_mx);
}

static void drop_surface(void) {
    if (g_now) split_android_ext_leave();
    if (g_surf != EGL_NO_SURFACE) eglDestroySurface(g_dpy, g_surf);
    g_surf = EGL_NO_SURFACE;
    if (g_win) ANativeWindow_release(g_win);
    g_win = NULL;
    g_held = 0;
    g_swap_set = 0;
}

/* The game's thread: take a waiting hand-over. */
static void take(void) {
    if (!g_mx) return;
    SDL_LockMutex(g_mx);
    if (g_new_set) {
        drop_surface();
        g_win = g_new;
        g_new = NULL;
        g_new_set = 0;
        if (g_win && g_open) {
            if (g_dpy == EGL_NO_DISPLAY) {   /* the game's own: its display, config and context */
                g_dpy = (EGLDisplay)SDL_EGL_GetCurrentDisplay();
                g_cfg = (EGLConfig)SDL_EGL_GetCurrentConfig();
                g_ctx = eglGetCurrentContext();
            }
            EGLint fmt = 0;
            if (g_dpy != EGL_NO_DISPLAY && eglGetConfigAttrib(g_dpy, g_cfg, EGL_NATIVE_VISUAL_ID, &fmt))
                ANativeWindow_setBuffersGeometry(g_win, 0, 0, fmt);
            g_surf = g_dpy != EGL_NO_DISPLAY ? eglCreateWindowSurface(g_dpy, g_cfg, g_win, NULL) : EGL_NO_SURFACE;
            if (g_surf == EGL_NO_SURFACE) SDL_Log("split screen: video out surface failed (EGL 0x%x)", eglGetError());
            else SDL_Log("split screen: player 2 on the video out");
            g_held = g_surf != EGL_NO_SURFACE;
            if (!g_held) { ANativeWindow_release(g_win); g_win = NULL; }
        } else if (g_win) { ANativeWindow_release(g_win); g_win = NULL; }
        SDL_SignalCondition(g_cv);
    }
    SDL_UnlockMutex(g_mx);
}

void split_android_ext_open(int on) {
    on = on ? 1 : 0;
    if (!g_mx) { g_mx = SDL_CreateMutex(); g_cv = SDL_CreateCondition(); }
    if (on == g_open) { take(); return; }
    g_open = on;
    jenv();
    if (on) call_act(g_ext_cls, "open", "(Landroid/app/Activity;)V", 0, NULL, 0);
    else {
        SDL_LockMutex(g_mx);
        drop_surface();
        SDL_SignalCondition(g_cv);
        SDL_UnlockMutex(g_mx);
        call_act(g_ext_cls, "close", "(Landroid/app/Activity;)V", 0, NULL, 0);
    }
}

int split_android_ext_ready(void) {
    take();
    return g_open && g_surf != EGL_NO_SURFACE;
}

int split_android_ext_current(void) {
    if (!split_android_ext_ready()) return 0;
    if (g_now) return 1;
    g_back_draw = eglGetCurrentSurface(EGL_DRAW);
    g_back_read = eglGetCurrentSurface(EGL_READ);
    if (!eglMakeCurrent(g_dpy, g_surf, g_surf, g_ctx)) return 0;
    g_now = 1;
    if (!g_swap_set) { eglSwapInterval(g_dpy, 0); g_swap_set = 1; }   /* the main window keeps the vsync wait: not two a frame */
    return 1;
}

void split_android_ext_leave(void) {
    if (!g_now) return;
    g_now = 0;
    eglMakeCurrent(g_dpy, g_back_draw, g_back_read, g_ctx);
}

int split_android_ext_size(int *w, int *h) {
    EGLint ew = 0, eh = 0;
    if (g_surf != EGL_NO_SURFACE) { eglQuerySurface(g_dpy, g_surf, EGL_WIDTH, &ew); eglQuerySurface(g_dpy, g_surf, EGL_HEIGHT, &eh); }
    if (w) *w = ew;
    if (h) *h = eh;
    return ew > 0 && eh > 0;
}

void split_android_ext_swap(void) {
    if (g_now && g_surf != EGL_NO_SURFACE) eglSwapBuffers(g_dpy, g_surf);
}

#else   /* not Android: nothing to do */

void split_android_upright(int on) { (void)on; }
int split_android_ext_name(char *out, int size) { if (out && size > 0) out[0] = 0; return 0; }
void split_android_ext_open(int on) { (void)on; }
int split_android_ext_ready(void) { return 0; }
int split_android_ext_current(void) { return 0; }
void split_android_ext_leave(void) {}
int split_android_ext_size(int *w, int *h) { if (w) *w = 0; if (h) *h = 0; return 0; }
void split_android_ext_swap(void) {}

#endif
