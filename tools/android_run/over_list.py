#!/usr/bin/env python3
"""Sustituciones del motor para Android: lo mismo que tools/engine_over.sh hace con objcopy en la Vita.

rt_engine.c y port_opts.c definen f_XXXX con el nombre de una funcion traducida; se quedan con ese nombre y la
del juego pasa a orig_XXXX **solo en el archivo que la define** (engine_over.sh renombra el simbolo en su .o, y
con el sus llamadas internas; las llamadas desde otros archivos siguen yendo a la version del port). Aqui eso
es un -D por archivo, que CMake aplica al codigo generado: exactamente el mismo efecto, sin objcopy.

Deja <juego>/engine_over.cmake (variables RIVALS_OVER_<archivo>), que CMakeLists.txt incluye. Uso:
    python3 tools/android_run/over_list.py <tools> <cpp> <carpeta del juego>

- Solo cuentan las f_XXXX que se compilan en Android: fuera de `#ifdef __vita__` (gestor de memoria) y de
  `#ifndef RV_PORT` (arnes de PC).
- Los nombres que port_opts.c solo *llama* (los efectos que quita, fx_XXXX -> f_XXXX) NO se renombran: ahi la
  funcion del juego tiene que seguir llamandose f_XXXX para que el port la envuelva.
"""
import os
import re
import sys

DEF = re.compile(r"^uint64_t[ \t]+f_([0-9a-f]+)\(uint32_t[^;]*\{")
DEFALL = re.compile(r"(?m)^uint64_t[ \t]+f_([0-9a-f]+)\(uint32_t")


def engine_names(tools, cpp_dir):
    """f_XXXX que define el port y que existen en Android (rt_engine.c + cpp/)."""
    names = set()
    # rt_engine.c: FN(a) { ... } fuera de los bloques que no se compilan en Android. Se lleva la profundidad
    # de #if/#endif: dentro de __vita__ o de !RV_PORT no hay nombres que renombrar (el #else volveria).
    depth = 0
    excl = []          # pila: por cada #if abierto, True si estamos en la rama que se excluye
    for line in open(os.path.join(tools, "rt_engine.c"), encoding="utf-8", errors="replace"):
        d = re.match(r"^#\s*(ifdef|ifndef|if)\b", line)
        if d:
            depth += 1
            # OJO: __vita__ puede ir DENTRO de #ifndef RV_PORT (y al reves). Antes se guardaba un solo
            # "excl = depth" y el bloque interior machacaba al exterior: al salir de el, las funciones
            # siguientes se daban por excluidas y no se renombraban (f_408ed0, f_4097b0, f_cfca80 de
            # rt_engine.c). Ahora es una pila y basta con que UN nivel excluya.
            excl.append(re.match(r"^#\s*ifdef[ \t]+__vita__", line) is not None or
                        re.match(r"^#\s*ifndef[ \t]+RV_PORT", line) is not None)
            continue
        if re.match(r"^#\s*(else|elif)\b", line):
            if excl:
                # el #else de un bloque excluido SI se compila (rv_port/vita); el de uno normal se excluye
                excl[-1] = not excl[-1]
            continue
        if re.match(r"^#\s*endif\b", line):
            if excl:
                excl.pop()
            depth -= 1
            continue
        if any(excl):
            continue
        m = re.match(r"^FN\(([0-9a-f]+)\)", line)
        if m:
            names.add(m.group(1))
    # el resto de la capa: definiciones escritas con la firma entera (port_opts.c: f_560d1f0)
    for f in sorted(os.listdir(cpp_dir)):
        if not f.endswith(".c"):
            continue
        for line in open(os.path.join(cpp_dir, f), encoding="utf-8", errors="replace"):
            m = DEF.match(line)
            if m:
                names.add(m.group(1))
    return names


def chunks(game):
    """Por archivo del juego: que f_XXXX define. Una pasada de regex por archivo (son ~1 GB en total: hay que
    configurar rapido). x86c.py escribe una definicion por linea, al principio de la linea."""
    out = {}
    for f in sorted(os.listdir(game)):
        if not f.endswith(".c") or f == "dispatch.c":
            continue
        d = open(os.path.join(game, f), encoding="utf-8", errors="replace").read()
        defs = DEFALL.findall(d)
        if defs:
            out[f] = defs
    return out


def main():
    if sys.argv[1:2] == ["--contar"]:
        # lo usa el workflow: cuantas f_XXXX sustituye el port (el .so con motor tiene que traer esas orig_)
        repo = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
        print(len(engine_names(os.path.join(repo, "tools"), os.path.join(repo, "tools", "android_run", "cpp"))))
        sys.exit(0)
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    # normpath: la misma forma que get_filename_component(... ABSOLUTE) de CMake, para que
    # set_source_files_properties reconozca el archivo aunque Gradle pase /x/android/../work
    tools, cpp, game = (os.path.normpath(os.path.abspath(a)) for a in sys.argv[1:4])
    # rt_engine.c sale de <tools>; los .c del port, de <cpp>
    for d in (tools, cpp, game):
        if not os.path.isdir(d):
            sys.exit(f"error: no existe la carpeta {d}")
    names = engine_names(tools, cpp)
    by_file = chunks(game)
    found, lines = set(), []
    for f, defs in by_file.items():
        mine = [n for n in dict.fromkeys(defs) if n in names]   # dict.fromkeys: sin repetir
        if not mine:
            continue
        found.update(mine)
        defs_props = [f"f_{n}=orig_{n}" for n in mine]
        # por NOMBRE de archivo, no por ruta: asi da igual que CMake y este script normalicen distinto
        lines.append(f'set(RIVALS_OVER_{os.path.splitext(f)[0]} "' + ";".join(defs_props) + '")')
    out = os.path.join(game, "engine_over.cmake")
    with open(out, "w") as fo:
        fo.write("# Generado por tools/android_run/over_list.py: no editar.\n")
        fo.write("# La funcion del juego que sustituye rt_engine.c/port_opts.c se llama orig_XXXX en su archivo.\n")
        fo.write("# Variables RIVALS_OVER_<archivo sin .c>: CMakeLists.txt las aplica al archivo que empareja.\n")
        fo.write("\n".join(lines) + ("\n" if lines else ""))
    missing = sorted(names - found)
    print(f"sustituciones del motor: {len(found & names)} funciones en {len(lines)} archivos -> {out}")
    if missing:
        # igual que engine_over.sh en la Vita: sin original no hay nada que sustituir y el enlace fallaria
        sys.exit("error: el codigo traducido no define " + " ".join(f"f_{n}" for n in missing)
                 + " (¿otra version del juego? ¿falta traducir?)")


if __name__ == "__main__":
    main()
