package com.roa.android;

import org.json.JSONObject;

import java.io.File;
import java.io.FileInputStream;
import java.nio.charset.StandardCharsets;

/** mod.json: {"name", "author", "description", "version"}. Mismos nombres que lee mods.c. */
final class ModMeta {
    private ModMeta() {}

    static void read(File dir, ModManager.Mod m) {
        File f = new File(dir, "mod.json");
        if (!f.isFile()) return;
        try (FileInputStream in = new FileInputStream(f)) {
            byte[] b = new byte[(int) Math.min(f.length(), 1 << 20)];
            int n = in.read(b);
            if (n <= 0) return;
            JSONObject o = new JSONObject(new String(b, 0, n, StandardCharsets.UTF_8));
            if (o.has("name")) m.title = o.optString("name", m.title);
            m.author = o.optString("author", "");
            m.description = o.optString("description", "");
            m.version = o.optString("version", "");
        } catch (Exception ignored) {
            // un mod.json roto no impide usar el mod: se queda el nombre de la carpeta
        }
    }
}
