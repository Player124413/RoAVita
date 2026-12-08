/* Puente JNI del port de Android: lo que llama la app (Java_com_roa_android_NativeBridge_*) y el arranque
   del juego traducido.
   Hilos: la app tiene un hilo de UI (la Activity), uno de entrada (la vista de controles tactiles escribe
   en input.c sin bloquear) y UN hilo de juego que ademas dibuja. El contexto EGL se crea en el hilo de
   juego y es suyo; la superficie del SurfaceView se le pasa con ANativeWindow_fromSurface. Mientras el hilo
   de juego corre, la UI solo lee estado (telemetria) y escribe configuracion (ar_config) que se aplica en
   caliente.
   Arranque (mismo diseno que tools/vita_run/main.c, probado en la Vita):
     1. arena de 32 bits (4 GiB) y configuracion del Launcher;
     2. carga la imagen de RivalsofAether.exe con imgload (sin .text: su hueco es heap del juego);
     3. imp_init() llena la IAT con direcciones ficticias (dispatch.c);
     4. pila emulada de 8 MiB y salto al punto de entrada traducido (la CRT de MSVC). */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE  /* glibc: pthread_setname_np (en Bionic siempre esta) */
#endif
/* la capa del port usa solo g_esp/g_delta y la pila x87; el resto del estado de la CPU (g_r, g_xmm,
   g_x86_lock, g_dispatch_miss) lo define dispatch.c, como en la Vita */
#define X86_TLS
#include <jni.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <time.h>
#include <android/native_window.h>
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include "ar.h"
#include "ar_internal.h"
#include "imgload.h"

/* el estado de la CPU emulada lo define el arranque, como en tools/vita_run/main.c: el juego traducido lo
   declara extern y aqui es donde nace (un hilo de logica) */
uint32_t g_esp, g_fs[16], g_fs_addr, g_fpucw = 0x27F, g_ftop, g_fsw;
double g_fpr[8];
extern X86_TLS uint32_t g_dispatch_miss;
void imp_init(void);
const char *imp_name(uint32_t a);
void rt_text_init(void);
extern double g_fpr[8];

static JavaVM *g_vm;
static jobject g_activity;
static ANativeWindow *g_window;
static pthread_t game_thread;
static sem_t game_done;   /* lo postea el hilo de juego al terminar (stopNative espera con tope) */
static volatile int game_started, game_ended, exit_req, surface_ver;
static int win_w = 960, win_h = 540;

/* estado que la app consulta para el HUD y el Launcher */
static volatile int frame_ms_avg;

static EGLDisplay edpy; static EGLSurface esurf; static EGLContext ectx; static EGLConfig ecfg;

static int egl_start(void) {
    if (!g_window) return 0;
    edpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (edpy == EGL_NO_DISPLAY || !eglInitialize(edpy, NULL, NULL)) { ar_log("EGL: sin pantalla\n"); return 0; }
    const EGLint attribs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(edpy, attribs, &ecfg, 1, &n) || n < 1) { ar_log("EGL: sin config\n"); return 0; }
    esurf = eglCreateWindowSurface(edpy, ecfg, g_window, NULL);
    if (esurf == EGL_NO_SURFACE) { ar_log("EGL: sin superficie\n"); return 0; }
    const EGLint ctx_attribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    ectx = eglCreateContext(edpy, ecfg, EGL_NO_CONTEXT, ctx_attribs);
    if (ectx == EGL_NO_CONTEXT) { ar_log("EGL: sin contexto GLES3\n"); return 0; }
    if (!eglMakeCurrent(edpy, esurf, esurf, ectx)) { ar_log("EGL: makeCurrent fallo\n"); return 0; }
    eglQuerySurface(edpy, esurf, EGL_WIDTH, &win_w); eglQuerySurface(edpy, esurf, EGL_HEIGHT, &win_h);
    ar_gfx_set_surface(win_w, win_h);
    eglSwapInterval(edpy, 1);
    ar_log("EGL listo: %dx%d\n", win_w, win_h);
    return 1;
}
static void egl_stop(void) {
    if (edpy == EGL_NO_DISPLAY) return;
    eglMakeCurrent(edpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    if (ectx != EGL_NO_CONTEXT) eglDestroyContext(edpy, ectx);
    if (esurf != EGL_NO_SURFACE) eglDestroySurface(edpy, esurf);
    if (edpy != EGL_NO_DISPLAY) eglTerminate(edpy);
    edpy = EGL_NO_DISPLAY; esurf = EGL_NO_SURFACE; ectx = EGL_NO_CONTEXT;
}

/* --- carpetas: la del juego puede venir de SAF (content://) y se copio a files/game --- */
static int path_exists(const char *p) { struct stat st; return p && p[0] && stat(p, &st) == 0; }
static int path_exists_join(const char *dir, const char *name) {
    char p[1400]; snprintf(p, sizeof p, "%s/%s", dir, name); return path_exists(p);
}
static void copy_file(const char *from, const char *to) {
    FILE *a = fopen(from, "rb");
    if (!a) return;
    FILE *b = fopen(to, "wb");
    if (!b) { fclose(a); return; }
    char buf[1 << 16]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, a)) > 0) fwrite(buf, 1, n, b);
    fclose(a); fclose(b);
}
static int copy_tree(const char *from, const char *to) {
    DIR *d = opendir(from);
    if (!d) return 0;
    mkdir(to, 0777);
    struct dirent *e; int n = 0;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        char a[1400], b[1400];
        snprintf(a, sizeof a, "%s/%s", from, e->d_name);
        snprintf(b, sizeof b, "%s/%s", to, e->d_name);
        struct stat st;
        if (stat(a, &st)) continue;
        if (S_ISDIR(st.st_mode)) n += copy_tree(a, b);
        else if (!path_exists(b) || stat(b, &st) != 0) { copy_file(a, b); n++; }
    }
    closedir(d);
    return n;
}

/* Lo que el Launcher importa desde una ruta de almacenamiento publico (que la app si puede leer): el exe,
   data.win, los audiogroups, las DLL de OpenAL, tex/ y shdr/. Las canciones (.ogg) se dejan: pesan gigas y
   el motor aun no las reproduce desde archivo. update=1 solo copia lo que falta (reanuda). */
static int import_one(const char *src, const char *name, int update) {
    char a[1400], b[1400];
    snprintf(a, sizeof a, "%s/%s", src, name);
    snprintf(b, sizeof b, "%s/%s", g_cfg.game_dir, name);
    struct stat st;
    if (!path_exists(a) || stat(a, &st) || !S_ISREG(st.st_mode)) return 0;
    if (!update && path_exists(b)) return 0;
    if (update && path_exists(b)) {
        struct stat sb;
        if (!stat(b, &sb) && sb.st_size == st.st_size) return 0;  /* ya esta entero */
    }
    copy_file(a, b);
    return 1;
}
JNIEXPORT jstring JNICALL Java_com_roa_android_NativeBridge_importFromStorageNative(JNIEnv *env, jclass c, jstring src, jint update) {
    (void)c;
    const char *s = src ? (*env)->GetStringUTFChars(env, src, NULL) : NULL;
    char rep[700];
    if (!s) snprintf(rep, sizeof rep, "sin ruta");
    else if (!path_exists(s)) snprintf(rep, sizeof rep, "no existe: %.400s", s);
    else {
        mkdir(g_cfg.game_dir, 0777);
        static const char *const MAND[] = {
            "RivalsofAether.exe", "data.win", "OpenAL32.dll", "wrap_oal.dll", "audiere.dll",
            "audiogroup1.dat", "audiogroup2.dat", "audiogroup3.dat", "audiogroup4.dat", "audiogroup5.dat",
            "audiogroup6.dat", "audiogroup7.dat", "audiogroup8.dat", "audiogroup9.dat", "audiogroup_default.dat"};
        int n = 0, faltan = 0;
        for (unsigned i = 0; i < sizeof MAND / sizeof MAND[0]; i++) {
            n += import_one(s, MAND[i], update);
            if (!path_exists_join(s, MAND[i])) faltan++;
        }
        char a[1400], b[1400];
        snprintf(a, sizeof a, "%s/tex", s);
        snprintf(b, sizeof b, "%s/tex", g_cfg.game_dir);
        n += copy_tree(a, b);
        snprintf(a, sizeof a, "%s/shdr", s);
        snprintf(b, sizeof b, "%s/shdr", g_cfg.game_dir);
        n += copy_tree(a, b);
        snprintf(rep, sizeof rep, "%d archivos copiados a %s (%d obligatorios no estaban en el origen)",
                 n, g_cfg.game_dir, faltan);
    }
    if (s) (*env)->ReleaseStringUTFChars(env, src, s);
    ar_log("importar: %s\n", rep);
    return (*env)->NewStringUTF(env, rep);
}

/* --- la imagen y el arranque --- */
/* la imagen y la pila emulada viven en la arena (direcciones invitadas de 32 bits) */
static uint8_t *img_mem;

/* lo que el juego no puede seguir: se registra el detalle y se sale; la app lo lee con lastErrorNative */
void TRAP(uint32_t a) {
    const char *n = imp_name(a);
    if (n) ar_log("TRAP: falta la importacion %s (%08x)\n", n, (unsigned)a);
    else ar_log("TRAP en %08x (reubicada; sin reubicar %08x; dispatch_miss %08x)\n", (unsigned)a,
                (unsigned)(a - g_delta), (unsigned)g_dispatch_miss);
    ar_log("  pila=%08x fs=%08x\n", (unsigned)g_esp, (unsigned)g_fs_addr);
    ar_last_error = 1;
    ar_running = 0;
    game_ended = 1;
    if (ar_gfx_tid == pthread_self()) { ar_audio_shutdown(); }
    pthread_exit(NULL);
}
void UNIMPL(uint32_t a) {
    ar_log("UNIMPL en %08x: instruccion x86 sin traducir\n", (unsigned)a);
    ar_last_error = 1;
    ar_running = 0;
    game_ended = 1;
    pthread_exit(NULL);
}

static int file_rd(void *ctx, uint32_t off, void *dst, uint32_t n) {
    FILE *f = ctx;
    if (fseek(f, (long)off, SEEK_SET)) return -1;
    return fread(dst, 1, n, f) == n ? 0 : -1;
}
static uint8_t *alloc_img(uint32_t n) {  /* la imagen del exe tambien en la arena: sus punteros son de 32 bits */
    img_mem = ar_arena_mmap(n);
    if (!img_mem) img_mem = NULL;
    return img_mem;
}


/* Envoltorio: avisa por semaforo al salir, por donde salga (game_main_body tiene varios "return NULL"
   en los caminos de error: pantalla, imagen, memoria). */
static void *game_main_body(void *arg);
static void *game_main(void *arg) {
    void *r = game_main_body(arg);
    sem_post(&game_done);
    return r;
}

static void *game_main_body(void *arg) {
    (void)arg;
    ar_where = 0;
    /* el registro en fichero desde el PRIMER mensaje: si se cae antes de configurar, run.txt ya tiene
       la pista (antes ar_log_set_files iba despues del primer log y ese mensaje se perdia) */
    ar_log_set_files(1, 1);
    ar_log("port de Android: arrancando\n");
    ar_arena_init();
    ar_mods_init();
    ar_audio_init();
    if (!egl_start()) { ar_log("sin pantalla: se sale\n"); game_ended = 1; ar_running = 0; return NULL; }
    ar_gfx_init();

    char exe[1200];
    snprintf(exe, sizeof exe, "%s/RivalsofAether.exe", g_cfg.game_dir);
    FILE *f = fopen(exe, "rb");
    if (!f) { ar_log("no esta %s\n", exe); ar_last_error = 2; game_ended = 1; ar_running = 0; return NULL; }
    fseek(f, 0, SEEK_END); long sz = ftell(f);
    static img_info img;
    img.skip_text = 1;  /* 84 MiB de codigo x86 que nadie lee: su hueco sera heap del juego */
    int e = img_load_rd(file_rd, f, (uint32_t)sz, alloc_img, &img);
    fclose(f);
    if (e) { ar_log("img_load: error %d\n", e); game_ended = 1; ar_running = 0; return NULL; }
    ar_log("imagen en %p (g_delta %08x), %u reubicaciones, .text %08x-%08x\n", (void *)img.base,
           (unsigned)g_delta, (unsigned)img.nrelocs, (unsigned)img.text_lo, (unsigned)img.text_hi);
    ar_img_base = W32(img.base);
    ar_heap_add_region(img.base + (img.text_lo - img.base0), img.base + (img.text_hi - img.base0));
    ar_log("hueco de .text para el heap del juego: %u KiB\n", (unsigned)((img.text_hi - img.text_lo) >> 10));
    imp_init();
    ar_opt_init();
    rt_text_init();
    ar_gfx_tid = pthread_self();
    ar_has_gfx_tid = 1;
    /* pila emulada: la CRT la usa como la pila de un hilo de Windows; fs:[4]/[8] = sus limites.
       En 64 bits el bloque fs y la pila tienen que estar en la arena (direcciones de 32 bits). */
    static const uint32_t EMU_STACK = 8u << 20;
    uint8_t *stk;
#if defined(__LP64__) || defined(_LP64)
    stk = ar_arena_mmap(EMU_STACK + 0x10000u);
#else
    stk = malloc(EMU_STACK);
#endif
    if (!stk) { ar_log("sin memoria para la pila emulada\n"); game_ended = 1; return NULL; }
    uint32_t top = (uint32_t)(uintptr_t)(stk + EMU_STACK) - 64;
    uint32_t fs = (uint32_t)(uintptr_t)stk + EMU_STACK;  /* bloque fs al final de la pila emulada */
    g_fs_addr = fs;
    memset(P(fs), 0, 64);
    ST32(fs + 0, 0xFFFFFFFFu);              /* fin de la cadena SEH */
    ST32(fs + 4, (uint32_t)(uintptr_t)(stk + EMU_STACK));
    ST32(fs + 8, (uint32_t)(uintptr_t)stk);
    ST32(fs + 24, fs);                       /* fs:[0x18]: el propio bloque */
    ST32(fs + 36, 1);                        /* fs:[0x24]: id de hilo */
    ST32(top, 0xFFFFFFF0u);                  /* direccion de vuelta del punto de entrada */
    /* img.base ya es una direccion del host donde toca; el traductor busca por direccion reubicada */
    xfn entry = dispatch(W32(img.base + (img.entry - img.base0)));
    game_started = 1;
    entry(top, 0, 0);  /* el punto de entrada no vuelve hasta salir */
    ar_log("el bucle del juego ha terminado\n");
    game_ended = 1;
    ar_running = 0;
    return NULL;
}

/* --- API JNI --- */
#define FJNI(ret, name) JNIEXPORT ret JNICALL Java_com_roa_android_NativeBridge_##name

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) { (void)reserved; g_vm = vm; return JNI_VERSION_1_6; }


FJNI(void, setActivityNative)(JNIEnv *env, jclass c, jobject activity) {
    (void)c; (void)env;
    g_activity = activity;
}
/* Carpetas del juego sin tocar los ajustes: el Launcher las necesita ANTES de arrancar el motor
   (importar copia a game_dir; si no esta fijada, el destino seria "/" y la copia no se hacia). */
FJNI(void, setDirsNative)(JNIEnv *env, jclass c, jstring game_dir, jstring save_dir, jstring mods_dir) {
    (void)c;
    const char *s;
    if (game_dir && (s = (*env)->GetStringUTFChars(env, game_dir, NULL))) { snprintf(g_cfg.game_dir, sizeof g_cfg.game_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, game_dir, s); }
    if (save_dir && (s = (*env)->GetStringUTFChars(env, save_dir, NULL))) { snprintf(g_cfg.save_dir, sizeof g_cfg.save_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, save_dir, s); }
    if (mods_dir && (s = (*env)->GetStringUTFChars(env, mods_dir, NULL))) { snprintf(g_cfg.mods_dir, sizeof g_cfg.mods_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, mods_dir, s); }
}

FJNI(void, configureNative)(JNIEnv *env, jclass c, jstring game_dir, jstring save_dir, jstring mods_dir,
                     jint frame_skip, jboolean reduced_fx, jboolean show_fps, jboolean tex_mode,
                     jboolean audio, jboolean keep_aspect, jboolean pixel_filter,
                     jboolean touch, jboolean auto_hide, jstring enabled_mods) {
    (void)c; (void)env;
    const char *s;
    if (game_dir && (s = (*env)->GetStringUTFChars(env, game_dir, NULL))) { snprintf(g_cfg.game_dir, sizeof g_cfg.game_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, game_dir, s); }
    if (save_dir && (s = (*env)->GetStringUTFChars(env, save_dir, NULL))) { snprintf(g_cfg.save_dir, sizeof g_cfg.save_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, save_dir, s); }
    if (mods_dir && (s = (*env)->GetStringUTFChars(env, mods_dir, NULL))) { snprintf(g_cfg.mods_dir, sizeof g_cfg.mods_dir, "%s", s); (*env)->ReleaseStringUTFChars(env, mods_dir, s); }
    if (enabled_mods && (s = (*env)->GetStringUTFChars(env, enabled_mods, NULL))) { snprintf(g_cfg.enabled_mods, sizeof g_cfg.enabled_mods, "%s", s); (*env)->ReleaseStringUTFChars(env, enabled_mods, s); }
    g_cfg.frame_skip = frame_skip; g_cfg.reduced_fx = reduced_fx; g_cfg.show_fps = show_fps;
    g_cfg.tex_mode = tex_mode; g_cfg.audio_enabled = audio; g_cfg.keep_aspect = keep_aspect;
    g_cfg.pixel_filter = pixel_filter; g_cfg.touch_enabled = touch; g_cfg.auto_hide_pad = auto_hide;
    ar_opt_set(frame_skip, reduced_fx, show_fps);
    ar_log("configurado: juego=%s guardado=%s mods=%s\n", g_cfg.game_dir, g_cfg.save_dir, g_cfg.mods_dir);
    ar_log("  dibujo=%d efectos=%d contador=%d texturas=%d audio=%d aspecto=%d filtro=%d\n",
           frame_skip, reduced_fx, show_fps, tex_mode, audio, keep_aspect, pixel_filter);
}

FJNI(void, setSurfaceNative)(JNIEnv *env, jclass c, jobject surface, jint w, jint h) {
    (void)c; (void)env;
    if (g_window) { ANativeWindow_release(g_window); g_window = NULL; }
    if (surface) {
        g_window = ANativeWindow_fromSurface(env, surface);
        ar_gfx_set_surface(w, h);
        win_w = w; win_h = h; surface_ver++;
        ar_log("superficie %dx%d\n", w, h);
        if (edpy != EGL_NO_DISPLAY) {  /* recrear la superficie EGL con la nueva ventana */
            eglMakeCurrent(edpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (esurf != EGL_NO_SURFACE) eglDestroySurface(edpy, esurf);
            esurf = eglCreateWindowSurface(edpy, ecfg, g_window, NULL);
            eglMakeCurrent(edpy, esurf, esurf, ectx);
            eglSwapInterval(edpy, 1);
        }
    } else {
        ar_gfx_set_surface(0, 0);
    }
}
FJNI(void, startNative)(JNIEnv *env, jclass c) {
    (void)env; (void)c;
    if (game_thread) return;
    exit_req = 0; game_ended = 0;
    sem_init(&game_done, 0, 0);
    pthread_create(&game_thread, NULL, game_main, NULL);
    pthread_setname_np(game_thread, "rivals-game");  /* nombre en /proc para el perfilador */
}
/* Present() del juego termina en ar_gfx_present(): aqui es donde se ensena el fotograma */
void ar_gfx_swap(void) {
    if (edpy != EGL_NO_DISPLAY && esurf != EGL_NO_SURFACE) eglSwapBuffers(edpy, esurf);
    /* segundo plano: el hilo de juego duerme aqui, con el contexto ya presentado */
    while (ar_paused && ar_running && !exit_req) ar_sleep_us(10000);
}
FJNI(void, pauseNative)(JNIEnv *env, jclass c) { (void)env; (void)c; ar_paused = 1; ar_audio_pause(1); }
FJNI(void, resumeNative)(JNIEnv *env, jclass c) { (void)env; (void)c; ar_paused = 0; ar_audio_pause(0); }
FJNI(void, stopNative)(JNIEnv *env, jclass c) {
    (void)env; (void)c;
    exit_req = 1;
    ar_running = 0;  /* los bucles del port (shell_run) terminan antes de unir el hilo */
    if (game_thread) {
        /* pthread_timedjoin_np es una extension GNU: bionic (Android) NO la tiene. Se espera con un
           semaforo que el hilo de juego postea al salir, con tope de 4 s. */
        struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 4;
        if (sem_timedwait(&game_done, &ts) != 0) {
            ar_log("el hilo de juego no termina: se sigue (el proceso muere con la Activity)\n");
        } else game_thread = 0;
    }
    ar_audio_shutdown();
    egl_stop();
    ar_log("parado\n");
}
FJNI(jboolean, availableNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return 1; }  /* el .so solo se publica con el juego dentro */
FJNI(jboolean, runningNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return game_started && !game_ended; }
FJNI(jboolean, endedNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return game_ended; }

FJNI(void, setTouchNative)(JNIEnv *env, jclass c, jint buttons, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat lt, jfloat rt) {
    (void)env; (void)c;
    ar_input_set_touch((uint32_t)buttons, lx, ly, rx, ry, lt, rt);
}
FJNI(void, setPadNative)(JNIEnv *env, jclass c, jint idx, jboolean connected, jint buttons, jfloat lx, jfloat ly,
                   jfloat rx, jfloat ry, jfloat lt, jfloat rt) {
    (void)env; (void)c;
    ar_input_set_pad(idx, connected, (uint32_t)buttons, lx, ly, rx, ry, lt, rt);
}
FJNI(jboolean, hasPadNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return ar_input_has_physical_pad(); }
FJNI(void, setTouchEnabledNative)(JNIEnv *env, jclass c, jboolean on) { (void)env; (void)c; ar_input_set_enabled(on); ar_touch_visible = on; }
FJNI(void, setVolumeNative)(JNIEnv *env, jclass c, jfloat v) { (void)env; (void)c; ar_audio_master((float)v); }
FJNI(void, refreshModsNative)(JNIEnv *env, jclass c) { (void)env; (void)c; ar_mods_scan(); }
FJNI(void, mountWorkshopNative)(JNIEnv *env, jclass c, jstring dir) {
    (void)c;
    const char *s = dir ? (*env)->GetStringUTFChars(env, dir, NULL) : NULL;
    if (s) { ar_mods_mount_workshop(s); (*env)->ReleaseStringUTFChars(env, dir, s); }
}
FJNI(jint, stepCountNative)(JNIEnv *env, jclass c) { (void)env; (void)c; unsigned s, d; ar_opt_rates(&s, &d); return (jint)s; }
FJNI(jint, drawCountNative)(JNIEnv *env, jclass c) { (void)env; (void)c; unsigned s, d; ar_opt_rates(&s, &d); return (jint)d; }
FJNI(jint, frameTimeMsNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return frame_ms_avg; }
FJNI(jint, memUsedMbNative)(JNIEnv *env, jclass c) { (void)env; (void)c; return (jint)(ar_heap_live_bytes() >> 20); }
FJNI(jstring, modsSummaryNative)(JNIEnv *env, jclass c) { (void)c; return (*env)->NewStringUTF(env, ar_mods_summary()); }
FJNI(jstring, lastErrorNative)(JNIEnv *env, jclass c) {
    (void)c;
    static const char *const E[] = {"", "el juego no ha arrancado", "no esta RivalsofAether.exe en la carpeta del juego",
        "sin memoria para la imagen", "la imagen del exe no es valida", "la imagen usa reubicaciones no soportadas",
        "no se pudo crear el contexto OpenGL ES 3", "la superficie es de 0 pixeles"};
    unsigned e = ar_last_error;
    return (*env)->NewStringUTF(env, e < sizeof E / sizeof E[0] ? E[e] : "error del port");
}
FJNI(void, reloadNative)(JNIEnv *env, jclass c) {
    (void)env; (void)c;
    /* el Launcher cambio mods u opciones y pide volver a montar el VFS sin reiniciar el proceso */
    ar_mods_scan();
}
