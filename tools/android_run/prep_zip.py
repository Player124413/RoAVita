#!/usr/bin/env python3
"""Prepara un ZIP con tu copia de Rivals of Aether para el workflow de GitHub Actions.

El workflow compila el APK DE VERDAD (traduce el exe, corta data.win, convierte texturas) en una maquina
de GitHub, no aqui. Para eso necesita tus ficheros del juego, y como no se pueden subir al repo, se los
das como archivo al lanzar el workflow a mano.

Este script hace dos cosas: comprobar que el ZIP tiene lo que hace falta y decirte el tamano y el
SHA-256 del exe (para que veas en el log del workflow que es la version buena).

Uso:
    python3 tools/android_run/prep_zip.py <carpeta del juego>              # solo crear y comprobar el ZIP
    python3 tools/android_run/prep_zip.py <carpeta> --subir                # crearlo y subirlo al Release
    python3 tools/android_run/prep_zip.py <carpeta> -o mi_juego.zip --subir

Con --subir hace por ti los dos pasos: crea el Release 'juego-privado' con el ZIP adjunto (gh) y luego
lanzas el workflow. El ZIP debe tener RivalsofAether.exe y data.win EN LA RAIZ (no en una subcarpeta).
"""
import subprocess
import hashlib
import os
import sys
import zipfile

# La version del juego con la que se ha probado el port (README.md). No es obligatoria: si tu SHA-256
# es otro, el workflow lo avisa y sigue (puede ser otra version de Steam).
EXE_SHA256 = "920e149d3bb6acc0c2148e8814af0de2653952e95b4f03bd6b576adfff8d37d8"
EXE_BYTES = 100625408
DATA_SHA256 = "2d01e1db5d273aebe77d5067399c2b452a0bfab76d2099d92361c3cac3552751"
DATA_BYTES = 99038514

OBLIGATORIOS = ("RivalsofAether.exe", "data.win")


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for blk in iter(lambda: f.read(1 << 20), b""):
            h.update(blk)
    return h.hexdigest()


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if not args:
        sys.exit(__doc__)
    src = args[0]
    out = None
    if "-o" in sys.argv:
        out = sys.argv[sys.argv.index("-o") + 1]
    if not os.path.isdir(src):
        sys.exit(f"error: no es una carpeta: {src}")

    # que el usuario vea lo que va a meter en el ZIP
    faltan = [f for f in OBLIGATORIOS if not os.path.isfile(os.path.join(src, f))]
    if faltan:
        sys.exit("error: faltan en la carpeta: " + ", ".join(faltan) +
                 "\n      elige la carpeta donde estan RivalsofAether.exe y data.win")

    exe = os.path.join(src, "RivalsofAether.exe")
    data = os.path.join(src, "data.win")
    h_exe, h_data = sha256(exe), sha256(data)
    print(f"{'BIEN':6} RivalsofAether.exe  {os.path.getsize(exe):>10} bytes  {h_exe}")
    if h_exe != EXE_SHA256:
        print(f"       (la version probada es {EXE_BYTES} bytes / {EXE_SHA256[:16]}...; "
              f"la tuya puede ser otra version de Steam)")
    print(f"{'BIEN':6} data.win            {os.path.getsize(data):>10} bytes  {h_data}")
    if h_data != DATA_SHA256:
        print(f"       (la version probada es {DATA_BYTES} bytes / {DATA_SHA256[:16]}...)")

    # audiogroups: no hacen falta para que el APK compile, pero sin ellos el juego no suena
    ag = sorted(f for f in os.listdir(src) if f.lower().startswith("audiogroup"))
    if ag:
        print(f"{'BIEN':6} audio: {', '.join(ag)}")
    else:
        print("AVISO  no hay audiogroup*.dat: el APK compilara, pero el juego no tendra musica ni efectos")

    out = out or "rivals_juego.zip"
    out_abs = os.path.abspath(out)
    n = 0
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for base, _dirs, files in os.walk(src):
            for f in files:
                p = os.path.join(base, f)
                if os.path.abspath(p) == out_abs or f.lower().endswith(".zip"):
                    continue   # no meterse a si mismo ni ZIPs que hubiera en la carpeta
                rel = os.path.relpath(p, src)
                z.write(p, rel)   # rutas relativas: RivalsofAether.exe en la raiz del ZIP
                n += 1
    print(f"\nZIP: {out}  ({os.path.getsize(out) / (1 << 20):.0f} MB, {n} ficheros)")
    if "--subir" not in sys.argv:
        print("\nAhora sube el ZIP como adjunto de un Release (NO lo commitees: el repo es publico y git")
        print("guarda la historia para siempre):")
        print(f"    gh release create juego-privado \"{out}\"")
        print("  luego: Actions -> 'APK real con tu juego' -> Run workflow")
        print("  (o repite este comando con --subir y lo hago yo)")
        return

    # --subir: Release + lanzar el workflow, con gh
    repo = "Player124413/RoAVita"
    print(f"\nsubiendo {out} al Release 'juego-privado' de {repo}...")
    # si ya existe un Release con ese tag, se borra antes (el workflow lo borra al terminar, pero puede
    # quedar de un intento anterior)
    subprocess.run(["gh", "release", "delete", "juego-privado", "--repo", repo, "--yes", "--cleanup-tag"],
                   capture_output=True)
    r = subprocess.run(["gh", "release", "create", "juego-privado", out, "--repo", repo,
                        "--title", "juego (privado, se borra solo)",
                        "--notes", "Copia del juego para compilar el APK. El workflow la borra al terminar."],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit("error al crear el Release:\n" + r.stderr)
    print("Release creado. Lanzando el workflow...")
    # la rama en la que esta este repo ahora mismo: el workflow tiene que existir en ella
    br = subprocess.run(["git", "-C", os.path.dirname(os.path.abspath(__file__)),
                         "rev-parse", "--abbrev-ref", "HEAD"], capture_output=True, text=True)
    rama = br.stdout.strip() if br.returncode == 0 and br.stdout.strip() else "main"
    r = subprocess.run(["gh", "workflow", "run", "apk-real.yml", "--repo", repo, "--ref", rama],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit("error al lanzar el workflow (lanzalo a mano en Actions):\n" + r.stderr)
    print(f"Lanzado en la rama {rama}. Sigue el progreso en: https://github.com/{repo}/actions")
    print("Al terminar, el APK esta en Artifacts como 'aether-apk-con-juego', y el Release se borra solo.")


if __name__ == "__main__":
    main()
