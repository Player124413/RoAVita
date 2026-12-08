package com.roa.android;

import android.content.Context;

import java.io.File;
import java.util.ArrayList;
import java.util.List;

/**
 * Inventario de la copia del juego en el telefono: que archivos hay, cuales son obligatorios y que
 * grupo de texturas/shaders se ha instalado (o falta).
 *
 * El motor abre data.win, los audiogroup*.dat y los LOC_*.txt de g_cfg.game_dir, y lee tex/paginas.rvz
 * (o tex/<huella>.rvt) y shdr/<huella>.txt si estan: sin ellos dibuja con el shader basico y texturas
 * sin convertir, asi que arranca pero se ve mal. Por eso se comprueba todo, no solo el exe.
 *
 * La misma lista de obligatorios la usa tools/android_run/game_files.py (prep_zip y workflow) para no
 * compilar una copia incompleta.
 */
public final class GameFiles {
    /** Obligatorios para arrancar: el motor no pasa de aqui sin ellos (igual que el workflow). */
    public static final String[] REQUIRED = {"RivalsofAether.exe", "data.win"};
    /** Sin ellos el juego arranca, pero se queda sin musica y sin muchos efectos (los grupos 5..9 el
     *  motor ni los abre: no se piden). */
    public static final String[] AUDIO = {
            "audiogroup1.dat", "audiogroup_default.dat", "audiogroup2.dat", "audiogroup3.dat",
            "audiogroup4.dat"
    };
    /** Tamano minimo de un .rvt valido: cabecera (RVT1 + w + h + 256 colores) y al menos 1 indice. */
    private static final int RVT_MIN = 4 + 8 + 1024 + 1;
    private static final int RVZ_MIN = 8 + 20;

    /** Un grupo de ficheros (tex/, shdr/ o los .dat de audio). */
    public static final class Group {
        public final String name;      // "tex", "shdr" o "audio"
        public final int files;        // cuantos archivos hay
        public final int expected;     // cuantos se esperan (0 = no se sabe)
        public final long bytes;       // cuanto ocupan
        public final int bad;          // copias a medias (tamano imposible)
        Group(String name, int files, int expected, long bytes, int bad) {
            this.name = name; this.files = files; this.expected = expected;
            this.bytes = bytes; this.bad = bad;
        }
        public boolean ok() { return files > 0 && bad == 0 && (expected == 0 || files >= expected); }
    }

    /** Fotografia de la carpeta del juego. */
    public static final class Inventory {
        public final File dir;
        public final List<String> present = new ArrayList<>();
        public final List<String> missing = new ArrayList<>();
        public final List<String> audioMissing = new ArrayList<>();
        public final List<Group> groups = new ArrayList<>();
        public long totalBytes;

        Inventory(File dir) { this.dir = dir; }

        public boolean playable() { return missing.isEmpty(); }

        /** tex/ y shdr/ completos: es lo que hace que se vea bien. */
        public boolean hasGraphics() { return group("tex").ok() && group("shdr").ok(); }

        public Group group(String name) {
            for (Group g : groups) if (g.name.equals(name)) return g;
            return new Group(name, 0, 0, 0, 0);
        }
    }

    private GameFiles() {}

    public static Inventory scan(Context ctx, File dir) {
        Inventory inv = new Inventory(dir);
        boolean dirOk = dir != null && dir.isDirectory();
        for (String n : REQUIRED) {
            if (dirOk && new File(dir, n).isFile()) inv.present.add(n);
            else inv.missing.add(n);
        }
        int audioFiles = 0;
        long audioBytes = 0;
        for (String n : AUDIO) {
            File f = dirOk ? new File(dir, n) : null;
            if (f != null && f.isFile()) { audioFiles++; audioBytes += f.length(); }
            else inv.audioMissing.add(n);
        }

        Group tex = groupOf(dirOk ? new File(dir, "tex") : null, "tex");
        Group shdr = groupOf(dirOk ? new File(dir, "shdr") : null, "shdr");
        inv.groups.add(tex);
        inv.groups.add(shdr);
        inv.groups.add(new Group("audio", audioFiles, AUDIO.length, audioBytes, 0));

        long total = tex.bytes + shdr.bytes + audioBytes;
        for (String n : inv.present) total += new File(dir, n).length();
        inv.totalBytes = total;
        return inv;
    }

    private static Group groupOf(File g, String name) {
        if (g == null || !g.isDirectory()) return new Group(name, 0, 0, 0, 0);
        File[] fs = g.listFiles();
        if (fs == null) return new Group(name, 0, 0, 0, 0);
        int n = 0, bad = 0;
        long bytes = 0;
        for (File f : fs) {
            if (!f.isFile()) continue;
            String nm = f.getName().toLowerCase();
            int min;
            if (name.equals("tex")) {
                if (nm.equals("paginas.rvz")) min = RVZ_MIN;
                else if (nm.endsWith(".rvt")) min = RVT_MIN;
                else continue;
            } else if (name.equals("shdr")) {
                if (!nm.endsWith(".txt")) continue;
                min = 8;
            } else continue;
            n++;
            bytes += f.length();
            if (f.length() < min) bad++;
        }
        return new Group(name, n, 0, bytes, bad);
    }
}
