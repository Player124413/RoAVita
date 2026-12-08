package com.roa.android;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Prepara en el propio telefono los datos que el motor necesita, sin recompilar el APK ni pasar por el PC.
 * Es el equivalente de tools/vita_run/texconv.py + texpack.py + shdrconv.py, pero para Android:
 *
 *   data.win  ->  tex/<huella>.rvt  y  tex/paginas.rvz  (paginas a 8 bits con paleta, LZ4)
 *   data.win  ->  shdr/<huella>.txt                     (GLSL ES de los shaders del juego)
 *
 * data.win NO se recorta (datacut era para la memoria de la Vita): el motor lee el original entero desde
 * la carpeta del juego, y aqui solo se sacan los trozos que le hacen falta.
 *
 * Formato .rvt (el mismo que gfx_gles.c): "RVT1", ancho, alto (uint32 LE), 256 colores RGBA, indices.
 * Formato paginas.rvz: "RVZ1", n; por pagina huella, w, h, offset, bytes; en cada offset paleta (1024)
 * y los indices comprimidos en LZ4. La huella es la misma FNV que usan texconv.py y fingerprint() de C.
 */
public final class TexturePrep {
    /** Misma cuenta que fingerprint() de gfx_gles.c y texconv.py: FNV-1a por palabras, uno de cada 61. */
    private static final int STEP = 61;

    /** Progreso del que lee la UI (texturas listas de total + fase). */
    public static final class Progress {
        public volatile int done, total;
        public volatile int bad;            // paginas que no se pudieron convertir
        public volatile String phase = "";
        public volatile String error;       // motivo si se corto (p. ej. sin memoria)
    }

    private TexturePrep() {}

    public static int fingerprint(int[] px, int w, int h) {
        // los dos primos no caben en int: se opera en long y se queda la parte baja (como el uint32 de C)
        int x = (int) ((0x811C9DC5L ^ w) * 16777619L);
        x = (int) ((x ^ h) * 16777619L);
        for (int i = 0, n = w * h; i < n; i += STEP) x = (int) ((x ^ px[i]) * 16777619L);
        return x;
    }

    /** Paleta de 256 colores e indices: exacta si la pagina usa 256 colores o menos (la mayoria). */
    static void toP8(int[] px, int w, int h, byte[] pal, byte[] idx) {
        Map<Integer, Integer> map = new HashMap<>(1024);
        List<Integer> colors = new ArrayList<>(1024);
        for (int i = 0, n = w * h; i < n; i++) {
            int c = px[i];
            if ((c >>> 24) == 0) c = 0;                     // transparente: el color no se ve
            Integer k = map.get(c);
            if (k == null) {
                if (colors.size() < 256) {
                    k = colors.size();
                    colors.add(c);
                    map.put(c, k);
                } else {
                    k = nearest(colors, c);
                }
            }
            idx[i] = (byte) (int) k;
        }
        for (int i = 0; i < 256; i++) {
            int c = i < colors.size() ? colors.get(i) : 0;
            int o = i * 4;
            pal[o] = (byte) c;                               // RGBA tal cual lo lee gfx_gles.c
            pal[o + 1] = (byte) (c >>> 8);
            pal[o + 2] = (byte) (c >>> 16);
            pal[o + 3] = (byte) (c >>> 24);
        }
    }

    private static int nearest(List<Integer> colors, int c) {
        int r = (c) & 0xFF, g = (c >>> 8) & 0xFF, b = (c >>> 16) & 0xFF, a = (c >>> 24) & 0xFF;
        int best = 0, bd = Integer.MAX_VALUE;
        for (int i = 0, n = colors.size(); i < n; i++) {
            int q = colors.get(i);
            int dr = r - (q & 0xFF), dg = g - ((q >>> 8) & 0xFF), db = b - ((q >>> 16) & 0xFF), da = a - ((q >>> 24) & 0xFF);
            int d = dr * dr + dg * dg + db * db + da * da;
            if (d < bd) { bd = d; best = i; }
        }
        return best;
    }

    // --- lector de trozos de data.win (mismo formato que los .py: cabecera + trozos con tamanos) ---
    private static int u32(byte[] d, int o) {
        return (d[o] & 0xFF) | (d[o + 1] & 0xFF) << 8 | (d[o + 2] & 0xFF) << 16 | (d[o + 3] & 0xFF) << 24;
    }

    private static int chunk(byte[] d, String name) {
        int p = 8;
        while (p + 8 <= d.length) {
            int len = u32(d, p + 4);
            String id = new String(d, p, 4, java.nio.charset.StandardCharsets.ISO_8859_1);
            if (id.equals(name)) return p;
            p += 8 + len;
        }
        return -1;
    }

    /**
     * Convierte todas las paginas de data.win a tex/ y las empaqueta en tex/paginas.rvz.
     * Devuelve cuantas paginas hizo (0 si data.win no tiene TXTR).
     *
     * MEMORIA: en un telefono no caben las 98 paginas a la vez (2048x2048 = 4 MiB de indices cada una,
     * ~390 MiB, mas el data.win de 99 MiB y los 16 MiB del bitmap: el proceso moria hacia la pagina 89).
     * Por eso va en dos pasadas: la primera comprime cada pagina a LZ4 y la apunta en un fichero temporal;
     * la segunda copia ese temporal al paquete final. En memoria solo esta la pagina que se esta viendo.
     */
    public static int prepareTextures(File dataWin, File gameDir, Progress pr) {
        File texDir = new File(gameDir, "tex");
        //noinspection ResultOfMethodCallIgnored
        texDir.mkdirs();
        byte[] d;
        try {
            d = readAll(dataWin);
        } catch (Exception e) {
            return 0;
        }
        try {
            return prepareTexturesInMemory(d, texDir, pr);
        } finally {
            d = null;   // que el data.win se pueda reciclar antes de la segunda pasada
        }
    }

    private static int prepareTexturesInMemory(byte[] d, File texDir, Progress pr) {
        int t = chunk(d, "TXTR");
        if (t < 0) return 0;
        int n = u32(d, t + 8);
        if (pr != null) { pr.total = n; pr.done = 0; }
        int npidx = 0, bad = 0;
        File tmp = new File(texDir, ".paginas.tmp");
        java.io.RandomAccessFile body = null, pack = null;
        try {
            body = new java.io.RandomAccessFile(tmp, "rw");
            body.setLength(0);
            BitmapFactory.Options opt = new BitmapFactory.Options();
            opt.inPreferredConfig = Bitmap.Config.ARGB_8888;
            opt.inJustDecodeBounds = false;
            int[] head = new int[160 * 5];     // huella, w, h, offset, bytes (como el paquete)
            for (int i = 0; i < n; i++) {
                if (npidx >= 160) break;       // el motor lee como maximo 160
                int e = u32(d, t + 12 + 4 * i);
                int b = u32(d, e + 4), c = u32(d, e + 8);
                int off = (c > 0 && c + 8 <= d.length && d[c] == (byte) 0x89) ? c : b;
                if (off < 0 || off >= d.length) { bad++; continue; }
                Bitmap bm = null;
                try {
                    bm = BitmapFactory.decodeByteArray(d, off, Math.min(d.length - off, 1 << 26), opt);
                } catch (Throwable ignored) { }
                if (bm == null) { bad++; if (pr != null) pr.done = i + 1; continue; }
                int w = bm.getWidth(), h = bm.getHeight();
                int[] px;
                try {
                    px = new int[w * h];
                    bm.getPixels(px, 0, w, 0, 0, w, h);
                } finally {
                    bm.recycle();
                }
                int f = fingerprint(px, w, h);
                byte[] pal = new byte[1024], idx = new byte[w * h];
                toP8(px, w, h, pal, idx);
                px = null;
                byte[] comp = lz4(idx);
                idx = null;
                long at = body.length();
                // alineado a 64 como en texpack.py (el formato queda identico al de la Vita)
                if (at % 64 != 0) { body.write(new byte[(int) (64 - at % 64)]); at = body.length(); }
                body.write(pal, 0, 1024);
                body.write(comp, 0, comp.length);
                head[npidx * 5] = f;
                head[npidx * 5 + 1] = w;
                head[npidx * 5 + 2] = h;
                head[npidx * 5 + 3] = (int) at;
                head[npidx * 5 + 4] = comp.length;
                npidx++;
                if (pr != null) pr.done = i + 1;
            }
            body.close();
            body = null;
            // cabecera real del paquete: los offsets son relativos a 8 + 20*npidx
            int headLen = 8 + 20 * npidx;
            pack = new java.io.RandomAccessFile(new File(texDir, "paginas.rvz"), "rw");
            pack.setLength(0);
            pack.write("RVZ1".getBytes(java.nio.charset.StandardCharsets.ISO_8859_1), 0, 4);
            pack.write(intLE(npidx), 0, 4);
            for (int i = 0; i < npidx; i++) {
                pack.write(intLE(head[i * 5]), 0, 4);
                pack.write(intLE(head[i * 5 + 1]), 0, 4);
                pack.write(intLE(head[i * 5 + 2]), 0, 4);
                pack.write(intLE(head[i * 5 + 3] + headLen), 0, 4);
                pack.write(intLE(head[i * 5 + 4]), 0, 4);
            }
            // copiar el cuerpo por trozos (no se carga entero en memoria)
            java.io.RandomAccessFile src = new java.io.RandomAccessFile(tmp, "r");
            byte[] buf = new byte[1 << 20];
            int k;
            while ((k = src.read(buf)) > 0) pack.write(buf, 0, k);
            src.close();
            pack.close();
            pack = null;
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
            // las paginas sueltas ya no hacen falta: el paquete las lleva todas
            File[] old = texDir.listFiles();
            if (old != null) for (File f : old) if (f.getName().endsWith(".rvt")) //noinspection ResultOfMethodCallIgnored
                f.delete();
            if (pr != null) pr.bad = bad;
            return npidx;
        } catch (OutOfMemoryError oom) {
            // el telefono no tiene mas: se avisa y se deja lo que haya (el motor usa el shader basico)
            if (pr != null) pr.error = "sin memoria en la pagina " + (pr.done + 1);
            return npidx;
        } catch (Throwable e) {
            if (pr != null) pr.error = String.valueOf(e.getMessage());
            return npidx;
        } finally {
            closeQuietly(body);
            closeQuietly(pack);
            //noinspection ResultOfMethodCallIgnored
            tmp.delete();
        }
    }

    private static void closeQuietly(java.io.Closeable c) {
        if (c != null) try { c.close(); } catch (Exception ignored) { }
    }

    private static byte[] intLE(int v) {
        return new byte[]{(byte) v, (byte) (v >>> 8), (byte) (v >>> 16), (byte) (v >>> 24)};
    }

    private static void put32(ByteArrayOutputStream o, int v) {
        o.write(v & 0xFF); o.write((v >>> 8) & 0xFF); o.write((v >>> 16) & 0xFF); o.write((v >>> 24) & 0xFF);
    }

    // --- LZ4 en Java: solo hace falta comprimir (el motor lo descomprime en C, unlz4 de gfx_gles.c) ---
    // Formato de secuencia: token(4b literales, 4b longitud del match) | literales | offset LE16 | len extra.
    // El offset es la DISTANCIA (i - r), no la posicion del match: con r el decodificador copiaba de fuera.
    static byte[] lz4(byte[] src) {
        ByteArrayOutputStream out = new ByteArrayOutputStream(src.length / 2 + 64);
        final int n = src.length, MIN = 4;
        int anchor = 0, i = 0;
        int[] hash = new int[1 << 16];
        java.util.Arrays.fill(hash, -1);
        while (i + MIN + 12 <= n) {
            int v = (src[i] & 0xFF) | (src[i + 1] & 0xFF) << 8 | (src[i + 2] & 0xFF) << 16 | (src[i + 3] & 0xFF) << 24;
            int h = ((int) (((v & 0xFFFFFFFFL) * 2654435761L) >>> 16)) & 0xFFFF;
            int r = hash[h];
            hash[h] = i;
            if (r < 0 || i - r > 0xFFFF || !eq4(src, r, i)) { i++; continue; }
            int len = 0;
            while (i + len < n - 4 && src[r + len] == src[i + len]) len++;
            int lit = i - anchor;
            out.write((Math.min(lit, 15) << 4) | Math.min(len - MIN, 15));
            if (lit >= 15) writeLen(out, lit - 15);
            out.write(src, anchor, lit);
            int off = i - r;
            out.write(off & 0xFF);
            out.write((off >>> 8) & 0xFF);
            if (len - MIN >= 15) writeLen(out, len - MIN - 15);
            i += len;
            anchor = i;
        }
        int lit = n - anchor;
        if (lit > 0) {
            out.write(Math.min(lit, 15) << 4);
            if (lit >= 15) writeLen(out, lit - 15);
            out.write(src, anchor, lit);
        }
        return out.toByteArray();
    }

    private static boolean eq4(byte[] s, int a, int b) {
        return s[a] == s[b] && s[a + 1] == s[b + 1] && s[a + 2] == s[b + 2] && s[a + 3] == s[b + 3];
    }

    private static void writeLen(ByteArrayOutputStream o, int v) {
        while (v >= 255) { o.write(255); v -= 255; }
        o.write(v);
    }

    // --- shaders: shdr/<huella FNV del DXBC>.txt, con el GLSL ES que ya trae data.win ---
    public static int prepareShaders(File dataWin, File gameDir) {
        byte[] d;
        try {
            d = readAll(dataWin);
        } catch (Exception e) {
            return 0;
        }
        int p = chunk(d, "SHDR");
        if (p < 0) return 0;
        int end = p + 8 + u32(d, p + 4);
        int cnt = u32(d, p + 8);
        File dir = new File(gameDir, "shdr");
        //noinspection ResultOfMethodCallIgnored
        dir.mkdirs();
        int made = 0;
        for (int i = 0; i < cnt; i++) {
            int e = u32(d, p + 12 + 4 * i);
            int nameOff = u32(d, e);
            String name = cstr(d, nameOff);
            String src = cstr(d, u32(d, e + 12));
            // el bytecode del pixel shader es el DXBC numero 2*i+1 tras el chunk (como en shdrconv.py)
            int ps = nthDxbc(d, p, end, 2 * i + 1);
            if (ps < 0) continue;
            int hash = fnv(d, ps, u32(d, ps + 24));
            List<String> us = rdef(d, ps);
            String body = glsl(src);
            if (body == null) continue;
            StringBuilder sb = new StringBuilder();
            sb.append("n ").append(name).append('\n');
            for (String u : us) sb.append(u).append('\n');
            if (name.contains("Genesis") || name.contains("_bg_")) sb.append("x\n");
            // p dice si v_vPosition es vec2 (2) o vec3 (3): lo usa el vertex shader que genera gfx_gles.c
            java.util.regex.Matcher vp = java.util.regex.Pattern
                    .compile("varying\\s+vec(\\d)\\s+v_vPosition").matcher(body);
            sb.append("p ").append(vp.find() ? vp.group(1) : "3").append('\n');
            sb.append("---\nprecision highp float;\nuniform sampler2D gm_BaseTexture;\n").append(body).append('\n');
            try (OutputStream o = new FileOutputStream(new File(dir, String.format(java.util.Locale.ROOT, "%08x.txt", hash)))) {
                o.write(sb.toString().getBytes(java.nio.charset.StandardCharsets.UTF_8));
                made++;
            } catch (Exception ignored) { }
        }
        return made;
    }

    private static int nthDxbc(byte[] d, int from, int end, int n) {
        int q = from, k = 0;
        while (q < end) {
            int at = indexOf(d, new byte[]{'D', 'X', 'B', 'C'}, q, end);
            if (at < 0) return -1;
            if (k == n) return at;
            k++;
            q = at + Math.max(1, u32(d, at + 24));
        }
        return -1;
    }

    private static int indexOf(byte[] d, byte[] pat, int from, int end) {
        outer:
        for (int i = from; i + pat.length <= end; i++) {
            for (int k = 0; k < pat.length; k++) if (d[i + k] != pat[k]) continue outer;
            return i;
        }
        return -1;
    }

    private static String cstr(byte[] d, int o) {
        if (o <= 0 || o >= d.length) return "";
        int e = o;
        while (e < d.length && d[e] != 0) e++;
        return new String(d, o, e - o, java.nio.charset.StandardCharsets.UTF_8);
    }

    private static int fnv(byte[] d, int o, int n) {
        int x = (int) 0x811C9DC5L;
        for (int i = o; i < o + n && i < d.length; i++) x = (int) ((x ^ (d[i] & 0xFF)) * 16777619L);
        return x;
    }

    /** Del shader de GameMaker solo vale el GLSL ES tras "_YY_GLSLES_ 1"; se limpian precision y comentarios. */
    private static String glsl(String src) {
        int at = src.indexOf("_YY_GLSLES_ 1");
        if (at < 0) return null;
        String body = src.substring(at + 13);
        body = body.replaceAll("(?s)/\\*.*?\\*/", "").replaceAll("//[^\\n]*", "");
        body = body.replaceAll("precision \\w+ float;", "");
        body = body.replace("\r", "").replace("\t", " ");
        body = body.replaceAll("\\n\\s*\\n+", "\n");
        return body.trim();
    }

    /**
     * Nombres de los uniformes del pixel shader (tabla RDEF del DXBC). Solo los que llevan los datos
     * que gfx_gles.c vuelca desde el constant buffer: nombre desplazamiento tipo columnas elementos.
     */
    private static List<String> rdef(byte[] d, int ps) {
        List<String> out = new ArrayList<>();
        try {
            int nChunks = u32(d, ps + 28);
            for (int i = 0; i < nChunks; i++) {
                int o = u32(d, ps + 32 + 4 * i);
                if (!new String(d, o, 4, java.nio.charset.StandardCharsets.ISO_8859_1).equals("RDEF")) continue;
                int c = o + 8;
                int ncb = u32(d, c), cbo = u32(d, c + 4), nrb = u32(d, c + 8), rbo = u32(d, c + 12), ver = u32(d, c + 16);
                int step = (ver & 0xFFFF) >= 0x500 ? 40 : 24;
                for (int k = 0; k < nrb; k++) {
                    int q = rbo + 32 * k;
                    if (u32(d, c + q + 4) == 2) {
                        String t = cstr(d, c + u32(d, c + q)).replace("texture__", "");
                        out.add("s " + t + " " + u32(d, c + q + 20));
                    }
                }
                for (int k = 0; k < ncb; k++) {
                    int nv = u32(d, c + cbo + 24 * k + 4), vo = u32(d, c + cbo + 24 * k + 8);
                    for (int j = 0; j < nv; j++) {
                        int e = c + vo + step * j;
                        int a = u32(d, e), so = u32(d, e + 4), f = u32(d, e + 12), tp = u32(d, e + 16);
                        if ((f & 2) == 0) continue;
                        int vt = u32(d, c + tp + 2) & 0xFFFF, co = u32(d, c + tp + 6) & 0xFFFF, el = u32(d, c + tp + 8) & 0xFFFF;
                        String nm = cstr(d, c + a);
                        if (nm.startsWith("$")) nm = nm.substring(1);
                        out.add("u " + nm + " " + so + " " + (vt == 3 ? "f" : "i") + " " + co + " " + (el == 0 ? 1 : el));
                    }
                }
            }
        } catch (Exception ignored) { }
        return out;
    }

    static byte[] readAll(File f) throws Exception {
        long n = f.length();
        if (n <= 0 || n > Integer.MAX_VALUE) throw new Exception("tamano raro: " + n);
        byte[] d = new byte[(int) n];
        try (InputStream in = new FileInputStream(f)) {
            int off = 0, k;
            while (off < d.length && (k = in.read(d, off, d.length - off)) > 0) off += k;
            if (off != d.length) throw new Exception("lectura corta");
        }
        return d;
    }
}
