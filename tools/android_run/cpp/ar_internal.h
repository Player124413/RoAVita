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

/* Opciones del port (port_opts.c) */
void ar_opt_frame(uint32_t esp);  /* antes de la logica de cada paso */

/* Pila temporal del host para reenviar llamadas entre importaciones (esp real del hilo) */
uint32_t ar_push_args(uint32_t esp_orig, const uint32_t *args, int n);  /* devuelve un esp host con hueco de vuelta */
uint32_t ar_stack_wstring(uint32_t sp, const uint16_t *w);
