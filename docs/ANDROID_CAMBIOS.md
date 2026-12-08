# Cambios del port de Android

Todo lo nuevo vive en unos pocos sitios y **nada derivado del juego** entra en el repositorio:

| Dónde | Qué es |
|---|---|
| `tools/android_run/cpp/` | La capa nativa (C; compila con el NDK y con gcc del PC) |
| `android/` | La app (Aether Launcher + Activity del juego, Java/Gradle) |
| `tools/android_run/` (`build.sh`, `make_res.py`, `gen_com_android.py`, `over_list.py`, `fake_work.py`, `env_gradle.sh`, `test/`, `mock/`) | Herramientas para generar y probar |
| `tools/android_run/cpp/port_opts_engine.c`, `engine_stubs.c` | Opciones que sustituyen funciones del juego (sólo con `work/`) y sus equivalentes vacíos (sin `work/`), para que el APK de stubs enlace |
| `.github/workflows/apk.yml` | Compila el APK con stubs en cada push, y valida el camino «con motor» |
| `.github/workflows/apk-real.yml`, `tools/android_run/prep_zip.py` | Compilan el APK de verdad con tu copia del juego (Release + Artifact; el ZIP se borra solo) |
| `docs/ANDROID.md`, `docs/android_preview/index.html` | Documento y vista previa interactiva |
| `README.md`, `CLAUDE.md` | Estado y reglas |

## Lo que se tocó de la parte compartida

Solo para que el código traducido y su arranque funcionen también en Android (32 bits en la Vita, 64 bits en
arm64 con la arena de 32 bits de `arena.c`):

- `tools/x86rt.h` — `RV_PORT` (`__vita__ || __ANDROID__`) y, en 64 bits, `g_mem_base` (`uintptr_t`) para
  `P(a)`/`W32()`, y `g_fs_addr` como `uint32_t` (el bloque fs vive en la arena). Sin esto, `P(a)` no compila
  ni con la arena ni con punteros de 64 bits.
- `tools/dispatch.py` — la caché de llamadas indirectas (`RV_PORT`) ya existía para la Vita: Android usa
  el mismo camino (un solo hilo de lógica).
- `tools/imgload.c` — `W32_PTR()` para calcular `g_delta` sobre la arena en arm64.
- `tools/rt_native.c`, `tools/rt_engine.c`, `tools/rt_text.c` — `W32()` al sacar direcciones de punteros
  reales (listas de argumentos, continuaciones, buffers de texto).
- `tools/vita_run/main.c`, `tools/h2/h2.c`, `tools/linktest.c`, `tools/test_rtn/*` — ajustes de 64 bits en
  los arneses (siguen compilando en 32).

Los cambios son compatibles con la Vita: `RV_PORT` incluye `__vita__`, y en 32 bits `W32_PTR(p)` es
`(uint32_t)(uintptr_t)p` como siempre.

## La capa nativa (`tools/android_run/cpp/`)

| Archivo | Qué hace | Estado |
|---|---|---|
| `ar.h` / `ar_internal.h` | Contrato entre módulos: IMP/RET/ARG, `ar_config`, `gtex`/`gdraw`, APIs | ✅ |
| `runtime.c` | Log (logcat + `run.txt`), tiempos, pila temporal del host para reenviar llamadas | ✅ |
| `arena.c` | 4 GiB de espacio virtual (arm64), heap por potencias de dos, handles, UTF-16⇄cp1252 | ✅ |
| `mods.c` | VFS de mods con prioridad, Workshop, rutas `C:\…` → carpetas de Android | ✅ |
| `input.c` | Táctil + 4 mandos, remapeo, short hop, XInput imaginario | ✅ |
| `gfx_gles.c` | GLES3: 4 programas, LRU de páginas `.rvt/.rvz`, shaders del juego, HUD 5×7 | ✅ |
| `hud_font.h` | Fuente 5×7 del HUD | ✅ |
| `audio_sles.c` | Mezclador de 32 voces sobre OpenSL ES (~8 ms de latencia) | ✅ |
| `port_opts.c` | Frame-skip con deuda, 12 efectos quitables, contadores | ✅ |
| `com.h` / `com.c` / `com_tables.c` | D3D11/DXGI nulos: 71 interfaces, 1216 métodos (tablas generadas) | ✅ |
| `imports_kernel32.c` | Tiempo, módulos, consola, heap, errores, TLS | ✅ |
| `imports_files.c` | Archivos POSIX + Find\*, rutas `C:\` | ✅ |
| `imports_user32.c` | Ventana falsa, GDI, registro, carpetas, `wsprintf` | ✅ |
| `imports_threads.c` | Eventos, esperas, CS/SRW (modelo de un hilo) | ✅ |
| `imports_locale.c` | Locale es-ES, fechas, `FileTimeToLocalFileTime` | ✅ |
| `imports_ext.c` | DLL falsas: steam_api, xinput1_3, gmsched, Workshop y **OpenAL** (64 voces) | ✅ |
| `main_jni.c` | JNI, EGL/GLES en su hilo, importación desde almacenamiento, `TRAP` con detalle, `ar_gfx_swap` | ✅ |
| `CMakeLists.txt` | Receta del NDK (incluye el código traducido solo si existe `work/`) | ✅ |

Detalles de diseño que no son obvios:

- **Arena de 32 bits**: `mmap(PROT_NONE)` de 4 GiB y se compromete con `MAP_FIXED` cada zona que el juego
  pide. `P(a)` es una suma; los punteros invitados siguen siendo de 32 bits aunque el proceso sea arm64.
- **Objetos COM y tablas de métodos en la arena** (`ar_heap_alloc`, no `calloc`): el juego guarda y compara
  esos punteros como enteros de 32 bits. Los objetos que ve Java (nada) y los del host (tablas, buffers de
  GL) pueden seguir siendo normales.
- **Present() → `eglSwapBuffers`**: el juego llama a `Present` dentro de su hilo; `com.c` llama a
  `ar_gfx_present()` y a `ar_gfx_swap()`, que es de `main_jni.c` (es el único que tiene el `EGLDisplay`).
  Ahí también se duerme el hilo cuando la Activity pasa a segundo plano.
- **`TRAP`/`UNIMPL` propios**: `dispatch.c` los llama como débiles; `main_jni.c` los define para registrar
  qué importación falta (con `imp_name`) y terminar el hilo sin tumbar la app. La app lo lee con
  `lastErrorNative()`.
- **Sustituciones del motor**: `rt_engine.c`/`port_opts.c` redefinen 21 funciones con el nombre de la
  traducida; en la Vita, `engine_over.sh` renombra la original con objcopy. En Android lo hace
  `over_list.py` al configurar CMake: un `-Df_XXXX=orig_XXXX` solo en el archivo que la define, que es lo
  mismo que `--redefine-syms` sobre ese `.o`. Si falta alguna en el código traducido, la compilación para.
- **Importación sin SAF**: Android 11+ no deja leer `Android/data` de otra app. El Launcher pide
  «Acceso a todos los archivos» y el motor (`importFromStorageNative`) copia a su propia carpeta: exe,
  data.win, audiogroups, DLL de OpenAL, `tex/` y `shdr/`, reanudando lo que ya está entero.

## La app (`android/`)

- `AetherLauncherActivity` — Juego (validación + permisos + importación), Mods (prioridad con flechas),
  Controles, Gráficos, Jugar.
- `RivalsGameActivity` — `SurfaceView` + overlay táctil + menú de pausa con START + ajustes rápidos.
- `RivalsTouchOverlayView` — sticks con puerta octogonal, botones, JSON del diseño.
- `LayoutEditorActivity` — editor a pantalla completa (arrastrar, tamaño, visible, añadir/quitar).
- `GamepadMonitor` — mando físico → `setPad`, auto-ocultado del táctil.
- `GameValidator`, `ModManager`, `ModMeta`, `Prefs`, `NativeBridge` (envoltorio seguro: sin motor, el
  Launcher sigue funcionando y lo dice).

## Pruebas (`python3 tools/android_run/test/run_tests.py`)

1. Compila los 15 módulos de `cpp/` + `tools/imgload.c` con gcc del PC (`-D__ANDROID__`) y las cabeceras de
   mentira de `tools/android_run/mock/`.
2. Enlaza **todos** los módulos como `.so` con los stubs del host (`test/stubs_host.c`, `test/link_app.c`) y
   comprueba que existen las funciones JNI que declara `NativeBridge.java` (25 exportadas).
   Prueba también `over_list.py` sobre un juego de mentira: el renombrado `orig_XXXX` solo afecta al archivo
   que define la función.
3. Ejecuta `test/ar_test.c`: arena, heap, cadenas, `imgload` (PE sintético con una reubicación HIGHLOW),
   VFS y prioridad de mods, rechazo de `..`, Workshop, rutas de guardado, entrada/auto-ocultado, short hop,
   tabla COM, `D3D11CreateDevice`, handles, tiempos y las importaciones del arranque de la CRT
   (`GetStartupInfoW`, `GetCommandLineW`, `MultiByteToWideChar`/`WideCharToMultiByte`, `GetStringTypeW`).

**443 comprobaciones, 0 fallos.**

## Pendiente (honesto)

- Compilar el APK con el NDK de verdad (aquí no hay SDK/NDK ni `javac`) y **probarlo en un móvil**.
- Que `work/engine_over.cmake` y las 21 sustituciones funcionen con el código traducido real: aquí se probó
  con un juego de mentira (las direcciones de las funciones son de la build 18481652).
- `CreateThread` falso → hilo real si el juego lo necesita en partida (hoy solo uno de lógica, como la Vita).
- Canciones `.ogg` fuera de `data.win` (el audio sale de lo que trae `data.win`).
- `armeabi-v7a`: compila, pero sin arena; el límite es la RAM real del teléfono.
- 16 KiB de página: enlace a 16 KiB y `mmap` alineados a la página real (hecho); falta verlo en un
  teléfono Android 15 real, que aquí no hay.
