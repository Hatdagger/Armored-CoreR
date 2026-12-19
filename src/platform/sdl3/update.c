#include "update.h"
#include "ac1_workbench.h"
#include "pref_path.h"
#include "ui_style.h"

#include <SDL3/SDL.h>

#include <string.h>

#ifndef ACR_GEN2
#define ACR_GEN2 0   /* [Gen2] CMake ACR_GEN2 (docs/GEN2-GATE.md) */
#endif

#include "../../render/acr_render.h"

#define WHITE UI_WHITE
#define DIM UI_DIM
#define HILITE UI_HILITE
#define WARN 255, 120, 100

#ifdef SDL_PLATFORM_ANDROID
#define ANDROID_UI 1
#else
#define ANDROID_UI 0
#endif

enum { R_CHECK, R_INSTALL, R_CHANNEL, R_BACK, R_COUNT };

/* UPDATE CHANNEL (2026-12-17 audit, docs/UPDATES.md): which release the page
 * reads. STABLE (the default) is the "desktop-stable" / "android-stable"
 * release, which only changes when the owner promotes a build that was
 * tested (the "Promote to stable" workflow). TEST is "desktop-latest" /
 * "android-latest", replaced by every push to main. The choice is one word
 * in <pref>/update-channel.txt; no file, or anything else in it, is STABLE. */
enum { CH_STABLE, CH_TEST };
static int g_channel = -1;       /* -1: not read yet */
static int g_channel_forced = 0; /* the self-test always reads TEST (see update_selftest) */

static void channel_file(char *out, size_t size) {
    char *pref = acr_pref_path();
    SDL_snprintf(out, size, "%supdate-channel.txt", pref ? pref : "");
    SDL_free(pref);
}

static int channel(void) {
    if (g_channel_forced) return CH_TEST;
    if (g_channel < 0) {
        char path[1100];
        channel_file(path, sizeof path);
        size_t n = 0;
        char *txt = (char *)SDL_LoadFile(path, &n);
        g_channel = txt && SDL_strncmp(txt, "test", 4) == 0 ? CH_TEST : CH_STABLE;
        SDL_free(txt);
    }
    return g_channel;
}

static void channel_set(int ch) {
    char path[1100];
    channel_file(path, sizeof path);
    const char *word = ch == CH_TEST ? "test\n" : "stable\n";
    acr_save_file(path, word, SDL_strlen(word));
    g_channel = ch;
}

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>

/* io.github.hatdagger.armoredcorer.Updater, looked up once. */
static jclass g_cls;

static JNIEnv *jenv(void) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return NULL;
    if (!g_cls) {
        jclass c = (*env)->FindClass(env, "io/github/hatdagger/armoredcorer/Updater");
        if (!c) { (*env)->ExceptionClear(env); return NULL; }
        g_cls = (jclass)(*env)->NewGlobalRef(env, c);
        (*env)->DeleteLocalRef(env, c);
    }
    return env;
}

static void clear(JNIEnv *env) {
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionDescribe(env); (*env)->ExceptionClear(env); }
}

/* A static method taking the activity (sig "(Landroid/app/Activity;)V" or "...I"). */
static int call_activity(const char *name, const char *sig) {
    JNIEnv *env = jenv();
    if (!env) return 0;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, name, sig);
    if (!m) { clear(env); return 0; }
    jobject act = (jobject)SDL_GetAndroidActivity();
    int r = 0;
    if (sig[SDL_strlen(sig) - 1] == 'I') r = (*env)->CallStaticIntMethod(env, g_cls, m, act);
    else (*env)->CallStaticVoidMethod(env, g_cls, m, act);
    clear(env);
    if (act) (*env)->DeleteLocalRef(env, act);
    return r;
}

static int get_int(const char *name) {
    JNIEnv *env = jenv();
    if (!env) return 0;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, name, "()I");
    if (!m) { clear(env); return 0; }
    const int r = (*env)->CallStaticIntMethod(env, g_cls, m);
    clear(env);
    return r;
}

/* A String, upper-cased for the HUD font. */
static void get_text(JNIEnv *env, jstring s, char *out, size_t size) {
    out[0] = 0;
    if (!s) return;
    const char *c = (*env)->GetStringUTFChars(env, s, NULL);
    if (c) {
        SDL_strlcpy(out, c, size);
        (*env)->ReleaseStringUTFChars(env, s, c);
    }
    (*env)->DeleteLocalRef(env, s);
    for (char *p = out; *p; ++p) *p = (char)SDL_toupper((unsigned char)*p);
}

static void get_string(const char *name, char *out, size_t size) {
    out[0] = 0;
    JNIEnv *env = jenv();
    if (!env) return;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, name, "()Ljava/lang/String;");
    if (!m) { clear(env); return; }
    jstring s = (jstring)(*env)->CallStaticObjectMethod(env, g_cls, m);
    clear(env);
    get_text(env, s, out, size);
}

static void local_name(char *out, size_t size) {
    out[0] = 0;
    JNIEnv *env = jenv();
    if (!env) return;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, "localName", "(Landroid/app/Activity;)Ljava/lang/String;");
    if (!m) { clear(env); return; }
    jobject act = (jobject)SDL_GetAndroidActivity();
    jstring s = (jstring)(*env)->CallStaticObjectMethod(env, g_cls, m, act);
    clear(env);
    if (act) (*env)->DeleteLocalRef(env, act);
    get_text(env, s, out, size);
}

int update_selftest(const char *report) { (void)report; return 0; }   /* Updater.java does the work */
int update_supported(void) { return 1; }
/* Updater.java reads the release this names (0 stable, 1 test). */
static void send_channel(void) {
    JNIEnv *env = jenv();
    if (!env) return;
    jmethodID m = (*env)->GetStaticMethodID(env, g_cls, "setChannel", "(I)V");
    if (!m) { clear(env); return; }
    (*env)->CallStaticVoidMethod(env, g_cls, m, (jint)channel());
    clear(env);
}
static void do_check(void) { send_channel(); call_activity("check", "(Landroid/app/Activity;)V"); }
static void do_install(void) { call_activity("install", "(Landroid/app/Activity;)V"); }
static int local_build(void) { return call_activity("localBuild", "(Landroid/app/Activity;)I"); }

#else   /* Windows / Linux: the "desktop-stable" / "desktop-latest" GitHub release */

/* The PC build fetches with the system's curl and unpacks with tar (both
 * ship with Windows 10+ and every desktop Linux). The new files go to a
 * staging folder; RESTART runs a small script that waits for the game to
 * close, copies them over this install and starts it again. Saves live in
 * the pref folder, so they are never touched. */

#ifdef SDL_PLATFORM_WINDOWS
#include <windows.h>
#define ACR_ARCHIVE "armored-corer-windows-x64.zip"
#define ACR_SIZE_LINE 3
#define ACR_HASH_LINE 5
static unsigned long my_pid(void) { return (unsigned long)GetCurrentProcessId(); }
#else
#include <unistd.h>
#define ACR_ARCHIVE "armored-corer-linux-x64.tar.gz"
#define ACR_SIZE_LINE 4
#define ACR_HASH_LINE 6
static unsigned long my_pid(void) { return (unsigned long)getpid(); }
#endif

#ifndef ACR_BUILD_NUMBER
#define ACR_BUILD_NUMBER 0
#endif
#define ACR_URL_STABLE "https://github.com/Hatdagger/Armored-CoreR/releases/download/desktop-stable/"
#define ACR_URL_TEST   "https://github.com/Hatdagger/Armored-CoreR/releases/download/desktop-latest/"

static SDL_AtomicInt g_state, g_remote;
static SDL_AtomicInt g_busy;
static char g_msg[160], g_remote_text[64];
static Sint64 g_remote_size;
static char g_remote_hash[65];   /* the archive's SHA-256 from version.txt; empty on releases made before 2026-12-19 */
static char g_dir[1024];   /* pref/update/ */

static const char *dir(void) {
    if (!g_dir[0]) {
        char *pref = acr_pref_path();
        SDL_snprintf(g_dir, sizeof g_dir, "%supdate%s", pref ? pref : "",
#ifdef SDL_PLATFORM_WINDOWS
                     "\\");
#else
                     "/");
#endif
        SDL_free(pref);
        SDL_CreateDirectory(g_dir);
    }
    return g_dir;
}

static void fail(const char *m) {
    SDL_strlcpy(g_msg, m, sizeof g_msg);
    for (char *p = g_msg; *p; ++p) *p = (char)SDL_toupper((unsigned char)*p);
    SDL_SetAtomicInt(&g_state, UPDATE_FAILED);
}

/* A helper program started by the updater (curl, tar, the swap script).
 *
 * Windows: started with CreateProcessW directly, not SDL_CreateProcess. The
 * game is a windowed program with no console, so it has no standard handles;
 * SDL's default is to pass the parent's on (DuplicateHandle of
 * GetStdHandle()), which fails there, and nothing started at all: "COULD
 * NOT REACH GITHUB" with curl installed (owner, 2026-12-01, builds 866 and
 * 931). SDL's "background" option avoids that but always reports exit code
 * 0, and the download needs the real one. CREATE_NO_WINDOW also keeps a
 * console window from flashing up over the game.
 *
 * Linux: SDL_CreateProcess without the game's LD_PRELOAD / LD_LIBRARY_PATH:
 * under Steam (Steam Deck, Big Picture) those point at Steam's own libraries
 * and can stop the system's curl, tar or sh from working at all. */
#ifdef SDL_PLATFORM_WINDOWS
typedef HANDLE child;
#define NO_CHILD NULL

/* Adds one argument to a command line, quoted as CommandLineToArgvW reads it. */
static void cmdline_add(char *out, size_t size, const char *arg) {
    size_t n = SDL_strlen(out);
    #define PUT(c_) do { if (n + 1 < size) out[n++] = (c_); } while (0)
    if (n) PUT(' ');
    if (arg[0] && !SDL_strpbrk(arg, " \t\"")) {
        for (const char *c = arg; *c; ++c) PUT(*c);
    } else {
        PUT('"');
        for (const char *c = arg;; ++c) {
            int slashes = 0;
            while (*c == '\\') { ++slashes; ++c; }
            if (!*c) { for (int k = 0; k < slashes * 2; ++k) PUT('\\'); break; }
            if (*c == '"') { for (int k = 0; k < slashes * 2 + 1; ++k) PUT('\\'); }
            else { for (int k = 0; k < slashes; ++k) PUT('\\'); }
            PUT(*c);
        }
        PUT('"');
    }
    #undef PUT
    out[n] = 0;
}

static child spawn(const char *const *args) {
    char line[4096];
    WCHAR wide[4096];
    line[0] = 0;
    for (int i = 0; args[i]; ++i) cmdline_add(line, sizeof line, args[i]);
    if (!MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, (int)SDL_arraysize(wide))) return NO_CHILD;
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    SDL_zero(si);
    SDL_zero(pi);
    si.cb = sizeof si;
    if (!CreateProcessW(NULL, wide, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        SDL_Log("update: could not start %s (Windows error %lu)", args[0], (unsigned long)GetLastError());
        return NO_CHILD;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

/* 1 once it has exited (`code` = its exit code); `block` waits for that. */
static int child_wait(child c, int block, int *code) {
    if (WaitForSingleObject(c, block ? INFINITE : 0) != WAIT_OBJECT_0) return 0;
    DWORD ec = 1;
    GetExitCodeProcess(c, &ec);
    *code = (int)ec;
    return 1;
}

static void child_close(child c) { CloseHandle(c); }

#else
typedef SDL_Process *child;
#define NO_CHILD NULL

static child spawn(const char *const *args) {
    SDL_Environment *env = SDL_CreateEnvironment(true);
    if (!env) return SDL_CreateProcess(args, false);
    SDL_UnsetEnvironmentVariable(env, "LD_PRELOAD");
    SDL_UnsetEnvironmentVariable(env, "LD_LIBRARY_PATH");
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    /* the SDL_Environment itself, not its list of strings (that crashed:
     * builds 927-934 on Linux, found by --update-selftest) */
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_Process *p = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    SDL_DestroyEnvironment(env);
    if (!p) SDL_Log("update: could not start %s: %s", args[0], SDL_GetError());
    return p;
}

static int child_wait(child c, int block, int *code) { return SDL_WaitProcess(c, block != 0, code) ? 1 : 0; }
static void child_close(child c) { SDL_DestroyProcess(c); }
#endif

/* Runs a program and waits; 1 when it exited with 0. */
static int run(const char *const *args) {
    child c = spawn(args);
    if (c == NO_CHILD) return 0;
    int code = -1;
    child_wait(c, 1, &code);
    child_close(c);
    return code == 0;
}

/* Download tools, tried in order until one works:
 * Windows: curl (PATH), System32's curl.exe, PowerShell;
 * Linux: curl, wget, python3. */
enum { DL_TOOLS = 3 };
#ifdef SDL_PLATFORM_WINDOWS
static const char *const k_tool_name[DL_TOOLS] = { "CURL", "CURL", "POWERSHELL" };
#else
static const char *const k_tool_name[DL_TOOLS] = { "CURL", "WGET", "PYTHON3" };
#endif

/* Starts tool `i` fetching `url` to `to` (NULL if it isn't there). */
static child spawn_download(int i, const char *url, const char *to) {
#ifdef SDL_PLATFORM_WINDOWS
    static char sys_curl[MAX_PATH + 32], cmd[2600];
    if (i == 0) {
        const char *a[] = { "curl", "-fsSL", "--retry", "2", "-o", to, url, NULL };
        return spawn(a);
    }
    if (i == 1) {
        const char *root = SDL_getenv("SystemRoot");
        SDL_snprintf(sys_curl, sizeof sys_curl, "%s\\System32\\curl.exe", root ? root : "C:\\Windows");
        const char *a[] = { sys_curl, "-fsSL", "--retry", "2", "-o", to, url, NULL };
        return spawn(a);
    }
    char to_q[2200];   /* a ' in the path (a user called O'Brien) is doubled inside '...' */
    size_t q = 0;
    for (const char *c = to; *c && q + 2 < sizeof to_q; ++c) { if (*c == '\'') to_q[q++] = '\''; to_q[q++] = *c; }
    to_q[q] = 0;
    SDL_snprintf(cmd, sizeof cmd,
                 "$ProgressPreference='SilentlyContinue';"
                 "[Net.ServicePointManager]::SecurityProtocol=[Net.SecurityProtocolType]::Tls12;"
                 "Invoke-WebRequest -UseBasicParsing -Uri '%s' -OutFile '%s'", url, to_q);
    const char *a[] = { "powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", cmd, NULL };
    return spawn(a);
#else
    if (i == 0) {
        const char *a[] = { "curl", "-fsSL", "--retry", "2", "-o", to, url, NULL };
        return spawn(a);
    }
    if (i == 1) {
        const char *a[] = { "wget", "-q", "-O", to, url, NULL };
        return spawn(a);
    }
    const char *a[] = { "python3", "-c",
                        "import sys,urllib.request;urllib.request.urlretrieve(sys.argv[1],sys.argv[2])",
                        url, to, NULL };
    return spawn(a);
#endif
}

/* Why the last download failed, for the message (kept short for 240p). */
static char g_why[64];

static void curl_reason(int code) {
    const char *w = code == 6 ? "NO INTERNET / DNS" : code == 7 ? "CONNECTION REFUSED"
                  : code == 22 ? "FILE NOT ON GITHUB" : code == 28 ? "TIMED OUT"
                  : code == 35 || code == 60 || code == 77 ? "SSL / CERTIFICATE" : NULL;
    if (w) SDL_snprintf(g_why, sizeof g_why, "%s, CURL %d", w, code);
    else SDL_snprintf(g_why, sizeof g_why, "CURL ERROR %d", code);
}

/* Downloads `file` from the release to `to`, trying each tool; with
 * `progress_size` > 0 it updates g_progress as the file grows. 1 = done. */
static SDL_AtomicInt g_progress;
static int download(const char *file, const char *to, Sint64 progress_size) {
    char url[256];
    SDL_snprintf(url, sizeof url, "%s%s", channel() == CH_TEST ? ACR_URL_TEST : ACR_URL_STABLE, file);
    g_why[0] = 0;
    int started = 0;
    for (int i = 0; i < DL_TOOLS; ++i) {
        SDL_RemovePath(to);
        child p = spawn_download(i, url, to);
        if (p == NO_CHILD) continue;   /* spawn logged why */
        int code = -1;
        while (!child_wait(p, 0, &code)) {
            SDL_PathInfo info;
            if (progress_size > 0 && SDL_GetPathInfo(to, &info))
                SDL_SetAtomicInt(&g_progress, (int)SDL_min(99, info.size * 100 / progress_size));
            SDL_Delay(200);
        }
        child_close(p);
        SDL_PathInfo info;
        if (code == 0 && SDL_GetPathInfo(to, &info) && info.size > 0) return 1;
        SDL_Log("update: %s failed fetching %s (exit %d)", k_tool_name[i], file, code);
        /* keep the first tool's reason: it is the most telling */
        if (!started) {
            if (SDL_strcmp(k_tool_name[i], "CURL") == 0) curl_reason(code);
            else SDL_snprintf(g_why, sizeof g_why, "%s ERROR %d", k_tool_name[i], code);
        }
        started = 1;
    }
    if (!started)
#ifdef SDL_PLATFORM_WINDOWS
        SDL_strlcpy(g_why, "COULD NOT START CURL OR POWERSHELL", sizeof g_why);
#else
        SDL_strlcpy(g_why, "NO CURL, WGET OR PYTHON3 FOUND", sizeof g_why);
#endif
    return 0;
}

static int check_thread(void *u) {
    (void)u;
    char path[1100];
    SDL_snprintf(path, sizeof path, "%sversion.txt", dir());
    SDL_RemovePath(path);
    SDL_SetAtomicInt(&g_remote, 0);   /* nothing from the other channel's last check is offered if this one fails */
    if (!download("version.txt", path, 0)) {
        char m[160];
        SDL_snprintf(m, sizeof m, "Could not reach GitHub (%s)", g_why);
        fail(m);
        goto done;
    }
    size_t n = 0;
    char *txt = (char *)SDL_LoadFile(path, &n);
    if (!txt) { fail("Could not read the version file"); goto done; }
    /* build, commit, date, windows size, linux size, windows sha256, linux sha256 */
    char *lines[8] = {0};
    int count = 0;
    for (char *t = txt, *save = NULL; count < 8 && (t = SDL_strtok_r(count ? NULL : t, "\r\n", &save)); ++count)
        lines[count] = t;
    const int remote = lines[0] ? SDL_atoi(lines[0]) : 0;
    g_remote_size = lines[ACR_SIZE_LINE] ? (Sint64)SDL_strtoll(lines[ACR_SIZE_LINE], NULL, 10) : 0;
    g_remote_hash[0] = 0;
    if (lines[ACR_HASH_LINE] && SDL_strlen(lines[ACR_HASH_LINE]) >= 64) {
        SDL_strlcpy(g_remote_hash, lines[ACR_HASH_LINE], sizeof g_remote_hash);
        for (char *p = g_remote_hash; *p; ++p) *p = (char)SDL_tolower((unsigned char)*p);
    }
    SDL_snprintf(g_remote_text, sizeof g_remote_text, "%s %s", lines[1] ? lines[1] : "", lines[2] ? lines[2] : "");
    for (char *p = g_remote_text; *p; ++p) *p = (char)SDL_toupper((unsigned char)*p);
    SDL_free(txt);
    if (remote <= 0) { fail("No desktop build has been published yet"); goto done; }
    SDL_SetAtomicInt(&g_remote, remote);
    SDL_SetAtomicInt(&g_state, remote > ACR_BUILD_NUMBER ? UPDATE_AVAILABLE
                             : remote < ACR_BUILD_NUMBER ? UPDATE_NEWER_HERE : UPDATE_UP_TO_DATE);
done:
    SDL_SetAtomicInt(&g_busy, 0);
    return 0;
}

static int install_thread(void *u) {
    (void)u;
    char archive[1100], staged[1100];
    SDL_snprintf(archive, sizeof archive, "%s%s", dir(), ACR_ARCHIVE);
    SDL_snprintf(staged, sizeof staged, "%snew", dir());
    SDL_RemovePath(archive);
    SDL_SetAtomicInt(&g_progress, 0);

    if (!download(ACR_ARCHIVE, archive, g_remote_size)) {
        char m[160];
        SDL_snprintf(m, sizeof m, "Download failed (%s)", g_why);
        fail(m);
        goto done;
    }
    SDL_SetAtomicInt(&g_progress, 100);

    /* The hash check (2026-12-19): the archive must match the SHA-256 that
     * version.txt lists, or nothing is unpacked. Releases from before this
     * have no hash line: those are taken as before (logged). */
    if (g_remote_hash[0]) {
        char got[65];
        if (!ac1wb_sha256_file(archive, got)) { fail("Could not read the download"); goto done; }
        if (SDL_strcmp(got, g_remote_hash) != 0) {
            SDL_Log("update: hash mismatch: got %s, version.txt says %s", got, g_remote_hash);
            SDL_RemovePath(archive);
            fail("Download damaged (hash check failed). Try again");
            goto done;
        }
        SDL_Log("update: hash ok (%s)", got);
    } else {
        SDL_Log("update: version.txt lists no hash (older release): not checked");
    }

    /* a clean staging folder, then unpack */
#ifdef SDL_PLATFORM_WINDOWS
    const char *rm[] = { "cmd.exe", "/c", "rmdir", "/s", "/q", staged, NULL };
#else
    const char *rm[] = { "rm", "-rf", staged, NULL };
#endif
    run(rm);
    SDL_CreateDirectory(staged);
    const char *untar[] = { "tar", "-xf", archive, "-C", staged, NULL };
    if (!run(untar)) { fail("Could not unpack the download"); goto done; }
    SDL_SetAtomicInt(&g_state, UPDATE_CONFIRM);
done:
    SDL_SetAtomicInt(&g_busy, 0);
    return 0;
}

static int start(SDL_ThreadFunction fn, int state) {
    if (SDL_GetAtomicInt(&g_busy)) return 0;
    SDL_SetAtomicInt(&g_busy, 1);
    g_msg[0] = 0;
    SDL_SetAtomicInt(&g_state, state);
    SDL_Thread *t = SDL_CreateThread(fn, "acr-update", NULL);
    if (!t) { SDL_SetAtomicInt(&g_busy, 0); fail("Could not start the updater"); return 0; }
    SDL_DetachThread(t);
    return 1;
}

/* Writes the swap script, starts it and closes the game. */
static void restart(void) {
    const char *base = SDL_GetBasePath();
    char script[1100], staged[1100];
    SDL_snprintf(staged, sizeof staged, "%snew", dir());
#ifdef SDL_PLATFORM_WINDOWS
    SDL_snprintf(script, sizeof script, "%sapply.bat", dir());
    char body[4096];
    SDL_snprintf(body, sizeof body,
        "@echo off\r\n"
        ":wait\r\n"
        "tasklist /FI \"PID eq %lu\" 2>nul | find \"%lu\" >nul && (ping -n 2 127.0.0.1 >nul & goto wait)\r\n"
        "xcopy /E /Y /Q /I \"%s\\*\" \"%s.\" <nul >nul\r\n"
        "start \"\" \"%sarmored-corer.exe\"\r\n",
        my_pid(), my_pid(), staged, base, base);
    if (!SDL_SaveFile(script, body, SDL_strlen(body))) { fail("Could not write the update script"); return; }
    const char *args[] = { "cmd.exe", "/c", script, NULL };
#else
    SDL_snprintf(script, sizeof script, "%sapply.sh", dir());
    char body[4096];
    SDL_snprintf(body, sizeof body,
        "#!/bin/sh\n"
        "while kill -0 %lu 2>/dev/null; do sleep 1; done\n"
        "cp -rf \"%s\"/. \"%s\"\n"
        "chmod +x \"%sarmored-corer\" \"%sacr-import\" \"%sacr-ranker\" 2>/dev/null\n"
        "cd \"%s\" && exec ./armored-corer\n",
        my_pid(), staged, base, base, base, base, base);
    if (!SDL_SaveFile(script, body, SDL_strlen(body))) { fail("Could not write the update script"); return; }
    const char *args[] = { "sh", script, NULL };
#endif
#ifdef SDL_PLATFORM_WINDOWS
    child p = spawn(args);   /* hidden: the script has no window of its own */
    if (p == NO_CHILD) { fail("Could not start the update script"); return; }
    CloseHandle(p);          /* the script outlives the game */
#else
    /* with the game's own environment (Steam's included): the script starts
     * the game again. Not destroyed: it outlives the game. */
    SDL_Process *p = SDL_CreateProcess(args, false);
    if (!p) { fail("Could not start the update script"); return; }
#endif
    SDL_Event q;
    SDL_zero(q);
    q.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&q);
}

int update_supported(void) { return 1; }

/* `armored-corer --update-selftest [report.txt]`: the check and the download
 * + unpack, done in order with the same helpers the page uses, without
 * opening a window. 0 = all worked. The build runs it on Windows and Linux
 * (.github/workflows/build.yml), and a player can run it to see why an
 * update fails. Nothing is installed: the files stay in the staging folder. */
int update_selftest(const char *report) {
    char text[512];
    int rc = 0;
    /* Always the TEST release: the build runs this, and that release is the
     * one every push to main fills (the stable one changes only by hand). */
    g_channel_forced = 1;
    SDL_SetAtomicInt(&g_busy, 1);
    check_thread(NULL);
    if (SDL_GetAtomicInt(&g_state) == UPDATE_FAILED) {
        rc = 1;
        SDL_snprintf(text, sizeof text, "check: FAILED: %s\n", g_msg);
    } else {
        const int remote = SDL_GetAtomicInt(&g_remote);
        SDL_SetAtomicInt(&g_busy, 1);
        install_thread(NULL);
        char exe[1200];
        SDL_PathInfo info;
#ifdef SDL_PLATFORM_WINDOWS
        SDL_snprintf(exe, sizeof exe, "%snew\\armored-corer.exe", dir());
#else
        SDL_snprintf(exe, sizeof exe, "%snew/armored-corer", dir());
#endif
        if (SDL_GetAtomicInt(&g_state) != UPDATE_CONFIRM) {
            rc = 2;
            SDL_snprintf(text, sizeof text, "check: ok (build %d)\ndownload + unpack: FAILED: %s\n", remote, g_msg);
        } else if (!SDL_GetPathInfo(exe, &info) || info.size <= 0) {
            rc = 3;
            SDL_snprintf(text, sizeof text, "check: ok (build %d)\ndownload + unpack: ok\nthe game is missing from the unpacked files\n", remote);
        } else {
            SDL_snprintf(text, sizeof text, "check: ok (build %d; this is %d)\ndownload + unpack: ok (%d bytes)\n",
                         remote, ACR_BUILD_NUMBER, (int)info.size);
        }
    }
    SDL_Log("%s", text);
    if (report) SDL_SaveFile(report, text, SDL_strlen(text));
    return rc;
}

/* [Gen2] A Gen 2 PC build (ACR_GEN2 on, CI artifact armored-corer-windows-x64-gen2,
 * docs/GEN2-GATE.md) is not published on any release, so the desktop-latest
 * release would swap it for the normal game: it never updates itself, like
 * the Android Gen 2 app (Updater.java). The self-test above still runs. */
#define GEN2_NO_UPDATE "ACR Gen 2 is a private test build: get a newer one from GitHub Actions"
static void do_check(void) {
    if (ACR_GEN2) { fail(GEN2_NO_UPDATE); return; }
    start(check_thread, UPDATE_CHECKING);
}
static void do_install(void) {
    if (ACR_GEN2) { fail(GEN2_NO_UPDATE); return; }
    if (SDL_GetAtomicInt(&g_state) == UPDATE_CONFIRM) restart();
    else start(install_thread, UPDATE_DOWNLOADING);
}
static int local_build(void) { return ACR_BUILD_NUMBER; }
static int get_int(const char *name) {
    if (SDL_strcmp(name, "state") == 0) return SDL_GetAtomicInt(&g_state);
    if (SDL_strcmp(name, "remoteBuild") == 0) return SDL_GetAtomicInt(&g_remote);
    if (SDL_strcmp(name, "progress") == 0) return SDL_GetAtomicInt(&g_progress);
    return 0;
}
static void get_string(const char *name, char *out, size_t size) {
    out[0] = 0;
    if (SDL_GetAtomicInt(&g_busy)) return;   /* written by the worker */
    if (SDL_strcmp(name, "message") == 0) SDL_strlcpy(out, g_msg, size);
    else if (SDL_strcmp(name, "remoteText") == 0) SDL_strlcpy(out, g_remote_text, size);
}
static void local_name(char *out, size_t size) {
    if (ACR_BUILD_NUMBER > 0) SDL_snprintf(out, size, "0.1-TEST.%d (PC)", ACR_BUILD_NUMBER);
    else SDL_strlcpy(out, "LOCAL PC BUILD", size);
}

#endif

void update_open(update_ui *ui) {
    memset(ui, 0, sizeof *ui);
    (void)channel();   /* read the saved choice here, before the worker starts */
    do_check();
}

/* The channel row: switches, saves the choice and checks the other release.
 * Anything already downloaded from the old channel is asked for again. */
static void channel_toggle(void) {
    channel_set(channel() == CH_TEST ? CH_STABLE : CH_TEST);
    do_check();
}

static int can_install(int state) {
    return state == UPDATE_AVAILABLE || state == UPDATE_NEEDS_PERMISSION ||
#ifndef SDL_PLATFORM_ANDROID
           state == UPDATE_CONFIRM ||
#endif
           (state == UPDATE_FAILED && get_int("remoteBuild") > local_build());
}

int update_input(update_ui *ui, garage_action a) {
    if (a == GA_NONE) return 0;
    if (a == GA_UP) ui->cur = (ui->cur + R_COUNT - 1) % R_COUNT;
    if (a == GA_DOWN) ui->cur = (ui->cur + 1) % R_COUNT;
    if (a == GA_CANCEL) return 1;
    if (a != GA_OK) return 0;
    const int state = get_int("state");
    switch (ui->cur) {
    case R_CHECK:
        if (state != UPDATE_CHECKING && state != UPDATE_DOWNLOADING) do_check();
        return 0;
    case R_INSTALL:
        if (can_install(state)) do_install();
        return 0;
    case R_CHANNEL:
        if (state != UPDATE_CHECKING && state != UPDATE_DOWNLOADING) channel_toggle();
        return 0;
    default: return 1;
    }
}

void update_draw(update_ui *ui, float hud_w) {
    const float w = 460, lx = hud_w * 0.5f - w * 0.5f;
    const int state = get_int("state"), remote = get_int("remoteBuild");
    const int test = channel() == CH_TEST;
    char here[64], line[96], msg[160], remote_text[64];
    local_name(here, sizeof here);
    get_string("remoteText", remote_text, sizeof remote_text);
    get_string("message", msg, sizeof msg);

    ui_back(hud_w);
    ui_header(hud_w, "SYSTEM", "UPDATES", NULL);
    ui_panel(lx, 40, w, 210);

    SDL_snprintf(line, sizeof line, "THIS BUILD    %s", here);
    acr_hud_text(lx + 16, 56, line, WHITE);
    if (remote > 0) {
        SDL_snprintf(line, sizeof line, "%s  0.1-TEST.%d %s", test ? "TEST BUILD  " : "STABLE BUILD", remote, remote_text);
        acr_hud_text(lx + 16, 74, line, WHITE);
    }

    /* what is going on */
    const char *status = "";
    switch (state) {
    case UPDATE_CHECKING: status = "CHECKING GITHUB..."; break;
    case UPDATE_UP_TO_DATE: status = "UP TO DATE."; break;
    case UPDATE_AVAILABLE: status = "A NEW BUILD IS READY."; break;
    case UPDATE_DOWNLOADING:
        SDL_snprintf(line, sizeof line, "DOWNLOADING... %d%%", get_int("progress"));
        status = line;
        break;
#ifdef SDL_PLATFORM_ANDROID
    case UPDATE_CONFIRM: status = "CONFIRM ON ANDROID'S INSTALL SCREEN."; break;
#else
    case UPDATE_CONFIRM: status = "DOWNLOADED. CHOOSE RESTART TO FINISH."; break;
#endif
    case UPDATE_NEEDS_PERMISSION: status = "ALLOW \"INSTALL UNKNOWN APPS\", COME BACK, PRESS A AGAIN."; break;
    case UPDATE_NEWER_HERE: status = test ? "THIS BUILD IS NEWER THAN THE TEST BUILD." : "THIS BUILD IS NEWER THAN THE STABLE BUILD."; break;
    case UPDATE_FAILED: status = ""; break;
    default: break;
    }
    const int bad = state == UPDATE_FAILED;
    if (status[0]) acr_hud_text(lx + 16, 98, status, HILITE);
    if (state == UPDATE_DOWNLOADING) {
        const int p = SDL_clamp(get_int("progress"), 0, 100);
        acr_hud_rect(lx + 16, 114, 300, 8, 50, 60, 70, 255, 1);
        acr_hud_rect(lx + 16, 114, 3.0f * p, 8, 0xd8, 0x32, 0x2a, 255, 1);
    }
    if (msg[0]) {
        /* long messages over two lines */
        const size_t cut = 54;
        char a[64], b[110];
        SDL_strlcpy(a, msg, SDL_min(cut + 1, sizeof a));
        SDL_strlcpy(b, SDL_strlen(msg) > cut ? msg + cut : "", sizeof b);
        if (bad) { acr_hud_text(lx + 16, 98, a, WARN); if (b[0]) acr_hud_text(lx + 16, 112, b, WARN); }
        else acr_hud_text(lx + 16, 130, a, DIM);
    }

    const int installable = can_install(state);
    for (int r = 0; r < R_COUNT; ++r) {
        const float y = 158 + r * 22.0f;
        const int sel = r == ui->cur;
        if (sel) ui_select(lx + 8, y - 4, w - 16, 16);
        const char *label = r == R_CHECK ? "CHECK FOR UPDATES" : r == R_BACK ? "BACK"
                          : r == R_CHANNEL ? (test ? "UPDATE CHANNEL    TEST" : "UPDATE CHANNEL    STABLE") : line;
        if (r == R_INSTALL) {
            if (state == UPDATE_CONFIRM && !ANDROID_UI) SDL_strlcpy(line, "RESTART AND UPDATE", sizeof line);
            else if (remote > 0) SDL_snprintf(line, sizeof line, "DOWNLOAD AND INSTALL BUILD %d", remote);
            else SDL_strlcpy(line, "DOWNLOAD AND INSTALL", sizeof line);
        }
        const int dim = r == R_INSTALL && !installable;
        if (dim) acr_hud_text(lx + 16, y, label, DIM);
        else acr_hud_text(lx + 16, y, label, sel ? 0xff : 0xe4, sel ? 0xec : 0xe0, sel ? 0xc8 : 0xd4);
    }
    if (ui->cur == R_CHANNEL) {   /* what the two channels are, while the row is chosen */
        const char *const st = "STABLE: BUILDS THAT WERE TESTED FIRST.", *const te = "TEST: THE NEWEST BUILD. IT MAY BREAK.";
        if (test) { acr_hud_text(lx + 16, 262, st, DIM); acr_hud_text(lx + 16, 278, te, HILITE); }
        else      { acr_hud_text(lx + 16, 262, st, HILITE); acr_hud_text(lx + 16, 278, te, DIM); }
    } else {
        acr_hud_text(lx + 16, 262, ANDROID_UI ? "ANDROID ASKS BEFORE INSTALLING." : "THE GAME RESTARTS TO UPDATE.", DIM);
        acr_hud_text(lx + 16, 278, "THE IMPORT AND YOUR SAVES ARE KEPT.", DIM);
    }
    ui_footer(hud_w, "UP/DOWN CHOOSE   A SELECT   B BACK", NULL);
}

/* This build's number (Android: the APK's; PC: the CI run), 0 if not known. */
int update_build_number(void) { return local_build(); }
