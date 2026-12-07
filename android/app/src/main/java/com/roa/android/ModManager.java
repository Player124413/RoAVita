package com.roa.android;

import java.io.File;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;

/**
 * Mods locales: cada subcarpeta de la carpeta de mods es un mod. El motor (mods.c) aplica la misma regla:
 * el primero de la lista de activos que trae el archivo gana; los metadatos estan en mod.json.
 * La prioridad se guarda como lista separada por ';' y es lo que recibe el motor (enabledMods).
 */
public final class ModManager {
    public static final class Mod {
        public String name;          // nombre de la carpeta (lo que entiende el motor)
        public String title;         // mod.json "name" o el de la carpeta
        public String author;
        public String description;
        public String version;
        public boolean enabled;
        public File dir;
        public int fileCount;
        public long bytes;
        @Override public String toString() { return title + (enabled ? " *" : ""); }
    }

    public final File modsDir;

    public ModManager(File modsDir) { this.modsDir = modsDir; }

    /** Lee las carpetas y ordena: activos primero en el orden de la lista, luego el resto por nombre. */
    public List<Mod> scan(String enabledList) {
        List<Mod> out = new ArrayList<>();
        File[] kids = modsDir != null ? modsDir.listFiles() : null;
        if (kids == null) return out;
        for (File d : kids) {
            if (!d.isDirectory() || d.getName().startsWith(".")) continue;
            Mod m = new Mod();
            m.dir = d;
            m.name = d.getName();
            m.title = m.name;
            ModMeta.read(d, m);
            m.enabled = listHas(enabledList, m.name);
            countFiles(m);
            out.add(m);
        }
        final List<String> order = split(enabledList);
        out.sort(Comparator.comparingInt((Mod m) -> {
            if (!m.enabled) return 1 << 20;
            int i = indexOfIgnoreCase(order, m.name);
            return i < 0 ? (1 << 19) : i;
        }).thenComparing(m -> m.name));
        return out;
    }

    private static void countFiles(Mod m) {
        File[] kids = m.dir.listFiles();
        if (kids == null) return;
        for (File k : kids) {
            if (k.isFile()) { m.fileCount++; m.bytes += k.length(); }
        }
        File files = new File(m.dir, "files");
        if (files.isDirectory()) {
            File[] f2 = files.listFiles();
            if (f2 != null) for (File k : f2) if (k.isFile()) { m.fileCount++; m.bytes += k.length(); }
        }
    }

    /** Lista "a;b;c" que entiende mods.c. */
    public static List<String> split(String list) {
        List<String> out = new ArrayList<>();
        if (list == null) return out;
        for (String s : list.split("[;|\\n]")) {
            s = s.trim();
            if (!s.isEmpty()) out.add(s);
        }
        return out;
    }

    public static boolean listHas(String list, String name) {
        for (String s : split(list)) if (s.equalsIgnoreCase(name)) return true;
        return false;
    }

    private static int indexOfIgnoreCase(List<String> l, String s) {
        for (int i = 0; i < l.size(); i++) if (l.get(i).equalsIgnoreCase(s)) return i;
        return -1;
    }

    /**
     * Cambia el estado de un mod. Devuelve la lista resultante: los activos en su orden de prioridad,
     * despues los inactivos. Al activar desde la interfaz el mod nuevo va al final de los activos.
     */
    public static String toggle(String list, String name, boolean on) {
        List<String> act = new ArrayList<>();
        for (String s : split(list)) if (!s.equalsIgnoreCase(name)) act.add(s);
        if (on) act.add(name);
        return String.join(";", act);
    }

    /** Mueve un mod activo una posicion en la prioridad (-1 sube, +1 baja). */
    public static String move(String list, String name, int delta) {
        List<String> act = split(list);
        int i = indexOfIgnoreCase(act, name);
        if (i < 0) return list;
        int j = i + delta;
        if (j < 0 || j >= act.size()) return list;
        String t = act.get(i); act.set(i, act.get(j)); act.set(j, t);
        return String.join(";", act);
    }

    /** Copia un arbol de carpetas (de SAF a la carpeta de mods). Devuelve el nombre de carpeta usado. */
    public static String importFrom(Context_cb cb, File dest, String name) {
        int k = 0;
        String base = sanitize(name);
        File d = new File(dest, base);
        while (d.exists()) d = new File(dest, base + "_" + (++k));
        if (!d.mkdirs()) return null;
        if (!cb.copyInto(d)) { deleteTree(d); return null; }
        return d.getName();
    }

    /** Interfaz minima para no atar el gestor de mods a SAF: la implementa quien copia. */
    public interface Context_cb { boolean copyInto(File dest); }

    public static String sanitize(String s) {
        if (s == null || s.isEmpty()) return "mod";
        StringBuilder b = new StringBuilder();
        for (char c : s.toCharArray()) {
            if (Character.isLetterOrDigit(c) || c == ' ' || c == '-' || c == '_' || c == '.' || c > 127) b.append(c);
            else b.append('_');
        }
        String r = b.toString().replace("..", "_").trim();
        return r.isEmpty() ? "mod" : r;
    }

    public static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        //noinspection ResultOfMethodCallIgnored
        f.delete();
    }

    public static String human(long b) {
        if (b < 1 << 10) return b + " B";
        if (b < 1 << 20) return String.format("%.1f KiB", b / 1024.0);
        if (b < 1L << 30) return String.format("%.1f MiB", b / 1048576.0);
        return String.format("%.2f GiB", b / 1073741824.0);
    }
}
