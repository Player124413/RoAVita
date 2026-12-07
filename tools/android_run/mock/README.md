# Cabeceras de mentira del NDK (solo para compilar en el PC)

No son del NDK: son lo minimo para que los modulos de `tools/android_run/cpp/` se compilen y se prueben
en el PC con `python3 tools/android_run/test/run_tests.py` (GLES3, EGL, OpenSL ES, jni.h, android/log.h,
ANativeWindow). Con el NDK de verdad no se usan: `CMakeLists.txt` incluye sus cabeceras reales.
Cubren solo lo que usan los modulos; si se anade una funcion nueva, se anade aqui tambien.
