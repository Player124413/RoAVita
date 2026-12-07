/* Stubs de la parte del motor, para el APK SIN juego (solo Launcher).
   Con work/ este fichero no se compila: lo sustituyen tools/rt_engine.c, tools/rt_native.c,
   tools/rt_text.c y port_opts_engine.c, que son los que de verdad enganchan con las funciones
   traducidas (f_XXXX) del juego. Aqui solo hace falta que existan los simbolos que usan
   main_jni.c y el resto del port, porque sin juego no se llaman nunca. */
#ifndef __ANDROID_ENGINE__
/* todo el fichero solo para el APK sin juego: con motor lo sustituyen rt_*.c y port_opts_engine.c */
#include <stdint.h>
#include "x86rt.h"
#include "ar.h"

/* dispatch()/g_dispatch_miss los define dispatch.c, que genera el traductor y no existe sin juego.
   dispatch_override() y g_dispatch_miss los usan rt_text.c/port_opts_engine.c (tampoco aqui). */
X86_TLS uint32_t g_dispatch_miss;
int g_dispatch_overrides;   /* visible para depuracion: 0 = sin motor, nada sustituido */
void dispatch_override(uint32_t a, xfn f) { (void)a; (void)f; }

/* enganches del texto: con juego los pone rt_text.c para dibujar el texto del HUD */
void rt_text_init(void) {}
#endif  /* __ANDROID_ENGINE__ */
