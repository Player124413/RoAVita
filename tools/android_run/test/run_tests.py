#!/usr/bin/env python3
"""Pruebas del port de Android en el PC, sin NDK ni telefono.

Recrea las cabeceras de mentira del NDK en tools/android_run/mock/ (GLES3, EGL, OpenSLES, android/log,
jni, ANativeWindow), compila todos los modulos del port con gcc del host (-D__ANDROID__) y ejecuta
tools/android_run/test/ar_test.c: arena de 4 GiB, heap, cadenas cp1252, VFS de mods y prioridad,
Workshop, entrada (tactil/mando y auto-ocultado), tabla COM y D3D11CreateDevice.

Uso: python3 tools/android_run/test/run_tests.py [-q]     (desde la raiz del repo)
"""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
RUN = os.path.dirname(HERE)                 # tools/android_run
REPO = os.path.dirname(os.path.dirname(RUN))
MOCK = os.path.join(RUN, "mock")
CPP = os.path.join(RUN, "cpp")
CC = os.environ.get("CC", "cc")

def check_mocks():
    """Las cabeceras de mentira se guardan en tools/android_run/mock (ver su README)."""
    need = ["jni.h", "android/log.h", "android/native_window.h", "android/native_window_jni.h",
            "EGL/egl.h", "GLES3/gl3.h", "SLES/OpenSLES.h"]
    missing = [n for n in need if not os.path.isfile(os.path.join(MOCK, n))]
    if missing:
        sys.exit("faltan cabeceras en tools/android_run/mock: " + ", ".join(missing))


def link_app(out):
    """Enlaza todos los modulos + stubs (sin codigo del juego) como una .so de Android en el PC y comprueba
    que existen los simbolos JNI que declara NativeBridge.java."""
    stubs = os.path.join(HERE, "stubs_host.c")
    srcs = [os.path.join(CPP, f) for f in sorted(os.listdir(CPP)) if f.endswith(".c")]
    srcs += [os.path.join(REPO, "tools", f) for f in ("imgload.c", "rt_native.c", "rt_text.c", "rt_engine.c")]
    so = os.path.join(out, "librivals_test.so")
    # -Wl,-z,max-page-size=16384 igual que en CMakeLists.txt: el .so real tiene que salir a 16 KiB
    cmd = [CC, "-O2", "-w", "-D__ANDROID__", "-shared", "-fPIC", "-Wl,-z,max-page-size=16384",
           # el ensayo enlaza el motor de verdad (port_opts_engine.c, rt_text.c): port_opts.c con enganches
           # y engine_stubs.c fuera (su contenido va tras #ifndef __ANDROID_ENGINE__)
           "-D__ANDROID_ENGINE__",
           "-I", os.path.join(REPO, "tools"),
           "-I", CPP, "-I", MOCK, os.path.join(HERE, "link_app.c"), stubs] + srcs + ["-o", so, "-lpthread", "-lm"]
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit("fallo al enlazar la app")
    java = open(os.path.join(REPO, "android", "app", "src", "main", "java", "com", "roa", "android", "NativeBridge.java")).read()
    import re
    natives = {n for n in re.findall(r"native\s+\w+\s+(\w+)\s*\(", java) if n.endswith("Native")}
    syms = subprocess.check_output(["nm", "-D", "--defined-only", so]).decode()
    have = set(re.findall(r"Java_com_roa_android_NativeBridge_(\w+)", syms))
    # los metodos de la vista/actividad tambien: solo se comprueba el puente nativo
    missing = sorted(natives - have)
    if missing:
        sys.exit("faltan en C: " + ", ".join(missing))
    # 16 KiB de pagina (Android 15+ en arm64): todos los LOAD tienen que estar alineados a 0x4000.
    # readelf viene con binutils: si no esta (algun runner minimo), se avisa y se sigue.
    if not shutil.which("readelf"):
        print("readelf no esta: no se comprueba la alineacion de 16 KiB")
        bad = []
        return
    bad = []
    for line in subprocess.check_output(["readelf", "-lW", so]).decode().splitlines():
        if line.strip().startswith("LOAD"):
            a = line.split()[-1]
            if int(a, 16) < 0x4000:
                bad.append(a)
    if bad:
        sys.exit("el .so no esta alineado a 16 KiB (LOAD " + ", ".join(bad) + "): falla en Android 15+")
    print(f"enlace de la app: ok ({len(have)} funciones JNI, {len(natives)} declaradas en NativeBridge.java)")


def over_list(out):
    """over_list.py (sustituciones del motor, lo que en la Vita hace engine_over.sh) sobre un juego de mentira:
    comprueba el fragmento de CMake y que con esos -D la funcion del juego queda como orig_XXXX y las llamadas
    internas se van con ella, mientras que desde otro archivo f_XXXX sigue siendo la del port."""
    game = os.path.join(out, "over_game")
    os.makedirs(game, exist_ok=True)
    for f in os.listdir(game):
        os.remove(os.path.join(game, f))
    with open(os.path.join(game, "t00001.c"), "w") as fo:
        fo.write('#include "x86rt.h"\n\n/*FN*/\n'
                 'uint64_t f_5553410(uint32_t esp, uint32_t ecx, uint32_t edx) {\n'
                 '  return f_55576c0(esp, ecx, edx) + 7u;\n}\n\n/*FN*/\n'
                 'uint64_t f_46c8250(uint32_t esp, uint32_t ecx, uint32_t edx) { return 2u; }\n')
    with open(os.path.join(game, "dispatch.c"), "w") as fo:
        fo.write('#include "x86rt.h"\n')
    r = subprocess.run([sys.executable, os.path.join(RUN, "over_list.py"),
                        os.path.join(REPO, "tools"), CPP, game], capture_output=True, text=True)
    frag = os.path.join(game, "engine_over.cmake")
    txt = open(frag).read() if os.path.isfile(frag) else ""
    # variables por nombre de archivo (asi CMake no depende de como normalice la ruta de work/)
    if 'set(RIVALS_OVER_t00001 "f_5553410=orig_5553410")' not in txt:
        sys.exit("over_list: no renombra f_5553410\n" + r.stdout + r.stderr)
    if "f_46c8250=orig_46c8250" in txt:
        sys.exit("over_list: los efectos que envuelve port_opts_engine.c no se renombran")
    if any(os.sep in l for l in txt.splitlines() if l.startswith("set(")):
        sys.exit("over_list: el fragmento lleva rutas (deberia ir por nombre de archivo)")
    if not r.returncode:  # con el juego de mentira faltan las demas: tiene que protestar
        sys.exit("over_list: no avisa de las funciones que no estan en el juego")
    obj = os.path.join(out, "over_t00001.o")
    cmd = [CC, "-c", "-O2", "-w", "-D__ANDROID__", "-I", os.path.join(REPO, "tools"), "-I", CPP,
           "-Df_5553410=orig_5553410", "-Df_46c8250=orig_46c8250", os.path.join(game, "t00001.c"), "-o", obj]
    if subprocess.run(cmd).returncode:
        sys.exit("over_list: el codigo traducido no compila con el renombrado")
    have = subprocess.check_output(["nm", "--defined-only", obj]).decode()
    if "orig_5553410" not in have or "orig_46c8250" not in have or " T f_" in have:
        sys.exit("over_list: los simbolos del juego no quedaron como orig_XXXX")
    # el parser de over_list.py tiene que ver exactamente las f_XXXX que define el port en Android (nm)
    import importlib.util
    spec = importlib.util.spec_from_file_location("over_list", os.path.join(RUN, "over_list.py"))
    ov = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(ov)
    seen = ov.engine_names(os.path.join(REPO, "tools"), CPP)
    real = set()
    for src in ("rt_engine.c", os.path.join(CPP, "port_opts_engine.c")):
        o = os.path.join(out, os.path.basename(src) + ".o")
        c = [CC, "-c", "-O2", "-w", "-D__ANDROID__", "-I", os.path.join(REPO, "tools"), "-I", CPP,
             os.path.join(REPO, "tools", src) if "/" not in src else src, "-o", o]
        if subprocess.run(c).returncode:
            sys.exit("over_list: no compila " + src)
        for line in subprocess.check_output(["nm", "--defined-only", o]).decode().splitlines():
            sym = line.split()[-1]
            # f_XXXX: los hay de 6 digitos (f_408ed0, scripts de GML); antes se colaban solo los de 7+
            # por un len(sym) > 8 y el parser parecia equivocado
            if sym.startswith("f_") and len(sym) > 2 + 5:
                real.add(sym[2:])
    if seen != real:
        sys.exit(f"over_list: el parser y nm no coinciden: sobran {sorted(seen - real)}, faltan {sorted(real - seen)}")
    print(f"sustituciones del motor: ok ({len(real)} funciones, renombrado por archivo como engine_over.sh)")


def fake_work(out):
    """fake_work.py + over_list.py: es lo que usan el workflow (sin la copia del juego) y el ensayo de enlace
    con motor. Comprueba el dispatch.c minimo y que el fragmento de CMake sale con una sustitucion por
    cada f_XXXX que define el port (25 hoy: si se anade una a rt_engine.c, esto lo nota)."""
    game = os.path.join(out, "fake_work")
    if os.path.isdir(game):
        shutil.rmtree(game)
    r = subprocess.run([sys.executable, os.path.join(RUN, "fake_work.py"), game],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit("fake_work.py fallo:\n" + r.stdout + r.stderr)
    disp = os.path.join(game, "dispatch.c")
    if not os.path.isfile(disp):
        sys.exit("fake_work: no creo dispatch.c")
    txt = open(disp).read()
    # dispatch_miss la aporta com.c: si la definiera aqui, el enlace real fallaria por duplicado
    if "uint64_t dispatch_miss(uint32_t e" in txt or "dispatch_miss(uint32_t e, uint32_t c" in txt:
        sys.exit("fake_work: dispatch.c define dispatch_miss (ya existe fuerte en com.c)")
    if "xfn dispatch(" not in txt:
        sys.exit("fake_work: dispatch.c no define dispatch()")
    r = subprocess.run([sys.executable, os.path.join(RUN, "over_list.py"),
                        os.path.join(REPO, "tools"), CPP, game], capture_output=True, text=True)
    if r.returncode:
        sys.exit("fake_work: over_list.py fallo:\n" + r.stdout + r.stderr)
    frag = open(os.path.join(game, "engine_over.cmake")).read()
    # tantas sustituciones como f_XXXX define el port (no un numero fijo: crece con rt_engine.c)
    import importlib.util as _iu
    _sp = _iu.spec_from_file_location("over_list", os.path.join(RUN, "over_list.py"))
    _ov = _iu.module_from_spec(_sp)
    _sp.loader.exec_module(_ov)
    esperadas = len(_ov.engine_names(os.path.join(REPO, "tools"), CPP))
    if frag.count("=orig_") != esperadas:
        sys.exit(f"fake_work: el fragmento esperaba {esperadas} sustituciones, hay {frag.count('=orig_')}")
    print(f"fake_work: ok (dispatch.c minimo + {esperadas} sustituciones, listo para el ensayo de enlace)")
    # --contar: lo usa el workflow de simbolos; tiene que coincidir con lo que se acaba de contar
    r = subprocess.run([sys.executable, os.path.join(RUN, "over_list.py"), "--contar"],
                       capture_output=True, text=True)
    if r.returncode or r.stdout.strip() != str(esperadas):
        sys.exit(f"over_list.py --contar da {r.stdout.strip()!r} y se esperaban {esperadas}")


def workflow(out):
    """El workflow de GitHub Actions se equivoca facil: un YAML invalido, una ruta de CMake mal, un .jar que
    no existe... Aqui solo lo que se puede comprobar sin red ni SDK."""
    wf = os.path.join(REPO, ".github", "workflows", "apk.yml")
    if not os.path.isfile(wf):
        sys.exit("falta .github/workflows/apk.yml")
    txt = open(wf).read()
    try:
        import yaml
        d = yaml.safe_load(txt)
    except ImportError:
        print("workflow: PyYAML no esta; se revisa solo el texto")
        d = None
    if d:
        if "apk-stubs" not in d.get("jobs", {}):
            sys.exit("workflow: falta el trabajo apk-stubs")
    # el workflow del APK real: existe, es valido y NO se dispara en cada push (tarda 1-2 h y usa el juego)
    wf2 = os.path.join(REPO, ".github", "workflows", "apk-real.yml")
    if not os.path.isfile(wf2):
        sys.exit("falta .github/workflows/apk-real.yml")
    if d:
        d2 = yaml.safe_load(open(wf2))
        if "apk-real" not in d2.get("jobs", {}):
            sys.exit("apk-real.yml: falta el trabajo apk-real")
        trig = d2.get("on") if "on" in d2 else d2.get(True)
        if not isinstance(trig, dict):
            sys.exit("apk-real.yml: falta el bloque 'on'")
        # puede tener push, pero solo filtrado por el ZIP del juego (que no se commitea): si no, cada
        # push lanzaria una compilacion de 1-2 h. Y tiene que poder lanzarse a mano.
        if "push" in trig:
            ps = trig["push"]   # "push:" sin valor llega como None: eso es un push SIN filtro
            if not isinstance(ps, dict) or "paths" not in ps:
                sys.exit("apk-real.yml: el push tiene que filtrar por paths (el ZIP), no dispararse en cada push")
        wd = trig.get("workflow_dispatch")
        if wd is None and "workflow_dispatch" not in trig:
            sys.exit("apk-real.yml: falta workflow_dispatch")
        # el usuario tiene que poder pegar el enlace al lanzarlo: sin input, no hay forma de darle el juego
        inputs = (wd or {}).get("inputs") if isinstance(wd, dict) else None
        if not inputs or "enlace" not in inputs:
            sys.exit("apk-real.yml: workflow_dispatch necesita el input 'enlace' (la URL del ZIP)")
        # el enlace NUNCA se interpola en el script: se pasa por env (inyeccion de comandos)
        txt2 = open(wf2).read()
        if "${{ inputs.enlace }}" in txt2.split("env:", 1)[-1].split("run: |")[0]:
            pass
        if 'URL="${{ inputs.enlace }}"' in txt2:
            sys.exit("apk-real.yml: el enlace se interpola en el shell; pasalo por env")
        pasos = [x.get("name", "") for x in d2["jobs"]["apk-real"]["steps"]]
        for f in ("tools/android_run/check_pe.py", "tools/android_run/prep_zip.py",
                  "tools/android_run/fetch_game.py", "tools/android_run/over_list.py"):
            if not os.path.isfile(os.path.join(REPO, f)):
                sys.exit(f"apk-real.yml necesita {f} y no esta")
        for obliga in ("Traducir el motor", "Compilar el APK", "Guardar el APK"):
            if not any(obliga in n for n in pasos):
                sys.exit(f"apk-real.yml: falta el paso '{obliga}'")
        # ya no se usa un Release: el juego se descarga de una URL y no queda nada que borrar del repo.
        # Si algun dia se vuelve a subir a un Release, habra que limpiarlo con if: always().
        if not any("Descargar el ZIP del juego" in n for n in pasos):
            sys.exit("apk-real.yml: falta el paso que descarga el ZIP del juego")
    # la ruta del CMakeLists en build.gradle tiene que existir de verdad desde android/app
    app = os.path.join(REPO, "android", "app")
    gradle = open(os.path.join(app, "build.gradle")).read()
    import re
    for m in re.findall(r"path\s+'([^']*CMakeLists\.txt)'", gradle):
        real = os.path.normpath(os.path.join(app, m))
        if not os.path.isfile(real):
            sys.exit(f"build.gradle: la ruta del CMakeLists no existe: {m} -> {real}")
    # el icono del manifest tiene que existir (o viene de make_res.py, que no corre en el workflow)
    man = open(os.path.join(app, "src", "main", "AndroidManifest.xml")).read()
    for m in re.findall(r'android:icon="@(mipmap|drawable)/(\w+)"', man):
        kind, name = m
        if kind != "mipmap":
            continue
        ok = any(os.path.isfile(os.path.join(app, "src", "main", "res", d, name + ".xml"))
                 for d in ("mipmap-anydpi-v26", "mipmap-anydpi"))
        if not ok:
            sys.exit(f"manifest: @{kind}/{name} no existe en res/ (ni lo genera el workflow)")
    print("workflow: ok (YAML, ruta del CMakeLists y icono del manifest)")


def locales():
    """Idiomas del Launcher: values/ (castellano base), values-en y values-ru con EXACTAMENTE los mismos
    nombres y los mismos %1$d / %1$s (un formato distinto rompe getString en el telefono, no aqui).
    Ademas: el codigo no debe quedar con texto de interfaz en castellano fuera de los recursos."""
    import re
    import xml.etree.ElementTree as ET
    res = os.path.join(REPO, "android", "app", "src", "main", "res")
    java = os.path.join(REPO, "android", "app", "src", "main", "java", "com", "roa", "android")

    def load(lang):
        d = os.path.join(res, "values" + ("-" + lang if lang else ""), "strings.xml")
        if not os.path.isfile(d):
            sys.exit("idiomas: falta " + d)
        out = {}
        for e in ET.parse(d).getroot():
            if e.tag != "string":
                continue
            name = e.get("name")
            if name in out:
                sys.exit(f"idiomas: {d} repite {name}")
            out[name] = "".join(e.itertext())
        return out

    es, en, ru = load(""), load("en"), load("ru")
    for lang, d in (("en", en), ("ru", ru)):
        if set(es) != set(d):
            sys.exit(f"idiomas: {lang} no tiene las mismas claves que values/; faltan "
                     + str(sorted(set(es) - set(d))) + " sobran " + str(sorted(set(d) - set(es))))
        for k in es:
            if re.findall(r"%(\d+\$[a-z])", es[k]) != re.findall(r"%(\d+\$[a-z])", d[k]):
                sys.exit(f"idiomas: {lang}/{k} usa otros argumentos que es/{k}: "
                         + str(es[k]) + " / " + str(d[k]))
        if d["app_name"] != es["app_name"]:
            sys.exit(f"idiomas: {lang} cambia app_name (el nombre del icono es uno)")
    # un % suelto (sin %%) en una cadena con argumentos revienta getString en el telefono:
    # java.util.UnknownFormatConversionException. Solo cuentan %1$d / %1$s / %% y %n.
    for d in (es, en, ru):
        for k, v in d.items():
            if "%" not in v:
                continue
            limpio = re.sub(r"%\d+\$[a-z]|%%|%n", "", v)
            if "%" in limpio:
                sys.exit(f"idiomas: {k} tiene un % que Java no entiende: {v}")
    if len(es) < 40:
        sys.exit(f"idiomas: solo {len(es)} cadenas en values/, parece que se perdieron")
    for k in ("lang_system", "tab_language", "no_engine_title", "val_ok"):
        if k not in es:
            sys.exit("idiomas: falta la cadena " + k)

    # el Java ya no lleva el texto del Launcher: todo sale de R.string.*
    for f in ("AetherLauncherActivity.java", "RivalsGameActivity.java", "LayoutEditorActivity.java",
              "GameValidator.java", "NativeBridge.java"):
        src = open(os.path.join(java, f), encoding="utf-8").read()
        viejas = [t for t in re.findall(r'"([^"\\]{6,})"', src)
                  if re.search(r"[áéíóúñÁÉÍÓÚÑ¿¡]", t)]
        if viejas:
            sys.exit(f"idiomas: {f} aun tiene texto en castellano: {viejas[:3]}")
    for f in ("AetherLauncherActivity.java", "RivalsGameActivity.java", "LayoutEditorActivity.java"):
        src = open(os.path.join(java, f), encoding="utf-8").read()
        if "LocaleHelper.wrap(base)" not in src or "attachBaseContext" not in src:
            sys.exit(f"idiomas: {f} no aplica el idioma (attachBaseContext + LocaleHelper.wrap)")

    # el sistema tiene que ver los tres idiomas en Ajustes > Idiomas de la app
    xml = os.path.join(res, "xml", "locales_config.xml")
    if not os.path.isfile(xml):
        sys.exit("idiomas: falta res/xml/locales_config.xml")
    cfg = "".join(ET.parse(xml).getroot().itertext()) + str(ET.parse(xml).getroot().attrib)
    for lang in ('"es"', '"en"', '"ru"'):
        if lang not in open(xml, encoding="utf-8").read():
            sys.exit("idiomas: locales_config.xml no declara " + lang)
    man = open(os.path.join(REPO, "android", "app", "src", "main", "AndroidManifest.xml"),
               encoding="utf-8").read()
    if 'android:localeConfig="@xml/locales_config"' not in man:
        sys.exit("idiomas: el AndroidManifest no apunta a locales_config")
    print(f"idiomas: ok ({len(es)} cadenas x3: es/en/ru, sin texto suelto en el Java)")



def game_files():
    """Los archivos que el Launcher exige tienen que ser los mismos que exige el workflow y los que copia
    el motor. Si uno de los tres se desincroniza, el APK compila con una copia incompleta y el juego
    arranca para morir en 'falta data.win' (o sin sonido y sin aviso)."""
    import re
    java = os.path.join(REPO, "android", "app", "src", "main", "java", "com", "roa", "android")
    gf = open(os.path.join(java, "GameFiles.java"), encoding="utf-8").read()
    req = re.search(r"REQUIRED\s*=\s*\{([^}]*)\}", gf).group(1)
    req = re.findall(r'"([^"]+)"', req)
    assert req == ["RivalsofAether.exe", "data.win"], req
    audio = re.findall(r'"([^"]+)"', re.search(r"AUDIO\s*=\s*\{([^}]*)\}", gf).group(1))
    for n in ("audiogroup1.dat", "audiogroup_default.dat", "audiogroup2.dat"):
        if n not in audio:
            sys.exit("game_files: falta " + n + " en la lista de audio")
    # el motor tiene que copiar exactamente esos (mas los de audio) y no inventarse ninguno
    mj = open(os.path.join(RUN, "cpp", "main_jni.c"), encoding="utf-8").read()
    mand = re.findall(r'"([^"]+\.(?:exe|win|dat|dll))"', mj)
    for n in ["RivalsofAether.exe", "data.win"] + audio:
        if n not in mand:
            sys.exit("game_files: main_jni.c no copia " + n)
    if "audiogroup_default.dat" not in mand:
        sys.exit("game_files: main_jni.c se olvida de audiogroup_default.dat")
    # el workflow solo exige exe + data.win (los demas avisan, no fallan)
    wf = open(os.path.join(REPO, ".github", "workflows", "apk-real.yml"), encoding="utf-8").read()
    bs = open(os.path.join(RUN, "build.sh"), encoding="utf-8").read()
    if "test -f \"$RIVALS_DATA/data.win\"" not in wf:
        sys.exit("game_files: el workflow dejo de exigir data.win")
    if re.search(r"test -f \"\$RIVALS_DATA/(audiogroup|tex|shdr)", wf):
        sys.exit("game_files: el workflow exige algo que el Launcher considera opcional")
    # importFromStorageNative necesita g_cfg.game_dir: si el Launcher no lo fija antes, copia a "/"
    if "NativeBridge.setDirs(" not in open(os.path.join(java, "AetherLauncherActivity.java"),
                                          encoding="utf-8").read():
        sys.exit("game_files: el Launcher importa sin fijar g_cfg.game_dir (la copia iria a /)")
    # los datos los prepara el Launcher en el telefono, no el APK
    gradle = open(os.path.join(REPO, "android", "app", "build.gradle"), encoding="utf-8").read()
    if "assets.srcDirs" in gradle:
        sys.exit("game_files: el APK vuelve a hornear datos del juego (assets); deben salir de data.win "
                 "en el telefono para no recompilar por cada version")
    la = open(os.path.join(java, "AetherLauncherActivity.java"), encoding="utf-8").read()
    for need in ("TexturePrep.prepareTextures(", "TexturePrep.prepareShaders("):
        if need not in la:
            sys.exit("game_files: el Launcher no llama a " + need)
    # data.win NO se recorta (datacut era de la Vita): ni build.sh ni el workflow deben llamarlo
    for f in (bs, wf):
        if "datacut.py" in f:
            sys.exit("game_files: se sigue recortando data.win con datacut (no hace falta en Android)")
    # el motor tiene que leer el paquete que genera el Launcher (TexturePrep.writePack)
    gfx = open(os.path.join(RUN, "cpp", "gfx_gles.c"), encoding="utf-8").read()
    if "paginas.rvz" not in gfx:
        sys.exit("game_files: gfx_gles.c no lee tex/paginas.rvz")
    tp = open(os.path.join(java, "TexturePrep.java"), encoding="utf-8").read()
    # literales que no caben en int: "integer number too large" en el compilador de Java
    for m in re.finditer(r"(?<![\w.])(\d{10,})(?![\w.])", tp):
        v = int(m.group(1))
        if v > 2147483647:
            sys.exit(f"game_files: TexturePrep tiene un int demasiado grande ({m.group(1)}): usa L")
    # el LZ4 tiene que escribir la DISTANCIA (i - r), no la posicion del match
    if "int off = i - r;" not in tp:
        sys.exit("game_files: lz4 escribe otra cosa que la distancia en el offset")
    for need in ('"RVZ1"', '"RVT1"', "unlz4"):
        if need.strip('"') not in tp and need not in tp:
            sys.exit("game_files: TexturePrep no genera el formato que lee el motor: " + need)
    # --- velocidad: el codigo traducido va con -O1 y la capa del port con -O2 (ver CMakeLists) ---
    cm = open(os.path.join(RUN, "cpp", "CMakeLists.txt"), encoding="utf-8").read()
    if 'set_source_files_properties(${GAME_SRC} PROPERTIES COMPILE_OPTIONS "-O1")' not in cm:
        sys.exit("velocidad: el codigo del juego tiene que compilarse con -O1 (tarda 1.6x menos)")
    if "${RIVALS_PORT_SRC} PROPERTIES COMPILE_OPTIONS \"-O2\"" not in cm:
        sys.exit("velocidad: la capa del port tiene que seguir con -O2")
    if "add_compile_options(-O2" in cm:
        sys.exit("velocidad: hay un -O2 global que se sumaria al -O1 del juego (gana el ultimo)")

    # --- memoria: la conversion no puede tener las 98 paginas a la vez en RAM ---
    tp = open(os.path.join(java, "TexturePrep.java"), encoding="utf-8").read()
    if "idxs.add(" in tp or "pals.add(" in tp:
        sys.exit("memoria: prepareTextures guarda todas las paginas en RAM (moría hacia la 89)")
    if ".paginas.tmp" not in tp:
        sys.exit("memoria: falta el paso a fichero temporal de las paginas comprimidas")
    if "largeHeap" not in open(os.path.join(REPO, "android", "app", "src", "main",
                                            "AndroidManifest.xml"), encoding="utf-8").read():
        sys.exit("memoria: falta android:largeHeap en el manifest")
    # --- velocidad: build.sh tiene que usar ccache y no reescribir el -O en Gradle ---
    bs = open(os.path.join(RUN, "build.sh"), encoding="utf-8").read()
    if "ccache" not in bs:
        sys.exit("velocidad: build.sh (compilacion local) no usa ccache")
    if "--no-daemon" in bs and "GRADLE_USE_DAEMON" not in bs:
        sys.exit("velocidad: build.sh mata el demonio de Gradle en cada compilacion")
    bg = open(os.path.join(REPO, "android", "app", "build.gradle"), encoding="utf-8").read()
    import re as _re
    code = _re.sub(r"//[^\n]*", "", bg)          # sin comentarios: ahi se habla de -O2 a proposito
    if _re.search(r"cFlags[^\n]*-O", code):
        sys.exit("velocidad: build.gradle vuelve a poner -O en cFlags; el nivel se decide en CMakeLists")
    wf = open(os.path.join(REPO, ".github", "workflows", "apk-real.yml"), encoding="utf-8").read()
    if "CCACHE_DIR: ~/" in wf:
        sys.exit("velocidad: CCACHE_DIR con ~ no funciona en Actions (no se expande)")
    if "work-${{ env.EXE_SHA }}" not in wf:
        sys.exit("velocidad: falta la cache de work/ (se retraduce el exe en cada run)")
    # --- arranque: si el motor se cae no puede quedarse en negro; y el log tiene que poder copiarse ---
    rga = open(os.path.join(java, "RivalsGameActivity.java"), encoding="utf-8").read()
    if "watchStart" not in rga or "NativeBridge.running()" not in rga:
        sys.exit("arranque: nadie vigila running(); un fallo del motor deja la pantalla en negro")
    if "copy_log" not in rga:
        sys.exit("arranque: el dialogo de error no deja copiar el registro")
    nb = open(os.path.join(java, "NativeBridge.java"), encoding="utf-8").read()
    if "runLog" not in nb or "logcat" not in nb:
        sys.exit("log: falta NativeBridge.runLog (run.txt + logcat para copiar y mandar)")
    if "AetherApp" not in open(os.path.join(REPO, "android", "app", "src", "main",
                                             "AndroidManifest.xml"), encoding="utf-8").read():
        sys.exit("log: falta AetherApp en el manifest (fallos de Java sin rastro)")

    # --- actualizar sin desinstalar: versionCode tiene que subir y la firma ser la misma ---
    import re as _r2
    bgc = _r2.sub(r"//[^\n]*", "", open(os.path.join(REPO, "android", "app", "build.gradle"),
                                        encoding="utf-8").read())
    if "System.currentTimeMillis() / 60000L" not in bgc.replace(" ", " "):
        sys.exit("actualizar: versionCode fijo -> Android no instala encima sin desinstalar")
    for wf2 in ("apk-real.yml", "apk.yml"):
        w = open(os.path.join(REPO, ".github", "workflows", wf2), encoding="utf-8").read()
        if "versionCode" not in w:
            sys.exit(f"actualizar: {wf2} no pasa un versionCode creciente")
    print(f"game_files: ok (obligatorios {req}, audio {len(audio)}, tex/ en un paquete, "
          f"-O1 al juego y -O2 al port, conversion por fichero temporal)")

def main():
    check_mocks()
    out = os.path.join(REPO, "work")
    os.makedirs(out, exist_ok=True)
    mods = ["runtime", "arena", "mods", "input", "port_opts", "com_tables", "com", "gfx_gles",
            "audio_sles", "imports_kernel32", "imports_files", "imports_user32", "imports_threads",
            "imports_locale", "imports_ext"]
    srcs = [os.path.join(CPP, m + ".c") for m in mods]
    srcs += [os.path.join(REPO, "tools", "imgload.c")]
    exe = os.path.join(out, "ar_test")
    cmd = [CC, "-O2", "-g", "-Wall", "-Wextra", "-Wno-unused-parameter", "-D__ANDROID__",
           "-I", os.path.join(REPO, "tools"), "-I", CPP, "-I", MOCK,
           os.path.join(HERE, "ar_test.c")] + srcs + ["-o", exe, "-lpthread", "-lm"]
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit("fallo al compilar las pruebas")
    link_app(out)
    over_list(out)
    fake_work(out)
    workflow(out)
    locales()
    game_files()
    r = subprocess.run([exe])
    sys.exit(r.returncode)


if __name__ == "__main__":
    main()
