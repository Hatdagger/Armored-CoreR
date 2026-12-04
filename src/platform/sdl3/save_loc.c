/* SYSTEM > SETTINGS > SAVE LOCATION (save_loc.h, docs/SAVES.md). The work on
 * the Java side is SaveFolder.java: the access prompt and Android's folder
 * picker, its answer turned back into a path. Here: the page, the copying
 * and save-location.txt (pref_path.c). Nothing is ever deleted: the folder
 * left behind keeps its files. */
#include "save_loc.h"
#include "pref_path.h"
#include "ui_style.h"

#include <SDL3/SDL.h>
#include <string.h>

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define WARN 255, 120, 100

/* keep in step with SaveFolder.java */
enum { SF_IDLE, SF_PICKING, SF_PICKED, SF_CANCELLED, SF_NOT_LOCAL };

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>

static jclass g_cls;

static JNIEnv *jenv(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return NULL;
    if (!g_cls) {
        jclass c = (*env)->FindClass(env, "io/github/hatdagger/armoredcorer/SaveFolder");
        if (!c) { (*env)->ExceptionClear(env); return NULL; }
        g_cls = (jclass)(*env)->NewGlobalRef(env, c);
        (*env)->DeleteLocalRef(env, c);
    }
    return env;
}

static void clear(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); }
}

/* A static method: "(Landroid/app/Activity;)V" / "...I", or "()V" / "()I". */
static int call(const char *name, const char *sig) {
    JNIEnv *env = jenv();
    if (!env) return 0;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, name, sig);
    if (!m) { clear(env); return 0; }
    const int with_act = sig[1] != ')';
    jobject act = with_act ? (jobject)SDL_GetAndroidActivity() : NULL;
    int r = 0;
    if (sig[SDL_strlen(sig) - 1] == 'I')
        r = with_act ? (*env)->CallStaticIntMethod(env, g_cls, m, act) : (*env)->CallStaticIntMethod(env, g_cls, m);
    else if (with_act) (*env)->CallStaticVoidMethod(env, g_cls, m, act);
    else (*env)->CallStaticVoidMethod(env, g_cls, m);
    clear(env);
    if (act) (*env)->DeleteLocalRef(env, act);
    return r;
}

static void picked_path(char *out, size_t size) {
    out[0] = 0;
    JNIEnv *env = jenv();
    if (!env) return;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, "picked", "()Ljava/lang/String;");
    if (!m) { clear(env); return; }
    jstring s = (jstring)(*env)->CallStaticObjectMethod(env, g_cls, m);
    clear(env);
    if (!s) return;
    const char *c = (*env)->GetStringUTFChars(env, s, NULL);
    if (c) { SDL_strlcpy(out, c, size); (*env)->ReleaseStringUTFChars(env, s, c); }
    (*env)->DeleteLocalRef(env, s);
}

int save_loc_supported(void) { return 1; }
static int has_access(void) { return call("hasAccess", "(Landroid/app/Activity;)I"); }
static void ask_access(void) { call("askAccess", "(Landroid/app/Activity;)V"); }
static void pick(void) { call("pick", "(Landroid/app/Activity;)V"); }
static int pick_state(void) { return call("state", "()I"); }
static void pick_reset(void) { call("reset", "()V"); }
#else
int save_loc_supported(void) { return 0; }
static int has_access(void) { return 1; }
static void ask_access(void) {}
static void pick(void) {}
static int pick_state(void) { return SF_IDLE; }
static void pick_reset(void) {}
static void picked_path(char *out, size_t size) { if (size) out[0] = 0; }
#endif

enum { R_CHOOSE, R_APP, R_BACK, R_COUNT };          /* the page */
enum { C_THEIRS, C_MINE, C_CANCEL, C_COUNT };       /* the folder already has saves */

static void say(save_loc_ui *ui, const char *m, int bad) {
    SDL_strlcpy(ui->msg, m, sizeof ui->msg);
    ui->msg_bad = bad;
}

/* Use `dir` ("" = the app's own folder) from the next start. */
static void switch_to(save_loc_ui *ui, const char *dir) {
    if (!acr_save_location_write(dir)) { say(ui, "COULD NOT WRITE THE SETTING. NOTHING CHANGED.", 1); return; }
    ui->view = 2;
    ui->cur = 0;
    ui->msg[0] = 0;
}

/* Copy this device's progress into `dir`, then switch. */
static void copy_mine_to(save_loc_ui *ui, const char *dir) {
    char *now = acr_save_path();
    const int ok = now && acr_save_items_copy(now, dir);
    SDL_free(now);
    if (!ok) { say(ui, "COPYING FAILED. NOTHING CHANGED.", 1); return; }
    switch_to(ui, dir);
}

/* A folder came back from the picker. */
static void picked(save_loc_ui *ui) {
    char p[1024];
    picked_path(p, sizeof p);
    pick_reset();
    size_t n = SDL_strlen(p);
    if (n && p[n - 1] != '/') SDL_strlcat(p, "/", sizeof p);
    if (!p[0]) { say(ui, "NO FOLDER PICKED.", 1); return; }
    if (SDL_strcmp(p, acr_save_location()) == 0) { say(ui, "THAT IS ALREADY THE SAVE FOLDER.", 0); return; }
    if (!acr_save_folder_usable(p)) { say(ui, "THE GAME CAN'T WRITE THERE. PICK ANOTHER FOLDER.", 1); return; }
    SDL_strlcpy(ui->picked, p, sizeof ui->picked);
    if (acr_save_items_present(p)) { ui->view = 1; ui->cur = C_THEIRS; ui->msg[0] = 0; return; }
    copy_mine_to(ui, p);   /* an empty folder: this device's progress goes in */
}

static void poll(save_loc_ui *ui) {
    if (ui->view != 0) return;
    switch (pick_state()) {
    case SF_PICKED: picked(ui); break;
    case SF_CANCELLED: pick_reset(); say(ui, "NO FOLDER PICKED.", 0); break;
    case SF_NOT_LOCAL: pick_reset(); say(ui, "PICK A FOLDER ON THE DEVICE OR ITS SD CARD.", 1); break;
    default: break;
    }
}

void save_loc_open(save_loc_ui *ui) {
    memset(ui, 0, sizeof *ui);
    pick_reset();
    if (acr_save_location_missing()) say(ui, "THE SAVE FOLDER COULDN'T BE REACHED: USING APP STORAGE.", 1);
}

int save_loc_input(save_loc_ui *ui, garage_action a) {
    poll(ui);
    if (a == GA_NONE) return SAVE_LOC_STAY;
    if (ui->view == 2) return a == GA_OK ? SAVE_LOC_QUIT : SAVE_LOC_STAY;
    const int rows = ui->view == 1 ? C_COUNT : R_COUNT;
    if (a == GA_UP) ui->cur = (ui->cur + rows - 1) % rows;
    if (a == GA_DOWN) ui->cur = (ui->cur + 1) % rows;
    if (a == GA_CANCEL) {
        if (ui->view == 1) { ui->view = 0; ui->cur = R_CHOOSE; return SAVE_LOC_STAY; }
        return SAVE_LOC_LEAVE;
    }
    if (a != GA_OK) return SAVE_LOC_STAY;
    if (ui->view == 1) {
        if (ui->cur == C_THEIRS) switch_to(ui, ui->picked);
        else if (ui->cur == C_MINE) copy_mine_to(ui, ui->picked);
        else { ui->view = 0; ui->cur = R_CHOOSE; }
        return SAVE_LOC_STAY;
    }
    switch (ui->cur) {
    case R_CHOOSE:
        if (pick_state() == SF_PICKING) return SAVE_LOC_STAY;
        if (!has_access()) {
            ask_access();
            ui->asked = 1;
            say(ui, "ALLOW \"ALL FILES ACCESS\", COME BACK, PRESS A AGAIN.", 0);
            return SAVE_LOC_STAY;
        }
        ui->msg[0] = 0;
        pick();
        return SAVE_LOC_STAY;
    case R_APP: {
        if (!acr_save_location()[0] && !acr_save_location_missing()) return SAVE_LOC_STAY;   /* already */
        char *pref = acr_pref_path();
        if (acr_save_location()[0]) {
            /* bring the folder's progress home, so play goes on from it */
            const int ok = pref && acr_save_items_copy(acr_save_location(), pref);
            if (!ok) { SDL_free(pref); say(ui, "COPYING FAILED. NOTHING CHANGED.", 1); return SAVE_LOC_STAY; }
        }
        SDL_free(pref);
        switch_to(ui, "");
        return SAVE_LOC_STAY;
    }
    default: return SAVE_LOC_LEAVE;
    }
}

/* A long path: its end, after "...". */
static void fit(char *out, size_t size, const char *s, size_t max) {
    const size_t n = SDL_strlen(s);
    if (n <= max) SDL_strlcpy(out, s, size);
    else SDL_snprintf(out, size, "...%s", s + n - (max - 3));
    for (char *p = out; *p; ++p) *p = (char)SDL_toupper((unsigned char)*p);
}

static void row(float lx, float w, float y, int sel, int dim, const char *label) {
    if (sel) ui_select(lx + 8, y - 4, w - 16, 16);
    if (dim) acr_hud_text(lx + 16, y, label, DIM);
    else acr_hud_text(lx + 16, y, label, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
}

void save_loc_draw(save_loc_ui *ui, float hud_w) {
    poll(ui);
    const float w = 460, lx = hud_w * 0.5f - w * 0.5f;
    char line[96];

    ui_back(hud_w);
    ui_header(hud_w, "SYSTEM", "SAVE LOCATION", NULL);
    ui_panel(lx, 40, w, 230);

    acr_hud_text(lx + 16, 56, "YOUR SAVES ARE IN:", DIM);
    if (acr_save_location()[0]) fit(line, sizeof line, acr_save_location(), 54);
    else SDL_strlcpy(line, "APP STORAGE (THIS DEVICE ONLY)", sizeof line);
    acr_hud_text(lx + 16, 72, line, WHITE);

    if (ui->view == 2) {
        acr_hud_text(lx + 16, 100, "DONE. THE NEW PLACE IS USED", WHITE);
        acr_hud_text(lx + 16, 116, "FROM THE NEXT START.", WHITE);
        row(lx, w, 158, 1, 0, "CLOSE THE GAME");
        acr_hud_text(lx + 16, 186, "THEN START IT AGAIN.", DIM);
        ui_footer(hud_w, "A CLOSE THE GAME", NULL);
        return;
    }
    if (ui->view == 1) {
        fit(line, sizeof line, ui->picked, 54);
        acr_hud_text(lx + 16, 100, line, WHITE);
        acr_hud_text(lx + 16, 116, "ALREADY HAS SAVES (ANOTHER DEVICE'S?).", WARN);
        static const char *const k_conf[C_COUNT] = {
            "USE THE SAVES IN THAT FOLDER", "REPLACE THEM WITH THIS DEVICE'S", "CANCEL" };
        for (int r = 0; r < C_COUNT; ++r) row(lx, w, 150 + r * 22.0f, r == ui->cur, 0, k_conf[r]);
        acr_hud_text(lx + 16, 222, "THIS DEVICE'S OWN COPY IS KEPT EITHER WAY.", DIM);
        ui_footer(hud_w, "UP/DOWN CHOOSE   A SELECT   B BACK", NULL);
        return;
    }

    if (ui->msg[0]) {
        if (ui->msg_bad) acr_hud_text(lx + 16, 98, ui->msg, WARN);
        else acr_hud_text(lx + 16, 98, ui->msg, WHITE);
    } else if (pick_state() == SF_PICKING) acr_hud_text(lx + 16, 98, "PICK A FOLDER ON ANDROID'S SCREEN.", WHITE);

    const int on_app = !acr_save_location()[0] && !acr_save_location_missing();
    row(lx, w, 150, ui->cur == R_CHOOSE, 0, "CHOOSE A FOLDER");
    row(lx, w, 172, ui->cur == R_APP, on_app, "USE APP STORAGE");
    row(lx, w, 194, ui->cur == R_BACK, 0, "BACK");

    acr_hud_text(lx + 16, 282, "FOR ONE SAVE ON SEVERAL DEVICES (E.G. SYNCTHING).", DIM);
    acr_hud_text(lx + 16, 298, "SETTINGS, CONTROLS AND THE DISC STAY PER DEVICE.", DIM);
    acr_hud_text(lx + 16, 314, "SAVE FIRST. PLAY ON ONE DEVICE AT A TIME.", DIM);
    ui_footer(hud_w, "UP/DOWN CHOOSE   A SELECT   B BACK", NULL);
}
