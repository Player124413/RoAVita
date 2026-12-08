package com.roa.android;

import android.content.Context;
import android.content.res.AssetManager;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Instala en la carpeta del juego los datos que viajan DENTRO del APK (assets): tex/ y shdr/ ya
 * convertidos por texconv.py/shdrconv.py. Sin ellos el motor dibuja con el shader basico y texturas sin
 * convertir (se ve mal y va lento), asi que el APK de verdad los lleva y aqui se copian una sola vez.
 *
 * El APK publico (stubs, sin work/) no tiene assets: la funcion no hace nada y el Launcher muestra el
 * aviso de que faltan.
 */
public final class AssetsInstaller {
    private static final String MARK = ".assets_version";
    private static final String VERSION = "1";

    private AssetsInstaller() {}

    /** true si el APK trae los datos (asset "tex" existe). */
    public static boolean bundled(Context ctx) {
        try {
            return ctx.getAssets().list("tex") != null && ctx.getAssets().list("tex").length > 0;
        } catch (Exception e) {
            return false;
        }
    }

    /** Copia assets/register tex/ y shdr/ a gameDir. Devuelve cuantos archivos copio (0 si ya estaban). */
    public static int install(Context ctx, File gameDir) {
        if (gameDir == null || !bundled(ctx)) return 0;
        File mark = new File(gameDir, MARK);
        if (mark.isFile() && VERSION.equals(readFirstLine(mark)) && new File(gameDir, "tex").isDirectory())
            return 0;
        AssetManager am = ctx.getAssets();
        int n = 0;
        n += copyTree(am, "tex", new File(gameDir, "tex"));
        n += copyTree(am, "shdr", new File(gameDir, "shdr"));
        try {
            if (gameDir.isDirectory() || gameDir.mkdirs()) {
                try (OutputStream o = new FileOutputStream(mark)) { o.write((VERSION + "\n").getBytes()); }
            }
        } catch (Exception ignored) { }
        return n;
    }

    private static int copyTree(AssetManager am, String assetDir, File dst) {
        String[] names;
        try {
            names = am.list(assetDir);
        } catch (Exception e) {
            return 0;
        }
        if (names == null || names.length == 0) return 0;
        //noinspection ResultOfMethodCallIgnored
        dst.mkdirs();
        int n = 0;
        for (String name : names) {
            File out = new File(dst, name);
            if (out.exists() && out.length() > 0) continue;   // reanudar sin pisar lo que ya esta
            try (InputStream in = am.open(assetDir + "/" + name);
                 OutputStream os = new FileOutputStream(out)) {
                byte[] b = new byte[1 << 16];
                int k;
                while ((k = in.read(b)) > 0) os.write(b, 0, k);
                n++;
            } catch (Exception ignored) { }
        }
        return n;
    }

    private static String readFirstLine(File f) {
        try (InputStream in = new java.io.FileInputStream(f)) {
            byte[] b = new byte[32];
            int k = in.read(b);
            if (k <= 0) return "";
            int e = 0;
            while (e < k && b[e] != '\n') e++;
            return new String(b, 0, e, "UTF-8").trim();
        } catch (Exception ex) {
            return "";
        }
    }
}
