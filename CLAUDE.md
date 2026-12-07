# Rivals of Aether → PS Vita

Hablar en español. Estado y tareas: `docs/ROADMAP.md` (leerlo primero). Cifras: `docs/VIABILIDAD.md`. Traductor: `docs/TRADUCTOR.md`.

## Separación entre proyectos
- Este proyecto vive **solo** en esta carpeta del repo: `D:\Proyectos\GameMaker\RivalsVita` en la PC de trabajo y `C:\Users\ikari\Documents\RoAVita\RivalsVita` en la de casa. Remoto (desde el 04-12-2026): **https://github.com/Botarguirix/RoAVita**, público por decisión del usuario (rama `main`; en local `master` sigue a `origin/main`). Solo herramientas y documentos: nada del juego ni el C traducido (`work/` está ignorado). No modificar ValdisStoryVita, MomodoraVita ni otros proyectos: de ellos solo se leen documentos y experiencias.
- Lo común entre proyectos va a `_VitaComun` (`D:\Proyectos\_VitaComun` en el trabajo; en casa hay una copia de solo lectura de las guías en `C:\Users\ikari\Documents\RoAVita\_VitaComun`), con las guías en `conocimiento\00_INDICE.md`, **solo añadiendo**: no cambiar lo que escribieron otros proyectos.
- `work/` no viaja con el repo: se regenera con los comandos de `docs/TRADUCTOR.md` § Regenerar work/.
- Herramientas propias en `tools/` (UndertaleModTool CLI copiado en `tools/utmt_cli/`, ignorado por git).

## Vita
- PC de trabajo: 192.168.1.42 (PCH-1101), compartida con Momodora.
- PC de casa (desde el 03-12): **192.168.1.42**. La .41 (PCH-1010) la usa otro proyecto: no tocarla. Agente: `~/wsl-agent-rivals.sh` (configuración `~/vita-agent-config-rivals`, ver `tools/local.env`; hay que apuntarla a la .42).
- En casa la RAM es justa (11,7 GB) y otros proyectos (Touhou) compilan con vitasdk en Windows: antes de compilar en WSL, mirar la RAM libre y los `cc1` en marcha.
- **Una sola sesión de agente a la vez**: antes de nada, `pgrep -af vita_agent.py` en WSL y `system snapshot` (mirar `foreground`). Si otro proyecto la está usando, esperar.

## Android
- La capa nativa esta en `tools/android_run/cpp/` (GLES3, OpenSL ES, D3D11 falso con `com_tables.c`, JNI en `main_jni.c`) y la app en `android/` (Aether Launcher, Java). Documento: `docs/ANDROID.md`. Vista previa de la interfaz: `docs/android_preview/index.html`.
- Probarlo en el PC (sin NDK ni telefono): `python3 tools/android_run/test/run_tests.py` (compila `cpp/` con `-D__ANDROID__` y las cabeceras de mentira de `tools/android_run/mock/`, enlaza todo como `.so` y comprueba los simbolos JNI). Ahora: 428 comprobaciones, 0 fallos, enlace completo ok, sustituciones del motor ok.
- Compilar el APK: `bash tools/android_run/build.sh --datos "<carpeta del juego>"`. El APK con motor lleva codigo traducido: **privado**, nunca se comparte; el `.gitignore` excluye `android/app/build`, `work/` y los recursos generados del icono.
- Nada probado en un movil: no decir que funciona en Android sin verlo en uno. `com_tables.c` se genera con `tools/android_run/gen_com_android.py` a partir de las cabeceras de MinGW-w64 (no se guardan en el repo).

## Reglas del encargo
- Solo la copia legal de Steam (App 383980). Nada del juego (ni el C traducido) en el repositorio ni en un VPK público: todo eso va en `work/`.
- 60 fps fijos; RAM < 381 MiB (DMR), VRAM < 112 MiB, informadas en cada build; audio < 1 ms por frame.
- Relojes 500/222 MHz: los sube el usuario con PSVshell (avisar de calor y desgaste). El juego sí pide él solo el máximo oficial, 444/222 (decisión del usuario, 06-12).
- Logs de rendimiento con [CPU-bound]/[GPU-bound]/[VMEM-bound]/[RAM-bound]/[bandwidth-bound] y la causa.
- Nunca decir "funciona" sin haberlo visto en la Vita; mantener la lista ✅/🖥️/⬜ del roadmap.
- Ruta elegida (30-11): **runtime nativo** (sección 9 del roadmap). El aviso de CPU ya se dio: no repetirlo.
