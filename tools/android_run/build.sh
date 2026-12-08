#!/bin/bash
# Compila el APK del port de Android (Aether Launcher + motor nativo traducido).
#
# Dos caminos:
#   bash tools/android_run/build.sh            solo la app (Launcher y controles); el motor nativo se compila
#                                              si existe work/ con el codigo del juego, si no se omite.
#   bash tools/android_run/build.sh --datos <carpeta con RivalsofAether.exe>
#                                              ademas prepara work/: traduce el exe (x86c.py -> game.c) y
#                                              genera dispatch.c, que es lo unico que CMake necesita
#                                              compilar el motor. Los datos (data.win, tex/, shdr/) NO se
#                                              tocan: el Launcher los prepara en el telefono al importar
#                                              (pestana Preparar), asi que un APK sirve para siempre.
#
# Requisitos (los mismos que la Vita, mas el SDK de Android):
#   - Android SDK + NDK (r26 o posterior), JDK 17, gradle;
#   - python3 y el compilador x86 de tools/ con su cadena de .c;
#   - el exe de Steam (Rivals of Aether, x86, YYC) que el usuario ya posee.
# Variables de entorno: ANDROID_HOME, ANDROID_NDK_HOME, JAVA_HOME.
#   TOOLS_BUILD=1  (por defecto) usa el binario de tools/build_all.sh como en la Vita.
#
# VELOCIDAD (por que la segunda compilacion tarda minutos y no una hora):
#   - ccache: si esta instalado, los ~1200 .c traducidos que no cambian no se recompilan
#     (la capa del port y el codigo del juego van en olas separadas: si solo tocas el port,
#     el juego sale entero de la cache y la recompilacion son ~30 s por ABI).
#   - el exe traducido a C solo se rehace si cambia RivalsofAether.exe (se compara su hash,
#     no la fecha del fichero).
#   - el demonio de Gradle se queda vivo entre compilaciones (Gradle_USE_DAEMON=0 lo desactiva).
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
    # la traduccion depende SOLO del contenido del exe: se guarda el sha1 y se compara
    SHA=$(sha1sum "$EXE" | cut -d' ' -f1)
    SAME=no
    if [ -f "$W/dispatch.c" ] && [ "$(cat "$W/exe.sha1" 2>/dev/null)" = "$SHA" ]; then SAME=yes; fi
    if [ "$SAME" = no ]; then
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
        echo "$SHA" > "$W/exe.sha1"
    else
        echo "== el exe no cambia (sha1 $SHA): se reutiliza el C traducido de $W"
    fi
    # datos: los prepara el Launcher en el telefono al importar (data.win se lee entero: no se recorta)
    mkdir -p "$W/tex" "$W/shdr"
    # sustituciones del motor (equivale a tools/engine_over.sh en la Vita): si al codigo traducido le falta
    # alguna de las funciones de rt_engine.c/port_opts.c, mejor saberlo ahora que al configurar CMake
    python3 "$REPO/tools/android_run/over_list.py" "$REPO/tools" "$REPO/tools/android_run/cpp" "$W"
    echo "== datos listos en $W (privado: deriva del juego)"
fi

# --- 2. artefactos de la app (iconos y textos) ---
echo "== recursos de la app"
python3 "$REPO/tools/android_run/make_res.py" "$REPO/android" 2>/dev/null || true

# --- 3. APK ---
# ccache (si esta): sin el, cada compilacion rehace los ~1200 .c traducidos (~1 h)
CC=""
if command -v ccache >/dev/null; then
    CC=$(command -v ccache)
    export CCACHE_DIR=${CCACHE_DIR:-$HOME/.ccache}
    export CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-5G}
    export CCACHE_COMPRESS=1
    export CCACHE_BASEDIR="$REPO"
    export CCACHE_SLOPPINESS=include_file_mtime,time_macros,file_stat_matches
    mkdir -p "$CCACHE_DIR"
    echo "== ccache: ${CCACHE_DIR} ($(ccache -s 2>/dev/null | awk '/^cache size/{print $3$4}'))"
else
    echo "== AVISO: no hay ccache. Instalalo (apt install ccache) o cada compilacion tardara ~1 h."
fi
# demonio de Gradle: se queda vivo y la siguiente compilacion no arranca la JVM de cero
GRADLE_FLAGS="--console=plain -q"
if [ "${GRADLE_USE_DAEMON:-1}" = "0" ]; then GRADLE_FLAGS="--no-daemon $GRADLE_FLAGS"; fi
cd "$REPO/android"
# Olas de compilacion: si primero entran los ficheros del port y luego los 1200 del juego, un cambio
# en el port invalida tambien el juego. Compilando por capas, la cache sobrevive a los cambios de arriba:
#   1) solo stubs (sin motor)      -> deja hecha la capa del port
#   2) el motor ya enlazado         -> solo faltan los .c del juego; si no cambiaron, de la cache
# La segunda invocacion reutiliza todo lo de la primera. Si no hay work/, solo hace falta la primera.
echo "== gradle: 1/2 capa del port (sin motor)"
LOCAL_SDK="$SDK" ./gradlew $GRADLE_FLAGS assembleDebug ${CC:+-Pccache="$CC"} -PrivalsWork="$W/.sin-motor" \
    || { echo "error: fallo la parte del port"; exit 1; }
if [ -f "$W/dispatch.c" ]; then
    echo "== gradle: 2/2 motor traducido"
    LOCAL_SDK="$SDK" ./gradlew $GRADLE_FLAGS assembleDebug ${CC:+-Pccache="$CC"} -PrivalsWork="$W" \
        || { echo "error: fallo el motor"; exit 1; }
fi
[ -n "$CC" ] && ccache -s 2>/dev/null | sed -n '/^cache hit/p;/^cache miss/p' | sed 's/^/   /'
APK=$(ls -t app/build/outputs/apk/debug/*.apk | head -1)
echo "== apk: $APK ($(du -h "$APK" | cut -f1)) en $(( $(date +%s) - t0 )) s"
echo "   instalar: adb install -r '$APK'"
echo "   luego, en la app: Ajustes -> Juego -> importar la copia de Steam (o adb push a su carpeta)"
