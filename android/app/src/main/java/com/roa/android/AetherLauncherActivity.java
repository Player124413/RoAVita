package com.roa.android;

import android.content.Context;
import android.content.Intent;
import android.net.Uri;
import android.os.Bundle;
import android.view.ViewGroup;
import android.widget.Button;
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
 *   Idioma       castellano, ingles o ruso; todo el texto sale de res/values(-en/-ru).
 */
public class AetherLauncherActivity extends AppCompatActivity {
    private Prefs prefs;
    private TextView status, tabsBar;
    private LinearLayout page, bar;
    private Button[] tabButtons;
    private ActivityResultLauncher<String[]> pickFiles;
    private ActivityResultLauncher<Uri> pickTree;
    private ActivityResultLauncher<Intent> pickZip;

    private String[] tabs;
    private int tab;

    @Override protected void attachBaseContext(Context base) {
        super.attachBaseContext(LocaleHelper.wrap(base));
    }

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
        checkPreviousCrash();
    }

    /** Si el proceso murio la vez anterior, ensenar el motivo y dejar copiarlo (se borra al aceptar). */
    private void checkPreviousCrash() {
        File f = new File(prefs.saveDir(this), AetherApp.CRASH_FILE);
        if (!f.isFile()) return;
        String txt;
        try {
            byte[] b = new byte[(int) Math.min(f.length(), 64 * 1024)];
            try (java.io.FileInputStream in = new java.io.FileInputStream(f)) {
                int n = in.read(b), off = 0;
                while (n > 0 && off + n <= b.length) { off += n; n = in.read(b, off, b.length - off); }
                txt = new String(b, 0, Math.max(off, 0), java.nio.charset.StandardCharsets.UTF_8);
            }
        } catch (Throwable e) {
            return;
        }
        //noinspection ResultOfMethodCallIgnored
        f.delete();
        String log = NativeBridge.runLog(this) + "\n== crash.txt ==\n" + txt;
        new AlertDialog.Builder(this)
                .setTitle(R.string.crash_before_title)
                .setMessage(R.string.crash_before_body)
                .setPositiveButton(R.string.copy_log, (d, w) -> {
                    android.content.ClipboardManager cm =
                            (android.content.ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
                    cm.setPrimaryClip(android.content.ClipData.newPlainText("roa-log", log));
                    toast(getString(R.string.log_copied));
                })
                .setNegativeButton(R.string.close, null)
                .setCancelable(false)
                .show();
    }

    private void buildUi() {
        tabs = new String[]{
                getString(R.string.tab_game), getString(R.string.tab_mods),
                getString(R.string.tab_controls), getString(R.string.tab_graphics),
                getString(R.string.tab_play), getString(R.string.tab_prep),
                getString(R.string.tab_language)
        };
        ScrollView sc = new ScrollView(this);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(12);
        col.setPadding(pad, pad, pad, pad);
        TextView title = new TextView(this);
        title.setText("Aether Launcher · Rivals of Aether");
        title.setTextSize(20);
        col.addView(title);

        bar = new LinearLayout(this);
        tabButtons = new Button[tabs.length];
        for (int i = 0; i < tabs.length; i++) {
            final int k = i;
            Button bt = new Button(this);
            bt.setAllCaps(false);
            bt.setText(tabs[i]);
            bt.setOnClickListener(v -> show(k));
            bt.setPadding(dp(2), dp(2), dp(2), dp(2));
            tabButtons[i] = bt;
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
        markTab(0);
    }

    /** Resalta la pestana activa: las demas quedan apagadas para que se vea donde estas. */
    private void markTab(int k) {
        if (tabButtons == null) return;
        for (int i = 0; i < tabButtons.length; i++) tabButtons[i].setAlpha(i == k ? 1f : 0.55f);
    }

    private void show(int k) {
        tab = k;
        markTab(k);
        page.removeAllViews();
        switch (k) {
            case 0: pageGame(); break;
            case 1: pageMods(); break;
            case 2: pageControls(); break;
            case 3: pageGraphics(); break;
            case 4: pagePlay(); break;
            case 5: pagePrep(); break;
            default: pageLanguage(); break;
        }
    }

    // --- Juego ---
    private void pageGame() {
        File dir = new File(prefs.gameDirPath(this));
        addText(getString(R.string.game_dir, dir.getAbsolutePath()));
        GameValidator.Result r = GameValidator.check(this, dir);
        addText((r.ok() ? "✔ " : "⚠ ") + r.describe(this));
        if (r.exeSha != null) addText(getString(R.string.exe_sha, r.exeSha));
        addText(inventoryText(dir));
        if (!hasAllFiles()) {
            addText(getString(R.string.need_all_files));
            addButton(getString(R.string.grant_files), v -> askAllFiles());
        } else {
            addButton(getString(R.string.import_folder), v -> chooseFolder());
            addButton(getString(R.string.import_saf), v -> pickTree.launch(null));
        }
        addButton(getString(R.string.import_zip), v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.setType("application/zip");
            i.addCategory(Intent.CATEGORY_OPENABLE);
            pickZip.launch(i);
        });
        addButton(getString(R.string.validate_again), v -> show(0));
        addButton(getString(R.string.open_folder), v -> {
            Intent i = new Intent(Intent.ACTION_VIEW);
            i.setType("*/*");
            try { startActivity(Intent.createChooser(i, getString(R.string.open))); }
            catch (Exception e) { toast(getString(R.string.no_file_manager)); }
        });
        addText(getString(R.string.what_copied));
    }

    /** Resumen de todo lo que hay (y falta) en la carpeta del juego. */
    private String inventoryText(File dir) {
        GameFiles.Inventory inv = GameFiles.scan(this, dir);
        StringBuilder b = new StringBuilder();
        if (inv.playable()) {
            b.append(getString(R.string.files_ok, inv.present.size(), human(inv.totalBytes)));
        } else {
            b.append(getString(R.string.files_missing, join(inv.missing)));
        }
        if (!inv.audioMissing.isEmpty())
            b.append('\n').append(getString(R.string.files_audio_missing, join(inv.audioMissing)));
        GameFiles.Group tex = inv.group("tex"), shdr = inv.group("shdr");
        long gb = tex.bytes + shdr.bytes;
        if (inv.hasGraphics()) {
            b.append('\n').append(getString(R.string.files_graphics, tex.files, shdr.files, human(gb)));
        } else {
            b.append('\n').append(getString(R.string.files_graphics_missing));
        }
        return b.toString();
    }

    private static String join(List<String> v) {
        StringBuilder b = new StringBuilder();
        for (String s : v) { if (b.length() > 0) b.append(", "); b.append(s); }
        return b.toString();
    }

    private static String human(long b) {
        if (b < 1 << 20) return String.format(java.util.Locale.ROOT, "%.1f KiB", b / 1024.0);
        if (b < 1L << 30) return String.format(java.util.Locale.ROOT, "%.1f MiB", b / 1048576.0);
        return String.format(java.util.Locale.ROOT, "%.2f GiB", b / 1073741824.0);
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
        toast(getString(R.string.grant_in_settings));
    }

    private void chooseFolder() {
        android.widget.EditText box = new android.widget.EditText(this);
        box.setText("/storage/emulated/0/Android/data/com.roa.android/files/game");
        box.setSelection(box.getText().length());
        new AlertDialog.Builder(this)
                .setTitle(R.string.folder_title)
                .setMessage(R.string.folder_hint)
                .setView(box)
                .setPositiveButton(R.string.import_, (d, w) -> nativeImport(box.getText().toString().trim()))
                .setNeutralButton(R.string.choose, (d, w) -> pickTree.launch(null))
                .setNegativeButton(R.string.cancel, null)
                .show();
    }

    private void nativeImport(String path) {
        // el motor copia a g_cfg.game_dir: hay que fijar las carpetas antes (si no, el destino es "/" y
        // no se copia nada). Es la causa de que la importacion pareciera no encontrar los archivos.
        NativeBridge.setDirs(prefs.gameDirPath(this), prefs.saveDir(this).getAbsolutePath(),
                prefs.modsDir(this).getAbsolutePath());
        new Thread(() -> {
            final int[] r = NativeBridge.importFromStorageCount(path, true);
            runOnUiThread(() -> {
                if (r[0] < 0) toast(getString(R.string.mod_copy_failed));
                else if (r[1] > 0) toast(getString(R.string.files_incomplete, getString(R.string.files_missing, r[1])));
                else toast(getString(R.string.import_result, r[0], 0));
                show(0);
            });
        }).start();
    }

    private void onTreePicked(Uri tree) {
        if (tree == null) return;
        DocumentFile d = DocumentFile.fromTreeUri(this, tree);
        if (d == null) { toast(getString(R.string.folder_no_access)); return; }
        new Thread(() -> {
            File dest = new File(prefs.gameDirPath(this));
            //noinspection ResultOfMethodCallIgnored
            dest.mkdirs();
            int n = 0;
            for (DocumentFile f : d.listFiles()) {
                if (f.isDirectory()) continue;  // el juego solo necesita archivos sueltos y tex/shdr ya extraidos
                if (copy(f, new File(dest, safeName(f.getName())))) n++;
            }
            // tex/ y shdr/ van enteros: sin ellos el motor dibuja con el shader basico
            DocumentFile tex = d.findFile("tex"), shdr = d.findFile("shdr");
            if (tex != null && tex.isDirectory()) n += copyDir(tex, new File(dest, "tex"));
            if (shdr != null && shdr.isDirectory()) n += copyDir(shdr, new File(dest, "shdr"));
            // el resto de subcarpetas (musica, sonidos sueltos): tambien son datos del juego
            for (DocumentFile f : d.listFiles()) {
                if (!f.isDirectory()) continue;
                String nm = f.getName();
                if (nm != null && (nm.equals("tex") || nm.equals("shdr"))) continue;
                if (nm != null && nm.equals("mods")) continue;
                n += copyDir(f, new File(dest, safeName(nm)));
            }
            final int total = n;
            runOnUiThread(() -> { toast(getString(R.string.files_copied, total)); show(0); });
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
            runOnUiThread(() -> { toast(getString(R.string.files_copied, total)); show(0); });
        }).start();
    }

    /** Quita las carpetas de arriba de una entrada del ZIP: "X/tex/a.rvt" -> "tex/a.rvt",
     *  "X/Y/RivalsofAether.exe" -> "RivalsofAether.exe". No busca adivinar: la ultima aparicion de
     *  tex/ o shdr/ manda; si no hay, se queda el nombre del archivo. */
    private static String stripRoot(String name) {
        int tex = name.lastIndexOf("tex/"), shdr = name.lastIndexOf("shdr/"), at = Math.max(tex, shdr);
        if (at > 0) return name.substring(at);
        int slash = name.lastIndexOf('/');
        return slash >= 0 && slash + 1 < name.length() ? name.substring(slash + 1) : name;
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
                    // el ZIP suele traer una carpeta raiz ("Rivals of Aether\..."): se quita, pero
                    // tex/ y shdr/ tienen que quedar en la raiz de la carpeta del juego
                    name = stripRoot(name);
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
                runOnUiThread(() -> toast(getString(R.string.zip_error, String.valueOf(m))));
            }
            final int total = n;
            runOnUiThread(() -> { toast(getString(R.string.files_extracted, total)); show(0); });
        }).start();
    }

    // --- Mods ---
    private void pageMods() {
        ModManager mm = new ModManager(prefs.modsDir(this));
        String enabled = prefs.enabledMods();
        List<ModManager.Mod> mods = mm.scan(enabled);
        if (mods.isEmpty()) addText(getString(R.string.no_mods, mm.modsDir.getAbsolutePath()));
        for (ModManager.Mod m : mods) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            TextView t = new TextView(this);
            t.setText((m.enabled ? "☑ " : "☐ ") + m.title + "\n"
                    + (m.author.isEmpty() ? "" : getString(R.string.mod_by, m.author))
                    + getString(R.string.mod_files, m.fileCount, ModManager.human(m.bytes))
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
        addButton(getString(R.string.import_mod), v -> pickModTree.launch(null));
        addText(getString(R.string.mods_priority));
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
            runOnUiThread(() -> {
                toast(used != null ? getString(R.string.mod_imported, used) : getString(R.string.mod_copy_failed));
                show(1);
            });
        }).start();
    });

    // --- Controles ---
    private void pageControls() {
        addSwitch(getString(R.string.touch_controls), prefs.touch(), v -> { prefs.setTouch(v); NativeBridge.setTouchEnabled(v); });
        addSwitch(getString(R.string.hide_on_pad), prefs.autoHide(), prefs::setAutoHide);
        SeekBar op = new SeekBar(this);
        op.setMax(100);
        op.setProgress(prefs.touchOpacity());
        final TextView opText = addTextRaw(getString(R.string.touch_opacity, prefs.touchOpacity()));
        op.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) {
                prefs.setTouchOpacity(p);
                opText.setText(getString(R.string.touch_opacity, p));
            }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        page.addView(op);
        addButton(getString(R.string.edit_layout), v -> startActivity(new Intent(this, LayoutEditorActivity.class)));
        addText(gamepadInfo());
    }

    private String gamepadInfo() {
        int[] ids = android.view.InputDevice.getDeviceIds();
        StringBuilder b = new StringBuilder(getString(R.string.pads_connected));
        int n = 0;
        for (int id : ids) {
            android.view.InputDevice d = android.view.InputDevice.getDevice(id);
            if (GamepadMonitor.isPad(d)) { b.append("  · ").append(d.getName()).append('\n'); n++; }
        }
        if (n == 0) b.append(getString(R.string.no_pads));
        return b.toString();
    }

    // --- Graficos ---
    private void pageGraphics() {
        addText(getString(R.string.draw));
        String[] fs = {getString(R.string.draw_always), getString(R.string.draw_skip_2), getString(R.string.draw_skip_3)};
        addButton(fs[Math.max(0, Math.min(2, prefs.frameSkip()))], v -> {
            prefs.setFrameSkip((prefs.frameSkip() + 1) % 3); show(3);
        });
        addSwitch(getString(R.string.reduced_fx), prefs.reducedFx(), prefs::setReducedFx);
        addSwitch(getString(R.string.fps_counter), prefs.showFps(), prefs::setShowFps);
        addSwitch(getString(R.string.tex_compressed), prefs.texMode(), prefs::setTexMode);
        addSwitch(getString(R.string.keep_aspect), prefs.keepAspect(), prefs::setKeepAspect);
        addSwitch(getString(R.string.linear_filter), prefs.pixelFilter(), prefs::setPixelFilter);
        addSwitch(getString(R.string.audio_opensl), prefs.audio(), prefs::setAudio);
        SeekBar vol = new SeekBar(this);
        vol.setMax(100); vol.setProgress(80);
        vol.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar s, int p, boolean u) { NativeBridge.setVolume(p / 100f); }
            @Override public void onStartTrackingTouch(SeekBar s) {}
            @Override public void onStopTrackingTouch(SeekBar s) {}
        });
        addText(getString(R.string.volume));
        page.addView(vol);
        if (NativeBridge.available()) {
            addText(getString(R.string.stats_now, NativeBridge.stepCount(), NativeBridge.drawCount(),
                    NativeBridge.memUsedMb()));
        }
    }

    // --- Jugar ---
    private void pagePlay() {
        File dir = new File(prefs.gameDirPath(this));
        GameValidator.Result r = GameValidator.check(this, dir);
        addText(r.ok() ? getString(R.string.ready_to_play)
                : getString(R.string.warning_prefix, r.describe(this)));
        Button play = new Button(this);
        play.setText(NativeBridge.available() ? getString(R.string.play) : getString(R.string.play_no_engine));
        play.setTextSize(22);
        play.setOnClickListener(v -> {
            if (!NativeBridge.available()) { toast(getString(R.string.need_engine_build)); return; }
            // sin tex/ ni shdr/ el motor arranca pero dibuja mal: mejor prepararlos antes
            if (!GameFiles.scan(this, dir).hasGraphics()) { show(5); return; }
            startActivity(new Intent(this, RivalsGameActivity.class));
        });
        page.addView(play, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(72)));
        // el registro se puede copiar tambien sin haber jugado: sirve para mandar el fallo
        addButton(getString(R.string.copy_log), v -> {
            String log = NativeBridge.runLog(this);
            android.content.ClipboardManager cm =
                    (android.content.ClipboardManager) getSystemService(CLIPBOARD_SERVICE);
            cm.setPrimaryClip(android.content.ClipData.newPlainText("roa-log", log));
            toast(getString(R.string.log_copied));
        });
        addText(getString(R.string.game_controls_hint));
    }

    // --- Preparar: tex/ y shdr/ sacados de data.win en el propio telefono ---
    private void pagePrep() {
        File dir = new File(prefs.gameDirPath(this));
        File data = new File(dir, "data.win");
        addText(getString(R.string.prep_title));
        addText(getString(R.string.prep_note));
        GameFiles.Inventory inv = GameFiles.scan(this, dir);
        if (!data.isFile()) {
            addText(getString(R.string.prep_no_data));
            return;
        }
        if (inv.hasGraphics()) {
            addText(getString(R.string.prep_uptodate, human(inv.group("tex").bytes + inv.group("shdr").bytes)));
        }
        final TextView[] progress = new TextView[1];
        addButton(getString(R.string.prep_run), v -> runPrep(dir, data, progress));
        progress[0] = addTextRaw("");
    }

    private void runPrep(File dir, File data, TextView[] progress) {
        final TexturePrep.Progress pr = new TexturePrep.Progress();
        final TextView tv = progress[0];
        if (tv != null) tv.setText(getString(R.string.prep_running, 0, 0));
        new Thread(() -> {
            Thread ui = new Thread(() -> {
                while (true) {
                    if (tv != null) runOnUiThread(() -> tv.setText(
                            getString(R.string.prep_running, pr.done, pr.total)));
                    try { Thread.sleep(700); } catch (InterruptedException e) { return; }
                    if (pr.done > 0 && pr.done >= pr.total) return;
                }
            });
            ui.setDaemon(true);
            ui.start();
            int nTex = 0, nShd = 0;
            String err = null;
            try {
                nTex = TexturePrep.prepareTextures(data, dir, pr);
                nShd = TexturePrep.prepareShaders(data, dir);
            } catch (Throwable e) {
                err = String.valueOf(e.getMessage());
            }
            if (err == null && pr.error != null) err = pr.error;
            final int t = nTex, sh = nShd;
            final String e2 = err;
            final GameFiles.Inventory after = GameFiles.scan(this, dir);
            runOnUiThread(() -> {
                show(5);
                if (e2 != null && t == 0) toast(getString(R.string.prep_failed, e2));
                else if (e2 != null) toast(getString(R.string.prep_partial, t, sh, e2));
                else toast(getString(R.string.prep_done, t, sh,
                        human(after.group("tex").bytes + after.group("shdr").bytes)));
            });
        }).start();
    }

    // --- Idioma ---
    private void pageLanguage() {
        String cur = LocaleHelper.current(this);
        addText(getString(R.string.lang_note));
        String[] codes = {"es", "en", "ru", LocaleHelper.SYSTEM};
        for (String code : codes) {
            boolean active = code.equals(cur);
            addButton((active ? "● " : "○ ") + LocaleHelper.label(this, code), v -> {
                LocaleHelper.apply(this, code);
            });
        }
    }

    // --- ayudas ---
    private void addText(String s) { addTextRaw(s); }
    private TextView addTextRaw(String s) {
        TextView t = new TextView(this);
        t.setText(s);
        t.setTextSize(13);
        t.setPadding(0, dp(4), 0, dp(4));
        page.addView(t);
        return t;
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
