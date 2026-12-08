/* Comprueba que TODOS los modulos de la app enlazan juntos y que cada metodo Java tiene su simbolo JNI.
   No es un stub de mentira del juego: dispatch() desconocida va a dispatch_miss (com.c), como cuando el APK
   se compila sin work/ (solo Launcher). Se usa desde run_tests.py --enlace. */
#include <stdint.h>
#include <string.h>
#include "x86rt.h"

uint64_t dispatch_miss(uint32_t esp, uint32_t ecx, uint32_t edx);
xfn dispatch(uint32_t a) { (void)a; return dispatch_miss; }
const char *imp_name(uint32_t a) { (void)a; return 0; }
void imp_init(void) {}
