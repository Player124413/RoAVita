/* Interfaces internas entre los modulos del port de Android (no las usa la capa nativa). */
#pragma once
#include "ar.h"

/* Arena y heap (arena.c) */
int ar_heap_add_region(void *lo, void *hi);
void ar_log_quiet(int q);
void ar_tls_init(void);

/* Mods (mods.c) */
int ar_fs_stat_file(const char *p);
int ar_fs_stat_dir(const char *p);
void ar_fs_mkdirs(const char *p);

/* Dibujo (gfx_gles.c) */
int ar_gfx_ready(void);
void ar_gfx_frame_begin(void);
extern int ar_gfx_hud_changed;

/* Opciones del port: la parte independiente (port_opts.c) y la que sustituye funciones del juego
   (port_opts_engine.c, solo con work/). Estado compartido aqui. */
void ar_opt_frame(uint32_t esp);  /* antes de la logica de cada paso */
typedef struct { int skip, fx, fps; } ar_opts_t;
extern ar_opts_t ar_opt;                 /* ajustes elegidos en el Launcher */
extern unsigned ar_opt_steps, ar_opt_draws, ar_opt_f_steps, ar_opt_f_draws;
void ar_opt_text_refresh(void);          /* recalcula el texto del HUD */

/* Pila temporal del host para reenviar llamadas entre importaciones (esp real del hilo) */
uint32_t ar_push_args(uint32_t esp_orig, const uint32_t *args, int n);  /* devuelve un esp host con hueco de vuelta */
uint32_t ar_stack_wstring(uint32_t sp, const uint16_t *w);
