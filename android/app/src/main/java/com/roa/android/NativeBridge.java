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
