/* Registro del port, tiempos y utilidades que comparten todos los modulos (ar.h).
   En Android ar_log escribe en logcat (tag RivalsAndroid) y, si el Launcher lo pide, en save_dir/run.txt.
   Meseta de mmap para las librerias: un solo lock y stdio sin buffer (los mensajes salen en orden). */
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <unistd.h>
#include <sched.h>
#include <sys/mman.h>
#include <android/log.h>
#include "ar.h"

#define TAG "RivalsAndroid"

ar_config g_cfg;
volatile int ar_where, ar_running = 1, ar_paused;
volatile uint32_t ar_last_error;
uint32_t ar_img_base;
pthread_t ar_gfx_tid; int ar_has_gfx_tid;
volatile int ar_resize_w, ar_resize_h;
volatile int ar_touch_visible = 1;

#if defined(__LP64__) || defined(_LP64)
uintptr_t g_mem_base;
#endif

static int log_logcat = 1, log_file = 0, log_quiet;

void ar_log_set_files(int to_logcat, int to_file) { log_logcat = to_logcat; log_file = to_file; }
void ar_log_quiet(int q) { log_quiet = q; }

void ar_log(const char *fmt, ...) {
    char b[1024];
    if (log_quiet) return;
    va_list a; va_start(a, fmt);
    int n = vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    if (n < 0) return;
    if (log_logcat) __android_log_write(ANDROID_LOG_INFO, TAG, b);
    if (log_file) {  /* el Launcher deja un registro en la carpeta de guardado */
        static FILE *f; static int tries; static long written;
        if (!f && tries < 8) {      /* 8 intentos: si falla (sin permisos) no se reintenta en cada linea */
            tries++;
            char p[600];
            /* save_dir lo fija la app antes de arrancar; si aun no esta, al lado del juego */
            const char *dirs[2] = { g_cfg.save_dir, g_cfg.game_dir };
            for (int i = 0; i < 2 && !f; i++) {
                if (!dirs[i] || !dirs[i][0]) continue;
                snprintf(p, sizeof p, "%s/run.txt", dirs[i]);
                f = fopen(p, "a");
            }
        }
        if (f) {
            written += (long)strlen(b);
            fputs(b, f); fflush(f);
            /* un registro que crece sin parar se come el almacenamiento: 8 MiB y se reinicia */
            if (written > (8L << 20)) { fclose(f); f = NULL; written = 0; }
        }
    }
}
void ar_log_flush(void) {}

uint64_t ar_time_us(void) {
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}
void ar_sleep_us(uint64_t us) {
    if (!us) { sched_yield(); return; }
    struct timespec t = { (time_t)(us / 1000000u), (long)((us % 1000000u) * 1000u) };
    while (nanosleep(&t, &t) < 0 && errno == EINTR) {}
}

/* Reserva de memoria fuera de la arena para la capa nativa (estructuras del host) */
void *ar_host_alloc(size_t n, int zero) { return zero ? calloc(1, n ? n : 1) : malloc(n ? n : 1); }
void ar_host_free(void *p) { free(p); }

/* --- arena de 32 bits (ver arena.c: heap, handles, texto) --- */

/* --- pila auxiliar del host: para importaciones que reenvian a otras (CreateFileA -> CreateFileW) ---
   La pila emulada del juego no esta mapeada bajo nuestros pies (en 64 bits vive en la arena), asi que se
   usa un bloque propio por hilo: hay sitio de sobra para los argumentos y una cadena UTF-16. */
#include <pthread.h>
typedef struct { uint8_t *base; uint32_t sp; } ar_tmpstack;
static pthread_key_t tmpkey; static pthread_once_t tmponce = PTHREAD_ONCE_INIT;
static void tmp_free(void *p) { ar_tmpstack *t = p; if (t) { ar_host_free(t->base); ar_host_free(t); } }
static void tmp_make(void) { pthread_key_create(&tmpkey, tmp_free); }
uint32_t ar_push_args(uint32_t esp_orig, const uint32_t *args, int n) {
    pthread_once(&tmponce, tmp_make);
    ar_tmpstack *t = pthread_getspecific(tmpkey);
    if (!t) { t = ar_host_alloc(sizeof *t, 1); if (t) { t->base = ar_host_alloc(64 * 1024, 1); t->sp = 60 * 1024; pthread_setspecific(tmpkey, t); } }
    if (!t || !t->base) return esp_orig;
    uint32_t sp = (t->sp - 4u * (uint32_t)n) & ~15u;
    for (int i = 0; i < n; i++) memcpy(t->base + sp + 4 * (uint32_t)i, &args[i], 4);
    sp -= 16;  /* hueco de vuelta y margen */
    memcpy(t->base + sp, &sp, 4);
    t->sp = sp - 4096;
    if (t->sp < 4096) t->sp = 60 * 1024;
    return sp;
}
uint32_t ar_stack_wstring(uint32_t sp, const uint16_t *w) {
    pthread_once(&tmponce, tmp_make);
    ar_tmpstack *t = pthread_getspecific(tmpkey);
    if (!t || !t->base) return sp;
    uint32_t off = (t->sp - 4096) & ~15u;  /* zona alta del bloque, lejos de los argumentos */
    uint32_t n = 0;
    while (w[n] && n < 500) { uint16_t c = w[n]; memcpy(t->base + off + 2 * n, &c, 2); n++; }
    uint16_t z = 0; memcpy(t->base + off + 2 * n, &z, 2);
    return off;
}
