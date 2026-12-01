#include "net_relay.h"

#include <SDL3/SDL.h>

#include <string.h>

#ifndef ACR_RELAY_URL
#define ACR_RELAY_URL ""
#endif

#define RELAY_BODY 8192          /* the longest answer kept (the lobby list is ~5 KB at most) */

struct relay_req {
    char method[8];
    char url[512];
    char key[64];
    char *send;                  /* request body (NULL: none) */
    char *answer;                /* answer body */
    int status;
    SDL_AtomicInt state;         /* 0 running, 1 finished, 2 the owner let go while it ran (the thread frees it) */
};

const char *relay_url(void) {
    static char url[256];
    static int got;
    if (!got) {
        const char *e = SDL_getenv("ACR_RELAY");
        SDL_strlcpy(url, e ? e : ACR_RELAY_URL, sizeof url);
        size_t n = SDL_strlen(url);
        while (n && (url[n - 1] == '/' || url[n - 1] == ' ' || url[n - 1] == '\n' || url[n - 1] == '\r')) url[--n] = 0;
        got = 1;
    }
    return url;
}

static void free_req(relay_req *r) {
    SDL_free(r->send);
    SDL_free(r->answer);
    SDL_free(r);
}

#ifdef SDL_PLATFORM_ANDROID
#include <jni.h>

/* io.github.hatdagger.armoredcorer.Relay, looked up on the main thread
 * (FindClass from one of our own threads can't see the app's classes). */
static jclass g_cls;
static jmethodID g_request;

static int java_ready(void) {
    if (g_cls) return 1;
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env) return 0;
    jclass c = (*env)->FindClass(env, "io/github/hatdagger/armoredcorer/Relay");
    if (!c) { (*env)->ExceptionClear(env); return 0; }
    g_request = (*env)->GetStaticMethodID(env, c, "request",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;");
    if (!g_request) { (*env)->ExceptionClear(env); (*env)->DeleteLocalRef(env, c); return 0; }
    g_cls = (jclass)(*env)->NewGlobalRef(env, c);
    (*env)->DeleteLocalRef(env, c);
    return 1;
}

/* Answer: "<status>\n<body>" (status 0: no answer). */
static void run(relay_req *r) {
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();     /* attaches this thread */
    if (!env || !g_cls) return;
    jstring m = (*env)->NewStringUTF(env, r->method);
    jstring u = (*env)->NewStringUTF(env, r->url);
    jstring k = (*env)->NewStringUTF(env, r->key);
    jstring b = (*env)->NewStringUTF(env, r->send ? r->send : "");
    jstring s = (jstring)(*env)->CallStaticObjectMethod(env, g_cls, g_request, m, u, k, b);
    if ((*env)->ExceptionCheck(env)) { (*env)->ExceptionClear(env); s = NULL; }
    if (s) {
        const char *c = (*env)->GetStringUTFChars(env, s, NULL);
        if (c) {
            r->status = SDL_atoi(c);
            const char *nl = SDL_strchr(c, '\n');
            SDL_strlcpy(r->answer, nl ? nl + 1 : "", RELAY_BODY);
            (*env)->ReleaseStringUTFChars(env, s, c);
        }
        (*env)->DeleteLocalRef(env, s);
    }
    (*env)->DeleteLocalRef(env, m);
    (*env)->DeleteLocalRef(env, u);
    (*env)->DeleteLocalRef(env, k);
    (*env)->DeleteLocalRef(env, b);
}

#else   /* Windows / Linux: the system's curl (Windows 10+ and every desktop Linux have it) */

static void run(relay_req *r) {
    char header[96];
    SDL_snprintf(header, sizeof header, "X-ACR-Key: %s", r->key);
    const char *args[24];
    int n = 0;
    args[n++] = "curl";
    args[n++] = "-sS";
    args[n++] = "--max-time"; args[n++] = "8";
    args[n++] = "-X"; args[n++] = r->method;
    args[n++] = "-H"; args[n++] = "Content-Type: text/plain";
    if (r->key[0]) { args[n++] = "-H"; args[n++] = header; }
    if (r->send) { args[n++] = "--data-binary"; args[n++] = "@-"; }   /* the body comes on stdin */
    args[n++] = "-w"; args[n++] = "\n%{http_code}";
    args[n++] = r->url;
    args[n] = NULL;

    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, r->send ? SDL_PROCESS_STDIO_APP : SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_Process *p = SDL_CreateProcessWithProperties(props);
    SDL_DestroyProperties(props);
    if (!p) return;
    if (r->send) {
        SDL_IOStream *in = SDL_GetProcessInput(p);
        if (in) {
            SDL_WriteIO(in, r->send, SDL_strlen(r->send));
            SDL_CloseIO(in);
        }
    }
    size_t size = 0;
    int code = -1;
    char *out = (char *)SDL_ReadProcess(p, &size, &code);
    SDL_DestroyProcess(p);
    if (!out) return;
    /* The last line is the HTTP status (-w); everything before it the body. */
    char *nl = SDL_strrchr(out, '\n');
    if (nl) {
        r->status = SDL_atoi(nl + 1);
        *nl = 0;
        SDL_strlcpy(r->answer, out, RELAY_BODY);
    }
    if (code != 0) r->status = 0;    /* curl couldn't reach it */
    SDL_free(out);
}
#endif

static int thread_main(void *u) {
    relay_req *r = (relay_req *)u;
    run(r);
    if (!SDL_CompareAndSwapAtomicInt(&r->state, 0, 1)) free_req(r);   /* nobody wants it any more */
    return 0;
}

relay_req *relay_start(const char *method, const char *path, const char *body, const char *key) {
    const char *base = relay_url();
    if (!base[0]) return NULL;
#ifdef SDL_PLATFORM_ANDROID
    if (!java_ready()) return NULL;
#endif
    relay_req *r = (relay_req *)SDL_calloc(1, sizeof *r);
    if (!r) return NULL;
    r->answer = (char *)SDL_calloc(1, RELAY_BODY);
    if (!r->answer) { SDL_free(r); return NULL; }
    SDL_strlcpy(r->method, method, sizeof r->method);
    SDL_snprintf(r->url, sizeof r->url, "%s%s", base, path);
    if (key) SDL_strlcpy(r->key, key, sizeof r->key);
    if (body) r->send = SDL_strdup(body);
    SDL_Thread *t = SDL_CreateThread(thread_main, "relay", r);
    if (!t) { free_req(r); return NULL; }
    SDL_DetachThread(t);
    return r;
}

int relay_done(relay_req *r, int *status, const char **body) {
    if (!r || SDL_GetAtomicInt(&r->state) != 1) return 0;
    if (status) *status = r->status;
    if (body) *body = r->answer;
    return 1;
}

void relay_free(relay_req *r) {
    if (!r) return;
    /* Still running: mark it, and the thread frees it when done. Else it
     * finished already: free it here. One swap decides, so only one side frees. */
    if (!SDL_CompareAndSwapAtomicInt(&r->state, 0, 2)) free_req(r);
}

void relay_value(const char *body, const char *key, char *out, int size) {
    out[0] = 0;
    const size_t kn = SDL_strlen(key);
    for (const char *p = body; p && *p;) {
        if (!SDL_strncmp(p, key, kn) && p[kn] == '=') {
            const char *v = p + kn + 1;
            int n = 0;
            while (v[n] && v[n] != '\n' && v[n] != '\r' && n < size - 1) ++n;
            SDL_memcpy(out, v, (size_t)n);
            out[n] = 0;
            return;
        }
        p = SDL_strchr(p, '\n');
        if (p) ++p;
    }
}
