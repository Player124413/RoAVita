# Compilar el APK de verdad en GitHub (con tu copia del juego)

El workflow `apk-stubs` (`.github/workflows/apk.yml`) compila el APK **sin motor** en cada push: sirve para
saber que el proyecto Gradle + CMake + NDK están bien. Para tener el APK **con el motor** (el juego de
verdad) hay que traducir el `RivalsofAether.exe`, y eso necesita **tu** copia de Steam. El motor deriva del
juego, no se puede subir como código al repo.

`.github/workflows/apk-real.yml` hace todo eso en una máquina de GitHub, **cuando tú lo pides**:

1. traduce el exe (`x86all.py`, como `build.sh --datos`);
2. corta `data.win` y convierte textos, texturas y sombreadores;
3. compila el APK con el motor dentro;
4. te lo deja en *Artifacts* como `aether-apk-con-juego` (14 días).

Tarda **1-2 h** (lo que tarda la traducción). No se lanza en cada push: solo a mano.

## 1. Tu ZIP no va al repositorio: va a un Release

Este repo es **público**, y git guarda la historia para siempre: si commiteas el ZIP, el juego queda
subido aunque lo borres después. Por eso el ZIP se sube como **adjunto de un Release**, y el workflow lo
**borra solo** al terminar (Release + tag). El APK queda en *Artifacts*, que caduca a los 14 días.

## 2. Haz el ZIP y súbelo (un comando)

```bash
# 1) crea y comprueba el ZIP (te dice el SHA-256 del exe y si falta algo)
python3 tools/android_run/prep_zip.py "/ruta/a/Rivals of Aether"

# 2) súbelo al Release y lanza el workflow
python3 tools/android_run/prep_zip.py "/ruta/a/Rivals of Aether" --subir
```

`--subir` hace por ti: `gh release create juego-privado <zip>` y `gh workflow run apk-real.yml`.
Si prefieres no usar `gh`, también vale la web:

- **Releases** → *Draft a new release* → tag nuevo (p. ej. `juego-privado`) → adjunta el ZIP → *Publish*;
- **Actions** → `APK real con tu juego` → *Run workflow* → *Run workflow*.

El workflow coge el último Release que tenga un `.zip` y lo borra al acabar. Da igual el nombre del tag.

> **El workflow tiene que estar en la rama por defecto.** GitHub solo enseña en *Actions* (y deja lanzar a
> mano) los workflows que existen en la rama marcada como principal del repositorio. Si el port vive en otra
> rama, el botón *Run workflow* no aparece: hay que llevar `.github/workflows/apk-real.yml` a `main`
> (con el resto del proyecto, porque el workflow compila ese código), o cambiar la rama por defecto.
> Mientras tanto, `bash tools/android_run/build.sh --datos "<carpeta del juego>"` en tu PC hace lo mismo
> que el workflow.

## 3. Qué comprueba (y qué te dice si algo no encaja)

| Paso | Qué hace |
|---|---|
| `Descargar el ZIP del juego (Release)` | coge el `.zip` del último Release; si no hay ninguno, lo dice con `::error` y cómo subirlo |
| `Descomprimir el juego` | saca el ZIP; si el exe está dentro de una subcarpeta (típico del Explorador de Windows), la usa igual |
| `Comprobar la copia` | SHA-256 del exe: si **no** es la versión probada, avisa con `::warning` y sigue (puede ser otra de Steam); falla solo si falta `data.win`; avisa si no hay `audiogroup*.dat` (sin ellos no hay sonido) |
| `Traducir el motor` | `petable` → `objdump` → `funcs` → `ebp_in` → `x86all` → `dispatch`, y `datacut`/`texconv`/`shdrconv` |
| `Compilar el APK` | `gradlew assembleDebug -PrivalsWork=<work/>`; si falla, la causa va a la anotación del run |
| `Comprobar el APK` | tiene que traer `librivals.so`, alineado a 16 KiB (Android 15+) y con más símbolos que el APK de stubs |
| `Guardar el APK` | `aether-apk-con-juego` (14 días) |
| `Borrar el Release con el ZIP` | se ejecuta **siempre**, también si algo falló |

## 4. Cuando tengas el APK

```bash
adb install -r aether-apk-con-juego.zip   # el zip del Artifact: dentro está app-debug.apk
```

En la app: **Ajustes → Juego → importar** la copia de Steam (o copiar los datos a su carpeta). El APK de
GitHub ya lleva el motor dentro; no hace falta el `work/` del ordenador.

## 5. Si algo falla

Mira la anotación del run (pestaña *Summary*): los pasos que pueden fallar publican la causa con
`::error title=...`. Las anotaciones se ven aunque los logs del runner no carguen.

- **«No hay ningún Release con el ZIP»** → falta subir el ZIP (paso 2).
- **«el exe no es la versión probada»** (warning) → es otra versión del juego; se intenta igual.
- **`::error title=Gradle assembleDebug::`** → el resumen de la primera línea de error de Gradle va ahí.
- **Si el Release no se pudo borrar** → bórralo a mano en la página de Releases (tu juego quedaría público).

> Si el repo fuera **privado**, esto no haría falta: el ZIP podría ir commiteado y no lo vería nadie. Con el
> repo público, el Release solo existe mientras compila.
