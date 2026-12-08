#!/usr/bin/env python3
"""Comprueba que un fichero es un PE (Windows .exe) de 32 bits y dice su tamano.

Lo usa el workflow del APK real antes de traducir: si el usuario da un ZIP que no es el juego, la
traduccion fallaria dentro de petable.py con un struct.error que no explica nada.

Uso: python3 tools/android_run/check_pe.py RivalsofAether.exe
"""
import struct
import sys


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    path = sys.argv[1]
    d = open(path, "rb").read(4096)
    if d[:2] != b"MZ":
        sys.exit(f"error: {path} no empieza por MZ: no es un .exe de Windows")
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    if pe + 24 > len(d) or d[pe:pe + 4] != b"PE\0\0":
        sys.exit(f"error: {path} no tiene cabecera PE")
    machine = struct.unpack_from("<H", d, pe + 4)[0]
    if machine != 0x14C:
        sys.exit(f"error: {path} es un PE para maquina 0x{machine:04x}: el juego es x86 (0x014c)")
    print(f"ok: PE x86, {path}")


if __name__ == "__main__":
    main()
