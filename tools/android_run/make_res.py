"""Genera el icono y las imagenes de la app de Android a partir de las imagenes del usuario.

Entrada (work/livearea/orig, las mismas que la LiveArea de la Vita): icono.png, fondo.png (opcional).
Salida (android/app/src/main/res): mipmap-*/ic_launcher.png, drawable/launcher_bg.png.
El APK es publico: las imagenes llevan arte del juego, asi que lo generado NO va al repositorio
(.gitignore lo excluye); sin imagenes, la app usa el icono de respaldo (drawable/ic_aether.xml).

Uso: python3 tools/android_run/make_res.py android
"""
import os
import sys

try:
    from PIL import Image
except ImportError:
    sys.exit("falta Pillow (python3 -m pip install pillow)")

DENS = {"mdpi": 1.0, "hdpi": 1.5, "xhdpi": 2.0, "xxhdpi": 3.0, "xxxhdpi": 4.0}
NAVY = (13, 14, 34)


def fit(im, w, h):
    s = max(w / im.width, h / im.height)
    im = im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)
    x, y = (im.width - w) // 2, (im.height - h) // 2
    return im.crop((x, y, x + w, y + h))


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "android"
    res = os.path.join(root, "app", "src", "main", "res")
    orig = os.path.join("work", "livearea", "orig")
    icon = os.path.join(orig, "icono.png")
    if not os.path.isfile(icon):
        print(f"sin {icon}: se queda el icono de respaldo")
        return
    im = Image.open(icon).convert("RGBA")
    side = max(im.size)
    sq = Image.new("RGBA", (side, side), NAVY + (255,))
    sq.paste(im, ((side - im.width) // 2, (side - im.height) // 2), im)
    for d, k in DENS.items():
        out = os.path.join(res, f"mipmap-{d}")
        os.makedirs(out, exist_ok=True)
        n = round(48 * k)
        sq.resize((n, n), Image.LANCZOS).save(os.path.join(out, "ic_launcher.png"))
    bg = os.path.join(orig, "fondo.png")
    if os.path.isfile(bg):
        os.makedirs(os.path.join(res, "drawable-nodpi"), exist_ok=True)
        fit(Image.open(bg).convert("RGB"), 1920, 1080).save(os.path.join(res, "drawable-nodpi", "launcher_bg.png"), quality=88)
    print(f"recursos de la app en {res}")


if __name__ == "__main__":
    main()
