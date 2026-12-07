package com.roa.android;

import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.documentfile.provider.DocumentFile;

import java.io.File;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.List;

/**
 * Pantalla principal del port (Aether Launcher):
 *   Juego        valida la copia de Steam e importa los archivos desde una carpeta o desde un ZIP elegido
 *                con el selector de documentos (SAF); ensena el resultado de la validacion y los datos.
 *   Mods         lista con prioridad (flechas) y activar/desactivar; importar carpeta de un mod.
 *   Controles    tactil on/off, ocultar al conectar mando, opacidad y abrir el editor sobre el juego;
 *                resumen del mando conectado.
 *   Graficos     dibujo (0/1/2), efectos, contador, texturas, aspect ratio, filtro, audio.
 *   Jugar        lanza RivalsGameActivity.
 */
public class AetherLauncherActivity extends AppCompatActivity {
    private Prefs prefs;
    private TextView status;
    private LinearLayout page;
    private ActivityResultLauncher<String[]> pickFiles;
    private ActivityResultLauncher<Uri> pickTree;
    private ActivityResultLauncher<Intent> pickZip;

    private final String[] tabs = {"Juego", "Mods", "Controles", "Gráficos", "Jugar"};
    private int tab;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        prefs = new Prefs(this);
        pickFiles = registerForActivityResult(new ActivityResultContracts.OpenMultipleDocuments(), this::onFilesPicked);
        pickTree = registerForActivityResult(new ActivityResultContracts.OpenDocumentTree(), this::onTreePicked);
        pickZip = registerForActivityResult(new ActivityResultContracts.StartActivityForResult(), r -> {
            if (r.getResultCode() == RESULT_OK && r.getData() != null && r.getData().getData() != null)
                importZip(r.getData().getData());
        });
        buildUi();
        show(0);
    }

    private void buildUi() {
        ScrollView sc = new ScrollView(this);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(12);
        col.setPadding(pad, pad, pad, pad);
        TextView title = new TextView(this);
        title.setText("Aether Launcher · Rivals of Aether");
        title.setTextSize(20);
        col.addView(title);

        LinearLayout bar = new LinearLayout(this);
        for (int i = 0; i < tabs.length; i++) {
            final int k = i;
            Button bt = new Button(this);
            bt.setText(tabs[i]);
            bt.setOnClickListener(v -> show(k));
            bar.addView(bt, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        }
        col.addView(bar);
        page = new LinearLayout(this);
        page.setOrientation(LinearLayout.VERTICAL);
        col.addView(page);
        status = new TextView(this);
        status.setTextSize(13);
        status.setPadding(0, dp(8), 0, 0);
        col.addView(status);
        sc.addView(col);
        setContentView(sc);
    }

    private void show(int k) {
        tab = k;
        page.removeAllViews();
        switch (k) {
            case 0: pageGame(); break;
            case 1: pageMods(); break;
            case 2: pageControls(); break;
            case 3: pageGraphics(); break;
            default: pagePlay(); break;
        }
    }

    // --- Juego ---
    private void pageGame() {
        File dir = new File(prefs.gameDirPath(this));
        addText("Carpeta del juego:\n" + dir.getAbsolutePath());
        GameValidator.Result r = GameValidator.check(this, dir);
        addText((r.ok() ? "✔ " : "⚠ ") + r.message);
        if (r.exeSha != null) addText("SHA-256 del exe:\n" + r.exeSha);
        if (!hasAllFiles()) {
            addText("Para leer el juego desde el almacenamiento hace falta el permiso «Acceso a todos los "
                    + "archivos»: es el único modo (Android 11 y posteriores no dejan que otra app lea la "
                    + "carpeta del juego).");
            addButton("Dar el permiso de archivos", v -> askAllFiles());
        } else {
            addButton("Importar desde una carpeta del teléfono", v -> chooseFolder());
            addButton("Importar desde el selector (SAF)", v -> pickTree.launch(null));
        }
        addButton("Importar un ZIP del juego", v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.setType("application/zip");
            i.addCategory(Intent.CATEGORY_OPENABLE);
            pickZip.launch(i);
        });
        addButton("Validar otra vez", v -> show(0));
        addButton("Abrir la carpeta en el gestor de archivos", v -> {
            Intent i = new Intent(Intent.ACTION_VIEW);
            i.setType("*/*");
            try { startActivity(Intent.createChooser(i, "Abrir")); } catch (Exception e) { toast("No hay gestor de archivos"); }
        });
        addText("Qué se copia: RivalsofAether.exe, data.win, audiogroup*.dat, las DLL de OpenAL, tex/ y shdr/. "
                + "Las canciones (.ogg) se dejan fuera: pesan gigas y el audio aún se lee del propio data.win. "
                + "Nada de eso entra en el APK ni en el repositorio.");
    }

    // --- almacenamiento: Android 11+ no deja leer Android/data desde otra app; el dueno del telefono concede
    // "Acceso a todos los archivos" al Launcher y la copia la hace el motor (es su propia carpeta privada) ---
    private boolean hasAllFiles() {
        return android.os.Build.VERSION.SDK_INT < 30
                || android.os.Environment.isExternalStorageManager();
    }
    private void askAllFiles() {
        if (android.os.Build.VERSION.SDK_INT >= 30) {
            try {
                Intent i = new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                        Uri.parse("package:" + getPackageName()));
                startActivity(i);
                return;
            } catch (Exception ignored) {
                try {
                    startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION));
                    return;
                } catch (Exception ignored2) { }
            }
        }
        toast("Da el permiso «Archivos y medios» en Ajustes");
    }

    private void chooseFolder() {
        android.widget.EditText box = new android.widget.EditText(this);
        box.setText("/storage/emulated/0/Android/data/com.roa.android/files/game");
        box.setSelection(box.getText().length());
        new AlertDialog.Builder(this)
                .setTitle("Carpeta con Rivals of Aether")
                .setMessage("Escribe la ruta de la carpeta donde está RivalsofAether.exe\n"
                        + "(por ejemplo la que copiaste del PC).")
                .setView(box)
                .setPositiveButton("Importar", (d, w) -> nativeImport(box.getText().toString().trim()))
                .setNeutralButton("Elegir…", (d, w) -> pickTree.launch(null))
                .setNegativeButton("Cancelar", null)
                .show();
    }

    private void nativeImport(String path) {
        new Thread(() -> {
            final String r = NativeBridge.importFromStorage(path, true);
            runOnUiThread(() -> { toast(r); show(0); });
        }).start();
    }

    private void onTreePicked(Uri tree) {
        if (tree == null) return;
        DocumentFile d = DocumentFile.fromTreeUri(this, tree);
        if (d == null) { toast("Carpeta no accesible"); return; }
        new Thread(() -> {
            File dest = new File(prefs.gameDirPath(this));
            //noinspection ResultOfMethodCallIgnored
            dest.mkdirs();
            int n = 0;
            for (DocumentFile f : d.listFiles()) {
                if (f.isDirectory()) continue;  // el juego solo necesita archivos sueltos y tex/shdr ya extraidos
                if (copy(f, new File(dest, safeName(f.getName())))) n++;
            }
            DocumentFile tex = d.findFile("tex"), shdr = d.findFile("shdr");
            if (tex != null && tex.isDirectory()) n += copyDir(tex, new File(dest, "tex"));
            if (shdr != null && shdr.isDirectory()) n += copyDir(shdr, new File(dest, "shdr"));
            final int total = n;
            runOnUiThread(() -> { toast("Copiados " + total + " archivos"); show(0); });
        }).start();
    }
    private static String safeName(String n) { return n == null ? "file" : n.replace("/", "_"); }
    private int copyDir(DocumentFile src, File dst) {
        //noinspection ResultOfMethodCallIgnored
        dst.mkdirs();
        int n = 0;
        for (DocumentFile f : src.listFiles()) {
            if (f.isDirectory()) n += copyDir(f, new File(dst, safeName(f.getName())));
            else if (copy(f, new File(dst, safeName(f.getName())))) n++;
        }
        return n;
    }
    private boolean copy(DocumentFile f, File dst) {
        try {
            if (f.getName() != null && f.getName().toLowerCase().endsWith(".apk")) return false;
            if (dst.exists() && dst.length() == f.length()) return true;  // ya estaba (reanudar importacion)
            try (InputStream in = getContentResolver().openInputStream(f.getUri());
                 OutputStream out = new java.io.FileOutputStream(dst)) {
                if (in == null) return false;
                byte[] b = new byte[1 << 20];
                int n;
                while ((n = in.read(b)) > 0) out.write(b, 0, n);
            }
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    private void onFilesPicked(List<Uri> uris) {
        if (uris == null || uris.isEmpty()) return;
        new Thread(() -> {
            File dest = new File(prefs.gameDirPath(this));
            //noinspection ResultOfMethodCallIgnored
            dest.mkdirs();
            int n = 0;
            for (Uri u : uris) {
                DocumentFile f = DocumentFile.fromSingleUri(this, u);
                if (f != null && copy(f, new File(dest, safeName(f.getName())))) n++;
            }
            final int total = n;
            runOnUiThread(() -> { toast("Copiados " + total + " archivos"); show(0); });
        }).start();
    }

    private void importZip(Uri zip) {
        new Thread(() -> {
            File dest = new File(prefs.gameDirPath(this));
            int n = 0;
            try (InputStream in = getContentResolver().openInputStream(zip);
                 java.util.zip.ZipInputStream z = new java.util.zip.ZipInputStream(in)) {
                java.util.zip.ZipEntry e;
                byte[] b = new byte[1 << 20];
                while ((e = z.getNextEntry()) != null) {
                    if (e.isDirectory()) continue;
                    String name = e.getName().replace('\\', '/');
                    int slash = name.lastIndexOf('/');       // si el zip trae una carpeta raiz, se despoja
                    if (slash > 0) {
                        String root = name.substring(0, name.indexOf('/'));
                        if (name.indexOf('/') == slash && (root.equalsIgnoreCase("Rivals of Aether")
                                || root.equalsIgnoreCase("RivalsofAether"))) name = name.substring(slash + 1);
                        else if (!name.startsWith("tex/") && !name.startsWith("shdr/")) name = name.substring(slash + 1);
                    }
                    if (name.isEmpty() || name.contains("..")) continue;
                    File out = new File(dest, name);
                    if (out.getParentFile() != null) //noinspection ResultOfMethodCallIgnored
                        out.getParentFile().mkdirs();
                    try (OutputStream os = new java.io.FileOutputStream(out)) {
                        int k;
                        while ((k = z.read(b)) > 0) os.write(b, 0, k);
                    }
                    n++;
                }
            } catch (Exception ex) {
                final String m = ex.getMessage();
                runOnUiThread(() -> toast("ZIP: " + m));
            }
            final int total = n;
            runOnUiThread(() -> { toast("Extraídos " + total + " archivos"); show(0); });
        }).start();
    }

    // --- Mods ---
    private void pageMods() {
        ModManager mm = new ModManager(prefs.modsDir(this));
        String enabled = prefs.enabledMods();
        List<ModManager.Mod> mods = mm.scan(enabled);
        if (mods.isEmpty()) addText("No hay mods. Copia cada mod en su carpeta dentro de:\n" + mm.modsDir.getAbsolutePath());
        for (ModManager.Mod m : mods) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            TextView t = new TextView(this);
            t.setText((m.enabled ? "☑ " : "☐ ") + m.title + "\n" + (m.author.isEmpty() ? "" : "de " + m.author + " · ")
                    + m.fileCount + " archivos · " + ModManager.human(m.bytes)
                    + (m.description.isEmpty() ? "" : "\n" + m.description));
            t.setTextSize(13);
            t.setOnClickListener(v -> {
                prefs.setEnabledMods(ModManager.toggle(prefs.enabledMods(), m.name, !m.enabled));
                show(1);
            });
            row.addView(t, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            if (m.enabled) {
                Button up = new Button(this); up.setText("▲");
                up.setOnClickListener(v -> { prefs.setEnabledMods(ModManager.move(prefs.enabledMods(), m.name, -1)); show(1); });
                Button dn = new Button(this); dn.setText("▼");
                dn.setOnClickListener(v -> { prefs.setEnabledMods(ModManager.move(prefs.enabledMods(), m.name, +1)); show(1); });
                row.addView(up); row.addView(dn);
            }
            page.addView(row);
        }
        addButton("Importar una carpeta de mod", v -> pickModTree.launch(null));
        addText("Prioridad: el primero activo que trae un archivo gana (data.win, sprites, sonidos...). "
                + "Los cambios se aplican al motor sin reiniciar el juego.");
    }

    private final ActivityResultLauncher<Uri> pickModTree = registerForActivityResult(
            new ActivityResultContracts.OpenDocumentTree(), tree -> {
        if (tree == null) return;
        DocumentFile d = DocumentFile.fromTreeUri(this, tree);
        if (d == null) return;
        final String name = d.getName() != null ? d.getName() : "mod";
        new Thread(() -> {
            File mods = prefs.modsDir(this);
            //noinspection ResultOfMethodCallIgnored
            mods.mkdirs();
            String used = ModManager.importFrom(dst -> copyDir(d, dst) > 0, mods, name);
            if (used != null) {
                prefs.setEnabledMods(prefs.enabledMods().isEmpty() ? used : prefs.enabledMods() + ";" + used);
            }
            runOnUiThread(() -> { toast(used != null ? "Mod \"" + used + "\" importado" : "No se pudo copiar el mod"); show(1); });
        }).start();
    });

    // --- Controles ---
    private void pageControls() {
        addSwitch("Controles táctiles", prefs.touch(), v -> { prefs.setTouch(v); NativeBridge.setTouchEnabled(v); });
        addSwitch("Ocultarlos al conectar un mando", prefs.autoHide(), prefs::setAutoHide);
        SeekBar op = new SeekBar(this);
        op.setMax(100);
        op.setProgress(prefs.touchOpacity());
        op.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) { prefs.setTouchOpacity(p); }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        addText("Opacidad de los controles: " + prefs.touchOpacity() + " %");
        page.addView(op);
        addButton("Editar la posición de los controles", v -> startActivity(new Intent(this, LayoutEditorActivity.class)));
        addText(GamepadMonitorInfo());
    }

    private String GamepadMonitorInfo() {
        int[] ids = android.view.InputDevice.getDeviceIds();
        StringBuilder b = new StringBuilder("Mandos conectados:\n");
        int n = 0;
        for (int id : ids) {
            android.view.InputDevice d = android.view.InputDevice.getDevice(id);
            if (GamepadMonitor.isPad(d)) { b.append("  · ").append(d.getName()).append("\n"); n++; }
        }
        if (n == 0) b.append("  (ninguno: se usan los controles táctiles)");
        return b.toString();
    }

    // --- Graficos ---
    private void pageGraphics() {
        addText("Dibujo");
        String[] fs = {"Siempre (60 fps)", "Saltar 1 de cada 2 si va lento", "Saltar 2 de cada 3 si va lento"};
        addButton(fs[Math.max(0, Math.min(2, prefs.frameSkip()))], v -> {
            prefs.setFrameSkip((prefs.frameSkip() + 1) % 3); show(3);
        });
        addSwitch("Efectos reducidos (sin humo, polvo, nubes ni viento)", prefs.reducedFx(), prefs::setReducedFx);
        addSwitch("Contador de pasos y dibujos por segundo", prefs.showFps(), prefs::setShowFps);
        addSwitch("Texturas comprimidas .rvt/.rvz (menos RAM)", prefs.texMode(), prefs::setTexMode);
        addSwitch("Mantener 16:9 (bordes negros)", prefs.keepAspect(), prefs::setKeepAspect);
        addSwitch("Filtro lineal (activarlo suaviza el pixel art)", prefs.pixelFilter(), prefs::setPixelFilter);
        addSwitch("Audio (OpenSL ES de baja latencia)", prefs.audio(), prefs::setAudio);
        SeekBar vol = new SeekBar(this);
        vol.setMax(100); vol.setProgress(80);
        vol.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) { NativeBridge.setVolume(p / 100f); }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        addText("Volumen");
        page.addView(vol);
        if (NativeBridge.available()) {
            addText("Ahora mismo: " + NativeBridge.stepCount() + " pasos/s, " + NativeBridge.drawCount()
                    + " dibujos/s, " + NativeBridge.memUsedMb() + " MiB de heap del juego.");
        }
    }

    // --- Jugar ---
    private void pagePlay() {
        File dir = new File(prefs.gameDirPath(this));
        GameValidator.Result r = GameValidator.check(this, dir);
        addText(r.ok() ? "Listo para jugar." : "Aviso: " + r.message);
        Button play = new Button(this);
        play.setText(NativeBridge.available() ? "Jugar" : "Jugar (motor no incluido)");
        play.setTextSize(22);
        play.setOnClickListener(v -> {
            if (!NativeBridge.available()) { toast("Compila con build.sh --datos para incluir el motor"); return; }
            startActivity(new Intent(this, RivalsGameActivity.class));
        });
        page.addView(play, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(72)));
        addText("Los ajustes de mando y controles siguen activos dentro de la partida. Mantén START "
                + "(mando) o el botón de pausa de la pantalla para el menú.");
    }

    // --- ayudas ---
    private void addText(String s) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(13);
        t.setPadding(0, dp(4), 0, dp(4));
        page.addView(t);
    }
    private void addButton(String s, android.view.View.OnClickListener l) {
        Button b = new Button(this);
        b.setText(s);
        b.setAllCaps(false);
        b.setOnClickListener(l);
        page.addView(b);
    }
    private void addSwitch(String s, boolean on, BoolCb cb) {
        android.widget.Switch sw = new android.widget.Switch(this);
        sw.setText(s);
        sw.setChecked(on);
        sw.setOnCheckedChangeListener((v, v2) -> cb.set(v2));
        page.addView(sw);
    }
    public interface BoolCb { void set(boolean v); }
    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }
    private void toast(String s) { android.widget.Toast.makeText(this, s, android.widget.Toast.LENGTH_SHORT).show(); }
}
