#!/usr/bin/env python3
"""Crea un work/ DE MENTIRA para comprobar el enlace con motor sin tener la copia del juego.

El workflow de GitHub Actions no puede compilar el motor de verdad (el codigo traducido deriva del juego y
no se sube al repo). Pero si puede recorrer el MISMO camino de CMake: over_list.py, el -Df_XXXX=orig_XXXX
por archivo y el enlace de rt_engine.c/port_opts.c contra sus originales. Para eso basta un dispatch.c
minimo y las f_XXXX que el port sustituye, sin cuerpo.

Uso: python3 tools/android_run/fake_work.py [salida=work]
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))

DISPATCH = '''/* Stub de dispatch.c para probar el enlace: solo tiene que existir dispatch(). dispatch_miss la
   define com.c (fuerte) y dispatch.py la declara weak, asi que aqui NO se define. g_esp/g_delta/TRAP son
   de main_jni.c e imgload.c; imp_init lo genera dispatch.py y rt_text_init es de rt_text.c. */
#include "x86rt.h"
uint64_t dispatch_miss(uint32_t, uint32_t, uint32_t);
xfn dispatch(uint32_t a) { (void)a; return dispatch_miss; }
const char *imp_name(uint32_t a) { (void)a; return 0; }
void imp_init(void) {}
/* dispatch.py los genera junto a dispatch(): g_dispatch_miss (la ultima direccion desconocida) y
   dispatch_override (cambiar funciones por otras; lo usan rt_text.c y port_opts_engine.c).
   Sin esto el work/ de mentira no enlaza. */
X86_TLS uint32_t g_dispatch_miss;
void dispatch_override(uint32_t a, xfn f) { (void)a; (void)f; }
'''


# Ficheros del port que sustituyen funciones del juego: con work/ de verdad, el traductor les da
# TODAS las f_XXXX que piden (las declaran "extern" y las usa el codigo traducido). Aqui hay que
# inventarlas o el enlace falla con "undefined symbol: f_5672630".
def _over_list():
    """Carga over_list.py (el parser de sustituciones) sin depender de sys.path."""
    spec = importlib.util.spec_from_file_location("over_list", os.path.join(HERE, "over_list.py"))
    ov = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ov)
    return ov


ENGINE_FILES = ("rt_engine.c", "rt_text.c", "rt_native.c",
                os.path.join("android_run", "cpp", "port_opts_engine.c"))


def rt_engine_externs():
    """Devuelve (f_XXXX del juego que el port declara sin definir, rt_XXXX de la capa nativa).

    Se buscan TODAS las declaraciones 'uint64_t f_XXXX(...)' o 'extern uint64_t f_XXXX(...)', sueltas o en
    una lista con comas (rt_native.c las tiene de las dos formas), y las macros FX(a) de port_opts_engine.c.
    Las que el propio fichero define con FN(x) no hacen falta.
    """
    import re
    need = set()
    # Definidas de verdad en Android: las de #ifdef __vita__ (f_559c640, f_559c800...) NO cuentan.
    # over_list.py ya lleva la profundidad de #if/#endif; se reutiliza para no duplicar la logica.
    defined = _over_list().engine_names(os.path.join(REPO, "tools"), os.path.join(HERE, "cpp"))
    for rel in ENGINE_FILES:
        path = os.path.join(REPO, "tools", rel)
        if not os.path.exists(path):
            continue
        src = open(path).read()
        for m in re.finditer(r"(?:extern\s+)?uint64_t\s+([^;]+);", src):
            for part in m.group(1).split(","):
                n = re.search(r"f_([0-9a-f]+)\s*\(", part)
                if n:
                    need.add(n.group(1))
        for m in re.finditer(r"^FX\(([0-9a-f]+)\)", src, re.M):
            need.add(m.group(1))
    # rt_XXXX: las 43 funciones de la capa nativa (x86c.NATIVE) que dispatch.py declara para rt_native.c
    sys.path.insert(0, os.path.join(REPO, "tools"))
    try:
        from x86c import NATIVE
        rts = ["rt_" + format(a, "x") for a in sorted(NATIVE)]
    except Exception as e:  # x86c es del repo; si falla, mejor decir por que
        sys.exit(f"fake_work: no se pudo leer NATIVE de tools/x86c.py: {e}")
    return sorted(need - defined), rts


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "work"
    out = os.path.join(REPO, out) if not os.path.isabs(out) else out
    os.makedirs(out, exist_ok=True)
    spec = importlib.util.spec_from_file_location("over_list", os.path.join(HERE, "over_list.py"))
    ov = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ov)
    names = sorted(ov.engine_names(os.path.join(REPO, "tools"), os.path.join(HERE, "cpp")))
    if not names:
        sys.exit("fake_work: over_list.py no encontro ninguna f_XXXX que sustituir")
    # rt_engine.c llama directamente a funciones internas del juego (yalloc/yfree y compania).
    # En el work/ de verdad las trae el traductor; aqui hay que inventarlas o el enlace falla
    # con "undefined symbol: f_559c800". Se leen de rt_engine.c para no repetir la lista.
    extra, rt_names = rt_engine_externs()
    with open(os.path.join(out, "dispatch.c"), "w") as fo:
        fo.write(DISPATCH)
    with open(os.path.join(out, "t00001.c"), "w") as fo:
        fo.write('#include "x86rt.h"\n')
        for n in names:
            fo.write(f"uint64_t f_{n}(uint32_t a, uint32_t b, uint32_t c) "
                     f"{{ (void)a; (void)b; (void)c; return 0; }}\n")
    # Las externas van a OTRO fichero: over_list.py renombra f_XXXX->orig_XXXX SOLO en el archivo que define
    # la sustitucion (t00001.c); si las externas compartieran archivo, se renombrarian y el port las perderia.
    # t00001.c se compila con -Df_XXXX=orig_XXXX (over_list.py), asi que ya define orig_XXXX de las que
    # sustituye el port. Las externas que NO estan en esa lista van a otro fichero que no se renombra:
    # si compartieran archivo, tambien se llamarian orig_XXXX y el port no las encontraria.
    solo_ext = [n for n in extra if n not in names]
    with open(os.path.join(out, "t00002_ext.c"), "w") as fo:
        fo.write('#include "x86rt.h"\n')
        for n in solo_ext:
            fo.write(f"uint64_t f_{n}(uint32_t a, uint32_t b, uint32_t c) "
                     f"{{ (void)a; (void)b; (void)c; return 0; }}\n")
        for n in rt_names:
            fo.write(f"uint64_t {n}(uint32_t a, uint32_t b, uint32_t c) "
                     f"{{ (void)a; (void)b; (void)c; return 0; }}\n")
    print(f"fake_work: {out}/dispatch.c + t00001.c con {len(names)} funciones del motor "
          f", {len(solo_ext)} externas del juego y {len(rt_names)} de la capa nativa (rt_XXXX)")


if __name__ == "__main__":
    main()
