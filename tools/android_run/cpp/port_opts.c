/* Opciones del port de Android. Igual que en la Vita (tools/vita_run/port_opts.c), pero los ajustes los
   edita el Launcher (JNI) y se aplican en caliente:
   - Dibujo: si el juego no llega a 60 pasos por segundo, saltarse el dibujo de 1 de cada 2 fotogramas o de
     2 de cada 3. La logica no cambia: usa la marca de draw_enable_drawevent de GameMaker (0x6066797).
   - Efectos: sin humo, polvo, nubes ni viento (no afectan a los golpes).
   - Contador: pasos de juego y dibujos por segundo en el HUD.
   Los efectos se quitan sustituyendo los eventos de dibujo en dispatch (dispatch_override), antes de que el
   juego los use. */
#include <stdio.h>
#include <string.h>
#include "ar.h"
#include "ar_internal.h"

static struct { int skip, fx, fps; } opt = {1, 0, 1};
static char text_buf[400]; volatile int ar_opt_ver;
static unsigned steps, draws, f_steps, f_draws;

static void text(void) {
    int n = 0;
    if (opt.fps || g_cfg.show_fps) n += snprintf(text_buf + n, sizeof text_buf - (size_t)n, "JUEGO %u DIBUJO %u  %s\n", f_steps, f_draws,
                                                  f_steps < 55 ? "[CPU-bound]" : f_draws < 55 ? "[GPU-bound]" : "");
    ar_opt_ver++;
}
void ar_opt_text(char *out, int max) { snprintf(out, max, "%s", text_buf); }

void ar_opt_set(int frame_skip, int reduced_fx, int show_fps) {
    opt.skip = frame_skip >= 0 && frame_skip < 3 ? frame_skip : 1;
    opt.fx = reduced_fx != 0;
    opt.fps = show_fps != 0;
    g_cfg.frame_skip = opt.skip; g_cfg.reduced_fx = opt.fx; g_cfg.show_fps = opt.fps;
    text();
}
void ar_opt_drawn(void) { draws++; }
int ar_opt_fx(void) { return opt.fx; }
void ar_opt_rates(unsigned *s, unsigned *d) { if (s) *s = f_steps; if (d) *d = f_draws; }
/* 1: el menu de opciones del port (pantalla del juego, START+SELECT) se queda los botones */
int ar_opt_pad_intercept(uint32_t b) { (void)b; return 0; }

/* antes de la logica de cada paso (0x560d1f0 solo se llama desde el bucle principal). Sustituye a la del juego:
   CMake renombra la original a orig_560d1f0 (lo mismo que engine_over.sh en la Vita). */
extern uint64_t orig_560d1f0(uint32_t, uint32_t, uint32_t);
static uint64_t last, sec; static int debt, skipped;
uint64_t f_560d1f0(uint32_t esp, uint32_t ecx, uint32_t edx) {
    uint64_t t = ar_time_us(); int dt = last ? (int)(t - last) : 16667; last = t; steps++;
    if (t - sec >= 1000000u) { f_steps = steps; f_draws = draws; steps = draws = 0; sec = t; text(); }
    debt += dt - 16667; if (debt < 0) debt = 0; if (debt > 33000) debt = 33000;
    int skip = debt > 6000 && skipped < opt.skip && LD32(D(0x60667a8u)) > 300;  /* no durante la carga */
    if (skip) { if (!skipped && !LD8(D(0x6066797u))) skip = 0; else ST8(D(0x6066797u), 0); }
    else if (skipped) ST8(D(0x6066797u), 1);
    skipped = skip ? skipped + 1 : 0;
    /* GameMaker espera hasta 1/60 s desde 0x60719e8 (inicio del paso): se le resta el retraso para que lo recupere */
    if (debt) { uint64_t s = LD64(D(0x60719e8u)); if (s > (uint64_t)debt) ST64(D(0x60719e8u), s - (uint64_t)debt); }
    return orig_560d1f0(esp, ecx, edx);
}

/* efectos que se pueden quitar: evento de dibujo f(self, other) */
void dispatch_override(uint32_t a, xfn f);
#define FX(a) extern uint64_t f_##a(uint32_t, uint32_t, uint32_t); \
    static uint64_t fx_##a(uint32_t esp, uint32_t ecx, uint32_t edx) { if (opt.fx) { g_esp = esp + 4; return 0; } return f_##a(esp, ecx, edx); }
FX(46c8250)  /* smoke_bg_surface_Draw_0 */
FX(46d0780)  /* smoke_fg_surface_Draw_0 */
FX(46d81f0)  /* dust_bg_surface_Draw_0 */
FX(46d9ee0)  /* dust_fg_surface_Draw_0 */
FX(38a6f80)  /* smoke_obj_Draw_0 */
FX(3fec310)  /* dust_fx_obj_Draw_0 */
FX(3ffe270)  /* new_dust_fx_obj_Draw_0 */
FX(3d27d20)  /* draw_smoke_bgs_Draw_0 */
FX(3d323b0)  /* draw_smoke_fgs_Draw_0 */
FX(3cc65f0)  /* draw_clouds_fg_Draw_0 */
FX(3cc6ee0)  /* draw_clouds_fg2_Draw_0 */
FX(38aa1e0)  /* wind_obj_Draw_0 */
void ar_opt_init(void) {
    text();
    dispatch_override(0x46c8250u, fx_46c8250);
    dispatch_override(0x46d0780u, fx_46d0780);
    dispatch_override(0x46d81f0u, fx_46d81f0);
    dispatch_override(0x46d9ee0u, fx_46d9ee0);
    dispatch_override(0x38a6f80u, fx_38a6f80);
    dispatch_override(0x3fec310u, fx_3fec310);
    dispatch_override(0x3ffe270u, fx_3ffe270);
    dispatch_override(0x3d27d20u, fx_3d27d20);
    dispatch_override(0x3d323b0u, fx_3d323b0);
    dispatch_override(0x3cc65f0u, fx_3cc65f0);
    dispatch_override(0x3cc6ee0u, fx_3cc6ee0);
    dispatch_override(0x38aa1e0u, fx_38aa1e0);
}
