#!/usr/bin/env python3
"""Descarga el ZIP del juego desde una URL, sin Release ni archivos adjuntos.

Lo usa el workflow del APK real. Acepta:

- una URL directa a un fichero: https://ejemplo.com/juego.zip
- un enlace de Google Drive: https://drive.google.com/file/d/ID/view?usp=sharing
- un enlace de Dropbox: https://www.dropbox.com/s/xxx/juego.zip?dl=0
- un enlace de OneDrive/SharePoint con el parametro download=1
- un enlace de Яндекс.Диска: https://disk.yandex.ru/d/xxxxx
- una ruta local (para probar): /ruta/juego.zip  o  file:///ruta/juego.zip

No valida nada del contenido: eso lo hace el workflow despues (check_pe.py y los hashes).

Uso: python3 tools/android_run/fetch_game.py <url-o-ruta> <destino.zip>
"""
import os
import re
import shutil
import sys
import urllib.error
import urllib.parse
import urllib.request

UA = "Mozilla/5.0 (X11; Linux x86_64) rivals-apk-build"   # algunos hosts no sirven a "python-urllib"
CABECERAS = {"User-Agent": UA}


def log(*a):
    print(*a, flush=True)


def descargar(url, destino, profundidad=0):
    """Descarga url en destino. Sigue redirecciones y, si la respuesta es una pagina, busca el enlace."""
    if profundidad > 5:
        sys.exit("error: demasiadas redirecciones")
    peticion = urllib.request.Request(url, headers=CABECERAS)
    try:
        respuesta = urllib.request.urlopen(peticion, timeout=120)
    except urllib.error.HTTPError as e:
        # 404/403 lo mas tipico: el enlace no existe o no es publico. Con instruccion, no un traceback.
        pista = {
            401: "el enlace pide iniciar sesion",
            403: "el enlace no es publico (comparte con 'cualquiera que tenga el enlace')",
            404: "el enlace no existe (o el fichero se borro)",
        }.get(e.code, "revisa el enlace")
        sys.exit(f"error: el servidor respondio HTTP {e.code}: {pista}")
    except urllib.error.URLError as e:
        sys.exit(f"error: no se pudo conectar con {urllib.parse.urlsplit(url).netloc}: {e.reason}")
    except TimeoutError:
        sys.exit(f"error: el servidor no respondio en 120 s ({urllib.parse.urlsplit(url).netloc})")
    with respuesta as r:
        tipo = (r.headers.get("Content-Type") or "").lower()
        # Content-Disposition suele traer el nombre real (Dropbox, OneDrive...)
        cd = r.headers.get("Content-Disposition") or ""
        nombre = ""
        m = re.search(r'filename\*?=(?:UTF-8\'\')?"?([^";]+)', cd)
        if m:
            nombre = urllib.parse.unquote(m.group(1))
        log(f"  HTTP {r.status}  tipo={tipo or '?'}  {nombre or ''}".rstrip())
        if "text/html" in tipo:
            # es una pagina, no el fichero: sacar los enlaces candidatos y seguir uno (Drive, Yandex...)
            html = r.read().decode("utf-8", "replace")
            enlaces = re.findall(r'(?:href|action)="([^"]+)"', html)
            cand = [e for e in enlaces if any(k in e.lower() for k in
                    ("download", "uc?export", "confirm=", "dl=1", ".zip"))]
            if not cand:
                sys.exit(f"error: {url} devolvio una pagina HTML y no encuentro el enlace de descarga.\n"
                         "       Prueba con el enlace directo al fichero (o 'compartir con cualquiera').")
            siguiente = urllib.parse.urljoin(url, cand[0].replace("&amp;", "&"))
            log(f"  la pagina no es el fichero: sigo {siguiente[:90]}")
            return descargar(siguiente, destino, profundidad + 1)
        total = 0
        with open(destino, "wb") as f:
            while True:
                trozo = r.read(1 << 20)
                if not trozo:
                    break
                f.write(trozo)
                total += len(trozo)
                if total % (32 << 20) < (1 << 20):
                    log(f"  {total / (1 << 20):.0f} MB...")
    return destino


def normalizar(url):
    """Convierte enlaces de paginas de comparticion en el enlace directo al fichero."""
    u = url.strip()
    # Google Drive: /file/d/ID/view -> /uc?export=download&id=ID
    m = re.search(r"drive\.google\.com/file/d/([\w-]+)", u) or \
        re.search(r"drive\.google\.com/open\?id=([\w-]+)", u)
    if m:
        return f"https://drive.google.com/uc?export=download&id={m.group(1)}"
    m = re.search(r"docs\.google\.com/\w+/d/([\w-]+)", u)
    if m:
        return f"https://drive.google.com/uc?export=download&id={m.group(1)}"
    # Dropbox: ?dl=0 -> ?dl=1 (descarga directa)
    if "dropbox.com" in u:
        return re.sub(r"[?&]dl=0", lambda _m: "?dl=1", u) if "dl=0" in u else (u + ("&" if "?" in u else "?") + "dl=1")
    # OneDrive/SharePoint: anadir download=1
    if "1drv.ms" in u or "onedrive.live.com" in u or "sharepoint.com" in u:
        if "download=1" not in u:
            return u + ("&" if "?" in u else "?") + "download=1"
        return u
    # Yandex Disk: /d/ID -> API publica que da el enlace directo
    m = re.search(r"disk\.yandex\.(?:ru|com|kz|by|uz)/d/([\w-]+)", u)
    if m:
        return f"https://cloud-api.yandex.net/v1/disk/public/resources/download?public_key={u}"
    return u


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    url, destino = sys.argv[1], sys.argv[2]
    # rutas locales SOLO para probar en tu PC. En el workflow la URL viene de un campo de texto publico:
    # aceptar file:// o /etc/passwd alli seria leer ficheros de la maquina de GitHub. Se limita a .zip.
    if url.startswith("file://") or (not url.startswith("http") and os.path.exists(url)):
        ruta = url[7:] if url.startswith("file://") else url
        if not ruta.lower().endswith(".zip"):
            sys.exit(f"error: solo se aceptan ficheros .zip locales, no {ruta}")
        log(f"fichero local: {ruta}")
        shutil.copy(ruta, destino)
        return
    if not url.startswith("http"):
        sys.exit(f"error: '{url}' no es una URL ni un fichero local")
    directa = normalizar(url)
    if directa != url:
        log(f"enlace normalizado: {directa[:100]}")
    log(f"descargando: {directa[:100]}")
    descargar(directa, destino)
    if os.path.getsize(destino) < 1000:
        sys.exit("error: el fichero descargado es demasiado pequeno; revisa que el enlace sea publico "
                 "('compartir con cualquiera que tenga el enlace')")
    log(f"descargado: {destino} ({os.path.getsize(destino) / (1 << 20):.0f} MB)")


if __name__ == "__main__":
    main()
