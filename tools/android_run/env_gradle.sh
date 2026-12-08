#!/bin/bash
# Prepara gradle para compilar el APK: deja android/gradlew usable.
#
# El repo NO guarda gradle/wrapper/gradle-wrapper.jar (es un binario de ~60 KB y no hace falta): android/gradlew
# usa el gradle del PATH cuando falta, y este script se asegura de que haya uno. En GitHub Actions
# (ubuntu-latest) gradle no viene preinstalado, asi que si no existe se baja el distributivo de la version que
# pide gradle/wrapper/gradle-wrapper.properties.
#
# Uso: bash tools/android_run/env_gradle.sh    (desde cualquier sitio; es idempotente)
set -eu
AND=$(cd "$(dirname "$0")/../../android" && pwd)
JAR="$AND/gradle/wrapper/gradle-wrapper.jar"

if [ -f "$JAR" ]; then
    chmod +x "$AND/gradlew"
    echo "gradle: wrapper ya presente"
    exit 0
fi

# Gradle del runner de GitHub Actions (a veces esta instalado pero no en el PATH).
if ! command -v gradle >/dev/null; then
    for g in /opt/gradle/*/bin /usr/share/gradle/bin /usr/local/gradle/bin; do
        [ -x "$g/gradle" ] && export PATH="$g:$PATH" && break
    done
fi

if command -v gradle >/dev/null; then
    V=$(sed -n 's/.*gradle-\([0-9.]*\)-bin\.zip.*/\1/p' "$AND/gradle/wrapper/gradle-wrapper.properties")
    echo "gradle: usando el del PATH ($(gradle --version 2>/dev/null | sed -n 's/^Gradle //p')) y generando el wrapper $V"
    (cd "$AND" && gradle -q wrapper --gradle-version "${V:-8.9}")
    chmod +x "$AND/gradlew"
    exit 0
fi

V=$(sed -n 's/.*gradle-\([0-9.]*\)-bin\.zip.*/\1/p' "$AND/gradle/wrapper/gradle-wrapper.properties")
V=${V:-8.9}
echo "gradle: no hay gradle; bajando $V"
echo "gradle: (si esto falla, el runner no tiene red a services.gradle.org)"
trap 'echo "gradle: ERROR en la linea $LINENO (codigo $?)"' ERR
TMP=${TMPDIR:-/tmp}
Z="$TMP/gradle-$V.zip"
# 3 intentos con tiempo limite: sin esto, un corte de red deja el paso colgado hasta que lo mata el
# runner (exit 9) y parece que el problema es del proyecto. El ZIP se queda para el siguiente intento.
if [ ! -s "$Z" ] || ! unzip -tqq "$Z" >/dev/null 2>&1; then
    for i in 1 2 3; do
        echo "gradle: descargando (intento $i/3)"
        if curl -fsSL --connect-timeout 20 --max-time 900 --retry 2 --retry-delay 5 \
                "https://services.gradle.org/distributions/gradle-$V-bin.zip" -o "$Z"; then
            break
        fi
        echo "gradle: fallo el intento $i"; sleep 5
    done
fi
if ! unzip -tqq "$Z" >/dev/null 2>&1; then
    echo "gradle: no se pudo bajar el distributivo $V (revisa la red del runner)"
    exit 1
fi
mkdir -p "$TMP/gradle-dist"
unzip -q -o "$Z" -d "$TMP/gradle-dist"
# el wrapper se genera con el distributivo ya bajado: --offline evita que vuelva a la red
(cd "$AND" && "$TMP/gradle-dist/gradle-$V/bin/gradle" -q --offline wrapper --gradle-version "$V")
chmod +x "$AND/gradlew"
echo "gradle: wrapper $V listo en $AND"
