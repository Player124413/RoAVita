/* Opciones del port de Android. Igual que en la Vita (tools/vita_run/port_opts.c), pero los ajustes los
   edita el Launcher (JNI) y se aplican en caliente:
   - Dibujo: si el juego no llega a 60 pasos por segundo, saltarse el dibujo de 1 de cada 2 fotogramas o de
     2 de cada 3. La logica no cambia: usa la marca de draw_enable_drawevent de GameMaker (0x6066797).
   - Efectos: sin humo, polvo, nubes ni viento (no afectan a los golpes).
   - Contador: pasos de juego y dibujos por segundo en el HUD.
   Este fichero NO depende del juego (se compila siempre). La parte que sustituye funciones del juego
   (el paso principal y los eventos de dibujo de humo/polvo/nubes/viento) esta en port_opts_engine.c. */
#include <stdio.h>
#include <string.h>
#include "ar.h"
#include "ar_internal.h"

ar_opts_t ar_opt = {1, 0, 1};
static char text_buf[400];
volatile int ar_opt_ver;
unsigned ar_opt_steps, ar_opt_draws, ar_opt_f_steps, ar_opt_f_draws;

void ar_opt_text_refresh(void) {
    int n = 0;
    if (ar_opt.fps || g_cfg.show_fps) n += snprintf(text_buf + n, sizeof text_buf - (size_t)n, "JUEGO %u DIBUJO %u  %s\n", ar_opt_f_steps, ar_opt_f_draws,
                                                  ar_opt_f_steps < 55 ? "[CPU-bound]" : ar_opt_f_draws < 55 ? "[GPU-bound]" : "");
    ar_opt_ver++;
}
void ar_opt_text(char *out, int max) { snprintf(out, max, "%s", text_buf); }

void ar_opt_set(int frame_skip, int reduced_fx, int show_fps) {
    ar_opt.skip = frame_skip >= 0 && frame_skip < 3 ? frame_skip : 1;
    ar_opt.fx = reduced_fx != 0;
    ar_opt.fps = show_fps != 0;
    g_cfg.frame_skip = ar_opt.skip; g_cfg.reduced_fx = ar_opt.fx; g_cfg.show_fps = ar_opt.fps;
    ar_opt_text_refresh();
}
void ar_opt_drawn(void) { ar_opt_draws++; }
int ar_opt_fx(void) { return ar_opt.fx; }
void ar_opt_rates(unsigned *s, unsigned *d) { if (s) *s = ar_opt_f_steps; if (d) *d = ar_opt_f_draws; }
/* 1: el menu de opciones del port (pantalla del juego, START+SELECT) se queda los botones */
int ar_opt_pad_intercept(uint32_t b) { (void)b; return 0; }

#ifndef __ANDROID_ENGINE__
/* Sin motor no hay funciones del juego que sustituir: la version con enganches esta en port_opts_engine.c */
void ar_opt_init(void) { ar_opt_text_refresh(); }
#endif
