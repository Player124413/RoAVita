package com.roa.android;

/**
 * Puente con el motor nativo (tools/android_run/cpp). Todos los metodos son static y los llama el hilo de
 * interfaz salvo nota; el motor copia lo que necesita, asi que no hay referencias de Java dentro de C.
 * Si el APK se compilo sin el juego (sin work/), la biblioteca no existe: available() es false y el resto
 * de llamadas no hacen nada, para que el Launcher siga funcionando.
 */
public final class NativeBridge {
    private NativeBridge() {}
    private static boolean ok;

    static {
        try {
            System.loadLibrary("rivals");
            ok = true;
        } catch (UnsatisfiedLinkError e) {
            ok = false;
        }
    }

    /** true si el APK trae el motor (build.sh con work/ del usuario). Sin el, la app funciona como Launcher. */
    public static boolean available() { return ok; }
    public static void noop() {}

    public static void configure(String gameDir, String saveDir, String modsDir,
                                 int frameSkip, boolean reducedFx, boolean showFps, boolean texMode,
                                 boolean audio, boolean keepAspect, boolean pixelFilter,
                                 boolean touch, boolean autoHide, String enabledMods) {
        if (ok) configureNative(gameDir, saveDir, modsDir, frameSkip, reducedFx, showFps, texMode,
                audio, keepAspect, pixelFilter, touch, autoHide, enabledMods);
    }
    public static void setSurface(Object surface, int width, int height) { if (ok) setSurfaceNative(surface, width, height); }
    public static void start() { if (ok) startNative(); }
    public static void pause() { if (ok) pauseNative(); }
    public static void resume() { if (ok) resumeNative(); }
    public static void stop() { if (ok) stopNative(); }
    public static boolean running() { return ok && runningNative(); }
    public static boolean ended() { return !ok || endedNative(); }
    public static void setTouch(int buttons, float lx, float ly, float rx, float ry, float lt, float rt) {
        if (ok) setTouchNative(buttons, lx, ly, rx, ry, lt, rt);
    }
    public static void setPad(int index, boolean connected, int buttons,
                              float lx, float ly, float rx, float ry, float lt, float rt) {
        if (ok) setPadNative(index, connected, buttons, lx, ly, rx, ry, lt, rt);
    }
    public static boolean hasPad() { return ok && hasPadNative(); }
    public static void setTouchEnabled(boolean on) { if (ok) setTouchEnabledNative(on); }
    public static void setVolume(float gain) { if (ok) setVolumeNative(gain); }
    public static void refreshMods() { if (ok) refreshModsNative(); }
    public static void mountWorkshop(String dir) { if (ok) mountWorkshopNative(dir); }
    public static void reload() { if (ok) reloadNative(); }
    public static int stepCount() { return ok ? stepCountNative() : 0; }
    public static int drawCount() { return ok ? drawCountNative() : 0; }
    public static int frameTimeMs() { return ok ? frameTimeMsNative() : 0; }
    public static int memUsedMb() { return ok ? memUsedMbNative() : 0; }
    public static String modsSummary() { return ok ? modsSummaryNative() : ""; }
    public static String lastError() { return ok ? lastErrorNative() : Strs.noEngine(); }

    /**
     * Registro para copiar y mandar. Se compone de lo que haya, en este orden: el estado del port, el
     * run.txt que escribe el motor y la salida del proceso (logcat: lo del motor, lo del enlazador y el
     * motivo del cierre si lo hizo el sistema). Es lo que hace falta para saber por que se cayo.
     */
    public static String runLog(android.content.Context ctx) {
        StringBuilder sb = new StringBuilder(1 << 16);
        String nl = "\n";
        sb.append("== Rivals of Aether (Android) ==").append(nl);
        sb.append("motor: ").append(ok ? "presente" : "AUSENTE (APK sin juego)").append(nl);
        sb.append("dispositivo: ").append(android.os.Build.MANUFACTURER).append(' ')
          .append(android.os.Build.MODEL).append(" | Android ").append(android.os.Build.VERSION.RELEASE)
          .append(" | ABI ").append(android.os.Build.SUPPORTED_ABIS.length > 0 ? android.os.Build.SUPPORTED_ABIS[0] : "?")
          .append(nl);
        sb.append("memoria: ").append(memUsedMb()).append(" MB usados por el motor").append(nl);
        if (ok) sb.append("ultimo error: ").append(lastError()).append(nl);
        sb.append(nl);

        // 1) run.txt: el motor lo escribe en la carpeta de guardado (g_cfg.save_dir), no en files/
        try {
            java.io.File[] cands = {
                    new java.io.File(new Prefs(ctx).saveDir(ctx), "run.txt"),
                    new java.io.File(ctx.getFilesDir(), "run.txt"),
                    new java.io.File(ctx.getExternalFilesDir(null), "run.txt"),
                    new java.io.File(ctx.getExternalFilesDir(null), "save/run.txt")};
            java.io.File f = null;
            for (java.io.File c : cands) if (c.isFile()) { f = c; break; }
            if (f != null) {
                sb.append("== run.txt ==").append(nl);
                sb.append(readTail(f, 96 * 1024)).append(nl);
            }
        } catch (Throwable ignored) { }

        // 2) logcat: lo mas util (el motor usa la etiqueta RivalsAndroid)
        sb.append("== logcat ==").append(nl);
        sb.append(logcat(140 * 1024));
        return sb.toString();
    }

    private static String readTail(java.io.File f, int max) {
        try (java.io.RandomAccessFile r = new java.io.RandomAccessFile(f, "r")) {
            long len = r.length(), from = Math.max(0, len - max);
            r.seek(from);
            byte[] b = new byte[(int) (len - from)];
            r.readFully(b);
            return new String(b, java.nio.charset.StandardCharsets.UTF_8);
        } catch (Throwable e) {
            return "(no se pudo leer " + f.getName() + ": " + e + ")";
        }
    }

    /** logcat del proceso; si falla (Android 12+ limita el acceso), se queda con el aviso. */
    private static String logcat(int max) {
        StringBuilder out = new StringBuilder();
        java.lang.Process p = null;
        try {
            String[] cmd = {"logcat", "-d", "-v", "brief", "-t", "3000"};
            p = Runtime.getRuntime().exec(cmd);
            java.io.BufferedReader br = new java.io.BufferedReader(
                    new java.io.InputStreamReader(p.getInputStream()), 8192);
            String line;
            while ((line = br.readLine()) != null) {
                if (out.length() < max) {
                    // lo del motor y lo que mata el sistema (lowmemorykiller, SIGSEGV, EGL)
                    if (line.contains("RivalsAndroid") || line.contains("roa.android")
                            || line.contains("DEBUG") || line.contains("libc")
                            || line.contains("EGL") || line.contains("GLES")) {
                        out.append(line).append('\n');
                    }
                }
            }
            p.waitFor();
        } catch (Throwable e) {
            out.append("(logcat no disponible: ").append(e).append(')').append('\n');
        } finally {
            if (p != null) p.destroy();
        }
        if (out.length() == 0) out.append("(vacio)").append('\n');
        return out.toString();
    }

    private static native void configureNative(String gameDir, String saveDir, String modsDir,
                                               int frameSkip, boolean reducedFx, boolean showFps, boolean texMode,
                                               boolean audio, boolean keepAspect, boolean pixelFilter,
                                               boolean touch, boolean autoHide, String enabledMods);
    private static native void setSurfaceNative(Object surface, int width, int height);
    private static native void startNative();
    private static native void pauseNative();
    private static native void resumeNative();
    private static native void stopNative();
    private static native boolean runningNative();
    private static native boolean endedNative();
    private static native void setTouchNative(int buttons, float lx, float ly, float rx, float ry, float lt, float rt);
    private static native void setPadNative(int index, boolean connected, int buttons,
                                            float lx, float ly, float rx, float ry, float lt, float rt);
    private static native boolean hasPadNative();
    private static native void setTouchEnabledNative(boolean on);
    private static native void setVolumeNative(float gain);
    private static native void refreshModsNative();
    private static native void mountWorkshopNative(String dir);
    private static native void reloadNative();
    private static native int stepCountNative();
    private static native int drawCountNative();
    private static native int frameTimeMsNative();
    private static native int memUsedMbNative();
    private static native String modsSummaryNative();
    private static native String lastErrorNative();

    /** Copia el juego desde una ruta de almacenamiento publica a la carpeta de la app (update: solo lo que falta). */
    public static String importFromStorage(String path, boolean update) {
        return ok ? importFromStorageNative(path, update ? 1 : 0) : Strs.noEngine();
    }
    private static native String importFromStorageNative(String path, int update);

    /** Copia desde una ruta del telefono. Devuelve {copiados, noEstabanEnElOrigen (-1 = sin motor)}. */
    public static int[] importFromStorageCount(String path, boolean update) {
        if (!ok) return new int[]{-1, -1};
        String r = importFromStorageNative(path, update ? 1 : 0);
        return new int[]{num(r, "^(\\d+) archivos"), num(r, "\\((\\d+) obligatorios")};
    }

    private static int num(String s, String re) {
        if (s == null) return -1;
        java.util.regex.Matcher m = java.util.regex.Pattern.compile(re).matcher(s);
        return m.find() ? Integer.parseInt(m.group(1)) : -1;
    }

    /** Fija las carpetas (juego, guardado, mods) sin tocar el resto de ajustes: la importacion del
     *  Launcher las necesita antes de arrancar el motor. */
    public static void setDirs(String gameDir, String saveDir, String modsDir) {
        if (ok) setDirsNative(gameDir, saveDir, modsDir);
    }
    private static native void setDirsNative(String gameDir, String saveDir, String modsDir);
}
