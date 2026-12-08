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
curl -fsSL "https://services.gradle.org/distributions/gradle-$V-bin.zip" -o "$TMP/gradle-$V.zip"
mkdir -p "$TMP/gradle-dist"
unzip -q -o "$TMP/gradle-$V.zip" -d "$TMP/gradle-dist"
(cd "$AND" && "$TMP/gradle-dist/gradle-$V/bin/gradle" -q wrapper --gradle-version "$V")
chmod +x "$AND/gradlew"
echo "gradle: wrapper $V listo en $AND"
