package com.roa.android;

import android.app.Activity;
import android.content.Context;
import android.content.res.Configuration;
import android.os.Build;
import android.os.LocaleList;

import java.util.Locale;

/**
 * Idioma de la app sin depender del sistema: guarda "es", "en" o "ru" en Prefs y lo aplica a cada
 * Activity en attachBaseContext, de modo que el Launcher, el editor de controles y la partida usan
 * las mismas cadenas (res/values, values-en, values-ru).
 *
 * En Android 13+ tambien se declara android:localeConfig, asi que el selector de idioma del sistema
 * muestra las mismas opciones; este helper manda y "sistema" vuelve al idioma del telefono.
 */
public final class LocaleHelper {
    public static final String SYSTEM = "";
    public static final String[] LOCALES = {"es", "en", "ru"};

    private LocaleHelper() {}

    public static String current(Context c) {
        String v = new Prefs(c).language();
        return v == null ? SYSTEM : v;
    }

    public static void set(Context c, String code) {
        new Prefs(c).setLanguage(code == null ? SYSTEM : code);
    }

    /** Envuelve el contexto base con el locale elegido; se llama desde attachBaseContext de cada Activity. */
    public static Context wrap(Context base) {
        Strs.bind(base.getApplicationContext());      // cadenas para clases sin Context
        String code = current(base);
        if (code.isEmpty()) return base;              // "sistema": no se toca nada
        Locale l = new Locale(code);
        Locale.setDefault(l);
        Configuration cfg = new Configuration(base.getResources().getConfiguration());
        cfg.setLocale(l);
        if (Build.VERSION.SDK_INT >= 24) {
            cfg.setLocales(new LocaleList(l));
            if (Build.VERSION.SDK_INT >= 17) cfg.setLayoutDirection(l);
        }
        return base.createConfigurationContext(cfg);
    }

    /** true si la app esta pintando en ruso (para etiquetas que no son cadenas de recursos). */
    public static boolean isRu(Context c) {
        return "ru".equals(c.getResources().getConfiguration().getLocales().get(0).getLanguage());
    }

    /** Nombre del idioma para el desplegable, en su propio idioma. */
    public static String label(Context c, String code) {
        switch (code) {
            case "es": return "Español";
            case "en": return "English";
            case "ru": return "Русский";
            default:   return c.getString(R.string.lang_system);
        }
    }

    /** Aplica el idioma a una Activity ya creada: reinicia la tarea para repintar todo. */
    public static void apply(Activity a, String code) {
        set(a, code);
        a.recreate();
    }
}
