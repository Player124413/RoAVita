# Rivals of Aether en Android

Port nativo del mismo juego traducido que la Vita (`tools/vita_run/`), pero para Android: **GLES 3** en vez
de vitaGL, **OpenSL ES** en vez de sceAudio, **táctil + XInput** en vez de botones de la Vita, y una app
propia (**Aether Launcher**) para validar el juego, gestionar mods y disenar los controles.

> Vista previa de la interfaz: [`docs/android_preview/index.html`](android_preview/index.html) (un solo
> archivo, se abre en cualquier navegador; simula la app, el editor de controles y la partida con el HUD
> del port).

- **Estado**: capa nativa completa, probada y **enlazada entera** en el PC como `.so` (443 comprobaciones,
  0 fallos; las 25 funciones JNI existen); app de Android escrita y pendiente de compilar con el NDK real;
  **nada probado aun en un movil**.
- **Solo la copia legal de Steam** (App 383980, build 18481652). Nada derivado del juego entra en el
  repositorio ni en un APK publico: el APK que se comparte no lleva motor y la app lo dice.

## Como se reparte el trabajo

| Pieza | Directorio | Que hace |
|---|---|---|
| Capa nativa | `tools/android_run/cpp/` | Windows/D3D11 falsos sobre GLES3, memoria de 32 bits, mods, audio, entrada, JNI |
| App | `android/` | Aether Launcher (Java) + `SurfaceView` del juego + controles tactiles |
| Herramientas | `tools/android_run/*.py`, `build.sh` | Traducir, cortar datos, generar recursos y compilar el APK |
| Pruebas | `tools/android_run/test/` | Compila el port en el PC con cabeceras de mentira y lo ejecuta |
| Mock del NDK | `tools/android_run/mock/` | Solo para compilar en el PC (con el NDK real no se usa) |

## Estado por modulo

| Modulo | Contenido | Estado |
|---|---|---|
| `runtime.c` | log a logcat y `run.txt`, `ar_time_us`, configuracion, pila temporal del host | ✅ PC |
| `arena.c` | arena de 4 GiB (arm64) o punteros reales (v7a), heap por potencias de dos, handles, cp1252 | ✅ PC |
| `mods.c` | VFS de mods con prioridad, `..` rechazado, Workshop, rutas `C:\...` → app | ✅ PC |
| `input.c` | tactil + 4 mandos, remap, short hop, XInput imaginario | ✅ PC |
| `gfx_gles.c` | 4 programas GLSL, LRU de paginas `.rvt/.rvz`, shaders del juego, HUD | ✅ PC (compila) |
| `audio_sles.c` | mezclador de 32 voces PCM16, 48 kHz, 3 buffers de 384 tramas (~8 ms) | ✅ PC (compila) |
| `com.c` + `com_tables.c` | D3D11/DXGI nulos: 71 interfaces, 1216 metodos, dibujo real | ✅ PC |
| `imports_*.c` | kernel32, user32, archivos, hilos, locale, DLL falsas (steam, xinput, Workshop) | ✅ PC |
| `port_opts.c` | frame-skip con deuda de tiempo, 12 efectos, contadores | ✅ PC |
| `main_jni.c` | JNI, EGL en su hilo, pila emulada de 8 MiB, arranque de la CRT | ✅ compila y enlaza |
| `android/` | Launcher, validador, mod manager, editor de controles, monitor de mando | ⬜ sin compilar |

## Que hace el Launcher

- **Juego** — `GameValidator` compara tamano y SHA-256 de `RivalsofAether.exe` y `data.win` con la build
  probada (avisa, pero deja intentarlo, con otra), y `GameFiles` hace el **inventario completo**:

  | Grupo | Ficheros | Sin ellos |
  |---|---|---|
  | Obligatorios | `RivalsofAether.exe`, `data.win` | no arranca (el workflow tambien los exige) |
  | Audio | `audiogroup1.dat`, `audiogroup_default.dat`, `audiogroup2..4.dat` | arranca, pero sin musica y sin muchos efectos |
  | Graficos | `tex/paginas.rvz` (o `.rvt`) y `shdr/*.txt` | arranca, pero con shader basico y sin efectos |

  La pagina Juego ensena que hay y que falta, con tamano total. `tex/` y `shdr/` los genera la pestana
  **Preparar** a partir de `data.win` (ver «Datos»), asi que el ZIP del juego puede traer solo
  exe + data.win + audiogroups.
  **Importar**: Android 11+ no deja que una app lea `Android/data` de otra, asi que el Launcher pide el
  permiso «Acceso a todos los archivos» (el dueno del telefono lo concede en Ajustes) y la copia la hace el
  motor (`importFromStorageNative`), que si es dueno de su carpeta. Copia exe, data.win, audiogroups, las
  DLL de OpenAL, `tex/` y `shdr/`, sin re-copiar lo que ya esta entero (se puede reanudar). Tambien hay
  ruta SAF (selector de carpetas/archivos) y ZIP para lo que el selector si deja ver.
- **Mods** — cada carpeta es un mod; `mod.json` da nombre/autor/descripcion. Prioridad con flechas: es el
  orden de `enabled_mods` que aplica `mods.c` (el primero que trae el archivo gana). Importar una carpeta
  de mod y montar el Workshop (`workshop/content/383980/<id>`).
- **Controles** — tactil on/off, opacidad, ocultar al conectar un mando, y un **editor a pantalla completa**
  (arrastrar, cambiar tamano, ocultar, anadir/quitar controles) que guarda el JSON del diseno.
- **Graficos** — dibujo (60 fps / 1 de 2 / 2 de 3), efectos reducidos, contador, texturas `.rvt/.rvz`,
  16:9 o estirar, filtro nearest/lineal, audio y volumen.
- **Jugar** — lanza el motor. Con mando: `START` abre la pausa (seguir, ajustes rapidos, editar controles,
  salir). El mando y el tactil se pueden mezclar en caliente.
- **Idioma** — castellano, ingles y ruso, sin reiniciar la app:

  | Fichero | Idioma | Nota |
  |---|---|---|
  | `android/app/src/main/res/values/strings.xml` | castellano | idioma **base** del proyecto |
  | `android/app/src/main/res/values-en/strings.xml` | ingles | mismas claves y mismos `%1$d` |
  | `android/app/src/main/res/values-ru/strings.xml` | ruso | mismas claves y mismos `%1$d` |

  `LocaleHelper` guarda la eleccion en `Prefs` (`language`: `es`/`en`/`ru`/vacío = sistema) y la aplica en
  `attachBaseContext` de las tres pantallas (Launcher, editor de controles y partida), asi que el texto
  cambia al momento. `res/xml/locales_config.xml` + `android:localeConfig` hacen que el selector de idioma
  del propio Android (Ajustes > Apps > Aether Launcher > Idioma) ofrezca los mismos tres.

  Reglas al anadir texto: **nada de literales en el Java**, todo en `R.string.*`; una cadena nueva va en los
  tres ficheros; si lleva argumentos, los tres usan el mismo `%n$tipo` y un `%` literal se escribe `%%`
  (`getString` lanza `UnknownFormatConversionException` si no). `run_tests.py` comprueba esto.

## Anatomia del motor en Android

```
SurfaceView ──setSurface──► main_jni.c ──ANativeWindow_fromSurface──► EGL (hilo del juego)
                                │
                                ├─ ar_arena_init(): 4 GiB PROT_NONE (arm64); P(a)=base+a
                                ├─ imgload.c: imagen del .exe reubicada (sin .text: su hueco es heap)
                                ├─ imp_init(): IAT ficticia -> imports_*.c
                                ├─ pila emulada de 8 MiB en la arena; fs:[4]/[8]; fs:[0x18]
                                └─ dispatch(entry)(): punto de entrada de la CRT traducida
```

- **arm64-v8a (64 bits)**: es la ABI principal. El juego es x86 de 32 bits, asi que sus punteros viven
  dentro de una **arena de 4 GiB** reservada con `mmap`; `P(a)` es una suma y el proceso sigue siendo de
  64 bits. 4 GiB de espacio virtual, RAM real solo lo que el juego toca (se compromete al pedir).
  Funciona igual en telefono de 4, 16 o 64 KiB de pagina (ver abajo).
- **armeabi-v7a (32 bits)**: los punteros del juego ya son reales; solo se sustituye el heap. Es la
  variante para telefonos viejos o con poca RAM, no la principal.
- **D3D11**: el juego cree tener un dispositivo con 71 interfaces; cada metodo es una entrada de la tabla
  `com_methods[]` que genera `gen_com_android.py` a partir de las cabeceras de MinGW-w64. `Present()` hace
  `eglSwapBuffers`.
- **Hilos**: la app tiene su hilo de interfaz, el de entrada y **un** hilo de juego que tambien dibuja; el
  contexto EGL es suyo. Es el mismo modelo de un solo hilo que ya usa la version de la Vita.
- **Motor sustituido**: `rt_engine.c` y `port_opts.c` redefinen 21 funciones calientes (colisiones, siluetas
  de sprites, `CDS_Map::Find`, el paso del bucle principal) con el mismo nombre `f_XXXX` que las traducidas.
  En la Vita, `engine_over.sh` renombra la original a `orig_XXXX` con objcopy sobre su `.o`. En Android no hay
  objcopy en el camino de CMake: `tools/android_run/over_list.py` busca quien define cada `f_XXXX` en
  `work/` y deja `work/engine_over.cmake` con un `-Df_XXXX=orig_XXXX` **solo para ese archivo**, que es
  exactamente lo que hace `--redefine-syms` sobre ese objeto. Si al juego le falta alguna, la compilacion
  para (igual que `engine_over.sh`). `build.sh` lo ejecuta ya al terminar de traducir, y CMake lo repite al
  configurar (asi tambien funciona abriendo `android/` con Android Studio).
- **Audio**: el juego carga `OpenAL32.dll` en tiempo de ejecucion; `imports_ext.c` responde a
  `alGenSources/alSourcei/alBufferData/alSourcePlay/...` con 64 voces y `audio_sles.c` las mezcla sobre
  OpenSL ES (3 buffers de 384 tramas, ~8 ms). Sin OpenAL real: si falta algo, suena el silencio y el juego
  sigue, en vez de pararse.

## Datos: los prepara el Launcher en el telefono

El APK es **solo motor + Launcher**: no lleva nada del juego y se compila una vez. Lo que el motor necesita
de `data.win` lo saca el propio Launcher al importar el juego (pestana **Preparar**), sin PC ni recompilar:

| Salida | De donde sale | Tamanio |
|---|---|---|
| `tex/paginas.rvz` | paginas PNG de `data.win` -> 8 bits con paleta + LZ4 | ~16 MiB |
| `shdr/<huella>.txt` | GLSL ES y uniformes RDEF de `data.win` | ~1 MiB |

`data.win` **no se recorta**: `datacut.py` era para la memoria de la Vita y en Android el motor lee el
original entero desde la carpeta del juego. `TexturePrep.java` es el equivalente en Java de
`texconv.py`/`texpack.py`/`shdrconv.py`; el `.rvt`/`.rvz` y el `.txt` son byte a byte el mismo formato que
lee `gfx_gles.c`, y el LZ4 propio esta probado contra su decodificador. Si faltan `tex/` o `shdr/`, el boton
Jugar manda a **Preparar**: sin ellos el motor arranca con shader basico y sin efectos.

## Compilar el APK de verdad en GitHub (con tu juego)

`.github/workflows/apk-real.yml` traduce el motor y compila el APK **con tus ficheros** en una máquina de
GitHub: subes el ZIP a Drive/Dropbox/Yandex, lanzas el workflow a mano con el **enlace** y en 1-2 h tienes
el APK en *Artifacts*. El juego no se sube al repositorio. Guía: **[ANDROID_REAL.md](ANDROID_REAL.md)**.

```bash
python3 tools/android_run/prep_zip.py "/ruta/a/Rivals of Aether"   # crea el ZIP y te dice qué hacer
# luego: Actions -> "APK real con tu juego" -> Run workflow -> pega el enlace
```

## Compilar sin tener el juego (GitHub Actions)

`.github/workflows/apk.yml` compila el APK **sin el código del juego**: los 16 módulos nativos se enlazan con
stubs, y la app arranca como Launcher diciendo «el APK no trae el motor». Se dispara en cada push a
`android/**` o `tools/android_run/**`, en cada pull request, o a mano (`workflow_dispatch`). Deja el APK en
*Artifacts* como `aether-launcher-stubs`.

Dos trabajos:

| Trabajo | Qué hace | Qué demuestra |
|---|---|---|
| `apk-stubs` | Compila el APK real (igual que tú, con `work/` vacío) y guarda el APK | Que el proyecto Gradle + CMake + NDK compilan y que el Launcher arranca sin motor |
| `apk-motor` | `fake_work.py` genera el `work/` de mentira y compila **con motor** | Que `over_list.py`, las 21 sustituciones y el enlace completo del motor funcionan |

`apk-motor` es el importante: recorre **el mismo camino** que tu compilación con `--datos`, pero con un
`work/` falso. Si un día se rompe el renombrado `orig_XXXX`, ahí se ve, no cuando llevas una hora traduciendo.

El `work/` de mentira (`tools/android_run/fake_work.py`) no lleva código del juego: crea `dispatch.c`
(con `dispatch_override`, `g_dispatch_miss`, `imp_name`/`imp_init` vacíos) y las funciones que el port
pide por nombre, leídas de los propios ficheros del port:

- las 21 `f_XXXX` que sustituye `rt_engine.c`/`port_opts_engine.c` (las que renombra `over_list.py`);
- las `f_XXXX` que `rt_engine.c`, `rt_text.c`, `rt_native.c` y `port_opts_engine.c` declaran como externas
  (salen 33), sin las que sólo existen en la versión de Vita (`#ifdef __vita__`);
- las 43 `rt_XXXX` de la capa nativa (`x86c.NATIVE`).

Las externas van a un fichero aparte (`t00002_ext.c`) porque `t00001.c` se compila con
`-Df_XXXX=orig_XXXX`: si compartieran archivo, la copia "original" y la externa chocarían.

Detalles que el workflow resuelve y que es fácil olvidar:

- **Gradle**: `ubuntu-latest` no lo trae. `tools/android_run/env_gradle.sh` genera el wrapper (o baja el
  distributivo de `gradle-wrapper.properties`) y deja `gradlew` ejecutable.
- **NDK**: `ndkVersion` está fijado en `app/build.gradle` (27.0.12077973); AGP lo busca en
  `$ANDROID_HOME/ndk`.
- **16 KiB**: después de compilar se abre el APK y se comprueba con `readelf` que cada `.so` esté alineado a
  16 KiB (lo exige Android 15+). El flag `-Wl,-z,max-page-size=16384` va como `LINK_OPTIONS` del target:
  `add_link_options()` sólo afecta a los targets creados **después**, y puesto detrás de `add_library()` el
  `.so` salía a 4 KiB.
- **Diagnóstico**: los pasos que pueden fallar publican la causa con `::error title=...` (Gradle,
  `sdkmanager`, la compilación, los símbolos, la comprobación del APK). Los logs del runner a veces no se
  pueden leer, pero las anotaciones del run sí.
- **Icono**: el workflow corre `run_tests.py`, que falla si el manifest apunta a un `@mipmap` que no existe.

## Compilar

Requiere SDK + NDK (r26+), JDK 17, gradle, python3 con numpy y Pillow, y **tu** copia de Steam.

```bash
# solo la app (sin motor): para tocar la interfaz
bash tools/android_run/build.sh

# app + motor + datos, todo privado en work/
bash tools/android_run/build.sh --datos "/ruta/a/Rivals of Aether"
adb install -r android/app/build/outputs/apk/debug/app-debug.apk
```

El primer paso tarda: traduce el `.exe` entero (`tools/x86all.py`, como en la Vita) y compila ~1 GB de C
para una o dos ABIs. Al terminar la traduccion comprueba las sustituciones del motor (`over_list.py`):
21 funciones de `rt_engine.c` y `port_opts.c` tienen que tener su original en el codigo traducido.

### Cuanto tarda, y por que

Medido en el CI con el juego real: el paso de compilar eran **4692 s (1 h 18 min)**. El desglose y los
arreglos (cada uno es una causa, no una suposicion):

| Que pasaba | Coste | Arreglo |
|---|---|---|
| El codigo traducido se compilaba con `-O2` | 6.09 s por fichero de 1 MiB; 4 h de CPU | `-O1`: 3.78 s, objeto del mismo tamano (`CMakeLists.txt`) |
| `-O2` en `cFlags` de Gradle se sumaba al `-O1` de CMake (gana el ultimo) | deshacia el arreglo | quitado de `build.gradle`: el nivel se decide solo en CMake |
| `CCACHE_DIR: ~/.ccache` en Actions: `~` NO se expande | el cache nunca acertaba | ruta absoluta (`${{ github.workspace }}/.ccache`) |
| La traduccion del exe se rehacia en cada run | ~8 min | cache de `work/` con clave = sha1 del exe |
| `build.sh` no usaba ccache y mataba el demonio de Gradle | la compilacion local nunca aprovechaba nada | ccache + demonio vivo + compilar por capas |
| Los objetos de CMake (`.cxx`) no se guardaban | ninja arrancaba de cero | `.cxx` al cache de Actions |

Numeros: **primera** compilacion ~38 min (antes 78); **siguientes**, si no cambia nada, ~2-3 min (todo sale
de ccache y del `.cxx`, solo se enlaza y se empaqueta); si tocas solo la capa del port, ~1 min (el juego
sale de la cache porque se compila en una ola anterior). La traduccion del exe ya no se repite mientras el
`RivalsofAether.exe` sea el mismo (se compara su sha1, no la fecha).

### Si el juego se queda en negro o se cierra

El motor escribe todo lo que hace en `save/run.txt` y en logcat (`RivalsAndroid`). Desde la app:

- **pestana Jugar -> "Copiar log"**: copia al portapapeles el estado, `run.txt` y logcat filtrado.
- si el motor muere nada mas arrancar, sale un dialogo con el motivo (`TRAP`, instruccion x86 sin
  traducir, sin memoria para la imagen, EGL...) y botones **Copiar** / **Enviar**.
- si se cae el codigo Java, `AetherApp` deja `save/crash.txt` y al abrir la app se ofrece copiarlo.

Ese texto es lo que hace falta para diagnosticar: mandalo entero.

### Actualizar sin desinstalar

`versionCode` crece solo (minutos desde 2025) y el CI le pasa el numero de ejecucion, asi que un APK
nuevo se instala **encima** del anterior conservando partidas, datos importados y ajustes. Android solo
lo rechaza si cambia la firma: con `-PstoreFile=turelease.jks -PstorePassword=... -PkeyAlias=...
-PkeyPassword=...` se firma siempre con la misma clave y se puede actualizar desde cualquier maquina.

## Probar sin telefono

```bash
python3 tools/android_run/test/run_tests.py
```

1. Compila los 15 modulos de `cpp/` con gcc del PC (`-D__ANDROID__`) y las cabeceras de mentira de
   `tools/android_run/mock/`.
2. **Enlaza todos los modulos** como `.so` (sin el codigo del juego, con `test/stubs_host.c` y
   `test/link_app.c`) y comprueba que existen las funciones JNI que declara `NativeBridge.java`: asi un
   desajuste entre Java y C se ve aqui, no en el movil.
3. Ejecuta `test/ar_test.c`: arena, heap, cadenas, `imgload`, VFS y prioridad de mods, Workshop, entrada y
   short hop, tabla COM y `D3D11CreateDevice` (**443 comprobaciones**).
4. Prueba `over_list.py` con un juego de mentira y verifica que el renombrado a `orig_XXXX` solo toca el
   archivo de la funcion (las llamadas desde otros archivos siguen yendo al port).

## Limites conocidos

- **Sin probar en hardware.** Hasta que se pruebe en un movil, el estado real es "compila y pasa las
  pruebas del PC". Los fps, el calor y el consumo no se pueden estimar de aqui.
- **Un hilo de logica.** Como la Vita: si algun mod usa hilos de verdad, solo puede haber uno ejecutando
  codigo del juego.
- **Builds fijas.** Las direcciones del codigo traducido son las de la build 18481652. Otra build avisa y
  casi seguro falla.
- **Paginas de 16 KiB (Android 15+)**: el `.so` se enlaza con `-Wl,-z,max-page-size=16384` y todos sus
  `LOAD` quedan alineados a 16 KiB (lo comprueba `run_tests.py` con `readelf`); ademas los `mmap` de la
  arena se alinean a la pagina real (`ar_arena_page()`, 64 KiB como minimo, que es multiplo de 4/16/64).
  Cuesta ~7 % de tamano del `.so`. Sin esto, un telefono con pagina de 16 KiB no carga la libreria.
- **Sin online ni Workshop de verdad**: el Workshop se monta como carpeta local; el online queda fuera, como
  en la Vita.
- **armeabi-v7a** compila, pero la arena no existe alli: el limite es la RAM real del telefono.
