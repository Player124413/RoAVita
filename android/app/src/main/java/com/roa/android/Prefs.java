package com.roa.android;

import android.content.Context;
import android.content.SharedPreferences;

import java.io.File;

/** Ajustes del port (SharedPreferences). La carpeta del juego puede ser la de la app o una de SAF. */
public final class Prefs {
    private static final String NAME = "aether";
    private final SharedPreferences p;

    public Prefs(Context c) { p = c.getSharedPreferences(NAME, Context.MODE_PRIVATE); }

    public File appRoot(Context c) {
        File d = c.getExternalFilesDir(null);
        return d != null ? d : new File(c.getFilesDir(), "aether");
    }
    public File gameDir(Context c) { return new File(appRoot(c), "game"); }
    public File saveDir(Context c) { return new File(appRoot(c), "save"); }
    public File modsDir(Context c) { return new File(appRoot(c), "mods"); }
    public File workshopDir(Context c) { return new File(appRoot(c), "workshop"); }

    public String gameDirPath(Context c) { return p.getString("game_dir", gameDir(c).getAbsolutePath()); }
    public void setGameDirPath(String s) { p.edit().putString("game_dir", s).apply(); }

    public int frameSkip() { return p.getInt("frame_skip", 1); }
    public void setFrameSkip(int v) { p.edit().putInt("frame_skip", v).apply(); }
    public boolean reducedFx() { return p.getBoolean("reduced_fx", false); }
    public void setReducedFx(boolean v) { p.edit().putBoolean("reduced_fx", v).apply(); }
    public boolean showFps() { return p.getBoolean("show_fps", true); }
    public void setShowFps(boolean v) { p.edit().putBoolean("show_fps", v).apply(); }
    public boolean texMode() { return p.getBoolean("tex_mode", true); }
    public void setTexMode(boolean v) { p.edit().putBoolean("tex_mode", v).apply(); }
    public boolean audio() { return p.getBoolean("audio", true); }
    public void setAudio(boolean v) { p.edit().putBoolean("audio", v).apply(); }
    public boolean keepAspect() { return p.getBoolean("keep_aspect", true); }
    public void setKeepAspect(boolean v) { p.edit().putBoolean("keep_aspect", v).apply(); }
    public boolean pixelFilter() { return p.getBoolean("pixel_filter", false); }
    public void setPixelFilter(boolean v) { p.edit().putBoolean("pixel_filter", v).apply(); }
    public boolean touch() { return p.getBoolean("touch", true); }
    public void setTouch(boolean v) { p.edit().putBoolean("touch", v).apply(); }
    public boolean autoHide() { return p.getBoolean("auto_hide", true); }
    public void setAutoHide(boolean v) { p.edit().putBoolean("auto_hide", v).apply(); }
    public int touchOpacity() { return p.getInt("touch_opacity", 55); }
    public void setTouchOpacity(int v) { p.edit().putInt("touch_opacity", v).apply(); }
    public String layoutJson() { return p.getString("touch_layout", null); }
    public void setLayoutJson(String s) { p.edit().putString("touch_layout", s).apply(); }
    public String enabledMods() { return p.getString("enabled_mods", ""); }
    /** Idioma de la app: "es", "en", "ru" o "" (el del sistema). Ver LocaleHelper. */
    public String language() { return p.getString("language", LocaleHelper.SYSTEM); }
    public void setLanguage(String code) { p.edit().putString("language", code).apply(); }
    public void setEnabledMods(String s) { p.edit().putString("enabled_mods", s).apply(); }
}
