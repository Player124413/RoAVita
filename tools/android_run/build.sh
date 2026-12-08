#!/bin/bash
# Compila el APK del port de Android (Aether Launcher + motor nativo traducido).
#
# Dos caminos:
#   bash tools/android_run/build.sh            solo la app (Launcher y controles); el motor nativo se compila
#                                              si existe work/ con el codigo del juego, si no se omite.
#   bash tools/android_run/build.sh --datos <carpeta con RivalsofAether.exe>
#                                              ademas prepara work/: traduce el exe (x86c.py -> game.c),
#                                              genera dispatch.c, corta data.win (datacut), convierte tex/ y
#                                              shdr/ con las herramientas de la Vita y deja todo listo para
#                                              que CMake compile el motor. La carpeta de salida es PRIVADA:
#                                              deriva del juego y nunca se sube al repo.
#
# Requisitos (los mismos que la Vita, mas el SDK de Android):
#   - Android SDK + NDK (r26 o posterior), JDK 17, gradle;
#   - python3 con numpy y PIL (datacut/texconv), el compilador x86 de tools/ y su cadena de .c;
#   - el exe de Steam (Rivals of Aether, x86, YYC) que el usuario ya posee.
# Variables de entorno: ANDROID_HOME, ANDROID_NDK_HOME, JAVA_HOME.
#   TOOLS_BUILD=1  (por defecto) usa el binario de tools/build_all.sh como en la Vita.
set -eu
REPO=$(cd "$(dirname "$0")/../.." && pwd)
W=${WORK_DIR:-$REPO/work}
DATA=""
if [ "${1:-}" = "--datos" ]; then DATA=${2:?falta la carpeta con RivalsofAether.exe}; fi
NDK=${ANDROID_NDK_HOME:-${ANDROID_HOME:-$HOME/Android/Sdk}/ndk/*}
SDK=${ANDROID_HOME:-$HOME/Android/Sdk}

need() { command -v "$1" >/dev/null || { echo "error: falta $1 ($2)"; exit 1; }; }
need python3 "numpy y PIL: python3 -m pip install numpy pillow"
need gradle "instala gradle o abre android/ con Android Studio"
[ -d "$SDK" ] || { echo "error: falta el SDK de Android en $SDK (exporta ANDROID_HOME)"; exit 1; }
if ! ls -d $NDK >/dev/null 2>&1; then echo "error: falta el NDK (exporta ANDROID_NDK_HOME)"; exit 1; fi
NDK=$(ls -d $NDK | sort -V | tail -1)

t0=$(date +%s)
mkdir -p "$W"

# --- 1. codigo del juego traducido (una vez por version del exe) ---
if [ -n "$DATA" ]; then
    EXE="$DATA/RivalsofAether.exe"
    [ -f "$EXE" ] || { echo "error: no esta $EXE"; exit 1; }
    [ -f "$W/dispatch.c" ] && [ "$W/dispatch.c" -nt "$EXE" ] || {
        cp "$EXE" "$W/roa.exe"
        # 1) tabla nombre gml_* -> direccion; 2) desensamblado completo (.text entero, como la Vita)
        [ -s "$W/gmltable.json" ] || python3 "$REPO/tools/petable.py" "$W/roa.exe" "$W/gmltable.json"
        if [ ! -s "$W/zdis_all.txt" ] || [ "$W/zdis_all.txt" -ot "$W/roa.exe" ]; then
            echo "== desensamblando todo .text (unos 700 MB, se queda en $W)"
            objdump -d -M intel --no-show-raw-insn "$W/roa.exe" | grep -E "^ +[0-9a-f]+:" > "$W/zdis_all.txt"
        fi
        # 3) delimitacion de funciones: GML, runtime y (opcional) funclets de excepcion
        [ -s "$W/funciones.tsv" ] || python3 "$REPO/tools/funcs.py" "$W/roa.exe" "$W/zdis_all.txt" "$W/gmltable.json" "$W/funciones.tsv"
        [ -s "$W/ebp_in.txt" ] || python3 "$REPO/tools/ebp_in.py" "$W/zdis_all.txt" "$W/funciones.tsv" "$W/ebp_in.txt"
        echo "== traduciendo a C con $(nproc) procesos (esto tarda ~1-2 h)"
        X86C_EBP_IN="$W/ebp_in.txt" X86C_CONT="$W/funciones.tsv.cont" \
            python3 "$REPO/tools/x86all.py" "$W/roa.exe" "$W/zdis_all.txt" "$W/funciones.tsv" "$W" gml,rt "$(nproc)" 2>&1 | tail -3
        python3 "$REPO/tools/dispatch.py" "$W/roa.exe" "$W/funciones.tsv" "$W/externas.txt" "$W/dispatch.c"
    }
    # datos: igual que la Vita (mismas herramientas, mismos formatos .rvt/.rvz y shdr/*.txt)
    mkdir -p "$W/data" "$W/tex" "$W/shdr"
    [ -f "$W/data/data.win" ] || python3 "$REPO/tools/vita_run/datacut.py" "$DATA/data.win" "$W/data"
    [ -n "$(ls -A "$W/tex" 2>/dev/null)" ] || python3 "$REPO/tools/vita_run/texconv.py" "$DATA/data.win" "$W/tex"
    # las 98 paginas sueltas son ~274 MiB: en un solo paquete LZ4 son ~16 (el mismo formato que la Vita)
    if [ ! -f "$W/tex/paginas.rvz" ] && [ -n "$(ls "$W"/tex/*.rvt 2>/dev/null)" ]; then
        python3 "$REPO/tools/vita_run/texpack.py" "$W/tex" "$W/tex/paginas.rvz" 2>/dev/null \
            && rm -f "$W"/tex/*.rvt || echo "   (sin liblz4: se dejan las paginas .rvt sueltas)"
    fi
    [ -n "$(ls -A "$W/shdr" 2>/dev/null)" ] || python3 "$REPO/tools/vita_run/shdrconv.py" "$DATA/data.win" "$W/shdr"
    # lo que el juego lee del disco junto al exe: solo lo que no es el exe ni data.win
    (cd "$DATA" && ls -1 | grep -viE '^(rivalsofaether\.exe|data\.win)$' | while read -r f; do
        [ -e "$W/data/$f" ] || cp -r "$f" "$W/data/"; done)
    # sustituciones del motor (equivale a tools/engine_over.sh en la Vita): si al codigo traducido le falta
    # alguna de las funciones de rt_engine.c/port_opts.c, mejor saberlo ahora que al configurar CMake
    python3 "$REPO/tools/android_run/over_list.py" "$REPO/tools" "$REPO/tools/android_run/cpp" "$W"
    echo "== datos listos en $W (privado: deriva del juego)"
fi

# --- 2. artefactos de la app (iconos y textos) ---
echo "== recursos de la app"
python3 "$REPO/tools/android_run/make_res.py" "$REPO/android" 2>/dev/null || true

# --- 3. APK ---
echo "== gradle"
cd "$REPO/android"
LOCAL_SDK="$SDK" ./gradlew --no-daemon -q assembleDebug -PrivalsWork="$W"
APK=$(ls -t app/build/outputs/apk/debug/*.apk | head -1)
echo "== apk: $APK ($(du -h "$APK" | cut -f1)) en $(( $(date +%s) - t0 )) s"
echo "   instalar: adb install -r '$APK'"
echo "   luego, en la app: Ajustes -> Juego -> importar la copia de Steam (o adb push a su carpeta)"
