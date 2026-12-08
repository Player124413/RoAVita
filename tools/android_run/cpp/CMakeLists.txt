# Requisitos del port de Android: un solo NDK, sin dependencias externas.
# Todo lo que deriva del juego (codigo, paginas de textura, shaders convertidos) vive en work/ y no entra
# en el APK publico: el usuario copia su copia legal de Steam con tools/android_run/build.sh --datos.
cmake_minimum_required(VERSION 3.18)
project(rivals_android C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# NIVELES DE OPTIMIZACION (el tiempo de compilar sale casi todo de aqui):
#  - capa del port: -O2 (son ~25 ficheros a mano; ahi importa la calidad).
#  - codigo traducido del juego: -O1. Son ~1200 ficheros de 1 MiB y es el 60 % del tiempo total.
#    Medido en un fichero realista de 2.9 MiB: -O2 tarda 6.09 s, -O1 3.78 s (objeto del mismo tamano:
#    1.2 MiB). Con -O2 la compilacion eran ~1 h; con -O1 son ~35 min, y con ccache ~2-3 min despues.
# No hay -O global: cada grupo de ficheros lleva el suyo, asi no dependemos del orden de los flags.
add_compile_options(-ffast-math -fno-strict-aliasing -w -D__ANDROID__)
if (CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    add_compile_options(-march=armv8-a)
elseif (CMAKE_ANDROID_ARCH_ABI STREQUAL "armeabi-v7a")
    add_compile_options(-march=armv7-a -mfpu=neon -mfloat-abi=softfp)
endif()

# el codigo traducido solo entra si existe: asi `gradle assembleDebug` sin work/ sigue funcionando
# Este CMakeLists vive en <repo>/tools/android_run/cpp: la raiz del repo queda a TRES niveles
# (cpp -> android_run -> tools -> repo). Con dos se apuntaba a <repo>/tools/work, que no existe.
get_filename_component(RIVALS_REPO "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
if (NOT RIVALS_GAME_DIR)
    set(RIVALS_GAME_DIR "${RIVALS_REPO}/work")
endif()
# siempre normalizada: build.gradle la pasa con new File(rootDir,"../work").absolutePath, que deja el ".."
# dentro. over_list.py escribe rutas ya resueltas y set_source_files_properties compara el texto tal cual.
get_filename_component(RIVALS_GAME_DIR "${RIVALS_GAME_DIR}" ABSOLUTE)
# REALPATH: deja la ruta canonica (sin ".." ni enlaces). La ruta de los .c traducidos entra en los
# objetos (ccache guarda -I y #line), asi que tiene que ser lo mas estable posible entre compilaciones.
get_filename_component(RIVALS_GAME_DIR "${RIVALS_GAME_DIR}" REALPATH)
set(GAME_SRC)
# RIVALS_ENGINE_SRC: ficheros que definen f_XXXX de funciones del juego (las sustituyen). Solo con juego.
# Sin juego entran RIVALS_ENGINE_STUBS (simbolos vacios) y RIVALS_RT_SRC queda vacio.
set(RIVALS_ENGINE_SRC)
set(RIVALS_ENGINE_STUBS ${CMAKE_CURRENT_SOURCE_DIR}/engine_stubs.c)
set(RIVALS_RT_SRC)
if (EXISTS "${RIVALS_GAME_DIR}/dispatch.c")
    # CONFIGURE_DEPENDS: si build.sh genera mas trozos, la siguiente compilacion los coge sin tocar nada
    file(GLOB GAME_C CONFIGURE_DEPENDS "${RIVALS_GAME_DIR}/*.c")   # dispatch.c y los trozos tNNNN.c / kNNNNN.c
    list(FILTER GAME_C EXCLUDE REGEX "/dispatch\\.c$")
    set(GAME_SRC "${RIVALS_GAME_DIR}/dispatch.c" ${GAME_C})
    # rt_engine.c y port_opts.c sustituyen funciones traducidas: solo con el juego
    set(RIVALS_ENGINE_SRC ${CMAKE_CURRENT_SOURCE_DIR}/port_opts_engine.c ${RIVALS_REPO}/tools/rt_engine.c)
    set(RIVALS_RT_SRC ${RIVALS_REPO}/tools/rt_native.c ${RIVALS_REPO}/tools/rt_text.c)
    # dispatch_override() y g_dispatch_miss los define el dispatch.c generado: no repetirlos
    set(RIVALS_ENGINE_STUBS)
    # port_opts.c define ar_opt_init() solo si esta macro no esta puesta (la version con enganches)
    set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/port_opts.c PROPERTIES COMPILE_DEFINITIONS __ANDROID_ENGINE__)
    message(STATUS "motor con el juego: ${RIVALS_GAME_DIR} (${GAME_C} trozos)")
else()
    message(WARNING "sin ${RIVALS_GAME_DIR}/dispatch.c: el APK se compila SIN motor (solo Launcher)")
endif()
if(CMAKE_C_COMPILER_LAUNCHER)
    message(STATUS "ccache: ${CMAKE_C_COMPILER_LAUNCHER} (solo se recompila lo que cambia)")
endif()

# --- funciones del motor sustituidas (equivale a tools/engine_over.sh con objcopy en la Vita) ---
# rt_engine.c y port_opts.c definen f_XXXX con el nombre de una funcion traducida. La del juego se renombra a
# orig_XXXX SOLO en el archivo que la define (un -D por archivo: mismo efecto que --redefine-syms sobre ese .o),
# y las llamadas desde otros archivos siguen yendo a la version del port, igual que en la Vita.
# over_list.py deja engine_over.cmake con esos set_source_files_properties.
if(GAME_C)
    # -O1 solo al codigo traducido (y a los trozos k#####): ver el comentario de add_compile_options
    set_source_files_properties(${GAME_SRC} PROPERTIES COMPILE_OPTIONS "-O1")
    # python3 en Linux/macOS; en Windows el lanzador suele ser python o py -3
    if(NOT RIVALS_PYTHON)
        set(RIVALS_PYTHON python3)
        execute_process(COMMAND ${RIVALS_PYTHON} --version RESULT_VARIABLE _py_rc OUTPUT_QUIET ERROR_QUIET)
        if(NOT _py_rc EQUAL 0)
            execute_process(COMMAND python --version RESULT_VARIABLE _py_rc OUTPUT_QUIET ERROR_QUIET)
            if(_py_rc EQUAL 0)
                set(RIVALS_PYTHON python)
            else()
                execute_process(COMMAND py -3 --version RESULT_VARIABLE _py_rc OUTPUT_QUIET ERROR_QUIET)
                if(_py_rc EQUAL 0)
                    set(RIVALS_PYTHON py -3)
                else()
                    message(FATAL_ERROR "falta python3 (lo usa over_list.py para las sustituciones del motor)")
                endif()
            endif()
        endif()
    endif()
    execute_process(COMMAND ${RIVALS_PYTHON} "${CMAKE_CURRENT_SOURCE_DIR}/../over_list.py"
                    "${CMAKE_CURRENT_SOURCE_DIR}/../.." "${CMAKE_CURRENT_SOURCE_DIR}" "${RIVALS_GAME_DIR}"
                    RESULT_VARIABLE _over_rc OUTPUT_VARIABLE _over_out ERROR_VARIABLE _over_err)
    if(NOT _over_rc EQUAL 0)
        message(FATAL_ERROR "over_list.py: ${_over_err}")
    endif()
    message(STATUS "${_over_out}")
    include("${RIVALS_GAME_DIR}/engine_over.cmake")
    # se empareja por nombre de archivo, no por ruta: Gradle pasa ../work sin normalizar y Python otra forma
    foreach(_g ${GAME_C})
        get_filename_component(_gb "${_g}" NAME_WE)
        if(DEFINED RIVALS_OVER_${_gb})
            set_source_files_properties("${_g}" PROPERTIES COMPILE_DEFINITIONS "${RIVALS_OVER_${_gb}}")
        endif()
    endforeach()
endif()

# capa del port (este directorio) + lo compartido con el arnes de PC y la Vita (tools/)
set(RIVALS_PORT_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/runtime.c
    ${CMAKE_CURRENT_SOURCE_DIR}/arena.c
    ${CMAKE_CURRENT_SOURCE_DIR}/mods.c
    ${CMAKE_CURRENT_SOURCE_DIR}/input.c
    ${CMAKE_CURRENT_SOURCE_DIR}/port_opts.c
    ${RIVALS_ENGINE_SRC}
    ${RIVALS_ENGINE_STUBS}
    ${CMAKE_CURRENT_SOURCE_DIR}/com.c
    ${CMAKE_CURRENT_SOURCE_DIR}/com_tables.c
    ${CMAKE_CURRENT_SOURCE_DIR}/gfx_gles.c
    ${CMAKE_CURRENT_SOURCE_DIR}/audio_sles.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_kernel32.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_files.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_user32.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_threads.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_locale.c
    ${CMAKE_CURRENT_SOURCE_DIR}/imports_ext.c
    ${CMAKE_CURRENT_SOURCE_DIR}/main_jni.c
    # rt_native.c y rt_text.c sustituyen funciones del juego: sin work/ entran las vacias de
    # engine_stubs.c (si no, no enlaza).
    ${CMAKE_CURRENT_SOURCE_DIR}/../../imgload.c
    ${RIVALS_RT_SRC})
set_source_files_properties(${RIVALS_PORT_SRC} PROPERTIES COMPILE_OPTIONS "-O2")

add_library(rivals SHARED
    ${RIVALS_PORT_SRC}
    # generado por build.sh a partir de la copia del usuario: codigo traducido + tabla dispatch()
    # (sin work/ solo se compila el Launcher). Va con -O1 (ver if(GAME_C))
    ${GAME_SRC})
# RIVALS_GAME_DIR la fija build.sh: <work>/ del usuario (dispatch.c y los trozos del juego ya generados).
# Por defecto, ../../work junto a tools/ (asi lo deja tools/android_run/build.sh).
target_include_directories(rivals PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../.. ${RIVALS_GAME_DIR})
# 16 KiB de pagina: desde Android 15 hay dispositivos arm64 con 16 KiB y el .so tiene que estar alineado a
# 16 KiB o el cargador lo rechaza. OJO: add_link_options() solo afecta a los targets creados DESPUES;
# se pone sobre el target para que no dependa del orden.
set_target_properties(rivals PROPERTIES LINK_OPTIONS "-Wl,-z,max-page-size=16384")
target_link_libraries(rivals log android EGL GLESv3 OpenSLES m)
