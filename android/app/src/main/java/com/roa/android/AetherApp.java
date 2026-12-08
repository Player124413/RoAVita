package com.roa.android;

import android.app.Application;

import java.io.File;
import java.io.PrintWriter;
import java.io.StringWriter;

/**
 * Punto de entrada del proceso. Lo unico que hace es apuntar los fallos no controlados: si el launcher o
 * el motor revientan, la app no puede ensenar el error (el proceso ya se esta muriendo), pero deja el
 * motivo en crash.txt dentro de la carpeta de guardado. Al volver a abrir, el Launcher lo lee y ofrece
 * copiarlo. Sin esto, un fallo de Java solo se veia enchufando un cable y mirando logcat.
 */
public class AetherApp extends Application {
    public static final String CRASH_FILE = "crash.txt";

    @Override public void onCreate() {
        super.onCreate();
        final Thread.UncaughtExceptionHandler before = Thread.getDefaultUncaughtExceptionHandler();
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            try { save(t, e); } catch (Throwable ignored) { }
            if (before != null) before.uncaughtException(t, e);
        });
    }

    private void save(Thread t, Throwable e) {
        StringWriter sw = new StringWriter();
        PrintWriter pw = new PrintWriter(sw);
        pw.println("== fallo no controlado ==");
        pw.println("hilo: " + t.getName());
        pw.println("dispositivo: " + android.os.Build.MANUFACTURER + " " + android.os.Build.MODEL
                + " | Android " + android.os.Build.VERSION.RELEASE);
        e.printStackTrace(pw);
        pw.flush();
        // try-with-resources exige capturar el IOException del close(): aqui TODO va envuelto, porque
        // estamos en el manejador de fallos y no puede lanzar nada mas.
        try {
            File dir = new Prefs(this).saveDir(this);
            //noinspection ResultOfMethodCallIgnored
            dir.mkdirs();
            try (java.io.FileWriter fw = new java.io.FileWriter(new File(dir, CRASH_FILE), false)) {
                fw.write(sw.toString());
            }
        } catch (java.io.IOException | RuntimeException ignored) {
            // sin sitio donde guardarlo: el fallo original ya se pierde de todas formas
        }
    }
}
