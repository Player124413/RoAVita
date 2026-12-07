/* Cabecera del port de Android (tools/android_run/cpp): lo comun a arena.c, mods.c, com.c, gfx_gles.c,
   audio_sles.c, input.c y la capa de importaciones de Windows (imports_*.c).
   Soporta armeabi-v7a (punteros invitados de 32 bits directos) y arm64-v8a (arena virtual de 4 GiB en
   g_mem_base: cada direccion invitada de 32 bits se traduce con P(a) = g_mem_base + a, una sola
   instruccion en AArch64).
   Convenio de cada imp_<DLL>_<funcion>(esp, ecx, edx): stdcall, los argumentos estan en la pila emulada a
   partir de esp + 4; la funcion deja g_esp = esp + 4 + 4 * nargs y devuelve eax (edx en los 32 bits altos). */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <pthread.h>
#include "x86rt.h"

void ar_log(const char *fmt, ...);
void ar_log_flush(void);
void ar_log_set_files(int to_logcat, int to_file);

extern volatile int ar_where;      /* capa activa para el medidor: 0 juego, 1 dibujo, 2 pantalla, 3 log, 4 D3D */
extern volatile int ar_running;    /* 1 mientras el motor esta corriendo, 0 al pedir salida */
extern volatile int ar_paused;     /* 1 cuando la app pasa a segundo plano (onPause) */
extern uint32_t ar_img_base;       /* direccion invitada (32 bits) de RivalsofAether.exe */
extern volatile uint32_t ar_last_error;  /* GetLastError / SetLastError */
extern pthread_t ar_gfx_tid;       /* hilo de dibujo (nucleo separado) */
extern int ar_has_gfx_tid;
extern volatile int ar_resize_w, ar_resize_h;  /* cambio de superficie pedido desde el Launcher/Activity */
extern volatile int ar_touch_visible;          /* 0: el jugador ha ocultado los controles tactiles */

/* Configuracion enviada desde el Launcher de Android (NativeBridge.configure) */
typedef struct {
    char game_dir[512];            /* carpeta con RivalsofAether.exe, data.win, tex/, shdr/... */
    char save_dir[512];            /* carpeta de guardado (equivalente a AppData/Local/RivalsofAether) */
    char mods_dir[512];            /* carpeta raiz de mods (cada subcarpeta es un mod) */
    char enabled_mods[4096];       /* nombres de mods activos separados por ';' en orden de prioridad */
    int frame_skip;                /* 0 = siempre dibujar (60 fps), 1 = 1 de 2 si va lento, 2 = 1 de 3 */
    int reduced_fx;                /* 1 = quitar humo, polvo, nubes y viento */
    int show_fps;                  /* 1 = mostrar contador FPS / frametime / [CPU/GPU-bound] */
    int tex_mode;                  /* 0 = RGBA directo (mas RAM), 1 = RVT/RVZ 8 bits con paleta */
    int audio_enabled;             /* 1 = audio OpenSL ES de baja latencia */
    int screen_w, screen_h;        /* resolucion real del SurfaceView */
    int keep_aspect;               /* 1 = 16:9 centrado (960x540 escalado limpio), 0 = estirar */
    int pixel_filter;              /* 0 = Nearest (pixel art nitido), 1 = Linear */
    int touch_enabled;             /* 1 = controles tactiles activos */
    int auto_hide_pad;             /* 1 = ocultar los controles tactiles al conectar un mando */
} ar_config;

extern ar_config g_cfg;

#define ARG(i) LD32(esp + 4u + 4u * (i))
#define RET(n, v) do { g_esp = esp + 4u + 4u * (n); return (uint32_t)(v); } while (0)
#define FIRST(name) do { static int once_; if (!once_) { once_ = 1; ar_log("  importacion %s\n", name); } } while (0)
#define W32(p) W32_PTR(p)
#define IMP(dll, fn) uint64_t imp_##dll##_##fn(uint32_t esp, uint32_t ecx, uint32_t edx)
#define UNUSED_REGS (void)ecx; (void)edx

/* Tiempo monotonico en microsegundos y espera (Android: clock_gettime + nanosleep) */
uint64_t ar_time_us(void);
void ar_sleep_us(uint64_t us);

/* Identificadores (HANDLE) de Windows: 0x1000 + 4 * i */
enum { AH_FREE, AH_FILE, AH_FIND, AH_EVENT, AH_THREAD, AH_TIMER, AH_OTHER };
typedef struct {
    int type;
    int fd;
    void *p;
    uint32_t a, b;
} ar_handle;

uint32_t ar_handle_new(int type);
ar_handle *ar_handle_get(uint32_t h, int type);
void ar_handle_free(uint32_t h);

/* Arena de 32 bits y heap del juego (pool + bloques mmap dentro de los 4 GiB invitados) */
int ar_arena_init(void);
void *ar_arena_mmap(uint32_t size);            /* reserva un bloque nuevo en la arena de 32 bits */
size_t ar_arena_page(void);                    /* tamano de pagina del sistema (4 KiB, 16 KiB, 64 KiB) */
size_t ar_arena_align(size_t n, size_t a);    /* redondea n hacia arriba a un multiplo de a */
void ar_arena_munmap(void *p, uint32_t size);
uint32_t ar_heap_alloc(uint32_t n, int zero);  /* devuelve direccion invitada de 32 bits */
void ar_heap_free(uint32_t a);
uint32_t ar_heap_size(uint32_t a);
uint32_t ar_heap_live_bytes(void);
uint32_t ar_heap_peak_bytes(void);
/* memoria fuera de la arena (host puro), para las estructuras de la capa nativa */
void *ar_host_alloc(size_t n, int zero);
void ar_host_free(void *p);

/* Reservador de objetos pequenos dentro de la arena (COM, cadenas de extensiones, etc.) */
uint32_t ar_obj_alloc(uint32_t n);
void ar_obj_free(uint32_t a, uint32_t n);

/* Texto de Windows (UTF-16LE en memoria invitada <-> UTF-8 en host), con juego de caracteres 1252 */
void ar_w2u8(uint32_t w, char *out, int max);
void ar_u82w(const char *u8, uint32_t w, int max);

/* Rutas de Windows a rutas reales de Android, pasando por el sistema de Mods (VFS).
   for_write = 1: nunca devuelve una ruta de un mod (las escrituras van al guardado real). */
void ar_path(const char *win, char *out, int max, int for_write);

/* Sistema de Mods (mods.c) */
void ar_mods_init(void);
int ar_mods_resolve_read(const char *rel_path, char *out, int max);  /* 0 si ningun mod lo trae */
int ar_mods_count(void);
const char *ar_mods_summary(void);
int ar_mods_enabled(const char *name);
void ar_mods_set_enabled(const char *name, int on);
void ar_mods_move(const char *name, int dir);   /* sube (-1) o baja (+1) la prioridad */
void ar_mods_scan(void);                        /* vuelve a leer mods/ (el Launcher acaba de instalar uno) */
void ar_mods_mount_workshop(const char *dlc_dir);  /* carpeta de talleres suscritos de Steam */

/* Controles tactiles + mando fisico (JNI <-> XInput + teclado) */
/* Mascara de botones estilo XInput:
   0x0001 UP, 0x0002 DOWN, 0x0004 LEFT, 0x0008 RIGHT,
   0x0010 START, 0x0020 BACK/SELECT, 0x0040 L3, 0x0080 R3,
   0x0100 LB (Parry/Dodge), 0x0200 RB,
   0x1000 A (Attack), 0x2000 B (Special), 0x4000 X (Jump), 0x8000 Y (Strong)
   Extra bits altos (16..19): 0x10000 LT, 0x20000 RT, 0x40000 ShortHop macro, 0x80000 Menu Opciones */
#define AR_PAD_A 0x1000u
#define AR_PAD_B 0x2000u
#define AR_PAD_X 0x4000u
#define AR_PAD_Y 0x8000u
void ar_input_set_touch(uint32_t buttons, float lx, float ly, float rx, float ry, float lt, float rt);
void ar_input_set_pad(int pad_index, int connected, uint32_t buttons, float lx, float ly, float rx, float ry, float lt, float rt);
int ar_input_has_physical_pad(void);
void ar_input_read_xinput(int index, uint8_t out_gamepad[12], int *connected);
void ar_input_set_enabled(int enabled);
int ar_input_enabled(void);

/* Opciones en caliente y telemetria (port_opts.c) */
int ar_opt_pad_intercept(uint32_t buttons);   /* 1: el menu del port se queda los botones */
void ar_opt_drawn(void);
int ar_opt_fx(void);
void ar_opt_rates(unsigned *steps_out, unsigned *draws_out);
void ar_opt_set(int frame_skip, int reduced_fx, int show_fps);
void ar_opt_init(void);
void ar_opt_text(char *out, int max);          /* texto a pintar por el HUD (vacio: nada) */
extern volatile int ar_opt_ver;

/* Audio OpenSL ES de baja latencia / mezclador ligero (audio_sles.c) */
void ar_audio_init(void);
void ar_audio_shutdown(void);
void ar_audio_pause(int pause);
int ar_audio_ok(void);
/* voces de sonido: el runtime de GameMaker las llama desde la capa de audio */
int ar_audio_play(const int16_t *pcm, uint32_t frames, int channels, int rate, int loop, float gain);  /* devuelve voz o -1 */
void ar_audio_voice_stop(int voice);
void ar_audio_voice_gain(int voice, float gain);
void ar_audio_voice_pan(int voice, float pan);
int ar_audio_voice_playing(int voice);
void ar_audio_master(float gain);

/* Dibujo (gfx_gles.c): lo que le pasa la capa de Direct3D 11 (com.c). Igual que en la Vita. */
typedef struct {
    uint32_t w, h, fmt, bind;   /* D3D11_TEXTURE2D_DESC: formato DXGI y BindFlags */
    int backbuf;                /* es la pantalla */
    unsigned id, fbo;           /* textura y framebuffer de GL (0: aun no) */
    uint32_t page;              /* huella de la pagina convertida (texconv.py), o 0 */
    uint32_t used;              /* ultimo fotograma en que se uso */
    int linear, wrap;
    int slot;                   /* trozo de la zona de paginas */
    int known; float box[4];    /* superficie borrada a transparente: rectangulo donde se ha dibujado despues */
} gtex;

typedef struct {
    const uint8_t *verts; uint32_t stride, count;
    int o_pos, o_col, o_tex;    /* desplazamientos en el vertice (-1: no lo lleva) */
    const float *mvp, *wv;      /* mundo-vista-proyeccion y mundo-vista */
    int textured, fog, atest;
    float fog_start, fog_rcp, fog_col[3], aref;
    struct gshader *sh;         /* shader del juego (NULL: el basico) y sus constantes */
    const uint8_t *ucb; uint32_t ucb_size;
} gdraw;

void ar_gfx_init(void);        /* primer uso: crea los programas (necesita contexto EGL actual) */
void ar_gfx_shutdown(void);
gtex *ar_gfx_tex_new(uint32_t w, uint32_t h, uint32_t fmt, uint32_t bind, int backbuf);
void ar_gfx_tex_free(gtex *t);
void ar_gfx_tex_upload(gtex *t, uint32_t x, uint32_t y, uint32_t w, uint32_t h, const void *src, uint32_t pitch);
void ar_gfx_target(gtex *t);
void ar_gfx_texture(int unit, gtex *t);
struct gshader *ar_gfx_shader(const void *dxbc, uint32_t n);   /* por su huella (shdrconv.py); NULL si no es del juego */
void ar_gfx_viewport(const float *v);       /* D3D11_VIEWPORT */
void ar_gfx_scissor(const int32_t *r);      /* D3D11_RECT */
void ar_gfx_raster(const uint32_t *d);      /* D3D11_RASTERIZER_DESC */
void ar_gfx_blend(const uint32_t *d);       /* D3D11_BLEND_DESC */
void ar_gfx_sampler(const uint32_t *d);     /* D3D11_SAMPLER_DESC */
void ar_gfx_topology(uint32_t t);
void ar_gfx_clear(gtex *t, const float *rgba);
void ar_gfx_draw(const gdraw *d);
void ar_gfx_present(void);
void ar_gfx_swap(void);   /* Present() ya terminado: eglSwapBuffers y espera si la app esta en segundo plano
                             (lo implementa main_jni.c, que es quien tiene el EGL) */
void ar_gfx_set_surface(int w, int h);      /* onSurfaceChanged: nuevo tamano del SurfaceView */
void ar_gfx_ui_hud(const char *text, int version);  /* texto del HUD (FPS / opciones del port) */
extern volatile uint32_t ar_gfx_frame;

/* Capa de JNI: arranque del juego (main_jni.c) */
void ar_request_quit(void);
int ar_game_running(void);
