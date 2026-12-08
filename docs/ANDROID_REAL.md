# Compilar el APK de verdad en GitHub (con tu copia del juego)

El workflow `apk-stubs` (`.github/workflows/apk.yml`) compila el APK **sin motor** en cada push: sirve para
saber que el proyecto Gradle + CMake + NDK están bien. Para tener el APK **con el motor** (el juego de
verdad) hay que traducir el `RivalsofAether.exe`, y eso necesita **tu** copia de Steam. El motor deriva del
juego, no se puede subir como código al repo.

`.github/workflows/apk-real.yml` hace todo eso en una máquina de GitHub, **cuando tú lo pides**:

1. descarga tu ZIP desde un enlace (Drive, Dropbox, Yandex Disk, OneDrive o URL directa);
2. traduce el exe (`x86all.py`, como `build.sh --datos`);
3. corta `data.win` y convierte textos, texturas y sombreadores;
4. compila el APK con el motor dentro;
5. te lo deja en *Artifacts* como `aether-apk-con-juego` (14 días).

Tarda **1-2 h** (lo que tarda la traducción). No se lanza en cada push: solo a mano.

**El juego no se sube al repositorio.** Ni al repo ni a Releases: el workflow solo **descarga** de tu
enlace, así que no queda nada publicado en GitHub (bueno, el APK en *Artifacts*, que solo ves tú).

## 1. Haz el ZIP (un comando)

```bash
python3 tools/android_run/prep_zip.py "/ruta/a/Rivals of Aether"
```

Te dice el SHA-256 del exe (para comparar con la versión probada), comprueba que estén `RivalsofAether.exe`
y `data.win`, y avisa si faltan los `audiogroup*.dat` (sin ellos no hay sonido). El ZIP tiene que tener el
exe **en la raíz**, no dentro de una subcarpeta — el script lo hace bien.

## 2. Sube el ZIP y copia el enlace

Cualquier servicio que dé un **enlace de descarga** vale. Pulsa «compartir con cualquiera que tenga el
enlace» (o «público»):

| Servicio | Qué hacer |
|---|---|
| **Google Drive** | Subir → *Compartir* → *Cualquier persona con el enlace* → *Copiar enlace* |
| **Dropbox / OneDrive** | Igual: *Compartir* → *Copiar enlace* (no hace falta cambiar `?dl=0`) |
| **Яндекс.Диск** | *Поделиться* → *Скопировать ссылку* (enlace público) |
| **Cualquier URL directa** | Si el enlace es el propio fichero, también sirve |

El workflow normaliza los enlaces de esos servicios (Drive `uc?export=download`, Dropbox `?dl=1`,
OneDrive `download=1`, Yandex por su API pública). Si el enlace devuelve una página HTML, busca dentro el
enlace de descarga. **No** sirve un enlace que exija iniciar sesión: tiene que ser público.

> Tamaño: el ZIP con el juego ronda los **250-400 MB**. Drive/Dropbox/Yandex lo admiten sin problema.
> No lo subas a sitios que caduquen en minutos: la descarga empieza cuando lanzas el workflow.

## 3. Lanza el workflow

En GitHub: **Actions** → **`APK real con tu juego`** → botón **Run workflow** → en el campo
**«Enlace al ZIP del juego»** pega el enlace → **Run workflow**.

También desde la consola, si tienes `gh`:

```bash
gh workflow run apk-real.yml --repo Player124413/RoAVita \
  -f enlace="https://drive.google.com/file/d/XXXXXXXX/view?usp=sharing"
```

Y si prefieres no depender del enlace, puedes poner el ZIP en `.github/inputs/juego.zip` en tu copia
local: el `.gitignore` lo protege y el workflow lo usa si no hay enlace (pero entonces sí estarías
subiéndolo al repo, y el repo es público: **no lo hagas** si no es tu fork privado).

## 4. Qué comprueba (y qué te dice si algo no encaja)

| Paso | Qué hace |
|---|---|
| `Descargar el ZIP del juego` | `fetch_game.py` con el enlace; si falta, lo dice con `::error` y cómo hacerlo |
| `Descomprimir el juego` | saca el ZIP; si el exe está en una subcarpeta (típico de Windows), la usa igual |
| `Comprobar la copia` | formato PE x86 (`check_pe.py`), SHA-256 del exe contra la versión probada (`::warning` si es otra), `data.win`, y aviso si no hay `audiogroup*.dat` |
| `Traducir el motor` | `petable` → `objdump` → `funcs` → `ebp_in` → `x86all` → `dispatch`, y `datacut`/`texconv`/`shdrconv` |
| `Compilar el APK` | `gradlew assembleDebug -PrivalsWork=<work/>`; si falla, la causa va a la anotación del run |
| `Comprobar el APK` | tiene que traer `librivals.so`, alineado a 16 KiB (Android 15+) y con los símbolos del motor |
| `Guardar el APK` | `aether-apk-con-juego` (14 días) |

## 5. Cuando tengas el APK

```bash
adb install -r app-debug.apk
```

En la app: **Ajustes → Juego → importar** la copia de Steam (o copiar los datos a su carpeta). El APK
lleva el motor dentro; no hace falta el `work/` del ordenador.

## 6. Si algo falla

Mira la anotación del run (pestaña *Summary*): los pasos publican la causa con `::error title=...`.

- **«Falta el enlace»** → lanza el workflow con el campo relleno.
- **«devolvió una página HTML y no encuentro el enlace de descarga»** → el enlace no es público, o pide
  confirmación. Usa el enlace directo/«descargar» del servicio.
- **«no es un .exe de Windows»** → el ZIP no tiene el juego (o tiene otro fichero con ese nombre).
- **`::error title=Gradle assembleDebug::`** → ahí va la primera línea del error de Gradle.

> El botón *Run workflow* solo aparece si el fichero del workflow está en la rama por defecto del
> repositorio (GitHub solo lista los workflows de `main`). Con el port en otra rama, la alternativa es
> `bash tools/android_run/build.sh --datos "<carpeta del juego>"` en tu PC, que hace exactamente lo mismo.
