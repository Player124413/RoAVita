package com.roa.android;

import android.content.Context;

/**
 * Cadenas para clases que no tienen Context (NativeBridge, avisos del motor nativo). LocaleHelper.wrap()
 * fija aqui el contexto de la app, que ya lleva el idioma elegido; si aun no hay contexto se devuelve
 * un texto neutro en vez de reventar.
 */
final class Strs {
    private static Context app;

    private Strs() {}

    static void bind(Context c) {
        if (c != null) app = c.getApplicationContext();
    }

    static String get(int id, Object... args) {
        return app == null ? "" : app.getString(id, args);
    }

    /** Aviso de "el APK no trae el motor" (lo usan NativeBridge y la partida). */
    static String noEngine() {
        return app == null ? "no engine" : app.getString(R.string.no_engine_short);
    }
}
